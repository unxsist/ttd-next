"""Aircraft kit: the shapes every aircraft in this folder is built from (docs/art/asset-contract.md, "Aircraft and airports").

Coordinates: metres, nose at -Y, x across (left wing at -X), z up; built level with the main wheels on z = 0 (a taildragger
is pitched onto its tail wheel at the end, see ground_pitch). Slots come from the rolling stock's standards table, to which
this module adds the aircraft slots (MATS), so rs.material(), kit.weather() and surf.dress() work unchanged.

    Fuselage(spec)    a lofted body from plan and side profiles: superellipse sections, rows where the livery needs edges,
                      queries on its surface (side_x, top_z, normal) for windows, doors and seams
    Wing(stations)    a lofted lifting surface (wings, tailplanes, fins, pylons, struts) from NACA-style sections
    propeller()       blades with planform, pitch and twist round a hub, at the origin, axis -Y
    gear_leg()        oleo, torque links, axle and wheels; bogies for the big ones
    patch()           a window, door or panel that follows a surface, a few mm proud
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
for p in (os.path.join(HERE, ".."), os.path.join(HERE, "..", "rolling")):
    if p not in sys.path:
        sys.path.append(p)

import bmesh  # noqa: E402
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import standards as S  # noqa: E402
import rs  # noqa: E402
from lib import shapes  # noqa: E402

srgb = S._srgb

# slot: (linear base colour, roughness, metallic)
MATS = {
    "m_air_paint": (srgb(222, 220, 212), 0.38, 0.0),          # white airliner paint, a little chalky
    "m_air_livery": (srgb(236, 236, 232), 0.36, 0.0),         # the company colour: near white, the engine tints it
    "m_air_paint_grey": (srgb(150, 152, 154), 0.42, 0.0),     # belly grey
    "m_air_paint_dark": (srgb(44, 47, 52), 0.45, 0.0),        # anti-glare panel, walkway, dark trim
    "m_air_alu": (srgb(178, 180, 182), 0.30, 1.0),            # bare aluminium skin, dulled
    "m_air_alu_dull": (srgb(150, 150, 148), 0.46, 1.0),       # cowlings, unpolished panels
    "m_air_livery_fabric": (srgb(232, 230, 222), 0.58, 0.0),  # the company colour on doped fabric: near white, the engine tints it
    "m_air_emblem": (srgb(226, 224, 218), 0.40, 0.0),         # fin emblems: plain paint (the aged-film photograph streaks across them)
    "m_air_composite": (srgb(214, 216, 214), 0.42, 0.0),      # 2040s painted composite
    "m_air_fabric": (srgb(196, 186, 160), 0.62, 0.0),         # doped linen, silver-cream aged
    "m_air_fabric_tape": (srgb(182, 172, 146), 0.60, 0.0),    # rib tapes, a shade darker
    "m_air_fabric_dark": (srgb(58, 70, 52), 0.58, 0.0),       # dark green doped fuselage of the biplane
    "m_air_wood": (srgb(120, 72, 36), 0.34, 0.0),             # varnished propeller, struts
    "m_air_deice": (srgb(30, 30, 31), 0.70, 0.0),             # rubber de-icing boots on leading edges
    "m_air_metal_hot": (srgb(66, 58, 52), 0.55, 0.8),         # exhausts that have been hot
    "m_air_engine": (srgb(48, 48, 50), 0.48, 0.6),            # cylinders, crankcase
    "m_air_prop": (srgb(40, 40, 42), 0.50, 0.3),              # black propeller blades
    "m_air_prop_tip": (srgb(196, 160, 30), 0.45, 0.0),        # yellow tip warning
    "m_air_spinner": (srgb(170, 172, 174), 0.28, 1.0),
    "nosnow_air_gear": (srgb(160, 162, 164), 0.40, 0.4),      # gear legs, light grey paint
    "nosnow_air_chrome": (srgb(220, 220, 222), 0.12, 1.0),    # oleo slider
    "nosnow_tyre": (srgb(26, 26, 27), 0.80, 0.0),
    "nosnow_air_wheel": (srgb(120, 122, 124), 0.40, 0.7),     # wheel hubs
    "nosnow_air_intake": (srgb(26, 27, 29), 0.50, 0.3),       # inside of intakes and cowls
    "nosnow_air_fan": (srgb(120, 124, 128), 0.32, 1.0),       # titanium fan
    "m_air_seam": (srgb(104, 106, 108), 0.50, 0.3),              # panel seams, door gaps, hinge lines
    "m_rotor_disc": (srgb(40, 40, 42), 0.6, 0.0),             # the blur disc's colour; the engine makes it see-through
    "glass_cockpit": (srgb(36, 46, 58), 0.05, 0.0),        # deep blue-grey: reads as glass with a sky in it, not a hole
    "glass_cabin": (srgb(32, 40, 50), 0.06, 0.0),
    "emit_nav_red": (srgb(255, 40, 30), 0.3, 0.0),
    "emit_nav_green": (srgb(40, 255, 90), 0.3, 0.0),
    "emit_beacon": (srgb(255, 60, 40), 0.3, 0.0),
    "emit_strobe": (srgb(255, 255, 255), 0.3, 0.0),
    "emit_landing": (srgb(255, 248, 230), 0.3, 0.0),
}
S.MATERIALS.update(MATS)


def init():
    rs.init()


# ================================================================ profiles

def pchip(points):
    """A smooth monotone interpolant through [(x, y)] (Fritsch-Carlson); flat beyond the ends."""
    P = sorted(points)
    x = np.array([p[0] for p in P], np.float64)
    y = np.array([p[1] for p in P], np.float64)
    n = len(x)
    if n == 1:
        return lambda q: np.full(np.shape(q), y[0])
    h = np.diff(x)
    d = np.diff(y) / h
    m = np.zeros(n)
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] <= 0:
            m[i] = 0.0
        else:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def f(q):
        q = np.asarray(q, np.float64)
        qc = np.clip(q, x[0], x[-1])
        i = np.clip(np.searchsorted(x, qc) - 1, 0, n - 2)
        t = (qc - x[i]) / h[i]
        h00, h10, h01, h11 = 2 * t ** 3 - 3 * t ** 2 + 1, t ** 3 - 2 * t ** 2 + t, -2 * t ** 3 + 3 * t ** 2, t ** 3 - t ** 2
        return h00 * y[i] + h10 * h[i] * m[i] + h01 * y[i + 1] + h11 * h[i] * m[i + 1]
    return f


def const(v):
    return lambda q: np.full(np.shape(q), float(v)) if np.ndim(q) else float(v)


def _fn(v):
    if callable(v):
        return v
    if isinstance(v, (int, float)):
        return const(v)
    return pchip(v)


def fill(levels, step):
    out = []
    lv = sorted(set(round(float(v), 5) for v in levels))
    for a, b in zip(lv[:-1], lv[1:]):
        k = max(1, int(math.ceil((b - a) / step - 1e-9)))
        out.extend(a + (b - a) * i / k for i in range(k))
    out.append(lv[-1])
    return np.array(out)


# ================================================================ fuselage

class Fuselage:
    """A lofted body. spec (metres):
      y0, y1          nose and tail (y0 < y1)
      w               [(y, half width)] at the widest line
      zt, zb          [(y, z)] top and bottom centre lines
      zc              [(y, z)] height of the widest line (default halfway)
      nt, nb          superellipse exponents of the upper and lower halves (2 = ellipse), number or [(y, n)]
      x0              the centre line's x (nacelles)
      k               rows per half section (with the poles)
      step            station spacing; breaks: extra stations
      rows            extra fractions f (-1 keel .. +1 crown) that must be rows (livery edges, window line)
      slot            fn(y, f, side) -> slot name of a face (side +1 right, -1 left)
    """

    def __init__(self, spec):
        self.s = spec
        self.y0, self.y1 = spec["y0"], spec["y1"]
        self.w = _fn(spec["w"])
        self.zt = _fn(spec["zt"])
        self.zb = _fn(spec["zb"])
        self.zc = _fn(spec["zc"]) if "zc" in spec else (lambda y: 0.5 * (self.zt(y) + self.zb(y)))
        self.nt = _fn(spec.get("nt", 2.0))
        self.nb = _fn(spec.get("nb", 2.0))
        self.x0 = spec.get("x0", 0.0)

    def fractions(self):
        k = self.s.get("k", 17)
        base = np.sin(np.linspace(-math.pi / 2, math.pi / 2, k))
        req = sorted(set(round(float(f), 5) for f in self.s.get("rows", [])))
        keep = [f for f in base if all(abs(f - r) > 0.035 for r in req)]
        F = np.array(sorted(set(keep) | set(req) | {-1.0, 1.0}))
        return F

    def section(self, y, F):
        """(x, z) of the right half at fractions F (keel to crown), x >= 0 relative to the centre line."""
        w = float(self.w(y))
        zc = float(self.zc(y))
        ht, hb = float(self.zt(y)) - zc, zc - float(self.zb(y))
        nt, nb = float(self.nt(y)), float(self.nb(y))
        n = np.where(F >= 0, nt, nb)
        h = np.where(F >= 0, ht, hb)
        x = w * np.clip(1.0 - np.abs(F) ** n, 0.0, 1.0) ** (1.0 / n)
        z = zc + F * h
        return x, z

    def stations(self):
        step = self.s.get("step", 0.3)
        ys = list(np.linspace(self.y0, self.y1, int(math.ceil((self.y1 - self.y0) / step)) + 1))
        # finer near the ends, where the section changes fast
        ln = self.y1 - self.y0
        for a in (0.003, 0.01, 0.02, 0.035, 0.05, 0.075):
            ys += [self.y0 + a * ln * 0.9, self.y1 - a * ln * 0.9]
        ys += list(self.s.get("breaks", []))
        ys = sorted(set(round(float(y), 4) for y in ys if self.y0 < y < self.y1))
        out = [ys[0]]
        for y in ys[1:]:
            if y - out[-1] > 0.01:
                out.append(y)
        return np.array(out)

    def build(self, name="fuselage", part="fuselage", slot_default="m_air_paint", cap_nose=True, cap_tail=True):
        F = self.fractions()
        K = len(F)
        Y = self.stations()
        M = 2 * (K - 1)
        verts, ring_u = [], []
        for y in Y:
            x, z = self.section(y, F)
            xs = np.concatenate([x, -x[-2:0:-1]])
            zs = np.concatenate([z, z[-2:0:-1]])
            for xi, zi in zip(xs, zs):
                verts.append((self.x0 + xi, y, zi))
            seg = np.hypot(np.diff(np.append(xs, xs[0])), np.diff(np.append(zs, zs[0])))
            ring_u.append(np.concatenate([[0.0], np.cumsum(seg)]))
        faces, uvs, fslots = [], [], []
        slot_fn = self.s.get("slot")
        fr = np.concatenate([F, F[-2:0:-1]])

        def jf(j):
            return fr[j % M]
        for i in range(len(Y) - 1):
            a, b = i * M, (i + 1) * M
            for j in range(M):
                j2 = (j + 1) % M
                faces.append((a + j, b + j, b + j2, a + j2))
                u0, u1 = ring_u[i][j], ring_u[i][j + 1]
                w0, w1 = ring_u[i + 1][j], ring_u[i + 1][j + 1]
                uvs += [(u0, Y[i]), (w0, Y[i + 1]), (w1, Y[i + 1]), (u1, Y[i])]
                side = 1 if j < K - 1 else -1
                fm = 0.5 * (jf(j) + jf(j + 1))
                fslots.append(slot_fn(0.5 * (Y[i] + Y[i + 1]), fm, side) if slot_fn else slot_default)
        nv = len(verts)
        for end, cap in ((0, cap_nose), (len(Y) - 1, cap_tail)):
            if not cap:
                continue
            y = Y[end]
            yt = self.y0 if end == 0 else self.y1
            verts.append((self.x0, yt, float(self.zc(y))))
            pole = len(verts) - 1
            base = end * M
            for j in range(M):
                j2 = (j + 1) % M
                if end == 0:
                    faces.append((pole, base + j, base + j2))
                else:
                    faces.append((pole, base + j2, base + j))
                uvs += [(ring_u[end][j], yt), (ring_u[end][j], y), (ring_u[end][j + 1], y)]
                fslots.append(slot_fn(yt, 0.5 * (jf(j) + jf(j + 1)), 1 if j < K - 1 else -1) if slot_fn else slot_default)
        ob = mesh_uv(name, verts, faces, uvs, fslots, part)
        rs.recalc(ob)
        rs.sharp(ob, 40.0)
        self.F, self.Y = F, Y
        return ob

    # ---- surface queries (x relative to the world; side = sign of x - x0)
    def side_x(self, y, z, side=1):
        w = float(self.w(y))
        zc = float(self.zc(y))
        if z >= zc:
            f, n = (z - zc) / max(float(self.zt(y)) - zc, 1e-6), float(self.nt(y))
        else:
            f, n = (zc - z) / max(zc - float(self.zb(y)), 1e-6), float(self.nb(y))
        f = min(abs(f), 1.0)
        return self.x0 + side * w * (1.0 - f ** n) ** (1.0 / n)

    def top_z(self, y, x, top=True):
        w = max(float(self.w(y)), 1e-6)
        zc = float(self.zc(y))
        q = min(abs((x - self.x0) / w), 1.0)
        if top:
            n = float(self.nt(y))
            return zc + (float(self.zt(y)) - zc) * (1.0 - q ** n) ** (1.0 / n)
        n = float(self.nb(y))
        return zc - (zc - float(self.zb(y))) * (1.0 - q ** n) ** (1.0 / n)

    def implicit(self, p):
        x, y, z = p[0] - self.x0, p[1], p[2]
        w = max(float(self.w(y)), 1e-6)
        zc = float(self.zc(y))
        if z >= zc:
            h, n = max(float(self.zt(y)) - zc, 1e-6), float(self.nt(y))
        else:
            h, n = max(zc - float(self.zb(y)), 1e-6), float(self.nb(y))
        return (abs(x) / w) ** n + (abs(z - zc) / h) ** n - 1.0

    def normal(self, p, e=2e-3):
        g = Vector((0, 0, 0))
        for k in range(3):
            a, b = list(p), list(p)
            a[k] += e
            b[k] -= e
            g[k] = (self.implicit(a) - self.implicit(b)) / (2 * e)
        if g.length < 1e-9:
            return Vector((0, 0, 1))
        return g.normalized()

    def on_side(self, y, z, side=1, off=0.0):
        p = Vector((self.side_x(y, z, side), y, z))
        return p + self.normal(p) * off

    def on_top(self, y, x, off=0.0, top=True):
        p = Vector((x, y, self.top_z(y, x, top)))
        return p + self.normal(p) * off


def mesh_uv(name, verts, faces, uvs, fslots, part=None, smooth=True):
    """A mesh from arrays with per-corner UVs and a slot per face."""
    names = []
    for s in fslots:
        if s not in names:
            names.append(s)
    for s in names:
        rs.material(s)
    ob = shapes.from_arrays(name, verts, faces, uvs, names[0], part or name, smooth)
    for s in names[1:]:
        ob.data.materials.append(rs.material(s))
    ob.data.polygons.foreach_set("material_index", [names.index(s) for s in fslots])
    ob.data.update()
    return ob


# ================================================================ patches on surfaces (windows, doors, panels)

def rrect(a0, a1, b0, b1, r, n=4):
    """A rounded rectangle's outline in (a, b), counter-clockwise."""
    r = min(r, 0.5 * (a1 - a0), 0.5 * (b1 - b0))
    pts = []
    for (ca, cb, t0) in ((a1 - r, b0 + r, -90), (a1 - r, b1 - r, 0), (a0 + r, b1 - r, 90), (a0 + r, b0 + r, 180)):
        for i in range(n + 1):
            t = math.radians(t0 + 90 * i / n)
            pts.append((ca + r * math.cos(t), cb + r * math.sin(t)))
    return pts


