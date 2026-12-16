// Minimal vendored JSON parser (header-only, MIT-style, written for Vic Engine Lite)
#pragma once
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <stdexcept>
#include <cctype>
namespace vjson {
struct Value {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  bool b = false; double num = 0; std::string str;
  std::vector<Value> arr; std::map<std::string, Value> obj;
  const Value& at(const std::string& k) const { auto it = obj.find(k); if (it == obj.end()) { static Value empty; return empty; } return it->second; }
  bool has(const std::string& k) const { return obj.count(k) > 0; }
  std::string s(const std::string& d = "") const { return type == Str ? str : d; }
  double n(double d = 0) const { return type == Num ? num : d; }
};
struct Parser {
  const char* p; const char* end;
  void ws() { while (p < end && std::isspace((unsigned char)*p)) p++; }
  Value parse() { ws(); return value(); }
  Value value() {
    ws(); if (p >= end) throw std::runtime_error("json eof");
    if (*p == '{') { p++; Value v; v.type = Value::Obj; ws();
      if (*p == '}') { p++; return v; }
      while (true) { ws(); auto k = string(); ws(); if (*p != ':') throw std::runtime_error("json :"); p++;
        v.obj[k] = value(); ws(); if (*p == ',') { p++; continue; } if (*p == '}') { p++; break; } throw std::runtime_error("json }"); }
      return v; }
    if (*p == '[') { p++; Value v; v.type = Value::Arr; ws();
      if (*p == ']') { p++; return v; }
      while (true) { v.arr.push_back(value()); ws(); if (*p == ',') { p++; continue; } if (*p == ']') { p++; break; } throw std::runtime_error("json ]"); }
      return v; }
    if (*p == '"') { Value v; v.type = Value::Str; v.str = string(); return v; }
    if (std::string(p, std::min<size_t>(4, end-p)) == "true") { p += 4; Value v; v.type = Value::Bool; v.b = true; return v; }
    if (std::string(p, std::min<size_t>(5, end-p)) == "false") { p += 5; Value v; v.type = Value::Bool; return v; }
    if (std::string(p, std::min<size_t>(4, end-p)) == "null") { p += 4; return Value(); }
    char* e; Value v; v.type = Value::Num; v.num = std::strtod(p, &e); p = e; return v;
  }
  std::string string() {
    if (*p != '"') throw std::runtime_error("json string"); p++; std::string out;
    while (p < end && *p != '"') { if (*p == '\\') { p++; char c = *p++;
        if (c == 'u' && end - p >= 4) { unsigned cp = 0;
          for (int i = 0; i < 4; i++) { char h = *p++; cp <<= 4;
            cp += h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h - 'A' + 10; }
          if (cp < 0x80) out += (char)cp;
          else if (cp < 0x800) { out += (char)(0xC0 | cp >> 6); out += (char)(0x80 | (cp & 63)); }
          else { out += (char)(0xE0 | cp >> 12); out += (char)(0x80 | ((cp >> 6) & 63));
                 out += (char)(0x80 | (cp & 63)); }
        } else out += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
      } else out += *p++; }
    p++; return out;
  }
};
inline Value parse(const std::string& s) { Parser ps{s.data(), s.data() + s.size()}; return ps.parse(); }
inline std::string esc(const std::string& s) { std::string o; for (char c : s) { if (c=='"'||c=='\\') o+='\\'; o+=c; } return o; }
} // namespace vjson
