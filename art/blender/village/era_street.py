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
# One scene per era: its houses and flats in a street with the older houses that would still stand there (the street runs
# along x; every front is on the line y = -8; a 2x2 building therefore stands at y = 0, a 3x3 at y = +4, a 6x6 at y = +16).
SCENES = {
    "1890": dict(road=("m_cobble", (1.0, 1.0, 1.0)), pave=(0.92, 0.9, 0.88), assets=[
        ("house_1890_terrace_a", -28, 0), ("house_1890_terrace_a", -20, 0), ("house_1890_terrace_a", -12, 0), ("house_1890_terrace_a", -4, 0),
        ("house_1890_terrace_b", 4, 0), ("house_1890_terrace_b", 12, 0), ("house_1890_terrace_b", 20, 0), ("shop_a", 28, -4.5), ("inn_a", 40, -4.5),
        ("house_terrace_a", -36, -4.5), ("church_a", -4, 34)],
        street=((150.0, 85.0, 2.2, 38.0), (4, -2, 4.0)), near=((55.0, 85.0, 2.0, 34.0), (-12, -5, 4.0))),
    "1930": dict(road=("m_paving_gravel", (0.33, 0.33, 0.34)), pave=(0.95, 0.95, 0.93), assets=[
        ("house_1930_semi_a", -40, 0), ("house_1930_semi_b", -24, 0), ("house_1930_semi_a", -8, 0), ("flats_1935_deco_a", 16, 0), ("house_1930_semi_b", 40, 0),
        ("house_cottage_a", 52, -4.5), ("house_1890_terrace_a", 60, 0), ("house_1890_terrace_a", 68, 0), ("house_villa_a", -56, -4.5), ("house_1925_council_a", -72, 0)],
        street=((170.0, 85.0, 2.2, 38.0), (6, -2, 5.0)), near=((60.0, 85.0, 2.0, 34.0), (-8, -4, 4.0))),
    "1965": dict(road=("m_paving_gravel", (0.5, 0.5, 0.51)), pave=(0.86, 0.86, 0.85), assets=[
        ("tower_1965_point_a", -36, 4), ("flats_1960_slab_b", 16, 0), ("house_1960_estate_a", 64, 0), ("house_1890_terrace_a", 80, 0), ("house_1890_terrace_a", 88, 0),
        ("tower_1965_point_b", -36, 44), ("church_a", 16, 34), ("house_1960_estate_a", -68, 0), ("house_1975_semi_a", 120, 0), ("flats_1960_walkup_a", 104, 0), ("block_1965_maison_a", -96, 0)],
        street=((300.0, 85.0, 2.4, 40.0), (8, 6, 14.0)), near=((120.0, 85.0, 2.0, 34.0), (-36, -2, 20.0))),
    "1995": dict(road=("m_paving_gravel", (0.45, 0.45, 0.46)), pave=(0.9, 0.84, 0.8), assets=[
        ("tower_1965_point_a_clad", -36, 4), ("flats_1995_a", 0, 0), ("house_1995_a", 28, 0), ("house_1995_a", 44, 0), ("house_2005_town_a", 64, 0),
        ("house_1890_terrace_a", 80, 0), ("house_1930_semi_a", -64, 0), ("tower_1965_point_a_clad", -36, 44), ("church_a", 16, 34),
        ("flats_2000_infill_a", 92, 0), ("house_1890_terrace_a", 104, 0), ("flats_2000_row_a", 120, 0), ("tower_1995_glass_a", 40, 44), ("tower_2005_b", 84, 44)],
        street=((300.0, 85.0, 2.4, 40.0), (2, 6, 14.0)), near=((120.0, 85.0, 2.0, 34.0), (-36, -2, 20.0))),
    "2045": dict(road=("m_paving", (1.04, 1.04, 1.02)), pave=(1.04, 1.04, 1.02), assets=[
        ("tower_2045_timber_a", -36, 4), ("block_2040_court_a", 8, 16), ("house_2040_row_a", 48, 0), ("tower_2045_white_a", 80, 8), ("house_1890_terrace_a", -56, 0),
        ("house_1890_terrace_a", -64, 0), ("church_a", -40, 50), ("tower_2035_mid_a", 48, 44), ("tower_2040_terrace_a", -80, 44), ("office_2040_a", 140, 4), ("flats_2035_infill_a", -76, 0), ("flats_2035_row_a", 108, 0)],
        street=((420.0, 85.0, 2.6, 40.0), (8, 10, 24.0)), near=((150.0, 85.0, 2.0, 34.0), (-36, -2, 28.0))),
}
SCENES["var"] = dict(road=("m_paving_gravel", (0.5, 0.5, 0.51)), pave=(0.86, 0.86, 0.85), assets=[
    ("flats_1960_slab_a", -36, 0), ("flats_1960_slab_b", 36, 0), ("tower_2005_a", -16, 44), ("tower_2005_b", 16, 44)],
    street=((330.0, 85.0, 2.4, 40.0), (0, 14, 22.0)), near=((150.0, 85.0, 2.0, 34.0), (16, 40, 60.0)))
