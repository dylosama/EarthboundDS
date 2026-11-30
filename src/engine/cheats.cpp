#include "cheats.h"
#include <vector>
extern "C" {
#include "snes.h"
}

namespace ebt {

CheatFlags gCheats;
bool gCheatsOn = false;
static std::vector<ToolboxRepair> gRepairs;

void setCheats(const CheatFlags& f) {
  gCheats = f;
  gCheatsOn = f.any();
}

bool takeToolboxRepair(ToolboxRepair& r) {
  if (gRepairs.empty()) return false;
  r = gRepairs.front();
  gRepairs.erase(gRepairs.begin());
  return true;
}

// Code addresses in the US ROM (found with the headless tester's write watch).
enum : uint32_t {
  // Jeff's overnight repair (text code 1F D0 nn): C3F1EC stores the chance nn (percent) at
  // DP $12; later, for his first broken item his IQ can handle, rand(0..99) < nn fixes it.
  // Hotels pass 25. At the store, make the chance 100.
  kJeffChanceStore = 0xC3F1F6,   // STA $12, A = chance in percent (16-bit A)
  // ...and its "nothing in Jeff's Goods was fixed" exit (LDA #0, then PLD / RTL at C3F2AF;
  // the routine returns the fixed item's old id, or 0). The toolbox gets its turn here.
  kRepairNone = 0xC3F2AC,
  kRepairReturn = 0xC3F2AF,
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
  // Give an item (JSL; A = character id, or $FF for whoever has room; X = item id). Returns
  // the character id that took it, or 0 when there is no room. Every way of getting an
  // item comes through here (text code 1D 00, presents, battle drops, shops...), and so
  // does Escargo Express handing stored items back, called from C1920D.
  kGiveItem = 0xC18BC6,
  kEscargoDeliverReturn = 0xC19210,   // that call's return address as pushed by its JSL
};

static const uint32_t kItemTable = 0x155000;   // ROM file offset; 39-byte records
static const uint32_t kChar = 0x99CE, kCharSize = 95, kCharItems = 35, kSlots = 14;

static const uint8_t* item(Snes* s, int id) { return s->cart->rom + kItemTable + 39 * id; }
static bool isBroken(Snes* s, int id) { return id > 0 && id < 254 && item(s, id)[25] == 8; }

static int storageCount(const uint8_t* ram) {
  int n = 0;
  while (n < (int)kStorageSize && ram[kStorageList + n]) n++;
  return n;
}

// A free Goods slot of a party member (1..4), or -1.
static int freeSlot(const uint8_t* ram, int id) {
  for (int k = 0; k < (int)kSlots; k++)
    if (!ram[kChar + kCharSize * (id - 1) + kCharItems + k]) return k;
  return -1;
}

static bool inParty(const uint8_t* ram, int id) {
  for (int s = 0; s < 6; s++) if (ram[0x986F + s] == id) return true;
  return false;
}

// Return from the routine now, as its own RTL would (16-bit registers, as it leaves them).
static void returnLong(Snes* s, uint16_t a) {
  Cpu* c = s->cpu;
  uint8_t* st = s->ram;
  uint16_t sp = c->sp;
  uint16_t lo = st[(uint16_t)(sp + 1)], hi = st[(uint16_t)(sp + 2)], bank = st[(uint16_t)(sp + 3)];
  c->sp = sp + 3;
  c->pc = (uint16_t)((hi << 8 | lo) + 1);
  c->k = (uint8_t)bank;
  c->mf = false; c->xf = false; c->c = false;
  c->a = a;
}

static void giveItem(Snes* s) {
  Cpu* c = s->cpu;
  uint8_t* ram = s->ram;
  uint16_t sp = c->sp;
  uint32_t ret = ram[(uint16_t)(sp + 1)] | ram[(uint16_t)(sp + 2)] << 8 | (uint32_t)ram[(uint16_t)(sp + 3)] << 16;
  if (ret == kEscargoDeliverReturn) return;   // taking it back out of storage: as the game does
  int id = c->x & 0xff;
  if (!isBroken(s, id)) return;
  int n = storageCount(ram);
  if (n >= (int)kStorageSize) return;   // toolbox full: the game's own way
  ram[kStorageList + n] = (uint8_t)id;
  int who = c->a & 0xff;
  if (who == 0xff || who < 1 || who > 4) who = ram[0x986F] >= 1 && ram[0x986F] <= 4 ? ram[0x986F] : 1;
  returnLong(s, (uint16_t)who);   // "got it": the game's message follows as usual
}

static uint32_t gRng = 0x2545f491u;

static void repairFromToolbox(Snes* s) {
  Cpu* c = s->cpu;
  uint8_t* ram = s->ram;
  int chance = ram[(uint16_t)(c->dp + 0x12)] | ram[(uint16_t)(c->dp + 0x13)] << 8;
  int iq = ram[kChar + kCharSize * 2 + 27];   // Jeff
  int n = storageCount(ram);
  for (int i = 0; i < n; i++) {
    int id = ram[kStorageList + i];
    if (!isBroken(s, id) || item(s, id)[32] > iq) continue;
    // the first one he can handle gets the night's one roll, as in his own Goods
    gRng = gRng * 1103515245u + 12345u + s->frames;
    if ((int)((gRng >> 16) % 100) >= chance) return;   // not tonight: the game's "nothing"
    int fixed = item(s, id)[33];
    ToolboxRepair r;
    r.from = id; r.to = fixed;
    int dest = -1, slot = -1;
    if ((slot = freeSlot(ram, 3)) >= 0) dest = 3;   // Jeff first, then whoever has room
    for (int m = 0; dest < 0 && m < 6; m++) {
      int pid = ram[0x986F + m];
      if (pid >= 1 && pid <= 4 && inParty(ram, pid) && (slot = freeSlot(ram, pid)) >= 0) dest = pid;
    }
    if (dest > 0) {
      ram[kChar + kCharSize * (dest - 1) + kCharItems + slot] = (uint8_t)fixed;
      for (int k = i; k + 1 < (int)kStorageSize; k++) ram[kStorageList + k] = ram[kStorageList + k + 1];
      ram[kStorageList + kStorageSize - 1] = 0;
      r.wentTo = dest;
    } else {
      ram[kStorageList + i] = (uint8_t)fixed;   // no room anywhere: it waits in the toolbox, fixed
      r.wentTo = 0;
    }
    if (gRepairs.size() < 8) gRepairs.push_back(r);
    c->a = (uint16_t)id;   // the game's own message: "Jeff fixed the ..."
    c->pc = (uint16_t)(kRepairReturn & 0xffff);
    return;
  }
}

void cheatsExecSlow(void* mem, uint32_t pc) {
  Snes* s = (Snes*)mem;
  Cpu* cpu = s->cpu;
  switch (pc) {
    case kJeffChanceStore:
      if (gCheats.jeffFixes) cpu->a = 100;
      break;
    case kRepairNone:
      if (gCheats.toolbox) repairFromToolbox(s);
      break;
    case kDropRateAnd:
      if (gCheats.alwaysDrops) cpu->a = 7;
      break;
    case kWalkFlagsA:
    case kWalkFlagsB:
      if (gCheats.waterWalk) cpu->x &= ~0x0Cu;
      break;
    case kGiveItem:
      if (gCheats.toolbox) giveItem(s);
      break;
    default:
      break;
  }
}

}  // namespace ebt
