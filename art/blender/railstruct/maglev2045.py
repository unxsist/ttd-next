"""station_2045_maglev_a: the maglev station of The Quiet (docs/art/eras.md 5.2 and 7.6; concept art/2d/concept/eras/rail_2050).

    tools/buildpc/bl.sh railstruct art/blender/railstruct/maglev2045.py [--only=bay,entry,end] [--norender] [--nomask]

One long timber-ribbed roof sweeping over two elevated side platforms, glass edge doors, glass side walls, white concrete
piers that branch into the roof, and a planted plaza under it all. It is MODULAR in 16 m bays so it can be as long as
the train (a 12-car Swift set is 334 m: 21 bays):
  station_2045_maglev_a          one 16 m bay (y = -8 .. +8)
  station_2045_maglev_entry_a    the same bay with the ways down: a switchback stair each side, a glass lift on the west
                                 (+X) side and a glass ticket hall and cafe under the platforms
  station_2045_maglev_end_a      the roof's end, 8 m (y = 0 .. +8 beyond the last bay's joint), turned 180 degrees for the
                                 other end

Frame (as the guideway contract): the line runs along Y, x = 0 is the guideway's axis, z = 0 is the RUNNING SURFACE; the
ground (the plaza) is at z = -9.0, so the platforms at z = +1.0 stand 10 m up. The guideway itself is not in these
meshes. Train: Swift, body 3.7 m wide (|x| <= 1.85), 3.6 m tall above the running surface: the platform edge is at
|x| = 1.95, the edge doors at 2.10, and nothing else of the station is nearer the axis than 2.05 below the platform.
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct.guideway import (bench, bike, bin_, cells_plain, cup, grass, leaves, pane, shrub, sticker, tree, tube, GLC, LEAF, DEAD,  # noqa: E402
                                 STICK, GRASS, SEDUM)

WC, FLR, TB, ST, PV, GL = "m_stone_concrete_white", "m_paving_2050", "m_timber_boards", "m_steel", "m_solar", "glass_clear"
G, F = -9.0, 1.0
EDGE, DOORS_X, PX, WALL_X = 1.95, 2.10, 9.0, 9.25
RX, ZC, ZE = 13.6, 13.0, 6.6          # roof: half span at the eaves, crown and eaves heights above the running surface
WHITE = (0.93, 0.92, 0.89)
GLULAM = (0.98, 0.84, 0.64)
STEEL_W = (0.80, 0.80, 0.78)
DARK = (0.04, 0.042, 0.045)
PV_T = (0.012, 0.016, 0.028)
FLOOR_T = (0.95, 0.94, 0.92)
PLAZA_T = (0.88, 0.87, 0.85)
RIBS_Y = (-6.0, -2.0, 2.0, 6.0)
BAY = 16.0


def roof_z(x, k=1.0):
    t = min(abs(x) / (RX * k), 1.0)
    return ZE + (ZC - ZE) * (1.0 - t ** 2.2) if k == 1.0 else ZE * k + (ZC - ZE) * k * (1.0 - t ** 2.2)


def curve(k=1.0, n=28):
    return [(x, roof_z(x, k)) for x in np.linspace(-RX * k, RX * k, n + 1)]


def glulam(g, pts, y, w=0.26, D=0.95, nlam=9, seed_tone=None):
    """A glulam member along a polyline in the XZ plane at y: nlam lamellae each its own tone, laid on the photographed
    board with the grain along the member; D deep below the line, w wide; dark end grain."""
    P = np.asarray(pts, float)
    nrm = []
    for i in range(len(P)):
        a, b = P[max(i - 1, 0)], P[min(i + 1, len(P) - 1)]
        t = (b - a) / np.linalg.norm(b - a)
        nrm.append(np.array((-t[1], t[0])))                    # left normal: up for a member running +X
    tones = [g.jit(GLULAM, 0.10, 0.03) for _ in range(nlam)]
    s = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    uo = g.rng.randrange(11)
    for l in range(nlam):
        d0, d1 = D * l / nlam, D * (l + 1) / nlam
        u0 = ((uo + l) % 11) / 11.0 + 0.026
        u1 = u0 + 0.04
        for i in range(len(P) - 1):
            a0, a1 = P[i] - nrm[i] * d0, P[i + 1] - nrm[i + 1] * d0
            b0, b1 = P[i] - nrm[i] * d1, P[i + 1] - nrm[i + 1] * d1
            uv = [(u0, s[i] / 1.8), (u0, s[i + 1] / 1.8), (u1, s[i + 1] / 1.8), (u1, s[i] / 1.8)]
            for yy, flip in ((y - w / 2, False), (y + w / 2, True)):
                q = [(a0[0], yy, a0[1]), (a1[0], yy, a1[1]), (b1[0], yy, b1[1]), (b0[0], yy, b0[1])]
                g.add(TB, q, [(3, 2, 1, 0) if flip else (0, 1, 2, 3)], tones[l], uv=[uv[::-1] if flip else uv])
    for i in range(len(P) - 1):                                 # top and soffit faces
        for d, n_ in ((0.0, 1), (D, -1)):
            a0, a1 = P[i] - nrm[i] * d, P[i + 1] - nrm[i + 1] * d
            q = [(a0[0], y - w / 2, a0[1]), (a1[0], y - w / 2, a1[1]), (a1[0], y + w / 2, a1[1]), (a0[0], y + w / 2, a0[1])]
            g.add(TB, q, [(0, 3, 2, 1) if n_ > 0 else (0, 1, 2, 3)], tones[-1 if n_ > 0 else 0])
    for i in (0, len(P) - 1):                                   # end grain
        a, b = P[i], P[i] - nrm[i] * D
        q = [(a[0], y - w / 2, a[1]), (a[0], y + w / 2, a[1]), (b[0], y + w / 2, b[1]), (b[0], y - w / 2, b[1])]
        g.add(TB, q, [(0, 1, 2, 3) if i == 0 else (3, 2, 1, 0)], tuple(c * 0.5 for c in GLULAM))


def oval_shaft(g, x, y, z0, z1, r0, r1, ry_k=0.62, seg=14, rings=12, mat=WC, tint=WHITE):
    """A tapering oval pier, in rings so rain streaks have vertices."""
    V, F_ = [], []
    for j in range(rings + 1):
        t = j / rings
        r = r0 + (r1 - r0) * t
        z = z0 + (z1 - z0) * t
        for i in range(seg):
            a = 2 * math.pi * i / seg
            V.append((x + r * math.cos(a), y + r * ry_k * math.sin(a), z))
    for j in range(rings):
        for i in range(seg):
            F_.append((j * seg + i, j * seg + (i + 1) % seg, (j + 1) * seg + (i + 1) % seg, (j + 1) * seg + i))
    g.add(mat, V, F_, tint, smooth=True)


def tree_pier(g, sx, y, x=11.3):
    """The white pier at x = sx * x: an oval shaft from the plaza to just above the platform's level, then two arms
    that split along the line and run up into the ribs either side (y +- 2)."""
    x = sx * x
    oval_shaft(g, x, y, G - 0.3, F + 2.4, 0.95, 0.62)
    for dy in (-2.0, 2.0):
        xr = sx * (RX - 1.6)
        p0 = np.array((x, y, F + 2.2))
        p1 = np.array((xr, y + dy, roof_z(xr) - 0.9))
        n = 10
        for k in range(n):
            a, b = p0 + (p1 - p0) * k / n, p0 + (p1 - p0) * (k + 1) / n
            tube(g, WC, tuple(a), tuple(b), 0.55 - 0.30 * (k + 0.5) / n, WHITE, 12)


def platform(g, sx, y0, y1, entry=False):
    def X(a, b):
        return sorted((sx * a, sx * b))
    xa, xb = X(EDGE, PX)
    g.box(WC, (xa, y0, F - 0.42), (xb, y1, F - 0.02), tint=WHITE, grow=False)
    rs.paving(g, *X(EDGE + 0.02, PX - 0.02)[:1], y0 + 0.01, X(EDGE + 0.02, PX - 0.02)[1], y1 - 0.01, F, mat=FLR, tint=FLOOR_T, cell=0.6)
    ea, eb = X(EDGE, EDGE + 0.12)                               # the nosing
    g.box(WC, (ea, y0, F - 0.32), (eb, y1, F + 0.002), tint=WHITE, grow=False)
    ta, tb = X(EDGE + 0.36, EDGE + 0.66)                        # the tactile strip, pale grey studs worn in places
    g.box("m_paint", (ta, y0 + 0.01, F + 0.004), (tb, y1 - 0.01, F + 0.010), tint=g.jit((0.62, 0.62, 0.60), 0.05), skip=("-z",))
    for y in ([y0 + (y1 - y0) * 0.5] if y1 - y0 < 20 else [y0 + 8.0, y1 - 8.0]):           # cross-beams to the piers, deep at the pier
        xp = 14.0 if entry else 11.3
        g.prism(WC, [(sx * (EDGE + 0.2), F - 0.42), (sx * xp, F - 0.42), (sx * xp, F - 1.6), (sx * 5.0, F - 1.0)] if sx > 0 else
                [(sx * xp, F - 0.42), (sx * (EDGE + 0.2), F - 0.42), (sx * 5.0, F - 1.0), (sx * xp, F - 1.6)], y - 0.4, y + 0.4, axis="y", tint=WHITE)
    # glass edge doors: a fixed pane and a door pair, alternately, 2 m each
    xd = sx * DOORS_X
    n = int(round((y1 - y0) / 2.0))
    for k in range(n):
        ya, yb = y0 + 2.0 * k, y0 + 2.0 * (k + 1)
        g.box(ST, (xd - 0.04, ya - 0.03, F), (xd + 0.04, ya + 0.03, F + 2.45), tint=STEEL_W)
        pane(g, [(xd, ya + 0.04, F + 0.05), (xd, yb - 0.04, F + 0.05), (xd, yb - 0.04, F + 2.30), (xd, ya + 0.04, F + 2.30)], (1, 0, 0))
        if k % 2:
            g.box(ST, (xd - 0.012, (ya + yb) / 2 - 0.01, F + 0.05), (xd + 0.012, (ya + yb) / 2 + 0.01, F + 2.30), tint=STEEL_W)
            la, lb = sorted((xd - sx * 0.05, xd - sx * 0.042))
            g.box("emit_led", (la, ya + 0.6, F + 2.36), (lb, yb - 0.6, F + 2.40), tint=(0.85, 0.95, 1.0), grow=False)
            for _ in range(g.rng.randrange(0, 3)):
                sticker(g, (xd + sx * 0.002, g.rng.uniform(ya + 0.2, yb - 0.2), F + g.rng.uniform(0.8, 1.6)), (sx, 0, 0))
    g.box(ST, (xd - 0.05, y0, F + 2.30), (xd + 0.05, y1, F + 2.48), tint=STEEL_W)
    # the side wall of glass up to the roof, white mullions every 2 m, transoms every 3 m
    xw = sx * WALL_X
    zt = roof_z(WALL_X) - 0.95
    for k in range(int(round((y1 - y0) / 2.0)) + 1):
        y = y0 + 2.0 * k
        g.box(ST, (xw - 0.05, y - 0.06, F), (xw + 0.05, y + 0.06, zt), tint=STEEL_W)
    for z in (F, F + 3.0, F + 6.0, zt - 0.08):
        g.box(ST, (xw - 0.05, y0, z), (xw + 0.05, y1, z + 0.08), tint=STEEL_W)
    for k in range(int(round((y1 - y0) / 2.0))):
        ya, yb = y0 + 2.0 * k + 0.06, y0 + 2.0 * (k + 1) - 0.06
        for (za, zb) in ((F + 0.08, F + 3.0), (F + 3.08, F + 6.0), (F + 6.08, zt - 0.08)):
            if zb > za:
                pane(g, [(xw, ya, za), (xw, yb, za), (xw, yb, zb), (xw, ya, zb)], (1, 0, 0))
    # furniture: a timber bench, a bin, a slim departures totem with its amber lines, a planter of grasses
    xb_ = sx * 6.2
    if not entry:
        bench(g, xb_, y0 + 5.0, F + 0.004, L=2.4)
        bin_(g, xb_ + sx * 0.8, y0 + 7.0, F + 0.004)
        for (px, py) in ((sx * 7.6, y0 + 11.0),):
            g.box(TB, (px - 0.5, py - 1.2, F), (px + 0.5, py + 1.2, F + 0.55), tint=g.jit(GLULAM, 0.1))
            for _ in range(7):
                grass(g, (px + g.rng.uniform(-0.35, 0.35), py + g.rng.uniform(-1.0, 1.0), F + 0.53), g.rng.uniform(0.4, 0.75), n=14, tint=g.rng.choice(GRASS))
        if g.rng.random() < 0.6:
            cup(g, xb_ + 0.1, y0 + 5.4, F + 0.464)
    else:
        xt = sx * 5.2
        g.box(ST, (xt - 0.08, -0.35, F), (xt + 0.08, 0.35, F + 2.2), ch=0.02, tint=DARK)
        for r in range(6):
            if g.rng.random() < 0.85:
                fa, fb = sorted((xt - sx * 0.084, xt - sx * 0.081))
                g.box("emit_screen", (fa, -0.28, F + 1.9 - r * 0.14), (fb, -0.28 + g.rng.uniform(0.2, 0.55), F + 1.94 - r * 0.14), tint=(1.0, 0.75, 0.35), grow=False)
    fx = X(EDGE + 0.3, PX - 0.3)
    leaves(g, fx[0], y0 + 0.2, fx[1], y1 - 0.2, F, 40, cluster=[(sx * (PX - 0.5), y0 + 3.0), (sx * (EDGE + 0.8), y1 - 2.0)], size=0.05)


def roof(g, y0, y1, ribs, k_of=lambda y: 1.0):
    for y in ribs:
        glulam(g, curve(k_of(y)), y)
    # purlins (glulam, smaller) every 1.7 m across, running along the line between the ribs
    xs = np.linspace(-RX + 0.6, RX - 0.6, 17)
    for x in xs:
        z = roof_z(x)
        g.box(TB, (x - 0.08, y0, z - 0.03), (x + 0.08, y1, z + 0.20), tint=g.jit(GLULAM, 0.08), grow=False)
    # the cover: clear glass along the crown, solar glass on the flanks; a bluer module here and there
    for i in range(len(xs) - 1):
        xa_, xb_ = xs[i], xs[i + 1]
        xm = (xa_ + xb_) / 2
        for j in range(int(round((y1 - y0) / 2.0))):
            ya, yb = y0 + 2.0 * j + 0.02, y0 + 2.0 * (j + 1) - 0.02
            pts = [(xa_ + 0.05, ya, roof_z(xa_) + 0.22), (xb_ - 0.05, ya, roof_z(xb_) + 0.22), (xb_ - 0.05, yb, roof_z(xb_) + 0.22), (xa_ + 0.05, yb, roof_z(xa_) + 0.22)]
            if abs(xm) < 6.0 or abs(xm) > 11.2:                  # clear glass over the platforms and the track: the ribs read from above
                pane(g, pts, (0, 0, 1))
            else:
                r = g.rng.random()
                t = g.jit((0.012, 0.024, 0.055), 0.1) if r < 0.05 else (g.jit((0.05, 0.045, 0.036), 0.2) if r < 0.10 else g.jit(PV_T, 0.3, 0.08))
                pane(g, pts, (0, 0, 1), PV, t)
                if g.rng.random() < 0.06:                        # bird lime
                    c = np.array(((xa_ + xb_) / 2 + g.rng.uniform(-0.5, 0.5), g.rng.uniform(ya, yb), roof_z(xm) + 0.24))
                    g.poly("m_paint", [tuple(c + np.array((math.cos(q) * 0.06, math.sin(q) * 0.06, 0.0))) for q in np.linspace(0, 2 * math.pi, 7)[:-1]], (0, 0, 1),
                           (0.55, 0.55, 0.50))
    # white steel eaves fascia and gutter, leaves in it
    for sx in (-1, 1):
        xa_, xb_ = sorted((sx * (RX - 0.1), sx * (RX + 0.08)))
        g.box(ST, (xa_, y0, ZE - 0.75), (xb_, y1, ZE + 0.28), tint=g.jit(STEEL_W, 0.05))
        leaves(g, *sorted((sx * (RX - 0.35), sx * (RX - 0.1))), y0, y1, ZE + 0.20, 0)


def plaza(g, y0, y1, entry=False):
    g.box(WC, (-16.0, y0, G - 0.25), (16.0, y1, G + 0.03), tint=WHITE, skip=("-z",))
    rs.paving(g, -15.95, y0 + 0.01, 15.95, y1 - 0.01, G + 0.03, mat=FLR, tint=PLAZA_T, cell=0.8)
    if entry:
        return
    for sx in (-1, 1):                                          # a planted bed under each platform, edged in timber
        xa, xb = sorted((sx * 5.6, sx * 8.6))
        ya, yb = y0 + 1.5, y1 - 1.5
        g.box(TB, (xa, ya, G), (xb, yb, G + 0.42), tint=g.jit(GLULAM, 0.12), skip=("-z",))
        g.box("m_earth", (xa + 0.08, ya + 0.08, G + 0.36), (xb - 0.08, yb - 0.08, G + 0.40), tint=(0.5, 0.45, 0.4), skip=("-z",))
        for _ in range(26):
            grass(g, (g.rng.uniform(xa + 0.3, xb - 0.3), g.rng.uniform(ya + 0.3, yb - 0.3), G + 0.39), g.rng.uniform(0.45, 0.95), n=16, tint=g.rng.choice(GRASS))
        for _ in range(5):
            shrub(g, (g.rng.uniform(xa + 0.5, xb - 0.5), g.rng.uniform(ya + 0.5, yb - 0.5), G + 0.39), g.rng.uniform(0.3, 0.5), g.rng.uniform(0.25, 0.45), n=60,
                  flowers=g.rng.choice(((0.62, 0.24, 0.34), (0.80, 0.78, 0.70), (0.72, 0.58, 0.08), None)))
        bench(g, sx * 4.6, y0 + 4.0, G + 0.035, L=2.0)
    for k, x in enumerate((-13.8, -13.1, -12.4, 12.4, 13.1)):
        bike(g, x, y0 + 12.0 + 0.3 * (k % 2), G + 0.035, 90.0 + g.rng.uniform(-8, 8), g.rng.choice(((0.25, 0.04, 0.03), (0.03, 0.08, 0.20), (0.02, 0.02, 0.02), (0.3, 0.3, 0.3))))
    leaves(g, -15.5, y0 + 0.2, 15.5, y1 - 0.2, G + 0.03, 90, cluster=[(-11.3, y0 + 8.5), (11.3, y0 + 8.5), (-4.0, y1 - 1.0)])


def stair_down(g, sx):
    """The ways down in the side aisle outside the glass wall: a straight stair of three flights (19 steps of 0.175 m,
    0.30 m going) with landings, x 9.55 .. 11.35, climbing toward +Y from the plaza at y = -14 to the platform at
    y = 6.3; beside it an escalator, x 11.6 .. 12.9, at 30 degrees from y = -12.2 to 5.1; the top landing bridges
    through the glass wall onto the platform at y 5.1 .. 7.9."""
    rise, run = (F - G) / 57, 0.30
    la, lb = sorted((sx * 9.55, sx * 11.35))
    y, z = -14.0, G
    for fl in range(3):
        for i in range(19):
            g.box(WC, (la, y + run * i - 0.01, z + rise * (i + 1) - 0.25), (lb, y + run * (i + 1) + 0.01, z + rise * (i + 1)), tint=g.jit(WHITE, 0.02), grow=False)
        y1, z1 = y + 19 * run, z + 19 * rise
        for xx in (la + 0.02, lb - 0.02):
            pane(g, [(xx, y, z + 0.15), (xx, y1, z1 + 0.15), (xx, y1, z1 + 1.0), (xx, y, z + 1.0)], (1, 0, 0))
            tube(g, TB, (xx, y, z + 1.02), (xx, y1, z1 + 1.02), 0.03, GLULAM, 6)
        g.box(WC, (la, y1 - 0.02, z1 - 0.3), (lb, y1 + 1.6, z1), tint=WHITE, grow=False)        # landing
        oval_shaft(g, (la + lb) / 2, y1 + 0.8, G - 0.2, z1 - 0.3, 0.22, 0.2, ry_k=1.0, seg=10, rings=4)
        y, z = y1 + 1.6, z1
    ea, eb = sorted((sx * 11.6, sx * 12.9))                     # the escalator
    yb, ye = -12.2, -12.2 + (F - G) / math.tan(math.radians(30))
    ang = math.radians(30)
    L = (ye - yb) / math.cos(ang)
    with g.at(M=rs.frame_axes((0.0, yb, G), (1, 0, 0), (0, math.cos(ang), math.sin(ang)), (0, -math.sin(ang), math.cos(ang)))):
        g.box(ST, (ea, -1.0, -0.9), (eb, L + 1.0, -0.05), tint=STEEL_W)                         # the truss casing
        for i in range(int(L / 0.42)):
            g.box(ST, (ea + 0.12, 0.42 * i, -0.05), (eb - 0.12, 0.42 * i + 0.40, 0.02), tint=DARK, grow=False)
        for xx in (ea + 0.06, eb - 0.06):
            pane(g, [(xx, -0.8, 0.05), (xx, L + 0.8, 0.05), (xx, L + 0.8, 0.95), (xx, -0.8, 0.95)], (1, 0, 0))
            g.box("m_paint", (xx - 0.04, -0.9, 0.95), (xx + 0.04, L + 0.9, 1.03), tint=DARK)      # black handrail
    oval_shaft(g, (ea + eb) / 2, -2.0, G - 0.2, G + 5.4, 0.25, 0.22, ry_k=1.0, seg=10, rings=4)
    ba, bb = sorted((sx * (PX - 0.05), sx * 12.9))               # the top landing and its bridge onto the platform
    g.box(WC, (ba, 5.1, F - 0.42), (bb, 7.9, F), tint=WHITE, grow=False)
    g.box(WC, (sorted((sx * 11.6, sx * 12.9))[0], -13.4, G), (sorted((sx * 11.6, sx * 12.9))[1], -12.2, G + 0.05), tint=WHITE)
    g.anchor(f"stair_foot_{'w' if sx > 0 else 'e'}", (sx * 10.45, -14.3, G))
    g.anchor(f"escalator_foot_{'w' if sx > 0 else 'e'}", (sx * 12.25, -13.0, G))


def lift_tower(g, sx):
    x0, x1, y0, y1 = 9.55, 11.6, 9.0, 11.4
    xa, xb = sorted((sx * x0, sx * x1))
    top = F + 3.3
    for xx in (xa, xb):
        for yy in (y0, y1):
            g.box(ST, (xx - 0.06, yy - 0.06, G), (xx + 0.06, yy + 0.06, top), tint=STEEL_W)
    for z in np.linspace(G + 0.1, top, 6):
        for (p, q) in (((xa, y0), (xb, y0)), ((xa, y1), (xb, y1)), ((xa, y0), (xa, y1)), ((xb, y0), (xb, y1))):
            g.box(ST, (min(p[0], q[0]) - 0.04, min(p[1], q[1]) - 0.04, z - 0.04), (max(p[0], q[0]) + 0.04, max(p[1], q[1]) + 0.04, z + 0.04), tint=STEEL_W)
    for (p, q, n) in (((xa, y0), (xb, y0), (0, -1, 0)), ((xa, y1), (xb, y1), (0, 1, 0)), ((sx * x1, y0), (sx * x1, y1), (1, 0, 0))):
        pane(g, [(p[0], p[1], G + 0.1), (q[0], q[1], G + 0.1), (q[0], q[1], top), (p[0], p[1], top)], n)
    g.box(ST, (xa + 0.2, y0 + 0.2, G + 4.0), (xb - 0.2, y1 - 0.2, G + 6.4), tint=DARK)
    ba, bb = sorted((sx * (PX - 0.05), sx * x0))
    g.box(WC, (ba, y0 + 0.3, F - 0.42), (bb, y1 - 0.3, F), tint=WHITE, grow=False)
    g.anchor(f"lift_{'w' if sx > 0 else 'e'}", (sx * (x0 + x1) / 2, (y0 + y1) / 2, G))


def hall(g):
    """The ticket hall and cafe under the platforms: a glass box with a timber roof, x -8 .. 8 between the guideway's
    pylon line and the plaza, y -7 .. 7; the guideway's axis runs over it (its pylons stand at the bay joints)."""
    x0, x1, y0, y1, H = -8.6, -3.0, -6.4, 6.4, 4.2
    for sx in (-1, 1):
        xa, xb = sorted((sx * 3.0, sx * 8.6))
        g.box(TB, (xa - 0.2, y0 - 0.6, G + H), (xb + 0.2, y1 + 0.3, G + H + 0.34), tint=g.jit(GLULAM, 0.05))
        for (p, q, n) in (((xa, y0), (xb, y0), (0, -1, 0)), ((xa, y1), (xb, y1), (0, 1, 0)), ((sx * 8.6, y0), (sx * 8.6, y1), (sx, 0, 0)), ((sx * 3.0, y0), (sx * 3.0, y1), (-sx, 0, 0))):
            L = math.hypot(q[0] - p[0], q[1] - p[1])
            nk = max(1, int(round(L / 1.6)))
            for k in range(nk + 1):
                xx, yy = p[0] + (q[0] - p[0]) * k / nk, p[1] + (q[1] - p[1]) * k / nk
                g.box(ST, (xx - 0.035, yy - 0.035, G + 0.03), (xx + 0.035, yy + 0.035, G + H), tint=DARK)
            pane(g, [(p[0], p[1], G + 0.05), (q[0], q[1], G + 0.05), (q[0], q[1], G + H - 0.02), (p[0], p[1], G + H - 0.02)], n)
        cafe = sx < 0
        ia, ib = sorted((sx * 7.6, sx * 8.4))
        if cafe:
            g.box(TB, (ia, -4.0, G + 0.03), (ib, 2.0, G + 1.1), tint=g.jit(GLULAM, 0.05))
            for k in range(4):
                g.lathe("emit_lamp", [(0.0, 0.0), (0.16, 0.0), (0.05, 0.2), (0.0, 0.2)], 8, center=(sx * 6.5, -3.0 + 1.6 * k, G + 3.2), smooth=False)
            for (tx, ty) in ((-10.0, -8.6), (-12.0, -9.6)):
                pass
        else:
            for k in range(3):
                g.box(ST, (sx * 7.9 - 0.3, -3.0 + 2.5 * k - 0.25, G + 0.03), (sx * 7.9 + 0.3, -3.0 + 2.5 * k + 0.25, G + 1.5), ch=0.02, tint=DARK)   # ticket machines
                g.box("emit_screen", (sorted((sx * 7.6 - 0.006, sx * 7.6))[0], -3.0 + 2.5 * k - 0.15, G + 1.0), (sorted((sx * 7.6 - 0.006, sx * 7.6))[1], -3.0 + 2.5 * k + 0.15, G + 1.3),
                      tint=(0.6, 0.8, 1.0), grow=False)
    g.anchor("hall_door_e", (-5.8, -6.6, G))
    g.anchor("hall_door_w", (5.8, -6.6, G))
    g.anchor("cafe", (-5.8, 0.0, G))


