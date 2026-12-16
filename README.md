# Vic Engine Lite (C++17, from scratch)

Fast Roblox R6 story Shorts. **Completely C++17** — no Blender, no Node, no Python runtime.
Software 3D renderer → ffmpeg pipe. Vendored header-only JSON parser.
**Videos render at 30fps by default** (`--fps N` to override), full-screen
9:16 with **burned-in word-highlight captions** (`--fullscreen` = native
1080×1920).

## Engine layout (`engine/`)
- `engine/core.*` — config (540×960, 30fps), colour, script/set/cast loading, timing
- `engine/renderer.*` — software 3D renderer, R6 characters, props, scene frame
- `engine/captions.*` — Vic Captions: burned-in chunked captions, spoken-word
  highlight, outline + backing pill, Shorts safe area, hook title
- `engine/animation.*` — time-based poses (bob/arm swing/face), camera sway
- `engine/logic.*` — story logic: jump/walk/fall/spin/wave/sit/dance/shake/point/grow,
  per-line actions, reactions, rule triggers (see below)
- `engine/audio.*` — Kokoro TTS voice (`voice/`) + blip synth fallback
- `voice/` — Kokoro TTS setup/TTS: af_heart high-pitch (speed 1.15, pitch ×1.18)
- `engine/engine.*` — render pipeline (ffmpeg pipe), create
- `engine/avatars.*` — Roblox avatars: Open Cloud + public avatar/catalog APIs, core cast, character sheet
- `engine/avatar_render.hpp` — shared outfit/accessory dressing for both renderers
- `engine/r6.*` — real Roblox R6 rig + classic clothing textures (libpng)
- `engine/accessories.*` — REAL Roblox accessory meshes (hair/hats/glasses) on the R6 rig
- `engine/templates.*` — set templates (`templates/`): list/show/validate/AI-create/sheet
- `src/main.cpp` — thin CLI only

## One-command install + demo
```sh
python3 setup_assets.py --fetch-assets   # textures/accessories/library from the Release zip
cmake -B build && cmake --build build && ./build/vic-lite render examples/demo.json --out out/demo.mp4
```
Needs: C++17 compiler, CMake, ffmpeg, libpng, python3 (setup only).
`setup_assets.py --check` verifies the installed assets without downloading.

💬 Join the Discord: https://discord.gg/Vt2Gv4EPs

## Use
```sh
./build/vic-lite render examples/demo.json --out out/demo.mp4
./build/vic-lite create creature dragon "green dragon with gold wings"   # AI-style create + save, reuse by name
./build/vic-lite create set spooky "night lava set"
./build/vic-lite avatars                  # core cast via Open Cloud + public APIs -> library/characters/*.json + sheet
./build/vic-lite sheet --demo-frame out/avatar-demo.png
./build/vic-lite import-user builderman   # Roblox avatar + worn items -> library/characters/builderman.json
```
Scripts are JSON: title, set, cast, lines[{speaker,text}]. Sets in `sets/`, cast in
`characters/cast.json`, saved creations in `library/` (reused automatically).

Voice: **Kokoro TTS, high-pitch `af_heart`** (speed 1.15, pitch ×1.18). One-time
setup downloads the models (~338 MB, git-ignored) into `voice/models/`:
```sh
sh voice/setup.sh
./build/vic-lite voice check
./build/vic-lite render examples/10sec-demo.json --out out/demo.mp4   # real voice, auto-synced
./build/vic-lite render examples/demo.json --voice blip               # old blip synth
```
Without setup, renders fall back to blips with a warning. See `voice/README.md`.

## 📺 Full-screen + burned-in captions
The scene fills the whole 9:16 frame (no letterbox, no caption bar) and
captions are **burned into the video** — chunked phrases with the spoken
word highlighted, thick outline, backing pill, speaker chip, and a safe
area clear of Shorts/TikTok bottom UI. Native resolution, not an upscale:
```sh
./build/vic-lite render examples/captions-demo.json --fullscreen --out out/demo.mp4
./build/vic-lite render myscript.json --resolution 1080x1920 --captions karaoke
./build/vic-lite render myscript.json --captions bold   # vic|karaoke|bold|minimal|off
```
Script control: `"fullscreen": true`, `"resolution": [1080, 1920]`, and
`"captions": {"style": "vic", "highlight": "#ffe600", "position": "lower",
"words_per_chunk": 4, "scale": 1.0}` (position: lower|center|bottom).

