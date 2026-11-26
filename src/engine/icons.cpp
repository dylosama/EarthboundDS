#include "icons.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <string>

namespace ebt {

namespace {

uint32_t palette(char c) {
  switch (c) {
    case 'k': return 0x281c30;  // outline
    case 'w': return 0xf8f8f8;
    case 'l': return 0xc8c8d0;
    case 's': return 0x9898a8;
    case 'd': return 0x585868;
    case 'n': return 0xb07840;  // wood
    case 'h': return 0x704820;
    case 't': return 0xe8c088;  // bread
    case 'y': return 0xf8d848;
    case 'Y': return 0xc09020;
    case 'o': return 0xf09838;
    case 'r': return 0xe84848;
    case 'R': return 0xa02828;
    case 'm': return 0xf8a0c0;
    case 'g': return 0x68c848;
    case 'G': return 0x387828;
    case 'c': return 0x70d0f0;
    case 'b': return 0x5878e0;
    case 'B': return 0x2c3c90;
    case 'p': return 0xa070d8;
    case 'e': return 0xf8e0c0;
    default: return 0;
  }
}

struct Art { const char* name; const char* rows[16]; };

// Original drawings. '.' is transparent; letters index the palette above.
const Art kArt[] = {
  {"bat", {"..............kk", ".............knk", "............kntk", "...........kntk.", "..........kntk..", ".........kntk...",
           "........kntk....", ".......kntk.....", "......kntk......", ".....kntk.......", "....kntk........", "...khnk.........",
           "..krhk..........", ".krrk...........", ".kkk............", "................"}},
  {"pan", {"................", "....kkkkk.......", "...ksssssk......", "..ksdddddsk.....", "..ksdddddsk.....", "..ksdddddsk.....",
           "..ksdddddsk.....", "...ksssssk......", "....kkkkkhk.....", ".........khk....", "..........khk...", "...........khk..",
           "............khk.", ".............kk.", "................", "................"}},
  {"sword", {"..............k.", ".............klk", "............klwk", "...........klwk.", "..........klwk..", ".........klwk...",
             "........klwk....", ".......klwk.....", "...k..klwk......", "...kykywk.......", "....kyk.........", "...kykyk........",
             "..khk..k........", ".khk............", ".kk.............", "................"}},
  {"gun", {"................", "................", "..kkkkkkkkk.....", ".kcsssssssskkk..", ".kcwccccccsssck.", ".kcsssssssskkk..",
           "..kkkkkksssk....", "......kdsk......", ".....kddk.......", ".....kdk........", "....kddk........", "....kkk.........",
           "................", "................", "................", "................"}},
  {"yoyo", {"......k.........", "......k.........", "......k.........", "......k.........", "......k.........", ".....kkkk.......",
            "....krrrrk......", "...krrwrrrk.....", "...krrrrrrk.....", "...kRRRRRRk.....", "...krrrrrrk.....", "...krrrrrrk.....",
            "....krrrrk......", ".....kkkk.......", "................", "................"}},
  {"sling", {"................", "..kk......kk....", ".knnk....knnk...", ".knnk....knnk...", "..knnk..knnk....", "..k.nnkknn.k....",
             "...k.nnnn.k.....", "....knnnnk......", ".....knnk.......", ".....knnk.......", ".....knnk.......", ".....knnk.......",
             ".....khhk.......", ".....kkkk.......", "................", "................"}},
  {"pendant", {"....kkkkkkkk....", "...k........k...", "..k..........k..", "..k..........k..", "...k........k...", "....k......k....",
               ".....k....k.....", "......kkkk......", ".....kyyyyk.....", "....kyccccyk....", "....kycwccyk....", "....kyccccyk....",
               ".....kyyyyk.....", "......kkkk......", "................", "................"}},
  {"bracelet", {"................", "................", ".....kkkkkk.....", "...kkyyyyyykk...", "..kyywyyyyyyyk..", ".kyykk....kkyyk.",
                ".kyk........kyk.", ".kyk........kyk.", ".kYYk......kYYk.", "..kYYkkkkkkYYk..", "...kkYYYYYYkk...", ".....kkkkkk.....",
                "................", "................", "................", "................"}},
  {"cap", {"................", "................", "................", ".....kkkkkk.....", "....krrrrrrk....", "...krrwrrrrrk...",
           "..krrrrwwrrrrk..", "..krrrrrrrrrrk..", "..kkkkkkkkkkkkk.", "..kRRRRRRRRRRRRk", "...kkkkkkkkkkkk.", "................",
           "................", "................", "................", "................"}},
  {"ribbon", {"................", "................", "..kk........kk..", ".kmmk......kmmk.", ".kmwmk....kmmmk.", ".kmmmmkkkkmmmmk.",
              ".kmmmmkrrkmmmmk.", ".kmmmmkrrkmmmmk.", ".kmmmmkkkkmmmmk.", ".kmmmk.kk.kmmmk.", ".kmmk.kmmk.kmmk.", "..kk.kmmk...kk..",
              "....kmmk........", "....kkk.........", "................", "................"}},
  {"coin", {"................", ".....kkkkkk.....", "...kkyyyyyykk...", "..kyywwyyyyyyk..", "..kywyyYYYYyyk..", ".kyyyyYyyyYyyyk.",
            ".kyyyyYyyyyyyyk.", ".kyyyyYyyyyyyyk.", ".kyyyyYyyyYyyyk.", "..kyyyyYYYYyyk..", "..kyyyyyyyyyyk..", "...kkyyyyyykk...",
            ".....kkkkkk.....", "................", "................", "................"}},
  {"crown", {"................", "................", "................", "..k....kk....k..", ".kyk..kyyk..kyk.", ".kyyk.kyyk.kyyk.",
             ".kyyykyyyykyyyk.", ".kyyyyyryyyyyyk.", ".kyyyyrwryyyyyk.", ".kyyyyyryyyyyyk.", ".kYYYYYYYYYYYYk.", ".kkkkkkkkkkkkkk.",
             "................", "................", "................", "................"}},
  {"burger", {"................", "................", ".....kkkkkk.....", "...kktttwttkk...", "..kttwttttwttk..", "..kttttttttttk..",
              "..kkkkkkkkkkkk..", "..kggggggggggk..", "..khhhhhhhhhhk..", "..kyyyyyyyyyyk..", "..kkkkkkkkkkkk..", "..kttttttttttk..",
              "...kkkkkkkkkk...", "................", "................", "................"}},
  {"cookie", {"................", "................", ".....kkkkkk.....", "...kktttttttk...", "..kttthttttttk..", "..ktttttttthtk..",
              ".kttttttttttttk.", ".ktthtttthttttk.", ".kttttttttttttk.", "..ktttthttttttk.", "..kttttttttthk..", "...kktttttttk...",
              ".....kkkkkk.....", "................", "................", "................"}},
  {"egg", {"................", "......kkkk......", ".....kwwwwk.....", "....kwwwwwwk....", "...kwwwwwwwwk...", "...kwwwwwwwwk...",
           "..kwwwwyywwwwk..", "..kwwwyyyywwwk..", "..kwwwyyyywwwk..", "..kwwwwyywwwlk..", "...kwwwwwwwlk...", "....kllwwllk....",
           ".....kkkkkk.....", "................", "................", "................"}},
  {"bread", {"................", "................", "................", ".....kkkkkk.....", "...kktttttwkk...", "..ktttwttttttk..",
             ".ktttttttttttok.", ".ktottttttttook.", ".kootttttttoook.", "..kooooooooook..", "...kkkkkkkkkk...", "................",
             "................", "................", "................", "................"}},
  {"pizza", {"................", ".kkkkkkkkkkkkk..", ".khhhhhhhhhhhk..", "..kyyryyyyryk...", "..kyyyyyryyyk...", "...kyryyyyyk....",
             "...kyyyyryyk....", "....kyyyyyk.....", "....kyryyyk.....", ".....kyyyk......", ".....kyryk......", "......kyk.......",
             "......kk........", "................", "................", "................"}},
  {"sweet", {"................", "................", "................", "..k..........k..", ".kmk..kkkk..kmk.", ".kmmkkmmmmkkmmk.",
             ".kmmmkmwmmmkmmk.", ".kmmkkmmmmkkmmk.", ".kmk..kkkk..kmk.", "..k..........k..", "................", "................",
             "................", "................", "................", "................"}},
  {"bowl", {"................", "................", ".....k.k.k......", "....k.k.k.......", "................", "..kkkkkkkkkkkk..",
            ".kttttttttttttk.", ".kwwwwwwwwwwwwk.", ".krrrrrrrrrrrrk.", "..krrwrrrrrrrk..", "...krrrrrrrrk...", "....kkkkkkkk....",
            "................", "................", "................", "................"}},
  {"banana", {"................", "............kk..", "...........khk..", "..........kyk...", ".........kyyk...", "........kyyyk...",
              ".......kyyyk....", "......kyyyyk....", "....kkyyyyk.....", "..kkyyyyyk......", ".kyyyyyykk......", "..kkkkkk........",
              "................", "................", "................", "................"}},
  {"meat", {"................", "................", "..........kk....", ".........kwwk...", "....kkkkkkwwk...", "..kkrrrrrrkkk...",
            ".krrrrwrrrrrk...", ".krrrrrrrrrRk...", ".kRrrrrrrrRRk...", "..kRRRRRRRRk....", "...kkkkkkkk.....", "................",
            "................", "................", "................", "................"}},
  {"lunch", {"................", "................", "................", "..kkkkkkkkkkkk..", ".kbbbbbbbbbbbbk.", ".kkkkkkkkkkkkkk.",
             ".kwwkyyykggggwk.", ".kwwkyyykgggwwk.", ".kwwkyyykggggwk.", ".kkkkkkkkkkkkkk.", ".kbbbbbbbbbbbbk.", "..kkkkkkkkkkkk..",
             "................", "................", "................", "................"}},
  {"bottle", {"................", "......kkkk......", "......kRRk......", "......kllk......", "......kccx......", ".....kccck......",
              "....kcwcccck....", "....kccccccck...", "....kbbbbbbbk...", "....kbwwwwbbk...", "....kbbbbbbbk...", "....kccccccck...",
              "....kccccccck...", ".....kkkkkkk....", "................", "................"}},
  {"cup", {"................", "................", ".....k.k.k......", "....k.k.k.......", "................", "..kkkkkkkkkk....",
           "..kwwwwwwwwkkk..", "..kwhhhhhhwk.k..", "..kwwwwwwwwk.k..", "..kwwwwwwwwkkk..", "...kwwwwwwk.....", "....kkkkkk......",
           "................", "................", "................", "................"}},
  {"capsule", {"................", "................", "................", "........kkkk....", ".......krrrwk...", "......krrrrrrk..",
               ".....krrrrrrk...", "....kkkkkrrk....", "...kwwwwkkk.....", "..kwwwwwwk......", "..kwwwwwk.......", "...kkkkk........",
               "................", "................", "................", "................"}},
  {"packet", {"................", "................", "...kkkkkkkkkk...", "...kwkwkwkwkk...", "...kwwwwwwwwk...", "...kwrrrrrrwk...",
              "...kwrwwwwrwk...", "...kwrrrrrrwk...", "...kwwwwwwwwk...", "...kwwwwwwwwk...", "...kkwkwkwkwk...", "...kkkkkkkkkk...",
              "................", "................", "................", "................"}},
  {"herb", {"................", "......kk........", ".....kggk..kk...", "....kgGgk.kggk..", "....kgGgkkgGgk..", ".....kgGkgGgk...",
            ".kk...kgkGgk....", "kggk..kGgkk.....", "kgGgkkGk........", ".kgGgGk.........", "..kkGk..........", "....kGk.........",
            ".....kGk........", "......kk........", "................", "................"}},
  {"towel", {"................", "................", "..kkkkkkkkkkkk..", "..kcwcwcwcwcwk..", "..kccccccccccck.", "..kcbbbbbbbbbck.",
             "..kccccccccccck.", "..kcbbbbbbbbbck.", "..kccccccccccck.", "..kcwcwcwcwcwck.", "..kkkkkkkkkkkkk.", "................",
             "................", "................", "................", "................"}},
  {"bandage", {"................", "................", "..........kkk...", ".........kewek..", "........keeeek..", ".......kekeek...",
               "......keeekk....", ".....kekeek.....", "....keeeek......", "...keekek.......", "..keweek........", "..keeek.........",
               "...kkk..........", "................", "................", "................"}},
  {"horn", {"................", "................", "...........kk...", "..........kyyk..", "........kkyyyk..", "......kkyyyyk...",
            "....kkyyyyyk....", "..kkyyyyyyk.....", ".kwyyyyykk......", ".kYYYYkk........", "..kkkk..........", "................",
            "................", "................", "................", "................"}},
  {"bomb", {"............k...", "...........kyk..", "..........kok...", ".........khk....", "......kkkkk.....", "....kkddddkk....",
            "...kddwwddddk...", "..kddwddddddk...", "..kddddddddddk..", "..kddddddddddk..", "..kddddddddddk..", "...kddddddddk...",
            "....kkddddkk....", "......kkkk......", "................", "................"}},
  {"rocket", {"................", ".............kk.", "............krrk", "...........kwwrk", "..........kwwwk.", ".........kwwwk..",
              "........kwbwk...", ".......kwwwk....", "......kwwwk.....", ".....krrrk......", "....kyrkrk......", "...koyk.k.......",
              "..kyok..........", "..kkk...........", "................", "................"}},
  {"spray", {"................", "......kkk.......", ".....kdddk.k.k..", ".....kkkkk......", "....kgggggk.k...", "....kgwggggk....",
             "....kgwggggk....", "....kwwwwwwk....", "....kwGGGwwk....", "....kwwwwwwk....", "....kgggggggk...", "....kgggggggk...",
             ".....kkkkkkk....", "................", "................", "................"}},
  {"bug", {"................", "...k......k.....", "....k....k......", ".....kkkk.......", "....khhhhk......", "...khhhhhhk.....",
           "..kkhhwhhhkk....", ".k.khhhhhhk.k...", "...khhkkhhk.....", ".k.khhhhhhk.k...", "...khhhhhhk.....", "....khhhhk......",
           ".....kkkk.......", "................", "................", "................"}},
  {"snake", {"................", "................", "..........kkk...", ".........kgggk..", ".........kgwgkr.", "..........kggk..",
             "...kkkkk...kgk..", "..kgggggk..kgk..", ".kggkkkggkkggk..", ".kgk...kgggggk..", ".kggk...kkkkk...", "..kggkkkk.......",
             "...kggggk.......", "....kkkk........", "................", "................"}},
  {"sock", {"................", "....kkkkkk......", "....kwwwwk......", "....krrrrk......", "....kwwwwk......", "....kllllk......",
            "....kllllk......", "....kllllk......", "....klllllk.....", "...kllllllkk....", "..kllllllllk....", "..khlllllllk....",
            "...kkkkkkkk.....", "................", "................", "................"}},
  {"jar", {"................", "................", ".....kkkkkk.....", ".....kRRRRk.....", "....kkkkkkkk....", "...kyyyyyyyyk...",
           "...kywyyyyyyk...", "...kyyoooyyyk...", "...kyyoooyyyk...", "...kyyyyyyyyk...", "...kyyyyyyyyk...", "....kkkkkkkk....",
           "................", "................", "................", "................"}},
  {"key", {"................", "................", "....kkkk........", "...kyyyyk.......", "..kyykkyyk......", "..kyk..kyk......",
           "..kyykkyykkkkkkk", "...kyyyyyyyyyyyk", "....kkkkkkykkyk.", "..........kykyk.", "..........kk.k..", "................",
           "................", "................", "................", "................"}},
  {"letter", {"................", "................", "................", ".kkkkkkkkkkkkkk.", ".kwkwwwwwwwwkwk.", ".kwwkwwwwwwkwwk.",
              ".kwwwkwwwwkwwwk.", ".kwwwwkrrkwwwwk.", ".kwwwkwrrwkwwwk.", ".kwwkwwwwwwkwwk.", ".kwkwwwwwwwwkwk.", ".kkkkkkkkkkkkkk.",
              "................", "................", "................", "................"}},
  {"book", {"................", "................", "...kkkkkkkkkk...", "..kbbbbbbbbbbk..", "..kbbwwwwwwbbk..", "..kbbbbbbbbbbk..",
            "..kbbwwwwbbbbk..", "..kbbbbbbbbbbk..", "..kbbbbbbbbbbk..", "..kbbbbbbbbbbk..", "..kkwwwwwwwwwk..", "...kkkkkkkkkkk..",
            "................", "................", "................", "................"}},
  {"ticket", {"................", "................", "................", "..kkkkkkkkkkkk..", ".kooookooooooook", "kooowokowwwwwook",
              ".koooookoooooook", "kooowokowwwooook", ".kooookooooooook", "..kkkkkkkkkkkkk.", "................", "................",
              "................", "................", "................", "................"}},
  {"phone", {"................", "....kkkkkkkk....", "...kddddddddk...", "...kdccccccdk...", "...kdccccccdk...", "...kdddddddk....",
             "...kdwdwdwdk....", "...kdddddddk....", "...kdwdwdwdk....", "...kdddddddk....", "...kdwdwdwdk....", "...kdddddddk....",
             "....kkkkkkk.....", "................", "................", "................"}},
  {"gem", {"................", "................", "....kkkkkkkk....", "...kcwwccwwcck..", "..kccccccccccck.", ".kkkkkkkkkkkkkkk",
           "..kcwccccccbck..", "...kccccccbck...", "....kcccccbk....", ".....kccccck....", "......kcck......", ".......kk.......",
           "................", "................", "................", "................"}},
  {"eye", {"................", "................", "................", ".....kkkkkk.....", "...kkwwwwwwkk...", "..kwwwkkkkwwwk..",
           ".kwwwkbbbbkwwwk.", ".kwwkbbkkbbkwwk.", ".kwwkbbkkbbkwwk.", ".kwwwkbbwbkwwwk.", "..kwwwkkkkwwwk..", "...kkwwwwwwkk...",
           ".....kkkkkk.....", "................", "................", "................"}},
  {"stone", {"................", "................", ".....kkkkkk.....", "...kkpppppppk...", "..kppwwppppppk..", "..kpwppppppppk..",
             ".kpppppppppppk..", ".kppppbpppppppk.", ".kpppbpbppppppk.", ".kppppbpppppppk.", "..kpppppppppppk.", "...kkppppppkk...",
             ".....kkkkkk.....", "................", "................", "................"}},
  {"mouse", {"................", "................", "...kk...........", "..kmlk..........", "..klllkkkk......", "...kllllllkk....",
             "..kllkllllllk...", ".kwlllllllllk...", ".klllllllllllk..", "..kkllllllllk.kk", "....kkkkkkkk.k..", ".............k..",
             "................", "................", "................", "................"}},
  {"map", {"................", "................", ".kkkkkkkkkkkkkk.", ".keeeeeeeeeeeek.", ".keggeeeebbbeek.", ".keggeerreebbek.",
           ".keeeerrreeeeek.", ".kebbeeeeeggeek.", ".kebbeeeeegggek.", ".keeeeeeeeeeeek.", ".kkkkkkkkkkkkkk.", "................",
           "................", "................", "................", "................"}},
  {"money", {"................", "................", "................", ".kkkkkkkkkkkkkk.", ".kggggggggggggk.", ".kgwgggkkgggwgk.",
             ".kgggggkgkggggk.", ".kgggggkkgggggk.", ".kgwgggggkgggwk.", ".kggggggggggggk.", ".kkkkkkkkkkkkkk.", "..kGGGGGGGGGGk..",
             "...kkkkkkkkkk...", "................", "................", "................"}},
  {"card", {"................", "................", "................", ".kkkkkkkkkkkkkk.", ".kbbbbbbbbbbbbk.", ".kkkkkkkkkkkkkk.",
            ".kwwwwwwwwwwwwk.", ".kwyywwwwwwwwwk.", ".kwyywwddddwwwk.", ".kwwwwwwwwwwwwk.", ".kkkkkkkkkkkkkk.", "................",
            "................", "................", "................", "................"}},
  {"box", {"................", "................", "...kkkkkkkkkk...", "..knnnnnnnnnnk..", ".kkkkkkkkkkkkkk.", ".knnnnnnyynnnnk.",
           ".knnnnnnyynnnnk.", ".knhhhhhyyhhhhk.", ".knnnnnnnnnnnnk.", ".knnnnnnnnnnnnk.", ".kkkkkkkkkkkkkk.", "................",
           "................", "................", "................", "................"}},
  {"gear", {"................", "......kkkk......", "...kk.kssk.kk...", "..kssksssskssk..", "..kssssssssssk..", "...ksskkkkssk...",
            ".kkssk....kssk..", ".ksssk..r.ksssk.", ".ksssk.r..ksssk.", ".kkssk.r..kskk..", "...ksskkkkssk...", "..kssssssssssk..",
            "..ksskssssksk...", "...kk.kssk.kk...", "......kkkk......", "................"}},
  {"bear", {"................", "..kkk.....kkk...", ".knnnk...knnnk..", ".knhnkkkkknhnk..", "..knnnnnnnnnk...", "..knnwnnnwnnk...",
            "..knnnnnnnnnk...", "..knnntttnnnk...", "...knnthtnnk....", "....kkkkkkk.....", "...knnnnnnnk....", "..knnnnnnnnnk...",
            "..knnkkkkknnk...", "...kk.....kk....", "................", "................"}},
  {"badge", {"................", "......kkkk......", ".....kyyyyk.....", "....kyyyyyyk....", "...kyyrrrryyk...", "...kyyrwrryyk...",
             "...kyyrrrryyk...", "...kyyyyyyyyk...", "....kyyyyyyk....", "....kbk..kbk....", "...kbbk..kbbk...", "...kbk....kbk...",
             "...kk......kk...", "................", "................", "................"}},
  {"bike", {"................", "................", ".......kkk......", "......kdk.......", "...kkkkrrrrk....", "....k.kr..kk....",
            "..kkkk.k.kkkkk..", ".kd..kdkkd...dk.", "kd....dkd.....dk", "kd..k.dkd..k..dk", "kd....dkd.....dk", ".kd..kd..kd..dk.",
            "..kkkk....kkkk..", "................", "................", "................"}},
};

std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
bool has(const std::string& s, const char* k) { return s.find(k) != std::string::npos; }

const char* pick(const GameData& g, int id) {
  ItemInfo it = g.itemInfo(id);
  std::string n = lower(g.itemName(id));
  int t = it.type;
  if (t == 0x00) return "badge";
  if (t == 0x04) return "bear";
  if (t == 0x08) return "gear";
  if (t == 0x10) return has(n, "pan") ? "pan" : has(n, "sword") ? "sword" : "bat";
  if (t == 0x11) return has(n, "yo-yo") ? "yoyo" : has(n, "sling") ? "sling" : "gun";
  if (t == 0x14) return "pendant";
  if (t == 0x18) return "bracelet";
  if (t == 0x1c) return has(n, "ribbon") ? "ribbon" : has(n, "coin") ? "coin" : has(n, "diadem") ? "crown" : "cap";
  if (t == 0x20 || t == 0x2c) {
    if (has(n, "burger")) return "burger";
    if (has(n, "cookie") || has(n, "croquette")) return "cookie";
    if (has(n, "egg")) return "egg";
    if (has(n, "pizza")) return "pizza";
    if (has(n, "banana")) return "banana";
    if (has(n, "jerky") || has(n, "kabob")) return "meat";
    if (has(n, "noodle") || has(n, "gruel") || has(n, "pasta") || has(n, "yogurt")) return "bowl";
    if (has(n, "roll") || has(n, "croissant") || has(n, "sandwich") || has(n, "fries")) return "bread";
    if (has(n, "candy") || has(n, "caramel") || has(n, "tart") || has(n, "pudding") || has(n, "jelly") ||
        has(n, "gelato") || has(n, "popsicle") || has(n, "truffle") || has(n, "calorie") || has(n, "bar")) return "sweet";
    return "lunch";
  }
  if (t == 0x24) return has(n, "capsule") ? "capsule" : (has(n, "coffee") || has(n, "soup") || has(n, "tea")) ? "cup" : "bottle";
  if (t == 0x28) return has(n, "jar") || has(n, "tin") || has(n, "carton") ? "jar" : has(n, "parsley") ? "herb" : "packet";
  if (t == 0x30) {
    if (has(n, "towel")) return "towel";
    if (has(n, "herb")) return "herb";
    if (has(n, "horn")) return "horn";
    if (has(n, "aid")) return "bandage";
    if (has(n, "noodle")) return "bowl";
    return "ruler";
  }
  if (t == 0x34 || t == 0x35) {
    if (has(n, "bomb")) return "bomb";
    if (has(n, "rocket") || has(n, "bazooka")) return "rocket";
    if (has(n, "spray") || has(n, "shower") || has(n, "promoter")) return "spray";
    if (has(n, "beetle")) return "bug";
    if (has(n, "snake") || has(n, "viper")) return "snake";
    if (has(n, "sock")) return "sock";
    if (has(n, "honey") || has(n, "dragonite")) return "jar";
    if (has(n, "pill")) return "capsule";
    return "gear";
  }
  if (has(n, "key")) return "key";
  if (has(n, "letter") || has(n, "postcard") || has(n, "paper")) return "letter";
  if (has(n, "book")) return "book";
  if (has(n, "ticket") || has(n, "pass")) return "ticket";
  if (has(n, "phone")) return "phone";
  if (has(n, "diamond") || has(n, "ruby")) return "gem";
  if (has(n, "eye")) return "eye";
  if (has(n, "stone") || has(n, "meteo")) return "stone";
  if (has(n, "mouse")) return "mouse";
  if (has(n, "map")) return "map";
  if (has(n, "bills")) return "money";
  if (has(n, "card")) return "card";
  if (has(n, "bicycle")) return "bike";
  if (has(n, "banana")) return "banana";
  if (has(n, "eraser") || has(n, "machine")) return "gear";
  return "box";
}

Image build(const Art& a) {
  Image im;
  im.w = 16; im.h = 16; im.px.assign(256, 0);
  for (int y = 0; y < 16; y++) {
    const char* row = a.rows[y];
    for (int x = 0; x < 16 && row[x]; x++) {
      uint32_t c = palette(row[x]);
      if (c || row[x] == 'k') im.px[y * 16 + x] = 0x01000000 | c;
    }
  }
  return im;
}

}  // namespace

const Image& itemIcon(const GameData& g, int itemId) {
  static std::map<std::string, Image> cache;
  std::string name = pick(g, itemId);
  auto it = cache.find(name);
  if (it != cache.end()) return it->second;
  const Art* found = nullptr;
  for (auto& a : kArt) if (name == a.name) found = &a;
  if (!found) for (auto& a : kArt) if (std::string(a.name) == "box") found = &a;
  return cache.emplace(name, build(*found)).first->second;
}

}  // namespace ebt
