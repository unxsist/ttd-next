"""The mill weir of about 1860: weir_a (an 8 m module that chains), weir_end_a (the +X end against the bank, with a
branch the river has left on the crest) and weir_end_a_m (the -X end, with the mill's sluice and its winding gear).

    tools/buildpc/bl.sh railstruct art/blender/railstruct/weir.py [--norender] [--nomask]

The crest runs along the asset's X, the water falls toward -Y. The origin is on the crest line at the UPPER water level
(z = 0); the lower water stands at z = -1.0. Downstream of the crest three stone steps take the fall and a pitched
apron runs out under the lower water to y = -5.5; the body goes down into the bed (z = -4).
Water is the engine's. Every face water runs over (crest, steps, apron, sluice floor) is in its own slot,
`m_ashlar_wet`, so the engine can lay the falling sheet and the foam on exactly those faces; the sidecar names it.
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

A, S_, WET = "m_ashlar", "m_stone", "m_ashlar_wet"
UP, LOW = 0.0, -1.0
CY = 0.50                       # half width of the crest
RISE, TREAD, NSTEP = 0.33, 0.56, 3
APRON_Y = -5.2
BED = -4.0
ASH_T = (0.86, 0.85, 0.82)
WET_T = (0.80, 0.80, 0.77)
WOOD_WET = (0.105, 0.088, 0.066)
OAK = (0.24, 0.20, 0.155)
WALL_UP, WALL_LOW = 1.25, 0.35   # the wing wall's top above the upper water: by the pond, and below the fall
WATER = dict(wet_slot=WET, upper_z=UP, lower_z=LOW, crest_y=[-CY, CY], fall_toward="-Y", apron_end_y=APRON_Y - 0.3, body_bottom_z=BED,
             note="The crest stones' top is 3 cm under the upper water. Lay the falling sheet and the foam on the faces of slot m_ashlar_wet; the three "
                  "steps break it into white bands, the last step is awash at the lower water.")


def stones(g, mat, u0, u1, y0, y1, z0, z1, s=1, lens=(0.75, 1.25), ch=0.035, tint=WET_T, jit=0.10, dz=0.012, sink=0.0, dy=0.0):
    """A row of big stones along x from s * u0 to s * u1, each its own block: no two the same height or length, their
    downstream edges (y0) out of line by up to dy, their arrises worn by a different amount each."""
    u = u0
    while u < u1 - 1e-6:
        e = min(u + g.rng.uniform(*lens), u1)
        if u1 - e < 0.35:
            e = u1
        d = g.rng.uniform(-dz, dz) - (sink if g.rng.random() < 0.12 else 0.0)
        xa, xb = sorted((s * (u + 0.004 + g.rng.uniform(0.0, 0.006)), s * (e - 0.004 - g.rng.uniform(0.0, 0.006))))
        g.box(mat, (xa, y0 - g.rng.uniform(0.0, dy), z0), (xb, y1, z1 + d), ch=ch * g.rng.uniform(0.7, 1.6), tint=tint, jit=jit)
        u = e


def weir_run(g, u0, u1, s=1):
    """The weir itself between x = s * u0 and s * u1: crest, steps, apron, toe, and the wall that faces the pond."""
    stones(g, WET, u0, u1, -CY, CY, -0.48, UP - 0.03, s, lens=(0.9, 1.9), ch=0.075, sink=0.03, dy=0.03, jit=0.18)
    for k in range(1, NSTEP + 1):
        top = UP - 0.03 - RISE * k
        stones(g, WET, u0, u1, -CY - TREAD * k, -CY - TREAD * (k - 1) + 0.12, top - 0.46, top, s, lens=(0.7, 1.7), ch=0.06, sink=0.03, dz=0.022, dy=0.05, jit=0.18)
    ya = -CY - TREAD * NSTEP
    rows = 6
    for r in range(rows):                                      # the apron: pitched stone running out under the lower water
        y1 = ya - (APRON_Y - ya) * 0 + (APRON_Y - ya) * r / rows
        y0 = ya + (APRON_Y - ya) * (r + 1) / rows
        top = LOW - 0.06 - 0.36 * (r + 0.5) / rows
        stones(g, WET, u0, u1, y0, y1 + 0.03, top - 0.36, top, s, lens=(0.45, 1.0), ch=0.055, dz=0.035, jit=0.2)
    stones(g, WET, u0, u1, APRON_Y - 0.3, APRON_Y + 0.02, LOW - 0.85, LOW - 0.36, s, lens=(0.8, 1.3), ch=0.05)       # the toe
    xa, xb = sorted((s * u0, s * u1))
    g.poly(A, [(xa, CY - 0.02, BED), (xb, CY - 0.02, BED), (xb, CY - 0.02, UP - 0.40), (xa, CY - 0.02, UP - 0.40)], (0, 1, 0), ASH_T)
    g.poly(A, [(xa, APRON_Y - 0.28, BED), (xb, APRON_Y - 0.28, BED), (xb, APRON_Y - 0.28, LOW - 0.6), (xa, APRON_Y - 0.28, LOW - 0.6)], (0, -1, 0), ASH_T)


def limb(g, p0, p1, r0, r1, tint=WOOD_WET, seg=7, kinks=3, bend=0.10):
    """A tapering bough from p0 to p1, crooked the way a bough is: a few kinks off the straight line."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    ln = np.linalg.norm(p1 - p0)
    pts = [p0 + (p1 - p0) * t + (np.array([g.rng.uniform(-1, 1), g.rng.uniform(-1, 1), g.rng.uniform(-0.5, 0.5)]) * bend * ln * math.sin(math.pi * t) if 0 < t < 1 else 0.0)
           for t in np.linspace(0.0, 1.0, kinks + 2)]
    rad = [r0 + (r1 - r0) * t for t in np.linspace(0.0, 1.0, kinks + 2)]
    rings = []
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)])
        d = d / np.linalg.norm(d)
        a = np.cross(d, (0, 0, 1.0))
        a = a / np.linalg.norm(a) if np.linalg.norm(a) > 1e-6 else np.array((1.0, 0, 0))
        b = np.cross(d, a)
        rings.append([tuple(p + (a * math.cos(2 * math.pi * j / seg) + b * math.sin(2 * math.pi * j / seg)) * rad[i]) for j in range(seg)])
    vs = [v for r in rings for v in r]
    fs = []
    for i in range(len(rings) - 1):
        fs += [(i * seg + j, i * seg + (j + 1) % seg, (i + 1) * seg + (j + 1) % seg, (i + 1) * seg + j) for j in range(seg)]
    fs += [tuple(range(seg - 1, -1, -1)), tuple(range((len(rings) - 1) * seg, len(rings) * seg))]
    g.add("m_timber", vs, fs, g.jit(tint, 0.15), smooth=True)
    return pts


