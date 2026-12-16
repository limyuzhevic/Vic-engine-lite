#pragma once
// Vic Engine Lite — renderer: software 3D (R6 blocky), scene frame.
// Canvas is resolution-aware: the same scene fills any 9:16 output
// (540x960 preview or native 1080x1920 full-screen) with no letterbox.
#include "core.hpp"
#include "logic.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace viclite {
struct Canvas {
  int w = W, h = H;
  std::vector<unsigned char> buf;
  Canvas() : buf((size_t)W * H * 3) {}
  Canvas(int width, int height)
      : w(width), h(height), buf((size_t)width * height * 3) {}
  void set(int x, int y, RGB c) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    size_t i = ((size_t)y * w + x) * 3;
    buf[i] = (unsigned char)c.r; buf[i + 1] = (unsigned char)c.g;
    buf[i + 2] = (unsigned char)c.b;
  }
  void blend(int x, int y, RGB c, int alpha) {  // alpha 0..255
    if (x < 0 || y < 0 || x >= w || y >= h || alpha <= 0) return;
    if (alpha >= 255) { set(x, y, c); return; }
    size_t i = ((size_t)y * w + x) * 3;
    int ia = 255 - alpha;
    buf[i]     = (unsigned char)((c.r * alpha + buf[i] * ia) / 255);
    buf[i + 1] = (unsigned char)((c.g * alpha + buf[i + 1] * ia) / 255);
    buf[i + 2] = (unsigned char)((c.b * alpha + buf[i + 2] * ia) / 255);
  }
  void rect(int x, int y, int rw, int rh, RGB c) {
    for (int j = std::max(0, y); j < std::min(h, y + rh); j++)
      for (int i = std::max(0, x); i < std::min(w, x + rw); i++) set(i, j, c);
  }
  void roundedRect(int x, int y, int rw, int rh, int radius, RGB c, int alpha) {
    radius = std::max(0, std::min(radius, std::min(rw, rh) / 2));
    for (int j = y; j < y + rh; j++)
      for (int i = x; i < x + rw; i++) {
        int dx = i < x + radius ? x + radius - i
                 : i >= x + rw - radius ? i - (x + rw - radius - 1) : 0;
        int dy = j < y + radius ? y + radius - j
                 : j >= y + rh - radius ? j - (y + rh - radius - 1) : 0;
        if (dx * dx + dy * dy <= radius * radius) blend(i, j, c, alpha);
      }
  }
  void circle(int cx, int cy, int r, RGB c) {
    for (int y = cy - r; y < cy + r; y++)
      for (int x = cx - r; x < cx + r; x++)
        if ((x - cx) * (x - cx) + (y - cy) * (y - cy) < r * r) set(x, y, c);
  }
  void poly(std::vector<std::pair<double, double>> pts, RGB c) {
    double mn = 1e9, mx = -1e9;
    for (auto& p : pts) { mn = std::min(mn, p.second); mx = std::max(mx, p.second); }
    for (int y = std::max(0, (int)std::floor(mn));
         y <= std::min(h - 1, (int)std::ceil(mx)); y++) {
      std::vector<double> xs;
      for (size_t i = 0; i < pts.size(); i++) {
        auto [x1, y1] = pts[i]; auto [x2, y2] = pts[(i + 1) % pts.size()];
        if ((y1 <= y && y2 > y) || (y2 <= y && y1 > y))
          xs.push_back(x1 + (y - y1) / (y2 - y1) * (x2 - x1));
      }
      std::sort(xs.begin(), xs.end());
      for (size_t k = 0; k + 1 < xs.size(); k += 2)
        for (int x = std::max(0, (int)std::ceil(xs[k]));
             x <= std::min(w - 1, (int)xs[k + 1]); x++) set(x, y, c);
    }
  }
  void gradient(RGB a, RGB b) {
    for (int y = 0; y < h; y++) {
      double t = (double)y / h;
      rect(0, y, w, 1, {(int)(a.r + (b.r - a.r) * t),
                        (int)(a.g + (b.g - a.g) * t),
                        (int)(a.b + (b.b - a.b) * t)});
    }
  }
};
struct Proj { double x, y, s; };
// Project world -> screen for a canvas of the given size (full-screen
// fill: horizon + scale follow the output, scene reaches every edge).
Proj project(double x, double y, double z, double t, int outW, int outH);
Proj project(double x, double y, double z, double t);  // base 540x960
void box(Canvas& cv, double x, double y, double z, double w, double h, double d, RGB col, double t);
// 5x7 bitmap font. scale = pixel size of one glyph cell unit.
int textWidth(const std::string& str, int scale);
void drawTextAt(Canvas& cv, std::string str, int x, int y, int scale, RGB col,
                int outline = 2, RGB outlineCol = {0, 0, 0});
void drawText(Canvas& cv, std::string str, int cx, int y, int scale, RGB col,
              int outline = 2);
void character(Canvas& cv, const Value& ch, double x, double z, double t, bool speaking, double phase,
               const ActorState& st = ActorState{});
void prop(Canvas& cv, const Value& p, double t);
Canvas frame(const Value& script, double t,
             const OutputConfig& out = OutputConfig());
}  // namespace viclite
