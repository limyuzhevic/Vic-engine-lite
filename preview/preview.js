// Vic Engine Lite — Three.js preview viewer.
// Mirrors the C++ engine: same scene.json (exported by `vic-lite preview`),
// same sets/characters, same story logic (jump/walk/fall/spin/wave/sit/...,
// per-line actions, reactions, rule trigger words). Rendering only —
// the real engine stays C++.
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

const DUR = {jump:.7,fall:1.3,spin:.9,wave:1.5,sit:2.2,walk:1.6,dance:1.9,shake:.8,point:1.2,grow:1.6,shrink:1.6};
const lineDur = t => Math.max(1.6, t.trim().split(/\s+/).length * .42 + .5);
const clamp01 = v => Math.max(0, Math.min(1, v));
const smooth = v => { v = clamp01(v); return v * v * (3 - 2 * v); };
const norm = a => ({hop:'jump',bounce:'jump',falldown:'fall',trip:'fall',turn:'spin',run:'walk'}[a] || a);
const hasWord = (text, word) =>
  new RegExp(`(^|[^a-z0-9])${word.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}([^a-z0-9]|$)`, 'i').test(text);

function collectEvents(script) {
  const cast = script.cast || [], ev = [];
  const rules = [...(script.rule ? [script.rule] : []), ...(script.rules || [])];
  const who = (w, speaker) =>
    !w || w === 'speaker' ? [speaker]
    : w === 'all' || w === 'everyone' ? cast
    : w === 'others' ? cast.filter(c => c !== speaker) : [w];
  const add = (a, speaker, start, whoOverride) => {
    const type = norm(typeof a === 'string' ? a : (a.type || a.action || ''));
    if (!type || type === 'idle') return;
    for (const w of who(whoOverride || a.who, speaker))
      ev.push({who: w, type, start: start + (a.delay || 0),
               duration: a.duration || DUR[type] || 1,
               height: a.height || 0, distance: a.distance || 0});
  };
  let acc = 0;
  for (const line of script.lines || []) {
    if (line.action) add(line.action, line.speaker, acc);
    for (const a of line.actions || []) add(a, line.speaker, acc);
    for (const [w, a] of Object.entries(line.react || {})) add(a, line.speaker, acc, w);
    for (const r of line.reactions || []) add(r, line.speaker, acc, r.who);
    for (const r of rules) {
      const word = r.trigger_word || r.word || r.trigger || '';
      if (word ? hasWord(line.text, word) : r.when === 'every_line')
        add(r, line.speaker, acc, r.who || 'all');
    }
    acc += lineDur(line.text);
  }
  return {ev, total: acc + .6};
}

function stateAt(ev, who, t, baseX) {
  const st = {dx:0,y:0,rotY:0,tilt:0,sit:0,wave:0,walk:0,shake:0,armUp:0,scale:1};
  for (const e of ev) {
    if (e.who !== who) continue;
    const local = t - e.start; if (local < 0) continue;
    const p = clamp01(local / e.duration), active = local < e.duration;
    if (e.type === 'jump' && active) {
      st.y = Math.max(st.y, 4 * (e.height || 1.15) * p * (1 - p));
      st.armUp = Math.max(st.armUp, Math.sin(Math.PI * p));
    } else if (e.type === 'walk') {
      st.dx += (e.distance || (baseX > .1 ? -.9 : .9)) * smooth(p);
      if (active) { st.walk = Math.max(st.walk, Math.sin(Math.PI * p));
                    st.y = Math.max(st.y, Math.abs(Math.sin(local * 9)) * .06); }
    } else if (e.type === 'fall' && active) {
      const down = smooth(p / .3), up = smooth((p - .72) / .28);
      const dir = baseX > .1 ? -1 : 1;
      if (Math.abs(st.tilt) < 1.2 * down * (1 - up)) st.tilt = dir * 1.2 * down * (1 - up);
      st.armUp = Math.max(st.armUp, down * (1 - up));
    } else if (e.type === 'spin' && active) {
      st.rotY += 2 * Math.PI * smooth(p);
      st.y = Math.max(st.y, Math.sin(Math.PI * p) * .25);
    } else if (e.type === 'wave' && active) st.wave = Math.max(st.wave, Math.sin(Math.PI * clamp01(p * 1.15)));
    else if (e.type === 'sit' && active) st.sit = Math.max(st.sit, smooth(p / .25) * (1 - smooth((p - .8) / .2)));
    else if (e.type === 'dance' && active) {
      st.y = Math.max(st.y, Math.abs(Math.sin(local * 7)) * .22);
      st.rotY += Math.sin(local * 3.5) * .5; st.armUp = Math.max(st.armUp, .8);
    } else if (e.type === 'shake' && active) st.shake = Math.max(st.shake, Math.sin(Math.PI * p));
    else if (e.type === 'point' && active) st.wave = Math.min(st.wave, -Math.sin(Math.PI * p));
    else if ((e.type === 'grow' || e.type === 'shrink') && active)
      st.scale *= 1 + ((e.type === 'grow' ? 1.45 : .6) - 1) * Math.sin(Math.PI * p);
  }
  return st;
}

