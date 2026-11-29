#include "canvas.h"
#include <algorithm>
#include <cmath>

namespace ebt {

void Canvas::clear(uint32_t c) { std::fill(px_.begin(), px_.end(), c); }

void Canvas::fill(int x, int y, int w, int h, uint32_t c) {
  int x0 = std::max({x, cx0_, 0}), y0 = std::max({y, cy0_, 0});
  int x1 = std::min({x + w, cx1_, w_}), y1 = std::min({y + h, cy1_, h_});
  for (int yy = y0; yy < y1; yy++)
    for (int xx = x0; xx < x1; xx++) px_[yy * w_ + xx] = c;
}

void Canvas::frame(int x, int y, int w, int h, uint32_t c) {
  fill(x, y, w, 1, c); fill(x, y + h - 1, w, 1, c);
  fill(x, y, 1, h, c); fill(x + w - 1, y, 1, h, c);
}

// A box with round corners, the way the game rounds its windows (a quarter circle of
// radius r, at most half the box).
void Canvas::roundFill(int x, int y, int w, int h, int r, uint32_t c) {
  r = std::min({r, w / 2, h / 2});
  if (r <= 0) { fill(x, y, w, h, c); return; }
  for (int i = 0; i < r; i++) {
    double d = r - i - 0.5;
    int in = r - (int)std::lround(std::sqrt((double)r * r - d * d));
    fill(x + in, y + i, w - 2 * in, 1, c);
    fill(x + in, y + h - 1 - i, w - 2 * in, 1, c);
  }
  fill(x, y + r, w, h - 2 * r, c);
}

void Canvas::panel(int x, int y, int w, int h, uint32_t bg, uint32_t border) {
  int r = std::min(5, std::min(w, h) / 3);
  roundFill(x, y, w, h, r, border);
  roundFill(x + 1, y + 1, w - 2, h - 2, r - 1, bg);
}

void Canvas::bar(int x, int y, int w, int h, int val, int max, uint32_t fg, uint32_t bg) {
  fill(x, y, w, h, bg);
  if (max > 0 && val > 0) fill(x, y, std::min(w, std::max(1, w * val / max)), h, fg);
}

static int glyphIndex(unsigned char ch) { return (ch >= 0x20 && ch < 0x80) ? ch - 0x20 : ('?' - 0x20); }

int Canvas::textWidth(const std::string& s, int scale) const {
  if (!font_) return 0;
  int w = 0;
  for (unsigned char ch : s) w += (font_->width[glyphIndex(ch)] + 1) * scale;
  return w;
}

int Canvas::text(int x, int y, const std::string& s, uint32_t c, int scale) {
  if (!font_) return x;
  for (unsigned char ch : s) {
    int gi = glyphIndex(ch);
    const uint8_t* g = font_->glyph[gi];
    int gw = font_->width[gi];
    for (int gy = 0; gy < 16; gy++) {
      unsigned row = (g[gy] << 8) | g[gy + 16];
      for (int gx = 0; gx < gw && gx < 16; gx++) {
        if (row & (0x8000 >> gx)) continue;  // font is stored inverted
        if (scale == 1) put(x + gx, y + gy, c);
        else fill(x + gx * scale, y + gy * scale, scale, scale, c);
      }
    }
    x += (gw + 1) * scale;
  }
  return x;
}

bool Canvas::textTouches(int x, int y, const std::string& s, int scale, int x0, int y0, int x1, int y1) const {
  if (!font_) return false;
  for (unsigned char ch : s) {
    int gi = glyphIndex(ch);
    const uint8_t* g = font_->glyph[gi];
    int gw = font_->width[gi];
    for (int gy = 0; gy < 16; gy++) {
      unsigned row = (g[gy] << 8) | g[gy + 16];
      for (int gx = 0; gx < gw && gx < 16; gx++) {
        if (row & (0x8000 >> gx)) continue;  // font is stored inverted
        int px0 = x + gx * scale - 1, py0 = y + gy * scale - 1;   // the lit square and its outline
        int px1 = px0 + scale + 1, py1 = py0 + scale + 1;
        if (px1 >= x0 && px0 <= x1 && py1 >= y0 && py0 <= y1) return true;
      }
    }
    x += (gw + 1) * scale;
  }
  return false;
}

int Canvas::textWrap(int x, int y, int maxW, const std::string& s, uint32_t c, bool draw, int lineH) {
  int lines = 0;
  size_t i = 0;
  while (i < s.size()) {
    size_t end = i, lastFit = i;
    int w = 0;
    bool hardBreak = false;
    while (end < s.size()) {
      size_t next = s.find_first_of(" \n", end);
      if (next == std::string::npos) next = s.size();
      int ww = textWidth(s.substr(end, next - end));
      int sp = (end > i) ? textWidth(" ") : 0;
      if (w + sp + ww > maxW && end > i) break;
      w += sp + ww;
      lastFit = next;
      if (next < s.size() && s[next] == '\n') { hardBreak = true; break; }
      end = next + 1;
      if (next >= s.size()) break;
    }
    if (draw) text(x, y + lines * lineH, s.substr(i, lastFit - i), c);
    lines++;
    i = lastFit;
    if (i < s.size() && (s[i] == ' ' || s[i] == '\n')) i++;
    (void)hardBreak;
  }
  return lines;
}

void Canvas::blit(const Image& im, int x, int y, int scale, bool dim) {
  for (int yy = 0; yy < im.h; yy++)
    for (int xx = 0; xx < im.w; xx++) {
      uint32_t p = im.px[yy * im.w + xx];
      if (!p) continue;
      p &= 0xffffff;
      if (dim) p = (p >> 2) & 0x3f3f3f;
      if (scale == 1) put(x + xx, y + yy, p);
      else fill(x + xx * scale, y + yy * scale, scale, scale, p);
    }
}

}  // namespace ebt
