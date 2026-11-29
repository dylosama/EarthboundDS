// Headless script runner used for development/testing: runs the core without a
// window, driven by a small command script, and can dump screenshots / RAM.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <map>
#include <zlib.h>
#include "engine.h"
#include "icons.h"
extern "C" {
#include "snes.h"
int ppu_windowEdge(Ppu* ppu, int w, bool left, int y);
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
// Trailer capture: "rec file" writes every following frame (top picture with its
// sub-pixel scroll and fixed mask, bottom screen, sound) deflated to `file`, until "stop".
static std::vector<uint8_t> pcBits;   // pcprof: code addresses run while on
static void (*pcPrev)(void*, uint32_t) = nullptr;
static void pcHook(void* m, uint32_t pc) { pcBits[pc >> 3 & 0x1fffff] |= 1 << (pc & 7); if (pcPrev) pcPrev(m, pc); }
static gzFile recF = nullptr;
static void recordFrame() {
  if (!recF) return;
  int hdr[4] = {eng.topW(), eng.topH(), eng.topShiftX4(), eng.topShiftY4()};
  gzwrite(recF, hdr, sizeof hdr);
  gzwrite(recF, eng.topPixels(), eng.topW() * eng.topH() * 4);
  gzwrite(recF, eng.topFixed(), eng.topW() * eng.topH());
  gzwrite(recF, eng.bottomPixels(), eng.bottomW() * eng.bottomH() * 4);
  gzwrite(recF, audio, sizeof audio);
}
static void frame() {
  static const bool god = getenv("GOD") != nullptr;   // tests: the party's HP kept full
  if (god) {
    uint8_t* r = snes->ram;
    auto w16 = [&](uint32_t a, int v) { r[a] = (uint8_t)v; r[a + 1] = (uint8_t)(v >> 8); };
    for (int s = 0; s < 8; s++) {
      uint32_t b = 0x9FAC + s * 0x4E;
      if (r[b + 0x0C] && r[b + 0x0E] == 0) { w16(b + 0x11, 900); w16(b + 0x13, 900); for (int k = 0; k < 7; k++) r[b + 0x1D + k] = 0; }
    }
    for (int id = 0; id < 4; id++) { uint32_t c = 0x99CE + 95 * id; w16(c + 69, 900); w16(c + 71, 900); for (int k = 0; k < 7; k++) r[c + 14 + k] = 0; }
  }
  eng.runFrame();
  static const bool hapLog = getenv("HAPLOG") != nullptr;   // tests: each vibration the app would play
  if (int h = eng.ui().takeHaptic(); h && hapLog) printf("haptic %d at frame %d\n", h, (int)snes->frames);
  eng.audio(audio, 800);
  recordFrame();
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
    fflush(stdout);   // the tool aborts at exit: keep what each command printed
    std::istringstream is(line);
    std::string cmd; is >> cmd;
    if (cmd.empty() || cmd[0] == '#') continue;
    if (cmd == "wait") { int n; is >> n; while (n--) frame(); }
    else if (cmd == "hidetop") { int v; is >> v; auto st = eng.ui().settings(); st.battleHideTop = v != 0; eng.ui().setSettings(st); }
    else if (cmd == "menulog") {   // menulog N: N frames, the open menu on each
      int n; is >> n;
      while (n--) {
        frame();
        auto m = eng.menuDebug();
        printf("f%u menu %d cur %d n %zu %s\n", (unsigned)snes->frames, m.active, m.cur, m.items.size(), m.items.empty() ? "" : m.items[0].label.c_str());
      }
    }
    else if (cmd == "rec") { std::string n; is >> n; recF = gzopen(n.c_str(), "wb1"); }
    else if (cmd == "stop") { if (recF) gzclose(recF); recF = nullptr; }
    else if (cmd == "smoothscroll") { int v; is >> v; eng.setSmoothScroll(v != 0); }
    else if (cmd == "touchdown") { int x, y; is >> x >> y; eng.touch(x, y, 0); }
    else if (cmd == "touchup") { int x, y; is >> x >> y; eng.touch(x, y, 2); }
    else if (cmd == "press") { std::string b; int n = 4, after = 12; is >> b >> n >> after;
      eng.setButton(btn.at(b), true); while (n--) frame();
      eng.setButton(btn.at(b), false); while (after--) frame(); }
    else if (cmd == "hold") { std::string b; is >> b; eng.setButton(btn.at(b), true); }
    else if (cmd == "release") { std::string b; is >> b; eng.setButton(btn.at(b), false); }
    else if (cmd == "shot") { std::string n; is >> n; shot(n); }
    else if (cmd == "margins") {   // share of black pixels in the widescreen sides and in the middle
      const uint32_t* p = eng.topPixels(); int W = eng.topW(), H = eng.topH(), ex = (W - 256) / 2;
      long side = 0, sideN = 0, mid = 0, midN = 0;
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        bool blk = (p[y * W + x] & 0xffffff) == 0;
        if (x < ex || x >= ex + 256) { side += blk; sideN++; } else { mid += blk; midN++; }
      }
      printf("margins side %ld%% mid %ld%%\n", sideN ? side * 100 / sideN : 0, midN ? mid * 100 / midN : 0);
    }
    else if (cmd == "bshot") { std::string n; is >> n; writePng(n, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 2); }
    else if (cmd == "wide") { int e; is >> e; eng.setWidescreen(e); }
    else if (cmd == "winm") { Ppu* p = snes->ppu; for (int y = 41; y < 190; y += 12) printf("  y%3d e1 %d..%d\n", y, ppu_windowEdge(p, 0, true, y), ppu_windowEdge(p, 0, false, y));
      printf("  raw"); for (int y = 44; y < 62; y++) printf(" %d", p->winEdges[0][0][y]); printf("\n"); }
    else if (cmd == "win") { Ppu* p = snes->ppu; printf("win clip%d prevent%d", p->clipMode, p->preventMathMode); for (int i = 0; i < 6; i++) printf(" L%d:%d%d%d%d m%d mw%d sw%d", i, p->windowLayer[i].window1enabled, p->windowLayer[i].window1inversed, p->windowLayer[i].window2enabled, p->windowLayer[i].window2inversed, p->windowLayer[i].maskLogic, i < 5 ? p->layer[i].mainScreenWindowed : 0, i < 5 ? p->layer[i].subScreenWindowed : 0); printf("\n"); for (int y = 1; y < 225; y++) printf("  y%3d w1 %3d-%3d%c w2 %3d-%3d%c  e1 %d..%d e2 %d..%d\n", y, p->winEdges[0][0][y], p->winEdges[0][1][y], p->winEdges[0][2][y] ? ' ' : 'x', p->winEdges[1][0][y], p->winEdges[1][1][y], p->winEdges[1][2][y] ? ' ' : 'x', ppu_windowEdge(p, 0, true, y), ppu_windowEdge(p, 0, false, y), ppu_windowEdge(p, 1, true, y), ppu_windowEdge(p, 1, false, y)); }
    else if (cmd == "autoplay") {   // autoplay frames [label]: in battle, Paula picks `label` (Pray) from the bottom screen; the rest mash A
      int n; std::string want = "Pray"; is >> n >> want; int lastScr = -1, held = 0, cool = 0, trace = 0;
      for (int f = 0; f < n; f++) {
        const auto& bv = eng.ui().battleView();
        int sc = (int)eng.ui().screen();
        if (sc != lastScr) { printf("autoplay f%u screen %d blank %d bright %d foes %zu won %d\n", (unsigned)snes->frames, sc, snes->ppu->forcedBlank, snes->ppu->brightness, bv.foes.size(), bv.won); lastScr = sc; }
        if (trace > 0 && trace-- % 3 == 0) { printf("  trace f%u menu %d active %d cur %d", (unsigned)snes->frames, bv.menu, bv.active, bv.cmd.cur); if (bv.cmd.cur >= 0 && bv.cmd.cur < (int)bv.cmd.items.size()) printf(" %s", bv.cmd.items[bv.cmd.cur].label.c_str()); printf("\n"); }
        if (held > 0) { if (--held == 0) eng.setButton(btn.at("A"), false); }
        else if (cool > 0) cool--;
        else if (bv.menu && bv.active == 2 && sc == (int)ebt::Screen::Battle) {
          for (const auto& it : bv.cmd.items) if (it.label == want) { eng.ui().chooseMenu(it.slot); printf("autoplay f%u chose %s slot %d cur %d items:", (unsigned)snes->frames, want.c_str(), it.slot, bv.cmd.cur); for (const auto& q : bv.cmd.items) printf(" %s(%d@%d,%d)", q.label.c_str(), q.slot, q.x, q.y); printf("\n"); cool = 90; trace = 90; break; }
        }
        else if (f % 10 == 0) {   // A only where it answers something: another member's commands, or a target prompt
          bool target = bv.allyTarget != 0;
          for (const auto& fo : bv.foes) target = target || fo.target;
          bool hasWant = false;
          for (const auto& it : bv.cmd.items) hasWant = hasWant || it.label == want;
          if ((bv.menu && (bv.active != 2 || !hasWant)) || target || sc != (int)ebt::Screen::Battle) { eng.setButton(btn.at("A"), true); held = 3; }
          else if (f % 60 == 0 && !(bv.menu && bv.active == 2)) { eng.setButton(btn.at("A"), true); held = 1; }   // talk waiting for a press
        }
        frame();
      }
      eng.setButton(btn.at("A"), false);
    }
    else if (cmd == "bstate") { const auto& bv = eng.ui().battleView(); printf("bstate f%u screen %d won %d foes %zu\n", (unsigned)snes->frames, (int)eng.ui().screen(), bv.won, bv.foes.size()); }
    else if (cmd == "pcprof") {   // pcprof on | pcprof off file: the set of code addresses run in between
      std::string w, n; is >> w >> n;
      if (w == "on") { pcBits.assign(0x200000, 0); if (snes->cpu->execHook != pcHook) { pcPrev = snes->cpu->execHook; snes->cpu->execHook = pcHook; } }
      else { snes->cpu->execHook = pcPrev; std::ofstream(n, std::ios::binary).write((char*)pcBits.data(), pcBits.size()); }
    }
    else if (cmd == "bcage") { int n; is >> n; std::map<unsigned,int> h; int inB = 0; for (int i = 0; i < n; i++) { frame(); unsigned g = eng.patches().battleCodeAge(); h[g > 9 ? 99 : g]++; inB += eng.ui().screen() == ebt::Screen::Battle; } printf("bcage"); for (auto& e : h) printf(" %u:%d", e.first, e.second); printf(" battleScreen %d\n", inB); }
    else if (cmd == "bcstart") { int n; is >> n; int last = -1; for (int i = 0; i < n; i++) { frame(); const Ppu* p = snes->ppu; bool lay = !p->forcedBlank && !p->bgLayer[0].tilemapWider && ((p->mode == 1 && p->bgLayer[0].tilemapAdr == 0x5800 && p->bgLayer[1].tilemapAdr == 0x5c00) || (p->mode == 0 && p->bgLayer[1].tilemapAdr == 0x5800 && p->bgLayer[2].tilemapAdr == 0x5c00)); unsigned g = eng.patches().battleCodeAge(); int st = lay * 100 + (g > 9 ? 99 : (int)g); if (st != last) printf("bcstart f%d layout %d age %u bright %d\n", i, lay, g, p->brightness); last = st; } }
    else if (cmd == "ppu") { Ppu* p = snes->ppu; printf("mode %d", p->mode); for (int i = 0; i < 4; i++) printf(" | bg%d h%d v%d map%04x %c%c tiles%04x main%d", i + 1, p->bgLayer[i].hScroll, p->bgLayer[i].vScroll, p->bgLayer[i].tilemapAdr, p->bgLayer[i].tilemapWider ? 'W' : '-', p->bgLayer[i].tilemapHigher ? 'H' : '-', p->bgLayer[i].tileAdr, p->layer[i].mainScreenEnabled);
      printf(" | sub %d%d%d%d%d math %d%d%d%d%d%d add%d subtr%d half%d fixed %d,%d,%d | battle %d text %d\n", p->layer[0].subScreenEnabled, p->layer[1].subScreenEnabled, p->layer[2].subScreenEnabled, p->layer[3].subScreenEnabled, p->layer[4].subScreenEnabled,
             p->mathEnabled[0], p->mathEnabled[1], p->mathEnabled[2], p->mathEnabled[3], p->mathEnabled[4], p->mathEnabled[5], p->addSubscreen, p->subtractColor, p->halfColor, p->fixedColorR, p->fixedColorG, p->fixedColorB,
             eng.ui().screen() == ebt::Screen::Battle, p->textLayer); }
    else if (cmd == "sprites") {   // sprites first last name: sheet of overworld sprite groups, facing down
      int a, b; std::string n; is >> a >> b >> n;
      const int cols = 10, cw = 40, chh = 56;
      int rows = (b - a) / cols + 1;
      ebt::Canvas cv(cols * cw, rows * chh);
      cv.clear(0x303040);
      cv.setFont(&eng.game().font());
      for (int gi = a; gi <= b; gi++) {
        int x = ((gi - a) % cols) * cw, y = ((gi - a) / cols) * chh;
        cv.blit(eng.game().sprite(gi, 2, 0), x + 4, y + 2);
        cv.text(x + 2, y + 40, std::to_string(gi), 0xffffff);
      }
      writePng(n, cv.data(), cv.w(), cv.h(), 2);
    }
    else if (cmd == "tab") { int t; is >> t; eng.ui().setTab(t); }
    else if (cmd == "importsave") {   // importsave file: as the app does with a chosen save file
      std::string n; is >> n; std::ifstream f(n, std::ios::binary);
      std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      int code = f ? eng.importSave(d.data(), d.size()) : 3; eng.ui().setImportResult(code);
      printf("importsave %s: %d (import asked %d)\n", n.c_str(), code, (int)eng.ui().takeImportRequest());
    }
    else if (cmd == "setopt") {   // setopt tabsBottom 1 (only the options tests need)
      std::string k; int v; is >> k >> v; auto st = eng.ui().settings();
      if (k == "tabsBottom") st.tabsBottom = v; else if (k == "haptics") st.haptics = v;
      eng.ui().setSettings(st);
    }
    else if (cmd == "tap") { int x, y; is >> x >> y; eng.touch(x, y, 0); eng.touch(x, y, 2); }
    else if (cmd == "ui") { int a; is >> a; eng.uiAction((ebt::UiAction)a); }
    else if (cmd == "poke") { unsigned a, v; is >> std::hex >> a >> v; snes->ram[a & 0x1ffff] = v; }
    else if (cmd == "peek") { unsigned a, n; is >> std::hex >> a >> n; printf("peek %05x:", a); for (unsigned i = 0; i < n; i++) printf(" %02x", snes->ram[(a + i) & 0x1ffff]); printf("\n"); }   // peek addr count (hex)
    else if (cmd == "ramdump") { std::string n; is >> n; FILE* f = fopen(n.c_str(), "wb"); if (f) { fwrite(snes->ram, 1, 0x20000, f); fclose(f); } }   // ramdump path: all 128 KB of work RAM
    else if (cmd == "save") { std::string n; is >> n; std::vector<uint8_t> st(4 << 20); int sz = snes_saveState(snes, st.data());
      std::ofstream(n, std::ios::binary).write((char*)st.data(), sz); }
    else if (cmd == "load") { std::string n; is >> n; if (!eng.loadState(n)) fprintf(stderr, "load failed\n"); }
    else if (cmd == "iteminfo") {   // iteminfo first last: dump decoded item rows
      int a, b; is >> a >> b;
      for (int i = a; i <= b; i++) { ebt::ItemInfo it = eng.game().itemInfo(i);
        printf("%3d %-24s t=%02x $%d who=%x str=%d | %s\n", i, eng.game().itemName(i).c_str(), it.type, it.cost, it.who, it.strength, eng.game().itemHelp(i).c_str()); }
    }
    else if (cmd == "iconsheet") {   // every item's icon, 16 per row
      std::string n; is >> n;
      ebt::Canvas cv(16 * 20, 16 * 20); cv.clear(0x261f44);
      for (int i = 1; i < ebt::kNumItems; i++) if (eng.game().itemIsReal(i)) cv.blit(ebt::itemIcon(eng.game(), i), (i % 16) * 20 + 2, (i / 16) * 20 + 2);
      writePng(n, cv.data(), cv.w(), cv.h(), 3);
    }
    else if (cmd == "times") { double e, cp, u; eng.takeTimes(e, cp, u); printf("worst: emu %.2f capture %.2f ui %.2f ms\n", e, cp, u); }
    else if (cmd == "smooth") { const Ppu* p = snes->ppu; int fixedN = 0; for (int i = 0; i < eng.topW() * 224; i++) fixedN += eng.topFixed()[i]; printf("smooth h%d v%d sx%d sy%d fixed%d\n", p->snapH, p->snapV, eng.topShiftX4(), eng.topShiftY4(), fixedN); }
    else if (cmd == "romw") {   // romw fileoffset b0 b1 ...: patch the ROM copy (tests only)
      unsigned a, v; is >> std::hex >> a; while (is >> v) snes->cart->rom[(a++) % snes->cart->romSize] = (uint8_t)v; }
    else if (cmd == "npcs") {   // NPCs placed in the 3x3 areas around the player, with text pointers
      const uint8_t* rom = snes->cart->rom; const uint8_t* ram = snes->ram;
      int px = ram[0x9877] | ram[0x9878] << 8, py = ram[0x987B] | ram[0x987C] << 8;
      for (int ay = py / 256 - 1; ay <= py / 256 + 1; ay++) for (int ax = px / 256 - 1; ax <= px / 256 + 1; ax++) {
        if (ax < 0 || ay < 0 || ax >= 32 || ay >= 40) continue;
        int p = 0x0F61E7 + 2 * (ay * 32 + ax); int lst = 0x0F0000 | rom[p] | rom[p + 1] << 8;
        int n = rom[lst] | rom[lst + 1] << 8;
        for (int i = 0; i < n && i < 64; i++) {
          const uint8_t* e = rom + lst + 2 + i * 4; int id = e[0] | e[1] << 8;
          int cfg = 0x0F8985 + id * 17; uint32_t tp = rom[cfg + 9] | rom[cfg + 10] << 8 | rom[cfg + 11] << 16;
          printf("npc %4d at %5d,%5d (dist %d,%d) cfg %06x text %06x\n", id, ax * 256 + e[3], ay * 256 + e[2], ax * 256 + e[3] - px, ay * 256 + e[2] - py, cfg, tp);
        }
      }
    }
    else if (cmd == "npcfind") {   // npcfind word: placed objects anywhere whose text mentions it
      std::string w; is >> w;
      const uint8_t* rom = snes->cart->rom;
      for (int ay = 0; ay < 40; ay++) for (int ax = 0; ax < 32; ax++) {
        int p = 0x0F61E7 + 2 * (ay * 32 + ax); int lst = 0x0F0000 | rom[p] | rom[p + 1] << 8;
        int n = rom[lst] | rom[lst + 1] << 8;
        for (int i = 0; i < n && i < 64; i++) {
          const uint8_t* e = rom + lst + 2 + i * 4; int id = e[0] | e[1] << 8;
          int cfg = 0x0F8985 + id * 17; uint32_t tp = rom[cfg + 9] | rom[cfg + 10] << 8 | rom[cfg + 11] << 16;
          int spr = rom[cfg + 1] | rom[cfg + 2] << 8;
          std::string t = tp >= 0xC00000 ? eng.game().decodeScriptPublic(tp - 0xC00000) : std::string();
          std::string lt; for (char ch : t) lt += (char)std::tolower((unsigned char)ch);
          if (lt.find(w) != std::string::npos) printf("npc %4d sprite %3d at %5d,%5d: %.70s\n", id, spr, ax * 256 + e[3], ay * 256 + e[2], t.c_str());
        }
      }
    }
    else if (cmd == "npcsprite" || cmd == "bossnpc") {   // npcsprite n / bossnpc Enemy_Name: placements using that sprite
      int want = -1; std::string nm;
      if (cmd == "npcsprite") is >> want;
      else {
        std::getline(is, nm); while (!nm.empty() && nm[0] == ' ') nm.erase(0, 1);
        for (int i = 1; i < ebt::kNumEnemies; i++) if (eng.game().enemyName(i) == nm) { want = eng.game().enemyInfo(i).sprite; break; }
      }
      printf("== %s sprite %d\n", nm.c_str(), want);
      const uint8_t* rom = snes->cart->rom;
      for (int ay = 0; ay < 40 && want > 0; ay++) for (int ax = 0; ax < 32; ax++) {
        int p = 0x0F61E7 + 2 * (ay * 32 + ax); int lst = 0x0F0000 | rom[p] | rom[p + 1] << 8;
        int n = rom[lst] | rom[lst + 1] << 8;
        for (int i = 0; i < n && i < 64; i++) {
          const uint8_t* e = rom + lst + 2 + i * 4; int id = e[0] | e[1] << 8;
          int cfg = 0x0F8985 + id * 17;
          int spr = rom[cfg + 1] | rom[cfg + 2] << 8;
          if (spr == want) printf("npc %4d sprite %3d at %5d,%5d\n", id, spr, ax * 256 + e[3], ay * 256 + e[2]);
        }
      }
    }
    else if (cmd == "chain") {   // chain x y: the doors that lead to a point, ending outdoors
      int qx, qy; is >> qx >> qy;
      printf("chain %d,%d:", qx, qy);
      for (auto& p : eng.game().entranceChain(qx, qy)) printf(" -> %d,%d", p.first, p.second);
      printf("\n");
    }
    else if (cmd == "npcnear") {   // npcnear x y r: placed objects within r pixels of a point
      int qx, qy, qr; is >> qx >> qy >> qr;
      const uint8_t* rom = snes->cart->rom;
      for (int ay = 0; ay < 40; ay++) for (int ax = 0; ax < 32; ax++) {
        int p = 0x0F61E7 + 2 * (ay * 32 + ax); int lst = 0x0F0000 | rom[p] | rom[p + 1] << 8;
        int n = rom[lst] | rom[lst + 1] << 8;
        for (int i = 0; i < n && i < 64; i++) {
          const uint8_t* e = rom + lst + 2 + i * 4; int id = e[0] | e[1] << 8;
          int x = ax * 256 + e[3], y = ay * 256 + e[2];
          if (std::abs(x - qx) > qr || std::abs(y - qy) > qr) continue;
          int cfg = 0x0F8985 + id * 17; uint32_t tp = rom[cfg + 9] | rom[cfg + 10] << 8 | rom[cfg + 11] << 16;
          int spr = rom[cfg + 1] | rom[cfg + 2] << 8;
          std::string t = tp >= 0xC00000 ? eng.game().decodeScriptPublic(tp - 0xC00000) : std::string();
          printf("npc %4d type %d sprite %3d at %5d,%5d: %.70s\n", id, rom[cfg], spr, x, y, t.c_str());
        }
      }
    }
    else if (cmd == "foenames") {   // foenames [shotdir]: from a battle, each real enemy alone in the enemy box, known and not; how its name fits
      std::string dir; is >> dir;
      ebt::Canvas cv(eng.bottomW(), eng.bottomH());
      ebt::BattleView base = eng.ui().battleView();
      int cuts0 = eng.ui().nameCuts();
      for (int i = 0; i < ebt::kNumEnemies; i++) {
        if (!eng.game().enemyIsReal(i)) continue;
        for (int known = 0; known < 2; known++) {
          ebt::BattleView v = base;
          v.foes.clear();
          ebt::BattleView::Foe f;
          f.name = eng.game().enemyName(i); f.id = i; f.maxHp = f.hp = eng.game().enemyInfo(i).hp; f.known = known; f.slot = 1;
          v.foes.push_back(f);
          v.won = false;
          eng.ui().setBattle(v);
          eng.ui().draw(cv, snes->frames);
          printf("foename %d known%d %s | %s\n", i, known, eng.ui().lastNameFit.c_str(), f.name.c_str());
          if (!dir.empty() && known) writePng(dir + "/foe" + std::to_string(i), cv.data(), cv.w(), cv.h(), 2);
        }
      }
      printf("foenames cut short: %d\n", eng.ui().nameCuts() - cuts0);
    }
    else if (cmd == "enemies") { for (int i = 0; i < ebt::kNumEnemies; i++) if (eng.game().enemyIsReal(i)) printf("enemy %d %s\n", i, eng.game().enemyName(i).c_str()); }
    else if (cmd == "menu") { auto m = eng.menuDebug(); printf("menu active=%d hook=%d dp=%04x cur=%d n=%zu:", m.active, eng.menuDebugActive(), eng.menuDebugDp(), m.cur, m.items.size()); for (auto& it : m.items) printf(" [%d %s @%d,%d id%d]", it.slot, it.label.c_str(), it.x, it.y, it.itemId); printf("\n"); }
    else if (cmd == "sprites1") { const Ppu* p = snes->ppu; printf("spr h%d v%d sx%d sy%d:", p->snapH, p->snapV, eng.topShiftX4(), eng.topShiftY4()); for (int i = 0; i < 128; i++) if (p->sprCx[i] != -1000) printf(" %d:%d,%d", i, p->sprCx[i], p->sprCy[i]); printf("\n"); }
    else if (cmd == "fixedspr") { const Ppu* p = snes->ppu; int off = PPU_WIDE_MAX - eng.widescreen(); printf("fixed:"); for (int i = 0; i < 128; i++) { if (p->sprCx[i] == -1000) continue; int x = p->sprCx[i] + eng.widescreen(), y = p->sprCy[i]; if (x < 0 || x >= eng.topW() || y < 0 || y >= 224) continue; bool fx = false; for (int dy = -2; dy <= 2 && !fx; dy++) for (int dx = -2; dx <= 2 && !fx; dx++) { int yy = y + dy, xx = x + dx; if (yy >= 0 && yy < 224 && xx >= 0 && xx < eng.topW() && (p->wideSource[yy * PPU_WIDE_W + off + xx] == (0x80 | i)) && eng.topFixed()[yy * eng.topW() + xx]) fx = true; } printf(" %d:%d,%d%s", i, p->sprCx[i], p->sprCy[i], fx ? "F" : ""); } printf("\n"); }
    else if (cmd == "maxparty") {   // worst case for layouts: four members, max numbers, longest item names
      uint8_t* r = snes->ram;
      static const char* names[4] = {"Nessy", "Paula", "Jeffy", "Poooo"};
      std::vector<int> ids;
      for (int i = 1; i < ebt::kNumItems; i++) if (eng.game().itemIsReal(i)) ids.push_back(i);
      std::sort(ids.begin(), ids.end(), [&](int a, int b) { return eng.game().itemName(a).size() > eng.game().itemName(b).size(); });
      for (int m = 0; m < 4; m++) {
        r[0x986F + m] = m + 1;
        uint8_t* p = r + 0x99CE + 95 * m;
        for (int k = 0; k < 5; k++) p[k] = names[m][k] + 0x30;
        p[5] = 99;
        uint32_t exp = 9999999; p[6] = exp & 0xff; p[7] = (exp >> 8) & 0xff; p[8] = exp >> 16;
        p[10] = 999 & 0xff; p[11] = 999 >> 8; p[12] = 999 & 0xff; p[13] = 999 >> 8;
        for (int k = 21; k <= 27; k++) p[k] = 255;
        for (int k = 0; k < 14; k++) p[35 + k] = (uint8_t)ids[(m * 3 + k) % ids.size()];
        p[69] = 999 & 0xff; p[70] = 999 >> 8; p[71] = 999 & 0xff; p[72] = 999 >> 8;
        p[75] = 999 & 0xff; p[76] = 999 >> 8; p[77] = 999 & 0xff; p[78] = 999 >> 8;
      }
      uint32_t money = 9999999;
      for (int k = 0; k < 4; k++) { r[0x9831 + k] = (money >> (8 * k)) & 0xff; r[0x9835 + k] = (money >> (8 * k)) & 0xff; }
    }    else if (cmd == "bsprites") {   // bsprites first last name: battle sprites, untrimmed size order
      int a, b; std::string n; is >> a >> b >> n;
      const int cols = 8, cw = 136, chh = 150;
      int rows = (b - a) / cols + 1;
      ebt::Canvas cv(cols * cw, rows * chh);
      cv.clear(0x505070);
      cv.setFont(&eng.game().font());
      for (int id = a; id <= b; id++) {
        int x = ((id - a) % cols) * cw, y = ((id - a) / cols) * chh;
        const auto& im = eng.game().battleSprite(id);
        cv.blit(im, x + 4, y + 2);
        cv.text(x + 2, y + 134, std::to_string(id) + " " + eng.game().enemyName(id).substr(0, 14), 0xffffff);
      }
      writePng(n, cv.data(), cv.w(), cv.h(), 1);
    }
    else if (cmd == "fought") { int a, b; is >> a >> b; for (int i = a; i <= b; i++) eng.tracker().fought[i] = 1; }   // met, not beaten
    else if (cmd == "toastenemy") { int id; is >> id; eng.tracker().enemiesSeen.set(id); eng.ui().toastCompendium(id, eng.game().enemyName(id)); }
    else if (cmd == "corpus") {   // corpus file: ROM text, plus item and enemy name lists
      std::string n; is >> n;
      std::ofstream(n, std::ios::binary) << eng.game().textCorpus();
      std::ofstream il(n + ".items"); for (int i = 1; i < ebt::kNumItems; i++) if (eng.game().itemIsReal(i)) il << i << "|" << eng.game().itemName(i) << "\n";
      std::ofstream el(n + ".enemies"); for (int i = 1; i < ebt::kNumEnemies; i++) if (eng.game().enemyIsReal(i)) el << i << "|" << eng.game().enemyName(i) << "\n";
    }
    else if (cmd == "banner") printf("banner %d\n", eng.bannerSeen() ? 1 : 0);
    else if (cmd == "rawtext") { for (uint8_t ch : eng.rawText_) { if (ch >= 0x50 && ch < 0xB0) putchar(ch - 0x30); else printf("<%02x>", ch); } printf("\n"); eng.rawText_.clear(); }
    else if (cmd == "trk") { for (int i = 1; i < ebt::kNumEnemies; i++) if (eng.tracker().enemiesSeen[i]) printf("beaten %d %s\n", i, eng.game().enemyName(i).c_str()); for (auto& f : eng.tracker().fought) printf("fought %d x%d\n", f.first, f.second); for (auto& d : eng.tracker().done) printf("done %s\n", d.c_str()); printf("kinds beaten %d of %d\n", eng.tracker().enemiesSeenCount(eng.game()), eng.game().realEnemyCount()); }
    else if (cmd == "seen") { int a, b; is >> a >> b; for (int i = a; i <= b && i < 256; i++) eng.tracker().enemiesSeen.set(i); }   // mark enemies met
    else if (cmd == "doors") { int x0, y0, x1, y1; is >> x0 >> y0 >> x1 >> y1; for (auto& d : eng.game().doorLinks()) if (d.sx >= x0 && d.sx <= x1 && d.sy >= y0 && d.sy <= y1) printf("door %d,%d -> %d,%d\n", d.sx, d.sy, d.dx, d.dy); }
    else if (cmd == "indoor") { const auto& p = eng.ui().indoorPlan(); printf("indoor %d rooms %d unknown %zu key %d,%d pos %d,%d\n", p.indoor(), p.rooms(), p.unknown().size(), p.keyX(), p.keyY(), eng.game().posX(), eng.game().posY()); printf("  %s\n", p.describe().c_str()); }
    else if (cmd == "doorsweep") {   // doorsweep radius frames: walk into every door near the player; report bottom-screen battle/swirl with no battle
      int r = 600, nf = 180; is >> r >> nf;
      eng.saveState("sweep_base.st");
      int px = eng.game().posX(), py = eng.game().posY();
      auto doors = eng.game().doorLinks();
      int n = 0;
      for (auto& d : doors) {
        if (std::abs(d.sx - px) > r || std::abs(d.sy - py) > r) continue;
        eng.loadState("sweep_base.st"); frame();
        const char* dirs[4] = {"UP", "DOWN", "LEFT", "RIGHT"};
        const int ox[4] = {0, 0, 12, -12}, oy[4] = {12, -12, 0, 0};
        int took = -1, battleFr = 0, swirlFr = 0, firstB = -1;
        for (int k = 0; k < 4 && took < 0; k++) {
          eng.loadState("sweep_base.st"); frame();
          auto setPos = [&](int x, int y) { snes->ram[0x9877] = x; snes->ram[0x9878] = x >> 8; snes->ram[0x987B] = y; snes->ram[0x987C] = y >> 8; };
          setPos(d.sx + ox[k], d.sy + oy[k]);
          eng.setButton(btn.at(dirs[k]), true);
          battleFr = swirlFr = 0; firstB = -1;
          for (int f = 0; f < nf; f++) {
            if (f == 30) eng.setButton(btn.at(dirs[k]), false);
            frame();
            bool b = eng.ui().screen() == ebt::Screen::Battle;
            if (b) { battleFr++; if (firstB < 0) firstB = f; }
            if (eng.patches().swirling()) swirlFr++;
            int x = eng.game().posX(), y = eng.game().posY();
            if (took < 0 && (std::abs(x - d.dx) < 40 && std::abs(y - d.dy) < 40)) took = k;
          }
          eng.setButton(btn.at(dirs[k]), false);
          if (took >= 0 || battleFr) break;
        }
        printf("door %d,%d -> %d,%d took %s battleFrames %d (first %d) swirl %d\n", d.sx, d.sy, d.dx, d.dy, took >= 0 ? dirs[took] : "no", battleFr, firstB, swirlFr);
        if (battleFr) { char nm[64]; snprintf(nm, sizeof nm, "phantom_%d_%d", d.sx, d.sy); writePng(nm, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 1); }
        n++; fflush(stdout);
      }
      eng.loadState("sweep_base.st");
      printf("doorsweep done %d doors\n", n);
    }
    else if (cmd == "doorall") {   // doorall srcx srcy DIR frames [from to]: send one reachable door to every door destination in turn
      int sx, sy, nf = 200, from = 0, to = 1 << 30; std::string dir; is >> sx >> sy >> dir >> nf >> from >> to;
      uint8_t* rom = snes->cart->rom; int romSize = snes->cart->romSize;
      size_t entry = 0; std::vector<int> dests;
      for (int k = 0; k < 1280; k++) {
        const uint8_t* a = rom + 0x100000 + 4 * k;
        uint32_t p = a[0] | a[1] << 8 | a[2] << 16;
        if (p < 0xC00000 || (int)(p - 0xC00000) + 2 >= romSize) continue;
        size_t o = p - 0xC00000; int n = rom[o] | rom[o + 1] << 8; o += 2;
        for (int i = 0; i < n && i < 64; i++, o += 5) {
          if (rom[o + 2] != 2) continue;
          int x = (k % 32) * 256 + rom[o + 1] * 8, y = (k / 32) * 256 + rom[o] * 8, ptr = rom[o + 3] | rom[o + 4] << 8;
          if (x == sx && y == sy) entry = o;
          if (std::find(dests.begin(), dests.end(), ptr) == dests.end()) dests.push_back(ptr);
        }
      }
      if (!entry) { printf("doorall: no door at %d,%d\n", sx, sy); continue; }
      uint8_t keep0 = rom[entry + 3], keep1 = rom[entry + 4];
      eng.saveState("sweep_base.st");
      int bad = 0, i = 0;
      for (int ptr : dests) {
        if (i < from || i > to) { i++; continue; }
        rom[entry + 3] = ptr & 0xff; rom[entry + 4] = ptr >> 8;
        eng.loadState("sweep_base.st");
        size_t d = 0x0F0000 + ptr;
        int dy = ((rom[d + 6] | rom[d + 7] << 8) & 0x3fff) * 8, dx = ((rom[d + 8] | rom[d + 9] << 8) & 0x3fff) * 8;
        { int x = sx + (dir == "LEFT" ? 12 : dir == "RIGHT" ? -12 : 0), y = sy + (dir == "UP" ? 12 : dir == "DOWN" ? -12 : 0); snes->ram[0x9877] = x; snes->ram[0x9878] = x >> 8; snes->ram[0x987B] = y; snes->ram[0x987C] = y >> 8; }
        eng.setButton(btn.at(dir), true);
        int battleFr = 0, firstB = -1, swirlFr = 0, arrived = -1, lastScr = (int)eng.ui().screen(), flips = 0, foes = 0;
        for (int f = 0; f < nf; f++) {
          if (f == 24) eng.setButton(btn.at(dir), false);
          frame();
          int scr = (int)eng.ui().screen();
          if (scr != lastScr) { flips++; lastScr = scr; }
          if (eng.ui().screen() == ebt::Screen::Battle) { battleFr++; if (firstB < 0) firstB = f; }
          if (eng.patches().swirling()) swirlFr++;
          foes = std::max(foes, (int)eng.ui().battleView().foes.size());
          if (getenv("DOORLOG") && (eng.patches().swirling() || scr != 0)) printf("  f%d swirl %d screen %d foes %zu\n", f, eng.patches().swirling(), scr, eng.ui().battleView().foes.size());
          if (getenv("DOORSHOT") && f >= atoi(getenv("DOORSHOT")) && f % 6 == 0 && f < atoi(getenv("DOORSHOT")) + 240) { char nm[48]; snprintf(nm, sizeof nm, "ds%04d", f); shot(nm); snprintf(nm, sizeof nm, "db%04d", f); writePng(nm, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 1); }
          if (getenv("DOORRAM") && f % 10 == 0) { char nm[48]; snprintf(nm, sizeof nm, "r%d_%04d.bin", i, f); std::ofstream(nm, std::ios::binary).write((char*)snes->ram, 0x20000); }
          if (arrived < 0 && std::abs(eng.game().posX() - dx) < 48 && std::abs(eng.game().posY() - dy) < 48) arrived = f;
        }
        eng.setButton(btn.at(dir), false);
        bool odd = (battleFr || swirlFr) && !foes;   // a swirl or battle screen with no battle after it
        if (odd) bad++;
        printf("dest %d ptr %04x -> %d,%d style %02x arrived %d screenFlips %d battleFrames %d (first %d) swirl %d foes %d%s\n", i, ptr, dx, dy, rom[d + 10], arrived, flips, battleFr, firstB, swirlFr, foes, odd ? "  <<<" : "");
        if (odd) { char nm[64]; snprintf(nm, sizeof nm, "phantom_%d", i); writePng(nm, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 1); shot(std::string(nm) + "_top"); }
        fflush(stdout); i++;
      }
      rom[entry + 3] = keep0; rom[entry + 4] = keep1;
      eng.loadState("sweep_base.st");
      printf("doorall done %zu destinations, %d odd\n", dests.size(), bad);
    }
    else if (cmd == "warpsweep") {   // warpsweep state from to frames: teleport to each destination, wander; flag spirals with no battle, dark screens
      std::string base; int from, to, nf = 600; is >> base >> from >> to >> nf;
      uint8_t* rom = snes->cart->rom;
      const char* dirs[] = {"UP", "RIGHT", "DOWN", "LEFT"};
      unsigned rng = 777;
      for (int n = from; n <= to; n++) {
        eng.loadState(base);
        const uint8_t code[4] = {0x1f, 0x21, (uint8_t)n, 0x02};
        for (int i = 0; i < 4; i++) rom[0x07c58f + i] = code[i];
        for (int i = 0; i < 5; i++) frame();
        int x0 = eng.game().posX(), y0 = eng.game().posY();
        eng.setButton(btn.at("START"), true); for (int i = 0; i < 4; i++) frame(); eng.setButton(btn.at("START"), false); for (int i = 0; i < 30; i++) frame();
        eng.setButton(btn.at("A"), true); for (int i = 0; i < 4; i++) frame(); eng.setButton(btn.at("A"), false);
        int swirlF = 0, battleF = 0, foes = 0, dark = 0, held = -1, noFoeSwirl = 0, swirlRun = 0;
        std::string why;
        for (int f = 0; f < nf; f++) {
          if (f >= 90 && f % 20 == 0) { if (held >= 0) eng.setButton(held, false); rng = rng * 1103515245 + 12345; held = btn.at(dirs[(rng >> 16) % 4]); eng.setButton(held, true); }
          if (f % 9 == 4) eng.setButton(btn.at("B"), true); if (f % 9 == 6) eng.setButton(btn.at("B"), false);
          frame();
          bool sw = eng.patches().swirling(), inB = eng.ui().screen() == ebt::Screen::Battle;
          int fo = (int)eng.ui().battleView().foes.size();
          if (sw) { swirlF++; swirlRun = 300; }
          if (fo) { foes = std::max(foes, fo); swirlRun = 0; }
          if (swirlRun > 0 && --swirlRun == 0) { noFoeSwirl++; why += " swirlnobattle@" + std::to_string(f); }
          if (inB) battleF++;
          if (getenv("WARPLOG") && (sw || inB || eng.patches().battleCodeAge() == 0)) { const Ppu* pp = snes->ppu; printf("  f%d swirl %d battle %d foes %d age %u bright %d fb %d pos %d,%d win5 %d%d\n", f, sw, inB, fo, eng.patches().battleCodeAge(), pp->brightness, pp->forcedBlank, eng.game().posX(), eng.game().posY(), pp->windowLayer[5].window1enabled, pp->windowLayer[5].window2enabled); }
          if (getenv("WARPSHOT") && f >= atoi(getenv("WARPSHOT")) && f < atoi(getenv("WARPSHOT")) + 40 && f % 2 == 0) { char nm[48]; snprintf(nm, sizeof nm, "ws%d_%03d", n, f); shot(nm); snprintf(nm, sizeof nm, "wsb%d_%03d", n, f); writePng(nm, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 1); }
          Ppu* p = snes->ppu;
          if (f > 120 && !inB && (p->forcedBlank || p->brightness == 0)) dark++;
          if (f == 100 || f == nf - 1) { char nm[48]; snprintf(nm, sizeof nm, "w%03d_%s", n, f == 100 ? "a" : "z"); shot(nm); snprintf(nm, sizeof nm, "wb%03d_%s", n, f == 100 ? "a" : "z"); writePng(nm, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 1); }
          if (inB && fo && battleF > 400) break;   // a real battle: enough
        }
        if (held >= 0) eng.setButton(held, false);
        if (dark > 200) why += " dark" + std::to_string(dark);
        printf("warp %d from %d,%d to %d,%d swirl %d battle %d foes %d%s\n", n, x0, y0, eng.game().posX(), eng.game().posY(), swirlF, battleF, foes, why.c_str());
        fflush(stdout);
      }
    }
    else if (cmd == "battlesweep") {   // battlesweep state from to frames: every enemy group, random play; flags top windows shown briefly
      std::string base; int from, to, nf = 2400, full = 0, seed = 12345; is >> base >> from >> to >> nf >> full >> seed;
      uint8_t* rom = snes->cart->rom;
      const char* keys[] = {"A", "A", "A", "B", "UP", "DOWN", "LEFT", "RIGHT", "A", "B"};
      unsigned rng = (unsigned)seed;
      std::vector<uint32_t> snap;
      for (int g = from; g <= to; g++) {
        eng.loadState(base);
        std::vector<uint8_t> code = {0x18, 0x04};
        if (full) {   // the whole party, strong, with their PSI (learned by level)
          for (int id = 2; id <= 4; id++) { code.push_back(0x1f); code.push_back(0x11); code.push_back((uint8_t)id); }
          for (int id = 1; id <= 4; id++) {
            uint8_t* c = snes->ram + 0x99CE + 95 * (id - 1);
            auto w16 = [&](int o, int v) { c[o] = v; c[o + 1] = v >> 8; };
            c[5] = (uint8_t)full; w16(10, 600); w16(12, 400); w16(69, 600); w16(71, 600); w16(75, 400); w16(77, 400);
            for (int k = 21; k <= 27; k++) c[k] = 90;
          }
        }
        for (uint8_t b : {(uint8_t)0x1f, (uint8_t)0x23, (uint8_t)(g & 0xff), (uint8_t)(g >> 8), (uint8_t)0x02}) code.push_back(b);
        for (size_t i = 0; i < code.size(); i++) rom[0x07c58f + i] = code[i];
        for (int i = 0; i < 5; i++) frame();
        eng.setButton(btn.at("START"), true); for (int i = 0; i < 4; i++) frame(); eng.setButton(btn.at("START"), false); for (int i = 0; i < 30; i++) frame();
        eng.setButton(btn.at("A"), true); for (int i = 0; i < 4; i++) frame(); eng.setButton(btn.at("A"), false); for (int i = 0; i < 2; i++) frame();
        std::map<int, int> run, total, flashes; std::map<int, std::vector<uint32_t>> first;
        int battleF = 0, dropRun = 0, drops = 0, held = -1, holdLeft = 0, endF = -1, ws = 0;
        bool seenBattle = false;
        for (int f = 0; f < nf; f++) {
          if (holdLeft > 0 && --holdLeft == 0) { eng.setButton(held, false); }
          if (holdLeft == 0 && f % 7 == 0) { rng = rng * 1103515245 + 12345; held = btn.at(keys[(rng >> 16) % 10]); eng.setButton(held, true); holdLeft = 3; }
          frame();
          bool inB = eng.ui().screen() == ebt::Screen::Battle;
          if (getenv("SCRLOG")) {   // each change of the bottom screen, with the game's picture state
            static int last = -1; int sc = (int)eng.ui().screen();
            if (sc != last) printf("g%d f%d screen %d blank %d bright %d mode %d bcage %u\n", g, f, sc, snes->ppu->forcedBlank, snes->ppu->brightness, snes->ppu->mode, eng.patches().battleCodeAge());
            last = sc;
          }
          {   // the battle message box: no jumps or blinks while it shows one page
            static ebt::WideBox::Geom pg; static bool pa = false; static int gap = 0, lastG = -1;
            if (lastG != g || f == 0) { pa = false; gap = 0; lastG = g; }
            const auto& wb = eng.wideBox(); auto gg = wb.geom(); bool a = wb.active() && inB;
            { int vs = snes->ppu->bgLayer[snes->ppu->textLayer].vScroll & 0x3ff, hs = snes->ppu->bgLayer[snes->ppu->textLayer].hScroll & 0x3ff;   // the game's own shake moves it too
              gg.top += vs >= 512 ? vs - 1024 : vs; gg.left += hs >= 512 ? hs - 1024 : hs; }
            if (a && pa && gg.pages == pg.pages && (gg.left != pg.left || gg.top != pg.top)) { printf("g%d f%d box moved %d,%d -> %d,%d\n", g, f, pg.left, pg.top, gg.left, gg.top); drops++; }
            if (a && !pa && gap > 0 && gap <= 3 && gg.pages == pg.pages) { printf("g%d f%d box blinked %d frames\n", g, f, gap); drops++; }
            if (a) { gap = 0; pg = gg; } else if (pa || gap) gap++;
            pa = a;
          }
          if (getenv("BDBG") && f >= atoi(getenv("BDBG")) && f < atoi(getenv("BDBG")) + 80) { const Ppu* p = snes->ppu; int mk = 0; for (int i = 0; i < 9 * 32; i++) mk += p->bg3CellMask[i]; const auto gg = eng.wideBox().geom(); uint16_t m3 = p->bgLayer[2].tilemapAdr; printf("  f%d main3 %d maskOn %d mask0-8 %d wide %d L%d C%d R%d vs %d hs %d bright %d t(4,1) %04x t(15,1) %04x\n", f, p->layer[2].mainScreenEnabled, p->bg3CellMaskOn, mk, eng.wideBox().active(), gg.left, gg.cols, gg.rows, p->bgLayer[2].vScroll, p->bgLayer[2].hScroll, p->brightness, p->vram[(m3 + 32 + 4) & 0x7fff], p->vram[(m3 + 32 + 15) & 0x7fff]); }
          if (getenv("WINSHOT")) {   // the frames around our victory screen appearing: top and bottom
            static std::vector<std::vector<uint32_t>> ring; static bool wasWon = false; static int after = -1;
            ring.push_back(std::vector<uint32_t>((const uint32_t*)eng.topPixels(), (const uint32_t*)eng.topPixels() + eng.topW() * eng.topH()));
            if (ring.size() > 40) ring.erase(ring.begin());
            bool won = eng.ui().battleView().won || eng.ui().screen() == ebt::Screen::Defeated;
            if (won && !wasWon) { for (size_t k = 0; k < ring.size(); k += (getenv("WINEVERY") ? 1 : 4)) { char nm[48]; snprintf(nm, sizeof nm, "win_g%d_m%02d", g, (int)(ring.size() - 1 - k)); writePng(nm, ring[k].data(), eng.topW(), eng.topH(), 1); } after = 0; printf("g%d won at f%d\n", g, f); }
            if (after >= 0 && after % (getenv("WINEVERY") ? 2 : 4) == 0 && after <= 24) { char nm[48]; snprintf(nm, sizeof nm, "win_g%d_p%02d", g, after); shot(nm); snprintf(nm, sizeof nm, "winb_g%d_p%02d", g, after); writePng(nm, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 1); }
            if (after >= 0) after++;
            wasWon = won; if (f == 0) { ring.clear(); wasWon = false; after = -1; }
          }
          if (inB) { if (dropRun > 0 && dropRun < 10 && seenBattle) { drops++; printf("g%d f%d bottom left battle for %d frames\n", g, f, dropRun); } dropRun = 0; seenBattle = true; battleF++; }
          else if (seenBattle) { if (++dropRun > 200 && endF < 0) endF = f; }
          if (endF >= 0) break;
          Ppu* p = snes->ppu;
          if (!inB || p->forcedBlank || p->brightness == 0) { for (auto& r : run) r.second = 0; continue; }
          uint16_t map = p->bgLayer[p->textLayer].tilemapAdr;
          auto T = [&](int x, int y) { return (uint16_t)p->vram[(map + (y & 31) * 32 + (x & 31)) & 0x7fff]; };
          std::map<int, bool> vis;
          for (int y = 0; y < 28; y++) for (int x = 0; x < 32; x++) {
            uint16_t t = T(x, y); int c = t & 0x3ff;
            if ((c != 0x10 && c != 0x13) || (t & 0xc000)) continue;
            if (p->bg3CellMaskOn && p->bg3CellMask[(y & 31) * 32 + x]) continue;
            int w = 0; for (int xx = x + 1; xx < 32; xx++) { uint16_t u = T(xx, y); if (((u & 0x3ff) == 0x10 || (u & 0x3ff) == 0x13) && (u & 0x4000)) { w = xx - x + 1; break; } }
            if (w < 3) continue;
            vis[y * 100 + x + w * 10000] = true;
          }
          for (auto& r : run) if (!vis.count(r.first) && r.second > 0) {
            if (r.second <= 4) { flashes[r.first]++; if (flashes[r.first] <= 2) { char nm[64]; snprintf(nm, sizeof nm, "flash_g%d_%d_%d", g, r.first, flashes[r.first]); writePng(nm, first[r.first].data(), eng.topW(), eng.topH(), 1); } }
            r.second = 0;
          }
          for (auto& v : vis) { int& r = run[v.first]; if (r == 0) first[v.first].assign((const uint32_t*)eng.topPixels(), (const uint32_t*)eng.topPixels() + eng.topW() * eng.topH()); r++; total[v.first]++; if (r == 8 && total[v.first] == 8) { char nm[64]; snprintf(nm, sizeof nm, "win_g%d_%d", g, v.first); shot(nm); } }
          ws++;
        }
        if (held >= 0) eng.setButton(held, false);
        printf("group %d battleFrames %d drops %d end %d windows:", g, battleF, drops, endF);
        for (auto& t : total) printf(" [%d,%d w%d: %d%s]", t.first % 100, t.first / 100 % 100, t.first / 10000, t.second, flashes[t.first] ? (" FLASH x" + std::to_string(flashes[t.first])).c_str() : "");
        printf("\n"); fflush(stdout);
      }
    }
    else if (cmd == "textsweep") {   // textsweep state from to frames: show each NPC's text (jump from the check text); flag box jumps
      std::string base; int from, to, nf = 900; is >> base >> from >> to >> nf;
      uint8_t* rom = snes->cart->rom;
      std::vector<uint32_t> seen;
      int texts = 0, flagged = 0;
      for (int id = from; id <= to; id++) {
        int cfg = 0x0F8985 + id * 17; uint32_t tp = rom[cfg + 9] | rom[cfg + 10] << 8 | rom[cfg + 11] << 16;
        if (tp < 0xC00000 || std::find(seen.begin(), seen.end(), tp) != seen.end()) continue;
        seen.push_back(tp);
        eng.loadState(base);
        const uint8_t code[6] = {0x0A, (uint8_t)tp, (uint8_t)(tp >> 8), (uint8_t)(tp >> 16), 0x00, 0x02};
        for (int i = 0; i < 6; i++) rom[0x07c58f + i] = code[i];
        for (int i = 0; i < 5; i++) frame();
        eng.setButton(btn.at("START"), true); for (int i = 0; i < 4; i++) frame(); eng.setButton(btn.at("START"), false); for (int i = 0; i < 30; i++) frame();
        eng.setButton(btn.at("A"), true); for (int i = 0; i < 4; i++) frame(); eng.setButton(btn.at("A"), false);
        ebt::WideBox::Geom pg; bool pa = false, ever = false; int off = 0, gapRun = 0, shots = 0, activeF = 0;
        std::string why;
        auto flag = [&](const char* w, int f) { why += std::string(" ") + w + "@" + std::to_string(f); if (shots < 3) { char nm[64]; snprintf(nm, sizeof nm, "t%d_%s_%d", id, w, f); shot(nm); shots++; } };
        for (int f = 0; f < nf; f++) {
          if (f % 12 == 8) eng.setButton(btn.at("A"), true); if (f % 12 == 11) eng.setButton(btn.at("A"), false);
          frame();
          if (getenv("TXSHOT")) { int a0 = atoi(getenv("TXSHOT")); if (f >= a0 - 12 && f <= a0 + 12) { char nm[64]; snprintf(nm, sizeof nm, "tx%d_%03d", id, f); shot(nm); snprintf(nm, sizeof nm, "txb%d_%03d", id, f); writePng(nm, eng.bottomPixels(), eng.bottomW(), eng.bottomH(), 1); const auto g = eng.wideBox().geom(); printf("  f%d wide %d L%d T%d C%d R%d used %d pages %d\n", f, eng.wideBox().active(), g.left, g.top, g.cols, g.rows, g.used, g.pages); } }
          if (eng.ui().screen() == ebt::Screen::Battle || eng.patches().swirling()) {   // a battle (or a spiral): wait for foes; a spiral with none is a bug
            int k = 0; bool foes = false;
            for (; k < 300 && !foes; k++) { frame(); foes = !eng.ui().battleView().foes.empty(); }
            if (!foes) flag("swirlnobattle", f);
            break;
          }
          const auto& wb = eng.wideBox(); const auto g = wb.geom(); bool a = wb.active();
          if (a) {
            activeF++;
            if (pa && g.pages == pg.pages) {
              if (g.left != pg.left) flag("moved", f);
              if (g.rows < pg.rows) flag("shrank", f);
              if (g.top != pg.top) flag("vmove", f);
            }
            if (g.rows > 2 + 2 * std::max(1, g.used)) flag("emptyrows", f);
            if (!pa && ever && gapRun > 0 && gapRun <= 3) flag("blink", f);
            ever = true; gapRun = 0; off = 0;
          } else { gapRun++; if ((ever && ++off > 120) || (!ever && f > 240)) break; }
          pa = a; pg = g;
        }
        eng.setButton(btn.at("A"), false);
        texts++;
        if (!why.empty()) { flagged++; printf("npc %d text %06x active %d:%s\n", id, tp, activeF, why.substr(0, 200).c_str()); }
        else if (!activeF) printf("npc %d text %06x never wide\n", id, tp);
        fflush(stdout);
      }
      printf("textsweep done %d texts, %d flagged\n", texts, flagged);
    }
    else if (cmd == "swirl") { const Ppu* p = snes->ppu; printf("swirl %d frame %u win", eng.patches().swirling() ? 1 : 0, (unsigned)snes->frames);
      for (int i = 0; i < 6; i++) printf(" %d%d%d%d", p->windowLayer[i].window1enabled, p->windowLayer[i].window2enabled, p->windowLayer[i].window1inversed, p->windowLayer[i].window2inversed);
      printf(" w1 %d-%d w2 %d-%d main%d%d%d%d bright%d cm%d\n", p->window1left, p->window1right, p->window2left, p->window2right, p->layer[0].mainScreenWindowed, p->layer[1].mainScreenWindowed, p->layer[2].mainScreenWindowed, p->layer[3].mainScreenWindowed, p->brightness, p->clipMode); }
    else if (cmd == "equip") {   // equip member slot item name...: as the Goods tab's Equip view asks
      ebt::EquipRequest r; is >> r.member >> r.slot; std::getline(is, r.item);
      while (!r.item.empty() && r.item[0] == ' ') r.item.erase(0, 1);
      eng.ui().requestEquip(r);
    }
    else if (cmd == "debug") { eng.ui().setDebugTools(true); }
    else if (cmd == "judder") { std::string j = eng.takeJudderNote(); if (!j.empty()) printf("%s\n", j.c_str()); }
    else if (cmd == "lag") { printf("lag %d %d\n", snes->ppu->rawFixX, snes->ppu->rawFixY); }
    else if (cmd == "overclock") { int v; is >> v; snes->overclock = v != 0; }
    else if (cmd == "fxlog") eng.ui().fxLog = true;
    else if (cmd == "tmap") { Ppu* p = snes->ppu; uint16_t m = p->bgLayer[p->textLayer].tilemapAdr; printf("tmap layer%d h%d v%d\n", p->textLayer, p->bgLayer[p->textLayer].hScroll, p->bgLayer[p->textLayer].vScroll); for (int y = 0; y < 16; y++) { for (int x = 0; x < 32; x++) printf(" %04x", p->vram[(m + y * 32 + x) & 0x7fff]); printf("\n"); } }
    else if (cmd == "anybanner") eng.anyBanner = true;
    else if (cmd == "cmdvis") { auto r = eng.cmdLabelsShown(); if (r.first) printf("cmdvis f%u %d/%d\n", (unsigned)snes->frames, r.first, r.second); }
    else if (cmd == "fx") { int k, t, a; is >> k >> t >> a; eng.ui().battleFx((ebt::BottomUI::FxKind)k, t, a); }
    else if (cmd == "smashimg") { std::string n; is >> n; const auto& im = eng.ui().smashImage(); printf("smashimg %dx%d\n", im.w, im.h); if (im.w) { std::vector<uint32_t> p(im.px); for (auto& q : p) q = q ? (q & 0xffffff) : 0x202020; writePng(n, p.data(), im.w, im.h, 4); } }
    else if (cmd == "f") printf("frame %u\n", (unsigned)snes->frames);
    else if (cmd == "heardtext") printf("text: %s\n", eng.guide().recentText().c_str());
    else if (cmd == "say") {   // feed text to the guide as if the game printed it
      std::string rest; std::getline(is, rest);
      for (unsigned char ch : rest) if (ch >= 0x20 && ch < 0x80) eng.guide().onTextChar((uint8_t)(ch + 0x30), eng.tracker());
    }
    else if (cmd == "ram") { unsigned a, n; is >> std::hex >> a >> n; printf("%05x:", a); for (unsigned i = 0; i < n; i++) printf(" %02x", snes->ram[(a + i) & 0x1ffff]); printf("\n"); }
    else if (cmd == "dumpram") { std::string n; is >> n; std::ofstream(n, std::ios::binary).write((char*)snes->ram, 0x20000); }
    else if (cmd == "dumpvram") { std::string n; is >> n; std::ofstream(n, std::ios::binary).write((char*)snes->ppu->vram, 0x10000); }
    else fprintf(stderr, "unknown cmd %s\n", cmd.c_str());
  }
  if (recF) gzclose(recF);
  return 0;
}
