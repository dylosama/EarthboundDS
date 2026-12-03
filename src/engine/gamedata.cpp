#include "gamedata.h"
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace ebt {

// File offsets in the US ROM (HiROM: file offset = SNES address - 0xC00000).
static const size_t kItemTable = 0x155000;        // 39-byte records, name[25] first
static const size_t kEnemyTable = 0x159589;       // 94-byte records, name[25] at +1
static const size_t kFontWidths = 0x210C7A;       // 96 bytes, then 96 * 32 bytes of glyphs
static const size_t kSpriteGroups = 0x2F133F;     // 4-byte pointers
static const size_t kSpritePalettes = 0x030000;   // 8 * 16 colours
// Door lists per 256x256 area (32 x 40 areas): 1280 four-byte pointers to a count,
// then 5-byte entries (y, x in 8-px tiles within the area, type, 16-bit pointer into
// bank CF). Type 2 is a door to another place; its record holds the destination y
// and x in 8-px tiles at +6 and +8.
static const size_t kDoorAreas = 0x100000;
static const size_t kPhotoTable = 0x212F8A;      // 32 * 62 bytes: flag, x and y in 8-px tiles, ...
static const size_t kTeleportTable = 0x157880;   // 16 * 31 bytes: name[25], flag, x, y (8-px tiles)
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
  for (int i = 0; i < kNumItems; i++) {
    itemRep_[i] = i;
    for (int j = 1; j < i; j++) if (itemIsReal(i) && itemNames_[j] == itemNames_[i]) { itemRep_[i] = j; break; }
  }
  for (int i = 0; i < kNumItems; i++) groupObtainable_[i] = false;
  for (int i = 1; i < kNumItems; i++) if (itemObtainable(i)) groupObtainable_[itemRep_[i]] = true;
  for (int i = 0; i < kNumEnemies; i++) {
    enemyNames_[i] = decodeText(rom + kEnemyTable + 94 * i + 1, 25);
    if (i == 0 || enemyNames_[i] == "null") enemyNames_[i].clear();
  }
  // The table repeats some enemies (bosses met twice): one kind per name, the first entry.
  enemyKind_.assign(kNumEnemies, 0);
  for (int i = 1; i < kNumEnemies; i++) {
    if (!enemyIsReal(i)) continue;
    enemyKind_[i] = i;
    for (int j = 1; j < i; j++) if (enemyKind_[j] == j && enemyNames_[j] == enemyNames_[i]) { enemyKind_[i] = j; break; }
    if (enemyKind_[i] == i) realEnemies_++;
  }
  photos_.clear();
  for (int i = 0; i < 32; i++) {
    const uint8_t* e = rom + kPhotoTable + 62 * i;
    photos_.push_back({rd16(e), rd16(e + 2) * 8, rd16(e + 4) * 8});
  }
  teleports_.clear();
  for (int i = 0; i < 16; i++) {
    const uint8_t* e = rom + kTeleportTable + 31 * i;
    std::string name = decodeText(e, 25);
    if (!name.empty() && rd16(e + 25)) teleports_.push_back({name, rd16(e + 25), rd16(e + 27) * 8, rd16(e + 29) * 8});
  }
  memcpy(font_.width, rom + kFontWidths, 96);
  memcpy(font_.glyph, rom + kFontWidths + 96, 96 * 32);
  font_.loaded = true;
  spriteCache_.clear(); spriteKey_.clear();
  doors_.clear();
  for (int k = 0; k < 1280; k++) {
    const uint8_t* a = rom_ + kDoorAreas + 4 * k;
    uint32_t p = a[0] | a[1] << 8 | a[2] << 16;
    if (p < 0xC00000 || p - 0xC00000 + 2 >= romSize_) continue;
    size_t o = p - 0xC00000;
    int n = rd16(rom_ + o);
    o += 2;
    for (int i = 0; i < n && i < 64 && o + 5 <= romSize_; i++, o += 5) {
      if (rom_[o + 2] != 2) continue;
      size_t d = 0x0F0000 + rd16(rom_ + o + 3);
      if (d + 10 > romSize_) continue;
      Door door;
      door.sx = (k % 32) * 256 + rom_[o + 1] * 8;
      door.sy = (k / 32) * 256 + rom_[o] * 8;
      door.dy = (rd16(rom_ + d + 6) & 0x3fff) * 8;
      door.dx = (rd16(rom_ + d + 8) & 0x3fff) * 8;
      doors_.push_back(door);
    }
  }
  // Map palettes (0xC0 bytes each, bank DA): colour 0 of the first two slots holds an event
  // flag and the palette the game shows instead while that flag says so.
  palVariants_.clear();
  romTiles_.clear(); romChunks_.clear();
  for (auto& t : romTilesets_) t = RomTileset();
  {
    const size_t lo = 0x1A0000, hi = 0x1B0000, step = 0xC0, phase = 0x1A7FA7 % step;
    auto colours = [&](size_t a) {
      std::vector<uint16_t> v;
      for (int s = 0; s < 6; s++) for (int c = 1; c < 16; c++) v.push_back(rd16(rom_ + a + s * 32 + c * 2));
      return v;
    };
    for (size_t a = lo + (phase + step - lo % step) % step; a + step <= hi && hi <= romSize_; a += step) {
      int f = rd16(rom_ + a), p = rd16(rom_ + a + 32);
      size_t t = lo | (size_t)p;
      if (!f || (f & 0x7fff) >= 0x400 || p < 0x8000 || t == a || t + step > hi || (t > a ? t - a : a - t) % step) continue;
      PaletteVariant pv;
      pv.flag = f & 0x7fff;
      pv.baseWhenSet = !(f & 0x8000);
      pv.base = colours(a);
      pv.alt = colours(t);
      palVariants_.push_back(std::move(pv));
    }
  }
  return true;
}

