"""industry_mill_1880_a: a five-storey brick spinning mill of the 1880s by the railway, and industry_mill_1880_a_loft, the
same mill converted to flats about 1995 (era bible 7.1 and 7.4: "becomes lofts in 1995").

6 x 3 tiles (48 x 24 m), front (-Y) to the street and the yard. From the game camera:
  - the mill: 11 bays of iron-framed windows on five floors between brick piers, buff bands at the floors, a stone
    cornice, a long slate roof; the taking-in doors stacked in one bay with a jib at the top;
  - the stair and water tower at the east end with its corbelled top, arched tank stage and pyramid roof;
  - the engine house (tall round-headed windows, a great round window in its gable), the boiler house, the square
    chimney of 40 m;
  - a setted yard behind gate piers with the timekeeper's lodge, a cart, cotton bales by the hoist, a gas lamp.
The loft: new dark windows, steel and glass balconies, roof lights, the boiler house replaced by a glass entrance,
the chimney cleaned, the yard paved in slabs and planted, bicycles where the bales were.
"""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf

import more
import contextlib


@contextlib.contextmanager
def flat(g):
    """Everything added inside stays unbevelled. From the game camera an 8 mm bevel is below a pixel, and round a mill's
    hundred and fifty windows, its quoins and reveals it cost some 40,000 triangles (2026-11-14). The chimney keeps its
    bevels."""
    oadd = vg.Geo.add
    g.add = lambda verts, faces, mat, col=(1, 1, 1), uv=None, bevel=False, *a, **kw: oadd(g, verts, faces, mat, col, uv, False, *a, **kw)
    try:
        yield
    finally:
        del g.add

X0, X1, Y0, Y1 = -22.5, 10.5, -5.0, 10.5
FLOORS = [0.0, 4.2, 7.8, 11.4, 15.0]
ZP = 18.6
BAY = 3.0


def mill_window(g, w, h, rng, loft=False, head="arch"):
    if loft:
        # a new double-glazed window in dark grey aluminium: two big panes, a slim transom; some opening as a juliet balcony
        c = jit(tk.ALU_DARK, rng, 0.05)
        pt.sill(g, w, ik.STONE_GREY)
        pt.lintel(g, w, h, "stone", ik.STONE_GREY, None, rng)
        y0 = 0.12
        g.box((-w / 2, y0, 0.0), (w / 2, y0 + 0.06, 0.06), "m_alu", c, skip=("y1", "x0", "x1", "z0"))
        g.box((-w / 2, y0, h - 0.06), (w / 2, y0 + 0.06, h), "m_alu", c, skip=("y1", "x0", "x1", "z1"))
        for x, sk in ((-w / 2 + 0.03, ("y1", "x0", "z0", "z1")), (0.0, ("y1", "z0", "z1")), (w / 2 - 0.03, ("y1", "x1", "z0", "z1"))):
            g.box((x - 0.03, y0, 0.06), (x + 0.03, y0 + 0.06, h - 0.06), "m_alu", c, skip=sk)
        g.box((-w / 2 + 0.06, y0, h * 0.78), (w / 2 - 0.06, y0 + 0.06, h * 0.78 + 0.05), "m_alu", c, skip=("y1", "x0", "x1"))
        g.quad((-w / 2, y0 + 0.03, 0.0), (w / 2, y0 + 0.03, 0.0), (w / 2, y0 + 0.03, h), (-w / 2, y0 + 0.03, h), "glass_window")
        t = rng.uniform(0.02, 0.08)
        g.quad((-w / 2, y0 + 1.2, 0.0), (w / 2, y0 + 1.2, 0.0), (w / 2, y0 + 1.2, h), (-w / 2, y0 + 1.2, h), "nosnow_interior", (t, t * 0.97, t * 0.93))
        if rng.random() < 0.35:
            zb = h * rng.uniform(0.45, 0.9)
            g.quad((-w / 2 + 0.04, y0 + 0.1, zb), (w / 2 - 0.04, y0 + 0.1, zb), (w / 2 - 0.04, y0 + 0.1, h - 0.05), (-w / 2 + 0.04, y0 + 0.1, h - 0.05), "nosnow_interior",
                   jit(rng.choice([(0.6, 0.58, 0.52), (0.42, 0.45, 0.48), (0.55, 0.42, 0.3)]), rng, 0.08))
        return
    # a cast-iron frame of fifteen panes, built lean: only the faces that can be seen (front and the sides of the bars;
    # nothing against the reveal or facing into the mill), a dark room behind as one quad, a pane out or boarded here and there
    pt.sill(g, w, ik.STONE_GREY)
    pt.lintel(g, w, h, "stone", ik.STONE_GREY, None, rng)
    c = jit(srgb("#2C2E2C"), rng, 0.08)
    y0, ft, bt = 0.1, 0.07, 0.018
    g.box((-w / 2, y0, 0.0), (w / 2, y0 + 0.06, ft), "m_paint", c, skip=("y1", "x0", "x1", "z0"))
    g.box((-w / 2, y0, h - ft), (w / 2, y0 + 0.06, h), "m_paint", c, skip=("y1", "x0", "x1", "z1"))
    g.box((-w / 2, y0, ft), (-w / 2 + ft, y0 + 0.06, h - ft), "m_paint", c, skip=("y1", "x0", "z0", "z1"))
    g.box((w / 2 - ft, y0, ft), (w / 2, y0 + 0.06, h - ft), "m_paint", c, skip=("y1", "x1", "z0", "z1"))
    for i in (1, 2):
        x = -w / 2 + w * i / 3
        g.box((x - bt, y0 + 0.01, ft), (x + bt, y0 + 0.05, h - ft), "m_paint", c, skip=("y1", "z0", "z1"))
    for j in (1, 2, 3, 4):
        z = h * j / 5
        g.box((-w / 2 + ft, y0 + 0.01, z - bt), (w / 2 - ft, y0 + 0.05, z + bt), "m_paint", c, skip=("y1", "x0", "x1"))
    g.quad((-w / 2, y0 + 0.03, 0.0), (w / 2, y0 + 0.03, 0.0), (w / 2, y0 + 0.03, h), (-w / 2, y0 + 0.03, h), "glass_window")
    t = rng.uniform(0.02, 0.06)
    g.quad((-w / 2, y0 + 0.9, 0.0), (w / 2, y0 + 0.9, 0.0), (w / 2, y0 + 0.9, h), (-w / 2, y0 + 0.9, h), "nosnow_interior", (t, t * 0.97, t * 0.93))
    if rng.random() < 0.25:                         # a pane out (black) or boarded (timber)
        i, j = rng.randrange(3), rng.randrange(5)
        xa, za = -w / 2 + w * i / 3 + bt, h * j / 5 + bt
        boarded = rng.random() < 0.5
        g.quad((xa, y0 + 0.025, za), (xa + w / 3 - 2 * bt, y0 + 0.025, za), (xa + w / 3 - 2 * bt, y0 + 0.025, za + h / 5 - 2 * bt),
               (xa, y0 + 0.025, za + h / 5 - 2 * bt), "m_timber_bare" if boarded else "nosnow_interior",
               jit(srgb("#6A5E50"), rng, 0.1) if boarded else (0.01, 0.01, 0.01))


