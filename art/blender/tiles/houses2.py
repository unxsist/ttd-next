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

C.PALETTE.update({
    "wk_girder": ((0.33, 0.38, 0.45), 0.58, 0.1),          # as age2.py: ironwork painted grey-blue
    "st_hall_glass": ((0.70, 0.76, 0.78), 0.5, 0.0),      # as halls2.py: glazing seen from outside (opaque in the game)
    "wk_dark": ((0.035, 0.035, 0.04), 1.0, 0.0),           # as age.py
})

FRONT = TW.FRONT
box, bar = TW.box, TW.bar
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


def market_hall():
    """A city's market hall: brick walls with an arcade of tall arched windows, a great arched glazed window in the gable
    to the street, an iron-and-glass roof with a louvred lantern along its ridge, stalls under awnings before it."""
    g = C.Geo()
    rng = np.random.default_rng(241)
    x0, x1, y0, y1, ze = -7.2, FRONT + 0.6, -7.2, 7.2, 6.6
    box(g, x0 - 0.15, y0 - 0.15, -0.3, x1 + 0.15, y1 + 0.15, 0.45, "tw_stone")
    ws = TW.walls(g, x0, x1, y0, y1, 0.45, ze, BRICK)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 3.6, 3.78, "tw_dressing", d=0.05)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), ze - 0.35, ze - 0.1, "tw_dressing", d=0.07)
    for side in ("+y", "-y"):
        w = ws[side]
        for k in range(5):
            sx = w.L * (k + 0.5) / 5
            TW.window(w, sx, 1.0, 1.5, 4.1, panes=(3, 7), head="arch", rng=rng)
            if k:
                w.rect(w.L * k / 5 - 0.3, 0.45, w.L * k / 5 + 0.3, ze - 0.35, 0.0, 0.14, "st_brick_dark")      # pilasters
    f = ws["+x"]
    TW.window(f, f.L / 2, 2.8, 5.2, 3.2, panes=(6, 5), head="arch", rng=rng, surround=True)
    for sd in (2.0, f.L - 2.0):
        TW.door(f, sd, dw=1.6, dh=2.6, z0=0.45, fan=True, hood=None)
    TW.window(ws["-x"], ws["-x"].L / 2, 1.2, 2.0, 2.6, panes=(3, 4), head="arch", rng=rng)
    pitch = 34.0
    k = math.tan(math.radians(pitch))
    for xx, sg in ((x0, -1), (x1, 1)):                                                         # brick gables with a round window
        zt = ze + k * (y1 - y0) / 2
        TW.opoly(g, [(xx, y0, ze), (xx, y1, ze), (xx, 0.0, zt)], BRICK, np.array([sg, 0, 0.0]))
        TW.opoly(g, [(xx + sg * 0.03, 1.1 * math.cos(a), ze + 2.0 + 1.1 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)],
                 "st_hall_glass", np.array([sg, 0, 0.0]))
        box(g, xx - 0.12, y0 - 0.1, ze - 0.05, xx + 0.12, y1 + 0.1, ze + 0.1, "tw_dressing")
    # the roof: glazing over the middle of each slope between slated eaves, iron glazing bars, the lantern
    TW.roof(g, x0, x1, y0, y1, ze, pitch, axis="x", ends=("gable", "gable"), over=0.4, og=0.3, slot="tw_slate", ridge="tw_ridge_slate", rng=rng)
    for sg in (-1, 1):
        ya, yb = sg * 1.6, sg * 5.4
        za, zb = ze + k * (7.2 - 1.6) + 0.04, ze + k * (7.2 - 5.4) + 0.04
        q = [(x0 + 0.8, ya, za), (x1 - 0.8, ya, za), (x1 - 0.8, yb, zb), (x0 + 0.8, yb, zb)]
        TW.opoly(g, q, "st_hall_glass", np.array([0, sg * 0.5, 1.0]))
        for xx in np.arange(x0 + 1.0, x1 - 0.7, 0.7):
            bar(g, (xx, ya, za + 0.03), (xx, yb, zb + 0.03), 0.04, 0.04, "wk_girder")
    zr = ze + k * 7.2
    lx0, lx1 = x0 + 1.5, x1 - 1.5
    for sg in (-1, 1):
        TW.opoly(g, [(lx0, sg * 0.9, zr - 0.3), (lx1, sg * 0.9, zr - 0.3), (lx1, sg * 0.9, zr + 0.8), (lx0, sg * 0.9, zr + 0.8)], "wk_dark", np.array([0, sg, 0.0]))
        for xx in np.arange(lx0 + 0.2, lx1, 0.45):
            box(g, xx - 0.04, sg * 0.9 - 0.03, zr - 0.3, xx + 0.04, sg * 0.9 + 0.03, zr + 0.8, "wk_girder")
    TW.roof(g, lx0, lx1, -0.9, 0.9, zr + 0.8, pitch, axis="x", ends=("gable", "gable"), over=0.35, og=0.3, slot="tw_slate", ridge="tw_ridge_slate", thick=0.1,
            gutter=False, rng=rng)
    TW.ground_slab(g, x1 + 0.15, -7.95, 7.95, 7.95, 0.06, "tw_flags")
    for i, yy in enumerate((-5.2, 5.2)):
        TW.stall(g, 6.9, yy, math.pi / 2, rng, i)
    TW.street_lamp(g, 7.4, 0.0, h=3.6)
    return g