def _densify(ol, step):
    out = []
    for i, p in enumerate(ol):
        q = ol[(i + 1) % len(ol)]
        n = max(1, int(math.ceil(math.hypot(q[0] - p[0], q[1] - p[1]) / step)))
        for k in range(n):
            out.append((p[0] + (q[0] - p[0]) * k / n, p[1] + (q[1] - p[1]) * k / n))
    return out


def patch(where, outlines, slot, name="patch", part=None, rings=(0.0, 0.2, 0.4, 0.6, 0.8, 1.0), step=0.05):
    """Caps on a surface: each outline (a, b) list maps to 3D by where(a, b) -> Vector. Concentric rings from the outline's
    centre and an outline densified to `step` follow the curvature (big flat triangles would dip under a curved skin)."""
    verts, faces, uvs, sl = [], [], [], []
    for ol in outlines:
        ol = _densify(ol, step)
        ca = sum(p[0] for p in ol) / len(ol)
        cb = sum(p[1] for p in ol) / len(ol)
        base = len(verts)
        verts.append(tuple(where(ca, cb)))
        n = len(ol)
        rr = [r for r in rings if r > 0]
        for r in rr:
            for (a, b) in ol:
                verts.append(tuple(where(ca + (a - ca) * r, cb + (b - cb) * r)))
        for j in range(n):
            j2 = (j + 1) % n
            faces.append((base, base + 1 + j, base + 1 + j2))
            uvs += [(ca, cb), ol[j], ol[j2]]
            sl.append(slot)
        for k in range(len(rr) - 1):
            o0, o1 = base + 1 + k * n, base + 1 + (k + 1) * n
            for j in range(n):
                j2 = (j + 1) % n
                faces.append((o0 + j, o1 + j, o1 + j2, o0 + j2))
                uvs += [ol[j], ol[j], ol[j2], ol[j2]]
                sl.append(slot)
    ob = mesh_uv(name, verts, faces, uvs, sl, part or name)
    # outward: compare with the direction away from the patch's centroid inside the body is unknown; use where's own normal
    return ob


def orient_out(ob, out_fn):
    """Flips faces whose normal points against out_fn(centre) -> Vector."""
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    flip = [f for f in bm.faces if f.normal.dot(out_fn(f.calc_center_median())) < 0]
    if flip:
        bmesh.ops.reverse_faces(bm, faces=flip)
    bm.to_mesh(me)
    bm.free()
    me.update()
    return ob


