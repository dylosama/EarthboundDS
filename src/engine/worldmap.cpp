#include "worldmap.h"
#include <cstdlib>
#include <cstdio>

namespace ebt {

static uint32_t key(int cx, int cy) { return (uint32_t)(cx & 0xffff) << 16 | (uint32_t)(cy & 0xffff); }

void WorldMap::capture(const uint32_t* px, int cols, int rows, int mx0, int my0) {
  for (int r = 0; r < rows; r++) {
    int my = my0 + r;
    if (my < 0) continue;
    Chunk* ch = nullptr;
    int chunkX = -1;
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
        if (ch->px.empty()) ch->px.assign(kChunk * kChunk, 0);
        lastKey_ = 0xffffffff;   // a chunk may have just been created
      }
      uint16_t& d = ch->px[(my % kChunk) * kChunk + (mx % kChunk)];
      if (d != v) { d = v; dirty_ = true; }
    }
  }
}
int32_t WorldMap::at(int mx, int my) const {
  if (mx < 0 || my < 0) return -1;
  uint32_t k = key(mx / kChunk, my / kChunk);
  if (k != lastKey_) {
    auto it = chunks_.find(k);
    lastKey_ = k;
    lastChunk_ = it == chunks_.end() ? nullptr : &it->second;
  }
  if (!lastChunk_) return -1;
  uint16_t v = lastChunk_->px[(my % kChunk) * kChunk + (mx % kChunk)];
  if (!v) return -1;
  int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
  return (int32_t)(((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2));
}

bool WorldMap::save(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  std::fwrite("EBMAP2", 1, 6, f);
  for (auto& kv : chunks_) {
    std::fwrite(&kv.first, 4, 1, f);
    std::fwrite(kv.second.px.data(), 2, kChunk * kChunk, f);
  }
  std::fclose(f);
  dirty_ = false;
  return true;
}

bool WorldMap::load(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char magic[6];
  bool ok = std::fread(magic, 1, 6, f) == 6 && (std::string(magic, 6) == "EBMAP1" || std::string(magic, 6) == "EBMAP2");
  bool v1 = ok && std::string(magic, 6) == "EBMAP1";
  uint32_t k;
  while (ok && std::fread(&k, 4, 1, f) == 1) {
    Chunk ch;
    ch.px.resize(kChunk * kChunk);
    if (std::fread(ch.px.data(), 2, kChunk * kChunk, f) != (size_t)kChunk * kChunk) break;
    for (auto& p : ch.px) if (p == 1) p = 0;   // older maps stored the black void as seen: forget it
    // Maps from before fades were skipped may hold the screen-wide white flash as scenery:
    // 4x4 blocks of one plain grey/white (which real scenery does not have) are forgotten.
    if (v1) {
      for (int by = 0; by < kChunk; by += 4)
        for (int bx = 0; bx < kChunk; bx += 4) {
          uint16_t v = 0;   // the block's one recorded colour (unseen pixels aside)
          bool flat = true;
          for (int y = 0; y < 4 && flat; y++)
            for (int x = 0; x < 4 && flat; x++) {
              uint16_t p = ch.px[(by + y) * kChunk + bx + x];
              if (!p) continue;
              if (!v) v = p; else flat = p == v;
            }
          int r = v >> 11, g = (v >> 5) & 63, b = v & 31;
          if (!v || r != b || g / 2 != r || r < 8) continue;
          if (flat) { for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) ch.px[(by + y) * kChunk + bx + x] = 0; dirty_ = true; }
        }
    }
    chunks_[k] = std::move(ch);
  }
  std::fclose(f);
  if (!v1) dirty_ = false;   // a cleaned old map is saved again in the new format
  return ok;
}

}  // namespace ebt
