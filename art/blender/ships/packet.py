"""ship_packet_1850_a: an iron paddle-steamer packet of about 1865, passengers and mail on rivers and the coast (1850-1925).

    tools/buildpc/bl.sh ships art/blender/ships/packet.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/packet.py -- --local

48 m on deck, 6.5 m in the hull and 11.6 m over the paddle boxes. A fine iron hull, riveted (strakes in and out, the dish
between frames), a straight stem with a short bowsprit and a gilt-less, worn scroll; the paddle boxes amidships with their
fan of vent slots, the sponson decks fore and aft of them, the bridge carried across the boxes, one tall raked funnel with
its steam pipe and whistle, a fore mast and a main mast with gaffs, the long deck saloon aft with its windows and skylights,
two boats on the boxes' quarters.

Parts: the two paddle wheels share one mesh (`ship_packet_1850_a_paddle`, kind rotor, axis X, radius 2.55; symmetric about
its own x = 0, so it serves both sides unmirrored): turn by distance / radius. Hull livery m_hull_paint (tinted; black here).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_packet_1850_a"
L = 48.0
SHAFT_Y, SHAFT_Z, WR, WW = -1.5, 1.85, 2.55, 2.0         # paddle shaft position, wheel radius, wheel width (along x)
BOX_X0 = 3.30                                             # the box's inner face (hull side)
BOX_X1 = BOX_X0 + 2.5                                     # its outer face
ZB = 0.45                                                 # the casing's lower edge: the wheel shows below it, at the water
WHITE, BUFF, BLK, RED, DECK, OAK = "m_ship_white", "m_ship_buff", "m_ship_black", "m_ship_red", "m_timber_deck", "m_timber_oak"
SAL = (8.0, 21.0)                                         # the deck saloon, along y


def hull():
    H = sk.Hull(
        L,
        sheer=[(-24.0, 3.0), (-20.0, 2.45), (-12.0, 2.08), (0.0, 1.95), (12.0, 2.02), (20.0, 2.25), (24.0, 2.45)],
        keel=[(-24.0, 2.5), (-23.6, 0.4), (-23.0, -1.2), (-21.5, -1.62), (18.0, -1.62), (21.5, -1.45), (23.3, -0.6), (24.0, 0.6)],
        bw=[(-24.0, 0.05), (-22.5, 0.75), (-19.0, 2.0), (-14.0, 2.95), (-8.0, 3.18), (6.0, 3.18), (14.0, 2.85), (19.5, 2.0), (22.5, 1.1), (24.0, 0.5)],
        bd=[(-24.0, 0.08), (-22.0, 1.1), (-18.0, 2.4), (-13.0, 3.1), (-8.0, 3.25), (6.0, 3.25), (14.0, 3.05), (19.5, 2.5), (22.5, 1.85), (24.0, 1.3)],
        full=[(-24.0, 1.4), (-18.0, 2.0), (-8.0, 3.2), (6.0, 3.2), (18.0, 2.2), (24.0, 1.8)],
        flare=1.6, camber=0.14, boot=0.35, strakes=0.85, lap=0.011, frame=0.55, dish=0.010, step=0.2, bot_n=10, deck_n=5, top_dz=0.25,
        sig={"bw": 0.8, "bd": 0.8, "keel": 0.3, "sheer": 1.0, "full": 0.8})

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            return DECK
        if r < H.R_DECK and zm > float(H.sheer(ym)) - 0.16:
            return "m_ship_buff" if False else None
        return None
    ob = H.build(top="m_hull_paint", deck=DECK, under="nosnow_hull_under", boot="m_hull_boot", slot_fn=slots, name=VID)
    return H, ob


def paddle_wheel():
    """One paddle wheel about X through the origin, symmetric about x = 0: hub, two sets of spokes, two rims, ten floats."""
    o = []
    hw = WW / 2
    o.append(rs.revolve([(0, -hw - 0.15), (0.22, -hw - 0.15), (0.22, hw + 0.15), (0, hw + 0.15)], "X", (0, 0, 0), 14, sk.IRON, "shaft_hub", "wheel"))
    n = 10
    for sx in (-hw + 0.06, hw - 0.06):
        o.append(rs.revolve([(WR - 0.12, sx - 0.05), (WR - 0.02, sx - 0.05), (WR - 0.02, sx + 0.05), (WR - 0.12, sx + 0.05), (WR - 0.12, sx - 0.05)], "X", (0, 0, 0), 48,
                            RED, "rim", "wheel"))
        o.append(rs.revolve([(WR * 0.62 - 0.05, sx - 0.04), (WR * 0.62 + 0.05, sx - 0.04), (WR * 0.62 + 0.05, sx + 0.04), (WR * 0.62 - 0.05, sx + 0.04), (WR * 0.62 - 0.05, sx - 0.04)],
                            "X", (0, 0, 0), 40, RED, "rim_inner", "wheel"))
        for k in range(n):
            a = 2 * math.pi * (k + 0.5) / n
            p0 = (sx, 0.2 * math.sin(a), 0.2 * math.cos(a))
            p1 = (sx, (WR - 0.08) * math.sin(a), (WR - 0.08) * math.cos(a))
            o.append(rs.bar([p0, p1], 0.07, 0.11, RED, 0.008, "spoke", "wheel", up=(1, 0, 0)))
    for k in range(n):
        a = 2 * math.pi * k / n
        # a float: a timber board across the wheel at the rim, its face radial
        c = (WR - 0.32)
        fb = sk.box(-hw - 0.02, hw + 0.02, -0.06, 0.06, -0.33, 0.33, "m_timber_dark", 0.01, "float", "wheel")
        fb.data.transform(__import__("mathutils").Matrix.Translation((0, 0, c)))
        fb.data.transform(__import__("mathutils").Matrix.Rotation(a, 4, "X"))
        o.append(fb)
        # its iron arm and the radius rod tying it
        ar = rs.bar([(0, 0.0, WR * 0.62), (0, 0.0, WR - 0.05)], 0.05, 0.05, sk.IRON, 0.006, "arm", "wheel", up=(1, 0, 0))
        ar.data.transform(__import__("mathutils").Matrix.Rotation(a, 4, "X"))
        o.append(ar)
    return sk.part_mesh(o, VID + "_paddle")


def paddle_box(H, side):
    """The box over one wheel: an arched casing, its outer face with the fan of vent slots, and the sponson decks."""
    o = []
    s = side
    R = WR + 0.35
    # the arched top: a half-cylinder shell from BOX_X0 to BOX_X1, over the wheel
    n = 26
    V, F, FS = [], [], []
    prof_ = [(SHAFT_Y - R, ZB)] + [(SHAFT_Y - R * math.cos(math.pi * i / n), SHAFT_Z + R * math.sin(math.pi * i / n) * 0.82) for i in range(n + 1)] + [(SHAFT_Y + R, ZB)]
    # a thick shell: outer and inner surfaces 4 cm apart (normals toward and away from the shaft), closed at its edges
    m_ = len(prof_)
    for (y, z) in prof_:
        dy, dz = y - SHAFT_Y, z - SHAFT_Z
        d = max(math.hypot(dy, dz), 1e-3)
        yi, zi = (y - 0.04 * dy / d, z - 0.04 * dz / d) if z > ZB + 1e-3 else (y - 0.04 * (1 if dy > 0 else -1), z)
        V += [(s * BOX_X0, y, z), (s * BOX_X1, y, z), (s * BOX_X1, yi, zi), (s * BOX_X0, yi, zi)]
    for i in range(m_ - 1):
        o_, q_ = 4 * i, 4 * (i + 1)
        for a_ in range(4):
            F.append((o_ + a_, o_ + (a_ + 1) % 4, q_ + (a_ + 1) % 4, q_ + a_))
            FS.append(WHITE)
    for o_ in (0, 4 * (m_ - 1)):
        F.append((o_, o_ + 1, o_ + 2, o_ + 3))
        FS.append(WHITE)
    top = rs.mesh("box_top", V, F, WHITE, "boxes", True, FS)
    rs.recalc(top)
    o.append(top)
    # the outer face: a half disc, with a raised rim and radial slats (the vents) as geometry
    out = [(SHAFT_Y - R, ZB), (SHAFT_Y - R, SHAFT_Z)] + [(SHAFT_Y - R * math.cos(math.pi * i / 24), SHAFT_Z + R * math.sin(math.pi * i / 24) * 0.82) for i in range(1, 24)] + \
        [(SHAFT_Y + R, SHAFT_Z), (SHAFT_Y + R, ZB)]
    face = rs.plate(out, 0.06, "m_hull_paint", "+X", BOX_X1 + 0.03, name="box_face", part="boxes", chamfer=0.01, grid=0.4)   # the company's colour
    o.append(face if s > 0 else rs.mirror_x(face, "box_face_l", "boxes"))
    rim = rs.tube([(BOX_X1 + 0.05, y, z) for (y, z) in out], 0.045, BUFF, 6, name="box_rim", part="boxes")
    o.append(rim if s > 0 else rs.mirror_x(rim, "box_rim_l", "boxes"))
    # the name in an arc and the carved fan under it, gilt on the company's colour (2d's paddlebox_1850, traced)
    L_ = sk.mark_layers("paddlebox_1850", (0.0, 0.0, 1.0, 1.0), cols=220, layers=("white",))
    if "white" in L_:
        w_, h_, z0_ = 4.6, 2.55, SHAFT_Z - 0.35
        xf_ = s * (BOX_X1 + 0.03 + 0.004)
        gilt = sk.traced(L_["white"], lambda a, b, s=s: (xf_, (SHAFT_Y - w_ / 2 + a) if s > 0 else (SHAFT_Y + w_ / 2 - a), z0_ + b), w_, h_, "m_brass", name="gilt")
        if gilt is not None:
            o.append(gilt)
    boss = rs.revolve([(0, -0.03), (0.5, -0.03), (0.45, 0.05), (0, 0.07)], "X", (BOX_X1 + 0.03, SHAFT_Y, SHAFT_Z), 20, BUFF, "boss", "boxes")
    o.append(boss if s > 0 else rs.mirror_x(boss, "boss_l", "boxes"))
    # the inner (hull-side) face above the deck is the box's back; its forward and aft open quarter under the arch is dark
    back = [(SHAFT_Y - R, SHAFT_Z - 0.1)] + [(SHAFT_Y - R * math.cos(math.pi * i / 24), SHAFT_Z + R * math.sin(math.pi * i / 24) * 0.82) for i in range(1, 24)] + [(SHAFT_Y + R, SHAFT_Z - 0.1)]
    back = [(SHAFT_Y - R, SHAFT_Z - 0.2)] + back[1:-1] + [(SHAFT_Y + R, SHAFT_Z - 0.2)]
    bk = rs.plate(back, 0.05, WHITE, "-X", BOX_X0 + 0.02, name="box_back", part="boxes", chamfer=0.008, grid=0.4)
    o.append(bk if s > 0 else rs.mirror_x(bk, "box_back_l", "boxes"))
    # sponsons: the deck carried out to the box, fore and aft, with a curved fairing below
    for (ya, yb) in ((SHAFT_Y - R - 5.2, SHAFT_Y - R), (SHAFT_Y + R, SHAFT_Y + R + 5.2)):
        zd = float(H.sheer((ya + yb) / 2)) - 0.02
        ys = np.linspace(ya, yb, 12)
        pts = []
        for y in ys:
            t = (y - ya) / (yb - ya)
            w = BOX_X1 if (yb <= SHAFT_Y and t > 0.15) or (ya >= SHAFT_Y and t < 0.85) else BOX_X0 + (BOX_X1 - BOX_X0) * (t / 0.15 if yb <= SHAFT_Y else (1 - t) / 0.15)
            pts.append((y, w))
        poly = [(BOX_X0 - 0.2, ya)] + [(w, y) for (y, w) in pts] + [(BOX_X0 - 0.2, yb)]
        poly = [(x, y) for (x, y) in poly]
        sp = rs.plate([(x, y) for (x, y) in poly], 0.12, DECK, "+Z", zd, name="sponson", part="boxes", chamfer=0.01, grid=0.5)
        o.append(sp if s > 0 else rs.mirror_x(sp, "sponson_l", "boxes"))
        # the sponson's face: a white plate down from its edge, raking in toward the hull
        V, F = [], []
        for (y, w) in pts:
            V += [(w, y, zd - 0.12), (w - 0.6 * (w - BOX_X0) / max(BOX_X1 - BOX_X0, 1e-3), y, zd - 1.0)]
        for j in range(len(pts) - 1):
            F.append((2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2))
        fac = rs.mesh("sponson_face", V, F, "m_hull_paint", "boxes", True)
        rs.recalc(fac)
        o.append(fac if s > 0 else rs.mirror_x(fac, "sponson_face_l", "boxes"))
        rl = sk.rail([(w - 0.08, y, zd) for (y, w) in pts], h=1.0, posts=1.3, r=0.022, slot=WHITE, rows=3, name="sp_rail")
        o += rl if s > 0 else [rs.mirror_x(q) for q in rl]
    # the box's side lettering board (a dark name board on the arch: no letters, the engine's decal may go here)
    return o


def superstructure(H):
    o = []
    zm = float(H.sheer(0.0))
    # bulwarks fore and aft, rails along the boxes
    o += H.bulwark(-23.9, SHAFT_Y - WR - 5.5, 0.95, t=0.06, slot="m_hull_paint", cap=OAK, rail=(0.12, 0.06, OAK))
    o += H.bulwark(SHAFT_Y + WR + 5.5, 23.95, 0.95, t=0.06, slot="m_hull_paint", cap=OAK, rail=(0.12, 0.06, OAK))
    # the sheer moulding: a gilt-buff line along the topsides just under the deck edge
    o += H.strake_bar(-22.5, 23.0, float(H.sheer(0.0)) - 0.25, r=0.035, slot=BUFF, name="moulding")
    o += H.strake_bar(-21.0, 22.0, 0.75, r=0.05, slot="m_ship_black", name="rubbing")
    # the bridge across the boxes, its rails, the wheel and binnacle
    zb = SHAFT_Z + (WR + 0.35) * 0.82 + 0.15
    yb = SHAFT_Y
    o.append(sk.box(-BOX_X1, BOX_X1, yb - 0.75, yb + 0.75, zb, zb + 0.1, DECK, 0.01, "bridge_deck", "bridge"))
    for side in (1, -1):
        o += sk.rail([(side * BOX_X1, yb - 0.72, zb + 0.1), (side * BOX_X1, yb + 0.72, zb + 0.1)], h=1.05, posts=0.7, slot=WHITE, rows=3, name="br_end")
    for yy in (yb - 0.72, yb + 0.72):
        o += sk.rail([(-BOX_X1, yy, zb + 0.1), (BOX_X1, yy, zb + 0.1)], h=1.05, posts=1.2, slot=WHITE, rows=3, name="br_rail")
    o.append(rs.revolve([(0, -0.04), (0.55, -0.04), (0.55, 0.04), (0, 0.04)], "Y", (0.0, yb + 0.35, zb + 1.1), 22, OAK, "wheel", "bridge"))
    for k in range(8):
        a = math.pi * k / 4
        o.append(rs.tube([(0.62 * math.cos(a), yb + 0.35, zb + 1.1 + 0.62 * math.sin(a)), (0.0, yb + 0.35, zb + 1.1)], 0.02, OAK, 5, name="handle", part="bridge"))
    o.append(sk.box(-0.12, 0.12, yb + 0.3, yb + 0.55, zb + 0.1, zb + 1.1, OAK, 0.01, "wheel_stand", "bridge"))
    o.append(rs.revolve([(0, 0), (0.16, 0), (0.16, 0.9), (0.2, 0.95), (0.12, 1.15), (0, 1.2)], "Z", (0.7, yb - 0.35, zb + 0.1), 14, "m_brass", "binnacle", "bridge"))
    # ladders from the deck to the bridge
    for side in (1, -1):
        o += sk.ladder(side * 2.6, yb + 1.0, zm, zb + 0.1, w=0.5, slot=WHITE)
    # the funnel aft of the shaft, raked; the steam pipe and whistle on its fore side; guys
    fy = SHAFT_Y + 4.2
    o += sk.funnel(0.0, fy, zm + 0.5, zm + 10.2, 0.78, 0.92, rake=6.0, slot=BUFF, top_slot=BLK, band=1.4, name="funnel")
    o.append(rs.revolve([(0, zm - 0.02), (1.15, zm - 0.02), (1.1, zm + 0.5), (0.85, zm + 0.6), (0, zm + 0.6)], "Z", (0.0, fy, 0), 24, "m_ship_dark", "funnel_casing", "funnel"))
    tr = math.tan(math.radians(6.0))
    o.append(rs.tube([(0.0, fy - 1.0, zm + 0.5), (0.0, fy - 1.0 + 8.0 * tr, zm + 9.0)], 0.09, "m_brass", 8, name="steam_pipe", part="funnel"))
    o.append(rs.revolve([(0, 0), (0.1, 0), (0.08, 0.35), (0.12, 0.38), (0, 0.42)], "Z", (0.0, fy - 1.0 + 8.0 * tr, zm + 9.0), 10, "m_brass", "whistle", "funnel"))
    for (dx, dy) in ((2.8, -1.5), (-2.8, -1.5), (2.8, 2.4), (-2.8, 2.4)):
        o.append(sk.stay((dx * 0.25, fy + 7.0 * tr + dy * 0.2, zm + 7.5), (dx, fy + dy, zm + 0.9), r=0.009, slot=sk.IRON, sag=0.02, name="guy"))
    # engine room skylight between the funnel and the boxes, and the boiler-room vents
    o.append(sk.box(-1.0, 1.0, SHAFT_Y + 0.8, SHAFT_Y + 2.8, zm, zm + 0.75, WHITE, 0.02, "skylight_base", "deck"))
    for side in (1, -1):
        sl = rs.plate([(SHAFT_Y + 0.85, zm + 0.75), (SHAFT_Y + 2.75, zm + 0.75), (SHAFT_Y + 2.75, zm + 1.05), (SHAFT_Y + 0.85, zm + 1.05)], 0.03, "glass_ship", "+X", 0.95,
                      name="skylight_glass", part="deck", chamfer=0.004, grid=0.0)
        o.append(sl if side > 0 else rs.mirror_x(sl, "sk_l", "deck"))
    o.append(sk.box(-1.05, 1.05, SHAFT_Y + 0.75, SHAFT_Y + 2.85, zm + 1.05, zm + 1.12, OAK, 0.01, "skylight_top", "deck"))
    for (vx, vy, f) in ((1.6, fy + 2.2, -1), (-1.6, fy + 2.2, -1), (1.4, SHAFT_Y - 3.5, 1), (-1.4, SHAFT_Y - 3.5, 1)):
        o += sk.vent(vx, vy, zm, 1.8, r=0.2, face=f, slot=BUFF, inside=RED)
    # the deck saloon aft: varnished panels between white pilasters, a row of windows, skylights on its roof
    y0, y1 = SAL
    zs = float(H.sheer(y0))
    xw = 2.35
    o += sk.house(-xw, xw, y0, y1, zs, zs + 2.25, slot=WHITE, roof=DECK, r=0.35, name="saloon", roof_lip=0.18)
    for side in (1, -1):
        o += sk.window_row(xw, y0 + 0.6, y1 - 0.8, zs + 1.0, zs + 1.75, 10, side=side, frame=OAK, gap=0.38, r=0.12, name="saloon_win")
    o += sk.window_row_y(y0, -1.8, 1.8, zs + 1.0, zs + 1.75, 3, toward=-1, frame=OAK, gap=0.4, r=0.1)
    for yy in (y0 + 3.0, y0 + 8.0):
        o.append(sk.box(-0.9, 0.9, yy - 0.8, yy + 0.8, zs + 2.31, zs + 2.75, OAK, 0.02, "saloon_skylight", "saloon"))
        for side in (1, -1):
            g = rs.plate([(yy - 0.75, zs + 2.4), (yy + 0.75, zs + 2.4), (yy + 0.75, zs + 2.68), (yy - 0.75, zs + 2.68)], 0.02, "glass_ship", "+X", 0.92, name="ssk", part="saloon",
                         chamfer=0.003, grid=0.0)
            o.append(g if side > 0 else rs.mirror_x(g))
    o += sk.rail([(-xw - 0.1, y0 - 0.1, zs + 2.31), (xw + 0.1, y0 - 0.1, zs + 2.31), (xw + 0.1, y1, zs + 2.31), (-xw - 0.1, y1, zs + 2.31), (-xw - 0.1, y0 - 0.1, zs + 2.31)],
                 h=0.9, posts=1.6, slot=WHITE, rows=2, name="saloon_rail")
    # masts and gaffs: fore mast forward, main mast just forward of the saloon
    for (my, h, name) in ((-15.5, 17.0, "foremast"), (6.6, 14.0, "mainmast")):
        zz = float(H.sheer(my))
        o.append(sk.mast(0.0, my, zz, zz + h, 0.18, 0.085, slot=BUFF, name=name, rake=3.0))
        o.append(rs.tube([(0.0, my + 0.15, zz + 3.2), (0.0, my + 5.0, zz + 4.6)], 0.07, BUFF, 8, name=name + "_gaff", part="masts"))
        o.append(rs.tube([(0.0, my + 0.15, zz + 1.4), (0.0, my + 5.5, zz + 1.6)], 0.08, BUFF, 8, name=name + "_boom", part="masts"))
        # the furled fore-and-aft sail along the boom, and the stays
        o += [rs.tube([(0.0, my + 0.4 + t, zz + 1.75 + 0.1 * math.sin(t)) for t in np.linspace(0, 4.8, 8)], 0.16, "m_canvas", 8, name=name + "_sail", part="masts")]
        o.append(sk.stay((0.0, my + h * math.tan(math.radians(3)) * 0.9, zz + h * 0.9), (0.0, -23.9 if name == "foremast" else -14.0, 3.0 if name == "foremast" else zz + 11.0),
                         r=0.014, slot="m_rope_dark", sag=0.1, name="stay"))
        for side in (1, -1):
            for dy in (0.3, 1.3):
                o.append(sk.stay((0.0, my + h * 0.04, zz + h * 0.8), (side * (float(H.bd(my + dy)) - 0.05), my + dy, float(H.sheer(my + dy)) + 0.95), r=0.012, slot="m_rope_dark",
                                 sag=0.04, name="shroud"))
    # the bowsprit and its gear, the stem scroll, anchors and the windlass, the catheads
    o.append(rs.tube([(0.0, -23.6, 2.9), (0.0, -28.0, 3.6)], 0.13, OAK, 10, name="bowsprit", part="bow"))
    o.append(sk.stay((0.0, -27.8, 3.55), (0.0, -23.9, 0.6), r=0.016, slot="m_rope_dark", name="bobstay"))
    o.append(rs.revolve([(0, -0.28), (0.16, -0.2), (0.2, 0.0), (0.15, 0.2), (0, 0.26)], "Y", (0.0, -24.05, 2.55), 12, BUFF, "scroll", "bow"))
    zw = float(H.sheer(-20.5))
    o.append(rs.revolve([(0, -0.9), (0.24, -0.9), (0.27, -0.4), (0.27, 0.4), (0.24, 0.9), (0, 0.9)], "X", (0.0, -20.5, zw + 0.5), 14, sk.IRON, "windlass", "bow"))
    for side in (1, -1):
        o.append(sk.box(side * 1.1 - 0.12, side * 1.1 + 0.12, -20.75, -20.25, zw, zw + 0.85, BLK, 0.02, "windlass_cheek", "bow"))
        o += sk.anchor_pocket(H, -21.6, 1.75, side=side)
        o += sk.bollard(side * 2.0, -18.0, float(H.sheer(-18.0)), r=0.1, h=0.4, slot=BLK)
        o += sk.bollard(side * 2.0, 21.0, float(H.sheer(21.0)), r=0.1, h=0.4, slot=BLK)
    # two boats on chocks on the after sponsons, upside down, under their covers
    for side in (1, -1):
        bx = side * (BOX_X0 + 1.2)
        by = SHAFT_Y + WR + 2.8
        bz = float(H.sheer(by)) + 0.15
        Hb = sk.Hull(5.0, sheer=[(-2.5, 0.75), (0, 0.6), (2.5, 0.7)], keel=[(-2.5, 0.4), (-2.2, 0.0), (2.2, 0.0), (2.5, 0.2)],
                     bw=[(-2.5, 0.02), (-1.5, 0.6), (1.5, 0.62), (2.5, 0.3)], bd=[(-2.5, 0.04), (-1.5, 0.72), (1.5, 0.74), (2.5, 0.45)], full=[(-2.5, 1.5), (0, 2.2), (2.5, 1.8)],
                     flare=1.2, camber=0.02, boot=0.0, strakes=0.0, dish=0.0, step=0.15, bot_n=7, deck_n=3, top_dz=0.2)
        bt = Hb.build(top=WHITE, deck="m_canvas", under=WHITE, boot=WHITE, name="boat")
        rs.move(bt, bx, by, bz)
        o.append(bt)
        for dy in (-1.2, 1.2):
            o.append(sk.box(bx - 0.6, bx + 0.6, by + dy - 0.08, by + dy + 0.08, bz - 0.15, bz + 0.05, OAK, 0.01, "chock", "boats"))
    # rails right round the deck edge between the bulwarks, life buoys, fenders
    for side in (1, -1):
        o += sk.lifebuoy(side * 3.3, 14.0, float(H.sheer(14.0)) + 0.7, side=side)
    # passengers' benches: slatted seats with backs along the bulwarks fore and aft and on the saloon roof; mail bags and a
    # hamper by the bridge ladder, the gangway plank stowed on the sponson
    def bench(x0, y0, x1, y1, z, face, name="bench"):
        L_ = math.hypot(x1 - x0, y1 - y0)
        dx, dy = (x1 - x0) / L_, (y1 - y0) / L_
        nx, ny = face
        o_ = []
        for k in range(3):
            off = 0.12 + k * 0.12
            o_.append(rs.bar([(x0 + nx * off, y0 + ny * off, z + 0.44), (x1 + nx * off, y1 + ny * off, z + 0.44)], 0.09, 0.03, OAK, 0.004, name + "_slat", "benches", up=(0, 0, 1)))
        for k in range(2):
            zz = z + 0.62 + k * 0.16
            o_.append(rs.bar([(x0 + nx * 0.04, y0 + ny * 0.04, zz), (x1 + nx * 0.04, y1 + ny * 0.04, zz)], 0.025, 0.09, OAK, 0.004, name + "_back", "benches", up=(0, 0, 1)))
        for t in np.linspace(0.0, 1.0, max(2, int(L_ / 1.6) + 1)):
            px, py = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            o_.append(rs.tube([(px + nx * 0.4, py + ny * 0.4, z), (px + nx * 0.36, py + ny * 0.36, z + 0.44), (px + nx * 0.03, py + ny * 0.03, z + 0.44),
                               (px, py, z + 0.86)], 0.018, "m_iron_paint", 5, name=name + "_frame", part="benches"))
        return o_
    for side in (1, -1):
        for (ya, yb) in ((-16.5, -9.5), (21.0 - 0.5, 23.0)):
            xa = side * (float(H.bd(ya)) - 0.12)
            xb = side * (float(H.bd(yb)) - 0.12)
            o += bench(xa, ya, xb, yb, float(H.sheer((ya + yb) / 2)), (-side, 0.0))
    zs = float(H.sheer(SAL[0])) + 2.31
    for side in (1, -1):
        o += bench(side * 1.9, SAL[0] + 1.0, side * 1.9, SAL[0] + 2.2, zs, (-side, 0.0), name="roof_bench")
        o += bench(side * 1.9, SAL[0] + 4.4, side * 1.9, SAL[0] + 7.2, zs, (-side, 0.0), name="roof_bench")
    zd = float(H.sheer(SHAFT_Y + 1.8))
    for k, (bx, by) in enumerate(((2.25, SHAFT_Y + 1.4), (2.55, SHAFT_Y + 1.75), (2.3, SHAFT_Y + 2.1), (2.6, SHAFT_Y + 2.45))):
        bag = rs.revolve([(0, -0.32), (0.16, -0.28), (0.2, 0.0), (0.16, 0.28), (0, 0.32)], "Y", (bx, by, zd + 0.17 + 0.3 * (k == 3)), 10, "m_canvas", "mailbag", "deck")
        o.append(bag)
    o.append(sk.box(-2.7, -2.0, SHAFT_Y + 1.3, SHAFT_Y + 1.9, zd, zd + 0.5, "m_timber_dark", 0.02, "hamper", "deck", grid=0))
    yg = SHAFT_Y - WR - 2.6
    o.append(sk.box(BOX_X0 + 0.2, BOX_X0 + 0.9, yg - 2.0, yg + 2.0, float(H.sheer(yg)) + 0.02, float(H.sheer(yg)) + 0.1, OAK, 0.01, "gangway", "deck", grid=0))
    for k in range(4):
        y_ = yg - 1.8 + k * 1.2
        o.append(sk.box(BOX_X0 + 0.18, BOX_X0 + 0.92, y_ - 0.03, y_ + 0.03, float(H.sheer(yg)) + 0.1, float(H.sheer(yg)) + 0.13, OAK, 0.004, "gangway_cleat", "deck", grid=0))

    # the after flagstaff and a deck lamp
    o.append(sk.mast(0.0, 23.6, float(H.sheer(23.6)) + 0.9, float(H.sheer(23.6)) + 4.5, 0.05, 0.03, slot=OAK, name="flagstaff"))
    return o


def build(args):
    sk.init()
    H, body = hull()
    pieces = superstructure(H) + paddle_box(H, 1) + paddle_box(H, -1)
    pieces = [p for p in pieces if p is not None]
    body = sk.finish([body] + pieces, VID)
    wheel = paddle_wheel()
    parts = {VID + "_paddle": wheel}
    xw = (BOX_X0 + BOX_X1) / 2
    entries = [{"mesh": VID + "_paddle", "kind": "rotor", "axis": [1, 0, 0], "at": [xw, SHAFT_Y, SHAFT_Z], "radius": WR, "side": "right"},
               {"mesh": VID + "_paddle", "kind": "rotor", "axis": [1, 0, 0], "at": [-xw, SHAFT_Y, SHAFT_Z], "radius": WR, "side": "left"}]
    zm = float(H.sheer(0.0))
    tr = math.tan(math.radians(6.0))
    anchors = {"bow": [0.0, -23.6, 0.0], "stern": [0.0, 24.0, 0.0], "funnel_main": [0.0, SHAFT_Y + 4.2 + 9.7 * tr, zm + 10.2],
               "whistle": [0.0, SHAFT_Y + 3.2 + 8.0 * tr, zm + 9.4], "paddle_spray_r": [BOX_X1, SHAFT_Y + WR, 0.0], "paddle_spray_l": [-BOX_X1, SHAFT_Y + WR, 0.0],
               "light_mast": [0.0, -15.5, float(H.sheer(-15.5)) + 15.0], "light_port": [BOX_X1 + 0.1, SHAFT_Y - 1.0, SHAFT_Z + 1.5],
               "light_starboard": [-BOX_X1 - 0.1, SHAFT_Y - 1.0, SHAFT_Z + 1.5], "helm": [0.0, SHAFT_Y + 0.35, SHAFT_Z + 3.4], "soot_funnel": [0.0, SHAFT_Y + 4.6, zm + 10.0]}
    info = dict(length=52.0, hull_length=48.0, beam=11.6, hull_beam=6.5, draught=1.62, draught_empty=1.35, freeboard=1.95, max_speed_kmh=22, era=1850, era_to=1925, passengers=250,
                capacity_t=20, cargo=["passengers", "mail", "goods"], waters=["river", "sea"], paint_default="#1e2023")
    notes = ("Iron paddle-steamer packet of about 1865, 48 m hull (52 m with the bowsprit), 11.6 m over the paddle boxes. The two paddle wheels share the part "
             "ship_packet_1850_a_paddle (rotor, axis X, radius 2.55; turn both the same way by distance / radius; their bottoms dip 0.7 m into the water: spray at "
             "paddle_spray_*). Smoke from funnel_main (coal smoke, heavy).")
    if args.get("local") or sk.LOCAL:
        import kit  # noqa: F401
        from mathutils import Matrix
        objs = [body]
        for e in entries:
            d = wheel.copy()
            d.data = wheel.data
            __import__("bpy").context.scene.collection.objects.link(d)
            d.matrix_world = Matrix.Translation(e["at"])
            objs.append(d)
        sk.local_shot(VID, objs, views=str(args.get("views", "q,side,front,top")).split(","))
        return
    return sk.export(VID, body, parts, entries, anchors, info, notes, age=0.5, mask_size=2048,
                     marks=sk.hull_story(H, rust_sources=[(-21.6, 1.6, 1, 1.5), (-21.6, 1.6, -1, 1.5)] + [(y, 1.7, s, 1.2) for y in (-12.0, -6.0, 6.0, 12.0) for s in (1, -1)],
                                         scuffs=[(-9.5, 6.5, 0.2, 1.5)], strength=0.9), dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
