"""The mill weir of about 1860: weir_a (an 8 m module that chains), weir_end_a (the +X end against the bank, with the
silt bar and a bough the river has left) and weir_end_a_m (the -X end, with the mill's sluice and its winding gear).

    tools/buildpc/bl.sh railstruct art/blender/railstruct/weir.py [--norender] [--nomask]

The crest runs along the asset's X, the water falls toward -Y. The origin is on the crest line at the UPPER water level
(z = 0); the lower water stands at z = -1.0.

A weir is a surface for water, not a wall. From the pond: one worn stone SILL a few centimetres under the water, sagged
and with a stone or two lifted, so the sheet over it is thicker in places; then a long shallow GLACIS of pitched setts
(4.6 m at about 1 in 4), dished and settled; then the TOE, a line of rough set stones where the water boils, and a
rubble apron running out under the lower water. The ends are rubble walls that rise out of the banks and die back
into them, their copings displaced, ferns in their joints.

Water is the engine's. What it runs over is in two slots whose names end in `_wet`: `m_cobble_wet` (the glacis) and
`m_ashlar_wet` (sill, toe, sluice floor). On the glacis UV0 is laid for the flow: U across the weir (one tile per
2 m), V from 0 at the crest's lip to 2 at the toe, so the sheet and the foam can run down V.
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

A, S_, WET, GLACIS, RUB, GRAVEL = "m_ashlar", "m_stone", "m_ashlar_wet", "m_cobble_wet", "m_stone_rubble", "m_gravel"
UP, LOW = 0.0, -1.0
SILL_Y0, SILL_Y1 = -0.30, 0.42        # the sill: its lip (downstream edge) and its pond edge
TOE_Y, TOE_Z = -4.90, -1.28           # where the glacis ends, under the lower water
RUN = SILL_Y0 - TOE_Y                 # 4.6 m on plan
APRON_END = -8.6
BED = -4.0
FLOW_U_M, FLOW_V_TOE = 2.0, 2.0       # UV0 on the glacis: one U per 2 m across, V = 0 at the lip .. 2 at the toe
ASH_T = (0.86, 0.85, 0.82)
RUB_T = (0.90, 0.89, 0.86)
WET_T = (0.80, 0.80, 0.77)
WOOD_WET = (0.105, 0.088, 0.066)
OAK = (0.24, 0.20, 0.155)
FERN = (0.060, 0.115, 0.040)
WALL_UP, WALL_LOW = 1.25, 0.35        # the wing wall's top above the upper water: by the pond, and below the fall
Y_UP, Y_DN = 4.0, -7.8                # where the wing wall turns into the bank
U_BANK, TR = 6.6, 0.70                # its returns and the made ground behind it run 2.6 m beyond the slot's edge; a return's thickness
WATER = dict(wet_slot=GLACIS, wet_slots=[GLACIS, WET], upper_z=UP, lower_z=LOW, crest_y=[SILL_Y0, SILL_Y1], lip_y=SILL_Y0, toe_y=TOE_Y, fall_toward="-Y",
             apron_end_y=APRON_END, body_bottom_z=BED, lip_z=-0.14, toe_z=TOE_Z, dish_m=0.055,
             flow=dict(slot=GLACIS, uv_set=0, v_at_lip=0.0, v_at_toe=FLOW_V_TOE, u_per_m=1.0 / FLOW_U_M,
                       note="On m_cobble_wet UV0 is the flow: U runs across the weir, V runs down the slope from 0 at the crest's lip to 2 at the toe "
                            "(flow01 = V / 2). Pan the sheet and the foam along +V."),
             note="The whole glacis is wet now (it was three steps): slot m_cobble_wet is the slope the sheet runs down, m_ashlar_wet is the sill it comes "
                  "over (top about 5 cm under the upper water, sagging up to 7 cm more, so the sheet is thicker in places), the rough toe stones where it "
                  "boils (their tops between 0.3 m under and just at the lower water) and the sluice floor. Treat every slot ending in _wet as under water.")


def sag(x):
    """How far the sill has settled below its line, the same every 8 m so that slots meet."""
    return 0.022 * (1 + math.sin(2 * math.pi * x / 8 + 0.7)) + 0.011 * (1 + math.sin(2 * math.pi * 3 * x / 8 + 2.0))


def glacis_z(x, t):
    """The glacis: t = 0 at the lip, 1 at the toe. Dished along the fall, settled in patches, periodic along the crest."""
    z0 = UP - 0.045 - sag(x) - 0.065
    z = z0 + (TOE_Z - z0) * (t ** 0.92) - 0.055 * math.sin(math.pi * t)
    z += 0.030 * math.sin(2 * math.pi * x / 8 + 1.3) * math.sin(math.pi * t)
    z += 0.022 * math.sin(2 * math.pi * 2 * x / 8 + 0.4) * math.sin(2 * math.pi * t + 0.8) * math.sin(math.pi * t)
    z += 0.012 * math.sin(2 * math.pi * 5 * x / 8 + 2.1) * math.sin(3 * math.pi * t)
    return z


def rough(g, mat, c, size, tint, d=0.24):
    """A rough set stone: a block with every corner pulled in by its own amount."""
    (cx, cy, cz), (sx, sy, sz) = c, size
    vs = [(cx + i * sx / 2 * (1 - g.rng.uniform(0, d)), cy + j * sy / 2 * (1 - g.rng.uniform(0, d)), cz + k * sz / 2 * (1 - g.rng.uniform(0, d * (1.5 if k > 0 else 0.3))))
          for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)]
    g.convex(mat, vs, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)], tint)


def weir_run(g, u0, u1, s=1):
    """The weir itself between x = s * u0 and s * u1."""
    # the sill: long worn stones, each a little out of level, one in five lifted
    u = u0
    while u < u1 - 1e-6:
        e = min(u + g.rng.uniform(1.25, 2.3), u1)
        if u1 - e < 0.8:
            e = u1
        xm, half = s * (u + e) / 2, (e - u) / 2 - 0.005
        lifted = g.rng.random() < 0.2
        a = math.radians(g.rng.uniform(-0.5, 0.5) + (g.rng.choice((-1, 1)) * g.rng.uniform(1.0, 1.8) if lifted else 0.0))
        b = math.radians(g.rng.uniform(-0.8, 0.8) + (g.rng.uniform(1.5, 2.6) if lifted else 0.0))
        rise = half * abs(math.sin(a)) + SILL_Y1 * abs(math.sin(b))          # how far its highest corner stands above its middle
        top = min(UP - 0.045 - sag(xm) + (0.03 if lifted else 0.0), UP - 0.03 - rise)   # a lifted stone still lies 3 cm under the pond
        xd, yd = (math.cos(a), 0.0, math.sin(a)), (0.0, math.cos(b), math.sin(b))
        zd = (-math.sin(a) * math.cos(b), -math.cos(a) * math.sin(b), math.cos(a) * math.cos(b))
        with g.at(M=rs.frame_axes((xm, 0.0, top), xd, yd, zd)):
            g.box(WET, (-half, SILL_Y0 - g.rng.uniform(0.0, 0.04), -0.55), (half, SILL_Y1, 0.0), ch=g.rng.uniform(0.05, 0.085), tint=WET_T, jit=0.16)
        u = e
    # the glacis: one continuous surface, UV0 laid for the flow
    n = max(1, int(round((u1 - u0) / 0.16)))
    us = [u0 + (u1 - u0) * i / n for i in range(n + 1)]
    xs = sorted(s * v for v in us)
    ns = 30
    ts = [j / ns for j in range(ns + 1)]
    V = [(x, SILL_Y0 - RUN * t, glacis_z(x, t)) for x in xs for t in ts]
    F, UV = [], []
    for i in range(len(xs) - 1):
        for j in range(ns):
            F.append((i * (ns + 1) + j, i * (ns + 1) + j + 1, (i + 1) * (ns + 1) + j + 1, (i + 1) * (ns + 1) + j))
            UV.append(((xs[i] / FLOW_U_M, FLOW_V_TOE * ts[j]), (xs[i] / FLOW_U_M, FLOW_V_TOE * ts[j + 1]), (xs[i + 1] / FLOW_U_M, FLOW_V_TOE * ts[j + 1]), (xs[i + 1] / FLOW_U_M, FLOW_V_TOE * ts[j])))
    g.add(GLACIS, V, F, (0.86, 0.86, 0.84), smooth=True, uv=UV)
    # the toe: rough stones set in a line, some just breaking the lower water; a rubble apron thinning out downstream
    u = u0
    while u < u1 - 1e-6:
        e = min(u + g.rng.uniform(0.5, 1.05), u1)
        if u1 - e < 0.4:
            e = u1
        h = g.rng.uniform(0.55, 0.8)
        top = LOW - g.rng.uniform(0.02, 0.30) + (0.05 if g.rng.random() < 0.15 else 0.0)
        rough(g, WET, (s * (u + e) / 2, TOE_Y - 0.36 + g.rng.uniform(-0.08, 0.08), top - h / 2), (e - u - 0.02, g.rng.uniform(0.7, 0.95), h), g.jit(WET_T, 0.2))
        u = e

    def bed(y):
        return LOW - 0.50 - 0.30 * (TOE_Y - 0.5 - y)

    for _ in range(int(11 * (u1 - u0))):
        yy = TOE_Y - 0.75 - abs(g.rng.gauss(0.0, 1.0))
        if yy < APRON_END + 0.4:
            continue
        sz = g.rng.uniform(0.2, 0.55)
        rough(g, S_, (s * g.rng.uniform(u0 + 0.2, u1 - 0.2), yy, bed(yy) + sz * 0.22), (sz * g.rng.uniform(0.9, 1.5), sz * g.rng.uniform(0.9, 1.4), sz * 0.8), g.jit((0.52, 0.52, 0.47), 0.2), d=0.32)
    # the scoured bed the rubble lies on, and the wall nobody sees
    ys = [TOE_Y - 0.15, TOE_Y - 1.2, TOE_Y - 2.4, APRON_END]
    nb = max(1, int(round((u1 - u0) / 1.0)))
    xb = sorted(s * (u0 + (u1 - u0) * i / nb) for i in range(nb + 1))
    Vb = [(x, y, bed(y) - (0.9 if y == APRON_END else 0.0) + 0.03 * math.sin(2 * math.pi * x / 8 * 3 + y)) for x in xb for y in ys]
    Fb = [(i * 4 + j, i * 4 + j + 1, (i + 1) * 4 + j + 1, (i + 1) * 4 + j) for i in range(len(xb) - 1) for j in range(3)]
    g.add(GRAVEL, Vb, Fb, (0.55, 0.55, 0.50), smooth=True)
    xa, xb_ = sorted((s * u0, s * u1))
    g.poly(A, [(xa, SILL_Y1 - 0.03, BED), (xb_, SILL_Y1 - 0.03, BED), (xb_, SILL_Y1 - 0.03, UP - 0.45), (xa, SILL_Y1 - 0.03, UP - 0.45)], (0, 1, 0), ASH_T)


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


def fern(g, root, n, fronds=8, L=0.42, tint=FERN):
    """A fern rooted in a joint. Each frond is a thin stalk that leaves the wall along n, arches and droops, with a row
    of leaflets down each side, longest a third of the way out and each its own little blade at its own angle: a real
    frond's comb, not a cut-out. Slot foliage_weeds; vertex alpha is the sway (0 at the root)."""
    root, n = np.asarray(root, float), np.asarray(n, float)
    n = n / np.linalg.norm(n)
    up = np.array((0.0, 0.0, 1.0))
    side = np.cross(n, up)
    side /= np.linalg.norm(side)

    def unit(v):
        return v / max(np.linalg.norm(v), 1e-9)

    for _ in range(fronds):
        a = math.radians(g.rng.uniform(-72, 72))
        d = unit(n * math.cos(a) + side * math.sin(a))
        ln = L * g.rng.uniform(0.6, 1.25)
        lift = g.rng.uniform(0.35, 0.8)
        across = unit(np.cross(d, up))

        def P(t):
            return root + d * ln * t * (1 - 0.15 * t) + up * ln * (lift * t - 1.05 * t * t)

        # the stalk: a three-sided rod, tapering
        k = 7
        V, F, Al = [], [], []
        for j in range(k + 1):
            t = j / k
            tan = unit(P(t + 0.02) - P(t - 0.02))
            nf = unit(np.cross(tan, across))
            r = 0.0042 * (1 - 0.78 * t)
            V += [tuple(P(t) + (across * math.cos(q) + nf * math.sin(q)) * r) for q in (0.0, 2.094, 4.189)]
        for j in range(k):
            for q in range(3):
                F.append((3 * j + q, 3 * j + (q + 1) % 3, 3 * j + 3 + (q + 1) % 3, 3 * j + 3 + q))
                Al.append((j / k, j / k, (j + 1) / k, (j + 1) / k))
        g.add("foliage_weeds", V, F, g.jit((0.085, 0.085, 0.035), 0.2), alpha=Al)
        # the leaflets
        V, F, Al = [], [], []
        m = max(7, int(ln / 0.027))
        for q in range(m):
            t = 0.10 + 0.90 * (q + 0.5) / m
            p = P(t)
            tan = unit(P(t + 0.02) - P(t - 0.02))
            nf = unit(np.cross(tan, across))
            if nf[2] < 0:
                nf = -nf
            lp = 0.31 * ln * math.sin(math.pi * (0.10 + 0.90 * t)) ** 0.75 * g.rng.uniform(0.85, 1.1)
            wp = max(0.007, 0.21 * lp)
            for sd in (-1, 1):
                fwd = math.radians(g.rng.uniform(10, 30))
                dp = unit(across * sd * math.cos(fwd) + tan * math.sin(fwd) + nf * g.rng.uniform(-0.30, 0.08))
                wv = unit(np.cross(dp, nf)) * wp / 2
                b_ = p + dp * 0.002
                i0 = len(V)
                V += [tuple(b_), tuple(b_ + dp * 0.42 * lp + wv), tuple(b_ + dp * lp), tuple(b_ + dp * 0.42 * lp - wv)]
                F.append((i0, i0 + 1, i0 + 2, i0 + 3))
                Al.append((t, t, min(1.0, t + 0.1), t))
        g.add("foliage_weeds", V, F, g.jit(tint, 0.25, 0.12), alpha=Al)