int GameData::sectorMusic(int wx, int wy) const {
  if (!rom_ || wx < 0 || wy < 0 || wx >= 8192 || wy >= 10240) return -1;
  return rom_[0x1CD637 + (wy / 128) * 32 + wx / 256];
}

int GameData::sectorStyle(int wx, int wy) const {
  if (!rom_ || wx < 0 || wy < 0 || wx >= 8192 || wy >= 10240) return -1;
  return rom_[0x17A800 + (wy / 128) * 32 + wx / 256];
}

static bool ebDecompress(const uint8_t* rom, size_t romSize, size_t p, std::vector<uint8_t>& out, size_t maxLen);

// The overworld from the ROM. The map is 256 x 320 tiles of 32x32 world pixels: each tile's
// low byte in eight interleaved row tables (pointers at C0:A1DB), its two high bits packed
// four rows to a byte at 0x175000 (rows 0-3) and 0x3000 bytes on (rows 4-7). A sector's
// style (sectorStyle) names its map tileset and palette; the tileset table (EF:101B) gives
// the graphics set, whose 4bpp tiles (EF:105B) and 4x4 arrangements (EF:10AB) are
// compressed; palettes (EF:10FB, 0xC0 bytes each, colours in slots 2..7).
const GameData::RomTileset& GameData::romTileset(int ts) {
  RomTileset& t = romTilesets_[ts & 31];
  if (t.tried) return t;
  t.tried = true;
  auto ptr = [&](size_t tab) { size_t a = tab + (size_t)ts * 4; return a + 3 <= romSize_ ? (size_t)(rom_[a] | rom_[a + 1] << 8 | rom_[a + 2] << 16) : 0; };
  size_t g = ptr(0x2F105B), a = ptr(0x2F10AB);
  if (g < 0xC00000 || a < 0xC00000) return t;
  if (!ebDecompress(rom_, romSize_, g - 0xC00000, t.gfx, 0x10000)) t.gfx.clear();
  if (!ebDecompress(rom_, romSize_, a - 0xC00000, t.arr, 0x10000)) t.arr.clear();
  return t;
}

