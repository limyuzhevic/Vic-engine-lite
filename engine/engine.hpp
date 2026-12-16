#pragma once
// Vic Engine Lite — engine pipeline: render (30fps default), create, import.
#include "core.hpp"
#include "audio.hpp"
#include <string>

namespace viclite {
int renderCmd(const std::string& scriptPath, const std::string& out, int fps = FPS,
              const std::string& quality = "balanced", int threads = 0,
              const std::string& renderer = "viccpp",
              const VoiceOpts& voice = VoiceOpts(),
              const OutputConfig& output = OutputConfig());
int createCmd(const std::string& kind, const std::string& name, const std::string& desc);
// Story logic: print the action timeline (jump/walk/fall/... + rule triggers).
int logicCmd(const std::string& scriptPath, double at = -1);
// Three.js preview: export resolved script+set+cast to preview/scene.json.
int previewCmd(const std::string& scriptPath, const std::string& out);
}  // namespace viclite
