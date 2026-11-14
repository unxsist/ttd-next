"""guideway_station_a: the 2050 station on the maglev line (docs/art/asset-contract.md, "The 2050 proof kit").

    tools/buildpc/bl.sh railstruct art/blender/railstruct/guideway.py [--norender] [--nomask]

A regional station of 2050 built at the edge of a 1905 market town, fifteen years in use. An elevated straight run of
96 m: two side platforms at the train's floor height, a long canopy of glulam ribs on steel struts under photovoltaic
glass, platform edge screens with gates at the train's doors, a stair and a lift on each side down to two concourse
pavilions under the platforms (timber, glass, a flowering roof garden), and a forecourt in front: bicycle racks, a
shuttle bay with a shelter, a cafe's tables, planters, lamps.

Frame: the line runs along Y; x = 0 is the guideway's axis; z = 0 is the RUNNING SURFACE (the top of the beam), in the
middle of the station. The ground is at z = -9.0 (the default running height). The concourse's front faces -Y.
The guideway itself is not part of this asset: the engine lays its beams (`guideway_beam_16m_bare`, deck 2.80 m wide)
and pylons (every 16 m: y = -48, -32, ... +48) through it, and nothing here stands in their way.

Numbers from the train (rolling stock artist, 14 November): floor and door sill at z = +1.00, body half width 1.72,
skirts out to 1.78 beside the beam, six doors a side at y = -29.7, -18.2, -6.2, +6.2, +18.2, +29.7 when a three-car set
(76.8 m) stands centred. So the platform top is z = +1.00, its nosing reaches x = 1.80, and nothing else of the station
is nearer the axis than 1.94.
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

C, FLR, TB, GL, ST, PV = "m_stone_concrete", "m_paving_2050", "m_timber_boards", "glass_window", "m_steel", "m_solar"
GLC = "glass_clear"              # every sheet of glass here is one you see through
G = -9.0                         # the ground
FLOOR = 1.00                     # platform top = the train's floor
EDGE, STRUCT, BACK = 1.80, 1.94, 6.50        # nosing, nearest structure, back of the platform
PY = 45.0                        # half length of the platforms
DOORS = (-29.7, -18.2, -6.2, 6.2, 18.2, 29.7)
COLS_Y = (-40.0, -24.0, -8.0, 8.0, 24.0, 40.0)   # the platforms' own columns: between the guideway's pylons
RIBS = [-36.0 + 8.0 * k for k in range(10)]
SPAN, ZS, ZC = 8.4, FLOOR + 4.7, FLOOR + 6.9     # canopy: half span, springing, crown (top of the ribs)
R_ARC = (SPAN ** 2 + (ZC - ZS) ** 2) / (2 * (ZC - ZS))
CAN_Y = 38.0
ST_X0, ST_X1 = 6.75, 9.15        # the stairs, outside the platforms
ST_FOOT, TREAD, NSTEP = -21.5, 0.30, 31
RISER = (FLOOR - G) / (2 * NSTEP)
LIFT = (6.9, 9.5, -24.8, -22.2)
PAV = (2.9, 10.5, -38.5, -22.0, 4.4)             # the pavilions: x0, x1, y0, y1, height

CONC = (0.78, 0.78, 0.77)      # under white, so lime bloom has somewhere to go
FLOOR_T, FLOOR_OUT = (0.84, 0.84, 0.84), (0.70, 0.69, 0.67)
GLULAM, CLAD = (0.95, 0.78, 0.56), (0.92, 0.90, 0.86)
PAINT, DARK, STAINLESS = (0.40, 0.41, 0.41), (0.035, 0.037, 0.040), (0.50, 0.50, 0.50)
PV_T = (0.012, 0.016, 0.028)
YELLOW = (0.50, 0.38, 0.08)
RUSTY = (0.20, 0.085, 0.040)
ZINC = (0.20, 0.21, 0.22)
GALV = (0.42, 0.43, 0.44)
MOSS = (0.075, 0.105, 0.022)
SEDUM = [(0.10, 0.13, 0.05), (0.17, 0.10, 0.06), (0.07, 0.11, 0.05)]
GRASS = [(0.20, 0.20, 0.07), (0.32, 0.27, 0.11), (0.10, 0.16, 0.05), (0.26, 0.20, 0.09)]
STICK = [(0.50, 0.09, 0.07), (0.62, 0.50, 0.05), (0.05, 0.17, 0.42), (0.66, 0.66, 0.64), (0.04, 0.04, 0.04), (0.09, 0.38, 0.17), (0.58, 0.25, 0.50), (0.60, 0.32, 0.06)]
LEAF = [(0.030, 0.070, 0.022), (0.045, 0.090, 0.028), (0.070, 0.110, 0.035)]
DEAD = [(0.16, 0.10, 0.04), (0.11, 0.07, 0.03), (0.20, 0.14, 0.05)]


def arc_z(x):
    return ZC - R_ARC + math.sqrt(R_ARC ** 2 - x * x)


def arc_len(x):
    return R_ARC * math.asin(x / R_ARC)


def roof_frame(x):
    """A frame lying on the canopy at x: local x down the roof's own slope direction (+X side up or down as it falls),
    y along the station, z out of the roof. Origin on the ribs' top line."""
    ph = math.atan2(-x, math.sqrt(R_ARC ** 2 - x * x))
    return rs.frame_axes((x, 0.0, arc_z(x)), (math.cos(ph), 0.0, math.sin(ph)), (0.0, 1.0, 0.0), (-math.sin(ph), 0.0, math.cos(ph)))


def cells_plain(g, mat, a, b, z0, z1, toward, tint, cx=0.35, cz=0.45):
    """A wall face in cells, so stains and damp have vertices to live on."""
    (ax, ay), (bx, by) = a, b
    n = max(1, int(round(math.hypot(bx - ax, by - ay) / cx)))
    m = max(1, int(round((z1 - z0) / cz)))
    for i in range(n):
        p0 = (ax + (bx - ax) * i / n, ay + (by - ay) * i / n)
        p1 = (ax + (bx - ax) * (i + 1) / n, ay + (by - ay) * (i + 1) / n)
        for j in range(m):
            za, zb = z0 + (z1 - z0) * j / m, z0 + (z1 - z0) * (j + 1) / m
            g.poly(mat, [(p0[0], p0[1], za), (p1[0], p1[1], za), (p1[0], p1[1], zb), (p0[0], p0[1], zb)], toward, tint)


def grass(g, c, h, n=14, tint=(0.2, 0.2, 0.07)):
    """A clump of ornamental grass: long blades arching out from one crown (slot foliage_weeds, alpha = sway)."""
    V, F, A = [], [], []
    for _ in range(n):
        a = g.rng.uniform(0, 2 * math.pi)
        hh = h * g.rng.uniform(0.6, 1.1)
        lean = g.rng.uniform(0.15, 0.65) * hh
        w = g.rng.uniform(0.006, 0.013)
        bx, by = c[0] + g.rng.uniform(-0.05, 0.05), c[1] + g.rng.uniform(-0.05, 0.05)
        dx, dy = math.cos(a), math.sin(a)
        px, py = -dy * w, dx * w
        p1 = (bx + dx * lean * 0.35, by + dy * lean * 0.35, c[2] + hh * 0.62)
        p2 = (bx + dx * lean, by + dy * lean, c[2] + hh * (1.0 - 0.3 * lean / hh))
        i0 = len(V)
        V += [(bx - px, by - py, c[2] - 0.02), (bx + px, by + py, c[2] - 0.02), (p1[0] + px * 0.8, p1[1] + py * 0.8, p1[2]), (p1[0] - px * 0.8, p1[1] - py * 0.8, p1[2]), p2]
        F += [(i0, i0 + 1, i0 + 2, i0 + 3), (i0 + 3, i0 + 2, i0 + 4)]
        A += [(0.0, 0.0, 0.5, 0.5), (0.5, 0.5, 1.0)]
    g.add("foliage_weeds", V, F, g.jit(tint, 0.2, 0.1), alpha=A)


def tree(g, c, h=3.2):
    """A small multi-stemmed tree for a planter: three stems, boughs, leaves at their ends."""
    bark = (0.10, 0.085, 0.07)
    c = np.asarray(c, float)
    tips = []
    for k in range(3):
        a = 2.1 * k + g.rng.uniform(-0.3, 0.3)
        top = c + np.array((math.cos(a) * 0.5, math.sin(a) * 0.5, h * g.rng.uniform(0.6, 0.75)))
        tube(g, "m_timber", c + np.array((math.cos(a) * 0.06, math.sin(a) * 0.06, 0.0)), top, 0.032, bark, 6)
        for _ in range(4):
            t = g.rng.uniform(0.45, 1.0)
            base = c + (top - c) * t
            aa = g.rng.uniform(0, 2 * math.pi)
            tip = base + np.array((math.cos(aa) * g.rng.uniform(0.4, 0.9), math.sin(aa) * g.rng.uniform(0.4, 0.9), g.rng.uniform(0.35, 0.95)))
            tube(g, "m_timber", base, tip, 0.013, bark, 5)
            tips.append(tip)
        tips.append(top)
    for tip in tips:
        shrub(g, tip - np.array((0.0, 0.0, 0.18)), g.rng.uniform(0.38, 0.55), g.rng.uniform(0.35, 0.5), n=54, cols=[(0.05, 0.10, 0.03), (0.08, 0.14, 0.04), (0.11, 0.16, 0.05)])


def cup(g, x, y, z):
    """A paper cup somebody left."""
    g.lathe("m_cloth", [(0.0, 0.0), (0.030, 0.0), (0.041, 0.105), (0.0, 0.105)], 8, center=(x, y, z), tint=g.jit((0.58, 0.56, 0.50), 0.1))
    g.lathe("m_cloth", [(0.043, 0.104), (0.043, 0.116), (0.0, 0.120)], 8, center=(x, y, z), tint=(0.10, 0.07, 0.05))


def sticker(g, p, n, col=None, size=None):
    """A sticker on a post, a pane or a door: a small faded patch of colour, 2 mm proud. n is +-x or +-y."""
    n = np.asarray(n, float)
    e1 = np.array((0.0, 1.0, 0.0)) if abs(n[0]) > 0.5 else np.array((1.0, 0.0, 0.0))
    e2 = np.array((0.0, 0.0, 1.0))
    a = g.rng.uniform(-0.35, 0.35)
    e1, e2 = e1 * math.cos(a) + e2 * math.sin(a), -e1 * math.sin(a) + e2 * math.cos(a)
    w, h = (size or (g.rng.uniform(0.035, 0.07), g.rng.uniform(0.03, 0.06)))
    c = np.asarray(p, float) + n * 0.002
    g.poly("m_paint", [tuple(c - e1 * w - e2 * h), tuple(c + e1 * w - e2 * h), tuple(c + e1 * w + e2 * h), tuple(c - e1 * w + e2 * h)], tuple(n),
           g.jit(col or g.rng.choice(STICK), 0.2))


def spikes(g, a, b, z):
    """A strip of pigeon spikes along a ledge from a to b (plan points)."""
    (ax, ay), (bx, by) = a, b
    L = math.hypot(bx - ax, by - ay)
    dx, dy = (bx - ax) / L, (by - ay) / L
    g.box(ST, (min(ax, bx) - 0.012 * abs(dy), min(ay, by) - 0.012 * abs(dx), z), (max(ax, bx) + 0.012 * abs(dy), max(ay, by) + 0.012 * abs(dx), z + 0.006), tint=GALV, grow=False)
    n = int(L / 0.055)
    for i in range(n):
        t = (i + 0.5) / n
        x, y = ax + (bx - ax) * t, ay + (by - ay) * t
        lean = (-0.03, 0.0, 0.03)[i % 3]
        tube(g, ST, (x, y, z + 0.004), (x - dy * lean, y + dx * lean, z + 0.105), 0.0016, GALV, 3)


