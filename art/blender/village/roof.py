"""Roofs as real geometry: every tile its own slightly different piece, in courses, with ridge tiles, hips, verges,
fascias and gutters. The village is read by its roofs first, so this is where the triangles go.

A roof is a union of convex Pieces. A Piece is a set of planes: slopes (tiled), vertical cuts (gable ends) and the vertical
bounds of its eaves. Faces come from clipping each slope against the others, so one constructor covers gable, hipped and
half-hipped roofs, lean-tos, pyramids and spires. Where two pieces meet (a cross gable, a dormer), tiles and edge trims of one
are cut where they enter the other.
"""
import math
import random

import numpy as np

from lib.sdf import Noise

import mats

Z = np.array([0.0, 0.0, 1.0])
_NZ = Noise(11)

# A "tile" below is a run of two real tiles (clay) or slates in one course: the photograph carries the joints, the lichen and
# the single replaced tiles; the geometry carries the courses, their thickness, the unevenness and the sag. Real sizes:
# plain clay tile 165 mm wide at about 95 mm gauge and 12 mm thick, slate 270 mm wide at about 215 mm gauge and 6 mm thick.
CLAY = dict(mat="m_roof_clay", w=0.33, unit=0.165, gauge=0.095, thick=0.012, var=0.07, ridge_r=0.11, ridge_len=0.36, ridge_mat="m_roof_clay_plain",
            ridge_tint=(0.72, 0.72, 0.72), new_tint=(1.0, 0.96, 0.92), hip_scale=0.8)
SLATE = dict(mat="m_roof_slate", w=0.54, unit=0.27, gauge=0.216, thick=0.006, var=0.05, ridge_r=0.1, ridge_len=0.45, ridge_mat="m_roof_slate_plain",
             ridge_tint=(0.8, 0.8, 0.82), new_tint=(0.72, 0.72, 0.76))


def style(kind="clay", tint=(1, 1, 1), **over):
    s = dict(CLAY if kind == "clay" else SLATE)
    # the photographs set the colour: a per-roof tint only nudges it (old tints were tuned against painted swatches)
    s["tint"] = tuple(1.0 - 0.35 * (1.0 - min(float(c), 1.0)) for c in tint)
    if "tint_exact" in over:          # a roof whose colour must change (a young suburban roof): the tint as given
        s["tint"] = tuple(float(c) for c in over.pop("tint_exact"))
    s.update({k: v for k, v in over.items() if k not in ("w", "gauge", "moss")})
    s["var"] = min(s["var"], 0.08)
    rows = mats.SLOTS[s["mat"]].get("rows")
    if rows and s["mat"] in mats._TEX:
        s["gauge"] = mats.tile_of(s["mat"])[1] / rows      # one course of geometry = one course of the photograph
    return s


class Plane:
    def __init__(self, n, d, kind, z_eave=None, role="main", verge=None, gutter=True):
        self.n = np.asarray(n, np.float64)
        self.d = float(d)
        self.kind = kind          # "slope", "cut" or "bound"
        self.z_eave = z_eave
        self.role = role
        self.verge = verge        # cuts: "barge", "plain" or None
        self.gutter = gutter      # slopes: gutter and fascia on the eave


class Piece:
    def __init__(self):
        self.planes = []
        self.z_plate = 0.0
        self.z_ridge = 1.0
        self.ax = np.array([1.0, 0, 0])
        self.a0, self.a1 = 0.0, 1.0
        self.sag = 0.05
        self.und = 0.006
        self.style = None
        self.barge_col = mats.WHITE
        self.oh = 0.3
        self.ridge_scale = 1.0
        self.gutter_ext = 0.04
        self.ridge_ext = (0.05, 0.02)
        self.story = None        # dict(new=, slip=, missing=, patch=): replaced, slipped and missing tiles on this roof
        self.seed = 0

    @property
    def slopes(self):
        return [p for p in self.planes if p.kind == "slope"]

    def height(self, x, y):
        """The roof surface's height above (x, y)."""
        return min((p.d - p.n[0] * x - p.n[1] * y) / p.n[2] for p in self.slopes)

    @property
    def solid(self):
        """The planes of the roof solid: under the slopes, within the wall lines."""
        return [p for p in self.planes if p.kind in ("slope", "bound")]

    def sd(self, P):
        """Signed distance-ish to the roof solid: negative inside. Returns (distance, index into self.solid)."""
        P = np.asarray(P, np.float64).reshape(-1, 3)
        d = np.stack([P @ p.n - p.d for p in self.solid], 1)
        return d.max(1), d.argmax(1)

    def deform(self, P):
        """Ridge sag and a little unevenness, fading to nothing at the eaves and the gable ends."""
        P = np.asarray(P, np.float64).reshape(-1, 3).copy()
        t = np.clip((P @ self.ax - self.a0) / max(self.a1 - self.a0, 1e-6), 0, 1)
        hf = np.clip((P[:, 2] - self.z_plate) / max(self.z_ridge - self.z_plate, 1e-6), 0, 1.2)
        q = np.stack([P[:, 0] * 0.28 + self.seed * 3.1, P[:, 1] * 0.28, P[:, 2] * 0.2], 1).astype(np.float32)
        P[:, 2] += -self.sag * 4 * t * (1 - t) * hf + self.und * _NZ.fbm(q, 2) * np.sqrt(np.clip(hf, 0, 1)) * (4 * t * (1 - t)) ** 0.3
        return P

    def wall_clip(self, tuck=0.03):
        """Planes that cut a wall off under this roof: [(n, d)] with the keep side n.p <= d."""
        return [(p.n, p.d - tuck * p.n[2]) for p in self.slopes]


