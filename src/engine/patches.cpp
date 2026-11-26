#include "patches.h"
extern "C" {
#include "snes.h"
}

namespace ebt {

// Addresses in the US ROM, bank C0 (map streaming code).
//
// The game keeps a 64x32 tilemap but only fills the 34 columns around the
// 32-column screen. For widescreen we make it fill 34 + 2*N columns instead:
//   - the row loader starts N tiles further left and runs 2*N tiles longer;
//   - horizontal scrolling loads the new column N tiles further out;
//   - the "something is about to scroll into view" spawn check moves out with it.
enum : uint32_t {
  kRowStartStore = 0xC00E44,    // STA $20 with A = first tile x of the row
  kRowCountImm = 0xC00F07,      // operand of CMP #$0022 (tiles per row)
  kColRightCall = 0xC015E7,     // JSR column loader, A = tile x (scrolling right)
  kColLeftCall = 0xC0163B,      // JSR column loader, A = tile x (scrolling left)
  kSpawnRightCall = 0xC015F4,   // JSL spawn check, A = tile x (scrolling right)
  kSpawnLeftCall = 0xC01647,    // JSL spawn check, A = tile x (scrolling left)
  // Sprite table writer: 8-bit A holds the high byte of a sprite piece's
  // 16-bit screen x; the game keeps the piece only for $00 or $FF (-256..255).
  kSpriteXHighCheck = 0xC08D47,
};

static Patches* gSelf = nullptr;

void Patches::attach(Snes* snes) {
  snes_ = snes;
  gSelf = this;
  snes_->hookUser = this;
  setWidescreen(tiles_);
}

void Patches::poke(uint32_t addr, uint8_t value) {
  Cart* c = snes_->cart;
  uint32_t off = addr & 0x3fffff;
  if (off < (uint32_t)c->romSize) c->rom[off] = value;
}

void Patches::setWidescreen(int extraTiles) {
  tiles_ = extraTiles < 0 ? 0 : extraTiles > 12 ? 12 : extraTiles;
  if (!snes_) return;
  poke(kRowCountImm, (uint8_t)(0x22 + 2 * tiles_));
  snes_->cpu->execHook = tiles_ ? &Patches::onExec : nullptr;
}

void Patches::onExec(void* mem, uint32_t pc) {
  if ((pc >> 16) != 0xC0) return;
  Cpu* cpu = ((Snes*)mem)->cpu;
  int n = gSelf->tiles_;
  switch (pc) {
    case kRowStartStore:
    case kColLeftCall:
    case kSpawnLeftCall:
      cpu->a -= n;
      break;
    case kColRightCall:
    case kSpawnRightCall:
      cpu->a += n;
      break;
    case kSpriteXHighCheck:
      // Keep pieces in the right-hand margin (x = 256 .. 255 + 8n). Reporting
      // $FF makes the game store them with the ninth x bit set; the widened
      // PPU reads that range as "right of the screen" instead of "far left".
      if ((cpu->a & 0xff) == 0x01 && ((Snes*)mem)->ram[cpu->x & 0x1fff] < n * 8)
        cpu->a = (cpu->a & 0xff00) | 0xff;
      break;
  }
}

}  // namespace ebt
