#include "gamedata.h"
#include <cstring>

namespace ebt {

// File offsets in the US ROM (HiROM: file offset = SNES address - 0xC00000).
static const size_t kItemTable = 0x155000;        // 39-byte records, name[25] first
static const size_t kEnemyTable = 0x159589;       // 94-byte records, name[25] at +1
static const size_t kFontWidths = 0x210C7A;       // 96 bytes, then 96 * 32 bytes of glyphs
static const size_t kSpriteGroups = 0x2F133F;     // 4-byte pointers
static const size_t kSpritePalettes = 0x030000;   // 8 * 16 colours
// WRAM
static const int kCharStruct = 0x99CE, kCharSize = 95;
static const int kMoney = 0x9831, kBank = 0x9835;
static const int kPartyMembers = 0x986F;
static const int kPosX = 0x9877, kPosY = 0x987B;
static const int kEventFlags = 0x9C08;

static uint16_t rd16(const uint8_t* p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

std::string GameData::decodeText(const uint8_t* p, int maxLen) const {
  std::string s;
  for (int i = 0; i < maxLen && p[i]; i++) {
    int c = p[i] - 0x30;
    s += (c >= 0x20 && c < 0x80) ? (char)c : '?';
  }
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

bool GameData::attach(const uint8_t* rom, size_t romSize, const uint8_t* ram) {
  if (romSize < 0x300000 || memcmp(rom + 0xFFC0, "EARTH BOUND", 11) != 0) return false;
  rom_ = rom; romSize_ = romSize; ram_ = ram;
  itemNames_.resize(kNumItems); enemyNames_.resize(kNumEnemies);
  realItems_ = realEnemies_ = 0;
  for (int i = 0; i < kNumItems; i++) {
    itemNames_[i] = decodeText(rom + kItemTable + 39 * i, 25);
    if (itemIsReal(i)) realItems_++;
  }
  for (int i = 0; i < kNumEnemies; i++) {
    enemyNames_[i] = decodeText(rom + kEnemyTable + 94 * i + 1, 25);
    if (i == 0 || enemyNames_[i] == "null") enemyNames_[i].clear();
    if (enemyIsReal(i)) realEnemies_++;
  }
  memcpy(font_.width, rom + kFontWidths, 96);
  memcpy(font_.glyph, rom + kFontWidths + 96, 96 * 32);
  font_.loaded = true;
  spriteCache_.clear(); spriteKey_.clear();
  return true;
}

int GameData::findItem(const std::string& name) const {
  for (int i = 1; i < kNumItems; i++) if (itemNames_[i] == name) return i;
  return -1;
}

const Image& GameData::sprite(int group, int dir, int step) {
  int key = group * 8 + dir * 2 + step;
  for (size_t i = 0; i < spriteKey_.size(); i++) if (spriteKey_[i] == key) return spriteCache_[i];
  Image im;
  uint32_t ptr = rd32(rom_ + kSpriteGroups + 4 * group);
  size_t o = ptr - 0xC00000;
  if (ptr >= 0xC00000 && o + 9 + 32 < romSize_) {
    int h = rom_[o], w = rom_[o + 1] >> 4, palIdx = (rom_[o + 3] >> 1) & 7, bank = rom_[o + 8];
    uint16_t fp = rd16(rom_ + o + 9 + 2 * (dir * 2 + step));
    size_t gfx = (((size_t)bank << 16) | (fp & 0xFFFC)) - 0xC00000;
    bool flip = fp & 1;
    uint32_t pal[16];
    for (int i = 0; i < 16; i++) {
      uint16_t v = rd16(rom_ + kSpritePalettes + 32 * palIdx + 2 * i);
      int r = v & 31, g = (v >> 5) & 31, b = (v >> 10) & 31;
      pal[i] = 0x01000000 | ((r << 3 | r >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
    }
    im.w = w * 8; im.h = h * 8; im.px.assign(im.w * im.h, 0);
    if (gfx + (size_t)w * h * 32 <= romSize_)
      for (int ty = 0; ty < h; ty++)
        for (int tx = 0; tx < w; tx++) {
          const uint8_t* t = rom_ + gfx + 32 * (ty * w + tx);
          for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
              int s = 7 - x;
              int c = ((t[2 * y] >> s) & 1) | ((t[2 * y + 1] >> s) & 1) << 1 |
                      ((t[16 + 2 * y] >> s) & 1) << 2 | ((t[17 + 2 * y] >> s) & 1) << 3;
              if (!c) continue;
              int px = tx * 8 + x;
              if (flip) px = im.w - 1 - px;
              im.px[(ty * 8 + y) * im.w + px] = pal[c];
            }
        }
  }
  spriteKey_.push_back(key);
  spriteCache_.push_back(std::move(im));
  return spriteCache_.back();
}

int GameData::partyMember(int slot) const { return (slot >= 0 && slot < kMaxParty) ? ram_[kPartyMembers + slot] : 0; }
int GameData::partyCount() const { int n = 0; for (int i = 0; i < kMaxParty; i++) if (partyMember(i)) n++; return n; }
uint32_t GameData::money() const { return rd32(ram_ + kMoney); }
uint32_t GameData::bank() const { return rd32(ram_ + kBank); }
int GameData::posX() const { return rd16(ram_ + kPosX); }
int GameData::posY() const { return rd16(ram_ + kPosY); }
bool GameData::eventFlag(int n) const { return n > 0 && (ram_[kEventFlags + ((n - 1) >> 3)] >> ((n - 1) & 7)) & 1; }

CharInfo GameData::character(int id) const {
  CharInfo c;
  if (id < 1 || id > 4) return c;
  const uint8_t* p = ram_ + kCharStruct + kCharSize * (id - 1);
  c.id = id;
  c.name = decodeText(p, 5);
  c.level = p[5];
  c.exp = rd32(p + 6) & 0xFFFFFF;
  c.maxHp = rd16(p + 10); c.maxPp = rd16(p + 12);
  memcpy(c.status, p + 14, 7);
  c.offense = p[21]; c.defense = p[22]; c.speed = p[23]; c.guts = p[24];
  c.luck = p[25]; c.vitality = p[26]; c.iq = p[27];
  memcpy(c.items, p + 35, kInvSlots);
  memcpy(c.equip, p + 49, 4);
  c.hp = rd16(p + 69); c.pp = rd16(p + 75);
  return c;
}

}  // namespace ebt
