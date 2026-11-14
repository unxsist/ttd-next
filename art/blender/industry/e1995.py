"""Glass and Current, contemporary (1990-2029): office_1995_a, the glass office by the station.

4 x 3 tiles (32 x 24 m), front (-Y) to the street. Ten storeys: a two-storey base of polished granite piers with tall
glazing and a glass entrance canopy; eight floors of blue-green curtain wall with spandrels; a glass drum the full
height on the front-left corner; a granite-clad core tower on the east side rising above the roof; a barrel-vaulted
plant enclosure in standing-seam zinc on top, a window-cleaning rail, a flagpole; a forecourt of granite setts and slabs
with bollards, planters and three flagpoles. Thirty years old: streaks under the sills, a dulled base, a dead panel.
"""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf

GR = "m_glazed_granite"
FLOOR = 3.6
NF = 8
ZB = 8.0                    # top of the granite base
ZT = ZB + NF * FLOOR        # 36.8: the roof


def glass_drum(g, cx, cy, r, a0, a1, z0, z1, rng, floor=FLOOR, segs=18, mull=tk.ALU):
    """A curved curtain wall: vision glass, spandrels at each floor, vertical mullions round the curve."""
    nf = int(round((z1 - z0) / floor))
    for f in range(nf):
        za = z0 + f * floor
        g.lathe([(r, za + 1.0), (r, za + floor)], segs, "glass_office", (1, 1, 1), center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
        g.lathe([(r + 0.005, za), (r + 0.005, za + 1.0)], segs, "glass_office", srgb("#24302F"), center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
        g.lathe([(r - 2.6, za + 1.0), (r - 2.6, za + floor - 0.05)], segs, "nosnow_interior", (rng.uniform(0.02, 0.05),) * 3, center=(cx, cy, 0.0), arc=(a0, a1),
                cap_ends=False)
        g.lathe([(r + 0.12, za - 0.04), (r + 0.12, za + 0.04)], segs, "m_alu", mull, center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
        if rng.random() < 0.5:
            b0 = a0 + (a1 - a0) * rng.uniform(0.0, 0.5)
            b1 = b0 + (a1 - a0) * rng.uniform(0.2, 0.5)
            zb = za + 1.0 + (floor - 1.0) * rng.uniform(0.3, 0.9)
            g.lathe([(r - 0.12, zb), (r - 0.12, za + floor - 0.06)], 6, "nosnow_interior", (0.5, 0.5, 0.47), center=(cx, cy, 0.0), arc=(b0, min(b1, a1)), cap_ends=False)
    n = int(segs * 0.66)
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        p0 = np.array([cx + (r + 0.05) * math.cos(a), cy + (r + 0.05) * math.sin(a), z0])
        g.beam(p0, p0 + Z * (z1 - z0), 0.07, 0.16, "m_alu", mull, up=(math.cos(a), math.sin(a), 0))


def build_office(seed=1995):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    x0, x1, y0, y1 = -11.0, 12.4, -8.4, 8.4
    dcx, dcy, dr = x0, y0 + 4.2, 4.2             # the drum on the front-left corner
    # ---- the base: granite piers, tall glazing between, the entrance under a glass canopy
    sh = pt.Shell(x0, y0, x1, y1, -0.2, ZB + 0.6)
    ops = []
    ex = (x0 + x1) / 2 + 1.5
    for k, L in ((0, x1 - x0), (1, y1 - y0), (2, x1 - x0), (3, y1 - y0)):
        n = int(L / 3.2)
        for i in range(n):
            s = (i + 0.5) * L / n
            if k == 3 and s > L - dr - 0.5:
                continue
            if k == 1 and 5.0 < s < 13.6:
                continue
            entrance = k == 0 and abs(x0 + s - ex) < 2.0
            z0 = 0.0 if entrance else 0.45
            ops.append((sh.opening(k, s, L / n - 1.0, z0, ZB - 1.4 - z0, reveal=0.4), L / n - 1.0, ZB - 1.4 - z0))
    sh.build(g, (GR, (0.95, 0.94, 0.94)), zsplit=[0.45, ZB - 1.4], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.86 + 0.14 * min(max(v[2] / 1.2, 0), 1), cell=2.0)
    for (f, w, h) in ops:
        g.push(f)
        tk.ribbon(g, w, h, rng, bay=w / 2, frame=tk.ALU_DARK, glass="glass_office", depth=4.0, sill=False, tone=0.04, blinds=0.15, open_some=0.0)
        g.pop()
    pt.band(g, sh, ZB - 0.3, 0.35, 0.12, GR, (0.8, 0.79, 0.79), walls=(0, 1, 2, 3))
    # the entrance canopy: glass on stainless arms, the doors under it
    g.box((ex - 3.2, y0 - 3.0, 4.4), (ex + 3.2, y0 - 0.1, 4.46), "glass_window", (1, 1, 1))
    g.box((ex - 3.25, y0 - 3.05, 4.36), (ex + 3.25, y0 - 2.95, 4.5), "m_zinc", srgb("#A8ACAE"))
    for sx in (-2.6, 0.0, 2.6):
        g.beam((ex + sx, y0 - 0.05, 5.6), (ex + sx, y0 - 2.95, 4.5), 0.05, 0.05, "m_zinc", srgb("#A8ACAE"), up=(1, 0, 0))
        g.beam((ex + sx, y0 - 0.05, 4.4), (ex + sx, y0 - 2.95, 4.4), 0.08, 0.12, "m_zinc", srgb("#A8ACAE"), up=Z)
    g.anchor("door", (ex, y0 - 1.6, 0.0))
    # ---- the curtain wall: eight floors on every face, the drum on the corner, the core on the east side
    faces = [((x0, y0), (x1, y0)), ((x1, y0), (x1, -3.0)), ((x1, 5.0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, dcy)), ((x0, dcy), (x0 - dr, dcy))]
    for (a, b) in faces:
        a, b = np.array(a, float), np.array(b, float)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        m = (a + b) / 2
        g.push(vg.frame((m[0], m[1], ZB), (t[0], t[1], 0), (-t[1], t[0], 0)))
        drum_side = abs(a[1] - dcy) < 1e-6 and abs(b[1] - dcy) < 1e-6     # the drum's flat north face: the curve is shallow behind it
        tk.curtain(g, L, ZT - ZB, rng, bay=1.5, floor=FLOOR, spandrel=1.0, mull=tk.ALU, glass="glass_office", depth=0.25 if drum_side else 3.0,
                   blinds=0.0 if drum_side else 0.32)
        g.pop()
    glass_drum(g, dcx, dcy, dr, 180.0, 270.0, ZB, ZT, rng)
    # the drum's base: granite with a glass band, a roof cap
    g.lathe([(dr - 0.02, -0.2), (dr - 0.02, 0.45)], 18, GR, (0.9, 0.9, 0.9), center=(dcx, dcy, 0.0), arc=(180.0, 270.0), cap_ends=False)
    g.lathe([(dr - 0.3, 0.45), (dr - 0.3, ZB - 0.3)], 18, "glass_office", (1, 1, 1), center=(dcx, dcy, 0.0), arc=(180.0, 270.0), cap_ends=False)
    g.lathe([(dr - 2.0, 0.45), (dr - 2.0, ZB - 0.3)], 18, "nosnow_interior", (0.05, 0.05, 0.05), center=(dcx, dcy, 0.0), arc=(180.0, 270.0), cap_ends=False)
    g.lathe([(dr + 0.1, ZB - 0.35), (dr + 0.1, ZB + 0.05)], 18, GR, (0.8, 0.79, 0.79), center=(dcx, dcy, 0.0), arc=(180.0, 270.0), cap_ends=False)
    g.box((dcx - dr, dcy - 0.05, -0.2), (dcx, dcy + 0.25, ZB), GR, (0.9, 0.89, 0.89), uvoff=(rng.uniform(0, 2), 0))     # the drum's flat north side
    for i in range(7):
        a = math.radians(180 + 90 * i / 6)
        p = np.array([dcx + (dr - 0.1) * math.cos(a), dcy + (dr - 0.1) * math.sin(a), -0.2])
        g.beam(p, p + Z * (ZB - 0.1), 0.5, 0.5, GR, (0.95, 0.94, 0.94), up=(math.cos(a), math.sin(a), 0))
    g.lathe([(0.0, ZT), (dr + 0.25, ZT), (dr + 0.25, ZT + 0.5), (0.0, ZT + 0.5)], 18, "m_alu", tk.ALU, center=(dcx, dcy, 0.0), arc=(180.0, 270.0), cap_ends=False)
    # the core: granite, a slot window up it, above the roof
    cx0, cx1, cy0, cy1 = x1 - 0.2, 15.3, -3.0, 5.0
    csh = pt.Shell(cx0, cy0, cx1, cy1, -0.2, ZT + 3.8)
    slot = csh.opening(1, 4.0, 0.8, 1.0, ZT + 1.5, reveal=0.3)
    csh.build(g, (GR, (0.88, 0.87, 0.87)), walls=(0, 1, 2), uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.86 + 0.14 * min(max(v[2] / 1.2, 0), 1), cell=2.5)
    g.push(slot)
    tk.ribbon(g, 0.8, ZT + 1.5, rng, bay=0.8, frame=tk.ALU_DARK, glass="glass_office", depth=1.0, sill=False, blinds=0.0)
    g.pop()
    g.box((cx0, cy0 + 0.05, ZT - 0.3), (cx0 + 0.3, cy1 - 0.05, ZT + 3.8), GR, (0.86, 0.85, 0.85), skip=("z0",))  # its west face above the main roof
    tk.flat_roof(g, cx0, cy0, cx1, cy1, ZT + 3.8, rng, parapet=0.4, wall=0.3, parapet_slot=GR, parapet_col=(0.88, 0.87, 0.87), coping="m_alu", coping_col=tk.ALU,
                 surface="m_paving_gravel", col=(0.6, 0.6, 0.6), puddles=0, seed=seed + 4)
    # ---- the roof: membrane and paving slabs, a parapet in aluminium, the barrel-vaulted plant enclosure, a BMU rail, a flagpole
    tk.flat_roof(g, x0, y0, x1, y1, ZT, rng, parapet=1.1, wall=0.2, parapet_slot="m_alu", parapet_col=tk.ALU, coping="m_alu", coping_col=srgb("#B4B8BA"),
                 surface="m_paving_slab", col=(0.72, 0.72, 0.7), puddles=3, seed=seed + 5, edges=(0, 1, 2, 3))
    px0, px1, py0, py1 = -5.0, 9.0, -4.8, 4.8
    g.box((px0, py0, ZT), (px1, py1, ZT + 2.8), "m_alu", srgb("#8A8E90"))
    for side_y in (py0 - 0.01, py1 + 0.01):
        for k in range(int((px1 - px0) / 0.25)):
            x = px0 + 0.12 + k * 0.25
            g.box((x - 0.012, side_y - 0.06, ZT + 0.3), (x + 0.012, side_y + 0.06, ZT + 2.6), "m_alu", srgb("#6E7274"))
    g.push(vg.frame(((px0 + px1) / 2, 0.0, ZT + 2.8), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    R = (py1 - py0) / 2 + 0.3
    n = 24
    prof = [(0.0, -(px1 - px0) / 2 - 0.3), (R, -(px1 - px0) / 2 - 0.3), (R, (px1 - px0) / 2 + 0.3), (0.0, (px1 - px0) / 2 + 0.3)]
    g.lathe(prof, n, "m_zinc", srgb("#9A9EA0"), arc=(0.0, 180.0), cap_ends=False, squash=(1.0, 0.42))
    for k in range(9):
        zc = -(px1 - px0) / 2 + k * (px1 - px0) / 8
        g.lathe([(R + 0.03, zc - 0.03), (R + 0.03, zc + 0.03)], n, "m_zinc", srgb("#7A7E80"), arc=(0.0, 180.0), cap_ends=False, squash=(1.0, 0.42))
    g.pop()
    g.box((x0 + 0.6, y0 + 0.5, ZT + 1.2), (x1 - 0.6, y0 + 0.62, ZT + 1.32), "m_zinc", srgb("#7A7E80"))
    g.beam((x1 - 2.0, y0 + 1.5, ZT), (x1 - 2.0, y0 + 1.5, ZT + 7.5), 0.06, 0.06, "m_zinc", srgb("#C8CACC"), up=(1, 0, 0), taper=0.5)
    # ---- the forecourt: granite setts and slabs, bollards, planters, three flagpoles, the back service court
    pad = tk.lane(g, -15.45, -11.45, 15.45, y0 + 0.1, rng, slot="m_paving_slab", col=(0.8, 0.79, 0.78), z=0.12, seed=seed + 6, puddles=1)
    tk.lane(g, -15.45, y1 - 0.1, 15.45, 11.45, rng, slot="m_paving_slab", col=(0.66, 0.66, 0.64), z=0.1, seed=seed + 7, puddles=2)
    tk.lane(g, -15.45, y0 + 0.05, -11.0 - 0.05 + 0.0, y1 + 0.05, rng, slot="m_paving_slab", col=(0.78, 0.77, 0.76), z=0.12, seed=seed + 8, puddles=0)
    tk.lane(g, cx1 - 0.05, y0 + 0.05, 15.45, y1 + 0.05, rng, slot="m_paving_slab", col=(0.78, 0.77, 0.76), z=0.12, seed=seed + 9, puddles=0)
    tk.lane(g, x1 - 0.05, y0 + 0.05, cx1 + 0.05, cy0 + 0.05, rng, slot="m_paving_slab", col=(0.78, 0.77, 0.76), z=0.12, seed=seed + 10, puddles=0)
    tk.lane(g, x1 - 0.05, cy1 - 0.05, cx1 + 0.05, y1 + 0.05, rng, slot="m_paving_slab", col=(0.78, 0.77, 0.76), z=0.12, seed=seed + 11, puddles=0)
    for i in range(12):
        bx = -14.0 + i * 2.5
        z = pad.height(bx, -11.0)
        g.lathe([(0.0, 0.0), (0.1, 0.0), (0.1, 0.85), (0.08, 0.92), (0.0, 0.94)], 8, "m_zinc", srgb("#5A5E60"), center=(bx, -11.0, z - 0.05))
    for (px, py) in ((-9.0, -10.0), (6.0, -10.0)):
        z = pad.height(px, py)
        g.box((px - 1.6, py - 0.6, z - 0.1), (px + 1.6, py + 0.6, z + 0.55), GR, (0.85, 0.84, 0.84), bevel=True)
        g.box((px - 1.5, py - 0.5, z + 0.45), (px + 1.5, py + 0.5, z + 0.5), "m_paving_mud", (0.42, 0.36, 0.3))
    for i, fx in enumerate((10.0, 11.4, 12.8)):
        z = pad.height(fx, -10.2)
        g.beam((fx, -10.2, z - 0.1), (fx, -10.2, z + 9.0), 0.08, 0.08, "m_zinc", srgb("#D0D2D4"), up=(1, 0, 0), taper=0.6)
        c = jit([srgb("#2A4A7A"), srgb("#B8B4A8"), srgb("#3A6A4A")][i], rng, 0.05)
        g.add([(fx, -10.2, z + 8.9), (fx + 1.5, -10.15, z + 8.7), (fx + 1.5, -10.15, z + 7.8), (fx, -10.2, z + 7.9)], [(0, 1, 2, 3), (3, 2, 1, 0)], "m_matte", c)
    P = []
    pr = random.Random(seed + 13)
    for (px, py) in ((-9.0, -10.0), (6.0, -10.0)):
        for k in range(5):
            ik.plant(P, "grass_tuft_b" if k % 2 else "flowers_patch_b", (px - 1.2 + k * 0.6, py + pr.uniform(-0.2, 0.2), pad.height(px, py) + 0.48), pr, 0.35)
    return {"main": g, "parts": [], "plants": P, "age": 0.3}
