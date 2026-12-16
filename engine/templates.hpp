#pragma once
// Vic Engine Lite — set templates (templates/ folder).
// Built-in templates (school, crosswalk, castle, beach...) live in
// templates/*.json; AI-created ones are saved to library/templates/ and
// reused forever. Scripts pick one with "template": "school" (or "set").
// Template JSON schema: templates/schema.json. Roblox items for each
// template are fetched via Open Cloud by tools/fetch_template_props.py.
#include "core.hpp"
#include <string>
#include <vector>

namespace viclite::templates {

// All prop kinds VicCpp can render (keep in sync with templates/schema.json).
const std::vector<std::string>& propKinds();
// Validate a template value; returns error strings (empty = valid).
std::vector<std::string> validate(const Value& t);
// Names of built-in + AI-created templates, sorted, de-duplicated.
std::vector<std::string> names();

int listCmd();                                   // vic-lite templates
int showCmd(const std::string& name);            // vic-lite template <name>
// AI create: compose a template from a description, save + reuse.
int createCmd(const std::string& name, const std::string& desc, bool force = false);
// Contact sheet PNG rendering every template with the cast.
int sheetCmd(const std::string& out = "library/templates-sheet.png");

}  // namespace viclite::templates