def story_shade(seed):
    """Ten years on: the white concrete greyed where rain does not wash it and streaked where it does, green at the
    foot of every pier; the glulam silvered toward the eaves; dust on the solar glass; the platform floor polished along
    the walking line and grimy at the walls."""
    from lib.sdf import Noise
    base = rs.weather(seed=seed, drift=0.04)
    nz = Noise(seed + 3)

    def fn(P, N, M=None, T=None):
        k = np.asarray(base(P, N, M, T), np.float64)
        if k.ndim == 1:
            k = np.repeat(k[:, None], 3, 1)
        P = np.asarray(P, np.float64)
        Pf = P.astype(np.float32)
        n1 = nz.fbm(Pf * np.array([0.4, 0.4, 0.5], np.float32), 3)
        st = nz.fbm(Pf * np.array([6.0, 6.0, 0.18], np.float32) + 7.0, 3)      # vertical streaks
        ms = np.array([str(m) for m in M])
        x, y, z = P[:, 0], P[:, 1], P[:, 2]
        ax = np.abs(x)

        def mix(m, col):
            nonlocal k
            m = np.clip(m, 0.0, 1.0)[:, None]
            k = k * (1 - m) + k * m * np.asarray(col)
        wc = ms == WC
        vert = np.abs(N[:, 2]) < 0.6
        mix(wc * vert * np.clip(0.2 + 1.8 * st, 0, 1) * 0.55, (0.78, 0.77, 0.74))                     # rain streaks down the piers
        mix(wc * np.clip(1.0 - (z - G) / (0.9 + 0.6 * n1), 0, 1) * 0.7, (0.62, 0.68, 0.56))            # green and grimy at the foot
        mix(wc * (N[:, 2] < -0.5) * 0.35, (0.80, 0.80, 0.78))                                        # dull grey under the slabs
        tb = ms == TB
        mix(tb * (z > ZE - 1.5) * np.clip((ax - 10.5) / 2.5, 0, 1) * 0.7, (0.78, 0.86, 0.98))          # silvered at the eaves
        mix(tb * (z > 3.0) * np.clip(1.4 * n1, 0, 1) * 0.3, (0.86, 0.84, 0.82))
        flr = (ms == FLR) & (N[:, 2] > 0.5)
        plat = flr & (z > 0.5)
        mix(plat * np.exp(-((ax - 3.4) / 0.9) ** 2) * (0.5 + 0.5 * n1), (1.10, 1.10, 1.08))
        mix(plat * np.clip((ax - 8.2) / 0.7, 0, 1) * 0.6, (0.66, 0.65, 0.62))
        mix(flr * (z < G + 1) * np.clip(1.6 * n1 - 0.1, 0, 1) * 0.5, (0.70, 0.71, 0.66))
        return np.clip(k, 0.0, 12.0)
    return fn


