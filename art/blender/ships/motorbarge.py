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
M = dict(modern=False)          # build(): the 1905 riveted barge, or the 1965 welded one
L = 38.5
HOLD = (-14.6, 9.8)
HOUSE = (11.0, 17.3)
WH = (11.4, 13.6)
DECK, GREY, WHITE, BLK, OAK = "m_ship_deck", "m_ship_grey", "m_ship_white", "m_ship_black", "m_timber_oak"


def hull():
    H = sk.Hull(
        L,
        sheer=[(-19.25, 1.65), (-17.5, 1.25), (-15.0, 0.85), (-8.0, 0.62), (8.0, 0.62), (15.0, 0.82), (19.25, 1.05)],
        keel=[(-19.25, 0.6), (-19.0, -0.9), (-18.3, -2.1), (-17.0, -2.4), (16.0, -2.4), (18.2, -1.9), (19.0, -1.0), (19.25, -0.2)],
        bw=[(-19.25, 0.6), (-18.8, 1.6), (-17.8, 2.25), (-16.0, 2.5), (15.0, 2.5), (17.4, 2.0), (18.7, 1.0), (19.25, 0.3)],
        bd=[(-19.25, 0.9), (-18.8, 1.8), (-17.8, 2.38), (-16.0, 2.52), (15.5, 2.52), (17.6, 2.3), (18.8, 1.55), (19.25, 0.7)],
        full=[(-19.25, 3.0), (-17.5, 7.0), (-15.0, 10.0), (15.0, 10.0), (19.25, 3.0)],
        flare=1.2, camber=0.06, boot=0.25, strakes=1.6 if M["modern"] else 0.75, lap=0.004 if M["modern"] else 0.010, frame=0.6 if M["modern"] else 0.5,
        dish=0.004 if M["modern"] else 0.008, step=0.22, bot_n=10, deck_n=6, top_dz=0.25,
        sig={"bw": 0.5, "bd": 0.5, "keel": 0.25, "sheer": 0.6, "full": 0.5}, holds=[(HOLD[0], HOLD[1], -1.9, 0.55)])

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            if hf > 0.5 and r > H.R_DECK:
                return "m_hull_black"                       # the hold's inside: black, scraped by grabs
            return DECK
        return None
    ob = H.build(top="m_hull_paint", deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", slot_fn=slots, name=VID)
    return H, ob


def gear(H):
    o = []
    zm = float(H.sheer(0.0))
    # coamings round the hold and the arched hatch covers, one per 1.6 m, alternately a shade lighter or rusted
    cx = 2.52 - 0.55
    o.append(sk.box(cx - 0.05, cx + 0.03, HOLD[0], HOLD[1], zm - 0.02, zm + 0.62, "m_hull_paint", 0.01, "coaming_r", "hatch"))
    o.append(sk.box(-cx - 0.03, -cx + 0.05, HOLD[0], HOLD[1], zm - 0.02, zm + 0.62, "m_hull_paint", 0.01, "coaming_l", "hatch"))
    for y in (HOLD[0], HOLD[1]):
        o.append(sk.box(-cx, cx, y - 0.04, y + 0.04, zm - 0.02, zm + 0.62, "m_hull_paint", 0.01, "coaming_end", "hatch"))
    n = int((HOLD[1] - HOLD[0]) / 1.6)
    w = (HOLD[1] - HOLD[0]) / n
    for k in range(n):
        y0 = HOLD[0] + k * w + 0.02
        y1 = y0 + w - 0.04
        lift = 0.0 if k % 5 else 0.03
        rise_ = 0.14 if M["modern"] else 0.32
        cov = sk.slab(lambda x, y: zm + 0.66 + lift + rise_ * (1 - (x / (cx + 0.08)) ** 2), -cx - 0.08, cx + 0.08, y0, y1, 10, 3, 0.03,
                      "m_ship_blue" if (M["modern"] and k % 4 == 2) else GREY, "cover", "hatch", edge_slot=GREY)
        if k % 3 == 1:
            rs.set_tone(cov, 0.12)
        o.append(cov)
        o.append(rs.tube([(x, (y0 + y1) / 2, zm + 0.70 + lift + 0.32 * (1 - (x / (cx + 0.08)) ** 2)) for x in np.linspace(-cx, cx, 9)], 0.012, sk.IRON, 4, name="handle_bar",
                         part="hatch"))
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
    o += sk.house(-xw, xw, y0, y1, zh, zh + 1.25, slot=WHITE, roof=DECK, r=0.3, name="deckhouse", roof_lip=0.06)
    for side in (1, -1):
        for yy in (y0 + 3.0, y0 + 3.9, y0 + 4.8, y1 - 0.6):
            o += sk.porthole(xw + 0.01, yy, zh + 0.75, r=0.15, side=side, slot_rim="m_brass")
    o.append(sk.box(-xw - 0.03, -xw + 0.0, y0 + 0.6, y0 + 1.4, zh + 0.05, zh + 1.15, "m_ship_green", 0.01, "side_door", "deckhouse"))
    o.append(sk.box(0.5, 1.5, y0 + 3.6, y0 + 4.6, zh + 1.31, zh + 1.6, OAK, 0.02, "skylight", "deckhouse"))
    if not M["modern"]:
            # the wheelhouse: varnished timber below the windows, windows all round, a curved roof with an overhang
        zw = zh + 1.31
        wx = 1.15
        o.append(sk.box(-wx, wx, WH[0], WH[1], zw, zw + 1.05, OAK, 0.02, "wh_lower", "wheelhouse"))
        for side in (1, -1):
            o += sk.window_row(wx, WH[0] + 0.1, WH[1] - 0.1, zw + 1.1, zw + 1.85, 3, side=side, frame=OAK, gap=0.1, r=0.03, name="wh_win")
            o.append(sk.box(side * wx - 0.04, side * wx + 0.04, WH[0], WH[1], zw + 1.85, zw + 1.95, OAK, 0.01, "wh_head", "wheelhouse"))
            for yy in (WH[0] + 0.02, WH[1] - 0.06):
                o.append(sk.box(side * wx - 0.06, side * wx + 0.0, yy, yy + 0.06, zw + 1.0, zw + 1.95, OAK, 0.008, "wh_post", "wheelhouse"))
        o += sk.window_row_y(WH[0], -wx + 0.1, wx - 0.1, zw + 1.1, zw + 1.85, 3, toward=-1, frame=OAK, gap=0.1, r=0.03)
        o.append(sk.box(-wx, wx, WH[1] - 0.05, WH[1], zw + 1.05, zw + 1.95, OAK, 0.01, "wh_back", "wheelhouse"))
        o.append(sk.slab(lambda x, y: zw + 2.02 + 0.12 * (1 - (x / 1.35) ** 2), -1.35, 1.35, WH[0] - 0.25, WH[1] + 0.2, 8, 6, 0.05, "m_ship_white", "wh_roof", "wheelhouse"))
        o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 0.25), (0.09, 0.32), (0, 0.33)], "Z", (0.6, WH[0] + 0.5, zw + 2.1), 12, "m_brass", "horn", "wheelhouse"))

    else:
        # a steel wheelhouse on its hydraulic column (it lowers for low bridges), wide windows, a radar scanner on the roof
        zc = zh + 1.31
        o.append(sk.box(-0.35, 0.35, WH[0] + 0.7, WH[0] + 1.4, zc - 0.02, zc + 0.9, "m_ship_grey", 0.02, "wh_column", "wheelhouse", grid=0))
        zw = zc + 0.9
        wx = 1.3
        o.append(sk.box(-wx, wx, WH[0] - 0.3, WH[1], zw, zw + 1.0, "m_ship_white", 0.03, "wh_lower", "wheelhouse", grid=0.6))
        for side in (1, -1):
            o += sk.window_row(wx, WH[0] - 0.2, WH[1] - 0.1, zw + 1.05, zw + 1.85, 2, side=side, frame="m_ship_grey", gap=0.08, r=0.03, name="wh_win")
        o += sk.window_row_y(WH[0] - 0.3, -wx + 0.06, wx - 0.06, zw + 1.05, zw + 1.9, 3, toward=-1, frame="m_ship_grey", gap=0.06, r=0.03)
        o.append(sk.box(-wx, wx, WH[1] - 0.05, WH[1], zw + 1.0, zw + 1.95, "m_ship_white", 0.01, "wh_back", "wheelhouse", grid=0))
        for (xx, yy) in ((wx - 0.04, WH[0] - 0.28), (-wx + 0.04, WH[0] - 0.28), (wx - 0.04, WH[1] - 0.04), (-wx + 0.04, WH[1] - 0.04)):
            o.append(sk.box(xx - 0.04, xx + 0.04, yy - 0.02, yy + 0.04, zw + 1.0, zw + 1.95, "m_ship_white", 0.006, "wh_post", "wheelhouse", grid=0))
        o.append(sk.box(-wx - 0.15, wx + 0.15, WH[0] - 0.5, WH[1] + 0.1, zw + 1.95, zw + 2.05, "m_ship_white", 0.02, "wh_roof", "wheelhouse", grid=0))
        o.append(sk.box(-0.08, 0.08, WH[0] + 0.6, WH[0] + 0.76, zw + 2.05, zw + 2.55, "m_ship_grey", 0.01, "radar_post", "wheelhouse", grid=0))
        o.append(sk.box(-0.75, 0.75, WH[0] + 0.62, WH[0] + 0.74, zw + 2.55, zw + 2.68, "m_ship_dark", 0.01, "radar", "wheelhouse", grid=0))
        o.append(rs.revolve([(0, 0), (0.06, 0), (0.06, 0.2), (0.09, 0.24), (0, 0.3)], "Z", (-0.9, WH[1] - 0.3, zw + 2.05), 10, "emit_nav_white", "mast_light", "wheelhouse"))
    # the stack: black, with its cap, aft of the wheelhouse; the dinghy on its davits; the washing; the bicycle
    sy = WH[1] + 1.0
    if M["modern"]:
        for xx in (-1.1, -0.75):
            o.append(rs.revolve([(0, 0), (0.08, 0), (0.08, 2.2), (0.065, 2.25), (0, 2.25)], "Z", (xx, sy, zh + 1.31), 12, "m_iron", "exhaust", "aft"))
    else:
        o.append(rs.revolve([(0, 0), (0.17, 0), (0.15, 2.4), (0.17, 2.42), (0.17, 2.5), (0, 2.5)], "Z", (-0.9, sy, zh + 1.31), 14, BLK, "stack", "aft"))
        o.append(rs.revolve([(0, 0), (0.32, 0), (0.30, 0.04), (0, 0.18)], "Z", (-0.9, sy, zh + 1.31 + 2.62), 14, BLK, "stack_cap", "aft"))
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
    o += H.strake_bar(-17.0, 18.6, float(H.sheer(0.0)) - 0.12, r=0.045, slot=BLK, name="rubbing_high")
    o += sk.rail([(2.0, 17.4, float(H.sheer(17.4))), (2.0, 18.6, float(H.sheer(18.6))), (1.5, 19.15, float(H.sheer(19.15)))], h=0.9, posts=0.9, slot=WHITE, rows=2, name="stern_rail")
    o += sk.rail([(-2.0, 17.4, float(H.sheer(17.4))), (-2.0, 18.6, float(H.sheer(18.6))), (-1.5, 19.15, float(H.sheer(19.15)))], h=0.9, posts=0.9, slot=WHITE, rows=2, name="stern_rail")
    return o


