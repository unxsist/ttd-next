"""ship_narrowboat_1850_a: a horse-drawn canal narrowboat of about 1860, working coal and goods (1850-1935).

    tools/buildpc/bl.sh ships art/blender/ships/narrowboat.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/narrowboat.py -- --local          (small machine shape check)

A wooden boat 20.5 m on the hull (21.2 m with the rudder) and 2.1 m in the beam, flat bottomed, near-vertical sides, the
bow a full rounded "swim" up to a raked stem post, the stern a counter over the big wooden rudder and its sweeping helm.
The hull is tarred black planking; the cabin aft (3.1 m) is the company's livery (slot m_paint_boat_livery, tinted per
company) framed in green with cream lining and red panels, a stove chimney with brass bands, a water can and a mop on the
roof. Forward of it the long open hold: the floor and inner sides are bare, dark timber; a top plank runs on stands from
the cratch (the triangular board at the fore end of the hold) to the cabin roof, and the towing mast stands in the fore
third, where the horse's line ties on (anchor `towline`).

Loaded (z = 0 is the loaded waterline) the gunwale is only 0.2 m out of the water and the hold is sheeted up: the side and
top cloths, black tarred canvas laced over the top plank, are the part `ship_narrowboat_1850_a_cloths` (kind cargo: shown
when loaded, hidden when empty, when the hull also rises by draught - draught_empty).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

VID = "ship_narrowboat_1850_a"
L = 20.5
HOLD = (-7.55, 6.15)
Z_FLOOR = -0.58
PLANK_Z = 1.30          # the top plank's top, over the hold, above the loaded waterline
CAB = (6.15, 9.25)      # the cabin, along y
CAB_TOP = 1.52
TAR, OAK, DARK = "m_timber_tar", "m_timber_oak", "m_timber_dark"
LIV, GRN, CRM, RED, BLK = "m_paint_boat_livery", "m_paint_boat_green", "m_paint_boat_cream", "m_paint_boat_red", "m_paint_boat_black"
YEL, WHT, BLU = "m_paint_boat_yellow", "m_rope_white", "m_paint_boat_blue"
CLOTH = "m_timber_tar_cloth"
HATCH = (CAB[1] - 0.72, CAB[1])
ART, ATLAS = "m_paint_boat_art", "nb_atlas.png"     # roses and castles, the carrier's lettering (2d's GPT-image panels: make_atlases.sh)
NB_ATLAS = {"castle_l": (8, 8, 1008, 1008), "castle_r": (1032, 8, 1008, 1008), "door_l": (8, 1032, 496, 1008), "door_r": (520, 1032, 496, 1008),
            "letter1": (1032, 1032, 1008, 248), "letter2": (1032, 1296, 1008, 248), "border": (1032, 1560, 1008, 88)}   # the steerer's hatch in the cabin roof, the slide pushed forward off it


def hull():
    H = sk.Hull(
        L,
        sheer=[(-10.25, 0.98), (-9.6, 0.70), (-8.6, 0.42), (-7.0, 0.26), (0.0, 0.20), (6.0, 0.24), (9.0, 0.38), (10.25, 0.50)],
        keel=[(-10.25, 0.55), (-9.9, -0.05), (-9.3, -0.55), (-8.4, -0.76), (7.6, -0.78), (9.0, -0.55), (9.8, -0.25), (10.25, -0.10)],
        bw=[(-10.25, 0.03), (-9.8, 0.30), (-9.0, 0.66), (-7.8, 0.95), (-6.4, 1.03), (6.6, 1.03), (8.2, 0.94), (9.4, 0.62), (10.0, 0.30), (10.25, 0.10)],
        bd=[(-10.25, 0.05), (-9.7, 0.44), (-8.8, 0.80), (-7.6, 1.01), (-6.4, 1.05), (6.6, 1.05), (8.5, 1.00), (9.6, 0.80), (10.25, 0.44)],
        full=[(-10.25, 2.0), (-8.6, 5.0), (-7.0, 9.0), (8.0, 9.0), (10.25, 3.5)],
        flare=1.0, camber=0.03, boot=0.0, strakes=0.19, lap=0.007, dish=0.0, step=0.22, bot_n=10, deck_n=6, top_dz=0.2,
        sig={"bw": 0.3, "bd": 0.3, "keel": 0.15, "sheer": 0.3, "full": 0.3}, holds=[(HOLD[0], HOLD[1], Z_FLOOR, 0.11)], breaks=[CAB[0], CAB[1]])

    def slots(ym, zm, r):
        if r >= H.R_DECK:
            hf, _, _ = H.hold_at(ym)
            if hf > 0.5:
                return OAK if r == H.R_DECK else TAR             # the gunwale capping; the hold's sides and floor, black with coal and tar
            return DARK                                          # the small decks fore and aft: oiled, dark
        zs = float(H.sheer(ym))
        if zm > zs - 0.17 and r < H.R_DECK:
            return "m_paint_boat_livery2"                       # the top bends: painted in the company's secondary, a light line the length of the boat
        return TAR
    ob = H.build(top=TAR, deck="m_timber_deck", under=TAR, boot=TAR, slot_fn=slots, name=VID)
    return H, ob


def cabin(H):
    o = []
    y0, y1 = CAB
    zb = 0.20
    xs = 1.0
    # the cabin sides: framed panels with lining (geometry), both sides
    for side in (1, -1):
        zd = lambda y: float(H.sheer(y))  # noqa: E731
        out = [(y0, zd(y0) - 0.04, 0.0), (y1, zd(y1) - 0.04, 0.0), (y1, CAB_TOP, 0.03), (y0, CAB_TOP, 0.03)]
        p = rs.plate(out, 0.05, RED, "+X", xs, lines=[(0.035, "m_paint_boat_livery2"), (0.05, RED)], name="cabin_side", part="cabin", chamfer=0.008, grid=0.3)
        o.append(p if side > 0 else rs.mirror_x(p, "cabin_side_l", "cabin"))
        shapes_ = []
        # two panels: the livery name board and the small one by the doors
        for (a, b) in ((y0 + 0.18, y1 - 1.05), (y1 - 0.9, y1 - 0.18)):
            big = b - a > 1.0
            pn = rs.plate([(a, 0.62, 0.05), (b, 0.62, 0.05), (b, CAB_TOP - 0.16, 0.05), (a, CAB_TOP - 0.16, 0.05)], 0.012, YEL, "+X", xs + 0.012,
                          lines=[(0.02, GRN), (0.045, LIV if big else GRN)], name="panel", part="cabin", chamfer=0.003, grid=0.15)
            shapes_.append(pn)
        for pn in shapes_:
            o.append(pn if side > 0 else rs.mirror_x(pn, "panel_l", "cabin"))
        # the side hatch (a small door on the +X side) and the brass handrail on the roof's edge
        rl = rs.tube([(xs - 0.12, y0 + 0.3, CAB_TOP + 0.10), (xs - 0.12, y0 + 0.4, CAB_TOP + 0.13), (xs - 0.12, y1 - 0.4, CAB_TOP + 0.13), (xs - 0.12, y1 - 0.3, CAB_TOP + 0.10)],
                     0.012, "m_brass", 6, name="handrail", part="cabin", fillet=0.06)
        o.append(rl if side > 0 else rs.mirror_x(rl, "handrail_l", "cabin"))
    # the front bulkhead (faces the hold) and the back (the doors, facing aft)
    o.append(rs.plate([(-xs, 0.2), (xs, 0.2), (xs, CAB_TOP), (-xs, CAB_TOP)], 0.05, GRN, "-Y", y0, name="cabin_front", part="cabin", chamfer=0.008, grid=0.3))
    o.append(rs.plate([(-xs, 0.30, 0.0), (xs, 0.30, 0.0), (xs, CAB_TOP, 0.03), (-xs, CAB_TOP, 0.03)], 0.05, RED, "+Y", y1, name="cabin_back", part="cabin",
                      chamfer=0.008, grid=0.3))
    for dx in (-0.29, 0.29):                    # the two doors, each a red panel in a cream frame, with a brass knob
        o.append(rs.plate([(dx - 0.25, 0.42, 0.02), (dx + 0.25, 0.42, 0.02), (dx + 0.25, CAB_TOP - 0.05, 0.02), (dx - 0.25, CAB_TOP - 0.05, 0.02)], 0.03, GRN, "+Y",
                          y1 + 0.03, lines=[(0.025, YEL), (0.04, GRN), (0.07, RED)], name="door", part="cabin", chamfer=0.004, grid=0.2))

        o.append(rs.revolve([(0, 0), (0.022, 0), (0.026, 0.02), (0.02, 0.035), (0, 0.04)], "Y", (dx - 0.18 * (1 if dx > 0 else -1), y1 + 0.03, 0.95), 10, "m_brass", "knob", "cabin"))
    # the painted art: the carrier's name on the big panel, a castle on the small one, castle-and-roses doors, a border of
    # diamonds and hearts under the roof's edge
    xf = xs + 0.012 + 0.003
    yl, yc_ = (y0 + 0.18 + y1 - 1.05) / 2, (y1 - 0.9 + y1 - 0.18) / 2
    for side, castle in ((1, "castle_l"), (-1, "castle_r")):
        u = (0.0, float(side), 0.0)
        for (yc, w, h, key) in ((yl, 1.72, 0.43, "letter1"), (yc_, 0.62, 0.64, castle)):
            o.append(sk.decal((side * xf, yc - side * w / 2, 0.99 - h / 2), u, (0, 0, 1), w, h, sk.atlas_rect(NB_ATLAS[key]), ART, ATLAS, name="panel_art"))
        n = 3
        lb = (y1 - y0 - 0.2) / n
        for k in range(n):
            ya = y0 + 0.1 + k * lb
            o.append(sk.decal((side * (xs + 0.003), ya if side > 0 else ya + lb, CAB_TOP - 0.14), u, (0, 0, 1), lb, 0.085, sk.atlas_rect(NB_ATLAS["border"]), ART, ATLAS,
                              name="border_art"))
    for dx, key in ((0.29, "door_l"), (-0.29, "door_r")):
        o.append(sk.decal((dx + 0.22, y1 + 0.033, 0.455), (-1, 0, 0), (0, 0, 1), 0.44, 0.97, sk.atlas_rect(NB_ATLAS[key]), ART, ATLAS, name="door_art"))
    # the roof: a cambered plate, black, with a lip; the slide hatch over the doors
    rz = lambda x, y: CAB_TOP + 0.06 + 0.07 * (1 - (x / (xs + 0.04)) ** 2)  # noqa: E731
    o.append(sk.slab(rz, -xs - 0.04, xs + 0.04, y0 - 0.03, HATCH[0], 8, 12, 0.04, LIV, "roof", "cabin", edge_slot=CRM))
    for sx in (1, -1):      # the roof either side of the open hatch
        a, b = sorted((sx * 0.42, sx * (xs + 0.04)))
        o.append(sk.slab(rz, a, b, HATCH[0], y1 + 0.03, 3, 3, 0.04, LIV, "roof_hatch_side", "cabin", edge_slot=CRM))
    o.append(sk.box(-0.44, 0.44, HATCH[0] - 0.05, HATCH[0], CAB_TOP + 0.02, CAB_TOP + 0.17, RED, 0.008, "hatch_coaming", "cabin", grid=0))
    for sx in (1, -1):         # a band of the company's secondary down each side of the roof, so the cabin reads from the air
        xa, xb = sorted((sx * 0.62, sx * 0.78))
        o.append(sk.slab(lambda x, y: rz(x, y) + 0.004, xa, xb, y0 + 0.05, HATCH[0] - 0.08, 2, 8, 0.004, "m_paint_boat_livery2", "roof_band", "cabin"))
    # the slide, pushed forward off the hatch while the boat is under way
    o.append(sk.box(-0.42, 0.42, HATCH[0] - 0.78, HATCH[0] - 0.03, CAB_TOP + 0.13, CAB_TOP + 0.22, RED, 0.01, "slide", "cabin", grid=0))
    o.append(sk.box(-0.36, 0.36, HATCH[0] - 0.73, HATCH[0] - 0.06, CAB_TOP + 0.22, CAB_TOP + 0.245, YEL, 0.006, "slide_top", "cabin", grid=0))
    # inside the hatch: the cabin's floor and back step (dark), so the opening is not a hole into nothing
    o.append(sk.box(-0.9, 0.9, HATCH[0] - 0.4, y1 - 0.02, 0.18, 0.24, DARK, 0.01, "cabin_floor", "cabin", grid=0))
    o.append(sk.box(-0.9, 0.9, HATCH[0] - 0.42, HATCH[0] - 0.36, 0.24, CAB_TOP + 0.04, "m_paint_boat_cream", 0.005, "bulkhead_in", "cabin", grid=0))
    # the stove chimney with its brass bands, the water can, a mop and a coil of line on the roof
    cy = y0 + 0.55
    o.append(rs.revolve([(0, CAB_TOP + 0.05), (0.075, CAB_TOP + 0.05), (0.07, CAB_TOP + 0.62), (0.085, CAB_TOP + 0.64), (0.085, CAB_TOP + 0.68), (0.06, CAB_TOP + 0.69),
                         (0.05, CAB_TOP + 0.5), (0, CAB_TOP + 0.5)], "Z", (0.42, cy, 0), 14, BLK, "chimney", "cabin"))
    for zz in (0.18, 0.34, 0.5):
        o.append(rs.revolve([(0.072, CAB_TOP + zz), (0.08, CAB_TOP + zz), (0.08, CAB_TOP + zz + 0.03), (0.072, CAB_TOP + zz + 0.03)], "Z", (0.42, cy, 0), 14, "m_brass", "band",
                            "cabin"))
    can = [(0, 0), (0.15, 0), (0.15, 0.36), (0.12, 0.42), (0.05, 0.45), (0.05, 0.5), (0, 0.5)]
    for (cx_, cy_, body, band) in ((-0.45, y0 + 1.7, RED, YEL), (-0.45, y0 + 1.25, GRN, RED)):
        o.append(rs.revolve([(r, CAB_TOP + 0.10 + t) for r, t in can], "Z", (cx_, cy_, 0), 16, body, "water_can", "cabin"))
        for zz in (0.12, 0.30):
            o.append(rs.revolve([(0.151, CAB_TOP + 0.10 + zz), (0.157, CAB_TOP + 0.10 + zz), (0.157, CAB_TOP + 0.13 + zz), (0.151, CAB_TOP + 0.13 + zz)], "Z", (cx_, cy_, 0), 16,
                                band, "can_band", "cabin"))
    o.append(rs.tube([(-0.3, y0 + 0.2, CAB_TOP + 0.14), (-0.3, y1 - 0.9, CAB_TOP + 0.14)], 0.018, OAK, 6, name="mop", part="cabin"))
    o.append(rs.revolve([(0, -0.1), (0.07, -0.08), (0.08, 0.0), (0.07, 0.06), (0, 0.08)], "Y", (-0.3, y0 + 0.12, CAB_TOP + 0.14), 10, "m_rope", "mop_head", "cabin"))
    o.append(sk.coil(0.35, y0 + 1.9, CAB_TOP + 0.09, r=0.22, turns=4, rr=0.016, slot=WHT))
    return o


def hold_gear(H):
    """The cratch, the stands and the top plank, the towing mast, the fore deck's fittings."""
    o = []
    yc = HOLD[0]
    # the cratch: a triangular board standing at the fore end of the hold, framed, painted
    zg = float(H.sheer(yc))
    tri = [(-1.0, zg - 0.02), (1.0, zg - 0.02), (0.06, PLANK_Z + 0.02), (-0.06, PLANK_Z + 0.02)]
    o.append(rs.plate(tri, 0.04, GRN, "-Y", yc - 0.02, lines=[(0.04, YEL), (0.06, GRN), (0.10, CRM)], name="cratch", part="hold", chamfer=0.006, grid=0.3))
    dzc = zg + (PLANK_Z - zg) * 0.36
    o.append(rs.plate([(0.0, dzc - 0.22), (0.26, dzc), (0.0, dzc + 0.22), (-0.26, dzc)], 0.01, RED, "-Y", yc - 0.032, lines=[(0.03, YEL), (0.045, RED)],
                      name="cratch_diamond", part="hold", chamfer=0.003, grid=0.0))
    # stands: posts from the floor to the plank
    stands = [-3.1, 1.6]
    for ys in stands:
        o.append(sk.box(-0.05, 0.05, ys - 0.05, ys + 0.05, Z_FLOOR, PLANK_Z + 0.05, "m_paint_boat_cream", 0.008, "stand", "hold"))
        o.append(sk.box(-0.16, 0.16, ys - 0.06, ys + 0.06, PLANK_Z, PLANK_Z + 0.05, RED, 0.008, "stand_head", "hold"))
    # the top plank from the cratch to the cabin roof, a little sag between its supports
    pts = []
    ys_ = [yc + 0.05, stands[0], stands[1], HOLD[1] - 0.02]
    zs_ = [PLANK_Z + 0.07, PLANK_Z + 0.06, PLANK_Z + 0.06, CAB_TOP + 0.09]       # on top of the cloths: the walkway over the load
    for k in range(len(ys_) - 1):
        for t in np.linspace(0, 1, 6, endpoint=False):
            y = ys_[k] + (ys_[k + 1] - ys_[k]) * t
            z = zs_[k] + (zs_[k + 1] - zs_[k]) * t - 0.035 * math.sin(math.pi * t)
            pts.append((0.0, y, z))
    pts.append((0.0, ys_[-1], zs_[-1]))
    o.append(rs.bar(pts, 0.28, 0.04, OAK, 0.006, "top_plank", "hold", up=(0, 0, 1)))
    # the towing mast: a stout post in the fore third with an iron cap and the line's hook
    ym = -5.0
    o.append(sk.box(-0.07, 0.07, ym - 0.07, ym + 0.07, Z_FLOOR, 1.95, OAK, 0.012, "towing_mast", "hold"))
    o.append(sk.box(-0.085, 0.085, ym - 0.085, ym + 0.085, 1.80, 1.98, sk.IRON, 0.008, "mast_cap", "hold"))
    o.append(rs.tube([(0.0, ym - 0.085, 1.92), (0.0, ym - 0.16, 1.92), (0.0, ym - 0.16, 1.86)], 0.012, sk.IRON, 6, name="mast_hook", part="hold"))
    # the fore deck: the stem post's iron band, a T-stud and the button fender on the stem
    o += sk.cleat(0.0, -9.2, float(H.sheer(-9.2)) + 0.01, L=0.22, slot=sk.IRON, along="X")
    stem = rs.tube([(0.0, -10.27 + 0.02 * k / 6, 0.95 - 1.2 * k / 6) for k in range(7)], 0.035, sk.IRON, 8, name="stem_band", part="hull_fittings")
    o.append(stem)
    bf = rs.revolve([(0, -0.15), (0.12, -0.14), (0.17, -0.06), (0.17, 0.06), (0.12, 0.14), (0, 0.15)], "Y", (0.0, -10.38, 0.35), 12, WHT, "button_fender", "hull_fittings")
    o.append(bf)
    # the stern: the rudder (elum) and its helm, a fender on the rudder's head
    o.append(rs.plate([(9.95, -0.74, 0.0), (11.0, -0.70, 0.12), (11.0, 0.42, 0.06), (10.55, 0.56, 0.0), (9.95, 0.56, 0.0)], 0.10, TAR, "+X", 0.05,
                      name="rudder", part="rudder", chamfer=0.012, grid=0.25))
    o.append(sk.box(-0.07, 0.07, 10.12, 10.26, 0.4, 0.82, RED, 0.01, "rudder_head", "rudder"))
    for zz, sl in ((0.62, YEL), (0.70, BLU)):
        o.append(sk.box(-0.073, 0.073, 10.117, 10.263, zz, zz + 0.04, sl, 0.004, "rudder_band", "rudder", grid=0))
    # the white horse-hair tail hung from the rudder head, and the Turk's heads on the tiller
    o.append(rs.revolve([(0.0, 0.0), (0.03, 0.02), (0.045, 0.2), (0.035, 0.42), (0.0, 0.5)], "Z", (0.0, 10.3, 0.3), 10, WHT, "tail", "rudder"))
    for t in (0.25, 0.5, 0.78):
        p0 = np.array([(0.0, 10.2, 0.78), (0.0, 9.9, 0.98), (0.0, 9.3, 1.2), (0.0, 8.95, 1.27)])
        k = min(int(t * 3), 2)
        a_, b_ = p0[k], p0[k + 1]
        f = t * 3 - k
        c = a_ + (b_ - a_) * f
        d = (b_ - a_) / max(np.linalg.norm(b_ - a_), 1e-6)
        o.append(rs.tube([tuple(c - d * 0.035), tuple(c + d * 0.035)], 0.046, WHT, 10, name="turks_head", part="rudder"))
    o.append(rs.tube([(0.0, 10.2, 0.78), (0.0, 9.9, 0.98), (0.0, 9.3, 1.2), (0.0, 8.95, 1.27)], 0.035, OAK, 8, name="helm", part="rudder", fillet=0.3))
    o += [rs.revolve([(r, t) for r, t in [(0, -0.12), (0.1, -0.1), (0.13, 0.0), (0.1, 0.1), (0, 0.12)]], "Y", (0.0, 11.08, 0.2), 10, WHT, "rudder_fender", "rudder")]
    for zz in (0.0, -0.4):                       # the rudder's iron straps and pintles
        o.append(sk.box(-0.065, 0.065, 9.95, 10.4, zz - 0.03, zz + 0.03, sk.IRON, 0.006, "pintle", "rudder"))
    # the counter's fittings: a dolly on each quarter, a coiled line
    for sx in (-0.55, 0.55):
        o.append(rs.revolve([(0, 0), (0.05, 0), (0.045, 0.16), (0.07, 0.18), (0.07, 0.21), (0, 0.22)], "Z", (sx, 9.6, float(H.sheer(9.6))), 10, sk.IRON, "dolly", "hull_fittings"))
    o.append(sk.coil(0.0, 9.75, float(H.sheer(9.75)) + 0.03, r=0.2, turns=3, rr=0.013, slot="m_rope_dark"))
    # a rubbing band of oak along each side just under the gunwale
    o += H.strake_bar(-8.8, 9.6, 0.10, r=0.035, slot=OAK, name="rubbing")
    return o


