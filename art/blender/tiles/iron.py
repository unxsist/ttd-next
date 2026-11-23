"""The ironworks of the first age (step 2b, the notes of step 2b-assets section 3), its stockyards and iron yard in fill
levels, the hoist's skip, iron on a wagon and on a platform, and the goods models for ore and iron.

The ironworks: pivot the centre of its 4 x 3 footprint on the ground; ore and coal come in at -X, iron goes out at +X,
the loading bank runs along -Y. A model railway's ironworks: banded brick, blue-grey plate, red oxide ironwork, slate,
a tall chimney; clean, never a ruin.

Usage: bl.sh <label> art/blender/tiles/iron.py [export] [review] [only=<prefix,...>]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import vehicles as VH  # noqa: E402
import works as WK  # noqa: E402
import age as AG  # noqa: E402

T = C.TILE
UP = np.array([0.0, 0.0, 1.0])
box, cyl, bar = TW.box, TW.cyl, TW.bar
tone, warm = WK.tone, WK.warm
_before = set(AG.PARTS)
part = AG.part

# in the game the first stove plate ((0.30, 0.33, 0.37), metal 0.3) went near black: lighter, blue-grey, not metallic
C.PALETTE.update({"wk_stove": ((0.37, 0.41, 0.47), 0.6, 0.0), "wk_sand": ((0.74, 0.66, 0.50), 0.97, 0.0)})

FUR = (-2.0, 2.0)                     # the furnace's axis
SMOKE = (9.0, 16.0, 30.0)
GLOW = (6.0, -1.0, 1.0)
TOP = (-2.0, 2.0, 19.6)
SKIP_FOOT = np.array([-17.0, 2.0, 0.9])
SKIP_TRAVEL = np.array([13.0, 0.0, 16.4])
CRANE = (25.0, -21.9, 1.1)
ORE_BAY = (-30.5, 8.0, -19.5, 21.5)   # x0, y0, x1, y1
COAL_BAY = (-30.5, -17.5, -19.5, -4.0)
IRON_YARD = (22.5, -18.0, 31.0, 8.0)
CAST = (2.6, -5.0, 20.0, 7.0)         # the casting shed
STOVES = ((-9.5, 15.5), (-4.0, 15.5), (1.5, 15.5))
DUST = (5.0, 10.5)


# ------------------------------------------------------------------ walls with arches

def arcade(g, o, d, length, t, piers, pw, zsp, rise, ztop, slot="tw_brick", z0=0.0, n=8):
    """A wall from o along d (an axis direction), t thick, with arched openings between the piers (pier centres along
    the wall, the first and last at its ends): both faces, the reveals, the soffits, the top."""
    ox, oy = o
    dx, dy = d
    px, py = -dy, dx
    P = lambda s, e, z: (ox + dx * s + px * e, oy + dy * s + py * e, z)
    nf = np.array([px, py, 0.0])
    dn = np.array([dx, dy, 0.0])
    for e, want in ((t / 2, nf), (-t / 2, -nf)):
        for c in piers:
            TW.opoly(g, [P(c - pw / 2, e, z0), P(c + pw / 2, e, z0), P(c + pw / 2, e, ztop), P(c - pw / 2, e, ztop)], slot, want)
        for a, b in zip(piers[:-1], piers[1:]):
            s0, s1 = a + pw / 2, b - pw / 2
            for k in range(n):
                u0, u1 = k / n, (k + 1) / n
                sa, sb = s0 + (s1 - s0) * u0, s0 + (s1 - s0) * u1
                za, zb = zsp + rise * math.sin(math.pi * u0) ** 0.75, zsp + rise * math.sin(math.pi * u1) ** 0.75
                TW.opoly(g, [P(sa, e, za), P(sb, e, zb), P(sb, e, ztop), P(sa, e, ztop)], slot, want)
    for a, b in zip(piers[:-1], piers[1:]):
        s0, s1 = a + pw / 2, b - pw / 2
        TW.opoly(g, [P(s0, -t / 2, z0), P(s0, t / 2, z0), P(s0, t / 2, zsp), P(s0, -t / 2, zsp)], slot, dn, col=(0.8, 0.8, 0.8))
        TW.opoly(g, [P(s1, -t / 2, z0), P(s1, t / 2, z0), P(s1, t / 2, zsp), P(s1, -t / 2, zsp)], slot, -dn, col=(0.8, 0.8, 0.8))
        for k in range(n):
            u0, u1 = k / n, (k + 1) / n
            sa, sb = s0 + (s1 - s0) * u0, s0 + (s1 - s0) * u1
            za, zb = zsp + rise * math.sin(math.pi * u0) ** 0.75, zsp + rise * math.sin(math.pi * u1) ** 0.75
            TW.opoly(g, [P(sa, -t / 2, za), P(sb, -t / 2, zb), P(sb, t / 2, zb), P(sa, t / 2, za)], slot, np.array([0, 0, -1.0]), col=(0.7, 0.7, 0.7))
    s0, s1 = piers[0] - pw / 2, piers[-1] + pw / 2
    TW.opoly(g, [P(s0, -t / 2, ztop), P(s1, -t / 2, ztop), P(s1, t / 2, ztop), P(s0, t / 2, ztop)], slot, UP)
    TW.opoly(g, [P(s0, -t / 2, z0), P(s0, t / 2, z0), P(s0, t / 2, ztop), P(s0, -t / 2, ztop)], slot, -dn)
    TW.opoly(g, [P(s1, -t / 2, z0), P(s1, t / 2, z0), P(s1, t / 2, ztop), P(s1, -t / 2, ztop)], slot, dn)


def arch_slab(w, c, hw, z0, zs, slot, d=0.04, n=8):
    """An arched shape on a wall (TW.Wall): a dark opening or its dressed surround."""
    pts = [(c - hw, z0), (c + hw, z0)] + [(c + hw * math.cos(a), zs + hw * math.sin(a)) for a in np.linspace(0, math.pi, n + 1)]
    w.slab(pts, 0.0, d, slot)


def hoop(g, cx, cy, r, z, h=0.2, slot="wk_iron", n=24):
    g.lathe([(r, z), (r, z + h)], slot, axis="z", center=(cx, cy, 0), n=n, cap0=False, cap1=False)
    g.lathe([(r - 0.06, z + h), (r, z + h)], slot, axis="z", center=(cx, cy, 0), n=n, cap0=False, cap1=False, smooth=False)


def ring_deck(g, cx, cy, r0, r1, z, a0, a1, slot="rd_plank", thick=0.16, n=20):
    """A deck in a ring round (cx, cy) from angle a0 to a1 (degrees, counter-clockwise)."""
    for k in range(n):
        ta, tb = math.radians(a0 + (a1 - a0) * k / n), math.radians(a0 + (a1 - a0) * (k + 1) / n)
        ring = lambda zz: [np.array([cx + r0 * math.cos(ta), cy + r0 * math.sin(ta), zz]), np.array([cx + r1 * math.cos(ta), cy + r1 * math.sin(ta), zz]),
                           np.array([cx + r1 * math.cos(tb), cy + r1 * math.sin(tb), zz]), np.array([cx + r0 * math.cos(tb), cy + r0 * math.sin(tb), zz])]
        g.prism(ring(z - thick), ring(z), slot)


def ring_rail(g, cx, cy, r, z, a0, a1, h=1.0, n=14, slot="wk_red"):
    pts = [np.array([cx + r * math.cos(math.radians(a0 + (a1 - a0) * k / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * k / n)), z]) for k in range(n + 1)]
    for p in pts:
        box(g, p[0] - 0.05, p[1] - 0.05, p[2], p[0] + 0.05, p[1] + 0.05, p[2] + h, slot)
    for a, b in zip(pts[:-1], pts[1:]):
        bar(g, a + UP * h, b + UP * h, 0.07, 0.07, slot)
        bar(g, a + UP * h * 0.5, b + UP * h * 0.5, 0.05, 0.05, slot)


def pipe(g, pts, r, slot="wk_stove", n=12, flanges=True):
    """A pipe through the points, a flange at each joint."""
    for a, b in zip(pts[:-1], pts[1:]):
        g.cylinder(a, b, r, slot, n=n, caps=True)
    if flanges:
        for p in pts[1:-1]:
            TW.ico(g, p, r * 1.12, slot)


# ------------------------------------------------------------------ the furnace, the hoist, the stoves

def stack_r(z):
    """The furnace stack's radius: widest at the bosh, tapering to the throat."""
    if z < 8.2:
        return 3.35 + 0.3 * (z - 5.0) / 3.2
    return 3.65 - 1.1 * (z - 8.2) / 8.3


