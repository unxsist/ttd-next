"""Station buildings and platform canopies of the eras (docs/art/eras.md sections 3 to 5 and 7; concepts in
art/2d/concept/eras/rail_1935, rail_1970, rail_1995).

    tools/buildpc/bl.sh railstruct art/blender/railstruct/era_stations.py [--only=1935,1935c,1965,1965c,1995,1890] [--norender] [--nomask]

  station_1935_deco_a        Deco and Wire: a booking hall in a tall glazed drum under a thin flat slab, a white render
                             fin with a clock, low brick wings with long steel windows and white bands. 3 x 2 tiles.
  platform_canopy_1935_8m    a flat cantilevered concrete canopy on one central column per 8 m (island module).
  station_1965_a             Concrete and Sodium: a long flat-roofed concourse of board-marked concrete and a curtain
                             wall, a deep fascia, a stair tower; a flat canopy over the platform side. 8 x 2 tiles.
  platform_canopy_1965_8m    a butterfly canopy on V-shaped concrete columns (island module).
  station_1995_roof_a        Contemporary: one 8 m bay of a white steel arched glazed roof 64 m wide and 18 m high,
                             put up over an older station.
  station_1890_shed_a        Brick and Steam (P2): one 8 m bay of an iron-and-glass train shed 32 m wide.

Frames follow the 1905 kit. Station buildings: origin at the footprint's centre on the terrain, the platform side to
-Y: its floor and apron at z = 1.40 (platform level), the apron's edge at y = -(4 * tiles deep) + 0.02 meeting the back
of a platform module in the track tile; the road side to +Y at z = 0. Canopies: origin on the island's centre line (the
tile edge between two tracks 8 m apart) on the terrain, 8 m along Y, columns standing on z = 1.40. Roof and shed bays:
origin at the bay's centre on the terrain, 8 m along Y, spanning X; bays chain along Y.
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct.rs import Opening  # noqa: E402
from railstruct.guideway import bench, bin_, cup, leaves, pane, poster, sticker, spikes, tube, cells_plain  # noqa: E402

F = 1.40
BR, PL, CON, BOARD, ST, PAV, FLR, GLC, GLW = "m_brick", "m_plaster", "m_stone_concrete", "m_stone_concrete_board", "m_steel", "m_paving", "m_paving_2050", "glass_clear", "glass_window"
WHITE = (1.0, 1.0, 1.0)
RENDER = (0.98, 0.96, 0.90)
CRITTALL = (0.05, 0.075, 0.06)          # steel windows in a dark green
CONC = (0.78, 0.78, 0.76)
ALU = (0.55, 0.56, 0.57)
SODIUM = (1.0, 0.55, 0.12)
DARK = (0.035, 0.037, 0.040)


def X(sx, a, b):
    return sorted((sx * a, sx * b))


def steel_window(g, x0, x1, z0, z1, d=0.12, cols=None, rows=None, mat="m_paint", tint=CRITTALL):
    """A steel window in a wall-local frame (face y = 0, outside -y): dark glass set d into the wall, slim bars in a grid
    of small panes, a projecting sill."""
    cols = cols or max(2, int(round((x1 - x0) / 0.45)))
    rows = rows or max(2, int(round((z1 - z0) / 0.42)))
    g.poly(GLW, [(x0, d, z0), (x1, d, z0), (x1, d, z1), (x0, d, z1)], (0, -1, 0))
    g._iron = True
    for i in range(cols + 1):
        x = x0 + (x1 - x0) * i / cols
        w = 0.035 if 0 < i < cols else 0.06
        g.box(mat, (x - w / 2, d - 0.03, z0), (x + w / 2, d + 0.005, z1), tint=tint, grow=False)
    for j in range(rows + 1):
        z = z0 + (z1 - z0) * j / rows
        w = 0.03 if 0 < j < rows else 0.06
        g.box(mat, (x0, d - 0.03, z - w / 2), (x1, d + 0.005, z + w / 2), tint=tint, grow=False)
    g._iron = False
    g.box(CON, (x0 - 0.06, -0.06, z0 - 0.08), (x1 + 0.06, d, z0 + 0.004), ch=0.01, tint=CONC)


def edge_stains(g, edges, z_top, length=(0.8, 2.6), every=(0.5, 1.6), col=(0.55, 0.56, 0.54), rust=0.12):
    """Rain-darkened runs below an edge: edges = [((x0, y0), (x1, y1), (nx, ny))] in plan, the face at the line and its
    outward normal; one run every 0.5 to 1.6 m, each its own width and length, now and then a rust weep."""
    out = []
    for (a, b, n) in edges:
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        t = g.rng.uniform(0.0, every[0])
        while t < L:
            p = (a[0] + (b[0] - a[0]) * t / L, a[1] + (b[1] - a[1]) * t / L)
            if g.rng.random() < rust:
                out.append((p[0], p[1], z_top, g.rng.uniform(0.04, 0.09), g.rng.uniform(0.6, 1.8), (0.62, 0.42, 0.28), 0.9))
            else:
                out.append((p[0], p[1], z_top, g.rng.uniform(0.10, 0.32), g.rng.uniform(*length), tuple(c * g.rng.uniform(0.9, 1.1) for c in col), 0.9))
            t += g.rng.uniform(*every)
    return out


def story(seed, soot=0.0, streak_z=None, extra=None, stains=()):
    """The building's own years: rain streaks below every slab edge and sill (in the cells of its walls), damp at the foot,
    soot (steam era) or traffic grime."""
    from lib.sdf import Noise
    base = rs.weather(seed=seed, drift=0.06, peel=0.3, rust_feet=[0.0, F], stains=list(stains))
    nz = Noise(seed + 2)

    def fn(P, N, M=None, T=None):
        k = np.asarray(base(P, N, M, T), np.float64)
        if k.ndim == 1:
            k = np.repeat(k[:, None], 3, 1)
        P = np.asarray(P, np.float64)
        Pf = P.astype(np.float32)
        n1 = nz.fbm(Pf * np.array([0.5, 0.5, 0.6], np.float32), 3)
        st = nz.fbm(Pf * np.array([5.0, 5.0, 0.2], np.float32) + 3.0, 3)
        ms = np.array([str(m) for m in M])
        z = P[:, 2]
        vert = np.abs(N[:, 2]) < 0.6

        def mix(m, col):
            nonlocal k
            m = np.clip(m, 0.0, 1.0)[:, None]
            k = k * (1 - m) + k * m * np.asarray(col)
        wallish = (ms == PL) | (ms == CON) | (ms == BOARD) | (ms == BR)
        mix(wallish * vert * np.clip(0.15 + 1.9 * st, 0, 1) * 0.35, (0.74, 0.73, 0.70))
        mix(wallish * vert * np.clip(1.0 - z / (0.8 + 0.5 * n1), 0, 1) * 0.6, (0.60, 0.64, 0.55))
        if soot:
            mix(wallish * np.clip(0.3 + 1.2 * n1, 0, 1) * soot, (0.55, 0.53, 0.50))
        if extra:
            k = extra(P, N, ms, k, n1, st)
        return np.clip(k, 0.0, 12.0)
    return fn


# ---------------------------------------------------------------- 1935

def build_1935(seed=70):
    """24 x 16 m (3 x 2 tiles). The drum stands at the middle of the road side, the wings either side, the platform side
    a flat cantilevered canopy over the apron at z = 1.40."""
    g = rs.Geo(seed)
    RD, CY, ZD = 4.8, 1.2, 9.6                       # drum radius, centre y, top of its glazing
    with g.group("apron"):
        g.box(BR, (-11.5, -7.98, -0.2), (11.5, -3.9, F - 0.14), tint=WHITE, skip=("-z",))
        rs.coping_row(g, -11.5, 11.5, -7.98, -7.60, F - 0.12, F, block=0.9)
        rs.paving(g, -11.45, -7.58, 11.45, -3.92, F, rows=4)
    with g.group("wings"):
        for sx in (-1, 1):
            xa, xb = X(sx, 4.6, 11.36)
            y0, y1 = -3.9, 5.2
            zt = F + 4.0
            g.box(BR, (xa, y0, -0.2), (xb, y1, F), tint=WHITE, skip=("-z",))          # plinth up to platform level
            # walls in the kit's frame, with long steel windows in a band
            for (org, nrm, w, z0) in (((xa, y0, 0.0), (0, -1, 0), xb - xa, F), ((xb, y1, 0.0), (0, 1, 0), xb - xa, F),
                                       ((sx * 11.36, y0 if sx > 0 else y1, 0.0), (sx, 0, 0), y1 - y0, F)):
                o = org if nrm != (0, 1, 0) else (xb, y1, 0.0)
                if nrm == (sx, 0, 0):
                    o = (sx * 11.36, y0, 0.0) if sx > 0 else (sx * 11.36, y1, 0.0)
                if nrm == (0, -1, 0):
                    o = (xa, y0, 0.0)
                with g.at(o, n=nrm):
                    wn = []
                    k = int(w // 3.2)
                    for i in range(k):
                        c = w * (i + 0.5) / k
                        wn.append(Opening(c - 1.25, c + 1.25, z0 + 0.95, z0 + 2.55, sill=False))
                    rs.wall(g, BR, w, z0, zt, openings=wn, reveal=0.12)
                    for op in wn:
                        steel_window(g, op.x0, op.x1, op.z0, op.z1, cols=6, rows=4)
                    g.box(PL, (-0.02, -0.05, zt - 0.55), (w + 0.02, 0.06, zt - 0.25), tint=RENDER, grow=False)     # white band
                    g.box(PL, (-0.02, -0.05, z0 + 0.62), (w + 0.02, 0.06, z0 + 0.80), tint=RENDER, grow=False)
            with g.at((sx * 4.6, y1 if sx > 0 else y0, 0.0), n=(-sx, 0, 0)):                         # the wall toward the drum
                rs.wall(g, BR, y1 - y0, F, zt)
            g.box(CON, (xa - 0.12, y0 - 0.12, zt), (xb + 0.12, y1 + 0.12, zt + 0.22), ch=0.02, tint=CONC)           # flat roof slab, a thin edge
            g.box("m_gravel", (xa + 0.1, y0 + 0.1, zt + 0.22), (xb - 0.1, y1 - 0.1, zt + 0.26), tint=(0.7, 0.7, 0.68), skip=("-z",))
        # doors from the wings onto the apron
        for sx in (-1, 1):
            g.box("m_paint", (sx * 7.4 - 0.75, -3.93, F), (sx * 7.4 + 0.75, -3.88, F + 2.3), tint=CRITTALL)
    with g.group("drum"):
        n = 20
        Pz0, Pz1 = 0.0, ZD
        for i in range(n):                                       # render fins and glazing strips between them
            a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            am = (a0 + a1) / 2
            p = lambda a, r: (r * math.cos(a), CY + r * math.sin(a))      # noqa: E731
            if math.sin(am) < -0.93 and abs(math.cos(am)) < 0.25:  # behind the clock fin: solid render
                (ax_, ay_), (bx_, by_) = p(a0, RD), p(a1, RD)
                cells_plain(g, PL, (ax_, ay_), (bx_, by_), F, ZD, (math.cos(am), math.sin(am), 0), RENDER, cx=0.4, cz=0.5)
                continue
            fa = a0 + 0.035
            fb = a1 - 0.035
            for (u0, u1) in ((a0, fa), (fb, a1)):               # fin faces
                (ax_, ay_), (bx_, by_) = p(u0, RD + 0.18), p(u1, RD + 0.18)
                cells_plain(g, PL, (ax_, ay_), (bx_, by_), 0.0, ZD, (math.cos(am), math.sin(am), 0), RENDER, cx=0.3, cz=0.5)
            for (u, s_) in ((fa, 1), (fb, -1)):
                (ax_, ay_), (bx_, by_) = p(u, RD - 0.05), p(u, RD + 0.18)
                cells_plain(g, PL, (ax_, ay_), (bx_, by_), 0.0, ZD, (-math.sin(u) * s_, math.cos(u) * s_, 0), RENDER, cx=0.3, cz=0.5)
            (ax_, ay_), (bx_, by_) = p(fa, RD - 0.05), p(fb, RD - 0.05)
            g.poly(GLW, [(ax_, ay_, 0.6), (bx_, by_, 0.6), (bx_, by_, ZD - 0.3), (ax_, ay_, ZD - 0.3)], (math.cos(am), math.sin(am), 0))
            g._iron = True
            for z in np.arange(0.6, ZD - 0.2, 0.62):            # glazing bars across the strip
                tube(g, "m_paint", (ax_, ay_, z), (bx_, by_, z), 0.016, CRITTALL, 4)
            g._iron = False
            cells_plain(g, PL, (ax_, ay_), (bx_, by_), 0.0, 0.6, (math.cos(am), math.sin(am), 0), RENDER, cx=0.3, cz=0.3)
        # the slab that caps it: thin, oversailing, then a set-back parapet ring
        g.lathe(CON, [(0.0, ZD), (RD + 1.0, ZD), (RD + 1.0, ZD + 0.32), (RD - 0.3, ZD + 0.32), (RD - 0.3, ZD + 0.95), (RD - 0.55, ZD + 0.95), (RD - 0.55, ZD + 0.4), (0.0, ZD + 0.4)],
                24, center=(0.0, CY, 0.0), tint=CONC, smooth=False)
        g.lathe(CON, [(0.0, ZD - 0.02), (RD + 1.0, ZD - 0.02)], 24, center=(0.0, CY, 0.0), tint=(0.82, 0.82, 0.8), smooth=False)
        # the entrance: a flat canopy on two slim columns, steps of terrazzo
        g.box(CON, (-3.4, RD + CY - 0.4, 3.4), (3.4, RD + CY + 1.45, 3.62), ch=0.03, tint=CONC)
        for xx in (-3.0, 3.0):
            tube(g, ST, (xx, RD + CY + 1.2, 0.0), (xx, RD + CY + 1.2, 3.4), 0.08, (0.15, 0.17, 0.16), 10)
        for k in range(3):
            g.box(CON, (-2.6 + 0.3 * k, RD + CY - 0.1 + 0.0, -0.2), (2.6 - 0.3 * k, RD + CY + 1.2 - 0.3 * k, 0.05 + 0.15 * k), ch=0.01, tint=CONC)
        g.box("m_paint", (-1.1, RD + CY - 0.12, 0.2), (1.1, RD + CY - 0.06, 2.6), tint=CRITTALL)
        g.anchor("door_road", (0.0, RD + CY + 1.4, 0.0))
    with g.group("tower"):
        tx, ty, tw = 0.0, -2.7, 1.3                                # the fin with the clock, rising from the drum's back to 14 m
        g.box(PL, (tx - tw, ty - 0.55, 0.0), (tx + tw, ty + 0.55, 14.0), tint=RENDER)
        for k in range(3):                                         # three deco steps at its top
            g.box(PL, (tx - tw - 0.1 + 0.25 * k, ty - 0.65 + 0.1 * k, 12.6 + 0.35 * k), (tx + tw + 0.1 - 0.25 * k, ty + 0.65 - 0.1 * k, 12.95 + 0.35 * k), tint=RENDER)
        for sy in (-1, 1):                                         # the clock: a dial with hour marks and hands, no numerals
            yc = ty + sy * 0.57
            g.lathe("m_paint", [(0.0, -0.02), (0.95, -0.02), (0.95, 0.03), (0.0, 0.03)], 24, center=(tx, yc, 10.9), tint=(0.92, 0.90, 0.84), axis="y")
            g.lathe("m_paint", [(0.95, -0.03), (1.05, -0.03), (1.05, 0.05), (0.95, 0.05)], 24, center=(tx, yc, 10.9), tint=(0.12, 0.10, 0.06), axis="y")
            for h in range(12):
                a = 2 * math.pi * h / 12
                g.box("m_paint", (tx + 0.82 * math.cos(a) - 0.03, yc + sy * 0.035, 10.9 + 0.82 * math.sin(a) - 0.03), (tx + 0.82 * math.cos(a) + 0.03, yc + sy * 0.045, 10.9 + 0.82 * math.sin(a) + 0.03),
                      tint=DARK, grow=False)
            g.box("m_paint", (tx - 0.02, yc + sy * 0.05, 10.9), (tx + 0.02, yc + sy * 0.06, 11.5), tint=DARK, grow=False)
            g.box("m_paint", (tx, yc + sy * 0.05, 10.88), (tx + 0.42, yc + sy * 0.06, 10.92), tint=DARK, grow=False)
        g.anchor("clock", (tx, ty - 0.6, 10.9))
    with g.group("canopy"):
        g.box(CON, (-11.3, -7.25, F + 3.05), (11.3, -3.9, F + 3.27), ch=0.03, tint=CONC)            # cantilevered from the wings, no columns
        g.box(PL, (-11.32, -7.32, F + 2.95), (11.32, -7.2, F + 3.30), tint=RENDER, grow=False)       # its rounded nose band in white
        for x in np.arange(-10.0, 10.5, 2.5):
            g.lathe("emit_lamp", [(0.0, -0.02), (0.13, 0.08), (0.0, 0.2)], 10, center=(x, -6.1, F + 2.83), smooth=True)
        for sx in (-1, 1):
            bench(g, sx * 8.8, -4.6, F, along="x", L=2.0)
            bin_(g, sx * 6.0, -4.5, F)
            poster(g, sx * 9.0, -3.86, F + 0.6, (0, -1, 0), w=1.0, h=1.4)
        leaves(g, -11.0, -7.4, 11.0, -4.0, F, 50, cluster=[(-11.0, -4.2), (11.0, -4.2)])
    g.anchor("door", (0.0, -3.9, F))
    g.anchor("chimney_a", (-8.5, 3.0, F + 4.6))
    return g


def build_canopy_1935(seed=71):
    """An island module: one central column at y = 0, a cross-beam cantilevering 3.0 m each way, a flat slab 8 m long
    with a thin upturned edge; globe lights under it."""
    g = rs.Geo(seed, period_y=8.0)
    zs = F + 3.30                                   # underside of the slab at its edges: 4.70 above the terrain
    with g.group("column"):
        g.lathe(CON, [(0.30, F), (0.24, F + 0.25), (0.20, zs - 0.6), (0.34, zs - 0.05)], 16, center=(0.0, 0.0, 0.0), tint=CONC)
        g.box(CON, (-0.36, -0.36, F - 0.02), (0.36, 0.36, F + 0.08), ch=0.02, tint=CONC)
    with g.group("slab"):
        g.prism(CON, [(-3.0, zs), (3.0, zs), (3.0, zs + 0.18), (0.4, zs + 0.45), (-0.4, zs + 0.45), (-3.0, zs + 0.18)], -0.35, 0.35, axis="y", tint=CONC)   # the cross-beam
        g.box(CON, (-3.0, -4.0, zs + 0.18), (3.0, 4.0, zs + 0.34), tint=CONC)
        for sx in (-1, 1):
            xa, xb = X(sx, 2.92, 3.0)
            g.box(CON, (xa, -4.0, zs + 0.06), (xb, 4.0, zs + 0.48), tint=CONC, grow=False)          # upturned edge
            g.box(PL, (sorted((sx * 3.0, sx * 3.012))[0], -4.0, zs + 0.06), (sorted((sx * 3.0, sx * 3.012))[1], 4.0, zs + 0.48), tint=RENDER, grow=False)
        g.box("m_matte", (-2.92, -4.0, zs + 0.34), (2.92, 4.0, zs + 0.36), tint=(0.16, 0.16, 0.17), skip=("-z",))           # bitumen felt over the slab
        for y in (-2.0, 2.0):
            for sx in (-1, 1):
                g.lathe("emit_lamp", [(0.0, -0.02), (0.12, 0.08), (0.0, 0.2)], 10, center=(sx * 1.4, y, zs - 0.02), smooth=True)
        g._iron = True
        tube(g, "m_paint", (0.0, 0.0, zs + 0.2), (0.0, 0.0, F + 0.2), 0.05, (0.08, 0.10, 0.09), 6)     # the downpipe inside the column's lee
        g._iron = False
    with g.group("furniture"):
        bench(g, 0.0, 2.4, F, along="y", L=2.0)
        bin_(g, 0.6, -1.8, F)
        cup(g, 0.25, 2.7, F + 0.464)
    g.anchor("column_a", (0.0, 0.0, F))
    return g


# ---------------------------------------------------------------- 1965

def build_1965(seed=72):
    """64 x 16 m (8 x 2 tiles): the concourse x -24 .. 20, a service block west, a stair tower east, a plant room on the
    roof, a flat canopy on tapered columns over the platform side."""
    g = rs.Geo(seed)
    YF, YB, ZR = -3.0, 4.6, 6.2                          # concourse back (platform side) and front, roof underside
    with g.group("apron"):
        g.box(BOARD, (-31.5, -7.98, -0.2), (31.5, YF, F - 0.1), tint=WHITE, skip=("-z",))
        g.box(CON, (-31.5, -7.98, F - 0.12), (31.5, -7.62, F), ch=0.01, tint=CONC)
        rs.paving(g, -31.45, -7.60, 31.45, YF - 0.02, F, mat=FLR, tint=(0.80, 0.79, 0.76), cell=0.6)
    with g.group("concourse"):
        g.box(CON, (-24.0, YF, -0.2), (20.0, YB, 0.15), tint=CONC, skip=("-z",))
        # the road front: a curtain wall of aluminium and dark glass with blue spandrel panels at the top
        for k in range(30):
            x0 = -24.0 + 44.0 * k / 30
            x1 = -24.0 + 44.0 * (k + 1) / 30
            g.box(ST, (x0 - 0.04, YB - 0.04, 0.15), (x0 + 0.04, YB + 0.12, ZR), tint=ALU)
            g.poly(GLW, [(x0 + 0.04, YB + 0.04, 0.3), (x1 - 0.04, YB + 0.04, 0.3), (x1 - 0.04, YB + 0.04, 4.4), (x0 + 0.04, YB + 0.04, 4.4)], (0, 1, 0))
            g.poly("m_paint", [(x0 + 0.04, YB + 0.03, 4.5), (x1 - 0.04, YB + 0.03, 4.5), (x1 - 0.04, YB + 0.03, ZR - 0.05), (x0 + 0.04, YB + 0.03, ZR - 0.05)], (0, 1, 0),
                   g.jit((0.10, 0.18, 0.30), 0.14))
        for z in (0.2, 2.4, 4.45):
            g.box(ST, (-24.0, YB - 0.03, z - 0.04), (20.0, YB + 0.12, z + 0.04), tint=ALU)
        for xd in (-6.0, -2.4):                                   # doors: a darker pair with steel push bars
            g.box("m_paint", (xd, YB + 0.05, 0.15), (xd + 2.0, YB + 0.10, 2.4), tint=(0.06, 0.06, 0.07))
            g.box(ST, (xd + 0.2, YB + 0.10, 1.0), (xd + 1.8, YB + 0.14, 1.06), tint=ALU)
        # the platform side wall: board-marked concrete with a band of glass
        with g.at((-24.0, YF, 0.0), n=(0, -1, 0)):
            ops = [Opening(4.0 + 6.0 * i, 8.6 + 6.0 * i, F + 0.9, F + 2.6, sill=False) for i in range(6)]
            ops.append(Opening(39.0, 42.0, F, F + 2.5, sill=False))
            rs.wall(g, BOARD, 44.0, 0.15, ZR, openings=ops, reveal=0.25)
            for o in ops[:-1]:
                g.poly(GLW, [(o.x0, 0.2, o.z0), (o.x1, 0.2, o.z0), (o.x1, 0.2, o.z1), (o.x0, 0.2, o.z1)], (0, -1, 0))
                for x in np.linspace(o.x0, o.x1, 4):
                    g.box(ST, (x - 0.03, 0.15, o.z0), (x + 0.03, 0.24, o.z1), tint=ALU)
        # the roof slab and its deep fascia, oversailing the road front as a canopy
        g.box(CON, (-24.6, YF - 0.3, ZR), (20.6, YB + 2.6, ZR + 0.3), tint=CONC)
        cells_plain(g, CON, (-24.62, YB + 2.62), (20.62, YB + 2.62), ZR - 0.4, ZR + 1.0, (0, 1, 0), (0.72, 0.72, 0.70), cx=0.6, cz=0.35)
        g.box(CON, (-24.62, YB + 2.0, ZR - 0.4), (20.62, YB + 2.62, ZR + 1.0), tint=(0.72, 0.72, 0.70), skip=("+y",))
        g.box(CON, (-24.62, YF - 0.32, ZR + 0.3), (20.62, YF - 0.0, ZR + 1.0), tint=(0.72, 0.72, 0.70))
        g.box("m_matte", (-24.3, YF, ZR + 0.3), (20.3, YB + 2.0, ZR + 0.34), tint=(0.11, 0.11, 0.115), skip=("-z",))           # felt
        g._stains = edge_stains(g, [((-24.62, YB + 2.62), (20.62, YB + 2.62), (0, 1)), ((-24.62, YF - 0.32), (20.62, YF - 0.32), (0, -1))], ZR - 0.4)
        g._stains += edge_stains(g, [((-31.0, -7.47), (25.0, -7.47), (0, -1))], F + 3.6 - 0.2)
        g._stains += edge_stains(g, [((20.0, -2.5), (25.0, -2.5), (0, -1)), ((25.0, -2.5), (25.0, 4.5), (1, 0)), ((20.0, 4.5), (25.0, 4.5), (0, 1))], 9.0, length=(1.5, 4.5))
        g._stains += edge_stains(g, [((-31.4, -4.0), (-24.0, -4.0), (0, -1)), ((-31.4, -4.0), (-31.4, 6.5), (-1, 0)), ((-31.4, 6.5), (-24.0, 6.5), (0, 1))], 5.2, length=(1.0, 3.5))
        # the name box on the front fascia, lit; blank, a pale panel with a dark bar
        g.box("m_paint", (-12.0, YB + 2.62, ZR - 0.3), (-2.0, YB + 2.85, ZR + 0.9), ch=0.03, tint=(0.08, 0.08, 0.09))
        g.box("emit_screen", (-11.8, YB + 2.851, ZR - 0.15), (-2.2, YB + 2.86, ZR + 0.75), tint=(0.92, 0.92, 0.88), grow=False)
        g.box("m_paint", (-10.8, YB + 2.862, ZR + 0.12), (-3.2, YB + 2.868, ZR + 0.42), tint=(0.10, 0.18, 0.40), grow=False)
        for x in (-20.0, -10.0, 0.0, 10.0):                        # columns under the front canopy, and sodium lamps
            g.box(CON, (x - 0.18, YB + 2.0, 0.0), (x + 0.18, YB + 2.36, ZR), ch=0.02, tint=CONC)
            g.box("emit_lamp", (x + 2.0, YB + 1.0, ZR - 0.08), (x + 3.0, YB + 1.3, ZR - 0.01), tint=SODIUM)
        g.box(BOARD, (-5.0, -1.0, ZR + 0.3), (5.0, 4.0, ZR + 2.0), tint=WHITE)        # plant room
        for x in (-3.5, -1.5, 0.5, 2.5):
            g.lathe(ST, [(0.0, 0.0), (0.35, 0.0), (0.35, 0.8), (0.0, 0.8)], 10, center=(x, 1.5, ZR + 2.0), tint=ALU)
    with g.group("service"):
        for (a_, b_, n_) in (((-31.4, -4.0), (-24.0, -4.0), (0, -1, 0)), ((-24.0, -4.0), (-24.0, 6.5), (1, 0, 0)), ((-24.0, 6.5), (-31.4, 6.5), (0, 1, 0)), ((-31.4, 6.5), (-31.4, -4.0), (-1, 0, 0))):
            cells_plain(g, BOARD, a_, b_, -0.2, 5.2, n_, WHITE, cx=0.4, cz=0.4)
        g.box(CON, (-31.48, -4.1, 5.2), (-23.9, 6.6, 5.45), tint=CONC)
        for k in range(3):
            g.box("m_paint", (-30.5 + 2.4 * k, 6.49, 0.0), (-29.2 + 2.4 * k, 6.55, 2.2), tint=(0.10, 0.22, 0.30))            # service doors
    with g.group("tower"):
        for (a_, b_, n_) in (((20.0, -2.5), (25.0, -2.5), (0, -1, 0)), ((25.0, -2.5), (25.0, 4.5), (1, 0, 0)), ((25.0, 4.5), (20.0, 4.5), (0, 1, 0)), ((20.0, 4.5), (20.0, -2.5), (-1, 0, 0))):
            cells_plain(g, BOARD, a_, b_, -0.2, 9.0, n_, WHITE, cx=0.4, cz=0.4)
        g.box(CON, (19.9, -2.6, 9.0), (25.1, 4.6, 9.3), tint=CONC)
        for z in np.arange(1.5, 8.0, 1.6):                          # slot windows up the stair
            g.poly(GLW, [(22.0, 4.51, z), (23.0, 4.51, z), (23.0, 4.51, z + 1.0), (22.0, 4.51, z + 1.0)], (0, 1, 0))
            g.poly(GLW, [(25.01, 0.5, z), (25.01, 1.5, z), (25.01, 1.5, z + 1.0), (25.01, 0.5, z + 1.0)], (1, 0, 0))
    with g.group("canopy"):
        zc = F + 3.6
        g.box(CON, (-31.0, -7.45, zc), (25.0, YF, zc + 0.24), tint=CONC)
        cells_plain(g, CON, (-31.0, -7.47), (25.0, -7.47), zc - 0.2, zc + 0.5, (0, -1, 0), (0.72, 0.72, 0.70), cx=0.6, cz=0.35)
        g.box(CON, (-31.0, -7.47, zc - 0.2), (25.0, -7.2, zc + 0.5), tint=(0.72, 0.72, 0.70), skip=("-y",))
        for x in np.arange(-28.0, 25.0, 8.0):
            g.box(CON, (x - 0.16, -6.85, F), (x + 0.16, -6.45, zc), ch=0.02, tint=CONC)
            g.box("emit_lamp", (x + 3.0, -6.0, zc - 0.08), (x + 4.2, -5.7, zc - 0.01), tint=SODIUM)
            g.anchor(f"light_{int(x + 28) // 8}", (x + 3.6, -5.85, zc - 0.1))
        for x in (-20.0, -4.0, 12.0):
            bench(g, x, -4.2, F, along="x", L=2.4)
            bin_(g, x + 2.0, -4.1, F)
            poster(g, x - 2.6, -3.0 - 0.27, F + 0.5, (0, -1, 0), w=1.0, h=1.4, torn=x > 0)
        g.box("m_paint", (6.0, -3.9, F), (7.0, -3.27, F + 1.9), ch=0.02, tint=(0.45, 0.06, 0.05))   # a vending machine
        g.box("emit_screen", (6.15, -3.905, F + 1.1), (6.85, -3.9, F + 1.75), tint=(0.9, 0.85, 0.7), grow=False)
        # a phone box: a steel and glass kiosk, its roof sign dark
        g.box(ST, (-15.0, -5.6, F), (-14.0, -4.6, F + 2.4), ch=0.03, tint=(0.62, 0.63, 0.64))
        for (p0, p1, n) in (((-14.98, -5.62), (-14.02, -5.62), (0, -1, 0)), ((-15.02, -5.58), (-15.02, -4.62), (-1, 0, 0))):
            pane(g, [(p0[0], p0[1], F + 0.4), (p1[0], p1[1], F + 0.4), (p1[0], p1[1], F + 2.1), (p0[0], p0[1], F + 2.1)], n, GLW)
        g.box("emit_screen", (-14.9, -5.63, F + 2.15), (-14.1, -5.62, F + 2.32), tint=(0.85, 0.85, 0.80), grow=False)
        # the clock on the stair tower, blank dial with marks
        g.lathe("m_paint", [(0.0, -0.02), (0.6, -0.02), (0.6, 0.05), (0.0, 0.05)], 20, center=(22.5, -2.55, 7.6), tint=(0.90, 0.90, 0.88), axis="y")
        for h in range(12):
            a = 2 * math.pi * h / 12
            g.box("m_paint", (22.5 + 0.5 * math.cos(a) - 0.025, -2.62, 7.6 + 0.5 * math.sin(a) - 0.025), (22.5 + 0.5 * math.cos(a) + 0.025, -2.6, 7.6 + 0.5 * math.sin(a) + 0.025), tint=DARK, grow=False)
        g.box("m_paint", (22.48, -2.63, 7.6), (22.52, -2.61, 7.95), tint=DARK, grow=False)
        g.box("m_paint", (22.5, -2.63, 7.58), (22.78, -2.61, 7.62), tint=DARK, grow=False)
        g.anchor("clock", (22.5, -2.6, 7.6))
        for _ in range(14):
            sticker(g, (g.rng.uniform(-28, 24), -6.85 - 0.002, F + g.rng.uniform(0.8, 1.9)), (0, -1, 0))
        leaves(g, -31.0, -7.5, 25.0, -3.1, F, 120, cluster=[(-31.0, -3.4), (25.0, -3.4), (6.5, -4.2)])
    g.anchor("door", (39.0 - 24.0 + 1.5, YF, F))
    g.anchor("door_road", (-4.0, YB + 1.0, 0.0))
    return g


def build_canopy_1965(seed=73):
    """An island module: one V of two concrete legs from a single foot on the centre line at y = 0, splaying out to a
    butterfly roof 7 m wide whose wings fall to a central gutter; the edges are the high points (5.0 m above the
    terrain, over the train). Sodium lamps along the gutter's soffit."""
    g = rs.Geo(seed, period_y=8.0)
    zg, ze = F + 2.90, F + 3.60                    # the gutter and the edges' underside
    with g.group("vee"):
        g.box(CON, (-0.30, -0.30, F - 0.02), (0.30, 0.30, F + 0.12), ch=0.02, tint=CONC)
        for sx in (-1, 1):
            g.prism(CON, [(0.0, F + 0.1), (sx * 0.30, F + 0.1), (sx * 2.2, zg + 0.35 * 2.2 / 3.5 + 0.02), (sx * 1.85, zg + 0.30 * 1.85 / 3.5 + 0.02)][:: 1 if sx > 0 else -1],
                    -0.16, 0.16, axis="y", tint=CONC)
    with g.group("roof"):
        for sx in (-1, 1):
            pts = [(0.0, zg), (sx * 3.5, ze), (sx * 3.5, ze + 0.16), (0.0, zg + 0.16)]
            g.prism(CON, pts if sx > 0 else pts[::-1], -4.0, 4.0, axis="y", tint=CONC)
            ft = [(0.0, zg + 0.165), (sx * 3.45, ze + 0.165), (sx * 3.45, ze + 0.18), (0.0, zg + 0.18)]
            g.prism("m_matte", ft if sx > 0 else ft[::-1], -4.0, 4.0, axis="y", tint=(0.11, 0.11, 0.115))      # felt
            g.prism(CON, ([(sx * 0.0, zg - 0.30), (sx * 2.6, zg + 0.35 * 2.6 / 3.5 - 0.2), (sx * 2.6, zg + 0.35 * 2.6 / 3.5 + 0.01), (0.0, zg + 0.01)]
                          if sx > 0 else [(0.0, zg + 0.01), (sx * 2.6, zg + 0.35 * 2.6 / 3.5 + 0.01), (sx * 2.6, zg + 0.35 * 2.6 / 3.5 - 0.2), (0.0, zg - 0.30)]),
                    -0.2, 0.2, axis="y", tint=CONC)
            ea, eb = X(sx, 3.45, 3.52)
            g.box(ST, (ea, -4.0, ze - 0.05), (eb, 4.0, ze + 0.30), tint=(0.68, 0.69, 0.70), grow=False)          # aluminium edge trim
        g.box("m_paint", (-0.22, -4.0, zg - 0.06), (0.22, 4.0, zg + 0.17), tint=(0.10, 0.10, 0.10), grow=False)  # the gutter
        g.box("m_paint", (-0.05, -0.05, F + 0.1), (0.05, 0.05, zg - 0.05), tint=(0.10, 0.10, 0.10))               # its downpipe in the V
        for y in (-2.0, 2.0):
            for sx in (-1, 1):
                g.box("emit_lamp", (sx * 1.0 - 0.18, y - 0.5, zg + 0.10 * 1.0 - 0.10), (sx * 1.0 + 0.18, y + 0.5, zg + 0.1 * 1.0 - 0.02), tint=SODIUM)
    with g.group("furniture"):
        bench(g, 0.0, 2.6, F, along="y", L=2.0)
        bin_(g, 0.6, -2.2, F)
        poster(g, -0.2, 1.2, F + 0.6, (-1, 0, 0), w=1.0, h=1.3)
        g._stains = edge_stains(g, [((3.5, -4.0), (3.5, 4.0), (1, 0)), ((-3.5, -4.0), (-3.5, 4.0), (-1, 0))], ze - 0.05, length=(0.3, 0.6))
        g.box(ST, (-0.04, -3.4, F), (0.04, -3.3, F + 2.6), tint=ALU)
        g.box("m_paint", (-0.5, -3.42, F + 2.1), (0.5, -3.28, F + 2.55), tint=(0.86, 0.86, 0.84))                 # a blank name board
        g.box("m_paint", (-0.48, -3.43, F + 2.13), (0.48, -3.422, F + 2.20), tint=(0.10, 0.20, 0.45), grow=False)
    g.anchor("column_a", (0.0, 0.0, F))
    return g


