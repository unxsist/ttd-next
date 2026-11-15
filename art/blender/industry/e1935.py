"""Deco and Wire (1918-1949): cinema_1935_a, the landmark of the interwar town.

3 x 4 tiles (24 x 32 m), front (-Y) to the street. From the game camera: a cream faience front with a curved corner
block and a stepped fin tower of 22 m, horizontal bands, a canopy with rounded ends and neon along its fascia, three tall
windows over it, a stepped parapet; behind, the brick box of the auditorium under a low hipped roof, exit doors on its
flanks. The neon is an emit_neon slot: the engine lights it only at dusk. Posters are colour only, never words.
"""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf

FAI = "m_glazed_faience"
REN = "m_plaster_white"
FAI_COL = (1.0, 1.0, 1.0)
BRONZE = srgb("#4A3A26")


def drum(g, cx, cy, r, a0, a1, bands, rng, segs=14):
    """A curved corner of the front: a quarter cylinder from angle a0 to a1 (degrees) built in horizontal bands.
    bands: [(z0, z1, kind)], kind "solid" (faience), "render", "glass" (a steel ribbon window round the curve), "groove"."""
    for (z0, z1, kind) in bands:
        if kind in ("solid", "render", "groove"):
            slot = FAI if kind != "render" else REN
            col = FAI_COL if kind != "groove" else (0.72, 0.7, 0.66)
            rr = r + (0.03 if kind == "groove" else 0.0)
            g.lathe([(rr, z0), (rr, z1)], segs, slot, jit(col, rng, 0.02), center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
        else:
            g.lathe([(r - 0.12, z0), (r - 0.12, z1)], segs, "glass_window", (1, 1, 1), center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
            g.lathe([(r - 0.9, z0), (r - 0.9, z1)], segs, "nosnow_interior", (0.03, 0.03, 0.03), center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
            # head and sill of the band, and steel mullions round the curve
            g.lathe([(r + 0.06, z1 - 0.02), (r - 0.14, z1 - 0.02)], segs, FAI, FAI_COL, center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
            g.lathe([(r - 0.14, z0 + 0.02), (r + 0.1, z0 + 0.02), (r + 0.1, z0 - 0.06)], segs, FAI, FAI_COL, center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
            n = segs
            for i in range(n + 1):
                a = math.radians(a0 + (a1 - a0) * i / n)
                p0 = np.array([cx + (r - 0.1) * math.cos(a), cy + (r - 0.1) * math.sin(a), z0])
                g.beam(p0, p0 + Z * (z1 - z0), 0.04, 0.06, "m_iron", srgb("#2A2C2A"), up=(math.cos(a), math.sin(a), 0))
            for zz in (z0 + (z1 - z0) * 0.62,):
                g.lathe([(r - 0.07, zz - 0.02), (r - 0.07, zz + 0.02)], segs, "m_iron", srgb("#2A2C2A"), center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)


def rounded_rect(x0, y0, x1, y1, r0, r1, n=6):
    """An outline (CCW from above) with the two -Y corners rounded by r0 (left) and r1 (right)."""
    pts = []
    for i in range(n + 1):
        a = math.radians(180 + 90 * i / n)
        pts.append((x0 + r0 + r0 * math.cos(a), y0 + r0 + r0 * math.sin(a)))
    for i in range(n + 1):
        a = math.radians(270 + 90 * i / n)
        pts.append((x1 - r1 + r1 * math.cos(a), y0 + r1 + r1 * math.sin(a)))
    pts += [(x1, y1), (x0, y1)]
    return pts


def build_cinema(seed=1935):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"
    yf = -13.4                        # the front wall
    yb = -6.0                         # the back of the front block
    zf = 13.0
    # ---- the auditorium: a long brick box under a low hipped roof
    ax0, ax1, ay0, ay1, azp = -9.6, 9.6, yb - 0.5, 14.85, 13.8
    aroof = rf.ridge_piece(ax0, ax1, ay0, ay1, azp, 20.0, "y", (1.0, 1.0), oh=0.35, sag=0.05, seed=seed + 1)
    aroof.story = dict(new=0.05, slip=0.02, missing=1, patch=True)
    ash = pt.Shell(ax0, ay0, ax1, ay1, -0.2, aroof.z_ridge)
    exits = [ash.opening(k, s, 1.8, 0.0, 2.3, reveal=0.3) for k in (1, 3) for s in (6.5, 15.5)]
    hi = [ash.opening(k, s, 0.9, 9.5, 1.6, reveal=0.25) for k in (1, 3) for s in (4.0, 11.0, 18.0)]

    def shade(v):
        return (0.8 + 0.2 * min(max(v[2] / 1.6, 0), 1)) * (1.0 - 0.1 * min(max((v[2] - 9) / 5, 0), 1))
    ash.build(g, ("m_brick_red", (0.86, 0.8, 0.76)), clip=aroof.wall_clip(), zsplit=[0.9, azp], uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.5)
    pt.band(g, ash, 0.9, 0.14, 0.05, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.03), walls=(1, 2, 3))
    pt.band(g, ash, azp - 0.5, 0.35, 0.08, REN, (0.9, 0.9, 0.88), walls=(1, 2, 3))
    for k in (1, 3):
        for i in range(6):
            s = 1.5 + i * 3.6
            g.push(ash.frame(k, s, 0.0))
            g.box((-0.35, -0.3, -0.2), (0.35, 0.02, azp - 0.6), "m_brick_red", (0.82, 0.78, 0.75), bevel=True, uvoff=(rng.uniform(0, 2), 0))
            g.pop()
    for f in exits:
        g.push(f)
        pt.door(g, 1.8, 2.3, rng, col=jit(srgb("#3A4A3E"), rng, 0.05), frame_col=jit(srgb("#3A4A3E"), rng, 0.05), planks=True, steps=1, worn=0.25)
        g.box((-1.2, -1.0, 2.6), (1.2, 0.05, 2.72), REN, (0.85, 0.85, 0.83), bevel=True)
        g.pop()
    for f in hi:
        g.push(f)
        g.quad((-0.45, 0.25, 0.0), (0.45, 0.25, 0.0), (0.45, 0.25, 1.6), (-0.45, 0.25, 1.6), "nosnow_interior", (0.02, 0.02, 0.02))
        for zz in np.linspace(0.12, 1.5, 7):
            g.beam((-0.45, 0.05, zz), (0.45, 0.05, zz), 0.12, 0.012, "m_iron", srgb("#3A3C3A"), up=(0, -0.4, 0.9))
        g.pop()
    ainfo = rf.build(g, [aroof], rf.style("slate", (0.78, 0.78, 0.82), var=0.15), seed=seed + 1)
    tk.downpipes(g, ainfo, step=8.0)
    # a fire escape: a steel stair down the east flank from the circle exit
    sx = ax1 + 0.05
    g.box((sx, 9.0, 5.0), (sx + 1.1, 11.6, 5.12), "m_iron", srgb("#2E3230"))
    for i in range(16):
        y = 9.0 - (i + 1) * 0.28
        z = 5.0 - (i + 1) * 0.31
        g.box((sx + 0.05, y, z), (sx + 1.05, y + 0.28, z + 0.04), "m_iron", srgb("#2E3230"))
    g.beam((sx + 1.08, 9.0, 6.0), (sx + 1.08, 4.5, 1.0), 0.03, 0.03, "m_iron", srgb("#2E3230"), up=Z)
    # ---- the front block: rectangle from the fin to the east end, a curved corner block at the west
    fx0, fx1 = -6.6, 11.2
    froof_z = zf
    fsh = pt.Shell(fx0, yf, fx1, yb, -0.2, zf)
    doors = fsh.opening(0, 6.6 - 0.2, 9.6, 0.0, 3.4, reveal=0.6)
    tall = [fsh.opening(0, s, 1.25, 4.9, 6.6, reveal=0.35) for s in (11.6, 13.85, 16.1)]
    side_r = [fsh.opening(1, s, 5.2, z, 1.3, reveal=0.25) for s in (3.2,) for z in (5.5, 9.0)]
    small = [fsh.opening(0, s, 0.9, z, 1.1, reveal=0.25) for s in (2.0, 4.4) for z in (6.0, 9.4)]

    def fmat(k, s, z):
        if k == 0:
            return (FAI, FAI_COL) if z > 0.7 else (FAI, (0.32, 0.38, 0.34))
        return (REN, (0.94, 0.93, 0.9))
    fsh.build(g, fmat, zsplit=[0.7, 4.6, 8.0, 11.8], walls=(0, 1, 2), uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.84 + 0.16 * min(max(v[2] / 1.6, 0), 1), cell=2.0)
    # horizontal bands: three proud ribs of faience round the front and the east return
    for zb in (8.0, 11.8, 12.4):
        pt.band(g, fsh, zb, 0.09, 0.05, FAI, (0.82, 0.8, 0.76), walls=(0, 1))
    g.push(doors)
    tk.ribbon(g, 9.6, 3.4, rng, bay=1.2, frame=BRONZE, slot="m_brass", glass="glass_window", depth=6.0, sill=False, tone=0.1, open_some=0.0, blinds=0.0)
    g.pop()
    for f in tall:
        g.push(f)
        tk.ribbon(g, 1.25, 6.6, rng, bay=0.42, frame=srgb("#2A2C2A"), slot="m_iron", depth=1.2, sill=True, sill_slot=FAI, blinds=0.0)
        g.pop()
    # fluted faience piers between the tall windows
    for s in (10.47, 12.72, 14.97, 17.23):
        g.push(fsh.frame(0, s, 4.7))
        for k in range(3):
            g.box((-0.4 + k * 0.28, -0.12, 0.0), (-0.26 + k * 0.28, 0.02, 6.9), FAI, (0.92, 0.9, 0.86))
        g.pop()
    for f in side_r:
        g.push(f)
        tk.ribbon(g, 5.2, 1.3, rng, bay=0.65, frame=srgb("#2A2C2A"), slot="m_iron", depth=2.0, sill=True, sill_slot=REN)
        g.pop()
    for f in small:
        g.push(f)
        tk.ribbon(g, 0.9, 1.1, rng, bay=0.45, frame=srgb("#2A2C2A"), slot="m_iron", depth=1.5, sill=True, sill_slot=FAI)
        g.pop()
    # the parapet of the front block, stepped up over the tall windows
    tk.flat_roof(g, fx0, yf, fx1, yb, froof_z, rng, parapet=0.6, wall=0.3, parapet_slot=FAI, parapet_col=FAI_COL, coping=FAI, coping_col=(0.86, 0.84, 0.8),
                 surface="m_paving_gravel", col=(0.5, 0.49, 0.48), puddles=1, seed=seed + 3, edges=(0, 1, 2))
    for (xa, xb, zt) in ((9.2, 17.6, 14.4), (10.8, 16.4, 15.2)):
        g.box((fx0 + xa - 0.0, yf - 0.02, froof_z), (fx0 + xb, yf + 0.5, zt), FAI, FAI_COL, bevel=True, uvoff=(rng.uniform(0, 2), 0))
        g.box((fx0 + xa - 0.08, yf - 0.1, zt), (fx0 + xb + 0.08, yf + 0.55, zt + 0.12), FAI, (0.84, 0.82, 0.78), bevel=True)
    # ---- the curved corner block at the west end
    r = 4.6
    cx, cy = fx0 - 0.0, yf + r
    bands = [(-0.2, 0.7, "groove"), (0.7, 4.6, "solid"), (4.6, 5.7, "glass"), (5.7, 6.4, "solid"), (6.4, 6.5, "groove"), (6.5, 7.6, "glass"), (7.6, 8.4, "solid"),
             (8.4, 8.5, "groove"), (8.5, 9.6, "glass"), (9.6, 12.4, "solid"), (12.4, 12.5, "groove"), (12.5, zf + 0.6, "solid")]
    drum(g, cx, cy, r, 180.0, 270.0, bands, rng)
    # the corner block's straight west side and back, the roof over it
    csh = pt.Shell(cx - r, cy, cx, yb, -0.2, zf + 0.6)
    cw = [csh.opening(3, s, 1.6, z, 1.1, reveal=0.25) for s in (1.0,) for z in (4.6, 6.5, 8.5)]
    csh.build(g, (REN, (0.94, 0.93, 0.9)), walls=(2, 3), zsplit=[0.7, 4.6], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.84 + 0.16 * min(max(v[2] / 1.6, 0), 1), cell=2.0)
    for f in cw:
        g.push(f)
        tk.ribbon(g, 1.6, 1.1, rng, bay=0.4, frame=srgb("#2A2C2A"), slot="m_iron", depth=1.5, sill=True, sill_slot=REN)
        g.pop()
    g.lathe([(0.0, zf + 0.0), (r - 0.25, zf + 0.0)], 14, "m_paving_gravel", (0.5, 0.49, 0.48), center=(cx, cy, 0.0), arc=(180.0, 270.0), cap_ends=False)
    g.add([(cx - r + 0.25, cy, zf), (cx, cy, zf), (cx, yb, zf), (cx - r + 0.25, yb, zf)], [(0, 1, 2, 3)], "m_paving_gravel", (0.5, 0.49, 0.48))
    g.lathe([(r - 0.3, zf + 0.6), (r + 0.06, zf + 0.6), (r + 0.06, zf + 0.72), (r - 0.3, zf + 0.72)], 14, FAI, (0.84, 0.82, 0.78), center=(cx, cy, 0.0), arc=(180.0, 270.0),
            cap_ends=False)
    g.lathe([(r - 0.3, zf - 0.3), (r - 0.3, zf + 0.6)], 14, FAI, FAI_COL, center=(cx, cy, 0.0), arc=(180.0, 270.0), cap_ends=False)
    g.box((cx - r, cy, zf - 0.3), (cx - r + 0.3, yb, zf + 0.6), REN, (0.92, 0.9, 0.88))
    g.box((cx - r - 0.06, cy, zf + 0.6), (cx - r + 0.36, yb, zf + 0.72), FAI, (0.84, 0.82, 0.78))
    # ---- the fin tower: a thin slab standing out of the front, stepped at the top, neon up its edge
    fxc = fx0 + 0.75
    steps = [(yf - 1.3, yb - 0.4, 19.8), (yf - 1.0, yb - 1.6, 21.0), (yf - 0.7, yb - 3.0, 22.0)]
    for i, (ya, yb_, zt) in enumerate(steps):
        w = 1.3 - 0.25 * i
        z0 = -0.2 if i == 0 else steps[i - 1][2] - 0.01
        g.box((fxc - w / 2, ya, z0), (fxc + w / 2, yb_, zt), FAI, jit(FAI_COL, rng, 0.02), bevel=True, uvoff=(rng.uniform(0, 2), 0))
        g.box((fxc - w / 2 - 0.05, ya - 0.05, zt - 0.02), (fxc + w / 2 + 0.05, yb_ + 0.05, zt + 0.1), FAI, (0.84, 0.82, 0.78), bevel=True)
    for sxn in (-1, 1):
        for zz in np.arange(4.8, 19.4, 0.9):
            g.box((fxc + sxn * 0.66 - 0.02, yf - 1.28, zz), (fxc + sxn * 0.66 + 0.02, yb - 0.6, zz + 0.05), FAI, (0.8, 0.78, 0.74))
    for dxn in (-0.35, 0.0, 0.35):
        g.box((fxc + dxn - 0.025, yf - 1.34, 4.6), (fxc + dxn + 0.025, yf - 1.3, 19.5), "emit_neon", (1, 1, 1))
    g.anchor("light_neon_fin", (fxc, yf - 1.4, 12.0))
    # ---- the canopy: a slab with rounded ends across the whole front, neon on its fascia, lights in its soffit
    cz0, cz1 = 3.75, 4.35
    yc = -15.35
    outline = rounded_rect(cx - r - 0.2, yc, fx1 - 0.25, yf + 0.2, 1.4, 1.2, n=6)
    g.prism(outline, cz0, cz1, REN, (0.95, 0.94, 0.92), bevel=True)
    for zz in (cz0 + 0.12, cz0 + 0.3, cz0 + 0.48):
        g.box((cx - r + 1.2, yc - 0.03, zz - 0.02), (fx1 - 1.4, yc + 0.01, zz + 0.02), "emit_neon", (1, 1, 1))
    g.anchor("light_neon_canopy", (2.0, yc - 0.1, cz0 + 0.3))
    for i in range(14):
        x = cx - r + 1.0 + i * (fx1 - cx + r - 2.2) / 13
        for y in (yc + 0.6, yc + 1.3):
            g.lathe([(0.0, 0.0), (0.09, 0.0), (0.07, -0.03), (0.0, -0.035)], 8, "emit_window", (1, 1, 1), center=(x, y, cz0 - 0.002))
    g.box((cx - r - 0.15, yc + 0.05, cz0 - 0.02), (fx1 - 0.3, yf + 0.15, cz0 + 0.002), "nosnow_under", (0.6, 0.58, 0.55))
    # ---- the forecourt under the canopy, poster cases on the piers, a pay box, the street lamp
    tk.lane(g, -11.45, -15.5, 11.45, yf + 0.1, rng, slot="m_paving_slab", col=(0.92, 0.9, 0.86), z=0.1, seed=seed + 5, puddles=1)
    for s in (12.0, 14.0, 16.0):
        g.push(fsh.frame(0, s, 0.9))
        tk.poster(g, 0.9, 1.6, rng, frame_col=BRONZE)
        g.pop()
    for k in range(3):
        g.push(fsh.frame(1, 1.4 + k * 2.2, 0.9))
        tk.poster(g, 1.0, 1.5, rng, frame_col=BRONZE)
        g.pop()
    a = math.radians(205)
    g.push(vg.frame((cx + (r + 0.01) * math.cos(a), cy + (r + 0.01) * math.sin(a), 0.9), (math.sin(a), -math.cos(a), 0), (-math.cos(a), -math.sin(a), 0)))
    tk.poster(g, 1.0, 1.5, rng, frame_col=BRONZE)
    g.pop()
    g.anchor("door", (2.0, yf - 1.5, 0.0))
    # people queue here; litter by the doors
    for k in range(10):
        x, y = rng.uniform(-8, 8), rng.uniform(-15.3, -13.8)
        g.quad((x, y, 0.162), (x + 0.12, y + 0.04, 0.162), (x + 0.1, y + 0.12, 0.162), (x - 0.02, y + 0.08, 0.162), "m_matte", jit((0.8, 0.78, 0.72), rng, 0.1))
    return {"main": g, "parts": [], "age": 0.45}


# ---------------------------------------------------------------- the rest of Deco and Wire's P1

def build_parade(seed=1931):
    """shop_1930_parade_a: a two-storey shopping parade on 4 x 1 tiles, chaining into a row: six shops under a continuous
    canopy (bronze-and-black fronts, cream fascias with no words), brown brick flats over with steel windows in bands and
    a white rendered band, a raised centre panel with fins, a flat roof with stacks for the flats' fires."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"      # paint schemes per instance: each shop's front its own (docs/art/town-colour.md)
    x0, x1, y0, y1 = -16.0, 16.0, -2.1, 3.0
    zg, zu = 3.7, 6.7
    sh = pt.Shell(x0, y0, x1, y1, -0.2, zu + 0.7)
    n = 6
    W = x1 - x0
    sw = W / n
    fronts = [sh.opening(0, (i + 0.5) * sw, sw - 0.6, 0.0, zg - 0.15, reveal=0.22) for i in range(n)]
    ups = [sh.opening(0, (i + 0.5) * sw, sw - 1.6, zg + 0.9, 1.3, reveal=0.2) for i in range(n)]
    backs = [sh.opening(2, (i + 0.5) * sw + 1.0, 1.2, zg + 0.9, 1.2, reveal=0.2) for i in range(n)]
    bdoors = [sh.opening(2, (i + 0.5) * sw - 1.3, 0.9, 0.0, 2.05, reveal=0.2) for i in range(n)]

    def mat(k, s, z):
        if k == 0 and zg + 2.35 < z < zg + 2.75:
            return (REN, (0.93, 0.92, 0.9))
        return ("m_brick_red", (0.8, 0.7, 0.62))
    sh.build(g, mat, zsplit=[0.5, zg, zg + 2.35, zg + 2.75, zu], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.82 + 0.18 * min(max(v[2] / 1.4, 0), 1), cell=2.0)
    cols = [srgb("#24342C"), srgb("#3A2A22"), srgb("#1E2A3A"), srgb("#2A2A2A")]
    for i, f in enumerate(fronts):
        g.push(f)
        g.unit = 1 + i % 7
        tk.shopfront(g, sw - 0.6, zg - 0.15, rng, era="1930", col=jit(cols[i % len(cols)], rng, 0.04), fascia=0.72, sign=(i * 2 + 1) % 5)
        g.unit = 0
        g.pop()
    for f in ups:
        g.push(f)
        tk.ribbon(g, sw - 1.6, 1.3, rng, bay=0.55, frame=srgb("#2A2C2A"), slot="m_iron", depth=2.0, sill=True, sill_slot=REN, blinds=0.35)
        g.pop()
    for f in backs:
        g.push(f)
        tk.ribbon(g, 1.2, 1.2, rng, bay=0.6, frame=srgb("#2A2C2A"), slot="m_iron", depth=1.5, sill=True, sill_slot="m_ashlar_trim")
        g.pop()
    for f in bdoors:
        g.push(f)
        pt.door(g, 0.9, 2.05, rng, col=jit(srgb("#3A4A3A"), rng, 0.06), frame_col=jit(srgb("#3A4A3A"), rng, 0.06), planks=True, steps=1, worn=0.3)
        g.pop()
    # the canopy: a steel-framed flat canopy along the whole front, its fascia painted cream, a dark soffit
    yc = -3.45
    g.box((x0 + 0.02, yc, zg + 0.05), (x1 - 0.02, y0, zg + 0.2), "m_paint", jit(srgb("#3A3A36"), rng, 0.04))
    g.box((x0 + 0.02, yc - 0.04, zg - 0.05), (x1 - 0.02, yc + 0.08, zg + 0.38), "m_paint", jit(srgb("#D8D0B8"), rng, 0.04), bevel=True)
    for i in range(n + 1):
        x = x0 + 0.3 + i * (W - 0.6) / n
        g.beam((x, y0 - 0.02, zg + 1.1), (x, yc + 0.1, zg + 0.22), 0.04, 0.06, "m_iron", ik.IRON, up=(1, 0, 0))
    # the centre: a raised panel over the middle two shops, three fins, a flagpole
    cx0, cx1 = -5.4, 5.4
    g.box((cx0, y0 - 0.05, zu - 0.1), (cx1, y0 + 0.4, zu + 2.1), REN, (0.94, 0.93, 0.9), bevel=True, uvoff=(rng.uniform(0, 2), 0))
    g.box((cx0 - 0.06, y0 - 0.1, zu + 2.1), (cx1 + 0.06, y0 + 0.45, zu + 2.22), REN, (0.86, 0.85, 0.82), bevel=True)
    for fx in (-1.2, 0.0, 1.2):
        g.box((fx - 0.12, y0 - 0.45, zg + 0.4), (fx + 0.12, y0 + 0.1, zu + 2.6 - abs(fx) * 0.4), REN, (0.95, 0.94, 0.92), bevel=True)
    tk.flat_roof(g, x0, y0, x1, y1, zu, rng, parapet=0.7, wall=0.25, parapet_slot="m_brick_red", parapet_col=(0.8, 0.7, 0.62), coping=REN, coping_col=(0.9, 0.9, 0.88),
                 surface="m_paving_gravel", col=(0.38, 0.37, 0.36), puddles=2, seed=seed + 1, edges=(0, 2), ext=False)
    for i in range(n):
        x = x0 + (i + 0.5) * sw + 1.6
        pt.chimney(g, x, y1 - 0.4, zu - 0.5, zu + 1.9, 0.5, 0.6, "m_brick_red", (0.78, 0.68, 0.6), 2, (), rng, f"chimney_{'abcdef'[i]}")
    tk.lane(g, -15.95, -3.48, 15.95, y0 + 0.1, rng, slot="m_paving_slab", col=(0.86, 0.85, 0.82), z=0.1, seed=seed + 2, puddles=1)
    for i in range(n):
        g.anchor(f"door_{i}", (x0 + (i + 0.5) * sw, yc + 0.4, 0.0))
    g.anchor("door", (x0 + 0.5 * sw, yc + 0.4, 0.0))
    return {"main": g, "parts": [], "age": 0.4}


def petrol_pump(g, x, y, z, rng, col):
    """A 1930s kerbside pump: a tall cylinder, a dial housing, a glass globe on top, a hose on its hook."""
    g.lathe([(0.0, 0.0), (0.26, 0.0), (0.26, 0.12), (0.2, 0.16), (0.2, 1.5), (0.24, 1.55), (0.24, 1.9), (0.18, 1.95), (0.0, 1.96)], 12, "m_paint", col,
            center=(x, y, z))
    g.box((x - 0.21, y - 0.21, z + 1.55), (x + 0.21, y + 0.21, z + 1.9), "m_paint", jit(srgb("#D8D0B8"), rng, 0.04))
    g.lathe([(0.0, 0.0), (0.06, 0.0), (0.06, 0.08), (0.17, 0.16), (0.2, 0.3), (0.16, 0.44), (0.0, 0.5)], 12, "glass_window", (1, 1, 1), center=(x, y, z + 1.96))
    g.lathe([(0.0, 0.0), (0.17, 0.0), (0.18, 0.1), (0.0, 0.12)], 10, "emit_window", (1.0, 0.9, 0.7), center=(x, y, z + 2.12))
    ik.rope(g, [(x + 0.22, y, z + 1.3), (x + 0.35, y - 0.1, z + 0.9), (x + 0.3, y - 0.05, z + 0.5), (x + 0.25, y, z + 1.0)], r=0.018, col=srgb("#1E1E1E"))


def build_garage(seed=1932):
    """garage_1930_a: a rendered garage on 2 x 2 tiles: a white workshop with folding doors and a showroom window, a
    stepped tower over the corner with fins (the name panel is blank), a flat roof; two pumps on an island on the
    forecourt, an air and water stand, an oil cabinet, a car on the ramp inside the open door."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"
    x0, x1, y0, y1, zt = -7.0, 7.2, -1.0, 7.1, 5.6
    sh = pt.Shell(x0, y0, x1, y1, -0.2, zt + 0.6)
    bays = [sh.opening(0, s, 3.4, 0.0, 3.8, reveal=0.3) for s in (3.0, 6.9)]
    show = sh.opening(0, 11.6, 4.0, 0.6, 2.8, reveal=0.25)
    side = [sh.opening(1, s, 2.2, 2.2, 1.4, reveal=0.2) for s in (2.0, 5.5)]
    sh.build(g, lambda k, s, z: (REN, (0.95, 0.94, 0.92)) if z > 0.5 else (REN, (0.5, 0.55, 0.5)), zsplit=[0.5, 4.3, 4.6], uvoff=(rng.uniform(0, 2), 0),
             shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 1.4, 0), 1), cell=2.0)
    pt.band(g, sh, 4.3, 0.12, 0.05, REN, (0.3, 0.42, 0.34), walls=(0, 1, 2, 3))
    for i, f in enumerate(bays):
        g.push(f)
        if i == 0:
            # open: folding doors pushed back, the workshop dark inside, a car up on the ramp
            g.add([(-1.7, 6.5, -0.05), (1.7, 6.5, -0.05), (1.7, 6.5, 3.8), (-1.7, 6.5, 3.8), (-1.7, 0.3, -0.05), (1.7, 0.3, -0.05), (1.7, 0.3, 3.8), (-1.7, 0.3, 3.8)],
                  [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", (0.04, 0.04, 0.038))
            for sx in (-1, 1):
                for k in range(3):
                    g.box((sx * (1.7 - 0.12 * k) - 0.05, 0.3 + k * 0.1, 0.05), (sx * (1.7 - 0.12 * k) + 0.05, 0.62 + k * 0.1, 3.75), "m_paint",
                          jit(srgb("#2E4A3A"), rng, 0.05))
            g.box((-1.1, 2.0, 0.0), (-0.75, 5.5, 0.7), "m_iron", srgb("#3A3C3A"))
            g.box((0.75, 2.0, 0.0), (1.1, 5.5, 0.7), "m_iron", srgb("#3A3C3A"))
            g.box((-0.9, 2.4, 0.7), (0.9, 5.2, 1.5), "m_paint", jit(srgb("#1E2420"), rng, 0.05), bevel=True)
            g.box((-0.8, 3.0, 1.5), (0.8, 4.6, 2.05), "m_paint", jit(srgb("#1E2420"), rng, 0.05), bevel=True)
        else:
            nb = 6
            for k in range(nb):
                a, b = -1.7 + 3.4 * k / nb, -1.7 + 3.4 * (k + 1) / nb
                g.box((a + 0.01, 0.06, 0.02), (b - 0.01, 0.12, 3.75), "m_paint", jit(srgb("#2E4A3A"), rng, 0.06))
                g.quad((a + 0.08, 0.055, 2.6), (b - 0.08, 0.055, 2.6), (b - 0.08, 0.055, 3.5), (a + 0.08, 0.055, 3.5), "glass_window")
        g.pop()
    g.push(show)
    tk.ribbon(g, 4.0, 2.8, rng, bay=1.0, frame=srgb("#2A2C2A"), slot="m_iron", depth=3.5, sill=True, sill_slot=REN, tone=0.08, blinds=0.0)
    g.pop()
    for f in side:
        g.push(f)
        tk.ribbon(g, 2.2, 1.4, rng, bay=0.55, frame=srgb("#2A2C2A"), slot="m_iron", depth=1.5, sill=True, sill_slot=REN)
        g.pop()
    tk.flat_roof(g, x0, y0, x1, y1, zt, rng, parapet=0.5, wall=0.22, parapet_slot=REN, parapet_col=(0.94, 0.93, 0.9), coping=REN, coping_col=(0.86, 0.85, 0.82),
                 surface="m_paving_gravel", col=(0.4, 0.4, 0.39), puddles=1, seed=seed + 1)
    # the tower over the showroom corner: stepped, with fins and a blank name panel
    tx0, tx1, ty0, ty1 = x1 - 3.0, x1, y0, y0 + 2.6
    for i, (zz, inset) in enumerate(((zt + 2.2, 0.0), (zt + 3.4, 0.35), (zt + 4.2, 0.7))):
        z0 = zt if i == 0 else ((zt + 2.2, zt + 3.4)[i - 1])
        g.box((tx0 + inset, ty0 + inset * 0.6, z0 - 0.3), (tx1 - inset, ty1 - inset * 0.6, zz), REN, (0.96, 0.95, 0.93), bevel=True, uvoff=(rng.uniform(0, 2), 0))
    for fx in (tx0 + 0.6, (tx0 + tx1) / 2, tx1 - 0.6):
        g.box((fx - 0.08, ty0 - 0.35, zt - 0.8), (fx + 0.08, ty0 + 0.1, zt + 2.0), REN, (0.95, 0.94, 0.92), bevel=True)
    g.box((tx0 + 0.3, ty0 - 0.05, zt + 0.6), (tx1 - 0.3, ty0 + 0.02, zt + 1.8), "m_paint", jit(srgb("#2E4A3A"), rng, 0.04))
    for zz in (zt + 0.75, zt + 1.65):
        g.box((tx0 + 0.4, ty0 - 0.08, zz - 0.02), (tx1 - 0.4, ty0 - 0.04, zz + 0.02), "emit_neon", (1, 1, 1))
    # the forecourt: concrete, the pump island, two pumps in company colours, an air and water stand, an oil cabinet
    pad = tk.lane(g, -7.45, -7.45, 7.45, y0 + 0.1, rng, slot="m_paving_slab", col=(0.82, 0.81, 0.78), z=0.1, seed=seed + 2, puddles=2)
    z = pad.height(1.0, -4.6)
    g.box((-1.6, -5.2, z - 0.1), (3.6, -4.0, z + 0.18), "m_stone_concrete", (0.86, 0.86, 0.84), bevel=True)
    petrol_pump(g, -0.6, -4.6, z + 0.18, rng, jit(srgb("#A8302A"), rng, 0.04))
    petrol_pump(g, 1.0, -4.6, z + 0.18, rng, jit(srgb("#C8B040"), rng, 0.04))
    petrol_pump(g, 2.6, -4.6, z + 0.18, rng, jit(srgb("#2E5A3A"), rng, 0.04))
    g.lathe([(0.0, 0.0), (0.1, 0.0), (0.08, 1.2), (0.14, 1.25), (0.14, 1.5), (0.0, 1.55)], 10, "m_paint", jit(srgb("#3A5A7A"), rng, 0.05), center=(5.5, -2.0, pad.height(5.5, -2.0)))
    g.box((-6.2, -2.2, pad.height(-6, -2) - 0.05), (-5.4, -1.6, 1.1), "m_paint", jit(srgb("#7A2A22"), rng, 0.05), bevel=True)
    for k in range(5):
        x, y = rng.uniform(-5, 6), rng.uniform(-6.5, -2.0)
        r = rng.uniform(0.2, 0.6)
        g.add([(x + r * math.cos(a), y + r * 0.7 * math.sin(a), pad.height(x, y) + 0.008) for a in np.linspace(0, 2 * math.pi, 9, endpoint=False)], [tuple(range(9))],
              "m_matte", (0.1, 0.1, 0.1))
    g.anchor("door", (-4.0, y0 - 1.0, 0.0))
    g.anchor("light_neon_sign", ((tx0 + tx1) / 2, ty0 - 0.1, zt + 1.2))
    return {"main": g, "parts": [], "age": 0.4}


def build_factory(seed=1936):
    """factory_1935_a: the deco works by the bypass on 6 x 4 tiles: a white rendered office front with horizontal bands
    of steel windows, curved ends and a central tower with fins and a flagpole; behind it, the brick production sheds
    under north-light sawtooth roofs (glazing to the north, slate to the south); a boiler house and a round chimney of
    30 m; a loading yard on the east with a dock."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    # the office front
    ox0, ox1, oy0, oy1, oz = -19.0, 19.0, -14.0, -8.2, 8.0
    osh = pt.Shell(ox0, oy0, ox1, oy1, -0.2, oz + 0.7)
    bands = [osh.opening(0, (ox1 - ox0) / 2, ox1 - ox0 - 2.0, z, 1.4, reveal=0.25) for z in (1.0, 4.6)]
    door = osh.opening(0, (ox1 - ox0) / 2, 3.2, 0.0, 3.2, reveal=0.5)
    osh.openings = [o for o in osh.openings if not (o["z0"] == 1.0)]
    left_band = osh.opening(0, (ox1 - ox0) / 4 - 0.5, (ox1 - ox0) / 2 - 3.0, 1.0, 1.4, reveal=0.25)
    right_band = osh.opening(0, 3 * (ox1 - ox0) / 4 + 0.5, (ox1 - ox0) / 2 - 3.0, 1.0, 1.4, reveal=0.25)
    osh.build(g, lambda k, s, z: (REN, (0.94, 0.93, 0.9)) if z > 0.6 else (REN, (0.4, 0.46, 0.42)), zsplit=[0.6, 3.2, 3.6, 7.0],
              uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.82 + 0.18 * min(max(v[2] / 1.4, 0), 1), cell=2.0)
    for zb in (3.2, 6.4):
        pt.band(g, osh, zb, 0.12, 0.08, REN, (0.86, 0.85, 0.82), walls=(0, 1, 3))
    for f, w in ((bands[1], ox1 - ox0 - 2.0), (left_band, (ox1 - ox0) / 2 - 3.0), (right_band, (ox1 - ox0) / 2 - 3.0)):
        g.push(f)
        tk.ribbon(g, w, 1.4, rng, bay=0.6, frame=srgb("#2E4A3A"), slot="m_paint", depth=3.0, sill=True, sill_slot=REN, blinds=0.3)
        g.pop()
    g.push(door)
    tk.ribbon(g, 3.2, 3.2, rng, bay=0.8, frame=BRONZE, slot="m_brass", depth=4.0, sill=False, blinds=0.0, tone=0.08)
    g.pop()
    # curved ends: half-round drums at both ends of the office front
    for sx, (a0, a1) in ((-1, (90.0, 270.0)), (1, (-90.0, 90.0))):
        cx = ox0 if sx < 0 else ox1
        cy, r = (oy0 + oy1) / 2, (oy1 - oy0) / 2
        drum(g, cx, cy, r, a0, a1, [(-0.2, 1.0, "render"), (1.0, 2.4, "glass"), (2.4, 4.6, "render"), (4.6, 6.0, "glass"), (6.0, oz + 0.7, "render")], rng, segs=16)
        g.lathe([(0.0, oz), (r - 0.2, oz)], 16, "m_paving_gravel", (0.45, 0.45, 0.44), center=(cx, cy, 0.0), arc=(a0, a1), cap_ends=False)
        g.lathe([(r - 0.2, oz + 0.7), (r + 0.06, oz + 0.7), (r + 0.06, oz + 0.8), (r - 0.2, oz + 0.8)], 16, REN, (0.86, 0.85, 0.82), center=(cx, cy, 0.0), arc=(a0, a1),
                cap_ends=False)
    tk.flat_roof(g, ox0, oy0, ox1, oy1, oz, rng, parapet=0.7, wall=0.25, parapet_slot=REN, parapet_col=(0.94, 0.93, 0.9), coping=REN, coping_col=(0.86, 0.85, 0.82),
                 surface="m_paving_gravel", col=(0.45, 0.45, 0.44), puddles=2, seed=seed + 1, edges=(0, 2), ext=False)
    # the tower: a tall slab over the door with fins and a flagpole
    tx0, tx1 = -2.6, 2.6
    uo = (rng.uniform(0, 2), 0)
    g.box((tx0, oy0 - 0.4, 3.5), (tx1, oy0 + 3.4, 14.5), REN, (0.96, 0.95, 0.93), bevel=True, uvoff=uo)
    for (xa, xb) in ((tx0, -1.6), (1.6, tx1)):        # the entrance through the tower's foot: piers, a lintel, two steps
        g.box((xa, oy0 - 0.4, -0.2), (xb, oy0 + 0.05, 3.5), REN, (0.96, 0.95, 0.93), bevel=True, uvoff=uo)
    g.box((-1.6, oy0 - 0.4, 3.2), (1.6, oy0 + 0.05, 3.5), REN, (0.9, 0.89, 0.86), bevel=True, uvoff=uo)
    g.box((-2.2, oy0 - 1.3, -0.1), (2.2, oy0 - 0.4, 0.12), "m_stone_concrete", (0.8, 0.8, 0.78), bevel=True)
    g.box((-2.0, oy0 - 0.9, 0.1), (2.0, oy0 - 0.4, 0.24), "m_stone_concrete", (0.82, 0.82, 0.8), bevel=True)
    g.box((tx0 - 0.1, oy0 - 0.5, 14.5), (tx1 + 0.1, oy0 + 3.5, 14.65), REN, (0.86, 0.85, 0.82), bevel=True)
    for fx in (-1.8, -0.9, 0.0, 0.9, 1.8):
        g.box((fx - 0.1, oy0 - 0.75, 3.6), (fx + 0.1, oy0 - 0.35, 13.6 - abs(fx) * 0.8), REN, (0.95, 0.94, 0.92), bevel=True)
    g.box((-2.0, oy0 - 0.42, 12.4), (2.0, oy0 - 0.38, 13.6), "m_paint", jit(srgb("#2E4A3A"), rng, 0.04))
    g.beam((0.0, oy0 + 1.5, 14.6), (0.0, oy0 + 1.5, 20.0), 0.05, 0.05, "m_iron", srgb("#D0D0CC"), up=(1, 0, 0), taper=0.5)
    g.box((-2.8, oy0 - 1.35, 3.3), (2.8, oy0 - 0.4, 3.5), REN, (0.94, 0.93, 0.9), bevel=True)
    g.anchor("door", (0.0, oy0 - 1.6, 0.0))
    # the sheds: brick walls, sawtooth roofs facing north, gable ends with their profile
    sx0, sx1, sy0, sy1, sz = -22.5, 15.0, oy1, 14.6, 5.2
    ssh = pt.Shell(sx0, sy0, sx1, sy1, -0.2, sz)
    sw_ = [ssh.opening(k, s, 2.6, 1.4, 2.6, reveal=0.3) for k in (1, 3) for s in np.arange(2.5, sy1 - sy0 - 1.0, 4.6)]
    ssh.build(g, ("m_brick_red", (0.82, 0.74, 0.68)), zsplit=[0.6], uvoff=(rng.uniform(0, 2), 0),
              shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 1.4, 0), 1), cell=2.5)
    for f in sw_:
        g.push(f)
        tk.ribbon(g, 2.6, 2.6, rng, bay=0.65, frame=srgb("#2A2C2A"), slot="m_iron", depth=2.0, sill=True, sill_slot="m_ashlar_trim", blinds=0.0)
        g.pop()
    nbay = 4
    D = (sy1 - sy0) / nbay
    th = 60.0
    hz = D * 0.55 * math.tan(math.radians(25))
    for i in range(nbay):
        ya = sy0 + i * D
        yb_ = ya + D
        ypk = ya + D * 0.72              # the peak: glazing drops steeply to the north (+Y)
        zpk = sz + 2.6
        # the slated south slope
        nsl = 7
        for k in range(nsl):
            y_a = ya + (ypk - ya) * k / nsl
            y_b = ya + (ypk - ya) * (k + 1.3) / nsl
            z_a = sz + (zpk - sz) * k / nsl
            z_b = sz + (zpk - sz) * min((k + 1.3) / nsl, 1.0)
            y_b = min(y_b, ypk)
            g.add([(sx0 - 0.15, y_a, z_a + 0.015), (sx1 + 0.15, y_a, z_a + 0.015), (sx1 + 0.15, y_b, z_b), (sx0 - 0.15, y_b, z_b)], [(0, 1, 2, 3)], "m_roof_slate", jit((0.8, 0.8, 0.84), rng, 0.05), uv=[(0, 0), (sx1 - sx0, 0), (sx1 - sx0, 0.4), (0, 0.4)], uvoff=(rng.uniform(0, 1), 0))
        # the north light: glazing in a steel frame from the peak down to the gutter
        g.add([(sx0, ypk, zpk), (sx1, ypk, zpk), (sx1, yb_ - 0.15, sz + 0.1), (sx0, yb_ - 0.15, sz + 0.1)], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
        for x in np.arange(sx0, sx1 + 0.01, 1.2):
            g.beam((x, ypk, zpk + 0.02), (x, yb_ - 0.15, sz + 0.12), 0.05, 0.05, "m_iron", srgb("#2A2C2A"), up=(0, 0.6, 0.8))
        g.box((sx0 - 0.15, yb_ - 0.25, sz - 0.05), (sx1 + 0.15, yb_ + 0.05, sz + 0.15), "m_iron", ik.IRON)
        g.beam((sx0 - 0.15, ypk, zpk + 0.04), (sx1 + 0.15, ypk, zpk + 0.04), 0.12, 0.08, "m_roof_slate_plain", (0.7, 0.7, 0.74), up=Z)
        # the dark inside under the glass
        g.add([(sx0 + 0.2, yb_ - 0.3, sz - 0.6), (sx1 - 0.2, yb_ - 0.3, sz - 0.6), (sx1 - 0.2, ya + 0.3, sz - 0.6), (sx0 + 0.2, ya + 0.3, sz - 0.6)], [(0, 1, 2, 3)],
              "nosnow_interior", (0.06, 0.06, 0.055))
        # the gable ends follow the sawtooth
        for xg, sgn in ((sx0, -1), (sx1, 1)):
            pts = [(xg, ya, sz), (xg, yb_, sz), (xg, ypk, zpk)]
            if sgn < 0:
                pts = pts[::-1]
            g.add(pts, [(0, 1, 2)], "m_brick_red", (0.82, 0.74, 0.68), uv=[(p[1], p[2]) for p in pts])
    # boiler house and chimney at the back east, the loading yard and dock
    bx0, bx1, by0, by1 = 15.0, 22.8, 6.0, 14.6
    br = rf.ridge_piece(bx0, bx1, by0, by1, 5.0, 30.0, "y", (0.0, 0.0), oh=0.25, verge=(0.2, 0.2), verge_kind=("plain", "plain"), seed=seed + 3)
    bsh = pt.Shell(bx0, by0, bx1, by1, -0.2, br.z_ridge)
    bd = bsh.opening(0, 2.0, 2.2, 0.0, 2.8, reveal=0.3)
    bsh.build(g, ("m_brick_red", (0.8, 0.72, 0.66)), clip=br.wall_clip(), zsplit=[5.0], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.75 + 0.25 * min(max(v[2] / 1.4, 0), 1),
              cell=2.0)
    g.push(bd)
    import more
    more._big_door(g, 2.2, 2.8, rng, (0.5, 0.48, 0.45), open_deg=(0, 80))
    g.pop()
    rf.build(g, [br], rf.style("slate", (0.78, 0.78, 0.82), var=0.2), seed=seed + 3)
    ik.round_chimney(g, 19.5, 3.0, 0.0, 30.0, 0.95, 0.65, rng, name="chimney_a", plinth=3.0, plinth_w=2.3)
    pad = tk.lane(g, -23.45, -15.45, 23.45, -13.95, rng, slot="m_paving_slab", col=(0.84, 0.83, 0.8), z=0.1, seed=seed + 4, puddles=1)
    tk.lane(g, 15.05, -8.15, 23.45, 5.95, rng, slot="m_stone_concrete", col=(0.78, 0.78, 0.76), z=0.1, seed=seed + 5, puddles=2)
    g.box((15.0, -6.0, -0.1), (16.6, 4.0, 1.2), "m_stone_concrete", (0.8, 0.8, 0.78), bevel=True)
    g.anchor("loading_a", (17.5, -1.0, 0.0))
    return {"main": g, "parts": [], "age": 0.45}
