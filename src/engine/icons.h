// Item icons for the bottom screen. The game itself has no item pictures, so
// these are original 16x16 pixel drawings made for this project: dark outlines,
// two or three shades with a highlight, a slight angle, its own colours per item. Each item is
// matched to an icon by its type in the ROM item table and keywords in its name.
#pragma once
#include "canvas.h"
#include "gamedata.h"

namespace ebt {

const Image& itemIcon(const GameData& g, int itemId);

}  // namespace ebt
