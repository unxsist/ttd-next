"""The viaduct kit: the landmark of the valley, in pale limestone.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/viaduct.py [-- --only=arch,abutment,base] [--noexport]

Modules are 8 m along Y and chain into a row of arches. z = 0 is the deck surface where the track panel sits, the track
centre is x = 0. Exported with ground=False: the origin is on the deck, not on the ground.

  viaduct_arch_8m      one semicircular arch of 6 m span between two half piers (a pier is 2 m thick, so pier centres are
                       8 m apart). Deck 5.2 m over the spandrel faces, 4.4 m clear between the parapets. Half a refuge
                       over each half pier. The piers go down to z = -17 with a plinth and pointed cutwaters from -17 to
                       -12.5: bury what the valley does not need.
  viaduct_abutment     the end of the row: the other half of the last pier, 5 m of solid wall and two wing walls that
                       retreat into the embankment under sloping copings. Its y = 0 plane meets the last arch module;
                       it extends toward +Y. Rotate 180 degrees for the other end.
  viaduct_pier_base    a whole plinth with both cutwaters, as a sleeve: for a valley shallower than 12.5 m below the
                       deck, slide one up each pier to the water line (origin: pier axis, the plinth's weathered top).

PLAN: do the arches and tall piers read as a rhythm from the far camera; pale stone against dark arch shadows; a shadow
line under the string course; soffit and inner pier faces finished (they reflect in the river); voussoirs, keystone,
string course, coping and refuges as real geometry.
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct.rs import STONE  # noqa: E402

A, S_ = "m_ashlar", "m_stone"
HW = 2.60            # half width over the spandrel faces
PIN = 2.20           # inner faces of the parapets
PT = 1.00            # half thickness of a pier
R = 3.00             # intrados radius: a 6 m span
RING = 0.50
Z_SPRING = -4.35
Z_IMP0, Z_IMP1 = -4.58, -4.30
Z_STR0, Z_STR1 = -0.30, -0.05      # the string course
Z_PAR = 1.12                       # parapet top under the coping
Z_PL1, Z_PL0 = -12.5, -17.0        # plinth top, pier bottom
PIL = 0.32           # half width of the pilaster strip up each pier
RFG = 0.60           # half length of a refuge
RFG_OUT = 0.45       # how far a refuge stands out
ASH_T = (0.88, 0.87, 0.85)        # the walling sits a tone under the dressed trim
JOINT_T = (0.30, 0.29, 0.27)      # what shows in the depth of a joint
DECK_T = (0.52, 0.52, 0.52)
DIMS = {"deck_z": 0.0, "half_width": HW, "clear_between_parapets": 2 * PIN, "span": 2 * R, "pier_thickness": 2 * PT, "springing_z": Z_SPRING, "crown_z": Z_SPRING + R,
        "parapet_top_z": Z_PAR + 0.15, "plinth_top_z": Z_PL1, "pier_bottom_z": Z_PL0, "track_centre_x": 0.0}


def _side(g, sx):
    """A frame for the elevation at x = sx * HW: local x runs along world Y seen from outside, outside is local -y."""
    return g.at((sx * HW, 0, 0), n=(sx, 0, 0))


def _ly(sx, y):
    """World y -> the elevation frame's local x."""
    return y if sx > 0 else -y


def _plinth_half(g, sy):
    """Half of a pier's plinth (the half at the module's sy end): a block 0.35 m proud of the shaft that widens to a
    pointed cutwater on the pier's centre line, under a weathered (sloping) top."""
    po = 0.35
    x1, x2 = HW + po, HW + 1.75
    zc = Z_PL1 - 0.40
    yi, ye = sy * (4.0 - PT), sy * 4.0
    ya = yi - sy * po
    for (pa_, pb_) in (((-x1, ya), (x1, ya)), ((x1, ya), (x2, ye)), ((-x2, ye), (-x1, ya))):
        mid = ((pa_[0] + pb_[0]) / 2, (pa_[1] + pb_[1]) / 2)
        nx_ = max(1, int(round(math.hypot(pb_[0] - pa_[0], pb_[1] - pa_[1]) / 0.5)))       # in cells: the river's tide band needs vertices
        nz_ = max(1, int(round((zc - Z_PL0) / 0.30)))
        for i in range(nx_):
            (ax, ay), (bx, by) = [(pa_[0] + (pb_[0] - pa_[0]) * t, pa_[1] + (pb_[1] - pa_[1]) * t) for t in (i / nx_, (i + 1) / nx_)]
            for j in range(nz_):
                z0, z1 = Z_PL0 + (zc - Z_PL0) * j / nz_, Z_PL0 + (zc - Z_PL0) * (j + 1) / nz_
                g.poly(A, [(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)], (mid[0], mid[1] - sy * 3.3, 0.0), ASH_T)
    top = [(-HW - 0.04, yi - sy * 0.04, Z_PL1), (HW + 0.04, yi - sy * 0.04, Z_PL1), (HW + 0.04, ye, Z_PL1), (-HW - 0.04, ye, Z_PL1)]
    bot = [(-x1, ya, zc), (x1, ya, zc), (x2, ye, zc), (-x2, ye, zc)]
    g.convex(S_, bot + top, [(0, 1, 5, 4), (1, 2, 6), (1, 6, 5), (3, 0, 4), (3, 4, 7)], g.jit(STONE, 0.04))


