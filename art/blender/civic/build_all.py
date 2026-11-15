"""Rebuilds everything the civic area owns (civic_assets.py): builds each asset, checks the contract, exports the .glb and
sidecar with its weathering mask and paint era, and renders quick game-camera shots.

    tools/buildpc/bl.sh civic art/blender/civic/build_all.py [--only=id,id] [--norender] [--shots=far,near] [--noexport] [--samples=48]

The review on real ground with the town around it is review.py (it loads what this exported).
"""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)

import bpy  # noqa: E402,F401

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

import cv  # noqa: E402,F401  (paths and the industry slots)
import mats  # noqa: E402
import civic_assets  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
if "cpumask" in ARGS:
    os.environ["TTD_WMASK_DEVICE"] = "CPU"
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)
    except Exception:  # noqa: BLE001
        pass

ERAS = ("1890", "1930", "1965", "1995", "2045")


def make(asset_id, shots=("far", "near"), do_export=True):
    t0 = time.time()
    lib.reset()
    mats.reset()
    spec = civic_assets.ASSETS[asset_id]
    built = spec["build"]()
    main = built["main"]
    print(f"{asset_id}: geometry in {time.time() - t0:.1f} s, about {main.tri_estimate()} tris before bevels")
    ob = main.to_object(asset_id, bevel_width=spec.get("bevel", 0.008), bevel_segments=spec.get("bevel_segments", 1))
    if built.get("plants"):
        import t2050
        fx, fy = spec["footprint"]
        hx, hy = fx * wb.TILE / 2 - 0.5 - 0.42, fy * wb.TILE / 2 - 0.5 - 0.42
        plants = [p for p in built["plants"] if abs(p[1][0]) < hx and abs(p[1][1]) < hy]
        print(f"{asset_id}: {len(plants)} plants ({len(built['plants']) - len(plants)} dropped at the edge)")
        ob = t2050.merge_plants(ob, plants)
    lo, hi = shapes.bounds([ob])
    tris = shapes.tri_count(ob)
    print(f"{asset_id}: built in {time.time() - t0:.1f} s, {tris} tris, bounds {tuple(round(x, 2) for x in lo)} .. {tuple(round(x, 2) for x in hi)}")
    if tris > spec.get("budget", 60000):
        print(f"{asset_id}: OVER BUDGET ({tris} > {spec.get('budget', 60000)})")
    if do_export:
        age = built.get("age", spec.get("age", 0.6))
        extra = {"footprint_m": spec.get("footprint_m"), "made_by": "art/blender/civic", "age": age, "suggested_age": age, "height_m": round(float(hi[2]), 2)}
        extra.update(spec.get("extra", {}))
        if getattr(main, "painted", False):      # paint schemes per instance (docs/art/town-colour.md 3)
            extra["paint"] = {"era": ERAS.index(main.era)}
        wb.export_asset(ob, asset_id, spec["category"], footprint_tiles=spec.get("footprint"), anchors=main.anchors, parts=[], notes=spec.get("notes", ""),
                        vertex_color="ACTIVE", strict=spec.get("strict", True), extra=extra)
    if shots:
        for shot in shots:
            kw = dict(spec.get("cam", {}).get(shot, {}))
            kw["samples"] = int(ARGS.get("samples", 48))
            if "res" in ARGS:
                kw["res"] = tuple(int(v) for v in ARGS["res"].split("x"))
            wb.gamecam([ob], wb.out(f"{asset_id}_{shot}.jpg"), shot=kw.pop("shot", shot), look="AgX - Base Contrast", **kw)
    print(f"{asset_id}: done in {time.time() - t0:.1f} s")


def main():
    only = ARGS.get("only")
    ids = [i for i in (only.split(",") if only else civic_assets.ASSETS)]
    shots = () if "norender" in ARGS else tuple(s for s in ARGS.get("shots", "far,near").split(",") if s)
    rep = mats.prepare_textures()
    with open(wb.out("textures.json"), "w") as f:
        json.dump(rep, f, indent=1, default=str)
    failed = []
    for i in ids:
        if i not in civic_assets.ASSETS:
            print("unknown asset", i)
            continue
        try:
            make(i, shots, do_export="noexport" not in ARGS)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            failed.append((i, str(e)))
    if failed:
        print("FAILED:", failed)
        sys.exit(1)
    print("civic: all built")


main()
