"""Rebuilds everything the village area owns: builds each asset, checks the contract, exports the .glb and sidecar, and
renders the game-camera review shots.

    tools/buildpc/bl.sh village art/blender/village/build_all.py [--only=id,id] [--shots=far,near,macro] [--noexport] [--family]

Assets are listed in registry.py. Output: C:\\ttd\\export\\<category>\\<id>.glb + .json on the build PC, review JPGs in art/out/village/.
"""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)

import bpy  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

import mats  # noqa: E402
import registry  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
if "step1" in ARGS:          # step-1 paint codes (brick and roof tones per house); sidecars say so with paint.era 10..14
    vg._paint_mod().force_step(1)
if "cpumask" in ARGS:
    # --cpumask: bake the weathering masks on the CPU (the mask baker's own documented switch, for when the GPU queue is
    # long) with this process at below-normal priority, so it cannot starve the Unreal builds. Review renders stay on the GPU.
    os.environ["TTD_WMASK_DEVICE"] = "CPU"
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)
    except Exception:  # noqa: BLE001
        pass


def make(asset_id, shots=("far", "near"), do_export=True):
    t0 = time.time()
    lib.reset()
    mats.reset()
    spec = registry.ASSETS[asset_id]
    built = spec["build"]()
    main = built["main"]
    ob = main.to_object(asset_id, bevel_width=spec.get("bevel", 0.008), bevel_segments=spec.get("bevel_segments", 1))
    if built.get("plants"):
        import t2050
        ob = t2050.merge_plants(ob, built["plants"])
    part_obs = []
    parts_meta = []
    for part in built.get("parts", []):
        po = part["geo"].to_object(part["mesh"], bevel_width=spec.get("bevel", 0.008), bevel_segments=spec.get("bevel_segments", 1))
        part_obs.append((po, part))
        meta = {k: v for k, v in part.items() if k not in ("geo", "show_deg", "axis_vec")}
        parts_meta.append(meta)
    lo, hi = shapes.bounds([ob])
    tris = shapes.tri_count(ob)
    print(f"{asset_id}: built in {time.time() - t0:.1f} s, {tris} tris, bounds {tuple(round(x, 2) for x in lo)} .. {tuple(round(x, 2) for x in hi)}")
    side = None
    if do_export:
        side = wb.export_asset(ob, asset_id, spec["category"], footprint_tiles=spec.get("footprint"), anchors=main.anchors, parts=parts_meta, notes=spec.get("notes", ""),
                               vertex_color="ACTIVE", strict=spec.get("strict", True),
                               extra={"footprint_m": spec.get("footprint_m"), "made_by": "art/blender/village", "suggested_age": built.get("age", spec.get("age", 0.55)),
                                      **({"paint": {"era": vg._paint_mod().sidecar_era(main.era)}} if getattr(main, "painted", False) else {}),
                                      **({"height_m": round(float(hi[2]), 2), **spec["extra"]} if spec.get("extra") else {})})
        for po, part in part_obs:
            wb.export_asset(po, part["mesh"], spec["category"], notes=f"moving part of {asset_id}: {part.get('kind')}", vertex_color="ACTIVE", ground=False, strict=False, part_kind=part.get("kind"))
    # the review renders show the asset assembled: moving parts at their pivots
    show = [ob]
    for po, part in part_obs:
        po.location = part["at"]
        if part.get("show_deg"):
            from mathutils import Matrix
            import math
            po.matrix_world = Matrix.Translation(part["at"]) @ Matrix.Rotation(math.radians(part["show_deg"]), 4, part.get("axis_vec", (0, 1, 0)))
        show.append(po)
    bpy.context.view_layer.update()
    for shot in shots:
        kw = dict(spec.get("cam", {}).get(shot, {}))
        if "samples" in ARGS:
            kw["samples"] = int(ARGS["samples"])
        if "res" in ARGS:
            kw["res"] = tuple(int(v) for v in ARGS["res"].split("x"))
        wb.gamecam(show, wb.out(f"{asset_id}_{shot}.jpg"), shot=kw.pop("shot", shot), **kw)
    print(f"{asset_id}: done in {time.time() - t0:.1f} s")
    return side


def main():
    only = ARGS.get("only")
    ids = [i for i in (only.split(",") if only else registry.ASSETS)]
    shots = tuple(s for s in ARGS.get("shots", "far,near").split(",") if s)
    rep = mats.prepare_textures()
    with open(wb.out("textures.json"), "w") as f:
        json.dump(rep, f, indent=1)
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
    if "family" in ARGS:
        import review
        review.family()
    if failed:
        print("FAILED:", failed)
        sys.exit(1)
    print("village: all built")


main()
