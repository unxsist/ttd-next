"""Rebuilds the launch field of the first look at space (docs/design/beyond-first-look.md): builds, exports the .glb and
sidecar of each asset with its weathering mask, and renders the review shots (the field laid out as the engine lays it).

    tools/buildpc/bl.sh space art/blender/space/build_all.py [--only=id,id] [--norender] [--noexport] [--samples=48]
"""
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.append(HERE)

import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

import space  # noqa: E402  (imports ik, which registers the industry slots)
import mats  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))

_N = " Made by art/blender/space (night 4, the first look at space). Placed by the engine (AWbSpace), not by the simulation."
ASSETS = {
    "space_crane_a": dict(build=space.build_crane, ground=False, footprint=None, bevel=0.01,
                          notes="The Crane launcher standing: two stages, 73 m, origin at the base of the aft skirt on the axis (it stands on "
                                "space_pad_a's anchor 'rocket'). Engine bells hang 1.55 m below the origin (anchor nozzle). Anchors vent_s1 and "
                                "vent_s2 vent oxygen while it stands fuelled; tip is the nose." + _N),
    "space_crane_a_flame": dict(build=space.build_flame, ground=False, footprint=None, bevel=0.0, wmask=False,
                                notes="The Crane's flame: one emissive body (slot emit_flame, vertex colour white-hot to red), origin at the nozzle "
                                      "exit plane, hanging 47 m down -Z. The engine scales and flickers it." + _N),
    "space_pad_a": dict(build=space.build_pad, ground=True, footprint=[9, 9], bevel=0.02,
                        notes="The pad, 9 x 9 tiles: concrete hardstand 9 m high with the flame trench running out to +X (anchor trench_mouth), "
                              "the launch table (anchor rocket, 15.5 m), the service tower (+Y) with access arm part space_pad_a_arm (rotor about "
                              "+Z: 0 on the rocket, +90 swung clear), deluge water tower, three lightning masts of 118 m, four floodlight masts, "
                              "pipework out of the -Y side to the tank farm, the transporter ramp down the -X side 34 m beyond the footprint." + _N),
    "space_hangar_a": dict(build=space.build_hangar, ground=True, footprint=[6, 10], bevel=0.02,
                           notes="The horizontal assembly hangar, 6 x 10 tiles: door (-Y) half open on a second Crane stage lying on its "
                                 "cradles, transporter rails out of the door, a rail siding along its +X side (buffer stop at -Y) with a loading "
                                 "dock, offices on the -X side, solar on the +X roof slope." + _N),
    "space_tanks_a": dict(build=space.build_tanks, ground=True, footprint=[6, 5], bevel=0.02,
                          notes="The tank farm, 6 x 5 tiles: three methane tanks in a bund, two oxygen spheres (anchors vent_a, vent_b), a "
                                "vent stack (vent_stack), the pipe rack along +Y toward the pad." + _N),
}

# The field as the engine lays it (WbSpace.cpp, kLayout): asset -> (x, y, yaw degrees), site metres, the trench (+X) to the sea.
LAYOUT = [("space_pad_a", 0.0, 0.0, 0.0), ("space_tanks_a", 0.0, -58.0, 0.0), ("space_hangar_a", -90.0, 0.0, 90.0)]


def make(asset_id, do_export=True):
    t0 = time.time()
    spec = ASSETS[asset_id]
    built = spec["build"]()
    main = built["main"]
    ob = main.to_object(asset_id, bevel_width=spec["bevel"], bevel_segments=1)
    made, parts_meta = {}, []
    for part in built.get("parts", []):
        made[part["mesh"]] = part["geo"].to_object(part["mesh"], bevel_width=spec["bevel"], bevel_segments=1)
        parts_meta.append({k: v for k, v in part.items() if k != "geo"})
    lo, hi = shapes.bounds([ob])
    print(f"{asset_id}: {shapes.tri_count(ob)} tris, bounds {tuple(round(x, 2) for x in lo)} .. {tuple(round(x, 2) for x in hi)}, {time.time() - t0:.1f} s")
    if do_export:
        extra = {"made_by": "art/blender/space", "age": 0.5, "suggested_age": 0.5, "height_m": round(float(hi[2]), 2)}
        kw = {}
        if spec.get("wmask") is False:
            kw["wmask"] = False
        wb.export_asset(ob, asset_id, "building", footprint_tiles=spec["footprint"], anchors=main.anchors, parts=parts_meta, notes=spec["notes"],
                        vertex_color="ACTIVE", ground=spec["ground"], strict=False, extra=extra, **kw)
        for mid, po in made.items():
            wb.export_asset(po, mid, "building", notes=f"moving part of {asset_id}: rotor about +Z at its pivot", vertex_color="ACTIVE", ground=False,
                            strict=False, part_kind="rotor")
    return ob, made, built


def main():
    only = ARGS.get("only")
    ids = only.split(",") if only else list(ASSETS)
    mats.prepare_textures()
    obs = {}
    failed = []
    for i in ids:
        try:
            obs[i] = make(i, do_export="noexport" not in ARGS)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            failed.append((i, str(e)))
    if "norender" not in ARGS and "space_pad_a" in obs:
        # lay the field out and stand the rocket on its pad
        show = []
        for aid, x, y, yaw in LAYOUT:
            if aid in obs:
                o = obs[aid][0]
                o.matrix_world = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
                show.append(o)
        pad = obs["space_pad_a"]
        for mid, po in pad[1].items():
            at = next(p["at"] for p in pad[2]["parts"] if p["mesh"] == mid)
            po.matrix_world = Matrix.Translation(at)
            show.append(po)
        if "space_crane_a" in obs:
            rk = obs["space_crane_a"][0]
            rk.matrix_world = Matrix.Translation(pad[2]["main"].anchors["rocket"])
            show.append(rk)
        bpy.context.view_layer.update()
        s = int(ARGS.get("samples", 48))
        wb.gamecam(show, wb.out("space_field_far.jpg"), shot=(950.0, 135.0, 5.6, 38.0), target=(-30.0, -10.0, 15.0), samples=s, look="AgX - Base Contrast")
        wb.gamecam(show, wb.out("space_pad_near.jpg"), shot=(320.0, 135.0, 4.0, 30.0), target=(0.0, 0.0, 35.0), samples=s, look="AgX - Base Contrast")
        if "space_crane_a_flame" in obs:
            fl = obs["space_crane_a_flame"][0]
            a = pad[2]["main"].anchors["rocket"]
            rk.matrix_world = Matrix.Translation((a[0], a[1], a[2] + 30.0))
            fl.matrix_world = Matrix.Translation((a[0], a[1], a[2] + 30.0 - 1.55))
            bpy.context.view_layer.update()
            wb.gamecam(show + [fl], wb.out("space_liftoff.jpg"), shot=(420.0, 135.0, 4.0, 30.0), target=(0.0, 0.0, 40.0), samples=s, look="AgX - Base Contrast")
    if failed:
        print("FAILED:", failed)
        sys.exit(1)
    print("space: all built")


main()
