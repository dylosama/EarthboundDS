#include "achievements.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "fileio.h"
#include "rc_client.h"
#include "rc_consoles.h"
#include "rc_error.h"
#include "rc_hash.h"
#include "snes.h"

namespace ebt {

namespace {
Achievements* self(rc_client_t* c) { return static_cast<Achievements*>(rc_client_get_userdata(c)); }
}  // namespace

Achievements::Achievements() {}

Achievements::~Achievements() {
  if (client_) rc_client_destroy(client_);
}

// The SNES as the site's achievement logic sees it: 0x000000-0x01FFFF work RAM, then the
// cartridge's battery RAM from 0x020000.
uint32_t Achievements::readMemory(uint32_t address, uint8_t* buffer, uint32_t n, rc_client_t* c) {
  Achievements* a = self(c);
  if (!a || !a->snes_) return 0;
  Snes* s = a->snes_;
  uint32_t done = 0;
  for (; done < n; done++) {
    uint32_t at = address + done;
    if (at < 0x20000) buffer[done] = s->ram[at];
    else if (s->cart && s->cart->ram && at - 0x20000 < s->cart->ramSize) buffer[done] = s->cart->ram[at - 0x20000];
    else break;
  }
  return done;
}

void Achievements::serverCall(const rc_api_request_t* req, void (*cb)(const rc_api_server_response_t*, void*), void* data, rc_client_t* c) {
  Achievements* a = self(c);
  Request r;
  r.id = a->nextId_++;
  r.url = req->url ? req->url : "";
  r.post = req->post_data ? req->post_data : "";
  r.contentType = req->content_type ? req->content_type : "";
  r.userAgent = a->agent_;
  a->pending_[r.id] = Pending{cb, data};
  a->queue_.push_back(r);
}

void Achievements::attach(Snes* snes, const uint8_t* rom, size_t size, const std::string& dir) {
  snes_ = snes;
  dir_ = dir;
  if (!client_) {
    client_ = rc_client_create(&Achievements::readMemory, &Achievements::serverCall);
    rc_client_set_userdata(client_, this);
    rc_client_set_hardcore_enabled(client_, 0);
    rc_client_set_event_handler(client_, &Achievements::event);
    rc_client_enable_logging(client_, RC_CLIENT_LOG_LEVEL_WARN,
                             [](const char* m, const rc_client_t*) { std::fprintf(stderr, "rcheevos: %s\n", m); });
    char clause[128] = {};
    rc_client_get_user_agent_clause(client_, clause, sizeof clause);
    agent_ = std::string("EarthboundDS/0.1 ") + clause;
  }
  char h[33] = {};
  if (rc_hash_generate_from_buffer(h, RC_CONSOLE_SUPER_NINTENDO, rom, size)) hash_ = h;
  // A token from an earlier sign-in: sign in with it quietly.
  std::ifstream f(dir_ + "/retroachievements.txt");
  std::string user, token;
  if (f && std::getline(f, user) && std::getline(f, token) && !user.empty() && !token.empty()) {
    user_ = user;
    state_ = State::SigningIn;
    rc_client_begin_login_with_token(client_, user.c_str(), token.c_str(), [](int result, const char* err, rc_client_t* c, void*) {
      Achievements* a = self(c);
      if (result == RC_OK) { a->state_ = State::SignedIn; a->message_.clear(); a->loadGame(); }
      else {
        a->state_ = State::Failed;
        a->message_ = err && *err ? err : "Could not sign in.";
        // A token the site no longer accepts is of no more use; a dropped connection keeps it.
        if (result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN) std::remove((a->dir_ + "/retroachievements.txt").c_str());
      }
    }, nullptr);
  }
}

void Achievements::login(const std::string& user, const std::string& password) {
  if (!client_ || user.empty() || password.empty()) return;
  if (state_ == State::SignedIn) logout();
  user_ = user;
  state_ = State::SigningIn;
  message_.clear();
  rc_client_begin_login_with_password(client_, user.c_str(), password.c_str(), [](int result, const char* err, rc_client_t* c, void*) {
    Achievements* a = self(c);
    if (result == RC_OK) {
      a->state_ = State::SignedIn;
      a->message_.clear();
      a->saveToken();
      a->loadGame();
    } else {
      a->state_ = State::Failed;
      a->message_ = err && *err ? err : "Could not sign in.";
    }
  }, nullptr);
}

void Achievements::logout() {
  if (!client_) return;
  rc_client_logout(client_);   // also unloads the game
  std::remove((dir_ + "/retroachievements.txt").c_str());
  state_ = State::Off;
  gameLoaded_ = loading_ = false;
  user_.clear();
  message_.clear();
  gameTitle_.clear();
  list_.clear();
  numUnlocked_ = ptsUnlocked_ = ptsTotal_ = 0;
}

void Achievements::saveToken() {
  const rc_client_user_t* u = rc_client_get_user_info(client_);
  if (!u || !u->token) return;
  user_ = u->display_name && *u->display_name ? u->display_name : u->username;
  writeFileAtomic(dir_ + "/retroachievements.txt", std::string(u->username) + "\n" + u->token + "\n");
}

void Achievements::loadGame() {
  if (gameLoaded_ || loading_ || hash_.empty()) return;
  loading_ = true;
  rc_client_begin_load_game(client_, hash_.c_str(), [](int result, const char* err, rc_client_t* c, void*) {
    Achievements* a = self(c);
    a->loading_ = false;
    if (result != RC_OK) {
      a->message_ = err && *err ? err : "This game could not be loaded.";
      return;
    }
    a->gameLoaded_ = true;
    const rc_client_game_t* g = rc_client_get_game_info(c);
    a->gameTitle_ = g && g->title ? g->title : "";
    a->refreshList();
    char sub[64];
    std::snprintf(sub, sizeof sub, "%d of %d unlocked", a->numUnlocked_, (int)a->list_.size());
    a->notify("RetroAchievements", a->user_.empty() ? a->gameTitle_ : "Signed in as " + a->user_, sub,
              g && g->badge_url ? g->badge_url : "");
  }, nullptr);
}

void Achievements::refreshList() {
  list_.clear();
  numUnlocked_ = ptsUnlocked_ = ptsTotal_ = 0;
  if (!client_ || !gameLoaded_) return;
  rc_client_achievement_list_t* l = rc_client_create_achievement_list(client_, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE,
                                                                      RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
  if (!l) return;
  for (uint32_t b = 0; b < l->num_buckets; b++)
    for (uint32_t i = 0; i < l->buckets[b].num_achievements; i++) {
      const rc_client_achievement_t* ach = l->buckets[b].achievements[i];
      Entry e;
      e.id = ach->id;
      e.when = (long long)ach->unlock_time;
      e.badgeUrl = ach->badge_url ? ach->badge_url : "";
      e.title = ach->title ? ach->title : "";
      e.desc = ach->description ? ach->description : "";
      e.points = (int)ach->points;
      e.unlocked = ach->unlocked != 0;
      e.progress = ach->measured_progress;
      ptsTotal_ += e.points;
      if (e.unlocked) { numUnlocked_++; ptsUnlocked_ += e.points; }
      list_.push_back(e);
    }
  rc_client_destroy_achievement_list(l);
  std::stable_sort(list_.begin(), list_.end(), [](const Entry& a, const Entry& b) {
    if (a.unlocked != b.unlocked) return a.unlocked;
    return a.unlocked && a.when > b.when;
  });
  for (const Entry& e : list_) requestBadge(e.id, e.badgeUrl);
}

void Achievements::event(const rc_client_event_t* e, rc_client_t* c) {
  Achievements* a = self(c);
  char sub[64];
  switch (e->type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED: {
      size_t n0 = a->popups_.size();
      std::snprintf(sub, sizeof sub, "+%u point%s", e->achievement->points, e->achievement->points == 1 ? "" : "s");
      a->notify("Achievement unlocked", e->achievement->title ? e->achievement->title : "", sub,
                a->badge(e->achievement->id, false) ? "" : e->achievement->badge_url ? e->achievement->badge_url : "");
      if (const uint32_t* b = a->badge(e->achievement->id, false); b && n0 < a->popups_.size()) a->popups_.back().badge.assign(b, b + 32 * 32);
      a->refreshList();
      break;
    }
    case RC_CLIENT_EVENT_GAME_COMPLETED:
      a->notify("Set complete!", a->gameTitle_, "Every achievement unlocked");
      break;
    case RC_CLIENT_EVENT_SUBSET_COMPLETED:
      a->notify("Set complete!", e->subset && e->subset->title ? e->subset->title : "", "Every achievement unlocked");
      break;
    case RC_CLIENT_EVENT_DISCONNECTED:
      a->message_ = "Offline: unlocks will be sent once you're connected again.";
      break;
    case RC_CLIENT_EVENT_RECONNECTED:
      a->message_.clear();
      break;
    case RC_CLIENT_EVENT_SERVER_ERROR:
      if (e->server_error && e->server_error->error_message) a->message_ = e->server_error->error_message;
      break;
    default:
      break;
  }
}

void Achievements::frame() {
  if (client_) rc_client_do_frame(client_);
}

void Achievements::idle() {
  if (client_) rc_client_idle(client_);
}

void Achievements::reset() {
  if (client_ && gameLoaded_) rc_client_reset(client_);
}

bool Achievements::takeRequest(Request& out) {
  if (queue_.empty()) return false;
  // the site's own calls (an unlock) before pictures
  auto it = std::find_if(queue_.begin(), queue_.end(), [](const Request& r) { return !r.image; });
  if (it == queue_.end()) it = queue_.begin();
  out = *it;
  queue_.erase(it);
  return true;
}

void Achievements::requestBadge(uint32_t id, const std::string& url) {
  if (url.empty() || badges_.count(id)) return;
  badges_[id];
  Request r;
  r.id = nextId_++;
  r.url = url;
  r.userAgent = agent_;
  r.image = true;
  badgeReqs_[r.id] = id;
  queue_.push_back(r);
}

const uint32_t* Achievements::badge(uint32_t id, bool locked) const {
  auto it = badges_.find(id);
  if (it == badges_.end() || it->second.color.empty()) return nullptr;
  return locked ? it->second.grey.data() : it->second.color.data();
}

void Achievements::requestDone(int id, int status, const std::string& body) {
  auto it = pending_.find(id);
  if (it == pending_.end()) return;
  Pending p = it->second;
  pending_.erase(it);   // before the callback: it may send the next request
  rc_api_server_response_t r;
  r.body = body.data();
  r.body_length = body.size();
  r.http_status_code = status < 0 ? RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR : status;
  p.cb(&r, p.data);
}

void Achievements::notify(const std::string& head, const std::string& title, const std::string& sub, const std::string& badgeUrl) {
  Popup p;
  p.head = head;
  p.title = title;
  p.sub = sub;
  if (!badgeUrl.empty()) {
    Request r;
    r.id = nextId_++;
    r.url = badgeUrl;
    r.userAgent = agent_;
    r.image = true;
    p.badgeReq = r.id;
    queue_.push_back(r);
  }
  if (popups_.size() < 8) popups_.push_back(p);
}

void Achievements::imageDone(int id, int w, int h, const uint32_t* argb) {
  auto br = badgeReqs_.find(id);
  if (br != badgeReqs_.end()) {
    uint32_t ach = br->second;
    badgeReqs_.erase(br);
    if (w <= 0 || h <= 0 || !argb) { badges_.erase(ach); return; }   // asked again next time the list is made
    Badge& b = badges_[ach];
    b.color.resize(32 * 32);
    b.grey.resize(32 * 32);
    for (int y = 0; y < 32; y++)
      for (int x = 0; x < 32; x++) {
        uint32_t p = argb[(size_t)(y * h / 32) * w + x * w / 32] & 0xffffff;
        b.color[y * 32 + x] = p;
        uint32_t l = ((p >> 16 & 255) * 77 + (p >> 8 & 255) * 150 + (p & 255) * 29) >> 8;
        l = l * 5 / 10 + 20;   // grey, and darker: not earned yet
        b.grey[y * 32 + x] = l << 16 | l << 8 | l;
      }
    return;
  }
  for (Popup& p : popups_) {
    if (p.badgeReq != id) continue;
    p.badgeReq = 0;
    if (w <= 0 || h <= 0 || !argb) return;
    p.badge.resize(32 * 32);
    for (int y = 0; y < 32; y++)
      for (int x = 0; x < 32; x++) p.badge[y * 32 + x] = argb[(size_t)(y * h / 32) * w + x * w / 32] & 0xffffff;
    return;
  }
}

void Achievements::tickPopup() {
  if (popups_.empty()) return;
  if (++popups_.front().t >= kPopupIn + kPopupHold + kPopupOut) popups_.pop_front();
}

}  // namespace ebt