def poster(g, x, y, z, n, w=1.2, h=1.75, torn=False):
    """A poster case facing n (+-x): a dark frame, and inside it a faded sheet of colour blocks and bars. No words."""
    n = np.asarray(n, float)
    xa, xb = sorted((x, x - n[0] * 0.06))
    g.box(ST, (xa, y - w / 2, z), (xb, y + w / 2, z + h), ch=0.008, tint=DARK)
    xf = x + n[0] * 0.003
    bg = g.jit(g.rng.choice(((0.42, 0.40, 0.34), (0.20, 0.30, 0.38), (0.45, 0.30, 0.16), (0.30, 0.36, 0.24))), 0.15)
    ya, yb, za, zb = y - w / 2 + 0.05, y + w / 2 - 0.05, z + 0.05, z + h - 0.05
    if torn:                                                 # its lower corner has come away
        g.poly("m_paint", [(xf, ya, za), (xf, yb - 0.45, za), (xf, yb, za + 0.5), (xf, yb, zb), (xf, ya, zb)], tuple(n), bg)
        g.poly("m_paint", [(xf, yb - 0.45, za), (xf + n[0] * 0.10, yb - 0.12, za + 0.10), (xf, yb, za + 0.5)], tuple(n), tuple(c * 1.25 for c in bg))
    else:
        g.poly("m_paint", [(xf, ya, za), (xf, yb, za), (xf, yb, zb), (xf, ya, zb)], tuple(n), bg)
    x2 = xf + n[0] * 0.002
    c2 = g.jit(g.rng.choice(STICK), 0.2)
    g.poly("m_paint", [(x2, ya + 0.12, zb - 0.85), (x2, yb - 0.12, zb - 0.85), (x2, yb - 0.12, zb - 0.15), (x2, ya + 0.12, zb - 0.15)], tuple(n), tuple(c * 0.8 + 0.08 for c in c2))
    for r in range(3):
        g.poly("m_paint", [(x2, ya + 0.12, zb - 1.02 - 0.11 * r), (x2, ya + 0.12 + g.rng.uniform(0.4, 0.9), zb - 1.02 - 0.11 * r),
                           (x2, ya + 0.12 + g.rng.uniform(0.4, 0.9), zb - 0.97 - 0.11 * r), (x2, ya + 0.12, zb - 0.97 - 0.11 * r)], tuple(n), (0.10, 0.10, 0.10))


def tube(g, mat, p0, p1, r, tint, seg=8):
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    d = p1 - p0
    d /= np.linalg.norm(d)
    a = np.cross(d, (0, 0, 1.0))
    a = a / np.linalg.norm(a) if np.linalg.norm(a) > 1e-6 else np.array((1.0, 0, 0))
    b = np.cross(d, a)
    vs = [tuple(p + (a * math.cos(2 * math.pi * j / seg) + b * math.sin(2 * math.pi * j / seg)) * r) for p in (p0, p1) for j in range(seg)]
    fs = [(j, (j + 1) % seg, seg + (j + 1) % seg, seg + j) for j in range(seg)] + [tuple(range(seg - 1, -1, -1)), tuple(range(seg, 2 * seg))]
    g.add(mat, vs, fs, tint, smooth=True)


def pane(g, pts, n, mat=GLC, tint=rs.WHITE):
    """A sheet seen from both sides."""
    n = np.asarray(n, float)
    n = n / np.linalg.norm(n)
    g.poly(mat, pts, tuple(n), tint)
    g.poly(mat, [tuple(np.asarray(p, float) - n * 0.005) for p in pts], tuple(-n), tint)          # its other face, 5 mm behind: nothing coincident


def wall(g, a, b, n):
    """The kit's wall frame for the wall from plan point a to b whose outside is n: returns (context, width)."""
    d = (-n[1], n[0])
    a, b = (a, b) if (b[0] - a[0]) * d[0] + (b[1] - a[1]) * d[1] > 0 else (b, a)
    return g.at((a[0], a[1], 0.0), n=(n[0], n[1], 0.0)), math.hypot(b[0] - a[0], b[1] - a[1])


def glazed(g, w, z0, z1, bay=1.5, door=None):
    """A glazed front in a wall frame: dark mullions and rails, a transom at door height, panes; door = the bay that is
    a pair of doors (a middle stile and two pull bars)."""
    n = max(1, int(round(w / bay)))
    bw = w / n
    for i in range(n + 1):
        g.box(ST, (i * bw - 0.03, -0.03, z0), (i * bw + 0.03, 0.10, z1), tint=DARK)
    for (za, zb) in ((z0, z0 + 0.10), (z0 + 2.30, z0 + 2.36), (z1 - 0.08, z1)):
        g.box(ST, (0.0, -0.025, za), (w, 0.095, zb), tint=DARK)
    for i in range(n):
        g.poly(GLC, [(i * bw + 0.03, 0.04, z0 + 0.10), ((i + 1) * bw - 0.03, 0.04, z0 + 0.10), ((i + 1) * bw - 0.03, 0.04, z1 - 0.08), (i * bw + 0.03, 0.04, z1 - 0.08)], (0, -1, 0))
        g.poly(GLC, [(i * bw + 0.03, 0.045, z0 + 0.10), ((i + 1) * bw - 0.03, 0.045, z0 + 0.10), ((i + 1) * bw - 0.03, 0.045, z1 - 0.08), (i * bw + 0.03, 0.045, z1 - 0.08)], (0, 1, 0))
    if door is not None:
        xm = (door + 0.5) * bw
        g.box(ST, (xm - 0.03, -0.035, z0), (xm + 0.03, 0.10, z0 + 2.30), tint=DARK)
        for sgn in (-1, 1):
            g.box(ST, (xm + sgn * 0.12 - 0.015, -0.09, z0 + 0.85), (xm + sgn * 0.12 + 0.015, -0.06, z0 + 1.35), tint=STAINLESS)


def leaves(g, x0, y0, x1, y1, z, n, cols=DEAD, size=0.05, cluster=None):
    """Fallen leaves: small flat blades lying where the wind left them (slot foliage_weeds, no sway)."""
    V, F, A = [], [], []
    for _ in range(n):
        if cluster and g.rng.random() < 0.7:
            cx, cy = cluster[g.rng.randrange(len(cluster))]
            x, y = cx + g.rng.gauss(0, 0.5), cy + g.rng.gauss(0, 0.5)
            x, y = min(max(x, x0), x1), min(max(y, y0), y1)
        else:
            x, y = g.rng.uniform(x0, x1), g.rng.uniform(y0, y1)
        a = g.rng.uniform(0, math.pi)
        s = size * g.rng.uniform(0.6, 1.3)
        dx, dy = math.cos(a) * s, math.sin(a) * s
        i0 = len(V)
        zz = z + 0.012 + g.rng.uniform(0, 0.01)
        V += [(x - dx, y - dy, zz), (x + dy * 0.5, y - dx * 0.5, zz + g.rng.uniform(0, 0.015)), (x + dx, y + dy, zz), (x - dy * 0.5, y + dx * 0.5, zz + g.rng.uniform(0, 0.015))]
        F.append((i0, i0 + 1, i0 + 2, i0 + 3))
        A.append((0.0, 0.0, 0.0, 0.0))
    for k, col in enumerate(cols):
        idx = [i for i in range(len(F)) if i % len(cols) == k]
        if idx:
            g.add("foliage_weeds", V, [F[i] for i in idx], g.jit(col, 0.2), alpha=[A[i] for i in idx])


def shrub(g, c, r, h, n=110, cols=LEAF, flowers=None):
    """A clipped shrub or a mound of perennials: real leaves on a dome; flowers = a colour for a scatter of blooms on top."""
    for k, col in enumerate(cols + ([flowers] if flowers else [])):
        V, F, A = [], [], []
        m = n // len(cols) if k < len(cols) else n // 5
        for _ in range(m):
            th, u = g.rng.uniform(0, 2 * math.pi), g.rng.random() ** 0.6
            ph = u * math.pi / 2 if k < len(cols) else g.rng.uniform(0.0, 0.9)
            rr = r * g.rng.uniform(0.75, 1.05)
            p = np.array((c[0] + rr * math.sin(ph + 0.25) * math.cos(th), c[1] + rr * math.sin(ph + 0.25) * math.sin(th), c[2] + h * math.cos(ph) * g.rng.uniform(0.8, 1.05)))
            a = g.rng.uniform(0, 2 * math.pi)
            e1 = np.array((math.cos(a), math.sin(a), g.rng.uniform(-0.5, 0.5)))
            e2 = np.array((-math.sin(a), math.cos(a), g.rng.uniform(-0.5, 0.5)))
            s = (0.07 if k < len(cols) else 0.04) * g.rng.uniform(0.7, 1.3)
            i0 = len(V)
            V += [tuple(p - e1 * s), tuple(p + e2 * s * 0.6), tuple(p + e1 * s), tuple(p - e2 * s * 0.6)]
            F.append((i0, i0 + 1, i0 + 2, i0 + 3))
            A.append((0.3, 0.5, 0.7, 0.5))
        if F:
            g.add("foliage_weeds", V, F, g.jit(col, 0.15), alpha=A)


def bench(g, x, y, z, along="y", L=2.0):
    """Oak slats on two steel frames, the slats silvered."""
    with g.at((x, y, z), rot_z=0.0 if along == "x" else 90.0):
        for xx in (-L / 2 + 0.25, L / 2 - 0.25):
            g.box(ST, (xx - 0.03, -0.22, 0.0), (xx + 0.03, 0.22, 0.42), tint=DARK)
        for i in range(5):
            yy = -0.22 + 0.11 * i
            g.box(TB, (-L / 2, yy, 0.42), (L / 2, yy + 0.09, 0.46), ch=0.006, tint=g.jit(GLULAM, 0.18))


def bin_(g, x, y, z):
    g.lathe(ST, [(0.0, 0.0), (0.21, 0.0), (0.21, 0.85), (0.19, 0.90), (0.0, 0.90)], 12, center=(x, y, z), tint=g.jit(STAINLESS, 0.1))
    g.lathe(ST, [(0.10, 0.905), (0.0, 0.905)], 8, center=(x, y, z), tint=DARK)


def bike(g, x, y, z, rot, tint):
    """A bicycle left at a rack: two wheels, a diamond frame, bars and a saddle."""
    with g.at((x, y, z), rot_z=rot):
        for wy in (-0.52, 0.52):
            g.lathe(ST, [(0.31, -0.012), (0.335, -0.012), (0.335, 0.012), (0.31, 0.012), (0.31, -0.012)], 14, center=(0.0, wy, 0.335), tint=(0.02, 0.02, 0.02), axis="x")
            g.lathe(ST, [(0.0, -0.02), (0.03, -0.02), (0.03, 0.02), (0.0, 0.02)], 6, center=(0.0, wy, 0.335), tint=STAINLESS, axis="x")
        bb, seat, head, rear, front = (0, -0.05, 0.30), (0, -0.18, 0.80), (0, 0.38, 0.82), (0, -0.52, 0.335), (0, 0.52, 0.335)
        for p0, p1 in ((bb, seat), (bb, head), (seat, head), (bb, rear), (seat, rear), (head, front)):
            tube(g, ST, p0, p1, 0.016, tint, 6)
        tube(g, ST, (-0.24, 0.40, 0.95), (0.24, 0.40, 0.95), 0.012, DARK, 6)
        tube(g, ST, head, (0, 0.40, 0.95), 0.014, DARK, 6)
        g.box(ST, (-0.06, -0.30, 0.86), (0.06, -0.06, 0.90), ch=0.01, tint=(0.02, 0.02, 0.02))
        tube(g, ST, seat, (0, -0.18, 0.87), 0.013, DARK, 6)


# ---------------------------------------------------------------- the platforms

