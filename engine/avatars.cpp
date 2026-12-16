// Vic Engine Lite — avatars (C++17).
// Core cast from characters/core-cast.json, enriched with real Roblox data:
//  * public catalog API  (economy.roblox.com)  — worn item names/types
//  * public avatar API   (avatar.roblox.com)   — roblox_user body colours/worn
//  * Open Cloud          (apis.roblox.com asset-delivery, legacy-asset:manage)
//    — downloads each worn item into library/assets/<id>.bin (git-ignored).
// The Open Cloud key is read from the environment or keys.env and is only ever
// fed to curl over a pipe (config on stdin): never in argv, files, or logs.
// Temporary download URLs are likewise never printed or stored.
#include "avatars.hpp"
#include "renderer.hpp"
#include "viccpp.hpp"
#include <algorithm>
#include <cctype>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace viclite {
namespace {

// ---------- small helpers ----------
std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace((unsigned char)s[a])) a++;
  while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
  std::string o = s.substr(a, b - a);
  if (o.size() >= 2 && (o.front() == '"' || o.front() == '\'') && o.back() == o.front())
    o = o.substr(1, o.size() - 2);
  return o;
}
std::string lowerStr(std::string s) {
  for (auto& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
Value strVal(const std::string& s) { Value v; v.type = Value::Str; v.str = s; return v; }
Value numVal(double n) { Value v; v.type = Value::Num; v.num = n; return v; }
Value boolVal(bool b) { Value v; v.type = Value::Bool; v.b = b; return v; }
Value objVal() { Value v; v.type = Value::Obj; return v; }
Value arrVal() { Value v; v.type = Value::Arr; return v; }

// Run curl with a config fed on stdin (secrets/URLs never touch argv).
// Returns stdout; exit code via `code` when given.
// Escape a value for a curl -K config line: quotes/backslash/newlines in a
// URL, path or key must not inject extra config options.
std::string cfgEsc(const std::string& v) {
  std::string o;
  for (char c : v) {
    if (c == '"' || c == '\\') o += '\\';
    if (c == '\n' || c == '\r') continue;
    o += c;
  }
  return o;
}
std::string curlConfig(const std::string& config, int* code = nullptr) {
  std::signal(SIGPIPE, SIG_IGN);  // curl missing/dying must not kill us
  int inPipe[2], outPipe[2];
  if (pipe(inPipe) || pipe(outPipe)) return "";
  pid_t pid = fork();
  if (pid < 0) {
    close(inPipe[0]); close(inPipe[1]); close(outPipe[0]); close(outPipe[1]);
    if (code) *code = -1;
    return "";
  }
  if (pid == 0) {
    dup2(inPipe[0], 0);
    dup2(outPipe[1], 1);
    close(inPipe[0]); close(inPipe[1]); close(outPipe[0]); close(outPipe[1]);
    execlp("curl", "curl", "-s", "-K", "-", (char*)nullptr);
    _exit(127);
  }
  close(inPipe[0]); close(outPipe[1]);
  // Config is small; write then read (curl consumes config before responding).
  const char* p = config.data();
  size_t left = config.size();
  while (left) { ssize_t n = write(inPipe[1], p, left); if (n <= 0) break; p += n; left -= (size_t)n; }
  close(inPipe[1]);
  std::string out;
  char buf[8192];
  ssize_t n;
  while ((n = read(outPipe[0], buf, sizeof buf)) > 0) out.append(buf, (size_t)n);
  close(outPipe[0]);
  int status = 0;
  waitpid(pid, &status, 0);
  if (code) *code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return out;
}
std::string httpGet(const std::string& url) {
  return curlConfig("url = \"" + cfgEsc(url) + "\"\nmax-time = 25\nuser-agent = \"vic-engine-lite\"\n");
}
std::string httpPostJson(const std::string& url, const std::string& body) {
  return curlConfig("url = \"" + cfgEsc(url) + "\"\nmax-time = 25\nuser-agent = \"vic-engine-lite\"\n"
                    "header = \"Content-Type: application/json\"\ndata = \"" + cfgEsc(body) + "\"\n");
}

// ---------- Open Cloud key (never printed) ----------
std::string openCloudKey(std::string* source = nullptr) {
  for (const char* name : {"ROBLOX_API_KEY", "ROBLOX_OPEN_CLOUD_API_KEY", "ROBLOX_OPEN_CLOUD_KEY"}) {
    const char* v = std::getenv(name);
    if (v && !trim(v).empty()) { if (source) *source = "environment"; return trim(v); }
  }
  std::vector<fs::path> paths;
  if (const char* p = std::getenv("VIC_KEYS_ENV")) paths.push_back(p);
  paths.push_back(rootDir() / "keys.env");
  paths.push_back(rootDir() / "../vic-engine/keys.env");
  for (auto& path : paths) {
    std::ifstream f(path);
    if (!f) continue;
    std::string line;
    while (std::getline(f, line)) {
      std::string t = trim(line);
      if (t.empty() || t[0] == '#') continue;
      auto eq = t.find('=');
      if (eq == std::string::npos) continue;
      std::string k = trim(t.substr(0, eq));
      if (k == "ROBLOX_API_KEY" || k == "ROBLOX_OPEN_CLOUD_API_KEY" ||
          k == "ROBLOX_OPEN_CLOUD_KEY") {
        std::string v = trim(t.substr(eq + 1));
        if (!v.empty()) { if (source) *source = "keys.env"; return v; }
      }
    }
  }
  return "";
}

// Ask Open Cloud for an asset's temporary location and download it to cache.
// Returns bytes cached (0 = failed). Key + URL stay inside curl configs.
long long openCloudDownload(const std::string& key, long long assetId, const fs::path& dest) {
  std::string resp = curlConfig(
      "url = \"https://apis.roblox.com/asset-delivery-api/v1/assetId/" +
      std::to_string(assetId) + "\"\nmax-time = 30\nuser-agent = \"vic-engine-lite\"\n"
      "header = \"Accept: application/json\"\nheader = \"x-api-key: " + cfgEsc(key) + "\"\n");
  if (resp.empty()) return 0;
  Value v;
  try { v = vjson::parse(resp); } catch (...) { return 0; }
  std::string loc = v.at("location").s();
  if (loc.empty() && !v.at("locations").arr.empty())
    loc = v.at("locations").arr[0].at("location").s();
  if (loc.empty()) return 0;
  std::string esc = cfgEsc(loc);
  fs::create_directories(dest.parent_path());
  fs::path tmp = dest.string() + ".tmp";
  int code = -1;
  curlConfig("url = \"" + esc + "\"\nmax-time = 60\noutput = \"" + cfgEsc(tmp.string()) + "\"\n", &code);
  std::error_code ec;
  auto size = fs::file_size(tmp, ec);
  if (code != 0 || ec || size == 0) { fs::remove(tmp, ec); return 0; }
  fs::rename(tmp, dest, ec);
  if (ec) { fs::remove(tmp, ec); return 0; }
  return (long long)size;
}

// ---------- public Roblox APIs ----------
struct AssetMeta { std::string name; long long typeId = 0; bool ok = false; };
AssetMeta assetMeta(long long id) {
  std::string resp = httpGet("https://economy.roblox.com/v2/assets/" +
                             std::to_string(id) + "/details");
  if (resp.empty()) return {};
  try {
    Value v = vjson::parse(resp);
    if (!v.has("Name")) return {};
    return {v.at("Name").s(), (long long)v.at("AssetTypeId").n(), true};
  } catch (...) { return {}; }
}
std::string slotForType(long long tid) {
  switch (tid) {
    case 8: return "hat"; case 11: return "shirt"; case 12: return "pants";
    case 18: return "face"; case 41: return "hair"; case 42: return "face_accessory";
    case 43: return "neck"; case 44: return "shoulder"; case 45: return "front";
    case 46: return "back"; case 47: return "waist";
    default: return "accessory";
  }
}
std::string kindFor(const std::string& name, const std::string& slot) {
  std::string n = lowerStr(name);
  auto has = [&](const char* w) { return n.find(w) != std::string::npos; };
  if (has("cat") && has("ear")) return "cat_ears";
  if (has("sunglasses") || has("shades")) return "sunglasses";
  if (has("glasses")) return "glasses";
  if (has("top hat")) return "top_hat";
  if (has("hard hat")) return "hard_hat";
  if (has("mustache") || has("moustache")) return "mustache";
  if (has("earpiece")) return "earpiece";
  if (has("scarf")) return "scarf";
  if (has("backpack")) return "backpack";
  if (slot == "hair" || has("hair")) return "hair";
  return "hat";
}

// Fetch a Roblox user's avatar (public): body colours + worn assets.
bool fetchAvatar(const std::string& username, Value& avatar, std::string& realName,
                 long long& userId) {
  std::string resp = httpPostJson(
      "https://users.roblox.com/v1/usernames/users",
      "{\"usernames\":[\"" + vjson::esc(username) + "\"],\"excludeBannedUsers\":true}");
  if (resp.empty()) return false;
  try {
    Value v = vjson::parse(resp);
    if (v.at("data").arr.empty()) return false;
    userId = (long long)v.at("data").arr[0].at("id").n();
    realName = v.at("data").arr[0].at("name").s(username);
  } catch (...) { return false; }
  std::string av = httpGet("https://avatar.roblox.com/v2/avatar/users/" +
                           std::to_string(userId) + "/avatar");
  if (av.empty()) return false;
  try { avatar = vjson::parse(av); } catch (...) { return false; }
  return avatar.has("bodyColor3s") || avatar.has("assets");
}
std::string color3(const Value& avatar, const char* key, const std::string& dflt) {
  std::string c = avatar.at("bodyColor3s").at(key).s();
  if (c.empty()) return dflt;
  if (c[0] != '#') c = "#" + c;
  return lowerStr(c);
}

// ---------- PNG writing via ffmpeg (already a render dependency) ----------
bool writePng(const std::string& path, int w, int h, const std::vector<unsigned char>& rgb) {
  fs::path parent = fs::path(path).parent_path();
  if (!parent.empty()) fs::create_directories(parent);
  std::string quoted = "'";
  for (char c : path) { if (c == '\'') quoted += "'\\''"; else quoted += c; }
  quoted += "'";
  std::string cmd = "ffmpeg -y -f rawvideo -pix_fmt rgb24 -s " + std::to_string(w) + "x" +
                    std::to_string(h) + " -i - -frames:v 1 " + quoted + " 2>/dev/null";
  FILE* ff = popen(cmd.c_str(), "w");
  if (!ff) return false;
  fwrite(rgb.data(), 1, rgb.size(), ff);
  return pclose(ff) == 0 && fs::exists(path);
}

const std::vector<std::string>& coreNames() {
  static const std::vector<std::string> names = {
      "grandma","gary","fogg","doctor_suit","doctor","dex","dad_rain","dad","ben",
      "milo","mia","mayor","lunchlady","lily","kai","jax","ivy","holly",
      "rosa","remy","red","principal","pizza_guy","pip","nora","mrsclaus","mom",
      "zoe","theo","tess","teacher","skye","santa","vic","secret_agent"};
  return names;
}

}  // namespace

int avatarsCmd(bool offline, bool download, const std::string& sheetOut) {
  fs::path corePath = rootDir() / "characters/core-cast.json";
  if (!fs::exists(corePath)) {
    std::cerr << "missing characters/core-cast.json\n";
    return 1;
  }
  Value core = vjson::parse(readFile(corePath.string()));
  std::string keySource;
  std::string key = offline ? "" : openCloudKey(&keySource);
  if (!offline && key.empty())
    std::cout << "ℹ️ No Open Cloud key connected (env/keys.env) — using public "
                 "catalog/avatar data only, items not downloaded.\n";
  if (!key.empty())
    std::cout << "🔑 Open Cloud key connected (from " << keySource << ", hidden) — "
              << "downloading worn items via legacy-asset.\n";

  // Collect every worn asset id across the cast.
  std::set<long long> assetIds;
  for (auto& ch : core.arr) {
    for (auto& a : ch.at("accessories").arr)
      if (a.at("asset_id").n() > 0) assetIds.insert((long long)a.at("asset_id").n());
    for (const char* k : {"shirt_asset_id", "pants_asset_id"})
      if (ch.at("roblox").at(k).n() > 0) assetIds.insert((long long)ch.at("roblox").at(k).n());
  }

  // Public metadata + Open Cloud download (cached in library/assets/).
  std::map<long long, AssetMeta> meta;
  std::map<long long, long long> cachedBytes;
  int verified = 0;
  for (long long id : assetIds) {
    fs::path cache = rootDir() / "library/assets" / (std::to_string(id) + ".bin");
    std::error_code ec;
    if (fs::exists(cache) && fs::file_size(cache, ec) > 0) {
      cachedBytes[id] = (long long)fs::file_size(cache, ec);
      verified++;
    } else if (!key.empty() && download) {
      long long bytes = openCloudDownload(key, id, cache);
      if (bytes > 0) { cachedBytes[id] = bytes; verified++; }
    }
    if (!offline) meta[id] = assetMeta(id);
  }

  fs::create_directories(rootDir() / "library/characters");
  Value castJson = objVal();
  for (auto& chIn : core.arr) {
    Value ch = chIn;
    std::string name = ch.at("name").s();
    // Live avatar refresh for characters tied to a Roblox account.
    std::string robloxUser = ch.at("roblox_user").s();
    if (!offline && !robloxUser.empty()) {
      Value avatar; std::string realName; long long uid = 0;
      if (fetchAvatar(robloxUser, avatar, realName, uid)) {
        ch.obj["skin"] = strVal(color3(avatar, "headColor3", ch.at("skin").s("#f5cd30")));
        Value bc = objVal();
        bc.obj["head"] = strVal(color3(avatar, "headColor3", "#f5cd30"));
        bc.obj["torso"] = strVal(color3(avatar, "torsoColor3", "#888888"));
        bc.obj["left_arm"] = strVal(color3(avatar, "leftArmColor3", "#888888"));
        bc.obj["right_arm"] = strVal(color3(avatar, "rightArmColor3", "#888888"));
        bc.obj["left_leg"] = strVal(color3(avatar, "leftLegColor3", "#444444"));
        bc.obj["right_leg"] = strVal(color3(avatar, "rightLegColor3", "#444444"));
        ch.obj["body_colors"] = bc;
        ch.obj["torso"] = bc.obj["torso"];
        ch.obj["arms"] = bc.obj["left_arm"];
        ch.obj["legs"] = bc.obj["left_leg"];
        Value worn = arrVal();
        for (auto& a : avatar.at("assets").arr) {
          long long tid = (long long)a.at("assetType").at("id").n();
          std::string slot = slotForType(tid);
          Value w = objVal();
          w.obj["asset_id"] = numVal(a.at("id").n());
          w.obj["name"] = strVal(a.at("name").s());
          w.obj["asset_type_id"] = numVal((double)tid);
          w.obj["slot"] = strVal(slot);
          worn.arr.push_back(w);
          if (tid == 11) ch.obj["roblox"].obj["shirt_asset_id"] = numVal(a.at("id").n());
          if (tid == 12) ch.obj["roblox"].obj["pants_asset_id"] = numVal(a.at("id").n());
          if (slot == "hat" || slot == "hair" || slot == "face_accessory") {
            bool known = false;
            for (auto& ex : ch.obj["accessories"].arr)
              if ((long long)ex.at("asset_id").n() == (long long)a.at("id").n()) known = true;
            if (!known) {
              Value acc = objVal();
              acc.obj["slot"] = strVal(slot);
              acc.obj["kind"] = strVal(kindFor(a.at("name").s(), slot));
              acc.obj["name"] = strVal(a.at("name").s());
              acc.obj["asset_id"] = numVal(a.at("id").n());
              acc.obj["color"] = strVal("#f59e0b");
              acc.obj["source"] = strVal("roblox-avatar");
              ch.obj["accessories"].arr.push_back(acc);
            }
          }
        }
        if (!key.empty() && download)
          for (auto& w : worn.arr) {
            long long wid = (long long)w.at("asset_id").n();
            fs::path cache = rootDir() / "library/assets" / (std::to_string(wid) + ".bin");
            std::error_code ec2;
            long long bytes = (fs::exists(cache) && fs::file_size(cache, ec2) > 0)
                                  ? (long long)fs::file_size(cache, ec2)
                                  : openCloudDownload(key, wid, cache);
            w.obj["opencloud_verified"] = boolVal(bytes > 0);
            if (bytes > 0) w.obj["cached_bytes"] = numVal((double)bytes);
          }
        ch.obj["roblox"].obj["worn"] = worn;
        ch.obj["roblox"].obj["user_id"] = numVal((double)uid);
        ch.obj["roblox"].obj["username"] = strVal(realName);
      }
    }
    // Enrich worn items with catalog name/type + Open Cloud verification.
    for (auto& a : ch.obj["accessories"].arr) {
      long long id = (long long)a.at("asset_id").n();
      if (id <= 0) continue;
      auto it = meta.find(id);
      if (it != meta.end() && it->second.ok) {
        a.obj["catalog_name"] = strVal(it->second.name);
        a.obj["asset_type_id"] = numVal((double)it->second.typeId);
        if (!a.has("slot") || a.at("slot").s().empty())
          a.obj["slot"] = strVal(slotForType(it->second.typeId));
      }
      auto cb = cachedBytes.find(id);
      a.obj["opencloud_verified"] = boolVal(cb != cachedBytes.end());
      if (cb != cachedBytes.end()) {
        a.obj["cached_bytes"] = numVal((double)cb->second);
        a.obj["source"] = strVal("opencloud");
      }
    }
    for (const char* k : {"shirt_asset_id", "pants_asset_id"}) {
      long long id = (long long)ch.at("roblox").at(k).n();
      if (id <= 0) continue;
      std::string prefix = std::string(k).substr(0, std::string(k).find('_'));
      auto it = meta.find(id);
      if (it != meta.end() && it->second.ok)
        ch.obj["roblox"].obj[prefix + "_name"] = strVal(it->second.name);
      ch.obj["roblox"].obj[prefix + "_opencloud_verified"] =
          boolVal(cachedBytes.count(id) > 0);
    }
    ch.obj["roblox"].obj["opencloud_key_connected"] = boolVal(!key.empty());
    std::ofstream o(rootDir() / "library/characters" / (name + ".json"));
    o << toJsonPretty(ch) << "\n";
    castJson.obj[name] = ch;
    std::cout << "🧍 " << ch.at("display").s(name) << " (" << name << ") — "
              << ch.at("accessories").arr.size() << " worn item(s)\n";
  }
  std::ofstream castOut(rootDir() / "characters/cast.json");
  castOut << toJsonPretty(castJson) << "\n";
  std::cout << "✅ Core cast saved: library/characters/*.json (" << core.arr.size()
            << " characters), " << verified << "/" << assetIds.size()
            << " worn assets OpenCloud-verified/cached in library/assets/\n";
  return sheetCmd(sheetOut, "");
}

int importUserCmd(const std::string& username) {
  Value avatar; std::string realName; long long uid = 0;
  if (!fetchAvatar(username, avatar, realName, uid)) {
    std::cerr << "Roblox user not found or avatar API unavailable: " << username << "\n";
    return 1;
  }
  std::string keySource;
  std::string key = openCloudKey(&keySource);
  Value ch = objVal();
  std::string name = lowerStr(realName);
  ch.obj["name"] = strVal(name);
  ch.obj["display"] = strVal(realName);
  ch.obj["role"] = strVal("imported avatar");
  ch.obj["height"] = numVal(1.0);
  ch.obj["face"] = strVal("smile");
  ch.obj["skin"] = strVal(color3(avatar, "headColor3", "#f5cd30"));
  ch.obj["torso"] = strVal(color3(avatar, "torsoColor3", "#2ec4b6"));
  ch.obj["arms"] = strVal(color3(avatar, "leftArmColor3", "#f5cd30"));
  ch.obj["legs"] = strVal(color3(avatar, "leftLegColor3", "#4361ee"));
  ch.obj["hair"] = strVal("#3a2a1a");
  ch.obj["hair_style"] = strVal("short");
  Value bc = objVal();
  bc.obj["head"] = ch.obj["skin"]; bc.obj["torso"] = ch.obj["torso"];
  bc.obj["left_arm"] = strVal(color3(avatar, "leftArmColor3", "#f5cd30"));
  bc.obj["right_arm"] = strVal(color3(avatar, "rightArmColor3", "#f5cd30"));
  bc.obj["left_leg"] = ch.obj["legs"];
  bc.obj["right_leg"] = strVal(color3(avatar, "rightLegColor3", "#4361ee"));
  ch.obj["body_colors"] = bc;
  Value top = objVal(); top.obj["style"] = strVal("tee"); top.obj["color"] = ch.obj["torso"];
  Value bottom = objVal(); bottom.obj["style"] = strVal("jeans");
  bottom.obj["color"] = ch.obj["legs"]; bottom.obj["shoes"] = strVal("#222222");
  Value outfit = objVal(); outfit.obj["top"] = top; outfit.obj["bottom"] = bottom;
  ch.obj["outfit"] = outfit;
  Value roblox = objVal();
  roblox.obj["username"] = strVal(realName);
  roblox.obj["user_id"] = numVal((double)uid);
  roblox.obj["source"] = strVal("public avatar API + Open Cloud downloads");
  roblox.obj["opencloud_key_connected"] = boolVal(!key.empty());
  Value accessories = arrVal(), worn = arrVal();
  int downloaded = 0, wornCount = 0;
  for (auto& a : avatar.at("assets").arr) {
    long long id = (long long)a.at("id").n();
    long long tid = (long long)a.at("assetType").at("id").n();
    std::string slot = slotForType(tid);
    Value w = objVal();
    w.obj["asset_id"] = numVal((double)id);
    w.obj["name"] = strVal(a.at("name").s());
    w.obj["asset_type_id"] = numVal((double)tid);
    w.obj["slot"] = strVal(slot);
    worn.arr.push_back(w);
    if (tid == 11) roblox.obj["shirt_asset_id"] = numVal((double)id);
    if (tid == 12) roblox.obj["pants_asset_id"] = numVal((double)id);
    if (id > 0) {
      wornCount++;
      fs::path cache = rootDir() / "library/assets" / (std::to_string(id) + ".bin");
      std::error_code ec;
      long long bytes = (fs::exists(cache) && fs::file_size(cache, ec) > 0)
                            ? (long long)fs::file_size(cache, ec)
                            : (!key.empty() ? openCloudDownload(key, id, cache) : 0);
      if (bytes > 0) downloaded++;
      if (slot == "hat" || slot == "hair" || slot == "face_accessory" ||
          slot == "neck" || slot == "back") {
        Value acc = objVal();
        acc.obj["slot"] = strVal(slot);
        acc.obj["kind"] = strVal(kindFor(a.at("name").s(), slot));
        acc.obj["name"] = strVal(a.at("name").s());
        acc.obj["asset_id"] = numVal((double)id);
        acc.obj["color"] = strVal(slot == "hair" ? "#3a2a1a" : "#f59e0b");
        acc.obj["source"] = strVal(bytes > 0 ? "opencloud" : "roblox-avatar");
        acc.obj["opencloud_verified"] = boolVal(bytes > 0);
        if (bytes > 0) acc.obj["cached_bytes"] = numVal((double)bytes);
        accessories.arr.push_back(acc);
      }
    }
  }
  roblox.obj["worn"] = worn;
  ch.obj["roblox"] = roblox;
  ch.obj["accessories"] = accessories;
  fs::create_directories(rootDir() / "library/characters");
  std::ofstream o(rootDir() / "library/characters" / (name + ".json"));
  o << toJsonPretty(ch) << "\n";
  std::cout << "✅ Imported Roblox avatar " << realName << " -> library/characters/"
            << name << ".json (" << wornCount << " worn items, " << downloaded
            << " OpenCloud-downloaded/cached)\n";
  return 0;
}

int sheetCmd(const std::string& sheetOut, const std::string& demoFrameOut) {
  auto cast = loadCast(coreNames());
  const int cols = 5, rows = 7, cellW = 360, cellH = 400, header = 84;
  const int SW = cols * cellW, SH = header + rows * cellH;
  std::vector<unsigned char> img((size_t)SW * SH * 3);
  auto setPx = [&](int x, int y, RGB c) {
    if (x < 0 || y < 0 || x >= SW || y >= SH) return;
    size_t i = ((size_t)y * SW + x) * 3;
    img[i] = (unsigned char)c.r; img[i + 1] = (unsigned char)c.g; img[i + 2] = (unsigned char)c.b;
  };
  auto rect = [&](int x, int y, int w, int h, RGB c) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) setPx(i, j, c);
  };
  rect(0, 0, SW, SH, {228, 228, 228});
  // Header + labels via the engine font on a scratch canvas, blitted in.
  auto blitText = [&](const std::string& text, int cx, int y, int scale, RGB col) {
    Canvas cv;
    cv.gradient({16, 24, 40}, {16, 24, 40});
    drawText(cv, text, W / 2, 20, scale, col);
    int tw = (int)text.size() * 6 * scale;
    for (int j = 0; j < 7 * scale + 6; j++)
      for (int i = 0; i < tw + 6; i++) {
        int sx = W / 2 - tw / 2 - 3 + i, sy = 17 + j;
        if (sx < 0 || sx >= W || sy < 0 || sy >= H) continue;
        size_t k = ((size_t)sy * W + sx) * 3;
        setPx(cx - tw / 2 - 3 + i, y - 3 + j, {cv.buf[k], cv.buf[k + 1], cv.buf[k + 2]});
      }
  };
  blitText("VIC ENGINE LITE - REAL R6 CAST", SW / 2, 22, 3, {30, 30, 30});
  blitText("33 SHEET CHARACTERS + VIC + SECRET AGENT", SW / 2, 56, 2, {147, 197, 253});
  for (size_t idx = 0; idx < coreNames().size(); idx++) {
    const std::string& name = coreNames()[idx];
    int cx = (int)(idx % cols) * cellW, cy = header + (int)(idx / cols) * cellH;
    // Render the avatar alone in VicCpp, R6 T-pose like the reference sheet,
    // crop the character, scale into the card.
    Value script = vjson::parse(
        "{\"title\":\"\",\"set\":\"studio\",\"pose\":\"tpose\",\"cast\":[\"" +
        name + "\"],\"lines\":[{\"speaker\":\"nobody\",\"text\":\"\"}]}");
    viccpp::Renderer renderer(viccpp::Quality::High);
    Canvas cv = renderer.frame(script, 0.6);
    const int cropX = 140, cropY = 430, cropW = 260, cropH = 230;
    const int dw = cellW - 20, dh = dw * cropH / cropW;
    for (int j = 0; j < dh; j++)
      for (int i = 0; i < dw; i++) {
        int sx = cropX + i * cropW / dw, sy = cropY + j * cropH / dh;
        size_t k = ((size_t)sy * W + sx) * 3;
        setPx(cx + 10 + i, cy + 10 + j, {cv.buf[k], cv.buf[k + 1], cv.buf[k + 2]});
      }
    std::string display = cast[name].at("display").s(name);
    blitText(display, cx + cellW / 2, cy + cellH - 78, 3, {90, 90, 90});
    blitText(cast[name].at("role").s(), cx + cellW / 2, cy + cellH - 42, 2, {150, 150, 150});
  }
  if (!writePng(sheetOut, SW, SH, img)) {
    std::cerr << "ffmpeg failed writing sheet " << sheetOut << "\n";
    return 1;
  }
  std::cout << "🖼️ Character sheet -> " << sheetOut << " (" << SW << "x" << SH << ", "
            << coreNames().size() << " avatars)\n";
  if (!demoFrameOut.empty()) {
    Value script = vjson::parse(readFile(
        (rootDir() / "examples/avatars-demo.json").string()));
    viccpp::Renderer r(viccpp::Quality::High);
    Canvas frame = r.frame(script, 1.2);
    if (!writePng(demoFrameOut, W, H, frame.buf)) {
      std::cerr << "ffmpeg failed writing demo frame " << demoFrameOut << "\n";
      return 1;
    }
    std::cout << "🎬 Avatar demo frame -> " << demoFrameOut << "\n";
  }
  return 0;
}

}  // namespace viclite
