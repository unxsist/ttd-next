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


HOUSES = {
    "house_1890_terrace_f": dict(build=build_terrace_f, footprint=[1, 2], strict=False),
    "house_1930_detached_a": dict(build=build_detached_1930, footprint=[2, 2], strict=False),
    "house_1950_prefab_a": dict(build=build_prefab_1950, footprint=[1, 1], strict=False),
    "house_1975_detached_a": dict(build=build_detached_1975, footprint=[2, 2], strict=False),
    "house_2005_detached_a": dict(build=build_detached_2005, footprint=[1, 1], strict=False),
}
