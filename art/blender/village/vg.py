"""Village geometry core: a fast mesh accumulator and the primitives every village asset is built from.

A Geo collects pieces (vertices, faces, metre UVs, a material slot and a tint per piece) in plain arrays and turns them into
one Blender mesh at the end. Pieces flagged bevel=True go through one Bevel + Weighted Normal stack (real bevels that catch
the sun); thin and repeated things (roof tiles, glazing bars, pickets) stay sharp to keep the triangle count sane.

Conventions: metres, Z up, street side of a building faces -Y. Tints are linear RGB multipliers stored in the vertex colour
attribute "Color" (the contract: vertex colour RGB multiplies base colour). UVs are metres; to_object() divides them by the
slot's tile size (mats.SLOTS) so the shared tiling textures come out at true scale.
"""
import math
import random

import bpy
import numpy as np
from mathutils import Matrix

from lib import shapes
from lib.sdf import Noise

import mats

_NOISE = Noise(7)


def _arr(p):
    return np.asarray(p, np.float64)


class _Buf:
    def __init__(self):
        self.V, self.F, self.UV, self.M, self.C, self.A = [], [], [], [], [], []
        self.n = 0


# Paint codes (docs/art/town-colour.md, section 3): vertex alpha says which surfaces are paint of which group, and the
# master material picks the colour per instance. Alpha 1.0 (byte 255) is "not paint", the default everywhere.
PAINT_GROUPS = ("door", "joinery", "render", "fascia", "shopfront", "canvas", "iron", "panel_a", "panel_b", "garage", "accent",
                "trim", "tile", "wallpaint", "ironwork_ind")


def _paint_mod():
    import os
    import sys
    town = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "town")
    if town not in sys.path:
        sys.path.append(town)
    import paint
    return paint


_TONED = ("m_brick_", "m_roof_")     # step-1 codes only: groups 16 brick and 17 roof, a tone per house and instance (town-colour.md 8)


def paint_alpha(group, unit=0):
    """The alpha of a paint surface: byte 255 - 2 (8 g + u), g 1..15 (step 2), or 255 - (8 g + u), g 1..30 (step 1, recipe
    "paint" "step"); u 0..7. Group names come from the recipe's list, so new groups need no change here."""
    if isinstance(group, str):
        groups = _paint_mod().table()["groups"]
        g = groups.index(group) + 1
    else:
        g = int(group)
    u = int(unit) % 8
    if _paint_mod().step() == 1:
        return (255 - (8 * g + u)) / 255.0
    return (255 - 2 * (8 * g + u)) / 255.0


def paint_ref(era, group):
    """Column 0 of the recipe's palette (linear): the colour a paint surface is authored with."""
    import os
    import sys
    town = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "town")
    if town not in sys.path:
        sys.path.append(town)
    import paint
    return paint.ref(era, group)


class _Paint:
    def __init__(self, geo, alpha, factor, slots=None):
        self.geo, self.alpha, self.factor, self.slots = geo, alpha, factor, slots

    def __enter__(self):
        self.geo._paint.append((self.alpha, self.factor, self.slots))
        return self

    def __exit__(self, *a):
        self.geo._paint.pop()