def build_weir(seed=91):
    g = rs.Geo(seed)
    with g.group("weir"):
        weir_run(g, -4.0, 4.0)
    g.anchor("crest_a", (-4.0, 0.0, UP))
    g.anchor("crest_b", (4.0, 0.0, UP))
    g.anchor("foot", (0.0, TOE_Y, LOW))
    return g


def _smooth(t):
    t = min(max(t, 0.0), 1.0)
    return t * t * (3 - 2 * t)


def _wall_top(y):
    """The wing wall's top: it rises out of the pond bank, runs level, comes down with the fall, runs on low and sinks
    into the river bank. The banks it is made for stand a metre above each water."""
    if y >= 2.6:
        return WALL_UP - 0.42 * _smooth((y - 2.6) / (Y_UP - 2.6))
    if y >= -0.4:
        return WALL_UP
    if y >= -3.0:
        return WALL_LOW + (WALL_UP - WALL_LOW) * _smooth((y + 3.0) / 2.6)
    if y >= -5.5:
        return WALL_LOW
    return WALL_LOW - 0.62 * _smooth((-5.5 - y) / (-5.5 - Y_DN))


def fill_z(u, y, u_back):
    """The made ground behind a wing wall: up to the copings' underside at the wall, falling a little to the slot's edge
    (x = 4), then sinking under the bank."""
    return (_wall_top(y) - 0.05 - 0.16 * _smooth((u - u_back) / max(4.0 - u_back, 0.1)) - 0.60 * _smooth((u - 3.6) / (U_BANK - 3.6))
            + 0.02 * math.sin(2.3 * u + 1.1 * y) * math.sin(1.7 * y + 0.5))


