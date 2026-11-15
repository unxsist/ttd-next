"""ship_containerbarge_1990_a: a canal container barge of about 1992, 20 TEU two high (1990-).

    tools/buildpc/bl.sh ships art/blender/ships/containerbarge.py [-- --noexport]

45 m, 5.9 m beam (it fits the 6 m locks and the 46 m chamber of a 6-tile lock), 2.6 m loaded, 0.9 m light. A welded box
hull with a spoon bow and a raised foredeck, one open hold with high coamings that takes two twenty-foot boxes abreast and
five along, two high (the cargo part, shown when loaded); aft the living quarters under a low white house, the wheelhouse on
its hydraulic column (it drops for low bridges), radar, the skipper's car on the after deck (anchor car), the twin exhausts.
The company's colour on the hull, its secondary on the coamings' tops and the sheer band.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
import terminal  # noqa: E402

VID = "ship_containerbarge_1990_a"
L = 45.0
DZ = 0.75
HOLD = (-18.6, 13.4)
CX = 2.5                       # the hold's half-width inside the coamings
Z_FLOOR = -2.0
P1, P2, WHITE, BLK, GREY, DECK = "m_hull_paint", "m_hull_paint2", "m_ship_white", "m_ship_black", "m_ship_grey", "m_ship_deck"
BOXES = ["m_box_red", "m_box_blue", "m_box_green", "m_box_grey", "m_box_orange", "m_box_white", "m_box_brown"]


def hull():
    H = sk.Hull(
        L,
        sheer=[(-22.5, DZ + 1.0), (-21.0, DZ + 0.75), (-19.4, DZ + 0.7), (-19.2, DZ + 0.05), (0.0, DZ), (16.0, DZ + 0.05), (22.5, DZ + 0.35)],
        keel=[(-22.5, DZ + 0.5), (-22.2, -0.4), (-21.4, -2.2), (-20.2, -2.6), (19.0, -2.6), (21.4, -1.8), (22.3, -0.6), (22.5, 0.1)],
        bw=[(-22.5, 1.0), (-21.6, 2.3), (-20.4, 2.9), (-19.0, 2.95), (19.5, 2.95), (21.6, 2.6), (22.5, 2.0)],
        bd=[(-22.5, 1.4), (-21.6, 2.55), (-20.4, 2.95), (-19.0, 2.95), (19.5, 2.95), (21.6, 2.85), (22.5, 2.5)],
        full=[(-22.5, 3.0), (-20.5, 7.0), (-18.0, 12.0), (19.0, 12.0), (22.5, 4.0)],
        flare=1.1, camber=0.04, boot=0.3, strakes=1.4, lap=0.003, frame=0.6, dish=0.003, step=0.25, bot_n=10, deck_n=6, top_dz=0.25,
        sig={"bw": 0.4, "bd": 0.4, "keel": 0.3, "sheer": 0.3, "full": 0.5}, breaks=[-19.4, -19.2], holds=[(HOLD[0], HOLD[1], Z_FLOOR, 2.95 - CX)])

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            if hf > 0.5 and r > H.R_DECK:
                return "m_hull_black"
            return DECK
        return None
    ob = H.build(top=P1, deck=DECK, under="nosnow_hull_under", boot=BLK, slot_fn=slots, name=VID)
    return H, ob


def gear(H):
    o = []
    z = DZ - 0.02
    hc = 1.0
    for side in (1, -1):
        o.append(sk.box(side * CX - 0.05, side * CX + 0.05, HOLD[0], HOLD[1], z, z + hc, P1, 0.01, "coaming", "hatch", grid=1.2))
        o.append(sk.box(side * CX - 0.1, side * CX + 0.1, HOLD[0] - 0.05, HOLD[1] + 0.05, z + hc, z + hc + 0.05, P2, 0.008, "coaming_cap", "hatch", grid=1.2))
    for y in HOLD:
        o.append(sk.box(-CX, CX, y - 0.05, y + 0.05, z, z + hc, P1, 0.01, "coaming_end", "hatch", grid=0))
    o += H.strake_bar(-21.5, 22.0, DZ - 0.12, r=0.05, slot=P2, name="sheer_band")
    o += H.strake_bar(-21.0, 21.8, 0.3, r=0.06, slot=BLK, name="rubbing")
    # the foredeck: anchor winch, bollards, the mast with its light, a rail
    zf = float(H.sheer(-20.6))
    o.append(rs.revolve([(0, -0.6), (0.18, -0.6), (0.2, -0.25), (0.2, 0.25), (0.18, 0.6), (0, 0.6)], "X", (0.0, -21.3, zf + 0.35), 14, "m_ship_green", "anchor_winch", "bow"))
    for side in (1, -1):
        o += sk.bollard(side * 2.1, -20.0, float(H.sheer(-20.0)), r=0.11, h=0.38, slot=BLK)
        o += sk.bollard(side * 2.3, 21.3, float(H.sheer(21.3)), r=0.11, h=0.38, slot=BLK)
        o += sk.rail(H.edge_path(-22.4, -19.5, side, inset=0.05), h=0.9, posts=0.9, slot=WHITE, rows=2, name="bow_rail")
        for y in (-12.0, -2.0, 8.0):
            o += sk.tyre_fender(side * float(H.bd(y)), y, 0.2, r=0.3, side=side, rope_to=(side * (float(H.bd(y)) - 0.05), y, DZ))
    o.append(sk.mast(0.0, -20.2, zf, zf + 4.5, 0.07, 0.05, slot=WHITE, name="bow_mast"))
    # the house aft, the wheelhouse on its column, radar, exhausts
    zh = float(H.sheer(15.0))
    y0, y1 = 14.2, 19.8
    o += sk.house(-2.3, 2.3, y0, y1, zh, zh + 1.3, slot=WHITE, roof=GREY, r=0.25, name="house", roof_lip=0.06)
    for side in (1, -1):
        for yy in np.arange(y0 + 0.7, y1 - 0.3, 1.1):
            o += sk.window_row(2.3, yy - 0.35, yy + 0.35, zh + 0.6, zh + 1.05, 1, side=side, frame=GREY, gap=0.1, r=0.05, name="house_win")
    zc = zh + 1.36
    o.append(sk.box(-0.4, 0.4, y0 + 0.6, y0 + 1.4, zc, zc + 1.6, GREY, 0.02, "wh_column", "wheelhouse", grid=0))
    zw = zc + 1.6
    o.append(sk.box(-1.45, 1.45, y0 - 0.2, y0 + 2.2, zw, zw + 1.0, WHITE, 0.03, "wh_lower", "wheelhouse", grid=0.6))
    o.append(sk.box(-1.45, 1.45, y0 - 0.21, y0 - 0.15, zw + 1.0, zw + 1.95, "glass_ship", 0.004, "wh_screen", "wheelhouse", grid=0))
    for side in (1, -1):
        o.append(sk.box(side * 1.45 - 0.03, side * 1.45 + 0.03, y0 - 0.15, y0 + 2.15, zw + 1.0, zw + 1.95, "glass_ship", 0.004, "wh_side_glass", "wheelhouse", grid=0))
    o.append(sk.box(-1.45, 1.45, y0 + 2.15, y0 + 2.2, zw + 1.0, zw + 1.95, WHITE, 0.004, "wh_back", "wheelhouse", grid=0))
    for (xx, yy) in ((1.42, y0 - 0.18), (-1.42, y0 - 0.18), (1.42, y0 + 2.17), (-1.42, y0 + 2.17)):
        o.append(sk.box(xx - 0.04, xx + 0.04, yy - 0.04, yy + 0.04, zw + 1.0, zw + 1.95, WHITE, 0.005, "wh_post", "wheelhouse", grid=0))
    o.append(sk.box(-1.6, 1.6, y0 - 0.4, y0 + 2.3, zw + 1.95, zw + 2.05, P2, 0.02, "wh_roof", "wheelhouse", grid=0))
    o.append(sk.box(-0.06, 0.06, y0 + 1.0, y0 + 1.12, zw + 2.05, zw + 2.5, GREY, 0.005, "radar_post", "wheelhouse", grid=0))
    o.append(sk.box(-0.8, 0.8, y0 + 1.0, y0 + 1.12, zw + 2.5, zw + 2.62, "m_ship_dark", 0.01, "radar", "wheelhouse", grid=0))
    for xx in (-1.6, -1.25):
        o.append(rs.revolve([(0, 0), (0.08, 0), (0.08, 2.4), (0.065, 2.45), (0, 2.45)], "Z", (xx, y1 - 0.6, zh + 1.36), 12, BLK, "exhaust", "aft"))
    o += sk.rail([(2.4, y1 + 0.2, float(H.sheer(y1 + 0.2))), (2.4, 21.9, float(H.sheer(21.9))), (-2.4, 21.9, float(H.sheer(21.9))), (-2.4, y1 + 0.2, float(H.sheer(y1 + 0.2)))],
                 h=0.9, posts=1.0, slot=WHITE, rows=2, name="stern_rail")
    return o, dict(zh=zh, zw=zw, y0=y0, y1=y1)


def boxes():
    """Twenty-foot boxes two abreast, five along, two high (a few gaps on top), corrugations where they can be seen."""
    from mathutils import Matrix
    rng = np.random.default_rng(1992)
    o = []
    zb0 = Z_FLOOR + 0.05                    # on the hold's floor: the top tier stands about 1.5 m over the coamings
    for row in range(5):
        ya = HOLD[0] + 0.25 + row * 6.15
        for col, xa in enumerate((-CX + 0.04, 0.04)):
            for tier in range(2):
                if tier == 1 and rng.random() < 0.15:
                    continue
                sl = BOXES[int(rng.integers(0, len(BOXES)))]
                parts = terminal.container(0.0, 0.0, 0.0, sl, rng, ribs=(col == 1, col == 0), doors=(1 if row == 4 else None))
                for p in parts:
                    # along X -> along Y: the box's length runs aft
                    p.data.transform(Matrix.Translation((xa + 2.44, ya, zb0 + tier * 2.62)) @ Matrix.Rotation(math.pi / 2, 4, "Z"))
                    o.append(p)
    return o


def build(args):
    sk.init()
    H, body = hull()
    g, n = gear(H)
    body = sk.finish([body] + [p for p in g if p is not None], VID)
    bx = sk.part_mesh(boxes(), VID + "_boxes")
    entries = [{"mesh": VID + "_boxes", "kind": "cargo", "at": [0.0, 0.0, 0.0], "cargo": ["*"]}]
    zh, zw, y0, y1 = n["zh"], n["zw"], n["y0"], n["y1"]
    anchors = {"bow": [0.0, -22.4, 0.0], "stern": [0.0, 22.3, 0.0], "exhaust_main": [-1.4, y1 - 0.6, zh + 3.8], "prop_main": [0.0, 21.2, -1.8],
               "light_mast": [0.0, -20.2, float(H.sheer(-20.2)) + 4.6], "light_port": [1.5, y0, zw + 1.9], "light_starboard": [-1.5, y0, zw + 1.9],
               "helm": [0.0, y0 + 1.0, zw + 0.02], "car": [0.0, 21.0, float(H.sheer(21.0)) + 0.02]}
    info = dict(length=45.0, beam=5.9, draught=2.6, draught_empty=0.9, freeboard=DZ, max_speed_kmh=14, era=1990, era_to=2050, teu=20, capacity_t=400,
                cargo=["goods"], waters=["canal", "river"], paint_default="#2a4fa0")
    notes = ("Canal container barge of about 1992 (fits a 6-tile lock), 20 TEU two high (part _boxes, kind cargo). Diesel exhaust at exhaust_main. "
             "Anchor car: the skipper's car on the after deck, turned across the boat.")
    return sk.export(VID, body, {VID + "_boxes": bx}, entries, anchors, info, notes, age=0.45, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[(y, 0.4, s, 0.5) for y in (-15.0, -5.0, 5.0) for s in (1, -1)], scuffs=[(-20.0, 20.0, -0.1, DZ - 0.1)],
                                         strength=0.6), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
