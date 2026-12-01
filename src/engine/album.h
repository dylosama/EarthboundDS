// The photographer's pictures, as the top screen showed them the moment each was taken
// (the frame before his flash), kept next to the save. One per photo spot (0..31).
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ebt {

class Album {
 public:
  static constexpr int kThumbW = 96, kThumbH = 54;
  struct Photo {
    int w = 0, h = 0;
    std::vector<uint16_t> px;      // RGB565, w x h
    std::vector<uint32_t> thumb;   // 0x00RRGGBB, kThumbW x kThumbH (made once)
  };
  const Photo* get(int i) const { auto it = photos_.find(i); return it == photos_.end() ? nullptr : &it->second; }
  int count() const { return (int)photos_.size(); }
  // A picture for spot i from pixels 0x00RRGGBB (w x h); replaces any earlier one.
  void put(int i, const uint32_t* px, int w, int h);
  void clear() { dirty_ = !photos_.empty(); photos_.clear(); }
  bool dirty() const { return dirty_; }
  void touched() { dirty_ = true; }
  bool save(const std::string& path, bool later = false);
  bool load(const std::string& path);

 private:
  void makeThumb(Photo& p);
  std::map<int, Photo> photos_;
  bool dirty_ = false;
};

}  // namespace ebt
