"""Town streets for the colour review (docs/art/town-colour.md): exported assets, each instance repainted by the paint rule
(paint.py, what the master material does) and weathered by the shared preview, on real ground in the low evening sun,
from the game camera. Nothing is exported from here.

    tools/buildpc/bl.sh town art/blender/town/street.py -- --scene=1890 [--years=1905,1995] [--views=street,near] [--samples=40] [--clean]

Every asset is imported once; instances are copies with their own mesh (their own colours and weathered slots).
Writes art/out/town/street_<scene>_<year>_<view>.jpg.
"""
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
for p in (ROOT, os.path.join(ROOT, "village"), HERE):
    if p not in sys.path:
        sys.path.append(p)

import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402

import lib  # noqa: E402,F401
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from weather import preview  # noqa: E402

import mats  # noqa: E402
import paint  # noqa: E402
import vg  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
SAMPLES = int(ARGS.get("samples", 40))
SUN = dict(sun_az=292.0, sun_el=24.0)

# The street runs along X between y = -16.5 and -9.5; north-side plots front y = -8 (a 1 x 2 building centres at y = 0, a 2 x 2
# at y = 0 too), south-side plots front y = -18 and are turned 180 degrees (a 1 x 2 centres at y = -26).
N, S = 0.0, -26.0


def row(ids, x0, y, rot, step=8.0):
    return [(a, x0 + i * step, y, rot) for i, a in enumerate(ids)]


SCENES = {
    "1890": dict(road=("m_cobble", (1.0, 1.0, 1.0)), pave=(0.92, 0.9, 0.88), assets=(
        row(["house_1890_terrace_a", "house_1890_terrace_e", "house_1890_terrace_c", "house_1890_terrace_e"] + ["shop_1890_a", "shop_1890_b", "shop_1890_c"], -60.0, N, 0) +
        [("shop_1890_corner_a", 0.0, N, 0)] + row(["house_1890_terrace_a"] * 3, 12.0, N, 0) +
        row(["house_1890_terrace_b"] * 3 + ["house_1890_terrace_d"] * 2 + ["shop_1890_a"] * 2 + ["house_1890_terrace_d"] * 3 + ["house_1890_terrace_b"] * 2, -60.0, S, 180)),
        views={"street": ((170.0, 85.0, 2.2, 46.0), (-22.0, -8.0, 4.0)), "near": ((75.0, 85.0, 2.0, 50.0), (-16.0, -7.0, 4.0)),
               "far": ((320.0, 85.0, 2.6, 42.0), (-10.0, -13.0, 4.0))}),
}


def seq(items, x0, side, gap=0.0):
    """Buildings side by side along the street: [(id, width in tiles, depth in tiles)] from x0, on the north side (side 1)
    fronting y = -8, or the south side (side -1, turned 180) fronting y = -18."""
    out, x = [], x0
    for (aid, wt, dt) in items:
        w, d = wt * 8.0, dt * 8.0
        cx = x + w / 2
        out.append((aid, cx, (-8.0 + d / 2) if side > 0 else (-18.0 - d / 2), 0 if side > 0 else 180))
        x += w + gap
    return out


SCENES["1965"] = dict(road=("m_paving_gravel", (0.5, 0.5, 0.51)), pave=(0.86, 0.86, 0.85), assets=(
    seq([("house_1960_estate_a", 3, 2), ("house_1960_estate_a", 3, 2), ("tower_1965_point_a", 3, 3), ("shop_1965_precinct_a", 4, 2),
         ("tower_1965_point_b", 3, 3), ("flats_1960_walkup_a", 3, 2), ("house_1960_estate_a", 3, 2)], -88.0, 1, gap=4.0) +
    seq([("flats_1960_slab_a", 8, 2), ("block_1965_maison_a", 4, 2), ("tower_1965_point_a", 3, 3), ("house_1975_semi_a", 2, 2), ("house_1975_semi_a", 2, 2)], -88.0, -1, gap=6.0)),
    views={"street": ((260.0, 85.0, 2.4, 46.0), (-20.0, -6.0, 12.0)), "near": ((110.0, 85.0, 2.0, 48.0), (-30.0, -4.0, 16.0)),
           "far": ((480.0, 85.0, 2.6, 44.0), (0.0, -13.0, 10.0))})


SCENES["1930"] = dict(road=("m_paving_gravel", (0.33, 0.33, 0.34)), pave=(0.95, 0.95, 0.93), assets=(
    seq([("house_1930_semi_a", 2, 2), ("house_1930_semi_b", 2, 2), ("house_1930_semi_a", 2, 2), ("shop_1930_parade_a", 4, 1), ("cinema_1935_a", 3, 4),
         ("garage_1930_a", 2, 2), ("house_1925_council_a", 2, 2)], -80.0, 1, gap=1.0) +
    seq([("flats_1935_deco_a", 4, 2), ("house_1930_semi_b", 2, 2), ("house_1930_semi_a", 2, 2), ("shop_1930_parade_a", 4, 1), ("house_1925_council_a", 2, 2)], -80.0, -1, gap=2.0)),
    views={"street": ((200.0, 85.0, 2.3, 46.0), (-36.0, -6.0, 5.0)), "near": ((85.0, 85.0, 2.0, 48.0), (-28.0, -6.0, 4.0))})
