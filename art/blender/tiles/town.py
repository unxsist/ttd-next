"""The town kit of the world scenery (the notes of step night-world, section 7): cottages, terraced houses, shops, an inn,
farmhouses, a church, a town hall and a market square; the level crossing and street furniture; rock clusters.

Pivots (the contract): every house at the tile's centre on the ground, its front (door, shopfront) towards +X (the
road), inside its 16 x 16 m tile with its garden; the building about 2.5 m back from the tile's +X edge. Terraced houses
and shops fill the tile's width (y -8 .. 8) so neighbours form a street front. `rd_crossing`: tile centre, rail along X,
road along Y. Street furniture and rocks: their own base / the cluster's centre on the ground.

One small vocabulary builds every model: walls with windows, doors and shopfronts drawn in the wall's own frame; roofs
(gable, hip, half-hip, flush party-wall ends) with ridge tiles, gutters, dormers, skylights and chimneys with pots;
gardens (hedges, fences, paths, vegetable beds, fruit trees, washing, sheds, wells). Painted slots take liveries in the
game (art/unreal/tiles_assets.py LIVERIES): tw_render, tw_brick, tw_door, tw_shutter, tw_awning, tw_rooftile, tw_slate.

Usage: bl.sh <label> art/blender/tiles/town.py [export] [review] [only=<prefix>]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

T = C.TILE
UP = np.array([0.0, 0.0, 1.0])
FRONT = 5.5            # the front wall of a house (x), 2.5 m back from the tile's +X edge

# Walls a notch darker and warmer, roofs less saturated, the slate less blue and a little lighter, whites (trim,
# palings, washing) off-white, so a town sits in the land instead of on it. Richness from the materials' textures,
# never stains.
C.PALETTE.update({
    # walls
    "tw_brick": ((0.47, 0.30, 0.24), 0.9, 0.0),
    "tw_brick_dark": ((0.40, 0.22, 0.17), 0.9, 0.0),
    "tw_render": ((0.75, 0.69, 0.58), 0.92, 0.0),
    "tw_stone": ((0.64, 0.60, 0.52), 0.92, 0.0),
    "tw_ashlar": ((0.72, 0.67, 0.57), 0.88, 0.0),
    "tw_dressing": ((0.77, 0.73, 0.64), 0.88, 0.0),
    "tw_timber": ((0.27, 0.20, 0.15), 0.85, 0.0),
    "tw_board": ((0.36, 0.27, 0.20), 0.88, 0.0),
    # roofs
    "tw_rooftile": ((0.50, 0.33, 0.27), 0.85, 0.0),
    "tw_slate": ((0.39, 0.40, 0.42), 0.8, 0.0),
    "tw_thatch": ((0.55, 0.47, 0.34), 0.95, 0.0),
    "tw_thatch_ridge": ((0.48, 0.41, 0.29), 0.95, 0.0),
    "tw_ridge": ((0.44, 0.29, 0.23), 0.85, 0.0),
    "tw_ridge_slate": ((0.32, 0.33, 0.35), 0.8, 0.0),
    "tw_lead": ((0.45, 0.47, 0.49), 0.6, 0.1),
    "tw_pot": ((0.52, 0.35, 0.27), 0.85, 0.0),
    # paint and glass
    "tw_trim": ((0.80, 0.78, 0.71), 0.6, 0.0),
    "tw_glass": ((0.13, 0.16, 0.19), 0.15, 0.0),
    "tw_glass_lit": ((0.30, 0.33, 0.35), 0.2, 0.0),
    "tw_door": ((0.19, 0.33, 0.25), 0.55, 0.0),
    "tw_shutter": ((0.29, 0.42, 0.33), 0.6, 0.0),
    "tw_awning": ((0.27, 0.44, 0.31), 0.85, 0.0),
    "tw_awning_w": ((0.80, 0.77, 0.68), 0.85, 0.0),
    "tw_iron": ((0.16, 0.17, 0.17), 0.6, 0.3),
    "tw_gold": ((0.76, 0.60, 0.30), 0.4, 0.8),
    "tw_clock": ((0.86, 0.84, 0.78), 0.5, 0.0),
    # grounds and gardens
    "tw_path": ((0.60, 0.55, 0.46), 0.95, 0.0),
    "tw_flags": ((0.62, 0.59, 0.52), 0.92, 0.0),
    "tw_setts": ((0.58, 0.56, 0.53), 0.9, 0.0),
    "tw_soil": ((0.33, 0.25, 0.18), 0.97, 0.0),
    "tw_veg": ((0.36, 0.52, 0.22), 0.85, 0.0),
    "tw_veg_blue": ((0.36, 0.48, 0.40), 0.85, 0.0),
    "tw_hedge": ((0.24, 0.36, 0.15), 0.9, 0.0),
    "tw_leaf": ((0.34, 0.47, 0.20), 0.85, 0.0),
    "tw_yew": ((0.13, 0.22, 0.12), 0.9, 0.0),
    "tw_bark": ((0.36, 0.30, 0.25), 0.9, 0.0),
    "tw_blossom": ((0.90, 0.86, 0.86), 0.8, 0.0),
    "tw_apple": ((0.74, 0.22, 0.15), 0.6, 0.0),
    "tw_fence": ((0.76, 0.74, 0.68), 0.7, 0.0),
    "tw_wood": ((0.52, 0.40, 0.28), 0.85, 0.0),
    "tw_cloth": ((0.86, 0.85, 0.80), 0.9, 0.0),
    "tw_cloth_b": ((0.52, 0.62, 0.76), 0.9, 0.0),
    "tw_cloth_r": ((0.72, 0.30, 0.26), 0.9, 0.0),
    "tw_flower_r": ((0.82, 0.24, 0.24), 0.8, 0.0),
    "tw_flower_y": ((0.92, 0.76, 0.30), 0.8, 0.0),
    "tw_flower_p": ((0.74, 0.52, 0.76), 0.8, 0.0),
    "tw_flower_w": ((0.90, 0.89, 0.85), 0.8, 0.0),
    "tw_water": ((0.20, 0.28, 0.30), 0.08, 0.0),
    "tw_hay": ((0.82, 0.70, 0.42), 0.95, 0.0),
    "tw_grave": ((0.64, 0.63, 0.60), 0.9, 0.0),
    # roads and scenery
    "rd_gravel": ((0.55, 0.51, 0.44), 0.95, 0.0),
    "rd_plank": ((0.50, 0.40, 0.30), 0.85, 0.0),
    "rd_white": ((0.92, 0.91, 0.88), 0.6, 0.0),
    "rd_red": ((0.66, 0.14, 0.11), 0.6, 0.0),
    "sc_rock": ((0.45, 0.44, 0.41), 0.92, 0.0),
    "sc_grass": ((0.38, 0.49, 0.20), 0.92, 0.0),
    "sc_fern": ((0.30, 0.46, 0.17), 0.88, 0.0),
    "rv_road": ((0.62, 0.58, 0.50), 0.95, 0.0),
    "rv_road_town": ((0.56, 0.54, 0.51), 0.9, 0.0),
})
C.REVIEW_TEX.update({"tw_brick": ("tex_brick", 2.0), "tw_brick_dark": ("tex_brick", 2.0, 0.8), "tw_slate": ("tex_slate", 2.0),
                     "tw_rooftile": ("tex_rooftile", 2.0), "tw_thatch": ("tex_thatch", 2.0), "tw_thatch_ridge": ("tex_thatch", 1.5),
                     "tw_render": ("tex_render", 2.0, 0.7), "tw_stone": ("tex_stone", 3.0), "tw_ashlar": ("tex_stone", 4.0, 0.45),
                     "tw_board": ("tex_weatherboard", 2.0), "tw_setts": ("tex_setts", 2.0), "tw_path": ("tex_road_gravel", 3.0),
                     "tw_flags": ("tex_paving", 4.0, 0.7), "tw_hedge": ("tex_leaves", 2.0, 0.6), "tw_leaf": ("tex_leaves", 3.0, 0.45),
                     "rd_gravel": ("tex_road_gravel", 4.0), "sc_rock": ("tex_stone", 3.0, 0.5),
                     "rv_road": ("tex_road_gravel", 4.0), "rv_road_town": ("tex_setts", 2.0)})


# ------------------------------------------------------------------ small helpers

def V(*a):
    return np.array(a, float)


def P3(p):
    p = np.asarray(p, float)
    return p if p.shape[0] == 3 else np.array([p[0], p[1], 0.0])


def normal_of(pts):
    p = np.asarray(pts, float)
    n = np.zeros(3)
    for k in range(len(p)):
        a, b = p[k], p[(k + 1) % len(p)]
        n += np.cross(a, b)
    ln = np.linalg.norm(n)
    return n / ln if ln > 1e-9 else n


def dedupe(pts):
    out = []
    for p in pts:
        p = np.asarray(p, float)
        if not out or np.linalg.norm(p - out[-1]) > 1e-5:
            out.append(p)
    if len(out) > 1 and np.linalg.norm(out[0] - out[-1]) < 1e-5:
        out.pop()
    return out


def opoly(g, pts, slot, want, col=(1, 1, 1), uvs=None):
    """A polygon turned so its normal looks along `want`."""
    pts = dedupe(pts)
    if len(pts) < 3:
        return
    if np.dot(normal_of(pts), want) < 0:
        pts = pts[::-1]
        if uvs is not None:
            uvs = uvs[::-1]
    g.poly(pts, slot, col=col, uvs=uvs) if uvs is not None else g.poly(pts, slot, col=col)


def plane_uv(pts):
    """In-plane metre UVs: u along the face's level direction (the eaves), v down the slope."""
    n = normal_of(pts)
    e = np.cross(UP, n)
    if np.linalg.norm(e) < 1e-6:
        return [(p[0], p[1]) for p in pts]
    e /= np.linalg.norm(e)
    w = np.cross(n, e)
    return [(float(np.dot(p, e)), float(np.dot(p, w))) for p in pts]


def rpoly(g, pts, slot, col=(1, 1, 1), want=UP):
    pts = dedupe(pts)
    if len(pts) < 3:
        return
    if np.dot(normal_of(pts), want) < 0:
        pts = pts[::-1]
    g.poly(pts, slot, col=col, uvs=plane_uv(pts))


def clip_z(pts, z0, z1):
    """The part of a planar polygon between heights z0 and z1 (Sutherland-Hodgman on two planes)."""
    def clip(poly, keep, zc):
        out = []
        for i in range(len(poly)):
            a, b = poly[i], poly[(i + 1) % len(poly)]
            ka, kb = keep(a[2]), keep(b[2])
            if ka:
                out.append(a)
            if ka != kb and abs(b[2] - a[2]) > 1e-9:
                t = (zc - a[2]) / (b[2] - a[2])
                out.append(a + (b - a) * t)
        return out
    poly = [np.asarray(p, float) for p in pts]
    poly = clip(poly, lambda z: z >= z0, z0) if poly else poly
    poly = clip(poly, lambda z: z <= z1, z1) if poly else poly
    return poly


def roof_face(g, pts, slot, col, rng, course=0.9):
    """A roof slope in bands of slightly different tone (courses weathered evenly, never dirty); the lowest band a shade
    darker, as the eaves course reads from above."""
    pts = dedupe(pts)
    if slot == "tw_thatch" or len(pts) < 3:
        rpoly(g, pts, slot, col=col)
        return
    zs = [p[2] for p in pts]
    z0, z1 = min(zs), max(zs)
    n = max(1, int(round((z1 - z0) / course)))
    for i in range(n):
        a, b = z0 + (z1 - z0) * i / n, z0 + (z1 - z0) * (i + 1) / n
        part = clip_z(pts, a - (1e-6 if i == 0 else 0), b + (1e-6 if i == n - 1 else 0))
        if len(part) < 3:
            continue
        t = float(rng.uniform(0.95, 1.05)) * (0.9 if i == 0 else 1.0)
        rpoly(g, part, slot, col=(col[0] * t, col[1] * t, col[2] * t))


def tone(rng, a=0.06):
    t = float(rng.uniform(1 - a, 1 + a))
    return (t, t, t)


def hue(rng, a=0.05):
    return tuple(float(rng.uniform(1 - a, 1 + a)) for _ in range(3))


def ico(g, c, r, slot, col=(1, 1, 1), squash=1.0, rng=None, jitter=0.0, sub=0):
    """A small icosahedron (20 faces), squashed in z, its corners jittered: leaves, shrubs, flowers, cabbages."""
    t = (1 + 5 ** 0.5) / 2
    vs = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    fs = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
          (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    vs = [np.array(v, float) / np.linalg.norm(v) for v in vs]
    if sub:
        cache = {}
        nf = []

        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in cache:
                m = vs[a] + vs[b]
                vs.append(m / np.linalg.norm(m))
                cache[k] = len(vs) - 1
            return cache[k]
        for a, b, cc in fs:
            ab, bc, ca = mid(a, b), mid(b, cc), mid(cc, a)
            nf += [(a, ab, ca), (b, bc, ab), (cc, ca, bc), (ab, bc, ca)]
        fs = nf
    c = np.asarray(c, float)
    idx = []
    for v in vs:
        k = 1.0 + (float(rng.uniform(-jitter, jitter)) if rng is not None and jitter else 0.0)
        idx.append(g.vert(c + np.array([v[0] * r * k, v[1] * r * k, v[2] * r * k * squash])))
    for f in fs:
        g.face([idx[f[0]], idx[f[1]], idx[f[2]]], slot, col=col, smooth=True)


def octa(g, c, r, slot, col=(1, 1, 1), h=None):
    """A tiny diamond (8 faces): a flower head or a seedling, cheap."""
    h = r if h is None else h
    c = np.asarray(c, float)
    ring = [g.vert(c + (r * math.cos(a), r * math.sin(a), 0)) for a in (0, math.pi / 2, math.pi, 1.5 * math.pi)]
    top, bot = g.vert(c + (0, 0, h)), g.vert(c - (0, 0, h * 0.6))
    for k in range(4):
        g.face([ring[k], ring[(k + 1) % 4], top], slot, col=col)
        g.face([ring[(k + 1) % 4], ring[k], bot], slot, col=col)


def bar(g, p0, p1, w, h, slot, col=(1, 1, 1)):
    """A rectangular bar from p0 to p1 (w across horizontally, h across the other way), no end caps."""
    p0, p1 = P3(p0), P3(p1)
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    if ln < 1e-6:
        return
    ax = d / ln
    side = np.cross(UP, ax)
    if np.linalg.norm(side) < 1e-6:
        side = np.array([1.0, 0, 0])
    side /= np.linalg.norm(side)
    up = np.cross(ax, side)
    mid = (p0 + p1) / 2
    xf = lambda q: mid + q[0] * ax + q[1] * side + q[2] * up
    g.box((0, 0, 0), (ln, w, h), slot, xf=xf, col=col, bottom=True)


def box(g, x0, y0, z0, x1, y1, z1, slot, col=(1, 1, 1), bottom=False):
    g.box(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)), slot, col=col, bottom=bottom)


def cyl(g, p0, p1, r, slot, n=8, col=(1, 1, 1), caps=True, r1=None):
    g.cylinder(p0, p1, r, slot, n=n, col=col, caps=caps, smooth=True, r1=r1)


class Wall:
    """A wall face in its own frame: s along the wall (to the right seen from outside), z up, d outwards."""

    def __init__(self, g, o, n, length):
        self.g = g
        self.o = np.array([o[0], o[1], 0.0], float)
        self.n = np.array([n[0], n[1], 0.0], float)
        self.u = np.cross(UP, self.n)
        self.L = length

    def p(self, s, z, d=0.0):
        return self.o + self.u * s + self.n * d + UP * z

    def slab(self, sz, d0, d1, slot, col=(1, 1, 1), sides=True):
        """A flat shape (CCW in s, z) standing out of the wall from d0 to d1: its face and its sides."""
        f = [self.p(s, z, d1) for s, z in sz]
        self.g.poly(f, slot, col=col)
        if sides and d1 > d0 + 1e-6:
            b = [self.p(s, z, d0) for s, z in sz]
            n = len(sz)
            for k in range(n):
                k2 = (k + 1) % n
                self.g.poly([b[k], b[k2], f[k2], f[k]], slot, col=col)

    def rect(self, s0, z0, s1, z1, d0, d1, slot, col=(1, 1, 1), sides=True):
        self.slab([(s0, z0), (s1, z0), (s1, z1), (s0, z1)], d0, d1, slot, col=col, sides=sides)

    def face(self, s0, z0, s1, z1, slot, d=0.0, col=(1, 1, 1)):
        self.slab([(s0, z0), (s1, z0), (s1, z1), (s0, z1)], d, d, slot, col=col, sides=False)

    def strut(self, s0, z0, s1, z1, w, d0, d1, slot, col=(1, 1, 1)):
        """A straight timber (or bar) from (s0, z0) to (s1, z1), w wide in the wall's plane."""
        a = np.array([s1 - s0, z1 - z0])
        ln = float(np.hypot(*a))
        nn = np.array([-a[1], a[0]]) / ln * w / 2
        pts = [(s0 - nn[0], z0 - nn[1]), (s1 - nn[0], z1 - nn[1]), (s1 + nn[0], z1 + nn[1]), (s0 + nn[0], z0 + nn[1])]
        if normal_of([self.p(s, z) for s, z in pts]).dot(self.n) < 0:
            pts = pts[::-1]
        self.slab(pts, d0, d1, slot, col=col)


def walls(g, x0, x1, y0, y1, z0, z1, slot, skip=(), col=(1, 1, 1)):
    """The four walls of a block; returns them by side: +x (the front), -x, +y, -y."""
    ws = {"+x": Wall(g, (x1, y0), (1, 0), y1 - y0), "-x": Wall(g, (x0, y1), (-1, 0), y1 - y0),
          "+y": Wall(g, (x1, y1), (0, 1), x1 - x0), "-y": Wall(g, (x0, y0), (0, -1), x1 - x0)}
    for k, w in ws.items():
        if k not in skip:
            w.face(0, z0, w.L, z1, slot, col=col)
    return ws


# ------------------------------------------------------------------ openings

