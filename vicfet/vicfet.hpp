#pragma once
// vicfet — fetching system for Vic Engine Lite (NO API key needed).
// AI can fetch Roblox catalog/marketplace items, build sets, and make
// effects (fireball, portal, lightning...) using only PUBLIC Roblox
// endpoints: catalog search, economy details, thumbnails. Downloaded
// metadata + thumbnails cache in library/vicfet/ for reuse. Anything
// that needs a key (raw mesh delivery) falls back to a procedural
// prop/effect spec the renderer draws natively.
#include <string>
#include <vector>
namespace viclite::vicfet {
struct Item {
  std::string id;        // asset id as string (ids exceed double precision)
  std::string name, description, creator, thumbnail;
  long long assetType = 0;
  bool cached = false;
};
std::vector<Item> search(const std::string& keyword, int limit = 10);
Item fetchItem(const std::string& idOrKeyword);  // id, or first search hit
int searchCmd(const std::string& keyword, int limit);
int fetchCmd(const std::string& idOrKeyword);    // -> library/vicfet/<id>.json + thumb
int effectCmd(const std::string& name);          // fireball/portal/... -> library/effects/
int setCmd(const std::string& name, const std::string& keyword);  // set from fetched items
int listCmd();                                   // cached library
}  // namespace viclite::vicfet