def side_windows(fus, ys, z0, z1, wdt, r, slot="glass_cabin", frame_slot="m_air_seam", off=0.012, frame=0.022, name="windows"):
    """Rows of windows on both sides of a fuselage at stations ys, from z0 to z1, each wdt wide: glass on a dark frame."""
    out = []
    # as few triangles as the skin's curvature allows: a fan where its chord stays above the skin, rings where it would dip
    R = max(min(float(fus.w(y)) for y in ys), 0.3)
    sag = (0.5 * max(wdt, z1 - z0) + frame) ** 2 / (2.0 * R)
    rings = (0.0, 1.0) if sag < off * 0.8 else ((0.0, 0.5, 1.0) if sag / 4.0 < off * 0.8 else (0.0, 0.33, 0.67, 1.0))
    step = max(0.04, min(0.12, (wdt + z1 - z0) / 10.0))
    for side in (1, -1):
        def where(a, b, o):
            return fus.on_side(a, b, side, o)
        gl = [rrect(y - wdt / 2, y + wdt / 2, z0, z1, r) for y in ys]
        fr = [rrect(y - wdt / 2 - frame, y + wdt / 2 + frame, z0 - frame, z1 + frame, r + frame) for y in ys]
        g = patch(lambda a, b: where(a, b, off), gl, slot, name=f"{name}_g", rings=rings, step=step)
        f = patch(lambda a, b: where(a, b, off * 0.5), fr, frame_slot, name=f"{name}_f", rings=rings, step=step)
        for o in (g, f):
            orient_out(o, lambda c, s=side: fus.normal(c))
            out.append(o)
    return out


def ribbon(points, normals, width, slot, off=0.002, name="ribbon", part=None):
    """A thin strip along points on a surface, lifted by off along the normals: seams, hinge lines, tapes, stripes."""
    P = [Vector(p) for p in points]
    N = [Vector(n).normalized() for n in normals]
    verts, faces, uvs, sl = [], [], [], []
    acc = 0.0
    for i, p in enumerate(P):
        t = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
        b = t.cross(N[i]).normalized() * (width / 2)
        q = p + N[i] * off
        verts += [tuple(q - b), tuple(q + b)]
        if i:
            acc += (P[i] - P[i - 1]).length
    acc2 = 0.0
    for i in range(len(P) - 1):
        a = 2 * i
        faces.append((a, a + 2, a + 3, a + 1))
        l = (P[i + 1] - P[i]).length
        uvs += [(0, acc2), (0, acc2 + l), (width, acc2 + l), (width, acc2)]
        acc2 += l
        sl.append(slot)
    ob = mesh_uv(name, verts, faces, uvs, sl, part or name, smooth=True)
    orient_out(ob, lambda c: N[0] if len(N) == 1 else min(N, key=lambda n: 0) * 0 + _nearest_normal(P, N, c))
    return ob


def _nearest_normal(P, N, c):
    d = [(p - c).length for p in P]
    return N[int(np.argmin(d))]


def fus_line(fus, pts_yz, side, width=0.012, slot="m_air_seam", off=0.0055, name="seam"):
    """A seam on the fuselage side through [(y, z)]."""
    P = [fus.on_side(y, z, side) for y, z in pts_yz]
    N = [fus.normal(p) for p in P]
    return ribbon(P, N, width, slot, off, name)


def door_outline(fus, y0, y1, z0, z1, r=0.12, side=1, width=0.012, name="door"):
    pts = rrect(y0, y1, z0, z1, r, n=4)
    pts.append(pts[0])
    return fus_line(fus, pts, side, width, name=name)


# ================================================================ lifting surfaces

def naca(n=18, t=0.12, camber=0.0, pc=0.4, te=0.004):
    """Upper TE -> LE -> lower TE, as (x chord fraction, z / chord). Cosine spacing, blunt trailing edge."""
    beta = np.linspace(0.0, math.pi, n)
    x = 0.5 * (1 - np.cos(beta))
    yt = 5 * t * (0.2969 * np.sqrt(x) - 0.1260 * x - 0.3516 * x ** 2 + 0.2843 * x ** 3 - 0.1036 * x ** 4) + te * x
    if camber > 0:
        yc = np.where(x < pc, camber / pc ** 2 * (2 * pc * x - x ** 2), camber / (1 - pc) ** 2 * (1 - 2 * pc + 2 * pc * x - x ** 2))
    else:
        yc = np.zeros_like(x)
    up = list(zip(x[::-1], (yc + yt)[::-1]))
    lo = list(zip(x[1:], (yc - yt)[1:]))
    return up + lo, x, yc, yt


class Wing:
    """A lifting surface through stations [{s, le, c, z, t, twist, camber, dx}], s along `span` from the root.
    span: "x" (wings, tailplanes; also mirrored to -x), "z" (fins, pylons), or "-z" (ventral). le: leading edge's y.
    z: height (span x) or x offset (span z) of the chord line at the leading edge. twist (deg, + nose up)."""

    def __init__(self, stations, span="x", n=16, x0=0.0, tip=True, root_cap=True, span_step=None, sag=None):
        """span_step: extra stations at most this far apart (for sag or vertex colour). sag: (depth in chords, rib pitch m,
        first rib s) to let doped fabric sink between the ribs on both faces (the trailing edge scallops with it)."""
        self.st = sorted(stations, key=lambda d: d["s"])
        self.span_step = span_step
        self.sag = sag
        self.span = span
        self.n = n
        self.x0 = x0
        self.tip = tip
        self.root_cap = root_cap

    def at(self, s):
        st = self.st
        s = min(max(s, st[0]["s"]), st[-1]["s"])
        for a, b in zip(st[:-1], st[1:]):
            if a["s"] <= s <= b["s"]:
                t = (s - a["s"]) / max(b["s"] - a["s"], 1e-9)
                return {k: a.get(k, 0.0) + (b.get(k, 0.0) - a.get(k, 0.0)) * t for k in ("le", "c", "z", "t", "twist", "camber", "dx")}
        return dict(st[-1])

    def map(self, s, xc, zc, d):
        """3D point of chord fraction xc and thickness zc (in chords) at span s with station data d."""
        c = d["c"]
        tw = math.radians(d.get("twist", 0.0))
        qx = (xc - 0.25) * c
        qz = zc * c
        cx = 0.25 * c + qx * math.cos(tw) + qz * math.sin(tw)
        cz = -qx * math.sin(tw) + qz * math.cos(tw)
        y = d["le"] + cx
        h = d.get("z", 0.0) + cz
        if self.span == "x":
            return Vector((self.x0 + s, y, h))
        if self.span == "z":
            return Vector((self.x0 + h, y, s))
        return Vector((self.x0 + h, y, -s))

    def stations_full(self):
        st = [dict(d) for d in self.st]
        if self.span_step:
            dense = []
            for a, b in zip(st[:-1], st[1:]):
                k = max(1, int(math.ceil((b["s"] - a["s"]) / self.span_step)))
                for i in range(k):
                    d = self.at(a["s"] + (b["s"] - a["s"]) * i / k)
                    d["s"] = a["s"] + (b["s"] - a["s"]) * i / k
                    dense.append(d)
            dense.append(dict(st[-1]))
            st = dense
        if self.tip:
            last = st[-1]
            c = last["c"]
            for frac, tk, ck in ((0.012, 0.75, 0.985), (0.028, 0.45, 0.95), (0.042, 0.18, 0.88)):
                d = dict(last)
                d["s"] = last["s"] + frac * c * (1.0 if self.span != "z" else 1.0)
                d["t"] = last.get("t", 0.12) * tk
                d["c"] = c * ck
                d["le"] = last["le"] + c * (1 - ck) * 0.55
                st.append(d)
        return st

    def build(self, slot="m_air_paint", name="wing", part="wing", slot_fn=None, mirror=None):
        """slot_fn(s, xc, upper) -> slot. mirror: True to add the -x copy (default: span x)."""
        st = self.stations_full()
        rings, prof = [], []
        for d in st:
            pts, _, _, _ = naca(self.n, d.get("t", 0.12), d.get("camber", 0.0))
            if self.sag:
                depth, pitch, s0 = self.sag
                u = ((d["s"] - s0) / pitch) % 1.0
                sg = depth * math.sin(math.pi * u) ** 1.5
                yc_mid = []
                pts2 = []
                for (x, z) in pts:
                    if 0.06 < x < 0.995:            # the spar and leading edge hold their shape; the fabric between ribs gives
                        w = math.sin(math.pi * min(1.0, (x - 0.06) / 0.9)) ** 0.7
                        mid = 0.5 * 0.045 * 4 * x * (1 - x) if d.get("camber", 0.0) else 0.0
                        z = z - sg * w * (1 if z > mid else -1)
                    pts2.append((x, z))
                pts = pts2
            rings.append([self.map(d["s"], x, z, d) for x, z in pts])
            prof.append(pts)
        M = len(rings[0])
        verts = [tuple(p) for r in rings for p in r]
        faces, uvs, sl = [], [], []
        arc = []
        for r in rings:
            a = [0.0]
            for i in range(M - 1):
                a.append(a[-1] + (r[i + 1] - r[i]).length)
            a.append(a[-1] + (r[0] - r[-1]).length)
            arc.append(a)
        for i in range(len(rings) - 1):
            for j in range(M):
                j2 = (j + 1) % M
                faces.append((i * M + j, i * M + j2, (i + 1) * M + j2, (i + 1) * M + j))
                s0, s1 = st[i]["s"], st[i + 1]["s"]
                uvs += [(arc[i][j], s0), (arc[i][j + 1], s0), (arc[i + 1][j + 1], s1), (arc[i + 1][j], s1)]
                xc = 0.5 * (prof[i][j][0] + prof[i][j2][0])
                upper = j < M // 2
                sl.append(slot_fn(0.5 * (s0 + s1), xc, upper) if slot_fn else slot)
        caps = [0, len(rings) - 1] if self.root_cap else [len(rings) - 1]
        for k in caps:
            base = k * M
            faces.append(tuple(base + j for j in range(M)))
            uvs += [(prof[k][j][0] * st[k]["c"], prof[k][j][1] * st[k]["c"]) for j in range(M)]
            sl.append(slot_fn(st[k]["s"], 0.5, True) if slot_fn else slot)
        ob = mesh_uv(name, verts, faces, uvs, sl, part)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4], quad_method="BEAUTY", ngon_method="EAR_CLIP")
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(ob.data)
        bm.free()
        rs.sharp(ob, 38.0)
        out = [ob]
        if mirror if mirror is not None else self.span == "x":
            out.append(rs.mirror_x(ob, name + "_l", part))
        return out

    def surface(self, s, xc, upper=True):
        d = self.at(s)
        _, x, yc, yt = naca(201, d.get("t", 0.12), d.get("camber", 0.0))
        zc = np.interp(xc, x, yc + yt if upper else yc - yt)
        p = self.map(s, xc, zc, d)
        e = 0.004
        zc2 = np.interp(min(xc + e, 1.0), x, yc + yt if upper else yc - yt)
        p2 = self.map(s, min(xc + e, 1.0), zc2, d)
        p3 = self.map(s + 0.01, xc, zc, self.at(s + 0.01))
        n = (p2 - p).cross(p3 - p)
        if n.length < 1e-9:
            n = Vector((0, 0, 1))
        n.normalize()
        out = (0, 0, 1) if self.span == "x" else (1, 0, 0)
        ref = Vector(out) * (1 if upper else -1)
        if n.dot(ref) < 0:
            n = -n
        return p, n

    def line_chord(self, s0, s1, xc, upper=True, width=0.014, slot="m_air_seam", off=0.0045, n=12, name="hinge", mirror=None):
        P, N = [], []
        for k in range(n + 1):
            p, nn = self.surface(s0 + (s1 - s0) * k / n, xc, upper)
            P.append(p)
            N.append(nn)
        ob = ribbon(P, N, width, slot, off, name)
        out = [ob]
        if mirror if mirror is not None else self.span == "x":
            out.append(rs.mirror_x(ob, name + "_l"))
        return out

    def line_span(self, s, x0c, x1c, upper=True, width=0.014, slot="m_air_seam", off=0.0045, n=10, name="rib", mirror=None):
        P, N = [], []
        for k in range(n + 1):
            p, nn = self.surface(s, x0c + (x1c - x0c) * k / n, upper)
            P.append(p)
            N.append(nn)
        ob = ribbon(P, N, width, slot, off, name)
        out = [ob]
        if mirror if mirror is not None else self.span == "x":
            out.append(rs.mirror_x(ob, name + "_l"))
        return out

    def control_surface(self, s0, s1, xc, width=0.016, slot="m_air_seam", name="cs", mirror=None):
        """Hinge line on both faces and the two end gaps of an aileron, flap, elevator or rudder."""
        out = []
        for up in (True, False):
            out += self.line_chord(s0, s1, xc, up, width, slot, name=f"{name}_h{int(up)}", mirror=mirror)
            for s in (s0, s1):
                out += self.line_span(s, xc, 0.995, up, width, slot, n=4, name=f"{name}_e{int(up)}", mirror=mirror)
        return out

    def tip_point(self):
        d = self.stations_full()[-1]
        return self.map(d["s"], 0.35, 0.0, d)