def furnace(g, rng):
    fx, fy = FUR
    b = 4.2
    # the base: stone footing, brick, a dressed cornice; an arch in each free face, the one to the bank side glowing
    box(g, fx - b - 0.15, fy - b - 0.15, -0.5, fx + b + 0.15, fy + b + 0.15, 0.6, "tw_stone")
    ws = TW.walls(g, fx - b, fx + b, fy - b, fy + b, 0.6, 4.6, "tw_brick")
    # a brick cornice with a thin stone course, a leaded top round the stack (not a white slab)
    box(g, fx - b - 0.14, fy - b - 0.14, 4.6, fx + b + 0.14, fy + b + 0.14, 4.92, "tw_brick_dark")
    box(g, fx - b - 0.2, fy - b - 0.2, 4.5, fx + b + 0.2, fy + b + 0.2, 4.62, "tw_dressing")
    box(g, fx - b - 0.16, fy - b - 0.16, 4.92, fx + b + 0.16, fy + b + 0.16, 5.0, "tw_lead")
    for side in ("-y", "+y", "-x"):
        w = ws[side]
        arch_slab(w, w.L / 2, 1.7, 0.6, 2.4, "tw_dressing", d=0.05)
        arch_slab(w, w.L / 2, 1.4, 0.6, 2.4, "wk_dark", d=0.08)
    # the hearth seen through the arch on the bank side: firelight in the lower half of the opening, bars across it
    w = ws["-y"]
    arch_slab(w, w.L / 2, 0.95, 0.6, 1.25, "wk_glow", d=0.1)
    for ds in (-0.5, 0.0, 0.5):
        w.rect(w.L / 2 + ds - 0.05, 0.6, w.L / 2 + ds + 0.05, 2.3, 0.1, 0.13, "wk_iron")
    w.rect(w.L / 2 - 1.0, 1.55, w.L / 2 + 1.0, 1.65, 0.1, 0.13, "wk_iron")
    for side in ("-y", "+y", "-x", "+x"):                             # corner pilasters
        w = ws[side]
        for s in (0.35, w.L - 0.35):
            w.rect(s - 0.35, 0.6, s + 0.35, 4.6, 0.0, 0.12, "tw_brick_dark")
    # the stack: banded brick
    g.lathe([(stack_r(5.0), 5.0), (stack_r(8.2), 8.2), (stack_r(16.5), 16.5)], "tw_brick", axis="z", center=(fx, fy, 0), n=24, cap0=False, cap1=False)
    for z in np.arange(5.9, 16.3, 1.15):
        hoop(g, fx, fy, stack_r(z) + 0.05, z, h=0.22)
    # the bustle pipe round the bosh, with its drops to the tuyeres
    g.lathe([(3.95, 5.5), (4.3, 5.5), (4.3, 6.1), (3.95, 6.1), (3.95, 5.5)], "wk_stove", axis="z", center=(fx, fy, 0), n=24, cap0=False, cap1=False, smooth=False)
    for k in range(8):
        a = math.radians(22.5 + 45 * k)
        bar(g, (fx + 4.1 * math.cos(a), fy + 4.1 * math.sin(a), 5.5), (fx + 3.5 * math.cos(a), fy + 3.5 * math.sin(a), 5.05), 0.2, 0.2, "wk_stove")
    # the charging gallery round the throat, open towards the hoist (-X), with a railing and brackets
    ring_deck(g, fx, fy, stack_r(16.5) - 0.1, 4.2, 16.5, -150.0, 150.0)
    ring_rail(g, fx, fy, 4.1, 16.5, -150.0, 150.0, n=16)
    for k in range(8):
        a = math.radians(-140 + 40 * k)
        bar(g, (fx + stack_r(15.0) * math.cos(a), fy + stack_r(15.0) * math.sin(a), 15.0), (fx + 4.0 * math.cos(a), fy + 4.0 * math.sin(a), 16.3), 0.12, 0.14, "wk_red")
    # the top: the hopper and bell, two uptakes joined by a header, a bleeder, the downcomer to the dust catcher
    g.lathe([(stack_r(16.5), 16.5), (2.25, 17.2), (2.25, 17.9), (1.3, 18.3), (0.0, 18.42)], "wk_stove", axis="z", center=(fx, fy, 0), n=24, cap0=False, cap1=False)
    hoop(g, fx, fy, 2.3, 17.2, h=0.16)
    for s in (-1, 1):
        g.cylinder((fx, fy + s * 1.3, 17.8), (fx, fy + s * 1.3, 19.3), 0.38, "wk_stove", n=12)
    g.cylinder((fx, fy - 1.7, 19.3), (fx, fy + 1.7, 19.3), 0.42, "wk_stove", n=12)
    g.cylinder((fx, fy, 19.3), (fx, fy, TOP[2]), 0.24, "wk_stove", n=10)
    g.cylinder((fx, fy, TOP[2] - 0.12), (fx, fy, TOP[2]), 0.34, "wk_red", n=10)
    pipe(g, [(fx, fy + 1.7, 19.3), (fx + 0.6, fy + 2.6, 19.0), (DUST[0], DUST[1], 10.6)], 0.46)
    # the dust catcher on its legs
    dx, dy = DUST
    g.lathe([(0.35, 3.6), (1.4, 5.6), (1.4, 9.4), (1.0, 10.1), (0.5, 10.5), (0.0, 10.6)], "wk_stove", axis="z", center=(dx, dy, 0), n=16, cap0=True, cap1=False)
    for z in (5.6, 7.5, 9.3):
        hoop(g, dx, dy, 1.44, z, h=0.14, n=16)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        bar(g, (dx + 1.7 * math.cos(a), dy + 1.7 * math.sin(a), 0.0), (dx + 1.3 * math.cos(a), dy + 1.3 * math.sin(a), 5.7), 0.2, 0.2, "wk_red")
        box(g, dx + 1.7 * math.cos(a) - 0.35, dy + 1.7 * math.sin(a) - 0.35, -0.3, dx + 1.7 * math.cos(a) + 0.35, dy + 1.7 * math.sin(a) + 0.35, 0.2, "tw_stone")


def hoist_frame():
    """The incline's own frame: u along the rails (uphill), n square off them (up and away from the furnace)."""
    ln = float(np.linalg.norm(SKIP_TRAVEL))
    u = SKIP_TRAVEL / ln
    n = np.array([-u[2], 0.0, u[0]])
    return ln, u, n


