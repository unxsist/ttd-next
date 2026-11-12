"""Family shots: the village assets together on grass from the game camera. Review only, nothing is exported from here.

    tools/buildpc/bl.sh village art/blender/village/review.py [--scene=street|mill|all]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)

import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

import mats  # noqa: E402
import registry  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
SAMPLES = int(ARGS.get("samples", 64))
if "cpu" in ARGS:
    from lib import compat as _compat
    _hip = _compat.setup_hip
    _compat.setup_hip = lambda scene, want_gpu=True: _hip(scene, False)

# id, x, y, rotation about Z in degrees (0 = street side toward -Y)
STREET = [
    ("house_cottage_c", -40, 0, 0), ("house_cottage_a", -32, 0, 0), ("house_terrace_a", -24, 0, 0), ("house_terrace_b", -16, 0, 0), ("house_cottage_b", -8, 0, 0),
    ("house_villa_a", 4, 0, 0), ("house_timber_a", 16, 0, 0), ("house_corner_a", 24, 0, 0), ("shop_a", 32, 0, 0), ("inn_a", 44, 0, 0),
    ("church_a", -4, 26, 0), ("shop_b", 56, 0, 0), ("school_a", 24, 22, 0), ("smithy_a", -34, 20, 0), ("farmhouse_a", 44, 22, 0),
    ("prop_village_market_stall_a", 30, -9, 12), ("prop_village_market_stall_b", 37, -9.5, -8),
]
MILL = [("windmill_tower_a", 0, 0, 0), ("barn_a", -20, -6, 20), ("shed_cart_a", -20, 8, 90), ("farmhouse_a", 18, -8, -15),
        ("prop_village_wall_stone_8m", 10, -14, 0), ("prop_village_wall_stone_corner", 14, -14, 0), ("prop_village_fence_picket_8m", 10, 6, 0), ("prop_village_gate", 2, -14, 0),
        ("prop_village_wall_brick_8m", -8, -14, 0)]


def place(items):
    obs = []
    for (asset_id, x, y, rz) in items:
        if asset_id not in registry.ASSETS:
            continue
        spec = registry.ASSETS[asset_id]
        built = spec["build"]()
        ob = built["main"].to_object(asset_id, bevel_width=spec.get("bevel", 0.018), bevel_segments=spec.get("bevel_segments", 2))
        m = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        ob.matrix_world = m
        obs.append(ob)
        for part in built.get("parts", []):
            po = part["geo"].to_object(part["mesh"], bevel_width=spec.get("bevel", 0.018), bevel_segments=spec.get("bevel_segments", 2))
            po.matrix_world = m @ Matrix.Translation(part["at"]) @ Matrix.Rotation(math.radians(part.get("show_deg", 0.0)), 4, part.get("axis_vec", (0, 1, 0)))
            obs.append(po)
    bpy.context.view_layer.update()
    return obs


def cobbles(x0, x1, y0, y1):
    g = vg.Geo(1)
    g.quad((x0, y0, 0.012), (x1, y0, 0.012), (x1, y1, 0.012), (x0, y1, 0.012), "m_cobble", (0.95, 0.93, 0.9))
    return g.to_object("_street")


def street():
    lib.reset()
    mats.reset()
    obs = place(STREET)
    road = cobbles(-48, 64, -10.5, -4.0)
    houses = [o for o in obs]
    allobs = obs + [road]
    kw = dict(figure=False, samples=SAMPLES)
    wb.gamecam(allobs, wb.out("family_street_far.jpg"), shot=(430.0, 135.0, 2.8, 38.0), target=(8, 6, 3.0), **kw)
    wb.gamecam(allobs, wb.out("family_street_west.jpg"), shot=(190.0, 135.0, 2.0, 36.0), target=(-22, 4, 3.0), **kw)
    wb.gamecam(allobs, wb.out("family_street_east.jpg"), shot=(190.0, 135.0, 2.0, 36.0), target=(30, 2, 3.0), **kw)
    wb.gamecam(allobs, wb.out("family_street_near.jpg"), shot=(60.0, 85.0, 2.0, 30.0), target=(-20, -1, 3.0), **kw)
    wb.gamecam(allobs, wb.out("family_street_near2.jpg"), shot=(60.0, 85.0, 2.0, 30.0), target=(36, -3, 3.0), **kw)


def mill():
    lib.reset()
    mats.reset()
    obs = place(MILL)
    if not obs:
        return
    wb.gamecam(obs, wb.out("family_mill_far.jpg"), shot=(230.0, 135.0, 2.0, 38.0), target=(0, 0, 6.0), figure=False, samples=SAMPLES)
    wb.gamecam(obs, wb.out("family_mill_near.jpg"), shot=(80.0, 85.0, 2.0, 28.0), target=(0, -1, 9.0), figure=False, samples=SAMPLES)


def family(scene="all"):
    mats.prepare_textures(verbose=False)
    if scene in ("street", "all"):
        street()
    if scene in ("mill", "all"):
        mill()


if __name__ == "__main__":
    family(ARGS.get("scene", "all"))