VARIANTS = {
    "ship_motorbarge_1905_a": dict(modern=False, era=1905, era_to=1965, speed=14, cap=350, paint="#24392c", age=0.65,
                                   notes="Riveted motor barge of about 1910, a family aboard. Diesel (hot-bulb) exhaust at exhaust_main: a thin grey-blue puff."),
    "ship_motorbarge_1965_a": dict(modern=True, era=1965, era_to=2050, speed=16, cap=400, paint="#1f2b3a", age=0.5,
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
               "helm": [0.0, WH[0] + 0.8, zh + 2.6], "door": [-2.1, HOUSE[0] + 1.0, zh]}
    if v["modern"]:
        anchors["car"] = [0.0, 18.0, float(H.sheer(18.0)) + 0.02]
    info = dict(length=38.5, beam=5.05, draught=2.4, draught_empty=0.8, freeboard=0.62, max_speed_kmh=v["speed"], era=v["era"], era_to=v["era_to"], capacity_t=v["cap"],
                cargo=["coal", "grain", "goods", "stone", "steel", "wood", "paper"], waters=["canal", "river"], paint_default=v["paint"])
    if args.get("local") or sk.LOCAL:
        sk.local_shot(VID, [body], views=str(args.get("views", "q,side,front,top")).split(","))
        return
    rust_k = 0.6 if v["modern"] else 1.0
    return sk.export(VID, body, {}, [], anchors, info, v["notes"], age=v["age"], mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[(-18.3, 0.9, 1, 1.0), (-18.3, 0.9, -1, 1.0)] + [(y, 0.5, s, 0.6) for y in np.arange(-15.0, 16.0, 3.7) for s in (1, -1)],
                                         scuffs=[(-17.0, 17.0, -0.1, 0.65)], strength=rust_k), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
