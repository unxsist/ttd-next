"""The third age's houses (step 4a, the notes of step 4a-third-age sections 9 and 15; contract in the notes of step 4a):
houses of about 1950 built from the town kit (town.py): pale render in cream and light grey, brown and grey tile on low
roofs, wide windows with slim frames, flat-roofed shops with long display windows and plain awnings, a block of flats of
four storeys with narrow balconies on a lawn. Never plain boxes: each block has porches, canopies, chimneys, gardens,
sheds, a garage, washing lines, and two of a kind differ inside themselves.

Pivot and frame as every house: the tile's centre on the ground, the front towards +X (the road), inside 16 x 16 m.
Usage: bl.sh <label> art/blender/tiles/houses3.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402

C.PALETTE.update({
    "tw_render3": ((0.86, 0.82, 0.71), 0.92, 0.0),     # cream render of about 1950
    "tw_render3g": ((0.76, 0.77, 0.75), 0.92, 0.0),    # light grey render
    "tw_tile3": ((0.46, 0.33, 0.27), 0.85, 0.0),       # brown concrete tile
    "tw_tile3g": ((0.42, 0.43, 0.44), 0.85, 0.0),      # grey tile
    "tw_roof3p": ((0.70, 0.70, 0.68), 0.85, 0.0),      # the flats' shallow pale grey roof
    "tw_roof3q": ((0.64, 0.63, 0.60), 0.85, 0.0),      # and a warmer pale grey
    "tw_frame3": ((0.90, 0.90, 0.87), 0.6, 0.0),       # white-painted slim window frames, canopies
    "tw_door3": ((0.38, 0.52, 0.56), 0.5, 0.0),        # front doors in a 1950s teal
    "tw_door3b": ((0.62, 0.30, 0.22), 0.5, 0.0),       # and a dusty red
    "tw_concrete3": ((0.74, 0.72, 0.68), 0.92, 0.0),   # concrete floors, balconies, the flats' frame
    "tw_lawn3": ((0.36, 0.48, 0.22), 0.95, 0.0),       # mown lawn (darker than kit green: never lime)
    "aw_blue3": ((0.33, 0.46, 0.56), 0.85, 0.0),       # plain awnings: blue, rust, olive
    "aw_rust3": ((0.62, 0.35, 0.24), 0.85, 0.0),
    "aw_olive3": ((0.48, 0.50, 0.32), 0.85, 0.0),
    "tw_brick3": ((0.55, 0.36, 0.28), 0.9, 0.0),       # a brick plinth and the garage
})
FRONT = TW.FRONT
box, bar, cyl = TW.box, TW.bar, TW.cyl
UP = np.array([0.0, 0.0, 1.0])


def wide_window(w, s, z0, ww, hh, panes=3, sill=True):
    """A wide window of about 1950: one large pane with a slim white frame, a fanlight strip on top, a concrete sill."""
    s0, s1 = s - ww / 2, s + ww / 2
    w.face(s0, z0, s1, z0 + hh, "tw_glass", d=0.015)
    w.rect(s0 - 0.06, z0 - 0.04, s1 + 0.06, z0, 0.0, 0.05, "tw_frame3")
    w.rect(s0 - 0.06, z0 + hh, s1 + 0.06, z0 + hh + 0.05, 0.0, 0.05, "tw_frame3")
    for k in range(panes + 1):
        sk = s0 + (s1 - s0) * k / panes
        w.rect(sk - 0.03, z0, sk + 0.03, z0 + hh, 0.0, 0.04, "tw_frame3")
    w.rect(s0, z0 + hh * 0.78, s1, z0 + hh * 0.78 + 0.04, 0.0, 0.04, "tw_frame3")
    if sill:
        w.rect(s0 - 0.1, z0 - 0.12, s1 + 0.1, z0 - 0.04, 0.0, 0.14, "tw_concrete3")


def door3(w, s, z0=0.0, slot="tw_door3", canopy=True):
    """A flush door with a glazed strip, a white frame, a step, a thin flat concrete canopy on brackets."""
    w.rect(s - 0.48, z0, s + 0.48, z0 + 2.15, 0.0, 0.02, "tw_frame3")
    w.rect(s - 0.42, z0, s + 0.42, z0 + 2.1, 0.0, 0.04, slot)
    w.rect(s + 0.08, z0 + 0.6, s + 0.2, z0 + 1.8, 0.04, 0.05, "tw_glass")
    w.rect(s - 0.6, z0 - 0.15, s + 0.6, z0, 0.0, 0.45, "tw_concrete3")
    if canopy:
        w.rect(s - 0.85, z0 + 2.3, s + 0.85, z0 + 2.4, 0.0, 0.85, "tw_frame3")


def garden_front(g, rng, x1, y0, y1, doors):
    """A front garden: a lawn, a low hedge along the road with gaps for paths, paths to the doors, a flower border."""
    box(g, x1 + 0.1, y0 + 0.1, 0.0, 7.6, y1 - 0.1, 0.04, "tw_lawn3", col=TW.tone(rng, 0.04))
    gaps = []
    for yd in doors:
        TW.path(g, x1 + 0.3, yd - 0.5, 7.95, yd + 0.5, "tw_flags")
        gaps.append((yd - y0 - 0.6, yd - y0 + 0.6))
    TW.hedge(g, (7.6, y0 + 0.3), (7.6, y1 - 0.3), h=0.75, w=0.5, rng=rng)
    for yd in doors:
        box(g, 7.3, yd - 0.55, 0.0, 7.9, yd + 0.55, 0.05, "tw_flags")
    TW.flower_border(g, x1 + 0.9, y0 + 0.8, x1 + 1.3, y0 + 3.0, rng)
    TW.flower_border(g, x1 + 0.9, y1 - 3.0, x1 + 1.3, y1 - 0.8, rng)


def backs(g, rng, x0, y0, y1, n, sheds=True, wall="tw_brick3"):
    """Back gardens: lawn, a fence between the plots, a shed, washing, a vegetable bed; a hedge at the end."""
    box(g, -7.7, y0 + 0.1, 0.0, x0 - 0.1, y1 - 0.1, 0.035, "tw_lawn3", col=TW.tone(rng, 0.05))
    w = (y1 - y0) / n
    for k in range(1, n):
        TW.paling(g, (-7.6, y0 + k * w), (x0 - 0.2, y0 + k * w), h=1.2)
    for k in range(n):
        a = y0 + k * w
        if sheds and k % 2 == 0:
            TW.shed(g, -7.4, a + 0.4, -5.8, a + 1.9, 2.1, door_side="+x", wall="tw_board", roof_slot="tw_lead", slope_to="-x")
        else:
            TW.veg_bed(g, -7.2, a + 0.5, -4.6, a + w - 0.5, rng)
        if k % 2 == 1:
            TW.washing(g, (-5.2, a + w * 0.3), (x0 - 1.0, a + w * 0.7), rng)
    TW.hedge(g, (-7.4, y0 + 0.3), (-7.4, y1 - 0.3), h=1.4, w=0.6, rng=rng)


# ------------------------------------------------------------------ the semi-detached pair

def semi(variant=0):
    """A pair of semi-detached houses of about 1950: two storeys of cream render on a brick plinth under a low hipped
    tile roof, wide windows, a door each under a flat canopy at the outer ends, a shared chimney, a garage at one end,
    front gardens behind a low hedge, back gardens with sheds."""
    g = C.Geo()
    rng = np.random.default_rng(301 + variant)
    render = "tw_render3" if variant == 0 else "tw_render3g"
    roof = "tw_tile3" if variant == 0 else "tw_tile3g"
    x0, x1, y0, y1, ze = -2.2, FRONT - 0.5, -5.6, 5.6, 5.8
    ws = TW.walls(g, x0, x1, y0, y1, 0.0, ze, render)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 0.0, 0.6, "tw_brick3", d=0.03)
    f = ws["+x"]
    L = f.L
    for sd, sw in ((0.9, 3.4), (L - 0.9, L - 3.4)):
        door3(f, sd, slot="tw_door3" if sd < 2 else "tw_door3b")
        wide_window(f, sw, 0.95, 2.3, 1.45, panes=3)
        wide_window(f, sw, 3.65, 2.1, 1.25, panes=3)
        wide_window(f, sd + (0.35 if sd < 2 else -0.35), 3.75, 0.8, 1.0, panes=1)
    for side in ("+y", "-y"):
        w = ws[side]
        wide_window(w, w.L * 0.65, 3.65, 1.2, 1.1, panes=2)
    b = ws["-x"]
    for s in (2.0, 4.0, L - 4.0, L - 2.0):
        wide_window(b, s, 1.0, 1.3, 1.25, panes=2)
        wide_window(b, s, 3.7, 1.1, 1.1, panes=2)
    z = TW.roof(g, x0, x1, y0, y1, ze, 26, axis="y", ends=("hip", "hip"), over=0.5, og=0.45, slot=roof, ridge="tw_ridge", rng=rng)
    TW.chimney(g, (x0 + x1) / 2 - 0.4, 0.0, ze - 0.5, z.ridge + 0.9, w=0.6, d=1.0, pots=2, pot_axis="y", slot="tw_brick3", rng=rng)
    # a garage at the +Y end with a flat roof and a pale up-and-over door, a drive
    gx0, gx1, gy0, gy1 = -1.0, FRONT - 1.2, y1, 7.8
    gw = TW.walls(g, gx0, gx1, gy0, gy1, 0.0, 2.6, "tw_brick3", skip=("-y",))
    gw["+x"].rect(0.3, 0.0, gw["+x"].L - 0.3, 2.1, 0.0, 0.04, "tw_frame3")
    box(g, gx0 - 0.15, gy0, 2.6, gx1 + 0.2, gy1 + 0.15, 2.75, "tw_concrete3")
    box(g, gx1, gy0 + 0.1, 0.0, 7.95, gy1 - 0.1, 0.05, "tw_concrete3")
    garden_front(g, rng, x1, -7.9, gy0 - 0.1, [y0 + 0.9, y1 - 0.9])
    backs(g, rng, x0, -7.9, 5.4, 2)
    if variant == 0:
        TW.fruit_tree(g, -5.0, 3.6, 1.0, rng, blossom=True)
    return g


# ------------------------------------------------------------------ the row of four

def row():
    """A short row of four rendered houses of about 1950 under one long low tile roof, the middle two stepped back a
    little, each with a wide window, a flat-canopied door, an upper window; render in cream and grey by house; a chimney
    on every party wall, front gardens, back plots."""
    g = C.Geo()
    rng = np.random.default_rng(311)
    ze = 5.6
    y = -7.4
    hw = 14.8 / 4
    for k in range(4):
        ya, yb = y + k * hw, y + (k + 1) * hw
        setback = 0.0 if k in (0, 3) else -0.6
        x0, x1 = -1.8 + setback, FRONT - 0.6 + setback
        ws = TW.walls(g, x0, x1, ya, yb, 0.0, ze, "tw_render3" if k % 2 == 0 else "tw_render3g", skip=() if k in (0, 3) else ())
        TW.bands(ws, ("+x", "-x"), 0.0, 0.55, "tw_brick3", d=0.03)
        f = ws["+x"]
        mirror = k % 2 == 1
        sd = f.L - 0.8 if not mirror else 0.8
        sw = f.L * 0.38 if not mirror else f.L * 0.62
        door3(f, sd, slot="tw_door3" if k % 2 else "tw_door3b")
        wide_window(f, sw, 0.95, 1.9, 1.4, panes=3)
        wide_window(f, sw, 3.55, 1.8, 1.2, panes=3)
        wide_window(f, sd, 3.65, 0.7, 1.0, panes=1)
        b = ws["-x"]
        wide_window(b, b.L * 0.5, 1.0, 1.3, 1.2, panes=2)
        wide_window(b, b.L * 0.5, 3.6, 1.2, 1.1, panes=2)
        TW.roof(g, x0, x1, ya, yb, ze, 24, axis="y", ends=("hip" if k == 0 else "flush", "hip" if k == 3 else "flush"), over=0.45, og=0.0, slot="tw_tile3",
                ridge="tw_ridge", gable_slot="tw_render3", rng=rng)
        if k > 0:
            TW.chimney(g, (x0 + x1) / 2 - 0.3, ya, ze - 0.4, ze + 3.0, w=0.5, d=0.8, pots=2, pot_axis="y", slot="tw_brick3", rng=rng)
    garden_front(g, rng, FRONT - 0.6, -7.9, 7.9, [-7.4 + hw * k + (hw - 0.8 if k % 2 == 0 else 0.8) for k in range(4)])
    backs(g, rng, -2.4, -7.9, 7.9, 4)
    return g


# ------------------------------------------------------------------ the block of flats

def flats(variant=0):
    """A block of flats of about 1950: four storeys of pale render on a concrete frame, a shallow hipped roof, long
    windows in rows, narrow balconies with white rails in a stack on the front, a stair tower with a tall window strip,
    an entrance canopy; on a lawn with a path, washing poles and a few young trees at the back."""
    g = C.Geo()
    rng = np.random.default_rng(321 + variant)
    render = "tw_render3g" if variant == 0 else "tw_render3"
    x0, x1, y0, y1 = -3.6, FRONT - 1.0, -7.2, 7.2
    fh, floors = 2.85, 4
    ze = fh * floors + 0.5
    box(g, -7.95, -7.95, 0.0, 7.95, 7.95, 0.035, "tw_lawn3", col=(1.0, 1.0, 1.0))
    ws = TW.walls(g, x0, x1, y0, y1, 0.0, ze, render)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 0.0, 0.6, "tw_concrete3", d=0.04)
    for k in range(1, floors):                                  # floor bands of exposed concrete
        TW.bands(ws, ("+x", "-x", "+y", "-y"), 0.5 + k * fh - 0.1, 0.5 + k * fh + 0.08, "tw_concrete3", d=0.04)
    f = ws["+x"]
    L = f.L
    for k in range(floors):
        z0 = 0.5 + k * fh + 0.75
        for s in (1.6, 4.4, L - 4.4, L - 1.6):
            wide_window(f, s, z0, 2.0, 1.45, panes=3)
        if k > 0:                                               # second pass: a long balcony band along the whole front
            zb = 0.5 + k * fh
            b0, b1 = 0.5, L - 0.5
            f.rect(b0, zb - 0.14, b1, zb, 0.0, 1.25, "tw_concrete3")                       # the slab
            f.rect(b0, zb, b1, zb + 0.85, 1.17, 1.23, "tw_frame3")                         # a solid pale parapet: a band from afar
            f.rect(b0, zb + 0.85, b1, zb + 0.92, 0.0, 1.27, "tw_concrete3")                # its coping
            for sv in (b0, L / 2, b1):                                                     # the dividing walls
                f.rect(sv - 0.06, zb, sv + 0.06, zb + 0.85, 0.0, 1.23, "tw_concrete3")
            for s in (L / 2 - 2.3, L / 2 + 2.3):                   # the balcony doors
                f.rect(s - 0.5, zb + 0.05, s + 0.5, zb + 2.2, 0.0, 0.02, "tw_glass")
                f.rect(s - 0.56, zb + 2.2, s + 0.56, zb + 2.26, 0.0, 0.05, "tw_frame3")
        else:
            door3(f, L / 2, canopy=False)
            f.rect(L / 2 - 1.6, 2.5, L / 2 + 1.6, 2.62, 0.0, 1.5, "tw_frame3")           # the entrance canopy
            for s in (L / 2 - 1.5, L / 2 + 1.5):
                bar(g, f.p(s, 0.0, 1.4), f.p(s, 2.5, 1.4), 0.07, 0.07, "tw_frame3")
            for s in (L / 2 - 2.6, L / 2 + 2.6):
                wide_window(f, s, 0.95, 1.4, 1.4, panes=2)
    for side in ("+y", "-y"):
        w = ws[side]
        for k in range(floors):
            wide_window(w, w.L * 0.35, 0.5 + k * fh + 0.75, 1.3, 1.3, panes=2)
            wide_window(w, w.L * 0.75, 0.5 + k * fh + 0.75, 1.0, 1.3, panes=1)
    b = ws["-x"]
    for k in range(floors):
        for s in (1.8, 4.4, b.L - 4.4, b.L - 1.8):
            wide_window(b, s, 0.5 + k * fh + 0.8, 1.4, 1.3, panes=2)
    # the stair tower at the back, its tall glazing strip
    tx0, tx1, ty0, ty1 = x0 - 2.2, x0, -1.4, 1.4
    tws = TW.walls(g, tx0, tx1, ty0, ty1, 0.0, ze + 0.8, render, skip=("+x",))
    tws["-x"].face(0.6, 1.0, tws["-x"].L - 0.6, ze - 0.4, "tw_glass", d=0.02)
    for z in np.arange(1.0, ze - 0.3, fh / 2):
        tws["-x"].rect(0.5, z, tws["-x"].L - 0.5, z + 0.06, 0.0, 0.04, "tw_frame3")
    box(g, tx0 - 0.2, ty0 - 0.2, ze + 0.8, tx1 + 0.1, ty1 + 0.2, ze + 0.95, "tw_concrete3")
    # second pass: a shallow pale grey roof (never the semis' orange tile: a city's edge must read "flats" from above)
    z = TW.roof(g, x0, x1, y0, y1, ze, 9, axis="y", ends=("hip", "hip"), over=0.7, og=0.5, slot="tw_roof3p" if variant == 0 else "tw_roof3q",
                ridge="tw_concrete3", rng=rng)
    for yy in (-4.0, 4.0):
        TW.chimney(g, (x0 + x1) / 2, yy, ze - 0.5, z.ridge + 1.0, w=0.7, d=1.4, pots=4, pot_axis="y", slot="tw_brick3", rng=rng)
    # the grounds: a path to the door, a low wall at the road, washing poles, young trees, a bench
    TW.path(g, x1 + 0.2, -0.8, 7.95, 0.8, "tw_flags")
    TW.low_wall(g, (7.7, -7.9), (7.7, 7.9), h=0.5, t=0.25, slot="tw_brick3", coping="tw_concrete3", gaps=((7.1, 8.9),))
    for (tx, ty) in ((6.4, -5.8), (6.4, 5.8), (-6.8, -6.0), (-6.8, 6.2)):
        TW.fruit_tree(g, tx, ty, 0.75, rng, blossom=False, apples=False)
    for yy in (-5.0, 5.0):
        for xx in (-7.0, -6.2):
            box(g, xx - 0.04, yy - 0.04, 0.0, xx + 0.04, yy + 0.04, 2.0, "tw_frame3")
        TW.washing(g, (-7.0, yy), (-6.2, yy + 2.0), rng)
    TW.bench(g, 6.6, -2.4, -math.pi / 2)
    return g


# ------------------------------------------------------------------ the shops

def shops():
    """A row of flat-roofed shops of about 1950 under a storey of flats: three shops with long display windows on slim
    frames, plain awnings in blue, rust and olive, a fascia band over each, the flats above in cream render with wide
    windows and a thin flat roof with a parapet; a wide pavement, a bicycle stand, a pillar of advertisements."""
    g = C.Geo()
    rng = np.random.default_rng(331)
    x0, x1, y0, y1 = -2.6, FRONT, -7.6, 7.6
    gh, ze = 3.5, 6.4
    ws = TW.walls(g, x0, x1, y0, y1, 0.0, ze, "tw_render3")
    f = ws["+x"]
    L = f.L
    uw = L / 3
    for u, aw in enumerate(("aw_blue3", "aw_rust3", "aw_olive3")):
        s0, s1 = u * uw + 0.2, (u + 1) * uw - 0.2
        f.rect(s0, 0.0, s1, 0.45, 0.0, 0.08, "tw_concrete3")                  # stallriser
        f.face(s0 + 0.1, 0.45, s1 - 0.1, gh - 0.6, "tw_glass_lit", d=0.03)
        for sk in np.linspace(s0 + 0.1, s1 - 0.1, 4):
            f.rect(sk - 0.03, 0.45, sk + 0.03, gh - 0.6, 0.03, 0.07, "tw_frame3")
        ds = s1 - 0.7 if u % 2 == 0 else s0 + 0.7
        f.rect(ds - 0.5, 0.0, ds + 0.5, 2.3, 0.03, 0.05, "tw_door3" if u != 1 else "tw_door3b")
        f.rect(s0 - 0.1, gh - 0.6, s1 + 0.1, gh, 0.0, 0.15, aw)                # the fascia in the awning's colour
        f.rect(s0 + 0.4, gh - 0.45, s1 - 0.4, gh - 0.15, 0.15, 0.17, "tw_frame3")
        za, zb, out = gh - 0.65, gh - 1.25, 1.7                                # a plain awning, one colour, a pale edge
        TW.opoly(g, [f.p(s0, za, 0.15), f.p(s1, za, 0.15), f.p(s1, zb, out), f.p(s0, zb, out)], aw, f.n + UP)
        TW.opoly(g, [f.p(s0, zb, out), f.p(s1, zb, out), f.p(s1, zb - 0.18, out), f.p(s0, zb - 0.18, out)], "tw_frame3", f.n)
        for s in (s0 + 0.2, (s0 + s1) / 2, s1 - 0.2):
            wide_window(f, s, gh + 0.75, 1.2, 1.35, panes=2)
    f.rect(-0.1, gh - 0.05, L + 0.1, gh + 0.08, 0.0, 0.3, "tw_concrete3")
    for (a0, b0, c0, d0) in ((x0 - 0.1, y0, x1 + 0.1, y0 + 0.25), (x0 - 0.1, y1 - 0.25, x1 + 0.1, y1), (x0 - 0.1, y0, x0 + 0.15, y1), (x1 - 0.15, y0, x1 + 0.1, y1)):
        box(g, a0, b0, ze, c0, d0, ze + 0.7, "tw_render3")                        # the parapet, a ring
        box(g, a0 - 0.05, b0 - 0.02, ze + 0.7, c0 + 0.05, d0 + 0.02, ze + 0.8, "tw_concrete3")
    box(g, x0 + 0.15, y0 + 0.25, ze - 0.05, x1 - 0.15, y1 - 0.25, ze + 0.12, "tw_tile3g", col=(0.8, 0.8, 0.8))   # the flat roof, felted grey
    for yy in (-5.0, -1.0, 3.0):                                                   # roof lights and a water tank
        box(g, -0.6, yy - 0.6, ze + 0.12, 0.6, yy + 0.6, ze + 0.45, "tw_frame3")
        box(g, -0.5, yy - 0.5, ze + 0.45, 0.5, yy + 0.5, ze + 0.5, "tw_glass")
    box(g, 2.4, 4.6, ze + 0.12, 3.8, 6.6, ze + 1.3, "tw_concrete3")
    for (cx, cy) in ((-1.2, -4.0), (-1.2, 4.0)):
        TW.chimney(g, cx, cy, ze, ze + 2.0, w=0.6, d=0.9, pots=2, pot_axis="y", slot="tw_brick3", rng=rng)
    b = ws["-x"]
    for s in (2.0, 5.5, 8.0, 10.5, 14.0):
        wide_window(b, s, gh + 0.8, 1.1, 1.2, panes=2)
    # behind: a yard with crates and a van's bay
    TW.ground_slab(g, -7.7, -7.7, x0, 7.7, 0.04, "tw_setts")
    TW.low_wall(g, (-7.8, -7.9), (-7.8, 7.9), h=1.8, t=0.25, slot="tw_brick3", coping="tw_concrete3")
    for i, (cx, cy) in enumerate(((-5.5, 2.0), (-5.0, 3.2), (-4.2, 2.4), (-5.6, -3.0))):
        box(g, cx - 0.4, cy - 0.35, 0.04, cx + 0.4, cy + 0.35, 0.65, "tw_wood", col=TW.tone(rng, 0.1))
    # the pavement, a bicycle stand, an advertising pillar, a lamp
    TW.ground_slab(g, x1, -7.95, 7.95, 7.95, 0.06, "tw_flags")
    for k in range(4):
        yy = -6.8 + k * 0.6
        bar(g, (7.1, yy, 0.06), (7.1, yy, 0.6), 0.03, 0.4, "tw_iron")
    g.cylinder((7.3, 5.6, 0.06), (7.3, 5.6, 2.6), 0.45, "tw_frame3", n=14)
    g.lathe([(0.52, 2.6), (0.52, 2.75), (0.0, 3.0)], "aw_rust3", axis="z", center=(7.3, 5.6, 0), n=14, cap0=True, cap1=False)
    for k in range(3):
        g.cylinder((7.3, 5.6, 0.6 + k * 0.6), (7.3, 5.6, 0.95 + k * 0.6), 0.455, ("aw_blue3", "aw_olive3", "aw_rust3")[k], n=14, caps=False)
    TW.street_lamp(g, 7.6, 0.0, h=4.2)
    return g


PARTS = {"house_semi3_a": lambda: semi(0), "house_semi3_b": lambda: semi(1), "house_row3_a": row, "house_flats3_a": lambda: flats(0),
         "house_flats3_b": lambda: flats(1), "house_shop3_a": shops}


def export_all(only=None):
    for name, fn in PARTS.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        TW.CHIMNEYS.clear()
        g = fn()
        meta = {"origin": "the tile's centre on the ground; front (door, shopfront) towards +X (the road)", "age": 3}
        if TW.CHIMNEYS:
            meta["chimneys"] = list(TW.CHIMNEYS)
        C.export_asset(g.to_object(name), name, meta)


def review():
    import bpy
    import review as R
    C.clear_scene()
    R.ground(-4, -4, 8, 8, lambda px, py: 0)
    cache = {}

    def put(name, x, y, yaw):
        if name not in cache:
            ob = PARTS[name]().to_object("_" + name)
            ob.hide_render = True
            cache[name] = ob.data
        o = bpy.data.objects.new(name, cache[name])
        o.location = (x, y, 0.0)
        o.rotation_euler = (0, 0, yaw)
        bpy.context.scene.collection.objects.link(o)
    for i, n in enumerate(("house_semi3_a", "house_row3_a", "house_shop3_a", "house_flats3_a", "house_semi3_b", "house_flats3_b")):
        put(n, (i - 2.5) * 16.0, -16.0, math.pi / 2)
    road = C.Geo()
    road.poly([(-56.0, -8.0, 0.03), (56.0, -8.0, 0.03), (56.0, 8.0, 0.03), (-56.0, 8.0, 0.03)], "tw_setts")
    road.to_object("road")
    C.review_world(sun_el=34.0, sun_az=140.0)
    out = os.path.join(C.OUT, "age3")
    for name, tgt, w, yaw in (("houses3_12", (0.0, -10.0, 4.0), 12 * 16.0, -30.0), ("houses3_5", (-16.0, -12.0, 5.0), 5 * 16.0, -30.0),
                              ("houses3_5b", (16.0, -12.0, 5.0), 5 * 16.0, -30.0), ("houses3_back", (0.0, -16.0, 5.0), 7 * 16.0, 160.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=40, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
