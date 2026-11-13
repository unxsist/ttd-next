"""The street, judged the way the second pass asks: on a photographic ground, with a neutral colour look, clean and with the
shared weathering preview on (each asset at its own suggested age).

    tools/buildpc/bl.sh village art/blender/village/street.py [--samples=40] [--views=near,far]

Loads the exported assets (weather.assets), puts the weathering preview on with each asset's own mask and suggested age,
renders weathered, takes the preview off, renders clean. Writes street_<view>_weathered.jpg and street_<view>_clean.jpg
under art/out/village/. Review only: nothing is exported from here.
"""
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
from ttd import wb  # noqa: E402
from weather import preview  # noqa: E402

import mats  # noqa: E402
import registry  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
SAMPLES = int(ARGS.get("samples", 40))

# id, x, y, rotation about Z (0 = street side toward -Y)
STREET = [
    ("house_cottage_c", -40, 0, 0), ("house_cottage_a", -32, 0, 0), ("house_terrace_a", -24, 0, 0), ("house_terrace_b", -16, 0, 0), ("house_cottage_b", -8, 0, 0),
    ("house_villa_a", 4, 0, 0), ("house_timber_a", 16, 0, 0), ("house_corner_a", 24, 0, 0), ("shop_a", 32, 0, 0), ("inn_a", 44, 0, 0),
    ("church_a", -4, 26, 0), ("shop_b", 56, 0, 0), ("school_a", 24, 22, 0), ("smithy_a", -34, 20, 0), ("farmhouse_a", 44, 22, 0),
    ("prop_village_market_stall_a", 30, -9, 12), ("prop_village_market_stall_b", 37, -9.5, -8),
]
VIEWS = {"near": ((62.0, 85.0, 2.0, 30.0), (-20, -1, 3.0)), "far": ((215.0, 135.0, 2.4, 38.0), (4, 4, 3.0)), "near2": ((62.0, 85.0, 2.0, 30.0), (30, -3, 3.0))}


def ground():
    """A photographic ground from the shared library: rough grass, a cobbled street, worn earth verges and yards."""
    g = vg.Geo(1)
    for ix in range(-10, 10):
        for iy in range(-8, 10):
            x0, y0 = ix * 16.0, iy * 16.0
            if -10.6 < y0 + 8 < -3.9 and False:
                continue
            g.quad((x0, y0, 0.0), (x0 + 16, y0, 0.0), (x0 + 16, y0 + 16, 0.0), (x0, y0 + 16, 0.0), "m_review_grass" if (ix + iy) % 3 else "m_review_pasture",
                   (1.0, 1.0, 1.0))
    g.quad((-60, -10.6, 0.02), (76, -10.6, 0.02), (76, -4.1, 0.02), (-60, -4.1, 0.02), "m_cobble", (1.0, 1.0, 1.0))
    for (ya, yb) in ((-11.6, -10.6), (-4.1, -3.55)):
        g.quad((-60, ya, 0.012), (76, ya, 0.012), (76, yb, 0.012), (-60, yb, 0.012), "m_review_lane", (0.95, 0.95, 0.95))
    g.quad((-44, 12, 0.012), (60, 12, 0.012), (60, 14.2, 0.012), (-44, 14.2, 0.012), "m_review_lane", (1.0, 1.0, 1.0))
    return g.to_object("_street_ground", bevel_width=0.0)


def main():
    """Uses the exported assets (each carries its mask's UV layer and sidecar), so nothing is baked twice."""
    from weather import assets
    assets.reset()
    mats.reset()
    mats.prepare_textures(verbose=False)
    placed = []
    t0 = time.time()
    for (asset_id, x, y, rz) in STREET:
        try:
            items = assets.assemble(asset_id, at=(x, y, 0.0), rot_z=rz, weathered=False)
        except Exception as e:  # noqa: BLE001
            print(f"street: {asset_id} not loaded: {e}")
            continue
        for (ob, side, kind) in items:
            wm = side.get("wmask")
            path = None
            if wm:
                path = os.path.join(assets.EXPORT, side["category"], wm["file"])
                i = wm.get("texcoord", len(ob.data.uv_layers) - 1)
                if 0 <= i < len(ob.data.uv_layers):
                    ob.data.uv_layers[i].name = "wmask"
            placed.append((ob, side, path if (path and os.path.exists(path)) else None))
    bpy.context.view_layer.update()
    print(f"street: loaded {len(placed)} objects in {time.time() - t0:.0f} s")
    gr = ground()
    objs = [p[0] for p in placed] + [gr]
    views = [v for v in ARGS.get("views", "near,far").split(",") if v in VIEWS]
    kw = dict(figure=False, ground=False, samples=SAMPLES, look="None")
    for i, (ob, side, path) in enumerate(placed):           # weathered first: each asset at its own suggested age
        try:
            preview.apply(ob, age=side.get("suggested_age", 0.55), damp=0.35, soot=0.6, seed=7 + i * 13, category=side["category"], mask=path, anchors=side.get("anchors"))
        except Exception as e:  # noqa: BLE001
            print(f"street: preview on {side.get('id')} failed: {e}")
    for v in views:
        wb.gamecam(objs, wb.out(f"street_{v}_weathered.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **kw)
    for (ob, side, path) in placed:
        try:
            preview.remove(ob)
        except Exception as e:  # noqa: BLE001
            print(f"street: remove on {side.get('id')} failed: {e}")
    for v in views:
        wb.gamecam(objs, wb.out(f"street_{v}_clean.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **kw)


main()
