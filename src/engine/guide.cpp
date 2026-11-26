#include "guide.h"
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace ebt {

// One record per line. All wording is original to this project.
//   C|title|blurb
//   M|id|unlock|done|text|hint|at    main mission
//   S|id|unlock|done|text|hint|at    side mission
// at (optional): where to go, as world-pixel x,y points separated by ';'. They come
// from the ROM's character placement data (the person or spot the goal involves);
// indoor points are shown at the building entrance while you are outside.
// unlock/done: ';'-separated, any of: start, after:<id>, text:<phrase>,
// item:<name>, party:<id>. Text phrases are short pieces of the game's own
// dialogue, matched as the game prints them, so a mission appears exactly when
// the game hands the player that goal. An empty done list means the mission
// is ticked by hand, or completes once a later main mission unlocks.
// Mission text says only what the player has just been told; anything more
// goes in the hint, which stays hidden until the player asks for it.
static const char* kGuideData = R"GUIDE(
C|Onett|Your home town, the night something fell from the sky.
M|on_meteor|start|text:Buzz Buzz now joins you|Something crashed on the hill north of your house. Go and see what it was.|Walk north from your house and up the hill. If the police turn you back, go home to bed: someone will come knocking before morning.|2000,232
M|on_home|after:on_meteor|item:Sound Stone|Get your neighbour's little brother home safely, along with your strange new companion.|Walk back down the hill to the house next to yours. In fights, the bee does most of the work.|7320,856
S|on_bat|start|item:Cracked bat|Look around the house for something to defend yourself with.|Your sister's room upstairs.
S|on_map|after:on_home|item:Town map|Every town has a map you can carry. See if anyone in Onett will give you one.|The library, in the centre of town.|7984,448
S|on_cap|after:on_home|item:Mr. Baseball cap|There is a hat to be found somewhere in Onett.|A tree house on the east side of town, past the fork in the road.
M|on_sanct1|text:There are eight points that you must visit|text:recorded the melody of the Giant Step|You learned about eight special places. Find the first one, Giant Step.|The path to Giant Step starts behind a locked shack in the north of town. The mayor at the town hall has the key, but first he wants the gang at the arcade dealt with.|7008,96;1440,600
M|on_road|after:on_sanct1||Find a way out of Onett.|The road south to the next town is closed by the police. Pay their chief a visit.|7496,192
C|Twoson|The next town over, where a girl has gone missing.
M|tw_paula|after:on_road;text:I know you have telepathy|party:2|People in Twoson are worried about a missing girl. Find out what happened to her.|She was taken from the preschool. Follow the trail east: a statue shaped like a pencil blocks the valley road until a local inventor can help, and the village beyond is not as happy as it looks.|4648,1400
M|tw_eraser|text:Are you calling about the delivery of the|item:Pencil eraser|A delivery is waiting for you: something that can clear the strange statue in your way.|Collect it from the inventor in Twoson, then use it in front of the pencil-shaped statue.|4648,1400
M|tw_sanct2|party:2|text:recorded the melody of the Lilliput Steps|Find the next sanctuary.|It is not far from where you found her: a cave near the village drugstore leads to the Lilliput Steps.
S|tw_parents|party:2||Let her parents know she is safe.|Their house is next to the preschool in Twoson.
M|tw_band|text:is up to their eyes in debt|text:We can take you to Threed in our tour bus|The band at the Chaos Theater is buried in debt. Maybe you can help them, and they can help you.|An old acquaintance in Twoson has a reward waiting for you. Spend it at the theatre.
C|Threed and Winters|A gloomy town past a haunted tunnel, and a cold school far to the north.
M|th_town|after:tw_band||Look around Threed. Something is very wrong with this town.|Things will not go to plan at the hotel. When the story moves somewhere else, follow it there.|5496,8976
M|wi_jeff|text:Hi, it's me--Tony|party:3|A boy far to the north has heard the call. Help him on his way.|Raid the school lockers, then head south across the lake. A monkey and some bubble gum get you a ride; the maze cave leads to a laboratory at the far end.|7784,1608
M|th_zombies|party:3||Threed is overrun by zombies. Find a way to drive them out.|Your Twoson inventor sends a trap by delivery. Put it inside the big tent and sleep at the hotel.|7992,7528
S|th_fix|party:3||Your new friend can repair broken gadgets.|Carry broken items in his bag and sleep at a hotel; with enough IQ he fixes one each night.
M|th_belch|text:Belch really loves Fly Honey;text:The zombies' leader likes Fly Honey|item:Jar of Fly Honey|Someone you will meet loves Fly Honey. Make sure you have some.|The honey turns up after the fight in the tent. Keep it, and use it in battle.
M|th_saturn|text:Mr. Saturn must have told you to wait for three minutes||Find the way through the waterfall.|Stand in front of Grapefruit Falls and do nothing at all for three minutes. Beat the boss inside with the honey.|3216,5216
M|th_sanct3|after:th_saturn|text:recorded the melody of the Milky Well|Find the next sanctuary.|Milky Well lies through the cave past the factory behind the falls.|536,7312
C|The desert and Fourside|A long, hot road to the big city.
M|de_road|after:th_sanct3||Head for the big city of Fourside.|Take the bus from Threed. When it gets stuck in traffic, walk on through the desert.
S|de_lens|text:I lost a pair of contact lenses here in the Dusty Dunes Desert|item:Contact lens|Someone lost a contact lens in the desert sand.|It glints near a buried Double Burger in the west. The owner waits at the Fourside bakery, second floor.
M|de_miner|text:there is someone who's starving||Someone in the desert is starving. Bring them something to eat.|The man digging near the drugstore. Feed him, then come back and visit his mine.|3568,9664
M|fs_diamond|after:de_miner|item:Diamond|The band is in trouble again. Find a way to pay what they owe.|The mine is full of giant moles. Beat all five and the miners will reward you.|3568,9664
M|fs_store|after:fs_diamond||Something strange is going on in Fourside.|Go shopping at the department store. Afterwards, check behind the counter of the cafe on the corner.|3584,4296
M|fs_tower|text:To meet Geldegarde Monotoli, you'll need our help||Reach the top of the Monotoli building.|A cave of monkeys in the desert ends with a teacher. With the band's help, the lifts take you to the 48th floor.|2672,3536
S|fs_teleport|text:I'll teach you teleportation|text:learned how to use PSI Teleportation|Someone offered to teach you teleportation.|Make the trade the monkey asks for, then learn it. Teleport needs a long straight run-up.
M|fs_sanct4|after:fs_tower|text:recorded the melody of the Rainy Circle|Find the next sanctuary.|It is back in Winters, in the cave by the laboratory.
C|Summers and Dalaam|A seaside resort, and a kingdom in the clouds.
M|su_stoic|text:You need to make a reservation by phone to go to the Stoic Club||Get into the Stoic Club. You need a reservation by phone.|A man in a house near the harbour knows the number. Inside the club, someone has a cake you should eat.
M|da_poo|after:su_stoic|party:4|Follow the prince of Dalaam through his training.|Accept every trial on Mu, however strange it sounds. He joins you in Summers afterwards.|6784,8352
M|su_museum|party:4|item:Hieroglyph copy|Visit the museum in Summers.|The guard loves jewellery: the prince is carrying a small gem. Ask for a copy of what you read on the wall.
M|fs_venus|text:It's me, Mr. Spoon from the Fourside Museum|item:Signed banana|The man from the Fourside museum wants something from you.|He is a fan of the singer at the Topolla Theater. Watch her show, then go backstage.|3184,4424
M|su_sanct5|item:Signed banana|text:recorded the melody of Magnet Hill|Find the next sanctuary.|Show the autograph to the man at the far left of the Fourside museum. The sewers lead to Magnet Hill; open the chest inside.
M|su_sanct6|text:you should go to Dalaam and give it to the bunny at Pink Cloud|text:recorded the melody of the Pink Cloud|Take what you found to the bunny at Pink Cloud, in Dalaam.|Teleport to Dalaam and take the left path to the rabbit statues.
C|Scaraba and Deep Darkness|Across the sea to the desert kingdom, and into the swamp.
M|sc_sail|after:su_sanct6||Find a way across the sea to Scaraba.|Ships leave from the Summers harbour. The fare is per person.
M|sc_pyramid|text:You need to be able to read hieroglyphs to solve the mystery of the Pyramid||Solve the mystery of the Pyramid.|The copy from the museum shows the way: step on the stones in front of the sphinx to draw a star.|1384,4256
M|sc_sub|text:There's an old submarine at the back of the dungeon||Find the old submarine.|The walking dungeon south of the Pyramid. Take the third rope on the first floor; at the top, the second hole.|4168,88
M|dd_swamp|after:sc_sub||Cross the swamp of Deep Darkness.|You will need something that lights up the dark: check your stored items. Deep water slowly drains HP.|1352,4136
C|Tenda Village and the Underworld|A shy people, and a land of giants beneath them.
M|te_book|text:To correct shyness, you should let that person read a self-help book;text:Please use the book to help the shy Tenda tribe|item:Shyness book|The Tenda are too shy to help. They need a self-help book.|Your inventor friend had it. Things to do in Winters come first: a new eraser machine, and the base under the stone circle.|80,416
M|te_sanct7|item:Shyness book|text:recorded the melody of Lumine Hall|Find the next sanctuary.|Give the book to the Tenda chief. A strong villager opens the way down.
M|te_sanct8|after:te_sanct7|text:recorded the melody of the Fire Spring|Find the last sanctuary.|Cross the land of giants to the south-west.
C|The final journey|Everything leads to one place.
M|fi_magicant|text:This is the realm of Magicant||Explore the realm of your own mind.|Its far end is the Sea of Eden.|6016,4512
M|fi_phase|text:A very special substance is necessary to complete the Phase Distorter|item:Meteorite piece|The scientists need a very special substance for their machine.|Think back to the very first night.|5760,176
M|fi_end|after:fi_phase||Travel to the past and finish it.|If nothing seems to work at the very end, remember what your friend does best.
)GUIDE";