class Geo:
    """Accumulates pieces. push()/pop() a transform to build sub-assemblies in their own frame."""

    def __init__(self, seed=0):
        self.bufs = {False: _Buf(), True: _Buf(), "soft": _Buf()}
        self.stack = [np.eye(4)]
        self.rng = random.Random(seed)
        self.anchors = {}
        self._paint = [(1.0, None, None)]
        self.era = None       # the paint era of what is built ("1890".."2045"); None: nothing is tagged as paint
        self.unit = 0         # the house or shop being built (1..7), 0 the whole building
        self.painted = False  # whether any piece carries a paint code (the sidecar then gets "paint")

    def paint(self, group, unit=None, base=None, slots=None):
        """with g.paint("door", unit, base=col): every piece added inside is paint of that group (None: not paint). With
        base (the builder's own colour for this paint), every colour inside is mapped by ref / base, so the piece is
        authored in the palette's column 0 and keeps its relative shading (a darker cornice stays darker). Does nothing
        while g.era is None, so builders that never set an era are unchanged. slots: only pieces in these material slots
        are paint (stone sills and glass inside a window are not)."""
        if group is None or self.era is None:
            return _Paint(self, 1.0, None)
        self.painted = True
        f = None
        if base is not None:
            ref = np.asarray(paint_ref(self.era, group))
            f = ref / np.maximum(np.asarray(base, np.float64)[:3], 1e-4)
        return _Paint(self, paint_alpha(group, self.unit if unit is None else unit), f, tuple(slots) if slots else None)

    # ---------------------------------------------------------------- transforms
    def push(self, m):
        self.stack.append(self.stack[-1] @ np.asarray(m, np.float64))

    def pop(self):
        self.stack.pop()

    def xf(self, p):
        """A local point to model space under the current transform."""
        m = self.stack[-1]
        p = _arr(p)
        return p @ m[:3, :3].T + m[:3, 3]

    def anchor(self, name, p):
        self.anchors[name] = [round(float(x), 4) for x in self.xf(p)]

    # ---------------------------------------------------------------- the one way in
    def add(self, verts, faces, mat, col=(1, 1, 1), uv=None, bevel=False, uvoff=None, uvrot=False, uvscale=1.0, soft=False):
        """verts (N, 3) local; faces: lists of indices (any size >= 3), CCW seen from outside; uv: per-loop (u, v) in metres,
        or None for a box projection in metres from the local coordinates. col: one tint or (N, 3)."""
        v = _arr(verts).reshape(-1, 3)
        b = self.bufs["soft" if soft else bool(bevel)]
        if uv is None:
            uv = _box_uv(v, faces, uvrot)
        uv = np.asarray(uv, np.float64).reshape(-1, 2) * uvscale
        if uvoff is not None:
            uv = uv + np.asarray(uvoff, np.float64)
        m = self.stack[-1]
        w = v @ m[:3, :3].T + m[:3, 3]
        if np.linalg.det(m[:3, :3]) < 0:  # a mirror: flip the winding so faces still point out
            faces = [tuple(reversed(f)) for f in faces]
            out, k = [], 0
            for f in faces:
                out.append(uv[k:k + len(f)][::-1])
                k += len(f)
            uv = np.concatenate(out, 0) if out else uv
        b.V.append(w)
        base = b.n
        for f in faces:
            b.F.append(tuple(int(i) + base for i in f))
            b.M.append(mat)
        b.UV.append(uv)
        c = np.broadcast_to(np.asarray(col, np.float64).reshape(-1, 3), (len(v), 3))
        if mat == "m_timber":      # timber tints were tuned against a paler swatch; the photographed tarred boards are dark already
            c = np.minimum(c * 1.5, 1.0)
        alpha, f, sl = self._paint[-1]
        if sl is not None and mat not in sl:
            alpha, f = 1.0, None
        if alpha == 1.0 and self.era is not None and mat.startswith(_TONED) and _paint_mod().step() == 1:
            alpha = paint_alpha("roof" if mat.startswith("m_roof") else "brick", self.unit)      # a brick or roof tone per house
            self.painted = True
        if f is not None:
            c = np.clip(c * f, 0.0, 1.0)
        b.C.append(c)
        b.A.append(np.full(len(v), alpha))
        b.n += len(v)

    # ---------------------------------------------------------------- primitives
    def quad(self, p0, p1, p2, p3, mat, col=(1, 1, 1), uv=None, **kw):
        self.add([p0, p1, p2, p3], [(0, 1, 2, 3)], mat, col, uv, **kw)

    def poly(self, pts, mat, col=(1, 1, 1), uv=None, **kw):
        self.add(pts, [tuple(range(len(pts)))], mat, col, uv, **kw)

    def box(self, lo, hi, mat, col=(1, 1, 1), bevel=False, open_bottom=False, skip=(), **kw):
        """An axis-aligned box in the current frame. skip: face names to leave out ("x0", "x1", "y0", "y1", "z0", "z1")."""
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        faces = {"z0": (0, 3, 2, 1), "z1": (4, 5, 6, 7), "y0": (0, 1, 5, 4), "x1": (1, 2, 6, 5), "y1": (2, 3, 7, 6), "x0": (3, 0, 4, 7)}
        sk = set(skip) | ({"z0"} if open_bottom else set())
        self.add(v, [f for k, f in faces.items() if k not in sk], mat, col, bevel=bevel, **kw)

    def hexa(self, corners, mat, col=(1, 1, 1), bevel=False, skip=(), **kw):
        """A box from 8 free corners, ordered like box(): bottom ring CCW from above, then the top ring."""
        faces = {"z0": (0, 3, 2, 1), "z1": (4, 5, 6, 7), "y0": (0, 1, 5, 4), "x1": (1, 2, 6, 5), "y1": (2, 3, 7, 6), "x0": (3, 0, 4, 7)}
        self.add(corners, [f for k, f in faces.items() if k not in set(skip)], mat, col, bevel=bevel, **kw)

    def prism(self, outline, z0, z1, mat, col=(1, 1, 1), bevel=False, cap_bottom=True, cap_top=True, top=None, **kw):
        """Extrudes a CCW (seen from above) 2D outline from z0 to z1. top: optional per-corner top heights."""
        n = len(outline)
        tz = top if top is not None else [z1] * n
        v = [(x, y, z0) for x, y in outline] + [(x, y, tz[i]) for i, (x, y) in enumerate(outline)]
        f = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
        if cap_top:
            f.append(tuple(range(n, 2 * n)))
        if cap_bottom:
            f.append(tuple(reversed(range(n))))
        self.add(v, f, mat, col, bevel=bevel, **kw)

    def extrude(self, pts, vec, mat, col=(1, 1, 1), bevel=False, caps=True, **kw):
        """A planar 3D polygon swept along vec. The polygon must be CCW seen from the side vec points AWAY from... i.e. its
        normal is -vec (it becomes the back cap); the front cap gets the reversed order."""
        p = _arr(pts)
        n = len(p)
        v = np.concatenate([p, p + _arr(vec)], 0)
        f = [(i, n + i, n + (i + 1) % n, (i + 1) % n) for i in range(n)]
        if caps:
            f.append(tuple(range(n)))
            f.append(tuple(reversed(range(n, 2 * n))))
        # make sure the winding points outward
        nrm = _poly_normal(p)
        if np.dot(nrm, _arr(vec)) > 0:
            f = [tuple(reversed(q)) for q in f]
        self.add(v, f, mat, col, bevel=bevel, **kw)

    def beam(self, a, b, w, h, mat, col=(1, 1, 1), up=(0, 0, 1), anchor="center", bevel=False, ext=(0.0, 0.0), taper=1.0, courses=False, **kw):
        """A timber: a box from a to b, w wide and h deep. `up` fixes the roll. anchor: "center", "top" (a-b runs along the
        middle of the top face) or "bottom". ext lengthens the ends. UV v runs along the length (the grain)."""
        a, b = _arr(a), _arr(b)
        d = b - a
        L = np.linalg.norm(d)
        if L < 1e-6:
            return
        t = d / L
        a = a - t * ext[0]
        b = b + t * ext[1]
        L += ext[0] + ext[1]
        u = _arr(up) - t * np.dot(_arr(up), t)
        if np.linalg.norm(u) < 1e-6:
            u = np.array([1.0, 0, 0]) - t * t[0]
        u /= np.linalg.norm(u)
        s = np.cross(t, u)
        off = {"center": 0.0, "top": -h / 2, "bottom": h / 2}[anchor]
        v, uvs = [], []
        for k, (p, sc) in enumerate(((a, 1.0), (b, taper))):
            for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                v.append(p + s * (sx * w / 2 * sc) + u * (off + sz * h / 2 * sc))
        faces = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        per = [0, w, w + h, 2 * w + h, 2 * (w + h)]
        uvs = [(0, 0), (0, h), (w, h), (w, 0), (0, 0), (w, 0), (w, h), (0, h)]
        for j in range(4):
            uvs += [(per[j], 0), (per[j + 1], 0), (per[j + 1], L), (per[j], L)]
        if courses:   # masonry: the courses run along the length, so u is the length and v goes up the section
            uvs = [(q[1], q[0]) for q in uvs]
        # the faces above wind inward (normal into the box); reverse each, (a, b, c, d) -> (a, d, c, b), and its UV loop with it
        faces = [(f[0], f[3], f[2], f[1]) for f in faces]
        uvs = [q for k in range(6) for q in (uvs[4 * k], uvs[4 * k + 3], uvs[4 * k + 2], uvs[4 * k + 1])]
        self.add(v, faces, mat, col, uv=uvs, bevel=bevel, **kw)

    def lathe(self, profile, segs, mat, col=(1, 1, 1), center=(0, 0, 0), arc=(0.0, 360.0), bevel=False, cap_ends=True, squash=(1.0, 1.0), **kw):
        """A surface of revolution around local Z from [(r, z)] running bottom to top on the outside. A point with r = 0 is a pole.
        arc: a partial sweep in degrees. squash scales x and y (an oval)."""
        full = abs(arc[1] - arc[0]) >= 359.99
        na = segs if full else segs + 1
        ang = np.radians(np.linspace(arc[0], arc[1], segs + 1))[:na]
        verts, rings = [], []
        cx, cy, cz = center
        for r, z in profile:
            if r < 1e-7:
                rings.append([len(verts)])
                verts.append((cx, cy, cz + z))
            else:
                ids = []
                for a in ang:
                    ids.append(len(verts))
                    verts.append((cx + r * math.cos(a) * squash[0], cy + r * math.sin(a) * squash[1], cz + z))
                rings.append(ids)
        faces, uvs = [], []
        rmax = max(r for r, _ in profile)
        arcl = [0.0]
        for i in range(1, len(profile)):
            arcl.append(arcl[-1] + math.hypot(profile[i][0] - profile[i - 1][0], profile[i][1] - profile[i - 1][1]))
        span = math.radians(abs(arc[1] - arc[0])) * rmax
        nseg = segs
        for i in range(len(profile) - 1):
            a, b = rings[i], rings[i + 1]
            if len(a) == 1 and len(b) == 1:
                continue
            for j in range(nseg):
                j1 = (j + 1) % na if full else j + 1
                u0, u1 = span * j / nseg, span * (j + 1) / nseg
                if len(a) == 1:
                    faces.append((a[0], b[j], b[j1]))
                    uvs += [((u0 + u1) / 2, arcl[i]), (u0, arcl[i + 1]), (u1, arcl[i + 1])]
                elif len(b) == 1:
                    faces.append((a[j], a[j1], b[0]))
                    uvs += [(u0, arcl[i]), (u1, arcl[i]), ((u0 + u1) / 2, arcl[i + 1])]
                else:
                    faces.append((a[j], a[j1], b[j1], b[j]))
                    uvs += [(u0, arcl[i]), (u1, arcl[i]), (u1, arcl[i + 1]), (u0, arcl[i + 1])]
        if cap_ends:
            for ring, flip in ((rings[0], True), (rings[-1], False)):
                if len(ring) > 2 and full:
                    f = tuple(reversed(ring)) if flip else tuple(ring)
                    faces.append(f)
                    uvs += [(verts[i][0], verts[i][1]) for i in f]
        self.add(verts, faces, mat, col, uv=uvs, bevel=bevel, **kw)

    def sweep(self, section, path, mat, col=(1, 1, 1), up=(0, 0, 1), caps=True, closed_section=True, bevel=False, scale=None, **kw):
        """Sweeps a 2D section [(x, y)] (CCW; x = side, y = up) along a 3D polyline with parallel-transported frames."""
        P = _arr(path)
        n, m = len(P), len(section)
        S = _arr(section)
        tan = np.zeros_like(P)
        for i in range(n):
            d = P[min(i + 1, n - 1)] - P[max(i - 1, 0)]
            tan[i] = d / max(np.linalg.norm(d), 1e-9)
        ref = _arr(up)
        if abs(np.dot(ref, tan[0])) > 0.95:
            ref = np.array([1.0, 0, 0]) if abs(tan[0][0]) < 0.9 else np.array([0, 1.0, 0])
        side = np.cross(tan[0], ref)
        side /= np.linalg.norm(side)
        sides = [side]
        for i in range(1, n):
            s = sides[-1] - tan[i] * np.dot(sides[-1], tan[i])
            s /= max(np.linalg.norm(s), 1e-9)
            sides.append(s)
        verts = []
        for i in range(n):
            upv = np.cross(sides[i], tan[i])
            k = scale(i / max(n - 1, 1)) if scale else 1.0
            # at a bend, widen the section so the tube keeps its width (a mitre)
            verts.append(P[i] + S[:, 0:1] * sides[i] * k + S[:, 1:2] * upv * k)
        V = np.concatenate(verts, 0)
        per = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.roll(S, -1, 0) - S, axis=1))])
        arc = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
        faces, uvs = [], []
        last = m if closed_section else m - 1
        for i in range(n - 1):
            for j in range(last):
                j1 = (j + 1) % m
                faces.append((i * m + j, i * m + j1, (i + 1) * m + j1, (i + 1) * m + j))
                uvs += [(per[j], arc[i]), (per[j + 1], arc[i]), (per[j + 1], arc[i + 1]), (per[j], arc[i + 1])]
        if caps and closed_section:
            faces.append(tuple(reversed(range(m))))
            uvs += [tuple(S[j]) for j in reversed(range(m))]
            faces.append(tuple((n - 1) * m + j for j in range(m)))
            uvs += [tuple(S[j]) for j in range(m)]
        # the frame is (side, up, tan) = right-handed only if side x up = tan; check the winding once
        if len(faces):
            f = faces[0]
            nrm = _poly_normal(V[list(f)])
            cen = V[list(f)].mean(0)
            if np.dot(nrm, cen - (P[0] + P[1]) / 2) < 0:
                faces = [tuple(reversed(q)) for q in faces]
                out, k = [], 0
                for q in faces:
                    out += list(reversed(uvs[k:k + len(q)]))
                    k += len(q)
                uvs = out
        self.add(V, faces, mat, col, uv=uvs, bevel=bevel, **kw)

    def tube(self, path, r, mat, col=(1, 1, 1), segs=8, **kw):
        sec = [(r * math.cos(2 * math.pi * i / segs), r * math.sin(2 * math.pi * i / segs)) for i in range(segs)]
        self.sweep(sec, path, mat, col, **kw)

    def blob(self, center, radii, mat, col=(1, 1, 1), seed=0, lump=0.18, freq=2.2, detail=2, flat_base=0.0, col_var=0.0, **kw):
        """A lumpy sculpted mass (model-tree foliage, shrubs): an icosphere pushed around by low-frequency noise, never a clean ball.
        flat_base: fraction of the height cut flat at the bottom. col_var: per-vertex value variation."""
        v, f = _icosphere(detail)
        rs = np.random.RandomState(seed)
        off = rs.uniform(0, 50, 3)
        d = 1.0 + lump * _NOISE.fbm((v * freq + off).astype(np.float32), 2)
        d2 = 1.0 + lump * 0.35 * _NOISE.fbm((v * freq * 3.1 + off).astype(np.float32), 2)
        p = v * (d * d2)[:, None] * _arr(radii)
        if flat_base:
            zc = -radii[2] * (1 - flat_base * 2)
            p[:, 2] = np.maximum(p[:, 2], zc)
        p = p + _arr(center)
        c = np.broadcast_to(_arr(col), (len(p), 3)).copy()
        if col_var:
            k = 1.0 + col_var * _NOISE.fbm((v * 4.0 + off[::-1]).astype(np.float32), 2)
            # darker underneath, lighter on top: the airbrushed model-tree look
            k = k * (0.82 + 0.25 * np.clip(v[:, 2] * 0.5 + 0.5, 0, 1))
            c = c * k[:, None]
        uv = []
        for tri in f:
            for i in tri:
                x, y, z = v[i]
                uv.append(((math.atan2(y, x) / math.pi) * radii[0] * 1.6, z * radii[2]))
        self.add(p, f, mat, c, uv=uv, soft=True, **kw)

    def hedge(self, lo, hi, mat, col=(1, 1, 1), cell=0.16, rnd=0.14, lump=0.035, seed=0, col_var=0.12, **kw):
        """A clipped hedge: a rounded box with a lumpy sculpted surface, denser than a plain box so the lumps read."""
        lo, hi = _arr(lo), _arr(hi)
        size = hi - lo
        n = np.maximum(np.round(size / cell).astype(int), 1)
        verts, index, faces, uvs = [], {}, [], []

        def vid(i, j, k):
            key = (i, j, k)
            if key not in index:
                index[key] = len(verts)
                verts.append(lo + size * np.array([i / n[0], j / n[1], k / n[2]]))
            return index[key]

        def face(a, b, c, d, ua, ub):
            faces.append((a, b, c, d))
            for q in (a, b, c, d):
                p = verts[q]
                uvs.append((p[ua], p[ub]))

        for i in range(n[0]):
            for k in range(n[2]):
                face(vid(i, 0, k), vid(i + 1, 0, k), vid(i + 1, 0, k + 1), vid(i, 0, k + 1), 0, 2)
                face(vid(i + 1, n[1], k), vid(i, n[1], k), vid(i, n[1], k + 1), vid(i + 1, n[1], k + 1), 0, 2)
        for j in range(n[1]):
            for k in range(n[2]):
                face(vid(n[0], j, k), vid(n[0], j + 1, k), vid(n[0], j + 1, k + 1), vid(n[0], j, k + 1), 1, 2)
                face(vid(0, j + 1, k), vid(0, j, k), vid(0, j, k + 1), vid(0, j + 1, k + 1), 1, 2)
        for i in range(n[0]):
            for j in range(n[1]):
                face(vid(i, j, n[2]), vid(i + 1, j, n[2]), vid(i + 1, j + 1, n[2]), vid(i, j + 1, n[2]), 0, 1)
        V = np.array(verts)
        r = min(rnd, size.min() / 2 * 0.95)
        core_lo, core_hi = lo + r, hi - r
        core_lo[2] = lo[2]  # the base stays square: it stands in the ground
        core = np.clip(V, core_lo, core_hi)
        d = V - core
        ln = np.linalg.norm(d, axis=1, keepdims=True)
        dirn = np.where(ln > 1e-9, d / np.maximum(ln, 1e-9), 0.0)
        V = core + dirn * np.minimum(ln, r)
        rs = np.random.RandomState(seed)
        off = rs.uniform(0, 50, 3)
        nz = _NOISE.fbm((V * 2.6 + off).astype(np.float32), 2) + 0.5 * _NOISE.fbm((V * 7.0 + off).astype(np.float32), 2)
        grow = np.clip((V[:, 2] - lo[2]) / 0.25, 0, 1)
        V = V + dirn * (lump * nz * grow)[:, None] + np.array([0, 0, 1.0]) * (lump * 0.6 * nz * (dirn[:, 2] > 0.5))[:, None]
        c = np.broadcast_to(_arr(col), (len(V), 3)).copy()
        k = 1.0 + col_var * _NOISE.fbm((V * 1.7 + off[::-1]).astype(np.float32), 2)
        k = k * (0.78 + 0.3 * np.clip((V[:, 2] - lo[2]) / max(size[2], 1e-6), 0, 1))
        self.add(V, faces, mat, c * k[:, None], uv=uvs, soft=True, **kw)

    # ---------------------------------------------------------------- out
    def tri_estimate(self):
        return sum(len(f) - 2 for b in self.bufs.values() for f in b.F)

    def to_object(self, name, bevel_width=0.018, bevel_segments=2, smooth_angle=38.0):
        """One mesh object: the bevel group bevelled, joined with the rest, materials from mats, tints in "Color"."""
        obs = []
        for flag in (True, False, "soft"):
            b = self.bufs[flag]
            if not b.F:
                continue
            ob = _mesh_object(name + "_" + str(flag)[0].lower(), b)
            ob.data.shade_smooth()
            if flag != "soft":   # sculpted foliage stays fully smooth: no facets on a leaf mass
                ob.data.set_sharp_from_angle(angle=math.radians(smooth_angle))
            if flag is True and bevel_width > 0:
                m = ob.modifiers.new("bevel", "BEVEL")
                m.limit_method = "ANGLE"
                m.angle_limit = math.radians(30.0)
                m.width = bevel_width
                m.segments = bevel_segments
                m.profile = 0.6
                m.use_clamp_overlap = True
                m.miter_outer = "MITER_ARC"
                m.harden_normals = True
                wn = ob.modifiers.new("wn", "WEIGHTED_NORMAL")
                wn.mode = "FACE_AREA"
                wn.weight = 50
                wn.keep_sharp = True
            obs.append(ob)
        ob = shapes.join(obs, name, part=name)
        me = ob.data
        if "Color" in me.color_attributes:
            me.color_attributes.active_color = me.color_attributes["Color"]
            me.color_attributes.render_color_index = list(me.color_attributes).index(me.color_attributes["Color"])
        return ob


