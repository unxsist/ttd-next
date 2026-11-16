"""Square houses for the later periods and a taller 1890 terrace (world asked for them, 15 November: districts repeated one
building; after 1918 there was no 1x1 house and no detached 2x2 house). All on the village house builder (house.build_house),
so doors, joinery, render and panels repaint per instance (docs/art/town-colour.md).

    house_1890_terrace_f    1x2  the tall terrace of the better street (lofty floors, tall sashes), deep red brick, dark slate
    house_1930_detached_a   2x2  a 1930s detached house: hipped red tile, two-storey bays, pebbledash over brick, garage, sunray gate
    house_1950_prefab_a     1x1  a post-war prefab bungalow: pale panels, a shallow roof, a picket fence and a vegetable patch
    house_1975_detached_a   2x2  a 1970s detached house: buff brick, tile-hung upper floor, shallow concrete tile roof, picture window, garage
    house_2005_detached_a   1x1  a small 2000s detached house: brick and render, grey concrete tile, a parking bay
"""
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), os.path.join(HERE, "..", "village")):
    if p not in sys.path:
        sys.path.append(p)

import numpy as np  # noqa: E402

import eras  # noqa: E402
import house  # noqa: E402
import mats  # noqa: E402
import parts as pt  # noqa: E402
import roof as rf  # noqa: E402
import t2050 as T  # noqa: E402
import vg  # noqa: E402

Z = np.array([0.0, 0.0, 1.0])


def build_terrace_f(seed=1895):
    """1x2: the tall terrace of the better street, deep red brick, the dark slate."""
    out = eras.build_terrace_1890("a", seed=seed, wall="m_brick_red_deep", roof=("slate", "m_roof_slate_b"), tall=True)
    return out


