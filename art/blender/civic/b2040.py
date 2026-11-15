"""Glass and Current, late (2020s), and The Quiet (2030 on): the new public buildings and the new works.

school_2025_a        a school of timber and coloured panels under a big solar monopitch, a glazed hall, a games court
farm_2040_vertical_a a vertical farm: a glass tower lit magenta by grow lights, a timber frame, solar on top
data_2045_hall_a     a data hall: a long pale windowless box, rows of coolers on the roof, a green roof, solar carports
library_2035_a       a library: timber and glass under a sawtooth green roof, a reading room window over the square
"""
import math
import random

import numpy as np

import cv
from cv import Z, jit, srgb, mats, vg, pt, rf, tk, ik, DRESS

ALU, ALU_DARK = tk.ALU, tk.ALU_DARK
CONC = "m_stone_concrete_white"
ik.slot("m_clad_alu", None, tile=3.0, rough=0.45, flat=srgb("#B8BCBE"))
TIMB = "m_timber_clad"


def _solar(g, x0, y0, x1, y1, z, rng, tilt=0.0, gap=0.04, rows=None):
    """A field of solar panels on a frame: rows along X, tilted toward -Y by tilt degrees."""
    ph = 1.0
    nrow = rows or max(1, int((y1 - y0) / (ph * math.cos(math.radians(tilt)) + 0.4)))
    for r in range(nrow):
        ya = y0 + (y1 - y0) * r / nrow
        yb = ya + ph * math.cos(math.radians(tilt))
        zb = z + ph * math.sin(math.radians(tilt))
        g.add([(x0, ya, z + 0.25), (x1, ya, z + 0.25), (x1, yb, zb + 0.25), (x0, yb, zb + 0.25)], [(0, 1, 2, 3)], "m_solar", (1, 1, 1),
              uv=[(0, 0), (x1 - x0, 0), (x1 - x0, ph), (0, ph)])
        g.add([(x0, yb, zb + 0.22), (x1, yb, zb + 0.22), (x1, ya, z + 0.22), (x0, ya, z + 0.22)], [(0, 1, 2, 3)], "nosnow_under", (0.3, 0.3, 0.3))
        for x in (x0 + 0.2, x1 - 0.2):
            g.box((x - 0.03, yb - 0.05, z), (x + 0.03, yb + 0.05, zb + 0.22), "m_zinc", (0.6, 0.6, 0.6))


def _line(g, a, b, col, w=0.08, z=0.06):
    a, b = np.array(a, float), np.array(b, float)
    t = (b - a) / np.linalg.norm(b - a)
    n = np.array([-t[1], t[0]]) * w / 2
    g.add([(*(a - n), z), (*(b - n), z), (*(b + n), z), (*(a + n), z)], [(0, 1, 2, 3)], "m_matte", col)


