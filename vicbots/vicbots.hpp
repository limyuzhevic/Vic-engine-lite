#pragma once
// vicbots — lightweight C++ helper bots for Vic Engine Lite.
//
// Three tiny bots so a smaller / cheaper AI does not have to read the
// whole repo (or burn context) to know what is wrong:
//   🔍 InspectorBot  vic-lite vicbots check    inspect project, list tiny bugs
//   🛠️  FixBot        vic-lite vicbots fix      auto-fix the SAFE ones only
//   🧾 SummaryBot    vic-lite vicbots summary  small context summary for an AI
//
// InspectorBot finds: missing files/dirs/assets, bad JSON, broken refs
// (cast / speaker / template / set / action / prop kind), template schema
// errors, missing textures/accessory meshes, non-executable scripts,
// .gitignore holes. FixBot only does reversible, obvious fixes (create
// dirs, chmod +x, trailing-comma JSON, typo refs with one close match,
// add a speaking character to cast, template defaults, dead thumbnail
// ref -> null, .gitignore lines). It never deletes, never edits engine
// code, never touches keys.env / secrets. SummaryBot prints counts,
// names and commands in <60 lines: paste it to an AI instead of the repo.
//
// All commands accept [--root <dir>] (default: current dir — run from the
// repo root) and [--json] for machine-readable output.
// check/fix exit 1 while ERRORs remain, 0 when clean (warnings allowed).
#include <string>
#include <vector>

namespace viclite::vicbots {

struct Issue {
  std::string severity;  // error | warn | info
  std::string code;      // missing-file, bad-json, broken-ref, ...
  std::string path;      // repo-relative path ("" = project-wide)
  std::string message;
  bool fixable = false;  // FixBot can safely fix this
};

struct Report {
  std::vector<Issue> issues;
  int errors = 0, warnings = 0, fixable = 0;
  // summary stats
  int cast = 0, templates = 0, sets = 0, examples = 0, effects = 0,
      vicfetItems = 0, accessories = 0, textures = 0;
  std::vector<std::string> castNames, templateNames;
};

Report inspect(const std::string& root = ".");
int checkCmd(const std::string& root, bool json);
int fixCmd(const std::string& root, bool json);
int summaryCmd(const std::string& root, bool json);
// vic-lite vicbots <check|fix|summary> [--root dir] [--json]
int vicbotsCmd(const std::vector<std::string>& args);

}  // namespace viclite::vicbots
