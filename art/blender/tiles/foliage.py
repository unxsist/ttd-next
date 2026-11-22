"""Look pass 2 (the notes of step look-2-rich-and-alive, part A): trees with real foliage, undergrowth, meadow plants and
shore plants. Everything is opaque geometry (no masked cards: Nanite draws it cheaply and nothing thins or pops).

Trees: a crown is many leafy clumps. Each clump is a small closed core (the shade inside the crown, and the coverage
from far away) wrapped in leaf clusters: small two-sided polygons shaped like a few leaves, turned outwards and
overlapping like scales. Light and shade are in the vertex colour (lighter on top and outside, darker under and
inside); the light through the leaves comes from the material (two-sided foliage). Normals of the leaves are bent
towards the clump's centre-out direction, so a clump is lit as a soft volume.

Wind data (read by M_TileFoliage, art/unreal/tiles_assets.py): UV1 = (phase 0..1, flutter 0..1) per leaf cluster
(0 on bark and cores); the bend comes from the height above the pivot in the material.

Origin: the foot of the trunk (or the middle of a plant patch) on the ground, Z up, metres.
  tree2_<kind>_<a|b|c>     oak, lime, birch, spruce, poplar, pine, hawthorn, fruit (in blossom)
  cover_<kind>_<a|b|c>     grass (long tufts, a 4 m patch), flowers (a 4 m patch), fern, bush, sapling
  shore_<kind>_<a|b>       reeds, rushes, lily (on the water)
  cover_rock_<a|b|c|stones>, cover_log_<a|b>, cover_stump_<a|b>, cover_molehills_a, cover_bramble_<a|b>   (flora-2: small things)
Usage: bl.sh <label> art/blender/tiles/foliage.py [export] [review] [only=<prefix>] [export=<folder>, default TTD_EXPORT]
"""
import math
import os
import sys

import bpy
import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

# Slots of this pass (sRGB base colours; the Unreal side sets the leaf tints and the foliage master)
C.PALETTE.update({
    "fo2_bark": ((0.36, 0.30, 0.24), 0.9, 0.0),
    "fo2_bark_birch": ((0.84, 0.82, 0.77), 0.85, 0.0),
    "fo2_bark_pine": ((0.55, 0.36, 0.24), 0.9, 0.0),
    "fo2_leaf_oak": ((0.36, 0.45, 0.17), 0.8, 0.0),
    "fo2_leaf_lime": ((0.42, 0.52, 0.19), 0.8, 0.0),
    "fo2_leaf_birch": ((0.50, 0.58, 0.22), 0.8, 0.0),
    "fo2_leaf_poplar": ((0.40, 0.50, 0.20), 0.8, 0.0),
    "fo2_leaf_haw": ((0.33, 0.45, 0.17), 0.8, 0.0),
    "fo2_leaf_fruit": ((0.42, 0.52, 0.21), 0.8, 0.0),
    "fo2_needle": ((0.20, 0.31, 0.19), 0.8, 0.0),
    "fo2_needle_pine": ((0.26, 0.36, 0.20), 0.8, 0.0),
    "fo2_blossom": ((0.96, 0.90, 0.90), 0.8, 0.0),
    "fo2_grass": ((0.46, 0.55, 0.22), 0.85, 0.0),
    "fo2_flower": ((0.95, 0.95, 0.95), 0.8, 0.0),
    "fo2_fern": ((0.33, 0.47, 0.17), 0.8, 0.0),
    "fo2_reed": ((0.50, 0.55, 0.28), 0.8, 0.0),
    "fo2_lily": ((0.26, 0.40, 0.17), 0.5, 0.0),
    # flora-2: the small things (plain asset master; tex_stone on the rocks, art/unreal/tiles_assets.py TEXTURED)
    "dc_rock": ((0.56, 0.54, 0.50), 0.85, 0.0),
    "dc_earth": ((0.38, 0.29, 0.20), 0.95, 0.0),
    "dc_wood": ((0.66, 0.53, 0.38), 0.9, 0.0),
})


class Mesh:
    """Faces with a slot, a colour per face, an optional custom normal per corner and the wind UV1 per face."""

    def __init__(self):
        self.v = []
        self.f = []         # (idx tuple, slot, colour (r, g, b), uv1 (phase, flutter), normals or None)

    def add(self, pts, slot, col, uv1=(0.0, 0.0), normals=None):
        base = len(self.v)
        self.v.extend(tuple(map(float, p)) for p in pts)
        self.f.append((tuple(range(base, base + len(pts))), slot, tuple(float(c) for c in col), uv1, normals))

    def tri_mesh(self, verts, faces, slot, cols, uv1=(0.0, 0.0), normals=None):
        """Shared-vertex triangles (a closed core or a trunk): verts (n, 3), faces (m, 3), cols per face (m, 3)."""
        for k, fc in enumerate(faces):
            ns = None if normals is None else [normals[i] for i in fc]
            self.add([verts[i] for i in fc], slot, cols[k], uv1, ns)

    def to_object(self, name):
        me = bpy.data.meshes.new(name)
        slots = []
        for f in self.f:
            if f[1] not in slots:
                slots.append(f[1])
        me.from_pydata(self.v, [], [f[0] for f in self.f])
        me.update()
        for s in slots:
            me.materials.append(C.material(s))
        me.polygons.foreach_set("material_index", [slots.index(f[1]) for f in self.f])
        me.polygons.foreach_set("use_smooth", [True] * len(self.f))
        uv0 = me.uv_layers.new(name="UVMap")
        uv1 = me.uv_layers.new(name="Wind")
        col = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
        a0, a1, cc, nn = [], [], [], []
        anyn = any(f[4] is not None for f in self.f)
        for idx, _, c, w, ns in self.f:
            for k, i in enumerate(idx):
                p = self.v[i]
                a0.extend((p[0], p[1] + p[2] * 0.5))
                a1.extend((w[0], w[1]))
                cc.extend((min(c[0], 1.0), min(c[1], 1.0), min(c[2], 1.0), 1.0))
                if anyn:
                    nn.append(tuple(ns[k]) if ns is not None else None)
        uv0.data.foreach_set("uv", a0)
        uv1.data.foreach_set("uv", a1)
        col.data.foreach_set("color", cc)
        me.color_attributes.active_color = col
        me.color_attributes.render_color_index = 0
        me.uv_layers.active = uv0
        me.validate()
        if anyn:
            # corners without a given normal keep their face normal
            fn = []
            for p in me.polygons:
                fn.extend([tuple(p.normal)] * p.loop_total)
            nn = [n if n is not None else fn[k] for k, n in enumerate(nn)]
            try:
                me.normals_split_custom_set(nn)
            except Exception as e:     # noqa: BLE001
                print("custom normals not set:", e)
        ob = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob

    def tris(self):
        return sum(len(f[0]) - 2 for f in self.f)


def unit(v):
    v = np.asarray(v, float)
    n = np.linalg.norm(v)
    return v / n if n > 1e-9 else np.array([0, 0, 1.0])


def frame(nrm, roll):
    """Two tangents across a normal, turned by roll."""
    n = unit(nrm)
    t = np.cross(n, [0, 0, 1]) if abs(n[2]) < 0.95 else np.cross(n, [1, 0, 0])
    t = unit(t)
    b = np.cross(n, t)
    c, s = math.cos(roll), math.sin(roll)
    return t * c + b * s, -t * s + b * c