def platform(g, sx):
    def X(a, b):
        return sorted((sx * a, sx * b))

    with g.group("platforms"):
        xa, xb = X(STRUCT, BACK)
        g.box(C, (xa, -PY, FLOOR - 0.34), (xb, PY, FLOOR), tint=CONC)
        na, nb = X(EDGE, STRUCT + 0.03)
        g.box(C, (na, -PY, FLOOR - 0.12), (nb, PY, FLOOR), ch=0.008, tint=CONC)                   # the nosing: the only thing that reaches 1.80
        fa, fb = X(EDGE + 0.02, BACK - 0.02)
        rs.paving(g, fa, -PY + 0.02, fb, PY - 0.02, FLOOR, mat=FLR, tint=FLOOR_T, cell=0.6)
        ta, tb = X(EDGE + 0.36, EDGE + 0.76)                                                     # the warning strip: faded, some tiles since replaced
        y = -PY + 0.3
        while y < PY - 0.6:
            r = g.rng.random()
            if r > 0.04:
                g.box("m_paint", (ta, y + 0.004, FLOOR), (tb, y + 0.596, FLOOR + 0.011), tint=g.jit(YELLOW if r > 0.12 else (0.62, 0.50, 0.14), 0.22, 0.05), skip=("-z",))
            y += 0.6
        for (ua, ub) in ((STRUCT + 0.25, STRUCT + 0.85), (BACK - 0.75, BACK - 0.15)):           # two girders under the slab
            ga, gb = X(ua, ub)
            g.box(C, (ga, -PY, FLOOR - 1.40), (gb, PY, FLOOR - 0.33), tint=CONC)
        for y in COLS_Y:                                                                         # a crosshead on a blade column
            ca, cb = X(STRUCT + 0.10, BACK + 0.15)
            g.box(C, (ca, y - 0.70, FLOOR - 2.30), (cb, y + 0.70, FLOOR - 1.39), ch=0.05, tint=CONC)
            pa, pb = X(3.90, 4.80)
            zc0, zc1 = G - 0.2, FLOOR - 2.29
            for (a_, b_, n_) in (((pa, y - 0.95), (pb, y - 0.95), (0, -1, 0)), ((pb, y - 0.95), (pb, y + 0.95), (1, 0, 0)),
                                 ((pb, y + 0.95), (pa, y + 0.95), (0, 1, 0)), ((pa, y + 0.95), (pa, y - 0.95), (-1, 0, 0))):     # in cells: damp, lime and rust need vertices
                cells_plain(g, C, a_, b_, zc0, zc1, n_, CONC, cx=0.32, cz=0.72)
            xo = sx * 4.80                                                                       # the bearing under the crosshead: a steel shoe, four bolts, rust below it
            for xx in (sx * 3.90, sx * 4.80):
                ba, bb = sorted((xx - 0.012, xx + 0.012))
                g.box("m_iron", (ba - 0.006, y - 0.32, zc1 - 0.26), (bb + 0.006, y + 0.32, zc1 - 0.02), tint=g.jit(RUSTY, 0.2))
                for (dy, dz) in ((-0.24, -0.20), (0.24, -0.20), (-0.24, -0.07), (0.24, -0.07)):
                    g.box("m_iron", (ba - 0.03, y + dy - 0.022, zc1 + dz - 0.022), (bb + 0.03, y + dy + 0.022, zc1 + dz + 0.022), tint=(0.10, 0.05, 0.03))
                g._stains.append((xx, y + g.rng.uniform(-0.2, 0.2), zc1 - 0.26, g.rng.uniform(0.12, 0.22), g.rng.uniform(1.2, 2.8), (0.70, 0.44, 0.26), 0.85))
            for _ in range(2):                                                                   # lime bloom below the joint
                yy = y + g.rng.uniform(-0.8, 0.8)
                g._stains.append((xo, yy, zc1, g.rng.uniform(0.10, 0.22), g.rng.uniform(0.6, 1.6), (1.26, 1.25, 1.22), 0.9))
                g._stains.append((xo - sx * 0.45, y + (0.95 if g.rng.random() < 0.5 else -0.95), zc1, g.rng.uniform(0.10, 0.2), g.rng.uniform(0.5, 1.4), (1.26, 1.25, 1.22), 0.85))
        for sy in (-1, 1):                                                                       # end walls
            ya, yb = sorted((sy * (PY - 0.12), sy * PY))
            g.box(C, (xa, ya, FLOOR), (xb, yb, FLOOR + 1.15), ch=0.01, tint=CONC)
        # the deck's outer edge as the town sees it, in cells: lime bloom at the joints, rust below every fixing, drips
        xf = sx * (BACK + 0.006)
        cells_plain(g, C, (xf, -PY), (xf, PY), FLOOR - 0.34, FLOOR - 0.002, (sx, 0, 0), CONC, cx=0.30, cz=0.34)
        xg = sx * (BACK - 0.144)
        cells_plain(g, C, (xg, -PY), (xg, PY), FLOOR - 1.40, FLOOR - 0.34, (sx, 0, 0), CONC, cx=0.30, cz=0.36)
        for yr in RIBS:                                                                          # under each strut's base plate
            g._stains.append((xf, yr + g.rng.uniform(-0.1, 0.1), FLOOR - 0.02, g.rng.uniform(0.10, 0.2), g.rng.uniform(0.5, 1.3), (0.66, 0.42, 0.25), 0.85))
        yy = -PY + g.rng.uniform(1.0, 3.0)
        while yy < PY - 1.0:                                                                     # joints that weep lime; drips that have left the edge dark
            if g.rng.random() < 0.6:
                g._stains.append((xf, yy, FLOOR - 0.34, g.rng.uniform(0.08, 0.2), g.rng.uniform(0.4, 1.05), (1.27, 1.26, 1.23), 0.9))
            else:
                g._stains.append((xf, yy, FLOOR - 0.02, g.rng.uniform(0.12, 0.3), g.rng.uniform(0.5, 1.3), (0.55, 0.56, 0.52), 0.8))
            yy += g.rng.uniform(1.4, 4.2)
    with g.group("screens"):
        xs = sx * (EDGE + 0.16)
        gates = [(d - 0.95, d + 0.95) for d in DOORS]
        cuts = [-PY + 0.25] + [v for gt in gates for v in gt] + [PY - 0.25]
        for i in range(0, len(cuts), 2):
            ya, yb = cuts[i], cuts[i + 1]
            n = max(1, int(round((yb - ya) / 2.3)))
            for k in range(n + 1):
                y = ya + (yb - ya) * k / n
                g.box(ST, (xs - 0.03, y - 0.03, FLOOR), (xs + 0.03, y + 0.03, FLOOR + 1.55), tint=g.jit(STAINLESS, 0.08))
            for k in range(n):
                y0, y1 = ya + (yb - ya) * k / n + 0.04, ya + (yb - ya) * (k + 1) / n - 0.04
                pane(g, [(xs, y0, FLOOR + 0.12), (xs, y1, FLOOR + 0.12), (xs, y1, FLOOR + 1.46), (xs, y0, FLOOR + 1.46)], (1, 0, 0))
            g.box(ST, (xs - 0.025, ya, FLOOR + 1.50), (xs + 0.025, yb, FLOOR + 1.56), tint=g.jit(STAINLESS, 0.08))
        g._iron = True
        for k, (ya, yb) in enumerate(gates):                                                     # a gate at every door of the train
            for y in (ya, yb):
                g.box("m_paint", (xs - 0.06, y - 0.06, FLOOR), (xs + 0.06, y + 0.06, FLOOR + 2.32), ch=0.01, tint=PAINT)
            g.box("m_paint", (xs - 0.07, ya - 0.06, FLOOR + 2.32), (xs + 0.07, yb + 0.06, FLOOR + 2.50), ch=0.01, tint=PAINT)
            la, lb = sorted((xs + sx * 0.072, xs + sx * 0.082))
            g.box("emit_led", (la, ya + 0.2, FLOOR + 2.37), (lb, yb - 0.2, FLOOR + 2.43), tint=(0.5, 1.0, 0.6) if k != 2 else (0.05, 0.05, 0.05))
            ym = (ya + yb) / 2
            for (p, q) in ((ya + 0.07, ym - 0.012), (ym + 0.012, yb - 0.07)):
                xg = xs - sx * 0.035
                pane(g, [(xg, p + 0.03, FLOOR + 0.10), (xg, q - 0.03, FLOOR + 0.10), (xg, q - 0.03, FLOOR + 1.95), (xg, p + 0.03, FLOOR + 1.95)], (1, 0, 0))
                for (za, zb) in ((FLOOR + 0.04, FLOOR + 0.10), (FLOOR + 1.95, FLOOR + 2.01)):
                    g.box(ST, (xg - 0.02, p, za), (xg + 0.02, q, zb), tint=STAINLESS)
                for yy in (p, q - 0.03):
                    g.box(ST, (xg - 0.02, yy, FLOOR + 0.04), (xg + 0.02, yy + 0.03, FLOOR + 2.01), tint=STAINLESS)
            g.anchor(f"gate_{'r' if sx > 0 else 'l'}_{k}", (xs, ym, FLOOR))
        g._iron = False
        # the back of the platform: an upstand, glass and a rail, open at the lift and at the head of the stairs
        xk = sx * (BACK - 0.08)
        cuts = [-PY + 0.12, LIFT[2] + 0.15, LIFT[3] - 0.15, -0.75, 1.55, PY - 0.12]
        for i in range(0, len(cuts), 2):
            ya, yb = cuts[i], cuts[i + 1]
            g.box(C, (xk - 0.08, ya, FLOOR), (xk + 0.08, yb, FLOOR + 0.28), ch=0.01, tint=CONC)
            n = max(1, int(round((yb - ya) / 2.0)))
            for k in range(n + 1):
                y = ya + (yb - ya) * k / n
                g.box(ST, (xk - 0.025, y - 0.025, FLOOR + 0.28), (xk + 0.025, y + 0.025, FLOOR + 1.50), tint=g.jit(STAINLESS, 0.08))
            for k in range(n):
                y0, y1 = ya + (yb - ya) * k / n + 0.035, ya + (yb - ya) * (k + 1) / n - 0.035
                pane(g, [(xk, y0, FLOOR + 0.34), (xk, y1, FLOOR + 0.34), (xk, y1, FLOOR + 1.42), (xk, y0, FLOOR + 1.42)], (1, 0, 0))
            tube(g, ST, (xk, ya, FLOOR + 1.50), (xk, yb, FLOOR + 1.50), 0.024, STAINLESS, 6)
    with g.group("furniture"):
        for y in (-34.0, 11.0, 23.5, 36.0):
            bench(g, sx * (BACK - 0.62), y, FLOOR + 0.004)
            bin_(g, sx * (BACK - 0.50), y + 1.6, FLOOR + 0.004)
        for y in (-14.0, 14.0):                                                                  # a departure display: half its rows have died
            xt = sx * (BACK - 0.42)
            g.box(ST, (xt - 0.07, y - 0.60, FLOOR), (xt + 0.07, y + 0.60, FLOOR + 2.35), ch=0.015, tint=DARK)
            xf = xt - sx * 0.074
            for r in range(7):
                if g.rng.random() < 0.72:
                    ln = g.rng.uniform(0.35, 0.95)
                    fa_, fb_ = sorted((xf, xf - sx * 0.004))
                    g.box("emit_screen", (fa_, y - 0.48, FLOOR + 2.10 - r * 0.16), (fb_, y - 0.48 + ln, FLOOR + 2.15 - r * 0.16), tint=g.jit((1.0, 0.75, 0.35), 0.25), grow=False)
        ya, yb = -PY + 0.3, PY - 0.3
        fx = sorted((sx * (EDGE + 0.9), sx * (BACK - 0.2)))
        corners = [(sx * (BACK - 0.35), y) for y in (-44.2, -38.0, -27.0, -8.5, 9.5, 26.0, 44.2)] + [(sx * (EDGE + 0.35), d + 1.2) for d in DOORS[::2]]
        leaves(g, fx[0], ya, fx[1], yb, FLOOR, 300, cluster=corners, size=0.065)
        side = "r" if sx > 0 else "l"
        xs = sx * (EDGE + 0.16)
        # posters on the back screen, one of them coming away
        for k, y in enumerate((-30.5, 4.5, 18.5, 31.5)):
            poster(g, sx * (BACK - 0.20), y, FLOOR + 0.36, (-sx, 0, 0), torn=(k == 2 and sx > 0) or (k == 0 and sx < 0))
        # stickers where hands reach: gate posts, screen posts, panes by the gates, the displays' backs
        for d in DOORS:
            for _ in range(g.rng.randrange(2, 6)):
                yy = d + g.rng.choice((-0.95, 0.95))
                sticker(g, (xs + sx * 0.062, yy + g.rng.uniform(-0.04, 0.04), FLOOR + g.rng.uniform(0.9, 1.75)), (sx, 0, 0))
            for _ in range(g.rng.randrange(1, 4)):
                sticker(g, (xs + sx * 0.004, d + g.rng.choice((-1, 1)) * g.rng.uniform(1.1, 2.0), FLOOR + g.rng.uniform(0.7, 1.4)), (sx, 0, 0))
        for y in (-14.0, 14.0):
            for _ in range(5):
                sticker(g, (sx * (BACK - 0.42) + sx * 0.072, y + g.rng.uniform(-0.5, 0.5), FLOOR + g.rng.uniform(0.6, 1.9)), (sx, 0, 0))
            spikes(g, (sx * (BACK - 0.42), y - 0.58), (sx * (BACK - 0.42), y + 0.58), FLOOR + 2.352)
        # the scuff line bags and shoes have drawn along the glass at knee height
        yy = -PY + 0.5
        while yy < PY - 1.0:
            ln = g.rng.uniform(0.12, 0.75)
            z = FLOOR + g.rng.uniform(0.26, 0.66)
            hgt = g.rng.uniform(0.006, 0.02)
            near = min(abs(yy - d) for d in DOORS)
            if g.rng.random() < (0.9 if near < 3.0 else 0.45):
                xq = xs + sx * 0.006
                g.poly("m_paint", [(xq, yy, z), (xq, yy + ln, z + g.rng.uniform(-0.015, 0.015)), (xq, yy + ln, z + hgt), (xq, yy, z + hgt)], (sx, 0, 0), g.jit((0.20, 0.19, 0.18), 0.3))
            yy += g.rng.uniform(0.3, 1.1)
        # what was left behind: a cup on a bench, another by a bin, a paper folded on a seat
        bx = sx * (BACK - 0.62)
        cup(g, bx + 0.05, 11.0 + 0.7, FLOOR + 0.464)
        cup(g, sx * (BACK - 0.50) + 0.28, 36.0 + 1.75, FLOOR + 0.004)
        g.box("m_cloth", (bx - 0.14, -34.0 - 0.6, FLOOR + 0.462), (bx + 0.14, -34.0 - 0.22, FLOOR + 0.475), tint=(0.50, 0.49, 0.45), grow=False)
        for r in range(4):
            g.box("m_paint", (bx - 0.11, -34.0 - 0.56 + 0.08 * r, FLOOR + 0.4752), (bx + 0.11 - 0.05 * (r % 2), -34.0 - 0.53 + 0.08 * r, FLOOR + 0.4758), tint=(0.12, 0.12, 0.12), grow=False)
        g.anchor(f"bench_{side}", (bx, 11.0, FLOOR))


