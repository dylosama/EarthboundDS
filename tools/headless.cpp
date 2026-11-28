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
  eng.runFrame();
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
    else if (cmd == "bstate") { const auto& bv = eng.ui().battleView(); printf("bstate f%u screen %d won %d foes %zu\n", (unsigned)snes->frames, (int)eng.ui().screen(), bv.won, bv.foes.size()); }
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
    else if (cmd == "tap") { int x, y; is >> x >> y; eng.touch(x, y, 0); eng.touch(x, y, 2); }
    else if (cmd == "ui") { int a; is >> a; eng.uiAction((ebt::UiAction)a); }
    else if (cmd == "poke") { unsigned a, v; is >> std::hex >> a >> v; snes->ram[a & 0x1ffff] = v; }
    else if (cmd == "peek") { unsigned a, n; is >> std::hex >> a >> n; printf("peek %05x:", a); for (unsigned i = 0; i < n; i++) printf(" %02x", snes->ram[(a + i) & 0x1ffff]); printf("\n"); }   // peek addr count (hex)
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
