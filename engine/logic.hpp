#pragma once
// Vic Engine Lite — story logic: jump/walk/fall/spin/wave/sit/... actions,
// per-line actions, reactions, and rule triggers ("every time someone says
// PIZZA, everyone jumps"). Pure + deterministic: state at time t is computed
// from the script alone, so the C++ renderer and the Three.js preview agree.
//
// Script format (all optional, old scripts keep working):
//   "rule":  {"trigger_word":"pizza","action":"jump","who":"all"}
//   "rules": [ ...same... ]
//   lines: [{"speaker":"vic","text":"...","action":"jump"},
//           {"speaker":"mia","text":"...","actions":[{"type":"walk","distance":1.2}],
//            "react":{"mayor":"fall"}}]
// Action: string, or {"type","who","delay","duration","height","distance"}.
// who: speaker (default) | all | others | <cast name>
#include "core.hpp"
#include <map>
#include <string>
#include <vector>

namespace viclite {

struct ActionEvent {
  std::string who, type, source;  // source: line|react|rule
  double start = 0, duration = 0, height = 0, distance = 0;
  int line = -1;
};

struct ActorState {
  double dx = 0, dz = 0, y = 0;   // offset from home spot / jump height
  double rotY = 0, tilt = 0;      // spin / fall (radians)
  double sit = 0, wave = 0, walk = 0, shake = 0, armUp = 0, scale = 1;
  std::string action = "idle";
};

std::string normalizeAction(const std::string& a);
bool isKnownAction(const std::string& a);
double defaultDuration(const std::string& type);
bool containsWord(const std::string& text, const std::string& word);
std::vector<std::string> castNames(const Value& script);
std::vector<ActionEvent> collectEvents(const Value& script);
ActorState stateAt(const std::vector<ActionEvent>& events, const std::string& who,
                   double t, double baseX = 0);
std::map<std::string, ActorState> statesAt(const Value& script, double t);
// Index of the line playing at t (-1 before first / after last), + its start.
int currentLine(const Value& script, double t, double* lineStart = nullptr);

}  // namespace viclite
