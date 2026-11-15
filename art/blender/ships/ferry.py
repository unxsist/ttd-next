"""ship_ferry_1965_a: a ro-ro passenger and car ferry of about 1966 for short sea crossings and estuaries (1965-2040).

    tools/buildpc/bl.sh ships art/blender/ships/ferry.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/ferry.py -- --local

95 m, 17 m beam, 600 passengers and their cars. A welded hull with a raked stem and a transom stern with its car door, the
hull's livery (m_hull_paint, dark blue here) up to the car deck, the white superstructure above it: a promenade deck with its
rails and a band of saloon windows, a boat deck with six lifeboats a side under gravity davits, the bridge forward with its
wings and wide windows, a radar mast over it (the scanner is a part: kind rotor, axis Z, it turns), and one big streamlined
funnel aft of midships in the company's colours. Ventilators, liferaft canisters, mooring decks fore and aft.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_ferry_1965_a"
L = 95.0
CAR_Z = 6.6             # the hull's deck (the car deck's roof, the first superstructure deck) above the loaded waterline
D1, D2, D3 = 3.1, 2.9, 2.9   # deck heights of the promenade deck, the boat deck house, the bridge deck
SUP = (-31.0, 38.5)     # the superstructure's extent along y
WHITE, BLK, RED, DECK, GREY, BLUE, OAK = "m_ship_white", "m_ship_black", "m_ship_red", "m_ship_green", "m_ship_grey", "m_ship_blue", "m_timber_oak"
P1, P2 = "m_hull_paint", "m_hull_paint2"      # the company's pair: hull and funnel, bands and lettering
ORANGE = "m_box_orange"


def hull():
    H = sk.Hull(
        L,
        sheer=[(-47.5, CAR_Z + 2.4), (-40.0, CAR_Z + 1.0), (-28.0, CAR_Z + 0.25), (0.0, CAR_Z), (30.0, CAR_Z + 0.1), (47.5, CAR_Z + 0.5)],
        keel=[(-47.5, CAR_Z + 2.0), (-46.0, 1.0), (-44.5, -2.8), (-42.0, -4.2), (34.0, -4.2), (41.0, -3.6), (45.0, -1.5), (47.5, -0.3)],
        bw=[(-47.5, 0.05), (-44.0, 1.8), (-38.0, 5.2), (-28.0, 7.9), (-15.0, 8.45), (25.0, 8.45), (36.0, 8.1), (43.0, 7.0), (47.5, 5.8)],
        bd=[(-47.5, 0.15), (-44.0, 3.4), (-38.0, 6.6), (-28.0, 8.35), (-15.0, 8.5), (25.0, 8.5), (36.0, 8.45), (43.0, 8.1), (47.5, 7.4)],
        full=[(-47.5, 1.3), (-38.0, 2.4), (-20.0, 6.0), (25.0, 6.0), (40.0, 3.4), (47.5, 4.5)],
        flare=2.0, camber=0.2, boot=0.6, strakes=1.8, lap=0.006, frame=0.7, dish=0.0, step=0.56, bot_n=11, deck_n=6, top_dz=0.4,
        sig={"bw": 2.0, "bd": 2.0, "keel": 0.8, "sheer": 2.0, "full": 2.0})
    ob = H.build(top="m_hull_paint", deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", name=VID)
    return H, ob


def plan(y0, y1, hw_fn, nose=6.0, grow=0.0):
    """A tier's outline: half width hw_fn(y), its front rounded over `nose` metres; grown by `grow` all round."""
    ys = list(np.linspace(y0, y1, max(10, int((y1 - y0) / 0.8))))
    pts = []
    for y in ys:
        f = min(1.0, (y - y0) / nose)
        pts.append(((hw_fn(y) * (0.55 + 0.45 * math.sqrt(max(f, 0.0)))) + grow, y))
    out = [(x, y) for (x, y) in pts] + [(-x, y) for (x, y) in reversed(pts)]
    if grow:
        out = [(x, y - grow * (1.0 - min(1.0, (y - y0) / nose))) for (x, y) in out]
    return out


