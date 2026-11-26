// Public engine API shared by every frontend (desktop SDL, headless, Android).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "bottom_ui.h"
#include "patches.h"

struct Snes;

namespace ebt {

// SNES pad bit order used by setButton().
enum Button { kB, kY, kSelect, kStart, kUp, kDown, kLeft, kRight, kA, kX, kL, kR };

class Engine {
 public:
  Engine();
  ~Engine();
  // saveDir: where the battery save (.srm) and companion data (.ebt) live.
  bool loadRom(const uint8_t* data, size_t size, const std::string& saveDir);
  void setButton(int button, bool pressed);
  // Extra columns rendered on each side of the 256-pixel picture (0 = 4:3 original, 72 = 16:9).
  void setWidescreen(int extraColumns);
  int widescreen() const { return wideExtra_; }
  void runFrame();                       // one 60 Hz game tick + UI redraw
  void flush();                          // write saves now (call on pause/exit)

  // Video. Pixels are 0x00RRGGBB.
  const uint32_t* topPixels() const { return top_.data(); }
  int topW() const { return topW_; }
  int topH() const { return 224; }
  const uint32_t* bottomPixels() const { return canvas_.data(); }
  int bottomW() const { return kBottomW; }
  int bottomH() const { return kBottomH; }

  // Audio: interleaved stereo for the frame just run (sampleRate / 60 frames).
  void audio(int16_t* out, int frames);

  // Bottom-screen input, in bottom-canvas coordinates.
  void touch(int x, int y, int action) { ui_.touch(x, y, action); }
  void uiAction(UiAction a) { ui_.action(a); }

  // Development access.
  Snes* snes() { return snes_; }
  GameData& game() { return game_; }
  Tracker& tracker() { return tracker_; }
  Guide& guide() { return guide_; }
  BottomUI& ui() { return ui_; }
  bool loadState(const std::string& path);
  bool saveState(const std::string& path);

 private:
  void saveBattery();
  Snes* snes_ = nullptr;
  std::vector<uint8_t> rom_;
  std::vector<uint32_t> top_;
  int topW_ = 400;
  int wideExtra_ = 72;   // 400x224, 16:9
  Canvas canvas_;
  GameData game_;
  Tracker tracker_;
  Guide guide_;
  BottomUI ui_;
  Patches patches_;
  std::string srmPath_, trkPath_;
  std::vector<uint8_t> lastSram_;
  uint64_t frame_ = 0;
};

}  // namespace ebt