const mat = c => new THREE.MeshLambertMaterial({color: c});
function box(parent, w, h, d, c, x, y, z) {
  const m = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), mat(c));
  m.position.set(x, y, z); m.castShadow = true; parent.add(m); return m;
}
function makeCharacter(ch) {
  const g = new THREE.Group(), parts = {};
  const skin = ch.skin || '#f5cd30', torso = ch.torso || '#888', legs = ch.legs || '#444', arms = ch.arms || torso;
  parts.legL = box(g, .28, .85, .34, legs, -.16, .425, 0);
  parts.legR = box(g, .28, .85, .34, legs,  .16, .425, 0);
  parts.torso = box(g, .92, .95, .45, torso, 0, 1.325, 0);
  // arms pivot at the shoulder so wave/point/armUp rotate properly
  for (const [k, x] of [['armL', -.62], ['armR', .62]]) {
    const pivot = new THREE.Group(); pivot.position.set(x, 1.8, 0); g.add(pivot);
    box(pivot, .28, .85, .34, arms, 0, -.425, 0); parts[k] = pivot;
  }
  parts.head = box(g, .72, .62, .62, skin, 0, 2.11, 0);
  box(g, .76, .14, .66, ch.hair || '#333', 0, 2.43, 0);
  box(g, .07, .1, .02, '#141414', -.14, 2.16, -.32);
  box(g, .07, .1, .02, '#141414',  .14, 2.16, -.32);
  box(g, .2, .05, .02, '#141414', 0, 1.98, -.32);
  const top = (ch.outfit || {}).top || {}, bottom = (ch.outfit || {}).bottom || {};
  if (top.inner) box(g, .34, .62, .05, top.inner, 0, 1.45, -.245);
  if (top.tie) box(g, .11, .56, .05, top.tie, 0, 1.35, -.26);
  if (top.style === 'hoodie') box(g, .52, .26, .06, torso, 0, 1.0, -.25);
  box(g, .3, .13, .52, bottom.shoes || '#222', -.16, .065, -.1);
  box(g, .3, .13, .52, bottom.shoes || '#222', .16, .065, -.1);
  for (const a of ch.accessories || []) {
    const c = a.color || '#222', k = a.kind || '';
    if (k === 'cat_ears') { box(g,.2,.3,.1,c,-.27,2.57,0); box(g,.2,.3,.1,c,.27,2.57,0); }
    else if (k === 'top_hat') { box(g,1,.07,1,c,0,2.42,0); box(g,.62,.55,.62,c,0,2.72,0); }
    else if (k === 'hard_hat' || k === 'hat' || k === 'cap') box(g,.86,.2,.8,c,0,2.45,0);
    else if (k === 'glasses') { box(g,.26,.22,.04,c,-.18,2.17,-.34); box(g,.26,.22,.04,c,.18,2.17,-.34); }
    else if (k === 'sunglasses') box(g,.74,.2,.05,c,0,2.18,-.34);
    else if (k === 'mustache') box(g,.5,.09,.05,c,0,1.95,-.34);
    else if (k === 'earpiece') box(g,.1,.18,.16,c,.4,2.19,0);
    else if (k === 'badge') box(g,.16,.2,.04,c,-.28,1.5,-.26);
    else if (k === 'stethoscope') box(g,.45,.05,.04,c,0,1.32,-.26);
    else if (k === 'backpack') box(g,.7,.8,.34,c,0,1.25,.42);
    else if (k === 'scarf') box(g,.8,.18,.66,c,0,1.77,0);
  }
  if (ch.creature === 'dragon') {
    box(g, .9, .55, .08, '#ffba08', -.95, 1.95, .25);
    box(g, .9, .55, .08, '#ffba08',  .95, 1.95, .25);
    box(g, .12, .3, .12, '#ffffff', -.25, 2.65, 0);
    box(g, .12, .3, .12, '#ffffff',  .25, 2.65, 0);
  }
  return {g, parts};
}
function makeProp(p) {
  const g = new THREE.Group(); g.position.set(p.x || 0, 0, p.z || 0);
  if (p.kind === 'house') {
    box(g, 1.9, 1.6, 1.4, p.color || '#f4a261', 0, .8, 0);
    box(g, 2.15, .5, 1.6, p.roof || '#c1121f', 0, 1.85, 0);
    box(g, .5, .9, .06, '#5a3a1a', 0, .45, -.72);
  } else if (p.kind === 'tree') {
    box(g, .3, 1.1, .3, '#7f4f24', 0, .55, 0);
    box(g, 1.15, 1.15, 1.15, '#2d6a4f', 0, 1.68, 0);
  } else if (p.kind === 'fountain') {
    box(g, 1.7, .45, 1.7, '#adb5bd', 0, .225, 0);
    box(g, .35, .8, .35, '#ced4da', 0, .85, 0);
    const water = new THREE.Mesh(new THREE.SphereGeometry(.32, 16, 12), mat('#64c8ff'));
    water.position.y = 1.5; g.add(water);
  } else if (['building','school','hospital','shop','pizza_shop','tower','castle_tower'].includes(p.kind)) {
    const w=(p.w||3.4)*(p.scale||1), h=(p.h||2.6)*(p.scale||1), d=(p.d||1.4)*(p.scale||1);
    box(g, w, h, d, p.color || '#f4a261', 0, h/2, 0);
    box(g, w*1.08, .34*(p.scale||1), d*1.12, p.roof || '#c1121f', 0, h+.17*(p.scale||1), 0);
    box(g, .55, 1, .08, '#5a3a1a', 0, .5, -d/2-.04);
  } else { const sc=p.scale||1;
    box(g, (p.w||.7)*sc, (p.h||.7)*sc, (p.d||.7)*sc, p.color || '#ffd166', 0, (p.y||0)+(p.h||.7)*sc/2, 0); }
  return g;
}

