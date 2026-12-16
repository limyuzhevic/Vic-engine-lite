// vicfet — no-API-key Roblox fetching. Public endpoints only:
//   catalog.roblox.com/v1/search/items        (marketplace search)
//   economy.roblox.com/v2/assets/<id>/details (name/type/creator)
//   thumbnails.roblox.com/v1/assets           (item thumbnail PNG)
// Raw mesh delivery needs Open Cloud, so fetched items become cached
// metadata + thumbnail + a procedural prop spec (colour/kind guessed
// from the name) that VicCpp renders. Effects are fully procedural.
#include "vicfet.hpp"
#include "../engine/core.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <csignal>
#include <regex>
#include <unistd.h>
#include <sys/wait.h>

namespace viclite::vicfet {
namespace {
// Escape a value for a curl -K config line (quotes/backslash/newlines in a
// URL or path must not inject extra config options).
std::string cfgEsc(const std::string& v) {
  std::string o;
  for (char c : v) {
    if (c == '"' || c == '\\') o += '\\';
    if (c == '\n' || c == '\r') continue;
    o += c;
  }
  return o;
}
std::string curlGet(const std::string& url) {
  std::signal(SIGPIPE, SIG_IGN);  // curl missing/dying must not kill us
  std::string cfg = "url = \"" + cfgEsc(url) + "\"\nmax-time = 25\nuser-agent = \"vic-engine-lite-vicfet\"\n";
  int inpipe[2], outpipe[2];
  if (pipe(inpipe) || pipe(outpipe)) return "";
  pid_t pid = fork();
  if (pid < 0) { close(inpipe[0]); close(inpipe[1]); close(outpipe[0]); close(outpipe[1]); return ""; }
  if (pid == 0) {
    dup2(inpipe[0], 0); dup2(outpipe[1], 1);
    close(inpipe[0]); close(inpipe[1]); close(outpipe[0]); close(outpipe[1]);
    execlp("curl", "curl", "-s", "-K", "-", (char*)nullptr);
    _exit(127);
  }
  close(inpipe[0]); close(outpipe[1]);
  (void)!write(inpipe[1], cfg.data(), cfg.size()); close(inpipe[1]);
  std::string out; char buf[8192]; ssize_t n;
  while ((n = read(outpipe[0], buf, sizeof buf)) > 0) out.append(buf, n);
  close(outpipe[0]);
  int st; waitpid(pid, &st, 0);
  return out;
}
bool curlDownload(const std::string& url, const fs::path& dest) {
  std::signal(SIGPIPE, SIG_IGN);
  std::string cfg = "url = \"" + cfgEsc(url) + "\"\nmax-time = 30\nlocation\noutput = \"" + cfgEsc(dest.string()) + "\"\n";
  int inpipe[2]; if (pipe(inpipe)) return false;
  pid_t pid = fork();
  if (pid < 0) { close(inpipe[0]); close(inpipe[1]); return false; }
  if (pid == 0) { dup2(inpipe[0], 0); close(inpipe[0]); close(inpipe[1]);
    execlp("curl", "curl", "-s", "-K", "-", (char*)nullptr); _exit(127); }
  close(inpipe[0]); (void)!write(inpipe[1], cfg.data(), cfg.size()); close(inpipe[1]);
  int st; waitpid(pid, &st, 0);
  std::error_code ec; return fs::file_size(dest, ec) > 0 && !ec;
}
std::string urlEnc(const std::string& s) {
  std::string o; char hex[4];
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.') o += c;
    else { snprintf(hex, 4, "%%%02X", c); o += hex; }
  }
  return o;
}
std::string slug(const std::string& s) {
  std::string o;
  for (unsigned char c : s) o += std::isalnum(c) ? std::tolower(c) : '-';
  while (!o.empty() && o.back() == '-') o.pop_back();
  return o.empty() ? "item" : o;
}
std::string lower(std::string s) { for (auto& c : s) c = std::tolower((unsigned char)c); return s; }
fs::path cacheDir() { auto d = rootDir() / "library/vicfet"; fs::create_directories(d); return d; }

// Guess a renderable prop kind/colour from an item name (AI fallback).
void guessProp(const std::string& name, std::string& kind, std::string& color) {
  std::string n = lower(name);
  auto has = [&](const char* k) { return n.find(k) != std::string::npos; };
  if (has("fire") || has("flame") || has("lava")) { kind = "fireball"; color = "#ff6b35"; }
  else if (has("portal") || has("magic") || has("sparkle")) { kind = "portal"; color = "#9b5de5"; }
  else if (has("lightning") || has("thunder") || has("electric")) { kind = "lightning"; color = "#fee440"; }
  else if (has("snow") || has("ice") || has("frost")) { kind = "snow"; color = "#caf0f8"; }
  else if (has("dragon")) { kind = "box"; color = "#2b9348"; }
  else if (has("tree") || has("forest")) { kind = "tree"; color = "#2d6a4f"; }
  else if (has("house") || has("castle") || has("tower")) { kind = "house"; color = "#f4a261"; }
  else if (has("sword") || has("blade")) { kind = "box"; color = "#ced4da"; }
  else if (has("gold") || has("crown") || has("treasure")) { kind = "box"; color = "#ffd60a"; }
  else if (has("pink")) { kind = "box"; color = "#ff5d8f"; }
  else if (has("red")) { kind = "box"; color = "#ef233c"; }
  else if (has("blue")) { kind = "box"; color = "#4361ee"; }
  else { kind = "box"; color = "#ffd166"; }
}
Item details(const std::string& id) {
  Item it; it.id = id;
  std::string resp = curlGet("https://economy.roblox.com/v2/assets/" + id + "/details");
  if (!resp.empty() && resp[0] == '{') {
    try {
      Value v = vjson::parse(resp);
      it.name = v.at("Name").s();
      it.description = v.at("Description").s().substr(0, 300);
      for (auto& c : it.description) if ((unsigned char)c < 0x20) c = ' ';
      it.assetType = (long long)v.at("AssetTypeId").n();
      it.creator = v.at("Creator").at("Name").s();
    } catch (...) {}
  }
  std::string th = curlGet("https://thumbnails.roblox.com/v1/assets?assetIds=" + id +
                           "&size=420x420&format=Png");
  std::smatch m;
  if (std::regex_search(th, m, std::regex("\"imageUrl\":\"([^\"]+)\""))) it.thumbnail = m[1];
  return it;
}
void saveItem(const Item& it) {
  std::string kind, color; guessProp(it.name, kind, color);
  fs::path thumb = cacheDir() / (it.id + ".png");
  bool haveThumb = !it.thumbnail.empty() && curlDownload(it.thumbnail, thumb);
  std::ofstream o(cacheDir() / (it.id + ".json"));
  o << "{\"id\":\"" << it.id << "\",\"name\":\"" << vjson::esc(it.name)
    << "\",\"creator\":\"" << vjson::esc(it.creator) << "\",\"asset_type\":" << it.assetType
    << ",\"description\":\"" << vjson::esc(it.description)
    << "\",\"thumbnail\":\"" << vjson::esc(it.thumbnail) << "\""
    << ",\"thumb_file\":" << (haveThumb ? "\"library/vicfet/" + it.id + ".png\"" : "null")
    << ",\"source\":\"vicfet-public-no-api-key\""
    << ",\"prop\":{\"kind\":\"" << kind << "\",\"color\":\"" << color << "\",\"x\":0,\"z\":1.5}}\n";
}
}  // namespace