def merge_slots(g, mapping):
    """Merges material slots of a built Geo (the GPU budget: at most 6 slots a building): every face in a slot of mapping
    moves to its target slot, and its vertices' tint takes the ratio of the two slots' flat colours (clipped to 1), so a
    merged piece keeps roughly its colour on the target's surface. Returns the slots left."""
    left = set()
    for b in g.bufs.values():
        if not b.F:
            continue
        C = np.concatenate(b.C, 0)
        done = np.zeros(len(C), bool)
        for i, (f, m) in enumerate(zip(b.F, b.M)):
            if m in mapping:
                dst = mapping[m]
                r = np.asarray(mats.SLOTS[m]["flat"], np.float64) / np.maximum(np.asarray(mats.SLOTS[dst]["flat"], np.float64), 1e-3)
                idx = [v for v in f if not done[v]]
                if idx:
                    C[idx] = np.clip(C[idx] * r, 0.0, 1.0)
                    done[idx] = True
                b.M[i] = dst
            left.add(b.M[i])
        b.C = [C]
    return sorted(left)


def _mesh_object(name, b):
    V = np.concatenate(b.V, 0)
    me = bpy.data.meshes.new(name)
    nl = sum(len(f) for f in b.F)
    me.vertices.add(len(V))
    me.vertices.foreach_set("co", V.astype(np.float32).ravel())
    me.loops.add(nl)
    me.polygons.add(len(b.F))
    starts = np.zeros(len(b.F), np.int32)
    tot = np.fromiter((len(f) for f in b.F), np.int32, len(b.F))
    starts[1:] = np.cumsum(tot)[:-1]
    me.polygons.foreach_set("loop_start", starts)
    me.loops.foreach_set("vertex_index", np.fromiter((i for f in b.F for i in f), np.int32, nl))
    names = []
    idx = np.empty(len(b.F), np.int32)
    lut = {}
    for i, mname in enumerate(b.M):
        if mname not in lut:
            lut[mname] = len(names)
            names.append(mname)
        idx[i] = lut[mname]
    for mname in names:
        me.materials.append(mats.material(mname))
    me.polygons.foreach_set("material_index", idx)
    me.update(calc_edges=True)
    uv = np.concatenate(b.UV, 0).astype(np.float32)
    # metres -> texture space, per slot
    tile = np.array([mats.tile_of(n) for n in names], np.float32).reshape(-1, 2)
    uv = uv / np.repeat(tile[idx], tot, axis=0)
    layer = me.uv_layers.new(name="UVMap")
    layer.data.foreach_set("uv", uv.ravel())
    col = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
    C = np.concatenate(b.C, 0).astype(np.float32)
    A = np.concatenate(b.A, 0).astype(np.float32) if b.A else np.ones(len(C), np.float32)
    rgba = np.concatenate([C, A.reshape(-1, 1)], 1)
    col.data.foreach_set("color", rgba.ravel())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def _poly_normal(p):
    p = _arr(p)
    n = np.zeros(3)
    for i in range(len(p)):
        a, b = p[i], p[(i + 1) % len(p)]
        n += np.cross(a, b)
    ln = np.linalg.norm(n)
    return n / ln if ln > 1e-12 else np.array([0, 0, 1.0])


