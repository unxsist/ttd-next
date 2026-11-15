"""ship_coaster_1935_a: a riveted motor coaster of about 1937, the short-sea workhorse of coal, grain, timber and steel (1935-1975).

    tools/buildpc/bl.sh ships art/blender/ships/coaster.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/coaster.py -- --local

58 m, 9.5 m beam, 750 t. A raised fo'c'sle and a raised poop are steps in the sheer of the one hull loft (their bulkheads are
the loft's own faces), the well deck between them with two hatches under tarpaulins, battens and wedges; a fore mast and a
main mast (between the hatches, on its mast house), each with a derrick lowered into its crutch and a steam winch at its foot;
aft the bridge house: accommodation on the poop, the wheelhouse over it with its wings, a short motor-ship funnel with the
company's band, two lifeboats on radial davits. Hull livery m_hull_paint (black here), boot topping, red antifouling.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_coaster_1935_a"
L = 58.0
FOC = -21.5           # the fo'c'sle's after bulkhead
POOP = 14.5           # the poop's fore bulkhead
WELL_Z = 1.55         # the well deck at midships, above the loaded waterline
STEP = 2.25           # fo'c'sle and poop decks stand this much above the well deck
HATCHES = [(-18.8, -8.2), (-3.4, 11.6)]
MASTS = [(-20.3, 13.5), (-5.8, 12.5)]
WHITE, BUFF, BLK, RED, DECK, GREEN, GREY, OAK = "m_ship_white", "m_ship_buff", "m_ship_black", "m_ship_red", "m_ship_deck", "m_ship_green", "m_ship_grey", "m_timber_oak"
VARN, P1, P2, TARP = "m_paint_boat_varnish", "m_hull_paint", "m_hull_paint2", "m_timber_tar_tarp"
M = dict(tank=False)


def hull():
    sh = [(-29.0, WELL_Z + STEP + 1.1), (-26.0, WELL_Z + STEP + 0.55), (FOC - 0.02, WELL_Z + STEP + 0.15), (FOC, WELL_Z + 0.35), (-10.0, WELL_Z + 0.02), (0.0, WELL_Z),
          (POOP - 0.02, WELL_Z + 0.2), (POOP, WELL_Z + STEP + 0.2), (29.0, WELL_Z + STEP + 0.45)]
    H = sk.Hull(
        L, sheer=sh,
        keel=[(-29.0, WELL_Z + 2.5), (-28.7, 0.0), (-27.6, -3.2), (-25.5, -3.8), (22.0, -3.8), (25.5, -3.1), (27.2, -1.2), (27.9, 0.3), (29.0, 0.8)],
        bw=[(-29.0, 0.05), (-27.0, 1.3), (-23.0, 3.6), (-17.0, 4.6), (-10.0, 4.75), (12.0, 4.75), (19.0, 4.4), (24.5, 3.2), (27.5, 1.6), (29.0, 0.6)],
        bd=[(-29.0, 0.12), (-27.0, 2.2), (-23.0, 4.2), (-17.0, 4.72), (-10.0, 4.75), (12.0, 4.75), (19.0, 4.6), (24.5, 4.05), (27.5, 3.2), (29.0, 2.3)],
        full=[(-29.0, 1.4), (-24.0, 2.6), (-14.0, 6.0), (10.0, 6.0), (22.0, 3.0), (29.0, 2.2)],
        flare=1.8, camber=0.16, boot=0.45, strakes=0.95, lap=0.012, frame=0.6, dish=0.011, step=0.25, bot_n=11, deck_n=6, top_dz=0.32,
        sig={"bw": 1.2, "bd": 1.2, "keel": 0.5, "sheer": 0.0, "full": 1.2}, breaks=[FOC - 0.02, FOC, POOP - 0.02, POOP])
    def slots(ym, zm, r):
        if r >= H.R_DECK and (ym < FOC - 0.01 or ym > POOP + 0.01):
            return "m_timber_deck"                     # the fo'c'sle and poop decks: pine, scrubbed
        return None
    ob = H.build(top="m_hull_paint", deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", slot_fn=slots, name=VID)
    return H, ob


def hatch(H, y0, y1, w=2.8, hc=0.85):
    """A hatch: steel coaming, the boards under a tarpaulin with battens and wedges; a little rust run from each cleat."""
    o = []
    z = WELL_Z - 0.02
    o.append(sk.box(-w - 0.06, w + 0.06, y0 - 0.06, y1 + 0.06, z, z + hc, "m_hull_paint", 0.012, "coaming", "hatches"))
    o.append(sk.box(-w - 0.12, w + 0.12, y0 - 0.12, y1 + 0.12, z + hc - 0.06, z + hc, "m_hull_paint", 0.008, "coaming_lip", "hatches"))
    o += sk.tarp_load(-w - 0.02, w + 0.02, y0 - 0.02, y1 + 0.02, z + hc, 0.28, slot=TARP, name="hatch_tarp", ropes=0, sag=0.02, seed=int(y0 * 3) % 97)
    for side in (1, -1):
        o.append(sk.box(side * (w + 0.08) - 0.025, side * (w + 0.08) + 0.025, y0, y1, z + hc - 0.3, z + hc - 0.12, sk.IRON, 0.005, "batten", "hatches"))
        for yy in np.arange(y0 + 0.4, y1, 0.9):
            o.append(sk.box(side * (w + 0.06) - 0.06 * (1 - side) / 2 - 0.0, side * (w + 0.06) + 0.06 * (1 + side) / 2, yy - 0.06, yy + 0.06, z + hc - 0.34, z + hc - 0.1,
                            "m_hull_paint", 0.005, "cleat", "hatches"))
    for yy in np.linspace(y0 + 1.2, y1 - 1.2, max(2, int((y1 - y0) / 3.0))):     # locking bars across the tarpaulin, the hatch's rhythm from the air
        o.append(rs.tube([(-w - 0.08, yy, z + hc - 0.12), (-w + 0.2, yy, z + hc + 0.2), (w - 0.2, yy, z + hc + 0.2), (w + 0.08, yy, z + hc - 0.12)], 0.035, "m_ship_black", 6,
                         name="hatch_bar", part="hatches", fillet=0.15))
    return o


def mast_rig(H, y, h, derrick_to, name):
    o = []
    z0 = float(H.deck_z(y))
    o.append(sk.mast(0.0, y, z0, z0 + h, 0.24, 0.11, slot=BUFF, name=name))
    o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 0.3), (0.08, 0.35), (0, 0.36)], "Z", (0.0, y, z0 + h + 0.02), 10, BLK, name + "_truck", "masts"))
    # the derrick: heel on the mast at 1.4 m, its head down into a crutch over the hatch
    yh, zh = derrick_to
    o.append(rs.tube([(0.0, y + 0.3, z0 + 1.4), (0.0, yh, zh)], 0.12, BUFF, 10, name=name + "_derrick", part="masts"))
    o.append(rs.tube([(0.0, yh, WELL_Z + 0.85), (0.0, yh, zh - 0.12)], 0.07, BUFF, 8, name=name + "_crutch_post", part="masts"))
    o.append(sk.box(-0.25, 0.25, yh - 0.07, yh + 0.07, zh - 0.18, zh - 0.08, BUFF, 0.01, name + "_crutch", "masts"))
    o.append(sk.stay((0.0, y, z0 + h - 0.5), (0.0, yh, zh + 0.1), r=0.012, slot="m_rope_dark", sag=0.1, name=name + "_topping"))
    # shrouds to the bulwarks, a crosstree
    o.append(sk.box(-1.0, 1.0, y - 0.08, y + 0.08, z0 + h * 0.72 - 0.06, z0 + h * 0.72 + 0.06, BUFF, 0.01, name + "_crosstree", "masts"))
    for side in (1, -1):
        for dy in (-0.8, 0.8):
            yy = y + dy
            o.append(sk.stay((side * 0.9, y, z0 + h * 0.72), (side * (float(H.bd(yy)) - 0.08), yy, float(H.sheer(yy)) + 1.0), r=0.014, slot=sk.IRON, sag=0.03, name="shroud"))
    # the winch at the mast's foot (a steam winch: two cylinders, a drum, warping ends)
    wy = y + (0.9 if derrick_to[0] > y else -0.9)
    o.append(sk.box(-0.9, 0.9, wy - 0.45, wy + 0.45, z0 - 0.02, z0 + 0.18, GREEN, 0.01, "winch_bed", "winches"))
    o.append(rs.revolve([(0, -0.55), (0.32, -0.55), (0.32, 0.55), (0, 0.55)], "X", (0.0, wy, z0 + 0.6), 16, GREEN, "winch_drum", "winches"))
    for sx in (-1, 1):
        o.append(rs.revolve([(0, 0.0), (0.2, 0.0), (0.12, 0.25), (0.12, 0.35), (0.22, 0.45), (0, 0.45)], "X", (sx * 0.62, wy, z0 + 0.6), 14, GREEN, "warping_end", "winches") if sx > 0 else
                 rs.revolve([(0, -0.45), (0.22, -0.45), (0.12, -0.35), (0.12, -0.25), (0.2, 0.0), (0, 0.0)], "X", (-0.62, wy, z0 + 0.6), 14, GREEN, "warping_end", "winches"))
        o.append(rs.revolve([(0, 0), (0.13, 0), (0.13, 0.45), (0, 0.45)], "Z", (sx * 0.5, wy - 0.25, z0 + 0.18), 12, GREEN, "winch_cyl", "winches"))
    return o


def structures(H):
    o = []
    # bulwarks: the well deck's, with freeing ports (gaps) and a rail; the fo'c'sle's and poop's, higher
    for (a, b) in ((FOC + 0.05, -14.0), (-13.4, -1.0), (-0.4, 7.0), (7.6, POOP - 0.05)):
        o += H.bulwark(a, b, 1.0, t=0.05, slot="m_hull_paint", cap=P2, rail=(0.16, 0.04, P2))
    o += H.bulwark(-28.95, FOC - 0.03, 0.9, t=0.05, slot="m_hull_paint", cap=P2, rail=(0.16, 0.04, P2))
    zp = float(H.sheer(POOP + 1.0))
    o += sk.rail(H.edge_path(POOP + 0.1, 28.8, 1, inset=0.05), h=1.0, posts=1.4, slot=WHITE, rows=3, name="poop_rail")
    o += sk.rail(H.edge_path(POOP + 0.1, 28.8, -1, inset=0.05), h=1.0, posts=1.4, slot=WHITE, rows=3, name="poop_rail")
    o += sk.rail([(-4.6, POOP + 0.05, zp), (-2.8, POOP + 0.05, zp)], h=1.0, posts=0.9, slot=WHITE, rows=3, name="poop_front_rail")
    o += sk.rail([(2.8, POOP + 0.05, zp), (4.6, POOP + 0.05, zp)], h=1.0, posts=0.9, slot=WHITE, rows=3, name="poop_front_rail")
    o += sk.rail([(-4.5, FOC - 0.05, float(H.sheer(FOC - 0.1))), (4.5, FOC - 0.05, float(H.sheer(FOC - 0.1)))], h=1.0, posts=1.0, slot=WHITE, rows=3, name="foc_rail")
    # ladders from the well deck up to the fo'c'sle and the poop
    o += sk.ladder(3.6, FOC + 0.35, WELL_Z + 0.3, WELL_Z + STEP + 0.2, w=0.5, slot=WHITE)
    o += sk.ladder(-3.6, POOP - 0.35, WELL_Z + 0.2, WELL_Z + STEP + 0.2, w=0.5, slot=WHITE)
    if M["tank"]:
        o += tank_deck(H)
    else:
        for (y0, y1) in HATCHES:
            o += hatch(H, y0, y1)
    o += mast_rig(H, MASTS[0][0], MASTS[0][1], (-11.0, WELL_Z + 2.6), "foremast")
    # the main mast stands on its mast house between the hatches
    o.append(sk.box(-1.6, 1.6, -7.2, -4.2, WELL_Z - 0.02, WELL_Z + 1.9, WHITE, 0.03, "mast_house", "masts"))
    o.append(sk.box(-1.65, 1.65, -7.25, -4.15, WELL_Z + 1.9, WELL_Z + 1.98, DECK, 0.01, "mast_house_top", "masts"))
    for side in (1, -1):
        o.append(sk.box(side * 1.6 - 0.02, side * 1.6 + 0.02, -6.3, -5.1, WELL_Z + 0.05, WELL_Z + 1.75, GREY, 0.01, "mh_door", "masts"))
    o += mast_rig(H, MASTS[1][0], MASTS[1][1], (5.0, WELL_Z + 2.6), "mainmast")
    o.append(sk.stay((0.0, MASTS[0][0], float(H.deck_z(MASTS[0][0])) + 13.0), (0.0, -28.9, float(H.sheer(-28.9)) + 0.9), r=0.014, slot=sk.IRON, name="forestay"))
    o.append(sk.stay((0.0, MASTS[0][0], float(H.deck_z(MASTS[0][0])) + 12.6), (0.0, MASTS[1][0], float(H.deck_z(MASTS[1][0])) + 12.0), r=0.012, slot=sk.IRON, sag=0.3, name="triatic"))
    # the fo'c'sle: windlass, bitts, the anchor cables to the hawse pipes, a small store hatch, the bell
    zf = float(H.sheer(-25.0))
    o.append(sk.box(-1.3, 1.3, -25.6, -24.4, zf - 0.02, zf + 0.25, GREEN, 0.01, "windlass_bed", "foc"))
    o.append(rs.revolve([(0, -1.2), (0.28, -1.2), (0.32, -0.6), (0.32, 0.6), (0.28, 1.2), (0, 1.2)], "X", (0.0, -25.0, zf + 0.6), 16, GREEN, "windlass", "foc"))
    for side in (1, -1):
        o.append(rs.revolve([(0, 0), (0.38, 0), (0.38, 0.12), (0.34, 0.16), (0, 0.16)], "X", (side * 0.8, -25.0, zf + 0.6), 18, GREEN, "gypsy", "foc"))
        o.append(rs.tube([(side * 0.8, -25.5, zf + 0.25), (side * 1.4, -26.6, zf + 0.02)], 0.06, sk.IRON, 6, name="cable", part="foc"))
        o += sk.anchor_pocket(H, -27.0, WELL_Z + STEP - 0.2, side=side)
        o += sk.bollard(side * 3.0, -22.6, float(H.sheer(-22.6)), r=0.13, h=0.45, slot=BLK)
        o += sk.bollard(side * 3.6, 27.0, float(H.sheer(27.0)), r=0.13, h=0.45, slot=BLK)
        o += sk.bollard(side * 4.0, -12.5, WELL_Z, r=0.12, h=0.42, slot=BLK)
        o += sk.bollard(side * 4.0, 8.6, WELL_Z, r=0.12, h=0.42, slot=BLK)
    o.append(sk.box(-0.7, 0.7, -23.4, -22.5, zf - 0.02, zf + 0.5, GREEN, 0.01, "store_hatch", "foc"))
    # the bridge house on the poop: accommodation, the wheelhouse over it, its wings; the funnel; the boats
    yb0, yb1 = POOP + 1.6, POOP + 8.8
    o += sk.house(-3.7, 3.7, yb0, yb1, zp, zp + 2.35, slot=WHITE, roof="m_timber_deck", r=0.2, name="accom", roof_lip=0.1)
    for side in (1, -1):
        for yy in np.arange(yb0 + 0.8, yb1 - 0.5, 1.25):
            o += sk.porthole(3.71, yy, zp + 1.5, r=0.19, side=side, slot_rim="m_brass")
        o.append(sk.box(side * 3.7 - 0.02, side * 3.7 + 0.03, yb0 + 0.4, yb0 + 1.25, zp + 0.08, zp + 2.0, "m_timber_dark", 0.01, "door", "accom"))
    o += sk.window_row_y(yb0, -3.0, 3.0, zp + 1.25, zp + 1.85, 4, toward=-1, frame=WHITE, gap=0.6, r=0.06)
    zw = zp + 2.47
    o += sk.wheelhouse(-3.0, 3.0, yb0 + 0.2, yb0 + 3.4, zw, wall=1.12, glass=0.95, wall_slot=VARN, frame=WHITE, roof=WHITE, rake=0.0, panes=(6, 3), door_side=1,
                       gear=("horn", "searchlight"), name="wh")
    for side in (1, -1):
        # the wing: a platform out to the ship's side with a dodger
        o.append(sk.box(min(side * 3.0, side * 4.65), max(side * 3.0, side * 4.65), yb0 + 0.2, yb0 + 1.6, zw - 0.02, zw + 0.06, DECK, 0.01, "wing", "bridge"))
        o.append(sk.box(min(side * 4.6, side * 4.68), max(side * 4.6, side * 4.68), yb0 + 0.2, yb0 + 1.6, zw + 0.06, zw + 1.1, WHITE, 0.008, "dodger", "bridge"))
        o.append(sk.box(min(side * 3.0, side * 4.68), max(side * 3.0, side * 4.68), yb0 + 0.17, yb0 + 0.23, zw + 0.06, zw + 1.1, WHITE, 0.008, "dodger_front", "bridge"))
        o.append(rs.tube([(side * 4.3, yb0 + 1.0, zw - 0.02), (side * 4.3, yb0 + 1.0, zp + 0.02)], 0.05, WHITE, 6, name="wing_post", part="bridge"))
        # the lantern boards for the side lights
        o.append(sk.box(min(side * 4.5, side * 4.62), max(side * 4.5, side * 4.62), yb0 + 0.25, yb0 + 0.85, zw + 1.1, zw + 1.45, GREEN if side < 0 else RED, 0.005, "light_board", "bridge"))
    o.append(sk.mast(0.0, yb0 + 2.4, zw + 2.12, zw + 5.2, 0.06, 0.04, slot=WHITE, name="signal_mast"))
    o.append(rs.revolve([(0, 0), (0.14, 0), (0.14, 0.22), (0.18, 0.25), (0, 0.3)], "Z", (0.0, yb0 + 0.9, zw + 2.14), 12, "m_brass", "compass", "bridge"))
    fy = yb1 + 1.8
    o += sk.funnel(0.0, fy, zp + 0.1, zp + 6.0, 1.05, 1.5, rake=9.0, slot=P1, top_slot=BLK, band=0.7, name="funnel")
    tr = math.tan(math.radians(9.0))
    band = []
    for zz0, zz1, sl in ((zp + 3.2, zp + 4.7, P2),):
        n = 28
        V, F = [], []
        for zz in (zz0, zz1):
            for k in range(n):
                t = 2 * math.pi * k / n
                V.append((1.075 * math.cos(t), fy + 1.525 * math.sin(t) + (zz - zp - 0.1) * tr, zz))
        for k in range(n):
            k1 = (k + 1) % n
            F.append((k, k1, n + k1, n + k))
        bm = rs.mesh("funnel_band", V, F, sl, "funnel", True)
        band.append(bm)
    o += band
    for side in (1, -1):
        o += sk.vent(side * 2.6, fy + 0.8, zp, 1.6, r=0.2, face=-1, slot=WHITE, inside=RED)
        # the boats on radial davits, either side of the funnel
        by = fy + 2.6
        bz = zp + 1.6
        Hb = sk.Hull(6.4, sheer=[(-3.2, 0.95), (0, 0.8), (3.2, 0.95)], keel=[(-3.2, 0.6), (-2.9, 0.0), (2.9, 0.0), (3.2, 0.6)], bw=[(-3.2, 0.02), (-2.0, 0.85), (2.0, 0.85), (3.2, 0.02)],
                     bd=[(-3.2, 0.04), (-2.0, 1.0), (2.0, 1.0), (3.2, 0.04)], full=[(-3.2, 1.5), (0, 2.4), (3.2, 1.5)], flare=1.2, camber=0.02, boot=0.0, strakes=0.0, dish=0.0,
                     step=0.18, bot_n=7, deck_n=3, top_dz=0.25)
        bt = Hb.build(top=WHITE, deck="m_canvas", under=WHITE, boot=WHITE, name="lifeboat")
        rs.move(bt, side * 3.5, by, bz)
        o.append(bt)
        for dy in (-2.4, 2.4):
            o.append(rs.tube([(side * 4.3, by + dy, zp), (side * 4.3, by + dy, zp + 2.4), (side * 4.0, by + dy, zp + 3.1), (side * 3.5, by + dy, zp + 3.2)], 0.07, WHITE, 8,
                             name="davit", part="boats", fillet=0.3))
            o.append(rs.tube([(side * 3.5, by + dy, zp + 3.15), (side * 3.5, by + dy, bz + 0.9)], 0.01, "m_rope", 4, name="fall", part="boats"))
    # the ensign staff, a coil or two
    o.append(sk.mast(0.0, 28.6, float(H.sheer(28.6)), float(H.sheer(28.6)) + 3.5, 0.05, 0.03, slot=OAK, name="ensign_staff"))
    o.append(sk.coil(2.0, 26.0, float(H.sheer(26.0)), r=0.35, turns=4, rr=0.025, slot="m_rope"))
    o.append(sk.coil(-1.8, -24.0, float(H.sheer(-24.0)), r=0.35, turns=4, rr=0.025, slot="m_rope"))
    o += H.strake_bar(-26.0, 27.5, WELL_Z - 0.35, r=0.07, slot=P2, name="rubbing")
    # the house mark on the band (2d's funnel_1935, item 1), the name at the bow, name and port at the stern
    o += sk.funnel_mark("funnel_1935", (0.0, 0.0, 0.5, 0.5), 0.0, fy, zp + 3.95, 1.075, 1.525, 9.0, 1.25, z0=zp + 0.1)
    nm = NAMES[VID]
    o += sk.hull_name(H, "names_coaster1935", nm[0], -25.2, WELL_Z + STEP - 0.55, 2.8, 0.45)
    o += sk.hull_name(H, "names_coaster1935", nm[1], 25.6, WELL_Z + STEP - 0.6, 2.2, 0.7)
    return o


def tank_deck(H):
    """The tanker's well deck: trunks over the tanks (either side of the pump room under the main mast), domes, ullage
    lids, vents, the cargo lines and the manifold, and the flying catwalk from the fo'c'sle to the poop at their height."""
    o = []
    z = WELL_Z - 0.02
    for (a, b) in ((FOC + 0.6, -7.6), (-3.8, POOP - 0.6)):
        zt = z + 0.7
        o.append(sk.box(-3.2, 3.2, a, b, z, zt, P1, 0.03, "trunk", "tank", grid=1.2))
        o.append(sk.box(-3.23, 3.23, a - 0.03, b + 0.03, zt, zt + 0.04, DECK, 0.01, "trunk_top", "tank", grid=1.2))
        for k, y in enumerate(np.linspace(a + 1.5, b - 1.5, max(2, int((b - a) / 4.2)))):
            o.append(rs.revolve([(0, 0), (0.75, 0), (0.75, 0.6), (0.8, 0.6), (0.8, 0.66), (0.45, 0.8), (0, 0.81)], "Z", (1.6 * (1 if k % 2 else -1), y, zt + 0.02), 24,
                                WHITE, "dome", "tank"))
            for sx in (-1.0, 1.0):
                o.append(rs.revolve([(0, 0), (0.24, 0), (0.24, 0.12), (0.2, 0.16), (0, 0.17)], "Z", (sx * 2.5, y + 1.1, zt + 0.02), 14, BLK, "ullage", "tank"))
            if k % 2 == 0:
                o.append(rs.revolve([(0, 0), (0.08, 0), (0.08, 2.2), (0.16, 2.26), (0.16, 2.5), (0, 2.55)], "Z", (-2.6, y - 1.0, zt), 10, RED, "vent", "tank"))
        for xp in (-0.6, 0.0, 0.6):
            o.append(rs.tube([(xp, a + 0.3, zt + 0.2), (xp, b - 0.3, zt + 0.2)], 0.09, BLK, 10, name="cargo_line", part="tank"))
    ym = 2.5
    for side in (1, -1):
        o.append(rs.tube([(0.0, ym, z + 0.9), (side * 3.4, ym, z + 0.9), (side * 4.3, ym, z + 0.6)], 0.1, BLK, 10, name="manifold", part="tank", fillet=0.3))
        for xv in (1.2, 2.4):
            o.append(rs.revolve([(0.0, -0.02), (0.22, -0.02), (0.22, 0.02), (0.0, 0.02)], "Y", (side * xv, ym, z + 1.3), 16, RED, "valve_wheel", "tank"))
            o.append(rs.tube([(side * xv, ym, z + 0.9), (side * xv, ym, z + 1.3)], 0.035, BLK, 6, name="valve_spindle", part="tank"))
    # the flying catwalk at the fo'c'sle's and poop's height
    zc = WELL_Z + STEP + 0.1
    o.append(sk.box(-0.45, 0.45, FOC - 0.2, POOP + 0.2, zc - 0.06, zc, GREY, 0.006, "catwalk", "catwalk", grid=0.8))
    for y in np.arange(FOC + 1.0, POOP, 3.0):
        o.append(rs.tube([(0.0, y, z), (0.0, y, zc - 0.06)], 0.07, WHITE, 8, name="catwalk_post", part="catwalk"))
    for side in (1, -1):
        o += sk.rail([(side * 0.43, FOC - 0.2, zc), (side * 0.43, POOP + 0.2, zc)], h=1.0, posts=1.5, slot=WHITE, rows=2, name="catwalk_rail")
    return o


def deck_timber(H, seed=4):
    """Sawn timber as deck cargo, the coaster's classic load: strapped bundles stowed over the hatches and the well deck up to a
    man's height over the bulwarks, chained down."""
    import random
    rnd = random.Random(seed)
    o = []
    for (a, b) in ((FOC + 0.4, -7.5), (-3.9, POOP - 0.4)):
        o.append(sk.box(-4.3, 4.3, a, b, WELL_Z - 0.02, WELL_Z + 1.15, "m_load_planks", 0.02, "timber_fill", "load", grid=1.2))
        y = a
        while y < b - 1.0:
            Lb = min(rnd.uniform(3.6, 4.8), b - y)
            for i in range(8):
                x0 = -4.3 + i * 1.075
                if rnd.random() < 0.12:
                    continue
                h = rnd.uniform(0.62, 0.8)
                bx = sk.box(x0 + 0.01, x0 + 1.06, y + 0.02, y + Lb - 0.02, WELL_Z + 1.15, WELL_Z + 1.15 + h, "m_load_planks", 0.012, "bundle", "load", grid=0)
                rs.set_tone(bx, rnd.uniform(0.0, 0.14))
                o.append(bx)
                for yb in (y + 0.5, y + Lb - 0.5):
                    o.append(sk.box(x0 + 0.005, x0 + 1.065, yb, yb + 0.04, WELL_Z + 1.14, WELL_Z + 1.16 + h, BLK, 0.002, "strap", "load", grid=0))
            y += Lb
        for yb in np.arange(a + 1.5, b, 3.0):
            o.append(rs.tube([(-4.5, yb, WELL_Z + 1.0), (-4.0, yb, WELL_Z + 2.0), (4.0, yb, WELL_Z + 2.0), (4.5, yb, WELL_Z + 1.0)], 0.02, sk.IRON, 4, name="chain", part="load"))
    return o