std::vector<Item> search(const std::string& keyword, int limit) {
  limit = std::max(1, std::min(limit, 10));  // one catalog page
  std::string resp = curlGet("https://catalog.roblox.com/v1/search/items?category=All&keyword=" +
                             urlEnc(keyword) + "&limit=" + std::to_string(10));
  std::vector<std::string> ids;
  std::regex re("\"id\":([0-9]+)");
  for (auto i = std::sregex_iterator(resp.begin(), resp.end(), re);
       i != std::sregex_iterator() && (int)ids.size() < limit; ++i) ids.push_back((*i)[1]);
  std::vector<Item> out;
  for (auto& id : ids) out.push_back(details(id));
  return out;
}
Item fetchItem(const std::string& idOrKeyword) {
  bool numeric = !idOrKeyword.empty() &&
      std::all_of(idOrKeyword.begin(), idOrKeyword.end(),
                  [](unsigned char c) { return std::isdigit(c); });
  Item it;
  if (numeric) it = details(idOrKeyword);
  else {
    auto hits = search(idOrKeyword, 1);
    if (hits.empty()) return it;
    it = hits[0];
  }
  if (!it.id.empty() && !it.name.empty()) { saveItem(it); it.cached = true; }
  return it;
}
int searchCmd(const std::string& keyword, int limit) {
  auto hits = search(keyword, limit);
  if (hits.empty()) { std::cout << "🔎 vicfet: no results for \"" << keyword << "\" (offline?)\n"; return 1; }
  std::cout << "🔎 vicfet marketplace \"" << keyword << "\" (no API key):\n";
  for (auto& h : hits)
    std::cout << "  " << h.id << "  " << h.name << "  by " << h.creator
              << "  [type " << h.assetType << "]\n";
  std::cout << "Fetch one: vic-lite fetch <id>\n";
  return 0;
}
int fetchCmd(const std::string& idOrKeyword) {
  Item it = fetchItem(idOrKeyword);
  if (it.id.empty() || it.name.empty()) { std::cerr << "vicfet: fetch failed for " << idOrKeyword << "\n"; return 1; }
  std::string kind, color; guessProp(it.name, kind, color);
  std::cout << "⬇️ vicfet cached \"" << it.name << "\" (" << it.id << ") by " << it.creator
            << "\n   library/vicfet/" << it.id << ".json + thumbnail, prop kind=" << kind
            << " — reuse in any set/script\n";
  return 0;
}
int effectCmd(const std::string& name) {
  struct E { const char* kind; const char* color; const char* desc; };
  static const std::map<std::string, E> fx = {
    {"fireball", {"fireball", "#ff6b35", "glowing fireball with flame trail"}},
    {"portal", {"portal", "#9b5de5", "magic swirling portal ring"}},
    {"lightning", {"lightning", "#fee440", "electric lightning bolt"}},
    {"explosion", {"explosion", "#fb8500", "burst explosion cloud"}},
    {"magic", {"portal", "#00f5d4", "magic sparkle burst"}},
    {"snow", {"snow", "#caf0f8", "snow/ice crystal burst"}},
    {"hearts", {"hearts", "#ff5d8f", "floating hearts"}},
    {"stars", {"stars", "#ffd60a", "floating stars"}},
  };
  auto it = fx.find(lower(name));
  if (it == fx.end()) {
    std::cerr << "vicfet: unknown effect \"" << name
              << "\" (fireball|portal|lightning|explosion|magic|snow|hearts|stars)\n";
    return 1;
  }
  E e = it->second;
  auto dir = rootDir() / "library/effects"; fs::create_directories(dir);
  std::ofstream o(dir / (slug(name) + ".json"));
  o << "{\"name\":\"" << vjson::esc(name) << "\",\"kind\":\"" << e.kind
    << "\",\"color\":\"" << e.color << "\",\"desc\":\"" << e.desc
    << "\",\"source\":\"vicfet-procedural\",\"prop\":{\"kind\":\"" << e.kind
    << "\",\"color\":\"" << e.color << "\",\"x\":0,\"y\":1.6,\"z\":1.2}}\n";
  std::cout << "✨ vicfet effect \"" << name << "\" saved library/effects/" << slug(name)
            << ".json — add {\"kind\":\"" << e.kind << "\"} prop to any set\n";
  return 0;
}
int setCmd(const std::string& name, const std::string& keyword) {
  auto hits = search(keyword, 5);
  std::string n = lower(keyword);
  bool night = n.find("night") != std::string::npos || n.find("spooky") != std::string::npos;
  bool lava = n.find("lava") != std::string::npos || n.find("fire") != std::string::npos;
  bool snow = n.find("snow") != std::string::npos || n.find("ice") != std::string::npos;
  auto dir = rootDir() / "library/sets"; fs::create_directories(dir);
  std::ofstream o(dir / (slug(name) + ".json"));
  o << "{\"name\":\"" << vjson::esc(name) << "\",\"sky\":[\""
    << (night ? "#1b263b" : lava ? "#7f1d1d" : "#7ec8ff") << "\",\"#dff4ff\"],\"ground\":\""
    << (snow ? "#e0fbfc" : lava ? "#3d405b" : "#58b368") << "\",\"props\":[";
  bool first = true; int i = 0;
  for (auto& h : hits) {
    saveItem(h);
    std::string kind, color; guessProp(h.name, kind, color);
    if (!first) o << ",";
    first = false;
    o << "{\"kind\":\"" << kind << "\",\"color\":\"" << color << "\",\"x\":" << (-3.2 + i * 1.6)
      << ",\"z\":" << (1.2 + (i % 2)) << ",\"vicfet_id\":\"" << h.id
      << "\",\"vicfet_name\":\"" << vjson::esc(h.name) << "\"}";
    i++;
  }
  if (first) o << "{\"kind\":\"house\",\"x\":-3,\"z\":2.5,\"color\":\"#f4a261\",\"roof\":\"#c1121f\"}";
  o << "],\"desc\":\"vicfet set from marketplace: " << vjson::esc(keyword) << "\"}\n";
  std::cout << "🏗️ vicfet set \"" << name << "\" saved library/sets/" << slug(name)
            << ".json from " << hits.size() << " fetched item(s) — use \"set\":\"" << slug(name) << "\"\n";
  return 0;
}
int listCmd() {
  int n = 0;
  for (auto& e : fs::directory_iterator(cacheDir()))
    if (e.path().extension() == ".json") {
      try { Value v = vjson::parse(readFile(e.path().string()));
        std::cout << "  " << v.at("id").s() << "  " << v.at("name").s() << "\n"; n++; } catch (...) {}
    }
  std::cout << "📦 vicfet cache: " << n << " item(s) in library/vicfet/\n";
  return 0;
}
}  // namespace viclite::vicfet
