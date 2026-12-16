#pragma once
// Shared avatar dressing for both renderers (VicCpp + old painter):
// outfit details (inner shirt / tie / hoodie pocket / stripes / belt / shoes),
// hair styles, and worn accessories (cat ears, top hat, glasses, sunglasses,
// mustache, earpiece, badge, stethoscope, hard hat, cap, scarf, backpack).
// `part(dx, y, dz, w, h, d, colour)` draws one box in actor-local space
// (y = bottom height, front is -z), exactly like each renderer's part lambda.
#include "core.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace viclite {

inline std::string lowerOf(std::string s) {
  for (auto& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
// Accessory kind: explicit "kind" wins, else infer from slot/name.
inline std::string accessoryKind(const Value& a) {
  std::string k = lowerOf(a.at("kind").s());
  if (!k.empty()) return k;
  std::string n = lowerOf(a.at("name").s()), slot = lowerOf(a.at("slot").s());
  auto has = [&](const char* w) { return n.find(w) != std::string::npos; };
  if (has("cat") && has("ear")) return "cat_ears";
  if (has("sunglasses") || has("shades")) return "sunglasses";
  if (has("glasses")) return "glasses";
  if (has("top hat")) return "top_hat";
  if (has("hard hat")) return "hard_hat";
  if (has("mustache") || has("moustache")) return "mustache";
  if (has("earpiece")) return "earpiece";
  if (has("stethoscope")) return "stethoscope";
  if (has("badge")) return "badge";
  if (has("scarf")) return "scarf";
  if (has("backpack")) return "backpack";
  if (slot == "hair" || has("hair")) return "hair";
  if (slot == "hat") return "hat";
  return "hat";
}

// skipIds: accessory asset ids already drawn as REAL meshes (VicCpp) —
// their shaped-box stand-ins are skipped. skipHairStyle: real hair mesh on.
template <typename Part>
inline void dressAvatar(Part&& part, const Value& ch, double sitDrop, bool textured = false,
                        const std::vector<long long>* skipIds = nullptr,
                        bool skipHairStyle = false) {
  const Value& top = ch.at("outfit").at("top");
  const Value& bottom = ch.at("outfit").at("bottom");
  std::string style = lowerOf(top.at("style").s());
  RGB torso = hexcol(ch.at("torso").s("#888888"));
  double chestY = 1.0 - sitDrop;  // R6 torso bottom (2x2x1), front z=-0.25
  // --- outfit front details (skipped when real shirt texture is on) ---
  RGB skinC = hexcol(ch.at("skin").s("#f5cd30"));
  if (!textured) {
  if (top.has("inner"))  // shirt V under a suit/coat
    part(0, chestY + 0.28, -0.245, 0.34, 0.62, 0.05, hexcol(top.at("inner").s("#ffffff")));
  if (top.has("tie")) {
    part(0, chestY + 0.78, -0.26, 0.13, 0.13, 0.05, hexcol(top.at("tie").s("#b3261e")));
    part(0, chestY + 0.22, -0.26, 0.11, 0.56, 0.05, hexcol(top.at("tie").s("#b3261e")));
  }
  if (style == "hoodie") {
    part(0, chestY + 0.06, -0.25, 0.52, 0.26, 0.06, shade(torso, 0.82));  // pocket
    RGB trim = hexcol(top.at("trim").s("#ffffff"));
    part(-0.09, chestY + 0.58, -0.26, 0.045, 0.3, 0.04, trim);  // drawstrings
    part(0.09, chestY + 0.58, -0.26, 0.045, 0.3, 0.04, trim);
    part(0, chestY + 0.86, 0.16, 0.8, 0.22, 0.3, shade(torso, 0.85));  // hood behind neck
  }
  if (style == "stripes") {
    RGB trim = hexcol(top.at("trim").s("#ffffff"));
    part(0, chestY + 0.55, -0.24, 0.94, 0.13, 0.05, trim);
    part(0, chestY + 0.2, -0.24, 0.94, 0.13, 0.05, trim);
  }
  if (style == "sweater" || style == "tee")
    part(0, chestY + 0.8, -0.24, 0.94, 0.1, 0.05, shade(torso, 0.8));  // collar band
  if (style == "plaid") { RGB tr=hexcol(top.at("trim").s("#111111"));
    for(double dx=-0.3;dx<=0.31;dx+=0.3) part(dx,chestY+0.05,-0.24,0.07,0.85,0.05,tr);
    for(double dy=0.15;dy<0.9;dy+=0.28) part(0,chestY+dy,-0.245,0.94,0.06,0.05,tr); }
  if (style == "floral") { RGB tr=hexcol(top.at("trim").s("#7c9cc4"));
    for(double dx=-0.32;dx<=0.33;dx+=0.22) for(double dy=0.15;dy<0.85;dy+=0.24)
      part(dx,chestY+dy,-0.24,0.09,0.09,0.04,tr); }
  if (style == "astronaut") { part(-0.28,chestY+0.62,-0.25,0.24,0.16,0.04,hexcol("#2563eb"));
    part(-0.28,chestY+0.62,-0.27,0.24,0.05,0.02,hexcol("#dc2626"));
    part(0.26,chestY+0.6,-0.25,0.18,0.18,0.04,hexcol("#1e3a8a"));
    part(0,chestY+0.25,-0.25,0.5,0.3,0.04,hexcol("#e5e7eb"));
    part(-0.12,chestY+0.32,-0.27,0.1,0.1,0.03,hexcol("#dc2626"));
    part(0.12,chestY+0.32,-0.27,0.1,0.1,0.03,hexcol("#2563eb")); }
  if (style == "santa" || style == "elf") { RGB tr=hexcol(top.at("trim").s("#ffffff"));
    part(0,chestY+0.05,-0.25,0.18,0.85,0.05,tr);
    part(0,chestY+0.02,0,0.96,0.16,0.49,hexcol("#111111"));
    part(0,chestY+0.04,-0.26,0.24,0.14,0.04,hexcol("#e3b341")); }
  if (style == "chef") { RGB tr=hexcol(top.at("trim").s("#111111"));
    for(double dy=0.15;dy<0.85;dy+=0.2){ part(-0.14,chestY+dy,-0.25,0.07,0.07,0.04,tr);
      part(0.14,chestY+dy,-0.25,0.07,0.07,0.04,tr);} }
  if (style == "crop") part(0,chestY+0.02,-0.2,0.9,0.24,0.4,skinC);
  if (style == "coat") part(0,chestY+0.05,-0.24,0.08,0.85,0.05,shade(torso,0.75));
  }
  std::string bstyle = lowerOf(bottom.at("style").s());
  if ((bstyle=="shorts"||bstyle=="skirt") && sitDrop<0.3) {
    part(-0.25,0.02,0,0.48,0.45,0.48,skinC); part(0.25,0.02,0,0.48,0.45,0.48,skinC); }
  if (bstyle=="skirt") part(0,0.55-sitDrop,0,1.06,0.45,0.6,hexcol(ch.at("legs").s("#444444")));
  // --- shoes ---
  RGB shoes = hexcol(bottom.at("shoes").s("#222222"));
  if (!textured && sitDrop < 0.3) {
    part(-0.25, 0, -0.06, 0.48, 0.13, 0.56, shoes);
    part(0.25, 0, -0.06, 0.48, 0.13, 0.56, shoes);
  }
  // --- hair style (base slab is drawn by the renderer) ---
  if (!skipHairStyle) {
  RGB hair = hexcol(ch.at("hair").s("#333333"));
  std::string hs = lowerOf(ch.at("hair_style").s());
  double headTop = 2.55 - sitDrop;
  if (hs == "bun") {
    part(0, headTop + 0.02, 0.22, 0.34, 0.3, 0.34, hair);
    part(-0.34, 2.13 - sitDrop, 0, 0.1, 0.55, 0.6, hair);
    part(0.34, 2.13 - sitDrop, 0, 0.1, 0.55, 0.6, hair);
  } else if (hs == "ponytail") {
    part(0, 1.93 - sitDrop, 0.42, 0.26, 0.85, 0.22, hair);
    part(-0.34, 2.18 - sitDrop, 0, 0.1, 0.45, 0.6, hair);
    part(0.34, 2.18 - sitDrop, 0, 0.1, 0.45, 0.6, hair);
  } else if (hs == "afro" || hs == "curly") {
    part(0, headTop - 0.02, 0, 0.92, 0.34, 0.82, hair);
    part(-0.36, 2.23 - sitDrop, 0, 0.16, 0.5, 0.7, hair);
    part(0.36, 2.23 - sitDrop, 0, 0.16, 0.5, 0.7, hair);
  } else if (hs == "messy" || hs == "slick" || hs == "short") {
    part(0, headTop - 0.12, -0.28, 0.6, 0.16, 0.1, hair);  // fringe
    if (hs == "messy") {
      part(-0.24, headTop + 0.06, 0, 0.16, 0.18, 0.3, hair);
      part(0.18, headTop + 0.1, -0.05, 0.14, 0.22, 0.28, hair);
    }
  } else if (hs == "space_buns") {
    part(-0.36, headTop - 0.05, 0, 0.34, 0.34, 0.36, hair);
    part(0.36, headTop - 0.05, 0, 0.34, 0.34, 0.36, hair);
    part(-0.35, 2.13 - sitDrop, 0, 0.12, 0.5, 0.62, hair);
    part(0.35, 2.13 - sitDrop, 0, 0.12, 0.5, 0.62, hair);
  } else if (hs == "braids") {
    part(-0.37, 1.53 - sitDrop, -0.18, 0.16, 1.05, 0.18, hair);
    part(0.37, 1.53 - sitDrop, -0.18, 0.16, 1.05, 0.18, hair);
  } else if (hs == "bob") {
    part(-0.35, 1.9 - sitDrop, 0, 0.14, 0.72, 0.64, hair);
    part(0.35, 1.9 - sitDrop, 0, 0.14, 0.72, 0.64, hair);
    part(0, headTop - 0.14, -0.3, 0.74, 0.14, 0.1, hair);
  } else if (hs == "spiky") {
    for (double dx = -0.28; dx <= 0.29; dx += 0.19)
      part(dx, headTop + 0.02, 0, 0.14, 0.3, 0.34, hair);
  } else if (hs == "long_beard") {
    part(-0.35, 1.68 - sitDrop, 0.05, 0.14, 1.05, 0.62, hair);
    part(0.35, 1.68 - sitDrop, 0.05, 0.14, 1.05, 0.62, hair);
  } else if (hs == "cat_ears_hair") {
    part(-0.27, headTop - 0.02, 0, 0.18, 0.32, 0.1, hair);
    part(0.27, headTop - 0.02, 0, 0.18, 0.32, 0.1, hair);
    part(-0.35, 2.03 - sitDrop, 0, 0.12, 0.62, 0.62, hair);
    part(0.35, 2.03 - sitDrop, 0, 0.12, 0.62, 0.62, hair);
  } else if (hs == "long") {
    part(-0.35, 1.73 - sitDrop, 0.05, 0.14, 1.0, 0.62, hair);
    part(0.35, 1.73 - sitDrop, 0.05, 0.14, 1.0, 0.62, hair);
  }
  }  // end hair style
  // --- worn accessories ---
  for (const Value& a : ch.at("accessories").arr) {
    if (skipIds && a.has("asset_id")) {
      long long aid = llround(a.at("asset_id").n());
      bool skip = false;
      for (long long id : *skipIds) if (id == aid) skip = true;
      if (skip) continue;
    }
    std::string kind = accessoryKind(a);
    RGB col = hexcol(a.at("color").s(kind == "hair" ? ch.at("hair").s("#333333") : "#222222"));
    double hy = 1.98 - sitDrop;  // R6 head bottom (model head 1.95..2.55), front z=-0.30
    if (kind == "cat_ears") {
      part(-0.27, hy + 0.62, 0, 0.2, 0.3, 0.1, col);
      part(0.27, hy + 0.62, 0, 0.2, 0.3, 0.1, col);
      part(-0.27, hy + 0.68, -0.06, 0.1, 0.16, 0.04, hexcol("#f9a8d4"));
      part(0.27, hy + 0.68, -0.06, 0.1, 0.16, 0.04, hexcol("#f9a8d4"));
    } else if (kind == "top_hat") {
      part(0, hy + 0.56, 0, 0.86, 0.06, 0.86, col);
      part(0, hy + 0.61, 0, 0.54, 0.46, 0.54, col);
      part(0, hy + 0.61, 0, 0.58, 0.1, 0.58, hexcol("#e3b341"));
    } else if (kind == "hard_hat") {
      part(0, hy + 0.52, 0, 0.86, 0.16, 0.8, col);
      part(0, hy + 0.66, 0, 0.5, 0.14, 0.7, col);
      part(0, hy + 0.5, -0.42, 0.8, 0.05, 0.18, col);
    } else if (kind == "hat" || kind == "cap") {
      part(0, hy + 0.54, 0, 0.8, 0.2, 0.72, col);
      part(0, hy + 0.52, -0.48, 0.66, 0.05, 0.3, col);
    } else if (kind == "glasses") {
      part(-0.15, hy + 0.28, -0.32, 0.22, 0.18, 0.04, col);
      part(0.15, hy + 0.28, -0.32, 0.22, 0.18, 0.04, col);
      part(-0.15, hy + 0.32, -0.345, 0.15, 0.11, 0.02, hexcol("#bde0fe"));
      part(0.15, hy + 0.32, -0.345, 0.15, 0.11, 0.02, hexcol("#bde0fe"));
      part(0, hy + 0.36, -0.34, 0.12, 0.04, 0.04, col);
    } else if (kind == "sunglasses") {
      part(0, hy + 0.28, -0.34, 0.74, 0.2, 0.05, col);
      part(-0.18, hy + 0.31, -0.37, 0.24, 0.12, 0.02, hexcol("#1f2937"));
      part(0.18, hy + 0.31, -0.37, 0.24, 0.12, 0.02, hexcol("#1f2937"));
    } else if (kind == "mustache") {
      part(-0.13, hy + 0.1, -0.34, 0.24, 0.09, 0.05, col);
      part(0.13, hy + 0.1, -0.34, 0.24, 0.09, 0.05, col);
    } else if (kind == "earpiece") {
      part(0.35, hy + 0.3, 0, 0.1, 0.18, 0.16, col);
      part(0.36, hy - 0.25, 0.1, 0.04, 0.55, 0.04, col);  // wire
    } else if (kind == "badge") {
      part(-0.28, chestY + 0.55, -0.26, 0.16, 0.2, 0.04, col);
    } else if (kind == "stethoscope") {
      part(-0.2, chestY + 0.45, -0.26, 0.05, 0.42, 0.04, col);
      part(0.2, chestY + 0.45, -0.26, 0.05, 0.42, 0.04, col);
      part(0, chestY + 0.42, -0.26, 0.45, 0.05, 0.04, col);
      part(0.2, chestY + 0.28, -0.27, 0.14, 0.14, 0.05, hexcol("#94a3b8"));
    } else if (kind == "scarf") {
      part(0, hy - 0.12, 0, 0.8, 0.18, 0.66, col);
      part(0.22, chestY + 0.25, -0.26, 0.2, 0.5, 0.05, col);
    } else if (kind == "backpack") {
      part(0, chestY + 0.15, 0.42, 0.7, 0.8, 0.34, col);
    } else if (kind == "chef_hat") {
      part(0, hy + 0.55, 0, 0.78, 0.22, 0.72, col);
      part(0, hy + 0.75, 0, 0.92, 0.34, 0.82, col);
    } else if (kind == "elf_hat" || kind == "santa_hat") {
      part(0, hy + 0.54, 0, 0.84, 0.16, 0.76, kind=="santa_hat"?hexcol("#ffffff"):col);
      part(-0.08, hy + 0.68, 0, 0.66, 0.34, 0.62, col);
      part(0.22, hy + 0.95, 0, 0.4, 0.28, 0.44, col);
      part(0.48, hy + 0.88, 0, 0.2, 0.2, 0.24, hexcol("#ffffff"));
    } else if (kind == "rain_hat") {
      part(0, hy + 0.52, 0, 1.05, 0.08, 1.0, col);
      part(0, hy + 0.58, 0, 0.72, 0.26, 0.66, col);
    } else if (kind == "beanie") {
      part(0, hy + 0.5, 0, 0.82, 0.34, 0.74, col);
      part(-0.3, hy + 0.82, 0, 0.18, 0.2, 0.1, col);
      part(0.3, hy + 0.82, 0, 0.18, 0.2, 0.1, col);
      part(0, hy + 0.5, -0.38, 0.82, 0.12, 0.06, hexcol("#f8fafc"));
    } else if (kind == "helmet") {
      part(0, hy + 0.08, 0.1, 0.72, 0.72, 0.66, col);
      part(0, hy + 0.78, 0.06, 0.6, 0.22, 0.6, col);
      part(0, hy + 0.86, 0.06, 0.05, 0.55, 0.05, hexcol("#111111"));
      part(0, hy + 0.12, -0.38, 0.56, 0.42, 0.05, skinC);  // visor face
    } else if (kind == "beard") {
      part(0, hy - 0.42, -0.3, 0.58, 0.5, 0.14, col);
      part(-0.3, hy - 0.05, -0.22, 0.14, 0.55, 0.3, col);
      part(0.3, hy - 0.05, -0.22, 0.14, 0.55, 0.3, col);
    } else if (kind == "braids") {
      part(-0.37, hy - 0.55, -0.18, 0.16, 1.0, 0.18, hexcol(ch.at("hair").s("#b91c1c")));
      part(0.37, hy - 0.55, -0.18, 0.16, 1.0, 0.18, hexcol(ch.at("hair").s("#b91c1c")));
    } else if (kind == "mail_bag") {
      part(0.28, chestY + 0.08, -0.32, 0.52, 0.44, 0.16, col);
      part(-0.1, chestY + 0.45, -0.28, 0.08, 0.45, 0.05, hexcol("#94a3b8"));
      part(0.28, chestY + 0.38, -0.42, 0.52, 0.1, 0.04, hexcol("#cbd5e1"));
    } else if (kind == "sunglasses_head") {
      part(0, hy + 0.62, -0.3, 0.72, 0.14, 0.06, col);
    } else if (kind == "hair") {
      std::string n = lowerOf(a.at("name").s());
      if (n.find("bun") != std::string::npos) part(0, hy + 0.66, 0.2, 0.36, 0.3, 0.36, col);
      if (n.find("ponytail") != std::string::npos) part(0, hy - 0.15, 0.44, 0.26, 0.9, 0.22, col);
      if (n.find("afro") != std::string::npos || n.find("curly") != std::string::npos)
        part(0, hy + 0.56, 0, 0.94, 0.36, 0.84, col);
    }
  }
}
}  // namespace viclite