# ---------------------------------------------------------------- the canopy

def canopy(g):
    with g.group("canopy"):
        nseg = 12
        xs = [-SPAN + 2 * SPAN * i / nseg for i in range(nseg + 1)]
        nlam, D = 12, 0.72
        for y in RIBS:
            # glulam: sixteen lamellae glued up along the curve, each its own tone, its boards finger-jointed end to end;
            # every lamella is laid on one photographed board with the grain along the rib
            lam = []
            for _ in range(nlam):
                base = g.jit(GLULAM, 0.11, 0.03) if g.rng.random() > 0.16 else g.jit((0.78, 0.56, 0.36), 0.08)
                cuts = sorted(g.rng.sample(range(1, nseg), 3))
                tones = [tuple(c * (1 + g.rng.uniform(-0.08, 0.08)) for c in base) for _ in range(4)]
                lam.append([tones[sum(1 for c_ in cuts if i >= c_)] for i in range(nseg)])
            uo = g.rng.randrange(11)
            for i in range(nseg):
                x0, x1 = xs[i], xs[i + 1]
                v0, v1 = arc_len(x0) / 1.8, arc_len(x1) / 1.8
                for l in range(nlam):
                    d0, d1 = D * (1 - l / nlam), D * (1 - (l + 1) / nlam)
                    u0 = ((uo + l) % 11) / 11.0 + 0.026
                    u1 = u0 + 0.040
                    pts = [(x0, y - 0.11, arc_z(x0) - d0), (x1, y - 0.11, arc_z(x1) - d0), (x1, y - 0.11, arc_z(x1) - d1), (x0, y - 0.11, arc_z(x0) - d1)]
                    uv = [(u0, v0), (u0, v1), (u1, v1), (u1, v0)]
                    g.add(TB, pts, [(0, 1, 2, 3)], lam[l][i], uv=[uv])
                    pts = [(x, y + 0.11, z) for (x, _, z) in pts]
                    g.add(TB, pts, [(3, 2, 1, 0)], lam[l][i], uv=[uv[::-1]])
                g.poly(TB, [(x0, y - 0.11, arc_z(x0) - D), (x1, y - 0.11, arc_z(x1) - D), (x1, y + 0.11, arc_z(x1) - D), (x0, y + 0.11, arc_z(x0) - D)], (0, 0, -1), lam[0][i])
                g.poly(TB, [(x0, y - 0.11, arc_z(x0)), (x1, y - 0.11, arc_z(x1)), (x1, y + 0.11, arc_z(x1)), (x0, y + 0.11, arc_z(x0))], (0, 0, 1), lam[-1][i])
            for xe, i in ((-SPAN, 0), (SPAN, nseg - 1)):                                         # end grain: darker, each lamella showing
                for l in range(nlam):
                    d0, d1 = D * (1 - l / nlam), D * (1 - (l + 1) / nlam)
                    g.poly(TB, [(xe, y - 0.11, arc_z(xe) - d0), (xe, y + 0.11, arc_z(xe) - d0), (xe, y + 0.11, arc_z(xe) - d1), (xe, y - 0.11, arc_z(xe) - d1)],
                           (1 if xe > 0 else -1, 0, 0), tuple(c * g.rng.uniform(0.45, 0.62) for c in lam[l][i]))
            g._iron = True
            for sx in (-1, 1):                                                                   # steel struts from the platform
                base = (sx * 6.10, y, FLOOR)
                g.box("m_paint", (base[0] - 0.22, y - 0.22, FLOOR), (base[0] + 0.22, y + 0.22, FLOOR + 0.035), tint=PAINT)
                g.lathe("m_paint", [(0.16, 0.0), (0.16, 0.30), (0.10, 0.40)], 10, center=(base[0], y, FLOOR + 0.03), tint=PAINT)
                for xt in (4.5, 7.7):
                    tube(g, "m_paint", (base[0], y, FLOOR + 0.35), (sx * xt, y, arc_z(xt) - 0.70), 0.095, PAINT, 10)
                    g.box("m_paint", (sx * xt - 0.16, y - 0.14, arc_z(xt) - 0.76), (sx * xt + 0.16, y + 0.14, arc_z(xt) - 0.70), tint=PAINT)
                if int(y) % 16 == 4:                                                             # a downpipe down every second outer strut
                    tube(g, "m_paint", (sx * 8.38, y + 0.17, arc_z(8.4) - 0.16), (sx * 7.70, y + 0.17, arc_z(7.7) - 0.80), 0.045, PAINT, 6)
                    tube(g, "m_paint", (sx * 7.70, y + 0.17, arc_z(7.7) - 0.80), (sx * 6.16, y + 0.17, FLOOR + 0.06), 0.045, PAINT, 6)
            g._iron = False
        npur = 13
        px = [-8.1 + 16.2 * j / (npur - 1) for j in range(npur)]
        frames = []
        for j, x in enumerate(px):                                                               # timber purlins on the ribs, an aluminium cap over each
            ph = math.atan2(-x, math.sqrt(R_ARC ** 2 - x * x))
            t, nrm = (math.cos(ph), 0.0, math.sin(ph)), (-math.sin(ph), 0.0, math.cos(ph))
            frames.append((np.array((x, 0.0, arc_z(x))), np.array(nrm)))
            with g.at(M=rs.frame_axes((x, 0.0, arc_z(x)), t, (0.0, 1.0, 0.0), nrm)):
                g.box(TB, (-0.07, -CAN_Y, 0.0), (0.07, CAN_Y, 0.24), tint=g.jit(GLULAM, 0.07))
                g.box(ST, (-0.06, -CAN_Y, 0.275), (0.06, CAN_Y, 0.305), tint=g.jit((0.56, 0.57, 0.58), 0.12))
                if j in (3, 9):                                                                  # LED lines over the platforms; one length has failed
                    for k in range(19):
                        ya = -CAN_Y + 1.0 + 4.0 * k
                        g.box("emit_led", (-0.03, ya, -0.035), (0.03, ya + 3.6, -0.008), tint=(1.0, 1.0, 1.0) if not (j == 9 and k == 6) else (0.04, 0.04, 0.04), grow=False)
        ny = int(2 * CAN_Y / 2.0)
        # fifteen years of modules: the first fit; five runs re-fitted with newer, bluer ones; a scatter gone hazy and brown
        refit = [(g.rng.randrange(0, npur - 1), g.rng.randrange(2, ny - 8), g.rng.randrange(3, 8)) for _ in range(5)]
        strips = []
        for j in range(npur - 1):
            a = frames[j][0] + frames[j][1] * 0.268
            b = frames[j + 1][0] + frames[j + 1][1] * 0.268
            xm = (px[j] + px[j + 1]) / 2
            strips.append((a, b, xm))
            for k in range(ny):
                y0, y1 = -CAN_Y + 2.0 * k + 0.02, -CAN_Y + 2.0 * (k + 1) - 0.02
                pts = [(a[0] + 0.07, y0, a[2]), (b[0] - 0.07, y0, b[2]), (b[0] - 0.07, y1, b[2]), (a[0] + 0.07, y1, a[2])]
                if abs(xm) < 1.5:
                    pane(g, pts, (0, 0, 1))
                    continue
                r = g.rng.random()
                if any(j == rj and rk <= k < rk + rn for rj, rk, rn in refit):
                    t = g.jit((0.010, 0.024, 0.055), 0.10)
                elif r < 0.08:
                    t = g.jit((0.046, 0.040, 0.032), 0.2)
                else:
                    t = g.jit(PV_T, 0.32, 0.08)
                pane(g, pts, (0, 0, 1), PV, t)
            for yr in RIBS:                                                                      # a cover strip over every rib: the roof reads in bays of 8 m
                g.poly(ST, [(a[0], yr - 0.07, a[2] + 0.035), (b[0], yr - 0.07, b[2] + 0.035), (b[0], yr + 0.07, b[2] + 0.035), (a[0], yr + 0.07, a[2] + 0.035)], (0, 0, 1),
                       g.jit((0.56, 0.57, 0.58), 0.12))

        def on_roof(j, t, y, lift=0.012):
            a, b, _ = strips[j]
            return a + (b - a) * t + np.array((0.0, y, lift)), (b - a) / np.linalg.norm(b - a)

        # bird lime: under the walkway's rail and along the eaves, each splash with its run down the slope
        for _ in range(110):
            j = g.rng.choice((7, 7, 7, 8, 8, 0, 11, 3, 9))
            c, e1 = on_roof(j, g.rng.random(), g.rng.uniform(-CAN_Y + 0.5, CAN_Y - 0.5))
            down = e1 if c[0] > 0 else -e1
            r = g.rng.uniform(0.035, 0.11)
            ring = [tuple(c + e1 * math.cos(q) * r * g.rng.uniform(0.6, 1.2) + np.array((0.0, math.sin(q) * r * g.rng.uniform(0.6, 1.2), 0.0))) for q in np.linspace(0, 2 * math.pi, 7)[:-1]]
            g.poly("m_paint", ring, (0, 0, 1), g.jit((0.50, 0.50, 0.46), 0.15))
            ln = g.rng.uniform(0.08, 0.45)
            g.poly("m_paint", [tuple(c + np.array((0.0, -0.012, 0.0))), tuple(c + np.array((0.0, 0.012, 0.0))), tuple(c + down * ln + np.array((0.0, 0.006, 0.0))),
                               tuple(c + down * ln - np.array((0.0, 0.006, 0.0)))], (0, 0, 1), g.jit((0.44, 0.44, 0.40), 0.15))
        # where water stands at a sagged joint: moss, and the modules round it gone green
        for (j, yc) in ((0, 13.0), (11, -22.0), (10, 30.0)):
            for _ in range(16):
                c, e1 = on_roof(j, g.rng.uniform(0.05, 0.5) if j == 0 else g.rng.uniform(0.5, 0.95), yc + g.rng.gauss(0, 0.9), lift=0.0)
                g.lathe("foliage_weeds", [(g.rng.uniform(0.05, 0.14), 0.0), (0.05, 0.02), (0.0, g.rng.uniform(0.025, 0.05))], 7, center=tuple(c), tint=g.jit(MOSS, 0.25))
        # eaves: a zinc fascia and an open gutter each side, leaves and moss lying in them; arched fascias close the two ends
        zg = arc_z(8.4)
        for sx in (-1, 1):
            for (ua, ub, za, zb) in ((8.52, 8.58, zg - 0.44, zg + 0.20), (8.20, 8.52, zg - 0.24, zg - 0.20), (8.17, 8.20, zg - 0.24, zg - 0.06)):
                xa, xb = sorted((sx * ua, sx * ub))
                for k in range(19):                                                              # in 4 m lengths, each weathered a little differently
                    ya = -CAN_Y + 4.0 * k
                    g.box(ST, (xa, ya + 0.004, za), (xb, ya + 3.996, zb), tint=g.jit(ZINC, 0.12))
            xa, xb = sorted((sx * 8.22, sx * 8.50))
            spots = [(sx * 8.36, y) for y in (-33.0, -19.5, -4.0, 6.5, 21.0, 30.0)]
            leaves(g, xa, -CAN_Y + 0.2, xb, CAN_Y - 0.2, zg - 0.20, 170, cluster=spots, size=0.045)
            for _ in range(12):
                g.lathe("foliage_weeds", [(g.rng.uniform(0.06, 0.12), 0.0), (0.05, 0.025), (0.0, g.rng.uniform(0.03, 0.06))], 7,
                        center=(sx * g.rng.uniform(8.26, 8.46), g.rng.choice((-33.0, -4.0, 21.0)) + g.rng.gauss(0, 1.2), zg - 0.198), tint=g.jit(MOSS, 0.25))
        for sy in (-1, 1):
            yf = sy * (CAN_Y + 0.04)
            for i in range(nseg):
                x0, x1 = xs[i], xs[i + 1]
                v = [(x0, yf - 0.03, arc_z(x0) - 0.50), (x1, yf - 0.03, arc_z(x1) - 0.50), (x1, yf + 0.03, arc_z(x1) - 0.50), (x0, yf + 0.03, arc_z(x0) - 0.50),
                     (x0, yf - 0.03, arc_z(x0) + 0.36), (x1, yf - 0.03, arc_z(x1) + 0.36), (x1, yf + 0.03, arc_z(x1) + 0.36), (x0, yf + 0.03, arc_z(x0) + 0.36)]
                g.convex(ST, v, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (0, 4, 7, 3), (1, 2, 6, 5)], g.jit(ZINC, 0.12))
        # the maintenance walkway along the ridge: galvanised grating in 2 m lengths, a guard rail on its outer side, a ladder to it at the north end
        with g.at(M=roof_frame(2.03)):
            for k in range(37):
                ya = -37.0 + 2.0 * k
                g.box(ST, (-0.31, ya + 0.01, 0.40), (0.31, ya + 1.99, 0.43), tint=g.jit(GALV, 0.14))
                for xx in (-0.29, 0.29):
                    g.box(ST, (xx - 0.02, ya + 0.01, 0.30), (xx + 0.02, ya + 1.99, 0.40), tint=g.jit(GALV, 0.14))
                g.box(ST, (0.29, ya - 0.02, 0.43), (0.33, ya + 0.02, 1.53), tint=GALV)
            g.box(ST, (0.29, 37.0 - 0.02, 0.43), (0.33, 37.0 + 0.02, 1.53), tint=GALV)
            for z in (0.98, 1.53):
                tube(g, ST, (0.31, -37.0, z), (0.31, 37.0, z), 0.021, GALV, 6)
        for k, xr in enumerate(np.linspace(2.5, 8.3, 16)):                                        # a roof ladder from the east eave up to it
            c = np.array((xr, 36.4, arc_z(xr) + 0.34))
            tube(g, ST, c - np.array((0.0, 0.22, 0.0)), c + np.array((0.0, 0.22, 0.0)), 0.014, GALV, 5)
        for dy in (-0.22, 0.22):
            pts_ = [np.array((xr, 36.4 + dy, arc_z(xr) + 0.34)) for xr in np.linspace(2.5, 8.3, 9)]
            for q0, q1 in zip(pts_[:-1], pts_[1:]):
                tube(g, ST, q0, q1, 0.018, GALV, 5)