def ridge_piece(x0, x1, y0, y1, z_plate, pitch=47.0, axis="x", hip=(0.0, 0.0), oh=0.32, verge=(0.22, 0.22), verge_kind=("barge", "barge"), hip_pitch=None,
                hip_oh=0.14, gutter=True, sag=0.05, seed=0):
    """A roof with one ridge over the rectangle x0..x1, y0..y1 whose walls end at z_plate. axis: the ridge runs along "x" or "y".
    hip: per end (low end, high end of the axis) 0 = gable, 1 = fully hipped, between = half-hipped. verge: gable overhangs
    (negative: the roof stops inside a parapet). The street side is -Y: with axis "y" the low end is the street gable."""
    pc = Piece()
    if axis == "x":
        cx0, cx1, cy0, cy1 = x0, x1, y0, y1
        rot = lambda v: np.array([v[0], v[1], v[2]], np.float64)
    else:  # world = Rz(90) canon: (cx, cy) -> (-cy, cx)
        cx0, cx1, cy0, cy1 = y0, y1, -x1, -x0
        rot = lambda v: np.array([-v[1], v[0], v[2]], np.float64)
    th = math.radians(pitch)
    t = math.tan(th)
    W = cy1 - cy0
    zr = z_plate + W / 2 * t
    pc.z_plate, pc.z_ridge, pc.sag, pc.seed = z_plate, zr, sag, seed
    pc.oh = oh

    def add(n, pt, kind, **kw):
        n = np.asarray(n, np.float64)
        pc.planes.append(Plane(rot(n), float(n @ np.asarray(pt, np.float64)), kind, **kw))

    add((0, -math.sin(th), math.cos(th)), (0, cy0, z_plate), "slope", z_eave=z_plate - oh * t, gutter=gutter)
    add((0, math.sin(th), math.cos(th)), (0, cy1, z_plate), "slope", z_eave=z_plate - oh * t, gutter=gutter)
    add((0, -1, 0), (0, cy0, 0), "bound")
    add((0, 1, 0), (0, cy1, 0), "bound")
    ends = []
    for i, (cx, dr) in enumerate(((cx0, -1.0), (cx1, 1.0))):
        h = hip[i]
        if h > 0:
            thh = math.radians(hip_pitch or pitch)
            zh = z_plate + (1 - h) * (zr - z_plate)
            o = oh if h >= 0.999 else hip_oh
            add((dr * math.sin(thh), 0, math.cos(thh)), (cx, 0, zh), "slope", z_eave=zh - o * math.tan(thh), role="hip", gutter=gutter and h >= 0.999)
            ends.append(cx - dr * (zr - zh) / math.tan(thh))
        else:
            ends.append(cx + dr * verge[i])
        add((dr, 0, 0), (cx, 0, 0), "bound")
        if h < 0.999:
            add((dr, 0, 0), (cx + dr * verge[i], 0, 0), "cut", verge=verge_kind[i])
    pc.ax = rot((1, 0, 0))
    pc.a0, pc.a1 = cx0, cx1
    pc.ridge = (rot((ends[0], (cy0 + cy1) / 2, zr)), rot((ends[1], (cy0 + cy1) / 2, zr)))
    return pc