# ---------------------------------------------------------------- 1995

def build_roof_1995(seed=74):
    """One 8 m bay of the arched roof: a white tubular arch truss at y = 0 from springing columns at x = +-31.2 (6.5 m)
    to an 18 m crown; glazing on purlins between, opaque white panels low on each side; gutters at the springing."""
    g = rs.Geo(seed, period_y=8.0)
    SX, ZS, ZC = 31.2, 6.5, 18.0
    W = (0.86, 0.87, 0.88)

    def arch(x, off=0.0):
        t = x / SX
        return ZS + (ZC - ZS) * (1.0 - t * t) - off

    xs = np.linspace(-SX, SX, 41)
    with g.group("arch"):
        for off in (0.0, 1.3):                                         # upper and lower chords
            for i in range(len(xs) - 1):
                tube(g, ST, (xs[i], 0.0, arch(xs[i], off)), (xs[i + 1], 0.0, arch(xs[i + 1], off)), 0.20 if off == 0 else 0.15, W, 10)
        for i in range(len(xs) - 1):                                   # lacing
            a = (xs[i], 0.0, arch(xs[i], 0.0)) if i % 2 == 0 else (xs[i], 0.0, arch(xs[i], 1.3))
            b = (xs[i + 1], 0.0, arch(xs[i + 1], 1.3)) if i % 2 == 0 else (xs[i + 1], 0.0, arch(xs[i + 1], 0.0))
            tube(g, ST, a, b, 0.07, W, 6)
        for sx in (-1, 1):                                             # paired tapered columns at the springing, a cast node
            for dy in (-0.35, 0.35):
                tube(g, ST, (sx * SX, dy, 0.0), (sx * SX, dy * 0.4, ZS - 0.3), 0.20, W, 10)
            g.lathe(ST, [(0.0, -0.4), (0.45, -0.4), (0.55, 0.0), (0.0, 0.3)], 12, center=(sx * SX, 0.0, ZS - 0.3), tint=W)
            g.box(CON, (sx * SX - 0.7, -0.8, -0.3), (sx * SX + 0.7, 0.8, 0.12), ch=0.03, tint=CONC)
    with g.group("cover"):
        xp = np.linspace(-SX + 0.4, SX - 0.4, 33)
        for x in xp:                                                   # purlins
            tube(g, ST, (x, -4.0, arch(x) + 0.25), (x, 4.0, arch(x) + 0.25), 0.07, W, 6)
        for i in range(len(xp) - 1):
            xa, xb = xp[i], xp[i + 1]
            xm = (xa + xb) / 2
            for j in range(4):
                ya, yb = -4.0 + 2.0 * j + 0.02, -4.0 + 2.0 * (j + 1) - 0.02
                pts = [(xa + 0.04, ya, arch(xa) + 0.33), (xb - 0.04, ya, arch(xb) + 0.33), (xb - 0.04, yb, arch(xb) + 0.33), (xa + 0.04, yb, arch(xa) + 0.33)]
                if abs(xm) > SX - 5.0 or i % 4 == 1:
                    pane(g, pts, (0, 0, 1), "m_paint", g.jit((0.80, 0.81, 0.80), 0.06))     # opaque white panels low down and in bands
                else:
                    pane(g, pts, (0, 0, 1), GLW, g.jit((1.0, 1.0, 1.0), 0.08))             # reflective glazing
                for (xa_, za_, xb_, zb_) in ((xa + 0.04, arch(xa) + 0.335, xa + 0.22, arch(xa + 0.22) + 0.335), (xb - 0.22, arch(xb - 0.22) + 0.335, xb - 0.04, arch(xb) + 0.335)):
                    g.poly("m_paint", [(xa_, ya, za_), (xb_, ya, zb_), (xb_, yb, zb_), (xa_, yb, za_)], (0, 0, 1), g.jit((0.30, 0.29, 0.26), 0.2))   # dirt along the bars
                if g.rng.random() < 0.12:
                    c = np.array((xm + g.rng.uniform(-0.4, 0.4), g.rng.uniform(ya + 0.2, yb - 0.2), arch(xm) + 0.34))
                    g.poly("m_paint", [tuple(c + np.array((math.cos(q) * 0.07, math.sin(q) * 0.07, 0.0))) for q in np.linspace(0, 2 * math.pi, 7)[:-1]], (0, 0, 1), (0.6, 0.6, 0.56))
        for sx in (-1, 1):
            ga, gb = X(sx, SX - 0.4, SX + 0.5)
            g.box(ST, (ga, -4.0, ZS - 0.1), (gb, 4.0, ZS + 0.4), tint=W)                     # gutter box
            g._iron = True
            tube(g, "m_paint", (sx * (SX + 0.3), 0.6, ZS), (sx * (SX + 0.3), 0.6, 0.1), 0.06, (0.7, 0.71, 0.72), 6)
            g._iron = False
        spikes(g, (-2.0, -0.2), (2.0, -0.2), arch(0.0) + 0.21)
        for xw in (-14.0, 0.0, 14.0):                                  # maintenance walkways along the roof, a guard rail each
            z = arch(xw) + 0.55
            g.box(ST, (xw - 0.40, -4.0, z), (xw + 0.40, 4.0, z + 0.04), tint=(0.42, 0.43, 0.44))
            for yy in (-4.0, 0.0):
                g.box(ST, (xw + 0.38, yy - 0.02, z), (xw + 0.42, yy + 0.02, z + 1.1), tint=(0.42, 0.43, 0.44))
            tube(g, ST, (xw + 0.40, -4.0, z + 1.1), (xw + 0.40, 4.0, z + 1.1), 0.02, (0.42, 0.43, 0.44), 6)
            for yy in (-3.0, -1.0, 1.0, 3.0):
                g.box(ST, (xw - 0.05, yy - 0.05, arch(xw) + 0.30), (xw + 0.05, yy + 0.05, z), tint=(0.42, 0.43, 0.44))
    g.anchor("springing_w", (-SX, 0.0, ZS))
    g.anchor("springing_e", (SX, 0.0, ZS))
    return g


