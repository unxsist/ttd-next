"""The bridge kits: a railway bridge is chosen by its clearance and assembled from pieces
(docs/art/asset-contract.md, "Bridge kits").

    tools/buildpc/bl.sh railstruct art/blender/railstruct/bridges.py [--only=arch,girder,viaduct] [--norender] [--nomask]

  arch_low   wide, flat segmental limestone arches springing 4.8 m under the deck from low piers with cutwaters:
             bridge_arch_span_16m, bridge_arch_span_8m, bridge_arch_pier, bridge_arch_abutment
  girder     riveted half-through plate girders of about 1905 on stone piers:
             bridge_girder_span_16m, bridge_girder_span_8m, bridge_girder_pier, bridge_girder_abutment
  viaduct    the tall semicircular arches, the pier split from the span so it reaches any depth:
             bridge_viaduct_span_8m, bridge_viaduct_shaft_4m (+ _b), bridge_viaduct_base (+ _water), bridge_viaduct_abutment

Every piece: the bridge runs along Y, x = 0 is the track centre line, z = 0 is the deck (the surface the track panel
sits on). Whatever stands in water or ground (piers, bases, abutment bodies) is uniform below its cap, so the water or
the bank may cut it at any height and it looks right: nothing has a feature at a fixed depth to be drowned.
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct import viaduct as V  # noqa: E402
from railstruct.rs import STONE  # noqa: E402

A, S_ = "m_ashlar", "m_stone"
HW, PIN = V.HW, V.PIN                 # half width over the masonry faces, inner faces of the parapets
ASH_T, JOINT_T, DECK_T = V.ASH_T, V.JOINT_T, V.DECK_T
Z_STR0 = V.Z_STR0

KITS = {
    "girder": dict(clearance_m=[0.9, 5.4], span_modules_m=[16.0, 8.0], springing_z=-0.60, shaft_unit_m=0.0),
    "arch_low": dict(clearance_m=[5.4, 10.0], span_modules_m=[16.0, 8.0], springing_z=-4.80, shaft_unit_m=0.0),
    "viaduct": dict(clearance_m=[10.0, None], span_modules_m=[8.0], springing_z=-4.60, shaft_unit_m=4.0),
}


def kit_block(kit, role, **more):
    d = dict(kit=kit, role=role)
    d.update(KITS[kit])
    d.update(more)
    return d


# ---------------------------------------------------------------- shared pieces

def cells(g, mat, a, b, z0, z1, toward, tint=ASH_T, cx=0.7, cz=0.64):
    """A vertical wall face between the plan points a and b from z0 to z1, in cells (so tints have vertices)."""
    (ax, ay), (bx, by) = a, b
    n = max(1, int(round(math.hypot(bx - ax, by - ay) / cx)))
    m = max(1, int(round((z1 - z0) / cz)))
    for i in range(n):
        p0 = (ax + (bx - ax) * i / n, ay + (by - ay) * i / n)
        p1 = (ax + (bx - ax) * (i + 1) / n, ay + (by - ay) * (i + 1) / n)
        for j in range(m):
            za, zb = z0 + (z1 - z0) * j / m, z0 + (z1 - z0) * (j + 1) / m
            g.poly(mat, [(p0[0], p0[1], za), (p1[0], p1[1], za), (p1[0], p1[1], zb), (p0[0], p0[1], zb)], toward, tint)


def cutwater_pier(g, half_t, half_w, nose, z_top, z_bot, cap_h, cap_drop, cap_course=0.32, quoin=0.32):
    """A pier with a pointed cutwater on both flanks, in the current frame, its axis on the origin: thickness 2 * half_t
    along y, the shaft's flanks at x = +/-half_w, the noses `nose` further out. A dressed cap course from z_top - cap_course
    to z_top; the cutwaters stop cap_drop below it under a sloping stone cap (cap_h high). Below that everything is the
    same ashlar down to z_bot, with dressed nose stones: nothing changes with depth."""
    zc = z_top - cap_course
    # the cap course: through stones
    n = max(3, int(round(2 * half_w / 0.95)))
    for i in range(n):
        xa, xb = -half_w - 0.12 + (2 * half_w + 0.24) * i / n, -half_w - 0.12 + (2 * half_w + 0.24) * (i + 1) / n
        g.box(S_, (xa + 0.004, -half_t - 0.12, zc), (xb - 0.004, half_t + 0.12, z_top), ch=0.03, tint=STONE, jit=0.10)
    # the two faces under the spans
    for sy in (-1, 1):
        cells(g, A, (-half_w, sy * half_t), (half_w, sy * half_t), z_bot, zc + 0.02, (0, sy, 0))
    zn = zc - cap_drop                 # top of the cutwater's vertical faces
    for sx in (-1, 1):
        b1, b2, nz = (sx * half_w, -half_t), (sx * half_w, half_t), (sx * (half_w + nose), 0.0)
        for (p, q, sy) in ((b1, nz, -1), (nz, b2, 1)):
            cells(g, A, p, q, z_bot, zn + 0.02, (sx * half_t, sy * nose, 0))
        # the shaft's flank above the cutwater
        cells(g, A, b1, b2, zn + cap_h - 0.03, zc + 0.02, (sx, 0, 0))
        # the sloping cap: a stone weathered to shed water
        zt = zn + cap_h
        e = 0.05
        vs = [(b1[0], b1[1] - e, zn), (nz[0] + sx * e, 0.0, zn), (b2[0], b2[1] + e, zn), (b1[0], b1[1] - e, zt), (b2[0], b2[1] + e, zt),
              (b1[0], b1[1] - e, zn - 0.16), (nz[0] + sx * e, 0.0, zn - 0.16), (b2[0], b2[1] + e, zn - 0.16)]
        fs = [(0, 1, 3), (1, 2, 4), (3, 1, 4), (5, 6, 1, 0), (6, 7, 2, 1), (7, 5, 0, 2), (0, 3, 4, 2), (5, 7, 6)]
        g.convex(S_, vs, fs, g.jit(STONE, 0.06))
        # dressed stones up the nose, long and short
        u = [np.array(b1) - np.array(nz), np.array(b2) - np.array(nz)]
        u = [v / np.linalg.norm(v) for v in u]
        nrm = [np.array((sx * half_t, -nose)), np.array((sx * half_t, nose))]
        nrm = [v / np.linalg.norm(v) for v in nrm]
        k = max(1, int(round((zn - 0.16 - z_bot) / quoin)))
        hh = (zn - 0.16 - z_bot) / k
        for i in range(k):
            d = 0.52 if i % 2 else 0.30
            d *= 1 + g.rng.uniform(-0.06, 0.06)
            pr = 0.03
            apex = np.array(nz) + np.array((sx * pr * 1.6, 0.0))
            pa = np.array(nz) + u[0] * d + nrm[0] * pr
            pb = np.array(nz) + u[1] * d + nrm[1] * pr
            inner = np.array(nz) - np.array((sx * (d * 0.83 + 0.06), 0.0))
            za, zb = z_bot + i * hh + 0.004, z_bot + (i + 1) * hh - 0.004
            pts = [apex, pb, inner, pa] if sx > 0 else [apex, pa, inner, pb]
            vs = [(p[0], p[1], za) for p in pts] + [(p[0], p[1], zb) for p in pts]
            g.convex(S_, vs, [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)], g.jit(STONE, 0.10))


def terminal_pier(g, x, y, z0, z1, half=0.55):
    """The pier a parapet ends against: ashlar, a dressed cap and a low pyramid."""
    g.box(A, (x - half, y - half, z0), (x + half, y + half, z1), tint=ASH_T, skip=("-z",))
    g.box(S_, (x - half - 0.08, y - half - 0.08, z1), (x + half + 0.08, y + half + 0.08, z1 + 0.20), ch=0.035, tint=STONE, jit=0.10)
    g.convex(S_, [(x - half, y - half, z1 + 0.20), (x + half, y - half, z1 + 0.20), (x + half, y + half, z1 + 0.20), (x - half, y + half, z1 + 0.20), (x, y, z1 + 0.50)],
             [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], g.jit(STONE, 0.05))


def spout(g, sx, y, z):
    with V._side(g, sx):
        lx = V._ly(sx, y)
        g.box(S_, (lx - 0.10, -0.20, z - 0.10), (lx + 0.10, 0.05, z + 0.06), ch=0.02, tint=STONE, jit=0.10)
        g.poly("nosnow_dark", [(lx - 0.045, -0.204, z - 0.06), (lx + 0.045, -0.204, z - 0.06), (lx + 0.045, -0.204, z + 0.02), (lx - 0.045, -0.204, z + 0.02)],
               (0, -1, 0), (0.01, 0.01, 0.01))


# ---------------------------------------------------------------- arch_low

ZS = KITS["arch_low"]["springing_z"]
PT2 = 1.10               # half thickness of a pier of the low arches
CROWN = -1.25            # the intrados at the crown
PILW = 0.45              # half width of the pilaster over a pier
ARCH_PIER = dict(half_t=PT2, half_w=HW + 0.05, nose=1.60, z_bot=-14.5)


def _arch_geometry(L):
    a = L / 2 - PT2
    if L > 10:
        f = CROWN - ZS
        r = (a * a + f * f) / (2 * f)
        return dict(a=a, r=r, zc=CROWN - r, th=math.asin(a / r), ring=0.72, stilt=0.0)
    return dict(a=a, r=a, zc=CROWN - a, th=math.pi / 2, ring=0.52, stilt=(CROWN - a) - ZS)


def build_arch_span(L=16.0, seed=31):
    """One span of the low arch bridge, y = -L/2 .. L/2, from the coping down to the springing at z = ZS: a segmental
    arch of through stones with a proud face ring and keystone (16 m), or a stilted round arch from the same springing
    (8 m), spandrels of coursed ashlar, pilasters and refuges over the piers, the corbelled string course and parapet."""
    g = rs.Geo(seed, period_y=L)
    q = _arch_geometry(L)
    a, r, zc, th, ring = q["a"], q["r"], q["zc"], q["th"], q["ring"]
    h = L / 2
    with g.group("arch"):
        arc = 2 * th * (r + ring / 2)
        nv = int(round(arc / 0.42)) | 1                         # odd: a keystone
        cuts = [-HW - 0.07, -1.55, 0.0, 1.55, HW + 0.07]
        with g.at(M=rs.frame_axes((0, 0, 0), (0, 1, 0), (-1, 0, 0), (0, 0, 1))):
            for k in range(nv):
                a0 = -th + k * 2 * th / nv
                a1 = a0 + 2 * th / nv
                st = [cuts[0]] + [c + (0.38 if k % 2 else -0.38) * (1 if j % 2 else -1) * 0.5 for j, c in enumerate(cuts[1:-1])] + [cuts[-1]]
                is_key = k == nv // 2
                for j in range(len(st) - 1):
                    rs.arch_ring(g, 0.0, zc, r, a0, a1, st[j] - (0.05 if is_key and j == 0 else 0.0) + 0.003, st[j + 1] + (0.05 if is_key and j == len(st) - 2 else 0.0) - 0.003,
                                 ring=ring * (1.20 if is_key else 1.0), n=1, ch=0.024, gap=0.005)
            nb = 30
            rb = r + 0.07
            for k in range(nb):                                  # what shows in the depth of the joints
                a0, a1 = -th + k * 2 * th / nb, -th + (k + 1) * 2 * th / nb
                am = (a0 + a1) / 2
                g.poly(A, [(rb * math.sin(a0), -HW, zc + rb * math.cos(a0)), (rb * math.sin(a1), -HW, zc + rb * math.cos(a1)),
                           (rb * math.sin(a1), HW, zc + rb * math.cos(a1)), (rb * math.sin(a0), HW, zc + rb * math.cos(a0))], (-math.sin(am), 0, -math.cos(am)), JOINT_T)
        for sy in (-1, 1):
            if q["stilt"] > 0:                                   # the stilts: jamb stones under the round arch
                n = max(1, int(round(q["stilt"] / 0.33)))
                for i in range(n):
                    z0, z1 = ZS + q["stilt"] * i / n, ZS + q["stilt"] * (i + 1) / n
                    xs = [-HW - 0.07, -1.4 + 0.3 * (i % 2), 0.2 - 0.4 * (i % 2), 1.5 - 0.3 * (i % 2), HW + 0.07]
                    for j in range(4):
                        ya, yb = sorted((sy * a, sy * (a + ring)))
                        g.box(S_, (xs[j] + 0.003, ya, z0 + 0.003), (xs[j + 1] - 0.003, yb, z1 - 0.003), ch=0.02, tint=STONE, jit=0.10)
            else:                                                # the skewback: the stone the arch springs from
                e = (a + ring * math.sin(th), ZS + ring * math.cos(th))
                poly = [(a, ZS), (a + ring * 1.25, ZS), (a + ring * 1.25, e[1] + 0.02), e]
                poly = [(sy * p[0], p[1]) for p in poly]
                for j in range(3):
                    xa, xb = [-HW - 0.07, -0.9, 0.9, HW + 0.07][j:j + 2]
                    g.prism(S_, poly if sy > 0 else poly[::-1], xa + 0.003, xb - 0.003, axis="x", tint=g.jit(STONE, 0.10))
    with g.group("spandrels"):
        rr = r + ring - 0.2
        zt = Z_STR0 + 0.02
        sp_y = [sy * (a - 0.75) for sy in (-1, 1)] if L > 10 else []

        def bottom(y):
            if abs(y) < rr:
                return max(ZS, zc + math.sqrt(rr * rr - y * y))
            return ZS

        ys = sorted(set([-h, h] + [round(v, 4) for v in np.linspace(-h, h, int(round(L / 0.55)) + 1)] + [y + d for y in sp_y for d in (-0.48, -0.24, 0.0, 0.24, 0.48)]))
        for sx in (-1, 1):
            for i in range(len(ys) - 1):
                y0, y1 = ys[i], ys[i + 1]
                nz_ = max(1, int(math.ceil((zt - min(bottom(y0), bottom(y1))) / 0.45)))
                for j in range(nz_):
                    t0, t1 = j / nz_, (j + 1) / nz_
                    g.poly(A, [(sx * HW, y0, bottom(y0) + (zt - bottom(y0)) * t0), (sx * HW, y1, bottom(y1) + (zt - bottom(y1)) * t0),
                               (sx * HW, y1, bottom(y1) + (zt - bottom(y1)) * t1), (sx * HW, y0, bottom(y0) + (zt - bottom(y0)) * t1)], (sx, 0, 0), ASH_T)
            for y in sp_y:
                spout(g, sx, y, Z_STR0 - 0.48)
            with V._side(g, sx):                                 # the pilaster over each pier, half of it in this span
                for sy in (-1, 1):
                    pa, pb = sorted((V._ly(sx, sy * (h - PILW)), V._ly(sx, sy * h)))
                    lb = V._ly(sx, sy * h)
                    g.box(A, (pa, -0.15, ZS), (pb, 0.05, Z_STR0 - 0.64), tint=ASH_T, skip=("-z", "+z", "+x" if pb == lb else "-x"))
                    g.box(S_, (pa - (0.05 if pb == lb else 0.0), -0.21, ZS), (pb + (0.0 if pb == lb else 0.05), 0.05, ZS + 0.30), ch=0.03, tint=STONE, jit=0.10)
        g._spouts = sp_y
    with g.group("deck"):
        V.parapet_run(g, -h, h, refuge_at=(-1, 1))
        g.poly(A, [(-PIN, -h, 0.0), (PIN, -h, 0.0), (PIN, h, 0.0), (-PIN, h, 0.0)], (0, 0, 1), DECK_T)
    g.anchor("joint_a", (0, -h, ZS))
    g.anchor("joint_b", (0, h, ZS))
    return g


def arch_shade(g):
    st = []
    for sx in (-1, 1):
        for y in getattr(g, "_spouts", []):                      # what the deck drains leave: dark, wet and green
            for dy in (-0.24, 0.24):
                st.append((sx * HW, y + dy, Z_STR0 - 0.56, 0.30, 3.6, (0.30, 0.34, 0.25), 0.97))
    return rs.weather(seed=31, along="y", drift=0.07, stains=st)


def build_arch_pier(seed=33):
    """The low pier, on a joint, its top at the springing: a dressed impost course, then one uniform shaft with pointed
    cutwaters whose weathered caps stop just under the impost."""
    g = rs.Geo(seed)
    p = ARCH_PIER
    cutwater_pier(g, p["half_t"], p["half_w"], p["nose"], ZS, p["z_bot"], cap_h=0.63, cap_drop=0.95)
    g.anchor("top", (0, 0, ZS))
    return g


def build_arch_abutment(seed=34, L=6.0):
    """The end of the low arch bridge: y = 0 is the run's end, +Y the bank. Below the springing its front stands PT2
    forward under the last span, as the half pier that span lacks; above, the bridge's walls, string course and parapets
    run on into the bank and end in terminal piers. Uniform ashlar to its foot: a bank of any height may lie against it."""
    g = rs.Geo(seed)
    zb = ARCH_PIER["z_bot"]
    w = HW + 0.05
    with g.group("body"):
        # the front, under the last span
        n = 6
        for i in range(n):
            xa, xb = -w - 0.12 + (2 * w + 0.24) * i / n, -w - 0.12 + (2 * w + 0.24) * (i + 1) / n
            g.box(S_, (xa + 0.004, -PT2 - 0.12, ZS - 0.32), (xb - 0.004, 0.30, ZS), ch=0.03, tint=STONE, jit=0.10)
        cells(g, A, (-w, -PT2), (w, -PT2), zb, ZS - 0.30, (0, -1, 0))
        for sx in (-1, 1):
            cells(g, A, (sx * w, -PT2), (sx * w, 0.0), zb, ZS - 0.30, (sx, 0, 0))
            cells(g, A, (sx * HW, 0.0), (sx * HW, L), zb, Z_STR0 + 0.02, (sx, 0, 0))
            cells(g, A, (sx * w, 0.0), (sx * HW, 0.0), zb, ZS - 0.30, (0, -1, 0))
            with V._side(g, sx):                                  # the other half of the last pilaster
                pa, pb = sorted((V._ly(sx, 0.0), V._ly(sx, PILW)))
                lb = V._ly(sx, 0.0)
                g.box(A, (pa, -0.15, ZS), (pb, 0.05, Z_STR0 - 0.64), tint=ASH_T, skip=("-z", "+z", "-x" if pa == lb else "+x"))
                g.box(S_, (pa - (0.0 if pa == lb else 0.05), -0.21, ZS), (pb + (0.05 if pa == lb else 0.0), 0.05, ZS + 0.30), ch=0.03, tint=STONE, jit=0.10)
        cells(g, A, (HW, L), (-HW, L), zb, 0.0, (0, 1, 0))
    with g.group("deck"):
        V.parapet_run(g, 0.0, L - 0.55, refuge_at=(-1,))
        for sx in (-1, 1):
            terminal_pier(g, sx * (HW - 0.20), L - 0.02, Z_STR0 - 0.9, V.Z_PAR + 0.33)
        g.poly(A, [(-PIN, 0.0, 0.0), (PIN, 0.0, 0.0), (PIN, L, 0.0), (-PIN, L, 0.0)], (0, 0, 1), DECK_T)
    g.anchor("embankment_top", (0, L, 0.0))
    return g


# ---------------------------------------------------------------- girder

GZ = KITS["girder"]["springing_z"]       # the bearing level: top of the piers
XG = 2.45                                # the girders' webs
GB, GT = GZ + 0.045, 1.05                # underside of the bottom flange, top of the top flange
GIRDER = (0.070, 0.074, 0.076)           # bridge paint gone dull: a grey-black
GIRDER_PIER = dict(half_t=0.95, half_w=2.95, nose=1.35, z_bot=-9.5)


def _rivets(g, pts, sx, s=0.016, hgt=0.011, tint=GIRDER):
    """Rivet heads on a face that looks toward sx * X: a low pyramid each, all in one piece."""
    vs, fs = [], []
    for (x, y, z) in pts:
        i = len(vs)
        vs += [(x, y - s, z - s), (x, y + s, z - s), (x, y + s, z + s), (x, y - s, z + s), (x + sx * hgt, y, z)]
        tri = [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)]
        fs += [tuple(i + t for t in (f if sx > 0 else f[::-1])) for f in tri]
    if vs:
        g.add("m_paint", vs, fs, tint)


def build_girder_span(L=16.0, seed=41):
    """One span of the girder bridge, y = -L/2 .. L/2: two riveted plate girders with the track between them (a
    half-through bridge: almost nothing hangs below the deck, which is why it is built where the water is close), cross
    girders, rail bearers, a timber floor and iron ballast plates. The girders bear on the pier at z = GZ."""
    g = rs.Geo(seed)
    g._iron = True
    h = L / 2 - 0.03                     # a finger's gap between the spans over the pier
    rad = 0.80
    np_ = int(round(L / 1.3333))         # panels between stiffeners
    ys = [-h + 0.16 + (2 * h - 0.32) * i / np_ for i in range(np_ + 1)]
    with g.group("girders"):
        for sx in (-1, 1):
            xw = sx * XG
            # the web, its top corners rounded down to the bearings
            arcp = [(h - rad + rad * math.sin(t), GT - 0.04 - rad + rad * math.cos(t)) for t in np.linspace(0, math.pi / 2, 7)]
            outline = [(-h, GB + 0.04), (h, GB + 0.04)] + arcp[::-1] + [(-p[0], p[1]) for p in arcp]
            g.prism("m_paint", outline, xw - 0.008, xw + 0.008, axis="x", tint=g.jit(GIRDER, 0.05))
            # flanges: two plates below, and above following the curve
            g.box("m_paint", (xw - 0.21, -h, GB), (xw + 0.21, h, GB + 0.042), ch=0.004, tint=g.jit(GIRDER, 0.05))
            g.box("m_paint", (xw - 0.17, -h + 0.5, GB - 0.018), (xw + 0.17, h - 0.5, GB + 0.002), tint=g.jit(GIRDER, 0.05))
            path = [(-h, GT - rad)] + [(-p[0], p[1] + 0.04) for p in arcp[::-1]] + [(p[0], p[1] + 0.04) for p in arcp] + [(h, GT - rad)]
            path = [path[0]] + [p for i, p in enumerate(path[1:]) if math.hypot(p[0] - path[i][0], p[1] - path[i][1]) > 1e-4]
            for i in range(len(path) - 1):
                (y0, z0), (y1, z1) = path[i], path[i + 1]
                ln = math.hypot(y1 - y0, z1 - z0)
                ty, tz = (y1 - y0) / ln, (z1 - z0) / ln
                with g.at(M=rs.frame_axes((xw, y0, z0), (1, 0, 0), (0, ty, tz), (0, -tz, ty))):
                    g.box("m_paint", (-0.21, -0.012, -0.042), (0.21, ln + 0.012, 0.0), tint=g.jit(GIRDER, 0.05), grow=False)
            # flange angles and their rivets, outside and in
            for side in (-1, 1):
                xa, xb = sorted((xw + side * 0.008, xw + side * 0.105))
                g.box("m_paint", (xa, -h + 0.05, GB + 0.042), (xb, h - 0.05, GB + 0.055), tint=g.jit(GIRDER, 0.05))
                g.box("m_paint", (min(xw + side * 0.008, xw + side * 0.020), -h + 0.05, GB + 0.042), (max(xw + side * 0.008, xw + side * 0.020), h - 0.05, GB + 0.145), tint=g.jit(GIRDER, 0.05))
                g.box("m_paint", (min(xw + side * 0.008, xw + side * 0.020), -h + rad, GT - 0.145), (max(xw + side * 0.008, xw + side * 0.020), h - rad, GT - 0.042), tint=g.jit(GIRDER, 0.05))
            # stiffeners: a tee outside and inside at every panel point, heavier over the bearings
            for i, y in enumerate(ys):
                end = i in (0, np_)
                zt_ = GT - 0.045 if not end else GT - rad + 0.25
                for side in (-1, 1):
                    xa, xb = sorted((xw + side * 0.008, xw + side * (0.13 if not end else 0.17)))
                    g.box("m_paint", (xa, y - 0.007, GB + 0.045), (xb, y + 0.007, zt_), tint=g.jit(GIRDER, 0.06))
                    xa, xb = sorted((xw + side * 0.008, xw + side * 0.018))
                    g.box("m_paint", (xa, y - 0.055, GB + 0.045), (xb, y + 0.055, zt_), tint=g.jit(GIRDER, 0.06))
                pts = [(xw + sx * 0.018, y + dy, z) for dy in (-0.035, 0.035) for z in np.arange(GB + 0.20, zt_ - 0.08, 0.15)]
                _rivets(g, pts, sx)
            # rivets along both flange angles, on the outer face
            n = int(2 * (h - 0.1) / 0.14)
            _rivets(g, [(xw + sx * 0.020, -h + 0.1 + 2 * (h - 0.1) * i / n, GB + 0.10) for i in range(n + 1)], sx)
            n2 = int(2 * (h - rad) / 0.14)
            _rivets(g, [(xw + sx * 0.020, -h + rad + 2 * (h - rad) * i / n2, GT - 0.10) for i in range(n2 + 1)], sx)
            # bearings: cast shoes on the bed stones
            for sy in (-1, 1):
                g.box("m_iron", (xw - 0.26, sy * h - (0.52 if sy > 0 else 0.0), GZ), (xw + 0.26, sy * h + (0.0 if sy > 0 else 0.52), GB), ch=0.008, tint=(0.05, 0.045, 0.04))
    with g.group("floor"):
        for i, y in enumerate(ys):                              # cross girders
            g.box("m_paint", (-XG + 0.01, y - 0.006, -0.50), (XG - 0.01, y + 0.006, -0.10), tint=g.jit(GIRDER, 0.06))
            for z in (-0.50, -0.112):
                g.box("m_paint", (-XG + 0.01, y - 0.085, z), (XG - 0.01, y + 0.085, z + 0.014), tint=g.jit(GIRDER, 0.06))
        for x in (-0.76, 0.76):                                 # rail bearers
            g.box("m_paint", (x - 0.008, -h, -0.44), (x + 0.008, h, -0.125), tint=g.jit(GIRDER, 0.06))
            for z in (-0.44, -0.136):
                g.box("m_paint", (x - 0.075, -h, z), (x + 0.075, h, z + 0.014), tint=g.jit(GIRDER, 0.06))
        g._iron = False
        nb = int(round(2 * h / 0.23))                           # the timber floor the ballast lies on
        for i in range(nb):
            ya, yb = -h + 2 * h * i / nb, -h + 2 * h * (i + 1) / nb
            g.box("m_timber", (-2.20, ya + 0.004, -0.085), (2.20, yb - 0.004, 0.0), ch=0.006, tint=g.jit((0.34, 0.31, 0.27), 0.16), skip=("-z",))
        g._iron = True
        for sx in (-1, 1):                                      # ballast plates: the track's ballast trough (4.4 m wide) lies between them
            xa, xb = sorted((sx * 2.204, sx * 2.218))
            g.box("m_paint", (xa, -h, -0.02), (xb, h, 0.36), tint=g.jit(GIRDER, 0.06))
            for y in ys:
                xa2, xb2 = sorted((sx * 2.218, sx * (XG - 0.008)))
                g.box("m_paint", (xa2, y - 0.006, 0.0), (xb2, y + 0.006, 0.34), tint=g.jit(GIRDER, 0.06))
    g._iron = False
    g.anchor("joint_a", (0, -L / 2, GZ))
    g.anchor("joint_b", (0, L / 2, GZ))
    return g


def girder_shade():
    return rs.weather(seed=41, drift=0.05, peel=0.38, rust_feet=[GB])


def build_girder_pier(seed=43):
    """The girder bridge's pier, on a joint, its top (the bed stones the girders bear on) at z = GZ."""
    g = rs.Geo(seed)
    p = GIRDER_PIER
    cutwater_pier(g, p["half_t"], p["half_w"], p["nose"], GZ, p["z_bot"], cap_h=0.55, cap_drop=0.85, cap_course=0.34)
    g.anchor("top", (0, 0, GZ))
    return g


