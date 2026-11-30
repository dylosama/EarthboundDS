// Runtime game patches. Nothing is written to the ROM file: bytes are changed
// in the loaded copy and CPU hooks adjust registers at known code addresses.
#pragma once
#include <cstdint>
#include <vector>

struct Snes;

namespace ebt {

class Patches {
 public:
  void attach(Snes* snes);
  // extraTiles: additional 8-pixel columns kept loaded on each side of the screen.
  void setWidescreen(int extraTiles);
  // True once the player has reached the file-select menu (new game or continue),
  // false during the title screen's attract demo, which loads demo parties and flags.
  bool inGame() const { return inGame_; }
  void setInGame(bool v) { inGame_ = v; }
  void forgetFrames() { haltFrame_ = swirlFrame_ = menuFrame_ = kbFrame_ = battleFrame_ = creditsFrame_ = 0; }   // a state was loaded: frame marks from before it mean nothing
  int fileSelectCount() const { return fileSelects_; }   // bumps each time the file-select menu opens
  // Naming keyboard: its input loop runs every frame while it is on screen.
  // Its locals sit at the direct page the routine uses (captured each frame).
  bool keyboardActive() const;
  // Any game menu waiting for a choice: its selection loop runs every frame.
  bool menuActive() const;
  // The game is spinning in its wait-forever loop (it wants the power switched off).
  bool halted() const;
  // The game's battle swirl is playing on the field (a battle is about to start).
  bool swirling() const;
  // Frames since the game last ran its battle code (large when never): screens that borrow
  // the battle backgrounds (visions, the Magic Cake) look like a battle but do not run it.
  uint32_t battleCodeAge() const;
  // The ending's cast and staff credits are rolling (their loop runs every frame of both).
  bool creditsRolling() const;
  // A shop list is open: the game blinks the HP/PP box of each member who could equip the
  // highlighted item; the companion's item card shows that instead, so the box stays still.
  void setShopOpen(bool on) { shopOpen_ = on; }
  uint16_t menuDp() const { return menuDp_; }
  uint16_t keyboardDp() const { return kbDp_; }
  // Game text codes printed since the last call (every character the game draws in a window).
  std::vector<uint8_t> takeText() { std::vector<uint8_t> r; r.swap(text_); return r; }

 private:
  static void onExec(void* mem, uint32_t pc);
  void poke(uint32_t addr, uint8_t value);
  Snes* snes_ = nullptr;
  int tiles_ = 0;
  bool inGame_ = false;
  int fileSelects_ = 0;
  uint16_t kbDp_ = 0;
  uint16_t menuDp_ = 0;
  uint32_t haltFrame_ = 0, swirlFrame_ = 0, battleFrame_ = 0, creditsFrame_ = 0;
  uint32_t menuFrame_ = 0;
  bool menuSeen_ = false;
  uint32_t kbFrame_ = 0;
  bool kbSeen_ = false;
  bool shopOpen_ = false;
  std::vector<uint8_t> text_;
};

}  // namespace ebt
