"""The life area's shared pipeline: painted-miniature assets from signed distance fields and from hard-surface parts.

Every asset here is finished the way a model builder paints a figure:
  1. the form (an SDF sculpt meshed fine, or hard-surface parts with real chamfers), every vertex tagged with a paint;
  2. a game mesh (the sculpt decimated, or the parts themselves);
  3. bakes from that geometry onto the game mesh: the paint (clean blocks of colour), ambient occlusion and curvature
     (the darker wash in the folds), convex edges (the dry-brushed highlight), a tangent normal map for sculpts;
  4. one material slot, three embedded textures (albedo, normal, ORM), exported through ttd.wb.

Nothing here draws a texture: colours are flat paints, everything else is baked from the geometry.
"""
import json
import math
import os
import random
import sys
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
ART_BLENDER = os.path.dirname(HERE)
if ART_BLENDER not in sys.path:
    sys.path.insert(0, ART_BLENDER)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import lib  # noqa: E402
from lib import bake, compat, export, img, report, rig, sdf, shapes, uv  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []) if a.startswith("--"))
WORK = os.path.join(os.getcwd(), "work", "life")          # bake maps: stay on the build PC
if "cpu" in ARGS:      # --cpu: bake and render on the CPU (when the GPU is busy with other jobs this is the faster road)
    def _cpu(scene=None, want_gpu=True):
        scene = scene or bpy.context.scene
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
        return "CPU"
    compat.setup_hip = _cpu
SUMMARY = {}
T0 = time.time()