def build_girder_abutment(seed=44, L=5.0):
    """The end of the girder bridge: y = 0 is the run's end, +Y the bank. A stone abutment with the bearing shelf 0.95 m
    forward under the girders' ends, a ballast wall behind it, and parapet walls with terminal piers running into the bank."""
    g = rs.Geo(seed)
    p = GIRDER_PIER
    w, zb, f = p["half_w"], p["z_bot"], p["half_t"]
    T = 0.50
    with g.group("body"):
        n = 6
        for i in range(n):                                       # the bed-stone course
            xa, xb = -w - 0.10 + (2 * w + 0.20) * i / n, -w - 0.10 + (2 * w + 0.20) * (i + 1) / n
            g.box(S_, (xa + 0.004, -f - 0.10, GZ - 0.34), (xb - 0.004, 0.20, GZ), ch=0.03, tint=STONE, jit=0.10)
        cells(g, A, (-w, -f), (w, -f), zb, GZ - 0.32, (0, -1, 0))
        cells(g, A, (-w, 0.0), (w, 0.0), GZ - 0.02, 0.0, (0, -1, 0))          # the ballast wall behind the bearings
        for sx in (-1, 1):
            cells(g, A, (sx * w, -f), (sx * w, L), zb, GZ - 0.32, (sx, 0, 0))
            cells(g, A, (sx * w, 0.0), (sx * w, L), GZ - 0.34, -0.02, (sx, 0, 0))
            g.box(S_, (min(sx * w, sx * (w + 0.10)), 0.0, -0.22), (max(sx * w, sx * (w + 0.10)), L, 0.0), ch=0.03, tint=STONE, jit=0.10)
        cells(g, A, (w, L), (-w, L), zb, 0.0, (0, 1, 0))
    with g.group("deck"):
        for sx in (-1, 1):
            xa, xb = sorted((sx * (XG - 0.25), sx * (XG + T - 0.25)))
            g.box(A, (xa, 0.62, 0.0), (xb, L - 0.5, V.Z_PAR), tint=ASH_T, skip=("-z",))
            n = max(1, int(round((L - 1.1) / 1.0)))
            for i in range(n):
                ya, yb = 0.62 + (L - 1.12) * i / n, 0.62 + (L - 1.12) * (i + 1) / n
                g.box(S_, (xa - 0.06, ya + 0.004, V.Z_PAR), (xb + 0.06, yb - 0.004, V.Z_PAR + 0.15), ch=0.016, tint=STONE, jit=0.10)
            terminal_pier(g, sx * (XG + 0.14), 0.32, -0.02, V.Z_PAR + 0.30, half=0.36)     # the pier the girder ends against
            terminal_pier(g, sx * (XG + 0.14), L - 0.30, -0.02, V.Z_PAR + 0.30, half=0.40)
        g.poly(A, [(-w, 0.0, 0.0), (w, 0.0, 0.0), (w, L, 0.0), (-w, L, 0.0)], (0, 0, 1), DECK_T)
    g.anchor("embankment_top", (0, L, 0.0))
    return g


