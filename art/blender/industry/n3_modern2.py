"""Night 3: the modern variants of two of the 1905 industries, so a county of the 1960s on no longer shows Edwardian ones.

    industry_farm_1970_a        an arable farm yard of about 1970: an open-fronted portal barn full of big square bales, a
                                clad grain store, two galvanised grain bins on an elevator leg, a dryer, a tractor and its
                                grain trailer by the intake pit, a diesel tank on its stand, a concrete yard gone to mud
    industry_flour_mill_1960_a  a flour mill of about 1960: a cluster of slipformed concrete silos with a head house, an
                                elevator tower over a lorry intake under a canopy, a seven-storey concrete-framed mill block
                                in brick with ribbon windows, a bagging dock under a canopy, a cyclone and ducts on the roof,
                                its canopies and yard pale with flour dust

Both on 2 x 2 tiles (core 3's footprints), front (-Y) the road side and the gate, origin at the middle of the footprint
on the levelled yard (z = 0). Built on the industry kit (ik), the town kit (tk), the village kit and the night-3 kits
(n3_steel, n3_wood, n3_oil)."""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf
import n3_steel as S
import n3_wood as W
import n3_oil as O

# ---------------------------------------------------------------- slots

# galvanised sheet of the grain bins and the dryer: the night's aluminium cladding photograph levelled to dull zinc (plain grime)
ik.slot("m_galv_bin", tex="industry_pipe_cladding", tile=2.4, rough=(0.5, -0.05, 0.04), flat=srgb("#9EA19E"), normal=0.6, mean="#A2A5A2", sat=0.05)
# loose grain in a trailer, spilt at the intake: the sawdust photograph, levelled to wheat
ik.slot("m_grain_bulk", tex="industry_sawdust_ground", tile=1.4, rough=(0.95, -0.03, 0.02), flat=srgb("#B89552"), normal=0.6, mean="#B89552", sat=0.6)
# the barn's and the store's profiled sheet (the same photograph as the works, its own name so its tint carries the colour)
ik.slot("m_clad_farm", tex="industry_cladding_profiled", tile=3.0, rough=(0.55, -0.05, 0.04), flat=srgb("#7E8677"), normal=0.9, mean="#8A8C88", sat=0.12)

GALV = srgb("#A6A9A6")
DARK = srgb("#262624")
STRAW = (1.0, 0.94, 0.74)
MUD = srgb("#5A4A38")

_N = (" Front (-Y) is the gate and the road side. Origin at the middle of the footprint on the levelled yard (z = 0). Vertex colour "
      "RGB is the tint and must multiply base colour. The yard's own ground is part of the mesh and covers the whole footprint a few cm "
      "proud, its rim sunk below z = 0; puddles are flat sheets on slot glass_water_puddle set into hollows of it. Stock places "
      "(pile_<cargo>_<n>) are clear level yard, each the centre of one short load (3.2 m along Y x 2.2 m), the load laid along Y.")


def blot(g, rng, zfn, cx, cy, rx, ry, slot, col, dz=0.008, k=14):
    """An irregular patch lying on the yard (mud, spilt grain, flour), following the ground's height."""
    pts = []
    for i in range(k):
        a = 2 * math.pi * i / k
        rr = rng.uniform(0.65, 1.1)
        x, y = cx + rx * rr * math.cos(a), cy + ry * rr * math.sin(a)
        pts.append((x, y, zfn(x, y) + dz))
    g.add(pts, [tuple(range(k))], slot, col)


def two_sided(g, pts, slot, col, under="nosnow_under", ucol=(0.3, 0.3, 0.29), off=0.04, uv=None):
    """A sheet seen from both sides: the face as given, a face under it (off below along its normal) wound the other way."""
    P = np.asarray(pts, float)
    n = np.cross(P[1] - P[0], P[2] - P[1])
    n /= np.linalg.norm(n)
    g.add(P, [tuple(range(len(P)))], slot, col, uv=uv)
    g.add(P[::-1] - n * off, [tuple(range(len(P)))], under, ucol)


def intake_grate(g, rng, zfn, gx, gy, hx, hy, pitch=0.19, sides=(0, 1, 3)):
    """A tipping grate over an intake pit: a steel frame set a lip proud of the yard's highest point under it, bars across
    it, and grain spilt round its edges (sides: 0 = -Y, 1 = +X, 3 = -X) but never over the grate itself."""
    zz = [zfn(gx + hx * u, gy + hy * v) for u in np.linspace(-1, 1, 7) for v in np.linspace(-1, 1, 7)]
    zt = max(zz) + 0.012
    g.box((gx - hx, gy - hy, min(zz) - 0.03), (gx + hx, gy + hy, zt), "m_iron", DARK)
    nb = int((2 * hx - 0.1) / pitch)
    for k in range(nb + 1):
        x = gx - hx + 0.05 + k * (2 * hx - 0.1) / nb
        g.box((x - 0.025, gy - hy + 0.04, zt), (x + 0.025, gy + hy - 0.04, zt + 0.02), "m_iron", jit(srgb("#4A4844"), rng, 0.05), skip=("z0",))
    col = jit((1.0, 0.95, 0.85), rng, 0.04)
    nblot = 0
    for side in sides:
        for _ in range(2 if side == 0 else 1):
            nblot += 1
            if side == 0:
                rx, ry = rng.uniform(0.35, 0.7), rng.uniform(0.16, 0.3)
                cx, cy = gx + rng.uniform(-0.7, 0.7) * hx, gy - hy - ry * 1.12 - 0.03
            else:
                rx, ry = rng.uniform(0.14, 0.26), rng.uniform(0.3, 0.6)
                cx, cy = gx + (1 if side == 1 else -1) * (hx + rx * 1.12 + 0.03), gy + rng.uniform(-0.6, 0.3) * hy
            blot(g, rng, zfn, cx, cy, rx, ry, "m_grain_bulk", col, dz=0.008 + 0.003 * nblot, k=10)


TWINE = srgb("#C4562E")                                       # polypropylene baler twine


def bale_outline(w, h, rc, n=3):
    """A big bale's cross-section: a rectangle w x h standing on z = 0 with its long edges rounded (radius rc), CCW."""
    out = []
    for (cx, cz, a0) in ((w / 2 - rc, rc, -90), (w / 2 - rc, h - rc, 0), (-w / 2 + rc, h - rc, 90), (-w / 2 + rc, rc, 180)):
        for i in range(n):
            a = math.radians(a0 + 90 * i / (n - 1))
            out.append((cx + rc * math.cos(a), cz + rc * math.sin(a)))
    return out


def streak(g, c, t, n, hw, L, cols, slot="m_stone_concrete", rows=(0.0, 0.35, 0.7, 1.0), taper=(1.0, 0.85, 0.5, 0.12)):
    """A rain streak hanging down a flat face from c (its top middle): t along the face, n out of it; hw half-wide at
    the top, L long, tapering, fading through cols (one per band, darkest first)."""
    c, t, n = np.asarray(c, float), np.asarray(t, float), np.asarray(n, float)
    P = [(c - Z * L * f - t * hw * w, c - Z * L * f + t * hw * w) for f, w in zip(rows, taper)]
    for i in range(len(rows) - 1):
        q = [P[i][0], P[i][1], P[i + 1][1], P[i + 1][0]]
        if np.dot(np.cross(q[1] - q[0], q[2] - q[1]), n) < 0:
            q = q[::-1]
        g.add(q, [(0, 1, 2, 3)], slot, cols[min(i, len(cols) - 1)])


def cyl_streak(g, x, y, r, a, hw, ztop, L, cols, slot="m_stone_concrete"):
    """A rain streak down a cylinder at angle a (radians), r its radius out from the axis (just proud of the wall)."""
    rows, taper = (0.0, 0.35, 0.7, 1.0), (1.0, 0.85, 0.5, 0.12)
    ring = []
    for f, w in zip(rows, taper):
        da = hw * w / r
        ring.append([np.array((x + r * math.cos(a + k * da), y + r * math.sin(a + k * da), ztop - L * f)) for k in (-1, 0, 1)])
    for i in range(len(rows) - 1):
        for j in range(2):
            q = [ring[i][j], ring[i][j + 1], ring[i + 1][j + 1], ring[i + 1][j]]
            # outward: (q1 - q0) runs with the angle, (q2 - q1) runs down, their cross points in
            g.add(q[::-1], [(0, 1, 2, 3)], slot, cols[min(i, len(cols) - 1)])


# ================================================================ the farm of 1970