# ---------------------------------------------------------------- 1890 (P2)

def build_shed_1890(seed=75):
    """One 8 m bay of an iron-and-glass train shed 32 m wide: a wrought-iron arched rib at y = 0 on cast-iron columns at
    x = +-15.6 (7.0 m), a glazed roof with a smoke vent along the crown (14 m), the glass blackened by steam."""
    g = rs.Geo(seed, period_y=8.0)
    SX, ZS, ZC = 15.6, 7.0, 14.0
    IRON = (0.07, 0.085, 0.075)

    def arch(x, off=0.0):
        t = x / SX
        return ZS + (ZC - ZS) * math.sqrt(max(0.0, 1.0 - t * t)) - off

    xs = np.linspace(-SX, SX, 33)
    g._iron = True
    with g.group("rib"):
        for off in (0.0, 0.7):
            for i in range(len(xs) - 1):
                tube(g, "m_paint", (xs[i], 0.0, arch(xs[i], off)), (xs[i + 1], 0.0, arch(xs[i + 1], off)), 0.09, IRON, 6)
        for i in range(len(xs) - 1):
            a = (xs[i], 0.0, arch(xs[i])) if i % 2 == 0 else (xs[i], 0.0, arch(xs[i], 0.7))
            b = (xs[i + 1], 0.0, arch(xs[i + 1], 0.7)) if i % 2 == 0 else (xs[i + 1], 0.0, arch(xs[i + 1]))
            tube(g, "m_paint", a, b, 0.035, IRON, 4)
        for sx in (-1, 1):
            g.lathe("m_paint", [(0.0, 0.0), (0.45, 0.0), (0.45, 0.5), (0.22, 0.7), (0.18, ZS - 1.0), (0.32, ZS - 0.6), (0.38, ZS), (0.0, ZS)], 14,
                    center=(sx * SX, 0.0, 0.0), tint=IRON)
            for _ in (0,):                                              # a cast spandrel bracket
                tube(g, "m_paint", (sx * SX, 0.0, ZS - 1.5), (sx * (SX - 1.8), 0.0, arch(SX - 1.8) - 0.3), 0.05, IRON, 6)
    with g.group("cover"):
        xp = np.linspace(-SX + 0.3, SX - 0.3, 25)
        for x in xp:
            tube(g, "m_paint", (x, -4.0, arch(x) + 0.12), (x, 4.0, arch(x) + 0.12), 0.05, IRON, 5)
        for i in range(len(xp) - 1):
            xa, xb = xp[i], xp[i + 1]
            xm = (xa + xb) / 2
            for j in range(8):
                ya, yb = -4.0 + 1.0 * j + 0.02, -4.0 + 1.0 * (j + 1) - 0.02
                pts = [(xa + 0.03, ya, arch(xa) + 0.17), (xb - 0.03, ya, arch(xb) + 0.17), (xb - 0.03, yb, arch(xb) + 0.17), (xa + 0.03, yb, arch(xa) + 0.17)]
                if abs(xm) < 1.4:
                    continue                                            # the vent gap at the crown
                if abs(xm) > SX - 3.5:
                    pane(g, pts, (0, 0, 1), "m_roof_slate", (0.8, 0.8, 0.82))    # slated low down
                else:
                    pane(g, pts, (0, 0, 1), GLC, g.jit((0.62, 0.60, 0.55), 0.15))       # see-through, grimed by a century of steam
        g.prism("m_paint", [(-1.6, arch(1.6) + 0.2), (1.6, arch(1.6) + 0.2), (1.2, ZC + 1.2), (-1.2, ZC + 1.2)], -4.0, 4.0, axis="y", tint=IRON, caps=False)
        g.box("m_roof_slate", (-1.6, -4.0, ZC + 1.2), (1.6, 4.0, ZC + 1.3), tint=(0.8, 0.8, 0.82))
        for sx in (-1, 1):
            g.box("m_paint", (sorted((sx * (SX - 0.2), sx * (SX + 0.4)))[0], -4.0, ZS - 0.2), (sorted((sx * (SX - 0.2), sx * (SX + 0.4)))[1], 4.0, ZS + 0.25), tint=IRON)
    g._iron = False
    g.anchor("smoke_vent", (0.0, 0.0, ZC + 1.2))
    return g


