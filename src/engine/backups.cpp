#include "backups.h"

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iterator>
#include <sstream>
#include "fileio.h"

namespace ebt {

static size_t hashOf(const std::vector<uint8_t>& v) {
  return std::hash<std::string>()(std::string(v.begin(), v.end()));
}

bool SaveBackups::has(const std::vector<uint8_t>& srm) const {
  size_t h = hashOf(srm);
  for (const auto& k : kept_) if (k.second == h) return true;   // 64-bit hash: a repeat
  return false;
}

std::string SaveBackups::labelOf(const std::vector<uint8_t>& srm) const {
  size_t h = hashOf(srm);
  for (const BackupRow& r : rows_) {   // newest first
    auto k = kept_.find(r.id);
    if (k != kept_.end() && k->second == h) return r.label;
  }
  return "";
}

static std::vector<uint8_t> readAll(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void SaveBackups::attach(const std::string& saveDir) {
  dir_ = saveDir + "/backups";
  std::error_code ec;
  std::filesystem::create_directories(dir_, ec);
  rows_.clear();
  kept_.clear();
  // index.txt: one backup a line, newest first: id <tab> time <tab> kind <tab> label
  std::ifstream f(dir_ + "/index.txt");
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream s(line);
    BackupRow r;
    std::string t, kind;
    if (!std::getline(s, r.id, '\t') || !std::getline(s, t, '\t') || !std::getline(s, kind, '\t')) continue;
    std::getline(s, r.label);
    if (r.id.empty() || r.id.find('/') != std::string::npos) continue;
    r.time = std::strtoll(t.c_str(), nullptr, 10);
    r.beforeRestore = kind == "r";
    if (!std::ifstream(path(r.id, ".srm")).good()) continue;   // its save is gone: not offered
    rows_.push_back(r);
  }
  for (const BackupRow& r : rows_)
    if (!r.beforeRestore) kept_[r.id] = hashOf(readAll(path(r.id, ".srm")));
}

std::string SaveBackups::add(const std::vector<uint8_t>& srm, const std::string& label, int64_t time,
                             bool later, bool beforeRestore, const std::vector<uint8_t>& resume) {
  if (dir_.empty() || srm.empty()) return "";
  if (!beforeRestore && has(srm)) return "";
  // The id is the local date and time, with a number added if that second is taken.
  char buf[32];
  std::time_t tt = (std::time_t)time;
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &tt);
#else
  localtime_r(&tt, &tm);
#endif
  std::strftime(buf, sizeof buf, "%Y%m%d-%H%M%S", &tm);
  std::string id = buf;
  for (int n = 2; find(id); n++) id = std::string(buf) + "-" + std::to_string(n);
  std::string data(srm.begin(), srm.end());
  if (later) writeFileAtomicLater(path(id, ".srm"), data);
  else if (!writeFileAtomic(path(id, ".srm"), data)) return "";
  if (!resume.empty()) {
    std::string st(resume.begin(), resume.end());
    if (later) writeFileAtomicLater(path(id, ".st"), std::move(st));
    else writeFileAtomic(path(id, ".st"), st);
  }
  BackupRow r;
  r.id = id; r.time = time; r.label = label; r.beforeRestore = beforeRestore;
  for (char& ch : r.label) if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
  rows_.insert(rows_.begin(), r);
  if (!beforeRestore) kept_[id] = hashOf(srm);
  while ((int)rows_.size() > kKeep) {   // the oldest go
    const BackupRow& old = rows_.back();
    for (const char* ext : {".srm", ".ebt", ".st"}) std::remove(path(old.id, ext).c_str());
    kept_.erase(old.id);
    rows_.pop_back();
  }
  writeIndex(later);
  return id;
}

void SaveBackups::writeIndex(bool later) {
  std::ostringstream f;
  for (const BackupRow& r : rows_)
    f << r.id << '\t' << r.time << '\t' << (r.beforeRestore ? "r" : "s") << '\t' << r.label << '\n';
  if (later) writeFileAtomicLater(dir_ + "/index.txt", f.str());
  else writeFileAtomic(dir_ + "/index.txt", f.str());
}

std::vector<uint8_t> SaveBackups::save(const std::string& id) const {
  return find(id) ? readAll(path(id, ".srm")) : std::vector<uint8_t>();
}

const BackupRow* SaveBackups::find(const std::string& id) const {
  for (const BackupRow& r : rows_) if (r.id == id) return &r;
  return nullptr;
}

}  // namespace ebt
