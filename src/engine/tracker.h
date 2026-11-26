// Persistent companion data that the original game does not keep: playtime,
// items ever held, enemies met, and guide progress. Stored next to the save.
#pragma once
#include <bitset>
#include <cstdint>
#include <set>
#include <string>
#include "gamedata.h"

namespace ebt {

struct Tracker {
  uint64_t playFrames = 0;
  std::bitset<256> itemsHeld;
  std::bitset<256> enemiesSeen;
  std::bitset<8> membersJoined;      // by character id
  int maxLevel = 0;
  std::set<std::string> done;        // guide objective ids completed (auto-latched or ticked)
  bool dirty = false;

  void update(const GameData& g);    // call once per game frame
  bool load(const std::string& path);
  bool save(const std::string& path);
  int itemsHeldCount(const GameData& g) const;
  int enemiesSeenCount(const GameData& g) const;
};

}  // namespace ebt
