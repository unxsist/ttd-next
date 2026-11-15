"""Concrete and Sodium (1950-1989): shop_1965_precinct_a, the block of the replanned centre's shopping precinct.

4 x 2 tiles (32 x 16 m), front (-Y) to the precinct. The end walls at x = +/-16 are on the tile edges so blocks chain
into a precinct row (the footprint margin broken there on purpose, as for terraces). From the game camera: a long flat
grey roof (gravel, ponding, a plant room, a lift motor room, an aerial) over two storeys of exposed-aggregate panels,
a continuous office window upstairs, the cantilevered concrete canopy along the front with its fascia in panels of
orange, white, brown and mustard, six shop units under it (one empty, its glass whitewashed), grey slab paving with a
planter, a bench and a bin.
"""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf

PC = "m_stone_precast"
FASCIA = [srgb("#C2602E"), srgb("#D8D4C8"), srgb("#6B4A35"), srgb("#C99A3A"), srgb("#D8D4C8"), srgb("#3E6A6A")]


def build_precinct(seed=1965):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"      # paint schemes per instance: each shop's fascia and infill panels its own (docs/art/town-colour.md)
    x0, x1, y0, y1 = -16.0, 16.0, -4.4, 6.6
    zg, zu = 3.7, 7.1                       # shop storey top, roof
    sh = pt.Shell(x0, y0, x1, y1, -0.2, zu)
    nshop = 6
    W = x1 - x0
    sw = W / nshop
    fronts = [sh.opening(0, (i + 0.5) * sw, sw - 0.5, 0.0, zg - 0.45, reveal=0.25) for i in range(nshop)]
    up = sh.opening(0, W / 2, W - 1.6, zg + 0.55, 2.0, reveal=0.2)       # the upper band: coloured panels under the glass
    back_d = [sh.opening(2, (i + 0.5) * sw, 1.6, 0.0, 2.4, reveal=0.2) for i in range(nshop)]
    back_w = [sh.opening(2, (i + 0.5) * sw + 1.6, 1.2, zg + 1.0, 1.2, reveal=0.2) for i in range(nshop)]

    def mat(k, s, z):
        if k == 2 and z < zg:
            return ("m_brick_buff", (0.86, 0.84, 0.8))
        if k in (1, 3):
            return (PC, (0.84, 0.84, 0.83))
        return (PC, (0.92, 0.92, 0.9))
    sh.build(g, mat, zsplit=[0.4, zg - 0.45, zg, zg + 0.9, zg + 2.5], uvoff=(rng.uniform(0, 2), 0),
             shade=lambda v: (0.82 + 0.18 * min(max(v[2] / 1.4, 0), 1)), cell=2.0)
    # panel joints on the upper floor: proud vertical strips every panel
    for i in range(1, 16):
        s = i * W / 16
        g.push(sh.frame(0, s, zg + 0.05))
        g.box((-0.03, -0.02, 0.0), (0.03, 0.0, zu - zg + 0.35), "m_matte", srgb("#3C3B38"))
        g.pop()
    empty = 2
    for i, f in enumerate(fronts):
        g.push(f)
        g.unit = 1 + i % 7
        tk.shopfront(g, sw - 0.5, zg - 0.45, rng, era="1965", door="left" if i % 2 else "right", fascia=0.01)
        g.unit = 0
        if i == empty:
            # an empty unit: the glass whitewashed in swirls, a letting board with no words
            g.quad((-(sw - 0.5) / 2 + 0.05, 0.075, 0.4), ((sw - 0.5) / 2 - 0.05, 0.075, 0.4), ((sw - 0.5) / 2 - 0.05, 0.075, zg - 0.55), (-(sw - 0.5) / 2 + 0.05, 0.075, zg - 0.55),
                   "m_matte", (0.72, 0.72, 0.7))
            g.box((-0.6, 0.02, 1.6), (0.6, 0.06, 2.3), "m_paint", srgb("#E8E4D8"))
            g.box((-0.6, 0.015, 2.0), (0.6, 0.02, 2.3), "m_paint", srgb("#C44A2A"))
        g.pop()
    g.push(up)
    tk.ribbon(g, W - 1.6, 2.0, rng, bay=1.5, frame=tk.ALU, glass="glass_window", depth=3.0, sill=True, sill_slot=PC, blinds=0.45, open_some=0.1)
    # enamelled infill panels in the lower part of every bay, in runs of each shop's colour (the precinct's stripe of colour
    # in the concept), faded and streaked by the weathering
    nb = max(1, int(round((W - 1.6) / 1.5)))
    bw = (W - 1.6) / nb
    PANEL = [srgb("#C2602E"), srgb("#C99A3A"), srgb("#3E6A6A"), srgb("#C2602E"), srgb("#D8C9A0"), srgb("#B8502A")]
    for i in range(nb):
        xa = -(W - 1.6) / 2 + i * bw + 0.03
        shop = min(int((xa + (W - 1.6) / 2) / (W - 1.6) * nshop), nshop - 1)
        with g.paint("panel_a", unit=1 + shop % 7, base=PANEL[shop]):
            g.box((xa, 0.075, 0.03), (xa + bw - 0.06, 0.098, 0.72), "m_paint", jit(PANEL[shop], rng, 0.04))
    g.pop()
    for f in back_d:
        g.push(f)
        g.box((-0.8, 0.05, 0.0), (0.8, 0.1, 2.4), "m_paint", jit(srgb("#4A5A60"), rng, 0.08))
        for zz in np.arange(0.1, 2.4, 0.12):
            g.box((-0.8, 0.04, zz), (0.8, 0.05, zz + 0.02), "m_paint", jit(srgb("#3A4A50"), rng, 0.05))
        g.pop()
    for f in back_w:
        g.push(f)
        tk.ribbon(g, 1.2, 1.2, rng, bay=0.6, frame=tk.ALU, depth=2.0, sill=True, sill_slot=PC)
        g.pop()
    # the canopy: a slab cantilevered from the front, its upstand fascia in coloured panels, a soffit with fittings
    yc = -7.35
    cz0, cz1 = zg - 0.42, zg
    g.box((x0 + 0.02, yc, cz0), (x1 - 0.02, y0 + 0.02, cz0 + 0.22), "m_stone_concrete", (0.86, 0.86, 0.84), bevel=True)
    g.box((x0 + 0.02, yc + 0.6, cz0 - 0.002), (x1 - 0.02, y0, cz0 + 0.001), "nosnow_under", (0.5, 0.5, 0.49))
    for i in range(nshop * 2):
        xa, xb = x0 + W * i / (nshop * 2) + 0.012, x0 + W * (i + 1) / (nshop * 2) - 0.012
        c = jit(FASCIA[(i // 2 + (i % 2) * 3) % len(FASCIA)] if i % 2 == 0 else FASCIA[(i // 2) % len(FASCIA)], rng, 0.05)
        with g.paint("fascia", unit=1 + (i // 2) % 7, base=c, slots=("m_paint",)):      # each shop's panels its own colour, per instance
            g.box((xa, yc - 0.12, cz0 - 0.08), (xb, yc + 0.02, cz1 + 0.5), "m_paint", c, bevel=True)
    # each shop's lit plastic box sign across its two panels (2d's 1965 fascias; the empty unit has none)
    import town_signs
    k0 = rng.randrange(1000)
    for i in range(nshop):
        if i == empty:
            continue
        cx = x0 + (i + 0.5) * sw
        hb = min(0.62, (sw - 0.5) / 8.0)
        town_signs.board(g, "signs_1965", "fascia", k0 + i, cx, yc - 0.125, (cz0 + cz1 + 0.42) / 2 - hb / 2, hb, w=hb * 8.0)
    g.box((x0 + 0.02, yc - 0.14, cz1 + 0.5), (x1 - 0.02, yc + 0.3, cz1 + 0.6), "m_alu", tk.ALU)
    g.box((x0 + 0.02, yc - 0.13, cz0 - 0.12), (x1 - 0.02, yc + 0.2, cz0 - 0.06), "m_alu", tk.ALU)
    for i in range(16):
        x = x0 + 1.0 + i * (W - 2.0) / 15
        g.box((x - 0.5, yc + 1.3, cz0 - 0.07), (x + 0.5, yc + 1.45, cz0 - 0.002), "emit_window", (0.85, 0.9, 1.0))
    # the roof: gravel and puddles inside a precast upstand, the plant room, the lift motor room, an aerial, rooflights
    tk.flat_roof(g, x0, y0, x1, y1, zu, rng, parapet=0.5, wall=0.25, parapet_slot=PC, parapet_col=(0.84, 0.84, 0.82), coping="m_alu", coping_col=tk.ALU,
                 surface="m_paving_gravel", col=(0.5, 0.5, 0.49), puddles=4, seed=seed + 1, edges=(0, 2), ext=False)
    tk.plant_room(g, -9.5, 0.2, -4.5, 4.4, zu, 2.4, rng, slot=PC)
    tk.plant_room(g, 7.0, 2.0, 9.6, 5.2, zu, 3.0, rng, slot=PC, louvres=False)
    tk.aerial(g, 8.2, 3.4, zu + 3.1, rng)
    for (rx, ry) in ((-13.0, 1.0), (-1.0, 1.4), (3.5, 1.0), (12.5, 2.0)):
        g.box((rx - 0.8, ry - 0.8, zu - 0.05), (rx + 0.8, ry + 0.8, zu + 0.35), PC, (0.8, 0.8, 0.78))
        g.box((rx - 0.7, ry - 0.7, zu + 0.35), (rx + 0.7, ry + 0.7, zu + 0.45), "glass_window", (1, 1, 1))
    ik.pipe(g, [(-14.5, 5.0, zu - 0.2), (-14.5, 5.0, zu + 1.4), (-14.2, 5.0, zu + 1.6)], 0.08, srgb("#5A5C5C"))
    # the precinct in front: slabs, a puddle by the drain, a planter with shrubs, a bench, a litter bin
    pad = tk.lane(g, -15.95, -7.45, 15.95, y0 + 0.1, rng, slot="m_paving_slab", col=(0.88, 0.88, 0.86), z=0.1, seed=seed + 2, puddles=2)
    tk.lane(g, -15.95, y1 - 0.1, 15.95, 7.45, rng, slot="m_paving_slab", col=(0.7, 0.7, 0.68), z=0.08, seed=seed + 3, puddles=1)
    P = []
    pr = random.Random(seed + 9)
    for (px, w) in ((-7.0, 2.4), (9.0, 2.0)):
        z = pad.height(px, -6.6)
        g.box((px - w / 2, -7.1, z - 0.1), (px + w / 2, -6.1, z + 0.55), PC, (0.85, 0.85, 0.83), bevel=True)
        g.box((px - w / 2 + 0.08, -7.02, z + 0.45), (px + w / 2 - 0.08, -6.18, z + 0.5), "m_paving_mud", (0.42, 0.36, 0.3))
        for k in range(int(w / 0.55)):
            ik.plant(P, "grass_tuft_b" if k % 2 else "flowers_patch_b", (px - w / 2 + 0.35 + k * 0.55, -6.6 + pr.uniform(-0.15, 0.15), z + 0.48), pr, 0.32)
    bx = -1.5
    z = pad.height(bx, -6.8)
    for sx in (-0.7, 0.7):
        g.box((bx + sx - 0.1, -7.0, z - 0.05), (bx + sx + 0.1, -6.6, z + 0.42), PC, (0.8, 0.8, 0.78))
    for k in range(4):
        g.box((bx - 0.95, -7.05 + k * 0.11, z + 0.42), (bx + 0.95, -6.97 + k * 0.11, z + 0.46), "m_timber_bare", jit((0.8, 0.74, 0.66), rng, 0.08))
    g.lathe([(0.0, 0.0), (0.22, 0.0), (0.24, 0.85), (0.0, 0.85)], 10, "m_zinc", srgb("#4A4E50"), center=(3.2, -6.9, pad.height(3.2, -6.9) - 0.02))
    for k in range(14):
        x, y = rng.uniform(-15, 15), rng.uniform(-7.3, -4.6)
        g.quad((x, y, 0.13), (x + 0.1, y + 0.03, 0.13), (x + 0.08, y + 0.1, 0.13), (x - 0.02, y + 0.07, 0.13), "m_matte", jit((0.8, 0.78, 0.72), rng, 0.1))
    # bins and pallets in the service yard behind
    for (bx2, by2) in ((-12.0, 7.1), (-11.2, 7.1), (5.0, 7.15)):
        g.box((bx2 - 0.35, by2 - 0.3, 0.05), (bx2 + 0.35, by2 + 0.3, 1.25), "m_zinc", jit(srgb("#5A6A5A"), rng, 0.1), bevel=True)
    for i in range(nshop):
        g.anchor(f"door_{i}", (x0 + (i + 0.5) * sw, yc + 0.4, 0.0))
    g.anchor("door", (x0 + 0.5 * sw, yc + 0.4, 0.0))
    return {"main": g, "parts": [], "plants": P, "age": 0.55}


def helix(cx, cy, r, z0, rise, turns, a0=0.0, n_per_turn=28):
    pts = []
    n = int(turns * n_per_turn)
    for i in range(n + 1):
        t = i / n_per_turn
        a = math.radians(a0) + 2 * math.pi * t
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a), z0 + rise * t))
    return pts


def build_carpark(seed=1968):
    """carpark_1968_a: a multi-storey car park on 6 x 4 tiles: four open decks and a roof deck behind continuous precast
    spandrels (the stripes of the 1960s town), columns behind them, a helical ramp drum with its spiral parapet at the
    south-east, a stair and lift tower with a glazed slot at the north-east, a barrier and a pay kiosk at the entrance.
    Bay lines, oil stains and fluorescent fittings on the decks; the engine parks the cars."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    x0, x1, y0, y1 = -23.15, 8.8, -15.15, 15.1
    levels = [0.0, 3.0, 6.0, 9.0, 12.0]
    deck = "m_stone_concrete"
    # decks, the edge spandrels, the columns
    for i, z in enumerate(levels):
        if i > 0:
            g.box((x0 + 0.2, y0 + 0.2, z - 0.35), (x1 - 0.2, y1 - 0.2, z), deck, (0.8, 0.8, 0.78), uvoff=(rng.uniform(0, 2), 0))
            g.box((x0 + 0.25, y0 + 0.25, z - 0.36), (x1 - 0.25, y1 - 0.25, z - 0.35), "nosnow_under", (0.55, 0.55, 0.54))
        else:
            g.box((x0 + 0.2, y0 + 0.2, -0.1), (x1 - 0.2, y1 - 0.2, 0.08), deck, (0.62, 0.62, 0.6))
        zt = z + (0.0 if i else 0.08)
        # bay lines: white stripes either side of the aisle, oil stains in the bays
        for side in (-1, 1):
            yb = side * 9.0
            for k in range(int((x1 - x0 - 2) / 2.4)):
                x = x0 + 1.2 + k * 2.4
                g.box((x - 0.04, yb - 2.5, zt + 0.002), (x + 0.04, yb + 2.5, zt + 0.006), "m_paint", (0.82, 0.8, 0.74))
                if rng.random() < 0.45:
                    rx, ry, rr = x + 1.2 + rng.uniform(-0.3, 0.3), yb + rng.uniform(-0.8, 0.8), rng.uniform(0.25, 0.55)
                    g.add([(rx + rr * math.cos(a), ry + rr * 0.7 * math.sin(a), zt + 0.004) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)], [tuple(range(8))], "m_matte",
                          (0.18, 0.18, 0.17))
        if i < len(levels) - 1:
            for k in range(6):
                x = x0 + 2.0 + k * (x1 - x0 - 4.0) / 5
                g.box((x - 0.6, -0.08, levels[i + 1] - 0.42), (x + 0.6, 0.08, levels[i + 1] - 0.37), "emit_window", (0.85, 0.95, 1.0))
        # the spandrel: a precast band right round the deck's edge, open above it
        zs0, zs1 = (z - 0.45, z + 1.05) if i else (0.0, 0.0)
        if i:
            for (a, b) in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
                a, b = np.array(a), np.array(b)
                L = np.linalg.norm(b - a)
                t = (b - a) / L
                n = np.array([t[1], -t[0]])
                np_ = int(L / 3.0)
                for k in range(np_):
                    pa = a + t * (L * k / np_ + 0.008)
                    pb = a + t * (L * (k + 1) / np_ - 0.008)
                    c = jit((0.9, 0.9, 0.88), rng, 0.05)
                    lo = np.minimum(pa, pb) - np.abs(n) * 0.0 + np.minimum(n, 0) * 0.22
                    hi = np.maximum(pa, pb) + np.maximum(n, 0) * 0.22
                    g.box((lo[0], lo[1], zs0), (hi[0], hi[1], zs1), "m_stone_precast", c, uvoff=(rng.uniform(0, 2), 0))
    # columns on an 8 m grid, set back from the edge
    for x in np.linspace(x0 + 1.2, x1 - 1.2, 5):
        for y in (y0 + 1.2, -3.2, 3.2, y1 - 1.2):
            g.box((x - 0.3, y - 0.3, -0.1), (x + 0.3, y + 0.3, levels[-1] - 0.36), deck, (0.78, 0.78, 0.76))     # stops under the top slab
    # a roof-deck lamp or two, the ramp drum, the stair tower
    for (lx, ly) in ((-14.0, 0.0), (0.0, 0.0)):
        g.beam((lx, ly, 12.0), (lx, ly, 18.0), 0.12, 0.12, "m_zinc", srgb("#7A7E80"), up=(1, 0, 0), taper=0.6)
        g.box((lx - 0.3, ly - 0.15, 17.9), (lx + 0.3, ly + 0.15, 18.1), "m_zinc", srgb("#7A7E80"))
    cx, cy, R = 15.9, -8.2, 6.6
    rise = 6.0
    g.lathe([(0.0, -0.1), (1.0, -0.1), (1.0, 13.2), (0.0, 13.2)], 14, deck, (0.76, 0.76, 0.74), center=(cx, cy, 0.0))
    rc = (1.0 + R) / 2
    hw = (R - 1.0) / 2
    g.sweep([(-hw, -0.32), (hw, -0.32), (hw, 0.0), (-hw, 0.0)], helix(cx, cy, rc, 0.15, rise, 2.0, a0=180.0), deck, (0.78, 0.78, 0.76), up=(0, 0, 1))
    g.sweep([(-0.12, -0.4), (0.12, -0.4), (0.12, 1.05), (-0.12, 1.05)], helix(cx, cy, R - 0.1, 0.15, rise, 2.0, a0=180.0), "m_stone_precast", (0.9, 0.9, 0.88), up=(0, 0, 1))
    g.sweep([(-0.08, -0.2), (0.08, -0.2), (0.08, 0.95), (-0.08, 0.95)], helix(cx, cy, 1.1, 0.15, rise, 2.0, a0=180.0), "m_stone_precast", (0.86, 0.86, 0.84), up=(0, 0, 1))
    for k in range(10):
        ad = 36 * k + 18
        a = math.radians(ad)
        ztop = 0.15 + rise * (1.0 + ((ad - 180.0) % 360.0) / 360.0) + 0.95   # up to the parapet of the last turn above it
        g.box((cx + (R - 0.45) * math.cos(a) - 0.18, cy + (R - 0.45) * math.sin(a) - 0.18, -0.1), (cx + (R - 0.45) * math.cos(a) + 0.18, cy + (R - 0.45) * math.sin(a) + 0.18, ztop),
              deck, (0.76, 0.76, 0.74))
    tx0, tx1, ty0, ty1 = 9.2, 14.4, 9.6, 15.3
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.2, 15.6)
    slot = tsh.opening(0, 2.6, 1.2, 0.6, 13.6, reveal=0.25)
    tsh.build(g, ("m_stone_precast", (0.88, 0.88, 0.86)), uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.84 + 0.16 * min(max(v[2] / 1.4, 0), 1), cell=2.5)
    g.push(slot)
    tk.ribbon(g, 1.2, 13.6, rng, bay=0.6, frame=tk.ALU, glass="glass_window", depth=1.5, sill=False, blinds=0.0, tone=0.05)
    g.pop()
    tk.flat_roof(g, tx0, ty0, tx1, ty1, 15.6, rng, parapet=0.35, wall=0.22, parapet_slot="m_stone_precast", parapet_col=(0.86, 0.86, 0.84), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.5, 0.5, 0.49), puddles=0, seed=seed + 1)
    g.box((x1 - 0.1, ty0 + 0.6, 12.0), (tx0 + 0.1, ty1 - 0.6, 12.4), deck, (0.8, 0.8, 0.78))
    # the entrance: a barrier, a pay kiosk, a blue sign panel with no letters
    ex, ey = -3.0, y0 + 2.6          # the barrier and the kiosk stand just inside, under the first deck
    pad = tk.lane(g, -23.45, -15.45, 23.45, y0 + 0.25, rng, slot="m_paving_slab", col=(0.76, 0.76, 0.74), z=0.1, seed=seed + 2, puddles=2)
    g.box((ex + 3.0, ey - 1.6, 0.0), (ex + 4.6, ey - 0.4, 2.4), "m_alu", jit(srgb("#C8C4B8"), rng, 0.04), bevel=True)
    g.box((ex + 3.1, ey - 1.62, 1.1), (ex + 4.5, ey - 1.58, 2.0), "glass_window", (1, 1, 1))
    g.box((ex + 2.9, ey - 1.7, 2.4), (ex + 4.7, ey - 0.3, 2.55), "m_alu", srgb("#3A3E40"))
    g.box((ex - 0.2, ey - 1.1, 0.0), (ex + 0.2, ey - 0.8, 1.0), "m_paint", srgb("#C8A030"))
    for k in range(10):
        g.box((ex + 0.2 + k * 0.3, ey - 1.0, 0.9), (ex + 0.5 + k * 0.3, ey - 0.9, 0.98), "m_paint", srgb("#D8D4C8") if k % 2 else srgb("#B83A2A"))
    g.box((ex - 4.0, y0 - 0.33, 3.15), (ex - 2.6, y0 - 0.25, 4.45), "m_paint", jit(srgb("#2A4A8A"), rng, 0.04))
    g.box((ex - 3.6, y0 - 0.35, 3.55), (ex - 3.0, y0 - 0.33, 4.05), "m_paint", srgb("#D8D8D4"))
    g.anchor("door", (ex + 1.5, ey - 2.0, 0.0))
    for i, z in enumerate(levels):
        g.anchor(f"deck_{i}", ((x0 + x1) / 2, 0.0, z + (0.08 if i == 0 else 0.0)))
    return {"main": g, "parts": [], "age": 0.55}


def build_cooling_tower(seed=1966):
    """industry_power_1965_tower_a: a natural-draught cooling tower of reinforced concrete, 110 m high and 90 m across the
    base, on 12 x 12 tiles (the engine places three to six by a power station): a hyperboloid shell on a ring of raking
    columns over its pond, the formwork lifts showing as faint rings, rain streaks down the shell, a dark wet band inside
    the rim, the pond and the cold-water channel at the foot. Steam rises from the top all the time (anchors steam_*)."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    a, c, zt0 = 27.0, 56.25, 85.0
    z_leg, z_top = 10.0, 110.0
    r_of = lambda z: a * math.sqrt(1.0 + ((z - zt0) / c) ** 2)
    segs = 72
    zs = list(np.linspace(z_leg, z_top, 34))
    # the shell: outer face in lifts, each lift its own faint tone (the pours), streaked darker toward the top lip
    for i in range(len(zs) - 1):
        za, zb = zs[i], zs[i + 1]
        k = 0.92 + 0.08 * rng.random() - 0.12 * max(0.0, (za - 80.0) / 30.0)
        g.lathe([(r_of(za), za), (r_of(zb), zb)], segs, "m_stone_concrete", (k, k, k * 0.99), cap_ends=False, uvoff=(rng.uniform(0, 3), 0))
        g.lathe([(r_of(zb) - 0.35, zb), (r_of(za) - 0.35, za)], segs, "m_stone_concrete", (0.45 * k, 0.45 * k, 0.45 * k), cap_ends=False)
    # the top: a thickened lip, a ring beam, the wet dark inside
    g.lathe([(r_of(z_top) - 0.35, z_top), (r_of(z_top) + 0.25, z_top), (r_of(z_top) + 0.25, z_top + 0.9), (r_of(z_top) - 0.45, z_top + 0.9), (r_of(z_top) - 0.45, z_top - 1.5)],
            segs, "m_stone_concrete", (0.7, 0.7, 0.69), cap_ends=False)
    g.lathe([(r_of(z_leg) + 0.4, z_leg - 1.2), (r_of(z_leg) + 0.4, z_leg + 0.6), (r_of(z_leg) - 0.6, z_leg + 0.6), (r_of(z_leg) - 0.6, z_leg - 1.2)], segs, "m_stone_concrete",
            (0.82, 0.82, 0.8), cap_ends=False)
    # the raking columns: pairs leaning opposite ways, a diamond lattice round the foot
    n = 48
    rb = r_of(z_leg)
    for i in range(n):
        t0 = 2 * math.pi * i / n
        for d in (-1, 1):
            t1 = t0 + d * math.pi / n
            p0 = np.array([rb * math.cos(t0), rb * math.sin(t0), -0.5])
            p1 = np.array([rb * math.cos(t1), rb * math.sin(t1), z_leg - 1.0])
            g.beam(p0, p1, 0.7, 0.7, "m_stone_concrete", jit((0.8, 0.8, 0.78), rng, 0.04), up=(math.cos(t0), math.sin(t0), 0))
    # the pond under it and its kerb, the dark inside of the shell above the water
    g.lathe([(rb + 1.2, -0.3), (rb + 1.2, 0.6), (rb + 0.6, 0.6), (rb + 0.6, -0.3)], segs, "m_stone_concrete", (0.76, 0.76, 0.74), cap_ends=False)
    g.lathe([(0.0, 0.25), (rb + 0.65, 0.25)], segs, "glass_water_pond", (0.6, 0.65, 0.62), cap_ends=False)
    g.lathe([(0.0, -1.5), (rb + 0.65, -1.5)][::-1], segs, "m_stone_rubble", (0.2, 0.22, 0.2), cap_ends=False)
    # the fill packing seen through the legs: a dark ring at the water
    g.lathe([(rb - 3.0, 0.3), (rb - 3.0, z_leg - 1.5)], segs, "nosnow_interior", (0.05, 0.055, 0.05), cap_ends=False)
    # the cold-water channel out to the station and a culvert, a service road round
    g.box((rb + 1.2, -2.5, -0.4), (46.5, 2.5, 0.35), "m_stone_concrete", (0.74, 0.74, 0.72))
    g.box((rb + 1.6, -2.0, 0.2), (46.5, 2.0, 0.3), "glass_water_pond", (0.6, 0.65, 0.62))
    pad = ik.Pad(-47.45, 47.45, -47.45, 47.45, z=0.06, step=2.0, seed=seed, relief=0.03, water=(0.5, 0.5, 0.52))
    pad.hole(-rb * 0.7, -rb * 0.7, rb * 0.7, rb * 0.7)
    rs = random.Random(seed + 1)
    for (px, py) in ((-41.0, -40.0), (40.0, -41.5), (-40.5, 41.0), (41.5, 40.0)):        # in the corners, outside the ring of legs
        pad.dip(px, py, rs.uniform(1.0, 2.5), rs.uniform(0.8, 1.6), 0.05)
    pad.build(g, "m_paving_cinder", (0.62, 0.62, 0.6), var=0.15, wet=0.4)
    for k in range(6):
        ang = math.radians(60 * k + 15)
        g.anchor(f"steam_{'abcdef'[k]}", (r_of(z_top) * 0.55 * math.cos(ang), r_of(z_top) * 0.55 * math.sin(ang), z_top + 1.0))
    g.anchor("steam_centre", (0.0, 0.0, z_top + 1.0))
    return {"main": g, "parts": [], "age": 0.55}


def build_office_slab(seed=1970):
    """office_1970_a: a twelve-storey office slab on 5 x 2 tiles: a recessed glass lobby behind concrete pilotis, then
    eleven floors of continuous ribbon windows between exposed-aggregate spandrel bands, blank end walls with a strip of
    stair windows, a roof of plant rooms, a lift motor room and an aerial mast; slab paving and a raised planter in front."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    x0, x1, y0, y1 = -18.5, 18.5, -6.0, 6.2
    fl = 3.4
    nf = 12
    zg = 4.4                      # the lobby storey is taller
    ztop = zg + (nf - 1) * fl
    # the lobby: glass set back behind the columns, the slab's underside over it
    lb = 1.8
    for (a, b) in (((x0 + lb, y0 + lb), (x1 - lb, y0 + lb)), ((x1 - lb, y1 - lb), (x0 + lb, y1 - lb))):
        a, b = np.array(a), np.array(b)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        m = (a + b) / 2
        g.push(vg.frame((m[0], m[1], 0.1), (t[0], t[1], 0), (-t[1], t[0], 0)))
        tk.ribbon(g, L, zg - 0.6, rng, bay=2.0, frame=tk.ALU, glass="glass_window", depth=4.0, sill=False, blinds=0.0, tone=0.07, open_some=0.0)
        g.pop()
    g.box((x0 + lb, y0 + lb, 0.0), (x0 + lb + 0.3, y1 - lb, zg), PC, (0.84, 0.84, 0.82))
    g.box((x1 - lb - 0.3, y0 + lb, 0.0), (x1 - lb, y1 - lb, zg), PC, (0.84, 0.84, 0.82))
    g.box((x0 + 0.05, y0 + 0.05, zg - 0.45), (x1 - 0.05, y1 - 0.05, zg), "m_stone_concrete", (0.8, 0.8, 0.78))
    g.box((x0 + 0.1, y0 + 0.1, zg - 0.46), (x1 - 0.1, y1 - 0.1, zg - 0.45), "nosnow_under", (0.5, 0.5, 0.48))
    for x in np.linspace(x0 + 0.6, x1 - 0.6, 7):
        for y in (y0 + 0.6, y1 - 0.6):
            g.box((x - 0.35, y - 0.35, -0.1), (x + 0.35, y + 0.35, zg - 0.4), "m_stone_concrete", (0.82, 0.82, 0.8), bevel=True)
    # the floors: a spandrel band and a ribbon window round the long faces
    for f in range(nf - 1):
        z = zg + f * fl
        g.box((x0, y0, z), (x1, y0 + 0.35, z + 1.0), PC, jit((0.92, 0.92, 0.9), rng, 0.02), uvoff=(rng.uniform(0, 2), 0))
        g.box((x0, y1 - 0.35, z), (x1, y1, z + 1.0), PC, jit((0.92, 0.92, 0.9), rng, 0.02), uvoff=(rng.uniform(0, 2), 0))
        for (yy, fr) in ((y0 + 0.2, vg.frame((0.0, y0 + 0.2, z + 1.0), (1, 0, 0), (0, 1, 0))), (y1 - 0.2, vg.frame((0.0, y1 - 0.2, z + 1.0), (-1, 0, 0), (0, -1, 0)))):
            g.push(fr)
            tk.ribbon(g, x1 - x0 - 0.1, fl - 1.0, rng, bay=1.25, frame=tk.ALU, glass="glass_window", depth=3.5, sill=False, blinds=0.5, open_some=0.06)
            g.pop()
        for (yy, sgn) in ((y0, -1), (y1, 1)):
            g.box((x0, yy - sgn * 0.0 - (0.06 if sgn < 0 else -0.0), z + 0.98), (x1, yy + (0.06 if sgn > 0 else 0.0), z + 1.04), "m_alu", tk.ALU)
    # the end walls: precast, a strip of stair windows up the middle
    for (xx, sgn) in ((x0, -1), (x1, 1)):
        g.box((xx - (0.3 if sgn < 0 else 0.0) + (0.0 if sgn < 0 else -0.0), y0, zg - 0.45), (xx + (0.3 if sgn > 0 else 0.0), y1, ztop + 0.6), PC, (0.86, 0.86, 0.84),
              uvoff=(rng.uniform(0, 2), 0))
        for f in range(nf - 1):
            z = zg + f * fl + 1.2
            fr = vg.frame((xx + sgn * 0.3, 0.1, z), (0, -sgn, 0), (-sgn, 0, 0))
            g.push(fr)
            g.box((-0.6, -0.02, 0.0), (0.6, 0.06, 1.3), "m_alu", tk.ALU)
            g.quad((-0.55, 0.07, 0.05), (0.55, 0.07, 0.05), (0.55, 0.07, 1.25), (-0.55, 0.07, 1.25), "glass_window")
            g.pop()
    # the roof
    tk.flat_roof(g, x0, y0, x1, y1, ztop, rng, parapet=0.6, wall=0.3, parapet_slot=PC, parapet_col=(0.88, 0.88, 0.86), coping="m_alu", coping_col=tk.ALU,
                 surface="m_paving_gravel", col=(0.48, 0.48, 0.47), puddles=3, seed=seed + 1)
    tk.plant_room(g, -9.0, -3.5, 3.0, 3.6, ztop, 3.2, rng, slot=PC)
    tk.plant_room(g, 6.0, -2.0, 9.5, 2.5, ztop, 4.0, rng, slot=PC, louvres=False)
    g.beam((7.75, 0.2, ztop + 4.0), (7.75, 0.2, ztop + 12.0), 0.12, 0.12, "m_zinc", srgb("#8A8E90"), up=(1, 0, 0), taper=0.4)
    for k in range(3):
        g.beam((7.75 - 1.0 + k * 0.02, 0.2, ztop + 8.0 + k * 1.2), (7.75 + 1.0, 0.2, ztop + 8.0 + k * 1.2), 0.03, 0.03, "m_zinc", srgb("#8A8E90"), up=Z)
    # the forecourt
    pad = tk.lane(g, -19.45, -7.45, 19.45, y0 + 0.1, rng, slot="m_paving_slab", col=(0.82, 0.82, 0.8), z=0.1, seed=seed + 2, puddles=1)
    tk.lane(g, -19.45, y1 - 0.1, 19.45, 7.45, rng, slot="m_paving_slab", col=(0.7, 0.7, 0.68), z=0.08, seed=seed + 3, puddles=1)
    tk.lane(g, x0 + 0.05, y0 + 0.05, x1 - 0.05, y1 - 0.05, rng, slot="m_paving_slab", col=(0.76, 0.76, 0.74), z=0.1, seed=seed + 4, puddles=0)
    z = pad.height(-10.0, -6.9)
    g.box((-14.0, -7.3, z - 0.1), (-6.0, -6.4, z + 0.5), PC, (0.85, 0.85, 0.83), bevel=True)
    g.box((-13.9, -7.2, z + 0.42), (-6.1, -6.5, z + 0.46), "m_paving_mud", (0.42, 0.36, 0.3))
    P = []
    pr = random.Random(seed + 7)
    for k in range(12):
        ik.plant(P, "grass_tuft_b" if k % 3 else "flowers_patch_b", (-13.6 + k * 0.65, -6.85 + pr.uniform(-0.15, 0.15), z + 0.44), pr, 0.32)
    g.anchor("door", (0.0, y0 - 1.0, 0.0))
    return {"main": g, "parts": [], "plants": P, "age": 0.55}


def build_civic(seed=1971):
    """civic_1970_a: a brutalist civic centre and library on 6 x 5 tiles: a massive upper storey of board-marked concrete
    with deep fins cantilevered over a recessed glazed ground floor, an angular council chamber with a sloping concrete roof
    and a clerestory, a blank stair tower, a raised podium with broad steps down to a plaza with a dry fountain basin, an
    abstract concrete sculpture and planters."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    BM = "m_stone_boardmark"
    x0, x1, y0, y1 = -21.0, 12.0, -7.0, 15.0
    zg, z1, z2 = 4.6, 8.4, 12.2
    # the recessed ground floor: glazing behind columns, the soffit of the block above
    rec = 3.0
    for (a, b) in (((x0 + rec, y0 + rec), (x1 - rec, y0 + rec)), ((x1 - rec, y0 + rec), (x1 - rec, y1 - rec)), ((x1 - rec, y1 - rec), (x0 + rec, y1 - rec)),
                   ((x0 + rec, y1 - rec), (x0 + rec, y0 + rec))):
        a, b = np.array(a), np.array(b)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        m = (a + b) / 2
        g.push(vg.frame((m[0], m[1], 0.15), (t[0], t[1], 0), (-t[1], t[0], 0)))
        tk.ribbon(g, L, zg - 0.8, rng, bay=2.4, frame=srgb("#2E3234"), slot="m_alu", glass="glass_window", depth=5.0, sill=False, blinds=0.15, tone=0.06)
        g.pop()
    g.box((x0 + rec, y0 + rec, zg - 0.65), (x1 - rec, y1 - rec, zg), BM, (0.8, 0.8, 0.78))
    g.box((x0 + 0.05, y0 + 0.05, zg - 0.6), (x1 - 0.05, y1 - 0.05, zg - 0.58), "nosnow_under", (0.45, 0.45, 0.44))
    for x in np.linspace(x0 + 1.5, x1 - 1.5, 6):
        for y in (y0 + 1.5, y1 - 1.5):
            g.box((x - 0.45, y - 0.45, 0.0), (x + 0.45, y + 0.45, zg), BM, (0.84, 0.84, 0.82), bevel=True)
    # the upper block: board-marked walls, deep fins with tall slot windows between, a heavy fascia band at the top
    ush = pt.Shell(x0, y0, x1, y1, zg - 0.6, z2 + 1.2)
    slots = []
    for k, L in ((0, x1 - x0), (1, y1 - y0), (2, x1 - x0), (3, y1 - y0)):
        n = int(L / 2.2)
        for i in range(1, n):
            s = i * L / n
            slots.append((ush.opening(k, s, 0.9, zg + 0.4, z2 - zg - 0.8, reveal=0.7), k))
    ush.build(g, (BM, (0.94, 0.94, 0.92)), zsplit=[zg + 0.4, z2 - 0.4], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.9 + 0.1 * min(max((v[2] - zg) / 2.0, 0), 1), cell=2.2)
    for f, k in slots:
        g.push(f)
        tk.ribbon(g, 0.9, z2 - zg - 0.8, rng, bay=0.9, frame=srgb("#2E3234"), slot="m_alu", glass="glass_window", depth=2.5, sill=False, blinds=0.3)
        g.box((-0.62, -0.75, -0.05), (-0.45, 0.0, z2 - zg - 0.75), BM, (0.86, 0.86, 0.84))
        g.box((0.45, -0.75, -0.05), (0.62, 0.0, z2 - zg - 0.75), BM, (0.86, 0.86, 0.84))
        g.pop()
    tk.flat_roof(g, x0, y0, x1, y1, z2 + 0.4, rng, parapet=0.8, wall=0.4, parapet_slot=BM, parapet_col=(0.9, 0.9, 0.88), coping=BM, coping_col=(0.8, 0.8, 0.78),
                 surface="m_paving_gravel", col=(0.46, 0.46, 0.45), puddles=4, seed=seed + 1)
    g.box((x0 - 0.15, y0 - 0.15, z2 - 0.4), (x1 + 0.15, y1 + 0.15, z2 + 0.4), BM, (0.84, 0.84, 0.82), bevel=True)
    tk.plant_room(g, -12.0, 4.0, -4.0, 10.0, z2 + 0.4, 2.6, rng, slot=BM)
    # the council chamber: an angular block with a sloping roof and a clerestory, on the east
    cx0, cx1, cy0, cy1 = x1, 22.8, -3.0, 11.0
    csh = pt.Shell(cx0, cy0, cx1, cy1, -0.2, 18.0)
    roof_n = np.array([math.sin(math.radians(28)), 0.0, math.cos(math.radians(28))])        # the roof falls to the east
    roof_d = float(roof_n @ np.array([cx0, 0.0, 18.0]))
    cw = [csh.opening(0, s, 1.2, 2.0, 7.0, reveal=0.8) for s in (2.5, 5.4, 8.3)]
    csh.build(g, (BM, (0.9, 0.9, 0.88)), clip=[(roof_n, roof_d)], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.86 + 0.14 * min(max(v[2] / 2.0, 0), 1), cell=2.2)
    for f in cw:
        g.push(f)
        tk.ribbon(g, 1.2, 7.0, rng, bay=1.2, frame=srgb("#2E3234"), slot="m_alu", glass="glass_window", depth=3.0, sill=False, blinds=0.0, tone=0.05)
        g.pop()
    zr0 = 18.0 - (cx1 - cx0) * math.tan(math.radians(28))
    pts = [(cx0 - 0.2, cy0 - 0.2, 18.1), (cx0 - 0.2, cy1 + 0.2, 18.1), (cx1 + 0.3, cy1 + 0.2, zr0 - 0.16), (cx1 + 0.3, cy0 - 0.2, zr0 - 0.16)]
    g.add(pts, [(3, 2, 1, 0)], "m_stone_concrete", (0.66, 0.66, 0.64))
    g.extrude([(cx0 - 0.2, cy0 - 0.2, 18.1), (cx1 + 0.3, cy0 - 0.2, zr0 - 0.16), (cx1 + 0.3, cy0 - 0.2, zr0 - 0.55), (cx0 - 0.2, cy0 - 0.2, 17.7)], (0, cy1 - cy0 + 0.4, 0),
              BM, (0.8, 0.8, 0.78))
    # the stair tower at the west, blank but for a slot
    tx0, tx1, ty0, ty1 = -23.4, x0 + 0.2, 4.0, 10.0
    g.box((tx0, ty0, -0.2), (tx1, ty1, 18.4), BM, (0.92, 0.92, 0.9), uvoff=(rng.uniform(0, 2), 0))
    g.box((tx0 - 0.05, ty0 + 2.6, 1.0), (tx0 + 0.02, ty0 + 3.4, 17.0), "glass_window", (1, 1, 1))
    # the podium, the steps and the plaza with its fountain basin, a sculpture and planters
    pad = tk.lane(g, -23.45, -19.45, 23.45, y0 - 2.9, rng, slot="m_paving_slab", col=(0.78, 0.78, 0.76), z=0.1, seed=seed + 2, puddles=3)
    g.box((-23.45, y0 - 3.0, -0.1), (23.45, y1 + 4.0, 1.2), "m_paving_slab", (0.74, 0.74, 0.72))
    for k in range(6):
        g.box((-14.0, y0 - 3.0 - (k + 1) * 0.36, -0.1), (2.0, y0 - 3.0 - k * 0.36, 1.2 - (k + 1) * 0.2), BM, (0.8, 0.8, 0.78))
    bx, by = -2.0, -14.5
    z = pad.height(bx, by)
    g.lathe([(5.0, -0.1), (5.0, 0.55), (4.6, 0.55), (4.6, 0.1), (0.0, 0.1)], 32, BM, (0.82, 0.82, 0.8), center=(bx, by, z))
    # dry: the floor stained where the water stood, a rain puddle in the low side, leaves (a full pond read as a black hole)
    g.lathe([(0.0, 0.106), (4.5, 0.106)], 32, "m_matte", (0.24, 0.245, 0.23), center=(bx, by, z), cap_ends=False)
    g.lathe([(0.0, 0.112), (3.6, 0.112)], 28, "m_matte", (0.3, 0.3, 0.285), center=(bx - 0.3, by + 0.2, z), cap_ends=False)
    pp = [(bx + 2.6 + 0.8 * math.cos(t) * (1 + 0.22 * math.sin(3 * t)), by - 1.9 + 0.55 * math.sin(t) * (1 + 0.2 * math.cos(2 * t)), z + 0.118)
          for t in np.linspace(0, 2 * math.pi, 14, endpoint=False)]
    g.add(pp, [tuple(range(14))], "glass_water_puddle", (0.5, 0.5, 0.5))
    for k in range(24):
        r, t = 4.3 * math.sqrt(rng.random()), rng.uniform(0, 2 * math.pi)
        lx, ly = bx + r * math.cos(t), by + r * math.sin(t)
        g.add([(lx + 0.07 * math.cos(t + a), ly + 0.05 * math.sin(t + a), z + 0.124) for a in (0.0, 2.1, 4.2)], [(0, 1, 2)], "m_matte",
              jit(srgb("#6A5030"), rng, 0.15))
    for k in range(3):
        a = math.radians(40 + 120 * k)
        g.box((bx + 1.2 * math.cos(a) - 0.35, by + 1.2 * math.sin(a) - 0.35, z), (bx + 1.2 * math.cos(a) + 0.35, by + 1.2 * math.sin(a) + 0.35, z + 2.2 + k * 0.9), BM,
              (0.84, 0.84, 0.82))
    P = []
    pr = random.Random(seed + 3)
    for (px, py) in ((-17.0, -13.0), (12.0, -13.0), (16.0, -16.5)):
        z = pad.height(px, py)
        g.box((px - 2.5, py - 1.0, z - 0.1), (px + 2.5, py + 1.0, z + 0.6), BM, (0.84, 0.84, 0.82), bevel=True)
        g.box((px - 2.4, py - 0.9, z + 0.52), (px + 2.4, py + 0.9, z + 0.56), "m_paving_mud", (0.42, 0.36, 0.3))
        for k in range(6):
            ik.plant(P, "grass_tuft_b" if k % 2 else "flowers_patch_a", (px - 2.0 + k * 0.8, py + pr.uniform(-0.5, 0.5), z + 0.54), pr, 0.38)
    g.anchor("door", (-6.0, y0 - 3.6, 0.0))
    return {"main": g, "parts": [], "plants": P, "age": 0.6}


def build_filling_station(seed=1967):
    """garage_1965_a: a filling station of the 1960s on 4 x 3 tiles: a broad flat canopy on slim columns over two islands
    of tall square pumps, its fascia banded in the oil company's colours (no words), a glass sales kiosk, a flat-roofed
    service building with two roller-shuttered bays, a forecourt of concrete with oil stains, a sign pylon with a blank
    lightbox, an air line and a tyre rack."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"
    band = [srgb("#C83A2A"), srgb("#E8E4D8"), srgb("#2A4A8A")]
    pad = tk.lane(g, -15.45, -11.45, 15.45, 11.45, rng, slot="m_stone_concrete", col=(0.8, 0.8, 0.78), z=0.1, seed=seed, puddles=2)
    # the canopy: a slab on six slim columns, a deep fascia in three bands, fittings in its soffit
    cx0, cx1, cy0, cy1, cz = -12.5, 4.5, -9.5, -1.5, 5.0
    g.box((cx0, cy0, cz), (cx1, cy1, cz + 0.35), "m_alu", (0.86, 0.86, 0.84))
    for i, c in enumerate(band):   # the fascia: three coloured bands round the edge, a felt roof inside them
        za, zb = cz + 0.35 + i * 0.28, cz + 0.35 + (i + 1) * 0.28
        cc = jit(c, rng, 0.03)
        g.box((cx0 - 0.08, cy0 - 0.08, za), (cx1 + 0.08, cy0 + 0.12, zb), "m_paint", cc)
        g.box((cx0 - 0.08, cy1 - 0.12, za), (cx1 + 0.08, cy1 + 0.08, zb), "m_paint", cc)
        g.box((cx0 - 0.08, cy0 + 0.12, za), (cx0 + 0.12, cy1 - 0.12, zb), "m_paint", cc)
        g.box((cx1 - 0.12, cy0 + 0.12, za), (cx1 + 0.08, cy1 - 0.12, zb), "m_paint", cc)
    g.box((cx0 + 0.12, cy0 + 0.12, cz + 0.35), (cx1 - 0.12, cy1 - 0.12, cz + 0.42), "m_paving_gravel", (0.48, 0.48, 0.47))
    g.box((cx0 + 0.1, cy0 + 0.1, cz - 0.01), (cx1 - 0.1, cy1 - 0.1, cz), "nosnow_under", (0.75, 0.75, 0.72))
    for x in np.linspace(cx0 + 1.5, cx1 - 1.5, 6):
        g.box((x - 0.6, (cy0 + cy1) / 2 - 0.15, cz - 0.04), (x + 0.6, (cy0 + cy1) / 2 + 0.15, cz - 0.005), "emit_window", (0.9, 0.95, 1.0))
    for x in (cx0 + 2.5, (cx0 + cx1) / 2, cx1 - 2.5):
        g.box((x - 0.15, (cy0 + cy1) / 2 - 0.15, 0.1), (x + 0.15, (cy0 + cy1) / 2 + 0.15, cz), "m_alu", (0.8, 0.8, 0.78))
    # the islands and pumps
    for iy in (-7.2, -3.8):
        z = pad.height(-4.0, iy)
        g.box((-10.5, iy - 0.6, z - 0.05), (2.5, iy + 0.6, z + 0.2), "m_stone_concrete", (0.86, 0.86, 0.84), bevel=True)
        for k, px in enumerate((-8.5, -5.0, -1.5, 1.5)):
            c = jit(band[k % 2 * 2], rng, 0.04)
            g.box((px - 0.32, iy - 0.25, z + 0.2), (px + 0.32, iy + 0.25, z + 1.85), "m_paint", c, bevel=True)
            g.box((px - 0.3, iy - 0.27, z + 1.2), (px + 0.3, iy - 0.25, z + 1.7), "glass_window", (1, 1, 1))
            g.box((px - 0.34, iy - 0.27, z + 1.85), (px + 0.34, iy + 0.27, z + 2.05), "m_paint", jit(srgb("#E8E4D8"), rng, 0.03))
            ik.rope(g, [(px + 0.33, iy, z + 1.4), (px + 0.5, iy - 0.2, z + 0.7), (px + 0.36, iy, z + 1.0)], r=0.02, col=srgb("#1E1E1E"))
    # the kiosk: glass on three sides, a flat roof
    kx0, kx1, ky0, ky1 = 5.5, 10.5, -9.0, -4.5
    for (fr, w) in ((vg.frame(((kx0 + kx1) / 2, ky0, 0.12), (1, 0, 0), (0, 1, 0)), kx1 - kx0), (vg.frame((kx0, (ky0 + ky1) / 2, 0.12), (0, -1, 0), (1, 0, 0)), ky1 - ky0),
                    (vg.frame((kx1, (ky0 + ky1) / 2, 0.12), (0, 1, 0), (-1, 0, 0)), ky1 - ky0)):
        g.push(fr)
        tk.ribbon(g, w, 2.5, rng, bay=1.25, frame=tk.ALU, glass="glass_window", depth=2.0, sill=False, blinds=0.0, tone=0.1, open_some=0.0)
        g.pop()
    g.box((kx0, ky1 - 0.2, 0.0), (kx1, ky1, 2.7), "m_brick_buff", (0.9, 0.88, 0.84))
    g.box((kx0 - 0.4, ky0 - 0.6, 2.7), (kx1 + 0.4, ky1 + 0.2, 3.0), "m_alu", (0.86, 0.86, 0.84))
    g.box((kx0 - 0.42, ky0 - 0.62, 2.9), (kx1 + 0.42, ky0 - 0.55, 3.1), "m_paint", jit(band[0], rng, 0.03))
    # the service building: two bays with roller shutters, a flat roof
    sx0, sx1, sy0, sy1, sz = -12.5, 6.0, 2.0, 10.6, 4.2
    ssh = pt.Shell(sx0, sy0, sx1, sy1, -0.2, sz)
    bays = [ssh.opening(0, s, 3.6, 0.0, 3.4, reveal=0.25) for s in (3.0, 7.2)]
    win = ssh.opening(0, 13.5, 4.0, 1.0, 1.8, reveal=0.2)
    ssh.build(g, ("m_brick_buff", (0.9, 0.88, 0.84)), zsplit=[3.6], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.82 + 0.18 * min(max(v[2] / 1.4, 0), 1), cell=2.0)
    for i, f in enumerate(bays):
        g.push(f)
        zt = 3.4 if i else 1.2
        g.add([(-1.8, 5.0, -0.05), (1.8, 5.0, -0.05), (1.8, 5.0, 3.4), (-1.8, 5.0, 3.4)], [(0, 1, 2, 3)], "nosnow_interior", (0.04, 0.04, 0.04))
        for zz in np.arange(3.4 - 0.08, 3.4 - zt - 0.01, -0.08):
            g.box((-1.8, 0.05, zz - 0.07), (1.8, 0.1, zz), "m_zinc", jit(srgb("#8A8E90"), rng, 0.02))
        g.pop()
    g.push(win)
    tk.ribbon(g, 4.0, 1.8, rng, bay=1.0, frame=tk.ALU, depth=2.0, sill=True, sill_slot="m_stone_concrete")
    g.pop()
    g.box((sx0 - 0.05, sy0 - 0.05, sz - 0.5), (sx1 + 0.05, sy0 + 0.1, sz + 0.1), "m_paint", jit(band[1], rng, 0.03))
    g.box((sx0 - 0.06, sy0 - 0.07, sz - 0.25), (sx1 + 0.06, sy0 - 0.05, sz - 0.12), "m_paint", jit(band[0], rng, 0.03))
    tk.flat_roof(g, sx0, sy0, sx1, sy1, sz, rng, parapet=0.3, wall=0.22, parapet_slot="m_brick_buff", parapet_col=(0.9, 0.88, 0.84), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.45, 0.45, 0.44), puddles=1, seed=seed + 1)
    # the sign pylon with a blank lightbox, the air line, tyres, oil stains
    g.box((12.6, -10.2, 0.1), (13.0, -9.8, 6.5), "m_alu", (0.8, 0.8, 0.78))
    g.box((11.6, -10.3, 6.5), (14.0, -9.7, 8.5), "m_paint", jit(srgb("#E8E4D8"), rng, 0.03))
    g.box((11.7, -10.32, 7.6), (13.9, -10.3, 8.3), "m_paint", jit(band[0], rng, 0.03))
    g.box((11.7, -10.32, 6.7), (13.9, -10.3, 7.4), "m_paint", jit(band[2], rng, 0.03))
    g.lathe([(0.0, 0.0), (0.1, 0.0), (0.08, 1.2), (0.12, 1.3), (0.0, 1.35)], 10, "m_paint", jit(band[2], rng, 0.05), center=(4.0, 0.8, pad.height(4.0, 0.8)))
    for k in range(5):
        g.push(vg.frame((8.5 + k * 0.08, 1.2, 0.45), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.2, -0.1), (0.36, -0.1), (0.4, 0.0), (0.36, 0.1), (0.2, 0.1)], 12, "m_matte", (0.06, 0.06, 0.06), cap_ends=False)
        g.pop()
    for k in range(10):
        x, y = rng.uniform(-11, 3), rng.uniform(-9, -2)
        r = rng.uniform(0.25, 0.6)
        g.add([(x + r * math.cos(a), y + r * 0.7 * math.sin(a), pad.height(x, y) + 0.006) for a in np.linspace(0, 2 * math.pi, 9, endpoint=False)], [tuple(range(9))], "m_matte",
              (0.12, 0.12, 0.12))
    g.anchor("door", (8.0, -9.6, 0.0))
    return {"main": g, "parts": [], "age": 0.5}
