"""The second age's houses (step 3, the notes of step 3-second-age sections 7 and 13; contract in the notes of step 3):
new calls of the town kit's builders (town.py), built in the age's manner: red brick from the station kit (textured in
the game), stone sills, lintels and string courses, slate, three storeys where the first age had two.

Pivot and frame as every house (town.py): the tile's centre on the ground, the front (door, shopfront) towards +X (the
road), inside the 16 x 16 m tile.
Usage: bl.sh <label> art/blender/tiles/houses2.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import station as STN  # noqa: E402,F401  (st_brick: textured brick in the game)

FRONT = TW.FRONT
BRICK = "st_brick"


def terrace2_a():
    """Three houses of three storeys in red brick under slate: stone sills, lintels and string courses, canted bays on
    the ground floor, fanlit doors with hoods; a continuous street front."""
    g = C.Geo()
    rng = np.random.default_rng(211)
    TW.terrace_block(g, rng, ze=9.3, floors=3, wall=BRICK, roof_slot="tw_slate", pitch=34, houses=3, bay=True, hood="flat", arch=False, depth=6.2)
    return g


def terrace2_b():
    """Two tall brick houses: arched heads in brick, dormers in the slate, gabled door hoods; a darker brick."""
    g = C.Geo()
    rng = np.random.default_rng(212)
    TW.terrace_block(g, rng, ze=9.0, floors=3, wall="tw_brick", roof_slot="tw_slate", pitch=38, houses=2, bay=True, hood="gable", dormer=True,
                     arch=True, depth=6.4)
    return g


def shop2_a():
    """Two brick shops with large windows, fascias and awnings, two storeys of rooms over them under slate."""
    g = C.Geo()
    rng = np.random.default_rng(221)
    TW.shop_block(g, rng, ze=9.6, floors=3, wall=BRICK, roof_slot="tw_slate", pitch=34, units=2, render_trim=False)
    return g


def shop2_b():
    """Three narrow brick shops in a row with stone surrounds and shutters above, dormers in the slate."""
    g = C.Geo()
    rng = np.random.default_rng(222)
    TW.shop_block(g, rng, ze=9.4, floors=3, wall="tw_brick", roof_slot="tw_slate", pitch=40, units=3, render_trim=True, dormer=True)
    return g


def villa2_a():
    """A semi-detached pair in red brick: two storeys under a hipped slate roof, a canted bay each side, doors at the
    outer ends under hoods, stone sills and lintels, a shared stack on the party wall and stacks at the ends; front
    gardens behind a dwarf wall with railings, back gardens with a hedge and a shed (the cottage's place in town)."""
    g = C.Geo()
    rng = np.random.default_rng(231)
    x0, x1, y0, y1, ze = -1.0, FRONT, -6.6, 6.6, 6.2
    ws = TW.walls(g, x0, x1, y0, y1, 0, ze, BRICK)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.5, "tw_dressing", d=0.04)
    TW.bands(ws, ("+x", "+y", "-y"), 3.05, 3.2, "tw_dressing", d=0.04)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), ze - 0.3, ze - 0.08, "tw_dressing", d=0.06)
    f = ws["+x"]
    L = f.L
    for s_door, s_bay in ((1.2, 4.1), (L - 1.2, L - 4.1)):              # each house: door at its outer end, a bay inside it
        TW.door(f, s_door, dw=1.0, dh=2.25, fan=True, hood="gable")
        TW.bay_window(g, f, s_bay, 0.0, 2.4, 2.6, "tw_slate")
        TW.window(f, s_bay, 3.7, 1.2, 1.6, panes=(2, 4), head="lintel")
        TW.window(f, s_door, 3.7, 0.9, 1.4, panes=(2, 2), head="lintel")
    for side in ("+y", "-y"):
        w = ws[side]
        TW.window(w, w.L * 0.35, 0.95, 1.0, 1.5, panes=(2, 3), head="lintel")
        TW.window(w, w.L * 0.35, 3.7, 1.0, 1.4, panes=(2, 3), head="lintel")
        TW.window(w, w.L * 0.75, 3.7, 0.8, 1.1, panes=(2, 2), head="lintel")
    b = ws["-x"]
    for s_ in (2.2, 5.0, b.L - 5.0, b.L - 2.2):
        TW.window(b, s_, 0.95, 0.9, 1.3, panes=(2, 2), head="lintel")
        TW.window(b, s_, 3.7, 0.9, 1.3, panes=(2, 2), head="lintel")
    z = TW.roof(g, x0, x1, y0, y1, ze, 32, axis="y", ends=("hip", "hip"), over=0.45, og=0.4, slot="tw_slate", ridge="tw_ridge_slate", rng=rng)
    xm = (x0 + x1) / 2
    TW.chimney(g, xm, 0.0, ze - 0.5, z.ridge + 1.0, w=0.7, d=1.2, pots=4, pot_axis="y", slot=BRICK, rng=rng)
    for yy in (y0 + 0.6, y1 - 0.6):
        TW.chimney(g, xm - 0.6, yy, ze - 0.5, z.ridge + 0.4, w=1.0, d=0.6, pots=2, slot=BRICK, rng=rng)
    # back: a lean-to scullery each, a party fence between the gardens, a hedge at the end, a shed, washing
    for (ey0, ey1, sg) in ((y0 + 0.4, y0 + 3.6, -1), (y1 - 3.6, y1 - 0.4, 1)):
        ew = TW.walls(g, x0 - 2.8, x0, ey0, ey1, 0, 2.7, BRICK, skip=("+x",))
        TW.window(ew["-x"], ew["-x"].L / 2, 0.9, 0.8, 0.9, panes=(2, 2), head=None)
        TW.lean_to(g, x0 - 2.8, x0, ey0, ey1, 2.7, 3.5, "-x", "tw_slate", over=0.15, thick=0.1)
        for yy, s2 in ((ey0, -1), (ey1, 1)):
            TW.opoly(g, [(x0 - 2.8, yy, 2.7), (x0, yy, 2.7), (x0, yy, 3.5)], BRICK, np.array([0, s2, 0.0]))
    TW.paling(g, (-7.6, 0.0), (x0 - 0.1, 0.0), h=1.4)
    TW.hedge(g, (-7.6, -7.6), (-7.6, 7.6), rng=rng, h=1.5)
    TW.hedge(g, (-7.6, -7.6), (x0 - 0.5, -7.6), rng=rng, h=1.4)
    TW.hedge(g, (-7.6, 7.6), (x0 - 0.5, 7.6), rng=rng, h=1.4)
    TW.shed(g, -7.0, -4.6, -5.4, -2.8, 2.0, door_side="+x", wall="tw_board", roof_slot="tw_lead", slope_to="-x")
    TW.washing(g, (-6.6, 3.0), (-4.4, 6.6), rng)
    TW.veg_bed(g, -6.8, -6.8, -4.2, -5.2, rng)
    TW.fruit_tree(g, -5.6, 5.2, 1.0, rng)
    # front: a dwarf wall with railings and two gates, tiled paths to the doors, a bed and shrubs each side
    gaps = []
    for s_door in (1.2, L - 1.2):
        y = y0 + s_door
        gaps.append((y + 7.6 - 0.6, y + 7.6 + 0.6))
        TW.path(g, x1 + 0.3, y - 0.55, 7.6, y + 0.55, "tw_flags")
    TW.low_wall(g, (7.7, -7.9), (7.7, 7.9), h=0.5, t=0.3, slot=BRICK, coping="tw_dressing", gaps=gaps)
    TW.railings(g, (7.7, -7.9), (7.7, 7.9), gaps=gaps)
    TW.low_wall(g, (x1 + 0.1, 0.0), (7.6, 0.0), h=0.5, t=0.25, slot=BRICK, coping="tw_dressing")
    for (sx, sy, r) in ((6.9, -3.2, 0.6), (6.9, 3.2, 0.6), (6.6, -1.2, 0.4), (6.6, 1.2, 0.45)):
        TW.shrub(g, sx, sy, r, rng, flowers="tw_flower_r" if r > 0.5 else None)
    TW.flower_border(g, x1 + 1.0, -5.0, x1 + 1.4, -2.3, rng)
    TW.flower_border(g, x1 + 1.0, 2.3, x1 + 1.4, 5.0, rng)
    return g


