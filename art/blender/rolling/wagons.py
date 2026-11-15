"""The four-wheel goods stock, about 6 m over couplers, from one underframe and one planking kit:

    wagon_coal_a    five-plank open wagon with a coal load
    wagon_van_a     covered van with sliding doors
    wagon_brake_a   goods brake van with a verandah and a stove chimney

    tools/buildpc/bl.sh rolling art/blender/rolling/wagons.py [-- --only=wagon_van_a] [--noexport] [--shots=far,near]

Every board is its own piece of geometry with chamfered edges (the grooves between planks are real), the ironwork is black
strap on top with bolt heads, nothing is lettered. All three share one wheelset mesh (wagon_wheelset_a).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import livery as LV  # noqa: E402

L = 6.00
BODY = L - 2 * (S.BUFFER_CLEAR + S.BUFFER_LENGTH)     # 4.98: the headstock faces
YA, YB = -BODY / 2, BODY / 2
AXLE_Y = 1.45                                         # wheelbase 2.90
D_W = S.WHEEL_DIAMETER["wagon"]
R_W = D_W / 2
X_BODY = 1.175
Z0 = S.FLOOR_Z - 0.03                                 # bottom edge of the body sides
WHEEL_ID = "wagon_wheelset_a"
GR, NB, ST, WD, K = "m_wood_grey", "nosnow_black", "nosnow_steel", "m_wood", "m_paint_black"
IR = "m_iron"                                         # body ironwork: it rusts (the underframe stays nosnow_black: dusty and oily)
AGE = {"wagon_mineral_1930_a": 0.75, "wagon_coal_a": 0.65, "wagon_van_a": 0.65, "wagon_brake_a": 0.7}      # coal: 0.8 streaked the owners' lettering away (quality pass)      # suggested weathering ages: nobody cleans a wagon
MARKED = {}


def _board_slot(rng, slot, mix):
    """Most boards keep their paint; some have lost it; one in a dozen was replaced and never painted."""
    if not mix or slot in (WD, "m_wood_bare"):
        return slot
    q = rng.rand()
    return WD if q < mix[0] else ("m_wood_bare" if q < mix[0] + mix[1] else slot)


def _board_age(piece, rng):
    """Each board its own age: darker, and browner or greyer, than its neighbours."""
    rs.set_tone(piece, rng.uniform(0.0, 0.26))
    k = rng.uniform(0.0, 1.0)
    tint = (1.0, 1.0 - 0.10 * k, 1.0 - 0.22 * k) if rng.rand() < 0.5 else (1.0 - 0.08 * k, 1.0 - 0.04 * k, 1.0)
    story.mark(piece, lambda P, N: np.ones(len(P)), tint)
    return piece


def boards(frame, at, a0, a1, b0, b1, pitch, along, slot, thick=0.055, holes=(), name="boards", part=None, seed=0, odd=None, mix=(0.16, 0.07)):
    """A wall of separate boards in the plane `frame` at `at` (plate() coordinates). along = "a": horizontal planks stacked
    up b; "b": upright boards side by side. holes: [(a_lo, a_hi, b_lo, b_hi)] openings (uprights only). Each board is a
    chamfered slab a millimetre shy of its neighbour, and no two are exactly the same width."""
    rng = np.random.RandomState(seed)
    objs = []
    if along == "a":
        n = max(1, int(round((b1 - b0) / pitch)))
        cuts = np.linspace(b0, b1, n + 1)
        cuts[1:-1] += rng.uniform(-0.006, 0.006, n - 1)
        for k in range(n):
            sl = odd[1] if (odd and odd[0] == k) else _board_slot(rng, slot, mix)     # planks replaced and not yet painted
            objs.append(_board_age(rs.plate(rs.rect(a0, cuts[k] + 0.0006, a1, cuts[k + 1] - 0.0006), thick + rng.uniform(-0.002, 0.004), sl, frame, at, chamfer=0.006, name=name, part=part or name,
                                            grid=0.26, cuts=None), rng))
    else:
        n = max(1, int(round((a1 - a0) / pitch)))
        cuts = np.linspace(a0, a1, n + 1)
        cuts[1:-1] += rng.uniform(-0.008, 0.008, n - 1)
        for k in range(n):
            lo, hi = cuts[k] + 0.0006, cuts[k + 1] - 0.0006
            sl = _board_slot(rng, slot, mix)
            th_k = thick + rng.uniform(-0.002, 0.004)
            st_k = rng.randint(1 << 30)
            spans = [(b0, b1)]
            for (ha0, ha1, hb0, hb1) in holes:
                if ha0 - 1e-6 < (lo + hi) / 2 < ha1 + 1e-6:
                    nxt = []
                    for (s0, s1) in spans:
                        if hb0 > s0 + 0.02:
                            nxt.append((s0, min(hb0, s1)))
                        if hb1 < s1 - 0.02:
                            nxt.append((max(hb1, s0), s1))
                    spans = nxt
            for (s0, s1) in spans:
                objs.append(_board_age(rs.plate(rs.rect(lo, s0, hi, s1), th_k, sl, frame, at, chamfer=0.006, name=name, part=part or name, grid=0.26), np.random.RandomState(st_k)))
    return rs.join(objs, name, part or name)


def strap(frame, at, a0, b0, a1, b1, slot=IR, proud=0.012, name="strap", part="ironwork", bolts=0, bolt_slot=IR):
    """A flat iron strap (a0, b0)-(a1, b1) on a wall, with a row of bolt heads. Horizontal straps sit 4 mm lower than
    upright ones, so where they cross nothing is coplanar."""
    if abs(a1 - a0) > abs(b1 - b0):
        proud = proud - 0.004
    o = [rs.plate(rs.rect(min(a0, a1), min(b0, b1), max(a0, a1), max(b0, b1)), proud + 0.004, slot, frame, at + (proud if frame[0] == "+" else -proud), chamfer=0.003, name=name, part=part, grid=0.0)]
    if bolts:
        A, B, N = (np.array(v, float) for v in rs.FRAMES[frame])
        horizontal = abs(a1 - a0) > abs(b1 - b0)
        pts = []
        for k in range(bolts):
            f = (k + 0.5) / bolts
            a, b = (a0 + (a1 - a0) * f, (b0 + b1) / 2) if horizontal else ((a0 + a1) / 2, b0 + (b1 - b0) * f)
            pts.append(tuple(A * a + B * b + np.abs(N) * (at + (proud if frame[0] == "+" else -proud))))
        o.append(rs.studs(pts, tuple(N), 0.012, 0.008, bolt_slot, name + "_bolts", part))
    return o


def underframe(brake_side=1):
    """Solebars, headstocks, floor, W-irons with axleboxes and springs, buffers, hooks, and a hand brake on one side."""
    o = []
    o += rs.both(rs.box(0.98, 1.10, YA + 0.02, YB - 0.02, S.SOLEBAR_Z0, S.SOLEBAR_Z0 + S.SOLEBAR_H + 0.02, NB, 0.008, "solebar", frame="+X"))
    o.append(rs.box(-X_BODY + 0.07, X_BODY - 0.07, YA + 0.07, YB - 0.07, S.SOLEBAR_Z0 + S.SOLEBAR_H - 0.02, S.FLOOR_Z, WD, 0.004, "floor"))
    o += rs.both(rs.box(1.06, X_BODY - 0.004, YA + 0.01, YB - 0.01, S.SOLEBAR_Z0 + S.SOLEBAR_H - 0.03, Z0 + 0.012, NB, 0.006, "curb_rail", frame="+X"))
    for sy in (-1, 1):
        fr = "-Y" if sy < 0 else "+Y"
        o.append(rs.plate(rs.rect(-1.20, S.BEAM_Z0, 1.20, Z0 + 0.012), S.BEAM_THICK, NB, fr, sy * BODY / 2, name="headstock", chamfer=0.006))
        for q in rs.buffer(sy * (L / 2 - S.BUFFER_CLEAR), sy, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sy * L / 2, sy, name="hook")
        # three-link coupling hanging from the hook
        yh = sy * (L / 2 - S.HOOK_REACH)
        for k, (dz, plane) in enumerate(((-0.17, "x"), (-0.36, "y"))):
            pts = []
            for t in np.linspace(0, 2 * math.pi, 14, endpoint=False):
                u, v = 0.045 * math.cos(t), 0.11 * math.sin(t)
                pts.append((u, yh, S.COUPLER_Z + dz + v) if plane == "x" else (0.0, yh + u, S.COUPLER_Z + dz + v))
            o.append(rs.tube(pts, 0.016, ST, 6, name="coupling_link", part="coupling", closed=True))
        o.append(rs.box(-0.94, 0.94, sy * AXLE_Y - 0.035, sy * AXLE_Y + 0.035, 0.90, 1.11, NB, 0.006, "cross_member", "cross_members"))
        for q in rs.axlebox(sy * AXLE_Y, R_W, 1.19, f"axlebox{0 if sy < 0 else 1}", NB, spring_len=0.92, hang_to=S.SOLEBAR_Z0 + 0.03):
            q["part"] = "running_gear"
            o += rs.both(q)
    o.append(rs.box(-0.07, 0.07, YA + 0.05, YB - 0.05, 0.92, 1.115, NB, 0.006, "centre_girder"))
    # hand brake on one side: V-hanger, cross shaft, lever with its guard, one block per wheel
    sx = brake_side
    o.append(rs.plate([(-0.26, 1.10, 0.0), (0.0, 0.50, 0.03), (0.26, 1.10, 0.0), (0.19, 1.10, 0.0), (0.0, 0.66, 0.02), (-0.19, 1.10, 0.0)], 0.016, NB, "+X" if sx > 0 else "-X", sx * 1.12, name="v_hanger", part="brake_gear",
                      chamfer=0.003, grid=0.0))
    o.append(rs.tube([(sx * 0.2, 0.0, 0.57), (sx * 1.16, 0.0, 0.57)], 0.024, NB, 8, name="brake_shaft", part="brake_gear"))
    o.append(rs.bar([(sx * 1.165, 0.0, 0.57), (sx * 1.165, 1.2, 0.80), (sx * 1.165, 2.05, 0.93), (sx * 1.165, 2.32, 0.93)], 0.014, 0.045, NB, 0.003, "brake_lever", "brake_gear", up=(1, 0, 0), fillet=0.2))
    o.append(rs.plate(rs.rect(2.00, 0.62, 2.07, 1.02), 0.012, NB, "+X" if sx > 0 else "-X", sx * 1.145, name="lever_guard", part="brake_gear", chamfer=0.003, grid=0.0))
    for yy in (-AXLE_Y, AXLE_Y):
        d = 1 if yy < 0 else -1      # the blocks bear on the inner side of each wheel
        a0, a1 = (-20, 20) if d > 0 else (160, 200)
        blk = rs.plate(rs.arc(yy, R_W, R_W + 0.008, a1, a0, 6) + rs.arc(yy, R_W, R_W + 0.075, a0, a1, 6), 0.09, NB, "+X" if sx > 0 else "-X", sx * 0.80, name="brake_block", part="brake_gear", chamfer=0.006, grid=0.0)
        o.append(blk)
        o.append(rs.tube([(sx * 0.75, yy + d * (R_W + 0.04), R_W), (sx * 0.75, d * 0.10, 0.57)], 0.018, NB, 6, name="push_rod", part="brake_gear"))
        o.append(rs.bar([(sx * 0.75, yy + d * (R_W + 0.045), R_W + 0.02), (sx * 0.75, yy + d * (R_W + 0.03), 0.93)], 0.03, 0.045, NB, 0.003, "block_hanger", "brake_gear", up=(1, 0, 0)))
    return o


def chalk(x, y, z, seed=1, size=0.26):
    """A goods checker's chalk marks on the planks: a tick, a ring with a stroke through it, a wavy line. No letters, no
    figures. Thin pale strips lying on the boards (slot m_paint_scale: it weathers with what it is drawn on)."""
    r = np.random.RandomState(seed)
    o = []

    def stroke(pts):
        path = [(x, y + u * size + r.uniform(-0.004, 0.004), z + v * size + r.uniform(-0.004, 0.004)) for u, v in pts]
        o.append(rs.bar(path, 0.013 + r.uniform(0, 0.006), 0.003, "m_paint_scale", 0.0005, "chalk", "chalk", up=(1, 0, 0)))

    stroke([(0.0, 0.55), (0.16, 0.30), (0.52, 0.95)])                                                    # a tick
    c = [(1.25 + 0.30 * math.cos(t), 0.55 + 0.33 * math.sin(t)) for t in np.linspace(0.3, 6.6, 15)]      # a ring, not quite closed
    stroke(c)
    stroke([(0.95, 0.20), (1.55, 0.92)])                                                                   # struck through
    stroke([(2.0 + 0.11 * i, 0.38 + 0.10 * math.sin(i * 1.9)) for i in range(8)])                          # a wavy line
    return rs.join(o, "chalk", "chalk")


# The private owners' coal wagons (1860-1940): one body, painted and lettered per owner. wagon_coal_a is the type the
# simulation knows; the others are body variants of it (sidecar "body_variants"), picked per wagon by the engine.
# (paint slot, 2d job, layers of the mask in order from the plank outwards with their slots, lettering box (y0, y1, z0, z1)
# relative to the side, replaced-plank mix)
OWNERS = {
    "wagon_coal_a": ("m_paint_po_red", "po_ashcombe", (("red", "m_paint_po_shade_black"), ("white", "m_paint_po_letter")), (0.16, 0.16, 0.10, 0.07), (0.10, 0.05)),
    "wagon_coal_a_v2": ("m_paint_po_black", "po_pellow", (("red", "m_paint_po_shade_red"), ("white", "m_paint_po_letter")), (0.16, 0.16, 0.08, 0.06), (0.08, 0.04)),
    "wagon_coal_a_v3": ("m_paint_po_ochre", "po_brennock", (("red", "m_paint_po_shade_red"), ("white", "m_paint_po_letter_dark")), (0.16, 0.16, 0.10, 0.07), (0.10, 0.05)),
    "wagon_coal_a_v4": ("m_paint_goods_grey", "hmr_initials", (("red", "m_paint_po_shade_black"), ("white", "m_paint_po_letter")), (0.40, 0.40, 0.20, 0.14), (0.14, 0.06)),
    "wagon_coal_a_v5": ("m_paint_po_green", "po_hollowbrook_coop", (("red", "m_paint_po_shade_black"), ("white", "m_paint_po_letter")), (0.16, 0.16, 0.08, 0.06), (0.08, 0.04)),
    "wagon_coal_a_v6": ("m_paint_goods_grey", "po_kemble", (("red", "m_paint_po_shade_red"), ("white", "m_paint_po_letter_dark")), (0.16, 0.16, 0.10, 0.07), (0.10, 0.05)),
}


def lettering(owner, z1):
    """the lettering traced from 2d's mask onto both sides of the planks (the straps and corner plates lie over it,
    as they did over the painted letters)."""
    slot, job, layers, (m0, m1, b0, b1), _ = OWNERS[owner]
    crop = (0.0, 0.0, 1.0, 0.55) if job == "hmr_initials" else None      # the sheet's first (large) item
    m = LV.mask(job, cols=300, crop=crop)
    return LV.side_decal(m, [k for k, _ in layers], X_BODY, YA + m0, YB - m1, Z0 + b0, z1 - b1, dict(layers), name="lettering")


def body_coal(seed=2, owner="wagon_coal_a"):
    o = []
    planks, h = 5, 0.90
    z1 = Z0 + h
    paint, mix = OWNERS[owner][0], OWNERS[owner][4]
    side = boards("+X", X_BODY, YA, YB, Z0, z1, h / planks, "a", paint, 0.065, name="side_planks", seed=seed, mix=mix)
    o += rs.both(side)
    for sy, fr in ((-1, "-Y"), (1, "+Y")):
        o.append(boards(fr, sy * BODY / 2, -X_BODY + 0.05, X_BODY - 0.05, Z0, z1, h / planks, "a", paint, 0.065, name="end_planks", seed=seed + 3 + sy, mix=mix))
        for x in (-0.55, 0.55):   # end stanchions
            o += strap(fr, sy * BODY / 2, x - 0.045, Z0 - 0.25, x + 0.045, z1 + 0.02, proud=0.05, name="end_stanchion", bolts=5)
        o += strap(fr, sy * BODY / 2, -X_BODY, z1 - 0.07, X_BODY, z1 + 0.012, proud=0.012, name="end_capping", bolts=0)
    iron = []
    for y0 in (YA, YB - 0.11):   # corner plates
        iron += strap("+X", X_BODY, y0, Z0, y0 + 0.11, z1, name="corner_plate", bolts=5)
    for yh in (-0.66, 0.66):     # the side door's strap hinges, and the diagonals that carry the load to the corners
        iron += strap("+X", X_BODY, yh - 0.035, Z0 - 0.06, yh + 0.035, z1, name="door_strap", bolts=5)
        d = 1 if yh > 0 else -1
        iron.append(rs.bar([(X_BODY + 0.012, yh + d * 0.10, z1 - 0.05), (X_BODY + 0.012, d * (BODY / 2 - 0.16), Z0 + 0.05)], 0.012, 0.06, IR, 0.003, "diagonal", "ironwork", up=(1, 0, 0)))
    iron += strap("+X", X_BODY, YA, z1 - 0.012, YB, z1 + 0.012, proud=0.014, name="side_capping", bolts=0)
    iron.append(rs.box(X_BODY + 0.005, X_BODY + 0.05, -0.10, 0.10, Z0 + 0.36, Z0 + 0.44, IR, 0.006, "door_banger", "ironwork", frame="+X"))
    for q in iron:
        o += rs.both(q)
    load = fit.coal_load(-X_BODY + 0.067, X_BODY - 0.067, YA + 0.067, YB - 0.067, z1 - 0.18, 0.40, seed, "coal", edge_drop=0.12)
    o += lettering(owner, z1)
    for sx in (-1, 1):       # lumps left on the capping and the curb rail after loading
        o.append(fit.spill(sx * (X_BODY - 0.05), sx * (X_BODY + 0.005), YA + 0.2, YB - 0.2, z1 + 0.012, 16, seed=seed + 2 + sx, size=(0.012, 0.04), name="capping_coal", part="spilt_coal"))
        o.append(fit.spill(sx * (X_BODY - 0.10), sx * (X_BODY - 0.01), YA + 0.2, YB - 0.2, Z0 + 0.012, 9, seed=seed + 5 + sx, size=(0.01, 0.03), name="curb_coal", part="spilt_coal"))
    # the story: rust weeping down the planks beside every strap, coal dust over the top planks, a checker's chalk marks
    sides = [q for q in o if q.name.startswith("side_planks")]
    for k, sd in enumerate(sides):
        sg = 1 if k % 2 == 0 else -1
        for yh in (-0.66, 0.66, YA + 0.055, YB - 0.055):
            fit.refine(sd, (-2, yh - 0.13, 0), (2, yh + 0.13, 4), 0.018, axes=(1,))
            for dy in (-0.05, 0.05):
                story.mark(sd, story.run_down_flat(yh + dy, z1 - 0.02, 0.85, 0.022, 0.03, seed=k * 7 + int(yh * 10) + int(dy * 100), strength=0.9, sign=sg), (0.50, 0.30, 0.17))
        story.mark(sd, story.wash(z1, Z0 + 0.25, "soot", 1.3, seed=k + 2, strength=0.8, sign=sg), (0.22, 0.22, 0.23))
    o += rs.both(chalk(X_BODY + 0.0038, -1.75, Z0 + 0.42, seed + 11))
    return o, {"load": (0, 0, z1 + 0.2)}, [load]


def body_mineral(seed=8):
    """The steel mineral wagon of 1925-1985: a riveted (later welded) steel box, a side door each side with its strap
    hinges and a top flap above it, an end door hinged at the top, grey, rust where the paint has gone. The most common
    wagon of the middle decades; its coal is a cargo part like the five-plank wagon's."""
    o = []
    h = 1.02
    z1 = Z0 + h
    t = 0.008
    GRY = "m_paint_goods_grey"
    door = (-0.72, 0.72)
    # the sides: plates either side of the door, the door itself standing 6 mm proud, the top flap over it
    for (a0, a1, nm) in ((YA, door[0] - 0.01, "side_plate"), (door[1] + 0.01, YB, "side_plate")):
        sp = rs.plate(rs.rect(a0, Z0, a1, z1), t, GRY, "+X", X_BODY, name=nm, part="sides", chamfer=0.002, grid=0.26)
        fit.wave_plate(sp, 0, 0.004, seed=(seed + int(a0 * 10)) % 2 ** 31)      # the plates bulge where the loads have hit them
        o += rs.both(sp)
    dr = rs.plate(rs.rect(door[0], Z0 + 0.02, door[1], z1 - 0.30), 0.012, GRY, "+X", X_BODY + 0.010, name="side_door", part="doors", chamfer=0.003, grid=0.26)
    fit.dent(dr, (X_BODY + 0.01, 0.25, Z0 + 0.45), 0.22, -0.018, (1, 0, 0))
    o += rs.both(dr)
    o += rs.both(rs.plate(rs.rect(door[0], z1 - 0.28, door[1], z1), 0.012, GRY, "+X", X_BODY + 0.010, name="top_flap", part="doors", chamfer=0.003, grid=0.26))
    iron = []
    for zz in (Z0 + 0.20, z1 - 0.48):      # the door's strap hinges, from the hinge side (the bottom) up
        iron += strap("+X", X_BODY + 0.022, door[0] + 0.04, zz - 0.035, door[1] - 0.04, zz + 0.035, slot=IR, proud=0.010, name="door_strap", bolts=6)
    iron.append(rs.box(X_BODY + 0.02, X_BODY + 0.07, -0.08, 0.08, z1 - 0.40, z1 - 0.32, IR, 0.006, "door_catch", "ironwork", frame="+X"))
    for yy in (YA + 0.05, door[0] - 0.06, door[1] + 0.06, YB - 0.05):      # vertical stanchions (angle iron) and rivet rows
        iron += strap("+X", X_BODY, yy - 0.04, Z0 - 0.02, yy + 0.04, z1 + 0.01, slot=GRY, proud=0.045, name="stanchion", bolts=0)
        iron.append(fit.rivets(fit.row((X_BODY + 0.046, yy, Z0 + 0.06), (X_BODY + 0.046, yy, z1 - 0.04), 0.085), (1, 0, 0), 0.008, GRY, "stanchion_rivets", "ironwork"))
    iron += strap("+X", X_BODY, YA, z1 - 0.03, YB, z1 + 0.012, slot=GRY, proud=0.03, name="top_rail", bolts=0)
    iron.append(fit.rivets(fit.row((X_BODY + 0.009, YA + 0.15, Z0 + 0.04), (X_BODY + 0.009, YB - 0.15, Z0 + 0.04), 0.09), (1, 0, 0), 0.0075, GRY, "bottom_rivets", "ironwork"))
    for q in iron:
        o += rs.both(q)
    # the ends: plates, one with a top-hinged end door
    for sy, fr in ((-1, "-Y"), (1, "+Y")):
        o.append(rs.plate(rs.rect(-X_BODY, Z0, X_BODY, z1), t, GRY, fr, sy * BODY / 2, name="end_plate", part="ends", chamfer=0.002, grid=0.26))
        for x in (-0.55, 0.55):
            o += strap(fr, sy * BODY / 2, x - 0.04, Z0 - 0.25, x + 0.04, z1 + 0.01, slot=GRY, proud=0.045, name="end_stanchion", bolts=0)
        if sy > 0:
            o.append(rs.plate(rs.rect(-0.80, Z0 + 0.10, 0.80, z1 - 0.06), 0.012, GRY, fr, sy * (BODY / 2 + 0.010), name="end_door", part="ends", chamfer=0.003, grid=0.0))
            o.append(rs.tube([(-0.85, sy * (BODY / 2 + 0.03), z1 - 0.03), (0.85, sy * (BODY / 2 + 0.03), z1 - 0.03)], 0.022, IR, 8, name="end_door_hinge", part="ends"))
    load = fit.coal_load(-X_BODY + 0.02, X_BODY - 0.02, YA + 0.02, YB - 0.02, z1 - 0.20, 0.38, seed, "coal", edge_drop=0.10)
    # the story: rust where the paint has flaked, worst round the door and along the bottom; coal dust over the top
    for q in o:
        if q.get("part") in ("sides", "doors"):
            story.mark(q, lambda P, N: np.clip(0.2 + 0.9 * story.sample("grunge_blotch", P[:, 1] / 1.4, P[:, 2] / 1.4) * (1.2 - (P[:, 2] - Z0) / h), 0, 1), (0.55, 0.36, 0.24))
            story.mark(q, story.wash(z1, Z0 + 0.3, "soot", 1.3, seed=seed + 1, strength=0.6), (0.30, 0.30, 0.31))
    o += rs.both(chalk(X_BODY + 0.028, -2.0, Z0 + 0.40, seed + 7, size=0.2))
    return o, {"load": (0, 0, z1 + 0.2)}, [load]