# ================================================================ propellers and rotors

def blade_sections(R, r0, chord, twist_tip, pitch_75, n_sec=9, t_root=0.6, t_tip=0.06, sweep=0.0, nf=12):
    secs = []
    for k in range(n_sec):
        u = k / (n_sec - 1)
        r = r0 + (R - r0) * (u ** 0.85)
        x = r / R
        c = chord(x)
        t = t_root + (t_tip - t_root) * min(1.0, (r - r0) / (0.45 * (R - r0)))
        beta = math.degrees(math.atan2(pitch_75 * 0.75, x)) * 0.0 + (pitch_75 + (twist_tip) * (x - 0.75) / 0.25)
        secs.append((r, c, t, beta, sweep * x ** 2))
    return secs


def propeller(R, blades, chord_max, pid, slot="m_air_prop", tip_slot="m_air_prop_tip", hub_r=0.12, spinner=None, root=0.16,
              pitch=24.0, twist=-14.0, t_root=0.55, scimitar=0.0, nf=12, spinner_slot="m_air_spinner", tip_band=0.07, cuff=False):
    """A propeller at the origin, axis -Y (thrust), blades in the XZ plane. chord_max at 0.65 R."""
    objs = []

    def chord(x):
        return chord_max * (0.55 + 0.45 * math.sin(math.pi * min(1.0, max(0.0, (x - 0.08) / 1.0)) ** 0.9)) * (1.0 - 0.55 * max(0.0, (x - 0.86) / 0.14) ** 2)
    secs = blade_sections(R, root, chord, twist, pitch, n_sec=10, t_root=t_root, sweep=scimitar)
    for b in range(blades):
        ang = 2 * math.pi * b / blades
        rings, slots_r = [], []
        for (r, c, t, beta, sw) in secs:
            pts, _, _, _ = naca(nf, t, 0.03 if t < 0.3 else 0.0, te=0.01)
            bb = math.radians(beta)
            ring = []
            for (xc, zc) in pts:
                a = (xc - 0.35) * c
                q = zc * c
                # chord along the rotation direction (+X at the blade's azimuth 0), turned by beta toward -Y
                tx = a * math.cos(bb) - q * math.sin(bb) + sw
                ty = -a * math.sin(bb) - q * math.cos(bb)
                ring.append(Vector((tx, ty, r)))
            rings.append(ring)
            slots_r.append(tip_slot if r > R * (1 - tip_band) else slot)
        M = len(rings[0])
        verts = [tuple(Matrix.Rotation(ang, 3, "Y") @ p) for ring in rings for p in ring]
        faces, uvs, sl = [], [], []
        for i in range(len(rings) - 1):
            for j in range(M):
                j2 = (j + 1) % M
                faces.append((i * M + j, i * M + j2, (i + 1) * M + j2, (i + 1) * M + j))
                uvs += [(j * 0.02, secs[i][0]), (j2 * 0.02, secs[i][0]), (j2 * 0.02, secs[i + 1][0]), (j * 0.02, secs[i + 1][0])]
                sl.append(slots_r[i + 1])
        last = (len(rings) - 1) * M
        faces.append(tuple(last + j for j in range(M)))
        uvs += [(0, 0)] * M
        sl.append(tip_slot)
        faces.append(tuple(range(M))[::-1])
        uvs += [(0, 0)] * M
        sl.append(slot)
        ob = mesh_uv(f"{pid}_blade{b}", verts, faces, uvs, sl, "blades")
        rs.recalc(ob)
        rs.sharp(ob, 50.0)
        objs.append(ob)
    sp = spinner or (hub_r * 1.25, hub_r * 3.2)
    srad, slen = sp
    prof = [(0.0, -slen * 0.75)]
    for k in range(1, 9):
        a = k / 8
        prof.append((srad * math.sin(a * math.pi / 2) ** 0.8, -slen * 0.75 + slen * 0.75 * (1 - math.cos(a * math.pi / 2))))
    prof += [(srad, slen * 0.25), (srad * 0.92, slen * 0.25 + 0.01), (0.0, slen * 0.25 + 0.01)]
    objs.append(rs.revolve(prof, axis="Y", seg=28, slot=spinner_slot, name=f"{pid}_spinner", part="hub", angle=40))
    return rs.join(objs, pid, "propeller")


def rotor_disc(R, r_in, pid, slot="m_rotor_disc", seg=48):
    verts, faces, uvs, sl = [], [], [], []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        verts.append((R * math.cos(a), 0.0, R * math.sin(a)))
        verts.append((r_in * math.cos(a), 0.0, r_in * math.sin(a)))
    for i in range(seg):
        i2 = (i + 1) % seg
        faces.append((2 * i, 2 * i2, 2 * i2 + 1, 2 * i + 1))
        uvs += [(0, 0), (1, 0), (1, 1), (0, 1)]
        sl.append(slot)
    ob = mesh_uv(pid, verts, faces, uvs, sl, "disc", smooth=False)
    return ob


# ================================================================ engines