def build(kind="bay", seed=60):
    g = rs.Geo(seed)
    if kind in ("bay", "entry"):
        L = BAY if kind == "bay" else 2 * BAY
        y0, y1 = -L / 2, L / 2
        with g.group("roof"):
            roof(g, y0, y1, RIBS_Y if kind == "bay" else [-14.0 + 4.0 * k for k in range(8)])
        with g.group("structure"):
            for sx in (-1, 1):
                for yp in ((0.0,) if kind == "bay" else (-8.0, 8.0)):
                    tree_pier(g, sx, yp, x=11.3 if kind == "bay" else 14.0)
                    oval_shaft(g, sx * 4.6, yp, G - 0.3, F - 0.95, 0.42, 0.34)       # the inner column under the cross-beam
        with g.group("platforms"):
            for sx in (-1, 1):
                platform(g, sx, y0, y1, entry=(kind == "entry"))
        with g.group("plaza"):
            plaza(g, y0, y1, entry=(kind == "entry"))
        if kind == "entry":
            with g.group("ways_down"):
                for sx in (-1, 1):
                    stair_down(g, sx)
                    lift_tower(g, sx)
                hall(g)
    else:                                                                            # the end: the roof sweeps down and narrows
        with g.group("roof"):
            def k_of(y):
                return 1.0 if y < 3.0 else 0.78
            for y, k in ((2.0, 1.0), (6.0, 0.80)):
                glulam(g, curve(k), y)
            xs = np.linspace(-RX + 0.6, RX - 0.6, 17)
            for x in xs:                                                             # purlins, sloping down to the last rib
                p0 = np.array((x, 0.0, roof_z(x)))
                xk = x * 0.80
                p1 = np.array((xk, 6.0, roof_z(xk, 0.80)))
                tube(g, TB, tuple(p0), tuple(p1), 0.09, g.jit(GLULAM, 0.08), 6)
            for i in range(len(xs) - 1):
                a0, b0 = np.array((xs[i], 0.0, roof_z(xs[i]) + 0.22)), np.array((xs[i + 1], 0.0, roof_z(xs[i + 1]) + 0.22))
                a1 = np.array((xs[i] * 0.8, 6.1, roof_z(xs[i] * 0.8, 0.8) + 0.22))
                b1 = np.array((xs[i + 1] * 0.8, 6.1, roof_z(xs[i + 1] * 0.8, 0.8) + 0.22))
                xm = (xs[i] + xs[i + 1]) / 2
                pane(g, [tuple(a0), tuple(b0), tuple(b1), tuple(a1)], (0, 0, 1), GL if abs(xm) < 4.2 else PV, rs.WHITE if abs(xm) < 4.2 else g.jit(PV_T, 0.3))
            for i in range(28):                                                      # the end fascia, a white band following the last rib
                xa_, xb_ = -RX * 0.8 + 2 * RX * 0.8 * i / 28, -RX * 0.8 + 2 * RX * 0.8 * (i + 1) / 28
                v = [(xa_, 6.10, roof_z(xa_, 0.8) - 0.5), (xb_, 6.10, roof_z(xb_, 0.8) - 0.5), (xb_, 6.25, roof_z(xb_, 0.8) - 0.5), (xa_, 6.25, roof_z(xa_, 0.8) - 0.5),
                     (xa_, 6.10, roof_z(xa_, 0.8) + 0.32), (xb_, 6.10, roof_z(xb_, 0.8) + 0.32), (xb_, 6.25, roof_z(xb_, 0.8) + 0.32), (xa_, 6.25, roof_z(xa_, 0.8) + 0.32)]
                g.convex(ST, v, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (0, 4, 7, 3), (1, 2, 6, 5)], STEEL_W)
        with g.group("platforms"):
            for sx in (-1, 1):
                xa, xb = sorted((sx * EDGE, sx * PX))
                g.box(WC, (xa, 0.0, F - 0.42), (xb, 2.6, F - 0.02), tint=WHITE, grow=False)
                rs.paving(g, xa + 0.02, 0.01, xb - 0.02, 2.59, F, mat=FLR, tint=FLOOR_T, cell=0.6)
                pane(g, [(xa, 2.6, F), (xb, 2.6, F), (xb, 2.6, F + 2.4), (xa, 2.6, F + 2.4)], (0, 1, 0))          # glass end screen
                tube(g, TB, (xa, 2.58, F + 1.05), (xb, 2.58, F + 1.05), 0.03, GLULAM, 6)
                xd = sx * DOORS_X
                g.box(ST, (xd - 0.04, 0.0, F), (xd + 0.04, 2.6, F + 2.45), tint=STEEL_W)
                tree_pier(g, sx, 4.0)
        with g.group("plaza"):
            g.box(WC, (-16.0, 0.0, G - 0.25), (16.0, 8.0, G + 0.03), tint=WHITE, skip=("-z",))
            rs.paving(g, -15.95, 0.01, 15.95, 7.99, G + 0.03, mat=FLR, tint=PLAZA_T, cell=0.8)
            for sx in (-1, 1):
                tree(g, (sx * 7.0, 5.0, G + 0.03), 4.5)
                leaves(g, sx * 7.0 - 2, 3.0, sx * 7.0 + 2, 7.0, G + 0.03, 60)
    return g


