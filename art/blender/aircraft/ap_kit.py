"""Airport kit: slabs, markings and fittings for the runway, taxiway and apron pieces (category `airport`).

Every piece lies on the tile grid: origin on the ground at the centre of its footprint, the runway along Y. A piece's
surface is one slab (top at z = 0.04, its skirt sunk to -0.12 so it never floats on uneven ground), cut on a 0.5 m grid so the
vertex colours can carry tyre rubber, oil and wear. Markings are geometry 6 mm above the slab, on paint slots whose surface
is the worn-paint photograph. UVs in metres, offset so the textures' 4 m slab joints fall on the tile edges.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import ac_kit as K  # noqa: E402  (installs the rolling helpers on the path)
import rs  # noqa: E402
import standards as S  # noqa: E402
from lib import shapes  # noqa: E402

srgb = S._srgb
TOP = 0.04
PAINT_Z = TOP + 0.006

MATS = {
    "m_runway_concrete": (srgb(150, 148, 142), 0.86, 0.0),
    "m_runway_asphalt": (srgb(92, 91, 88), 0.88, 0.0),
    "m_taxi_asphalt": (srgb(98, 96, 92), 0.88, 0.0),
    "m_apron_concrete": (srgb(160, 157, 150), 0.84, 0.0),
    "m_runway_shoulder": (srgb(92, 90, 86), 0.9, 0.0),
    "m_runway_paint": (srgb(196, 196, 190), 0.72, 0.0),
    "m_runway_paint_yellow": (srgb(214, 168, 42), 0.70, 0.0),
    "m_runway_paint_red": (srgb(150, 36, 30), 0.72, 0.0),
    "m_airfield_grass": (srgb(88, 106, 46), 0.95, 0.0),
    "m_airfield_marker": (srgb(222, 220, 212), 0.7, 0.0),
    "nosnow_light_body": (srgb(200, 170, 40), 0.55, 0.2),
    "emit_runway_edge": (srgb(255, 244, 220), 0.3, 0.0),
    "emit_runway_green": (srgb(60, 255, 120), 0.3, 0.0),
    "emit_runway_red": (srgb(255, 50, 40), 0.3, 0.0),
    "emit_taxi_blue": (srgb(60, 110, 255), 0.3, 0.0),
}
S.MATERIALS.update(MATS)

SURFACES = {
    "m_runway_concrete": ("runway_concrete", 0.95, 0.40, 0.8, False),
    "m_runway_asphalt": ("runway_asphalt", 0.5, 0.40, 0.8, False),
    "m_taxi_asphalt": ("taxiway_asphalt", 0.55, 0.40, 0.8, False),
    "m_runway_shoulder": ("taxiway_asphalt", 0.6, 0.40, 0.8, False),
    "m_apron_concrete": ("apron_concrete_stained", 0.5, 0.40, 0.8, False),
    "m_runway_paint": ("paint_marking_worn", 0.55, 0.30, 0.8, False),
    "m_runway_paint_yellow": ("paint_marking_worn", 0.55, 0.30, 0.8, False),
    "m_runway_paint_red": ("paint_marking_worn", 0.80, 0.30, 0.8, False),
    "m_airfield_grass": ("grass_flock_a", 0.95, 0.50, 0.6, False),     # the meadow's own photograph: the strip is mown meadow
}


def slab(w, l, slot, grid=0.5, name="slab", u0=None, v0=None, skirt=0.16, cx=0.0, cy=0.0):
    """A pavement slab w (x) by l (y) centred on (cx, cy): a grid top at z = TOP and a skirt down to -skirt+TOP."""
    nx = max(1, int(round(w / grid)))
    ny = max(1, int(round(l / grid)))
    xs = np.linspace(cx - w / 2, cx + w / 2, nx + 1)
    ys = np.linspace(cy - l / 2, cy + l / 2, ny + 1)
    u0 = (w / 2 + 2.0) if u0 is None else u0
    v0 = (l / 2 + 2.0) if v0 is None else v0
    verts, faces, uvs, sl = [], [], [], []
    for j, y in enumerate(ys):
        for i, x in enumerate(xs):
            verts.append((x, y, TOP))

    def vid(i, j):
        return j * (nx + 1) + i
    for j in range(ny):
        for i in range(nx):
            faces.append((vid(i, j), vid(i + 1, j), vid(i + 1, j + 1), vid(i, j + 1)))
            uvs += [(xs[i] + u0, ys[j] + v0), (xs[i + 1] + u0, ys[j] + v0), (xs[i + 1] + u0, ys[j + 1] + v0), (xs[i] + u0, ys[j + 1] + v0)]
            sl.append(slot)
    # skirt round the edge
    ring = [vid(i, 0) for i in range(nx + 1)] + [vid(nx, j) for j in range(1, ny + 1)] + [vid(i, ny) for i in range(nx - 1, -1, -1)] + \
           [vid(0, j) for j in range(ny - 1, 0, -1)]
    base = len(verts)
    for k in ring:
        x, y, _ = verts[k]
        verts.append((x, y, TOP - skirt))
    n = len(ring)
    for a in range(n):
        b = (a + 1) % n
        faces.append((ring[a], base + a, base + b, ring[b]))
        uvs += [(0, 0), (0, skirt), (1, skirt), (1, 0)]
        sl.append(slot)
    ob = K.mesh_uv(name, verts, faces, uvs, sl, "surface", smooth=False)
    rs.recalc(ob)
    K.orient_out(ob, lambda c: Vector((0, 0, 1)) if c.z > TOP - 0.01 else Vector((c.x - cx, c.y - cy, 0)).normalized())
    return ob


def paint_quads(quads, slot, name="paint", grid=0.5):
    """Markings: each quad a list of four (x, y) corners (counter-clockwise), subdivided, at PAINT_Z."""
    verts, faces, uvs, sl = [], [], [], []
    for q in quads:
        q = [Vector((p[0], p[1], 0)) for p in q]
        la = max((q[1] - q[0]).length, (q[2] - q[3]).length)
        lb = max((q[3] - q[0]).length, (q[2] - q[1]).length)
        na, nb = max(1, int(math.ceil(la / grid))), max(1, int(math.ceil(lb / grid)))
        base = len(verts)
        rng = np.random.default_rng(int(abs(q[0].x * 7.3 + q[0].y * 13.1) * 100) % 100000)
        for j in range(nb + 1):
            t = j / nb
            p0 = q[0].lerp(q[3], t)
            p1 = q[1].lerp(q[2], t)
            for i in range(na + 1):
                p = p0.lerp(p1, i / na)
                if i in (0, na) or j in (0, nb):            # a hand-painted edge: never ruler straight
                    p = p + Vector((rng.normal(0, 0.012), rng.normal(0, 0.012), 0))
                verts.append((p.x, p.y, PAINT_Z))
        for j in range(nb):
            for i in range(na):
                a = base + j * (na + 1) + i
                faces.append((a, a + 1, a + na + 2, a + na + 1))
                c = [verts[a], verts[a + 1], verts[a + na + 2], verts[a + na + 1]]
                uvs += [(v[0], v[1]) for v in c]
                sl.append(slot)
    if not faces:
        return None
    ob = K.mesh_uv(name, verts, faces, uvs, sl, "markings", smooth=False)
    K.orient_out(ob, lambda c: Vector((0, 0, 1)))
    return ob


def rect(x0, x1, y0, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def arc_band(cx, cy, r, w, a0, a1, n=12):
    """Quads of a curved line of width w along a circle (centre, radius) from angle a0 to a1 (degrees)."""
    out = []
    for k in range(n):
        t0 = math.radians(a0 + (a1 - a0) * k / n)
        t1 = math.radians(a0 + (a1 - a0) * (k + 1) / n)
        ri, ro = r - w / 2, r + w / 2
        out.append([(cx + ri * math.cos(t0), cy + ri * math.sin(t0)), (cx + ro * math.cos(t0), cy + ro * math.sin(t0)),
                    (cx + ro * math.cos(t1), cy + ro * math.sin(t1)), (cx + ri * math.cos(t1), cy + ri * math.sin(t1))])
    if a1 < a0:
        out = [[q[1], q[0], q[3], q[2]] for q in out]
    return out


def edge_light(x, y, slot="emit_runway_edge", name="edge_light", h=0.32):
    """An elevated edge light: a frangible yellow stem on a base, a lens on top."""
    obs = [rs.revolve([(0.0, 0.0), (0.09, 0.0), (0.09, 0.05), (0.03, 0.07), (0.025, h - 0.06), (0.0, h - 0.06)], axis="Z", at=(x, y, TOP - 0.02), seg=10,
                      slot="nosnow_light_body", name=name, part="lights"),
           rs.revolve([(0.0, h - 0.07), (0.045, h - 0.07), (0.05, h - 0.02), (0.035, h + 0.02), (0.0, h + 0.03)], axis="Z", at=(x, y, TOP - 0.02), seg=10,
                      slot=slot, name=name + "_lens", part="lights")]
    return obs


def marker_board(x, y, rot=0.0, w=1.6, h=0.5, name="marker"):
    """A white-painted timber boundary marker of a grass field: an L of two low boards on pegs."""
    obs = []
    for (dx, dy, ax) in ((0.0, 0.0, 0.0), (0.0, 0.0, 90.0)):
        b = rs.box(0.0, w, -0.02, 0.02, 0.06, 0.06 + h * 0.4, "m_airfield_marker", name=name, part="markers")
        rs.xf(b, Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(rot + ax), 4, "Z"))
        obs.append(b)
    return obs


def tyre_rubber(W, strength=1.0, centre=0.0):
    """Rubber on a touchdown zone: two dark bands where the main gear rolls, streaked along the runway."""
    import story

    def fn(P, N):
        x = P[:, 0] - centre
        band = np.exp(-((np.abs(x) - W * 0.11) / (W * 0.09)) ** 2) + 0.6 * np.exp(-(x / (W * 0.08)) ** 2)
        streak = 0.35 + 0.9 * story.sample("streaks_rain", P[:, 0] / 9.0 + 0.2, P[:, 1] / 7.0)
        return np.clip(strength * band * streak, 0.0, 0.85)
    return fn


def scuffs(strength=0.5, scale=6.0, seed=0.0, name="oil_grease"):
    import story

    def fn(P, N):
        return np.clip(strength * story.ss(0.35, 0.8, story.sample(name, P[:, 0] / scale + seed, P[:, 1] / scale + seed * 0.7)), 0.0, 0.8)
    return fn