int32_t GameData::romMapPixel(int mx, int my, const std::function<bool(int)>& flag) {
  const int kW = 256, kH = 320;
  if (!rom_ || mx < 0 || my < 0 || mx >= kW * 8 || my >= kH * 8 || romSize_ < 0x300000) return -1;
  if (romTiles_.empty()) {
    romTiles_.assign(kW * kH, 0);
    size_t tab = (size_t)(rom_[0xA1DB] | rom_[0xA1DC] << 8 | rom_[0xA1DD] << 16);
    if (tab < 0xC00000) return -1;
    tab -= 0xC00000;
    size_t rows[8];
    for (int r = 0; r < 8; r++) rows[r] = (size_t)(rom_[tab + r * 4] | rom_[tab + r * 4 + 1] << 8 | rom_[tab + r * 4 + 2] << 16) - 0xC00000;
    for (int i = 0; i < kH; i++) {
      size_t o = rows[i % 8] + (size_t)(i >> 3) * 256;
      for (int j = 0; j < kW && o + j < romSize_; j++) romTiles_[i * kW + j] = rom_[o + j];
    }
    size_t k = 0x175000;
    for (int i = 0; i < kH / 8; i++)
      for (int j = 0; j < kW; j++, k++)
        for (int r = 0; r < 4; r++) {
          romTiles_[((i << 3) | r) * kW + j] |= ((rom_[k] >> (2 * r)) & 3) << 8;
          romTiles_[((i << 3) | (4 + r)) * kW + j] |= ((rom_[k + 0x3000] >> (2 * r)) & 3) << 8;
        }
    for (int& v : romVariant_) v = -2;
  }
  const int S = 4, C = 128;   // world px per map px; map px per chunk side
  int key = (my / C) * 64 + mx / C;
  auto it = romChunks_.find(key);
  if (it == romChunks_.end()) {
    std::vector<uint8_t> ch(C * C, 0xff);
    for (int y = 0; y < C; y++)
      for (int x = 0; x < C; x++) {
        int wx = ((mx / C) * C + x) * S, wy = ((my / C) * C + y) * S;
        if (wx >= kW * 32 || wy >= kH * 32) continue;
        int st = sectorStyle(wx, wy);
        if (st < 0) continue;
        size_t mtab = 0x2F101B + (size_t)(st >> 3) * 2;
        const RomTileset& ts = romTileset(rom_[mtab] | rom_[mtab + 1] << 8);
        int t = romTiles_[(wy >> 5) * kW + (wx >> 5)];
        size_t ai = ((size_t)t * 16 + ((wy >> 3) & 3) * 4 + ((wx >> 3) & 3)) * 2;
        if (ai + 1 >= ts.arr.size()) continue;
        int e = ts.arr[ai] | ts.arr[ai + 1] << 8;
        int px = wx & 7, py = wy & 7;
        if (e & 0x4000) px = 7 - px;
        if (e & 0x8000) py = 7 - py;
        size_t b = (size_t)(e & 0x3ff) * 32 + py * 2;
        if (b + 17 >= ts.gfx.size()) continue;
        int bit = 7 - px;
        int ci = (ts.gfx[b] >> bit & 1) | (ts.gfx[b + 1] >> bit & 1) << 1 | (ts.gfx[b + 16] >> bit & 1) << 2 | (ts.gfx[b + 17] >> bit & 1) << 3;
        int sp = ((e >> 10) & 7) - 2;
        if (ci && sp >= 0) ch[y * C + x] = (uint8_t)(sp * 16 + ci);
      }
    it = romChunks_.emplace(key, std::move(ch)).first;
  }
  int slot = it->second[(my % C) * C + mx % C];
  if (slot == 0xff) return 0;   // transparent: the black backdrop (the void around rooms)
  int st = sectorStyle(mx * S, my * S);
  if (st < 0) return -1;
  size_t ptab = 0x2F10FB + (size_t)(st >> 3) * 4;
  size_t pal = (size_t)(rom_[ptab] | rom_[ptab + 1] << 8 | rom_[ptab + 2] << 16);
  if (pal < 0xC00000) return -1;
  pal = pal - 0xC00000 + (size_t)(st & 7) * 0xC0;
  if (pal + 0xC0 > romSize_) return -1;
  int s = slot >> 4, c = slot & 15;
  uint16_t v = rd16(rom_ + pal + s * 32 + c * 2);
  // A day/night pair (Onett's first night): the palette the game shows now.
  int& vi = romVariant_[st & 255];
  if (vi == -2) {
    vi = -1;
    for (size_t i = 0; i < palVariants_.size() && vi < 0; i++) {
      int same = 0;
      for (int q = 0; q < 6; q++) for (int r = 1; r < 16; r++) same += rd16(rom_ + pal + q * 32 + r * 2) == palVariants_[i].base[q * 15 + r - 1];
      if (same >= 85) vi = (int)i;
    }
  }
  if (vi >= 0 && flag) {
    const PaletteVariant& pv = palVariants_[vi];
    if (flag(pv.flag) != pv.baseWhenSet) v = pv.alt[s * 15 + c - 1];
  }
  int r = v & 31, g = v >> 5 & 31, bl = v >> 10 & 31;
  return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (bl << 3 | bl >> 2);
}