def _roof(o, z_cant, rise=0.36, a=1.25, ribs=(-1.6, 0.0, 1.6), over=0.07):
    def outline(proud=0.0, band=None):
        top = [((a + proud) * math.cos(math.radians(t)), z_cant + (rise + proud) * math.sin(math.radians(t))) for t in np.linspace(0, 180, 31)]
        if band:
            inner = [((a - band) * math.cos(math.radians(t)), z_cant + (rise - band) * math.sin(math.radians(t))) for t in np.linspace(180, 0, 31)]
            return [(top[0][0], top[0][1], 0.0)] + top[1:-1] + [(top[-1][0], top[-1][1], 0.0), (inner[0][0], inner[0][1], 0.0)] + inner[1:-1] + [(inner[-1][0], inner[-1][1], 0.0)]
        return [(a + proud, z_cant - 0.03, 0.012)] + top + [(-(a + proud), z_cant - 0.03, 0.012)]
    o.append(rs.plate(outline(), BODY + 2 * over, "m_roof", "-Y", YA - over, name="roof", chamfer=0.006, cuts=list(np.arange(0.5, BODY + 2 * over, 0.5))))
    for yr in list(ribs) + [YA - over + 0.03, YB + over - 0.03]:
        o.append(rs.plate(outline(0.010, 0.03), 0.04, "m_roof", "-Y", yr - 0.02, name="roof_rib", part="roof_ribs", chamfer=0.003, grid=0.0))
    return lambda x: z_cant + rise * math.sqrt(max(0.0, 1 - (x / a) ** 2))