def half_pier(g, sy, plinth=True, impost_inner=True):
    """The half pier at the module's sy end (y from sy * 3 to sy * 4): rock-faced shaft, smooth pilaster strip, impost,
    and half of the plinth with its cutwaters. Nothing crosses the module boundary at y = sy * 4."""
    yi, ye = sy * (4.0 - PT), sy * 4.0
    if impost_inner:        # the face toward the arch
        with g.at((-sy * (HW + 0.05), yi, 0), n=(0, -sy, 0)):
            rs.rusticated(g, 2 * HW + 0.10, Z_PL1, Z_IMP0)
            rs.coping_row(g, -0.07, 2 * HW + 0.17, -0.12, 0.05, Z_IMP0, Z_IMP1, block=0.95, ch=0.03)
            W = 2 * HW + 0.10
            g.poly(A, [(0, 0.0, Z_IMP0 - 0.03), (W, 0.0, Z_IMP0 - 0.03), (W, 0.0, Z_IMP1 + 0.05), (0, 0.0, Z_IMP1 + 0.05)], (0, -1, 0), JOINT_T)
    for sx in (-1, 1):
        with _side(g, sx):
            lb = _ly(sx, ye)                         # the module boundary, in this elevation's local x
            li = _ly(sx, sy * (4.0 - PIL))           # the pilaster's inner edge
            lc = _ly(sx, yi - sy * 0.05)             # the pier's corner toward the arch (taken to the proud face)
            a, b = sorted((lc, li))
            rs.rusticated(g, b, Z_PL1, Z_IMP0, x0=a, block=(0.5, 0.8), start=1)
            g.box(S_, (a - 0.07, -0.12, Z_IMP0), (b + 0.07, 0.05, Z_IMP1), ch=0.03, tint=STONE, jit=0.10)
            pa, pb = sorted((li, lb))
            qa, qb = sorted((lc, lb))
            g.poly(A, [(qa, 0.004, Z_IMP0 - 0.03), (qb, 0.004, Z_IMP0 - 0.03), (qb, 0.004, Z_IMP1 + 0.05), (qa, 0.004, Z_IMP1 + 0.05)], (0, -1, 0), JOINT_T)
            g.box(A, (pa, -0.15, Z_PL1 - 0.05), (pb, 0.05, Z_STR0 - 0.64), tint=ASH_T, skip=("-z", "+z", "+x" if pb == lb else "-x"))     # the pilaster strip
            ia, ib = (li - 0.05, lb) if li < lb else (lb, li + 0.05)
            g.box(S_, (ia, -0.20, Z_IMP0), (ib, 0.05, Z_IMP1), ch=0.03, tint=STONE, jit=0.10)
    if plinth:
        _plinth_half(g, sy)


