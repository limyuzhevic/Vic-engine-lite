#!/usr/bin/env python3
"""Download real Roblox classic shirt/pants template textures for the cast.
Shirt/Pants asset -> XML with ShirtTemplate/PantsTemplate image id -> image PNG
via Open Cloud legacy-asset (key from ../vic-engine/keys.env or env, never printed).
Saves library/textures/<name>_shirt.png / _pants.png (585x559)."""
import gzip, json, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(ROOT), "vic-engine"))
from rbx import opencloud  # noqa
import urllib.request

def download(aid):
    key = opencloud.read_key()
    if not key: raise SystemExit("no OpenCloud key connected")
    loc = opencloud.asset_location(key, aid)
    import subprocess
    for attempt in range(4):
        r = subprocess.run(["curl","-sL","--retry","3","-A","vic-engine-lite",loc],
                           capture_output=True, timeout=120)
        if r.returncode == 0 and len(r.stdout) > 100: return r.stdout
    raise IOError("curl download failed")

def asset_bytes(aid):
    p = os.path.join(ROOT, "library/assets", f"{aid}.bin")
    if os.path.exists(p):
        b = open(p, "rb").read()
    else:
        b = download(aid)
        os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "wb").write(b)
    if b[:2] == b"\x1f\x8b": b = gzip.decompress(b)
    return b

def template_id(aid):
    b = asset_bytes(aid)
    if b[:4] == b"\x89PNG": return None, b
    m = re.search(rb"(?:ShirtTemplate|PantsTemplate).*?id=(\d+)", b, re.S)
    return (int(m.group(1)) if m else None), None

def main():
    core = json.load(open(os.path.join(ROOT, "characters/core-cast.json")))
    outdir = os.path.join(ROOT, "library/textures"); os.makedirs(outdir, exist_ok=True)
    ok = fail = 0
    for c in core:
        for kind in ("shirt", "pants"):
            aid = (c.get("roblox") or {}).get(f"{kind}_asset_id")
            if not aid: continue
            dest = os.path.join(outdir, f"{c['name']}_{kind}.png")
            if os.path.exists(dest) and os.path.getsize(dest) > 1000:
                ok += 1; continue
            try:
                tid, png = template_id(aid)
                if png is None:
                    if not tid: raise ValueError("no template id")
                    png = download(tid)
                    if png[:2] == b"\x1f\x8b": png = gzip.decompress(png)
                if png[:4] != b"\x89PNG": raise ValueError(f"not PNG ({png[:20]!r})")
                open(dest, "wb").write(png); ok += 1
                print(c["name"], kind, aid, "->", tid, len(png))
            except Exception as e:
                fail += 1; print("FAIL", c["name"], kind, aid, e)
    # classic face decal (default smile) - try known face asset
    print(f"textures ok={ok} fail={fail}")
if __name__ == "__main__": main()