# ---------------------------------------------------------------- viaduct (tall)

VS = KITS["viaduct"]["springing_z"]
PT, PIL, R, RING = V.PT, V.PIL, V.R, V.RING


def _v_half(g, sy, z0, z1, impost=True, inner=True, pil_top=None):
    """Half of a tall pier at a module end y = sy * 4 (y from sy * 3 to sy * 4): rock-faced from z0 to z1 with the smooth
    pilaster strip up its flank; the impost course above z1 when asked. As viaduct.half_pier, for any height."""
    yi, ye = sy * (4.0 - PT), sy * 4.0
    zi0, zi1 = V.Z_IMP0, V.Z_IMP1
    if inner:
        with g.at((-sy * (HW + 0.05), yi, 0), n=(0, -sy, 0)):
            if z1 - z0 > 0.2:
                rs.rusticated(g, 2 * HW + 0.10, z0, z1)
            if impost:
                rs.coping_row(g, -0.07, 2 * HW + 0.17, -0.12, 0.05, zi0, zi1, block=0.95, ch=0.03)
                W = 2 * HW + 0.10
                g.poly(A, [(0, 0.0, zi0 - 0.03), (W, 0.0, zi0 - 0.03), (W, 0.0, zi1 + 0.05), (0, 0.0, zi1 + 0.05)], (0, -1, 0), JOINT_T)
    for sx in (-1, 1):
        with V._side(g, sx):
            lb = V._ly(sx, ye)
            li = V._ly(sx, sy * (4.0 - PIL))
            lc = V._ly(sx, yi - sy * 0.05)
            a, b = sorted((lc, li))
            if z1 - z0 > 0.2:
                rs.rusticated(g, b, z0, z1, x0=a, block=(0.5, 0.8), start=1)
            pa, pb = sorted((li, lb))
            if impost:
                g.box(S_, (a - 0.07, -0.12, zi0), (b + 0.07, 0.05, zi1), ch=0.03, tint=STONE, jit=0.10)
                qa, qb = sorted((lc, lb))
                g.poly(A, [(qa, 0.004, zi0 - 0.03), (qb, 0.004, zi0 - 0.03), (qb, 0.004, zi1 + 0.05), (qa, 0.004, zi1 + 0.05)], (0, -1, 0), JOINT_T)
                ia, ib = (li - 0.05, lb) if li < lb else (lb, li + 0.05)
                g.box(S_, (ia, -0.20, zi0), (ib, 0.05, zi1), ch=0.03, tint=STONE, jit=0.10)
            zt = pil_top if pil_top is not None else z1
            if zt - z0 > 0.05:
                g.box(A, (pa, -0.15, z0), (pb, 0.05, zt), tint=ASH_T, skip=("-z", "+z", "+x" if pb == lb else "-x"))


