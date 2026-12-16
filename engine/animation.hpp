#pragma once
// Vic Engine Lite — animation: time-based poses (frame-rate independent,
// sampled once per rendered frame, 30fps by default).
namespace viclite {
struct Pose {
  double bob;    // vertical bounce
  double swing;  // arm swing
  int eye;       // eye size (blink / speaking)
  int mouth;     // mouth height
};
Pose characterPose(double t, bool speaking, double phase);
double cameraAngle(double t);
}  // namespace viclite