def radial_engine(c, cyl, R_case, R_head, name="radial", slot="m_air_engine", fins=7, rows=1, cyl_r=0.075, phase=0.0, dy_row=0.16):
    """An exposed radial at centre c (thrust -Y): crankcase, finned cylinders with heads and pushrods."""
    objs = []
    cx, cy, cz = c
    objs.append(rs.revolve([(0.0, -0.14), (R_case * 0.6, -0.14), (R_case, -0.05), (R_case, 0.12), (R_case * 0.8, 0.2), (0.0, 0.2)],
                           axis="Y", at=c, seg=24, slot=slot, name=f"{name}_case", part="engine"))
    for row in range(rows):
        for k in range(cyl):
            a = 2 * math.pi * (k + 0.5 * row) / cyl + phase
            L = R_head - R_case
            prof = [(0.0, 0.0), (cyl_r * 0.95, 0.0)]
            for f in range(fins):
                t0 = 0.06 + (L * 0.55) * f / fins
                prof += [(cyl_r * 0.95, t0), (cyl_r * 1.35, t0 + 0.004), (cyl_r * 1.35, t0 + 0.012), (cyl_r * 0.95, t0 + 0.016)]
            prof += [(cyl_r * 1.1, L * 0.62), (cyl_r * 1.3, L * 0.7), (cyl_r * 1.3, L * 0.9), (cyl_r * 0.9, L), (0.0, L)]
            ob = rs.revolve(prof, axis="Z", seg=12, slot=slot, name=f"{name}_cyl", part="engine", angle=50)
            M = Matrix.Translation((cx, cy + row * dy_row, cz)) @ Matrix.Rotation(-a, 4, "Y") @ Matrix.Translation((0, 0, R_case * 0.85))
            rs.xf(ob, M)
            objs.append(ob)
            # pushrod tubes from the case to the head
            p0 = Matrix.Translation((cx, cy + row * dy_row - 0.06, cz)) @ Matrix.Rotation(-a + 0.12, 4, "Y") @ Vector((0, 0, R_case * 0.9))
            p1 = Matrix.Translation((cx, cy + row * dy_row - 0.03, cz)) @ Matrix.Rotation(-a + 0.12, 4, "Y") @ Vector((0, 0, R_head * 0.93))
            objs.append(rs.tube([tuple(p0), tuple(p1)], 0.011, slot="nosnow_steel", n=6, name=f"{name}_rod", part="engine"))
    return objs


def cowl_ring(c, R, L, lip=0.03, slot="m_air_alu_dull", inner_slot="nosnow_air_intake", name="cowl", r_in=None, t=0.02):
    """A NACA cowling ring (thrust -Y) from y = c.y - L/2 to c.y + L/2, open front and back."""
    cx, cy, cz = c
    r_in = r_in or R * 0.72
    y0 = -L / 2
    prof = [(R - t, y0 + L), (R - t - 0.01, y0 + lip * 2)]
    for k in range(7):
        a = math.pi * k / 6
        prof.append((R - lip - t - lip * math.cos(a) * 0.0 - (lip * (1 - math.sin(a)) * 0.6) - 0.004, y0 + lip - lip * math.sin(a)))
    prof = [(R - t, y0 + L), (R - t - 0.012, y0 + lip * 2.2), (R - t - lip * 0.8, y0 + lip * 0.4), (R - lip * 1.1, y0), (R - lip * 0.35, y0 + lip * 0.15),
            (R - lip * 0.05, y0 + lip * 0.7)]
    for k in range(1, 7):
        u = k / 6
        prof.append((R + 0.02 * math.sin(u * math.pi) * 1.0, y0 + lip + (L - lip) * u))
    ob = rs.revolve(prof, axis="Y", at=c, seg=40, slot=slot, name=name, part="cowl", angle=45)
    rs.paint(ob, inner_slot, lambda C, N: np.hypot(C[:, 0] - cx, C[:, 2] - cz) < R - t * 0.6)
    return ob


def turbofan(c, R, L, name="fan", slot="m_air_paint", lip_slot="m_air_alu", core_r=None, fan_blades=22, exhaust=0.35, core_slot="m_air_alu_dull"):
    """A pod: nacelle with a polished lip, a dark duct, the fan with its spinner, the core cowl and plug at the back."""
    cx, cy, cz = c
    objs = []
    y0 = -L / 2
    t = 0.06 * R
    Ri = R - t * 1.6
    prof = [(Ri, y0 + L * 0.82), (Ri * 0.985, y0 + 0.25 * L), (Ri, y0 + 0.06 * L), (Ri + 0.02 * R, y0 + 0.012 * L), (R * 0.93, y0), (R * 0.98, y0 + 0.006 * L),
            (R * 1.0, y0 + 0.04 * L)]
    for k in range(1, 9):
        u = k / 8
        prof.append((R * (1.0 + 0.05 * math.sin(u * math.pi * 0.8) - 0.12 * u ** 2.2), y0 + 0.04 * L + (0.78 * L) * u))
    prof += [(R * 0.86, y0 + 0.83 * L), (Ri, y0 + L * 0.82)]
    ob = rs.revolve(prof, axis="Y", at=c, seg=48, slot=slot, name=f"{name}_nac", part="nacelle", angle=40)
    rs.paint(ob, lip_slot, lambda C, N: (C[:, 1] - cy) < y0 + 0.07 * L)
    rs.paint(ob, "nosnow_air_intake", lambda C, N: (np.hypot(C[:, 0] - cx, C[:, 2] - cz) < Ri * 1.01 + 0.002) & ((C[:, 1] - cy) > y0 + 0.02 * L))
    objs.append(ob)
    # fan: blades as twisted plates between hub and duct
    fy = y0 + 0.16 * L
    hub = Ri * 0.32
    for b in range(fan_blades):
        a = 2 * math.pi * b / fan_blades
        P = []
        for k, rr in enumerate(np.linspace(hub * 0.95, Ri * 0.99, 5)):
            tw = math.radians(55 - 30 * k / 4)
            w = 0.16 * R * (0.8 + 0.4 * k / 4)
            P.append([(-w / 2 * math.cos(tw), -w / 2 * math.sin(tw), rr), (w / 2 * math.cos(tw), w / 2 * math.sin(tw), rr)])
        verts = []
        for row in P:
            for v in row:
                verts.append(tuple(Matrix.Translation((cx, cy + fy, cz)) @ Matrix.Rotation(a, 3, "Y").to_4x4() @ Vector(v)))
        faces = [(2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2) for i in range(len(P) - 1)]
        objs.append(rs.mesh(f"{name}_blade", verts, faces, "nosnow_air_fan", part="fan", smooth=False))
    objs.append(rs.revolve([(0.0, fy - hub * 1.3), (hub * 0.55, fy - hub * 0.9), (hub * 0.9, fy - hub * 0.3), (hub, fy + 0.02), (hub, fy + 0.2 * L), (0.0, fy + 0.2 * L)],
                           axis="Y", at=c, seg=24, slot="nosnow_air_intake", name=f"{name}_spin", part="fan"))
    # spinner swirl mark is skipped; the hub stays dark
    # core: behind the fan cowl, a smaller cowl and a plug
    cr = core_r or R * 0.55
    ce = y0 + 0.82 * L
    cp = [(0.0, ce - 0.1), (cr * 1.02, ce - 0.05), (cr, ce + 0.02), (cr * 0.92, ce + exhaust * L * 0.6), (cr * 0.72, ce + exhaust * L),
          (cr * 0.5, ce + exhaust * L + 0.01), (cr * 0.42, ce + exhaust * L * 1.05)]
    for k in range(1, 6):
        u = k / 5
        cp.append((cr * 0.42 * (1 - u) ** 0.8, ce + exhaust * L * 1.05 + cr * 1.4 * u))
    core = rs.revolve(cp, axis="Y", at=c, seg=32, slot=core_slot, name=f"{name}_core", part="core", angle=40)
    rs.paint(core, "m_air_metal_hot", lambda C, N: (C[:, 1] - cy) > ce + exhaust * L * 0.9)
    objs.append(core)
    return objs


# ================================================================ landing gear

def wheel(c, r, w, name="wheel", hub_slot="nosnow_air_wheel", tyre_slot="nosnow_tyre", seg=28, spokes=False):
    """A tyre and hub on an axle along X through c."""
    cx, cy, cz = c
    k = r * 0.35
    prof = [(r * 0.42, -w / 2), (r - k * 0.45, -w / 2), (r - k * 0.12, -w / 2 + w * 0.12), (r, -w / 2 + w * 0.32), (r, w / 2 - w * 0.32),
            (r - k * 0.12, w / 2 - w * 0.12), (r - k * 0.45, w / 2), (r * 0.42, w / 2), (r * 0.42, w * 0.28), (r * 0.42, -w * 0.28)]
    prof = [(r * 0.55, -w / 2 + 0.002), (r - k * 0.45, -w / 2), (r - k * 0.12, -w / 2 + w * 0.12), (r, -w / 2 + w * 0.32), (r, w / 2 - w * 0.32),
            (r - k * 0.12, w / 2 - w * 0.12), (r - k * 0.45, w / 2), (r * 0.55, w / 2 - 0.002), (r * 0.55, -w / 2 + 0.002)]
    t = rs.revolve(prof, axis="X", at=c, seg=seg, slot=tyre_slot, name=f"{name}_tyre", part="wheels", angle=40)
    hub = rs.revolve([(0.0, -w / 2 + 0.03), (r * 0.25, -w / 2 + 0.03), (r * 0.56, -w / 2 + 0.01), (r * 0.56, w / 2 - 0.01), (r * 0.25, w / 2 - 0.03), (0.0, w / 2 - 0.03)],
                     axis="X", at=c, seg=20, slot=hub_slot, name=f"{name}_hub", part="wheels", angle=40)
    return [t, hub]


