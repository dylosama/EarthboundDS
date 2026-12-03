// Read-only views onto the user's ROM and the live game RAM.
// Nothing here embeds game content: names, fonts and sprites are all decoded
// from the ROM image supplied at runtime.
#pragma once
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <map>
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
  double hpRoll = 0, ppRoll = 0;
  int hpTarget = 0;              // where the HP meter is rolling to (changes the moment damage lands)  // the rolling meters as the game shows them, with their fraction
  int offense = 0, defense = 0, speed = 0, guts = 0, luck = 0, vitality = 0, iq = 0;
  uint8_t status[7] = {};
  uint8_t items[kInvSlots] = {};
  uint8_t equip[4] = {};      // inventory slot numbers (1-based), 0 = none
};

// One row of the ROM's item table (39-byte records).
struct ItemInfo {
  int type = 0;          // 0x10/0x11 weapons, 0x14 body, 0x18 arms, 0x1C other gear, 0x20 food, ...
  int cost = 0;          // shop price in dollars
  int who = 0;           // who can use/equip: bit 0 Ness, 1 Paula, 2 Jeff, 3 Poo
  int strength = 0;      // offense for weapons
  int repairIq = 0;      // broken items (type 8): the IQ Jeff needs to fix it
  int repairsTo = 0;     // broken items: what it becomes once fixed
  bool equippable() const { return type >= 0x10 && type < 0x20; }
  bool broken() const { return type == 8; }
};

// An enemy's entry in the ROM's enemy table.
struct EnemyInfo {
  int hp = 0, pp = 0, offense = 0, defense = 0, speed = 0, money = 0, drop = 0;
  int sprite = 0;   // its overworld sprite group (as seen walking about before a fight)
  uint32_t exp = 0;
};

class GameData {
 public:
  bool attach(const uint8_t* rom, size_t romSize, const uint8_t* ram);
  bool valid() const { return rom_ != nullptr; }

  // ROM tables
  const std::string& itemName(int id) const { return itemNames_[id < kNumItems && id >= 0 ? id : 0]; }
  EnemyInfo enemyInfo(int id) const;
  const std::string& enemyName(int id) const { return enemyNames_[id < kNumEnemies && id >= 0 ? id : 0]; }
  int findItem(const std::string& name) const;   // -1 if absent
  ItemInfo itemInfo(int id) const;
  std::vector<int> storage() const;   // Escargo Express storage (the Cheats tab's toolbox lives here)
  std::string itemHelp(int id) const;            // the game's own description of the item
  // The game's default (Don't Care) names: prompt 0..6 = Ness, Paula, Jeff, Poo, King,
  // favourite food, favourite thing; choice 0 is the canon name.
  std::string defaultName(int prompt, int choice = 0) const;
  // Decodes a game text script (dictionary words expanded, control codes dropped).
  std::string decodeScript(size_t fileOffset, int maxBytes = 400, bool trim = true) const;
  int realItemCount() const { return realItems_; }
  // Items Stats > Items counts: one entry per name (the six Lucky sandwiches are one), and only
  // ones a playthrough can give (shops, presents, drops, gifts); the rest join once held.
  int itemRep(int id) const { return id > 0 && id < kNumItems ? itemRep_[id] : 0; }
  bool itemObtainable(int id) const;
  bool itemGroupObtainable(int rep) const { return rep > 0 && rep < kNumItems && groupObtainable_[rep]; }
  int realEnemyCount() const { return realEnemies_; }
  // A PSI ability (the PSI table's index, as battle PSI menus store it) as the game names
  // it with its level letter, e.g. "PSI Fire [" (the font draws [ \ ] ^ _ as alpha..omega).
  std::string psiLabel(int ability) const;
  // What a PSI ability costs in PP (-1 if not known).
  int psiCost(int ability) const;
  // Tests: every piece of game text in the ROM, lowercase letters and digits only (dictionary
  // words expanded, control codes skipped), for checking mission text triggers.
  std::string textCorpus() const;
  // Experience still needed for the next level (-1 at the top level or if unknown).
  int expToNext(const CharInfo& ci) const;
  std::string petName() const;
  std::string decodeScriptPublic(size_t off) const { return decodeScript(off); }   // tests   // the name the player gave the dog ($9819)
  bool itemIsReal(int id) const { return id > 0 && id < kNumItems && !itemNames_[id].empty() && itemNames_[id] != "Null"; }
  bool enemyIsReal(int id) const { return id > 0 && id < kNumEnemies && !enemyNames_[id].empty(); }
  bool enemyIsBoss(int id) const;
  // The compendium: an enemy (any entry of its name) the game lets you fight at all (not a
  // party ally or an unused entry), and one whose every chance has passed for good.
  bool enemyInGame(int id) const;
  bool enemyMissable(int id) const;   // can vanish (then meeting it is enough)
  bool enemyGone(int id) const;       // vanished, as things stand now
  // The same enemy listed more than once shares one kind: the id of its first entry (0 if none).
  int enemyKind(int id) const { return id > 0 && id < (int)enemyKind_.size() ? enemyKind_[id] : 0; }   // the enemy table's boss flag (no running away)
  const Font& font() const { return font_; }
  // Overworld sprite frame: group id, direction 0=up 1=right 2=down 3=left, step 0/1
  const Image& sprite(int group, int dir, int step);
  // An enemy as it looks in battle (from the ROM's compressed battle sprites); empty if
  // it has none.
  const Image& battleSprite(int enemyId);

