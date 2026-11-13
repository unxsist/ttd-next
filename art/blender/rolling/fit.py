"""Second-pass fittings and surface work for the rolling stock, on top of rs.py: denser lathes and plates that can carry
waviness and stains, rivet rows, springs, brake rigging, a real screw coupling, hoses, and coal that is coal.

Everything is built in vehicle coordinates (nose at -Y, z = 0 at the rail top), like rs.py.
"""
import math

import bmesh
import numpy as np
from mathutils import Matrix, Vector

from lib import shapes
import rs
import standards as S

K = "m_paint_black"
NB = "nosnow_black"
ST = "nosnow_steel"


# ---------------------------------------------------------------- density

def densify(profile, step=0.07, zones=None, fine=0.012):
    """Extra points along the cylindrical runs of a revolve profile [(r, t)] (where r hardly changes), so the surface can
    carry waviness and vertex-colour stains. zones: [(t0, t1)] get points every `fine` instead."""
    out = [profile[0]]
    for a, b in zip(profile, profile[1:]):
        d = math.hypot(b[0] - a[0], b[1] - a[1])
        if abs(b[0] - a[0]) < 0.004 and min(a[0], b[0]) > 0.05 and d > step * 0.6:
            ts = set()
            n = int(d / step)
            for k in range(1, n + 1):
                ts.add(round(k / (n + 1), 5))
            for z0, z1 in (zones or []):
                lo, hi = sorted(((z0 - a[1]) / (b[1] - a[1]), (z1 - a[1]) / (b[1] - a[1])))
                lo, hi = max(lo, 0.0), min(hi, 1.0)
                if hi > lo:
                    m = max(2, int((hi - lo) * d / fine))
                    for k in range(m + 1):
                        f = lo + (hi - lo) * k / m
                        if 0.001 < f < 0.999:
                            ts.add(round(f, 5))
            for f in sorted(ts):
                out.append((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f))
        out.append(b)
    return out


def cuts(length, step=0.07, zones=None, fine=0.012, lo=0.02):
    """Depths for rs.plate(cuts=): loops through the thickness every `step`, every `fine` inside zones [(d0, d1)]."""
    out = set(round(float(v), 4) for v in np.arange(lo, length - 0.01, step))
    for z0, z1 in (zones or []):
        for v in np.arange(max(z0, lo), min(z1, length - 0.01), fine):
            out.add(round(float(v), 4))
    return sorted(out)