def leanto_piece(x0, x1, y0, y1, z_low, pitch=30.0, fall="-y", oh=0.2, side=(0.1, 0.1), verge_kind=("plain", "plain"), gutter=True, seed=0):
    """A single slope over the rectangle, falling toward `fall` ("-y", "+y", "-x", "+x"); its high edge meets a wall there.
    z_low is the height at the low wall line (before the overhang)."""
    pc = Piece()
    th = math.radians(pitch)
    t = math.tan(th)
    rz = {"-y": 0, "+x": 90, "+y": 180, "-x": 270}[fall]
    c, s = math.cos(math.radians(rz)), math.sin(math.radians(rz))
    rot = lambda v: np.array([v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2]], np.float64)
    inv = lambda v: np.array([v[0] * c + v[1] * s, -v[0] * s + v[1] * c, v[2]], np.float64)
    corners = [inv((x, y, 0)) for x in (x0, x1) for y in (y0, y1)]
    cx0, cx1 = min(p[0] for p in corners), max(p[0] for p in corners)
    cy0, cy1 = min(p[1] for p in corners), max(p[1] for p in corners)

    def add(n, pt, kind, **kw):
        n = np.asarray(n, np.float64)
        pc.planes.append(Plane(rot(n), float(n @ np.asarray(pt, np.float64)), kind, **kw))

    add((0, -math.sin(th), math.cos(th)), (0, cy0, z_low), "slope", z_eave=z_low - oh * t, gutter=gutter)
    add((0, -1, 0), (0, cy0, 0), "bound")
    add((0, 1, 0), (0, cy1, 0), "bound")
    add((-1, 0, 0), (cx0, 0, 0), "bound")
    add((1, 0, 0), (cx1, 0, 0), "bound")
    add((0, 1, 0), (0, cy1, 0), "cut", verge=None)
    add((-1, 0, 0), (cx0 - side[0], 0, 0), "cut", verge=verge_kind[0])
    add((1, 0, 0), (cx1 + side[1], 0, 0), "cut", verge=verge_kind[1])
    pc.z_plate, pc.z_ridge = z_low, z_low + (cy1 - cy0) * t
    pc.ax, pc.a0, pc.a1 = rot((1, 0, 0)), cx0, cx1
    pc.sag = 0.0
    pc.und = 0.006
    pc.seed = seed
    pc.oh = oh
    pc.ridge = None
    return pc


def cone_piece(cx, cy, radius, z_base, height, n=8, rot_deg=None, oh=0.0, seed=0):
    """A pyramid or spire with n faces over a regular polygon of the given radius (to the corners)."""
    pc = Piece()
    rot0 = math.radians(rot_deg if rot_deg is not None else 180.0 / n)
    apo = radius * math.cos(math.pi / n)
    th = math.atan2(height, apo)
    for i in range(n):
        a = rot0 + 2 * math.pi * (i + 0.5) / n
        hx, hy = math.cos(a), math.sin(a)
        nrm = np.array([hx * math.sin(th), hy * math.sin(th), math.cos(th)])
        pt = np.array([cx + hx * apo, cy + hy * apo, z_base])
        pc.planes.append(Plane(nrm, float(nrm @ pt), "slope", z_eave=z_base - oh * math.tan(th), role="hip", gutter=False))
        pc.planes.append(Plane((hx, hy, 0), hx * (cx + hx * apo) + hy * (cy + hy * apo), "bound"))
    pc.z_plate, pc.z_ridge = z_base, z_base + height
    pc.sag, pc.und, pc.seed = 0.0, 0.0, seed
    pc.ridge = None
    pc.apex = (cx, cy, z_base + height)
    return pc


# ---------------------------------------------------------------- clipping

def _clip(pts, labels, n, d, new_label, keep_below=True):
    """Sutherland-Hodgman against the plane n.p = d, in 2D or 3D; keeps n.p <= d (or >= d). labels[i] belongs to edge i -> i+1."""
    if not pts:
        return [], []
    sgn = 1.0 if keep_below else -1.0
    dist = [sgn * (float(np.dot(n, p)) - d) for p in pts]
    out, lab = [], []
    m = len(pts)
    for i in range(m):
        a, b = pts[i], pts[(i + 1) % m]
        da, db = dist[i], dist[(i + 1) % m]
        if da <= 1e-9:
            out.append(a)
            if db <= 1e-9:
                lab.append(labels[i])
            else:
                lab.append(labels[i])
                t = da / (da - db)
                out.append(a + (b - a) * t)
                lab.append(new_label)
        elif db <= 1e-9:
            t = da / (da - db)
            out.append(a + (b - a) * t)
            lab.append(labels[i])
    # drop zero-length edges
    res, rl = [], []
    for i, p in enumerate(out):
        q = out[(i + 1) % len(out)]
        if np.linalg.norm(q - p) > 1e-7:
            res.append(p)
            rl.append(lab[i])
    return (res, rl) if len(res) >= 3 else ([], [])