PARTS = {"house_terrace2_a": terrace2_a, "house_terrace2_b": terrace2_b, "house_shop2_a": shop2_a, "house_shop2_b": shop2_b,
         "house_villa2_a": villa2_a}


def export_all(only=None):
    for name, fn in PARTS.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        TW.CHIMNEYS.clear()
        g = fn()
        meta = {"origin": "the tile's centre on the ground; front (door, shopfront) towards +X (the road)", "age": 2}
        if TW.CHIMNEYS:
            meta["chimneys"] = list(TW.CHIMNEYS)
        C.export_asset(g.to_object(name), name, meta)


def review():
    """A street of the second age beside one of the first: the new houses facing a road, first-age cottages beyond."""
    import bpy
    import review as R
    C.clear_scene()
    R.ground(-4, -4, 8, 8, lambda px, py: 0)
    cache = {}

    def put(name, x, y, yaw):
        if name not in cache:
            fn = PARTS.get(name) or TW.PARTS[name]
            ob = fn().to_object("_" + name)
            ob.hide_render = True
            cache[name] = ob.data
        o = bpy.data.objects.new(name, cache[name])
        o.location = (x, y, 0.0)
        o.rotation_euler = (0, 0, yaw)
        bpy.context.scene.collection.objects.link(o)
    row = ["house_terrace2_a", "house_shop2_a", "house_villa2_a", "house_terrace2_b", "house_shop2_b"]
    for i, n in enumerate(row):
        put(n, -8.0, (i - 2) * 16.0, 0.0)
    for i, n in enumerate(["tw_cottage_a", "tw_terrace_a", "tw_shop_a", "tw_cottage_b", "tw_terrace_c"]):
        put(n, 24.0, (i - 2) * 16.0, math.pi)
    road = C.Geo()
    road.poly([(0.0, -48.0, 0.03), (16.0, -48.0, 0.03), (16.0, 48.0, 0.03), (0.0, 48.0, 0.03)], "tw_setts")
    road.to_object("road")
    C.review_world()
    out = os.path.join(C.OUT, "age2")
    for name, tgt, w, yaw in (("houses_12", (8.0, 0.0, 4.0), 12 * 16.0, -30.0), ("houses_5", (0.0, -8.0, 5.0), 5 * 16.0, -30.0),
                              ("houses_front", (0.0, 0.0, 5.0), 6 * 16.0, -10.0), ("houses_back", (-8.0, 0.0, 5.0), 6 * 16.0, 170.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=64, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
