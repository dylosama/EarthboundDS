#include "indoor.h"
#include <algorithm>
#include <cmath>
#include <deque>

namespace ebt {

namespace {
const int kMaxRoomCells = 20000;   // more than this is the open outdoors, not a room
const int kMaxRooms = 16;
inline uint32_t pack(int x, int y) { return (uint32_t)(x & 0xffff) << 16 | (uint32_t)(y & 0xffff); }
}

bool IndoorPlan::Room::has(int mx, int my) const {
  if (mx < minX || mx > maxX || my < minY || my > maxY) return false;
  return std::binary_search(cells.begin(), cells.end(), pack(mx, my));
}

bool IndoorPlan::flood(const WorldMap& map, int sx, int sy, Room& out) const {
  // start on the nearest recorded pixel (doors and the player can stand on unrecorded black)
  bool found = false;
  for (int r = 0; r <= 3 && !found; r++)
    for (int dy = -r; dy <= r && !found; dy++)
      for (int dx = -r; dx <= r && !found; dx++)
        if (map.at(sx + dx, sy + dy) >= 0) { sx += dx; sy += dy; found = true; }
  if (!found) return false;
  std::deque<std::pair<int, int>> q{{sx, sy}};
  out = Room();
  out.minX = out.maxX = sx; out.minY = out.maxY = sy;
  std::vector<uint32_t> cells;
  // visited pixels, in a window around the start (leaving it means the open outdoors)
  const int W = 512, H = 512, ox = sx - W / 2, oy = sy - H / 2;
  std::vector<uint8_t> mark((size_t)W * H, 0);
  auto inWin = [&](int x, int y) { return x >= ox && y >= oy && x < ox + W && y < oy + H; };
  mark[(size_t)(sy - oy) * W + (sx - ox)] = 1;
  while (!q.empty()) {
    auto [x, y] = q.front();
    q.pop_front();
    cells.push_back(pack(x, y));
    if ((int)cells.size() > kMaxRoomCells) return false;
    out.minX = std::min(out.minX, x); out.maxX = std::max(out.maxX, x);
    out.minY = std::min(out.minY, y); out.maxY = std::max(out.maxY, y);
    static const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (auto& v : d) {
      int nx = x + v[0], ny = y + v[1];
      if (!inWin(nx, ny)) return false;   // spills over a huge area: outdoors
      uint8_t& m = mark[(size_t)(ny - oy) * W + (nx - ox)];
      if (m || map.at(nx, ny) < 0) continue;
      m = 1;
      q.push_back({nx, ny});
    }
  }
  std::sort(cells.begin(), cells.end());
  out.cells = std::move(cells);
  return true;
}

bool IndoorPlan::build(const WorldMap& map, const GameData& g, int px, int py) {
  rooms_.clear();
  plan_.clear();
  indoor_ = false;
  Room first;
  if (!flood(map, px / WorldMap::kScale, py / WorldMap::kScale, first)) return false;
  // a room that small but with no door at all is more likely a patch of outdoors seen
  // through a gap; doors confirm it is a building
  rooms_.push_back(first);
  auto doors = g.doorLinks();
  for (size_t i = 0; i < rooms_.size() && (int)rooms_.size() < kMaxRooms; i++) {
    for (auto& d : doors) {
      Room& a = rooms_[i];
      int dmx = d.sx / WorldMap::kScale, dmy = d.sy / WorldMap::kScale;
      bool inA = false;
      for (int dy = -2; dy <= 2 && !inA; dy++)
        for (int dx = -2; dx <= 2 && !inA; dx++) inA = a.has(dmx + dx, dmy + dy);
      if (!inA) continue;
      int tmx = d.dx / WorldMap::kScale, tmy = d.dy / WorldMap::kScale;
      bool known = false;
      for (auto& r : rooms_)
        for (int dy = -2; dy <= 2 && !known; dy++)
          for (int dx = -2; dx <= 2 && !known; dx++) known = r.has(tmx + dx, tmy + dy);
      if (known) continue;
      Room b;
      if (!flood(map, tmx, tmy, b)) continue;   // leads outdoors, or not explored yet
      // put b's arrival point next to a's door, then push it out until nothing overlaps
      Room& aa = rooms_[i];
      b.offX = aa.offX + dmx - tmx;
      b.offY = aa.offY + dmy - tmy;
      double cx = (aa.minX + aa.maxX) / 2.0 + aa.offX, cy = (aa.minY + aa.maxY) / 2.0 + aa.offY;
      double vx = dmx + aa.offX - cx, vy = dmy + aa.offY - cy, len = std::hypot(vx, vy);
      if (len < 1) { vx = 1; vy = 0; len = 1; }
      vx /= len; vy /= len;
      auto overlaps = [&](const Room& r) {
        for (auto& o : rooms_)
          if (r.minX + r.offX - 3 <= o.maxX + o.offX && r.maxX + r.offX + 3 >= o.minX + o.offX &&
              r.minY + r.offY - 3 <= o.maxY + o.offY && r.maxY + r.offY + 3 >= o.minY + o.offY) return true;
        return false;
      };
      double fx = b.offX, fy = b.offY;
      for (int step = 0; step < 400 && overlaps(b); step++) {
        fx += vx * 2; fy += vy * 2;
        b.offX = (int)std::lround(fx); b.offY = (int)std::lround(fy);
      }
      rooms_.push_back(std::move(b));
    }
  }
  indoor_ = true;
  // render the plan once
  int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
  for (auto& r : rooms_) {
    x0 = std::min(x0, r.minX + r.offX); y0 = std::min(y0, r.minY + r.offY);
    x1 = std::max(x1, r.maxX + r.offX); y1 = std::max(y1, r.maxY + r.offY);
  }
  planX_ = x0; planY_ = y0; planW_ = x1 - x0 + 1; planH_ = y1 - y0 + 1;
  plan_.assign((size_t)planW_ * planH_, -1);
  for (auto& r : rooms_)
    for (uint32_t cell : r.cells) {
      int mx = (int16_t)(cell >> 16), my = (int16_t)(cell & 0xffff);
      int qx = mx + r.offX - planX_, qy = my + r.offY - planY_;
      plan_[(size_t)qy * planW_ + qx] = map.at(mx, my);
    }
  return true;
}

int32_t IndoorPlan::at(int qx, int qy) const {
  qx -= planX_; qy -= planY_;
  if (qx < 0 || qy < 0 || qx >= planW_ || qy >= planH_) return -1;
  return plan_[(size_t)qy * planW_ + qx];
}

}  // namespace ebt