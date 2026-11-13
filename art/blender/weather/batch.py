"""Bakes the weathering mask of every exported asset of a category and writes mirrored results.

    tools/buildpc/bl.sh weather art/blender/weather/batch.py <category|all> [id ...] [--force] [--cpu] [--view] [--quality=1]

Reads   C:\\ttd\\export\\<category>\\<id>.glb and .json          (never written to)
Writes  C:\\ttd\\weather\\export\\<category>\\<id>.glb            the same asset with the extra UV layer "wmask"
        C:\\ttd\\weather\\export\\<category>\\<id>_wmask.png      the mask
        C:\\ttd\\weather\\export\\<category>\\<id>.json           the sidecar with a "wmask" entry
        art/out/weather/wmask_<category>.json                   one line of numbers per asset (pulled back to the small machine)
An asset whose source glb is unchanged since its last bake is skipped. Triangle count, bounds, materials and the first UV
layer are compared before and after; an asset that differs is reported and its output removed.
"""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402

from lib import export  # noqa: E402
from weather import assets, masks  # noqa: E402

DEFAULT = ("rolling", "track", "building", "prop")
SPIN_KINDS = ("wheelset", "coupling_rod", "connecting_rod", "crosshead", "rotor")
GROUND = {"rolling": -0.17, "track": 0.0, "building": 0.0, "prop": 0.0, "nature": 0.0, "life": 0.0}


def part_kinds(category):
    """{mesh id: kind} for every moving part named in a sidecar of the category."""
    kinds = {}
    d = os.path.join(assets.EXPORT, category)

    def walk(parts):
        for p in parts or []:
            if isinstance(p, dict):
                if p.get("mesh"):
                    kinds[p["mesh"]] = p.get("kind", "")
                for v in p.values():
                    if isinstance(v, list):
                        walk(v)

    for f in sorted(os.listdir(d)):
        if f.endswith(".json"):
            try:
                with open(os.path.join(d, f), encoding="utf-8") as fh:
                    walk(json.load(fh).get("parts"))
            except Exception as e:  # noqa: BLE001
                print("batch: unreadable sidecar", f, e)
    return kinds


def uv0_range(path):
    g = export.read_glb(path)
    acc = g.get("accessors", [])
    out = []
    for m in g.get("meshes", []):
        for p in m.get("primitives", []):
            a = acc[p["attributes"]["TEXCOORD_0"]] if "TEXCOORD_0" in p["attributes"] else None
            out.append((a.get("count"), [round(x, 4) for x in a.get("min", [])], [round(x, 4) for x in a.get("max", [])]) if a else None)
    return out


