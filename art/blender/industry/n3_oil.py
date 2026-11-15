"""Night 3 (2026-11-15): the oil chain's industries, an early and a modern variant each. Built on the industry kit (ik),
the town kit (tk) and the village kit, like the gasworks and the colliery.

  industry_oilwells_1900_a    4 x 4  an early oil field: timber derricks with their belt and engine houses, stave tanks
  industry_refinery_1910_a    5 x 5  an early refinery: a battery of fire stills, condenser, chimneys, tanks, barrels
  industry_fueldepot_1920_a   3 x 3  a fuel depot: riveted tanks in an earth bund, drum shed, road tanker stand
"""
import math
import os
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf
import more

TILE = 8.0


# ---------------------------------------------------------------------------------------------------- materials
def _night3(*keys):
    """The folder in art/2d/night3/ whose name holds every key (the 2D work names them), or None."""
    d = os.path.join(ik.ROOT, "art", "2d", "night3")
    if not os.path.isdir(d):
        return None
    for name in sorted(os.listdir(d)):
        if all(k in name for k in keys) and ik._own_texture(name):
            return name
    return None


_PLATE = _night3("plate_riveted") or _night3("rivet")
_TANK = _night3("tank_paint")
_OILY = _night3("yard_oily")
# rusted riveted plate (stills, condensers, old ironwork; weathers as iron); flat until the GPT texture is there
ik.slot("m_iron_plate", tex=_PLATE, tile=3.0, rough=(0.62, -0.05, 0.04), flat=(1.0, 1.0, 1.0), normal=0.7)
# the painted plate of a storage tank, levelled to a neutral grey so the tint gives each tank its paint
ik.slot("m_iron_tank", tex=_TANK, tile=4.0, rough=(0.55, -0.05, 0.04), flat=(1.0, 1.0, 1.0), normal=0.5, mean="#8E8E8A", sat=0.2)
# oil-soaked concrete and gravel of a yard (weathers as paving)
ik.slot("m_paving_oily", tex=_OILY, tile=4.0, rough=(0.82, -0.08, 0.05), flat=(1.0, 1.0, 1.0), normal=0.8)
PLATE_PAINT = (0.92, 0.9, 0.88) if _PLATE else srgb("#5D544C")     # the tint: near white over the photograph, else the colour
OILY = (0.9, 0.88, 0.86) if _OILY else srgb("#3A332B")
# tank paints, as tints over the levelled grey (or flat colours without it)
_K = 1.0 if _TANK else 0.42
TANK_OXIDE = tuple(c * _K for c in (0.72, 0.42, 0.33))
TANK_BLACK = tuple(c * _K for c in (0.36, 0.35, 0.34))
TANK_GREY = tuple(c * _K for c in (0.98, 0.97, 0.94))
TANK_WHITE = tuple(c * _K for c in (1.35, 1.34, 1.3))
OILY_SLOT = "m_paving_oily"
BLACK_OIL = (0.32, 0.3, 0.28)          # puddle tint: the muddy puddle colour darkened to crude
TIMBER = ik.TIMBER
TAR = ik.TAR


def _darken(c, k):
    return tuple(x * k for x in c)


# ---------------------------------------------------------------------------------------------------- helpers
def shed(g, x0, x1, y0, y1, z_eave, pitch, rng, gaps=None, col=None, roof_col=None, dark=True):
    """A weatherboarded shed, ridge along X, roofed in corrugated iron. gaps: {wall: [(s0, s1, z0, z1)]} with wall 0 the
    front (y0), 1 the +X gable, 2 the back, 3 the -X gable, s along the wall as seen from outside."""
    gaps = gaps or {}
    col = col or jit(TAR, rng, 0.05)
    roof_col = roof_col or (0.82, 0.8, 0.78)
    ym = (y0 + y1) / 2
    zr = z_eave + (y1 - y0) / 2 * math.tan(math.radians(pitch))
    ik.board_wall(g, (x0, y0), (x1, y0), -0.1, z_eave, rng, col=col, gaps=gaps.get(0, ()))
    ik.board_wall(g, (x1, y1), (x0, y1), -0.1, z_eave, rng, col=col, gaps=gaps.get(2, ()))
    ik.board_gable(g, (x1, y0), (x1, y1), -0.1, z_eave, zr, rng, col=col, gaps=gaps.get(1, ()))
    ik.board_gable(g, (x0, y1), (x0, y0), -0.1, z_eave, zr, rng, col=col, gaps=gaps.get(3, ()))
    if dark:      # the dark inside, seen through doors: a floor and a back lining
        g.box((x0 + 0.05, y0 + 0.05, -0.08), (x1 - 0.05, y1 - 0.05, 0.02), "nosnow_interior", (0.03, 0.028, 0.025), skip=("z0",))
    oh, ov = 0.28, 0.2
    n = max(1, int(math.ceil((x1 - x0 + 2 * ov) / 0.76)))
    w = (x1 - x0 + 2 * ov) / n
    yo0, yo1 = y0 - oh, y1 + oh
    ze = z_eave - oh * math.tan(math.radians(pitch))
    for k in range(n):
        xa, xb = x0 - ov + k * w, x0 - ov + (k + 1) * w + 0.03
        c = jit(roof_col, rng, 0.14, 0.05)
        ik.corrugated(g, (xa, yo0, ze), (xb, yo0, ze), (xb, ym, zr + 0.02), c)
        ik.corrugated(g, (xb, yo1, ze), (xa, yo1, ze), (xa, ym, zr + 0.02), jit(roof_col, rng, 0.14, 0.05))
    # the undersides of the eaves, dark
    g.quad((x0 - ov, yo0, ze - 0.01), (x0 - ov, y0, z_eave - 0.01), (x1 + ov, y0, z_eave - 0.01), (x1 + ov, yo0, ze - 0.01), "nosnow_under", (0.2, 0.19, 0.18))
    g.quad((x1 + ov, yo1, ze - 0.01), (x1 + ov, y1, z_eave - 0.01), (x0 - ov, y1, z_eave - 0.01), (x0 - ov, yo1, ze - 0.01), "nosnow_under", (0.2, 0.19, 0.18))
    return zr


def stovepipe(g, x, y, z0, h, r, rng, name=None, guys=True, lim=None):
    """A slender riveted iron chimney: a stack of sections, a cap, three guy wires."""
    c = jit(srgb("#2C2A28"), rng, 0.08)
    n = max(2, int(h / 2.4))
    for i in range(n):
        za, zb = z0 + h * i / n, z0 + h * (i + 1) / n
        g.lathe([(r, za), (r, zb)], 10, "m_iron", jit(c, rng, 0.06) if i < n - 2 else _darken(c, 0.6), center=(x, y, 0), cap_ends=False)
        g.lathe([(r + 0.01, zb - 0.04), (r + 0.03, zb - 0.03), (r + 0.03, zb + 0.03), (r + 0.01, zb + 0.04)], 10, "m_iron", _darken(c, 0.8), center=(x, y, 0),
                cap_ends=False)
    g.lathe([(r, z0 + h), (r * 1.6, z0 + h + 0.12), (r * 1.6, z0 + h + 0.2), (r * 0.98, z0 + h + 0.2)], 10, "m_iron", _darken(c, 0.5), center=(x, y, 0), cap_ends=False)
    g.lathe([(0.0, z0 + h + 0.05), (r * 0.98, z0 + h + 0.05)][::-1], 10, "nosnow_interior", (0.01, 0.01, 0.01), center=(x, y, 0), cap_ends=False)
    if guys:
        for k in range(3):
            a = math.radians(30 + 120 * k + rng.uniform(-15, 15))
            top = np.array([x, y, z0 + h * 0.72])
            foot = np.array([x + h * 0.4 * math.cos(a), y + h * 0.4 * math.sin(a), 0.0])
            if lim is not None:                     # stay inside the footprint: a steeper guy
                foot[:2] = np.clip(foot[:2], -lim, lim)
            ik.rope(g, [top, foot], r=0.008, col=srgb("#2A2826"))
    if name:
        g.anchor(name, (x, y, z0 + h + 0.25))


def stave_tank(g, x, y, r, h, rng, z0=0.0):
    """A wooden stave tank of the early fields: upright staves (each its own tone), iron hoops, a low conical board roof,
    a ladder, oil run down from the manhole."""
    n = max(24, int(2 * math.pi * r / 0.16))
    t = 0.08
    for i in range(n):
        a0 = 2 * math.pi * i / n
        a1 = 2 * math.pi * (i + 1) / n - 0.004
        c = jit(srgb("#6E6254"), rng, 0.12, 0.04)
        if rng.random() < 0.15:
            c = _darken(c, 0.6)            # a stave soaked black
        ri, ro = r - t, r
        hh = h + rng.uniform(-0.02, 0.03)
        cs = [(x + ri * math.cos(a0), y + ri * math.sin(a0), z0), (x + ro * math.cos(a0), y + ro * math.sin(a0), z0),
              (x + ro * math.cos(a1), y + ro * math.sin(a1), z0), (x + ri * math.cos(a1), y + ri * math.sin(a1), z0)]
        # hexa wants the bottom ring counter-clockwise seen from above: outer edge a0->a1, inner a1->a0
        ring = [cs[1], cs[2], cs[3], cs[0]]
        g.hexa(ring + [(p[0], p[1], z0 + hh) for p in ring], "m_timber_bare", c, skip=("z0",))
    for zz in np.linspace(z0 + 0.3, z0 + h - 0.3, 5):
        g.lathe([(r - 0.002, zz - 0.04), (r + 0.018, zz - 0.035), (r + 0.018, zz + 0.035), (r - 0.002, zz + 0.04)], n, "m_iron", jit(srgb("#3A3430"), rng, 0.08),
                center=(x, y, 0), cap_ends=False)
    rise = r * 0.28
    g.lathe([(r + 0.12, z0 + h - 0.05), (r + 0.12, z0 + h + 0.02), (0.35, z0 + h + rise), (0.0, z0 + h + rise + 0.05)], n, "m_timber", jit(TAR, rng, 0.05),
            center=(x, y, 0), cap_ends=False)
    g.lathe([(0.0, z0 + h - 0.06), (r + 0.12, z0 + h - 0.06)][::-1], n, "nosnow_under", (0.15, 0.14, 0.13), center=(x, y, 0), cap_ends=False)
    a = rng.uniform(0, 2 * math.pi)
    foot = np.array([x + (r + 0.9) * math.cos(a), y + (r + 0.9) * math.sin(a), 0.0])
    top = np.array([x + (r + 0.05) * math.cos(a), y + (r + 0.05) * math.sin(a), z0 + h + 0.3])
    pt.ladder(g, foot, top, rng, w=0.42)
    # oil run down from the hatch: dark streaks just proud of the staves
    for k in range(3):
        b = a + rng.uniform(-0.6, 0.6)
        w = rng.uniform(0.12, 0.3)
        L = rng.uniform(0.8, h * 0.8)
        pts = [(x + (r + 0.012) * math.cos(b - w / r / 2), y + (r + 0.012) * math.sin(b - w / r / 2), z0 + h - L),
               (x + (r + 0.012) * math.cos(b + w / r / 2), y + (r + 0.012) * math.sin(b + w / r / 2), z0 + h - L),
               (x + (r + 0.012) * math.cos(b + w / r / 2), y + (r + 0.012) * math.sin(b + w / r / 2), z0 + h - 0.05),
               (x + (r + 0.012) * math.cos(b - w / r / 2), y + (r + 0.012) * math.sin(b - w / r / 2), z0 + h - 0.05)]
        g.add(pts, [(0, 1, 2, 3)], "m_matte", jit(srgb("#1C1814"), rng, 0.1))


def riveted_tank(g, x, y, r, h, rng, z0=0.0, col=None, roof="cone", ladder=True, courses=1.5, name=None, rail=True):
    """A riveted iron tank of courses of plate (each course its own tone, a lap seam proud at every course), a shallow
    cone roof with a manhole, a handrail round the edge, a caged ladder, rust and oil runs."""
    col = col or TANK_GREY
    n = max(28, int(2 * math.pi * r / 0.45))
    nc = max(2, int(round(h / courses)))
    for i in range(nc):
        za, zb = z0 + h * i / nc, z0 + h * (i + 1) / nc
        k = rng.uniform(0.9, 1.06) * (0.82 if i == 0 else 1.0)
        rr = r + (0.012 if i % 2 else 0.0)
        g.lathe([(rr, za), (rr, zb)], n, "m_iron_tank", tuple(c * k for c in col), center=(x, y, 0), cap_ends=False, uvoff=(rng.uniform(0, 3), 0))
        if i:
            g.lathe([(r + 0.012, za - 0.025), (r + 0.026, za - 0.02), (r + 0.026, za + 0.02), (r + 0.012, za + 0.025)], n, "m_iron_tank", _darken(col, 0.85),
                    center=(x, y, 0), cap_ends=False)
    rise = r * 0.12 if roof == "cone" else 0.05
    g.lathe([(r + 0.06, z0 + h - 0.04), (r + 0.06, z0 + h + 0.05), (0.5, z0 + h + rise), (0.5, z0 + h + rise + 0.18), (0.0, z0 + h + rise + 0.2)], n,
            "m_iron_tank", _darken(col, 0.8), center=(x, y, 0), cap_ends=False)
    g.lathe([(0.0, z0 + h - 0.05), (r + 0.06, z0 + h - 0.05)][::-1], n, "nosnow_under", (0.12, 0.11, 0.1), center=(x, y, 0), cap_ends=False)
    a = rng.uniform(0, 2 * math.pi)
    if rail:
        hr = r - 0.15
        g.lathe([(hr - 0.02, z0 + h + rise * 0.15 + 1.0), (hr + 0.02, z0 + h + rise * 0.15 + 1.0), (hr + 0.02, z0 + h + rise * 0.15 + 1.04),
                 (hr - 0.02, z0 + h + rise * 0.15 + 1.04)], n, "m_iron", srgb("#3A3A36"), center=(x, y, 0), cap_ends=False)
        for k in range(max(8, int(2 * math.pi * hr / 2.0))):
            b = 2 * math.pi * k / max(8, int(2 * math.pi * hr / 2.0))
            p = (x + hr * math.cos(b), y + hr * math.sin(b))
            g.beam((p[0], p[1], z0 + h + rise * 0.12), (p[0], p[1], z0 + h + rise * 0.15 + 1.03), 0.03, 0.03, "m_iron", srgb("#3A3A36"), up=(1, 0, 0))
    if ladder:
        lx, ly = x + (r + 0.35) * math.cos(a), y + (r + 0.35) * math.sin(a)
        tx, ty = -math.sin(a), math.cos(a)
        for s in (-1, 1):
            g.beam((lx + tx * s * 0.22, ly + ty * s * 0.22, -0.1), (lx + tx * s * 0.22, ly + ty * s * 0.22, z0 + h + 1.0), 0.05, 0.03, "m_iron", srgb("#33332F"),
                   up=(math.cos(a), math.sin(a), 0))
        for zz in np.arange(0.3, z0 + h + 0.9, 0.3):
            g.beam((lx - tx * 0.22, ly - ty * 0.22, zz), (lx + tx * 0.22, ly + ty * 0.22, zz), 0.02, 0.02, "m_iron", srgb("#33332F"), up=(0, 0, 1))
        for zz in np.arange(2.4, z0 + h + 0.9, 0.8):            # the cage hoops
            pts = [(lx + math.cos(a) * 0.38 * math.sin(u) + tx * 0.36 * math.cos(u), ly + math.sin(a) * 0.38 * math.sin(u) + ty * 0.36 * math.cos(u), zz)
                   for u in np.linspace(0, math.pi, 7)]
            g.tube([np.asarray(p) for p in pts], 0.015, "m_iron", srgb("#33332F"), segs=4)
    # streaks: rust and spilt oil run down from the roof edge and the seams
    for k in range(rng.randint(3, 6)):            # soft runs: darker at the top, fading into the paint below
        b = rng.uniform(0, 2 * math.pi)
        w = rng.uniform(0.08, 0.3)
        L = rng.uniform(0.8, h * 0.85)
        rr = r + 0.03
        top = _darken(col, rng.uniform(0.55, 0.75))
        if rng.random() < 0.4:
            top = (top[0] * 0.9, top[1] * 0.7, top[2] * 0.55)          # a rust run
        bot = _darken(col, 0.97)
        pts = [(x + rr * math.cos(b - w / rr / 2), y + rr * math.sin(b - w / rr / 2), z0 + h - L), (x + rr * math.cos(b + w / rr / 2), y + rr * math.sin(b + w / rr / 2), z0 + h - L),
               (x + rr * math.cos(b + w / rr / 2), y + rr * math.sin(b + w / rr / 2), z0 + h - 0.06), (x + rr * math.cos(b - w / rr / 2), y + rr * math.sin(b - w / rr / 2), z0 + h - 0.06)]
        g.add(pts, [(0, 1, 2, 3)], "m_iron_tank", np.array([bot, bot, top, top]))
    if name:
        g.anchor(name, (x, y, z0 + h + rise + 0.2))
    return a


def pipe_run(g, pts, r, rng, z=0.6, every=3.0, col=None):
    """A pipe on low timber trestles along the polyline pts (x, y) at height z."""
    col = col or jit(srgb("#2E2B28"), rng, 0.08)
    P = [np.array([p[0], p[1], z]) for p in pts]
    ik.pipe(g, P, r, col)
    for a, b in zip(P[:-1], P[1:]):
        L = np.linalg.norm(b - a)
        n = max(1, int(L / every))
        t = (b - a) / L
        sx = np.array([-t[1], t[0], 0.0])
        for i in range(n + 1):
            q = a + (b - a) * i / n
            for s in (-1, 1):
                g.beam(q + sx * s * 0.18 - Z * (z + 0.12), q + sx * s * 0.18 - Z * r, 0.08, 0.08, "m_timber_bare", jit(TIMBER, rng, 0.08), up=(t[0], t[1], 0))
            g.beam(q - sx * 0.26 - Z * (r + 0.05), q + sx * 0.26 - Z * (r + 0.05), 0.1, 0.08, "m_timber_bare", jit(TIMBER, rng, 0.08), up=Z)