def roof_y(g, x0, x1, y0, y1, z_eave, pitch, rng, col):
    """A slate course roof with its ridge along Y (tk.course_roof runs along X): built in a frame turned a quarter."""
    tk.course_roof_y(g, x0, x1, y0, y1, z_eave, pitch, rng, col=col, oh=0.25, verge=0.22)


def taking_in_openings(sh, s):
    """The loading doors' openings, cut before the wall is built (an opening added after build() cuts nothing)."""
    ops = []
    for i, zf in enumerate(FLOORS):
        z0 = zf + (0.0 if i == 0 else 0.15)
        h = 2.6 if i == 0 else 2.3
        ops.append((i, h, sh.opening(0, s, 1.6, z0, h, arch="seg", rise=0.18, arch_n=10, reveal=0.3)))
    return ops


def taking_in_doors(g, sh, s, rng, ops, loft=False):
    """The column of loading doors in one bay, a stone threshold at each floor, a jib at the top with its chain."""
    for i, h, f in ops:
        g.push(f)
        if loft:
            tk.ribbon(g, 1.6, h, rng, bay=0.8, frame=tk.ALU_DARK, glass="glass_window", depth=1.5, sill=False, blinds=0.5)
            if i > 0:
                g.box((-0.85, -0.06, 1.0), (0.85, -0.02, 1.06), "m_zinc", srgb("#6A6E70"))
                for x in (-0.8, -0.4, 0.0, 0.4, 0.8):
                    g.box((x - 0.012, -0.05, 0.0), (x + 0.012, -0.03, 1.0), "m_zinc", srgb("#6A6E70"))
        else:
            g.add([(-0.8, 0.5, 0.0), (0.8, 0.5, 0.0), (0.8, 0.5, h + 0.2), (-0.8, 0.5, h + 0.2)], [(0, 1, 2, 3)], "nosnow_interior", (0.02, 0.02, 0.02))
            more._big_door(g, 1.6, h, rng, (0.6, 0.55, 0.5), open_deg=(0, 0) if rng.random() < 0.6 else (95, 92), y=0.06)
            g.box((-0.95, -0.12, -0.12), (0.95, 0.22, 0.0), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
        g.pop()
    if not loft:
        p = sh.point(0, s, ZP - 0.2, 0.0)
        g.beam(p + np.array([0, 0.3, 0]), p + np.array([0, -1.6, 0]), 0.18, 0.22, "m_iron", ik.IRON, up=Z)
        g.beam(p + np.array([0, -0.05, -1.8]), p + np.array([0, -1.5, -0.1]), 0.1, 0.12, "m_iron", ik.IRON, up=(1, 0, 0))
        ik.rope(g, [p + np.array([0, -1.5, -0.15]), p + np.array([0, -1.5, -11.0])], r=0.015, col=srgb("#3A3632"))
        g.lathe([(0.0, 0.0), (0.06, 0.02), (0.08, 0.1), (0.04, 0.16), (0.0, 0.18)], 8, "m_iron", ik.IRON, center=tuple(p + np.array([0, -1.5, -11.2])))


def mill_block(g, rng, loft):
    roofp = rf.ridge_piece(X0, X1, Y0, Y1, ZP, 23.0, "x", (0.0, 0.0), oh=0.1, verge=(0.15, 0.0), verge_kind=("plain", None), sag=0.0, seed=181)
    sh = pt.Shell(X0, Y0, X1, Y1, -0.2, roofp.z_ridge)
    W, D = X1 - X0, Y1 - Y0
    nb = int(round(W / BAY))
    hoist = 4
    wins = []
    for fi, zf in enumerate(FLOORS):
        h = 2.5 if fi == 0 else 2.2
        z0 = zf + (0.6 if fi == 0 else 0.7)
        for i in range(nb):
            s = (i + 0.5) * W / nb
            if i == hoist:
                continue
            wins.append((0, s, z0, h, sh.opening(0, s, 1.55, z0, h, reveal=0.34)))
            wins.append((2, W - s, z0, h, sh.opening(2, W - s, 1.55, z0, h, reveal=0.34)))
        for j in range(4):
            s = (j + 0.5) * D / 4
            wins.append((3, s, z0, h, sh.opening(3, s, 1.5, z0, h, reveal=0.34)))
    bands = [zf for zf in FLOORS[1:]]
    soot_k = 0.45 if loft else 1.0

    def mat(k, s, z):
        if z < 0.9:
            return ("m_brick_red", (0.78, 0.74, 0.72))
        for zb in bands:
            if zb - 0.1 < z < zb + 0.25:
                return ("m_brick_buff", (0.92, 0.9, 0.86))
        return ("m_brick_red", (1.0, 1.0, 1.0))

    def shade(v):
        t = min(max(v[2] / 1.6, 0.0), 1.0)
        up = min(max((v[2] - 12.0) / 6.0, 0.0), 1.0)
        return (0.8 + 0.2 * t) * (1.0 - 0.22 * soot_k * up)
    zs = [0.9] + sum(([zb - 0.1, zb + 0.25] for zb in bands), []) + [ZP]
    tops = taking_in_openings(sh, (hoist + 0.5) * W / nb)
    sh.build(g, mat, clip=roofp.wall_clip(), zsplit=zs, uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.5, bevel=False)
    st = jit(srgb("#B4AC9C"), rng, 0.03)
    pt.band(g, sh, 0.9, 0.16, 0.06, "m_ashlar_trim", st, walls=(0, 2, 3))
    pt.band(g, sh, ZP - 0.5, 0.28, 0.14, "m_ashlar_trim", st, walls=(0, 2, 3))
    # the works' name painted big across the west gable, under the apex (the town's display atlas: 2d's industrial lettering);
    # faded on the lofts, kept as a memory of the mill
    import town_signs
    g.push(sh.frame(3, D / 2, ZP + 0.12))
    if len(town_signs.items("display_1890", "lettering")) > 4:      # item 4: MARLVALE SPINNING CO · COTTON MILL (2d's industrial_lettering_b)
        town_signs.board(g, "display_1890", "lettering", 4, 0.0, -0.01, 0.0, 1.0, w=8.2)
    g.pop()
    g.box((X0 - 0.2, Y0 - 0.3, ZP - 0.22), (X1, Y0 + 0.25, ZP + 0.0), "m_ashlar_trim", st, bevel=True)
    g.box((X0 - 0.2, Y1 - 0.25, ZP - 0.22), (X1, Y1 + 0.3, ZP + 0.0), "m_ashlar_trim", st, bevel=True)
    # brick piers between the bays, rising the full height
    for i in range(nb + 1):
        s = i * W / nb
        for wall in (0, 2):
            ss = s if wall == 0 else W - s
            g.push(sh.frame(wall, min(max(ss, 0.25), W - 0.25), 0.0))
            g.box((-0.3, -0.14, -0.2), (0.3, 0.02, ZP - 0.55), "m_brick_red", (0.95, 0.92, 0.9), bevel=True, uvoff=(rng.uniform(0, 2), 0))
            g.pop()
    for (k, s, z0, h, f) in wins:
        g.push(f)
        mill_window(g, 1.55 if k != 3 else 1.5, h, rng, loft=loft, head="stone")
        g.pop()
    taking_in_doors(g, sh, (hoist + 0.5) * W / nb, rng, tops, loft)
    # iron tie plates where the floors bear
    for zf in FLOORS[1:]:
        for i in range(1, nb):
            if i % (4 if loft else 2) == 1:
                pt.tie_plate(g, sh, 0, i * W / nb, zf + 0.45, rng)
    tk.course_roof(g, X0, X1, Y0, Y1, ZP, 23.0, rng, col=(0.86, 0.86, 0.9) if not loft else (0.92, 0.92, 0.95), oh=0.12, verge=0.12)
    for (xx, yy, out) in ((X0 + 0.4, Y0, -1), (X0 + 0.4, Y1, 1), (-6.0, Y1, 1), (6.0, Y0, -1), (6.0, Y1, 1)):
        pt.downpipe(g, (xx, yy + out * 0.18, ZP - 0.16), (xx, yy + out * 0.06), kick=(0, out))
    if loft:
        # roof lights in pairs down the front slope, dark glass flush with the slates
        for i in range(nb):
            if i == hoist:
                continue
            x = X0 + (i + 0.5) * W / nb
            for y in (Y0 + 2.2, Y0 + 4.6):
                z = roofp.height(x, y)
                n = np.array([0.0, -math.sin(math.radians(23)), math.cos(math.radians(23))])
                t = np.array([0.0, math.cos(math.radians(23)), math.sin(math.radians(23))])
                c = np.array([x, y, z]) + n * 0.06
                pts = [c - np.array([0.45, 0, 0]) - t * 0.6, c + np.array([0.45, 0, 0]) - t * 0.6, c + np.array([0.45, 0, 0]) + t * 0.6, c - np.array([0.45, 0, 0]) + t * 0.6]
                g.add(pts, [(0, 1, 2, 3)], "glass_office", srgb("#1A2224"))
                g.beam(pts[0] + n * 0.02, pts[1] + n * 0.02, 0.05, 0.05, "m_alu", tk.ALU_DARK, up=n)
                g.beam(pts[3] + n * 0.02, pts[2] + n * 0.02, 0.05, 0.05, "m_alu", tk.ALU_DARK, up=n)
        # steel and glass balconies hung on the front, every other bay, floors one to four
        for fi, zf in enumerate(FLOORS[1:], start=1):
            for i in range(1, nb - 1, 2):
                if i == hoist:
                    continue
                x = X0 + (i + 0.5) * W / nb
                zb = zf + 0.55
                g.box((x - 1.25, Y0 - 1.35, zb - 0.12), (x + 1.25, Y0 - 0.02, zb), "m_zinc", srgb("#5E6264"))
                for sx in (-1, 1):
                    g.beam((x + sx * 1.2, Y0 - 0.05, zb - 0.06), (x + sx * 1.2, Y0 - 1.3, zb - 0.06), 0.06, 0.1, "m_zinc", srgb("#5E6264"), up=Z)
                    g.beam((x + sx * 1.2, Y0 - 1.3, zb), (x + sx * 1.2, Y0 - 0.05, zb + 1.6), 0.025, 0.025, "m_zinc", srgb("#5E6264"), up=(1, 0, 0))
                g.quad((x - 1.2, Y0 - 1.32, zb), (x + 1.2, Y0 - 1.32, zb), (x + 1.2, Y0 - 1.32, zb + 1.0), (x - 1.2, Y0 - 1.32, zb + 1.0), "glass_window", (1, 1, 1))
                g.box((x - 1.25, Y0 - 1.37, zb + 1.0), (x + 1.25, Y0 - 1.27, zb + 1.05), "m_zinc", srgb("#5E6264"))
                if rng.random() < 0.5:
                    for k in range(rng.randint(1, 3)):
                        px = x + rng.uniform(-0.9, 0.9)
                        g.lathe([(0.0, 0.0), (0.16, 0.0), (0.2, 0.32), (0.0, 0.32)], 8, "m_matte", jit(srgb("#7A5A44"), rng, 0.1), center=(px, Y0 - 0.5, zb))
                        g.blob((px, Y0 - 0.5, zb + 0.45), (0.22, 0.22, 0.2), "m_matte", jit(srgb("#4A5A32"), rng, 0.12), seed=rng.randrange(999), detail=1, col_var=0.2)
                    if rng.random() < 0.5:
                        g.box((x - 0.3, Y0 - 1.0, zb), (x + 0.3, Y0 - 0.5, zb + 0.75), "m_alu", jit(srgb("#3A3E40"), rng, 0.1))
    return roofp


def tower(g, rng, loft):
    """The stair and water tower: square, brick with stone quoins, a corbelled top, an arched tank stage, a pyramid roof."""
    tx0, tx1, ty0, ty1 = X1 - 0.3, X1 + 4.7, Y1 - 5.0, Y1
    zt = 22.6
    roofp = rf.cone_piece((tx0 + tx1) / 2, (ty0 + ty1) / 2, 3.6, zt + 2.2, 3.2, n=4, rot_deg=45.0, oh=0.0, seed=191)
    sh = pt.Shell(tx0, ty0, tx1, ty1, -0.2, zt + 2.2)
    ops = []
    for k in (0, 1):
        for zf in (2.0, 6.0, 9.6, 13.2, 16.8):
            ops.append(sh.opening(k, 2.5, 0.8, zf, 1.6, arch="round", arch_n=10, reveal=0.3))
    tank = [sh.opening(k, 2.5, 2.4, zt - 1.9, 1.2, arch="round", arch_n=10, reveal=0.45) for k in (0, 1, 2, 3)]
    dr = sh.opening(1, 2.5, 1.3, 0.0, 2.6, arch="round", arch_n=10, reveal=0.4)

    def shade(v):
        return (0.82 + 0.18 * min(max(v[2] / 1.6, 0.0), 1.0)) * (1.0 - (0.0 if loft else 0.2) * min(max((v[2] - 14) / 8, 0), 1))
    sh.build(g, ("m_brick_red", (0.97, 0.95, 0.93)), zsplit=[zt - 2.3, zt], uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.5, bevel=False)
    pt.quoins(g, sh, corners=(0, 1, 2, 3), z0=0.9, z1=zt - 2.4, col=jit(srgb("#B4AC9C"), rng, 0.04))
    st = jit(srgb("#B4AC9C"), rng, 0.03)
    for zb, hh, pr in ((zt - 2.5, 0.22, 0.12), (zt - 0.05, 0.3, 0.22), (zt + 0.25, 0.2, 0.32), (zt + 1.9, 0.3, 0.3)):
        pt.band(g, sh, zb, hh, pr, "m_ashlar_trim", st)
    for f in ops:
        g.push(f)
        mill_window(g, 0.8, 1.6, rng, loft=loft, head="stone")
        g.pop()
    for f in tank:
        g.push(f)
        g.add([(-1.2, 0.6, 0.0), (1.2, 0.6, 0.0), (1.2, 0.6, 2.4), (-1.2, 0.6, 2.4)], [(0, 1, 2, 3)], "nosnow_interior", (0.015, 0.015, 0.015))
        g.box((-1.25, 0.4, 0.2), (1.25, 0.45, 0.9), "m_iron", jit(ik.RUST, rng, 0.06))
        g.pop()
    g.push(dr)
    pt.door(g, 1.3, 2.6, rng, col=jit(srgb("#3D4A42") if not loft else srgb("#2E3234"), rng, 0.05), frame_col=jit(srgb("#3D4A42"), rng, 0.05), planks=not loft, steps=1,
            worn=0.3 if not loft else 0.0)
    g.pop()
    rf.build(g, [roofp], rf.style("slate", (0.8, 0.8, 0.84), var=0.15), seed=191)
    cx, cy = (tx0 + tx1) / 2, (ty0 + ty1) / 2
    g.lathe([(0.0, 0.0), (0.12, 0.0), (0.06, 0.3), (0.1, 0.5), (0.03, 0.9), (0.02, 1.6), (0.0, 1.65)], 8, "m_iron", ik.IRON, center=(cx, cy, zt + 5.3))
    g.anchor("door_tower", (tx1 + 0.8, cy, 0.0))


def engine_house(g, rng, loft):
    ex0, ex1, ey0, ey1, zp = X1, X1 + 6.8, Y0, Y1 - 5.0, 12.6
    roofp = rf.ridge_piece(ex0, ex1, ey0, ey1, zp, 34.0, "y", (0.0, 0.0), oh=0.25, verge=(0.25, 0.0), verge_kind=("plain", None), sag=0.05, seed=201)
    sh = pt.Shell(ex0, ey0, ex1, ey1, -0.2, roofp.z_ridge)
    side = [sh.opening(0, s, 1.3, 2.0, 7.0, arch="round", arch_n=10, reveal=0.4) for s in (1.25, 5.55)]
    oc = sh.opening(0, 3.4, 2.2, zp - 1.4, 1.1, arch="round", arch_n=10, reveal=0.4)
    dr = sh.opening(0, 3.4, 1.8, 0.0, 3.0, arch="round", arch_n=10, reveal=0.4)
    sh.build(g, ("m_brick_red", (0.96, 0.94, 0.92)), clip=roofp.wall_clip(), zsplit=[0.9, zp], walls=(0, 1, 2), uvoff=(rng.uniform(0, 2), 0),
             shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 1.6, 0), 1), cell=2.5, bevel=False)
    pt.band(g, sh, 0.9, 0.16, 0.06, "m_ashlar_trim", jit(srgb("#B4AC9C"), rng, 0.03), walls=(0, 1, 2))
    pt.quoins(g, sh, corners=(0, 1), z0=1.06, z1=zp - 0.1, col=jit(srgb("#B4AC9C"), rng, 0.04))
    for f in side:
        g.push(f)
        if loft:
            tk.ribbon(g, 1.3, 7.0, rng, bay=0.65, frame=tk.ALU_DARK, depth=3.0, sill=True)
        else:
            ik.arched_window(g, 1.3, 7.0, 0.65, rng, nx=3, nz=12, broken=0.04, brick_slot="m_brick_buff")
        g.pop()
    g.push(oc)
    ik.arched_window(g, 2.2, 1.1, 1.1, rng, nx=4, nz=3, brick_slot="m_brick_buff")
    g.pop()
    g.push(dr)
    if loft:
        tk.ribbon(g, 1.8, 3.0, rng, bay=0.9, frame=tk.ALU_DARK, depth=4.0, sill=False, blinds=0.0)
    else:
        more._big_door(g, 1.8, 3.0, rng, (0.5, 0.47, 0.44), y=0.05)
    g.pop()
    roof_y(g, ex0, ex1, ey0, ey1, zp, 34.0, rng, col=(0.82, 0.82, 0.86))
    if not loft:
        zr = roofp.height(X1 + 4.6, 2.5)
        ik.pipe(g, [(X1 + 4.6, 2.5, zr - 0.4), (X1 + 4.6, 2.5, zr + 2.3)], 0.14, ik.SOOT)
        g.anchor("steam_a", (X1 + 4.6, 2.5, zr + 2.5))