# ---------------------------------------------------------------- stairs and lifts

def stair(g, sx):
    def X(a, b):
        return sorted((sx * a, sx * b))

    xa, xb = X(ST_X0, ST_X1)
    with g.group("stairs"):
        slope = math.atan2(RISER, TREAD)
        tops = []
        for fl, y0 in enumerate((ST_FOOT, ST_FOOT + NSTEP * TREAD + 2.0)):
            z0 = G + fl * NSTEP * RISER
            for i in range(NSTEP):
                g.box(C, (xa + 0.07, y0 + i * TREAD, z0 + (i + 1) * RISER - 0.30), (xb - 0.07, y0 + (i + 1) * TREAD + 0.03, z0 + (i + 1) * RISER), tint=g.jit(CONC, 0.03),
                      grow=False)
            L = NSTEP * TREAD / math.cos(slope)
            g._iron = True
            for xx in (xa + 0.035, xb - 0.035):                                                  # steel strings, glass and a handrail each side
                with g.at(M=rs.frame_axes((xx, y0, z0), (1, 0, 0), (0, math.cos(slope), math.sin(slope)), (0, -math.sin(slope), math.cos(slope)))):
                    g.box("m_paint", (-0.035, -0.1, -0.36), (0.035, L + 0.1, 0.10), tint=PAINT)
                    pane(g, [(0.0, 0.05, 0.14), (0.0, L - 0.05, 0.14), (0.0, L - 0.05, 0.98), (0.0, 0.05, 0.98)], (1, 0, 0))
                    tube(g, ST, (0.0, 0.0, 1.02), (0.0, L, 1.02), 0.022, STAINLESS, 6)
                    for k in range(6):
                        g.box(ST, (-0.02, L * k / 5 - 0.02 if k else 0.0, 0.10), (0.02, L * k / 5 + 0.02 if k else 0.04, 1.02), tint=STAINLESS)
            g._iron = False
            tops.append((y0 + NSTEP * TREAD, z0 + NSTEP * RISER))
        (yl, zl), (yt, zt) = tops                                                                # the half landing on a blade wall; the head landing on brackets
        g.box(C, (xa, yl, zl - 0.28), (xb, yl + 2.03, zl), tint=CONC)
        rs.paving(g, xa + 0.05, yl + 0.02, xb - 0.05, yl + 1.98, zl, mat=FLR, tint=FLOOR_T, cell=0.6)
        n = 8
        for i in range(n):
            g.box(C, (xa + 0.25, yl + 0.80, G - 0.2 + (zl - 0.27 - G + 0.2) * i / n), (xb - 0.25, yl + 1.25, G - 0.2 + (zl - 0.27 - G + 0.2) * (i + 1) / n), tint=CONC,
                  skip=("-z",) if i else ())
        ha, hb = X(BACK - 0.14, ST_X1)
        g.box(C, (ha, yt - 0.02, FLOOR - 0.30), (hb, yt + 2.45, FLOOR), tint=CONC)
        rs.paving(g, ha + 0.03, yt, hb - 0.05, yt + 2.40, FLOOR, mat=FLR, tint=FLOOR_T, cell=0.6)
        for yy in (yt + 0.5, yt + 1.9):
            g.box(C, (ha, yy - 0.15, FLOOR - 1.20), (hb - 0.3, yy + 0.15, FLOOR - 0.29), tint=CONC)
        xo = xb - 0.035 if sx > 0 else xa + 0.035                                                # glass round the head landing
        pane(g, [(xo, yt, FLOOR + 0.12), (xo, yt + 2.4, FLOOR + 0.12), (xo, yt + 2.4, FLOOR + 1.1), (xo, yt, FLOOR + 1.1)], (1, 0, 0))
        pane(g, [(xa + 0.05, yt + 2.42, FLOOR + 0.12), (xb - 0.05, yt + 2.42, FLOOR + 0.12), (xb - 0.05, yt + 2.42, FLOOR + 1.1), (xa + 0.05, yt + 2.42, FLOOR + 1.1)], (0, 1, 0))
        tube(g, ST, (xo, yt, FLOOR + 1.12), (xo, yt + 2.42, FLOOR + 1.12), 0.022, STAINLESS, 6)
        tube(g, ST, (xa + 0.05, yt + 2.42, FLOOR + 1.12), (xb - 0.05, yt + 2.42, FLOOR + 1.12), 0.022, STAINLESS, 6)
        leaves(g, xa + 0.2, ST_FOOT - 1.5, xb - 0.2, ST_FOOT + 1.0, G + 0.04, 26)
    with g.group("stair_canopy"):
        # a glass roof of its own on steel posts, following the flights from a porch at the foot to the head landing
        HR = 2.85
        yl0 = ST_FOOT + NSTEP * TREAD
        keys = [(ST_FOOT - 1.5, G), (ST_FOOT + 0.3, G)]
        keys += [(ST_FOOT + NSTEP * TREAD * t, G + NSTEP * RISER * t) for t in (0.34, 0.67, 1.0)]
        keys += [(yl0 + 2.0, G + NSTEP * RISER)]
        keys += [(yl0 + 2.0 + NSTEP * TREAD * t, G + NSTEP * RISER * (1 + t)) for t in (0.34, 0.67, 1.0)]
        keys += [(yl0 + 2.0 + NSTEP * TREAD + 2.45, FLOOR)]
        ra, rb = xa - 0.12, xb + 0.28
        g._iron = True
        for i, (yk, zk) in enumerate(keys):
            for xx in (xa + 0.035, xb - 0.035):
                g.box("m_paint", (xx - 0.045, yk - 0.045, zk + (0.0 if i < 2 else 1.02)), (xx + 0.045, yk + 0.045, zk + HR), tint=PAINT)
            tube(g, "m_paint", (ra, yk, zk + HR), (rb, yk, zk + HR), 0.04, PAINT, 6)
        for (y0, z0), (y1, z1) in zip(keys[:-1], keys[1:]):
            for xx in (ra, rb):
                tube(g, "m_paint", (xx, y0, z0 + HR), (xx, y1, z1 + HR), 0.04, PAINT, 6)
        g._iron = False
        for (y0, z0), (y1, z1) in zip(keys[:-1], keys[1:]):
            pane(g, [(ra + 0.05, y0 + 0.04, z0 + HR + 0.05), (rb - 0.05, y0 + 0.04, z0 + HR + 0.05), (rb - 0.05, y1 - 0.04, z1 + HR + 0.05), (ra + 0.05, y1 - 0.04, z1 + HR + 0.05)], (0, 0, 1))
        xo = xb - 0.035 if sx > 0 else xa + 0.035                                                # leaves on its glass, a sticker or two on its posts
        leaves(g, ra + 0.2, ST_FOOT - 1.3, rb - 0.2, ST_FOOT + 0.2, G + HR + 0.05, 30, size=0.045)
        for _ in range(4):
            sticker(g, (xo - sx * 0.0, ST_FOOT - 1.5 - 0.047, G + g.rng.uniform(1.0, 1.7)), (0, -1, 0))
    g.anchor(f"stair_foot_{'r' if sx > 0 else 'l'}", (sx * (ST_X0 + ST_X1) / 2, ST_FOOT - 0.3, G))