def cloths(H):
    """The sheeted hold (part kind cargo): side cloths from the gunwale up to the top plank on each side, laced across it."""
    from lib import shapes  # noqa: F401
    y0, y1 = HOLD[0] + 0.06, HOLD[1] - 0.06
    ny = 70
    V, F = [], []
    rows = 7
    for j in range(ny + 1):
        y = y0 + (y1 - y0) * j / ny
        zt = PLANK_Z + 0.01 + (0.0 if y < 1.6 else (CAB_TOP - PLANK_Z) * (y - 1.6) / (HOLD[1] - 1.6) * 0.85)
        zg = float(H.sheer(y)) + 0.01
        xg = float(H.bd(y)) - 0.06
        # sag between stands
        sag = 0.0
        for (a, b) in ((y0, -3.1), (-3.1, 1.6), (1.6, y1)):
            if a <= y <= b:
                sag = 0.06 * math.sin(math.pi * (y - a) / (b - a))
        for i in range(-rows, rows + 1):
            t = abs(i) / rows
            x = math.copysign(xg * t, i) if i else 0.0
            bell = 1.0 - t ** 1.5                     # the cloth bellies out over the load
            z = zg + (zt - zg) * (1 - t) - sag * (1 - t) * 0.6 + 0.10 * math.sin(math.pi * t) * 0.6
            x += math.copysign(0.06 * math.sin(math.pi * t), i) if i else 0.0
            V.append((x, y, z + 0.005 * math.sin(y * 7.0 + i)))
    w = 2 * rows + 1
    FS = []
    for j in range(ny):
        for i in range(w - 1):
            a = j * w + i
            F.append((a, a + w, a + w + 1, a + 1))
            FS.append("m_timber_tar_tarp" if abs(i - (rows - 0.5)) < 2.6 else CLOTH)     # the top cloths green-tarred, the side cloths black
    ob = rs.mesh("cloths", V, F, CLOTH, "cloths", True, FS)
    rs.recalc(ob)
    o = [ob]
    # the lacing strings: across the top at every 0.6 m, from gunwale ring to gunwale ring over the plank
    for y in np.arange(y0 + 0.3, y1, 0.62):
        zt = PLANK_Z + 0.01 + (0.0 if y < 1.6 else (CAB_TOP - PLANK_Z) * (y - 1.6) / (HOLD[1] - 1.6) * 0.85)
        zg = float(H.sheer(y)) + 0.01
        xg = float(H.bd(y)) - 0.06
        sag = 0.0
        for (a, b) in ((y0, -3.1), (-3.1, 1.6), (1.6, y1)):
            if a <= y <= b:
                sag = 0.06 * math.sin(math.pi * (y - a) / (b - a))
        pts = []
        for i in range(-rows, rows + 1):
            t = abs(i) / rows
            x = math.copysign(xg * t + 0.06 * math.sin(math.pi * t), i) if i else 0.0
            z = zg + (zt - zg) * (1 - t) - sag * (1 - t) * 0.6 + 0.10 * math.sin(math.pi * t) * 0.6
            pts.append((x * 1.01, y, z + 0.016))
        o.append(rs.tube(pts, 0.018, WHT, 5, name="lacing", part="cloths"))
    return o