def _face(piece, i):
    """The polygon of slope i: (points, edge labels, p0, e, s)."""
    pl = piece.planes[i]
    n = pl.n
    e = np.cross(Z, n)
    e /= np.linalg.norm(e)
    s = np.cross(n, e)
    q = n * pl.d
    p0 = q + s * ((pl.z_eave - q[2]) / s[2])
    R = 400.0
    pts = [p0 - e * R, p0 + e * R, p0 + e * R + s * R, p0 - e * R + s * R]
    labels = ["eave", None, None, None]
    for j, o in enumerate(piece.planes):
        if j == i or o.kind == "bound":
            continue
        pts, labels = _clip(pts, labels, o.n, o.d, j)
        if not pts:
            break
    return pts, labels, p0, e, s


def _outside_parts(a, b, others, min_len=0.06):
    """The parts of segment a-b that lie outside every other piece's solid."""
    parts = [(0.0, 1.0)]
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    for o in others:
        t0, t1 = 0.0, 1.0
        for p in o.solid:
            da, db = float(p.n @ a) - p.d, float(p.n @ b) - p.d
            if abs(da - db) < 1e-12:
                if da > 0:
                    t0, t1 = 1.0, 0.0
                    break
                continue
            t = da / (da - db)
            if da > db:   # entering the inside as t grows
                t0 = max(t0, t)
            else:
                t1 = min(t1, t)
        if t1 <= t0:
            continue
        new = []
        for u0, u1 in parts:
            if t0 > u0:
                new.append((u0, min(u1, t0)))
            if t1 < u1:
                new.append((max(u0, t1), u1))
        parts = [(u0, u1) for u0, u1 in new if u1 > u0]
    L = np.linalg.norm(b - a)
    return [(a + (b - a) * u0, a + (b - a) * u1) for u0, u1 in parts if (u1 - u0) * L > min_len]


# ---------------------------------------------------------------- the builder

def build(g, pieces, sty, seed=0, north=(0.0, 1.0)):
    """Adds the whole roof to the Geo. sty: style() dict, or per piece via piece.style. Returns {"eaves": [(a, b, out)], "ridges": [(a, b)]}."""
    rng = random.Random(seed * 131 + 7)
    info = {"eaves": [], "ridges": [], "verges": []}
    for pi, piece in enumerate(pieces):
        st = piece.style or sty
        others = [o for o in pieces if o is not piece]
        ridges, hips = {}, {}
        for i, pl in enumerate(piece.planes):
            if pl.kind != "slope":
                continue
            pts, labels, p0, e, s = _face(piece, i)
            if len(pts) < 3:
                continue
            _tiles(g, piece, pl, pts, p0, e, s, st, others, rng, north)
            m = len(pts)
            for k in range(m):
                a, b, lab = pts[k], pts[(k + 1) % m], labels[k]
                if lab == "eave":
                    out = np.array([pl.n[0], pl.n[1], 0.0])
                    out /= np.linalg.norm(out)
                    for a2, b2 in _outside_parts(a, b, others):
                        info["eaves"].append((a2, b2, out, pl.gutter, piece))
                        _eave(g, a2, b2, out, pl, piece, st, rng)
                elif lab is None:
                    continue
                else:
                    o = piece.planes[lab]
                    key = tuple(sorted([tuple(np.round(a, 3)), tuple(np.round(b, 3))]))
                    if o.kind == "slope":
                        (ridges if abs(a[2] - b[2]) < 1e-3 else hips)[key] = (a, b)
                    elif o.kind == "cut" and o.verge:
                        lo, hi = (a, b) if a[2] <= b[2] else (b, a)
                        for a2, b2 in _outside_parts(lo, hi, others):
                            _verge(g, a2, b2, pl, o, piece, st)
                            info["verges"].append((a2, b2))
        for a, b in ridges.values():
            for a2, b2 in _outside_parts(a, b, others):
                _ridge_tiles(g, a2, b2, piece, st, rng, st["ridge_r"] * piece.ridge_scale, st["ridge_len"] * (0.5 + 0.5 * piece.ridge_scale))
                info["ridges"].append((a2, b2))
        for a, b in hips.values():
            lo, hi = (a, b) if a[2] <= b[2] else (b, a)
            for a2, b2 in _outside_parts(lo, hi, others):
                _ridge_tiles(g, a2, b2, piece, st, rng, st["ridge_r"] * st.get("hip_scale", 0.85) * piece.ridge_scale, st["ridge_len"] * 0.9, hip=True)
    return info


