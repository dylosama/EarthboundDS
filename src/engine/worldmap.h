// The explored-area map: built from what the game itself draws as the player
// walks around (map layers only, no characters or text windows), stitched into
// one world-sized picture at a quarter of full resolution. Only places the
// player has actually seen are filled in, so it never spoils what lies ahead.
// EarthBound keeps building interiors in the same world coordinates as the
// outdoors, so they are mapped the same way.
//
// Some places look different depending on the story: the game swaps a map palette for
// another while an event flag says so (Onett is dark on the first night). Such places
// keep one picture per state of that flag, and the map shows the one that matches the
// game now, so the night version never shows by day or the other way round.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "gamedata.h"

namespace ebt {

class WorldMap {
 public:
  static constexpr int kScale = 4;          // world pixels per map pixel
  static constexpr int kChunk = 128;        // map pixels per chunk side
  // Map-layer colours (0x00RRGGBB) already sampled at map resolution: cols x rows
  // map pixels whose top-left is map pixel (mx0, my0). flag: the event flag the
  // palette on screen depends on (0: none) and its state now.
  void capture(const uint32_t* px, int cols, int rows, int mx0, int my0, int flag = 0, bool flagSet = false);
  // Map pixel colour at map coordinates, or -1 if never seen (in the game's state now).
  int32_t at(int mx, int my) const;
  bool empty() const { return chunks_.empty(); }
  // How the map reads the game's event flags (to pick a place's picture).
  void setFlagReader(std::function<bool(int)> f) { flag_ = std::move(f); lastKey_ = 0xffffffff; }
  // Call once per drawing pass: event flags may have changed since the last one.
  void newPass() const { lastKey_ = 0xffffffff; }
  // Map fog off (Settings): places not seen yet come from here (the ROM map) instead of
  // staying unseen. Empty = fog on. Recorded places still show as recorded.
  void setReveal(std::function<int32_t(int, int)> f) { bool was = (bool)reveal_; reveal_ = std::move(f); if (was != (bool)reveal_) changes_++; }
  bool revealing() const { return (bool)reveal_; }
  // Maps saved before places kept one picture per flag state: sort their pixels by
  // which of the two palettes they come from. Only for maps that need it.
  void splitVariants(const std::vector<GameData::PaletteVariant>& vs);
  bool needsSplit() const { return needsSplit_; }
  // Whether an area was seen as an indoor scene (rooms in a black void) or the outdoors:
  // 1 = indoors, 2 = outdoors, 3 = both, 0 = not known.
  void markKind(int mx0, int my0, int cols, int rows, bool indoor);
  int kindAt(int mx, int my) const;
  // Forget a box of map pixels (tools: cleaning up a stray patch in an old save).
  void erase(int mx0, int my0, int mx1, int my1);
  bool dirty() const { return dirty_; }
  void touched() { dirty_ = true; }
  uint32_t changes() const { return changes_; }   // counts every change to what is recorded
  bool save(const std::string& path, bool later = false);   // later: on the background writer
  bool load(const std::string& path);

 private:
  struct Chunk {
    std::vector<uint16_t> px[2];   // RGB565, 0 = unseen. [0] only, unless flag: [state of flag]
    uint16_t flag = 0;
  };
  std::map<uint32_t, Chunk> chunks_;
  std::map<uint32_t, uint8_t> kind_;   // per chunk, see kindAt
  std::function<bool(int)> flag_;
  std::function<int32_t(int, int)> reveal_;
  bool dirty_ = false, needsSplit_ = false;
  uint32_t changes_ = 0;
  mutable uint32_t lastKey_ = 0xffffffff;          // one-chunk lookup cache for drawing
  mutable const uint16_t* lastPx_ = nullptr;
};

}  // namespace ebt