def gable(o, fr, at, z_cant, rise=0.36, a=1.25, slot=GR):
    """The arched top of an end wall, under the roof."""
    xg = X_BODY - 0.05
    arc = [((a - 0.03) * math.cos(math.radians(t)), z_cant + (rise - 0.03) * math.sin(math.radians(t))) for t in np.linspace(0, 180, 25)]
    arc = [q for q in arc if abs(q[0]) < xg - 0.01]
    zc = z_cant + (rise - 0.03) * math.sqrt(max(0.0, 1 - (xg / (a - 0.03)) ** 2))
    o.append(rs.plate([(-xg, z_cant - 0.045, 0.0), (xg, z_cant - 0.045, 0.0), (xg, zc, 0.0)] + arc + [(-xg, zc, 0.0)], 0.05, slot, fr, at, name="gable", chamfer=0.004, grid=0.0))


def grime(z_roof=2.9, roof=0.18, low=0.16):
    """The wagons' airbrush pass: soot along the middle of a roof, and road dust darkening the bottom of the body."""
    roof_fn = kit.soot_roof(z_roof, amount=roof)

    def fn(P, N):
        dust = low * np.clip((Z0 + 0.55 - P[:, 2]) / 0.55, 0.0, 1.0) * (np.abs(N[:, 2]) < 0.5) * (P[:, 2] > Z0 - 0.05)
        return roof_fn(P, N) + dust
    return fn


