// Read-only views onto the user's ROM and the live game RAM.
// Nothing here embeds game content: names, fonts and sprites are all decoded
// from the ROM image supplied at runtime.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "canvas.h"

namespace ebt {

enum { kNumItems = 254, kNumEnemies = 231, kMaxParty = 6, kInvSlots = 14 };

struct CharInfo {
  int id = 0;                 // 1..4 playable
  std::string name;
  int level = 0;
  uint32_t exp = 0;
  int hp = 0, maxHp = 0, pp = 0, maxPp = 0;
  int offense = 0, defense = 0, speed = 0, guts = 0, luck = 0, vitality = 0, iq = 0;
  uint8_t status[7] = {};
  uint8_t items[kInvSlots] = {};
  uint8_t equip[4] = {};      // inventory slot numbers (1-based), 0 = none
};

class GameData {
 public:
  bool attach(const uint8_t* rom, size_t romSize, const uint8_t* ram);
  bool valid() const { return rom_ != nullptr; }

  // ROM tables
  const std::string& itemName(int id) const { return itemNames_[id < kNumItems && id >= 0 ? id : 0]; }
  const std::string& enemyName(int id) const { return enemyNames_[id < kNumEnemies && id >= 0 ? id : 0]; }
  int findItem(const std::string& name) const;   // -1 if absent
  int realItemCount() const { return realItems_; }
  int realEnemyCount() const { return realEnemies_; }
  bool itemIsReal(int id) const { return id > 0 && id < kNumItems && !itemNames_[id].empty() && itemNames_[id] != "Null"; }
  bool enemyIsReal(int id) const { return id > 0 && id < kNumEnemies && !enemyNames_[id].empty(); }
  const Font& font() const { return font_; }
  // Overworld sprite frame: group id, direction 0=up 1=right 2=down 3=left, step 0/1
  const Image& sprite(int group, int dir, int step);

  // live RAM
  int partyCount() const;
  int partyMember(int slot) const;               // character/NPC id, 0 = empty
  CharInfo character(int id) const;              // id 1..4
  uint32_t money() const;
  uint32_t bank() const;
  int posX() const;
  int posY() const;
  bool eventFlag(int n) const;
  const uint8_t* ram() const { return ram_; }

 private:
  std::string decodeText(const uint8_t* p, int maxLen) const;
  const uint8_t* rom_ = nullptr;
  size_t romSize_ = 0;
  const uint8_t* ram_ = nullptr;
  std::vector<std::string> itemNames_, enemyNames_;
  int realItems_ = 0, realEnemies_ = 0;
  Font font_;
  std::vector<Image> spriteCache_;
  std::vector<int> spriteKey_;
};

}  // namespace ebt