SCENES["2045"] = dict(road=("m_paving", (1.04, 1.04, 1.02)), pave=(1.04, 1.04, 1.02), assets=(
    seq([("house_2040_row_a", 3, 2), ("tower_2045_timber_a", 3, 3), ("flats_2035_infill_a", 2, 2), ("tower_2035_mid_a", 3, 3), ("flats_2035_row_a", 3, 2),
         ("house_1890_terrace_e", 1, 2), ("house_1890_terrace_e", 1, 2), ("office_2040_a", 4, 3)], -100.0, 1, gap=4.0) +
    seq([("house_2040_row_a", 3, 2), ("flats_2035_row_a", 3, 2), ("house_1890_terrace_c", 1, 2), ("house_1890_terrace_c", 1, 2), ("flats_2035_infill_a", 2, 2)], -100.0, -1, gap=4.0)),
    views={"street": ((300.0, 85.0, 2.4, 46.0), (-40.0, -4.0, 14.0)), "near": ((120.0, 85.0, 2.0, 48.0), (-60.0, -4.0, 12.0))})


SCENES["city"] = dict(road=("m_paving", (1.0, 1.0, 0.98)), pave=(1.02, 1.02, 1.0), assets=(
    seq([("house_2012_semi_a", 2, 2), ("flats_2015_colour_a", 4, 2), ("tower_2008_glass_c", 3, 3), ("tower_2015_landmark_a", 4, 4), ("tower_2035_slim_a", 2, 2),
         ("office_2005_glass_a", 4, 3), ("flats_2038_colour_a", 4, 2), ("house_2040_detached_a", 2, 2)], -110.0, 1, gap=4.0) +
    seq([("house_2040_detached_a", 2, 2), ("flats_2020_colour_b", 3, 2), ("office_1975_concrete_a", 3, 3), ("tower_2042_landmark_a", 4, 4), ("mall_2000_a", 6, 4),
         ("tower_2000_glass_b", 2, 2), ("house_2012_semi_a", 2, 2)], -110.0, -1, gap=4.0)),
    views={"street": ((520.0, 85.0, 2.6, 38.0), (-10.0, 0.0, 30.0)), "near": ((220.0, 85.0, 2.2, 42.0), (-20.0, -10.0, 20.0))})


def ground(scene):
    flora = os.path.join(ROOT, "flora")
    if flora not in sys.path:
        sys.path.append(flora)
    import scene as flora_scene
    gr = flora_scene.ground(size=420.0, step=1.2, seed=11)
    V = shapes.verts_of(gr)
    V[:, 2] *= 0.05
    V[:, 2] -= 0.006
    shapes.set_verts(gr, V)
    gr.location = (0.0, -13.0, 0.0)
    g = vg.Geo(1)
    slot, col = scene["road"]
    g.box((-200, -16.5, -0.1), (200, -9.5, 0.02), slot, col, skip=("z0",))
    for (ya, yb) in ((-18.0, -16.5), (-9.5, -8.0)):
        g.box((-200, ya, -0.1), (200, yb, 0.1), "m_paving", scene["pave"], skip=("z0",))
    return [gr, g.to_object("_street", bevel_width=0.0)]


def main():
    from weather import assets
    assets.reset()
    mats.reset()
    mats.prepare_textures(verbose=False)
    sc = SCENES[ARGS.get("scene", "1890")]
    years = [int(y) for y in ARGS.get("years", "1905").split(",")]
    t0 = time.time()
    src = {}
    placed = []
    for i, (aid, x, y, rot) in enumerate(sc["assets"]):
        if aid not in src:
            try:
                ob, side = assets.load(aid, weathered=False)
            except Exception as e:  # noqa: BLE001
                print(f"street: {aid} not loaded: {e}")
                src[aid] = None
                continue
            ob.hide_render = True
            wm = side.get("wmask")
            mask = None
            if wm:
                mask = os.path.join(assets.EXPORT, side["category"], wm["file"])
                k = wm.get("uv_index", wm.get("texcoord", len(ob.data.uv_layers) - 1))
                if 0 <= k < len(ob.data.uv_layers):
                    ob.data.uv_layers[k].name = "wmask"
            side["_mask"] = mask if (mask and os.path.exists(mask)) else None
            src[aid] = (ob, side)
        if src[aid] is None:
            continue
        ob0, side = src[aid]
        ob = ob0.copy()
        ob.data = ob0.data.copy()
        bpy.context.scene.collection.objects.link(ob)
        ob.hide_render = False
        ob.matrix_world = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
        rnd = ((i * 0.6180339887 + 0.137) % 1.0)
        placed.append((ob, side, rnd, i))
    print(f"street: {len(placed)} instances of {len([s for s in src.values() if s])} assets in {time.time() - t0:.0f} s")
    objs = [p[0] for p in placed] + ground(sc)
    views = [v for v in ARGS.get("views", "street").split(",") if v in sc["views"]]
    kw = dict(figure=False, ground=False, samples=SAMPLES, look="None", **SUN)
    weathered = "clean" not in ARGS
    for year in years:
        n = 0
        for (ob, side, rnd, i) in placed:
            if side.get("paint"):
                n += paint.apply(ob, rnd, side["paint"]["era"], year) > 0
        print(f"street: {year}: {n} instances repainted")
        if weathered:
            for (ob, side, rnd, i) in placed:
                preview.remove(ob)
                try:
                    preview.apply(ob, age=side.get("suggested_age", 0.55), damp=0.35, soot=0.75 if year < 1950 else 0.5 if year < 1990 else 0.3, seed=7 + i * 13,
                                  category=side["category"], mask=side["_mask"], anchors=side.get("anchors"))
                except Exception as e:  # noqa: BLE001
                    print(f"street: weathering preview on {side.get('id')} failed: {e}")
        for v in views:
            cam, tgt = sc["views"][v]
            wb.gamecam(objs, wb.out(f"street_{ARGS.get('scene', '1890')}_{year}_{v}{'' if weathered else '_clean'}.jpg"), shot=cam, target=tgt, **kw)


main()
