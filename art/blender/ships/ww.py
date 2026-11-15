"""Waterways kit: the walls, copings, towpaths and masonry that canals, locks and quays are made of (category building).

Plan polylines carry the water on their LEFT: a wall's face follows the polyline, its coping overhangs the water a little,
and whatever lies behind it (towpath, bank, quay) runs away from the water. Sections are (o, z): o metres away from the water
(into the bank), z metres up. Everything is built straight in asset coordinates (z = 0 at the water level the piece is
measured from) and joined by sk.finish.

Slots (classes in recipe.json): m_ashlar (coursed stone: ashlar), m_ashlar_trim (copings: ashlar_trim), m_ashlar_wet and
m_brick_blue_wet (under the water: never weathered, the engine's water covers them), m_brick_blue (canal walls: brick),
m_gravel_towpath, m_earth_bank, m_silt_wet (the bed), m_timber_gate (gates: timber), m_iron (gear), m_cobble (quays: paving),
m_stone_concrete_quay (concrete walls: ashlar), m_timber_pile (fender piles: timber).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
from mathutils import Matrix  # noqa: E402

_s = S._srgb
WMATS = {
    "m_ashlar": (_s(150, 142, 126), 0.82, 0.0),
    "m_ashlar_trim": (_s(160, 152, 136), 0.78, 0.0),
    "m_ashlar_wet": (_s(70, 72, 60), 0.35, 0.0),
    "m_brick_blue": (_s(84, 70, 76), 0.78, 0.0),
    "m_brick_blue_wet": (_s(48, 44, 44), 0.35, 0.0),
    "m_gravel_towpath": (_s(128, 116, 96), 0.92, 0.0),
    "m_earth_bank": (_s(96, 88, 64), 0.95, 0.0),
    "m_silt_wet": (_s(52, 48, 38), 0.6, 0.0),
    "m_earth_side": (_s(88, 76, 58), 0.95, 0.0),
    "m_paving_quay": (_s(140, 138, 130), 0.85, 0.0),
    "m_timber_gate": (_s(78, 64, 50), 0.78, 0.0),
    "m_paint_beam_white": (_s(196, 192, 182), 0.5, 0.0),
    "m_cobble": (_s(118, 112, 104), 0.85, 0.0),
    "m_stone_concrete_quay": (_s(150, 148, 140), 0.85, 0.0),
    "m_timber_pile": (_s(84, 72, 58), 0.8, 0.0),
    "m_iron_paint": (_s(30, 32, 31), 0.5, 0.0),
    "m_rail_trim": (_s(80, 76, 72), 0.45, 0.6),
}
for _k, _v in WMATS.items():
    S.MATERIALS.setdefault(_k, _v)
WSURF = {
    "m_ashlar": ("limestone_ashlar", 0.85, 0.9, 0.8, False), "m_ashlar_trim": ("limestone_ashlar", 0.7, 0.8, 0.8, False),
    "m_ashlar_wet": ("stone_wet_algae", 0.85, 0.9, 0.8, False), "m_brick_blue": ("brick_engineering_blue", 0.9, 0.9, 0.8, False),
    "m_brick_blue_wet": ("brick_engineering_blue", 0.7, 0.9, 0.8, False), "m_gravel_towpath": ("towpath_gravel", 0.9, 1.0, 0.8, False),
    "m_earth_bank": ("grass_rough", 0.9, 1.0, 0.8, False), "m_silt_wet": ("river_bank_detail", 0.8, 1.0, 0.8, False), "m_earth_side": ("earth_path", 0.8, 1.0, 0.8, False),
    "m_paving_quay": ("concrete_quay", 0.8, 0.7, 0.8, False),
    "m_timber_gate": ("lock_gate_timber", 0.85, 1.0, 0.8, False), "m_cobble": ("cobblestone", 0.9, 1.0, 0.8, False),
    "m_stone_concrete_quay": ("concrete_quay", 0.85, 0.8, 0.8, False), "m_timber_pile": ("quay_timber", 0.85, 1.0, 0.8, False),
}
try:
    import surf as _surf
    for _k, _v in WSURF.items():
        if _surf.find(_v[0])[0]:
            _surf.SURFACES[_k] = _v
except Exception as _e:  # noqa: BLE001
    print("ww: no surf", _e)


def init():
    sk.init()
    for k in WMATS:
        rs.material(k)


# ------------------------------------------------------------------ polylines

def arc(c, r, a0, a1, n=24):
    """Points on a circle about c from angle a0 to a1 (degrees, counter-clockwise from +X)."""
    return [(c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a))) for a in np.linspace(a0, a1, n)]


def _normals(pl):
    """Left normals (toward the water) at each point of a polyline (averaged at the joints)."""
    P = np.array(pl, np.float64)
    T = np.zeros_like(P)
    T[1:-1] = P[2:] - P[:-2]
    T[0] = P[1] - P[0]
    T[-1] = P[-1] - P[-2]
    T /= np.linalg.norm(T, axis=1, keepdims=True)
    return P, np.stack([-T[:, 1], T[:, 0]], 1)


def sweep(pl, section, slot, name="sweep", part=None, closed=True, caps=True, slots=None):
    """A solid swept along a plan polyline: each section point (o, z) sits at p - n * o (o > 0 away from the water)."""
    P, N = _normals(pl)
    m = len(section)
    V, F, FS = [], [], []
    for p, n in zip(P, N):
        for (o, z) in section:
            V.append((p[0] - n[0] * o, p[1] - n[1] * o, z))
    nseg = m if closed else m - 1
    for i in range(len(P) - 1):
        a, b = i * m, (i + 1) * m
        for k in range(nseg):
            k1 = (k + 1) % m
            F.append((a + k, b + k, b + k1, a + k1))
            FS.append(slots[k] if slots else slot)
    if caps and closed:
        F.append(tuple(range(m)))
        FS.append(slots[0] if slots else slot)
        last = (len(P) - 1) * m
        F.append(tuple(last + k for k in reversed(range(m))))
        FS.append(slots[0] if slots else slot)
    ob = rs.mesh(name, V, F, slot, part or name, True, FS)
    rs.recalc(ob)
    rs.sharp(ob, 35.0)
    return ob


def resample(pl, step):
    """The polyline resampled every `step` metres (keeping its ends)."""
    P = np.array(pl, np.float64)
    seg = np.linalg.norm(np.diff(P, axis=0), axis=1)
    s = np.concatenate([[0], np.cumsum(seg)])
    n = max(1, int(round(s[-1] / step)))
    t = np.linspace(0, s[-1], n + 1)
    return [(float(np.interp(x, s, P[:, 0])), float(np.interp(x, s, P[:, 1]))) for x in t], float(s[-1])


def sub(pl, t0, t1, n=4):
    P = np.array(pl, np.float64)
    seg = np.linalg.norm(np.diff(P, axis=0), axis=1)
    s = np.concatenate([[0], np.cumsum(seg)])
    t = np.linspace(t0, t1, n)
    return [(float(np.interp(x, s, P[:, 0])), float(np.interp(x, s, P[:, 1]))) for x in t]


# ------------------------------------------------------------------ the pieces of a wall

def copings(pl, z_top, width=0.35, thick=0.24, slot="m_ashlar_trim", nose=0.03, seed=1, block=(0.7, 1.1), name="coping"):
    """Coping stones along a wall's top: each its own block with a rounded nose over the water, a hair of gap and lift between."""
    rng = np.random.default_rng(seed)
    _, Ltot = resample(pl, 0.1)
    o = []
    t = 0.0
    while t < Ltot - 0.05:
        ln = float(rng.uniform(*block))
        t1 = min(Ltot, t + ln)
        if Ltot - t1 < 0.35:
            t1 = Ltot
        dz = float(rng.uniform(-0.012, 0.012))
        sec = [(-nose, z_top - thick), (-nose, z_top - 0.05 + dz), (-nose + 0.02, z_top - 0.012 + dz), (0.03, z_top + dz), (width - 0.02, z_top + dz),
               (width, z_top - 0.02 + dz), (width, z_top - thick)]
        pts = sub(pl, t + 0.004, t1 - 0.004, n=max(2, int((t1 - t) / 0.25) + 1))
        b = sweep(pts, sec, slot, name=name, part="copings")
        if rng.random() < 0.35:
            rs.set_tone(b, float(rng.uniform(0.04, 0.16)))
        o.append(b)
        t = t1
    return o