def bale_barn(g, rng, x0, x1, y0, y1, ze, pitch, col):
    """An open-fronted portal-frame barn: steel stanchions and rafters, a block plinth, profiled sheet above it on the back
    and both gables, the front open under the eaves; a roof of profiled sheet with roof light strips, its underside dark."""
    plinth = 1.6
    blk = (0.8, 0.8, 0.78)
    t = 0.2
    # plinth and cladding: thin double-faced walls on the back and both gables
    g.box((x0, y1 - t, -0.1), (x1, y1, plinth), "m_stone_precast", blk)
    for xa in (x0, x1 - t):
        g.box((xa, y0, -0.1), (xa + t, y1 - t, plinth), "m_stone_precast", blk)
    ccol = jit(col, rng, 0.03)
    g.box((x0 + 0.05, y1 - 0.06, plinth), (x1 - 0.05, y1 - 0.02, ze), "m_clad_farm", ccol)
    for xa in (x0 + 0.02, x1 - 0.06):
        g.box((xa, y0 + 0.05, plinth), (xa + 0.04, y1 - 0.06, ze), "m_clad_farm", ccol)
    th = math.radians(pitch)
    ym = (y0 + y1) / 2
    zr = ze + (ym - y0) * math.tan(th)
    for xa in (x0 + 0.02, x1 - 0.06):                      # the gables over the eaves, both faces
        tri = [(xa, y0 + 0.05, ze), (xa, y1 - 0.05, ze), (xa, ym, zr - 0.05)]
        tri2 = [(xa + 0.04, y1 - 0.05, ze), (xa + 0.04, y0 + 0.05, ze), (xa + 0.04, ym, zr - 0.05)]
        g.add(tri, [(0, 1, 2)], "m_clad_farm", ccol)
        g.add(tri2, [(0, 1, 2)], "m_clad_farm", ccol)
    g.box((x0, y1 - 0.25, plinth - 0.02), (x1, y1 + 0.03, plinth + 0.05), "m_alu", tk.ALU_DARK)   # flashing over the plinth
    # the portal frames: stanchions front and back, rafters up to the ridge, a valance board along the open front
    steel = jit(srgb("#4E5A52"), rng, 0.05)
    nb = 3
    for i in range(nb + 1):
        x = x0 + 0.3 + (x1 - x0 - 0.6) * i / nb
        for (y, s) in ((y0 + 0.16, 1), (y1 - 0.34, -1)):
            g.box((x - 0.1, y - 0.12, 0.0), (x + 0.1, y + 0.12, ze), "m_iron", steel)
            g.box((x - 0.2, y - 0.2, -0.05), (x + 0.2, y + 0.2, 0.25), "m_stone_concrete", (0.7, 0.7, 0.68))     # the stanchion's pad
        g.beam((x, y0 + 0.16, ze - 0.2), (x, ym, zr - 0.22), 0.18, 0.3, "m_iron", steel, up=Z)      # under the sheet, never through it
        g.beam((x, y1 - 0.34, ze - 0.2), (x, ym, zr - 0.22), 0.18, 0.3, "m_iron", steel, up=Z)
    g.box((x0, y0 - 0.06, ze - 0.55), (x1, y0 + 0.02, ze + 0.05), "m_clad_farm", ccol)
    g.box((x0, y0 + 0.02, ze - 0.55), (x1, y0 + 0.05, ze + 0.05), "nosnow_under", (0.3, 0.3, 0.29))
    for (yy, zz) in ((y0 + 0.16, ze - 0.2), (y1 - 0.34, ze - 0.2)):              # eaves beams
        g.beam((x0, yy, zz), (x1, yy, zz), 0.15, 0.3, "m_iron", steel, up=Z)
    # the roof, both slopes, ribs down the slope, roof light strips, gutters and a ridge capping
    rc = jit((0.8, 0.82, 0.82), rng, 0.03)
    oh = 0.25
    ze_ = ze - oh * math.tan(th)
    for sgn in (-1, 1):
        ye = (y0 - oh) if sgn < 0 else (y1 + oh)
        L = math.hypot(ym - ye, zr - ze_)
        pts = [(x0 - 0.15, ye, ze_ + 0.06), (x1 + 0.15, ye, ze_ + 0.06), (x1 + 0.15, ym, zr + 0.06), (x0 - 0.15, ym, zr + 0.06)]
        uv = [(0, 0), (x1 - x0 + 0.3, 0), (x1 - x0 + 0.3, L), (0, L)]
        if sgn > 0:
            pts = [pts[1], pts[0], pts[3], pts[2]]
            uv = [(x1 - x0 + 0.3, 0), (0, 0), (0, L), (x1 - x0 + 0.3, L)]
        two_sided(g, pts, "m_clad_farm", rc, uv=uv)
        for i in range(3):
            xa = x0 + (i + 0.5) * (x1 - x0) / 3 - 0.8
            for f0, f1 in ((0.3, 0.45), (0.65, 0.8)):
                q = [(xa, ye + (ym - ye) * f, ze_ + 0.09 + (zr - ze_) * f) for f in (f0,)] + [(xa + 1.6, ye + (ym - ye) * f0, ze_ + 0.09 + (zr - ze_) * f0)] + \
                    [(xa + 1.6, ye + (ym - ye) * f1, ze_ + 0.09 + (zr - ze_) * f1), (xa, ye + (ym - ye) * f1, ze_ + 0.09 + (zr - ze_) * f1)]
                if sgn > 0:
                    q = [q[1], q[0], q[3], q[2]]
                g.add(q, [(0, 1, 2, 3)], "m_matte", jit(srgb("#9EA397"), rng, 0.05))
        g.beam((x0 - 0.15, ye, ze_ - 0.04), (x1 + 0.15, ye, ze_ - 0.04), 0.16, 0.14, "m_alu", tk.ALU_DARK, up=Z)
    g.beam((x0 - 0.15, ym, zr + 0.12), (x1 + 0.15, ym, zr + 0.12), 0.45, 0.06, "m_alu", jit(rc, rng, 0.03), up=Z)
    for x in (x0 + 0.25, x1 - 0.25):
        g.beam((x, y1 + 0.12, -0.05), (x, y1 + 0.12, ze - 0.1), 0.09, 0.09, "m_alu", tk.ALU_DARK, up=(1, 0, 0))
    return zr


def bales(g, rng, x0, x1, y0, y1, heights_back, heights_front, z=0.12):
    """Big square bales (2.4 x 1.2 x 0.9 m), lengthwise along Y, in two rows deep and stacked to the given heights per
    column; the top layer's twine showing, the odd bale askew."""
    W_, L_, H_ = 1.2, 2.4, 0.9
    n = len(heights_back)
    gap = ((x1 - x0) - n * W_) / max(n, 1)
    for row, heights in ((1, heights_back), (0, heights_front)):
        ya = y1 - 0.55 - L_ if row else y1 - 0.55 - 2 * L_ - 0.16
        for i, hgt in enumerate(heights):
            xa = x0 + gap / 2 + i * (W_ + gap)
            for k in range(hgt):
                dx, dy = rng.uniform(-0.03, 0.03), rng.uniform(-0.04, 0.04)
                rz = rng.uniform(-2.0, 2.0) if k == hgt - 1 else 0.0
                zz = z + k * H_
                col = jit(STRAW, rng, 0.06) if k else jit((0.82, 0.76, 0.6), rng, 0.06)       # the bottom bales damp and grey
                g.push(vg.translate(xa + W_ / 2 + dx, ya + L_ / 2 + dy, zz) @ vg.rot_z(rz))
                ht = H_ - 0.01
                g.push(vg.frame((0.0, -L_ / 2, 0.0), (-1, 0, 0), (0, 0, 1), (0, 1, 0)))       # outline across X-Z, run along Y
                g.prism(bale_outline(W_, ht, 0.085), 0.0, L_, "m_hay_straw", col)
                g.pop()
                tw = jit(TWINE, rng, 0.08)
                for tx in (-0.3, 0.3):                         # two twine bands: up the end, and over the top on the top bale
                    g.beam((tx, -L_ / 2 - 0.002, 0.05), (tx, -L_ / 2 - 0.002, ht + 0.004), 0.022, 0.012, "m_matte", tw, up=(0, -1, 0))
                    if k == hgt - 1:
                        g.beam((tx, -L_ / 2 - 0.006, ht + 0.002), (tx, L_ / 2 + 0.006, ht + 0.002), 0.022, 0.012, "m_matte", tw, up=Z)
                        g.beam((tx, L_ / 2 + 0.002, ht + 0.004), (tx, L_ / 2 + 0.002, ht - 0.5), 0.022, 0.012, "m_matte", tw, up=(0, 1, 0))
                g.pop()


