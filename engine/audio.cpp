#include "audio.hpp"
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <vector>
#include <cstdio>
#include <iostream>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace viclite {
void writeBlipWav(const Value& script, const std::string& path) {
  int sr = 22050;
  int n = (int)(sr * totalDur(script));
  std::vector<short> samples(n, 0);
  std::map<std::string, double> pitch;
  int i = 0;
  for (auto& c : script.at("cast").arr) pitch[c.s()] = 520 + (i++) * 140;
  double acc = 0;
  for (auto& line : script.at("lines").arr) {
    std::string text = line.at("text").s();
    double d = lineDur(line);
    int words = 1;
    for (char c : text) if (c == ' ') words++;
    double f = pitch.count(line.at("speaker").s()) ? pitch[line.at("speaker").s()] : 600;
    for (int w = 0; w < words; w++) {
      double start = acc + 0.15 + w * (d - 0.3) / words;
      for (int k = 0; k < sr * 0.09; k++) {
        int idx = (int)(start * sr) + k;
        if (idx >= n) break;
        double env = 1 - (double)k / (sr * 0.09);
        samples[idx] = (short)(std::sin(2 * M_PI * f * k / sr) * env * 9000);
      }
    }
    acc += d;
  }
  std::ofstream o(path, std::ios::binary);
  auto w32 = [&](uint32_t v) { o.write((char*)&v, 4); };
  auto w16 = [&](uint16_t v) { o.write((char*)&v, 2); };
  o.write("RIFF", 4); w32(36 + n * 2); o.write("WAVEfmt ", 8); w32(16); w16(1); w16(1);
  w32(sr); w32(sr * 2); w16(2); w16(16); o.write("data", 4); w32(n * 2);
  o.write((char*)samples.data(), n * 2);
}

static std::string shQuote(const std::string& s) {
  std::string o = "'";
  for (char c : s) { if (c == '\'') o += "'\\''"; else o += c; }
  return o + "'";
}
bool kokoroReady() {
  fs::path v = rootDir() / "voice";
  return fs::exists(v / ".venv/bin/python") &&
         fs::exists(v / "models/kokoro-v1.0.onnx") &&
         fs::exists(v / "models/voices-v1.0.bin") &&
         fs::exists(v / "kokoro_tts.py");
}
bool writeKokoroWav(const std::string& scriptPath, Value& script,
                    const std::string& path, const VoiceOpts& v) {
  if (!kokoroReady()) return false;
  fs::path voice = rootDir() / "voice";
  std::string timing = path + ".timing.json";
  std::string cmd = shQuote((voice / ".venv/bin/python").string()) + " " +
      shQuote((voice / "kokoro_tts.py").string()) + " " + shQuote(scriptPath) +
      " " + shQuote(path) + " --voice " + shQuote(v.name) +
      " --speed " + std::to_string(v.speed) +
      " --pitch " + std::to_string(v.pitch) +
      " --timing " + shQuote(timing);
  if (std::system(cmd.c_str()) != 0 || !fs::exists(path)) return false;
  try {
    Value t = vjson::parse(readFile(timing));
    auto& lines = script.obj["lines"].arr;
    auto& tl = t.at("lines").arr;
    for (size_t i = 0; i < lines.size() && i < tl.size(); i++) {
      Value d; d.type = Value::Num; d.num = tl[i].at("dur").n();
      if (d.num > 0) lines[i].obj["dur"] = d;
    }
  } catch (...) { return false; }
  return true;
}
int voiceCmd(const std::string& sub, const std::string& text, const std::string& out) {
  if (sub == "check") {
    if (kokoroReady()) {
      std::cout << "🎙️ Kokoro ready: af_heart speed=1.15 pitch=x1.18 (voice/models/)\n";
      return 0;
    }
    std::cout << "🎙️ Kokoro not set up yet — run: sh voice/setup.sh\n";
    return 1;
  }
  if (sub == "say" && !text.empty()) {
    if (!kokoroReady()) { std::cerr << "run: sh voice/setup.sh\n"; return 1; }
    fs::path voice = rootDir() / "voice";
    std::string cmd = shQuote((voice / ".venv/bin/python").string()) + " " +
        shQuote((voice / "kokoro_tts.py").string()) + " --say " + shQuote(text) +
        " " + shQuote(out.empty() ? "out/voice.wav" : out);
    return std::system(cmd.c_str()) == 0 ? 0 : 1;
  }
  std::cerr << "voice check | voice say \"<text>\" [out.wav]\n";
  return 1;
}
}  // namespace viclite
