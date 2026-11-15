"""ship_steamer_1895_a: a river saloon steamer of about 1900, a day out on the river for 400 people (1895-1960).

    tools/buildpc/bl.sh ships art/blender/ships/steamer.py [-- --noexport]

52 m, 7.6 m beam, 1.9 m draught: a fine screw steamer for the river's passenger trade. A raked straight stem and a long
sweeping sheer to a round cruiser stern; the hull in the company's colour over red antifouling, a gilt line (the company's
secondary) along the sheer. On the main deck the long deck saloon: white panels between varnished teak pilasters and tall
windows; on its roof the promenade deck with slatted varnished benches, a striped awning over the after half on brass
stanchions, the varnished wheelhouse forward, the tall raked funnel amidships in the company's colours with its black top,
whistle and steam pipe, two boats on davits. Dressed overall: a line of signal flags from the stem over the mast to the
stern, the house flag at the masthead and the ensign aft.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
from mathutils import Matrix  # noqa: E402

VID = "ship_steamer_1895_a"
L = 52.0
DECK_Z = 1.15                     # the main deck at midships above the waterline
SAL = (-15.5, 15.0)               # the deck saloon along y
SAL_W = 3.05                      # its half-width
SAL_H = 2.55
P1, P2, BLK, WHITE, VARN, DECK, RED = "m_hull_paint", "m_hull_paint2", "m_ship_black", "m_ship_white", "m_paint_boat_varnish", "m_timber_deck", "m_ship_red"
FLAGS = ["m_paint_boat_red", "m_paint_boat_yellow", "m_paint_boat_blue", "m_ship_white", "m_paint_boat_green", "m_paint_boat_red", "m_ship_white",
         "m_paint_boat_blue", "m_paint_boat_yellow"]


def hull():
    H = sk.Hull(
        L,
        sheer=[(-26.0, DECK_Z + 1.25), (-22.0, DECK_Z + 0.55), (-12.0, DECK_Z + 0.1), (0.0, DECK_Z), (12.0, DECK_Z + 0.08), (22.0, DECK_Z + 0.4), (26.0, DECK_Z + 0.75)],
        keel=[(-26.0, DECK_Z + 1.1), (-25.7, 0.0), (-24.6, -1.6), (-22.0, -1.9), (19.0, -1.9), (22.5, -1.4), (24.8, -0.3), (25.7, 0.45), (26.0, 0.8)],
        bw=[(-26.0, 0.03), (-23.5, 1.2), (-18.0, 3.2), (-10.0, 3.75), (10.0, 3.75), (18.0, 3.3), (23.0, 2.2), (25.4, 1.1), (26.0, 0.5)],
        bd=[(-26.0, 0.06), (-23.5, 1.7), (-18.0, 3.55), (-10.0, 3.8), (10.0, 3.8), (18.0, 3.6), (23.0, 2.9), (25.4, 2.0), (26.0, 1.3)],
        full=[(-26.0, 1.3), (-20.0, 2.2), (-10.0, 3.6), (10.0, 3.6), (20.0, 2.4), (26.0, 2.0)],
        flare=1.7, camber=0.1, boot=0.3, strakes=0.75, lap=0.01, frame=0.55, dish=0.009, step=0.24, bot_n=10, deck_n=6, top_dz=0.3,
        sig={"bw": 1.2, "bd": 1.2, "keel": 0.4, "sheer": 1.5, "full": 1.2})
    ob = H.build(top=P1, deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", name=VID)
    return H, ob


def benches(x0, x1, y0, y1, z, along="Y", name="bench"):
    """A slatted varnished bench with a back, iron ends."""
    o = []
    if along == "Y":
        o.append(sk.box(x0, x1, y0, y1, z + 0.42, z + 0.46, VARN, 0.006, name + "_seat", "benches", grid=0))
        xb = x1 if abs(x1) > abs(x0) else x0
        o.append(sk.box(xb - 0.03, xb + 0.03, y0, y1, z + 0.5, z + 0.85, VARN, 0.006, name + "_back", "benches", grid=0))
        for y in (y0 + 0.08, y1 - 0.08):
            o.append(sk.box(x0, x1, y - 0.025, y + 0.025, z, z + 0.46, "m_iron_paint", 0.004, name + "_end", "benches", grid=0))
    else:
        o.append(sk.box(x0, x1, y0, y1, z + 0.42, z + 0.46, VARN, 0.006, name + "_seat", "benches", grid=0))
        o.append(sk.box(x0, x1, y1 - 0.03, y1 + 0.03, z + 0.5, z + 0.85, VARN, 0.006, name + "_back", "benches", grid=0))
        for x in (x0 + 0.08, x1 - 0.08):
            o.append(sk.box(x - 0.025, x + 0.025, y0, y1, z, z + 0.46, "m_iron_paint", 0.004, name + "_end", "benches", grid=0))
    return o


def flag_line(p0, p1, sag, n, name="flags", seed=1):
    """A dressing line with signal flags hanging from it: each a small two-colour plate (a cross or a half), turned a little."""
    import random
    rnd = random.Random(seed)
    o = [sk.stay(p0, p1, r=0.006, slot="m_rope_dark", sag=sag, name=name + "_line")]
    a, b = np.array(p0), np.array(p1)
    for k in range(n):
        t = (k + 0.5) / n
        p = a + (b - a) * t
        p[2] -= sag * 4 * t * (1 - t)
        w, h = 0.55, 0.42
        c1 = FLAGS[(k + seed) % len(FLAGS)]
        c2 = FLAGS[(k * 3 + seed + 2) % len(FLAGS)]
        if c2 == c1:
            c2 = WHITE
        turn = math.radians(rnd.uniform(-25, 25))
        for (u0, u1, sl) in ((-w / 2, 0.0, c1), (0.0, w / 2, c2)):
            pl = rs.plate([(u0, -h), (u1, -h), (u1, 0.0), (u0, 0.0)], 0.004, sl, "+X", 0.0, name=name + "_flag", part="flags", chamfer=0.0005, grid=0.0)
            pl.data.transform(Matrix.Translation(tuple(p)) @ Matrix.Rotation(turn, 4, "Z"))
            o.append(pl)
    return o


def structures(H):
    o = []
    zd = DECK_Z
    # bulwark-rails along the open decks: a low bulwark forward and aft, a varnished capping
    o += H.bulwark(-25.9, SAL[0] - 0.4, 0.9, t=0.05, slot=P1, cap=VARN, rail=(0.12, 0.05, VARN))
    o += H.bulwark(SAL[1] + 0.4, 25.9, 0.9, t=0.05, slot=P1, cap=VARN, rail=(0.12, 0.05, VARN))
    o += H.strake_bar(-24.0, 24.5, zd - 0.22, r=0.04, slot=P2, name="gilt_line")
    o += H.strake_bar(-22.0, 23.5, 0.55, r=0.07, slot=VARN, name="rubbing")
    # the deck saloon: white panels between varnished pilasters, tall windows with arched heads, a varnished cornice
    y0, y1 = SAL
    o.append(sk.box(-SAL_W, SAL_W, y0, y1, zd - 0.05, zd + SAL_H, WHITE, 0.03, "saloon", "saloon", grid=1.0))
    for side in (1, -1):
        o += sk.window_row(SAL_W, y0 + 0.6, y1 - 0.6, zd + 0.95, zd + 2.15, 16, side=side, frame=VARN, gap=0.42, r=0.12, name="saloon_win")
        for y in np.linspace(y0 + 0.25, y1 - 0.25, 18):
            o.append(sk.box(side * SAL_W - 0.06, side * SAL_W + 0.06, y - 0.09, y + 0.09, zd - 0.03, zd + SAL_H - 0.05, VARN, 0.01, "pilaster", "saloon", grid=0))
        o.append(sk.box(side * SAL_W - 0.08, side * SAL_W + 0.08, y0, y1, zd + 0.62, zd + 0.7, VARN, 0.006, "dado", "saloon", grid=0))
        o.append(sk.box(side * SAL_W - 0.1, side * SAL_W + 0.1, y0 - 0.05, y1 + 0.05, zd + SAL_H - 0.18, zd + SAL_H, VARN, 0.01, "cornice", "saloon", grid=0))
    o += sk.window_row_y(y0, -SAL_W + 0.4, SAL_W - 0.4, zd + 0.95, zd + 2.15, 4, toward=-1, frame=VARN, gap=0.5, r=0.12)
    for xd in (-0.5, 0.5):     # the saloon's double doors aft
        o.append(sk.box(xd - 0.48, xd + 0.48, y1, y1 + 0.04, zd, zd + 2.1, VARN, 0.008, "door", "saloon", grid=0))
    # the promenade deck on the saloon roof: a planked deck a little wider than the saloon, rails, benches
    zp = zd + SAL_H + 0.08
    o.append(sk.slab(lambda x, y: zp + 0.06 * (1 - (x / (SAL_W + 0.5)) ** 2), -SAL_W - 0.5, SAL_W + 0.5, y0 - 0.6, y1 + 0.6, 6, 30, 0.12, DECK, "prom_deck", "prom",
                     edge_slot=WHITE))
    for side in (1, -1):
        o += sk.rail([(side * (SAL_W + 0.45), y0 - 0.5, zp + 0.05), (side * (SAL_W + 0.45), y1 + 0.5, zp + 0.05)], h=1.0, posts=1.2, slot=WHITE, rows=3, name="prom_rail")
        for y in np.linspace(y0, y1, 9):       # the brackets under the deck's overhang
            o.append(sk.box(side * SAL_W, side * (SAL_W + 0.45), y - 0.04, y + 0.04, zp - 0.4, zp - 0.05, WHITE, 0.006, "bracket", "prom", grid=0))
    o += sk.rail([(-SAL_W - 0.45, y0 - 0.5, zp + 0.05), (SAL_W + 0.45, y0 - 0.5, zp + 0.05)], h=1.0, posts=1.2, slot=WHITE, rows=3, name="prom_rail_f")
    for y in np.arange(-6.0, y1 - 1.0, 2.4):     # benches back to back down the middle, and along the rails
        o += benches(-1.2, -0.1, y, y + 1.9, zp + 0.06, along="Y")
        o += benches(0.1, 1.2, y, y + 1.9, zp + 0.06, along="Y")
    for side in (1, -1):
        for y in np.arange(y0 + 2.0, y1 - 2.0, 2.6):
            if -3.0 < y < 1.0:
                continue
            o += benches(side * (SAL_W - 0.1), side * (SAL_W + 0.35), y, y + 1.9, zp + 0.06, along="Y") if side > 0 else \
                benches(side * (SAL_W + 0.35), side * (SAL_W - 0.1), y, y + 1.9, zp + 0.06, along="Y")
    # the striped awning over the after half, on brass stanchions
    ya, yb = -5.0, y1 + 0.3
    za = zp + 2.35
    nstr = 12
    xs = np.linspace(-SAL_W - 0.35, SAL_W + 0.35, nstr + 1)
    for k in range(nstr):
        o.append(sk.slab(lambda x, y: za + 0.25 * (1 - (x / (SAL_W + 0.4)) ** 2), xs[k], xs[k + 1], ya, yb, 2, 12, 0.012, RED if k % 2 else "m_canvas_white",
                         "awning", "awning"))
    for side in (1, -1):        # the scalloped valance along each side
        for y in np.arange(ya, yb, 0.5):
            o.append(rs.plate([(y, za - 0.25), (y + 0.5, za - 0.25), (y + 0.42, za - 0.38), (y + 0.25, za - 0.42), (y + 0.08, za - 0.38)], 0.006,
                              RED if int((y - ya) / 0.5) % 2 else "m_canvas_white", "+X", side * (SAL_W + 0.36) + (0.006 if side > 0 else 0.0), name="valance", part="awning",
                              chamfer=0.001, grid=0.0))
        for y in np.linspace(ya + 0.2, yb - 0.2, 6):
            o.append(rs.tube([(side * (SAL_W + 0.3), y, zp + 0.06), (side * (SAL_W + 0.3), y, za - 0.01)], 0.035, "m_brass", 8, name="stanchion", part="awning"))
    # the wheelhouse forward on the promenade deck, varnished, with a white roof and its nameboard
    yw = y0 + 0.2
    o += sk.house(-1.6, 1.6, yw, yw + 2.4, zp + 0.06, zp + 2.2, slot=VARN, roof=WHITE, r=0.25, name="wheelhouse", roof_lip=0.18)
    o += sk.window_row_y(yw, -1.35, 1.35, zp + 1.15, zp + 1.95, 4, toward=-1, frame=WHITE, gap=0.08, r=0.04)
    for side in (1, -1):
        o += sk.window_row(1.6, yw + 0.3, yw + 2.1, zp + 1.15, zp + 1.95, 2, side=side, frame=WHITE, gap=0.1, r=0.04, name="wh_side")
    o.append(sk.box(-1.3, 1.3, yw - 0.05, yw - 0.01, zp + 2.25, zp + 2.6, "m_paint_boat_yellow", 0.004, "nameboard", "wheelhouse", grid=0))
    # the funnel amidships: tall, slender, raked, the company's colours, black top, a secondary band; steam pipe and whistle
    fy = -1.0
    o += sk.funnel(0.0, fy, zp + 0.05, zp + 7.6, 0.72, 0.9, rake=10.0, slot=P1, top_slot=BLK, band=1.1, name="funnel")
    tr = math.tan(math.radians(10.0))
    V, F = [], []
    n = 28
    for zz in (zp + 4.1, zp + 5.5):
        for k in range(n):
            t = 2 * math.pi * k / n
            V.append((0.735 * math.cos(t), fy + 0.915 * math.sin(t) + (zz - zp - 0.05) * tr, zz))
    for k in range(n):
        F.append((k, (k + 1) % n, n + (k + 1) % n, n + k))
    o.append(rs.mesh("funnel_band", V, F, P2, "funnel", True))
    o += sk.funnel_mark("funnel_1850", (0.5, 0.0, 1.0, 0.5), 0.0, fy, zp + 4.8, 0.735, 0.915, 10.0, 1.2, z0=zp + 0.05)
    o += sk.hull_name(H, "names_small", (0.0, 0.38, 0.48, 0.62), -22.0, DECK_Z + 0.2, 2.2, 0.32)
    o.append(rs.tube([(0.0, fy - 0.92, zp + 1.5), (0.0, fy - 0.92 + 6.6 * tr, zp + 6.9)], 0.05, "m_brass", 8, name="steam_pipe", part="funnel"))
    o.append(rs.revolve([(0, 0), (0.08, 0), (0.08, 0.4), (0.055, 0.46), (0, 0.46)], "Z", (0.0, fy - 0.92 + 6.6 * tr, zp + 6.9), 10, "m_brass", "whistle", "funnel"))
    for side in (1, -1):
        o += sk.vent(side * 1.5, fy + 1.6, zp + 0.06, 1.6, r=0.22, face=-1, slot=WHITE, inside=RED)
        o.append(sk.stay((side * 0.6, fy + 5.5 * tr, zp + 5.5), (side * (SAL_W + 0.3), fy + 1.4, zp + 0.1), r=0.01, slot="m_iron", name="funnel_guy"))
    # boats on davits, either side aft on the promenade deck
    for side in (1, -1):
        by, bz = 9.0, zp + 1.1
        Hb = sk.Hull(5.0, sheer=[(-2.5, 0.85), (0, 0.72), (2.5, 0.82)], keel=[(-2.5, 0.5), (-2.2, 0.0), (2.2, 0.0), (2.5, 0.5)], bw=[(-2.5, 0.02), (-1.5, 0.72), (1.5, 0.72), (2.5, 0.1)],
                     bd=[(-2.5, 0.04), (-1.5, 0.85), (1.5, 0.85), (2.5, 0.2)], full=[(-2.5, 1.5), (0, 2.4), (2.5, 1.6)], flare=1.2, camber=0.0, boot=0.0, strakes=0.12,
                     lap=0.005, dish=0.0, step=0.15, bot_n=7, deck_n=5, top_dz=0.12, holds=[(-1.9, 1.9, 0.15, 0.06)])
        bt = Hb.build(top=WHITE, deck="m_timber_oak", under=WHITE, boot=WHITE, name="boat")
        rs.move(bt, side * (SAL_W + 1.2), by, bz)
        o.append(bt)
        for dy in (-1.9, 1.9):
            o.append(rs.tube([(side * (SAL_W + 0.4), by + dy, zp), (side * (SAL_W + 0.4), by + dy, zp + 2.0), (side * (SAL_W + 0.9), by + dy, zp + 2.5),
                              (side * (SAL_W + 1.2), by + dy, zp + 2.55)], 0.05, WHITE, 8, name="davit", part="boats", fillet=0.25))
    # the mast forward of the wheelhouse, the jack staff at the stem, the ensign staff aft, dressed overall
    zm0 = float(H.sheer(-19.5))
    o.append(sk.mast(0.0, -19.5, zm0, zm0 + 11.5, 0.13, 0.06, slot=VARN, name="mast", rake=6.0))
    tr6 = math.tan(math.radians(6.0))
    top = (0.0, -19.5 + 11.5 * tr6, zm0 + 11.5)
    zs0 = float(H.sheer(-25.8))
    o.append(sk.mast(0.0, -25.6, zs0, zs0 + 2.2, 0.04, 0.03, slot=VARN, name="jack_staff"))
    ze0 = float(H.sheer(25.6))
    o.append(sk.mast(0.0, 25.5, ze0, ze0 + 3.4, 0.05, 0.03, slot=VARN, name="ensign_staff"))
    o.append(sk.stay(top, (0.0, -25.6, zs0 + 2.1), r=0.012, slot="m_rope_dark", name="forestay"))
    o += flag_line((0.0, -25.6, zs0 + 2.1), top, 0.6, 10, name="dress_f", seed=1)
    o += flag_line(top, (0.0, fy + 7.4 * tr, zp + 7.4), 1.2, 9, name="dress_m", seed=4)
    o += flag_line((0.0, fy + 7.0 * tr + 0.4, zp + 7.0), (0.0, 25.5, ze0 + 3.3), 1.6, 14, name="dress_a", seed=7)
    for (p, sl1, sl2, w, h) in ((top, P1, P2, 1.0, 0.65), ((0.0, 25.5, ze0 + 3.3), RED, RED, 1.3, 0.85)):     # house flag, ensign
        for k, sl in enumerate((sl1, sl2)):
            fl = rs.plate([(0.0, -h * k / 2), (w, -h * k / 2 - 0.03), (w, -h * (k + 1) / 2 - 0.03), (0.0, -h * (k + 1) / 2)], 0.005, sl, "+X", 0.0, name="flag", part="flags",
                          chamfer=0.0005, grid=0.0)
            fl.data.transform(Matrix.Translation(p) @ Matrix.Rotation(math.radians(-12), 4, "Z"))
            o.append(fl)
    # the fore deck: windlass and bitts; the after deck: benches round the stern
    zf = float(H.sheer(-22.0))
    o.append(rs.revolve([(0, -0.8), (0.2, -0.8), (0.24, -0.35), (0.24, 0.35), (0.2, 0.8), (0, 0.8)], "X", (0.0, -22.6, zf + 0.42), 16, BLK, "windlass", "foredeck"))
    for side in (1, -1):
        o += sk.bollard(side * 2.0, -21.0, float(H.sheer(-21.0)), r=0.1, h=0.38, slot=BLK)
        o += sk.bollard(side * 2.4, 22.5, float(H.sheer(22.5)), r=0.1, h=0.38, slot=BLK)
        for y in (17.0, 19.5):
            xb = float(H.bd(y + 1.0)) - 0.5
            o += benches(side * xb - 0.2, side * xb + 0.25, y, y + 2.0, float(H.sheer(y)), along="Y") if side > 0 else \
                benches(side * xb - 0.25, side * xb + 0.2, y, y + 2.0, float(H.sheer(y)), along="Y")
        o += sk.lifebuoy(SAL_W + 0.46, -8.0, zp + 0.7, side=side) if side > 0 else sk.lifebuoy(-SAL_W - 0.46, -8.0, zp + 0.7, side=side)
    o.append(sk.coil(1.2, -23.6, float(H.sheer(-23.6)) + 0.02, r=0.28, turns=4, rr=0.02, slot="m_rope"))
    return o


def build(args):
    sk.init()
    H, body = hull()
    pieces = [p for p in structures(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    zp = DECK_Z + SAL_H + 0.08
    tr = math.tan(math.radians(10.0))
    fy = -1.0
    anchors = {"bow": [0.0, -25.9, 0.0], "stern": [0.0, 25.6, 0.0], "funnel_main": [0.0, fy + 7.6 * tr, zp + 7.6], "prop_main": [0.0, 24.0, -1.4],
               "light_mast": [0.0, -19.5 + 11.5 * math.tan(math.radians(6.0)), float(H.sheer(-19.5)) + 11.6], "light_port": [1.65, SAL[0] + 1.4, zp + 1.6],
               "light_starboard": [-1.65, SAL[0] + 1.4, zp + 1.6], "helm": [0.0, SAL[0] + 1.6, zp + 0.06], "whistle": [0.0, fy - 0.92 + 7.0 * tr, zp + 7.3],
               "soot_funnel": [0.0, fy + 7.6 * tr, zp + 7.6], "door": [0.0, SAL[1] + 0.3, DECK_Z]}
    info = dict(length=52.0, beam=7.6, draught=1.9, draught_empty=1.7, freeboard=DECK_Z, max_speed_kmh=26, era=1895, era_to=1960, passengers=400,
                cargo=["passengers"], waters=["river", "sea"], paint_default="#1f2b3a")
    notes = ("River saloon steamer of about 1900 (1895-1960), 400 passengers. Coal smoke from funnel_main (light grey under way, darker leaving), "
             "a white plume from the whistle at departure. Dressed overall with signal flags.")
    return sk.export(VID, body, {}, [], anchors, info, notes, age=0.45, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[(-23.0, DECK_Z + 0.6, s, 1.0) for s in (1, -1)], scuffs=[(-18.0, 18.0, 0.2, DECK_Z - 0.2)], strength=0.7),
                     dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
