"""ship_bulk_1960_a and ship_bulk_1960_tank_a: a welded motor coaster of about 1962, engines and house aft, for 1,500 t of
bulk (1960-2040), and the product tanker on the same hull.

    tools/buildpc/bl.sh ships art/blender/ships/bulk.py [-- --only=ship_bulk_1960_a] [--noexport]

72 m, 11.2 m beam, 4.4 m loaded, 1.9 m light. A raked flared bow with a short fo'c'sle, one long box hold under folding
steel hatch covers (gearless: it loads under the shore's grabs and spouts), the poop aft with a three-tier white house, the
wheelhouse with its wings and wrap-round windows, the radar mast, a squared motor-ship funnel in the company's colours with a
black top, a lifeboat in gravity davits and the liferaft canisters. Welded plating, a knuckle line along the topsides.

Cargo parts (dry ship; chosen by cargo id): _coal, _ore, _grain (heaps in the open hold, fill scale_z), _covers (closed for
every other load). The tanker has a pipe deck instead: cargo lines, manifold with a hose crane, catwalk, vents.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
from mathutils import Matrix  # noqa: E402

VID = "ship_bulk_1960_a"
M = dict(tank=False)
L = 72.0
DECK_Z = 2.0             # the main deck above the loaded waterline
FOC = -29.5
POOP = 21.0
STEP = 2.3
HOLD = (-27.6, 19.2)
HW = 3.9                 # hatch half-width
Z_FLOOR = -3.8
P1, P2, BLK, WHITE, DECK, GREY, RED = "m_hull_paint", "m_hull_paint2", "m_ship_black", "m_ship_white", "m_ship_deck", "m_ship_grey", "m_ship_red"


def hull():
    sh = [(-36.0, DECK_Z + STEP + 0.9), (-33.0, DECK_Z + STEP + 0.35), (FOC - 0.02, DECK_Z + STEP), (FOC, DECK_Z + 0.15), (-15.0, DECK_Z), (POOP - 0.02, DECK_Z + 0.05),
          (POOP, DECK_Z + STEP), (36.0, DECK_Z + STEP + 0.15)]
    holds = [] if M["tank"] else [(HOLD[0], HOLD[1], Z_FLOOR, 5.6 - HW)]
    H = sk.Hull(
        L, sheer=sh,
        keel=[(-36.0, DECK_Z + 3.5), (-35.6, 1.5), (-35.0, -2.0), (-33.4, -4.4), (28.0, -4.4), (32.0, -3.4), (34.6, -1.0), (35.6, 1.0), (36.0, 1.9)],
        bw=[(-36.0, 0.05), (-34.0, 1.7), (-29.0, 4.6), (-22.0, 5.55), (20.0, 5.55), (27.0, 5.0), (32.5, 3.4), (35.4, 1.8), (36.0, 1.2)],
        bd=[(-36.0, 0.25), (-34.0, 2.8), (-29.0, 5.3), (-22.0, 5.6), (20.0, 5.6), (27.0, 5.55), (32.5, 5.0), (35.4, 4.0), (36.0, 3.3)],
        full=[(-36.0, 1.5), (-30.0, 3.0), (-20.0, 7.0), (18.0, 7.0), (28.0, 3.2), (36.0, 2.2)],
        flare=2.2, camber=0.14, boot=0.6, strakes=1.8, lap=0.004, frame=0.7, dish=0.004, step=0.3, bot_n=12, deck_n=8, top_dz=0.4,
        sig={"bw": 1.5, "bd": 1.5, "keel": 0.6, "sheer": 0.0, "full": 1.5}, breaks=[FOC - 0.02, FOC, POOP - 0.02, POOP], holds=holds)

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            if hf > 0.5 and r > H.R_DECK + 2:
                return "m_hull_black"
            return DECK if FOC < ym < POOP else "m_ship_green"
        return None
    ob = H.build(top=P1, deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", slot_fn=slots, name=VID)
    return H, ob


def house(H):
    """The house aft: two tiers of accommodation, the wheelhouse with wings, the radar mast, the funnel, the boat."""
    o = []
    zp = float(H.sheer(POOP + 2.0))
    y0, y1 = POOP + 1.2, POOP + 10.5
    hw = 4.6
    o += sk.house(-hw, hw, y0, y1, zp, zp + 2.55, slot=WHITE, roof=DECK, r=0.35, name="house1", roof_lip=0.12)
    z2 = zp + 2.67
    o += sk.house(-hw + 0.4, hw - 0.4, y0 + 0.8, y1 - 1.4, z2, z2 + 2.5, slot=WHITE, roof=DECK, r=0.35, name="house2", roof_lip=0.12)
    z3 = z2 + 2.62
    o += sk.house(-hw + 0.9, hw - 0.9, y0 + 0.8, y0 + 4.4, z3, z3 + 2.5, slot=WHITE, roof=WHITE, r=0.3, name="wheelhouse", roof_lip=0.35)
    o += sk.window_row_y(y0 + 0.8, -hw + 1.1, hw - 1.1, z3 + 1.2, z3 + 2.15, 6, toward=-1, frame=GREY, gap=0.12, r=0.04)
    for side in (1, -1):
        o += sk.window_row(hw - 0.9, y0 + 1.1, y0 + 4.1, z3 + 1.2, z3 + 2.15, 3, side=side, frame=GREY, gap=0.12, r=0.04, name="wh_side")
        for (zz, xx, ya, yb_) in ((zp, hw, y0 + 0.6, y1 - 0.6), (z2, hw - 0.4, y0 + 1.3, y1 - 1.9)):
            for yy in np.arange(ya, yb_, 1.3):
                o += sk.porthole(xx + 0.005, yy, zz + 1.55, r=0.22, side=side, slot_rim=GREY)
        # the bridge wing out to the ship's side, its dodger
        a, b = sorted((side * (hw - 0.9), side * 5.55))
        o.append(sk.box(a, b, y0 + 0.8, y0 + 2.6, z3 - 0.05, z3 + 0.05, DECK, 0.01, "wing", "bridge", grid=0))
        a2, b2 = sorted((side * 5.45, side * 5.55))
        o.append(sk.box(a2, b2, y0 + 0.8, y0 + 2.6, z3 + 0.05, z3 + 1.15, WHITE, 0.006, "dodger", "bridge", grid=0))
        o.append(sk.box(a, b, y0 + 0.77, y0 + 0.83, z3 + 0.05, z3 + 1.15, WHITE, 0.006, "dodger_front", "bridge", grid=0))
        o += sk.rail([(side * (hw - 0.4 - 0.05), y0 + 0.85, z2 + 2.5 + 0.12), (side * (hw - 0.4 - 0.05), y1 - 1.45, z2 + 2.5 + 0.12)], h=1.0, posts=1.2, slot=WHITE, rows=2,
                     name="house_rail")
        o += sk.rail([(side * (hw - 0.05), y0 + 0.1, zp + 2.67), (side * (hw - 0.05), y1 - 0.1, zp + 2.67)], h=1.0, posts=1.2, slot=WHITE, rows=2, name="house_rail")
    o += sk.rail(H.edge_path(POOP + 0.1, 35.6, 1, inset=0.05), h=1.0, posts=1.3, slot=WHITE, rows=3, name="poop_rail")
    o += sk.rail(H.edge_path(POOP + 0.1, 35.6, -1, inset=0.05), h=1.0, posts=1.3, slot=WHITE, rows=3, name="poop_rail")
    o += sk.rail([(-5.4, POOP + 0.05, zp), (5.4, POOP + 0.05, zp)], h=1.0, posts=1.2, slot=WHITE, rows=3, name="poop_front_rail")
    # the radar mast on the wheelhouse and its scanner (a part), the signal yard, the horn
    zr = z3 + 2.6
    o.append(sk.box(-0.25, 0.25, y0 + 2.3, y0 + 2.8, zr, zr + 3.2, WHITE, 0.02, "radar_mast", "mast", grid=0))
    o.append(sk.box(-2.0, 2.0, y0 + 2.48, y0 + 2.62, zr + 2.4, zr + 2.52, WHITE, 0.01, "yard", "mast", grid=0))
    o.append(rs.revolve([(0, 0), (0.18, 0), (0.24, 0.5), (0, 0.5)], "Y", (0.6, y0 + 2.3, zr + 0.6), 12, "m_brass", "horn", "mast"))
    # the funnel: squared and raked, in the company's colours, a secondary band with the black top over it
    fy = y1 - 3.2
    zf0 = z2 + 2.5
    fh = 5.2
    tr = math.tan(math.radians(6.0))
    for (za, zb, sl) in ((0.0, fh - 1.9, P1), (fh - 1.9, fh - 1.2, P2), (fh - 1.2, fh, BLK)):
        a, b = zf0 + za, zf0 + zb
        o.append(rs.plate([(-1.25, fy - 1.3 + za * tr, 0.35), (1.25, fy - 1.3 + za * tr, 0.35), (1.25, fy + 1.6 + za * tr, 0.35), (-1.25, fy + 1.6 + za * tr, 0.35)],
                          b - a, sl, "+Z", b, name="funnel", part="funnel", chamfer=0.02, grid=0.5))
    o.append(rs.plate([(-1.05, fy - 1.1 + fh * tr, 0.25), (1.05, fy - 1.1 + fh * tr, 0.25), (1.05, fy + 1.4 + fh * tr, 0.25), (-1.05, fy + 1.4 + fh * tr, 0.25)],
                      0.4, "nosnow_black", "+Z", zf0 + fh + 0.01, name="funnel_throat", part="funnel", chamfer=0.01, grid=0.0))
    for xx in (-0.45, 0.45):
        o.append(rs.revolve([(0, 0), (0.17, 0), (0.17, 0.9), (0.15, 0.95), (0, 0.95)], "Z", (xx, fy + 0.4 + fh * tr, zf0 + fh - 0.3), 12, BLK, "exhaust_pipe", "funnel"))
    # the lifeboat in gravity davits on the house's roof edge, the liferaft canisters
    for side in (1,):           # one boat, to starboard of the funnel (rafts to port)
        by, bz = y1 - 3.0, zp + 3.4
        Hb = sk.Hull(7.0, sheer=[(-3.5, 1.1), (0, 0.95), (3.5, 1.1)], keel=[(-3.5, 0.7), (-3.1, 0.0), (3.1, 0.0), (3.5, 0.7)], bw=[(-3.5, 0.02), (-2.2, 1.0), (2.2, 1.0), (3.5, 0.02)],
                     bd=[(-3.5, 0.05), (-2.2, 1.15), (2.2, 1.15), (3.5, 0.05)], full=[(-3.5, 1.5), (0, 2.5), (3.5, 1.5)], flare=1.2, camber=0.05, boot=0.0, strakes=0.0,
                     dish=0.0, step=0.2, bot_n=7, deck_n=4, top_dz=0.25)
        bt = Hb.build(top="m_box_orange", deck="m_box_orange", under=WHITE, boot=WHITE, name="lifeboat")
        rs.move(bt, side * 5.4, by, bz)
        o.append(bt)
        for dy in (-2.6, 2.6):
            o.append(sk.box(side * 4.3, side * 5.9, by + dy - 0.08, by + dy + 0.08, bz + 1.0, bz + 1.2, GREY, 0.01, "davit_arm", "boats", grid=0))
            o.append(sk.box(side * 4.3 - 0.1, side * 4.3 + 0.1, by + dy - 0.1, by + dy + 0.1, zp + 2.67, bz + 1.2, GREY, 0.01, "davit_frame", "boats", grid=0))
    for k, yy in enumerate((y1 - 6.6, y1 - 5.6)):
        o.append(rs.revolve([(0, -0.7), (0.32, -0.7), (0.34, -0.6), (0.34, 0.6), (0.32, 0.7), (0, 0.7)], "Y", (-hw - 0.3, yy, zp + 3.2), 14, WHITE, "liferaft", "boats"))
    # the poop deck: mooring winches, bitts, the ensign staff
    for side in (1, -1):
        o.append(rs.revolve([(0, -0.5), (0.3, -0.5), (0.3, 0.5), (0, 0.5)], "X", (side * 2.4, 33.0, zp + 0.55), 16, "m_ship_green", "mooring_winch", "aft"))
        o += sk.bollard(side * 4.4, 34.4, float(H.sheer(34.4)), r=0.15, h=0.5, slot=BLK)
    o.append(sk.mast(0.0, 35.6, float(H.sheer(35.6)), float(H.sheer(35.6)) + 3.5, 0.05, 0.035, slot=WHITE, name="ensign_staff"))
    return o, dict(zp=zp, z3=z3, y0=y0, fy=fy, zf0=zf0, fh=fh, tr=tr, zr=zr)


def foredeck(H):
    o = []
    zf = float(H.sheer(-32.0))
    o.append(sk.box(-1.6, 1.6, -33.0, -31.6, zf - 0.02, zf + 0.3, "m_ship_green", 0.02, "windlass_bed", "foc", grid=0))
    o.append(rs.revolve([(0, -1.4), (0.3, -1.4), (0.35, -0.6), (0.35, 0.6), (0.3, 1.4), (0, 1.4)], "X", (0.0, -32.3, zf + 0.75), 16, "m_ship_green", "windlass", "foc"))
    for side in (1, -1):
        o.append(rs.revolve([(0, 0), (0.45, 0), (0.45, 0.14), (0.4, 0.18), (0, 0.18)], "X", (side * 0.95, -32.3, zf + 0.75), 18, "m_ship_green", "gypsy", "foc"))
        o += sk.anchor_pocket(H, -33.8, DECK_Z + STEP - 0.4, side=side)
        o += sk.bollard(side * 4.0, -30.6, float(H.sheer(-30.6)), r=0.15, h=0.5, slot=BLK)
    o += sk.rail(H.edge_path(-35.8, FOC - 0.1, 1, inset=0.05), h=1.0, posts=1.3, slot=WHITE, rows=3, name="foc_rail")
    o += sk.rail(H.edge_path(-35.8, FOC - 0.1, -1, inset=0.05), h=1.0, posts=1.3, slot=WHITE, rows=3, name="foc_rail")
    o += sk.rail([(-5.3, FOC - 0.05, float(H.sheer(FOC - 0.1))), (5.3, FOC - 0.05, float(H.sheer(FOC - 0.1)))], h=1.0, posts=1.2, slot=WHITE, rows=3, name="foc_front_rail")
    o.append(sk.mast(0.0, FOC - 1.2, float(H.sheer(FOC - 1.2)), float(H.sheer(FOC - 1.2)) + 6.5, 0.12, 0.08, slot=WHITE, name="foremast"))
    # the well's rails along the deck edge (no bulwarks on a modern coaster's main deck), with a secondary-coloured top
    for side in (1, -1):
        o += sk.rail(H.edge_path(FOC + 0.1, POOP - 0.1, side, inset=0.04), h=1.0, posts=1.6, slot=WHITE, rows=3, name="deck_rail")
    o += H.strake_bar(-33.0, 34.0, DECK_Z - 0.25, r=0.05, slot=P2, name="sheer_line")
    o += sk.hull_name(H, "names_barge1965", (0.0, 0.62, 0.6, 0.9) if not M["tank"] else (0.0, 0.12, 0.6, 0.38), -31.6, DECK_Z + STEP - 0.9, 3.6, 0.55)
    return o


def coaming(H):
    o = []
    z = DECK_Z - 0.02
    hc = 1.25
    a, b = HOLD
    for side in (1, -1):
        o.append(sk.box(side * HW - 0.07, side * HW + 0.07, a - 0.07, b + 0.07, z, z + hc, P1, 0.012, "coaming", "hatch", grid=1.2))
        o.append(sk.box(side * HW - 0.22, side * HW + 0.22, a - 0.2, b + 0.2, z + hc - 0.05, z + hc, "m_ship_hatch", 0.01, "coaming_top", "hatch", grid=1.2))
        for y in np.arange(a + 1.5, b, 3.0):          # the coaming's brackets
            o.append(sk.box(side * (HW + 0.07), side * (HW + 0.7), y - 0.03, y + 0.03, z, z + 0.9, P1, 0.004, "coaming_stay", "hatch", grid=0) if side > 0 else
                     sk.box(side * (HW + 0.7), side * (HW + 0.07), y - 0.03, y + 0.03, z, z + 0.9, P1, 0.004, "coaming_stay", "hatch", grid=0))
    for y in (a, b):
        o.append(sk.box(-HW - 0.07, HW + 0.07, y - 0.07, y + 0.07, z, z + hc, P1, 0.012, "coaming_end", "hatch", grid=1.2))
    # the folding covers stowed upright at the hatch's fore end when open
    for k in range(6):
        o.append(sk.box(-HW, HW, a - 1.3 + 0.2 * k, a - 1.15 + 0.2 * k, z + hc - 0.1, z + hc + 1.45, "m_ship_hatch", 0.02, "stowed_cover", "hatch", grid=1.0))
    return o


def covers(H):
    o = []
    z = DECK_Z - 0.02 + 1.25
    a, b = HOLD
    n = 12
    w = (b - a) / n
    for k in range(n):
        y0, y1 = a + k * w + 0.03, a + (k + 1) * w - 0.03
        cv = sk.box(-HW - 0.2, HW + 0.2, y0, y1, z, z + 0.32, "m_ship_hatch", 0.02, "cover", "covers", grid=1.0)
        rs.set_tone(cv, (0.0, 0.05, 0.1, 0.03)[k % 4])
        o.append(cv)
        for xr in np.linspace(-HW + 0.3, HW - 0.3, 6):       # the stiffener ribs across the top
            o.append(sk.box(xr - 0.04, xr + 0.04, y0 + 0.08, y1 - 0.08, z + 0.32, z + 0.4, "m_ship_hatch", 0.006, "cover_rib", "covers", grid=0))
    return o


def pipe_deck(H):
    """The product tanker's deck: cargo lines, the manifold with a hose crane, vent risers, the catwalk."""
    o = []
    zd = DECK_Z
    a, b = FOC + 0.8, POOP - 0.8
    for xp in (-1.4, -0.7, 0.0, 0.7, 1.4):
        o.append(rs.tube([(xp, a, zd + 0.45), (xp, b, zd + 0.45)], 0.11, "m_ship_yellow" if abs(xp) < 0.1 else WHITE, 10, name="cargo_line", part="tank"))
    for y in np.arange(a + 1.0, b, 3.0):
        o.append(sk.box(-1.7, 1.7, y - 0.06, y + 0.06, zd, zd + 0.34, P1, 0.006, "pipe_rack", "tank", grid=0))
        for sx in (-3.6, 3.6):
            o.append(rs.revolve([(0, 0), (0.3, 0), (0.3, 0.1), (0.26, 0.15), (0, 0.16)], "Z", (sx, y + 1.5, zd), 14, BLK, "tank_hatch", "tank"))
    ym = -4.0
    for side in (1, -1):
        for xx in np.linspace(0.6, 4.6, 4):
            o.append(rs.tube([(side * 0.0, ym + (xx - 0.6) * 0.3, zd + 0.45), (side * xx, ym + (xx - 0.6) * 0.3, zd + 0.45), (side * xx, ym + (xx - 0.6) * 0.3, zd + 1.2)], 0.11,
                             WHITE, 10, name="manifold", part="tank", fillet=0.2))
            o.append(rs.revolve([(0.0, -0.02), (0.25, -0.02), (0.25, 0.02), (0.0, 0.02)], "X", (side * xx, ym + (xx - 0.6) * 0.3, zd + 1.25), 16, RED, "valve", "tank"))
    o.append(rs.revolve([(0, 0), (0.4, 0), (0.4, 4.0), (0.3, 4.2), (0, 4.2)], "Z", (2.0, ym + 3.0, zd), 14, "m_ship_yellow", "crane_post", "tank"))
    o.append(rs.tube([(2.0, ym + 3.0, zd + 3.8), (-2.5, ym + 0.5, zd + 6.5)], 0.18, "m_ship_yellow", 10, name="crane_jib", part="tank"))
    for k, y in enumerate(np.linspace(a + 3.0, b - 3.0, 6)):
        o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 3.6), (0.22, 3.7), (0.22, 4.0), (0, 4.05)], "Z", (-2.6 if k % 2 else 2.6, y, zd), 10, RED, "vent_riser", "tank"))
    zc = DECK_Z + STEP + 0.05
    o.append(sk.box(-0.5, 0.5, FOC - 0.3, POOP + 0.3, zc - 0.06, zc, GREY, 0.006, "catwalk", "catwalk", grid=1.0))
    for y in np.arange(FOC + 1.0, POOP, 3.5):
        o.append(rs.tube([(0.0, y, zd), (0.0, y, zc - 0.06)], 0.08, WHITE, 8, name="catwalk_post", part="catwalk"))
    for side in (1, -1):
        o += sk.rail([(side * 0.48, FOC - 0.3, zc), (side * 0.48, POOP + 0.3, zc)], h=1.0, posts=1.6, slot=WHITE, rows=2, name="catwalk_rail")
    return o


