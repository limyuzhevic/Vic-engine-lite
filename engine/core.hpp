#pragma once
// Vic Engine Lite — core: config, colour, file/script helpers.
#include "../include/json.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace viclite {
using vjson::Value;
namespace fs = std::filesystem;

inline constexpr int W = 540;
inline constexpr int H = 960;
inline constexpr int FPS = 30;  // default render frame rate

struct RGB { int r, g, b; };
RGB hexcol(const std::string& c);
RGB shade(RGB c, double f);

std::string readFile(const std::string& p);
fs::path rootDir();
Value loadSet(const std::string& name);
// Set name for a script: "template" wins over "set" (templates/ folder).
std::string scriptSetName(const Value& script);
std::map<std::string, Value> loadCast(const std::vector<std::string>& names);
std::string toJson(const Value& v);
std::string toJsonPretty(const Value& v, int indent = 0);
double lineDur(const std::string& text);
double lineDur(const Value& line);  // honors explicit "dur" (Kokoro timing)
double totalDur(const Value& script);
std::vector<std::string> wrap(const std::string& s, size_t mx);
}  // namespace viclite