def grain_bin(g, rng, x, y, r, h, ladder_ang=math.radians(225)):
    """A galvanised grain bin: a ring of corrugated sheet in courses with stiffeners up it, a shallow cone roof with its
    vent and a ring of roof ribs, an inspection door, a sweep auger's spout at the foot, a caged ladder, on a concrete base."""
    g.lathe([(r + 0.25, -0.1), (r + 0.25, 0.3), (0.0, 0.3)], 28, "m_stone_concrete", (0.74, 0.74, 0.72), center=(x, y, 0.0), cap_ends=False)
    nc = int(h / 0.82)
    for k in range(nc):
        za, zb = 0.3 + k * h / nc, 0.3 + (k + 1) * h / nc
        c = jit(GALV, rng, 0.035)
        g.lathe([(r, za), (r, zb)], 28, "m_galv_bin", c, center=(x, y, 0.0), cap_ends=False)
        g.lathe([(r + 0.012, zb - 0.025), (r + 0.03, zb - 0.01), (r + 0.03, zb + 0.01), (r + 0.012, zb + 0.025)], 28, "m_galv_bin", tuple(cc * 0.86 for cc in c),
                center=(x, y, 0.0), cap_ends=False)
    for k in range(14):                                     # vertical stiffeners
        a = 2 * math.pi * k / 14
        p = (x + (r + 0.03) * math.cos(a), y + (r + 0.03) * math.sin(a))
        g.beam((p[0], p[1], 0.3), (p[0], p[1], 0.3 + h), 0.07, 0.05, "m_galv_bin", jit(GALV, rng, 0.03), up=(math.cos(a), math.sin(a), 0))
    zt = 0.3 + h
    rise = r * 0.45
    g.lathe([(r + 0.12, zt - 0.05), (r * 0.25, zt + rise * 0.8), (0.32, zt + rise)], 28, "m_galv_bin", jit((0.9, 0.91, 0.9), rng, 0.03), center=(x, y, 0.0),
            cap_ends=False)
    for k in range(20):                                     # roof ribs
        a = 2 * math.pi * k / 20
        p0 = np.array([x + (r + 0.1) * math.cos(a), y + (r + 0.1) * math.sin(a), zt - 0.03])
        p1 = np.array([x + 0.35 * math.cos(a), y + 0.35 * math.sin(a), zt + rise + 0.02])
        g.beam(p0, p1, 0.04, 0.03, "m_galv_bin", jit(GALV, rng, 0.03), up=Z)
    g.lathe([(0.0, zt + rise - 0.02), (0.36, zt + rise - 0.02), (0.36, zt + rise + 0.35), (0.42, zt + rise + 0.4), (0.0, zt + rise + 0.62)], 12, "m_galv_bin",
            jit(GALV, rng, 0.04), center=(x, y, 0.0))
    # the inspection door and the spout at the foot, toward the yard
    a = ladder_ang + 0.6
    nx, ny = math.cos(a), math.sin(a)
    g.push(vg.frame((x + nx * (r + 0.02), y + ny * (r + 0.02), 0.6), (-ny, nx, 0), (nx, ny, 0)))
    g.box((-0.35, 0.0, 0.0), (0.35, 0.05, 0.8), "m_galv_bin", jit((0.78, 0.8, 0.78), rng, 0.04))
    g.box((-0.3, 0.05, 0.36), (-0.22, 0.09, 0.44), "m_iron", DARK)
    g.pop()
    a2 = ladder_ang - 0.7
    sx, sy = x + math.cos(a2) * (r + 0.05), y + math.sin(a2) * (r + 0.05)
    ik.pipe(g, [(sx, sy, 0.5), (sx + math.cos(a2) * 0.5, sy + math.sin(a2) * 0.5, 0.45), (sx + math.cos(a2) * 0.7, sy + math.sin(a2) * 0.7, 0.2)], 0.1,
            jit(GALV, rng, 0.05), slot="m_galv_bin", segs=8)
    O.cage_ladder(g, x + math.cos(ladder_ang) * (r + 0.04), y + math.sin(ladder_ang) * (r + 0.04), ladder_ang, 0.4, zt + 0.1, rng, col=jit(GALV, rng, 0.04),
                  out=0.35)


def elevator_leg(g, rng, x, y, h, col):
    """A bucket elevator: twin casings from a boot in the intake pit to a head with its drive, a platform under it."""
    for dx in (-0.2, 0.2):
        g.box((x + dx - 0.16, y - 0.18, 0.0), (x + dx + 0.16, y + 0.18, h), "m_galv_bin", jit(col, rng, 0.03))
        for zz in np.arange(1.0, h, 2.4):                   # flanged joints
            g.box((x + dx - 0.19, y - 0.21, zz), (x + dx + 0.19, y + 0.21, zz + 0.05), "m_galv_bin", tuple(c * 0.85 for c in col))
    g.box((x - 0.5, y - 0.4, -0.1), (x + 0.5, y + 0.4, 0.9), "m_galv_bin", jit(col, rng, 0.03))               # the boot
    g.box((x - 0.55, y - 0.35, h), (x + 0.55, y + 0.35, h + 0.7), "m_galv_bin", jit(col, rng, 0.03))         # the head
    g.box((x + 0.55, y - 0.2, h + 0.1), (x + 0.95, y + 0.2, h + 0.5), "m_paint", jit(srgb("#3E5A8A"), rng, 0.06))   # motor
    g.box((x - 0.8, y - 0.65, h - 0.9), (x + 0.8, y + 0.65, h - 0.82), "m_iron", DARK)                       # platform
    O.railing(g, [(x - 0.8, y - 0.65), (x + 0.8, y - 0.65), (x + 0.8, y + 0.65), (x - 0.8, y + 0.65)], h - 0.82, rng, h=1.0, col=jit(GALV, rng, 0.04),
              post=0.8, closed=True)
    O.cage_ladder(g, x, y + 0.2, math.pi / 2, 0.9, h - 0.85, rng, col=jit(GALV, rng, 0.04), out=0.3)
    return np.array([x, y, h + 0.35])