def sheet(o, z_cant, y0, y1, rise=0.36, a=1.25, seed=3):
    """A wagon sheet roped over a van's roof: tarred canvas lying on the roof and hanging down both sides, never flat, its
    lower edge uneven, held by ropes to the solebar."""
    xr = X_BODY + 0.115
    zl = z_cant - 0.50
    p, th = 0.035, 0.012
    top = [((a + p) * math.cos(math.radians(t)), z_cant + (rise + p) * math.sin(math.radians(t))) for t in np.linspace(0, 180, 31)]
    inner = [((a + p - th) * math.cos(math.radians(t)), z_cant + (rise + p - th) * math.sin(math.radians(t))) for t in np.linspace(180, 0, 31)]
    drop = [zl + (z_cant - 0.02 - zl) * f for f in (0.0, 0.2, 0.4, 0.6, 0.8)]
    out = [(xr, z) for z in drop] + top + [(-xr, z) for z in reversed(drop)] + [(-xr + th, z) for z in drop] + inner + [(xr - th, z) for z in reversed(drop)]
    sh = rs.plate(out, y1 - y0, "m_paint_black_matt", "-Y", y0, name="wagon_sheet", chamfer=0.0, cuts=list(np.arange(0.07, y1 - y0 - 0.02, 0.07)), grid=0.0)
    v = shapes.verts_of(sh).astype(np.float64)
    f1 = fit.field(v, seed=seed, lam=(0.22, 0.7))
    hang = np.clip((z_cant + 0.05 - v[:, 2]) / 0.5, 0.0, 1.0)          # the skirt moves more than what lies on the roof
    v[:, 0] += np.sign(v[:, 0]) * (0.006 + 0.022 * hang) * (f1 + 0.4) * (np.abs(v[:, 0]) > 0.6)
    v[:, 2] += 0.007 * (f1 + 0.6) * (1.0 - hang)
    Q = np.stack([np.sign(v[:, 0]) * 3.0, v[:, 1], np.zeros(len(v))], 1)
    low = v[:, 2] < zl + 0.02
    v[low, 2] += 0.055 * fit.field(Q, seed + 1, lam=(0.5, 1.4))[low]
    shapes.set_verts(sh, v.astype(np.float32))
    o.append(sh)
    for sx in (-1, 1):
        for k, yk in enumerate(np.linspace(y0 + 0.25, y1 - 0.25, 4)):
            o.append(rs.tube([(sx * (xr - 0.004), yk, zl + 0.03), (sx * 1.13, yk + 0.06 * (k % 2 * 2 - 1), S.SOLEBAR_Z0 + 0.20)], 0.007, WD, 6, name="sheet_rope", part="wagon_sheet"))
            o.append(rs.box(sx * 1.10 - 0.02, sx * 1.10 + 0.035, yk + 0.06 * (k % 2 * 2 - 1) - 0.03, yk + 0.06 * (k % 2 * 2 - 1) + 0.03, S.SOLEBAR_Z0 + 0.17, S.SOLEBAR_Z0 + 0.21, NB, 0.004, "sheet_cleat", "wagon_sheet"))


