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
M|on_meteor|start||Something crashed on the hill north of your house. Find out what it was.|Walk north from your house and up the hill. If the police turn you back, go home to bed: someone will come knocking before morning.|2000,232
T|on_m_bat|start|item:Cracked bat|Find something to defend yourself with.|Your sister's room upstairs.
T|on_m_pokey|after:on_m_bat|text:Picky joins you|Your neighbour needs help finding his little brother.|His brother wandered up to the crash site.|2000,232
T|on_m_look||text:Buzz Buzz now joins you|Take a closer look at the meteorite.|Stay close to the crater.|2000,232
M|on_home|after:on_meteor||Get Picky home safely.|Walk back down the hill to the house next to yours. In fights, the bee does most of the work.|7320,856
T|on_h_walk||beat:Starman Junior|Walk Picky back down the hill.|Something will try to stop you on the way.
T|on_h_stone||item:Sound Stone|Hear what your new companion has to tell you.|Stay at your neighbours' house.|7320,856
M|on_sanct1|text:There are eight points that you must visit||You learned about eight special places. Find the first one, Giant Step.|The path to Giant Step starts behind a locked shack in the north of town. The mayor has the key.|7008,96;1440,600
T|on_g_gang||beat:Frank;beat:Frankystein Mark II|A gang is making trouble all over town. Deal with them first.|They hang out at the arcade; ask around about where their boss is.
T|on_g_key||item:Key to the shack|Get the key to the locked shack.|The mayor at the town hall has it.|7008,96
T|on_g_step||text:recorded the melody of the Giant Step|Reach Giant Step and record its melody.|The path is behind the shack in the north of town. Something big waits at the end of the cave.|1440,600
M|on_road|after:on_sanct1|beat:Captain Strong|Find a way out of Onett.|The road south to the next town is closed by the police. Pay their chief a visit.|7496,192
S|on_map|after:on_home|item:Town map|Every town has a map you can carry. See if anyone in Onett will give you one.|The library, in the centre of town.|7984,448
S|on_cap|after:on_home|item:Mr. Baseball cap|There is a hat to be found somewhere in Onett.|A tree house on the east side of town, past the fork in the road.
S|on_betterbat|after:on_home|item:Tee ball bat;item:Sand lot bat;item:Minor league bat|Get a better weapon than the cracked bat.|The drugstore in Onett sells bats.
S|on_comp1|open:on_meteor|defeated:5|Start your enemy compendium: defeat 5 different kinds of enemies.|Every new kind you beat is added in Stats > Enemies.
S|on_lv5|open:on_meteor|level:5|Grow stronger: reach level 5.|The enemies around Onett are good practice.
S|on_escargo|after:on_home|text:this is Escargo Express|Find out how to have your extra things kept for you.|Phone the delivery service: they hold what you cannot carry and bring it back when you call.
S|on_items1|after:on_home|found:10|Fill your bag: hold 10 different items.|Shops, presents and things enemies drop all count. See Stats > Items.
C|Twoson|The next town over, where a girl has gone missing.
M|tw_paula|after:on_road;text:I know you have telepathy||People in Twoson are worried about a missing girl. Find out what happened to her.|She was taken from the preschool. Follow the trail east.|4648,1400
T|tw_p_eraser||item:Pencil eraser;text:Are you calling about the delivery of the|A statue shaped like a pencil blocks the road east. Get something that can clear it.|A local inventor has just the thing: phone about the delivery, then use it in front of the statue.|4648,1400
T|tw_p_village||beat:Mr. Carpainter|Find out what is going on in the village past the valley.|Everyone there is under someone's spell. The one in charge waits at the top of the village.
T|tw_p_free||party:2|Free the missing girl.|She is locked up somewhere in that village.
M|tw_sanct2|party:2||Find the second sanctuary, the Lilliput Steps.|A cave near the village drugstore leads there.
T|tw_s_mole||beat:Mondo Mole|Get through the cave near the village.|A huge mole guards the end.
T|tw_s_mel||text:recorded the melody of the Lilliput Steps|Record the melody of the Lilliput Steps.
M|tw_band|text:is up to their eyes in debt||The band at the Chaos Theater is buried in debt. Help them, and they can help you.|Someone in Twoson owes you a reward. Spend it at the theatre.
T|tw_b_money||item:Wad of bills|Find the money to clear the band's debt.|Someone in Twoson has a reward waiting for you.
T|tw_b_bus||text:We can take you to Threed in our tour bus|Pay off the band's debt at the Chaos Theater.|Talk to the theatre manager.
S|tw_parents|party:2||Let her parents know she is safe.|Their house is next to the preschool in Twoson.
S|tw_bike|after:on_road|item:Bicycle|Get a bicycle to get around faster.|The bike shop in Twoson. Ride it with Y when you are on your own.
S|tw_pan|party:2|item:Fry pan;item:Thick fry pan;item:Deluxe fry pan;item:Chef's fry pan|Get your new friend a frying pan to fight with.|Look in the shops of each town you visit.
S|tw_mouse|party:2|item:Exit mouse|Get a gadget that leads you out of caves.|An inventor's creation; shops and inventors around the world have them.
S|tw_teddy|after:on_road|item:Teddy bear|Buy a teddy bear: it takes hits for the party.|Twoson's department store.
S|tw_comp|open:tw_paula|defeated:15|Grow your compendium: defeat 15 different kinds of enemies.|See Stats > Enemies.
S|tw_lv10|open:tw_paula|level:10|Grow stronger: reach level 10.
S|tw_items|open:tw_band|found:25|Fill your bag: hold 25 different items.
C|Threed and Winters|A gloomy town past a haunted tunnel, and a cold school far to the north.
M|th_town|after:tw_band||Look around Threed. Something is very wrong with this town.|Things will not go to plan at the hotel. When the story moves somewhere else, follow it there.|5496,8976
M|wi_jeff|text:Hi, it's me--Tony|party:3|A boy far to the north has heard the call. Help him on his way.|Raid the school lockers, then head south across the lake.|7784,1608
T|wi_j_lake||text:The Bubble Monkey joins you|Find a way across the lake south of the school.|A monkey who loves bubble gum can help.
T|wi_j_maze||text:I'm Brick Road|Make your way through the maze cave beyond the lake.|Its builder is somewhere inside.
T|wi_j_lab||party:3|Reach the laboratory and set off to help.|The laboratory is past the maze. An old invention takes you the rest of the way.
M|th_zombies|party:3||Threed is overrun by zombies. Find a way to drive them out.|Your Twoson inventor sends a trap by delivery. Put it inside the big tent and sleep at the hotel.|7992,7528
T|th_z_tent||beat:Boogey Tent|Something lurks in the big tent at the edge of town.|Go in ready for a fight.
T|th_z_paper||item:Zombie paper|Get the trap your inventor friend is sending.|Wait for the phone call, then collect the delivery.
T|th_z_done||text:Belch really loves Fly Honey;text:The zombies' leader likes Fly Honey|Set the trap in the tent and wait for morning.|Lay it out in the tent, then sleep at the hotel.
M|th_saturn|text:Belch really loves Fly Honey;text:The zombies' leader likes Fly Honey||Find the way through the waterfall to the factory beyond.|Stand in front of Grapefruit Falls and do nothing at all for three minutes.|3216,5216
T|th_s_honey||item:Jar of Fly Honey|Make sure you have some Fly Honey.|The honey turns up after the fight in the tent. Keep it.
T|th_s_wait||text:Mr. Saturn must have told you to wait for three minutes|Find out how to pass Grapefruit Falls.|The people of Saturn Valley know. Then stand still at the falls.|3216,5216
T|th_s_belch||beat:Master Belch|Defeat the boss of the factory.|Use the Fly Honey in battle.
M|th_sanct3|after:th_saturn|text:recorded the melody of the Milky Well|Find the third sanctuary, the Milky Well.|It lies through the cave past the factory behind the falls.|536,7312
T|th_m_sprout||beat:Trillionage Sprout|Get to the end of the cave past the factory.|A giant sprout guards it.
T|th_m_mel||text:recorded the melody of the Milky Well|Record the melody of the Milky Well.
S|th_fix|party:3||Your new friend can repair broken gadgets.|Carry broken items in his bag and sleep at a hotel; with enough IQ he fixes one each night.
S|th_comp|open:th_zombies|defeated:30|Grow your compendium: defeat 30 different kinds of enemies.
S|th_lv18|open:th_zombies|level:18|Grow stronger: reach level 18.
S|th_items|open:th_saturn|found:40|Fill your bag: hold 40 different items.
S|th_mel|after:th_sanct3|melodies:3|Collect three of the eight melodies.|Check the Sound Stone in your Goods to hear them.
C|The desert and Fourside|A long, hot road to the big city.
M|de_road|after:th_sanct3||Head for the big city of Fourside.|Take the bus from Threed. When it gets stuck in traffic, walk on through the desert.
S|de_lens|text:I lost a pair of contact lenses here in the Dusty Dunes Desert|item:Contact lens|Someone lost a contact lens in the desert sand.|It glints near a buried Double Burger in the west. The owner waits at the Fourside bakery, second floor.
M|fs_diamond|text:there is someone who's starving||The band is in trouble again, and a miner in the desert needs help.|The man digging near the desert drugstore. Feed him, then visit his mine.|3568,9664
T|fs_d_moles||beat:Guardian Digger|Clear the mine of the giant moles.|There are five of them; beat them all.|3568,9664
T|fs_d_gem||item:Diamond|Collect the miners' reward.|Go back to the man you fed.
M|fs_store|after:fs_diamond||Something strange is going on in Fourside.|Go shopping at the department store. Afterwards, check behind the counter of the cafe on the corner.|3584,4296
T|fs_s_spook||beat:Dept. Store Spook|Find out what happened at the department store.|Go shopping; stay to the end.|3584,4296
T|fs_s_moon||met:Abstract Art|Find the way into the strange town behind the cafe.|Check behind the counter.
T|fs_s_mani||beat:Evil Mani-Mani|Find the source of the strangeness.|Not everything there means what it says: yes is no.
M|fs_tower|text:To meet Geldegarde Monotoli, you'll need our help||Reach the top of the Monotoli building.|A cave of monkeys in the desert ends with a teacher. With the band's help, the lifts take you to the 48th floor.|2672,3536
M|fs_sanct4|after:fs_tower|text:recorded the melody of the Rainy Circle|Find the fourth sanctuary, the Rainy Circle.|It is back in Winters, in the cave by the laboratory.
T|fs_r_shroom||beat:Shrooom!|Get to the end of the cave by the laboratory.|Something fungal waits there.
T|fs_r_mel||text:recorded the melody of the Rainy Circle|Record the melody of the Rainy Circle.
S|fs_teleport|text:I'll teach you teleportation|text:learned how to use PSI Teleportation|Someone offered to teach you teleportation.|Make the trade the monkey asks for, then learn it. Teleport needs a long straight run-up.
S|fs_comp|open:fs_diamond|defeated:45|Grow your compendium: defeat 45 different kinds of enemies.
S|fs_lv25|open:fs_diamond|level:25|Grow stronger: reach level 25.
S|fs_items|open:fs_store|found:55|Fill your bag: hold 55 different items.
S|fs_mel|after:fs_sanct4|melodies:4|Collect half of the eight melodies.
C|Summers and Dalaam|A seaside resort, and a kingdom in the clouds.
M|su_stoic|text:You need to make a reservation by phone to go to the Stoic Club||Get into the Stoic Club. You need a reservation by phone.|A man in a house near the harbour knows the number. Inside the club, someone has a cake you should eat.
M|da_poo|after:su_stoic|party:4|Follow the prince of Dalaam through his training.|Accept every trial on Mu, however strange it sounds. He joins you in Summers afterwards.|6784,8352
M|su_museum|party:4|item:Hieroglyph copy|Visit the museum in Summers.|The guard loves jewellery: the prince is carrying a small gem. Ask for a copy of what you read on the wall.
M|fs_venus|text:It's me, Mr. Spoon from the Fourside Museum|item:Signed banana|The man from the Fourside museum wants something from you.|He is a fan of the singer at the Topolla Theater. Watch her show, then go backstage.|3184,4424
M|su_sanct5|item:Signed banana||Find the fifth sanctuary, Magnet Hill.|Show the autograph to the man at the far left of the Fourside museum. The sewers lead to Magnet Hill.
T|su_m_rat||beat:Plague Rat of Doom|Get through the sewers under Fourside.|Something nasty lives down there.
T|su_m_mel||text:recorded the melody of Magnet Hill|Record the melody of Magnet Hill.|Open the chest inside first.
M|su_sanct6|text:you should go to Dalaam and give it to the bunny at Pink Cloud||Take what you found to the bunny at Pink Cloud, in Dalaam.|Teleport to Dalaam and take the left path to the rabbit statues.
T|su_p_storm||beat:Thunder and Storm|Get to the end of Pink Cloud.|Stormy weather guards it.
T|su_p_mel||text:recorded the melody of the Pink Cloud|Record the melody of Pink Cloud.
S|su_kraken|met:Kraken|beat:Kraken|A sea monster lurks off the coast. Defeat it.|Bring something that protects you from fire.
S|su_comp|open:su_stoic|defeated:60|Grow your compendium: defeat 60 different kinds of enemies.
S|su_lv35|open:da_poo|level:35|Grow stronger: reach level 35.
S|su_items|open:su_museum|found:70|Fill your bag: hold 70 different items.
S|su_mel|after:su_sanct6|melodies:6|Collect six of the eight melodies.
C|Scaraba and Deep Darkness|Across the sea to the desert kingdom, and into the swamp.
M|sc_sail|after:su_sanct6||Find a way across the sea to Scaraba.|Ships leave from the Summers harbour. The fare is per person.
M|sc_pyramid|text:You need to be able to read hieroglyphs to solve the mystery of the Pyramid||Solve the mystery of the Pyramid.|The copy from the museum shows the way: step on the stones in front of the sphinx to draw a star.|1384,4256
M|sc_sub|text:There's an old submarine at the back of the dungeon||Find the old submarine.|The walking dungeon south of the Pyramid. Take the third rope on the first floor; at the top, the second hole.|4168,88
M|dd_swamp|after:sc_sub||Cross the swamp of Deep Darkness.|You will need something that lights up the dark: check your stored items. Deep water slowly drains HP.|1352,4136
T|dd_s_eye||item:Hawk eye|Find a way to see in the dark.|Check with the people who keep your things for you.
T|dd_s_barf||beat:Master Barf|Get through to the far side of the swamp.|Something foul blocks the way.
S|sc_egg|after:sc_sail|item:Chick;item:Chicken|Keep the egg from Scaraba warm until it hatches.|Carry it with you for a while.
S|sc_sword|after:sc_sail|item:Sword of kings|Rumour says the star warriors carry a royal sword. Find one.|Some enemies made of stars drop it, rarely.
S|sc_comp|open:sc_pyramid|defeated:80|Grow your compendium: defeat 80 different kinds of enemies.
S|sc_lv45|open:sc_pyramid|level:45|Grow stronger: reach level 45.
S|sc_items|open:dd_swamp|found:90|Fill your bag: hold 90 different items.
C|Tenda Village and the Underworld|A shy people, and a land of giants beneath them.
M|te_book|text:To correct shyness, you should let that person read a self-help book;text:Please use the book to help the shy Tenda tribe|item:Shyness book|The Tenda are too shy to help. They need a self-help book.|Your inventor friend had it. Things to do in Winters come first: a new eraser machine, and the base under the stone circle.|80,416
T|te_b_base||beat:Starman Deluxe|Investigate the base under the stone circle in Winters.|Clear the way with the new eraser first.
T|te_b_book||item:Shyness book|Bring the self-help book back to the Tenda.
M|te_sanct7|item:Shyness book||Find the seventh sanctuary, Lumine Hall.|Give the book to the Tenda chief. A strong villager opens the way down.
T|te_l_spec||beat:Electro Specter|Get to the end of the caves below the village.|Something charged guards it.
T|te_l_mel||text:recorded the melody of Lumine Hall|Record the melody of Lumine Hall.
M|te_sanct8|after:te_sanct7||Find the last sanctuary, the Fire Spring.|Cross the land of giants to the south-west.
T|te_f_dog||beat:Carbon Dog;beat:Diamond Dog|Get to the end of the volcano caves.|A fiery dog stands guard.
T|te_f_mel||text:recorded the melody of the Fire Spring|Record the melody of the Fire Spring.
S|te_comp|open:te_book|defeated:100|Grow your compendium: defeat 100 different kinds of enemies.
S|te_lv55|open:te_sanct7|level:55|Grow stronger: reach level 55.
S|te_items|open:te_sanct8|found:110|Fill your bag: hold 110 different items.
S|te_mel|after:te_sanct8|melodies:8|Collect all eight melodies.
C|The final journey|Everything leads to one place.
M|fi_magicant|text:This is the realm of Magicant||Explore the realm of your own mind.|Its far end is the Sea of Eden.|6016,4512
M|fi_phase|text:A very special substance is necessary to complete the Phase Distorter|item:Meteorite piece|The scientists need a very special substance for their machine.|Think back to the very first night.|5760,176
M|fi_end|after:fi_phase||Travel to the past and finish it.|If nothing seems to work at the very end, remember what your friend does best.
T|fi_e_cave||beat:Ultimate Octobot;beat:Final Starman|Fight your way through the Cave of the Past.|Keep everyone healed; the strongest enemies of the game live here.
T|fi_e_last||met:Giygas|Face what waits at the end.|If nothing seems to work, remember what your friend does best.
S|fi_comp|open:fi_magicant|defeated:130|Grow your compendium: defeat 130 different kinds of enemies.
S|fi_lv70|open:fi_magicant|level:70|Grow stronger: reach level 70.
S|fi_items|open:fi_magicant|found:130|Fill your bag: hold 130 different items.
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
  std::string line, lastMain, prevStep;
  while (std::getline(in, line)) {
    if (line.size() < 3) continue;
    std::vector<std::string> f;
    std::stringstream ls(line);
    std::string part;
    while (std::getline(ls, part, '|')) f.push_back(part);
    if (f[0] == "C" && f.size() >= 3) ch_.push_back({f[1], f[2], {}});
    else if ((f[0] == "M" || f[0] == "S" || f[0] == "T") && f.size() >= 5 && !ch_.empty()) {
      Objective o;
      o.id = f[1];
      o.side = f[0] == "S";
      o.unlock = parseConds(f[2]);
      if (f[0] == "T") {   // a step of the main mission above it; by default it opens once the
        o.parent = lastMain;   // step before it is done (the first one: with the mission)
        if (o.unlock.empty()) o.unlock.push_back(prevStep.empty() ? Cond{"open", lastMain} : Cond{"after", prevStep});
        prevStep = o.id;
      } else if (f[0] == "M") { lastMain = o.id; prevStep.clear(); }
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
  if (c.kind == "open") return t.unlocked.count(c.arg) > 0;
  if (c.kind == "beat" || c.kind == "met") {   // any enemy entry of that name (bosses have several)
    for (int i = 1; i < kNumEnemies; i++) {
      if (g.enemyName(i) != c.arg) continue;
      if (c.kind == "beat" ? (bool)t.enemiesSeen[i] : t.fought.count(i) > 0) return true;
    }
    return false;
  }
  if (c.kind == "level") return t.maxLevel >= std::atoi(c.arg.c_str());
  if (c.kind == "defeated") return t.enemiesSeenCount(g) >= std::atoi(c.arg.c_str());
  if (c.kind == "found") return t.itemsHeldCount(g) >= std::atoi(c.arg.c_str());
  if (c.kind == "melodies") {
    int n = 0;
    for (auto& p : t.heard) n += p.rfind("recordedthemelodyof", 0) == 0;
    return n >= std::atoi(c.arg.c_str());
  }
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
          for (auto& c : o.done)
            any = any || ((c.kind == "text" || c.kind == "item" || c.kind == "party" || c.kind == "beat" || c.kind == "met") && holds(c, g, t));
          if (!any) continue;
          t.unlocked.insert(o.id);
          ev.push_back({GuideEvent::Unlocked, &o});
          changed = true;
          // Progress implies the story before it is behind you: close earlier
          // main missions that have no signal of their own.
          // (A main mission with steps closes this way only once a later chapter begins.)
          if (!o.side && !o.step())
            for (size_t cj = 0; cj <= ci; cj++)
              for (size_t oj = 0; oj < ch_[cj].objs.size() && (cj < ci || oj < oi); oj++) {
                const Objective& p = ch_[cj].objs[oj];
                if (p.side || p.step() || !p.done.empty() || !t.unlocked.count(p.id)) continue;
                if (!steps(p.id).empty() && cj == ci) continue;
                if (t.done.insert(p.id).second) ev.push_back({GuideEvent::Completed, &p});
              }
        }
        if (t.unlocked.count(o.id) && !t.done.count(o.id)) {
          bool fin = false;
          for (auto& c : o.done) fin = fin || holds(c, g, t);
          if (!o.step() && !o.side && o.done.empty()) {   // a main mission made of steps: all of them done
            auto st = steps(o.id);
            if (!st.empty()) {
              fin = true;
              for (auto* s : st) fin = fin && t.done.count(s->id);
            }
          }
          // a step of a finished mission is behind you too
          if (o.step() && t.done.count(o.parent)) fin = true;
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
      if (!o.side && !o.step() && t.unlocked.count(o.id) && !t.done.count(o.id)) return &o;
  return nullptr;
}

std::vector<const Objective*> Guide::steps(const std::string& mainId) const {
  std::vector<const Objective*> v;
  for (auto& c : ch_)
    for (auto& o : c.objs)
      if (o.parent == mainId) v.push_back(&o);
  return v;
}

const Objective* Guide::currentStep(const std::string& mainId, const Tracker& t) const {
  for (auto* s : steps(mainId))
    if (t.unlocked.count(s->id) && !t.done.count(s->id)) return s;
  return nullptr;
}

void Guide::counts(const Tracker& t, int& md, int& mt, int& sd, int& st) const {
  md = mt = sd = st = 0;
  for (auto& c : ch_)
    for (auto& o : c.objs) {
      if (o.step()) continue;   // steps count towards their mission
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
