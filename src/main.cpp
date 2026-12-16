// Vic Engine Lite — C++17 only. Thin CLI; engine lives in engine/
// (core / renderer / animation / audio). Default render: 30fps.
#include "../engine/engine.hpp"
#include "../engine/audio.hpp"
#include "../engine/avatars.hpp"
#include "../engine/viccpp.hpp"
#include "../engine/templates.hpp"
#include "../vicfet/vicfet.hpp"
#include "../vicbots/vicbots.hpp"
#include <iostream>
#include <string>
#include <vector>
#include <cstdio>

int main(int argc, char** argv) {
  std::vector<std::string> args(argv + 1, argv + argc);
  if (args.empty() || args[0] == "help") {
    std::cout << "Vic Engine Lite (C++17, 30fps default)\n"
      "  vic-lite render <script.json> [--out out.mp4] [--fps 30]\n"
      "      [--quality fast|balanced|high|ultra] [--threads N] [--renderer viccpp|old]\n"
      "      [--voice kokoro|blip] [--voice-name af_heart] [--voice-speed 1.15] [--voice-pitch 1.18]\n"
      "      [--fullscreen | --1080 | --resolution 1080x1920]  full-screen 9:16 fill, native res\n"
      "      [--captions vic|karaoke|bold|minimal|off]  burned-in word-highlight captions\n"
      "  vic-lite voice check|say \"<text>\" [out.wav]  Kokoro high-pitch voice (voice/)\n"
      "  vic-lite bench <script.json> [--frames 90]  VicCpp vs old renderer\n"
      "  vic-lite create <character|creature|set> <name> \"<description>\"\n"
      "  vic-lite avatars [--offline] [--no-download] [--sheet library/character-sheet.png]\n"
      "      core cast (Vic/Teacher/Secret Agent/Mayor/...) via Roblox Open Cloud + public APIs\n"
      "  vic-lite sheet [--out library/character-sheet.png] [--demo-frame out/avatar-demo.png]\n"
      "  vic-lite import-user <roblox-username>  avatar + worn items -> library/characters/\n"
      "  vic-lite logic <script.json> [--at 1.5]   story actions timeline\n"
      "  vic-lite preview <script.json>            export Three.js preview/scene.json\n"
      "  vic-lite search <keyword> [--limit 10]   vicfet marketplace search (no API key)\n"
      "  vic-lite fetch <id|keyword>              vicfet fetch+cache item -> library/vicfet/\n"
      "  vic-lite effect <fireball|portal|lightning|explosion|magic|snow|hearts|stars>\n"
      "  vic-lite fetch-set <name> \"<keyword>\"  vicfet build set from marketplace items\n"
      "  vic-lite vicfet-list                     cached fetched items\n"
      "  vic-lite templates                       list set templates (templates/)\n"
      "  vic-lite template <name>                 show + validate a template\n"
      "  vic-lite create-template <name> \"<desc>\" [--force]  AI-create + save template\n"
      "  vic-lite templates-sheet [--out f.png]   contact sheet of all templates\n"
      "  vic-lite vicbots check|fix|summary [--root dir] [--json]  tiny helper bots\n"
      "Voice: Kokoro TTS af_heart high-pitch (sh voice/setup.sh once), blip fallback.\n";
    return 0;
  }
  try {
    if (args[0] == "render") {
      std::string out = "out/video.mp4", quality = "balanced", renderer = "viccpp";
      viclite::VoiceOpts voice;
      viclite::OutputConfig output;
      int fps = viclite::FPS, threads = 0;
      for (size_t i = 2; i < args.size(); i++) {
        if (args[i] == "--fullscreen" || args[i] == "--1080") {
          output.width = 1080; output.height = 1920; continue;
        }
        if (i + 1 >= args.size()) break;
        if (args[i] == "--out") out = args[i + 1];
        if (args[i] == "--fps") fps = std::stoi(args[i + 1]);
        if (args[i] == "--quality") quality = args[i + 1];
        if (args[i] == "--threads") threads = std::stoi(args[i + 1]);
        if (args[i] == "--renderer") renderer = args[i + 1];
        if (args[i] == "--voice") voice.mode = args[i + 1];
        if (args[i] == "--voice-name") voice.name = args[i + 1];
        if (args[i] == "--voice-speed") voice.speed = std::stod(args[i + 1]);
        if (args[i] == "--voice-pitch") voice.pitch = std::stod(args[i + 1]);
        if (args[i] == "--captions") output.captionPreset = args[i + 1];
        if (args[i] == "--resolution" || args[i] == "--size") {
          int w = 0, h = 0;
          if (std::sscanf(args[i + 1].c_str(), "%dx%d", &w, &h) != 2) {
            std::cerr << "resolution must look like 1080x1920\n"; return 1;
          }
          output.width = w; output.height = h;
        }
      }
      if (fps < 1 || fps > 120) { std::cerr << "fps must be 1-120\n"; return 1; }
      return viclite::renderCmd(args[1], out, fps, quality, threads, renderer, voice, output);
    }
    if (args[0] == "voice" && args.size() >= 2)
      return viclite::voiceCmd(args[1], args.size() >= 3 ? args[2] : "",
                               args.size() >= 4 ? args[3] : "");
    if (args[0] == "bench" && args.size() >= 2) {
      int frames = 90;
      for (size_t i = 2; i + 1 < args.size(); i++)
        if (args[i] == "--frames") frames = std::stoi(args[i + 1]);
      return viclite::viccpp::benchCmd(args[1], frames);
    }
    if (args[0] == "create" && args.size() >= 4) return viclite::createCmd(args[1], args[2], args[3]);
    if (args[0] == "import-user" && args.size() >= 2) return viclite::importUserCmd(args[1]);
    if (args[0] == "avatars") {
      bool offline = false, download = true;
      std::string sheet = "library/character-sheet.png";
      for (size_t i = 1; i < args.size(); i++) {
        if (args[i] == "--offline") offline = true;
        if (args[i] == "--no-download") download = false;
        if (args[i] == "--sheet" && i + 1 < args.size()) sheet = args[i + 1];
      }
      return viclite::avatarsCmd(offline, download, sheet);
    }
    if (args[0] == "sheet") {
      std::string out = "library/character-sheet.png", demo;
      for (size_t i = 1; i + 1 < args.size(); i++) {
        if (args[i] == "--out") out = args[i + 1];
        if (args[i] == "--demo-frame") demo = args[i + 1];
      }
      return viclite::sheetCmd(out, demo);
    }
    if (args[0] == "logic" && args.size() >= 2) {
      double at = -1;
      for (size_t i = 2; i + 1 < args.size(); i++)
        if (args[i] == "--at") at = std::stod(args[i + 1]);
      return viclite::logicCmd(args[1], at);
    }
    if (args[0] == "search" && args.size() >= 2) {
      int limit = 10; std::string kw = args[1];
      for (size_t i = 2; i < args.size(); i++) {
        if (args[i] == "--limit" && i + 1 < args.size()) limit = std::stoi(args[++i]);
        else kw += " " + args[i];
      }
      return viclite::vicfet::searchCmd(kw, limit);
    }
    if (args[0] == "fetch" && args.size() >= 2) {
      std::string q = args[1];
      for (size_t i = 2; i < args.size(); i++) q += " " + args[i];
      return viclite::vicfet::fetchCmd(q);
    }
    if (args[0] == "effect" && args.size() >= 2) return viclite::vicfet::effectCmd(args[1]);
    if (args[0] == "fetch-set" && args.size() >= 3) return viclite::vicfet::setCmd(args[1], args[2]);
    if (args[0] == "vicfet-list") return viclite::vicfet::listCmd();
    if (args[0] == "templates") return viclite::templates::listCmd();
    if (args[0] == "template" && args.size() >= 2) return viclite::templates::showCmd(args[1]);
    if (args[0] == "create-template" && args.size() >= 3) {
      bool force = false; std::string desc = args[2];
      for (size_t i = 3; i < args.size(); i++)
        if (args[i] == "--force") force = true; else desc += " " + args[i];
      return viclite::templates::createCmd(args[1], desc, force);
    }
    if (args[0] == "templates-sheet") {
      std::string out = "library/templates-sheet.png";
      for (size_t i = 1; i + 1 < args.size(); i++)
        if (args[i] == "--out") out = args[i + 1];
      return viclite::templates::sheetCmd(out);
    }
    if (args[0] == "vicbots")
      return viclite::vicbots::vicbotsCmd(
          std::vector<std::string>(args.begin() + 1, args.end()));
    if (args[0] == "preview" && args.size() >= 2) {
      std::string out = "preview/scene.json";
      for (size_t i = 2; i + 1 < args.size(); i++)
        if (args[i] == "--out") out = args[i + 1];
      return viclite::previewCmd(args[1], out);
    }
  } catch (std::exception& e) { std::cerr << "error: " << e.what() << "\n"; return 1; }
  std::cerr << "unknown command, try: vic-lite help\n";
  return 1;
}
