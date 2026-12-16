#include "captions.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace viclite::captions {
namespace {

std::string lower(std::string s) {
  for (auto& c : s) c = std::tolower((unsigned char)c);
  return s;
}
std::string upper(std::string s) {
  for (auto& c : s) c = std::toupper((unsigned char)c);
  return s;
}
double clampd(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }

void applyPreset(Style& st, const std::string& preset) {
  st.preset = lower(preset);
  if (st.preset == "off" || st.preset == "none") { st.enabled = false; return; }
  st.enabled = true;
  if (st.preset == "karaoke") {
    st.highlight = {0, 255, 136}; st.backgroundAlpha = 95; st.wordsPerChunk = 3;
  } else if (st.preset == "bold") {
    st.color = {255, 230, 0}; st.highlight = {255, 255, 255};
    st.background = {180, 0, 30}; st.backgroundAlpha = 170; st.scale = 1.12;
    st.wordsPerChunk = 3;
  } else if (st.preset == "minimal") {
    st.highlight = {125, 211, 252}; st.backgroundAlpha = 0;
    st.wordsPerChunk = 6; st.showSpeaker = false; st.scale = 0.9;
  } else {  // vic (default)
    st.preset = "vic";
    st.color = {255, 255, 255}; st.highlight = {255, 230, 0};
    st.background = {0, 0, 0}; st.backgroundAlpha = 150; st.wordsPerChunk = 4;
  }
}

}  // namespace

Style styleFor(const Value& script, const std::string& presetOverride) {
  Style st;
  const Value& c = script.at("captions");
  if (c.type == Value::Bool && !c.b) { st.enabled = false; st.preset = "off"; }
  else if (c.type == Value::Str) applyPreset(st, c.s());
  else if (c.type == Value::Obj) {
    applyPreset(st, c.at("style").s(c.at("preset").s("vic")));
    if (c.has("enabled")) st.enabled = c.at("enabled").b;
    if (c.has("color")) st.color = hexcol(c.at("color").s());
    if (c.has("highlight")) st.highlight = hexcol(c.at("highlight").s());
    if (c.has("outline")) st.outline = hexcol(c.at("outline").s());
    if (c.has("background")) st.background = hexcol(c.at("background").s());
    if (c.has("background_alpha"))
      st.backgroundAlpha = (int)clampd(c.at("background_alpha").n(), 0, 255);
    if (c.has("scale")) st.scale = clampd(c.at("scale").n(1.0), 0.5, 2.0);
    if (c.has("words_per_chunk"))
      st.wordsPerChunk = (int)clampd(c.at("words_per_chunk").n(4), 1, 10);
    if (c.has("position")) st.position = lower(c.at("position").s("lower"));
    if (c.has("show_speaker")) st.showSpeaker = c.at("show_speaker").b;
    if (c.has("uppercase")) st.uppercase = c.at("uppercase").b;
    if (c.has("word_highlight")) st.wordHighlight = c.at("word_highlight").b;
  }
  if (!presetOverride.empty()) {
    // CLI preset wins, but keep script colour/position tweaks already read.
    Style keep = st;
    applyPreset(st, presetOverride);
    if (c.type == Value::Obj) {
      if (c.has("color")) st.color = keep.color;
      if (c.has("highlight")) st.highlight = keep.highlight;
      if (c.has("position")) st.position = keep.position;
      if (c.has("scale")) st.scale = keep.scale;
    }
  }
  return st;
}

std::vector<std::string> splitWords(const std::string& text) {
  std::vector<std::string> words;
  std::istringstream iss(text);
  std::string w;
  while (iss >> w) words.push_back(w);
  return words;
}

int activeWord(const std::vector<std::string>& words, double elapsed, double dur) {
  if (words.empty()) return -1;
  if (dur <= 0) return 0;
  double total = 0;
  for (auto& w : words) total += 2.0 + std::sqrt((double)w.size());
  double target = clampd(elapsed / dur, 0.0, 0.999) * total, acc = 0;
  for (size_t i = 0; i < words.size(); i++) {
    acc += 2.0 + std::sqrt((double)words[i].size());
    if (target < acc) return (int)i;
  }
  return (int)words.size() - 1;
}