def gear_leg(top, ground_z, wheels_x, r, w, name="gear", slot="nosnow_air_gear", oleo_r=0.07, axle_y=0.0, rake=0.0, links=True, bogie=None, drag_brace=True,
             door=None, door_slot="m_air_paint"):
    """A main or nose leg from the trunnion `top` (x, y, z) down to wheels whose bottoms touch ground_z.
    wheels_x: x offsets of the wheels from the leg (two for a twin). bogie: (axle_ys) for a bogie beam."""
    tx, ty, tz = top
    objs = []
    axle_z = ground_z + r
    if bogie:
        beam_z = axle_z + 0.02
        foot = (tx, ty + axle_y, beam_z + 0.12)
    else:
        foot = (tx, ty + axle_y, axle_z + 0.05)
    mid = (tx + 0.0, ty + axle_y * 0.5 + rake, (tz + foot[2]) / 2)
    objs.append(rs.tube([top, (tx, ty + rake * 0.5, mid[2] + 0.05)], oleo_r * 1.3, slot=slot, n=14, name=f"{name}_cyl", part="leg"))
    objs.append(rs.tube([(tx, ty + rake * 0.5, mid[2] + 0.12), foot], oleo_r, slot="nosnow_air_chrome", n=14, name=f"{name}_slide", part="leg"))
    if links:
        a = (tx, ty + rake * 0.5 + oleo_r * 1.6, mid[2] - 0.02)
        objs.append(rs.bar([(tx, ty + rake * 0.5 + oleo_r * 1.2, mid[2] + 0.12), a, (tx, foot[1] + oleo_r * 1.2, foot[2] + 0.04)], 0.025, 0.05, slot=slot, name=f"{name}_link", part="leg",
                           up=(1, 0, 0)))
    if drag_brace:
        objs.append(rs.tube([(tx, ty + 0.9 * (tz - axle_z) * 0.6, tz + 0.05), (tx, ty + rake * 0.5, mid[2] + 0.25)], oleo_r * 0.45, slot=slot, n=10, name=f"{name}_brace", part="leg"))
    if door:                     # the leg door, hung on the outboard side of the oleo: (side, width)
        side, dw = door
        x0 = tx + side * (oleo_r * 1.3 + 0.06)
        z0 = axle_z + r * 1.05 + (0.12 if bogie else 0.0)
        ob = rs.box(x0, x0 + side * 0.03, ty - dw / 2, ty + dw / 2, z0, tz - 0.05, door_slot, name=f"{name}_door", part="leg")
        objs.append(ob)
        for zz in (z0 + 0.15, tz - 0.25):
            objs.append(rs.tube([(tx + side * oleo_r, ty, zz), (x0, ty, zz)], 0.02, slot=slot, n=6, name=f"{name}_door_arm", part="leg"))
    ys = bogie or [axle_y]
    if bogie:
        objs.append(rs.bar([(tx, ty + min(ys) - 0.12, beam_z), (tx, ty + max(ys) + 0.12, beam_z)], 0.14, 0.16, slot=slot, name=f"{name}_beam", part="leg", up=(0, 0, 1)))
    for yy in ys:
        xs = [tx + d for d in wheels_x]
        objs.append(rs.tube([(min(xs) - w / 2 + 0.02, ty + yy, axle_z), (max(xs) + w / 2 - 0.02, ty + yy, axle_z)], 0.04, slot=slot, n=10, name=f"{name}_axle", part="leg"))
        for x in xs:
            objs += wheel((x, ty + yy, axle_z), r, w, name=f"{name}_w")
    return objs


# ================================================================ struts and bracing

def strut(p0, p1, chord, thick, slot="m_air_paint", name="strut", part="struts", n=10):
    """A streamlined strut between two points: a teardrop section with its chord along Y."""
    sec = []
    for k in range(n):
        a = 2 * math.pi * k / n
        x = math.cos(a)
        sec.append((thick / 2 * math.sin(a), chord * (0.5 * x if x > 0 else 0.5 * x * 0.6)))
    # sweep's section is (u, v) across the path; build directly instead
    P0, P1 = Vector(p0), Vector(p1)
    ax = (P1 - P0).normalized()
    side = ax.cross(Vector((0, 1, 0)))
    if side.length < 1e-6:
        side = Vector((1, 0, 0))
    side.normalize()
    fwd = side.cross(ax).normalized()
    if fwd.y > 0:
        fwd = -fwd
    verts = []
    for P in (P0, P1):
        for (sx, sy) in sec:
            verts.append(tuple(P + side * sx + fwd * (-sy)))
    faces = [(j, (j + 1) % n, n + (j + 1) % n, n + j) for j in range(n)]
    faces += [tuple(range(n))[::-1], tuple(range(n, 2 * n))]
    ob = rs.mesh(name, verts, faces, slot, part=part)
    rs.recalc(ob)
    rs.sharp(ob, 60)
    return ob


def wire(p0, p1, r=0.004, name="wire"):
    return rs.tube([p0, p1], r, slot="nosnow_steel", n=5, name=name, part="wires")


# ================================================================ lights

def nav_light(p, slot, r=0.06, name="nav"):
    ob = rs.revolve([(0.0, -r), (r * 0.8, -r * 0.6), (r, 0.0), (r * 0.8, r * 0.6), (0.0, r)], axis="Y", at=p, seg=10, slot=slot, name=name, part="lights")
    return ob


def beacon(p, r=0.07, up=True, name="beacon"):
    s = 1 if up else -1
    return rs.revolve([(0.0, 0.0), (r, 0.0), (r * 0.9, s * r * 0.8), (0.0, s * r * 1.1)] if up else [(0.0, -r * 1.1), (r * 0.9, -r * 0.8), (r, 0.0), (0.0, 0.0)],
                      axis="Z", at=p, seg=12, slot="emit_beacon", name=name, part="lights")


# ================================================================ assembling

def pitch_about(objs, pivot, deg):
    """Rotates meshes about X through pivot (positive = nose up, nose at -Y)."""
    M = Matrix.Translation(pivot) @ Matrix.Rotation(math.radians(-deg), 4, "X") @ Matrix.Translation(-Vector(pivot))
    for o in objs:
        rs.xf(o, M)
    return M


def at_origin(ob, pivot):
    """Moves a part so its pivot is at the origin (parts are modelled in place)."""
    rs.xf(ob, Matrix.Translation(-Vector(pivot)))
    return ob


# ================================================================ small things that sell it

SEAM_OFF = 0.0055     # seams, door gaps and hinge lines sit above the 4 mm paint bands (ac_livery)


def ring_seam(fus, y, f0=-0.98, f1=0.98, sides=(1, -1), width=0.008, slot="m_air_seam", n=22, name="ring_seam"):
    """A circumferential lap joint round the fuselage at y, between fractions f0 and f1."""
    out = []
    F = np.linspace(f0, f1, n)
    for side in sides:
        x, z = fus.section(y, F)
        P = [Vector((fus.x0 + side * xi, y, zi)) for xi, zi in zip(x, z)]
        N = [fus.normal(p) for p in P]
        out.append(ribbon(P, N, width, slot, SEAM_OFF, name))
    return out


def long_seam(fus, ya, yb, f, sides=(1, -1), width=0.008, slot="m_air_seam", n=40, name="long_seam"):
    """A lap joint along the fuselage at fraction f, from ya to yb."""
    out = []
    for side in sides:
        P, N = [], []
        for y in np.linspace(ya, yb, n):
            x, z = fus.section(y, np.array([f]))
            p = Vector((fus.x0 + side * float(x[0]), y, float(z[0])))
            P.append(p)
            N.append(fus.normal(p))
        out.append(ribbon(P, N, width, slot, SEAM_OFF, name))
    return out


def blade_antenna(p, h=0.28, c=0.22, up=True, slot="m_air_paint_dark", name="antenna"):
    """A swept blade antenna standing on a surface at p (on the top when up, under the belly otherwise)."""
    s = 1 if up else -1
    x, y, z = p
    w = Wing([{"s": 0.0, "le": y - c / 2, "c": c, "z": 0.0, "t": 0.12}, {"s": h, "le": y - c / 2 + h * 0.7, "c": c * 0.45, "z": 0.0, "t": 0.12}],
             span="z" if up else "-z", n=8, x0=x, tip=False)
    obs = w.build(slot=slot, name=name, part="antennas", mirror=False)
    for o in obs:
        rs.xf(o, Matrix.Translation((0, 0, z - 0.02 * s)))
    return obs


def canoe(p, length, r, slot="m_air_paint_grey", name="canoe"):
    """A flap-track fairing under a wing's trailing edge: a slim pod along Y from p (its front) aft."""
    x, y, z = p
    prof = [(0.0, 0.0)]
    for k in range(1, 9):
        u = k / 8
        prof.append((r * math.sin(math.pi * min(1.0, u * 1.6) / 2) * (1 - 0.75 * max(0.0, (u - 0.6) / 0.4) ** 1.5), length * u))
    prof.append((0.0, length))
    ob = rs.revolve(prof, axis="Y", at=(x, y, z), seg=12, slot=slot, name=name, part="fairings", angle=50)
    rs.xf(ob, Matrix.Translation((0, 0, 0)) @ Matrix.Diagonal((1, 1, 1, 1)))
    # flatten the top so it hugs the wing
    me = ob.data
    for v in me.vertices:
        if v.co.z > z:
            v.co.z = z + (v.co.z - z) * 0.35
        else:
            v.co.z = z + (v.co.z - z) * 1.3
    me.update()
    return ob