def _tiles(g, piece, pl, pts, p0, e, s, st, others, rng, north):
    n = pl.n
    P2 = np.array([[(p - p0) @ e, (p - p0) @ s] for p in pts])
    umin, umax = P2[:, 0].min(), P2[:, 0].max()
    vmax = P2[:, 1].max()
    G, W, TH = st["gauge"], st["w"], st["thick"]
    gap = 0.0
    nrows = mats.SLOTS[st["mat"]].get("rows") or 16
    # the underlay closes the roof under the tiles (seen only as the dark joint between them)
    # (in cells, so it sags with the tiles instead of cutting through them)
    uverts, ufaces, uuv = [], [], []
    step = 0.75
    for iu in range(int(math.floor(umin / step)), int(math.ceil(umax / step))):
        strip, lab0 = _clip([np.array(q) for q in P2], [None] * len(P2), np.array([-1.0, 0.0]), -iu * step, None)
        strip, lab0 = _clip(strip, lab0, np.array([1.0, 0.0]), (iu + 1) * step, None)
        if not strip:
            continue
        for iv in range(0, int(math.ceil(vmax / step))):
            cell, lab1 = _clip(strip, [None] * len(strip), np.array([0.0, -1.0]), -iv * step, None)
            cell, lab1 = _clip(cell, lab1, np.array([0.0, 1.0]), (iv + 1) * step, None)
            if len(cell) < 3:
                continue
            b0 = len(uverts)
            for q in cell:
                uverts.append(p0 + e * q[0] + s * q[1] - n * 0.014)
                uuv.append((q[0], q[1]))
            ufaces.append(tuple(range(b0, b0 + len(cell))))
    if uverts:
        g.add(piece.deform(np.array(uverts)), ufaces, st["mat"], (0.2, 0.19, 0.19), uv=uuv)
    # all tile rectangles of this face
    rects, rk = [], []
    nk = int(math.ceil(vmax / G - 1e-6))
    ush_k = [rng.uniform(0, 7.0) for _ in range(nk)]            # every course starts somewhere else in the photograph
    row_k = [rng.randrange(nrows) for _ in range(nk)]           # and is one of its courses, picked at random: no repeat up the slope
    for k in range(nk):
        v0 = k * G
        u = umin - rng.uniform(0, W)
        while u < umax:
            rects.append((u, u + W, v0, v0 + G))
            rk.append(k)
            u += W
    if not rects:
        return
    R = np.array(rects)
    T = len(R)
    corners = np.stack([R[:, [0, 2]], R[:, [1, 2]], R[:, [1, 3]], R[:, [0, 3]]], 1)  # (T, 4, 2)
    A = P2
    B = np.roll(P2, -1, 0)
    ed = B - A
    ln = np.linalg.norm(ed, axis=1)
    nrm2 = np.stack([ed[:, 1], -ed[:, 0]], 1) / ln[:, None]         # outward for a CCW polygon
    dist = ((corners[:, :, None, :] - A[None, None, :, :]) * nrm2[None, None, :, :]).sum(-1)          # (T, 4, E)
    full = (dist <= 1e-6).all(axis=(1, 2))
    gone = (dist > -1e-6).all(axis=1).any(axis=1)
    # per-tile character
    lift = np.array([rng.uniform(0.0, 0.003) if rng.random() > 0.08 else rng.uniform(0.003, 0.007) for _ in range(T)])
    dv = np.array([rng.uniform(-0.004, 0.004) for _ in range(T)])
    rk = np.array(rk)
    ush_t = np.array(ush_k)[rk]
    voff_t = (np.array(row_k)[rk] - rk) * G
    cu, cv = (R[:, 0] + R[:, 1]) / 2, R[:, 2]
    cen3 = p0[None] + cu[:, None] * e[None] + (cv + G / 2)[:, None] * s[None]
    patch = _NZ.fbm((cen3 * 0.45 + piece.seed * 5.3).astype(np.float32), 2)
    var = st["var"]
    base = np.array(st["tint"], np.float64)
    cols = np.empty((T, 3))
    for t in range(T):
        cols[t] = np.minimum(base * (1.0 - var + var * 0.9 * patch[t] + rng.uniform(-var, var) * 0.35), 1.0)
    near = np.zeros(T, bool)
    inside = np.zeros(T, bool)
    for o in others:
        d, _ = o.sd(cen3 + n[None] * TH)
        inside |= d < -0.22
        near |= np.abs(d) <= 0.22
    sel = full & ~gone & ~near & ~inside
    h1 = TH + lift
    h0 = TH * 0.3 + lift * 0.5
    low = -0.012
    if sel.any():
        r = R[sel]
        ts = int(sel.sum())
        u0, u1, v0, v1 = r[:, 0], r[:, 1], r[:, 2] + dv[sel], r[:, 3]
        hh1, hh0 = h1[sel], h0[sel]

        def pt(u, v, h):
            return p0[None] + u[:, None] * e[None] + v[:, None] * s[None] + h[:, None] * n[None]

        lowa = np.full(ts, low)
        V = np.stack([pt(u0, v0, hh1), pt(u1, v0, hh1), pt(u1, v1, hh0), pt(u0, v1, hh0),
                      pt(u0, v0, lowa), pt(u1, v0, lowa), pt(u1, v0, hh1), pt(u0, v0, hh1)], 1).reshape(-1, 3)
        V = piece.deform(V)
        us, vo = ush_t[sel], voff_t[sel]
        UV = np.stack([np.stack([u0 + us, r[:, 2] + vo], 1), np.stack([u1 + us, r[:, 2] + vo], 1), np.stack([u1 + us, v1 + vo], 1), np.stack([u0 + us, v1 + vo], 1),
                       np.stack([u0 + us, r[:, 2] + vo], 1), np.stack([u1 + us, r[:, 2] + vo], 1), np.stack([u1 + us, r[:, 2] + vo + 0.006], 1),
                       np.stack([u0 + us, r[:, 2] + vo + 0.006], 1)], 1)
        C = np.repeat(cols[sel], 8, 0).reshape(ts, 8, 3)
        C[:, 4:6] *= 0.55   # the butt's lower edge sits in the next tile's shadow
        C[:, 6:8] *= 0.85
        faces = []
        for t in range(ts):
            b = t * 8
            faces.append((b, b + 1, b + 2, b + 3))
            faces.append((b + 4, b + 5, b + 6, b + 7))
        g.add(V, faces, st["mat"], C.reshape(-1, 3), uv=UV.reshape(-1, 2))
    # the tiles on an edge: clipped one by one
    part = ~gone & ~inside & ~sel
    for t in np.nonzero(part)[0]:
        u0, u1, v0, v1 = R[t]
        v0d = v0 + dv[t]
        poly = [np.array(p) for p in ((u0, v0d), (u1, v0d), (u1, v1), (u0, v1))]
        lab = ["butt", None, None, None]
        for k in range(len(A)):
            poly, lab = _clip(poly, lab, nrm2[k], float(nrm2[k] @ A[k]), "edge")
            if not poly:
                break
        if not poly:
            continue
        hof = lambda v: h1[t] + (h0[t] - h1[t]) * (v - v0d) / max(v1 - v0d, 1e-6)
        p3 = [p0 + e * p[0] + s * p[1] + n * hof(p[1]) for p in poly]
        for o in others:
            if not p3:
                break
            cen = np.mean(p3, 0)
            d, j = o.sd(cen)
            if d[0] < -0.5:
                p3 = []
                break
            if d[0] < 0.4:
                pj = o.solid[int(j[0])]
                p3, lab = _clip(p3, lab, pj.n, pj.d, "valley", keep_below=False)
        if len(p3) < 3:
            continue
        area = np.linalg.norm(sum(np.cross(p3[i] - p3[0], p3[i + 1] - p3[0]) for i in range(1, len(p3) - 1))) / 2
        if area < 0.0012:
            continue
        m = len(p3)
        verts = list(p3)
        faces = [tuple(range(m))]
        ou = (ush_t[t], voff_t[t])
        uvs = [((p - p0) @ e + ou[0], min(max((p - p0) @ s, v0), v1) + ou[1]) for p in p3]
        colv = [cols[t]] * m
        for k in range(m):
            if lab[k] in ("butt", "edge"):
                a, b = p3[k], p3[(k + 1) % m]
                ha, hb = (a - p0) @ n, (b - p0) @ n
                i0 = len(verts)
                # the face under this edge: the tile's thickness (down the slope for a butt, outward at a verge or hip)
                verts += [a - n * (ha - low), b - n * (hb - low), b, a]
                faces.append((i0, i0 + 1, i0 + 2, i0 + 3))
                ua, ub = (a - p0) @ e + ou[0], (b - p0) @ e + ou[0]
                uvs += [(ua, v0 + ou[1]), (ub, v0 + ou[1]), (ub, v0 + ou[1] + 0.006), (ua, v0 + ou[1] + 0.006)]
                colv += [cols[t] * 0.55, cols[t] * 0.55, cols[t] * 0.85, cols[t] * 0.85]
        g.add(piece.deform(np.array(verts)), faces, st["mat"], np.array(colv), uv=uvs)
    if piece.story:
        _story(g, piece, pl, A, nrm2, p0, e, s, st, others, rng, umin, umax, vmax, nrows)