def body_van(seed=4):
    o = []
    z1 = Z0 + 1.86
    door = (-0.78, 0.78)
    side = boards("+X", X_BODY, YA, YB, Z0, z1, 0.166, "b", GR, 0.055, name="side_boards", seed=seed)
    o += rs.both(side)
    fr_ = []
    for (a0, b0, a1, b1, nb) in ((YA, Z0, YA + 0.10, z1, 6), (YB - 0.10, Z0, YB, z1, 6), (YA, Z0, YB, Z0 + 0.09, 0), (YA, z1 - 0.10, YB, z1, 0), (door[0] - 0.14, Z0, door[0] - 0.05, z1, 6), (door[1] + 0.05, Z0, door[1] + 0.14, z1, 6)):
        fr_ += strap("+X", X_BODY, a0, b0, a1, b1, slot=GR, proud=0.03, name="framing", part="framing", bolts=nb)
    for d in (-1, 1):   # diagonal braces in the end panels
        fr_.append(rs.bar([(X_BODY + 0.016, d * (BODY / 2 - 0.12), Z0 + 0.10), (X_BODY + 0.016, d * (door[1] + 0.16), z1 - 0.12)], 0.026, 0.085, GR, 0.004, "brace", "framing", up=(1, 0, 0)))
    # the sliding door: its own boards, hung from a rail on two rollers
    xd = X_BODY + 0.034
    fr_.append(boards("+X", xd + 0.03, door[0], door[1], Z0 + 0.03, z1 - 0.20, 0.156, "b", GR, 0.03, name="door_boards", part="door", seed=seed + 9))
    for (a0, b0, a1, b1) in ((door[0], Z0 + 0.03, door[1], Z0 + 0.12), (door[0], z1 - 0.29, door[1], z1 - 0.20), (door[0], Z0 + 0.03, door[0] + 0.09, z1 - 0.20), (door[1] - 0.09, Z0 + 0.03, door[1], z1 - 0.20)):
        fr_ += strap("+X", xd + 0.03, a0, b0, a1, b1, slot=GR, proud=0.022, name="door_frame", part="door", bolts=0)
    fr_.append(rs.bar([(xd + 0.046, door[0] + 0.11, Z0 + 0.14), (xd + 0.046, door[1] - 0.11, z1 - 0.31)], 0.02, 0.08, GR, 0.004, "door_brace", "door", up=(1, 0, 0)))
    fr_.append(rs.bar([(xd + 0.02, door[0] - 0.75, z1 - 0.12), (xd + 0.02, door[1] + 0.05, z1 - 0.12)], 0.022, 0.05, IR, 0.004, "door_rail", "door", up=(1, 0, 0)))
    for yy in (door[0] + 0.25, door[1] - 0.25):
        fr_.append(rs.box(xd + 0.0, xd + 0.06, yy - 0.05, yy + 0.05, z1 - 0.27, z1 - 0.07, IR, 0.006, "door_roller", "door", frame="+X"))
    for yy in (door[0] - 0.70, door[0] - 0.10, door[1] - 0.05):   # the rail's brackets
        fr_.append(rs.box(X_BODY - 0.01, xd + 0.03, yy - 0.03, yy + 0.03, z1 - 0.16, z1 - 0.08, IR, 0.004, "rail_bracket", "door", frame="+X"))
    fr_.append(rs.tube([(xd + 0.02, door[1] - 0.20, Z0 + 0.80), (xd + 0.10, door[1] - 0.20, Z0 + 0.80), (xd + 0.10, door[1] - 0.20, Z0 + 1.05), (xd + 0.02, door[1] - 0.20, Z0 + 1.05)], 0.012, ST, 6, fillet=0.03, name="door_handle",
                       part="door"))
    fr_.append(rs.bar([(xd + 0.015, door[0] - 0.75, Z0 + 0.0), (xd + 0.015, door[1] + 0.05, Z0 + 0.0)], 0.03, 0.04, IR, 0.004, "door_guide", "door", up=(1, 0, 0)))
    for q in fr_:
        o += rs.both(q)
    for sy, fr in ((-1, "-Y"), (1, "+Y")):
        o.append(boards(fr, sy * BODY / 2, -X_BODY + 0.045, X_BODY - 0.045, Z0, z1 - 0.02, 0.166, "b", GR, 0.055, name="end_boards", seed=seed + 5 + sy))
        gable(o, fr, sy * BODY / 2, z1 - 0.01)
        for x in (-0.45, 0.45):
            o += strap(fr, sy * BODY / 2, x - 0.045, Z0 - 0.25, x + 0.045, z1 + 0.18, slot=GR, proud=0.05, name="end_stanchion", part="framing", bolts=6)
        o += strap(fr, sy * BODY / 2, -X_BODY, Z0, X_BODY, Z0 + 0.09, slot=GR, proud=0.03, name="end_rail", part="framing")
        o.append(rs.plate([(-0.20, z1 - 0.12, 0.0), (0.20, z1 - 0.12, 0.0), (0.20, z1 + 0.04, 0.0), (-0.20, z1 + 0.04, 0.0)], 0.07, IR, fr, sy * (BODY / 2 + 0.06), name="end_vent", part="vents", chamfer=0.012, grid=0.0))
    _roof(o, z1 - 0.01)
    o.append(rs.box(-X_BODY + 0.06, X_BODY - 0.06, YA + 0.06, YB - 0.06, z1 - 0.06, z1 - 0.02, "nosnow_interior", 0.0, "ceiling"))
    sheet(o, z1 - 0.01, -2.05, 1.55, seed=seed)       # her roof leaks: a wagon sheet is roped over it
    o += rs.both(chalk(X_BODY + 0.0006, -2.25, Z0 + 0.72, seed + 13, size=0.2))
    return o, {"door_left": (-X_BODY, 0, Z0 + 0.9), "door_right": (X_BODY, 0, Z0 + 0.9)}


