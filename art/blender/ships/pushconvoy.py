"""ship_pushconvoy_2025_a: an electric canal push convoy of about 2027, a pusher and a dumb barge locked together (2025-).

    tools/buildpc/bl.sh ships art/blender/ships/pushconvoy.py [-- --noexport]

46 m over both (it fills a 6-tile lock's 46 m chamber), 5.9 m beam, 2.8 m loaded. Ahead the barge: a plain box hull with a
raked swim at the bow, one long open hold with high coamings, the load as cargo parts (coal, ore, grain heaps with their
fill; plank bundles; containers for goods; covers for the rest). Astern the pusher, its blunt push-knees against the barge's
transom and the coupling winches and wires between them: a short, high-sided hull, the battery room under two swappable
power containers in the company's colours, solar panels on their roofs, a low glazed wheelhouse on its lifting column, a
small mast with the lights and radar. Electric: no exhaust.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
import terminal  # noqa: E402

VID = "ship_pushconvoy_2025_a"
L = 46.0
B_Y = (-23.0, 9.0)        # the barge along y (32 m)
P_Y = (9.15, 23.0)        # the pusher (13.85 m)
DZ = 0.9
HOLD = (-19.6, 7.6)
CX = 2.5
Z_FLOOR = -2.3
P1, P2, WHITE, BLK, GREY, DECK = "m_hull_paint", "m_hull_paint2", "m_ship_white", "m_ship_black", "m_ship_grey", "m_ship_deck"


def barge_hull():
    y0, y1 = B_Y
    H = sk.Hull(
        y1 - y0,
        sheer=[(-16.0, DZ + 0.55), (-14.0, DZ + 0.1), (-12.0, DZ), (16.0, DZ)],
        keel=[(-16.0, DZ - 0.1), (-15.2, -1.2), (-13.4, -2.8), (15.6, -2.8), (16.0, -2.6)],
        bw=[(-16.0, 2.6), (-15.0, 2.9), (-13.5, 2.95), (16.0, 2.95)],
        bd=[(-16.0, 2.8), (-15.0, 2.95), (16.0, 2.95)],
        full=[(-16.0, 4.0), (-13.5, 12.0), (16.0, 12.0)],
        flare=1.0, camber=0.03, boot=0.4, strakes=1.4, lap=0.003, frame=0.6, dish=0.003, step=0.3, bot_n=10, deck_n=6, top_dz=0.3,
        sig={"bw": 0.3, "bd": 0.3, "keel": 0.3, "sheer": 0.3, "full": 0.3}, holds=[(HOLD[0] - (y0 + y1) / 2, HOLD[1] - (y0 + y1) / 2, Z_FLOOR, 2.95 - CX)])
    cy = (y0 + y1) / 2

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            return "m_hull_black" if (hf > 0.5 and r > H.R_DECK) else DECK
        return None
    ob = H.build(top=P1, deck=DECK, under="nosnow_hull_under", boot=BLK, slot_fn=slots, name="barge", cap_rear=P1)
    rs.move(ob, 0.0, cy, 0.0)
    return H, cy, ob


def pusher_hull():
    y0, y1 = P_Y
    H = sk.Hull(
        y1 - y0,
        sheer=[(-6.925, DZ + 0.9), (0.0, DZ + 0.75), (6.925, DZ + 0.9)],
        keel=[(-6.925, -2.4), (5.0, -2.6), (6.6, -1.4), (6.925, -0.6)],
        bw=[(-6.925, 2.85), (4.0, 2.9), (6.0, 2.6), (6.925, 2.1)],
        bd=[(-6.925, 2.95), (4.0, 2.95), (6.0, 2.8), (6.925, 2.4)],
        full=[(-6.925, 10.0), (4.0, 8.0), (6.925, 4.0)],
        flare=1.0, camber=0.04, boot=0.35, strakes=1.2, lap=0.003, frame=0.6, dish=0.003, step=0.2, bot_n=9, deck_n=5, top_dz=0.3,
        sig={"bw": 0.3, "bd": 0.3, "keel": 0.3, "sheer": 0.3, "full": 0.3})
    cy = (y0 + y1) / 2
    ob = H.build(top=P1, deck=GREY, under="nosnow_hull_under", boot=BLK, name="pusher", cap_front=P1, cap_rear=P1)
    rs.move(ob, 0.0, cy, 0.0)
    return H, cy, ob


def barge_gear(H, cy):
    o = []
    z = DZ - 0.02
    hc = 1.1
    for side in (1, -1):
        o.append(sk.box(side * CX - 0.06, side * CX + 0.06, HOLD[0], HOLD[1], z, z + hc, P1, 0.01, "coaming", "hatch", grid=1.2))
        o.append(sk.box(side * CX - 0.1, side * CX + 0.1, HOLD[0] - 0.05, HOLD[1] + 0.05, z + hc, z + hc + 0.05, P2, 0.008, "coaming_cap", "hatch", grid=1.2))
        o += sk.bollard(side * 2.3, -21.2, float(H.sheer(-21.2 - cy)), r=0.11, h=0.38, slot=BLK)
        o += sk.bollard(side * 2.3, 8.2, float(H.sheer(8.2 - cy)), r=0.11, h=0.38, slot=BLK)
    for y in HOLD:
        o.append(sk.box(-CX, CX, y - 0.06, y + 0.06, z, z + hc, P1, 0.01, "coaming_end", "hatch", grid=0))
    # the operator on the coamings, the barge's number at its bow (2d's convoy_2025)
    o += sk.flat_mark("convoy_2025", (0.0, 0.15, 1.0, 0.48), CX + 0.06, -6.0, z + 0.55, 7.0, 0.6, slot=P2, cols=280)
    o += sk.flat_mark("convoy_2025", (0.0, 0.52, 0.5, 0.85), CX + 0.06, -16.5, z + 0.55, 1.6, 0.6, slot=P2, cols=120, name="number")
    # the sheer band, built in the barge hull's own frame (centred at y = 0), moved to its place
    for ob in H.strake_bar(-15.5, 15.8, DZ - 0.12, r=0.05, slot=P2, name="sheer_band"):
        o.append(rs.move(ob, 0.0, cy, 0.0))
    # the bow: a navigation mast with its lights, a small anchor winch, the numbers come from 2d later
    zb = float(H.sheer(-21.8 - cy))
    o.append(sk.mast(0.0, -21.8, zb, zb + 3.0, 0.06, 0.04, slot=WHITE, name="bow_mast"))
    o.append(rs.revolve([(0, -0.5), (0.16, -0.5), (0.18, 0.0), (0.16, 0.5), (0, 0.5)], "X", (0.0, -22.3, zb + 0.32), 14, "m_ship_green", "anchor_winch", "bow"))
    return o


def pusher_gear(H, cy):
    o = []
    y0, y1 = P_Y
    zd = DZ + 0.78
    # push knees against the barge's transom, the coupling winches and their wires
    for side in (1, -1):
        o.append(sk.box(side * 1.6 - 0.25, side * 1.6 + 0.25, y0 - 0.12, y0 + 0.4, -0.6, zd + 0.3, BLK, 0.03, "push_knee", "push", grid=0))
        o.append(rs.revolve([(0, -0.3), (0.2, -0.3), (0.2, 0.3), (0, 0.3)], "X", (side * 2.2, y0 + 1.0, zd + 0.35), 14, "m_ship_yellow", "coupling_winch", "push"))
        o.append(sk.stay((side * 2.3, y0 + 1.0, zd + 0.4), (side * 2.6, 6.0, DZ + 0.3), r=0.02, slot="m_iron", name="coupling_wire"))
        o.append(sk.stay((side * 2.3, y0 + 1.0, zd + 0.4), (-side * 2.4, 6.5, DZ + 0.3), r=0.02, slot="m_iron", name="coupling_wire_x"))
    # two power containers (20 ft, in the company's colours) on the battery room, solar panels on their roofs
    from mathutils import Matrix
    rng = np.random.default_rng(2027)
    for k, xa in enumerate((-2.5, 0.06)):
        parts = terminal.container(0.0, 0.0, 0.0, P1 if k == 0 else P2, rng, ribs=(k == 1, k == 0), doors=None)
        for p in parts:
            p.data.transform(Matrix.Translation((xa + 2.44, y0 + 2.3, zd + 0.02)) @ Matrix.Rotation(math.pi / 2, 4, "Z"))
            o.append(p)
        o.append(sk.box(xa + 0.08, xa + 2.36, y0 + 2.45, y0 + 8.2, zd + 2.62, zd + 2.68, "m_solar", 0.005, "solar", "power", grid=0))
    # the wheelhouse on its lifting column aft of the power containers, glazed all round, a light mast with the radar
    zc = zd + 0.05
    o.append(sk.box(-0.45, 0.45, y1 - 4.4, y1 - 3.5, zc, zc + 2.4, GREY, 0.02, "wh_column", "wheelhouse", grid=0))
    zw = zc + 2.4
    o.append(sk.box(-1.7, 1.7, y1 - 5.6, y1 - 2.6, zw, zw + 0.95, WHITE, 0.03, "wh_lower", "wheelhouse", grid=0.6))
    o.append(sk.box(-1.72, 1.72, y1 - 5.62, y1 - 2.58, zw + 0.95, zw + 1.9, "glass_ship", 0.004, "wh_glass", "wheelhouse", grid=0))
    for (xx, yy) in ((1.66, y1 - 5.56), (-1.66, y1 - 5.56), (1.66, y1 - 2.64), (-1.66, y1 - 2.64)):
        o.append(sk.box(xx - 0.05, xx + 0.05, yy - 0.05, yy + 0.05, zw + 0.95, zw + 1.9, WHITE, 0.005, "wh_post", "wheelhouse", grid=0))
    o.append(sk.box(-1.9, 1.9, y1 - 5.8, y1 - 2.4, zw + 1.9, zw + 2.02, P2, 0.02, "wh_roof", "wheelhouse", grid=0))
    o.append(sk.box(-0.06, 0.06, y1 - 4.2, y1 - 4.08, zw + 2.02, zw + 3.4, WHITE, 0.005, "light_mast", "wheelhouse", grid=0))
    o.append(rs.revolve([(0, 0), (0.25, 0), (0.25, 0.25), (0, 0.3)], "Z", (0.0, y1 - 4.14, zw + 3.4), 16, WHITE, "radar_dome", "wheelhouse"))
    # rails, bollards, the stern fender
    for side in (1, -1):
        o += sk.rail([(side * 2.85, y1 - 9.5, zd), (side * 2.85, y1 - 0.4, zd)], h=0.95, posts=1.1, slot=WHITE, rows=2, name="rail")
        o += sk.bollard(side * 2.4, y1 - 0.8, zd, r=0.1, h=0.35, slot=BLK)
    o.append(rs.tube([(-2.2, y1 + 0.05, 0.6), (2.2, y1 + 0.05, 0.6)], 0.25, "nosnow_rubber", 12, name="stern_fender", part="pusher"))
    for ob in H.strake_bar(-6.5, 6.8, DZ + 0.5, r=0.05, slot=P2, name="p_band"):
        o.append(rs.move(ob, 0.0, cy, 0.0))
    return o, zw


def loads():
    """The barge's load as cargo parts, its heaps' origins on the hold floor."""
    from mathutils import Matrix
    out = []
    crest = DZ + 1.1 + 0.7
    for suf, ids, slot, seed, sl in (("coal", ["coal"], "m_coal", 1.4, 0.62), ("ore", ["iron_ore"], "m_load_ore", 2.6, 0.72), ("grain", ["grain", "flour"], "m_load_grain", 3.1, 0.5)):
        h = sk.bulk_heap(-CX + 0.05, CX - 0.05, HOLD[0] + 0.06, HOLD[1] - 0.06, crest - (0.35 if suf == "ore" else 0.0), slot, seed=seed, name=suf, slope=sl, base=DZ - 0.3)
        out.append((suf, ids, [h], True))
    # containers for goods: two abreast, four along, two high
    rng = np.random.default_rng(2028)
    boxes = []
    for row in range(4):
        ya = HOLD[0] + 0.3 + row * 6.75
        for col, xa in enumerate((-CX + 0.04, 0.04)):
            for tier in range(2):
                if tier == 1 and rng.random() < 0.2:
                    continue
                sl = ["m_box_red", "m_box_blue", "m_box_green", "m_box_teal", "m_box_orange", "m_box_white"][int(rng.integers(0, 6))]
                for p in terminal.container(0.0, 0.0, 0.0, sl, rng, ribs=(col == 1, col == 0), doors=None):
                    p.data.transform(Matrix.Translation((xa + 2.44, ya, Z_FLOOR + 0.05 + tier * 2.62)) @ Matrix.Rotation(math.pi / 2, 4, "Z"))
                    boxes.append(p)
    out.append(("boxes", ["goods"], boxes, False))
    return out


def build(args):
    sk.init()
    Hb, cyb, barge = barge_hull()
    Hp, cyp, pusher = pusher_hull()
    pg, zw = pusher_gear(Hp, cyp)
    body = sk.finish([barge, pusher] + [p for p in barge_gear(Hb, cyb) + pg if p is not None], VID)
    parts, entries = {}, []
    for suf, ids, objs, fill in loads():
        mid = f"{VID}_{suf}"
        ob = sk.part_mesh(objs, mid)
        e = {"mesh": mid, "kind": "cargo", "at": [0.0, 0.0, 0.0], "cargo": ids}
        if fill:
            rs.move(ob, 0.0, 0.0, -Z_FLOOR)
            e["at"] = [0.0, 0.0, Z_FLOOR]
            e["fill"] = "scale_z"
        parts[mid] = ob
        entries.append(e)
    y1 = P_Y[1]
    anchors = {"bow": [0.0, -22.9, 0.0], "stern": [0.0, 23.0, 0.0], "prop_main": [0.0, 21.5, -1.8], "light_mast": [0.0, y1 - 4.14, zw + 3.7],
               "light_port": [1.75, y1 - 5.6, zw + 1.4], "light_starboard": [-1.75, y1 - 5.6, zw + 1.4], "helm": [0.0, y1 - 4.0, zw + 0.02]}
    info = dict(length=46.0, beam=5.9, draught=2.8, draught_empty=0.8, freeboard=DZ, max_speed_kmh=13, era=2025, era_to=2050, capacity_t=1200,
                cargo=["coal", "iron_ore", "grain", "flour", "goods", "steel", "wood", "planks", "paper", "pulp"], waters=["canal", "river"], paint_default="#2c5e46")
    notes = ("Electric canal push convoy of about 2027: the dumb barge ahead and the pusher astern as one vessel (46 m: it fills a 6-tile lock). No exhaust. "
             "Cargo parts by cargo id: coal, ore and grain heaps (fill scale_z), containers for goods; other loads have none (an open hold, load out of sight).")
    return sk.export(VID, body, parts, entries, anchors, info, notes, age=0.3, mask_size=2048,
                     marks=None, dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