# ---------------------------------------------------------------- the paints
# name: (sRGB colour, roughness, metallic, wash). The palette of docs/art/style-bible.md: warm, a notch above reality,
# full value range; satin on leather and painted metal, matte on cloth. `wash` scales how much the recess shading bites.
PAINT = {
    # people
    "skin": ((0.84, 0.63, 0.50), 0.70, 0.0, 0.75),
    "skin_fair": ((0.88, 0.70, 0.58), 0.70, 0.0, 0.75),
    "skin_tan": ((0.74, 0.52, 0.38), 0.70, 0.0, 0.75),
    "hair_dark": ((0.17, 0.12, 0.09), 0.60, 0.0, 0.9),
    "hair_brown": ((0.33, 0.20, 0.11), 0.60, 0.0, 0.9),
    "hair_auburn": ((0.45, 0.22, 0.10), 0.60, 0.0, 0.9),
    "hair_fair": ((0.70, 0.54, 0.28), 0.60, 0.0, 0.9),
    "hair_grey": ((0.60, 0.58, 0.55), 0.60, 0.0, 0.9),
    # cloth
    "charcoal": ((0.235, 0.235, 0.255), 0.85, 0.0, 1.0),
    "black": ((0.105, 0.105, 0.115), 0.62, 0.0, 0.8),
    "navy": ((0.115, 0.175, 0.340), 0.80, 0.0, 1.0),
    "tweed": ((0.42, 0.30, 0.18), 0.92, 0.0, 1.0),
    "brown": ((0.36, 0.24, 0.15), 0.90, 0.0, 1.0),
    "tan": ((0.64, 0.50, 0.33), 0.90, 0.0, 1.0),
    "khaki": ((0.50, 0.45, 0.30), 0.90, 0.0, 1.0),
    "cream": ((0.88, 0.82, 0.66), 0.88, 0.0, 1.0),
    "white": ((0.92, 0.91, 0.87), 0.85, 0.0, 1.0),
    "ochre": ((0.76, 0.55, 0.20), 0.88, 0.0, 1.0),
    "claret": ((0.52, 0.10, 0.15), 0.82, 0.0, 1.0),
    "bottle": ((0.08, 0.29, 0.18), 0.82, 0.0, 1.0),
    "moss": ((0.30, 0.40, 0.24), 0.90, 0.0, 1.0),
    "grey_green": ((0.40, 0.48, 0.38), 0.90, 0.0, 1.0),
    "dusty_blue": ((0.33, 0.46, 0.66), 0.88, 0.0, 1.0),
    "deep_blue": ((0.15, 0.26, 0.54), 0.85, 0.0, 1.0),
    "mauve": ((0.52, 0.36, 0.48), 0.88, 0.0, 1.0),
    "rose": ((0.80, 0.50, 0.52), 0.88, 0.0, 1.0),
    "red": ((0.74, 0.11, 0.09), 0.75, 0.0, 0.9),
    "flag_green": ((0.07, 0.52, 0.20), 0.80, 0.0, 0.9),
    "straw": ((0.87, 0.72, 0.38), 0.90, 0.0, 1.0),
    "grey": ((0.50, 0.50, 0.50), 0.88, 0.0, 1.0),
    "grey_light": ((0.70, 0.70, 0.68), 0.88, 0.0, 1.0),
    # leather, wood, metal, the rest
    "leather": ((0.36, 0.19, 0.09), 0.55, 0.0, 0.9),
    "leather_dark": ((0.21, 0.12, 0.07), 0.50, 0.0, 0.9),
    "wicker": ((0.66, 0.48, 0.24), 0.85, 0.0, 1.2),
    "wood": ((0.58, 0.36, 0.17), 0.80, 0.0, 1.1),
    "wood_pale": ((0.70, 0.56, 0.36), 0.85, 0.0, 1.1),
    "wood_dark": ((0.27, 0.18, 0.11), 0.85, 0.0, 1.0),
    "wood_grey": ((0.47, 0.43, 0.37), 0.90, 0.0, 1.1),
    "paint_green": ((0.07, 0.25, 0.15), 0.50, 0.0, 0.9),
    "paint_red": ((0.72, 0.09, 0.07), 0.45, 0.0, 0.9),
    "paint_cream": ((0.89, 0.84, 0.69), 0.55, 0.0, 1.0),
    "paint_white": ((0.93, 0.92, 0.88), 0.55, 0.0, 1.0),
    "paint_blue": ((0.16, 0.30, 0.50), 0.50, 0.0, 0.9),
    "paint_claret": ((0.42, 0.07, 0.11), 0.45, 0.0, 0.9),
    "paint_yellow": ((0.86, 0.66, 0.16), 0.50, 0.0, 1.0),
    "iron": ((0.085, 0.09, 0.10), 0.45, 0.0, 0.6),
    "iron_green": ((0.06, 0.17, 0.11), 0.42, 0.0, 0.7),
    "steel": ((0.52, 0.53, 0.55), 0.38, 1.0, 0.9),
    "zinc": ((0.66, 0.68, 0.69), 0.52, 1.0, 1.0),
    "brass": ((0.86, 0.62, 0.22), 0.30, 1.0, 0.8),
    "copper": ((0.80, 0.42, 0.24), 0.32, 1.0, 0.8),
    "stone": ((0.66, 0.62, 0.54), 0.92, 0.0, 1.1),
    "stone_dark": ((0.42, 0.40, 0.37), 0.92, 0.0, 1.1),
    "brick": ((0.62, 0.30, 0.20), 0.92, 0.0, 1.1),
    "hay": ((0.83, 0.67, 0.30), 0.95, 0.0, 1.3),
    "straw_dark": ((0.62, 0.48, 0.22), 0.95, 0.0, 1.2),
    "sack": ((0.70, 0.60, 0.42), 0.95, 0.0, 1.2),
    "rope": ((0.62, 0.52, 0.34), 0.95, 0.0, 1.2),
    "canvas": ((0.80, 0.76, 0.62), 0.92, 0.0, 1.1),
    "canvas_green": ((0.25, 0.33, 0.22), 0.92, 0.0, 1.1),
    "water": ((0.10, 0.25, 0.26), 0.15, 0.0, 0.5),
    "soil": ((0.30, 0.22, 0.15), 0.95, 0.0, 1.0),
    # animals
    "cow_black": ((0.075, 0.07, 0.07), 0.70, 0.0, 0.6),
    "cow_white": ((0.90, 0.88, 0.82), 0.80, 0.0, 1.0),
    "cow_brown": ((0.50, 0.24, 0.11), 0.75, 0.0, 0.9),
    "cow_pink": ((0.83, 0.60, 0.55), 0.65, 0.0, 0.9),
    "horn": ((0.80, 0.75, 0.62), 0.50, 0.0, 0.9),
    "hoof": ((0.16, 0.13, 0.11), 0.50, 0.0, 0.6),
    "wool": ((0.87, 0.83, 0.72), 0.97, 0.0, 1.5),
    "sheep_face": ((0.15, 0.13, 0.12), 0.75, 0.0, 0.6),
    "horse_bay": ((0.40, 0.19, 0.085), 0.55, 0.0, 0.9),
    "horse_grey": ((0.62, 0.61, 0.60), 0.60, 0.0, 1.0),
    "horse_black": ((0.10, 0.08, 0.07), 0.55, 0.0, 0.6),
    "feather_white": ((0.92, 0.91, 0.86), 0.80, 0.0, 1.0),
    "feather_brown": ((0.40, 0.29, 0.18), 0.80, 0.0, 1.0),
    "duck_green": ((0.05, 0.27, 0.16), 0.40, 0.0, 0.8),
    "beak": ((0.88, 0.60, 0.12), 0.50, 0.0, 0.9),
    "bird_dark": ((0.07, 0.07, 0.085), 0.70, 0.0, 0.5),
}
NAMES = list(PAINT)
INDEX = {n: i for i, n in enumerate(NAMES)}
_srgb = np.array([PAINT[n][0] for n in NAMES], np.float32)
PAL_LIN = np.where(_srgb <= 0.04045, _srgb / 12.92, ((_srgb + 0.055) / 1.055) ** 2.4).astype(np.float32)
PAL_SURF = np.array([[PAINT[n][1], PAINT[n][2], min(PAINT[n][3] / 1.5, 1.0)] for n in NAMES], np.float32)
# How strongly a paint shows the grain of the timber under it (the shared world texture timber_dark): bare wood fully, painted boards faintly.
GRAIN = {"wood": 1.0, "wood_pale": 1.0, "wood_dark": 1.0, "wood_grey": 1.0, "paint_green": 0.4, "paint_red": 0.4, "paint_cream": 0.4, "paint_white": 0.4, "paint_blue": 0.4,
         "paint_claret": 0.35, "paint_yellow": 0.4}
