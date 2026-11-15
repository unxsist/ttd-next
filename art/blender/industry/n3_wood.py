"""Night 3 (2026-11-15): the wood and paper chain's industries, an early and a modern variant each.

    industry_forest_1900_a       logging camp in a clearing (trees are the flora area's, planted by the engine on tree_* anchors)
    industry_sawmill_1890_a      steam sawmill: open saw shed, engine house and chimney, log yard with a travelling gantry
    industry_papermill_1890_a    brick paper mill: machine house, finishing house, boiler house and chimney, wood yard, pond
    industry_printworks_1910_a   printing works: terracotta and brick front, north-light press hall, loading yard with reels

Built on the industry kit (ik, tk) over the village kit, like the mills and the gasworks. Front (-Y) is the gate side.
Slots added here: m_bark_logs (conifer bark, not weathered), m_timber_logend (a cut log end: a flat colour whose rings are
vertex colour), m_paving_sawdust (sawdust and chips; night 3's texture when it lands), m_paving_forest (forest floor),
m_stone_terracotta (Edwardian terracotta dressings).
"""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf
import more

mats.SLOTS.setdefault("m_bark_logs", dict(tex="bark_conifer", world="bark_conifer", tile=1.2, rough=(0.92, -0.04, 0.03), flat=srgb("#4E4338"), normal=1.2))
mats.SLOTS.setdefault("m_paving_forest", dict(tex="forest_floor", world="forest_floor", tile=4.0, rough=(0.92, -0.04, 0.03), flat=srgb("#4B4232"), normal=1.0))
ik.slot("m_timber_logend", tex=None, tile=1.0, rough=0.86, flat=srgb("#B39A74"), normal=0.3)
ik.slot("m_paving_sawdust", tex="industry_sawdust_ground", tile=3.0, rough=(0.95, -0.03, 0.02), flat=srgb("#A2865F"), normal=0.6)
ik.slot("m_timber_logstack", tex="industry_log_ends", tile=1.6, rough=(0.88, -0.04, 0.03), flat=srgb("#8E7A60"), normal=0.8)    # a pile's face of cut ends
ik.slot("m_timber_stackend", tex="industry_timber_stack", tile=1.5, rough=(0.88, -0.04, 0.03), flat=srgb("#9A8A70"), normal=0.6)  # stickered plank ends
ik.slot("m_stone_terracotta", tex=None, tile=1.0, rough=0.7, flat=srgb("#A65F43"), normal=0.2)

BARK = (1.0, 1.0, 1.0)
LOGEND = (1.0, 1.0, 1.0)
GREEN_PAINT = srgb("#2F4234")

_N = (" Front (-Y) is the gate and road side. Origin at the middle of the footprint on the levelled yard (z = 0). Vertex colour "
      "RGB is the tint and must multiply base colour. The yard's own ground is part of the mesh and covers the whole footprint a "
      "few cm proud, its rim sunk 7 cm below z = 0; puddles are flat sheets on glass_water_puddle set into hollows of it.")


# ---------------------------------------------------------------- stock anchors, plant hygiene

LOAD_X, LOAD_Y = 2.4, 3.4          # the engine's short loads (2.2 x 3.2 m, lying along Y) and the yard deck's spacing


def pile_anchors(g, cargo, xs, ys, zfn):
    """The engine's stock anchors pile_<cargo>_0..N: the centre of each load's footprint on the yard surface, a neat
    block of columns xs by rows ys (Engine C draws a cargo's stock as rows of its load meshes here). Returns the block's
    rectangle (x0, x1, y0, y1) so props and plants can keep off it."""
    k = 0
    for y in ys:
        for x in xs:
            g.anchor(f"pile_{cargo}_{k}", (x, y, round(float(zfn(x, y)), 3)))
            k += 1
    return (min(xs) - 1.15, max(xs) + 1.15, min(ys) - 1.65, max(ys) + 1.65)


def keep_plants(P, hx, hy, rects=(), margin=0.8):
    """Plants pulled inside the footprint's margin (a merged clump reaches past its point: a weed by the fence moves in to
    the margin line) and kept off the stock blocks."""
    out = []
    for p_ in P:
        x, y, z = p_[1]
        x = min(max(x, -(hx - margin)), hx - margin)
        y = min(max(y, -(hy - margin)), hy - margin)
        if any(a - 0.4 < x < b + 0.4 and c - 0.4 < y < d + 0.4 for (a, b, c, d) in rects):
            continue
        out.append((p_[0], (x, y, z), p_[2], min(p_[3], 1.0)))
    return out


# ---------------------------------------------------------------- logs, stumps, brash

def _frame_along(a, t):
    up = np.array([0.0, 0.0, 1.0]) if abs(t[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
    x = np.cross(up, t)
    x /= np.linalg.norm(x)
    y = np.cross(t, x)
    return vg.frame(tuple(a), tuple(x), tuple(y), tuple(t))


def _end_cap(g, r, z, rng, outward, fresh=1.0, segs=8, rot=0.0):
    """A cut log end at local height z facing outward (+1 = +Z): a fan whose rings are vertex colour: dark bark rim, pale
    sapwood, a warmer heart. fresh 1 = new cut, 0 = an old grey end."""
    ang = [rot + 2 * math.pi * k / segs for k in range(segs)]
    ox, oy = rng.uniform(-0.12, 0.12) * r, rng.uniform(-0.12, 0.12) * r       # the heart is never in the middle
    pts = [(ox, oy, z)] + [(0.62 * r * math.cos(a) + ox * 0.4, 0.62 * r * math.sin(a) + oy * 0.4, z) for a in ang] + \
          [(r * 0.97 * math.cos(a), r * 0.97 * math.sin(a), z) for a in ang]
    grey = np.array([0.72, 0.72, 0.72])
    heart = np.array([0.86, 0.68, 0.46]) * fresh + grey * 0.75 * (1 - fresh)
    sap = np.array([1.0, 0.94, 0.8]) * fresh + grey * (1 - fresh)
    rim = np.array([0.62, 0.52, 0.4]) * fresh + grey * 0.6 * (1 - fresh)
    k = rng.uniform(0.85, 1.08)
    cols = [heart * k] + [sap * k * rng.uniform(0.95, 1.05) for _ in ang] + [rim * k for _ in ang]
    faces = []
    for i in range(segs):
        j = (i + 1) % segs
        faces.append((0, 1 + i, 1 + j))
        faces.append((1 + i, 1 + segs + i, 1 + segs + j, 1 + j))
    if outward < 0:
        faces = [tuple(reversed(f)) for f in faces]
    g.add(pts, faces, "m_timber_logend", np.array(cols))


def log(g, a, b, r0, r1, rng, segs=8, fresh=1.0, ends=(True, True), bark=None):
    """A log from a to b, radius r0 at a and r1 at b: bark round it (its own slot), both ends cut."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    L = float(np.linalg.norm(d))
    t = d / L
    g.push(_frame_along(a, t) @ vg.rot_z(rng.uniform(0, 360)))
    c = bark or jit(BARK, rng, 0.1, 0.03)
    g.lathe([(r0, 0.0), ((r0 + r1) / 2 * rng.uniform(0.97, 1.03), L / 2), (r1, L)], segs, "m_bark_logs", c, cap_ends=False, uvscale=1.0)
    if ends[0]:
        _end_cap(g, r0, 0.0, rng, -1, fresh, segs)
    if ends[1]:
        _end_cap(g, r1, L, rng, 1, fresh, segs)
    g.pop()


def log_stack(g, x, y, z0, length, n, rows, rng, r=0.22, along="x", fresh=1.0, bearers=True):
    """A stack of logs on two bearers: n logs on the bottom row, one fewer each row up, ends staggered, sizes mixed.
    Returns the top height."""
    ax = np.array([1.0, 0.0, 0.0]) if along == "x" else np.array([0.0, 1.0, 0.0])
    ac = np.array([0.0, 1.0, 0.0]) if along == "x" else np.array([1.0, 0.0, 0.0])
    o = np.array([x, y, z0])
    zb = 0.0
    if bearers:
        for s in (-0.32, 0.32):
            p = o + ax * s * length
            w = n * 2 * r * 0.55 + 0.4
            log(g, p - ac * w, p + ac * w, 0.13, 0.12, rng, segs=7, fresh=0.3)
        zb = 0.24
    top = z0
    for row in range(rows):
        m = n - row
        if m <= 0:
            break
        width = m * 2 * r
        for k in range(m):
            rr = r * rng.uniform(0.82, 1.18)
            cpos = -width / 2 + r + k * 2 * r + rng.uniform(-0.03, 0.03)
            zz = z0 + zb + rr + row * r * 1.72
            L = length * rng.uniform(0.92, 1.04)
            s0 = -L / 2 + rng.uniform(-0.25, 0.25)
            p0 = o + ac * cpos + ax * s0 + np.array([0, 0, zz - z0])
            log(g, p0, p0 + ax * L, rr, rr * rng.uniform(0.78, 0.9), rng, segs=8, fresh=fresh)
            top = max(top, zz + rr)
    return top


def stump(g, x, y, z, r, h, rng, fresh=0.4):
    """A felled tree's stump: a root flare into the ground, the cut a little slanted, its end greyed by weather."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(rng.uniform(0, 360)))
    c = jit(BARK, rng, 0.12, 0.03)
    g.lathe([(r * 1.5, -0.12), (r * 1.32, 0.02), (r * 1.1, 0.12), (r, 0.28), (r * 0.98, h)], 9, "m_bark_logs", c, cap_ends=False)
    _end_cap(g, r * 0.98, h, rng, 1, fresh, 9)
    for k in range(rng.randint(2, 4)):             # roots running out over the ground
        a = rng.uniform(0, 2 * math.pi)
        p0 = np.array([math.cos(a) * r * 1.1, math.sin(a) * r * 1.1, 0.06])
        p1 = np.array([math.cos(a) * r * rng.uniform(2.0, 3.0), math.sin(a) * r * rng.uniform(2.0, 3.0), -0.08])
        g.beam(p0, p1, r * 0.35, r * 0.22, "m_bark_logs", c, up=Z, taper=0.4)
    g.pop()


def brash(g, x, y, z, rx, ry, rng, n=14, needles=True):
    """Lopped branches left in a heap: crooked limbs crossing every way, a mat of dead needles browning in it."""
    for k in range(n):
        a = rng.uniform(0, math.pi)
        L = rng.uniform(1.2, 2.6)
        cx, cy = x + rng.uniform(-rx, rx) * 0.7, y + rng.uniform(-ry, ry) * 0.7
        p0 = np.array([cx - math.cos(a) * L / 2, cy - math.sin(a) * L / 2, z + rng.uniform(0.02, 0.3)])
        p1 = np.array([cx + math.cos(a) * L / 2, cy + math.sin(a) * L / 2, z + rng.uniform(0.02, 0.45)])
        w = rng.uniform(0.04, 0.09)
        g.beam(p0, p1, w, w, "m_bark_logs", jit((0.82, 0.8, 0.76), rng, 0.1), up=(rng.uniform(-0.3, 0.3), 0.2, 1.0), taper=0.35)
        if rng.random() < 0.6:                       # a side shoot
            m = p0 + (p1 - p0) * rng.uniform(0.3, 0.7)
            q = m + np.array([rng.uniform(-0.6, 0.6), rng.uniform(-0.6, 0.6), rng.uniform(0.05, 0.3)])
            g.beam(m, q, w * 0.5, w * 0.5, "m_bark_logs", jit((0.8, 0.78, 0.74), rng, 0.1), up=Z, taper=0.3)
    if needles:                                     # a low mat of browning needles and twigs under the limbs, not a mound
        g.blob((x, y, z + 0.02), (rx * 0.7, ry * 0.7, 0.13), "m_matte", jit(srgb("#4A3E2C"), rng, 0.12), seed=rng.randrange(999), detail=1, lump=0.45,
               flat_base=0.6, col_var=0.3)


def litter(g, zf, rng, area, n=18, avoid=()):
    """Leaf and needle litter in drifts on the forest floor: low irregular patches following the ground, the floor's own
    photograph tinted warmer (fallen leaves and fresh needles), each vertex its own shade. area: (x0, x1, y0, y1); avoid: rectangles (x0, x1, y0, y1) left bare."""
    x0, x1, y0, y1 = area
    cols = [(1.18, 0.98, 0.78), (1.1, 0.92, 0.74), (1.25, 1.02, 0.76), (0.92, 0.8, 0.66), (1.05, 0.96, 0.84)]   # tints of the floor photograph
    k = 0
    while k < n:
        cx, cy = rng.uniform(x0, x1), rng.uniform(y0, y1)
        if any(a <= cx <= b and c <= cy <= d for (a, b, c, d) in avoid):
            continue
        k += 1
        rx, ry, rot = rng.uniform(0.6, 1.8), rng.uniform(0.4, 1.1), rng.uniform(0, math.pi)
        m = 11
        pts = [(cx, cy, zf(cx, cy) + 0.02)]
        for i in range(m):
            a = 2 * math.pi * i / m
            rr = rng.uniform(0.6, 1.1)
            px = cx + (rx * math.cos(a) * math.cos(rot) - ry * math.sin(a) * math.sin(rot)) * rr
            py = cy + (rx * math.cos(a) * math.sin(rot) + ry * math.sin(a) * math.cos(rot)) * rr
            px, py = min(max(px, x0), x1), min(max(py, y0), y1)
            pts.append((px, py, zf(px, py) + 0.012))
        base = np.array(rng.choice(cols))
        C = [base * rng.uniform(0.85, 1.15) for _ in pts]
        faces = [(0, 1 + i, 1 + (i + 1) % m) for i in range(m)]
        g.add(pts, faces, "m_paving_forest", np.array(C), uvoff=(rng.uniform(0, 4), rng.uniform(0, 4)))


def portable_engine(g, x, y, z, heading, rng):
    """A portable steam engine of about 1900 on four iron wheels: boiler, smokebox and a tall hinged chimney at the front,
    the cylinder and crankshaft on top, a flywheel on one side driving the belt (returned: the belt's start point)."""
    green = jit(srgb("#2E4A3A"), rng, 0.04)
    black = jit(srgb("#1E1D1B"), rng, 0.04)
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    zc = 1.25
    g.push(vg.frame((-1.4, 0.0, zc), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, 0.0), (0.42, 0.0), (0.42, 2.0), (0.0, 2.0)], 14, "m_paint", green)               # boiler barrel
    g.lathe([(0.0, 2.0), (0.46, 2.0), (0.46, 2.55), (0.3, 2.62), (0.0, 2.62)], 14, "m_paint", black)  # smokebox
    for zz in (0.3, 1.0, 1.7):
        g.lathe([(0.425, zz), (0.435, zz), (0.435, zz + 0.05), (0.425, zz + 0.05)], 14, "m_brass", mats.BRASS, cap_ends=False)
    g.pop()
    g.box((-2.0, -0.55, 0.45), (-1.25, 0.55, 1.75), "m_paint", green, bevel=True)                    # firebox
    g.box((-2.02, -0.3, 0.75), (-2.0, 0.3, 1.15), "m_iron", black)
    g.lathe([(0.12, 0.0), (0.1, 2.3), (0.15, 2.4), (0.15, 2.5), (0.0, 2.5)], 10, "m_paint", black, center=(0.95, 0.0, zc + 0.35))   # chimney
    g.anchor("smoke_engine", g.xf((0.95, 0.0, zc + 2.9)))
    g.box((-0.6, -0.18, zc + 0.4), (0.2, 0.18, zc + 0.75), "m_iron", black, bevel=True)               # cylinder
    g.push(vg.frame((-1.0, 0.62, zc + 0.6), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.55, -0.07), (0.62, -0.07), (0.62, 0.07), (0.55, 0.07)], 20, "m_iron", jit(srgb("#2A2A28"), rng, 0.05), cap_ends=False)   # flywheel rim
    for k in range(6):
        a = 2 * math.pi * k / 6
        g.beam((0, 0, 0), (0.56 * math.cos(a), 0.56 * math.sin(a), 0), 0.05, 0.04, "m_iron", srgb("#2A2A28"), up=(0, 0, 1))
    g.pop()
    for (wx, r) in ((-1.6, 0.68), (0.6, 0.52)):
        for sy in (-1, 1):
            ik.wheel(g, (wx, sy * 0.72, r), r, rng, axis="y", col=black)
        g.beam((wx, -0.75, r), (wx, 0.75, r), 0.08, 0.08, "m_iron", black, up=Z)
    g.beam((0.6, 0.0, 0.52), (2.4, 0.0, 0.25), 0.06, 0.06, "m_timber_bare", ik.TIMBER, up=Z)          # the pole
    belt = g.xf((-1.0, 0.7, zc + 0.6))
    g.pop()
    return belt


# ---------------------------------------------------------------- the forest

def build_forest(seed=1900):
    """industry_forest_1900_a: a winter's felling in a spruce plantation, about 1900, on 4 x 4 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    H = 15.45
    P = []
    # ground: forest floor with a skid road of churned mud from the gate to the felling at the back
    pad = ik.Pad(-H, H, -H, H, z=0.04, step=0.7, seed=seed, relief=0.06, water=(0.42, 0.36, 0.28))
    rx0, rx1 = -9.0, -5.0
    pad.hole(rx0 + 0.6, -H - 1, rx1 - 0.6, 3.0)
    pad.hole(-4.4, -14.6, 2.3, -7.5)
    road2 = (np.array([-7.0, 3.0]), np.array([5.0, 9.5]))
    pad.rut(road2[0] + np.array([0.0, -0.6]), road2[1] + np.array([0.0, -0.6]), hw=0.3, depth=0.07)
    pad.rut(road2[0] + np.array([0.0, 0.6]), road2[1] + np.array([0.0, 0.6]), hw=0.3, depth=0.07)

    def track_tint(X, Y):
        a, b = road2
        d = b - a
        t = np.clip(((X - a[0]) * d[0] + (Y - a[1]) * d[1]) / float(d @ d), 0, 1)
        dist = np.hypot(X - (a[0] + t * d[0]), Y - (a[1] + t * d[1]))
        k = ik.smooth(1.0 - dist / 2.2)
        return np.stack([1.0 - 0.25 * k, 1.0 - 0.3 * k, 1.0 - 0.38 * k], 1)
    pad.tints.append(track_tint)
    for (cx, cy, rx_, ry_) in ((2.0, 8.6, 0.9, 0.5), (-12.0, 10.0, 1.4, 0.8), (-1.5, 6.4, 1.1, 0.6), (5.2, 3.0, 0.7, 0.5), (-13.2, -2.0, 0.9, 0.6),
                               (9.0, 12.6, 1.0, 0.5), (12.8, -9.0, 0.8, 0.5)):
        pad.dip(cx, cy, rx_, ry_, 0.08)
    pad.build(g, "m_paving_forest", (0.92, 0.9, 0.86), var=0.22, wet=0.5)
    mud = ik.Pad(rx0, rx1, -H, 3.6, z=0.07, step=0.5, seed=seed + 1, relief=0.04, water=(0.4, 0.33, 0.24))
    for sx in (-0.65, 0.65):
        mud.rut((-7.0 + sx, -H), (-7.0 + sx, 3.6), hw=0.26, depth=0.09)
    for (cx, cy, rx_, ry_) in ((-7.6, -10.5, 0.7, 1.1), (-6.4, -2.0, 0.6, 0.9), (-7.7, -6.8, 0.5, 0.8), (-6.3, -13.6, 0.5, 0.7), (-7.0, 1.6, 0.8, 0.6)):
        mud.dip(cx, cy, rx_, ry_, 0.1)
    mud.build(g, "m_paving_mud", (0.85, 0.8, 0.74), var=0.2, wet=0.55)
    land = ik.Pad(-5.0, 2.9, -15.2, -6.9, z=0.07, step=0.5, seed=seed + 2, relief=0.006, water=(0.4, 0.33, 0.24))
    land.build(g, "m_paving_mud", (0.98, 0.9, 0.8), var=0.14, wet=0.4)
    zf = lambda x, y: (mud.height(x, y) if (rx0 + 0.6 < x < rx1 - 0.6 and y < 3.0) else
                       land.height(x, y) if (-4.4 < x < 2.3 and -14.6 < y < -7.5) else pad.height(x, y))

    litter(g, zf, rng, (-15.1, 15.1, -15.1, 15.1), n=26, avoid=((rx0 - 0.4, rx1 + 0.4, -16.0, 4.0), (3.0, 9.0, -9.0, -4.0), (-15.0, -9.5, -15.0, -8.0),
                                                              (-5.4, 3.3, -15.4, -6.6)))
    # the landing by the gate: levelled and trodden hard, the stock block where the engine stacks the wood (pile_wood_*)
    pile = pile_anchors(g, "wood", (-3.6, -1.2, 1.2), (-12.6, -9.2), land.height)
    # a long stack of spruce on bearers west of the road, waiting for the carts
    log_stack(g, -12.4, -11.6, zf(-12.4, -11.6) - 0.05, 7.0, 6, 4, rng, r=0.21, along="y", fresh=0.9)
    # a timber carriage on the road, loaded; an empty one by the landing
    timber_carriage(g, -7.0, -4.6, zf(-7.0, -4.6), 180.0, rng, loaded=True)
    timber_carriage(g, -11.6, -5.4, zf(-11.6, -5.4), 92.0, rng, loaded=False)
    # the saw bench and the portable engine that drives it, the sawdust under it, cordwood
    sx_, sy_ = 6.0, -6.5
    belt = portable_engine(g, sx_ - 4.2, sy_ + 0.4, zf(sx_ - 4.2, sy_ + 0.4) - 0.04, 0.0, rng)
    zb = zf(sx_, sy_)
    saw_bench(g, sx_, sy_, zb, rng)
    bp = np.array([sx_ - 0.6, sy_ + 0.55, zb + 0.6])
    for dz in (0.0, 0.08):
        g.beam(np.array(belt) + np.array([0, 0, dz - 0.04]), bp + np.array([0, 0, dz]), 0.12, 0.01, "m_matte", srgb("#3A2E24"), up=(0, 1, 0))
    ik.heap(g, sx_ + 0.6, sy_ - 1.4, 1.6, 1.1, 0.55, "m_paving_sawdust", (0.98, 0.95, 0.9), seed=seed + 5, base=zb - 0.1, rings=7, segs=24, rough=0.12)
    ik.heap(g, sx_ - 0.4, sy_ + 2.0, 1.0, 0.8, 0.3, "m_paving_sawdust", (0.92, 0.88, 0.82), seed=seed + 6, base=zb - 0.1, rings=6, segs=20, rough=0.12)
    for k in range(3):
        cordwood(g, 11.6, -13.6 + k * 1.4, zf(11.6, -13.6 + k * 1.4), 2.6, rng)
    # the woodmen's huts with their stove pipes, a fire, a chopping block, a grindstone, a tool rack
    hut(g, 11.6, -4.2, zf(11.6, -4.2), 90.0, rng, "smoke_hut_a")
    hut(g, 12.2, 2.6, zf(12.2, 2.6), 90.0, rng, "smoke_hut_b", w=3.2, d=2.6)
    fire(g, 7.6, -0.8, zf(7.6, -0.8), rng)
    g.lathe([(0.0, 0.0), (0.32, 0.0), (0.31, 0.55), (0.0, 0.55)], 9, "m_bark_logs", BARK, center=(8.8, -3.0, zf(8.8, -3.0) - 0.05))
    g.push(vg.translate(8.8, -3.0, zf(8.8, -3.0) + 0.5))
    _end_cap(g, 0.31, 0.0, rng, 1, 0.35, 9)
    g.beam((0.0, 0.0, 0.02), (0.25, 0.12, 0.6), 0.03, 0.03, "m_timber_bare", ik.TIMBER, up=(1, 0, 0))          # the axe in the block
    g.box((0.18, 0.06, 0.55), (0.34, 0.1, 0.68), "m_iron", ik.IRON)
    g.pop()
    tool_rack(g, 9.6, -6.3, zf(9.6, -6.3), rng)
    # the felling at the back: stumps, brash, a felled tree on trestles being cross-cut, a stem waiting on the road
    stumps = []
    while len(stumps) < 34:
        x, y = rng.uniform(-14.2, 14.2), rng.uniform(-1.0, 14.2)
        if rx0 - 0.5 < x < rx1 + 0.5 and y < 4.0:
            continue
        if any(math.hypot(x - a, y - b) < 2.2 for a, b in stumps):
            continue
        if math.hypot(x - 12.2, y - 2.6) < 3.0 or math.hypot(x - 7.6, y + 0.8) < 2.0:
            continue
        stumps.append((x, y))
    for (x, y) in stumps:
        stump(g, x, y, zf(x, y), rng.uniform(0.18, 0.32), rng.uniform(0.25, 0.6), rng, fresh=rng.uniform(0.3, 1.0))
    for k in range(9):
        x, y = rng.uniform(-13.5, 13.5), rng.uniform(1.5, 13.5)
        if rx0 - 1 < x < rx1 + 1 and y < 4.5:
            continue
        brash(g, x, y, zf(x, y), rng.uniform(1.0, 1.8), rng.uniform(0.7, 1.2), rng, n=22)
    for k in range(6):                              # a few stumps and brash about the landing too
        x, y = rng.uniform(-14.0, 6.0), rng.uniform(-14.5, -2.0)
        if rx0 - 0.6 < x < rx1 + 0.6 or (-5.0 < x < 3.2 and -14.5 < y < -7.0) or (-15 < x < -9.5 and -15 < y < -7.5):
            continue
        stump(g, x, y, zf(x, y), rng.uniform(0.16, 0.26), rng.uniform(0.2, 0.45), rng, fresh=0.2)
    # a felled spruce lying along the road, limbed, being cross-cut on the ground
    a, b = np.array([-3.4, 11.8, 0.0]), np.array([9.2, 13.4, 0.0])
    a[2] = zf(a[0], a[1]) + 0.32
    b[2] = zf(b[0], b[1]) + 0.18
    log(g, a, b, 0.33, 0.15, rng, segs=9, fresh=1.0)
    for f in np.linspace(0.15, 0.95, 9):             # stubs of lopped branches along the stem
        p = a + (b - a) * f
        ang = rng.uniform(0, 2 * math.pi)
        q = p + np.array([0.0, math.cos(ang) * 0.4, math.sin(ang) * 0.4])
        g.beam(p, q, 0.05, 0.05, "m_bark_logs", BARK, up=(1, 0, 0), taper=0.5)
    m = a + (b - a) * 0.28
    log(g, m + np.array([0.0, 0.0, 0.0]), m + np.array([2.4, 0.3, -0.05]), 0.3, 0.28, rng, segs=9, fresh=1.0, ends=(True, True))
    cut = a + (b - a) * 0.2
    g.beam(cut + np.array([0.0, -0.9, 0.38]), cut + np.array([0.05, 0.9, 0.38]), 0.012, 0.18, "m_zinc", srgb("#8A8C8A"), up=(1, 0, 0))   # the cross-cut saw
    # the anchors: the standing trees round the clearing (the engine plants spruce and pine there), smoke, the gate
    trees = []
    ring = []
    for k in range(9):
        ring.append((-14.4 + k * 3.6 + rng.uniform(-0.6, 0.6), 14.3 + rng.uniform(-0.4, 0.3)))
    for k in range(7):
        ring.append((14.3 + rng.uniform(-0.4, 0.3), 10.5 - k * 3.7 + rng.uniform(-0.6, 0.6)))
    for k in range(6):
        ring.append((-14.3 + rng.uniform(-0.3, 0.4), 10.5 - k * 3.6 + rng.uniform(-0.6, 0.6)))
    ring += [(-10.0, 12.2), (-3.5, 12.6), (12.0, 12.0), (12.4, 7.8), (-12.6, 6.0)]
    for (x, y) in ring:
        if any(math.hypot(x - a_, y - b_) < 1.4 for a_, b_ in stumps):
            continue
        if math.hypot(x - 12.2, y - 2.6) < 2.8 or math.hypot(x - 11.6, y + 4.2) < 2.8:
            continue
        trees.append((x, y))
    for i, (x, y) in enumerate(trees):
        g.anchor(f"tree_{i}", (x, y, zf(x, y)))
    g.anchor("door", (-7.0, -H - 0.5, 0.0))
    g.anchor("loading_a", (-1.2, -10.9, 0.0))
    # weeds, bracken and grass where the floor is not trodden
    pr = random.Random(seed + 11)
    for k in range(46):
        x, y = pr.uniform(-15.0, 15.0), pr.uniform(-15.0, 15.0)
        if rx0 - 0.4 < x < rx1 + 0.4 and y < 3.8:
            continue
        if abs(x - 6.0) < 3.0 and abs(y + 6.5) < 2.5:
            continue
        ik.plant(P, "grass_tuft_a", (x, y, zf(x, y) - 0.02), pr, pr.uniform(0.7, 1.0))
    return {"main": g, "parts": [], "plants": keep_plants(P, H, H, (pile,)), "age": 0.55}


def timber_carriage(g, x, y, z, heading, rng, loaded=True):
    """A horse-drawn timber carriage (a pole wagon): two pairs of big wheels under bolsters, joined by a long reach pole,
    shafts at the front; loaded with three stems chained down, or empty."""
    col = jit(srgb("#6A4A30"), rng, 0.06)
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    for (wy, r) in ((-2.4, 0.62), (2.4, 0.7)):
        for sx in (-1, 1):
            g.push(vg.frame((sx * 0.86, wy, r), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
            more.wheel(g, r, rng, col)
            g.pop()
        g.beam((-0.95, wy, r), (0.95, wy, r), 0.09, 0.09, "m_iron", ik.IRON, up=Z)
        g.box((-0.9, wy - 0.13, r + 0.1), (0.9, wy + 0.13, r + 0.32), "m_timber_bare", jit(ik.TIMBER, rng, 0.06), bevel=True)        # the bolster
        for sx in (-1, 1):
            g.box((sx * 0.85 - 0.05, wy - 0.06, r + 0.32), (sx * 0.85 + 0.05, wy + 0.06, r + 0.75), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))  # stakes
    g.beam((0.0, -2.9, 0.75), (0.0, 3.0, 0.8), 0.12, 0.12, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=Z)                        # the reach
    for sx in (-1, 1):
        g.beam((sx * 0.35, -2.5, 0.72), (sx * 0.42, -4.8, 0.32), 0.07, 0.08, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=Z)     # shafts down
    if loaded:
        for k, (cx, cz, r) in enumerate(((-0.4, 1.3, 0.3), (0.4, 1.3, 0.28), (0.0, 1.78, 0.25))):
            log(g, (cx, -3.6 + k * 0.3, cz), (cx, 4.4 - k * 0.2, cz - 0.02), r, r * 0.8, rng, segs=9, fresh=0.95)
        for wy in (-2.4, 2.4):
            pts = [(-0.75, wy, 1.05), (-0.62, wy, 1.75), (0.0, wy, 2.07), (0.62, wy, 1.75), (0.75, wy, 1.05)]
            ik.rope(g, pts, r=0.018, col=srgb("#3A3632"))
    g.pop()


def saw_bench(g, x, y, z, rng):
    """A rack saw bench: a heavy timber table on legs, a circular blade through its top, a log half through the cut."""
    g.push(vg.translate(x, y, z))
    c = jit(ik.TIMBER, rng, 0.06)
    g.box((-1.8, -0.45, 0.78), (1.8, 0.45, 0.9), "m_timber_bare", c, bevel=True)
    for sx in (-1.6, 1.6):
        for sy in (-0.35, 0.35):
            g.box((sx - 0.08, sy - 0.08, -0.05), (sx + 0.08, sy + 0.08, 0.78), "m_timber_bare", c)
    g.beam((-1.6, 0.0, 0.3), (1.6, 0.0, 0.3), 0.1, 0.1, "m_timber_bare", c, up=Z)
    g.push(vg.frame((-0.6, 0.0, 0.84), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, -0.004), (0.46, -0.004), (0.46, 0.004), (0.0, 0.004)], 24, "m_zinc", srgb("#7C7E7C"))
    g.pop()
    g.box((-0.62, 0.45, 0.5), (-0.58, 0.6, 0.62), "m_iron", ik.IRON)
    log(g, (-1.7, -0.05, 1.12), (0.4, -0.05, 1.12), 0.22, 0.21, rng, segs=8, fresh=1.0)
    g.pop()


def cordwood(g, x, y, z, length, rng):
    """Cordwood (cleft billets cut to length) stacked between end stakes along X, the cut ends to the front and back."""
    n, rows = int(length / 0.22), 5
    for row in range(rows):
        for k in range(n - (row % 2)):
            cx = x - length / 2 + 0.11 + k * 0.22 + (0.11 if row % 2 else 0.0) + rng.uniform(-0.02, 0.02)
            r = rng.uniform(0.07, 0.11)
            zz = z + 0.1 + row * 0.19
            log(g, (cx, y - 0.55, zz), (cx, y + 0.55, zz), r, r, rng, segs=6, fresh=0.6)
    for sx in (-1, 1):
        g.beam((x + sx * (length / 2 + 0.06), y, z - 0.1), (x + sx * (length / 2 + 0.06), y, z + 1.15), 0.07, 0.07, "m_timber_bare", ik.TIMBER, up=(1, 0, 0))


def hut(g, x, y, z, heading, rng, smoke, w=2.8, d=2.2):
    """A woodmen's hut: tarred boards on a sleeper sill, a felt roof, a door ajar, a small window, a stove pipe."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    h, ridge = 2.0, 2.75
    c = jit(ik.TAR, rng, 0.06)
    a, b, cc, dd = (-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2)
    g.box((-w / 2 - 0.05, -d / 2 - 0.05, -0.1), (w / 2 + 0.05, d / 2 + 0.05, 0.12), "m_timber_bare", ik.TIMBER)
    ik.board_wall(g, a, b, 0.12, h, rng, col=c, gaps=((w / 2 - 0.4 - 0.75, w / 2 - 0.4, 0.12, 1.85),))
    ik.board_wall(g, b, cc, 0.12, h, rng, col=c)
    ik.board_wall(g, cc, dd, 0.12, h, rng, col=c, gaps=((0.9, 1.5, 1.0, 1.5),))
    ik.board_wall(g, dd, a, 0.12, h, rng, col=c)
    ik.board_gable(g, b, cc, h, h, ridge, rng, col=c)
    ik.board_gable(g, dd, a, h, h, ridge, rng, col=c)
    # the door ajar, the dark inside, the window
    g.add([(-w / 2 + 0.2, d / 2 - 0.2, 0.12), (w / 2 - 0.2, d / 2 - 0.2, 0.12), (w / 2 - 0.2, d / 2 - 0.2, h - 0.1), (-w / 2 + 0.2, d / 2 - 0.2, h - 0.1)],
          [(3, 2, 1, 0)], "nosnow_interior", (0.025, 0.022, 0.02))
    dx0 = w / 2 - 0.4 - 0.75
    g.push(vg.translate(dx0, -d / 2, 0.12) @ vg.rot_z(-60))
    g.box((0.0, -0.04, 0.0), (0.75, 0.0, 1.73), "m_timber", jit(ik.TAR, rng, 0.06))
    g.pop()
    # the felt roof on its boards, overhanging, battens down the slope
    oh = 0.3
    felt = jit(srgb("#2E2C29"), rng, 0.05)
    for sgn in (-1, 1):
        y0, y1 = sgn * (d / 2 + oh), 0.0
        z0 = h - oh * (ridge - h) / (d / 2)
        q = [(-w / 2 - oh, y0, z0), (w / 2 + oh, y0, z0), (w / 2 + oh, y1, ridge), (-w / 2 - oh, y1, ridge)]
        lo = [(p[0], p[1], p[2] - 0.05) for p in q]
        corners = lo + q
        if sgn > 0:
            corners = [lo[1], lo[0], lo[3], lo[2], q[1], q[0], q[3], q[2]]
        g.hexa(corners, "m_matte", felt)
        for k in range(5):
            xx = -w / 2 - oh + 0.1 + k * (w + 2 * oh - 0.2) / 4
            g.beam((xx, y0, z0 + 0.01), (xx, 0.0, ridge + 0.01), 0.04, 0.03, "m_timber", felt, up=Z)
    # the stove pipe through the roof, its cowl, the smoke
    g.lathe([(0.07, 0.6), (0.07, ridge + 0.7), (0.12, ridge + 0.75), (0.12, ridge + 0.85), (0.0, ridge + 0.85)], 8, "m_iron", srgb("#2A2826"),
            center=(-w / 2 + 0.6, d / 4, 0.0))
    g.anchor(smoke, g.xf((-w / 2 + 0.6, d / 4, ridge + 0.9)))
    g.pop()


