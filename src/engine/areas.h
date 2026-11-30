// Area names for the Map tab: which town, road, cave or dungeon of the world a point is in.
// The game itself divides its world map into sectors (256x128 world pixels) and gives each
// sector a music zone; every place of the game has its own zones. The names come from a
// small table keyed by those zones, refined by rectangles where one zone spans places with
// different names.
#pragma once
#include <string>
#include "gamedata.h"

namespace ebt {

// The area a world point (pixels) is in, "" if it has no name (building interiors and
// places outside the game's world).
std::string areaName(const GameData& g, int wx, int wy);

}  // namespace ebt
