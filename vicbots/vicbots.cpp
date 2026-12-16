// vicbots — InspectorBot / FixBot / SummaryBot (see vicbots.hpp).
#include "vicbots.hpp"
#include "../engine/core.hpp"
#include "../engine/logic.hpp"
#include "../engine/templates.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace viclite::vicbots {
namespace {

fs::path R;  // root being inspected

std::string rel(const fs::path& p) {
  std::error_code ec;
  auto r = fs::relative(p, R, ec);
  return ec ? p.string() : r.string();
}
bool exists(const std::string& p) { return fs::exists(R / p); }
bool nonEmpty(const std::string& p) {
  std::error_code ec;
  return fs::exists(R / p) && fs::file_size(R / p, ec) > 0 && !ec;
}
std::string slurp(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
bool writeFile(const fs::path& p, const std::string& s) {
  if (!p.parent_path().empty()) fs::create_directories(p.parent_path());
  std::ofstream o(p, std::ios::binary);
  o << s;
  return o.good();
}
std::vector<fs::path> jsonFiles(const std::string& dir) {
  std::vector<fs::path> out;
  std::error_code ec;
  if (!fs::is_directory(R / dir, ec)) return out;
  for (auto& e : fs::directory_iterator(R / dir, ec))
    if (e.path().extension() == ".json") out.push_back(e.path());
  std::sort(out.begin(), out.end());
  return out;
}
std::string stem(const fs::path& p) { return p.stem().string(); }
std::string normName(std::string s) {  // secret-agent -> secret_agent
  for (auto& c : s) if (c == '-' || c == ' ') c = '_';
  return s;
}
bool parseJson(const fs::path& p, Value& v, std::string& err) {
  try {
    v = vjson::parse(slurp(p));
    return true;
  } catch (std::exception& e) {
    err = e.what();
    return false;
  }
}
// Remove a UTF-8 BOM and trailing commas (outside strings). Returns the
// fixed text, or "" if nothing changed / it still does not parse.
std::string fixJsonText(const std::string& in) {
  std::string s = in;
  if (s.size() >= 3 && (unsigned char)s[0] == 0xEF &&
      (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
    s = s.substr(3);
  std::string out;
  bool inStr = false, esc = false;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (inStr) {
      out += c;
      if (esc) esc = false;
      else if (c == '\\') esc = true;
      else if (c == '"') inStr = false;
      continue;
    }
    if (c == '"') { inStr = true; out += c; continue; }
    if (c == ',') {  // trailing comma before } or ] ?
      size_t j = i + 1;
      while (j < s.size() && std::isspace((unsigned char)s[j])) j++;
      if (j < s.size() && (s[j] == '}' || s[j] == ']')) continue;  // drop it
    }
    out += c;
  }
  if (out == in) return "";
  try {
    vjson::parse(out);
    return out;
  } catch (...) {
    return "";
  }
}
int editDist(const std::string& a, const std::string& b) {
  std::vector<std::vector<int>> d(a.size() + 1, std::vector<int>(b.size() + 1));
  for (size_t i = 0; i <= a.size(); i++) d[i][0] = (int)i;
  for (size_t j = 0; j <= b.size(); j++) d[0][j] = (int)j;
  for (size_t i = 1; i <= a.size(); i++)
    for (size_t j = 1; j <= b.size(); j++)
      d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1,
                          d[i - 1][j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
  return d[a.size()][b.size()];
}
// One unambiguous close match (distance <= 2), else "".
std::string closeMatch(const std::string& name,
                       const std::set<std::string>& known) {
  std::string best;
  int bestD = 3;
  bool tie = false;
  for (auto& k : known) {
    int d = editDist(name, k);
    if (d < bestD) { bestD = d; best = k; tie = false; }
    else if (d == bestD && d <= 2) tie = true;
  }
  return (bestD <= 2 && !tie) ? best : "";
}
const std::set<std::string>& effectKinds() {
  static const std::set<std::string> k = {"fireball", "portal", "lightning",
      "explosion", "magic", "snow", "hearts", "stars"};
  return k;
}
const std::set<std::string>& actionKinds() {
  static const std::set<std::string> k = {"idle", "jump", "walk", "fall",
      "spin", "wave", "sit", "dance", "shake", "point", "grow", "shrink",
      "hop", "bounce", "trip", "turn", "rotate", "hello", "run"};
  return k;
}

struct Ctx {
  Report rep;
  std::set<std::string> characters;  // normalized names
  std::set<std::string> setNames;    // templates + sets, all dirs
  void add(const std::string& sev, const std::string& code,
           const std::string& path, const std::string& msg, bool fix = false) {
    rep.issues.push_back({sev, code, path, msg, fix});
  }
};

void checkRequired(Ctx& c) {
  for (auto* f : {"CMakeLists.txt", "README.md", "SKILL.md", "src/main.cpp",
                  "engine/core.cpp", "engine/viccpp.cpp", "engine/logic.cpp",
                  "engine/r6_mesh.hpp", "vicfet/vicfet.cpp",
                  "templates/schema.json", "characters/core-cast.json",
                  "preview/index.html", "preview/preview.js",
                  "container/setup.sh", "container/launch.sh",
                  "container/display.sh", "setup_assets.py"})
    if (!nonEmpty(f))
      c.add("error", "missing-file", f, "required file missing or empty");
  for (auto* d : {"library/characters", "library/templates", "library/sets",
                  "library/effects", "library/vicfet", "out"})
    if (!fs::is_directory(R / d))
      c.add("warn", "missing-dir", d, "folder missing (created on demand)",
            true);
  for (auto* s : {"container/setup.sh", "container/launch.sh",
                  "container/display.sh", "container/bench.sh",
                  "tests/test.sh"})
    if (exists(s) && ::access((R / s).c_str(), X_OK) != 0)
      c.add("warn", "not-executable", s, "script is not executable", true);
  // .gitignore must keep secrets + downloaded cache out of git.
  std::string gi = exists(".gitignore") ? slurp(R / ".gitignore") : "";
  for (auto* need : {"keys.env", "library/assets/", "library/accessories/",
                     "build/", "out/"})
    if (gi.find(need) == std::string::npos)
      c.add("warn", "gitignore-hole", ".gitignore",
            std::string("missing entry: ") + need, true);
}

void collectNames(Ctx& c) {
  Value core;
  std::string err;
  if (parseJson(R / "characters/core-cast.json", core, err))
    for (auto& ch : core.arr) c.characters.insert(normName(ch.at("name").s()));
  Value cast;
  if (parseJson(R / "characters/cast.json", cast, err))
    for (auto& [k, v] : cast.obj) c.characters.insert(normName(k));
  for (auto& p : jsonFiles("library/characters"))
    c.characters.insert(normName(stem(p)));
  for (auto* d : {"templates", "library/templates", "sets", "library/sets"})
    for (auto& p : jsonFiles(d))
      if (stem(p) != "schema") c.setNames.insert(stem(p));
  c.rep.cast = (int)c.characters.size();
  c.rep.castNames.assign(c.characters.begin(), c.characters.end());
  std::set<std::string> tmpl;
  for (auto* d : {"templates", "library/templates"})
    for (auto& p : jsonFiles(d))
      if (stem(p) != "schema") tmpl.insert(stem(p));
  c.rep.templates = (int)tmpl.size();
  c.rep.templateNames.assign(tmpl.begin(), tmpl.end());
  c.rep.sets = (int)jsonFiles("sets").size() + (int)jsonFiles("library/sets").size();
  c.rep.examples = (int)jsonFiles("examples").size();
  c.rep.effects = (int)jsonFiles("library/effects").size();
  c.rep.vicfetItems = (int)jsonFiles("library/vicfet").size();
  std::error_code ec;
  if (fs::is_directory(R / "library/accessories", ec))
    for (auto& e : fs::directory_iterator(R / "library/accessories", ec))
      if (e.path().extension() == ".json") c.rep.accessories++;
  if (fs::is_directory(R / "library/textures", ec))
    for (auto& e : fs::directory_iterator(R / "library/textures", ec))
      if (e.path().extension() == ".png") c.rep.textures++;
}

void checkJsonFiles(Ctx& c) {
  for (auto* d : {"templates", "library/templates", "sets", "library/sets",
                  "examples", "characters", "library/characters",
                  "library/effects", "library/vicfet"})
    for (auto& p : jsonFiles(d)) {
      Value v;
      std::string err;
      if (parseJson(p, v, err) && !fixJsonText(slurp(p)).empty()) {
        // Engine parser tolerates some trailing commas; strict JSON does not.
        c.add("error", "bad-json", rel(p),
              "trailing comma/BOM (strict JSON) — FixBot can repair", true);
      } else if (!parseJson(p, v, err)) {
        bool fixable = !fixJsonText(slurp(p)).empty();
        c.add("error", "bad-json", rel(p),
              "JSON does not parse (" + err + ")" +
                  (fixable ? " — trailing comma/BOM, FixBot can repair" : ""),
              fixable);
      }
    }
}

void checkProps(Ctx& c, const Value& set, const std::string& path) {
  std::set<std::string> kinds(templates::propKinds().begin(),
                              templates::propKinds().end());
  int i = 0;
  for (auto& p : set.at("props").arr) {
    std::string kind = p.at("kind").s();
    if (!kinds.count(kind)) {
      std::string fix = closeMatch(kind, kinds);
      c.add("error", "broken-ref", path,
            "props[" + std::to_string(i) + "] unknown kind \"" + kind + "\"" +
                (fix.empty() ? "" : " (did you mean \"" + fix + "\"?)"),
            !fix.empty());
    }
    i++;
  }
}

void checkTemplatesAndSets(Ctx& c) {
  for (auto* d : {"templates", "library/templates"})
    for (auto& p : jsonFiles(d)) {
      if (stem(p) == "schema") continue;
      Value t;
      std::string err;
      if (!parseJson(p, t, err)) continue;  // already reported
      if (t.at("name").s() != stem(p))
        c.add("warn", "name-mismatch", rel(p),
              "template name \"" + t.at("name").s() + "\" != file name \"" +
                  stem(p) + "\"",
              true);
      for (auto& e : templates::validate(t))
        c.add("error", "bad-template", rel(p), e,
              e.find("unknown kind") != std::string::npos);
      for (auto& it : t.at("roblox").at("items").arr)
        if (it.at("opencloud_verified").b &&
            !nonEmpty("library/assets/" +
                      std::to_string((long long)it.at("asset_id").n()) +
                      ".bin"))
          c.add("warn", "missing-asset", rel(p),
                "OpenCloud item " + it.at("name").s() +
                    " cache missing (run setup_assets.py --fetch-assets or "
                    "tools/fetch_template_props.py)");
    }
  for (auto* d : {"sets", "library/sets"})
    for (auto& p : jsonFiles(d)) {
      Value s;
      std::string err;
      if (parseJson(p, s, err)) checkProps(c, s, rel(p));
    }
}

void checkCharacters(Ctx& c) {
  std::set<std::string> seen;
  Value core;
  std::string err;
  if (parseJson(R / "characters/core-cast.json", core, err))
    for (auto& ch : core.arr) {
      std::string name = ch.at("name").s();
      if (name.empty() || !seen.insert(name).second)
        c.add("error", "bad-character", "characters/core-cast.json",
              "duplicate or empty character name \"" + name + "\"");
      if (!exists("library/characters/" + name + ".json"))
        c.add("warn", "missing-asset", "library/characters/" + name + ".json",
              "generated character missing (run: vic-lite avatars --offline "
              "or setup_assets.py --fetch-assets)");
      for (auto* kind : {"shirt", "pants"})
        if (!nonEmpty("library/textures/" + name + "_" + kind + ".png"))
          c.add("warn", "missing-asset",
                "library/textures/" + name + "_" + kind + ".png",
                "clothing texture missing (setup_assets.py --fetch-assets)");
      if (!nonEmpty("library/body/" + name + "_body.png"))
        c.add("warn", "missing-asset", "library/body/" + name + "_body.png",
              "R6 body atlas missing (setup_assets.py --fetch-assets)");
      for (auto& a : ch.at("accessories").arr) {
        long long id = (long long)a.at("asset_id").n();
        if (!id) continue;
        if (!nonEmpty("library/accessories/" + std::to_string(id) + ".json"))
          c.add("warn", "missing-asset",
                "library/accessories/" + std::to_string(id) + ".json",
                "real accessory mesh for " + name + " / " + a.at("name").s() +
                    " missing (python3 tools/fetch_accessories.py)");
      }
    }
}

void checkAction(Ctx& c, const std::string& path, const std::string& rawType,
                 const std::string& who, const std::set<std::string>& cast) {
  std::string type = normalizeAction(rawType);  // Jump/hop/run are valid
  if (!type.empty() && !actionKinds().count(type)) {
    std::string fix = closeMatch(type, actionKinds());
    c.add("error", "broken-ref", path,
          "unknown action \"" + type + "\"" +
              (fix.empty() ? "" : " (did you mean \"" + fix + "\"?)"),
          !fix.empty());
  }
  if (!who.empty() && who != "speaker" && who != "self" && who != "all" &&
      who != "everyone" && who != "others" &&
      !cast.count(normName(who)))
    c.add("error", "broken-ref", path,
          "action who \"" + who + "\" is not in the cast");
}

void checkScripts(Ctx& c) {
  for (auto& p : jsonFiles("examples")) {
    Value s;
    std::string err;
    if (!parseJson(p, s, err)) continue;
    std::string path = rel(p);
    if (s.at("title").s().empty())
      c.add("warn", "bad-script", path, "script has no title");
    if (s.at("lines").arr.empty())
      c.add("error", "bad-script", path, "script has no lines");
    std::string setName = scriptSetName(s);
    if (!c.setNames.count(setName)) {
      std::string fix = closeMatch(setName, c.setNames);
      c.add("error", "broken-ref", path,
            "template/set \"" + setName + "\" not found" +
                (fix.empty() ? " (create: vic-lite create-template " + setName +
                                   " \"<desc>\")"
                             : " (did you mean \"" + fix + "\"?)"),
            !fix.empty());
    }
    std::set<std::string> cast;
    for (auto& n : s.at("cast").arr) {
      cast.insert(normName(n.s()));
      if (!c.characters.count(normName(n.s()))) {
        std::string fix = closeMatch(normName(n.s()), c.characters);
        c.add("error", "broken-ref", path,
              "cast \"" + n.s() + "\" is not a known character" +
                  (fix.empty() ? " (create: vic-lite create character " +
                                     n.s() + " \"<desc>\")"
                               : " (did you mean \"" + fix + "\"?)"),
              !fix.empty());
      }
    }
    auto checkRule = [&](const Value& r) {
      if (r.type != Value::Obj) return;
      checkAction(c, path, r.at("action").s(), r.at("who").s(), cast);
      if (r.at("trigger_word").s().empty())
        c.add("warn", "bad-script", path, "rule has no trigger_word");
    };
    checkRule(s.at("rule"));
    for (auto& r : s.at("rules").arr) checkRule(r);
    for (auto& l : s.at("lines").arr) {
      std::string speaker = l.at("speaker").s();
      if (!speaker.empty() && !cast.count(normName(speaker)))
        c.add("error", "broken-ref", path,
              "speaker \"" + speaker + "\" is not in cast",
              c.characters.count(normName(speaker)) > 0);
      if (l.at("text").s().empty())
        c.add("warn", "bad-script", path, "a line has empty text");
      if (l.at("action").type == Value::Str)
        checkAction(c, path, l.at("action").s(), "", cast);
      for (auto& a : l.at("actions").arr)
        checkAction(c, path, a.at("type").s(), a.at("who").s(), cast);
      for (auto& [who, act] : l.at("react").obj) {
        if (!cast.count(normName(who)))
          c.add("error", "broken-ref", path,
                "react \"" + who + "\" is not in cast",
                c.characters.count(normName(who)) > 0);
        checkAction(c, path, act.s(), "", cast);
      }
    }
  }
}

void checkVicfetAndEffects(Ctx& c) {
  for (auto& p : jsonFiles("library/vicfet")) {
    Value v;
    std::string err;
    if (!parseJson(p, v, err)) continue;
    std::string id = v.at("id").s();
    if (id.empty() || id.find_first_not_of("0123456789") != std::string::npos)
      c.add("warn", "bad-vicfet", rel(p), "cached item id is not numeric");
    if (v.at("prop").at("kind").s().empty())
      c.add("warn", "bad-vicfet", rel(p), "cached item has no prop kind");
    std::string thumb = v.at("thumb_file").s();
    if (!thumb.empty() && !nonEmpty(thumb))
      c.add("warn", "missing-asset", rel(p),
            "thumbnail " + thumb + " missing", true);
  }
  for (auto& p : jsonFiles("library/effects")) {
    Value v;
    std::string err;
    if (parseJson(p, v, err) && !effectKinds().count(v.at("kind").s()))
      c.add("warn", "bad-effect", rel(p),
            "unknown effect kind \"" + v.at("kind").s() + "\"");
  }
}

// ---------------- FixBot: safe fixes only ----------------

Value strVal(const std::string& s) { Value v; v.type = Value::Str; v.str = s; return v; }
Value arrVal(std::vector<Value> a) { Value v; v.type = Value::Arr; v.arr = a; return v; }

bool fixScript(const fs::path& p, Ctx& c) {
  Value s;
  std::string err;
  if (!parseJson(p, s, err) || s.type != Value::Obj) return false;
  bool changed = false;
  std::string setName = scriptSetName(s);
  if (!c.setNames.count(setName)) {
    std::string fix = closeMatch(setName, c.setNames);
    if (!fix.empty()) {
      if (s.has("template")) s.obj["template"] = strVal(fix);
      else s.obj["set"] = strVal(fix);
      changed = true;
    }
  }
  std::set<std::string> cast;
  for (auto& n : s.obj["cast"].arr) {
    if (!c.characters.count(normName(n.s()))) {
      std::string fix = closeMatch(normName(n.s()), c.characters);
      if (!fix.empty()) { n = strVal(fix); changed = true; }
    }
    cast.insert(normName(n.s()));
  }
  auto addToCast = [&](const std::string& name) {
    if (!name.empty() && !cast.count(normName(name)) &&
        c.characters.count(normName(name))) {
      if (s.obj["cast"].type != Value::Arr) s.obj["cast"] = arrVal({});
      s.obj["cast"].arr.push_back(strVal(normName(name)));
      cast.insert(normName(name));
      changed = true;
    }
  };
  auto fixAction = [&](Value& a) {
    if (a.type == Value::Str && !actionKinds().count(a.s())) {
      std::string fix = closeMatch(a.s(), actionKinds());
      if (!fix.empty()) { a = strVal(fix); changed = true; }
    }
  };
  for (auto& l : s.obj["lines"].arr) {
    addToCast(l.at("speaker").s());
    if (l.has("action")) fixAction(l.obj["action"]);
    if (l.has("actions"))
      for (auto& a : l.obj["actions"].arr)
        if (a.has("type")) fixAction(a.obj["type"]);
    if (l.has("react"))
      for (auto& [who, act] : l.obj["react"].obj) {
        addToCast(who);
        fixAction(act);
      }
  }
  if (changed) writeFile(p, toJsonPretty(s) + "\n");
  return changed;
}

bool fixTemplate(const fs::path& p) {
  Value t;
  std::string err;
  if (!parseJson(p, t, err) || t.type != Value::Obj) return false;
  bool changed = false;
  if (t.at("name").s() != stem(p)) { t.obj["name"] = strVal(stem(p)); changed = true; }
  if (t.at("display").s().empty()) { t.obj["display"] = strVal(stem(p)); changed = true; }
  if (t.at("sky").arr.size() != 2) {
    t.obj["sky"] = arrVal({strVal("#7ec8ff"), strVal("#dff4ff")});
    changed = true;
  }
  if (t.at("ground").s().empty()) { t.obj["ground"] = strVal("#58b368"); changed = true; }
  if (t.obj["props"].type != Value::Arr) { t.obj["props"] = arrVal({}); changed = true; }
  std::set<std::string> kinds(templates::propKinds().begin(),
                              templates::propKinds().end());
  for (auto& prop : t.obj["props"].arr)
    if (!kinds.count(prop.at("kind").s())) {
      std::string fix = closeMatch(prop.at("kind").s(), kinds);
      if (!fix.empty()) { prop.obj["kind"] = strVal(fix); changed = true; }
    }
  if (changed) writeFile(p, toJsonPretty(t) + "\n");
  return changed;
}

int applyFixes(Ctx& c) {
  int fixed = 0;
  for (auto* d : {"library/characters", "library/templates", "library/sets",
                  "library/effects", "library/vicfet", "out"})
    if (!fs::is_directory(R / d)) { fs::create_directories(R / d); fixed++; }
  for (auto* s : {"container/setup.sh", "container/launch.sh",
                  "container/display.sh", "container/bench.sh",
                  "tests/test.sh"})
    if (exists(s) && ::access((R / s).c_str(), X_OK) != 0) {
      std::error_code ec;
      fs::permissions(R / s, fs::perms::owner_exec | fs::perms::group_exec,
                      fs::perm_options::add, ec);
      if (!ec) fixed++;
    }
  std::string gi = exists(".gitignore") ? slurp(R / ".gitignore") : "";
  std::string add;
  for (auto* need : {"keys.env", "library/assets/", "library/accessories/",
                     "build/", "out/"})
    if (gi.find(need) == std::string::npos) add += std::string(need) + "\n";
  if (!add.empty()) {
    std::string sep = (!gi.empty() && gi.back() != '\n') ? "\n" : "";
    if (writeFile(R / ".gitignore", gi + sep + add)) fixed++;
  }
  // Bad JSON: trailing commas / BOM only, and only if the result parses.
  for (auto* d : {"templates", "library/templates", "sets", "library/sets",
                  "examples", "characters", "library/characters",
                  "library/effects", "library/vicfet"})
    for (auto& p : jsonFiles(d)) {
      Value v;
      std::string err;
      if (!parseJson(p, v, err)) {
        std::string fixedText = fixJsonText(slurp(p));
        if (!fixedText.empty() && writeFile(p, fixedText)) fixed++;
      }
    }
  for (auto& p : jsonFiles("examples")) if (fixScript(p, c)) fixed++;
  for (auto* d : {"templates", "library/templates"})
    for (auto& p : jsonFiles(d))
      if (stem(p) != "schema" && fixTemplate(p)) fixed++;
  for (auto& p : jsonFiles("library/vicfet")) {  // dead thumbnail ref
    Value v;
    std::string err;
    if (parseJson(p, v, err) && !v.at("thumb_file").s().empty() &&
        !nonEmpty(v.at("thumb_file").s())) {
      v.obj["thumb_file"] = Value();
      if (writeFile(p, toJsonPretty(v) + "\n")) fixed++;
    }
  }
  return fixed;
}

std::string join(const std::vector<std::string>& v, const std::string& sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) { if (i) o += sep; o += v[i]; }
  return o;
}

void printReport(const Report& r, bool json, const char* bot) {
  if (json) {
    Value out;
    out.type = Value::Obj;
    auto num = [](double n) { Value v; v.type = Value::Num; v.num = n; return v; };
    out.obj["bot"] = strVal(bot);
    out.obj["errors"] = num(r.errors);
    out.obj["warnings"] = num(r.warnings);
    out.obj["fixable"] = num(r.fixable);
    std::vector<Value> issues;
    for (auto& i : r.issues) {
      Value v;
      v.type = Value::Obj;
      v.obj["severity"] = strVal(i.severity);
      v.obj["code"] = strVal(i.code);
      v.obj["path"] = strVal(i.path);
      v.obj["message"] = strVal(i.message);
      Value f;
      f.type = Value::Bool;
      f.b = i.fixable;
      v.obj["fixable"] = f;
      issues.push_back(v);
    }
    out.obj["issues"] = arrVal(issues);
    std::cout << toJsonPretty(out) << "\n";
    return;
  }
  for (auto& i : r.issues)
    std::cout << (i.severity == "error" ? "❌ " : i.severity == "warn" ? "⚠️  " : "ℹ️  ")
              << "[" << i.code << "] " << (i.path.empty() ? "" : i.path + ": ")
              << i.message << (i.fixable ? "  (FixBot can fix)" : "") << "\n";
  std::cout << (r.errors ? "❌ " : "✅ ") << bot << ": " << r.errors
            << " error(s), " << r.warnings << " warning(s), " << r.fixable
            << " fixable by FixBot\n";
}

}  // namespace

Report inspect(const std::string& root) {
  R = fs::absolute(fs::path(root));
  Ctx c;
  checkRequired(c);
  collectNames(c);
  checkJsonFiles(c);
  checkTemplatesAndSets(c);
  checkCharacters(c);
  checkScripts(c);
  checkVicfetAndEffects(c);
  for (auto& i : c.rep.issues) {
    if (i.severity == "error") c.rep.errors++;
    else if (i.severity == "warn") c.rep.warnings++;
    if (i.fixable) c.rep.fixable++;
  }
  return c.rep;
}

int checkCmd(const std::string& root, bool json) {
  Report r = inspect(root);
  if (!json) std::cout << "🔍 InspectorBot checking " << root << " ...\n";
  printReport(r, json, "InspectorBot");
  if (!json && r.fixable)
    std::cout << "🛠️  Run: vic-lite vicbots fix\n";
  return r.errors ? 1 : 0;
}

int fixCmd(const std::string& root, bool json) {
  R = fs::absolute(fs::path(root));
  Ctx c;
  collectNames(c);
  int fixed = applyFixes(c);
  Report r = inspect(root);
  if (json) {
    printReport(r, true, "FixBot");
  } else {
    std::cout << "🛠️  FixBot applied " << fixed << " safe fix(es)\n";
    printReport(r, false, "FixBot (after fixes)");
  }
  return r.errors ? 1 : 0;
}

int summaryCmd(const std::string& root, bool json) {
  Report r = inspect(root);
  if (json) {
    Value out;
    out.type = Value::Obj;
    auto num = [](double n) { Value v; v.type = Value::Num; v.num = n; return v; };
    out.obj["cast"] = num(r.cast);
    out.obj["templates"] = num(r.templates);
    out.obj["sets"] = num(r.sets);
    out.obj["examples"] = num(r.examples);
    out.obj["effects"] = num(r.effects);
    out.obj["vicfet_items"] = num(r.vicfetItems);
    out.obj["accessory_meshes"] = num(r.accessories);
    out.obj["textures"] = num(r.textures);
    out.obj["errors"] = num(r.errors);
    out.obj["warnings"] = num(r.warnings);
    std::vector<Value> cast, tmpl;
    for (auto& n : r.castNames) cast.push_back(strVal(n));
    for (auto& n : r.templateNames) tmpl.push_back(strVal(n));
    out.obj["cast_names"] = arrVal(cast);
    out.obj["template_names"] = arrVal(tmpl);
    std::cout << toJsonPretty(out) << "\n";
    return r.errors ? 1 : 0;
  }
  std::cout
      << "🧾 SummaryBot — Vic Engine Lite context (paste this to an AI)\n"
      << "What: C++17 Roblox R6 story Shorts, 540x960, 30fps, VicCpp renderer.\n"
      << "Run from repo root. Build: cmake -B build && cmake --build build\n"
      << "Assets: python3 setup_assets.py --fetch-assets (once) / --check\n"
      << "Make video: ./build/vic-lite render examples/10sec-demo.json "
         "--out out/v.mp4 --quality high\n"
      << "Script JSON: {title, template|set, cast[], rule{trigger_word,action,"
         "who}, lines[{speaker,text,action,react}]}\n"
      << "Actions: jump walk fall spin wave sit dance shake point grow shrink\n"
      << "Cast (" << r.cast << "): " << join(r.castNames, " ") << "\n"
      << "Templates (" << r.templates << "): " << join(r.templateNames, " ")
      << "\n"
      << "Sets " << r.sets << " · examples " << r.examples << " · effects "
      << r.effects << " · vicfet items " << r.vicfetItems
      << " · accessory meshes " << r.accessories << " · textures "
      << r.textures << "\n"
      << "Create: vic-lite create character|creature|set <name> \"<desc>\" · "
         "create-template <name> \"<desc>\" · import-user <roblox-user>\n"
      << "Fetch (no API key): vic-lite search|fetch <kw> · effect fireball · "
         "fetch-set <name> \"<kw>\"\n"
      << "Preview: vic-lite preview <script> + python3 -m http.server 8000 "
         "-> /preview/ (container/ = stripped Chromium + Xvfb capture)\n"
      << "Health: " << r.errors << " error(s), " << r.warnings
      << " warning(s), " << r.fixable << " fixable"
      << (r.fixable ? " — run vic-lite vicbots fix" : "") << "\n"
      << "Full guide: SKILL.md (read before editing engine code)\n";
  int shown = 0;
  for (auto& i : r.issues)
    if (i.severity == "error" && shown++ < 8)
      std::cout << "❌ [" << i.code << "] " << i.path << ": " << i.message
                << "\n";
  return r.errors ? 1 : 0;
}

int vicbotsCmd(const std::vector<std::string>& args) {
  std::string mode = args.empty() ? "check" : args[0];
  std::string root = ".";
  bool json = false;
  for (size_t i = 1; i < args.size(); i++) {
    if (args[i] == "--json") json = true;
    else if (args[i] == "--root" && i + 1 < args.size()) root = args[++i];
    else if (args[i].rfind("--root=", 0) == 0) root = args[i].substr(7);
    else { std::cerr << "vicbots: unknown option " << args[i] << "\n"; return 1; }
  }
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    std::cerr << "vicbots: root is not a directory: " << root
              << " (run from the repo root, or pass --root <repo>)\n";
    return 1;
  }
  if (mode == "check") return checkCmd(root, json);
  if (mode == "fix") return fixCmd(root, json);
  if (mode == "summary") return summaryCmd(root, json);
  std::cerr << "vicbots: check | fix | summary [--root dir] [--json]\n";
  return 1;
}

}  // namespace viclite::vicbots
