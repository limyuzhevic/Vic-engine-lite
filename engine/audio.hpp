#pragma once
// Vic Engine Lite — audio: Kokoro TTS high-pitch voice (voice/) with
// built-in blip synth fallback.
#include "core.hpp"
#include <string>

namespace viclite {
struct VoiceOpts {
  std::string mode = "kokoro";   // kokoro | blip | off
  std::string name = "af_heart"; // bright, high-pitched
  double speed = 1.15;
  double pitch = 1.18;           // pitch-shift up, duration preserved
};
bool kokoroReady();
// Speak script lines with Kokoro -> wav; injects real slot durations into
// script lines ("dur") so captions/logic sync to the voice. False = not set
// up / failed (caller falls back to blips).
bool writeKokoroWav(const std::string& scriptPath, Value& script,
                    const std::string& path, const VoiceOpts& v);
void writeBlipWav(const Value& script, const std::string& path);
int voiceCmd(const std::string& sub, const std::string& text, const std::string& out);
}  // namespace viclite
