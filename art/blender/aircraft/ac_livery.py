"""Liveries for the quality pass: paint bands that follow the skin, on fuselages, fins, wings and nacelles.

The engine tints two slots per company (docs/art/asset-contract.md, "Aircraft and airports"):
    m_air_livery    the company's primary colour (sidecar paint_slot)
    m_air_livery2   the company's secondary colour (sidecar paint_slot2)
Both are near white in the asset. Fixed paints (black anti-glare, polished metal, warning red) are this module's MATS.

A band is a separate skin a few millimetres proud of the surface, cut to any outline in the surface's own parameters:
    skin_band(fus, y0, y1, lo, hi, slot)          fuselage: between fractions lo(y) and hi(y) (-1 keel .. +1 crown)
    wing_band(wing, s0, s1, lo, hi, slot, faces)  wing, fin or tailplane: between chord fractions lo(s) and hi(s)
lo and hi are numbers, callables, or [(y, f)] lists (smooth monotone interpolation). Where hi <= lo there is no band, so a
band can taper to a point. Stack bands with growing `off` (secondary pinstripes over a primary cheatline).
"""
import math

import numpy as np
from mathutils import Vector

import ac_kit as K
import rs
import standards as S

srgb = S._srgb

MATS = {
    "m_air_livery2": (srgb(236, 236, 232), 0.36, 0.0),          # the company's secondary colour: near white, the engine tints it
    "m_air_alu_polished": (srgb(214, 217, 220), 0.13, 1.0),     # polished bare metal: bright, mirror-like, the 1930s to 1960s
    "m_air_paint_black": (srgb(24, 25, 27), 0.52, 0.0),         # anti-glare panels, walkways, de-icing surrounds
    "m_air_paint_red": (srgb(168, 30, 26), 0.40, 0.0),          # warning red: fixed (wing walk edges, prop warning)
    "m_air_paint_cream": (srgb(226, 214, 186), 0.42, 0.0),      # period cream (1920s to 1950s trim)
    "m_air_paint_white": (srgb(236, 236, 232), 0.34, 0.0),      # gloss white (crowns, fixed white stripes)
    "m_air_paint_light": (srgb(196, 198, 198), 0.40, 0.0),      # light grey wing and tailplane tops
}
S.MATERIALS.update(MATS)
K.MATS.update(MATS)

SURFACES = {
    "m_air_livery2": ("film_aged", 0.40, 0.08, 0.6, False),
    "m_air_alu_polished": ("alu_skin_weathered", 0.45, 0.05, 0.6, False),
    "m_air_paint_black": ("film_aged", 0.45, 0.10, 0.8, False),
    "m_air_paint_red": ("film_aged", 0.45, 0.08, 0.6, False),
    "m_air_paint_cream": ("film_aged", 0.45, 0.08, 0.6, False),
    "m_air_paint_white": ("film_aged", 0.35, 0.06, 0.5, False),
}


def _f(v):
    if callable(v):
        return v
    if isinstance(v, (int, float)):
        return lambda q: float(v)
    f = K.pchip(v)
    return lambda q: float(f(q))


def _cosspace(a, b, n):
    return [a + (b - a) * (0.5 - 0.5 * math.cos(math.pi * i / n)) for i in range(n + 1)]


def fus_point(fus, y, f, side, off=0.0):
    x, z = fus.section(y, np.array([f]))
    p = Vector((fus.x0 + side * float(x[0]), y, float(z[0])))
    n = fus.normal(p)
    if (n.x * side < -1e-6 and abs(f) < 0.98) or (abs(f) >= 0.98 and n.z * f < 0):
        n = -n
    return p + n * off, n