def _story(g, piece, pl, A, nrm2, p0, e, s, st, others, rng, umin, umax, vmax, nrows):
    """What happened to this roof: single tiles replaced in fresh clay (or a darker slate), a patch re-laid after a storm,
    tiles that slipped down their course and left a dark gap, one or two missing. Laid over the courses, 3 mm proud."""
    n = pl.n
    G, U, TH = st["gauge"], st["unit"], st["thick"]
    area = max((umax - umin) * vmax, 1.0)
    sty = piece.story

    def ok(u, v, margin=0.35):
        q = np.array([u, v])
        if (((q[None] - A) * nrm2).sum(-1) > -margin).any():
            return False
        P = p0 + e * u + s * v
        return all(o.sd(P)[0][0] > 0.4 for o in others)

    def tile(u, k, dslip=0.0, rot=0.0, slot=None, col=(1, 1, 1), long=1.0, dark=False):
        v0, v1 = k * G - dslip, (k + long) * G - dslip
        h1, h0 = (0.002, 0.002) if dark else (TH + 0.004, TH * 0.4 + 0.003)
        c, sn = math.cos(rot), math.sin(rot)
        cu, cv = u + U / 2, (v0 + v1) / 2
        pts2 = []
        for (pu, pv) in ((u + 0.002, v0), (u + U - 0.002, v0), (u + U - 0.002, v1), (u + 0.002, v1)):
            du, dv_ = pu - cu, pv - cv
            pts2.append((cu + du * c - dv_ * sn, cv + du * sn + dv_ * c))
        top = [p0 + e * q[0] + s * q[1] + n * h for q, h in zip(pts2, (h1, h1, h0, h0))]
        verts = top + [top[0] - n * (h1 + 0.004), top[1] - n * (h1 + 0.004), top[1], top[0]]
        row = rng.randrange(nrows)
        uo = rng.uniform(0, 7)
        uv = [(q[0] + uo, row * G + (0 if i < 2 else G * long)) for i, q in enumerate(pts2)] + [(pts2[0][0] + uo, row * G), (pts2[1][0] + uo, row * G), (pts2[1][0] + uo, row * G + 0.006),
                                                                                              (pts2[0][0] + uo, row * G + 0.006)]
        cc = np.array([col] * 4 + [tuple(x * 0.55 for x in col)] * 2 + [tuple(x * 0.85 for x in col)] * 2)
        if dark:
            g.add(piece.deform(np.array(top)), [(0, 1, 2, 3)], slot or st["mat"], cc[:4], uv=uv[:4])
        else:
            g.add(piece.deform(np.array(verts)), [(0, 1, 2, 3), (4, 5, 6, 7)], slot or st["mat"], cc, uv=uv)

    def spot():
        for _ in range(12):
            u = umin + rng.uniform(0.3, max(umax - umin - 0.3, 0.31))
            k = rng.randrange(2, max(int(vmax / G) - 2, 3))
            u = math.floor(u / U) * U
            if ok(u + U / 2, (k + 0.5) * G):
                return u, k
        return None

    new_col = st.get("new_tint", (1, 1, 1))
    for _ in range(int(round(sty.get("new", 0.0) * area))):          # single replaced tiles
        sp = spot()
        if sp:
            tile(sp[0], sp[1], slot=st["ridge_mat"], col=vg_tint(new_col, rng))
    if sty.get("patch"):                                             # a re-laid patch: a ragged block of new tiles
        sp = spot()
        if sp:
            for dk in range(rng.randint(3, 6)):
                for du in range(rng.randint(-1, 0), rng.randint(3, 6)):
                    if rng.random() < 0.88 and ok(sp[0] + (du + 0.5) * U, (sp[1] + dk + 0.5) * G, 0.25):
                        tile(sp[0] + du * U + (U / 2 if dk % 2 else 0.0), sp[1] + dk, slot=st["ridge_mat"], col=vg_tint(new_col, rng))
    for _ in range(int(round(sty.get("slip", 0.0) * area))):         # slipped: down its course, a little askew, a dark gap above
        sp = spot()
        if sp:
            d = rng.uniform(0.025, 0.07)
            tile(sp[0], sp[1] + 1, dark=True, col=(0.1, 0.09, 0.09), long=d / G)
            tile(sp[0], sp[1], dslip=d, rot=math.radians(rng.uniform(-5, 5)), col=(0.9, 0.88, 0.86), long=1.0)
    for _ in range(int(sty.get("missing", 0))):                      # gone: the battens show dark
        sp = spot()
        if sp:
            tile(sp[0], sp[1], dark=True, col=(0.08, 0.07, 0.07))