def build_viaduct_span(seed=11):
    """One 8 m span of the tall viaduct from the coping down to the springing (z = VS): the old viaduct_arch_8m without
    its pier. Shafts and a base go under each joint."""
    g = rs.Geo(seed, period_y=8.0)
    with g.group("piers"):
        for sy in (-1, 1):
            _v_half(g, sy, VS, VS, impost=True, pil_top=Z_STR0 - 0.64)
    with g.group("arch"):
        nv = 23
        cuts = [-HW - 0.07, -1.55, 0.0, 1.55, HW + 0.07]
        with g.at(M=rs.frame_axes((0, 0, 0), (0, 1, 0), (-1, 0, 0), (0, 0, 1))):
            for k in range(nv):
                a0 = -math.pi / 2 + k * math.pi / nv
                a1 = a0 + math.pi / nv
                st = [cuts[0]] + [c + (0.38 if k % 2 else -0.38) * (1 if j % 2 else -1) * 0.5 for j, c in enumerate(cuts[1:-1])] + [cuts[-1]]
                for j in range(len(st) - 1):
                    is_key = k == nv // 2
                    rs.arch_ring(g, 0.0, V.Z_SPRING, R, a0, a1, st[j] - (0.05 if is_key and j == 0 else 0.0) + 0.003, st[j + 1] + (0.05 if is_key and j == len(st) - 2 else 0.0) - 0.003,
                                 ring=RING * (1.22 if is_key else 1.0), n=1, ch=0.024, gap=0.005)
            for k in range(24):
                a0, a1 = -math.pi / 2 + k * math.pi / 24, -math.pi / 2 + (k + 1) * math.pi / 24
                rb = R + 0.07
                am = (a0 + a1) / 2
                g.poly(A, [(rb * math.sin(a0), -HW, V.Z_SPRING + rb * math.cos(a0)), (rb * math.sin(a1), -HW, V.Z_SPRING + rb * math.cos(a1)),
                           (rb * math.sin(a1), HW, V.Z_SPRING + rb * math.cos(a1)), (rb * math.sin(a0), HW, V.Z_SPRING + rb * math.cos(a0))], (-math.sin(am), 0, -math.cos(am)), JOINT_T)
        V.spandrel(g)
    with g.group("deck"):
        V.parapet_run(g, -4.0, 4.0, refuge_at=(-1, 1))
        g.poly(A, [(-PIN, -4.0, 0.0), (PIN, -4.0, 0.0), (PIN, 4.0, 0.0), (-PIN, 4.0, 0.0)], (0, 0, 1), DECK_T)
    g.anchor("joint_a", (0, -4.0, VS))
    g.anchor("joint_b", (0, 4.0, VS))
    return g