def _grid(points, normals, slot, name, out_fn):
    """points[i][j] (i along, j across) -> quads, skipping strips that are empty (None)."""
    verts, faces, uvs, sl = [], [], [], []
    index = {}
    for i, row in enumerate(points):
        if row is None:
            continue
        for j, p in enumerate(row):
            index[(i, j)] = len(verts)
            verts.append(tuple(p))
    for i in range(len(points) - 1):
        a, b = points[i], points[i + 1]
        if a is None or b is None:
            continue
        for j in range(len(a) - 1):
            q = (index[(i, j)], index[(i + 1, j)], index[(i + 1, j + 1)], index[(i, j + 1)])
            faces.append(q)
            uvs += [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
            sl.append(slot)
    if not faces:
        return None
    ob = K.mesh_uv(name, verts, faces, uvs, sl, name)
    K.orient_out(ob, out_fn)
    return ob


def skin_band(fus, y0, y1, lo, hi, slot="m_air_livery", sides=(1, -1), off=0.004, dy=0.12, nr=None, name="band"):
    """A paint band on a fuselage (or nacelle) between fractions lo(y) and hi(y). nr: rows across (default from the width)."""
    lo, hi = _f(lo), _f(hi)
    n = max(2, int(math.ceil((y1 - y0) / dy)))
    ys = [y0 + (y1 - y0) * i / n for i in range(n + 1)]
    out = []
    for side in sides:
        pts = []
        for y in ys:
            a, b = lo(y), hi(y)
            a, b = max(-1.0, a), min(1.0, b)
            if b - a < 0.004:
                pts.append(None)
                continue
            k = nr or max(2, int(math.ceil((b - a) / 0.08)))
            pts.append([fus_point(fus, y, a + (b - a) * j / k, side, off)[0] for j in range(k + 1)])
        # rows must have equal length to join: rebuild with the largest count
        kmax = max((len(r) for r in pts if r), default=0)
        if kmax == 0:
            continue
        pts2 = []
        for y, r in zip(ys, pts):
            if r is None:
                pts2.append(None)
                continue
            a, b = max(-1.0, lo(y)), min(1.0, hi(y))
            pts2.append([fus_point(fus, y, a + (b - a) * j / (kmax - 1), side, off)[0] for j in range(kmax)])
        ob = _grid(pts2, None, slot, f"{name}_{'r' if side > 0 else 'l'}", lambda c, s=side: _fus_out(fus, c))
        if ob:
            out.append(ob)
    return out


def _fus_out(fus, c):
    n = fus.normal(c)
    return n if n.length > 0 else Vector((0, 0, 1))


def crown_band(fus, y0, y1, half, slot="m_air_livery", off=0.004, dy=0.12, name="crown"):
    """A band over the top centre line, half(y) a fraction of the half-girth from the crown (0..1)."""
    half = _f(half)
    return skin_band(fus, y0, y1, lambda y: 1.0 - half(y), 1.0, slot, (1, -1), off, dy, name=name)


def wing_band(wing, s0, s1, lo, hi, slot="m_air_livery", faces=(True, False), off=0.004, ds=0.12, nr=None, name="wband", mirror=None):
    """A band on a lifting surface between chord fractions lo(s) and hi(s), on the upper (True) and/or lower face.
    For a fin (span z) upper is the +x side."""
    lo, hi = _f(lo), _f(hi)
    n = max(2, int(math.ceil((s1 - s0) / ds)))
    ss = [s0 + (s1 - s0) * i / n for i in range(n + 1)]
    out = []
    for up in faces:
        rows = []
        k = nr or max(2, int(math.ceil(max(hi(s) - lo(s) for s in ss) * 14)))
        for s in ss:
            a, b = max(0.0, lo(s)), min(1.0, hi(s))
            if b - a < 0.002:
                rows.append(None)
                continue
            r = []
            for j in range(k + 1):
                p, nn = wing.surface(s, a + (b - a) * j / k, up)
                r.append(p + nn * off)
            rows.append(r)
        ref = Vector((0, 0, 1)) if wing.span == "x" else Vector((1, 0, 0))
        ref = ref * (1 if up else -1)
        ob = _grid(rows, None, slot, f"{name}_{int(up)}", lambda c, ref=ref: ref)
        if ob:
            out.append(ob)
            if mirror if mirror is not None else wing.span == "x":
                out.append(rs.mirror_x(ob, ob.name + "_m", name))
    return out


def ring_band(fus, y0, y1, slot, off=0.004, dy=0.06, name="ring"):
    """A full ring of paint round a nacelle or fuselage between stations y0 and y1."""
    return skin_band(fus, y0, y1, -1.0, 1.0, slot, (1, -1), off, dy, name=name)
