// Headless script runner used for development/testing: runs the core without a
// window, driven by a small command script, and can dump screenshots / RAM.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <map>
#include "engine.h"
extern "C" {
#include "snes.h"
}
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static ebt::Engine eng;
static Snes* snes;
static std::vector<uint8_t> pix(512 * 480 * 4);
static int16_t audio[2 * 800];
static std::string outdir = "out";

static std::vector<uint8_t> readFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}
static void frame() {
  eng.runFrame();
  eng.audio(audio, 800);
}
static void writePng(const std::string& name, const uint32_t* p, int w, int h, int scale) {
  std::vector<uint8_t> rgb(w * scale * h * scale * 3);
  for (int y = 0; y < h * scale; y++)
    for (int x = 0; x < w * scale; x++) {
      uint32_t v = p[(y / scale) * w + x / scale];
      uint8_t* d = &rgb[(y * w * scale + x) * 3];
      d[0] = v >> 16; d[1] = v >> 8; d[2] = v;
    }
  stbi_write_png((outdir + "/" + name + ".png").c_str(), w * scale, h * scale, 3, rgb.data(), w * scale * 3);
}
static void shot(const std::string& name) { writePng(name, eng.topPixels(), eng.topW(), eng.topH(), 1); }
static const std::map<std::string, int> btn = {{"B",0},{"Y",1},{"SELECT",2},{"START",3},{"UP",4},{"DOWN",5},{"LEFT",6},{"RIGHT",7},{"A",8},{"X",9},{"L",10},{"R",11}};

int main(int argc, char** argv) {
  if (argc < 3) { fprintf(stderr, "usage: headless rom script [outdir]\n"); return 1; }
  if (argc > 3) outdir = argv[3];
  auto rom = readFile(argv[1]);
  if (!eng.loadRom(rom.data(), rom.size(), outdir)) return 1;
  snes = eng.snes();
  for (auto& b : eng.guide().unknownItems(eng.game())) fprintf(stderr, "guide: unknown item '%s'\n", b.c_str());
  std::ifstream sc(argv[2]);
  std::string line;
  while (std::getline(sc, line)) {
    std::istringstream is(line);
    std::string cmd; is >> cmd;
    if (cmd.empty() || cmd[0] == '#') continue;
    if (cmd == "wait") { int n; is >> n; while (n--) frame(); }
    else if (cmd == "press") { std::string b; int n = 4, after = 12; is >> b >> n >> after;
      snes_setButtonState(snes, 1, btn.at(b), true); while (n--) frame();
      snes_setButtonState(snes, 1, btn.at(b), false); while (after--) frame(); }
    else if (cmd == "hold") { std::string b; is >> b; snes_setButtonState(snes, 1, btn.at(b), true); }
    else if (cmd == "release") { std::string b; is >> b; snes_setButtonState(snes, 1, btn.at(b), false); }
    else if (cmd == "shot") { std::string n; is >> n; shot(n); }
    else if (cmd == "bshot") { std::string n; is >> n; writePng(n, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 2); }
    else if (cmd == "wide") { int e; is >> e; eng.setWidescreen(e); }
    else if (cmd == "ppu") { Ppu* p = snes->ppu; printf("mode %d", p->mode); for (int i = 0; i < 4; i++) printf(" | bg%d h%d v%d map%04x %c%c tiles%04x main%d", i + 1, p->bgLayer[i].hScroll, p->bgLayer[i].vScroll, p->bgLayer[i].tilemapAdr, p->bgLayer[i].tilemapWider ? 'W' : '-', p->bgLayer[i].tilemapHigher ? 'H' : '-', p->bgLayer[i].tileAdr, p->layer[i].mainScreenEnabled); printf("\n"); }
    else if (cmd == "tab") { int t; is >> t; eng.ui().setTab(t); }
    else if (cmd == "tap") { int x, y; is >> x >> y; eng.touch(x, y, 0); eng.touch(x, y, 2); }
    else if (cmd == "ui") { int a; is >> a; eng.uiAction((ebt::UiAction)a); }
    else if (cmd == "poke") { unsigned a, v; is >> std::hex >> a >> v; snes->ram[a & 0x1ffff] = v; }
    else if (cmd == "save") { std::string n; is >> n; std::vector<uint8_t> st(4 << 20); int sz = snes_saveState(snes, st.data());
      std::ofstream(n, std::ios::binary).write((char*)st.data(), sz); }
    else if (cmd == "load") { std::string n; is >> n; auto st = readFile(n); if (!snes_loadState(snes, st.data(), st.size())) fprintf(stderr, "load failed\n"); }
    else if (cmd == "ram") { unsigned a, n; is >> std::hex >> a >> n; printf("%05x:", a); for (unsigned i = 0; i < n; i++) printf(" %02x", snes->ram[(a + i) & 0x1ffff]); printf("\n"); }
    else if (cmd == "dumpram") { std::string n; is >> n; std::ofstream(n, std::ios::binary).write((char*)snes->ram, 0x20000); }
    else if (cmd == "dumpvram") { std::string n; is >> n; std::ofstream(n, std::ios::binary).write((char*)snes->ppu->vram, 0x10000); }
    else fprintf(stderr, "unknown cmd %s\n", cmd.c_str());
  }
  return 0;
}