def brick_wall(pl, z0, z1, z_wet=0.0, thick=0.5, slot="m_brick_blue", wet="m_brick_blue_wet", name="wall"):
    """A battered brick wall face from z0 up to z1 (the coping sits on it), the part under z_wet in the wet slot; rows of
    faces every 0.3 m so the tide band and the stains have vertices."""
    zs = sorted(set([z0, z1, z_wet] + list(np.arange(z0, z1, 0.3))))
    zs = [z for z in zs if z0 <= z <= z1]
    sec = [(thick, z0)] + [(0.0 + 0.02 * (z1 - z) / max(z1 - z0, 1e-3), z) for z in zs] + [(thick, z1)]
    slots = [wet] + [wet if z < z_wet - 1e-4 else slot for z in zs[:-1]] + [slot, slot]
    P, _ = resample(pl, 0.5)
    return sweep(P, sec, slot, name=name, part="walls", slots=slots)


def ashlar_face(pl, z0, z1, z_wet=0.0, course=0.42, block=(0.6, 1.15), proud=(0.0, 0.018), slot="m_ashlar", wet="m_ashlar_wet", seed=3, name="ashlar",
                core=0.6):
    """Coursed stone along a STRAIGHT wall (pl = two points): a core slab set back 3 cm, and in front of it every stone its own
    chamfered block, a little proud or sunk, joints broken course by course."""
    rng = np.random.default_rng(seed)
    (x0, y0), (x1, y1) = pl[0], pl[-1]
    L = math.hypot(x1 - x0, y1 - y0)
    d = ((x1 - x0) / L, (y1 - y0) / L)
    n = (-d[1], d[0])                             # toward the water
    o = []
    # the core behind the stones
    sec = [(core, z0), (0.03, z0), (0.03, z1), (core, z1)]
    o.append(sweep([pl[0], pl[-1]], sec, wet if z1 <= z_wet else slot, name=name + "_core", part="walls"))
    z = z0
    k = 0
    while z < z1 - 0.05:
        h = min(course * float(rng.uniform(0.9, 1.1)), z1 - z)
        t = -float(rng.uniform(0.0, block[1])) if k % 2 else 0.0
        while t < L:
            ln = float(rng.uniform(*block))
            a, b = max(t, 0.0), min(t + ln, L)
            if b - a > 0.12:
                pr = float(rng.uniform(*proud))
                sl = wet if z + h <= z_wet + 0.05 else slot
                bx = sk.box(a + 0.006, b - 0.006, -pr - 0.0, 0.08, z + 0.006, z + h - 0.006, sl, 0.014, name, "walls", grid=0)
                M = Matrix(((d[0], -n[0], 0, x0), (d[1], -n[1], 0, y0), (0, 0, 1, 0), (0, 0, 0, 1)))
                bx.data.transform(M)
                if rng.random() < 0.3:
                    rs.set_tone(bx, float(rng.uniform(0.04, 0.2)))
                o.append(bx)
            t += ln
        z += h
        k += 1
    return o


