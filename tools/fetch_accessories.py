#!/usr/bin/env python3
"""Download REAL Roblox accessory meshes (hair/hats/glasses/...) for the cast
and convert them to Vic Lite mesh data.

For every accessory asset_id in characters/core-cast.json:
  accessory .rbxm (Open Cloud legacy-asset, key from ../vic-engine/keys.env,
  never printed) -> Handle + Attachment -> SpecialMesh/MeshPart MeshId +
  TextureId -> .mesh geometry + texture PNG.
Attachment math (same as vic-engine build_avatar.py, proven in Blender):
  handle frame = bodyPartFrame * anchor * inverse(attachment frame)
Verts are stored in body-part-local studs (Roblox axes: y up, front -z),
ready for engine/accessories.cpp to place on Head/Torso/arms.
Output (git-ignored cache): library/accessories/<asset_id>.json + .png
Credit: accessory meshes/textures are Roblox catalog items by their creators;
downloaded with the owner's Open Cloud key for use in their videos."""
import gzip, io, json, os, sys
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(ROOT), "vic-engine"))
from rbx import fetch, rbxm            # noqa: E402  (Open Cloud cache/download)
from rbx.mesh import parse_mesh        # noqa: E402

OUT = os.path.join(ROOT, "library", "accessories")
ATTACH = {  # attachment name -> (body part, anchor in part-local studs)
    "HatAttachment": ("Head", (0, 0.6, 0)), "HairAttachment": ("Head", (0, 0.6, 0)),
    "FaceFrontAttachment": ("Head", (0, 0, -0.6)), "FaceCenterAttachment": ("Head", (0, 0, 0)),
    "NeckAttachment": ("Torso", (0, 1, 0)), "BodyFrontAttachment": ("Torso", (0, 0, -0.5)),
    "BodyBackAttachment": ("Torso", (0, 0, 0.5)), "LeftCollarAttachment": ("Torso", (-1, 1, 0)),
    "RightCollarAttachment": ("Torso", (1, 1, 0)), "WaistFrontAttachment": ("Torso", (0, -1, -0.5)),
    "WaistCenterAttachment": ("Torso", (0, -1, 0)), "WaistBackAttachment": ("Torso", (0, -1, 0.5)),
    "LeftShoulderAttachment": ("Left Arm", (0, 1, 0)), "RightShoulderAttachment": ("Right Arm", (0, 1, 0)),
    "LeftGripAttachment": ("Left Arm", (0, -1, 0)), "RightGripAttachment": ("Right Arm", (0, -1, 0)),
}


def fetch2(ref):
    """fetch.fetch with a curl fallback (some CDN replies truncate urllib)."""
    try:
        return fetch.fetch(ref)
    except Exception:
        import subprocess
        from rbx import opencloud
        aid = fetch.asset_id(ref)
        loc = opencloud.asset_location(opencloud.read_key(), aid)
        for _ in range(4):
            r = subprocess.run(["curl", "-sL", "--retry", "3", "-A", "vic-engine-lite", loc],
                               capture_output=True, timeout=120)
            if r.returncode == 0 and len(r.stdout) > 100:
                data = gzip.decompress(r.stdout) if r.stdout[:2] == b"\x1f\x8b" else r.stdout
                os.makedirs(fetch.CACHE, exist_ok=True)
                open(os.path.join(fetch.CACHE, "%d.bin" % aid), "wb").write(data)
                return data
        raise


def lite_asset(aid):
    """Accessory bytes: Lite cache first, else vic-engine fetch (Open Cloud)."""
    p = os.path.join(ROOT, "library", "assets", "%d.bin" % aid)
    if os.path.exists(p):
        b = open(p, "rb").read()
        return gzip.decompress(b) if b[:2] == b"\x1f\x8b" else b
    return fetch.fetch(aid)


def part_geo(part, handle_cf):
    """One Handle/part -> (verts, normals, uvs, faces, tex_ref, tint, alpha)
    in Handle-local studs, or None if it has no mesh."""
    sm = next((c for c in part.children
               if c.class_name in ("SpecialMesh", "BlockMesh", "CylinderMesh")), None)
    if sm is not None and sm.props.get("MeshId"):
        mesh_ref, tex_ref = sm.props["MeshId"], sm.props.get("TextureId")
        scale = sm.props.get("Scale", (1, 1, 1))
        offset = sm.props.get("Offset", (0, 0, 0))
        tint = sm.props.get("VertexColor", (1, 1, 1))
    elif part.class_name == "MeshPart" and (part.props.get("MeshId") or part.props.get("MeshID")):
        mesh_ref = part.props.get("MeshId") or part.props.get("MeshID")
        tex_ref = part.props.get("TextureID") or part.props.get("TextureId")
        size = part.props.get("size") or part.props.get("Size")
        init = part.props.get("InitialSize")
        scale = tuple(s / i for s, i in zip(size, init)) if size and init else (1, 1, 1)
        offset, tint = (0, 0, 0), (1, 1, 1)
    else:
        return None
    m = parse_mesh(fetch2(mesh_ref))
    V = np.array(m["verts"], dtype=np.float64) * np.array(scale) + np.array(offset)
    N = np.array(m["normals"], dtype=np.float64)
    # part frame relative to Handle frame (multi-part accessories)
    ppos, prot = part.props.get("CFrame", handle_cf)
    hpos, hrot = handle_cf
    Rrel = np.array(hrot).reshape(3, 3).T @ np.array(prot).reshape(3, 3)
    trel = np.array(hrot).reshape(3, 3).T @ (np.array(ppos) - np.array(hpos))
    V = V @ Rrel.T + trel
    N = N @ Rrel.T
    alpha = 1.0 - float(part.props.get("Transparency", 0.0) or 0.0)
    return V, N, np.array(m["uvs"], dtype=np.float64), np.array(m["faces"]), tex_ref, tint, alpha


