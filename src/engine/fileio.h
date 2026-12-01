// Crash-safe file writes for saves.
#pragma once
#include <cstddef>
#include <string>

namespace ebt {

// Writes the whole file under a temporary name, makes sure it reached storage, then swaps
// it in for `path` in one step. Whatever happens part-way (a crash, the battery running
// out), `path` holds either the old file or the new one, never a torn mix. Safe to call
// from several threads for the same path: each writes its own temporary file.
bool writeFileAtomic(const std::string& path, const void* data, size_t size);
inline bool writeFileAtomic(const std::string& path, const std::string& text) {
  return writeFileAtomic(path, text.data(), text.size());
}

// The same, done on a background thread in the order asked (waiting for storage can take a
// few milliseconds, which the game's frame cannot spare). A newer write for the same path
// replaces one still waiting.
void writeFileAtomicLater(const std::string& path, std::string data);
// True (once) when the last background write of `path` failed: the caller writes it again.
bool takeWriteFailed(const std::string& path);
// Returns once every write asked for so far has finished.
void waitForWrites();

}  // namespace ebt