def hoist(g, rng):
    """The skip bridge: a red lattice girder from the stockyard to the furnace top, rails on it, a tall bent under its
    middle, the winch house and the skip pit at its foot, the sheave at its head."""
    ln, u, n = hoist_frame()
    Y = np.array([0.0, 1.0, 0.0])
    P = lambda s, e, c: SKIP_FOOT + u * s + Y * e + n * c
    s0, s1 = -1.6, ln + 1.7
    depth = 1.7
    for e in (-0.85, 0.85):
        bar(g, P(s0, e, -0.3), P(s1, e, -0.3), 0.22, 0.34, "wk_red")                 # top chords
        bar(g, P(s0 + 1.0, e, -0.3 - depth), P(s1 - 2.6, e, -0.3 - depth), 0.2, 0.26, "wk_red")       # bottom chords
        bar(g, P(s0, e, -0.1), P(s1, e, -0.1), 0.08, 0.1, "wk_iron")                 # rails
        nseg = 12
        for k in range(nseg + 1):
            s = s0 + 1.0 + (s1 - 2.6 - s0 - 1.0) * k / nseg
            bar(g, P(s, e, -0.3), P(s, e, -0.3 - depth), 0.12, 0.12, "wk_red")
            if k < nseg:
                sb = s0 + 1.0 + (s1 - 2.6 - s0 - 1.0) * (k + 1) / nseg
                a, b = (P(s, e, -0.3), P(sb, e, -0.3 - depth)) if k % 2 == 0 else (P(s, e, -0.3 - depth), P(sb, e, -0.3))
                bar(g, a, b, 0.1, 0.1, "wk_red")
    for k in range(14):                                                               # ties between the two girders
        s = s0 + 0.5 + (s1 - s0 - 1.0) * k / 13
        bar(g, P(s, -0.85, -0.3), P(s, 0.85, -0.3), 0.12, 0.12, "wk_red")
    # the bent under the middle: two splayed legs each side, braced
    for f in (0.42,):
        top = P(ln * f, 0, -0.3 - depth)
        for e in (-1, 1):
            for dxx in (-1.6, 1.6):
                bar(g, (top[0] + dxx, 2.0 + e * 1.9, 0.0), (top[0], 2.0 + e * 0.85, top[2]), 0.26, 0.26, "wk_red")
                box(g, top[0] + dxx - 0.45, 2.0 + e * 1.9 - 0.45, -0.3, top[0] + dxx + 0.45, 2.0 + e * 1.9 + 0.45, 0.25, "tw_stone")
        for zf in (0.35, 0.7):
            a = np.array([top[0], 2.0 - 1.9 + (1.9 - 0.85) * zf, top[2] * zf])
            b = np.array([top[0], 2.0 + 1.9 - (1.9 - 0.85) * zf, top[2] * zf])
            bar(g, a, b, 0.14, 0.14, "wk_red")
    # the head: the girder rests on two posts off the gallery; the sheave and the rope down the incline
    head = P(ln + 1.2, 0, 0.9)
    for e in (-0.85, 0.85):
        bar(g, P(ln + 1.2, e, -0.3), P(ln + 1.2, e, 1.0), 0.14, 0.14, "wk_red")
        bar(g, P(ln - 0.4, e, -0.3), P(ln + 1.2, e, 1.0), 0.1, 0.1, "wk_red")
    g.lathe([(0.0, -0.08), (0.62, -0.08), (0.62, 0.08), (0.0, 0.08)], "wk_red", axis="y", center=tuple(head), n=16, smooth=False)
    g.cylinder(tuple(head - Y * 0.95), tuple(head + Y * 0.95), 0.07, "wk_iron", n=6)
    bar(g, P(2.0, 0, 0.75), head - u * 0.6, 0.05, 0.05, "wk_iron")
    # the foot: the skip pit's stone kerb, and the winch house with the rope's slot
    fx0, fx1 = SKIP_FOOT[0] - 2.4, SKIP_FOOT[0] + 0.9
    for (a, b2, c, d) in ((fx0, 0.4, fx1, 0.8), (fx0, 3.2, fx1, 3.6), (fx0, 0.4, fx0 + 0.4, 3.6)):
        box(g, a, b2, -0.4, c, d, 0.45, "tw_stone")
    box(g, fx0 + 0.4, 0.8, -0.4, fx1, 3.2, 0.06, "wk_dark")
    AG.brick_house(g, -18.6, -14.4, 4.4, 7.6, 3.2, rng, axis="x", ends=("gable", "gable"), door=("+x", 0.5, 1.1, 2.2), windows=(("-y", 0.5), ("+y", 0.5)),
                   win=(0.9, 1.3))


def stove(g, cx, cy, rng):
    g.lathe([(2.35, -0.4), (2.35, 1.0), (2.1, 1.1)], "tw_brick", axis="z", center=(cx, cy, 0), n=20, cap0=False, cap1=False)
    g.lathe([(2.1, 1.1), (2.1, 12.4), (1.98, 13.2), (1.6, 13.9), (0.9, 14.4), (0.3, 14.58), (0.3, 15.1), (0.0, 15.15)], "wk_stove", axis="z", center=(cx, cy, 0),
            n=20, cap0=False, cap1=False)
    for z in (3.0, 5.0, 7.0, 9.0, 11.0, 12.3):
        hoop(g, cx, cy, 2.14, z, h=0.18, n=20)
    box(g, cx - 0.5, cy - 2.3, 1.4, cx + 0.5, cy - 2.0, 2.6, "wk_red")                                # the burner door, to the front
    g.lathe([(0.42, 15.0), (0.42, 15.12)], "wk_red", axis="z", center=(cx, cy, 0), n=10, cap0=False, cap1=True)