def wing_wall(g, u_w, s, T=0.78, keep=(1e9, -1e9)):
    """The wing wall on the s * X side, its water face at u_w (battered: it leans back into the bank as it rises):
    coursed rubble, coping stones each laid to the wall's own line and some since shifted, one fallen behind; ferns in
    the joints above each water, grass along the top. At both ends the wall RETURNS into the bank: it turns square,
    runs 2.6 m beyond the slot's edge (to x = s * U_BANK) and sinks into the ground, and the pocket behind it is made
    ground up to the copings, so no water lies behind the wall whatever the tile under it is.
    keep = (y0, y1): a stretch whose copings must stay true (the sluice's bridge lands on them)."""
    def uf(z):
        return u_w + 0.045 * z

    ys = sorted(set([Y_DN, Y_UP, -0.4, -3.0, 2.6, -5.5] + list(np.linspace(Y_DN, Y_UP, 44))))
    nz = 13
    for i in range(len(ys) - 1):
        y0, y1 = ys[i], ys[i + 1]
        for j in range(nz):
            zz = [[BED + (_wall_top(y) - BED) * (j + d) / nz for d in (0, 1)] for y in (y0, y1)]
            g.poly(RUB, [(s * uf(zz[0][0]), y0, zz[0][0]), (s * uf(zz[1][0]), y1, zz[1][0]), (s * uf(zz[1][1]), y1, zz[1][1]), (s * uf(zz[0][1]), y0, zz[0][1])], (-s, 0, 0), RUB_T)
            g.poly(RUB, [(s * (u_w + T), y0, zz[0][0]), (s * (u_w + T), y1, zz[1][0]), (s * (u_w + T), y1, zz[1][1]), (s * (u_w + T), y0, zz[0][1])], (s, 0, 0), RUB_T)
        t0, t1 = _wall_top(y0), _wall_top(y1)                # the wall's own top, where a coping has gone
        g.poly(RUB, [(s * uf(t0), y0, t0), (s * (u_w + T), y0, t0), (s * (u_w + T), y1, t1), (s * uf(t1), y1, t1)], (0, 0, 1), RUB_T)
    def ret_top(u, yy):                       # a return's top: the wall's height at that end, sinking into the bank
        return _wall_top(yy) - 0.60 * _smooth((u - 3.6) / (U_BANK - 3.6))

    us = [u_w + T + (U_BANK - u_w - T) * i / 10 for i in range(11)]
    for yy, ny in ((Y_UP, 1), (Y_DN, -1)):
        zt = _wall_top(yy)
        for j in range(nz):                   # the wall's own end
            za, zb_ = BED + (zt - BED) * j / nz, BED + (zt - BED) * (j + 1) / nz
            g.poly(RUB, [(s * uf(za), yy, za), (s * (u_w + T), yy, za), (s * (u_w + T), yy, zb_), (s * uf(zb_), yy, zb_)], (0, ny, 0), RUB_T)
        yi = yy - ny * TR
        for i in range(10):                   # the return: its face toward the water, and the top of its face toward the made ground
            u0, u1 = us[i], us[i + 1]
            for j in range(nz):
                zz = [[BED + (ret_top(u, yy) - BED) * (j + d) / nz for d in (0, 1)] for u in (u0, u1)]
                g.poly(RUB, [(s * u0, yy, zz[0][0]), (s * u1, yy, zz[1][0]), (s * u1, yy, zz[1][1]), (s * u0, yy, zz[0][1])], (0, ny, 0), RUB_T)
            g.poly(RUB, [(s * u0, yi, ret_top(u0, yy) - 0.7), (s * u1, yi, ret_top(u1, yy) - 0.7), (s * u1, yi, ret_top(u1, yy)), (s * u0, yi, ret_top(u0, yy))], (0, -ny, 0), RUB_T)
        zt = ret_top(U_BANK, yy)
        g.poly(RUB, [(s * U_BANK, yy, BED), (s * U_BANK, yi, BED), (s * U_BANK, yi, zt), (s * U_BANK, yy, zt)], (s, 0, 0), RUB_T)
        u = u_w + T + 0.04                    # its copings
        while u < U_BANK - 0.25:
            u1 = min(u + g.rng.uniform(0.46, 0.82), U_BANK)
            thick = g.rng.uniform(0.19, 0.27)
            z0, z1 = ret_top(u, yy), ret_top(u1, yy)
            th = math.atan2(z1 - z0, u1 - u)
            moved = g.rng.random() < 0.3
            xd = (0.0, -float(s), 0.0)
            yd = (s * math.cos(th), 0.0, math.sin(th))
            with g.at(M=rs.frame_axes((s * u, yy - ny * TR / 2 + (g.rng.uniform(-0.05, 0.05) if moved else 0.0), z0 + (g.rng.uniform(0.0, 0.03) if moved else 0.0)),
                                      xd, yd, tuple(np.cross(xd, yd)))):
                w2 = TR / 2 + g.rng.uniform(0.03, 0.08)
                g.box(S_, (-w2, 0.006, -0.012), (w2, math.hypot(u1 - u, z1 - z0) - 0.006, thick), ch=g.rng.uniform(0.04, 0.075), tint=STONE, jit=0.16)
            u = u1
    # the made ground behind the wall, between the returns
    ub = u_w + T - 0.05
    nu, nyy = 16, 36
    Vf = [(s * (ub + (U_BANK - ub) * i / nu), (Y_DN + 0.2) + (Y_UP - Y_DN - 0.4) * j / nyy,
           fill_z(ub + (U_BANK - ub) * i / nu, (Y_DN + 0.2) + (Y_UP - Y_DN - 0.4) * j / nyy, u_w + T)) for i in range(nu + 1) for j in range(nyy + 1)]
    Ff = [(i * (nyy + 1) + j, (i + 1) * (nyy + 1) + j, (i + 1) * (nyy + 1) + j + 1, i * (nyy + 1) + j + 1) for i in range(nu) for j in range(nyy)]
    g.add("m_earth", Vf, Ff if s > 0 else [f[::-1] for f in Ff], (0.80, 0.78, 0.74), smooth=True)
    # the copings
    y = Y_DN - 0.02
    gone = False
    while y < Y_UP - 0.3:
        ln = g.rng.uniform(0.46, 0.82)
        y1 = min(y + ln, Y_UP + 0.02)
        thick = g.rng.uniform(0.19, 0.27)
        true = keep[0] - 0.3 <= y <= keep[1] + 0.3 or keep[0] - 0.3 <= y1 <= keep[1] + 0.3
        z0, z1 = _wall_top(y), _wall_top(y1)
        th = math.atan2(z1 - z0, y1 - y)
        moved = (not true) and g.rng.random() < 0.28
        psi = math.radians(g.rng.uniform(-4.5, 4.5)) if moved else math.radians(g.rng.uniform(-0.6, 0.6))
        off = g.rng.uniform(-0.06, 0.05) if moved else g.rng.uniform(-0.01, 0.01)
        lift = g.rng.uniform(0.0, 0.03) if moved else 0.0
        xd = (math.cos(psi), math.sin(psi), 0.0)
        yd = (-math.sin(psi) * math.cos(th), math.cos(psi) * math.cos(th), math.sin(th))
        zd = tuple(np.cross(xd, yd))
        uc = uf((z0 + z1) / 2) + (u_w + T - uf((z0 + z1) / 2)) / 2
        if (not true) and (not gone) and -5.2 < y < -3.3:        # one has gone: it lies behind the wall where it fell
            gone = True
            c5, s5 = math.cos(0.5), math.sin(0.5)
            with g.at(M=rs.frame_axes((s * (u_w + T + 0.62), y + 0.2, fill_z(u_w + T + 0.62, y + 0.4, u_w + T) - 0.03), (c5, s5, 0.0), (-s5, c5, 0.0), (0.0, 0.0, 1.0))):
                g.box(S_, (-0.44, 0.0, 0.0), (0.44, y1 - y - 0.01, thick), ch=0.05, tint=STONE, jit=0.14)
        else:
            with g.at(M=rs.frame_axes((s * (uc + off), y, z0 + lift), xd, yd, zd)):
                w2 = T / 2 + g.rng.uniform(0.03, 0.09)
                g.box(S_, (-w2, 0.006, -0.012), (w2, math.hypot(y1 - y, z1 - z0) - 0.006, thick), ch=g.rng.uniform(0.04, 0.075), tint=STONE, jit=0.16)
        y = y1
    # what grows in it
    for (ya, yb, za, zb, k) in ((0.9, 3.4, UP + 0.18, UP + 0.95, 3), (-2.6, -0.2, UP - 0.35, UP + 0.6, 2), (-6.6, -3.2, LOW + 0.22, LOW + 1.05, 3)):
        for _ in range(k):
            yy, zz = g.rng.uniform(ya, yb), g.rng.uniform(za, zb)
            if zz < _wall_top(yy) - 0.12 and not (keep[0] - 0.4 < yy < keep[1] + 0.4 and zz > 0.6):
                fern(g, (s * (uf(zz) - 0.01), yy, zz), (-s, 0.0, 0.25), fronds=g.rng.randrange(6, 10), L=g.rng.uniform(0.3, 0.5))
    with g.at((s * (u_w + T), 0.0, 0.0), n=(s, 0, 0)):
        rs.weeds(g, -0.3 if s > 0 else -2.5, 2.5 if s > 0 else 0.3, n=14, z=WALL_UP - 0.08, h=0.26, reach=0.6, tint=(0.085, 0.115, 0.050))     # on the made ground, along the wall's back