def build_detached_1930(seed=1932):
    rng = random.Random(seed)
    yf = -3.6
    p = dict(age=0.25, w=9.6, d=7.6, x=-1.2, y_front=yf, floor=0.3, storeys=2, h_ground=2.75, h_upper=2.6, pitch=40.0, axis="x",
             hip=(1.0, 1.0), roof="clay", plot=(16.0, 16.0), party=False, wall="m_brick_red", wall_tint=(1.0, 0.95, 0.92),
             upper=("m_plaster", mats.srgb("#DAD5C9")), plinth=None, ground=("w", "d", "w"), upper_cols=("w", "w", "w"),
             win=dict(kind="casement", panes=(2, 3), w=1.5, h=1.35, head="arch", brick=mats.srgb("#8A4A36")), win_up=dict(w=1.3, h=1.15), sill_h=0.85,
             door=dict(col="green", panels=2, fanlight=0.0, hood="flat"), trim=mats.WHITE, flowerboxes=0.0, side_windows=1, gable_win=False, back=True,
             chimneys=(dict(pos="right", pots=2, w=0.7, d=0.55, rise=1.1),), garden=dict(kind=None), eave_oh=0.42, sag=0.015,
             roof_style=dict(mat="m_roof_clay_b"),
             bay=[dict(x=-2.6, w=2.6, d=0.75, cant=0.55, storeys=2, post=0.04, cornice=0.03, roof="tile", mat=("m_brick_red", (1.0, 0.95, 0.92)))],
             era="1930")
    P = []

    def extra(g, rng_, info):
        y0, y1 = info["y0"], info["y1"]
        # the garage at the side: rendered, a flat roof, painted doors (the garage group)
        gx0, gx1 = 3.9, 6.9
        g.box((gx0, y0 + 0.4, -0.1), (gx1, y1 - 1.0, 2.6), "m_plaster", vg.paint_ref("1930", "render"), bevel=True)
        gc = vg.paint_ref("1930", "garage")
        with g.paint("garage", base=gc, slots=("m_paint",)):
            for k in range(2):
                g.box((gx0 + 0.25 + k * 1.3, y0 + 0.36, 0.05), (gx0 + 1.45 + k * 1.3, y0 + 0.4, 2.15), "m_paint", gc)
        g.box((gx0 - 0.1, y0 + 0.3, 2.6), (gx1 + 0.1, y1 - 0.9, 2.72), "m_matte", (0.12, 0.12, 0.11))
        g.box((gx0, -7.45, -0.05), (gx1, y0 + 0.36, 0.03), "m_paving", (0.82, 0.8, 0.76), skip=("z0",))
        eras._front_garden(g, P, rng, ((-7.4, -2.0), (-1.0, 3.8)), None, (-1.5,), lawn=((-6.8, -2.2, -6.6, yf - 0.4), (-0.8, 3.6, -6.6, yf - 0.4)), roses=3, yf=yf)
        eras.washing_line(g, (-5.0, y1 + 1.2, 1.9), (2.0, y1 + 4.5, 1.9), rng, z=1.9)
        T.plant(g, P, "flowers_patch_a", (-5.5, y1 + 1.0, 0.0), rng, 0.7)

    p["extra"] = extra
    g, info = house.build_house(seed, **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_prefab_1950(seed=1948):
    rng = random.Random(seed)
    yf = -2.3
    p = dict(age=0.45, w=6.0, d=4.8, x=0.0, y_front=yf, floor=0.25, storeys=1, h_ground=2.45, knee=0.0, pitch=14.0, axis="x",
             roof="clay", plot=(7.0, 7.0), party=False, wall="m_plaster", wall_tint=(1.0, 1.0, 1.0), plinth=None,
             ground=("w", "d", "w"), win=dict(kind="casement", panes=(2, 1), w=1.4, h=1.1, head=None), sill_h=0.9, win_col=mats.srgb("#3E5A4A"),
             trim=mats.srgb("#D8D4CA"), door=dict(col="cream", panels=0, fanlight=0.0, hood="flat"), flowerboxes=0.0, side_windows=1, gable_win=False,
             back=True, verge="plain", verge_oh=0.2, eave_oh=0.25, sag=0.0, chimneys=(dict(pos="center", pots=1, w=0.45, d=0.45, rise=0.5),),
             garden=dict(kind="picket", col=mats.srgb("#D8D4CA")), roof_style=dict(mat="m_roof_clay_concrete_grey"), era="1965")
    P = []

    def extra(g, rng_, info):
        y1 = info["y1"]
        for k in range(3):        # the vegetable patch behind (beans and greens) and flowers by the door
            g.box((-2.8, y1 + 0.25 + k * 0.38, -0.05), (0.8, y1 + 0.45 + k * 0.38, 0.25), "m_planting", (0.62, 0.72, 0.45))
        T.plant(g, P, "flowers_patch_b", (1.6, yf - 0.55, 0.0), rng, 0.45)
        T.plant(g, P, "flowers_patch_a", (-2.2, yf - 0.55, 0.0), rng, 0.4)

    p["extra"] = extra
    g, info = house.build_house(seed, **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_detached_1975(seed=1976):
    rng = random.Random(seed)
    yf = -3.0
    p = dict(age=0.3, w=10.4, d=7.4, x=-1.0, y_front=yf, floor=0.2, storeys=2, h_ground=2.45, h_upper=2.4, pitch=24.0, axis="x",
             roof="clay", plot=(16.0, 16.0), party=False, wall="m_brick_wirecut", wall_tint=(1.0, 1.0, 1.0), upper=("m_plaster", vg.paint_ref("1965", "render")),
             plinth=None, ground=("w", "d", "w", "w"), upper_cols=("w", "w", "w"),
             win=dict(kind="fixed", panes=(3, 1), w=2.2, h=1.35, head=None), win_up=dict(w=1.6, h=1.1), sill_h=0.7, win_col=mats.srgb("#5A3A2A"),
             trim=mats.srgb("#D8D4CA"), door=dict(col="orange" if "orange" in mats.DOOR else "ochre", panels=0, fanlight=0.0, hood="flat"), flowerboxes=0.0,
             side_windows=1, gable_win=True, back=True, verge="plain", verge_oh=0.3, eave_oh=0.35, sag=0.0,
             chimneys=(dict(pos="left", pots=1, w=0.55, d=0.5, rise=0.6),), garden=dict(kind=None), roof_style=dict(mat="m_roof_clay_concrete"), era="1965")
    P = []

    def extra(g, rng_, info):
        y0, y1 = info["y0"], info["y1"]
        gx0, gx1 = 4.3, 7.2
        g.box((gx0, y0 + 0.2, -0.1), (gx1, y1 - 1.5, 2.5), "m_brick_wirecut", (1.0, 1.0, 1.0), bevel=True)
        g.box((gx0 - 0.1, y0 + 0.1, 2.5), (gx1 + 0.1, y1 - 1.4, 2.62), "m_matte", (0.1, 0.1, 0.1))
        gc = vg.paint_ref("1965", "garage")
        with g.paint("garage", base=gc, slots=("m_paint",)):          # the up-and-over door
            g.box((gx0 + 0.25, y0 + 0.15, 0.05), (gx1 - 0.25, y0 + 0.2, 2.1), "m_paint", gc)
        g.box((gx0, -7.45, -0.05), (gx1, y0 + 0.15, 0.03), "m_paving", (0.6, 0.6, 0.6), skip=("z0",))
        T.grid(g, -7.3, -7.3, gx0 - 0.3, y0 - 0.1, 0.03, "m_lawn", rng, cell=1.0, var=0.08, base=(0.95, 0.97, 0.9))      # the open-plan front lawn
        g.box((-1.8, -7.45, -0.05), (-0.8, y0, 0.04), "m_paving", (0.8, 0.78, 0.74), skip=("z0",))
        for k in range(4):
            T.plant(g, P, ("flowers_patch_a", "flowers_patch_b")[k % 2], (-6.4 + k * 1.2, y0 - 0.6, 0.0), rng, 0.55)
        eras.rotary_dryer(g, -3.0, y1 + 3.0, rng, r=1.1)

    p["extra"] = extra
    g, info = house.build_house(seed, **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_detached_2005(seed=2006):
    rng = random.Random(seed)
    yf = -1.8
    p = dict(age=0.12, w=5.6, d=5.0, x=0.0, y_front=yf, floor=0.25, storeys=2, h_ground=2.5, h_upper=2.45, pitch=35.0, axis="x",
             roof="clay", plot=(7.0, 7.0), party=False, wall="m_brick_red_stock", wall_tint=(1.0, 1.0, 1.0), upper=("m_plaster", vg.paint_ref("1995", "render")),
             plinth=None, ground=("w", "d"), upper_cols=("w", "w"),
             win=dict(kind="casement", panes=(1, 1), w=1.2, h=1.25, head=None), win_up=dict(w=1.1, h=1.15), sill_h=0.9, win_col=(0.86, 0.86, 0.84),
             trim=(0.86, 0.86, 0.84), door=dict(col="white" if "white" in mats.DOOR else "cream", panels=4, fanlight=0.0, hood=None), flowerboxes=0.0,
             side_windows=1, gable_win=True, back=True, verge="plain", verge_oh=0.2, eave_oh=0.25, sag=0.0, chimneys=(), garden=dict(kind=None),
             porch=dict(x=0.9, w=1.6, d=0.8, h=2.3), roof_style=dict(mat="m_roof_clay_concrete_grey"), era="1995")
    P = []

    def extra(g, rng_, info):
        y0 = info["y0"]
        g.box((1.6, -3.45, -0.05), (3.45, y0, 0.03), "m_paving", (0.6, 0.58, 0.56), skip=("z0",))      # the parking bay
        T.wheelie_bin(g, -3.0, y0 - 0.4, 0.0, rng, lid=mats.srgb("#3C5A3E"))
        T.plant(g, P, "flowers_patch_a", (-1.6, y0 - 0.7, 0.0), rng, 0.5)

    p["extra"] = extra
    g, info = house.build_house(seed, **p)
    return {"main": g, "plants": P, "age": p["age"]}


def solar_roof(g, x0, x1, y_eave, y_ridge, z_eave, pitch, rng, cover=0.75, flat=False, z_flat=0.0):
    """Solar panels: on the front (south, -Y) slope of a pitched roof, rows lying 7 cm off the tiles, or tilted racks on a
    flat roof. The panels are GPT-image solar glass (m_solar) in black frames."""
    if flat:
        nx, ny = int((x1 - x0 - 0.6) / 1.08), int((y_ridge - y_eave - 0.6) / 1.9)
        for ix in range(nx):
            for iy in range(ny):
                px, py = x0 + 0.3 + ix * 1.08, y_eave + 0.3 + iy * 1.9
                q0, q1 = np.array([px, py, z_flat + 0.2]), np.array([px, py + 1.0, z_flat + 0.62])
                g.quad(tuple(q0), (px + 1.0, py, z_flat + 0.2), (px + 1.0, py + 1.0, z_flat + 0.62), tuple(q1), "m_solar", (1, 1, 1),
                       uv=[(0, 0), (1.0, 0), (1.0, 1.04), (0, 1.04)])
                g.quad((px, py + 1.0, z_flat + 0.62), (px + 1.0, py + 1.0, z_flat + 0.62), (px + 1.0, py + 1.0, z_flat), (px, py + 1.0, z_flat), "m_alu", (0.3, 0.3, 0.3))
        return
    t = math.tan(math.radians(pitch))
    run = (y_ridge - y_eave) * cover
    nrow = max(1, int(run / 1.75))
    ncol = max(1, int((x1 - x0 - 0.8) / 1.06))
    xs = (x0 + x1) / 2 - ncol * 1.06 / 2
    for r in range(nrow):
        ya, yb = y_eave + 0.35 + r * 1.75, y_eave + 0.35 + r * 1.75 + 1.7
        za, zb = z_eave + (ya - y_eave) * t + 0.07, z_eave + (yb - y_eave) * t + 0.07
        for c in range(ncol):
            xa = xs + c * 1.06
            g.quad((xa, ya, za), (xa + 1.02, ya, za), (xa + 1.02, yb, zb), (xa, yb, zb), "m_solar", (1, 1, 1), uv=[(0, 0), (1.02, 0), (1.02, 1.7), (0, 1.7)])


def build_detached_1985(seed=1985):
    rng = random.Random(seed)
    yf = -3.2
    p = dict(age=0.4, w=10.0, d=7.6, x=-1.0, y_front=yf, floor=0.2, storeys=2, h_ground=2.45, h_upper=2.4, pitch=32.0, axis="x",
             roof="clay", plot=(16.0, 16.0), party=False, wall="m_brick_red_stock", wall_tint=(1.0, 1.0, 1.0), plinth=None,
             ground=("w", "d", "w"), upper_cols=("w", "w", "w"),
             win=dict(kind="casement", panes=(2, 1), w=1.5, h=1.25, head=None), win_up=dict(w=1.3, h=1.1), sill_h=0.9, win_col=mats.srgb("#5A3A2A"),
             trim=mats.srgb("#D8D4CA"), door=dict(col="brown", panels=0, fanlight=0.0, hood="flat"), flowerboxes=0.0, side_windows=1, gable_win=True,
             back=True, verge="plain", verge_oh=0.3, eave_oh=0.35, sag=0.0, chimneys=(dict(pos="left", pots=1, w=0.55, d=0.5, rise=0.6),),
             garden=dict(kind=None), roof_style=dict(mat="m_roof_clay_concrete"), porch=dict(x=0.0, w=2.0, d=1.0, h=2.3), era="1965")
    P = []

    def extra(g, rng_, info):
        y0, y1 = info["y0"], info["y1"]
        gx0, gx1 = 4.4, 7.3
        g.box((gx0, y0 + 0.2, -0.1), (gx1, y1 - 1.6, 2.6), "m_brick_red_stock", (1.0, 1.0, 1.0), bevel=True)
        g.box((gx0 - 0.1, y0 + 0.1, 2.6), (gx1 + 0.1, y1 - 1.5, 2.72), "m_matte", (0.1, 0.1, 0.1))
        gc = vg.paint_ref("1965", "garage")
        with g.paint("garage", base=gc, slots=("m_paint",)):
            g.box((gx0 + 0.25, y0 + 0.15, 0.05), (gx1 - 0.25, y0 + 0.2, 2.1), "m_paint", gc)
        g.box((gx0, -7.45, -0.05), (gx1, y0 + 0.15, 0.03), "m_paving", (0.75, 0.62, 0.55), skip=("z0",))
        T.grid(g, -7.3, -7.3, gx0 - 0.3, y0 - 0.1, 0.03, "m_lawn", rng, cell=1.0, var=0.08, base=(0.95, 0.97, 0.9))
        for k in range(3):
            T.plant(g, P, ("flowers_patch_a", "flowers_patch_b")[k % 2], (-6.2 + k * 1.6, y0 - 0.6, 0.0), rng, 0.5)
        eras.rotary_dryer(g, -3.0, y1 + 3.0, rng, r=1.1)

    p["extra"] = extra
    g, info = house.build_house(seed, **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_semi_2012(seed=2012):
    """2x2: a pair of 2010s semis, buff brick under grey concrete tiles, render on the upper floor, solar panels on one
    house's front slope, two parking bays, bins."""
    rng = random.Random(seed)
    yf = -3.4
    p = dict(age=0.2, w=12.4, d=8.0, x=0.0, y_front=yf, floor=0.2, storeys=2, h_ground=2.5, h_upper=2.45, pitch=35.0, axis="x",
             roof="clay", plot=(16.0, 16.0), party=False, wall="m_brick_wirecut", wall_tint=(1.0, 1.0, 1.0), upper=("m_plaster", vg.paint_ref("1995", "render")),
             plinth=None, ground=("w", "d", "d", "w"), upper_cols=("w", "w", "w", "w"),
             win=dict(kind="casement", panes=(1, 1), w=1.3, h=1.25, head=None), win_up=dict(w=1.2, h=1.15), sill_h=0.9, win_col=(0.86, 0.86, 0.84),
             trim=(0.86, 0.86, 0.84), door=dict(col="white" if "white" in mats.DOOR else "cream", panels=4, fanlight=0.0, hood="flat"), flowerboxes=0.0,
             side_windows=1, gable_win=True, back=True, verge="plain", verge_oh=0.25, eave_oh=0.3, sag=0.0, chimneys=(), garden=dict(kind=None),
             roof_style=dict(mat="m_roof_clay_concrete_grey"), era="1995", units=2)
    P = []

    def extra(g, rng_, info):
        y0, y1 = info["y0"], info["y1"]
        solar_roof(g, 0.4, 5.8, y0 - 0.3, (y0 + y1) / 2, info["z_plate"] - 0.2, 35.0, rng, cover=0.8)
        for sx in (-1, 1):
            g.box((sx * 4.2 - 1.3, -7.45, -0.05), (sx * 4.2 + 1.3, y0, 0.03), "m_paving", (0.62, 0.6, 0.58), skip=("z0",))
            T.wheelie_bin(g, sx * 6.6, y0 - 0.5, 0.0, rng, lid=mats.srgb("#3C5A3E"))
        T.grid(g, -1.8, -7.3, 1.8, y0 - 0.2, 0.03, "m_lawn", rng, cell=1.0, var=0.08, base=(0.95, 0.97, 0.9))
        T.plant(g, P, "flowers_patch_a", (0.0, y0 - 1.2, 0.0), rng, 0.55)

    p["extra"] = extra
    g, info = house.build_house(seed, **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_solar_2032(seed=2032):
    """1x1: a compact house of the 2030s: two storeys of white render and larch under a flat green roof with solar racks,
    a heat pump, a cargo bike, a rain garden."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"
    P = []
    x0, x1, y0, y1, zt = -3.2, 3.2, -2.4, 3.0, 6.3
    rr = vg.paint_ref("2045", "render")
    sh = eras.pt.Shell(x0, y0, x1, y1, -0.2, zt)
    win_specs = [(0, 1.6, 0.25, 2.3, 2.2), (0, 4.6, 0.25, 1.3, 2.2), (0, 2.4, 3.3, 3.8, 2.3), (2, 3.2, 0.25, 4.4, 2.3), (2, 3.2, 3.3, 4.4, 2.3), (1, 2.7, 3.4, 1.4, 1.6), (3, 2.7, 3.4, 1.4, 1.6)]
    for (k, s_, z_, w_, h_) in win_specs:
        eras.win(g, sh, k, s_, z_, w_, h_, rng, frame_col=eras.ANTH, frame_slot="m_alu", mull=(0.5,) if w_ > 2 else (), sill=None, floor_dz=-0.05, lit_p=0.3, furniture=True)
    sh.build(g, lambda k, s, z: ("m_timber_new", (0.96, 0.92, 0.88)) if (z > 3.0 and k in (0, 2)) else ("m_plaster_white", tuple(rr), vg.paint_alpha("render")),
             zsplit=[3.0], uvoff=(rng.uniform(0, 2), 0.0), cell=2.0, bevel=False)
    with g.paint("door", base=(0.3, 0.3, 0.3), slots=("m_paint",)):
        g.box((-0.6, y0 - 0.03, 0.0), (0.45, y0 + 0.02, 2.2), "m_paint", (0.3, 0.3, 0.3))
    T.flat_roof(g, rng, x0, y0, x1, y1, zt, zt + 0.35, sedum=True, gravel=0.3, coping=(0.92, 0.91, 0.88))
    solar_roof(g, x0 + 0.2, x1 - 0.2, y0 + 0.2, y1 - 0.2, zt, 0, rng, flat=True, z_flat=zt + 0.1)
    g.box((x1 + 0.1, 0.5, 0.0), (x1 + 0.6, 1.4, 0.9), "m_alu", (0.82, 0.83, 0.83))          # the heat pump
    g.box((-2.9, -3.45, -0.05), (-0.8, y0, 0.03), "m_paving", (0.92, 0.9, 0.86), skip=("z0",))
    T.plant(g, P, "flowers_patch_b", (1.8, -3.0, 0.0), rng, 0.5)
    T.bike(g, 2.6, -3.1, 90.0, rng, lean=5.0)
    g.anchor("door", (0.0, y0 - 0.5, 0.0))
    return {"main": g, "plants": P, "age": 0.15}


def build_detached_2040(seed=2040):
    """2x2: a 2040s detached house: larch boarding over a white rendered ground floor, one big roof pitched to the south
    and covered in solar glass, an EV charger at the drive, a planted front garden."""
    rng = random.Random(seed)
    yf = -3.0
    p = dict(age=0.12, w=10.2, d=7.4, x=-0.6, y_front=yf, floor=0.25, storeys=2, h_ground=2.7, h_upper=2.6, pitch=38.0, axis="x",
             roof="slate", plot=(16.0, 16.0), party=False, wall="m_plaster_white", wall_tint=(1.0, 1.0, 1.0), upper=("m_timber_new", (0.95, 0.92, 0.88)),
             plinth=None, ground=("w", "d", "w"), upper_cols=("w", "w", "w"),
             win=dict(kind="fixed", panes=(1, 1), w=2.2, h=2.0, head=None), win_up=dict(w=1.6, h=1.5), sill_h=0.3, win_col=eras.ANTH,
             trim=eras.ANTH, door=dict(col="black", panels=0, fanlight=0.0, hood=None), flowerboxes=0.0, side_windows=1, gable_win=True, back=True,
             verge="plain", verge_oh=0.15, eave_oh=0.2, sag=0.0, chimneys=(), garden=dict(kind=None), roof_style=dict(mat="m_roof_slate_b"), era="2045")
    P = []

    def extra(g, rng_, info):
        y0, y1 = info["y0"], info["y1"]
        solar_roof(g, -0.6 - 4.8, -0.6 + 4.8, y0 - 0.2, (y0 + y1) / 2, info["z_plate"] - 0.15, 38.0, rng, cover=0.92)
        g.box((4.9, -7.45, -0.05), (7.4, y0 + 2.0, 0.03), "m_paving", (0.9, 0.88, 0.84), skip=("z0",))
        g.box((6.9, y0 + 0.3, 0.0), (7.2, y0 + 0.6, 1.4), "m_alu", (0.9, 0.9, 0.88))               # the EV charger
        g.box((6.88, y0 + 0.28, 1.0), (6.9, y0 + 0.62, 1.25), "emit_window", (0.1, 0.9, 0.4))
        T.grid(g, -7.3, -7.3, 4.6, y0 - 0.3, 0.03, "m_lawn", rng, cell=1.0, var=0.1, base=(0.95, 0.97, 0.9))
        for k in range(4):
            T.plant(g, P, ("flowers_patch_a", "flowers_patch_b")[k % 2], (-6.4 + k * 1.5, y0 - 0.8, 0.0), rng, 0.55)

    p["extra"] = extra
    g, info = house.build_house(seed, **p)
    return {"main": g, "plants": P, "age": p["age"]}


HOUSES = {
    "house_1890_terrace_f": dict(build=build_terrace_f, footprint=[1, 2], strict=False),
    "house_1930_detached_a": dict(build=build_detached_1930, footprint=[2, 2], strict=False),
    "house_1950_prefab_a": dict(build=build_prefab_1950, footprint=[1, 1], strict=False),
    "house_1975_detached_a": dict(build=build_detached_1975, footprint=[2, 2], strict=False),
    "house_2005_detached_a": dict(build=build_detached_2005, footprint=[1, 1], strict=False),
    "house_1985_detached_a": dict(build=build_detached_1985, footprint=[2, 2], strict=False, merge={'m_ashlar_trim': 'm_plaster', 'm_paving': 'm_plaster', 'm_paving_gravel': 'm_plaster', 'm_brass': 'm_alu', 'm_matte': 'm_alu', 'm_iron': 'm_alu', 'm_zinc': 'm_alu', 'm_paint': 'm_alu', 'nosnow_interior': 'm_alu', 'm_solar': 'm_alu', 'emit_window': 'm_alu', 'foliage_herbs': 'm_lawn', 'foliage_grass': 'm_lawn', 'm_roof_clay_plain': 'm_roof_clay_concrete', 'm_roof_slate_plain': 'm_roof_clay_concrete'}),
    "house_2012_semi_a": dict(build=build_semi_2012, footprint=[2, 2], strict=False, merge={'m_ashlar_trim': 'm_plaster', 'm_paving': 'm_plaster', 'm_paving_gravel': 'm_plaster', 'm_brass': 'm_alu', 'm_matte': 'm_alu', 'm_iron': 'm_alu', 'm_zinc': 'm_alu', 'm_paint': 'm_alu', 'nosnow_interior': 'm_alu', 'm_solar': 'm_alu', 'emit_window': 'm_alu', 'foliage_herbs': 'm_lawn', 'foliage_grass': 'm_lawn', 'm_roof_clay_plain': 'm_roof_clay_concrete_grey', 'm_roof_slate_plain': 'm_roof_clay_concrete_grey'}),
    "house_2032_solar_a": dict(build=build_solar_2032, footprint=[1, 1], strict=False, merge={'m_ashlar_trim': 'm_plaster', 'm_paving': 'm_plaster', 'm_paving_gravel': 'm_plaster', 'm_brass': 'm_alu', 'm_matte': 'm_alu', 'm_iron': 'm_alu', 'm_zinc': 'm_alu', 'm_paint': 'm_alu', 'nosnow_interior': 'm_alu', 'm_solar': 'm_alu', 'emit_window': 'emit_room', 'foliage_herbs': 'm_lawn', 'foliage_grass': 'm_lawn', 'm_timber_new': 'm_plaster_white', 'm_sedum': 'm_lawn'}),
    "house_2040_detached_a": dict(build=build_detached_2040, footprint=[2, 2], strict=False, merge={'m_ashlar_trim': 'm_plaster', 'm_paving': 'm_plaster', 'm_paving_gravel': 'm_plaster', 'm_brass': 'm_alu', 'm_matte': 'm_alu', 'm_iron': 'm_alu', 'm_zinc': 'm_alu', 'm_paint': 'm_alu', 'nosnow_interior': 'm_alu', 'm_solar': 'm_alu', 'emit_window': 'm_alu', 'foliage_herbs': 'm_lawn', 'foliage_grass': 'm_lawn', 'm_roof_clay_plain': 'm_roof_slate_b', 'm_roof_slate_plain': 'm_roof_slate_b', 'm_timber_new': 'm_plaster_white'}),
}