def shed_shade():
    def black(P, N, ms, k, n1, st):
        z = P[:, 2]
        glass = (ms == GLW)
        m = (np.clip((z - 7.0) / 6.0, 0, 1) * (0.5 + 0.4 * n1))[:, None]
        return k * (1 - m) + k * m * np.array([0.35, 0.34, 0.32])
    return story(75, soot=0.5, extra=black)


VC = (" Vertex colour RGB is tint and must multiply base colour; alpha is sway on foliage only. No text anywhere: the clock has marks and hands, no "
      "numerals; boards and posters are colour blocks.")
SPLIT = (" Split level like station_building_a: the platform side's floor and apron at z = 1.40, the apron's coping reaching y = {y} to meet the back of a "
         "platform module in the track tile; the road side at z = 0. Origin at the footprint's centre on the terrain.")
ISLAND = (" Island module like platform_canopy_8m: origin on the island's centre line (the tile edge between two tracks 8 m apart) on the terrain, 8 m along Y, "
          "standing on the platform top at z = 1.40; chains along Y.")


def main():
    only = rs.ARGS.get("only", "1935,1935c,1965,1965c,1995,1890").split(",")
    jobs = [("1935", "station_1935_deco_a", build_1935, [3, 2], 0.45, "Deco booking hall, 3 x 2 tiles (24 x 16 x 14 m): a glazed drum under a thin flat slab, a "
             "white render fin with a clock, brick wings with long steel windows and white bands, a cantilevered flat canopy over the platform side." + SPLIT.format(y=-7.98),
             dict(soot=0.25)),
            ("1935c", "platform_canopy_1935_8m", build_canopy_1935, None, 0.45, "Flat cantilevered concrete canopy on one central column, 6 m wide: its "
             "underside at the edges is 4.70 m above the terrain, clear of the trains." + ISLAND, dict(soot=0.25)),
            ("1965", "station_1965_a", build_1965, [8, 2], 0.5, "Concrete concourse, 8 x 2 tiles (64 x 16 x 9 m): board-marked concrete, a curtain wall of "
             "aluminium and dark glass to the road under a deep fascia, a stair tower east, a flat canopy on columns over the platform side, sodium lamps."
             + SPLIT.format(y=-7.98), dict(soot=0.1)),
            ("1965c", "platform_canopy_1965_8m", build_canopy_1965, None, 0.5, "Butterfly canopy on a V of concrete legs, 7 m wide: its edges are its high "
             "points, 5.0 m above the terrain, clear of the trains; sodium lamps under it." + ISLAND, dict(soot=0.1)),
            ("1995", "station_1995_roof_a", build_roof_1995, None, 0.3, "One 8 m bay of a white steel arched glazed roof put up over an older station: 64 m "
             "between the springing columns (x = +/-31.2), 18 m at the crown, springing at 6.5 m. Origin at the bay's centre on the terrain; chains along Y; "
             "the columns stand outside the outer tracks' gauge.", dict()),
            ("1890", "station_1890_shed_a", build_shed_1890, None, 0.6, "One 8 m bay of an iron-and-glass train shed 32 m wide: an arched wrought-iron rib on "
             "cast-iron columns at x = +/-15.6, 14 m at the crown with a smoke vent along it, the glass blackened by steam. Origin at the bay's centre on the "
             "terrain; chains along Y.", dict(soot=0.6))]
    for key, aid, fn, fp, age, notes, sk in jobs:
        if key not in only:
            continue
        lib.reset()
        g = fn()
        rs.quick_report(g, aid, ignore=("ground_contact", "attachments", "not_too_perfect", "floating", "triangle_budget", "coplanar_faces"))
        shade = shed_shade() if key == "1890" else story(len(aid), stains=getattr(g, "_stains", ()), **sk)
        ob = rs.finish(g, aid, shade=shade)
        print(aid, "tris", shapes.tri_count(ob))
        era = int(key[:4])
        if "noexport" not in rs.ARGS:
            extra = dict(era=era, age=age)
            if key in ("1935", "1965"):
                extra.update(floor_z=F, platform_side=dict(apron_edge_y=-7.98, apron_top_z=F))
            if key.endswith("c"):
                extra.update(track_openings=[dict(min=[-5.5, -100.0, -1.0], max=[-2.45, 100.0, 4.6]), dict(min=[2.45, -100.0, -1.0], max=[5.5, 100.0, 4.6])])
            if key in ("1995", "1890"):
                half = 31.2 if key == "1995" else 15.6
                extra.update(module_m=8.0, track_openings=[dict(min=[-(half - 0.7), -100.0, -1.0], max=[half - 0.7, 100.0, 6.0 if key == "1995" else 6.5])])
            rs.export_asset(ob, aid, anchors=g.anchors, footprint=fp, notes=notes + VC, ground=bool(fp), extra=extra, strict=False)


if __name__ == "__main__":
    main()
