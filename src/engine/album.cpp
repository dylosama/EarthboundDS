#include "album.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include "fileio.h"

namespace ebt {

static uint16_t to565(uint32_t c) { return (uint16_t)(((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 0x001f)); }
static uint32_t from565(uint16_t v) {
  uint32_t r = v >> 11 & 31, g = v >> 5 & 63, b = v & 31;
  return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

void Album::put(int i, const uint32_t* px, int w, int h) {
  if (i < 0 || i >= 32 || w <= 0 || h <= 0) return;
  Photo& p = photos_[i];
  p.w = w; p.h = h;
  p.px.resize((size_t)w * h);
  for (size_t k = 0; k < p.px.size(); k++) p.px[k] = to565(px[k]);
  makeThumb(p);
  dirty_ = true;
}

// Each thumbnail pixel: the average of the photo pixels under it (a smooth shrink).
void Album::makeThumb(Photo& p) {
  p.thumb.assign((size_t)kThumbW * kThumbH, 0);
  for (int ty = 0; ty < kThumbH; ty++) {
    int y0 = ty * p.h / kThumbH, y1 = std::max(y0 + 1, (ty + 1) * p.h / kThumbH);
    for (int tx = 0; tx < kThumbW; tx++) {
      int x0 = tx * p.w / kThumbW, x1 = std::max(x0 + 1, (tx + 1) * p.w / kThumbW);
      uint32_t r = 0, g = 0, b = 0, n = 0;
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
          uint32_t c = from565(p.px[(size_t)y * p.w + x]);
          r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255; n++;
        }
      p.thumb[(size_t)ty * kThumbW + tx] = (r / n) << 16 | (g / n) << 8 | (b / n);
    }
  }
}

// File: "EBALBUM1", then per photo: spot, width, height (16 bits each), RGB565 pixels.
bool Album::save(const std::string& path, bool later) {
  std::string d = "EBALBUM1";
  auto w16 = [&](int v) { d += (char)(v & 255); d += (char)(v >> 8 & 255); };
  for (auto& [i, p] : photos_) {
    w16(i); w16(p.w); w16(p.h);
    d.append(reinterpret_cast<const char*>(p.px.data()), p.px.size() * 2);
  }
  dirty_ = false;
  if (later) { writeFileAtomicLater(path, std::move(d)); return true; }
  return writeFileAtomic(path, d);
}

bool Album::load(const std::string& path) {
  photos_.clear();
  dirty_ = false;
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::string d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (d.size() < 8 || d.compare(0, 8, "EBALBUM1") != 0) return false;
  size_t o = 8;
  auto r16 = [&](size_t at) { return (int)((uint8_t)d[at] | (uint8_t)d[at + 1] << 8); };
  while (o + 6 <= d.size()) {
    int i = r16(o), w = r16(o + 2), h = r16(o + 4);
    o += 6;
    size_t n = (size_t)w * h;
    if (i < 0 || i >= 32 || w <= 0 || h <= 0 || w > 1024 || h > 512 || o + n * 2 > d.size()) break;
    Photo& p = photos_[i];
    p.w = w; p.h = h;
    p.px.resize(n);
    memcpy(p.px.data(), d.data() + o, n * 2);
    o += n * 2;
    makeThumb(p);
  }
  return true;
}

}  // namespace ebt