def lift(g, sx):
    x0, x1, y0, y1 = LIFT
    xa, xb = sorted((sx * x0, sx * x1))
    top = FLOOR + 3.3
    with g.group("lifts"):
        g._iron = True
        for xx in (xa, xb):
            for yy in (y0, y1):
                g.box("m_paint", (xx - 0.08, yy - 0.08, G), (xx + 0.08, yy + 0.08, top), tint=PAINT)
        zs = [G + 0.1 + (top - G - 0.1) * i / 5 for i in range(6)]
        for z in zs:
            g.box("m_paint", (xa - 0.06, y0 - 0.06, z - 0.06), (xb + 0.06, y0 + 0.06, z + 0.06), tint=PAINT)
            g.box("m_paint", (xa - 0.06, y1 - 0.06, z - 0.06), (xb + 0.06, y1 + 0.06, z + 0.06), tint=PAINT)
            g.box("m_paint", (xa - 0.06, y0, z - 0.06), (xa + 0.06, y1, z + 0.06), tint=PAINT)
            g.box("m_paint", (xb - 0.06, y0, z - 0.06), (xb + 0.06, y1, z + 0.06), tint=PAINT)
        g._iron = False
        for i in range(5):
            za, zb = zs[i] + 0.07, zs[i + 1] - 0.07
            pane(g, [(xa + 0.09, y0, za), (xb - 0.09, y0, za), (xb - 0.09, y0, zb), (xa + 0.09, y0, zb)], (0, -1, 0))
            pane(g, [(xa + 0.09, y1, za), (xb - 0.09, y1, za), (xb - 0.09, y1, zb), (xa + 0.09, y1, zb)], (0, 1, 0))
            xo = xb if sx > 0 else xa
            pane(g, [(xo, y0 + 0.09, za), (xo, y1 - 0.09, za), (xo, y1 - 0.09, zb), (xo, y0 + 0.09, zb)], (1, 0, 0))
        g.box(ST, (xa - 0.15, y0 - 0.15, top), (xb + 0.15, y1 + 0.15, top + 0.10), tint=g.jit(STAINLESS, 0.1))                 # its lid
        xi = xa if sx > 0 else xb                                                                # doors toward the platform and, below, into the pavilion
        for zf in (FLOOR, G + 0.22):
            dxa, dxb = sorted((xi - sx * 0.02, xi + sx * 0.05))
            g.box(ST, (dxa, y0 + 0.55, zf), (dxb, y1 - 0.55, zf + 2.15), ch=0.01, tint=g.jit(STAINLESS, 0.08))
            g.box(ST, (dxa - 0.004, (y0 + y1) / 2 - 0.006, zf + 0.02), (dxb + 0.004, (y0 + y1) / 2 + 0.006, zf + 2.13), tint=DARK)
            la, lb = sorted((xi - sx * 0.03, xi - sx * 0.024))
            g.box("emit_led", (la, y1 - 0.48, zf + 1.05), (lb, y1 - 0.40, zf + 1.20), tint=(1.0, 0.6, 0.2), grow=False)
        g.box(ST, (xa + 0.25, y0 + 0.25, FLOOR + 0.02), (xb - 0.25, y1 - 0.25, FLOOR + 2.35), tint=DARK)                        # the car, standing at the platform
        ba, bb = sorted((sx * (BACK - 0.14), sx * (x0 + 0.02)))                                                               # the bridge to the platform
        g.box(C, (ba, y0 + 0.2, FLOOR - 0.25), (bb, y1 - 0.2, FLOOR), tint=CONC)
        rs.paving(g, ba + 0.02, y0 + 0.25, bb - 0.02, y1 - 0.25, FLOOR, mat=FLR, tint=FLOOR_T, cell=0.6)
    g.anchor(f"lift_{'r' if sx > 0 else 'l'}", (sx * (x0 + x1) / 2, (y0 + y1) / 2, G))


# ---------------------------------------------------------------- the concourse

def pavilion(g, sx, cafe):
    x0, x1, y0, y1, H = PAV

    def X(a, b):
        return sorted((sx * a, sx * b))

    xa, xb = X(x0, x1)
    zt = G + H
    with g.group("concourse"):
        g.box(C, (xa - 0.05, y0 - 0.05, G - 0.2), (xb + 0.05, y1 + 0.05, G + 0.22), ch=0.02, tint=CONC)
        rs.paving(g, xa + 0.08, y0 + 0.08, xb - 0.08, y1 - 0.08, G + 0.22, mat=FLR, tint=FLOOR_T, cell=0.9)
        ra, rb = X(x0 - 0.45, x1 + 0.55)
        g.box(TB, (ra, y0 - 1.7, zt - 0.34), (rb, y1 + 0.45, zt), tint=g.jit(GLULAM, 0.05))                                  # a timber roof slab oversailing the front
        for (a_, b_) in (((ra - 0.02, y0 - 1.72), (rb + 0.02, y0 - 1.68)), ((ra - 0.02, y1 + 0.43), (rb + 0.02, y1 + 0.47)),
                         ((ra - 0.02, y0 - 1.7), (ra + 0.02, y1 + 0.45)), ((rb - 0.02, y0 - 1.7), (rb + 0.02, y1 + 0.45))):    # zinc fascia and the roof garden's kerb
            g.box(ST, (a_[0], a_[1], zt - 0.36), (b_[0], b_[1], zt + 0.30), tint=g.jit((0.20, 0.21, 0.22), 0.1))
        # the roof garden: sedum and meadow, flowering, thin and dry in patches
        nx_, ny_ = 9, 22
        gx = [ra + 0.03 + (rb - ra - 0.06) * i / nx_ for i in range(nx_ + 1)]
        gy = [y0 - 1.66 + (y1 + 0.41 - y0 + 1.66) * j / ny_ for j in range(ny_ + 1)]
        lx = sorted((sx * LIFT[0], sx * LIFT[1]))
        V = [(x, y, zt + 0.16 + 0.03 * math.sin(1.3 * x + 0.7 * y)) for x in gx for y in gy]
        F = []
        for i in range(nx_):
            for j in range(ny_):
                cx, cy = (gx[i] + gx[i + 1]) / 2, (gy[j] + gy[j + 1]) / 2
                if lx[0] - 0.3 < cx < lx[1] + 0.3 and LIFT[2] - 0.3 < cy < LIFT[3] + 0.3:
                    continue
                F.append((i * (ny_ + 1) + j, (i + 1) * (ny_ + 1) + j, (i + 1) * (ny_ + 1) + j + 1, i * (ny_ + 1) + j + 1))
        g.add("foliage_roofgarden", V, F, (0.92, 0.92, 0.88), smooth=True)
        def free(px, py, m=0.6):
            return not (lx[0] - m < px < lx[1] + m and LIFT[2] - m < py < LIFT[3] + m)

        zr = zt + 0.17
        ga, gb, ya_, yb_ = ra + 0.06, rb - 0.06, y0 - 1.62, y1 + 0.38
        for (a_, b_) in (((ga, ya_), (gb, ya_ + 0.45)), ((ga, yb_ - 0.45), (gb, yb_)), ((ga, ya_), (ga + 0.45, yb_)), ((gb - 0.45, ya_), (gb, yb_))):     # a gravel margin
            g.box("m_gravel", (a_[0], a_[1], zt + 0.10), (b_[0], b_[1], zr + 0.025), tint=(0.78, 0.77, 0.75), skip=("-z",))
        # sedum in mats, some in flower; ornamental grasses in three drifts; a small tree in a planter; the gardener's can and stepping slabs
        for _ in range(52):
            px, py = g.rng.uniform(ga + 0.6, gb - 0.6), g.rng.uniform(ya_ + 0.6, yb_ - 0.6)
            if free(px, py):
                shrub(g, (px, py, zr), g.rng.uniform(0.20, 0.48), g.rng.uniform(0.05, 0.11), n=24, cols=SEDUM,
                      flowers=g.rng.choice(((0.62, 0.24, 0.34), (0.72, 0.58, 0.08), None, None)))
        outer = sx * (x1 - 1.9)
        drifts = [(outer, y0 + 2.0), (outer + sx * 0.6, y0 + 9.5), (sx * (x0 + 4.4), y1 - 1.5)]
        for _ in range(46):
            cx, cy = drifts[g.rng.randrange(3)]
            px, py = cx + g.rng.gauss(0, 1.1), cy + g.rng.gauss(0, 1.6)
            if ga + 0.5 < px < gb - 0.5 and ya_ + 0.5 < py < yb_ - 0.5 and free(px, py):
                grass(g, (px, py, zr), g.rng.uniform(0.35, 0.85), n=g.rng.randrange(12, 20), tint=g.rng.choice(GRASS))
        tx, ty = outer, y0 + 6.0
        for i in range(6):                                                                       # a planter of boards
            g.box(TB, (tx - 0.65, ty - 0.65, zr + 0.13 * i), (tx + 0.65, ty + 0.65, zr + 0.13 * i + 0.125), tint=g.jit(CLAD, 0.14), skip=("-z", "+z") if 0 < i < 5 else ())
        g.box("m_earth", (tx - 0.58, ty - 0.58, zr + 0.70), (tx + 0.58, ty + 0.58, zr + 0.74), tint=(0.5, 0.45, 0.4), skip=("-z",))
        tree(g, (tx, ty, zr + 0.74), 3.1)
        for _ in range(5):
            grass(g, (tx + g.rng.uniform(-0.45, 0.45), ty + g.rng.uniform(-0.45, 0.45), zr + 0.74), g.rng.uniform(0.2, 0.4), n=10, tint=GRASS[2])
        cx, cy = tx - sx * 1.0, ty + 0.9                                                         # the watering can
        g.lathe(ST, [(0.0, 0.0), (0.11, 0.0), (0.11, 0.25), (0.085, 0.27), (0.0, 0.27)], 10, center=(cx, cy, zr + 0.01), tint=g.jit(GALV, 0.1))
        tube(g, ST, (cx + 0.09, cy, zr + 0.07), (cx + 0.34, cy, zr + 0.30), 0.014, GALV, 6)
        g.lathe(ST, [(0.0, 0.0), (0.035, 0.0), (0.0, 0.03)], 7, center=(cx + 0.35, cy, zr + 0.30), tint=GALV)
        tube(g, ST, (cx - 0.10, cy, zr + 0.24), (cx - 0.20, cy, zr + 0.14), 0.01, GALV, 5)
        tube(g, ST, (cx - 0.20, cy, zr + 0.14), (cx - 0.11, cy, zr + 0.05), 0.01, GALV, 5)
        for k in range(5):                                                                       # stepping slabs from the lift's side to the planter
            sxp, syp = sx * (LIFT[0] + 1.3) + (tx - sx * (LIFT[0] + 1.3)) * 0.2 * k, LIFT[2] - 1.2 - (LIFT[2] - 1.2 - ty - 1.2) * 0.25 * k
            g.box(FLR, (sxp - 0.28, syp - 0.28, zr - 0.02), (sxp + 0.28, syp + 0.28, zr + 0.03), tint=g.jit(FLOOR_OUT, 0.1), skip=("-z",))
        spikes(g, (ra + 0.3, y0 - 1.70), (ra + 0.3 + sx * 0.0 + 2.2, y0 - 1.70), zt + 0.30)
        # posts, glass to the forecourt and the court, boarding to the outside and the rear
        for yy in np.linspace(y0 + 0.1, y1 - 0.1, 7):
            for xx in (sx * (x0 + 0.1), sx * (x1 - 0.1)):
                g.box(TB, (xx - 0.10, yy - 0.10, G + 0.22), (xx + 0.10, yy + 0.10, zt - 0.33), ch=0.01, tint=g.jit(GLULAM, 0.08))
        ctx, w = wall(g, (xa, y0), (xb, y0), (0, -1))
        with ctx:
            glazed(g, w, G + 0.22, zt - 0.34, bay=1.52, door=2)
        ctx, w = wall(g, (sx * x0, y0), (sx * x0, y1), (-sx, 0))
        with ctx:
            glazed(g, w, G + 0.22, zt - 0.34, bay=1.65, door=6)
        oa, ob = X(x1 - 0.16, x1)
        nb = 12
        for i in range(nb):                                                                      # boarded in lengths, each weathered its own way
            ya_, yb_ = y0 + (y1 - y0) * i / nb, y0 + (y1 - y0) * (i + 1) / nb
            g.box(TB, (oa, ya_, G + 0.22), (ob, yb_, zt - 0.34), tint=g.jit(CLAD, 0.10), skip=("-z", "+z"))
        ctx, w = wall(g, (xa, y1), (xb, y1), (0, 1))
        with ctx:
            n = 6
            for i in range(n):
                g.box(TB, (w * i / n, 0.0, G + 0.22), (w * (i + 1) / n, 0.16, zt - 0.34), tint=g.jit(CLAD, 0.10), skip=("-z", "+z"))
            g.box(ST, (1.0, -0.03, G + 0.22), (2.0, 0.02, G + 2.35), ch=0.008, tint=DARK)                                     # a service door
        # inside, in case the engine's glass shows it
        ia, ib = X(x1 - 1.6, x1 - 0.5)
        if cafe:
            g.box(TB, (ia, y0 + 2.0, G + 0.22), (ib, y0 + 8.0, G + 1.25), tint=g.jit(GLULAM, 0.05))
            g.box(ST, (ia - 0.05, y0 + 1.95, G + 1.25), (ib + 0.05, y0 + 8.05, G + 1.29), tint=DARK)
            for k in range(4):
                g.lathe("emit_lamp", [(0.0, 0.0), (0.16, 0.0), (0.05, 0.18), (0.0, 0.18)], 8, center=((ia + ib) / 2 - sx * 0.9, y0 + 2.6 + 1.6 * k, G + 2.7), smooth=False)
        else:
            for k in range(3):
                bench(g, (ia + ib) / 2, y0 + 3.0 + 4.0 * k, G + 0.225)
    g.anchor(f"door_concourse_{'r' if sx > 0 else 'l'}", (sx * (x0 + 3.8), y0 - 0.3, G))