def build_weir(seed=91):
    g = rs.Geo(seed, period_y=None)
    with g.group("weir"):
        weir_run(g, -4.0, 4.0)
    g.anchor("crest_a", (-4.0, 0.0, UP))
    g.anchor("crest_b", (4.0, 0.0, UP))
    g.anchor("foot", (0.0, -CY - TREAD * NSTEP, LOW))
    return g


def _wall_top(y):
    if y >= -0.6:
        return WALL_UP
    if y <= -2.4:
        return WALL_LOW
    return WALL_LOW + (WALL_UP - WALL_LOW) * (y + 2.4) / 1.8


def build_end(seed=92, s=1, sluice=False):
    """The weir's end against a bank on the s * X side: the weir runs on to the wing wall, which holds the bank from the
    pond (its top 1.25 m over the upper water) down past the fall (0.35 m), with a return into the bank at both ends."""
    g = rs.Geo(seed)
    u_weir = -0.6 if sluice else 1.2          # where the weir stops
    u_w = 1.1 if sluice else 1.2              # the wing wall's face
    T = 0.9
    Y_UP, Y_DN = 3.5, -6.5

    def X(u0, u1):
        return sorted((s * u0, s * u1))

    with g.group("weir"):
        weir_run(g, -4.0, u_weir, s)
    with g.group("wall"):
        # the face toward the water, in cells for the tide lines, its top following the fall
        ys = sorted(set([Y_DN, Y_UP, -0.6, -2.4] + list(np.linspace(Y_DN, Y_UP, 26))))
        for i in range(len(ys) - 1):
            y0, y1 = ys[i], ys[i + 1]
            nz = 12
            for j in range(nz):
                za0, zb0 = BED + (_wall_top(y0) - BED) * j / nz, BED + (_wall_top(y0) - BED) * (j + 1) / nz
                za1, zb1 = BED + (_wall_top(y1) - BED) * j / nz, BED + (_wall_top(y1) - BED) * (j + 1) / nz
                for uu, nx in ((u_w, -s), (u_w + T, s)):
                    g.poly(A, [(s * uu, y0, za0), (s * uu, y1, za1), (s * uu, y1, zb1), (s * uu, y0, zb0)], (nx, 0, 0), ASH_T)
        for yy, ny, zt in ((Y_UP, 1, WALL_UP), (Y_DN, -1, WALL_LOW)):                 # the wall's two ends and its returns into the bank
            xa, xb = X(u_w, 4.0)
            g.poly(A, [(xa, yy, BED), (xb, yy, BED), (xb, yy, zt), (xa, yy, zt)], (0, ny, 0), ASH_T)
            xa, xb = X(u_w + T, 4.0)
            g.poly(A, [(xa, yy - ny * 0.8, BED), (xb, yy - ny * 0.8, BED), (xb, yy - ny * 0.8, zt), (xa, yy - ny * 0.8, zt)], (0, -ny, 0), ASH_T)
            stones(g, S_, u_w - 0.07, 4.0, min(yy, yy - ny * 0.8) - 0.06, max(yy, yy - ny * 0.8) + 0.06, zt, zt + 0.16, s, lens=(0.8, 1.2), ch=0.03, tint=STONE)
        # copings along the top: level by the pond, raked down past the fall, level again below
        xa, xb = X(u_w - 0.07, u_w + T + 0.07)
        for (ya, yb, zt) in ((-0.6, Y_UP - 0.86, WALL_UP), (Y_DN + 0.86, -2.4, WALL_LOW)):
            n = max(1, int(round((yb - ya) / 0.95)))
            for i in range(n):
                g.box(S_, (xa, ya + (yb - ya) * i / n + 0.004, zt), (xb, ya + (yb - ya) * (i + 1) / n - 0.004, zt + 0.16), ch=0.03, tint=STONE, jit=0.11)
        ln = math.hypot(1.8, WALL_UP - WALL_LOW)
        ty, tz = 1.8 / ln, (WALL_UP - WALL_LOW) / ln
        with g.at(M=rs.frame_axes((0, -2.4, WALL_LOW), (1, 0, 0), (0, ty, tz), (0, -tz, ty))):
            for i in range(2):
                g.box(S_, (xa, ln * i / 2 + 0.004, 0.0), (xb, ln * (i + 1) / 2 - 0.004, 0.16), ch=0.03, tint=STONE, jit=0.11)
        with g.at((s * (u_w + T), 0.0, 0.0), n=(s, 0, 0)):                             # what grows along the top, on the bank side
            rs.weeds(g, -2.5 if s > 0 else -3.2, 3.2 if s > 0 else 2.5, n=9, z=WALL_UP + 0.16, h=0.22, tint=(0.085, 0.115, 0.050))
    if not sluice:
        with g.group("drift"):                                                         # a bough the last flood left across the crest
            limb(g, (s * -2.4, 0.70, UP - 0.10), (s * 1.16, -0.30, UP + 0.42), 0.12, 0.060)
            limb(g, (s * -1.5, 0.45, UP + 0.02), (s * -2.1, -0.75, UP + 0.30), 0.055, 0.020)
            limb(g, (s * 0.05, 0.14, UP + 0.16), (s * 0.75, -1.50, UP - 0.10), 0.070, 0.028)
            limb(g, (s * -0.55, 0.36, UP + 0.06), (s * -1.0, -0.7, UP + 0.34), 0.048, 0.016)
            limb(g, (s * 0.55, -0.72, UP + 0.02), (s * 0.2, -1.5, UP - 0.25), 0.022, 0.010)
            limb(g, (s * 0.6, -0.08, UP + 0.24), (s * 0.95, 0.5, UP + 0.62), 0.024, 0.009)
    else:
        with g.group("sluice"):
            # the pier between the weir and the sluice, pointed upstream
            for uu, nx in ((-0.6, -s), (0.0, s)):
                xs = s * uu
                for (ya, yb) in ((-2.3, -0.6), (-0.6, 1.0)):
                    g.poly(A, [(xs, ya, BED), (xs, yb, BED), (xs, yb, WALL_UP), (xs, ya, WALL_UP)], (nx, 0, 0), ASH_T)
            xa, xb = X(-0.6, 0.0)
            g.poly(A, [(xa, -2.3, BED), (xb, -2.3, BED), (xb, -2.3, WALL_UP), (xa, -2.3, WALL_UP)], (0, -1, 0), ASH_T)
            nose = [(s * -0.6, 1.0), (s * -0.3, 1.55), (s * 0.0, 1.0)]
            for (p, q) in ((nose[0], nose[1]), (nose[1], nose[2])):
                g.poly(A, [(p[0], p[1], BED), (q[0], q[1], BED), (q[0], q[1], WALL_UP), (p[0], p[1], WALL_UP)], ((p[0] + q[0]) / 2 - s * -0.3, 1.0, 0.0), ASH_T)
            for i in range(4):
                ya, yb = -2.36 + 3.42 * i / 4, -2.36 + 3.42 * (i + 1) / 4
                g.box(S_, (xa - 0.06, ya + 0.004, WALL_UP), (xb + 0.06, yb - 0.004, WALL_UP + 0.16), ch=0.03, tint=STONE, jit=0.11)
            g.convex(S_, [(s * -0.67, 1.04, WALL_UP), (s * -0.3, 1.66, WALL_UP), (s * 0.07, 1.04, WALL_UP), (s * -0.67, 1.04, WALL_UP + 0.16), (s * -0.3, 1.66, WALL_UP + 0.16), (s * 0.07, 1.04, WALL_UP + 0.16)],
                     [(0, 1, 4, 3), (1, 2, 5, 4), (2, 0, 3, 5), (3, 4, 5), (2, 1, 0)], g.jit(STONE, 0.08))
            # the channel floor: wet stone from the pond to the apron
            xa, xb = X(0.0, u_w)
            yy = 1.2
            while yy > APRON_Y - 0.2:
                g.box(WET, (xa, yy - 0.62, LOW - 0.95), (xb, yy, LOW - 0.50 - 0.02 * g.rng.random()), ch=0.03, tint=WET_T, jit=0.12)
                yy -= 0.62
            # the gate: oak boards on two ledges, down in its grooves
            for i in range(5):
                xa, xb = X(0.0 + (u_w) * i / 5 + 0.004, (u_w) * (i + 1) / 5 - 0.004)
                g.box("m_timber", (xa, 0.10, LOW - 0.52), (xb, 0.165, UP + 0.20), ch=0.006, tint=g.jit(WOOD_WET, 0.2))
            for z in (LOW - 0.1, UP - 0.25):
                xa, xb = X(0.02, u_w - 0.02)
                g.box("m_timber", (xa, 0.045, z), (xb, 0.105, z + 0.12), ch=0.006, tint=g.jit(WOOD_WET, 0.2))
            # the frame: two oak posts and a head beam
            ZH = 2.42
            for (ua, ub) in ((-0.12, 0.08), (u_w - 0.08, u_w + 0.12)):
                xa, xb = X(ua, ub)
                g.box("m_timber", (xa, 0.02, LOW - 0.5), (xb, 0.26, ZH), ch=0.012, tint=g.jit(OAK, 0.12))
            xa, xb = X(-0.30, u_w + 0.30)
            g.box("m_timber", (xa, 0.0, ZH), (xb, 0.28, ZH + 0.22), ch=0.014, tint=g.jit(OAK, 0.12))
            # the winding gear: a rack up from the gate through the beam, a pinion in a cast housing, a hand wheel
            g._iron = True
            um = u_w / 2
            xa, xb = X(um - 0.022, um + 0.022)
            g.box("m_paint", (xa, 0.11, UP + 0.12), (xb, 0.15, ZH + 0.95), tint=(0.045, 0.04, 0.036))
            for z in np.arange(UP + 0.3, ZH + 0.9, 0.07):                              # its teeth
                xa2, xb2 = X(um - 0.022, um + 0.022)
                g.box("m_paint", (xa2, 0.15, z), (xb2, 0.172, z + 0.03), tint=(0.045, 0.04, 0.036), grow=False)
            xa, xb = X(um - 0.16, um + 0.16)
            g.box("m_paint", (xa, 0.13, ZH + 0.22), (xb, 0.40, ZH + 0.52), ch=0.02, tint=(0.05, 0.062, 0.05))
            g.box("m_paint", (min(s * (um - 0.02), s * (um + 0.02)), 0.40, ZH + 0.35), (max(s * (um - 0.02), s * (um + 0.02)), 0.66, ZH + 0.39), tint=(0.045, 0.04, 0.036))
            rw = 0.27
            g.lathe("m_paint", [(rw - 0.016, -0.016), (rw + 0.016, -0.016), (rw + 0.016, 0.016), (rw - 0.016, 0.016), (rw - 0.016, -0.016)], seg=18, center=(s * um, 0.64, ZH + 0.37),
                    tint=(0.05, 0.062, 0.05), axis="y")
            g.box("m_paint", (s * um - rw, 0.632, ZH + 0.358), (s * um + rw, 0.648, ZH + 0.382), tint=(0.05, 0.062, 0.05))
            g.box("m_paint", (s * um - 0.012, 0.632, ZH + 0.37 - rw), (s * um + 0.012, 0.648, ZH + 0.37 + rw), tint=(0.05, 0.062, 0.05))
            g.box("m_paint", (s * um + rw * 0.8 - 0.014, 0.648, ZH + 0.37 - 0.014), (s * um + rw * 0.8 + 0.014, 0.76, ZH + 0.37 + 0.014), tint=(0.045, 0.04, 0.036))
            g._iron = False
            # the plank bridge the miller stands on, with a rail on the pond side
            for i in range(4):
                ya, yb = 0.42 + 0.235 * i, 0.42 + 0.235 * (i + 1) - 0.012
                xa, xb = X(-0.5, u_w + 0.5)
                g.box("m_timber", (xa, ya, WALL_UP + 0.16), (xb, yb, WALL_UP + 0.215), ch=0.006, tint=g.jit(OAK, 0.2))
            for uu in (-0.42, u_w + 0.42):
                xa, xb = X(uu - 0.04, uu + 0.04)
                g.box("m_timber", (xa, 1.27, WALL_UP + 0.16), (xb, 1.35, WALL_UP + 1.22), ch=0.008, tint=g.jit(OAK, 0.15))
            xa, xb = X(-0.5, u_w + 0.5)
            g.box("m_timber", (xa, 1.275, WALL_UP + 1.16), (xb, 1.345, WALL_UP + 1.23), ch=0.008, tint=g.jit(OAK, 0.15))
    g.anchor("crest_join", (s * -4.0, 0.0, UP))
    g.anchor("bank", (s * 4.0, 0.0, WALL_UP))
    if sluice:
        g.anchor("sluice", (s * u_w / 2, 0.13, LOW - 0.5))
    return g