def cast_house(g, rng):
    """The casting shed in front of the furnace: brick, open arches to the bank side and a wide arch at its +X end,
    slate with a louvre; inside, the sand floor with the pig beds, the runner of iron glowing."""
    x0, y0, x1, y1 = CAST
    ze, pitch = 5.5, 30.0
    L = x1 - x0
    box(g, x0, y0, -0.2, x1, y1, 0.1, "wk_sand")
    piers = [0.4] + [0.4 + (L - 0.8) * k / 5 for k in range(1, 5)] + [L - 0.4]
    arcade(g, (x0, y0), (1, 0), L, 0.5, piers, 0.8, 3.0, 1.3, ze)
    arcade(g, (x1, y0), (0, 1), y1 - y0, 0.5, [1.1, y1 - y0 - 1.1], 2.2, 2.6, 2.0, ze)
    # the back wall (+Y) with arched windows, the furnace end wall
    ws = TW.walls(g, x0, x1, y0, y1, 0.0, ze, "tw_brick", skip=("-y", "+x"))
    for s in (0.12, 0.31, 0.5, 0.69, 0.88):
        TW.window(ws["+y"], ws["+y"].L * s, 1.4, 1.3, 2.4, panes=(2, 4), head="arch", rng=rng)
    TW.opoly(g, [(x0, y1 - 0.25, 0.0), (x1, y1 - 0.25, 0.0), (x1, y1 - 0.25, ze), (x0, y1 - 0.25, ze)], "tw_brick", np.array([0, -1.0, 0]), col=(0.7, 0.7, 0.7))
    k = math.tan(math.radians(pitch))
    hw, yc = (y1 - y0) / 2, (y0 + y1) / 2
    for x, s in ((x0, -1), (x1, 1)):                                  # the gables
        TW.opoly(g, [(x, y0, ze), (x, y1, ze), (x, yc, ze + k * hw)], "tw_brick", np.array([s, 0, 0.0]))
        TW.opoly(g, [(x - s * 0.3, y0, ze), (x - s * 0.3, y1, ze), (x - s * 0.3, yc, ze + k * hw)], "tw_brick", np.array([-s, 0, 0.0]), col=(0.7, 0.7, 0.7))
    # a round louvred opening in the +X gable
    TW.opoly(g, [(x1 + 0.03, yc + 0.9 * math.cos(a), ze + 1.5 + 0.9 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)], "wk_dark",
             np.array([1.0, 0, 0]))
    TW.bands({"-y": TW.Wall(g, (x0, y0 - 0.25), (0, -1), L), "+y": ws["+y"]}, ("-y", "+y"), ze - 0.4, ze - 0.2, "tw_brick_dark")
    TW.roof(g, x0, x1, y0, y1, ze, pitch, axis="x", ends=("gable", "gable"), over=0.5, og=0.4, slot="tw_slate", ridge="tw_ridge_slate", rng=rng)
    zt = ze + k * hw
    lx0, lx1, lw = x0 + 2.0, x1 - 2.0, 1.6
    box(g, lx0, yc - lw / 2, zt - 0.6, lx1, yc + lw / 2, zt + 0.7, "tw_board", col=(0.6, 0.6, 0.6))
    for x in np.arange(lx0 + 0.3, lx1, 0.5):
        for s in (-1, 1):
            box(g, x - 0.05, yc + s * (lw / 2 + 0.01) - 0.02, zt - 0.1, x + 0.05, yc + s * (lw / 2 + 0.01) + 0.02, zt + 0.65, "tw_timber")
    TW.roof(g, lx0, lx1, yc - lw / 2, yc + lw / 2, zt + 0.7, pitch, axis="x", over=0.4, og=0.3, slot="tw_slate", ridge="tw_ridge_slate", thick=0.1, gutter=False,
            rng=rng)
    # the pig beds, near the open arches so the camera sees them: a runner along the shed and combs of moulds off it;
    # the runner and the first combs are liquid iron (the emissive slot), the rest has set
    ry = -1.0
    box(g, x0 + 0.6, ry - 0.16, 0.1, x1 - 2.0, ry + 0.16, 0.17, "wk_glow", bottom=True)
    nc = 16
    for i in range(nc):
        x = x0 + 1.4 + i * (L - 4.2) / (nc - 1)
        hot = i < 9
        box(g, x - 0.1, y0 + 0.9, 0.1, x + 0.1, ry, 0.165, "wk_glow" if hot else "gd_iron", bottom=True)
        for j in range(5):
            yy = y0 + 1.1 + j * 0.62
            box(g, x + 0.1, yy - 0.11, 0.1, x + 0.62, yy + 0.11, 0.16, "wk_glow" if hot else "gd_iron", col=(1, 1, 1) if hot else tone(rng, 0.12), bottom=True)
    # the tap hole's hood on the furnace wall inside
    box(g, x0 + 0.26, FUR[1] - 1.0, 0.1, x0 + 0.7, FUR[1] + 1.0, 2.4, "wk_dark")
    box(g, x0 + 0.3, ry - 0.2, 0.1, x0 + 0.72, FUR[1] + 0.2, 0.2, "wk_glow", bottom=True)


def engine_house(g, rng):
    """The blowing-engine house: tall brick with long arched windows, a slate hip roof, an exhaust pipe."""
    x0, x1, y0, y1, h = 13.5, 22.5, 9.6, 20.0, 8.0
    ws, zf = AG.brick_house(g, x0, x1, y0, y1, h, rng, axis="x", ends=("hip", "hip"), door=("-y", 0.5, 2.0, 3.2), footing=0.4)
    for side, places in (("-y", (0.16, 0.84)), ("+x", (0.25, 0.75)), ("+y", (0.2, 0.5, 0.8)), ("-x", (0.75,))):
        for s in places:
            TW.window(ws[side], ws[side].L * s, 1.6, 1.5, 4.6, panes=(2, 6), head="arch", rng=rng)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 0.4, 1.2, "tw_brick_dark")
    cyl(g, (x1 - 1.6, y0 + 2.0, h + 1.0), (x1 - 1.6, y0 + 2.0, h + 4.6), 0.16, "wk_iron", n=8)
    return [x1 - 1.6, y0 + 2.0, h + 4.6]


def stockyard_walls(g, bay, rng):
    """A bay for ore or coal: stone walls on three sides, open towards the furnace (+X), a sleeper kerb at its mouth."""
    x0, y0, x1, y1 = bay
    for (a, b, c, d) in ((x0 - 0.5, y0 - 0.5, x0, y1 + 0.5), (x0 - 0.5, y0 - 0.5, x1, y0), (x0 - 0.5, y1, x1, y1 + 0.5)):
        box(g, a, b, -0.4, c, d, 2.4, "tw_brick")
        box(g, a - 0.06, b - 0.06, 2.4, c + 0.06, d + 0.06, 2.56, "tw_dressing")


def boundary_wall(g, p0, p1, h=2.2, t=0.4, gaps=()):
    (xa, ya), (xb, yb) = p0, p1
    along_x = abs(xb - xa) > abs(yb - ya)
    ln = abs(xb - xa) if along_x else abs(yb - ya)
    sgn = 1 if (xb - xa if along_x else yb - ya) > 0 else -1
    spans, s = [], 0.0
    for a, b in sorted(gaps):
        spans.append((s, a))
        s = b
    spans.append((s, ln))
    for a, b in spans:
        if b - a < 0.2:
            continue
        if along_x:
            box(g, xa + sgn * a, ya - t / 2, -0.3, xa + sgn * b, ya + t / 2, h, "tw_brick")
            box(g, xa + sgn * a, ya - t / 2 - 0.06, h, xa + sgn * b, ya + t / 2 + 0.06, h + 0.14, "tw_dressing")
        else:
            box(g, xa - t / 2, ya + sgn * a, -0.3, xa + t / 2, ya + sgn * b, h, "tw_brick")
            box(g, xa - t / 2 - 0.06, ya + sgn * a, h, xa + t / 2 + 0.06, ya + sgn * b, h + 0.14, "tw_dressing")
        n = max(1, int(round((b - a) / 6.0)))
        for k in range(n + 1):
            f = a + (b - a) * k / n
            px, py = (xa + sgn * f, ya) if along_x else (xa, ya + sgn * f)
            box(g, px - 0.36, py - 0.36, -0.3, px + 0.36, py + 0.36, h + 0.35, "tw_brick")
            box(g, px - 0.42, py - 0.42, h + 0.35, px + 0.42, py + 0.42, h + 0.5, "tw_dressing")


def narrow_track(g, x, y0, y1, rng, gauge=0.6):
    """A tub way on the ground along Y: two light rails on short sleepers."""
    for s in (-1, 1):
        box(g, x + s * gauge / 2 - 0.03, y0, 0.1, x + s * gauge / 2 + 0.03, y1, 0.18, "wk_iron", bottom=True)
    for y in np.arange(y0 + 0.3, y1, 0.85):
        box(g, x - 0.55, y - 0.09, 0.03, x + 0.55, y + 0.09, 0.11, "tk_sleeper", col=tone(rng, 0.12))


