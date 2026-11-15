"""The civic area's shared helpers: the buildings that make a town a town (town halls, market halls, chapels, schools, pubs,
baths, warehouses, ... of every era). Built on the village kit (vg, parts, roof, mats) and the industry kit (ik, tk), whose
folders are appended to sys.path here (never inserted: their registry.py and build_all.py must not shadow ours).

Conventions as every building: metres, Z up, front (street side) to -Y, origin on the ground at the footprint's centre.
Paint codes (docs/art/town-colour.md 3): every builder sets g.era and wraps doors, joinery, railings, render and panels
in g.paint(...), so each instance gets its own colours.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, ".."))
for _p in (ROOT, os.path.join(ROOT, "village"), os.path.join(ROOT, "industry"), os.path.join(ROOT, "town")):
    if _p not in sys.path:
        sys.path.append(_p)

import numpy as np  # noqa: E402

import ik  # noqa: E402  (registers the industry slots with the village material table)
import mats  # noqa: E402
import parts as pt  # noqa: E402
import roof as rf  # noqa: E402
import tk  # noqa: E402
import vg  # noqa: E402

# ik put the industry folder at the front of sys.path; move it behind ours so our modules win
for _p in (os.path.join(ROOT, "industry"),):
    _a = os.path.abspath(_p)
    while _a in sys.path:
        sys.path.remove(_a)
    sys.path.append(_a)
if HERE not in sys.path or sys.path.index(HERE) > 0:
    if HERE in sys.path:
        sys.path.remove(HERE)
    sys.path.insert(0, HERE)

import civic_signs  # noqa: E402,F401  (registers the lettering slots before textures are prepared)

Z = np.array([0.0, 0.0, 1.0])
srgb = mats.srgb
mats.SLOTS.setdefault("nosnow_pool_water", dict(tex=None, tile=1.0, rough=0.06, flat=(1, 1, 1)))   # a pool: colour from the vertex tint, glossy
mats.SLOTS.setdefault("emit_neon", dict(tex=None, tile=1.0, rough=0.5, flat=(1.0, 0.35, 0.3), emit=3.0))
jit = ik.jit
IRON = mats.IRON
STONE = mats.STONE
DRESS = (1.0, 0.98, 0.93)              # tint of m_ashlar_trim (dressed limestone already)
VERDIGRIS = srgb("#5E8A78")             # weathered copper: the green caps that mark a civic building from above
LEAD = srgb("#5A6062")
CREAM = srgb("#E3D9C0")


def soot(z_top=14.0, foot=1.4, top_dark=0.14):
    """A wall shade: damp and splash dark at the foot, soot toward the top (a Shell.build shade function of the vertex)."""
    return lambda v: (0.8 + 0.2 * min(max(v[2] / foot, 0.0), 1.0)) * (1.0 - top_dark * min(max((v[2] - (z_top - 4.0)) / 4.0, 0.0), 1.0))


def gable_coping(g, a, b, z_eave, z_apex, rng, w=0.42, h=0.22, slot="m_ashlar_trim", col=DRESS, kneeler=True, finial=True):
    """Stone copings up both rakes of a parapet gable whose wall runs from a to b (2D, the gable's foot corners), with
    kneelers at the feet and a finial at the apex."""
    a, b = np.array(a, float), np.array(b, float)
    m = (a + b) / 2
    t = (b - a) / np.linalg.norm(b - a)
    n = np.array([t[1], -t[0]])
    for p in (a, b):
        g.beam((p[0], p[1], z_eave + h / 2), (m[0], m[1], z_apex + h / 2), w, h, slot, jit(col, rng, 0.03), up=(n[0], n[1], 0.0), ext=(0.15, 0.1), bevel=True)
        if kneeler:
            g.box((p[0] - 0.3 - abs(n[0]) * 0.0, p[1] - 0.3, z_eave - 0.35), (p[0] + 0.3, p[1] + 0.3, z_eave + 0.1), slot, jit(col, rng, 0.03), bevel=True)
    if finial:
        g.lathe([(0.0, 0.0), (0.2, 0.0), (0.2, 0.3), (0.12, 0.38), (0.14, 0.7), (0.05, 0.95), (0.0, 1.05)], 8, slot, jit(col, rng, 0.03),
                center=(m[0], m[1], z_apex + h * 0.6))


def cresting(g, a, b, z, h=0.42, step=0.32, col=None):
    """Victorian cast-iron ridge cresting: a rail on the ridge, uprights with a small diamond head."""
    col = col or IRON
    a3, b3 = np.array([a[0], a[1], z]), np.array([b[0], b[1], z])
    t = b3 - a3
    L = np.linalg.norm(t)
    t /= L
    with g.paint("iron", base=col, slots=("m_iron",)):
        _cresting(g, a3, b3, t, L, h, step, col)


def _cresting(g, a3, b3, t, L, h, step, col):
    g.beam(a3 + Z * 0.06, b3 + Z * 0.06, 0.035, 0.05, "m_iron", col, up=Z)
    g.beam(a3 + Z * (h * 0.6), b3 + Z * (h * 0.6), 0.02, 0.02, "m_iron", col, up=Z)
    n = max(2, int(L / step))
    side = np.cross(Z, t)
    for i in range(n + 1):
        p = a3 + t * (L * i / n)
        g.beam(p, p + Z * h, 0.022, 0.022, "m_iron", col, up=t)
        d = 0.07
        q = p + Z * (h + 0.02)
        g.add([q - t * d, q - Z * d * 0.9 + side * 0.008, q + t * d, q + Z * d * 1.4],
              [(0, 1, 2, 3)], "m_iron", col)
        g.add([q - t * d, q + Z * d * 1.4, q + t * d, q - Z * d * 0.9 - side * 0.008],
              [(0, 1, 2, 3)], "m_iron", col)


def disc(g, cx, y, cz, r, slot, col, n=24, z_ring=None):
    """A flat disc facing -Y at depth y (a clock face, a rose window's glass)."""
    pts = [(cx + r * math.cos(2 * math.pi * i / n), y, cz + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
    g.add(pts, [tuple(range(n))], slot, col)


def clock_face(g, cx, y, cz, r, rng, hour=None, minute=None, dial=None, marks=None):
    """A turret clock dial facing -Y: a stone surround, a cream dial, black chapter ring and numerals as bars, gilt hands.
    Built in the current frame (x along the wall, y into it: y is the wall face)."""
    hour = rng.uniform(0, 12) if hour is None else hour
    minute = rng.uniform(0, 60) if minute is None else minute
    # the surround: a square stone panel with the dial set in it
    g.box((cx - r - 0.32, y - 0.1, cz - r - 0.32), (cx + r + 0.32, y + 0.02, cz + r + 0.32), "m_ashlar_trim", jit(DRESS, rng, 0.03), bevel=True)
    ring = [(cx + (r + 0.1) * math.cos(2 * math.pi * i / 28), cz + (r + 0.1) * math.sin(2 * math.pi * i / 28)) for i in range(28)]
    # a raised black bezel: a short extrusion of the ring outline
    g.extrude([(x, y - 0.1, z) for x, z in ring], (0, -0.06, 0), "m_paint", jit(srgb("#1E1D1A"), rng, 0.04))
    disc(g, cx, y - 0.165, cz, r, "m_paint", jit(dial if dial is not None else CREAM, rng, 0.03), n=28)
    mslot, mcol = ("m_brass", mats.BRASS) if marks == "gilt" else ("m_paint", (0.03, 0.03, 0.03))
    yy = y - 0.17
    for k in range(12):
        a = math.pi / 2 - 2 * math.pi * k / 12
        c, s = math.cos(a), math.sin(a)
        r0, r1 = r * 0.74, r * 0.9
        w = 0.035 if k % 3 else 0.06
        p0 = np.array([cx + r0 * c, yy, cz + r0 * s])
        p1 = np.array([cx + r1 * c, yy, cz + r1 * s])
        g.beam(p0, p1, w, 0.01, mslot, mcol, up=(0, -1, 0))
    for (val, L, w) in ((hour / 12.0, 0.55, 0.07), (minute / 60.0, 0.82, 0.045)):
        a = math.pi / 2 - 2 * math.pi * val
        p1 = np.array([cx + r * L * math.cos(a), yy - 0.015, cz + r * L * math.sin(a)])
        g.beam(np.array([cx, yy - 0.015, cz]), p1, w, 0.012, "m_brass", mats.BRASS, up=(0, -1, 0))


def railing(g, a, b, h=1.15, step=0.13, col=None, gate=None, z=0.0, dwarf=0.45, rng=None, wall_slot="m_ashlar_trim", wall_col=DRESS):
    """Cast-iron railings with spear heads on a dwarf stone wall. gate: (s0, s1) along the run left open with gate piers."""
    col = col or IRON
    a3, b3 = np.array([a[0], a[1], z]), np.array([b[0], b[1], z])
    t = b3 - a3
    L = np.linalg.norm(t)
    t /= L
    n = np.cross(Z, t)
    runs = [(0.0, L)] if not gate else [(0.0, gate[0]), (gate[1], L)]
    for s0, s1 in runs:
        if s1 - s0 < 0.2:
            continue
        p0, p1 = a3 + t * s0, a3 + t * s1
        if dwarf > 0:
            g.beam(p0 + Z * (dwarf / 2 - 0.15), p1 + Z * (dwarf / 2 - 0.15), 0.32, dwarf + 0.3, wall_slot, jit(wall_col, rng, 0.03) if rng else wall_col, up=Z, bevel=True)
        zb = dwarf
        with g.paint("iron", base=col, slots=("m_iron",)):
            for zr in (zb + 0.12, zb + h - 0.14):
                g.beam(p0 + Z * zr, p1 + Z * zr, 0.025, 0.035, "m_iron", col, up=Z)
            k = max(2, int((s1 - s0) / step))
            for i in range(k + 1):
                p = p0 + t * ((s1 - s0) * i / k)
                g.beam(p + Z * zb, p + Z * (zb + h), 0.018, 0.018, "m_iron", col, up=t)
                q = p + Z * (zb + h)
                g.add([q - t * 0.03, q + n * 0.004, q + t * 0.03, q + Z * 0.09], [(0, 1, 2, 3)], "m_iron", col)
                g.add([q - t * 0.03, q + Z * 0.09, q + t * 0.03, q - n * 0.004], [(0, 1, 2, 3)], "m_iron", col)
    if gate:
        for s in gate:
            p = a3 + t * s
            g.box((p[0] - 0.28, p[1] - 0.28, z - 0.1), (p[0] + 0.28, p[1] + 0.28, z + dwarf + h + 0.25), wall_slot, wall_col, bevel=True)
            g.lathe([(0.0, 0.0), (0.2, 0.0), (0.24, 0.12), (0.0, 0.42)], 8, wall_slot, wall_col, center=(p[0], p[1], z + dwarf + h + 0.25))


def lamp_standard(g, x, y, rng, h=3.6, col=None, era="1890"):
    """A cast-iron lamp standard with a square lantern (anchor light_* for the engine)."""
    col = col or jit(srgb("#22302A"), rng, 0.05)
    with g.paint("iron", base=col, slots=("m_iron",)):
        g.lathe([(0.0, 0.0), (0.2, 0.0), (0.2, 0.25), (0.13, 0.35), (0.09, 0.9), (0.06, 1.0), (0.055, h - 0.4), (0.09, h - 0.3), (0.0, h - 0.3)], 8, "m_iron", col,
                center=(x, y, -0.05))
        g.box((x - 0.24, y - 0.24, h - 0.3), (x + 0.24, y + 0.24, h - 0.24), "m_iron", col)
        g.lathe([(0.0, 0.0), (0.3, 0.0), (0.0, 0.22)], 4, "m_iron", col, center=(x, y, h + 0.36), arc=(45.0, 405.0))
    g.box((x - 0.2, y - 0.2, h - 0.24), (x + 0.2, y + 0.2, h + 0.36), "glass_window", (1, 1, 1))
    g.anchor(f"light_{len([k for k in g.anchors if k.startswith('light_')])}", (x, y, h))


def flag(g, base, h, rng, col=(0.55, 0.08, 0.07), w=1.8, fh=1.1):
    """A flagstaff with a flag hanging in a light breeze (static)."""
    x, y, z = base
    g.tube([(x, y, z), (x, y, z + h)], 0.06, "m_paint", jit((0.85, 0.84, 0.8), rng, 0.03), segs=8)
    g.lathe([(0.0, 0.0), (0.09, 0.02), (0.0, 0.18)], 8, "m_brass", mats.BRASS, center=(x, y, z + h))
    n = 6
    top, bot = [], []
    for i in range(n + 1):
        s = i / n
        dx = s * w
        dy = 0.18 * math.sin(s * 3.6 + 0.5) * s
        droop = 0.22 * s * s
        top.append((x + 0.06 + dx * 0.96, y + dy, z + h - 0.12 - droop))
        bot.append((x + 0.06 + dx * 0.9, y + dy * 1.1, z + h - 0.12 - fh - droop * 1.4))
    V = top + bot
    F = []
    for i in range(n):
        F.append((i, i + 1, n + 2 + i, n + 1 + i))
    g.add(V, F, "m_matte", col)
    g.add(V, [tuple(reversed(f)) for f in F], "m_matte", tuple(c * 0.85 for c in col))


def pyramid_cap(g, cx, cy, z0, half, height, slot, col, concave=0.35, n_sides=4, rot=45.0):
    """A steep pavilion roof over a square (half = half side): slightly concave, its corners on the square's corners."""
    rc = half * math.sqrt(2.0)
    prof = []
    for i in range(7):
        f = i / 6
        r = rc * (1 - f) * (1 + concave * f * (1 - f) * -1.0)
        prof.append((max(r, 0.0), height * f))
    prof[-1] = (0.0, height)
    g.lathe(prof, n_sides, slot, col, center=(cx, cy, z0), arc=(rot, rot + 360.0), cap_ends=False)


def pinnacle(g, x, y, z, rng, h=1.6, w=0.36, slot="m_ashlar_trim", col=DRESS):
    """A small stone pinnacle: a square shaft, a gabled cap, a pyramid point."""
    g.box((x - w / 2, y - w / 2, z), (x + w / 2, y + w / 2, z + h * 0.45), slot, jit(col, rng, 0.03), bevel=True)
    g.lathe([(w * 0.75, 0.0), (w * 0.75, 0.06), (0.0, h * 0.55)], 4, slot, jit(col, rng, 0.03), center=(x, y, z + h * 0.45), arc=(45.0, 405.0))


def arched_sash(g, w, h, rise, rng, col=None, panes=(2, 2), depth=0.12, interior=0.3, sill_col=None, keystone=True, head_slot="m_ashlar_trim", head_col=DRESS):
    """A round- or segment-headed sash window in a Shell opening (parts.window's frame: x along the wall, y into it, z up,
    origin at the bottom centre, h to the springing): a dark room behind, a painted frame following the arch, a meeting
    rail, glazing bars, a fanlight in the head, a stone arch with a keystone in front."""
    col = col or mats.WHITE
    kind = "round" if rise >= w / 2 - 1e-3 else "seg"
    pts = pt.arch_points(w, kind, rise, n=10)
    outline = [(-w / 2, 0.0), (w / 2, 0.0)] + [(p[0] - w / 2, h + p[1]) for p in reversed(pts)]
    zt = h + max(p[1] for p in pts)
    yg = depth
    g.add([(x, yg + 0.02, z) for x, z in outline], [tuple(range(len(outline)))], "glass_window", (1, 1, 1))
    a_, b_ = w / 2 + 0.03, zt + 0.03
    y0_, y1_ = yg + 0.06, yg + interior
    g.add([(-a_, y1_, -0.03), (a_, y1_, -0.03), (a_, y1_, b_), (-a_, y1_, b_), (-a_, y0_, -0.03), (a_, y0_, -0.03), (a_, y0_, b_), (-a_, y0_, b_)],
          [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", mats.DARK)
    t = 0.06
    with g.paint("joinery", base=col, slots=("m_paint",)):
        g.box((-w / 2, yg - 0.03, 0.0), (-w / 2 + t, yg + 0.04, h), "m_paint", col)
        g.box((w / 2 - t, yg - 0.03, 0.0), (w / 2, yg + 0.04, h), "m_paint", col)
        g.box((-w / 2, yg - 0.03, 0.0), (w / 2, yg + 0.04, t), "m_paint", col)
        for (a, da), (b, db) in zip(pts[:-1], pts[1:]):
            g.beam((a - w / 2, yg, h + da - 0.03), (b - w / 2, yg, h + db - 0.03), 0.07, 0.06, "m_paint", col, up=(0, 1, 0))
        g.box((-w / 2, yg - 0.02, h - 0.03), (w / 2, yg + 0.03, h + 0.03), "m_paint", col)          # the transom at the springing
        zm = h * 0.52
        g.box((-w / 2, yg - 0.025, zm - 0.03), (w / 2, yg + 0.03, zm + 0.03), "m_paint", col)       # the meeting rail
        bt = 0.02
        for i in range(1, panes[0]):
            x = -w / 2 + w * i / panes[0]
            g.box((x - bt / 2, yg - 0.01, 0.0), (x + bt / 2, yg + 0.025, h), "m_paint", col)
        for zz in [zm * j / panes[1] for j in range(1, panes[1])] + [zm + (h - zm) * j / panes[1] for j in range(1, panes[1])]:
            g.box((-w / 2, yg - 0.01, zz - bt / 2), (w / 2, yg + 0.025, zz + bt / 2), "m_paint", col)
        for k in range(1, 4):              # radiating bars in the fanlight
            ang = math.pi * k / 4
            p1 = (w / 2 * 0.95 * math.cos(ang), h + rise * 0.95 * math.sin(ang))
            g.beam((0.0, yg, h), (p1[0], yg, p1[1]), bt, 0.03, "m_paint", col, up=(0, 1, 0))
    pt.sill(g, w, sill_col or DRESS, proj=0.07, h=0.1, depth=0.14, over=0.08)
    # the stone arch: voussoirs as one band a little proud of the wall, a keystone
    ring_o = [(p[0] - w / 2, h + p[1]) for p in pts]
    for (p, q) in zip(ring_o[:-1], ring_o[1:]):
        d = np.array(q) - np.array(p)
        nrm = np.array([-d[1], d[0]]) / max(np.linalg.norm(d), 1e-9)
        o = 0.26
        quad = [p, q, (q[0] + nrm[0] * o, q[1] + nrm[1] * o), (p[0] + nrm[0] * o, p[1] + nrm[1] * o)]
        g.extrude([(qx, -0.03, qz) for qx, qz in quad], (0, 0.06, 0), head_slot, jit(head_col, rng, 0.02))
    if keystone:
        g.hexa([(-0.13, -0.06, zt - 0.05), (0.13, -0.06, zt - 0.05), (0.13, 0.04, zt - 0.05), (-0.13, 0.04, zt - 0.05),
                (-0.18, -0.06, zt + 0.36), (0.18, -0.06, zt + 0.36), (0.18, 0.04, zt + 0.36), (-0.18, 0.04, zt + 0.36)], head_slot, jit(head_col, rng, 0.02), bevel=True)
    return zt


def park_bench(g, x, y, rot, rng, L=1.8, col=None):
    """A Victorian park bench: cast-iron ends, timber slats (painted), facing -Y in its own frame. Anchor bench_* on the seat."""
    col = col or jit(srgb("#2E4A3A"), rng, 0.05)
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rot))
    for sx in (-1, 1):
        xx = sx * (L / 2 - 0.08)
        g.beam((xx, -0.28, 0.0), (xx, -0.22, 0.45), 0.04, 0.05, "m_iron", IRON, up=(1, 0, 0))
        g.beam((xx, 0.2, 0.0), (xx, 0.18, 0.86), 0.04, 0.05, "m_iron", IRON, up=(1, 0, 0))
        g.beam((xx, -0.3, 0.45), (xx, 0.2, 0.45), 0.04, 0.04, "m_iron", IRON, up=(0, 0, 1))
    with g.paint("joinery", base=col, slots=("m_paint",)):
        for k in range(4):
            g.box((-L / 2, -0.28 + k * 0.12, 0.44), (L / 2, -0.19 + k * 0.12, 0.47), "m_paint", jit(col, rng, 0.04))
        for k in range(3):
            z = 0.56 + k * 0.11
            g.box((-L / 2, 0.17 + k * 0.01, z), (L / 2, 0.2 + k * 0.01, z + 0.08), "m_paint", jit(col, rng, 0.04))
    g.pop()
    g.anchor(f"bench_{len([k for k in g.anchors if k.startswith('bench_')])}", tuple(np.array([x, y, 0.45])))


def _strips(g, ea, eb, ra, rb, rng, slot, col, gauge=0.24):
    """A roof plane from the eave line ea-eb up to the line ra-rb (equal points make a hip triangle) as lapped course strips."""
    ea, eb, ra, rb = (np.asarray(p, float) for p in (ea, eb, ra, rb))
    up_len = max(np.linalg.norm(ra - ea), np.linalg.norm(rb - eb))
    nrm = np.cross(eb - ea, (ra + rb) / 2 - ea)
    nrm /= max(np.linalg.norm(nrm), 1e-9)
    n = max(1, int(up_len / gauge))
    for k in range(n):
        a0, a1 = k / n, min(1.0, (k + 1.35) / n)
        A0, B0 = ea + (ra - ea) * a0, eb + (rb - eb) * a0
        A1, B1 = ea + (ra - ea) * a1, eb + (rb - eb) * a1
        lift = nrm * 0.012
        w0, w1 = np.linalg.norm(B0 - A0), np.linalg.norm(B1 - A1)
        v0 = a0 * up_len
        pts = [A0 + lift, B0 + lift, B1, A1]
        if w1 < 1e-4:
            g.add(pts[:3], [(0, 1, 2)], slot, jit(col, rng, 0.04, 0.012), uv=[(0.0, v0), (w0, v0), (w0 / 2, v0 + (a1 - a0) * up_len)], uvoff=(rng.uniform(0, 1), 0.0))
        else:
            off = np.dot(A1 - A0, (B0 - A0) / max(w0, 1e-9))
            g.add(pts, [(0, 1, 2, 3)], slot, jit(col, rng, 0.04, 0.012),
                  uv=[(0.0, v0), (w0, v0), (off + w1, v0 + (a1 - a0) * up_len), (off, v0 + (a1 - a0) * up_len)], uvoff=(rng.uniform(0, 1), 0.0))


def hipped_roof(g, x0, x1, y0, y1, z_plate, pitch, rng, slot="m_roof_clay_b", col=(1.0, 0.97, 0.95), oh=0.35, gauge=0.22, hips=(True, True), ridge_slot=None):
    """A hipped roof (ridge along X) over the rectangle in cheap lapped courses, with ridge and hip tiles and a gutter:
    the course roof of tk with hipped ends. hips: (at -X, at +X); a False end is a gable (the wall below must be built
    up to the ridge). Returns the ridge height."""
    t = math.tan(math.radians(pitch))
    W = (y1 - y0) / 2
    zr = z_plate + W * t
    ze = z_plate - oh * t
    X0, X1, Y0, Y1 = x0 - oh, x1 + oh, y0 - oh, y1 + oh
    yc = (y0 + y1) / 2
    rx0 = x0 + W if hips[0] else X0
    rx1 = x1 - W if hips[1] else X1
    if rx1 < rx0:
        rx0 = rx1 = (x0 + x1) / 2
    R0, R1 = (rx0, yc, zr), (rx1, yc, zr)
    E = {"a": (X0 if hips[0] else X0, Y0, ze), "b": (X1, Y0, ze), "c": (X1, Y1, ze), "d": (X0, Y1, ze)}
    _strips(g, E["a"], E["b"], R0, R1, rng, slot, col, gauge)                 # front slope (-Y)
    _strips(g, E["c"], E["d"], R1, R0, rng, slot, col, gauge)                 # back slope
    if hips[1]:
        _strips(g, E["b"], E["c"], R1, R1, rng, slot, col, gauge)
    if hips[0]:
        _strips(g, E["d"], E["a"], R0, R0, rng, slot, col, gauge)
    rs = ridge_slot or slot
    rc = tuple(c * 0.85 for c in col)
    g.beam(np.array(R0) + Z * 0.04, np.array(R1) + Z * 0.04, 0.26, 0.14, rs, rc, up=Z) if np.linalg.norm(np.array(R1) - np.array(R0)) > 0.05 else None
    for (e, r) in (((E["a"], R0), (E["d"], R0)) if hips[0] else ()) + (((E["b"], R1), (E["c"], R1)) if hips[1] else ()):
        g.beam(np.array(e) + Z * 0.05, np.array(r) + Z * 0.05, 0.24, 0.12, rs, rc, up=Z)
    for (a, b) in ((E["a"], E["b"]), (E["c"], E["d"])) + (((E["b"], E["c"]),) if hips[1] else ()) + (((E["d"], E["a"]),) if hips[0] else ()):
        a, b = np.array(a), np.array(b)
        d = b - a
        n = np.array([d[1], -d[0], 0.0]) / max(np.linalg.norm(d), 1e-9)
        g.beam(a + n * 0.07 - Z * 0.06, b + n * 0.07 - Z * 0.06, 0.12, 0.1, "m_iron", IRON, up=Z)
    return zr


def gravestone(g, x, y, rng, h=None):
    """A headstone or cross, leaning a little: the church kit's stone without bevels (a cemetery has hundreds)."""
    h = h or rng.uniform(0.75, 1.25)
    w = rng.uniform(0.5, 0.7)
    kind = rng.choice(["round", "point", "square", "cross", "round", "square"])
    col = vg.tint(rng.choice([(0.95, 0.95, 0.95), (0.82, 0.82, 0.8), (1.0, 0.98, 0.94), (0.72, 0.72, 0.72), (0.55, 0.56, 0.58)]), rng, 0.08, 0.03)
    m = vg.translate(x, y, 0) @ vg.rot_z(rng.uniform(-10, 10))
    tilt = np.eye(4)
    tilt[1, 2] = math.tan(math.radians(rng.uniform(-7, 7)))
    tilt[0, 2] = math.tan(math.radians(rng.uniform(-3, 3)))
    g.push(m @ tilt)
    if kind == "cross":
        g.box((-0.08, -0.06, -0.15), (0.08, 0.06, h + 0.35), "m_ashlar_trim", col, skip=("z0",))
        g.box((-0.3, -0.055, h - 0.05), (0.3, 0.055, h + 0.11), "m_ashlar_trim", col)
        g.box((-0.28, -0.18, -0.15), (0.28, 0.18, 0.14), "m_ashlar_trim", tuple(c * 0.92 for c in col), skip=("z0",))
    else:
        if kind == "round":
            top = [(w / 2 * math.cos(a), h - w * 0.25 + w * 0.42 * math.sin(a)) for a in np.radians(np.linspace(0, 180, 5))]
        elif kind == "point":
            top = [(w / 2, h - w * 0.3), (0.0, h + 0.08), (-w / 2, h - w * 0.3)]
        else:
            top = [(w / 2, h - 0.08), (-w / 2, h - 0.08)]
        prof = [(-w / 2, -0.2), (w / 2, -0.2)] + top
        g.extrude([(px, -0.05, pz) for px, pz in prof], (0, 0.1, 0), "m_ashlar_trim", col)
    g.pop()