static std::string norm(const std::string& s) {
  std::string o;
  for (unsigned char ch : s) if (std::isalnum(ch)) o += (char)std::tolower(ch);
  return o;
}

static std::vector<Cond> parseConds(const std::string& s) {
  std::vector<Cond> out;
  std::stringstream ss(s);
  std::string part;
  while (std::getline(ss, part, ';')) {
    if (part.empty()) continue;
    size_t k = part.find(':');
    Cond c;
    c.kind = part.substr(0, k);
    c.arg = k == std::string::npos ? "" : part.substr(k + 1);
    if (c.kind == "text") c.arg = norm(c.arg);
    out.push_back(c);
  }
  return out;
}

Guide::Guide() {
  std::istringstream in(kGuideData);
  std::string line;
  while (std::getline(in, line)) {
    if (line.size() < 3) continue;
    std::vector<std::string> f;
    std::stringstream ls(line);
    std::string part;
    while (std::getline(ls, part, '|')) f.push_back(part);
    if (f[0] == "C" && f.size() >= 3) ch_.push_back({f[1], f[2], {}});
    else if ((f[0] == "M" || f[0] == "S") && f.size() >= 5 && !ch_.empty()) {
      Objective o;
      o.id = f[1];
      o.side = f[0] == "S";
      o.unlock = parseConds(f[2]);
      o.done = parseConds(f[3]);
      o.text = f[4];
      if (f.size() > 5) o.hint = f[5];
      if (f.size() > 6) {   // destinations: x,y;x,y
        std::stringstream as(f[6]);
        std::string pt;
        while (std::getline(as, pt, ';')) {
          size_t k = pt.find(',');
          if (k != std::string::npos) o.at.push_back({std::atoi(pt.c_str()), std::atoi(pt.c_str() + k + 1)});
        }
      }
      for (auto* list : {&o.unlock, &o.done})
        for (auto& c : *list) if (c.kind == "text") phrases_.push_back(c.arg);
      ch_.back().objs.push_back(o);
    }
  }
}

