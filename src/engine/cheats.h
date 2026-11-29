// Optional cheats (the Cheats tab). Each is a CPU hook at a known code address in the US
// ROM that adjusts a register as the game's own routine runs; nothing in the ROM is changed.
#pragma once
#include <cstdint>

namespace ebt {

struct CheatFlags {
  bool jeffFixes = false;    // Jeff repairs a broken item every night (his IQ still has to be enough)
  bool alwaysDrops = false;  // enemies always leave the item they carry (rare gear included)
  bool waterWalk = false;    // wading through water at the normal walking speed
  bool any() const { return jeffFixes || alwaysDrops || waterWalk; }
};

extern CheatFlags gCheats;
extern bool gCheatsOn;   // any() cached for the per-instruction hook

void setCheats(const CheatFlags& f);
void cheatsExecSlow(void* mem, uint32_t pc);
inline void cheatsExec(void* mem, uint32_t pc) { if (gCheatsOn) cheatsExecSlow(mem, pc); }

}  // namespace ebt
