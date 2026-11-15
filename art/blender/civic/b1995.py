"""Glass and Current (1990-2029): the retail park, the business park and the new school.

retail_1995_shed_a   the big-box retail shed on the ring road: a clad shed with a brand band, a glazed entrance pod, a car park
office_1998_park_a   the business-park office: brick base, blue glass bands, a curved metal roof, trees in the car park
school_2025_a        the new school: timber and coloured panels under a big solar monopitch, a glazed hall, a games area
"""
import math
import random

import numpy as np

import cv
from cv import Z, jit, srgb, mats, vg, pt, rf, tk, ik, DRESS

ik.slot("m_clad_profiled", "industry_cladding_profiled", tile=3.2, rough=(0.55, -0.05, 0.04), flat=srgb("#7E8677"), normal=0.9, mean="#8A8C88", sat=0.15)
ALU, ALU_DARK = tk.ALU, tk.ALU_DARK
WHITE_LINE = (1.45, 1.45, 1.4)


def _line(g, a, b, col=WHITE_LINE, w=0.1, z=0.06):
    a, b = np.array(a, float), np.array(b, float)
    t = (b - a) / np.linalg.norm(b - a)
    n = np.array([-t[1], t[0]]) * w / 2
    g.add([(*(a - n), z), (*(b - n), z), (*(b + n), z), (*(a + n), z)], [(0, 1, 2, 3)], "m_matte", col)


def _car_bays(g, x0, x1, y, depth, rng, facing=1, step=2.5):
    """A row of parking bays: white lines every step along x from x0 to x1, depth long toward +facing y."""
    for x in np.arange(x0, x1 + 0.01, step):
        _line(g, (x, y), (x, y + facing * depth))


def _lamp_column(g, x, y, rng, h=10.0):
    """A galvanised lighting column with a flat LED or SOX head (anchor light_*)."""
    g.box((x - 0.08, y - 0.08, -0.1), (x + 0.08, y + 0.08, h), "m_zinc", srgb("#8A8E90"))
    g.box((x - 0.12, y - 0.9, h - 0.15), (x + 0.12, y + 0.05, h + 0.05), "m_zinc", srgb("#8A8E90"))
    g.box((x - 0.1, y - 0.85, h - 0.17), (x + 0.1, y - 0.3, h - 0.15), "emit_window", (1, 1, 1))
    g.anchor(f"light_{len([k for k in g.anchors if k.startswith('light_')])}", (x, y - 0.6, h - 0.2))


