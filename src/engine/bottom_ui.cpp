#include "bottom_ui.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace ebt {

namespace col {
const uint32_t bg = 0x15122a, bg2 = 0x1b1734, panel = 0x261f44, panelHi = 0x35295c;
const uint32_t border = 0xe6dfc4, text = 0xf2f0ea, dim = 0x8f88ad, accent = 0xf8cf4a;
const uint32_t mainC = 0xf2785a, sideC = 0x5ac4f2, ok = 0x6fdb73, hp = 0x6fdb73, hpLow = 0xf06262, pp = 0x6aa8f8;
const uint32_t barBg = 0x0d0b1a;
}

static std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
static std::string fmt(const char* f, ...) {
  char buf[160];
  va_list ap; va_start(ap, f); vsnprintf(buf, sizeof buf, f, ap); va_end(ap);
  return buf;
}

static const int kTabH = 24, kContentY = 28;

void BottomUI::draw(Canvas& c, uint64_t frame) {
  hits_.clear();
  c.setFont(&g_.font());
  c.resetClip();
  // checkerboard backdrop
  c.clear(col::bg);
  for (int y = 0; y < c.h(); y += 12)
    for (int x = ((y / 12) & 1) * 12; x < c.w(); x += 24) c.fill(x, y, 12, 12, col::bg2);

  static const char* names[3] = {"Party", "Adventure", "Stats"};
  int tw = c.w() / 3;
  for (int i = 0; i < 3; i++) {
    int x = i * tw + 1, w = tw - 2;
    bool sel = i == tab_;
    c.panel(x, 1, w, kTabH, sel ? col::panelHi : col::panel, sel ? col::accent : col::dim);
    int lw = c.textWidth(names[i]);
    c.text(x + (w - lw) / 2, 5, names[i], sel ? col::accent : col::text);
    hit(x, 0, w, kTabH + 2, HTab, i);
  }
  if (tab_ == 0) drawParty(c, frame);
  else if (tab_ == 1) drawAdventure(c);
  else drawStats(c);
  c.resetClip();
}

