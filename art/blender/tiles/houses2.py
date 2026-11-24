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
import street2 as S2  # noqa: E402

C.PALETTE.update({
    "wk_girder": ((0.33, 0.38, 0.45), 0.58, 0.1),          # as age2.py: ironwork painted grey-blue
    "st_hall_glass": ((0.78, 0.83, 0.84), 0.5, 0.0),      # as halls2.py: glazing seen from outside (opaque in the game)
    "wk_dark": ((0.035, 0.035, 0.04), 1.0, 0.0),           # as age.py
})

FRONT = TW.FRONT
box, bar = TW.box, TW.bar
cyl, tone = TW.cyl, TW.tone
UP = np.array([0.0, 0.0, 1.0])
BRICK = "st_brick"


def terrace2_a():
    """Four houses of the second age, each its own: three storeys with a dormer, three with a canted bay and stone quoins,
    two with a gable to the street, three behind a parapet; red and darker brick, stone bands, sills and lintels."""
    g = C.Geo()
    rng = np.random.default_rng(211)
    S2.block(g, rng, [S2.Unit(4.2, 3, "door", "ridge", "st_brick", dormers=1, depth=6.4),
                      S2.Unit(3.8, 3, "bay", "ridge", "tw_brick", quoins=True, depth=6.8, hood="gable"),
                      S2.Unit(4.2, 2, "bay", "gable", "st_brick", depth=6.2, setback=0.15, bay_up=True),
                      S2.Unit(3.8, 3, "door", "parapet", "tw_brick", depth=6.6, quoins=True)])
    return g


def terrace2_b():
    """Three tall houses: a brick one with a bay carried up two floors and two dormers, a gabled one between, a
    rendered one with a portico and moulded surrounds."""
    g = C.Geo()
    rng = np.random.default_rng(212)
    S2.block(g, rng, [S2.Unit(5.4, 3, "bay", "ridge", "tw_brick", dormers=2, bay_up=True, hood="gable", depth=6.6),
                      S2.Unit(5.0, 2, "door", "gable", "st_brick", quoins=True, depth=6.2, setback=0.2),
                      S2.Unit(5.6, 3, "bay", "ridge", "tw_render", dormers=1, bay_up=True, hood="portico", depth=7.0)])
    return g


def shop2_a():
    """Three shops under three roofs: an oriel over a red-awninged shop, a gabled shop with a green awning, a lower one
    with two dormers and an ochre awning."""
    g = C.Geo()
    rng = np.random.default_rng(221)
    S2.block(g, rng, [S2.Unit(5.6, 3, "shop", "ridge", "st_brick", oriel=True, awning="aw_red", dormers=1, depth=6.6),
                      S2.Unit(4.6, 3, "shop", "gable", "tw_brick", awning="tw_awning", depth=6.2, setback=0.1),
                      S2.Unit(5.8, 2, "shop", "ridge", "st_brick", dormers=2, awning="aw_ochre", quoins=True, depth=6.8)])
    return g


def shop2_b():
    """The corner block: three shops, a parapet with a blue awning, a lower one with an oriel and dormers, and a tall
    corner shop with quoins and a round turret under a slate spire."""
    g = C.Geo()
    rng = np.random.default_rng(222)
    S2.block(g, rng, [S2.Unit(4.8, 3, "shop", "parapet", "tw_brick", awning="aw_blue", depth=6.4),
                      S2.Unit(5.4, 2, "shop", "ridge", "st_brick", dormers=2, awning="aw_ochre", oriel=True, depth=6.8),
                      S2.Unit(5.8, 3, "shop", "ridge", "st_brick", awning="tw_awning", quoins=True, depth=7.0)], turret=True)
    return g


def villa2_a():
    """A semi-detached pair in red brick behind front gardens, the halves told apart: one with a gable to the street
    over a bay of two storeys, the other under a ridge with a bay, a dormer and a porch."""
    g = C.Geo()
    rng = np.random.default_rng(231)
    S2.block(g, rng, [S2.Unit(8.0, 2, "bay", "gable", "st_brick", bay_up=True, quoins=True, depth=7.2, hood="gable", setback=0.3),
                      S2.Unit(8.0, 2, "bay", "ridge", "st_brick", dormers=1, depth=7.2, hood="portico", pitch=40)], garden=True)
    return g


