"""Civic buildings judged where they live: exported assets placed round a market square among the town kit's terraces and
shops (town/street.py's pattern), each instance repainted by the paint rule (town/paint.py, what the master material does)
and weathered by the shared preview, on real ground (flora's), in the low evening sun, from the game camera.
Nothing is exported from here.

    tools/buildpc/bl.sh civic art/blender/civic/review.py -- --scene=square [--years=1905] [--views=town,near] [--samples=40] [--clean]

Writes art/out/civic/review_<scene>_<year>_<view>.jpg.
"""
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
for p in (ROOT, os.path.join(ROOT, "village"), os.path.join(ROOT, "town"), HERE):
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
T = 8.0


def at(aid, tx, ty, w, d, rot=0):
    """An asset of w x d tiles whose footprint's -X/-Y tile corner is at tile (tx, ty), turned rot degrees (0: front -Y)."""
    if rot in (90, 270):
        w, d = d, w
    return (aid, (tx + w / 2) * T, (ty + d / 2) * T, rot)


def row(ids, tx, ty, d, rot=0, w=1):
    return [at(a, tx + i * w, ty, w, d, rot) for i, a in enumerate(ids)]


# The square: setts from tile x -6..6, y -4..3. North side (fronts face -Y onto it): townhall and market hall.
# South side (turned 180, fronts face +Y): a terrace of shops and the bank on its corner. West: the chapel and terraces.
TER = ["house_1890_terrace_a", "house_1890_terrace_c", "house_1890_terrace_e", "house_1890_terrace_d", "house_1890_terrace_b"]
SHOPS = ["shop_1890_a", "shop_1890_b", "shop_1890_c"]
SCENES = {
    "square": dict(
        paved=[(-6, -4, 6, 3, "m_cobble")], roads=[(-14, -6, 14, -4), (-14, 3, 14, 5), (-8, -14, -6, 14), (6, -14, 8, 14)],
        assets=[at("civic_1880_townhall_a", -5, 5, 4, 3), at("market_1880_hall_a", 0, 5, 4, 3), at("bank_1890_a", 4, 5, 2, 2)] +
        row(SHOPS + ["shop_1890_a", "shop_1890_c", "shop_1890_b"], -5, -8, 2, rot=180) + [at("shop_1890_corner_a", 1, -8, 2, 2, rot=180)] +
        row(TER[:3], 3, -8, 2, rot=180) +
        [at("civic_1885_chapel_a", -11, -3, 2, 3, rot=90)] + row(TER[::-1] + TER[:1], -14, 6, 2) + row(TER[1:] + TER, 8, 6, 2) +
        [at("school_1895_board_a", 8, -4, 4, 3, rot=270)] + row(TER + TER, -14, -8, 2, rot=180)[:6],
        views={"town": ((520.0, 85.0, 2.8, 44.0), (0.0, 16.0, 6.0)), "near": ((200.0, 85.0, 2.4, 40.0), (-8.0, 46.0, 9.0)),
               "high": ((800.0, 85.0, 3.0, 52.0), (0.0, 0.0, 4.0))}),
    "edge": dict(
        paved=[], roads=[(-30, -1, 30, 1), (-2, -30, 0, 30)],
        assets=[at("warehouse_1880_quay_a", -12, 2, 3, 2), at("brewery_1880_a", -8, 2, 4, 3), at("cemetery_1870_a", 2, 2, 6, 6),
                at("ground_1910_football_a", -16, -11, 13, 9, rot=0), at("park_1890_bandstand_a", 4, -5, 3, 3)] + row(TER * 3, -16, 6, 2)[:8],
        views={"town": ((420.0, 85.0, 2.8, 46.0), (-20.0, 10.0, 4.0)), "near": ((140.0, 85.0, 2.2, 38.0), (-30.0, 30.0, 8.0))}),
}

# 1965: the replanned town's buildings among the estate kit (council terraces, point blocks, walk-ups, the precinct)
SCENES["1965"] = dict(
    paved=[(-6, -4, 6, 3, "m_paving")], roads=[(-16, -6, 16, -4), (-16, 3, 16, 5), (-8, -16, -6, 16), (6, -16, 8, 16)],
    assets=[at("baths_1968_a", -5, 5, 5, 3), at("church_1965_a", 1, 5, 3, 3), at("pub_1965_estate_a", 4, 5, 2, 2), at("shop_1965_precinct_a", -5, -8, 4, 2, rot=180),
            at("school_1965_a", -16, -16, 6, 4), at("unit_1965_light_a", 9, -10, 4, 3, rot=270), at("tower_1965_point_a", 0, -9, 3, 3, rot=180),
            at("house_1960_estate_a", -14, 6, 3, 2), at("house_1960_estate_a", -11, 6, 3, 2), at("flats_1960_walkup_a", 9, 6, 3, 2), at("house_1960_estate_a", 12, 6, 3, 2),
            at("house_1975_semi_a", -12, -3, 2, 2, rot=90)],
    views={"town": ((560.0, 85.0, 2.8, 44.0), (0.0, 0.0, 6.0)), "near": ((220.0, 85.0, 2.4, 40.0), (-4.0, 40.0, 6.0))})