def deck_block(y0, y1, z0, h, hw_fn, slot=WHITE, name="deck", r=0.6, nose=6.0, cap=None, cap_grow=0.25, cap_slot=DECK):
    """One superstructure tier with a rounded front, and (cap) the deck plate over it following its plan, overhanging a little."""
    o = [rs.plate(plan(y0, y1, hw_fn, nose), h, slot, "+Z", z0 + h, name=name, part=name, chamfer=0.02, grid=1.0)]
    if cap:
        o.append(rs.plate(plan(y0, y1, hw_fn, nose, grow=cap_grow), 0.16, cap_slot, "+Z", z0 + h + 0.16, name=name + "_deck", part=name, chamfer=0.02, grid=1.5))
    return o


def superstructure(H):
    o = []
    hw = lambda y: float(H.bd(y)) - 0.6  # noqa: E731
    z1 = CAR_Z + 0.05
    # tier 1: the promenade deck house (lounges), full width less the walkway
    o += deck_block(SUP[0], SUP[1], z1, D1, lambda y: hw(y) - 0.9, name="tier1", nose=9.0, cap=True, cap_grow=0.85)
    z2 = z1 + D1 + 0.16
    o += deck_block(SUP[0] + 4.0, SUP[1] - 6.0, z2, D2, lambda y: hw(y) - 2.6, name="tier2", nose=7.0, cap=True, cap_grow=0.6)
    z3 = z2 + D2 + 0.16
    # tier 3: the bridge and officers' house forward
    o += deck_block(SUP[0] + 6.5, SUP[0] + 20.0, z3, D3, lambda y: hw(y) - 3.6, name="bridge_house", nose=0.6, cap=True, cap_grow=0.3, cap_slot=WHITE)
    zt = z3 + D3
    # the bridge windows: a wide band across the front, raked; the wings out to the ship's side
    yb = SUP[0] + 6.5
    o += sk.window_row_y(yb, -4.1, 4.1, z3 + 1.15, z3 + 2.2, 7, toward=-1, frame=WHITE, gap=0.09, r=0.03)       # the full-width bridge front
    for xs_ in (-3.0, 3.0):            # searchlights on the visor, the horns
        o.append(rs.revolve([(0, 0), (0.16, 0), (0.18, 0.24), (0, 0.26)], "Y", (xs_, yb - 0.4, z3 + 2.6), 12, "m_ship_dark", "searchlight", "bridge"))
    o.append(rs.revolve([(0.0, 0.0), (0.07, 0.0), (0.08, 0.35), (0.16, 0.5), (0.0, 0.5)], "Y", (1.2, yb + 1.5, zt + 0.15), 10, "m_brass", "horn", "bridge"))
    o.append(sk.box(-4.4, 4.4, yb - 0.75, yb + 0.6, z3 + 2.32, z3 + 2.42, WHITE, 0.02, "sun_visor", "bridge", grid=0))
    for k in range(5):
        xv = -3.6 + k * 1.8
        o.append(sk.box(xv - 0.04, xv + 0.04, yb - 0.7, yb, z3 + 2.2, z3 + 2.32, WHITE, 0.005, "visor_bracket", "bridge", grid=0))
    for side in (1, -1):
        o.append(sk.box(min(side * 4.5, side * 8.4), max(side * 4.5, side * 8.4), yb + 1.0, yb + 3.4, z3 - 0.02, z3 + 0.12, DECK, 0.01, "wing", "bridge"))
        o.append(sk.box(min(side * 8.3, side * 8.42), max(side * 8.3, side * 8.42), yb + 1.0, yb + 3.4, z3 + 0.12, z3 + 1.25, WHITE, 0.01, "wing_screen", "bridge"))
        o.append(sk.box(min(side * 4.5, side * 8.42), max(side * 4.5, side * 8.42), yb + 0.97, yb + 1.03, z3 + 0.12, z3 + 1.25, WHITE, 0.01, "wing_front", "bridge"))
        o += sk.window_row(4.95, yb + 2.0, yb + 8.0, z3 + 1.25, z3 + 2.1, 4, side=side, frame=WHITE, gap=0.4, r=0.04, name="br_side")
    # window bands: tier 1 lounges (big), tier 2 cabins (smaller), each side and across the front
    for side in (1, -1):
        for (y0, y1, n) in ((SUP[0] + 9.0, -2.0, 22), (2.0, SUP[1] - 2.0, 26)):
            xx = hw((y0 + y1) / 2) - 0.9
            o += sk.window_row(xx, y0, y1, z1 + 0.85, z1 + 2.25, n, side=side, frame=WHITE, gap=0.1, r=0.04, name="lounge_win")
        for (y0, y1, n) in ((SUP[0] + 9.0, SUP[1] - 8.0, 24),):
            xx = hw((y0 + y1) / 2) - 2.6
            o += sk.window_row(xx, y0, y1, z2 + 1.0, z2 + 1.85, n, side=side, frame=WHITE, gap=0.55, r=0.08, name="cabin_win")
    o += sk.window_row_y(SUP[0] + 0.02, -3.3, 3.3, z1 + 0.95, z1 + 2.15, 6, toward=-1, frame=WHITE, gap=0.3, r=0.12)
    o += sk.window_row_y(SUP[0] + 4.02, -2.6, 2.6, z2 + 1.0, z2 + 1.85, 5, toward=-1, frame=WHITE, gap=0.4, r=0.08)
    # the promenade rails, round tier 2's walkway and the boat deck
    for side in (1, -1):
        pts = [(side * (hw(y) - 0.05), y, z2) for y in np.linspace(SUP[0] + 3.2, SUP[1] - 0.2, 24)]
        o += sk.rail(pts, h=1.05, posts=2.0, slot=WHITE, rows=3, name="prom_rail")
    o += sk.rail([(-hw(SUP[1]) + 0.05, SUP[1] - 0.05, z2), (hw(SUP[1]) - 0.05, SUP[1] - 0.05, z2)], h=1.05, posts=2.0, slot=WHITE, rows=3, name="prom_rail_aft")
    for side in (1, -1):
        pts = [(side * (hw(y) - 2.6 + 0.5), y, z3) for y in np.linspace(SUP[0] + 10.0, SUP[1] - 6.5, 20)]
        o += sk.rail(pts, h=1.0, posts=2.2, slot=WHITE, rows=2, name="boatdeck_rail")
    # the lifeboats: six a side under gravity davits along tier 2, orange covered boats
    Hb = sk.Hull(7.5, sheer=[(-3.75, 1.05), (0, 0.95), (3.75, 1.05)], keel=[(-3.75, 0.7), (-3.4, 0.0), (3.4, 0.0), (3.75, 0.7)], bw=[(-3.75, 0.02), (-2.4, 1.15), (2.4, 1.15), (3.75, 0.02)],
                 bd=[(-3.75, 0.04), (-2.4, 1.3), (2.4, 1.3), (3.75, 0.04)], full=[(-3.75, 1.5), (0, 2.4), (3.75, 1.5)], flare=1.2, camber=0.25, boot=0.0, strakes=0.0, dish=0.0,
                 step=0.4, bot_n=6, deck_n=3, top_dz=0.25)
    boat = Hb.build(top=WHITE, deck="m_canvas", under=WHITE, boot=WHITE, name="lifeboat_src")
    for side in (1, -1):
        for k, by in enumerate(np.linspace(SUP[0] + 12.0, SUP[1] - 14.0, 6)):
            bx = side * (hw(by) - 1.25)
            bz = z2 + 0.9
            b = rs.place_copy(boat, (bx, by, bz), name="lifeboat")
            o.append(b)
            for dy in (-2.6, 2.6):
                o.append(rs.bar([(side * (hw(by) - 2.4), by + dy, z2 + 0.1), (side * (hw(by) - 1.6), by + dy, z2 + 2.3), (side * (hw(by) - 0.9), by + dy, z2 + 2.6)], 0.14, 0.2, GREY, 0.01,
                                "davit", "boats", up=(0, 1, 0)))
                o.append(rs.tube([(side * (hw(by) - 1.0), by + dy, z2 + 2.55), (bx, by + dy * 0.9, bz + 1.0)], 0.012, sk.IRON, 4, name="fall", part="boats"))
    shapes_remove(boat)
    # the funnel: big, streamlined, raked; company red with a black top; its exhausts showing at the top
    fy = 14.0
    o += sk.funnel(0.0, fy, z3 - 0.2, z3 + 7.8, 2.1, 4.4, rake=14.0, slot=P1, top_slot=BLK, band=1.1, name="funnel", lip=False)
    tr = math.tan(math.radians(14.0))
    o.append(sk.funnel_band(0.0, fy, z3 - 0.2, z3 + 3.6, z3 + 5.9, 2.1, 4.4, 14.0, P2))
    o += sk.funnel_mark("funnel_1965", (0.0, 0.0, 0.5, 0.5), 0.0, fy, z3 + 4.75, 2.1 + 0.006, 4.4 + 0.006, 14.0, 1.9, z0=z3 - 0.2, cols=80)
    o.append(sk.box(-1.6, 1.6, fy - 3.0 + 7.9 * tr, fy + 3.0 + 7.9 * tr, z3 + 7.75, z3 + 7.8, "m_iron", 0.0, "funnel_grille", "funnel", grid=0))
    for k in range(9):
        yy = fy - 2.8 + k * 0.7 + 7.9 * tr
        o.append(sk.box(-1.6, 1.6, yy - 0.04, yy + 0.04, z3 + 7.8, z3 + 7.95, BLK, 0.004, "grille_bar", "funnel", grid=0))
    for dx in (-0.6, 0.6):
        o.append(rs.revolve([(0, 0), (0.32, 0), (0.32, 1.3), (0.28, 1.3), (0.28, 0.2), (0, 0.2)], "Z", (dx, fy + 8.0 * tr + 0.6, z3 + 7.0), 14, BLK, "exhaust_pipe", "funnel"))
    # the radar mast on the bridge roof and the main mast forward
    ym = SUP[0] + 12.0
    o.append(rs.bar([(0.0, ym, zt + 0.1), (0.0, ym + 0.4, zt + 4.5)], 0.35, 0.35, WHITE, 0.01, "radar_mast", "masts", up=(1, 0, 0)))
    o.append(sk.box(-1.3, 1.3, ym + 0.1, ym + 0.8, zt + 4.4, zt + 4.55, WHITE, 0.01, "radar_platform", "masts"))
    o.append(sk.mast(0.0, ym + 0.5, zt + 4.5, zt + 7.8, 0.1, 0.05, slot=WHITE, name="topmast"))
    o.append(sk.box(-1.2, 1.2, ym + 0.42, ym + 0.58, zt + 6.6, zt + 6.7, WHITE, 0.005, "yard", "masts"))
    o.append(sk.mast(0.0, -40.0, float(H.sheer(-40.0)), float(H.sheer(-40.0)) + 9.0, 0.16, 0.08, slot=WHITE, name="foremast"))
    # mooring decks: windlass, bollards, fairleads; the vents and the stern door's hinges and its outline
    zf = float(H.sheer(-42.0))
    o.append(sk.box(-2.2, 2.2, -42.6, -41.4, zf - 0.02, zf + 0.35, GREY, 0.02, "windlass_bed", "foc"))
    for side in (1, -1):
        o.append(rs.revolve([(0, -0.5), (0.45, -0.5), (0.45, 0.5), (0, 0.5)], "X", (side * 1.3, -42.0, zf + 0.85), 18, GREY, "windlass_drum", "foc"))
        o += sk.anchor_pocket(H, -44.2, CAR_Z + 0.3, side=side)
        for yy in (-36.0, 44.0):
            o += sk.bollard(side * (float(H.bd(yy)) - 1.2), yy, float(H.sheer(yy)), r=0.18, h=0.55, slot=BLK)
        o += sk.vent(side * 3.0, 30.0, z2, 1.6, r=0.28, face=-1, slot=WHITE, inside=BLK)
        for yy in (-12.0, 0.0, 22.0):
            o.append(rs.revolve([(0, 0), (0.32, 0), (0.32, 1.1), (0.25, 1.2), (0, 1.22)], "Y", (side * (hw(yy) - 3.0), yy, z3 + 0.55), 14, WHITE, "liferaft", "boats"))
    o += H.bulwark(-47.4, -33.0, 1.1, t=0.05, slot="m_hull_paint", cap="m_hull_paint")
    o += sk.rail(H.edge_path(SUP[1] + 0.5, 47.3, 1, inset=0.05), h=1.05, posts=1.5, slot=WHITE, rows=3)
    o += sk.rail(H.edge_path(SUP[1] + 0.5, 47.3, -1, inset=0.05), h=1.05, posts=1.5, slot=WHITE, rows=3)
    # the stern door: a panel outline cut into the transom, its hinges
    o.append(rs.plate([(-4.0, 0.9), (4.0, 0.9), (4.0, CAR_Z - 0.4), (-4.0, CAR_Z - 0.4)], 0.06, "m_hull_paint", "+Y", 47.53, name="stern_door", part="stern", chamfer=0.02, grid=1.0))
    for xx in (-3.2, 0.0, 3.2):
        o.append(sk.box(xx - 0.25, xx + 0.25, 47.5, 47.75, 0.6, 1.0, GREY, 0.01, "hinge", "stern"))
    o += H.strake_bar(-40.0, 44.0, 2.0, r=0.12, slot="m_hull_paint", name="belting", flat=True, w=0.22, h=0.3)
    # the crew and couchette deck inside the hull: a row of square windows along both sides, under a white sheer band
    for side in (1, -1):
        for (y0, y1, n) in ((-25.0, -6.0, 11), (4.0, 33.0, 16)):
            o += sk.window_row(8.49, y0, y1, CAR_Z - 2.0, CAR_Z - 1.2, n, side=side, frame=WHITE, gap=0.9, r=0.1, name="hull_win")
    o += H.strake_bar(-44.0, 47.0, CAR_Z - 0.35, r=0.06, slot=P2, name="sheer_band", flat=True, w=0.06, h=0.5)
    # the company's name along the hull (2d's ferry_1965_word), in its secondary colour
    o += sk.hull_name(H, "ferry_1965_word", (0.0, 0.0, 1.0, 1.0), -4.0, 3.38, 28.0, 1.75, cols=120, step=0.8)     # between the belting and the windows
    return o


