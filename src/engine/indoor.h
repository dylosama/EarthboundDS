// Indoor floor plans for the Map tab. EarthBound packs every building's rooms side by
// side in one region of its world map, so drawing that region shows bits of unrelated
// buildings. Instead: find the room the player is in (an island of explored map, since
// the black void around rooms is never recorded), follow the game's door table to the
// rooms joined to it, and lay those out next to their doors like a floor plan.
#pragma once
#include <cstdint>
#include <vector>
#include "gamedata.h"
#include "worldmap.h"

namespace ebt {

class IndoorPlan {
 public:
  // Rebuild for the player at world (px, py). Returns false outdoors.
  bool build(const WorldMap& map, const GameData& g, int px, int py);
  bool indoor() const { return indoor_; }
  int rooms() const { return (int)rooms_.size(); }
  // The plan is drawn in "plan" map pixels: the current room keeps its own map
  // coordinates, joined rooms are moved next to their doors. -1 = nothing there.
  int32_t at(int qx, int qy) const;

 private:
  struct Room {
    int minX = 0, minY = 0, maxX = -1, maxY = -1;   // map pixels, own coordinates
    int offX = 0, offY = 0;                         // where it sits in the plan
    std::vector<uint32_t> cells;                    // packed (mx, my) of its pixels, sorted
    bool has(int mx, int my) const;
  };
  bool flood(const WorldMap& map, int mx, int my, Room& out) const;   // false: too big (outdoors)
  bool indoor_ = false;
  std::vector<Room> rooms_;
  // the plan rendered once, so drawing is a lookup
  int planX_ = 0, planY_ = 0, planW_ = 0, planH_ = 0;
  std::vector<int32_t> plan_;
};

}  // namespace ebt