def convert(aid):
    root = rbxm.load(lite_asset(aid))[0]
    handle = root.find(name="Handle")
    if handle is None:
        raise ValueError("no Handle")
    att = next((c for c in handle.children if c.class_name == "Attachment"), None)
    if att is None or att.name not in ATTACH:
        raise ValueError("unsupported attachment %s" % (att and att.name))
    part_name, anchor = ATTACH[att.name]
    apos, arot = att.props.get("CFrame", ((0, 0, 0), rbxm.IDENT))
    Rinv = np.array(arot).reshape(3, 3).T
    shift = np.array(anchor, dtype=np.float64) - Rinv @ np.array(apos)
    handle_cf = handle.props.get("CFrame", ((0, 0, 0), rbxm.IDENT))
    parts = [handle] + [d for d in handle.descendants()
                        if d.class_name in ("Part", "MeshPart") and d is not handle]
    groups = []  # one per texture
    for part in parts:
        g = part_geo(part, handle_cf)
        if g is None:
            continue
        V, N, uv, faces, tex_ref, tint, alpha = g
        V = V @ Rinv.T + shift
        N = N @ Rinv.T
        tex_id = fetch.asset_id(tex_ref) if tex_ref else None
        groups.append(dict(V=V, N=N, uv=uv, faces=faces, tex=tex_id,
                           tint=[float(t) for t in tint], alpha=alpha))
    if not groups:
        raise ValueError("no mesh geometry")
    # merge groups sharing a texture
    merged = {}
    for g in groups:
        key = (g["tex"], tuple(g["tint"]), round(g["alpha"], 3))
        if key in merged:
            m = merged[key]
            g = dict(g, faces=g["faces"] + len(m["V"]))
            for k in ("V", "N", "uv", "faces"):
                m[k] = np.vstack([m[k], g[k]])
        else:
            merged[key] = g
    out_groups = []
    for g in merged.values():
        tex_file = None
        if g["tex"]:
            tex_file = "%d_%d.png" % (aid, g["tex"])
            dest = os.path.join(OUT, tex_file)
            if not os.path.exists(dest):
                img = Image.open(io.BytesIO(fetch2(g["tex"]))).convert("RGBA")
                img.save(dest)
        out_groups.append(dict(
            texture=tex_file, tint=g["tint"], alpha=g["alpha"],
            verts=np.round(g["V"], 4).tolist(), normals=np.round(g["N"], 4).tolist(),
            uvs=np.round(g["uv"], 5).tolist(), faces=g["faces"].astype(int).tolist()))
    return dict(asset_id=aid, name=root.name, part=part_name, attachment=att.name,
                groups=out_groups)


def main():
    os.makedirs(OUT, exist_ok=True)
    cast = json.load(open(os.path.join(ROOT, "characters", "core-cast.json")))
    wanted = {}
    for c in cast:
        for a in c.get("accessories", []):
            if a.get("asset_id"):
                wanted[a["asset_id"]] = "%s/%s" % (c["name"], a.get("kind", "?"))
    ok = fail = 0
    for aid, who in sorted(wanted.items()):
        dest = os.path.join(OUT, "%d.json" % aid)
        if os.path.exists(dest) and "--force" not in sys.argv:
            ok += 1
            continue
        try:
            data = convert(aid)
            json.dump(data, open(dest, "w"))
            nv = sum(len(g["verts"]) for g in data["groups"])
            nf = sum(len(g["faces"]) for g in data["groups"])
            print("%-28s %d %-24s -> %-6s %d verts %d faces" %
                  (who, aid, data["name"][:24], data["part"], nv, nf))
            ok += 1
        except Exception as e:
            fail += 1
            print("FAIL", who, aid, e)
    print("accessories ok=%d fail=%d (of %d)" % (ok, fail, len(wanted)))


if __name__ == "__main__":
    main()