def strip(pl, o0, o1, z, slot, name="strip", fall=0.02, depth=0.4, edge=0.0):
    """A flat strip behind a wall (towpath, bank, quay) from o0 to o1, with a slight cross-fall away from the water."""
    sec = [(o0, z - depth), (o0, z), (o1, z - fall), (o1 + edge, z - fall - edge * 0.6), (o1 + edge, z - depth)]
    P, _ = resample(pl, 0.5)
    side = "m_earth_side" if slot in ("m_earth_bank", "m_gravel_towpath") else slot
    return sweep(P, sec, slot, name=name, part="ground", slots=[side, slot, slot if edge else side, side, side])


def bed(poly, z, slot="m_silt_wet", name="bed"):
    """The bed under the water: a slab of a plan polygon (CCW)."""
    return rs.plate(poly, 0.3, slot, "+Z", z, name=name, part="bed", chamfer=0.0, grid=1.0)


def tide_story(z_low, z_high=None, seed=1, bank_top=1.0):
    """Vertex-colour story for walls at the water: dark and green below the high water line (or a band above the water),
    a pale line where the water stands; moss along the coping's back."""
    from lib.sdf import Noise
    nz = Noise(seed + 7)

    def fn(P, N):
        Pf = P.astype(np.float32)
        f = nz.fbm(Pf * np.array([0.9, 0.9, 1.6], np.float32), 3)
        zt = (z_high if z_high is not None else z_low + 0.25) + 0.06 * f
        vert = np.abs(N[:, 2]) < 0.6
        return np.clip(((P[:, 2] < zt) * (0.75 + 0.25 * f)) * vert, 0.0, 1.0)
    return fn


