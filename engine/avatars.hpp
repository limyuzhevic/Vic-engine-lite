#pragma once
// Vic Engine Lite — avatars: Roblox Open Cloud + public avatar/catalog APIs,
// core cast generation, character sheet + demo frame (all C++17).
#include "core.hpp"
#include <string>

namespace viclite {
// Build library/characters/*.json for the whole core cast (Vic, Teacher,
// Secret Agent, Mayor, Mom, Dad, Doctor, Principal, Mia, Milo, Grandma,
// Builderman) from characters/core-cast.json, enriching worn items from the
// public Roblox catalog/avatar APIs and downloading them through Open Cloud
// when a key is connected (env ROBLOX_API_KEY / ROBLOX_OPEN_CLOUD_API_KEY /
// ROBLOX_OPEN_CLOUD_KEY, or keys.env — never printed, never in argv/logs).
// Also writes characters/cast.json and the character sheet PNG.
int avatarsCmd(bool offline, bool download,
               const std::string& sheetOut = "library/character-sheet.png");
// Import one Roblox user's avatar (public API) as library/characters/<name>.json,
// downloading worn items via Open Cloud when a key is connected.
int importUserCmd(const std::string& username);
// Character sheet contact PNG (offline, from library/characters) and,
// optionally, a demo frame PNG rendered with VicCpp.
int sheetCmd(const std::string& sheetOut, const std::string& demoFrameOut);
}  // namespace viclite
