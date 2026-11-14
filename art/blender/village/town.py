"""The 2050 buildings next to the 1905 houses, as one town: real grass (the flora area's review ground), a cobbled street
with flagged pavements, the shared weathering preview on every asset at its own suggested age, neutral colour.

    tools/buildpc/bl.sh village art/blender/village/town.py [--samples=40] [--views=far,apart] [--clean]

Loads the exported assets (weather.assets), so nothing is built or baked twice. Writes town_<view>.jpg under art/out/village/
(and town_<view>_clean.jpg with --clean). Review only: nothing is exported from here. Assets not exported yet are skipped.
"""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)

import bpy  # noqa: E402

import lib  # noqa: E402,F401
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from weather import preview  # noqa: E402

import mats  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
SAMPLES = int(ARGS.get("samples", 40))

# id, x, y, rotation about Z. The street runs along X; plots front it at y = -4 (a 2 x 2 building therefore sits at y = +4).
TOWN = [
    ("building_2050_market_a", -56, 4, 0), ("house_cottage_c", -44, 0, 0), ("building_2050_infill_a", -36, 0, 0), ("house_cottage_a", -28, 0, 0),
    ("building_2050_terrace_a", -16, 0, 0), ("house_timber_a", -4, 0, 0), ("building_2050_corner_a", 14, 0, 0), ("building_2050_apartments_a", 30, 4, 0),
    ("house_cottage_b", 42, 0, 0), ("church_a", -40, 32, 0), ("house_villa_a", -14, 26, 0), ("house_terrace_a", 2, 24, 0),
]
# (distance, lens, f-stop, elevation), target. "street" is the game camera pulled back to hold the whole street; "near" the corner.
VIEWS = {
    "street": ((280.0, 85.0, 2.4, 38.0), (-13, 2, 5.0)),
    "near": ((72.0, 85.0, 2.0, 32.0), (17, -2, 5.0)),
    "near_west": ((60.0, 85.0, 2.0, 32.0), (-30, -1, 4.0)),
    "far": ((250.0, 135.0, 2.4, 38.0), (8, 4, 5.0)),
}
SUN = dict(sun_az=292.0, sun_el=22.0)      # a spring evening: low, from the west-north-west


def ground():
    """Real grass from the flora area's review ground, as good as level, with the street, its pavements and a side street on it."""
    flora = os.path.join(HERE, "..", "flora")
    if flora not in sys.path:
        sys.path.append(flora)
    import scene as flora_scene
    gr = flora_scene.ground(size=260.0, step=0.9, seed=11)
    V = shapes.verts_of(gr)
    V[:, 2] *= 0.05
    V[:, 2] -= 0.006
    shapes.set_verts(gr, V)
    g = vg.Geo(1)
    one = (1.0, 1.0, 1.0)
    g.box((-70, -10.4, -0.1), (78, -5.4, 0.02), "m_cobble", one, skip=("z0",))                 # the street
    for (ya, yb) in ((-12.0, -10.4), (-5.4, -4.05)):                                             # flagged pavements, a kerb's height up
        g.box((-70, ya, -0.1), (78, yb, 0.1), "m_paving", (0.96, 0.96, 0.96), skip=("z0",))
    g.box((0.6, -4.05, -0.1), (6.4, 40, 0.02), "m_cobble", (0.97, 0.97, 0.97), skip=("z0",))    # the side street beside the corner building
    g.box((-70, 14.5, -0.1), (78, 17.0, 0.015), "m_review_lane", one, skip=("z0",))             # a back lane
    st = g.to_object("_town_street", bevel_width=0.0)
    return [gr, st]


def main():
    from weather import assets
    assets.reset()
    mats.reset()
    mats.prepare_textures(verbose=False)
    placed, t0 = [], time.time()
    for (asset_id, x, y, rz) in TOWN:
        try:
            items = assets.assemble(asset_id, at=(x, y, 0.0), rot_z=rz, weathered=False)
        except Exception as e:  # noqa: BLE001
            print(f"town: {asset_id} not loaded: {e}")
            continue
        for (ob, side, kind) in items:
            wm = side.get("wmask")
            path = None
            if wm:
                path = os.path.join(assets.EXPORT, side["category"], wm["file"])
                i = wm.get("uv_index", wm.get("texcoord", len(ob.data.uv_layers) - 1))
                if 0 <= i < len(ob.data.uv_layers):
                    ob.data.uv_layers[i].name = "wmask"
            placed.append((ob, side, path if (path and os.path.exists(path)) else None))
    bpy.context.view_layer.update()
    print(f"town: loaded {len(placed)} objects in {time.time() - t0:.0f} s")
    objs = [p[0] for p in placed] + ground()
    views = [v for v in ARGS.get("views", "street,near").split(",") if v in VIEWS]
    kw = dict(figure=False, ground=False, samples=SAMPLES, look="None", **SUN)
    if "clean" not in ARGS or "both" in ARGS:
        for i, (ob, side, path) in enumerate(placed):
            try:
                preview.apply(ob, age=side.get("suggested_age", 0.55), damp=0.35, soot=0.4 if side.get("era") == 2050 else 0.6, seed=7 + i * 13, category=side["category"], mask=path,
                              anchors=side.get("anchors"))
            except Exception as e:  # noqa: BLE001
                print(f"town: preview on {side.get('id')} failed: {e}")
        for v in views:
            wb.gamecam(objs, wb.out(f"town_{v}.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **kw)
    if "clean" in ARGS or "both" in ARGS:
        for (ob, side, path) in placed:
            try:
                preview.remove(ob)
            except Exception as e:  # noqa: BLE001
                print(f"town: remove on {side.get('id')} failed: {e}")
        for v in views:
            wb.gamecam(objs, wb.out(f"town_{v}_clean.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **kw)


main()
