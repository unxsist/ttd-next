"""church_a: the parish church of the village, its landmark. A west tower with a tall slated spire toward the street (-Y),
a nave under a steep slate roof, a lower chancel, a porch on the west side, pointed windows with tracery and dark leaded
glass, stepped buttresses, a gilded weathercock (a rotor part), and a walled churchyard with gravestones and yews.

Footprint 2 x 3 tiles (16 x 24 m; everything inside 15 x 23 m). About 30 m to the tip of the spire.
"""
import math
import random

import numpy as np

import mats
import parts as pt
import roof as rf
import vg

Z = np.array([0.0, 0.0, 1.0])
DRESS = (1.0, 0.98, 0.93)         # tint of m_ashlar_trim, which is dressed limestone already
RUBBLE = (1.0, 1.0, 1.0)
LEAD = mats.LEAD


def lancet(g, w, h, rise, rng, lights=2, depth=0.24, hood=True, louvres=False, jewel=True):
    """What fills a pointed opening: stone tracery, saddle bars, dark leaded glass with a hint of stained glass behind it."""
    arch = pt.arch_points(w, "point", rise, n=6)
    outline = [(-w / 2, 0.0), (w / 2, 0.0)] + [(-w / 2 + s, h + dz) for s, dz in reversed(arch)]

    def arch_z(x):
        s = x + w / 2
        for (a, b) in zip(arch[:-1], arch[1:]):
            if a[0] - 1e-9 <= s <= b[0] + 1e-9:
                t = (s - a[0]) / max(b[0] - a[0], 1e-9)
                return h + a[1] + (b[1] - a[1]) * t
        return h

    if louvres:
        n = int((h + rise * 0.7) / 0.22)
        for i in range(n):
            z = 0.1 + i * 0.22
            half = w / 2 - 0.02
            if z > h:
                # narrow with the arch
                half = max(0.05, min(half, (w / 2) * max(0.0, 1 - ((z - h) / rise) ** 1.4)))
            g.hexa([(-half, depth - 0.1, z), (half, depth - 0.1, z), (half, depth + 0.06, z + 0.13), (-half, depth + 0.06, z + 0.13),
                    (-half, depth - 0.1, z + 0.03), (half, depth - 0.1, z + 0.03), (half, depth + 0.06, z + 0.16), (-half, depth + 0.06, z + 0.16)], "m_matte",
                   vg.tint(mats.srgb("#5A6068"), rng, 0.08, 0.02))
        g.quad((-w / 2, depth + 0.1, 0), (w / 2, depth + 0.1, 0), (w / 2, depth + 0.1, h + rise), (-w / 2, depth + 0.1, h + rise), "nosnow_interior", mats.DARK)
    else:
        g.add([(x, depth, z) for x, z in outline], [tuple(range(len(outline)))], "glass_window")
        # the stained glass seen dimly through it: small panes of deep colour
        cols = [mats.srgb(c) for c in ("#1B2A4A", "#3A1620", "#2A3A22", "#4A3A16", "#1A2238", "#2E1A30")]
        nx, nz = max(2, int(w / 0.28)), max(3, int((h + rise) / 0.3))
        for i in range(nx):
            for j in range(nz):
                c = np.array(rng.choice(cols)) * (rng.uniform(0.5, 1.3) if jewel else 0.3)
                xa, xb = -w / 2 + w * i / nx, -w / 2 + w * (i + 1) / nx
                za, zb = (h + rise) * j / nz, (h + rise) * (j + 1) / nz
                g.quad((xa, depth + 0.08, za), (xb, depth + 0.08, za), (xb, depth + 0.08, zb), (xa, depth + 0.08, zb), "nosnow_interior", c)
        for zb in np.arange(0.5, h + rise * 0.5, 0.62):
            half = w / 2 if zb <= h else (w / 2) * 0.8
            g.box((-half, depth - 0.03, zb - 0.012), (half, depth - 0.006, zb + 0.012), "m_iron", mats.IRON)
    # tracery
    t = 0.11
    if lights >= 2:
        xs = [(-w / 2 + w * i / lights) for i in range(1, lights)]
        for x in xs:
            g.box((x - t / 2, depth - 0.1, 0.0), (x + t / 2, depth + 0.03, h - 0.02), "m_ashlar_trim", DRESS, bevel=True)
        # each light gets its own little pointed head; the mullions branch to the big arch
        for i in range(lights):
            xa, xb = -w / 2 + w * i / lights, -w / 2 + w * (i + 1) / lights
            xm = (xa + xb) / 2
            ztop = min(arch_z(xm) - 0.05, h + (xb - xa) * 0.75)
            for (p, q) in (((xa + (t / 2 if i else 0.0), h - 0.05), (xm, ztop)), ((xb - (t / 2 if i < lights - 1 else 0.0), h - 0.05), (xm, ztop))):
                g.beam((p[0], depth - 0.035, p[1]), (q[0], depth - 0.035, q[1]), t * 0.9, 0.12, "m_ashlar_trim", DRESS, up=(0, 1, 0), ext=(0.0, 0.03))
        for x in xs:
            za = arch_z(x) - 0.03
            ro = min(w / lights * 0.3, 0.24)
            zc = h + (w / lights) * 0.62 + ro * 0.6
            if za - zc > ro * 0.9:
                # a foiled circle in the spandrel: the plain Y of the first pass becomes geometric tracery
                g.push(vg.frame((x, depth - 0.035, zc), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
                g.lathe([(ro - 0.07, -0.06), (ro, -0.06), (ro, 0.06), (ro - 0.07, 0.06), (ro - 0.07, -0.06)], 14, "m_ashlar_trim", DRESS, cap_ends=False)
                for k in range(4):
                    a = math.pi / 4 + k * math.pi / 2
                    g.lathe([(0.0, -0.05), (0.028, -0.05), (0.028, 0.05), (0.0, 0.05)], 6, "m_ashlar_trim", DRESS, center=((ro - 0.07) * math.cos(a), (ro - 0.07) * math.sin(a), 0.0),
                            cap_ends=False)
                g.pop()
                g.box((x - t * 0.4, depth - 0.09, zc + ro - 0.02), (x + t * 0.4, depth + 0.02, za), "m_ashlar_trim", DRESS)
    if hood:
        hood_mould(g, [(-w / 2 + s, h + dz) for s, dz in arch], 0.0, h)
    # the sill: a sloped stone
    x = w / 2 + 0.06
    g.hexa([(-x, -0.06, -0.14), (x, -0.06, -0.14), (x, depth, -0.14), (-x, depth, -0.14), (-x, -0.06, -0.05), (x, -0.06, -0.05), (x, depth, 0.03), (-x, depth, 0.03)],
           "m_ashlar_trim", DRESS, bevel=True)


def buttress(g, w, stages, slope=0.45, slot="m_stone_ashlar", col=(0.97, 0.97, 0.97)):
    """A stepped buttress in the wall's frame (x along the wall, y into it): stages = [(depth, z_top)], each with a sloped weathering.
    Every stage is a little narrower than the one below and starts inside it, so nothing is coplanar."""
    z0 = -0.15
    for i, (d, z1) in enumerate(stages):
        ww = w - 0.07 * i
        g.hexa([(-ww / 2, -d, z0), (ww / 2, -d, z0), (ww / 2, 0.12, z0), (-ww / 2, 0.12, z0),
                (-ww / 2, -d, z1 - slope), (ww / 2, -d, z1 - slope), (ww / 2, 0.12, z1), (-ww / 2, 0.12, z1)], slot, col, bevel=True)
        g.hexa([(-ww / 2 - 0.035, -d - 0.045, z1 - slope - 0.045), (ww / 2 + 0.035, -d - 0.045, z1 - slope - 0.045), (ww / 2 + 0.035, 0.1, z1 + 0.012), (-ww / 2 - 0.035, 0.1, z1 + 0.012),
                (-ww / 2 - 0.035, -d - 0.045, z1 - slope + 0.04), (ww / 2 + 0.035, -d - 0.045, z1 - slope + 0.04), (ww / 2 + 0.035, 0.1, z1 + 0.095), (-ww / 2 - 0.035, 0.1, z1 + 0.095)],
               "m_ashlar_trim", DRESS)
        g.beam((-ww / 2 - 0.035, -d - 0.035, z1 - slope - 0.085), (ww / 2 + 0.035, -d - 0.035, z1 - slope - 0.085), 0.07, 0.06, "m_ashlar_trim", DRESS, up=Z, bevel=True)
        g.beam((-ww / 2 - 0.02, -d - 0.02, z1 - slope - 0.16), (ww / 2 + 0.02, -d - 0.02, z1 - slope - 0.16), 0.04, 0.05, "m_ashlar_trim", DRESS, up=Z)
        z0 = z1 - slope - 0.25


def hood_mould(g, pts, cx, cz, off=0.11, w=0.13, proud=0.07, y=-0.03):
    """A moulding swept round an arch head in one piece: pts are (x, z) along the arch, pushed out from (cx, cz) by off."""
    path = []
    for (x, z) in pts:
        d = np.array([x - cx, z - cz])
        ln = max(np.linalg.norm(d), 1e-6)
        path.append((x + d[0] / ln * off, y, z + d[1] / ln * off))
    path = [(path[0][0], y, path[0][1 + 1] - 0.16)] + path + [(path[-1][0], y, path[-1][2] - 0.16)]
    sec = [(-w / 2, -proud / 2), (w / 2, -proud / 2), (w / 2, proud / 2), (-w / 2, proud / 2)]
    g.sweep(sec, path, "m_ashlar_trim", DRESS, up=(0, 1, 0), bevel=True)


def gravestone(g, x, y, rng, h=None):
    h = h or rng.uniform(0.75, 1.25)
    w = rng.uniform(0.5, 0.7)
    kind = rng.choice(["round", "point", "square", "cross"])
    col = vg.tint(rng.choice([(0.95, 0.95, 0.95), (0.82, 0.82, 0.8), (1.0, 0.98, 0.94), (0.72, 0.72, 0.72)]), rng, 0.08, 0.03)
    m = vg.translate(x, y, 0) @ vg.rot_z(rng.uniform(-14, 14))
    lean = math.radians(rng.uniform(-7, 7))
    tilt = np.eye(4)
    tilt[1, 2] = math.tan(lean)
    tilt[0, 2] = math.tan(math.radians(rng.uniform(-3, 3)))
    g.push(m @ tilt)
    if kind == "cross":
        g.box((-0.09, -0.07, -0.15), (0.09, 0.07, h + 0.35), "m_ashlar_trim", col, bevel=True)
        g.box((-0.32, -0.065, h - 0.05), (0.32, 0.065, h + 0.12), "m_ashlar_trim", col, bevel=True)
        g.box((-0.3, -0.2, -0.15), (0.3, 0.2, 0.16), "m_ashlar_trim", tuple(c * 0.92 for c in col), bevel=True)
    else:
        if kind == "round":
            top = [(w / 2 * math.cos(a), h - w * 0.25 + w * 0.42 * math.sin(a)) for a in np.radians(np.linspace(0, 180, 7))]
        elif kind == "point":
            top = [(w / 2, h - w * 0.3), (0.0, h + 0.08), (-w / 2, h - w * 0.3)]
        else:
            top = [(w / 2, h - 0.12), (w / 2 - 0.1, h), (-w / 2 + 0.1, h), (-w / 2, h - 0.12)]
        prof = [(-w / 2, -0.2), (w / 2, -0.2)] + top
        g.extrude([(px, -0.055, pz) for px, pz in prof], (0, 0.11, 0), "m_ashlar_trim", col, bevel=True)
    g.pop()


def yew(g, x, y, rng, h=5.0, r=1.25):
    if not pt.PLANTING:
        return
    """A churchyard yew: dark, dense, a column of lumpy masses on a short reddish trunk."""
    g.tube([(x, y, -0.2), (x + rng.uniform(-0.05, 0.05), y, h * 0.3), (x, y, h * 0.55)], 0.2, "m_timber", (0.8, 0.6, 0.5), segs=7, scale=lambda t: 1.15 - 0.6 * t)
    dark = (0.5, 0.6, 0.5)
    n = 5
    for i in range(n):
        f = i / (n - 1)
        rr = r * (1.0 - 0.72 * f ** 1.3) * rng.uniform(0.9, 1.08)
        zc = h * (0.24 + 0.68 * f)
        g.blob((x + rng.uniform(-0.15, 0.15) * (1 - f), y + rng.uniform(-0.15, 0.15) * (1 - f), zc), (rr, rr * rng.uniform(0.9, 1.0), h * 0.2), "foliage_hedge",
               vg.tint(dark, rng, 0.1, 0.04), seed=rng.randrange(99999), detail=2 if i < 1 else 1, lump=0.3, freq=2.6, col_var=0.25)
    for _ in range(3):
        a = rng.uniform(0, 6.28)
        g.blob((x + r * 0.75 * math.cos(a), y + r * 0.75 * math.sin(a), h * rng.uniform(0.25, 0.45)), (r * 0.5, r * 0.5, h * 0.13), "foliage_hedge", vg.tint(dark, rng, 0.1, 0.04),
               seed=rng.randrange(99999), detail=1, lump=0.35, col_var=0.25)


def yard_wall(g, a, b, rng, h=0.95, th=0.34, gate=None, slot="m_stone_rubble"):
    """The churchyard wall: rubble with a cock-and-hen coping (stones on edge), one long run."""
    a3, b3 = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
    d = b3 - a3
    L = np.linalg.norm(d)
    t = d / L
    spans = [(0.0, L)] if not gate else [(0.0, gate[0]), (gate[1], L)]
    for (s0, s1) in spans:
        if s1 - s0 < 0.2:
            continue
        g.beam(a3 + t * s0 + Z * (h / 2 - 0.1), a3 + t * s1 + Z * (h / 2 - 0.1), th, h + 0.2, slot, (1, 1, 1), up=Z, bevel=True, uvoff=(rng.uniform(0, 2), 0), courses=True)
        n = max(1, int((s1 - s0) / 0.46))
        for i in range(n):
            c0, c1 = s0 + (s1 - s0) * i / n + 0.01, s0 + (s1 - s0) * (i + 1) / n - 0.01
            hh = rng.uniform(0.1, 0.19)
            g.beam(a3 + t * c0 + Z * (h + hh / 2 - 0.01), a3 + t * c1 + Z * (h + hh / 2 - 0.01), th * rng.uniform(0.82, 1.0), hh, "m_ashlar_trim",
                   vg.tint((0.9, 0.9, 0.88), rng, 0.1, 0.03), up=Z)


def weathercock():
    """The moving part: a gilded cock on an arrow, turning about Z. Origin at the pivot."""
    g = vg.Geo(5)
    gold = mats.srgb("#D8B04A")
    th = 0.03
    cock = [(-0.42, 0.34), (-0.3, 0.3), (-0.2, 0.2), (-0.02, 0.22), (0.1, 0.34), (0.16, 0.5), (0.14, 0.64), (0.2, 0.72), (0.3, 0.7), (0.26, 0.62), (0.36, 0.56), (0.27, 0.5),
            (0.3, 0.36), (0.22, 0.22), (0.1, 0.16), (-0.06, 0.12), (-0.2, 0.13), (-0.34, 0.2), (-0.5, 0.26), (-0.62, 0.42), (-0.66, 0.62), (-0.56, 0.52), (-0.5, 0.42)]
    # (a concave outline: fan it from a few convex pieces instead of one n-gon)
    body = [(-0.3, 0.3), (-0.2, 0.2), (-0.02, 0.22), (0.1, 0.34), (0.3, 0.36), (0.22, 0.22), (0.1, 0.16), (-0.06, 0.12), (-0.2, 0.13), (-0.34, 0.2)]
    head = [(0.1, 0.34), (0.16, 0.5), (0.14, 0.64), (0.2, 0.72), (0.3, 0.7), (0.26, 0.62), (0.36, 0.56), (0.27, 0.5), (0.3, 0.36)]
    tail = [(-0.34, 0.2), (-0.5, 0.26), (-0.62, 0.42), (-0.66, 0.62), (-0.56, 0.52), (-0.5, 0.42), (-0.42, 0.34), (-0.3, 0.3)]
    for poly in (body, head, tail):
        g.extrude([(x, -th / 2, z + 0.12) for x, z in poly], (0, th, 0), "m_brass", gold)
    g.box((-0.035, -0.035, 0.0), (0.035, 0.035, 0.3), "m_brass", gold)
    g.beam((-0.75, 0, 0.1), (0.75, 0, 0.1), 0.03, 0.035, "m_brass", gold, up=Z)
    g.extrude([(0.72, -0.012, 0.02), (0.95, -0.012, 0.1), (0.72, -0.012, 0.18)], (0, 0.024, 0), "m_brass", gold)
    g.extrude([(-0.95, -0.012, 0.0), (-0.72, -0.012, 0.1), (-0.95, -0.012, 0.2)], (0, 0.024, 0), "m_brass", gold)
    return g


def build_church(seed=3):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    slate = rf.style("slate", (0.95, 0.96, 1.0), w=0.32, gauge=0.24)
    uvo = (rng.uniform(0, 1.8), 0.0)

    def shade(v):
        t = min(max(v[2] / 2.0, 0.0), 1.0)
        return 0.82 + 0.18 * t * t * (3 - 2 * t)

    wall = ("m_stone_rubble", RUBBLE)
    # ------------------------------------------------------------ nave
    nx, ny0, ny1, nz = 3.8, -4.25, 5.2, 6.2
    nave_roof = rf.ridge_piece(-nx, nx, ny0, ny1, nz, 50.0, "y", (0.0, 0.0), oh=0.22, verge=(0.0, 0.1), verge_kind=(None, "plain"), sag=0.06, seed=seed)
    nave_roof.gutter_col = LEAD
    nave_roof.story = dict(new=0.03, slip=0.02, missing=1, patch=True)
    nave = pt.Shell(-nx, ny0, nx, ny1, -0.15, nave_roof.z_ridge)
    openings = []
    bays = [-2.75, 0.45, 3.65]     # y of the nave windows
    for k, wall_i in ((1, 1), (3, 3)):
        for by in bays:
            s = (by - ny0) if wall_i == 1 else (ny1 - by)
            if wall_i == 3 and abs(by - (-2.75)) < 0.1:
                continue   # the porch stands here
            openings.append((nave.opening(wall_i, s, 1.25, 2.0, 2.3, arch="point", rise=1.05, reveal=0.3), dict(w=1.25, h=2.3, rise=1.05, lights=2)))
    # the doorway inside the porch
    fr_pd = nave.opening(3, ny1 - (-2.75), 1.3, 0.12, 1.75, arch="point", rise=0.9, reveal=0.25)
    nave.build(g, wall, clip=nave_roof.wall_clip(), zsplit=[nz], uvoff=uvo, shade=shade, cell=3.5)
    # ------------------------------------------------------------ chancel
    cx, cy1, cz = 2.8, 9.7, 4.9
    ch_roof = rf.ridge_piece(-cx, cx, ny1, cy1, cz, 50.0, "y", (0.0, 0.0), oh=0.2, verge=(0.0, 0.1), verge_kind=(None, "plain"), sag=0.03, seed=seed + 1)
    ch_roof.gutter_col = LEAD
    ch_roof.story = dict(new=0.03, slip=0.02, missing=0, patch=False)
    chancel = pt.Shell(-cx, ny1, cx, cy1, -0.15, ch_roof.z_ridge)
    for wall_i in (1, 3):
        openings.append((chancel.opening(wall_i, (cy1 - ny1) / 2, 1.0, 1.9, 1.9, arch="point", rise=0.9, reveal=0.28), dict(w=1.0, h=1.9, rise=0.9, lights=2)))
    openings.append((chancel.opening(2, cx, 2.3, 2.0, 2.3, arch="point", rise=1.9, reveal=0.32), dict(w=2.3, h=2.3, rise=1.9, lights=3)))
    chancel.build(g, wall, clip=ch_roof.wall_clip(), zsplit=[cz], uvoff=(uvo[0] + 0.7, 0), walls=(1, 2, 3), shade=shade, cell=3.5)
    # ------------------------------------------------------------ tower
    tw, ty0, ty1, tz = 2.6, -9.5, -4.3, 15.2
    tower = pt.Shell(-tw, ty0, tw, ty1, -0.15, tz)
    fr_door = tower.opening(0, tw, 1.7, 0.15, 2.0, arch="point", rise=1.35, reveal=0.4)
    openings.append((tower.opening(0, tw, 1.3, 5.4, 2.0, arch="point", rise=1.1, reveal=0.3), dict(w=1.3, h=2.0, rise=1.1, lights=2)))
    for wall_i in (0, 1, 2, 3):
        for off in (-0.75, 0.75):
            openings.append((tower.opening(wall_i, tw + off, 0.85, 11.2, 1.7, arch="point", rise=0.75, reveal=0.3), dict(w=0.85, h=1.7, rise=0.75, lights=1, louvres=True, hood=False)))
    for wall_i in (1, 3):
        openings.append((tower.opening(wall_i, tw, 0.42, 7.3, 1.1, arch="point", rise=0.35, reveal=0.3), dict(w=0.42, h=1.1, rise=0.35, lights=1, hood=False, jewel=False)))
    tower.build(g, wall, zsplit=[2.0, 4.6, 9.9], uvoff=(uvo[0] + 0.3, 0), shade=shade, cell=6.0)
    for wall_i in (0, 1, 2, 3):
        g.push(tower.frame(wall_i, tw, 11.2))
        g.box((-1.42, -0.075, 2.62), (1.42, 0.06, 2.72), "m_ashlar_trim", DRESS, bevel=True)          # the label over the pair
        for sx in (-1, 1):
            g.box((sx * 1.42 - 0.05, -0.075, 2.2), (sx * 1.42 + 0.05, 0.06, 2.62), "m_ashlar_trim", DRESS, bevel=True)
            g.box((sx * 1.42 - 0.09, -0.085, 2.1), (sx * 1.42 + 0.09, 0.06, 2.2), "m_ashlar_trim", DRESS, bevel=True)
        g.box((-0.09, -0.05, -0.14), (0.09, 0.08, 1.7), "m_ashlar_trim", DRESS, bevel=True)                 # the shaft between the lights
        g.box((-0.13, -0.07, 1.7), (0.13, 0.08, 1.8), "m_ashlar_trim", DRESS, bevel=True)
        g.box((-1.3, -0.075, -0.152), (1.3, 0.1, -0.045), "m_ashlar_trim", DRESS, bevel=True)               # one sill for both
        g.pop()
    for z in (4.6, 9.9, 14.3):
        pt.band(g, tower, z, 0.16, 0.06, "m_ashlar_trim", DRESS)
    pt.band(g, tower, 0.75, 0.14, 0.09, "m_ashlar_trim", DRESS)
    pt.band(g, nave, 0.75, 0.14, 0.07, "m_ashlar_trim", DRESS, walls=(1, 3))
    pt.band(g, chancel, 0.75, 0.14, 0.07, "m_ashlar_trim", DRESS, walls=(1, 2, 3))
    pt.quoins(g, tower, corners=(0, 1, 2, 3), z0=10.95, z1=14.2, col=DRESS, size=(0.6, 0.34, 0.36), proud=0.03)
    pt.quoins(g, chancel, corners=(2, 3), z0=0.95, z1=cz - 0.1, col=DRESS, size=(0.5, 0.3, 0.33), proud=0.025)
    # windows
    for fr, o in openings:
        g.push(fr)
        lancet(g, o["w"], o["h"], o["rise"], rng, lights=o["lights"], louvres=o.get("louvres", False), hood=o.get("hood", True), jewel=o.get("jewel", True))
        g.pop()
    # west door: oak planks in a pointed frame, iron straps
    g.push(fr_door)
    arch = pt.arch_points(1.7, "point", 1.35)
    outline = [(-0.85, 0.0), (0.85, 0.0)] + [(-0.85 + s, 2.0 + dz) for s, dz in reversed(arch)]
    g.add([(x, 0.3, z) for x, z in outline], [tuple(range(len(outline)))], "m_timber", (1.0, 0.9, 0.78), uv=[(x, z) for x, z in outline])
    for i in range(1, 8):
        x = -0.85 + 1.7 * i / 8
        g.box((x - 0.008, 0.285, 0.0), (x + 0.008, 0.3, 2.0 + 1.35 * max(0.0, 1 - abs(x) / 0.85) ** 0.7 - 0.05), "m_paint", (0.05, 0.04, 0.03))
    for zb in (0.5, 1.5):
        for sgn in (-1, 1):
            g.box((min(sgn * 0.83, sgn * 0.12), 0.27, zb), (max(sgn * 0.83, sgn * 0.12), 0.288, zb + 0.07), "m_iron", mats.IRON)
    g.lathe([(0.0, 0.0), (0.05, 0.0), (0.06, 0.02), (0.0, 0.035)], 8, "m_iron", mats.IRON, center=(0.12, 0.26, 1.05))
    hood_mould(g, [(-0.85 + s, 2.0 + dz) for s, dz in arch], 0.0, 2.0, off=0.13, w=0.17, proud=0.09, y=-0.04)
    for i in range(2):
        g.box((-1.25 - 0.2 * i, -0.75 - 0.32 * i, -0.2), (1.25 + 0.2 * i, 0.3, 0.15 - 0.15 * i), "m_ashlar_trim", vg.tint(mats.STONE_GREY, rng, 0.04), bevel=True)
    g.anchor("door", (0, -1.2, 0))
    g.pop()
    # ------------------------------------------------------------ buttresses
    for wall_i in (1, 3):
        for by in (-1.15, 2.05, 4.95):
            s = (by - ny0) if wall_i == 1 else (ny1 - by)
            if wall_i == 3 and by < 0:
                continue
            g.push(nave.frame(wall_i, s, 0))
            buttress(g, 0.62, [(0.95, 3.1), (0.6, 5.3)])
            g.pop()
    for wall_i, s in ((2, 0.35), (2, 2 * cx - 0.35), (1, cy1 - ny1 - 0.35), (3, 0.35)):
        g.push(chancel.frame(wall_i, s, 0))
        buttress(g, 0.58, [(0.8, 2.6), (0.5, 4.2)])
        g.pop()
    L = 2 * tw
    for wall_i in (0, 1, 2, 3):
        for s in (0.42, L - 0.42):
            if wall_i == 2:
                continue   # the nave is there
            g.push(tower.frame(wall_i, s, 0))
            buttress(g, 0.6, [(0.85, 4.1), (0.58, 7.9), (0.36, 10.7)], slope=0.55)
            g.pop()
    # ------------------------------------------------------------ porch (on the west side of the nave, gable toward -X)
    px0, px1, py0, py1, pz = -6.1, -nx, -3.95, -1.55, 2.5
    porch_roof = rf.ridge_piece(px0, px1, py0, py1, pz, 50.0, "x", (0.0, 0.0), oh=0.16, verge=(0.14, 0.0), verge_kind=("plain", None), gutter=False, sag=0.0, seed=seed + 2)
    porch_roof.ridge_scale = 0.8
    porch = pt.Shell(px0, py0, px1, py1, -0.15, porch_roof.z_ridge)
    fr_po = porch.opening(3, (py1 - py0) / 2, 1.35, 0.12, 1.55, arch="point", rise=0.95, reveal=0.32)
    porch.build(g, wall, clip=porch_roof.wall_clip(), zsplit=[pz], uvoff=(uvo[0] + 1.3, 0), walls=(0, 2, 3), shade=shade, cell=3.5)
    g.push(fr_po)
    hood_mould(g, [(-0.675 + s, 1.55 + dz) for s, dz in pt.arch_points(1.35, "point", 0.95)], 0.0, 1.55, y=-0.035)
    g.box((-0.95, -0.5, -0.2), (0.95, 0.3, 0.12), "m_ashlar_trim", mats.STONE_GREY, bevel=True)
    g.pop()
    # inside the porch: a dark floor and the inner door
    g.box((px0 + 0.3, py0 + 0.3, 0.0), (px1, py1 - 0.3, 0.1), "m_ashlar_trim", tuple(c * 0.6 for c in mats.STONE_GREY))
    g.push(fr_pd)
    arch = pt.arch_points(1.3, "point", 0.9)
    outline = [(-0.65, 0.0), (0.65, 0.0)] + [(-0.65 + s, 1.75 + dz) for s, dz in reversed(arch)]
    g.add([(x, 0.2, z) for x, z in outline], [tuple(range(len(outline)))], "m_timber", (0.7, 0.62, 0.55), uv=[(x, z) for x, z in outline])
    g.pop()
    g.quad((px0 + 0.25, py0 + 0.25, pz + 0.3), (px1, py0 + 0.25, pz + 0.3), (px1, py1 - 0.25, pz + 0.3), (px0 + 0.25, py1 - 0.25, pz + 0.3), "nosnow_interior", mats.DARK)
    # ------------------------------------------------------------ roofs
    for piece in (nave_roof, ch_roof, porch_roof):
        rf.build(g, [piece], slate, seed=seed + int(piece.z_plate * 10))
    # the nave's east gable stands a little above the chancel roof: a coped parapet with a cross
    zr = nave_roof.z_ridge
    for sgn in (-1, 1):
        a = np.array([sgn * (nx + 0.12), ny1 + 0.02, nz - 0.25])
        b = np.array([0.0, ny1 + 0.02, zr + 0.22])
        g.beam(a, b, 0.42, 0.13, "m_ashlar_trim", DRESS, up=Z, anchor="bottom", bevel=True, ext=(0.1, 0.0))
        a = np.array([sgn * (cx + 0.1), cy1 + 0.02, cz - 0.22])
        b = np.array([0.0, cy1 + 0.02, ch_roof.z_ridge + 0.2])
        g.beam(a, b, 0.4, 0.12, "m_ashlar_trim", DRESS, up=Z, anchor="bottom", bevel=True, ext=(0.1, 0.0))
    for (yy, zz) in ((ny1 + 0.02, zr + 0.3), (cy1 + 0.02, ch_roof.z_ridge + 0.28)):
        g.box((-0.07, yy - 0.06, zz - 0.1), (0.07, yy + 0.06, zz + 0.85), "m_ashlar_trim", DRESS, bevel=True)
        g.box((-0.3, yy - 0.055, zz + 0.4), (0.3, yy + 0.055, zz + 0.54), "m_ashlar_trim", DRESS, bevel=True)
    # ------------------------------------------------------------ tower top: parapet, pinnacles, spire
    zt = tz
    g.box((-tw + 0.25, ty0 + 0.25, zt - 0.6), (tw - 0.25, ty1 - 0.25, zt - 0.45), "m_matte", LEAD)
    pt.band(g, tower, zt - 0.02, 0.2, 0.1, "m_ashlar_trim", DRESS)
    par_h = 1.25
    for wall_i in (0, 1, 2, 3):
        n = 5
        for i in range(n):
            s0, s1 = L * i / n + 0.02, L * (i + 1) / n - 0.02
            mer = i % 2 == 0
            a = tower.point(wall_i, s0, 0, -0.14)
            b = tower.point(wall_i, s1, 0, -0.14)
            hh = par_h if mer else par_h * 0.55
            g.beam(a + Z * (zt + 0.18 + hh / 2), b + Z * (zt + 0.18 + hh / 2), 0.36, hh, "m_stone_ashlar", vg.tint((0.97, 0.97, 0.97), rng, 0.04, 0.01), up=Z, bevel=True,
                   uvoff=(rng.uniform(0, 2), 0), courses=True)
            g.beam(a + Z * (zt + 0.18 + hh + 0.04), b + Z * (zt + 0.18 + hh + 0.04), 0.46, 0.09, "m_ashlar_trim", DRESS, up=Z, ext=(0.03, 0.03))
    for (sx, sy) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        px, py = sx * (tw - 0.12), (ty0 + ty1) / 2 + sy * (tw - 0.12)
        g.box((px - 0.3, py - 0.3, zt + 0.1), (px + 0.3, py + 0.3, zt + 2.3), "m_stone_ashlar", (0.97, 0.97, 0.97), bevel=True, uvoff=(rng.uniform(0, 2), 0))
        g.box((px - 0.37, py - 0.37, zt + 2.3), (px + 0.37, py + 0.37, zt + 2.42), "m_ashlar_trim", DRESS, bevel=True)
        g.add([(px - 0.3, py - 0.3, zt + 2.42), (px + 0.3, py - 0.3, zt + 2.42), (px + 0.3, py + 0.3, zt + 2.42), (px - 0.3, py + 0.3, zt + 2.42), (px, py, zt + 4.1)],
              [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], "m_ashlar_trim", DRESS)
        g.lathe([(0.0, 0.0), (0.09, 0.03), (0.11, 0.1), (0.07, 0.17), (0.0, 0.2)], 8, "m_ashlar_trim", DRESS, center=(px, py, zt + 4.03))
    tcx, tcy = 0.0, (ty0 + ty1) / 2
    sp_base, sp_h, sp_r = zt - 0.35, 14.3, 2.42
    spire = rf.cone_piece(tcx, tcy, sp_r, sp_base, sp_h, n=8, seed=seed + 9)
    sty_sp = rf.style("slate", (0.9, 0.92, 0.98), hip_scale=0.5, ridge_tint=(0.75, 0.76, 0.8), ridge_len=0.7, var=0.17, w=0.36, gauge=0.27)
    rf.build(g, [spire], sty_sp, seed=seed + 9)
    # lucarnes: four little gabled openings low on the spire, for the silhouette
    apo = sp_r * math.cos(math.pi / 8)
    for k in range(4):
        ang = math.radians(90 * k)
        zl = sp_base + 2.3
        rr = apo * (1 - (zl - sp_base) / sp_h)
        g.push(vg.translate(tcx, tcy, 0) @ vg.rot_z(math.degrees(ang) - 90))
        # local: -Y points out of the spire face
        y0l = -rr - 0.38
        g.hexa([(-0.36, y0l, zl), (0.36, y0l, zl), (0.36, -rr + 0.5, zl), (-0.36, -rr + 0.5, zl), (-0.36, y0l, zl + 0.95), (0.36, y0l, zl + 0.95), (0.36, -rr + 0.75, zl + 0.95),
                (-0.36, -rr + 0.75, zl + 0.95)], "m_ashlar_trim", DRESS, bevel=True)
        g.add([(-0.46, y0l - 0.06, zl + 0.93), (0.46, y0l - 0.06, zl + 0.93), (0.0, y0l - 0.06, zl + 1.75), (-0.46, -rr + 0.8, zl + 0.93), (0.46, -rr + 0.8, zl + 0.93), (0.0, -rr + 1.05, zl + 1.75)],
              [(0, 1, 2), (1, 4, 5, 2), (3, 0, 2, 5), (4, 3, 5)], "m_matte", LEAD)
        g.box((-0.2, y0l - 0.01, zl + 0.12), (0.2, y0l + 0.02, zl + 0.85), "nosnow_interior", mats.DARK)
        for zz in np.arange(zl + 0.18, zl + 0.82, 0.16):
            g.box((-0.2, y0l - 0.03, zz), (0.2, y0l + 0.0, zz + 0.05), "m_matte", mats.srgb("#5A6068"))
        g.pop()
    # the finial: a lead cap, a ball, the rod with the compass arms; the cock turns on top
    ztip = sp_base + sp_h
    g.lathe([(0.2, -0.9), (0.14, -0.3), (0.1, 0.0), (0.06, 0.15), (0.0, 0.2)], 8, "m_matte", LEAD, center=(tcx, tcy, ztip), cap_ends=False)
    gold = mats.srgb("#D8B04A")
    g.lathe([(0.0, 0.0), (0.1, 0.03), (0.17, 0.14), (0.17, 0.2), (0.1, 0.31), (0.0, 0.34)], 10, "m_brass", gold, center=(tcx, tcy, ztip + 0.1))
    g.box((tcx - 0.025, tcy - 0.025, ztip + 0.3), (tcx + 0.025, tcy + 0.025, ztip + 1.45), "m_iron", mats.IRON)
    for (dx, dy) in ((1, 0), (0, 1)):
        g.beam((tcx - dx * 0.5, tcy - dy * 0.5, ztip + 0.9), (tcx + dx * 0.5, tcy + dy * 0.5, ztip + 0.9), 0.025, 0.025, "m_iron", mats.IRON, up=Z)
        for sgn in (-1, 1):
            g.lathe([(0.0, 0.0), (0.045, 0.03), (0.045, 0.06), (0.0, 0.09)], 6, "m_brass", gold, center=(tcx + sgn * dx * 0.5, tcy + sgn * dy * 0.5, ztip + 0.86))
    cock_at = [tcx, tcy, round(ztip + 1.45, 3)]
    g.anchor("bell", (tcx, tcy, 12.2))
    # ------------------------------------------------------------ churchyard
    X, Y = 7.3, 11.3
    yard_wall(g, (-X, -Y), (X, -Y), rng, gate=(X - 1.1, X + 1.1))
    yard_wall(g, (X, -Y), (X, Y), rng)
    yard_wall(g, (X, Y), (-X, Y), rng)
    yard_wall(g, (-X, Y), (-X, -Y), rng)
    for gx in (-1.3, 1.3):
        pt.pier(g, gx, -Y + 0.1, 1.45, "m_stone_ashlar", (0.97, 0.97, 0.97), rng, w=0.44, cap_col=DRESS, ball=True)
    pt.iron_gate(g, (-1.05, -Y), (-1.05 + 1.0 * math.cos(1.0), -Y + 1.0 * math.sin(1.0)), h=1.15)
    pt.iron_gate(g, (1.05, -Y), (1.05 - 1.0 * math.cos(1.2), -Y + 1.0 * math.sin(1.2)), h=1.15)
    pt.path(g, (0.0, -Y + 0.1), (0.0, ty0 - 1.2), rng, w=1.5)
    pt.path(g, (-0.9, ty0 - 1.6), (-6.6, -2.75 - 3.4), rng, w=1.0)
    pt.path(g, (-6.75, -5.9), (-6.75, -3.2), rng, w=1.0)
    spots = [(-5.6, -9.2), (-4.3, -8.0), (-5.9, -7.0), (4.2, -9.4), (5.6, -8.3), (4.6, -6.9), (6.0, -5.6), (5.2, -3.6), (6.1, -1.4), (5.0, 0.9), (6.0, 3.0), (5.1, 5.6),
             (-5.8, 2.2), (-5.0, 4.4), (-6.1, 6.5), (4.6, 8.4), (-4.4, 8.8), (5.9, 9.9)]
    for (sx, sy) in spots:
        gravestone(g, sx + rng.uniform(-0.25, 0.25), sy + rng.uniform(-0.25, 0.25), rng)
    # a table tomb
    g.box((3.6, -2.4, -0.1), (5.4, -1.5, 0.62), "m_stone_ashlar", (0.9, 0.9, 0.88), bevel=True)
    g.box((3.5, -2.5, 0.62), (5.5, -1.4, 0.74), "m_ashlar_trim", mats.STONE_GREY, bevel=True)
    yew(g, -5.4, 9.2, rng, h=5.6, r=1.35)
    yew(g, 5.6, 7.0, rng, h=4.6, r=1.15)
    yew(g, 5.9, -10.1 + 0.6, rng, h=3.4, r=0.9)
    return {"main": g, "parts": [dict(mesh="church_a_weathercock", kind="rotor", at=cock_at, axis=[0, 0, 1], geo=weathercock(),
                                      note="turns freely about Z with the wind; the arrow points into the wind (+X is its head at 0 degrees)")]}
