"""Concrete and Sodium (1950-1989): the replanned town's own landmarks.

pub_1965_estate_a    the estate pub: low brick and timber, a brown fascia with white letters, a lit sign on a pole
church_1965_a        the modern church: an A-frame roof down to the ground, a stained-glass gable, a concrete campanile
baths_1968_a         the swimming baths: a folded-plate concrete roof over a glazed pool hall
school_1965_a        the system-built school: two storeys of steel frame, coloured panels and ribbon windows
unit_1965_light_a    the light-industrial unit: a portal shed of profiled sheeting, roller doors, a two-storey office front
"""
import math
import random

import numpy as np

import cv
from cv import Z, jit, srgb, mats, vg, pt, rf, tk, ik, DRESS

PC = "m_stone_precast"
ik.slot("m_clad_profiled", "industry_cladding_profiled", tile=3.2, rough=(0.55, -0.05, 0.04), flat=srgb("#7E8677"), normal=0.9, mean="#8A8C88", sat=0.15)
BROWN = srgb("#5A3A24")
ALU = tk.ALU


def _panel_band(g, a, b, z0, z1, rng, cols, group="panel_a", unit=0, proud=0.04, slot="m_paint"):
    """A band of coloured spandrel panels along a-b (a wall line, facing the right of a->b) from z0 to z1, one panel per
    1.2 m, alternating colours, each its own shade."""
    a, b = np.array(a, float), np.array(b, float)
    L = np.linalg.norm(b - a)
    t = (b - a) / L
    n = np.array([t[1], -t[0]])
    k = max(1, int(L / 1.2))
    for i in range(k):
        p0 = a + t * (L * i / k + 0.02)
        p1 = a + t * (L * (i + 1) / k - 0.02)
        c = jit(cols[i % len(cols)], rng, 0.04)
        with g.paint(group, unit=unit, base=cols[0], slots=(slot,)):
            q0, q1 = p0 + n * proud, p1 + n * proud
            g.add([(q0[0], q0[1], z0), (q1[0], q1[1], z0), (q1[0], q1[1], z1), (q0[0], q0[1], z1)], [(0, 1, 2, 3)], slot, c)
            g.add([(p0[0], p0[1], z0), (q0[0], q0[1], z0), (q0[0], q0[1], z1), (p0[0], p0[1], z1)], [(0, 1, 2, 3)], slot, tuple(cc * 0.8 for cc in c))
            g.add([(q1[0], q1[1], z0), (p1[0], p1[1], z0), (p1[0], p1[1], z1), (q1[0], q1[1], z1)], [(0, 1, 2, 3)], slot, tuple(cc * 0.8 for cc in c))


