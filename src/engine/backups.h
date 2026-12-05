// Save backups: a copy of the game's save each time it changes, so a playthrough that went
// wrong (a story event that misfired, a file deleted by mistake) can go back to an earlier
// save. Kept in <save dir>/backups: <id>.srm (the save), <id>.ebt (the companion's records
// then), <id>.st (only for "before going back": the moment the player was at), listed in
// index.txt, newest first.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ebt {

struct BackupRow {
  std::string id;       // file stem, e.g. 20261204-143211
  int64_t time = 0;     // seconds since 1970 (UTC)
  std::string label;    // who and where, e.g. "Ness Lv 23, Threed"
  bool beforeRestore = false;   // made just before going back to another backup
};

class SaveBackups {
 public:
  static const int kKeep = 30;   // the newest kept; older ones are deleted

  void attach(const std::string& saveDir);
  const std::vector<BackupRow>& rows() const { return rows_; }
  std::string path(const std::string& id, const char* ext) const { return dir_ + "/" + id + ext; }

  // Keeps `srm` as the newest backup and returns its id, or "" when it is the same save as
  // one already kept (nothing written). beforeRestore entries are always kept, and
  // `resume` (a snapshot, may be empty) goes with them.
  std::string add(const std::vector<uint8_t>& srm, const std::string& label, int64_t time, bool later,
                  bool beforeRestore = false, const std::vector<uint8_t>& resume = {});
  // The save a backup holds (empty if missing or unreadable).
  std::vector<uint8_t> save(const std::string& id) const;
  const BackupRow* find(const std::string& id) const;
  // The label of a kept backup holding this same save, or "".
  std::string labelOf(const std::vector<uint8_t>& srm) const;

 private:
  std::string dir_;
  std::vector<BackupRow> rows_;
  std::map<std::string, size_t> kept_;   // regular backups: id to a hash of the save, to skip repeats
  bool has(const std::vector<uint8_t>& srm) const;   // the same save is already kept
  void writeIndex(bool later);
};

}  // namespace ebt