def barrel_stack(g, x, y, z, rng, nx=3, ny=2, layers=2, r=0.3, h=0.9, rot=0.0, cols=None):
    """Barrels on their sides in a pyramid (the way a cooperage or a filling shed stacks them), or standing (layers=0)."""
    cols = cols or [srgb("#4A3A2C"), srgb("#3C3228"), srgb("#5A4632")]
    g.push(vg.translate(x, y, z) @ vg.rot_z(rot))
    if layers == 0:
        for i in range(nx):
            for j in range(ny):
                more.barrel(g, i * (2 * r + 0.04), j * (2 * r + 0.04), rng, h=h, r=r)
    else:
        for L in range(layers):
            for i in range(nx - L):
                for j in range(ny):
                    xx = i * (2 * r + 0.02) + L * r
                    zz = r + L * r * 1.72
                    yy = j * (h + 0.05)
                    g.push(vg.frame((xx, yy, zz), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
                    c = jit(rng.choice(cols), rng, 0.08)
                    g.lathe([(r * 0.86, 0.0), (r * 0.96, h * 0.2), (r, h * 0.5), (r * 0.96, h * 0.8), (r * 0.86, h), (0.0, h)], 12, "m_timber", c, cap_ends=False)
                    g.lathe([(0.0, 0.0), (r * 0.86, 0.0)][::-1], 12, "m_timber", _darken(c, 0.8), cap_ends=False)
                    for f in (0.14, 0.34, 0.66, 0.86):
                        rr = r * (0.86 + 0.14 * math.sin(math.pi * f)) + 0.006
                        g.lathe([(rr, h * f - 0.025), (rr, h * f + 0.025)], 12, "m_iron", srgb("#2A2826"), cap_ends=False)
                    g.pop()
    g.pop()


def drum_stack(g, x, y, z, rng, nx=4, ny=3, r=0.29, h=0.88, cols=None, lying=0):
    """Steel drums standing in a block (some lying), faded paint, rolling hoops."""
    cols = cols or [srgb("#4E2A22"), srgb("#2E3A40"), srgb("#4A4A44"), srgb("#3A3E30"), srgb("#5A4A30"), srgb("#2A2826")]
    for i in range(nx):
        for j in range(ny):
            if rng.random() < 0.08:
                continue
            cx, cy = x + i * (2 * r + 0.03) + rng.uniform(-0.03, 0.03), y + j * (2 * r + 0.03) + rng.uniform(-0.03, 0.03)
            c = jit(rng.choice(cols), rng, 0.08)
            g.lathe([(0.0, z), (r - 0.01, z), (r, z + 0.02), (r, z + h - 0.02), (r - 0.01, z + h), (0.0, z + h)], 12, "m_iron", c, center=(cx, cy, 0), cap_ends=False)
            for f in (0.33, 0.66):
                g.lathe([(r, z + h * f - 0.02), (r + 0.012, z + h * f), (r, z + h * f + 0.02)], 12, "m_iron", _darken(c, 0.85), center=(cx, cy, 0), cap_ends=False)
    for k in range(lying):
        cx, cy = x - 1.0 - k * 0.65, y + rng.uniform(0, 1.5)
        g.push(vg.translate(cx, cy, z + r) @ vg.rot_z(rng.uniform(0, 180)) @ vg.frame((0, 0, 0), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        c = jit(rng.choice(cols), rng, 0.08)
        g.lathe([(0.0, -h / 2), (r, -h / 2), (r, h / 2), (0.0, h / 2)], 12, "m_iron", c, cap_ends=False)
        g.pop()


def derrick(g, x, y, rng, rot=0.0, base=5.6, top=1.4, h=22.0, floor_z=1.1, rig=True, house_len=9.0):
    """A wooden cable-tool derrick of about 1900: four raking legs of sawn timber, girts every couple of metres, braces, a
    crown block on top, standing on its derrick floor. Beside it (local +X) the samson post and walking beam, the belt
    house over the band wheel and the engine house with its stovepipe; local -Y is the derrick's front. Returns the
    world points of the engine's chimney and exhaust."""
    out = {}
    g.push(vg.translate(x, y, 0) @ vg.rot_z(rot))
    col = jit(srgb("#8C8274"), rng, 0.05)
    # the derrick floor: sills and planks
    fw = base / 2 + 0.9
    for s in (-1, 1):
        g.beam((-fw, s * (fw - 0.2), 0.0), (fw, s * (fw - 0.2), 0.0), 0.3, 0.3, "m_timber_bare", jit(TIMBER, rng, 0.06), up=Z)
    for k in range(int(2 * fw / 0.28)):
        yy = -fw + 0.14 + k * 0.28
        g.box((-fw, yy - 0.13, floor_z - 0.08), (fw, yy + 0.13, floor_z), "m_timber_bare", jit(_darken(TIMBER, 0.8), rng, 0.1, 0.03))
    for (sx, sy) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        g.beam((sx * (fw - 0.2), sy * (fw - 0.2), -0.1), (sx * (fw - 0.2), sy * (fw - 0.2), floor_z - 0.08), 0.24, 0.24, "m_timber_bare", jit(TIMBER, rng, 0.06), up=(1, 0, 0))
    hw = lambda z: base / 2 + (top / 2 - base / 2) * (z - floor_z) / h

    def corner(i, z):
        s = [(-1, -1), (1, -1), (1, 1), (-1, 1)][i]
        w = hw(z)
        return np.array([s[0] * w, s[1] * w, z])
    for i in range(4):
        g.beam(corner(i, floor_z), corner(i, floor_z + h), 0.26, 0.26, "m_timber_bare", jit(col, rng, 0.05), up=(1, 0, 0))
    levels = [floor_z + 0.1] + list(np.linspace(floor_z + 2.6, floor_z + h - 0.2, 8))
    for li, z in enumerate(levels):
        for i in range(4):
            a, b = corner(i, z), corner((i + 1) % 4, z)
            mid = (a + b) / 2
            out_n = mid * np.array([1, 1, 0])
            out_n /= np.linalg.norm(out_n)
            g.beam(a + out_n * 0.16, b + out_n * 0.16, 0.12, 0.2, "m_timber_bare", jit(col, rng, 0.06), up=Z, ext=(0.12, 0.12))
        if li + 1 < len(levels):
            z2 = levels[li + 1]
            for i in range(4):
                a0, b0 = corner(i, z), corner((i + 1) % 4, z)
                a1, b1 = corner(i, z2), corner((i + 1) % 4, z2)
                mid = (a0 + b0) / 2
                out_n = mid * np.array([1, 1, 0])
                out_n /= np.linalg.norm(out_n)
                if li % 2 == 0 or li < 3:
                    g.beam(a0 + out_n * 0.2, b1 + out_n * 0.2, 0.07, 0.15, "m_timber_bare", jit(col, rng, 0.07), up=out_n)
                if li < 3:
                    g.beam(b0 + out_n * 0.24, a1 + out_n * 0.24, 0.07, 0.15, "m_timber_bare", jit(col, rng, 0.07), up=out_n)
    zt = floor_z + h
    # the crown: a little platform, the crown block's sheaves, a gin pole
    g.box((-top / 2 - 0.4, -top / 2 - 0.4, zt), (top / 2 + 0.4, top / 2 + 0.4, zt + 0.1), "m_timber_bare", jit(col, rng, 0.06))
    for s in (-1, 1):
        g.beam((-0.5, s * 0.35, zt + 0.1), (0.5, s * 0.35, zt + 0.1), 0.15, 0.25, "m_timber_bare", col, up=Z, anchor="bottom")
    g.push(vg.frame((0.0, 0.0, zt + 0.55), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, -0.08), (0.42, -0.08), (0.42, 0.08), (0.0, 0.08)], 14, "m_iron", srgb("#3A3632"))
    g.pop()
    g.beam((top / 2, 0.0, zt), (top / 2 + 0.2, 0.0, zt + 2.4), 0.1, 0.1, "m_timber_bare", col, up=(0, 1, 0))
    # the drilling line down the middle, the bull wheels on the floor
    ik.rope(g, [(0.0, 0.0, zt + 0.1), (0.0, 0.0, floor_z + 1.2)], r=0.012)
    g.box((-0.25, -0.25, floor_z), (0.25, 0.25, floor_z + 0.5), "m_iron", srgb("#2A2826"))           # the casing head
    for s in (-1, 1):
        g.push(vg.frame((-1.2, s * 1.2, floor_z + 0.9), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        g.lathe([(0.0, -0.06), (0.75, -0.06), (0.75, 0.06), (0.0, 0.06)], 14, "m_timber_bare", jit(col, rng, 0.06))
        g.pop()
    # the walking beam on its samson post, over to the band wheel in the belt house
    if rig:
        sp = base / 2 + 2.2
        for s in (-1, 1):
            g.beam((sp + s * 0.9, 0.0, floor_z), (sp, 0.0, floor_z + 3.6), 0.28, 0.28, "m_timber_bare", jit(col, rng, 0.05), up=(0, 1, 0))
        g.beam((0.4, 0.0, floor_z + 3.7), (sp + 3.0, 0.0, floor_z + 3.95), 0.32, 0.5, "m_timber_bare", jit(_darken(col, 0.85), rng, 0.05), up=Z)
        g.beam((0.4, 0.0, floor_z + 3.7), (0.4, 0.0, floor_z + 1.2), 0.06, 0.06, "m_iron", srgb("#2A2826"), up=(1, 0, 0))
        # the band wheel in the open beyond the beam's tail, the pitman up to the beam, the belt to the engine house
        wx = sp + 3.0
        for s in (-1, 1):
            g.beam((wx - 0.6, -0.4 + s * 0.35, -0.1), (wx, -0.4 + s * 0.35, 2.15), 0.2, 0.2, "m_timber_bare", jit(col, rng, 0.06), up=(0, 1, 0))
            g.beam((wx + 0.6, -0.4 + s * 0.35, -0.1), (wx, -0.4 + s * 0.35, 2.15), 0.2, 0.2, "m_timber_bare", jit(col, rng, 0.06), up=(0, 1, 0))
        g.push(vg.frame((wx, -0.4, 2.1), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        g.lathe([(1.6, -0.12), (1.75, -0.12), (1.75, 0.12), (1.6, 0.12)], 22, "m_timber_bare", jit(col, rng, 0.06), cap_ends=False)
        g.lathe([(0.0, -0.22), (0.25, -0.22), (0.25, 0.22), (0.0, 0.22)], 10, "m_iron", srgb("#2A2826"))
        g.pop()
        for k in range(6):
            a = math.pi * k / 6
            g.beam((wx + 1.62 * math.cos(a), -0.4, 2.1 + 1.62 * math.sin(a)), (wx - 1.62 * math.cos(a), -0.4, 2.1 - 1.62 * math.sin(a)), 0.07, 0.05,
                   "m_timber_bare", jit(col, rng, 0.06), up=(0, 1, 0))
        g.beam((wx, -0.62, 3.0), (wx, -0.4, floor_z + 3.9), 0.08, 0.08, "m_iron", srgb("#2A2826"), up=(1, 0, 0))
        # the engine house, its belt running out of the wall to the band wheel
        ex0, ex1 = sp + 5.2, sp + 5.2 + 4.2
        shed(g, ex0, ex1, -2.0, 2.0, 3.4, 30.0, rng, gaps={0: [(1.0, 2.3, 0.0, 2.2)], 3: [(1.9, 2.9, 1.2, 2.6)]}, col=jit(_darken(TAR, 0.9), rng, 0.05))
        for zb in (0.55, 3.62):
            g.beam((wx + 0.15, -0.4, zb), (ex0 + 0.4, -0.4, 1.9 + (zb - 2.1) * 0.25), 0.3, 0.012, "m_matte", srgb("#2A241E"), up=(0, 0, 1))
        cx = ex1 - 1.0
        stovepipe(g, cx, 1.0, 3.0, 7.5, 0.22, rng)
        out["chimney"] = g.xf((cx, 1.0, 3.0 + 7.5 + 0.25))
        out["steam"] = g.xf((ex0 + 0.8, -2.2, 2.6))
        g.box((ex0 + 1.4, 0.6, 0.25), (ex0 + 1.9, 0.65, 0.65), "emit_hearth", (0.8, 0.8, 0.8))   # the boiler's fire door, seen through the open door
        out["light_firing"] = g.xf((ex0 + 1.65, 0.5, 0.45))
    g.pop()
    return out


# ---------------------------------------------------------------------------------------------------- 1. oil wells 1900
def build_oilwells_1900(seed=1901):
    """industry_oilwells_1900_a: an oil field of about 1900 on 4 x 4 tiles. Three timber derricks, two drilling with their
    walking beams, belt houses and engine houses, one standing idle over a capped well with casing pipe stacked by it;
    wooden stave tanks by the road, sludge pits of black oil, flow lines on low trestles, oil-soaked earth, a tool house,
    barrels, a post-and-rail fence with the gate on the road."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 15.45
    pad = ik.Pad(-E, E, -E, E, z=0.06, step=0.7, seed=seed, relief=0.035, water=BLACK_OIL)
    for (cx, cy, rx, ry) in ((6.5, -6.5, 2.6, 1.6), (12.2, 2.6, 1.4, 1.0)):
        pad.dip(cx, cy, rx * 1.05, ry * 1.05, 0.08, water=False)
    pad.dip(-1.5, 3.8, 1.5, 1.0, 0.06)
    for (cx, cy, rx, ry) in ((-9.0, -13.2, 0.9, 0.5), (3.0, -13.0, 1.1, 0.6)):
        pad.dip(cx, cy, rx, ry, 0.06)
    pad.rut((4.0, -15.4), (4.0, -9.0), 0.25, 0.06)
    pad.rut((6.0, -15.4), (6.0, -9.0), 0.25, 0.06)
    soak = [(-10.0, 9.0, 6.0), (4.0, 0.0, 6.0), (11.5, 10.5, 4.0), (-9.0, -9.0, 6.0), (6.5, -6.5, 4.5)]

    def tint(X, Y):
        k = np.ones_like(X)
        for (cx, cy, r) in soak:
            k = k * (1.0 - 0.45 * np.exp(-((X - cx) ** 2 + (Y - cy) ** 2) / (r * r)))
        return np.stack([k, k * 0.98, k * 0.95], 1)
    pad.tints.append(tint)
    pad.build(g, "m_paving_mud", (0.6, 0.55, 0.5), var=0.22, wet=0.6)
    # the sludge pits: dug pits with a spoil rim, black crude standing in them
    for (cx, cy, rx, ry, rot) in ((6.5, -6.5, 2.6, 1.6, 10.0), (12.2, 2.6, 1.4, 1.0, -25.0)):
        g.push(vg.translate(cx, cy, 0.0) @ vg.rot_z(rot))
        rs = random.Random(int(cx * 7))
        ring = []
        for i in range(20):
            a = 2 * math.pi * i / 20
            wob = 1.0 + 0.08 * math.sin(3 * a + cx) + 0.05 * rs.uniform(-1, 1)
            ring.append((math.cos(a) * wob, math.sin(a) * wob))
        # the spoil rim (flat top, outer slope), then the inner bank down to the crude; each band a ring of quads
        for (k0, z0_, k1, z1_, col_) in ((1.0, 0.14, 1.12, 0.15, (0.48, 0.43, 0.38)), (1.12, 0.15, 1.42, -0.02, (0.55, 0.5, 0.45)),
                                         (0.95, -0.02, 1.0, 0.14, (0.24, 0.21, 0.19))):
            for i in range(20):
                a_, b_ = ring[i], ring[(i + 1) % 20]
                g.add([(a_[0] * rx * k0, a_[1] * ry * k0, z0_), (a_[0] * rx * k1, a_[1] * ry * k1, z1_), (b_[0] * rx * k1, b_[1] * ry * k1, z1_),
                       (b_[0] * rx * k0, b_[1] * ry * k0, z0_)], [(0, 1, 2, 3)], "m_paving_mud", col_)
        g.add([(p[0] * rx * 0.96, p[1] * ry * 0.96, 0.0) for p in ring], [tuple(range(20))], "glass_water_puddle", BLACK_OIL)
        g.pop()
    # the derricks
    d1 = derrick(g, -10.0, 9.2, rng, rot=0.0, house_len=8.5)
    d2 = derrick(g, -1.0, -1.5, rng, rot=0.0, h=21.0, house_len=8.5)
    derrick(g, 11.5, 10.5, rng, rot=90.0, h=19.5, base=5.0, rig=False)
    g.anchor("chimney_a", d1["chimney"])
    g.anchor("chimney_b", d2["chimney"])
    g.anchor("steam_a", d1["steam"])
    g.anchor("steam_b", d2["steam"])
    g.anchor("light_firing", d1["light_firing"])
    # casing pipe stacked by the idle derrick
    for k in range(9):
        L = 6.0
        zz = 0.18 + (k // 4) * 0.2
        yy = 4.6 + (k % 4) * 0.22 + (k // 4) * 0.11
        ik.pipe(g, [(8.5, yy, zz), (8.5 + L, yy, zz)], 0.09, jit(srgb("#3A3632"), rng, 0.1))
    for xx in (9.2, 13.6):
        g.beam((xx, 4.3, 0.04), (xx, 5.7, 0.04), 0.14, 0.12, "m_timber_bare", jit(TIMBER, rng, 0.06), up=Z)
    # the stave tanks by the road, their pump and loading rack
    tanks = [(-11.5, -9.5, 2.7, 4.0), (-5.0, -10.8, 2.4, 3.6), (-11.5, -2.8, 2.2, 3.4)]
    for (tx, ty, r, h) in tanks:
        stave_tank(g, tx, ty, r, h, rng, z0=pad.height(tx, ty) - 0.05)
    # flow lines: each rig's well to the tanks, on low trestles
    pipe_run(g, [(-10.0, 6.0), (-10.0, 1.0), (-11.5, -0.4)], 0.06, rng, z=0.55)
    pipe_run(g, [(-1.0, -4.8), (-1.0, -7.0), (-4.6, -8.2)], 0.06, rng, z=0.55)
    pipe_run(g, [(-8.6, -9.8), (-7.3, -10.4)], 0.07, rng, z=0.7, every=2.0)
    # the loading rack at the road: a timber stage where barrels and tank wagons are filled
    lx0, lx1, ly0, ly1 = 1.5, 8.5, -14.0, -12.2
    for x in np.linspace(lx0, lx1, 4):
        for y in (ly0, ly1):
            g.beam((x, y, -0.1), (x, y, 1.2), 0.2, 0.2, "m_timber_bare", jit(TIMBER, rng, 0.06), up=(1, 0, 0))
    for k in range(int((lx1 - lx0) / 0.3)):
        xx = lx0 + 0.15 + k * 0.3
        g.box((xx - 0.14, ly0 - 0.1, 1.15), (xx + 0.14, ly1 + 0.1, 1.25), "m_timber_bare", jit(_darken(TIMBER, 0.85), rng, 0.1))
    ik.pipe(g, [(-7.3, -10.4, 0.7), (-3.0, -12.4, 0.9), (lx0 + 0.5, (ly0 + ly1) / 2, 1.6), (lx1 - 0.6, (ly0 + ly1) / 2, 1.6)], 0.07, jit(srgb("#2E2B28"), rng, 0.08))
    for x in (3.0, 5.5, 7.8):
        ik.pipe(g, [(x, (ly0 + ly1) / 2, 1.6), (x, ly0 - 0.3, 1.6), (x, ly0 - 0.6, 1.2)], 0.05, jit(srgb("#2E2B28"), rng, 0.08))
    barrel_stack(g, lx0 + 0.6, ly0 + 0.35, 1.25, rng, nx=4, ny=1, layers=2)
    barrel_stack(g, 9.6, -13.8, pad.height(9.6, -13.5), rng, nx=3, ny=2, layers=0)
    barrel_stack(g, -3.4, -6.6, pad.height(-3.4, -6.6), rng, nx=3, ny=1, layers=2, rot=-20)
    # the tool house by the gate
    shed(g, 9.8, 14.4, -9.4, -6.2, 2.8, 30.0, rng, gaps={0: [(1.6, 2.8, 0.0, 2.1)]}, col=jit(srgb("#6A5E50"), rng, 0.05))
    stovepipe(g, 13.6, -6.9, 2.6, 2.2, 0.08, rng, name="chimney_c", guys=False)
    g.anchor("door", (5.0, -15.8, 0.0))
    # a cart, a grindstone, rope
    g.push(vg.translate(13.4, -12.9, pad.height(13.4, -12.9) - 0.03) @ vg.rot_z(-70))
    more.cart(g, 0.0, 0.0, rng, col=jit(srgb("#4A3A2A"), rng, 0.06))
    g.pop()
    # the fence along the road with the gate gap
    ik.rails_fence(g, [(-15.2, -15.15), (2.6, -15.15)], rng)
    ik.rails_fence(g, [(7.4, -15.15), (15.2, -15.15)], rng)
    P = []
    pr = random.Random(seed + 9)
    ik.weeds_along(P, (-15.0, -14.8), (2.4, -14.8), pr, pad.height, every=1.4, off=(0.0, 0.3), side=-1, big=0.0, skip=0.45)
    ik.weeds_along(P, (15.0, 14.9), (-15.0, 14.9), pr, pad.height, every=1.6, off=(0.0, 0.3), side=-1, big=0.0, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.75}


# ---------------------------------------------------------------------------------------------------- 2. refinery 1910
def still(g, x, y, L, r, rng, fire=False, setting_col=(0.82, 0.74, 0.68)):
    """A horizontal cylinder still of about 1910 in its brick setting: the firebox below with an iron door (glowing when
    fired), the shell half bedded in brickwork, a vapour dome and the swan neck to the condenser at +Y. Returns the swan
    neck's end."""
    zc = 2.2
    w = 2 * r + 0.9
    sh = pt.Shell(x - L / 2 - 0.4, y - w / 2, x + L / 2 + 0.4, y + w / 2, -0.2, zc)
    fd = sh.opening(0, 1.1, 0.7, 0.35, 0.6, arch="seg", rise=0.12, arch_n=6, reveal=0.3)
    ash = sh.opening(0, 1.1, 0.5, 0.0, 0.28, reveal=0.3)
    sh.build(g, ("m_brick_red", setting_col), uvoff=(rng.uniform(0, 2), 0), cell=2.0,
             shade=lambda v: (0.72 + 0.28 * min(max(v[2] / 1.2, 0), 1)) * (1.0 - 0.25 * min(max((v[2] - 1.0) / 1.2, 0), 1)))
    g.box((x - L / 2 - 0.45, y - w / 2 - 0.05, zc - 0.12), (x + L / 2 + 0.45, y + w / 2 + 0.05, zc + 0.02), "m_brick_red", _darken(setting_col, 0.75), skip=("z0",))
    g.push(fd)
    if fire:
        g.box((-0.3, 0.25, 0.0), (0.3, 0.3, 0.55), "emit_hearth", (0.35, 0.27, 0.22))
        g.box((-0.36, -0.06, 0.62), (0.3, -0.03, 0.66), "m_iron", srgb("#2A2826"))
        g.push(vg.translate(-0.35, -0.04, 0.0) @ vg.rot_z(-70))
        g.box((0.0, -0.03, 0.0), (0.7, 0.0, 0.6), "m_iron", srgb("#2C2A28"))
        g.pop()
    else:
        g.box((-0.35, 0.0, 0.0), (0.35, 0.04, 0.6), "m_iron", srgb("#2C2A28"))
    g.pop()
    g.push(ash)
    g.box((-0.25, 0.2, 0.0), (0.25, 0.25, 0.28), "nosnow_interior", (0.02, 0.02, 0.02))
    g.pop()
    # the shell on its side, riveted, with dished ends
    g.push(vg.frame((x - L / 2, y, zc + 0.1), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    c = jit(PLATE_PAINT, rng, 0.06)
    g.lathe([(0.0, -0.25), (r * 0.6, -0.2), (r, 0.0), (r, L), (r * 0.6, L + 0.2), (0.0, L + 0.25)], 20, "m_iron_plate", _darken(c, 0.6), cap_ends=False)
    for k in range(1, 4):
        g.lathe([(r, L * k / 4 - 0.03), (r + 0.02, L * k / 4), (r, L * k / 4 + 0.03)], 20, "m_iron_plate", _darken(c, 0.5), cap_ends=False)
    g.pop()
    # the vapour dome and swan neck
    dx = x + L / 2 - 1.2
    g.lathe([(0.0, zc + r), (0.45, zc + r), (0.45, zc + r + 0.7), (0.3, zc + r + 0.85), (0.0, zc + r + 0.9)], 12, "m_iron_plate", _darken(c, 0.55), center=(dx, y, 0),
            cap_ends=False)
    end = (dx + 0.6, y + w / 2 + 1.6, zc + r + 0.3)
    ik.pipe(g, [(dx, y, zc + r + 0.8), (dx, y + 0.6, zc + r + 1.4), (dx + 0.3, y + w / 2 + 0.6, zc + r + 1.0), end], 0.13, srgb("#2C2A28"))
    return end


def build_refinery_1910(seed=1911):
    """industry_refinery_1910_a: an oil refinery of about 1910 on 5 x 5 tiles. A battery of six horizontal fire stills in
    brick settings (one fire door open and glowing), their swan necks into a long condenser box, three slender guyed iron
    chimneys, run-down tanks behind, four riveted storage tanks inside low earth bunds, a barrel-filling shed and a
    cooperage with barrels stacked outside, pipe runs on trestles, an office at the gate, black-stained cinder ground."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 19.45
    pad = ik.Pad(-E, E, -E, E, z=0.08, step=0.7, seed=seed, relief=0.035, water=BLACK_OIL)
    for (cx, cy, rx, ry) in ((-3.0, -6.5, 1.5, 0.8), (9.0, -12.0, 1.0, 0.7), (-14.5, -3.0, 1.1, 0.6)):
        pad.dip(cx, cy, rx, ry, 0.07)
    pad.rut((-2.0, -19.4), (-2.0, -12.0), 0.25, 0.05)
    pad.rut((0.0, -19.4), (0.0, -12.0), 0.25, 0.05)

    def tint(X, Y):
        k = 1.0 - 0.35 * np.exp(-(((X + 1.0) / 12.0) ** 2 + ((Y + 1.5) / 4.0) ** 2))
        k = k * (1.0 - 0.3 * np.exp(-(((X - 9.0) / 9.0) ** 2 + ((Y - 11.0) / 7.0) ** 2)))
        return np.stack([k, k * 0.98, k * 0.96], 1)
    pad.tints.append(tint)
    pad.build(g, "m_paving_cinder", (0.8, 0.78, 0.75), var=0.2, wet=0.5)
    # the still battery along X, fire doors to the front (-Y)
    ends = []
    sy = -2.8
    for i in range(6):
        sx = -15.0 + i * 4.3
        ends.append(still(g, sx, sy, 3.2, 0.95, rng, fire=(i == 2)))
    g.anchor("light_firing", (-15.0 + 2 * 4.3 - 1.6 + 1.1, sy - 1.6, 0.6))
    # the condenser: a long iron box of water on a brick plinth, the worms' ends running down to the run-down house
    cx0, cx1, cy0, cy1 = -17.6, 9.2, 0.6, 2.6
    g.box((cx0, cy0, -0.1), (cx1, cy1, 0.8), "m_brick_red", (0.78, 0.7, 0.64))
    pc = jit(PLATE_PAINT, rng, 0.05)
    for (lo, hi) in (((cx0 + 0.1, cy0 + 0.1, 0.8), (cx1 - 0.1, cy0 + 0.18, 2.6)), ((cx0 + 0.1, cy1 - 0.18, 0.8), (cx1 - 0.1, cy1 - 0.1, 2.6)),
                     ((cx0 + 0.1, cy0 + 0.18, 0.8), (cx0 + 0.18, cy1 - 0.18, 2.6)), ((cx1 - 0.18, cy0 + 0.18, 0.8), (cx1 - 0.1, cy1 - 0.18, 2.6))):
        g.box(lo, hi, "m_iron_plate", pc, skip=("z0",))
    g.box((cx0 + 0.18, cy0 + 0.18, 0.8), (cx1 - 0.18, cy1 - 0.18, 2.45), "nosnow_under", (0.1, 0.1, 0.1), skip=("z0",))
    g.quad((cx0 + 0.18, cy0 + 0.18, 2.47), (cx1 - 0.18, cy0 + 0.18, 2.47), (cx1 - 0.18, cy1 - 0.18, 2.47), (cx0 + 0.18, cy1 - 0.18, 2.47), "glass_water_pond",
           (0.6, 0.6, 0.58))
    for k in range(int((cx1 - cx0) / 1.5)):
        x = cx0 + 0.6 + k * 1.5
        g.box((x - 0.04, cy0 + 0.05, 0.8), (x + 0.04, cy0 + 0.1, 2.6), "m_iron", srgb("#2A2826"))
        g.box((x - 0.04, cy1 - 0.1, 0.8), (x + 0.04, cy1 - 0.05, 2.6), "m_iron", srgb("#2A2826"))
    for e in ends:
        ik.pipe(g, [e, (e[0], cy0 + 0.6, 2.75), (e[0], cy0 + 0.9, 2.4)], 0.12, srgb("#2C2A28"))
    # the run-down house behind: a small brick house, pipes from the worms into it
    rsh = pt.Shell(-17.4, 4.0, -9.4, 7.4, -0.2, 3.4)
    rdoor = rsh.opening(0, 4.0, 1.2, 0.0, 2.2, reveal=0.25)
    rwins = [rsh.opening(0, s, 1.0, 1.0, 1.2, arch="seg", rise=0.12, reveal=0.25) for s in (1.6, 6.4)]
    rsh.build(g, ("m_brick_red", (0.86, 0.8, 0.74)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 1.2, 0), 1))
    g.push(rdoor)
    pt.door(g, 1.2, 2.2, rng, col=jit(srgb("#2E3A30"), rng, 0.05), frame_col=jit(srgb("#2E3A30"), rng, 0.05), planks=True, steps=0, worn=0.5)
    g.pop()
    for f in rwins:
        g.push(f)
        ik.arched_window(g, 1.0, 1.2, 0.12, rng, nx=3, nz=3, broken=0.1)
        g.pop()
    tkr = rf.ridge_piece(-17.4, -9.4, 4.0, 7.4, 3.4, 28.0, "x", (0.0, 0.0), oh=0.25, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.04, seed=seed + 4)
    rf.build(g, [tkr], rf.style("slate", (0.8, 0.8, 0.84), var=0.2), seed=seed + 4)
    for x in np.linspace(-16.0, -11.0, 4):
        ik.pipe(g, [(x, cy1 - 0.1, 1.2), (x, 3.3, 1.0), (x, 4.02, 1.0)], 0.06, srgb("#2E2B28"))
    # three slender guyed chimneys over the still flues
    for k, sx in enumerate((-12.85, -4.25, 4.35)):
        g.box((sx - 0.5, sy + 0.5, 2.0), (sx + 0.5, sy + 1.3, 3.0), "m_brick_red", (0.7, 0.62, 0.58))
        stovepipe(g, sx, sy + 0.9, 3.0, 17.0 + k * 1.5, 0.42, rng, name=f"chimney_{'abc'[k]}", lim=19.2)
    # four riveted storage tanks in earth bunds at the back
    tanks = [(-12.5, 13.2, 4.0, 6.0), (-1.5, 13.2, 4.0, 6.0), (9.5, 13.2, 4.0, 5.4), (14.6, 2.0, 3.0, 4.6)]
    for (tx, ty, r, h) in tanks:
        z0 = pad.height(tx, ty)
        g.lathe([(r + 0.5, -0.1), (r + 0.72, 0.7), (r + 1.08, 0.7), (r + 1.45, -0.1)], 36, "m_paving_mud", (0.55, 0.5, 0.44), center=(tx, ty, 0), cap_ends=False)
        g.lathe([(0.0, z0 + 0.02), (r + 0.55, z0 + 0.02)][::-1], 36, "m_paving_cinder", (0.5, 0.48, 0.46), center=(tx, ty, 0), cap_ends=False)
        riveted_tank(g, tx, ty, r, h, rng, z0=z0, col=jit(TANK_OXIDE if tx < 5 else TANK_BLACK, rng, 0.05))
    pipe_run(g, [(-9.2, 6.0), (9.8, 6.0), (9.8, -5.6)], 0.09, rng, z=0.8)
    pipe_run(g, [(-1.5, 6.0), (-1.5, 8.6)], 0.08, rng, z=0.8, every=2.0)
    pipe_run(g, [(9.0, 6.0), (9.0, 8.6)], 0.08, rng, z=0.8, every=2.0)
    pipe_run(g, [(9.8, 3.0), (11.4, 3.0)], 0.07, rng, z=0.8, every=2.0)
    # the barrel-filling shed and the cooperage at the front, barrels everywhere
    shed(g, 8.0, 17.6, -12.6, -6.6, 3.6, 25.0, rng, gaps={0: [(1.2, 3.6, 0.0, 2.8), (5.6, 8.0, 0.0, 2.8)], 3: [(2.0, 4.0, 0.0, 2.6)]},
         col=jit(srgb("#4A4038"), rng, 0.05))
    ik.pipe(g, [(9.8, -5.6, 0.8), (9.8, -5.6, 3.0), (11.0, -6.2, 3.0), (11.0, -6.62, 2.6)], 0.07, srgb("#2E2B28"))
    barrel_stack(g, 9.2, -16.2, pad.height(9.2, -16.0), rng, nx=5, ny=2, layers=3)
    barrel_stack(g, 14.5, -15.6, pad.height(14.5, -15.5), rng, nx=3, ny=3, layers=0)
    shed(g, -17.8, -10.4, -13.4, -8.6, 3.0, 30.0, rng, gaps={1: [(1.2, 3.4, 0.0, 2.4)]}, col=jit(srgb("#5A4E42"), rng, 0.05))
    stovepipe(g, -11.4, -9.2, 2.6, 3.0, 0.14, rng, name="chimney_d", guys=False)
    for k in range(6):                       # staves stacked to season, hoops on a rack
        g.box((-17.6 + k * 0.5, -15.8, 0.0), (-17.2 + k * 0.5, -14.4, 0.9 + rng.uniform(-0.1, 0.2)), "m_timber_bare", jit(TIMBER, rng, 0.1))
    barrel_stack(g, -14.0, -17.4, pad.height(-14.0, -17.0), rng, nx=4, ny=1, layers=2, rot=8)
    # the office at the gate
    osh = pt.Shell(-9.6, -18.6, -4.4, -15.2, -0.2, 3.0)
    od = osh.opening(1, 1.7, 0.95, 0.0, 2.1, reveal=0.22)
    ow = [osh.opening(0, s, 1.0, 0.9, 1.3, arch="seg", rise=0.1, reveal=0.22) for s in (1.4, 3.8)]
    osh.build(g, ("m_brick_red", (0.88, 0.82, 0.78)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 1.2, 0), 1))
    g.push(od)
    pt.door(g, 0.95, 2.1, rng, col=jit(srgb("#2E3A30"), rng, 0.05), frame_col=mats.WHITE, panels=4, steps=1)
    g.pop()
    for f in ow:
        g.push(f)
        pt.window(g, 1.0, 1.3, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="stone", interior="blind")
        g.pop()
    orf = rf.ridge_piece(-9.6, -4.4, -18.6, -15.2, 3.0, 35.0, "x", (0.0, 0.0), oh=0.25, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.03, seed=seed + 5)
    rf.build(g, [orf], rf.style("slate", (0.82, 0.82, 0.86), var=0.18), seed=seed + 5)
    pt.chimney(g, -5.2, -16.9, orf.height(-5.2, -16.9) - 0.4, orf.z_ridge + 0.6, 0.5, 0.45, "m_brick_red", (0.86, 0.8, 0.78), 1, [orf], rng, "chimney_e")
    # the boundary: a brick wall along the road with the gate
    pt.low_wall(g, (-19.25, -19.2), (-3.4, -19.2), rng, h=2.0, th=0.3, slot="m_brick_red", col=(0.78, 0.72, 0.68), coping=ik.STONE_GREY, piers=False)
    pt.low_wall(g, (1.4, -19.2), (19.25, -19.2), rng, h=2.0, th=0.3, slot="m_brick_red", col=(0.78, 0.72, 0.68), coping=ik.STONE_GREY, piers=False)
    for gx in (-3.4, 1.4):
        g.box((gx - 0.35, -19.45, -0.2), (gx + 0.35, -18.9, 2.6), "m_brick_red", (0.76, 0.7, 0.66), bevel=True)
        g.box((gx - 0.4, -19.44, 2.6), (gx + 0.4, -18.86, 2.74), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    pt.iron_gate(g, (-3.0, -19.1), (-1.0, -19.05), h=1.8)
    g.anchor("door", (-1.0, -20.0, 0.0))
    P = []
    pr = random.Random(seed + 9)
    ik.weeds_along(P, (-19.0, -18.8), (-3.8, -18.8), pr, pad.height, every=1.5, off=(0.0, 0.25), side=-1, big=0.0, skip=0.5)
    ik.weeds_along(P, (19.0, 19.0), (-19.0, 19.0), pr, pad.height, every=1.6, off=(0.0, 0.3), side=-1, big=0.0, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.8}


# ---------------------------------------------------------------------------------------------------- 3. fuel depot 1920
def build_fueldepot_1920(seed=1921):
    """industry_fueldepot_1920_a: a fuel depot of about 1920 on 3 x 3 tiles. Two big riveted tanks and a smaller one
    inside a grassed earth bund, a catwalk between their roofs, caged ladders; a drum-filling shed of brick and corrugated
    iron with drums stacked outside, a road tanker stand with its swing pipe at the front, a small office, pipes on
    trestles, a fence along the road."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 11.45
    pad = ik.Pad(-E, E, -E, E, z=0.06, step=0.6, seed=seed, relief=0.03, water=BLACK_OIL)
    for (cx, cy, rx, ry) in ((2.6, -8.3, 1.0, 0.6), (-8.5, -4.8, 0.8, 0.5)):
        pad.dip(cx, cy, rx, ry, 0.06)

    def tint(X, Y):
        k = 1.0 - 0.4 * np.exp(-(((X - 3.0) / 3.0) ** 2 + ((Y + 8.0) / 2.0) ** 2))
        return np.stack([k, k * 0.98, k * 0.96], 1)
    pad.tints.append(tint)
    # the bund: an earth bank round the tank yard at the back, grassed by the weeds
    bx0, bx1, by0, by1 = -11.0, 11.0, -1.0, 11.0
    pad.bumps.append(lambda X, Y: 0.9 * np.clip(1.0 - np.abs(np.minimum.reduce([X - bx0, bx1 - X, Y - by0, by1 - Y]) - 0.9) / 0.9, 0, 1)
                     * ((X > bx0 - 0.1) & (X < bx1 + 0.1) & (Y > by0 - 0.1) & (Y < by1 + 0.1)))
    pad.build(g, OILY_SLOT if _OILY else "m_paving_cinder", OILY if _OILY else (0.8, 0.78, 0.75), var=0.2, wet=0.5)
    tanks = [(-5.0, 5.2, 3.9, 7.0), (5.2, 5.2, 3.9, 7.0)]
    tops = []
    for (tx, ty, r, h) in tanks:
        z0 = pad.height(tx, ty)
        g.lathe([(r + 0.25, z0 - 0.05), (r + 0.25, z0 + 0.25), (0.0, z0 + 0.25)], 36, "m_stone_concrete", (0.7, 0.69, 0.66), center=(tx, ty, 0), cap_ends=False)
        riveted_tank(g, tx, ty, r, h, rng, z0=z0 + 0.25, name=f"tank_{'ab'[len(tops)]}", col=jit(TANK_GREY, rng, 0.04))
        tops.append((tx, ty, z0 + 0.25 + h))
    # the catwalk between the two roofs
    za = max(tops[0][2], tops[1][2]) + 0.45
    ax, bx = tops[0][0] + 3.2, tops[1][0] - 3.2
    g.box((ax, 4.8, za - 0.08), (bx, 5.6, za), "m_iron", srgb("#3A3A36"))
    for yy in (4.8, 5.6):
        g.beam((ax, yy, za + 1.0), (bx, yy, za + 1.0), 0.04, 0.04, "m_iron", srgb("#3A3A36"), up=Z)
        for x in np.linspace(ax, bx, 4):
            g.beam((x, yy, za), (x, yy, za + 1.0), 0.03, 0.03, "m_iron", srgb("#3A3A36"), up=(1, 0, 0))
    # the pump house just in front of the bund, pipes over the bank from the tanks
    psh = pt.Shell(-1.6, -3.6, 1.6, -1.1, -0.2, 2.6)
    pd = psh.opening(0, 1.6, 0.9, 0.0, 2.0, reveal=0.2)
    psh.build(g, ("m_brick_red", (0.84, 0.78, 0.74)), uvoff=(rng.uniform(0, 2), 0), cell=2.0)
    g.push(pd)
    pt.door(g, 0.9, 2.0, rng, col=jit(srgb("#3A4A3A"), rng, 0.05), frame_col=jit(srgb("#3A4A3A"), rng, 0.05), planks=True, steps=0, worn=0.5)
    g.pop()
    for k in range(5):
        ya, yb = -3.6 - 0.25 + k * 0.62, -3.6 - 0.25 + (k + 1) * 0.62 + 0.02
        ik.corrugated(g, (-1.85, yb, 2.55), (-1.85, ya, 2.55), (0.0, ya, 3.15), jit((0.8, 0.78, 0.76), rng, 0.12, 0.04))
        ik.corrugated(g, (1.85, ya, 2.55), (1.85, yb, 2.55), (0.0, yb, 3.15), jit((0.8, 0.78, 0.76), rng, 0.12, 0.04))
    for (yg, sgn) in ((-3.6, -1), (-1.1, 1)):
        pts = [(-1.6, yg + sgn * 0.004, 2.55), (1.6, yg + sgn * 0.004, 2.55), (0.0, yg + sgn * 0.004, 3.15)]
        g.add(pts if sgn < 0 else pts[::-1], [(0, 1, 2)], "m_brick_red", (0.84, 0.78, 0.74))
    for tx in (-5.0, 5.2):
        sgn = -1 if tx < 0 else 1
        ik.pipe(g, [(tx, 1.3, 0.55), (tx, 0.4, 1.4), (tx, -0.6, 1.4), (sgn * 1.8, -1.8, 0.7), (sgn * 1.6, -1.8, 0.7)], 0.1, jit(srgb("#2E2B28"), rng, 0.08))
    pipe_run(g, [(0.6, -3.7), (0.6, -6.0), (3.0, -6.0)], 0.08, rng, z=0.7, every=2.5)
    pipe_run(g, [(-0.8, -3.7), (-0.8, -5.7), (-2.7, -5.7)], 0.06, rng, z=0.7, every=2.5)
    # the road tanker stand: a timber stage with a swing pipe, the concrete apron under it
    g.box((1.4, -11.4, -0.1), (6.6, -6.8, 0.1), "m_stone_concrete", (0.66, 0.65, 0.62))
    for x in (3.0, 5.0):
        for y in (-6.6, -5.4):
            g.beam((x, y, -0.1), (x, y, 2.6), 0.22, 0.22, "m_timber_bare", jit(TIMBER, rng, 0.06), up=(1, 0, 0))
    g.box((2.8, -6.8, 2.6), (5.2, -5.2, 2.72), "m_timber_bare", jit(_darken(TIMBER, 0.85), rng, 0.06))
    ik.pipe(g, [(3.0, -6.0, 0.7), (3.0, -6.0, 3.0), (4.0, -6.0, 3.2), (4.0, -8.4, 3.0), (4.0, -8.6, 2.3)], 0.08, jit(srgb("#3A3632"), rng, 0.08))
    g.anchor("loading_a", (4.0, -8.8, 2.2))
    # a small paraffin tank between the shed and the stand
    riveted_tank(g, -0.6, -9.0, 1.4, 3.4, rng, z0=pad.height(-0.6, -9.0), rail=False, courses=1.2, col=jit(TANK_OXIDE, rng, 0.05))
    # the drum-filling shed: brick below, corrugated iron above, its door to the yard, drums stacked in front
    dx0, dx1, dy0, dy1 = -10.8, -2.9, -7.4, -4.0
    dsh = pt.Shell(dx0, dy0, dx1, dy1, -0.2, 1.2)
    dsh.opening(0, 4.0, 3.2, 0.0, 1.19, reveal=0.2)
    dsh.build(g, ("m_brick_red", (0.8, 0.74, 0.7)), uvoff=(rng.uniform(0, 2), 0), cell=2.0)
    for (a_, b_) in (((dx0, dy0), (dx1, dy0)), ((dx1, dy0), (dx1, dy1)), ((dx1, dy1), (dx0, dy1)), ((dx0, dy1), (dx0, dy0))):
        a_, b_ = np.array(a_), np.array(b_)
        L = np.linalg.norm(b_ - a_)
        t = (b_ - a_) / L
        n = np.array([t[1], -t[0]])
        m = max(1, int(L / 0.76))
        for k in range(m):
            pa = a_ + t * L * k / m + n * 0.01
            pb = a_ + t * L * (k + 1) / m + n * 0.01
            if abs(n[1] + 1) < 1e-6 and 2.3 < (pa[0] - dx0) < 5.6:
                continue                                   # the open door
            ik.corrugated(g, (pa[0], pa[1], 1.15), (pb[0], pb[1], 1.15), (pb[0], pb[1], 3.4), jit((0.82, 0.8, 0.78), rng, 0.12, 0.04))
    g.add([(dx0 + 2.4, dy0 + 0.6, 0.0), (dx0 + 5.6, dy0 + 0.6, 0.0), (dx0 + 5.6, dy0 + 0.6, 3.3), (dx0 + 2.4, dy0 + 0.6, 3.3)], [(0, 1, 2, 3)], "nosnow_interior",
          (0.03, 0.03, 0.03))
    th = math.radians(12)
    zr = 3.4 + (dy1 - dy0) / 2 * math.tan(th)
    ym = (dy0 + dy1) / 2
    m = int((dx1 - dx0 + 0.4) / 0.76) + 1
    for k in range(m):
        xa, xb = dx0 - 0.2 + k * 0.76, dx0 - 0.2 + (k + 1) * 0.76 + 0.02
        ik.corrugated(g, (xa, dy0 - 0.25, 3.35), (xb, dy0 - 0.25, 3.35), (xb, ym, zr), jit((0.78, 0.76, 0.74), rng, 0.14, 0.05))
        ik.corrugated(g, (xb, dy1 + 0.25, 3.35), (xa, dy1 + 0.25, 3.35), (xa, ym, zr), jit((0.78, 0.76, 0.74), rng, 0.14, 0.05))
    for (xg, sgn) in ((dx0, -1), (dx1, 1)):
        pts = [(xg + sgn * 0.012, dy0, 3.4), (xg + sgn * 0.012, dy1, 3.4), (xg + sgn * 0.012, ym, zr)]
        g.add(pts[::-1] if sgn < 0 else pts, [(0, 1, 2)], "m_corrugated", (0.8, 0.78, 0.76), uv=[(p[1], p[2]) for p in pts])
    drum_stack(g, -10.4, -10.6, pad.height(-10.4, -10.6) - 0.02, rng, nx=3, ny=3, lying=0)
    drum_stack(g, -6.2, -10.0, pad.height(-6.2, -10.0) - 0.02, rng, nx=4, ny=2, lying=2)
    drum_stack(g, -3.6, -10.8, pad.height(-3.6, -10.8) - 0.02, rng, nx=2, ny=2)
    # the office: a small brick hut with a hipped slate roof by the gate
    osh = pt.Shell(7.6, -10.8, 10.8, -7.4, -0.2, 2.8)
    od = osh.opening(3, 1.7, 0.9, 0.0, 2.05, reveal=0.2)
    ow = osh.opening(0, 1.6, 1.1, 0.9, 1.2, reveal=0.2)
    osh.build(g, ("m_brick_red", (0.88, 0.82, 0.78)), uvoff=(rng.uniform(0, 2), 0), cell=2.0)
    g.push(od)
    pt.door(g, 0.9, 2.05, rng, col=jit(srgb("#3A4A3A"), rng, 0.05), frame_col=mats.WHITE, panels=4, steps=1)
    g.pop()
    g.push(ow)
    pt.window(g, 1.1, 1.2, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="stone", interior="blind")
    g.pop()
    orf = rf.ridge_piece(7.6, 10.8, -10.8, -7.4, 2.8, 35.0, "x", (1.0, 1.0), oh=0.25, sag=0.02, seed=seed + 5)
    rf.build(g, [orf], rf.style("slate", (0.82, 0.82, 0.86), var=0.18), seed=seed + 5)
    pt.chimney(g, 10.2, -8.0, orf.height(10.2, -8.0) - 0.4, orf.z_ridge + 0.5, 0.45, 0.42, "m_brick_red", (0.86, 0.8, 0.78), 1, [orf], rng, "chimney_a")
    # the fence and gate on the road
    ik.rails_fence(g, [(-11.2, -11.2), (0.8, -11.2)], rng, h=1.2)
    ik.rails_fence(g, [(7.2, -11.2), (11.2, -11.2)], rng, h=1.2)
    g.anchor("door", (4.0, -12.0, 0.0))
    P = []
    pr = random.Random(seed + 9)
    for (a, b) in (((bx0 + 0.4, by1 - 0.4), (bx1 - 0.4, by1 - 0.4)), ((bx0 + 0.4, by0 + 0.4), (-2.0, by0 + 0.4)), ((2.0, by0 + 0.4), (bx1 - 0.4, by0 + 0.4)),
                   ((bx0 + 0.4, by0 + 0.4), (bx0 + 0.4, by1 - 0.4)), ((bx1 - 0.4, by1 - 0.4), (bx1 - 0.4, by0 + 0.4))):
        ik.weeds_along(P, a, b, pr, pad.height, every=1.3, off=(-0.25, 0.25), side=1, big=0.0, skip=0.45)
    return {"main": g, "parts": [], "plants": P, "age": 0.7}


# ---------------------------------------------------------------------------------------------------- registry entries
_N = (" Front (-Y) is the road side with the gate (anchor door). Origin at the middle of the footprint on the levelled yard (z = 0). Vertex "
      "colour RGB is the tint and must multiply base colour. The yard's own ground is part of the mesh and covers the whole footprint a few cm "
      "proud, its rim sunk 7 cm below z = 0; oil puddles are flat sheets on slot glass_water_puddle set into hollows of it.")

ASSETS = {
    "industry_oilwells_1900_a": dict(
        build=build_oilwells_1900, category="building", footprint=[4, 4], footprint_m=[32.0, 32.0], age=0.75, bevel=0.008, strict=True,
        extra=dict(industry="oil_wells", era="brick_and_steam", years=[1880, 1960], cargo={"produces": ["oil"]}),
        cam={"far": dict(shot=(190.0, 135.0, 1.4, 40.0), target=(0, 0, 7.0)), "near": dict(shot=(56.0, 85.0, 2.0, 24.0), target=(-3, -6, 6.0))},
        notes="An oil field of about 1900 on 4 x 4 tiles: three timber cable-tool derricks (about 23 m to the crown block) on their derrick floors, two "
              "drilling with a walking beam on its samson post, the band wheel and its belt from a weatherboarded engine house with a guyed "
              "stovepipe, one idle over a capped well with casing pipe stacked by it; three wooden stave tanks with iron hoops near the road, flow "
              "lines on low timber trestles, a timber loading stage with filling pipes and barrels by the gate, sludge pits of black oil, "
              "oil-soaked earth, a tool house, a cart, a post-and-rail fence. Anchors: chimney_a, chimney_b (the engine houses' stovepipes), "
              "chimney_c (the tool house stove), steam_a, steam_b (exhaust beside the engine houses), light_firing (a boiler fire), door." + _N),
    "industry_refinery_1910_a": dict(
        build=build_refinery_1910, category="building", footprint=[5, 5], footprint_m=[40.0, 40.0], age=0.8, bevel=0.008, strict=True,
        extra=dict(industry="refinery", era="brick_and_steam", years=[1890, 1955], cargo={"accepts": ["oil"], "produces": ["fuel"]}),
        cam={"far": dict(shot=(220.0, 135.0, 1.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(60.0, 85.0, 2.0, 24.0), target=(-6, -6, 4.0))},
        notes="An oil refinery of about 1910 on 5 x 5 tiles: a battery of six horizontal fire stills in brick settings along the middle (fire doors to "
              "the front, one open and glowing: emit_hearth, anchor light_firing), their swan necks into a long iron condenser box of water, a brick "
              "run-down house behind, three slender guyed iron chimneys of 17 to 20 m, four riveted storage tanks in low earth bunds at the back, pipe "
              "runs on trestles, a barrel-filling shed and a cooperage of weatherboard and corrugated iron with barrels stacked outside, a brick "
              "office at the gate, black-stained cinder ground, a brick boundary wall with an iron gate. Anchors: chimney_a..c (the still stacks: "
              "dark smoke), chimney_d (the cooperage stove), chimney_e (the office), light_firing, door." + _N),
    "industry_fueldepot_1920_a": dict(
        build=build_fueldepot_1920, category="building", footprint=[3, 3], footprint_m=[24.0, 24.0], age=0.7, bevel=0.008, strict=True,
        extra=dict(industry="fuel_depot", era="deco_and_wire", years=[1905, 1975], cargo={"accepts": ["fuel"]}),
        cam={"far": dict(shot=(160.0, 135.0, 1.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(46.0, 85.0, 2.0, 24.0), target=(0, -6, 3.0))},
        notes="A fuel depot of about 1920 on 3 x 3 tiles: two riveted storage tanks of 8.4 m on concrete rings inside a grassed earth bund, a "
              "catwalk between their roofs, caged ladders, a small brick pump house in the bund's front, a smaller paraffin tank, a road tanker stand "
              "of timber with a swing pipe over a concrete apron (anchor loading_a at the pipe's mouth), a drum-filling shed of brick and corrugated "
              "iron with drums stacked by its open door, a small brick office with a hipped slate roof, pipes on trestles, a post-and-rail fence "
              "with the gate on the road. Anchors: tank_a, tank_b (roof centres), chimney_a (the office stove), loading_a, door." + _N),
}


# ==================================================================================================== the modern set
_OILFIELD = _night3("oilfield_ground")
_CLAD = _night3("cladding_profiled")
_PIPECLAD = _night3("pipe_cladding")
# pale dry earth and gravel with oil spills, round wells (weathers as paving)
ik.slot("m_paving_oilfield", tex=_OILFIELD, tile=9.0, rough=(0.86, -0.06, 0.04), flat=srgb("#7A6E5E"), normal=0.8)
# faded profiled steel cladding of sheds and canopies, and the aluminium sheet round insulated pipes and columns
ik.slot("m_clad_profiled", tex=_CLAD, tile=3.0, rough=(0.55, -0.05, 0.04), flat=srgb("#7E8677"), normal=0.8)
ik.slot("m_clad_alu", tex=_PIPECLAD, tile=3.0, rough=(0.45, -0.05, 0.04), flat=srgb("#9A9C9A"), normal=0.6)
# the same painted plate levelled light: white gloss paint (fuel depots, spheres) and aluminium paint (refinery tanks)
ik.slot("m_iron_tank_white", tex=_TANK, tile=4.0, rough=(0.45, -0.05, 0.04), flat=srgb("#D9D9D3"), normal=0.45, mean="#D9D9D3", sat=0.08)
ik.slot("m_iron_tank_silver", tex=_TANK, tile=4.0, rough=(0.4, -0.05, 0.04), flat=srgb("#B4B7B5"), normal=0.45, mean="#B4B7B5", sat=0.1)
PAINT_WHITE = (0.92, 0.92, 0.9)
PAINT_SILVER = (0.95, 0.96, 0.96)
RUST = srgb("#7A4A2E")
OILFIELD = (0.95, 0.93, 0.9) if _OILFIELD else (1.0, 1.0, 1.0)
CLAD = (0.95, 0.95, 0.94) if _CLAD else (1.0, 1.0, 1.0)
CLADA = (0.95, 0.95, 0.95) if _PIPECLAD else (1.0, 1.0, 1.0)
STEEL = srgb("#4A4C4A")                 # structural steel, painted grey, weathered
GALV = srgb("#8C8E8A")                  # galvanised fence and handrail
JACK_PAINT = srgb("#3C4838")            # pumpjacks: a dull field green
WARN = srgb("#B8962E")                  # faded safety yellow


def railing(g, pts, z, rng, h=1.05, col=None, post=1.8, closed=False):
    """A two-rail pipe handrail along the polyline pts (x, y) standing on z."""
    col = col or GALV
    P = list(pts) + ([pts[0]] if closed else [])
    for a, b in zip(P[:-1], P[1:]):
        a, b = np.array([a[0], a[1], z]), np.array([b[0], b[1], z])
        L = np.linalg.norm(b - a)
        n = max(1, int(round(L / post)))
        for i in range(n + (0 if closed else 1)):
            p = a + (b - a) * i / n
            g.beam(p, p + Z * h, 0.045, 0.045, "m_iron", col, up=(1, 0, 0))
        for zz in (h * 0.5, h):
            g.beam(a + Z * zz, b + Z * zz, 0.04, 0.04, "m_iron", col, up=Z)


def ring_rail(g, x, y, r, z, rng, h=1.05, col=None, n=None):
    """A handrail round a circular platform or roof edge: two rings and posts."""
    col = col or GALV
    n = n or max(8, int(2 * math.pi * r / 2.0))
    segs = max(16, int(2 * math.pi * r / 0.6))
    for zz in (z + h * 0.5, z + h):
        g.lathe([(r - 0.02, zz - 0.02), (r + 0.02, zz - 0.02), (r + 0.02, zz + 0.02), (r - 0.02, zz + 0.02)], segs, "m_iron", col, center=(x, y, 0), cap_ends=False)
    for k in range(n):
        a = 2 * math.pi * k / n
        p = (x + r * math.cos(a), y + r * math.sin(a))
        g.beam((p[0], p[1], z), (p[0], p[1], z + h), 0.04, 0.04, "m_iron", col, up=(1, 0, 0))


def cage_ladder(g, x, y, ang, z0, z1, rng, col=None, out=0.35):
    """A caged steel ladder up the side of a vessel at angle ang (radians) from its centre's tangent plane."""
    col = col or STEEL
    nx, ny = math.cos(ang), math.sin(ang)
    tx, ty = -ny, nx
    for s in (-1, 1):
        g.beam((x + tx * s * 0.22, y + ty * s * 0.22, z0), (x + tx * s * 0.22, y + ty * s * 0.22, z1), 0.05, 0.03, "m_iron", col, up=(nx, ny, 0))
    for zz in np.arange(z0 + 0.3, z1, 0.3):
        g.beam((x - tx * 0.22, y - ty * 0.22, zz), (x + tx * 0.22, y + ty * 0.22, zz), 0.02, 0.02, "m_iron", col, up=Z)
    for zz in np.arange(z0 + 2.4, z1, 0.9):
        pts = [np.array((x + nx * out * math.sin(u) + tx * 0.36 * math.cos(u), y + ny * out * math.sin(u) + ty * 0.36 * math.cos(u), zz)) for u in np.linspace(0, math.pi, 7)]
        g.tube(pts, 0.014, "m_iron", col, segs=4)
    for u in (0.5, 1.57, 2.64):
        p0 = np.array((x + nx * out * math.sin(u) + tx * 0.36 * math.cos(u), y + ny * out * math.sin(u) + ty * 0.36 * math.cos(u), z0 + 2.4))
        g.beam(p0, p0 + Z * (z1 - z0 - 2.4), 0.03, 0.01, "m_iron", col, up=(nx, ny, 0))


def chainlink(g, pts, rng, h=2.1, z=0.0, post=3.0, gate=None):
    """A security fence of galvanised posts, a top rail and line wires along the polyline pts; gate=(s0, s1) leaves a gap
    on the first segment measured from its start."""
    for si, (a, b) in enumerate(zip(pts[:-1], pts[1:])):
        a, b = np.array([a[0], a[1], z]), np.array([b[0], b[1], z])
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        spans = [(0.0, L)]
        if gate is not None and si == 0:
            spans = [(0.0, gate[0]), (gate[1], L)]
        for (s0, s1) in spans:
            if s1 - s0 < 0.3:
                continue
            n = max(1, int(round((s1 - s0) / post)))
            for i in range(n + 1):
                p = a + t * (s0 + (s1 - s0) * i / n)
                g.beam(p - Z * 0.2, p + Z * h, 0.06, 0.06, "m_iron", jit(GALV, rng, 0.05), up=(1, 0, 0))
                g.beam(p + Z * h, p + Z * (h + 0.45) + np.array([-t[1], t[0], 0]) * 0.3, 0.04, 0.04, "m_iron", GALV, up=(1, 0, 0))   # barbed-wire arm
            pa, pb = a + t * s0, a + t * s1
            for zz in (0.1, h * 0.5, h):
                g.beam(pa + Z * zz, pb + Z * zz, 0.03 if zz != h else 0.045, 0.03 if zz != h else 0.045, "m_iron", GALV, up=Z)


def flowline(g, pts, r, rng, z=0.35, every=4.0, col=None):
    """A pipe on concrete sleeper blocks just above the ground."""
    col = col or jit(STEEL, rng, 0.08)
    P = [np.array([p[0], p[1], z]) for p in pts]
    ik.pipe(g, P, r, col)
    for a, b in zip(P[:-1], P[1:]):
        L = np.linalg.norm(b - a)
        n = max(1, int(L / every))
        for i in range(n + 1):
            q = a + (b - a) * i / n
            g.box((q[0] - 0.2, q[1] - 0.2, -0.1), (q[0] + 0.2, q[1] + 0.2, z - r), "m_stone_concrete", (0.72, 0.71, 0.68))


def tank_modern(g, x, y, r, h, rng, col, z0=0.0, roof="cone", ladder=True, name=None, slot="m_iron_tank"):
    """A welded steel storage tank: courses of the painted tank plate, a wind girder, a fixed cone roof with a handrail
    round its edge and a caged ladder, or a floating roof (open top, the deck down inside, a rolling ladder, the inside
    of the shell showing)."""
    n = max(32, int(2 * math.pi * r / 0.55))
    nc = max(3, int(round(h / 2.4)))
    for i in range(nc):
        za, zb = z0 + h * i / nc, z0 + h * (i + 1) / nc
        k = rng.uniform(0.985, 1.01)                 # welded courses of one paint: no banding
        g.lathe([(r, za), (r, zb)], n, slot, tuple(c * k for c in col), center=(x, y, 0), cap_ends=False, uvoff=(rng.uniform(0, 3), 0))
        if i:                                        # rust bleeding from the weld seam, a few short runs
            for _ in range(rng.randint(2, 5)):
                b = rng.uniform(0, 2 * math.pi)
                w = rng.uniform(0.04, 0.14)
                L = rng.uniform(0.25, 1.1)
                rr = r + 0.008
                topc = tuple(c * f for c, f in zip(RUST, (1.0, 1.0, 1.0)))
                pts = [(x + rr * math.cos(b - w / rr / 2), y + rr * math.sin(b - w / rr / 2), za - L), (x + rr * math.cos(b + w / rr / 2), y + rr * math.sin(b + w / rr / 2), za - L),
                       (x + rr * math.cos(b + w / rr / 2), y + rr * math.sin(b + w / rr / 2), za + 0.02), (x + rr * math.cos(b - w / rr / 2), y + rr * math.sin(b - w / rr / 2), za + 0.02)]
                g.add(pts, [(0, 1, 2, 3)], slot, np.array([col, col, topc, topc]))
    # the darker band at the foot: splash, dust and damp where the tank meets its ring
    g.lathe([(r + 0.006, z0 + 0.05), (r + 0.006, z0 + 0.75)], n, slot, _darken(col, 0.62), center=(x, y, 0), cap_ends=False)
    g.lathe([(r + 0.006, z0 + 0.75), (r + 0.006, z0 + 1.2)], n, slot, _darken(col, 0.85), center=(x, y, 0), cap_ends=False)
    g.lathe([(r, z0 - 0.15), (r + 0.25, z0 - 0.15), (r + 0.25, z0 + 0.05), (r, z0 + 0.05)], n, "m_stone_concrete", (0.72, 0.71, 0.68), center=(x, y, 0), cap_ends=False)
    zg = z0 + h - (0.9 if roof == "floating" else 0.35)
    gw = min(0.7, 0.12 * r)                       # the wind girder: a walkway on a big tank, a stiffening angle on a small one
    g.lathe([(r, zg - 0.05), (r + gw, zg - 0.05), (r + gw, zg + 0.04), (r, zg + 0.04)], n, "m_iron", _darken(col, 0.8), center=(x, y, 0), cap_ends=False)
    if roof == "cone":
        rise = r * 0.1
        g.lathe([(r + 0.05, z0 + h - 0.02), (r + 0.05, z0 + h + 0.05), (0.6, z0 + h + rise), (0.6, z0 + h + rise + 0.15), (0.0, z0 + h + rise + 0.15)], n,
                slot, _darken(col, 0.9), center=(x, y, 0), cap_ends=False)
        ring_rail(g, x, y, r - 0.1, z0 + h + rise * 0.1, rng)
        for k in range(3):                      # vents and a gauge hatch
            a = rng.uniform(0, 2 * math.pi)
            rr = rng.uniform(0.3, 0.7) * r
            zz = z0 + h + rise * (1 - rr / r)
            g.lathe([(0.0, zz), (0.2, zz), (0.2, zz + 0.4), (0.3, zz + 0.45), (0.0, zz + 0.5)], 8, "m_iron", _darken(col, 0.7),
                    center=(x + rr * math.cos(a), y + rr * math.sin(a), 0))
        top = z0 + h + rise * 0.1
    else:
        # open top: the inside of the shell, the deck floating 2 m down, its seal, a drain, a rolling ladder
        g.lathe([(r - 0.012, z0 + h), (r - 0.012, z0 + h - 3.0)], n, slot, _darken(col, 0.55), center=(x, y, 0), cap_ends=False)
        zd = z0 + h - 2.2
        g.lathe([(0.0, zd), (r - 0.05, zd)][::-1], n, slot, _darken(col, 0.45), center=(x, y, 0), cap_ends=False)
        g.lathe([(r - 0.6, zd), (r - 0.6, zd + 0.3), (r - 0.05, zd + 0.3), (r - 0.05, zd)][::-1], n, "m_iron", (0.08, 0.08, 0.08), center=(x, y, 0), cap_ends=False)
        g.lathe([(r - 0.012, z0 + h - 0.02), (r + 0.06, z0 + h - 0.02), (r + 0.06, z0 + h + 0.1), (r - 0.012, z0 + h + 0.1)], n, "m_iron", _darken(col, 0.8),
                center=(x, y, 0), cap_ends=False)
        ring_rail(g, x, y, r + gw - 0.2, zg + 0.04, rng)
        a = rng.uniform(0, 2 * math.pi)
        p0 = np.array([x + (r - 0.3) * math.cos(a), y + (r - 0.3) * math.sin(a), z0 + h])
        p1 = np.array([x + (r * 0.35) * math.cos(a), y + (r * 0.35) * math.sin(a), zd + 0.3])
        side = np.array([-math.sin(a), math.cos(a), 0.0])
        for s in (-1, 1):
            g.beam(p0 + side * s * 0.35, p1 + side * s * 0.35, 0.06, 0.12, "m_iron", STEEL, up=Z)
        for f in np.linspace(0.08, 0.92, 9):
            q = p0 + (p1 - p0) * f
            g.beam(q - side * 0.35, q + side * 0.35, 0.04, 0.04, "m_iron", STEEL, up=Z)
        top = zg + 0.04
        for k in range(2):                      # damp on the deck where rain stood: a shade darker, ragged
            b = rng.uniform(0, 2 * math.pi)
            rr = rng.uniform(0.2, 0.55) * r
            cx_, cy_ = x + rr * math.cos(b), y + rr * math.sin(b)
            rad = rng.uniform(0.6, 1.4)
            m = 11
            pts = [(cx_ + rad * (1 + 0.3 * math.sin(3 * u + k) + 0.15 * math.cos(5 * u)) * math.cos(u), cy_ + rad * 0.7 * (1 + 0.25 * math.cos(2 * u + k)) * math.sin(u), zd + 0.006)
                   for u in np.linspace(0, 2 * math.pi, m, endpoint=False)]
            g.add(pts, [tuple(range(m))], slot, _darken(col, 0.36))
    if ladder:
        a = rng.uniform(0, 2 * math.pi)
        cage_ladder(g, x + (r + 0.35) * math.cos(a), y + (r + 0.35) * math.sin(a), a, z0, top + 1.0, rng)
    for k in range(rng.randint(3, 6)):        # soft runs down the shell
        b = rng.uniform(0, 2 * math.pi)
        w = rng.uniform(0.1, 0.35)
        L = rng.uniform(1.0, h * 0.8)
        rr = r + 0.02
        topc = _darken(col, rng.uniform(0.6, 0.78))
        bot = _darken(col, 0.97)
        pts = [(x + rr * math.cos(b - w / rr / 2), y + rr * math.sin(b - w / rr / 2), z0 + h - L), (x + rr * math.cos(b + w / rr / 2), y + rr * math.sin(b + w / rr / 2), z0 + h - L),
               (x + rr * math.cos(b + w / rr / 2), y + rr * math.sin(b + w / rr / 2), zg - 0.08), (x + rr * math.cos(b - w / rr / 2), y + rr * math.sin(b - w / rr / 2), zg - 0.08)]
        g.add(pts, [(0, 1, 2, 3)], slot, np.array([bot, bot, topc, topc]))
    if name:
        g.anchor(name, (x, y, top))


def bund_wall(g, x0, y0, x1, y1, rng, h=1.2, t=0.25, gaps=()):
    """A concrete bund wall round a tank compound; gaps=[(wall, s0, s1)] for steps or pipes."""
    c = (0.74, 0.73, 0.7)
    for k, (a, b) in enumerate((((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0)))):
        a, b = np.array(a, float), np.array(b, float)
        L = np.linalg.norm(b - a)
        tt = (b - a) / L
        spans = [(0.0, L)]
        for (wk, s0, s1) in gaps:
            if wk == k:
                spans = [q for sp in spans for q in ((sp[0], min(s0, sp[1])), (max(s1, sp[0]), sp[1])) if q[1] - q[0] > 0.1]
        for (s0, s1) in spans:
            pa, pb = a + tt * s0, a + tt * s1
            n = np.array([tt[1], -tt[0]])
            lo = np.minimum(pa, pb) + np.minimum(n, 0) * t - np.abs(tt) * 0.0
            hi = np.maximum(pa, pb) + np.maximum(n, 0) * t
            g.box((lo[0], lo[1], -0.15), (hi[0], hi[1], h), "m_stone_concrete", jit(c, rng, 0.04), uvoff=(rng.uniform(0, 2), 0))
            for _ in range(int((s1 - s0) / 2.5)):   # runs down the outer face: rust from the pipe brackets, dirt from the top
                q = pa + (pb - pa) * rng.uniform(0.05, 0.95)
                base = q + n * (t + 0.006)                # the outer face (the wall stands outward of the line by t)
                w = rng.uniform(0.06, 0.25)
                L = rng.uniform(0.3, h * 0.9)
                tc = RUST if rng.random() < 0.5 else (0.3, 0.3, 0.29)
                cc = jit(c, rng, 0.02)
                quad = [(*(base - tt * w / 2), h - L), (*(base + tt * w / 2), h - L), (*(base + tt * w / 2), h - 0.02), (*(base - tt * w / 2), h - 0.02)]
                g.add(quad, [(0, 1, 2, 3)], "m_stone_concrete", np.array([cc, cc, tc, tc]))     # faces n: along tt, then up


# ---------------------------------------------------------------------------------------------------- pumpjacks
PJ_ZP, PJ_LH, PJ_LT, PJ_ZG, PJ_AMP = 5.0, 3.4, 2.6, 1.9, 18.0
PJ_RC = PJ_LT * math.sin(math.radians(PJ_AMP))          # crank radius: the beam's tail moves as far as the crank pin
PJ_Y = 0.62                                              # crank arms and pitman arms either side of the gearbox
BEAM_ID, CRANK_ID, PITMAN_ID = "industry_oilwells_1970_a_beam", "industry_oilwells_1970_a_crank", "industry_oilwells_1970_a_pitman"


def _jack_beam():
    """The walking beam with its horsehead, origin at the centre bearing's axis, the beam along +X to the well: an I-section
    with stiffeners, the horsehead an arc about the bearing (so the bridle always hangs plumb), the bridle, carrier bar and
    polished rod hanging from it, the equaliser across the tail."""
    g = vg.Geo(71)
    rng = random.Random(71)
    col = jit(JACK_PAINT, rng, 0.04)
    x0, x1 = -PJ_LT - 0.35, PJ_LH - 0.7
    g.box((x0, -0.2, 0.12), (x1, 0.2, 0.17), "m_iron", col)
    g.box((x0, -0.04, 0.17), (x1, 0.04, 0.72), "m_iron", col)
    g.box((x0, -0.2, 0.72), (x1, 0.2, 0.77), "m_iron", col)
    for xx in np.arange(x0 + 0.4, x1, 0.7):
        g.box((xx - 0.012, -0.19, 0.17), (xx + 0.012, 0.19, 0.72), "m_iron", _darken(col, 0.9))
    g.box((-0.32, -0.3, -0.05), (0.32, 0.3, 0.12), "m_iron", _darken(col, 0.75))            # the saddle over the bearing
    # the horsehead: a curved face on the bearing's radius, from below the beam to above it, its back plate to the beam
    arc = [(PJ_LH * math.cos(a), PJ_LH * math.sin(a)) for a in np.linspace(math.radians(-27), math.radians(14), 9)]
    back = [(x1 - 0.1, PJ_LH * math.sin(math.radians(14)) * 0.9), (x1 - 0.1, PJ_LH * math.sin(math.radians(-27)) * 0.85)]
    sec = arc + back
    g.extrude([(p[0], -0.32, p[1]) for p in sec], (0.0, 0.64, 0.0), "m_iron", col)
    for zz in np.linspace(-0.9, 0.5, 4):                    # ribs on its sides
        g.box((x1, -0.33, zz), (PJ_LH * 0.97, -0.32, zz + 0.04), "m_iron", _darken(col, 0.85))
        g.box((x1, 0.32, zz), (PJ_LH * 0.97, 0.33, zz + 0.04), "m_iron", _darken(col, 0.85))
    # the bridle: two wire ropes from the face down to the carrier bar, the polished rod down to the stuffing box
    zc = 1.15 - PJ_ZP + 1.7
    for s in (-1, 1):
        ik.rope(g, [(PJ_LH + 0.02, s * 0.12, 0.0), (PJ_LH + 0.02, s * 0.12, zc)], r=0.016, col=srgb("#2A2826"))
    g.box((PJ_LH - 0.1, -0.2, zc - 0.12), (PJ_LH + 0.14, 0.2, zc), "m_iron", srgb("#3A3A36"))
    g.lathe([(0.03, zc - 1.75), (0.03, zc + 0.15)], 8, "m_iron", srgb("#B8B8B0"), center=(PJ_LH + 0.02, 0, 0), cap_ends=False)
    g.box((PJ_LH - 0.06, -0.06, zc + 0.05), (PJ_LH + 0.1, 0.06, zc + 0.15), "m_iron", srgb("#2A2826"))   # the rod clamp
    # the equaliser across the tail, its bearing pins out to the pitman arms
    g.box((-PJ_LT - 0.12, -PJ_Y - 0.06, -0.08), (-PJ_LT + 0.12, PJ_Y + 0.06, 0.12), "m_iron", _darken(col, 0.8))
    return g


def _jack_crank():
    """The crank arms and counterweights, origin on the gearbox output shaft, turning about Y; at rest the crank pins point
    to -X (the beam level)."""
    g = vg.Geo(72)
    rng = random.Random(72)
    col = jit(JACK_PAINT, rng, 0.04)
    for s in (-1, 1):
        yy = s * PJ_Y
        g.box((-PJ_RC - 0.2, yy - 0.05, -0.16), (0.45, yy + 0.05, 0.16), "m_iron", col)
        # two counterweights on the arm, rounded at their outer edge
        for (ra, rb) in ((0.3, PJ_RC * 0.55), (PJ_RC * 0.58, PJ_RC + 0.05)):
            pts = [(-ra, -0.5), (-rb, -0.55), (-rb - 0.1, -0.35), (-rb - 0.12, 0.0), (-rb - 0.1, 0.35), (-rb, 0.55), (-ra, 0.5)]
            g.extrude([(p[0], yy + s * 0.05, p[1]) for p in pts], (0.0, s * 0.22, 0.0), "m_iron", _darken(col, 0.82))
        g.lathe([(0.0, -0.1), (0.1, -0.1), (0.1, 0.1), (0.0, 0.1)], 10, "m_iron", srgb("#2A2826"), center=(0, 0, 0))   # the hub (axis Z: a stub)
        g.push(vg.frame((-PJ_RC, yy, 0.0), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        g.lathe([(0.0, -0.14), (0.09, -0.14), (0.09, 0.14), (0.0, 0.14)], 10, "m_iron", srgb("#2A2826"))   # the crank pin
        g.pop()
    return g


def _jack_pitman():
    """The two pitman arms, origin at the crank pins (their middle, rest pose: crank to -X), pointing up to the equaliser's
    pins on the beam's tail."""
    g = vg.Geo(73)
    rng = random.Random(73)
    col = jit(JACK_PAINT, rng, 0.04)
    top = np.array([PJ_RC, 0.0, PJ_ZP - PJ_ZG + 0.02])        # the tail pin, seen from the crank pin
    for s in (-1, 1):
        a = np.array([0.0, s * (PJ_Y + 0.1), 0.0])
        b = top + np.array([0.0, s * (PJ_Y + 0.1), 0.0])
        g.beam(a, b, 0.09, 0.2, "m_iron", col, up=(0, 1, 0))
        g.box((b[0] - 0.12, b[1] - 0.06, b[2] - 0.12), (b[0] + 0.12, b[1] + 0.06, b[2] + 0.12), "m_iron", _darken(col, 0.8))
    return g


def pumpjack(g, jx, jy, rng, P, parts, k):
    """A beam pumping unit on its pad at pivot (jx, jy): skid, samson post, gearbox and motor, wellhead with its little
    christmas tree, the crank guard; the moving beam, crank and pitman arms go to `parts`."""
    col = jit(JACK_PAINT, rng, 0.04)
    zp = PJ_ZP
    xs0, xs1 = jx - PJ_LT - 3.1, jx + PJ_LH + 1.3
    g.box((xs0, jy - 1.5, -0.12), (xs1, jy + 1.5, 0.22), "m_stone_concrete", jit((0.72, 0.71, 0.68), rng, 0.04))
    for s in (-1, 1):                                              # the skid's I-beams
        g.box((xs0 + 0.3, jy + s * 0.75 - 0.12, 0.22), (jx + PJ_LH - 0.6, jy + s * 0.75 + 0.12, 0.6), "m_iron", _darken(col, 0.85))
    g.box((xs0 + 0.3, jy - 0.87, 0.6), (jx + 0.6, jy + 0.87, 0.66), "m_iron", _darken(col, 0.85))
    # the samson post: two front legs, a rear leg, braces, the bearing on top
    top = np.array([jx, jy, zp - 0.2])
    feet = [np.array([jx + 1.2, jy - 0.75, 0.62]), np.array([jx + 1.2, jy + 0.75, 0.62]), np.array([jx - 1.5, jy, 0.62])]
    for f in feet:
        g.beam(f, top, 0.18, 0.18, "m_iron", col, up=(0, 1, 0) if f[1] != jy else (1, 0, 0))
    g.beam(feet[0] + (top - feet[0]) * 0.4, feet[1] + (top - feet[1]) * 0.4, 0.08, 0.08, "m_iron", col, up=Z)
    g.box((jx - 0.25, jy - 0.32, zp - 0.4), (jx + 0.25, jy + 0.32, zp - 0.07), "m_iron", _darken(col, 0.7))
    # the gearbox under the crank shaft, the motor and the belt guard
    gx = jx - PJ_LT
    g.box((gx - 0.75, jy - 0.5, 0.66), (gx + 0.75, jy + 0.5, PJ_ZG - 0.2), "m_iron", col)
    g.push(vg.frame((gx, jy - 0.5, PJ_ZG - 0.2), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, 0.0), (0.75, 0.0), (0.75, 1.0), (0.0, 1.0)], 14, "m_iron", col, arc=(0.0, 180.0))
    g.pop()
    g.lathe([(0.0, PJ_ZG - 0.12), (0.12, PJ_ZG - 0.12), (0.12, PJ_ZG + 0.12), (0.0, PJ_ZG + 0.12)], 10, "m_iron", srgb("#2A2826"), center=(gx, jy, 0))
    g.push(vg.frame((gx, jy - PJ_Y - 0.35, PJ_ZG), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, 0.0), (0.12, 0.0), (0.12, 2 * PJ_Y + 0.7), (0.0, 2 * PJ_Y + 0.7)], 10, "m_iron", srgb("#2A2826"))   # the shaft
    g.pop()
    mx = jx - PJ_LT - 2.3
    g.box((mx - 0.5, jy - 0.55, 0.66), (mx + 0.5, jy + 0.55, 0.82), "m_iron", _darken(col, 0.8))
    g.push(vg.frame((mx, jy - 0.45, 1.15), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, 0.0), (0.33, 0.0), (0.35, 0.05), (0.35, 0.8), (0.33, 0.85), (0.0, 0.85)], 12, "m_iron", srgb("#3A4A5A"))
    g.pop()
    g.box((mx + 0.2, jy - 0.72, 0.9), (gx - 0.1, jy - 0.52, 1.75), "m_iron", jit(WARN, rng, 0.05))      # the belt guard
    g.beam((gx + 0.6, jy - 0.6, 0.7), (gx + 0.9, jy - 0.9, 2.2), 0.04, 0.04, "m_iron", srgb("#2A2826"), up=(1, 0, 0))   # the brake lever
    # the guard round the crank's swing
    gy0, gy1 = jy - 1.35, jy + 1.35
    railing(g, [(gx + 1.1, gy0), (gx - 1.4, gy0), (gx - 1.4, gy1), (gx + 1.1, gy1)], 0.22, rng, h=1.2, col=jit(WARN, rng, 0.08), post=1.3)
    # the wellhead: the casing flange, a tee to the flowline, the stuffing box the polished rod runs into
    wx = jx + PJ_LH + 0.02
    g.lathe([(0.0, -0.1), (0.35, -0.1), (0.35, 0.25), (0.3, 0.3), (0.3, 0.45), (0.38, 0.45), (0.38, 0.55), (0.14, 0.6), (0.14, 0.95), (0.2, 0.95), (0.2, 1.05),
             (0.09, 1.1), (0.09, 1.3), (0.0, 1.3)], 12, "m_iron", jit(srgb("#3A3E3E"), rng, 0.06), center=(wx, jy, 0))
    for zz in (0.7,):
        g.push(vg.frame((wx, jy, zz), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.0, 0.0), (0.08, 0.0), (0.08, 0.8), (0.0, 0.8)], 8, "m_iron", srgb("#3A3E3E"))
        g.pop()
        g.lathe([(0.0, zz + 0.2), (0.16, zz + 0.2), (0.16, zz + 0.24), (0.0, zz + 0.24)], 10, "m_iron", srgb("#7A2A22"), center=(wx + 0.5, jy, 0))   # a valve wheel
    g.add([(wx + 0.7 * math.cos(a) * (1 + 0.2 * math.sin(3 * a)), jy + 0.55 * math.sin(a), 0.225) for a in np.linspace(0, 2 * math.pi, 12, endpoint=False)],
          [tuple(range(12))], "m_matte", (0.05, 0.045, 0.04))                         # crude dripped round the wellhead
    # the moving parts
    period = 6.0 + rng.uniform(-0.8, 0.8)
    phase = 360.0 * ((k * 0.37) % 1.0)
    parts.append(dict(mesh=BEAM_ID, kind="rocker", at=[round(jx, 3), round(jy, 3), zp], axis=[0.0, 1.0, 0.0], amplitude_deg=PJ_AMP, period_s=round(period, 2),
                      phase_deg=round(phase, 1), geo=_jack_beam, show_deg=0.0, axis_vec=(0.0, 1.0, 0.0)))
    parts.append(dict(mesh=CRANK_ID, kind="rotor", at=[round(gx, 3), round(jy, 3), PJ_ZG], axis=[0.0, 1.0, 0.0], period_s=round(period, 2), phase_deg=round(phase, 1),
                      spin=1, radius=round(PJ_RC + 0.2, 3), geo=_jack_crank, show_deg=0.0, axis_vec=(0.0, 1.0, 0.0)))
    parts.append(dict(mesh=PITMAN_ID, kind="rocker_link", at=[round(gx - PJ_RC, 3), round(jy, 3), PJ_ZG], to=[round(gx, 3), round(jy, 3), round(zp + 0.02, 3)],
                      geo=_jack_pitman, show_deg=0.0, axis_vec=(0.0, 1.0, 0.0)))
    return (wx, jy)


# ---------------------------------------------------------------------------------------------------- 4. oil wells 1970
def build_oilwells_1970(seed=1971):
    """industry_oilwells_1970_a: an onshore oil field of about 1970 on 4 x 4 tiles. Four beam pumping units on concrete pads
    (their walking beams, cranks and pitman arms are moving parts), flowlines on concrete sleepers to a separator and a
    small tank battery in a concrete bund, a road tanker loading point, a site cabin, a chain-link fence with its gate on
    the road, gravel and oil-stained earth."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 15.45
    pad = ik.Pad(-E, E, -E, E, z=0.06, step=0.8, seed=seed, relief=0.03, water=BLACK_OIL)
    for (cx, cy, rx, ry) in ((10.5, -12.0, 1.2, 0.7), (-2.0, 4.0, 1.0, 0.6), (13.0, 4.5, 0.8, 0.5)):
        pad.dip(cx, cy, rx, ry, 0.06)
    pad.rut((9.0, -15.4), (9.0, -10.0), 0.25, 0.05)
    pad.rut((11.0, -15.4), (11.0, -10.0), 0.25, 0.05)
    pad.build(g, "m_paving_oilfield", OILFIELD, var=0.18, wet=0.5)
    parts = []
    P = []
    jacks = [(-6.5, 9.2), (8.0, 10.2), (-5.5, -0.8), (7.5, -1.8)]
    heads = [pumpjack(g, jx, jy, rng, P, parts, k) for k, (jx, jy) in enumerate(jacks)]
    # flowlines from the wellheads to the separator, on sleepers
    sx, sy = -1.0, -8.6
    for (wx, wy) in heads:
        flowline(g, [(wx + 0.6, wy), (wx + 1.6, wy), (wx + 1.6, sy + 1.6 if wy > sy else sy), (sx + 2.0, sy + 1.6)], 0.07, rng)
    # the separator: a horizontal vessel on saddles, a heater-treater beside it, a small instrument hut
    g.push(vg.frame((sx - 3.0, sy, 1.6), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, -0.45), (0.6, -0.35), (0.9, 0.0), (0.9, 6.0), (0.6, 6.35), (0.0, 6.45)], 18, "m_iron_tank_silver", jit(PAINT_SILVER, rng, 0.02), cap_ends=False)
    g.pop()
    for xx in (sx - 2.0, sx + 2.0):
        g.box((xx - 0.2, sy - 0.7, -0.1), (xx + 0.2, sy + 0.7, 1.0), "m_stone_concrete", (0.72, 0.71, 0.68))
    tank_modern(g, sx + 5.5, sy - 0.2, 1.1, 5.5, rng, jit(PAINT_SILVER, rng, 0.02), z0=0.1, roof="cone", ladder=True, slot="m_iron_tank_silver")
    stovepipe(g, sx + 5.5, sy - 0.2, 5.8, 2.5, 0.18, rng, name="chimney_a", guys=False)
    ik.pipe(g, [(sx + 3.0, sy, 1.6), (sx + 4.4, sy - 0.2, 1.6)], 0.08, jit(STEEL, rng, 0.08))
    # the tank battery in its bund
    bund_wall(g, -14.8, -14.6, -5.2, -7.4, rng, h=1.0, gaps=[(1, 2.6, 3.4)])
    for (tx, ty) in ((-12.3, -11.0), (-7.7, -11.0)):
        tank_modern(g, tx, ty, 2.0, 5.0, rng, jit(PAINT_SILVER, rng, 0.02), z0=pad.height(tx, ty), roof="cone", ladder=True, slot="m_iron_tank_silver")
    ik.pipe(g, [(sx - 3.0, sy, 1.6), (-4.6, sy, 1.6), (-4.6, -11.0, 1.6), (-5.0, -11.0, 1.6), (-5.2, -11.0, 0.8), (-7.7 + 2.0, -11.0, 0.8)], 0.08, jit(STEEL, rng, 0.08))
    g.box((-10.9, -11.2, 0.3), (-9.1, -10.8, 0.5), "m_iron", STEEL)
    # the road tanker loading point by the gate: a stand with a hose arm over a concrete apron
    g.box((7.0, -15.3, -0.1), (13.0, -9.4, 0.1), "m_stone_concrete", (0.66, 0.65, 0.62))
    g.box((6.4, -13.0, 0.1), (6.9, -12.4, 3.4), "m_iron", STEEL)
    ik.pipe(g, [(6.65, -12.7, 3.2), (8.4, -12.7, 3.3), (9.3, -12.7, 2.8), (9.4, -12.7, 2.2)], 0.07, jit(STEEL, rng, 0.08))
    ik.pipe(g, [(-4.6, -11.0, 0.5), (-4.6, -14.0, 0.5), (6.65, -14.0, 0.5), (6.65, -12.7, 0.5), (6.65, -12.7, 3.2)], 0.07, jit(STEEL, rng, 0.08))
    g.anchor("loading_a", (9.4, -12.7, 2.1))
    # the site cabin
    cx0, cx1, cy0, cy1 = 10.4, 14.6, -7.6, -5.0
    g.box((cx0, cy0, 0.3), (cx1, cy1, 2.75), "m_clad_profiled", jit((0.85, 0.86, 0.84) if _CLAD else srgb("#8A9488"), rng, 0.03))
    g.box((cx0 - 0.05, cy0 - 0.05, 2.75), (cx1 + 0.05, cy1 + 0.05, 2.9), "m_iron", jit(STEEL, rng, 0.05))
    for xx in (cx0 + 0.4, cx1 - 0.4):
        g.box((xx - 0.2, cy0 + 0.2, -0.1), (xx + 0.2, cy1 - 0.2, 0.3), "m_stone_concrete", (0.7, 0.69, 0.66))
    for (xa, xb) in ((cx0 + 0.6, cx0 + 1.8), (cx1 - 1.8, cx1 - 0.6)):
        g.box((xa, cy0 - 0.02, 1.2), (xb, cy0, 2.2), "glass_window", (1, 1, 1))
        g.box((xa - 0.05, cy0 - 0.04, 1.15), (xb + 0.05, cy0 - 0.02, 1.2), "m_alu", (0.7, 0.7, 0.7))
    g.box((cx0 + 2.4, cy0 - 0.03, 0.3), (cx0 + 3.3, cy0 - 0.01, 2.4), "m_paint", jit(srgb("#4A5048"), rng, 0.05))
    g.box((cx0 + 2.3, cy0 - 0.6, 0.1), (cx0 + 3.4, cy0 - 0.02, 0.3), "m_iron", STEEL)          # the step
    g.anchor("door_cabin", (cx0 + 2.85, cy0 - 0.8, 0.0))
    # the fence, the gate on the road
    chainlink(g, [(-15.2, -15.2), (15.2, -15.2), (15.2, 15.2), (-15.2, 15.2), (-15.2, -15.2)], rng, gate=(21.5, 28.0))
    g.anchor("door", (10.0, -15.8, 0.0))
    pr = random.Random(seed + 9)
    ik.weeds_along(P, (-15.0, -14.9), (6.0, -14.9), pr, pad.height, every=1.6, off=(0.0, 0.3), side=-1, big=0.0, skip=0.45)
    ik.weeds_along(P, (15.0, 14.9), (-15.0, 14.9), pr, pad.height, every=1.6, off=(0.0, 0.3), side=-1, big=0.0, skip=0.45)
    ik.weeds_along(P, (-14.9, 15.0), (-14.9, -14.0), pr, pad.height, every=1.8, off=(0.0, 0.3), side=1, big=0.0, skip=0.5)
    return {"main": g, "parts": parts, "plants": P, "age": 0.55}

ASSETS["industry_oilwells_1970_a"] = dict(
    build=build_oilwells_1970, category="building", footprint=[4, 4], footprint_m=[32.0, 32.0], age=0.55, bevel=0.008, strict=True,
    extra=dict(industry="oil_wells", era="concrete_and_sodium", years=[1955, 2040], cargo={"produces": ["oil"]}),
    cam={"far": dict(shot=(190.0, 135.0, 1.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(46.0, 85.0, 2.0, 22.0), target=(-5, -1, 2.5))},
    notes="An onshore oil field of about 1970 on 4 x 4 tiles: four beam pumping units (pumpjacks) in dull field green on concrete pads, each "
          "with its skid, samson post, gearbox, electric motor and yellow belt guard, a yellow guard rail round the crank, and a wellhead with "
          "crude dripped round it; flowlines on concrete sleepers to a horizontal separator and a heater-treater with a stovepipe (chimney_a), "
          "two grey tanks in a concrete bund, a road tanker loading point by the gate (loading_a), a site cabin (door_cabin), a chain-link "
          "fence with barbed-wire arms, oil-stained gravel and earth. MOVING PARTS, three per pumpjack, all in the rest pose (beam level, "
          "cranks pointing to -X): " + BEAM_ID + " kind rocker (origin on the centre bearing's axis, rocks about axis by +-amplitude_deg "
          "with period_s and phase_deg; the horsehead, bridle and polished rod rigid on it); " + CRANK_ID + " kind rotor (origin on the "
          "gearbox shaft, one turn per period_s about axis, phase_deg as the beam; crank angle 0 = pins to -X = beam level; the pins are "
          "at the top when the beam's tail is up); " + PITMAN_ID + " kind rocker_link (origin at the crank pins' middle in the rest pose, "
          "'to' the equaliser's pins on the beam's tail: keep it pointing there as both move). The crank radius equals the tail arm times "
          "sin(amplitude), so the three stay joined." + _N)


# ---------------------------------------------------------------------------------------------------- 5. refinery 1970
def column(g, x, y, sections, rng, col=None, skirt=3.0, platforms=(), name=None):
    """A process column: a skirt on its plinth, then sections [(radius, height)] stacked (a swage between radii), a dished
    head, platforms with handrails at the heights given, a caged ladder, nozzles, the insulation cladding's bands."""
    col = col or CLADA
    g.lathe([(sections[0][0] + 0.5, -0.1), (sections[0][0] + 0.5, 0.4), (0.0, 0.4)], 20, "m_stone_concrete", (0.72, 0.71, 0.68), center=(x, y, 0))
    g.lathe([(sections[0][0], 0.4), (sections[0][0], skirt)], 20, "m_iron", jit(STEEL, rng, 0.05), center=(x, y, 0), cap_ends=False)
    z = skirt
    prof = []
    for i, (r, h) in enumerate(sections):
        if prof and abs(prof[-1][0] - r) > 1e-3:
            prof.append((r, z + 0.8))
            z += 0.8
        prof.append((r, z if not prof else prof[-1][1]))
        prof.append((r, z + h))
        z += h
    rt = sections[-1][0]
    prof += [(rt * 0.85, z + rt * 0.35), (rt * 0.4, z + rt * 0.5), (0.0, z + rt * 0.52)]
    clean = [prof[0]] + [p for i, p in enumerate(prof[1:]) if abs(p[0] - prof[i][0]) > 1e-4 or abs(p[1] - prof[i][1]) > 1e-4]
    g.lathe(clean, 22, "m_clad_alu", jit(col, rng, 0.03), center=(x, y, 0), cap_ends=False, uvoff=(rng.uniform(0, 3), 0))
    # bands where the cladding laps, every 1.2 m
    def r_at(zz):
        for (ra, za), (rb, zb) in zip(clean[:-1], clean[1:]):
            if za <= zz <= zb and zb > za:
                return ra + (rb - ra) * (zz - za) / (zb - za)
        return clean[-1][0]
    for zz in np.arange(skirt + 1.2, z - 0.2, 2.4):
        rr = r_at(zz) + 0.012
        g.lathe([(rr, zz - 0.03), (rr, zz + 0.03)], 22, "m_clad_alu", _darken(col, 0.8), center=(x, y, 0), cap_ends=False)
    for zp in platforms:
        rr = r_at(zp) + 1.1
        g.lathe([(r_at(zp), zp - 0.12), (rr, zp - 0.12), (rr, zp), (r_at(zp), zp)][::-1], 22, "m_iron", jit(STEEL, rng, 0.05), center=(x, y, 0), cap_ends=False)
        g.lathe([(r_at(zp), zp - 0.12), (rr, zp - 0.12)], 22, "nosnow_under", (0.15, 0.15, 0.15), center=(x, y, 0), cap_ends=False)
        ring_rail(g, x, y, rr - 0.05, zp, rng, n=10)
    a = rng.uniform(0, 2 * math.pi)
    rr = sections[0][0] + 0.5
    cage_ladder(g, x + rr * math.cos(a), y + rr * math.sin(a), a, 0.4, (platforms[-1] if platforms else z) + 1.0, rng)
    for k in range(4):                                    # nozzles and their short pipes
        b = rng.uniform(0, 2 * math.pi)
        zz = rng.uniform(skirt + 1.0, z - 1.0)
        rr = r_at(zz)
        ik.pipe(g, [(x + rr * math.cos(b), y + rr * math.sin(b), zz), (x + (rr + 0.8) * math.cos(b), y + (rr + 0.8) * math.sin(b), zz),
                    (x + (rr + 0.8) * math.cos(b), y + (rr + 0.8) * math.sin(b), max(zz - 4.0, 4.5))], rng.uniform(0.1, 0.22), jit(STEEL, rng, 0.08))
    if name:
        g.anchor(name, (x, y, z + rt * 0.52))
    return z


def sphere_tank(g, x, y, r, rng, col, slot="m_iron_tank_white"):
    """A pressure sphere for liquefied gas on its ring of legs, cross-braced, with a stair to the top platform."""
    zc = r + 1.6
    prof = [(0.0, zc - r)] + [(r * math.sin(a), zc - r * math.cos(a)) for a in np.linspace(0.18, math.pi - 0.18, 12)] + [(0.0, zc + r)]
    g.lathe(prof, 26, slot, col, center=(x, y, 0), cap_ends=False)
    g.lathe([(r + 0.01, zc - 0.05), (r + 0.03, zc - 0.03), (r + 0.03, zc + 0.03), (r + 0.01, zc + 0.05)], 26, slot, _darken(col, 0.8), center=(x, y, 0),
            cap_ends=False)
    g.lathe([(r * math.sin(0.5) + 0.006, zc - r * math.cos(0.5)), (r + 0.006, zc - 0.35)], 26, slot, _darken(col, 0.82), center=(x, y, 0), cap_ends=False)
    n = 8
    legs = []
    for k in range(n):
        a = 2 * math.pi * (k + 0.5) / n
        p = np.array([x + r * 0.98 * math.cos(a), y + r * 0.98 * math.sin(a)])
        g.lathe([(0.0, -0.1), (0.4, -0.1), (0.4, 0.3), (0.0, 0.3)], 8, "m_stone_concrete", (0.72, 0.71, 0.68), center=(p[0], p[1], 0))
        g.lathe([(0.2, 0.3), (0.2, zc)], 10, "m_iron", jit(col, rng, 0.03), center=(p[0], p[1], 0), cap_ends=False)
        legs.append(p)
    for k in range(n):
        p, q = legs[k], legs[(k + 1) % n]
        g.beam((p[0], p[1], 0.6), (q[0], q[1], zc - 1.4), 0.05, 0.05, "m_iron", STEEL, up=Z)
        g.beam((q[0], q[1], 0.6), (p[0], p[1], zc - 1.4), 0.05, 0.05, "m_iron", STEEL, up=Z)
    g.lathe([(0.0, zc + r), (1.2, zc + r - 0.05), (1.2, zc + r + 0.05), (0.0, zc + r + 0.05)], 14, "m_iron", STEEL, center=(x, y, 0))
    ring_rail(g, x, y, 1.15, zc + r + 0.05, rng, n=6)
    # the stair: a straight flight up the side on a stringer, then a short climb over the crown
    a = rng.uniform(0, 2 * math.pi)
    s0 = np.array([x + (r + 1.6) * math.cos(a), y + (r + 1.6) * math.sin(a), 0.0])
    s1 = np.array([x + 1.0 * math.cos(a), y + 1.0 * math.sin(a), zc + r + 0.05])
    side = np.array([-math.sin(a), math.cos(a), 0.0])
    for sgn in (-1, 1):
        g.beam(s0 + side * sgn * 0.45, s1 + side * sgn * 0.45, 0.06, 0.25, "m_iron", STEEL, up=Z)
        g.beam(s0 + side * sgn * 0.45 + Z * 1.0, s1 + side * sgn * 0.45 + Z * 1.0, 0.04, 0.04, "m_iron", GALV, up=Z)
    for f in np.linspace(0.04, 0.96, 16):
        q = s0 + (s1 - s0) * f
        g.beam(q - side * 0.45, q + side * 0.45, 0.25, 0.04, "m_iron", STEEL, up=Z)


def pipe_rack(g, a, b, rng, w=5.0, tiers=(4.6, 6.4), npipes=(7, 5), every=6.0):
    """A steel pipe rack from a to b (x, y): portal bents every few metres, two tiers of pipes of mixed sizes, some clad."""
    a, b = np.array(a, float), np.array(b, float)
    L = np.linalg.norm(b - a)
    t = (b - a) / L
    n_ = np.array([-t[1], t[0]])
    nb = max(1, int(round(L / every)))
    for i in range(nb + 1):
        p = a + t * L * i / nb
        for s in (-1, 1):
            q = p + n_ * s * w / 2
            g.box((q[0] - 0.4, q[1] - 0.4, -0.1), (q[0] + 0.4, q[1] + 0.4, 0.3), "m_stone_concrete", (0.72, 0.71, 0.68))
            g.beam((q[0], q[1], 0.3), (q[0], q[1], tiers[-1] + 0.2), 0.3, 0.3, "m_iron", jit(STEEL, rng, 0.05), up=(t[0], t[1], 0))
        for zt in tiers:
            g.beam(np.array([*(p - n_ * (w / 2 + 0.2)), zt]), np.array([*(p + n_ * (w / 2 + 0.2)), zt]), 0.25, 0.3, "m_iron", jit(STEEL, rng, 0.05), up=Z)
    for i in range(nb):                                     # longitudinal ties
        p, q = a + t * L * i / nb, a + t * L * (i + 1) / nb
        for s in (-1, 1):
            g.beam(np.array([*(p + n_ * s * w / 2), tiers[-1] + 0.2]), np.array([*(q + n_ * s * w / 2), tiers[-1] + 0.2]), 0.2, 0.2, "m_iron", STEEL, up=Z)
    for zt, npp in zip(tiers, npipes):
        off = -w / 2 + 0.4
        for k in range(npp):
            r = rng.choice([0.08, 0.12, 0.16, 0.22, 0.3])
            if off + r > w / 2 - 0.3:
                break
            off += r
            clad = r >= 0.16 and rng.random() < 0.6
            pa = np.array([*(a + n_ * off - t * 0.6), zt + 0.15 + r])
            pb = np.array([*(b + n_ * off + t * 0.6), zt + 0.15 + r])
            if clad:
                ik.pipe(g, [pa, pb], r + 0.04, CLADA, slot="m_clad_alu")
            else:
                ik.pipe(g, [pa, pb], r, jit(rng.choice([STEEL, srgb("#5A4A3A"), srgb("#3A3E40"), srgb("#6A6A62")]), rng, 0.06))
            off += r + rng.uniform(0.12, 0.3)


def build_refinery_1970(seed=1972):
    """industry_refinery_1970_a: an oil refinery of about 1970 on 5 x 5 tiles. A crude distillation column of 34 m and a
    fatter vacuum column, a fired heater with its stack, a catalytic cracker (reactor and regenerator in a steel frame,
    their risers), a flare stack in the far corner (anchor flare), two floating-roof crude tanks in a concrete bund, two
    gas spheres, the pipe racks joining them, a flat-roofed control building by the gate, oil-stained concrete."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 19.45
    pad = ik.Pad(-E, E, -E, E, z=0.06, step=0.9, seed=seed, relief=0.025, water=BLACK_OIL)
    for (cx, cy, rx, ry) in ((4.0, -2.5, 1.2, 0.7), (-10.0, 3.0, 0.9, 0.6), (12.0, 9.0, 1.0, 0.6)):
        pad.dip(cx, cy, rx, ry, 0.06)
    pad.build(g, "m_paving_oily", OILY, var=0.15, wet=0.5)
    # the tank farm at the front: two floating-roof tanks in their bund
    bund_wall(g, -19.2, -19.2, 4.6, -5.2, rng, h=1.3, gaps=[(1, 5.5, 6.5)])
    for (tx, ty) in ((-12.6, -12.2), (-1.6, -12.2)):
        tank_modern(g, tx, ty, 5.4, 9.0, rng, jit(PAINT_SILVER, rng, 0.02), z0=pad.height(tx, ty), roof="floating", ladder=True, slot="m_iron_tank_silver")
    # the main pipe rack between the tanks and the process units, and a branch north
    pipe_rack(g, (-18.6, -2.4), (17.8, -2.4), rng, w=4.6)
    pipe_rack(g, (6.8, 0.2), (6.8, 17.8), rng, w=3.6, tiers=(4.6,), npipes=(6,))
    # the crude column and the vacuum column
    column(g, -3.0, 5.0, [(1.6, 14.0), (1.3, 16.0)], rng, platforms=(8.0, 14.0, 20.0, 27.0, 33.0), name="column_a")
    column(g, 2.4, 9.5, [(2.5, 8.0), (1.6, 9.0)], rng, platforms=(7.0, 13.0, 19.0), name="column_b")
    for (cx, cy) in ((-3.0, 5.0), (2.4, 9.5)):
        ik.pipe(g, [(cx, cy - 2.2, 5.0), (cx, -0.4, 5.0), (cx, -0.4, 4.9)], 0.3, CLADA, slot="m_clad_alu")
    # the fired heater: a box of profiled cladding on legs, its burners below, a stack on top
    hx0, hx1, hy0, hy1 = -17.0, -9.0, 3.0, 9.6
    for x in (hx0 + 0.4, (hx0 + hx1) / 2, hx1 - 0.4):
        for y in (hy0 + 0.4, hy1 - 0.4):
            g.box((x - 0.25, y - 0.25, -0.1), (x + 0.25, y + 0.25, 2.2), "m_iron", STEEL)
    g.box((hx0, hy0, 2.2), (hx1, hy1, 2.5), "m_iron", _darken(STEEL, 0.8))
    g.box((hx0 + 0.05, hy0 + 0.05, 2.5), (hx1 - 0.05, hy1 - 0.05, 11.0), "m_clad_profiled", jit(CLAD if _CLAD else srgb("#6E6A62"), rng, 0.03))
    g.box((hx0 - 0.1, hy0 - 0.1, 11.0), (hx1 + 0.1, hy1 + 0.1, 11.3), "m_iron", STEEL)
    for k in range(6):                                    # the burners under the floor, the glow of their sight ports
        bx = hx0 + 1.0 + k * (hx1 - hx0 - 2.0) / 5
        g.lathe([(0.0, 1.2), (0.25, 1.2), (0.25, 2.2), (0.0, 2.2)], 8, "m_iron", _darken(STEEL, 0.7), center=(bx, (hy0 + hy1) / 2, 0))
    g.box((hx0 + 1.0, hy0 - 0.02, 3.0), (hx0 + 1.3, hy0 + 0.01, 3.2), "emit_hearth", (0.6, 0.6, 0.6))
    g.anchor("light_firing", (hx0 + 1.15, hy0 - 0.1, 3.1))
    g.lathe([(1.4, 11.3), (1.4, 12.5), (0.9, 13.5), (0.9, 30.0), (0.95, 30.0), (0.95, 30.6), (0.8, 30.6)], 16, "m_iron", jit(srgb("#5A5650"), rng, 0.05),
            center=(-13.0, 6.3, 0), cap_ends=False)
    g.lathe([(0.0, 30.4), (0.8, 30.4)][::-1], 16, "nosnow_interior", (0.01, 0.01, 0.01), center=(-13.0, 6.3, 0), cap_ends=False)
    g.anchor("chimney_a", (-13.0, 6.3, 30.6))
    railing(g, [(hx0, hy0 - 0.9), (hx1, hy0 - 0.9)], 11.3, rng)
    pipe_rack(g, (-8.8, 6.3), (-5.2, 6.3), rng, w=2.4, tiers=(6.0,), npipes=(4,), every=3.6)
    # the catalytic cracker: reactor and regenerator in a steel frame, risers and standpipes, its own stack
    fx0, fx1, fy0, fy1 = 9.6, 18.8, 2.0, 10.6
    for x in (fx0, (fx0 + fx1) / 2, fx1):
        for y in (fy0, fy1):
            g.box((x - 0.3, y - 0.3, -0.1), (x + 0.3, y + 0.3, 0.3), "m_stone_concrete", (0.72, 0.71, 0.68))
            g.beam((x, y, 0.3), (x, y, 20.0), 0.35, 0.35, "m_iron", jit(STEEL, rng, 0.05), up=(1, 0, 0))
    for zf in (6.0, 12.0, 18.0):
        for (p, q) in (((fx0, fy0), (fx1, fy0)), ((fx1, fy0), (fx1, fy1)), ((fx1, fy1), (fx0, fy1)), ((fx0, fy1), (fx0, fy0))):
            g.beam((p[0], p[1], zf), (q[0], q[1], zf), 0.3, 0.45, "m_iron", jit(STEEL, rng, 0.05), up=Z)
        g.box((fx0 + 0.2, fy0 + 0.2, zf - 0.05), (fx1 - 0.2, fy0 + 1.6, zf + 0.02), "m_iron", _darken(STEEL, 0.8))       # grating walkways
        g.box((fx0 + 0.2, fy1 - 1.6, zf - 0.05), (fx1 - 0.2, fy1 - 0.2, zf + 0.02), "m_iron", _darken(STEEL, 0.8))
        railing(g, [(fx0 + 0.2, fy0 + 0.2), (fx1 - 0.2, fy0 + 0.2)], zf + 0.02, rng, post=2.3)
    for (p, q) in (((fx0, fy0), (fx0 + 4.6, fy0)), ((fx1 - 4.6, fy1), (fx1, fy1))):
        g.beam((p[0], p[1], 0.5), (q[0], q[1], 6.0), 0.18, 0.18, "m_iron", STEEL, up=Z)
    rx, ry = fx0 + 2.6, (fy0 + fy1) / 2
    gx_, gy_ = fx1 - 3.0, (fy0 + fy1) / 2
    g.lathe([(0.0, 6.0), (1.4, 6.6), (1.9, 7.6), (1.9, 16.0), (1.2, 17.6), (0.6, 18.4), (0.0, 18.6)], 20, "m_clad_alu", jit(CLADA, rng, 0.03), center=(rx, ry, 0),
            cap_ends=False)
    g.lathe([(0.0, 3.0), (2.0, 3.6), (2.9, 5.0), (2.9, 15.0), (2.1, 16.6), (0.0, 17.0)], 22, "m_clad_alu", jit(_darken(CLADA, 0.92), rng, 0.03), center=(gx_, gy_, 0),
            cap_ends=False)
    for zz in (3.2,):
        for k in range(4):
            a = math.pi / 4 + k * math.pi / 2
            p = (gx_ + 2.0 * math.cos(a), gy_ + 2.0 * math.sin(a))
            g.beam((p[0], p[1], 0.0), (p[0], p[1], zz + 0.6), 0.4, 0.4, "m_stone_concrete", (0.72, 0.71, 0.68), up=(1, 0, 0))
    ik.pipe(g, [(gx_ - 1.2, gy_, 5.0), (rx + 0.6, ry, 4.0), (rx, ry, 6.2)], 0.5, jit(CLADA, rng, 0.04), slot="m_clad_alu")          # the riser
    ik.pipe(g, [(rx + 1.4, ry, 7.0), (gx_ - 2.4, gy_, 10.0)], 0.4, jit(CLADA, rng, 0.04), slot="m_clad_alu")                      # spent catalyst
    ik.pipe(g, [(gx_, gy_, 17.0), (gx_, gy_, 19.0), (gx_ + 1.4, gy_, 20.5)], 0.6, jit(CLADA, rng, 0.04), slot="m_clad_alu")
    g.lathe([(1.0, 20.0), (1.0, 34.0), (1.05, 34.0), (1.05, 34.6), (0.9, 34.6)], 16, "m_iron", jit(srgb("#5A5650"), rng, 0.05), center=(gx_ + 2.2, gy_ + 2.2, 0),
            cap_ends=False)
    ik.pipe(g, [(gx_ + 1.4, gy_, 20.5), (gx_ + 2.2, gy_ + 2.2, 21.0)], 0.6, jit(CLADA, rng, 0.04), slot="m_clad_alu")
    g.lathe([(0.0, 34.4), (0.9, 34.4)][::-1], 16, "nosnow_interior", (0.01, 0.01, 0.01), center=(gx_ + 2.2, gy_ + 2.2, 0), cap_ends=False)
    g.anchor("chimney_b", (gx_ + 2.2, gy_ + 2.2, 34.6))
    g.anchor("steam_a", (rx, ry, 18.8))
    # the flare stack in the far corner: a guyed steel stack, the tip and its pilot
    flx, fly = 15.8, 16.0
    g.lathe([(1.2, -0.1), (1.2, 0.6), (0.0, 0.6)], 12, "m_stone_concrete", (0.72, 0.71, 0.68), center=(flx, fly, 0))
    g.lathe([(0.55, 0.6), (0.45, 6.0), (0.35, 40.0)], 12, "m_iron", jit(srgb("#6A5E52"), rng, 0.05), center=(flx, fly, 0), cap_ends=False)
    g.lathe([(0.35, 40.0), (0.6, 40.4), (0.6, 42.2), (0.5, 42.2)], 12, "m_iron", srgb("#2A2624"), center=(flx, fly, 0), cap_ends=False)
    g.lathe([(0.0, 42.0), (0.5, 42.0)][::-1], 12, "nosnow_interior", (0.01, 0.01, 0.01), center=(flx, fly, 0), cap_ends=False)
    for k in range(3):
        a = math.radians(200 + 60 * k)
        top = np.array([flx, fly, 30.0])
        foot = np.array([flx + 13.0 * math.cos(a), fly + 13.0 * math.sin(a), 0.0])
        foot[:2] = np.clip(foot[:2], -18.8, 18.8)
        ik.rope(g, [top, foot], r=0.012, col=srgb("#2A2826"))
        g.box((foot[0] - 0.3, foot[1] - 0.3, -0.1), (foot[0] + 0.3, foot[1] + 0.3, 0.4), "m_stone_concrete", (0.7, 0.69, 0.66))
    cage_ladder(g, flx + 0.8, fly, 0.0, 0.6, 40.5, rng)
    ik.pipe(g, [(6.8, 16.0, 4.9), (flx - 1.0, 16.0, 4.9), (flx - 1.0, 16.0, 1.0), (flx - 0.5, fly, 1.0)], 0.3, jit(STEEL, rng, 0.05))
    g.anchor("flare", (flx, fly, 42.4))
    # the gas spheres behind the columns
    sphere_tank(g, -14.5, 15.2, 3.4, rng, jit(PAINT_WHITE, rng, 0.02))
    sphere_tank(g, -5.5, 15.6, 3.0, rng, jit(PAINT_WHITE, rng, 0.02))
    # the control building by the gate: flat roof, ribbon windows, blast-proof plain end walls
    bx0, bx1, by0, by1 = 8.4, 18.8, -18.4, -11.6
    bsh = pt.Shell(bx0, by0, bx1, by1, -0.2, 4.0)
    bw = bsh.opening(0, (bx1 - bx0) / 2 + 1.0, 7.2, 1.1, 1.5, reveal=0.2)
    bd = bsh.opening(0, 1.4, 1.2, 0.0, 2.3, reveal=0.25)
    bsh.build(g, ("m_brick_buff", (0.9, 0.88, 0.84)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, shade=lambda v: 0.85 + 0.15 * min(max(v[2] / 1.2, 0), 1))
    g.push(bw)
    tk.ribbon(g, 7.2, 1.5, rng, bay=1.2, frame=tk.ALU, glass="glass_window", depth=2.5, sill=True, sill_slot="m_stone_concrete", blinds=0.4)
    g.pop()
    g.push(bd)
    tk.ribbon(g, 1.2, 2.3, rng, bay=0.6, frame=tk.ALU, glass="glass_window", depth=1.5, sill=False, blinds=0.0, open_some=0.0)
    g.pop()
    tk.flat_roof(g, bx0, by0, bx1, by1, 4.0, rng, parapet=0.4, wall=0.22, parapet_slot="m_brick_buff", parapet_col=(0.88, 0.86, 0.82), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.48, 0.48, 0.47), puddles=2, seed=seed + 1)
    tk.plant_room(g, bx1 - 3.6, by1 - 2.8, bx1 - 1.0, by1 - 0.6, 4.0, 2.0, rng, slot="m_clad_profiled")
    tk.aerial(g, bx0 + 1.5, by1 - 1.2, 4.4, rng)
    # pumps under the rack, a few valves; the boundary fence with the gate
    for k in range(6):
        px = -16.0 + k * 5.2
        g.box((px - 0.6, -0.4 - 0.4, -0.1), (px + 0.6, -0.4 + 0.4, 0.4), "m_stone_concrete", (0.72, 0.71, 0.68))
        g.push(vg.frame((px - 0.5, -0.4, 0.75), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.0, 0.0), (0.3, 0.0), (0.3, 0.6), (0.2, 0.7), (0.2, 1.0), (0.0, 1.0)], 10, "m_iron", jit(srgb("#3A4A5A") if k % 2 else srgb("#6A2A24"), rng, 0.08))
        g.pop()
    chainlink(g, [(-19.25, -19.25), (19.25, -19.25), (19.25, 19.25), (-19.25, 19.25), (-19.25, -19.25)], rng, h=2.2, post=4.0, gate=(25.0, 31.5))
    g.anchor("door", (9.0, -19.8, 0.0))
    P = []
    pr = random.Random(seed + 9)
    ik.weeds_along(P, (-19.0, 19.0), (19.0, 19.0), pr, pad.height, every=2.0, off=(-0.4, 0.0), side=-1, big=0.0, skip=0.5)
    ik.weeds_along(P, (19.0, -19.0), (19.0, 19.0), pr, pad.height, every=2.0, off=(0.0, 0.3), side=1, big=0.0, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.55}


ASSETS["industry_refinery_1970_a"] = dict(
    build=build_refinery_1970, category="building", footprint=[5, 5], footprint_m=[40.0, 40.0], age=0.55, bevel=0.008, strict=True,
    extra=dict(industry="refinery", era="concrete_and_sodium", years=[1950, 2050], cargo={"accepts": ["oil"], "produces": ["fuel"]}),
    cam={"far": dict(shot=(230.0, 135.0, 1.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(70.0, 85.0, 2.0, 24.0), target=(-4, -6, 8.0))},
    notes="An oil refinery of about 1970 on 5 x 5 tiles: a crude distillation column of about 34 m and a fatter vacuum column clad in "
          "aluminium sheet with platforms, handrails and caged ladders; a fired heater (a box of profiled cladding on legs, burners beneath, a "
          "sight port glowing: light_firing, its stack chimney_a at 30 m); a catalytic cracker (reactor and regenerator in a three-level steel "
          "frame, the riser and standpipes, its stack chimney_b at 35 m, steam_a over the reactor); a guyed flare stack of 42 m in the far "
          "corner (anchor flare at the tip: the engine's flame and heat shimmer); two floating-roof crude tanks in a concrete bund at the front "
          "(the decks 2 m down inside, rolling ladders); two gas spheres on legs with stairs; pipe racks of two tiers joining them, some pipes "
          "clad; pumps under the rack; a flat-roofed buff-brick control building with ribbon windows by the gate; a chain-link fence; "
          "oil-stained concrete." + _N)


# ---------------------------------------------------------------------------------------------------- 6. fuel depot 1980
def loading_arm(g, x, y, z, rng, reach=2.2, ang=0.0, down=True):
    """A top-loading arm: a riser, a swivel, an inboard arm and an outboard arm with its drop tube and counterweight."""
    col = jit(srgb("#7A7468"), rng, 0.05)
    ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    p0 = np.array([x, y, z])
    p1 = p0 + Z * 0.8
    p2 = p1 + np.array([ca, sa, 0.0]) * reach * 0.55 + Z * 0.15
    p3 = p2 + np.array([ca, sa, 0.0]) * reach * 0.45 - Z * (0.9 if down else -0.4)
    ik.pipe(g, [p0, p1, p2, p3], 0.075, col)
    ik.pipe(g, [p3, p3 - Z * 1.2], 0.06, srgb("#3A3A36"))
    cw = p1 - np.array([ca, sa, 0.0]) * 0.6
    g.box((cw[0] - 0.15, cw[1] - 0.15, cw[2] - 0.1), (cw[0] + 0.15, cw[1] + 0.15, cw[2] + 0.25), "m_iron", jit(WARN, rng, 0.06))
    ik.pipe(g, [p1, cw], 0.04, col)


def build_fueldepot_1980(seed=1981):
    """industry_fueldepot_1980_a: a road fuel depot of about 1980 on 3 x 3 tiles. Three white welded tanks with cone roofs,
    handrails and caged ladders inside a concrete bund wall with a stile over it, a pump slab and a pipe track to a covered
    road tanker gantry (a flat steel canopy of profiled cladding over two bays and a raised loading island with its stair and
    top-loading arms), a single-storey office, a chain-link fence with the gate on the road."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    E = 11.45
    pad = ik.Pad(-E, E, -E, E, z=0.06, step=0.6, seed=seed, relief=0.02, water=BLACK_OIL)
    for (cx, cy, rx, ry) in ((3.0, -9.0, 1.0, 0.6), (-8.0, -3.0, 0.8, 0.5), (6.0, 6.2, 0.9, 0.6)):
        pad.dip(cx, cy, rx, ry, 0.05)
    pad.build(g, "m_paving_oily", OILY, var=0.15, wet=0.5)
    # the tank compound at the back
    bx0, bx1, by0, by1 = -11.0, 11.0, -0.6, 11.0
    bund_wall(g, bx0, by0, bx1, by1, rng, h=1.2, gaps=[(0, 9.4, 12.6)])
    tanks = [(-6.4, 5.2, 3.8, 9.5), (2.6, 5.4, 3.8, 9.5), (8.6, 1.9, 1.7, 6.0)]
    for i, (tx, ty, r, h) in enumerate(tanks):
        tank_modern(g, tx, ty, r, h, rng, jit(PAINT_WHITE, rng, 0.015), z0=pad.height(tx, ty), roof="cone", ladder=True, name=f"tank_{'abc'[i]}",
                    slot="m_iron_tank_white")
    # the walkway between the two big roofs
    za = pad.height(0, 5) + 9.5 + 3.8 * 0.1 * 0.1 + 0.05
    ax, bx = -6.4 + 3.4, 2.6 - 3.4
    g.box((ax, 4.9, za - 0.1), (bx, 5.7, za), "m_iron", STEEL)
    railing(g, [(ax, 4.9), (bx, 4.9)], za, rng, post=1.5)
    railing(g, [(ax, 5.7), (bx, 5.7)], za, rng, post=1.5)
    # the stile over the bund at the gap, the pump slab in front of it, pipes in a trench-side track
    g.box((-1.6, -0.9, -0.1), (1.6, -0.3, 0.2), "m_stone_concrete", (0.72, 0.71, 0.68))
    g.box((-2.6, -4.2, -0.1), (2.6, -1.4, 0.25), "m_stone_concrete", (0.7, 0.69, 0.66))
    for k in range(3):
        px = -1.6 + k * 1.6
        g.box((px - 0.4, -3.4, 0.25), (px + 0.4, -2.2, 0.55), "m_iron", STEEL)
        g.push(vg.frame((px, -2.8, 0.9), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        g.lathe([(0.0, -0.5), (0.25, -0.5), (0.25, 0.1), (0.18, 0.2), (0.18, 0.5), (0.0, 0.5)], 10, "m_iron", jit(srgb("#3A4A5A"), rng, 0.08))
        g.pop()
        ik.pipe(g, [(px, -2.2, 0.9), (px, 0.4, 0.9), (px, 0.4, 0.6), (px + (-6.4 if k == 0 else 2.6 if k == 1 else 8.6) * 0.0, 1.5, 0.6)], 0.1, jit(STEEL, rng, 0.06))
    for (tx, ty, r, h) in tanks:
        ik.pipe(g, [(tx, ty - r, 0.6), (tx, 1.5, 0.6), (0.0, 1.5, 0.6)], 0.11, jit(STEEL, rng, 0.06))
    for k in range(3):
        px = -1.6 + k * 1.6
        ik.pipe(g, [(px, -3.4, 0.9), (px, -4.6, 0.9), (px + 0.4, -5.0, 0.9), (px + 0.4, -5.0, 0.6)], 0.09, jit(STEEL, rng, 0.06))
    # the tanker gantry: a flat canopy over two drive-through bays and the loading island
    gx0, gx1, gy0, gy1, gz = -2.0, 10.6, -11.0, -4.8, 6.6
    for x in (gx0 + 0.4, (gx0 + gx1) / 2, gx1 - 0.4):
        for y in ((gy0 + gy1) / 2,):
            g.box((x - 0.5, y - 0.5, -0.1), (x + 0.5, y + 0.5, 0.25), "m_stone_concrete", (0.72, 0.71, 0.68))
            g.box((x - 0.18, y - 0.18, 0.25), (x + 0.18, y + 0.18, gz), "m_iron", jit(STEEL, rng, 0.05))
    g.box((gx0, gy0, gz), (gx1, gy1, gz + 0.35), "m_iron", _darken(STEEL, 0.9))
    for (lo, hi) in (((gx0 - 0.05, gy0 - 0.05, gz - 0.25), (gx1 + 0.05, gy0 + 0.1, gz + 0.9)), ((gx0 - 0.05, gy1 - 0.1, gz - 0.25), (gx1 + 0.05, gy1 + 0.05, gz + 0.9)),
                     ((gx0 - 0.05, gy0 + 0.1, gz - 0.25), (gx0 + 0.1, gy1 - 0.1, gz + 0.9)), ((gx1 - 0.1, gy0 + 0.1, gz - 0.25), (gx1 + 0.05, gy1 - 0.1, gz + 0.9))):
        g.box(lo, hi, "m_clad_profiled", jit(CLAD if _CLAD else srgb("#8A9488"), rng, 0.03))
    g.box((gx0 + 0.15, gy0 + 0.15, gz + 0.35), (gx1 - 0.15, gy1 - 0.15, gz + 0.4), "m_paving_gravel", (0.45, 0.45, 0.44))
    g.box((gx0 + 0.1, gy0 + 0.1, gz - 0.02), (gx1 - 0.1, gy1 - 0.1, gz), "nosnow_under", (0.35, 0.35, 0.34))
    for k in range(5):
        x = gx0 + 1.6 + k * (gx1 - gx0 - 3.2) / 4
        for y in (gy0 + 1.2, gy1 - 1.2):
            g.box((x - 0.6, y - 0.08, gz - 0.06), (x + 0.6, y + 0.08, gz - 0.02), "emit_window", (0.85, 0.9, 1.0))
    # the island: a raised walkway with fall-arrest gates and the arms
    iy0, iy1 = -8.4, -7.4
    g.box((gx0 + 1.0, iy0, -0.1), (gx1 - 1.0, iy1, 0.3), "m_stone_concrete", jit(WARN, rng, 0.08))    # the island kerb, painted
    for x in np.linspace(gx0 + 1.4, gx1 - 1.4, 5):
        g.box((x - 0.12, (iy0 + iy1) / 2 - 0.12, 0.3), (x + 0.12, (iy0 + iy1) / 2 + 0.12, 3.4), "m_iron", STEEL)
    g.box((gx0 + 1.0, iy0 - 0.2, 3.4), (gx1 - 1.0, iy1 + 0.2, 3.5), "m_iron", _darken(STEEL, 0.85))
    railing(g, [(gx0 + 1.0, iy0 - 0.2), (gx1 - 1.0, iy0 - 0.2)], 3.5, rng, post=1.8)
    railing(g, [(gx0 + 1.0, iy1 + 0.2), (gx1 - 1.0, iy1 + 0.2)], 3.5, rng, post=1.8)
    s0 = np.array([gx0 + 1.2, (iy0 + iy1) / 2, 0.3])
    s1 = np.array([gx0 + 1.2 - 3.0, (iy0 + iy1) / 2, 3.4])
    for sgn in (-1, 1):
        g.beam(s0 + np.array([0, sgn * 0.45, 0]), s1 + np.array([0, sgn * 0.45, 0]), 0.06, 0.25, "m_iron", STEEL, up=Z)
    for f in np.linspace(0.06, 0.94, 12):
        q = s0 + (s1 - s0) * f
        g.box((q[0] - 0.12, q[1] - 0.45, q[2] - 0.03), (q[0] + 0.12, q[1] + 0.45, q[2] + 0.02), "m_iron", STEEL)
    g.box((s1[0] - 0.3, s1[1] - 0.6, -0.1), (s1[0] + 0.3, s1[1] + 0.6, 0.2), "m_stone_concrete", (0.7, 0.69, 0.66))
    for k, x in enumerate(np.linspace(gx0 + 2.6, gx1 - 2.6, 4)):
        loading_arm(g, x, iy0 - 0.1, 3.5, rng, ang=-90.0 if k % 2 else -70.0, down=(k % 3 != 1))
        loading_arm(g, x + 0.8, iy1 + 0.1, 3.5, rng, ang=90.0 if k % 2 else 110.0, down=(k % 3 == 1))
    ik.pipe(g, [(-1.2, -5.0, 0.6), (-1.2, -7.9, 0.6), (gx1 - 1.2, -7.9, 0.6), (gx1 - 1.2, -7.9, 3.3)], 0.1, jit(STEEL, rng, 0.06))
    for x in np.linspace(gx0 + 2.6, gx1 - 2.6, 4):
        ik.pipe(g, [(x, -7.9, 0.6), (x, -7.9, 3.4)], 0.07, jit(STEEL, rng, 0.06))
    for (y0_, y1_) in ((gy0 + 0.2, iy0 - 0.2), (iy1 + 0.2, gy1 - 0.2)):     # the bays: oil-stained concrete with a drain channel
        g.box((gx0 + 0.2, y0_, 0.02), (gx1 - 0.2, y1_, 0.12), "m_stone_concrete", (0.6, 0.59, 0.56))
        yy = (y0_ + y1_) / 2
        g.box((gx0 + 0.6, yy - 0.12, 0.12), (gx1 - 0.6, yy + 0.12, 0.125), "m_iron", (0.1, 0.1, 0.1))
        for k in range(4):
            x, y = rng.uniform(gx0 + 1, gx1 - 1), rng.uniform(y0_ + 0.4, y1_ - 0.4)
            rr = rng.uniform(0.3, 0.7)
            g.add([(x + rr * math.cos(a), y + rr * 0.7 * math.sin(a), 0.127) for a in np.linspace(0, 2 * math.pi, 9, endpoint=False)], [tuple(range(9))], "m_matte",
                  (0.07, 0.065, 0.06))
    g.anchor("loading_a", ((gx0 + gx1) / 2, gy0 + 1.6, 3.0))
    g.anchor("loading_b", ((gx0 + gx1) / 2, gy1 - 1.6, 3.0))
    # the office: one storey of buff brick and cladding, a flat roof
    ox0, ox1, oy0, oy1 = -10.9, -5.6, -10.9, -6.4
    osh = pt.Shell(ox0, oy0, ox1, oy1, -0.2, 3.3)
    ow = osh.opening(0, 2.8, 3.6, 0.95, 1.3, reveal=0.15)
    od = osh.opening(1, 1.4, 1.0, 0.0, 2.2, reveal=0.15)
    osh.build(g, ("m_brick_buff", (0.9, 0.88, 0.84)), uvoff=(rng.uniform(0, 2), 0), cell=2.0, shade=lambda v: 0.85 + 0.15 * min(max(v[2] / 1.2, 0), 1))
    g.push(ow)
    tk.ribbon(g, 3.6, 1.3, rng, bay=1.2, frame=tk.ALU_DARK, glass="glass_window", depth=2.0, sill=True, sill_slot="m_stone_concrete", blinds=0.5)
    g.pop()
    g.push(od)
    tk.ribbon(g, 1.0, 2.2, rng, bay=1.0, frame=tk.ALU_DARK, glass="glass_window", depth=1.5, sill=False, blinds=0.0, open_some=0.0)
    g.pop()
    tk.flat_roof(g, ox0, oy0, ox1, oy1, 3.3, rng, parapet=0.3, wall=0.22, parapet_slot="m_brick_buff", parapet_col=(0.88, 0.86, 0.82), coping="m_alu",
                 coping_col=tk.ALU, surface="m_paving_gravel", col=(0.48, 0.48, 0.47), puddles=1, seed=seed + 1)
    g.anchor("door_office", (ox1 + 0.8, oy0 + 1.4, 0.0))
    # a red foam monitor and an extinguisher stand by the gantry
    g.lathe([(0.0, 0.0), (0.12, 0.0), (0.1, 1.0), (0.0, 1.0)], 8, "m_paint", srgb("#8A2A22"), center=(gx1 + 0.4, gy1 + 0.3, 0.1))
    ik.pipe(g, [(gx1 + 0.4, gy1 + 0.3, 1.1), (gx1 + 0.2, gy1 + 0.1, 1.3)], 0.06, srgb("#8A2A22"))
    # the fence, the gate on the road
    chainlink(g, [(-11.25, -11.25), (11.25, -11.25), (11.25, 11.25), (-11.25, 11.25), (-11.25, -11.25)], rng, h=2.1, post=3.0, gate=(6.4, 22.0))
    g.anchor("door", (3.0, -12.0, 0.0))
    P = []
    pr = random.Random(seed + 9)
    ik.weeds_along(P, (bx0 + 0.4, by1 - 0.4), (bx1 - 0.4, by1 - 0.4), pr, pad.height, every=1.6, off=(-0.2, 0.0), side=1, big=0.0, skip=0.5)
    ik.weeds_along(P, (-11.0, -11.0), (-11.0, -6.0), pr, pad.height, every=1.4, off=(0.0, 0.2), side=-1, big=0.0, skip=0.4)
    return {"main": g, "parts": [], "plants": P, "age": 0.5}


ASSETS["industry_fueldepot_1980_a"] = dict(
    build=build_fueldepot_1980, category="building", footprint=[3, 3], footprint_m=[24.0, 24.0], age=0.5, bevel=0.008, strict=True,
    extra=dict(industry="fuel_depot", era="concrete_and_sodium", years=[1960, 2050], cargo={"accepts": ["fuel"]}),
    cam={"far": dict(shot=(160.0, 135.0, 1.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(46.0, 85.0, 2.0, 24.0), target=(2, -7, 3.0))},
    notes="A road fuel depot of about 1980 on 3 x 3 tiles: three white welded tanks with cone roofs, handrails and caged ladders (tank_a..c at "
          "their roofs) in a concrete bund wall with a stile, a walkway between the two big roofs; a pump slab and pipe track to a covered road "
          "tanker gantry: a flat steel canopy with a profiled-cladding fascia and lights in its soffit (emit_window) over two drive-through bays "
          "along X either side of a raised loading island with its stair and eight top-loading arms (loading_a, loading_b over the bays); "
          "oil-stained bays with drain channels; a one-storey office of buff brick with a flat roof and ribbon windows (door_office); a red foam "
          "monitor; a chain-link fence with barbed-wire arms, the gate on the road (door). The gantry's bays run along X: tankers drive in from "
          "the gate side and stop under the arms." + _N)