PAL_AUX = np.array([[GRAIN.get(n, 0.0), 0.0, 0.0] for n in NAMES], np.float32)
GRAIN_TEX = os.path.join(lib.ROOT, "art", "2d", "world", "timber_dark", "albedo.png")
GRAIN_SIZE = (1.83, 1.80)      # metres the swatch covers (art/2d/world/README.md); 11 boards across, grain along v


def pidx(name):
    return INDEX[name]


def set_paint(ob, idx, value_jitter=None):
    """Writes the paint of every vertex (an index array or one paint name) into the two colour attributes the bakes read:
    `paint` (linear RGB) and `surf` (roughness, metallic, wash / 1.5). value_jitter: per-vertex multiplier array."""
    me = ob.data
    n = len(me.vertices)
    if isinstance(idx, str):
        idx = np.full(n, INDEX[idx], np.int32)
    idx = np.asarray(idx, np.int32)
    col = PAL_LIN[idx]
    if value_jitter is not None:
        col = np.clip(col * np.asarray(value_jitter, np.float32).reshape(-1, 1), 0.0, 1.0)
    for name, rgb in (("paint", col), ("surf", PAL_SURF[idx]), ("aux", PAL_AUX[idx])):
        if name in me.color_attributes:
            me.color_attributes.remove(me.color_attributes[name])
        a = me.color_attributes.new(name, "FLOAT_COLOR", "POINT")
        a.data.foreach_set("color", np.concatenate([rgb, np.ones((n, 1), np.float32)], 1).astype(np.float32).ravel())
    return ob


def tint(ob, paint, jitter=0.0, seed=0):
    """One paint for a whole hard-surface part, with an optional value shift (a board is never the colour of its neighbour)."""
    rng = random.Random(seed)
    k = 1.0 + rng.uniform(-jitter, jitter)
    set_paint(ob, paint, np.full(len(ob.data.vertices), k, np.float32))
    if GRAIN.get(paint):       # metre UVs (u across, v along the grain); every part picks its own board of the swatch and its own place along it
        if not ob.data.uv_layers:
            uv.box_metres(ob)
        import zlib
        key = repr((paint, seed, len(ob.data.vertices), round(float(ob.data.vertices[0].co.x), 3), round(float(ob.data.vertices[0].co.z), 3)))
        rr = random.Random(zlib.crc32(key.encode()))
        a, _ = compat.active_uv_data(ob)
        a = a.copy()
        a[:, 0] = np.clip(a[:, 0] - a[:, 0].min(), 0.0, 9.5) + 10.0 * rr.randrange(0, 11)
        a[:, 1] += rr.uniform(0.0, GRAIN_SIZE[1])
        compat.set_uv_data(ob, a)
    ob["paint"] = paint
    return ob


# ---------------------------------------------------------------- rotations and frames

def rx(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]], np.float64)


def ry(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]], np.float64)


def rz(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], np.float64)


class Frame:
    """A rigid local frame with a uniform scale: world = R @ ((local - pivot_local) * k) + pivot_world."""

    def __init__(self, pivot_local=(0, 0, 0), pivot_world=(0, 0, 0), R=None, k=1.0):
        self.pl = np.asarray(pivot_local, np.float64)
        self.pw = np.asarray(pivot_world, np.float64)
        self.R = np.eye(3) if R is None else np.asarray(R, np.float64)
        self.k = float(k)

    def w(self, p):
        return self.R @ ((np.asarray(p, np.float64) - self.pl) * self.k) + self.pw

    def local(self, P):
        return (((P - self.pw.astype(np.float32)) @ self.R.astype(np.float32)) / self.k + self.pl.astype(np.float32)).astype(np.float32)


WORLD = Frame()


# ---------------------------------------------------------------- the sculpt: a field of painted parts