def build_retail_shed(seed=1996):
    """retail_1995_shed_a, 10 x 8 tiles (80 x 64 m), on the ring road (front -Y): a big-box DIY and garden store of 1996,
    TRADEWELL. A steel shed of 60 x 34 m clad in grey profiled sheeting with a broad band in the brand's colour, a glazed
    entrance pod with a deep canopy and the name in big letters, a fenced garden centre at the side with a polytunnel
    roof, a car park of about 150 bays with planted islands (anchors for trees), trolley shelters, lighting columns and a
    pylon sign by the road. From above: a huge pale-grey roof with rooflights, a coloured band, a sea of parking lines."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1995"
    P = []
    sx0, sx1, sy0, sy1, sz = -30.0, 30.0, -4.0, 30.0, 9.2
    ssh = pt.Shell(sx0, sy0, sx1, sy1, -0.25, sz)
    pod = ssh.opening(0, 30.0, 12.0, 0.0, 6.0, reveal=0.2)
    loading = [ssh.opening(2, s, 4.4, 0.0, 5.0, reveal=0.15) for s in (12.0, 18.0)]
    brand = jit(rng.choice([srgb("#C4252A"), srgb("#1F2F5A"), srgb("#2C7A3E"), srgb("#F0C21E")]), rng, 0.03)

    def mat(k, s, z):
        if 6.2 < z < 8.4 and k in (0, 1, 3):
            return ("m_clad_profiled", (1.0, 1.0, 1.0), vg.paint_alpha("panel_a", 0))
        if z < 1.2:
            return ("m_stone_precast", (0.9, 0.9, 0.88))
        return ("m_clad_profiled", (1.05, 1.07, 1.08))
    ssh.build(g, mat, zsplit=[1.2, 6.2, 8.4], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=sz, top_dark=0.02), cell=4.0)
    # the band's colour: the brand's, carried by the panel_a code (each retailer its own); painted fascia boxes over it
    with g.paint("panel_a", base=brand, slots=("m_paint",)):
        for (a, b) in (((sx0, sy0), (sx1, sy0)), ((sx1, sy0), (sx1, sy1)), ((sx0, sy1), (sx0, sy0))):
            a3, b3 = np.array([a[0], a[1], 7.3]), np.array([b[0], b[1], 7.3])
            t = (b3 - a3) / np.linalg.norm(b3 - a3)
            n = np.array([t[1], -t[0], 0.0])
            g.beam(a3 + n * 0.06, b3 + n * 0.06, 0.04, 2.2, "m_paint", brand, up=Z)
    zr = cv.hipped_roof(g, sx0, sx1, sy0, sy1, sz, 5.0, rng, slot="m_clad_profiled", col=(0.95, 0.97, 0.98), oh=0.3, hips=(False, False), gauge=4.0)
    for x in np.arange(sx0 + 4.0, sx1 - 3.9, 6.0):       # rooflight strips
        for sgn in (-1, 1):
            ym = (sy0 + sy1) / 2
            g.add([(x - 0.8, ym + sgn * 2.0, zr - 0.12), (x + 0.8, ym + sgn * 2.0, zr - 0.12), (x + 0.8, ym + sgn * 15.0, sz + 0.2), (x - 0.8, ym + sgn * 15.0, sz + 0.2)],
                  [(0, 1, 2, 3) if sgn < 0 else (3, 2, 1, 0)], "m_matte", (0.88, 0.9, 0.9))
    for xe in (sx0, sx1):
        ym = (sy0 + sy1) / 2
        tri = [(xe, sy0, sz), (xe, sy1, sz), (xe, ym, zr)]
        g.add(tri if xe > 0 else tri[::-1], [(0, 1, 2)], "m_clad_profiled", (1.05, 1.07, 1.08))
    # the entrance pod: a glass box with a deep flat canopy and the name over it
    g.push(pod)
    tk.curtain(g, 12.0, 6.0, rng, bay=1.5, floor=6.0, spandrel=0.2, mull=ALU, glass="glass_office", depth=6.0, blinds=0.0)
    g.pop()
    g.box((-8.0, sy0 - 5.0, 6.0), (8.0, sy0 + 0.02, 6.6), "m_alu", ALU, bevel=True)
    with g.paint("panel_a", base=brand, slots=("m_paint",)):
        g.box((-8.05, sy0 - 5.05, 6.6), (8.05, sy0 - 4.9, 8.2), "m_paint", brand)
    for x in (-7.6, 7.6):
        g.box((x - 0.15, sy0 - 4.8, 0.0), (x + 0.15, sy0 - 4.5, 6.0), "m_alu", ALU)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1995", 2, 0.0, sy0 - 5.07, 6.75, 1.3, w=10.0)
    except Exception:  # noqa: BLE001
        pass
    g.anchor("door", (0.0, sy0 - 5.5, 0.0))
    # the garden centre at -X: a fenced yard with a polytunnel roof over half, pallets of plants in colour
    gx0, gx1, gy0, gy1 = -38.5, sx0, 2.0, 22.0
    for (a, b) in (((gx0, gy0), (gx1, gy0)), ((gx0, gy0), (gx0, gy1)), ((gx0, gy1), (gx1, gy1))):
        g.beam((a[0], a[1], 1.2), (b[0], b[1], 1.2), 0.04, 2.4, "m_zinc", srgb("#2E4A3A"), up=Z)
    for x in np.arange(gx0 + 1.0, gx1 - 0.5, 1.4):
        for y in np.arange(gy0 + 1.0, gy1 - 0.5, 1.6):
            c = rng.choice([srgb("#3E6A2E"), srgb("#4E7A3A"), srgb("#B8342A"), srgb("#D9A82A"), srgb("#E6E2D6"), srgb("#7A3A8A"), srgb("#2E5A2A")])
            g.box((x - 0.55, y - 0.6, 0.05), (x + 0.55, y + 0.6, 0.05 + rng.uniform(0.25, 0.6)), "foliage_hedge", jit(c, rng, 0.08), skip=("z0",))
    tk.lane(g, gx0, gy0, gx1, gy1, rng, slot="m_paving_slab", col=(0.82, 0.82, 0.8), z=0.04, seed=seed + 1, puddles=1)
    # the car park: tarmac, rows of bays, planted islands (tree anchors), trolley shelters, lighting columns
    tk.lane(g, -39.4, -31.4, 39.4, sy0 - 0.02, rng, slot="m_paving_gravel", col=(0.38, 0.38, 0.39), z=0.04, seed=seed + 2, puddles=4, water=(0.32, 0.32, 0.34))
    trees = []
    for row_y in (-29.5, -19.0, -16.4, -6.0):
        facing = 1 if row_y in (-29.5, -16.4) else -1
        for (xa, xb) in ((-38.0, -12.0), (12.0, 38.0)):
            _car_bays(g, xa, xb, row_y, 4.8, rng, facing=facing)
            _line(g, (xa, row_y), (xb, row_y))
    for row_y in (-24.2, -11.2):
        for (xa, xb) in ((-38.0, -12.0), (12.0, 38.0)):
            g.box((xa, row_y - 0.6, 0.0), (xb, row_y + 0.6, 0.18), "m_stone_precast", (0.85, 0.85, 0.83))
            g.box((xa + 0.15, row_y - 0.45, 0.18), (xb - 0.15, row_y + 0.45, 0.22), "m_lawn", (0.9, 0.95, 0.85))
            for x in np.arange(xa + 3.0, xb, 7.0):
                trees.append((x, row_y))
    for i, (x, y) in enumerate(trees):
        g.anchor(f"tree_{i}", (x, y, 0.2))
    for x in (-24.0, 24.0, -6.0, 6.0):
        _lamp_column(g, x, -24.2 if abs(x) > 10 else -12.0, rng)
    for x in (-10.5, 10.5):                      # trolley shelters
        g.box((x - 2.5, -9.4, 2.3), (x + 2.5, -7.4, 2.4), "m_alu", ALU)
        for xx in (x - 2.4, x + 2.4):
            g.box((xx - 0.05, -8.45, 0.0), (xx + 0.05, -8.35, 2.3), "m_alu", ALU)
        for k in range(8):
            g.box((x - 2.2 + k * 0.55, -9.2, 0.25), (x - 1.85 + k * 0.55, -7.6, 1.0), "m_zinc", (0.75, 0.75, 0.75))
    # the pylon sign by the road (RETAIL PARK with three stores)
    g.box((30.8, -30.6, -0.1), (33.6, -29.8, 9.0), "m_alu", srgb("#2A2C2E"), bevel=True)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1995", 1, 32.2, -30.62, 1.4, 7.4, w=2.6)
    except Exception:  # noqa: BLE001
        with g.paint("panel_a", base=brand, slots=("m_paint",)):
            g.box((30.9, -30.65, 6.0), (33.5, -30.6, 8.8), "m_paint", brand)
    # the service yard behind: concrete, a lorry's place
    tk.lane(g, -30.0, sy1 + 0.02, 30.0, 31.4, rng, slot="m_paving_slab", col=(0.76, 0.76, 0.74), z=0.04, seed=seed + 3, puddles=1)
    for f in loading:
        g.push(f)
        g.box((-2.2, 0.08, 0.0), (2.2, 0.14, 5.0), "m_paint", (0.55, 0.57, 0.6))
        g.pop()
    return {"main": g, "plants": P, "age": 0.35}


def build_office_park(seed=1998):
    """office_1998_park_a, 4 x 3 tiles (32 x 24 m), on a business park (front -Y): a three-storey office building of 1998.
    A red brick ground floor, two floors of blue-green glass in horizontal bands with white spandrels, a glazed full-height
    atrium at the entrance, a shallow curved metal roof oversailing on slim brackets, plant behind a screen, a car park
    round it with trees' places and a low sign with the tenants' names. From above: a curved silver roof, blue glass edges,
    parking lines."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1995"
    P = []
    x0, x1, y0, y1 = -11.0, 11.0, -3.6, 7.6
    zg, z1, z2 = 4.0, 7.6, 11.2
    sh = pt.Shell(x0, y0, x1, y1, -0.25, z2)
    L0, L1 = x1 - x0, y1 - y0
    ground = [sh.opening(k, s, 2.2, 0.8, 2.4, reveal=0.25) for k in (0, 2) for s in np.arange(2.0, L0 - 1.0, 3.2) if not (k == 0 and abs(s - L0 / 2) < 3.5)]
    bands = [sh.opening(k, (L0 if k in (0, 2) else L1) / 2, (L0 if k in (0, 2) else L1) - 1.0, zz, 2.6, reveal=0.15) for k in range(4) for zz in (zg + 0.6, z1 + 0.6)]
    atrium = sh.opening(0, L0 / 2, 5.6, 0.0, z2 - 0.4, reveal=0.15)

    def mat(k, s, z):
        if z < zg:
            return ("m_brick_red_stock", (1.0, 0.95, 0.92))
        return ("m_plaster_white", (1.0, 1.0, 1.0), vg.paint_alpha("accent", 0))
    sh.build(g, mat, zsplit=[zg, z1], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=z2, top_dark=0.02), cell=2.0)
    for f in ground:
        g.push(f)
        tk.ribbon(g, 2.2, 2.4, rng, bay=1.1, frame=ALU_DARK, slot="m_alu", glass="glass_office", depth=3.0, blinds=0.3)
        g.pop()
    for i, f in enumerate(bands):
        k = i // 2
        w = (L0 if k in (0, 2) else L1) - 1.0
        g.push(f)
        tk.ribbon(g, w, 2.6, rng, bay=1.5, frame=ALU_DARK, slot="m_alu", glass="glass_office", depth=4.0, sill=False, blinds=0.35, open_some=0.0)
        g.pop()
    g.push(atrium)
    tk.curtain(g, 5.6, z2 - 0.4, rng, bay=1.4, floor=3.6, spandrel=0.3, mull=ALU, glass="glass_office", depth=5.0, blinds=0.0)
    g.pop()
    # the curved roof: a shallow barrel of standing-seam metal on brackets, oversailing all round
    R = 18.0
    ym = (y0 + y1) / 2
    prof = []
    for i in range(13):
        y = y0 - 1.2 + (L1 + 2.4) * i / 12
        z = z2 + 0.6 + (math.sqrt(R * R - (y - ym) ** 2) - math.sqrt(R * R - ((L1 + 2.4) / 2) ** 2))
        prof.append((y, z))
    for (ya, za), (yb, zb) in zip(prof[:-1], prof[1:]):
        quad = [(x0 - 1.2, ya, za), (x1 + 1.2, ya, za), (x1 + 1.2, yb, zb), (x0 - 1.2, yb, zb)]
        g.add(quad, [(3, 2, 1, 0)], "m_zinc", (0.82, 0.84, 0.86))
        g.add(quad, [(0, 1, 2, 3)], "nosnow_under", (0.7, 0.7, 0.68))
    for x in np.arange(x0 - 1.0, x1 + 1.01, 0.6):
        g.tube([(x, y, z + 0.02) for y, z in prof], 0.015, "m_zinc", (0.75, 0.77, 0.8), segs=3)
    g.box((x0, y0, z2 - 0.05), (x1, y1, z2 + 0.6), "m_plaster_white", (1.0, 1.0, 1.0))
    for x in np.arange(x0 + 1.0, x1, 4.0):
        for y in (y0 - 0.6, y1 + 0.6):
            g.beam((x, y0 if y < 0 else y1, z2 - 0.6), (x, y, z2 + 0.6), 0.08, 0.08, "m_alu", ALU)
    g.anchor("door", (0.0, y0 - 1.0, 0.0))
    # the car park round it, trees' places, a low monolith sign
    tk.lane(g, -15.4, -11.4, 15.4, y0 - 0.02, rng, slot="m_paving_gravel", col=(0.38, 0.38, 0.39), z=0.04, seed=seed + 2, puddles=2, water=(0.32, 0.32, 0.34))
    tk.lane(g, x1 + 0.02, y0 - 0.02, 15.4, 11.4, rng, slot="m_paving_gravel", col=(0.38, 0.38, 0.39), z=0.04, seed=seed + 3, puddles=1, water=(0.32, 0.32, 0.34))
    tk.lane(g, -15.4, y0 - 0.02, x0 - 0.02, 11.4, rng, slot="m_paving_gravel", col=(0.38, 0.38, 0.39), z=0.04, seed=seed + 4, puddles=1, water=(0.32, 0.32, 0.34))
    _car_bays(g, -14.5, -3.5, -11.2, 4.8, rng, facing=1)
    _car_bays(g, 3.5, 14.5, -11.2, 4.8, rng, facing=1)
    _line(g, (-14.5, -6.4), (-3.5, -6.4))
    _line(g, (3.5, -6.4), (14.5, -6.4))
    for i, (x, y) in enumerate(((-13.6, -2.0), (13.6, -2.0), (-13.6, 6.0), (13.6, 6.0), (0.0, 10.0))):
        g.box((x - 1.0, y - 1.0, 0.0), (x + 1.0, y + 1.0, 0.16), "m_stone_precast", (0.85, 0.85, 0.83))
        g.box((x - 0.85, y - 0.85, 0.16), (x + 0.85, y + 0.85, 0.2), "m_lawn", (0.9, 0.95, 0.85))
        g.anchor(f"tree_{i}", (x, y, 0.2))
    g.box((-2.0, -11.0, -0.1), (2.0, -10.6, 1.4), "m_glazed_granite", (1.0, 1.0, 1.0), bevel=True)
    return {"main": g, "plants": P, "age": 0.3}