def tractor(g, rng, x, y, z, rz, col):
    """A farm tractor of about 1970, its front to the local -Y: big lugged rear wheels under curved mudguards, small front
    wheels, the bonnet and grille, a safety cab with its glass, an exhaust stack, front weights, the drawbar behind."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    rim = jit(srgb("#C8B88A"), rng, 0.05)
    for sx in (-1, 1):
        W.tyre(g, (sx * 0.95, 0.55, 0.8), 0.8, 0.46, rng, axis="x", col=rim)
        W.tyre(g, (sx * 0.82, -1.75, 0.45), 0.45, 0.28, rng, axis="x", col=rim)
        g.push(vg.frame((sx * 0.95, 0.55, 0.8), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.9, -0.27), (0.9, 0.27)], 14, "m_paint", jit(col, rng, 0.04), arc=(15.0, 150.0), cap_ends=False)
        g.lathe([(0.9, 0.27), (0.9, -0.27)], 14, "nosnow_under", (0.15, 0.14, 0.13), arc=(15.0, 150.0), cap_ends=False)
        g.pop()
    g.box((-0.35, -2.2, 0.45), (0.35, 0.3, 0.95), "m_iron", DARK)                           # engine and transmission block
    W.chamfer_box(g, (-0.42, -2.35, 0.95), (0.42, -0.15, 1.5), "m_paint", jit(col, rng, 0.03), ch=0.1)
    g.box((-0.38, -2.4, 0.6), (0.38, -2.33, 1.42), "m_iron", DARK)                           # grille
    for k in range(6):
        g.box((-0.36, -2.43, 0.68 + k * 0.12), (0.36, -2.4, 0.72 + k * 0.12), "m_alu", jit(srgb("#8A8C88"), rng, 0.05))
    for k in range(5):                                       # front weights
        g.box((-0.5 + k * 0.2, -2.75, 0.55), (-0.32 + k * 0.2, -2.42, 0.85), "m_paint", jit(DARK, rng, 0.08))
    for sx in (-1, 1):                                       # headlights in the grille's corners
        g.box((sx * 0.28 - 0.07, -2.44, 1.2), (sx * 0.28 + 0.07, -2.4, 1.32), "m_alu", srgb("#D8D4C8"))
    W.machine_cab(g, -0.75, 0.75, -0.15, 1.25, 1.25, 2.75, jit(col, rng, 0.03), rng)
    g.box((-0.6, -0.05, 1.2), (0.6, 1.2, 1.3), "m_iron", DARK)
    g.lathe([(0.06, 1.5), (0.06, 2.85), (0.075, 2.9), (0.0, 2.9)], 8, "m_iron", DARK, center=(0.3, -0.75, 0.0))      # exhaust stack
    g.anchor("smoke_tractor", g.xf((0.3, -0.75, 2.95)))
    for sx in (-1, 1):                                       # steps
        g.box((sx * 0.8 - 0.12, 0.0, 0.45), (sx * 0.8 + 0.12, 0.35, 0.5), "m_zinc", srgb("#5A5C5C"))
    g.box((-0.12, 1.25, 0.45), (0.12, 1.75, 0.55), "m_iron", DARK)                         # drawbar
    for sx in (-1, 1):                                       # lift arms
        g.beam((sx * 0.35, 1.0, 0.8), (sx * 0.4, 1.6, 0.55), 0.06, 0.08, "m_iron", DARK, up=Z)
    g.pop()


def grain_trailer(g, rng, x, y, z, rz, col, load=True):
    """A tipping grain trailer of about 1970: a steel body with ribbed sides on a chassis over tandem axles, an A-frame
    drawbar to the hitch at the local -Y, the tipping ram under the front, a tailgate with its grain chute, a load of grain."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    y0, y1, hw = -2.0, 2.0, 1.12
    zf = 1.12
    for sx in (-1, 1):
        for wy in (0.9, 1.75):
            W.tyre(g, (sx * 0.98, wy, 0.42), 0.42, 0.3, rng, axis="x", col=jit(col, rng, 0.04))
        g.beam((sx * 0.6, y0, 0.78), (sx * 0.6, y1, 0.78), 0.12, 0.2, "m_iron", DARK, up=Z)
    g.beam((-0.6, y0 + 0.1, 0.78), (0.0, y0 - 1.0, 0.55), 0.1, 0.12, "m_iron", DARK, up=Z)       # drawbar
    g.beam((0.6, y0 + 0.1, 0.78), (0.0, y0 - 1.0, 0.55), 0.1, 0.12, "m_iron", DARK, up=Z)
    g.box((-0.1, y0 - 1.1, 0.48), (0.1, y0 - 0.9, 0.62), "m_iron", DARK)
    g.beam((0.0, y0 + 0.5, 0.85), (0.0, y0 + 0.9, zf - 0.05), 0.12, 0.12, "m_zinc", srgb("#8A8C8A"), up=(1, 0, 0))   # tipping ram
    c = jit(col, rng, 0.04)
    g.box((-hw, y0, zf - 0.12), (hw, y1, zf), "m_paint", c)
    side_h = 1.15
    for sx in (-1, 1):
        g.box((sx * hw - 0.03 * (sx > 0) - 0.0, y0, zf), (sx * hw + 0.03 * (sx < 0), y1, zf + side_h), "m_paint", c)
        g.box((sx * hw - 0.05, y0 - 0.02, zf + side_h - 0.06), (sx * hw + 0.05, y1 + 0.02, zf + side_h + 0.02), "m_paint", tuple(cc * 0.85 for cc in c))
        for yy in np.linspace(y0 + 0.3, y1 - 0.3, 6):          # pressed ribs outside
            xo = sx * (hw + 0.02)
            g.box((min(xo, xo + sx * 0.04), yy - 0.05, zf + 0.05), (max(xo, xo + sx * 0.04), yy + 0.05, zf + side_h - 0.08), "m_paint", c)
    g.box((-hw + 0.03, y0 - 0.03, zf), (hw - 0.03, y0 + 0.03, zf + side_h + 0.35), "m_paint", c)                 # the front board, higher
    g.box((-hw + 0.03, y1 - 0.03, zf), (hw - 0.03, y1 + 0.03, zf + side_h), "m_paint", c)                         # tailgate
    g.box((-0.2, y1 + 0.03, zf + 0.15), (0.2, y1 + 0.12, zf + 0.5), "m_iron", DARK)                 # its grain chute
    for sx in (-1, 1):
        g.box((sx * (hw - 0.15) - 0.06, y1 + 0.03, zf + side_h - 0.12), (sx * (hw - 0.15) + 0.06, y1 + 0.09, zf + side_h + 0.02), "m_iron", DARK)
    for k in range(5):                                       # mud up the body's lower edge and the chassis
        g.blob((rng.choice((-1, 1)) * (hw + 0.02), rng.uniform(y0, y1), zf + rng.uniform(0.0, 0.25)), (0.05, rng.uniform(0.2, 0.5), rng.uniform(0.08, 0.15)),
               "m_matte", jit(MUD, rng, 0.1), seed=rng.randrange(9999), detail=0, lump=0.3)
    if load:
        ik.load(g, -hw + 0.04, hw - 0.04, y0 + 0.04, y1 - 0.04, zf + side_h - 0.35, 0.55, "m_grain_bulk", jit((1.0, 0.95, 0.85), rng, 0.04), seed=rng.randrange(999),
                n=10, rough=0.08, p=1.4)
    g.pop()


def diesel_tank(g, rng, x, y, rz=0.0):
    """A farm diesel tank lying on a steel stand over a drip tray, its hose and nozzle hung on the end."""
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    col = jit(srgb("#3E5A3A"), rng, 0.06)
    for sx in (-0.65, 0.65):
        for sy in (-0.4, 0.4):
            g.box((sx - 0.04, sy - 0.04, 0.0), (sx + 0.04, sy + 0.04, 1.15), "m_iron", DARK)
        g.beam((sx, -0.45, 1.1), (sx, 0.45, 1.1), 0.06, 0.08, "m_iron", DARK, up=Z)
    g.box((-1.0, -0.6, 0.1), (1.0, 0.6, 0.22), "m_iron", jit(srgb("#4A4844"), rng, 0.05))
    g.push(vg.frame((0.0, 0.0, 1.62), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, -0.92), (0.4, -0.95), (0.5, -0.88), (0.5, 0.88), (0.4, 0.95), (0.0, 0.92)], 16, "m_paint", col)
    g.pop()
    g.lathe([(0.0, 2.1), (0.12, 2.1), (0.12, 2.22), (0.0, 2.24)], 8, "m_iron", DARK, center=(0.3, 0.0, 0.0))
    ik.rope(g, [(0.95, 0.1, 1.5), (1.1, 0.25, 1.0), (1.05, 0.3, 0.6), (1.02, 0.35, 1.1)], r=0.025, col=DARK)
    g.box((0.98, 0.3, 1.0), (1.06, 0.42, 1.2), "m_iron", srgb("#3A3A38"))
    g.pop()


