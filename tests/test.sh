#!/bin/sh
set -e
cd "$(dirname "$0")/.."
# engine/ module structure
for f in engine/core.hpp engine/core.cpp engine/renderer.hpp engine/renderer.cpp \
         engine/animation.hpp engine/animation.cpp engine/audio.hpp engine/audio.cpp \
         engine/logic.hpp engine/logic.cpp engine/viccpp.hpp engine/viccpp.cpp \
         engine/engine.hpp engine/engine.cpp; do
  test -f "$f" || { echo "missing $f"; exit 1; }
done
grep -q "FPS = 30" engine/core.hpp
cmake -B build >/dev/null && cmake --build build >/dev/null
./build/vic-lite create creature testdragon "green dragon"
test -f library/characters/testdragon.json || test -f library/creatures/testdragon.json
./build/vic-lite render examples/demo.json --out out/test.mp4
# default render must be 30fps
FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of csv=p=0 out/test.mp4)
echo "r_frame_rate=$FPS"
test "$FPS" = "30/1"
ffprobe -v error -show_entries format=duration -of csv=p=0 out/test.mp4
# story logic: rule word "pizza" -> everyone jumps; reactions fire
./build/vic-lite logic examples/jump-demo.json > /tmp/vic-logic.txt
grep -q "vic -> jump.*rule" /tmp/vic-logic.txt
grep -q "mayor -> fall.*react" /tmp/vic-logic.txt
grep -q "vic -> walk" /tmp/vic-logic.txt
# at jump peak (line 2 starts 3.86s + half of 0.7s) everyone is airborne
./build/vic-lite logic examples/jump-demo.json --at 4.21 > /tmp/vic-state.txt
grep -q "@4.21s vic: jump y=1.15" /tmp/vic-state.txt
grep -q "@4.21s mia: jump y=1.15" /tmp/vic-state.txt
# jump demo renders 30fps
./build/vic-lite render examples/jump-demo.json --out out/jump-test.mp4
FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of csv=p=0 out/jump-test.mp4)
test "$FPS" = "30/1"
# three.js preview: files, CDN importmap, orbit, exported scene
test -f preview/index.html && test -f preview/preview.js
grep -q "vendor/three.module.js" preview/index.html
grep -q "OrbitControls" preview/preview.js
./build/vic-lite preview examples/jump-demo.json >/dev/null
python3 -m json.tool preview/scene.json >/dev/null
grep -q '"trigger_word":"pizza"' preview/scene.json
node --check preview/preview.js
# VicCpp core render engine: quality presets, bench, 30fps
./build/vic-lite bench examples/jump-demo.json --frames 30 > /tmp/vic-bench.txt
grep -q "old painter" /tmp/vic-bench.txt
grep -q "viccpp balanced" /tmp/vic-bench.txt
grep -q "viccpp high" /tmp/vic-bench.txt
./build/vic-lite render examples/jump-demo.json --out out/viccpp-test.mp4 --quality high > /tmp/vic-render.txt
grep -q "VicCpp high" /tmp/vic-render.txt
FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of csv=p=0 out/viccpp-test.mp4)
test "$FPS" = "30/1"
./build/vic-lite render examples/demo.json --out out/viccpp-fast.mp4 --quality fast --threads 2 >/dev/null
# avatars: core cast JSON, sheet + demo frame PNGs, avatar demo render
for f in engine/avatars.hpp engine/avatars.cpp engine/avatar_render.hpp \
         characters/core-cast.json examples/avatars-demo.json \
         library/character-sheet.png; do
  test -f "$f" || { echo "missing $f"; exit 1; }
done
python3 - <<'PYEOF'
import json, os
core = json.load(open('characters/core-cast.json'))
names = [c['name'] for c in core]
for need in ['grandma','gary','fogg','doctor_suit','doctor','dex','dad_rain','dad','ben','milo','mia','mayor','lunchlady','lily','kai','jax','ivy','holly','rosa','remy','red','principal','pizza_guy','pip','nora','mrsclaus','mom','zoe','theo','tess','teacher','skye','santa','vic','secret_agent']:
    assert len(core)==35, len(core)
    assert need in names, need
for c in core:
    lib = json.load(open(f"library/characters/{c['name']}.json"))
    assert lib['display'] and lib['outfit']['top'] and 'accessories' in lib, c['name']
    for a in lib['accessories']:
        if a.get('asset_id'):
            assert isinstance(a['asset_id'], int), (c['name'], a)  # exact ids, no float truncation
            assert a.get('opencloud_verified') is True, (c['name'], a)
            assert os.path.getsize(f"library/assets/{a['asset_id']}.bin") > 0
