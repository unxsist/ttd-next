"""Rebuilds everything the industry area owns: builds each asset, checks the contract, exports the .glb and sidecar with
its weathering mask, exports the moving parts once each, and (unless --norender) renders quick game-camera shots.

    tools/buildpc/bl.sh industry art/blender/industry/build_all.py [--only=id,id] [--norender] [--shots=far,near] [--noexport]

The review scenes on photographed ground next to the 1905 buildings are review.py (it loads what this exported).
"""
import json
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)

import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

import ik  # noqa: E402,F401  (registers the industry slots with the village material table)
import mats  # noqa: E402
import registry  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
if "step1" in ARGS:          # step-1 paint codes (brick and roof tones per house); sidecars say so with paint.era 10..14
    vg._paint_mod().force_step(1)
if "cpumask" in ARGS:
    # --cpumask: bake the weathering masks on the CPU at below-normal priority (the mask baker's switch for a long GPU queue)
    os.environ["TTD_WMASK_DEVICE"] = "CPU"
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)
    except Exception:  # noqa: BLE001
        pass


def _geo(part):
    g = part["geo"]
    return g() if callable(g) else g


def make(asset_id, shots=("far", "near"), do_export=True):
    t0 = time.time()
    lib.reset()
    mats.reset()
    spec = registry.ASSETS[asset_id]
    built = spec["build"]()
    main = built["main"]
    print(f"{asset_id}: geometry in {time.time() - t0:.1f} s, about {main.tri_estimate()} tris before bevels")
    ob = main.to_object(asset_id, bevel_width=spec.get("bevel", 0.008), bevel_segments=spec.get("bevel_segments", 1))
    if built.get("plants"):
        import t2050
        fx, fy = spec["footprint"]
        hx, hy = fx * wb.TILE / 2 - 0.5 - 0.42, fy * wb.TILE / 2 - 0.5 - 0.42      # a clump's half width inside the margin
        plants = [p for p in built["plants"] if abs(p[1][0]) < hx and abs(p[1][1]) < hy]
        print(f"{asset_id}: {len(plants)} plants ({len(built['plants']) - len(plants)} dropped at the edge)")
        ob = t2050.merge_plants(ob, plants)
    part_obs, parts_meta, made = [], [], {}
    for part in built.get("parts", []):
        mid = part["mesh"]
        if mid not in made:
            made[mid] = _geo(part).to_object(mid, bevel_width=spec.get("bevel", 0.008), bevel_segments=1)
        part_obs.append((made[mid], part))
        parts_meta.append({k: v for k, v in part.items() if k not in ("geo", "show_deg", "axis_vec")})
    lo, hi = shapes.bounds([ob])
    tris = shapes.tri_count(ob)
    print(f"{asset_id}: built in {time.time() - t0:.1f} s, {tris} tris, bounds {tuple(round(x, 2) for x in lo)} .. {tuple(round(x, 2) for x in hi)}")
    side = None
    if do_export:
        age = built.get("age", spec.get("age", 0.6))
        extra = {"footprint_m": spec.get("footprint_m"), "made_by": "art/blender/industry", "age": age, "suggested_age": age, "height_m": round(float(hi[2]), 2)}
        extra.update(spec.get("extra", {}))
        if getattr(main, "painted", False):      # paint schemes per instance (docs/art/town-colour.md 3)
            extra["paint"] = {"era": vg._paint_mod().sidecar_era(main.era)}
        if len(made) < len(part_obs):
            extra["shared_part_meshes"] = sorted(made)
        side = wb.export_asset(ob, asset_id, spec["category"], footprint_tiles=spec.get("footprint"), anchors=main.anchors, parts=parts_meta, notes=spec.get("notes", ""),
                               vertex_color="ACTIVE", strict=spec.get("strict", True), extra=extra)
        for mid, po in made.items():
            kind = next(p.get("kind") for p in built["parts"] if p["mesh"] == mid)
            wb.export_asset(po, mid, spec["category"], notes=f"moving part of {asset_id}: {kind}, origin at its hub", vertex_color="ACTIVE", ground=False, strict=False,
                            part_kind=kind)
    if shots:
        show = [ob]
        for i, (po, part) in enumerate(part_obs):
            o = po if i == 0 or po.name not in [s.name for s in show] else shapes.duplicate(po, f"{po.name}_{i}")
            ax = part.get("axis_vec", (1, 0, 0))
            o.matrix_world = Matrix.Translation(part["at"]) @ Matrix.Rotation(math.radians(part.get("show_deg", 0.0)), 4, ax)
            show.append(o)
        bpy.context.view_layer.update()
        for shot in shots:
            kw = dict(spec.get("cam", {}).get(shot, {}))
            kw["samples"] = int(ARGS.get("samples", 48))
            if "res" in ARGS:
                kw["res"] = tuple(int(v) for v in ARGS["res"].split("x"))
            wb.gamecam(show, wb.out(f"{asset_id}_{shot}.jpg"), shot=kw.pop("shot", shot), look="AgX - Base Contrast", **kw)
    print(f"{asset_id}: done in {time.time() - t0:.1f} s")
    return side


def main():
    only = ARGS.get("only")
    ids = [i for i in (only.split(",") if only else registry.ASSETS)]
    shots = () if "norender" in ARGS else tuple(s for s in ARGS.get("shots", "far,near").split(",") if s)
    rep = mats.prepare_textures()
    with open(wb.out("textures.json"), "w") as f:
        json.dump(rep, f, indent=1, default=str)
    failed = []
    for i in ids:
        if i not in registry.ASSETS:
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
    print("industry: all built")


main()
