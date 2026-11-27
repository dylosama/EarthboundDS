// The explored-area map: built from what the game itself draws as the player
// walks around (map layers only, no characters or text windows), stitched into
// one world-sized picture at a quarter of full resolution. Only places the
// player has actually seen are filled in, so it never spoils what lies ahead.
// EarthBound keeps building interiors in the same world coordinates as the
// outdoors, so they are mapped the same way.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ebt {

class WorldMap {
 public:
  static constexpr int kScale = 4;          // world pixels per map pixel
  static constexpr int kChunk = 128;        // map pixels per chunk side
  // Map-layer colours (0x00RRGGBB) already sampled at map resolution: cols x rows
  // map pixels whose top-left is map pixel (mx0, my0).
  void capture(const uint32_t* px, int cols, int rows, int mx0, int my0);
  // Map pixel colour at map coordinates, or -1 if never seen.
  int32_t at(int mx, int my) const;
  bool empty() const { return chunks_.empty(); }
  // Whether an area was seen as an indoor scene (rooms in a black void) or the outdoors:
  // 1 = indoors, 2 = outdoors, 3 = both, 0 = not known.
  void markKind(int mx0, int my0, int cols, int rows, bool indoor);
  int kindAt(int mx, int my) const;
  bool dirty() const { return dirty_; }
  bool save(const std::string& path, bool later = false);   // later: on the background writer
  bool load(const std::string& path);

 private:
  struct Chunk { std::vector<uint16_t> px; };   // RGB565, 0 = unseen
  std::map<uint32_t, Chunk> chunks_;
  std::map<uint32_t, uint8_t> kind_;   // per chunk, see kindAt
  bool dirty_ = false;
  mutable uint32_t lastKey_ = 0xffffffff;          // one-chunk lookup cache for drawing
  mutable const Chunk* lastChunk_ = nullptr;
};

}  // namespace ebt