def forecourt(g):
    with g.group("forecourt"):
        g.box(C, (-11.45, -47.5, G - 0.25), (11.45, ST_FOOT + 0.6, G + 0.03), tint=CONC, skip=("-z",))
        rs.paving(g, -11.40, -47.45, 11.40, ST_FOOT + 0.55, G + 0.03, mat=FLR, tint=FLOOR_OUT, cell=0.8)
        # the shuttle bay: asphalt, a kerb, faded bay marks, a shelter
        g.box("m_road", (1.4, -47.48, G + 0.02), (11.42, -45.1, G + 0.052), tint=g.jit((0.11, 0.11, 0.115), 0.05), skip=("-z",))
        g.box(C, (1.3, -45.1, G + 0.03), (11.44, -44.9, G + 0.16), ch=0.02, tint=CONC)
        for k in range(9):
            if k != 4:
                g.box("m_paint", (1.7 + 1.1 * k, -45.55, G + 0.052), (2.4 + 1.1 * k, -45.40, G + 0.058), tint=g.jit((0.42, 0.42, 0.40), 0.3), skip=("-z",))
        g._iron = True
        for xx in (4.0, 8.4):
            for yy in (-44.6, -43.3):
                g.box("m_paint", (xx - 0.05, yy - 0.05, G + 0.03), (xx + 0.05, yy + 0.05, G + 2.55), tint=PAINT)
        g.box("m_paint", (3.9, -44.75, G + 2.55), (8.5, -43.15, G + 2.63), tint=PAINT)
        g._iron = False
        pane(g, [(4.0, -43.3, G + 0.2), (8.4, -43.3, G + 0.2), (8.4, -43.3, G + 2.5), (4.0, -43.3, G + 2.5)], (0, 1, 0))
        pane(g, [(3.85, -44.8, G + 2.64), (8.55, -44.8, G + 2.64), (8.55, -43.1, G + 2.64), (3.85, -43.1, G + 2.64)], (0, 0, 1))
        bench(g, 6.2, -43.75, G + 0.035, along="x", L=2.6)
        g.anchor("shuttle_bay", (6.5, -46.5, G))
        # bicycle racks and what is left at them
        for k in range(11):
            x = -10.8 + 0.62 * k
            tube(g, ST, (x, -46.9, G + 0.03), (x, -46.9, G + 0.80), 0.022, STAINLESS, 6)
            tube(g, ST, (x, -46.15, G + 0.03), (x, -46.15, G + 0.80), 0.022, STAINLESS, 6)
            tube(g, ST, (x, -46.9, G + 0.80), (x, -46.15, G + 0.80), 0.022, STAINLESS, 6)
        for k, col in ((0, (0.25, 0.04, 0.03)), (2, (0.03, 0.08, 0.20)), (3, (0.02, 0.02, 0.02)), (5, (0.30, 0.25, 0.05)), (8, (0.05, 0.16, 0.09)), (9, (0.3, 0.3, 0.3))):
            bike(g, -10.8 + 0.62 * k + 0.12, -46.5 + g.rng.uniform(-0.1, 0.1), G + 0.035, g.rng.uniform(-6, 6), col)
        g.anchor("bike_racks", (-7.7, -46.5, G))
        # the cafe's tables, a parasol that has faded
        for (tx, ty) in ((-8.6, -41.2), (-6.3, -42.0), (-4.3, -41.0)):
            g.lathe(ST, [(0.0, 0.70), (0.38, 0.70), (0.38, 0.73), (0.0, 0.73)], 14, center=(tx, ty, G + 0.035), tint=g.jit(STAINLESS, 0.1))
            tube(g, ST, (tx, ty, G + 0.035), (tx, ty, G + 0.735), 0.03, DARK, 6)
            for a in (0.4, 2.5, 4.4):
                cx, cy = tx + 0.62 * math.cos(a), ty + 0.62 * math.sin(a)
                with g.at((cx, cy, G + 0.035), rot_z=math.degrees(a) + 90.0):
                    g.box(TB, (-0.2, -0.2, 0.42), (0.2, 0.2, 0.45), tint=g.jit(GLULAM, 0.15))
                    g.box(TB, (-0.2, 0.17, 0.45), (0.2, 0.2, 0.82), tint=g.jit(GLULAM, 0.15))
                    for (lx_, ly_) in ((-0.17, -0.17), (0.17, -0.17), (-0.17, 0.17), (0.17, 0.17)):
                        g.box(ST, (lx_ - 0.012, ly_ - 0.012, 0.0), (lx_ + 0.012, ly_ + 0.012, 0.42), tint=DARK)
        tube(g, ST, (-6.3, -42.0, G + 0.035), (-6.3, -42.0, G + 2.55), 0.022, STAINLESS, 6)
        g.lathe("m_cloth", [(1.45, 2.05), (0.03, 2.55)], 8, center=(-6.3, -42.0, G + 0.035), tint=g.jit((0.52, 0.20, 0.10), 0.1), smooth=False)
        g.lathe("m_cloth", [(0.03, 2.549), (1.45, 2.049)], 8, center=(-6.3, -42.0, G + 0.035), tint=(0.30, 0.12, 0.07), smooth=False)
        g.anchor("cafe", (-6.3, -41.3, G))
        # planters in weathering steel, with what has grown in them
        for (px, py, ln, fl) in ((-2.3, -44.2, 3.0, (0.55, 0.20, 0.40)), (-10.8, -42.6, 2.4, None), (10.6, -42.2, 3.2, (0.80, 0.62, 0.06)), (0.6, -40.3, 2.2, None)):
            g.box("m_iron", (px - 0.45, py - ln / 2, G + 0.02), (px + 0.45, py + ln / 2, G + 0.62), tint=g.jit(RUSTY, 0.15))
            g.box("m_earth", (px - 0.40, py - ln / 2 + 0.05, G + 0.50), (px + 0.40, py + ln / 2 - 0.05, G + 0.57), tint=(0.6, 0.55, 0.5), skip=("-z",))
            for k in range(int(ln / 0.8)):
                shrub(g, (px + g.rng.uniform(-0.1, 0.1), py - ln / 2 + 0.5 + 0.8 * k, G + 0.55), g.rng.uniform(0.38, 0.5), g.rng.uniform(0.45, 0.8), n=120, flowers=fl)
        # the board by the way in: a route diagram and the day's departures, bleached by fifteen summers (no words on it)
        with g.at((-1.25, -39.6, G + 0.03)):
            for xx in (-1.15, 1.15):
                g.box(ST, (xx - 0.04, -0.04, 0.0), (xx + 0.04, 0.04, 2.25), tint=DARK)
            g.box(ST, (-1.2, -0.05, 0.75), (1.2, 0.05, 2.25), ch=0.01, tint=DARK)
            g.box("m_paint", (-1.12, -0.058, 0.83), (1.12, -0.05, 2.17), tint=(0.50, 0.47, 0.40), grow=False)
            for (z, col, ln) in ((1.95, (0.45, 0.22, 0.18), 1.9), (1.78, (0.22, 0.28, 0.42), 1.5), (1.61, (0.25, 0.36, 0.24), 1.7)):
                g.box("m_paint", (-1.0, -0.062, z), (-1.0 + ln, -0.058, z + 0.035), tint=col, grow=False)
                for k in range(int(ln / 0.24)):
                    g.box("m_paint", (-1.0 + 0.24 * k, -0.064, z - 0.015), (-0.95 + 0.24 * k, -0.062, z + 0.05), tint=(0.42, 0.40, 0.35), grow=False)
            for r in range(6):
                g.box("m_paint", (-1.0, -0.062, 1.40 - 0.09 * r), (-1.0 + g.rng.uniform(0.9, 1.9), -0.058, 1.44 - 0.09 * r), tint=g.jit((0.36, 0.35, 0.32), 0.15), grow=False)
        # two lamp masts and three bins
        for k, (lx_, ly_) in enumerate(((-11.0, -44.6), (11.0, -40.6))):
            tube(g, ST, (lx_, ly_, G + 0.03), (lx_, ly_, G + 5.4), 0.06, g.jit(STAINLESS, 0.1), 8)
            tube(g, ST, (lx_, ly_, G + 5.4), (lx_ * 0.9, ly_, G + 5.55), 0.04, g.jit(STAINLESS, 0.1), 6)
            g.box("emit_led", (lx_ * 0.9 - 0.35, ly_ - 0.09, G + 5.50), (lx_ * 0.9 + 0.05, ly_ + 0.09, G + 5.53), tint=(1.0, 0.97, 0.9))
            g.anchor(f"light_{'ab'[k]}", (lx_ * 0.9 - 0.15, ly_, G + 5.5))
        for (bx, by) in ((-3.2, -40.1), (3.6, -43.0), (-9.6, -45.6)):
            bin_(g, bx, by, G + 0.035)
        z0 = G + 0.036
        for (cx, cy, n) in ((6.2, -43.2, 22), (-9.4, -45.3, 12), (3.4, -42.7, 10), (-3.0, -39.8, 9), (-7.0, -41.0, 8)):      # cigarette ends where people wait
            for _ in range(n):
                with g.at((cx + g.rng.gauss(0, 0.5), cy + g.rng.gauss(0, 0.4), z0), rot_z=g.rng.uniform(0, 180)):
                    g.box("m_cloth", (-0.013, -0.004, 0.0), (0.004, 0.004, 0.008), tint=(0.60, 0.58, 0.52), grow=False)
                    g.box("m_cloth", (0.004, -0.004, 0.0), (0.013, 0.004, 0.008), tint=(0.42, 0.26, 0.10), grow=False)
        # a delivery for the cafe: a roll cage with two cartons, left by the door
        with g.at((-9.9, -39.3, z0), rot_z=12.0):
            for (px_, py_) in ((-0.35, -0.4), (0.35, -0.4), (-0.35, 0.4), (0.35, 0.4)):
                tube(g, ST, (px_, py_, 0.12), (px_, py_, 1.65), 0.014, GALV, 5)
                g.lathe(ST, [(0.0, -0.02), (0.06, -0.02), (0.06, 0.02), (0.0, 0.02)], 8, center=(px_, py_, 0.06), tint=(0.03, 0.03, 0.03), axis="x")
            g.box(ST, (-0.37, -0.42, 0.12), (0.37, 0.42, 0.15), tint=GALV)
            for z in (0.6, 1.1, 1.65):
                for (p0, p1) in (((-0.35, -0.4), (-0.35, 0.4)), ((0.35, -0.4), (0.35, 0.4)), ((-0.35, 0.4), (0.35, 0.4))):
                    tube(g, ST, (p0[0], p0[1], z), (p1[0], p1[1], z), 0.008, GALV, 4)
            g.box("m_cloth", (-0.30, -0.36, 0.15), (0.30, 0.20, 0.55), tint=g.jit((0.36, 0.26, 0.15), 0.1))
            g.box("m_cloth", (-0.26, -0.30, 0.55), (0.22, 0.14, 0.86), tint=g.jit((0.40, 0.29, 0.17), 0.1))
            g.box("m_paint", (-0.10, -0.362, 0.30), (0.12, -0.36, 0.40), tint=(0.55, 0.55, 0.52), grow=False)
        for (lx_, ly_) in ((-11.0, -44.6), (11.0, -40.6)):                                      # stickers on the lamp masts, the bins, the shelter
            for _ in range(4):
                sticker(g, (lx_, ly_ - 0.062, G + g.rng.uniform(1.0, 1.8)), (0, -1, 0))
        for _ in range(7):
            sticker(g, (g.rng.uniform(4.3, 8.1), -43.3 - 0.008, G + g.rng.uniform(0.6, 1.9)), (0, -1, 0))
        poster(g, 8.34, -43.95, G + 0.45, (-1, 0, 0), w=1.1, h=1.7)
        cup(g, 5.6, -43.7, G + 0.50)
        cup(g, -8.3, -41.35, G + 0.77)
        bin_(g, 9.2, -43.6, G + 0.035)
        leaves(g, -11.3, -47.3, 11.3, ST_FOOT, G + 0.03, 420,
               cluster=[(-2.3, -43.0), (10.2, -41.0), (-11.0, -41.5), (2.95, -39.0), (-2.95, -30.0), (1.2, -44.8), (-10.5, -46.2), (8.0, -43.5)])