LOADS = [("coal", ["coal"], "m_coal", 1.1, 0.62), ("ore", ["iron_ore"], "m_load_ore", 2.2, 0.72), ("grain", ["grain"], "m_load_grain", 3.3, 0.5)]


def cargo_parts(H):
    parts, entries = {}, []
    crest = DECK_Z + 1.25 + 0.6
    for suf, ids, slot, seed, sl in LOADS:
        mid = f"{VID}_{suf}"
        ob = sk.part_mesh([sk.bulk_heap(-HW + 0.06, HW - 0.06, HOLD[0] + 0.06, HOLD[1] - 0.06, crest - (0.35 if suf == "ore" else 0.0), slot, seed=seed, name=suf, slope=sl,
                                        cones=8, base=DECK_Z + 0.3)], mid)
        rs.move(ob, 0.0, 0.0, -Z_FLOOR)
        parts[mid] = ob
        entries.append({"mesh": mid, "kind": "cargo", "at": [0.0, 0.0, Z_FLOOR], "cargo": ids, "fill": "scale_z"})
    mid = f"{VID}_covers"
    parts[mid] = sk.part_mesh(covers(H), mid)
    entries.append({"mesh": mid, "kind": "cargo", "at": [0.0, 0.0, 0.0], "cargo": ["*"]})
    return parts, entries


