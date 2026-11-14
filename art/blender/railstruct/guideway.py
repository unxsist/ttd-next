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

CONC = (0.95, 0.95, 0.95)
FLOOR_T, FLOOR_OUT = (0.84, 0.84, 0.84), (0.70, 0.69, 0.67)
GLULAM, CLAD = (0.95, 0.78, 0.56), (0.92, 0.90, 0.86)
PAINT, DARK, STAINLESS = (0.40, 0.41, 0.41), (0.035, 0.037, 0.040), (0.50, 0.50, 0.50)
PV_T = (0.012, 0.016, 0.028)
YELLOW = (0.50, 0.38, 0.08)
RUSTY = (0.20, 0.085, 0.040)
LEAF = [(0.030, 0.070, 0.022), (0.045, 0.090, 0.028), (0.070, 0.110, 0.035)]
DEAD = [(0.16, 0.10, 0.04), (0.11, 0.07, 0.03), (0.20, 0.14, 0.05)]


def arc_z(x):
    return ZC - R_ARC + math.sqrt(R_ARC ** 2 - x * x)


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
            n = 14
            for i in range(n):                                                                   # in lifts, so the foot can go green
                g.box(C, (pa, y - 0.95, G - 0.2 + (FLOOR - 2.29 - G + 0.2) * i / n), (pb, y + 0.95, G - 0.2 + (FLOOR - 2.29 - G + 0.2) * (i + 1) / n), tint=CONC,
                      skip=("-z",) if i else ())
        for sy in (-1, 1):                                                                       # end walls
            ya, yb = sorted((sy * (PY - 0.12), sy * PY))
            g.box(C, (xa, ya, FLOOR), (xb, yb, FLOOR + 1.15), ch=0.01, tint=CONC)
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
        leaves(g, fx[0], ya, fx[1], yb, FLOOR, 150, cluster=corners)


# ---------------------------------------------------------------- the canopy

def canopy(g):
    with g.group("canopy"):
        nseg = 16
        xs = [-SPAN + 2 * SPAN * i / nseg for i in range(nseg + 1)]
        for y in RIBS:                                                                           # glulam ribs
            t = g.jit(GLULAM, 0.07)
            for i in range(nseg):
                x0, x1 = xs[i], xs[i + 1]
                v = [(x0, y - 0.11, arc_z(x0) - 0.72), (x1, y - 0.11, arc_z(x1) - 0.72), (x1, y + 0.11, arc_z(x1) - 0.72), (x0, y + 0.11, arc_z(x0) - 0.72),
                     (x0, y - 0.11, arc_z(x0)), (x1, y - 0.11, arc_z(x1)), (x1, y + 0.11, arc_z(x1)), (x0, y + 0.11, arc_z(x0))]
                fs = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6)] + ([(0, 4, 7, 3)] if i == 0 else []) + ([(1, 2, 6, 5)] if i == nseg - 1 else [])
                g.convex(TB, v, fs, t)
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
                g.box(ST, (-0.045, -CAN_Y, 0.275), (0.045, CAN_Y, 0.30), tint=g.jit(STAINLESS, 0.1))
                if j in (3, 9):                                                                  # LED lines over the platforms; one length has failed
                    for k in range(19):
                        ya = -CAN_Y + 1.0 + 4.0 * k
                        g.box("emit_led", (-0.03, ya, -0.035), (0.03, ya + 3.6, -0.008), tint=(1.0, 1.0, 1.0) if not (j == 9 and k == 6) else (0.04, 0.04, 0.04), grow=False)
        ny = int(2 * CAN_Y / 2.0)
        for j in range(npur - 1):                                                                # photovoltaic glass, clear glass over the track
            a = frames[j][0] + frames[j][1] * 0.268
            b = frames[j + 1][0] + frames[j + 1][1] * 0.268
            xm = (px[j] + px[j + 1]) / 2
            for k in range(ny):
                y0, y1 = -CAN_Y + 2.0 * k + 0.02, -CAN_Y + 2.0 * (k + 1) - 0.02
                pts = [(a[0] + 0.05, y0, a[2]), (b[0] - 0.05, y0, b[2]), (b[0] - 0.05, y1, b[2]), (a[0] + 0.05, y1, a[2])]
                if abs(xm) < 1.5:
                    pane(g, pts, (0, 0, 1))
                else:
                    r = g.rng.random()
                    pane(g, pts, (0, 0, 1), PV, g.jit(PV_T if r > 0.03 else (0.030, 0.034, 0.045), 0.25, 0.06))       # one in thirty replaced by a newer, bluer module
        g._iron = True
        for sx in (-1, 1):                                                                       # gutters
            xa, xb = sorted((sx * 8.22, sx * 8.52))
            g.box("m_paint", (xa, -CAN_Y, arc_z(8.4) - 0.20), (xb, CAN_Y, arc_z(8.4) - 0.04), tint=PAINT)
        g._iron = False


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
        for _ in range(26):
            px, py = g.rng.uniform(ra + 0.5, rb - 0.5), g.rng.uniform(y0 - 1.2, y1)
            if lx[0] - 0.6 < px < lx[1] + 0.6 and LIFT[2] - 0.6 < py < LIFT[3] + 0.6:
                continue
            shrub(g, (px, py, zt + 0.15), g.rng.uniform(0.25, 0.5), g.rng.uniform(0.18, 0.4), n=50,
                  flowers=g.rng.choice(((0.75, 0.60, 0.06), (0.80, 0.78, 0.70), (0.45, 0.16, 0.42), (0.70, 0.22, 0.16))))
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
        leaves(g, -11.3, -47.3, 11.3, ST_FOOT, G + 0.03, 260,
               cluster=[(-2.3, -43.0), (10.2, -41.0), (-11.0, -41.5), (2.95, -39.0), (-2.95, -30.0), (1.2, -44.8), (-10.5, -46.2), (8.0, -43.5)])


