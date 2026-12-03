#include "worldmap.h"
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include "fileio.h"

namespace ebt {

static uint32_t key(int cx, int cy) { return (uint32_t)(cx & 0xffff) << 16 | (uint32_t)(cy & 0xffff); }

void WorldMap::capture(const uint32_t* px, int cols, int rows, int mx0, int my0, int flag, bool flagSet) {
  for (int r = 0; r < rows; r++) {
    int my = my0 + r;
    if (my < 0) continue;
    Chunk* ch = nullptr;
    int chunkX = -1, layer = -1;   // layer: -1 = both pictures
    for (int c = 0; c < cols; c++) {
      int mx = mx0 + c;
      if (mx < 0) continue;
      uint32_t v32 = px[r * cols + c];
      uint16_t v = (uint16_t)(((v32 >> 8) & 0xf800) | ((v32 >> 5) & 0x07e0) | ((v32 >> 3) & 0x001f));
      // Black is the void around rooms indoors (and outside the drawn screen): never
      // record it, or each room's surroundings paint over the rooms packed next to it.
      if (!v) continue;
      if (!ch || mx / kChunk != chunkX) {   // one lookup per chunk, not per pixel
        chunkX = mx / kChunk;
        ch = &chunks_[key(chunkX, my / kChunk)];
        if (ch->px[0].empty()) ch->px[0].assign(kChunk * kChunk, 0);
        // A place whose look depends on a flag: from now on one picture per state of it,
        // both starting from what was seen so far.
        if (flag && !ch->flag) {
          ch->px[1] = ch->px[0];
          ch->flag = (uint16_t)flag;
          dirty_ = true; changes_++;
        }
        // which picture this goes in: a palette that does not depend on a flag looks the
        // same in both; else the state of the chunk's own flag (a chunk can hold two
        // places that depend on different flags; it keeps the first one's)
        layer = !ch->flag || !flag ? -1 : ch->flag == flag ? (flagSet ? 1 : 0) : flag_ ? (flag_(ch->flag) ? 1 : 0) : -1;
        lastKey_ = 0xffffffff;   // a chunk may have just been created or changed
      }
      size_t i = (size_t)(my % kChunk) * kChunk + (mx % kChunk);
      // the picture of the flag state the game is in now; one that does not depend on
      // a flag looks the same in both
      for (int l = 0; l < (ch->flag ? 2 : 1); l++) {
        if (layer >= 0 && l != layer) continue;
        uint16_t& d = ch->px[l][i];
        if (d != v) { d = v; dirty_ = true; changes_++; }
      }
    }
  }
}

// 15-bit SNES colour as the map stores it (RGB565 of the 8-bit expansion)
static uint16_t to565(uint16_t c) {
  int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
  return (uint16_t)(r << 11 | ((g << 1) | (g >> 4)) << 5 | b);
}

void WorldMap::splitVariants(const std::vector<GameData::PaletteVariant>& vs) {
  needsSplit_ = false;
  // Per event flag, the colours the game shows while it is set and while it is clear
  // (a flag may switch several palettes: all of them together).
  struct Sets { int flag; std::vector<uint16_t> on, off, own; };   // own: its base palettes
  std::vector<Sets> sets;
  for (const auto& v : vs) {
    auto it = std::find_if(sets.begin(), sets.end(), [&](const Sets& s) { return s.flag == v.flag; });
    if (it == sets.end()) { sets.push_back({v.flag, {}, {}, {}}); it = sets.end() - 1; }
    for (uint16_t c : v.base) (v.baseWhenSet ? it->on : it->off).push_back(to565(c));
    for (uint16_t c : v.alt) (v.baseWhenSet ? it->off : it->on).push_back(to565(c));
    for (uint16_t c : v.base) it->own.push_back(to565(c));
  }
  for (auto& s : sets) {
    std::sort(s.on.begin(), s.on.end()); s.on.erase(std::unique(s.on.begin(), s.on.end()), s.on.end());
    std::sort(s.off.begin(), s.off.end()); s.off.erase(std::unique(s.off.begin(), s.off.end()), s.off.end());
    std::sort(s.own.begin(), s.own.end());
  }
  auto in = [](const std::vector<uint16_t>& s, uint16_t c) { return std::binary_search(s.begin(), s.end(), c); };
  for (auto& kv : chunks_) {
    Chunk& ch = kv.second;
    if (ch.flag) continue;
    // The flag whose palettes this chunk was really drawn in: most of its pixels are their
    // colours, and a fair share belongs to one state only. (A few colours of an unrelated
    // place match some palette by chance: that is not enough.)
    int best = -1, bestN = 0, total = 0;
    for (uint16_t p : ch.px[0]) total += p != 0;
    for (size_t k = 0; k < sets.size(); k++) {
      int n = 0, cover = 0, own = 0;
      for (uint16_t p : ch.px[0]) {
        if (!p) continue;
        bool on = in(sets[k].on, p), off = in(sets[k].off, p);
        cover += on || off;
        own += in(sets[k].own, p);
        n += on != off;
      }
      // the flag whose palettes account for the most of it; a palette can belong to two
      // flags (its own, and another's stand-in): its own counts double
      if (cover * 2 >= total && n * 10 >= total && cover + own > bestN) { bestN = cover + own; best = (int)k; }
    }
    if (best < 0) continue;
    const Sets& s = sets[best];
    ch.flag = (uint16_t)s.flag;
    ch.px[1] = ch.px[0];
    for (size_t i = 0; i < ch.px[0].size(); i++) {
      uint16_t p = ch.px[0][i];
      if (!p) continue;
      bool on = in(s.on, p), off = in(s.off, p);
      if (on && !off) ch.px[0][i] = 0;   // seen while the flag was set: not in the other picture
      if (off && !on) ch.px[1][i] = 0;
      // in neither picture's colours: seen during some screen effect (a cutscene's grey
      // wash), not the place itself; it is drawn again when the place is next seen
      if (!on && !off) ch.px[0][i] = ch.px[1][i] = 0;
    }
    dirty_ = true; changes_++;
  }
  lastKey_ = 0xffffffff;
}
void WorldMap::markKind(int mx0, int my0, int cols, int rows, bool indoor) {
  for (int cy = std::max(0, my0) / kChunk; cy <= std::max(0, my0 + rows - 1) / kChunk; cy++)
    for (int cx = std::max(0, mx0) / kChunk; cx <= std::max(0, mx0 + cols - 1) / kChunk; cx++) {
      uint8_t& k = kind_[key(cx, cy)];
      uint8_t v = k | (indoor ? 1 : 2);
      if (v != k) { k = v; dirty_ = true; changes_++; }
    }
}

void WorldMap::erase(int mx0, int my0, int mx1, int my1) {
  for (int my = std::max(my0, 0); my <= my1; my++)
    for (int mx = std::max(mx0, 0); mx <= mx1; mx++) {
      auto it = chunks_.find(key(mx / kChunk, my / kChunk));
      if (it == chunks_.end()) continue;
      for (auto& p : it->second.px) if (!p.empty() && p[(my % kChunk) * kChunk + mx % kChunk]) { p[(my % kChunk) * kChunk + mx % kChunk] = 0; dirty_ = true; changes_++; }
    }
  lastKey_ = 0xffffffff;
}

int WorldMap::kindAt(int mx, int my) const {
  if (mx < 0 || my < 0) return 0;
  auto it = kind_.find(key(mx / kChunk, my / kChunk));
  return it == kind_.end() ? 0 : it->second;
}

int32_t WorldMap::at(int mx, int my) const {
  if (mx < 0 || my < 0) return -1;
  uint32_t k = key(mx / kChunk, my / kChunk);
  if (k != lastKey_) {
    auto it = chunks_.find(k);
    lastKey_ = k;
    lastPx_ = nullptr;
    if (it != chunks_.end()) {
      const Chunk& ch = it->second;
      int l = ch.flag && !ch.px[1].empty() ? (flag_ ? (flag_(ch.flag) ? 1 : 0) : 1) : 0;
      lastPx_ = ch.px[l].data();
    }
  }
  if (!lastPx_) return reveal_ ? reveal_(mx, my) : -1;
  uint16_t v = lastPx_[(my % kChunk) * kChunk + (mx % kChunk)];
  if (!v) return reveal_ ? reveal_(mx, my) : -1;
  int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
  return (int32_t)(((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2));
}

bool WorldMap::save(const std::string& path, bool later) {
  std::string out;
  auto put = [&](const void* p, size_t n) { out.append((const char*)p, n); };
  put("EBMAP4", 6);
  uint32_t n = (uint32_t)chunks_.size();
  put(&n, 4);
  for (auto& kv : chunks_) {
    const Chunk& ch = kv.second;
    uint16_t fl = ch.px[1].empty() ? 0 : ch.flag;
    put(&kv.first, 4);
    put(&fl, 2);
    put(ch.px[0].data(), 2 * kChunk * kChunk);
    if (fl) put(ch.px[1].data(), 2 * kChunk * kChunk);
  }
  n = (uint32_t)kind_.size();
  put(&n, 4);
  for (auto& kv : kind_) { put(&kv.first, 4); put(&kv.second, 1); }
  if (later) writeFileAtomicLater(path, std::move(out));
  else if (!writeFileAtomic(path, out)) return false;
  dirty_ = false;
  return true;
}

bool WorldMap::load(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char magic[6];
  std::string m = std::fread(magic, 1, 6, f) == 6 ? std::string(magic, 6) : std::string();
  bool ok = m == "EBMAP1" || m == "EBMAP2" || m == "EBMAP3" || m == "EBMAP4";
  bool v1 = m == "EBMAP1", counted = m == "EBMAP3" || m == "EBMAP4", v4 = m == "EBMAP4";
  uint32_t k, count = 0xffffffff;   // older files: chunks until the end
  if (counted && std::fread(&count, 4, 1, f) != 1) ok = false;
  const size_t N = (size_t)kChunk * kChunk;
  for (uint32_t i = 0; ok && i < count && std::fread(&k, 4, 1, f) == 1; i++) {
    Chunk ch;
    uint16_t fl = 0;
    if (v4 && std::fread(&fl, 2, 1, f) != 1) break;
    ch.px[0].resize(N);
    if (std::fread(ch.px[0].data(), 2, N, f) != N) break;
    if (fl) {
      ch.px[1].resize(N);
      if (std::fread(ch.px[1].data(), 2, N, f) != N) break;
      ch.flag = fl;
    }
    for (auto& p : ch.px[0]) if (p == 1) p = 0;   // older maps stored the black void as seen: forget it
    // Maps from before fades were skipped may hold the screen-wide white flash as scenery:
    // 4x4 blocks of one plain grey/white (which real scenery does not have) are forgotten.
    if (v1) {
      for (int by = 0; by < kChunk; by += 4)
        for (int bx = 0; bx < kChunk; bx += 4) {
          uint16_t v = 0;   // the block's one recorded colour (unseen pixels aside)
          bool flat = true;
          for (int y = 0; y < 4 && flat; y++)
            for (int x = 0; x < 4 && flat; x++) {
              uint16_t p = ch.px[0][(by + y) * kChunk + bx + x];
              if (!p) continue;
              if (!v) v = p; else flat = p == v;
            }
          int r = v >> 11, g = (v >> 5) & 63, b = v & 31;
          if (!v || r != b || g / 2 != r || r < 8) continue;
          if (flat) { for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) ch.px[0][(by + y) * kChunk + bx + x] = 0; dirty_ = true; changes_++; }
        }
    }
    chunks_[k] = std::move(ch);
  }
  uint32_t kn = 0;
  if (counted && std::fread(&kn, 4, 1, f) == 1)
    for (uint32_t i = 0; i < kn; i++) {
      uint8_t v;
      if (std::fread(&k, 4, 1, f) != 1 || std::fread(&v, 1, 1, f) != 1) break;
      kind_[k] = v;
    }
  std::fclose(f);
  if (!v1) dirty_ = false;   // a cleaned old map is saved again in the new format
  needsSplit_ = ok && !v4;   // from before day and night were kept apart
  lastKey_ = 0xffffffff;
  return ok;
}

}  // namespace ebt