vic = json.load(open('library/characters/vic.json'))
assert vic['accessories'][0]['kind'] == 'cat_ears'
agent = json.load(open('library/characters/secret_agent.json'))
assert {a['kind'] for a in agent['accessories']} >= {'sunglasses','earpiece','badge'}
print('avatar cast ok:', len(core), 'characters')
PYEOF
./build/vic-lite sheet --out out/test-sheet.png --demo-frame out/test-avatar-frame.png > /tmp/vic-sheet.txt
grep -q "Character sheet" /tmp/vic-sheet.txt
python3 -c "import sys; [sys.exit(1) if open(f,'rb').read(8) != b'\\x89PNG\\r\\n\\x1a\\n' else None for f in ['out/test-sheet.png','out/test-avatar-frame.png']]"
./build/vic-lite render examples/avatars-demo.json --out out/avatars-test.mp4 --quality high > /tmp/vic-avatars.txt
grep -q "VicCpp high" /tmp/vic-avatars.txt
FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of csv=p=0 out/avatars-test.mp4)
test "$FPS" = "30/1"
# real R6: proportions constants + real clothing textures for all cast
grep -q "TORSO_W = 2 \* STUD" engine/r6.hpp
grep -q "HEAD_D = 1.2 \* STUD" engine/r6.hpp
grep -q "clothingTexture" engine/viccpp.cpp
python3 - <<'PYEOF'
import json, os
from PIL import Image
core=json.load(open('characters/core-cast.json'))
for c in core:
    for kind in ('shirt','pants'):
        f=f"library/textures/{c['name']}_{kind}.png"
        assert os.path.getsize(f)>1000, f
        assert Image.open(f).size==(585,559), f
print('real R6 textures ok:', len(core)*2)
PYEOF
# uploaded real R6 glTF mesh: exact proportions (no widening), shirt/pants on top
grep -q "CHUNK_XZ = 1.00" engine/r6.hpp
grep -q "mrduckys" engine/r6_mesh.hpp
test -f assets/roblox_r6/scene.gltf && test -f assets/roblox_r6/license.txt
grep -q "r6mesh::HEAD" engine/viccpp.cpp
grep -q "shirtTex, torso" engine/viccpp.cpp
test -f engine/r6_mesh.hpp && test -f tools/import_r6_gltf.py
python3 - <<'PYEOF'
import json, os
from PIL import Image
core=json.load(open('characters/core-cast.json'))
for c in core:
    f=f"library/body/{c['name']}_body.png"
    assert os.path.getsize(f)>1000 and Image.open(f).size==(1024,512), f
print('R6 body atlases ok:', len(core))
PYEOF
# real Roblox accessory meshes: converted data + C++ loader + renderer use
test -f tools/fetch_accessories.py && test -f engine/accessories.cpp
grep -q "accessories::load" engine/viccpp.cpp
grep -q "library/accessories" .gitignore
python3 - <<'PYEOF'
import json, os
core=json.load(open('characters/core-cast.json'))
ids={a['asset_id'] for c in core for a in c.get('accessories',[]) if a.get('asset_id')}
assert len(ids)==47, len(ids)
for aid in ids:
    d=json.load(open(f'library/accessories/{aid}.json'))
    assert d['part'] in ('Head','Torso','Left Arm','Right Arm'), d
    faces=sum(len(g['faces']) for g in d['groups'])
    assert faces>50, (aid,faces)
    for g in d['groups']:
        assert len(g['verts'])==len(g['normals']) and g['uvs']
        if g['texture']:
            assert os.path.getsize('library/accessories/'+g['texture'])>200
print('real accessory meshes ok:', len(ids))
PYEOF
# vicfet: no-API-key fetching system
test -f vicfet/vicfet.hpp && test -f vicfet/vicfet.cpp
grep -q "catalog.roblox.com" vicfet/vicfet.cpp
grep -q "thumbnails.roblox.com" vicfet/vicfet.cpp
! grep -qi "api.key\|ROBLOX_API" vicfet/vicfet.cpp
./build/vic-lite effect fireball >/dev/null
test -f library/effects/fireball.json
./build/vic-lite effect portal >/dev/null
./build/vic-lite render examples/vicfet-demo.json --out out/vicfet-test.mp4 --quality high >/dev/null
FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of csv=p=0 out/vicfet-test.mp4)
test "$FPS" = "30/1"
python3 - <<'PYEOF'
import json,glob
fx=json.load(open('library/effects/fireball.json')); assert fx['kind']=='fireball'
cached=glob.glob('library/vicfet/*.json')
assert cached, 'vicfet cache empty (run vic-lite fetch)'
for f in cached:
    d=json.load(open(f)); assert d['id'].isdigit() and d['name'] and d['prop']['kind']