async function main() {
  const data = await (await fetch('./scene.json')).json();
  const {script, set, cast} = data;
  document.getElementById('title').textContent = script.title || 'Vic Engine Lite';
  const renderer = new THREE.WebGLRenderer({antialias: true});
  renderer.setSize(innerWidth, innerHeight);
  renderer.shadowMap.enabled = true;
  document.getElementById('app').appendChild(renderer.domElement);
  const scene = new THREE.Scene();
  scene.background = new THREE.Color((set.sky || ['#7ec8ff'])[0]);
  scene.fog = new THREE.Fog(scene.background, 18, 40);
  const camera = new THREE.PerspectiveCamera(50, innerWidth / innerHeight, .1, 100);
  camera.position.set(0, 3.4, -8.5);
  const controls = new OrbitControls(camera, renderer.domElement);
  controls.target.set(0, 1.4, .6); controls.enableDamping = true;
  scene.add(new THREE.HemisphereLight(0xffffff, 0x446644, 1.15));
  const sun = new THREE.DirectionalLight(0xfff2cc, 1.6);
  sun.position.set(5, 9, -4); sun.castShadow = true; scene.add(sun);
  const ground = new THREE.Mesh(new THREE.BoxGeometry(16, .2, 10), mat(set.ground || '#58b368'));
  ground.position.set(0, -.1, 2); ground.receiveShadow = true; scene.add(ground);
  for (const p of set.props || []) scene.add(makeProp(p));

  const names = script.cast || [], actors = {};
  names.forEach((name, i) => {
    const {g, parts} = makeCharacter(cast[name] || {});
    const baseX = names.length === 1 ? 0 : (i - (names.length - 1) / 2) * 1.55;
    g.position.set(baseX, 0, .4); scene.add(g);
    actors[name] = {g, parts, baseX, phase: i * 1.7};
  });

  const {ev, total} = collectEvents(script);
  const starts = []; { let a = 0; for (const l of script.lines) { starts.push(a); a += lineDur(l.text); } }
  let t = 0, playing = true, last = performance.now();
  const cap = document.getElementById('caption'), clock = document.getElementById('clock'),
        scrub = document.getElementById('scrub'), playBtn = document.getElementById('play');
  playBtn.onclick = () => { playing = !playing; playBtn.textContent = playing ? '⏸ Pause' : '▶ Play'; };
  document.getElementById('restart').onclick = () => { t = 0; };
  scrub.oninput = () => { t = scrub.value / 1000 * total; };
  addEventListener('resize', () => {
    camera.aspect = innerWidth / innerHeight; camera.updateProjectionMatrix();
    renderer.setSize(innerWidth, innerHeight);
  });

  function frame(now) {
    requestAnimationFrame(frame);
    const dt = Math.min(.05, (now - last) / 1000); last = now;
    if (playing) { t += dt; if (t > total) t = 0; }
    let li = script.lines.findIndex((l, i) => t < starts[i] + lineDur(l.text));
    if (li < 0) li = script.lines.length - 1;
    const line = script.lines[li];
    cap.textContent = `${line.speaker}: ${line.text}`;
    clock.textContent = t.toFixed(1) + 's';
    if (document.activeElement !== scrub) scrub.value = t / total * 1000;
    for (const [name, a] of Object.entries(actors)) {
      const st = stateAt(ev, name, t, a.baseX);
      const speaking = name === line.speaker;
      const bob = Math.abs(Math.sin(t * 3 + a.phase)) * (speaking ? .09 : .04) * (1 - st.sit);
      a.g.position.set(a.baseX + st.dx + (st.shake ? Math.sin(t * 55 + a.phase) * .05 * st.shake : 0),
                       st.y + bob, .4);
      a.g.rotation.set(0, st.rotY, -st.tilt);
      a.g.scale.setScalar(st.scale * ((cast[name] || {}).height || 1));
      const swing = Math.sin(t * 3 + a.phase) * (speaking ? .35 : .12) * (.4 + st.walk);
      a.parts.armL.rotation.x = swing - st.armUp * 2.6;
      a.parts.armR.rotation.x = st.wave > .05 ? -2.9 + Math.sin(t * 11 + a.phase) * .45 * st.wave
        : st.wave < -.05 ? -1.5
        : -swing - st.armUp * 2.6;
      a.parts.armR.position.y = 1.8 - .55 * st.sit;
      a.parts.armL.position.y = 1.8 - .55 * st.sit;
      const legSwing = st.walk ? Math.sin(t * 9 + a.phase) * .6 * st.walk : 0;
      a.parts.legL.rotation.x = st.sit > .5 ? -1.35 : legSwing;
      a.parts.legR.rotation.x = st.sit > .5 ? -1.35 : -legSwing;
      a.parts.torso.position.y = 1.325 - .55 * st.sit;
      a.parts.head.position.y = 2.11 - .55 * st.sit;
    }
    controls.update();
    renderer.render(scene, camera);
  }
  requestAnimationFrame(frame);
}
main().catch(e => {
  document.getElementById('caption').textContent =
    '⚠️ Could not load preview/scene.json — run ./build/vic-lite preview examples/jump-demo.json, ' +
    'serve this folder (python3 -m http.server 8000) and open /preview/. ' + e.message;
});
