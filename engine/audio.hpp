#pragma once
// Vic Engine Lite — audio: built-in blip voice synth (Kokoro/Edge optional external).
#include "core.hpp"
#include <string>

namespace viclite {
void writeBlipWav(const Value& script, const std::string& path);
}  // namespace viclite