void BottomUI::drawParty(Canvas& c, uint64_t frame) {
  int members[4], n = 0;
  for (int s = 0; s < kMaxParty && n < 4; s++) {
    int id = g_.partyMember(s);
    if (id >= 1 && id <= 4) members[n++] = id;
  }
  if (n == 0) {
    c.panel(40, 140, c.w() - 80, 40, col::panel, col::border);
    std::string m = "Start or load a game to see your party.";
    c.text((c.w() - c.textWidth(m)) / 2, 152, m, col::dim);
    return;
  }
  if (selMember_ >= n) selMember_ = 0;
  const int cw = 100, ch = 78, gap = 3;
  for (int i = 0; i < 4; i++) {
    int x = 2 + i * (cw + gap), y = kContentY;
    bool sel = i == selMember_ && i < n;
    c.panel(x, y, cw, ch, sel ? col::panelHi : col::panel, i < n ? (sel ? col::accent : col::border) : col::dim);
    if (i >= n) continue;
    hit(x, y, cw, ch, HMember, i);
    CharInfo ci = g_.character(members[i]);
    bool down = ci.status[0] == 1;  // unconscious
    // walking animation straight from the ROM's overworld sprite frames
    int step = down ? 0 : (int)((frame / 14) & 1);
    static const int turn[8] = {2, 2, 2, 3, 2, 2, 2, 1};
    int dir = sel && !down ? turn[(frame / 90) & 7] : 2;
    const Image& sp = g_.sprite(members[i], dir, step);
    c.blit(sp, x + 5 + (32 - sp.w * 2) / 2, y + 8 + (48 - sp.h * 2), 2, down);
    c.text(x + 40, y + 3, ci.name, col::text);
    c.text(x + 40, y + 16, fmt("Lv %d", ci.level), col::accent);
    bool low = ci.maxHp > 0 && ci.hp * 5 <= ci.maxHp;
    c.text(x + 40, y + 32, fmt("%d", ci.hp), low ? col::hpLow : col::text);
    c.bar(x + 40, y + 46, 54, 3, ci.hp, ci.maxHp, low ? col::hpLow : col::hp, col::barBg);
    c.text(x + 40, y + 50, fmt("%d", ci.pp), col::text);
    c.bar(x + 40, y + 64, 54, 3, ci.pp, ci.maxPp, col::pp, col::barBg);
    c.text(x + 6, y + 60, "HP/PP", col::dim);
  }
  // detail for the selected member
  CharInfo ci = g_.character(members[selMember_]);
  int y0 = kContentY + ch + 4, h = 222;
  c.panel(2, y0, c.w() - 4, h, col::panel, col::border);
  c.text(10, y0 + 4, ci.name, col::accent);
  c.text(10 + c.textWidth(ci.name) + 8, y0 + 4, fmt("Level %d   Exp %u", ci.level, ci.exp), col::text);
  c.text(10, y0 + 18, fmt("HP %d/%d    PP %d/%d", ci.hp, ci.maxHp, ci.pp, ci.maxPp), col::text);
  c.fill(8, y0 + 34, c.w() - 16, 1, col::dim);
  static const char* sn[7] = {"Offense", "Defense", "Speed", "Guts", "Vitality", "IQ", "Luck"};
  int sv[7] = {ci.offense, ci.defense, ci.speed, ci.guts, ci.vitality, ci.iq, ci.luck};
  for (int i = 0; i < 7; i++) {
    c.text(10, y0 + 40 + i * 14, sn[i], col::dim);
    std::string v = fmt("%d", sv[i]);
    c.text(96 - c.textWidth(v), y0 + 40 + i * 14, v, col::text);
  }
  c.fill(106, y0 + 40, 1, 7 * 14, col::dim);
  c.text(114, y0 + 38, "Goods", col::dim);
  int count = 0;
  for (int i = 0; i < kInvSlots; i++) {
    if (!ci.items[i]) continue;
    int cx = 114 + (count / 7) * 146, cy = y0 + 52 + (count % 7) * 14;
    bool eq = false;
    for (uint8_t e : ci.equip) if (e == i + 1) eq = true;
    if (eq) c.text(cx, cy, "E", col::ok);
    c.text(cx + 10, cy, g_.itemName(ci.items[i]), col::text);
    count++;
  }
  if (!count) c.text(124, y0 + 52, "(empty)", col::dim);
  c.fill(8, y0 + 156, c.w() - 16, 1, col::dim);
  c.text(10, y0 + 162, fmt("Wallet  $%u", g_.money()), col::text);
  c.text(150, y0 + 162, fmt("ATM  $%u", g_.bank()), col::text);
  int md, mt, sd, st;
  guide_.counts(t_, md, mt, sd, st);
  const auto& chs = guide_.chapters();
  int cur = guide_.currentChapter(t_);
  c.text(10, y0 + 178, "Now:", col::dim);
  c.text(40, y0 + 178, chs[cur].title, col::accent);
  for (auto& o : chs[cur].objs)
    if (!o.side && !t_.done.count(o.id)) {
      c.setClip(0, 0, c.w() - 8, c.h());
      c.textWrap(10, y0 + 192, c.w() - 24, o.text, col::text);
      c.setClip(0, 0, c.w(), y0 + h - 2);
      break;
    }
  c.resetClip();
}

void BottomUI::drawAdventure(Canvas& c) {
  const auto& chs = guide_.chapters();
  int cur = guide_.currentChapter(t_);
  int ci = advChapter_ < 0 ? cur : std::min(advChapter_, (int)chs.size() - 1);
  const Chapter& ch = chs[ci];
  int y = kContentY;
  c.panel(2, y, c.w() - 4, 58, col::panel, col::border);
  for (int i = 0; i < 9; i++) {  // the ROM font has no angle brackets, so draw the arrows
    c.fill(10 + i, y + 28 - i, 1, 1 + 2 * i, ci > 0 ? col::accent : col::dim);
    c.fill(c.w() - 11 - i, y + 28 - i, 1, 1 + 2 * i, ci + 1 < (int)chs.size() ? col::accent : col::dim);
  }
  hit(0, y, 34, 58, HChapPrev, 0);
  hit(c.w() - 34, y, 34, 58, HChapNext, 0);
  hit(34, y, c.w() - 68, 58, HChapAuto, 0);
  std::string head = fmt("Chapter %d of %d", ci + 1, (int)chs.size());
  if (ci == cur) head += "  (you are here)";
  c.text(34, y + 3, head, ci == cur ? col::ok : col::dim);
  c.text(34, y + 16, ch.title, col::accent);
  int md = 0, mt = 0, sd = 0, st = 0;
  for (auto& o : ch.objs) { bool d = t_.done.count(o.id); if (o.side) { st++; sd += d; } else { mt++; md += d; } }
  std::string pr = fmt("Main %d/%d   Side %d/%d", md, mt, sd, st);
  c.text(c.w() - 36 - c.textWidth(pr), y + 16, pr, col::text);
  c.textWrap(34, y + 30, c.w() - 70, ch.blurb, col::dim, true, 12);

  int top = y + 62, bottom = c.h() - 2;
  c.setClip(0, top, c.w(), bottom);
  int oy = top - advScroll_;
  bool nextShown = false;
  for (size_t i = 0; i < ch.objs.size(); i++) {
    const Objective& o = ch.objs[i];
    bool done = t_.done.count(o.id);
    int tx = 34, tw = c.w() - tx - 10;
    int lines = c.textWrap(tx, 0, tw, o.text, 0, false);
    int h = std::max(30, 18 + lines * 13 + 4);
    bool next = !done && !o.side && !nextShown && ci == cur;
    if (next) nextShown = true;
    if (oy + h > top && oy < bottom) {
      c.panel(2, oy, c.w() - 4, h - 2, next ? col::panelHi : col::panel, next ? col::accent : col::dim);
      c.fill(4, oy + 2, 3, h - 6, o.side ? col::sideC : col::mainC);
      // checkbox
      c.frame(12, oy + 6, 14, 14, done ? col::ok : col::border);
      if (done) { c.fill(15, oy + 9, 8, 8, col::ok); }
      std::string tag = o.side ? "SIDE" : "MAIN";
      int ex = c.text(tx, oy + 2, tag, o.side ? col::sideC : col::mainC);
      if (next) ex = c.text(ex + 8, oy + 2, "NEXT", col::accent);
      if (o.autoTracked()) c.text(ex + 8, oy + 2, "auto", col::dim);
      c.textWrap(tx, oy + 15, tw, o.text, done ? col::dim : col::text);
      hit(2, std::max(oy, top), c.w() - 4, h - 2, HObjective, (int)i);
    }
    oy += h;
  }
  advMax_ = std::max(0, oy + advScroll_ - bottom + 4);
  advScroll_ = std::clamp(advScroll_, 0, advMax_);
  c.resetClip();
}