def one(category, asset_id, kinds, opt):
    src = os.path.join(assets.EXPORT, category, asset_id + ".glb")
    dst_dir = os.path.join(assets.WX_EXPORT, category)
    dst = os.path.join(dst_dir, asset_id + ".glb")
    os.makedirs(dst_dir, exist_ok=True)
    side = assets.sidecar(category, asset_id)
    stamp = [os.path.getsize(src), int(os.path.getmtime(src)), masks.VERSION]
    old_side = os.path.join(dst_dir, asset_id + ".json")
    if "force" not in opt and os.path.exists(old_side) and os.path.exists(dst):
        try:
            with open(old_side, encoding="utf-8") as f:
                if json.load(f).get("wmask", {}).get("source") == stamp:
                    return "skip", None
        except Exception:  # noqa: BLE001
            pass
    t0 = time.time()
    assets.reset()
    ob = assets.import_glb(src, asset_id)
    kind = kinds.get(asset_id, "")
    spin = kind in SPIN_KINDS
    is_part = asset_id in kinds
    ground = None if (spin or (is_part and category != "rolling")) else GROUND.get(category, 0.0)
    if category == "rolling" and spin:
        ground = None
    info = masks.bake(ob, asset_id, dst_dir, ground_z=ground, spin=spin, quality=float(opt.get("quality", "1")), view="view" in opt)
    if "view" in opt:
        v = os.path.join(dst_dir, asset_id + "_wmask_view.jpg")
        out = os.environ.get("TTD_OUT")
        if out and os.path.exists(v):
            os.makedirs(os.path.join(out, "masks"), exist_ok=True)
            os.replace(v, os.path.join(out, "masks", asset_id + "_wmask_view.jpg"))
    a = export.verify_glb(src)
    b = export.export_glb(ob, dst, vertex_color="ACTIVE" if "COLOR_0" in a["attributes"] else "NONE", tangents="TANGENT" in a["attributes"])
    problems = []
    if a["tris"] != b["tris"]:
        problems.append(f"triangles {a['tris']} -> {b['tris']}")
    for k in ("min", "max"):
        if max(abs(x - y) for x, y in zip(a["bounds_yup"][k], b["bounds_yup"][k])) > 2e-3:
            problems.append(f"bounds {k} {a['bounds_yup'][k]} -> {b['bounds_yup'][k]}")
    if a["materials"] != b["materials"]:
        problems.append(f"materials {a['materials']} -> {b['materials']}")
    n_uv_a = len([x for x in a["attributes"] if x.startswith("TEXCOORD_")])
    n_uv_b = len([x for x in b["attributes"] if x.startswith("TEXCOORD_")])
    if n_uv_b != n_uv_a + 1:
        problems.append(f"UV layers {n_uv_a} -> {n_uv_b}, expected one more")
    ra, rb = uv0_range(src), uv0_range(dst)
    if n_uv_a and [x[1:] if x else None for x in ra] != [x[1:] if x else None for x in rb]:
        problems.append("the first UV layer's range changed")
    if "COLOR_0" in a["attributes"] and "COLOR_0" not in b["attributes"]:
        problems.append("vertex colours were lost")
    info = dict(info)
    info.pop("path", None)
    info["texcoord"] = n_uv_b - 1
    info["source"] = stamp
    info["kind"] = kind
    side["wmask"] = info
    side["bytes_wmask_glb"] = b["bytes"]
    if problems:
        for f in (dst, os.path.join(dst_dir, asset_id + "_wmask.png")):
            if os.path.exists(f):
                os.remove(f)
        print(f"batch: {category}/{asset_id}: REJECTED: " + "; ".join(problems))
        return "bad", {"id": asset_id, "problems": problems}
    with open(old_side, "w", encoding="utf-8", newline="\n") as f:
        json.dump(side, f, indent=1)
    row = {"id": asset_id, "tris": b["tris"], "size": info["size"], "px_per_m": info["px_per_m"], "coverage": info["coverage"],
           "mean": info["mean"], "bake_s": info["seconds"], "total_s": round(time.time() - t0, 1), "device": info["device"],
           "texcoord": info["texcoord"], "spin": spin, "kind": kind}
    print(f"batch: {category}/{asset_id}: ok, {row['tris']} tris, TEXCOORD_{row['texcoord']}, {row['total_s']} s in all")
    return "ok", row


def main(argv):
    opt, pos = {}, []
    for a in argv:
        if a.startswith("--"):
            k, _, v = a[2:].partition("=")
            opt[k] = v or "1"
        else:
            pos.append(a)
    if "cpu" in opt:
        os.environ["TTD_WMASK_DEVICE"] = "CPU"
    cats = DEFAULT if not pos or pos[0] == "all" else (pos[0],)
    ids = set(pos[1:])
    out = os.environ.get("TTD_OUT") or "."
    for cat in cats:
        d = os.path.join(assets.EXPORT, cat)
        if not os.path.isdir(d):
            continue
        kinds = part_kinds(cat)
        rows, bad, skipped = [], [], 0
        for f in sorted(os.listdir(d)):
            if not f.endswith(".glb"):
                continue
            aid = f[:-4]
            if ids and aid not in ids:
                continue
            if not os.path.exists(os.path.join(d, aid + ".json")):
                print(f"batch: {cat}/{aid}: no sidecar, skipped")
                continue
            try:
                st, row = one(cat, aid, kinds, opt)
            except Exception as e:  # noqa: BLE001
                import traceback
                traceback.print_exc()
                st, row = "bad", {"id": aid, "problems": [repr(e)]}
            if st == "ok":
                rows.append(row)
            elif st == "bad":
                bad.append(row)
            else:
                skipped += 1
        p = os.path.join(out, f"wmask_{cat}.json")
        old = {}
        if os.path.exists(p) and (ids or skipped):
            try:
                with open(p, encoding="utf-8") as fh:
                    old = {r["id"]: r for r in json.load(fh).get("assets", [])}
            except Exception:  # noqa: BLE001
                old = {}
        for r in rows:
            old[r["id"]] = r
        with open(p, "w", encoding="utf-8", newline="\n") as fh:
            json.dump({"category": cat, "assets": [old[k] for k in sorted(old)], "rejected": bad}, fh, indent=1)
        print(f"batch: {cat}: {len(rows)} baked, {skipped} unchanged, {len(bad)} rejected")


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