SECT = dict(module_m=BAY, floor_z=F, ground_z=G, running_height_m=-G, platform_edge_x=EDGE, edge_doors_x=DOORS_X, platform_back_x=PX, roof_crown_z=ZC,
            width_m=2 * 16.0, train="Swift (maglev_2045_*), body |x| <= 1.85, 3.6 m tall", guideway="not in the mesh: lay the 2045 guideway through it")
NOTES = (" Frame: the line along Y, x = 0 the guideway's axis, z = 0 the RUNNING SURFACE; the plaza at z = -9.0, the platforms at z = +1.0 (10 m up). Exported "
         "with ground=False. Modular: bays of 16 m chain along Y; put station_2045_maglev_entry_a where the town is, station_2045_maglev_end_a at both ends (turned "
         "180 degrees at the -Y end). Nothing of the station stands nearer the axis than 1.95 m (the platform nosing, z 0.68 .. 1.0) or 2.05 m below it. "
         "Slot glass_clear is see-through glass. Vertex colour RGB multiplies base colour; alpha is sway on foliage only. No text anywhere.")


def main():
    only = rs.ARGS.get("only", "bay,entry,end").split(",")
    for kind, aid, what in (("bay", "station_2045_maglev_a", "One 16 m bay (y = -8 .. +8): roof of glulam ribs every 4 m under clear and solar glass, two white tree piers "
                             "at x = +/-11.3 branching into the ribs, side platforms with glass edge doors (fixed pane and door pair alternately, 2 m each) and glass side "
                             "walls, a planted plaza below."),
                            ("entry", "station_2045_maglev_entry_a", "The entry module, TWO bays long (32 m, y = -16 .. +16): as two "
                             "station_2045_maglev_a, with the ways down outside each glass wall (a straight stair of three flights and an escalator from the plaza at "
                             "y = -14 up to the platform at y = 5 .. 8, a glass lift at y = 9 .. 11.4), its piers standing out at x = +/-14 to leave the aisles free, "
                             "and a glass ticket hall and cafe under the platforms."),
                            ("end", "station_2045_maglev_end_a", "The roof's end, 8 m: origin on the joint with the last bay (y = 0), the roof sweeping down to a "
                             "white fascia at y = 6.2, the platforms ending at y = 2.6 behind glass screens, a last pair of piers, the plaza with two trees.")):
        if kind not in only:
            continue
        lib.reset()
        g = build(kind, {"bay": 60, "entry": 61, "end": 62}[kind])
        rs.quick_report(g, aid, ignore=("ground_contact", "attachments", "not_too_perfect", "floating", "triangle_budget", "coplanar_faces"))
        ob = rs.finish(g, aid, shade=story_shade(60))
        vs = np.array([tuple(ob.matrix_world @ v.co) for v in ob.data.vertices])
        hi = vs[(vs[:, 2] > F + 0.01) & (vs[:, 2] < 4.6)]
        lo = vs[(vs[:, 2] > -2.0) & (vs[:, 2] <= F + 0.01)]
        print(aid, "tris", shapes.tri_count(ob), "| nearest the axis: above the platform %.3f, at and below it %.3f" % (np.abs(hi[:, 0]).min(), np.abs(lo[:, 0]).min()))
        if "noexport" not in rs.ARGS:
            extra = dict(era=2045, age=0.25, damp=0.35, station_kit=dict(SECT, role=kind, module_m={"bay": BAY, "entry": 2 * BAY, "end": 8.0}[kind]),
                         track_openings=[dict(min=[-(DOORS_X - 0.03), -100.0, F + 0.01], max=[DOORS_X - 0.03, 100.0, 4.6]),
                                         dict(min=[-(EDGE - 0.005), -100.0, -2.0], max=[EDGE - 0.005, 100.0, F + 0.01])])
            rs.export_asset(ob, aid, anchors=g.anchors, footprint=None, notes=what + NOTES, ground=False, extra=extra, wmask_ground_z=G, strict=False)


if __name__ == "__main__":
    main()
