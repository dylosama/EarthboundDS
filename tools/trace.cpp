// Development tracer: answers "which code writes this?" questions against the
// user's ROM. Usage: trace rom state frames mode [args]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "engine.h"
extern "C" {
#include "snes.h"
}
static ebt::Engine eng;
static Snes* snes;
static uint32_t curPc, lo, hi;
static std::vector<uint32_t> callStack;   // return-site PCs via JSR/JSL tracking
static std::map<std::string, int> seen;
static std::string mode;
static int budget = 400;

static std::string stackStr() {
  std::string s;
  int n = 0;
  for (auto it = callStack.rbegin(); it != callStack.rend() && n < 6; ++it, ++n) { char b[16]; snprintf(b, 16, " <%06x", *it); s += b; }
  return s;
}
static std::map<uint32_t, uint32_t> pcCount;   // "pcs" mode: every PC executed in [lo,hi)
static std::map<uint32_t, std::vector<uint8_t>> aSeq;   // "findseq": A values seen at each PC
static void (*prevExec)(void*, uint32_t);
static void onExec(void* mem, uint32_t pc) {
  if (prevExec) prevExec(mem, pc);
  Snes* s = (Snes*)mem;
  curPc = pc;
  uint8_t op = s->cart->rom ? snes_read(s, pc) : 0;
  if (op == 0x20 || op == 0x22 || op == 0xFC) callStack.push_back(pc);
  else if ((op == 0x60 || op == 0x6B) && !callStack.empty()) callStack.pop_back();
  if (callStack.size() > 200) callStack.erase(callStack.begin(), callStack.begin() + 100);
  if (mode == "pcs" && pc >= lo && pc < hi) pcCount[pc]++;
  if (mode == "findseq" && pc >= lo && pc < hi) {   // record A's low byte per PC
    auto& v = aSeq[pc];
    if (v.size() < 8192) v.push_back((uint8_t)s->cpu->a);
  }
  if (mode == "exec" && pc >= lo && pc < hi) {
    char b[200]; snprintf(b, 200, "exec %06x A=%04x X=%04x Y=%04x D=%04x S=%04x%s", pc, s->cpu->a, s->cpu->x, s->cpu->y, s->cpu->dp, s->cpu->sp, stackStr().c_str());
    if (budget-- > 0) printf("f%u %s\n", s->frames, b);
  }
}
static void onWrite(Snes* s, uint32_t adr, uint8_t val) {
  uint32_t a = adr;
  if ((a & 0xFE0000) == 0x7E0000) a &= 0x1FFFF;
  else if ((a & 0xFFFF) < 0x2000 && !(a & 0x400000)) a &= 0x1FFF;
  if (mode == "ram" && a >= lo && a < hi) {
    char b[200]; snprintf(b, 200, "ram pc=%06x%s", curPc, stackStr().c_str());
    if (!seen[b]++) printf("f%u [%05x]=%02x %s\n", s->frames, a, val, b);
  }
  if (mode == "ramlog" && a >= lo && a < hi && budget-- > 0)
    printf("f%u [%05x]=%02x pc=%06x%s\n", s->frames, a, val, curPc, stackStr().c_str());
  if (mode == "vram" && (adr & 0xFFFF) == 0x2118 && !(adr & 0x400000)) {
    uint16_t vp = s->ppu->vramPointer;
    if (vp >= lo && vp < hi) { char b[200]; snprintf(b, 200, "direct pc=%06x%s", curPc, stackStr().c_str()); if (!seen[b]++) printf("f%u vram %04x %s\n", s->frames, vp, b); }
  }
}
static void onDma(Snes* s, uint32_t aAdr, uint8_t bAdr, uint8_t val) {
  if (mode == "oam" && bAdr == 0x04) { char b[64]; snprintf(b, 64, "oam dma src=%06x", aAdr & 0xFFFF00); if (!seen[b]++) printf("%s\n", b); }
  if (mode == "vram" && bAdr == 0x18) {
    uint16_t vp = s->ppu->vramPointer;
    if (vp >= lo && vp < hi) {
      char b[200]; snprintf(b, 200, "dma src=%06x pc=%06x%s", aAdr & 0xFFFFF0, curPc, stackStr().c_str());
      if (!seen[b]++) printf("f%u vram %04x inc=%d %s\n", s->frames, vp, s->ppu->vramIncrement, b);
    }
  }
}
int main(int argc, char** argv) {
  if (argc < 7) { fprintf(stderr, "usage: trace rom state frames mode lo hi [hold-buttons]\n"); return 1; }
  std::ifstream f(argv[1], std::ios::binary);
  std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), {});
  if (!eng.loadRom(rom.data(), rom.size(), "out")) return 1;
  snes = eng.snes();
  eng.loadState(argv[2]);
  int frames = atoi(argv[3]);
  mode = argv[4];
  lo = strtoul(argv[5], 0, 16); hi = strtoul(argv[6], 0, 16);
  if (getenv("WIDE")) eng.setWidescreen(atoi(getenv("WIDE")));
  prevExec = snes->cpu->execHook;
  snes->cpu->execHook = onExec;
  snes->writeHook = onWrite;
  snes->dmaHook = onDma;
  for (int i = 7; i < argc; i++) eng.setButton(atoi(argv[i]), true);
  for (int i = 0; i < frames; i++) eng.runFrame();
  if (mode == "pcs") for (auto& p : pcCount) printf("%06x %u\n", p.first, p.second);
  if (mode == "findseq") {   // FINDSEQ=hexbytes: PCs whose A values contain that run, in order
    std::vector<uint8_t> pat;
    const char* h = getenv("FINDSEQ");
    for (; h && h[0] && h[1]; h += 2) { char b[3] = {h[0], h[1], 0}; pat.push_back((uint8_t)strtoul(b, 0, 16)); }
    for (auto& p : aSeq) {
      auto& v = p.second;
      for (size_t i = 0; pat.size() && i + pat.size() <= v.size(); i++)
        if (std::equal(pat.begin(), pat.end(), v.begin() + i)) { printf("%06x match at %zu of %zu\n", p.first, i, v.size()); break; }
    }
  }
  return 0;
}
