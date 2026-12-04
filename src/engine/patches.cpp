#include "patches.h"
#include "cheats.h"
#include <algorithm>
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
  // Scrolling right, the game loads the map's blocks (C00BDC, into 7E:F000) and the collision
  // map built from them (C00D7E, 7E:E000, 64x64 tiles) 41 tiles right of the view's left edge,
  // and scrolling left 16 tiles left of it. People spawn (C0222B) within a ring around the view
  // (-64..320 px), and their surface flags (7E:2BAA; "behind the foreground" puts their sprite
  // under BG2's bushes and roofs) are worked out from the collision under them there and kept
  // while they stand still. Widening the ring by the full margin reached 49 tiles out, past the
  // loaded collision: a Shark entering on the right stood behind a bush. The ring is widened
  // only as far as the buffers allow, and the right-hand loads move out to cover it. The blocks
  // buffer has 16 slots of 4-tile columns (slot = block x & 15), and a vertical scroll rebuilds
  // each new collision row from all 16 slots (C00AC5 loads 16 blocks from 16 tiles left, then
  // C00CF3). So the loads must stay within 16 blocks of the left load at -16 whatever the
  // alignment: through 44 tiles. 0.2.1 loaded through 47; the rightmost columns of rows loaded
  // while scrolling up or down then came from the block 64 tiles to the left, and as the view
  // moved right they came into sight unrefreshed: invisible walls until a battle reloaded the
  // map. Now: loads at 41 + min(N, 3), the ring -120..344 px (one tile inside, as the game's own
  // 320 is with its load at 41).
  kBlockRightCall = 0xC015CE,   // JSR C00BDC, A = tile x (scrolling right)
  kCollRightCall = 0xC015DB,    // JSR C00D7E, A = tile x (scrolling right)
  // Sprite table writer: 8-bit A holds the high byte of a sprite piece's
  // 16-bit screen x; the game keeps the piece only for $00 or $FF (-256..255).
  kSpriteXHighCheck = 0xC08D47,
  // NPC draw range: LDA $0B16,X / CMP #$0140 / BCC / CMP #$FFC0 / BCC hide. The game
  // draws an entity only for screen x in -64..319; widen both ends by the margin.
  kEntityRightImm = 0xC0DB4A,   // operand of CMP #$0140 (320)
  kEntityLeftImm = 0xC0DB4F,    // operand of CMP #$FFC0 (-64)
  // "Is this entity on screen?" (C0C711; the action-script routines at C0A4A8/C0A4B2 draw an
  // entity only while it says yes). It takes the left of the sprite, screen x minus a per-size
  // half width (table C42A1F), and says yes for 0..255 only, which would hide such sprites in
  // the wide margins. At C0C72E A holds that left x and X the size index.
  kOnScreenLeft = 0xC0C72E,
  kOnScreenSizeTable = 0xC42A1F,
  // "Is this entity near the view?" (C0C6B6, called from many action scripts: Onett's traffic,
  // walkers and other movers remove themselves once it says no). x relative to the view's left
  // must be in -64..319: CMP #$FFC0 / CMP #$0140. Widened like the draw range above.
  kNearLeftImm = 0xC0C6F4,      // operand of CMP #$FFC0 (-64)
  kNearRightImm = 0xC0C6F9,     // operand of CMP #$0140 (320)
  // Map objects spawn (C0222B) only off screen and within 64 pixels of it: screen x must not be
  // in 0..255 (unsigned CMP #$0100, two copies) and must be in -64..320 (LDA #$FFC0 / #$0140).
  // So a car could appear in plain view in the margins. Widened to the wide picture: the
  // on-screen test sees x + 8n against 256 + 16n, the ring grows by the margin.
  kSpawnVisCmpA = 0xC02369,     // CMP #$0100 with A = object screen x
  kSpawnVisCmpB = 0xC02382,     // the same, other path
  kSpawnRingLeftImm = 0xC02396, // operand of LDA #$FFC0 (-64)
  kSpawnRingRightImm = 0xC023AC,// operand of LDA #$0140 (320)
  // Game-state markers (found with tools/trace on the device):
  kFileSelectOpen = 0xC1F050,      // file-select menu opens; never runs in the attract demo
  kAttractSeqLo = 0xC4DC40,        // attract-demo scene sequencer; each scene loads a demo
  kAttractSeqHi = 0xC4DCA0,        //   party via C4D9DD, so the tracker must ignore it
  // HP/PP box blink (C3E450, run each frame by the window tick while 7E:89C9 is set): it
  // picks one of two colour sets by frame counter bit 2. Its BEQ to the second set; skipping
  // it keeps the first, the box's normal colours.
  kHpFlashBeq = 0xC3E461,
  kKeyboardLoop = 0xC1E7E5,        // naming keyboard: per-frame input call, D = its locals
  kTextChar = 0xC10CB6,            // window text printer: A = the game text code being drawn
  kSwirl = 0xC0AE34,               // screen effects on the field: the battle swirl (with the colour window), door fades
  kHaltLoop = 0xC1018C,            // the game waiting forever (after saving and choosing End: "power OFF")
  kBattleCode = 0xC2DCD8,          // runs every battle frame and only in battles (found by profiling battles against visions)
  kCreditsLoop = 0xC4E4F9,         // the ending's cast and staff credits: runs every frame of both, nowhere else (profiled)
  kMenuLoop = 0xC11BBB,            // menu selection: per-frame input check, D = its locals (D+0x20 = selected item)
  // "Is the leader inside this entity's box?" (C46E74: 1 while |var0 - x| < var2 and |var1 - y| < var3,
  // vars at $0E5E/$0E9A/$0ED6/$0F12 + 2 * entity $1A42; at C46E7C its locals are set up, and
  // C46EEE answers 1 and returns). The lady monkey by the cave at Stonehenge (NPC 632, action
  // 0x11C, there while Bubble Monkey is with you) waits with it until the leader is out of the box
  // 432,4264, then sends Bubble Monkey away. In the game she only appears as you come out of that
  // cave, inside the box, after he threw the rope (the gum under the coil, flag 0x137). The wide
  // spawn ring (see kSpawnRingRightImm) made her appear from the path east of Stonehenge on the
  // way from Tessie, outside the box: he left at once and the rope could never come down. Until
  // the rope is down the box answers yes, so she keeps waiting.
  kInBoxCheck = 0xC46E7C,
  kInBoxYes = 0xC46EEE,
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
  poke(kNearRightImm, right & 0xff); poke(kNearRightImm + 1, right >> 8);
  poke(kNearLeftImm, left & 0xff); poke(kNearLeftImm + 1, left >> 8);
  int ringR = std::min(right, 344), ringL = std::max(-64 - 8 * tiles_, -120) & 0xffff;   // see kBlockRightCall
  poke(kSpawnRingRightImm, ringR & 0xff); poke(kSpawnRingRightImm + 1, ringR >> 8);
  poke(kSpawnRingLeftImm, ringL & 0xff); poke(kSpawnRingLeftImm + 1, ringL >> 8);
  int vis = 256 + 16 * tiles_;
  for (uint32_t a : {kSpawnVisCmpA, kSpawnVisCmpB}) { poke(a + 1, vis & 0xff); poke(a + 2, vis >> 8); }
  snes_->cpu->execHook = &Patches::onExec;   // always on: also tracks game state
}

