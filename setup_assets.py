#!/usr/bin/env python3
"""Vic Engine Lite asset setup.

The code repo is text-only; textures, accessory meshes, body atlases and
the generated library/ cache ship in the GitHub Release assets.zip.

    python3 setup_assets.py --fetch-assets   # download + verify + unpack
    python3 setup_assets.py --check          # verify installed assets

The zip SHA-256 below is frozen: it matches the exact bytes uploaded to
the v0.1.0-assets release. If the zip is ever rebuilt, update this hash
and re-upload the same bytes.
"""
import hashlib
import os
import sys
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.abspath(__file__))
TAG = "v0.1.0-assets"
URL = ("https://github.com/limyuzhevic/Vic-engine-lite/releases/download/"
       + TAG + "/assets.zip")
SHA256 = "580aab107c4fa1f7736d4457ce4c51f51d2da90c536dffe45da5f146390caebb"
REQUIRED = [
    "library/characters/vic.json",
    "library/textures/vic_shirt.png",
    "library/body/vic_body.png",
    "library/character-sheet.png",
    "library/templates-sheet.png",
    "library/templates/dragon-cave.json",
    "assets/roblox_r6/scene.bin",
]


def check():
    missing = [p for p in REQUIRED
               if not (os.path.exists(os.path.join(ROOT, p))
                       and os.path.getsize(os.path.join(ROOT, p)) > 0)]
    counts = {}
    for sub in ("library/textures", "library/body", "library/accessories",
                "library/assets", "library/characters"):
        d = os.path.join(ROOT, sub)
        counts[sub] = len(os.listdir(d)) if os.path.isdir(d) else 0
    if missing:
        print("❌ assets missing:", ", ".join(missing))
        print("   Run: python3 setup_assets.py --fetch-assets")
        return 1
    print("✅ Vic Engine Lite assets ready:", counts)
    return 0


def fetch():
    dest = os.path.join(ROOT, "assets.zip")
    if not (os.path.exists(dest)
            and hashlib.sha256(open(dest, "rb").read()).hexdigest() == SHA256):
        print("⬇️ Downloading", URL)
        req = urllib.request.Request(URL, headers={"User-Agent": "vic-engine-lite"})
        with urllib.request.urlopen(req, timeout=300) as r, open(dest, "wb") as f:
            while True:
                chunk = r.read(1 << 20)
                if not chunk:
                    break
                f.write(chunk)
    digest = hashlib.sha256(open(dest, "rb").read()).hexdigest()
    if digest != SHA256:
        print("❌ assets.zip SHA-256 mismatch")
        print("   expected", SHA256)
        print("   got     ", digest)
        return 1
    print("✅ assets.zip SHA-256 verified")
    with zipfile.ZipFile(dest) as z:
        for name in z.namelist():
            target = os.path.normpath(os.path.join(ROOT, name))
            if not target.startswith(ROOT + os.sep):
                print("❌ unsafe path in zip:", name)
                return 1
        z.extractall(ROOT)
        print("📦 Unpacked %d files" % len(z.namelist()))
    return check()


if __name__ == "__main__":
    args = sys.argv[1:]
    if args == ["--fetch-assets"]:
        sys.exit(fetch())
    if args in ([], ["--check"]):
        sys.exit(check())
    print(__doc__)
    sys.exit(2)