def apply_story(objs, fn, tint=(0.45, 0.52, 0.38)):
    import story
    for ob in objs:
        story.mark(ob, fn, tint)


def export_building(asset_id, ob, parts=None, entries=None, anchors=None, info=None, notes="", footprint=(1, 1), age=0.7, ground_z=None, dry=False):
    """Exports a waterway piece (category building): occlusion into the vertex colour, the parts first, then the piece."""
    import kit
    import surf
    from ttd import wb
    parts = parts or {}
    kit.weather(ob, dict(parts), [], None, strength=0.55, floor=0.5, samples=24)
    if dry or sk.LOCAL:
        return None
    for mid, p in parts.items():
        kind = next((e["kind"] for e in (entries or []) if e["mesh"] == mid), None)
        wb.export_asset(p, mid, "building", ground=False, notes=f"moving part of {asset_id}; its origin is its pivot",
                        extra={"part_of": asset_id, "age": age, "surfaces": surf.table([m.name for m in p.data.materials if m])}, vertex_color="ACTIVE",
                        part_kind=kind or "gate", wmask_ground_z=None)
    extra = dict(info or {})
    extra["tiles"] = list(footprint)      # the tiles it stands on; no footprint check: like the weir it runs to (and over) the tile's edges
    extra.update({"age": age, "surfaces": surf.table([m.name for m in ob.data.materials if m]),
                  "material_params": {m.name: {"base_color_linear": list(S.MATERIALS[m.name][0]), "roughness": S.MATERIALS[m.name][1], "metallic": S.MATERIALS[m.name][2]}
                                      for m in ob.data.materials if m and m.name in S.MATERIALS}})
    return wb.export_asset(ob, asset_id, "building", footprint_tiles=None, parts=entries or [], anchors=anchors or {}, ground=False, notes=notes, extra=extra,
                           vertex_color="ACTIVE", wmask_ground_z=ground_z)


def edge_points(pl, o, z, step=0.5, seed=1, keep=0.6, jitter=0.15, clumps=True):
    """Points along a wall's polyline, o metres behind its face (negative: in front, over the water), at height z
    (a number or (z0, z1)), thinned to `keep` and gathered into clumps with bare lengths between."""
    rng = np.random.default_rng(seed)
    P, N = _normals(resample(pl, step)[0])
    out = []
    cl = np.sin(np.linspace(0, 1, len(P)) * rng.uniform(6, 14) + rng.uniform(0, 6)) if clumps else np.ones(len(P))
    for p, n, c in zip(P, N, cl):
        if rng.random() > keep * (0.4 + 0.9 * max(c, 0.0)):
            continue
        oo = o + float(rng.uniform(-jitter, jitter)) * (1 if o > 0 else 0.2)
        zz = float(rng.uniform(*z)) if isinstance(z, tuple) else z
        out.append((float(p[0] - n[0] * oo), float(p[1] - n[1] * oo), zz))
    return out
