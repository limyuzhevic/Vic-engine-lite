#include "audio.hpp"
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <vector>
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
    double d = lineDur(text);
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
}  // namespace viclite
