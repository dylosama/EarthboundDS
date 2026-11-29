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
  // NPC draw range: LDA $0B16,X / CMP #$0140 / BCC / CMP #$FFC0 / BCC hide. The game
  // draws an entity only for screen x in -64..319; widen both ends by the margin.
  kEntityRightImm = 0xC0DB4A,   // operand of CMP #$0140 (320)
  kEntityLeftImm = 0xC0DB4F,    // operand of CMP #$FFC0 (-64)
  // Game-state markers (found with tools/trace on the device):
  kFileSelectOpen = 0xC1F050,      // file-select menu opens; never runs in the attract demo
  kAttractSeqLo = 0xC4DC40,        // attract-demo scene sequencer; each scene loads a demo
  kAttractSeqHi = 0xC4DCA0,        //   party via C4D9DD, so the tracker must ignore it
  kKeyboardLoop = 0xC1E7E5,        // naming keyboard: per-frame input call, D = its locals
  kTextChar = 0xC10CB6,            // window text printer: A = the game text code being drawn
  kSwirl = 0xC0AE34,               // screen effects on the field: the battle swirl (with the colour window), door fades
  kHaltLoop = 0xC1018C,            // the game waiting forever (after saving and choosing End: "power OFF")
  kBattleCode = 0xC2DCD8,          // runs every battle frame and only in battles (found by profiling battles against visions)
  kCreditsLoop = 0xC4E4F9,         // the ending's cast and staff credits: runs every frame of both, nowhere else (profiled)
  kMenuLoop = 0xC11BBB,            // menu selection: per-frame input check, D = its locals (D+0x20 = selected item)
};

bool Patches::swirling() const {
  return snes_ && swirlFrame_ && snes_->frames - swirlFrame_ <= 3;
}

uint32_t Patches::battleCodeAge() const {
  return snes_ && battleFrame_ ? snes_->frames - battleFrame_ : 0xffffffffu;
}

bool Patches::creditsRolling() const {
  return snes_ && creditsFrame_ && snes_->frames - creditsFrame_ <= 2;
}

bool Patches::halted() const {
  return snes_ && haltFrame_ && snes_->frames - haltFrame_ <= 1;
}

bool Patches::menuActive() const {
  return menuSeen_ && snes_ && snes_->frames - menuFrame_ <= 2;
}

bool Patches::keyboardActive() const {
  return kbSeen_ && snes_ && snes_->frames - kbFrame_ <= 2;
}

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
  int right = 320 + 8 * tiles_, left = (-64 - 8 * tiles_) & 0xffff;
  poke(kEntityRightImm, right & 0xff); poke(kEntityRightImm + 1, right >> 8);
  poke(kEntityLeftImm, left & 0xff); poke(kEntityLeftImm + 1, left >> 8);
  snes_->cpu->execHook = &Patches::onExec;   // always on: also tracks game state
}

void Patches::onExec(void* mem, uint32_t pc) {
  if (pc == kKeyboardLoop) {
    Snes* s = (Snes*)mem;
    gSelf->kbDp_ = s->cpu->dp; gSelf->kbFrame_ = s->frames; gSelf->kbSeen_ = true;
    return;
  }
  if (pc == kSwirl) {
    // This routine also runs the screen fades through doors; only the battle swirl draws
    // with the colour window, so count it only then.
    Ppu* ppu = ((Snes*)mem)->ppu;
    if (ppu->windowLayer[5].window1enabled || ppu->windowLayer[5].window2enabled) gSelf->swirlFrame_ = ((Snes*)mem)->frames;
    return;
  }
  if (pc == kBattleCode) { gSelf->battleFrame_ = ((Snes*)mem)->frames; return; }
  if (pc == kCreditsLoop) { gSelf->creditsFrame_ = ((Snes*)mem)->frames; return; }
  if (pc == kHaltLoop) { gSelf->haltFrame_ = ((Snes*)mem)->frames; return; }
  if (pc == kMenuLoop) {
    Snes* s = (Snes*)mem;
    gSelf->menuDp_ = s->cpu->dp; gSelf->menuFrame_ = s->frames; gSelf->menuSeen_ = true;
    return;
  }
  if (pc == kTextChar) {
    if (gSelf->text_.size() < 4096) gSelf->text_.push_back((uint8_t)((Snes*)mem)->cpu->a);
    return;
  }
  if (pc == kFileSelectOpen) { gSelf->inGame_ = true; gSelf->fileSelects_++; return; }
  if (pc >= kAttractSeqLo && pc < kAttractSeqHi) { gSelf->inGame_ = false; return; }
  if ((pc >> 16) != 0xC0) return;
  int n = gSelf->tiles_;
  if (!n) return;
  Cpu* cpu = ((Snes*)mem)->cpu;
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