def parapet_run(g, y0, y1, refuge_at=(), wall=True):
    """Everything above the spandrels from y0 to y1, on both sides: corbels, string course, parapet and coping, with half a
    refuge at the given ends (-1: at y0, +1: at y1). A refuge is a bay of the parapet standing RFG_OUT out on three
    stepped corbel courses over the pilaster, with a niche to stand in."""
    T = HW - PIN
    o = RFG_OUT
    for sx in (-1, 1):
        with _side(g, sx):
            a, b = sorted((_ly(sx, y0), _ly(sx, y1)))
            ra, rb = a, b
            for e in refuge_at:
                ye = y0 if e < 0 else y1
                lbd, lin = _ly(sx, ye), _ly(sx, ye - e * RFG)       # boundary end and inner end, local
                r0, r1 = sorted((lbd, lin))
                if lin > lbd:
                    ra = max(ra, r1)
                else:
                    rb = min(rb, r0)
                for k in range(3):
                    yo = -0.15 - (o - 0.15) * (k + 1) / 3
                    g.box(S_, (r0, yo, Z_STR0 - 0.66 + 0.22 * k), (r1, 0.05, Z_STR0 - 0.44 + 0.22 * k), ch=0.03, tint=STONE, jit=0.10)
                g.box(S_, (r0 - (0.012 if lin < lbd else 0.0), -o - 0.21, Z_STR0), (r1 + (0.012 if lin > lbd else 0.0), 0.05, Z_STR1), ch=0.035, tint=STONE, jit=0.10)
                g.box(A, (r0, -o, Z_STR1), (r1, -o + 0.35, Z_PAR), tint=ASH_T, skip=("-z",))                    # the bay's outer wall
                wa, wb_ = (lin - 0.30, lin) if lin > lbd else (lin, lin + 0.30)
                g.box(A, (wa, -o + 0.35, Z_STR1), (wb_, T - 0.004, Z_PAR), tint=ASH_T, skip=("-z",))                    # its return to the parapet
                g.box(S_, (r0, -o - 0.06, Z_PAR), (r1, -o + 0.41, Z_PAR + 0.15), ch=0.016, tint=STONE, jit=0.10)
                g.box(S_, (wa, -o + 0.41, Z_PAR), (wb_, T - 0.006, Z_PAR + 0.15), ch=0.016, tint=STONE, jit=0.10)
                fa, fb = (r0, wa + 0.01) if wa > r0 + 1e-6 else (wb_ - 0.01, r1)
                g.box(S_, (fa, -o + 0.36, -0.045), (fb, T - 0.012, 0.0), tint=g.jit(rs.PAVING, 0.04), skip=("-z",))      # the niche floor
            n = max(1, round((rb - ra) / 0.56))
            for i in range(n):
                cx = ra + (i + 0.5) * (rb - ra) / n
                g.box(S_, (cx - 0.11, -0.17, Z_STR0 - 0.23), (cx + 0.11, 0.03, Z_STR0 + 0.01), ch=0.022, tint=STONE, jit=0.06)
            rs.coping_row(g, ra, rb, -0.23, 0.05, Z_STR0, Z_STR1, block=1.0, ch=0.035)
            if wall:
                g.box(A, (ra, 0.0, Z_STR1), (rb, T - 0.004, Z_PAR), tint=ASH_T, skip=("-z",))
            rs.coping_row(g, ra, rb, -0.06, T - 0.006, Z_PAR, Z_PAR + 0.15, block=1.15, ch=0.016)      # no overhang on the track side: the way through is the full 4.4 m


SPOUT_Y = (-2.72, 2.72)          # the deck drains, over the haunches: their water runs down the spandrel onto the ring
SPOUT_Z = Z_STR0 - 0.48