def refine(ob, lo, hi, step, axes=(0, 1, 2)):
    """Cuts the faces inside the box lo..hi on planes every `step` along the given axes (a local grid for stains)."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    lo, hi = Vector(lo), Vector(hi)
    for ax in axes:
        n = int((hi[ax] - lo[ax]) / step)
        for k in range(1, n):
            c = lo[ax] + (hi[ax] - lo[ax]) * k / n
            faces = [f for f in bm.faces if all(lo[i] - 1e-4 <= f.calc_center_median()[i] <= hi[i] + 1e-4 for i in range(3))]
            if not faces:
                continue
            geom = list({v for f in faces for v in f.verts}) + list({e for f in faces for e in f.edges}) + faces
            co = [0.0, 0.0, 0.0]
            no = [0.0, 0.0, 0.0]
            co[ax] = c
            no[ax] = 1.0
            bmesh.ops.bisect_plane(bm, geom=geom, plane_co=co, plane_no=no, clear_outer=False, clear_inner=False, dist=1e-5)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    return ob


# ---------------------------------------------------------------- waviness: no sheet is flat, no cladding is round

def field(P, seed=1, lam=(0.3, 0.9), n=7, ignore=None):
    """A smooth pseudo-random field in about -1..1 at points P: a few sine waves of wavelength lam, deterministic per seed.
    ignore: an axis index the field must not depend on (so a plate and the rivets on it move together)."""
    r = np.random.RandomState(seed)
    f = np.zeros(len(P))
    for _ in range(n):
        d = r.normal(size=3)
        if ignore is not None:
            d[ignore] = 0.0
        d /= max(np.linalg.norm(d), 1e-9)
        k = 2 * math.pi / r.uniform(*lam)
        f += np.sin(P @ d * k + r.uniform(0, 6.283)) * r.uniform(0.5, 1.0)
    return f / (0.62 * n ** 0.5 * 1.6)


def wave_plate(ob, axis=0, amp=0.002, seed=1, lam=(0.35, 1.0)):
    """Bends a flat sheet (and whatever is fixed to it, with the same seed) along its normal axis by up to about amp."""
    P = shapes.verts_of(ob).astype(np.float64)
    P[:, axis] += amp * field(P, seed, lam, ignore=axis) * np.sign(P[:, axis].mean() or 1.0)
    shapes.set_verts(ob, P.astype(np.float32))
    return ob


def wave_round(ob, zc, amp=0.002, seed=1, lam=(0.3, 0.8), sheets=None, belly=0.0015, r_min=0.3):
    """Cladding on a boiler along Y, centred at height zc: radial waviness, and each sheet between two bands (sheets: the y
    of the bands) bulges or sinks a little on its own."""
    P = shapes.verts_of(ob).astype(np.float64)
    x, z = P[:, 0], P[:, 2] - zc
    r = np.hypot(x, z)
    ang = np.arctan2(z, x)
    Q = np.stack([np.cos(ang) * 0.9, P[:, 1], np.sin(ang) * 0.9], 1)
    d = amp * field(Q, seed, lam)
    if sheets:
        rr = np.random.RandomState(seed + 17)
        ys = sorted(sheets)
        for a, b in zip(ys, ys[1:]):
            m = (P[:, 1] > a) & (P[:, 1] < b)
            f = np.clip((P[:, 1] - a) / (b - a), 0, 1)
            d[m] += belly * rr.uniform(-0.6, 1.2) * np.sin(math.pi * f[m]) ** 0.7 * (0.6 + 0.4 * np.sin(ang[m] * rr.randint(1, 3) + rr.uniform(0, 6)))
    w = (r > r_min).astype(np.float64)
    k = 1.0 + d * w / np.maximum(r, 1e-6)
    P[:, 0] = x * k
    P[:, 2] = zc + z * k
    shapes.set_verts(ob, P.astype(np.float32))
    return ob


def dent(ob, centre, radius, depth, direction):
    """A shallow dent: verts within `radius` of `centre` pushed along `direction` by up to `depth`, with a soft rim."""
    P = shapes.verts_of(ob).astype(np.float64)
    c = np.asarray(centre, np.float64)
    d = np.linalg.norm(P - c, axis=1) / radius
    w = np.clip(1.0 - d * d, 0.0, 1.0) ** 2
    P += np.asarray(direction, np.float64) * (depth * w)[:, None]
    shapes.set_verts(ob, P.astype(np.float32))
    return ob


# ---------------------------------------------------------------- fixings

def row(p0, p1, pitch=0.08, ends=True):
    p0, p1 = np.asarray(p0, np.float64), np.asarray(p1, np.float64)
    n = max(1, int(round(np.linalg.norm(p1 - p0) / pitch)))
    return [tuple(p0 + (p1 - p0) * (i + 0.5) / n) for i in range(n)]


def ring(centre, radius, n, axis="Y", a0=0.0, a1=360.0):
    """Points and outward normals on a circle about a line through `centre` along `axis`."""
    pts, nrm = [], []
    u, v, w = rs.AXES[axis]
    for i in range(n):
        a = math.radians(a0 + (a1 - a0) * (i + 0.5) / n)
        d = Vector(u) * math.cos(a) + Vector(v) * math.sin(a)
        pts.append(tuple(Vector(centre) + d * radius))
        nrm.append(tuple(d))
    return pts, nrm


def rivets(points, normals, r=0.007, slot=K, name="rivets", part=None, h=None):
    return rs.studs(points, normals, r, h if h is not None else r * 0.62, slot, name, part or name, sink=0.0015, n=6)


def on_round(points_ay, R, zc, sign=1):
    """[(angle from horizontal in degrees, y)] on a boiler of radius R about (z = zc) on the side `sign`: points, normals."""
    pts, nrm = [], []
    for a, y in points_ay:
        ar = math.radians(a)
        n = (sign * math.cos(ar), 0.0, math.sin(ar))
        pts.append((n[0] * R, y, zc + n[2] * R))
        nrm.append(n)
    return pts, nrm


# ---------------------------------------------------------------- fittings

def leaf_spring_under(y, z_top, x, length=1.0, leaves=8, width=0.085, camber=0.07, name="spring", slot=NB, link_to=None):
    """An underhung leaf spring on the +X side: ends up at z_top on their hangers, the buckle hanging from the axlebox."""
    o = rs.leaf_spring(y, z_top, length, leaves, x, width, name, slot, camber, 0.013)
    for sy in (-1, 1):
        o.append(rs.box(x - 0.03, x + 0.03, y + sy * length / 2 - 0.028, y + sy * length / 2 + 0.028, z_top - 0.03, z_top + 0.09, slot, 0.005, name + "_hanger", name, frame="+X"))
    if link_to:
        o.append(rs.box(x - 0.028, x + 0.028, y - 0.035, y + 0.035, z_top - camber, link_to, slot, 0.005, name + "_link", name, frame="+X"))
    return o


def screw_coupling(y_throat, z_hook, toward=-1, name="coupling"):
    """A screw coupling hanging from the draw hook: shackle, screw with its trunnions and weighted tommy bar, far link."""
    o = []
    y = y_throat
    zt = z_hook - 0.02                       # where the first link sits in the throat

    def link(z0, z1, half, plane, nm):
        pts = []
        r = half
        for t in np.linspace(-90, 90, 7):    # bottom bend
            a = math.radians(t)
            pts.append((r * math.sin(a), z0 + r - r * math.cos(a)))
        for t in np.linspace(90, 270, 7):    # top bend
            a = math.radians(t)
            pts.append((r * math.sin(a), z1 - r - r * math.cos(a)))
        path = [((u, y, zz) if plane == "x" else (0.0, y + u, zz)) for u, zz in pts]
        return rs.tube(path, 0.017, ST, 8, name=nm, part=name, closed=True)

    o.append(link(zt - 0.30, zt + 0.035, 0.062, "x", name + "_shackle"))
    zs1, zs0 = zt - 0.26, zt - 0.58          # the screw
    o.append(rs.revolve([(0, zs0), (0.019, zs0), (0.019, zs1), (0, zs1)], "Z", (0, y, 0), 10, ST, name + "_screw", name))
    for zz in (zs1 - 0.02, zs0 + 0.02):      # trunnion nuts
        o.append(rs.box(-0.075, 0.075, y - 0.032, y + 0.032, zz - 0.032, zz + 0.032, ST, 0.008, name + "_trunnion", name, frame="-Y"))
    zm = (zs0 + zs1) / 2
    o.append(rs.revolve(rs.disc_profile(0.034, zm - 0.03, zm + 0.03), "Z", (0, y, 0), 12, ST, name + "_boss", name))
    o.append(rs.tube([(-0.05, y, zm), (0.17, y + toward * 0.02, zm - 0.05), (0.215, y + toward * 0.03, zm - 0.115)], 0.012, ST, 8, fillet=0.03, name=name + "_tommy", part=name))
    o.append(rs.revolve([(0, -0.03), (0.022, -0.026), (0.03, 0.0), (0.022, 0.026), (0, 0.03)], "Z", (0.215, y + toward * 0.03, zm - 0.125), 10, ST, name + "_weight", name))
    o.append(link(zs0 - 0.27, zs0 + 0.05, 0.062, "x", name + "_link"))
    return o


def hose(top, bottom, sag=0.22, r=0.03, toward=-1, name="hose", slot=NB, clips=True):
    """A rubber brake hose hanging in an arc from a standpipe end `top` to its dummy coupling at `bottom`."""
    t, b = Vector(top), Vector(bottom)
    pts = []
    for i in range(11):
        f = i / 10.0
        p = t.lerp(b, f)
        p.y += toward * sag * 0.35 * math.sin(math.pi * f)
        p.z -= sag * math.sin(math.pi * f) ** 1.2
        pts.append(tuple(p))
    o = [rs.tube(pts, r, slot, 10, name=name, part=name)]
    if clips:
        for p, q in ((pts[0], pts[1]), (pts[-1], pts[-2])):
            d = (Vector(q) - Vector(p)).normalized()
            c = rs.revolve([(r - 0.002, -0.018), (r + 0.007, -0.018), (r + 0.007, 0.018), (r - 0.002, 0.018), (r - 0.002, -0.018)], "Z", (0, 0, 0), 12, ST, name + "_clip", name)
            rs.xf(c, rs._frame_from_normal(Vector(p) + d * 0.03, d))
            o.append(c)
    return o


def handwheel(centre, normal, r=0.07, slot="m_brass", name="handwheel"):
    """A small valve wheel: rim, hub and a disc of spokes, facing along `normal`."""
    w = rs.revolve([(0, -0.012), (0.018, -0.012), (0.018, -0.004), (r - 0.012, -0.004), (r - 0.012, -0.011), (r, -0.011), (r, 0.011), (r - 0.012, 0.011), (r - 0.012, 0.004), (0.018, 0.004),
                    (0.018, 0.016), (0, 0.016)], "Z", (0, 0, 0), 14, slot, name, name)
    rs.xf(w, rs._frame_from_normal(centre, normal))
    return w


# ---------------------------------------------------------------- coal

def _lump_units(r, count=12):
    """Broken lumps: random points clamped against two or three planes (coal cleaves along flat faces), then hulled."""
    units = []
    for _ in range(count):
        pts = r.normal(size=(14, 3))
        pts /= np.maximum(np.linalg.norm(pts, axis=1, keepdims=True), 1e-9)
        pts *= r.uniform(0.7, 1.0, (14, 1)) * np.array([1.0, r.uniform(0.6, 1.0), r.uniform(0.45, 0.85)])
        for _ in range(r.randint(2, 4)):
            n = r.normal(size=3)
            n /= np.linalg.norm(n)
            d = r.uniform(0.3, 0.55)
            over = pts @ n - d
            pts -= np.outer(np.clip(over, 0.0, None), n)
        bm = bmesh.new()
        for q in pts:
            bm.verts.new(tuple(q))
        res = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=list(set(res["geom_unused"] + res["geom_interior"])), context="VERTS")
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.verts.index_update()
        units.append(([tuple(v.co) for v in bm.verts], [tuple(v.index for v in f.verts) for f in bm.faces]))
        bm.free()
    return units


def coal_lumps(spots, seed=1, name="coal_lumps", part=None, bright=0.2, slots=("m_coal", "m_coal_bright")):
    """Loose lumps of coal: spots = [(x, y, z, size)], each lying on z. Broken, cleaved pieces; about a third of their faces
    are the bright glassy bands of the seam (slot m_coal_bright), which is what makes coal glint in the sun."""
    r = np.random.RandomState(seed)
    units = _lump_units(r)
    V, F, fs = [], [], []
    for k, (x, y, z, sz) in enumerate(spots):
        M = (Matrix.Translation((float(x), float(y), float(z) + sz * 0.3)) @ Matrix.Rotation(r.uniform(0, 6.283), 4, Vector(r.normal(size=3)).normalized()) @ Matrix.Scale(float(sz), 4))
        uvs, ufs = units[r.randint(len(units))]
        base = len(V)
        V += [tuple(M @ Vector(q)) for q in uvs]
        for f in ufs:
            F.append(tuple(base + q for q in f))
            fs.append(slots[1] if r.rand() < bright else slots[0])
    ob = rs.mesh(name, V, F, slots[0], part or name, False, fs)
    ob.data.shade_flat()
    return ob


def coal_load(x0, x1, y0, y1, z_base, height, seed=1, name="coal", tilt=0.0, lump=(0.05, 0.16), density=95.0, edge_drop=0.0):
    """A load of real coal: a hidden mound (closed underneath) completely covered in loose cleaved lumps of mixed sizes,
    a few big ones on top. The mound only fills the gaps between the lumps."""
    r = np.random.RandomState(seed)
    base = rs.coal_heap(x0, x1, y0, y1, z_base, height, seed=seed, name=name + "_bed", lump=0.14, tilt=tilt, lumps=0)

    def hz(x, y):
        u = (x - x0) / (x1 - x0) * 2 - 1
        v = (y - y0) / (y1 - y0) * 2 - 1
        mound = np.clip(1 - 0.75 * u ** 2, 0, 1) * np.clip(1 - 0.55 * np.abs(v) ** 2.2, 0, 1)
        return z_base + height * (0.35 + 0.65 * mound) * (1 + tilt * v)

    from mathutils.bvhtree import BVHTree
    bvh = BVHTree.FromPolygons([tuple(v.co) for v in base.data.vertices], [tuple(p.vertices) for p in base.data.polygons])
    n = int((x1 - x0) * (y1 - y0) * density)
    spots = []
    for _ in range(n):
        x, y = r.uniform(x0 + 0.04, x1 - 0.04), r.uniform(y0 + 0.04, y1 - 0.04)
        sz = float(np.clip(r.lognormal(math.log(lump[0] * 1.5), 0.42), lump[0], lump[1])) * 0.62
        hit = bvh.ray_cast(Vector((x, y, z_base + height * 3.0 + 1.0)), Vector((0.0, 0.0, -1.0)))
        zb = float(hit[0].z) if hit[0] is not None else float(hz(x, y)) - 0.05
        spots.append((x, y, zb - sz * r.uniform(0.25, 0.5), sz))      # every lump sunk into the bed it lies on
    lumps = coal_lumps(spots, seed + 3, name + "_lumps", name)
    return rs.join([base, lumps], name)


def spill(x0, x1, y0, y1, z, n, seed=1, size=(0.015, 0.05), name="spill", part=None, bright=0.3, heap=False, slots=("m_coal", "m_coal_bright")):
    """A few lumps and crumbs dropped on a flat surface. heap: gathered toward the middle of the box instead of even."""
    r = np.random.RandomState(seed)
    spots = []
    for _ in range(n):
        if heap:
            x = float(np.clip((x0 + x1) / 2 + r.normal() * (x1 - x0) / 5.0, x0, x1))
            y = float(np.clip((y0 + y1) / 2 + r.normal() * (y1 - y0) / 5.0, y0, y1))
        else:
            x, y = r.uniform(x0, x1), r.uniform(y0, y1)
        spots.append((x, y, z - 0.003, float(np.clip(r.lognormal(math.log(size[0] * 1.6), 0.5), size[0], size[1]))))
    return coal_lumps(spots, seed + 5, name, part, bright, slots)