def body_brake(seed=6):
    o = []
    z1 = Z0 + 1.92
    yv = 0.95                                   # the cabin ends here; the verandah is beyond, at the +Y end
    win = [(-1.75, -1.25, Z0 + 1.02, Z0 + 1.56), (-0.35, 0.15, Z0 + 1.02, Z0 + 1.56)]
    side = boards("+X", X_BODY, YA, yv, Z0, z1, 0.166, "b", GR, 0.055, holes=win, name="side_boards", seed=seed)
    ver = boards("+X", X_BODY, yv, YB, Z0, Z0 + 1.02, 0.166, "b", GR, 0.055, name="verandah_boards", seed=seed + 1)
    fr_ = [side, ver]
    for (a0, b0, a1, b1, nb) in ((YA, Z0, YA + 0.10, z1, 6), (yv - 0.10, Z0, yv, z1, 6), (YB - 0.10, Z0, YB, z1, 6), (YA, Z0, YB, Z0 + 0.09, 0), (YA, z1 - 0.10, YB, z1, 0), (yv, Z0 + 0.96, YB, Z0 + 1.05, 0)):
        fr_ += strap("+X", X_BODY, a0, b0, a1, b1, slot=GR, proud=0.03, name="framing", part="framing", bolts=nb)
    for (a0, a1, b0, b1) in win:
        f = 0.035
        for (p0, q0, p1, q1) in ((a0 - f, b1, a1 + f, b1 + f), (a0 - f, b0 - f, a1 + f, b0), (a0 - f, b0, a0, b1), (a1, b0, a1 + f, b1)):
            fr_ += strap("+X", X_BODY, p0, q0, p1, q1, slot=GR, proud=0.018, name="window_frame", part="framing")
        fr_.append(rs.box(X_BODY - 0.04, X_BODY - 0.032, a0 - 0.01, a1 + 0.01, b0 - 0.01, b1 + 0.01, "glass_window", 0.0, "glass", "glass", frame="+X"))
    # footboards the whole length, on brackets, and handrails by the verandah
    fr_.append(rs.box(1.19, 1.345, YA + 0.12, YB - 0.12, Z0 - 0.50, Z0 - 0.465, WD, 0.006, "footboard", "footboards"))
    for yy in np.linspace(YA + 0.4, YB - 0.4, 5):
        fr_.append(rs.bar([(1.08, yy, S.SOLEBAR_Z0 + 0.06), (1.26, yy, S.SOLEBAR_Z0 + 0.06), (1.26, yy, Z0 - 0.49)], 0.04, 0.016, NB, 0.003, "footboard_bracket", "footboards", up=(0, 1, 0), fillet=0.03))
    for yy in (yv - 0.05, YB - 0.05):
        fr_.append(rs.tube([(X_BODY - 0.01, yy, Z0 + 1.10), (X_BODY + 0.05, yy, Z0 + 1.10), (X_BODY + 0.05, yy, z1 - 0.16), (X_BODY - 0.01, yy, z1 - 0.16)], 0.014, ST, 8, fillet=0.03, name="verandah_handrail",
                           part="handrails"))
    # side lamp on a bracket at the verandah end
    fr_.append(rs.box(X_BODY + 0.0, X_BODY + 0.15, YB - 0.21, YB - 0.07, Z0 + 1.30, Z0 + 1.50, K, 0.012, "side_lamp", "lamps", frame="+X"))
    fr_.append(rs.revolve([(0, -0.012), (0.045, -0.012), (0.048, 0.0), (0.045, 0.012), (0, 0.012)], "Y", (X_BODY + 0.085, YB - 0.07, Z0 + 1.40), 12, "emit_tail", "side_lamp_lens", "lamps"))
    for q in fr_:
        o += rs.both(q)
    # ends: the solid cabin end, the cabin wall on the verandah with a door and a window, the verandah end with its rail
    o.append(boards("-Y", YA, -X_BODY + 0.045, X_BODY - 0.045, Z0, z1 - 0.02, 0.166, "b", GR, 0.055, name="end_boards", seed=seed + 2))
    gable(o, "-Y", YA, z1 - 0.01)
    gable(o, "+Y", yv, z1 - 0.01)
    for x in (-0.45, 0.45):
        o += strap("-Y", YA, x - 0.045, Z0 - 0.25, x + 0.045, z1 + 0.18, slot=GR, proud=0.05, name="end_stanchion", part="framing", bolts=6)
    inner = [(-0.95, -0.55, Z0 + 1.02, Z0 + 1.56), (0.10, 0.76, Z0 + 0.0, Z0 + 1.80)]
    o.append(boards("+Y", yv, -X_BODY + 0.045, X_BODY - 0.045, Z0, z1 - 0.02, 0.166, "b", GR, 0.055, holes=inner, name="cabin_wall", seed=seed + 3))
    o.append(rs.box(-0.96, -0.54, yv - 0.04, yv - 0.032, Z0 + 1.01, Z0 + 1.57, "glass_window", 0.0, "glass", "glass", frame="+Y"))
    o.append(rs.box(0.10, 0.76, yv - 0.05, yv - 0.02, Z0, Z0 + 1.80, "nosnow_interior", 0.004, "cabin_door", frame="+Y"))
    o.append(rs.revolve([(0, 0), (0.022, 0), (0.022, 0.012), (0.012, 0.02), (0.012, 0.05), (0, 0.05)], "Y", (0.66, yv - 0.02, Z0 + 0.95), 10, "m_brass", "cabin_door_handle"))
    o.append(boards("+Y", YB, -X_BODY + 0.045, X_BODY - 0.045, Z0, Z0 + 1.02, 0.166, "b", GR, 0.055, name="verandah_end", seed=seed + 4))
    o += strap("+Y", YB, -X_BODY, Z0 + 0.96, X_BODY, Z0 + 1.05, slot=GR, proud=0.03, name="verandah_rail", part="framing")
    for x in (-X_BODY + 0.06, X_BODY - 0.06):   # corner posts carrying the roof over the verandah
        o.append(rs.box(x - 0.045, x + 0.045, YB - 0.09, YB, Z0 + 1.0, z1, GR, 0.008, "verandah_post", "framing"))
    o.append(rs.box(-X_BODY + 0.02, X_BODY - 0.02, yv, YB - 0.02, S.FLOOR_Z - 0.005, S.FLOOR_Z + 0.02, WD, 0.004, "verandah_floor"))
    # the brake standard on the verandah
    o.append(rs.revolve([(0, S.FLOOR_Z), (0.07, S.FLOOR_Z), (0.07, S.FLOOR_Z + 0.04), (0.03, S.FLOOR_Z + 0.06), (0.03, S.FLOOR_Z + 0.98), (0, S.FLOOR_Z + 0.98)], "Z", (-0.55, yv + 0.75, 0), 10, ST, "brake_standard"))
    o.append(rs.revolve([(0.15, -0.012), (0.18, -0.012), (0.18, 0.012), (0.15, 0.012), (0.15, -0.012)], "Z", (-0.55, yv + 0.75, S.FLOOR_Z + 0.98), 16, ST, "brake_wheel", "brake_standard"))
    o.append(rs.box(-0.57, -0.53, yv + 0.58, yv + 0.92, S.FLOOR_Z + 0.97, S.FLOOR_Z + 0.99, ST, 0.0, "brake_wheel_spoke", "brake_standard"))
    roof_z = _roof(o, z1 - 0.01, ribs=(-1.5, yv))
    o.append(rs.box(-X_BODY + 0.06, X_BODY - 0.06, YA + 0.06, yv - 0.06, z1 - 0.06, z1 - 0.02, "nosnow_interior", 0.0, "ceiling"))
    o.append(rs.box(-X_BODY + 0.06, X_BODY - 0.06, YA + 0.06, yv - 0.06, S.FLOOR_Z - 0.005, S.FLOOR_Z + 0.01, "nosnow_interior", 0.0, "cabin_floor"))
    # stove chimney
    xs, ys = 0.55, -1.0
    zr = roof_z(xs)
    o.append(rs.revolve([(0, zr - 0.05), (0.10, zr - 0.05), (0.095, zr + 0.02), (0.06, zr + 0.04), (0.055, zr + 0.36), (0.075, zr + 0.37), (0.10, zr + 0.40), (0.10, zr + 0.42), (0.04, zr + 0.46), (0, zr + 0.465)], "Z",
                        (xs, ys, 0), 14, K, "stove_chimney"))
    return o, {"chimney_a": (xs, ys, zr + 0.47), "light_rear_left": (-(X_BODY + 0.085), YB - 0.05, Z0 + 1.40), "light_rear_right": (X_BODY + 0.085, YB - 0.05, Z0 + 1.40), "verandah": (0, yv + 0.7, S.FLOOR_Z)}