def build_viaduct_shaft(seed=21, unit=4.0):
    """One 4 m unit of the tall pier, its top at z = 0: rock-faced courses all round, the pilaster strip up each flank.
    Ten courses, so units stack with the bond running on; the two variants differ in their stones."""
    g = rs.Geo(seed)
    for sy in (-1, 1):
        with g.at((0, -sy * 4.0, 0)):
            _v_half(g, sy, -unit, 0.0, impost=False)
    g.anchor("top", (0, 0, 0))
    g.anchor("foot", (0, 0, -unit))
    return g


VB_TOP, VB_DEPTH = 1.0, 6.0


def build_viaduct_base(seed=23, water=False):
    """The plinth a tall pier stands on, its origin at the ground or water line: 0.35 m proud of the shaft all round
    under a weathered top course, with a pointed cutwater up and down stream when it stands in water."""
    g = rs.Geo(seed + (1 if water else 0))
    po = 0.35
    x1, yt = HW + 0.05 + po, PT + po
    zc = VB_TOP - 0.40
    nose = 1.45
    if water:
        outline = [(-x1, -yt), (x1, -yt), (x1 + nose, 0.0), (x1, yt), (-x1, yt), (-x1 - nose, 0.0)]
    else:
        outline = [(-x1, -yt), (x1, -yt), (x1, yt), (-x1, yt)]
    cx, cy = 0.0, 0.0
    for i in range(len(outline)):
        p, q = outline[i], outline[(i + 1) % len(outline)]
        mid = ((p[0] + q[0]) / 2 - cx, (p[1] + q[1]) / 2 - cy)
        nrm = (q[1] - p[1], -(q[0] - p[0]))
        if nrm[0] * mid[0] + nrm[1] * mid[1] < 0:
            nrm = (-nrm[0], -nrm[1])
        cells(g, A, p, q, -VB_DEPTH, zc + 0.02, (nrm[0], nrm[1], 0.0), cx=0.6, cz=0.5)
    # the weathered top: dressed stone sloping in to the shaft
    top = [(-HW - 0.09, -PT - 0.04), (HW + 0.09, -PT - 0.04), (HW + 0.09, PT + 0.04), (-HW - 0.09, PT + 0.04)]
    nb = len(outline)
    vs = [(p[0], p[1], zc) for p in outline] + [(p[0], p[1], VB_TOP) for p in top] + [(p[0], p[1], zc - 0.18) for p in outline]
    if water:
        fs = [(0, 1, 7, 6), (1, 2, 7), (2, 8, 7), (2, 3, 8), (3, 4, 9, 8), (4, 5, 9), (5, 6, 9), (5, 0, 6), (6, 7, 8, 9)]
    else:
        fs = [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)]
    o = nb + 4
    fs += [(o + i, o + (i + 1) % nb, (i + 1) % nb, i) for i in range(nb)]
    g.add(S_, vs, fs, g.jit(STONE, 0.05))
    g.anchor("top", (0, 0, VB_TOP))
    return g