## 🧍 Avatars (Roblox Open Cloud)
Full R6 cast matching the reference sheet — all **33 sheet characters**
(grandma, gary, fogg, doctor_suit, doctor, dex, dad_rain, dad, ben, milo,
mia, mayor, lunchlady, lily, kai, jax, ivy, holly, rosa, remy, red,
principal, pizza_guy, pip, nora, mrsclaus, mom, zoe, theo, tess, teacher,
skye, santa) **+ Vic + Secret Agent = 35**, with sheet-matched
colours/outfits/hair/accessories (elf/santa/chef hats, astronaut helmet,
beards, braids, space buns, plaid/floral/astronaut outfits, skirts/shorts) — defined in
`characters/core-cast.json`, generated into `library/characters/*.json` with a
contact sheet at `library/character-sheet.png`:
```sh
./build/vic-lite avatars            # enrich + download worn items, write sheet
./build/vic-lite avatars --offline  # no network: local definitions only
./build/vic-lite render examples/avatars-demo.json --out out/avatars-demo.mp4 --quality high
```
**Real R6 body/head geometry** (`engine/r6.hpp`): torso 2×2×1 studs, arms
1×2×1 flush against the torso (4-stud shoulder span), legs 1×2×1 flush side
by side under the torso, head 1.2×1.2×1.2 barrel (cylinder with bevelled
top/bottom) with the classic smile face decal; 5.2 studs tall. **Real
clothing textures**: `tools/fetch_textures.py` downloads each character's
actual classic shirt/pants template PNG (585×559) via Open Cloud into
`library/textures/<name>_shirt.png` / `_pants.png`, and VicCpp wraps them
per-face using the classic template UV rectangles (torso front 231,74
128×128, arms/legs 64×128 strips…), transparent texels showing body colour.
Sheet renders the cast in R6 T-pose on a studio background, like the
reference sheet.

Worn items (hair, glasses, hats, shirts, pants…) carry real Roblox catalog
asset ids: names/types come from the public catalog/avatar APIs, and the items
themselves are downloaded through **Open Cloud** (`legacy-asset:manage`) into
`library/assets/<id>.bin` (git-ignored). Put the key in `keys.env`
(`ROBLOX_API_KEY=...`, git-ignored) or the environment
(`ROBLOX_API_KEY` / `ROBLOX_OPEN_CLOUD_API_KEY`); it is fed to curl over a
pipe only — never printed, never in argv/logs/files. Both renderers (VicCpp +
old painter) and the Three.js preview dress avatars from the same JSON:
outfit inner/tie/hoodie/stripes, shoes, hair styles, and accessories
(cat ears, top hat, glasses, sunglasses, mustache, earpiece, badge,
stethoscope, hard hat…). Use any cast name in a script, e.g.
`"cast": ["vic", "teacher", "secret_agent", "mayor"]` (`secret-agent` works too).

## Story logic (jump + friends)
Actions per line, reactions, and rule triggers — the classic town-story rule:
```json
{"rule": {"trigger_word": "pizza", "action": "jump", "who": "all"},
 "lines": [
   {"speaker": "vic", "text": "Do not say pizza!", "action": "wave"},
   {"speaker": "mia", "text": "Pizza!", "react": {"mayor": "fall"}},
   {"speaker": "mayor", "text": "I am okay.", "actions": [{"type": "walk", "distance": 0.9}]}
 ]}
```
- Actions: `jump walk fall spin wave sit dance shake point grow shrink`
  (string, or `{"type","who","delay","duration","height","distance"}`)
- `who`: `speaker` (default) | `all` | `others` | a cast name
- `react`: `{"name": "action"}` — that character reacts during the line
- `rule`/`rules`: every time the trigger word is said, the action fires
- Inspect the timeline: `./build/vic-lite logic examples/jump-demo.json --at 4.21`

## Three.js preview
The engine stays C++; `preview/` is a Three.js viewer mirroring the same
set/characters/actions with orbit controls, play/pause and scrub:
```sh
./build/vic-lite preview examples/jump-demo.json   # exports preview/scene.json
python3 -m http.server 8000                        # any static server
# open http://localhost:8000/preview/
```

## ⚙️ VicCpp — core render engine (`engine/viccpp.hpp/.cpp`)

The default renderer. A real software rasterizer in C++17: world-space
triangle scene, frustum + backface culling, z-buffer depth, strip-parallel
rasterization on a persistent thread pool, span fill with per-vertex
gradient shading, blob/soft shadows, cached static set geometry + sky,
cached parsed set/cast/events (no file IO per frame), contiguous buffers
(SIMD-friendly). Old painter renderer kept as `--renderer old`.

```sh
./build/vic-lite render examples/jump-demo.json --quality high   # default: balanced
./build/vic-lite bench examples/jump-demo.json --frames 90       # VicCpp vs old
```

Quality presets: `fast` (1x, no shadows) · `balanced` (1x, shadows+gradient,
default) · `high` (2x SSAA anti-aliasing, soft shadows) · `ultra`
(2x SSAA + ground studs). `--threads N` overrides worker count.
All presets render 30fps video; even `high` rasterizes ~100 fps on this VM.

