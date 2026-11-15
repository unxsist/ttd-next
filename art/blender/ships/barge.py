"""ship_barge_1850_a: a wooden sailing river barge of about 1860 (a "keel": one mast, a square sail, leeboards), 1850-1914.

    tools/buildpc/bl.sh ships art/blender/ships/barge.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/barge.py -- --local

20 m on deck, 4.6 m beam, a bluff apple bow and a full, flat-bottomed body for 80 t of coal, grain or bricks on the river
and the broad canals (it fits a 6 m lock). Tarred black planking with one painted top strake (the livery, slot m_hull_paint,
near-white and tinted per company: on these it was green, blue or white); the hold under hatch boards and a tarpaulin, the
mast stepped in a tabernacle forward of the hold so it can be lowered for bridges, its square sail furled on the yard; a
leeboard on each side (hung on its pin, raised); the windlass forward; the cabin hatch, its stove chimney and the big tiller aft.
When horses or a tug tow it the sail stays furled, as here.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_barge_1850_a"
L = 20.0
TAR, OAK, DARK, DECK = "m_timber_tar", "m_timber_oak", "m_timber_dark", "m_timber_deck"
LIV = "m_hull_paint"
HATCH = (-5.6, 5.4)
MAST_Y = -6.8


def hull():
    H = sk.Hull(
        L,
        sheer=[(-10.0, 1.32), (-8.5, 1.02), (-6.0, 0.86), (0.0, 0.78), (6.0, 0.86), (8.8, 1.0), (10.0, 1.12)],
        keel=[(-10.0, 0.9), (-9.85, -0.4), (-9.4, -1.25), (-8.4, -1.48), (8.0, -1.48), (9.3, -1.3), (9.9, -0.8), (10.0, -0.4)],
        bw=[(-10.0, 0.25), (-9.7, 1.25), (-9.0, 1.85), (-7.8, 2.2), (-6.0, 2.28), (6.0, 2.28), (8.0, 2.18), (9.3, 1.75), (10.0, 1.15)],
        bd=[(-10.0, 0.45), (-9.6, 1.45), (-8.9, 2.0), (-7.6, 2.28), (-6.0, 2.3), (6.0, 2.3), (8.2, 2.22), (9.4, 1.85), (10.0, 1.35)],
        full=[(-10.0, 2.2), (-8.5, 5.0), (-6.5, 8.0), (7.0, 8.0), (10.0, 4.0)],
        flare=1.3, camber=0.10, boot=0.0, strakes=0.22, lap=0.009, dish=0.0, step=0.25, bot_n=10, deck_n=5, top_dz=0.22,
        sig={"bw": 0.35, "bd": 0.35, "keel": 0.15, "sheer": 0.4, "full": 0.4})

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            return None
        zd = float(H.sheer(ym))
        if zm > zd - 0.24:
            return LIV                                     # the painted top strake
        return TAR
    ob = H.build(top=TAR, deck=DECK, under=TAR, boot=TAR, slot_fn=slots, name=VID, cap_rear=TAR, cap_front=TAR)
    return H, ob


def gear(H):
    o = []
    # bulwark (low, oak capped) and the stem head
    o += H.bulwark(-9.95, 9.95, 0.32, t=0.07, slot=TAR, cap=OAK, rail=(0.12, 0.05, OAK))
    o.append(sk.box(-0.13, 0.13, -10.12, -9.8, 0.9, 1.95, OAK, 0.02, "stem_head", "deck"))
    # rubbing strakes: two oak wales
    o += H.strake_bar(-9.6, 9.6, 0.25, r=0.06, slot=OAK, name="wale")
    o += H.strake_bar(-9.3, 9.3, 0.62, r=0.05, slot="m_hull_paint2", name="wale_upper")   # the company's secondary colour
    # the hatch: coamings, hatch boards (each a slightly different tone), a tarpaulin and its battens
    zc = float(H.sheer(0.0))
    hx = 1.55
    o.append(sk.box(-hx - 0.08, hx + 0.08, HATCH[0] - 0.08, HATCH[1] + 0.08, zc, zc + 0.55, OAK, 0.02, "coaming", "hatch"))
    o += sk.tarp_load(-hx - 0.04, hx + 0.04, HATCH[0] - 0.04, HATCH[1] + 0.04, zc + 0.55, 0.22, slot="m_timber_tar_tarp", name="hatch_tarp", ropes=7, sag=0.03, seed=4)
    for side in (1, -1):
        o.append(sk.box(side * (hx + 0.08) - 0.03, side * (hx + 0.08) + 0.03, HATCH[0], HATCH[1], zc + 0.42, zc + 0.52, sk.IRON, 0.006, "batten", "hatch"))
    # the mast in its tabernacle, the yard with the furled sail, the stays
    zt = float(H.sheer(MAST_Y)) + 0.05
    o.append(sk.box(-0.22, 0.22, MAST_Y - 0.25, MAST_Y + 0.25, zt - 0.02, zt + 1.4, OAK, 0.02, "tabernacle", "rig"))
    o.append(sk.mast(0.0, MAST_Y, zt + 0.2, zt + 15.5, 0.17, 0.09, slot="m_timber_oak", name="mast"))
    zy = zt + 9.6
    yard = rs.revolve([(0, -3.6), (0.05, -3.55), (0.09, 0.0), (0.05, 3.55), (0, 3.6)], "X", (0.0, MAST_Y + 0.22, zy), 10, OAK, "yard", "rig")
    o.append(yard)
    # the furled sail: a bundle hanging under the yard, bellied, with gaskets round it
    V, F = [], []
    nx, nr = 24, 10
    for i in range(nx + 1):
        x = -3.4 + 6.8 * i / nx
        fat = 0.20 + 0.12 * math.sin(math.pi * i / nx)
        for k in range(nr):
            a = 2 * math.pi * k / nr
            V.append((x, MAST_Y + 0.42 + fat * math.cos(a), zy - 0.22 - fat * 1.15 + fat * 1.1 * math.sin(a) - 0.06 * math.sin(math.pi * i / nx)))
    for i in range(nx):
        for k in range(nr):
            k1 = (k + 1) % nr
            F.append((i * nr + k, i * nr + k1, (i + 1) * nr + k1, (i + 1) * nr + k))
    F.append(tuple(range(nr)))
    F.append(tuple(nx * nr + k for k in reversed(range(nr))))
    sail = rs.mesh("sail_furled", V, F, "m_canvas_tan", "rig", True)
    rs.recalc(sail)
    FURLED.append(sail)
    for x in np.linspace(-3.0, 3.0, 7):
        pts = [(x, MAST_Y + 0.42 + 0.36 * math.cos(a), zy - 0.5 + 0.38 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 11)]
        FURLED.append(rs.tube(pts, 0.012, "m_rope", 4, name="gasket", part="rig"))
    SET.extend(set_sail(H, zy))
    zm = zt + 15.0
    o.append(sk.stay((0.0, MAST_Y, zm), (0.0, -10.0, 1.8), r=0.014, slot="m_rope_dark", sag=0.15, name="forestay"))
    for side in (1, -1):
        for dy in (0.6, 1.5):
            o.append(sk.stay((0.0, MAST_Y, zm - 0.3), (side * 2.28, MAST_Y + dy, float(H.sheer(MAST_Y + dy)) + 0.32), r=0.012, slot="m_rope_dark", sag=0.05, name="shroud"))
        o.append(sk.stay((side * 3.4, MAST_Y + 0.3, zy), (side * 1.9, MAST_Y + 3.0, float(H.sheer(MAST_Y + 3.0)) + 0.35), r=0.009, slot="m_rope", sag=0.4, name="brace"))
    o.append(sk.stay((0.0, MAST_Y + 0.2, zm - 0.2), (0.0, MAST_Y + 0.25, zy + 0.1), r=0.011, slot="m_rope", name="halyard"))
    # the windlass forward: a barrel between two bitts, and the anchor on the bow
    zw = float(H.sheer(-8.5)) + 0.05
    for side in (1, -1):
        o.append(sk.box(side * 0.75 - 0.09, side * 0.75 + 0.09, -8.6, -8.4, zw - 0.05, zw + 0.75, OAK, 0.015, "bitt", "deck"))
    o.append(rs.revolve([(0, -0.66), (0.17, -0.66), (0.2, -0.3), (0.2, 0.3), (0.17, 0.66), (0, 0.66)], "X", (0.0, -8.5, zw + 0.45), 12, OAK, "windlass", "deck"))
    o += sk.coil(0.0, -8.0, zw - 0.02, r=0.3, turns=4, rr=0.016, slot="m_rope_dark") and [sk.coil(0.0, -8.0, zw - 0.02, r=0.3, turns=4, rr=0.016, slot="m_rope_dark")]
    o += sk.anchor_pocket(H, -9.4, 0.85, side=1)
    # leeboards: big fan-shaped boards hung on a pin at the bulwark amidships, raised
    for side in (1, -1):
        y = 0.6
        x = float(H.bd(y)) + 0.10
        zt_ = float(H.sheer(y)) + 0.25
        out = [(y - 0.55, zt_, 0.06), (y + 0.55, zt_, 0.06), (y + 1.25, zt_ - 2.0, 0.4), (y - 0.95, zt_ - 2.0, 0.4)]
        lb = rs.plate(out, 0.09, TAR, "+X", x + 0.09, name="leeboard", part="leeboards", chamfer=0.015, grid=0.3)
        if side < 0:
            lb = rs.mirror_x(lb, "leeboard_l", "leeboards")
        o.append(lb)
        for dz in (0.4, 1.2):
            st = sk.box(-0.05, 0.05, y - 0.5 + dz * 0.25, y + 0.5 + dz * 0.4, zt_ - dz - 0.05, zt_ - dz + 0.05, sk.IRON, 0.006, "lb_strap", "leeboards")
            rs.move(st, side * (x + 0.14), 0, 0)
            o.append(st)
        o.append(sk.stay((side * (x + 0.1), y + 0.2, zt_ - 1.8), (side * 1.9, y + 2.2, float(H.sheer(y + 2.2)) + 0.4), r=0.012, slot="m_rope_dark", sag=0.2, name="lb_pendant"))
    # aft: the cabin hatch (a small companion with sliding top), chimney, the big tiller over the rudder head, the rudder
    zr = float(H.sheer(7.6))
    o.append(sk.box(-0.55, 0.55, 6.6, 7.6, zr, zr + 0.55, OAK, 0.02, "companion", "aft"))
    o.append(sk.box(-0.6, 0.6, 6.55, 7.65, zr + 0.55, zr + 0.62, "m_paint_boat_green", 0.01, "companion_top", "aft"))
    o.append(rs.revolve([(0, 0), (0.08, 0), (0.075, 1.0), (0.1, 1.04), (0.1, 1.1), (0.0, 1.1)], "Z", (1.2, 7.1, zr), 12, "m_paint_boat_black", "chimney", "aft"))
    o.append(sk.box(-0.12, 0.12, 9.7, 9.95, zr - 0.2, float(H.sheer(9.8)) + 0.55, OAK, 0.02, "rudder_head", "aft"))
    o.append(rs.plate([(9.85, -1.45, 0.0), (10.9, -1.35, 0.15), (10.9, 0.95, 0.1), (10.4, 1.25, 0.0), (9.85, 1.25, 0.0)], 0.13, TAR, "+X", 0.065,
                      name="rudder", part="aft", chamfer=0.015, grid=0.3))
    o.append(rs.tube([(0.0, 9.85, float(H.sheer(9.8)) + 0.45), (0.0, 9.0, float(H.sheer(9.0)) + 0.8), (0.0, 7.9, float(H.sheer(7.9)) + 0.95)], 0.06, OAK, 8, name="tiller", part="aft",
                     fillet=0.5))
    # deck clutter: a bucket, a sweep (long oar) along the bulwark, fenders
    o.append(rs.revolve([(0, 0), (0.15, 0), (0.17, 0.3), (0.16, 0.3), (0.14, 0.02), (0, 0.02)], "Z", (-1.4, 7.4, zr - 0.02), 12, "m_timber_dark", "bucket", "aft"))
    o.append(rs.tube([(-1.95, -4.5, float(H.sheer(-4.5)) + 0.4), (-1.95, 5.0, float(H.sheer(5.0)) + 0.42)], 0.045, OAK, 8, name="sweep", part="deck"))
    for y in (-3.5, 2.8):
        for side in (1, -1):
            o += sk.rope_fender(side * float(H.bd(y)), y, 0.25, L=0.55, r=0.11, side=side, rope_to=(side * (float(H.bd(y)) - 0.03), y, float(H.sheer(y)) + 0.32))
    return o


FURLED, SET = [], []     # the sail parts (kind "sail"): furled at a berth, set under way


def set_sail(H, zy):
    """The square sail set and drawing: tanned cloths hanging from the yard, bellied forward by the wind from astern, the
    foot a little narrower; seams between the cloths (each its own shade), the sheets from the clews to the quarters."""
    import random
    rnd = random.Random(6)
    o = []
    top, foot = zy - 0.12, zy - 7.6
    ncl = 9
    for c in range(ncl):
        V, Vb, F = [], [], []
        nv, nu = 14, 3
        for j in range(nv + 1):
            v = j / nv
            half = 3.35 - 0.35 * v
            for i in range(nu + 1):
                u = (c + i / nu) / ncl
                x = -half + 2 * half * u
                belly = 1.05 * math.sin(math.pi * u) ** 0.8 * math.sin(math.pi * min(1.0, v * 1.15)) ** 0.9
                y = MAST_Y + 0.4 - belly
                z = top + (foot - top) * v
                V.append((x, y, z))
                Vb.append((x, y + 0.012, z))
        w_ = nu + 1
        for j in range(nv):
            for i in range(nu):
                a = j * w_ + i
                F.append((a, a + 1, a + w_ + 1, a + w_))
        front = rs.mesh("sail_cloth", V, F, "m_canvas_tan", "sail", True)
        back = rs.mesh("sail_cloth_b", Vb, [tuple(reversed(f)) for f in F], "m_canvas_tan", "sail", True)
        t = rnd.uniform(0.0, 0.1)
        rs.set_tone(front, t)
        rs.set_tone(back, t)
        o += [front, back]
    for side in (1, -1):
        clew = (side * 3.0, MAST_Y + 0.4, foot)
        o.append(sk.stay(clew, (side * 2.0, MAST_Y + 6.5, float(H.sheer(MAST_Y + 6.5)) + 0.35), r=0.012, slot="m_rope", sag=0.15, name="sheet"))
    o.append(rs.tube([(-3.35, MAST_Y + 0.39, top), (3.35, MAST_Y + 0.39, top)], 0.02, "m_rope", 5, name="head_rope", part="sail"))
    return o


def build(args):
    sk.init()
    H, body = hull()
    FURLED.clear()
    SET.clear()
    pieces = [p for p in gear(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    parts = {VID + "_sail_furled": sk.part_mesh(FURLED, VID + "_sail_furled"), VID + "_sail_set": sk.part_mesh(SET, VID + "_sail_set")}
    entries = [{"mesh": VID + "_sail_furled", "kind": "sail", "show": "still", "at": [0.0, 0.0, 0.0]},
               {"mesh": VID + "_sail_set", "kind": "sail", "show": "moving", "at": [0.0, 0.0, 0.0]}]
    anchors = {"bow": [0.0, -9.9, 0.0], "stern": [0.0, 10.3, 0.0], "towline": [0.0, -8.5, 1.4], "funnel_stove": [1.2, 7.1, float(H.sheer(7.1)) + 1.1],
               "light_mast": [0.0, MAST_Y, float(H.sheer(MAST_Y)) + 15.6], "light_port": [2.35, -6.0, 1.3], "light_starboard": [-2.35, -6.0, 1.3], "helm": [0.0, 7.9, 1.8]}
    info = dict(length=20.9, beam=4.6, draught=1.48, draught_empty=0.55, freeboard=0.78, max_speed_kmh=8, era=1850, era_to=1914, capacity_t=80,
                cargo=["coal", "grain", "bricks", "goods", "stone"], waters=["canal", "river"], paint_default="#2f4f3a", mast_height=16.9, mast_lowers=True)
    notes = ("Wooden sailing river barge (keel) of about 1860: the sail is a pair of parts of kind sail (_sail_set shown under way, _sail_furled at rest). Painted top strake m_hull_paint is "
             "the livery; the rest is tarred timber. The mast is 16.9 m above the waterline (it lowers in its tabernacle for low bridges: not modelled).")
    if args.get("local") or sk.LOCAL:
        sk.local_shot(VID, [body], views=str(args.get("views", "q,side,front,top")).split(","))
        return
    return sk.export(VID, body, parts, entries, anchors, info, notes, age=0.65,
                     marks=sk.hull_story(H, scuffs=[(-9.5, -6.5, 0.0, 0.9), (6.5, 10.0, 0.0, 0.9)], strength=0.8), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
