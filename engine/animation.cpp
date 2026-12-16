#include "animation.hpp"
#include <cmath>

namespace viclite {
Pose characterPose(double t, bool speaking, double phase) {
  Pose p;
  p.bob = std::abs(std::sin(t * 3 + phase)) * (speaking ? 0.09 : 0.04);
  p.swing = std::sin(t * 3 + phase) * (speaking ? 0.35 : 0.12);
  p.eye = (speaking && std::sin(t * 10) > 0) ? 2 : 4;
  p.mouth = speaking ? 5 : 3;
  return p;
}
double cameraAngle(double t) { return std::sin(t * 0.25) * 0.06; }
}  // namespace viclite