## Chunky real R6 mesh
Characters use the real Roblox R6 body/head mesh (bevelled torso/limbs + barrel head, no clothes/accessories in the mesh itself) from `assets/roblox_r6/scene.gltf`, converted to `engine/r6_mesh.hpp` by `tools/import_r6_gltf.py` at exact authored proportions (torso 2x2x1, limbs 1x2x1, head 1.2x1.2 studs — no widening). Clothes are each character's real classic shirt/pants template texture on template UVs; hair/accessories are drawn on top.

R6 model credit: This work is based on "Roblox r6" (https://sketchfab.com/3d-models/roblox-r6-66879a83e25d42bd968e4b4213dd0eea) by mrduckys (https://sketchfab.com/mrduckys) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/).

## Real Roblox accessories

Hair, hats, glasses, beards, cat ears, mail bag etc. are the **real catalog
meshes**, not shaped boxes: `tools/fetch_accessories.py` downloads every cast
accessory via Open Cloud legacy-asset (key in `../vic-engine/keys.env`, never
printed), parses the `.rbxm` Handle/Attachment/SpecialMesh, and converts mesh
+ texture to `library/accessories/<asset_id>.json/.png` (git-ignored cache).
Verts are stored attachment-aligned in body-part-local studs; VicCpp places
them on Head/Torso with their real textures (alpha-tested hair cards).
Not fetched yet = shaped-box fallback, so renders never break.

    python3 tools/fetch_accessories.py   # 47/47 cast accessories

Credit: accessory meshes/textures are Roblox catalog items by their
respective creators, downloaded with the owner's Open Cloud key.

## 🔎 vicfet — fetching system (NO API key)
`vicfet/` lets the AI fetch Roblox catalog/marketplace stuff with only
public endpoints (catalog search + economy details + thumbnails) — no
Open Cloud key needed. Items cache in `library/vicfet/` (metadata JSON +
thumbnail PNG + a procedural prop spec VicCpp renders), sets build into
`library/sets/`, effects are procedural (`library/effects/`):
```sh
./build/vic-lite search fireball            # marketplace search
./build/vic-lite fetch "dragon wings"       # fetch + cache best hit (or fetch <id>)
./build/vic-lite effect fireball            # fireball/portal/lightning/explosion/magic/snow/hearts/stars
./build/vic-lite fetch-set dragon-cave "dragon castle"   # set from fetched items
./build/vic-lite vicfet-list                # cached items
```
Use effects as set props: `{"kind":"fireball","x":0,"y":2.2,"z":1.4}`.
Raw mesh delivery still needs Open Cloud; vicfet falls back to a
name-guessed prop kind/colour so renders never break.

## 🗂️ Set templates (`templates/`)
16 built-in set templates — 🏫 school, 🚦 crosswalk, 🏘️ town-square, 🏖️ beach,
🏰 castle, 🚀 space, 🍭 candy, 🌴 jungle, 🏙️ city, 👻 spooky-school,
🏥 hospital, 🍕 pizza-shop, 🏠 house, 🌳 park, ❄️ snow, 🌋 lava — plus
AI-created ones in `library/templates/` (e.g. dragon-cave). Pick one in a
script with `"template": "school"` (or `"set": "school"`). Schema:
`templates/schema.json`; docs: `templates/README.md`.
```sh
./build/vic-lite templates                        # list all templates
./build/vic-lite template school                  # show + validate
./build/vic-lite create-template dragon-cave "dark cave with lava and gold"
./build/vic-lite templates-sheet                  # contact sheet PNG
python3 tools/fetch_template_props.py             # Roblox items via Open Cloud
./build/vic-lite render examples/templates-demo.json --quality high
```
Each template's Roblox items (desk, traffic light, palm, rocket, lollipop…)
are searched in the catalog and downloaded through **Open Cloud** into the
git-ignored `library/assets/` cache (54/54 verified), recorded in the
template JSON; VicCpp renders the matching procedural props (buildings with
windows/signs, zebra crossings, cars, palms, rockets, snowmen, volcano…).
The AI can create more templates later with `create-template` — saved to
`library/templates/`, validated, and reused forever.

## 🤖 vicbots + SKILL.md (AI helpers)
**AI? Read [`SKILL.md`](SKILL.md) first** — it teaches the whole kit
(engine/VicCpp, templates, vicfet, container, avatars, customization,
logic, workflow, rules). Also in `.claude/skills/vic-engine-lite/`.
Lightweight C++ helper bots in `vicbots/` so a smaller AI doesn't burn
context reading the repo:
```sh
./build/vic-lite vicbots summary   # 🧾 tiny context summary to paste to an AI
./build/vic-lite vicbots check     # 🔍 InspectorBot: missing assets, bad JSON, broken refs
./build/vic-lite vicbots fix       # 🛠️ FixBot: auto-fix safe ones (typos, trailing commas, cast, chmod)
```
