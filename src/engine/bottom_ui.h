// Bottom-screen companion UI (Party / Adventure / Stats tabs).
#pragma once
#include <vector>
#include "canvas.h"
#include "gamedata.h"
#include "guide.h"
#include "tracker.h"

namespace ebt {

enum class UiAction { NextTab, PrevTab, ScrollUp, ScrollDown, PageLeft, PageRight };
enum { kTouchDown = 0, kTouchMove = 1, kTouchUp = 2 };
enum { kBottomW = 412, kBottomH = 360 };

class BottomUI {
 public:
  BottomUI(GameData& g, Tracker& t, Guide& gd) : g_(g), t_(t), guide_(gd) {}
  void draw(Canvas& c, uint64_t frame);
  void touch(int x, int y, int action);
  void action(UiAction a);
  void setTab(int t) { tab_ = t; }

 private:
  struct Hit { int x, y, w, h, kind, arg; };
  enum { HTab, HMember, HChapPrev, HChapNext, HChapAuto, HObjective, HStatsPage };
  void hit(int x, int y, int w, int h, int kind, int arg) { hits_.push_back({x, y, w, h, kind, arg}); }
  void tap(int x, int y);
  void drawParty(Canvas& c, uint64_t frame);
  void drawAdventure(Canvas& c);
  void drawStats(Canvas& c);
  void drawList(Canvas& c, bool items);
  int* scrollVar();

  GameData& g_;
  Tracker& t_;
  Guide& guide_;
  std::vector<Hit> hits_;
  int tab_ = 0;
  int selMember_ = 0;       // party slot
  int advChapter_ = -1;     // -1 = follow the player's progress
  int advScroll_ = 0, advMax_ = 0;
  int statsPage_ = 0;
  int listScroll_[2] = {0, 0}, listMax_[2] = {0, 0};
  // touch state
  bool down_ = false, dragging_ = false;
  int downX_ = 0, downY_ = 0, lastY_ = 0;
};

}  // namespace ebt