NAMES = {"ship_coaster_1935_a": ((0.0, 0.1, 0.55, 0.38), (0.55, 0.1, 1.0, 0.38)), "ship_coaster_1935_tank_a": ((0.0, 0.38, 0.55, 0.62), (0.55, 0.38, 1.0, 0.62))}
VARIANTS = {
    "ship_coaster_1935_a": dict(tank=False, paint="#1c1d1f", notes="Riveted motor coaster of about 1937. Diesel smoke from funnel_main (grey, thin; black when starting)."),
    "ship_coaster_1935_tank_a": dict(tank=True, paint="#1c1d1f",
                                     notes="Riveted coastal tanker of about 1937 on the coaster's hull: trunk deck with domes, cargo lines and manifold, the pump room under "
                                           "the main mast, a flying catwalk from fo'c'sle to poop. Diesel smoke from funnel_main."),
}


def build(args):
    global VID
    only = str(args.get("only", "")).split(",") if args.get("only") else list(VARIANTS)
    for vid in only:
        VID = vid
        M["tank"] = VARIANTS[vid]["tank"]
        build_one(args, VARIANTS[vid])


def build_one(args, v):
    sk.init()
    H, body = hull()
    pieces = [p for p in structures(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    zp = float(H.sheer(POOP + 1.0))
    tr = math.tan(math.radians(9.0))
    fy = POOP + 8.8 + 1.8
    anchors = {"bow": [0.0, -28.8, 0.0], "stern": [0.0, 28.0, 0.0], "funnel_main": [0.0, fy + 5.9 * tr, zp + 6.0], "prop_main": [0.0, 27.0, -2.6],
               "light_mast": [0.0, MASTS[0][0], float(H.deck_z(MASTS[0][0])) + 13.6], "light_port": [4.6, POOP + 2.15, zp + 3.75], "light_starboard": [-4.6, POOP + 2.15, zp + 3.75],
               "helm": [0.0, POOP + 2.6, zp + 3.9], "soot_funnel": [0.0, fy + 5.9 * tr, zp + 6.0], "whistle": [0.0, fy - 1.0, zp + 5.6]}
    info = dict(length=58.0, beam=9.5, draught=3.8, draught_empty=1.6, freeboard=WELL_Z, max_speed_kmh=22, era=1935, era_to=1975, capacity_t=750,
                cargo=["oil", "fuel"] if M["tank"] else ["coal", "iron_ore", "grain", "flour", "wood", "planks", "pulp", "steel", "goods", "paper"],
                waters=["river", "sea"], paint_default=v["paint"])
    notes = v["notes"]
    parts, entries = {}, []
    if not M["tank"]:
        mid = VID + "_timber"
        parts[mid] = sk.part_mesh([p for p in deck_timber(H) if p is not None], mid)
        entries.append({"mesh": mid, "kind": "cargo", "at": [0.0, 0.0, 0.0], "cargo": ["wood", "planks", "pulp"]})
    if args.get("local") or sk.LOCAL:
        sk.local_shot(VID, [body], views=str(args.get("views", "q,side,front,top")).split(","))
        return
    rust = [(-27.0, WELL_Z + STEP - 0.4, s, 2.2) for s in (1, -1)] + [(y, WELL_Z + 0.9, s, 1.6) for y in np.arange(-19.0, 14.0, 2.9) for s in (1, -1)] + \
        [(y, zp + 0.9, s, 2.0) for y in (17.0, 21.0, 25.0) for s in (1, -1)]
    return sk.export(VID, body, parts, entries, anchors, info, notes, age=0.7, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=rust, scuffs=[(-20.0, 20.0, 0.2, WELL_Z + 0.4)], strength=1.0), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
