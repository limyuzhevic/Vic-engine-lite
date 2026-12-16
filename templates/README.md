# 🗂️ templates/ — set templates

Reusable set templates for Vic Engine Lite. A script picks one with
`"template": "school"` (or the old `"set": "school"` — both work):

```json
{"title": "In this school...", "template": "school",
 "cast": ["vic", "teacher", "mia"],
 "lines": [{"speaker": "teacher", "text": "No running in the hall!"}]}
```

## Built-in templates (16)
🏫 `school` · 🚦 `crosswalk` · 🏘️ `town-square` · 🏖️ `beach` · 🏰 `castle` ·
🚀 `space` · 🍭 `candy` · 🌴 `jungle` · 🏙️ `city` · 👻 `spooky-school` ·
🏥 `hospital` · 🍕 `pizza-shop` · 🏠 `house` · 🌳 `park` · ❄️ `snow` · 🌋 `lava`

Each is one JSON file matching `schema.json`: sky gradient, ground colour,
and props (buildings with windows/doors/signs, roads + zebra crossings,
traffic lights, cars, desks, palms, rockets, lollipops, snowmen, volcano…)
that VicCpp renders procedurally. Cast stands at `z=0.4`, so backdrop props
sit at `z=1.5..4.5`.

## Roblox items (Open Cloud)
Every template lists `roblox.queries` (e.g. school → "school desk",
"blackboard"). `tools/fetch_template_props.py` searches the Roblox catalog
for each query and downloads the item through **Open Cloud**
(`legacy-asset`, key from `keys.env` / `../vic-engine/keys.env`, never
printed) into the git-ignored `library/assets/` cache, recording
`asset_id` / name / creator / `opencloud_verified` back into the template.
The procedural prop is what renders today; the fetched item is the real
Roblox reference for that prop and is saved for later mesh import.

```sh
python3 tools/fetch_template_props.py            # all templates
python3 tools/fetch_template_props.py school     # one template
```

## AI can make more later 🤖
```sh
./build/vic-lite templates                        # list built-in + AI-created
./build/vic-lite template school                  # show one template
./build/vic-lite create-template dragon-cave "dark cave with lava and gold"
./build/vic-lite templates-sheet                  # contact sheet PNG of all
```
`create-template` composes a new template from the description (keyword →
sky/ground/props), validates it against the schema rules, and saves it to
`library/templates/<name>.json` — instantly usable in scripts and reused
forever. Hand-written/AI-written JSON in `library/templates/` works too;
`vic-lite template <name>` validates it.