# ---------------------------------------------------------------- the whole

def build(seed=50):
    g = rs.Geo(seed)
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


def station_shade():
    """Fifteen years of use, the part the shared layer cannot know: the floor polished pale where people walk and wait
    at the gates and dark with grime along the back and in the corners; the forecourt damp and green in the viaduct's
    shade; concrete gone green-black on its north faces and at the foot of every column; timber silvered where the
    rain reaches it; dust lying in drifts on the photovoltaic glass."""
    from lib.sdf import Noise
    base = rs.weather(seed=50, drift=0.05, peel=0.22, rust_feet=[FLOOR, G + 0.03])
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
        mix(plat * (0.55 * walk + 0.95 * gate) * (0.75 + 0.5 * n2), (1.17, 1.16, 1.13))
        mix(plat * (np.clip((ax - 5.5) / 0.8, 0, 1) * (0.45 + 0.6 * np.clip(n1 + 0.4, 0, 1)) + np.clip(1.6 * n1 - 0.25, 0, 1) * 0.35
                    + np.clip((np.abs(y) - 43.0) / 2.0, 0, 1) * 0.5), (0.60, 0.585, 0.55))
        out = floor & (z < G + 1.0)
        mix(out * np.clip(1.0 - ax / 3.4, 0, 1) * (y > -41.0) * (0.45 + 0.4 * np.clip(n1 + 0.3, 0, 1)), (0.60, 0.68, 0.52))        # the court under the viaduct: never dry
        mix(out * np.clip(1.5 * n1 - 0.1, 0, 1) * 0.45, (0.66, 0.64, 0.60))
        mix(out * np.exp(-((y + 44.2) / 0.7) ** 2) * (x > 1.0) * 0.5, (0.55, 0.55, 0.55))                                           # tyre dirt along the kerb
        conc = ms == C
        vert = np.abs(N[:, 2]) < 0.5
        mix(conc * np.clip(N[:, 1], 0, 1) * (0.40 + 0.45 * np.clip(n1 + 0.3, 0, 1)), (0.60, 0.69, 0.52))                            # north faces
        mix(conc * vert * np.clip(1.0 - (z - G) / (0.7 + 0.5 * n2), 0, 1) * 0.65, (0.52, 0.60, 0.45))                               # the foot of every column
        mix(conc * vert * (z > FLOOR - 1.5) * (z < FLOOR) * np.clip(0.3 + 1.4 * n2, 0, 1) * 0.5, (0.62, 0.62, 0.60))                # runs down the deck edges
        tb = ms == TB
        mix(tb * np.clip((ax - 6.9) / 1.3, 0, 1) * (z > 2.0) * 0.6, (0.62, 0.70, 0.80))                                             # the ribs' wet ends, silvered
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
    ob = rs.finish(g, "guideway_station_a", shade=station_shade())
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
        rs.export_asset(ob, "guideway_station_a", anchors=g.anchors, footprint=[3, 12], notes=NOTES, ground=False, extra=extra, wmask_ground_z=G)


if __name__ == "__main__":
    main()