BODIES = {"wagon_coal_a": body_coal, "wagon_coal_a_v2": body_coal, "wagon_coal_a_v3": body_coal, "wagon_coal_a_v4": body_coal, "wagon_coal_a_v5": body_coal, "wagon_coal_a_v6": body_coal, "wagon_van_a": body_van, "wagon_brake_a": body_brake,
          "wagon_mineral_1930_a": body_mineral}
COAL_VARIANTS = ["wagon_coal_a", "wagon_coal_a_v2", "wagon_coal_a_v3", "wagon_coal_a_v4", "wagon_coal_a_v5", "wagon_coal_a_v6"]
for _v in COAL_VARIANTS[1:]:
    AGE[_v] = AGE["wagon_coal_a"] + {"wagon_coal_a_v2": -0.1, "wagon_coal_a_v3": 0.05, "wagon_coal_a_v4": -0.05, "wagon_coal_a_v5": -0.15, "wagon_coal_a_v6": 0.08}[_v]
NOTES = {
    "wagon_coal_a": ("Five-plank open wagon, a private owner's (Ashcombe Colliery, red oxide, white letters shaded black). Its coal is the cargo "
                     "part wagon_coal_a_load (origin at the floor, shown when loaded). Body variants: wagon_coal_a_v2 (T. Pellow & Sons, black), "
                     "_v3 (Brennock Lime & Stone, ochre), _v4 (the railway's own, lead grey, H & M R): same dimensions, parts and anchors; pick one per wagon. "),
    "wagon_coal_a_v2": "Body variant of wagon_coal_a (T. Pellow & Sons, coal and coke merchants: black, white letters shaded red). ",
    "wagon_coal_a_v3": "Body variant of wagon_coal_a (Brennock Lime & Stone: ochre, black letters shaded red). ",
    "wagon_coal_a_v4": "Body variant of wagon_coal_a (the railway's own: lead grey, H & M R in white shaded black). ",
    "wagon_coal_a_v5": "Body variant of wagon_coal_a (Hollowbrook Co-operative Society, coal department: dark green, white letters). ",
    "wagon_coal_a_v6": "Body variant of wagon_coal_a (R. Kemble, coal, coke, bricks, lime: grey, black letters shaded red). ",
    "wagon_mineral_1930_a": ("Steel mineral wagon, 1925-1985: grey steel body, side and end doors. Its coal is the cargo part wagon_mineral_1930_a_load (origin at the floor, "
                             "shown when loaded). "),
    "wagon_van_a": "Covered van; the sliding doors are modelled closed and do not move. ",
    "wagon_brake_a": "Goods brake van: cabin at -Y, open verandah at +Y; red side lamps (emit_tail) by the verandah, a stove chimney (anchor chimney_a) for smoke. ",
}
COMMON = ("Four-wheel goods wagon. All wagons share ONE wheelset mesh (wagon_wheelset_a), exported with wagon_coal_a. The hand brake is on the +X side only. "
          "Every board is separate geometry; no textures, flat PBR factors per slot (material_params). left = -X, right = +X.")


