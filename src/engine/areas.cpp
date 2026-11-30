#include "areas.h"

namespace ebt {

namespace {

// A music zone (the byte the game keeps per map sector), and the place it stands for.
// The world map packs caves, dungeons and building interiors anywhere there is room, so
// zones are named only where each place was checked by teleporting there (towns, roads,
// caves and dungeons). Zones left out are building interiors (they show the building's
// name or "Indoors") and the few places not identified; those get no badge.
struct Zone { int music; const char* name; };
const Zone kZones[] = {
    {0x02, "Onett"},
    {0x03, "Twoson"},
    {0x04, "Happy Happy Village"},
    {0x05, "Peaceful Rest Valley"},
    {0x09, "Peaceful Rest Valley"},   // its river, north of the bridge
    {0x06, "Threed"},
    {0x07, "Winters"},
    {0x08, "Saturn Valley"},
    {0x0a, "Dusty Dunes Desert"},
    {0x0b, "Fourside"},                 // with its bridge from the desert
    {0x0c, "Summers"},
    {0x0d, "Scaraba"},
    {0x0e, "Scaraba"},                  // the desert around the Pyramid
    {0x0f, "Dalaam"},
    {0x10, "Deep Darkness"},
    {0x11, "Tenda Village"},
    {0x12, "Lost Underworld"},
    {0x14, "Magicant"},
    {0x15, "Magicant"},                 // its objects follow Magicant's in the object table
    {0x16, "Magicant"},                 // likewise
    {0x18, "Grapefruit Falls"},
    {0x22, "Open sea"},
    {0x23, "Threed Tunnel"},
    {0x24, "Threed Tunnel"},
    {0x25, "Threed Tunnel"},
    {0x26, "Threed Tunnel"},
    {0x38, "Monkey Caves"},
    {0x39, "Monkey Caves"},
    // The eight Your Sanctuary dungeons: zones 29..30 in the game's own order, each holding
    // its sanctuary spot; 1b, 1d, 1f are where the party comes out after Lilliput Steps,
    // Milky Well and Pink Cloud (their line-ups follow those spots in the object table).
    {0x29, "Giant Step"},
    {0x2a, "Lilliput Steps"},
    {0x1b, "Lilliput Steps"},
    {0x2b, "Milky Well"},
    {0x1d, "Milky Well"},
    {0x2c, "Rainy Circle"},
    {0x2d, "Magnet Hill"},              // through the Fourside sewers
    {0x2e, "Pink Cloud"},
    {0x1f, "Pink Cloud"},
    {0x2f, "Lumine Hall"},
    {0x30, "Fire Spring"},
    {0x3a, "Gold Mine"},
    {0x32, "Brick Road's Maze"},
    {0x33, "Stonehenge Base"},
    {0x34, "Stonehenge Base"},
    {0x35, "Stonehenge Base"},
    {0x37, "Belch's Factory"},
    {0x3b, "Moonside"},
    {0x3c, "Pyramid"},
    {0x3d, "Dungeon Man"},
    // Seen but not identified: the green ledges with the Phase Distorter, the grey rooms
    // after Giant Step, the purple worm paths, the dark forest with red pillars, the
    // clouds over water.
    {0x17, "Unknown location"},
    {0x13, "Unknown location"},
    {0x19, "Unknown location"},
    {0x20, "Unknown location"},
    {0xa3, "Unknown location"},
};

// Places inside a zone that have their own name (world pixels, inclusive).
struct Spot { int music, x0, y0, x1, y1; const char* name; };
const Spot kSpots[] = {
    {0x07, 128, 4160, 576, 4672, "Stonehenge"},   // the stone circle in Winters
    // the sandy road east from Twoson ("Happy-Happy Village ahead"), in Threed's zone
    {0x06, 2304, 7424, 3327, 7935, "Happy Happy Village"},
};

}  // namespace

std::string areaName(const GameData& g, int wx, int wy) {
  int m = g.sectorMusic(wx, wy);
  if (m < 0) return "";
  for (const auto& s : kSpots)
    if (s.music == m && wx >= s.x0 && wx <= s.x1 && wy >= s.y0 && wy <= s.y1) return s.name;
  for (const auto& z : kZones)
    if (z.music == m) return z.name;
  return "";
}

}  // namespace ebt
