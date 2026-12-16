// Minimal vendored JSON parser (header-only, MIT-style, written for Vic Engine Lite)
// Strict: trailing garbage, trailing commas, bare words, NaN/Infinity,
// unterminated strings and bad escapes are errors (vicbots relies on this
// to flag bad JSON). A UTF-8 BOM is tolerated. Numbers are doubles, so
// asset ids above 2^53 lose precision — keep those as strings in JSON.
#pragma once
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <stdexcept>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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
  const char* p; const char* end; int depth = 0;
  void ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
  bool eat(char c) { ws(); if (p < end && *p == c) { p++; return true; } return false; }
  Value parse() {
    if (end - p >= 3 && (unsigned char)p[0] == 0xEF &&
        (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    Value v = value(); ws();
    if (p != end) throw std::runtime_error("json trailing data");
    return v;
  }
  Value value() {
    if (++depth > 200) throw std::runtime_error("json too deep");
    Value v = valueInner();
    depth--;
    return v;
  }
  Value valueInner() {
    ws(); if (p >= end) throw std::runtime_error("json eof");
    if (*p == '{') { p++; Value v; v.type = Value::Obj;
      if (eat('}')) return v;
      while (true) { ws(); auto k = string();
        if (!eat(':')) throw std::runtime_error("json :");
        v.obj[k] = value();
        if (eat(',')) continue;
        if (eat('}')) break;
        throw std::runtime_error("json }"); }
      return v; }
    if (*p == '[') { p++; Value v; v.type = Value::Arr;
      if (eat(']')) return v;
      while (true) { v.arr.push_back(value());
        if (eat(',')) continue;
        if (eat(']')) break;
        throw std::runtime_error("json ]"); }
      return v; }
    if (*p == '"') { Value v; v.type = Value::Str; v.str = string(); return v; }
    if (literal("true")) { Value v; v.type = Value::Bool; v.b = true; return v; }
    if (literal("false")) { Value v; v.type = Value::Bool; return v; }
    if (literal("null")) return Value();
    return number();
  }
  bool literal(const char* lit) {
    size_t n = std::char_traits<char>::length(lit);
    if ((size_t)(end - p) < n || std::string(p, n) != lit) return false;
    p += n; return true;
  }
  Value number() {
    const char* start = p;
    if (p < end && *p == '-') p++;
    if (p < end && *p == '0') p++;
    else if (p < end && *p >= '1' && *p <= '9')
      while (p < end && std::isdigit((unsigned char)*p)) p++;
    else throw std::runtime_error("json value");
    if (p < end && *p == '.') { p++;
      if (p >= end || !std::isdigit((unsigned char)*p))
        throw std::runtime_error("json number");
      while (p < end && std::isdigit((unsigned char)*p)) p++; }
    if (p < end && (*p == 'e' || *p == 'E')) { p++;
      if (p < end && (*p == '+' || *p == '-')) p++;
      if (p >= end || !std::isdigit((unsigned char)*p))
        throw std::runtime_error("json number");
      while (p < end && std::isdigit((unsigned char)*p)) p++; }
    Value v; v.type = Value::Num;
    v.num = std::strtod(std::string(start, p).c_str(), nullptr);
    if (!std::isfinite(v.num)) throw std::runtime_error("json number range");
    return v;
  }
  unsigned hex4() {
    if (end - p < 4) throw std::runtime_error("json \\u");
    unsigned cp = 0;
    for (int i = 0; i < 4; i++) { char h = *p++; cp <<= 4;
      if (h >= '0' && h <= '9') cp += h - '0';
      else if (h >= 'a' && h <= 'f') cp += h - 'a' + 10;
      else if (h >= 'A' && h <= 'F') cp += h - 'A' + 10;
      else throw std::runtime_error("json \\u"); }
    return cp;
  }
  static void utf8(std::string& out, unsigned cp) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | cp >> 6); out += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { out += (char)(0xE0 | cp >> 12);
      out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
    else { out += (char)(0xF0 | cp >> 18); out += (char)(0x80 | ((cp >> 12) & 63));
      out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
  }
  std::string string() {
    ws();
    if (p >= end || *p != '"') throw std::runtime_error("json string");
    p++; std::string out;
    while (true) {
      if (p >= end) throw std::runtime_error("json unterminated string");
      char c = *p++;
      if (c == '"') break;
      if ((unsigned char)c < 0x20) throw std::runtime_error("json control char");
      if (c != '\\') { out += c; continue; }
      if (p >= end) throw std::runtime_error("json escape");
      char e = *p++;
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': { unsigned cp = hex4();
          if (cp >= 0xD800 && cp <= 0xDBFF) {  // high surrogate: pair or replace
            if (end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
              const char* save = p; p += 2; unsigned lo = hex4();
              if (lo >= 0xDC00 && lo <= 0xDFFF)
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
              else { p = save; cp = 0xFFFD; }
            } else cp = 0xFFFD;
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) cp = 0xFFFD;
          utf8(out, cp); break; }
        default: throw std::runtime_error("json escape");
      }
    }
    return out;
  }
};
inline Value parse(const std::string& s) { Parser ps{s.data(), s.data() + s.size()}; return ps.parse(); }
inline std::string esc(const std::string& s) {
  std::string o;
  for (char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\b': o += "\\b"; break;
      case '\f': o += "\\f"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '\t': o += "\\t"; break;
      default:
        if ((unsigned char)c < 0x20) { char b[8]; std::snprintf(b, 8, "\\u%04x", (unsigned char)c); o += b; }
        else o += c;
    }
  }
  return o;
}
} // namespace vjson