def fire(g, x, y, z, rng):
    """The men's fire: a ring of stones, grey ash, a few charred ends, a kettle on an iron crook."""
    for k in range(9):
        a = 2 * math.pi * k / 9
        g.blob((x + 0.6 * math.cos(a), y + 0.6 * math.sin(a), z + 0.06), (0.16, 0.13, 0.1), "m_stone_rubble", jit((0.85, 0.83, 0.8), rng, 0.08),
               seed=rng.randrange(999), detail=1, lump=0.3)
    g.add([(x + 0.5 * math.cos(a), y + 0.5 * math.sin(a), z + 0.03) for a in np.linspace(0, 2 * math.pi, 10, endpoint=False)], [tuple(range(10))],
          "m_matte", srgb("#5A5754"))
    for k in range(3):
        a = rng.uniform(0, 2 * math.pi)
        log(g, (x + 0.1 * math.cos(a), y + 0.1 * math.sin(a), z + 0.08), (x + 0.5 * math.cos(a), y + 0.5 * math.sin(a), z + 0.1), 0.05, 0.05, rng, segs=6,
            fresh=0.0, bark=srgb("#2A2624"))
    g.beam((x - 0.5, y, z), (x - 0.15, y, z + 1.0), 0.03, 0.03, "m_iron", ik.IRON, up=(0, 1, 0))
    g.lathe([(0.0, 0.0), (0.13, 0.02), (0.14, 0.14), (0.07, 0.2), (0.0, 0.2)], 10, "m_iron", srgb("#2A2826"), center=(x - 0.05, y, z + 0.62))
    g.anchor("smoke_fire", (x, y, z + 0.2))


def tool_rack(g, x, y, z, rng):
    """Axes, a cross-cut saw and peaveys leaning on a rail between two posts."""
    for sx in (-0.9, 0.9):
        g.beam((x + sx, y, z - 0.1), (x + sx, y, z + 1.3), 0.08, 0.08, "m_timber_bare", ik.TIMBER, up=(1, 0, 0))
    g.beam((x - 1.0, y, z + 1.1), (x + 1.0, y, z + 1.1), 0.07, 0.07, "m_timber_bare", ik.TIMBER, up=Z)
    for k in range(5):
        xx = x - 0.7 + k * 0.35
        g.beam((xx + 0.05, y - 0.45, z + 0.02), (xx, y - 0.05, z + 1.12), 0.03, 0.03, "m_timber_bare", jit(srgb("#9A8462"), rng, 0.08), up=(1, 0, 0))
        if k % 2 == 0:
            g.box((xx - 0.02, y - 0.47, z), (xx + 0.12, y - 0.43, z + 0.14), "m_iron", ik.IRON)


# ---------------------------------------------------------------- the sawmill

mats.SLOTS.setdefault("m_paving_earth", dict(tex="earth_path", world="earth_path", tile=3.0, rough=(0.92, -0.04, 0.03), flat=srgb("#6A5C4A"), normal=1.0))


def board_stack(g, x, y, z, L, W, H, rng, along="x", roofed=True, fresh=0.7, straps="battens"):
    """Sawn boards stacked to dry: every layer on stickers across it, so the stack is striped with shadow; heavy bearers on
    blocks; the top layers shorter and set back (the stack is being taken down from one end), so no two stacks share a
    silhouette; end battens and a lashing (1890) or steel straps (a modern pack); a roof of old boards, or none."""
    if along == "y":
        g.push(vg.translate(x, y, z) @ vg.rot_z(90))
    else:
        g.push(vg.translate(x, y, z))
    new = jit(srgb("#B89C74"), rng, 0.05)
    old = jit(srgb("#8C8478"), rng, 0.05)
    c = tuple(new[i] * fresh + old[i] * (1 - fresh) for i in range(3))
    zb = 0.24
    for s_ in np.linspace(-L / 2 + 0.3, L / 2 - 0.3, 4):                       # bearers on blocks, sticking out either side
        for sy in (-1, 1):
            g.box((s_ - 0.13, sy * (W / 2 + 0.1) - 0.13, -0.1), (s_ + 0.13, sy * (W / 2 + 0.1) + 0.13, 0.06), "m_stone_concrete", jit((0.7, 0.69, 0.66), rng, 0.06))
        g.box((s_ - 0.08, -W / 2 - 0.32, 0.06), (s_ + 0.08, W / 2 + 0.32, zb), "m_timber_bare", jit(ik.TIMBER, rng, 0.06), skip=("z0",))
    th, gap = 0.045, 0.028
    n = int((H - zb) / (th + gap))
    n_full = max(4, n - rng.randint(2, 6))           # layers at full length; the rest step back from one end
    cut_end = rng.choice((-1, 1))
    zz = zb
    zfull = zb
    for k in range(n):
        if k < n_full:
            l0, l1 = -L / 2 + rng.uniform(-0.05, 0.05), L / 2 + rng.uniform(-0.05, 0.05)
        else:
            short = L * (0.25 + 0.18 * (k - n_full + 1)) * rng.uniform(0.8, 1.15)
            l0, l1 = (-L / 2 + short, L / 2) if cut_end < 0 else (-L / 2, L / 2 - short)
            if l1 - l0 < 0.8:
                break
        w0, w1 = -W / 2 + rng.uniform(-0.03, 0.03), W / 2 + rng.uniform(-0.03, 0.03)
        if k >= n_full and rng.random() < 0.4:         # a part layer: a few boards gone
            w1 = w0 + (w1 - w0) * rng.uniform(0.4, 0.8)
        g.box((l0, w0, zz), (l1, w1, zz + th), "m_timber_new", jit(c, rng, 0.05), skip=("z0",))
        zz += th
        if k < n - 1:
            for s_ in np.arange(-L / 2 + 0.15, L / 2 - 0.1, 0.9):
                if l0 + 0.05 < s_ < l1 - 0.05:
                    g.box((s_ - 0.02, w0 + 0.02, zz), (s_ + 0.02, w1 - 0.02, zz + gap), "m_timber_bare", jit(ik.TIMBER, rng, 0.08), skip=("z0", "z1"))
            zz += gap
        if k == n_full - 1:
            zfull = zz
    for sgn in (-1, 1):                             # the plank ends of the full-length layers, stickered, as photographed
        xe = sgn * (L / 2 + 0.06)
        q = [(xe, -W / 2, zb), (xe, W / 2, zb), (xe, W / 2, zfull), (xe, -W / 2, zfull)]
        g.add(q if sgn > 0 else q[::-1], [(0, 1, 2, 3)], "m_timber_stackend", (0.75 + 0.25 * fresh,) * 3, uvoff=(rng.uniform(0, 3), rng.uniform(0, 3)))
    if straps == "steel":                           # a mill pack: steel bands round it at intervals
        for s_ in np.linspace(-L / 2 + 0.5, L / 2 - 0.5, 3):
            for (lo, hi) in (((s_ - 0.016, -W / 2 - 0.02, zb), (s_ + 0.016, -W / 2 - 0.005, zfull + 0.01)),
                             ((s_ - 0.016, W / 2 + 0.005, zb), (s_ + 0.016, W / 2 + 0.02, zfull + 0.01)),
                             ((s_ - 0.016, -W / 2 - 0.02, zfull), (s_ + 0.016, W / 2 + 0.02, zfull + 0.012))):
                g.box(lo, hi, "m_zinc", srgb("#6E7072"))
    else:                                           # end battens nailed up the stack, a rope lashing over the top
        for sgn in (-1, 1):
            for sy in (-0.3, 0.3):
                g.box((sgn * (L / 2 + 0.07) - 0.025, sy * W - 0.04, zb - 0.05), (sgn * (L / 2 + 0.07) + 0.025, sy * W + 0.04, zfull + 0.12),
                      "m_timber_bare", jit(ik.TIMBER, rng, 0.08))
    if roofed:
        rl = (L + 0.3) / 3
        for sgn in (-1, 1):
            for j in range(3):
                x0_ = -L / 2 - 0.15 + j * rl
                if rng.random() < 0.15:
                    continue                        # one board blown off
                lo = [(x0_, sgn * (W / 2 + 0.15), zz + 0.02), (x0_ + rl + 0.05, sgn * (W / 2 + 0.15), zz + 0.02), (x0_ + rl + 0.05, 0.0, zz + 0.2),
                      (x0_, 0.0, zz + 0.2)]
                hi_ = [(p_[0], p_[1], p_[2] + 0.03) for p_ in lo]
                cs = lo + hi_ if sgn < 0 else [lo[1], lo[0], lo[3], lo[2], hi_[1], hi_[0], hi_[3], hi_[2]]
                g.hexa(cs, "m_timber_bare", jit((0.62, 0.6, 0.57), rng, 0.08))
        log(g, (-L / 2 + 0.3, 0.0, zz + 0.33), (L / 2 - 0.4, 0.05, zz + 0.33), 0.09, 0.08, rng, segs=6, fresh=0.2)
        if straps != "steel":
            for s_ in (-L / 4, L / 4):
                ik.rope(g, [(s_, -W / 2 - 0.2, zfull - 0.3), (s_, -W / 2 - 0.16, zz + 0.05), (s_, 0.0, zz + 0.25), (s_, W / 2 + 0.16, zz + 0.05),
                            (s_, W / 2 + 0.2, zfull - 0.3)], r=0.012, col=srgb("#6A5E4C"))
    g.pop()
    return z + zz


def slab_pile(g, x, y, z, rng, n=26, L=3.2):
    """Slabs: the bark-edged first cuts off every log, thrown in a heap for firewood."""
    for k in range(n):
        a = math.radians(rng.uniform(-14, 14))
        cx, cy = x + rng.uniform(-0.5, 0.5), y + rng.uniform(-0.6, 0.6)
        zz = z + 0.06 + (k // 6) * 0.07 + rng.uniform(0, 0.04)
        d = np.array([math.cos(a), math.sin(a), 0.0]) * L / 2
        p0, p1 = np.array([cx, cy, zz]) - d, np.array([cx, cy, zz]) + d
        g.beam(p0, p1, rng.uniform(0.16, 0.28), 0.06, "m_bark_logs", jit(BARK, rng, 0.12), up=(rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), 1.0), taper=0.8)


def gantry(g, x, y0, y1, rng, hook=(0.0, 2.6)):
    """A travelling gantry crane of timber over the log yard: an A-frame of raking legs each side on a sill with wheels on
    its own rail, a trussed girder across, a crab with a chain and a log in its dogs."""
    c = jit(ik.TIMBER, rng, 0.06)
    zt = 6.2
    for yy in (y0, y1):
        g.box((x - 1.6, yy - 0.15, 0.22), (x + 1.6, yy + 0.15, 0.48), "m_timber_bare", c, bevel=True)
        for sx in (-1, 1):
            ik.wheel(g, (x + sx * 1.2, yy, 0.27), 0.22, rng, axis="y", col=srgb("#2A2826"))
            g.beam((x + sx * 1.35, yy, 0.45), (x + sx * 0.15, yy, zt), 0.24, 0.24, "m_timber_bare", c, up=(0, 1, 0))
        g.beam((x - 0.9, yy, 2.4), (x + 0.9, yy, 2.4), 0.14, 0.18, "m_timber_bare", c, up=Z)
    for zz in (zt, zt + 0.9):
        g.beam((x, y0 - 0.4, zz), (x, y1 + 0.4, zz), 0.28, 0.3, "m_timber_bare", c, up=Z)
    n = 6
    for k in range(n):
        ya, yb = y0 + (y1 - y0) * k / n, y0 + (y1 - y0) * (k + 1) / n
        g.beam((x, ya, zt + 0.15), (x, yb, zt + 0.75), 0.12, 0.12, "m_timber_bare", c, up=(1, 0, 0))
    for yy in np.linspace(y0, y1, n + 1):
        g.beam((x, yy, zt + 0.1), (x, yy, zt + 0.8), 0.1, 0.1, "m_iron", ik.IRON, up=(1, 0, 0))
    cy = y0 + (y1 - y0) * 0.55
    g.box((x - 0.45, cy - 0.4, zt - 0.55), (x + 0.45, cy + 0.4, zt - 0.14), "m_iron", jit(ik.OXIDE, rng, 0.06), bevel=True)
    ik.rope(g, [(x, cy, zt - 0.55), (x, cy, hook[1] + 0.6)], r=0.02, col=srgb("#2A2826"))
    ik.rope(g, [(x - 0.7, cy, hook[1] + 0.25), (x, cy, hook[1] + 0.6), (x + 0.7, cy, hook[1] + 0.25)], r=0.018, col=srgb("#2A2826"))
    log(g, (x - 2.8, cy, hook[1]), (x + 2.6, cy, hook[1] + 0.05), 0.3, 0.26, rng, segs=9, fresh=0.85)