void BottomUI::drawList(Canvas& c, bool items) {
  int idx = items ? 0 : 1;
  int top = kContentY + 24, bottom = c.h() - 2;
  c.panel(2, top, c.w() - 4, bottom - top, col::panel, col::border);
  c.setClip(4, top + 2, c.w() - 4, bottom - 2);
  int n = 0, total = items ? kNumItems : kNumEnemies;
  int& sc = listScroll_[idx];
  for (int i = 1; i < total; i++) {
    bool real = items ? g_.itemIsReal(i) : g_.enemyIsReal(i);
    if (!real) continue;
    bool have = items ? t_.itemsHeld[i] : t_.enemiesSeen[i];
    int x = 10 + (n & 1) * 200, y = top + 5 + (n >> 1) * 14 - sc;
    if (y > top - 16 && y < bottom) {
      c.text(x, y, fmt("%03d", n + 1), col::dim);
      c.text(x + 26, y, have ? (items ? g_.itemName(i) : g_.enemyName(i)) : std::string("- - - - -"), have ? col::text : 0x5a547a);
    }
    n++;
  }
  listMax_[idx] = std::max(0, ((n + 1) >> 1) * 14 + 10 - (bottom - top));
  sc = std::clamp(sc, 0, listMax_[idx]);
  c.resetClip();
}

