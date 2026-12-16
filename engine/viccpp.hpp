#pragma once
// VicCpp — Vic Engine Lite's core render engine (C++17, software rasterizer).
//
// Pipeline: scene (world-space triangles, static set cached) -> frustum +
// backface culling -> projection -> tile-parallel rasterization (persistent
// thread pool, 64x64 tiles, incremental edge functions, z-buffer, per-vertex
// gradient shading) -> transparent shadow pass -> SSAA downsample -> text
// overlay. Contiguous frame/depth buffers, no per-pixel allocation: the hot
// loops are simple float math the compiler auto-vectorizes (SIMD-friendly).
//
// Quality presets: fast | balanced (default) | high | ultra
//   fast     1x, no shadows, flat shading
//   balanced 1x, blob shadows, gradient shading, threads
//   high     2x SSAA, soft shadows, gradient shading, threads
//   ultra    2x SSAA, soft shadows + studs detail, threads
#include "core.hpp"
#include "renderer.hpp"  // Canvas (output + text overlay)
#include <string>
#include <vector>

namespace viclite::viccpp {

enum class Quality { Fast, Balanced, High, Ultra };
Quality parseQuality(const std::string& s);          // unknown -> Balanced
const char* qualityName(Quality q);

struct Stats {
  long trisSubmitted = 0, trisCulled = 0, trisDrawn = 0;
  double ms = 0;
  int threads = 1, ssaa = 1;
  bool staticCacheHit = false;
};

// Persistent renderer: reuses frame/depth buffers, thread pool and the
// cached static-set geometry across frames (one instance per render job).
class Renderer {
 public:
  explicit Renderer(Quality q = Quality::Balanced, int threads = 0,
                    OutputConfig out = OutputConfig());
  ~Renderer();
  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;

  // Render one frame of `script` at time t, native output size
  // (default 540x960; 1080x1920 full-screen via OutputConfig).
  Canvas frame(const Value& script, double t);
  const Stats& stats() const { return stats_; }
  Quality quality() const { return quality_; }
  const OutputConfig& output() const { return out_; }

 private:
  struct Impl;
  Impl* impl_;
  Quality quality_;
  OutputConfig out_;
  Stats stats_;
};

// Benchmark old painter renderer vs VicCpp on the same script/times.
// Returns process exit code; prints ms/frame + fps for each.
int benchCmd(const std::string& scriptPath, int frames);

}  // namespace viclite::viccpp