static const size_t kTextDict = 0x08CDED;         // 768 four-byte pointers to dictionary words


ItemInfo GameData::itemInfo(int id) const {
  ItemInfo it;
  if (!rom_ || id <= 0 || id >= kNumItems) return it;
  const uint8_t* p = rom_ + kItemTable + 39 * id;
  it.type = p[25];
  it.cost = rd16(p + 26);
  it.who = p[28] & 0x0f;
  it.strength = p[31];
  if (it.type == 8) { it.repairIq = p[32]; it.repairsTo = p[33]; }   // as Jeff's repair reads them (C3F1EC)
  return it;
}

std::vector<int> GameData::storage() const {   // Escargo Express: 36 item ids at 7E:984B, packed, 0 ends
  std::vector<int> v;
  if (!ram_) return v;
  for (int i = 0; i < 36 && ram_[0x984B + i]; i++) v.push_back(ram_[0x984B + i]);
  return v;
}

std::string GameData::decodeScript(size_t off, int maxBytes, bool trim) const {
  std::string s;
  for (int n = 0; n < maxBytes && off < romSize_; n++) {
    uint8_t b = rom_[off++];
    if (b == 0x02) break;                                  // end of text
    if (b >= 0x50 && b < 0xB0) { char c = (char)(b - 0x30); s += c == '@' ? ' ' : c; continue; }
    if (b >= 0x15 && b <= 0x17 && off < romSize_) {        // dictionary word
      int k = (b - 0x15) * 256 + rom_[off++];
      size_t a = kTextDict + 4 * k;
      size_t w = (((size_t)rom_[a + 2] & 0x3f) << 16) | (rom_[a + 1] << 8) | rom_[a];
      for (int i = 0; i < 40 && w + i < romSize_ && rom_[w + i]; i++) {
        uint8_t d = rom_[w + i];
        if (d >= 0x50 && d < 0xB0) { char c = (char)(d - 0x30); s += c == '@' ? ' ' : c; }
      }
      continue;
    }
    if (b == 0x00 || b == 0x01 || b == 0x03) { if (!s.empty() && s.back() != ' ') s += ' '; continue; }
    if (b == 0x13 || b == 0x14) continue;                  // wait for a button: nothing to show
    if (b == 0x1C && off + 1 < romSize_ && rom_[off] == 0x05) {   // insert an item name
      s += itemName(rom_[off + 1]);
      off += 2;
      continue;
    }
    if ((b == 0x08 || b == 0x0A) && off + 4 <= romSize_) {  // call / jump to another script
      uint32_t ptr = rd32(rom_ + off);
      off += 4;
      if (ptr >= 0xC00000 && maxBytes > 40) s += decodeScript(ptr - 0xC00000, maxBytes / 2, false);   // keep its last space: "about " + "6"
      if (b == 0x0A) break;
      continue;
    }
    break;   // other control codes carry arguments we do not need here
  }
  while (trim && !s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

// 7 prompts x 7 names, 6 bytes each (zero-padded), in the order the naming screens ask.
static const size_t kDefaultNames = 0x15F4CF;

std::string GameData::defaultName(int prompt, int choice) const {
  if (!rom_ || prompt < 0 || prompt > 6 || choice < 0 || choice > 6) return "";
  return decodeText(rom_ + kDefaultNames + 42 * prompt + 6 * choice, 6);
}

std::string GameData::itemHelp(int id) const {
  if (!rom_ || id <= 0 || id >= kNumItems) return "";
  uint32_t ptr = rd32(rom_ + kItemTable + 39 * id + 35);
  if (ptr < 0xC00000) return "";
  std::string s = decodeScript(ptr - 0xC00000);
  if (!s.empty() && s[0] == ' ') s.erase(0, 1);
  if (!s.empty() && s[0] == '<') {   // descriptions open by echoing "<Item name>"
    size_t e = s.find('>');
    if (e != std::string::npos) s.erase(0, e + 1);
  }
  while (!s.empty() && s[0] == ' ') s.erase(0, 1);
  std::string o;   // collapse runs of spaces
  for (char ch : s) if (!(ch == ' ' && !o.empty() && o.back() == ' ')) o += ch;
  return o;
}

std::vector<std::pair<int, int>> GameData::entranceChain(int x, int y) const {
  std::vector<std::pair<int, int>> chain{{x, y}};
  for (int hop = 0; hop < 4; hop++) {
    // the door whose destination is closest to the point leads into its room
    const Door* best = nullptr;
    long bestD = 360L * 360L;
    for (auto& d : doors_) {
      long dx = d.dx - x, dy = d.dy - y, dd = dx * dx + dy * dy;
      if (dd < bestD) { bestD = dd; best = &d; }
    }
    if (!best) break;
    x = best->sx; y = best->sy;
    bool seen = false;
    for (auto& p : chain) seen = seen || (std::abs(p.first - x) < 64 && std::abs(p.second - y) < 64);
    if (seen) break;
    chain.push_back({x, y});
  }
  return chain;
}

bool GameData::enemyIsBoss(int id) const {
  return enemyIsReal(id) && rom_ && rom_[kEnemyTable + 94 * id + 86] == 1;
}

EnemyInfo GameData::enemyInfo(int id) const {
  EnemyInfo e;
  if (!rom_ || id <= 0 || id >= kNumEnemies) return e;
  const uint8_t* p = rom_ + kEnemyTable + 94 * id;
  auto w = [&](int o) { return (int)(p[o] | p[o + 1] << 8); };
  e.hp = w(33); e.pp = w(35);
  e.exp = p[37] | p[38] << 8 | (uint32_t)p[39] << 16 | (uint32_t)p[40] << 24;
  e.money = w(41); e.offense = w(56); e.defense = w(58); e.speed = p[60];
  e.drop = p[88];
  e.sprite = w(30);
  return e;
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
// Every enemy entry some battle can bring: the map's spawn groups and the scripted battles
// (text code 1F 23), worked out from the game's placement and battle-group tables.
// Named items no playthrough is sure to give, worked out from the ROM's shop table (66 x 7 at
// 0x1576B2), its item boxes (NPC table type 2), the drops of every fightable enemy, scripted gifts
// (text codes 1D 00 / 1D 0E) and Jeff's repairs: the letters (mail, not certain), Temporary
// goods and Video relaxant (unused), and four whose only script hit looked like data. They
// still count once held.
static const uint8_t kNotCounted[] = {36, 134, 141, 158, 167, 173, 179, 203, 249};
bool GameData::itemObtainable(int id) const {
  if (!itemIsReal(id)) return false;
  for (uint8_t n : kNotCounted) if (n == id) return false;
  return true;
}

static const uint8_t kFightable[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159, 195, 209, 210, 211, 212, 214, 216, 218, 222, 223, 224, 225, 226, 227, 228};
// Enemies that spawn only while an event flag is clear (the map switches its spawn list once
// it is set) or only in a place you cannot go back to. Flag -1: Magicant (gone once Ness has
// Teleport beta, learned as it ends); 75: Moonside (gone once Mani Mani falls).
struct GoneRule { int id, flag; };
static const GoneRule kGone[] = {
    {13, 126}, {85, 126},                                  // the base under the stone circle
    {30, 71}, {76, 71}, {77, 71}, {78, 71}, {98, 71}, {108, 71}, {122, 71}, {157, 71}, {158, 71},   // Threed's night
    {38, 282}, {56, 282},                                  // the gold mine
    {48, 17}, {72, 17},                                    // the Pyramid
    {124, 75},                                             // Moonside
    {17, -1}, {44, -1}, {97, -1}, {115, -1}, {138, -1}, {195, -1},   // Magicant
};

bool GameData::enemyInGame(int id) const {
  int k = enemyKind(id);
  if (!k) return false;
  for (uint8_t f : kFightable) if (enemyKind(f) == k) return true;
  return false;
}

static const GoneRule* goneRule(int id) {
  for (auto& r : kGone) if (r.id == id) return &r;
  return nullptr;
}

bool GameData::enemyMissable(int id) const {
  int k = enemyKind(id);
  for (uint8_t f : kFightable) if (enemyKind(f) == k && goneRule(f)) return true;
  return false;
}

bool GameData::enemyGone(int id) const {
  int k = enemyKind(id);
  if (!k || !ram_) return false;
  bool any = false;
  for (uint8_t f : kFightable) {
    if (enemyKind(f) != k) continue;
    any = true;
    const GoneRule* r = goneRule(f);
    if (!r) return false;   // some entry of it can still be met
    bool gone = r->flag < 0 ? (teleportKnown() & 2) != 0 : eventFlag(r->flag);
    if (!gone) return false;
  }
  return any;
}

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
  for (auto& e : c.equip) if (e > kInvSlots) e = 0;   // only a goods slot (odd RAM: nothing worn)
  c.hp = rd16(p + 69); c.pp = rd16(p + 75);
  c.hpTarget = rd16(p + 71);
  c.hpRoll = c.hp + p[68] / 256.0; c.ppRoll = c.pp + p[74] / 256.0;   // +68/+74: the meters' fractions
  return c;
}

}  // namespace ebt

namespace ebt {
// PSI abilities: 15-byte records (name id, level 1-5, category, target, action, learn levels,
// menu x/y, description). Names: 25-byte records from name id 1, which is "PSI " + the
// player's favourite thing (kept at $9829 in RAM).
std::string GameData::psiLabel(int ability) const {
  static const size_t kPsiTable = 0x158A50, kPsiNames = 0x158D7A;
  if (!rom_ || ability <= 0 || ability >= 64 || kPsiTable + ability * 15 + 2 > romSize_) return "";
  const uint8_t* e = rom_ + kPsiTable + ability * 15;
  int nameId = e[0], level = e[1];
  if (nameId <= 0 || nameId > 20 || level < 1 || level > 5) return "";
  std::string name;
  if (nameId == 1 && ram_) name = "PSI " + decodeText(ram_ + 0x9829, 6);
  else name = decodeText(rom_ + kPsiNames + (nameId - 1) * 25, 25);
  while (!name.empty() && name.back() == ' ') name.pop_back();
  return name + " " + (char)('[' + level - 1);
}
}  // namespace ebt
namespace ebt {
// Experience table: 4-byte totals, 100 per character (Ness, Paula, Jeff, Poo); entry n is
// what level n + 1 needs.
int GameData::expToNext(const CharInfo& ci) const {
  static const size_t kExpTable = 0x158F4D;
  if (!rom_ || ci.id < 1 || ci.id > 4 || ci.level < 1 || ci.level >= 99) return -1;
  size_t o = kExpTable + ((ci.id - 1) * 100 + ci.level) * 4;
  if (o + 4 > romSize_) return -1;
  uint32_t need = rom_[o] | rom_[o + 1] << 8 | rom_[o + 2] << 16 | (uint32_t)rom_[o + 3] << 24;
  return need > ci.exp ? (int)(need - ci.exp) : 0;
}
}  // namespace ebt
namespace ebt {
// The game's own compression (used for battle sprites, among others): commands until 0xFF.
// Top 3 bits: 0 copy bytes, 1 fill a byte, 2 fill a word, 3 rising bytes, 4 copy earlier
// output, 5 the same bit-reversed, 6 earlier output backwards; 7 = a longer form of the others.
static bool ebDecompress(const uint8_t* rom, size_t romSize, size_t p, std::vector<uint8_t>& out, size_t maxLen) {
  out.clear();
  while (p < romSize && rom[p] != 0xFF) {
    int type = rom[p] >> 5, len = (rom[p] & 0x1F) + 1;
    if (type == 7) {
      if (p + 1 >= romSize) return false;
      type = (rom[p] & 0x1C) >> 2;
      len = ((rom[p] & 3) << 8) + rom[p + 1] + 1;
      p++;
    }
    p++;
    size_t from = 0;
    if (type >= 4) {
      if (p + 1 >= romSize) return false;
      from = (size_t)rom[p] << 8 | rom[p + 1];
      p += 2;
    }
    if (out.size() + len > maxLen) return false;
    switch (type) {
      case 0: if (p + len > romSize) return false; out.insert(out.end(), rom + p, rom + p + len); p += len; break;
      case 1: out.insert(out.end(), len, rom[p]); p++; break;
      case 2: for (int i = 0; i < len; i++) { out.push_back(rom[p]); out.push_back(rom[p + 1]); } p += 2; break;
      case 3: { uint8_t v = rom[p++]; for (int i = 0; i < len; i++) out.push_back(v++); break; }
      case 4: for (int i = 0; i < len; i++) { if (from >= out.size()) return false; out.push_back(out[from++]); } break;
      case 5:
        for (int i = 0; i < len; i++) {
          if (from >= out.size()) return false;
          uint8_t v = out[from++], r = 0;
          for (int b = 0; b < 8; b++) if (v & (1 << b)) r |= 0x80 >> b;
          out.push_back(r);
        }
        break;
      case 6: for (int i = 0; i < len; i++) { if (from >= out.size()) return false; out.push_back(out[from]); if (!from) break; from--; } break;
      default: return false;
    }
  }
  return true;
}

// Battle sprites: a table of (4-byte pointer, size code) at CE62EE, palettes of 16 colours
// at CE6514; the enemy record holds the sprite number (+28, from 1) and palette (+53).
// The picture is 32x32 blocks, row by row, each 4x4 tiles of 8x8 4bpp, row by row.
const Image& GameData::battleSprite(int id) {
  auto it = battleSprites_.find(id);
  if (it != battleSprites_.end()) return it->second;
  Image& im = battleSprites_[id];
  static const size_t kPtrs = 0x0E62EE, kPals = 0x0E6514;
  static const int kW[7] = {0, 32, 64, 32, 64, 128, 128}, kH[7] = {0, 32, 32, 64, 64, 64, 128};
  if (!rom_ || id <= 0 || id >= kNumEnemies) return im;
  const uint8_t* e = rom_ + kEnemyTable + 94 * id;
  int num = e[28] | e[29] << 8, pal = e[53];
  if (num <= 0 || num > 200) return im;
  size_t t = kPtrs + (size_t)(num - 1) * 5;
  if (t + 5 > romSize_) return im;
  uint32_t ptr = rd32(rom_ + t);
  int size = rom_[t + 4];
  if (ptr < 0xC00000 || ptr - 0xC00000 >= romSize_ || size < 1 || size > 6) return im;
  int w = kW[size], h = kH[size];
  std::vector<uint8_t> gfx;
  if (!ebDecompress(rom_, romSize_, ptr - 0xC00000, gfx, (size_t)w * h)) return im;
  uint32_t colors[16];
  for (int i = 0; i < 16; i++) {
    size_t o = kPals + (size_t)pal * 32 + i * 2;
    int v = o + 1 < romSize_ ? rom_[o] | rom_[o + 1] << 8 : 0;
    int r = (v & 31) << 3, g = ((v >> 5) & 31) << 3, b = ((v >> 10) & 31) << 3;
    colors[i] = 0x01000000u | (uint32_t)(r | r >> 5) << 16 | (uint32_t)(g | g >> 5) << 8 | (uint32_t)(b | b >> 5);
  }
  im.w = w; im.h = h;
  im.px.assign((size_t)w * h, 0);
  size_t off = 0;
  for (int q = 0; q < h / 32; q++)
    for (int r = 0; r < w / 32; r++)
      for (int a = 0; a < 4; a++)
        for (int j = 0; j < 4; j++, off += 32) {
          if (off + 32 > gfx.size()) continue;
          int tx = (j + r * 4) * 8, ty = (a + q * 4) * 8;
          for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
              int bit = 7 - x;
              int c = ((gfx[off + y * 2] >> bit) & 1) | (((gfx[off + y * 2 + 1] >> bit) & 1) << 1) |
                      (((gfx[off + 16 + y * 2] >> bit) & 1) << 2) | (((gfx[off + 17 + y * 2] >> bit) & 1) << 3);
              if (c) im.px[(size_t)(ty + y) * w + tx + x] = colors[c];
            }
        }
  // trim the empty border, so the picture fills the space it is drawn in
  int x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      if (im.px[(size_t)y * w + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
  if (x1 < 0) { im = Image(); return im; }
  Image t2;
  t2.w = x1 - x0 + 1; t2.h = y1 - y0 + 1;
  t2.px.resize((size_t)t2.w * t2.h);
  for (int y = 0; y < t2.h; y++)
    for (int x = 0; x < t2.w; x++) t2.px[(size_t)y * t2.w + x] = im.px[(size_t)(y + y0) * w + x + x0];
  im = std::move(t2);
  return im;
}
}  // namespace ebt
namespace ebt {
std::string GameData::textCorpus() const {
  std::string s;
  if (!rom_) return s;
  auto put = [&](uint8_t b) {
    char ch = (char)(b - 0x30);
    if (std::isalnum((unsigned char)ch)) s += (char)std::tolower((unsigned char)ch);
  };
  for (size_t o = 0; o < romSize_; o++) {
    uint8_t b = rom_[o];
    if (b >= 0x50 && b < 0xB0) { put(b); continue; }
    if (b >= 0x15 && b <= 0x17 && o + 1 < romSize_) {
      int k = (b - 0x15) * 256 + rom_[o + 1];
      size_t a = kTextDict + 4 * k;
      if (a + 3 >= romSize_) continue;
      size_t w = (((size_t)rom_[a + 2] & 0x3f) << 16) | (rom_[a + 1] << 8) | rom_[a];
      for (int i = 0; i < 40 && w + i < romSize_ && rom_[w + i]; i++)
        if (rom_[w + i] >= 0x50 && rom_[w + i] < 0xB0) put(rom_[w + i]);
      o++;
    }
  }
  return s;
}
}  // namespace ebt
namespace ebt {
std::string GameData::petName() const {
  if (!ram_) return "";
  std::string s = decodeText(ram_ + 0x9819, 6);
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}
}  // namespace ebt
namespace ebt {
// A PSI ability's PP: its record names a battle action (+4, a word), and battle actions are
// 12-byte records whose byte 3 is the PP cost.
int GameData::psiCost(int ability) const {
  static const size_t kPsiTable = 0x158A50, kActions = 0x157B68;
  if (!rom_ || ability <= 0 || ability >= 64 || kPsiTable + ability * 15 + 6 > romSize_) return -1;
  const uint8_t* e = rom_ + kPsiTable + ability * 15;
  size_t a = kActions + (size_t)(e[4] | e[5] << 8) * 12 + 3;
  return a < romSize_ ? rom_[a] : -1;
}
}  // namespace ebt