def vg_tint(c, rng, v=0.07):
    k = 1.0 + rng.uniform(-v, v)
    return tuple(min(x * k, 1.0) for x in c)


def _ridge_tiles(g, a, b, piece, st, rng, r, length, hip=False):
    """Half-round ridge (or hip) tiles from a to b, each a little cone lapping over the next, each its own shade."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    d = b - a
    L = np.linalg.norm(d)
    if L < 0.15:
        return
    t = d / L
    side = np.cross(t, Z)
    side /= max(np.linalg.norm(side), 1e-9)
    up = np.cross(side, t)
    count = max(1, int(round(L / length)))
    step = L / count
    segs = 6
    verts, faces, uvs, cols = [], [], [], []
    drop = r * 0.42
    for i in range(count):
        c = np.array(st["ridge_tint"]) * np.array(st["tint"]) * (1 + rng.uniform(-0.12, 0.12))
        s0, s1 = i * step - (0.02 if i else piece.ridge_ext[0]), (i + 1) * step + 0.035
        if i == count - 1:
            s1 = L + (piece.ridge_ext[1] if not hip else 0.0)
        r0 = r * (1.0 + rng.uniform(-0.03, 0.03))      # the big (lapping) end comes last along the run
        r1 = r0 * 0.86
        tilt = rng.uniform(-0.012, 0.012)
        base = len(verts)
        for sx, rr in ((s0, r1), (s1, r0)):
            for k in range(segs + 1):
                ang = math.pi * k / segs
                verts.append(a + t * sx + side * (math.cos(ang) * rr * 1.08) + up * (math.sin(ang) * rr - drop + tilt * (sx - s0)))
                uvs.append((ang * rr + i * 0.37, sx))
                cols.append(c * (0.8 if k in (0, segs) else 1.0))
        for k in range(segs):
            faces.append((base + k + 1, base + k, base + segs + 1 + k, base + segs + 2 + k))
        # end faces (half discs): the lapping end shows as a step over the next tile, the first and last close the run
        for ring, flip in ((base, True), (base + segs + 1, False)):
            ids = list(range(ring, ring + segs + 1))
            faces.append(tuple(ids if flip else reversed(ids)))
    uv_per_loop = []
    for f in faces:
        for i in f:
            uv_per_loop.append(uvs[i])
    V = piece.deform(np.array(verts))
    g.add(V, faces, st["ridge_mat"], np.array(cols), uv=uv_per_loop)


def _verge(g, lo, hi, pl, cut, piece, st):
    """What finishes a gable edge: a painted bargeboard under the tile ends, or a mortared verge."""
    n = pl.n
    inward = -cut.n
    if cut.verge == "barge":
        a = lo + inward * 0.055 - n * 0.016
        b = hi + inward * 0.055 - n * 0.016
        g.beam(a, b, 0.03, 0.2, "m_paint", piece.barge_col, up=n, anchor="top", ext=(0.05, 0.02), bevel=False)
        # a slim moulding strip along its top edge: a second line for the sun
        g.beam(a - inward * 0.028 - n * 0.02, b - inward * 0.028 - n * 0.02, 0.025, 0.05, "m_paint", tuple(x * 0.97 for x in piece.barge_col), up=n, anchor="top", ext=(0.05, 0.02))
    elif cut.verge == "plain":
        a = lo + inward * 0.05 - n * 0.014
        b = hi + inward * 0.05 - n * 0.014
        g.beam(a, b, 0.1, 0.06, "m_plaster", mats.MORTAR, up=n, anchor="top", ext=(0.02, 0.02))


def _eave(g, a, b, out, pl, piece, st, rng):
    """Fascia board and half-round gutter along an eave."""
    if not pl.gutter:
        return
    fa = a - out * 0.05 - Z * 0.03
    fb = b - out * 0.05 - Z * 0.03
    g.beam(fa, fb, 0.035, 0.17, "m_paint", piece.barge_col, up=Z, anchor="top", ext=(0.0, 0.0))
    r, th = 0.056, 0.008
    sec = []
    for k in range(7):
        ang = math.pi + math.pi * k / 6
        sec.append((r * math.cos(ang), r * math.sin(ang)))
    for k in range(7):
        ang = 2 * math.pi - math.pi * k / 6
        sec.append(((r - th) * math.cos(ang), (r - th) * math.sin(ang) + 0.001))
    t = (b - a) / np.linalg.norm(b - a)
    ga = a + out * 0.04 - Z * 0.03 - t * piece.gutter_ext
    gb = b + out * 0.04 - Z * 0.03 + t * piece.gutter_ext
    g.sweep(sec, [ga, gb], "m_iron", getattr(piece, "gutter_col", mats.IRON), up=Z)
    # gutter brackets: iron straps on the fascia, each a small source of rust runs
    L = float(np.linalg.norm(b - a))
    nb = max(2, int(L / 0.9))
    for i in range(nb):
        q = a + t * (L * (i + 0.5) / nb)
        g.beam(q - out * 0.02 - Z * 0.04, q + out * 0.05 - Z * 0.1, 0.025, 0.012, "m_iron", mats.IRON, up=Z)