def icosphere(subdiv=1):
    """Unit icosphere: verts (n, 3), faces (m, 3)."""
    t = (1 + 5 ** 0.5) / 2
    v = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
         (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    v = [unit(p) for p in v]
    for _ in range(subdiv):
        cache, nf = {}, []

        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in cache:
                v.append(unit((v[a] + v[b]) / 2))
                cache[k] = len(v) - 1
            return cache[k]
        for a, b, c in f:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        f = nf
    return np.array(v), np.array(f)


SPHERES = {k: icosphere(k) for k in (0, 1, 2)}


# ------------------------------------------------------------------ leaf clusters

def leaf_cluster(m, c, nrm, size, slot, col, rng, phase, shape="broad", centre=None, bend=0.7):
    """A few leaves as one small two-sided polygon fan at c facing nrm. Shapes: broad (three rounded leaves), small
    (one rounded leaf), long (a narrow lance), needle (a spray of needles), blossom (five petals)."""
    t, b = frame(nrm, rng.uniform(0, 2 * math.pi))
    n = unit(nrm)
    outline = []
    # flora-2: fewer points per cluster (a cluster is 2-5 pixels across even at the closest zoom; the triangles are what
    # the thick woods cost at the normal zoom)
    if shape == "broad":
        # three leaves fanned out: a lobed outline of 6 points
        for k in range(6):
            a = 2 * math.pi * k / 6
            lobe = 1.0 if k % 2 == 0 else 0.66
            outline.append((math.cos(a) * lobe, math.sin(a) * lobe * 0.85))
    elif shape == "small":
        for k in range(6):
            a = 2 * math.pi * k / 6
            outline.append((math.cos(a) * (1.0 if k in (0, 3) else 0.6), math.sin(a) * 0.55))
    elif shape == "long":
        outline = [(1.0, 0.0), (0.4, 0.22), (-0.3, 0.2), (-1.0, 0.0), (-0.3, -0.2), (0.4, -0.22)]
    elif shape == "needle":
        outline = [(1.0, 0.0), (0.3, 0.36), (-0.5, 0.42), (-1.0, 0.0), (-0.5, -0.42), (0.3, -0.36)]
    elif shape == "blossom":
        for k in range(8):
            a = 2 * math.pi * k / 8
            outline.append((math.cos(a) * (1.0 if k % 2 == 0 else 0.7), math.sin(a) * (1.0 if k % 2 == 0 else 0.7)))
    cup = 0.12 * size
    pts = [c - n * cup * 0.6]
    for x, y in outline:
        pts.append(c + t * x * size + b * y * size + n * cup * (0.3 + 0.7 * (x * x + y * y)) * 0.5)
    # soft normals: the leaf's own facing bent towards the clump's centre-out direction
    if centre is not None:
        out = [unit((1 - bend) * n + bend * unit(p - centre)) for p in pts]
    else:
        out = [n] * len(pts)
    k = len(outline)
    for i in range(k):
        j = 1 + (i + 1) % k
        tri = [pts[0], pts[1 + i], pts[j]]
        m.add(tri, slot, col, (phase, 1.0), [out[0], out[1 + i], out[j]])


def clump(m, centre, r, slot, rng, base_col, shade_fn, density=1.0, leaf=0.42, shape="broad", core=0.86, flutter_core=0.15, blossom=0.0,
          blossom_col=(1.0, 1.0, 1.0), core_dark=0.7):
    """A leafy clump: a dark core and leaf clusters on its surface. shade_fn(p, d) -> brightness for a point and its
    outward direction."""
    centre = np.asarray(centre, float)
    # the core: a lumpy closed sphere, darker
    sv, sf = SPHERES[1]
    lump = 1.0 + 0.18 * np.sin(sv[:, 0] * 3.1 + rng.uniform(0, 6)) * np.sin(sv[:, 1] * 2.7 + rng.uniform(0, 6))
    cv = centre + sv * (r * core) * lump[:, None] * np.array([1.0, 1.0, 0.8])
    cols = []
    for fc in sf:
        p = cv[fc].mean(0)
        d = unit(p - centre)
        s = shade_fn(p, d) * core_dark      # the core shows more where Nanite drops leaf clusters far away
        cols.append(tuple(base_col * s))
    normals = [unit(p - centre) for p in cv]
    m.tri_mesh(cv, sf, slot, cols, (rng.uniform(0, 1), flutter_core), normals)
    # the leaf clusters
    area = 4 * math.pi * r * r
    count = max(6, int(area / (leaf * leaf * 2.2) * density))
    for _ in range(count):
        d = unit(rng.normal(size=3))
        if d[2] < -0.35 and rng.uniform() < 0.6:
            d[2] = -d[2] * 0.5
            d = unit(d)
        p = centre + d * r * rng.uniform(0.78, 1.04) * np.array([1.0, 1.0, 0.86])
        facing = unit(d * 0.75 + rng.normal(size=3) * 0.35 + np.array([0, 0, 0.25]))
        s = shade_fn(p, d) * rng.uniform(0.9, 1.1)
        hue = rng.uniform(-1, 1)
        col = base_col * s * np.array([1.0 + 0.07 * hue, 1.0, 1.0 - 0.1 * hue])
        if blossom > 0 and rng.uniform() < blossom:
            leaf_cluster(m, p + d * 0.05, facing, leaf * rng.uniform(0.38, 0.55), "fo2_blossom", np.array(blossom_col) * min(1.0, 0.75 + 0.3 * s),
                         rng, rng.uniform(0, 1), shape="blossom", centre=centre)
        else:
            leaf_cluster(m, p, facing, leaf * rng.uniform(0.8, 1.2), slot, col, rng, rng.uniform(0, 1), shape=shape, centre=centre)


# ------------------------------------------------------------------ wood

def limb(m, p0, p1, r0, r1, slot, col, sides=6):
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    ax = unit(p1 - p0)
    t, b = frame(ax, 0.0)
    ring = lambda c, rr: [c + rr * (math.cos(2 * math.pi * k / sides) * t + math.sin(2 * math.pi * k / sides) * b) for k in range(sides)]
    a, c = ring(p0, r0), ring(p1, r1)
    for k in range(sides):
        k2 = (k + 1) % sides
        quad = [a[k], a[k2], c[k2], c[k]]
        ns = [unit(q - (p0 if i < 2 else p1)) for i, q in enumerate(quad)]
        m.add(quad, slot, col, (0.0, 0.0), ns)


def trunk(m, H, r, top, slot, rng, col=(1, 1, 1), lean=0.03, marks=False, flare=True):
    lean_v = np.array([rng.uniform(-lean, lean), rng.uniform(-lean, lean), 0]) * H
    pts = [np.array([0, 0, -0.3])]
    n = 5
    for i in range(1, n + 1):
        f = i / n
        pts.append(np.array([lean_v[0] * f * f, lean_v[1] * f * f, top * f]))
    for i in range(n):
        f0, f1 = i / n, (i + 1) / n
        r0 = r * (1.0 - 0.45 * f0) * (1.35 if (flare and i == 0) else 1.0)
        r1 = r * (1.0 - 0.45 * f1)
        limb(m, pts[i], pts[i + 1], r0, r1, slot, col, sides=8)
    if marks:
        for k in range(8):
            z = rng.uniform(0.4, top * 0.95)
            f = z / top
            c = np.array([lean_v[0] * f * f, lean_v[1] * f * f, z])
            rr = r * (1.0 - 0.45 * f) * 1.04
            limb(m, c, c + [0, 0, rng.uniform(0.05, 0.14)], rr, rr, "fo2_bark", (0.35, 0.33, 0.3), sides=8)
    return pts[-1]


# ------------------------------------------------------------------ kinds

KINDS = {
    #            height, trunk to crown, trunk r, crown centre, crown radii (x, y, z), clump r, leaf size, shape, slot
    # flora-2: shapes one can tell apart from above. The oak is broad and flat with a few big lumps and deep gaps between
    # them; the lime a dense tall dome; the birch airy (few small clumps, room between them, its white leader showing);
    # the poplar a column; hawthorn and fruit small and round, in white and in pink blossom. space: how far apart the
    # clumps keep (x their radii), core: the dark core's darkness (lower is darker), open: share of the crown's
    # volume the clumps keep away from (the gaps one looks into).
    "oak":      dict(H=10.5, th=0.26, tr=0.052, cc=0.60, cr=(0.52, 0.49, 0.30), rc=(0.16, 0.24), leaf=0.34, shape="broad", slot="fo2_leaf_oak", bark="fo2_bark", n=14, space=0.64, core=0.5),
    "lime":     dict(H=12.0, th=0.20, tr=0.036, cc=0.58, cr=(0.34, 0.34, 0.44), rc=(0.14, 0.20), leaf=0.28, shape="broad", slot="fo2_leaf_lime", bark="fo2_bark", n=24, space=0.6, core=0.62),
    "birch":    dict(H=11.5, th=0.40, tr=0.024, cc=0.64, cr=(0.25, 0.24, 0.36), rc=(0.05, 0.08), leaf=0.18, shape="small", slot="fo2_leaf_birch", bark="fo2_bark_birch", n=32, space=0.9, core=0.8, leader=0.92),
    "poplar":   dict(H=15.0, th=0.12, tr=0.026, cc=0.55, cr=(0.13, 0.13, 0.44), rc=(0.07, 0.10), leaf=0.22, shape="small", slot="fo2_leaf_poplar", bark="fo2_bark", n=30),
    "hawthorn": dict(H=5.2, th=0.22, tr=0.05, cc=0.56, cr=(0.48, 0.46, 0.40), rc=(0.16, 0.24), leaf=0.20, shape="small", slot="fo2_leaf_haw", bark="fo2_bark", n=20, blossom=0.34,
                     blossom_col=(1.0, 0.98, 0.94)),
    "fruit":    dict(H=6.0, th=0.30, tr=0.05, cc=0.62, cr=(0.50, 0.48, 0.34), rc=(0.15, 0.22), leaf=0.22, shape="small", slot="fo2_leaf_fruit", bark="fo2_bark", n=20, blossom=0.55,
                     blossom_col=(1.0, 0.66, 0.77)),
}
VARIANTS = {"a": 1.0, "b": 0.82, "c": 0.66}


def broadleaf(kind, var, seed, scale_override=None):
    p = KINDS[kind]
    rng = np.random.default_rng(seed)
    S = scale_override or VARIANTS[var] * rng.uniform(0.95, 1.05)
    H = p["H"] * S
    m = Mesh()
    cr = np.array(p["cr"]) * H
    cc = np.array([0, 0, p["cc"] * H])
    top = trunk(m, H, p["tr"] * H * (1.25 if kind in ("oak", "hawthorn", "fruit") else 1.0), p["th"] * H, p["bark"], rng, marks=kind == "birch")
    base_col = np.array([1.0, 1.0, 1.0])
    z0, z1 = cc[2] - cr[2], cc[2] + cr[2]

    def shade(pt, d):
        # flora-2: deeper shade inside and under the crown, brighter sunlit rims and tops
        t = np.clip((pt[2] - z0) / max(z1 - z0, 1e-3), 0, 1)
        out = np.linalg.norm((pt - cc) / cr)
        return (0.40 + 0.70 * t ** 1.3) * (0.60 + 0.46 * np.clip(out, 0, 1.1)) * (0.78 + 0.30 * np.clip(d[2], -0.4, 1.0))

    if p.get("leader"):
        # the birch's white leader runs up through its airy crown
        limb(m, top, np.array([top[0] * 1.1, top[1] * 1.1, p["leader"] * H]), p["tr"] * H * 0.62, p["tr"] * H * 0.25, p["bark"], (1, 1, 1), sides=6)
    # clumps fill the crown envelope; the outer ones are bigger and carry the silhouette
    n = int(p["n"] * (0.75 + 0.35 * S))
    space = p.get("space", 0.6)
    centres = []
    tries = 0
    while len(centres) < n and tries < 6000:
        tries += 1
        q = rng.uniform(-1, 1, 3)
        if np.linalg.norm(q) > 1.0:
            continue
        q[2] = q[2] * 0.95 + 0.05
        c = cc + q * cr * 0.78
        rr = rng.uniform(*p["rc"]) * H * (0.8 + 0.35 * np.linalg.norm(q))
        if any(np.linalg.norm(c - o) < space * (rr + orr) for o, orr in centres):
            continue
        centres.append((c, rr))
    # branches from the trunk top to the clumps (visible under the crown and in its gaps)
    for c, rr in centres:
        if c[2] < cc[2] + cr[2] * 0.25 and rng.uniform() < 0.75:
            start = np.array([top[0] * 0.9, top[1] * 0.9, p["th"] * H * rng.uniform(0.85, 1.05)])
            limb(m, start, c - unit(c - start) * rr * 0.5, p["tr"] * H * 0.42, p["tr"] * H * 0.16, p["bark"], (1, 1, 1), sides=5)
    for c, rr in centres:
        # flora-2: each clump a little lighter or darker than its neighbours, so the lumps of a crown separate
        lump = rng.uniform(0.84, 1.12)
        clump(m, c, rr, p["slot"], rng, base_col * lump, shade, density=1.15, leaf=p["leaf"] * (0.85 + 0.25 * S), shape=p["shape"], blossom=p.get("blossom", 0.0),
              blossom_col=p.get("blossom_col", (1.0, 1.0, 1.0)), core_dark=p.get("core", 0.7))
    return m, H


# ------------------------------------------------------------------ flora-3: crowns of a few big masses

def spray(m, base, nrm, axis, length, nleaves, slot, col, rng, phase, lobe_c, bend=0.6, spread=1.25, droop=0.0, bright_tip=0.08, width=(0.2, 0.26)):
    """flora-3: a spray of pointed leaves fanned out from one point (a twig's end): each leaf a folded diamond of two
    triangles (the fold catches light on one half and shade on the other, so leaves read one by one up close). nrm: the
    surface's outward facing, axis: where the spray points (along the surface and a little out). Normals are bent
    towards the lobe's centre-out direction so a mass is lit as one soft volume."""
    n = unit(nrm)
    a0 = unit(axis - n * float(np.dot(axis, n)))
    side0 = np.cross(n, a0)
    base = np.asarray(base, float)
    for k in range(nleaves):
        u = (k / max(nleaves - 1, 1)) - 0.5 if nleaves > 1 else 0.0
        ang = u * spread + rng.uniform(-0.15, 0.15)
        d = unit(a0 * math.cos(ang) + side0 * math.sin(ang) + n * rng.uniform(0.05, 0.3) + np.array([0, 0, -droop]))
        s = unit(np.cross(n, d))
        L = length * rng.uniform(0.5, 0.68) * (1.0 - 0.25 * abs(u))
        p0 = base + d * length * 0.08
        tip = p0 + d * L
        mid = p0 + d * L * 0.42
        w = L * rng.uniform(*width)
        fold = n * L * 0.09
        left, right = mid + s * w - fold, mid - s * w - fold
        q = [unit((1 - bend) * n + bend * unit(p - lobe_c)) for p in (p0, left, tip, right)]
        c = np.asarray(col, float) * rng.uniform(0.93, 1.07) * (1.0 + bright_tip * (abs(u) * 2))
        # wound so the face points along nrm (a two-sided material flips the normal on a face seen from behind)
        m.add([p0, tip, left], slot, c, (phase, 1.0), [q[0], q[2], q[1]])
        m.add([p0, right, tip], slot, c * 0.94, (phase, 1.0), [q[0], q[3], q[2]])


# Per kind: how the crown is laid out in masses. ring/top: masses round the edge and over the middle; mr: a mass's radius
# (x the crown's x radius); lobes: sub-lobes per mass; spray: spray length (m at scale 1); per_m2: sprays a square metre
# of lobe surface; under: share of the underside kept (an open underside shows the limbs and reads dark).
MASSES = {
    "oak": dict(ring=(5, 5, 4), top=(3, 2, 2), ring_r=0.64, ring_z=(-0.3, 0.05), top_z=(0.3, 0.55), mr=0.41, lobes=3, spray=0.85, leaves=6,
                per_m2=4.0, under=0.5, core=0.75, limb_r=0.5, core_r=0.66, depth=(0.66, 1.04), dens=(1.0, 0.86, 1.0)),
    # the lime: a tall rounded dome of many masses in two tiers, denser and calmer than the oak
    "lime": dict(ring=(6, 6, 5), top=(4, 3, 3), ring_r=0.62, ring_z=(-0.5, -0.05), top_z=(0.15, 0.55), mr=0.5, lobes=3, spray=0.85, leaves=6,
                 per_m2=5.6, under=0.5, core=0.75, limb_r=0.45, core_r=0.62, depth=(0.64, 1.04)),
    # the birch: airy, small masses hanging off thin limbs up a white leader, every spray drooping
    "birch": dict(ring=(6, 5, 4), top=(3, 3, 2), ring_r=0.62, ring_z=(-0.55, 0.25), top_z=(0.35, 0.75), mr=0.5, lobes=3, spray=0.62, leaves=5,
                  per_m2=6.5, under=0.8, core=0.72, limb_r=0.3, core_r=0.5, depth=(0.55, 1.06), droop=0.5),
    # the poplar: a flame, masses stacked up a column and tapering to a point, its sprays pointing up
    # hawthorn and fruit: small round crowns in blossom (white, pink): bunches of flowers in place of some sprays
    # day nature-look: denser and lighter inside than flora-3's first try (it read lumpy), blossom in bigger bunches
    "hawthorn": dict(ring=(6, 5, 5), top=(3, 2, 2), ring_r=0.6, ring_z=(-0.35, 0.1), top_z=(0.25, 0.55), mr=0.42, lobes=3, spray=0.55, leaves=5,
                     per_m2=8.0, under=0.55, core=0.7, limb_r=0.5, core_r=0.6, depth=(0.66, 1.04), bunch=(0.26, 0.36)),
    "fruit": dict(ring=(5, 5, 4), top=(3, 2, 2), ring_r=0.66, ring_z=(-0.3, 0.1), top_z=(0.25, 0.55), mr=0.42, lobes=3, spray=0.58, leaves=5,
                  per_m2=8.0, under=0.55, core=0.7, limb_r=0.55, core_r=0.6, depth=(0.66, 1.04), bunch=(0.26, 0.36)),
    "poplar": dict(column=(9, 8, 7), mr=1.15, lobes=3, spray=0.7, leaves=5, per_m2=7.0, under=0.6, core=0.72, limb_r=0.35, core_r=0.55,
                   depth=(0.6, 1.05), up=0.7, ring=(0, 0, 0), top=(0, 0, 0)),
}


def massed(kind, var, seed):
    """flora-3: a broadleaf crown of a few large masses with gaps between them and the main limbs showing through; each
    mass a few lobes, each lobe a dark core under a coat of leaf sprays (dense and calm on top, open and drooping
    underneath, the leaves breaking the silhouette)."""
    p, q = KINDS[kind], MASSES[kind]
    vi = "abc".index(var)
    rng = np.random.default_rng(seed)
    S = VARIANTS[var] * rng.uniform(0.95, 1.05)
    H = p["H"] * S
    m = Mesh()
    cr = np.array(p["cr"]) * H
    cc = np.array([0, 0, p["cc"] * H])
    tr = p["tr"] * H * (1.25 if kind in ("oak", "hawthorn", "fruit") else 1.0)
    top = trunk(m, H, tr, p["th"] * H, p["bark"], rng, marks=kind == "birch")
    if p.get("leader"):
        # the birch's white leader runs up through its airy crown
        limb(m, top, np.array([top[0] * 1.1, top[1] * 1.1, p["leader"] * H]), tr * 0.62, tr * 0.25, p["bark"], (1, 1, 1), sides=6)
    # the masses
    masses = []
    nr, nt = q["ring"][vi], q["top"][vi]
    a0 = rng.uniform(0, 2 * math.pi)
    for k in range(nr):
        a = a0 + 2 * math.pi * (k + rng.uniform(-0.18, 0.18)) / nr
        rad = q["ring_r"] * rng.uniform(0.9, 1.08)
        c = cc + np.array([math.cos(a) * cr[0] * rad, math.sin(a) * cr[1] * rad, rng.uniform(*q["ring_z"]) * cr[2]])
        masses.append((c, q["mr"] * cr[0] * rng.uniform(0.88, 1.1)))
    if q.get("column"):
        nc = q["column"][vi]
        for k in range(nc):
            f = k / (nc - 1)
            a = a0 + k * 2.4
            off = rng.uniform(0.05, 0.3) * (1.0 - 0.6 * f)
            c = cc + np.array([math.cos(a) * cr[0] * off, math.sin(a) * cr[1] * off, (-0.82 + 1.6 * f) * cr[2]])
            prof = 0.7 + f / 0.3 * 0.3 if f < 0.3 else 1.0 - (f - 0.3) / 0.7 * 0.72        # a flame: widest a third up
            masses.append((c, q["mr"] * cr[0] * prof * rng.uniform(0.9, 1.1)))
    for k in range(nt):
        a = a0 + math.pi / max(nr, 1) + 2 * math.pi * k / max(nt, 1) + rng.uniform(-0.4, 0.4)
        rad = rng.uniform(0.0, 0.28) if nt > 1 else rng.uniform(0.0, 0.12)
        c = cc + np.array([math.cos(a) * cr[0] * rad, math.sin(a) * cr[1] * rad, rng.uniform(*q["top_z"]) * cr[2]])
        masses.append((c, q["mr"] * cr[0] * rng.uniform(0.95, 1.12)))
    # lobes: a mass is a few overlapping balls (a cumulus, not a sphere)
    lobes = []          # (centre, radius, mass index)
    for i, (c, R) in enumerate(masses):
        lobes.append((c, R * 0.78, i))
        outw = unit(np.array([c[0], c[1], 0.0]) + np.array([0, 0, 0.6 * R]))
        for _ in range(q["lobes"] - 1):
            d = unit(outw * 0.6 + rng.normal(size=3) * 0.7 + np.array([0, 0, 0.25]))
            lobes.append((c + d * R * rng.uniform(0.45, 0.6), R * rng.uniform(0.52, 0.66), i))
    # the limbs: the trunk forks into heavy limbs that run up and out to every mass (they show in the gaps and under
    # the crown), each ending in two or three twigs into its lobes
    fork = np.array([top[0], top[1], p["th"] * H])
    for i, (c, R) in enumerate(masses):
        out = np.array([c[0], c[1], 0.0])
        knee = fork + out * 0.45 + np.array([0, 0, (c[2] - fork[2]) * 0.45])
        r0 = tr * q["limb_r"] * (1.15 if c[2] < cc[2] + 0.2 * cr[2] else 0.85)
        limb(m, fork - np.array([0, 0, 0.3]), knee, r0, r0 * 0.68, p["bark"], (1, 1, 1), sides=6)
        end = c - unit(c - knee) * R * 0.3
        limb(m, knee, end, r0 * 0.68, r0 * 0.36, p["bark"], (1, 1, 1), sides=5)
        for lc, lr, li in lobes:
            if li == i and np.linalg.norm(lc - c) > 1e-6:
                limb(m, end, lc - unit(lc - end) * lr * 0.35, r0 * 0.3, r0 * 0.12, p["bark"], (1, 1, 1), sides=4)
    z0, z1 = cc[2] - cr[2], cc[2] + cr[2] * 1.2

    def shade(pt, dl):
        t = np.clip((pt[2] - z0) / (z1 - z0), 0, 1)
        out = np.clip(np.linalg.norm((pt - cc)[:2] / cr[:2]), 0, 1.3)
        # lit tops (they reach the vertex colour's ceiling, as flora-2's did), deep shade underneath and inside
        return (0.40 + 0.78 * t ** 1.2) * (0.60 + 0.52 * np.clip(dl[2], -0.7, 1.0)) * (0.84 + 0.26 * out)

    def inside(pt, skip):
        for j, (lc, lr, _) in enumerate(lobes):
            if j != skip and np.linalg.norm(pt - lc) < lr * 0.86:
                return True
        return False
    leaf_len = q["spray"] * (0.8 + 0.25 * S)
    lift = q.get("lift", 1.16)        # the open crowns show more of their shaded inside: lifted to today's mean brightness
    mass_b = rng.uniform(0.84, 1.12, len(masses))      # each mass a little lighter or darker: the masses separate
    for j, (lc, lr, mi) in enumerate(lobes):
        # the core: what one sees between the sprays (the shade inside the crown); not too dark, since far away Nanite
        # thins the sprays and the cores carry the crown's tone
        sv, sf = SPHERES[1]
        lump = 1.0 + 0.15 * np.sin(sv[:, 0] * 3.1 + rng.uniform(0, 6)) * np.sin(sv[:, 1] * 2.7 + rng.uniform(0, 6))
        cv = lc + sv * (lr * q["core_r"]) * lump[:, None] * np.array([1.0, 1.0, 0.85])
        cols = [tuple(np.ones(3) * shade(cv[fc].mean(0), unit(cv[fc].mean(0) - lc)) * q["core"] * lift) for fc in sf]
        m.tri_mesh(cv, sf, p["slot"], cols, (rng.uniform(0, 1), 0.15), [unit(v - lc) for v in cv])
        # the sprays
        lump_b = mass_b[mi] * rng.uniform(0.95, 1.05)
        count = int(4 * math.pi * lr * lr * q["per_m2"] * q.get("dens", (1.0, 1.0, 1.0))[vi])
        for _ in range(count):
            d = unit(rng.normal(size=3))
            if d[2] < -0.15 and rng.uniform() > q["under"]:
                continue
            pt = lc + d * lr * rng.uniform(*q["depth"]) * np.array([1.0, 1.0, 0.9])
            if inside(pt, j):
                continue        # hidden inside the next lobe: not drawn at all
            facing = unit(d + rng.normal(size=3) * 0.25 + np.array([0, 0, 0.2]))
            tang = unit(np.cross(d, unit(rng.normal(size=3))))
            axis = unit(tang + d * rng.uniform(0.35, 0.8) + np.array([0, 0, q.get("up", 0.0)]))
            droop = 0.55 if d[2] < -0.1 else (0.25 if d[2] < 0.3 else 0.0)
            droop = max(droop, q.get("droop", 0.0) * (0.6 + 0.4 * rng.uniform()))
            col = np.ones(3) * shade(pt, d) * lump_b * lift
            hue = rng.uniform(-1, 1)
            col = col * np.array([1.0 + 0.06 * hue, 1.0, 1.0 - 0.08 * hue])
            if p.get("blossom", 0.0) > 0 and d[2] > -0.3 and rng.uniform() < p["blossom"]:
                bc = np.array(p.get("blossom_col", (1.0, 1.0, 1.0))) * min(1.0, 0.72 + 0.3 * shade(pt, d))
                for _ in range(3):
                    leaf_cluster(m, pt + rng.normal(size=3) * leaf_len * 0.22 + d * 0.06, unit(facing + rng.normal(size=3) * 0.3), leaf_len * rng.uniform(*q.get("bunch", (0.2, 0.28))),
                                 "fo2_blossom", bc, rng, rng.uniform(0, 1), shape="blossom", centre=lc)
                continue
            spray(m, pt, facing, axis, leaf_len * rng.uniform(0.85, 1.15), q["leaves"], p["slot"], col, rng, rng.uniform(0, 1), lc, droop=droop)
    return m, H


# today's reach and height per tree (flora-2's measured meshes): a new crown is fitted to them so the game's placing
# (WbCover.cpp CrownM, the scale beside track) stays exactly as it was
FIT = {"oak": ((6.92, 10.53), (5.30, 8.14), (4.53, 6.65)), "lime": ((5.12, 11.74), (4.72, 10.37), (3.55, 8.14)),
       "birch": ((3.10, 10.96), (2.59, 8.93), (1.91, 7.03)), "poplar": ((2.80, 14.27), (2.69, 11.24), (2.22, 9.38)),
       "hawthorn": ((3.19, 5.45), (2.46, 4.37), (1.97, 3.45)), "fruit": ((3.61, 6.20), (2.93, 5.40), (2.37, 3.98)), "spruce": ((3.84, 12.03), (2.95, 9.66), (2.32, 7.58)),
       "pine": ((3.62, 13.14), (3.14, 10.84), (2.40, 8.62))}
# the kinds whose new crowns are in; the others keep flora-2's builder (spruce3 and pine3 were made and tried in the game
# but read merely different, not better; hawthorn and fruit came out smaller and lumpier than flora-2's)
FLORA3 = ("oak", "lime", "birch", "poplar")


def fitted(build, kind, var, seed):
    m, H = build(kind, var, seed)
    v = np.array(m.v)
    R0, H0 = FIT[kind]["abc".index(var)]
    sxy = R0 / max(np.sqrt((v[:, :2] ** 2).sum(1)).max(), 1e-6)
    sz = H0 / max(v[:, 2].max(), 1e-6)
    print(f"flora3 fit {kind}_{var}: xy x{sxy:.3f} z x{sz:.3f}")
    m.v = [(x * sxy, y * sxy, z * sz) for x, y, z in m.v]
    return m, H


def spruce3(var, seed):
    """flora-3: the spruce in real whorls: a narrow dark core, tiers of branches with clear gaps between them, each
    branch a row of flat needle sprays that droop along it and turn up at the tip; tier tops lit, undersides dark."""
    rng = np.random.default_rng(seed)
    S = VARIANTS[var] * rng.uniform(0.95, 1.05)
    m = Mesh()
    H = 12.0 * S
    trunk(m, H, 0.025 * H, 0.95 * H, "fo2_bark", rng, lean=0.01)
    slot = "fo2_needle"
    sides, z_base, r_base = 8, 0.11 * H, 0.27 * H
    tip = (0, 0, H * 0.985)
    ring = [(math.cos(2 * math.pi * k / sides) * r_base * 0.45, math.sin(2 * math.pi * k / sides) * r_base * 0.45, z_base + 0.4) for k in range(sides)]
    for k in range(sides):
        a, b = ring[k], ring[(k + 1) % sides]
        nn = [unit((a[0], a[1], r_base * 0.3)), unit((b[0], b[1], r_base * 0.3)), (0, 0, 1)]
        m.add([a, b, tip], slot, (0.16, 0.18, 0.17), (0.0, 0.05), nn)
    tiers = int(9 + 3 * S)
    for t in range(tiers):
        f = t / (tiers - 1)
        z = z_base + (H * 0.93 - z_base) * f ** 0.85
        reach = r_base * (1.0 - f) ** 0.95 + 0.35 * S
        nb = max(5, int(11 * (1.0 - f * 0.5)))
        for k in range(nb):
            a = 2 * math.pi * (k + rng.uniform(-0.25, 0.25)) / nb + t * 0.7
            d = np.array([math.cos(a), math.sin(a), 0.0])
            side = np.cross([0, 0, 1.0], d)
            L = reach * rng.uniform(0.82, 1.05)
            nsp = max(3, int(L / 0.42) + 1)
            for sidx in range(nsp):
                u = (sidx + 0.6) / nsp
                # the branch dips along its length and its tip turns back up
                p = np.array([0, 0, z]) + d * L * u + np.array([0, 0, -0.42 * L * u * u + 0.55 * max(0.0, u - 0.8) * L * 0.4])
                up = 1.0 if u < 0.85 else 1.6
                ax = unit(d + np.array([0, 0, -0.45 * u + (0.5 if u > 0.85 else 0.0)]))
                shade_v = (0.42 + 0.5 * f ** 0.8) * (0.5 + 0.62 * u) * rng.uniform(0.9, 1.1)
                spray(m, p, unit(np.array([0, 0, up]) + side * rng.uniform(-0.3, 0.3)), ax, 1.2 * (0.8 + 0.3 * S) * (1.1 - 0.3 * u), 6, slot,
                      np.ones(3) * min(shade_v, 1.0), rng, rng.uniform(0, 1), np.array([0, 0, z - 0.4 * L]), bend=0.45, spread=2.2, droop=0.35 * u,
                      bright_tip=0.12, width=(0.1, 0.14))
    return m, H


def pine3(var, seed):
    """flora-3: the pine: a tall bare trunk, limbs out to a few flat pads of needle sprays with gaps between them; each
    pad a dark flat core, its sprays radiating out and a little up (lit tops, dark undersides)."""
    rng = np.random.default_rng(seed)
    S = VARIANTS[var] * rng.uniform(0.95, 1.05)
    m = Mesh()
    H = 13.0 * S
    top = trunk(m, H, 0.024 * H, 0.74 * H, "fo2_bark_pine", rng, lean=0.04)
    slot = "fo2_needle_pine"
    npad = int(7 * (0.7 + 0.3 * S)) + 1
    pads = []
    a0 = rng.uniform(0, 2 * math.pi)
    for k in range(npad):
        a = a0 + 2.4 * k
        rad = (0.06 + 0.13 * rng.uniform(0.3, 1.0)) * H if k else 0.02 * H
        z = (0.97 - 0.2 * (k / npad) - rng.uniform(0, 0.06)) * H if k else 0.95 * H
        pads.append((np.array([top[0] + math.cos(a) * rad, top[1] + math.sin(a) * rad, z]), rng.uniform(0.1, 0.135) * H))
    for c, pr in pads:
        limb(m, np.array([top[0], top[1], min(c[2] - 0.1 * H, top[2])]), c - np.array([0, 0, 0.2]), 0.011 * H, 0.004 * H, "fo2_bark_pine", (1, 1, 1), sides=5)
        sv, sf = SPHERES[1]
        cv = c + sv * np.array([pr * 0.42, pr * 0.42, pr * 0.14]) - np.array([0, 0, 0.3])
        m.tri_mesh(cv, sf, slot, [(0.3, 0.3, 0.3)] * len(sf), (rng.uniform(0, 1), 0.1), [unit((v - c) * [1, 1, 3]) for v in cv])
        for ring, nsp, rr, up in ((0, 12, 0.85, 0.1), (1, 8, 0.5, 0.35), (2, 4, 0.12, 0.8)):
            for k in range(nsp):
                a = 2 * math.pi * (k + rng.uniform(-0.3, 0.3)) / nsp + ring
                d = np.array([math.cos(a), math.sin(a), 0.0])
                pt = c + d * pr * rr * rng.uniform(0.8, 1.05) + np.array([0, 0, 0.14 * ring])
                sh = (0.6 + 0.2 * ring + 0.2 * (c[2] / H - 0.75)) * rng.uniform(0.9, 1.1)
                spray(m, pt, unit(np.array([0, 0, 1.0]) + d * 0.3), unit(d + np.array([0, 0, up])), pr * 0.75, 6, slot, np.ones(3) * min(sh, 1.0), rng, rng.uniform(0, 1),
                      c - np.array([0, 0, pr * 0.5]), bend=0.5, spread=1.6, droop=0.1, bright_tip=0.1, width=(0.1, 0.14))
    return m, H


def spruce4(var, seed):
    """day nature-look: the spruce as the target draws it: fewer tiers (9-12) with clear shaded gaps between them, each
    tier a skirt of long branches that droop and turn up at the tips, needle clusters bigger and brighter at the tips
    and on the tiers' tops, the inner cone dark; a jagged layered outline instead of flora-2's smooth dark spike."""
    rng = np.random.default_rng(seed)
    S = VARIANTS[var] * rng.uniform(0.95, 1.05)
    m = Mesh()
    H = 12.0 * S
    trunk(m, H, 0.025 * H, 0.95 * H, "fo2_bark", rng, lean=0.01)
    slot = "fo2_needle"
    sides, z_base, r_base = 10, 0.07 * H, 0.29 * H
    core_v = [(math.cos(2 * math.pi * k / sides) * r_base * 0.42, math.sin(2 * math.pi * k / sides) * r_base * 0.42, z_base + 0.6) for k in range(sides)]
    tip = (0, 0, H * 0.985)
    for k in range(sides):
        a, b = core_v[k], core_v[(k + 1) % sides]
        nn = [unit((a[0], a[1], r_base * 0.5)), unit((b[0], b[1], r_base * 0.5)), (0, 0, 1)]
        m.add([a, b, tip], slot, (0.2, 0.22, 0.21), (0.0, 0.05), nn)
    tiers = int(10 * (0.75 + 0.25 * S)) + 1
    for t in range(tiers):
        f = t / (tiers - 1)
        z = z_base + (H * 0.93 - z_base) * f ** 0.9 + rng.uniform(-0.1, 0.1) * H / tiers
        reach = r_base * (1.0 - f) ** 0.9 + 0.3 * S
        nb = max(5, int(11 * (1.0 - f * 0.5)))
        for k in range(nb):
            a = 2 * math.pi * (k + rng.uniform(-0.3, 0.3)) / nb + t * 0.9
            d = np.array([math.cos(a), math.sin(a), 0.0])
            side = np.cross(d, [0, 0, 1])
            L = reach * rng.uniform(0.82, 1.08)
            steps = max(3, int(L / 0.3))
            for s_ in range(steps):
                u = (s_ + 0.5) / steps
                # a skirt: the branch droops along its length, the tip turns back up a little
                dz = -0.5 * L * u * u + 0.35 * L * max(0.0, u - 0.82) + 0.1
                p = np.array([0, 0, z]) + d * L * u + np.array([0, 0, dz])
                lit = (0.42 + 0.58 * f ** 0.7) * (0.45 + 0.75 * u ** 1.3) * rng.uniform(0.9, 1.1)
                facing = unit(np.array([0, 0, 1.0]) + d * (0.3 + 0.6 * u) + rng.normal(size=3) * 0.22)
                size = 0.5 * (0.8 + 0.3 * S) * (0.85 + 0.45 * u)
                for w in ((0.0,) if u < 0.4 else (-0.5, 0.5)):
                    leaf_cluster(m, p + side * (w * 0.35 + rng.uniform(-0.1, 0.1)) * size, facing, size, slot, np.ones(3) * min(lit, 1.05), rng, rng.uniform(0, 1),
                                 shape="needle", centre=np.array([0, 0, z - 0.35 * L]), bend=0.5)
                # the tier's dark underside: a few clusters facing down under the branch
                if u > 0.3 and s_ % 2 == 0:
                    leaf_cluster(m, p - np.array([0, 0, 0.18 * size]), unit(np.array([0, 0, -1.0]) + d * 0.4), size * 0.8, slot,
                                 np.ones(3) * lit * 0.45, rng, rng.uniform(0, 1), shape="needle", centre=np.array([0, 0, z]), bend=0.4)
    return m, H


# day nature-look: the kinds built by this pass's builders (spruce4; massed crowns for hawthorn and fruit, fitted to
# flora-2's reach and height so the game's placing is unchanged)
DAY = ("spruce", "hawthorn", "fruit")


def conifer(kind, var, seed):
    """Spruce: tiers of drooping branch sprays round a dark cone. Pine: a tall bare trunk and a few flat needle clumps."""
    rng = np.random.default_rng(seed)
    S = VARIANTS[var] * rng.uniform(0.95, 1.05)
    m = Mesh()
    if kind == "spruce":
        H = 12.0 * S
        trunk(m, H, 0.025 * H, 0.95 * H, "fo2_bark", rng, lean=0.01)
        slot = "fo2_needle"
        # the dark inner cone
        sides = 10
        z_base = 0.08 * H
        r_base = 0.26 * H
        core_v = []
        for k in range(sides):
            a = 2 * math.pi * k / sides
            core_v.append((math.cos(a) * r_base * 0.5, math.sin(a) * r_base * 0.5, z_base + 0.4))
        tip = (0, 0, H * 0.97)
        for k in range(sides):
            a, b = core_v[k], core_v[(k + 1) % sides]
            nn = [unit((a[0], a[1], r_base * 0.5)), unit((b[0], b[1], r_base * 0.5)), (0, 0, 1)]
            m.add([a, b, tip], slot, (0.24, 0.26, 0.25), (0.0, 0.05), nn)
        # flora-2: full drooping tiers with a darker core and lighter tips, so the layers read from above
        tiers = int(14 * (0.7 + 0.3 * S)) + 2
        for t in range(tiers):
            f = t / (tiers - 1)
            z = z_base + (H * 0.94 - z_base) * f ** 0.92
            reach = r_base * (1.0 - f) ** 0.92 + 0.25 * S
            nb = max(6, int(13 * (1.0 - f * 0.55)))
            for k in range(nb):
                a = 2 * math.pi * (k + rng.uniform(-0.3, 0.3)) / nb + t * 0.6
                d = np.array([math.cos(a), math.sin(a), 0.0])
                L = reach * rng.uniform(0.8, 1.05)
                steps = max(3, int(L / 0.27))
                for s in range(steps):
                    u = (s + 0.5) / steps
                    p = np.array([0, 0, z]) + d * L * u + np.array([0, 0, -0.32 * L * u * u + 0.1])
                    shade_v = (0.5 + 0.5 * f) * (0.55 + 0.62 * u) * rng.uniform(0.9, 1.1)
                    facing = unit(np.array([0, 0, 1.0]) + d * 0.5 + rng.normal(size=3) * 0.25)
                    leaf_cluster(m, p + np.cross(d, [0, 0, 1]) * rng.uniform(-0.12, 0.12) * L, facing, 0.58 * (0.75 + 0.35 * S) * (1.15 - 0.4 * u), slot, np.array([1, 1, 1]) * shade_v, rng, rng.uniform(0, 1),
                                 shape="needle", centre=np.array([0, 0, z - 0.3 * L]), bend=0.55)
        return m, H
    # pine
    H = 13.0 * S
    top = trunk(m, H, 0.024 * H, 0.70 * H, "fo2_bark_pine", rng, lean=0.04)
    slot = "fo2_needle_pine"
    cc = np.array([top[0], top[1], 0.80 * H])
    z0, z1 = 0.62 * H, 0.98 * H

    def shade(pt, d):
        t = np.clip((pt[2] - z0) / (z1 - z0), 0, 1)
        return (0.6 + 0.48 * t) * (0.85 + 0.2 * np.clip(d[2], -0.4, 1))
    for k in range(int(9 * (0.7 + 0.3 * S))):
        a = rng.uniform(0, 2 * math.pi)
        rad = rng.uniform(0.2, 1.0) * 0.17 * H
        c = cc + np.array([math.cos(a) * rad, math.sin(a) * rad, rng.uniform(-0.12, 0.14) * H])
        rr = rng.uniform(0.075, 0.11) * H
        limb(m, np.array([top[0], top[1], c[2] - 0.12 * H]), c, 0.012 * H, 0.005 * H, "fo2_bark_pine", (1, 1, 1), sides=5)
        clump(m, c, rr, slot, rng, np.array([1.0, 1.0, 1.0]), shade, leaf=0.42, shape="needle", core=0.78)
    return m, H


# ------------------------------------------------------------------ ground cover

def blade(m, base, height, width, lean_dir, lean, slot, col_lo, col_hi, phase, segs=3, rng=None):
    """A grass blade: a tapering curved strip from base, leaning by `lean` (0..1) towards lean_dir."""
    base = np.asarray(base, float)
    side = unit(np.cross(np.append(lean_dir, 0.0), [0, 0, 1])) * width * 0.5
    pts_l, pts_r, cols = [], [], []
    for s in range(segs + 1):
        u = s / segs
        p = base + np.array([lean_dir[0], lean_dir[1], 0]) * lean * height * u * u + np.array([0, 0, height * u * (1 - 0.35 * lean * u)])
        w = 1.0 - u * 0.9
        pts_l.append(p - side * w)
        pts_r.append(p + side * w)
        cols.append(col_lo * (1 - u) + col_hi * u)
    nrm = unit(np.cross(side, [0, 0, 1]) + np.array([0, 0, 0.8]))
    for s in range(segs):
        if s == segs - 1:
            tip = (pts_l[s + 1] + pts_r[s + 1]) / 2
            m.add([pts_l[s], pts_r[s], tip], slot, tuple((cols[s] + cols[s + 1]) / 2), (phase, 0.35 + 0.65 * (s + 1) / segs), [nrm] * 3)
        else:
            m.add([pts_l[s], pts_r[s], pts_r[s + 1], pts_l[s + 1]], slot, tuple((cols[s] + cols[s + 1]) / 2), (phase, 0.3 + 0.7 * (s + 1) / segs), [nrm] * 4)


def tuft(m, c, rng, height, blades, slot="fo2_grass", spread=0.16, width=0.13, dry=0.0):
    c = np.asarray(c, float)
    lo = np.array([0.55, 0.62, 0.5])
    hi = np.array([1.05, 1.05, 0.9]) * (1 + 0.15 * dry) * np.array([1.0 + 0.12 * dry, 1.0, 1.0 - 0.25 * dry])
    for _ in range(blades):
        a = rng.uniform(0, 2 * math.pi)
        off = np.array([math.cos(a), math.sin(a)]) * rng.uniform(0, spread)
        blade(m, c + np.append(off, 0.0) - [0, 0, 0.02], height * rng.uniform(0.6, 1.15), width * rng.uniform(0.8, 1.2), np.array([math.cos(a), math.sin(a)]),
              rng.uniform(0.25, 0.7), slot, lo * rng.uniform(0.9, 1.1), hi * rng.uniform(0.9, 1.08), rng.uniform(0, 1))


def flower(m, c, rng, height, colour, size=0.07):
    c = np.asarray(c, float)
    lean = rng.normal(size=2) * 0.08
    top = c + np.array([lean[0], lean[1], height])
    limb(m, c, top, 0.016, 0.012, "fo2_grass", (0.6, 0.7, 0.5), sides=3)
    leaf_cluster(m, top, np.array([lean[0], lean[1], 1.0]), size, "fo2_flower", np.array(colour), rng, rng.uniform(0, 1), shape="blossom", centre=top - [0, 0, 0.1], bend=0.3)


FLOWERS = {"white": (0.95, 0.94, 0.88), "yellow": (0.98, 0.80, 0.16), "purple": (0.55, 0.38, 0.75), "pink": (0.92, 0.62, 0.70)}


# flora-2: the flower patches lean to one colour family each (white-led, yellow-led, lilac and pink), as the drifts of
# the ground do (WbCover.cpp picks the variant from the same field the land material reads)
FLOWER_MIX = {"a": [0.72, 0.14, 0.07, 0.07], "b": [0.18, 0.68, 0.07, 0.07], "c": [0.25, 0.13, 0.38, 0.24]}


def grass_patch(seed, flowers=False, size=4.0, mix=None):
    """A patch of long grass tufts (and wildflowers), size x size metres round the origin."""
    rng = np.random.default_rng(seed)
    m = Mesh()
    n = int(size * size * (2.2 if not flowers else 1.5))
    for _ in range(n):
        c = rng.uniform(-size / 2 + 0.2, size / 2 - 0.2, 2)
        if np.linalg.norm(c) > size * 0.55 and rng.uniform() < 0.6:       # rounder patch
            continue
        tuft(m, np.append(c, 0.0), rng, rng.uniform(0.55, 1.05), int(rng.integers(12, 19)), spread=0.22, dry=rng.uniform(0, 0.8))
    if flowers:
        groups = int(size * size * 0.65)
        kinds = list(FLOWERS)
        for g in range(groups):
            gc = rng.uniform(-size / 2 + 0.3, size / 2 - 0.3, 2)
            col = FLOWERS[kinds[int(rng.choice(4, p=mix or [0.45, 0.33, 0.12, 0.10]))]]
            for _ in range(int(rng.integers(3, 8))):
                c = gc + rng.normal(size=2) * 0.28
                flower(m, np.append(c, 0.0), rng, rng.uniform(0.45, 0.85), np.array(col) * rng.uniform(0.9, 1.05), size=rng.uniform(0.1, 0.16))
    return m


def fern(seed, size=1.2):
    rng = np.random.default_rng(seed)
    m = Mesh()
    fronds = int(rng.integers(10, 14))
    for k in range(fronds):
        a = 2 * math.pi * k / fronds + rng.uniform(-0.2, 0.2)
        d = np.array([math.cos(a), math.sin(a), 0.0])
        L = size * rng.uniform(0.7, 1.0)
        steps = 9
        prev = np.array([0, 0, 0.02])
        phase = rng.uniform(0, 1)
        for s in range(1, steps + 1):
            u = s / steps
            p = d * L * u * 0.85 + np.array([0, 0, 2.2 * L * u * (1 - u) * (1.1 - 0.4 * u) + 0.02])
            side = unit(np.cross(d, [0, 0, 1]))
            w = 0.22 * L * (1 - u * 0.7)
            nrm = unit(np.array([0, 0, 1]) + d * 0.3)
            shade = 0.7 + 0.35 * u
            col = (shade, shade, shade * 0.95)
            m.add([prev - side * 0.012, prev + side * 0.012, p + side * 0.012, p - side * 0.012], "fo2_fern", (0.6, 0.65, 0.5), (phase, u), [nrm] * 4)
            for sgn in (-1, 1):       # leaflets
                q0 = (prev + p) / 2
                q1 = q0 + side * sgn * w + d * w * 0.4
                m.add([prev, q1, p], "fo2_fern", col, (phase, u), [nrm] * 3)
            prev = p
    return m


def bush(seed, H=1.8, slot="fo2_leaf_haw", blossom=0.0):
    rng = np.random.default_rng(seed)
    m = Mesh()
    cr = np.array([0.55, 0.55, 0.45]) * H
    cc = np.array([0, 0, 0.45 * H])

    def shade(pt, d):
        t = np.clip(pt[2] / (1.0 * H), 0, 1)
        return (0.6 + 0.5 * t) * (0.86 + 0.2 * np.clip(d[2], -0.4, 1))
    centres = []
    for _ in range(int(rng.integers(5, 9))):
        q = unit(rng.normal(size=3)) * rng.uniform(0.2, 0.75)
        q[2] = abs(q[2]) * 0.7
        rr = rng.uniform(0.28, 0.42) * H
        centres.append((cc + q * cr, rr))
    for c, rr in centres:
        limb(m, (0, 0, -0.1), c, 0.03, 0.015, "fo2_bark", (1, 1, 1), sides=4)
        clump(m, c, rr, slot, rng, np.array([1.0, 1.0, 1.0]), shade, leaf=0.19, shape="small", blossom=blossom)
    return m


def reeds(seed, size=2.0, rushes=False):
    """A clump of reeds (tall blades and brown cattail heads) or rushes (thin dark stems), size across."""
    rng = np.random.default_rng(seed)
    m = Mesh()
    n = int(size * size * (16 if not rushes else 20))
    for _ in range(n):
        c = rng.normal(size=2) * size * 0.25
        h = rng.uniform(1.4, 2.5) * (0.7 if rushes else 1.0)
        a = rng.uniform(0, 2 * math.pi)
        lean_d = np.array([math.cos(a), math.sin(a)])
        lo, hi = np.array([0.55, 0.6, 0.45]), np.array([1.05, 1.0, 0.75]) * (0.85 if rushes else 1.0)
        blade(m, np.append(c, -0.05), h, 0.10 if not rushes else 0.06, lean_d, rng.uniform(0.05, 0.35), "fo2_reed", lo, hi, rng.uniform(0, 1), segs=4)
        if not rushes and rng.uniform() < 0.22:
            top = np.append(c, h * 0.95)
            limb(m, top, top + [0, 0, 0.3], 0.06, 0.06, "fo2_bark", (0.75, 0.5, 0.35), sides=5)
    return m


def lily(seed, size=2.2):
    rng = np.random.default_rng(seed)
    m = Mesh()
    for _ in range(int(rng.integers(9, 15) * (size / 2.2) ** 2)):
        c = rng.normal(size=2) * size * 0.32
        r = rng.uniform(0.3, 0.55)
        notch = rng.uniform(0, 2 * math.pi)
        pts = []
        for k in range(12):
            a = notch + 0.35 + (2 * math.pi - 0.7) * k / 11
            pts.append((c[0] + math.cos(a) * r, c[1] + math.sin(a) * r, 0.015))
        cen = (c[0], c[1], 0.02)
        shade = rng.uniform(0.85, 1.1)
        for k in range(11):
            m.add([cen, pts[k], pts[k + 1]], "fo2_lily", (shade, shade, shade * 0.9), (rng.uniform(0, 1), 0.2), [(0, 0, 1)] * 3)
    for _ in range(int(rng.integers(1, 3) * size / 2.2)):
        c = rng.normal(size=2) * size * 0.25
        leaf_cluster(m, np.array([c[0], c[1], 0.08]), np.array([0, 0, 1.0]), 0.2, "fo2_flower", np.array([0.97, 0.95, 0.92]), rng, 0.5, shape="blossom")
    return m


# ------------------------------------------------------------------ flora-2: small things that reward a close look

def smooth01(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def boulder(m, c, r, rng, flat=0.8, moss=0.5, subdiv=2):
    """A weathered-smooth boulder (no decay: clean grey stone, a little moss on top), sunk a fifth into the ground."""
    sv, sf = SPHERES[subdiv]
    k1, k2, k3 = rng.uniform(0, 6, 3)
    bump = 1.0 + 0.16 * np.sin(sv[:, 0] * 2.3 + k1) * np.sin(sv[:, 1] * 1.9 + k2) + 0.08 * np.sin(sv[:, 2] * 4.1 + k3)
    stretch = np.array([rng.uniform(0.85, 1.2), rng.uniform(0.8, 1.1), flat])
    v = sv * bump[:, None] * stretch * r
    v[:, 2] = np.where(v[:, 2] < 0, v[:, 2] * 0.35, v[:, 2])        # a flatter underside
    v = v + np.asarray(c, float) + np.array([0, 0, -0.18 * r])
    # a soft greenish bloom of moss on the top, in the stone's own colour (per-face moss read as hard green triangles)
    normals = [unit((p - np.asarray(c, float)) / stretch) for p in v]
    vcol = []
    for p, nrm in zip(v, normals):
        g = rng.uniform(0.92, 1.04) * (0.80 + 0.24 * max(nrm[2], -0.3))
        mo = moss * smooth01((nrm[2] - 0.35) / 0.5)
        vcol.append(np.array([g * (1 - 0.30 * mo), g * (1 - 0.12 * mo), g * (1 - 0.45 * mo)]))
    for fc in sf:
        m.add([v[i] for i in fc], "dc_rock", tuple(np.mean([vcol[i] for i in fc], 0)), (0.0, 0.0), [normals[i] for i in fc])


def rocks(seed, kind):
    """a: one big boulder with a small one at its foot; b: a middle boulder; c: a group of three; stones: a scatter of
    small stones (also in the shallows)."""
    rng = np.random.default_rng(seed)
    m = Mesh()
    if kind == "a":
        boulder(m, (0, 0, 0), 0.95, rng)
        boulder(m, (1.05, 0.35, 0), 0.32, rng)
    elif kind == "b":
        boulder(m, (0, 0, 0), 0.62, rng, flat=0.85)
    elif kind == "c":
        for c, r in (((0, 0, 0), 0.55), ((0.85, -0.25, 0), 0.38), ((-0.3, 0.7, 0), 0.28)):
            boulder(m, c, r, rng)
    else:
        for _ in range(int(rng.integers(9, 14))):
            c = rng.normal(size=2) * 0.55
            boulder(m, (c[0], c[1], 0), rng.uniform(0.09, 0.2), rng, flat=0.6, moss=0.0, subdiv=1)
    return m


def log(seed, L=5.0, r=0.24):
    """A fallen trunk lying in the grass: bark, two pale cut ends, a few branch stubs, moss on top and a row of small
    mushrooms."""
    rng = np.random.default_rng(seed)
    m = Mesh()
    p0 = np.array([-L / 2, 0, r * 0.8])
    p1 = np.array([L / 2, rng.uniform(-0.3, 0.3), r * 0.7])
    n = 5
    pts = [p0 + (p1 - p0) * (i / n) + np.array([0, 0.12 * math.sin(i * 1.3), 0]) for i in range(n + 1)]
    for i in range(n):
        limb(m, pts[i], pts[i + 1], r * (1.0 - 0.05 * i), r * (1.0 - 0.05 * (i + 1)), "fo2_bark", (0.92, 0.92, 0.92), sides=9)
    for end, rr, sgn in ((pts[0], r, -1), (pts[-1], r * 0.75, 1)):
        ax = unit(pts[1] - pts[0]) * sgn
        t, b = frame(ax, 0.0)
        ring = [end + rr * (math.cos(2 * math.pi * k / 9) * t + math.sin(2 * math.pi * k / 9) * b) for k in range(9)]
        for k in range(9):
            m.add([end + ax * 0.01, ring[k], ring[(k + 1) % 9]][::sgn], "dc_wood", (1.0, 1.0, 1.0), (0.0, 0.0), [ax] * 3)
    for _ in range(3):
        i = int(rng.integers(1, n))
        a = rng.uniform(0.3, 2.8)
        d = unit(np.array([rng.uniform(-0.4, 0.4), math.cos(a), math.sin(a)]))
        limb(m, pts[i], pts[i] + d * rng.uniform(0.5, 0.9), r * 0.3, r * 0.12, "fo2_bark", (0.9, 0.9, 0.9), sides=5)
    for _ in range(int(L * 6)):
        u = rng.uniform(0.05, 0.95)
        q = p0 + (p1 - p0) * u + np.array([0, rng.uniform(-0.12, 0.12), r * 0.95])
        leaf_cluster(m, q, np.array([0, 0, 1.0]), rng.uniform(0.12, 0.2), "fo2_fern", np.array([0.5, 0.6, 0.38]), rng, rng.uniform(0, 1), shape="small", bend=0.2)
    for _ in range(int(rng.integers(4, 8))):
        u = rng.uniform(0.15, 0.85)
        side = rng.choice([-1, 1])
        q = p0 + (p1 - p0) * u + np.array([0, side * r * 1.15, 0.03])
        limb(m, q, q + [0, 0, 0.07], 0.012, 0.012, "fo2_flower", (0.92, 0.88, 0.8), sides=3)
        leaf_cluster(m, q + [0, 0, 0.08], np.array([0, 0, 1.0]), rng.uniform(0.04, 0.06), "fo2_flower", np.array([0.62, 0.42, 0.26]), rng, 0.3, shape="blossom", bend=0.1)
    return m


def stump(seed, r=0.32):
    rng = np.random.default_rng(seed)
    m = Mesh()
    h = rng.uniform(0.3, 0.5)
    limb(m, (0, 0, -0.1), (0, 0, h), r * 1.25, r, "fo2_bark", (0.9, 0.9, 0.9), sides=10)
    for k in range(4):           # roots running into the ground
        a = k * math.pi / 2 + rng.uniform(-0.4, 0.4)
        d = np.array([math.cos(a), math.sin(a), 0])
        limb(m, d * r * 0.6 + [0, 0, 0.12], d * r * 2.2 + [0, 0, -0.05], r * 0.32, r * 0.1, "fo2_bark", (0.85, 0.85, 0.85), sides=5)
    top = np.array([0, 0, h])
    ring = [top + r * np.array([math.cos(2 * math.pi * k / 10), math.sin(2 * math.pi * k / 10), 0]) for k in range(10)]
    for k in range(10):
        m.add([top + [0, 0, 0.01], ring[k], ring[(k + 1) % 10]], "dc_wood", (1.0, 1.0, 1.0), (0.0, 0.0), [(0, 0, 1)] * 3)
    for _ in range(int(rng.integers(3, 6))):          # a few mushrooms at its foot
        a = rng.uniform(0, 2 * math.pi)
        q = np.array([math.cos(a), math.sin(a), 0]) * r * rng.uniform(1.2, 1.6)
        limb(m, q, q + [0, 0, 0.08], 0.014, 0.014, "fo2_flower", (0.92, 0.88, 0.8), sides=3)
        leaf_cluster(m, q + [0, 0, 0.09], np.array([0, 0, 1.0]), rng.uniform(0.05, 0.07), "fo2_flower", np.array([0.70, 0.30, 0.18]) if rng.uniform() < 0.3 else np.array([0.66, 0.5, 0.34]),
                     rng, 0.3, shape="blossom", bend=0.1)
    for _ in range(3):
        a = rng.uniform(0, 2 * math.pi)
        q = np.array([math.cos(a), math.sin(a), 0]) * r * 1.9
        tuft(m, q, rng, 0.45, 10, spread=0.15, width=0.1)
    return m


def molehills(seed, size=3.0):
    rng = np.random.default_rng(seed)
    m = Mesh()
    sv, sf = SPHERES[1]
    for _ in range(int(rng.integers(4, 7))):
        c = rng.normal(size=2) * size * 0.3
        r = rng.uniform(0.16, 0.24)
        v = sv * np.array([r, r, r * 0.55]) + np.array([c[0], c[1], -0.02])
        v[:, 2] = np.maximum(v[:, 2], -0.02)
        cols = [(g, g, g) for g in rng.uniform(0.85, 1.1, len(sf))]
        m.tri_mesh(v, sf, "dc_earth", cols, (0.0, 0.0), [unit(p - [c[0], c[1], -0.1]) for p in v])
    return m


def bramble(seed, H=1.0):
    """A low dark patch of brambles and nettles, 2-3 m across, a few small white flowers."""
    rng = np.random.default_rng(seed)
    m = Mesh()

    def shade(pt, d):
        return (0.5 + 0.5 * np.clip(pt[2] / H, 0, 1)) * (0.85 + 0.2 * np.clip(d[2], -0.4, 1))
    for _ in range(int(rng.integers(7, 11))):
        q = rng.normal(size=2) * 0.75
        c = np.array([q[0], q[1], H * rng.uniform(0.3, 0.55)])
        clump(m, c, H * rng.uniform(0.35, 0.5), "fo2_leaf_haw", rng, np.array([0.8, 0.85, 0.8]), shade, leaf=0.16, shape="small", blossom=0.06, core_dark=0.55)
    return m


# ------------------------------------------------------------------ export

def all_assets():
    """id -> builder returning a Mesh."""
    out = {}
    for ki, kind in enumerate(KINDS):
        for vi, var in enumerate(VARIANTS):
            if kind in FLORA3 or kind in DAY:          # flora-3: crowns of a few big masses, fitted to the old reach and height
                out[f"tree2_{kind}_{var}"] = (lambda k=kind, v=var, s=1000 + ki * 10 + vi: fitted(massed, k, v, s)[0])
            else:
                out[f"tree2_{kind}_{var}"] = (lambda k=kind, v=var, s=1000 + ki * 10 + vi: broadleaf(k, v, s)[0])
    for ki, kind in enumerate(("spruce", "pine")):
        for vi, var in enumerate(VARIANTS):
            if kind == "spruce" and kind in DAY:     # day nature-look: tiers with gaps
                out[f"tree2_{kind}_{var}"] = (lambda k=kind, v=var, s=1200 + ki * 10 + vi: fitted(lambda kk, vv, sd: spruce4(vv, sd), k, v, s)[0])
            elif kind in FLORA3:          # flora-3: whorls of needle sprays (spruce), pads on limbs (pine)
                out[f"tree2_{kind}_{var}"] = (lambda k=kind, v=var, s=1200 + ki * 10 + vi: fitted(lambda kk, vv, sd: (spruce3 if kk == "spruce" else pine3)(vv, sd), k, v, s)[0])
            else:
                out[f"tree2_{kind}_{var}"] = (lambda k=kind, v=var, s=1200 + ki * 10 + vi: conifer(k, v, s)[0])
    for vi, var in enumerate("abc"):
        out[f"cover_grass_{var}"] = (lambda s=2000 + vi: grass_patch(s))
        out[f"cover_flowers_{var}"] = (lambda s=2100 + vi, v=var: grass_patch(s, flowers=True, mix=FLOWER_MIX[v]))
        out[f"cover_bush_{var}"] = (lambda s=2300 + vi, h=(1.6, 2.2, 2.8)[vi]: bush(s, h, blossom=0.08 if vi == 0 else 0.0))
        out[f"cover_sapling_{var}"] = (lambda k=("oak", "birch", "lime")[vi], s=2400 + vi: broadleaf(k, "c", s, scale_override=0.36)[0])
    for vi, var in enumerate("ab"):
        out[f"cover_fern_{var}"] = (lambda s=2200 + vi: fern(s, 1.1 + 0.3 * vi))
        # flora-2: the b reeds are a reed bed (bigger and denser), the b lilies a big group
        out[f"shore_reeds_{var}"] = (lambda s=2500 + vi: reeds(s, (2.0, 3.4)[vi]))
        out[f"shore_rushes_{var}"] = (lambda s=2600 + vi: reeds(s, 1.6, rushes=True))
        out[f"shore_lily_{var}"] = (lambda s=2700 + vi: lily(s, (2.2, 3.6)[vi]))
    # flora-2: small things (drawn only, placed by the tile's hash in WbCover.cpp)
    for var in ("a", "b", "c", "stones"):
        out[f"cover_rock_{var}"] = (lambda v=var, s=2800 + len(var): rocks(s + ord(v[0]), v))
    out["cover_log_a"] = lambda: log(2900, 5.2, 0.25)
    out["cover_log_b"] = lambda: log(2901, 3.6, 0.19)
    out["cover_stump_a"] = lambda: stump(2910, 0.34)
    out["cover_stump_b"] = lambda: stump(2911, 0.24)
    out["cover_molehills_a"] = lambda: molehills(2920)
    out["cover_bramble_a"] = lambda: bramble(2930, 1.0)
    out["cover_bramble_b"] = lambda: bramble(2931, 0.8)
    return out


def export_all(only=None):
    for asset_id, fn in all_assets().items():
        if only and not any(asset_id.startswith(o) for o in only):
            continue
        m = fn()
        ob = m.to_object(asset_id)
        v = np.array(m.v)
        C.export_asset(ob, asset_id, {"height_m": round(float(v[:, 2].max()), 2), "radius_m": round(float(np.abs(v[:, :2]).max()), 2),
                                      "origin": "foot of the trunk / middle of the patch on the ground", "wind": "UV1 = (phase, flutter)"})
        bpy.data.objects.remove(ob)


def review(only=None):
    import review as R  # noqa: F401
    C.clear_scene()
    C.PALETTE.update({})
    g = C.ground_grid(-3, -2, 6, 4)
    g.to_object("ground")
    assets = all_assets()
    rng = np.random.default_rng(5)
    meshes = {}

    def get(name):
        if name not in meshes:
            o = assets[name]().to_object("_" + name)
            o.hide_render = True
            meshes[name] = o.data
        return meshes[name]

    def place(name, x, y, rot=None, s=1.0):
        ob = bpy.data.objects.new(name, get(name))
        ob.location = (x, y, 0)
        ob.rotation_euler = (0, 0, rng.uniform(0, 6.28) if rot is None else rot)
        ob.scale = (s, s, s)
        bpy.context.scene.collection.objects.link(ob)
    trees = [k for k in assets if k.startswith("tree2_")]
    for i, nm in enumerate(trees):
        place(nm, (i % 8 - 3.5) * 9.0, -20 + (i // 8) * 10.0, rot=0.3)
    for k in range(30):
        place(trees[int(rng.integers(0, len(trees)))], rng.uniform(-40, 40), rng.uniform(15, 30))
    cov = [k for k in assets if k.startswith("cover_") or k.startswith("shore_")]
    for i, nm in enumerate(cov):
        place(nm, (i % 9 - 4) * 5.0, 6 + (i // 9) * 5.0, rot=0.0)
    C.review_world(sun_el=32.0, sun_az=150.0)
    out = os.path.join(C.OUT, "foliage")
    C.game_camera((0, 0, 3), 3.0 * C.TILE, yaw=-30.0)
    C.render_still(os.path.join(out, "foliage_mid.jpg"), samples=64, label="look2a")
    C.game_camera((-6, 10, 1), 1.2 * C.TILE, yaw=-30.0)
    C.render_still(os.path.join(out, "foliage_cover.jpg"), samples=64, label="look2a")


# flora-2: the game's leaf tints (sRGB, tune.txt flora.*) for the tree review, so shapes and colours are judged as in game
REVIEW_TINTS = {"fo2_leaf_oak": (0.22, 0.31, 0.13), "fo2_leaf_lime": (0.38, 0.45, 0.20), "fo2_leaf_birch": (0.46, 0.52, 0.26),
                "fo2_leaf_poplar": (0.29, 0.38, 0.19), "fo2_leaf_haw": (0.26, 0.35, 0.15), "fo2_leaf_fruit": (0.34, 0.42, 0.19),
                "fo2_needle": (0.16, 0.26, 0.15), "fo2_needle_pine": (0.23, 0.31, 0.17), "fo2_bark_birch": (0.86, 0.84, 0.79)}


def review_trees():
    """flora-2: every kind (a and b) in a row, and a closed wood beside scattered trees as the game places them, from the
    game camera at 5 and at 12 tiles across, in the game's leaf tints."""
    C.clear_scene()
    for k, v in REVIEW_TINTS.items():
        C.PALETTE[k] = (v, C.PALETTE[k][1], C.PALETTE[k][2])
    C.ground_grid(-6, -6, 12, 12).to_object("ground")
    assets = all_assets()
    rng = np.random.default_rng(11)
    meshes = {}

    def get(name):
        if name not in meshes:
            o = assets[name]().to_object("_" + name)
            o.hide_render = True
            meshes[name] = o.data
        return meshes[name]

    def place(name, x, y, s=1.0):
        ob = bpy.data.objects.new(name, get(name))
        ob.location = (x, y, 0)
        ob.rotation_euler = (0, 0, rng.uniform(0, 6.28))
        ob.scale = (s, s, s)
        bpy.context.scene.collection.objects.link(ob)
    kinds = list(KINDS) + ["spruce", "pine"]
    for i, k in enumerate(kinds):
        place(f"tree2_{k}_a", (i - 3.5) * 11.0, 4.0, 0.9)
        place(f"tree2_{k}_b", (i - 3.5) * 11.0, -8.0, 0.85)
    T = C.TILE
    # a closed wood: 4 x 3 tiles of four trees each over the quarters, grown old
    for ty in range(3):
        for tx in range(4):
            for cell in range(4):
                u = rng.uniform()
                k = "oak" if u < 0.55 else "lime" if u < 0.86 else "birch"
                x = (tx - 6 + 0.27 + 0.46 * (cell % 2) + rng.uniform(-0.1, 0.1)) * T
                y = (ty + 2 + 0.27 + 0.46 * (cell // 2) + rng.uniform(-0.1, 0.1)) * T
                place(f"tree2_{k}_{'a' if rng.uniform() < 0.6 else 'b'}", x, y, rng.uniform(0.96, 1.24))
            place(f"cover_sapling_{'abc'[int(rng.integers(0, 3))]}", (tx - 6 + 0.5) * T, (ty + 2 + 0.5) * T, rng.uniform(1.35, 1.85))
    # scattered trees on the meadow beside it (one or two a tile, sizes young to grown)
    for ty in range(4):
        for tx in range(5):
            for _ in range(int(rng.integers(0, 3))):
                k = kinds[int(rng.integers(0, len(kinds)))]
                place(f"tree2_{k}_{'abc'[int(rng.integers(0, 3))]}", (tx - 1 + rng.uniform(0.1, 0.9)) * T, (ty + 1 + rng.uniform(0.1, 0.9)) * T, rng.uniform(0.64, 1.06))
    C.review_world(sun_el=30.0, sun_az=150.0)
    out = os.path.join(C.OUT, "foliage")
    C.game_camera((0, -2, 3), 5.0 * T, yaw=-30.0)
    C.render_still(os.path.join(out, "trees_kinds.jpg"), samples=48, label="flora2")
    C.game_camera((-1.0 * T, 2.5 * T, 3), 12.0 * T, yaw=-30.0)
    C.render_still(os.path.join(out, "trees_wood12.jpg"), samples=48, label="flora2")


def review_flora3(kind="oak"):
    """flora-3: today's crowns (left, flora-2's builder) beside the new ones (right): a, b, c in a row from the game
    camera at 5 tiles across, and two small groves at 12 tiles across, in the game's leaf tints."""
    C.clear_scene()
    for k, v in REVIEW_TINTS.items():
        C.PALETTE[k] = (v, C.PALETTE[k][1], C.PALETTE[k][2])
    C.ground_grid(-8, -6, 16, 12).to_object("ground")
    rng = np.random.default_rng(3)
    ki = list(KINDS).index(kind) if kind in KINDS else 0
    meshes = {}

    def get(which, var):
        key = (which, var)
        if key not in meshes:
            if kind in ("spruce", "pine"):
                s = 1200 + ("spruce", "pine").index(kind) * 10 + "abc".index(var)
                mm = conifer(kind, var, s)[0] if which == "old" else fitted(lambda k, v, sd: (spruce4 if k == "spruce" else pine3)(v, sd), kind, var, s)[0]
            else:
                s = 1000 + ki * 10 + "abc".index(var)
                mm = broadleaf(kind, var, s)[0] if which == "old" else fitted(massed, kind, var, s)[0]
            o = mm.to_object(f"_{which}_{var}")
            o.hide_render = True
            meshes[key] = o.data
            print(f"flora3 review {which} {kind}_{var}: {mm.tris()} tris")
        return meshes[key]

    def place(which, var, x, y, s=1.0, rot=None):
        ob = bpy.data.objects.new(f"{which}_{var}", get(which, var))
        ob.location = (x, y, 0)
        ob.rotation_euler = (0, 0, rng.uniform(0, 6.28) if rot is None else rot)
        ob.scale = (s, s, s)
        bpy.context.scene.collection.objects.link(ob)
    for i, var in enumerate("abc"):
        place("old", var, -40 + i * 13.0, 0.0, rot=0.4)
        place("new", var, 6 + i * 13.0, 0.0, rot=0.4)
    T = C.TILE
    for gi, which in enumerate(("old", "new")):
        for ty in range(3):
            for tx in range(3):
                for _ in range(int(rng.integers(1, 3))):
                    x = (tx - 3.5 + gi * 4 + rng.uniform(0.15, 0.85)) * T
                    y = (ty + 1.5 + rng.uniform(0.15, 0.85)) * T
                    place(which, "abc"[int(rng.integers(0, 3))], x, y, rng.uniform(0.7, 1.1))
    C.review_world(sun_el=26.0, sun_az=150.0)
    out = os.path.join(C.OUT, "foliage")
    C.game_camera((0, -1, 3), 5.5 * T, yaw=-30.0)
    C.render_still(os.path.join(out, f"flora3_{kind}_row.jpg"), samples=40, label="flora3")
    C.game_camera((0.5 * T, 3.0 * T, 3), 10.0 * T, yaw=-30.0)
    C.render_still(os.path.join(out, f"flora3_{kind}_grove.jpg"), samples=40, label="flora3")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = [a.split("=", 1)[1] for a in argv if a.startswith("only=")] or None
    if "flora2" in argv:            # flora-3: export flora-2's crowns (the before of a comparison)
        FLORA3 = ()
    if "flora3" in argv:            # day nature-look: export the night's crowns (the before of a comparison)
        DAY = ()
    for a in argv:
        if a.startswith("export="):        # flora-2: a folder of one's own (C:/ttd/export is read by every checkout's import)
            C.EXPORT = os.path.join(a.split("=", 1)[1], "tiles")
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review(only)
    if "trees" in argv:
        review_trees()
    for a in argv:
        if a.startswith("flora3="):
            review_flora3(a.split("=", 1)[1])
    import time
    print("FOLIAGE_DONE", time.strftime("%H:%M:%S"))
