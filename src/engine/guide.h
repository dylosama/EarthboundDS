// The Adventure guide: chapters of main and side objectives with optional
// auto-completion conditions evaluated against the tracker.
#pragma once
#include <string>
#include <vector>
#include "gamedata.h"
#include "tracker.h"

namespace ebt {

struct Objective {
  std::string id;
  bool side = false;
  std::string text;
  std::string cond;      // "", "item:<name>", "party:<id>", "level:<n>", "flag:<n>"
  bool autoTracked() const { return !cond.empty(); }
};
struct Chapter {
  std::string title, blurb;
  std::vector<Objective> objs;
};

class Guide {
 public:
  Guide();
  const std::vector<Chapter>& chapters() const { return ch_; }
  // Latches any auto conditions that now hold. Returns true if something changed.
  bool evaluate(const GameData& g, Tracker& t) const;
  int currentChapter(const Tracker& t) const;       // first chapter with an open main objective
  void counts(const Tracker& t, int& mainDone, int& mainTotal, int& sideDone, int& sideTotal) const;
  std::vector<std::string> unknownItems(const GameData& g) const;  // data validation

 private:
  std::vector<Chapter> ch_;
};

}  // namespace ebt