void drawCaptions(Canvas& cv, const Value& script, double t, const Style& style,
                  const std::string& speakerDisplay) {
  if (!style.enabled) return;
  auto lines = script.at("lines").arr;
  if (lines.empty()) return;
  double lineStart = 0;
  int li = currentLine(script, t, &lineStart);
  if (li < 0) return;
  const Value& line = lines[li];
  std::string text = line.at("text").s();
  auto words = splitWords(text);
  if (words.empty()) return;
  double dur = lineDur(line);
  double elapsed = std::max(0.0, t - lineStart);
  int active = style.wordHighlight ? activeWord(words, elapsed, dur) : -1;

  // Chunk the line into short phrases; show only the active phrase so the
  // caption stays big and readable full-screen.
  struct Chunk { int begin, end; };  // [begin, end)
  std::vector<Chunk> chunks;
  for (int i = 0; i < (int)words.size();) {
    int j = i, chars = 0;
    while (j < (int)words.size() && j - i < style.wordsPerChunk) {
      int add = (int)words[j].size() + (j > i ? 1 : 0);
      if (j > i && chars + add > 24) break;
      chars += add; j++;
    }
    if (j == i) j = i + 1;
    chunks.push_back({i, j});
    i = j;
  }
  Chunk chunk = chunks.back();
  for (auto& c : chunks)
    if (active >= c.begin && active < c.end) chunk = c;
  if (active < 0) chunk = chunks.front();

  // Layout at native resolution: font scale follows output width, so
  // 1080x1920 captions are drawn sharp, not upscaled from 540x960.
  double resScale = cv.w / 540.0;
  int scale = (int)std::lround(clampd(4.0 * resScale * style.scale, 2.0, 14.0));
  int charW = 6 * scale;
  int maxChars = std::max(8, (int)(cv.w * 0.86) / charW);
  // Wrap the chunk's words into display lines (word indices kept).
  std::vector<std::vector<int>> rows;
  std::vector<int> row;
  int rowChars = 0;
  for (int i = chunk.begin; i < chunk.end; i++) {
    int add = (int)words[i].size() + (row.empty() ? 0 : 1);
    if (!row.empty() && rowChars + add > maxChars) {
      rows.push_back(row); row.clear(); rowChars = 0; add = (int)words[i].size();
    }
    row.push_back(i); rowChars += add;
  }
  if (!row.empty()) rows.push_back(row);
  if (rows.size() > 3) rows.resize(3);

  auto rowText = [&](const std::vector<int>& r) {
    std::string s;
    for (size_t k = 0; k < r.size(); k++) { if (k) s += " "; s += words[r[k]]; }
    return style.uppercase ? upper(s) : s;
  };
  int lineH = 9 * scale;
  int padX = 5 * scale, padY = 3 * scale;
  int blockW = 0;
  for (auto& r : rows) blockW = std::max(blockW, textWidth(rowText(r), scale));
  blockW += padX * 2;
  int blockH = (int)rows.size() * lineH + padY * 2;
  int blockX = (cv.w - blockW) / 2;
  double bottomFrac = style.position == "center" ? 0.62
                      : style.position == "bottom" ? 0.945 : 0.865;
  int blockY = (int)(cv.h * bottomFrac) - blockH;
  blockY = std::max((int)(cv.h * 0.08), std::min(blockY, cv.h - blockH - 4));

  // Pop-in: the phrase scales/rises a touch when it first appears.
  double chunkStart = dur * (double)chunk.begin / std::max(1, (int)words.size());
  double pop = clampd((elapsed - chunkStart) / 0.12, 0.0, 1.0);
  blockY += (int)((1.0 - pop) * 3 * scale);

  if (style.backgroundAlpha > 0)
    cv.roundedRect(blockX, blockY, blockW, blockH, 4 * scale,
                   style.background, style.backgroundAlpha);

  // Speaker chip above the caption block.
  if (style.showSpeaker && !speakerDisplay.empty()) {
    int chipScale = std::max(2, scale / 2);
    std::string name = upper(speakerDisplay);
    int chipW = textWidth(name, chipScale) + 6 * chipScale;
    int chipH = 7 * chipScale + 4 * chipScale;
    int chipX = (cv.w - chipW) / 2, chipY = blockY - chipH - 2 * scale;
    if (chipY > 0) {
      cv.roundedRect(chipX, chipY, chipW, chipH, chipH / 2,
                     style.highlight, 235);
      drawText(cv, name, cv.w / 2, chipY + 2 * chipScale, chipScale,
               {10, 10, 10}, 0);
    }
  }

  int outline = std::max(2, (int)std::lround(scale * 0.65));
  for (size_t ri = 0; ri < rows.size(); ri++) {
    std::string full = rowText(rows[ri]);
    int x = cv.w / 2 - textWidth(full, scale) / 2;
    int y = blockY + padY + (int)ri * lineH;
    for (size_t k = 0; k < rows[ri].size(); k++) {
      int wi = rows[ri][k];
      std::string word = style.uppercase ? upper(words[wi]) : words[wi];
      int ww = textWidth(word, scale);
      bool isActive = wi == active;
      if (isActive && style.preset != "minimal") {
        // Highlight pill behind the spoken word (slight lift = pop).
        cv.roundedRect(x - scale, y - scale, ww + 2 * scale, 9 * scale,
                       2 * scale, style.highlight, 255);
        drawTextAt(cv, word, x, y - scale / 3, scale, {10, 10, 10}, 0);
      } else {
        RGB col = wi < active ? style.color : shade(style.color, 0.82);
        if (!style.wordHighlight) col = style.color;
        drawTextAt(cv, word, x, y, scale, col, outline, style.outline);
      }
      x += ww + charW;
    }
  }

  // Thin progress bar inside the pill: how far through the line we are.
  if (style.backgroundAlpha > 0 && dur > 0) {
    int barW = blockW - padX * 2;
    int done = (int)(barW * clampd(elapsed / dur, 0.0, 1.0));
    int barY = blockY + blockH - std::max(2, scale / 2) - 2;
    cv.roundedRect(blockX + padX, barY, barW, std::max(2, scale / 2),
                   scale / 2, {255, 255, 255}, 70);
    if (done > 0)
      cv.roundedRect(blockX + padX, barY, done, std::max(2, scale / 2),
                     scale / 2, style.highlight, 255);
  }
}