def silt_bar(g, s, c=(0.95, -8.9), ru=2.7, ry=3.9):
    """What the river drops where the fall slackens against one bank: a bar of silt and shingle lying along the bank
    below the wall, ragged at its edge, its back just out of the lower water. Its bank side is under the bank."""
    n = 22

    def hgt(a, b):
        th = math.atan2(b, a)
        r = math.hypot(a, b) / (1.0 + 0.22 * math.sin(3 * th + 1.0) + 0.13 * math.sin(5 * th + 2.2) + 0.07 * math.sin(9 * th))
        return r, LOW - 0.80 + 0.93 * max(0.0, 1 - r * r) ** 0.7

    V, F, idx = [], [], {}
    for i in range(n + 1):
        for j in range(n + 1):
            a, b = -1.35 + 2.7 * i / n, -1.35 + 2.7 * j / n
            u, y = c[0] + a * ru, c[1] + b * ry
            idx[(i, j)] = len(V)
            V.append((s * u, y, hgt(a, b)[1] + 0.025 * math.sin(3.1 * u + 1.7 * y)))
    for i in range(n):
        for j in range(n):
            if hgt(-1.35 + 2.7 * (i + 0.5) / n, -1.35 + 2.7 * (j + 0.5) / n)[0] < 1.06:
                f = (idx[(i, j)], idx[(i + 1, j)], idx[(i + 1, j + 1)], idx[(i, j + 1)])
                F.append(f if s > 0 else f[::-1])
    g.add(GRAVEL, V, F, (0.80, 0.78, 0.72), smooth=True)
    for _ in range(9):                                          # stones stranded on it, half bedded
        a, b = g.rng.uniform(-0.9, 0.3), g.rng.uniform(-0.8, 0.8)
        r, z = hgt(a, b)
        if r > 0.9:
            continue
        sz = g.rng.uniform(0.12, 0.30)
        rough(g, S_, (s * (c[0] + a * ru), c[1] + b * ry, z + sz * 0.05), (sz * g.rng.uniform(1.1, 1.7), sz * g.rng.uniform(0.9, 1.3), sz * 0.6), g.jit((0.60, 0.58, 0.53), 0.25), d=0.55)


