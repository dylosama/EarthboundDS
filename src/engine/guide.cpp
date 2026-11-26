#include "guide.h"
#include <sstream>

namespace ebt {

// Format: one record per line.
//   C|title|blurb
//   M|id|condition|text      main objective
//   S|id|condition|text      side objective
// All wording is original to this project.
static const char* kGuideData = R"GUIDE(
C|Onett|A meteor lands on the hill behind your house. Get your bearings in your home town.
M|on_meteor||Head north up the hill to look at the meteor, then come home and go back to bed.
M|on_stone|item:Sound Stone|Go back up the hill with your neighbour to find his brother. You will be handed a keepsake that records melodies.
S|on_bat|item:Cracked bat|Search the bedrooms at home for a first weapon before leaving.
S|on_map|item:Town map|Stop by the library in town and borrow a map.
S|on_cap|item:Mr. Baseball cap|Check the tree house south of town for a hat.
M|on_arcade||Fight through the gang hanging out at the arcade and beat their boss out the back.
M|on_key|item:Key to the shack|Visit the mayor at the town hall to get the key for the shack on the north side.
M|sanct1||Sanctuary 1: go through the shack and the cave beyond, beat its guardian, and record the first melody at Giant Step.
S|on_statue||Visit the treasure hunter who lives by the beach and look at what he dug up.
M|on_police||Talk to the chief at the police station and win the test of strength to open the road south.
C|Twoson|The next town over. A girl with special powers has gone missing.
S|tw_bike|item:Bicycle|Pick up a bicycle from the cycle shop. It only works while you travel alone.
M|tw_apple||Find the two inventors living on the east side. Back the scruffy one: he needs money and a snack.
S|tw_orange|item:Suporma|Fund the other inventor as well if you can spare the cash, just to see what he makes.
M|tw_park||Go to the open-air market in the park and deal with the man on the rooftop.
S|tw_sign|item:For Sale sign|Buy the sign from the market. Using it calls a buyer to you anywhere.
M|tw_eraser|item:Pencil eraser|Wait for the phone call from your inventor and collect his machine. Use it on the pencil-shaped statue blocking the valley road.
M|tw_valley||Cross Peaceful Rest Valley to reach the village on the far side.
C|Happy Happy Village|A cult is painting everything blue. The missing girl is locked up nearby.
M|hh_badge|item:Franklin badge|Find the cabin in the hills east of the village and talk through the bars. Take what she offers.
M|hh_boss|item:Key to the cabin|Confront the cult leader in the village hall. The badge reflects his lightning.
M|hh_paula|party:2|Return to the cabin with the key and free your new party member.
M|sanct2||Sanctuary 2: the cave behind the cabin leads to Lilliput Steps. Beat the guardian and record the melody.
S|hh_school||Back in Twoson, visit the preschool so her parents know she is safe.
M|hh_bills|item:Wad of bills|Return to the park in Twoson. The rooftop man has a gift for you.
M|hh_band||Use the money at the theatre to clear the band's debt. They will drive you through the haunted tunnel.
C|Threed and Winters|A town overrun by zombies, and a boy genius far to the north.
M|th_trap||Look around town, then follow the suspicious woman into the hotel.
M|wi_out||You now control a new character in a boarding school. Raid the lockers, then leave over the gate with your friend's help.
M|wi_lake||Travel south. A monkey and some bubble gum will get you a ride across the lake.
M|wi_lab|party:3|Get through the maze cave and reach the laboratory at the south end, then fly the machine to your friends.
S|th_fix||Keep broken gadgets in the inventor's bag. With enough IQ he repairs one each night you sleep at a hotel.
M|th_paper|item:Zombie paper|Wait for the delivery from your Twoson inventor, then set the trap inside the circus tent and sleep at the hotel.
M|th_valley||Take the newly opened path south of the graveyard to a valley of very odd little creatures.
M|th_honey|item:Jar of Fly Honey|You need the honey before facing the boss here. Search the valley and the cave on the way.
M|th_belch||Learn the password in the valley, say it at the waterfall and wait without moving for three minutes. Clear the factory behind it.
M|sanct3||Sanctuary 3: Milky Well is through the cave behind the valley, past the hot spring.
C|The Desert and Fourside|A long hot road to the big city.
M|de_bus||Take the bus out of Threed. When traffic stops, get out and walk east along the highway.
S|de_lens|item:Contact lens|Comb the sand for a tiny lost lens. Its owner is in a bakery in the city.
S|de_monkeys||Explore the monkey cave in the desert. Trading snacks from monkey to monkey ends with a teleport lesson that saves hours later.
M|de_miner||Give the digger near the drugstore something to eat, then come back later to enter his mine.
M|fs_diamond|item:Diamond|Beat the five big moles in the mine. The reward clears the band's second debt at the city theatre.
M|fs_store||Visit the department store. When the lights go out, fight your way up to the office.
M|fs_moon||Check behind the counter of the cafe to enter a neon mirror of the city, and destroy the statue at its heart.
M|fs_tower||With the band's help, ride the lift to the top floor of the tallest tower and get your friend back.
M|sanct4||Sanctuary 4: you crash back in Winters. Rainy Circle is in the cave near the laboratory.
C|Summers, Dalaam and Scaraba|A resort town, a kingdom in the clouds, and the pyramids.
S|su_banana|item:Signed banana|Back in Fourside, watch the show at the theatre and ask the singer for an autograph.
M|sanct5||Sanctuary 5: trade the autograph to the museum guard in Fourside to enter the sewers. Magnet Hill is at the end.
M|su_carrot|item:Carrot key|Open the present on Magnet Hill. You need this key in Dalaam.
M|su_cake||In Summers, find the members' club by phone and then the cake seller on the beach. Eat what she makes.
M|da_poo|party:4|Finish the trial of the prince of Dalaam. He joins you in Summers.
M|sanct6||Sanctuary 6: teleport to Dalaam and use the key on the rabbit statues to reach Pink Cloud.
M|su_copy|item:Hieroglyph copy|Get the copy of the hieroglyphs from the Summers museum. The curator wants a small gem; one turns up in the Fourside mine area.
M|sc_sail||Persuade the captain at the port to sail, and survive the sea monster on the way to Scaraba.
M|sc_pyramid||Step on the sphinx's stars in the order the hieroglyphs describe, then cross the pyramid.
M|sc_eye|item:Hawk eye|Take the reward from the man waiting outside the pyramid's exit. It lights up dark places.
M|sc_dungeon||Find the walking tower south of the pyramid, climb through it, and ride it to the sea.
C|Deep Darkness and the Underworld|A swamp, a shy village, and a land of dinosaurs.
M|dd_swamp||Cross the swamp by submarine and on foot. A familiar slimy boss waits near the end.
S|dd_sword|item:Sword of kings|The only weapon the prince can use is a rare drop from the strongest guards inside the enemy base near Stonehenge. Once you clear that base they are gone, so farm it first.
M|dd_base|item:Eraser eraser|Return to Winters, get the new eraser machine and remove the iron statue under Stonehenge. Clear the base and free everyone held there.
M|dd_book|item:Shyness book|Collect the book your inventor borrowed and carry it to the shy villagers past the swamp.
M|sanct7||Sanctuary 7: the villagers open the way down to Lumine Hall once they will talk to you.
M|sanct8||Sanctuary 8: cross the underworld to Fire Spring, the last melody.
M|dd_magicant||With all eight melodies, face what waits at the far end of your own mind.
C|The Final Journey|Everything you have done leads to one place.
M|fi_meteor|item:Meteorite piece|Go home. Fight through the invaders to the meteor and take a piece of it.
M|fi_machine||Bring the piece to the valley of odd creatures so the scientists can finish their machine.
S|fi_bat|item:Gutsy bat|One enemy in the last area rarely drops the best bat in the game.
S|fi_stock||Before leaving: fill everyone's inventory with healing items and store the rest. There is no coming back for supplies.
M|fi_end||Travel to the past and finish it. If attacks stop working, remember what your second party member does best.
)GUIDE";