def build_farm_modern(seed=1970):
    """industry_farm_1970_a: an arable farm yard of about 1970 on 2 x 2 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 7.45
    pad = ik.Pad(-E, E, -E, E, z=0.1, step=0.5, seed=seed, relief=0.025, water=(0.34, 0.3, 0.25))
    pad.hole(0.75, 2.75, 7.05, 7.0)                           # under the grain store
    for (cx, cy, rx, ry, d) in ((0.4, -6.4, 0.9, 0.5, 0.05), (2.6, -6.9, 0.6, 0.35, 0.04), (-1.2, -2.6, 0.7, 0.4, 0.04), (3.0, 0.4, 0.5, 0.35, 0.04)):
        pad.dip(cx, cy, rx, ry, d)
    for xr in (0.25, 2.15):                                   # the tractor's wheel tracks from the gate to the intake
        pad.rut((xr, -7.4), (xr, 0.5), hw=0.25, depth=0.025)

    def mud(X, Y):
        k = np.ones_like(X)
        for (cx, cy, rx, ry, a) in ((1.2, -5.5, 2.4, 2.6, 0.38), (1.2, -1.5, 1.8, 2.5, 0.25), (-1.5, 0.8, 1.6, 0.7, 0.2)):
            k = k * (1.0 - a * ik.smooth(1.0 - np.hypot((X - cx) / rx, (Y - cy) / ry)))
        return np.stack([k, k * 0.97, k * 0.92], 1)
    pad.tints.append(mud)
    pad.build(g, "m_stone_concrete", (0.82, 0.8, 0.76), var=0.2, wet=0.45)
    zf = pad.height
    for (cx, cy, rx, ry) in ((1.0, -6.6, 1.4, 0.7), (1.6, -3.4, 0.8, 1.6), (0.4, 0.3, 0.9, 0.6), (-1.0, -6.9, 0.9, 0.45)):   # mud trodden in
        blot(g, rng, zf, cx, cy, rx, ry, "m_paving_mud", jit((0.9, 0.86, 0.8), rng, 0.05), dz=0.016)
    S.tyre_marks(g, rng, [(1.2, -7.3), (1.2, -4.5), (1.3, -1.0), (1.4, 1.6)], zf, col=(0.26, 0.22, 0.18))
    # the open-fronted bale barn on the left, full of straw
    bx0, bx1, by0, by1 = -7.2, -0.3, 1.0, 7.1
    bale_barn(g, rng, bx0, bx1, by0, by1, 5.2, 12.0, (0.72, 0.84, 0.72))
    bales(g, rng, bx0 + 0.25, bx1 - 0.25, by0, by1, [4, 4, 4, 3, 3], [3, 4, 2, 1, 0], z=zf(-3.0, 4.0))
    ik.straw(g, -3.5, 0.6, 3.0, 0.6, rng, n=30, zfn=zf, col=srgb("#C8BA8C"))
    ik.straw(g, -3.0, 1.4, 2.6, 0.4, rng, n=20, zfn=zf, col=srgb("#BCAE80"))
    # the grain store: a clad shed, its roller door open on the dark, a personnel door
    S.clad_shed(g, rng, 0.75, 2.75, 7.05, 7.0, 5.4, 12.0, (0.86, 0.88, 0.86), ops=[(0, 3.4, 3.6, 4.2, "shutter_up"), (0, 5.75, 0.9, 2.1, "door")],
                dado=1.8, dado_slot="m_stone_precast", rooflights=2, seed=seed + 1)
    g.anchor("door", (3.9, 2.2, 0.0))
    # two galvanised bins, the elevator leg between the intake pit and their roofs, the dryer against the store
    bins = [(5.45, -1.1), (5.45, -4.95)]
    for (x, y) in bins:
        grain_bin(g, rng, x, y, 1.65, 5.6)
    ex, ey = 3.15, -3.0
    intake_grate(g, rng, zf, ex, ey, 0.75, 0.6, pitch=0.18, sides=(0, 3))         # the intake grate, grain spilt round it
    head = elevator_leg(g, rng, ex, ey + 0.95, 10.8, GALV)
    zt = 0.3 + 5.6 + 1.65 * 0.45 + 0.4
    for (x, y) in bins:                                       # the spouts from the head down to each bin's roof
        ik.pipe(g, [head + np.array([0.0, 0.0, 0.1]), np.array([x, y, zt + 0.3])], 0.11, jit(GALV, rng, 0.04), slot="m_galv_bin", segs=8)
    # the dryer: a tall galvanised column with louvred faces, its burner and fan at the foot, a duct into the store
    dx0, dx1, dy0, dy1 = 2.85, 4.25, 1.0, 2.35
    g.box((dx0, dy0, 0.0), (dx1, dy1, 0.4), "m_stone_concrete", (0.72, 0.72, 0.7))
    g.box((dx0 + 0.05, dy0 + 0.05, 0.4), (dx1 - 0.05, dy1 - 0.05, 7.2), "m_galv_bin", jit(GALV, rng, 0.03))
    for zz in np.arange(1.6, 6.9, 0.35):                      # louvres on the front and left faces
        g.beam((dx0 + 0.15, dy0 + 0.02, zz), (dx1 - 0.15, dy0 + 0.02, zz), 0.12, 0.03, "m_galv_bin", jit((0.7, 0.72, 0.7), rng, 0.04), up=(0, -0.7, 0.7))
        g.beam((dx0 + 0.02, dy0 + 0.15, zz), (dx0 + 0.02, dy1 - 0.15, zz), 0.12, 0.03, "m_galv_bin", jit((0.7, 0.72, 0.7), rng, 0.04), up=(-0.7, 0, 0.7))
    g.box((dx0 - 0.1, dy0 - 0.1, 7.2), (dx1 + 0.1, dy1 + 0.1, 7.45), "m_galv_bin", jit((0.84, 0.86, 0.84), rng, 0.03))
    g.box((dx0 - 0.1, dy0 - 0.6, 0.0), (dx0 + 1.0, dy0, 1.0), "m_paint", jit(srgb("#3E5A8A"), rng, 0.06))           # burner and fan
    ik.pipe(g, [(dx0 + 0.45, dy0 - 0.3, 1.0), (dx0 + 0.45, dy0 - 0.3, 1.5), (dx0 + 0.45, dy0 + 0.2, 1.6)], 0.28, jit(GALV, rng, 0.04), slot="m_galv_bin", segs=10)
    ik.pipe(g, [head + np.array([0.0, 0.3, 0.1]), np.array([(dx0 + dx1) / 2, (dy0 + dy1) / 2, 7.5])], 0.1, jit(GALV, rng, 0.04), slot="m_galv_bin", segs=8)
    ik.pipe(g, [(dx1 - 0.2, (dy0 + dy1) / 2, 1.2), (dx1 + 0.3, (dy0 + dy1) / 2, 1.2), (dx1 + 0.3, 2.75, 1.2)], 0.2, jit(GALV, rng, 0.04), slot="m_galv_bin", segs=8)
    g.anchor("steam_a", ((dx0 + dx1) / 2, (dy0 + dy1) / 2, 7.6))
    # guy wires from the elevator head
    for gx, gy in ((0.6, -5.5), (6.95, -3.62)):
        ik.rope(g, [head + np.array([0.0, 0.0, 0.2]), np.array([gx, gy, zf(gx, gy)])], r=0.008, col=srgb("#4A4A48"))
        g.box((gx - 0.1, gy - 0.1, zf(gx, gy) - 0.05), (gx + 0.1, gy + 0.1, zf(gx, gy) + 0.1), "m_stone_concrete", (0.7, 0.7, 0.68))
    # the tractor and its trailer of grain at the intake, the diesel tank, the gate
    tractor(g, rng, 1.2, -4.6, zf(1.2, -4.6) - 0.02, 0.0, srgb("#9A4030"))
    grain_trailer(g, rng, 1.2, 0.25, zf(1.2, 0.25) - 0.02, 0.0, srgb("#3E5470"))
    g.anchor("loading_a", (1.2, 0.25, 0.0))
    diesel_tank(g, rng, -1.25, -0.35, 90.0)
    for gx in (-0.5, 3.0):                                    # gate posts; the tubular gate swung back along the front
        g.box((gx - 0.1, -7.35, -0.1), (gx + 0.1, -7.15, 1.4), "m_stone_concrete", (0.72, 0.72, 0.7), bevel=True)
    gcol = jit(GALV, rng, 0.05)
    for k, zz in enumerate((0.2, 0.45, 0.7, 0.95, 1.2)):
        g.beam((3.1, -7.25, zz), (6.8, -7.0, zz), 0.045, 0.045, "m_zinc", gcol, up=Z)
    for xx in (3.1, 4.95, 6.8):
        g.beam((xx, -7.25 + (xx - 3.1) * 0.068, 0.15), (xx, -7.25 + (xx - 3.1) * 0.068, 1.25), 0.05, 0.05, "m_zinc", gcol, up=(1, 0, 0))
    g.beam((3.1, -7.25, 0.2), (4.95, -7.12, 1.2), 0.04, 0.04, "m_zinc", gcol, up=Z)
    # grain spilt round the pit, a shovel and a broom against the dryer, a few sacks of seed on a pallet
    g.beam((dx0 - 0.05, dy0 + 0.6, 0.12), (dx0 - 0.25, dy0 + 0.6, 1.45), 0.03, 0.03, "m_timber_bare", jit(srgb("#8A7050"), rng, 0.08), up=(0, 1, 0))
    g.box((dx0 - 0.08, dy0 + 0.5, 0.1), (dx0 + 0.0, dy0 + 0.7, 0.35), "m_iron", DARK)
    S.piles(g, "grain", (-5.75, -3.35), (-5.3, -1.9), zf)
    P = []
    pr = random.Random(seed + 5)
    zfn = lambda x, y: zf(x, y)
    ik.weeds_along(P, (-6.8, -6.95), (-0.8, -6.95), pr, zfn, every=1.4, off=(0.05, 0.2), side=1, big=0.0, skip=0.4)
    ik.weeds_along(P, (-6.95, -6.4), (-6.95, 0.6), pr, zfn, every=1.4, off=(0.05, 0.2), side=-1, big=0.0, skip=0.4)
    ik.weeds_along(P, (6.9, 0.8), (6.9, 2.4), pr, zfn, every=1.0, off=(0.0, 0.2), side=-1, big=0.0, skip=0.3)
    return {"main": g, "parts": [], "plants": P, "age": 0.55}


# ================================================================ the flour mill of 1960

def silo(g, rng, x, y, r, z0, z1, hide=0.0):
    """One slipformed concrete silo: continuous pour lifts, a lift ring a touch proud at each joint (left off the quarter
    facing the cluster's middle, hide degrees, where nothing sees it), the top darkened, rain streaks hanging from the slab."""
    n = int((z1 - z0) / 1.8)
    arc = (hide + 55.0, hide + 305.0)
    for k in range(n):
        za, zb = z0 + (z1 - z0) * k / n, z0 + (z1 - z0) * (k + 1) / n
        c = jit((0.82, 0.81, 0.78), rng, 0.025)
        if k == n - 1:
            c = tuple(cc * 0.86 for cc in c)
        g.lathe([(r, za), (r, zb)], 28, "m_stone_concrete", c, center=(x, y, 0.0), cap_ends=False, uvoff=(rng.uniform(0, 3), 0))
        if k < n - 1:
            g.lathe([(r - 0.01, zb - 0.06), (r + 0.024, zb - 0.04), (r + 0.024, zb + 0.03), (r - 0.01, zb + 0.045)], 19, "m_stone_concrete",
                    tuple(cc * 0.9 for cc in c), center=(x, y, 0.0), arc=arc, cap_ends=False)
    out = math.radians(hide + 180.0)
    for i in range(7):                                       # rain streaks from under the slab's edge, the longest darkest
        a = out + rng.uniform(-1.3, 1.3)
        L = rng.uniform(2.0, 11.0)
        d = rng.uniform(0.0, 0.08)
        cols = [(0.52 + d, 0.51 + d, 0.49 + d), (0.6 + d, 0.59 + d, 0.57 + d), (0.7 + d, 0.69 + d, 0.67 + d)]
        cyl_streak(g, x, y, r + 0.012 + 0.0015 * i, a, rng.uniform(0.06, 0.2), z1, L, cols)


def build_flour_mill_modern(seed=1960):
    """industry_flour_mill_1960_a: a flour mill of about 1960 on 2 x 2 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 7.45
    pad = ik.Pad(-E, E, -E, E, z=0.1, step=0.5, seed=seed, relief=0.02, water=(0.4, 0.4, 0.4))
    pad.hole(-7.15, -0.15, -0.05, 7.15)                       # under the silos' podium
    pad.hole(0.65, 1.3, 7.15, 7.15)                           # under the mill block
    for (cx, cy, rx, ry, d) in ((-2.0, -6.7, 0.8, 0.4, 0.05), (6.2, -6.6, 0.7, 0.4, 0.04), (-6.3, -1.8, 0.5, 0.3, 0.04)):
        pad.dip(cx, cy, rx, ry, d)

    def dust(X, Y):                                           # flour dust whitening the yard by the dock and the intake
        k = np.ones_like(X)
        for (cx, cy, rx, ry, a) in ((3.9, 0.0, 3.6, 1.6, 0.18), (-3.6, -3.4, 2.4, 2.0, 0.12)):
            k = k * (1.0 + a * ik.smooth(1.0 - np.hypot((X - cx) / rx, (Y - cy) / ry)))
        return np.stack([k, k, k * 0.98], 1)
    pad.tints.append(dust)
    pad.build(g, "m_stone_concrete", (0.8, 0.79, 0.76), var=0.16, wet=0.4)
    zf = pad.height
    S.tyre_marks(g, rng, [(-3.6, -7.3), (-3.6, -6.0), (-3.6, -4.8)], zf)
    S.tyre_marks(g, rng, [(3.9, -7.3), (3.6, -4.0), (3.9, -0.6)], zf, dz=0.012)
    # the silos: a podium with its discharge bays, four slipformed cylinders, the top slab, the head house
    px0, px1, py0, py1, pz = -7.2, 0.0, -0.2, 7.2, 3.2
    psh = pt.Shell(px0, py0, px1, py1, -0.15, pz)
    bays = [psh.opening(0, s, 1.8, 0.0, 2.6, reveal=0.25) for s in (1.8, 5.4)]
    psh.build(g, ("m_stone_concrete", (0.74, 0.74, 0.71)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, bevel=False,
              shade=lambda v: 0.84 + 0.16 * min(max(v[2] / 1.5, 0), 1))
    for f in bays:
        g.push(f)
        g.add([(-0.9, 1.5, 0.0), (0.9, 1.5, 0.0), (0.9, 1.5, 2.6), (-0.9, 1.5, 2.6)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.03, 0.03))
        g.box((-0.3, 1.0, 2.1), (0.3, 1.4, 2.6), "m_galv_bin", jit(GALV, rng, 0.04))                          # the discharge spout
        g.pop()
    g.box((px0 - 0.05, py0 - 0.05, pz), (px1 + 0.05, py1 + 0.05, pz + 0.3), "m_stone_concrete", (0.7, 0.7, 0.68))
    r = 1.85
    zs = 26.0
    for cx in (-5.35, -1.65):
        for cy in (1.65, 5.35):
            silo(g, rng, cx, cy, r, pz + 0.3, zs, hide=math.degrees(math.atan2(3.5 - cy, -3.5 - cx)))
    la = math.radians(225.0)                                  # a caged ladder up the front silo from the podium deck to a hatch
    O.cage_ladder(g, -5.35 + math.cos(la) * (r + 0.04), 1.65 + math.sin(la) * (r + 0.04), la, pz + 0.3, zs - 0.05, rng, col=jit(GALV, rng, 0.04))
    O.cage_ladder(g, -6.6, py0 - 0.04, -math.pi / 2, 0.0, pz + 0.3, rng, col=jit(GALV, rng, 0.04))          # and up the podium to it
    hx_, hy_ = -5.35 + math.cos(la) * (r + 0.04), 1.65 + math.sin(la) * (r + 0.04)
    g.box((hx_ - 0.4, hy_ - 0.4, zs + 0.45), (hx_ + 0.4, hy_ + 0.4, zs + 0.5), "m_iron", jit(srgb("#5A5E58"), rng, 0.05))   # the hatch
    g.box((px0 - 0.1, py0 - 0.1, zs), (px1 + 0.1, py1 + 0.1, zs + 0.45), "m_stone_concrete", (0.66, 0.66, 0.64))   # the top slab
    O.railing(g, [(px0, py0), (px1, py0), (px1, py1), (px0, py1)], zs + 0.45, rng, h=1.05, col=jit(GALV, rng, 0.04), post=1.8, closed=True)
    hx0, hx1, hy0, hy1, hz = -6.3, -0.6, 1.0, 6.2, zs + 0.45
    hsh = pt.Shell(hx0, hy0, hx1, hy1, hz, hz + 3.6)
    hw_ = [hsh.opening(k, s, 2.4, hz + 1.4, 0.9, reveal=0.12) for (k, s) in ((0, 1.5), (0, 4.2), (3, 2.6))]
    hsh.build(g, lambda k, s_, z: ("m_clad_farm", (0.78, 0.82, 0.8)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, bevel=False)
    for f in hw_:
        g.push(f)
        tk.ribbon(g, 2.4, 0.9, rng, bay=0.8, frame=tk.ALU_DARK, glass="glass_window", depth=1.5, sill=False, blinds=0.0)
        g.pop()
    sc = [(0.5, 0.52, 0.5), (0.6, 0.63, 0.61), (0.68, 0.72, 0.7)]
    for (xx, top, L) in ((hx0 + 0.15, hz + 3.58, 3.4), (-3.45, hz + 3.58, 3.4), (hx1 - 0.15, hz + 3.58, 3.0),
                         (-5.9, hz + 1.38, 1.2), (-3.75, hz + 1.38, 1.1), (-3.15, hz + 1.38, 1.25), (-1.05, hz + 1.38, 1.0)):
        streak(g, (xx, hy0 - 0.006, top), (1, 0, 0), (0, -1, 0), rng.uniform(0.06, 0.1), L, sc, slot="m_clad_farm")
    for (yy, top, L) in ((hy0 + 0.6, hz + 3.58, 3.3), (hy1 - 0.7, hz + 3.58, 3.4), (2.55, hz + 1.38, 1.2), (4.65, hz + 1.38, 1.1)):
        streak(g, (hx0 - 0.006, yy, top), (0, 1, 0), (-1, 0, 0), rng.uniform(0.06, 0.1), L, sc, slot="m_clad_farm")
    tk.flat_roof(g, hx0, hy0, hx1, hy1, hz + 3.6, rng, parapet=0.3, wall=0.15, parapet_slot="m_clad_farm", parapet_col=(0.78, 0.82, 0.8), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.5, 0.5, 0.48), puddles=1, seed=seed + 3)
    # the intake: a canopy over the lorries' bay in front of the silos, the grate, the elevator tower up the silo face
    cz = 5.6
    for (x, y) in ((-6.9, -6.3), (-0.9, -6.3), (-6.9, -1.0), (-0.9, -1.0)):
        g.box((x - 0.13, y - 0.13, 0.0), (x + 0.13, y + 0.13, cz), "m_iron", jit(srgb("#4E5652"), rng, 0.05))
        g.box((x - 0.25, y - 0.25, -0.05), (x + 0.25, y + 0.25, 0.3), "m_stone_concrete", (0.7, 0.7, 0.68))
    for y in (-6.3, -1.0):
        g.beam((-7.1, y, cz + 0.15), (-0.7, y, cz + 0.15), 0.2, 0.35, "m_iron", jit(srgb("#4E5652"), rng, 0.05), up=Z)
    two_sided(g, [(-7.2, -6.7, cz + 0.55), (-0.6, -6.7, cz + 0.55), (-0.6, -0.6, cz + 0.85), (-7.2, -0.6, cz + 0.85)], "m_clad_farm", (0.86, 0.86, 0.84),
              uv=[(0, 0), (6.6, 0), (6.6, 6.1), (0, 6.1)])
    g.beam((-7.2, -6.75, cz + 0.45), (-0.6, -6.75, cz + 0.45), 0.15, 0.14, "m_alu", tk.ALU_DARK, up=Z)
    for xa in (-6.2, -4.2, -2.2):                             # roof light strips in the canopy
        g.add([(xa, -6.0, cz + 0.592), (xa + 1.2, -6.0, cz + 0.592), (xa + 1.2, -4.0, cz + 0.69), (xa, -4.0, cz + 0.69)], [(0, 1, 2, 3)], "m_matte",
              jit(srgb("#9EA397"), rng, 0.05))
    g.beam((-0.75, -6.75, cz + 0.4), (-0.75, -6.75, 0.1), 0.08, 0.08, "m_alu", tk.ALU_DARK, up=(1, 0, 0))
    gx, gy = -3.6, -3.6
    intake_grate(g, rng, zf, gx, gy, 1.4, 1.0)
    g.anchor("loading_b", (gx, gy, 0.0))
    tx0, tx1, ty0, ty1 = -4.2, -2.8, -1.15, -0.12              # the elevator tower: a clad casing from the pit up past the slab
    g.box((tx0, ty0, 0.0), (tx1, ty1, zs + 2.8), "m_clad_farm", jit((0.76, 0.8, 0.78), rng, 0.03))
    for zz in np.arange(1.5, zs + 2.0, 3.2):
        g.box((tx0 - 0.04, ty0 - 0.04, zz), (tx1 + 0.04, ty1 - 0.02, zz + 0.08), "m_alu", tk.ALU_DARK)
    g.box((tx0 - 0.1, ty0 - 0.1, zs + 2.8), (tx1 + 0.1, ty1 + 0.1, zs + 3.0), "m_alu", tk.ALU)
    # the mill block: seven floors, a concrete frame (columns and floor bands proud) with buff brick infill and ribbon windows
    mx0, mx1, my0, my1 = 0.6, 7.0, 1.4, 7.2
    fl = 3.15
    nf = 7
    mz = nf * fl + 0.6
    msh = pt.Shell(mx0, my0, mx1, my1, -0.15, mz)
    ribs = []
    for i in range(nf):
        z0 = i * fl + (1.1 if i else 0.0)
        if i == 0:
            for s in (1.7, 4.9):
                ribs.append(("dock", 2.6, 2.8, msh.opening(0, s, 2.6, 1.15, 2.6, reveal=0.2)))
            ribs.append(("door", 1.0, 2.1, msh.opening(1, 1.2, 1.0, 0.0, 2.1, reveal=0.15)))
        else:
            ribs.append(("rib", mx1 - mx0 - 1.2, 1.5, msh.opening(0, (mx1 - mx0) / 2, mx1 - mx0 - 1.2, z0, 1.5, reveal=0.18)))
            ribs.append(("side", my1 - my0 - 1.4, 1.5, msh.opening(1, (my1 - my0) / 2, my1 - my0 - 1.4, z0, 1.5, reveal=0.18)))
    msh.build(g, lambda k, s_, z: ("m_brick_buff", (0.92, 0.88, 0.82)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, bevel=False,
              shade=lambda v: 0.84 + 0.16 * min(max(v[2] / 1.5, 0), 1))
    fr = (0.82, 0.81, 0.78)
    for i in range(1, nf + 1):                                # floor bands, proud of the brick
        zz = i * fl - 0.1
        g.box((mx0 - 0.08, my0 - 0.12, zz), (mx1 + 0.12, my0 + 0.02, zz + 0.32), "m_stone_concrete", jit(fr, rng, 0.02), skip=("y1",))
        g.box((mx1 - 0.02, my0 + 0.02, zz), (mx1 + 0.12, my1, zz + 0.32), "m_stone_concrete", jit(fr, rng, 0.02), skip=("x0",))
    for s in (0.25, (mx1 - mx0) / 2, mx1 - mx0 - 0.25):       # columns on the front and side
        g.box((mx0 + s - 0.18, my0 - 0.11, 0.0), (mx0 + s + 0.18, my0 + 0.01, mz), "m_stone_concrete", jit(fr, rng, 0.02), skip=("y1",))
    for s in (0.25, (my1 - my0) / 2, my1 - my0 - 0.25):
        g.box((mx1 - 0.01, my0 + s - 0.18, 0.0), (mx1 + 0.11, my0 + s + 0.18, mz), "m_stone_concrete", jit(fr, rng, 0.02), skip=("x0",))
    ccs = [(0.56, 0.55, 0.53), (0.64, 0.63, 0.61), (0.72, 0.71, 0.69)]
    for s in (0.25, (mx1 - mx0) / 2, mx1 - mx0 - 0.25):        # rain off the roof edge, down the columns
        streak(g, (mx0 + s + rng.uniform(-0.06, 0.06), my0 - 0.115, mz), (1, 0, 0), (0, -1, 0), rng.uniform(0.07, 0.12), rng.uniform(4.0, 9.0), ccs)
    for s in (0.25, (my1 - my0) / 2, my1 - my0 - 0.25):
        streak(g, (mx1 + 0.115, my0 + s + rng.uniform(-0.06, 0.06), mz), (0, 1, 0), (1, 0, 0), rng.uniform(0.07, 0.12), rng.uniform(4.0, 9.0), ccs)
    for kind, w, h, f in ribs:
        g.push(f)
        if kind in ("rib", "side"):
            tk.ribbon(g, w, h, rng, bay=1.1, frame=tk.ALU_DARK, glass="glass_window", depth=2.5, sill=False, blinds=0.0,
                      open_some=0.06 if kind == "rib" else 0.0)
            g.box((-w / 2 - 0.05, -0.085, -0.09), (w / 2 + 0.05, -0.002, -0.006), "m_stone_concrete", jit((0.8, 0.79, 0.76), rng, 0.03))   # the sill
        elif kind == "dock":
            g.add([(-w / 2, 2.0, 0.0), (w / 2, 2.0, 0.0), (w / 2, 2.0, 2.6), (-w / 2, 2.0, 2.6)], [(0, 1, 2, 3)], "nosnow_interior", (0.035, 0.035, 0.035))
            for zz in np.arange(2.6 - 0.08, 1.7, -0.08):
                g.box((-w / 2, 0.06, zz - 0.07), (w / 2, 0.1, zz), "m_zinc", jit(srgb("#8A8E90"), rng, 0.02))
        else:
            g.box((-w / 2, 0.06, 0.0), (w / 2, 0.1, h), "m_paint", jit(srgb("#3E4A56"), rng, 0.06))
            g.box((-w / 2 - 0.2, -0.25, h + 0.05), (w / 2 + 0.2, 0.05, h + 0.15), "m_alu", tk.ALU)
        g.pop()
    g.anchor("door", (mx1 + 0.35, my0 + 1.2, 0.0))
    for (x, y) in ((mx0 + 0.55, my0 - 0.08), (mx1 + 0.08, my1 - 0.5)):
        g.beam((x, y, mz + 0.2), (x, y, 4.15 if y < my0 else 0.1), 0.1, 0.1, "m_alu", tk.ALU_DARK, up=(1, 0, 0))
    tk.flat_roof(g, mx0, my0, mx1, my1, mz, rng, parapet=0.45, wall=0.2, parapet_slot="m_brick_buff", parapet_col=(0.92, 0.88, 0.82), coping="m_stone_concrete",
                 coping_col=(0.78, 0.77, 0.74), surface="m_paving_gravel", col=(0.5, 0.5, 0.48), puddles=2, seed=seed + 4)
    # on the roof: the lift and stair tower meeting the gallery from the head house, the cyclone and its fan, ducts
    sx0, sx1, sy0, sy1 = 0.85, 3.2, 2.6, 5.6
    ssh = pt.Shell(sx0, sy0, sx1, sy1, mz, hz + 2.9)
    ssh.build(g, ("m_brick_buff", (0.9, 0.86, 0.8)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, bevel=False)
    tk.flat_roof(g, sx0, sy0, sx1, sy1, hz + 2.9, rng, parapet=0.25, wall=0.15, parapet_slot="m_brick_buff", parapet_col=(0.9, 0.86, 0.8), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.5, 0.5, 0.48), puddles=0, seed=seed + 5)
    gz = hz + 0.4
    g.box((hx1, 3.4, gz), (sx0, 4.8, gz + 2.0), "m_clad_farm", jit((0.76, 0.8, 0.78), rng, 0.03))       # the gallery across
    g.box((hx1, 3.38, gz + 0.9), (sx0, 3.4, gz + 1.4), "m_alu", tk.ALU_DARK)
    cx, cy = 5.4, 3.0                                          # the cyclone: a cylinder on a cone on legs, its fan and ducts
    for (lx, ly) in ((-0.7, -0.7), (0.7, -0.7), (0.7, 0.7), (-0.7, 0.7)):
        g.beam((cx + lx, cy + ly, mz), (cx + lx * 0.8, cy + ly * 0.8, mz + 2.4), 0.1, 0.1, "m_iron", DARK, up=(1, 0, 0))
    g.lathe([(0.15, mz + 1.4), (0.95, mz + 3.0), (0.95, mz + 5.2), (0.6, mz + 5.4), (0.25, mz + 5.5), (0.25, mz + 6.2), (0.0, mz + 6.2)], 18, "m_galv_bin",
            jit((0.86, 0.86, 0.84), rng, 0.03), center=(cx, cy, 0.0))
    g.anchor("vent_a", (cx, cy, mz + 6.3))
    g.box((cx - 0.5, cy + 1.5, mz), (cx + 0.6, cy + 2.6, mz + 1.4), "m_paint", jit(srgb("#3E5A8A"), rng, 0.06))
    ik.pipe(g, [(cx + 0.95, cy, mz + 4.6), (cx + 1.35, cy, mz + 4.6), (cx + 1.35, cy, mz - 2.0)], 0.3, jit(GALV, rng, 0.04), slot="m_galv_bin", segs=10)
    ik.pipe(g, [(cx - 0.3, cy + 1.6, mz + 1.4), (cx - 0.3, cy + 0.5, mz + 4.0)], 0.22, jit(GALV, rng, 0.04), slot="m_galv_bin", segs=10)
    ik.pipe(g, [(hx1 + 0.2, 4.6, gz + 2.2), (sx0, 4.6, gz + 2.2)], 0.12, jit(GALV, rng, 0.04), slot="m_galv_bin", segs=8)
    # the bagging dock: a raised concrete deck along the front under a canopy, buffers, pallets of sacks, a forklift
    dz = 1.15
    g.box((mx0 + 0.1, my0 - 1.35, -0.05), (mx1 - 0.05, my0, dz), "m_stone_concrete", (0.78, 0.78, 0.76), bevel=True)
    for x in (1.4, 2.6, 4.1, 5.4, 6.6):
        g.box((x - 0.15, my0 - 1.47, dz - 0.55), (x + 0.15, my0 - 1.35, dz - 0.2), "m_matte", (0.05, 0.05, 0.05))
    g.box((mx0 + 0.1, my0 - 1.42, dz - 0.04), (mx1 - 0.05, my0 - 1.3, dz + 0.004), "m_iron", jit(srgb("#B8962E"), rng, 0.06))   # the dock edge's yellow nosing
    cz2 = 3.95
    two_sided(g, [(mx0 + 0.05, my0 - 2.0, cz2), (mx1 + 0.05, my0 - 2.0, cz2), (mx1 + 0.05, my0 + 0.02, cz2 + 0.12), (mx0 + 0.05, my0 + 0.02, cz2 + 0.12)],
              "m_clad_farm", (0.88, 0.88, 0.86), uv=[(0, 0), (6.6, 0), (6.6, 2.0), (0, 2.0)])     # flour-dusted
    g.box((mx0 + 0.05, my0 - 2.08, cz2 - 0.35), (mx1 + 0.05, my0 - 1.98, cz2 + 0.05), "m_paint", jit(srgb("#3E6A5A"), rng, 0.05))        # its fascia
    for x in (0.8, 3.9, 7.0):
        g.beam((x, my0 + 0.0, cz2 - 1.2), (x, my0 - 1.9, cz2 - 0.05), 0.08, 0.12, "m_iron", DARK, up=Z)        # the canopy's struts
    for k in range(4):                                         # lamps in its soffit
        g.box((mx0 + 0.9 + k * 1.6, my0 - 1.2, cz2 - 0.06), (mx0 + 1.5 + k * 1.6, my0 - 1.05, cz2 - 0.01), "emit_window", (0.7, 0.72, 0.75))
    g.anchor("loading_a", ((mx0 + mx1) / 2, my0 - 1.9, 0.0))
    for k in range(2):                                         # pallets of flour sacks on the dock
        px = 1.55 + k * 1.3
        g.box((px - 0.55, my0 - 1.15, dz), (px + 0.55, my0 - 0.15, dz + 0.14), "m_timber_bare", jit(srgb("#9A8A6A"), rng, 0.08))
        for L in range(rng.randint(3, 5)):
            for j in range(2):
                yy = my0 - 1.1 + j * 0.48
                g.box((px - 0.5, yy, dz + 0.14 + L * 0.2), (px + 0.5, yy + 0.44, dz + 0.33 + L * 0.2), "m_matte", jit(srgb("#E4DED0"), rng, 0.03), bevel=True)
    S.forklift(g, rng, 4.6, my0 - 0.7, dz, 0.0)
    S.piles(g, "flour", (2.55, 4.95), (-5.4, -2.0), zf)
    for (bx, by) in ((-0.4, -7.0), (7.0, -7.0), (7.0, -0.6)):  # bollards at the corners of the yard
        g.lathe([(0.11, -0.05), (0.11, 1.0), (0.0, 1.05)], 10, "m_paint", jit(srgb("#C8A23A"), rng, 0.05), center=(bx, by, zf(bx, by)), cap_ends=False)
    P = []
    pr = random.Random(seed + 5)
    ik.weeds_along(P, (-6.95, -0.6), (-6.95, -6.9), pr, zf, every=1.4, off=(0.05, 0.2), side=1, big=0.0, skip=0.4)
    ik.weeds_along(P, (7.0, -6.9), (7.0, 0.9), pr, zf, every=1.4, off=(0.0, 0.2), side=1, big=0.0, skip=0.4)
    return {"main": g, "parts": [], "plants": P, "age": 0.55}


ASSETS = {}
ASSETS["industry_farm_1970_a"] = dict(
    build=build_farm_modern, category="building", footprint=[2, 2], footprint_m=[16.0, 16.0], age=0.55, bevel=0.008, strict=True,
    extra=dict(industry="farm", era="concrete_and_sodium", years=[1960, 2100], cargo={"produces": ["grain"]}),
    cam={"far": dict(shot=(140.0, 135.0, 1.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(40.0, 85.0, 2.0, 26.0), target=(0.0, -3.0, 3.0))},
    notes="Arable farm yard of about 1970 on 2 x 2 tiles: an open-fronted portal-frame barn in green profiled sheet over a block plinth, its "
          "steel stanchions and roof lights, stacked with big square bales (the bottom ones damp and grey, twine on the top layer); a clad grain "
          "store with its roller door up on the dark and a personnel door (door); two galvanised grain bins with stiffeners, cone roofs, caged "
          "ladders and spouts at their feet; a bucket elevator leg from the intake grate up to a head with its motor, platform and guy wires, its "
          "spouts down to the bins' roofs and the dryer; a galvanised column dryer with louvres, its burner, fan and ducting (steam_a over it); "
          "a red tractor with a safety cab (glass_cab), lugged tyres and mudguards (smoke_tractor) hitched to a blue tipping trailer of grain at "
          "the intake (loading_a); a green diesel tank on its stand over a drip tray; a concrete yard gone to mud along the wheel tracks, puddles, "
          "spilt grain round the pit, loose straw; the gate posts and a tubular gate swung back; the stock ground on the left where the engine "
          "stacks grain (pile_grain_0..3)." + _N)
ASSETS["industry_flour_mill_1960_a"] = dict(
    build=build_flour_mill_modern, category="building", footprint=[2, 2], footprint_m=[16.0, 16.0], age=0.5, bevel=0.008, strict=True,
    extra=dict(industry="flour_mill", era="concrete_and_sodium", years=[1955, 2100], cargo={"accepts": ["grain"], "produces": ["flour"]}),
    cam={"far": dict(shot=(160.0, 135.0, 1.4, 40.0), target=(0, 0, 10.0)), "near": dict(shot=(52.0, 85.0, 2.0, 24.0), target=(0.0, -2.0, 6.0))},
    notes="Flour mill of about 1960 on 2 x 2 tiles: four slipformed concrete grain silos (26 m) on a podium with its discharge bays, the top "
          "slab with a handrail and a clad head house with its windows and flat roof; a clad elevator tower from the lorry intake up past the "
          "slab; the intake bay under a steel canopy with its grate and spilt grain (loading_b); a seven-storey concrete-framed mill block (floor "
          "bands and columns proud of buff brick, ribbon windows on the front and side), a stair and lift tower on its roof joined to the head "
          "house by a clad gallery, a dust cyclone on legs with its fan and ducts (vent_a); a bagging dock along the front with buffers and a "
          "yellow nosing, two roller-shuttered dock doors, a canopy with a green fascia and soffit lamps (loading_a), pallets of flour sacks and a "
          "forklift on the dock; a personnel door on the side (door); the canopies dusted pale and the yard whitened round the dock and the intake; bollards; the stock "
          "ground in front of the dock where the engine stacks flour (pile_flour_0..3)." + _N)