class Field:
    """A union of SDF parts, each with a paint and a bounding box (parts are only evaluated near themselves, which makes a
    60-part figure at 4 mm voxels a matter of seconds). Call it as fn(P); paint_at(V) says which part owns each vertex."""

    def __init__(self, seed=0):
        self.parts = []
        self.noise = sdf.Noise(seed)

    def add(self, fn, lo, hi, paint, k=0.0, bias=0.0, cloth=0.0, cut=False, cloth_f=(13.0, 13.0, 4.5)):
        self.parts.append({"fn": fn, "lo": np.asarray(lo, np.float32), "hi": np.asarray(hi, np.float32), "paint": paint, "k": float(k),
                           "bias": float(bias), "cloth": float(cloth), "cut": cut, "cloth_f": np.asarray(cloth_f, np.float32)})
        return self.parts[-1]

    # primitives, in a frame
    def cap(self, a, b, ra, rb=None, paint="grey", k=0.0, frame=WORLD, **kw):
        rb = ra if rb is None else rb
        a, b = frame.w(a), frame.w(b)
        ra, rb = ra * frame.k, rb * frame.k
        r = max(ra, rb)
        af, bf = a.astype(np.float32), b.astype(np.float32)
        return self.add(lambda P: sdf.capsule(P, af, bf, ra, rb), np.minimum(a, b) - r, np.maximum(a, b) + r, paint, k, **kw)

    def ell(self, c, r, paint="grey", k=0.0, frame=WORLD, R=None, **kw):
        """An ellipsoid at local centre c with radii r, optionally rotated by R (3x3) inside the frame."""
        cw = frame.w(c)
        rr = np.asarray(r, np.float32)
        Rw = (frame.R @ (np.eye(3) if R is None else R)).astype(np.float32)
        cf = cw.astype(np.float32)
        fk = frame.k
        ext = float(max(r)) * fk

        def fn(P):
            return sdf.ellipsoid(((P - cf) @ Rw) / fk, (0, 0, 0), rr) * fk

        return self.add(fn, cw - ext, cw + ext, paint, k, **kw)

    def box(self, c, half, r=0.0, paint="grey", k=0.0, frame=WORLD, R=None, **kw):
        cw = frame.w(c)
        hh = np.asarray(half, np.float32)
        Rw = (frame.R @ (np.eye(3) if R is None else R)).astype(np.float32)
        cf = cw.astype(np.float32)
        fk = frame.k
        ext = float(np.linalg.norm(hh)) * fk

        def fn(P):
            return sdf.box(((P - cf) @ Rw) / fk, (0, 0, 0), hh, r) * fk

        return self.add(fn, cw - ext, cw + ext, paint, k, **kw)

    def local(self, fn_local, lo, hi, paint="grey", k=0.0, frame=WORLD, **kw):
        """Any field written in a frame's local coordinates; lo/hi are its local bounds."""
        lo, hi = np.asarray(lo, np.float64), np.asarray(hi, np.float64)
        cs = np.array([frame.w((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
        fk = frame.k
        if callable(paint):
            pf = paint
            paint = lambda Q: pf(frame.local(Q))  # noqa: E731
        return self.add(lambda P: fn_local(frame.local(P)) * fk, cs.min(0), cs.max(0), paint, k, **kw)

    def bounds(self, pad=0.03):
        lo = np.min([p["lo"] for p in self.parts if not p["cut"]], 0) - pad
        hi = np.max([p["hi"] for p in self.parts if not p["cut"]], 0) + pad
        return lo, hi

    def _mask(self, P, p, pad):
        lo, hi = p["lo"] - pad, p["hi"] + pad
        if P[:, 0].max() < lo[0] or P[:, 0].min() > hi[0]:
            return None
        m = (P[:, 0] >= lo[0]) & (P[:, 0] <= hi[0]) & (P[:, 1] >= lo[1]) & (P[:, 1] <= hi[1]) & (P[:, 2] >= lo[2]) & (P[:, 2] <= hi[2])
        return m if m.any() else None

    def _eval(self, p, Q):
        d = p["fn"](Q).astype(np.float32)
        if p["cloth"] > 0.0:
            near = np.abs(d) < max(0.03, p["cloth"] * 3.0)
            if near.any():
                q = Q[near] * p["cloth_f"]
                d[near] += p["cloth"] * self.noise.fbm(q, 2).astype(np.float32)
        return d

    def __call__(self, P):
        d = np.full(len(P), 1.0, np.float32)
        for p in self.parts:
            m = self._mask(P, p, 0.06 + p["k"])
            if m is None:
                continue
            dd = self._eval(p, P[m])
            d[m] = np.maximum(d[m], -dd) if p["cut"] else sdf.smin(d[m], dd, p["k"])
        return d

    def paint_at(self, V):
        V = np.asarray(V, np.float32)
        best = np.full(len(V), 1e9, np.float32)
        idx = np.zeros(len(V), np.int32)
        for p in self.parts:
            if p["cut"]:
                continue
            m = self._mask(V, p, 0.04)
            if m is None:
                continue
            Q = V[m]
            dd = self._eval(p, Q) - p["bias"]
            pi = p["paint"]
            pi = np.full(len(Q), INDEX[pi], np.int32) if isinstance(pi, str) else np.asarray(pi(Q), np.int32)
            better = dd < best[m]
            sel = np.flatnonzero(m)[better]
            best[sel] = dd[better]
            idx[sel] = pi[better]
        return idx

    def mesh(self, voxel=0.0045, name="sculpt", scale=1.0, drop=0.0, shift=(0.0, 0.0)):
        """Meshes the field, paints the vertices, moves by -shift in x and y, then scales about the origin and lowers by `drop` metres."""
        lo, hi = self.bounds()
        ob = sdf.mesh(self, lo, hi, voxel, name=name)
        V = shapes.verts_of(ob)
        set_paint(ob, self.paint_at(V))
        V[:, 0] -= shift[0]
        V[:, 1] -= shift[1]
        V = V * scale
        V[:, 2] -= drop
        shapes.set_verts(ob, V)
        ob.data.shade_smooth()
        return ob


def game_mesh(high, tris, name):
    """The decimated game mesh of a sculpt, made watertight again: collapse decimation sometimes leaves a lone vertex or a small hole."""
    import bmesh
    low = sdf.low_from_high(high, tris, name)
    bm = bmesh.new()
    bm.from_mesh(low.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-6)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    wire = [e for e in bm.edges if not e.link_faces]
    if wire:
        bmesh.ops.delete(bm, geom=wire, context="EDGES")
    edges = [e for e in bm.edges if e.is_boundary]
    if edges:
        bmesh.ops.holes_fill(bm, edges=edges, sides=0)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(low.data)
    bm.free()
    low.data.validate()
    low.data.update()
    low.data.shade_smooth()
    return low


def paint_where(*rules, default="grey"):
    """A paint function from (predicate(P) -> bool array, paint name) rules; the first rule that holds wins."""
    def fn(P):
        out = np.full(len(P), INDEX[default], np.int32)
        done = np.zeros(len(P), bool)
        for pred, name in rules:
            m = pred(P) & ~done
            out[m] = INDEX[name]
            done |= m
        return out
    return fn


# ---------------------------------------------------------------- hard-surface parts (props, vehicles, furniture)

def at(ob, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """Places a part (degrees), baking the transform into the mesh."""
    m = Matrix.Translation(Vector(loc)) @ Matrix.Rotation(math.radians(rot[2]), 4, "Z") @ Matrix.Rotation(math.radians(rot[1]), 4, "Y") @ \
        Matrix.Rotation(math.radians(rot[0]), 4, "X") @ Matrix.Diagonal((*scale, 1.0))
    ob.matrix_world = m @ ob.matrix_world
    shapes.apply_transform(ob)
    return ob


def block(size, loc=(0, 0, 0), paint="wood", chamfer=0.012, rot=(0, 0, 0), jitter=0.0, seed=0, vj=0.06, name="block"):
    """A chamfered board or block, centred at loc."""
    ob = shapes.chamfered_box(size, min(chamfer, min(size) * 0.3), jitter, seed, name=name)
    at(ob, loc, rot)
    return tint(ob, paint, vj, seed)


def turned(profile, loc=(0, 0, 0), paint="wood", segments=20, rot=(0, 0, 0), subdiv=0, wobble=0.0, seed=0, vj=0.04, name="turned", smooth=50.0):
    """A lathed part from [(r, z)], placed at loc."""
    ob = shapes.lathe(profile, segments, name=name, subdiv=subdiv, wobble=wobble, seed=seed)
    shapes.smooth_shade(ob, smooth)
    at(ob, loc, rot)
    return tint(ob, paint, vj, seed)


def rod(path, r=0.02, paint="iron", n=8, name="rod", subdiv=0, flat=None, vj=0.03, seed=0, scale=None):
    """A round bar (or a flat strap with flat=(w, h)) along a 3D path."""
    sec = shapes.rect_section(flat[0], flat[1], min(flat) * 0.25) if flat else shapes.circle_section(r, n)
    ob = shapes.sweep(sec, path, name=name, path_subdiv=subdiv, scale=scale)
    shapes.smooth_shade(ob, 50.0)
    return tint(ob, paint, vj, seed)


def wheel(radius=0.6, width=0.07, spokes=12, hub_r=0.11, hub_w=0.2, paint="wood", tyre="iron", hub="wood_dark", seed=0, name="wheel", seg=None):
    """A spoked cart wheel in the YZ plane, axle along X, centred on the origin: felloe, iron tyre, turned hub, tapered spokes.
    Returns a list of painted parts."""
    rng = random.Random(seed)
    parts = []
    seg = seg or (32 if radius > 0.4 else 16)
    fel = 0.075 * radius / 0.6 + 0.02
    rim = shapes.lathe([(radius - fel, -width / 2), (radius - 0.012, -width / 2), (radius - 0.006, -width / 2 + 0.006), (radius - 0.006, width / 2 - 0.006),
                        (radius - 0.012, width / 2), (radius - fel, width / 2), (radius - fel - 0.008, width / 2 - 0.012), (radius - fel - 0.008, -width / 2 + 0.012), (radius - fel, -width / 2)],
                       seg, name=name + "_felloe", close_bottom=False)
    _close_ring(rim)
    shapes.smooth_shade(rim, 40.0)
    parts.append(tint(at(rim, rot=(0, 90, 0)), paint, 0.04, seed))
    ty = shapes.lathe([(radius - 0.014, -width / 2 - 0.004), (radius, -width / 2 - 0.004), (radius + 0.004, -width / 2 + 0.004), (radius + 0.004, width / 2 - 0.004),
                       (radius, width / 2 + 0.004), (radius - 0.014, width / 2 + 0.004), (radius - 0.014, -width / 2 - 0.004)], seg, name=name + "_tyre", close_bottom=False)
    _close_ring(ty)
    shapes.smooth_shade(ty, 40.0)
    parts.append(tint(at(ty, rot=(0, 90, 0)), tyre, 0.0, seed))
    hb = shapes.lathe([(0.0, -hub_w / 2), (hub_r * 0.55, -hub_w / 2), (hub_r * 0.62, -hub_w / 2 + 0.015), (hub_r, -hub_w * 0.18), (hub_r, hub_w * 0.18),
                       (hub_r * 0.7, hub_w / 2 - 0.02), (hub_r * 0.5, hub_w / 2), (0.0, hub_w / 2)], 12, name=name + "_hub")
    shapes.smooth_shade(hb, 40.0)
    parts.append(tint(at(hb, rot=(0, 90, 0)), hub, 0.0, seed))
    a0 = rng.uniform(0, 360)
    for i in range(spokes):
        a = math.radians(a0 + 360.0 * i / spokes)
        d = (0.0, math.cos(a), math.sin(a))
        r0, r1 = hub_r * 0.8, radius - fel * 0.6
        sp = shapes.sweep(shapes.rect_section(0.05, 0.036, 0.01), [(0, d[1] * r0, d[2] * r0), (0, d[1] * r1, d[2] * r1)], scale=lambda t: 1.0 - 0.3 * t,
                          name=f"{name}_spoke{i}", up=(1, 0, 0))
        shapes.smooth_shade(sp, 40.0)
        parts.append(tint(sp, paint, 0.06, seed + i))
    return parts


def _close_ring(ob):
    """A lathe whose profile is a closed loop leaves the seam between its last and first ring open: bridge it."""
    import bmesh
    return shapes.cleanup(ob, merge=2e-4)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    edges = [e for e in bm.edges if e.is_boundary]
    if edges:
        try:
            bmesh.ops.bridge_loops(bm, edges=edges)
        except Exception:  # noqa: BLE001
            bmesh.ops.holes_fill(bm, edges=edges)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()


def wheelset(asset_id, radius, track, width=0.07, spokes=12, paint="wood", hub_r=0.11, seed=0, axle_r=0.035, tyre="iron", hub="wood_dark"):
    """Two wheels on an axle along X, origin at the axle centre: the contract's `wheelset` part. Returns the joined painted object."""
    parts = []
    for s in (-1, 1):
        ws = wheel(radius, width, spokes, hub_r, 0.2, paint, tyre, hub, seed + (1 if s > 0 else 7), name=f"w{s}")
        for o in ws:
            at(o, (s * track / 2, 0, 0), rot=(0, 0, 0) if s > 0 else (0, 0, 180))
        parts += ws
    ax = rod([(-track / 2 - 0.02, 0, 0), (track / 2 + 0.02, 0, 0)], axle_r, "iron", 8, name="axle")
    parts.append(ax)
    return shapes.join(parts, asset_id)


# ---------------------------------------------------------------- finishing: bake, material, export, review

def _compose(asset_id, low, highs, tex, sculpt, wash, edge, extrusion, ray, prefix="m_"):
    d = os.path.join(WORK, asset_id)
    os.makedirs(d, exist_ok=True)
    shapes.triangulate(low)
    grain = (not sculpt) and len(low.data.uv_layers) > 0 and os.path.exists(GRAIN_TEX)
    if grain:
        src, layer = compat.active_uv_data(low)
        compat.set_uv_data(low, src.copy(), "metres")
        low.data.uv_layers.active = layer
        layer.active_render = True
    elif not low.data.uv_layers:
        low.data.uv_layers.new(name="UVMap")
    st = uv.smart(low, 66.0, 0.012 if tex <= 512 else 0.008)
    maps = ("normal", "ao", "curvature") if sculpt else ("ao", "edge")
    srcs = highs if sculpt else None
    baked = bake.bake_maps(low, srcs, tex, maps, d, asset_id, ao_samples=48, extrusion=extrusion, ray=ray, margin=8, bevel_radius=0.012)
    em = bake.emit_attribute_material("paint")
    paint = bake.bake_one(low, srcs or [], "EMIT", tex, 1, extrusion, ray, 8, None, high_materials=em)
    bpy.data.materials.remove(em)
    em = bake.emit_attribute_material("surf")
    surf = bake.bake_one(low, srcs or [], "EMIT", tex, 1, extrusion, ray, 8, None, high_materials=em)
    bpy.data.materials.remove(em)
    ao = np.clip(baked["ao"]["array"][..., 0], 0.0, 1.0)
    lin = np.clip(paint[..., :3], 0.0, 1.0)
    if grain:
        em = bake.emit_attribute_material("aux")
        aux = bake.bake_one(low, [], "EMIT", tex, 1, extrusion, ray, 8, None, high_materials=em)
        bpy.data.materials.remove(em)
        coords = bake.uv_coords(low, "metres", tex, margin=8)
        uv.drop_layer(low, "metres")
        g = img.to_lin(img.load(GRAIN_TEX)[..., :3])
        board = np.mod(np.floor(coords[..., 0] / 10.0), 11.0)
        w = 0.125
        t = np.mod(coords[..., 0], 2 * w)
        t = np.where(t < w, t, 2 * w - t)
        pitch = GRAIN_SIZE[0] / 11.0
        tc = np.stack([(board * pitch + 0.02 + t) / GRAIN_SIZE[0], coords[..., 1] / GRAIN_SIZE[1]], -1)
        gs = bake.sample_tiled(g, tc, (1.0, 1.0))[..., :3]
        ratio = gs / np.maximum(g.reshape(-1, 3).mean(0), 1e-4)
        k = np.clip(aux[..., 0:1], 0.0, 1.0)
        lin = np.clip(lin * (1.0 + (ratio - 1.0) * 1.7 * k), 0.0, 1.0)
    # a ray that found no sculpt leaves a black texel: every paint has some roughness, so roughness 0 marks the misses; fill them from their neighbours
    valid = (surf[..., 0] > 0.05).astype(np.float32)
    if valid.min() < 0.5:
        lin = img.bleed(lin, valid)
        surf = np.concatenate([img.bleed(surf[..., :3], valid), surf[..., 3:]], -1)
        ao = np.where(valid > 0.5, ao, 0.7)
    wk = np.clip(surf[..., 2] * 1.5, 0.0, 1.5)
    if sculpt:
        wear, cav = bake.masks_from_curvature(baked["curvature"]["array"])
    else:
        e = np.clip(baked["edge"]["array"][..., 0], 0.0, 1.0)
        wear, cav = e, np.zeros_like(e)
    # the wash: recesses and occluded folds go darker and a little cooler; the dry-brush: convex edges go lighter
    shade = np.clip((cav * 0.75 + np.clip(1.0 - ao * 1.08, 0.0, 1.0) * 0.95) * wash * wk, 0.0, 0.85)
    washed = lin * np.array((0.50, 0.44, 0.48), np.float32) * 0.5
    lin = lin * (1.0 - shade[..., None]) + washed * shade[..., None]
    hi = np.clip(wear * edge, 0.0, 0.6)[..., None]
    lin = lin + (np.clip(lin * 2.1 + 0.07, 0.0, 1.0) - lin) * hi
    alb = os.path.join(d, asset_id + "_albedo.png")
    img.save(alb, img.to_srgb(np.clip(lin, 0.0, 1.0)))
    rough = np.clip(surf[..., 0] + shade * 0.1 - wear * 0.08, 0.2, 1.0)
    orm = os.path.join(d, asset_id + "_orm.png")
    bake.pack_orm(np.clip(0.35 + 0.65 * ao, 0, 1), rough, np.clip(surf[..., 1], 0.0, 1.0), orm)
    mat = export.pbr_material(prefix + asset_id, alb, baked["normal"]["path"] if sculpt else None, orm)
    low.data.materials.clear()
    low.data.materials.append(mat)
    low.data.polygons.foreach_set("material_index", [0] * len(low.data.polygons))
    for name in ("paint", "surf", "curvature", "_ao"):
        if name in low.data.color_attributes:
            low.data.color_attributes.remove(low.data.color_attributes[name])
    return st


def simple_material(name, color, roughness=0.3, emission=0.0, alpha=1.0):
    """An untextured slot for glass_ and emit_ parts (Unreal replaces them by prefix)."""
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*color, 1.0)
    b.inputs["Roughness"].default_value = roughness
    if emission > 0.0:
        b.inputs["Emission Color"].default_value = (*color, 1.0)
        b.inputs["Emission Strength"].default_value = emission
    if alpha < 1.0:
        b.inputs["Alpha"].default_value = alpha
        try:
            b.inputs["Transmission Weight"].default_value = 0.6
        except Exception:  # noqa: BLE001
            pass
    return m


def finish(asset_id, category, low, highs=None, *, tex=512, sculpt=False, wash=1.0, edge=0.5, anchors=None, parts=None, notes="", extra=None,
           ground=True, extras=(), prefix="m_", plan_kind=None, budget=None, smooth=None, check=True):
    """Bakes, builds the material, joins untextured extras (glass_, emit_ slots), checks and exports. Returns the exported object.
      low     the game mesh (one object, painted for hard-surface assets)
      highs   the sculpt(s) the bakes read when sculpt=True
      extras  objects that keep their own simple material slot"""
    t0 = time.time()
    low.name = asset_id
    low.data.name = asset_id
    size = max(shapes.bounds([low])[1] - shapes.bounds([low])[0])
    extrusion = max(0.01, min(0.02, size * 0.012))
    info = {"id": asset_id, "category": category}
    try:
        if check:
            lo, hi = shapes.bounds([low])
            plan = {"asset": asset_id, "budget_tris": budget or wb.TRI_CEILING.get(category, 8000),
                    "ground": {"sink_min": -0.002, "sink_max": 0.2},
                    "parts": [{"name": asset_id, "center": list((lo + hi) / 2), "size": list(hi - lo), "attach": "ground" if ground else "free",
                               "islands": [1, 9999], "allow_primitive": True, "flat_ok": True, **({"kind": plan_kind} if plan_kind else {})}],
                    "thresholds": {"mirror_min": 0.0, "repeat_cv_min": 0.0}}
            low["part"] = asset_id
            rep = report.check([low], plan, verbose=False)
            info["report_failed"] = [f for f in rep["failed"]]
            for c in rep["checks"]:
                if not c["pass"]:
                    print("LIFE check", asset_id, c["check"], str(c["detail"])[:260].replace("\n", " "))
        st = _compose(asset_id, low, highs, tex, sculpt, wash, edge, extrusion, 0.12 if sculpt else extrusion * 2.5, prefix)
        info["uv"] = {k: (round(v, 3) if isinstance(v, float) else v) for k, v in st.items() if k in ("px_per_m", "uv_coverage", "stretch_p95")}
        if smooth is not None:
            shapes.smooth_shade(low, smooth)
        ob = low
        if extras:
            ob = shapes.join([low] + list(extras), asset_id)
        side = wb.export_asset(ob, asset_id, category, anchors=anchors, parts=parts, notes=notes, ground=ground, strict=False, extra=extra)
        info.update(tris=side["tris"], bytes=side["bytes"], problems=side["problems"], seconds=round(time.time() - t0, 1))
    except Exception as e:  # noqa: BLE001
        traceback.print_exc()
        info["error"] = repr(e)
        ob = low
    SUMMARY[asset_id] = info
    print("LIFE", json.dumps(info))
    return ob


def write_summary(name="summary.json"):
    p = wb.out(name)
    old = {}
    if os.path.exists(p):
        try:
            old = json.load(open(p))
        except Exception:  # noqa: BLE001
            old = {}
    old.update(SUMMARY)
    with open(p, "w") as f:
        json.dump(old, f, indent=1)
    bad = {k: v for k, v in SUMMARY.items() if v.get("error") or v.get("problems") or v.get("report_failed")}
    print(f"LIFE summary: {len(SUMMARY)} assets, {len(bad)} with notes, {time.time() - T0:.0f} s")
    for k, v in bad.items():
        print("  ", k, v.get("error") or "", v.get("problems") or "", v.get("report_failed") or "")


def hide(obs, state=True):
    for o in (obs if isinstance(obs, (list, tuple)) else [obs]):
        o.hide_render = state
        o.hide_viewport = state


def review(obs, name, shots=("far", "near"), figure=True, res=(960, 540), samples=36, az=195.0, **kw):
    """The game-camera review renders of one asset (or a group): <name>_far.jpg, <name>_near.jpg under TTD_OUT/review."""
    obs = obs if isinstance(obs, (list, tuple)) else [obs]
    for s in shots:
        try:
            wb.gamecam(obs, wb.out("review", f"{name}_{s}.jpg"), shot=s, figure=figure, res=res, samples=samples, az=az, **kw)
        except Exception:  # noqa: BLE001
            traceback.print_exc()


def reset():
    lib.reset()


def only(asset_id):
    """--only=a,b limits a build script to some assets (prefix match)."""
    sel = ARGS.get("only")
    if not sel:
        return True
    return any(asset_id.startswith(s) for s in sel.split(","))