// Game text codes 0x50..0xAF map to ASCII (code - 0x30); everything but
// letters and digits is dropped so matching ignores spacing and punctuation.
void Guide::onTextChar(uint8_t code, Tracker& t) {
  if (code < 0x50 || code >= 0xB0) return;
  char ch = (char)(code - 0x30);
  if (!std::isalnum((unsigned char)ch)) return;
  recent_ += (char)std::tolower((unsigned char)ch);
  if (recent_.size() > 600) recent_.erase(0, recent_.size() - 300);
  for (auto& p : phrases_)
    if (recent_.size() >= p.size() && recent_.compare(recent_.size() - p.size(), p.size(), p) == 0 &&
        t.heard.insert(p).second)
      t.dirty = true;
}

bool Guide::holds(const Cond& c, const GameData& g, const Tracker& t) const {
  if (c.kind == "start") return true;
  if (c.kind == "after") return t.done.count(c.arg) > 0;
  if (c.kind == "text") return t.heard.count(c.arg) > 0;
  if (c.kind == "item") { int id = g.findItem(c.arg); return id > 0 && t.itemsHeld[id]; }
  if (c.kind == "party") { int id = std::atoi(c.arg.c_str()); return id > 0 && id < 8 && t.membersJoined[id]; }
  return false;
}

