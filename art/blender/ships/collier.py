"""ship_collier_1860_a: an iron screw collier of about 1870, the river's bulk carrier before the motor ships (1860-1935).

    tools/buildpc/bl.sh ships art/blender/ships/collier.py [-- --noexport]

42 m, 7.2 m beam, 300 t, 2.9 m loaded. A small riveted iron steamer of the kind that carried coal down the rivers and along
the coast: a straight, nearly upright stem, a short raised fo'c'sle, a long well with two hatches, the engines aft under a
raised quarterdeck, a counter stern. The tall thin funnel aft in the company's colours with a black top; an open bridge on its
own platform before it (a wheel, a binnacle, a canvas dodger, iron rails); two masts in pine with gaffs and their brown sails
furled, because steamers of the 1860s still carried sail; a boat on davits on the quarterdeck. Scrubbed pine decks.

Cargo parts (docs/art/asset-contract.md, "Ships"; chosen by cargo id): _coal and _ore (heaps in the two open hatches, origin
on the hold floor, fill scale_z) and _covers (the hatches tarpaulined, for every other load). The hatch boards lie stacked
by each hatch and the tarpaulins rolled at its end when the hatches are open.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_collier_1860_a"
L = 42.0
WELL_Z = 1.05            # the well deck above the loaded waterline
FOC = -16.6              # the fo'c'sle's after bulkhead
QD = 7.6                 # the quarterdeck's fore bulkhead
FOC_STEP, QD_STEP = 1.45, 1.05
HATCHES = [(-13.4, -6.2), (-3.6, 4.4)]
HW = 2.1                 # hatch half-width
Z_FLOOR = -2.3           # the hold's floor under the hatches
MASTS = [(-15.0, 15.5), (5.6, 14.0)]
P1, P2, BLK, WHITE, BUFF, VARN, DECK, TARP, RED = ("m_hull_paint", "m_hull_paint2", "m_ship_black", "m_ship_white", "m_ship_buff", "m_paint_boat_varnish",
                                                  "m_timber_deck", "m_timber_tar_tarp", "m_ship_red")


def hull():
    sh = [(-21.0, WELL_Z + FOC_STEP + 0.55), (-19.0, WELL_Z + FOC_STEP + 0.2), (FOC - 0.02, WELL_Z + FOC_STEP), (FOC, WELL_Z + 0.25), (-8.0, WELL_Z + 0.02),
          (0.0, WELL_Z), (QD - 0.02, WELL_Z + 0.12), (QD, WELL_Z + QD_STEP + 0.1), (21.0, WELL_Z + QD_STEP + 0.4)]
    H = sk.Hull(
        L, sheer=sh,
        keel=[(-21.0, WELL_Z + 2.2), (-20.85, 0.0), (-20.4, -2.6), (-19.0, -2.9), (16.0, -2.9), (18.6, -2.2), (19.8, -0.6), (20.4, 0.55), (21.0, 0.9)],
        bw=[(-21.0, 0.04), (-19.5, 1.2), (-16.5, 2.9), (-11.0, 3.55), (8.0, 3.55), (14.0, 3.2), (18.5, 2.0), (20.2, 1.0), (21.0, 0.5)],
        bd=[(-21.0, 0.08), (-19.5, 1.7), (-16.5, 3.3), (-11.0, 3.6), (8.0, 3.6), (14.0, 3.5), (18.5, 2.9), (20.4, 2.2), (21.0, 1.5)],
        full=[(-21.0, 1.3), (-17.0, 2.6), (-10.0, 5.0), (8.0, 5.0), (15.0, 2.8), (21.0, 2.0)],
        flare=1.6, camber=0.12, boot=0.35, strakes=0.8, lap=0.012, frame=0.55, dish=0.012, step=0.22, bot_n=11, deck_n=8, top_dz=0.3,
        sig={"bw": 1.0, "bd": 1.0, "keel": 0.4, "sheer": 0.0, "full": 1.0}, breaks=[FOC - 0.02, FOC, QD - 0.02, QD],
        holds=[(a, b, Z_FLOOR, 3.6 - HW) for (a, b) in HATCHES])

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            if hf > 0.5 and r > H.R_DECK + 2:
                return "m_ship_oxide"                 # the hold's inside: red oxide, dusted with what it carried
            return DECK
        return None
    ob = H.build(top=P1, deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", slot_fn=slots, name=VID)
    return H, ob


def hatch(H, y0, y1):
    """A coaming round the open hatch; the boards stacked on the deck beside it, the tarpaulin rolled at its after end."""
    o = []
    z = WELL_Z - 0.02
    hc = 0.72
    for side in (1, -1):
        o.append(sk.box(side * HW - 0.05, side * HW + 0.05, y0 - 0.05, y1 + 0.05, z, z + hc, P1, 0.01, "coaming", "hatches", grid=0))
        o.append(sk.box(side * HW - 0.08, side * HW + 0.08, y0 - 0.08, y1 + 0.08, z + hc - 0.04, z + hc, VARN, 0.008, "coaming_cap", "hatches", grid=0))
    for y in (y0, y1):
        o.append(sk.box(-HW - 0.05, HW + 0.05, y - 0.05, y + 0.05, z, z + hc, P1, 0.01, "coaming_end", "hatches", grid=0))
        o.append(sk.box(-HW - 0.08, HW + 0.08, y - 0.08, y + 0.08, z + hc - 0.04, z + hc, VARN, 0.008, "coaming_cap", "hatches", grid=0))
    # the hatch beams across the opening
    for y in np.linspace(y0, y1, 4)[1:-1]:
        o.append(sk.box(-HW, HW, y - 0.06, y + 0.06, z + hc - 0.22, z + hc - 0.02, "m_iron", 0.005, "hatch_beam", "hatches", grid=0))
    # the boards stacked beside the hatch on the starboard side, the tarpaulin rolled at its after end
    for k in range(5):
        zz = z + 0.02 + 0.07 * k
        dy = 0.04 * ((k * 5) % 3 - 1)
        o.append(sk.box(-3.15, -2.35, y0 + 0.3 + dy, y1 - 0.3 + dy, zz, zz + 0.065, "m_timber_tar", 0.006, "board_stack", "hatches", grid=0))
    o.append(rs.tube([(-HW + 0.1, y1 + 0.35, z + 0.22), (HW - 0.1, y1 + 0.35, z + 0.22)], 0.2, TARP, 12, name="tarp_roll", part="hatches"))
    return o


def mast_rig(H, y, h, name):
    o = []
    z0 = float(H.deck_z(y))
    o.append(sk.mast(0.0, y, z0, z0 + h, 0.2, 0.09, slot=BUFF, name=name, rake=4.0))
    tr = math.tan(math.radians(4.0))
    top = (0.0, y + h * tr, z0 + h)
    o.append(rs.revolve([(0, 0), (0.1, 0), (0.1, 0.25), (0.06, 0.3), (0, 0.31)], "Z", (top[0], top[1], top[2] + 0.02), 10, BLK, name + "_truck", "masts"))
    # the gaff with its brown sail furled on the boom (a steadying sail), the boom along the centre line aft
    zb = z0 + 2.2
    yb = y + 2.2 * tr
    o.append(rs.tube([(0.0, yb + 0.15, zb), (0.0, yb + 6.0, zb + 0.25)], 0.08, BUFF, 8, name=name + "_boom", part="masts"))
    o.append(rs.tube([(0.0, y + 9.0 * tr + 0.15, z0 + 9.0), (0.0, y + 9.0 * tr + 4.8, z0 + 10.4)], 0.07, BUFF, 8, name=name + "_gaff", part="masts"))
    furl = [(0.0, yb + 0.3 + 5.4 * t, zb + 0.18 + 0.25 * t + 0.04 * math.sin(t * 9)) for t in np.linspace(0, 1, 10)]
    o.append(rs.tube(furl, 0.17, "m_canvas_tan", 10, name=name + "_sail", part="masts"))
    for t in np.linspace(0.1, 0.9, 5):        # the gaskets round the furled sail
        p = (0.0, yb + 0.3 + 5.4 * t, zb + 0.18 + 0.25 * t)
        o.append(rs.tube([(0.0, p[1] - 0.03, p[2]), (0.0, p[1] + 0.03, p[2])], 0.19, "m_rope_dark", 10, name="gasket", part="masts"))
    o.append(sk.stay((0.0, y + 9.0 * tr + 0.2, z0 + 9.2), (0.0, yb + 5.8, zb + 0.3), r=0.01, slot="m_rope_dark", sag=0.05, name="peak_halyard"))
    # shrouds with ratlines' worth of deadeyes on the rails, a crosstree
    zc = z0 + h * 0.7
    o.append(sk.box(-0.9, 0.9, y + h * 0.7 * tr - 0.06, y + h * 0.7 * tr + 0.06, zc - 0.05, zc + 0.05, BUFF, 0.01, name + "_crosstree", "masts"))
    for side in (1, -1):
        for dy in (-0.9, 0.0, 0.9):
            yy = y + dy
            foot = (side * (float(H.bd(yy)) - 0.06), yy, float(H.sheer(yy)) + 0.95)
            o.append(sk.stay((side * 0.85, y + h * 0.7 * tr, zc), foot, r=0.013, slot="m_rope_dark", sag=0.02, name="shroud"))
            o.append(rs.revolve([(0, -0.06), (0.07, -0.05), (0.08, 0.0), (0.07, 0.05), (0, 0.06)], "Z", (foot[0], foot[1], foot[2] + 0.08), 8, "m_timber_dark", "deadeye", "masts"))
    return o


def structures(H):
    o = []
    # bulwarks with a varnished rail; a white line along the sheer is the company's secondary colour
    for (a, b) in ((FOC + 0.05, -9.6), (-9.0, 0.6), (1.2, QD - 0.05)):
        o += H.bulwark(a, b, 0.95, t=0.05, slot=P1, cap=VARN, rail=(0.14, 0.05, VARN))
    o += H.bulwark(-20.95, FOC - 0.03, 0.85, t=0.05, slot=P1, cap=VARN, rail=(0.14, 0.05, VARN))
    o += H.strake_bar(-20.0, 20.0, WELL_Z - 0.28, r=0.05, slot=P2, name="sheer_line")
    zq = float(H.sheer(QD + 1.0))
    o += sk.rail(H.edge_path(QD + 0.1, 20.8, 1, inset=0.05), h=0.95, posts=1.2, slot="m_iron_paint", rows=2, name="qd_rail")
    o += sk.rail(H.edge_path(QD + 0.1, 20.8, -1, inset=0.05), h=0.95, posts=1.2, slot="m_iron_paint", rows=2, name="qd_rail")
    o += sk.rail([(-3.4, QD + 0.05, zq), (3.4, QD + 0.05, zq)], h=0.95, posts=1.1, slot="m_iron_paint", rows=2, name="qd_front_rail")
    o += sk.rail([(-3.2, FOC - 0.05, float(H.sheer(FOC - 0.1))), (3.2, FOC - 0.05, float(H.sheer(FOC - 0.1)))], h=0.9, posts=1.0, slot="m_iron_paint", rows=2, name="foc_rail")
    o += sk.ladder(2.6, FOC + 0.3, WELL_Z, WELL_Z + FOC_STEP, w=0.45, slot="m_iron")
    o += sk.ladder(-2.6, QD - 0.3, WELL_Z, WELL_Z + QD_STEP + 0.1, w=0.45, slot="m_iron")
    for (y0, y1) in HATCHES:
        o += hatch(H, y0, y1)
    for (y, h), nm in zip(MASTS, ("foremast", "mainmast")):
        o += mast_rig(H, y, h, nm)
    o.append(sk.stay((0.0, MASTS[0][0] + 0.8, float(H.deck_z(MASTS[0][0])) + 13.8), (0.0, -20.9, float(H.sheer(-20.9)) + 0.5), r=0.013, slot="m_rope_dark", name="forestay"))
    # the fo'c'sle: the windlass, the bitts, the cat davit, the bell
    zf = float(H.sheer(-18.5))
    o.append(rs.revolve([(0, -0.9), (0.22, -0.9), (0.26, -0.4), (0.26, 0.4), (0.22, 0.9), (0, 0.9)], "X", (0.0, -18.8, zf + 0.45), 16, BLK, "windlass", "foc"))
    for side in (1, -1):
        o.append(sk.box(side * 1.0 - 0.1, side * 1.0 + 0.1, -19.1, -18.5, zf - 0.02, zf + 0.75, "m_ship_green", 0.01, "windlass_cheek", "foc"))
        o += sk.anchor_pocket(H, -19.6, WELL_Z + FOC_STEP - 0.15, side=side)
        o += sk.bollard(side * 2.6, -17.4, float(H.sheer(-17.4)), r=0.11, h=0.4, slot=BLK)
        o += sk.bollard(side * 2.7, 19.0, float(H.sheer(19.0)), r=0.11, h=0.4, slot=BLK)
        o += sk.bollard(side * 3.1, -10.0, WELL_Z, r=0.1, h=0.36, slot=BLK)
    o.append(rs.revolve([(0, 0), (0.12, 0), (0.15, 0.2), (0.0, 0.26)], "Z", (0.0, -17.0, zf + 1.0), 12, "m_brass", "bell", "foc"))
    o.append(sk.box(-0.05, 0.05, -17.05, -16.95, zf, zf + 1.05, BLK, 0.005, "bell_post", "foc"))
    # aft: the open bridge on its platform, the funnel, the skylight over the engine, the boat, the wheel, the ensign
    yb = QD + 1.4
    zbr = zq + 2.3
    o.append(sk.box(-3.4, 3.4, yb - 0.6, yb + 0.9, zbr - 0.08, zbr, DECK, 0.01, "bridge_deck", "bridge", grid=0.8))
    for sx in (-3.2, -1.0, 1.0, 3.2):
        o.append(rs.tube([(sx, yb + 0.15, zq), (sx, yb + 0.15, zbr - 0.08)], 0.06, "m_iron_paint", 8, name="bridge_pillar", part="bridge"))
    o += sk.rail([(-3.35, yb + 0.85, zbr), (-3.35, yb - 0.55, zbr), (3.35, yb - 0.55, zbr), (3.35, yb + 0.85, zbr)], h=1.05, posts=0.9, slot="m_iron_paint", rows=2,
                 name="bridge_rail")
    o.append(rs.plate([(-3.35, zbr + 0.05), (3.35, zbr + 0.05), (3.35, zbr + 1.0), (-3.35, zbr + 1.0)], 0.01, "m_canvas", "-Y", yb - 0.58, name="dodger",
                      part="bridge", chamfer=0.002, grid=0.0))
    o.append(rs.revolve([(0, 0), (0.16, 0), (0.12, 0.85), (0.2, 0.95), (0.18, 1.12), (0, 1.15)], "Z", (0.0, yb - 0.1, zbr), 14, "m_brass", "binnacle", "bridge"))
    o.append(rs.revolve([(0.4, -0.03), (0.46, -0.03), (0.46, 0.03), (0.4, 0.03)], "Y", (0.0, yb + 0.5, zbr + 1.05), 20, VARN, "wheel", "bridge"))
    o += sk.ladder(2.8, yb + 1.2, zq, zbr, w=0.45, side=1, slot="m_iron_paint")
    fy = yb + 3.3
    o += sk.funnel(0.0, fy, zq - 0.05, zq + 8.4, 0.62, 0.72, rake=7.0, slot=P1, top_slot=BLK, band=1.3, name="funnel")
    tr = math.tan(math.radians(7.0))
    n = 28
    V, F = [], []
    for zz in (zq + 4.7, zq + 6.0):
        for k in range(n):
            t = 2 * math.pi * k / n
            V.append((0.635 * math.cos(t), fy + 0.735 * math.sin(t) + (zz - zq + 0.05) * tr, zz))
    for k in range(n):
        k1 = (k + 1) % n
        F.append((k, k1, n + k1, n + k))
    o.append(rs.mesh("funnel_band", V, F, P2, "funnel", True))
    o += sk.funnel_mark("funnel_1850", (0.0, 0.0, 0.5, 0.5), 0.0, fy, zq + 5.35, 0.635, 0.735, 7.0, 1.1, z0=zq - 0.05)
    o += sk.hull_name(H, "names_small", (0.48, 0.62, 1.0, 0.9), -18.6, WELL_Z + FOC_STEP - 0.45, 2.3, 0.32)
    for side in (1, -1):        # the funnel's guys and the whistle pipe, the cowl vents for the stokehold
        o.append(sk.stay((side * 0.55, fy + 6.8 * tr, zq + 6.8), (side * 3.2, fy + 1.5, zq + 0.95), r=0.01, slot="m_iron", name="funnel_guy"))
        o += sk.vent(side * 1.7, fy - 1.2, zq, 2.2, r=0.26, face=-1, slot=WHITE, inside=RED)
    o.append(rs.tube([(0.0, fy - 0.68, zq + 2.0), (0.0, fy - 0.68 + 7.0 * tr, zq + 7.6)], 0.045, "m_brass", 8, name="steam_pipe", part="funnel"))
    o.append(rs.revolve([(0, 0), (0.07, 0), (0.07, 0.35), (0.05, 0.4), (0, 0.4)], "Z", (0.0, fy - 0.68 + 7.0 * tr, zq + 7.6), 10, "m_brass", "whistle", "funnel"))
    o.append(sk.box(-1.1, 1.1, fy + 1.4, fy + 3.6, zq - 0.02, zq + 0.55, VARN, 0.02, "skylight", "aft"))
    o.append(sk.slab(lambda x, y: zq + 0.6 + 0.25 * (1 - abs(x) / 1.2), -1.2, 1.2, fy + 1.35, fy + 3.65, 4, 4, 0.04, "glass_ship", "skylight_glass", "aft",
                     edge_slot=VARN))
    # the companion to the cabin aft, the boat on its davits, the ensign staff and the steering gear
    o.append(sk.box(-0.7, 0.7, 15.5, 16.8, zq - 0.02, zq + 1.4, VARN, 0.02, "companion", "aft"))
    o.append(sk.box(-0.8, 0.8, 15.4, 16.9, zq + 1.4, zq + 1.48, WHITE, 0.01, "companion_roof", "aft"))
    Hb = sk.Hull(5.2, sheer=[(-2.6, 0.85), (0, 0.72), (2.6, 0.82)], keel=[(-2.6, 0.55), (-2.3, 0.0), (2.3, 0.0), (2.6, 0.5)], bw=[(-2.6, 0.02), (-1.6, 0.72), (1.6, 0.72), (2.6, 0.1)],
                 bd=[(-2.6, 0.04), (-1.6, 0.85), (1.6, 0.85), (2.6, 0.2)], full=[(-2.6, 1.5), (0, 2.4), (2.6, 1.6)], flare=1.2, camber=0.0, boot=0.0, strakes=0.12, lap=0.005,
                 dish=0.0, step=0.15, bot_n=7, deck_n=5, top_dz=0.12, holds=[(-2.0, 2.0, 0.15, 0.06)])
    boat = Hb.build(top=WHITE, deck="m_timber_oak", under=WHITE, boot=WHITE, name="boat")
    boat.data.transform(__import__("mathutils").Matrix.Rotation(math.pi, 4, "Z"))
    rs.move(boat, 2.55, 13.0, zq + 1.0)
    o.append(boat)
    for dy in (-2.0, 2.0):
        o.append(rs.tube([(3.35, 13.0 + dy, zq), (3.35, 13.0 + dy, zq + 2.2), (3.0, 13.0 + dy, zq + 2.7), (2.55, 13.0 + dy, zq + 2.75)], 0.06, WHITE, 8, name="davit",
                         part="boats", fillet=0.25))
        o.append(rs.tube([(2.55, 13.0 + dy, zq + 2.7), (2.55, 13.0 + dy, zq + 1.75)], 0.01, "m_rope", 4, name="fall", part="boats"))
    o.append(sk.mast(0.0, 20.6, float(H.sheer(20.6)), float(H.sheer(20.6)) + 3.2, 0.045, 0.03, slot=VARN, name="ensign_staff"))
    fl = rs.plate([(0.0, -0.0), (1.2, -0.05), (1.15, -0.8), (0.0, -0.75)], 0.006, RED, "+X", 0.0, name="ensign", part="aft", chamfer=0.001, grid=0.0)
    fl.data.transform(__import__("mathutils").Matrix.Translation((0.0, 20.65, float(H.sheer(20.6)) + 3.1)) @ __import__("mathutils").Matrix.Rotation(math.radians(-10), 4, "Z"))
    o.append(fl)
    o.append(sk.coil(1.6, 18.0, zq + 0.02, r=0.3, turns=4, rr=0.022, slot="m_rope"))
    o.append(sk.coil(-1.5, -18.0, zf + 0.02, r=0.3, turns=4, rr=0.022, slot="m_rope"))
    o += sk.lifebuoy(3.42, QD + 3.0, zq + 0.6, side=1)
    o += sk.lifebuoy(3.42, QD + 3.0, zq + 0.6, side=-1)
    return o


def covers(H):
    o = []
    for (y0, y1) in HATCHES:
        o += sk.tarp_load(-HW - 0.1, HW + 0.1, y0 - 0.1, y1 + 0.1, WELL_Z + 0.7, 0.3, slot=TARP, name="hatch_tarp", ropes=0, sag=0.02, seed=int(abs(y0) * 7))
        for side in (1, -1):
            o.append(sk.box(side * (HW + 0.12) - 0.02, side * (HW + 0.12) + 0.02, y0, y1, WELL_Z + 0.42, WELL_Z + 0.6, "m_iron", 0.004, "batten", "covers", grid=0))
    return o


def cargo_parts(H):
    parts, entries = {}, []
    crest = WELL_Z + 1.1
    for suf, ids, slot, seed, cr, sl in (("coal", ["coal"], "m_coal", 1.7, crest, 0.62), ("ore", ["iron_ore"], "m_load_ore", 2.3, crest - 0.3, 0.72)):
        mid = f"{VID}_{suf}"
        objs = [sk.bulk_heap(-HW + 0.06, HW - 0.06, y0 + 0.06, y1 - 0.06, cr, slot, seed=seed + k, name=suf, slope=sl, base=WELL_Z - 0.4) for k, (y0, y1) in enumerate(HATCHES)]
        ob = sk.part_mesh(objs, mid)
        rs.move(ob, 0.0, 0.0, -Z_FLOOR)
        parts[mid] = ob
        entries.append({"mesh": mid, "kind": "cargo", "at": [0.0, 0.0, Z_FLOOR], "cargo": ids, "fill": "scale_z"})
    mid = f"{VID}_covers"
    parts[mid] = sk.part_mesh(covers(H), mid)
    entries.append({"mesh": mid, "kind": "cargo", "at": [0.0, 0.0, 0.0], "cargo": ["*"]})
    return parts, entries


def build(args):
    sk.init()
    H, body = hull()
    pieces = [p for p in structures(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    zq = float(H.sheer(QD + 1.0))
    yb = QD + 1.4
    fy = yb + 3.3
    tr = math.tan(math.radians(7.0))
    anchors = {"bow": [0.0, -20.9, 0.0], "stern": [0.0, 20.4, 0.0], "funnel_main": [0.0, fy + 8.4 * tr, zq + 8.4], "prop_main": [0.0, 19.4, -2.0],
               "light_mast": [0.0, MASTS[0][0] + 0.9, float(H.deck_z(MASTS[0][0])) + 15.6], "light_port": [3.4, yb - 0.5, zq + 3.5], "light_starboard": [-3.4, yb - 0.5, zq + 3.5],
               "helm": [0.0, yb + 0.9, zq + 2.3], "soot_funnel": [0.0, fy + 8.4 * tr, zq + 8.4], "whistle": [0.0, fy - 0.68 + 7.4 * tr, zq + 8.0]}
    info = dict(length=42.0, beam=7.2, draught=2.9, draught_empty=1.2, freeboard=WELL_Z, max_speed_kmh=16, era=1860, era_to=1935, capacity_t=300,
                cargo=["coal", "iron_ore", "grain", "goods", "steel", "wood", "planks"], waters=["river", "sea"], paint_default="#1c1d1f")
    notes = ("Iron screw collier of about 1870 (1860-1935): coal smoke from funnel_main, thick and dark under way, a white plume from the whistle. "
             "Cargo parts by cargo id: _coal, _ore (open hatches, fill scale_z), _covers for every other load.")
    rust = [(-19.6, WELL_Z + FOC_STEP - 0.3, s, 1.6) for s in (1, -1)] + [(y, WELL_Z + 0.6, s, 1.2) for y in np.arange(-15.0, 7.0, 2.6) for s in (1, -1)] + \
        [(y, zq + 0.5, s, 1.4) for y in (10.0, 14.0, 18.0) for s in (1, -1)]
    parts, entries = cargo_parts(H)
    return sk.export(VID, body, parts, entries, anchors, info, notes, age=0.7, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=rust, scuffs=[(-16.0, 16.0, 0.1, WELL_Z + 0.3)], strength=1.0), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
