// RetroAchievements (retroachievements.org), through the rcheevos library's rc_client.
// Softcore only: this player has save states, cheats and its own game changes, so the
// site's hardcore rules can't be met. The player signs in with their own account; only
// the login token the site hands back is kept (retroachievements.txt), never the password.
//
// The engine has no network of its own: rc_client's web requests (and the badge pictures)
// queue here, the frontend sends them (Android: HttpURLConnection) and hands the answers
// back. Everything runs on the engine's thread, under the frontend's engine lock.
#pragma once
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

struct Snes;
struct rc_client_t;
struct rc_api_request_t;
struct rc_api_server_response_t;
struct rc_client_event_t;

namespace ebt {

class Achievements {
 public:
  Achievements();
  ~Achievements();
  Achievements(const Achievements&) = delete;
  Achievements& operator=(const Achievements&) = delete;

  // The unmodified ROM (no copier header): its hash is what the site knows the game by.
  void attach(Snes* snes, const uint8_t* rom, size_t size, const std::string& dir);
  void frame();             // after each emulated frame
  void idle();              // when no frame ran (paused), so retries still happen
  void reset();             // the game was reset or a save state was loaded

  // Sign in with the player's own account. The password goes to the site once, here.
  void login(const std::string& user, const std::string& password);
  void logout();

  // Web requests for the frontend. image: a badge picture, answered with imageDone.
  struct Request { int id = 0; std::string url, post, contentType, userAgent; bool image = false; };
  bool takeRequest(Request& out);
  void requestDone(int id, int status, const std::string& body);   // status < 0: no connection
  void imageDone(int id, int w, int h, const uint32_t* argb);        // w = 0: failed

  enum class State { Off, SigningIn, SignedIn, Failed };
  State state() const { return state_; }
  const std::string& user() const { return user_; }
  const std::string& message() const { return message_; }   // the last problem, for Settings
  const std::string& gameTitle() const { return gameTitle_; }
  bool gameLoaded() const { return gameLoaded_; }
  bool loginWanted() { bool r = loginReq_; loginReq_ = false; return r; }   // frontend: show the sign-in dialog
  void askLogin() { loginReq_ = true; }
  std::string hash() const { return hash_; }

  // Unlocked first, the newest on top; then the locked ones in the set's order.
  struct Entry { uint32_t id = 0; std::string title, desc; int points = 0; bool unlocked = false; long long when = 0; std::string progress, badgeUrl; };
  // An achievement's badge, 32 x 32 (locked: in grey), or null until it has arrived.
  const uint32_t* badge(uint32_t id, bool locked) const;
  const std::vector<Entry>& list() const { return list_; }
  int unlocked() const { return numUnlocked_; }
  int total() const { return (int)list_.size(); }
  int pointsUnlocked() const { return ptsUnlocked_; }
  int pointsTotal() const { return ptsTotal_; }

  // The pop-up at the top right of the top screen.
  struct Popup {
    std::string head, title, sub;   // "Achievement unlocked", its name, "+10 points"
    std::vector<uint32_t> badge;    // 32 x 32 (empty until the picture arrives)
    int badgeReq = 0;
    int t = 0;                      // frames shown so far
  };
  Popup* popup() { return popups_.empty() ? nullptr : &popups_.front(); }
  void tickPopup();                 // one frame of the pop-up's time
  void notify(const std::string& head, const std::string& title, const std::string& sub, const std::string& badgeUrl = "");
  static constexpr int kPopupIn = 14, kPopupHold = 240, kPopupOut = 14;

 private:
  static uint32_t readMemory(uint32_t address, uint8_t* buffer, uint32_t n, rc_client_t* c);
  static void serverCall(const ::rc_api_request_t* req, void (*cb)(const ::rc_api_server_response_t*, void*), void* data, rc_client_t* c);
  static void event(const ::rc_client_event_t* e, rc_client_t* c);
  void loadGame();
  void refreshList();
  void saveToken();
  rc_client_t* client_ = nullptr;
  Snes* snes_ = nullptr;
  std::string dir_, hash_, user_, message_, gameTitle_, agent_;
  State state_ = State::Off;
  bool gameLoaded_ = false, loading_ = false, loginReq_ = false;
  struct Pending { void (*cb)(const ::rc_api_server_response_t*, void*) = nullptr; void* data = nullptr; };
  std::map<int, Pending> pending_;
  std::deque<Request> queue_;
  int nextId_ = 1;
  std::deque<Popup> popups_;
  std::vector<Entry> list_;
  struct Badge { std::vector<uint32_t> color, grey; };
  std::map<uint32_t, Badge> badges_;   // by achievement id (empty: asked for, not here yet)
  std::map<int, uint32_t> badgeReqs_;  // request id -> achievement id
  void requestBadge(uint32_t id, const std::string& url);
  int numUnlocked_ = 0, ptsUnlocked_ = 0, ptsTotal_ = 0;
};

}  // namespace ebt