def spandrel(g, sy_range=(-4.0, 4.0), spouts=True):
    """The two ashlar spandrel faces, cut round the arch (they tuck 0.2 m behind the ring), in cells so the lime runs
    below the drain spouts have vertices to live on; the spouts themselves and a weep slot above each haunch."""
    ys = sorted(set([sy_range[0], sy_range[1], -(4.0 - PT), 4.0 - PT] + [(R + 0.3) * math.sin(a) for a in np.linspace(-math.pi / 2, math.pi / 2, 21)]
                    + [y + d for y in SPOUT_Y for d in (-0.32, -0.16, 0.0, 0.16, 0.32)]))
    ys = [y for y in ys if sy_range[0] - 1e-6 <= y <= sy_range[1] + 1e-6]

    def bottom(y):
        rr = R + 0.3
        return Z_SPRING + math.sqrt(max(rr * rr - y * y, 0.0)) if abs(y) < rr else Z_IMP1 - 0.02

    zt = Z_STR0 + 0.02
    for sx in (-1, 1):
        for i in range(len(ys) - 1):
            y0, y1 = ys[i], ys[i + 1]
            nz_ = max(1, int(math.ceil((zt - min(bottom(y0), bottom(y1))) / 0.45)))
            for j in range(nz_):
                t0, t1 = j / nz_, (j + 1) / nz_
                g.poly(A, [(sx * HW, y0, bottom(y0) + (zt - bottom(y0)) * t0), (sx * HW, y1, bottom(y1) + (zt - bottom(y1)) * t0),
                           (sx * HW, y1, bottom(y1) + (zt - bottom(y1)) * t1), (sx * HW, y0, bottom(y0) + (zt - bottom(y0)) * t1)], (sx, 0, 0), ASH_T)
        if not spouts:
            continue
        with _side(g, sx):
            for y in SPOUT_Y:
                if not (sy_range[0] < y < sy_range[1]):
                    continue
                lx = _ly(sx, y)
                g.box(S_, (lx - 0.10, -0.20, SPOUT_Z - 0.10), (lx + 0.10, 0.05, SPOUT_Z + 0.06), ch=0.02, tint=STONE, jit=0.10)          # a stone spout, 20 cm out
                g.poly("nosnow_dark", [(lx - 0.045, -0.204, SPOUT_Z - 0.06), (lx + 0.045, -0.204, SPOUT_Z - 0.06), (lx + 0.045, -0.204, SPOUT_Z + 0.02), (lx - 0.045, -0.204, SPOUT_Z + 0.02)],
                       (0, -1, 0), (0.01, 0.01, 0.01))
            for y in (-(R + 0.55), R + 0.55):                                                                              # weep slots over the haunches
                if sy_range[0] < y < sy_range[1]:
                    lx = _ly(sx, y)
                    g.box(S_, (lx - 0.07, -0.035, Z_SPRING + 1.05), (lx + 0.07, 0.03, Z_SPRING + 1.11), ch=0.01, tint=STONE, jit=0.10)   # its sill, proud
                    g.poly("nosnow_dark", [(lx - 0.035, -0.004, Z_SPRING + 1.11), (lx + 0.035, -0.004, Z_SPRING + 1.11), (lx + 0.035, -0.004, Z_SPRING + 1.33), (lx - 0.035, -0.004, Z_SPRING + 1.33)],
                           (0, -1, 0), (0.01, 0.01, 0.01))


def build_arch(seed=11):
    g = rs.Geo(seed, period_y=8.0)
    with g.group("piers"):
        for sy in (-1, 1):
            half_pier(g, sy)
    with g.group("arch"):
        # the barrel: courses of wedge stones right through, their ends are the face rings
        nv = 23
        cuts = [-HW - 0.07, -1.55, 0.0, 1.55, HW + 0.07]        # the ring stones stand 7 cm proud of the spandrels
        with g.at(M=rs.frame_axes((0, 0, 0), (0, 1, 0), (-1, 0, 0), (0, 0, 1))):
            for k in range(nv):
                a0 = -math.pi / 2 + k * math.pi / nv
                a1 = a0 + math.pi / nv
                st = [cuts[0]] + [c + (0.38 if k % 2 else -0.38) * (1 if j % 2 else -1) * 0.5 for j, c in enumerate(cuts[1:-1])] + [cuts[-1]]
                for j in range(len(st) - 1):
                    is_key = k == nv // 2
                    rs.arch_ring(g, 0.0, Z_SPRING, R, a0, a1, st[j] - (0.05 if is_key and j == 0 else 0.0) + 0.003, st[j + 1] + (0.05 if is_key and j == len(st) - 2 else 0.0) - 0.003,
                                 ring=RING * (1.22 if is_key else 1.0), n=1, ch=0.024, gap=0.005)
            for k in range(24):
                a0, a1 = -math.pi / 2 + k * math.pi / 24, -math.pi / 2 + (k + 1) * math.pi / 24
                rb = R + 0.07
                am = (a0 + a1) / 2
                g.poly(A, [(rb * math.sin(a0), -HW, Z_SPRING + rb * math.cos(a0)), (rb * math.sin(a1), -HW, Z_SPRING + rb * math.cos(a1)),
                           (rb * math.sin(a1), HW, Z_SPRING + rb * math.cos(a1)), (rb * math.sin(a0), HW, Z_SPRING + rb * math.cos(a0))], (-math.sin(am), 0, -math.cos(am)), JOINT_T)
        spandrel(g)
    with g.group("deck"):
        parapet_run(g, -4.0, 4.0, refuge_at=(-1, 1))
        g.poly(A, [(-PIN, -4.0, 0.0), (PIN, -4.0, 0.0), (PIN, 4.0, 0.0), (-PIN, 4.0, 0.0)], (0, 0, 1), DECK_T)
    for sy, nm in ((-1, "pier_a"), (1, "pier_b")):
        g.anchor(nm, (0, sy * 4.0, Z_PL0))
    return g