def pitot(p, side=1, name="pitot"):
    x, y, z = p
    return rs.tube([(x, y, z), (x + side * 0.08, y - 0.02, z), (x + side * 0.10, y - 0.16, z)], 0.008, slot="nosnow_air_chrome", n=6, name=name, part="probes")


# ================================================================ titles and registrations (abstract letter blocks, no real names)

GLYPHS = {   # block capitals from straight strokes, in a box 1 high: (width, [(x0, x1, y0, y1)])
    "H": (0.62, [(0, .19, 0, 1), (.43, .62, 0, 1), (.19, .43, .41, .59)]),
    "E": (0.56, [(0, .19, 0, 1), (.19, .56, .82, 1), (.19, .48, .41, .59), (.19, .56, 0, .18)]),
    "L": (0.52, [(0, .19, 0, 1), (.19, .52, 0, .18)]),
    "T": (0.6, [(0, .6, .82, 1), (.205, .395, 0, .82)]),
    "I": (0.19, [(0, .19, 0, 1)]),
    "F": (0.54, [(0, .19, 0, 1), (.19, .54, .82, 1), (.19, .46, .41, .59)]),
    "U": (0.62, [(0, .19, 0, 1), (.43, .62, 0, 1), (.19, .43, 0, .18)]),
    "P": (0.58, [(0, .19, 0, 1), (.19, .58, .82, 1), (.39, .58, .44, .82), (.19, .39, .41, .59)]),
    "C": (0.56, [(0, .19, 0, 1), (.19, .56, .82, 1), (.19, .56, 0, .18)]),
    "W": (0.78, [(0, .18, 0, 1), (.3, .48, 0, .72), (.6, .78, 0, 1), (.18, .6, 0, .17)]),
    "A": (0.62, [(0, .19, 0, .82), (.43, .62, 0, .82), (.08, .54, .82, 1), (.19, .43, .38, .55)]),
    "B": (0.6, [(0, .19, 0, 1), (.19, .46, .82, 1), (.19, .5, .41, .58), (.19, .5, 0, .18), (.42, .6, .58, .86), (.46, .6, .1, .45)]),
    "D": (0.62, [(0, .19, 0, 1), (.19, .44, .82, 1), (.19, .44, 0, .18), (.43, .62, .12, .88)]),
    "K": (0.6, [(0, .19, 0, 1), (.19, .41, .4, .6), (.41, .6, .6, 1), (.41, .6, 0, .4)]),
    "M": (0.78, [(0, .19, 0, 1), (.59, .78, 0, 1), (.19, .59, .82, 1), (.3, .48, .45, .82)]),
    "N": (0.66, [(0, .19, 0, 1), (.47, .66, 0, 1), (.19, .3, .62, .9), (.27, .39, .4, .68), (.36, .47, .14, .44)]),
    "O": (0.64, [(0, .19, .1, .9), (.45, .64, .1, .9), (.08, .56, .82, 1), (.08, .56, 0, .18)]),
    "R": (0.6, [(0, .19, 0, 1), (.19, .5, .82, 1), (.41, .6, .5, .86), (.19, .5, .41, .58), (.39, .58, 0, .44)]),
    "S": (0.58, [(.06, .58, .82, 1), (.06, .52, .41, .59), (0, .52, 0, .18), (0, .19, .5, .9), (.39, .58, .1, .5)]),
    "V": (0.62, [(0, .19, .3, 1), (.43, .62, .3, 1), (.12, .5, 0, .34)]),
    "Y": (0.62, [(0, .19, .5, 1), (.43, .62, .5, 1), (.05, .57, .4, .58), (.215, .405, 0, .5)]),
    "G": (0.62, [(0, .19, .1, .9), (.08, .6, .82, 1), (.08, .6, 0, .18), (.43, .62, .1, .5), (.33, .62, .4, .55)]),
    "-": (0.36, [(.04, .32, .41, .57)]),
    "0": (0.6, [(0, .19, 0, 1), (.41, .6, 0, 1), (.19, .41, .82, 1), (.19, .41, 0, .18)]),
    "1": (0.36, [(.17, .36, 0, 1), (0, .17, .7, .88)]),
    "2": (0.58, [(0, .58, .82, 1), (.39, .58, .5, .82), (0, .58, .41, .58), (0, .19, .18, .41), (0, .58, 0, .18)]),
    "3": (0.58, [(0, .58, .82, 1), (.12, .58, .41, .58), (0, .58, 0, .18), (.39, .58, 0, 1)]),
    "4": (0.6, [(0, .19, .41, 1), (0, .6, .41, .58), (.41, .6, 0, 1)]),
    "5": (0.58, [(0, .58, .82, 1), (0, .19, .5, .82), (0, .58, .41, .58), (.39, .58, .18, .41), (0, .58, 0, .18)]),
    "6": (0.58, [(0, .19, 0, 1), (.19, .58, .82, 1), (.19, .58, .41, .58), (.39, .58, 0, .41), (.19, .39, 0, .18)]),
    "7": (0.56, [(0, .56, .82, 1), (.37, .56, 0, .82)]),
    "8": (0.6, [(0, .19, 0, 1), (.41, .6, 0, 1), (.19, .41, .82, 1), (.19, .41, .41, .58), (.19, .41, 0, .18)]),
    "9": (0.58, [(.39, .58, 0, 1), (0, .39, .82, 1), (0, .19, .41, .82), (.19, .39, .41, .58), (0, .39, 0, .18)]),
}


def code(seed, n=4, prefix="W"):
    """A fictional registration such as W-HETL (the letters our glyphs can draw)."""
    rng = np.random.default_rng(seed)
    return prefix + "-" + "".join(rng.choice(list("ABCDEFGHKLMNPRSTUVY"), n))


# the companies of the eras (invented, place-like, after the game's own counties): one title per era
COMPANY = {"1925": "VALE AIR MAIL", "1930": "HOLLOWBROOK AIR", "1955": "MARLVALE AIRWAYS", "1975": "SKYVALE", "1995": "ALDERMERE", "2040": "FERNWAY"}


def word(seed, n=7):
    rng = np.random.default_rng(seed)
    return "".join(rng.choice(list("HELTFUPIC"), n))


def letter_rects(text, h, start=0.0, gap=0.16, space=0.45):
    """Stroke rectangles (r0, r1, b0, b1) of a text set in GLYPHS, h high, from reading position start. Returns (rects, length)."""
    out, r = [], start
    for ch in text:
        if ch == " ":
            r += space * h
            continue
        w, strokes = GLYPHS[ch]
        for (x0, x1, y0, y1) in strokes:
            out.append((r + x0 * h, r + x1 * h, y0 * h, y1 * h))
        r += (w + gap) * h
    return out, r - start


def fus_titles(fus, y0, y1, z0, h, slot="m_air_livery", seed=1, sides=(1, -1), off=0.005, name="titles", text=None):
    """Titles along a fuselage side within y0..y1, letters h high from z0, read the right way round from either side: on the
    left (-X) the text runs tail to nose, on the right nose to tail. Text: fictional, default a made-up word or code."""
    text = text or code(seed)
    obs = []
    rects, length = letter_rects(text, h)
    if length > y1 - y0:
        k = (y1 - y0) / length
        rects, length = letter_rects(text, h * k)
        h = h * k
    for side in sides:
        if side > 0:
            ymap = lambda r: y0 + r                       # noqa: E731
        else:
            ymap = lambda r: y1 - r                       # noqa: E731
        outl = []
        for (r0, r1, b0, b1) in rects:
            a0, a1 = sorted((ymap(r0), ymap(r1)))
            outl.append([(a0, z0 + b0), (a1, z0 + b0), (a1, z0 + b1), (a0, z0 + b1)])
        ob = patch(lambda a, b, s=side: fus.on_side(a, b, s, off), outl, slot, name=name, rings=(0.0, 0.5, 1.0), step=max(0.06, h * 0.12))
        orient_out(ob, lambda c: fus.normal(c))
        obs.append(ob)
    return obs


def wing_letters(wing, s0, s1, xc0, xc1, slot="m_paint_black", seed=3, off=0.0055, name="wing_letters", mirror=True, text=None):
    """A registration on the upper wing(s), letters spanning chord fractions xc0..xc1 with their tops toward the leading edge,
    read from behind the aircraft: on the right wing from tip to root, on the left from root to tip."""
    text = text or code(seed)
    hc = xc1 - xc0
    d = wing.at(0.5 * (s0 + s1))
    h_m = hc * d["c"]
    rects, length = letter_rects(text.replace("-", ""), 1.0, gap=0.2)
    k = min(1.0, (s1 - s0) / max(length * h_m, 1e-6))
    obs = []
    for side in ((1, -1) if mirror else (1,)):
        outl = []
        for (r0, r1, b0, b1) in rects:
            a0, a1 = r0 * h_m * k, r1 * h_m * k
            if side > 0:
                a0, a1 = s1 - a1, s1 - a0
            else:
                a0, a1 = s0 + a0, s0 + a1
            outl.append([(a0, 1.0 - b1 * k), (a1, 1.0 - b1 * k), (a1, 1.0 - b0 * k), (a0, 1.0 - b0 * k)])

        def where(a, b, side=side):
            p, n = wing.surface(a, xc0 + b * hc, True)
            p = p + n * off
            return Vector((p.x * side, p.y, p.z))
        ob = patch(where, outl, slot, name=name, rings=(0.0, 0.5, 1.0), step=0.1)
        orient_out(ob, lambda c: Vector((0, 0, 1)))
        obs.append(ob)
    return obs


