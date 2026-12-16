# 🤖 vicbots — lightweight C++ helper bots

Tiny bots so a smaller AI doesn't burn context reading the whole repo:

```sh
./build/vic-lite vicbots summary   # 🧾 SummaryBot: small context summary to paste to an AI
./build/vic-lite vicbots check     # 🔍 InspectorBot: inspect project, list tiny bugs
./build/vic-lite vicbots fix       # 🛠️ FixBot: auto-fix the SAFE ones, then re-check
./build/vic-lite vicbots check --json --root <dir>
```

**InspectorBot finds:** missing files/folders/assets (textures, body
atlases, accessory meshes, OpenCloud caches), bad JSON, broken refs
(cast/speaker/react/template/set/action/prop kind — with "did you mean"
suggestions), template schema errors, name mismatches, dead vicfet
thumbnail refs, non-executable scripts, `.gitignore` holes.

**FixBot only does safe, obvious fixes:** create missing folders,
`chmod +x` scripts, repair trailing-comma/BOM JSON (only if the result
parses), fix typo refs with one close match, add a speaking/reacting
character to `cast`, fill template defaults (name/display/sky/ground),
null dead thumbnail refs, append missing `.gitignore` lines. It never
deletes, never edits engine code, never touches `keys.env`/secrets.

Exit code: `1` while errors remain, `0` clean (warnings allowed).
Workflow for any AI: **summary → check → fix → check → work.**
Full kit guide: [`../SKILL.md`](../SKILL.md).