# 2045: The Quiet's buildings among the timber towers and townhouses
SCENES["2045"] = dict(
    paved=[(-6, -4, 6, 3, "m_paving")], roads=[(-16, -6, 16, -4), (-16, 3, 16, 5), (-8, -16, -6, 16), (6, -16, 8, 16)],
    assets=[at("library_2035_a", -3, 5, 3, 3), at("farm_2040_vertical_a", 1, 5, 3, 3), at("school_2025_a", -16, 6, 5, 4), at("data_2045_hall_a", 9, -10, 6, 4, rot=270),
            at("tower_2045_timber_a", -5, -9, 3, 3, rot=180), at("house_2040_row_a", -1, -8, 3, 2, rot=180), at("flats_2035_row_a", 2, -8, 3, 2, rot=180),
            at("block_2040_court_a", 9, 6, 6, 6), at("office_1998_park_a", -14, -10, 4, 3)],
    views={"town": ((560.0, 85.0, 2.8, 44.0), (0.0, 0.0, 8.0)), "near": ((220.0, 85.0, 2.4, 40.0), (0.0, 40.0, 12.0))})


def ground(scene, size=480.0):
    flora = os.path.join(ROOT, "flora")
    if flora not in sys.path:
        sys.path.append(flora)
    import scene as flora_scene
    gr = flora_scene.ground(size=size, step=1.4, seed=11)
    V = shapes.verts_of(gr)
    V[:, 2] *= 0.05
    V[:, 2] -= 0.006
    shapes.set_verts(gr, V)
    g = vg.Geo(1)
    for (x0, y0, x1, y1) in scene["roads"]:
        g.box((x0 * T, y0 * T, -0.1), (x1 * T, y1 * T, 0.03), "m_cobble", (0.92, 0.9, 0.86), skip=("z0",))
    for (x0, y0, x1, y1, slot) in scene["paved"]:
        g.box((x0 * T, y0 * T, -0.1), (x1 * T, y1 * T, 0.035), slot, (0.95, 0.93, 0.9), skip=("z0",))
    return [gr, g.to_object("_streets", bevel_width=0.0)]


def main():
    from weather import assets
    assets.reset()
    mats.reset()
    mats.prepare_textures(verbose=False)
    name = ARGS.get("scene", "square")
    sc = SCENES[name]
    years = [int(y) for y in ARGS.get("years", "1905").split(",")]
    t0 = time.time()
    src, placed = {}, []
    for i, (aid, x, y, rot) in enumerate(sc["assets"]):
        if aid not in src:
            try:
                ob, side = assets.load(aid, weathered=False)
            except Exception as e:  # noqa: BLE001
                print(f"review: {aid} not loaded: {e}")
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
        placed.append((ob, side, (i * 0.6180339887 + 0.137) % 1.0, i))
    print(f"review: {len(placed)} instances of {len([s for s in src.values() if s])} assets in {time.time() - t0:.0f} s")
    objs = [p[0] for p in placed] + ground(sc)
    views = [v for v in ARGS.get("views", "town,near").split(",") if v in sc["views"]]
    kw = dict(figure=False, ground=False, samples=SAMPLES, look="None", **SUN)
    weathered = "clean" not in ARGS
    for year in years:
        for (ob, side, rnd, i) in placed:
            if side.get("paint"):
                paint.apply(ob, rnd, side["paint"]["era"], year)
        if weathered:
            for (ob, side, rnd, i) in placed:
                preview.remove(ob)
                try:
                    preview.apply(ob, age=side.get("suggested_age", 0.55), damp=0.35, soot=0.75 if year < 1950 else 0.5 if year < 1990 else 0.3, seed=7 + i * 13,
                                  category=side["category"], mask=side["_mask"], anchors=side.get("anchors"))
                except Exception as e:  # noqa: BLE001
                    print(f"review: weathering preview on {side.get('id')} failed: {e}")
        for v in views:
            cam, tgt = sc["views"][v]
            wb.gamecam(objs, wb.out(f"review_{name}_{year}_{v}{'' if weathered else '_clean'}.jpg"), shot=cam, target=tgt, **kw)


main()