void Patches::onExec(void* mem, uint32_t pc) {
  cheatsExec(mem, pc);   // the Cheats tab's options (cheats.cpp)
  if (pc == kHpFlashBeq) {
    if (gSelf->shopOpen_) ((Snes*)mem)->cpu->pc = (uint16_t)((kHpFlashBeq + 2) & 0xffff);
    return;
  }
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
  if ((pc & 0x3fffff) == (kInBoxCheck & 0x3fffff)) {
    Snes* s = (Snes*)mem;
    int x = 2 * (s->ram[0x1A42] | s->ram[0x1A43] << 8);
    auto w = [&](int a) { return s->ram[(a + x) & 0x1ffff] | s->ram[(a + x + 1) & 0x1ffff] << 8; };
    bool ropeDown = s->ram[0x9C08 + ((0x137 - 1) >> 3)] & (1 << ((0x137 - 1) & 7));
    if (w(0x0E5E) == 432 && w(0x0E9A) == 4264 && !ropeDown) s->cpu->pc = (uint16_t)(kInBoxYes & 0xffff);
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
  // The checks widened below can also run from the FastROM mirror (bank 80).
  if ((pc >> 16) == 0x80) { uint32_t c = pc | 0x400000; if (c == kSpawnVisCmpA || c == kSpawnVisCmpB || c == kOnScreenLeft) pc = c; }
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
    case kBlockRightCall:
    case kCollRightCall:
      cpu->a += std::min(n, 3);   // the ring reaches 43 tiles out: loaded through 44 (16 blocks; see above)
      break;
    case kSpawnVisCmpA:
    case kSpawnVisCmpB:
      cpu->a = (uint16_t)(cpu->a + n * 8);   // compared with 256 + 16n (poked)
      break;
    case kOnScreenLeft: {
      // Widen the test to the wide picture: on screen while any of the sprite is in
      // -8n .. 255+8n (its left edge up to the right margin's end, its right edge, two
      // offsets on, past the left margin's start). Report such a sprite as inside 0..255.
      const Snes* s = (const Snes*)mem;
      uint32_t t = (kOnScreenSizeTable & 0x3fffff) + (cpu->x & 0xffff);
      int off = (int16_t)(s->cart->rom[t % s->cart->romSize] | s->cart->rom[(t + 1) % s->cart->romSize] << 8);
      int left = (int16_t)cpu->a, m = n * 8;
      if (left >= -m - 2 * off && left <= 255 + m) cpu->a = (uint16_t)(left < 0 ? 0 : left > 255 ? 255 : left);
      break;
    }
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
