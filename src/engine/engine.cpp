#include "engine.h"
#include <cstring>
#include <fstream>
extern "C" {
#include "snes.h"
}

namespace ebt {

static std::vector<uint8_t> readFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}

Engine::Engine() : raw_(512 * 480 * 4), top_(512 * 224), canvas_(kBottomW, kBottomH), ui_(game_, tracker_, guide_) {}

Engine::~Engine() {
  if (snes_) { flush(); snes_free(snes_); }
}

bool Engine::loadRom(const uint8_t* data, size_t size, const std::string& saveDir) {
  if (size & 0x200) { data += 0x200; size -= 0x200; }  // copier header
  rom_.assign(data, data + size);
  if (snes_) snes_free(snes_);
  snes_ = snes_init();
  if (!snes_loadRom(snes_, rom_.data(), (int)rom_.size())) return false;
  snes_setPixelFormat(snes_, pixelFormatXRGB);
  if (!game_.attach(rom_.data(), rom_.size(), snes_->ram)) return false;
  srmPath_ = saveDir + "/earthbound.srm";
  trkPath_ = saveDir + "/earthbound.ebt";
  lastSram_ = readFile(srmPath_);
  if (!lastSram_.empty()) snes_loadBattery(snes_, lastSram_.data(), (int)lastSram_.size());
  tracker_ = Tracker();
  tracker_.load(trkPath_);
  return true;
}

void Engine::setButton(int button, bool pressed) { if (snes_) snes_setButtonState(snes_, 1, button, pressed); }

void Engine::runFrame() {
  if (!snes_) return;
  snes_runFrame(snes_);
  frame_++;
  snes_setPixels(snes_, raw_.data());
  for (int y = 0; y < 224; y++) {
    const uint32_t* s = (const uint32_t*)&raw_[(y * 2 + 16) * 512 * 4];
    uint32_t* d = &top_[y * topW_];
    for (int x = 0; x < 256; x++) d[x] = s[x * 2] & 0xffffff;
  }
  if (game_.partyMember(0)) {   // only count time once a game is actually in progress
    tracker_.update(game_);
    if (frame_ % 30 == 0) guide_.evaluate(game_, tracker_);
  }
  ui_.draw(canvas_, frame_);
  if (frame_ % 600 == 0) flush();
}

void Engine::audio(int16_t* out, int frames) { if (snes_) snes_setSamples(snes_, out, frames); }

void Engine::saveBattery() {
  std::vector<uint8_t> buf(0x20000);
  int n = snes_saveBattery(snes_, buf.data());
  if (n <= 0) return;
  buf.resize(n);
  if (buf == lastSram_) return;
  std::ofstream(srmPath_, std::ios::binary).write((const char*)buf.data(), n);
  lastSram_ = buf;
}

void Engine::flush() {
  if (!snes_) return;
  saveBattery();
  if (tracker_.dirty || frame_ % 600 == 0) tracker_.save(trkPath_);
}

bool Engine::saveState(const std::string& path) {
  std::vector<uint8_t> st(4 << 20);
  int n = snes_saveState(snes_, st.data());
  return (bool)std::ofstream(path, std::ios::binary).write((const char*)st.data(), n);
}
bool Engine::loadState(const std::string& path) {
  auto st = readFile(path);
  return !st.empty() && snes_loadState(snes_, st.data(), (int)st.size());
}

}  // namespace ebt
