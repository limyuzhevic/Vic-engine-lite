#pragma once
// Vic Captions — burned-in caption system for Vic Engine Lite.
//
// Captions are rendered into every video frame (never a sidecar/subtitle
// track): chunked phrases, the currently-spoken word highlighted karaoke
// style, thick outline + soft backing pill, and a Shorts/TikTok safe area
// (clear of the bottom platform UI). Script control:
//
//   "captions": {
//     "style": "vic" | "karaoke" | "bold" | "minimal" | "off",
//     "color": "#ffffff", "highlight": "#ffe600", "outline": "#000000",
//     "position": "lower" | "center" | "bottom",
//     "scale": 1.0, "words_per_chunk": 4,
//     "background_alpha": 150, "show_speaker": true, "uppercase": true
//   }
//
// A plain string ("captions": "karaoke") or false also works. The CLI
// --captions <style> overrides the script preset.
#include "renderer.hpp"
#include <string>

namespace viclite::captions {

struct Style {
  bool enabled = true;
  std::string preset = "vic";
  RGB color{255, 255, 255};
  RGB highlight{255, 230, 0};
  RGB outline{0, 0, 0};
  RGB background{0, 0, 0};
  int backgroundAlpha = 150;   // 0 = no backing pill
  double scale = 1.0;
  int wordsPerChunk = 3; // viral shorts: 1-3 words at a time
  std::string position = "lower";  // lower | center | bottom
  bool showSpeaker = true;
  bool uppercase = true;
  bool wordHighlight = true;
};

// Resolve style from script["captions"] (+ optional CLI preset override).
Style styleFor(const Value& script, const std::string& presetOverride = "");

// Index of the word being spoken at `elapsed` seconds into a line whose
// total duration is `dur`, weighted by word length. -1 when no words.
int activeWord(const std::vector<std::string>& words, double elapsed, double dur);
std::vector<std::string> splitWords(const std::string& text);

// Burn the current line's caption into the frame at time t.
// `speakerDisplay` is the pretty name for the speaker chip ("" hides it).
void drawCaptions(Canvas& cv, const Value& script, double t, const Style& style,
                  const std::string& speakerDisplay = "");

// Burn the hook title into the top safe area (first seconds, or always
// when script["title_always"] is true).
void drawTitle(Canvas& cv, const Value& script, double t, const Style& style);

}  // namespace viclite::captions