def hotel():
    """The inn's place in a town of the second age: a hotel of three storeys in brick with stone dressings, a pillared
    porch in the middle, a canted corner bay at each end, a hipped slate roof with dormers, a coach yard at the back."""
    g = C.Geo()
    rng = np.random.default_rng(251)
    x0, x1, y0, y1, ze = -1.6, FRONT, -7.35, 7.35, 9.8
    ws = TW.walls(g, x0, x1, y0, y1, 0, ze, BRICK)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.55, "tw_dressing", d=0.04)
    for zb in (3.4, 6.6):
        TW.bands(ws, ("+x", "+y", "-y"), zb, zb + 0.16, "tw_dressing", d=0.05)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), ze - 0.45, ze - 0.1, "tw_dressing", d=0.1)                   # the cornice
    TW.quoins(ws["+x"], 0, ze, at_end=True)
    TW.quoins(ws["+x"], 0, ze, at_end=False)
    f = ws["+x"]
    L = f.L
    TW.door(f, L / 2, dw=1.5, dh=2.6, fan=True, hood="portico")
    for s_ in (2.0, 4.6, L - 4.6, L - 2.0):
        TW.window(f, s_, 0.9, 1.4, 2.0, panes=(2, 4), head="lintel", surround=True)
    for z0 in (4.0, 7.2):
        for s_ in (1.6, 3.6, 5.6, L / 2, L - 5.6, L - 3.6, L - 1.6):
            TW.window(f, s_, z0, 1.0, 1.7 if z0 < 6 else 1.5, panes=(2, 4), head="lintel", surround=True,
                      flowers=("tw_flower_r",) if (s_ + z0) % 2 < 1 and z0 < 6 else None, rng=rng)
    for side in ("+y", "-y"):
        w = ws[side]
        for z0 in (0.9, 4.0, 7.2):
            for s_ in (1.8, w.L / 2, w.L - 1.8):
                TW.window(w, s_, z0, 1.0, 1.5, panes=(2, 4), head="lintel")
    b = ws["-x"]
    for z0 in (0.9, 4.0, 7.2):
        for s_ in (2.0, 5.5, b.L - 5.5, b.L - 2.0):
            TW.window(b, s_, z0, 0.9, 1.3, panes=(2, 2), head="lintel")
    dorm = [(-4.5, -1, 1.4), (0.0, -1, 1.4), (4.5, -1, 1.4)]
    z = TW.roof(g, x0, x1, y0, y1, ze, 32, axis="y", ends=("hip", "hip"), over=0.5, og=0.45, slot="tw_slate", ridge="tw_ridge_slate", dormers=dorm,
                dormer_slot=BRICK, rng=rng)
    for yy in (-5.0, 5.0):
        TW.chimney(g, (x0 + x1) / 2, yy, ze - 0.5, z.ridge + 1.2, w=1.2, d=0.7, pots=4, slot=BRICK, rng=rng)
    # a hanging sign on an iron bracket by the porch (no lettering)
    bar(g, (x1 + 0.05, -2.45, 3.9), (x1 + 1.3, -2.45, 3.9), 0.05, 0.05, "tw_iron")
    box(g, x1 + 0.6, -2.5, 2.9, x1 + 1.2, -2.4, 3.8, "tw_door")
    # the coach yard behind: setts, a stable range in brick, barrels
    TW.ground_slab(g, -7.7, -7.7, x0, 7.7, 0.04, "tw_setts")
    sw = TW.walls(g, -7.6, -5.4, -7.4, 1.0, 0, 3.2, BRICK)
    for s_ in (1.6, 4.2, 6.8):
        sw["+x"].rect(s_ - 0.7, 0, s_ + 0.7, 2.4, 0, 0.05, "tw_door")
    TW.roof(g, -7.6, -5.4, -7.4, 1.0, 3.2, 38, axis="y", ends=("hip", "hip"), over=0.25, og=0.2, slot="tw_slate", ridge="tw_ridge_slate", rng=rng)
    for k in range(4):
        TW.barrel(g, -4.4 + 0.7 * (k % 2), 3.0 + 0.7 * (k // 2), 0.9, 0.3)
    TW.low_wall(g, (-7.75, 1.2), (-7.75, 7.8), h=1.8, t=0.25, slot=BRICK, coping="tw_dressing")
    TW.ground_slab(g, x1, -7.95, 7.95, 7.95, 0.06, "tw_flags")
    return g


SITE_META = {}


def site2_large():
    """A brick terrace of the second age going up: three storeys at one end with the first rafters on, two at the other,
    stone sills set in the openings, the floors' joists, scaffolding in three lifts along the whole front, a hoist, bricks
    on pallets, sand, mortar, timber, a cart."""
    import sites as ST
    import age as AG
    import works as WK
    g = C.Geo()
    rng = np.random.default_rng(261)
    x0, x1, y0, y1 = -0.4, FRONT, -8.0, 8.0
    ST.plot_ground(g, -7.0, -7.9, 7.8, 7.9, 263)
    box(g, x0 - 0.2, y0, -0.3, x1 + 0.2, y1, 0.18, "tw_stone")
    ze = 9.2
    hi = lambda y: ze if y < -1.0 else (6.6 if y < 3.0 else 5.4 + 0.3 * math.sin(y * 2.2))
    doors = ((1.6, 2.6, 0.0, 2.2), (7.0, 8.0, 0.0, 2.2), (12.4, 13.4, 0.0, 2.2))
    wins = tuple((a, a + 1.1, z, z + 1.5) for z in (0.9, 4.0, 7.1) for a in (3.6, 9.0, 14.4))
    ST.brick_wall(g, (x1, y0), (x1, y1), lambda s_: hi(y0 + s_), rng, openings=doors + wins)
    ST.brick_wall(g, (x0, y0), (x0, y1), lambda s_: hi(y0 + s_) - 0.4, rng, openings=tuple((a, a + 1.0, z, z + 1.3) for z in (0.9, 4.0) for a in (2.0, 7.5, 13.0)))
    ST.brick_wall(g, (x0, y0 + 0.16), (x1, y0 + 0.16), lambda s_: ze, rng)
    ST.brick_wall(g, (x0, y1 - 0.16), (x1, y1 - 0.16), lambda s_: 5.2 + 0.3 * math.sin(s_ * 1.7), rng)
    for (a, a1, z, z1) in wins:                                                                   # the stone sills, set as it rises
        yy = y0 + a
        if z < hi(yy) - 0.3:
            box(g, x1 - 0.05, yy - 0.08, z - 0.1, x1 + 0.08, yy + 1.18, z, "tw_dressing")
    for zf in (3.1, 6.3):
        for y in np.arange(y0 + 0.5, y1 - 0.3, 0.55):
            if hi(y) > zf + 0.3:
                box(g, x0 + 0.16, y - 0.04, zf - 0.2, x1 - 0.16, y + 0.04, zf, "wk_plank", col=WK.warm(rng, 0.1), bottom=True)
    zr = ST.rafters(g, [y0 + 0.4, y0 + 1.4, y0 + 2.4, y0 + 3.4, y0 + 4.4, y0 + 5.4], x0, x1, ze, 34.0, rng)
    spots = ST.scaffold(g, (x1 + 0.2, y0 + 0.5), (x1 + 0.2, -0.8), (1, 0), [3.0, 5.6, 8.2], 10.0, rng)
    spots += ST.scaffold(g, (x1 + 0.2, -0.2), (x1 + 0.2, y1 - 0.5), (1, 0), [3.0, 5.6], 7.4, rng)
    ST.ladder(g, (x1 + 2.3, 4.4, 0.0), (x1 + 1.45, 4.4, 3.6))
    ST.ladder(g, (x1 + 0.9, -1.8, 3.1), (x1 + 0.9, -3.4, 5.6), w=0.4)
    hx, hy = x1 + 1.2, -5.0
    g.cylinder((hx - 0.2, hy, 10.2), (hx + 1.0, hy, 10.5), 0.06, "tw_pole", n=6)
    g.lathe([(0.0, -0.04), (0.2, -0.04), (0.2, 0.04), (0.0, 0.04)], "wk_iron", axis="y", center=(hx + 0.9, hy, 10.3), n=10, smooth=False)
    bar(g, (hx + 0.9, hy, 10.2), (hx + 0.9, hy, 1.4), 0.03, 0.03, "vh_rope")
    import age2 as A2
    A2.brick_pallet(g, 7.0, 6.6, 8, rng)
    A2.brick_pallet(g, 7.0, -7.0, 6, rng)
    A2.brick_pallet(g, -2.2, 5.4, 9, rng)
    A2.brick_pallet(g, -2.2, 3.9, 7, rng)
    A2.brick_pallet(g, -3.7, 4.6, 5, rng)
    AG.mound(g, -6.4, -6.8, -2.8, -3.4, 1.0, "wk_sand", 272, cell=0.5, run=1.3, tone_a=0.06)
    ST.mortar_trough(g, -1.6, -1.2)
    ST.mortar_trough(g, 6.9, 1.6)
    WK.plank_stack(g, -4.6, 0.6, 3.6, 1.1, 8, rng, along="y")
    TW.cart(g, -4.6, -1.6, 0.4, rng)
    SITE_META.update({"height_m": round(zr, 2), "workers": [[spots[1][0], spots[1][1], spots[1][2], 180.0], [spots[0][0], spots[0][1] + 1.5, spots[0][2], 180.0],
                                                           [spots[2][0], spots[2][1] - 1.0, spots[2][2], 180.0], [-1.0, -1.2, 0.0, 180.0], [6.3, 1.6, 0.0, 0.0]]})
    return g


PARTS = {"house_terrace2_a": terrace2_a, "house_terrace2_b": terrace2_b, "house_shop2_a": shop2_a, "house_shop2_b": shop2_b,
         "house_villa2_a": villa2_a, "house_market_hall": market_hall, "house_hotel": hotel,
         "site2_large": site2_large}


def export_all(only=None):
    for name, fn in PARTS.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        TW.CHIMNEYS.clear()
        g = fn()
        meta = {"origin": "the tile's centre on the ground; front (door, shopfront) towards +X (the road)", "age": 2}
        if TW.CHIMNEYS:
            meta["chimneys"] = list(TW.CHIMNEYS)
        if name == "site2_large":
            meta = {"origin": "the tile's centre on the ground; front towards +X (the road)", "age": 2, **SITE_META}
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