def boiler_house(g, rng, loft):
    bx0, bx1, by0, by1, zp = X1 + 6.8, 23.0, -2.0, Y1, 6.4
    if loft:
        # the boiler house is gone: a glass entrance pavilion stands against the engine house, a garden behind it
        px0, px1, py0, py1 = bx0 + 0.15, bx1 - 0.6, by0 + 0.5, by0 + 4.9
        g.box((px0, py0, -0.1), (px1, py1, 0.15), "m_paving_slab", (0.9, 0.9, 0.88))
        for fr, w in ((vg.frame(((px0 + px1) / 2, py0, 0.15), (1, 0, 0), (0, 1, 0)), px1 - px0), (vg.frame((px1, (py0 + py1) / 2, 0.15), (0, 1, 0), (-1, 0, 0)), py1 - py0)):
            g.push(fr)
            tk.curtain(g, w, 4.0, rng, bay=1.3, floor=4.0, spandrel=0.0, mull=tk.ALU_DARK, glass="glass_window", depth=min(w, 3.5) - 0.3, blinds=0.0)
            g.pop()
        g.box((px0 - 0.1, py0 - 0.25, 4.15), (px1 + 0.25, py1 + 0.1, 4.45), "m_alu", tk.ALU_DARK)
        g.box((px0, py1, 0.0), (px1, py1 + 0.25, 4.15), "m_brick_red", (0.9, 0.88, 0.86), uvoff=(rng.uniform(0, 2), 0))
        g.anchor("door", ((px0 + px1) / 2, py0 - 0.6, 0.0))
        return
    roofp = rf.ridge_piece(bx0, bx1, by0, by1, zp, 30.0, "y", (0.0, 0.0), oh=0.25, verge=(0.22, 0.22), verge_kind=("plain", "plain"), sag=0.07, seed=211)
    roofp.story = dict(new=0.06, slip=0.03, missing=2, patch=True)
    sh = pt.Shell(bx0, by0, bx1, by1, -0.2, roofp.z_ridge)
    dr = sh.opening(0, 2.3, 2.4, 0.0, 3.0, arch="seg", rise=0.3, arch_n=10, reveal=0.3)
    ws = [sh.opening(1, s, 1.1, 1.6, 2.4, arch="seg", rise=0.15, arch_n=10, reveal=0.3) for s in (2.0, 5.0)]
    sh.build(g, ("m_brick_red", (0.9, 0.88, 0.86)), clip=roofp.wall_clip(), zsplit=[zp], uvoff=(rng.uniform(0, 2), 0),
             shade=lambda v: 0.72 + 0.28 * min(max(v[2] / 1.6, 0), 1), cell=2.5, bevel=False)
    g.push(dr)
    g.add([(-1.4, 4.0, -0.05), (1.4, 4.0, -0.05), (1.4, 4.0, 3.4), (-1.4, 4.0, 3.4), (-1.4, 0.3, -0.05), (1.4, 0.3, -0.05), (1.4, 0.3, 3.4), (-1.4, 0.3, 3.4)],
          [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", (0.03, 0.025, 0.02))
    g.box((-0.75, 2.6, 0.75), (-0.35, 2.64, 1.0), "emit_hearth", (1, 1, 1))
    g.anchor("light_firing", (-0.55, 2.2, 0.9))
    g.pop()
    for f in ws:
        g.push(f)
        ik.arched_window(g, 1.1, 2.4, 0.15, rng, nx=3, nz=4, broken=0.08)
        g.pop()
    roof_y(g, bx0, bx1, by0, by1, zp, 30.0, rng, col=(0.76, 0.76, 0.8))
    g.anchor("door", (X0 + 13.0, Y0 - 1.5, 0.0))


def yard(g, rng, loft):
    pad = ik.Pad(-23.45, 23.45, -11.45, 11.45, z=0.12, step=0.6, seed=221, relief=0.02, water=(0.6, 0.6, 0.62) if not loft else (0.7, 0.7, 0.72))
    pad.hole(X0 + 0.1, Y0 + 0.1, X1 - 0.1, Y1 - 0.1)
    pad.hole(X1 + 0.1, Y0 + 0.1, X1 + 6.7, Y1 - 5.1)
    pad.hole(X1 + 6.9, -1.9, 22.9, Y1 - 0.1) if not loft else pad.hole(X1 + 7.0, -1.4, 22.3, 2.85)
    pad.hole(X1 + 0.1, Y1 - 4.9, X1 + 4.6, Y1 - 0.1)
    if not loft:
        for (cx, cy, rx, ry) in ((-8.0, -8.6, 1.4, 0.6), (4.0, -9.8, 1.0, 0.5), (16.5, -9.6, 0.9, 0.7), (-19.5, -2.0, 0.8, 0.5)):
            pad.dip(cx, cy, rx, ry, 0.07)
        for (a, b) in (((-11.0, -11.4), (-9.6, -6.0)), ((-9.2, -11.4), (-7.8, -6.0))):
            pad.rut(a, b, 0.2, 0.04)
    else:
        pad.dip(6.0, -9.5, 0.9, 0.5, 0.05)
    pad.build(g, "m_cobble" if not loft else "m_paving_slab", (0.86, 0.84, 0.8) if not loft else (0.92, 0.91, 0.88), var=0.14, wet=0.4)
    # gate piers at the street, the timekeeper's lodge
    for gx in (-15.5, -9.0):
        z = pad.height(gx, -11.1)
        g.box((gx - 0.35, -11.38, z - 0.2), (gx + 0.35, -10.7, z + 2.4), "m_brick_red", (0.9, 0.86, 0.84), bevel=True, uvoff=(rng.uniform(0, 2), 0))
        g.box((gx - 0.42, -11.44, z + 2.4), (gx + 0.42, -10.63, z + 2.58), "m_ashlar_trim", ik.STONE, bevel=True)
        g.lathe([(0.0, 0.0), (0.16, 0.0), (0.2, 0.1), (0.15, 0.26), (0.0, 0.3)], 10, "m_ashlar_trim", ik.STONE, center=(gx, -11.05, z + 2.58))
    pt.low_wall(g, (-23.2, -11.05), (-15.9, -11.05), rng, h=1.1, th=0.3, slot="m_brick_red", col=(0.88, 0.85, 0.83), coping=ik.STONE_GREY, piers=False)
    if not loft:
        pt.iron_gate(g, (-15.1, -11.05), (-12.4, -11.05), h=1.8)
    lx0, lx1, ly0, ly1 = -22.8, -18.8, -10.4, -6.6
    lr = rf.ridge_piece(lx0, lx1, ly0, ly1, 3.0, 40.0, "x", (1.0, 1.0), oh=0.3, sag=0.03, seed=231)
    lsh = pt.Shell(lx0, ly0, lx1, ly1, -0.2, lr.z_ridge)
    lw = [lsh.opening(0, 2.0, 1.2, 0.9, 1.4, arch="seg", rise=0.12, arch_n=10, reveal=0.2), lsh.opening(1, 1.9, 0.9, 0.9, 1.4, arch="seg", rise=0.12, arch_n=10, reveal=0.2)]
    ld = lsh.opening(3, 1.9, 0.9, 0.0, 2.1, reveal=0.2)
    lsh.build(g, ("m_brick_red", (0.95, 0.93, 0.91)), clip=lr.wall_clip(), zsplit=[3.0], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 1.4, 0), 1),
              cell=2.0, bevel=False)
    for f in lw:
        g.push(f)
        pt.window(g, 1.2 if f is lw[0] else 0.9, 1.4, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="arch", interior="blind")
        g.pop()
    g.push(ld)
    pt.door(g, 0.9, 2.1, rng, col=jit(srgb("#3D4A42"), rng, 0.05), frame_col=mats.WHITE, panels=4, steps=1)
    g.pop()
    rf.build(g, [lr], rf.style("slate", (0.84, 0.84, 0.88), var=0.18), seed=231)
    pt.chimney(g, -21.6, -8.5, lr.height(-21.6, -8.5) - 0.4, lr.z_ridge + 0.6, 0.5, 0.45, "m_brick_red", (0.86, 0.8, 0.78), 1, [lr], rng, "chimney_b")
    hx = X0 + (4 + 0.5) * BAY
    if not loft:
        # cotton bales by the hoist, a cart backed up to them, a gas lamp
        for i in range(7):
            bx = hx - 2.2 + (i % 4) * 1.15 + rng.uniform(-0.05, 0.05)
            by = Y0 - 1.8 - (i // 4) * 1.0
            bz = pad.height(bx, by) - 0.02
            c = jit(srgb("#8A7658"), rng, 0.08)          # hessian, dusty and handled, not clean white
            g.push(vg.translate(bx, by, bz) @ vg.rot_z(rng.uniform(-6, 6)))
            g.box((-0.5, -0.38, 0.0), (0.5, 0.38, 0.82), "m_matte", c, bevel=True)       # a pressed bale: a block, its hoops on the outside
            for k in (-0.24, 0.0, 0.24):
                for (lo, hi) in (((-0.5, k - 0.015, 0.82), (0.5, k + 0.015, 0.835)), ((-0.515, k - 0.015, 0.0), (-0.5, k + 0.015, 0.835)),
                                 ((0.5, k - 0.015, 0.0), (0.515, k + 0.015, 0.835))):
                    g.box(lo, hi, "m_iron", ik.IRON)
            g.pop()
        # wicker skips on castors, a row of barrels, crates by the lodge
        for i in range(3):
            sx, sy = hx + 6.6 + i * 1.3, Y0 - 1.4 + rng.uniform(-0.1, 0.1)
            sz = pad.height(sx, sy) - 0.02
            g.box((sx - 0.55, sy - 0.4, sz + 0.12), (sx + 0.55, sy + 0.4, sz + 0.9), "m_timber_bare", jit(srgb("#8A7050"), rng, 0.08), bevel=True)
            g.box((sx - 0.5, sy - 0.35, sz + 0.86), (sx + 0.5, sy + 0.35, sz + 0.91), "m_matte", jit(srgb("#C8BCA4"), rng, 0.05))
            for (cx, cy) in ((-0.45, -0.3), (0.45, -0.3), (-0.45, 0.3), (0.45, 0.3)):
                g.box((sx + cx - 0.05, sy + cy - 0.05, sz), (sx + cx + 0.05, sy + cy + 0.05, sz + 0.12), "m_iron", ik.IRON)
        for i in range(2):
            bx, by = X1 - 3.0 - i * 0.7, Y0 - 1.0 + rng.uniform(-0.05, 0.05)
            g.push(vg.translate(0.0, 0.0, pad.height(bx, by) + 0.01))
            more.barrel(g, bx, by, rng, h=0.9, r=0.3)
            g.pop()
        for i in range(1):
            more.crate(g, hx - 6.0 + i * 0.6, Y0 - 1.2, pad.height(hx - 6.0, Y0 - 1.2), rng, rz=rng.uniform(-8, 8))
        g.push(vg.translate(hx + 3.2, -8.8, pad.height(hx + 3.2, -8.8) - 0.03) @ vg.rot_z(15))
        more.cart(g, 0.0, 0.0, rng, col=jit(srgb("#3A4A5A"), rng, 0.06))
        g.pop()
    else:
        # cycle stands where the bales stood, planted beds, benches
        for i in range(8):
            bx = hx - 3.5 + i * 0.8
            g.tube([(bx, Y0 - 1.6, pad.height(bx, Y0 - 1.6) - 0.1), (bx, Y0 - 1.6, 0.9), (bx, Y0 - 2.4, 0.9), (bx, Y0 - 2.4, pad.height(bx, Y0 - 2.4) - 0.1)], 0.025,
                   "m_zinc", srgb("#7A7E80"), segs=6)
        for (cx, cy, w, d) in ((-19.0, -3.0, 5.0, 2.0), (-3.0, -9.0, 6.0, 1.6), (12.0, -9.6, 4.0, 1.4)):
            z = pad.height(cx, cy)
            g.box((cx - w / 2, cy - d / 2, z - 0.1), (cx + w / 2, cy + d / 2, z + 0.45), "m_stone_precast", (0.85, 0.85, 0.83), bevel=True)
            g.box((cx - w / 2 + 0.1, cy - d / 2 + 0.1, z + 0.38), (cx + w / 2 - 0.1, cy + d / 2 - 0.1, z + 0.42), "m_paving_mud", (0.5, 0.42, 0.34))
    lx, ly = -6.0, -9.6
    z = pad.height(lx, ly)
    g.lathe([(0.0, 0.0), (0.15, 0.0), (0.15, 0.1), (0.1, 0.2), (0.07, 0.6), (0.05, 0.62), (0.045, 3.0), (0.07, 3.05), (0.0, 3.06)], 10, "m_iron", (0.12, 0.13, 0.12),
            center=(lx, ly, z - 0.05))
    g.lathe([(0.0, 0.0), (0.12, 0.02), (0.2, 0.4), (0.24, 0.44), (0.12, 0.6), (0.03, 0.66), (0.0, 0.7)], 8, "m_iron", (0.12, 0.13, 0.12), center=(lx, ly, z + 3.06))
    return pad


def build(loft=False):
    rng = random.Random(1880 + (7 if loft else 0))
    g = vg.Geo(1880)
    with flat(g):
        pad = yard(g, rng, loft)
        mill_block(g, rng, loft)
        tower(g, rng, loft)
        engine_house(g, rng, loft)
        boiler_house(g, rng, loft)
    cx, cy = 20.6, -5.6
    g.box((cx - 1.7, cy - 1.7, -0.2), (cx + 1.7, cy + 1.7, 4.2), "m_brick_red", (0.88, 0.85, 0.83), bevel=True, uvoff=(rng.uniform(0, 2), 0))
    g.box((cx - 1.8, cy - 1.8, 4.2), (cx + 1.8, cy + 1.8, 4.45), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    ik.square_stack(g, cx, cy, 4.45, 34.6, 2.7, 1.75, rng, name="chimney_a" if not loft else None, soot_from=0.6 if not loft else 0.92)
    P = []
    pr = random.Random(91)
    zf = pad.height
    # plants are the flora area's meshes merged in: the light tuft (264 triangles) only, the flower patch (2,000) once
    sk = 0.55 if not loft else 0.75
    ik.weeds_along(P, (X0 + 0.3, Y1 + 0.15), (X1 - 0.3, Y1 + 0.15), pr, zf, every=1.6, off=(0.0, 0.25), side=-1, big=0.0, skip=sk)
    ik.weeds_along(P, (-23.0, -11.0), (-23.0, 11.0), pr, zf, every=1.8, off=(0.0, 0.2), side=1, big=0.0, skip=sk)
    ik.weeds_along(P, (23.0, 11.0), (23.0, -11.0), pr, zf, every=1.8, off=(0.0, 0.2), side=1, big=0.0, skip=sk)
    if loft:
        for n, (cx2, cy2, w) in enumerate(((-19.0, -3.0, 5.0), (-3.0, -9.0, 6.0), (12.0, -9.6, 4.0))):
            for k in range(int(w / 1.0)):
                big = n == 1 and k == 3
                ik.plant(P, "flowers_patch_b" if big else "grass_tuft_a", (cx2 - w / 2 + 0.5 + k * 1.0, cy2 + pr.uniform(-0.3, 0.3), 0.55), pr,
                         0.5 if big else 1.0)
    return {"main": g, "parts": [], "plants": P, "age": 0.75 if not loft else 0.35}