def build_estate_pub(seed=1966):
    """pub_1965_estate_a, 2 x 2 tiles (16 x 16 m), on an estate's main road (front -Y): the estate pub of 1966, THE
    PLOUGH. A long low building of brown-red brick with a shallow monopitch roof of felt behind a deep timber fascia, big
    picture windows, a brown fascia board with the name in white letters, an off-licence door with its own small sign, a
    tall lit box sign on a pole at the corner, a little car park and a bench. From above: a dark flat roof with a raised
    clerestory strip, a car park, a sign."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    P = []
    brick, bt = rng.choice([("m_brick_wirecut", (0.95, 0.9, 0.86)), ("m_brick_red_stock", (0.92, 0.88, 0.85))])
    x0, x1, y0, y1 = -7.1, 7.1, -2.6, 6.8
    zf, zb = 3.6, 4.8                       # roof at the front and the back (monopitch rising to the back)
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zb)
    L0 = x1 - x0
    pics = [sh.opening(0, s, 3.0, 0.9, 1.8, reveal=0.15) for s in (2.0, 6.0, 12.4)]
    door = sh.opening(0, 9.2, 1.6, 0.0, 2.2, reveal=0.25)
    offl = sh.opening(3, 2.0, 1.0, 0.0, 2.1, reveal=0.25)
    sidew = [sh.opening(k, s, 2.0, 1.0, 1.4, reveal=0.15) for k in (1, 3) for s in (5.0, 7.6)]
    back = sh.opening(2, 4.0, 1.2, 0.0, 2.1, reveal=0.25)
    sh.build(g, (brick, bt), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zb, top_dark=0.03), cell=2.0)
    # the roof: felt in strips, a deep timber fascia painted brown with white letters, a clerestory light along the ridge
    g.add([(x0 - 0.3, y0 - 0.5, zf + 0.25), (x1 + 0.3, y0 - 0.5, zf + 0.25), (x1 + 0.3, y1 + 0.3, zb + 0.15), (x0 - 0.3, y1 + 0.3, zb + 0.15)], [(0, 1, 2, 3)],
          "m_matte", srgb("#3A3836"))
    for k in range(1, 12):
        x = x0 + L0 * k / 12
        g.beam((x, y0 - 0.5, zf + 0.27), (x, y1 + 0.3, zb + 0.17), 0.04, 0.03, "m_matte", srgb("#2E2C2A"), up=(0, -0.08, 1))
    fcol = jit(BROWN, rng, 0.04)
    with g.paint("fascia", base=fcol, slots=("m_paint",)):
        g.box((x0 - 0.35, y0 - 0.55, zf - 0.75), (x1 + 0.35, y0 - 0.45, zf + 0.3), "m_paint", fcol, bevel=True)
        for xx in (x0 - 0.35, x1 + 0.25):
            g.box((xx, y0 - 0.55, zf - 0.75), (xx + 0.1, y1 + 0.3, zf + 0.3 + 0.0), "m_paint", fcol)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1965", 2, 0.0, y0 - 0.57, zf - 0.65, 0.75, w=min(0.75 * 8.0, L0 - 1.0))
    except Exception:  # noqa: BLE001
        pass
    g.box((x0 + 1.0, y0 + 2.5, zb - 0.1), (x1 - 1.0, y0 + 3.4, zb + 0.6), "glass_window", (1, 1, 1))
    # what fills the openings: aluminium picture windows with a dimpled lower light, a glazed door with a brass push plate
    for f in pics:
        g.push(f)
        tk.ribbon(g, 3.0, 1.8, rng, bay=1.0, frame=ALU, slot="m_alu", depth=1.2, blinds=0.1)
        g.pop()
    for f in sidew:
        g.push(f)
        tk.ribbon(g, 2.0, 1.4, rng, bay=1.0, frame=ALU, slot="m_alu", depth=1.0, blinds=0.2)
        g.pop()
    for f, w, h in ((door, 1.6, 2.2), (offl, 1.0, 2.1), (back, 1.2, 2.1)):
        g.push(f)
        pt.door(g, w, h, rng, col=jit(srgb("#6B4A2E"), rng, 0.05), frame_col=ALU, panels=2, steps=0, with_steps=False)
        g.pop()
    g.anchor("door", (x0 + 9.2, y0 - 1.2, 0.0))
    # the sign on its pole at the corner of the car park: a lit box with the brewery's colours, the pub sign below
    px, py = x0 + 0.9, -7.0
    g.box((px - 0.1, py - 0.1, -0.1), (px + 0.1, py + 0.1, 5.6), "m_zinc", srgb("#6A6E70"))
    with g.paint("accent", base=srgb("#B8312A"), slots=("m_paint",)):
        g.box((px - 0.9, py - 0.18, 4.4), (px + 0.9, py + 0.18, 5.6), "m_paint", srgb("#B8312A"), bevel=True)
    g.box((px - 0.8, py - 0.19, 4.5), (px + 0.8, py - 0.18, 5.5), "emit_shop", (0.12, 0.11, 0.1))
    g.push(vg.translate(px, py - 0.2, 0.0))
    import town_signs
    town_signs.board(g, "display_1890", "pubsign", 5, 0.0, 0.0, 2.8, 1.3, w=1.0)
    g.pop()
    # the car park, the forecourt, a bench and a bin, two planters of bedding
    tk.lane(g, -7.45, -7.45, 7.45, y0 - 0.6, rng, slot="m_paving_gravel", col=(0.46, 0.46, 0.47), z=0.04, seed=seed + 2, puddles=2, water=(0.38, 0.38, 0.4))
    for i in range(6):
        x = -5.5 + i * 2.4
        g.box((x - 0.05, -7.3, 0.05), (x + 0.05, -4.2, 0.065), "m_matte", (1.4, 1.4, 1.35))
    tk.lane(g, -7.45, y1 + 0.02, 7.45, 7.45, rng, slot="m_paving_slab", col=(0.8, 0.8, 0.78), z=0.04, seed=seed + 3, puddles=0)
    cv.park_bench(g, 5.4, y0 - 0.9, 0.0, rng, col=jit(srgb("#6B4A2E"), rng, 0.05))
    for x in (-4.0, 3.0):
        g.box((x - 0.6, y0 - 1.0, 0.0), (x + 0.6, y0 - 0.6, 0.5), PC, (0.85, 0.85, 0.83), bevel=True)
        for k in range(6):
            c = (srgb("#C8342A"), srgb("#D9A82A"), srgb("#E6E2D6"))[k % 3]
            g.box((x - 0.5 + k * 0.17, y0 - 0.92, 0.5), (x - 0.38 + k * 0.17, y0 - 0.68, 0.5 + rng.uniform(0.12, 0.25)), "m_planting", jit(c, rng, 0.08), skip=("z0",))
    return {"main": g, "plants": P, "age": 0.5}


def build_church_1965(seed=1964):
    """church_1965_a, 3 x 3 tiles (24 x 24 m), on an estate or in the replanned centre (front -Y): a modern parish church
    of 1964. One great A-frame roof running down almost to the ground, clad in copper gone green, its front gable a wall
    of coloured glass in a concrete frame, low brick walls under the eaves, a separate campanile of board-marked concrete
    with an open belfry and a steel cross, a paved forecourt with a few trees' places. From above: a long green copper
    roof and a tall concrete tower: unmistakable."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    P = []
    x0, x1, y0, y1 = -6.0, 6.0, -6.2, 10.8
    zw = 1.8                                 # the low walls under the eaves
    zr = 15.0
    # the roof: two planes from the ridge down to the eaves at zw, slightly overhanging the low walls
    cu = jit(cv.VERDIGRIS, rng, 0.04)
    ridge_a, ridge_b = (0.0, y0 - 0.8, zr), (0.0, y1 + 0.4, zr)
    for sx in (-1, 1):
        ea, eb = (sx * (6.0 + 0.5), y0 - 0.8, zw - 0.3), (sx * (6.0 + 0.5), y1 + 0.4, zw - 0.3)
        if sx < 0:
            cv._strips(g, eb, ea, ridge_b, ridge_a, rng, "m_matte", cu, gauge=0.6)
        else:
            cv._strips(g, ea, eb, ridge_a, ridge_b, rng, "m_matte", cu, gauge=0.6)
        for k in range(14):                 # standing seams of the copper
            y = y0 - 0.8 + (y1 - y0 + 1.2) * k / 13
            g.beam((sx * 6.5, y, zw - 0.27), (0.0, y, zr + 0.03), 0.04, 0.04, "m_matte", tuple(c * 0.8 for c in cu), up=(sx * 0.8, 0, 0.6))
    g.beam(np.array(ridge_a) + Z * 0.06, np.array(ridge_b) + Z * 0.06, 0.3, 0.16, "m_matte", tuple(c * 0.85 for c in cu), up=Z)
    # the low side walls, brick, with slit windows
    for sx in (-1, 1):
        g.box((sx * 6.0 - 0.15, y0, -0.2), (sx * 6.0 + 0.15, y1, zw), "m_brick_engineering", (1.0, 1.0, 1.0), bevel=True)
    # the gable walls: a concrete frame filled with coloured glass at the front, brick at the back
    glass_cols = [srgb(h) for h in ("#1E3A7A", "#8A1E22", "#C9A22A", "#2A6A4A", "#5A2A6A", "#1E5A8A", "#D8D0B8")]
    for (yy, front) in ((y0, True), (y1, False)):
        tri = [(-6.0, yy, zw), (6.0, yy, zw), (0.0, yy, zr - 0.2)]
        if front:
            # concrete mullions and transoms, glass panes of many colours behind
            g.add([(-5.9, yy + 0.25, 0.0), (5.9, yy + 0.25, 0.0), (5.9, yy + 0.25, zw), (0.0, yy + 0.25, zr - 0.3), (-5.9, yy + 0.25, zw)], [(0, 1, 2, 3, 4)], "nosnow_interior",
                  (0.03, 0.03, 0.04))
            nx_, nz_ = 10, 14
            for i in range(nx_):
                for j in range(nz_):
                    xa, xb = -5.9 + 11.8 * i / nx_, -5.9 + 11.8 * (i + 1) / nx_
                    za, zb = (zr - 0.3) * j / nz_, (zr - 0.3) * (j + 1) / nz_
                    lim = lambda x: zw + (zr - 0.3 - zw) * (1 - abs(x) / 6.0) if abs(x) < 6.0 else zw
                    top = min(lim(xa), lim(xb))
                    if za > top - 0.05:
                        continue
                    zb = min(zb, top)
                    c = np.array(rng.choice(glass_cols)) * rng.uniform(0.5, 1.0)
                    g.quad((xa, yy + 0.12, za), (xb, yy + 0.12, za), (xb, yy + 0.12, zb), (xa, yy + 0.12, zb), "glass_window", tuple(min(1.0, v * 6) for v in c))
            for i in range(nx_ + 1):
                x = -5.9 + 11.8 * i / nx_
                g.box((x - 0.07, yy - 0.05, 0.0), (x + 0.07, yy + 0.1, zw + (zr - 0.3 - zw) * (1 - abs(x) / 6.0)), PC, (0.95, 0.95, 0.93))
            for j in range(1, 6):
                z = (zr - 0.3) * j / 6
                half = 6.0 if z < zw else 6.0 * (1 - (z - zw) / (zr - 0.3 - zw))
                g.box((-half, yy - 0.05, z - 0.07), (half, yy + 0.1, z + 0.07), PC, (0.95, 0.95, 0.93))
            # the doors under a low concrete canopy
            g.box((-2.0, yy - 2.0, 2.6), (2.0, yy + 0.1, 2.85), PC, (0.95, 0.95, 0.93), bevel=True)
            dc = jit(srgb("#7A4A2A"), rng, 0.05)
            with g.paint("door", base=dc, slots=("m_paint",)):
                for sx in (-1, 1):
                    g.box((sx * 0.75 - 0.6, yy - 0.02, 0.0), (sx * 0.75 + 0.6, yy + 0.05, 2.4), "m_paint", dc)
        else:
            g.add([(6.0, yy, zw), (-6.0, yy, zw), (0.0, yy, zr - 0.2)], [(0, 1, 2)], "m_brick_engineering", (1.0, 1.0, 1.0))
            g.box((-6.0, yy - 0.15, -0.2), (6.0, yy + 0.15, zw), "m_brick_engineering", (1.0, 1.0, 1.0))
    g.anchor("door", (0.0, y0 - 2.4, 0.0))
    # the campanile: a slender tower of four board-marked concrete fins, an open belfry with a bell, a steel cross
    cx, cy = 8.6, -6.4
    for (dx, dy) in ((-0.9, -0.9), (0.9, -0.9), (0.9, 0.9), (-0.9, 0.9)):
        g.box((cx + dx - 0.35, cy + dy - 0.35, -0.2), (cx + dx + 0.35, cy + dy + 0.35, 19.5), "m_stone_boardmark", (1.0, 1.0, 1.0), bevel=True)
    for z in (6.0, 12.0, 16.0, 19.5):
        g.box((cx - 1.3, cy - 1.3, z), (cx + 1.3, cy + 1.3, z + 0.35), "m_stone_boardmark", (1.0, 1.0, 1.0), bevel=True)
    g.lathe([(0.0, 0.0), (0.45, 0.05), (0.55, 0.7), (0.0, 0.75)], 12, "m_brass", srgb("#7A6A3A"), center=(cx, cy, 16.5))
    g.box((cx - 0.06, cy - 0.06, 19.85), (cx + 0.06, cy + 0.06, 23.0), "m_iron", ik.IRON)
    g.box((cx - 0.6, cy - 0.06, 22.0), (cx + 0.6, cy + 0.06, 22.12), "m_iron", ik.IRON)
    g.anchor("bell", (cx, cy, 16.8))
    # the forecourt: pale slabs, a low wall, a notice board, places for trees (anchors)
    tk.lane(g, -11.4, -11.4, 11.4, y0 - 0.1, rng, slot="m_paving_slab", col=(0.9, 0.9, 0.88), z=0.05, seed=seed + 2, puddles=1)
    tk.lane(g, -11.4, y1 + 0.5, 11.4, 11.4, rng, slot="m_paving_slab", col=(0.85, 0.85, 0.83), z=0.04, seed=seed + 3, puddles=0)
    for i, (x, y) in enumerate(((-9.0, -8.5), (-9.5, 2.0), (9.5, 4.0), (-9.0, 9.0))):
        g.anchor(f"tree_{i}", (x, y, 0.0))
    return {"main": g, "plants": P, "age": 0.45}


