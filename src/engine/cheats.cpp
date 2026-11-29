#include "cheats.h"
extern "C" {
#include "snes.h"
}

namespace ebt {

CheatFlags gCheats;
bool gCheatsOn = false;

void setCheats(const CheatFlags& f) {
  gCheats = f;
  gCheatsOn = f.any();
}

// Code addresses in the US ROM (found with the headless tester's write watch).
enum : uint32_t {
  // Jeff's overnight repair (text code 1F D0 nn): C3F1EC stores the chance nn (percent) at
  // DP $12; later, for his first broken item his IQ can handle, rand(0..99) < nn fixes it.
  // Hotels pass 25. At the store, make the chance 100.
  kJeffChanceStore = 0xC3F1F6,   // STA $12, A = chance in percent (16-bit A)
  // Item drop, as a battle starts: one enemy's item goes to $AA10, then its drop rate
  // (0..7, a 2^rate in 128 chance; 7 = always) picks whether it stays. At the AND that
  // reads the rate, make it 7.
  kDropRateAnd = 0xC24DB7,       // AND #$00FF, A = drop rate byte (16-bit A)
  // Walking: the position step routines take the leader's surface flags in X and pick the
  // shallow-water (8) or deep-water (C) step tables, which are slower. At the TXA that
  // reads them, clear the water bits so the normal step is used. (The sprite still sinks
  // into the water: that is drawn from the flags elsewhere.)
  kWalkFlagsA = 0xC02DAA,        // TXA; AND #$000C; CMP #$0008 ...
  kWalkFlagsB = 0xC03032,        // the same in the second copy of the routine
};

void cheatsExecSlow(void* mem, uint32_t pc) {
  Cpu* cpu = ((Snes*)mem)->cpu;
  switch (pc) {
    case kJeffChanceStore:
      if (gCheats.jeffFixes) cpu->a = 100;
      break;
    case kDropRateAnd:
      if (gCheats.alwaysDrops) cpu->a = 7;
      break;
    case kWalkFlagsA:
    case kWalkFlagsB:
      if (gCheats.waterWalk) cpu->x &= ~0x0Cu;
      break;
    default:
      break;
  }
}

}  // namespace ebt