Guide::Guide() {
  std::istringstream in(kGuideData);
  std::string line;
  while (std::getline(in, line)) {
    if (line.size() < 3) continue;
    std::vector<std::string> f;
    size_t p = 0;
    for (int i = 0; i < 3; i++) {
      size_t q = line.find('|', p);
      if (q == std::string::npos) break;
      f.push_back(line.substr(p, q - p));
      p = q + 1;
    }
    f.push_back(line.substr(p));
    if (f[0] == "C" && f.size() >= 3) ch_.push_back({f[1], f[2], {}});
    else if ((f[0] == "M" || f[0] == "S") && f.size() == 4 && !ch_.empty())
      ch_.back().objs.push_back({f[1], f[0] == "S", f[3], f[2]});
  }
}

static bool condHolds(const std::string& c, const GameData& g, const Tracker& t) {
  size_t k = c.find(':');
  if (k == std::string::npos) return false;
  std::string kind = c.substr(0, k), arg = c.substr(k + 1);
  if (kind == "item") { int id = g.findItem(arg); return id > 0 && t.itemsHeld[id]; }
  if (kind == "party") { int id = std::stoi(arg); return id > 0 && id < 8 && t.membersJoined[id]; }
  if (kind == "level") return t.maxLevel >= std::stoi(arg);
  if (kind == "flag") return g.eventFlag(std::stoi(arg));
  return false;
}

bool Guide::evaluate(const GameData& g, Tracker& t) const {
  bool changed = false;
  for (auto& c : ch_)
    for (auto& o : c.objs)
      if (o.autoTracked() && !t.done.count(o.id) && condHolds(o.cond, g, t)) {
        t.done.insert(o.id);
        changed = true;
      }
  if (changed) t.dirty = true;
  return changed;
}

int Guide::currentChapter(const Tracker& t) const {
  // The furthest chapter in which anything is done decides where the player is;
  // within it, move on once every main objective is complete.
  int last = 0;
  for (size_t i = 0; i < ch_.size(); i++)
    for (auto& o : ch_[i].objs) if (t.done.count(o.id)) last = (int)i;
  bool open = false;
  for (auto& o : ch_[last].objs) if (!o.side && !t.done.count(o.id)) open = true;
  if (!open && last + 1 < (int)ch_.size()) last++;
  return last;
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
      if (o.cond.rfind("item:", 0) == 0 && g.findItem(o.cond.substr(5)) < 0) bad.push_back(o.cond.substr(5));
  return bad;
}

}  // namespace ebt
