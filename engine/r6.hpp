#pragma once
// Real Roblox R6 rig (classic blocky avatar), researched proportions:
//   Torso  2 x 2 x 1 studs
//   Arms   1 x 2 x 1 studs, flush against torso sides (4-stud shoulder span)
//   Legs   1 x 2 x 1 studs, flush side by side under torso (no gap)
//   Head   1.2 x 1.2 x 1.2 stud barrel (SpecialMesh cylinder w/ bevelled
//          top+bottom), classic smile face decal on the front
//   Total height 5.2 studs. Joints: shoulders at torso top corners,
//   hips at torso bottom, neck on torso top centre.
// Engine units: 1 unit = 2 studs, so torso 1x1x0.5, limbs 0.5x1x0.5,
// head 0.6 diameter x 0.6 tall, total 2.6 units.
// Classic clothing: 585x559 template, shirt = torso+arms, pants = hips+legs,
// same UV rectangles for both (see regions below).
#include "core.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace viclite::r6 {
inline constexpr double STUD = 0.5;              // 1 stud in engine units
// Real R6 proportions exactly as authored in assets/roblox_r6 (no widening:
// widening is what made characters look wrong). Kept as constants so the
// placement math stays in one place.
inline constexpr double CHUNK_XZ = 1.00;         // width/depth multiplier
inline constexpr double CHUNK_Y = 1.00;          // height multiplier
inline constexpr double HEAD_CHUNK = 1.00;       // extra head size
inline constexpr double TORSO_W = 2 * STUD, TORSO_H = 2 * STUD, TORSO_D = 1 * STUD;
inline constexpr double LIMB_W = 1 * STUD, LIMB_H = 2 * STUD, LIMB_D = 1 * STUD;
inline constexpr double HEAD_D = 1.2 * STUD, HEAD_H = 1.2 * STUD;
inline constexpr double LEG_TOP = LIMB_H;                 // 1.0 hip joint
inline constexpr double TORSO_TOP = LEG_TOP + TORSO_H;    // 2.0 shoulder/neck
inline constexpr double HEAD_TOP = 2.55;  // model: feet -2, head top 3.101 studs
inline constexpr double ARM_X = TORSO_W / 2 + LIMB_W / 2; // 0.75 flush
inline constexpr double LEG_X = LIMB_W / 2;               // 0.25 flush pair

struct Texture {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;  // w*h*4
  bool ok() const { return w > 0 && h > 0; }
  // nearest sample, u/v in 0..1 (v down)
  void sample(float u, float v, float& r, float& g, float& b, float& a) const {
    int x = std::max(0, std::min(w - 1, (int)(u * w)));
    int y = std::max(0, std::min(h - 1, (int)(v * h)));
    const uint8_t* p = &rgba[((size_t)y * w + x) * 4];
    r = p[0] / 255.f; g = p[1] / 255.f; b = p[2] / 255.f; a = p[3] / 255.f;
  }
};
using TexPtr = std::shared_ptr<const Texture>;
// Cached PNG load (library/textures/<name>_<kind>.png); nullptr if missing.
TexPtr clothingTexture(const std::string& charName, const std::string& kind);
// Real R6 body atlas (library/body/<name>_body.png: body colours + shirt/
// pants composited, mesh UVs) and face decal; nullptr if missing.
TexPtr bodyTexture(const std::string& charName);
TexPtr faceTexture(const std::string& charName);
TexPtr classicFaceTexture(bool speaking);
// Any PNG under library/ (accessory textures), cached; nullptr if missing.
TexPtr libraryTexture(const std::string& relPath);

struct UVRect { float x, y, w, h; };  // pixels in 585x559 template
struct FaceUV { UVRect front, back, right, left, top, bottom; };
// Classic template rectangles (x,y,w,h), verified against template spec.
inline FaceUV torsoUV() {
  return {{231,74,128,128},{427,74,128,128},{165,74,64,128},
          {361,74,64,128},{231,8,128,64},{231,204,128,64}};
}
inline FaceUV rightLimbUV() {  // character's right arm (shirt) / leg (pants)
  return {{217,355,64,128},{85,355,64,128},{151,355,64,128},
          {19,355,64,128},{217,289,64,64},{217,485,64,64}};
}
inline FaceUV leftLimbUV() {
  return {{308,355,64,128},{440,355,64,128},{506,355,64,128},
          {374,355,64,128},{308,289,64,64},{308,485,64,64}};
}
}  // namespace viclite::r6