def yard_life(g, rng, bh):
    """What fills the yard, so it is a works and not a square of ash: a workshop, setts before the casting shed, the
    moulding sand, tub ways from the bays to the skip, a gallery along the stoves, lamps, iron waiting on the bank."""
    # the workshop and stores between the coal bay and the casting shed: long, low, brick under slate, a smithy chimney
    wx0, wx1, wy0, wy1 = -15.4, -2.6, -17.6, -10.8
    ws, zf = AG.brick_house(g, wx0, wx1, wy0, wy1, 3.8, rng, pitch=32.0, axis="x", ends=("gable", "gable"), door=("-y", 0.5, 2.4, 2.8),
                            windows=(("-y", 0.14), ("-y", 0.3), ("-y", 0.7), ("-y", 0.86), ("+y", 0.2), ("+y", 0.5), ("+y", 0.8), ("+x", 0.5)), win=(1.2, 1.7))
    k = math.tan(math.radians(32.0))
    for x, sgn in ((wx0, -1), (wx1, 1)):
        TW.opoly(g, [(x, wy0, 3.8), (x, wy1, 3.8), (x, (wy0 + wy1) / 2, 3.8 + k * (wy1 - wy0) / 2)], "tw_brick", np.array([sgn, 0, 0.0]))
    TW.chimney(g, wx0 + 1.6, (wy0 + wy1) / 2 + 1.2, 4.0, 7.4, w=0.8, d=0.8, pots=1, rng=rng)
    # setts in front of the casting shed's arches and down to the bank
    x0, y0, x1, y1 = CAST
    box(g, x0 - 1.5, y0 - 4.6, -0.2, x1 + 1.6, y0, 0.07, "tw_setts")
    box(g, 7.5, -20.4, -0.2, 12.5, y0 - 4.6, 0.07, "tw_setts")
    # the moulding sand: a pale heap in a sleeper bay, a barrow's planks
    AG.sleeper_wall(g, (17.2, -10.4), (21.4, -10.4), h=0.8, rng=rng)
    AG.mound(g, 17.3, -10.2, 21.3, -6.4, 1.2, "wk_sand", 131, cell=0.6, run=1.5, walls=("-y",), tone_a=0.06)
    # tub ways from the bays' mouths to the skip pit, a tub on each
    tx = SKIP_FOOT[0] - 1.2
    narrow_track(g, tx, 3.8, 15.0, rng)
    narrow_track(g, tx, -11.0, 0.2, rng)
    AG.tub(g, tx, 8.6, 0.18, load="wk_ore", rng=rng, along="y")
    AG.tub(g, tx, -5.2, 0.18, load="wk_coal", rng=rng, along="y")
    # the gallery along the stoves' fronts near their tops: a red deck on brackets with a rail, a ladder up to it
    gx0, gx1, gy0, gy1, gz = STOVES[0][0] - 2.3, STOVES[-1][0] + 2.6, 12.3, 13.45, 11.6
    box(g, gx0, gy0, gz - 0.14, gx1, gy1, gz, "rd_plank", bottom=True)
    for y in (gy0 + 0.05, gy1 - 0.05):
        box(g, gx0, y - 0.07, gz - 0.38, gx1, y + 0.07, gz - 0.14, "wk_red", bottom=True)
    AG.railing(g, (gx0, gy0 + 0.05, gz), (gx1, gy0 + 0.05, gz), h=1.0, step=1.5, slot="wk_red", w=0.07)
    for cx, cy in STOVES:
        for dxx in (-1.2, 1.2):
            bar(g, (cx + dxx, gy0 + 0.1, gz - 0.3), (cx + dxx, cy - 2.0, gz - 1.9), 0.1, 0.12, "wk_red")
    lx = gx1 - 0.35
    for s in (-1, 1):
        box(g, lx + s * 0.28 - 0.04, 12.0, 0.0, lx + s * 0.28 + 0.04, 12.08, gz + 1.0, "wk_red")
    for z in np.arange(0.4, gz, 0.4):
        box(g, lx - 0.28, 12.0, z, lx + 0.28, 12.08, z + 0.05, "wk_red", bottom=True)
    # lamps where men work at night
    for (x, y) in ((-1.0, -9.6), (22.0, -11.6), (-18.6, -2.6), (11.5, 8.6), (-20.5, -19.6)):
        TW.street_lamp(g, x, y, h=3.8)
    # iron waiting on the bank by the crane, a hand cart
    iron_stack(g, 21.0, -22.1, 5, rng, size=1.9, z0=bh + 0.02)
    iron_stack(g, 18.4, -22.1, 3, rng, size=1.9, z0=bh + 0.02)
    iron_stack(g, 15.8, -22.1, 7, rng, size=1.9, z0=bh + 0.02)


@part("wk_ironworks")
def ironworks():
    g = C.Geo()
    rng = np.random.default_rng(111)
    # the yard: ash, lighter along the ways between the bank, the bays and the iron yard
    way = lambda x, y: (max(0.0, 0.6 - abs(y + 19.3) / 3.0) + max(0.0, 0.5 - abs(x + 18.0) / 4.0) + (0.3 if x > 21 else 0.0)
                        + 0.25 * math.sin(x * 0.31 + 1.0) * math.sin(y * 0.27) - (0.4 if y > 8 else 0.0))
    WK.ground_patch(g, -31.6, -20.6, 31.6, 23.6, 51, slot="wk_cinder", cell=1.9, rough=0.06, light=way)
    # the loading bank along -Y: stone faced, a plank top, ramps at both ends (as the sawmill's)
    by0, by1, bh = -23.7, -20.4, 1.1
    box(g, -28.0, by0, -0.4, 28.0, by1, bh - 0.1, "tw_stone")
    box(g, -28.0, by0 - 0.06, bh - 0.12, 28.0, by1, bh, "tw_dressing")
    box(g, -28.0, by0 + 0.6, bh, 28.0, by1, bh + 0.02, "rd_plank")
    for x, s in ((-28.0, -1), (28.0, 1)):
        TW.opoly(g, [(x, by0, bh), (x, by1, bh), (x + s * 3.0, by1, 0.0), (x + s * 3.0, by0, 0.0)], "tw_stone", np.array([s, 0, 1.0]))
        TW.opoly(g, [(x, by0, bh), (x + s * 3.0, by0, 0.0), (x, by0, 0.0)], "tw_stone", np.array([0, -1, 0.0]))
        TW.opoly(g, [(x, by1, bh), (x + s * 3.0, by1, 0.0), (x, by1, 0.0)], "tw_stone", np.array([0, 1, 0.0]))
    furnace(g, rng)
    hoist(g, rng)
    for cx, cy in STOVES:
        stove(g, cx, cy, rng)
    # the mains: cold gas from the dust catcher along the stoves' fronts, hot blast low down to the bustle pipe
    pipe(g, [(DUST[0], DUST[1] + 1.3, 8.6), (DUST[0], 12.9, 8.6), (STOVES[0][0], 12.9, 8.6)], 0.34)
    for cx, cy in STOVES:
        g.cylinder((cx, 12.9, 8.6), (cx, cy - 2.0, 8.6), 0.26, "wk_stove", n=10)
        g.cylinder((cx, 12.5, 2.8), (cx, cy - 2.0, 2.8), 0.3, "wk_stove", n=10)
    pipe(g, [(STOVES[0][0], 12.5, 2.8), (FUR[0], 12.5, 2.8), (FUR[0], FUR[1] + 4.45, 2.8), (FUR[0], FUR[1] + 4.3, 5.6)], 0.4)
    for x in (-7.0, -1.0, 3.6):
        box(g, x - 0.12, 12.78, 0.0, x + 0.12, 13.02, 8.3, "wk_red")
    # the stoves' flue along the back to the chimney, and the chimney: the age's landmark
    box(g, STOVES[0][0], 17.7, -0.3, SMOKE[0], 18.9, 1.1, "tw_brick")
    box(g, STOVES[0][0], 17.6, 1.1, SMOKE[0], 19.0, 1.25, "tw_dressing")
    AG.round_chimney(g, SMOKE[0], SMOKE[1], SMOKE[2], r0=1.75, r1=1.0, plinth=2.2, plinth_h=3.6, bands=(9.0, 14.0, 19.0, 24.0), n=20)
    exhaust = engine_house(g, rng)
    cast_house(g, rng)
    # the stockyards' walls and the skip's loading floor between them
    stockyard_walls(g, ORE_BAY, rng)
    stockyard_walls(g, COAL_BAY, rng)
    yard_life(g, rng, bh)
    # the wall round the back and the sides, gate piers at the yard's cart gate
    boundary_wall(g, (-31.5, 23.5), (31.5, 23.5))
    boundary_wall(g, (-31.5, 23.5), (-31.5, 22.3))
    boundary_wall(g, (31.5, 23.5), (31.5, 9.6), gaps=((5.0, 9.0),))
    # the office and a water tank on a brick tower in the back corner
    WK.office(g, 24.6, 11.6, 29.4, 15.4, rng)
    tx, ty = 27.4, 20.2
    g.lathe([(1.5, -0.3), (1.4, 5.2)], "tw_brick", axis="z", center=(tx, ty, 0), n=16, cap0=False, cap1=False)
    g.lathe([(1.55, 5.2), (1.95, 5.5), (1.95, 7.6), (1.2, 8.2), (0.0, 8.5)], "wk_stove", axis="z", center=(tx, ty, 0), n=16, cap0=False, cap1=False)
    for z in (5.6, 6.5, 7.4):
        hoop(g, tx, ty, 1.99, z, h=0.12, n=16)
    # on the bank: barrels, a few bars waiting by the crane, bollards
    for k in range(4):
        TW.barrel(g, -8.0 + k * 0.8, -21.4, h=0.9, r=0.3)
    for k in range(3):
        g.box((-14.0 + k * 0.7, -21.6, bh + 0.3), (0.55, 0.4, 0.5), "vh_sack", yaw=float(rng.uniform(-0.2, 0.2)), col=tone(rng))
    AG.META["wk_ironworks"] = {
        "origin": "the centre of the 4 x 3 footprint on the ground; ore and coal in at -X, iron out at +X, the loading bank along -Y",
        "smoke": [list(SMOKE)], "smoke_name": "wk_ironworks.smoke", "glow": [list(GLOW)], "glow_name": "wk_ironworks.glow",
        "points": {"smoke": list(SMOKE), "glow": list(GLOW), "top": list(TOP), "exhaust": AG.r3(exhaust), "skip": AG.r3(SKIP_FOOT), "crane": list(CRANE)},
        "parts": {"wk_ironworks_skip": {"slides": AG.r3(SKIP_TRAVEL), "note": "in place at the foot; offset = t x slides"},
                  "crane": {"at": list(CRANE), "out_deg": -90, "rest_deg": 60}}}
    return g


