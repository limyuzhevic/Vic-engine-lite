#!/usr/bin/env python3
"""Fetch real Roblox items for set templates via Open Cloud.

For every query in a template's roblox.queries (templates/*.json and
library/templates/*.json): search the public Roblox catalog, read the
item's name/creator from the public economy API, then download the item
itself through Open Cloud (asset-delivery-api, legacy-asset) into the
git-ignored library/assets/<id>.bin cache. The result is recorded back
into the template as roblox.items[] with opencloud_verified=true.

The Open Cloud key comes from ROBLOX_API_KEY / ROBLOX_OPEN_CLOUD_API_KEY /
ROBLOX_OPEN_CLOUD_KEY, keys.env, or ../vic-engine/keys.env. It is only
ever fed to curl over a stdin config pipe — never printed, never in argv,
logs, or files. Without a key, items are still recorded (public data)
with opencloud_verified=false; the procedural prop renders either way.

Usage:
    python3 tools/fetch_template_props.py              # all templates
    python3 tools/fetch_template_props.py school lava  # named templates
Credit: fetched items are Roblox catalog items by their respective
creators, downloaded with the owner's Open Cloud key for use in videos.
"""
import json
import os
import subprocess
import sys
import urllib.parse
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(ROOT, "library", "assets")


def read_key():
    for name in ("ROBLOX_API_KEY", "ROBLOX_OPEN_CLOUD_API_KEY", "ROBLOX_OPEN_CLOUD_KEY"):
        if os.environ.get(name):
            return os.environ[name].strip()
    for path in (os.path.join(ROOT, "keys.env"),
                 os.path.join(os.path.dirname(ROOT), "vic-engine", "keys.env")):
        try:
            for line in open(path):
                if "=" in line:
                    k, v = line.split("=", 1)
                    if k.strip() in ("ROBLOX_API_KEY", "ROBLOX_OPEN_CLOUD_API_KEY",
                                     "ROBLOX_OPEN_CLOUD_KEY") and v.strip():
                        return v.strip()
        except OSError:
            pass
    return ""


def curl(cfg):
    """curl with config on stdin (keeps the API key out of argv)."""
    r = subprocess.run(["curl", "-s", "-K", "-"], input=cfg.encode(),
                       capture_output=True, timeout=90)
    return r.stdout


def get_json(url, key=""):
    cfg = 'url = "%s"\nmax-time = 30\nuser-agent = "vic-engine-lite-templates"\n' % url
    if key:
        cfg += 'header = "x-api-key: %s"\nheader = "Accept: application/json"\n' % key
    try:
        return json.loads(curl(cfg) or b"{}")
    except Exception:
        return {}


def search_hits(keyword):
    url = ("https://catalog.roblox.com/v1/search/items?category=All&keyword="
           + urllib.parse.quote(keyword) + "&limit=10")
    data = get_json(url).get("data") or []
    return [int(h["id"]) for h in data if h.get("id")]


def details(asset_id):
    d = get_json("https://economy.roblox.com/v2/assets/%d/details" % asset_id)
    return (d.get("Name") or "", (d.get("Creator") or {}).get("Name") or "",
            d.get("AssetTypeId") or 0)


def opencloud_download(key, asset_id):
    """Download via Open Cloud asset-delivery; returns cached bytes (0=fail)."""
    dest = os.path.join(ASSETS, "%d.bin" % asset_id)
    if os.path.exists(dest) and os.path.getsize(dest) > 0:
        return os.path.getsize(dest)
    if not key:
        return 0
    resp = get_json("https://apis.roblox.com/asset-delivery-api/v1/assetId/%d"
                    % asset_id, key)
    loc = resp.get("location") or ""
    if not loc and resp.get("locations"):
        loc = resp["locations"][0].get("location") or ""
    if not loc:
        return 0
    os.makedirs(ASSETS, exist_ok=True)
    tmp = dest + ".tmp"
    curl('url = "%s"\nmax-time = 60\nlocation\noutput = "%s"\n'
         % (loc.replace('"', '\\"'), tmp))
    if os.path.exists(tmp) and os.path.getsize(tmp) > 0:
        os.replace(tmp, dest)
        return os.path.getsize(dest)
    if os.path.exists(tmp):
        os.remove(tmp)
    return 0


def fetch_query(args):
    query, key = args
    fallback = None
    for asset_id in search_hits(query)[:6]:
        name, creator, type_id = details(asset_id)
        if not name:
            continue  # deleted / non-legacy asset: try the next hit
        size = opencloud_download(key, asset_id)
        item = {
            "query": query, "asset_id": asset_id, "name": name, "creator": creator,
            "asset_type_id": type_id, "opencloud_verified": size > 0,
            "cached_bytes": size,
        }
        if size > 0:
            return query, item
        fallback = fallback or item
    return query, fallback


def template_files(names):
    files = []
    for sub in ("templates", os.path.join("library", "templates")):
        d = os.path.join(ROOT, sub)
        if not os.path.isdir(d):
            continue
        for fn in sorted(os.listdir(d)):
            if fn.endswith(".json") and fn != "schema.json":
                if not names or fn[:-5] in names:
                    files.append(os.path.join(d, fn))
    return files


def main():
    names = sys.argv[1:]
    key = read_key()
    print("🔑 Open Cloud key %s" % ("connected (hidden)" if key else
          "not found — recording public data only"))
    files = template_files(names)
    if not files:
        print("no templates matched", names)
        return 1
    jobs, owners = [], {}
    for path in files:
        t = json.load(open(path))
        for query in (t.get("roblox") or {}).get("queries") or []:
            jobs.append((query, key))
            owners.setdefault(query, []).append(path)
    # De-duplicate identical queries across templates.
    uniq = list(dict.fromkeys(q for q, _ in jobs))
    with ThreadPoolExecutor(max_workers=8) as pool:
        results = dict(pool.map(fetch_query, [(q, key) for q in uniq]))
    total = verified = 0
    for path in files:
        t = json.load(open(path))
        items = []
        for query in (t.get("roblox") or {}).get("queries") or []:
            item = results.get(query)
            if item:
                items.append(item)
                total += 1
                verified += 1 if item["opencloud_verified"] else 0
        t.setdefault("roblox", {})["items"] = items
        t["roblox"]["source"] = "opencloud+procedural"
        with open(path, "w") as f:
            json.dump(t, f, indent=2, ensure_ascii=False)
            f.write("\n")
        print("  %-16s %d items (%d OpenCloud-verified)" % (
            t.get("name"), len(items),
            sum(1 for i in items if i["opencloud_verified"])))
    print("✅ %d template items fetched, %d OpenCloud-verified/cached in library/assets/"
          % (total, verified))
    return 0


if __name__ == "__main__":
    sys.exit(main())