def build_abutment(seed=12):
    """y = 0 meets the last arch module (its half pier completes that module's); the body and wing walls go toward +Y."""
    g = rs.Geo(seed)
    L = 5.0
    with g.group("body"):
        with g.at((0, 4.0, 0)):                  # the arch module's -Y half pier, moved: here it is the half at y = 0 .. 1
            half_pier(g, -1, plinth=True, impost_inner=False)
        for sx in (-1, 1):
            with _side(g, sx):
                a, b = sorted((_ly(sx, PT), _ly(sx, L)))
                g.poly(A, [(a, 0, Z_PL0), (b, 0, Z_PL0), (b, 0, Z_STR0 + 0.02), (a, 0, Z_STR0 + 0.02)], (0, -1, 0), ASH_T)
                pa, pb = sorted((_ly(sx, 0.0), _ly(sx, PT)))
                g.poly(A, [(pa, 0, Z_IMP1 - 0.02), (pb, 0, Z_IMP1 - 0.02), (pb, 0, Z_STR0 + 0.02), (pa, 0, Z_STR0 + 0.02)], (0, -1, 0), ASH_T)
        g.poly(A, [(HW, L, Z_PL0), (-HW, L, Z_PL0), (-HW, L, 0.0), (HW, L, 0.0)], (0, 1, 0), ASH_T)
        with g.at((0, 4.0, 0)):
            parapet_run(g, -4.0, L - 4.0, refuge_at=(-1,))
        g.poly(A, [(-PIN, 0.0, 0.0), (PIN, 0.0, 0.0), (PIN, L, 0.0), (-PIN, L, 0.0)], (0, 0, 1), DECK_T)
    with g.group("wings"):
        th = math.radians(38.0)
        wl = 10.5                       # length of a wing wall on plan
        kf = math.sin(th) / 1.5        # the coping falls with the 1 in 1.5 fill behind it, measured along the wall
        for sx in (-1, 1):
            n = (sx * math.cos(th), -math.sin(th), 0.0)          # the wall's outward face looks out over the valley
            org = (sx * HW, PT + 0.02, 0.0)
            with g.at(org, n=n):
                # local x runs left to right seen from outside: for the +X wall it runs away from the abutment
                d = 1 if sx > 0 else -1
                zt = Z_STR0 - 0.25

                def top(u):
                    return zt - abs(u) * kf

                xa, xb = (0.0, wl) if d > 0 else (-wl, 0.0)
                pts = [(xa, Z_PL0), (xb, Z_PL0), (xb, top(xb)), (xa, top(xa))]
                g.poly(A, [(p[0], 0.0, p[1]) for p in pts], (0, -1, 0), ASH_T)
                g.poly(A, [(p[0], 0.9, p[1]) for p in pts], (0, 1, 0), ASH_T)
                # sloping coping stones, sheared along the fall
                fall = -kf * d
                with g.at(M=rs.frame_axes((0, 0, zt), (1, 0, fall), (0, 1, 0), (0, 0, 1))):
                    rs.coping_row(g, xa + (0.05 if d > 0 else 0.5), xb - (0.5 if d > 0 else 0.05), -0.07, 0.97, -0.02, 0.20, block=0.95, ch=0.035)
                # the terminal pier of the wing
                xe = xb if d > 0 else xa
                ze = top(xe)
                g.box(A, (xe - 0.55, -0.12, Z_PL0), (xe + 0.55, 1.02, ze + 0.35), tint=ASH_T, skip=("-z",))
                g.box(S_, (xe - 0.63, -0.20, ze + 0.35), (xe + 0.63, 1.10, ze + 0.55), ch=0.04, tint=STONE, jit=0.10)
                g.convex(S_, [(xe - 0.55, -0.12, ze + 0.55), (xe + 0.55, -0.12, ze + 0.55), (xe + 0.55, 1.02, ze + 0.55), (xe - 0.55, 1.02, ze + 0.55), (xe, 0.45, ze + 0.85)],
                         [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], g.jit(STONE, 0.04))
    g.anchor("embankment_top", (0, L, 0.0))
    return g


def build_pier_base(seed=13):
    """A whole plinth with both cutwaters. Origin on the pier axis at the top of the plinth's weathering."""
    g = rs.Geo(seed)
    with g.at((0, 0, -Z_PL1)):
        for sy in (-1, 1):
            with g.at((0, -sy * 4.0, 0)):
                _plinth_half(g, sy)
    return g


TIDE_Z = Z_PL1 - 0.6             # where the river has stood against the plinths


