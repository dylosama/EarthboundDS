// Runtime game patches. Nothing is written to the ROM file: bytes are changed
// in the loaded copy and CPU hooks adjust registers at known code addresses.
#pragma once
#include <cstdint>

struct Snes;

namespace ebt {

class Patches {
 public:
  void attach(Snes* snes);
  // extraTiles: additional 8-pixel columns kept loaded on each side of the screen.
  void setWidescreen(int extraTiles);

 private:
  static void onExec(void* mem, uint32_t pc);
  void poke(uint32_t addr, uint8_t value);
  Snes* snes_ = nullptr;
  int tiles_ = 0;
};

}  // namespace ebt