def build_end(seed=92, s=1, sluice=False):
    """The weir's end against a bank on the s * X side, an 8 m slot: the weir runs on to the wing wall."""
    g = rs.Geo(seed)
    u_weir = -0.6 if sluice else 1.2          # where the weir stops
    u_w = 1.1 if sluice else 1.2              # the wing wall's face at the water

    def X(u0, u1):
        return sorted((s * u0, s * u1))

    with g.group("weir"):
        weir_run(g, -4.0, u_weir, s)
    with g.group("wall"):
        wing_wall(g, u_w, s, keep=(0.2, 1.5) if sluice else (1e9, -1e9))
    if not sluice:
        with g.group("drift"):
            silt_bar(g, s)
            # a bough the last flood left across the sill, against the wall
            limb(g, (s * -2.4, 0.70, UP - 0.10), (s * 1.10, -0.20, UP + 0.40), 0.12, 0.060)
            limb(g, (s * -1.5, 0.45, UP + 0.02), (s * -2.1, -0.75, UP + 0.30), 0.055, 0.020)
            limb(g, (s * 0.05, 0.14, UP + 0.16), (s * 0.75, -1.50, UP - 0.16), 0.070, 0.028)
            limb(g, (s * -0.55, 0.36, UP + 0.06), (s * -1.0, -0.7, UP + 0.34), 0.048, 0.016)
            limb(g, (s * 0.55, -0.72, UP + 0.02), (s * 0.2, -1.5, UP - 0.22), 0.022, 0.010)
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
            # the channel floor: wet stone from the pond to the toe
            xa, xb = X(0.0, u_w + 0.02)
            yy = 1.2
            while yy > TOE_Y - 0.6:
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
    """Sixty years in a river. The glacis is dark and wet, slimed green in streaks that run with the water, browner
    and blacker toward the toe; the walls carry the pond's line and the river's, green below and a wet green rim
    above, and the wall beside the fall is wet and green from the spray; the silt bar dries pale on its back and is
    dark where the river laps it."""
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
        n3 = nz.fbm(Pf * np.array([0.55, 0.9, 0.9], np.float32) + 23.0, 3)
        streak = nz.fbm(Pf * np.array([3.4, 0.22, 0.22], np.float32) + 41.0, 3)              # runs with the water
        ms = [str(m) for m in M] if M is not None else [""] * len(P)
        wet = np.array([m in (WET, GLACIS) for m in ms])
        slope = np.array([m == GLACIS for m in ms])
        wall = np.array([m in (A, RUB) for m in ms])
        gravel = np.array([m == GRAVEL for m in ms])
        y, z = P[:, 1], P[:, 2]
        vert = np.abs(N[:, 2]) < 0.5
        t = np.clip((SILL_Y0 - y) / RUN, 0.0, 1.0)
        # wet stone: dark, darker in patches, darkest toward the toe and under the lower water
        w = wet.astype(float)[:, None]
        k = k * (1 - w) + k * w * np.array([0.50, 0.51, 0.46])
        dark = (wet * np.clip(0.2 + 1.6 * n3, 0.0, 1.0) * 0.55)[:, None]
        k = k * (1 - dark) + k * dark * np.array([0.45, 0.47, 0.40])
        low = (wet * np.clip((t - 0.45) / 0.55, 0.0, 1.0) * 0.6)[:, None]
        k = k * (1 - low) + k * low * np.array([0.52, 0.50, 0.42])
        # green slime in streaks down the glacis, strongest in its upper half where the sheet is thin
        slime = (slope * np.clip(0.35 + 2.4 * streak + 0.5 * n2, 0.0, 1.0) * np.clip(1.15 - 0.9 * t, 0.2, 1.0) * 0.9)[:, None]
        k = k * (1 - slime) + k * slime * np.array([0.42, 0.86, 0.22])
        rust = (slope * np.clip(-0.25 - 2.2 * streak + 0.4 * n1, 0.0, 1.0) * 0.5)[:, None]   # iron-brown runs between them
        k = k * (1 - rust) + k * rust * np.array([1.10, 0.74, 0.42])
        # the sill and the toe stones: slimed on their sides
        blk = wet & ~slope
        s2 = (blk * np.clip(0.60 + 1.4 * n1 + 0.7 * n2, 0.0, 1.0) * np.where(vert, 0.9, 0.35))[:, None]
        k = k * (1 - s2) + k * s2 * np.array([0.40, 0.78, 0.20])
        # the walls: each water's line, and the spray beside the fall
        line = np.where(y > SILL_Y0, UP, LOW)
        d = line + 0.04 * (1 + n2) - z
        band = (wall * vert * np.clip(d / 0.10, 0.0, 1.0) * (0.80 + 0.2 * np.clip(d / 1.5, 0, 1)))[:, None]
        k = k * (1 - band) + k * band * np.array([0.26, 0.36, 0.20])
        green = np.clip(wall * vert * np.clip(1.0 - np.abs(z - line - 0.10) / 0.30, 0.0, 1.0) * (0.55 + 0.5 * n1) * (z > line), 0.0, 1.0)[:, None]
        k = k * (1 - green) + k * green * np.array([0.50, 0.74, 0.30])                       # the wet green line above each water
        spray = np.clip(wall * vert * np.clip(1.0 - np.abs(y + 2.4) / 3.0, 0.0, 1.0) * np.clip(1.0 - (z - LOW) / 1.9, 0.0, 1.0) * (z > LOW) * (0.5 + 0.5 * n1), 0.0, 1.0)[:, None]
        k = k * (1 - spray) + k * spray * np.array([0.46, 0.60, 0.34])
        # silt and shingle: dark and wet at the water, drying pale on the bar's back
        gw = (gravel * np.clip((LOW + 0.06 - z) / 0.10, 0.0, 1.0))[:, None]
        k = k * (1 - gw) + k * gw * np.array([0.42, 0.42, 0.36])
        return np.clip(k, 0.0, 12.0)
    return fn