ERA = ARGS.get("era", "1890")
TOWN = [(a, x, y, 0) for (a, x, y) in SCENES[ERA]["assets"]]
VIEWS = {"street": SCENES[ERA]["street"], "near": SCENES[ERA]["near"]}
VIEWS.update({"new40": ((200.0, 85.0, 2.2, 38.0), (-80, 40, 30.0)), "off40": ((150.0, 85.0, 2.0, 36.0), (140, 2, 16.0)), "gable": ((110.0, 85.0, 2.0, 38.0), (65, 1, 17.0), 135.0), "b05": ((240.0, 85.0, 2.2, 40.0), (84, 40, 50.0)), "slabb": ((170.0, 85.0, 2.2, 38.0), (16, -2, 14.0)), "roof95": ((110.0, 85.0, 2.0, 40.0), (40, 44, 58.0)), "b65": ((120.0, 85.0, 2.0, 34.0), (-36, 40, 22.0))})
SUN = dict(sun_az=292.0, sun_el=24.0)      # a spring evening: low, from the west-north-west


def ground():
    """Real grass from the flora area's review ground, as good as level, with the era's road and its pavements."""
    flora = os.path.join(HERE, "..", "flora")
    if flora not in sys.path:
        sys.path.append(flora)
    import scene as flora_scene
    gr = flora_scene.ground(size=360.0, step=1.1, seed=11)
    V = shapes.verts_of(gr)
    V[:, 2] *= 0.05
    V[:, 2] -= 0.006
    shapes.set_verts(gr, V)
    gr.location = (0.0, 30.0, 0.0)
    g = vg.Geo(1)
    slot, col = SCENES[ERA]["road"]
    g.box((-150, -16.5, -0.1), (150, -9.5, 0.02), slot, col, skip=("z0",))
    for (ya, yb) in ((-18.0, -16.5), (-9.5, -8.0)):
        g.box((-150, ya, -0.1), (150, yb, 0.1), "m_paving", SCENES[ERA]["pave"], skip=("z0",))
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
    views = [v for v in ARGS.get("views", "street,near").split(",") if v in VIEWS]
    kw = dict(figure=False, ground=False, samples=SAMPLES, look="None", **SUN)
    if "clean" not in ARGS or "both" in ARGS:
        for i, (ob, side, path) in enumerate(placed):
            try:
                preview.apply(ob, age=side.get("suggested_age", 0.55), damp=0.35, soot=(0.75 if side.get("era", 1905) < 1950 else 0.5 if side.get("era", 1905) < 1990 else 0.3), seed=7 + i * 13, category=side["category"], mask=path,
                              anchors=side.get("anchors"))
            except Exception as e:  # noqa: BLE001
                print(f"eras: preview on {side.get('id')} failed: {e}")
        for v in views:
            wb.gamecam(objs, wb.out(f"eras_{ERA}_{v}.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **({**kw, "az": VIEWS[v][2]} if len(VIEWS[v]) > 2 else kw))
    if "clean" in ARGS or "both" in ARGS:
        for (ob, side, path) in placed:
            try:
                preview.remove(ob)
            except Exception as e:  # noqa: BLE001
                print(f"eras: remove on {side.get('id')} failed: {e}")
        for v in views:
            wb.gamecam(objs, wb.out(f"eras_{ERA}_{v}_clean.jpg"), shot=VIEWS[v][0], target=VIEWS[v][1], **({**kw, "az": VIEWS[v][2]} if len(VIEWS[v]) > 2 else kw))


main()