def weir_shade(seed=91):
    """Sixty years in a river. Everything the water runs over is dark, slimed green on the risers and brown where it is
    always under; the walls carry the pond's line and the river's, green below and a pale rim above; the wall beside
    the fall is wet and green from the spray."""
    base = rs.weather(seed=seed, drift=0.06)
    from lib.sdf import Noise
    nz = Noise(seed + 5)

    def fn(P, N, M=None, T=None):
        k = np.asarray(base(P, N, M, T), np.float64)
        if k.ndim == 1:
            k = np.repeat(k[:, None], 3, 1)
        P = np.asarray(P, np.float64)
        Pf = P.astype(np.float32)
        n1 = nz.fbm(Pf * np.array([0.9, 2.2, 2.2], np.float32), 3)
        n2 = nz.fbm(Pf * np.array([5.0, 5.0, 5.0], np.float32) + 9.0, 2)
        wet = np.array([str(m) == WET for m in M]) if M is not None else np.zeros(len(P), bool)
        wall = np.array([str(m) == A for m in M]) if M is not None else np.zeros(len(P), bool)
        y, z = P[:, 1], P[:, 2]
        vert = np.abs(N[:, 2]) < 0.5
        # wet stone: dark; green slime where the sheet runs thin (risers, the crest's lip), brown-black under the lower water
        w = wet.astype(float)[:, None]
        k = k * (1 - w) + k * w * np.array([0.50, 0.51, 0.46])
        n3 = nz.fbm(Pf * np.array([0.55, 0.9, 0.9], np.float32) + 23.0, 3)
        dark = (wet * np.clip(0.2 + 1.6 * n3, 0.0, 1.0) * 0.55)[:, None]                     # always-wet patches, near black
        k = k * (1 - dark) + k * dark * np.array([0.45, 0.47, 0.40])
        silt = (wet * (~vert) * np.clip(0.15 - 1.5 * n1 + 0.5 * n2, 0.0, 1.0) * 0.6)[:, None]    # brown silt lying on the treads
        k = k * (1 - silt) + k * silt * np.array([1.05, 0.86, 0.60])
        slime = (wet * np.clip(0.60 + 1.4 * n1 + 0.7 * n2, 0.0, 1.0) * np.where(vert, 0.95, 0.40) * (z > LOW - 0.25))[:, None]
        k = k * (1 - slime) + k * slime * np.array([0.40, 0.78, 0.20])
        deep = (wet * np.clip((LOW - 0.02 - z) / 0.25, 0.0, 1.0) * 0.8)[:, None]
        k = k * (1 - deep) + k * deep * np.array([0.40, 0.42, 0.30])
        # the walls: each water's line
        line = np.where(y > -CY, UP, LOW)
        d = line + 0.04 * (1 + n2) - z
        band = (wall * vert * np.clip(d / 0.10, 0.0, 1.0) * (0.75 + 0.2 * np.clip(d / 1.5, 0, 1)))[:, None]
        k = k * (1 - band) + k * band * np.array([0.30, 0.38, 0.24])
        rim = (wall * vert * np.clip(1.0 - np.abs(z - line - 0.13) / 0.12, 0.0, 1.0) * 0.6)[:, None]
        k = k * (1 - rim) + k * rim * np.array([1.14, 1.13, 1.08])
        spray = (wall * vert * np.clip(1.0 - np.abs(y + 1.3) / 1.9, 0.0, 1.0) * np.clip(1.0 - (z - UP) / 0.9, 0.0, 1.0) * (z > LOW) * (0.55 + 0.4 * n1))[:, None]
        k = k * (1 - spray) + k * np.clip(spray, 0, 1) * np.array([0.48, 0.58, 0.36])
        return np.clip(k, 0.0, 12.0)
    return fn