NOTE = (" Crest along X, the water falls toward -Y; origin on the crest line at the UPPER water level (z = 0), the lower water at z = -1.0; exported with ground=False. "
        "Water is the engine's: what it runs over is in the slots m_cobble_wet (the glacis; UV0 is the flow, V from 0 at the lip to 2 at the toe) and m_ashlar_wet (sill, "
        "toe, sluice floor); see the sidecar's `water` block. Vertex colour RGB is tint and must multiply base colour.")


def _one(g, asset_id, notes, export=True, extra=None, run_x=(-4.0, 4.0)):
    rs.quick_report(g, asset_id, ignore=("ground_contact", "attachments", "not_too_perfect", "floating"))
    ob = rs.finish(g, asset_id, shade=weir_shade())
    print(asset_id, "tris", shapes.tri_count(ob))
    if export:
        rs.export_asset(ob, asset_id, anchors=g.anchors, footprint=None, notes=notes + NOTE, ground=False, extra=dict(water=dict(WATER, run_x=list(run_x)), age=0.8, **(extra or {})), wmask_ground_z=None)
    return ob


def main():
    ex = "noexport" not in rs.ARGS
    lib.reset()
    _one(build_weir(), "weir_a", "The mill weir, one 8 m module (x = -4 .. 4) that chains: a worn stone sill, a dished glacis of pitched setts 4.6 m long at about 1 in 4, "
         "a toe of rough set stones and a rubble apron under the lower water to y = -8.6.", export=ex, extra=dict(module_m=8.0, chains_along="X"))
    lib.reset()
    back = (" At both ends (y = +4.0 and y = -7.8) the wall returns square into the bank, running 2.6 m beyond the slot's edge and sinking into the ground, and the pocket "
            "behind it is made ground (slot m_earth) up to the copings: the mesh therefore reaches 2.6 m outside its 8 m slot on the bank side, and no water lies behind the "
            "wall whether the tile under it is land or water.")
    _one(build_end(92, 1, False), "weir_end_a", "The weir's +X end against the bank, an 8 m slot: the weir runs on to x = +1.2, then a battered rubble wing wall that stands "
         "1.25 m over the upper water by the pond and comes down with the fall to 0.35 m; copings shifted, one fallen, ferns in the joints. Below it a bar of silt and "
         "shingle along the bank, just out of the lower water (to y = -13), and a bough across the sill." + back, export=ex, extra=dict(module_m=8.0, bank="+X"),
         run_x=(-4.0, 1.15))
    lib.reset()
    _one(build_end(93, -1, True), "weir_end_a_m", "The weir's -X end against the bank, with the mill's sluice in it: a pier, a 1.1 m channel with its oak gate down, the rack "
         "and hand wheel on an oak frame, a plank bridge; the same rubble wing wall. (Not an exact mirror of weir_end_a: the sluice is here, the silt bar and the bough there.)"
         + back, export=ex, extra=dict(module_m=8.0, bank="-X", sluice=True), run_x=(0.65, 4.0))


if __name__ == "__main__":
    main()