print('vicfet ok:',len(cached),'cached items')
PYEOF

# templates/: set templates, schema, AI create, OpenCloud items, sheet, demo
test -f engine/templates.hpp && test -f engine/templates.cpp
test -f templates/schema.json && test -f templates/README.md
test -f tools/fetch_template_props.py && test -f examples/templates-demo.json
grep -q "scriptSetName" engine/core.cpp
./build/vic-lite templates > /tmp/vic-templates.txt
grep -q "school" /tmp/vic-templates.txt
grep -q "crosswalk" /tmp/vic-templates.txt
./build/vic-lite template school > /tmp/vic-template.txt
grep -q "valid template" /tmp/vic-template.txt
./build/vic-lite create-template test-cave "dark cave with lava and gold" >/dev/null
test -f library/templates/test-cave.json
./build/vic-lite template test-cave >/dev/null
rm library/templates/test-cave.json
./build/vic-lite templates-sheet --out out/templates-sheet.png > /tmp/vic-tsheet.txt
grep -q "Templates sheet" /tmp/vic-tsheet.txt
python3 -c "import sys; sys.exit(0 if open('out/templates-sheet.png','rb').read(8)==b'\x89PNG\r\n\x1a\n' else 1)"
./build/vic-lite render examples/templates-demo.json --out out/templates-test.mp4 --quality high >/dev/null
FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of csv=p=0 out/templates-test.mp4)
test "$FPS" = "30/1"
python3 - <<'PYEOF'
import json, glob, os, re
need={'school','crosswalk','town-square','beach','castle','space','candy','jungle','city','spooky-school','hospital','pizza-shop','house','park','snow','lava'}
schema=json.load(open('templates/schema.json'))
kinds=set(schema['properties']['props']['items']['properties']['kind']['enum'])
files={os.path.basename(f)[:-5]:f for f in glob.glob('templates/*.json') if not f.endswith('schema.json')}
assert need <= set(files), need-set(files)
total=verified=0
for name in need:
    t=json.load(open(files[name]))
    assert t['name']==name and t['display'] and len(t['sky'])==2
    assert re.fullmatch(r'#[0-9a-fA-F]{6}', t['ground'])
    assert len(t['props'])>=10, name
    for p in t['props']:
        assert p['kind'] in kinds, (name,p)
        assert isinstance(p['x'],(int,float)) and isinstance(p['z'],(int,float))
    items=t['roblox']['items']; assert items, name
    for it in items:
        total+=1; verified+=bool(it['opencloud_verified'])
        assert isinstance(it['asset_id'],int) and it['name']
        if it['opencloud_verified']:
            assert os.path.getsize(f"library/assets/{it['asset_id']}.bin")>0
    assert t['ai']['can_extend'] is True
print(f'templates ok: {len(need)} built-in, {verified}/{total} Roblox items OpenCloud-verified')
PYEOF

# vicbots: SKILL.md + InspectorBot/FixBot/SummaryBot
test -f SKILL.md && test -f .claude/skills/vic-engine-lite/SKILL.md
test -f vicbots/vicbots.hpp && test -f vicbots/vicbots.cpp && test -f vicbots/README.md
grep -q "vicbots" CMakeLists.txt && grep -q "vicbots" src/main.cpp
grep -q "Golden rules" SKILL.md && grep -q "vicfet" SKILL.md && grep -q "container" SKILL.md
./build/vic-lite vicbots summary > /tmp/vic-summary.txt
grep -q "SummaryBot" /tmp/vic-summary.txt && grep -q "secret_agent" /tmp/vic-summary.txt
./build/vic-lite vicbots summary --json > /tmp/vic-summary.json
python3 -c "import json;d=json.load(open('/tmp/vic-summary.json'));assert d['templates']>=16 and d['cast']>=35"
./build/vic-lite vicbots check > /tmp/vic-check.txt
grep -q "InspectorBot" /tmp/vic-check.txt
# fixture: trailing-comma JSON + typo cast/action + speaker not in cast -> FixBot repairs
FIX=$(mktemp -d)
mkdir -p "$FIX/examples" "$FIX/characters" "$FIX/templates" "$FIX/library/characters"
cp characters/core-cast.json characters/cast.json "$FIX/characters/"
cp templates/school.json templates/schema.json "$FIX/templates/"
printf '{"title":"t","template":"schol","cast":["techer"],"lines":[{"speaker":"vic","text":"hi","action":"jup"},]}' > "$FIX/examples/broken.json"
./build/vic-lite vicbots check --root "$FIX" > /tmp/vic-fix-check.txt || true
grep -q "bad-json" /tmp/vic-fix-check.txt
./build/vic-lite vicbots fix --root "$FIX" > /tmp/vic-fix.txt || true
grep -q "FixBot applied" /tmp/vic-fix.txt
python3 - <<PYEOF
import json
d=json.load(open("$FIX/examples/broken.json"))
assert d["template"]=="school", d
assert "teacher" in d["cast"] and "vic" in d["cast"], d
assert d["lines"][0]["action"]=="jump", d
print("vicbots fixture fix ok")
PYEOF
rm -rf "$FIX"
echo "vicbots ok"

