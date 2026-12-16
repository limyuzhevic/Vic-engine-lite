#include "core.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <cstdio>

namespace viclite {
RGB hexcol(const std::string& c) {
  if (c.size() < 7) return {128, 128, 128};
  return {std::stoi(c.substr(1, 2), nullptr, 16),
          std::stoi(c.substr(3, 2), nullptr, 16),
          std::stoi(c.substr(5, 2), nullptr, 16)};
}
RGB shade(RGB c, double f) {
  auto cl = [](double v) { return std::max(0, std::min(255, (int)std::lround(v))); };
  return {cl(c.r * f), cl(c.g * f), cl(c.b * f)};
}
std::string readFile(const std::string& p) {
  std::ifstream f(p);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
fs::path rootDir() { return fs::current_path(); }
std::string scriptSetName(const Value& script) {
  std::string t = script.at("template").s();
  return t.empty() ? script.at("set").s("town-square") : t;
}
Value loadSet(const std::string& name) {
  // templates/ (built-in set templates) + library/templates/ (AI-created)
  // are checked alongside sets/ so a script can use "set":"school" or
  // "template":"school" interchangeably.
  for (auto dir : {"templates", "library/templates", "sets", "library/sets"}) {
    fs::path p = rootDir() / dir / (name + ".json");
    if (fs::exists(p)) return vjson::parse(readFile(p.string()));
  }
  return vjson::parse(readFile((rootDir() / "sets/town-square.json").string()));
}
std::map<std::string, Value> loadCast(const std::vector<std::string>& names) {
  Value base = vjson::parse(readFile((rootDir() / "characters/cast.json").string()));
  std::map<std::string, Value> out;
  for (auto& n : names) {
    std::string file = n;  // secret-agent -> secret_agent etc.
    for (auto& c : file) if (c == '-' || c == ' ') c = '_';
    fs::path lib = rootDir() / "library/characters" / (file + ".json");
    if (fs::exists(lib)) out[n] = vjson::parse(readFile(lib.string()));
    else if (base.has(file)) out[n] = base.at(file);
    else if (base.has(n)) out[n] = base.at(n);
    else out[n] = vjson::parse("{\"skin\":\"#f5cd30\",\"torso\":\"#888888\",\"legs\":\"#444444\"}");
  }
  return out;
}
double lineDur(const std::string& text) {
  int words = 1;
  for (char c : text) if (c == ' ') words++;
  return std::max(1.6, words * 0.42 + 0.5);
}
double lineDur(const Value& line) {
  double d = line.at("dur").n();
  return d > 0 ? d : lineDur(line.at("text").s());
}
double totalDur(const Value& script) {
  double d = 0.6;
  for (auto& l : script.at("lines").arr) d += lineDur(l);
  return d;
}
std::vector<std::string> wrap(const std::string& s, size_t mx) {
  std::istringstream iss(s);
  std::string w, cur;
  std::vector<std::string> lines;
  while (iss >> w) {
    if (cur.size() + 1 + w.size() > mx && !cur.empty()) { lines.push_back(cur); cur = w; }
    else cur = cur.empty() ? w : cur + " " + w;
  }
  if (!cur.empty()) lines.push_back(cur);
  if (lines.size() > 4) lines.resize(4);
  return lines;
}
std::string toJson(const Value& v) {
  switch (v.type) {
    case Value::Null: return "null";
    case Value::Bool: return v.b ? "true" : "false";
    case Value::Num: {  // asset ids are big integers: never %.10g them
      char b[40];
      if (v.num == (double)(long long)v.num && v.num < 9e15 && v.num > -9e15)
        std::snprintf(b, 40, "%lld", (long long)v.num);
      else std::snprintf(b, 40, "%.10g", v.num);
      return b;
    }
    case Value::Str: {
      std::string o = "\"";
      for (char c : v.str) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if ((unsigned char)c < 0x20) { char b[8]; std::snprintf(b, 8, "\\u%04x", c); o += b; }
        else o += c;
      }
      return o + "\"";
    }
    case Value::Arr: {
      std::string o = "[";
      for (size_t i = 0; i < v.arr.size(); i++) { if (i) o += ","; o += toJson(v.arr[i]); }
      return o + "]";
    }
    case Value::Obj: {
      std::string o = "{"; bool first = true;
      for (auto& [k, val] : v.obj) {
        if (!first) o += ","; first = false;
        o += "\"" + vjson::esc(k) + "\":" + toJson(val);
      }
      return o + "}";
    }
  }
  return "null";
}
std::string toJsonPretty(const Value& v, int indent) {
  std::string pad(indent * 2, ' '), pad2((indent + 1) * 2, ' ');
  if (v.type == Value::Obj) {
    if (v.obj.empty()) return "{}";
    std::string o = "{\n"; bool first = true;
    for (auto& [k, val] : v.obj) {
      if (!first) o += ",\n"; first = false;
      o += pad2 + "\"" + vjson::esc(k) + "\": " + toJsonPretty(val, indent + 1);
    }
    return o + "\n" + pad + "}";
  }
  if (v.type == Value::Arr) {
    if (v.arr.empty()) return "[]";
    bool scalar = true;
    for (auto& e : v.arr) if (e.type == Value::Obj || e.type == Value::Arr) scalar = false;
    if (scalar) return toJson(v);
    std::string o = "[\n";
    for (size_t i = 0; i < v.arr.size(); i++) {
      if (i) o += ",\n";
      o += pad2 + toJsonPretty(v.arr[i], indent + 1);
    }
    return o + "\n" + pad + "]";
  }
  return toJson(v);
}
}  // namespace viclite