VARIANTS = {
    "ship_bulk_1960_a": dict(tank=False, cap=1500, cargo=["coal", "iron_ore", "grain", "flour", "steel", "wood", "planks", "pulp", "goods", "paper"],
                             notes="Welded motor coaster of about 1962 (1960-2040), 1,500 t of bulk; gearless. Diesel exhaust from exhaust_main (grey, thin)."),
    "ship_bulk_1960_tank_a": dict(tank=True, cap=1400, cargo=["oil", "fuel"],
                                  notes="Product tanker of about 1965 on the same hull (1976-2039 in the roster): pipe deck, manifold, hose crane, vents, catwalk."),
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
    pieces = foredeck(H)
    hs, n = house(H)
    pieces += hs
    pieces += pipe_deck(H) if M["tank"] else coaming(H)
    body = sk.finish([body] + [p for p in pieces if p is not None], VID)
    zp, z3, y0 = n["zp"], n["z3"], n["y0"]
    ftop = [0.0, n["fy"] + 0.4 + n["fh"] * n["tr"], n["zf0"] + n["fh"] + 0.65]
    anchors = {"bow": [0.0, -35.9, 0.0], "stern": [0.0, 35.4, 0.0], "exhaust_main": ftop, "prop_main": [0.0, 33.6, -3.2],
               "light_mast": [0.0, y0 + 2.55, n["zr"] + 3.3], "light_port": [5.5, y0 + 1.7, z3 + 1.3], "light_starboard": [-5.5, y0 + 1.7, z3 + 1.3],
               "helm": [0.0, y0 + 2.2, z3 + 0.05], "soot_funnel": ftop}
    info = dict(length=72.0, beam=11.2, draught=4.4, draught_empty=1.9, freeboard=DECK_Z, max_speed_kmh=22, era=1960, era_to=2040, capacity_t=v["cap"], cargo=v["cargo"],
                waters=["river", "sea"], paint_default="#2a3b52")
    parts, entries = ({}, []) if M["tank"] else cargo_parts(H)
    rust = [(-33.8, DECK_Z + STEP - 0.6, s, 1.6) for s in (1, -1)] + [(y, DECK_Z - 0.3, s, 0.9) for y in np.arange(-26.0, 20.0, 4.6) for s in (1, -1)]
    return sk.export(VID, body, parts, entries, anchors, info, v["notes"], age=0.55, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=rust, scuffs=[(-25.0, 25.0, 0.3, DECK_Z - 0.3)], strength=0.8), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
