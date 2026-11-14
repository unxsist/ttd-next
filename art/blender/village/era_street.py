"""The houses and flats of every era along one street (docs/art/eras.md), each group on the road of its era: real grass (the flora area's review ground), a cobbled street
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
    ("house_1890_terrace_a", -100, 0, 0), ("house_1890_terrace_a", -92, 0, 0), ("house_1890_terrace_a", -84, 0, 0), ("house_1890_terrace_b", -76, 0, 0),
    ("house_1890_terrace_b", -68, 0, 0), ("house_1930_semi_a", -52, 0, 0), ("house_1930_semi_a", -36, 0, 0),
    ("tower_1965_point_a", -12, 4, 0), ("flats_1960_slab_a", 36, 0, 0), ("tower_1965_point_a_clad", 84, 4, 0),
    ("tower_2045_timber_a", 112, 4, 0), ("block_2040_court_a", 152, 16, 0), ("church_a", -60, 40, 0),
]
# the road of each era in front of its buildings: (x0, x1, slot, tint)
ROADS = [(-110, -64, "m_cobble", (1.0, 1.0, 1.0)), (-64, -28, "m_paving_gravel", (0.34, 0.34, 0.35)), (-28, 100, "m_paving_gravel", (0.52, 0.52, 0.53)),
         (100, 180, "m_paving", (1.02, 1.02, 1.0))]
VIEWS = {
    "1890": ((95.0, 85.0, 2.0, 38.0), (-86, -4, 4.0)),
    "1930": ((95.0, 85.0, 2.0, 38.0), (-46, -3, 4.0)),
    "1965": ((260.0, 85.0, 2.4, 38.0), (14, 0, 16.0)),
    "1995": ((170.0, 85.0, 2.2, 38.0), (84, 2, 22.0)),
    "2045": ((300.0, 85.0, 2.4, 38.0), (140, 8, 26.0)),
    "all": ((720.0, 85.0, 4.0, 40.0), (36, 4, 15.0)),
}
SUN = dict(sun_az=292.0, sun_el=22.0)      # a spring evening: low, from the west-north-west


def ground():
    """Real grass from the flora area's review ground, as good as level, with the road of each era and its pavements."""
    flora = os.path.join(HERE, "..", "flora")
    if flora not in sys.path:
        sys.path.append(flora)
    import scene as flora_scene
    gr = flora_scene.ground(size=420.0, step=1.2, seed=11)
    V = shapes.verts_of(gr)
    V[:, 2] *= 0.05
    V[:, 2] -= 0.006
    shapes.set_verts(gr, V)
    gr.location = (35.0, 20.0, 0.0)
    g = vg.Geo(1)
    for (x0, x1, slot, col) in ROADS:
        g.box((x0, -16.5, -0.1), (x1, -9.5, 0.02), slot, col, skip=("z0",))
        for (ya, yb) in ((-18.0, -16.5), (-9.5, -8.0)):
            g.box((x0, ya, -0.1), (x1, yb, 0.1), "m_paving", (0.96, 0.96, 0.96) if x0 < 100 else (1.02, 1.02, 1.0), skip=("z0",))
    st = g.to_object("_era_street", bevel_width=0.0)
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
            print(f"eras: {asset_id} not loaded: {e}")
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
    print(f"eras: loaded {len(placed)} objects in {time.time() - t0:.0f} s")
    objs = [p[0] for p in placed] + ground()
    views = [v for v in ARGS.get("views", "1890,1965").split(",") if v in VIEWS]
    kw = dict(figure=False, ground=False, samples=SAMPLES, look="None", **SUN)
    if "clean" not in ARGS or "both" in ARGS:
        for i, (ob, side, path) in enumerate(placed):
            try:
                preview.apply(ob, age=side.get("suggested_age", 0.55), damp=0.35, soot=(0.75 if side.get("era", 1905) < 1950 else 0.5 if side.get("era", 1905) < 1990 else 0.3), seed=7 + i * 13, category=side["category"], mask=path,
                              anchors=side.get("anchors"))
            except Exception as e:  # noqa: BLE001
                print(f"eras: preview on {side.get('id')} failed: {e}")
        for v in views:
            wb.gamecam(objs, wb.out(f"eras_{v}.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **kw)
    if "clean" in ARGS or "both" in ARGS:
        for (ob, side, path) in placed:
            try:
                preview.remove(ob)
            except Exception as e:  # noqa: BLE001
                print(f"eras: remove on {side.get('id')} failed: {e}")
        for v in views:
            wb.gamecam(objs, wb.out(f"eras_{v}_clean.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **kw)


main()