IRON = "st_paint_green"       # cast iron in the station kit's green paint


def market_hall():
    """A city's market hall of iron and glass filling its tile: rows of slender green cast-iron columns under a glazed
    roof with a raised lantern along the ridge, glazed gable ends with a fan of glazing bars, open sides with stalls and
    striped awnings inside and before it, a low brick plinth and a pavement."""
    g = C.Geo()
    rng = np.random.default_rng(241)
    x0, x1, y0, y1 = -7.4, FRONT + 1.1, -7.4, 7.4
    ze, pitch = 6.2, 28.0
    k = math.tan(math.radians(pitch))
    hw = (y1 - y0) / 2
    zr = ze + k * hw
    TW.ground_slab(g, -7.9, -7.9, 7.95, 7.95, 0.06, "tw_flags")
    # columns: a grid along both long sides and down the middle aisle, with capitals and brackets
    xs = np.linspace(x0, x1, 5)
    for x in xs:
        for y in (y0, -2.4, 2.4, y1):
            g.cylinder((x, y, 0.06), (x, y, ze), 0.13, IRON, n=10)
            g.cylinder((x, y, 0.06), (x, y, 0.5), 0.2, IRON, n=10)
            g.lathe([(0.14, ze - 0.4), (0.3, ze - 0.1), (0.3, ze)], IRON, axis="z", center=(x, y, 0), n=10, cap0=False, cap1=True)
        for y0_, y1_ in ((y0, -2.4), (-2.4, 2.4), (2.4, y1)):
            bar(g, (x, y0_, ze), (x, y1_, ze), 0.14, 0.3, IRON)                                     # cross girders
            for t in (0.2, 0.8):                                                                  # arched brackets
                ym = y0_ + (y1_ - y0_) * t
                bar(g, (x, y0_ if t < 0.5 else y1_, ze - 1.2), (x, ym, ze - 0.05), 0.07, 0.07, IRON)
    for y in (y0, -2.4, 2.4, y1):
        bar(g, (x0, y, ze), (x1, y, ze), 0.14, 0.3, IRON)                                           # eaves and aisle girders
    # the roof: glazing between iron rafters, a slated strip at the eaves, the lantern with louvred sides
    for sg in (-1, 1):
        ya, yb = sg * (hw + 0.4), sg * 1.4
        za, zb = ze - 0.4 * k, zr - 1.4 * k
        q = [(x0 - 0.4, ya, za), (x1 + 0.4, ya, za), (x1 + 0.4, yb, zb), (x0 - 0.4, yb, zb)]
        TW.opoly(g, q, "st_hall_glass", np.array([0, sg * 0.5, 1.0]))
        TW.opoly(g, q, IRON, np.array([0, -sg * 0.5, -1.0]), col=(0.7, 0.7, 0.7))
        yc = sg * (hw + 0.4 - 1.2)
        q2 = [(x0 - 0.4, ya, za + 0.02), (x1 + 0.4, ya, za + 0.02), (x1 + 0.4, yc, ze - (abs(yc) - hw) * k + 0.02), (x0 - 0.4, yc, ze - (abs(yc) - hw) * k + 0.02)]
        TW.opoly(g, q2, "tw_slate", np.array([0, sg * 0.5, 1.0]))
        for x in np.arange(x0 - 0.4, x1 + 0.45, 0.8):
            bar(g, (x, ya, za + 0.04), (x, yb, zb + 0.04), 0.06, 0.06, IRON)
        bar(g, (x0 - 0.4, ya, za), (x1 + 0.4, ya, za), 0.1, 0.12, IRON)
    lw, lz = 1.4, zr - 1.4 * k
    for sg in (-1, 1):
        TW.opoly(g, [(x0, sg * lw, lz), (x1, sg * lw, lz), (x1, sg * lw, lz + 1.1), (x0, sg * lw, lz + 1.1)], "wk_dark", np.array([0, sg, 0.0]))
        for x in np.arange(x0 + 0.2, x1, 0.4):
            box(g, x - 0.04, sg * lw - 0.03, lz, x + 0.04, sg * lw + 0.03, lz + 1.1, IRON)
        TW.opoly(g, [(x0 - 0.3, 0.0, lz + 1.9), (x1 + 0.3, 0.0, lz + 1.9), (x1 + 0.3, sg * (lw + 0.5), lz + 1.05), (x0 - 0.3, sg * (lw + 0.5), lz + 1.05)],
                 "st_hall_glass", np.array([0, sg * 0.5, 1.0]))
    cyl(g, (x0 - 0.3, 0, lz + 1.92), (x1 + 0.3, 0, lz + 1.92), 0.08, IRON, n=6)
    # the gable ends: glazed, a fan of bars, a round window, a crest with a finial
    for xx, sg in ((x0, -1), (x1, 1)):
        tri = [(xx, y0, ze), (xx, y1, ze), (xx, 0.0, zr)]
        TW.opoly(g, tri, "st_hall_glass", np.array([sg, 0, 0.0]))
        for t in np.linspace(-0.9, 0.9, 9):
            bar(g, (xx + sg * 0.03, t * hw, ze), (xx + sg * 0.03, 0.0, zr - 0.1), 0.05, 0.05, IRON)
        bar(g, (xx + sg * 0.05, y0 - 0.2, ze - 0.05), (xx + sg * 0.05, 0.0, zr + 0.15), 0.12, 0.2, IRON)
        bar(g, (xx + sg * 0.05, y1 + 0.2, ze - 0.05), (xx + sg * 0.05, 0.0, zr + 0.15), 0.12, 0.2, IRON)
        bar(g, (xx + sg * 0.05, y0, ze), (xx + sg * 0.05, y1, ze), 0.14, 0.25, IRON)
        TW.ico(g, (xx + sg * 0.05, 0.0, zr + 0.45), 0.22, "tw_gold")
    # a low brick plinth wall on the back and the far side, the open fronts to the streets
    box(g, x0 - 0.2, y1 - 0.15, 0.0, x1 + 0.2, y1 + 0.15, 0.9, "st_brick")
    box(g, x0 - 0.15, y0, 0.0, x0 + 0.15, y1, 0.9, "st_brick")
    # stalls inside under the roof and two before it, each under a striped awning of its own colour
    for i, (sx, sy) in enumerate(((-4.6, -4.8), (-4.6, 0.0), (-4.6, 4.8), (0.2, -4.8), (0.2, 4.8), (3.6, 0.0))):
        TW.stall(g, sx, sy, math.pi / 2 if i % 2 else 0.0, rng, i)
    for i, yy in enumerate((-5.4, 5.4)):
        TW.stall(g, 7.0, yy, math.pi / 2, rng, i + 2)
    for (bx, by) in ((-1.5, -1.0), (-2.2, 1.6), (2.0, 2.2)):
        for k2 in range(3):
            box(g, bx + k2 * 0.5, by, 0.06, bx + k2 * 0.5 + 0.42, by + 0.36, 0.4, "tw_wood", col=tone(rng, 0.1))
    TW.street_lamp(g, 7.5, 0.0, h=3.6)
    return g