def shapes_remove(ob):
    from lib import shapes
    shapes.remove(ob)


def radar():
    o = [sk.box(-1.6, 1.6, -0.12, 0.12, 0.25, 0.42, GREY, 0.02, "scanner", "radar"),
         rs.revolve([(0, 0), (0.12, 0), (0.12, 0.25), (0, 0.25)], "Z", (0, 0, 0), 12, GREY, "pedestal", "radar")]
    return sk.part_mesh(o, VID + "_radar")


def build(args):
    sk.init()
    H, body = hull()
    pieces = [p for p in superstructure(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    rd = radar()
    z3 = CAR_Z + 0.05 + D1 + 0.16 + D2 + 0.16
    zt = z3 + D3
    ym = SUP[0] + 12.0
    entries = [{"mesh": VID + "_radar", "kind": "rotor", "axis": [0, 0, 1], "at": [0.0, ym + 0.45, zt + 4.55], "rpm": 24}]
    tr = math.tan(math.radians(14.0))
    anchors = {"bow": [0.0, -46.0, 0.0], "stern": [0.0, 47.0, 0.0], "funnel_main": [0.0, 14.0 + 8.0 * tr + 0.6, z3 + 8.2], "prop_l": [-3.0, 43.0, -3.0], "prop_r": [3.0, 43.0, -3.0],
               "light_mast": [0.0, ym + 0.5, zt + 7.9], "light_port": [8.42, SUP[0] + 8.0, z3 + 1.4], "light_starboard": [-8.42, SUP[0] + 8.0, z3 + 1.4],
               "helm": [0.0, SUP[0] + 8.5, z3 + 1.6], "door": [0.0, 47.5, 3.0], "soot_funnel": [0.0, 14.0 + 8.0 * tr, z3 + 8.0]}
    info = dict(length=95.0, beam=17.0, draught=4.2, draught_empty=3.6, freeboard=CAR_Z, max_speed_kmh=37, era=1965, era_to=2040, passengers=600, capacity_t=600,
                cargo=["passengers", "mail", "goods"], waters=["sea", "river"], paint_default="#1f3150")
    notes = "Ro-pax ferry of about 1966. Diesel exhaust from funnel_main. Radar scanner part turns about Z (rpm 24)."
    if args.get("local") or sk.LOCAL:
        sk.local_shot(VID, [body], views=str(args.get("views", "q,side,front,top")).split(","))
        return
    rust = [(-44.2, CAR_Z, s, 3.5) for s in (1, -1)] + [(y, CAR_Z - 0.1, s, 2.5) for y in np.arange(-30, 44, 6.5) for s in (1, -1)]
    return sk.export(VID, body, {VID + "_radar": rd}, entries, anchors, info, notes, age=0.45, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=rust, scuffs=[(-30.0, 40.0, 0.4, 3.0)], strength=0.8), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