# voice/: Kokoro TTS high-pitch af_heart (models/venv/cache git-ignored)
for f in voice/setup.sh voice/kokoro_tts.py voice/requirements.txt voice/README.md; do
  test -f "$f" || { echo "missing $f"; exit 1; }
done
grep -q "af_heart" voice/kokoro_tts.py && grep -q "1.18" voice/kokoro_tts.py
grep -q "voice/models/" .gitignore && grep -q "voice/.venv/" .gitignore && grep -q "voice/cache/" .gitignore
grep -q "kokoro" src/main.cpp && grep -q "writeKokoroWav" engine/audio.cpp
if ./build/vic-lite voice check > /tmp/vic-voice.txt; then
  grep -q "Kokoro ready" /tmp/vic-voice.txt
  ./build/vic-lite render examples/10sec-demo.json --out out/kokoro-test.mp4 > /tmp/vic-kokoro.txt
  grep -q "Kokoro af_heart" /tmp/vic-kokoro.txt
  FPS=$(ffprobe -v error -select_streams v:0 -show_entries stream=r_frame_rate -of csv=p=0 out/kokoro-test.mp4)
  test "$FPS" = "30/1"
  python3 -c "import json;d=json.load(open('out/kokoro-test.mp4.wav.timing.json'));assert d['voice']=='af_heart' and len(d['lines'])==4 and all(l['voice_dur']>0 for l in d['lines'])"
  echo "kokoro voice ok"
else
  echo "kokoro not set up (sh voice/setup.sh) — blip fallback only"
fi
./build/vic-lite render examples/demo.json --out out/blip-test.mp4 --voice blip >/dev/null

# captions: burned-in word-highlight system + full-screen 1080x1920
test -f engine/captions.hpp && test -f engine/captions.cpp
test -f examples/captions-demo.json
grep -q "captions.cpp" CMakeLists.txt && grep -q -- "--fullscreen" src/main.cpp
grep -q "drawCaptions" engine/viccpp.cpp && grep -q "drawCaptions" engine/renderer.cpp
./build/vic-lite render examples/captions-demo.json --out out/captions-test.mp4 --fullscreen --voice blip > /tmp/vic-captions.txt
grep -q "1080x1920 full-screen, captions burned in" /tmp/vic-captions.txt
python3 - <<'PYEOF'
import json, subprocess
probe=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0',
  '-show_entries','stream=width,height,r_frame_rate','-of','json','out/captions-test.mp4']))
st=probe['streams'][0]
assert (st['width'],st['height'],st['r_frame_rate'])==(1080,1920,'30/1'), st
# burned-in captions: extract a mid-line frame, the highlight pill colour
# must be present in the lower safe area, and the bottom corners must be
# scene (ground), not a black letterbox/caption bar.
subprocess.check_call(['ffmpeg','-y','-v','error','-ss','1.2','-i','out/captions-test.mp4',
                       '-frames:v','1','out/captions-test.png'])
from PIL import Image
im=Image.open('out/captions-test.png').convert('RGB')
assert im.size==(1080,1920), im.size
lower=im.crop((0,int(1920*0.62),1080,int(1920*0.92)))
yellow=sum(1 for r,g,b in lower.getdata() if r>220 and g>190 and b<90)
assert yellow>3000, f'highlight pill pixels={yellow}'
for corner in [(8,1912),(1072,1912),(8,8),(1072,8)]:
    r,g,b=im.getpixel(corner)
    assert not (r<25 and g<25 and b<25), f'black bar at {corner}: {(r,g,b)}'
print('captions/fullscreen ok: 1080x1920, highlight px', yellow)
PYEOF
./build/vic-lite render examples/demo.json --out out/captions-off.mp4 --captions off --voice blip >/dev/null

echo "ALL TESTS PASSED"