def townhall2():
    """The second age's town hall, the painting's centre piece: three storeys of pale ashlar over a rusticated ground
    floor, five bays a side of the centre, a hipped slate roof with dormers, and a clock tower rising from the centre of
    the front: a belfry stage with arched openings, clock faces on three sides, a slated spire with a gilded finial; a
    porch up a flight of steps, a forecourt with lamps."""
    g = C.Geo()
    rng = np.random.default_rng(271)
    x0, x1, y0, y1, ze = -4.2, FRONT - 0.4, -7.4, 7.4, 11.2
    ws = TW.walls(g, x0, x1, y0, y1, 0, ze, "tw_ashlar")
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 0, 1.0, "tw_stone", d=0.08)
    for zb in (4.0, 7.6):
        TW.bands(ws, ("+x", "-x", "+y", "-y"), zb, zb + 0.2, "tw_dressing", d=0.08)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), ze - 0.55, ze, "tw_dressing", d=0.18)
    for zr_ in np.arange(1.3, 3.8, 0.5):                                                     # rustication on the ground floor
        TW.bands(ws, ("+x", "+y", "-y"), zr_, zr_ + 0.04, "tw_stone", d=0.02)
    for w in ws.values():
        TW.quoins(w, 1.0, ze - 0.55, at_end=True, slot="tw_dressing")
    f = ws["+x"]
    for s_ in (1.4, 3.6, 5.6, f.L - 5.6, f.L - 3.6, f.L - 1.4):
        TW.window(f, s_, 1.5, 1.15, 2.1, panes=(2, 4), head="arch", surround=True)
        TW.window(f, s_, 4.7, 1.15, 2.2, panes=(2, 4), head="hood", surround=True)
        TW.window(f, s_, 8.3, 1.05, 1.8, panes=(2, 4), head="lintel", surround=True)
    for side in ("+y", "-y", "-x"):
        w = ws[side]
        n = 3 if side != "-x" else 6
        for i in range(n):
            s_ = w.L * (i + 0.5) / n
            for z0, hh in ((1.5, 2.1), (4.7, 2.2), (8.3, 1.8)):
                TW.window(w, s_, z0, 1.05, hh, panes=(2, 4), head="lintel", surround=True)
    z = TW.roof(g, x0, x1, y0, y1, ze, 34, axis="y", ends=("hip", "hip"), over=0.5, slot="tw_slate", gable_slot="tw_ashlar", rng=rng, edge_slot="tw_dressing",
                edge_col=1.0, dormers=[(-5.0, -1, 1.3), (5.0, -1, 1.3)], dormer_slot="tw_ashlar")
    for yy in (-6.0, 6.0):
        TW.chimney(g, (x0 + x1) / 2, yy, ze + 0.5, z.ridge + 0.9, w=0.7, d=1.2, slot="tw_ashlar", pots=2, pot_axis="y")
    # the tower: from the ground at the front's centre, stepping forward
    tw, tx0, tx1 = 1.75, x1 - 1.6, x1 + 0.9
    ty0, ty1 = -tw, tw
    top = ze + 6.0
    tws = TW.walls(g, tx0, tx1, ty0, ty1, 0, top, "tw_ashlar")
    TW.bands(tws, ("+x", "+y", "-y"), 0, 1.0, "tw_stone", d=0.1)
    for zb in (4.0, 7.6, ze - 0.55):
        TW.bands(tws, ("+x", "+y", "-y"), zb, zb + 0.22, "tw_dressing", d=0.1)
    for w in tws.values():
        TW.quoins(w, 1.0, top, at_end=True, slot="tw_dressing")
    tf = tws["+x"]
    TW.door(tf, tf.L / 2, dw=1.6, dh=3.0, z0=1.0, fan=True, hood=None, step=False)
    TW.window(tf, tf.L / 2, 4.8, 1.2, 2.3, panes=(2, 4), head="arch", surround=True)
    TW.window(tf, tf.L / 2, 8.4, 1.0, 1.9, panes=(2, 4), head="arch", surround=True)
    for i in range(5):                                                                        # the steps
        tf.rect(-0.9, 0.2 * i, tf.L + 0.9, 0.2 * i + 0.2, 0.0, 1.5 - 0.28 * i, "tw_dressing", col=tone(rng, 0.03))
    for s_ in (-0.35, tf.L + 0.35):                                                           # porch columns and entablature
        c = tf.p(s_, 1.0, 1.05)
        g.lathe([(0.25, 1.0), (0.18, 1.3), (0.17, 3.7), (0.24, 3.9)], "tw_dressing", axis="z", center=(c[0], c[1], 0), n=12, cap0=False, cap1=False)
    tf.rect(-0.6, 3.9, tf.L + 0.6, 4.35, 0.0, 1.35, "tw_dressing")
    # the belfry stage: arched openings on all four sides, then the clock stage
    bz0, bz1 = top, top + 3.2
    for side, w in tws.items():
        pass
    bw = TW.walls(g, tx0 + 0.2, tx1 - 0.2, ty0 + 0.2, ty1 - 0.2, bz0, bz1, "tw_ashlar")
    for w in bw.values():
        for s_ in (w.L * 0.3, w.L * 0.7):
            w.rect(s_ - 0.38, bz0 + 0.5, s_ + 0.38, bz1 - 0.7, 0.0, 0.03, "wk_dark")
            w.slab([(s_ - 0.38, bz1 - 0.7), (s_ + 0.38, bz1 - 0.7), (s_, bz1 - 0.32)], 0.0, 0.03, "wk_dark")
        TW.quoins(w, bz0, bz1, at_end=True, slot="tw_dressing")
    box(g, tx0 + 0.05, ty0 + 0.05, bz1, tx1 - 0.05, ty1 - 0.05, bz1 + 0.3, "tw_dressing")
    cz0, cz1 = bz1 + 0.3, bz1 + 2.8
    box(g, tx0 + 0.25, ty0 + 0.25, cz0, tx1 - 0.25, ty1 - 0.25, cz1, "tw_ashlar")
    box(g, tx0 + 0.1, ty0 + 0.1, cz1, tx1 - 0.1, ty1 - 0.1, cz1 + 0.28, "tw_dressing")
    tcx, tcy = (tx0 + tx1) / 2, 0.0
    hwt = (tx1 - tx0) / 2 - 0.25
    for nvec in (np.array([1.0, 0, 0]), np.array([0, 1.0, 0]), np.array([0, -1.0, 0])):
        c = np.array([tcx, tcy, (cz0 + cz1) / 2]) + nvec * (hwt + 0.01)
        TW.disc(g, c, nvec, 0.85, "tw_clock")
        TW.disc(g, c + nvec * 0.02, nvec, 0.92, "tw_gold", ring=0.08)
        TW.hand(g, c + nvec * 0.04, nvec, 0.6, 0.62)
        TW.hand(g, c + nvec * 0.04, nvec, 3.4, 0.45)
    # the spire: slate, with lucarnes, a gilded finial and a vane
    sz0 = cz1 + 0.28
    g.lathe([(hwt + 0.35, sz0), (hwt + 0.35, sz0 + 0.2), (0.12, sz0 + 6.0), (0.04, sz0 + 6.4)], "tw_slate", axis="z", center=(tcx, tcy, 0), n=4, cap0=True,
            cap1=False, smooth=False)
    TW.ico(g, (tcx, tcy, sz0 + 6.55), 0.18, "tw_gold")
    cyl(g, (tcx, tcy, sz0 + 6.4), (tcx, tcy, sz0 + 7.4), 0.03, "tw_iron", n=4)
    box(g, tcx - 0.03, tcy - 0.4, sz0 + 7.05, tcx + 0.03, tcy + 0.4, sz0 + 7.2, "tw_gold")
    # the forecourt
    TW.ground_slab(g, x1, -7.9, 7.95, 7.9, 0.06, "tw_flags")
    for yy in (-3.6, 3.6):
        TW.street_lamp(g, 7.2, yy, h=3.8)
    for yy in (-6.6, 6.6):
        TW.tub_tree(g, 7.0, yy, rng)
    TW.ground_slab(g, -7.6, -7.6, x0, 7.6, 0.04, "tw_path")
    TW.hedge(g, (-7.7, -7.6), (-7.7, 7.6), rng=rng, h=1.4)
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
    # the centre steps forward under a shaped gable of its own, with a balcony over the porch and a stone panel
    cx0, cx1, cy0, cy1 = x1, x1 + 0.7, -2.3, 2.3
    cw = TW.walls(g, cx0, cx1, cy0, cy1, 0, ze, BRICK, skip=("-x",))
    TW.bands(cw, ("+x", "+y", "-y"), 0, 0.55, "tw_dressing", d=0.04)
    for zb in (3.4, 6.6):
        TW.bands(cw, ("+x", "+y", "-y"), zb, zb + 0.16, "tw_dressing", d=0.05)
    cf = cw["+x"]
    TW.quoins(cf, 0.55, ze, at_end=True)
    TW.door(cf, cf.L / 2, dw=1.5, dh=2.6, fan=True, hood="portico")
    TW.quoins(cf, 0.55, ze, at_end=False)
    for z0 in (4.0, 7.2):
        TW.window(cf, cf.L / 2, z0, 1.4, 1.8 if z0 < 6 else 1.6, panes=(3, 4), head="lintel", surround=True)
    pk = 1.0
    gz = ze + cf.L / 2 * pk
    cf.slab([(-0.1, ze), (cf.L + 0.1, ze), (cf.L + 0.1, ze + 0.6), (cf.L / 2 + 0.6, gz - 0.2), (cf.L / 2 + 0.6, gz + 0.3), (cf.L / 2 - 0.6, gz + 0.3),
             (cf.L / 2 - 0.6, gz - 0.2), (-0.1, ze + 0.6)], 0, 0.3, BRICK)
    cf.rect(cf.L / 2 - 0.75, gz + 0.3, cf.L / 2 + 0.75, gz + 0.45, 0.0, 0.36, "tw_dressing")
    TW.window(cf, cf.L / 2, ze + 0.5, 0.9, 1.2, panes=(2, 2), head="arch")
    for sg in (-1, 1):
        TW.opoly(g, [cf.p(cf.L / 2 + sg * (cf.L / 2 + 0.1), ze + 0.6, 0.3), cf.p(cf.L / 2 + sg * 0.6, gz - 0.2, 0.3), cf.p(cf.L / 2 + sg * 0.6, gz - 0.2, -2.0),
                     cf.p(cf.L / 2 + sg * (cf.L / 2 + 0.1), ze + 0.6, -2.0)], "tw_slate", UP + cf.u * sg * 0.5)
    cf.rect(cf.L / 2 - 1.6, 3.45, cf.L / 2 + 1.6, 3.6, 0.0, 1.3, "tw_dressing")                 # the balcony over the porch
    for sv in np.linspace(cf.L / 2 - 1.5, cf.L / 2 + 1.5, 11):
        cf.rect(sv - 0.03, 3.6, sv + 0.03, 4.4, 1.2, 1.26, "tw_iron")
    cf.rect(cf.L / 2 - 1.6, 4.4, cf.L / 2 + 1.6, 4.46, 1.18, 1.28, "tw_iron")
    for s_ in (cf.L / 2 - 1.8, cf.L / 2 + 1.8):
        TW.street_lamp(g, cf.p(s_, 0, 1.6)[0], cf.p(s_, 0, 1.6)[1], h=3.0)
    dorm = [(-5.0, -1, 1.4), (5.0, -1, 1.4)]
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
         "house_villa2_a": villa2_a, "house_market_hall": market_hall, "house_hotel": hotel, "house_townhall2": townhall2,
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
    """Streets of the second age as the game builds them: blocks side by side on both sides of a road, the first age's
    houses at the far end for the family; at the game camera's 12 tiles and closer."""
    import bpy
    import review as R
    C.clear_scene()
    R.ground(-5, -5, 10, 10, lambda px, py: 0)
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
    south = ["house_terrace2_a", "house_shop2_a", "house_terrace2_b", "house_shop2_b", "house_terrace2_a", "house_villa2_a"]
    north = ["house_shop2_b", "house_terrace2_b", "house_townhall2", "house_market_hall", "house_hotel", "site2_large"]
    for i, n in enumerate(south):
        put(n, (i - 2.5) * 16.0, -8.0 - 8.0, math.pi / 2)
    for i, n in enumerate(north):
        put(n, (i - 2.5) * 16.0, 8.0 + 8.0, -math.pi / 2)
    road = C.Geo()
    road.poly([(-56.0, -8.0, 0.03), (56.0, -8.0, 0.03), (56.0, 8.0, 0.03), (-56.0, 8.0, 0.03)], "tw_setts")
    road.to_object("road")
    C.review_world(sun_el=34.0, sun_az=140.0)
    out = os.path.join(C.OUT, "age2")
    for name, tgt, w, yaw in (("street_12", (0.0, 0.0, 4.0), 12 * 16.0, -30.0), ("street_5", (-8.0, 0.0, 5.0), 5 * 16.0, -30.0),
                              ("street_5b", (8.0, 0.0, 5.0), 5 * 16.0, 150.0), ("street_40", (0.0, 0.0, 0.0), 40 * 16.0, -45.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=48, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