def window(w, s, z0, ww, hh, panes=(2, 2), head="lintel", shutters=False, flowers=None, surround=False, sill=True,
           frame="tw_trim", head_slot="tw_dressing", rng=None):
    """A painted timber window: glass, frame, glazing bars and a meeting rail, a stone sill; a lintel, a brick arch or a
    moulded surround over it; shutters and a window box if asked."""
    g = w.g
    s0, s1 = s - ww / 2, s + ww / 2
    w.face(s0, z0, s1, z0 + hh, "tw_glass", d=0.012)
    ft, fd = 0.075, 0.06
    w.rect(s0 - 0.02, z0, s0 + ft, z0 + hh, 0, fd, frame)
    w.rect(s1 - ft, z0, s1 + 0.02, z0 + hh, 0, fd, frame)
    w.rect(s0, z0 + hh - ft, s1, z0 + hh + 0.02, 0, fd, frame)
    w.rect(s0, z0, s1, z0 + ft, 0, fd, frame)
    nx, nz = panes
    for k in range(1, nx):
        sk = s0 + ww * k / nx
        w.rect(sk - 0.018, z0, sk + 0.018, z0 + hh, 0, fd * 0.7, frame)
    for k in range(1, nz):
        zk = z0 + hh * k / nz
        th = 0.05 if (nz % 2 == 0 and k == nz // 2) else 0.018
        w.rect(s0, zk - th / 2, s1, zk + th / 2, 0, fd * (0.9 if th > 0.03 else 0.7), frame)
    if surround:
        b = 0.13
        w.slab([(s0 - b, z0 - 0.02), (s0, z0 - 0.02), (s0, z0 + hh), (s0 - b, z0 + hh)], 0, 0.03, head_slot)
        w.slab([(s1, z0 - 0.02), (s1 + b, z0 - 0.02), (s1 + b, z0 + hh), (s1, z0 + hh)], 0, 0.03, head_slot)
        w.rect(s0 - b - 0.05, z0 + hh, s1 + b + 0.05, z0 + hh + 0.2, 0, 0.07, head_slot)
    if sill:
        w.rect(s0 - 0.1, z0 - 0.09, s1 + 0.1, z0, 0, 0.13, "tw_dressing")
    if head == "lintel":
        w.rect(s0 - 0.12, z0 + hh, s1 + 0.12, z0 + hh + 0.2, 0, 0.035, head_slot)
    elif head == "arch":
        n = 6
        rr = ww / 2 / math.sin(math.radians(32))
        cz = z0 + hh - rr * math.cos(math.radians(32))
        for k in range(n):
            a0, a1 = math.radians(-32 + 64 * k / n), math.radians(-32 + 64 * (k + 1) / n)
            r2 = rr + 0.22
            pts = [(s + rr * math.sin(a0), cz + rr * math.cos(a0)), (s + rr * math.sin(a1), cz + rr * math.cos(a1)),
                   (s + r2 * math.sin(a1), cz + r2 * math.cos(a1)), (s + r2 * math.sin(a0), cz + r2 * math.cos(a0))]
            if normal_of([w.p(a, b) for a, b in pts]).dot(w.n) < 0:
                pts = pts[::-1]
            w.slab(pts, 0, 0.03, "tw_brick_dark", col=(1.15, 1.1, 1.05) if k % 2 else (1, 1, 1))
        w.face(s0, z0 + hh, s1, cz + rr, "tw_brick_dark", d=0.005)
    elif head == "hood":            # a small pediment over the window (the town hall's first floor)
        w.rect(s0 - 0.15, z0 + hh + 0.02, s1 + 0.15, z0 + hh + 0.14, 0, 0.12, head_slot)
        w.slab([(s0 - 0.2, z0 + hh + 0.14), (s1 + 0.2, z0 + hh + 0.14), (s, z0 + hh + 0.5)], 0, 0.1, head_slot)
    if shutters:
        sw = ww / 2 + 0.02
        for a, b in ((s0 - 0.05 - sw, s0 - 0.05), (s1 + 0.05, s1 + 0.05 + sw)):
            w.rect(a, z0 - 0.02, b, z0 + hh + 0.02, 0, 0.045, "tw_shutter")
            for zz in (0.28, 0.72):
                w.face(a + 0.05, z0 + hh * zz - 0.012, b - 0.05, z0 + hh * zz + 0.012, "tw_shutter", d=0.047, col=(0.62, 0.62, 0.62))
    if flowers:
        w.rect(s0 - 0.02, z0 - 0.34, s1 + 0.02, z0 - 0.1, 0, 0.24, "tw_wood")
        rng = rng or np.random.default_rng(int(abs(s) * 100 + z0 * 10))
        n = max(3, int(ww / 0.17))
        for k in range(n):
            c = w.p(s0 + 0.05 + (ww - 0.1) * (k + 0.5) / n, z0 - 0.06 + float(rng.uniform(0, 0.08)), 0.12 + float(rng.uniform(-0.04, 0.04)))
            slot = flowers[k % len(flowers)] if k % 3 else "tw_veg"
            octa(g, c, 0.09, slot, h=0.09)


def door(w, s, dw=1.0, dh=2.15, z0=0.0, fan=True, hood=None, step=True, frame="tw_trim", glazed=False):
    """A panelled front door with its frame, a fanlight, a step and a hood (flat, gabled or a portico)."""
    s0, s1 = s - dw / 2, s + dw / 2
    top = z0 + dh + (0.42 if fan else 0.0)
    w.face(s0, z0, s1, z0 + dh, "tw_door", d=0.02)
    if glazed:
        w.face(s0 + 0.12, z0 + dh * 0.5, s1 - 0.12, z0 + dh - 0.12, "tw_glass", d=0.03)
    else:
        for (a, b) in ((0.12, 0.45), (0.55, 0.88)):
            for (c, d) in ((0.08, 0.47), (0.53, 0.92)):
                w.rect(s0 + dw * c, z0 + dh * a, s0 + dw * d, z0 + dh * b, 0.02, 0.04, "tw_door", col=(0.82, 0.82, 0.82))
    w.rect(s0 + dw * 0.82, z0 + dh * 0.48, s0 + dw * 0.88, z0 + dh * 0.52, 0.04, 0.07, "tw_gold")
    if fan:
        w.face(s0, z0 + dh + 0.06, s1, top - 0.05, "tw_glass", d=0.015)
        w.rect(s0, z0 + dh, s1, z0 + dh + 0.07, 0, 0.07, frame)
        for k in (1, 2, 3):
            sk = s0 + dw * k / 4
            w.rect(sk - 0.015, z0 + dh, sk + 0.015, top, 0, 0.05, frame)
    w.rect(s0 - 0.1, z0, s0 + 0.02, top + 0.05, 0, 0.09, frame)
    w.rect(s1 - 0.02, z0, s1 + 0.1, top + 0.05, 0, 0.09, frame)
    w.rect(s0 - 0.1, top - 0.03, s1 + 0.1, top + 0.08, 0, 0.09, frame)
    if step and z0 < 0.3:
        w.rect(s0 - 0.2, -0.05, s1 + 0.2, 0.17, 0, 0.42, "tw_dressing")
    if hood == "flat":
        w.rect(s0 - 0.3, top + 0.1, s1 + 0.3, top + 0.24, 0, 0.55, frame)
        for a in (s0 - 0.22, s1 + 0.12):
            w.slab([(a, top - 0.25), (a + 0.1, top - 0.25), (a + 0.1, top + 0.1), (a, top + 0.1)], 0, 0.45, frame)
    elif hood == "gable":
        g = w.g
        a, b, zz, ze, dd = s0 - 0.35, s1 + 0.35, top + 0.62, top + 0.12, 0.85
        for p in (a, b):
            opoly(g, [w.p(p, ze, 0), w.p(p, ze, dd), w.p(s, zz, dd), w.p(s, zz, 0)], "tw_rooftile", UP)
        w.slab([(a + 0.05, ze), (b - 0.05, ze), (s, zz - 0.05)], 0, dd, "tw_board")
        for p in (a + 0.08, b - 0.08):
            bar(g, w.p(p, ze - 0.02, dd - 0.06), w.p(p, top - 0.6, 0.05), 0.07, 0.07, "tw_board")
    elif hood == "portico":
        g = w.g
        for p in (s0 - 0.28, s1 + 0.28):
            c = w.p(p, 0.17, 0.62)
            g.lathe([(0.15, 0.17), (0.11, 0.3), (0.1, top + 0.05), (0.14, top + 0.12)], frame, axis="z", center=(c[0], c[1], 0), n=10, cap0=False, cap1=False)
        w.rect(s0 - 0.48, top + 0.12, s1 + 0.48, top + 0.38, 0, 0.8, frame)
        w.slab([(s0 - 0.5, top + 0.38), (s1 + 0.5, top + 0.38), (s, top + 0.75)], 0, 0.78, frame)


def shopfront(w, s0, s1, door_at="right", z_top=3.0, awning=True, rng=None):
    """A shopfront of about 1900: a panelled stallriser, tall glazing in slim mullions, a recessed door at one end, a
    deep fascia (in the door's colour) with a cornice, pilasters, and a striped awning on iron arms."""
    g = w.g
    dw = 1.05
    ds = s1 - 0.3 - dw / 2 if door_at == "right" else s0 + 0.3 + dw / 2
    ws0, ws1 = (s0 + 0.3, ds - dw / 2 - 0.12) if door_at == "right" else (ds + dw / 2 + 0.12, s1 - 0.3)
    # stallriser and glazing
    w.rect(ws0, 0.0, ws1, 0.62, 0, 0.12, "tw_door")
    w.rect(ws0 + 0.1, 0.12, ws1 - 0.1, 0.52, 0.12, 0.14, "tw_door", col=(0.8, 0.8, 0.8))
    w.rect(ws0 - 0.02, 0.62, ws1 + 0.02, 0.7, 0, 0.16, "tw_trim")
    w.face(ws0, 0.7, ws1, z_top - 0.62, "tw_glass_lit", d=0.04)
    n = max(2, int(round((ws1 - ws0) / 1.0)))
    for k in range(n + 1):
        sk = ws0 + (ws1 - ws0) * k / n
        w.rect(sk - 0.035, 0.7, sk + 0.035, z_top - 0.62, 0.0, 0.09, "tw_door")
    w.rect(ws0, z_top - 1.0, ws1, z_top - 0.96, 0.0, 0.08, "tw_door")
    # goods in the window: a few shapes behind the glass would be lost from above; a pale blind line instead
    w.face(ws0 + 0.05, z_top - 0.95, ws1 - 0.05, z_top - 0.65, "tw_awning_w", d=0.045, col=(0.9, 0.9, 0.9))
    # the door, recessed
    door(w, ds, dw=dw, dh=2.2, fan=True, hood=None, step=True, frame="tw_door", glazed=True)
    # fascia, cornice, pilasters
    w.rect(s0, z_top - 0.62, s1, z_top, 0, 0.16, "tw_door")
    w.rect(s0 + 0.4, z_top - 0.52, s1 - 0.4, z_top - 0.1, 0.16, 0.18, "tw_door", col=(0.6, 0.6, 0.6))
    w.rect(s0 + 0.55, z_top - 0.36, s1 - 0.55, z_top - 0.26, 0.18, 0.19, "tw_gold")
    w.rect(s0 - 0.08, z_top, s1 + 0.08, z_top + 0.14, 0, 0.3, "tw_trim")
    for p in (s0, s1):
        w.rect(p - 0.16, 0.0, p + 0.16, z_top, 0, 0.2, "tw_door")
        w.rect(p - 0.2, z_top - 0.7, p + 0.2, z_top - 0.55, 0, 0.24, "tw_trim")
    if awning:
        za, zb, out = z_top - 0.66, z_top - 1.35, 1.7
        n = int((s1 - s0) / 0.45)
        for k in range(n):
            a = s0 + 0.1 + (s1 - s0 - 0.2) * k / n
            b = s0 + 0.1 + (s1 - s0 - 0.2) * (k + 1) / n
            slot = "tw_awning" if k % 2 == 0 else "tw_awning_w"
            opoly(g, [w.p(a, za, 0.2), w.p(b, za, 0.2), w.p(b, zb, out), w.p(a, zb, out)], slot, w.n + UP)
            # the valance
            opoly(g, [w.p(a, zb, out), w.p(b, zb, out), w.p(b, zb - 0.22, out + 0.01), w.p(a, zb - 0.22, out + 0.01)], slot, w.n)
        for p in (s0 + 0.15, s1 - 0.15):
            bar(g, w.p(p, za - 0.05, 0.2), w.p(p, zb - 0.02, out - 0.05), 0.04, 0.04, "tw_iron")


def timber_frame(w, s0, s1, z0, z1, posts, rails, braces=True, skip=()):
    """Close-studded timber framing on a rendered wall: posts at s (between z0, z1), rails at z, corner braces."""
    for s in posts:
        if any(a <= s <= b for a, b in skip):
            continue
        w.rect(s - 0.09, z0, s + 0.09, z1, 0, 0.04, "tw_timber")
    for z in rails:
        w.rect(s0, z - 0.09, s1, z + 0.09, 0, 0.045, "tw_timber")
    if braces:
        h = min(1.2, z1 - z0)
        w.strut(s0 + 0.1, z0 + 0.05, s0 + 1.0, z0 + h - 0.05, 0.15, 0, 0.04, "tw_timber")
        w.strut(s1 - 0.1, z0 + 0.05, s1 - 1.0, z0 + h - 0.05, 0.15, 0, 0.04, "tw_timber")


def quoins(w_a, z0, z1, at_end=True, slot="tw_dressing"):
    """Alternating dressed stones up a wall's corner (at its end s = L, or its start)."""
    z, k = z0, 0
    while z < z1 - 0.1:
        h = min(0.3, z1 - z)
        ln = 0.45 if k % 2 == 0 else 0.25
        if at_end:
            w_a.rect(w_a.L - ln, z, w_a.L + 0.02, z + h - 0.03, 0, 0.03, slot)
        else:
            w_a.rect(-0.02, z, ln, z + h - 0.03, 0, 0.03, slot)
        z += h
        k += 1


def bands(ws, sides, z0, z1, slot, d=0.04):
    """A band (plinth, string course, cornice) round the given walls."""
    for k in sides:
        w = ws[k]
        w.rect(-d, z0, w.L + d, z1, 0, d, slot)


# ------------------------------------------------------------------ roofs

def roof(g, X0, X1, Y0, Y1, ze, pitch, axis="x", ends=("gable", "gable"), over=0.35, og=0.3, slot="tw_slate", ridge="tw_ridge_slate",
         gable_slot=None, thick=0.16, half=0.45, dormers=(), skylights=(), dormer_slot=None, gutter=True, edge_slot=None, rng=None, edge_col=0.7):
    """A pitched roof over the walls X0..X1, Y0..Y1 (eaves at ze), its ridge along `axis`. Ends: gable, hip, half (a
    half-hip), flush (a party wall: no overhang). Dormers: (along, side, width) with side -1 towards -Y of the ridge's
    frame (the front, +X, when the ridge runs along Y). Skylights: (along, side, fraction up the slope). Returns z(x, y)."""
    rng = rng or np.random.default_rng(3)
    if axis == "x":
        cx0, cx1, cy0, cy1 = X0, X1, Y0, Y1
        xf = lambda p: np.array([p[0], p[1], p[2]])
        inv = lambda x, y: (x, y)
    else:                                  # build with the ridge along X, then turn +90 degrees: world = (-cy, cx)
        cx0, cx1, cy0, cy1 = Y0, Y1, -X1, -X0
        xf = lambda p: np.array([-p[1], p[0], p[2]])
        inv = lambda x, y: (y, -x)
    r = C.Geo()
    k = math.tan(math.radians(pitch))
    hw = (cy1 - cy0) / 2
    yc = (cy0 + cy1) / 2
    zr = ze + k * hw
    ya, yb, zo = cy0 - over, cy1 + over, ze - k * over

    def end_geo(kind, x_wall, sgn):
        """-> (x of the roof's edge, ridge inset from it)"""
        if kind == "hip":
            return x_wall - sgn * over, hw + over
        if kind == "half":
            return x_wall - sgn * og, (hw + over) * half
        if kind == "flush":
            return x_wall, 0.0
        return x_wall - sgn * og, 0.0
    xa, e0 = end_geo(ends[0], cx0, 1)
    xb, e1 = end_geo(ends[1], cx1, -1)
    hip0, hip1 = (xa, yc - e0, zr - k * e0), (xb, yc - e1, zr - k * e1)
    t1 = tone(rng, 0.04)
    t2 = tone(rng, 0.04)
    # the two long slopes
    lo = [(xa, ya, zo), (xb, ya, zo), (xb, yc - e1, zr - k * e1), (xb - e1, yc, zr), (xa + e0, yc, zr), (xa, yc - e0, zr - k * e0)]
    hi = [(xb, yb, zo), (xa, yb, zo), (xa, yc + e0, zr - k * e0), (xa + e0, yc, zr), (xb - e1, yc, zr), (xb, yc + e1, zr - k * e1)]
    faces = [(lo, t1), (hi, t2)]
    if e0 > 0:
        faces.append(([(xa, yc + e0, zr - k * e0), (xa, yc - e0, zr - k * e0), (xa + e0, yc, zr)], tone(rng, 0.04)))
    if e1 > 0:
        faces.append(([(xb, yc - e1, zr - k * e1), (xb, yc + e1, zr - k * e1), (xb - e1, yc, zr)], tone(rng, 0.04)))
    edges = {}
    for pts, col in faces:
        pts = dedupe(pts)
        roof_face(r, pts, slot, col, rng)
        for i in range(len(pts)):
            a, b = tuple(np.round(pts[i], 4)), tuple(np.round(pts[(i + 1) % len(pts)], 4))
            key = (min(a, b), max(a, b))
            edges.setdefault(key, []).append((np.array(a), np.array(b)))
    # free edges get the roof's thickness; eaves get a gutter
    es = edge_slot or slot
    for key, lst in edges.items():
        if len(lst) != 1:
            continue
        a, b = lst[0]
        mid = (a + b) / 2
        out = np.array([mid[0] - (xa + xb) / 2, mid[1] - yc, 0.0])
        if abs(a[2] - zo) < 1e-3 and abs(b[2] - zo) < 1e-3 and abs(a[1] - b[1]) < 1e-3:
            out = np.array([0, np.sign(mid[1] - yc), 0.0])
            if gutter:
                gy = a[1] + np.sign(mid[1] - yc) * 0.07
                cyl(r, (a[0], gy, zo - thick - 0.02), (b[0], gy, zo - thick - 0.02), 0.065, "tw_iron", n=6)
        elif abs(a[0] - b[0]) < 1e-3:
            out = np.array([np.sign(mid[0] - (xa + xb) / 2), 0, 0.0])
        q = [a, b, b - UP * thick, a - UP * thick]
        opoly(r, q, es, out, col=(edge_col,) * 3)
    # gable walls (and the gable end of a half-hip) on the wall lines
    gs = gable_slot
    for kind, x, e, sgn in ((ends[0], cx0, e0, -1), (ends[1], cx1, e1, 1)):
        if kind in ("gable", "flush", "half") and gs:
            zc = zr - k * max(e - (og if kind != "flush" else 0.0), 0.0) if kind == "half" else zr
            wc = (zc - ze) / k
            opoly(r, [(x, cy0, ze), (x, cy1, ze), (x, yc + hw - wc, zc), (x, yc - hw + wc, zc)], gs, np.array([sgn, 0, 0.0]))
    # ridge and hips
    if slot == "tw_thatch":
        thatch_ridge(r, xa + e0, xb - e1, yc, zr, k, e0 > 0, e1 > 0)
    else:
        cyl(r, (xa + e0 - (0.05 if e0 == 0 else 0), yc, zr + 0.04), (xb - e1 + (0.05 if e1 == 0 else 0), yc, zr + 0.04), 0.1, ridge, n=6)
        for (hx, e, sgn) in ((xa, e0, 1), (xb, e1, -1)):
            if e > 0:
                for sy in (-1, 1):
                    cyl(r, (hx + sgn * e, yc, zr + 0.04), (hx, yc + sy * e, zr - k * e + 0.04), 0.085, ridge, n=6)
    # dormers
    for (along, side, wd) in dormers:
        dormer(r, along, side, wd, cy0 if side < 0 else cy1, ze, k, yc, dormer_slot or gable_slot or "tw_render", slot)
    for (along, side, frac) in skylights:
        y_mid = (cy0 + (yc - cy0) * frac) if side < 0 else (cy1 - (cy1 - yc) * frac)
        zz = lambda y: zr - k * abs(y - yc)
        for (a, d, sl, off) in ((0.48, 0.6, "tw_lead", 0.03), (0.38, 0.48, "tw_glass", 0.05)):
            pts = [(along - a, y_mid - d, zz(y_mid - d) + off), (along + a, y_mid - d, zz(y_mid - d) + off),
                   (along + a, y_mid + d, zz(y_mid + d) + off), (along - a, y_mid + d, zz(y_mid + d) + off)]
            opoly(r, pts, sl, UP)
    g.extend(r, xf)

    def zat(x, y):
        cx, cy = inv(x, y)
        z = zr - k * abs(cy - yc)
        if e0 > 0:
            z = min(z, zr - k * (xa + e0 - cx))
        if e1 > 0:
            z = min(z, zr - k * (cx - (xb - e1)))
        return z
    zat.ridge = zr
    return zat


def thatch_ridge(r, x0, x1, yc, zr, k, hip0, hip1):
    """A block-cut thatch ridge: a raised roll along the ridge with a scalloped lower edge on both slopes."""
    w = 0.7
    ze = zr - k * w + 0.12
    sec = [(yc - w, ze - 0.06), (yc - w * 0.55, zr - k * w * 0.55 + 0.2), (yc, zr + 0.2), (yc + w * 0.55, zr - k * w * 0.55 + 0.2), (yc + w, ze - 0.06)]
    xs = [x0 - (0.0 if hip0 else 0.1), x1 + (0.0 if hip1 else 0.1)]
    for i in range(len(sec) - 1):
        (y0, z0), (y1, z1) = sec[i], sec[i + 1]
        opoly(r, [(xs[0], y0, z0), (xs[1], y0, z0), (xs[1], y1, z1), (xs[0], y1, z1)], "tw_thatch_ridge", UP)
    for x in xs:
        opoly(r, [(x, y, z) for y, z in sec], "tw_thatch_ridge", np.array([np.sign(x - (x0 + x1) / 2) or 1, 0, 0.0]))
    # the scallops: small points hanging below the roll on each side
    n = max(2, int((xs[1] - xs[0]) / 0.55))
    for s in (-1, 1):
        for i in range(n):
            a = xs[0] + (xs[1] - xs[0]) * i / n
            b = xs[0] + (xs[1] - xs[0]) * (i + 1) / n
            yt = yc + s * w
            yp = yc + s * (w + 0.32)
            opoly(r, [(a, yt, zr - k * w + 0.07), (b, yt, zr - k * w + 0.07), ((a + b) / 2, yp, zr - k * (w + 0.32) + 0.07)], "tw_thatch_ridge", UP,
                  col=(0.92, 0.92, 0.92))


def dormer(r, along, side, wd, y_wall, ze, k, yc, wall_slot, roof_slot):
    """A gabled dormer on a slope (in the roof's frame, ridge along X): its front set back 0.45 m from the wall line."""
    s = side
    yf = y_wall - s * 0.45
    zb = ze + k * abs(yf - y_wall)
    kd = 1.0
    hw = wd / 2
    zr_main = ze + k * abs(yc - y_wall)
    zt = min(zb + 1.35, zr_main - hw * kd - 0.45)        # the dormer's ridge stays well under the main ridge
    zrd = zt + hw * kd
    y_back = lambda z: y_wall - s * (z - ze) / k        # where the main roof reaches height z
    # front wall and gable
    W = Wall(r, (along + s * hw, yf), (0, s), wd)
    W.face(0, zb - 0.25, wd, zt, wall_slot)
    W.slab([(0, zt), (wd, zt), (hw, zrd)], 0, 0, wall_slot, sides=False)
    window(W, hw, zb + 0.12, wd - 0.42, max(0.55, min(1.0, zt - zb - 0.32)), panes=(2, 2), head=None, sill=True)
    # cheeks
    for sx in (-1, 1):
        x = along + sx * hw
        opoly(r, [(x, yf, zb - 0.25), (x, yf, zt), (x, y_back(zt), zt), (x, y_back(zb - 0.25), zb - 0.25)], wall_slot, np.array([sx, 0, 0.0]))
    # roof: two planes from the front (0.25 m overhang) back into the main roof
    o = 0.14
    yfo = yf + s * 0.25
    zeo = zt - o * kd
    for sx in (-1, 1):
        xe = along + sx * (hw + o)
        rpoly(r, [(xe, yfo, zeo), (along, yfo, zrd), (along, y_back(zrd), zrd), (xe, y_back(zeo), zeo)], roof_slot)
        opoly(r, [(xe, yfo, zeo), (along, yfo, zrd), (along, yfo, zrd - 0.12), (xe, yfo, zeo - 0.12)], "tw_trim", np.array([0, s, 0.0]))
    rs = {"tw_rooftile": "tw_ridge", "tw_thatch": "tw_thatch_ridge"}.get(roof_slot, "tw_ridge_slate")
    cyl(r, (along, yfo, zrd + 0.03), (along, y_back(zrd), zrd + 0.03), 0.07 if roof_slot != "tw_thatch" else 0.16, rs, n=6)


def lean_to(g, x0, x1, y0, y1, z_lo, z_hi, slope_to, slot="tw_slate", over=0.25, thick=0.12):
    """A single-slope roof over x0..x1, y0..y1 falling towards slope_to ('+x', '-x', '+y', '-y')."""
    xa, xb, ya, yb = x0 - over, x1 + over, y0 - over, y1 + over
    if slope_to in ("+x", "-x"):
        lo_x = xb if slope_to == "+x" else xa
        kk = (z_hi - z_lo) / (x1 - x0)
        zf = lambda x, y: z_hi - kk * abs(x - (xa if slope_to == "+x" else xb)) + kk * over * 0
    else:
        kk = (z_hi - z_lo) / (y1 - y0)
        zf = lambda x, y: z_hi - kk * abs(y - (ya if slope_to == "+y" else yb))
    pts = [(xa, ya), (xb, ya), (xb, yb), (xa, yb)]
    top = [(x, y, zf(x, y)) for x, y in pts]
    rpoly(g, top, slot)
    for i in range(4):
        a, b = np.array(top[i]), np.array(top[(i + 1) % 4])
        mid = (a + b) / 2
        out = np.array([mid[0] - (xa + xb) / 2, mid[1] - (ya + yb) / 2, 0.0])
        opoly(g, [a, b, b - UP * thick, a - UP * thick], slot, out, col=(0.7, 0.7, 0.7))
    return zf


CHIMNEYS = []          # pot tops of the model being built (for the game's chimney smoke), reset by export_all


def chimney(g, x, y, z0, z1, w=0.75, d=0.55, slot="tw_brick", pots=2, rng=None, pot_axis="x"):
    """A stack from inside the roof up to z1 with an oversailing cap and terracotta pots."""
    box(g, x - w / 2, y - d / 2, z0, x + w / 2, y + d / 2, z1, slot)
    box(g, x - w / 2 - 0.06, y - d / 2 - 0.06, z1 - 0.32, x + w / 2 + 0.06, y + d / 2 + 0.06, z1 - 0.22, slot, col=(0.85, 0.85, 0.85))
    box(g, x - w / 2 - 0.05, y - d / 2 - 0.05, z1 - 0.02, x + w / 2 + 0.05, y + d / 2 + 0.05, z1 + 0.08, "tw_dressing")
    rng = rng or np.random.default_rng(int(abs(x * 31 + y * 17)))
    for i in range(pots):
        f = (i + 0.5) / pots - 0.5
        px, py = (x + f * (w - 0.1), y) if pot_axis == "x" else (x, y + f * (w - 0.1))
        h = float(rng.uniform(0.38, 0.6))
        z = z1 + 0.08
        CHIMNEYS.append([round(px, 3), round(py, 3), round(z + h, 3)])
        g.lathe([(0.12, z), (0.1, z + h * 0.7), (0.125, z + h * 0.82), (0.11, z + h), (0.07, z + h)], "tw_pot", axis="z", center=(px, py, 0), n=8,
                cap0=False, cap1=True, col=tone(rng, 0.08))


# ------------------------------------------------------------------ gardens and grounds

def ground_slab(g, x0, y0, x1, y1, z, slot, col=(1, 1, 1), depth=0.12):
    box(g, x0, y0, z - depth, x1, y1, z, slot, col=col)


def hedge(g, p0, p1, h=1.15, w=0.75, rng=None, slot="tw_hedge"):
    """A clipped hedge along p0 -> p1 in short lengths of slightly different height and tone."""
    rng = rng or np.random.default_rng(5)
    p0, p1 = P3(p0), P3(p1)
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    ax = d / ln
    side = np.cross(UP, ax)
    n = max(1, int(round(ln / 1.4)))
    for i in range(n):
        a, b = p0 + ax * ln * i / n, p0 + ax * ln * (i + 1) / n
        hh = h * float(rng.uniform(0.93, 1.07))
        col = hue(rng, 0.07)
        sec = [(-w / 2, 0.0), (w / 2, 0.0), (w / 2 * 1.02, hh * 0.78), (w * 0.34, hh), (-w * 0.34, hh), (-w / 2 * 1.02, hh * 0.78)]
        ring_a = [a + side * y + UP * z for y, z in sec]
        ring_b = [b + side * y + UP * z for y, z in sec]
        for k in range(len(sec)):
            k2 = (k + 1) % len(sec)
            if k == 0:
                continue                # the bottom
            opoly(g, [ring_a[k], ring_a[k2], ring_b[k2], ring_b[k]], slot, np.cross(ax, UP) * 0 + (ring_a[k] + ring_a[k2]) / 2 - a, col=col)
        if i == 0:
            opoly(g, ring_a, slot, -ax, col=col)
        if i == n - 1:
            opoly(g, ring_b, slot, ax, col=col)


def paling(g, p0, p1, h=0.95, gaps=(), slot="tw_fence", step=0.2):
    """A picket fence with posts and two rails; gaps: (from, to) in metres along the line (gates)."""
    p0, p1 = P3(p0), P3(p1)
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    ax = d / ln
    yaw = math.atan2(ax[1], ax[0])
    in_gap = lambda t: any(a <= t <= b for a, b in gaps)
    t = 0.0
    while t <= ln + 1e-6:
        if not in_gap(t):
            c = p0 + ax * t
            g.box((c[0], c[1], h * 0.55), (0.11, 0.11, h * 1.1), slot, yaw=yaw, bottom=False)
        t += 2.0
    segs = []
    a = 0.0
    for (ga, gb) in sorted(gaps) + [(ln, ln)]:
        if ga > a:
            segs.append((a, ga))
        a = gb
    for (a, b) in segs:
        for z in (0.3, h - 0.2):
            bar(g, p0 + ax * a + UP * z, p0 + ax * b + UP * z, 0.035, 0.07, slot)
        n = int((b - a) / step)
        for i in range(n):
            c = p0 + ax * (a + (i + 0.5) * (b - a) / n)
            g.box((c[0], c[1], h * 0.47), (0.055, 0.02, h * 0.94), slot, yaw=yaw, bottom=False)


def rail_fence(g, p0, p1, h=1.1, slot="tw_wood", gaps=()):
    """A post-and-rail field fence."""
    p0, p1 = P3(p0), P3(p1)
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    ax = d / ln
    in_gap = lambda t: any(a <= t <= b for a, b in gaps)
    n = max(1, int(round(ln / 2.4)))
    for i in range(n + 1):
        t = ln * i / n
        if in_gap(t):
            continue
        c = p0 + ax * t
        g.box((c[0], c[1], h * 0.5), (0.13, 0.13, h), slot, yaw=math.atan2(ax[1], ax[0]), bottom=False)
        if i < n and not in_gap(t + ln / n / 2):
            for z in (0.45, h - 0.15):
                bar(g, c + UP * z, p0 + ax * ln * (i + 1) / n + UP * z, 0.05, 0.1, slot)


def low_wall(g, p0, p1, h=0.75, t=0.4, slot="tw_stone", coping="tw_dressing", gaps=()):
    p0, p1 = P3(p0), P3(p1)
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    ax = d / ln
    segs, a = [], 0.0
    for (ga, gb) in sorted(gaps) + [(ln, ln)]:
        if ga > a:
            segs.append((a, ga))
        a = gb
    for (a, b) in segs:
        bar(g, p0 + ax * a + UP * (h / 2 - 0.05), p0 + ax * b + UP * (h / 2 - 0.05), t, h + 0.1, slot)
        if coping:
            bar(g, p0 + ax * a + UP * (h + 0.04), p0 + ax * b + UP * (h + 0.04), t + 0.08, 0.1, coping)


def railings(g, p0, p1, h=1.0, gaps=()):
    """Iron railings on a dwarf wall."""
    low_wall(g, p0, p1, h=0.4, t=0.3, slot="tw_brick", coping="tw_dressing", gaps=gaps)
    p0, p1 = P3(p0), P3(p1)
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    ax = d / ln
    segs, a = [], 0.0
    for (ga, gb) in sorted(gaps) + [(ln, ln)]:
        if ga > a:
            segs.append((a, ga))
        a = gb
    for (a, b) in segs:
        bar(g, p0 + ax * a + UP * (h - 0.05), p0 + ax * b + UP * (h - 0.05), 0.04, 0.04, "tw_iron")
        n = int((b - a) / 0.16)
        for i in range(n):
            c = p0 + ax * (a + (i + 0.5) * (b - a) / n)
            box(g, c[0] - 0.015, c[1] - 0.015, 0.45, c[0] + 0.015, c[1] + 0.015, h + 0.06, "tw_iron")


def fruit_tree(g, x, y, s=1.0, rng=None, blossom=False, apples=True):
    rng = rng or np.random.default_rng(int(abs(x * 13 + y * 7)) + 1)
    h = 1.5 * s
    cyl(g, (x, y, 0), (x, y, h), 0.11 * s, "tw_bark", n=6, r1=0.08 * s)
    top = np.array([x, y, h])
    for a in (0.3, 2.4, 4.4):
        tip = top + np.array([math.cos(a) * 0.8 * s, math.sin(a) * 0.8 * s, 0.7 * s])
        cyl(g, top, tip, 0.06 * s, "tw_bark", n=5, r1=0.03 * s)
    cen = np.array([x, y, h + 1.0 * s])
    lumps = [(0, 0, 0.25, 1.05)] + [(math.cos(a) * 0.75, math.sin(a) * 0.75, float(rng.uniform(-0.2, 0.15)), 0.78) for a in np.linspace(0, 2 * math.pi, 6)[:-1] + rng.uniform(0, 1)]
    for lx, ly, lz, lr in lumps:
        ico(g, cen + np.array([lx, ly, lz]) * s, lr * s, "tw_leaf", col=hue(rng, 0.08), squash=0.8, rng=rng, jitter=0.12)
    dots = "tw_blossom" if blossom else ("tw_apple" if apples else None)
    if dots:
        for i in range(14 if blossom else 9):
            a = float(rng.uniform(0, 2 * math.pi))
            el = float(rng.uniform(-0.1, 0.9))
            rr = 1.05 * s
            p = cen + np.array([math.cos(a) * math.cos(el) * rr, math.sin(a) * math.cos(el) * rr, math.sin(el) * rr * 0.8 + 0.1 * s])
            octa(g, p, 0.13 if blossom else 0.09, dots, h=0.11 if blossom else 0.09)


def shrub(g, x, y, r, rng, slot="tw_hedge", flowers=None):
    ico(g, (x, y, r * 0.55), r, slot, col=hue(rng, 0.08), squash=0.75, rng=rng, jitter=0.15)
    if flowers:
        for i in range(5):
            a = float(rng.uniform(0, 2 * math.pi))
            octa(g, (x + math.cos(a) * r * 0.75, y + math.sin(a) * r * 0.75, r * 0.85), 0.08, flowers, h=0.07)


def veg_bed(g, x0, y0, x1, y1, rng, along="y"):
    """A dug bed with rows of vegetables (cabbages, beans on canes, leeks, lettuces)."""
    ground_slab(g, x0, y0, x1, y1, 0.07, "tw_soil", col=tone(rng, 0.05))
    kinds = ["cab", "bean", "low", "cab", "leek", "low"]
    nrow = max(2, int(((x1 - x0) if along == "y" else (y1 - y0)) / 0.55))
    for i in range(nrow):
        kind = kinds[(i + int(rng.integers(0, 6))) % len(kinds)]
        L = (y1 - y0) if along == "y" else (x1 - x0)
        n = max(2, int(L / (0.45 if kind != "bean" else 0.6)))
        for j in range(n):
            a = (i + 0.5) / nrow
            b = (j + 0.5) / n
            px, py = (x0 + (x1 - x0) * a, y0 + (y1 - y0) * b) if along == "y" else (x0 + (x1 - x0) * b, y0 + (y1 - y0) * a)
            if kind == "cab":
                octa(g, (px, py, 0.12), 0.19, "tw_veg_blue", col=hue(rng, 0.06), h=0.12)
            elif kind == "low":
                octa(g, (px, py, 0.1), 0.15, "tw_veg", col=hue(rng, 0.08), h=0.08)
            elif kind == "leek":
                octa(g, (px, py, 0.2), 0.07, "tw_veg_blue", h=0.22)
            else:
                box(g, px - 0.02, py - 0.02, 0.07, px + 0.02, py + 0.02, 1.6, "tw_wood")
                ico(g, (px, py, 1.0), 0.2, "tw_veg", col=hue(rng, 0.08), squash=2.6, rng=rng, jitter=0.1)


def washing(g, p0, p1, rng):
    p0, p1 = P3(p0), P3(p1)
    for p in (p0, p1):
        box(g, p[0] - 0.05, p[1] - 0.05, 0, p[0] + 0.05, p[1] + 0.05, 2.0, "tw_wood")
    bar(g, p0 + UP * 1.92, p1 + UP * 1.92, 0.015, 0.015, "tw_iron")
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    ax = d / ln
    yaw = math.atan2(ax[1], ax[0])
    t = 0.35
    slots = ["tw_cloth", "tw_cloth_b", "tw_cloth", "tw_cloth_r", "tw_cloth"]
    i = 0
    while t < ln - 0.5:
        wd = float(rng.uniform(0.4, 0.75))
        hh = float(rng.uniform(0.35, 0.7))
        c = p0 + ax * (t + wd / 2)
        g.box((c[0], c[1], 1.9 - hh / 2), (wd, 0.02, hh), slots[i % len(slots)], yaw=yaw, bottom=True)
        t += wd + float(rng.uniform(0.15, 0.4))
        i += 1


def shed(g, x0, y0, x1, y1, h, door_side="+x", wall="tw_board", roof_slot="tw_lead", slope_to="-x"):
    ws = walls(g, x0, x1, y0, y1, 0, h, wall)
    w = ws[door_side]
    w.rect(w.L / 2 - 0.4, 0, w.L / 2 + 0.4, 1.85, 0, 0.04, "tw_door")
    lean_to(g, x0, x1, y0, y1, h, h + 0.5, slope_to, roof_slot, over=0.2, thick=0.08)
    # fill the sides under the slope
    if slope_to in ("-x", "+x"):
        for yy, sg in ((y0, -1), (y1, 1)):
            hi_x = x1 if slope_to == "-x" else x0
            lo_x = x0 if slope_to == "-x" else x1
            opoly(g, [(lo_x, yy, h), (hi_x, yy, h), (hi_x, yy, h + 0.5 * (1 - 0.2 / max(x1 - x0, 0.5)))], wall, np.array([0, sg, 0.0]))


def well(g, x, y):
    g.lathe([(0.75, 0.0), (0.75, 0.75), (0.62, 0.75), (0.62, 0.1)], "tw_stone", axis="z", center=(x, y, 0), n=12, cap0=False, cap1=False, smooth=False)
    g.lathe([(0.62, 0.55), (0.0, 0.55)], "tw_water", axis="z", center=(x, y, 0), n=12, cap0=False, cap1=False)
    for s in (-1, 1):
        box(g, x - 0.06, y + s * 0.68 - 0.06, 0.0, x + 0.06, y + s * 0.68 + 0.06, 1.9, "tw_wood")
    cyl(g, (x, y - 0.7, 1.35), (x, y + 0.7, 1.35), 0.07, "tw_wood", n=6)
    for s in (-1, 1):
        opoly(g, [(x + s * 0.9, y - 0.95, 1.7), (x + s * 0.9, y + 0.95, 1.7), (x, y + 0.95, 2.35), (x, y - 0.95, 2.35)], "tw_rooftile", UP)
    cyl(g, (x, y, 0.85), (x, y, 1.05), 0.14, "tw_wood", n=8, r1=0.16)


def barrel(g, x, y, h=0.9, r=0.3, slot="tw_wood"):
    g.lathe([(r * 0.85, 0.0), (r, h * 0.5), (r * 0.85, h)], slot, axis="z", center=(x, y, 0), n=10, cap0=False, cap1=True)
    for z in (0.12, h - 0.12):
        g.lathe([(r * 0.9 + 0.012, z - 0.03), (r * 0.9 + 0.012, z + 0.03)], "tw_iron", axis="z", center=(x, y, 0), n=10, cap0=False, cap1=False)


def bench(g, x, y, yaw, ln=1.6):
    c, s = math.cos(yaw), math.sin(yaw)
    P = lambda a, b, z: (x + a * c - b * s, y + a * s + b * c, z)
    bar(g, P(-ln / 2, 0, 0.45), P(ln / 2, 0, 0.45), 0.4, 0.05, "tw_wood")
    bar(g, P(-ln / 2, 0.2, 0.75), P(ln / 2, 0.2, 0.75), 0.04, 0.3, "tw_wood")
    for a in (-ln / 2 + 0.1, ln / 2 - 0.1):
        bar(g, P(a, 0, 0.0), P(a, 0, 0.45), 0.4, 0.05, "tw_iron")


def woodpile(g, x, y, yaw, rng, ln=1.6):
    c, s = math.cos(yaw), math.sin(yaw)
    for row in range(3):
        for i in range(int(ln / 0.22) - row):
            a = -ln / 2 + 0.11 + i * 0.22 + row * 0.11
            p = np.array([x + a * c, y + a * s, 0.1 + row * 0.18])
            q = p + np.array([-s, c, 0]) * 0.45
            cyl(g, p - np.array([-s, c, 0]) * 0.45, q, 0.09, "tw_wood", n=5, col=tone(rng, 0.12))


def flower_border(g, x0, y0, x1, y1, rng, colours=("tw_flower_r", "tw_flower_y", "tw_flower_p", "tw_flower_w")):
    ground_slab(g, x0, y0, x1, y1, 0.06, "tw_soil")
    n = max(2, int(max(x1 - x0, y1 - y0) / 0.45))
    for i in range(n):
        t = (i + 0.5) / n
        px = x0 + (x1 - x0) * (t if x1 - x0 > y1 - y0 else 0.5)
        py = y0 + (y1 - y0) * (t if y1 - y0 >= x1 - x0 else 0.5)
        shrub(g, px, py, 0.24, rng, slot="tw_veg", flowers=colours[i % len(colours)])


def tub_tree(g, x, y, rng):
    box(g, x - 0.35, y - 0.35, 0, x + 0.35, y + 0.35, 0.6, "tw_wood")
    cyl(g, (x, y, 0.5), (x, y, 1.6), 0.05, "tw_bark", n=5)
    ico(g, (x, y, 2.05), 0.65, "tw_leaf", col=hue(rng, 0.06), squash=1.0, rng=rng, jitter=0.12, sub=1)


def path(g, x0, y0, x1, y1, slot="tw_path"):
    ground_slab(g, x0, y0, x1, y1, 0.035, slot)


# ------------------------------------------------------------------ the houses

def cottage_a():
    """A thatched cottage: a low rendered house with a half-hipped roof of thick thatch, two dormers, a central door
    under a little thatched hood, a brick stack; a front garden with a picket fence and a flower border, vegetables, a
    fruit tree and washing at the back."""
    g = C.Geo()
    rng = np.random.default_rng(101)
    x0, x1, y0, y1, ze = 1.2, FRONT, -4.1, 4.1, 2.75
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_render")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.42, "tw_brick_dark", d=0.03)
    f = ws["+x"]
    door(f, f.L / 2, dw=0.95, dh=2.0, fan=False, hood="flat")
    for s in (1.7, f.L - 1.7):
        window(f, s, 0.85, 1.2, 1.1, panes=(3, 2), head=None, flowers=("tw_flower_r", "tw_flower_w"), rng=rng)
    b = ws["-x"]
    window(b, 2.2, 0.9, 0.9, 1.0, panes=(2, 2), head=None)
    b.rect(5.6, 0, 6.5, 1.95, 0, 0.03, "tw_door")
    for side in ("+y", "-y"):
        window(ws[side], ws[side].L / 2, 0.9, 0.8, 0.9, panes=(2, 2), head=None)
    z = roof(g, x0, x1, y0, y1, ze, 52, axis="y", ends=("half", "hip"), over=0.5, og=0.45, half=0.5, slot="tw_thatch", thick=0.38,
             gable_slot="tw_render", dormers=[(-1.95, -1, 1.25), (1.95, -1, 1.25)], dormer_slot="tw_render", gutter=False, rng=rng)
    chimney(g, 3.0, 2.7, 3.5, z.ridge + 0.9, w=0.6, d=0.8, pots=2, pot_axis="y")
    chimney(g, 2.0, -3.2, 3.2, z.ridge + 0.4, w=0.6, d=0.7, pots=1)
    # garden
    path(g, x1 + 0.3, -0.6, 7.95, 0.6, "tw_flags")
    paling(g, (7.6, -7.6), (7.6, 7.6), gaps=((6.9, 8.3),))
    hedge(g, (-7.5, -7.6), (7.2, -7.6), rng=rng)
    hedge(g, (-7.5, 7.6), (7.2, 7.6), rng=rng)
    hedge(g, (-7.6, -7.2), (-7.6, 7.2), rng=rng, h=1.3)
    flower_border(g, x1 + 0.25, -3.9, x1 + 0.85, -0.9, rng)
    flower_border(g, x1 + 0.25, 0.9, x1 + 0.85, 3.9, rng)
    shrub(g, 6.6, -5.6, 0.55, rng, flowers="tw_flower_p")
    shrub(g, 6.6, 5.4, 0.5, rng, flowers="tw_flower_w")
    veg_bed(g, -6.6, -6.6, -2.8, -1.6, rng)
    path(g, -2.6, -6.6, -2.0, 4.4)
    fruit_tree(g, -5.4, 4.0, 1.0, rng, blossom=False)
    fruit_tree(g, 4.9, 6.2, 0.8, rng, blossom=True)
    washing(g, (-1.0, 1.8), (-1.0, 6.6), rng)
    woodpile(g, 0.3, -5.4, 0.0, rng)
    return g


def cottage_b():
    """A brick cottage under a clay tile roof: gable stacks, two dormers, a gabled porch, a lean-to scullery; a
    picket fence, a path, flowers, vegetable beds, a shed and a fruit tree."""
    g = C.Geo()
    rng = np.random.default_rng(102)
    x0, x1, y0, y1, ze = 1.0, FRONT, -4.4, 4.4, 3.2
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_brick")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.35, "tw_brick_dark", d=0.03)
    bands(ws, ("+x",), ze - 0.25, ze - 0.12, "tw_brick_dark", d=0.04)
    f = ws["+x"]
    door(f, f.L / 2 + 0.3, dw=0.95, dh=2.05, fan=False, hood="gable")
    for s in (1.7, f.L - 1.5):
        window(f, s, 0.85, 1.15, 1.25, panes=(2, 2), head="arch", flowers=("tw_flower_r", "tw_flower_y"), rng=rng)
    for side in ("+y", "-y"):
        window(ws[side], ws[side].L / 2, 0.9, 0.85, 1.1, panes=(2, 2), head="arch")
    window(ws["-x"], 2.0, 0.9, 1.0, 1.1, panes=(2, 2), head="arch")
    z = roof(g, x0, x1, y0, y1, ze, 47, axis="y", ends=("gable", "gable"), over=0.3, og=0.25, slot="tw_rooftile", ridge="tw_ridge",
             gable_slot="tw_brick", dormers=[(-1.9, -1, 1.3), (1.9, -1, 1.3)], dormer_slot="tw_render", rng=rng, edge_slot="tw_board", edge_col=1.0)
    for yy in (y0 + 0.4, y1 - 0.4):
        chimney(g, (x0 + x1) / 2, yy, ze + 1.0, z.ridge + 0.85, w=0.9, d=0.55, pots=2)
    # lean-to scullery on the +Y side
    sx0, sx1, sy0, sy1 = 1.4, 4.2, y1, y1 + 2.0
    s_ws = walls(g, sx0, sx1, sy0, sy1, 0, 2.2, "tw_brick", skip=("-y",))
    window(s_ws["+x"], 1.0, 0.9, 0.7, 0.8, panes=(2, 2), head=None)
    lean_to(g, sx0, sx1, sy0, sy1, 2.2, 3.0, "+y", "tw_rooftile", over=0.2)
    opoly(g, [(sx1, sy0, 2.2), (sx1, sy1, 2.2), (sx1, sy0, 3.0)], "tw_brick", V(1, 0, 0))
    opoly(g, [(sx0, sy0, 2.2), (sx0, sy1, 2.2), (sx0, sy0, 3.0)], "tw_brick", V(-1, 0, 0))
    # garden
    path(g, x1 + 0.4, -0.25, 7.95, 1.05, "tw_path")
    paling(g, (7.6, -7.6), (7.6, 7.6), gaps=((7.2, 8.6),))
    paling(g, (-7.6, -7.6), (7.4, -7.6))
    hedge(g, (-7.6, 7.6), (7.3, 7.6), rng=rng)
    hedge(g, (-7.6, -7.2), (-7.6, 7.2), rng=rng)
    flower_border(g, x1 + 0.3, -4.2, x1 + 0.9, -0.6, rng)
    flower_border(g, 7.0, -7.0, 7.4, -1.0, rng)
    veg_bed(g, -6.8, 1.0, -2.4, 6.8, rng, along="x")
    veg_bed(g, -6.8, -6.8, -3.4, -2.0, rng)
    path(g, -2.1, -7.0, -1.5, 7.0)
    shed(g, -1.0, -7.2, 0.8, -5.6, 2.0, door_side="+x", slope_to="-x")
    fruit_tree(g, 4.5, -6.0, 0.9, rng, blossom=True)
    fruit_tree(g, -4.8, -0.4, 1.05, rng)
    barrel(g, 4.6, 6.9, 0.8, 0.28)
    return g


def cottage_c():
    """A stone cottage under slate: an L of a main range and a cross wing with its gable to the road, a skylight, a
    porch, a stone garden wall, a well, beds and a fruit tree."""
    g = C.Geo()
    rng = np.random.default_rng(103)
    ze = 2.95
    # main range along Y
    x0, x1, y0, y1 = 1.0, 4.9, -5.2, 1.6
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_stone")
    f = ws["+x"]
    door(f, 3.4, dw=0.95, dh=2.0, fan=False, hood="flat")
    window(f, 1.4, 0.85, 1.0, 1.15, panes=(2, 2), head="lintel")
    window(f, 5.4, 0.85, 1.0, 1.15, panes=(2, 2), head="lintel", flowers=("tw_flower_p", "tw_flower_w"), rng=rng)
    window(ws["-x"], 2.5, 0.9, 0.9, 1.0, head="lintel")
    window(ws["-y"], ws["-y"].L / 2, 0.9, 0.8, 1.0, head="lintel")
    quoins(ws["+x"], 0, ze, at_end=False)
    quoins(ws["-y"], 0, ze, at_end=True)
    z1 = roof(g, x0, x1, y0, y1, ze, 42, axis="y", ends=("gable", "flush"), over=0.3, og=0.25, slot="tw_slate", gable_slot="tw_stone",
              skylights=[(-2.4, -1, 0.45)], rng=rng)
    chimney(g, 2.95, y0 + 0.35, ze + 0.8, z1.ridge + 0.8, w=0.7, d=0.6, slot="tw_stone", pots=2)
    # cross wing, gable to the road
    wx0, wx1, wy0, wy1 = -1.6, FRONT + 0.4, 1.6, 5.2
    ws2 = walls(g, wx0, wx1, wy0, wy1, 0, ze + 0.5, "tw_stone")
    f2 = ws2["+x"]
    window(f2, f2.L / 2, 0.85, 1.25, 1.35, panes=(3, 2), head="lintel", flowers=("tw_flower_r", "tw_flower_y"), rng=rng)
    window(f2, f2.L / 2, ze + 0.9, 0.8, 0.9, panes=(2, 2), head="lintel")
    window(ws2["+y"], 2.0, 0.9, 0.9, 1.0, head="lintel")
    window(ws2["+y"], 5.2, 0.9, 0.9, 1.0, head="lintel")
    quoins(f2, 0, ze + 0.5, at_end=True)
    quoins(f2, 0, ze + 0.5, at_end=False)
    z2 = roof(g, wx0, wx1, wy0, wy1, ze + 0.5, 45, axis="x", ends=("gable", "gable"), over=0.3, og=0.3, slot="tw_slate", gable_slot="tw_stone",
              rng=rng, edge_slot="tw_board", edge_col=1.0)
    chimney(g, wx0 + 0.4, (wy0 + wy1) / 2, ze + 1.0, z2.ridge + 0.8, w=0.6, d=0.85, slot="tw_stone", pots=2, pot_axis="y")
    # garden
    low_wall(g, (7.6, -7.6), (7.6, 7.6), h=0.8, gaps=((7.1, 8.4),))
    low_wall(g, (-7.6, -7.6), (7.4, -7.6), h=0.8)
    hedge(g, (-7.6, 7.6), (7.3, 7.6), rng=rng)
    hedge(g, (-7.6, -7.2), (-7.6, 7.2), rng=rng)
    path(g, x1 + 0.3, -0.85, 7.95, 0.45, "tw_flags")
    well(g, -3.6, -2.2)
    veg_bed(g, -6.8, -6.8, -1.5, -4.4, rng, along="x")
    fruit_tree(g, -5.0, 2.0, 1.0, rng)
    fruit_tree(g, 6.2, -5.0, 0.85, rng, blossom=True)
    shrub(g, 6.5, 6.2, 0.55, rng, flowers="tw_flower_y")
    flower_border(g, 5.3, -5.0, 6.0, -1.5, rng)
    washing(g, (-4.0, 6.6), (0.5, 6.6), rng)
    return g


def cottage_d():
    """(day 2026-11-22, town-look: more variety) A long timber-framed cottage with brick infill under a hipped clay roof
    with a catslide to the back, a big brick stack, a gabled porch; a front hedge with a gate, a brick path, borders, a
    vegetable plot, a well, a fruit tree and a woodpile."""
    g = C.Geo()
    rng = np.random.default_rng(104)
    x0, x1, y0, y1, ze = 0.8, FRONT, -5.0, 4.6, 3.1
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_brick")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.4, "tw_brick_dark", d=0.03)
    for side in ("+x", "-x", "+y", "-y"):
        w = ws[side]
        timber_frame(w, 0.0, w.L, 0.4, ze, posts=[0.1 + 0.62 * i for i in range(int(w.L / 0.62) + 1)], rails=[0.45, 1.55, ze - 0.1],
                     skip=((w.L / 2 - 0.7, w.L / 2 + 0.7), (1.4, 2.8), (w.L - 2.8, w.L - 1.4)) if side == "+x" else ((w.L / 2 - 0.6, w.L / 2 + 0.6),),
                     braces=side != "+x")
    f = ws["+x"]
    door(f, f.L / 2, dw=0.95, dh=2.0, fan=False, hood="gable")
    for s_ in (2.1, f.L - 2.1):
        window(f, s_, 0.9, 1.3, 1.1, panes=(4, 2), head=None, flowers=("tw_flower_r", "tw_flower_p"), rng=rng)
    for side in ("+y", "-y", "-x"):
        window(ws[side], ws[side].L / 2, 0.95, 0.9, 1.0, panes=(2, 2), head=None)
    z = roof(g, x0, x1, y0, y1, ze, 50, axis="y", ends=("hip", "hip"), over=0.4, og=0.35, slot="tw_rooftile", ridge="tw_ridge",
             dormers=[(0.0, -1, 1.2)], dormer_slot="tw_render", rng=rng)
    chimney(g, 2.2, -1.2, ze + 0.6, z.ridge + 1.0, w=1.2, d=0.8, pots=3)
    # a catslide lean-to at the back
    lean_to(g, -1.6, x0, -3.0, 2.6, 2.2, ze + 0.2, "-x", "tw_rooftile", over=0.25)
    walls(g, -1.6, x0, -3.0, 2.6, 0, 2.2, "tw_board", skip=("+x",))
    # garden
    hedge(g, (7.6, -7.4), (7.6, -1.0), rng=rng)
    hedge(g, (7.6, 1.0), (7.6, 7.4), rng=rng)
    path(g, x1 + 0.3, -0.55, 7.95, 0.55, "tw_brick_dark")
    hedge(g, (-7.6, -7.6), (7.2, -7.6), rng=rng, h=1.3)
    paling(g, (-7.4, 7.6), (7.2, 7.6), h=1.0)
    flower_border(g, x1 + 0.3, -4.6, x1 + 0.9, -1.0, rng)
    flower_border(g, x1 + 0.3, 1.0, x1 + 0.9, 4.2, rng)
    veg_bed(g, -6.8, -6.8, -2.4, -3.6, rng, along="x")
    veg_bed(g, -6.8, 3.6, -3.0, 6.8, rng)
    well(g, -4.6, 0.8)
    fruit_tree(g, 6.4, 5.6, 0.9, rng, blossom=True)
    fruit_tree(g, -2.6, 5.8, 1.0, rng)
    woodpile(g, -1.0, -5.6, 0.0, rng, 2.0)
    return g


def villa():
    """(day 2026-11-22, town-look) A detached double-fronted villa: rendered, two storeys under a hipped slate roof with
    stacks at both ends, a portico, two canted bays, a front garden with a dwarf wall and railings, a gravel path round a
    lawn bed, shrubs, a coach house at the back."""
    g = C.Geo()
    rng = np.random.default_rng(105)
    x0, x1, y0, y1, ze = -0.6, FRONT, -4.6, 4.6, 6.0
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_render")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.5, "tw_dressing", d=0.04)
    bands(ws, ("+x", "+y", "-y"), 3.0, 3.18, "tw_dressing", d=0.04)
    quoins(ws["+x"], 0, ze, at_end=True)
    quoins(ws["+x"], 0, ze, at_end=False)
    f = ws["+x"]
    door(f, f.L / 2, dw=1.1, dh=2.3, fan=True, hood="portico")
    for s_ in (2.0, f.L - 2.0):
        bay_window(g, f, s_, 0.0, 2.2, 2.6, "tw_slate")
        window(f, s_, 3.6, 1.1, 1.6, panes=(2, 3), head="lintel", surround=True)
    window(f, f.L / 2, 3.6, 0.9, 1.4, panes=(2, 2), head="lintel", surround=True)
    for side in ("+y", "-y"):
        for s_ in (1.8, ws[side].L - 1.8):
            window(ws[side], s_, 0.9, 1.0, 1.5, panes=(2, 3), head="lintel", shutters=True)
            window(ws[side], s_, 3.6, 1.0, 1.4, panes=(2, 3), head="lintel", shutters=True)
    for s_ in (2.0, ws["-x"].L - 2.0):
        window(ws["-x"], s_, 0.9, 1.0, 1.4, panes=(2, 3))
        window(ws["-x"], s_, 3.6, 1.0, 1.3, panes=(2, 3))
    z = roof(g, x0, x1, y0, y1, ze, 30, axis="y", ends=("hip", "hip"), over=0.5, og=0.45, slot="tw_slate", ridge="tw_ridge_slate", rng=rng)
    for yy in (y0 + 0.5, y1 - 0.5):
        chimney(g, (x0 + x1) / 2, yy, ze - 0.5, z.ridge + 1.0, w=1.0, d=0.6, pots=3, slot="tw_brick")
    # coach house at the back
    cw = walls(g, -7.2, -3.4, 1.6, 7.2, 0, 3.4, "tw_brick")
    cw["+x"].rect(1.6, 0, 4.0, 2.6, 0, 0.05, "tw_door")
    roof(g, -7.2, -3.4, 1.6, 7.2, 3.4, 40, axis="y", ends=("gable", "gable"), over=0.3, og=0.25, slot="tw_slate", ridge="tw_ridge_slate",
         gable_slot="tw_brick", rng=rng)
    ground_slab(g, -3.4, 2.0, x0, 6.6, 0.04, "tw_path")
    # front garden: dwarf wall and railings, a gravel path round a bed, shrubs
    railings(g, (7.6, -7.6), (7.6, 7.6), gaps=((6.9, 8.7),))
    hedge(g, (-7.6, -7.6), (7.2, -7.6), rng=rng, h=1.6)
    hedge(g, (-7.6, -7.2), (-7.6, 7.2), rng=rng, h=1.6)
    paling(g, (-3.0, 7.6), (7.2, 7.6), h=1.1)
    path(g, x1 + 0.6, -0.7, 7.95, 0.7, "tw_path")
    path(g, x1 + 0.2, -4.4, x1 + 1.0, 4.4, "tw_path")
    for (sx, sy, r) in ((6.8, -5.8, 0.75), (6.6, 5.9, 0.7), (6.9, -3.0, 0.5), (6.8, 3.2, 0.55)):
        shrub(g, sx, sy, r, rng, flowers="tw_flower_p" if r > 0.6 else None)
    flower_border(g, x1 + 1.3, -4.0, x1 + 1.7, -1.2, rng)
    flower_border(g, x1 + 1.3, 1.2, x1 + 1.7, 4.0, rng)
    fruit_tree(g, -2.4, -6.0, 1.15, rng)
    bench(g, -1.8, -3.0, 0.0)
    return g


def terrace_block(g, rng, ze, floors, wall, roof_slot, pitch, houses, bay=False, hood="flat", dormer=False, depth=5.6,
                  render_trim=False, arch=True, gable_bays=False):
    """A terrace across the whole tile (y -8 .. 8): `houses` fronts, each with a door and windows on every floor;
    party-wall stacks; back extensions and yards with walls, privies and washing; a front area with railings."""
    x0, x1 = FRONT - depth, FRONT
    ws = walls(g, x0, x1, -8.0, 8.0, 0, ze, wall)
    bands(ws, ("+x", "-x"), 0, 0.45, "tw_brick_dark" if wall == "tw_brick" else "tw_dressing", d=0.03)
    fh = (ze - 0.3) / floors
    for k in range(1, floors):
        bands(ws, ("+x",), 0.15 + fh * k - 0.08, 0.15 + fh * k + 0.06, "tw_dressing", d=0.04)
    bands(ws, ("+x", "-x"), ze - 0.28, ze - 0.05, "tw_dressing" if render_trim else "tw_brick_dark", d=0.06)
    f = ws["+x"]
    hw = 16.0 / houses
    head = "arch" if arch else ("lintel" if not render_trim else None)
    dorm = []
    for h in range(houses):
        s0 = h * hw
        mirror = h % 2 == 1
        sd = s0 + (hw - 0.95 if not mirror else 0.95)
        sw = s0 + (hw * 0.42 if not mirror else hw * 0.58)
        door(f, sd, dw=1.0, dh=2.2, fan=True, hood=hood)
        if bay:
            bay_window(g, f, sw, 0.0, 2.3 if houses == 2 else 1.9, 2.45, roof_slot)
        else:
            window(f, sw, 0.95, 1.2 if houses == 2 else 1.0, 1.6, panes=(2, 4), head=head, surround=render_trim)
        for k in range(1, floors):
            z0 = 0.15 + fh * k + 0.55
            hh = min(1.55, fh - 0.95) if k < floors - 1 else min(1.35, fh - 1.0)
            window(f, sd, z0, 0.95, hh, panes=(2, 4), head=head, surround=render_trim)
            window(f, sw, z0, 1.2 if houses == 2 else 1.0, hh, panes=(2, 4), head=head, surround=render_trim, flowers=("tw_flower_r",) if (h + k) % 2 else None, rng=rng)
        if dormer:
            dorm.append((-8.0 + s0 + hw / 2, -1, 1.35))
        # the back: one window a floor and a back door
        b = ws["-x"]
        bs = 16.0 - (s0 + hw / 2)
        for k in range(floors):
            window(b, bs + (0.9 if mirror else -0.9), 0.95 + fh * k, 0.9, min(1.3, fh - 1.1), panes=(2, 2), head=None)
        b.rect(bs + (-1.6 if mirror else 1.0), 0, bs + (-1.0 if mirror else 1.6), 2.0, 0, 0.04, "tw_door")
    gb = []
    z = roof(g, x0, x1, -8.0, 8.0, ze, pitch, axis="y", ends=("flush", "flush"), over=0.28, og=0.0, slot=roof_slot,
             ridge="tw_ridge" if roof_slot == "tw_rooftile" else "tw_ridge_slate", gable_slot=wall, dormers=dorm, dormer_slot=wall, rng=rng)
    # party-wall stacks
    xm = (x0 + x1) / 2
    for h in range(houses + 1):
        yy = -8.0 + h * hw
        yy = min(max(yy, -7.55), 7.55)
        chimney(g, xm, yy, ze + 0.5, z.ridge + 0.95, w=0.65, d=1.0 if 0 < h < houses else 0.7, pots=4 if 0 < h < houses else 2, pot_axis="y",
                slot="tw_brick", rng=rng)
    # backs: extensions, yard walls, privies, washing
    for h in range(houses):
        s0 = -8.0 + h * hw
        mirror = h % 2 == 1
        ey0, ey1 = (s0 + 0.4, s0 + 0.4 + hw * 0.42) if not mirror else (s0 + hw - 0.4 - hw * 0.42, s0 + hw - 0.4)
        ex0 = x0 - 3.2
        e_ws = walls(g, ex0, x0, ey0, ey1, 0, 2.7, wall, skip=("+x",))
        window(e_ws["-x"], e_ws["-x"].L / 2, 0.9, 0.8, 0.9, panes=(2, 2), head=None)
        lean_to(g, ex0, x0, ey0, ey1, 2.7, 3.6, "-x", "tw_slate", over=0.15, thick=0.1)
        for yy, sg in ((ey0, -1), (ey1, 1)):
            opoly(g, [(ex0, yy, 2.7), (x0, yy, 2.7), (x0, yy, 3.6)], wall, V(0, sg, 0))
        chimney(g, ex0 + 0.6, (ey0 + ey1) / 2, 2.6, 4.4, w=0.5, d=0.5, pots=1)
        # yard
        if h > 0:
            low_wall(g, (-7.7, s0), (x0, s0), h=1.7, t=0.25, slot="tw_brick", coping="tw_brick_dark")
        privy_y = (s0 + hw - 1.6) if not mirror else (s0 + 0.3)
        shed(g, -7.6, privy_y, -6.2, privy_y + 1.3, 2.0, door_side="+x", wall="tw_brick", roof_slot="tw_slate", slope_to="-x")
        washing(g, (-6.6, s0 + (0.5 if mirror else hw - 2.4)), (ex0 - 0.3, s0 + (0.5 if mirror else hw - 2.4)), rng)
        if (h + houses) % 2 == 0:
            barrel(g, x0 - 0.5, s0 + hw / 2, 0.8, 0.28)
    low_wall(g, (-7.7, -7.95), (-7.7, 7.95), h=1.7, t=0.25, slot="tw_brick", coping="tw_brick_dark")
    # front: railings with gates, paths, small planted areas
    gaps = []
    for h in range(houses):
        s0 = h * hw
        mirror = h % 2 == 1
        sd = s0 + (hw - 0.95 if not mirror else 0.95)
        gaps.append((sd - 0.6, sd + 0.6))
        y = -8.0 + sd
        path(g, x1 + 0.4, y - 0.6, 7.6, y + 0.6, "tw_flags")
        yb = -8.0 + s0 + (hw * 0.42 if not mirror else hw * 0.58)
        shrub(g, 6.7, yb - 0.6, 0.45, rng, flowers="tw_flower_r" if h % 2 else "tw_flower_w")
        shrub(g, 7.0, yb + 0.7, 0.35, rng)
    railings(g, (7.7, -7.9), (7.7, 7.9), gaps=[(a + 0.1, b - 0.1) for a, b in gaps])
    for h in range(1, houses):
        low_wall(g, (x1 + 0.1, -8.0 + h * hw), (7.6, -8.0 + h * hw), h=0.45, t=0.22, slot="tw_brick", coping="tw_dressing")
    return z


def bay_window(g, f, s, z0, wd, hh, roof_slot):
    """A canted bay on the ground floor: three windows on a stone base, a little roof of the house's covering."""
    d = 0.75
    a = wd / 2
    c = 0.4
    pts = [(s - a, 0.0), (s - a + c, d), (s + a - c, d), (s + a, 0.0)]
    P = lambda q, z: f.p(q[0], z, q[1])
    for i in range(3):
        p, q = pts[i], pts[i + 1]
        opoly(g, [P(p, 0), P(q, 0), P(q, 0.75), P(p, 0.75)], "tw_dressing", f.n * (1 if i == 1 else 0.5) + f.u * (i - 1))
        opoly(g, [P(p, 0.75), P(q, 0.75), P(q, hh), P(p, hh)], "tw_glass", f.n * (1 if i == 1 else 0.5) + f.u * (i - 1))
        for t in (0.0, 1.0):
            m = (np.array(p) * (1 - t) + np.array(q) * t)
            box_pt = P(m, 0.75)
            g.box((box_pt[0], box_pt[1], (0.75 + hh) / 2), (0.1, 0.1, hh - 0.75), "tw_trim", bottom=False)
        mid = (np.array(p) + np.array(q)) / 2
        mp = P(mid, 0.75)
        g.box((mp[0], mp[1], (0.75 + hh) / 2), (0.05, 0.05, hh - 0.75), "tw_trim", bottom=False)
        bar(g, P(p, 0.78), P(q, 0.78), 0.14, 0.06, "tw_dressing")
        bar(g, P(p, hh - 0.05), P(q, hh - 0.05), 0.12, 0.1, "tw_trim")
    # roof: a hipped cap
    top = [P(p, hh + 0.05) for p in pts]
    peak = [f.p(s - a + c, hh + 0.55, 0.0), f.p(s + a - c, hh + 0.55, 0.0)]
    opoly(g, [top[1], top[2], peak[1], peak[0]], roof_slot, f.n + UP)
    opoly(g, [top[0], top[1], peak[0]], roof_slot, -f.u + UP)
    opoly(g, [top[2], top[3], peak[1]], roof_slot, f.u + UP)


def terrace_a():
    """Two red-brick houses under slate with canted bays, arched heads, fanlit doors with hoods."""
    g = C.Geo()
    rng = np.random.default_rng(111)
    terrace_block(g, rng, ze=6.1, floors=2, wall="tw_brick", roof_slot="tw_slate", pitch=36, houses=2, bay=True, hood="flat")
    return g


def terrace_b():
    """Three tall rendered town houses under slate, three storeys with dormers, porticos and moulded surrounds."""
    g = C.Geo()
    rng = np.random.default_rng(112)
    terrace_block(g, rng, ze=8.9, floors=3, wall="tw_render", roof_slot="tw_slate", pitch=32, houses=3, hood="portico", dormer=True,
                  render_trim=True, arch=False, depth=6.0)
    return g


def terrace_c():
    """Two brick houses under clay tile with dormers and gabled door hoods."""
    g = C.Geo()
    rng = np.random.default_rng(113)
    terrace_block(g, rng, ze=5.6, floors=2, wall="tw_brick", roof_slot="tw_rooftile", pitch=44, houses=2, hood="gable", dormer=True)
    return g


def shop_block(g, rng, ze, floors, wall, roof_slot, pitch, units, render_trim, depth=6.2, dormer=False):
    """A row of shops filling the tile's width: shopfronts with fascias and awnings below, living rooms above."""
    x0, x1 = FRONT - depth, FRONT
    ws = walls(g, x0, x1, -8.0, 8.0, 0, ze, wall)
    f = ws["+x"]
    shop_h = 3.3
    fh = (ze - shop_h) / (floors - 1)
    bands(ws, ("+x",), shop_h + 0.0, shop_h + 0.12, "tw_dressing", d=0.05)
    bands(ws, ("+x", "-x"), ze - 0.3, ze - 0.05, "tw_dressing" if render_trim else "tw_brick_dark", d=0.07)
    uw = 16.0 / units
    dorm = []
    for u in range(units):
        s0, s1 = u * uw + 0.25, (u + 1) * uw - 0.25
        shopfront(f, s0, s1, door_at="right" if u % 2 == 0 else "left", z_top=shop_h, rng=rng)
        nwin = 2 if uw < 7 else 3
        for k in range(floors - 1):
            for j in range(nwin):
                s = s0 + (s1 - s0) * (j + 0.5) / nwin
                window(f, s, shop_h + fh * k + 0.6, 1.0, min(1.5, fh - 1.0), panes=(2, 4), head="arch" if not render_trim else None,
                       surround=render_trim, flowers=("tw_flower_r", "tw_flower_p") if (j + u) % 2 == 0 and k == 0 else None, rng=rng,
                       shutters=render_trim)
        if dormer:
            dorm.append((-8.0 + (s0 + s1) / 2, -1, 1.4))
        b = ws["-x"]
        bs = 16.0 - (s0 + s1) / 2
        for k in range(floors):
            window(b, bs, 0.95 + (shop_h if k else 0) + fh * max(k - 1, 0), 0.9, 1.2, panes=(2, 2), head=None)
    z = roof(g, x0, x1, -8.0, 8.0, ze, pitch, axis="y", ends=("flush", "flush"), over=0.3, og=0.0, slot=roof_slot,
             ridge="tw_ridge" if roof_slot == "tw_rooftile" else "tw_ridge_slate", gable_slot=wall, dormers=dorm, dormer_slot=wall, rng=rng)
    xm = (x0 + x1) / 2
    for yy in (-7.55, 0.0, 7.55):
        chimney(g, xm, yy, ze + 0.5, z.ridge + 1.0, w=0.65, d=1.0, pots=3, pot_axis="y", rng=rng)
    # the back: a store, a yard with crates, a cart shed
    sx0 = x0 - 3.0
    s_ws = walls(g, sx0, x0, -6.5, -1.5, 0, 2.8, "tw_brick", skip=("+x",))
    s_ws["-x"].rect(1.5, 0, 3.5, 2.3, 0, 0.04, "tw_door")
    lean_to(g, sx0, x0, -6.5, -1.5, 2.8, 3.6, "-x", "tw_slate", over=0.15)
    for yy, sg in ((-6.5, -1), (-1.5, 1)):
        opoly(g, [(sx0, yy, 2.8), (x0, yy, 2.8), (x0, yy, 3.6)], "tw_brick", V(0, sg, 0))
    ground_slab(g, -7.7, -7.7, x0, 7.7, 0.04, "tw_setts")
    low_wall(g, (-7.8, -7.9), (-7.8, 7.9), h=1.8, t=0.25, slot="tw_brick", coping="tw_brick_dark")
    for i, (cx, cy) in enumerate(((-5.5, 2.0), (-5.0, 3.2), (-4.2, 2.4))):
        box(g, cx - 0.4, cy - 0.35, 0.04, cx + 0.4, cy + 0.35, 0.65, "tw_wood", col=tone(rng, 0.1))
    barrel(g, -3.6, 5.6, 0.9, 0.3)
    barrel(g, -2.9, 6.1, 0.9, 0.3)
    # the pavement in front
    ground_slab(g, x1, -7.95, 7.95, 7.95, 0.06, "tw_flags")
    return z


def shop_a():
    """A brick shop of two storeys and dormers: two shopfronts with awnings in the shop's colour."""
    g = C.Geo()
    rng = np.random.default_rng(121)
    shop_block(g, rng, ze=6.3, floors=2, wall="tw_brick", roof_slot="tw_slate", pitch=40, units=2, render_trim=False, dormer=True)
    return g


def shop_b():
    """A rendered shop of three storeys with shutters above one long shopfront under clay tile."""
    g = C.Geo()
    rng = np.random.default_rng(122)
    shop_block(g, rng, ze=8.6, floors=3, wall="tw_render", roof_slot="tw_rooftile", pitch=38, units=1, render_trim=True)
    return g


def inn():
    """The inn: a long rendered house of two storeys under a hipped clay roof with three dormers, bays either side of
    a porch, a hanging sign on an iron bracket and a sign post at the road, a coach house in weatherboard, a yard with
    tables, benches and barrels."""
    g = C.Geo()
    rng = np.random.default_rng(131)
    x0, x1, y0, y1, ze = 0.0, FRONT, -6.8, 3.2, 5.9
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_render")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.5, "tw_brick_dark", d=0.04)
    bands(ws, ("+x",), 3.0, 3.12, "tw_timber", d=0.05)
    f = ws["+x"]
    door(f, 5.0, dw=1.25, dh=2.3, fan=True, hood="portico")
    bay_window(g, f, 2.0, 0, 2.6, 2.45, "tw_rooftile")
    bay_window(g, f, 8.0, 0, 2.6, 2.45, "tw_rooftile")
    for s in (1.4, 3.4, 6.6, 8.6):
        window(f, s, 3.55, 1.05, 1.5, panes=(2, 4), head=None, shutters=True, flowers=("tw_flower_r", "tw_flower_w"), rng=rng)
    window(f, 5.0, 3.55, 0.9, 1.4, panes=(2, 4), head=None)
    for side in ("+y", "-y"):
        w = ws[side]
        for s in (1.6, w.L - 1.6):
            window(w, s, 0.9, 1.0, 1.4, panes=(2, 4), head=None, shutters=True)
            window(w, s, 3.55, 1.0, 1.4, panes=(2, 4), head=None, shutters=True)
    b = ws["-x"]
    for s in (2.0, 5.0, 8.0):
        window(b, s, 3.55, 1.0, 1.3, panes=(2, 2), head=None)
    b.rect(3.5, 0, 4.6, 2.2, 0, 0.04, "tw_door")
    quoins(f, 0.5, ze, at_end=False)
    quoins(f, 0.5, ze, at_end=True)
    z = roof(g, x0, x1, y0, y1, ze, 42, axis="y", ends=("hip", "hip"), over=0.4, slot="tw_rooftile", ridge="tw_ridge", gable_slot="tw_render",
             dormers=[(-4.3, -1, 1.4), (-1.8, -1, 1.4), (0.7, -1, 1.4)], rng=rng)
    for yy in (y0 + 2.2, y1 - 2.2):
        chimney(g, (x0 + x1) / 2, yy, ze + 0.5, z.ridge + 1.0, w=0.75, d=1.1, pots=3, pot_axis="y")
    # the sign: on an iron bracket from the front and on a post at the road
    bar(g, f.p(10.0, 3.3, 0.0), f.p(10.0, 3.3, 1.2), 0.06, 0.06, "tw_iron")
    bar(g, f.p(10.0, 2.85, 0.0), f.p(10.0, 3.3, 0.8), 0.04, 0.04, "tw_iron")
    sign = f.p(10.0, 2.55, 0.95)
    box(g, sign[0] - 0.04, sign[1] - 0.4, sign[2] - 0.45, sign[0] + 0.04, sign[1] + 0.4, sign[2] + 0.45, "tw_door")
    box(g, sign[0] - 0.05, sign[1] - 0.3, sign[2] - 0.35, sign[0] + 0.05, sign[1] + 0.3, sign[2] + 0.35, "tw_gold", col=(0.85, 0.85, 0.85))
    px, py = 7.4, -7.3
    box(g, px - 0.1, py - 0.1, 0, px + 0.1, py + 0.1, 3.6, "tw_wood")
    bar(g, (px, py, 3.4), (px, py + 1.1, 3.4), 0.08, 0.08, "tw_wood")
    box(g, px - 0.04, py + 0.15, 2.0, px + 0.04, py + 1.05, 3.25, "tw_door")
    box(g, px - 0.05, py + 0.25, 2.1, px + 0.05, py + 0.95, 3.15, "tw_gold", col=(0.85, 0.85, 0.85))
    # coach house and stable in weatherboard behind the yard
    cx0, cx1, cy0, cy1 = -7.4, -1.2, 3.8, 7.6
    c_ws = walls(g, cx0, cx1, cy0, cy1, 0, 3.2, "tw_board")
    bands(c_ws, ("+x", "-x", "+y", "-y"), 0, 0.45, "tw_brick_dark", d=0.03)
    cw = c_ws["-y"]
    cw.rect(0.6, 0, 3.0, 2.7, 0, 0.05, "tw_door", col=(0.8, 0.8, 0.8))
    cw.rect(3.5, 0, 4.5, 2.1, 0, 0.05, "tw_door", col=(0.8, 0.8, 0.8))
    window(cw, 5.4, 1.2, 0.6, 0.6, panes=(2, 2), head=None, sill=False)
    zc = roof(g, cx0, cx1, cy0, cy1, 3.2, 40, axis="x", ends=("gable", "hip"), over=0.3, og=0.25, slot="tw_slate", gable_slot="tw_board", rng=rng)
    del zc
    # yard
    ground_slab(g, -7.6, y1 + 0.2, x1 + 0.6, 7.7, 0.04, "tw_setts")
    ground_slab(g, x1 + 0.0, -7.6, 7.9, 7.7, 0.05, "tw_setts")
    for (tx, ty) in ((1.0, 5.0), (3.6, 5.6)):
        g.lathe([(0.5, 0.75), (0.5, 0.8)], "tw_wood", axis="z", center=(tx, ty, 0), n=10, cap0=True, cap1=True)
        cyl(g, (tx, ty, 0), (tx, ty, 0.75), 0.06, "tw_wood", n=5)
        bench(g, tx, ty - 0.9, 0.0, 1.4)
        bench(g, tx, ty + 0.9, math.pi, 1.4)
    for i, (bx, by) in enumerate(((-0.6, 4.4), (-0.6, 5.0), (-0.1, 4.7))):
        barrel(g, bx, by, 0.85, 0.3)
    low_wall(g, (-7.8, -7.8), (-7.8, 3.6), h=1.6, t=0.3, slot="tw_brick", coping="tw_brick_dark")
    low_wall(g, (-7.8, -7.8), (-0.4, -7.8), h=1.6, t=0.3, slot="tw_brick", coping="tw_brick_dark")
    tub_tree(g, 6.9, 3.4, rng)
    tub_tree(g, 6.9, -6.9, rng)
    washing(g, (-6.8, -6.6), (-6.8, -1.0), rng)
    return g


def farm_a():
    """A brick farmhouse under slate, a big weatherboarded barn with open doors, a cart shed, a yard with hay and a
    cart, a vegetable plot and field fences."""
    g = C.Geo()
    rng = np.random.default_rng(141)
    x0, x1, y0, y1, ze = 1.4, FRONT, -7.2, -0.6, 5.4
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_brick")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.4, "tw_brick_dark", d=0.03)
    f = ws["+x"]
    door(f, f.L / 2, dw=1.0, dh=2.15, fan=True, hood="flat")
    for s in (1.4, f.L - 1.4):
        window(f, s, 0.9, 1.1, 1.45, panes=(2, 4), head="arch")
    for s in (1.4, f.L / 2, f.L - 1.4):
        window(f, s, 3.4, 1.0, 1.3, panes=(2, 4), head="arch", flowers=("tw_flower_r",) if s == f.L / 2 else None, rng=rng)
    for side in ("+y", "-y"):
        window(ws[side], ws[side].L / 2, 0.9, 0.9, 1.2, head="arch")
        window(ws[side], ws[side].L / 2, 3.4, 0.8, 1.1, head="arch")
    window(ws["-x"], 2.0, 0.9, 0.9, 1.2, head="arch")
    ws["-x"].rect(4.0, 0, 4.9, 2.0, 0, 0.04, "tw_door")
    z = roof(g, x0, x1, y0, y1, ze, 38, axis="y", ends=("gable", "gable"), over=0.3, og=0.3, slot="tw_slate", gable_slot="tw_brick", rng=rng,
             edge_slot="tw_board", edge_col=1.0)
    for yy in (y0 + 0.35, y1 - 0.35):
        chimney(g, (x0 + x1) / 2, yy, ze + 0.6, z.ridge + 0.8, w=0.85, d=0.55, pots=2)
    # the barn: across the back, doors to the yard (+x)
    bx0, bx1, by0, by1, bze = -7.4, -1.4, -2.0, 7.4, 4.3
    b_ws = walls(g, bx0, bx1, by0, by1, 0, bze, "tw_board")
    bands(b_ws, ("+x", "-x", "+y", "-y"), 0, 0.7, "tw_brick", d=0.04)
    bw = b_ws["+x"]
    bw.face(3.3, 0.0, 6.1, 3.7, "tw_floor_dark" if False else "tw_glass", d=0.005)
    for (a, sg) in ((3.3, -1), (6.1, 1)):
        # the doors standing open at 60 degrees
        p0 = bw.p(a, 0, 0.02)
        d = bw.u * sg * 0.5 + bw.n * 0.866
        p1 = p0 + d * 1.4
        side = np.cross(UP, d)
        opoly(g, [p0, p1, p1 + UP * 3.6, p0 + UP * 3.6], "tw_board", side, col=(0.85, 0.85, 0.85))
        opoly(g, [p0, p1, p1 + UP * 3.6, p0 + UP * 3.6], "tw_board", -side, col=(0.7, 0.7, 0.7))
    window(b_ws["-y"], 3.0, 2.4, 0.7, 0.7, head=None, sill=False)
    zb = roof(g, bx0, bx1, by0, by1, bze, 45, axis="y", ends=("half", "gable"), over=0.35, og=0.35, half=0.4, slot="tw_slate", gable_slot="tw_board", rng=rng)
    del zb
    # cart shed: open on posts with a tile lean-to
    for yy in (-7.4, -5.2, -3.0):
        box(g, -1.1, yy - 0.1, 0, -0.9, yy + 0.1, 2.6, "tw_wood")
    walls(g, -4.0, -1.0, -7.6, -2.9, 0, 2.6, "tw_board", skip=("+x",))
    lean_to(g, -4.0, -1.0, -7.6, -2.9, 2.6, 3.4, "+x", "tw_rooftile", over=0.25)
    cart(g, -2.5, -5.0, math.pi / 2, rng, hay=False)
    # yard and things in it
    ground_slab(g, -1.2, -0.3, 7.95, 7.4, 0.04, "tw_path")
    path(g, x1 + 0.2, -4.4, 7.95, -3.4, "tw_path")
    for (hx, hy) in ((0.2, 5.6), (1.4, 6.2)):
        hay_stack(g, hx, hy, rng)
    cart(g, 3.2, 3.2, 0.4, rng, hay=True)
    well(g, 4.6, 6.2)
    trough_at(g, 0.6, 1.0, 0.0)
    # the plot and the fences
    veg_bed(g, -7.4, -7.5, -4.4, -2.6, rng, along="x")
    rail_fence(g, (7.8, -7.8), (7.8, 7.8), gaps=((6.0, 9.0), (2.5, 4.4)))
    rail_fence(g, (-7.8, -7.8), (7.6, -7.8))
    rail_fence(g, (-7.8, 7.8), (7.6, 7.8))
    fruit_tree(g, 6.4, -6.6, 0.95, rng, blossom=True)
    fruit_tree(g, 6.4, 6.6, 0.9, rng)
    return g


def farm_b():
    """A timber-framed farmhouse under clay tile with a cross gable, an open cart shed, a pig sty, a vegetable plot,
    an orchard corner and a well."""
    g = C.Geo()
    rng = np.random.default_rng(142)
    x0, x1, y0, y1, ze = 1.6, FRONT, -2.6, 5.8, 5.2
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_render")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.5, "tw_brick", d=0.04)
    f = ws["+x"]
    timber_frame(f, 0.0, f.L, 0.5, ze, posts=[0.1 + 0.85 * i for i in range(10)], rails=[0.55, 2.7, 2.95, ze - 0.12],
                 skip=((1.2, 2.6), (3.4, 4.9), (6.0, 7.4)))
    door(f, 4.15, dw=0.95, dh=2.05, fan=False, hood="gable")
    for s in (1.9, 6.7):
        window(f, s, 0.95, 1.3, 1.2, panes=(3, 2), head=None, sill=True, flowers=("tw_flower_r", "tw_flower_y"), rng=rng)
        window(f, s, 3.4, 1.2, 1.1, panes=(3, 2), head=None, sill=False)
    for side in ("+y", "-y", "-x"):
        w = ws[side]
        timber_frame(w, 0.0, w.L, 0.5, ze, posts=[0.1 + 0.9 * i for i in range(int(w.L / 0.9) + 1)], rails=[0.55, 2.7, ze - 0.12],
                     skip=((w.L / 2 - 0.8, w.L / 2 + 0.8),))
        window(w, w.L / 2, 0.95, 1.0, 1.1, panes=(2, 2), head=None)
        window(w, w.L / 2, 3.4, 1.0, 1.0, panes=(2, 2), head=None, sill=False)
    z = roof(g, x0, x1, y0, y1, ze, 50, axis="y", ends=("half", "gable"), over=0.35, og=0.3, half=0.35, slot="tw_rooftile", ridge="tw_ridge",
             gable_slot="tw_render", dormers=[(1.6, -1, 1.25)], rng=rng)
    chimney(g, (x0 + x1) / 2 - 0.3, 1.3, ze + 0.5, z.ridge + 0.9, w=1.1, d=0.7, pots=3)
    # the wing to the back (-x) on the -y end
    wx0, wx1, wy0, wy1 = -2.6, x0, -2.6, 1.6
    w_ws = walls(g, wx0, wx1, wy0, wy1, 0, 3.6, "tw_brick", skip=("+x",))
    window(w_ws["-y"], 2.0, 0.9, 0.9, 1.0, head="arch")
    w_ws["-x"].rect(1.5, 0, 2.5, 2.0, 0, 0.04, "tw_door")
    roof(g, wx0, wx1 + 1.6, wy0, wy1, 3.6, 48, axis="x", ends=("gable", "flush"), over=0.3, og=0.25, slot="tw_rooftile", ridge="tw_ridge",
         gable_slot="tw_brick", rng=rng)
    # open cart shed on posts at the back, a pig sty, a hen house
    for xx in (-7.2, -4.6, -2.0):
        box(g, xx - 0.1, 2.8, 0, xx + 0.1, 3.0, 2.6, "tw_wood")
    walls(g, -7.4, -1.8, 3.0, 7.4, 0, 2.6, "tw_board", skip=("-y",))
    lean_to(g, -7.4, -1.8, 3.0, 7.4, 2.6, 3.6, "-y", "tw_rooftile", over=0.3)
    cart(g, -4.6, 5.2, 0.0, rng, hay=True)
    woodpile(g, -6.4, 4.0, 0.0, rng, 1.8)
    low_wall(g, (-7.6, -7.6), (-3.6, -7.6), h=0.9, t=0.25, slot="tw_brick", coping="tw_dressing")
    low_wall(g, (-3.6, -7.6), (-3.6, -4.6), h=0.9, t=0.25, slot="tw_brick", coping="tw_dressing", gaps=((1.2, 2.0),))
    low_wall(g, (-7.6, -4.6), (-3.6, -4.6), h=0.9, t=0.25, slot="tw_brick", coping="tw_dressing")
    walls(g, -7.5, -5.7, -7.5, -6.0, 0, 1.3, "tw_brick")
    lean_to(g, -7.5, -5.7, -7.5, -6.0, 1.3, 1.7, "+y", "tw_rooftile", over=0.15)
    ground_slab(g, -7.4, -7.4, -3.8, -4.8, 0.05, "tw_soil")
    # garden, plot and orchard
    ground_slab(g, -1.6, -4.3, x0, 2.6, 0.04, "tw_path")
    path(g, x1 + 0.3, 1.0, 7.95, 2.1, "tw_path")
    veg_bed(g, -0.8, -7.4, 4.8, -4.6, rng, along="x")
    well(g, 6.0, -5.6)
    for (tx, ty, bl) in ((6.4, 6.2, True), (4.0, 7.0, False), (6.6, -2.6, True)):
        fruit_tree(g, tx, ty, 0.9, rng, blossom=bl)
    hedge(g, (7.6, -7.6), (7.6, 0.6), rng=rng)
    hedge(g, (7.6, 2.6), (7.6, 7.6), rng=rng)
    hedge(g, (-1.0, -7.8), (7.4, -7.8), rng=rng)
    rail_fence(g, (-7.8, 7.8), (7.4, 7.8))
    washing(g, (0.6, 3.2), (0.6, 7.2), rng)
    return g


def hay_stack(g, x, y, rng):
    g.lathe([(0.8, 0.0), (0.85, 0.85), (0.78, 1.0)], "tw_hay", axis="z", center=(x, y, 0), n=10, cap0=False, cap1=False, col=tone(rng, 0.05),
            smooth=False)
    g.lathe([(0.92, 0.95), (0.0, 1.75)], "tw_thatch", axis="z", center=(x, y, 0), n=10, cap0=True, cap1=False, smooth=False)


def trough_at(g, x, y, yaw):
    c, s = math.cos(yaw), math.sin(yaw)
    pts = lambda a, b: (x + a * c - b * s, y + a * s + b * c)
    L, W, H = 2.0, 0.7, 0.6
    for (a0, a1, b0, b1) in ((-L / 2, L / 2, -W / 2, -W / 2 + 0.1), (-L / 2, L / 2, W / 2 - 0.1, W / 2), (-L / 2, -L / 2 + 0.1, -W / 2, W / 2), (L / 2 - 0.1, L / 2, -W / 2, W / 2)):
        p0, p1 = pts((a0 + a1) / 2, (b0 + b1) / 2), None
        g.box((p0[0], p0[1], H / 2), (a1 - a0, b1 - b0, H), "tw_stone", yaw=yaw, bottom=False)
    p = pts(0, 0)
    g.box((p[0], p[1], H - 0.12), (L - 0.2, W - 0.2, 0.02), "tw_water", yaw=yaw, bottom=False)


# ------------------------------------------------------------------ civic

def church():
    """A stone church: a west tower with a broach spire (the tallest thing in town, 22 m), a slate-roofed nave and a
    lower chancel with lancet windows between buttresses, a south porch; a churchyard with a low wall, a lych gate,
    a path, gravestones and a yew."""
    g = C.Geo()
    rng = np.random.default_rng(151)
    # nave
    nx0, nx1, ny0, ny1, nze = -5.4, 1.4, -3.0, 3.0, 5.6
    nws = walls(g, nx0, nx1, ny0, ny1, 0, nze, "tw_stone")
    bands(nws, ("+y", "-y", "-x"), 0, 0.6, "tw_stone", d=0.08)
    for side in ("+y", "-y"):
        w = nws[side]
        for i, s in enumerate((1.3, 3.4, 5.5)):
            lancet(w, s, 1.6, 0.75, 3.0)
            if i < 2:
                buttress(w, (s + (1.3, 3.4, 5.5)[i + 1]) / 2, 3.6)
        buttress(w, 0.2, 4.2)
        buttress(w, w.L - 0.2, 4.2)
    z = roof(g, nx0, nx1, ny0, ny1, nze, 52, axis="x", ends=("gable", "flush"), over=0.35, og=0.25, slot="tw_slate", gable_slot="tw_stone", rng=rng,
             edge_slot="tw_stone", edge_col=1.0)
    # chancel
    cx0, cx1, cy0, cy1, cze = -7.6, nx0, -2.2, 2.2, 4.3
    cws = walls(g, cx0, cx1, cy0, cy1, 0, cze, "tw_stone", skip=("+x",))
    lancet(cws["-x"], cws["-x"].L / 2 - 0.55, 1.4, 0.55, 2.6)
    lancet(cws["-x"], cws["-x"].L / 2 + 0.55, 1.4, 0.55, 2.6)
    for side in ("+y", "-y"):
        lancet(cws[side], cws[side].L / 2, 1.5, 0.6, 2.2)
    roof(g, cx0, cx1 + 0.3, cy0, cy1, cze, 52, axis="x", ends=("gable", "flush"), over=0.3, og=0.25, slot="tw_slate", gable_slot="tw_stone", rng=rng,
         edge_slot="tw_stone", edge_col=1.0)
    # crosses on the gables
    for (gx, gz) in ((cx0 - 0.15, cze + 2.2 * math.tan(math.radians(52)) + 0.1),):
        box(g, gx - 0.08, -0.08, gz, gx + 0.08, 0.08, gz + 0.9, "tw_dressing")
        box(g, gx - 0.08, -0.35, gz + 0.45, gx + 0.08, 0.35, gz + 0.6, "tw_dressing")
    # south porch
    px0, px1, py0, py1 = -2.8, -0.8, -5.0, ny0
    pws = walls(g, px0, px1, py0, py1, 0, 2.7, "tw_stone", skip=("+y",))
    pw = pws["-y"]
    pw.slab([(0.55, 0.0), (1.45, 0.0), (1.45, 1.6), (1.0, 2.2), (0.55, 1.6)], 0, 0.02, "tw_glass")
    roof(g, px0, px1, py0, py1 + 0.3, 2.7, 50, axis="y", ends=("gable", "flush"), over=0.2, og=0.2, slot="tw_slate", gable_slot="tw_stone", rng=rng,
         gutter=False)
    # tower at the front with the door to the road
    tx0, tx1, ty0, ty1, tzt = 1.4, 5.0, -1.8, 1.8, 12.6
    tws = walls(g, tx0, tx1, ty0, ty1, 0, tzt, "tw_stone")
    bands(tws, ("+x", "-x", "+y", "-y"), 0, 0.7, "tw_stone", d=0.1)
    bands(tws, ("+x", "-x", "+y", "-y"), 6.4, 6.6, "tw_dressing", d=0.08)
    bands(tws, ("+x", "-x", "+y", "-y"), tzt - 0.35, tzt, "tw_dressing", d=0.12)
    tf = tws["+x"]
    tf.slab([(1.2, 0.0), (2.4, 0.0), (2.4, 2.2), (1.8, 3.0), (1.2, 2.2)], 0, 0.03, "tw_door")
    tf.slab([(1.0, 0.0), (1.2, 0.0), (1.2, 2.25), (1.8, 3.05), (1.8, 3.3), (1.0, 2.35)], 0, 0.1, "tw_dressing")
    tf.slab([(2.4, 0.0), (2.6, 0.0), (2.6, 2.35), (1.8, 3.3), (1.8, 3.05), (2.4, 2.25)], 0, 0.1, "tw_dressing")
    lancet(tf, 1.8, 4.2, 0.6, 1.6)
    for side in ("+x", "-x", "+y", "-y"):
        w = tws[side]
        louvre(w, w.L / 2, 8.6, 1.0, 2.2)
        # clock on the road side and the side faces
        if side in ("+x", "+y", "-y"):
            c = w.p(w.L / 2, 7.4, 0.06)
            disc(g, c, w.n, 0.55, "tw_clock")
            disc(g, c + w.n * 0.02, w.n, 0.6, "tw_door", ring=0.06)
            hand(g, c + w.n * 0.04, w.n, 0.0, 0.42)
            hand(g, c + w.n * 0.04, w.n, 2.1, 0.3)
    for (sx, sy) in ((tx0, ty0), (tx1, ty0), (tx0, ty1), (tx1, ty1)):
        ox, oy = np.sign(sx - (tx0 + tx1) / 2), np.sign(sy - (ty0 + ty1) / 2)
        box(g, sx - 0.35 + ox * 0.15, sy - 0.35 + oy * 0.15, 0, sx + 0.35 + ox * 0.15, sy + 0.35 + oy * 0.15, 6.4, "tw_stone")
        bx, by = sx + ox * 0.2, sy + oy * 0.2
        opoly(g, [(bx - 0.35, by - 0.35, 6.4), (bx + 0.35, by - 0.35, 6.4), (sx, sy, 7.0)], "tw_dressing", np.array([0, -1, 1.0]))
        opoly(g, [(bx + 0.35, by - 0.35, 6.4), (bx + 0.35, by + 0.35, 6.4), (sx, sy, 7.0)], "tw_dressing", np.array([1, 0, 1.0]))
        opoly(g, [(bx + 0.35, by + 0.35, 6.4), (bx - 0.35, by + 0.35, 6.4), (sx, sy, 7.0)], "tw_dressing", np.array([0, 1, 1.0]))
        opoly(g, [(bx - 0.35, by + 0.35, 6.4), (bx - 0.35, by - 0.35, 6.4), (sx, sy, 7.0)], "tw_dressing", np.array([-1, 0, 1.0]))
    # broach spire: an octagonal pyramid from a square base
    zs, ztip = tzt, 22.0
    cx, cy = (tx0 + tx1) / 2, (ty0 + ty1) / 2
    hw = (tx1 - tx0) / 2 - 0.15
    oct_r = hw / math.cos(math.radians(22.5))
    octs = [np.array([cx + oct_r * math.cos(math.radians(22.5 + 45 * i)), cy + oct_r * math.sin(math.radians(22.5 + 45 * i)), zs + 1.6]) for i in range(8)]
    tip = np.array([cx, cy, ztip])
    for i in range(8):
        a, b = octs[i], octs[(i + 1) % 8]
        rpoly(g, [a, b, tip], "tw_slate", want=np.array([(a + b)[0] / 2 - cx, (a + b)[1] / 2 - cy, 0.3]))
    corners = [np.array([cx + hw * sx, cy + hw * sy, zs]) for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
    for i, cpt in enumerate(corners):
        # the broaches: triangles from each square corner up to the diagonal faces of the octagon
        a, b = octs[(2 * i) % 8], octs[(2 * i + 1) % 8]
        rpoly(g, [cpt, b, a], "tw_slate", want=np.array([cpt[0] - cx, cpt[1] - cy, 0.5]))
    for i in range(4):
        c0, c1 = corners[i], corners[(i + 1) % 4]
        rpoly(g, [c0, c1, octs[(2 * i + 2) % 8], octs[(2 * i + 1) % 8]], "tw_slate", want=np.array([(c0 + c1)[0] / 2 - cx, (c0 + c1)[1] / 2 - cy, 0.4]))
    # lucarnes on the spire (small gabled openings) and the weathercock
    cyl(g, tip, tip + UP * 1.0, 0.04, "tw_iron", n=4)
    box(g, tip[0] - 0.25, tip[1] - 0.03, tip[2] + 0.75, tip[0] + 0.25, tip[1] + 0.03, tip[2] + 1.0, "tw_gold")
    # churchyard
    low_wall(g, (7.8, -7.8), (7.8, 7.8), h=0.9, t=0.45, slot="tw_stone", coping="tw_stone", gaps=((7.0, 9.0),))
    low_wall(g, (-7.8, -7.8), (7.6, -7.8), h=0.9, t=0.45, slot="tw_stone", coping="tw_stone")
    low_wall(g, (-7.8, 7.8), (7.6, 7.8), h=0.9, t=0.45, slot="tw_stone", coping="tw_stone")
    low_wall(g, (-7.8, -7.6), (-7.8, 7.6), h=0.9, t=0.45, slot="tw_stone", coping="tw_stone")
    lych_gate(g, 6.6, 0.0)
    path(g, tx1, -0.75, 7.6, 0.75, "tw_flags")
    path(g, -2.2, -7.4, -1.4, -5.0, "tw_path")
    path(g, -2.2, -7.4, 7.0, -6.6, "tw_path")
    for i in range(16):
        gx = float(rng.uniform(-6.8, 6.6))
        gy = float(rng.choice([-1, 1])) * float(rng.uniform(4.2, 7.0))
        if -3.2 < gx < 0.0 and gy < 0:
            continue
        if abs(gy) < 5.2 and gx > -6.5 and gx < 1.6:
            continue
        gravestone(g, gx, gy, rng)
    for (gx, gy) in ((5.6, 3.0), (6.6, 4.0), (5.6, 5.2), (6.6, -3.2), (5.8, -4.6), (-6.6, 3.8), (-6.6, -3.6), (-6.4, 5.6)):
        gravestone(g, gx, gy, rng)
    yew(g, 4.8, 5.8, 1.0, rng)
    yew(g, -6.3, -6.0, 0.8, rng)
    fruit_tree(g, 5.4, -5.4, 1.15, rng, blossom=False, apples=False)
    return g


def lancet(w, s, z0, ww, hh):
    """A tall pointed window in a dressed stone surround."""
    a = ww / 2
    pts = [(s - a, z0), (s + a, z0), (s + a, z0 + hh), (s + a * 0.55, z0 + hh + a * 0.55), (s, z0 + hh + a * 0.95),
           (s - a * 0.55, z0 + hh + a * 0.55), (s - a, z0 + hh)]
    w.slab(pts, 0, 0.012, "tw_glass")
    b = 0.12
    out = [(s - a - b, z0 - 0.08), (s + a + b, z0 - 0.08), (s + a + b, z0 + hh), (s + (a + b) * 0.55, z0 + hh + (a + b) * 0.6), (s, z0 + hh + (a + b) * 1.05),
           (s - (a + b) * 0.55, z0 + hh + (a + b) * 0.6), (s - a - b, z0 + hh)]
    for i in range(len(pts)):
        if i == 0:
            continue
        w.slab([pts[i - 1], out[i - 1], out[i], pts[i]][::-1] if False else [out[i - 1], out[i], pts[i], pts[i - 1]], 0, 0.06, "tw_dressing")
    w.slab([out[-1], pts[-1], pts[0], out[0]], 0, 0.06, "tw_dressing")
    w.rect(s - a - 0.15, z0 - 0.15, s + a + 0.15, z0 - 0.02, 0, 0.12, "tw_dressing")
    w.rect(s - 0.02, z0, s + 0.02, z0 + hh, 0, 0.04, "tw_iron")
    for t in (0.33, 0.66):
        w.rect(s - a, z0 + hh * t - 0.015, s + a, z0 + hh * t + 0.015, 0, 0.04, "tw_iron")


def buttress(w, s, h, wd=0.5, dep=0.6):
    w.slab([(s - wd / 2, 0.0), (s + wd / 2, 0.0), (s + wd / 2, h - 0.6), (s - wd / 2, h - 0.6)], 0, dep, "tw_stone")
    g = w.g
    p = [w.p(s - wd / 2, h - 0.6, dep), w.p(s + wd / 2, h - 0.6, dep), w.p(s + wd / 2, h, 0.0), w.p(s - wd / 2, h, 0.0)]
    opoly(g, p, "tw_dressing", w.n + UP)
    for sg in (-1, 1):
        q = [w.p(s + sg * wd / 2, h - 0.6, 0.0), w.p(s + sg * wd / 2, h - 0.6, dep), w.p(s + sg * wd / 2, h, 0.0)]
        opoly(g, q, "tw_stone", w.u * sg)


def louvre(w, s, z0, ww, hh):
    w.slab([(s - ww / 2, z0), (s + ww / 2, z0), (s + ww / 2, z0 + hh), (s, z0 + hh + ww * 0.45), (s - ww / 2, z0 + hh)], 0, 0.01, "tw_glass")
    for i in range(7):
        z = z0 + 0.15 + i * (hh - 0.2) / 7
        w.rect(s - ww / 2, z, s + ww / 2, z + 0.09, 0.0, 0.08, "tw_board", col=(0.8, 0.8, 0.8))
    w.rect(s - ww / 2 - 0.15, z0 - 0.12, s + ww / 2 + 0.15, z0, 0, 0.12, "tw_dressing")


def disc(g, c, n, r, slot, ring=None, k=16):
    n = np.asarray(n, float)
    u = np.cross(UP, n)
    u /= np.linalg.norm(u)
    v = UP
    pts = [c + (u * math.cos(2 * math.pi * i / k) + v * math.sin(2 * math.pi * i / k)) * r for i in range(k)]
    if ring:
        ins = [c + (u * math.cos(2 * math.pi * i / k) + v * math.sin(2 * math.pi * i / k)) * (r - ring) for i in range(k)]
        for i in range(k):
            opoly(g, [pts[i], pts[(i + 1) % k], ins[(i + 1) % k], ins[i]], slot, n)
    else:
        opoly(g, pts, slot, n)


def hand(g, c, n, ang, ln):
    n = np.asarray(n, float)
    u = np.cross(UP, n)
    u /= np.linalg.norm(u)
    d = u * math.sin(ang) + UP * math.cos(ang)
    side = np.cross(n, d)
    opoly(g, [c - side * 0.03, c + side * 0.03, c + d * ln + side * 0.015, c + d * ln - side * 0.015], "tw_iron", n)


def gravestone(g, x, y, rng):
    kind = int(rng.integers(0, 4))
    yaw = float(rng.uniform(-0.08, 0.08))
    col = tone(rng, 0.08)
    if kind == 3:
        g.box((x, y, 0.6), (0.12, 0.12, 1.2), "tw_grave", yaw=yaw, col=col, bottom=False)
        g.box((x, y, 0.85), (0.12, 0.6, 0.12), "tw_grave", yaw=yaw, col=col, bottom=False)
    else:
        h = float(rng.uniform(0.6, 1.0))
        g.box((x, y, h / 2), (0.12, 0.6, h), "tw_grave", yaw=yaw, col=col, bottom=False)
        if kind == 1:
            g.box((x - 0.9, y, 0.08), (1.6, 0.7, 0.16), "tw_grave", yaw=yaw, col=col, bottom=False)


def yew(g, x, y, s, rng):
    cyl(g, (x, y, 0), (x, y, 1.0 * s), 0.18 * s, "tw_bark", n=6)
    g.lathe([(0.0, 0.5 * s), (1.6 * s, 1.0 * s), (1.9 * s, 2.0 * s), (1.6 * s, 3.4 * s), (0.9 * s, 4.6 * s), (0.0, 5.4 * s)], "tw_yew", axis="z",
            center=(x, y, 0), n=10, cap0=False, cap1=False, col=hue(rng, 0.05))


def lych_gate(g, x, y):
    for sy in (-1, 1):
        for sx in (-0.6, 0.6):
            box(g, x + sx - 0.09, y + sy * 1.1 - 0.09, 0, x + sx + 0.09, y + sy * 1.1 + 0.09, 2.3, "tw_timber")
        bar(g, (x - 0.75, y + sy * 1.1, 2.3), (x + 0.75, y + sy * 1.1, 2.3), 0.16, 0.16, "tw_timber")
    for sx in (-1, 1):
        opoly(g, [(x + sx * 1.2, y - 1.6, 2.2), (x + sx * 1.2, y + 1.6, 2.2), (x, y + 1.6, 3.4), (x, y - 1.6, 3.4)], "tw_rooftile", UP)
        opoly(g, [(x + sx * 1.2, y - 1.6, 2.2), (x + sx * 1.2, y + 1.6, 2.2), (x + sx * 1.2, y + 1.6, 2.08), (x + sx * 1.2, y - 1.6, 2.08)], "tw_timber",
              V(sx, 0, 0))
    cyl(g, (x, y - 1.65, 3.42), (x, y + 1.65, 3.42), 0.08, "tw_ridge", n=6)


def townhall():
    """The town hall: two tall storeys of pale ashlar under a hipped slate roof, five bays with a pedimented centre
    that steps forward, a columned porch up a flight of steps, a clock turret with an open lantern and a cupola on the
    ridge; a paved forecourt with lamps and trees in tubs."""
    g = C.Geo()
    rng = np.random.default_rng(161)
    x0, x1, y0, y1, ze = -3.0, FRONT - 0.6, -6.0, 6.0, 8.8
    ws = walls(g, x0, x1, y0, y1, 0, ze, "tw_ashlar")
    bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.9, "tw_stone", d=0.08)
    bands(ws, ("+x", "-x", "+y", "-y"), 4.5, 4.75, "tw_dressing", d=0.08)
    bands(ws, ("+x", "-x", "+y", "-y"), ze - 0.45, ze, "tw_dressing", d=0.16)
    f = ws["+x"]
    for s in (1.4, 3.6, 8.4, 10.6):
        window(f, s, 1.6, 1.25, 2.2, panes=(2, 4), head="lintel", surround=True)
        window(f, s, 5.5, 1.25, 2.2, panes=(2, 4), head="hood", surround=True)
    for side in ("+y", "-y", "-x"):
        w = ws[side]
        n = 4 if side != "-x" else 5
        for i in range(n):
            s = w.L * (i + 0.5) / n
            window(w, s, 1.6, 1.15, 2.1, panes=(2, 4), head="lintel", surround=True)
            window(w, s, 5.5, 1.15, 2.1, panes=(2, 4), head="lintel", surround=True)
    for w in ws.values():
        quoins(w, 0.9, ze - 0.45, at_end=True, slot="tw_dressing")
    # the centre steps forward with a pediment
    cx0, cx1, cy0, cy1 = x1, x1 + 0.7, -2.4, 2.4
    c_ws = walls(g, cx0, cx1, cy0, cy1, 0, ze, "tw_ashlar", skip=("-x",))
    bands(c_ws, ("+x", "+y", "-y"), 0, 0.9, "tw_stone", d=0.08)
    bands(c_ws, ("+x", "+y", "-y"), 4.5, 4.75, "tw_dressing", d=0.08)
    bands(c_ws, ("+x", "+y", "-y"), ze - 0.45, ze, "tw_dressing", d=0.16)
    cf = c_ws["+x"]
    door(cf, cf.L / 2, dw=1.6, dh=2.9, z0=1.0, fan=True, hood=None, step=False)
    for s in (cf.L / 2 - 1.5, cf.L / 2 + 1.5):
        window(cf, s, 5.5, 1.0, 2.2, panes=(2, 4), head="hood", surround=True)
    window(cf, cf.L / 2, 5.5, 1.3, 2.4, panes=(3, 4), head="hood", surround=True, flowers=None)
    for s in (0.0, cf.L):
        quoins(cf, 0.9, ze - 0.45, at_end=(s > 0))
    # pediment
    pk = math.tan(math.radians(22))
    cf.slab([(-0.3, ze), (cf.L + 0.3, ze), (cf.L / 2, ze + (cf.L / 2 + 0.3) * pk)], 0, 0.25, "tw_dressing")
    cf.slab([(0.3, ze + 0.2), (cf.L - 0.3, ze + 0.2), (cf.L / 2, ze + (cf.L / 2 - 0.3) * pk + 0.05)], 0.25, 0.27, "tw_ashlar")
    for sg in (-1, 1):
        opoly(g, [cf.p(cf.L / 2 + sg * (cf.L / 2 + 0.3), ze, 0.25), cf.p(cf.L / 2, ze + (cf.L / 2 + 0.3) * pk, 0.25),
                  cf.p(cf.L / 2, ze + (cf.L / 2 + 0.3) * pk, -1.2), cf.p(cf.L / 2 + sg * (cf.L / 2 + 0.3), ze, -1.2)], "tw_slate", UP + cf.u * sg * 0.3)
    # porch: four columns on steps carrying a balcony
    for i in range(4):
        zz = 0.25 * i
        dd = 2.2 - 0.45 * i
        cf.rect(-0.6, zz, cf.L + 0.6, zz + 0.25, 0, dd, "tw_dressing", col=tone(rng, 0.03))
    for s in (cf.L / 2 - 1.85, cf.L / 2 - 0.95, cf.L / 2 + 0.95, cf.L / 2 + 1.85):
        c = cf.p(s, 1.0, 1.25)
        g.lathe([(0.24, 1.0), (0.2, 1.2), (0.17, 1.3), (0.15, 4.0), (0.2, 4.15), (0.22, 4.25)], "tw_dressing", axis="z", center=(c[0], c[1], 0), n=12,
                cap0=False, cap1=False)
    cf.rect(-0.2, 4.25, cf.L + 0.2, 4.7, 0, 1.6, "tw_dressing")
    for s in np.linspace(0.0, cf.L, 14):
        cf.rect(s - 0.05, 4.7, s + 0.05, 5.4, 1.45, 1.55, "tw_dressing")
    cf.rect(-0.2, 5.35, cf.L + 0.2, 5.5, 1.35, 1.6, "tw_dressing")
    # roof and turret
    z = roof(g, x0, x1, y0, y1, ze, 30, axis="y", ends=("hip", "hip"), over=0.5, slot="tw_slate", gable_slot="tw_ashlar", rng=rng,
             edge_slot="tw_dressing", edge_col=1.0)
    for yy in (-4.5, 4.5):
        chimney(g, (x0 + x1) / 2, yy, ze + 0.5, z.ridge + 0.8, w=0.7, d=1.1, slot="tw_ashlar", pots=2, pot_axis="y")
    tcx, tcy = (x0 + x1) / 2, 0.0
    tb = 0.95
    zr = z.ridge
    box(g, tcx - tb, tcy - tb, zr - 1.0, tcx + tb, tcy + tb, zr + 2.4, "tw_ashlar")
    box(g, tcx - tb - 0.12, tcy - tb - 0.12, zr + 2.4, tcx + tb + 0.12, tcy + tb + 0.12, zr + 2.65, "tw_dressing")
    for nvec in (V(1, 0, 0), V(-1, 0, 0), V(0, 1, 0), V(0, -1, 0)):
        c = np.array([tcx, tcy, zr + 1.3]) + nvec * (tb + 0.01)
        disc(g, c, nvec, 0.68, "tw_clock")
        disc(g, c + nvec * 0.02, nvec, 0.74, "tw_gold", ring=0.07)
        hand(g, c + nvec * 0.04, nvec, 0.3, 0.52)
        hand(g, c + nvec * 0.04, nvec, 2.6, 0.36)
    # open lantern: eight posts and a lead cupola with a ball and vane
    lz0, lz1 = zr + 2.65, zr + 4.3
    for i in range(8):
        a = 2 * math.pi * i / 8
        cyl(g, (tcx + 0.7 * math.cos(a), tcy + 0.7 * math.sin(a), lz0), (tcx + 0.7 * math.cos(a), tcy + 0.7 * math.sin(a), lz1), 0.07, "tw_trim", n=6)
    g.lathe([(0.55, lz0 + 0.02), (0.55, lz0 + 0.3), (0.0, lz0 + 0.3)], "tw_trim", axis="z", center=(tcx, tcy, 0), n=12, cap0=False)
    g.lathe([(0.95, lz1), (0.95, lz1 + 0.18), (0.82, lz1 + 0.3), (0.72, lz1 + 0.75), (0.45, lz1 + 1.15), (0.12, lz1 + 1.45), (0.05, lz1 + 1.6)],
            "tw_lead", axis="z", center=(tcx, tcy, 0), n=16, cap0=True, cap1=True)
    ico(g, (tcx, tcy, lz1 + 1.75), 0.14, "tw_gold")
    cyl(g, (tcx, tcy, lz1 + 1.6), (tcx, tcy, lz1 + 2.6), 0.03, "tw_iron", n=4)
    box(g, tcx - 0.03, tcy - 0.35, lz1 + 2.3, tcx + 0.03, tcy + 0.35, lz1 + 2.45, "tw_gold")
    # forecourt
    ground_slab(g, x1, -7.9, 7.95, 7.9, 0.06, "tw_flags")
    for yy in (-3.4, 3.4):
        street_lamp(g, x1 + 2.6, yy)
    for yy in (-6.6, 6.6):
        tub_tree(g, 7.0, yy, rng)
    railings(g, (7.8, -7.9), (7.8, -3.0))
    railings(g, (7.8, 3.0), (7.8, 7.9))
    hedge(g, (-7.7, -7.6), (-7.7, 7.6), rng=rng, h=1.4)
    for (bx, by) in ((x1 + 1.0, -5.0), (x1 + 1.0, 5.0)):
        bench(g, bx, by, -math.pi / 2)
    ground_slab(g, -7.4, -7.6, x0, 7.6, 0.04, "tw_path")
    return g


def street_lamp(g, x, y, h=3.6):
    """A cast-iron gas lamp: a moulded base, a fluted column, a ladder bar and a four-paned lantern."""
    g.lathe([(0.2, 0.0), (0.2, 0.25), (0.13, 0.4), (0.09, 0.55), (0.065, 0.6), (0.055, h - 0.5), (0.075, h - 0.45), (0.06, h - 0.38)], "tw_iron",
            axis="z", center=(x, y, 0), n=8, cap0=False, cap1=True)
    bar(g, (x - 0.32, y, h - 0.62), (x + 0.32, y, h - 0.62), 0.04, 0.04, "tw_iron")
    for (a, b) in (((0.12, h - 0.38), (0.2, h - 0.05)),):
        pass
    g.lathe([(0.1, h - 0.38), (0.2, h - 0.05), (0.21, h - 0.02)], "tw_lamp_glass", axis="z", center=(x, y, 0), n=4, cap0=True, cap1=False, smooth=False)
    g.lathe([(0.25, h - 0.02), (0.2, h + 0.08), (0.05, h + 0.22), (0.0, h + 0.3)], "tw_iron", axis="z", center=(x, y, 0), n=4, cap0=True, cap1=False,
            smooth=False)


C.PALETTE["tw_lamp_glass"] = ((0.96, 0.92, 0.78), 0.3, 0.0)


def square():
    """The market square: setts over the whole tile with a kerb, a fountain in the middle, four stalls with striped
    covers and produce, lamps, benches and trees in tubs; no building."""
    g = C.Geo()
    rng = np.random.default_rng(171)
    ground_slab(g, -7.9, -7.9, 7.9, 7.9, 0.09, "tw_setts")
    for (a, b) in (((-7.9, -7.9), (7.9, -7.9)), ((7.9, -7.9), (7.9, 7.9)), ((7.9, 7.9), (-7.9, 7.9)), ((-7.9, 7.9), (-7.9, -7.9))):
        bar(g, (a[0], a[1], 0.06), (b[0], b[1], 0.06), 0.3, 0.12, "tw_dressing")
    # a ring of flags round the fountain
    g.lathe([(3.0, 0.1), (0.0, 0.1)], "tw_flags", axis="z", center=(0, 0, 0), n=16, cap0=False, cap1=False)
    # fountain: an octagonal basin, a pillar with a bowl and a finial
    g.lathe([(2.0, 0.0), (2.0, 0.55), (2.12, 0.62), (2.12, 0.7), (1.8, 0.7), (1.8, 0.25)], "tw_ashlar", axis="z", center=(0, 0, 0), n=8, cap0=False,
            cap1=False, smooth=False)
    g.lathe([(1.8, 0.5), (0.0, 0.5)], "tw_water", axis="z", center=(0, 0, 0), n=8, cap0=False, cap1=False)
    g.lathe([(0.35, 0.5), (0.3, 1.4), (0.2, 1.6), (0.18, 1.9), (0.9, 2.0), (0.95, 2.15), (0.85, 2.2), (0.3, 2.25), (0.15, 2.5), (0.22, 2.7),
             (0.12, 3.0), (0.0, 3.2)], "tw_ashlar", axis="z", center=(0, 0, 0), n=12, cap0=False, cap1=False)
    g.lathe([(0.8, 2.12), (0.0, 2.12)], "tw_water", axis="z", center=(0, 0, 0), n=12, cap0=False, cap1=False)
    # stalls in the four quarters
    for i, (sx, sy, yaw) in enumerate(((4.6, -4.4, 0.0), (4.6, 4.4, 0.0), (-4.6, 4.4, math.pi), (-4.6, -4.4, math.pi))):
        stall(g, sx, sy, yaw, rng, i)
    for (lx, ly) in ((2.6, -2.6), (-2.6, 2.6)):
        street_lamp(g, lx, ly)
    for (tx, ty) in ((7.0, 0.0), (-7.0, 0.0), (0.0, 7.0), (0.0, -7.0)):
        tub_tree(g, tx, ty, rng)
    for (bx, by, yaw) in ((2.4, 1.0, math.pi / 2), (-2.4, -1.0, -math.pi / 2)):
        bench(g, bx, by, yaw, 1.6)
    barrel(g, 6.4, -2.0, 0.85, 0.3)
    cart(g, -6.0, -1.6, 1.2, rng, hay=False)
    return g


def stall(g, x, y, yaw, rng, i):
    c, s = math.cos(yaw), math.sin(yaw)
    P = lambda a, b, z: np.array([x + a * c - b * s, y + a * s + b * c, z])
    L, W = 2.8, 1.5
    for (a, b) in ((-L / 2, -W / 2), (L / 2, -W / 2), (-L / 2, W / 2), (L / 2, W / 2)):
        bar(g, P(a, b, 0.0), P(a, b, 2.3 if b < 0 else 2.0), 0.06, 0.06, "tw_wood")
    tp = P(0, 0, 0.85)
    g.box((tp[0], tp[1], 0.85), (L, W, 0.08), "tw_wood", yaw=yaw, bottom=False)
    g.box((tp[0], tp[1], 0.42), (L - 0.1, W - 0.1, 0.84), "tw_awning_w", yaw=yaw, bottom=False, col=(0.85, 0.85, 0.85))
    n = 8
    for k in range(n):
        a0 = -L / 2 - 0.15 + (L + 0.3) * k / n
        a1 = -L / 2 - 0.15 + (L + 0.3) * (k + 1) / n
        slot = "tw_awning" if k % 2 == 0 else "tw_awning_w"
        opoly(g, [P(a0, -W / 2 - 0.3, 2.3), P(a1, -W / 2 - 0.3, 2.3), P(a1, W / 2 + 0.3, 2.0), P(a0, W / 2 + 0.3, 2.0)], slot, UP)
        opoly(g, [P(a0, -W / 2 - 0.3, 2.3), P(a1, -W / 2 - 0.3, 2.3), P(a1, -W / 2 - 0.3, 2.1), P(a0, -W / 2 - 0.3, 2.1)], slot, P(0, -1, 0) - P(0, 0, 0))
    produce = [("tw_apple", "tw_veg"), ("tw_veg_blue", "tw_flower_y"), ("tw_hay", "tw_apple"), ("tw_flower_r", "tw_flower_w")][i % 4]
    for j in range(6):
        a = -L / 2 + 0.3 + (L - 0.6) * (j % 3) / 2
        b = -0.35 if j < 3 else 0.35
        p = P(a, b, 0.9)
        g.box((p[0], p[1], 0.97), (0.7, 0.5, 0.14), "tw_wood", yaw=yaw, bottom=False)
        for q in range(4):
            octa(g, p + np.array([float(rng.uniform(-0.25, 0.25)), float(rng.uniform(-0.15, 0.15)), 0.18]), 0.1, produce[(j + q) % 2], h=0.08)
    for j in range(3):
        p = P(-L / 2 + 0.5 + j * 0.8, W / 2 + 0.6, 0)
        box(g, p[0] - 0.3, p[1] - 0.25, 0, p[0] + 0.3, p[1] + 0.25, 0.4, "tw_wood", col=tone(rng, 0.1))


# ------------------------------------------------------------------ roads and street furniture

def crossing():
    """A level crossing: rail along X, road along Y. Timber planks between and beside the rails over the road's 6 m
    (top at the rail head, flangeways open), gravel ramps from the ground up to the planking either side of the track,
    white gates folded back along the line on both sides with red targets and lamps, and a warning post each way."""
    g = C.Geo()
    rng = np.random.default_rng(181)
    rail_top = 0.535
    head_in, head_out = 0.83 - 0.031 - 0.045, 0.83 + 0.031 + 0.03     # flangeway inside the rails, a gap outside
    x0, x1 = -3.0, 3.0
    zt = rail_top - 0.005
    bands_y = [(-head_in, head_in), (head_out, 1.65), (-1.65, -head_out)]
    for (y0, y1) in bands_y:
        n = max(1, int((y1 - y0) / 0.24))
        for i in range(n):
            a, b = y0 + (y1 - y0) * i / n + 0.008, y0 + (y1 - y0) * (i + 1) / n - 0.008
            box(g, x0, a, zt - 0.2, x1, b, zt, "rd_plank", col=tone(rng, 0.06))
    for (y0, y1) in bands_y:
        for xx in (x0, x1):
            pass
    # ramps either side: from the planking down to the ground over 2 m (the road strip continues beyond)
    for sg in (-1, 1):
        ya, yb = sg * 1.65, sg * 3.9
        pts = [(x0, ya, zt), (x1, ya, zt), (x1, yb, 0.02), (x0, yb, 0.02)]
        opoly(g, pts, "rd_gravel", UP)
        for xx, sx in ((x0, -1), (x1, 1)):
            opoly(g, [(xx, ya, zt), (xx, yb, 0.02), (xx, yb, -0.1), (xx, ya, -0.1)], "rd_gravel", V(sx, 0, 0), col=(0.8, 0.8, 0.8))
        # timber edging along the ramp's sides
        for xx in (x0 - 0.1, x1 + 0.1):
            bar(g, (xx, ya, zt - 0.05), (xx, yb, 0.0), 0.2, 0.14, "rd_plank")
    # gate posts at the road's corners; the gates themselves are their own parts (rd_crossing_gate_l/_r, hinged at
    # (+-GATE_HINGE[0], +-GATE_HINGE[1])), so the game can swing them across the road when a train comes
    for sx in (-1, 1):
        for sy in (-1, 1):
            px, py = sx * 3.35, sy * 2.9
            box(g, px - 0.14, py - 0.14, 0, px + 0.14, py + 0.14, 1.75, "rd_white")
            g.lathe([(0.16, 1.75), (0.0, 1.95)], "rd_white", axis="z", center=(px, py, 0), n=8, cap0=True, cap1=False, smooth=False)
            # lineside fence from the post outwards
            for k in range(2):
                bar(g, (px + sx * 0.14, py, 0.5 + 0.45 * k), (px + sx * 4.6, py, 0.5 + 0.45 * k), 0.05, 0.08, "tw_wood")
            box(g, px + sx * 4.6 - 0.06, py - 0.06, 0, px + sx * 4.6 + 0.06, py + 0.06, 1.2, "tw_wood")
    # warning posts on the road's approach
    for sy in (-1, 1):
        px, py = 3.9, sy * 6.2
        box(g, px - 0.06, py - 0.06, 0, px + 0.06, py + 0.06, 2.4, "rd_white")
        c = np.array([px, py, 2.2])
        disc(g, c + V(0, sy, 0) * 0.07, V(0, sy, 0), 0.32, "rd_red", k=12)
        disc(g, c + V(0, sy, 0) * 0.075, V(0, sy, 0), 0.26, "rd_white", k=12)
    return g


GATE_HINGE = (3.2, 2.9)     # in rd_crossing's frame: hinges at (+-3.2, +-2.9), on the road side of the posts
GATE_LEN = 3.0


def crossing_gate(sx):
    """One crossing gate as its own part, pivot at its hinge on the ground. _r (sx = 1): the leaf runs along +X from
    the hinge; _l (sx = -1): along -X. Closed it lies across the road (rd_crossing's frame: _r at the hinges x = -3.2,
    _l at x = 3.2, yaw 0, the two leaves meeting 0.4 m short of the road's middle); open the game turns it 90 degrees
    about the hinge so it stands along the road's edge, pointing away from the track."""
    g = C.Geo()
    gate(g, 0.0, 0.0, sx, GATE_LEN)
    return g


def gate(g, x, y, sx, ln):
    """A five-bar crossing gate hinged at (x, y), running along +-X (sx) at y, with a red target in the middle."""
    x1 = x + sx * ln
    for k in range(5):
        z = 0.35 + k * 0.28
        bar(g, (x, y, z), (x1, y, z), 0.05, 0.07, "rd_white")
    for t in (0.0, 0.5, 1.0):
        xx = x + sx * ln * t
        box(g, xx - 0.05, y - 0.03, 0.3, xx + 0.05, y + 0.03, 1.55, "rd_white")
    bar(g, (x, y, 0.35), (x1, y, 1.47), 0.04, 0.06, "rd_white")
    c = np.array([x + sx * ln * 0.5, y, 1.0])
    for sy in (-1, 1):
        disc(g, c + V(0, sy, 0) * 0.04, V(0, sy, 0), 0.3, "rd_red", k=12)
    box(g, x + sx * 0.1 - 0.1, y - 0.1, 1.55, x + sx * 0.1 + 0.1, y + 0.1, 1.8, "tw_iron")


def rd_lamp():
    g = C.Geo()
    street_lamp(g, 0.0, 0.0)
    return g


def rd_signpost():
    """A white fingerpost with three arms and a ball finial on a stone base."""
    g = C.Geo()
    box(g, -0.25, -0.25, 0, 0.25, 0.25, 0.25, "tw_dressing")
    box(g, -0.07, -0.07, 0.25, 0.07, 0.07, 2.9, "rd_white")
    ico(g, (0, 0, 3.0), 0.12, "rd_white")
    for (ang, z) in ((0.0, 2.6), (math.pi * 0.55, 2.35), (math.pi * 1.15, 2.1)):
        d = np.array([math.cos(ang), math.sin(ang), 0.0])
        a, b = d * 0.07, d * 1.0
        bar(g, a + UP * z, b + UP * z, 0.04, 0.18, "rd_white")
        tip = d * 1.08 + UP * z
        n = np.cross(UP, d)
        opoly(g, [b + UP * (z - 0.09) + n * 0.02, b + UP * (z + 0.09) + n * 0.02, tip + n * 0.02], "rd_white", n)
        opoly(g, [b + UP * (z - 0.09) - n * 0.02, b + UP * (z + 0.09) - n * 0.02, tip - n * 0.02], "rd_white", -n)
        bar(g, a + d * 0.1 + UP * z + n * 0.025, b - d * 0.05 + UP * z + n * 0.025, 0.005, 0.09, "tw_iron")
        bar(g, a + d * 0.1 + UP * z - n * 0.025, b - d * 0.05 + UP * z - n * 0.025, 0.005, 0.09, "tw_iron")
    return g


def rd_trough():
    """A stone horse trough with water and an iron pump at one end."""
    g = C.Geo()
    trough_at(g, 0.0, 0.0, 0.0)
    cyl(g, (1.25, 0, 0), (1.25, 0, 1.35), 0.1, "tw_iron", n=8)
    g.lathe([(0.13, 1.35), (0.13, 1.45), (0.0, 1.6)], "tw_iron", axis="z", center=(1.25, 0, 0), n=8)
    bar(g, (1.25, 0, 1.0), (0.95, 0, 0.85), 0.05, 0.05, "tw_iron")
    bar(g, (1.25, 0, 1.4), (1.75, 0, 1.15), 0.04, 0.04, "tw_iron")
    return g


def cart(g, x, y, yaw, rng, hay=False):
    """A two-wheeled farm cart, its shafts resting on the ground."""
    c, s = math.cos(yaw), math.sin(yaw)
    P = lambda a, b, z: np.array([x + a * c - b * s, y + a * s + b * c, z])
    L, W, zb = 2.6, 1.5, 0.95
    bed = P(0, 0, zb)
    g.box((bed[0], bed[1], zb), (L, W, 0.08), "tw_wood", yaw=yaw, bottom=True)
    for sb in (-1, 1):
        p = P(0, sb * W / 2, zb + 0.25)
        g.box((p[0], p[1], p[2]), (L, 0.05, 0.42), "tw_wood", yaw=yaw, bottom=False, col=(0.9, 0.9, 0.9))
    for sa in (-1, 1):
        p = P(sa * L / 2, 0, zb + 0.25)
        g.box((p[0], p[1], p[2]), (0.05, W, 0.42), "tw_wood", yaw=yaw, bottom=False, col=(0.9, 0.9, 0.9))
    for sb in (-1, 1):
        hub = P(0, sb * (W / 2 + 0.12), 0.62)
        ax = P(0, sb, 0) - P(0, 0, 0)
        ring_n = 14
        pts = []
        u = np.array([c, s, 0.0])
        for k in range(ring_n):
            a = 2 * math.pi * k / ring_n
            pts.append(hub + u * math.cos(a) * 0.6 + UP * math.sin(a) * 0.6)
        for k in range(ring_n):
            bar(g, pts[k], pts[(k + 1) % ring_n], 0.07, 0.07, "tw_wood")
        for k in range(0, ring_n, 2):
            bar(g, hub, pts[k], 0.03, 0.03, "tw_wood")
        cyl(g, hub - ax * 0.08, hub + ax * 0.08, 0.09, "tw_iron", n=6)
    for sb in (-1, 1):
        bar(g, P(L / 2 - 0.2, sb * 0.55, zb - 0.05), P(L / 2 + 2.0, sb * 0.6, 0.05), 0.07, 0.07, "tw_wood")
    if hay:
        p = P(0, 0, zb + 0.3)
        ico(g, p + UP * 0.2, 1.0, "tw_hay", squash=0.55, rng=rng, jitter=0.1, sub=1)


def rd_milestone():
    """A milestone at the lane's edge (day 2026-11-22): a dressed stone with a rounded head and a pale painted face
    towards the road (+X), 0.75 m high; pivot at its base."""
    g = C.Geo()
    box(g, -0.14, -0.22, 0.0, 0.14, 0.22, 0.55, "tw_stone")
    g.lathe([(0.22, 0.0), (0.2, 0.08), (0.12, 0.16), (0.0, 0.2)], "tw_stone", axis="x", center=(0.0, 0.0, 0.55), n=10, cap0=False, cap1=False, smooth=False)
    box(g, 0.14, -0.17, 0.12, 0.16, 0.17, 0.5, "tw_dressing")
    for z in (0.22, 0.32, 0.42):
        box(g, 0.16, -0.1, z, 0.165, 0.1, z + 0.035, "tw_iron")
    return g


def rd_cart():
    g = C.Geo()
    cart(g, 0.0, 0.0, 0.0, np.random.default_rng(191), hay=True)
    return g


# ------------------------------------------------------------------ rocks

def boulder(g, c, size, rng, flat=0.65, col=(1, 1, 1), sub=1):
    """A lumpy boulder: an icosphere pushed out of round by a few smooth bumps, flattened, sunk a little."""
    t = (1 + 5 ** 0.5) / 2
    base = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    fs = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
          (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    vs = [np.array(v, float) / np.linalg.norm(v) for v in base]
    cache = {}

    def mid(a, b):
        k = (min(a, b), max(a, b))
        if k not in cache:
            m = vs[a] + vs[b]
            vs.append(m / np.linalg.norm(m))
            cache[k] = len(vs) - 1
        return cache[k]
    for _ in range(sub):
        nf = []
        for a, b, cc in fs:
            ab, bc, ca = mid(a, b), mid(b, cc), mid(cc, a)
            nf += [(a, ab, ca), (b, bc, ab), (cc, ca, bc), (ab, bc, ca)]
        fs = nf
    bumps = [(rng.normal(size=3), float(rng.uniform(0.1, 0.3))) for _ in range(5)]
    planes = [(rng.normal(size=3), float(rng.uniform(0.55, 0.85))) for _ in range(7)]      # flat cut faces: a split, angular stone
    sx, sy = size * float(rng.uniform(0.8, 1.2)), size * float(rng.uniform(0.7, 1.0))
    yaw = float(rng.uniform(0, 2 * math.pi))
    cs, sn = math.cos(yaw), math.sin(yaw)
    idx = []
    for v in vs:
        r = 1.0
        for d, a in bumps:
            d = d / np.linalg.norm(d)
            r += a * max(0.0, float(np.dot(v, d))) ** 3
        p = v * r
        for d, k in planes:
            d = d / np.linalg.norm(d)
            e = float(np.dot(p, d))
            if e > k:
                p = p - d * (e - k)
        x, y, z = p[0] * sx, p[1] * sy, p[2] * size * flat
        z = max(z, -size * flat * 0.35)
        q = np.array([c[0] + x * cs - y * sn, c[1] + x * sn + y * cs, c[2] + z])
        idx.append(g.vert(q))
    nv = len(idx)
    for f in fs:
        pts = [np.array(g.v[idx[i]]) for i in f]
        top = float(np.mean([p[2] for p in pts]) - c[2]) / max(size * flat, 1e-3)
        n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
        nz = n[2] / (np.linalg.norm(n) + 1e-9)
        # lichen as colour only: warm yellow-green on the tops, a little darker at the foot
        k = 0.82 + 0.25 * max(0.0, top)
        lich = 1.0 if nz < 0.55 or rng.uniform() > 0.35 else 0.0
        cc = (col[0] * k * (1.0 + 0.06 * lich), col[1] * k * (1.0 + 0.10 * lich), col[2] * k * (1.0 - 0.10 * lich))
        g.face([idx[i] for i in f], "sc_rock", col=cc, smooth=False)
    del nv


def tuft(g, x, y, rng, h=0.5, slot="sc_grass", n=5):
    """A clump of grass blades: thin leaning triangles round a point."""
    for i in range(n):
        a = 2 * math.pi * i / n + float(rng.uniform(-0.3, 0.3))
        lean = float(rng.uniform(0.15, 0.35)) * h
        hh = h * float(rng.uniform(0.7, 1.1))
        d = np.array([math.cos(a), math.sin(a), 0])
        side = np.cross(UP, d) * 0.05
        base = np.array([x, y, 0.0]) + d * 0.04
        tip = base + d * lean + UP * hh
        col = hue(rng, 0.08)
        g.poly([base - side, base + side, tip], slot, col=col)
        g.poly([base + side, base - side, tip], slot, col=col)


def fern(g, x, y, rng, s=0.8):
    for i in range(6):
        a = 2 * math.pi * i / 6 + float(rng.uniform(-0.2, 0.2))
        d = np.array([math.cos(a), math.sin(a), 0])
        side = np.cross(UP, d)
        base = np.array([x, y, 0.05])
        mid = base + d * 0.45 * s + UP * 0.45 * s
        tip = base + d * 0.95 * s + UP * 0.25 * s
        col = hue(rng, 0.07)
        for (p, q, w) in ((base, mid, 0.18 * s), (mid, tip, 0.12 * s)):
            pts = [p + side * w * 0.3, q + side * w, q - side * w, p - side * w * 0.3]
            opoly(g, pts, "sc_fern", UP, col=col)
            opoly(g, pts, "sc_fern", -UP, col=col)


def rock_cluster(seed, big, n_mid, n_small, spread, warm):
    """A cluster: big boulders leaning together near the middle, mid stones round them, small stones scattered, grass
    tufts and ferns in the gaps; all within a 12 m circle."""
    g = C.Geo()
    rng = np.random.default_rng(seed)
    col_a = (1.0, 0.98, 0.95) if not warm else (1.07, 1.0, 0.9)
    tint = lambda: tuple(x * float(rng.uniform(0.86, 1.06)) for x in col_a)
    centres = []
    for i, size in enumerate(big):
        a = float(rng.uniform(0, 2 * math.pi))
        r = 0 if i == 0 else float(rng.uniform(0.5, 0.9)) * (big[0] + size) * 0.75
        c = (math.cos(a) * r, math.sin(a) * r, -size * 0.12)
        centres.append(c)
        boulder(g, c, size, rng, flat=float(rng.uniform(0.75, 1.0)), sub=2, col=tint())
    for i in range(n_mid + n_small):
        mid = i < n_mid
        size = float(rng.uniform(0.6, 1.15)) if mid else float(rng.uniform(0.18, 0.4))
        a = float(rng.uniform(0, 2 * math.pi))
        r = float(rng.uniform(big[0] * 0.9, spread * (0.75 if mid else 1.0)))
        c = (math.cos(a) * r, math.sin(a) * r, -size * 0.15)
        boulder(g, c, size, rng, flat=float(rng.uniform(0.6, 0.9)), sub=1 if mid else 0, col=tint())
    for i in range(12):
        a = float(rng.uniform(0, 2 * math.pi))
        r = float(rng.uniform(big[0] * 0.8, spread * 0.9))
        tuft(g, math.cos(a) * r, math.sin(a) * r, rng, h=float(rng.uniform(0.35, 0.65)))
    for i in range(4):
        a = float(rng.uniform(0, 2 * math.pi))
        r = float(rng.uniform(big[0] * 0.8, spread * 0.7))
        fern(g, math.cos(a) * r, math.sin(a) * r, rng, s=float(rng.uniform(0.6, 1.0)))
    return g


def sc_rock(which):
    return {"a": lambda: rock_cluster(201, [2.4, 1.8, 1.4], 10, 14, 6.0, False),
            "b": lambda: rock_cluster(202, [3.0, 1.6], 9, 12, 5.6, True),
            "c": lambda: rock_cluster(203, [1.9, 1.7, 1.4, 1.1], 9, 14, 6.0, False),
            "d": lambda: rock_cluster(204, [1.6, 1.3], 12, 16, 6.2, True)}[which]()


# ------------------------------------------------------------------ the town's fabric (day 2026-11-22, town-look)
# The free flat tiles inside a town (behind and between houses, gaps on a street) are no longer bare meadow: the game
# lays one of these on them by the tile's hash (WbWorld.cpp, PlotKind). Drawn only, no rule. Each covers its 16 x 16 m
# tile, pivot at the tile's centre on the ground; +X faces the road or the house it backs onto. They carry no building
# taller than a shed (a house's tile stays the tallest thing), keep 0.4 m in from the tile's edges, and draw on the
# land's own grass (no lawn slab: the meadow shows between beds and paths).

# glass is drawn opaque in the game (docs: glass is opaque in Unreal): a greenhouse's panes as a pale grey-green sheen
C.PALETTE["tw_glasshouse"] = ((0.58, 0.63, 0.60), 0.25, 0.0)


def cold_frame(g, x, y, yaw=0.0):
    c, s = math.cos(yaw), math.sin(yaw)
    g.box((x, y, 0.2), (1.2, 0.8, 0.4), "tw_board", yaw=yaw)
    g.box((x, y, 0.43), (1.1, 0.7, 0.05), "tw_glasshouse", yaw=yaw)


def water_butt(g, x, y):
    barrel(g, x, y, h=0.95, r=0.32, slot="tw_wood")


def compost(g, x, y, rng):
    for k in range(3):
        g.box((x + 0.62 * (k - 1), y - 0.45, 0.35), (0.06, 0.06, 0.7), "tw_wood")
    for z in (0.15, 0.4, 0.62):
        bar(g, (x - 0.9, y - 0.45, z), (x + 0.9, y - 0.45, z), 0.03, 0.12, "tw_wood")
    ico(g, (x, y + 0.05, 0.25), 0.62, "tw_soil", col=tone(rng, 0.08), squash=0.55, rng=rng, jitter=0.1)


def beehive(g, x, y, rng):
    g.box((x, y, 0.22), (0.5, 0.5, 0.44), "tw_wood")
    for k in range(3):
        g.box((x, y, 0.5 + k * 0.17), (0.48 - k * 0.0, 0.48, 0.15), "tw_fence", col=tone(rng, 0.04))
    opoly(g, [(x - 0.32, y - 0.32, 1.0), (x + 0.32, y - 0.32, 1.0), (x + 0.32, y + 0.32, 1.0), (x - 0.32, y + 0.32, 1.0)], "tw_lead", UP)
    g.box((x, y, 1.06), (0.3, 0.3, 0.12), "tw_lead")


def hen_house(g, x, y, rng):
    box(g, x - 0.8, y - 0.6, 0.35, x + 0.8, y + 0.6, 1.25, "tw_board")
    for sx in (-0.7, 0.7):
        for sy in (-0.5, 0.5):
            box(g, x + sx - 0.05, y + sy - 0.05, 0, x + sx + 0.05, y + sy + 0.05, 0.4, "tw_wood")
    lean_to(g, x - 0.8, x + 0.8, y - 0.6, y + 0.6, 1.25, 1.6, "-x", "tw_lead", over=0.15, thick=0.06)
    bar(g, (x + 0.8, y, 0.0), (x + 1.6, y, 0.35), 0.3, 0.04, "tw_wood")
    for k in range(5):
        a = float(rng.uniform(0, 2 * math.pi)); r = float(rng.uniform(1.4, 3.0))
        hx, hy = x + math.cos(a) * r, y + math.sin(a) * r
        ico(g, (hx, hy, 0.2), 0.16, "tw_cloth" if k % 2 else "tw_board", squash=0.85, rng=rng)
        octa(g, (hx + 0.14, hy, 0.33), 0.06, "tw_cloth_r", h=0.05)


def greenhouse(g, x0, y0, x1, y1, h=2.1):
    box(g, x0, y0, 0, x1, y1, 0.5, "tw_brick")
    for xx in np.linspace(x0, x1, 5):
        for yy in (y0, y1):
            box(g, xx - 0.03, yy - 0.03, 0.5, xx + 0.03, yy + 0.03, h, "tw_trim")
    xc = (x0 + x1) / 2
    for yy0, yy1 in ((y0, y1),):
        opoly(g, [(x0, yy0, h), (x0, yy1, h), (xc, yy1, h + 0.7), (xc, yy0, h + 0.7)], "tw_glasshouse", V(-1, 0, 1))
        opoly(g, [(x1, yy0, h), (xc, yy0, h + 0.7), (xc, yy1, h + 0.7), (x1, yy1, h)], "tw_glasshouse", V(1, 0, 1))
    for xx in (x0, x1):
        opoly(g, [(xx, y0, 0.5), (xx, y1, 0.5), (xx, y1, h), (xx, y0, h)], "tw_glasshouse", V(1 if xx == x1 else -1, 0, 0))
    for yy in (y0, y1):
        opoly(g, [(x0, yy, 0.5), (x1, yy, 0.5), (x1, yy, h), (xc, yy, h + 0.7), (x0, yy, h)], "tw_glasshouse", V(0, 1 if yy == y1 else -1, 0))
    bar(g, (xc, y0, h + 0.72), (xc, y1, h + 0.72), 0.06, 0.06, "tw_trim")


def lawn_path(g, pts, w=0.8, slot="tw_path"):
    for a, b in zip(pts[:-1], pts[1:]):
        x0, x1 = sorted((a[0], b[0])); y0, y1 = sorted((a[1], b[1]))
        path(g, x0 - w / 2, y0 - w / 2, x1 + w / 2, y1 + w / 2, slot)


def plot_gardens_a():
    """Two long back gardens side by side (the backs of the houses on the next street): a paling between them, a hedge
    at the far end; in each a path down the middle, vegetables, a fruit tree, a shed or a cold frame, washing."""
    g = C.Geo()
    rng = np.random.default_rng(301)
    paling(g, (-7.4, 0.0), (7.4, 0.0), h=1.2)
    hedge(g, (-7.6, -7.4), (-7.6, 7.4), rng=rng, h=1.5)
    for sy in (-1, 1):
        lawn_path(g, [(7.4, sy * 4.0), (-6.6, sy * 4.0)], w=0.7)
        veg_bed(g, -6.6, sy * 1.0 if sy > 0 else -3.3, -1.8, sy * 3.3 if sy > 0 else -1.0, rng, along="x")
        veg_bed(g, -6.6, sy * 4.7 if sy > 0 else -7.0, -3.0, sy * 7.0 if sy > 0 else -4.7, rng, along="x")
        flower_border(g, 2.0, sy * 6.6 if sy > 0 else -7.1, 6.8, sy * 7.1 if sy > 0 else -6.6, rng)
    fruit_tree(g, 1.0, -5.6, 1.0, rng)
    fruit_tree(g, 4.6, 2.7, 0.85, rng, blossom=True)
    shed(g, -1.2, 5.0, 0.8, 7.0, 2.0, door_side="+x", slope_to="-x")
    cold_frame(g, 0.2, -2.4)
    water_butt(g, 1.2, 4.6)
    washing(g, (5.5, -1.0), (5.5, -6.2), rng)
    washing(g, (1.6, 1.2), (6.6, 1.2), rng)
    compost(g, -6.2, -5.6, rng)
    return g


def plot_gardens_b():
    """One large garden: lawn round a flower bed, a greenhouse, fruit trees, a summer bench, a hedge along two sides."""
    g = C.Geo()
    rng = np.random.default_rng(302)
    hedge(g, (-7.6, -7.4), (-7.6, 7.4), rng=rng, h=1.6)
    hedge(g, (-7.2, 7.6), (7.2, 7.6), rng=rng, h=1.3)
    paling(g, (-7.3, -7.6), (7.3, -7.6), h=1.0)
    lawn_path(g, [(7.4, -0.5), (1.2, -0.5), (1.2, -4.8), (-5.0, -4.8)], w=0.8, slot="tw_flags")
    lawn_path(g, [(1.2, -0.5), (-4.6, -0.5)], w=0.7)
    # a round bed in the lawn
    for k in range(9):
        a = k / 9 * 2 * math.pi
        shrub(g, 4.0 + math.cos(a) * 1.0, 3.4 + math.sin(a) * 1.0, 0.32, rng, slot="tw_veg", flowers=("tw_flower_r", "tw_flower_y", "tw_flower_p", "tw_flower_w")[k % 4])
    shrub(g, 4.0, 3.4, 0.45, rng, flowers="tw_flower_p")
    greenhouse(g, -6.6, 1.2, -2.6, 4.2)
    veg_bed(g, -6.6, -3.9, -2.0, -1.4, rng, along="x")
    fruit_tree(g, -1.4, 5.8, 1.1, rng)
    fruit_tree(g, 5.6, -5.0, 0.95, rng, blossom=True)
    fruit_tree(g, -5.6, -6.4, 0.9, rng)
    bench(g, 0.8, 6.6, 0.0)
    flower_border(g, -6.9, 5.4, -3.5, 6.9, rng)
    shrub(g, 6.6, 6.4, 0.6, rng)
    shrub(g, 6.7, -1.9, 0.5, rng, flowers="tw_flower_w")
    water_butt(g, -2.3, 4.6)
    return g


def plot_allot():
    """Allotments: two rows of plots with grass paths between, each dug and planted differently; small sheds, water
    butts, bean rows, a compost heap; a low post-and-rail fence round, a gate at +X."""
    g = C.Geo()
    rng = np.random.default_rng(303)
    rail_fence(g, (7.5, -7.5), (7.5, 7.5), h=1.0, gaps=((6.8, 8.6),))
    rail_fence(g, (-7.5, -7.5), (7.5, -7.5), h=1.0)
    rail_fence(g, (-7.5, 7.5), (7.5, 7.5), h=1.0)
    rail_fence(g, (-7.5, -7.5), (-7.5, 7.5), h=1.0)
    lawn_path(g, [(7.4, 0.0), (-7.0, 0.0)], w=1.0)
    for i, (ya, yb) in enumerate(((-7.0, -0.7), (0.7, 7.0))):
        for j, (xa, xb) in enumerate(((-7.0, -2.9), (-2.3, 1.8), (2.4, 6.9))):
            if (i, j) == (1, 0):
                shed(g, -6.6, 4.6, -4.8, 6.6, 1.9, door_side="+x", slope_to="-x")
                veg_bed(g, xa, ya, xb, 4.0, rng, along="x")
                continue
            if (i, j) == (0, 2):
                veg_bed(g, xa, ya, xb, -3.6, rng, along="y")
                compost(g, 4.6, -1.9, rng)
                continue
            veg_bed(g, xa, ya, xb, yb, rng, along="y" if (i + j) % 2 else "x")
    shed(g, 3.0, -7.0, 4.6, -5.4, 1.8, door_side="+x", slope_to="-x")
    for (x, y) in ((-2.6, 1.2), (2.1, -1.2), (6.8, 1.4)):
        water_butt(g, x, y)
    cold_frame(g, -0.4, -1.6)
    return g


def plot_orchard():
    """A small orchard in long grass: fruit trees loosely in rows (some in blossom, two gaps), a hen house with hens,
    three beehives, a hedge round, a field gate at +X."""
    g = C.Geo()
    rng = np.random.default_rng(304)
    hedge(g, (-7.6, -7.4), (-7.6, 7.4), rng=rng, h=1.4)
    hedge(g, (-7.2, -7.6), (7.2, -7.6), rng=rng, h=1.3)
    rail_fence(g, (-7.2, 7.5), (7.2, 7.5), h=1.1)
    rail_fence(g, (7.5, -7.3), (7.5, 7.3), h=1.1, gaps=((5.9, 8.9),))
    skip = {(0, 2), (2, 1), (1, 0)}
    for i, x in enumerate((-5.0, -0.6, 3.9)):
        for j, y in enumerate((-4.8, 0.2, 5.0)):
            if (i, j) in skip:
                continue
            fruit_tree(g, x + float(rng.uniform(-1.1, 1.1)), y + float(rng.uniform(-1.0, 1.0)), float(rng.uniform(0.85, 1.35)), rng,
                       blossom=bool((i + j) % 3 == 0), apples=bool((i + j) % 3 == 1))
    hen_house(g, 4.4, 0.4, rng)
    for k in range(3):
        beehive(g, -6.6, -2.0 + k * 1.3, rng)
    lawn_path(g, [(7.4, 2.4), (5.6, 2.4)], w=0.8)
    return g


def plot_yard():
    """A working yard where houses stand close: a strip of setts and packed earth towards the street, a lean-to store
    against a low brick wall at the back, a cart, barrels, a woodpile, a trough; grass, a fruit tree and washing behind."""
    g = C.Geo()
    rng = np.random.default_rng(305)
    ground_slab(g, 1.6, -7.6, 7.6, 2.4, 0.06, "tw_setts")
    ground_slab(g, -3.6, -6.8, 1.6, 0.8, 0.055, "tw_path")
    low_wall(g, (-7.6, -7.6), (-7.6, 7.6), h=1.4, t=0.35, slot="tw_brick", coping="tw_dressing")
    hedge(g, (-7.2, 7.6), (7.2, 7.6), rng=rng, h=1.3)
    shed(g, -7.2, -7.2, -4.4, -1.6, 2.4, door_side="+x", wall="tw_board", roof_slot="tw_slate", slope_to="-x")
    cart(g, 3.6, -3.0, 0.5, rng, hay=True)
    for (x, y) in ((-1.4, 0.2), (-0.8, 0.8), (-1.6, 1.0)):
        barrel(g, x, y)
    woodpile(g, -3.2, -7.0, 0.0, rng, ln=2.2)
    trough_at(g, 6.6, -6.6, 0.0)
    fruit_tree(g, -4.6, 4.6, 1.15, rng)
    fruit_tree(g, 2.4, 5.6, 0.95, rng, blossom=True)
    veg_bed(g, -6.8, 1.2, -2.6, 3.2, rng, along="x")
    washing(g, (-1.8, 3.4), (-1.8, 7.0), rng)
    return g


def plot_paddock():
    """A paddock at the town's edge: a post-and-rail fence round with a gate at +X, an open field shelter, a trough, a
    hay rack, a haystack, two old fruit trees in long grass."""
    g = C.Geo()
    rng = np.random.default_rng(307)
    rail_fence(g, (7.5, -7.4), (7.5, 7.4), h=1.2, gaps=((1.0, 4.0),))
    rail_fence(g, (-7.5, -7.4), (7.5, -7.4), h=1.2)
    rail_fence(g, (-7.5, 7.4), (7.5, 7.4), h=1.2)
    hedge(g, (-7.6, -7.2), (-7.6, 7.2), rng=rng, h=1.5)
    # the shelter: three walls of boards, open to +X, a lean-to roof
    walls(g, -6.8, -3.6, 1.0, 6.6, 0, 2.3, "tw_board", skip=("+x",))
    lean_to(g, -6.8, -3.6, 1.0, 6.6, 2.3, 2.9, "-x", "tw_lead", over=0.3)
    trough_at(g, 2.0, 5.8, 0.0)
    box(g, -3.0, -1.0, 0.0, -2.9, 1.0, 1.4, "tw_wood")
    hay_stack(g, -4.6, -4.4, rng)
    fruit_tree(g, 3.8, -4.4, 1.4, rng)
    fruit_tree(g, -1.0, -5.8, 1.25, rng, apples=False)
    lawn_path(g, [(7.4, 2.5), (2.6, 2.5)], w=0.9)
    return g


def plot_green():
    """The village green: grass with paths crossing to a pump, benches round where the game stands a big old tree
    (flora-3's oak, PlotTree in WbWorld.cpp, at (-2.5, 2.0)), a duck pond, a low post-and-chain edge along the road, a
    lamp, a notice board."""
    g = C.Geo()
    rng = np.random.default_rng(306)
    lawn_path(g, [(7.5, -3.6), (2.5, -3.6), (-7.5, -3.6)], w=1.2)
    lawn_path(g, [(2.5, -3.6), (2.5, 7.5)], w=1.0)
    # the pump on a flagged base
    ground_slab(g, 1.6, -4.5, 3.4, -2.7, 0.08, "tw_flags")
    cyl(g, (2.5, -3.6, 0.08), (2.5, -3.6, 1.6), 0.13, "tw_iron", n=8)
    g.box((2.5, -3.6, 1.7), (0.3, 0.3, 0.2), "tw_iron")
    bar(g, (2.5, -3.6, 1.5), (2.5, -2.8, 1.25), 0.05, 0.05, "tw_iron")
    bar(g, (2.5, -3.6, 1.65), (2.0, -3.6, 2.1), 0.04, 0.04, "tw_iron")
    g.lathe([(0.5, 0.0), (0.5, 0.35), (0.4, 0.35), (0.4, 0.1)], "tw_stone", axis="z", center=(2.5, -2.6, 0), n=10, cap0=False, cap1=False, smooth=False)
    # benches round the tree
    for a in (0.6, 2.3, 4.0):
        bench(g, -2.5 + math.cos(a) * 2.6, 2.0 + math.sin(a) * 2.6, a + math.pi / 2, ln=1.5)
    # the pond with reeds and ducks
    cx, cy = -4.6, -6.0
    g.lathe([(2.05, 0.01), (1.75, 0.07)], "tw_path", axis="z", center=(cx, cy, 0), n=18, cap0=False, cap1=False)
    g.lathe([(1.78, 0.05), (0.0, 0.05)], "tw_water", axis="z", center=(cx, cy, 0), n=18, cap0=False, cap1=False)
    for k in range(9):
        a = float(rng.uniform(0, 2 * math.pi))
        ico(g, (cx + math.cos(a) * 1.8, cy + math.sin(a) * 1.8, 0.25), 0.25, "tw_veg", col=hue(rng, 0.1), squash=2.2, rng=rng, jitter=0.1)
    # post and chain along the road side (+X)
    for k in range(8):
        y = -7.0 + k * 2.0
        if abs(y + 3.6) < 0.8:
            continue
        box(g, 7.3 - 0.07, y - 0.07, 0, 7.3 + 0.07, y + 0.07, 0.6, "tw_trim")
        if k < 7 and abs(y + 2.0 + 3.6) > 0.8:
            bar(g, (7.3, y, 0.5), (7.3, y + 2.0, 0.5), 0.025, 0.025, "tw_iron")
    street_lamp(g, 6.6, -2.4)
    # a notice board
    box(g, 5.8, 1.0, 0, 5.9, 1.1, 1.6, "tw_wood")
    box(g, 5.8, 2.4, 0, 5.9, 2.5, 1.6, "tw_wood")
    box(g, 5.78, 0.95, 1.0, 5.92, 2.55, 1.75, "tw_board")
    shrub(g, 6.2, 6.4, 0.7, rng)
    shrub(g, -6.6, 6.6, 0.8, rng)
    return g


# ------------------------------------------------------------------ export and review

PARTS = {
    "tw_cottage_a": cottage_a, "tw_cottage_b": cottage_b, "tw_cottage_c": cottage_c, "tw_cottage_d": cottage_d, "tw_villa": villa,
    "tw_terrace_a": terrace_a, "tw_terrace_b": terrace_b, "tw_terrace_c": terrace_c,
    "tw_shop_a": shop_a, "tw_shop_b": shop_b, "tw_inn": inn, "tw_farm_a": farm_a, "tw_farm_b": farm_b,
    "tw_church": church, "tw_townhall": townhall, "tw_square": square,
    "tw_plot_gardens_a": plot_gardens_a, "tw_plot_gardens_b": plot_gardens_b, "tw_plot_allot": plot_allot, "tw_plot_orchard": plot_orchard,
    "tw_plot_yard": plot_yard, "tw_plot_paddock": plot_paddock, "tw_green": plot_green,
    "rd_crossing": crossing, "rd_crossing_gate_l": lambda: crossing_gate(-1), "rd_crossing_gate_r": lambda: crossing_gate(1), "rd_lamp": rd_lamp, "rd_signpost": rd_signpost, "rd_trough": rd_trough, "rd_cart": rd_cart, "rd_milestone": rd_milestone,
    "sc_rock_a": lambda: sc_rock("a"), "sc_rock_b": lambda: sc_rock("b"), "sc_rock_c": lambda: sc_rock("c"), "sc_rock_d": lambda: sc_rock("d"),
}

META = {"tw_": "the tile's centre on the ground; front (door, shopfront) towards +X (the road)",
        "rd_crossing": "the tile's centre on the formation; rail along X, road along Y",
        "rd_crossing_gate": "the hinge on the ground; the leaf along +X (_r) or -X (_l)",
        "rd_": "the base on the ground", "sc_": "the cluster's centre on the ground"}


def meta_for(name):
    for k in ("rd_crossing_gate", "rd_crossing", "tw_", "rd_", "sc_"):
        if name.startswith(k):
            return {"origin": META[k]}
    return {}


def export_all(only=None):
    out = {}
    for name, fn in PARTS.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        CHIMNEYS.clear()
        g = fn()
        meta = meta_for(name)
        if CHIMNEYS:
            meta["chimneys"] = list(CHIMNEYS)
        out[name] = C.export_asset(g.to_object(name), name, meta)
    return out


_mesh_cache = {}


def mesh_data(name):
    if name not in _mesh_cache:
        ob = PARTS[name]().to_object("_" + name)
        ob.hide_render = True
        ob.hide_viewport = True
        _mesh_cache[name] = ob.data
    return _mesh_cache[name]


def put(name, x, y, z, yaw):
    import bpy
    ob = bpy.data.objects.new(name, mesh_data(name))
    ob.location = (x, y, z)
    ob.rotation_euler = (0, 0, yaw)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def hsh(*a):
    h = 2166136261
    for v in a:
        h = ((h ^ (v & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return h


# the review town on a grid of tiles: a main street along X (y = 8) with a cross street along Y at x = 4 that runs south
# into the country over a level crossing (the rail along y = 3), and a side street at x = 10. Houses: (tx, ty, kind,
# the side their road is on).
ROADS = [(x, 8) for x in range(0, 18)] + [(4, y) for y in range(0, 14) if y != 8] + [(10, y) for y in range(9, 14)]
CROSSINGS = [(4, 3)]
HOUSES = ([(x, 9, k, "-y") for x, k in ((0, "T"), (1, "T"), (2, "S"), (3, "i"), (5, "Q"), (6, "H"), (7, "s"), (8, "s"), (9, "L"), (11, "t"),
                                         (12, "t"), (13, "c"), (15, "b"))]
          + [(x, 7, k, "+y") for x, k in ((0, "t"), (1, "t"), (2, "s"), (3, "S"), (5, "C"), (6, "T"), (7, "T"), (8, "i"), (9, "S"), (11, "a"),
                                          (12, "B"), (14, "F"))]
          + [(3, 10, "s", "+x"), (3, 11, "s", "+x"), (3, 12, "b", "+x"), (3, 13, "c", "+x"), (5, 10, "t", "-x"), (5, 11, "t", "-x"), (5, 12, "a", "-x"),
             (9, 10, "b", "+x"), (11, 10, "c", "-x"), (11, 11, "a", "-x"), (9, 12, "f", "+x"), (11, 13, "F", "-x"),
             (3, 6, "a", "+x"), (5, 6, "c", "-x"), (3, 5, "b", "+x"), (5, 4, "a", "-x"), (3, 1, "F", "+x"), (5, 1, "f", "-x"), (5, 0, "b", "-x")])
ROCKS = [(14, 12), (15, 4), (12, 1), (1, 2), (16, 10), (8, 1), (13, 5)]
KINDS = {"a": "tw_cottage_a", "b": "tw_cottage_b", "c": "tw_cottage_c", "t": "tw_terrace_a", "T": "tw_terrace_b", "s": "tw_terrace_c",
         "S": "tw_shop_a", "i": "tw_shop_b", "L": "tw_inn", "F": "tw_farm_a", "f": "tw_farm_b", "B": "tw_farm_b", "C": "tw_church",
         "H": "tw_townhall", "Q": "tw_square"}
FACE_YAW = {"+x": 0.0, "+y": math.pi / 2, "-x": math.pi, "-y": -math.pi / 2}


def town_layout():
    """[(mesh, x, y, z, yaw)], road tiles {(tx, ty): sides}, crossing tiles, rock tiles."""
    rs = set(ROADS)
    roads = {}
    for (tx, ty) in ROADS:
        roads[(tx, ty)] = tuple(d for d, (dx, dy) in (("+x", (1, 0)), ("-x", (-1, 0)), ("+y", (0, 1)), ("-y", (0, -1))) if (tx + dx, ty + dy) in rs)
    parts = [(KINDS[k], (tx + 0.5) * T, (ty + 0.5) * T, 0.0, FACE_YAW[f]) for tx, ty, k, f in HOUSES]
    return parts, roads, CROSSINGS, ROCKS


def is_town_road(tx, ty):
    return (ty == 8 and tx <= 15) or (tx in (4, 10) and ty >= 8)


def road_strip_geo(roads, crossings):
    """The stand-in road strip for reviews, built the way the game is asked to draw its own (see "Measured"): 6 m of
    road along each road tile's links, joined at the centre, plus a 1.2 m verge band each side whose vertex alpha falls
    to 0 at its outer edge; UV0.x is the signed distance across from the centre line in metres. Town roads take slot
    rv_road_town (MI_RoadTown in the Unreal review), the rest rv_road (MI_Road)."""
    g = C.Geo()
    hw, vg = 3.0, 1.2
    bands = [(-hw - vg, -hw), (-hw, hw), (hw, hw + vg)]

    def strip(slot, x0, x1, cy, along_x):
        for (a, b) in bands:
            if along_x:
                pts = [(x0, cy + a, 0.03), (x1, cy + a, 0.03), (x1, cy + b, 0.03), (x0, cy + b, 0.03)]
                uvs = [(a, x0), (a, x1), (b, x1), (b, x0)]
            else:      # along Y: x0, x1 are y's, cy is the x of the centre line; across = -x so +u is the left side
                pts = [(cy - a, x0, 0.03), (cy - a, x1, 0.03), (cy - b, x1, 0.03), (cy - b, x0, 0.03)]
                uvs = [(a, x0), (a, x1), (b, x1), (b, x0)]
            if np.dot(normal_of(pts), UP) < 0:
                pts, uvs = pts[::-1], uvs[::-1]
            g.poly(pts, slot, uvs=uvs)
    for (tx, ty), sides in roads.items():
        cx, cy = (tx + 0.5) * T, (ty + 0.5) * T
        slot = "rv_road_town" if is_town_road(tx, ty) else "rv_road"
        ax = any(d in sides for d in ("+x", "-x"))
        ay = any(d in sides for d in ("+y", "-y"))
        if ax and not ay:
            strip(slot, cx - T / 2 if "-x" in sides else cx - hw, cx + T / 2 if "+x" in sides else cx + hw, cy, True)
        elif ay and not ax:
            strip(slot, cy - T / 2 if "-y" in sides else cy - hw, cy + T / 2 if "+y" in sides else cy + hw, cx, False)
        else:
            g.poly([(cx - hw, cy - hw, 0.031), (cx + hw, cy - hw, 0.031), (cx + hw, cy + hw, 0.031), (cx - hw, cy + hw, 0.031)], slot,
                   uvs=[(0, 0)] * 4)
            if "+x" in sides:
                strip(slot, cx + hw, cx + T / 2, cy, True)
            if "-x" in sides:
                strip(slot, cx - T / 2, cx - hw, cy, True)
            if "+y" in sides:
                strip(slot, cy + hw, cy + T / 2, cx, False)
            if "-y" in sides:
                strip(slot, cy - T / 2, cy - hw, cx, False)
    return g


def road_alpha(ob):
    """Vertex alpha from the across-distance in UV0.x: 1 on the 6 m road, 0 at the verge's outer edge."""
    me = ob.data
    uv = me.uv_layers[0].data
    col = me.color_attributes["Col"].data
    for i in range(len(col)):
        u = abs(uv[i].uv[0])
        c = col[i].color
        col[i].color = (c[0], c[1], c[2], 1.0 if u <= 3.01 else 0.0)


LAYOUT = []
# name, target (tiles), tiles across, yaw of the view (the same in art/unreal/world_review.py)
SHOTS_T = [("world_centre_12", (5.5, 8.5), 12, -30.0), ("world_village_12", (10.5, 10.5), 12, -30.0), ("world_hamlet_12", (4.5, 3.5), 12, -30.0),
           ("world_town_30", (8.0, 7.0), 30, -30.0), ("world_town_60", (8.0, 7.0), 60, -30.0), ("world_church_5", (5.5, 7.5), 5, -30.0),
           ("world_street_5", (2.0, 8.5), 5, -60.0), ("world_crossing_4", (4.5, 3.5), 4, -30.0)]
SHOTS = [(n, (x * T, y * T, 2.0), w * T, yaw) for n, (x, y), w, yaw in SHOTS_T if w < 60]


def put_logged(name, x, y, z, yaw):
    LAYOUT.append((name, x, y, z, yaw))
    return put(name, x, y, z, yaw)


def review(only_houses=False):
    import json
    import bpy
    import review as R
    out = os.path.join(C.OUT, "town")
    C.clear_scene()
    _mesh_cache.clear()
    LAYOUT.clear()
    parts, roads, crossings, rocks = town_layout()
    h = lambda px, py: 0
    R.ground(-3, -3, 24, 20, h)
    for p in parts:
        put_logged(*p)
    for (tx, ty) in rocks:
        k = "abcd"[hsh(tx, ty) % 4]
        put_logged("sc_rock_" + k, (tx + 0.5) * T, (ty + 0.5) * T, 0.0, (hsh(ty, tx) % 360) * math.pi / 180)
    for (tx, ty) in crossings:
        put_logged("rd_crossing", (tx + 0.5) * T, (ty + 0.5) * T, 0.0, 0.0)
        # the gates open (along the road's edge, away from the track), as the game shows them with no train near
        for hx in (-1, 1):
            for hy in (-1, 1):
                put_logged("rd_crossing_gate_r" if hx < 0 else "rd_crossing_gate_l", (tx + 0.5) * T + hx * GATE_HINGE[0],
                           (ty + 0.5) * T + hy * GATE_HINGE[1], 0.0, (hy if hx < 0 else -hy) * math.pi / 2)
    # street furniture along the town roads, by hash
    furn = ["rd_lamp", "rd_lamp", "rd_signpost", "rd_trough", "rd_cart", None, None, None]
    for (tx, ty), sides in sorted(roads.items()):
        if (tx, ty) in crossings:
            continue
        hv = hsh(tx, ty, 9)
        f = furn[hv % len(furn)]
        if not f:
            continue
        along_x = ("+x" in sides or "-x" in sides) and not ("+y" in sides or "-y" in sides)
        sg = 1 if (hv >> 4) % 2 else -1
        x, y = (tx + 0.5) * T, (ty + 0.5) * T
        if along_x:
            y += sg * 4.0
            yaw = 0.0 if sg > 0 else math.pi
        else:
            x += sg * 4.0
            yaw = math.pi / 2
        put_logged(f, x, y, 0.0, yaw)
    # track along the crossing row
    cr_row = crossings[0][1] if crossings else None
    track_parts = []
    if cr_row is not None:
        line = [(x, cr_row + 0.5) for x in range(-2, 20)]
        track_parts = R.layout([line], h)
        R.place(track_parts)
        for pid, loc, yaw in track_parts:
            LAYOUT.append((pid, loc[0], loc[1], loc[2], yaw))
    sg = road_strip_geo(roads, crossings)
    ob = sg.to_object("rv_roads")
    road_alpha(ob)
    os.makedirs(C.EXPORT, exist_ok=True)
    C.export_asset(ob, "rv_world_roads", {"origin": "world: the review town's road strips (stand-in)"})
    LAYOUT.append(("rv_world_roads", 0.0, 0.0, 0.0, 0.0))
    with open(os.path.join(C.EXPORT, "_world_layout.json"), "w", encoding="utf-8") as f:
        json.dump({"axes": "Blender metres, yaw radians about +Z", "parts": [[n, round(x, 4), round(y, 4), round(z, 4), round(yaw, 6)] for n, x, y, z, yaw in LAYOUT]}, f)
    print("LAYOUT", len(LAYOUT), "parts")
    C.review_world(sun_el=38.0, sun_az=140.0)
    lens = 36.0 / (2 * math.tan(math.radians(9.0)))
    shots = SHOTS
    if only_houses:
        shots = shots[:2]
    for name, tgt, w, yaw in shots:
        C.game_camera(tgt, w, yaw=yaw, lens=lens)
        C.render_still(os.path.join(out, name + ".jpg"), samples=64, label="world-art")


def gallery(names=None):
    """Each model alone on a tile, from the game camera at 4 tiles across, for close judging."""
    import review as R
    out = os.path.join(C.OUT, "town")
    C.clear_scene()
    _mesh_cache.clear()
    names = names or [n for n in PARTS]
    R.ground(-2, -2, 16, 22, lambda a, b: 0)
    for i, n in enumerate(names):
        tx, ty = (i % 4) * 3, (i // 4) * 3
        put(n, (tx + 0.5) * T, (ty + 0.5) * T, 0.0, 0.0)
    C.review_world(sun_el=38.0, sun_az=140.0)
    lens = 36.0 / (2 * math.tan(math.radians(9.0)))
    for i, n in enumerate(names):
        tx, ty = (i % 4) * 3, (i // 4) * 3
        C.game_camera(((tx + 0.5) * T, (ty + 0.5) * T, 3.0), 2.2 * T, yaw=60.0, lens=lens, res=(1200, 720))
        C.render_still(os.path.join(out, "g_" + n + ".jpg"), samples=48, label="world-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "gallery" in argv:
        gallery([n for n in PARTS if not only or any(n.startswith(o) for o in only.split(","))])
    if "review" in argv:
        review()