def build(args):
    sk.init()
    H, body = hull()
    pieces = cabin(H) + hold_gear(H)
    pieces = [p for p in pieces if p is not None]
    body = sk.finish([body] + pieces, VID)
    sk.decal_uvs(body)
    cl = sk.part_mesh(cloths(H), VID + "_cloths")
    parts = {VID + "_cloths": cl}
    entries = [{"mesh": VID + "_cloths", "kind": "cargo", "at": [0, 0, 0], "show": "loaded"}]
    anchors = {"bow": [0.0, -10.25, 0.0], "stern": [0.0, 10.1, 0.0], "towline": [0.0, -5.16, 1.9], "funnel_stove": [0.42, CAB[0] + 0.55, CAB_TOP + 0.66],
               "light_mast": [0.0, -5.0, 1.98], "helm": [0.0, (HATCH[0] + CAB[1]) / 2, 0.24], "door": [0.0, CAB[1] + 0.3, 0.3]}
    info = dict(length=21.2, beam=2.1, draught=0.78, draught_empty=0.25, freeboard=0.20, max_speed_kmh=6, era=1850, era_to=1935, capacity_t=25,
                cargo=["coal", "goods", "grain", "bricks"], waters=["canal", "river"], horse_drawn=True, paint_slot=LIV, paint_default="#1f4d8c",
                hull_length=20.5)
    notes = ("Horse-drawn wooden narrowboat of about 1860, 20.5 m hull + rudder = 21.2 m overall, 2.1 m beam. The horse walks the towpath (life system); its line ties "
             "to the towing mast (anchor towline). Part _cloths (kind cargo) is the sheeted hold: show it when loaded. Cabin livery slot m_paint_boat_livery is near-white.")
    if args.get("local") or sk.LOCAL:
        for p in (body, cl):
            pass
        sk.local_shot(VID, [body, cl], views=args.get("views", "q,side,front,rear,top").split(","))
        return
    side = sk.export(VID, body, parts, entries, anchors, info, notes, age=0.45, marks=sk.hull_story(H, scuffs=[(-9.5, -6.0, -0.1, 0.25), (6.0, 10.2, -0.1, 0.35)],
                                                                                                    rust_sources=[], strength=0.8),
                     dry=bool(args.get("noexport")))
    return side


if __name__ == "__main__":
    build(sk.ARGS)
