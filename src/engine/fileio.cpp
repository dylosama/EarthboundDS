#include "fileio.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <thread>
#include <cstdio>
#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

namespace ebt {

bool writeFileAtomic(const std::string& path, const void* data, size_t size) {
  static std::atomic<unsigned> serial{0};
  std::string tmp = path + ".new" + std::to_string(serial++);
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  bool ok = (size == 0 || std::fwrite(data, 1, size, f) == size) && std::fflush(f) == 0;
#if defined(_WIN32)
  ok = ok && _commit(_fileno(f)) == 0;
#else
  ok = ok && fsync(fileno(f)) == 0;   // on storage before it replaces the old file
#endif
  ok = std::fclose(f) == 0 && ok;
  if (ok && std::rename(tmp.c_str(), path.c_str()) != 0) {
#if defined(_WIN32)
    // (Windows cannot rename over an existing file)
    std::remove(path.c_str());
    ok = std::rename(tmp.c_str(), path.c_str()) == 0;
#else
    ok = false;   // the old file stays as it was
#endif
  }
  if (!ok) std::remove(tmp.c_str());
  return ok;
}

namespace {
// Never destroyed: the detached writer thread still waits on these while the process exits.
std::mutex& gMu = *new std::mutex;
std::condition_variable& gCv = *new std::condition_variable;
std::deque<std::pair<std::string, std::string>>& gQueue = *new std::deque<std::pair<std::string, std::string>>;
bool gBusy = false, gStarted = false;
std::set<std::string>& gFailed = *new std::set<std::string>;   // paths whose last queued write failed

void writer() {
  std::unique_lock<std::mutex> l(gMu);
  for (;;) {
    gCv.wait(l, [] { return !gQueue.empty(); });
    auto job = std::move(gQueue.front());
    gQueue.pop_front();
    gBusy = true;
    l.unlock();
    bool ok = writeFileAtomic(job.first, job.second);
    l.lock();
    if (ok) gFailed.erase(job.first); else gFailed.insert(job.first);
    gBusy = false;
    gCv.notify_all();
  }
}
}  // namespace

void writeFileAtomicLater(const std::string& path, std::string data) {
  std::lock_guard<std::mutex> l(gMu);
  if (!gStarted) { std::thread(writer).detach(); gStarted = true; }
  for (auto& q : gQueue)
    if (q.first == path) { q.second = std::move(data); return; }
  gQueue.emplace_back(path, std::move(data));
  gCv.notify_all();
}

bool takeWriteFailed(const std::string& path) {
  std::lock_guard<std::mutex> l(gMu);
  return gFailed.erase(path) > 0;
}

void waitForWrites() {
  std::unique_lock<std::mutex> l(gMu);
  gCv.wait(l, [] { return gQueue.empty() && !gBusy; });
}

}  // namespace ebt