std::vector<GuideEvent> Guide::evaluate(const GameData& g, Tracker& t) const {
  std::vector<GuideEvent> ev;
  // Repeat so chains (done -> after: -> unlock) settle in one call.
  for (int pass = 0; pass < 8; pass++) {
    bool changed = false;
    for (size_t ci = 0; ci < ch_.size(); ci++)
      for (size_t oi = 0; oi < ch_[ci].objs.size(); oi++) {
        const Objective& o = ch_[ci].objs[oi];
        if (!t.unlocked.count(o.id)) {
          bool any = false;
          for (auto& c : o.unlock) any = any || holds(c, g, t);
          // finishing a mission proves it was given, even if its trigger was missed
          for (auto& c : o.done) any = any || (c.kind != "after" && holds(c, g, t));
          if (!any) continue;
          t.unlocked.insert(o.id);
          ev.push_back({GuideEvent::Unlocked, &o});
          changed = true;
          // Progress implies the story before it is behind you: close earlier
          // main missions that have no signal of their own.
          if (!o.side)
            for (size_t cj = 0; cj <= ci; cj++)
              for (size_t oj = 0; oj < ch_[cj].objs.size() && (cj < ci || oj < oi); oj++) {
                const Objective& p = ch_[cj].objs[oj];
                if (!p.side && p.done.empty() && t.unlocked.count(p.id) && t.done.insert(p.id).second)
                  ev.push_back({GuideEvent::Completed, &p});
              }
        }
        if (t.unlocked.count(o.id) && !t.done.count(o.id)) {
          bool fin = false;
          for (auto& c : o.done) fin = fin || holds(c, g, t);
          if (fin) { t.done.insert(o.id); ev.push_back({GuideEvent::Completed, &o}); changed = true; }
        }
      }
    if (!changed) break;
  }
  if (!ev.empty()) t.dirty = true;
  return ev;
}

bool Guide::chapterVisible(int i, const Tracker& t) const {
  if (i < 0 || i >= (int)ch_.size()) return false;
  for (auto& o : ch_[i].objs) if (t.unlocked.count(o.id)) return true;
  return false;
}

int Guide::currentChapter(const Tracker& t) const {
  int last = 0;
  for (size_t i = 0; i < ch_.size(); i++) if (chapterVisible((int)i, t)) last = (int)i;
  return last;
}

const Objective* Guide::nextMain(const Tracker& t) const {
  for (auto& c : ch_)
    for (auto& o : c.objs)
      if (!o.side && t.unlocked.count(o.id) && !t.done.count(o.id)) return &o;
  return nullptr;
}

void Guide::counts(const Tracker& t, int& md, int& mt, int& sd, int& st) const {
  md = mt = sd = st = 0;
  for (auto& c : ch_)
    for (auto& o : c.objs) {
      bool d = t.done.count(o.id);
      if (o.side) { st++; sd += d; } else { mt++; md += d; }
    }
}

std::vector<std::string> Guide::unknownItems(const GameData& g) const {
  std::vector<std::string> bad;
  for (auto& c : ch_)
    for (auto& o : c.objs)
      for (auto* list : {&o.unlock, &o.done})
        for (auto& cd : *list)
          if (cd.kind == "item" && g.findItem(cd.arg) < 0) bad.push_back(cd.arg);
  return bad;
}

}  // namespace ebt