def build_viaduct_abutment(seed=12):
    """The tall viaduct's end: the old abutment with its wing walls, plus the half pier below the springing that the last
    span no longer brings."""
    g = V.build_abutment(seed)
    with g.group("body"):
        with g.at((0, -4.0, 0)):                              # a module's +Y half pier, moved to y = -1 .. 0 of the abutment
            _v_half(g, 1, V.Z_PL0, VS, impost=False)
    return g


# ---------------------------------------------------------------- the run

VC = (" Bridge kit piece (docs/art/asset-contract.md, 'Bridge kits'): the bridge runs along Y, x = 0 is the track centre line, z = 0 is the DECK surface the track "
      "panel sits on; exported with ground=False. Vertex colour RGB is tint and must multiply base colour.")


def _one(g, asset_id, notes, kit, shade=None, export=True):
    rs.quick_report(g, asset_id, ignore=("ground_contact", "attachments", "not_too_perfect", "floating"))
    ob = rs.finish(g, asset_id, shade=shade or rs.weather(seed=len(asset_id), along="y" if kit["role"] == "span" else None, drift=0.07))
    print(asset_id, "tris", shapes.tri_count(ob))
    if export:
        b = [v[:] for v in ob.bound_box]
        kit = dict(kit)
        kit.setdefault("base_depth_m", round(-min(v[2] for v in b), 2))
        kit["half_width_m"] = round(max(abs(v[0]) for v in b), 2)
        rs.export_asset(ob, asset_id, anchors=g.anchors, footprint=None, notes=notes + VC, ground=False, extra=dict(bridge_kit=kit, age=0.7), wmask_ground_z=None)
    return ob