# ================================================================ decals traced into geometry (GPT-image wordmarks and emblems)

def load_mask(path, cols=240, thr=0.5, crop=None, invert=False):
    """A decal image as a boolean mask, `cols` wide (rows by aspect), row 0 at the TOP. Ink is alpha where the image has it,
    else dark-on-light or light-on-dark by its mean (or `invert`). crop: (x0, y0, x1, y1) fractions of the image."""
    im = bpy.data.images.load(path, check_existing=True)
    w, h = im.size
    px = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(px)
    a = px.reshape(h, w, 4)[::-1]                 # top row first
    if crop:
        x0, y0, x1, y1 = crop
        a = a[int(y0 * h):int(y1 * h), int(x0 * w):int(x1 * w)]
        h, w = a.shape[:2]
    alpha = a[..., 3]
    if alpha.min() < 0.9:
        ink = alpha
    else:
        lum = a[..., :3] @ np.array([0.2126, 0.7152, 0.0722], np.float32)
        ink = (1.0 - lum) if (lum.mean() > 0.5) != invert else lum
    rows = max(1, int(round(cols * h / w)))
    ys = (np.arange(rows) + 0.5) / rows * h
    xs = (np.arange(cols) + 0.5) / cols * w
    m = ink[ys.astype(int)[:, None], xs.astype(int)[None, :]] > thr
    # trim empty margins
    rr = np.where(m.any(1))[0]
    cc = np.where(m.any(0))[0]
    if len(rr) == 0:
        return m
    return m[rr[0]:rr[-1] + 1, cc[0]:cc[-1] + 1]


def mask_rects(m, grow=0.12):
    """Rectangles (c0, c1, r0, r1) covering a mask: runs per row, merged down while identical; each grown by `grow` cells so
    neighbours overlap a hair (same slot, same colour: no seams between rows)."""
    return [(c0 - grow, c1 + grow, r0 - grow, r1 + grow) for (c0, c1, r0, r1) in _mask_rects(m)]


def _mask_rects(m):
    out = []
    open_ = {}
    for r in range(m.shape[0] + 1):
        runs = set()
        if r < m.shape[0]:
            row = m[r]
            c = 0
            n = len(row)
            while c < n:
                if row[c]:
                    c0 = c
                    while c < n and row[c]:
                        c += 1
                    runs.add((c0, c))
                else:
                    c += 1
        nxt = {}
        for run, r0 in open_.items():
            if run in runs:
                nxt[run] = r0
            else:
                out.append((run[0], run[1], r0, r))
        for run in runs:
            if run not in nxt:
                nxt[run] = r
        open_ = nxt
    return out


def fus_decal(fus, mask, y0, y1, z0, h, slot="m_air_livery", sides=(1, -1), off=0.005, name="decal"):
    """A traced decal along a fuselage side: the mask fits in y0..y1 (scaled to height h at most), bottom at z0, read the right
    way round from both sides."""
    rows, cols = mask.shape
    sc = min(h / rows, (y1 - y0) / cols)
    rects = mask_rects(mask)
    obs = []
    for side in sides:
        outl = []
        for (c0, c1, r0, r1) in rects:
            u0, u1 = c0 * sc, c1 * sc
            a0, a1 = (y0 + u0, y0 + u1) if side > 0 else (y1 - u1, y1 - u0)
            b0, b1 = z0 + (rows - r1) * sc, z0 + (rows - r0) * sc
            outl.append([(a0, b0), (a1, b0), (a1, b1), (a0, b1)])
        ob = patch(lambda a, b, s=side: fus.on_side(a, b, s, off), outl, slot, name=name, rings=(0.0, 1.0), step=max(0.08, h * 0.25))
        orient_out(ob, lambda c: fus.normal(c))
        _skin_normals(ob, lambda c: fus.normal(c))
        tag_decal(ob)
        obs.append(ob)
    return obs


def fin_decal(fin, mask, s0, s1, xc0, xc1, slot="m_air_paint", off=0.02, name="emblem"):
    """A traced emblem on both faces of a fin (span along Z): fits chord fractions xc0..xc1 and span s0..s1, centred."""
    rows, cols = mask.shape
    d = fin.at(0.5 * (s0 + s1))
    cw = (xc1 - xc0) * d["c"]
    sh = s1 - s0
    sc = min(cw / cols, sh / rows)
    w_m, h_m = cols * sc, rows * sc
    yc0 = xc0 + (cw - w_m) / 2 / d["c"]
    sb = s0 + (sh - h_m) / 2
    rects = mask_rects(mask)
    obs = []
    for up in (True, False):
        outl = []
        for (c0, c1, r0, r1) in rects:
            if up:
                u0, u1 = c0 * sc, c1 * sc
            else:
                u0, u1 = w_m - c1 * sc, w_m - c0 * sc
            outl.append([(u0, sb + (rows - r1) * sc), (u1, sb + (rows - r1) * sc), (u1, sb + (rows - r0) * sc), (u0, sb + (rows - r0) * sc)])

        def where(a, b, up=up):
            p, n = fin.surface(b, yc0 + a / d["c"], up)
            return p + n * off
        ob = patch(where, outl, slot, name=name, rings=(0.0, 1.0), step=0.07)
        orient_out(ob, lambda c, up=up: Vector((1 if up else -1, 0, 0)))
        ob.data.shade_flat()
        tag_decal(ob)
        obs.append(ob)
    return obs


LOGO_DIR = os.path.join(HERE, "..", "..", "2d", "night3", "airlines")
LOGO_SPEC = {}       # era: {"word": (file, crop or None), "emblem": (file, crop or None)}; filled from airlines/logos.json when it exists


def _logo(era, kind):
    import json
    if not LOGO_SPEC:
        p = os.path.join(LOGO_DIR, "logos.json")
        if os.path.exists(p):
            LOGO_SPEC.update(json.load(open(p)))
    spec = LOGO_SPEC.get(era, {}).get(kind)
    if not spec:
        return None
    path = os.path.join(LOGO_DIR, spec["file"])
    if not os.path.exists(path):
        return None
    return load_mask(path, cols=spec.get("cols", 260), crop=spec.get("crop"), thr=spec.get("thr", 0.5), invert=spec.get("invert", False))


def company_title(fus, era, y0, y1, z0, h, seed=1, slot="m_air_livery", off=0.006):
    """The airline's wordmark (traced from its GPT-image decal sheet when there is one), else block capitals."""
    m = _logo(era, "word")
    if m is not None:
        return fus_decal(fus, m, y0, y1, z0, h, slot=slot, name="title", off=off)
    return fus_titles(fus, y0, y1, z0, h, slot=slot, seed=seed, text=COMPANY[era])


def company_emblem(fin, era, s0, s1, xc0, xc1, slot="m_air_emblem"):
    m = _logo(era, "emblem")
    if m is None:
        return []
    return fin_decal(fin, m, s0, s1, xc0, xc1, slot=slot)


def _skin_normals(ob, normal_fn):
    """Custom split normals from the skin under a decal, so its traced cells shade exactly as the paint around them."""
    me = ob.data
    me.shade_smooth()
    ns = []
    for loop in me.loops:
        ns.append(tuple(normal_fn(me.vertices[loop.vertex_index].co)))
    try:
        me.normals_split_custom_set(ns)
    except Exception:  # noqa: BLE001
        me.shade_flat()


def tag_decal(ob):
    """Marks a decal's vertices (float point attribute "decal" = 1): after the occlusion bake they take the skin's colour."""
    me = ob.data
    a = me.attributes.get("decal") or me.attributes.new("decal", "FLOAT", "POINT")
    a.data.foreach_set("value", np.ones(len(me.vertices), np.float32))
    return ob


def decal_colours_from_skin(body):
    """Gives every decal vertex the vertex colour of the nearest skin vertex (a raised decal's own occlusion reads as stripes)."""
    from mathutils import kdtree
    me = body.data
    if "decal" not in me.attributes or "Color" not in me.color_attributes:
        return 0
    n = len(me.vertices)
    tag = np.zeros(n, np.float32)
    me.attributes["decal"].data.foreach_get("value", tag)
    dec = np.where(tag > 0.5)[0]
    skin = np.where(tag <= 0.5)[0]
    if not len(dec) or not len(skin):
        return 0
    co = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    kd = kdtree.KDTree(len(skin))
    for i, k in enumerate(skin):
        kd.insert(co[k], i)
    kd.balance()
    ca = me.color_attributes["Color"]
    col = np.empty(n * 4, np.float32)
    ca.data.foreach_get("color", col)
    col = col.reshape(-1, 4)
    for k in dec:
        _, i, _ = kd.find(co[k])
        col[k] = col[skin[i]]
    ca.data.foreach_set("color", col.ravel())
    me.update()
    return len(dec)