def build_school_2025(seed=2024):
    """school_2025_a, 5 x 4 tiles (40 x 32 m), front (-Y) to the road: a primary school of 2024. Two storeys of pale
    brick and vertical timber boarding with panels in three colours round the windows, one big monopitch roof rising to
    the north covered in solar panels, a glazed double-height hall at the entrance under a deep timber canopy, a fenced
    games court with a green surface and coloured lines, a planted rain garden, bicycle shelters. From above: a dark solar
    roof, a bright green court, coloured window surrounds."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1995"
    P = []
    x0, x1, y0, y1 = -18.0, 8.0, 1.0, 14.6
    zf, zb = 7.2, 9.6                        # eaves at the front (-Y) and the back
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zb)
    L0 = x1 - x0
    wins = [sh.opening(k, s, 1.8, zz, 2.2, reveal=0.25) for k in (0, 2) for s in np.arange(2.2, L0 - 1.0, 3.0) for zz in (0.9, 4.5)]
    sh.build(g, lambda k, s, z: ("m_brick_lime", (1.0, 1.0, 0.98)) if z < 3.6 else (TIMB, (1.0, 1.0, 1.0)), zsplit=[3.6], uvoff=(rng.uniform(0, 2), 0),
             shade=cv.soot(z_top=zb, top_dark=0.02), cell=2.0)
    cols = [srgb("#C4252A"), srgb("#F0C21E"), srgb("#2C7A3E"), srgb("#2E6E72")]
    for i, f in enumerate(wins):
        g.push(f)
        tk.ribbon(g, 1.8, 2.2, rng, bay=0.9, frame=ALU_DARK, slot="m_alu", depth=2.4, blinds=0.3)
        c = cols[i % len(cols)]
        with g.paint("panel_a" if i % 2 else "panel_b", unit=1 + i % 7, base=c, slots=("m_paint",)):
            g.box((-1.05, -0.32, -0.15), (1.05, -0.22, 2.35), "m_paint", c, skip=("y1",))
        g.pop()
    # the monopitch roof covered in solar panels
    oh = 0.6
    ea, eb = (x0 - oh, y0 - oh, zf), (x1 + oh, y0 - oh, zf)
    ra, rb = (x0 - oh, y1 + oh, zb + 0.2), (x1 + oh, y1 + oh, zb + 0.2)
    cv._strips(g, ea, eb, ra, rb, rng, "m_zinc", (0.42, 0.44, 0.46), gauge=3.0)
    g.box((x0, y0, zf - 0.3), (x1, y1, zf), TIMB, (1.0, 1.0, 1.0))
    tilt = math.degrees(math.atan2(zb - zf, y1 - y0))
    for r in range(int((y1 - y0) / 1.1)):
        ya = y0 + 0.3 + r * 1.1
        za = zf + (ya - y0) / (y1 - y0) * (zb - zf + 0.2) + 0.06
        g.add([(x0 + 0.4, ya, za), (x1 - 0.4, ya, za), (x1 - 0.4, ya + 1.0, za + (zb - zf) / (y1 - y0)), (x0 + 0.4, ya + 1.0, za + (zb - zf) / (y1 - y0))],
              [(0, 1, 2, 3)], "m_solar", (1, 1, 1), uv=[(0, 0), (L0 - 0.8, 0), (L0 - 0.8, 1.0), (0, 1.0)])
    # the hall at +X: double height, glazed to the road, under a deep timber canopy; the name over the door
    hx0, hx1, hy0, hy1, hz = x1, 17.8, -2.0, 12.0, 8.4
    hsh = pt.Shell(hx0, hy0, hx1, hy1, -0.25, hz)
    hg = hsh.opening(0, (hx1 - hx0) / 2, hx1 - hx0 - 1.0, 0.0, hz - 0.8, reveal=0.15)
    hs = [hsh.opening(1, s, 2.2, 1.0, 5.6, reveal=0.2) for s in (3.0, 7.0, 11.0)]
    hsh.build(g, (TIMB, (1.0, 1.0, 1.0)), walls=(0, 1, 2), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=hz, top_dark=0.02), cell=2.0)
    g.push(hg)
    tk.curtain(g, hx1 - hx0 - 1.0, hz - 0.8, rng, bay=1.6, floor=hz - 0.8, spandrel=0.2, mull=ALU_DARK, glass="glass_office", depth=6.0, blinds=0.0)
    g.pop()
    for f in hs:
        g.push(f)
        tk.ribbon(g, 2.2, 5.6, rng, bay=1.1, frame=ALU_DARK, slot="m_alu", depth=3.0, blinds=0.2)
        g.pop()
    g.add([(hx0 - 0.4, hy0 - 3.0, hz + 0.1), (hx1 + 0.6, hy0 - 3.0, hz + 0.1), (hx1 + 0.6, hy1 + 0.6, hz + 0.7), (hx0 - 0.4, hy1 + 0.6, hz + 0.7)], [(0, 1, 2, 3)],
          "m_sedum", (1.0, 1.0, 1.0))
    g.add([(hx0 - 0.4, hy1 + 0.6, hz + 0.68), (hx1 + 0.6, hy1 + 0.6, hz + 0.68), (hx1 + 0.6, hy0 - 3.0, hz + 0.08), (hx0 - 0.4, hy0 - 3.0, hz + 0.08)], [(0, 1, 2, 3)],
          "m_timber_new", (1.0, 1.0, 1.0))
    for x in (hx0 + 0.2, hx1 + 0.3):
        g.box((x - 0.12, hy0 - 2.8, 0.0), (x + 0.12, hy0 - 2.56, hz + 0.1), "m_timber_new", (1.0, 1.0, 1.0), bevel=True)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1965", 1, (hx0 + hx1) / 2, hy0 - 3.02, hz - 0.6, 0.55, w=4.4)
    except Exception:  # noqa: BLE001
        pass
    g.anchor("door", ((hx0 + hx1) / 2, hy0 - 3.4, 0.0))
    # the games court: green with coloured lines, a weldmesh fence; the rain garden; bicycle shelters
    cx0, cx1, cy0, cy1 = -18.6, -2.0, -14.6, -1.6
    g.add([(cx0, cy0, 0.05), (cx1, cy0, 0.05), (cx1, cy1, 0.05), (cx0, cy1, 0.05)], [(0, 1, 2, 3)], "m_matte", srgb("#3E7A4A"))
    for (rx0, ry0, rx1, ry1, c) in ((cx0 + 0.6, cy0 + 0.6, cx1 - 0.6, cy1 - 0.6, (1.4, 1.4, 1.35)), (cx0 + 1.6, cy0 + 1.4, cx1 - 1.6, cy1 - 1.4, (1.4, 1.1, 0.3))):
        for (a, b) in (((rx0, ry0), (rx1, ry0)), ((rx1, ry0), (rx1, ry1)), ((rx1, ry1), (rx0, ry1)), ((rx0, ry1), (rx0, ry0))):
            _line(g, a, b, c, z=0.07)
    _line(g, ((cx0 + cx1) / 2, cy0 + 0.6), ((cx0 + cx1) / 2, cy1 - 0.6), (1.4, 1.4, 1.35), z=0.07)
    for k in range(20):
        a0, a1 = 2 * math.pi * k / 20, 2 * math.pi * (k + 1) / 20
        cxm, cym = (cx0 + cx1) / 2, (cy0 + cy1) / 2
        _line(g, (cxm + 2.0 * math.cos(a0), cym + 2.0 * math.sin(a0)), (cxm + 2.0 * math.cos(a1), cym + 2.0 * math.sin(a1)), (0.5, 0.75, 1.4),
              z=0.07)
    fence = jit(srgb("#2E4A3A"), rng, 0.04)
    with g.paint("iron", base=fence, slots=("m_iron",)):
        for (a, b) in (((cx0, cy0), (cx1, cy0)), ((cx1, cy0), (cx1, cy1)), ((cx1, cy1), (cx0, cy1)), ((cx0, cy1), (cx0, cy0))):
            g.beam((a[0], a[1], 1.5), (b[0], b[1], 1.5), 0.03, 3.0, "m_iron", fence, up=Z)
    tk.lane(g, -19.4, -15.4, 19.4, -1.0, rng, slot="m_paving_slab", col=(0.86, 0.84, 0.8), z=0.04, seed=seed + 1, puddles=1)
    for k in range(10):                        # the rain garden: low planting in a gravel swale (tree anchors too)
        x = 1.0 + k * 1.6
        c = rng.choice([srgb("#5A7A3A"), srgb("#6A8A3A"), srgb("#8A6AA0"), srgb("#D9B22E")])
        g.box((x - 0.6, -9.8, 0.04), (x + 0.6, -8.4, 0.04 + rng.uniform(0.3, 0.6)), "m_planting", jit(c, rng, 0.08), skip=("z0",))
    for i, (x, y) in enumerate(((3.0, -12.5), (9.0, -12.5), (15.0, -12.5), (-16.0, 15.0))):
        g.anchor(f"tree_{i}", (x, y, 0.0))
    tk.lane(g, -19.4, y1 + 0.6, 19.4, 15.4, rng, slot="m_paving_slab", col=(0.82, 0.82, 0.8), z=0.04, seed=seed + 2, puddles=0)
    return {"main": g, "plants": P, "age": 0.25}


def build_vertical_farm(seed=2041):
    """farm_2040_vertical_a, 3 x 3 tiles (24 x 24 m), at the edge of the station quarter (front -Y): a vertical farm of
    2041. A square glass tower of twelve growing floors, 46 m, its glass lit from inside by the magenta of the grow lights
    (by day too), a white concrete frame with timber fins on the sunny faces, a timber-clad base with the loading bay and
    a shop, a crown of solar panels and air handling. From above and from afar: a glowing pink-violet glass tower."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"
    P = []
    x0, x1, y0, y1 = -8.4, 8.4, -8.4, 8.4
    zb = 6.0                                   # the base
    nf = 12
    fh = 3.3
    zt = zb + nf * fh
    # the base: timber cladding, a shop front and a loading bay
    bsh = pt.Shell(x0 - 1.6, y0 - 1.6, x1 + 1.6, y1 + 1.6, -0.25, zb)
    shop = bsh.opening(0, 6.0, 8.0, 0.0, 3.6, reveal=0.2)
    bay = bsh.opening(1, 9.0, 4.6, 0.0, 4.8, reveal=0.2)
    bsh.build(g, (TIMB, (1.05, 1.02, 1.0)), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zb, top_dark=0.02), cell=2.0)
    g.push(shop)
    tk.curtain(g, 8.0, 3.6, rng, bay=1.6, floor=3.6, spandrel=0.2, mull=ALU_DARK, glass="glass_office", depth=4.0, blinds=0.0)
    g.pop()
    g.push(bay)
    with g.paint("garage", base=srgb("#2F4A3A"), slots=("m_paint",)):
        g.box((-2.3, 0.08, 0.0), (2.3, 0.14, 4.8), "m_paint", srgb("#2F4A3A"))
    g.pop()
    tk.flat_roof(g, x0 - 1.6, y0 - 1.6, x1 + 1.6, y1 + 1.6, zb, rng, parapet=0.4, wall=0.2, parapet_slot=CONC, parapet_col=(1.0, 1.0, 1.0), coping=CONC,
                 coping_col=(1.0, 1.0, 1.0), surface="m_sedum", col=(1.0, 1.0, 1.0), seed=seed + 1, puddles=0)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1995", 3, -2.0, y0 - 1.62, 4.0, 0.55, w=4.4)
    except Exception:  # noqa: BLE001
        pass
    g.anchor("door", (-2.0, y0 - 2.4, 0.0))
    # the tower: on each face a glass skin with the growing racks behind it, lit magenta; the slab edges in white concrete
    glow = (0.26, 0.035, 0.24)           # magenta grow light; the engine glows emit_ at 14 x tint, so this is a bright-lit room, not a lamp
    for k, (a, b, n) in enumerate((((x0, y0), (x1, y0), (0, -1)), ((x1, y0), (x1, y1), (1, 0)), ((x1, y1), (x0, y1), (0, 1)), ((x0, y1), (x0, y0), (-1, 0)))):
        a, b, n = np.array(a, float), np.array(b, float), np.array(n, float)
        for f in range(nf):
            za, zz = zb + f * fh, zb + (f + 1) * fh
            g.add([(*a, za + 0.4), (*b, za + 0.4), (*b, zz), (*a, zz)], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
            ai, bi = a - n * 0.6, b - n * 0.6
            g.add([(*ai, za + 0.4), (*bi, za + 0.4), (*bi, zz - 0.1), (*ai, zz - 0.1)], [(0, 1, 2, 3)], "emit_room", tuple(c * rng.uniform(0.8, 1.1) for c in glow))
            for j in range(3):                  # the racks: dark shelves across the glow
                zr = za + 0.4 + (zz - za - 0.5) * (j + 0.5) / 3
                g.add([(*(ai + n * 0.05), zr - 0.04), (*(bi + n * 0.05), zr - 0.04), (*(bi + n * 0.05), zr + 0.04), (*(ai + n * 0.05), zr + 0.04)], [(0, 1, 2, 3)],
                      "nosnow_interior", (0.05, 0.04, 0.05))
            g.beam((*(a + n * 0.12), za + 0.2), (*(b + n * 0.12), za + 0.2), 0.3, 0.4, CONC, (1.0, 1.0, 1.0), up=Z, ext=(0.3, 0.3))
        if k in (1, 2):                         # timber fins on the back faces (the camera side shows the glow)
            L = np.linalg.norm(b - a)
            t = (b - a) / L
            for s in np.arange(0.8, L, 2.2):
                p = a + t * s + n * 0.35
                g.box((p[0] - 0.08 - abs(n[0]) * 0.25, p[1] - 0.08 - abs(n[1]) * 0.25, zb), (p[0] + 0.08 + abs(n[0]) * 0.25, p[1] + 0.08 + abs(n[1]) * 0.25, zt),
                      "m_timber_new", jit((1.0, 1.0, 1.0), rng, 0.04))
    for (cx, cy) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
        g.box((cx - 0.35, cy - 0.35, zb), (cx + 0.35, cy + 0.35, zt + 0.6), CONC, (1.0, 1.0, 1.0), bevel=True)
    # the crown: a roof slab, air handlers, solar
    g.box((x0 - 0.4, y0 - 0.4, zt), (x1 + 0.4, y1 + 0.4, zt + 0.5), CONC, (1.0, 1.0, 1.0), bevel=True)
    for (ax, ay) in ((-4.0, 3.0), (0.5, 3.0), (5.0, 3.0)):
        g.box((ax - 1.6, ay - 1.6, zt + 0.5), (ax + 1.6, ay + 1.6, zt + 2.4), "m_zinc", (0.75, 0.76, 0.76), bevel=True)
        g.lathe([(1.1, 0.0), (1.1, 0.25)], 16, "m_zinc", (0.4, 0.4, 0.42), center=(ax, ay, zt + 2.4), cap_ends=False)
    _solar(g, x0 + 0.4, y0 + 0.4, x1 - 0.4, 0.6, zt + 0.5, rng, tilt=15.0)
    tk.lane(g, -11.4, -11.4, 11.4, y0 - 1.62, rng, slot="m_paving_slab", col=(0.92, 0.9, 0.86), z=0.04, seed=seed + 2, puddles=0)
    return {"main": g, "plants": P, "age": 0.15}


def build_data_hall(seed=2045):
    """data_2045_hall_a, 6 x 4 tiles (48 x 32 m), on the works side of town (front -Y): a data hall of 2045. A long low
    windowless box clad in pale ribbed panels with a slim band of dark glass at the office end, rows of dry coolers and
    their fans along the roof, half the roof planted, a substation compound behind a fence, a car park under solar canopies,
    the operator's discreet name. From above: rows of round fan grilles on a pale roof, a green half, solar canopies."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"
    P = []
    x0, x1, y0, y1, zh = -21.0, 21.0, -6.0, 12.0, 8.6
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zh)
    office = sh.opening(3, 9.0, 12.0, 1.0, 5.6, reveal=0.15)
    door = sh.opening(0, 4.0, 2.0, 0.0, 2.6, reveal=0.2)
    sh.build(g, lambda k, s, z: ("m_clad_alu", (1.08, 1.08, 1.06), vg.paint_alpha("panel_a", 0)) if z > 0.8 else (CONC, (1.0, 1.0, 1.0)), zsplit=[0.8],
             uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zh, top_dark=0.02), cell=3.0)
    for k, (a, b) in enumerate((((x0, y0), (x1, y0)), ((x1, y1), (x0, y1)))):   # vertical ribs on the long sides
        a, b = np.array(a, float), np.array(b, float)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        nn = np.array([t[1], -t[0]])
        for s in np.arange(0.6, L, 1.2):
            p = a + t * s + nn * 0.06
            g.box((p[0] - 0.05, p[1] - 0.05, 0.8), (p[0] + 0.05, p[1] + 0.05, zh), "m_clad_alu", (0.95, 0.95, 0.94))
    g.push(office)
    tk.curtain(g, 12.0, 5.6, rng, bay=1.5, floor=2.8, spandrel=0.6, mull=ALU_DARK, glass="glass_office", depth=3.0, blinds=0.3)
    g.pop()
    g.push(door)
    g.box((-1.0, 0.08, 0.0), (1.0, 0.14, 2.6), "m_paint", (0.3, 0.32, 0.32))
    g.pop()
    g.anchor("door", (x0 + 4.0, y0 - 1.0, 0.0))
    tk.flat_roof(g, x0, y0, x1, y1, zh, rng, parapet=0.6, wall=0.2, parapet_slot="m_clad_alu", parapet_col=(1.0, 1.0, 1.0), coping="m_alu", coping_col=ALU, seed=seed + 1,
                 surface="m_matte", col=(0.62, 0.62, 0.6), puddles=1)
    g.box((x0 + 0.3, 3.0, zh + 0.07), (x1 - 0.3, y1 - 0.3, zh + 0.14), "m_sedum", (1.0, 1.0, 1.0))
    for x in np.arange(x0 + 2.5, x1 - 2.0, 3.6):          # dry coolers: long boxes with a row of fans
        g.box((x - 1.2, y0 + 0.8, zh + 0.1), (x + 1.2, 2.2, zh + 2.0), "m_zinc", (0.82, 0.83, 0.84), bevel=True)
        for y in np.arange(y0 + 1.6, 2.0, 2.2):
            g.lathe([(0.85, 0.0), (0.85, 0.08), (0.0, 0.08)], 14, "m_zinc", (0.25, 0.26, 0.27), center=(x, y, zh + 2.0))
            g.lathe([(0.12, 0.0), (0.12, 0.15), (0.0, 0.15)], 8, "m_zinc", (0.6, 0.6, 0.62), center=(x, y, zh + 2.05))
    try:
        import civic_signs
        civic_signs.board(g, "civic_1995", 4, x0 + 9.0, y0 - 0.08, zh - 1.4, 0.5, w=4.0)
    except Exception:  # noqa: BLE001
        pass
    # the substation compound behind, fenced, and the car park under solar canopies in front
    for (cx, cy) in ((-14.0, 14.0), (-8.0, 14.0)):
        g.box((cx - 1.6, cy - 1.0, 0.0), (cx + 1.6, cy + 1.0, 2.6), "m_zinc", (0.55, 0.6, 0.58), bevel=True)
        for k in range(6):
            g.box((cx - 1.65, cy - 0.9 + k * 0.33, 0.4), (cx + 1.65, cy - 0.8 + k * 0.33, 2.2), "m_zinc", (0.45, 0.5, 0.48))
    for (a, b) in (((-18.0, 12.4), (-4.0, 12.4)), ((-4.0, 12.4), (-4.0, 15.3)), ((-18.0, 12.4), (-18.0, 15.3))):
        g.beam((a[0], a[1], 1.25), (b[0], b[1], 1.25), 0.03, 2.5, "m_zinc", (0.5, 0.52, 0.52), up=Z)
    tk.lane(g, -23.4, -15.4, 23.4, y0 - 0.02, rng, slot="m_paving_gravel", col=(0.4, 0.4, 0.41), z=0.04, seed=seed + 2, puddles=2, water=(0.34, 0.34, 0.36))
    for (cx0, cx1) in ((-20.0, -4.0), (4.0, 20.0)):
        for x in np.arange(cx0, cx1 + 0.01, 2.6):
            _line(g, (x, -14.6), (x, -9.8), (1.4, 1.4, 1.35))
        for x in (cx0 + 1.0, cx1 - 1.0):
            g.box((x - 0.1, -12.3, 0.0), (x + 0.1, -12.1, 2.6), "m_zinc", (0.6, 0.6, 0.6))
        _solar(g, cx0 - 0.5, -14.8, cx1 + 0.5, -9.6, 2.6, rng, tilt=8.0, rows=5)
        for x in np.arange(cx0 + 1.3, cx1, 2.6):     # charging posts, a green light on each
            g.box((x - 0.12, -9.6, 0.0), (x + 0.12, -9.36, 1.4), "m_paint", (0.85, 0.86, 0.84))
            g.box((x - 0.08, -9.62, 1.2), (x + 0.08, -9.6, 1.3), "emit_window", (0.2, 1.0, 0.4))
    tk.lane(g, -23.4, y1 + 0.02, 23.4, 15.4, rng, slot="m_paving_gravel", col=(0.6, 0.6, 0.58), z=0.04, seed=seed + 3, puddles=0)
    return {"main": g, "plants": P, "age": 0.15}


def build_library_2035(seed=2036):
    """library_2035_a, 3 x 3 tiles (24 x 24 m), on the square or a boulevard (front -Y): a public library of 2036. A
    two-storey block of glulam timber frames and glass, a great reading-room window over the square, a sawtooth roof of
    planted north lights (green from above), a white concrete plinth with steps that are also seats, timber fins against
    the low sun, a terrace with tables. From above: a green sawtooth roof, pale timber edges, a square of steps."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"
    P = []
    x0, x1, y0, y1, zh = -10.0, 10.0, -5.6, 10.0, 8.8
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zh)
    big = sh.opening(0, 10.0, 16.0, 1.2, 7.0, reveal=0.15)
    sides = [sh.opening(k, s, 3.0, zz, 2.6, reveal=0.2) for k in (1, 3) for s in (3.0, 8.0, 13.0) for zz in (1.0, 5.2)]
    sh.build(g, (TIMB, (1.08, 1.05, 1.0)), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zh, top_dark=0.02), cell=2.0)
    g.push(big)
    tk.curtain(g, 16.0, 7.0, rng, bay=2.0, floor=3.5, spandrel=0.3, mull=srgb("#B89A6A"), glass="glass_office", depth=8.0, blinds=0.15)
    g.pop()
    for f in sides:
        g.push(f)
        tk.ribbon(g, 3.0, 2.6, rng, bay=1.0, frame=srgb("#3A3A38"), slot="m_alu", depth=3.0, blinds=0.25)
        g.pop()
    for x in np.arange(x0 + 0.5, x1 - 0.4, 1.0):         # glulam fins over the big window
        g.box((x - 0.07, y0 - 0.9, 1.0), (x + 0.07, y0 + 0.02, zh + 0.4), "m_timber_new", jit((1.05, 1.0, 0.95), rng, 0.03))
    # the sawtooth roof: north lights in glass, the sloping backs planted
    nt = 5
    dy = (y1 - y0) / nt
    for i in range(nt):
        ya, yb = y0 + dy * i, y0 + dy * (i + 1)
        g.add([(x0 - 0.3, ya, zh), (x1 + 0.3, ya, zh), (x1 + 0.3, yb, zh + 2.0), (x0 - 0.3, yb, zh + 2.0)], [(0, 1, 2, 3)], "m_sedum", (1.0, 1.0, 1.0))
        g.add([(x1 + 0.3, yb, zh), (x0 - 0.3, yb, zh), (x0 - 0.3, yb, zh + 2.0), (x1 + 0.3, yb, zh + 2.0)], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
        g.add([(x0 - 0.3, yb - 0.4, zh), (x1 + 0.3, yb - 0.4, zh), (x1 + 0.3, yb - 0.4, zh + 1.6), (x0 - 0.3, yb - 0.4, zh + 1.6)], [(0, 1, 2, 3)], "emit_room",
              (0.5, 0.42, 0.32))
        for x in (x0 - 0.3, x1 + 0.3):
            tri = [(x, ya, zh), (x, yb, zh), (x, yb, zh + 2.0)]
            g.add(tri if x > 0 else tri[::-1], [(0, 1, 2)], "m_timber_new", (1.0, 1.0, 1.0))
    # the plinth and its seating steps down to the square, a terrace with tables
    for i in range(5):
        g.box((x0 - 0.6 + i * 0.0, -11.4 + i * 0.9, -0.1), (x1 + 0.6, y0 + 0.02, 0.2 + 0.2 * i), CONC, (1.0, 1.0, 1.0), bevel=True)
    for k in range(6):
        x = rng.uniform(-8.0, 8.0)
        with g.paint("accent", unit=1 + k, base=srgb("#2E6A6A"), slots=("m_alu",)):
            g.lathe([(0.4, 0.72), (0.4, 0.75), (0.0, 0.75)], 10, "m_alu", srgb("#2E6A6A"), center=(x, -6.6, 1.0))
        g.box((x - 0.02, -6.62, 1.0), (x + 0.02, -6.58, 1.72), "m_zinc", (0.6, 0.6, 0.6))
    g.anchor("door", (0.0, -11.6, 0.0))
    for i, (x, y) in enumerate(((-11.0, -9.0), (11.0, -9.0), (-11.0, 6.0), (11.0, 6.0))):
        g.anchor(f"tree_{i}", (x, y, 0.0))
    tk.lane(g, -11.4, y1 + 0.02, 11.4, 11.4, rng, slot="m_paving_slab", col=(0.92, 0.9, 0.86), z=0.04, seed=seed + 2, puddles=0)
    return {"main": g, "plants": P, "age": 0.15}