def build_sawmill(seed=1891):
    """industry_sawmill_1890_a: a country steam sawmill of about 1890 on 3 x 3 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    H = 11.45
    P = []
    sx0, sx1, sy0, sy1, sz = -10.4, 2.6, -2.6, 4.0, 4.2        # the saw shed
    ex0, ex1, ey0, ey1, ez = 2.6, 10.6, -2.6, 4.6, 5.4         # the engine and boiler house

    pad = ik.Pad(-H, H, -H, H, z=0.05, step=0.6, seed=seed, relief=0.04, water=(0.45, 0.4, 0.33))
    pad.hole(ex0 + 0.1, ey0 + 0.1, ex1 - 0.1, ey1 - 0.1)
    pad.hole(-10.4, -10.7, -3.2, -4.8)

    def dust(X, Y):                                 # sawdust trodden into the earth round the shed and the heap
        d = np.hypot((X - (-3.0)) / 9.0, (Y - (-1.5)) / 5.5)
        k = ik.smooth(1.2 - d)
        return np.stack([1.0 + 0.32 * k, 1.0 + 0.24 * k, 1.0 + 0.1 * k], 1)
    pad.tints.append(dust)
    for (cx, cy, rx, ry) in ((6.8, -8.6, 1.0, 0.6), (-6.0, 9.8, 1.2, 0.5), (8.6, -3.8, 0.6, 0.5)):
        pad.dip(cx, cy, rx, ry, 0.08)
    for sx in (-0.7, 0.7):
        pad.rut((7.0 + sx, -H), (7.0 + sx, -3.4), hw=0.24, depth=0.05)
    pad.build(g, "m_paving_earth", (0.82, 0.78, 0.72), var=0.2, wet=0.5)
    zf = pad.height

    # ---- the saw shed: posts and braces, a slate roof, boarded at the back and up the gables, open to the yard
    c = jit(ik.TIMBER, rng, 0.05)
    xs = np.linspace(sx0 + 0.15, sx1 - 0.15, 6)
    for x in xs:
        for (y, side) in ((sy0 + 0.15, -1), (sy1 - 0.15, 1)):
            g.box((x - 0.13, y - 0.13, -0.15), (x + 0.13, y + 0.13, sz - 0.12), "m_timber_bare", c, skip=("z0",))
            g.lathe([(0.0, -0.05), (0.24, -0.05), (0.22, 0.25), (0.0, 0.25)], 6, "m_stone_rubble", (0.8, 0.78, 0.75), center=(x, y, -0.05))   # pad stones
        g.beam((x, sy0, sz - 0.12), (x, sy1, sz - 0.12), 0.18, 0.24, "m_timber_bare", c, up=Z)            # tie beam
        for (y, sgn) in ((sy0 + 0.15, 1), (sy1 - 0.15, -1)):
            g.beam((x, y, sz - 1.1), (x, y + sgn * 0.95, sz - 0.24), 0.1, 0.12, "m_timber_bare", c, up=(1, 0, 0))   # knee braces
        g.beam((x, (sy0 + sy1) / 2, sz), (x, (sy0 + sy1) / 2, sz + 1.6), 0.12, 0.14, "m_timber_bare", c, up=(1, 0, 0))   # king post
    for y in (sy0 + 0.15, sy1 - 0.15):
        g.beam((sx0, y, sz - 0.1), (sx1, y, sz - 0.1), 0.2, 0.2, "m_timber_bare", c, up=Z)               # wall plates
    ik.board_wall(g, (sx1 - 0.25, sy1 - 0.02), (sx0 + 0.25, sy1 - 0.02), 0.3, sz - 0.2, rng, slot="m_timber", col=jit(ik.TAR, rng, 0.05))
    zr = sz + (sy1 - sy0) / 2 * math.tan(math.radians(28))
    for (xa, ya, xb, yb) in ((sx0 + 0.02, sy1, sx0 + 0.02, sy0), (sx1 - 0.02, sy0, sx1 - 0.02, sy1)):
        ik.board_gable(g, (xa, ya), (xb, yb), sz - 1.2, sz, zr - 0.05, rng, slot="m_timber", col=jit(ik.TAR, rng, 0.05))
    tk.course_roof(g, sx0, sx1, sy0, sy1, sz, 28.0, rng, col=(0.84, 0.84, 0.88), oh=0.45, verge=0.3)
    # inside: the rack bench with a log on its carriage, the saw, line shafting from the engine house, belts
    by = 0.6
    for yy in (by - 0.45, by + 0.45):
        g.box((-9.6, yy - 0.08, 0.02), (1.6, yy + 0.08, 0.32), "m_timber_bare", c)
        g.box((-9.6, yy - 0.04, 0.32), (1.6, yy + 0.04, 0.38), "m_iron", ik.IRON)
    g.box((-7.6, by - 0.6, 0.38), (-3.9, by + 0.6, 0.62), "m_timber_bare", jit(ik.TIMBER, rng, 0.06), bevel=True)   # the carriage
    log(g, (-7.9, by - 0.1, 1.0), (-3.4, by - 0.1, 1.0), 0.36, 0.32, rng, segs=10, fresh=1.0)
    g.push(vg.frame((-2.2, by - 0.15, 0.85), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, -0.005), (0.72, -0.005), (0.72, 0.005), (0.0, 0.005)], 28, "m_zinc", srgb("#7E807E"))
    g.pop()
    g.box((-2.95, by - 0.7, 0.02), (-1.45, by + 0.4, 0.78), "m_iron", jit(ik.IRON, rng, 0.05), bevel=True)            # saw frame
    g.box((-0.5, by - 0.9, 0.38), (1.4, by + 0.9, 0.5), "m_timber_new", jit(srgb("#B89C74"), rng, 0.05))                # sawn boards coming off
    shaft_y = 1.6
    g.beam((sx1 + 0.2, shaft_y, 3.55), (-6.0, shaft_y, 3.55), 0.07, 0.07, "m_iron", ik.IRON, up=Z)
    for xx in (1.8, -2.2, -5.4):
        g.push(vg.frame((xx, shaft_y, 3.55), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.32, -0.09), (0.36, -0.09), (0.36, 0.09), (0.32, 0.09)], 14, "m_iron", ik.IRON, cap_ends=False)
        g.pop()
        g.beam((xx, shaft_y - 0.12, sz - 0.12), (xx, shaft_y - 0.12, 3.7), 0.1, 0.1, "m_iron", ik.IRON, up=(1, 0, 0))     # hanger
    g.beam((-2.2, shaft_y - 0.35, 3.4), (-2.2, by - 0.15, 1.0), 0.16, 0.01, "m_matte", srgb("#3A2E24"), up=(1, 0, 0))
    g.beam((-2.2, shaft_y + 0.3, 3.45), (-2.2, by + 0.2, 0.95), 0.16, 0.01, "m_matte", srgb("#3A2E24"), up=(1, 0, 0))

    # ---- the engine and boiler house: brick, a slate roof gabled to the yard, arched windows, a chimney behind
    roofp = rf.ridge_piece(ex0, ex1, ey0, ey1, ez, 32.0, "y", (0.0, 0.0), oh=0.25, verge=(0.22, 0.22), verge_kind=("plain", "plain"), sag=0.05, seed=seed + 1)
    esh = pt.Shell(ex0, ey0, ex1, ey1, -0.2, roofp.z_ridge)
    edoor = esh.opening(0, 5.6, 2.2, 0.0, 2.9, arch="seg", rise=0.3, arch_n=10, reveal=0.3)
    ewin = [esh.opening(0, 2.0, 1.1, 1.3, 2.6, arch="seg", rise=0.18, arch_n=10, reveal=0.3)]
    ewin += [esh.opening(1, s, 1.1, 1.3, 2.6, arch="seg", rise=0.18, arch_n=10, reveal=0.3) for s in (1.9, 5.2)]
    egable = esh.opening(0, 4.0, 0.8, ez + 0.5, 1.0, arch="round", arch_n=8, reveal=0.25)
    esh.build(g, ("m_brick_red", (0.9, 0.86, 0.83)), clip=roofp.wall_clip(), walls=(0, 1, 2), zsplit=[0.6, ez], uvoff=(rng.uniform(0, 2), 0),
              shade=lambda v: (0.76 + 0.24 * min(max(v[2] / 1.5, 0), 1)) * (1.0 - 0.15 * min(max((v[2] - 4.0) / 3.0, 0), 1)), cell=2.5, bevel=False)
    for f in ewin:
        g.push(f)
        ik.arched_window(g, 1.1, 2.6, 0.18, rng, nx=3, nz=5, broken=0.06)
        g.pop()
    g.push(egable)
    g.add([(-0.4, 0.3, 0.0), (0.4, 0.3, 0.0), (0.4, 0.3, 1.4), (-0.4, 0.3, 1.4)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.03, 0.03))
    for k in range(5):
        g.box((-0.4, 0.1 + k * 0.01, 0.15 + k * 0.2), (0.4, 0.14 + k * 0.01, 0.22 + k * 0.2), "m_timber", jit(ik.TAR, rng, 0.05))   # louvres
    g.pop()
    g.push(edoor)
    g.add([(-1.2, 3.5, -0.05), (1.2, 3.5, -0.05), (1.2, 3.5, 3.3), (-1.2, 3.5, 3.3)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.025, 0.02))
    more._big_door(g, 2.2, 2.9, rng, (0.55, 0.5, 0.45), open_deg=(0, 80))
    g.box((-0.5, 2.6, 0.7), (-0.1, 2.64, 1.0), "emit_hearth", (1, 1, 1))
    g.anchor("light_firing", g.xf((-0.3, 2.4, 0.85)))
    g.pop()
    tk.course_roof_y(g, ex0, ex1, ey0, ey1, ez, 32.0, rng, col=(0.8, 0.8, 0.84), oh=0.25, verge=0.2)
    ik.round_chimney(g, 8.6, 8.2, 0.0, 19.0, 0.85, 0.55, rng, name="chimney_a", plinth=2.6)
    g.box((7.4, 4.6, 0.0), (9.8, 6.9, 0.9), "m_brick_red", (0.82, 0.76, 0.72), uvoff=(rng.uniform(0, 2), 0))           # the flue to the stack
    zr_at = ez + (4.4 - ex0) * math.tan(math.radians(32.0))         # the exhaust pipe through the slope, up past the ridge
    g.anchor("steam_a", (4.4, 1.0, roofp.z_ridge + 0.9))
    ik.pipe(g, [(4.4, 1.0, zr_at - 0.3), (4.4, 1.0, roofp.z_ridge + 0.8)], 0.07, srgb("#2A2826"))

    # ---- the log yard behind: logs on skids, the gantry over them on its rails
    for yy in (5.2, 10.9):
        g.box((-11.0, yy - 0.12, zf(-5, yy) - 0.05), (1.6, yy + 0.12, zf(-5, yy) + 0.08), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))
        g.box((-11.0, yy - 0.04, zf(-5, yy) + 0.08), (1.6, yy + 0.04, zf(-5, yy) + 0.15), "m_iron", ik.IRON)
    for (x0_, n) in ((-10.6, 7), (-2.6, 6)):
        for xx in (x0_ + 0.4, x0_ + 3.4):
            log(g, (xx, 5.8, zf(xx, 6) + 0.1), (xx, 10.4, zf(xx, 10) + 0.12), 0.12, 0.12, rng, segs=6, fresh=0.2)
        for k in range(n):
            r = rng.uniform(0.24, 0.36)
            xx = x0_ + 0.25 + (k % 5) * 0.75
            zz = zf(xx, 8.0) + 0.22 + r + (k // 5) * 0.5
            log(g, (xx - 0.4 + (k // 5) * 0.35, 5.6 + rng.uniform(0, 0.3), zz), (xx + rng.uniform(-0.2, 0.2), 10.6 - rng.uniform(0, 0.4), zz), r, r * 0.85,
                rng, segs=9, fresh=0.6)
    gantry(g, -6.4, 5.2, 10.9, rng, hook=(0.0, 2.7))
    timber_carriage(g, 4.4, 8.6, zf(4.4, 8.6), 90.0, rng, loaded=True)          # a load of stems just in from the woods
    for k in range(2):                              # logs rolled off by the shed, waiting for the bench
        r = rng.uniform(0.26, 0.32)
        log(g, (-10.0 + k * 0.1, -3.2 - k * 0.62, zf(-9.0, -3.4) + r), (-5.4 + rng.uniform(-0.3, 0.3), -3.25 - k * 0.62, zf(-6, -3.4) + r), r, r * 0.86, rng,
            segs=9, fresh=0.7)

    # ---- the yard in front: boards drying in stacks, the sawdust heap, slabs, a cart loading, the gate
    # the timber yard deck where the engine stacks the sawn timber (pile_timber_*), on a levelled bed of cinders
    deck = ik.Pad(-11.0, -2.6, -11.3, -4.2, z=0.07, step=0.5, seed=seed + 3, relief=0.005, water=(0.45, 0.4, 0.33))
    deck.build(g, "m_paving_cinder", (0.9, 0.88, 0.84), var=0.12, wet=0.4)
    pile = pile_anchors(g, "timber", (-9.4, -7.0, -4.6), (-9.4, -6.0), deck.height)
    board_stack(g, 1.7, -9.4, zf(1.7, -9.4) - 0.04, 3.2, 1.3, 1.6, rng, fresh=0.6)
    ik.heap(g, -0.9, -4.3, 1.7, 1.2, 1.0, "m_paving_sawdust", (1.0, 0.97, 0.92), seed=seed + 7, base=zf(-0.9, -4.3) - 0.1, rings=8, segs=28, rough=0.1)
    slab_pile(g, 2.2, -6.6, zf(2.2, -6.6), rng)
    g.push(vg.translate(7.0, -7.4, zf(7.0, -7.4) - 0.03))
    more.cart(g, 0.0, 0.0, rng, col=jit(srgb("#3D4A3E"), rng, 0.06))
    for k in range(6):
        g.box((-0.55 + rng.uniform(-0.03, 0.03), -1.6 + k * 0.01, 0.8 + k * 0.05), (0.55, 1.5 - k * 0.01, 0.84 + k * 0.05), "m_timber_new",
              jit(srgb("#B49A74"), rng, 0.05))
    g.pop()
    for k in range(3):                              # sawn baulks by the engine house
        log(g, (3.6 + k * 0.55, -4.0, zf(3.6, -4.0) + 0.16), (3.6 + k * 0.55, -8.8, zf(3.6, -8.8) + 0.16), 0.16, 0.16, rng, segs=4, fresh=0.7)
    ik.rails_fence(g, [(-H + 0.15, -H + 0.2), (4.6, -H + 0.2)], rng, h=1.1)
    ik.rails_fence(g, [(9.4, -H + 0.2), (H - 0.15, -H + 0.2), (H - 0.15, 3.0)], rng, h=1.1)
    for gx, ang in ((4.8, 72), (9.2, 106)):         # both leaves swung open into the yard
        g.beam((gx, -H + 0.2, -0.15), (gx, -H + 0.2, 1.5), 0.18, 0.18, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=(1, 0, 0))
        g.push(vg.translate(gx, -H + 0.2, 0.15) @ vg.rot_z(ang))
        for zz in (0.25, 0.65, 1.05):
            g.box((0.1, -0.03, zz), (2.1, 0.03, zz + 0.1), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))
        g.beam((0.1, 0.0, 0.25), (2.1, 0.0, 1.15), 0.05, 0.08, "m_timber_bare", ik.TIMBER, up=(0, 1, 0))
        g.pop()
    g.anchor("door", (7.0, -H - 0.5, 0.0))
    pr = random.Random(seed + 11)
    ik.weeds_along(P, (-H + 0.3, -H + 0.45), (4.4, -H + 0.45), pr, zf, every=1.4, off=(0.0, 0.2), side=-1, big=0.0, skip=0.4)
    ik.weeds_along(P, (H - 0.4, -H + 0.5), (H - 0.4, 3.0), pr, zf, every=1.4, off=(0.0, 0.2), side=-1, big=0.0, skip=0.4)
    ik.weeds_along(P, (-H + 0.3, 11.1), (2.0, 11.1), pr, zf, every=1.2, off=(0.0, 0.2), side=1, big=0.0, skip=0.35)
    return {"main": g, "parts": [], "plants": keep_plants(P, H, H, (pile,)), "age": 0.65}


# ---------------------------------------------------------------- the paper mill

def rick(g, x, y, z, L, D, H, rng, fresh=0.6):
    """Pulpwood bolts (short lengths of spruce) stacked in a long rick along X, the cut ends showing on both long faces:
    a body of bark, each long face the photographed face of a log pile (m_timber_logstack) set just proud, bolts on top."""
    g.box((x - L / 2, y - D / 2, z - 0.05), (x + L / 2, y + D / 2, z + H), "m_bark_logs", jit((0.55, 0.52, 0.5), rng, 0.08), skip=("z0",))
    k = rng.uniform(0.85, 1.05)
    for sgn in (-1, 1):                             # the cut ends: the photographed face of a log pile, scaled to pulpwood
        yy = y + sgn * (D / 2 + 0.006)
        q = [(x - L / 2 + 0.02, yy, z + 0.02), (x + L / 2 - 0.02, yy, z + 0.02), (x + L / 2 - 0.02, yy, z + H - 0.02), (x - L / 2 + 0.02, yy, z + H - 0.02)]
        g.add(q if sgn < 0 else q[::-1], [(0, 1, 2, 3)], "m_timber_logstack", (k * (0.85 + 0.15 * fresh),) * 3, uvoff=(rng.uniform(0, 4), rng.uniform(0, 4)))
    for k in range(int(L / 1.2)):                   # bolts thrown on the top
        xx = x - L / 2 + 0.6 + k * 1.2 + rng.uniform(-0.3, 0.3)
        r = rng.uniform(0.08, 0.12)
        log(g, (xx, y - D / 2 + 0.05, z + H + r), (xx + rng.uniform(-0.2, 0.2), y + D / 2 - 0.05, z + H + r), r, r, rng, segs=6, fresh=fresh)


def bale_stack(g, x, y, z, nx, ny, nz, rng, col=None, w=0.9, d=0.7, h=0.6):
    """Bales (rags or dry pulp) in hessian with iron bands, stacked a little out of true."""
    col = col or srgb("#8A7A62")
    for k in range(nz):
        for i in range(nx - (k > 0)):
            for j in range(ny):
                bx = x + (i + 0.5 * (k > 0)) * (w + 0.04) + rng.uniform(-0.04, 0.04)
                by = y + j * (d + 0.04) + rng.uniform(-0.04, 0.04)
                bz = z + k * h
                g.push(vg.translate(bx, by, bz) @ vg.rot_z(rng.uniform(-4, 4)))
                g.box((-w / 2, -d / 2, 0.0), (w / 2, d / 2, h - 0.02), "m_matte", jit(col, rng, 0.08), bevel=True)
                for q in (-0.25, 0.25):
                    g.box((-w / 2 - 0.006, q * d - 0.012, 0.0), (w / 2 + 0.006, q * d + 0.012, h - 0.015), "m_iron", ik.IRON, skip=("z0",))
                g.pop()


def build_papermill(seed=1892):
    """industry_papermill_1890_a: a brick paper mill of about 1890 on 4 x 4 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    H = 15.45
    P = []
    fx0, fx1, fy0, fy1, fz = -15.0, -6.0, -12.5, -2.5, 10.4       # finishing house, three storeys
    mx0, mx1, my0, my1, mz = -6.0, 10.0, -2.5, 7.5, 7.2           # machine house
    bx0, bx1, by0, by1, bz = 10.0, 15.0, -2.5, 5.5, 6.2           # boiler house
    pad = ik.Pad(-H, H, -H, H, z=0.1, step=0.6, seed=seed, relief=0.03, water=(0.38, 0.38, 0.4))
    for (a0, b0, a1, b1) in ((fx0, fy0, fx1, fy1), (mx0, my0, mx1, my1), (bx0, by0, bx1, by1)):
        pad.hole(a0 + 0.1, b0 + 0.1, a1 - 0.1, b1 - 0.1)
    pad.hole(2.1, -14.7, 9.5, -8.65)
    for (cx, cy, rx, ry) in ((-2.8, -9.0, 0.8, 1.2), (3.0, 9.6, 1.4, 0.6), (13.6, -6.0, 0.7, 0.9)):
        pad.dip(cx, cy, rx, ry, 0.08)
    for sx in (-0.7, 0.7):
        pad.rut((-2.8 + sx, -H), (-2.8 + sx, -3.2), hw=0.22, depth=0.04)
    pad.build(g, "m_paving_cinder", (0.86, 0.84, 0.81), var=0.2, wet=0.5)
    zf = pad.height
    tk.lane(g, -5.4, -H, -0.2, -2.7, rng, slot="m_paving_setts", col=(0.86, 0.84, 0.8), z=0.14, seed=seed + 1, puddles=1)
    soot = lambda v: (0.76 + 0.24 * min(max(v[2] / 1.5, 0), 1)) * (1.0 - 0.18 * min(max((v[2] - 5.0) / 4.0, 0), 1))

    # ---- the machine house: a long brick hall, round-headed windows, a louvred ridge and ventilators steaming
    mr = rf.ridge_piece(mx0, mx1, my0, my1, mz, 28.0, "x", (0.0, 0.0), oh=0.3, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.04, seed=seed + 1)
    msh = pt.Shell(mx0, my0, mx1, my1, -0.2, mr.z_ridge)
    mw = [msh.opening(0, s, 1.4, 1.5, 4.0, arch="round", arch_n=10, reveal=0.35) for s in (1.7, 4.1, 6.5, 8.9, 11.3, 13.7)]
    mw += [msh.opening(2, s, 1.4, 1.5, 4.0, arch="round", arch_n=10, reveal=0.35) for s in (2.0, 5.6, 9.2, 12.8)]
    mdoor = msh.opening(0, 15.1, 1.6, 0.0, 2.7, arch="seg", rise=0.25, arch_n=10, reveal=0.35)
    mdoor2 = msh.opening(3, 5.0, 3.2, 0.0, 3.6, arch="seg", rise=0.35, arch_n=10, reveal=0.4)
    msh.build(g, ("m_brick_red", (0.88, 0.82, 0.78)), clip=mr.wall_clip(), zsplit=[0.8, mz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.5, bevel=False)
    pt.band(g, msh, 0.8, 0.12, 0.05, "m_ashlar_trim", ik.STONE_GREY, walls=(0, 2), bevel=False)
    for f in mw:
        g.push(f)
        ik.arched_window(g, 1.4, 4.0, 0.7, rng, nx=3, nz=6, broken=0.05, brick_slot="m_brick_buff")
        g.pop()
    g.push(mdoor)
    pt.door(g, 1.6, 2.6, rng, col=jit(srgb("#3A3A30"), rng, 0.05), frame_col=jit(srgb("#3A3A30"), rng, 0.05), planks=True, steps=0, worn=0.4)
    g.pop()
    g.push(mdoor2)
    g.add([(-1.7, 4.0, -0.05), (1.7, 4.0, -0.05), (1.7, 4.0, 4.0), (-1.7, 4.0, 4.0)], [(0, 1, 2, 3)], "nosnow_interior", (0.035, 0.03, 0.026))
    more._big_door(g, 3.2, 3.6, rng, (0.5, 0.46, 0.42), open_deg=(0, 85))
    g.pop()
    tk.course_roof(g, mx0, mx1, my0, my1, mz, 28.0, rng, col=(0.8, 0.8, 0.84), oh=0.3, verge=0.2)
    zr = mr.z_ridge
    cy = (my0 + my1) / 2
    g.box((mx0 + 1.2, cy - 0.7, zr - 0.25), (mx1 - 1.2, cy + 0.7, zr + 0.85), "nosnow_interior", (0.03, 0.03, 0.03), skip=("z0",))
    for k in range(int((mx1 - mx0 - 2.4) / 0.36)):
        x = mx0 + 1.3 + k * 0.36
        for sy in (-1, 1):
            g.beam((x, cy + sy * 0.72, zr - 0.1), (x, cy + sy * 0.72, zr + 0.8), 0.04, 0.2, "m_timber", jit(ik.TAR, rng, 0.05), up=(0, sy * 0.5, 0.85))
    tk.course_roof(g, mx0 + 1.0, mx1 - 1.0, cy - 1.0, cy + 1.0, zr + 0.85, 26.0, rng, col=(0.72, 0.72, 0.76), oh=0.15, verge=0.12)
    for i, x in enumerate((mx0 + 3.2, mx0 + 8.0, mx0 + 12.8)):
        g.anchor(f"steam_{'abc'[i]}", (x, cy, zr + 1.6))
    # ---- the finishing house: three storeys, sash windows, a hoist door, slate roof
    fr_ = rf.ridge_piece(fx0, fx1, fy0, fy1, fz, 32.0, "y", (0.0, 0.0), oh=0.25, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.04, seed=seed + 2)
    fsh = pt.Shell(fx0, fy0, fx1, fy1, -0.2, fr_.z_ridge)
    fl = [0.0, 3.6, 7.0]
    fwin = []
    for k_, L_ in ((0, fx1 - fx0), (1, fy1 - fy0), (3, fy1 - fy0)):
        n_ = 3 if k_ == 0 else 3
        for i in range(n_):
            s_ = (i + 0.5) * L_ / n_
            if k_ == 0 and i == 1:
                continue
            for zz in fl:
                fwin.append((k_, sh_ := fsh.opening(k_, s_, 1.1, zz + 1.0, 1.9, arch="seg", rise=0.12, arch_n=8, reveal=0.24)))
    hoist = [fsh.opening(0, (fx1 - fx0) / 2, 1.5, zz + (0.0 if zz == 0.0 else 0.2), 2.4 if zz == 0.0 else 2.2, reveal=0.3) for zz in fl]
    fsh.build(g, ("m_brick_red", (0.92, 0.86, 0.82)), clip=fr_.wall_clip(), zsplit=[0.8, 3.6, 7.0, fz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.5,
              bevel=False)
    pt.band(g, fsh, 3.6, 0.14, 0.05, "m_ashlar_trim", ik.STONE_GREY, walls=(0, 1, 3), bevel=False)
    pt.band(g, fsh, 7.0, 0.14, 0.05, "m_ashlar_trim", ik.STONE_GREY, walls=(0, 1, 3), bevel=False)
    for (k_, f) in fwin:
        g.push(f)
        pt.window(g, 1.1, 1.9, rng, kind="sash", panes=(2, 3), col=jit(srgb("#3A3E3A"), rng, 0.05), head="stone", interior=rng.choice(["blind", None, None]))
        g.pop()
    for i, f in enumerate(hoist):
        g.push(f)
        h_ = 2.4 if i == 0 else 2.2
        g.add([(-0.75, 0.6, 0.0), (0.75, 0.6, 0.0), (0.75, 0.6, h_), (-0.75, 0.6, h_)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.028, 0.025))
        more._big_door(g, 1.5, h_, rng, (0.5, 0.48, 0.44), open_deg=(0, 0) if i != 1 else (90, 88), y=0.08)
        g.pop()
    tk.course_roof_y(g, fx0, fx1, fy0, fy1, fz, 32.0, rng, col=(0.82, 0.82, 0.86), oh=0.25, verge=0.2)
    p_ = fsh.point(0, (fx1 - fx0) / 2, fz + 1.2, 0.0)
    g.beam(p_ + np.array([0, 0.3, 0]), p_ + np.array([0, -1.4, 0]), 0.16, 0.2, "m_iron", ik.IRON, up=Z)
    ik.rope(g, [p_ + np.array([0, -1.3, -0.1]), p_ + np.array([0, -1.3, -6.2])], r=0.014, col=srgb("#3A3632"))
    bale_stack(g, -10.0 + 0.0, fy0 - 2.1, zf(-10.0, fy0 - 2.1) - 0.03, 3, 2, 2, rng)
    pt.chimney(g, fx0 + 1.2, (fy0 + fy1) / 2, fr_.height(fx0 + 1.2, (fy0 + fy1) / 2) - 0.6, fr_.z_ridge + 0.8, 0.55, 0.9, "m_brick_red", (0.9, 0.84, 0.8),
               2, [fr_], rng, "chimney_b")
    # ---- the boiler house and the chimney
    br = rf.ridge_piece(bx0, bx1, by0, by1, bz, 30.0, "y", (0.0, 0.0), oh=0.25, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.06, seed=seed + 3)
    bsh = pt.Shell(bx0, by0, bx1, by1, -0.2, br.z_ridge)
    bdoor = bsh.opening(0, 2.5, 2.2, 0.0, 2.8, arch="seg", rise=0.3, arch_n=10, reveal=0.3)
    bwin = [bsh.opening(1, s, 1.0, 1.4, 2.2, arch="seg", rise=0.15, arch_n=8, reveal=0.3) for s in (2.0, 5.5)]
    bsh.build(g, ("m_brick_red", (0.86, 0.8, 0.76)), clip=br.wall_clip(), walls=(0, 1, 2), zsplit=[bz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.5,
              bevel=False)
    g.push(bdoor)
    g.add([(-1.2, 3.5, -0.05), (1.2, 3.5, -0.05), (1.2, 3.5, 3.3), (-1.2, 3.5, 3.3)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.025, 0.02))
    more._big_door(g, 2.2, 2.8, rng, (0.52, 0.48, 0.44), open_deg=(0, 82))
    g.box((-0.5, 2.6, 0.7), (-0.1, 2.64, 1.0), "emit_hearth", (1, 1, 1))
    g.anchor("light_firing", g.xf((-0.3, 2.3, 0.85)))
    g.pop()
    for f in bwin:
        g.push(f)
        ik.arched_window(g, 1.0, 2.2, 0.15, rng, nx=3, nz=4, broken=0.08)
        g.pop()
    tk.course_roof_y(g, bx0, bx1, by0, by1, bz, 30.0, rng, col=(0.76, 0.76, 0.8), oh=0.25, verge=0.2)
    ik.round_chimney(g, 12.6, 11.0, 0.0, 32.0, 1.1, 0.7, rng, name="chimney_a", plinth=3.0)
    g.box((11.4, by1, 0.0), (13.8, 9.4, 1.0), "m_brick_red", (0.82, 0.76, 0.72), uvoff=(rng.uniform(0, 2), 0))
    # ---- the water tank on its brick tower, the settling pond behind the finishing house
    tx0, tx1, ty0, ty1 = -14.6, -10.6, 9.6, 13.6
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.2, 6.0)
    tdoor = tsh.opening(1, 2.0, 1.0, 0.0, 2.1, arch="seg", rise=0.15, arch_n=8, reveal=0.25)
    tsh.build(g, ("m_brick_red", (0.88, 0.82, 0.78)), zsplit=[6.0], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0, bevel=False)
    g.push(tdoor)
    pt.door(g, 1.0, 2.05, rng, col=jit(srgb("#3A4038"), rng, 0.05), frame_col=jit(srgb("#3A4038"), rng, 0.05), planks=True, steps=0, worn=0.4)
    g.pop()
    g.box((tx0 - 0.15, ty0 - 0.15, 6.0), (tx1 + 0.15, ty1 + 0.15, 6.25), "m_ashlar_trim", ik.STONE_GREY)
    rust = jit(srgb("#5A4A3E"), rng, 0.06)
    g.box((tx0 + 0.05, ty0 + 0.05, 6.25), (tx1 - 0.05, ty1 - 0.05, 8.8), "m_iron", rust, skip=("z0", "z1"))      # open-topped
    g.box((tx0 + 0.13, ty0 + 0.13, 6.25), (tx1 - 0.13, ty1 - 0.13, 8.8), "m_iron", tuple(c * 0.6 for c in rust), skip=("z0", "z1"))
    for (a_, b_) in (((tx0 + 0.05, ty0 + 0.05), (tx1 - 0.05, ty0 + 0.13)), ((tx0 + 0.05, ty1 - 0.13), (tx1 - 0.05, ty1 - 0.05)),
                     ((tx0 + 0.05, ty0 + 0.13), (tx0 + 0.13, ty1 - 0.13)), ((tx1 - 0.13, ty0 + 0.13), (tx1 - 0.05, ty1 - 0.13))):
        g.box((a_[0], a_[1], 8.78), (b_[0], b_[1], 8.84), "m_iron", tuple(c * 0.8 for c in rust))
    g.add([(tx0 + 0.13, ty0 + 0.13, 8.45), (tx1 - 0.13, ty0 + 0.13, 8.45), (tx1 - 0.13, ty1 - 0.13, 8.45), (tx0 + 0.13, ty1 - 0.13, 8.45)], [(0, 1, 2, 3)],
          "glass_water_pond", (0.45, 0.48, 0.44))
    for k in range(1, 4):                           # the sectional plates' flanges, outside, every face
        xx = tx0 + 0.05 + k * (tx1 - tx0 - 0.1) / 4
        yy = ty0 + 0.05 + k * (ty1 - ty0 - 0.1) / 4
        for (lo, hi) in (((xx - 0.025, ty0 + 0.0, 6.25), (xx + 0.025, ty0 + 0.05, 8.8)), ((xx - 0.025, ty1 - 0.05, 6.25), (xx + 0.025, ty1 - 0.0, 8.8)),
                         ((tx0 + 0.0, yy - 0.025, 6.25), (tx0 + 0.05, yy + 0.025, 8.8)), ((tx1 - 0.05, yy - 0.025, 6.25), (tx1 - 0.0, yy + 0.025, 8.8))):
            g.box(lo, hi, "m_iron", tuple(c * 0.8 for c in rust), skip=("z0", "z1"))
    for zz in (7.1, 7.95):
        for (lo, hi) in (((tx0, ty0, zz - 0.025), (tx1, ty0 + 0.05, zz + 0.025)), ((tx0, ty1 - 0.05, zz - 0.025), (tx1, ty1, zz + 0.025)),
                         ((tx0, ty0 + 0.05, zz - 0.025), (tx0 + 0.05, ty1 - 0.05, zz + 0.025)), ((tx1 - 0.05, ty0 + 0.05, zz - 0.025), (tx1, ty1 - 0.05, zz + 0.025))):
            g.box(lo, hi, "m_iron", tuple(c * 0.8 for c in rust))
    pt.ladder(g, (tx1 + 0.35, ty0 + 2.0, 0.0), (tx1 + 0.1, ty0 + 2.0, 8.9), rng, w=0.4)
    px0, px1, py0, py1 = -14.6, -7.0, 0.0, 7.6
    g.box((px0, py0, -0.1), (px1, py1, 0.25), "m_stone_rubble", (0.8, 0.78, 0.74), skip=("z1",))
    g.box((px0, py0, 0.25), (px1, py0 + 0.45, 0.4), "m_ashlar_trim", ik.STONE_GREY)
    g.box((px0, py1 - 0.45, 0.25), (px1, py1, 0.4), "m_ashlar_trim", ik.STONE_GREY)
    g.box((px0, py0 + 0.45, 0.25), (px0 + 0.45, py1 - 0.45, 0.4), "m_ashlar_trim", ik.STONE_GREY)
    g.box((px1 - 0.45, py0 + 0.45, 0.25), (px1, py1 - 0.45, 0.4), "m_ashlar_trim", ik.STONE_GREY)
    g.add([(px0 + 0.45, py0 + 0.45, 0.12), (px1 - 0.45, py0 + 0.45, 0.12), (px1 - 0.45, py1 - 0.45, 0.12), (px0 + 0.45, py1 - 0.45, 0.12)], [(0, 1, 2, 3)],
          "glass_water_pond", (0.5, 0.55, 0.5))
    ik.pipe(g, [(mx0 + 0.3, 4.0, 2.6), (px1 + 0.4, 4.0, 2.6), (px1 + 0.4, 4.0, 0.5)], 0.12, srgb("#3A3632"))
    # ---- the wood yard: ricks of pulpwood bolts, a lane of setts from the gate
    # the dispatch deck where the engine stacks the paper (pile_paper_*), setts relaid level
    deck = ik.Pad(1.6, 10.0, -15.2, -8.15, z=0.13, step=0.5, seed=seed + 4, relief=0.004, water=(0.38, 0.38, 0.4))
    deck.build(g, "m_paving_setts", (0.88, 0.86, 0.82), var=0.12, wet=0.4)
    pile = pile_anchors(g, "paper", (3.4, 5.8, 8.2), (-13.4, -10.0), deck.height)
    rick(g, 7.9, -7.2, zf(7.9, -7.2) - 0.05, 11.0, 1.2, 1.6, rng, fresh=0.7)
    rick(g, 4.4, -4.6, zf(4.4, -4.6) - 0.05, 7.0, 1.2, 1.4, rng, fresh=0.4)
    for (x, L, H_) in ((11.4, 9.6, 1.8), (13.5, 9.6, 1.9)):           # the pulpwood ricks along the east fence
        g.push(vg.translate(x, -10.0, 0.0) @ vg.rot_z(90))
        rick(g, 0.0, 0.0, zf(x, -10.0) - 0.05, L, 1.25, H_, rng, fresh=rng.uniform(0.5, 0.9))
        g.pop()
    timber_carriage(g, -2.8, -8.0, zf(-2.8, -8.0), 180.0, rng, loaded=True)
    # the front: a low wall with gate piers at the lane
    for (a_, b_) in (((-H + 0.2, -H + 0.25), (-5.6, -H + 0.25)), ((0.0, -H + 0.25), (H - 0.2, -H + 0.25))):
        pt.low_wall(g, a_, b_, rng, h=1.0, th=0.3, slot="m_brick_red", col=(0.8, 0.74, 0.7), coping=ik.STONE_GREY, piers=True)
    for gx in (-5.6, 0.0):
        g.box((gx - 0.32, -H + 0.08, -0.2), (gx + 0.32, -H + 0.72, 2.0), "m_brick_red", (0.78, 0.72, 0.68), bevel=True)
        g.box((gx - 0.38, -H + 0.02, 2.0), (gx + 0.38, -H + 0.78, 2.15), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    g.anchor("door", (-2.8, -H - 0.5, 0.0))
    pr = random.Random(seed + 11)
    ik.weeds_along(P, (-H + 0.3, -H + 0.6), (-6.0, -H + 0.6), pr, zf, every=1.2, off=(0.0, 0.2), side=-1, big=0.0, skip=0.4)
    ik.weeds_along(P, (0.4, -H + 0.6), (H - 0.3, -H + 0.6), pr, zf, every=1.4, off=(0.0, 0.2), side=-1, big=0.0, skip=0.45)
    ik.weeds_along(P, (px0, py1 + 0.2), (px1, py1 + 0.2), pr, zf, every=1.0, off=(0.0, 0.3), side=1, big=0.0, skip=0.3)
    ik.weeds_along(P, (mx0 + 0.2, my1 + 0.2), (mx1 - 0.2, my1 + 0.2), pr, zf, every=1.3, off=(0.0, 0.25), side=1, big=0.0, skip=0.4)
    return {"main": g, "parts": [], "plants": keep_plants(P, H, H, (pile,)), "age": 0.7}


# ---------------------------------------------------------------- the printing works

def paper_reel(g, x, y, z, rng, upright=False, d=1.0, L=1.3, ang=0.0):
    """A reel of newsprint in its brown kraft wrapper, the white paper showing where the wrapper is torn, a dark core."""
    r = d / 2
    wrap = jit(srgb("#9C8466"), rng, 0.06)
    paper = jit(srgb("#DCD6C8"), rng, 0.03)
    if upright:
        fr = vg.translate(x, y, z)
    else:
        fr = vg.translate(x, y, z + r) @ vg.rot_z(ang) @ vg.frame((0, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0))
        fr = fr @ vg.translate(0, 0, -L / 2)
    g.push(fr @ vg.rot_z(rng.uniform(0, 360)))
    torn = rng.uniform(1.0, 2.2)
    g.lathe([(r, 0.0), (r, L)], 16, "m_matte", wrap, arc=(torn * 57.3, 360.0), cap_ends=False)
    g.lathe([(r * 0.995, 0.0), (r * 0.995, L)], 16, "m_matte", paper, arc=(0.0, torn * 57.3 + 4), cap_ends=False)
    for zz, sgn in ((0.0, -1), (L, 1)):
        pts = [(r * math.cos(a), r * math.sin(a), zz) for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)]
        core = [(0.08 * math.cos(a), 0.08 * math.sin(a), zz) for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)]
        faces = [(i, (i + 1) % 16, 16 + (i + 1) % 16, 16 + i) for i in range(16)]
        if sgn < 0:
            faces = [tuple(reversed(f)) for f in faces]
        g.add(pts + core, faces, "m_matte", tuple(c * 0.92 for c in paper))
        g.add([(c_[0], c_[1], zz - sgn * 0.02) for c_ in core], [tuple(range(16)) if sgn > 0 else tuple(range(15, -1, -1))], "m_matte", (0.12, 0.1, 0.08))
    g.pop()


def north_lights(g, x0, x1, y0, y1, z, n, rng, h=2.0):
    """A north-light roof: n teeth along X, each a slated slope rising northward to a glazed face that looks north (+Y),
    so the press hall gets even daylight; the ends of each tooth bricked up."""
    d = (y1 - y0) / n
    slate = (0.8, 0.8, 0.84)
    glaz = jit(srgb("#2C302E"), rng, 0.05)
    for i in range(n):
        ya, yb = y0 + i * d, y0 + (i + 1) * d
        g.add([(x0 - 0.2, ya - 0.05, z), (x1 + 0.2, ya - 0.05, z), (x1 + 0.2, yb, z + h), (x0 - 0.2, yb, z + h)], [(0, 1, 2, 3)], "m_roof_slate_plain",
              jit(slate, rng, 0.04))
        g.add([(x0, yb, z + h), (x1, yb, z + h), (x1, yb, z + 0.15), (x0, yb, z + 0.15)], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
        for xx in np.arange(x0, x1 + 0.01, 0.75):
            g.box((xx - 0.025, yb, z + 0.15), (xx + 0.025, yb + 0.06, z + h), "m_paint", glaz, skip=("y0",))
        g.box((x0 - 0.2, yb - 0.02, z + h - 0.02), (x1 + 0.2, yb + 0.18, z + h + 0.1), "m_zinc", srgb("#5E6264"))          # the ridge flashing
        g.box((x0 - 0.2, yb, z - 0.05), (x1 + 0.2, yb + 0.3, z + 0.15), "m_zinc", srgb("#4E5254"))                         # the valley gutter
        for (xe, sgn) in ((x0, -1), (x1, 1)):                                                                           # bricked ends of each tooth
            pts = [(xe, ya, z), (xe, yb, z), (xe, yb, z + h)]
            g.add(pts if sgn > 0 else pts[::-1], [(0, 1, 2)], "m_brick_red", (0.86, 0.8, 0.76))


def build_printworks(seed=1910):
    """industry_printworks_1910_a: an Edwardian printing works on 3 x 2 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    HX, HY = 11.45, 7.45
    P = []
    x0, x1, y0, y1 = -11.25, 11.25, -7.25, -2.6               # the front block
    zf_, z1_, z2_, ze = 4.2, 7.6, 10.9, 10.9
    hx0, hx1, hy0, hy1, hz = -11.25, 4.0, -2.6, 7.25, 5.2      # the press hall
    terra = jit(srgb("#B5684A"), rng, 0.03)
    pad = ik.Pad(-HX, HX, -HY, HY, z=0.1, step=0.5, seed=seed, relief=0.02, water=(0.4, 0.4, 0.42))
    pad.hole(x0 + 0.1, y0 + 0.1, x1 - 0.1, y1 - 0.1)
    pad.hole(hx0 + 0.1, hy0 + 0.1, hx1 - 0.1, hy1 - 0.1)
    pad.dip(9.0, 3.4, 0.8, 0.5, 0.06)
    pad.build(g, "m_paving_setts", (0.86, 0.84, 0.8), var=0.18, wet=0.45)
    zf = pad.height
    soot = lambda v: (0.8 + 0.2 * min(max(v[2] / 1.4, 0), 1)) * (1.0 - 0.12 * min(max((v[2] - 7.0) / 4.0, 0), 1))

    # ---- the front block: brick over a terracotta ground floor, wide iron windows, the entrance, a carriage arch
    fr_ = rf.ridge_piece(x0, x1, y0, y1, ze, 30.0, "x", (0.0, 0.0), oh=-0.1, verge=(-0.05, -0.05), verge_kind=(None, None), sag=0.0, seed=seed + 1)
    sh = pt.Shell(x0, y0, x1, y1, -0.2, fr_.z_ridge)
    W = x1 - x0
    nb = 6
    bw = W / nb
    wins = []                                       # (kind, frame, width, height)
    for i in range(nb):
        s_ = (i + 0.5) * bw
        if i == 5:
            continue
        if i == 2:
            wins.append(("door", sh.opening(0, s_, 1.8, 0.0, 3.0, arch="round", arch_n=12, reveal=0.4), 1.8, 3.0))
        else:
            wins.append(("w", sh.opening(0, s_, 2.5, 0.9, 2.7, arch="seg", rise=0.2, arch_n=10, reveal=0.3), 2.5, 2.7))
        for (zz, hh) in ((zf_ + 0.8, 2.4), (z1_ + 0.7, 2.1)):
            wins.append(("w", sh.opening(0, s_, 2.5, zz, hh, arch="seg", rise=0.15, arch_n=10, reveal=0.3), 2.5, hh))
    arch = sh.opening(0, 5.5 * bw, 3.4, 0.0, 3.6, arch="seg", rise=0.4, arch_n=12, reveal=0.45)
    for (zz, hh) in ((zf_ + 0.8, 2.4), (z1_ + 0.7, 2.1)):
        wins.append(("w", sh.opening(0, 5.5 * bw, 2.5, zz, hh, arch="seg", rise=0.15, arch_n=10, reveal=0.3), 2.5, hh))
    for k_, L_ in ((1, y1 - y0), (3, y1 - y0)):
        for (zz, hh) in ((0.9, 2.7), (zf_ + 0.8, 2.4), (z1_ + 0.7, 2.1)):
            wins.append(("w", sh.opening(k_, L_ / 2, 1.6, zz, hh, arch="seg", rise=0.12, arch_n=8, reveal=0.3), 1.6, hh))
    for s_ in (bw * 0.5, bw * 1.5, bw * 3.5, bw * 4.5):
        wins.append(("w", sh.opening(2, s_, 2.2, z1_ + 0.7, 2.1, arch="seg", rise=0.12, arch_n=8, reveal=0.3), 2.2, 2.1))

    def mat(k, s, z):
        if z < zf_ and k in (0, 1, 3):
            return ("m_stone_terracotta", terra)
        return ("m_brick_red", (0.9, 0.84, 0.8))
    sh.build(g, mat, clip=fr_.wall_clip(), zsplit=[zf_, z1_, ze], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.5, bevel=False)
    pt.band(g, sh, zf_, 0.3, 0.12, "m_stone_terracotta", terra, walls=(0, 1, 3), bevel=False)
    pt.band(g, sh, z1_ + 0.45, 0.14, 0.06, "m_stone_terracotta", terra, walls=(0, 1, 3), bevel=False)
    pt.band(g, sh, ze - 0.4, 0.26, 0.14, "m_stone_terracotta", terra, walls=(0, 1, 3), bevel=False)
    for i in range(nb + 1):                         # terracotta piers between the bays, up the ground floor
        s_ = min(max(i * bw, 0.35), W - 0.35)
        g.push(sh.frame(0, s_, 0.0))
        g.box((-0.35, -0.16, -0.15), (0.35, 0.0, zf_), "m_stone_terracotta", jit(terra, rng, 0.03))
        g.box((-0.42, -0.24, zf_ - 0.6), (0.42, 0.0, zf_ - 0.3), "m_stone_terracotta", jit(terra, rng, 0.03))
        g.pop()
    # the parapet over the front: brick with a terracotta coping, a raised blank panel over the entrance
    g.box((x0, y0 - 0.0, ze - 0.02), (x1, y0 + 0.36, ze + 0.85), "m_brick_red", (0.9, 0.84, 0.8), uvoff=(rng.uniform(0, 2), 0), skip=("z0",))
    g.box((x0 - 0.05, y0 - 0.06, ze + 0.85), (x1 + 0.05, y0 + 0.42, ze + 1.0), "m_stone_terracotta", terra, skip=("z0",))
    cxe = x0 + 2.5 * bw
    g.box((cxe - 2.2, y0 - 0.02, ze + 0.85), (cxe + 2.2, y0 + 0.38, ze + 2.1), "m_brick_red", (0.9, 0.84, 0.8), skip=("z0",))
    g.box((cxe - 1.8, y0 - 0.06, ze + 1.05), (cxe + 1.8, y0 + 0.02, ze + 1.8), "m_stone_terracotta", jit(terra, rng, 0.02), skip=("y1",))
    g.box((cxe - 2.3, y0 - 0.08, ze + 2.1), (cxe + 2.3, y0 + 0.44, ze + 2.25), "m_stone_terracotta", terra, skip=("z0",))
    for (tag, f, ww, hh) in wins:
        g.push(f)
        if tag == "door":
            pt.door(g, 1.8, 2.9, rng, col=jit(srgb("#2E3A30"), rng, 0.04), frame_col=jit(srgb("#2E3A30"), rng, 0.04), panels=6, fanlight=0.6, steps=0)
            g.box((-1.25, -0.2, 0.0), (-0.9, 0.0, 3.0), "m_stone_terracotta", jit(terra, rng, 0.03))
            g.box((0.9, -0.2, 0.0), (1.25, 0.0, 3.0), "m_stone_terracotta", jit(terra, rng, 0.03))
            g.anchor("door", g.xf((0.0, -1.5, 0.0)))
        else:
            ik.arched_window(g, ww, hh, 0.2 if hh > 2.6 else 0.15, rng, nx=4 if ww > 2.0 else 3, nz=5 if hh > 2.6 else 4, broken=0.02,
                             col=jit(srgb("#26302A"), rng, 0.05), brick_slot="m_stone_terracotta", interior=0.3)
        g.pop()
    g.push(arch)
    g.box((-1.75, -0.22, 3.6), (1.75, 0.02, 4.05), "m_stone_terracotta", jit(terra, rng, 0.03))
    g.pop()
    tk.course_roof(g, x0 + 0.2, x1 - 0.2, y0 + 0.36, y1, ze, 30.0, rng, col=(0.8, 0.8, 0.84), oh=0.25, verge=-0.05)
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.4)
        ry = (y0 + y1) / 2
        tk.stack(g, x, ry, fr_.height(x, ry) - 0.5, fr_.z_ridge + 0.9, rng, [fr_], w=0.7, d=1.2, slot="m_brick_red", pots=2,
                 name="chimney_b" if sx < 0 else "chimney_c")
    # ---- the press hall behind: brick walls, a north-light roof, big windows at the back
    hsh = pt.Shell(hx0, hy0, hx1, hy1, -0.2, hz)
    hw = [hsh.opening(2, s_, 2.4, 1.2, 3.2, arch="seg", rise=0.18, arch_n=8, reveal=0.3) for s_ in (2.0, 5.6, 9.2, 12.8)]
    hdoor = hsh.opening(1, 4.6, 2.6, 1.1, 2.6, reveal=0.3)
    hsh.build(g, ("m_brick_red", (0.88, 0.82, 0.78)), walls=(1, 2, 3), zsplit=[hz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.5, bevel=False)
    for f in hw:
        g.push(f)
        ik.arched_window(g, 2.4, 3.2, 0.18, rng, nx=4, nz=5, broken=0.03, col=jit(srgb("#26302A"), rng, 0.05))
        g.pop()
    g.push(hdoor)
    g.add([(-1.3, 3.0, -0.05), (1.3, 3.0, -0.05), (1.3, 3.0, 2.7), (-1.3, 3.0, 2.7)], [(0, 1, 2, 3)], "nosnow_interior", (0.04, 0.035, 0.03))
    more._big_door(g, 2.6, 2.6, rng, (0.42, 0.46, 0.42), open_deg=(80, 82))
    g.pop()
    north_lights(g, hx0 + 0.15, hx1 - 0.15, hy0 + 0.15, hy1 - 0.15, hz, 4, rng, h=1.9)
    # ---- the loading yard through the arch: a dock under a canopy on brackets, reels on the dock
    dx0, dx1, dy0, dy1 = hx1, hx1 + 1.6, -1.2, 6.8
    g.box((dx0, dy0, -0.1), (dx1, dy1, 1.1), "m_brick_red", (0.82, 0.76, 0.72), uvoff=(rng.uniform(0, 2), 0))
    g.box((dx1 - 0.12, dy0, 1.1), (dx1 + 0.04, dy1, 1.22), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))
    g.box((dx0, dy0, 1.1), (dx1 - 0.12, dy1, 1.16), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))
    cz = hz - 0.3
    g.hexa([(dx0, dy0 - 0.3, cz), (dx1 + 1.2, dy0 - 0.3, cz - 0.6), (dx1 + 1.2, dy1 + 0.2, cz - 0.6), (dx0, dy1 + 0.2, cz),
            (dx0, dy0 - 0.3, cz + 0.08), (dx1 + 1.2, dy0 - 0.3, cz - 0.52), (dx1 + 1.2, dy1 + 0.2, cz - 0.52), (dx0, dy1 + 0.2, cz + 0.08)],
           "m_zinc", jit(srgb("#6A6E70"), rng, 0.05))
    for yy in np.linspace(dy0, dy1, 4):
        g.beam((dx0, yy, cz - 1.4), (dx1 + 1.1, yy, cz - 0.62), 0.06, 0.08, "m_iron", ik.IRON, up=Z)
    for k in range(5):
        paper_reel(g, dx0 + 0.75, dy0 + 0.8 + k * 1.15, 1.16, rng, upright=True, d=0.95, L=1.2)
    # the yard deck where the engine stacks the goods (pile_goods_*); the boiler stack rises through the press hall roof
    pile = pile_anchors(g, "goods", (7.3, 9.7), (-1.0, 2.4, 5.8), zf)
    ik.square_stack(g, -9.7, 5.9, 0.0, 16.0, 1.5, 1.0, rng, name="chimney_a")
    pr = random.Random(seed + 11)
    ik.weeds_along(P, (hx1 + 1.8, 7.1), (HX - 0.3, 7.1), pr, zf, every=1.0, off=(0.0, 0.2), side=1, big=0.0, skip=0.3)
    ik.weeds_along(P, (HX - 0.2, 6.5), (HX - 0.2, -2.2), pr, zf, every=1.1, off=(0.0, 0.2), side=-1, big=0.0, skip=0.4)
    return {"main": g, "parts": [], "plants": keep_plants(P, HX, HY, (pile,)), "age": 0.65}


# ---------------------------------------------------------------- the modern set: shared parts

ik.slot("m_cladding", tex="industry_cladding_profiled", tile=2.0, rough=(0.6, -0.06, 0.04), flat=srgb("#7C8580"), normal=1.2, mean="#7E8480", sat=0.5)
ik.slot("m_cladding_roof", tex="industry_cladding_profiled", tile=2.0, rough=(0.62, -0.06, 0.04), flat=srgb("#6E716F"), normal=1.2, mean="#6E716F", sat=0.12)
ik.slot("m_paving_oilyard", tex="industry_yard_oily", tile=4.0, rough=(0.9, -0.05, 0.03), flat=srgb("#5E5B56"), normal=1.0)
ik.slot("m_bark_chips", tex="industry_wood_chips", tile=2.0, rough=(0.92, -0.04, 0.03), flat=srgb("#A08060"), normal=1.0)
ik.slot("m_paper_reelstack", tex="industry_paper_reels", tile=3.0, rough=(0.85, -0.04, 0.03), flat=srgb("#C8C0B0"), normal=0.6)


def clad_shed(g, x0, x1, y0, y1, ze, pitch, rng, tint=(1.0, 1.0, 1.0), roof_tint=(1.0, 1.0, 1.0), openings=(), walls=(0, 1, 2, 3), plinth=1.0,
              rooflights=True, axis="x", bands=(), streaks=0.0):
    """A portal-frame shed: walls of profiled steel cladding on a precast concrete plinth, a low-pitched roof of the same
    in grey with translucent rooflight strips, ridge and verge flashings, gutters and downpipes. openings: [(wall, s, w,
    z0, h)]; returns the opening frames in that order. bands: [(z0, z1, tint)] courses of cladding in another faded
    colour (a two-tone shed, a painted stripe). streaks: how dark the rain streaks run down from under the eaves (the
    wall's own vertices shaded: dark under the gutter, fading down, in uneven runs along the wall)."""
    rp = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, axis, (0.0, 0.0), oh=0.0, verge=(0.0, 0.0), verge_kind=(None, None), sag=0.0, seed=rng.randrange(999))
    sh = pt.Shell(x0, y0, x1, y1, -0.2, rp.z_ridge)
    frs = [sh.opening(w_, s_, ww, z0_, hh, reveal=0.08) for (w_, s_, ww, z0_, hh) in openings]
    tint = jit(tint, rng, 0.03)

    def mat(k, s, z):
        if z < plinth:
            return ("m_stone_concrete", (0.78, 0.77, 0.74))
        for (b0, b1, bt) in bands:
            if b0 <= z < b1:
                return ("m_cladding", bt)
        return ("m_cladding", tint)
    if streaks > 0:
        ph = rng.uniform(0, 10)

        def shade(v):
            base = 0.86 + 0.14 * min(max(v[2] / 2.0, 0), 1)
            u = v[0] * 0.91 + v[1] * 1.07 + ph
            run = max(0.0, math.sin(u * 2.1) * math.sin(u * 0.53 + 1.7) * 0.7 + math.sin(u * 4.7) * 0.3)
            reach = 1.2 + 3.4 * (0.5 + 0.5 * math.sin(u * 1.31 + 0.4))
            k = min(max((v[2] - (ze - reach)) / reach, 0.0), 1.0)
            return base * (1.0 - streaks * run * k * k)
        cell = 0.7
    else:
        shade = lambda v: 0.86 + 0.14 * min(max(v[2] / 2.0, 0), 1)
        cell = 3.0
    zs = sorted({plinth, ze} | {b for (b0, b1, _) in bands for b in (b0, b1)} | ({ze - 0.6, ze - 1.6, ze - 3.0, ze - 4.6} if streaks > 0 else set()))
    sh.build(g, mat, clip=rp.wall_clip(), walls=walls, zsplit=zs, uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=cell, bevel=False)
    th = math.tan(math.radians(pitch))
    rt = jit(roof_tint, rng, 0.03)
    if axis == "x":
        ym = (y0 + y1) / 2
        zr = ze + (y1 - y0) / 2 * th
        for sgn in (-1, 1):
            ye = y0 - 0.3 if sgn < 0 else y1 + 0.3
            ze_ = ze - 0.3 * th
            q = [(x0 - 0.25, ye, ze_), (x1 + 0.25, ye, ze_), (x1 + 0.25, ym, zr), (x0 - 0.25, ym, zr)]
            g.add(q if sgn < 0 else q[::-1], [(0, 1, 2, 3)], "m_cladding_roof", rt, uvoff=(rng.uniform(0, 2), 0))
            if rooflights:
                for xx in np.arange(x0 + 2.0, x1 - 1.5, 4.5):
                    f = 0.35
                    a_ = (ye + (ym - ye) * f, ze_ + (zr - ze_) * f + 0.012)
                    b_ = (ye + (ym - ye) * (f + 0.4), ze_ + (zr - ze_) * (f + 0.4) + 0.012)
                    q2 = [(xx, a_[0], a_[1]), (xx + 1.0, a_[0], a_[1]), (xx + 1.0, b_[0], b_[1]), (xx, b_[0], b_[1])]
                    g.add(q2 if sgn < 0 else q2[::-1], [(0, 1, 2, 3)], "m_matte", jit(srgb("#A8AEA8"), rng, 0.05))
            g.beam((x0 - 0.3, ye - sgn * 0.0, ze_ - 0.12), (x1 + 0.3, ye, ze_ - 0.12), 0.18, 0.15, "m_zinc", srgb("#6E7274"), up=Z)          # gutter
            for xx in (x0 + 0.3, x1 - 0.3):
                ik.pipe(g, [(xx, ye, ze_ - 0.2), (xx, ye, 0.15)], 0.05, srgb("#6E7274"))
        g.beam((x0 - 0.3, ym, zr + 0.03), (x1 + 0.3, ym, zr + 0.03), 0.5, 0.06, "m_zinc", srgb("#74787A"), up=Z)                               # ridge cap
        for xe in (x0 - 0.25, x1 + 0.25):
            for sgn in (-1, 1):
                ye = y0 - 0.3 if sgn < 0 else y1 + 0.3
                g.beam((xe, ye, ze - 0.3 * th), (xe, ym, zr + 0.02), 0.06, 0.2, "m_zinc", srgb("#74787A"), up=Z)                                  # verge flashing
    else:
        xm = (x0 + x1) / 2
        zr = ze + (x1 - x0) / 2 * th
        for sgn in (-1, 1):
            xe = x0 - 0.3 if sgn < 0 else x1 + 0.3
            ze_ = ze - 0.3 * th
            q = [(xe, y1 + 0.25, ze_), (xe, y0 - 0.25, ze_), (xm, y0 - 0.25, zr), (xm, y1 + 0.25, zr)]
            g.add(q if sgn < 0 else q[::-1], [(0, 1, 2, 3)], "m_cladding_roof", rt, uvoff=(rng.uniform(0, 2), 0))
            g.beam((xe, y0 - 0.3, ze_ - 0.12), (xe, y1 + 0.3, ze_ - 0.12), 0.18, 0.15, "m_zinc", srgb("#6E7274"), up=Z)
        g.beam((xm, y0 - 0.3, zr + 0.03), (xm, y1 + 0.3, zr + 0.03), 0.5, 0.06, "m_zinc", srgb("#74787A"), up=Z)
    return frs, rp


def roller_door(g, w, h, rng, open_frac=0.0, col=None):
    """A roller shutter in an opening frame (x along the wall, y in): galvanised slats from the top down to open_frac of
    the height, the dark of the shed below them, guides either side and the coil box over."""
    col = col or jit(srgb("#8A8E8E"), rng, 0.04)
    g.add([(-w / 2, 1.5, -0.05), (w / 2, 1.5, -0.05), (w / 2, 1.5, h), (-w / 2, 1.5, h)], [(0, 1, 2, 3)], "nosnow_interior", (0.035, 0.034, 0.032))
    zb = h * open_frac
    g.box((-w / 2, 0.03, zb), (w / 2, 0.06, h), "m_zinc", col, skip=("y1",))
    for zz in np.arange(zb + 0.1, h, 0.1):
        g.box((-w / 2, 0.02, zz - 0.012), (w / 2, 0.03, zz), "m_zinc", tuple(c * 0.85 for c in col), skip=("y1", "x0", "x1"))
    g.box((-w / 2, 0.0, zb), (w / 2, 0.08, zb + 0.06), "m_zinc", tuple(c * 0.7 for c in col))
    for sx in (-1, 1):
        g.box((sx * w / 2 - 0.06, -0.06, 0.0), (sx * w / 2 + 0.06, 0.06, h), "m_zinc", srgb("#6E7274"))
    g.box((-w / 2 - 0.1, -0.35, h), (w / 2 + 0.1, 0.05, h + 0.5), "m_zinc", srgb("#7A7E80"))


def log_pile(g, x, y, z, L, D, H, rng, fresh=0.85, top_logs=True, along="x"):
    """A big pile of logs cut to length, as at a modern landing or sawmill yard: a body of bark, both end faces the
    photographed face of a log pile (m_timber_logstack), a ragged top of real logs. along: the logs' axis."""
    if along == "y":
        g.push(vg.translate(x, y, z) @ vg.rot_z(90))
    else:
        g.push(vg.translate(x, y, z))
    Hb = H - 0.35
    g.box((-L / 2, -D / 2, -0.05), (L / 2, D / 2, Hb), "m_bark_logs", jit((0.6, 0.58, 0.55), rng, 0.08), skip=("z0",))
    k = rng.uniform(0.85, 1.05) * (0.82 + 0.18 * fresh)
    for sgn in (-1, 1):
        xe = sgn * (L / 2 + 0.006)
        q = [(xe, -D / 2 + 0.02, 0.0), (xe, D / 2 - 0.02, 0.0), (xe, D / 2 - 0.02, Hb - 0.02), (xe, -D / 2 + 0.02, Hb - 0.02)]
        g.add(q if sgn > 0 else q[::-1], [(0, 1, 2, 3)], "m_timber_logstack", (k,) * 3, uvoff=(rng.uniform(0, 4), rng.uniform(0, 4)))
    if top_logs:
        yy = -D / 2 + 0.25
        while yy < D / 2 - 0.2:
            r = rng.uniform(0.13, 0.22)
            e0, e1 = rng.uniform(-0.25, 0.1), rng.uniform(-0.1, 0.25)
            zz = Hb + r * rng.uniform(0.2, 0.9)
            log(g, (-L / 2 + e0, yy + rng.uniform(-0.05, 0.05), zz), (L / 2 + e1, yy + rng.uniform(-0.08, 0.08), zz), r, r * 0.88, rng, segs=8, fresh=fresh)
            yy += 2 * r + rng.uniform(0.05, 0.4)
    g.pop()


def timber_pack(g, x, y, z, L, W, H, rng, along="x", wrapped=False):
    """A pack of kiln-dried timber for dispatch: solid-stacked planks on bearers, steel straps round it, the plank ends
    photographed; or wrapped in a faded plastic cover with the ends open."""
    if along == "y":
        g.push(vg.translate(x, y, z) @ vg.rot_z(90))
    else:
        g.push(vg.translate(x, y, z))
    for s_ in np.linspace(-L / 2 + 0.4, L / 2 - 0.4, 3):
        g.box((s_ - 0.05, -W / 2 - 0.02, -0.05), (s_ + 0.05, W / 2 + 0.02, 0.1), "m_timber_bare", jit(ik.TIMBER, rng, 0.06), skip=("z0",))
    c = jit(srgb("#B4A07E"), rng, 0.05)
    g.box((-L / 2, -W / 2, 0.1), (L / 2, W / 2, 0.1 + H), "m_timber_new", c, skip=("z0",))
    for sgn in (-1, 1):
        xe = sgn * (L / 2 + 0.004)
        q = [(xe, -W / 2, 0.1), (xe, W / 2, 0.1), (xe, W / 2, 0.1 + H), (xe, -W / 2, 0.1 + H)]
        g.add(q if sgn > 0 else q[::-1], [(0, 1, 2, 3)], "m_timber_stackend", (0.95,) * 3, uvoff=(rng.uniform(0, 3), rng.uniform(0, 3)))
    if wrapped:
        wc = jit(rng.choice([srgb("#D6D2C6"), srgb("#B8BEB0"), srgb("#C8C2B0")]), rng, 0.04)
        g.box((-L / 2 + 0.1, -W / 2 - 0.02, 0.12), (L / 2 - 0.1, W / 2 + 0.02, 0.12 + H + 0.03), "m_matte", wc, skip=("z0", "x0", "x1"))
    for s_ in np.linspace(-L / 2 + 0.6, L / 2 - 0.6, 3):
        for (lo, hi) in (((s_ - 0.015, -W / 2 - 0.035, 0.1), (s_ + 0.015, -W / 2 - 0.022, 0.13 + H)),
                         ((s_ - 0.015, W / 2 + 0.022, 0.1), (s_ + 0.015, W / 2 + 0.035, 0.13 + H)),
                         ((s_ - 0.015, -W / 2 - 0.035, 0.115 + H + 0.02), (s_ + 0.015, W / 2 + 0.035, 0.13 + H + 0.02))):
            g.box(lo, hi, "m_zinc", srgb("#6E7072"))
    g.pop()
    return z + 0.15 + H


def forklift(g, x, y, z, heading, rng, col=None, lift=0.15):
    """A diesel forklift: the counterweighted body on four small wheels, a roll cage, the mast and forks in front (-Y)."""
    col = col or jit(srgb("#C9A23A"), rng, 0.05)
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    g.box((-0.55, -0.6, 0.25), (0.55, 1.3, 1.1), "m_paint", col, bevel=True)
    g.box((-0.58, 0.9, 0.25), (0.58, 1.45, 1.25), "m_paint", srgb("#2A2A28"), bevel=True)           # counterweight
    for (wy, r) in ((-0.45, 0.32), (1.05, 0.27)):
        for sx in (-1, 1):
            g.push(vg.frame((sx * 0.55, wy, r), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
            g.lathe([(0.0, -0.12), (r * 0.6, -0.12), (r, -0.1), (r, 0.1), (r * 0.6, 0.12), (0.0, 0.12)], 12, "nosnow_under", (0.07, 0.07, 0.07))
            g.pop()
    for (px, py) in ((-0.5, -0.55), (0.5, -0.55), (-0.5, 0.75), (0.5, 0.75)):
        g.beam((px, py, 1.1), (px * 0.95, py * 0.9, 2.15), 0.06, 0.06, "m_paint", srgb("#2A2A28"), up=(1, 0, 0))
    g.box((-0.55, -0.6, 2.12), (0.55, 0.8, 2.18), "m_paint", srgb("#2A2A28"))
    g.box((-0.3, 0.0, 1.1), (0.3, 0.5, 1.5), "m_matte", srgb("#2A2A28"))                          # seat
    for sx in (-0.38, 0.38):
        g.box((sx - 0.05, -0.85, 0.08), (sx + 0.05, -0.75, 2.4), "m_iron", srgb("#3A3A38"))        # mast
    g.box((-0.45, -0.95, lift + 0.05), (0.45, -0.85, lift + 0.6), "m_iron", srgb("#3A3A38"))      # carriage
    for sx in (-0.28, 0.28):
        g.box((sx - 0.06, -2.0, lift), (sx + 0.06, -0.9, lift + 0.05), "m_iron", srgb("#3A3A38"))
    g.pop()


# ---------------------------------------------------------------- the sawmill of the 1970s

def crane_part(seed, hook_z, heading=270.0):
    """The log loader's slewing upper works, built about its own hub (origin on the slewing ring): a turret with a cab
    and a counterweight, a knuckle boom reaching about 5.5 m, a grapple holding three logs. heading: the world heading the
    boom rests at (0 = +X, counter-clockwise; drawn toward -Y = 270 and turned from there)."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.push(vg.rot_z(heading - 270.0))
    col = jit(srgb("#B8902E"), rng, 0.04)
    dark = jit(srgb("#2A2A28"), rng, 0.04)
    g.lathe([(0.0, 0.0), (0.85, 0.0), (0.85, 0.35), (0.0, 0.35)], 16, "m_paint", dark)
    g.box((-1.0, -1.2, 0.35), (1.0, 0.95, 1.1), "m_paint", col, bevel=True)
    g.box((-1.05, 0.95, 0.3), (1.05, 1.45, 1.45), "m_paint", dark, bevel=True)                       # counterweight, behind (+Y)
    g.box((0.15, -1.15, 1.1), (0.95, -0.15, 2.9), "m_paint", col, bevel=True)                        # cab
    g.box((0.2, -1.17, 1.6), (0.9, -1.15, 2.7), "glass_window", (1, 1, 1))
    g.box((0.96, -1.1, 1.6), (0.98, -0.2, 2.7), "glass_window", (1, 1, 1))
    pivot = np.array([-0.45, -0.6, 1.5])
    knee = np.array([-0.45, -3.4, 4.9])
    tip = np.array([-0.45, -5.3, hook_z + 1.6])
    g.beam(pivot, knee, 0.42, 0.55, "m_paint", col, up=(1, 0, 0))
    g.beam(knee, tip, 0.32, 0.42, "m_paint", col, up=(1, 0, 0))
    for (a, b) in ((pivot + np.array([0.0, -0.4, -0.4]), knee + np.array([0.0, 1.6, -1.2])), (knee + np.array([0.0, 0.4, 0.4]), tip + np.array([0.0, 1.1, 0.7]))):
        g.beam(a, b, 0.14, 0.14, "m_zinc", srgb("#9A9C9A"), up=(1, 0, 0))                                  # rams
    g.beam(tip, tip + np.array([0.0, 0.0, -1.2]), 0.12, 0.12, "m_iron", dark, up=(1, 0, 0))               # rotator
    gz = tip[2] - 1.2
    for sx in (-1, 1):
        g.beam((tip[0], tip[1], gz), (tip[0] + sx * 0.7, tip[1], gz - 0.9), 0.14, 0.18, "m_iron", dark, up=(0, 1, 0))
        g.beam((tip[0] + sx * 0.7, tip[1], gz - 0.9), (tip[0] + sx * 0.35, tip[1], gz - 1.55), 0.12, 0.16, "m_iron", dark, up=(0, 1, 0))
    for k in range(3):                              # three logs in the grapple, across the boom
        yy = tip[1] + (k - 1) * 0.4
        zz = gz - 1.25 - (k == 1) * 0.3
        log(g, (tip[0] - 1.25, yy, zz), (tip[0] + 1.25, yy + 0.05, zz), 0.19, 0.17, rng, segs=8, fresh=0.9)
    g.pop()
    return g


def build_sawmill_modern(seed=1975):
    """industry_sawmill_1975_a: a sawmill of the 1970s on 3 x 3 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    H = 11.45
    P = []
    sx0, sx1, sy0, sy1, se = -3.6, 11.0, -5.6, 3.0, 6.2
    pad = ik.Pad(-H, H, -H, H, z=0.08, step=0.6, seed=seed, relief=0.02, water=(0.36, 0.35, 0.34))
    pad.hole(sx0 + 0.1, sy0 + 0.1, sx1 - 0.1, sy1 - 0.1)
    for (cx, cy, rx, ry) in ((0.4, -9.2, 1.2, 0.7), (-8.0, -4.8, 0.9, 0.6), (6.0, -7.4, 0.7, 0.5)):
        pad.dip(cx, cy, rx, ry, 0.06)

    def dust(X, Y):
        d = np.hypot((X + 8.0) / 5.0, (Y - 5.0) / 7.0)
        k = ik.smooth(1.1 - d)
        return np.stack([1.0 + 0.25 * k, 1.0 + 0.15 * k, 1.0 + 0.02 * k], 1)
    pad.tints.append(dust)
    pad.build(g, "m_paving_oilyard", (0.92, 0.9, 0.88), var=0.16, wet=0.5)
    zf = pad.height
    # ---- the saw shed: profiled cladding, an infeed opening for the log deck, a roller shutter for the packs
    frs, rp = clad_shed(g, sx0, sx1, sy0, sy1, se, 8.0, rng, tint=(0.95, 1.0, 0.96), openings=((3, 4.6, 2.6, 0.9, 2.2), (0, 9.6, 4.2, 0.0, 4.4),
                                                                                                 (0, 3.2, 1.0, 0.0, 2.1), (1, 4.0, 3.6, 0.0, 4.0)))
    g.push(frs[0])
    g.add([(-1.3, 2.0, 0.0), (1.3, 2.0, 0.0), (1.3, 2.0, 2.2), (-1.3, 2.0, 2.2)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.03, 0.03))
    g.box((-1.4, -0.2, 2.2), (1.4, 0.2, 2.5), "m_zinc", srgb("#7A7E80"))
    g.pop()
    g.push(frs[1])
    roller_door(g, 4.2, 4.4, rng, open_frac=0.85)
    g.pop()
    g.push(frs[2])
    pt.door(g, 1.0, 2.1, rng, col=jit(srgb("#3E5A6A"), rng, 0.05), frame_col=srgb("#5A5E60"), panels=1, steps=0, knob=True)
    g.pop()
    g.push(frs[3])
    roller_door(g, 3.6, 4.0, rng, open_frac=0.0)
    g.pop()
    # the log deck: a steel chain deck from the yard up to the infeed, logs on it
    dy = (sy0 + sy1) / 2 - 0.4
    for yy in (dy - 1.1, dy + 1.1):
        g.beam((-8.4, yy, 0.6), (sx0 - 0.1, yy, 1.05), 0.18, 0.3, "m_paint", srgb("#4A5258"), up=Z)
        for xx in np.linspace(-8.2, sx0 - 0.4, 4):
            g.box((xx - 0.1, yy - 0.1, -0.1), (xx + 0.1, yy + 0.1, 0.62 + (xx + 8.4) * 0.09), "m_paint", srgb("#4A5258"))
    for k in range(4):
        xx = -7.4 + k * 1.0
        log(g, (xx, dy - 2.1, 1.0 + (xx + 8.4) * 0.09 + 0.2), (xx + 0.05, dy + 2.0, 1.0 + (xx + 8.4) * 0.09 + 0.2), 0.2, 0.18, rng, segs=8, fresh=0.9)
    # the log loader on its pedestal (the slewing upper works are a separate part)
    cxp, cyp, czp = -5.5, 3.3, 3.1
    g.box((cxp - 1.2, cyp - 1.2, -0.1), (cxp + 1.2, cyp + 1.2, 0.5), "m_stone_concrete", (0.76, 0.75, 0.72))
    g.lathe([(0.0, 0.5), (0.55, 0.5), (0.45, czp - 0.15), (0.75, czp - 0.15), (0.75, czp), (0.0, czp)], 14, "m_paint", jit(srgb("#B8902E"), rng, 0.04),
            center=(cxp, cyp, 0.0))
    # a rocker about +Z: it swings over the yard and the deck (the west half, slew_arc_deg in world headings, 0 = +X,
    # counter-clockwise), never through the shed; modelled resting mid-arc, the engine rocks it +/- amplitude_deg about that
    arc = (95.0, 255.0)
    rest = (arc[0] + arc[1]) / 2
    parts = [dict(mesh="industry_sawmill_1975_a_crane", kind="rocker", at=[cxp, cyp, czp], axis=[0.0, 0.0, 1.0], radius=5.7, period_s=40.0,
                  amplitude_deg=(arc[1] - arc[0]) / 2, heading_deg=rest, slew_arc_deg=list(arc), geo=lambda: crane_part(seed + 50, 4.3 - czp, rest),
                  show_deg=40.0, axis_vec=(0.0, 0.0, 1.0))]
    g.anchor("crane", (cxp, cyp, czp))
    # ---- the log yard at the back left: piles sorted by length
    for (x, y, L, D, H_) in ((-9.1, 3.2, 4.2, 3.4, 2.4), (-9.0, 8.8, 4.2, 4.0, 2.2), (-3.2, 9.0, 3.0, 3.8, 2.3)):
        log_pile(g, x, y, zf(x, y) - 0.04, L, D, H_, rng, fresh=rng.uniform(0.7, 1.0))
    # ---- the kilns behind the shed, the sawdust silo with its cyclone, the blower pipe
    kx0, ky0, ky1, kz = 2.6, 5.2, 11.0, 5.6
    for i in range(3):
        a0, a1 = kx0 + i * 2.85, kx0 + (i + 1) * 2.85 - 0.08
        g.box((a0, ky0, -0.1), (a1, ky1, kz), "m_cladding", jit((1.06, 1.06, 1.0), rng, 0.03), skip=("z0",))
        g.box((a0 + 0.12, ky0 - 0.04, 0.05), (a1 - 0.12, ky0 + 0.0, kz - 0.4), "m_alu", jit(srgb("#B8BCBA"), rng, 0.03), skip=("y1",))       # the doors
        for zz in np.arange(0.4, kz - 0.4, 0.9):
            g.box((a0 + 0.12, ky0 - 0.06, zz), (a1 - 0.12, ky0 - 0.04, zz + 0.04), "m_alu", srgb("#9A9E9C"), skip=("y1",))
        g.box((a0 + 0.6, ky0 + 2.0, kz), (a1 - 0.6, ky0 + 3.6, kz + 0.9), "m_zinc", srgb("#8A8E8E"))                                   # fan housing
        for vx in (a0 + 0.8, a1 - 0.8):
            g.lathe([(0.18, kz), (0.18, kz + 1.4), (0.24, kz + 1.45), (0.0, kz + 1.5)], 10, "m_zinc", srgb("#7A7E80"), center=(vx, ky1 - 1.2, 0.0))
            g.anchor(f"steam_kiln_{i}{'ab'[vx > a0 + 1]}", (vx, ky1 - 1.2, kz + 1.6))
    silo = (0.55, 8.6)
    for (dx, dy_) in ((-1.3, -1.3), (1.3, -1.3), (1.3, 1.3), (-1.3, 1.3)):
        g.box((silo[0] + dx - 0.1, silo[1] + dy_ - 0.1, -0.1), (silo[0] + dx + 0.1, silo[1] + dy_ + 0.1, 4.6), "m_zinc", srgb("#8E9292"))
    g.lathe([(0.35, 3.6), (1.95, 4.8), (1.95, 12.0), (1.6, 12.4), (0.0, 12.5)], 20, "m_zinc", jit(srgb("#A4A8A6"), rng, 0.03), center=(silo[0], silo[1], 0.0))
    g.lathe([(0.3, 12.5), (0.9, 13.5), (0.9, 15.0), (0.0, 15.3)], 14, "m_zinc", srgb("#9A9E9C"), center=(silo[0], silo[1], 0.0))                 # cyclone
    ik.pipe(g, [(4.0, sy1 + 0.2, rp.z_ridge - 0.2), (4.0, sy1 + 1.5, 14.5), (silo[0] + 0.8, silo[1] - 0.6, 14.5)], 0.18, srgb("#8E9292"))
    pt.ladder(g, (silo[0] + 2.15, silo[1], 0.0), (silo[0] + 2.0, silo[1], 12.2), rng, w=0.4)
    ik.heap(g, silo[0], silo[1], 1.3, 1.3, 0.35, "m_paving_sawdust", (1.0, 0.96, 0.9), seed=seed + 4, base=zf(silo[0], silo[1]) - 0.08, rings=6, segs=18)
    g.anchor("dust_silo", (silo[0], silo[1], 15.3))
    # ---- the front yard: packs of dried timber, some wrapped, a forklift, the boiler stack for the kilns
    zz0 = zf(0, -9)
    pile = pile_anchors(g, "timber", (-9.6, -7.2, -4.8), (-9.4, -6.0), zf)    # the deck where the engine stacks the sawn timber
    for (x, y, nz) in ((4.2, -9.8, 1), (9.0, -9.8, 2), (9.0, -7.8, 1)):
        z = zf(x, y) - 0.03
        for k in range(nz):
            z = timber_pack(g, x, y, z, 4.6, 1.15, rng.uniform(0.7, 1.0), rng, wrapped=rng.random() < 0.35)
    forklift(g, 1.0, -6.6, zf(1.0, -6.6) - 0.02, 160.0, rng)
    stk = (10.4, 4.6)
    g.lathe([(0.45, 0.0), (0.4, 16.0), (0.46, 16.1), (0.46, 16.4), (0.0, 16.4)], 14, "m_zinc", jit(srgb("#5E6060"), rng, 0.05), center=(stk[0], stk[1], 0.0))
    for zz in (5.0, 10.0):
        g.lathe([(0.41, zz), (0.5, zz), (0.5, zz + 0.12), (0.41, zz + 0.12)], 14, "m_zinc", srgb("#4E5050"), center=(stk[0], stk[1], 0.0), cap_ends=False)
    g.anchor("chimney_a", (stk[0], stk[1], 16.5))
    # a palisade fence along the front with the gate open, weeds
    for (a_, b_) in (((-H + 0.2, -H + 0.25), (-1.0, -H + 0.25)), ((3.4, -H + 0.25), (H - 0.2, -H + 0.25))):
        a_, b_ = np.array(a_), np.array(b_)
        L_ = np.linalg.norm(b_ - a_)
        for k in range(int(L_ / 0.22)):
            p_ = a_ + (b_ - a_) * (k + 0.5) / int(L_ / 0.22)
            g.box((p_[0] - 0.035, p_[1] - 0.012, -0.1), (p_[0] + 0.035, p_[1] + 0.012, 2.1 + 0.08 * (k % 2)), "m_zinc", srgb("#5A6A5E"), skip=("z0",))
        for zz in (0.4, 1.7):
            g.box((a_[0], a_[1] + 0.012, zz), (b_[0], b_[1] + 0.06, zz + 0.06), "m_zinc", srgb("#5A6A5E"))
    g.anchor("door", (1.2, -H - 0.5, 0.0))
    pr = random.Random(seed + 11)
    ik.weeds_along(P, (-H + 0.3, -H + 0.5), (-1.2, -H + 0.5), pr, zf, every=1.2, off=(0.0, 0.2), side=-1, big=0.0, skip=0.45)
    ik.weeds_along(P, (-H + 0.3, H - 0.3), (2.0, H - 0.3), pr, zf, every=1.2, off=(0.0, 0.2), side=1, big=0.0, skip=0.4)
    ik.weeds_along(P, (H - 0.3, -H + 0.6), (H - 0.3, -6.0), pr, zf, every=1.1, off=(0.0, 0.2), side=-1, big=0.0, skip=0.4)
    return {"main": g, "parts": parts, "plants": keep_plants(P, H, H, (pile,)), "age": 0.55}


# ---------------------------------------------------------------- the paper mill of the 1970s

def reel_stack(g, x, y, z, L, rows, rng, d=1.0, along="x"):
    """Reels of paper stacked lying down in rows: the front and back faces the photographed ends of a reel stack
    (m_paper_reelstack), a plain wrapped body, the top row real reels so the stack has a rolling silhouette."""
    if along == "y":
        g.push(vg.translate(x, y, z) @ vg.rot_z(90))
    else:
        g.push(vg.translate(x, y, z))
    D = 1.3
    Hb = d * (rows - 1)
    if rows > 1:
        g.box((-L / 2, -D / 2, -0.03), (L / 2, D / 2, Hb), "m_matte", jit(srgb("#B8B0A0"), rng, 0.04), skip=("z0",))
        for sgn in (-1, 1):
            yy = sgn * (D / 2 + 0.005)
            q = [(-L / 2, yy, 0.0), (L / 2, yy, 0.0), (L / 2, yy, Hb), (-L / 2, yy, Hb)]
            g.add(q if sgn < 0 else q[::-1], [(0, 1, 2, 3)], "m_paper_reelstack", (0.95,) * 3, uvoff=(rng.uniform(0, 3), rng.uniform(0, 3)))
    n = int(L / (d + 0.02))
    for k in range(n):
        if rng.random() < 0.15:
            continue
        xx = -L / 2 + d / 2 + k * (d + 0.02)
        paper_reel(g, xx, 0.0, Hb, rng, upright=False, d=d, L=D, ang=90.0)
    g.pop()


def build_papermill_modern(seed=1976):
    """industry_papermill_1975_a: a paper mill of the 1970s on 4 x 4 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    H = 15.45
    P = []
    hx0, hx1, hy0, hy1, hz = -10.4, 10.2, -2.2, 7.4, 12.5          # the machine hall
    sx0, sx1, sy0, sy1, sz = -15.0, -8.6, -13.6, -4.4, 15.5         # stock preparation
    bx0, bx1, by0, by1, bz = 10.6, 14.85, -2.2, 6.6, 14.0          # boiler house
    pad = ik.Pad(-H, H, -H, H, z=0.08, step=0.7, seed=seed, relief=0.02, water=(0.36, 0.35, 0.34))
    for (a0, b0, a1, b1) in ((hx0, hy0, hx1, hy1), (sx0, sy0, sx1, sy1), (bx0, by0, bx1, by1)):
        pad.hole(a0 + 0.1, b0 + 0.1, a1 - 0.1, b1 - 0.1)
    for (cx, cy, rx, ry) in ((-4.0, -10.0, 1.4, 0.7), (0.6, 10.4, 1.0, 0.6), (-13.0, -2.0, 0.8, 0.6)):
        pad.dip(cx, cy, rx, ry, 0.06)
    pad.build(g, "m_paving_oilyard", (0.92, 0.9, 0.88), var=0.16, wet=0.5)
    zf = pad.height
    # ---- the machine hall: tall, two-tone cladding (cream over a faded green base, a faded blue stripe under the high
    # windows), rain streaks under the eaves, the dry-end docks under the reel canopy, a door, a wet-end dock at the back
    green = jit((0.76, 1.0, 0.8), rng, 0.03)
    blue = jit((0.72, 0.88, 1.08), rng, 0.03)
    frs, rp = clad_shed(g, hx0, hx1, hy0, hy1, hz, 6.0, rng, tint=(1.12, 1.1, 1.0), plinth=1.2, rooflights=False,
                        openings=((0, 15.4, 3.0, 1.2, 3.2), (0, 18.6, 3.0, 1.2, 3.2), (0, 2.4, 1.0, 0.0, 2.1), (2, 5.6, 3.0, 1.2, 3.2)),
                        bands=((1.2, 4.6, green), (8.7, 9.25, blue)), streaks=0.32)
    for i in (0, 1, 3):
        g.push(frs[i])
        dock_door(g, rng, open_frac=(0.9, 0.0, 0.0, 0.85)[i])
        g.pop()
    g.push(frs[2])
    pt.door(g, 1.0, 2.1, rng, col=jit(srgb("#3E5A6A"), rng, 0.05), frame_col=srgb("#5A5E60"), panels=1, steps=0, knob=True)
    g.pop()
    for yy, sgn in ((hy0 - 0.02, -1), (hy1 + 0.02, 1)):            # the strip of high windows on both long sides
        q = [(hx0 + 1.0, yy, 9.4), (hx1 - 1.0, yy, 9.4), (hx1 - 1.0, yy, 10.6), (hx0 + 1.0, yy, 10.6)]
        g.add(q if sgn < 0 else q[::-1], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
        for xx in np.arange(hx0 + 1.0, hx1 - 0.9, 1.5):
            g.box((xx - 0.04, yy - 0.05 * (sgn < 0), 9.35), (xx + 0.04, yy + 0.05 * (sgn > 0), 10.65), "m_alu", srgb("#5A5E60"))
    # the dryer section: a long raised monitor down most of the hall, its sides louvred, a row of vent stacks steaming
    zr = rp.z_ridge
    cy = (hy0 + hy1) / 2
    dx0, dx1, dw = -8.4, 8.4, 2.7
    mz0, mz1 = zr - 0.5, zr + 2.3
    g.box((dx0, cy - dw, mz0), (dx1, cy + dw, mz1), "m_cladding", jit((1.1, 1.08, 1.0), rng, 0.03), skip=("z0",))
    for sgn in (-1, 1):                             # louvres along both sides
        yy = cy + sgn * (dw + 0.01)
        for zz in np.arange(mz0 + 0.95, mz1 - 0.25, 0.22):
            g.box((dx0 + 0.3, yy - 0.04 * (sgn < 0), zz), (dx1 - 0.3, yy + 0.04 * (sgn > 0), zz + 0.08), "m_zinc", srgb("#5E6264"),
                  skip=("y1",) if sgn < 0 else ("y0",))
    g.hexa([(dx0 - 0.2, cy - dw - 0.3, mz1), (dx1 + 0.2, cy - dw - 0.3, mz1), (dx1 + 0.2, cy + dw + 0.3, mz1), (dx0 - 0.2, cy + dw + 0.3, mz1),
            (dx0 - 0.2, cy - dw - 0.3, mz1 + 0.1), (dx1 + 0.2, cy - dw - 0.3, mz1 + 0.1), (dx1 + 0.2, cy + dw + 0.3, mz1 + 0.1),
            (dx0 - 0.2, cy + dw + 0.3, mz1 + 0.1)], "m_cladding_roof", (0.96, 0.96, 0.96))
    for i, xx in enumerate(np.linspace(dx0 + 1.0, dx1 - 1.0, 8)):
        g.lathe([(0.0, mz1 + 0.04), (0.42, mz1 + 0.04), (0.42, mz1 + 2.2), (0.52, mz1 + 2.3), (0.52, mz1 + 2.45), (0.3, mz1 + 2.7), (0.0, mz1 + 2.75)], 12, "m_zinc",
                jit(srgb("#8A8E8E"), rng, 0.04), center=(xx, cy, 0.0))
        g.lathe([(0.43, mz1 + 1.6), (0.43, mz1 + 2.2)], 12, "m_matte", srgb("#3A3836"), center=(xx, cy, 0.0), cap_ends=False)     # soot and condensate
        g.anchor(f"steam_{'abcdefgh'[i]}", (xx, cy, mz1 + 2.9))
    # roof walkways: grating along both sides of the monitor with handrails, a cat ladder up the end
    zr_at = lambda yy: hz + (abs(yy - cy) * -1 + (hy1 - hy0) / 2) * math.tan(math.radians(6.0))
    for sgn in (-1, 1):
        yw = cy + sgn * (dw + 0.9)
        zw = zr_at(yw) + 0.15
        g.box((dx0 - 1.0, yw - 0.4, zw), (dx1 + 1.0, yw + 0.4, zw + 0.05), "m_zinc", srgb("#6E7272"))
        for xx in np.arange(dx0 - 1.0, dx1 + 1.01, 2.0):
            g.box((xx - 0.025, yw + sgn * 0.38 - 0.025, zw), (xx + 0.025, yw + sgn * 0.38 + 0.025, zw + 1.1), "m_paint", srgb("#C8A23A"))
        for zz in (0.55, 1.08):
            g.box((dx0 - 1.0, yw + sgn * 0.38 - 0.02, zw + zz), (dx1 + 1.0, yw + sgn * 0.38 + 0.02, zw + zz + 0.04), "m_paint", srgb("#C8A23A"))
    pt.ladder(g, (hx1 + 0.35, cy + 2.0, 0.0), (hx1 + 0.15, cy + 2.0, hz + 0.5), rng, w=0.45)
    # the glazed stair tower at the hall's front west corner
    tx0, tx1, ty0, ty1, tz = -10.4, -8.4, -4.3, hy0, 16.4
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.2, tz)
    tg = [tsh.opening(0, (tx1 - tx0) / 2, tx1 - tx0 - 0.5, 0.4, tz - 1.2, reveal=0.12), tsh.opening(3, (ty1 - ty0) / 2, ty1 - ty0 - 0.5, 0.4, tz - 1.2, reveal=0.12)]
    tsh.build(g, ("m_stone_concrete", (0.86, 0.85, 0.82)), walls=(0, 1, 3), zsplit=[tz], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.86 + 0.14 * min(max(v[2] / 2, 0), 1),
              cell=2.0, bevel=False)
    for f, w_ in ((tg[0], tx1 - tx0 - 0.5), (tg[1], ty1 - ty0 - 0.5)):
        g.push(f)
        tk.curtain(g, w_, tz - 1.2, rng, bay=0.75, floor=3.5, spandrel=0.3, mull=srgb("#5A5E60"), glass="glass_window", depth=0.6, blinds=0.0)
        g.pop()
    tk.flat_roof(g, tx0, ty0, tx1, ty1, tz, rng, parapet=0.4, wall=0.2, parapet_slot="m_stone_concrete", parapet_col=(0.84, 0.83, 0.8), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.5, 0.5, 0.49), puddles=0, seed=seed + 7, edges=(0, 1, 3))
    # the wet end at the back: chemical tanks in a bund by the dock, the tanker bay
    for (x, r, h) in ((2.2, 1.3, 6.0), (5.0, 1.1, 5.0), (8.6, 1.3, 6.0)):
        g.lathe([(r, 0.4), (r, h), (r * 0.6, h + 0.5), (0.0, h + 0.6)], 18, "m_alu", jit(srgb("#C8CCCA"), rng, 0.03), center=(x, hy1 + 2.4, 0.0))
        g.lathe([(r + 0.01, 0.9), (r + 0.01, 1.4)], 18, "m_paint", jit(srgb("#3E6A8A"), rng, 0.04), center=(x, hy1 + 2.4, 0.0), cap_ends=False)
    g.box((0.6, hy1 + 0.8, -0.1), (10.2, hy1 + 4.0, 0.45), "m_stone_concrete", (0.74, 0.73, 0.7), skip=("z0",))
    g.box((0.8, hy1 + 1.0, 0.3), (10.0, hy1 + 3.8, 0.42), "m_stone_concrete", (0.62, 0.61, 0.58))
    for x in (2.2, 5.0, 8.6):
        ik.pipe(g, [(x, hy1 + 1.2, 1.2), (x, hy1 + 0.4, 1.2), (x, hy1 + 0.4, 7.6), (x, hy1 + 0.05, 7.6)], 0.08, srgb("#8A8E8E"))
    # ---- stock preparation: a tall concrete block with slot windows, a pulp tower, the chip conveyor gallery coming in
    ssh = pt.Shell(sx0, sy0, sx1, sy1, -0.2, sz)
    sw_ = [ssh.opening(k_, s_, 0.6, 3.0, 9.0, reveal=0.2) for (k_, s_) in ((0, 1.6), (0, 4.8), (1, 2.6), (1, 6.6))]
    sdoor = ssh.opening(1, 4.6, 3.0, 0.0, 3.6, reveal=0.2)
    ssh.build(g, ("m_stone_concrete", (0.84, 0.83, 0.8)), zsplit=[sz], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.84 + 0.16 * min(max(v[2] / 2, 0), 1), cell=3.0,
              bevel=False)
    for f in sw_:
        g.push(f)
        tk.ribbon(g, 0.6, 9.0, rng, bay=0.6, frame=tk.ALU_DARK, glass="glass_window", depth=0.8, sill=False, blinds=0.0)
        g.pop()
    g.push(sdoor)
    roller_door(g, 3.0, 3.6, rng, open_frac=0.0)
    g.pop()
    tk.flat_roof(g, sx0, sy0, sx1, sy1, sz, rng, parapet=0.6, wall=0.25, parapet_slot="m_stone_concrete", parapet_col=(0.84, 0.83, 0.8), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.5, 0.5, 0.49), puddles=1, seed=seed + 1)
    tcx, tcy, tr = -12.8, 2.6, 2.2
    g.lathe([(tr, -0.1), (tr, 21.0), (tr - 0.2, 21.4), (0.0, 21.6)], 24, "m_stone_concrete", jit((0.86, 0.85, 0.82), rng, 0.03), center=(tcx, tcy, 0.0))
    for zz in np.arange(3.0, 21.0, 3.0):
        g.lathe([(tr, zz), (tr + 0.04, zz), (tr + 0.04, zz + 0.05), (tr, zz + 0.05)], 24, "m_stone_concrete", (0.7, 0.69, 0.67), center=(tcx, tcy, 0.0),
                cap_ends=False)
    pt.ladder(g, (tcx + tr + 0.35, tcy, 0.0), (tcx + tr + 0.2, tcy, 21.3), rng, w=0.4)
    a = np.array([5.0, -10.4, 1.2])
    b = np.array([sx1 + 0.05, -10.4, 12.6])
    t = (b - a) / np.linalg.norm(b - a)
    g.beam(a, b, 2.0, 2.2, "m_cladding", jit((0.9, 0.95, 0.92), rng, 0.04), up=Z)
    for f in np.linspace(0.15, 0.85, 3):
        p_ = a + (b - a) * f
        for sy in (-0.9, 0.9):
            g.box((p_[0] - 0.12, p_[1] + sy - 0.12, -0.1), (p_[0] + 0.12, p_[1] + sy + 0.12, p_[2] - 1.0), "m_paint", srgb("#4A5258"))
        g.box((p_[0] - 0.15, p_[1] - 1.05, p_[2] - 1.15), (p_[0] + 0.15, p_[1] + 1.05, p_[2] - 1.0), "m_paint", srgb("#4A5258"))
    # ---- the chip piles on their pad, a reclaim hopper at the gallery's foot
    g.box((0.4, -15.0, -0.1), (15.0, -5.4, 0.12), "m_stone_concrete", (0.72, 0.71, 0.68), skip=("z0",))
    for (cx, cy, rx, ry, h, sd) in ((9.6, -10.6, 4.8, 4.0, 5.2, 1), (3.6, -12.4, 2.8, 2.4, 2.6, 2)):
        ik.heap(g, cx, cy, rx, ry, h, "m_bark_chips", (1.0, 0.98, 0.95), seed=seed + 10 * sd, base=0.06, rings=10, segs=32, rough=0.08, sink=0.06)
    g.box((4.4, -11.4, 0.12), (5.8, -9.4, 1.6), "m_paint", srgb("#4A5258"))
    # ---- the boiler house and the tall stack, a pipe bridge to the hall
    bfr, bp = clad_shed(g, bx0, bx1, by0, by1, bz, 6.0, rng, tint=(0.82, 0.86, 0.88), openings=((0, 2.2, 3.0, 0.0, 4.0),), plinth=1.2, rooflights=False, axis="y",
                        bands=((1.2, 4.6, jit((0.76, 1.0, 0.8), rng, 0.03)),), streaks=0.36)
    g.push(bfr[0])
    roller_door(g, 3.0, 4.0, rng, open_frac=0.3)
    g.pop()
    stx, sty = 12.8, 11.6
    g.lathe([(1.6, -0.1), (1.6, 0.8), (1.45, 0.8), (1.05, 44.0), (1.12, 44.3), (1.12, 45.0), (0.0, 45.0)], 20, "m_stone_concrete",
            jit((0.84, 0.83, 0.8), rng, 0.03), center=(stx, sty, 0.0))
    for zz in (40.0, 42.5):
        g.lathe([(1.08, zz), (1.2, zz), (1.2, zz + 0.25), (1.08, zz + 0.25)], 20, "m_paint", srgb("#8A2A22"), center=(stx, sty, 0.0), cap_ends=False)
    g.lathe([(1.13, 44.3), (1.13, 45.0)], 20, "m_matte", srgb("#2A2826"), center=(stx, sty, 0.0), cap_ends=False)
    g.anchor("chimney_a", (stx, sty, 45.2))
    ik.pipe(g, [(12.8, by1 + 0.1, 10.0), (12.8, sty - 1.2, 10.0), (12.8, sty - 1.2, 2.0)], 0.6, srgb("#7A7E80"))
    for yy in (by0 + 0.4, by0 + 1.0):
        ik.pipe(g, [(bx0 - 0.05, yy, 9.0), (hx1 + 0.1, yy, 9.0)], 0.16, srgb("#8A8E8E"))
    # the pipe gantry: steel bents along the back of the hall carrying steam and process pipes from the boiler house to
    # the pulp tower and the stock block, a bridge across to the stock block over the yard's west corner
    gy, gz = hy1 + 5.4, 6.4
    for xx in np.arange(-6.0, 8.5, 3.6):
        for sy in (-0.7, 0.7):
            g.box((xx - 0.12, gy + sy - 0.12, -0.1), (xx + 0.12, gy + sy + 0.12, gz), "m_paint", srgb("#4A5258"))
        g.box((xx - 0.12, gy - 0.85, gz), (xx + 0.12, gy + 0.85, gz + 0.3), "m_paint", srgb("#4A5258"))
    for k, (dy_, r_) in enumerate(((-0.45, 0.22), (-0.05, 0.16), (0.3, 0.12), (0.6, 0.1))):
        ik.pipe(g, [(10.6, gy + dy_, gz + 0.3 + r_), (-9.8, gy + dy_, gz + 0.3 + r_)], r_, jit(srgb("#8A8E8E" if k else "#B8B8B0"), rng, 0.04))
    ik.pipe(g, [(10.6, gy - 0.45, gz + 0.52), (10.6, by1 + 0.6, gz + 0.52), (11.8, by1 + 0.6, gz + 0.52), (11.8, by1 - 0.1, gz + 0.52)], 0.22, srgb("#B8B8B0"))
    ik.pipe(g, [(-9.8, gy - 0.05, gz + 0.46), (-12.0, gy - 0.05, gz + 0.46), (-12.0, 4.6, gz + 0.46), (-12.0, 4.6, 4.0)], 0.16, srgb("#8A8E8E"))
    for (xx, yy) in ((-13.6, -1.0), (-13.6, -3.4)):
        g.box((xx - 0.15, yy - 0.15, -0.1), (xx + 0.15, yy + 0.15, 10.8), "m_paint", srgb("#4A5258"))
    ik.pipe(g, [(-13.6, 0.6, 10.6), (-13.6, -4.6, 10.6), (-13.6, -4.6, 12.0)], 0.18, srgb("#8A8E8E"))
    ik.pipe(g, [(-13.3, 0.6, 10.4), (-13.3, -4.6, 10.4)], 0.12, srgb("#8A8E8E"))
    # ---- the clarifier behind the hall, its water and bridge
    ccx, ccy, cr = -10.6, 11.6, 3.4
    g.lathe([(cr + 0.25, -0.1), (cr + 0.25, 1.3), (cr, 1.3), (cr, 0.4)], 32, "m_stone_concrete", (0.8, 0.79, 0.76), center=(ccx, ccy, 0.0), cap_ends=False)
    g.lathe([(0.0, 1.0), (cr, 1.0)], 32, "glass_water_pond", (0.5, 0.52, 0.48), center=(ccx, ccy, 0.0), cap_ends=False)
    g.box((ccx - cr - 0.3, ccy - 0.5, 1.3), (ccx + 0.3, ccy + 0.5, 1.45), "m_zinc", srgb("#6E7270"))
    for sx in (-1, 1):
        g.box((ccx - cr - 0.3, ccy + sx * 0.5 - 0.03, 1.45), (ccx + 0.3, ccy + sx * 0.5 + 0.03, 2.4), "m_paint", srgb("#C8A23A"))
    g.lathe([(0.0, 1.3), (0.5, 1.3), (0.5, 2.6), (0.0, 2.6)], 12, "m_paint", srgb("#4A5258"), center=(ccx, ccy, 0.0))
    # ---- dispatch: reels stacked under a canopy against the hall, a forklift
    cx0, cx1, cy0_ = 4.0, 10.0, hy0
    cz = 5.4
    g.box((cx0, cy0_ - 3.6, cz), (cx1, cy0_ + 0.05, cz + 0.25), "m_cladding_roof", (1.0, 1.0, 1.0))
    for xx in (cx0 + 0.2, cx1 - 0.2):
        g.box((xx - 0.12, cy0_ - 3.5, -0.1), (xx + 0.12, cy0_ - 3.26, cz), "m_paint", srgb("#4A5258"))
    reel_stack(g, (cx0 + cx1) / 2, cy0_ - 2.85, zf(7.0, cy0_ - 2.85) - 0.02, 5.6, 3, rng, d=1.0)        # clear of the docks
    forklift(g, 2.6, -5.0, zf(2.6, -5.0) - 0.02, 200.0, rng, col=jit(srgb("#B83A2A"), rng, 0.05))
    pile = pile_anchors(g, "paper", (-7.0, -4.6, -2.2), (-7.4, -4.0), zf)    # the deck where the engine stacks the paper
    # a palisade fence along the front with the gate
    for (a_, b_) in (((-H + 0.2, -H + 0.25), (-6.8, -H + 0.25)), ((-1.4, -H + 0.25), (0.2, -H + 0.25))):
        a_, b_ = np.array(a_), np.array(b_)
        L_ = np.linalg.norm(b_ - a_)
        for k in range(int(L_ / 0.22)):
            p_ = a_ + (b_ - a_) * (k + 0.5) / int(L_ / 0.22)
            g.box((p_[0] - 0.035, p_[1] - 0.012, -0.1), (p_[0] + 0.035, p_[1] + 0.012, 2.1 + 0.08 * (k % 2)), "m_zinc", srgb("#5A6A5E"), skip=("z0",))
        for zz in (0.4, 1.7):
            g.box((a_[0], a_[1] + 0.012, zz), (b_[0], b_[1] + 0.06, zz + 0.06), "m_zinc", srgb("#5A6A5E"))
    g.anchor("door", (-4.1, -H - 0.5, 0.0))
    pr = random.Random(seed + 11)
    ik.weeds_along(P, (-H + 0.3, -H + 0.5), (-7.0, -H + 0.5), pr, zf, every=1.2, off=(0.0, 0.2), side=-1, big=0.0, skip=0.45)
    ik.weeds_along(P, (-H + 0.3, H - 0.3), (H - 0.3, H - 0.3), pr, zf, every=1.3, off=(0.0, 0.2), side=1, big=0.0, skip=0.45)
    ik.weeds_ring(P, ccx, ccy, cr + 0.6, pr, zf, n=12, big=0.0)
    return {"main": g, "parts": [], "plants": keep_plants(P, H, H, (pile,)), "age": 0.55}


# ---------------------------------------------------------------- the print works of the 1980s

def dock_door(g, rng, w=3.0, h=3.2, z=1.2, open_frac=0.0):
    """A loading dock door in an opening frame: the roller shutter at dock height, a black rubber shelter round it,
    two bumpers, a leveller plate at the sill (x along the wall, y in; origin on the ground)."""
    g.push(vg.translate(0.0, 0.0, z))
    roller_door(g, w, h, rng, open_frac=open_frac, col=jit(srgb("#7E8486"), rng, 0.04))
    g.pop()
    blk = srgb("#1E1E1D")
    for sx in (-1, 1):
        g.box((sx * (w / 2 + 0.05) - 0.3 * (sx > 0) * 0 - (0.3 if sx < 0 else 0.0), -0.55, z - 0.1), (sx * (w / 2 + 0.05) + (0.3 if sx > 0 else 0.0), -0.05, z + h + 0.3),
              "m_matte", blk)
        g.box((sx * (w / 2 - 0.4) - 0.15, -0.3, z - 0.45), (sx * (w / 2 - 0.4) + 0.15, -0.05, z - 0.1), "m_matte", blk)
    g.box((-w / 2 - 0.35, -0.55, z + h + 0.3), (w / 2 + 0.35, -0.05, z + h + 0.65), "m_matte", blk)
    g.box((-w / 2 + 0.1, -0.35, z - 0.08), (w / 2 - 0.1, -0.05, z + 0.0), "m_zinc", srgb("#5A5C5C"))


def bike(g, x, y, z, heading, rng):
    """A bicycle in a stand: two wheels, a diamond frame, bars and a saddle."""
    col = jit(rng.choice([srgb("#2A4A6A"), srgb("#8A2A22"), srgb("#3A3A38"), srgb("#5A6A4A"), srgb("#B8B4A8")]), rng, 0.06)
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    for wy in (-0.52, 0.52):
        g.push(vg.frame((0.0, wy, 0.34), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.3, -0.018), (0.34, -0.018), (0.34, 0.018), (0.3, 0.018)], 14, "nosnow_under", (0.08, 0.08, 0.08), cap_ends=False)
        g.pop()
    pts = [(0.0, -0.52, 0.34), (0.0, -0.05, 0.36), (0.0, 0.42, 0.85), (0.0, -0.32, 0.85), (0.0, -0.05, 0.36)]
    for p0, p1 in zip(pts[:-1], pts[1:]):
        g.beam(p0, p1, 0.03, 0.03, "m_paint", col, up=(1, 0, 0))
    g.beam((0.0, 0.42, 0.85), (0.0, 0.52, 0.34), 0.025, 0.025, "m_paint", col, up=(1, 0, 0))
    g.beam((-0.25, 0.46, 1.0), (0.25, 0.46, 1.0), 0.025, 0.025, "m_iron", (0.2, 0.2, 0.2), up=Z)
    g.box((-0.05, -0.42, 0.9), (0.05, -0.2, 0.95), "m_matte", (0.1, 0.1, 0.1))
    g.pop()


def build_printworks_modern(seed=1985):
    """industry_printworks_1985_a: a print works of the 1980s on 3 x 2 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    HX, HY = 11.45, 7.45
    P = []
    ox0, ox1, oy0, oy1, oz = -10.95, -1.2, -6.0, -2.4, 7.0          # the office front, two storeys
    hx0, hx1, hy0, hy1, hz = -10.95, 2.2, -2.4, 6.9, 8.4            # the print hall
    pad = ik.Pad(-HX, HX, -HY, HY, z=0.08, step=0.6, seed=seed, relief=0.012, water=(0.36, 0.35, 0.34))
    pad.hole(ox0 + 0.1, oy0 + 0.1, ox1 - 0.1, oy1 - 0.1)
    pad.hole(hx0 + 0.1, hy0 + 0.1, hx1 - 0.1, hy1 - 0.1)
    for (cx, cy, rx, ry) in ((6.0, -1.0, 1.0, 0.5), (10.6, -5.6, 0.6, 0.4)):
        pad.dip(cx, cy, rx, ry, 0.05)
    pad.build(g, "m_paving_oilyard", (0.94, 0.92, 0.9), var=0.14, wet=0.45)
    zf = pad.height
    # ---- the print hall: two-tone cladding (a dark blue-grey base, light grey above, a faded red band under the eaves),
    # rain streaks, rooflights, extract fans, two dock doors on the yard side (+X), a door to the bike shed
    frs, rp = clad_shed(g, hx0, hx1, hy0, hy1, hz, 5.0, rng, tint=(1.12, 1.12, 1.12), plinth=1.0,
                        openings=((1, 2.6, 3.0, 1.2, 3.2), (1, 6.7, 3.0, 1.2, 3.2), (0, 11.2, 1.0, 0.0, 2.1)),
                        bands=((1.0, 3.6, jit((0.62, 0.7, 0.8), rng, 0.03)), (7.2, 7.75, jit((1.15, 0.72, 0.62), rng, 0.03))), streaks=0.3)
    for i, f in enumerate(frs[:2]):
        g.push(f)
        dock_door(g, rng, open_frac=(0.92, 0.0)[i])
        g.pop()
    g.push(frs[2])
    pt.door(g, 1.0, 2.1, rng, col=jit(srgb("#3E5A6A"), rng, 0.05), frame_col=srgb("#5A5E60"), panels=1, steps=0, knob=True)
    g.pop()
    zr = rp.z_ridge
    for i, xx in enumerate((-7.0, -2.0)):
        g.box((xx - 0.6, 3.4, zr - 0.6), (xx + 0.6, 4.6, zr + 0.4), "m_zinc", srgb("#8A8E8E"))
        g.lathe([(0.0, zr + 0.4), (0.45, zr + 0.4), (0.45, zr + 1.3), (0.55, zr + 1.35), (0.55, zr + 1.5), (0.0, zr + 1.55)], 12, "m_zinc", srgb("#7A7E80"),
                center=(xx, 4.0, 0.0))
        g.anchor(f"steam_{'ab'[i]}", (xx, 4.0, zr + 1.7))
    g.lathe([(0.15, zr - 0.5), (0.15, zr + 2.4), (0.2, zr + 2.45), (0.0, zr + 2.5)], 10, "m_zinc", srgb("#5E6060"), center=(0.4, 5.4, 0.0))
    g.anchor("chimney_a", (0.4, 5.4, zr + 2.6))
    # the dock apron with bumpers, a canopy in the band's red over it
    g.box((hx1 + 0.05, hy0 + 0.4, -0.1), (hx1 + 1.4, hy1 - 0.4, 0.15), "m_stone_concrete", (0.74, 0.73, 0.7), skip=("z0",))
    cz = 5.8
    g.box((hx1, hy0 + 0.2, cz), (hx1 + 1.4, hy1 - 0.2, cz + 0.25), "m_cladding_roof", (1.0, 1.0, 1.0))
    g.box((hx1 + 1.38, hy0 + 0.2, cz - 0.35), (hx1 + 1.45, hy1 - 0.2, cz + 0.28), "m_alu", jit(srgb("#8A3A2E"), rng, 0.05))
    # ---- the reel store: an open-fronted canopy along the east edge, reels stacked under it two high
    rx0, rx1, ry0, ry1, rz = 8.9, 11.25, -2.6, 6.9, 4.6
    for yy in np.linspace(ry0 + 0.2, ry1 - 0.2, 4):
        for xx in (rx0 + 0.12, rx1 - 0.12):
            g.box((xx - 0.1, yy - 0.1, -0.1), (xx + 0.1, yy + 0.1, rz + (0.3 if xx > 10 else 0.0)), "m_paint", srgb("#4A5258"))
    g.hexa([(rx0 - 0.3, ry0, rz), (rx1 + 0.15, ry0, rz + 0.3), (rx1 + 0.15, ry1, rz + 0.3), (rx0 - 0.3, ry1, rz),
            (rx0 - 0.3, ry0, rz + 0.12), (rx1 + 0.15, ry0, rz + 0.42), (rx1 + 0.15, ry1, rz + 0.42), (rx0 - 0.3, ry1, rz + 0.12)],
           "m_cladding_roof", (0.95, 0.95, 0.95))
    g.box((rx0 - 0.34, ry0, rz - 0.3), (rx0 - 0.28, ry1, rz + 0.14), "m_alu", jit(srgb("#8A3A2E"), rng, 0.05))
    g.box((rx1 - 0.08, ry0, 0.0), (rx1 + 0.02, ry1, 2.2), "m_cladding", jit((1.12, 1.12, 1.12), rng, 0.03))       # back screen
    reel_stack(g, 10.1, (ry0 + ry1) / 2, zf(10.1, 2.0) - 0.02, 8.6, 2, rng, d=1.0, along="y")
    # ---- the car park in front of the yard: asphalt, white bay lines, kerbs, an island with planting and a lamp
    kx0, kx1, ky0, ky1 = -0.9, 11.3, -7.35, -3.9
    g.box((kx0, ky0, 0.02), (kx1, ky1, 0.11), "m_paving_oilyard", (0.62, 0.6, 0.58), skip=("z0",), uvoff=(rng.uniform(0, 4), 0))
    for (a_, b_) in (((kx0, ky0), (kx1, ky0)), ((kx0, ky0), (kx0, ky1))):
        g.box((min(a_[0], b_[0]) - 0.08, min(a_[1], b_[1]) - 0.08, 0.0), (max(a_[0], b_[0]) + 0.08, max(a_[1], b_[1]) + 0.08, 0.2), "m_stone_concrete",
              (0.82, 0.81, 0.78))
    ix0, ix1 = 7.7, 10.9                            # the island
    for k in range(4):                              # bays across the front, their ends to the kerb
        xx = kx0 + 0.15 + k * 2.6
        g.box((xx - 0.05, ky0 + 0.15, 0.11), (xx + 0.05, ky0 + 2.6, 0.115), "m_paint", (0.82, 0.8, 0.74))
    g.box((kx0 + 0.15, ky0 + 2.6, 0.11), (ix0 - 0.15, ky0 + 2.7, 0.115), "m_paint", (0.82, 0.8, 0.74))
    g.box((ix0, ky0 + 0.1, 0.0), (ix1, ky0 + 2.5, 0.22), "m_stone_concrete", (0.8, 0.79, 0.76))
    g.box((ix0 + 0.12, ky0 + 0.22, 0.2), (ix1 - 0.12, ky0 + 2.38, 0.24), "m_paving_mud", (0.42, 0.36, 0.3))
    for k in range(6):
        g.blob((ix0 + 0.5 + k * 0.45, ky0 + 1.3 + rng.uniform(-0.5, 0.5), 0.45), (0.38, 0.34, 0.32), "m_matte", jit(srgb("#3E4A2E"), rng, 0.12),
               seed=rng.randrange(999), detail=1, lump=0.3, flat_base=0.3, col_var=0.2)
    g.lathe([(0.08, 0.2), (0.06, 6.0), (0.0, 6.05)], 8, "m_zinc", srgb("#6E7272"), center=(ix0 + 0.4, ky0 + 0.6, 0.0))
    g.beam((ix0 + 0.4, ky0 + 0.6, 5.9), (ix0 + 0.4, ky0 + 1.6, 6.0), 0.08, 0.08, "m_zinc", srgb("#6E7272"), up=(1, 0, 0))
    g.box((ix0 + 0.28, ky0 + 1.5, 5.85), (ix0 + 0.52, ky0 + 2.1, 6.0), "m_zinc", srgb("#5A5E60"))
    g.anchor("light_carpark", (ix0 + 0.4, ky0 + 1.8, 5.8))
    # ---- the bike shed against the hall, by its door; wheelie bins against the office's end
    bx0_, bx1_ = -0.7, 1.9
    for xx in (bx0_ + 0.05, bx1_ - 0.05):
        g.box((xx - 0.04, -3.75, 0.0), (xx + 0.04, -3.67, 2.1), "m_zinc", srgb("#6E7272"))
    roof_pts = [(-2.45 - 1.3 * (1 - t), 2.0 + 0.45 * math.sin(math.pi * t)) for t in np.linspace(0, 1, 7)]       # a curved roof of clear sheet
    for (ya, za), (yb, zb) in zip(roof_pts[:-1], roof_pts[1:]):
        g.add([(bx0_, ya, za), (bx1_, ya, za), (bx1_, yb, zb), (bx0_, yb, zb)], [(0, 1, 2, 3)], "m_matte", (0.56, 0.6, 0.6))
        g.add([(bx0_, yb, zb), (bx1_, yb, zb), (bx1_, ya, za), (bx0_, ya, za)], [(0, 1, 2, 3)], "m_matte", (0.4, 0.42, 0.42))
    for k in range(4):
        bike(g, bx0_ + 0.45 + k * 0.6, -3.05, zf(0.5, -3.0) - 0.02, 0.0, rng)
    for k in range(3):
        g.box((ox1 + 0.1, -5.6 + k * 0.75, 0.05), (ox1 + 0.75, -5.0 + k * 0.75, 1.1), "m_paint", jit(rng.choice([srgb("#2E3A34"), srgb("#3A4A5A")]), rng, 0.06),
              bevel=True)
    # ---- the office: brown brick, dark ribbon windows each floor, a render band at the top, a glazed stair at the east end
    # with the entrance at its foot under a faded teal canopy; planters along the front
    osh = pt.Shell(ox0, oy0, ox1, oy1, -0.2, oz)
    L0 = ox1 - ox0
    ow = [osh.opening(0, (L0 - 2.4) / 2, L0 - 3.6, zz, 1.4, reveal=0.15) for zz in (1.0, 4.4)]
    ost = osh.opening(0, L0 - 1.3, 1.6, 0.0, oz - 1.0, reveal=0.15)
    ows = [osh.opening(3, (oy1 - oy0) / 2, 2.0, zz, 1.4, reveal=0.15) for zz in (1.0, 4.4)]

    def omat(k, s_, z):
        if z > oz - 1.0:
            return ("m_plaster_white", (0.86, 0.85, 0.82))
        return ("m_brick_buff", (0.7, 0.58, 0.48))
    osh.build(g, omat, walls=(0, 1, 3), zsplit=[oz - 1.0, oz], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.85 + 0.15 * min(max(v[2] / 1.4, 0), 1), cell=2.5,
              bevel=False)
    for f in ow:
        g.push(f)
        tk.ribbon(g, L0 - 3.6, 1.4, rng, bay=1.2, frame=srgb("#2E2A26"), glass="glass_window", depth=3.0, sill=True, sill_slot="m_stone_concrete", blinds=0.4)
        g.pop()
    for f in ows:
        g.push(f)
        tk.ribbon(g, 2.0, 1.4, rng, bay=1.0, frame=srgb("#2E2A26"), glass="glass_window", depth=2.0, sill=True, sill_slot="m_stone_concrete", blinds=0.3)
        g.pop()
    g.push(ost)
    tk.curtain(g, 1.6, oz - 1.0, rng, bay=0.8, floor=3.4, spandrel=0.25, mull=srgb("#2E2A26"), glass="glass_window", depth=1.5, blinds=0.0)
    g.anchor("door", g.xf((0.0, -1.7, 0.0)))
    g.pop()
    ex = ox1 - 1.3
    teal = jit(srgb("#3E7A78"), rng, 0.05)
    g.box((ex - 1.9, oy0 - 1.25, 2.75), (ex + 1.3, oy0 + 0.02, 2.95), "m_alu", srgb("#3A3A38"))
    g.box((ex - 1.95, oy0 - 1.3, 2.95), (ex + 1.35, oy0 - 0.02, 3.3), "m_alu", teal)
    for sx in (-1.75, 1.15):
        g.box((ex + sx - 0.06, oy0 - 1.18, -0.1), (ex + sx + 0.06, oy0 - 1.06, 2.75), "m_alu", srgb("#3A3A38"))
    tk.flat_roof(g, ox0, oy0, ox1, oy1, oz, rng, parapet=0.5, wall=0.25, parapet_slot="m_plaster_white", parapet_col=(0.86, 0.85, 0.82), coping="m_alu",
                 coping_col=srgb("#3A3A38"), surface="m_paving_gravel", col=(0.5, 0.5, 0.49), puddles=1, seed=seed + 1, edges=(0, 1, 3))
    tk.plant_room(g, ox0 + 1.0, oy0 + 0.8, ox0 + 3.4, oy1 - 0.8, oz, 1.6, rng, slot="m_cladding")
    tk.lane(g, -HX + 0.05, -HY + 0.05, kx0 - 0.1, oy0 + 0.05, rng, slot="m_paving_slab", col=(0.82, 0.8, 0.77), z=0.12, seed=seed + 2, puddles=0)
    for (px, w_) in ((-9.0, 2.6), (-6.0, 2.6)):
        g.box((px - w_ / 2, -7.25, 0.05), (px + w_ / 2, -6.55, 0.6), "m_brick_buff", (0.7, 0.58, 0.48), bevel=True)
        g.box((px - w_ / 2 + 0.08, -7.17, 0.5), (px + w_ / 2 - 0.08, -6.63, 0.55), "m_paving_mud", (0.42, 0.36, 0.3))
        for k in range(3):
            g.blob((px - w_ / 2 + 0.5 + k * 0.8, -6.9, 0.75), (0.36, 0.3, 0.3), "m_matte", jit(srgb("#44502E"), rng, 0.12), seed=rng.randrange(999), detail=1,
                   lump=0.3, flat_base=0.3, col_var=0.2)
    # the yard deck where the engine stacks the goods (pile_goods_*)
    pile = pile_anchors(g, "goods", (4.8, 7.2), (-1.8, 1.6, 5.0), zf)
    pr = random.Random(seed + 11)
    ik.weeds_along(P, (hx0 + 0.4, HY - 0.3), (hx1 - 0.2, HY - 0.3), pr, zf, every=1.1, off=(0.0, 0.15), side=1, big=0.0, skip=0.4)
    ik.weeds_along(P, (kx1 - 0.1, ky1 + 0.15), (kx0 + 0.2, ky1 + 0.15), pr, zf, every=1.3, off=(0.0, 0.1), side=1, big=0.0, skip=0.5)
    return {"main": g, "parts": [], "plants": keep_plants(P, HX, HY, (pile,)), "age": 0.5}


# ---------------------------------------------------------------- the forest of the 1980s

ik.slot("glass_cab", tex=None, tile=1.0, rough=0.06, flat=(0.04, 0.05, 0.06), alpha=0.3)


def tyre(g, at, r, w, rng, axis="x", col=None):
    """A forestry tyre: a fat carcass with rounded shoulders, chevron lugs round the tread, a steel rim in the machine's
    colour with its bolt circle, mud caked on the lower half. The axle along axis."""
    if axis == "x":
        fr = vg.frame(at, (0, 1, 0), (0, 0, 1), (1, 0, 0))
    else:
        fr = vg.frame(at, (1, 0, 0), (0, 0, 1), (0, 1, 0))
    rub = jit((0.07, 0.068, 0.064), rng, 0.08)
    g.push(fr)
    g.lathe([(r * 0.56, -w / 2 + 0.02), (r * 0.8, -w / 2 - 0.02), (r - 0.06, -w / 2 + 0.03), (r - 0.03, -w / 2 + 0.1), (r - 0.03, w / 2 - 0.1),
             (r - 0.06, w / 2 - 0.03), (r * 0.8, w / 2 + 0.02), (r * 0.56, w / 2 - 0.02)], 20, "nosnow_under", rub, cap_ends=False)
    rim = jit(col or srgb("#B39A3E"), rng, 0.06)
    for sgn in (-1, 1):
        zz = sgn * (w / 2 - 0.03)
        ring = [(0.0, zz), (r * 0.18, zz), (r * 0.2, zz - sgn * 0.03), (r * 0.56, zz - sgn * 0.03)]
        g.lathe(ring if sgn < 0 else ring[::-1], 14, "m_paint", tuple(c * 0.75 for c in rim) if False else rim, cap_ends=False)
        for k in range(8):                                   # wheel nuts
            a = 2 * math.pi * k / 8
            g.box((r * 0.26 * math.cos(a) - 0.02, r * 0.26 * math.sin(a) - 0.02, zz - 0.01 if sgn > 0 else zz - 0.03),
                  (r * 0.26 * math.cos(a) + 0.02, r * 0.26 * math.sin(a) + 0.02, zz + 0.03 if sgn > 0 else zz + 0.01), "m_iron", ik.SOOT)
    n = 18
    for k in range(n):                                       # chevron lugs, alternating from each shoulder
        a = 2 * math.pi * (k + 0.5 * (k % 2)) / n
        g.push(vg.frame((0, 0, 0), (math.cos(a), math.sin(a), 0), (-math.sin(a), math.cos(a), 0)))
        side = 1 if k % 2 else -1
        g.box((r - 0.04, -0.05, (0.02 if side > 0 else -w / 2 + 0.06)), (r + 0.035, 0.05, (w / 2 - 0.06 if side > 0 else -0.02)), "nosnow_under", rub,
              skip=("x0",))
        g.pop()
    g.pop()
    for _ in range(4):                                       # mud on the lower half of the outer face
        a = rng.uniform(math.pi * 1.15, math.pi * 1.85)
        o = np.array((1.0, 0.0, 0.0) if axis == "x" else (0.0, 1.0, 0.0)) * (w / 2 + 0.01) * rng.choice((-1, 1))
        d = np.array((0.0, math.cos(a), math.sin(a)) if axis == "x" else (math.cos(a), 0.0, math.sin(a))) * r * rng.uniform(0.6, 0.9)
        sz = rng.uniform(0.1, 0.22)
        g.blob(tuple(np.asarray(at, float) + o + d), (0.06 if axis == "x" else sz, sz if axis == "x" else 0.06, sz * 0.7), "m_matte",
               jit(srgb("#4A3E30"), rng, 0.1), seed=rng.randrange(9999), detail=0, lump=0.3)


def bogie_track(g, x, ya, yb, r, w, rng):
    """A bogie track: steel plates linked round the two wheels of a bogie (what lets a forwarder float on soft ground):
    a loop band round both tyres with a cross bar on every plate, rust brown and mud-packed."""
    R = r + 0.03
    path = []
    for t in np.linspace(0, 1, 7):
        path.append((ya + (yb - ya) * t, -R))
    for a in np.linspace(-math.pi / 2, math.pi / 2, 8)[1:]:
        path.append((yb + R * math.cos(a), R * math.sin(a)))
    for t in np.linspace(1, 0, 7)[1:]:
        path.append((ya + (yb - ya) * t, R))
    for a in np.linspace(math.pi / 2, 3 * math.pi / 2, 8)[1:]:
        path.append((ya + R * math.cos(a), R * math.sin(a)))
    pts = [(x, py, pz + r) for (py, pz) in path]
    col = jit(srgb("#4A3A2E"), rng, 0.08)
    g.sweep([(-0.025, -w / 2 - 0.04), (0.025, -w / 2 - 0.04), (0.025, w / 2 + 0.04), (-0.025, w / 2 + 0.04)], pts + [pts[0]], "m_iron", col, up=(1, 0, 0), caps=False)
    L = 2 * abs(yb - ya) + 2 * math.pi * R
    m = int(L / 0.28)
    for i in range(m):
        s_ = i * L / m
        if s_ < abs(yb - ya):
            py, pz, ny, nz = ya + s_ * np.sign(yb - ya), -R, 0.0, -1.0
        elif s_ < abs(yb - ya) + math.pi * R:
            a = -math.pi / 2 + (s_ - abs(yb - ya)) / R
            py, pz, ny, nz = yb + R * math.cos(a), R * math.sin(a), math.cos(a), math.sin(a)
        elif s_ < 2 * abs(yb - ya) + math.pi * R:
            py, pz, ny, nz = yb - (s_ - abs(yb - ya) - math.pi * R) * np.sign(yb - ya), R, 0.0, 1.0
        else:
            a = math.pi / 2 + (s_ - 2 * abs(yb - ya) - math.pi * R) / R
            py, pz, ny, nz = ya + R * math.cos(a), R * math.sin(a), math.cos(a), math.sin(a)
        c = (x, py + ny * 0.04, pz + nz * 0.04 + r)
        g.push(vg.frame(c, (1, 0, 0), (0, nz, -ny), (0, ny, nz)))
        g.box((-w / 2 - 0.05, -0.025, -0.01), (w / 2 + 0.05, 0.025, 0.05), "m_iron", jit(col, rng, 0.1), skip=("z0",))
        g.pop()


def chamfer_box(g, lo, hi, slot, col, ch=0.12):
    """A body panel box with its four vertical edges cut off (pressed steel, not a block)."""
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    ch = min(ch, (x1 - x0) / 3, (y1 - y0) / 3)
    out = [(x0 + ch, y0), (x1 - ch, y0), (x1, y0 + ch), (x1, y1 - ch), (x1 - ch, y1), (x0 + ch, y1), (x0, y1 - ch), (x0, y0 + ch)]
    g.prism(out, z0, z1, slot, col)
    top = [(x0 + ch + 0.06, y0 + 0.06), (x1 - ch - 0.06, y0 + 0.06), (x1 - 0.06, y0 + ch + 0.06), (x1 - 0.06, y1 - ch - 0.06), (x1 - ch - 0.06, y1 - 0.06),
           (x0 + ch + 0.06, y1 - 0.06), (x0 + 0.06, y1 - ch - 0.06), (x0 + 0.06, y0 + ch + 0.06)]
    g.prism(top, z1, z1 + 0.04, slot, tuple(c * 0.92 for c in col), cap_bottom=False)     # a raised lid seam


def paint_chips(g, rng, x0, x1, y, z0, z1, n, out=-1):
    """Chips and scrapes on a body side facing out along y (out = -1 or +1)."""
    for _ in range(n):
        x, z = rng.uniform(x0 + 0.1, x1 - 0.1), rng.uniform(z0 + 0.05, z1 - 0.05)
        w, h = rng.uniform(0.04, 0.2), rng.uniform(0.02, 0.08)
        yy = y + out * 0.004
        c = jit(rng.choice([srgb("#3A3430"), srgb("#5A4434"), srgb("#6A5A44")]), rng, 0.1)
        q = [(x, yy, z), (x + w, yy, z), (x + w, yy, z + h), (x, yy, z + h)]
        g.add(q if out < 0 else q[::-1], [(0, 1, 2, 3)], "m_matte", c)


def machine_cab(g, x0, x1, y0, y1, z0, z1, col, rng):
    """A forestry machine's cab: a steel frame, big glass all round (opaque dark glass), a roof with work lights."""
    dark = srgb("#232322")
    g.box((x0, y0, z0), (x1, y1, z0 + 0.35), "m_paint", col, bevel=True)
    g.box((x0 + 0.03, y0 + 0.03, z0 + 0.35), (x1 - 0.03, y1 - 0.03, z1 - 0.12), "glass_cab", (1, 1, 1))
    for (px, py) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
        g.box((px - 0.05, py - 0.05, z0 + 0.3), (px + 0.05, py + 0.05, z1 - 0.1), "m_paint", dark)
    g.box((x0 - 0.06, y0 - 0.08, z1 - 0.14), (x1 + 0.06, y1 + 0.08, z1), "m_paint", col, bevel=True)
    for xx in (x0 + 0.25, x1 - 0.25):
        g.box((xx - 0.09, y0 - 0.12, z1), (xx + 0.09, y0 + 0.02, z1 + 0.12), "m_alu", srgb("#2A2A28"))


def machine_details(g, rng, col, hood, cab, booms):
    """What makes a forestry machine read as a machine, not a block: louvred vents and a grille on the engine hood,
    steps and a grab handle up to the cab door, guard bars over the cab glass, mirrors, beacons, hydraulic hoses
    looping along the booms, mud thrown up the lower panels.
    hood (x0, x1, y0, y1, z_top); cab (x0, x1, y0, y1, z0, z1); booms [(a, b)]."""
    dark = srgb("#232322")
    hx0, hx1, hy0, hy1, hz = hood
    for k in range(6):                              # vents across the hood top
        yy = hy0 + 0.25 + k * (hy1 - hy0 - 0.5) / 5
        g.box((hx0 + 0.2, yy - 0.05, hz), (hx1 - 0.2, yy + 0.05, hz + 0.025), "m_paint", dark)
    for sx, xx in ((-1, hx0), (1, hx1)):            # side louvres
        for k in range(5):
            zz = hz - 0.3 - k * 0.12
            g.box((xx - 0.02 * (sx < 0), hy0 + 0.3, zz), (xx + 0.02 * (sx > 0), hy1 - 0.3, zz + 0.05), "m_paint", dark)
    cx0, cx1, cy0, cy1, cz0, cz1 = cab
    for k in range(3):                              # steps up to the door on the cab's -X side
        g.box((cx0 - 0.35, cy0 + 0.3, cz0 - 1.0 + k * 0.4), (cx0 - 0.05, cy0 + 0.9, cz0 - 0.96 + k * 0.4), "m_zinc", srgb("#5A5C5C"))
    g.beam((cx0 - 0.1, cy0 + 0.2, cz0 + 0.2), (cx0 - 0.1, cy0 + 0.2, cz1 - 0.4), 0.035, 0.035, "m_paint", srgb("#C8C2B0"), up=(1, 0, 0))
    for k in range(4):                              # guard bars over the front glass
        xx = cx0 + 0.15 + k * (cx1 - cx0 - 0.3) / 3
        g.box((xx - 0.02, cy0 - 0.08, cz0 + 0.4), (xx + 0.02, cy0 - 0.05, cz1 - 0.15), "m_paint", dark)
    for sx in (-1, 1):                              # mirrors on arms
        mx = cx0 - 0.25 if sx < 0 else cx1 + 0.25
        g.beam((cx0 if sx < 0 else cx1, cy0 + 0.1, cz1 - 0.5), (mx, cy0 - 0.15, cz1 - 0.5), 0.03, 0.03, "m_paint", dark, up=Z)
        g.box((mx - 0.04, cy0 - 0.25, cz1 - 0.75), (mx + 0.04, cy0 - 0.05, cz1 - 0.42), "m_paint", dark)
    g.lathe([(0.0, cz1), (0.07, cz1), (0.06, cz1 + 0.14), (0.0, cz1 + 0.16)], 8, "m_matte", srgb("#C87A2A"), center=(cx1 - 0.2, cy1 - 0.2, 0.0))   # beacon
    for (a, b) in booms:                            # hydraulic hoses sagging along each boom
        a, b = np.asarray(a, float), np.asarray(b, float)
        for off in (-0.12, 0.12):
            mid = (a + b) / 2 + np.array([0.0, 0.0, 0.18])
            o = np.array([off, 0.0, 0.0])
            ik.pipe(g, [a + o + np.array([0, 0, 0.25]), mid + o + np.array([0, 0, 0.12]), b + o + np.array([0, 0, 0.22])], 0.022, dark)


def harvester(g, x, y, z, heading, rng, stem_len=7.0):
    """A wheeled single-grip harvester at work: a front unit on a bogie of four wheels carrying the cab and the crane, an
    articulated rear unit over two big wheels with the engine; the crane reaching out, its head holding a stem being
    fed through and cut, offcuts of the crown beside it."""
    col = jit(srgb("#B39A3E"), rng, 0.05)
    dark = srgb("#2A2A28")
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    # rear unit (+Y): engine hood, two big wheels
    for sx in (-1, 1):
        tyre(g, (sx * 1.15, 2.4, 0.78), 0.78, 0.6, rng, col=col)
    chamfer_box(g, (-1.05, 1.2, 0.75), (1.05, 3.6, 1.9), "m_paint", col)
    chamfer_box(g, (-0.95, 2.6, 1.9), (0.95, 3.5, 2.21), "m_paint", col, ch=0.1)
    g.box((-0.9, 3.55, 1.0), (0.9, 3.65, 1.8), "m_alu", srgb("#3A3A38"))                        # radiator grille
    for k in range(7):
        g.box((-0.85, 3.64, 1.05 + k * 0.1), (0.85, 3.68, 1.09 + k * 0.1), "m_paint", dark)
    g.lathe([(0.06, 2.2), (0.06, 2.9), (0.08, 2.95), (0.0, 2.95)], 8, "m_iron", dark, center=(0.6, 2.2, 0.0))   # exhaust
    g.anchor("smoke_harvester", g.xf((0.6, 2.2, 3.0)))
    paint_chips(g, rng, -1.0, 1.0, 1.2, 0.8, 1.85, 14, out=-1)
    # front unit (-Y): bogies with tracks, chassis, cab, crane pillar
    for wy in (-1.1, -2.6):
        for sx in (-1, 1):
            tyre(g, (sx * 1.2, wy, 0.66), 0.66, 0.55, rng, col=col)
    for sx in (-1, 1):
        bogie_track(g, sx * 1.2, -2.6, -1.1, 0.66, 0.55, rng)
        chamfer_box(g, (sx * 1.2 - 0.18, -2.9, 0.45), (sx * 1.2 + 0.18, -0.8, 0.9), "m_paint", col, ch=0.06)      # bogie beams
    chamfer_box(g, (-0.9, -3.4, 0.8), (0.9, 0.8, 1.6), "m_paint", col)
    g.box((-0.25, 0.7, 0.9), (0.25, 1.3, 1.4), "m_iron", dark)                                   # the articulation
    paint_chips(g, rng, -0.85, 0.85, -3.4, 0.85, 1.55, 10, out=-1)
    machine_cab(g, -0.9, 0.7, -3.3, -1.6, 1.6, 3.6, col, rng)
    g.lathe([(0.0, 1.6), (0.45, 1.6), (0.38, 2.4), (0.0, 2.4)], 12, "m_paint", col, center=(0.4, -0.8, 0.0))   # the crane pillar
    p0 = np.array([0.4, -0.8, 2.3])
    p1 = np.array([2.6, -3.6, 4.3])                                                              # boom up and out to the right front
    p2 = np.array([4.8, -6.4, 2.0])
    g.beam(p0, p1, 0.32, 0.4, "m_paint", col, up=(0, 0, 1))
    g.beam(p1, p2, 0.26, 0.32, "m_paint", col, up=(0, 0, 1))
    g.beam(p0 + np.array([0.0, 0.0, -0.4]), p1 + np.array([-0.4, 0.5, -0.5]), 0.12, 0.12, "m_zinc", srgb("#9A9C9A"), up=Z)   # rams
    g.beam(p1 + np.array([0.0, 0.0, 0.3]), p2 + np.array([-0.5, 0.6, 0.6]), 0.1, 0.1, "m_zinc", srgb("#9A9C9A"), up=Z)
    machine_details(g, rng, col, (-1.05, 1.05, 1.2, 3.6, 1.9), (-0.9, 0.7, -3.3, -1.6, 1.6, 3.6), [(p0, p1), (p1, p2)])
    # the head: rotator and link under the boom tip, a frame with two feed-roller arms clasping the stem, curved
    # delimbing knives top and bottom, the measuring wheel, the saw box with its bar; yellow and black, scuffed bright
    h = p2 + np.array([0.0, 0.0, -0.75])
    g.lathe([(0.0, 0.42), (0.16, 0.42), (0.16, 0.7), (0.0, 0.7)], 10, "m_iron", dark, center=tuple(h))           # rotator
    g.push(vg.translate(*h) @ vg.rot_z(30))
    chamfer_box(g, (-0.4, -0.3, -0.45), (0.4, 0.3, 0.42), "m_paint", col, ch=0.1)
    g.box((-0.42, 0.28, -0.4), (0.42, 0.34, 0.38), "m_paint", dark)
    for sx in (-1, 1):                                   # feed-roller arms and their rollers
        g.beam((sx * 0.3, 0.0, 0.0), (sx * 0.62, -0.05, -0.55), 0.14, 0.18, "m_paint", col, up=(0, 1, 0))
        g.push(vg.frame((sx * 0.6, -0.05, -0.62), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.0, -0.17), (0.24, -0.17), (0.26, -0.1), (0.26, 0.1), (0.24, 0.17), (0.0, 0.17)], 14, "m_iron", dark)
        for k in range(10):                              # the rollers' steel studs
            a = 2 * math.pi * k / 10
            g.box((0.25 * math.cos(a) - 0.02, 0.25 * math.sin(a) - 0.02, -0.15), (0.25 * math.cos(a) + 0.02, 0.25 * math.sin(a) + 0.02, 0.15), "m_iron",
                  srgb("#6A6A66"))
        g.pop()
        for zk in (-0.15, -0.85):                        # delimbing knives curling round the stem
            pts = [(sx * (0.12 + 0.3 * math.sin(t)), 0.05, zk - 0.3 * (1 - math.cos(t))) for t in np.linspace(0, 1.4, 6)]
            for i in range(5):
                g.beam(pts[i], pts[i + 1], 0.05, 0.12, "m_iron", srgb("#7A7C7A") if i > 3 else dark, up=(0, 1, 0))
    g.lathe([(0.0, -0.06), (0.14, -0.06), (0.14, 0.06), (0.0, 0.06)], 10, "m_iron", dark, center=(0.0, 0.32, -0.2))   # measuring wheel
    g.box((-0.18, -0.28, -0.95), (0.18, 0.2, -0.7), "m_paint", dark)                               # saw box
    g.box((-0.04, -0.1, -0.92), (0.04, 0.95, -0.86), "m_zinc", srgb("#9A9C9A"))                    # the saw bar
    chips_n = 8
    for _ in range(chips_n):                             # bright scuffs where the head works against wood
        x, z = rng.uniform(-0.38, 0.38), rng.uniform(-0.4, 0.38)
        g.add([(x, -0.304, z), (x + 0.12, -0.304, z), (x + 0.12, -0.304, z + 0.05), (x, -0.304, z + 0.05)], [(0, 1, 2, 3)], "m_matte",
              jit(srgb("#8A8A84"), rng, 0.1))
    g.pop()
    d = np.array([math.cos(math.radians(heading + 30)), math.sin(math.radians(heading + 30)), 0.0])
    hw = g.xf(h)
    g.pop()
    return hw, d


def forwarder(g, x, y, z, heading, rng, loaded=True):
    """An eight-wheel forwarder: a front unit (cab, engine) and an articulated rear unit with a load bunk of steel
    stakes, a knuckle crane behind the cab folded over the load; the bunk full of logs cut to length."""
    col = jit(srgb("#3E5A3A"), rng, 0.05)
    dark = srgb("#2A2A28")
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    for wy in (-3.6, -2.2, 1.2, 2.6):
        for sx in (-1, 1):
            tyre(g, (sx * 1.2, wy, 0.66), 0.66, 0.55, rng, col=col)
    for (y0_, y1_) in ((-3.9, -1.9), (0.9, 2.9)):
        for sx in (-1, 1):
            chamfer_box(g, (sx * 1.2 - 0.18, y0_, 0.45), (sx * 1.2 + 0.18, y1_, 0.9), "m_paint", col, ch=0.06)
    for sx in (-1, 1):                                   # tracks on the rear bogies (the loaded end sinks most)
        bogie_track(g, sx * 1.2, 1.2, 2.6, 0.66, 0.55, rng)
    chamfer_box(g, (-1.0, -4.6, 0.8), (1.0, -1.2, 1.9), "m_paint", col)                       # engine and front frame
    paint_chips(g, rng, -0.95, 0.95, -4.6, 0.85, 1.85, 14, out=-1)
    for k in range(6):
        g.box((-0.85, -4.78, 1.05 + k * 0.11), (0.85, -4.74, 1.09 + k * 0.11), "m_paint", dark)
    g.box((-0.9, -4.75, 1.0), (0.9, -4.6, 1.75), "m_alu", srgb("#3A3A38"))
    machine_cab(g, -0.95, 0.75, -2.9, -1.3, 1.9, 3.7, col, rng)
    g.lathe([(0.06, 1.9), (0.06, 2.8), (0.08, 2.85), (0.0, 2.85)], 8, "m_iron", dark, center=(-0.75, -4.2, 0.0))
    g.anchor("smoke_forwarder", g.xf((-0.75, -4.2, 2.9)))
    g.box((-0.25, -1.2, 0.9), (0.25, -0.6, 1.4), "m_iron", dark)
    g.box((-0.85, -0.6, 0.9), (0.85, 3.6, 1.35), "m_paint", col, bevel=True)                  # the bunk's frame
    for yy in (-0.2, 1.4, 3.0):                                                                # stakes
        for sx in (-1, 1):
            g.beam((sx * 1.05, yy, 1.3), (sx * 1.22, yy, 3.0), 0.1, 0.12, "m_paint", dark, up=(0, 1, 0))
        g.box((-1.1, yy - 0.06, 1.25), (1.1, yy + 0.06, 1.38), "m_paint", dark)
    g.box((-1.1, -0.75, 1.3), (1.1, -0.6, 3.1), "m_paint", dark)                              # the headboard
    if loaded:
        rows = ((7, 1.55), (6, 1.95), (5, 2.33), (3, 2.7))
        for (n, zz) in rows:
            for k in range(n):
                r = rng.uniform(0.11, 0.17)
                xx = -0.95 + 0.14 + k * (1.9 - 0.28) / max(n - 1, 1) * (n / 7.0) + (7 - n) * 0.12
                log(g, (xx, -0.45 + rng.uniform(0, 0.15), zz), (xx + rng.uniform(-0.05, 0.05), 3.6 + rng.uniform(-0.2, 0.25), zz), r, r * 0.92, rng,
                    segs=7, fresh=1.0)
    # the crane folded over the load, its grapple resting on the logs
    g.lathe([(0.0, 1.35), (0.4, 1.35), (0.34, 2.2), (0.0, 2.2)], 12, "m_paint", col, center=(0.0, -0.95, 0.0))
    c0 = np.array([0.0, -0.95, 2.2])
    c1 = np.array([0.4, -0.2, 4.0])
    c2 = np.array([0.5, 2.6, 3.4])
    g.beam(c0, c1, 0.28, 0.34, "m_paint", col, up=(1, 0, 0))
    g.beam(c1, c2, 0.22, 0.28, "m_paint", col, up=(1, 0, 0))
    for sx in (-1, 1):
        g.beam(c2 + np.array([0, 0, -0.3]), c2 + np.array([sx * 0.45, 0.0, -0.75]), 0.1, 0.14, "m_iron", dark, up=(0, 1, 0))
    machine_details(g, rng, col, (-1.0, 1.0, -4.6, -3.0, 1.9), (-0.95, 0.75, -2.9, -1.3, 1.9, 3.7), [(c0, c1), (c1, c2)])
    g.pop()


def site_cabin(g, x, y, z, heading, rng):
    """A steel site cabin on blocks: profiled sides, a door with steps, two windows with grilles, a flat roof."""
    col = jit((0.86, 0.9, 0.94), rng, 0.04)
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    L, W, Hc = 6.0, 2.5, 2.6
    for xx in (-2.5, 0.0, 2.5):
        for yy in (-0.9, 0.9):
            g.box((xx - 0.2, yy - 0.2, -0.1), (xx + 0.2, yy + 0.2, 0.3), "m_stone_concrete", (0.7, 0.69, 0.66))
    g.box((-L / 2, -W / 2, 0.3), (L / 2, W / 2, 0.3 + Hc), "m_cladding", col)
    g.box((-L / 2 - 0.05, -W / 2 - 0.05, 0.3 + Hc), (L / 2 + 0.05, W / 2 + 0.05, 0.42 + Hc), "m_zinc", srgb("#6E7272"))
    g.box((-L / 2 + 0.6, -W / 2 - 0.02, 0.35), (-L / 2 + 1.5, -W / 2, 2.4), "m_paint", srgb("#4A5A62"), skip=("y1",))      # door
    for xx in (0.2, 1.9):
        g.box((xx, -W / 2 - 0.02, 1.3), (xx + 1.1, -W / 2, 2.2), "glass_window", (1, 1, 1), skip=("y1",))
        for k in range(4):
            g.box((xx + 0.05 + k * 0.33, -W / 2 - 0.05, 1.28), (xx + 0.08 + k * 0.33, -W / 2 - 0.02, 2.22), "m_zinc", srgb("#5A5E60"), skip=("y1",))
    for k in range(3):
        g.box((-L / 2 + 0.5, -W / 2 - 0.35 - k * 0.3, -0.05), (-L / 2 + 1.6, -W / 2 - 0.05 - k * 0.3, 0.3 - k * 0.1), "m_zinc", srgb("#6E7272"))
    g.lathe([(0.05, 0.3 + Hc), (0.05, 1.2 + Hc), (0.09, 1.25 + Hc), (0.0, 1.3 + Hc)], 8, "m_iron", srgb("#2A2826"), center=(L / 2 - 0.6, 0.6, 0.0))
    g.anchor("smoke_cabin", g.xf((L / 2 - 0.6, 0.6, 1.35 + Hc)))
    g.pop()


def fuel_bowser(g, x, y, z, heading, rng):
    """A diesel bowser on a skid: a rounded tank, a hose reel, a bund tray; oil drums beside it."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading))
    g.box((-1.3, -0.75, -0.05), (1.3, 0.75, 0.2), "m_paint", srgb("#2A2A28"))
    g.push(vg.frame((-1.15, 0.0, 0.85), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, 0.0), (0.6, 0.02), (0.62, 0.15), (0.62, 2.15), (0.6, 2.28), (0.0, 2.3)], 14, "m_paint", jit(srgb("#5A6A3A"), rng, 0.05))
    g.pop()
    g.pop()
    for k in range(4):
        g.lathe([(0.0, 0.0), (0.29, 0.0), (0.29, 0.88), (0.0, 0.88)], 12, "m_paint", jit(rng.choice([srgb("#2E4A6A"), srgb("#8A2A22"), srgb("#3A3A38")]), rng, 0.06),
                center=(x + 1.9 + (k % 2) * 0.62, y - 0.5 + (k // 2) * 0.62, z))


def build_forest_modern(seed=1980):
    """industry_forest_1980_a: a clear-felling in a spruce plantation, about 1980, on 4 x 4 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    H = 15.45
    P = []
    pad = ik.Pad(-H, H, -H, H, z=0.04, step=0.7, seed=seed, relief=0.06, water=(0.42, 0.36, 0.28))
    rx0, rx1 = -9.4, -5.0                                          # the gravel forest road from the gate
    pad.hole(rx0 + 0.6, -H - 1, rx1 - 0.6, 3.4)
    pad.hole(-4.4, -14.6, 2.3, -7.5)                                # the landing
    racks = [((-5.0, 5.0), (13.0, 12.5)), ((-5.0, 2.6), (13.0, 0.2))]    # extraction racks into the felling
    for (a, b) in racks:
        a, b = np.array(a), np.array(b)
        n = np.array([-(b - a)[1], (b - a)[0]]) / np.linalg.norm(b - a)
        for sgn in (-1, 1):
            pad.rut(a + n * sgn * 0.95, b + n * sgn * 0.95, hw=0.32, depth=0.09)

    def rack_tint(X, Y):
        k = np.zeros_like(X)
        for (a, b) in racks:
            a, b = np.array(a), np.array(b)
            d = b - a
            t = np.clip(((X - a[0]) * d[0] + (Y - a[1]) * d[1]) / float(d @ d), 0, 1)
            dist = np.hypot(X - (a[0] + t * d[0]), Y - (a[1] + t * d[1]))
            k = np.maximum(k, ik.smooth(1.0 - dist / 2.0))
        return np.stack([1.0 - 0.28 * k, 1.0 - 0.32 * k, 1.0 - 0.38 * k], 1)
    pad.tints.append(rack_tint)
    for (cx, cy, rx_, ry_) in ((3.6, 9.1, 1.0, 0.5), (9.4, 1.3, 0.8, 0.5), (-13.0, 9.0, 1.3, 0.7), (12.8, -10.0, 0.9, 0.5), (-12.6, -2.6, 0.8, 0.6),
                               (6.0, 4.4, 0.7, 0.4)):
        pad.dip(cx, cy, rx_, ry_, 0.08)
    pad.build(g, "m_paving_forest", (0.92, 0.9, 0.86), var=0.22, wet=0.5)
    road = ik.Pad(rx0, rx1, -H, 4.0, z=0.09, step=0.5, seed=seed + 1, relief=0.025, water=(0.42, 0.4, 0.36))
    for sx in (-0.75, 0.75):
        road.rut(((rx0 + rx1) / 2 + sx, -H), ((rx0 + rx1) / 2 + sx, 4.0), hw=0.3, depth=0.05)
    for (cx, cy) in ((-7.6, -11.4), (-6.6, -4.0), (-7.4, 1.8)):
        road.dip(cx, cy, 0.6, 0.9, 0.08)
    road.build(g, "m_paving_gravel", (0.82, 0.78, 0.72), var=0.2, wet=0.5)
    land = ik.Pad(-5.0, 2.9, -15.2, -6.9, z=0.1, step=0.5, seed=seed + 2, relief=0.006, water=(0.42, 0.4, 0.36))
    land.tints.append(lambda X, Y: np.stack([0.78 + 0.06 * np.sin(X * 1.7 + Y * 0.9), 0.72 + 0.05 * np.sin(X * 1.3 - Y * 1.1),
                                             0.64 + 0.04 * np.sin(X * 0.7 + Y * 1.9)], 1))      # bark scraps and mud trodden in
    land.build(g, "m_paving_gravel", (0.86, 0.82, 0.76), var=0.2, wet=0.4)
    zf = lambda x, y: (road.height(x, y) if (rx0 + 0.6 < x < rx1 - 0.6 and y < 3.4) else
                       land.height(x, y) if (-4.4 < x < 2.3 and -14.6 < y < -7.5) else pad.height(x, y))
    litter(g, zf, rng, (-15.1, 15.1, -15.1, 15.1), n=22, avoid=((rx0 - 0.4, rx1 + 0.4, -16.0, 4.6), (-5.4, 3.3, -15.4, -6.6), (6.0, 15.0, -15.0, -6.0)))
    # the landing: the stock block (pile_wood_*), and the roadside piles of saw logs on the far side of the road
    pile = pile_anchors(g, "wood", (-3.4, -1.0, 1.4), (-12.6, -9.2), land.height)
    for (y, L, D, H_) in ((-11.2, 4.2, 6.0, 2.4), (-4.6, 3.6, 5.2, 2.0)):
        log_pile(g, -12.2, y, zf(-12.2, y) - 0.03, L, D, H_, rng, fresh=rng.uniform(0.85, 1.0))
    # the machines: the forwarder bringing a load out along the road, the harvester at work in the felling
    forwarder(g, -7.2, -1.4, zf(-7.2, -1.4) - 0.02, 180.0, rng, loaded=True)
    h, d = harvester(g, 4.0, 4.6, zf(4.0, 4.6) - 0.02, 20.0, rng)
    hz_ = float(h[2]) - 0.4                          # the stem held in the head, butt just cut, the crown end sloping to the ground
    log(g, np.array([h[0], h[1], hz_]) - d * 1.2, np.array([h[0], h[1], 0.0]) + d * 6.0 + np.array([0.0, 0.0, zf(h[0] + d[0] * 6, h[1] + d[1] * 6) + 0.15]),
        0.26, 0.12, rng, segs=9, fresh=1.0)
    for k in range(4):                              # cut lengths dropped in a row along the rack
        p0 = np.array([5.5 + k * 1.8, 7.6 + k * 0.85, 0.0])
        p0[2] = zf(p0[0], p0[1]) + 0.2
        ang = math.radians(rng.uniform(-20, 20) + 110)
        e = np.array([math.cos(ang), math.sin(ang), 0.0]) * 4.2
        log(g, p0, p0 + e, 0.2, 0.17, rng, segs=8, fresh=1.0)
    # the rack's brash mats: the harvester lays the tops and limbs down ahead of itself, the forwarder runs on them
    for (a, b) in racks:
        a, b = np.array(a), np.array(b)
        L = np.linalg.norm(b - a)
        for f in np.arange(0.5, L, 1.6):
            q = a + (b - a) * f / L
            brash(g, q[0], q[1], zf(q[0], q[1]), 1.4, 1.0, rng, n=14)
    # stumps: low, fresh, in rows where the plantation stood
    stumps = []
    for i in range(9):
        for j in range(7):
            x, y = -3.0 + i * 2.1 + rng.uniform(-0.5, 0.5), -2.5 + j * 2.4 + rng.uniform(-0.5, 0.5)
            if not (-4.6 < x < 14.6 and -4.0 < y < 14.6):
                continue
            if rng.random() < 0.25 or math.hypot(x - 4.0, y - 4.6) < 3.6:
                continue
            stumps.append((x, y))
            stump(g, x, y, zf(x, y), rng.uniform(0.15, 0.24), rng.uniform(0.1, 0.22), rng, fresh=rng.uniform(0.7, 1.0))
    # the cabin, the bowser and drums, a chainsaw kit on a stump
    site_cabin(g, 10.4, -12.4, zf(10.4, -12.4), 0.0, rng)
    fuel_bowser(g, 9.6, -8.0, zf(9.6, -8.0) - 0.02, 0.0, rng)
    g.box((7.2, -9.0, zf(7.2, -9.0) + 0.0), (7.6, -8.7, zf(7.2, -9.0) + 0.3), "m_paint", srgb("#C8582A"))       # a fuel can
    # the anchors: the standing trees round the edge of the felling and the plantation not yet cut (the engine plants
    # spruce there), smoke, the gate
    trees = []
    for k in range(9):
        trees.append((-14.4 + k * 3.6 + rng.uniform(-0.5, 0.5), 14.3 + rng.uniform(-0.4, 0.3)))
    for k in range(4):
        trees.append((14.3 + rng.uniform(-0.4, 0.3), 10.6 - k * 3.6 + rng.uniform(-0.5, 0.5)))
    for k in range(7):
        trees.append((-14.3 + rng.uniform(-0.3, 0.4), 10.8 - k * 3.4 + rng.uniform(-0.5, 0.5)))
    for x in (-12.0, -9.0):                         # the plantation still standing west of the road's head
        for y in (5.4, 8.6, 11.6):
            trees.append((x + rng.uniform(-0.4, 0.4), y + rng.uniform(-0.4, 0.4)))
    trees = [t for t in trees if not any(math.hypot(t[0] - a, t[1] - b) < 1.3 for a, b in stumps)]
    for i, (x, y) in enumerate(trees):
        g.anchor(f"tree_{i}", (x, y, zf(x, y)))
    g.anchor("door", ((rx0 + rx1) / 2, -H - 0.5, 0.0))
    g.anchor("loading_a", (-1.0, -10.9, 0.0))
    pr = random.Random(seed + 11)
    for k in range(40):
        x, y = pr.uniform(-15.0, 15.0), pr.uniform(-15.0, 15.0)
        if rx0 - 0.4 < x < rx1 + 0.4 and y < 4.4:
            continue
        if 6.0 < x < 15.0 and -15.0 < y < -6.0:
            continue
        ik.plant(P, "grass_tuft_a", (x, y, zf(x, y) - 0.02), pr, pr.uniform(0.7, 1.0))
    return {"main": g, "parts": [], "plants": keep_plants(P, H, H, (pile,)), "age": 0.5}


# ---------------------------------------------------------------- registry

ASSETS = {
    "industry_forest_1900_a": dict(
        build=build_forest, category="building", footprint=[4, 4], footprint_m=[31.0, 31.0], age=0.55, bevel=0.008, strict=True,
        extra=dict(industry="forest", era="brick_and_steam", years=[1850, 1960], cargo={"produces": ["wood"]}, plot="industry"),
        cam={"far": dict(shot=(190.0, 135.0, 1.4, 40.0), target=(0, 0, 2.0)), "near": dict(shot=(50.0, 85.0, 2.0, 28.0), target=(0.0, -6.0, 1.5))},
        notes="A logging camp of about 1900 on 4 x 4 tiles: a winter's felling in a spruce plantation. Forest floor with stumps (fresh and "
              "greyed), heaps of brash, a skid road of churned mud with ruts and puddles from the gate (-Y) to the felling at the back, long "
              "stacks of spruce on bearers at the landing by the gate, two horse-drawn timber carriages (one loaded and chained), a portable "
              "steam engine belted to a rack saw bench with sawdust heaps, cordwood, two tarred woodmen's huts with stove pipes, a fire with a "
              "kettle, a chopping block, a tool rack, a felled stem being cross-cut. No standing trees in the mesh: the anchors tree_0..tree_N "
              "mark where the engine plants the flora area's spruce and pine (tree_spruce_*, tree_pine_*), round the clearing. Other anchors: "
              "smoke_engine (the portable engine's chimney, puffing while the saw runs), smoke_hut_a/b, smoke_fire, door (the gate), "
              "loading_a (the landing)." + _N),
}
ASSETS["industry_sawmill_1890_a"] = dict(
    build=build_sawmill, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.65, bevel=0.008, strict=True,
    extra=dict(industry="sawmill", era="brick_and_steam", years=[1850, 1955], cargo={"accepts": ["wood"]}, plot="industry"),
    cam={"far": dict(shot=(160.0, 135.0, 1.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(46.0, 85.0, 2.0, 26.0), target=(-2.0, -4.0, 2.5))},
    notes="A country steam sawmill of about 1890 on 3 x 3 tiles: an open-sided saw shed of timber posts with knee braces and a slate roof, "
          "boarded at the back and up the gables, with a rack bench (a log on its carriage at the circular saw, sawn boards coming off), "
          "line shafting and belts from a brick engine and boiler house (arched windows, a louvred gable vent, its door open on a glowing "
          "firebox: emit_hearth) and a 19 m round chimney behind; a log yard on skids at the back under a timber travelling gantry crane "
          "(a log hanging in its dogs); in front, sawn boards drying in stickered stacks under board roofs, a sawdust heap, a slab pile, "
          "sawn baulks, a cart being loaded at the gate in a post-and-rail fence. Anchors: chimney_a, steam_a (the engine's exhaust), "
          "light_firing, door (the gate)." + _N)
ASSETS["industry_papermill_1890_a"] = dict(
    build=build_papermill, category="building", footprint=[4, 4], footprint_m=[31.0, 31.0], age=0.7, bevel=0.008, strict=True,
    extra=dict(industry="paper_mill", era="brick_and_steam", years=[1850, 1960], cargo={"accepts": ["wood"], "produces": ["paper"]}, plot="industry"),
    cam={"far": dict(shot=(200.0, 135.0, 1.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(60.0, 85.0, 2.0, 26.0), target=(0.0, -6.0, 4.0))},
    notes="A brick paper mill of about 1890 on 4 x 4 tiles: a long machine house with round-headed iron windows, a louvred ridge "
          "lantern and a door open on the dark (the paper machines steam all the time: anchors steam_a..c on the ridge); a three-storey "
          "finishing house with sash windows, stone bands and a hoist over its loading doors, bales of rags and pulp below; a boiler house "
          "with its firing door open (emit_hearth, anchor light_firing) and a 32 m round chimney; a riveted sectional water tank on a brick "
          "tower; a stone-kerbed settling pond; a wood yard of pulpwood bolts in long ricks, the cut ends showing; a timber carriage on the "
          "setted lane from the gate in a low brick wall. Anchors: chimney_a, chimney_b (the finishing house fire), steam_a..c, "
          "light_firing, door." + _N)
ASSETS["industry_printworks_1910_a"] = dict(
    build=build_printworks, category="building", footprint=[3, 2], footprint_m=[23.0, 15.0], age=0.65, bevel=0.008, strict=True,
    extra=dict(industry="printing_works", era="brick_and_steam", years=[1895, 1970], cargo={"accepts": ["paper"], "produces": ["goods"]}, plot="industry"),
    cam={"far": dict(shot=(150.0, 135.0, 1.4, 40.0), target=(0, 0, 5.0)), "near": dict(shot=(46.0, 85.0, 2.0, 22.0), target=(0.0, -6.0, 5.0))},
    notes="An Edwardian printing works of about 1910 on 3 x 2 tiles, on a street: a three-storey front block of red brick over a "
          "terracotta ground floor, wide iron-framed windows in six bays with terracotta piers and bands, a round-arched entrance, a "
          "parapet with a raised blank panel (no lettering), a slate roof and end stacks; a carriage arch at the +X end into a setted "
          "loading yard with a raised dock under a canopy on iron brackets, reels of newsprint in torn kraft wrappers on the dock, the "
          "yard's deck kept clear for the goods (pile_goods_0..5, the engine's stock); behind the front, the press hall with a four-bay "
          "north-light roof (slated slopes, glazed faces to the north, +Y) and the 16 m square boiler stack rising through it. "
          "Anchors: chimney_a (boiler), chimney_b/c (the office fires), door (the entrance), pile_goods_*." + _N)
ASSETS["industry_sawmill_1975_a"] = dict(
    build=build_sawmill_modern, category="building", footprint=[3, 3], footprint_m=[23.0, 23.0], age=0.55, bevel=0.008, strict=True,
    extra=dict(industry="sawmill", era="concrete_and_sodium", years=[1955, 2100], cargo={"accepts": ["wood"]}, plot="industry"),
    cam={"far": dict(shot=(160.0, 135.0, 1.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(48.0, 85.0, 2.0, 26.0), target=(-3.0, -5.0, 3.0))},
    notes="A sawmill of the 1970s on 3 x 3 tiles: a portal-frame saw shed in profiled steel cladding on a concrete plinth, rooflights in "
          "its grey roof, a log infeed opening fed by a steel chain deck with logs on it, a roller shutter open for the packs; a log yard "
          "of big piles sorted by length (the photographed log-pile faces on their ends); a pedestal log loader whose slewing upper works "
          "(cab, counterweight, knuckle boom, grapple holding three logs) are a separate part: industry_sawmill_1975_a_crane, kind rocker "
          "about +Z at 'at' (anchor crane), modelled resting at heading_deg 175 (mid-arc), rocking +/- amplitude_deg 80 over the yard "
          "and the log deck (slew_arc_deg 95..255, never through the shed), period_s 40; three drying kilns with aluminium doors, fan housings and vents (anchors "
          "steam_kiln_*); a sawdust silo on legs with its cyclone and blower pipe (anchor dust_silo); a steel stack for the kiln boiler "
          "(chimney_a); the timber deck west of the gate kept clear for the engine's stock (pile_timber_0..5), packs of dried timber "
          "strapped and some wrapped to the east, a forklift, a palisade fence with the gate (door)." + _N)
ASSETS["industry_papermill_1975_a"] = dict(
    build=build_papermill_modern, category="building", footprint=[4, 4], footprint_m=[31.0, 31.0], age=0.55, bevel=0.008, strict=True,
    extra=dict(industry="paper_mill", era="concrete_and_sodium", years=[1955, 2100], cargo={"accepts": ["wood"], "produces": ["paper"]}, plot="industry"),
    cam={"far": dict(shot=(220.0, 135.0, 1.4, 40.0), target=(0, 0, 8.0)), "near": dict(shot=(70.0, 85.0, 2.0, 24.0), target=(2.0, -8.0, 4.0))},
    notes="A paper mill of the 1970s on 4 x 4 tiles: a long tall machine hall in cream profiled cladding on a concrete plinth with a "
          "strip of high windows and a raised dryer section whose four roof fans steam all the time (anchors steam_a..d); a concrete "
          "stock-preparation block with slot windows and a 21 m pulp tower; a covered chip conveyor gallery on trestles from the "
          "reclaim hopper to the top of the stock block; two chip piles on a concrete pad (industry_wood_chips); a boiler house with a "
          "45 m concrete stack banded red at the top (chimney_a) and a pipe bridge to the hall; a clarifier with its bridge; reels of "
          "paper stacked under a canopy at the hall (the photographed reel ends, industry_paper_reels), the deck south of the hall "
          "kept clear for the engine's stock (pile_paper_0..5), a forklift; a palisade fence with the gate (door)." + _N)
ASSETS["industry_printworks_1985_a"] = dict(
    build=build_printworks_modern, category="building", footprint=[3, 2], footprint_m=[23.0, 15.0], age=0.5, bevel=0.008, strict=True,
    extra=dict(industry="printing_works", era="concrete_and_sodium", years=[1965, 2100], cargo={"accepts": ["paper"], "produces": ["goods"]}, plot="industry"),
    cam={"far": dict(shot=(150.0, 135.0, 1.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(46.0, 85.0, 2.0, 24.0), target=(4.0, -3.0, 3.0))},
    notes="A print works of the 1980s on 3 x 2 tiles: a big-box print hall in blue-grey profiled cladding on a concrete plinth, "
          "rooflights and two extract fans (anchors steam_a/b), two loading dock doors on the yard side (+X) with black rubber "
          "shelters, bumpers and levellers (one shutter up on the dark), a dock apron under a canopy, the yard's deck kept clear for "
          "the goods (pile_goods_0..5, the engine's stock); reels of paper standing in the corner by the office, a stack of pallets, "
          "a skip of waste paper and wheelie bins; a two-storey office front of brown brick with dark ribbon "
          "windows, a coloured fascia band without lettering, a flat roof, the glazed entrance under a canopy (door), planters." + _N)
ASSETS["industry_forest_1980_a"] = dict(
    build=build_forest_modern, category="building", footprint=[4, 4], footprint_m=[31.0, 31.0], age=0.5, bevel=0.008, strict=True,
    extra=dict(industry="forest", era="concrete_and_sodium", years=[1955, 2100], cargo={"produces": ["wood"]}, plot="industry"),
    cam={"far": dict(shot=(190.0, 135.0, 1.4, 40.0), target=(0, 0, 2.0)), "near": dict(shot=(52.0, 85.0, 2.0, 28.0), target=(-3.0, -4.0, 1.5))},
    notes="A clear-felling in a spruce plantation of about 1980 on 4 x 4 tiles: a gravel forest road with ruts and puddles from "
          "the gate (-Y) to the felling, a levelled gravel landing beside it kept clear for the engine's stock (pile_wood_0..5), big "
          "roadside piles of saw logs across the road (the photographed log-pile faces, industry_log_ends); an eight-wheel forwarder "
          "bringing a load out along the road; a wheeled harvester at work in the felling, its head holding a stem with cut lengths "
          "dropped along the rack; two extraction racks rutted and laid with brash mats; low fresh stumps in the old planting rows; "
          "forest floor with litter and puddles; a steel site cabin on blocks, a diesel bowser and drums. No standing trees in the "
          "mesh: tree_0..tree_N mark where the engine plants the flora area's spruce (round the felling and the plantation still "
          "standing). Other anchors: smoke_harvester, smoke_forwarder, smoke_cabin, door (the gate), loading_a." + _N)