void drawTitle(Canvas& cv, const Value& script, double t, const Style& style) {
  std::string title = script.at("title").s();
  if (title.empty()) return;
  bool always = script.at("title_always").b;
  if (!always && t > 2.8) return;
  double resScale = cv.w / 540.0;
  int scale = (int)std::lround(clampd(3.0 * resScale, 2.0, 10.0));
  int maxChars = std::max(10, (int)(cv.w * 0.88) / (6 * scale));
  auto rows = wrap(upper(title), (size_t)maxChars);
  if (rows.size() > 2) rows.resize(2);
  int lineH = 9 * scale, padX = 5 * scale, padY = 3 * scale;
  int blockW = 0;
  for (auto& r : rows) blockW = std::max(blockW, textWidth(r, scale));
  blockW += padX * 2;
  int blockH = (int)rows.size() * lineH + padY * 2;
  int blockX = (cv.w - blockW) / 2;
  int blockY = (int)(cv.h * 0.042);  // top safe area
  cv.roundedRect(blockX, blockY, blockW, blockH, 4 * scale, {0, 0, 0}, 130);
  int outline = std::max(2, (int)std::lround(scale * 0.6));
  for (size_t i = 0; i < rows.size(); i++)
    drawText(cv, rows[i], cv.w / 2, blockY + padY + (int)i * lineH, scale,
             style.highlight, outline);
}

}  // namespace viclite::captions