void BottomUI::drawStats(Canvas& c) {
  static const char* pages[3] = {"Overview", "Items", "Enemies"};
  for (int i = 0; i < 3; i++) {
    int w = 100, x = 2 + i * (w + 3), y = kContentY;
    bool sel = i == statsPage_;
    c.panel(x, y, w, 20, sel ? col::panelHi : col::panel, sel ? col::accent : col::dim);
    c.text(x + (w - c.textWidth(pages[i])) / 2, y + 2, pages[i], sel ? col::accent : col::text);
    hit(x, y, w, 22, HStatsPage, i);
  }
  if (statsPage_ == 1) { drawList(c, true); return; }
  if (statsPage_ == 2) { drawList(c, false); return; }
  int top = kContentY + 24;
  c.panel(2, top, c.w() - 4, c.h() - top - 2, col::panel, col::border);
  uint64_t secs = t_.playFrames / 60;
  int y = top + 8;
  c.text(12, y, "Play time", col::dim);
  c.text(120, y - 6, fmt("%02d:%02d:%02d", (int)(secs / 3600), (int)(secs / 60 % 60), (int)(secs % 60)), col::accent, 2);
  y += 34;
  int md, mt, sd, st;
  guide_.counts(t_, md, mt, sd, st);
  int sanct = 0;
  for (int i = 1; i <= 8; i++) sanct += t_.done.count("sanct" + std::to_string(i));
  struct Row { const char* label; int v, m; uint32_t colr; } rows[] = {
      {"Story", md, mt, col::mainC},
      {"Side quests", sd, st, col::sideC},
      {"Melodies", sanct, 8, col::accent},
      {"Items found", t_.itemsHeldCount(g_), g_.realItemCount(), col::ok},
      {"Enemies met", t_.enemiesSeenCount(g_), g_.realEnemyCount(), col::hpLow},
  };
  int totV = 0, totM = 0;
  for (auto& r : rows) {
    c.text(12, y, r.label, col::text);
    c.bar(120, y + 4, 180, 8, r.v, r.m, r.colr, col::barBg);
    c.frame(119, y + 3, 182, 10, col::dim);
    std::string s = fmt("%d/%d", r.v, r.m);
    c.text(c.w() - 12 - c.textWidth(s), y, s, col::text);
    totV += r.m ? r.v * 1000 / r.m : 0; totM += 1000;
    y += 22;
  }
  y += 6;
  c.fill(10, y, c.w() - 20, 1, col::dim);
  y += 8;
  c.text(12, y, "Overall completion", col::dim);
  c.text(180, y - 6, fmt("%d%%", totM ? totV * 100 / totM : 0), col::accent, 2);
  y += 34;
  c.text(12, y, fmt("Highest level  %d", t_.maxLevel), col::text);
  c.text(200, y, fmt("Wallet  $%u", g_.money()), col::text);
  y += 16;
  int members = 0;
  for (int i = 1; i <= 4; i++) members += t_.membersJoined[i];
  c.text(12, y, fmt("Party members  %d/4", members), col::text);
  c.text(200, y, fmt("ATM  $%u", g_.bank()), col::text);
}

int* BottomUI::scrollVar() {
  if (tab_ == 1) return &advScroll_;
  if (tab_ == 2 && statsPage_ > 0) return &listScroll_[statsPage_ - 1];
  return nullptr;
}

void BottomUI::tap(int x, int y) {
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    const Hit& h = *it;
    if (x < h.x || y < h.y || x >= h.x + h.w || y >= h.y + h.h) continue;
    int nch = (int)guide_.chapters().size();
    int cur = advChapter_ < 0 ? guide_.currentChapter(t_) : advChapter_;
    switch (h.kind) {
      case HTab: tab_ = h.arg; break;
      case HMember: selMember_ = h.arg; break;
      case HChapPrev: advChapter_ = std::max(0, cur - 1); advScroll_ = 0; break;
      case HChapNext: advChapter_ = std::min(nch - 1, cur + 1); advScroll_ = 0; break;
      case HChapAuto: advChapter_ = -1; advScroll_ = 0; break;
      case HStatsPage: statsPage_ = h.arg; break;
      case HObjective: {
        const Objective& o = guide_.chapters()[cur].objs[h.arg];
        if (t_.done.count(o.id)) t_.done.erase(o.id); else t_.done.insert(o.id);
        t_.dirty = true;
        break;
      }
    }
    return;
  }
}

void BottomUI::touch(int x, int y, int action) {
  if (action == kTouchDown) { down_ = true; dragging_ = false; downX_ = x; downY_ = lastY_ = y; }
  else if (action == kTouchMove && down_) {
    if (!dragging_ && std::abs(y - downY_) > 6) dragging_ = true;
    if (dragging_) if (int* s = scrollVar()) *s -= y - lastY_;
    lastY_ = y;
  } else if (action == kTouchUp && down_) {
    down_ = false;
    if (!dragging_) tap(x, y);
  }
}

void BottomUI::action(UiAction a) {
  int nch = (int)guide_.chapters().size();
  int cur = advChapter_ < 0 ? guide_.currentChapter(t_) : advChapter_;
  switch (a) {
    case UiAction::NextTab: tab_ = (tab_ + 1) % 3; break;
    case UiAction::PrevTab: tab_ = (tab_ + 2) % 3; break;
    case UiAction::ScrollUp: if (int* s = scrollVar()) *s -= 28; break;
    case UiAction::ScrollDown: if (int* s = scrollVar()) *s += 28; break;
    case UiAction::PageLeft:
      if (tab_ == 0) selMember_ = (selMember_ + 3) % 4;
      else if (tab_ == 1) { advChapter_ = std::max(0, cur - 1); advScroll_ = 0; }
      else statsPage_ = (statsPage_ + 2) % 3;
      break;
    case UiAction::PageRight:
      if (tab_ == 0) selMember_ = (selMember_ + 1) % 4;
      else if (tab_ == 1) { advChapter_ = std::min(nch - 1, cur + 1); advScroll_ = 0; }
      else statsPage_ = (statsPage_ + 1) % 3;
      break;
  }
}

}  // namespace ebt