def _box_uv(v, faces, rot=False):
    """Planar metre UVs per face from its dominant normal axis: walls get (horizontal, z), tops get (x, y)."""
    out = []
    for f in faces:
        p = v[list(f)]
        n = np.abs(_poly_normal(p))
        if n[2] >= n[0] and n[2] >= n[1]:
            uv = p[:, (0, 1)]
        elif n[0] >= n[1]:
            uv = p[:, (1, 2)]
        else:
            uv = p[:, (0, 2)]
        out.append(uv[:, ::-1] if rot else uv)
    return np.concatenate(out, 0) if out else np.zeros((0, 2))


_ICO = {}


def _icosphere(detail=2):
    if detail in _ICO:
        return _ICO[detail]
    t = (1 + 5 ** 0.5) / 2
    v = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9),
         (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    v = [np.array(p, np.float64) / np.linalg.norm(p) for p in v]
    for _ in range(detail):
        cache, nf = {}, []

        def mid(a, b):
            key = (min(a, b), max(a, b))
            if key not in cache:
                m = v[a] + v[b]
                v.append(m / np.linalg.norm(m))
                cache[key] = len(v) - 1
            return cache[key]

        for a, b, c in f:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        f = nf
    _ICO[detail] = (np.array(v), f)
    return _ICO[detail]


# ---------------------------------------------------------------- small helpers shared by the builders

def rot_z(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return np.array([[c, -s, 0, 0], [s, c, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1.0]])


def translate(x, y, z):
    m = np.eye(4)
    m[:3, 3] = (x, y, z)
    return m


def frame(origin, xdir, ydir=None, zdir=(0, 0, 1)):
    """A 4x4 from an origin and axes (columns). ydir defaults to z cross x."""
    x = _arr(xdir) / np.linalg.norm(xdir)
    z = _arr(zdir) / np.linalg.norm(zdir)
    y = np.cross(z, x) if ydir is None else _arr(ydir) / np.linalg.norm(ydir)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x, y, z, origin
    return m


def mirror_x():
    m = np.eye(4)
    m[0, 0] = -1
    return m


def tint(base, rng, value=0.08, hue=0.03):
    """A slightly different shade of a colour: every unit its own."""
    k = 1.0 + rng.uniform(-value, value)
    return (max(base[0] * k * (1 + rng.uniform(-hue, hue)), 0.0), max(base[1] * k, 0.0), max(base[2] * k * (1 + rng.uniform(-hue, hue)), 0.0))


def srgb(hexstr):
    """'#RRGGBB' to linear RGB."""
    h = hexstr.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(((x + 0.055) / 1.055) ** 2.4 if x > 0.04045 else x / 12.92 for x in c)