def main():
    args = kit.args()
    only = [v for v in args.get("only", "").split(",") if v]
    for variant, fn in BODIES.items():
        if only and variant not in only:
            continue
        rs.init()
        res = fn(owner=variant) if fn is body_coal else fn()
        body_objs, anchors = res[0], res[1]
        load = res[2] if len(res) > 2 else None
        body_objs += underframe()
        anchors.update({"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z)})
        meshes = {WHEEL_ID: rs.finish([rs.wheelset(D_W, S.WHEEL_SPOKES["wagon"], WHEEL_ID, NB)], WHEEL_ID)}
        entries = [{"mesh": WHEEL_ID, "kind": "wheelset", "at": [0, sy * AXLE_Y, R_W], "radius": R_W} for sy in (-1, 1)]
        shared_owner = variant == "wagon_coal_a" or (only and variant in ("wagon_van_a", "wagon_brake_a") and "wagon_coal_a" not in only)
        exp = dict(meshes) if shared_owner else {}
        all_meshes = dict(meshes)
        extra = {"shared_part_meshes": [WHEEL_ID]}
        if load:
            lid = "wagon_mineral_1930_a_load" if variant == "wagon_mineral_1930_a" else "wagon_coal_a_load"      # one heap for every owner's wagon
            lo = rs.finish(load, lid)
            lo.data.transform(Matrix.Translation((0.0, 0.0, -S.FLOOR_Z)))
            lo.data.update()
            all_meshes[lid] = lo
            if variant in ("wagon_coal_a", "wagon_mineral_1930_a"):
                exp[lid] = lo
            entries.append({"mesh": lid, "kind": "cargo", "at": [0.0, 0.0, S.FLOOR_Z]})
            extra["shared_part_meshes"] = [WHEEL_ID, lid]
        if variant == "wagon_mineral_1930_a":
            extra.update({"era": 1930, "years_on_sale": [1925, 1985]})
        if variant == "wagon_coal_a":
            extra["body_variants"] = COAL_VARIANTS
        if variant in COAL_VARIANTS[1:]:
            extra["variant_of"] = "wagon_coal_a"
        if "noreport" not in args:
            kit.report(variant, body_objs, meshes, entries[:2], budget=80000)
        story.oil_running_gear(meshes, R_W)
        ob = rs.finish(body_objs, variant)
        kit.export_vehicle(variant, ob, exp, entries, anchors, L, NOTES[variant] + COMMON, axles=kit.axle_table(entries[:2]), dry="noexport" in args, extra=extra, all_meshes=all_meshes, soot=grime(),
                           age=AGE[variant])
        print(f"WAGON {variant}: {len(ob.data.polygons)} tris", flush=True)
        for o_ in [ob] + list(all_meshes.values()):
            o_.hide_render = True
        if "review" in args and "noexport" not in args:
            import stage
            stage.review(variant, args, shots=("far", "near"), targets={"near": (-0.3, 0.0, 1.6), "macro": (-1.2, -0.6, 1.7)}, angle=30.0, seed=13)
            stage._cache.clear()


if __name__ == "__main__":
    main()
