---
name: vic-engine-lite
description: Use Vic Engine Lite (C++17 Roblox R6 story Shorts engine) — make/render videos, write scripts with rule triggers and actions, use cast/templates/vicfet/container, create and save custom characters/sets/templates, and check/fix the project with vicbots. Read before editing engine code or making a video.
---

# Vic Engine Lite

**First, read the full guide at the repo root: `SKILL.md`** — it teaches the
whole kit (engine/VicCpp, templates, vicfet, container, avatars,
customization, logic, commands, workflow, rules).

Quick start (run from repo root):

```sh
./build/vic-lite vicbots summary   # tiny context summary — read this instead of the repo
./build/vic-lite vicbots check     # InspectorBot: tiny bugs / broken refs / missing assets
./build/vic-lite vicbots fix       # FixBot: auto-fix the safe ones
cmake -B build && cmake --build build
./build/vic-lite render examples/10sec-demo.json --out out/demo.mp4 --quality high
```

Golden rules: C++17 engine only · 30fps default · real R6 exact proportions
(never widen) · reuse saved creations before creating · secrets in
`keys.env` never printed/committed · `library/` cache git-ignored (Release
assets.zip) · prove renders with ffprobe + a frame · `sh tests/test.sh`
must pass before shipping.