@part("wk_ironworks_skip", origin="as wk_ironworks (in place, at the foot of the incline): slides by t x (13.0, 0, 16.4)", slides=[13.0, 0.0, 16.4])
def skip():
    """The skip car, standing on the incline at its foot: a red tub on four wheels, heaped with ore and coal."""
    g = C.Geo()
    ln, u, n = hoist_frame()
    Y = np.array([0.0, 1.0, 0.0])
    sub = C.Geo()
    for a in (-0.6, 0.6):
        for e in (-1, 1):
            sub.cylinder((a, e * 0.78, 0.22), (a, e * 0.92, 0.22), 0.22, "wk_iron", n=10)
        sub.cylinder((a, -0.8, 0.22), (a, 0.8, 0.22), 0.06, "wk_iron", n=6)
    sub.box((0, 0, 0.4), (1.7, 1.3, 0.12), "wk_iron")
    lo = [np.array([sx * 0.8, sy * 0.6, 0.46]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    hi = [np.array([sx * 1.0 + 0.25, sy * 0.72, 1.4]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    sub.prism(lo, hi, "wk_red", cap_hi=False)
    for zz, f in ((0.7, 0.26), (1.3, 0.9)):
        sub.box((0.25 * f, 0, zz), (1.6 + 0.4 * f + 0.06, 1.2 + 0.24 * f + 0.06, 0.07), "wk_iron")
    AG.mound(sub, -0.7, -0.68, 1.2, 0.68, 0.34, "wk_ore", 31, cell=0.3, run=0.4, z0=1.28, lumps=16, lump_r=(0.08, 0.14), tint=AG.ore_tint, tone_a=0.22)
    sub.box((1.15, 0, 1.5), (0.1, 0.9, 0.1), "wk_iron")                               # the bail the rope pulls on
    g.extend(sub, xf=lambda p: SKIP_FOOT + u * p[0] + Y * p[1] + n * (p[2] - 0.1))
    return g


def bay_fill(bay, slot, level, seed, tint=None):
    g = C.Geo()
    x0, y0, x1, y1 = bay
    spec = {0: None, 1: (0.4, 0.9, 40), 2: (0.6, 1.7, 80), 3: (0.8, 2.5, 120), 4: (1.0, 3.3, 170)}[level]
    if spec is None:
        # an empty bay: its swept floor, darker or redder where the stuff lay
        WK.ground_patch(g, x0 + 0.2, y0 + 0.2, x1 - 1.0, y1 - 0.2, seed, slot=slot, z=0.04, cell=1.8, rough=0.3)
        return g
    f, h, lumps = spec
    AG.mound(g, x0, y0, x0 + (x1 - x0) * f, y1, h, slot, seed + level, cell=0.7, run=h * 1.3, walls=("-x", "-y", "+y"), lumps=lumps, lump_r=(0.13, 0.28),
             tint=tint, tone_a=0.3 if tint is None else 0.22)
    return g


def iron_stack(g, cx, cy, layers, rng, size=2.1, bw=0.21, bh=0.13, z0=0.0, bearers=True):
    """Iron bars stacked crosswise, layer on layer, on two timber bearers."""
    z = z0
    if bearers:
        for s in (-0.6, 0.6):
            box(g, cx - size / 2, cy + s * size / 2 - 0.1, z, cx + size / 2, cy + s * size / 2 + 0.1, z + 0.16, "wk_sticker", col=tone(rng, 0.12))
        z += 0.16
    n = int(size / (bw + 0.05))
    pitch = size / n
    for l in range(layers):
        for k in range(n):
            a = -size / 2 + (k + 0.5) * pitch
            c = tone(rng, 0.16)
            c = (c[0] * 0.97, c[1], c[2] * 1.05)
            off = float(rng.uniform(-0.04, 0.04))
            if l % 2 == 0:
                box(g, cx + a - bw / 2, cy - size / 2 + off, z, cx + a + bw / 2, cy + size / 2 + off, z + bh, "gd_iron", col=c, bottom=False)
            else:
                box(g, cx - size / 2 + off, cy + a - bw / 2, z, cx + size / 2 + off, cy + a + bw / 2, z + bh, "gd_iron", col=c, bottom=False)
        z += bh + 0.004
    return z


def yard_places():
    x0, y0, x1, y1 = IRON_YARD
    return [(x, y) for y in np.arange(y0 + 1.6, y1 - 1.0, 3.05) for x in (x0 + 1.5, x0 + 4.3, x0 + 7.1)]


def iron_yard(level):
    g = C.Geo()
    rng = np.random.default_rng(210 + level)
    places = yard_places()
    n_full = {0: 0, 1: 5, 2: 11, 3: 18, 4: len(places)}[level]
    for i, (x, y) in enumerate(places):
        if i < n_full:
            layers = int(rng.integers(*{1: (2, 5), 2: (4, 8), 3: (6, 11), 4: (9, 15)}[level]))
            iron_stack(g, x, y, layers, rng)
        else:
            for s in (-0.6, 0.6):
                box(g, x - 1.05, y + s * 1.05 - 0.1, 0.0, x + 1.05, y + s * 1.05 + 0.1, 0.16, "wk_sticker", col=tone(rng, 0.12))
    return g


for _lv in range(5):
    AG.PARTS[f"wk_ironworks_ore_{_lv}"] = (lambda lv=_lv: bay_fill(ORE_BAY, "wk_ore", lv, 600, tint=AG.ore_tint))
    AG.PARTS[f"wk_ironworks_coal_{_lv}"] = (lambda lv=_lv: bay_fill(COAL_BAY, "wk_coal", lv, 620))
    AG.PARTS[f"wk_ironworks_iron_{_lv}"] = (lambda lv=_lv: iron_yard(lv))
    for _f in ("ore", "coal", "iron"):
        AG.META[f"wk_ironworks_{_f}_{_lv}"] = {"origin": "as wk_ironworks (in place)", "level": _lv}


# ------------------------------------------------------------------ iron on a wagon, on a platform, as goods models

@part("veh_load_iron", origin="as veh_wagon_log (the middle of the vehicle on the rail top); draw at the bolster wagon's transform")
def load_iron():
    """Long iron bars on the bolster wagon: four layers between the stanchions, timber packing, two chains over."""
    g = C.Geo()
    rng = np.random.default_rng(64)
    z = 1.225
    n, bw, bh = 8, 0.2, 0.115
    for l in range(4):
        for k in range(n - (1 if l == 3 else 0)):
            y = -(n - 1) * (bw + 0.03) / 2 + k * (bw + 0.03) + (0.115 if l == 3 else 0.0)
            c = tone(rng, 0.16)
            x0, x1 = -3.3 + float(rng.uniform(-0.12, 0.12)), 3.3 + float(rng.uniform(-0.12, 0.12))
            box(g, x0, y - bw / 2, z, x1, y + bw / 2, z + bh, "gd_iron", col=(c[0] * 0.97, c[1], c[2] * 1.05), bottom=True)
        z += bh + 0.004
        if l == 1:
            for x in (-2.6, 0.0, 2.6):
                box(g, x - 0.06, -0.95, z, x + 0.06, 0.95, z + 0.05, "wk_sticker", bottom=True)
            z += 0.05
    for x in (-1.3, 1.3):
        for (ya, za), (yb, zb) in zip([(-1.12, 1.3), (-0.98, z + 0.02), (0.98, z + 0.02)], [(-0.98, z + 0.02), (0.98, z + 0.02), (1.12, 1.3)]):
            bar(g, (x, ya, za), (x, yb, zb), 0.035, 0.035, "vh_iron")
    return g


def goods_iron(size):
    g = C.Geo()
    rng = np.random.default_rng(160 + size)
    PZ = WK.PZ
    if size == 1:
        iron_stack(g, 1.5, 4.6, 3, rng, size=1.7, z0=PZ)
    elif size == 2:
        iron_stack(g, 1.5, 4.6, 7, rng, size=1.7, z0=PZ)
        iron_stack(g, 3.45, 4.6, 3, rng, size=1.7, z0=PZ)
    else:
        iron_stack(g, 1.5, 3.9, 9, rng, size=1.7, z0=PZ)
        iron_stack(g, 3.45, 3.9, 7, rng, size=1.7, z0=PZ)
        iron_stack(g, 2.4, 5.9, 5, rng, size=1.7, z0=PZ)
    return g


for _s in (1, 2, 3):
    AG.PARTS[f"st_goods_iron_{_s}_l"] = (lambda s=_s: goods_iron(s))
    AG.PARTS[f"st_goods_iron_{_s}_r"] = (lambda s=_s: WK.mirror(goods_iron(s)))
    AG.META[f"st_goods_iron_{_s}_l"] = AG.META[f"st_goods_iron_{_s}_r"] = {
        "origin": "the platform tile's centre on the formation, +X along the station; authored on the front-left half (_r mirrored)"}


@part("gd_ore", origin=WK.GD_ORIGIN)
def gd_ore():
    g = C.Geo()
    WK.plinth(g)
    rng = np.random.default_rng(206)
    g.lathe([(0.66, 0.115), (0.5, 0.3), (0.26, 0.5), (0.0, 0.58)], "wk_ore", axis="z", n=14, cap0=False, cap1=False)
    for k in range(90):
        a = float(rng.uniform(0, 2 * math.pi))
        rr = float(np.sqrt(rng.uniform(0, 1))) * 0.62
        z = 0.12 + 0.46 * (1 - rr / 0.66) ** 0.8
        t = float(rng.uniform(0.8, 1.2))
        m = AG.ore_tint(rng)
        AG.lump(g, (rr * math.cos(a), rr * math.sin(a), z + 0.03), float(rng.uniform(0.07, 0.13)), "wk_ore", (t * m[0], t * m[1], t * m[2]), rng)
    return g


@part("gd_iron", origin=WK.GD_ORIGIN)
def gd_iron():
    """Iron bars stacked crosswise in four layers: the stock's iron."""
    g = C.Geo()
    WK.plinth(g)
    rng = np.random.default_rng(204)
    iron_stack(g, 0.0, 0.0, 5, rng, size=1.04, bw=0.17, bh=0.11, z0=0.12, bearers=False)
    return g


# ------------------------------------------------------------------ the stock tray's piles (n4-stock, 2026-11-23)
# The goods as they lie in a well of the stock tray (art/2d/ui3/res_late, res_yard): one pile per good in three sizes,
# little, some, much, on no plinth, inside x and y -0.85 .. 0.85. The pictures of one good share the frame of its
# largest (capture.py, pile_<good>_<n>), so a pile is visibly larger when there is more.

PILE_ORIGIN = "the middle of the pile's footprint on the ground; the pile inside x and y -0.85 .. 0.85"


def pile_timber(size):
    g = C.Geo()
    rng = np.random.default_rng(320 + size)
    if size == 1:
        WK.plank_stack(g, 0.0, 0.0, 1.3, 0.5, 3, rng)
    elif size == 2:
        WK.plank_stack(g, 0.0, 0.0, 1.5, 1.0, 7, rng)
    else:
        WK.plank_stack(g, 0.0, -0.4, 1.6, 0.75, 12, rng)
        WK.plank_stack(g, 0.05, 0.42, 1.6, 0.75, 9, rng)
    return g


def pile_coal(size):
    g = C.Geo()
    rng = np.random.default_rng(330 + size)
    r, h, n = ((0.42, 0.2, 70), (0.62, 0.38, 170), (0.84, 0.62, 340))[size - 1]
    heap = C.Geo()
    TW.ico(heap, (0, 0, 0.0), r * 0.92, "gd_coal", col=(0.8, 0.8, 0.8), squash=h / r, rng=rng, jitter=0.12, sub=1)
    g.extend(heap, xf=lambda p: np.array([p[0], p[1], max(p[2], 0.0)]))
    for k in range(n):                      # lumps over the heap, each its own tone: coal reads as lumps, not a dome
        a = float(rng.uniform(0, 2 * math.pi))
        rr = float(np.sqrt(rng.uniform(0, 1))) * r
        z = h * math.sqrt(max(0.0, 1 - (rr / r) ** 2))
        AG.lump(g, (rr * math.cos(a), rr * math.sin(a), z), float(rng.uniform(0.06, 0.11)), "gd_coal", WK.tone(rng, 0.45), rng)
    return g


def pile_iron(size):
    g = C.Geo()
    rng = np.random.default_rng(340 + size)
    if size == 1:
        iron_stack(g, 0.0, 0.0, 2, rng, size=0.9, bw=0.17, bh=0.11)
    elif size == 2:
        iron_stack(g, 0.0, 0.0, 4, rng, size=1.25, bw=0.17, bh=0.11)
    else:
        iron_stack(g, 0.0, 0.0, 8, rng, size=1.6, bw=0.17, bh=0.11)
    return g


for _s in (1, 2, 3):
    for _k, _fn in (("timber", pile_timber), ("coal", pile_coal), ("iron", pile_iron)):
        AG.PARTS[f"gd_pile_{_k}_{_s}"] = (lambda s=_s, fn=_fn: fn(s))
        AG.META[f"gd_pile_{_k}_{_s}"] = {"origin": PILE_ORIGIN}


@part("gd_pile_store", origin=PILE_ORIGIN)
def gd_pile_store():
    """A small open goods store: a boarded shed with a slate roof, its front (+Y, towards the pictures' camera) open,
    crates, a barrel and sacks inside and before it. The tray's last well, for every good that is not in the tray."""
    g = C.Geo()
    rng = np.random.default_rng(350)
    X0, X1, Y0, Y1, ze = -0.85, 0.85, -0.5, 0.45, 0.78
    box(g, X0, Y0, 0.0, X1, Y1, 0.05, "wk_sticker", col=(0.9, 0.9, 0.9), bottom=True)          # the floor
    box(g, X0, Y0, 0.05, X1, Y0 + 0.06, ze, "tw_board", bottom=True)                           # the back
    for x in (X0, X1 - 0.06):                                                                   # the sides
        box(g, x, Y0 + 0.06, 0.05, x + 0.06, Y1 - 0.2, ze, "tw_board", bottom=True)
    for x in (X0, -0.035, X1 - 0.07):                                                           # the front posts
        box(g, x, Y1 - 0.07, 0.05, x + 0.07, Y1, ze, "tw_timber", bottom=True)
    box(g, X0, Y1 - 0.07, ze - 0.08, X1, Y1, ze, "tw_timber", bottom=True)                      # the lintel
    TW.roof(g, X0, X1, Y0, Y1, ze, 30.0, axis="x", over=0.1, og=0.1, thick=0.06, gutter=False, rng=rng)
    crates = ((-0.55, -0.2, 0.05, 0.34), (-0.15, -0.22, 0.05, 0.3), (-0.55, -0.22, 0.39, 0.28), (0.5, 0.75, 0.0, 0.3), (0.12, 0.68, 0.0, 0.24))
    for (cx, cy, zb, sz) in crates:
        box(g, cx - sz / 2, cy - sz / 2, zb, cx + sz / 2, cy + sz / 2, zb + sz * 0.85, "wk_plank", col=WK.warm(rng, 0.14), bottom=True)
        for t in (0.25, 0.75):                                                                    # the crate's battens
            box(g, cx - sz / 2 - 0.01, cy - sz / 2 - 0.01, zb + sz * 0.85 * t - 0.02, cx + sz / 2 + 0.01, cy + sz / 2 + 0.01, zb + sz * 0.85 * t + 0.02, "wk_sticker")
    g.cylinder((0.42, -0.2, 0.05), (0.42, -0.2, 0.5), 0.16, "tw_timber", n=14)                 # a barrel
    for (sx, sy) in ((-0.45, 0.72), (-0.2, 0.8)):                                              # sacks before it
        TW.ico(g, (sx, sy, 0.15), 0.15, "wk_sawdust", col=WK.warm(rng, 0.1), squash=1.1, rng=rng, jitter=0.1, sub=1)
    return g


# ------------------------------------------------------------------ export and review

MINE = [k for k in AG.PARTS if k not in _before]


def export_all(only=None):
    for name in MINE:
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        g = AG.PARTS[name]()
        C.export_asset(g.to_object(name), name, dict(AG.META.get(name, {})))


def review(quick=False):
    """The ironworks with a station's track along its bank, an ore and coal train and an iron train, a pit and a mine
    beyond for the family at 40 tiles."""
    import review as R
    out = os.path.join(C.OUT, "age")
    C.clear_scene()
    AG._cache.clear()
    WK._cache.clear()
    h = lambda px, py: 0
    R.ground(-16, -14, 34, 28, h)
    put = AG.put
    put("wk_ironworks", 0.0, 0.0)
    put("wk_ironworks_ore_3", 0.0, 0.0)
    put("wk_ironworks_coal_4", 0.0, 0.0)
    put("wk_ironworks_iron_3", 0.0, 0.0)
    put("wk_ironworks_skip", *(SKIP_TRAVEL * 0.55))
    AG.put_crane(0.0, 0.0, CRANE, -90.0, drop=2.8, load="iron")
    # the pit and the mine, six tiles off
    put("wk_pit", -7.0 * T, 3.0 * T)
    put("wk_pit_coal_3", -7.0 * T, 3.0 * T)
    put("wk_pit_wheel", -7.0 * T + AG.PIT_WHEEL[0], 3.0 * T + AG.PIT_WHEEL[1], AG.PIT_WHEEL[2])
    put("wk_mine", 7.0 * T, 4.0 * T)
    put("wk_mine_ore_3", 7.0 * T, 4.0 * T)
    put("wk_mine_tub", 7.0 * T, 4.0 * T)
    put("wk_sawmill", 0.0, 6.0 * T)
    put("wk_sawmill_timber_3", 0.0, 6.0 * T)
    WK.forest(-250.0, -200.0, -150.0, 200.0, 5, density=0.25)
    WK.forest(-140.0, 130.0, 240.0, 210.0, 6, density=0.2)
    line = [(x, -2.0) for x in range(-9, 12)]
    R.place(R.layout([line], h))
    y = -2.0 * T
    for i, (kind, load) in enumerate((("veh_wagon_empty", "veh_load_ore"), ("veh_wagon_empty", "veh_load_ore"), ("veh_wagon_empty", "veh_load_coal"),
                                      ("veh_wagon_empty", "veh_load_coal"), ("veh_wagon_log", "veh_load_iron"), ("veh_wagon_log", "veh_load_iron"),
                                      ("veh_wagon_log", None))):
        AG.wagon(kind, load, -20.0 + i * 8.0, y, 0.0)
    for i, k in enumerate(["st_goods_iron_1_l", "st_goods_iron_2_l", "st_goods_iron_3_l", "st_goods_ore_2_l", "st_goods_coal_2_l"]):
        put(k, (-2.0 + i) * T, -4.5 * T)
    for i, k in enumerate(["gd_ore", "gd_iron", "gd_coal"]):
        put(k, 4.0 * T + i * 2.6, -4.5 * T)
    for lv in range(5):
        put(f"wk_ironworks_iron_{lv}", -70.0 + lv * 14.0, -7.5 * T)
        put(f"wk_ironworks_ore_{lv}", 30.0 + lv * 14.0, -8.5 * T)
    C.review_world(sun_el=38.0, sun_az=140.0)
    shots = [("iron_12", (0.0, 0.0, 4.0), 12 * T, -30.0), ("iron_6", (0.0, -2.0, 6.0), 6.5 * T, -30.0), ("iron_40", (0.0, 2.0 * T, 0.0), 40 * T, -30.0),
             ("iron_back_6", (0.0, 0.0, 6.0), 6.5 * T, 150.0), ("iron_east_6", (0.0, 0.0, 6.0), 6.5 * T, 60.0), ("iron_west_6", (0.0, 0.0, 6.0), 6.5 * T, -120.0),
             ("iron_cast_3", (10.0, -8.0, 3.0), 2.6 * T, -30.0), ("iron_train_3", (0.0, -2.0 * T, 2.0), 3.6 * T, -30.0),
             ("iron_goods", (0.5 * T, -4.5 * T, 1.5), 5.0 * T, -30.0), ("iron_icons", (4.0 * T + 2.6, -4.5 * T, 0.5), 9.0, -30.0),
             ("iron_levels", (-42.0, -7.5 * T, 1.0), 5.5 * T, -30.0)]
    if quick:
        shots = shots[:3]
    AG.shoot(out, shots)


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review(quick="quick" in argv)