def main():
    only = rs.ARGS.get("only", "arch,girder,viaduct").split(",")
    ex = "noexport" not in rs.ARGS
    if "arch" in only:
        for L in (16.0, 8.0):
            lib.reset()
            g = build_arch_span(L, 31 if L > 10 else 32)
            _one(g, f"bridge_arch_span_{int(L)}m", f"Low arch bridge, the {int(L)} m span: origin at the middle of the module at deck level, y = -{L / 2:g} .. +{L / 2:g}; everything from the "
                 f"coping down to the springing at z = {ZS}. " + ("A flat segmental arch of 13.8 m clear span, rise 3.55 m." if L > 10 else
                                                                "A stilted round arch of 5.8 m from the same springing, for odd lengths: put it at an end of the run."),
                 kit_block("arch_low", "span", module_m=L, pier_at="joints"), shade=arch_shade(g), export=ex)
        lib.reset()
        _one(build_arch_pier(), "bridge_arch_pier", f"Low arch bridge, the pier: place on every joint between two spans, at DECK level like the spans. Its top is at z = {ZS}; "
             "uniform shaft with pointed cutwaters to its foot, so water or ground may stand anywhere on it.", kit_block("arch_low", "pier"), export=ex)
        lib.reset()
        _one(build_arch_abutment(), "bridge_arch_abutment", "Low arch bridge, the abutment: origin on the run's end at deck level, +Y into the bank (turn 180 degrees at the run's start). "
             f"Below the springing its front stands {PT2} m forward under the last span.", kit_block("arch_low", "abutment", into_bank_m=6.0), export=ex)
    if "girder" in only:
        for L in (16.0, 8.0):
            lib.reset()
            g = build_girder_span(L, 41 if L > 10 else 42)
            _one(g, f"bridge_girder_span_{int(L)}m", f"Girder bridge, the {int(L)} m span: origin at the middle of the module at deck level. Two riveted half-through plate girders (webs at "
                 f"x = +/-{XG}, top at z = +{GT}) with the track between them on a timber floor; they bear on the piers at z = {GZ}.",
                 kit_block("girder", "span", module_m=L, pier_at="joints"), shade=girder_shade(), export=ex)
        lib.reset()
        _one(build_girder_pier(), "bridge_girder_pier", f"Girder bridge, the pier: place on every joint between two spans, at DECK level. Its top (the bed stones) is at z = {GZ}.",
             kit_block("girder", "pier"), export=ex)
        lib.reset()
        _one(build_girder_abutment(), "bridge_girder_abutment", "Girder bridge, the abutment: origin on the run's end at deck level, +Y into the bank. Its bearing shelf stands 0.95 m forward "
             "under the girders' ends.", kit_block("girder", "abutment", into_bank_m=5.0), export=ex)
    if "viaduct" in only:
        lib.reset()
        g = build_viaduct_span()
        _one(g, "bridge_viaduct_span_8m", f"Tall viaduct, the 8 m span: the old viaduct_arch_8m from the coping down to the springing (z = {VS}), without its pier.",
             kit_block("viaduct", "span", module_m=8.0, pier_at="joints"), shade=V.SHADE(), export=ex)
        var = ["bridge_viaduct_shaft_4m", "bridge_viaduct_shaft_4m_b"]
        for aid, seed in zip(var, (21, 22)):
            lib.reset()
            _one(build_viaduct_shaft(seed), aid, "Tall viaduct, one 4 m unit of the pier: origin on the joint at the unit's TOP. Stack from z = deck + springing_z downward.",
                 kit_block("viaduct", "shaft", variants=var, turn_180_ok=True), export=ex)
        for aid, water in (("bridge_viaduct_base", False), ("bridge_viaduct_base_water", True)):
            lib.reset()
            _one(build_viaduct_base(water=water), aid, "Tall viaduct, the plinth a pier stands on: origin on the joint at the GROUND OR WATER LINE. "
                 + ("With cutwaters, for a pier in water." if water else "Plain, for a pier on land."),
                 kit_block("viaduct", "base", base_top_m=VB_TOP, base_depth_m=VB_DEPTH, **{"in": "water" if water else "land"}), export=ex)
        lib.reset()
        _one(build_viaduct_abutment(), "bridge_viaduct_abutment", "Tall viaduct, the abutment with its wing walls: origin on the run's end at deck level, +Y into the bank.",
             kit_block("viaduct", "abutment", into_bank_m=10.5), shade=V.SHADE(), export=ex)


if __name__ == "__main__":
    main()
