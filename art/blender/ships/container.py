"""ship_container_1975_a: a geared container feeder of about 1977, between the deep-sea hubs and the smaller ports (1975-2050).

    tools/buildpc/bl.sh ships art/blender/ships/container.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/container.py -- --local

125 m, 20 m beam, 450 TEU. A welded hull with a raked stem and a raised fo'c'sle with its breakwater, six bays of holds under
flush steel pontoon hatch covers on 1.6 m coamings, two electro-hydraulic deck cranes on the port side with their jibs stowed,
the accommodation house aft (five decks) with the bridge and its wings across the full beam, a squared funnel in the company's
colours, a radar mast (scanner: part kind rotor, axis Z), lifeboats on the poop. The load is the part
`ship_container_1975_a_boxes` (kind cargo): 40 ft containers two and three high on the hatches, each a company's colour,
corrugated where they face out. Hull livery m_hull_paint (tinted; dark blue-grey here), red underwater.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_container_1975_a"
L = 125.0
DZ = 4.6               # main deck at midships above the loaded waterline
BAYS = [(-46.0 + k * 13.0, -46.0 + k * 13.0 + 12.4) for k in range(6)]      # along y: six 40 ft bays (12.19 m boxes)
HOUSE = (35.5, 47.0)
WHITE, BLK, RED, DECK, GREY, GREEN, YEL = "m_ship_white", "m_ship_black", "m_ship_red", "m_ship_deck", "m_ship_grey", "m_ship_green", "m_ship_yellow"
BOXES = ["m_box_red", "m_box_blue", "m_box_green", "m_box_grey", "m_box_orange", "m_box_white", "m_box_brown"]
CW, CH, CL = 2.44, 2.59, 12.19
BOX_ART, BOX_ATLAS = "m_box_art", "box_atlas.png"       # 2d's container lines (make_atlases.sh): one row of the atlas per line
LINES = ["m_box_red", "m_box_blue", "m_box_green", "m_box_teal", "m_box_orange", "m_box_grey"]  # orvane, castellan, hartland, merrow, brightsea, caskie
COAM = 1.6


def hull():
    H = sk.Hull(
        L,
        sheer=[(-62.5, DZ + 4.2), (-57.0, DZ + 3.0), (-52.0 - 0.02, DZ + 2.6), (-52.0, DZ + 0.4), (-40.0, DZ + 0.1), (0.0, DZ), (33.0, DZ + 0.05), (33.02, DZ + 2.6), (62.5, DZ + 2.8)],
        keel=[(-62.5, DZ + 3.5), (-61.5, 0.0), (-60.0, -5.5), (-56.0, -7.0), (44.0, -7.0), (52.0, -6.0), (57.0, -3.0), (61.0, -0.5), (62.5, 0.4)],
        bw=[(-62.5, 0.05), (-58.0, 2.0), (-50.0, 6.8), (-38.0, 9.7), (-25.0, 10.0), (36.0, 10.0), (48.0, 9.3), (56.0, 7.6), (62.5, 6.0)],
        bd=[(-62.5, 0.2), (-58.0, 4.4), (-50.0, 8.6), (-40.0, 9.95), (-25.0, 10.0), (36.0, 10.0), (50.0, 9.95), (57.0, 9.4), (62.5, 8.4)],
        full=[(-62.5, 1.3), (-50.0, 2.6), (-30.0, 7.0), (36.0, 7.0), (50.0, 3.2), (62.5, 5.0)],
        flare=2.2, camber=0.18, boot=1.0, strakes=2.4, lap=0.005, frame=0.75, dish=0.0, step=0.6, bot_n=11, deck_n=6, top_dz=0.5,
        sig={"bw": 2.5, "bd": 2.5, "keel": 1.0, "sheer": 0.0, "full": 2.5}, breaks=[-52.02, -52.0, 33.0, 33.02])
    ob = H.build(top="m_hull_paint", deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", name=VID)
    return H, ob


def cranes_and_hatches(H):
    o = []
    hw = 8.6
    for (y0, y1) in BAYS:
        o.append(sk.box(-hw, hw, y0 - 0.25, y1 + 0.25, DZ - 0.05, DZ + COAM, "m_hull_paint", 0.03, "coaming", "hatches"))
        # three pontoon covers across, each with its cleats and drain lips
        for k in range(3):
            x0 = -hw + k * (2 * hw / 3) + 0.03
            x1 = x0 + 2 * hw / 3 - 0.06
            cv = sk.box(x0, x1, y0 - 0.2, y1 + 0.2, DZ + COAM, DZ + COAM + 0.35, GREY if k != 1 else "m_ship_dark", 0.03, "pontoon", "hatches")
            if (k + int(y0)) % 3 == 0:
                rs.set_tone(cv, 0.1)
            o.append(cv)
            for yy in np.linspace(y0 + 0.5, y1 - 0.5, 4):
                o.append(sk.box(x0 + 0.3, x0 + 0.5, yy - 0.12, yy + 0.12, DZ + COAM + 0.35, DZ + COAM + 0.42, YEL, 0.01, "twistlock_seat", "hatches"))
                o.append(sk.box(x1 - 0.5, x1 - 0.3, yy - 0.12, yy + 0.12, DZ + COAM + 0.35, DZ + COAM + 0.42, YEL, 0.01, "twistlock_seat", "hatches"))
    # lashing bridges / walkways between the bays, the side walkways' rails
    for side in (1, -1):
        pts = [(side * 9.9, y, DZ) for y in np.linspace(-51.8, 32.8, 30)]
        o += sk.rail(pts, h=1.1, posts=2.0, slot=WHITE, rows=3, name="side_rail")
    # two deck cranes on the port (+X) side between bays
    for (cy, ang) in ((-26.9, 18.0), (-0.9, 18.0)):
        cx = 6.0
        o.append(rs.revolve([(0, DZ - 0.05), (1.5, DZ - 0.05), (1.5, DZ + 0.3), (1.25, DZ + 0.4), (1.25, DZ + 5.0), (0, DZ + 5.0)], "Z", (cx, cy, 0), 24, YEL, "crane_pedestal", "cranes"))
        o.append(sk.box(cx - 1.7, cx + 1.7, cy - 2.0, cy + 2.3, DZ + 5.0, DZ + 8.2, YEL, 0.08, "crane_house", "cranes"))
        o.append(sk.box(cx - 1.0, cx + 1.0, cy - 2.05, cy - 0.6, DZ + 6.6, DZ + 7.8, "glass_ship", 0.02, "crane_cab_glass", "cranes"))
        # the jib: a tapered box from its heel on the house forward and down to its rest
        a = math.radians(ang)
        Lj = 22.0
        heel = np.array([cx, cy - 1.6, DZ + 6.0])
        tip = heel + np.array([0.0, -Lj * math.cos(a), Lj * math.sin(a) * 0.0 - 1.0])
        for sx in (-0.45, 0.45):
            o.append(rs.bar([tuple(heel + (sx, 0, 0)), tuple(tip + (sx * 0.4, 0, 0))], 0.22, 0.7, YEL, 0.02, "jib", "cranes", up=(0, 0, 1)))
        for t in np.linspace(0.1, 0.95, 7):
            p = heel + (tip - heel) * t
            o.append(sk.box(p[0] - 0.45 * (1 - 0.6 * t), p[0] + 0.45 * (1 - 0.6 * t), p[1] - 0.06, p[1] + 0.06, p[2] - 0.25, p[2] + 0.25, YEL, 0.01, "jib_tie", "cranes"))
        o.append(rs.revolve([(0, 0), (0.25, 0), (0.25, 0.6), (0, 0.6)], "X", tuple(tip + (0, -0.2, -0.3)), 12, BLK, "sheave", "cranes"))
        o.append(rs.tube([tuple(tip + (0, -0.2, -0.3)), tuple(tip + (0, -0.2, -3.0))], 0.02, sk.IRON, 4, name="hook_wire", part="cranes"))
        o.append(sk.box(tip[0] - 0.2, tip[0] + 0.2, tip[1] - 0.4, tip[1] + 0.0, tip[2] - 3.4, tip[2] - 2.9, YEL, 0.02, "hook", "cranes"))
    return o


def house(H):
    o = []
    y0, y1 = HOUSE
    zp = float(H.sheer(40.0))
    tiers = [(8.6, 2.85), (8.0, 2.8), (7.6, 2.8), (7.2, 2.8), (7.0, 3.1)]
    z = zp
    for k, (hw, h) in enumerate(tiers):
        yy0 = y0 + 0.4 * k
        o.append(sk.box(-hw, hw, yy0, y1, z, z + h, WHITE, 0.04, f"house_{k}", "house"))
        o.append(sk.box(-hw - 0.15, hw + 0.15, yy0 - 0.15, y1 + 0.15, z + h - 0.02, z + h + 0.12, WHITE, 0.02, f"house_deck_{k}", "house"))
        zw0, zw1 = z + 1.0, z + 2.0
        if k < 4:
            for side in (1, -1):
                o += sk.window_row(hw, yy0 + 0.8, y1 - 0.8, zw0, zw1, 6, side=side, frame=WHITE, gap=0.9, r=0.06, name="cabin_win")
            o += sk.window_row_y(yy0, -hw + 1.0, hw - 1.0, zw0, zw1, 7, toward=-1, frame=WHITE, gap=0.8, r=0.06)
            o += sk.rail([(-hw - 0.1, yy0 - 0.1, z + h + 0.12), (hw + 0.1, yy0 - 0.1, z + h + 0.12)], h=1.05, posts=1.6, slot=WHITE, rows=3, name="house_rail")
        else:
            o += sk.window_row_y(yy0, -hw + 0.4, hw - 0.4, z + 1.1, z + 2.4, 10, toward=-1, frame=WHITE, gap=0.12, r=0.03)
            for side in (1, -1):
                o.append(sk.box(min(side * hw, side * 10.0), max(side * hw, side * 10.0), yy0, yy0 + 3.4, z - 0.02, z + 0.15, WHITE, 0.02, "wing", "bridge"))
                o.append(sk.box(min(side * 9.95, side * 10.05), max(side * 9.95, side * 10.05), yy0, yy0 + 3.4, z + 0.15, z + 1.2, WHITE, 0.01, "wing_screen", "bridge"))
                o.append(sk.box(min(side * hw, side * 10.05), max(side * hw, side * 10.05), yy0 - 0.03, yy0 + 0.03, z + 0.15, z + 1.2, WHITE, 0.01, "wing_front", "bridge"))
                o += sk.window_row(hw, yy0 + 0.6, yy0 + 4.0, z + 1.1, z + 2.4, 2, side=side, frame=WHITE, gap=0.2, r=0.04, name="br_side")
        z += h + 0.12
    zt = z
    # the radar mast on the wheelhouse top, the funnel aft, boats on the poop, the stern mooring deck
    o.append(rs.bar([(0.0, y0 + 3.5, zt), (0.0, y0 + 3.5, zt + 4.0)], 0.3, 0.3, WHITE, 0.01, "radar_mast", "mast", up=(1, 0, 0)))
    o.append(sk.box(-1.6, 1.6, y0 + 3.2, y0 + 3.8, zt + 3.9, zt + 4.05, WHITE, 0.01, "radar_platform", "mast"))
    o.append(sk.mast(0.0, y0 + 3.9, zt + 4.05, zt + 7.5, 0.09, 0.05, slot=WHITE, name="topmast"))
    fy = y1 + 3.2
    o += sk.funnel(0.0, fy, zp + 4.0, zp + 19.5, 2.2, 3.2, rake=4.0, slot="m_hull_paint", top_slot=BLK, band=1.4, name="funnel", lip=False)
    o.append(sk.funnel_band(0.0, fy, zp + 4.0, zp + 13.6, zp + 16.6, 2.2, 3.2, 4.0, "m_hull_paint2"))
    o += sk.funnel_mark("funnel_1965", (0.0, 0.5, 0.5, 1.0), 0.0, fy, zp + 15.1, 2.206, 3.206, 4.0, 2.6, z0=zp + 4.0)     # the split O
    tr = math.tan(math.radians(4.0))
    n = 32
    for (za, zb, sl) in ():         # (the old fixed red and white bands: now the company's band and mark above)
        V, F = [], []
        for zz in (za, zb):
            for k in range(n):
                t = 2 * math.pi * k / n
                V.append((2.205 * math.cos(t), fy + 3.205 * math.sin(t) + (zz - zp - 4.0) * tr, zz))
        for k in range(n):
            k1 = (k + 1) % n
            F.append((k, k1, n + k1, n + k))
        o.append(rs.mesh("funnel_band", V, F, sl, "funnel", True))
    for side in (1, -1):
        Hb = sk.Hull(7.8, sheer=[(-3.9, 1.1), (0, 1.0), (3.9, 1.1)], keel=[(-3.9, 0.7), (-3.5, 0.0), (3.5, 0.0), (3.9, 0.7)], bw=[(-3.9, 0.02), (-2.5, 1.2), (2.5, 1.2), (3.9, 0.02)],
                     bd=[(-3.9, 0.04), (-2.5, 1.35), (2.5, 1.35), (3.9, 0.04)], full=[(-3.9, 1.5), (0, 2.4), (3.9, 1.5)], flare=1.2, camber=0.6, boot=0.0, strakes=0.0, dish=0.0,
                     step=0.4, bot_n=6, deck_n=3, top_dz=0.25)
        bt = Hb.build(top="m_box_orange", deck="m_box_orange", under=WHITE, boot=WHITE, name="lifeboat")
        rs.move(bt, side * 9.0, y0 + 6.0, zp + 3.1 + 2.95)
        o.append(bt)
        for dy in (-2.8, 2.8):
            o.append(rs.bar([(side * 8.2, y0 + 6.0 + dy, zp + 2.97), (side * 9.6, y0 + 6.0 + dy, zp + 5.6), (side * 9.9, y0 + 6.0 + dy, zp + 7.4)], 0.18, 0.25, GREY, 0.01, "davit",
                            "boats", up=(0, 1, 0)))
    o += sk.rail(H.edge_path(33.2, 62.3, 1, inset=0.05), h=1.1, posts=1.8, slot=WHITE, rows=3)
    o += sk.rail(H.edge_path(33.2, 62.3, -1, inset=0.05), h=1.1, posts=1.8, slot=WHITE, rows=3)
    for side in (1, -1):
        for yy in (55.0, 59.0, -58.0, -55.0):
            o += sk.bollard(side * (float(H.bd(yy)) - 1.5), yy, float(H.sheer(yy)), r=0.22, h=0.6, slot=BLK)
        o += sk.anchor_pocket(H, -58.5, DZ + 1.0, side=side)
    # the fo'c'sle: breakwater, windlasses, the foremast
    zf = float(H.sheer(-55.0))
    V = []
    o.append(rs.plate([(-9.0, zf), (9.0, zf), (8.0, zf + 2.2), (0.0, zf + 2.6), (-8.0, zf + 2.2)], 0.08, "m_hull_paint", "-Y", -52.6, name="breakwater", part="foc", chamfer=0.01, grid=1.0))
    for side in (1, -1):
        o.append(sk.box(side * 2.6 - 1.0, side * 2.6 + 1.0, -57.0, -55.4, zf - 0.02, zf + 0.5, GREEN, 0.02, "windlass", "foc"))
        o.append(rs.revolve([(0, -0.6), (0.6, -0.6), (0.6, 0.6), (0, 0.6)], "X", (side * 2.6, -56.2, zf + 1.1), 18, GREEN, "gypsy", "foc"))
    o.append(sk.mast(0.0, -54.0, zf, zf + 10.0, 0.25, 0.12, slot=YEL, name="foremast"))
    o += H.bulwark(-62.4, -52.1, 1.2, t=0.05, slot="m_hull_paint", cap="m_hull_paint")
    o += H.strake_bar(-55.0, 60.0, DZ - 0.4, r=0.05, slot="m_hull_paint2", name="sheer_line", flat=True, w=0.05, h=0.18)
    o += sk.hull_name(H, "feeder_1975_word", (0.0, 0.0, 1.0, 1.0), -6.0, 2.35, 32.0, 2.6, cols=300)     # ORVANE LINES, the line's name
    return o


def boxes(H):
    """The deck load: per bay, seven rows across, two or three tiers. Each box a company's colour; the outer rows and the
    top tier get corrugation ribs, corner castings and door gear where they face out."""
    rng = np.random.default_rng(1977)
    o = []
    z0 = DZ + COAM + 0.42
    nx = 7
    for bi, (y0, y1) in enumerate(BAYS):
        tiers_by_row = [int(rng.choice([2, 3, 3, 3])) if bi not in (0,) else int(rng.choice([1, 2, 2])) for _ in range(nx)]
        for i in range(nx):
            x0 = -nx * (CW + 0.03) / 2 + i * (CW + 0.03)
            for t in range(tiers_by_row[i]):
                zb = z0 + t * (CH + 0.03)
                yb = (y0 + y1) / 2 - CL / 2
                sl = BOXES[int(rng.integers(0, len(BOXES)))]
                outer_side = 1 if i == nx - 1 else (-1 if i == 0 else 0)
                line = None
                if outer_side and rng.random() < 0.8:       # a box of one of the lines, its livery on the side that shows
                    line = int(rng.integers(0, len(LINES)))
                    sl = LINES[line]
                b = sk.box(x0, x0 + CW, yb, yb + CL, zb, zb + CH, sl, 0.02, "box", "boxes")
                if rng.random() < 0.3:
                    rs.set_tone(b, float(rng.uniform(0.05, 0.18)))
                o.append(b)
                outer = i in (0, nx - 1) or t == tiers_by_row[i] - 1
                if not outer:
                    continue
                # ribs: on the outward side (and on the top tier's sides too)
                sides = ([1] if i == nx - 1 else []) + ([-1] if i == 0 else [])
                for sd in sides:
                    xf = x0 + CW if sd > 0 else x0
                    rib_slot = sl
                    if line is not None:
                        rect = sk.atlas_rect((4, 4 + 340 * line, 1600, 332))
                        org = (xf + 0.002, yb, zb) if sd > 0 else (xf - 0.002, yb + CL, zb)
                        o.append(sk.decal(org, (0, sd, 0), (0, 0, 1), CL, CH, rect, BOX_ART, BOX_ATLAS, name="box_livery", depth=0.05))
                        rib_slot = BOX_ART                  # the ribs carry the painted livery over them
                    for yy in np.linspace(yb + 0.35, yb + CL - 0.35, 24):
                        rb = sk.box(xf - 0.02 if sd > 0 else xf - 0.035, xf + 0.035 if sd > 0 else xf + 0.02, yy - 0.06, yy + 0.06, zb + 0.12, zb + CH - 0.12, sl,
                                    0.006, "rib", "boxes")
                        if rib_slot == BOX_ART:
                            for k_ in range(len(rb.data.materials)):
                                rb.data.materials[k_] = sk.art_material(BOX_ART, BOX_ATLAS)
                        o.append(rb)
                # the top's roof dents and the corner castings
                for (cx, cy) in ((x0, yb), (x0 + CW, yb), (x0, yb + CL), (x0 + CW, yb + CL)):
                    o.append(sk.box(cx - 0.09, cx + 0.09, cy - 0.09, cy + 0.09, zb + CH - 0.16, zb + CH + 0.01, sl, 0.004, "casting", "boxes"))
                # door end facing aft on the last bay: two door leaves, four locking bars
                if bi == len(BAYS) - 1:
                    yd = yb + CL
                    for xb in np.linspace(x0 + 0.35, x0 + CW - 0.35, 4):
                        o.append(rs.tube([(xb, yd + 0.03, zb + 0.1), (xb, yd + 0.03, zb + CH - 0.1)], 0.018, sl, 5, name="lock_bar", part="boxes"))
        # lashing rods on the bay ends (thin dark lines from the hatch to the box corners)
        for i in range(nx):
            x0 = -nx * (CW + 0.03) / 2 + i * (CW + 0.03)
            for yy in ((y0 + y1) / 2 - CL / 2, (y0 + y1) / 2 + CL / 2):
                o.append(rs.tube([(x0 + 0.2, yy, z0), (x0 + CW - 0.3, yy, z0 + CH - 0.1)], 0.012, sk.IRON, 4, name="lashing", part="boxes"))
    return o


def radar():
    o = [sk.box(-1.9, 1.9, -0.12, 0.12, 0.25, 0.42, GREY, 0.02, "scanner", "radar"),
         rs.revolve([(0, 0), (0.15, 0), (0.15, 0.25), (0, 0.25)], "Z", (0, 0, 0), 12, GREY, "pedestal", "radar")]
    return sk.part_mesh(o, VID + "_radar")


def build(args):
    sk.init()
    H, body = hull()
    pieces = [p for p in cranes_and_hatches(H) + house(H) if p is not None]
    body = sk.finish([body] + pieces, VID)
    bx = sk.part_mesh(boxes(H), VID + "_boxes")
    sk.decal_uvs(bx)
    rd = radar()
    zp = float(H.sheer(40.0))
    zt = zp + sum(h + 0.12 for (_, h) in [(8.6, 2.85), (8.0, 2.8), (7.6, 2.8), (7.2, 2.8), (7.0, 3.1)])
    entries = [{"mesh": VID + "_boxes", "kind": "cargo", "at": [0, 0, 0], "show": "loaded"},
               {"mesh": VID + "_radar", "kind": "rotor", "axis": [0, 0, 1], "at": [0.0, HOUSE[0] + 3.5, zt + 4.05], "rpm": 24}]
    fy = HOUSE[1] + 3.2
    anchors = {"bow": [0.0, -61.5, 0.0], "stern": [0.0, 62.0, 0.0], "funnel_main": [0.0, fy + 15.5 * math.tan(math.radians(4.0)), zp + 19.5], "prop_main": [0.0, 59.5, -4.2],
               "light_mast": [0.0, -54.0, float(H.sheer(-55.0)) + 10.1], "light_port": [10.0, HOUSE[0] + 2.0, zt - 1.5], "light_starboard": [-10.0, HOUSE[0] + 2.0, zt - 1.5],
               "helm": [0.0, HOUSE[0] + 2.5, zt - 1.4], "soot_funnel": [0.0, fy, zp + 19.0]}
    info = dict(length=125.0, beam=20.0, draught=7.0, draught_empty=4.0, freeboard=DZ, max_speed_kmh=33, era=1975, era_to=2050, teu=450, capacity_t=5000,
                cargo=["goods", "steel", "paper", "food"], waters=["sea"], paint_default="#2a3a4c")
    notes = "Container feeder of about 1977. Part _boxes is the deck load (kind cargo): hide it when empty. Radar part turns. Diesel smoke from funnel_main."
    if args.get("local") or sk.LOCAL:
        sk.local_shot(VID, [body, bx], views=str(args.get("views", "q,side,front,top")).split(","))
        return
    rust = [(-58.5, DZ + 0.8, s, 4.0) for s in (1, -1)] + [(y, DZ - 0.2, s, 2.8) for y in np.arange(-48, 32, 7.0) for s in (1, -1)]
    return sk.export(VID, body, {VID + "_boxes": bx, VID + "_radar": rd}, entries, anchors, info, notes, age=0.55, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=rust, scuffs=[(-45.0, 45.0, 0.5, 4.0)], strength=0.9), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
