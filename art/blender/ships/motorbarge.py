"""ship_motorbarge_1905_a: a riveted steel motor barge of about 1910 for rivers and broad canals (1905-1965).

    tools/buildpc/bl.sh ships art/blender/ships/motorbarge.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/motorbarge.py -- --local

38.5 m, 5.05 m beam (it fits a 6 m lock), 350 t, deep laden with 0.6 m of freeboard. A bluff round bow with a raised
foredeck, straight riveted sides with two half-round rubbing bands, the long hold under arched steel hatch covers, the
skipper's family aft: a low deckhouse over the engine and the living cabin, the varnished wheelhouse on it, a black exhaust
stack with its rain cap, a dinghy on the stern davits, washing on a line, a bicycle, tyres for fenders. Hull livery
m_hull_paint (tinted per company; dark green here), the hatch covers m_ship_grey, the deck m_ship_deck.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_motorbarge_1905_a"
M = dict(modern=False, deck="m_ship_green", tank=False)          # build(): the 1905 riveted barge, or the 1965 welded one
L = 38.5
HOLD = (-14.6, 9.8)
HOUSE = (11.0, 17.3)
WH = (11.4, 13.6)
DECK, GREY, WHITE, BLK, OAK = "m_ship_deck", "m_ship_grey", "m_ship_white", "m_ship_black", "m_timber_oak"
VARN, CREAM, RED = "m_paint_boat_varnish", "m_ship_cream", "m_ship_red"
Z_FLOOR = -1.9
CX = 2.52 - 0.55          # the hold's inner half-width (the coamings)
STACK = (HOLD[0] + 0.15, HOLD[0] + 2.0)   # the hatch covers stacked over the fore end of the hold when it is open


def hull():
    H = sk.Hull(
        L,
        sheer=[(-19.25, 1.65), (-17.5, 1.25), (-15.0, 0.85), (-8.0, 0.62), (8.0, 0.62), (15.0, 0.82), (19.25, 1.05)],
        keel=[(-19.25, 0.6), (-19.0, -0.9), (-18.3, -2.1), (-17.0, -2.4), (16.0, -2.4), (18.2, -1.9), (19.0, -1.0), (19.25, -0.2)] if M["modern"] else
             [(-19.25, 0.6), (-19.0, -0.9), (-18.3, -2.1), (-17.0, -2.4), (14.5, -2.4), (16.8, -1.5), (18.3, 0.1), (19.25, 0.42)],   # 1905: the counter
        bw=[(-19.25, 0.6), (-18.8, 1.6), (-17.8, 2.25), (-16.0, 2.5), (15.0, 2.5), (17.4, 2.0), (18.7, 1.0), (19.25, 0.3)],
        bd=[(-19.25, 0.9), (-18.8, 1.8), (-17.8, 2.38), (-16.0, 2.52), (15.5, 2.52), (17.6, 2.3), (18.8, 1.55), (19.25, 0.7)] if M["modern"] else
           [(-19.25, 0.9), (-18.8, 1.8), (-17.8, 2.38), (-16.0, 2.52), (15.0, 2.52), (17.2, 2.25), (18.6, 1.75), (19.25, 1.05)],
        full=[(-19.25, 3.0), (-17.5, 7.0), (-15.0, 10.0), (15.0, 10.0), (19.25, 3.0)],
        flare=1.2, camber=0.06, boot=0.25, strakes=1.6 if M["modern"] else 0.75, lap=0.004 if M["modern"] else 0.010, frame=0.6 if M["modern"] else 0.5,
        dish=0.004 if M["modern"] else 0.008, step=0.22, bot_n=10, deck_n=6, top_dz=0.25,
        sig={"bw": 0.5, "bd": 0.5, "keel": 0.25, "sheer": 0.6, "full": 0.5}, holds=[] if M["tank"] else [(HOLD[0], HOLD[1], -1.9, 0.55)])

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            if hf > 0.5 and r > H.R_DECK:
                return "m_hull_black"                       # the hold's inside: black, scraped by grabs
            return M["deck"]
        if not M["modern"] and r < H.R_DECK and zm < float(H.sheer(ym)) - 0.16 and zm > 0.0:
            return "m_hull_black"                           # 1905: tarred plating; the company's colour only on the top strake
        return None
    ob = H.build(top="m_hull_paint", deck=M["deck"], under="nosnow_hull_under", boot="m_hull_boot", slot_fn=slots, name=VID)
    return H, ob


def gear(H):
    o = []
    zm = float(H.sheer(0.0))
    if M["tank"]:
        o += tank_deck(H)
    else:
        # coamings round the hold and the arched hatch covers, one per 1.6 m, alternately a shade lighter or rusted
        cx = 2.52 - 0.55
        o.append(sk.box(cx - 0.05, cx + 0.03, HOLD[0], HOLD[1], zm - 0.02, zm + 0.62, "m_hull_paint2", 0.01, "coaming_r", "hatch"))
        o.append(sk.box(-cx - 0.03, -cx + 0.05, HOLD[0], HOLD[1], zm - 0.02, zm + 0.62, "m_hull_paint2", 0.01, "coaming_l", "hatch"))
        for y in (HOLD[0], HOLD[1]):
            o.append(sk.box(-cx, cx, y - 0.04, y + 0.04, zm - 0.02, zm + 0.62, "m_hull_paint2", 0.01, "coaming_end", "hatch"))
        # a cream cap along the coamings' tops: the line that draws the hold from the air
        for side in (1, -1):
            o.append(sk.box(side * cx - 0.06, side * cx + 0.04, HOLD[0] - 0.04, HOLD[1] + 0.04, zm + 0.62, zm + 0.65, CREAM, 0.008, "coaming_cap", "hatch", grid=0))
        # the hatch covers stacked over the fore end of the hold, the hold open behind them (the load is a part: see cargo_parts)
        if M["modern"]:
            for k in range(4):
                zz = zm + 0.66 + 0.2 * k
                cov = sk.slab(lambda x, y, zz=zz: zz + 0.12 * (1 - (x / (cx + 0.1)) ** 2), -cx - 0.1 - 0.03 * k, cx + 0.1 + 0.03 * k, STACK[0] - 0.04 * k, STACK[1] + 0.04 * k,
                              8, 3, 0.03, "m_ship_hatch", "cover_stack", "hatch", edge_slot="m_ship_hatch")
                rs.set_tone(cov, 0.06 * (k % 2))
                o.append(cov)
        else:
            for k in range(6):                          # the hatch boards, flat, and the rolled tarpaulin on them
                zz = zm + 0.66 + 0.065 * k
                dy = 0.05 * ((k * 7) % 3 - 1)
                o.append(sk.box(-cx - 0.08, cx + 0.08, STACK[0] + dy, STACK[1] + dy, zz, zz + 0.06, "m_timber_tar", 0.008, "board_stack", "hatch", grid=0))
            o.append(rs.tube([(-cx, STACK[0] + 0.9, zm + 1.12), (cx, STACK[0] + 0.9, zm + 1.12)], 0.22, "m_timber_tar_tarp", 12, name="tarp_roll", part="hatch"))
    # the gangboards: the side decks are the hull's own deck strip; a rail post or two, and the walking boards' toe rail
    # bow: windlass, bollards, the forward mast in its tabernacle with the anchor light, the hawse pipes
    zb = float(H.sheer(-17.0))
    o.append(rs.revolve([(0, -0.7), (0.2, -0.7), (0.22, -0.3), (0.22, 0.3), (0.2, 0.7), (0, 0.7)], "X", (0.0, -17.4, zb + 0.45), 14, BLK, "windlass", "bow"))
    for side in (1, -1):
        o.append(sk.box(side * 0.8 - 0.1, side * 0.8 + 0.1, -17.65, -17.15, zb - 0.02, zb + 0.8, GREY, 0.02, "windlass_cheek", "bow"))
        o += sk.bollard(side * 1.7, -16.2, float(H.sheer(-16.2)), r=0.11, h=0.4, slot=BLK)
        o += sk.bollard(side * 2.0, 10.5, float(H.sheer(10.5)), r=0.1, h=0.36, slot=BLK)
        o += sk.anchor_pocket(H, -18.3, 1.0, side=side)
    o += H.bulwark(-19.2, -16.0, 0.45, t=0.04, slot="m_hull_paint", cap=BLK, rail=(0.08, 0.05, BLK))
    zt = float(H.sheer(-15.4))
    o.append(sk.box(-0.18, 0.18, -15.6, -15.2, zt - 0.02, zt + 1.1, GREY, 0.02, "tabernacle", "bow"))
    o.append(sk.mast(0.0, -15.4, zt + 0.4, zt + 7.2, 0.11, 0.06, slot=WHITE, name="mast"))
    o.append(rs.tube([(0.0, -15.25, zt + 1.4), (0.0, -10.5, zt + 3.4)], 0.07, WHITE, 8, name="derrick", part="bow"))
    o.append(sk.stay((0.0, -15.4, zt + 6.8), (0.0, -10.6, zt + 3.45), r=0.01, slot="m_rope_dark", name="topping_lift"))
    o.append(rs.revolve([(0, 0), (0.07, 0), (0.08, 0.2), (0.05, 0.26), (0, 0.27)], "Z", (0.0, -15.4, zt + 7.2), 10, "emit_nav_white", "anchor_light", "bow"))
    # the deckhouse aft: steel, painted, portholes and a door to the side deck, skylight on its roof
    y0, y1 = HOUSE
    zh = float(H.sheer(y0))
    xw = 2.0
    o += sk.house(-xw, xw, y0, y1, zh, zh + 1.25, slot=WHITE if M["modern"] else VARN, roof=WHITE if M["modern"] else CREAM, r=0.3, name="deckhouse", roof_lip=0.06)
    for side in (1, -1):
        for yy in (y0 + 3.0, y0 + 3.9, y0 + 4.8, y1 - 0.6):
            o += sk.porthole(xw + 0.01, yy, zh + 0.75, r=0.15, side=side, slot_rim="m_brass")
    o.append(sk.box(-xw - 0.03, -xw + 0.0, y0 + 0.6, y0 + 1.4, zh + 0.05, zh + 1.15, "m_ship_green", 0.01, "side_door", "deckhouse"))
    o.append(sk.box(0.5, 1.5, y0 + 3.6, y0 + 4.6, zh + 1.31, zh + 1.6, VARN, 0.02, "skylight", "deckhouse"))
    if not M["modern"]:
        # 1905: the steering position on the cabin roof, open to the weather: a varnished breastwork forward, a canvas awning
        # on four turned posts, the wheel on its pedestal, the family's stovepipe with its cowl and chain
        zw = zh + 1.31
        o.append(sk.box(-1.1, 1.1, WH[0] - 0.05, WH[0] + 0.05, zw, zw + 0.95, VARN, 0.015, "breastwork", "steering", grid=0))
        for side in (1, -1):
            o.append(sk.box(side * 1.1 - 0.05, side * 1.1 + 0.05, WH[0], WH[0] + 1.0, zw, zw + 0.95, VARN, 0.015, "breastwork_side", "steering", grid=0))
            for yy in (WH[0] + 0.05, WH[1] - 0.1):
                o.append(rs.revolve([(0, 0), (0.05, 0), (0.035, 0.1), (0.03, 1.8), (0.045, 1.9), (0, 1.92)], "Z", (side * 1.05, yy, zw), 10, VARN, "awning_post", "steering"))
        o.append(sk.slab(lambda x, y: zw + 1.95 + 0.1 * (1 - (x / 1.3) ** 2), -1.3, 1.3, WH[0] - 0.2, WH[1] + 0.15, 8, 6, 0.02, "m_canvas_white", "awning", "steering"))
        for side in (1, -1):         # the awning's valance, scalloped, in the company's secondary
            for y in np.arange(WH[0] - 0.2, WH[1] + 0.1, 0.45):
                o.append(rs.plate([(y, zw + 1.95), (y + 0.45, zw + 1.95), (y + 0.38, zw + 1.78), (y + 0.22, zw + 1.74), (y + 0.07, zw + 1.78)], 0.006, "m_hull_paint2", "+X",
                                  side * 1.31, name="valance", part="steering", chamfer=0.001, grid=0.0))
        o.append(rs.revolve([(0, 0), (0.09, 0), (0.07, 0.75), (0.1, 0.8), (0, 0.82)], "Z", (0.0, WH[0] + 0.55, zw), 12, VARN, "wheel_pedestal", "steering"))
        o.append(rs.revolve([(0.36, -0.03), (0.42, -0.03), (0.42, 0.03), (0.36, 0.03)], "Y", (0.0, WH[0] + 0.45, zw + 1.05), 22, VARN, "wheel_rim", "steering"))
        for k in range(8):
            a_ = math.pi * k / 4
            o.append(rs.tube([(0.0, WH[0] + 0.45, zw + 1.05), (0.5 * math.cos(a_), WH[0] + 0.45, zw + 1.05 + 0.5 * math.sin(a_))], 0.016, VARN, 5, name="spoke", part="steering"))
        o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 0.25), (0.09, 0.32), (0, 0.33)], "Z", (0.75, WH[0] + 0.3, zw + 0.95), 12, "m_brass", "horn", "steering"))
        sx, sy_ = -1.2, y0 + 1.6           # the cabin stove's chimney, a cowl on top, polished bands
        o.append(rs.revolve([(0, 0), (0.07, 0), (0.07, 1.15), (0.13, 1.2), (0.13, 1.32), (0.04, 1.36), (0, 1.36)], "Z", (sx, sy_, zh + 1.3), 12, "m_ship_black", "stovepipe",
                            "deckhouse"))
        for zz in (0.35, 0.75):
            o.append(rs.revolve([(0.071, zh + 1.3 + zz), (0.078, zh + 1.3 + zz), (0.078, zh + 1.34 + zz), (0.071, zh + 1.34 + zz)], "Z", (sx, sy_, 0), 12, "m_brass", "pipe_band",
                                "deckhouse"))
        # flowers in a window box along the cabin's side: red geraniums
        for side in (1, -1):
            o.append(sk.box(side * (xw + 0.02) - 0.1, side * (xw + 0.02) + 0.1, y0 + 2.6, y0 + 5.2, zh + 0.45, zh + 0.6, "m_ship_green", 0.01, "window_box", "deckhouse",
                            grid=0))
            for k_, yy in enumerate(np.linspace(y0 + 2.7, y0 + 5.1, 9)):
                o.append(rs.revolve([(0, 0), (0.07, 0.02), (0.08, 0.08), (0.05, 0.13), (0, 0.14)], "Z", (side * (xw + 0.02), yy, zh + 0.58), 8,
                                    "m_paint_boat_red" if k_ % 3 else "foliage_weeds", "geranium", "deckhouse"))
    else:
        # 1965: a glazed steel wheelhouse on its hydraulic column (it lowers for low bridges), radar, lights, horn, searchlight
        zc = zh + 1.31
        o.append(sk.box(-0.35, 0.35, WH[0] + 0.7, WH[0] + 1.4, zc - 0.02, zc + 0.9, "m_ship_grey", 0.02, "wh_column", "wheelhouse", grid=0))
        o.append(sk.box(-0.06, 0.06, WH[0] + 1.0, WH[0] + 1.12, zc, zc + 0.9, "m_iron", 0.003, "ram", "wheelhouse", grid=0))
        zw = zc + 0.9
        o += sk.wheelhouse(-1.3, 1.3, WH[0] - 0.3, WH[1], zw, wall=0.95, glass=1.0, wall_slot="m_hull_paint2", frame=WHITE, roof=WHITE, rake=0.18, panes=(4, 3),
                           door_side=1, radar=True, name="wh")
        o += sk.ladder(1.45, WH[1] - 0.6, zc, zw, w=0.4, slot="m_iron")
    # the stack: black, with its cap, aft of the wheelhouse; the dinghy on its davits; the washing; the bicycle
    sy = WH[1] + 1.0
    if M["modern"]:
        for xx in (-1.1, -0.75):
            o.append(rs.revolve([(0, 0), (0.08, 0), (0.08, 2.2), (0.065, 2.25), (0, 2.25)], "Z", (xx, sy, zh + 1.31), 12, "m_iron", "exhaust", "aft"))
    else:
        o.append(rs.revolve([(0, 0), (0.17, 0), (0.15, 2.4), (0.17, 2.42), (0.17, 2.5), (0, 2.5)], "Z", (-0.9, sy, zh + 1.31), 14, BLK, "stack", "aft"))
        o.append(rs.revolve([(0, 0), (0.32, 0), (0.30, 0.04), (0, 0.18)], "Z", (-0.9, sy, zh + 1.31 + 2.62), 14, BLK, "stack_cap", "aft"))
        for (za, zb, sl) in ((1.2, 1.5, "m_hull_paint"), (1.5, 1.62, "m_hull_paint2"), (1.62, 1.92, "m_hull_paint")):
            o.append(rs.revolve([(0.158, zh + 1.31 + za), (0.166, zh + 1.31 + za), (0.162, zh + 1.31 + zb), (0.154, zh + 1.31 + zb)], "Z", (-0.9, sy, 0), 16, sl, "stack_band", "aft"))
    for k in range(0 if M["modern"] else 3):
        o.append(rs.tube([(-0.9 + 0.17 * math.cos(a), sy + 0.17 * math.sin(a), zh + 1.31 + 2.5) for a in (2 * math.pi * k / 3, 2 * math.pi * k / 3)] +
                         [(-0.9 + 0.3 * math.cos(2 * math.pi * k / 3), sy + 0.3 * math.sin(2 * math.pi * k / 3), zh + 1.31 + 2.62)], 0.01, BLK, 4, name="cap_leg", part="aft"))
    zs = float(H.sheer(18.5))
    for side in (1, -1):
        o.append(rs.tube([(side * 1.2, 17.6, zs), (side * 1.2, 18.5, zs + 1.6), (side * 1.2, 19.6, zs + 1.75), (side * 1.2, 19.9, zs + 1.45)], 0.04, WHITE, 8, name="davit", part="aft",
                         fillet=0.3))
    Hb = sk.Hull(3.6, sheer=[(-1.8, 0.48), (0, 0.38), (1.8, 0.42)], keel=[(-1.8, 0.3), (-1.5, -0.05), (1.5, -0.05), (1.8, 0.0)], bw=[(-1.8, 0.02), (-1.0, 0.55), (1.0, 0.58), (1.8, 0.5)],
                 bd=[(-1.8, 0.04), (-1.0, 0.66), (1.0, 0.7), (1.8, 0.62)], full=[(-1.8, 1.5), (0, 2.5), (1.8, 2.5)], flare=1.2, camber=0.0, boot=0.0, strakes=0.0, dish=0.0,
                 step=0.12, bot_n=7, deck_n=6, top_dz=0.15, holds=[(-1.3, 1.6, 0.0, 0.05)])
    dinghy = Hb.build(top="m_ship_green", deck="m_timber_dark", under="m_ship_red", boot="m_ship_green", name="dinghy")
    dinghy.data.transform(__import__("mathutils").Matrix.Rotation(math.pi / 2, 4, "Z"))
    rs.move(dinghy, 0.0, 19.9 + 0.25, zs + 0.95)
    o.append(dinghy)
    for k, (yy, col) in enumerate(((WH[1] + 1.8, "m_canvas"), (WH[1] + 2.35, "m_paint_boat_cream"), (WH[1] + 2.8, "m_ship_blue"), (WH[1] + 3.3, "m_canvas"))):
        hh = 0.55 + 0.15 * (k % 2)
        cl = rs.plate([(yy - 0.22, zh + 3.0 - hh, 0.02), (yy + 0.22, zh + 3.0 - hh - 0.03, 0.02), (yy + 0.24, zh + 3.0, 0.0), (yy - 0.24, zh + 3.0, 0.0)], 0.008, col, "+X", 0.65,
                      name="washing", part="aft", chamfer=0.002, grid=0.0)
        o.append(cl)
    o.append(rs.tube([(0.65, WH[1] + 1.4, zh + 3.05), (0.65, WH[1] + 2.5, zh + 2.98), (0.65, WH[1] + 3.7, zh + 3.05)], 0.006, "m_rope", 4, name="line", part="aft"))
    o.append(rs.tube([(0.65, WH[1] + 3.7, zh + 1.31), (0.65, WH[1] + 3.7, zh + 3.1)], 0.02, OAK, 6, name="line_pole", part="aft"))
    # tyres hung along the sides and a coil of mooring rope on the foredeck and the aft deck
    for y in (-13.0, -5.0, 3.0, 9.0, 15.0):
        for side in (1, -1):
            x = float(H.bd(y))
            o += sk.tyre_fender(side * x, y, 0.15, r=0.3, side=side, rope_to=(side * (x - 0.05), y, float(H.sheer(y)) + 0.02))
    o.append(sk.coil(1.0, -16.8, float(H.sheer(-16.8)) + 0.02, r=0.3, turns=4, rr=0.018, slot="m_rope"))
    o.append(sk.coil(-1.2, 18.2, float(H.sheer(18.2)) + 0.02, r=0.28, turns=4, rr=0.018, slot="m_rope"))
    o += H.strake_bar(-18.4, 18.8, 0.45, r=0.05, slot=BLK, name="rubbing_low")
    o += H.strake_bar(-17.0, 18.6, float(H.sheer(0.0)) - 0.12, r=0.045, slot="m_hull_paint2", name="rubbing_high")
    o += H.bulwark(-15.95, 17.2, 0.08, t=0.05, slot="m_hull_paint2", cap="m_hull_paint2")      # a light toe rail along the side decks
    # the name on the bow and the home port on the stern, in the company's secondary (2d's names_barge1905 / 1965)
    job, (nm, port) = NAMES[VID]
    o += sk.hull_name(H, job, nm, -16.2, 0.64, 1.7, 0.28)
    o += sk.hull_name(H, job, port, 17.4, 0.64, 1.2, 0.17)
    # the house pennant on its staff at the stern (two colours, swallowtail), a little wind in it
    zs_ = float(H.sheer(19.0))
    o.append(rs.tube([(0.0, 19.05, zs_), (0.0, 19.25, zs_ + 2.4)], 0.025, VARN, 8, name="ensign_staff", part="aft"))
    for k, (za, zb, sl) in enumerate(((0.0, 0.3, RED), (0.3, 0.6, WHITE))):
        pts = [(0.0, 19.25 + 0.05 * u, zs_ + 2.35 - za - (zb - za) * 0.0) for u in (0,)]
        fl = rs.plate([(0.0, -za), (1.1, -za - 0.04 * (1 + k)), (0.85, -(za + zb) / 2), (1.1, -zb + 0.02 * k), (0.0, -zb)], 0.006, sl, "+X", 0.0, name="pennant", part="aft",
                      chamfer=0.001, grid=0.0)
        fl.data.transform(__import__("mathutils").Matrix.Translation((0.0, 19.25, zs_ + 2.35)) @ __import__("mathutils").Matrix.Rotation(math.radians(-8), 4, "Z"))
        o.append(fl)
    o += sk.rail([(2.0, 17.4, float(H.sheer(17.4))), (2.0, 18.6, float(H.sheer(18.6))), (1.5, 19.15, float(H.sheer(19.15)))], h=0.9, posts=0.9, slot=WHITE, rows=2, name="stern_rail")
    o += sk.rail([(-2.0, 17.4, float(H.sheer(17.4))), (-2.0, 18.6, float(H.sheer(18.6))), (-1.5, 19.15, float(H.sheer(19.15)))], h=0.9, posts=0.9, slot=WHITE, rows=2, name="stern_rail")
    return o


def _noise(x, y, seed, amp):
    return amp * (np.sin(x * 3.1 + seed) * np.sin(y * 2.3 + seed * 1.7) * 0.5 + 0.3 * np.sin(x * 7.9 - y * 5.3 + seed * 2.9)
                  + 0.2 * np.sin(x * 13.7 + y * 11.1 + seed * 0.7))


def heap(H, slot, seed, crest, name, cones=5, slope=0.62, amp=0.06, base=None):
    """A bulk load in the open hold (sk.bulk_heap over the hold's floor plan)."""
    return sk.bulk_heap(-CX + 0.02, CX - 0.02, HOLD[0] + 0.05, HOLD[1] - 0.05, crest, slot, seed=seed, name=name, cones=cones, slope=slope, amp=amp, base=base)


def logs(H, seed=3):
    """Round timber along the hold, piled a little over the coamings: bark, pale cut ends, a fill under the top layers."""
    import random
    rnd = random.Random(seed)
    o = []
    zc = float(H.sheer(0.0)) + 0.62
    o.append(sk.slab(lambda x, y: zc - 0.25, -CX + 0.02, CX - 0.02, HOLD[0] + 0.05, HOLD[1] - 0.05, 4, 12, 0.3, "m_bark", "log_fill", "load"))
    for layer, (n, z) in enumerate(((13, zc - 0.05), (12, zc + 0.24), (9, zc + 0.52))):
        y = HOLD[0] + 0.15
        while y < HOLD[1] - 2.0:
            Lg = rnd.uniform(3.6, 4.6)
            span = CX * 2 - 0.3 - layer * 0.5
            for i in range(n):
                r = rnd.uniform(0.12, 0.17)
                x = -span / 2 + span * (i + 0.5) / n + rnd.uniform(-0.03, 0.03)
                yy = y + rnd.uniform(-0.15, 0.15)
                o.append(rs.revolve([(0, 0), (r, 0), (r * 0.97, Lg), (0, Lg)], "Y", (x, yy, z + r), 10, "m_bark", "log", "load"))
                for yend in (yy - 0.004, yy + Lg + 0.004):
                    o.append(rs.revolve([(0, -0.003), (r * 0.95, -0.003), (r * 0.95, 0.003), (0, 0.003)], "Y", (x, yend, z + r), 10, "m_load_wood_end", "log_end", "load"))
            y += Lg + rnd.uniform(0.05, 0.25)
    for yb in np.arange(HOLD[0] + 2.0, HOLD[1] - 1.0, 4.4):     # the chains over the pile
        o.append(rs.tube([(-CX, yb, zc), (-CX + 0.5, yb, zc + 0.75), (CX - 0.5, yb, zc + 0.75), (CX, yb, zc)], 0.015, sk.IRON, 4, name="chain", part="load"))
    return o


def planks(H, seed=5):
    """Sawn timber in strapped bundles, two tiers, the top tier a little over the coamings."""
    import random
    rnd = random.Random(seed)
    o = []
    zc = float(H.sheer(0.0)) + 0.62
    o.append(sk.slab(lambda x, y: zc - 0.6, -CX + 0.02, CX - 0.02, HOLD[0] + 0.05, HOLD[1] - 0.05, 4, 12, 0.3, "m_load_planks", "plank_fill", "load"))
    y = HOLD[0] + 0.1
    while y < HOLD[1] - 3.0:
        Lb = rnd.uniform(4.2, 5.4)
        for tier, z in enumerate((zc - 0.6, zc + 0.15)):
            for i, (x0, x1) in enumerate(((-CX + 0.04, -0.03), (0.03, CX - 0.04))):
                if tier == 1 and rnd.random() < 0.18:
                    continue
                h = rnd.uniform(0.62, 0.74)
                b = sk.box(x0, x1, y, y + Lb, z, z + h, "m_load_planks", 0.01, "bundle", "load", grid=0.6)
                rs.set_tone(b, rnd.uniform(0.0, 0.12))
                o.append(b)
                for yb in (y + 0.6, y + Lb - 0.6):
                    o.append(sk.box(x0 - 0.005, x1 + 0.005, yb, yb + 0.04, z - 0.005, z + h + 0.006, "m_ship_black", 0.002, "strap", "load", grid=0))
        y += Lb + rnd.uniform(0.08, 0.3)
    return o


def covers(H):
    """The hatches closed over the hold (every load not shown open): tarpaulined boards on a ridge (1905) or sliding steel covers (1965)."""
    o = []
    zm = float(H.sheer(0.0))
    a, b = STACK[1] + 0.05, HOLD[1]
    n = int(round((b - a) / 1.6))
    w = (b - a) / n
    rise_ = 0.16 if M["modern"] else 0.36
    for k in range(n):
        y0 = a + k * w + 0.02
        y1 = y0 + w - 0.04
        sl = "m_ship_hatch" if M["modern"] else "m_timber_tar_tarp"
        cov = sk.slab(lambda x, y: zm + 0.66 + rise_ * (1 - (x / (CX + 0.08)) ** 2), -CX - 0.08, CX + 0.08, y0, y1, 10, 3, 0.03, sl, "cover", "covers", edge_slot=sl)
        rs.set_tone(cov, (0.04, 0.0, 0.09, 0.02, 0.06)[k % 5])
        o.append(cov)
        if M["modern"]:
            o.append(rs.tube([(x, (y0 + y1) / 2, zm + 0.70 + rise_ * (1 - (x / (CX + 0.08)) ** 2)) for x in np.linspace(-CX, CX, 9)], 0.014, "m_ship_white", 4,
                             name="handle_bar", part="covers"))
        else:   # battens and the ridge pole over the tarpaulin
            o.append(rs.tube([(x, y1 - 0.02, zm + 0.70 + rise_ * (1 - (x / (CX + 0.08)) ** 2)) for x in np.linspace(-CX - 0.05, CX + 0.05, 9)], 0.02, "m_timber_tar", 4,
                             name="batten", part="covers"))
    if not M["modern"]:
        o.append(rs.tube([(0.0, a, zm + 0.66 + rise_ + 0.05), (0.0, b, zm + 0.66 + rise_ + 0.05)], 0.05, VARN, 8, name="ridge", part="covers"))
    return o


def tank_deck(H):
    """A tank barge's deck in place of the hold: the low expansion trunk over the tanks with its domes and ullage lids,
    the cargo lines and the manifold amidships with its valves, vent posts, and the raised catwalk from the foredeck to the
    deckhouse with its rails (the crew's dry way over a deck that may be awash)."""
    o = []
    zm = float(H.sheer(0.0))
    a, b = HOLD[0] + 0.2, HOLD[1] - 0.2
    tw = 1.65                                         # the trunk's half-width
    zt = zm + 0.06 + 0.5
    o.append(sk.box(-tw, tw, a, b, zm - 0.04, zt, "m_hull_paint", 0.03, "trunk", "tank", grid=1.2))
    o.append(sk.box(-tw - 0.03, tw + 0.03, a - 0.03, b + 0.03, zt, zt + 0.04, M["deck"], 0.01, "trunk_top", "tank", grid=1.2))
    pipe = "m_ship_yellow" if M["modern"] else "m_ship_black"
    domes = np.linspace(a + 1.6, b - 1.6, 5)
    for k, y in enumerate(domes):
        r = 0.55 if M["modern"] else 0.62
        h = 0.55 if M["modern"] else 0.75
        o.append(rs.revolve([(0, 0), (r, 0), (r, h), (r + 0.05, h), (r + 0.05, h + 0.06), (r * 0.6, h + 0.12), (0, h + 0.13)], "Z", (0.0, y, zt + 0.02), 24,
                            "m_ship_cream" if M["modern"] else "m_hull_paint", "dome", "tank"))
        for sx in (-1.0, 1.0):     # ullage lids, small round hatches either side
            o.append(rs.revolve([(0, 0), (0.22, 0), (0.22, 0.12), (0.18, 0.16), (0, 0.17)], "Z", (sx * 1.05, y + 0.9, zt + 0.02), 14, "m_ship_black", "ullage", "tank"))
        if k % 2 == 0:              # vent posts with their flame screens
            o.append(rs.revolve([(0, 0), (0.06, 0), (0.06, 1.6), (0.12, 1.65), (0.12, 1.85), (0, 1.9)], "Z", (-1.3, y - 0.7, zt), 10, "m_ship_red", "vent", "tank"))
    for xp in (-0.45, 0.45):      # the cargo lines along the trunk
        o.append(rs.tube([(xp, a + 0.3, zt + 0.16), (xp, b - 0.3, zt + 0.16)], 0.075, pipe, 10, name="cargo_line", part="tank"))
        for y in np.arange(a + 0.6, b - 0.3, 2.4):
            o.append(sk.box(xp - 0.1, xp + 0.1, y - 0.04, y + 0.04, zt + 0.02, zt + 0.1, "m_ship_black", 0.005, "pipe_shoe", "tank", grid=0))
    ym = (a + b) / 2 + 1.0         # the manifold: the lines cross to both sides, a valve wheel at each end
    for side in (1, -1):
        o.append(rs.tube([(0.0, ym, zt + 0.16), (side * 1.6, ym, zt + 0.16), (side * 2.2, ym, zm + 0.5)], 0.075, pipe, 10, name="manifold", part="tank", fillet=0.2))
        o.append(rs.revolve([(0.0, -0.02), (0.18, -0.02), (0.18, 0.02), (0.0, 0.02)], "Y", (side * 1.25, ym, zt + 0.42), 16, "m_ship_red", "valve_wheel", "tank"))
        o.append(rs.tube([(side * 1.25, ym, zt + 0.16), (side * 1.25, ym, zt + 0.42)], 0.03, pipe, 6, name="valve_spindle", part="tank"))
    # the catwalk: grating on posts down the centre line, a rail each side
    zc = zt + 1.15
    ya, yb = HOLD[0] - 1.0, HOUSE[0] - 0.05
    o.append(sk.box(-0.38, 0.38, ya, yb, zc - 0.05, zc, "m_ship_grey", 0.005, "catwalk", "catwalk", grid=0.8))
    for y in np.arange(ya + 0.3, yb, 2.5):
        zbase = zt if a < y < b else zm
        o.append(rs.tube([(0.0, y, zbase), (0.0, y, zc - 0.05)], 0.05, "m_ship_white", 8, name="catwalk_post", part="catwalk"))
    for side in (1, -1):
        o += sk.rail([(side * 0.36, ya, zc), (side * 0.36, yb, zc)], h=0.9, posts=1.25, slot="m_ship_white", rows=2, name="catwalk_rail")
    # a red day-signal pole on the foredeck (dangerous cargo)
    return o


LOADS = [  # (suffix, cargo ids, builder, fill)
    ("coal", ["coal"], lambda H: [heap(H, "m_coal", 1.3, float(H.sheer(0.0)) + 1.35, "coal")], True),
    ("ore", ["iron_ore"], lambda H: [heap(H, "m_load_ore", 2.1, float(H.sheer(0.0)) + 0.95, "ore", cones=6, slope=0.72, amp=0.045)], True),
    ("logs", ["wood", "pulp"], logs, False),
    ("planks", ["planks"], planks, False),
    ("covers", ["*"], covers, False),
]


def cargo_parts(H):
    parts, entries = {}, []
    for suf, ids, fn, fill in LOADS:
        mid = f"{VID}_{suf}"
        ob = sk.part_mesh([p for p in fn(H) if p is not None], mid)
        e = {"mesh": mid, "kind": "cargo", "at": [0.0, 0.0, 0.0], "cargo": ids}
        if fill:
            rs.move(ob, 0.0, 0.0, -Z_FLOOR)        # its origin on the hold floor, so the engine can scale it by the load
            e["at"] = [0.0, 0.0, Z_FLOOR]
            e["fill"] = "scale_z"
        parts[mid] = ob
        entries.append(e)
    return parts, entries


NAMES = {"ship_motorbarge_1905_a": ("names_barge1905", ((0.0, 0.12, 0.58, 0.38), (0.58, 0.12, 1.0, 0.38))),
         "ship_motorbarge_1905_tank_a": ("names_barge1905", ((0.0, 0.38, 0.58, 0.62), (0.58, 0.38, 1.0, 0.62))),
         "ship_motorbarge_1965_a": ("names_barge1965", ((0.0, 0.12, 0.6, 0.38), (0.6, 0.12, 1.0, 0.38))),
         "ship_motorbarge_1965_tank_a": ("names_barge1965", ((0.0, 0.38, 0.6, 0.62), (0.6, 0.38, 1.0, 0.62)))}
VARIANTS = {
    "ship_motorbarge_1905_tank_a": dict(modern=False, tank=True, deck="m_ship_green", era=1910, era_to=1965, speed=14, cap=330, paint="#3a2a24", age=0.7,
                                        notes="Riveted tank barge of about 1915 for oil and fuel (the 1905 motor barge's hull with a tank deck): expansion trunk, domes, "
                                              "cargo lines and manifold, a raised catwalk. Diesel exhaust at exhaust_main."),
    "ship_motorbarge_1965_tank_a": dict(modern=True, tank=True, deck="m_ship_deck", era=1965, era_to=2050, speed=16, cap=380, paint="#2a2d33", age=0.5,
                                        notes="Welded tank barge of about 1968 for oil and fuel: trunk deck with cream domes, yellow cargo lines, manifold amidships, "
                                              "raised catwalk; the wheelhouse on its column. Diesel exhaust at exhaust_main."),
    "ship_motorbarge_1905_a": dict(modern=False, deck="m_ship_green", era=1905, era_to=1965, speed=14, cap=350, paint="#24392c", age=0.65,
                                   notes="Riveted motor barge of about 1910, a family aboard. Diesel (hot-bulb) exhaust at exhaust_main: a thin grey-blue puff."),
    "ship_motorbarge_1965_a": dict(modern=True, deck="m_ship_deck", era=1965, era_to=2050, speed=16, cap=400, paint="#1f2b3a", age=0.5,
                                   notes="Welded motor barge of about 1968 (the same 38.5 x 5.05 m, so it fits the 6 m locks), a family aboard: the wheelhouse on its hydraulic "
                                         "column, radar, two exhausts. Anchor `car`: stand the skipper's car (car_1965_a or later) on the aft deck there, facing +X, "
                                         "when the engine likes; diesel exhaust at exhaust_main."),
}


def build(args):
    global VID
    only = str(args.get("only", "")).split(",") if args.get("only") else list(VARIANTS)
    for vid in only:
        v = VARIANTS[vid]
        VID = vid
        M["modern"] = v["modern"]
        M["deck"] = v["deck"]
        M["tank"] = v.get("tank", False)
        build_one(args, v)


def build_one(args, v):
    sk.init()
    H, body = hull()
    pieces = [p for p in gear(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    zh = float(H.sheer(HOUSE[0]))
    sy = WH[1] + 1.0
    anchors = {"bow": [0.0, -19.2, 0.0], "stern": [0.0, 19.2, 0.0], "exhaust_main": [-0.9, sy, zh + 1.31 + (2.25 if v["modern"] else 2.6)], "prop_main": [0.0, 18.3, -1.5],
               "light_mast": [0.0, -15.4, float(H.sheer(-15.4)) + 7.4], "light_port": [1.2, WH[0] + 0.3, zh + 3.4], "light_starboard": [-1.2, WH[0] + 0.3, zh + 3.4],
               "helm": [0.0, WH[0] + 0.8, zh + (2.21 if v["modern"] else 1.31)], "door": [-2.1, HOUSE[0] + 1.0, zh]}
    if v["modern"]:
        anchors["car"] = [0.0, 18.0, float(H.sheer(18.0)) + 0.02]
    info = dict(length=38.5, beam=5.05, draught=2.4, draught_empty=0.8, freeboard=0.62, max_speed_kmh=v["speed"], era=v["era"], era_to=v["era_to"], capacity_t=v["cap"],
                cargo=["coal", "iron_ore", "grain", "flour", "goods", "steel", "wood", "pulp", "planks", "paper", "oil", "fuel"], waters=["canal", "river"], paint_default=v["paint"])
    if args.get("local") or sk.LOCAL:
        sk.local_shot(VID, [body], views=str(args.get("views", "q,side,front,top")).split(","))
        return
    rust_k = 0.6 if v["modern"] else 1.0
    parts, entries = ({}, []) if M["tank"] else cargo_parts(H)
    if M["tank"]:
        info["cargo"] = ["oil", "fuel"]
    return sk.export(VID, body, parts, entries, anchors, info, v["notes"], age=v["age"], mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[(-18.3, 0.9, 1, 1.0), (-18.3, 0.9, -1, 1.0)] + [(y, 0.5, s, 0.6) for y in np.arange(-15.0, 16.0, 3.7) for s in (1, -1)],
                                         scuffs=[(-17.0, 17.0, -0.1, 0.65)], strength=rust_k), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