def build_baths_1968(seed=1968):
    """baths_1968_a, 5 x 3 tiles (40 x 24 m), in the centre or a park (front -Y): municipal swimming baths of 1968. A pool
    hall under a folded-plate roof of concrete (a row of V-folds across the hall), its long sides glazed from floor to
    roof, a low entrance and changing block across the front in buff brick with a band of orange and white panels and the
    name in letters, a plant room with a stack. From above: a zigzag roof of pale concrete beside a flat block."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    P = []
    # the entrance and changing block across the front
    ex0, ex1, ey0, ey1, ez = -18.6, 18.6, -9.6, -4.4, 4.4
    esh = pt.Shell(ex0, ey0, ex1, ey1, -0.25, ez)
    edoor = esh.opening(0, 18.6, 4.0, 0.0, 2.6, reveal=0.3)
    ewin = [esh.opening(0, s, 5.0, 1.0, 1.2, reveal=0.2) for s in (5.0, 11.0, 26.2, 32.2)]
    esh.build(g, ("m_brick_wirecut", (1.0, 0.98, 0.95)), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ez, top_dark=0.03), cell=2.0)
    _panel_band(g, (ex0, ey0), (ex1, ey0), 2.6, ez - 0.3, rng, [srgb("#D2662A"), srgb("#E6E4DC"), srgb("#D2662A"), srgb("#C99A2E")])
    tk.flat_roof(g, ex0, ey0, ex1, ey1, ez, rng, parapet=0.35, wall=0.25, parapet_slot=PC, parapet_col=(0.9, 0.9, 0.88), coping=PC, coping_col=(0.95, 0.95, 0.93),
                 seed=seed + 1)
    for f in ewin:
        g.push(f)
        tk.ribbon(g, 5.0, 1.2, rng, bay=1.25, frame=ALU, slot="m_alu", depth=0.6, blinds=0.1)
        g.pop()
    g.push(edoor)
    tk.ribbon(g, 4.0, 2.6, rng, bay=1.0, frame=ALU, slot="m_alu", depth=2.0, sill=False, blinds=0.0)
    g.pop()
    g.box((-3.0, ey0 - 1.8, 2.9), (3.0, ey0 + 0.02, 3.15), PC, (0.95, 0.95, 0.93), bevel=True)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1965", 0, 0.0, ey0 - 0.06, ez - 1.55, 0.55, w=4.4)
    except Exception:  # noqa: BLE001
        pass
    g.anchor("door", (0.0, ey0 - 1.9, 0.0))
    # the pool hall: glazed long sides, brick ends, the folded-plate roof
    hx0, hx1, hy0, hy1, hz = -18.6, 18.6, -4.4, 10.6, 6.0
    nfold = 8
    W = (hx1 - hx0) / nfold
    for sx in (-1, 1):
        xx = hx0 if sx < 0 else hx1
        g.box((xx - 0.15, hy0, -0.2), (xx + 0.15, hy1, hz), "m_brick_wirecut", (1.0, 0.98, 0.95), bevel=True)
    # long glazed sides (+Y back and above the entrance block at the front): concrete columns at each fold
    for yy, side in ((hy1, 1), (hy0, -1)):
        z0 = 0.0 if side > 0 else ez + 0.3
        if side > 0:
            g.quad((hx1, yy + 0.02, z0), (hx0, yy + 0.02, z0), (hx0, yy + 0.02, hz), (hx1, yy + 0.02, hz), "glass_window")
        else:
            g.quad((hx0, yy - 0.02, z0), (hx1, yy - 0.02, z0), (hx1, yy - 0.02, hz), (hx0, yy - 0.02, hz), "glass_window")
        g.add([(hx0, yy - 0.6 * side, z0), (hx1, yy - 0.6 * side, z0), (hx1, yy - 0.6 * side, hz), (hx0, yy - 0.6 * side, hz)],
              [(0, 1, 2, 3) if side < 0 else (3, 2, 1, 0)], "nosnow_interior", (0.06, 0.12, 0.14))
        for i in range(nfold + 1):
            x = hx0 + W * i
            g.box((x - 0.25, yy - 0.25, -0.2 if side > 0 else ez), (x + 0.25, yy + 0.25, hz + 0.6), PC, (0.95, 0.95, 0.93), bevel=True)
        for i in range(nfold * 3):
            x = hx0 + W * i / 3
            g.box((x - 0.03, yy - 0.04 * side - 0.03, z0), (x + 0.03, yy - 0.04 * side + 0.03, hz), "m_alu", ALU)
        g.box((hx0, yy - 0.04, (z0 + hz) / 2 - 0.03), (hx1, yy + 0.04, (z0 + hz) / 2 + 0.03), "m_alu", ALU)
    # the folds: each bay a V running front to back, the valleys on the columns, the ridges between
    zr, zv = hz + 2.4, hz + 0.6
    for i in range(nfold):
        xa, xm, xb = hx0 + W * i, hx0 + W * (i + 0.5), hx0 + W * (i + 1)
        for (p, q) in ((xa, xm), (xm, xb)):
            za = zv if p == xa else zr
            zb = zr if q == xm else zv
            ya, yb = hy0 - 0.8, hy1 + 0.8
            quad = [(p, ya, za), (q, ya, zb), (q, yb, zb), (p, yb, za)]
            nrm = np.cross(np.array(quad[1]) - np.array(quad[0]), np.array(quad[3]) - np.array(quad[0]))
            if nrm[2] < 0:
                quad = quad[::-1]
            g.add(quad, [(0, 1, 2, 3)], "m_stone_concrete_white", (0.95, 0.95, 0.93))
            g.add(quad[::-1], [(0, 1, 2, 3)], "nosnow_under", (0.75, 0.75, 0.72))
        for yy in (hy0 - 0.8, hy1 + 0.8):        # the fold's end: a triangle edge beam
            g.add([(xa, yy, zv), (xm, yy, zr), (xb, yy, zv), (xm, yy, zv - 0.4)], [(0, 1, 2, 3) if yy > 0 else (3, 2, 1, 0)], "m_stone_concrete_white", (0.88, 0.88, 0.86))
    # the plant room and its stack at +X behind
    ik.round_chimney(g, 16.0, 9.0, hz, 9.0, 0.35, 0.3, rng, name="chimney_a", plinth=1.0)
    tk.lane(g, -19.4, -11.4, 19.4, ey0 - 0.02, rng, slot="m_paving_slab", col=(0.88, 0.88, 0.86), z=0.05, seed=seed + 4, puddles=1)
    tk.lane(g, -19.4, hy1 + 0.05, 19.4, 11.4, rng, slot="m_paving_slab", col=(0.82, 0.82, 0.8), z=0.04, seed=seed + 5, puddles=0)
    return {"main": g, "plants": P, "age": 0.5}


def build_school_1965(seed=1963):
    """school_1965_a, 6 x 4 tiles (48 x 32 m), front (-Y) to the road: a system-built comprehensive of 1963 (a light steel
    frame with standard panels). A two-storey teaching block with long ribbon windows and bands of coloured panels (blue
    and yellow by default, per instance their own), a flat roof with felt and rooflights, a single-storey link to a tall
    sports hall clad in profiled sheeting with a clerestory, a concrete canopy at the entrance with the name, a tarmac
    playground with painted courts, a car park and a bicycle shelter. From above: flat grey roofs in an L, coloured bands,
    a lined playground."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    P = []
    soot = cv.soot(z_top=8.0, top_dark=0.03)
    # the teaching block along the back
    tx0, tx1, ty0, ty1, tz = -22.0, 10.0, 3.6, 13.0, 7.4
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.25, tz)
    L = tx1 - tx0
    rib = [tsh.opening(0, L / 2, L - 1.2, zz, 1.6, reveal=0.12) for zz in (0.9, 4.6)]
    ribb = [tsh.opening(2, L / 2, L - 1.2, zz, 1.4, reveal=0.12) for zz in (1.0, 4.7)]
    door = tsh.opening(3, 4.6, 2.0, 0.0, 2.4, reveal=0.2)
    tsh.build(g, ("m_brick_wirecut", (1.0, 0.98, 0.95)), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    blue, yel = srgb("#2850A0"), srgb("#C9A227")
    for (yy, a, b) in ((ty0, (tx0, ty0), (tx1, ty0)), (ty1, (tx1, ty1), (tx0, ty1))):
        _panel_band(g, a, b, 2.55, 4.5, rng, [blue, blue, yel], group="panel_a")
        _panel_band(g, a, b, 6.3, tz - 0.05, rng, [yel, blue, blue], group="panel_b")
    tk.flat_roof(g, tx0, ty0, tx1, ty1, tz, rng, parapet=0.4, wall=0.2, parapet_slot=PC, parapet_col=(0.9, 0.9, 0.88), coping="m_alu", coping_col=ALU, seed=seed + 1,
                 surface="m_matte", col=(0.2, 0.2, 0.2))
    for x in np.arange(tx0 + 3.0, tx1 - 2.0, 4.0):        # rooflights: small glazed pyramids
        g.box((x - 0.6, 7.4, tz + 0.05), (x + 0.6, 9.2, tz + 0.35), PC, (0.9, 0.9, 0.88))
        g.lathe([(0.9, 0.0), (0.0, 0.45)], 4, "glass_window", (1, 1, 1), center=(x, 8.3, tz + 0.35), arc=(45.0, 405.0))
    for f in rib:
        g.push(f)
        tk.ribbon(g, L - 1.2, 1.6, rng, bay=1.2, frame=ALU, slot="m_alu", depth=2.4, blinds=0.35)
        g.pop()
    for f in ribb:
        g.push(f)
        tk.ribbon(g, L - 1.2, 1.4, rng, bay=1.2, frame=ALU, slot="m_alu", depth=2.0, blinds=0.2)
        g.pop()
    g.push(door)
    tk.ribbon(g, 2.0, 2.4, rng, bay=1.0, frame=ALU, slot="m_alu", depth=2.0, sill=False, blinds=0.0)
    g.pop()
    # the entrance link and its canopy with the name
    lx0, lx1, ly0, ly1 = tx1, 15.0, 5.0, 11.0
    lsh = pt.Shell(lx0, ly0, lx1, ly1, -0.25, 3.6)
    lg = lsh.opening(0, 2.5, 4.0, 0.0, 2.6, reveal=0.15)
    lsh.build(g, ("m_brick_wirecut", (1.0, 0.98, 0.95)), walls=(0, 2), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    tk.flat_roof(g, lx0, ly0, lx1, ly1, 3.6, rng, parapet=0.3, wall=0.2, parapet_slot=PC, parapet_col=(0.9, 0.9, 0.88), seed=seed + 2, surface="m_matte", col=(0.2, 0.2, 0.2))
    g.push(lg)
    tk.ribbon(g, 4.0, 2.6, rng, bay=1.0, frame=ALU, slot="m_alu", depth=3.0, sill=False, blinds=0.0)
    g.pop()
    g.box((lx0 - 0.5, ly0 - 3.0, 2.9), (lx1 + 0.5, ly0 + 0.02, 3.15), PC, (0.95, 0.95, 0.93), bevel=True)
    for x in (lx0, lx1):
        g.box((x - 0.1, ly0 - 2.9, 0.0), (x + 0.1, ly0 - 2.7, 2.9), "m_alu", ALU)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1965", 1, -6.0, ty0 - 0.06, 5.0, 0.6, w=4.8)
    except Exception:  # noqa: BLE001
        pass
    g.anchor("door", ((lx0 + lx1) / 2, ly0 - 3.3, 0.0))
    # the sports hall: profiled cladding over a brick plinth, a clerestory strip, a low-pitched roof
    sx0, sx1, sy0, sy1, sz = 15.0, 23.0, 0.0, 14.8, 8.6
    ssh = pt.Shell(sx0, sy0, sx1, sy1, -0.25, sz)
    ssh.build(g, lambda k, s, z: ("m_brick_wirecut", (1.0, 0.98, 0.95)) if z < 2.2 else ("m_clad_profiled", (0.9, 0.95, 1.0), vg.paint_alpha("panel_b", 1)),
              zsplit=[2.2], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    for k in (1, 3):
        a, b = ssh.walls[k]["a"], ssh.walls[k]["a"] + ssh.walls[k]["d"] * ssh.wall_len(k)
        n = ssh.walls[k]["n"]
        g.add([(a[0] + n[0] * 0.03, a[1] + n[1] * 0.03, sz - 1.4), (b[0] + n[0] * 0.03, b[1] + n[1] * 0.03, sz - 1.4), (b[0] + n[0] * 0.03, b[1] + n[1] * 0.03, sz - 0.4),
               (a[0] + n[0] * 0.03, a[1] + n[1] * 0.03, sz - 0.4)], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
    cv.hipped_roof(g, sx0, sx1, sy0, sy1, sz, 8.0, rng, slot="m_clad_profiled", col=(0.75, 0.78, 0.8), oh=0.3, hips=(False, False), gauge=2.0)
    # the playground with painted courts in white and yellow, the car park, a bicycle shelter
    tk.lane(g, -23.4, -15.4, 13.0, 2.6, rng, slot="m_paving_gravel", col=(0.42, 0.42, 0.43), z=0.04, seed=seed + 3, puddles=3, water=(0.35, 0.35, 0.37))
    white, ylw = (1.5, 1.5, 1.45), (1.4, 1.15, 0.35)

    def ln(a, b, c):
        a, b = np.array(a, float), np.array(b, float)
        t = (b - a) / np.linalg.norm(b - a)
        n = np.array([-t[1], t[0]]) * 0.05
        g.add([(*(a - n), 0.06), (*(b - n), 0.06), (*(b + n), 0.06), (*(a + n), 0.06)], [(0, 1, 2, 3)], "m_matte", c)
    for (cx0, cy0, cx1, cy1, c) in ((-21.0, -13.0, -6.0, -6.0, white), (-4.0, -13.0, 11.0, -6.0, ylw)):
        for (a, b) in (((cx0, cy0), (cx1, cy0)), ((cx1, cy0), (cx1, cy1)), ((cx1, cy1), (cx0, cy1)), ((cx0, cy1), (cx0, cy0)), (((cx0 + cx1) / 2, cy0), ((cx0 + cx1) / 2, cy1))):
            ln(a, b, c)
        for k in range(16):
            a0, a1 = 2 * math.pi * k / 16, 2 * math.pi * (k + 1) / 16
            cxm, cym = (cx0 + cx1) / 2, (cy0 + cy1) / 2
            ln((cxm + 1.8 * math.cos(a0), cym + 1.8 * math.sin(a0)), (cxm + 1.8 * math.cos(a1), cym + 1.8 * math.sin(a1)), c)
    tk.lane(g, 13.2, -15.4, 23.4, -0.4, rng, slot="m_paving_gravel", col=(0.46, 0.46, 0.47), z=0.04, seed=seed + 4, puddles=1)
    for k in range(5):
        y = -14.0 + k * 2.6
        ln((14.0, y), (19.0, y), white)
    for x in np.arange(-23.0, 23.1, 2.5):
        g.box((x - 0.04, -15.4, 0.0), (x + 0.04, -15.32, 1.8), "m_zinc", srgb("#6A6E70"))
    g.box((-23.0, -15.4, 1.7), (23.0, -15.32, 1.76), "m_zinc", srgb("#6A6E70"))
    ik.corrugated(g, (-22.5, -1.0, 2.2), (-22.5, 1.6, 2.4), (-14.0, 1.6, 2.4), col=(0.78, 0.8, 0.82))
    for x in (-22.4, -18.2, -14.1):
        g.box((x - 0.04, -1.0, 0.0), (x + 0.04, -0.9, 2.2), "m_zinc", srgb("#6A6E70"))
    return {"main": g, "plants": P, "age": 0.5}


def build_light_unit(seed=1971):
    """unit_1965_light_a, 4 x 3 tiles (32 x 24 m), on an industrial estate (front -Y to the estate road): a light-
    industrial unit of about 1970. A steel portal shed clad in profiled sheeting under a shallow roof with strips of
    rooflights, two big roller shutters in the company's colour, a two-storey office front in brick with a ribbon window
    and a coloured fascia with the firm's name, a yard of concrete with parking bays, a skip and pallets. From above: a
    long grey-green roof with pale rooflight stripes, a coloured fascia, a yard."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    P = []
    sx0, sx1, sy0, sy1, sz = -15.1, 15.1, -3.0, 10.9, 6.4
    ssh = pt.Shell(sx0, sy0, sx1, sy1, -0.25, sz)
    doors = [ssh.opening(0, s, 4.6, 0.0, 4.8, reveal=0.15) for s in (17.0, 24.6)]
    ssh.build(g, lambda k, s, z: ("m_brick_wirecut", (0.95, 0.92, 0.9)) if z < 1.6 else ("m_clad_profiled", (1.0, 1.0, 1.0), vg.paint_alpha("panel_b", 0)),
              zsplit=[1.6], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=sz, top_dark=0.03), cell=2.0)
    zr = cv.hipped_roof(g, sx0, sx1, sy0, sy1, sz, 6.0, rng, slot="m_clad_profiled", col=(0.82, 0.86, 0.84), oh=0.3, hips=(False, False), gauge=3.0)
    for k in range(5):                     # rooflight strips across both slopes
        x = sx0 + 3.0 + k * 6.0
        for sgn in (-1, 1):
            ym = (sy0 + sy1) / 2
            ye = ym + sgn * ((sy1 - sy0) / 2 - 0.6)
            g.add([(x - 0.6, ym, zr + 0.05), (x + 0.6, ym, zr + 0.05), (x + 0.6, ye, sz + 0.12), (x - 0.6, ye, sz + 0.12)], [(0, 1, 2, 3) if sgn < 0 else (3, 2, 1, 0)],
                  "m_matte", (0.85, 0.88, 0.86))
    for xe in (sx0, sx1):                  # the gables above the eaves: sheeting triangles
        ym = (sy0 + sy1) / 2
        tri = [(xe, sy0, sz), (xe, sy1, sz), (xe, ym, zr)]
        g.add(tri if xe > 0 else tri[::-1], [(0, 1, 2)], "m_clad_profiled", (1.0, 1.0, 1.0))
    shutter = jit(rng.choice([srgb("#2850A0"), srgb("#C8312B"), srgb("#2F7F86"), srgb("#C99A2E")]), rng, 0.04)
    with g.paint("garage", base=shutter, slots=("m_paint",)):
        for f in doors:
            g.push(f)
            g.box((-2.3, 0.08, 0.0), (2.3, 0.14, 4.8), "m_paint", shutter)
            for k in range(24):
                z = 0.1 + k * 0.2
                g.box((-2.3, 0.06, z), (2.3, 0.08, z + 0.03), "m_paint", tuple(c * 0.8 for c in shutter))
            g.box((-2.5, -0.2, 4.8), (2.5, 0.2, 5.3), "m_paint", tuple(c * 0.9 for c in shutter))
            g.pop()
    # the office front: two storeys of brick, a ribbon window, a coloured fascia with the name
    ox0, ox1, oy0, oy1, oz = -15.2, -1.0, -6.8, -3.0, 6.0
    osh = pt.Shell(ox0, oy0, ox1, oy1, -0.25, oz)
    orib = [osh.opening(0, (ox1 - ox0) / 2, ox1 - ox0 - 1.2, zz, 1.3, reveal=0.12) for zz in (0.9, 3.7)]
    od = osh.opening(1, 1.9, 1.4, 0.0, 2.3, reveal=0.2)
    osh.build(g, ("m_brick_red_stock", (0.95, 0.9, 0.88)), walls=(0, 1, 3), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=oz, top_dark=0.03), cell=2.0)
    tk.flat_roof(g, ox0, oy0, ox1, oy1, oz, rng, parapet=0.0, wall=0.2, seed=seed + 1, edges=(), surface="m_matte", col=(0.22, 0.22, 0.22))
    fcol = jit(rng.choice([srgb("#D9702A"), srgb("#2F7F86"), srgb("#C8312B"), srgb("#C9A227")]), rng, 0.04)
    with g.paint("fascia", base=fcol, slots=("m_paint",)):
        g.box((ox0 - 0.15, oy0 - 0.15, oz - 0.9), (ox1 + 0.15, oy1, oz + 0.15), "m_paint", fcol, bevel=True)
    try:
        import town_signs
        town_signs.board(g, "signs_1965", "fascia", rng.randrange(1000), (ox0 + ox1) / 2, oy0 - 0.17, oz - 0.82, 0.62, w=min(0.62 * 8.0, ox1 - ox0 - 1.0))
    except Exception:  # noqa: BLE001
        pass
    for f in orib:
        g.push(f)
        tk.ribbon(g, ox1 - ox0 - 1.2, 1.3, rng, bay=1.2, frame=ALU, slot="m_alu", depth=2.0, blinds=0.45)
        g.pop()
    g.push(od)
    pt.door(g, 1.4, 2.3, rng, col=jit(srgb("#6B4A2E"), rng, 0.05), frame_col=ALU, panels=2, steps=0, with_steps=False)
    g.pop()
    g.anchor("door", (ox1 + 0.8, oy0 + 1.9, 0.0))
    # the yard: concrete with bays, a skip, pallets, a forklift's place (anchor)
    tk.lane(g, -15.4, -11.4, 15.4, oy0 - 0.02, rng, slot="m_paving_slab", col=(0.78, 0.78, 0.76), z=0.04, seed=seed + 2, puddles=3)
    tk.lane(g, ox1 + 0.02, oy0 - 0.02, 15.4, sy0 - 0.02, rng, slot="m_paving_slab", col=(0.76, 0.76, 0.74), z=0.04, seed=seed + 3, puddles=1)
    for i in range(7):
        x = -14.0 + i * 2.5
        g.box((x - 0.05, -11.2, 0.05), (x + 0.05, -8.0, 0.065), "m_matte", (1.4, 1.4, 1.35))
    skc = jit(srgb("#C9A227"), rng, 0.05)
    g.hexa([(9.0, -10.4, 0.05), (12.6, -10.4, 0.05), (12.6, -8.8, 0.05), (9.0, -8.8, 0.05), (8.4, -10.6, 1.5), (13.2, -10.6, 1.5), (13.2, -8.6, 1.5), (8.4, -8.6, 1.5)],
           "m_paint", skc, skip=("z1",))
    ik.heap(g, 10.8, -9.6, 1.6, 0.6, 0.5, "m_timber_bare", (0.7, 0.66, 0.6), seed=seed, base=1.3, segs=16, rings=5)
    for k in range(6):
        x, y = 4.0 + (k % 3) * 1.3, -6.2 + (k // 3) * 1.1
        for j in range(rng.randint(1, 4)):
            g.box((x - 0.6, y - 0.5, 0.05 + j * 0.15), (x + 0.6, y + 0.5, 0.17 + j * 0.15), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))
    g.anchor("forklift", (6.0, -8.0, 0.0))
    return {"main": g, "plants": P, "age": 0.55}


def build_health_centre(seed=1972):
    """health_1970_a, 2 x 2 tiles (16 x 16 m), on an estate (front -Y): a health centre of 1972. A single storey of
    brown brick with a deep fascia of teal panels and the name in aluminium letters, a ribbon of windows, a flat roof
    with a plant room and rooflights, an entrance under a cantilevered concrete canopy with a ramp and a handrail,
    planters of shrubs, a car park with an ambulance bay. From above: a flat roof with a teal band, a canopy."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    P = []
    x0, x1, y0, y1, zh = -7.0, 7.0, -2.4, 6.8, 3.6
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zh)
    rib = [sh.opening(0, s, 4.0, 0.9, 1.4, reveal=0.15) for s in (2.6, 11.4)] + [sh.opening(k, 4.6, 6.0, 0.9, 1.4, reveal=0.15) for k in (1, 3)]
    door = sh.opening(0, 7.0, 2.4, 0.0, 2.4, reveal=0.2)
    sh.build(g, ("m_brick_wirecut", (0.92, 0.86, 0.82)), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zh, top_dark=0.02), cell=2.0)
    teal = srgb("#2F7F86")
    _panel_band(g, (x0, y0), (x1, y0), zh - 0.9, zh + 0.5, rng, [teal], group="panel_a")
    _panel_band(g, (x1, y0), (x1, y1), zh - 0.9, zh + 0.5, rng, [teal], group="panel_a")
    _panel_band(g, (x0, y1), (x0, y0), zh - 0.9, zh + 0.5, rng, [teal], group="panel_a")
    tk.flat_roof(g, x0, y0, x1, y1, zh, rng, parapet=0.5, wall=0.2, parapet_slot="m_brick_wirecut", parapet_col=(0.92, 0.86, 0.82), seed=seed + 1, surface="m_matte",
                 col=(0.22, 0.22, 0.22))
    tk.plant_room(g, -2.0, 2.6, 2.4, 5.4, zh, 1.8, rng, slot="m_brick_wirecut", col=(0.92, 0.86, 0.82))
    try:
        import civic_signs
        civic_signs.board(g, "civic_1965", 4, 0.0, y0 - 0.08, zh - 0.75, 0.5, w=4.0)
    except Exception:  # noqa: BLE001
        pass
    for f in rib:
        g.push(f)
        tk.ribbon(g, 4.0 if f is rib[0] or f is rib[1] else 6.0, 1.4, rng, bay=1.0, frame=ALU, slot="m_alu", depth=2.0, blinds=0.4)
        g.pop()
    g.push(door)
    tk.ribbon(g, 2.4, 2.4, rng, bay=1.2, frame=ALU, slot="m_alu", depth=2.0, sill=False, blinds=0.0)
    g.pop()
    g.box((-2.6, y0 - 3.0, 2.7), (2.6, y0 + 0.02, 2.95), PC, (0.95, 0.95, 0.93), bevel=True)
    g.box((-2.4, y0 - 4.8, 0.0), (2.4, y0 - 0.1, 0.25), PC, (0.88, 0.88, 0.86))
    g.beam((-2.3, y0 - 4.8, 1.1), (-2.3, y0 - 0.2, 1.1), 0.04, 0.04, "m_zinc", (0.7, 0.7, 0.7), up=Z)
    g.anchor("door", (0.0, y0 - 5.2, 0.0))
    for x in (-5.4, 5.4):
        g.box((x - 1.2, y0 - 2.0, 0.0), (x + 1.2, y0 - 0.6, 0.5), PC, (0.85, 0.85, 0.83), bevel=True)
        for k in range(5):
            g.box((x - 1.0 + k * 0.45, y0 - 1.8, 0.5), (x - 0.65 + k * 0.45, y0 - 0.8, 0.5 + rng.uniform(0.3, 0.7)), "m_planting", jit((0.4, 0.5, 0.3), rng, 0.1),
                  skip=("z0",))
    tk.lane(g, -7.45, -7.45, 7.45, y0 - 0.02, rng, slot="m_paving_gravel", col=(0.44, 0.44, 0.45), z=0.04, seed=seed + 2, puddles=1, water=(0.36, 0.36, 0.38))
    yel = (1.4, 1.15, 0.35)
    for x in (-6.8, -4.0):
        g.box((x - 0.05, -7.3, 0.05), (x + 0.05, -5.0, 0.065), "m_matte", yel)
    g.box((-6.8, -7.35, 0.05), (-4.0, -7.25, 0.065), "m_matte", yel)
    tk.lane(g, -7.45, y1 + 0.02, 7.45, 7.45, rng, slot="m_paving_slab", col=(0.8, 0.8, 0.78), z=0.04, seed=seed + 3, puddles=0)
    return {"main": g, "plants": P, "age": 0.45}