NOTE = (" Crest along X, the water falls toward -Y; origin on the crest line at the UPPER water level (z = 0), the lower water at z = -1.0; exported with ground=False. "
        "Water is the engine's: the faces it runs over are slot m_ashlar_wet (see the sidecar's `water` block). Vertex colour RGB is tint and must multiply base colour.")


def _one(g, asset_id, notes, export=True, extra=None):
    rs.quick_report(g, asset_id, ignore=("ground_contact", "attachments", "not_too_perfect", "floating"))
    ob = rs.finish(g, asset_id, shade=weir_shade())
    print(asset_id, "tris", shapes.tri_count(ob))
    if export:
        rs.export_asset(ob, asset_id, anchors=g.anchors, footprint=None, notes=notes + NOTE, ground=False, extra=dict(water=WATER, age=0.8, **(extra or {})), wmask_ground_z=None)
    return ob


def main():
    ex = "noexport" not in rs.ARGS
    lib.reset()
    _one(build_weir(), "weir_a", "The mill weir, one 8 m module (x = -4 .. 4) that chains: crest stones, three steps, a pitched apron under the lower water.", export=ex,
         extra=dict(module_m=8.0, chains_along="X"))
    lib.reset()
    _one(build_end(92, 1, False), "weir_end_a", "The weir's +X end against the bank, an 8 m module: the weir runs on to x = +1.2, then the wing wall (top 1.25 m over the upper "
         "water by the pond, 0.35 m below the fall) with returns into the bank. A bough the river left lies across the crest.", export=ex, extra=dict(module_m=8.0, bank="+X"))
    lib.reset()
    _one(build_end(93, -1, True), "weir_end_a_m", "The weir's -X end against the bank, the mirror of weir_end_a, with the mill's sluice in it: a pier, a 1.1 m channel with its "
         "oak gate down, the rack and hand wheel on an oak frame, a plank bridge. (It differs from an exact mirror by the sluice; the bough is on the other end.)",
         export=ex, extra=dict(module_m=8.0, bank="-X", sluice=True))


if __name__ == "__main__":
    main()