def SHADE(spouts=True):
    """What the shared layer cannot know about this viaduct: the long lime runs below its deck drains and weep slots,
    and the dark green band with a pale line that the river has left on the plinths. Nothing varies along Y otherwise,
    so the modules meet without a step."""
    st = []
    if spouts:
        for sx in (-1, 1):
            for y in SPOUT_Y:
                for dy in (-0.24, 0.24):                                                            # dark, wet and algal either side
                    st.append((sx * HW, y + dy, SPOUT_Z - 0.08, 0.25, 4.4, (0.20, 0.235, 0.165), 0.97))
                st.append((sx * HW, y, SPOUT_Z - 0.08, 0.13, 3.4, (2.6, 2.55, 2.4), 0.95))        # the lime, white down the middle
            for y in (-(R + 0.55), R + 0.55):
                st.append((sx * HW, y, Z_SPRING + 1.08, 0.22, 2.6, (0.40, 0.43, 0.35), 0.95))
    return rs.weather(seed=11, along="y", drift=0.07, tide=(TIDE_Z, 3.2), stains=st)


def _finish(g, asset_id, notes, export=True, extra=None):
    rs.quick_report(g, asset_id, ignore=("ground_contact", "attachments", "not_too_perfect"))
    ob = rs.finish(g, asset_id, shade=rs.weather(seed=11, tide=(-0.9, 3.2)) if asset_id == "viaduct_pier_base" else SHADE())
    print(asset_id, "tris", shapes.tri_count(ob))
    if export:
        rs.export_asset(ob, asset_id, anchors=g.anchors, footprint=None, notes=notes, ground=False, extra=dict(dims=DIMS, tide_line_z=None if asset_id == "viaduct_pier_base" else TIDE_Z, **(extra or {})),
                        wmask_ground_z=None)
    return ob


def main():
    only = rs.ARGS.get("only", "arch,abutment,base").split(",")
    ex = "noexport" not in rs.ARGS
    common = (" Exported with ground=False: z = 0 is the DECK surface where the track panel sits, the track centre is x = 0, the module runs along Y. Vertex colour RGB is tint "
              "and must multiply base colour.")
    if "arch" in only:
        lib.reset()
        ob = _finish(build_arch(), "viaduct_arch_8m", "One 6 m semicircular arch between two half piers; chain modules every 8 m along Y. The module ends (y = -4, +4) are open pier "
                     "sections: close each end of a row with viaduct_abutment. Piers reach z = -17.0 with a plinth and cutwaters from -17.0 to -12.5; bury what is not needed, or "
                     "for a shallower valley add viaduct_pier_base at the water line. Half a refuge at each end of both parapets." + common, ex)
        rs.preview_tints(True)
        rs.gamecam(ob, wb.out("viaduct_arch_8m_01_far.jpg"), shot="far", az=250.0, ground_z=-15.0, target=(0, 0, -7.0), figure=False)
        rs.gamecam(ob, wb.out("viaduct_arch_8m_02_near.jpg"), shot="near", az=245.0, ground_z=-15.0, target=(0, 0.0, -2.5), figure=False)
        rs.gamecam(ob, wb.out("viaduct_arch_8m_03_soffit.jpg"), shot=(30.0, 50.0, 4.0, -18.0), az=235.0, ground_z=-15.0, target=(0, 0.0, -5.0), figure=False)
    if "abutment" in only:
        lib.reset()
        ob = _finish(build_abutment(), "viaduct_abutment", "The end of a row of viaduct_arch_8m: its y = 0 plane meets the last module's open end and completes that pier; 5 m of solid "
                     "wall and two wing walls retreat toward +Y into the embankment, their copings falling with a 1 in 1.5 fill behind them. Rotate 180 degrees about Z for the other end. Bury it in the "
                     "embankment up to the wing copings." + common, ex)
        rs.preview_tints(True)
        rs.gamecam(ob, wb.out("viaduct_abutment_01_far.jpg"), shot="far", az=235.0, ground_z=-15.0, target=(0, 3, -7.0), figure=False)
    if "base" in only:
        lib.reset()
        _finish(build_pier_base(), "viaduct_pier_base", "A whole pier plinth with both cutwaters, a sleeve round a pier of viaduct_arch_8m for valleys shallower than 12.5 m below the "
                "deck. Origin on the pier axis at the top of the plinth; it reaches 4.5 m down. Place it at (pier x, pier y, water line + about 1 m)." + common, ex)


if __name__ == "__main__":
    main()
