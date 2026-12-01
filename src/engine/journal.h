// The player's own notes (Adventure > Journal): finger drawing on a few pages of paper,
// for phone numbers, codes, maps, anything. Kept as strokes, so it saves small and
// redraws exactly. It belongs to the player, not to a playthrough: a new game keeps it.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace ebt {

class Journal {
 public:
  static constexpr int kPages = 8;
  struct Stroke {
    int ink = 0;    // index into the inks (kEraser rubs out)
    std::vector<std::pair<int16_t, int16_t>> pts;   // paper pixels
  };
  static constexpr int kEraser = 9;
  std::vector<Stroke>& page(int p) { return pages_[clampPage(p)]; }
  bool dirty() const { return dirty_; }
  void touched() { dirty_ = true; }

  std::string save() {
    dirty_ = false;
    std::ostringstream o;
    o << "journal 1\n";
    for (int p = 0; p < kPages; p++)
      for (const Stroke& s : pages_[p]) {
        o << p << ' ' << s.ink;
        for (auto& pt : s.pts) o << ' ' << pt.first << ',' << pt.second;
        o << '\n';
      }
    return o.str();
  }
  void load(const std::string& text) {
    for (auto& pg : pages_) pg.clear();
    dirty_ = false;
    std::istringstream in(text);
    std::string line;
    std::getline(in, line);
    if (line.rfind("journal", 0) != 0) return;
    while (std::getline(in, line)) {
      std::istringstream ls(line);
      int p, ink;
      if (!(ls >> p >> ink) || p < 0 || p >= kPages) continue;
      Stroke s; s.ink = ink;
      std::string xy;
      while (ls >> xy) {
        size_t k = xy.find(',');
        if (k == std::string::npos) break;
        s.pts.push_back({(int16_t)std::atoi(xy.c_str()), (int16_t)std::atoi(xy.c_str() + k + 1)});
      }
      if (!s.pts.empty()) pages_[p].push_back(std::move(s));
    }
  }

 private:
  static int clampPage(int p) { return p < 0 ? 0 : p >= kPages ? kPages - 1 : p; }
  std::vector<Stroke> pages_[kPages];
  bool dirty_ = false;
};

}  // namespace ebt