# ---------------------------------------------------------------- the whole

def build(seed=50):
    g = rs.Geo(seed)
    g._stains = []
    for sx in (-1, 1):
        platform(g, sx)
        stair(g, sx)
        lift(g, sx)
        pavilion(g, sx, cafe=sx < 0)
    canopy(g)
    forecourt(g)
    g.anchor("platform_l", (-(EDGE + BACK) / 2, 0.0, FLOOR))
    g.anchor("platform_r", ((EDGE + BACK) / 2, 0.0, FLOOR))
    return g


def station_shade(stains=()):
    """Fifteen years of use, the part the shared layer cannot know: the floor polished pale where people walk and wait
    at the gates and dark with grime along the back and in the corners; the forecourt damp and green in the viaduct's
    shade; concrete gone green-black on its north faces and at the foot of every column; timber silvered where the
    rain reaches it; dust lying in drifts on the photovoltaic glass."""
    from lib.sdf import Noise
    base = rs.weather(seed=50, drift=0.05, peel=0.22, rust_feet=[FLOOR, G + 0.03], stains=list(stains))
    nz = Noise(77)

    def fn(P, N, M=None, T=None):
        k = np.asarray(base(P, N, M, T), np.float64)
        if k.ndim == 1:
            k = np.repeat(k[:, None], 3, 1)
        P = np.asarray(P, np.float64)
        Tb = np.maximum(np.asarray(T, np.float64), 1e-3)
        Pf = P.astype(np.float32)
        n1 = nz.fbm(Pf * np.array([0.35, 0.35, 0.5], np.float32), 3)
        n2 = nz.fbm(Pf * np.array([1.6, 1.6, 1.6], np.float32) + 9.0, 3)
        ms = np.array([str(m) for m in M])
        x, y, z = P[:, 0], P[:, 1], P[:, 2]
        ax = np.abs(x)
        up = N[:, 2] > 0.5

        def mix(m, col):
            nonlocal k
            m = np.clip(m, 0.0, 1.0)[:, None]
            k = k * (1 - m) + k * m * np.asarray(col)

        floor = (ms == FLR) & up
        plat = floor & (z > 0.5)
        gate = np.zeros(len(P))
        for d in DOORS:
            gate = np.maximum(gate, np.exp(-((y - d) / 1.2) ** 2) * np.exp(-((ax - 2.7) / 0.9) ** 2))
        walk = np.exp(-((ax - 4.0) / 0.9) ** 2)
        mix(plat * (0.55 * walk + 0.95 * gate) * (0.75 + 0.5 * n2), (1.19, 1.18, 1.15))
        mix(plat * (np.clip((ax - 5.3) / 0.7, 0, 1) * (0.6 + 0.6 * np.clip(n1 + 0.4, 0, 1)) + np.clip(1.6 * n1 - 0.15, 0, 1) * 0.5
                    + np.clip((np.abs(y) - 43.0) / 2.0, 0, 1) * 0.6), (0.52, 0.50, 0.46))
        mix(plat * np.clip(1.0 - (ax - 2.0) / 0.22, 0, 1) * (ax > 1.95) * 0.75, (0.45, 0.44, 0.41))                                 # grime along the foot of the screens
        mix(plat * np.clip(2.2 * n2 - 1.0, 0, 1) * 0.55, (0.58, 0.55, 0.50))                                                        # spills and dried puddle marks
        out = floor & (z < G + 1.0)
        mix(out * np.clip(1.0 - ax / 3.4, 0, 1) * (y > -41.0) * (0.45 + 0.4 * np.clip(n1 + 0.3, 0, 1)), (0.60, 0.68, 0.52))        # the court under the viaduct: never dry
        mix(out * np.clip(1.5 * n1 - 0.1, 0, 1) * 0.45, (0.66, 0.64, 0.60))
        mix(out * np.exp(-((y + 44.2) / 0.7) ** 2) * (x > 1.0) * 0.5, (0.55, 0.55, 0.55))                                           # tyre dirt along the kerb
        conc = ms == C
        vert = np.abs(N[:, 2]) < 0.5
        mix(conc * np.clip(N[:, 1], 0, 1) * (0.40 + 0.45 * np.clip(n1 + 0.3, 0, 1)), (0.60, 0.69, 0.52))                            # north faces
        mix(conc * vert * np.clip(1.0 - (z - G) / (0.9 + 0.7 * n2), 0, 1) * 0.85, (0.46, 0.55, 0.38))                               # the foot of every column: damp and green
        mix(conc * vert * np.clip(1.0 - (z - G) / 0.22, 0, 1) * 0.6, (0.55, 0.52, 0.48))                                            # and splashed with dirt at the very bottom
        mix(conc * vert * (z > FLOOR - 1.5) * (z < FLOOR) * np.clip(0.3 + 1.4 * n2, 0, 1) * 0.5, (0.62, 0.62, 0.60))                # runs down the deck edges
        tb = ms == TB
        rib = tb * (z > FLOOR + 3.5)
        mix(rib * np.clip((ax - 6.6) / 1.4, 0, 1) * 0.75, (0.50, 0.52, 0.56))                                                       # the ribs' ends, where rain is blown in: dark and wet
        mix(rib * np.clip(-N[:, 1], 0, 1) * np.clip((ax - 4.5) / 3.0, 0, 1) * 0.55, (0.86, 0.96, 1.12))                             # their south faces toward the edge: silvered by the sun
        seat = np.zeros(len(P))
        for xp in [-8.1 + 16.2 * j / 12 for j in range(13)]:
            seat = np.maximum(seat, np.exp(-((x - xp) / 0.10) ** 2))
        mix(rib * seat * np.clip(0.4 + n2, 0, 1) * 0.5, (0.60, 0.58, 0.56))                                                         # a dark run below every purlin seat
        mix(tb * vert * np.clip(1.0 - (z - G - 0.2) / 1.2, 0, 1) * (z < G + 2.0) * 0.5, (0.60, 0.62, 0.60))                         # boarding dark at its foot
        pv = ms == PV
        d = (pv * np.clip(0.15 + 1.2 * n1 + 0.5 * n2, 0, 1) * 0.6)[:, None]
        k = k * (1 - d) + (np.array([0.085, 0.082, 0.072]) / Tb) * d                                                                # dust and pollen in drifts
        rg = ms == "foliage_roofgarden"
        mix(rg * np.clip(1.4 * n1 - 0.1, 0, 1) * 0.6, (1.0, 0.86, 0.60))                                                            # dry patches
        mix(rg * np.clip(-1.4 * n1 - 0.1, 0, 1) * 0.5, (0.72, 0.92, 0.62))
        return np.clip(k, 0.0, 12.0)
    return fn


NOTES = ("The 2050 station on the maglev line, fifteen years in use: 96 m of elevated side platforms under a canopy of glulam ribs and photovoltaic glass, a stair and a lift "
         "each side, two concourse pavilions with flowering roof gardens under the platforms and a forecourt in front (bicycle racks, shuttle bay, cafe tables). "
         "FRAME: the line runs along Y, x = 0 is the guideway's axis, z = 0 is the RUNNING SURFACE in the middle of the station; the ground is at z = -9.0 (ground_z); the "
         "concourse's front faces -Y; exported with ground=False. The guideway is NOT in this mesh: lay guideway_beam_16m_bare (six of them, y = -48 .. +48) and the pylons "
         "(y = -48, -32, ... +48) through it; the station's own columns stand at y = +/-8, +/-24, +/-40 and nothing of it is nearer the axis than 1.94 m except the platform "
         "nosing (1.80 m, z = 0.88 .. 1.00). Slot glass_clear is glass people see THROUGH (edge screens, balustrades, lift shafts, shelter, shop fronts, the canopy's "
         "crown): give it a translucent material; it is exported as alpha blend. Platform top z = +1.00 (the train's floor), gates at the train's six doors a side for a three-car set standing centred "
         "(platform.gates_y). Vertex colour RGB is tint and must multiply base colour; alpha is sway on foliage_weeds only. No text anywhere: the boards carry bars and lines.")


def main():
    lib.reset()
    g = build()
    rs.quick_report(g, "guideway_station_a", ignore=("ground_contact", "attachments", "not_too_perfect", "floating", "triangle_budget"))
    ob = rs.finish(g, "guideway_station_a", shade=station_shade(g._stains))
    b = [ob.matrix_world @ __import__("mathutils").Vector(v) for v in ob.bound_box]
    print("guideway_station_a tris", shapes.tri_count(ob), "bounds x", round(min(v.x for v in b), 2), round(max(v.x for v in b), 2), "y", round(min(v.y for v in b), 2),
          round(max(v.y for v in b), 2), "z", round(min(v.z for v in b), 2), round(max(v.z for v in b), 2))
    vs = np.array([tuple(ob.matrix_world @ v.co) for v in ob.data.vertices])
    hi, lo = vs[(vs[:, 2] > 0.87) & (vs[:, 2] < FLOOR + 5.9)], vs[(vs[:, 2] > -2.0) & (vs[:, 2] <= 0.87)]
    c_hi, c_lo = float(np.abs(hi[:, 0]).min()), float(np.abs(lo[:, 0]).min())
    print("the way through: nearest thing to the axis at train height %.3f m (the nosing), beside the beam %.3f m" % (c_hi, c_lo))
    if c_hi < EDGE - 0.006 or c_lo < STRUCT - 0.006:
        raise RuntimeError("guideway_station_a: something stands in the train's way")
    if "noexport" not in rs.ARGS:
        extra = dict(era=2050, age=0.45, damp=0.4, ground_z=G, running_height_m=-G, length_m=96.0, height_m=round(max(v.z for v in b) - G, 2),
                     platform=dict(floor_z=FLOOR, nosing_x=EDGE, structure_x=STRUCT, back_x=BACK, y=[-PY, PY], sides="both", gates_y=list(DOORS), gate_clear_m=1.9,
                                   note="gates stand where a three-car set (76.8 m) centred on y = 0 has its doors"),
                     guideway=dict(beam="guideway_beam_16m_bare", beams_y=[-40.0, -24.0, -8.0, 8.0, 24.0, 40.0], pylons_y=[-48.0, -32.0, -16.0, 0.0, 16.0, 32.0, 48.0],
                                   own_columns_y=list(COLS_Y), note="the guideway is not part of this mesh"),
                     track_openings=[dict(min=[-(EDGE - 0.005), -100.0, 0.87], max=[EDGE - 0.005, 100.0, FLOOR + 5.9]),
                                     dict(min=[-(STRUCT - 0.005), -100.0, G], max=[STRUCT - 0.005, 100.0, 0.87])])
        # strict=False: a 96 m station with its planting is over the 60,000-triangle guideline for one building (it stands on twelve tiles)
        rs.export_asset(ob, "guideway_station_a", anchors=g.anchors, footprint=[3, 12], notes=NOTES, ground=False, extra=extra, wmask_ground_z=G, strict=False)


if __name__ == "__main__":
    main()