  // Where a world point is reached from: the point itself, then the door that leads
  // into its room, then the door into that one, and so on (up to a few hops), so an
  // indoor destination can be shown at its building's entrance when you are outside.
  std::vector<std::pair<int, int>> entranceChain(int x, int y) const;
  // Every door / staircase link in the game: (sx, sy) where it is, (dx, dy) where it leads (world pixels).
  struct DoorLink { int sx, sy, dx, dy; };
  std::vector<DoorLink> doorLinks() const { std::vector<DoorLink> v; for (auto& d : doors_) v.push_back({d.sx, d.sy, d.dx, d.dy}); return v; }
  // The map sector (256x128 world pixels) a point is in: its tileset and palette as one
  // byte (tileset << 3 | palette), -1 off the map. Buildings packed side by side indoors
  // use different ones, so this tells two touching rooms of different buildings apart.
  int sectorStyle(int wx, int wy) const;
  // The same sector's music zone (the game's per-sector music table), -1 off the map.
  // Each town, road, cave and dungeon of the world has its own (see areas.h).
  int sectorMusic(int wx, int wy) const;
  // Map palettes that the game swaps for another while an event flag says so (Onett's
  // first night): the flag, and both palettes' colours (map palette slots 2..7, colour 0
  // of each holds the game's own settings and is left out).
  struct PaletteVariant { int flag; bool baseWhenSet; std::vector<uint16_t> base, alt; };
  const std::vector<PaletteVariant>& paletteVariants() const { return palVariants_; }
  // The whole overworld as the ROM lays it out, at map resolution (one pixel of each 4x4
  // world block, as the map recorder samples the screen): 0x00RRGGBB, -1 off the map.
  // For the Map tab with its fog turned off. A place with a day/night palette pair shows
  // the one `flag` (an event flag reader) picks. Worked out a chunk at a time.
  int32_t romMapPixel(int mx, int my, const std::function<bool(int)>& flag);

  // The photographer's 32 spots, in the order of his photos: the event flag the game sets
  // once that photo is taken, and where it is (world pixels).
  struct PhotoSpot { int flag, x, y; };
  const std::vector<PhotoSpot>& photoSpots() const { return photos_; }
  // PSI Teleport's destinations: the name the game lists, the event flag that unlocks it
  // (set on a visit), and where it leads (world pixels).
  struct TeleportDest { std::string name; int flag, x, y; };
  const std::vector<TeleportDest>& teleportDests() const { return teleports_; }

  // live RAM
  int partyCount() const;
  int partyMember(int slot) const;               // character/NPC id, 0 = empty
  CharInfo character(int id) const;              // id 1..4
  uint32_t money() const;
  uint32_t bank() const;
  int posX() const;
  int posY() const;
  bool eventFlag(int n) const;
  // Teleport Ness has learned (the game state's party PSI bits, $9839): 1 = alpha, 2 = beta, 3 = both.
  int teleportKnown() const { return ram_ ? (ram_[0x9839] & 1) | (ram_[0x9839] >> 2 & 2) : 0; }
  const uint8_t* ram() const { return ram_; }

 private:
  std::string decodeText(const uint8_t* p, int maxLen) const;
  const uint8_t* rom_ = nullptr;
  size_t romSize_ = 0;
  const uint8_t* ram_ = nullptr;
  std::vector<PaletteVariant> palVariants_;
  // romMapPixel: the map tiles (32x32 world px each), each tileset's graphics and
  // arrangements, and the colour slot of every map pixel by chunk (0xff: transparent).
  struct RomTileset { bool tried = false; std::vector<uint8_t> gfx, arr; };
  std::vector<uint16_t> romTiles_;
  RomTileset romTilesets_[32];
  std::unordered_map<int, std::vector<uint8_t>> romChunks_;
  int romVariant_[256];   // per sector style: its palette pair in palVariants_ (-1 none, -2 not looked up)
  const RomTileset& romTileset(int ts);
  std::vector<PhotoSpot> photos_;
  std::vector<TeleportDest> teleports_;
  std::vector<std::string> itemNames_, enemyNames_;
  int realItems_ = 0, realEnemies_ = 0;
  int itemRep_[kNumItems] = {};
  bool groupObtainable_[kNumItems] = {};
  std::vector<int> enemyKind_;
  Font font_;
  struct Door { int sx, sy, dx, dy; };   // world pixels: where the door is, where it leads
  std::vector<Door> doors_;
  std::vector<Image> spriteCache_;
  std::vector<int> spriteKey_;
  std::map<int, Image> battleSprites_;
};

}  // namespace ebt
