"""The first age's models (step 2b, the notes of step 2b-assets): the coal pit, the ore mine, the ironworks, their fill
levels and moving parts, the yard crane, loads and platform piles for coal, ore and iron, goods models, and the
building sites of a growing town.

Pivots and points are the contract of the notes of step 2b-assets: a works at the centre of its footprint on the ground;
sliding parts in place in their works' frame; turning parts on their own pivot. Built with the town kit's vocabulary
(town.py) and last evening's works (works.py), so everything sits in one world.

Usage: bl.sh <label> art/blender/tiles/age.py [export] [review=pit,mine,iron,crane,sites,goods] [only=<prefix,...>]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import vehicles as VH  # noqa: E402
import works as WK  # noqa: E402

T = C.TILE
UP = np.array([0.0, 0.0, 1.0])
box, cyl, bar = TW.box, TW.cyl, TW.bar
tone, warm, log = WK.tone, WK.warm, WK.log

C.PALETTE.update({
    "wk_coal": ((0.075, 0.075, 0.082), 0.68, 0.0),       # coal in heaps: the wagons' vh_coal (rough 0.32) flashed white facets on a big heap
    "wk_cinder": ((0.50, 0.48, 0.45), 0.97, 0.0),        # the yard of a pit or an ironworks: ash and small coal, grey
    "wk_ore": ((0.50, 0.27, 0.20), 0.92, 0.0),           # iron ore: red-brown lumps (vertex colour runs some to ochre)
    "wk_spoil": ((0.37, 0.36, 0.37), 0.95, 0.0),         # shale from the pit
    "wk_rock": ((0.50, 0.48, 0.44), 0.93, 0.0),          # the mine's crag
    "wk_red": ((0.50, 0.17, 0.13), 0.6, 0.0),            # red oxide paint: the winding wheel, the skip, the crane's gear
    "wk_glow": ((1.0, 0.42, 0.10), 0.5, 0.0),            # molten iron: emissive in the game (GLOW_SLOTS)
    "wk_dark": ((0.035, 0.035, 0.04), 1.0, 0.0),         # the inside of an adit, a shaft, a furnace arch
    "wk_stove": ((0.43, 0.48, 0.55), 0.6, 0.0),          # riveted plate, blue-grey: the hot-blast stoves, the gas main
    "wk_firebrick": ((0.72, 0.62, 0.48), 0.9, 0.0),      # pale furnace brick
})
C.REVIEW_TEX.update({"wk_cinder": ("tex_road_gravel", 3.0, 0.6), "wk_rock": ("tex_stone", 3.0, 0.6)})

META = {}
PARTS = {}


def part(name, **meta):
    def deco(fn):
        PARTS[name] = fn
        if meta:
            META[name] = meta
        return fn
    return deco


def r3(p):
    return [round(float(c), 3) for c in p]


# ------------------------------------------------------------------ heaps

def mound(g, x0, y0, x1, y1, h, slot, seed, cell=0.7, run=None, walls=(), z0=0.0, tone_a=0.3, lumps=0, lump_r=(0.12, 0.26), tint=None,
          fill=1.0):
    """A heap of loose stuff over a rectangle: it rises from the edges at its angle of repose (run metres to reach h),
    stands against the sides named in `walls` ('-x', '+x', '-y', '+y'), has a lumpy top, a tone per face, and loose
    lumps scattered over it. fill < 1 shrinks it towards the walled corner. tint(rng) -> a colour multiplier."""
    rng = np.random.default_rng(seed)
    run = run or h * 1.35
    nx, ny = max(2, int(round((x1 - x0) / cell))), max(2, int(round((y1 - y0) / cell)))

    def height(x, y):
        d = 1e9
        if "-x" not in walls:
            d = min(d, x - x0)
        if "+x" not in walls:
            d = min(d, x1 - x)
        if "-y" not in walls:
            d = min(d, y - y0)
        if "+y" not in walls:
            d = min(d, y1 - y)
        t = float(np.clip(d / run, 0, 1))
        return h * (1 - (1 - t) ** 1.6)

    ids = {}
    for i in range(nx + 1):
        for j in range(ny + 1):
            x, y = x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny
            edge = i in (0, nx) or j in (0, ny)
            if not edge:
                x += float(rng.uniform(-0.3, 0.3)) * (x1 - x0) / nx
                y += float(rng.uniform(-0.3, 0.3)) * (y1 - y0) / ny
            z = height(x, y)
            if z > 0.02:
                z *= float(rng.uniform(0.9, 1.07))
            ids[i, j] = g.vert((x, y, z0 + z))
    pick = tint or (lambda r: (1.0, 1.0, 1.0))
    for i in range(nx):
        for j in range(ny):
            a, b, c, d = ids[i, j], ids[i + 1, j], ids[i + 1, j + 1], ids[i, j + 1]
            for tri in ((a, b, c), (a, c, d)):
                t = float(rng.uniform(1 - tone_a, 1 + tone_a * 0.6))
                m = pick(rng)
                g.face(list(tri), slot, col=(t * m[0], t * m[1], t * m[2]))
    # the sides that stand against a wall are closed down to the ground
    for side in walls:
        if side in ("-x", "+x"):
            i = 0 if side == "-x" else nx
            for j in range(ny):
                a, b = ids[i, j], ids[i, j + 1]
                pa, pb = g.v[a], g.v[b]
                q = [a, b, g.vert((pb[0], pb[1], z0)), g.vert((pa[0], pa[1], z0))]
                g.face(q[::-1] if side == "-x" else q, slot, col=(0.7, 0.7, 0.7))
        else:
            j = 0 if side == "-y" else ny
            for i in range(nx):
                a, b = ids[i, j], ids[i + 1, j]
                pa, pb = g.v[a], g.v[b]
                q = [a, b, g.vert((pb[0], pb[1], z0)), g.vert((pa[0], pa[1], z0))]
                g.face(q if side == "-y" else q[::-1], slot, col=(0.7, 0.7, 0.7))
    for k in range(lumps):
        x, y = float(rng.uniform(x0 + 0.2, x1 - 0.2)), float(rng.uniform(y0 + 0.2, y1 - 0.2))
        z = height(x, y)
        r = float(rng.uniform(*lump_r))
        t = float(rng.uniform(1 - tone_a, 1 + tone_a * 0.8))
        m = pick(rng)
        lump(g, (x, y, z0 + z + r * 0.2), r, slot, (t * m[0], t * m[1], t * m[2]), rng)
    return height


def lump(g, c, r, slot, col, rng, squash=0.8):
    """A lump of coal or ore: six jittered corners, eight flat faces. Angular, never a marble."""
    c = np.asarray(c, float)
    j = lambda: float(rng.uniform(0.65, 1.25))
    a0 = float(rng.uniform(0, 1.5))
    ring = [g.vert(c + (r * j() * math.cos(a0 + k * math.pi / 2), r * j() * math.sin(a0 + k * math.pi / 2), float(rng.uniform(-0.2, 0.2)) * r)) for k in range(4)]
    top, bot = g.vert(c + (float(rng.uniform(-0.3, 0.3)) * r, float(rng.uniform(-0.3, 0.3)) * r, r * squash * j())), g.vert(c - (0, 0, r * squash))
    for k in range(4):
        t = float(rng.uniform(0.8, 1.2))
        g.face([ring[k], ring[(k + 1) % 4], top], slot, col=(col[0] * t, col[1] * t, col[2] * t))
        g.face([ring[(k + 1) % 4], ring[k], bot], slot, col=col)


def ore_tint(rng):
    """Most ore lumps red-brown, some ochre, a few dark: a heap that reads as ore and never as bricks or earth."""
    u = float(rng.uniform(0, 1))
    if u < 0.2:
        return (1.3, 1.25, 0.9)
    if u < 0.3:
        return (0.7, 0.72, 0.8)
    return (1.0, 1.0, 1.0)


def sleeper_wall(g, p0, p1, h=0.9, t=0.26, rng=None, slot="tw_timber"):
    """A low wall of old sleepers laid flat between posts, from p0 to p1 (axis-aligned)."""
    rng = rng or np.random.default_rng(5)
    (xa, ya), (xb, yb) = p0, p1
    along_x = abs(xb - xa) > abs(yb - ya)
    n = max(1, int(round(h / 0.22)))
    for k in range(n):
        c = tone(rng, 0.14)
        z0, z1 = k * h / n, (k + 1) * h / n - 0.015
        if along_x:
            box(g, min(xa, xb), ya - t / 2, z0, max(xa, xb), ya + t / 2, z1, slot, col=c)
        else:
            box(g, xa - t / 2, min(ya, yb), z0, xa + t / 2, max(ya, yb), z1, slot, col=c)
    ln = abs(xb - xa) if along_x else abs(yb - ya)
    for k in range(int(ln / 2.2) + 1):
        f = k / max(1, int(ln / 2.2))
        x, y = xa + (xb - xa) * f, ya + (yb - ya) * f
        box(g, x - 0.16, y - 0.16, -0.2, x + 0.16, y + 0.16, h + 0.12, slot, col=(0.85, 0.85, 0.85))


def round_chimney(g, cx, cy, top, r0=0.95, r1=0.62, plinth=1.2, plinth_h=2.2, bands=(), n=16, slot="tw_brick"):
    """A round tapering brick chimney on a square plinth with oversailing courses at its top (as the sawmill's)."""
    box(g, cx - plinth, cy - plinth, -0.4, cx + plinth, cy + plinth, plinth_h, slot)
    box(g, cx - plinth - 0.1, cy - plinth - 0.1, plinth_h, cx + plinth + 0.1, cy + plinth + 0.1, plinth_h + 0.25, "tw_dressing")
    zb = plinth_h + 0.25
    g.lathe([(r0, zb), (r1, top - 1.2), (r1, top - 1.0)], slot, axis="z", center=(cx, cy, 0), n=n, cap0=False, cap1=False)
    g.lathe([(r1, top - 1.0), (r1 + 0.16, top - 0.85), (r1 + 0.16, top - 0.4), (r1 + 0.06, top - 0.25), (r1 + 0.06, top), (r1 - 0.12, top)],
            "tw_brick_dark", axis="z", center=(cx, cy, 0), n=n, cap0=False, cap1=False)
    g.lathe([(r1 - 0.12, top), (r1 - 0.12, top - 0.6)], "wk_dark", axis="z", center=(cx, cy, 0), n=n, cap0=False, cap1=False)
    TW.opoly(g, [(cx + (r1 - 0.12) * math.cos(a), cy + (r1 - 0.12) * math.sin(a), top - 0.6) for a in np.linspace(0, 2 * math.pi, n, endpoint=False)],
             "wk_dark", UP)
    for z in bands:
        r = r0 + (r1 - r0) * (z - zb) / (top - 1.2 - zb)
        g.lathe([(r + 0.03, z), (r + 0.03, z + 0.14)], "wk_iron", axis="z", center=(cx, cy, 0), n=n, cap0=False, cap1=False)
    return [cx, cy, top]


def brick_house(g, x0, x1, y0, y1, h, rng, pitch=35.0, axis="x", ends=("hip", "hip"), door=None, windows=(), wall="tw_brick",
                roof_slot="tw_slate", ridge="tw_ridge_slate", band=True, footing=0.25, win=(1.0, 1.7), louvre=False):
    """A plain industrial brick building: stone footing, arched windows, a banded eaves course, a slate roof.
    door: (side, along 0..1, width, height); windows: [(side, along 0..1), ...]. Returns (walls, roof height fn)."""
    box(g, x0 - 0.1, y0 - 0.1, -0.4, x1 + 0.1, y1 + 0.1, footing, "tw_stone")
    ws = TW.walls(g, x0, x1, y0, y1, footing, h, wall)
    if door:
        side, s, dw, dh = door
        TW.door(ws[side], ws[side].L * s, dw=dw, dh=dh, z0=footing, fan=True)
    for side, s in windows:
        TW.window(ws[side], ws[side].L * s, footing + 1.0, win[0], win[1], panes=(2, 3), head="arch", rng=rng)
    if band:
        TW.bands(ws, ("+x", "-x", "+y", "-y"), h - 0.38, h - 0.2, "tw_brick_dark")
    zf = TW.roof(g, x0, x1, y0, y1, h, pitch, axis=axis, ends=ends, over=0.35, og=0.3, slot=roof_slot, ridge=ridge, rng=rng)
    if louvre:                                           # a raised louvre along the ridge: heat and smoke out
        k = math.tan(math.radians(pitch))
        if axis == "x":
            hw, yc = (y1 - y0) / 2, (y0 + y1) / 2
            zt = h + k * hw
            lx0, lx1, lw = x0 + 1.5, x1 - 1.5, 1.4
            box(g, lx0, yc - lw / 2, zt - 0.5, lx1, yc + lw / 2, zt + 0.6, "tw_board", col=(0.6, 0.6, 0.6))
            for x in np.arange(lx0 + 0.3, lx1, 0.5):
                for s in (-1, 1):
                    box(g, x - 0.05, yc + s * (lw / 2 + 0.01) - 0.02, zt - 0.1, x + 0.05, yc + s * (lw / 2 + 0.01) + 0.02, zt + 0.55, "tw_timber")
            TW.roof(g, lx0, lx1, yc - lw / 2, yc + lw / 2, zt + 0.6, pitch, axis="x", over=0.4, og=0.3, slot=roof_slot, ridge=ridge, thick=0.1,
                    gutter=False, rng=rng)
    return ws, zf


def tub(g, x, y, z, slot="wk_iron", load=None, rng=None, along="x"):
    """A small mine tub on four wheels, its rail top at z: a tapered iron-bound box, optionally heaped with a load."""
    rng = rng or np.random.default_rng(int(abs(x * 13 + y * 7)) + 1)
    L, W, H = 1.3, 0.8, 0.7
    sub = C.Geo()
    for wx in (-0.38, 0.38):
        for s in (-1, 1):
            sub.cylinder((wx, s * 0.26, 0.16), (wx, s * 0.34, 0.16), 0.16, "wk_iron", n=10)
    sub.box((0, 0, 0.3), (L * 0.8, W * 0.7, 0.08), "tw_timber")
    lo = [np.array([sx * L * 0.4, sy * W * 0.38, 0.34]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    hi = [np.array([sx * L * 0.5, sy * W * 0.5, 0.34 + H]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    sub.prism(lo, hi, slot, cap_hi=False)
    for zz in (0.5, 0.98):                                    # iron bands
        f = (zz - 0.34) / H
        sub.box((0, 0, zz), (L * (0.8 + 0.2 * f) + 0.04, W * (0.76 + 0.24 * f) + 0.04, 0.05), "wk_iron")
    if load:
        mound(sub, -L * 0.48, -W * 0.48, L * 0.48, W * 0.48, 0.28, load, int(rng.integers(1, 999)), cell=0.3, run=0.35, z0=0.34 + H - 0.08,
              tint=ore_tint if load == "wk_ore" else None)
    else:
        sub.box((0, 0, 0.42), (L * 0.78, W * 0.74, 0.02), "wk_dark")
    if along == "x":
        g.extend(sub, xf=lambda p: p + np.array([x, y, z]))
    else:
        g.extend(sub, xf=lambda p: np.array([x - p[1], y + p[0], z + p[2]]))


def trestle_bent(g, x, y0, y1, z_top, rng, w=0.3, brace=True, slot="tw_timber", foot=True):
    """A timber bent across Y at x: two posts, a cap, cross braces, stone pads."""
    for y in (y0, y1):
        box(g, x - w / 2, y - w / 2, -0.2, x + w / 2, y + w / 2, z_top, slot, col=tone(rng, 0.1))
        if foot:
            box(g, x - 0.35, y - 0.35, -0.3, x + 0.35, y + 0.35, 0.18, "tw_stone")
    box(g, x - w / 2, y0 - 0.3, z_top - w, x + w / 2, y1 + 0.3, z_top, slot)
    if brace and z_top > 2.0:
        bar(g, (x, y0, 0.4), (x, y1, z_top - 0.5), 0.1, 0.2, slot)
        bar(g, (x, y1, 0.4), (x, y0, z_top - 0.5), 0.1, 0.2, slot)


def railing(g, p0, p1, h=1.0, step=1.6, slot="tw_timber", w=0.09):
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    ln = float(np.linalg.norm(p1 - p0))
    n = max(1, int(round(ln / step)))
    for k in range(n + 1):
        p = p0 + (p1 - p0) * k / n
        box(g, p[0] - w / 2, p[1] - w / 2, p[2], p[0] + w / 2, p[1] + w / 2, p[2] + h, slot)
    bar(g, p0 + UP * h, p1 + UP * h, w, w, slot)
    bar(g, p0 + UP * h * 0.5, p1 + UP * h * 0.5, w * 0.7, w * 0.7, slot)


def chute(g, x, y, z, slot="wk_iron", w=1.0, reach=0.65, drop=0.6, sign=1):
    """A loading chute on a shed's +X face (sign 1) at (x, y, z): an iron trough tipping outwards, cheeks, a lever."""
    x1, z1 = x + sign * reach, z - drop
    TW.opoly(g, [(x, y - w / 2, z), (x, y + w / 2, z), (x1, y + w / 2, z1), (x1, y - w / 2, z1)], slot, np.array([sign * 0.5, 0, 1.0]))
    TW.opoly(g, [(x, y - w / 2, z - 0.08), (x, y + w / 2, z - 0.08), (x1, y + w / 2, z1 - 0.08), (x1, y - w / 2, z1 - 0.08)], slot,
             np.array([-sign * 0.5, 0, -1.0]))
    for s in (-1, 1):
        yy = y + s * w / 2
        pts = [(x, yy, z - 0.08), (x1, yy, z1 - 0.08), (x1, yy, z1 + 0.35), (x, yy, z + 0.5)]
        TW.opoly(g, pts, slot, np.array([0, s, 0.0]))
        TW.opoly(g, pts, slot, np.array([0, -s, 0.0]))
    bar(g, (x - sign * 0.1, y + w / 2 + 0.12, z + 0.5), (x1, y + w / 2 + 0.12, z1 + 1.1), 0.06, 0.06, "wk_red")       # the lever
    box(g, x1 - 0.12, y + w / 2 + 0.02, z1 + 1.0, x1 + 0.12, y + w / 2 + 0.22, z1 + 1.25, "wk_red")


# ------------------------------------------------------------------ the coal pit

PIT_SHAFT = (-0.5, -3.0)
PIT_WHEEL = (-2.0, -3.0, 11.2)
PIT_SMOKE = (-12.0, 4.5, 13.0)
PIT_CRANE = (13.4, -12.6, 0.0)
PIT_BANK = 4.4                 # the pit bank: the landing where tubs leave the cage, and the gantry's deck
PIT_HEAP = (1.8, 4.8, 13.4, 14.8)


def headframe(g, rng):
    sx, sy = PIT_SHAFT
    top = 10.6
    half = lambda z: 1.9 - 0.6 * z / top
    # the shaft collar and the boarded lower part up to the bank
    box(g, sx - 2.2, sy - 2.2, -0.4, sx + 2.2, sy + 2.2, 0.35, "tw_stone")
    hb = half(PIT_BANK)
    for (ax, ay), (bx, by), n in (((-1, -1), (1, -1), (0, -1)), ((1, -1), (1, 1), (1, 0)), ((1, 1), (-1, 1), (0, 1)), ((-1, 1), (-1, -1), (-1, 0))):
        h0 = half(0.35)
        pts = [(sx + ax * h0, sy + ay * h0, 0.35), (sx + bx * h0, sy + by * h0, 0.35), (sx + bx * hb, sy + by * hb, PIT_BANK), (sx + ax * hb, sy + ay * hb, PIT_BANK)]
        TW.opoly(g, pts, "tw_board", np.array([n[0], n[1], 0.0]), col=(0.8, 0.8, 0.8))
    # a door in the +Y side at the ground
    box(g, sx - 0.6, sy + half(1.0) - 0.02, 0.35, sx + 0.6, sy + half(1.0) + 0.1, 2.3, "tw_door", col=(0.7, 0.6, 0.5))
    # the four legs, girts and cross braces
    for ax in (-1, 1):
        for ay in (-1, 1):
            bar(g, (sx + ax * 1.9, sy + ay * 1.9, 0.0), (sx + ax * half(top), sy + ay * half(top), top), 0.38, 0.38, "tw_timber", col=tone(rng, 0.1))
    tiers = [PIT_BANK, 6.5, 8.6, top]
    for z in tiers:
        hh = half(z)
        for (ax, ay), (bx, by) in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            bar(g, (sx + ax * hh, sy + ay * hh, z), (sx + bx * hh, sy + by * hh, z), 0.26, 0.26, "tw_timber")
    for za, zb in zip(tiers[:-1], tiers[1:]):
        ha, hb2 = half(za), half(zb)
        for (ax, ay), (bx, by) in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            bar(g, (sx + ax * ha, sy + ay * ha, za), (sx + bx * hb2, sy + by * hb2, zb), 0.16, 0.2, "tw_timber")
            bar(g, (sx + bx * ha, sy + by * ha, za), (sx + ax * hb2, sy + ay * hb2, zb), 0.16, 0.2, "tw_timber")
    # the bank: a deck round the frame with a railing
    box(g, sx - 2.7, sy - 2.7, PIT_BANK - 0.16, sx + 2.7, sy + 2.7, PIT_BANK, "rd_plank")
    for (a, b) in (((sx - 2.6, sy - 2.6), (sx + 2.6, sy - 2.6)), ((sx - 2.6, sy + 2.6), (sx + 2.6, sy + 2.6)), ((sx - 2.6, sy - 2.6), (sx - 2.6, sy + 2.6))):
        railing(g, (a[0], a[1], PIT_BANK), (b[0], b[1], PIT_BANK), step=1.3)
    for ax in (-1, 1):                                       # posts under the deck's corners
        for ay in (-1, 1):
            box(g, sx + ax * 2.5 - 0.13, sy + ay * 2.5 - 0.13, -0.2, sx + ax * 2.5 + 0.13, sy + ay * 2.5 + 0.13, PIT_BANK - 0.16, "tw_timber")
    # the cage standing at the bank (seen between the legs), dark shaft below
    box(g, sx - 0.75, sy - 0.6, PIT_BANK, sx + 0.75, sy + 0.6, PIT_BANK + 2.0, "wk_iron")
    box(g, sx - 0.78, sy - 0.63, PIT_BANK + 2.0, sx + 0.78, sy + 0.63, PIT_BANK + 2.1, "wk_red")
    # the head: bearing beams for the wheel reaching back over the stays, pillow blocks, a top deck and rail
    wx, wy, wz = PIT_WHEEL
    for s in (-1, 1):
        box(g, wx - 1.9, wy + s * 0.62 - 0.2, top, sx + half(top) + 0.4, wy + s * 0.62 + 0.2, top + 0.36, "tw_timber")
        box(g, wx - 0.3, wy + s * 0.62 - 0.17, top + 0.36, wx + 0.3, wy + s * 0.62 + 0.17, wz + 0.16, "wk_iron")
        # the raking back stays down towards the engine house, on stone pads
        bar(g, (wx - 1.6, wy + s * 0.62, top + 0.1), (-7.6, wy + s * 1.7, 0.0), 0.36, 0.36, "tw_timber", col=tone(rng, 0.1))
        box(g, -8.1, wy + s * 1.7 - 0.45, -0.3, -7.2, wy + s * 1.7 + 0.45, 0.25, "tw_stone")
    bar(g, (-5.0, wy - 1.25, 5.4), (-5.0, wy + 1.25, 5.4), 0.2, 0.2, "tw_timber")       # a tie between the stays
    ht = half(top)
    box(g, sx - ht - 0.3, sy - ht - 0.3, top - 0.02, sx + ht + 0.3, wy - 0.85, top + 0.08, "rd_plank")
    box(g, sx - ht - 0.3, wy + 0.85, top - 0.02, sx + ht + 0.3, sy + ht + 0.3, top + 0.08, "rd_plank")
    for (a, b) in (((sx - ht - 0.25, sy - ht - 0.25), (sx + ht + 0.25, sy - ht - 0.25)), ((sx + ht + 0.25, sy - ht - 0.25), (sx + ht + 0.25, sy + ht + 0.25)),
                   ((sx + ht + 0.25, sy + ht + 0.25), (sx - ht - 0.25, sy + ht + 0.25))):
        railing(g, (a[0], a[1], top + 0.08), (b[0], b[1], top + 0.08), h=0.9, step=1.5, w=0.07)
    # the ropes: down the shaft from the wheel's front, and from its top back to the drum in the engine house
    bar(g, (wx + 1.5, wy, wz), (wx + 1.5, wy, PIT_BANK + 2.1), 0.05, 0.05, "wk_iron")
    bar(g, (wx - 0.4, wy, wz + 1.45), (-8.9, wy, 3.9), 0.05, 0.05, "wk_iron")


def pit_wheel_geo(r=1.5):
    """The winding wheel: a channelled rim, eight spokes, a hub and its axle. Pivot on the axle, the axle along Y."""
    g = C.Geo()
    g.lathe([(r - 0.14, -0.1), (r, -0.1), (r, 0.1), (r - 0.14, 0.1), (r - 0.14, -0.1)], "wk_red", axis="y", n=28, smooth=False, cap0=False, cap1=False)
    for k in range(8):
        a = 2 * math.pi * k / 8
        bar(g, (0.15 * math.sin(a), 0, 0.15 * math.cos(a)), ((r - 0.1) * math.sin(a), 0, (r - 0.1) * math.cos(a)), 0.1, 0.1, "wk_red")
    g.lathe([(0.0, -0.2), (0.24, -0.2), (0.24, 0.2), (0.0, 0.2)], "wk_iron", axis="y", n=12, smooth=False)
    g.cylinder((0, -0.85, 0), (0, 0.85, 0), 0.08, "wk_iron", n=8)
    return g


@part("wk_pit_wheel", origin="on the axle, the axle along Y: turn about Y", place=list(PIT_WHEEL))
def pit_wheel():
    return pit_wheel_geo()


def screens(g, rng):
    """The screen shed on trestle legs along the +X edge: boarded, a slate roof with a louvre, windows, two chutes."""
    x0, x1, y0, y1 = 9.4, 15.3, -9.5, 2.5
    fl, ze = 4.2, 7.0
    for x in (x0 + 0.15, x1 - 0.15):
        for y in np.linspace(y0 + 0.15, y1 - 0.15, 4):
            box(g, x - 0.17, y - 0.17, -0.2, x + 0.17, y + 0.17, fl, "tw_timber", col=tone(rng, 0.1))
            box(g, x - 0.4, y - 0.4, -0.3, x + 0.4, y + 0.4, 0.2, "tw_stone")
    ys = np.linspace(y0 + 0.15, y1 - 0.15, 4)
    for x in (x0 + 0.15, x1 - 0.15):                              # braces along the sides
        for ya, yb in zip(ys[:-1], ys[1:]):
            bar(g, (x, ya, 0.4), (x, yb, fl - 0.5), 0.1, 0.2, "tw_timber")
            bar(g, (x, yb, 0.4), (x, ya, fl - 0.5), 0.1, 0.2, "tw_timber")
    for y in ys:
        bar(g, (x0 + 0.15, y, 0.4), (x1 - 0.15, y, fl - 0.5), 0.1, 0.2, "tw_timber")
    box(g, x0 - 0.1, y0 - 0.1, fl - 0.3, x1 + 0.1, y1 + 0.1, fl, "tw_timber")
    ws = TW.walls(g, x0, x1, y0, y1, fl, ze, "tw_board")
    for side in ("+x", "-x"):
        w = ws[side]
        for s in (0.2, 0.5, 0.8):
            TW.window(w, w.L * s, fl + 1.1, 1.0, 1.1, panes=(3, 2), rng=rng)
    w = ws["-x"]
    # the gantry's doorway in the -X wall (dark), where the tubs come in
    gy = PIT_SHAFT[1]
    box(g, x0 - 0.04, gy - 1.0, fl + 0.05, x0 + 0.02, gy + 1.0, fl + 2.1, "wk_dark")
    TW.roof(g, x0, x1, y0, y1, ze, 30.0, axis="y", ends=("gable", "gable"), over=0.45, og=0.4, slot="tw_slate", ridge="tw_ridge_slate", gable_slot="tw_board",
            rng=rng)
    k = math.tan(math.radians(30.0))
    zt = ze + k * (x1 - x0) / 2
    xc = (x0 + x1) / 2
    box(g, xc - 0.6, y0 + 1.5, zt - 0.4, xc + 0.6, y1 - 1.5, zt + 0.5, "tw_board", col=(0.6, 0.6, 0.6))
    TW.roof(g, xc - 0.6, xc + 0.6, y0 + 1.5, y1 - 1.5, zt + 0.5, 30.0, axis="y", over=0.35, og=0.3, slot="tw_slate", ridge="tw_ridge_slate", thick=0.1,
            gutter=False, rng=rng)
    for y in (-6.5, -0.5):
        chute(g, x1 + 0.02, y, fl + 0.25, reach=0.5, drop=0.5)
    # the chute to the heap from the +Y gable: a trough on a trestle
    bar(g, (12.3, y1, fl + 0.7), (10.6, 7.6, 3.3), 1.1, 0.12, "tw_timber")
    for s in (-1, 1):
        bar(g, (12.3 + s * 0.55, y1, fl + 0.95), (10.6 + s * 0.55, 7.6, 3.55), 0.08, 0.5, "tw_timber")
    for s in (-1, 1):
        box(g, 11.3 + s * 0.6 - 0.1, 5.4 - 0.1, -0.2, 11.3 + s * 0.6 + 0.1, 5.4 + 0.1, 4.0, "tw_timber")
    return ze


@part("wk_pit")
def pit():
    g = C.Geo()
    rng = np.random.default_rng(71)
    # the yard: ash and small coal, darker towards the heap and the screens
    # lighter where carts and men go (round the screens, to the engine house), darker by the heap
    path = lambda x, y: max(0.0, 0.55 - abs(y + 9.0 - 0.25 * x) / 9.0) + (0.25 if x > 8 and y < 3 else 0.0) - (0.5 if (x > 0 and y > 3.5) else 0.0)
    WK.ground_patch(g, -15.0, -15.0, 15.7, 15.3, 31, slot="wk_cinder", cell=1.5, rough=0.14, light=path)
    headframe(g, rng)
    # the gantry from the bank to the screens: a deck on bents with rails, railings and two tubs
    sy = PIT_SHAFT[1]
    box(g, 2.2, sy - 1.25, PIT_BANK - 0.16, 9.4, sy + 1.25, PIT_BANK, "rd_plank")
    for s in (-1, 1):
        box(g, 2.2, sy + s * 1.1 - 0.13, PIT_BANK - 0.42, 9.4, sy + s * 1.1 + 0.13, PIT_BANK - 0.16, "tw_timber")
        box(g, PIT_SHAFT[0], sy + s * 0.3 - 0.03, PIT_BANK, 10.2, sy + s * 0.3 + 0.03, PIT_BANK + 0.07, "wk_iron")
        railing(g, (2.4, sy + s * 1.18, PIT_BANK), (9.3, sy + s * 1.18, PIT_BANK), step=1.4)
    for x in (4.6, 7.2):
        trestle_bent(g, x, sy - 1.1, sy + 1.1, PIT_BANK - 0.4, rng)
    tub(g, 3.6, sy, PIT_BANK + 0.07, load="wk_coal", rng=rng)
    tub(g, 6.4, sy, PIT_BANK + 0.07, load="wk_coal", rng=rng)
    screens(g, rng)
    # the winding-engine house, its boiler lean-to and the chimney
    ws, zf = brick_house(g, -14.6, -8.9, -7.2, 1.0, 4.8, rng, axis="y", ends=("hip", "hip"), door=("-y", 0.5, 1.5, 2.5),
                         windows=(("+x", 0.22), ("+x", 0.78), ("-x", 0.3), ("-x", 0.7), ("+y", 0.5)))
    box(g, -8.92, sy - 0.5, 3.3, -8.84, sy + 0.5, 4.3, "wk_dark")                              # where the rope goes in
    box(g, -14.2, 1.0, -0.3, -9.8, 3.6, 2.6, "tw_brick")
    TW.lean_to(g, -14.2, -9.8, 1.0, 3.6, 2.6, 3.5, "+y", slot="tw_slate")
    smoke = round_chimney(g, PIT_SMOKE[0], PIT_SMOKE[1], PIT_SMOKE[2], r0=0.8, r1=0.52, plinth=1.0, plinth_h=1.9, bands=(6.0, 9.5))
    # the lamp cabin and office: a small boarded hut with a stove pipe, a bench outside
    hx0, hx1, hy0, hy1 = -6.6, -2.4, 8.8, 13.2
    box(g, hx0 - 0.1, hy0 - 0.1, -0.3, hx1 + 0.1, hy1 + 0.1, 0.25, "tw_stone")
    hw = TW.walls(g, hx0, hx1, hy0, hy1, 0.25, 2.8, "tw_board")
    TW.door(hw["-y"], hw["-y"].L * 0.3, dw=0.9, dh=2.0, z0=0.25, fan=False)
    TW.window(hw["-y"], hw["-y"].L * 0.72, 1.2, 0.9, 1.0, panes=(2, 2), rng=rng)
    TW.window(hw["+x"], hw["+x"].L * 0.5, 1.2, 0.9, 1.0, panes=(2, 2), rng=rng)
    TW.roof(g, hx0, hx1, hy0, hy1, 2.8, 34.0, axis="x", ends=("gable", "gable"), over=0.3, og=0.25, slot="wk_felt", ridge="wk_felt", gable_slot="tw_board",
            thick=0.1, gutter=False, rng=rng)
    cyl(g, (hx0 + 0.9, hy1 - 1.0, 2.6), (hx0 + 0.9, hy1 - 1.0, 4.9), 0.09, "wk_iron", n=8)
    TW.bench(g, -4.5, 8.2, 0.0)
    # pit props: a stack of thin trunks by the crane, and a few long ones lying ready
    WK.bearers(g, [-14.0, -12.2], 7.4, 10.4, along="x", rng=rng)
    WK.log_stack(g, 7.5, -13.1, 2.6, 10, 5, rng, r=0.14, along="y", z0=0.2)
    for k in range(3):
        log(g, (1.0 + k * 0.1, -14.4 + k * 0.4, 0.14), (6.4, -14.3 + k * 0.42, 0.14), 0.13, rng)
    # the spoil heap behind, with a tub at its foot
    mound(g, -15.2, -15.2, -6.4, -8.4, 2.5, "wk_spoil", 77, cell=0.8, run=3.6, tone_a=0.14, lumps=40, lump_r=(0.1, 0.24))
    tub(g, -5.4, -11.0, 0.0, rng=rng)
    # a water barrel, a coal barrow's worth of small things by the engine house
    TW.barrel(g, -8.3, -8.0, h=0.9, r=0.3)
    TW.barrel(g, -7.6, -8.3, h=0.9, r=0.3)
    META["wk_pit"] = {"origin": "the centre of the 2 x 2 footprint on the ground; +X the open side (the screens and their chutes)",
                      "smoke": [list(PIT_SMOKE)], "smoke_name": "wk_pit.smoke",
                      "points": {"wheel": list(PIT_WHEEL), "crane": list(PIT_CRANE), "smoke": list(PIT_SMOKE)},
                      "parts": {"wk_pit_wheel": {"turns": "about Y", "at": list(PIT_WHEEL)},
                                "crane": {"at": list(PIT_CRANE), "out_deg": 0, "rest_deg": 150}}}
    return g


def pit_coal(level):
    """The pit's coal heap at fill level 0 (the stance: sleeper walls and a dark floor) .. 4 (full, about 3.2 m)."""
    g = C.Geo()
    rng = np.random.default_rng(90 + level)
    x0, y0, x1, y1 = PIT_HEAP
    sleeper_wall(g, (x0 - 0.2, y1 + 0.2), (x1 + 0.1, y1 + 0.2), h=1.0, rng=rng)
    sleeper_wall(g, (x0 - 0.2, y0), (x0 - 0.2, y1 + 0.2), h=1.0, rng=rng)
    WK.ground_patch(g, x0, y0 - 0.3, x1, y1, 50, slot="wk_coal", z=0.05, cell=1.6, rough=0.3)
    spec = {0: None, 1: (0.45, 0.9, 30), 2: (0.65, 1.7, 70), 3: (0.85, 2.5, 110), 4: (1.0, 3.2, 150)}[level]
    if spec:
        f, h, lumps = spec
        # the heap grows out from the walled corner
        mound(g, x0, y1 - (y1 - y0) * f, x0 + (x1 - x0) * f, y1, h, "wk_coal", 300 + level, cell=0.5, run=h * 1.25, walls=("-x", "+y"), lumps=lumps * 2,
              lump_r=(0.12, 0.26))
    return g


for _lv in range(5):
    PARTS[f"wk_pit_coal_{_lv}"] = (lambda lv=_lv: pit_coal(lv))
    META[f"wk_pit_coal_{_lv}"] = {"origin": "as wk_pit (in place)", "level": _lv}


def boards_x(g, x, y0, y1, z0, z1, rng, sign=1, slot="tw_fence"):
    """Two boards nailed crosswise over an opening that faces +-X."""
    for (ya, za, yb, zb) in ((y0, z0, y1, z1), (y0, z1, y1, z0)):
        bar(g, (x + sign * 0.06, ya, za), (x + sign * 0.06, yb, zb), 0.06, 0.24, slot, col=tone(rng, 0.1))


def boards_y(g, y, x0, x1, z0, z1, rng, sign=1, slot="tw_fence"):
    for (xa, za, xb, zb) in ((x0, z0, x1, z1), (x0, z1, x1, z0)):
        bar(g, (xa, y + sign * 0.06, za), (xb, y + sign * 0.06, zb), 0.24, 0.06, slot, col=tone(rng, 0.1))


@part("wk_pit_shut", origin="as wk_pit (in place): draw it while the pit is dormant")
def pit_shut():
    """The dormant marker: a pale paling with a closed gate along the open side, boards across the doors and the
    screens' chutes, a boarded lid on the gantry's end."""
    g = C.Geo()
    rng = np.random.default_rng(72)
    TW.paling(g, (15.75, -15.4), (15.75, 15.4), h=1.5, slot="tw_fence")
    TW.paling(g, (15.75, 15.4), (8.0, 15.4), h=1.5, slot="tw_fence")
    TW.paling(g, (15.75, -15.4), (8.0, -15.4), h=1.5, slot="tw_fence")
    boards_y(g, -7.2, -12.9, -10.6, 0.3, 2.9, rng, sign=-1)                       # the engine house door
    sx, sy = PIT_SHAFT
    boards_y(g, sy + 1.84, sx - 0.9, sx + 0.9, 0.4, 2.4, rng, sign=1)             # the headframe's door
    for y in (-6.5, -0.5):                                                        # the chutes
        boards_x(g, 16.0 - 0.3, y - 0.7, y + 0.7, 3.4, 5.0, rng, sign=1)
    boards_x(g, 9.4, sy - 1.1, sy + 1.1, PIT_BANK + 0.1, PIT_BANK + 2.1, rng, sign=-1)
    return g


# ------------------------------------------------------------------ the ore mine

MINE_ADIT_Y = -2.0
MINE_RAIL = 4.0                 # the tramway's rail top: level from the adit to over the bin
MINE_TUB = (-3.0, MINE_ADIT_Y, MINE_RAIL)
MINE_TRAVEL = (13.5, 0.0, 0.0)
MINE_SMOKE = (-1.5, -12.0, 4.4)
MINE_CRANE = (13.4, 12.6, 0.0)
MINE_BIN = (8.6, -6.0, 15.2, 2.0)
MINE_HEAP = (2.6, 5.6, 10.8, 14.8)


def crag_height(x, y):
    """The mine's crag: a cliff to +X (the adit's face), a steep back, strata in ledges, a wandering outline."""
    wob = 0.9 * math.sin(y * 0.55 + 1.0) + 0.5 * math.sin(y * 1.3)
    xb0 = -15.1 + 0.4 * wob
    xf0 = -3.9 + 0.35 * math.sin(y * 0.9 + 2.0)
    if x >= xf0 or x <= xb0:
        return 0.0
    hy = 7.7 * float(np.clip(1 - (abs(y - 1.0) / (14.0 + 0.6 * math.sin(x * 0.7))) ** 3.0, 0, 1)) ** 0.6
    fx = min((xf0 - x) / 1.3, (x - xb0) / 3.4, 1.0)
    h = hy * fx ** 0.7
    led = math.floor(h / 1.5 + 0.4) * 1.5
    return max(0.0, 0.16 * h + 0.84 * min(led, hy))


def crag(g, seed):
    rng = np.random.default_rng(seed)
    x0, x1, y0, y1 = -15.8, -3.4, -14.4, 15.6
    nx, ny = 17, 40
    ids, hs = {}, {}
    for i in range(nx + 1):
        for j in range(ny + 1):
            x, y = x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny
            if 0 < i < nx and 0 < j < ny:
                x += float(rng.uniform(-0.22, 0.22))
                y += float(rng.uniform(-0.22, 0.22))
            h = crag_height(x, y)
            if h > 6.3:                                              # a flat top: one cap of turf, not a dome
                h = 6.3 + (h - 6.3) * 0.12 + float(rng.uniform(-0.05, 0.05))
            elif h > 0.05:
                h += float(rng.uniform(-0.22, 0.28))
            hs[i, j] = h
            ids[i, j] = g.vert((x, y, max(h, 0.0) - (0.3 if h <= 0.05 else 0.0)))
    for i in range(nx):
        for j in range(ny):
            q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            if max(hs[k] for k in q) <= 0.05:
                continue
            for tri in ((q[0], q[1], q[2]), (q[0], q[2], q[3])) if (i + j) % 2 else ((q[0], q[1], q[3]), (q[1], q[2], q[3])):
                pts = [np.array(g.v[ids[k]]) for k in tri]
                n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
                n /= max(np.linalg.norm(n), 1e-6)
                zmean = float(np.mean([p[2] for p in pts]))
                t = float(rng.uniform(0.9, 1.08))
                if zmean > 6.22:                                     # the top: weathered rock, lighter, with bushes on it
                    w2 = float(rng.uniform(0.97, 1.03))
                    g.face([ids[k] for k in tri], "wk_rock", col=(1.12 * t * w2, 1.1 * t, 1.02 * t / w2))
                    continue
                band = 0.82 if int((zmean + 0.4) / 1.5) % 2 else 1.07  # strata: a tone per bed
                lit = 0.86 + 0.2 * max(n[2], 0.0)                     # ledges lighter than faces
                w = float(rng.uniform(0.97, 1.03))
                g.face([ids[k] for k in tri], "wk_rock", col=(t * band * lit * w, t * band * lit, t * band * lit / w))
    # loose rocks at the foot of the face, a few shrubs on the top
    for k in range(16):
        y = float(rng.uniform(-11.0, 12.0))
        if abs(y - MINE_ADIT_Y) < 2.4:
            continue
        TW.boulder(g, (float(rng.uniform(-3.5, -2.2)), y, 0.1), float(rng.uniform(0.5, 1.1)), rng, col=tone(rng, 0.12))
    # big faceted blocks half sunk in the slopes: crevices, hard shadows and a broken outline, so it is a crag and
    # not a smooth dome
    placed = 0
    for k in range(200):
        if placed >= 20:
            break
        x, y = float(rng.uniform(-14.6, -4.4)), float(rng.uniform(-12.5, 14.0))
        h = crag_height(x, y)
        size = float(rng.uniform(1.5, 3.1))
        if not (1.2 < h < 6.3) or (abs(y - MINE_ADIT_Y) < 2.6 + size and x > -9.0) or x - size < -15.6 or abs(y) + size > 15.4 or x + size > -3.2:
            continue
        TW.boulder(g, (x, y, h - size * 0.3), size, rng, flat=float(rng.uniform(0.7, 1.0)), col=(1.08, 1.06, 1.03))
        placed += 1
    for k in range(26):                                             # bushes and heather in drifts on the top
        x, y = float(rng.uniform(-13.0, -6.2)), float(rng.uniform(-8.5, 10.5))
        if crag_height(x, y) < 6.3 or abs(y - MINE_ADIT_Y) < 1.2 and x > -7.5:
            continue
        r = float(rng.uniform(0.45, 1.0))
        TW.ico(g, (x, y, 6.3 + r * 0.45), r, "tw_hedge", col=TW.hue(rng, 0.1), squash=0.7, rng=rng, jitter=0.2)
        if rng.uniform() < 0.5:
            TW.ico(g, (x + r * 0.8, y + float(rng.uniform(-0.5, 0.5)), 6.3 + r * 0.25), r * 0.6, "tw_flower_p", col=(0.8, 0.75, 0.85), squash=0.55, rng=rng, jitter=0.2)


def ore_bin(g, rng):
    """A timber ore bin on legs at the +X edge: a boarded hopper with posts, open on top, two chutes to +X."""
    x0, y0, x1, y1 = MINE_BIN
    fl, top = 2.6, 4.5
    for x in (x0 + 0.2, (x0 + x1) / 2, x1 - 0.2):
        for y in (y0 + 0.2, (y0 + y1) / 2, y1 - 0.2):
            box(g, x - 0.18, y - 0.18, -0.2, x + 0.18, y + 0.18, top + 0.1, "tw_timber", col=tone(rng, 0.1))
            box(g, x - 0.4, y - 0.4, -0.3, x + 0.4, y + 0.4, 0.2, "tw_stone")
    for x in (x0 + 0.2, x1 - 0.2):
        for ya, yb in ((y0 + 0.2, (y0 + y1) / 2), ((y0 + y1) / 2, y1 - 0.2)):
            bar(g, (x, ya, 0.4), (x, yb, fl - 0.3), 0.1, 0.2, "tw_timber")
            bar(g, (x, yb, 0.4), (x, ya, fl - 0.3), 0.1, 0.2, "tw_timber")
    box(g, x0, y0, fl - 0.25, x1, y1, fl, "tw_timber")
    n = 7
    for k in range(n):                                             # the boarded sides, plank by plank
        z0, z1 = fl + k * (top - fl) / n, fl + (k + 1) * (top - fl) / n - 0.02
        c = tone(rng, 0.12)
        box(g, x0, y0, z0, x1, y0 + 0.1, z1, "tw_board", col=c, bottom=True)
        box(g, x0, y1 - 0.1, z0, x1, y1, z1, "tw_board", col=c, bottom=True)
        box(g, x0, y0, z0, x0 + 0.1, y1, z1, "tw_board", col=c, bottom=True)
        box(g, x1 - 0.1, y0, z0, x1, y1, z1, "tw_board", col=c, bottom=True)
    box(g, x0 + 0.1, y0 + 0.1, fl, x1 - 0.1, y1 - 0.1, fl + 0.06, "wk_dark")
    for y in (-4.5, 0.5):
        chute(g, x1 + 0.02, y, fl + 0.35, reach=0.6, drop=0.55)
    return fl


@part("wk_mine")
def mine():
    g = C.Geo()
    rng = np.random.default_rng(91)
    WK.ground_patch(g, -4.5, -15.0, 15.7, 15.3, 41, slot="wk_cinder", cell=1.8, rough=0.14, light=lambda x, y: 0.25)
    crag(g, 93)
    ay = MINE_ADIT_Y
    # the adit: a stone portal built into the face, a timber frame in its mouth, darkness behind
    box(g, -6.4, ay - 1.9, -0.3, -4.5, ay + 1.9, 6.9, "tw_stone")
    box(g, -6.4, ay - 2.05, 6.9, -4.42, ay + 2.05, 7.15, "tw_stone", col=(0.85, 0.85, 0.85))
    box(g, -4.52, ay - 1.15, MINE_RAIL - 0.16, -4.46, ay + 1.15, MINE_RAIL + 2.3, "wk_dark")
    for s in (-1, 1):
        box(g, -4.5, ay + s * 1.25 - 0.17, MINE_RAIL - 0.16, -4.16, ay + s * 1.25 + 0.17, MINE_RAIL + 2.3, "tw_timber", col=tone(rng, 0.1))
    box(g, -4.52, ay - 1.6, MINE_RAIL + 2.3, -4.12, ay + 1.6, MINE_RAIL + 2.66, "tw_timber")
    # the tramway: a level deck on timber bents from the adit to over the bin, rails, railings
    x_end = MINE_BIN[2] - 0.3
    box(g, -4.5, ay - 1.15, MINE_RAIL - 0.16, x_end, ay + 1.15, MINE_RAIL, "rd_plank")
    for s in (-1, 1):
        box(g, -4.5, ay + s * 1.0 - 0.14, MINE_RAIL - 0.46, x_end, ay + s * 1.0 + 0.14, MINE_RAIL - 0.16, "tw_timber")
        box(g, -4.6, ay + s * 0.3 - 0.03, MINE_RAIL, x_end, ay + s * 0.3 + 0.03, MINE_RAIL + 0.07, "wk_iron")
        railing(g, (-4.0, ay + s * 1.08, MINE_RAIL), (MINE_BIN[0] - 0.4, ay + s * 1.08, MINE_RAIL), step=1.5)
    for x in (-1.6, 1.6, 4.8, 7.6):
        trestle_bent(g, x, ay - 1.0, ay + 1.0, MINE_RAIL - 0.44, rng)
    for xa, xb in ((-1.6, 1.6), (1.6, 4.8), (4.8, 7.6)):              # braces along the trestle
        for s in (-1, 1):
            bar(g, (xa, ay + s * 1.0, 0.4), (xb, ay + s * 1.0, MINE_RAIL - 0.7), 0.1, 0.18, "tw_timber")
    box(g, x_end - 0.2, ay - 0.6, MINE_RAIL, x_end, ay + 0.6, MINE_RAIL + 0.5, "tw_timber")         # the stop at the end
    ore_bin(g, rng)
    # a stone powder house with a slate roof, away from everything
    px0, px1, py0, py1 = -2.6, 0.4, 9.6, 12.6
    pw = TW.walls(g, px0, px1, py0, py1, -0.3, 2.3, "tw_stone")
    TW.door(pw["+x"], pw["+x"].L * 0.5, dw=0.9, dh=1.8, z0=0.0, fan=False)
    TW.roof(g, px0, px1, py0, py1, 2.3, 40.0, axis="x", ends=("hip", "hip"), over=0.3, og=0.25, slot="tw_slate", ridge="tw_ridge_slate", rng=rng)
    # the smithy: a boarded hut with a felt roof and a stove pipe, an anvil block and a quench barrel outside
    sx0, sx1, sy0, sy1 = -3.6, 1.6, -14.4, -10.2
    box(g, sx0 - 0.1, sy0 - 0.1, -0.3, sx1 + 0.1, sy1 + 0.1, 0.25, "tw_stone")
    sw = TW.walls(g, sx0, sx1, sy0, sy1, 0.25, 2.7, "tw_board")
    TW.door(sw["+x"], sw["+x"].L * 0.35, dw=1.2, dh=2.1, z0=0.25, fan=False)
    TW.window(sw["+y"], sw["+y"].L * 0.5, 1.2, 1.0, 1.0, panes=(2, 2), rng=rng)
    TW.window(sw["+x"], sw["+x"].L * 0.78, 1.2, 0.8, 1.0, panes=(2, 2), rng=rng)
    TW.roof(g, sx0, sx1, sy0, sy1, 2.7, 32.0, axis="x", ends=("gable", "gable"), over=0.3, og=0.25, slot="wk_felt", ridge="wk_felt", gable_slot="tw_board",
            thick=0.1, gutter=False, rng=rng)
    cyl(g, (MINE_SMOKE[0], MINE_SMOKE[1], 2.6), (MINE_SMOKE[0], MINE_SMOKE[1], MINE_SMOKE[2] - 0.12), 0.11, "wk_iron", n=8)
    TW.opoly(g, [(MINE_SMOKE[0] + dx, MINE_SMOKE[1] + dy, MINE_SMOKE[2]) for dx, dy in ((-0.22, -0.22), (0.22, -0.22), (0.22, 0.22), (-0.22, 0.22))], "wk_iron", UP)
    log(g, (2.6, -11.4, 0.0), (2.6, -11.4, 0.6), 0.3, rng)
    box(g, 2.35, -11.6, 0.6, 2.9, -11.2, 0.82, "wk_iron")
    TW.barrel(g, 2.5, -12.6, h=0.9, r=0.3)
    # spare rails in a stack, tubs waiting, pit props
    for k in range(6):
        box(g, 5.0, -13.6 + k * 0.16, 0.12, 11.0, -13.52 + k * 0.16, 0.24, "wk_iron", bottom=True)
    for x in (5.6, 10.4):
        box(g, x - 0.12, -13.8, 0.0, x + 0.12, -12.4, 0.12, "wk_sticker")
    tub(g, 6.0, -10.6, 0.0, rng=rng)
    tub(g, 7.8, -10.4, 0.0, load="wk_ore", rng=rng)
    WK.log_stack(g, 3.4, 3.4, 2.4, 6, 3, rng, r=0.13, along="y", z0=0.0)
    META["wk_mine"] = {"origin": "the centre of the 2 x 2 footprint on the ground; +X the open side (the ore bin and its chutes)",
                       "smoke": [list(MINE_SMOKE)], "smoke_name": "wk_mine.smoke",
                       "points": {"tub": list(MINE_TUB), "crane": list(MINE_CRANE), "smoke": list(MINE_SMOKE)},
                       "parts": {"wk_mine_tub": {"slides": list(MINE_TRAVEL), "note": "in place at the adit; offset = t x slides"},
                                 "crane": {"at": list(MINE_CRANE), "out_deg": 0, "rest_deg": 210}}}
    return g


@part("wk_mine_tub", origin="as wk_mine (in place, at the adit's mouth): slides by t x (13.5, 0, 0)", slides=list(MINE_TRAVEL))
def mine_tub():
    g = C.Geo()
    tub(g, MINE_TUB[0], MINE_TUB[1], MINE_TUB[2] + 0.07, slot="wk_red", load="wk_ore", rng=np.random.default_rng(95))
    return g


def mine_ore(level):
    """The mine's ore at fill level 0 .. 4: what lies in the bin, and a heap on the ground in its stance."""
    g = C.Geo()
    rng = np.random.default_rng(190 + level)
    x0, y0, x1, y1 = MINE_HEAP
    sleeper_wall(g, (x0 - 0.2, y1 + 0.2), (x1 + 0.1, y1 + 0.2), h=1.0, rng=rng)
    sleeper_wall(g, (x0 - 0.2, y0), (x0 - 0.2, y1 + 0.2), h=1.0, rng=rng)
    spec = {0: None, 1: (0.45, 0.8, 0.35, 30), 2: (0.65, 1.5, 0.75, 60), 3: (0.85, 2.2, 1.2, 100), 4: (1.0, 2.9, 1.65, 140)}[level]
    if spec:
        f, h, hb, lumps = spec
        mound(g, x0, y1 - (y1 - y0) * f, x0 + (x1 - x0) * f, y1, h, "wk_ore", 400 + level, cell=0.7, run=h * 1.25, walls=("-x", "+y"), lumps=lumps,
              lump_r=(0.14, 0.3), tint=ore_tint, tone_a=0.22)
        bx0, by0, bx1, by1 = MINE_BIN
        ay = MINE_ADIT_Y
        # in the bin, either side of the tramway's deck: level with the boards when full
        for ya, yb in ((by0 + 0.12, ay - 1.2), (ay + 1.2, by1 - 0.12)):
            mound(g, bx0 + 0.12, ya, bx1 - 0.12, yb, hb, "wk_ore", 420 + level, cell=0.6, run=0.5, walls=("-x", "+x", "-y", "+y"), z0=2.66, lumps=lumps // 4,
                  lump_r=(0.12, 0.24), tint=ore_tint, tone_a=0.22)
    return g


for _lv in range(5):
    PARTS[f"wk_mine_ore_{_lv}"] = (lambda lv=_lv: mine_ore(lv))
    META[f"wk_mine_ore_{_lv}"] = {"origin": "as wk_mine (in place)", "level": _lv}


@part("wk_mine_shut", origin="as wk_mine (in place): draw it while the mine is dormant")
def mine_shut():
    g = C.Geo()
    rng = np.random.default_rng(96)
    TW.paling(g, (15.75, -15.4), (15.75, 15.4), h=1.5, slot="tw_fence")
    TW.paling(g, (15.75, 15.4), (8.0, 15.4), h=1.5, slot="tw_fence")
    TW.paling(g, (15.75, -15.4), (8.0, -15.4), h=1.5, slot="tw_fence")
    ay = MINE_ADIT_Y
    boards_x(g, -4.2, ay - 1.3, ay + 1.3, MINE_RAIL + 0.1, MINE_RAIL + 2.3, rng, sign=1)
    box(g, -4.14, ay - 1.35, MINE_RAIL + 1.05, -4.06, ay + 1.35, MINE_RAIL + 1.3, "tw_fence")
    for y in (-4.5, 0.5):
        boards_x(g, 15.7, y - 0.7, y + 0.7, 1.9, 3.5, rng, sign=1)
    boards_x(g, 1.6, -13.4, -11.9, 0.3, 2.4, rng, sign=1)                          # the smithy's door
    return g


# ------------------------------------------------------------------ the yard crane

CRANE_TIP = (4.6, 0.0, 5.6)


@part("wk_crane_base", origin="the pillar's axis at the foot of the plinth")
def crane_base():
    g = C.Geo()
    box(g, -0.9, -0.9, -0.3, 0.9, 0.9, 0.3, "tw_stone")
    box(g, -0.7, -0.7, 0.3, 0.7, 0.7, 0.42, "tw_dressing")
    g.lathe([(0.34, 0.42), (0.26, 0.6), (0.2, 0.9), (0.2, 3.3), (0.27, 3.34), (0.27, 3.5), (0.0, 3.56)], "wk_iron", axis="z", n=14, cap0=False, cap1=False)
    return g


@part("wk_crane_jib", origin="the pillar's axis at the foot of the plinth: turns about Z; the jib along +X", tip=list(CRANE_TIP))
def crane_jib():
    """Everything that turns: two timber cheeks round the pillar, the jib and its ties, the winch with its gear and
    handles, the counterweight. Stout timbers, so it reads from far."""
    g = C.Geo()
    rng = np.random.default_rng(81)
    tx, _, tz = CRANE_TIP
    for s in (-1, 1):
        y = s * 0.36
        box(g, -0.2, y - 0.1, 0.5, 0.2, y + 0.1, 3.3, "tw_wood", col=tone(rng, 0.08))                  # cheeks
        box(g, -2.1, y - 0.1, 0.62, 0.75, y + 0.1, 0.9, "tw_wood", col=tone(rng, 0.08))                # the sole, reaching back
        bar(g, (-1.9, y, 0.9), (-0.1, y, 3.1), 0.16, 0.2, "tw_wood")                                    # back braces
        bar(g, (0.0, y * 0.8, 3.36), (tx - 0.2, y * 0.45, tz + 0.02), 0.045, 0.045, "wk_iron")           # the ties
    for z in (0.56, 3.2):
        box(g, -0.3, -0.5, z, 0.3, 0.5, z + 0.22, "tw_wood")
    box(g, -0.36, -0.48, 3.3, 0.36, 0.48, 3.5, "wk_iron")                                               # the head on the pillar
    # the jib: a stout timber from the sole's front up to the tip, iron-shod at both ends, the pulley at its head
    bar(g, (0.55, 0, 0.85), (tx + 0.1, 0, tz + 0.05), 0.4, 0.42, "tw_wood", col=(0.95, 0.95, 0.95))
    box(g, 0.35, -0.24, 0.6, 0.85, 0.24, 1.1, "wk_iron")
    g.lathe([(0.0, -0.09), (0.34, -0.09), (0.34, 0.09), (0.0, 0.09)], "wk_red", axis="y", center=(tx, 0, tz + 0.3), n=14, smooth=False)
    for s in (-1, 1):
        box(g, tx - 0.3, s * 0.2 - 0.04, tz - 0.25, tx + 0.3, s * 0.2 + 0.04, tz + 0.55, "wk_iron")
    # the winch: a drum between the cheeks' sole behind the pillar, a big gear, crank handles on both sides
    cyl(g, (-0.85, -0.3, 1.45), (-0.85, 0.3, 1.45), 0.2, "tw_wood", n=10)
    g.lathe([(0.0, -0.05), (0.5, -0.05), (0.5, 0.05), (0.0, 0.05)], "wk_red", axis="y", center=(-0.85, 0.52, 1.45), n=16, smooth=False)
    cyl(g, (-0.85, -0.85, 1.45), (-0.85, 0.85, 1.45), 0.05, "wk_iron", n=6)
    for s in (-1, 1):
        box(g, -0.92, s * 0.36 - 0.1, 0.9, -0.78, s * 0.36 + 0.1, 1.6, "tw_wood")
        bar(g, (-0.85, s * 0.85, 1.45), (-0.85 - s * 0.25, s * 0.85, 1.8), 0.05, 0.05, "wk_iron")
        bar(g, (-0.85 - s * 0.25, s * 0.85, 1.8), (-0.85 - s * 0.25, s * 1.1, 1.8), 0.05, 0.05, "wk_iron")
    bar(g, (-0.8, 0, 1.62), (tx - 0.2, 0, tz + 0.55), 0.035, 0.035, "wk_iron")                           # the chain up the jib
    # the counterweight: an iron-bound box of stones on the sole's tail
    box(g, -2.25, -0.55, 0.9, -1.35, 0.55, 1.65, "wk_iron")
    for z in (1.05, 1.45):
        box(g, -2.28, -0.58, z, -1.32, 0.58, z + 0.08, "wk_red")
    return g


@part("wk_crane_chain", origin="its top end; one metre hanging down -Z: scale Z to the drop")
def crane_chain():
    g = C.Geo()
    g.cylinder((0, 0, 0), (0, 0, -1.0), 0.04, "wk_iron", n=6)
    return g


@part("wk_crane_hook", origin="its top (the chain's lower end); 0.6 m tall, a load hangs 0.6 m under this point")
def crane_hook():
    g = C.Geo()
    box(g, -0.13, -0.09, -0.34, 0.13, 0.09, -0.02, "wk_red")
    g.lathe([(0.0, -0.1), (0.13, -0.1), (0.13, 0.1), (0.0, 0.1)], "wk_iron", axis="y", center=(0, 0, -0.18), n=10, smooth=False)
    pts = [(0.0, -0.34), (0.0, -0.44), (0.1, -0.52), (0.1, -0.58), (0.0, -0.62), (-0.1, -0.56)]
    for (xa, za), (xb, zb) in zip(pts[:-1], pts[1:]):
        bar(g, (xa, 0, za), (xb, 0, zb), 0.06, 0.06, "wk_iron")
    return g


def sling(g, half, drop, y=0.0):
    """Two chain legs from the hook's point down to a load's ends."""
    for s in (-1, 1):
        bar(g, (0, y, 0), (s * half, y, -drop), 0.035, 0.035, "wk_iron")


def crane_load(kind):
    g = C.Geo()
    rng = np.random.default_rng(500 + len(kind))
    if kind == "logs":
        sling(g, 0.8, 0.75)
        for y in (-0.23, 0.23):
            log(g, (-1.2, y, -1.0), (1.2, y, -1.0), 0.22, rng)
        for x in (-0.8, 0.8):
            g.lathe([(0.52, -0.03), (0.52, 0.03)], "wk_iron", axis="x", center=(x, 0, -1.0), n=10, cap0=False, cap1=False, smooth=False)
    elif kind == "timber":
        sling(g, 0.8, 0.8)
        z = -1.2
        for l in range(6):
            for k in range(3):
                box(g, -1.2 + float(rng.uniform(-0.05, 0.05)), -0.36 + k * 0.24 + 0.01, z, 1.2, -0.36 + (k + 1) * 0.24 - 0.01, z + 0.06, "wk_plank", col=warm(rng, 0.1),
                    bottom=True)
            z += 0.065
        for x in (-0.8, 0.8):
            box(g, x - 0.03, -0.39, -1.22, x + 0.03, 0.39, -0.8, "wk_iron", bottom=True)
    elif kind in ("coal", "ore"):
        # a tipping tub (kibble) on a bail
        for s in (-1, 1):
            bar(g, (0, 0, 0), (0, s * 0.52, -0.7), 0.04, 0.04, "wk_iron")
        g.lathe([(0.34, -1.5), (0.5, -0.7), (0.52, -0.7), (0.36, -1.52)], "wk_iron", axis="z", n=14, cap0=False, cap1=False)
        g.lathe([(0.0, -1.5), (0.34, -1.5)], "wk_iron", axis="z", n=14, cap0=False, cap1=False)
        g.lathe([(0.52, -0.74), (0.52, -0.66)], "wk_red", axis="z", n=14, cap0=False, cap1=False)
        slot = "wk_coal" if kind == "coal" else "wk_ore"
        g.lathe([(0.49, -0.74), (0.3, -0.58), (0.0, -0.5)], slot, axis="z", n=14, cap0=False, cap1=False)
        for k in range(14):
            a, rr = float(rng.uniform(0, 6.28)), float(rng.uniform(0, 0.38))
            m = ore_tint(rng) if kind == "ore" else (1, 1, 1)
            t = float(rng.uniform(0.75, 1.3))
            lump(g, (rr * math.cos(a), rr * math.sin(a), -0.6 + 0.1 * (1 - rr / 0.4)), float(rng.uniform(0.07, 0.12)), slot, (t * m[0], t * m[1], t * m[2]), rng)
    elif kind == "iron":
        sling(g, 0.7, 0.85)
        for l, n in enumerate((4, 3)):
            for k in range(n):
                y = -(n - 1) * 0.085 + k * 0.17
                box(g, -1.1, y - 0.075, -1.1 + l * 0.11, 1.1, y + 0.075, -1.0 + l * 0.11, "gd_iron", col=tone(rng, 0.12), bottom=True)
        for x in (-0.7, 0.7):
            box(g, x - 0.03, -0.36, -1.12, x + 0.03, 0.36, -0.86, "wk_iron", bottom=True)
    return g


for _k in ("logs", "timber", "coal", "ore", "iron"):
    PARTS[f"wk_crane_load_{_k}"] = (lambda k=_k: crane_load(k))
    META[f"wk_crane_load_{_k}"] = {"origin": "the hook's point (its top): draw it 0.6 m under the hook's pivot"}


# ------------------------------------------------------------------ loads and platform piles

@part("veh_load_coal", origin="as veh_wagon_empty (the middle of the vehicle on the rail top); draw at the open wagon's transform")
def load_coal():
    g = C.Geo()
    VH.coal_heap(g, -3.33, 3.33, -1.135, 1.135, 1.95, 0.55, seed=5, nx=32, ny=12)        # the wagons' own coal (vh_coal), as veh_wagon_coal
    return g


@part("veh_load_ore", origin="as veh_wagon_empty (the middle of the vehicle on the rail top); draw at the open wagon's transform")
def load_ore():
    """Iron ore in the open wagon: red-brown lumps, heaped lower than coal (ore is heavy)."""
    g = C.Geo()
    mound(g, -3.3, -1.12, 3.3, 1.12, 0.42, "wk_ore", 61, cell=0.3, run=0.75, z0=1.72, lumps=70, lump_r=(0.08, 0.15), tint=ore_tint, tone_a=0.22)
    return g


PZ = WK.PZ


def goods_bay(g, rng, depth=3.5):
    """A low sleeper-walled bay on the platform's front-left half: a back wall and two ends, open to the track."""
    x0, x1, y0, y1 = 0.45, 4.25, 3.1, 3.1 + depth
    for k in range(3):
        z0, z1 = PZ + k * 0.22, PZ + (k + 1) * 0.22 - 0.015
        box(g, x0, y1 - 0.2, z0, x1, y1, z1, "tw_timber", col=tone(rng, 0.14))
        for x in (x0, x1 - 0.2):
            box(g, x, y0 + 0.5, z0, x + 0.2, y1 - 0.2, z1, "tw_timber", col=tone(rng, 0.14))
    for (x, y) in ((x0 + 0.1, y1 - 0.1), (x1 - 0.1, y1 - 0.1), (x0 + 0.1, y0 + 0.55), (x1 - 0.1, y0 + 0.55)):
        box(g, x - 0.13, y - 0.13, PZ, x + 0.13, y + 0.13, PZ + 0.8, "tw_timber", col=(0.85, 0.85, 0.85))
    return x0 + 0.2, y0 + 0.2, x1 - 0.2, y1 - 0.2


def goods_heap(kind, size):
    g = C.Geo()
    rng = np.random.default_rng(120 + size + (0 if kind == "coal" else 10))
    x0, y0, x1, y1 = goods_bay(g, rng)
    slot = "wk_coal" if kind == "coal" else "wk_ore"
    h, f = {1: (0.5, 0.6), 2: (0.85, 0.85), 3: (1.25, 1.0)}[size]
    mound(g, x0, y1 - (y1 - y0) * f, x1, y1, h, slot, 140 + size, cell=0.35, run=h * 1.15, walls=("-x", "+x", "+y"), z0=PZ, lumps=12 * size,
          lump_r=(0.07, 0.14), tint=ore_tint if kind == "ore" else None)
    return g


for _s in (1, 2, 3):
    for _k in ("coal", "ore"):
        PARTS[f"st_goods_{_k}_{_s}_l"] = (lambda s=_s, k=_k: goods_heap(k, s))
        PARTS[f"st_goods_{_k}_{_s}_r"] = (lambda s=_s, k=_k: WK.mirror(goods_heap(k, s)))
        META[f"st_goods_{_k}_{_s}_l"] = META[f"st_goods_{_k}_{_s}_r"] = {
            "origin": "the platform tile's centre on the formation, +X along the station; authored on the front-left half (_r mirrored)"}


# ------------------------------------------------------------------ export and review

def export_all(only=None):
    for name, fn in PARTS.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        g = fn()
        C.export_asset(g.to_object(name), name, dict(META.get(name, {})))


_cache = {}


def mesh_data(name):
    if name not in _cache:
        fn = PARTS.get(name) or WK.PARTS.get(name) or {"veh_wagon_empty": lambda: VH.open_wagon(False)}[name]
        ob = fn().to_object("_" + name)
        ob.hide_render = True
        ob.hide_viewport = True
        _cache[name] = ob.data
    return _cache[name]


def put(name, x, y, z=0.0, yaw=0.0, pitch=0.0):
    import bpy
    ob = bpy.data.objects.new(name, mesh_data(name))
    ob.location = (x, y, z)
    ob.rotation_euler = (0, pitch, yaw)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def put_crane(wx, wy, at, yaw, drop=2.5, load=None, wyaw=0.0):
    """The crane as the game draws it: base and jib at the works' point, the chain scaled to the drop, hook, load."""
    c, s = math.cos(wyaw), math.sin(wyaw)
    px, py, pz = wx + at[0] * c - at[1] * s, wy + at[0] * s + at[1] * c, at[2]
    put("wk_crane_base", px, py, pz, 0.0)
    a = wyaw + math.radians(yaw)
    put("wk_crane_jib", px, py, pz, a)
    tx, ty, tz = px + CRANE_TIP[0] * math.cos(a), py + CRANE_TIP[0] * math.sin(a), pz + CRANE_TIP[2]
    ch = put("wk_crane_chain", tx, ty, tz, a)
    ch.scale = (1, 1, drop)
    put("wk_crane_hook", tx, ty, tz - drop, a)
    if load:
        put("wk_crane_load_" + load, tx, ty, tz - drop - 0.6, a)


def wagon(kind, load, x, y, yaw=0.0):
    import bpy
    rail = 0.535
    c, s = math.cos(yaw), math.sin(yaw)
    put(kind, x, y, rail, yaw)
    if load:
        put(load, x, y, rail, yaw)
    if "ws" not in _cache:
        ob = VH.wheelset(*VH.WHEELSETS["veh_wheelset_small"]).to_object("_ws")
        ob.hide_render = True
        _cache["ws"] = ob.data
    for ax in VH.WAGON_AXLES:
        w = bpy.data.objects.new("ws", _cache["ws"])
        w.location = (x + ax * c, y + ax * s, rail + VH.WAGON_WHEEL_R)
        w.rotation_euler = (0, 0.4, yaw)
        bpy.context.scene.collection.objects.link(w)


LENS = 36.0 / (2 * math.tan(math.radians(9.0)))


def shoot(out, shots, samples=48):
    for name, tgt, w, yaw in shots:
        C.game_camera(tgt, w, yaw=yaw, lens=LENS)
        C.render_still(os.path.join(out, name + ".jpg"), samples=samples, label="art-age")


def review_pit():
    """The pit at a wood's edge with a siding along its open side and a coal train, a second pit asleep beside it."""
    import review as R
    out = os.path.join(C.OUT, "age")
    C.clear_scene()
    _cache.clear()
    WK._cache.clear()
    h = lambda px, py: 0
    R.ground(-14, -14, 30, 28, h)
    put("wk_pit", 0.0, 0.0)
    put("wk_pit_coal_4", 0.0, 0.0)
    put("wk_pit_wheel", *PIT_WHEEL, pitch=0.5)
    put_crane(0.0, 0.0, PIT_CRANE, 150.0, drop=2.8, load="logs")
    # the sleeping pit, six tiles on
    sx, sy = 6.0 * T, 0.0
    put("wk_pit", sx, sy)
    put("wk_pit_coal_0", sx, sy)
    put("wk_pit_shut", sx, sy)
    put("wk_pit_wheel", sx + PIT_WHEEL[0], sy + PIT_WHEEL[1], PIT_WHEEL[2])
    put_crane(sx, sy, PIT_CRANE, 150.0)
    # the heap's levels in a row, far to the side
    for lv in range(5):
        put(f"wk_pit_coal_{lv}", (-2.0 + lv * 1.0) * T, 5.0 * T)
    WK.forest(-160.0, -120.0, -17.0, 120.0, 5, density=0.3)
    WK.forest(-17.0, 18.0, 30.0, 60.0, 6, density=0.2)
    line = [(1.5, -8.0 + k) for k in range(17)]
    line2 = [(7.5, -8.0 + k) for k in range(17)]
    R.place(R.layout([line, line2], h))
    for i in range(4):
        wagon("veh_wagon_empty", "veh_load_coal" if i < 3 else None, 1.5 * T, -1.6 * T + i * 8.0, math.pi / 2)
    for i, k in enumerate(["st_goods_coal_1_l", "st_goods_coal_2_l", "st_goods_coal_3_l"]):
        put(k, (3.0 + i) * T, -3.0 * T)
    for i, k in enumerate(["logs", "timber", "coal", "ore", "iron"]):
        put("wk_crane_load_" + k, 3.0 * T + i * 3.0, -4.0 * T, 2.0)
    C.review_world(sun_el=38.0, sun_az=140.0)
    shoot(out, [("pit_4", (1.0, 0.0, 3.0), 4.2 * T, -30.0), ("pit_12", (0.5 * T, 0.0, 1.0), 12 * T, -30.0), ("pit_40", (3.0 * T, 0.0, 0.0), 40 * T, -30.0),
                ("pit_back_4", (1.0, 0.0, 3.0), 4.2 * T, 150.0), ("pit_side_4", (1.0, 0.0, 3.0), 4.2 * T, 60.0), ("pit_shut_5", (6.0 * T, 0.0, 2.0), 5 * T, -30.0),
                ("pit_levels", (0.0, 5.0 * T, 1.0), 5.5 * T, -30.0), ("pit_goods", (4.0 * T, -3.4 * T, 1.5), 3.4 * T, -30.0)])


def review_mine():
    import review as R
    out = os.path.join(C.OUT, "age")
    C.clear_scene()
    _cache.clear()
    WK._cache.clear()
    h = lambda px, py: 0
    R.ground(-14, -14, 30, 28, h)
    put("wk_mine", 0.0, 0.0)
    put("wk_mine_ore_4", 0.0, 0.0)
    put("wk_mine_tub", 6.0, 0.0, 0.0)
    put_crane(0.0, 0.0, MINE_CRANE, 210.0, drop=3.2, load="ore")
    sx, sy = 6.0 * T, 0.0
    put("wk_mine", sx, sy)
    put("wk_mine_ore_0", sx, sy)
    put("wk_mine_shut", sx, sy)
    put("wk_mine_tub", sx, sy)
    put_crane(sx, sy, MINE_CRANE, 210.0)
    for lv in range(5):
        put(f"wk_mine_ore_{lv}", (-2.0 + lv * 1.0) * T, 5.0 * T)
    WK.forest(-160.0, -120.0, -17.0, 120.0, 5, density=0.3)
    line = [(1.5, -8.0 + k) for k in range(17)]
    R.place(R.layout([line], h))
    for i in range(4):
        wagon("veh_wagon_empty", "veh_load_ore" if i < 3 else None, 1.5 * T, -1.6 * T + i * 8.0, math.pi / 2)
    for i, k in enumerate(["st_goods_ore_1_l", "st_goods_ore_2_l", "st_goods_ore_3_l"]):
        put(k, (3.0 + i) * T, -3.0 * T)
    C.review_world(sun_el=38.0, sun_az=140.0)
    shoot(out, [("mine_4", (1.0, 0.0, 3.0), 4.2 * T, -30.0), ("mine_12", (0.5 * T, 0.0, 1.0), 12 * T, -30.0), ("mine_40", (3.0 * T, 0.0, 0.0), 40 * T, -30.0),
                ("mine_back_4", (1.0, 0.0, 3.0), 4.2 * T, 150.0), ("mine_side_4", (1.0, 0.0, 3.0), 4.2 * T, 60.0), ("mine_shut_5", (6.0 * T, 0.0, 2.0), 5 * T, -30.0),
                ("mine_levels", (0.0, 5.0 * T, 1.0), 5.5 * T, -30.0), ("mine_goods", (2.5 * T, -2.0 * T, 1.5), 4.0 * T, 60.0)])


def review_crane():
    """The camp and the sawmill with their cranes (at rest, and swung out with a load), the saw and the flywheel."""
    import review as R
    out = os.path.join(C.OUT, "age")
    C.clear_scene()
    _cache.clear()
    WK._cache.clear()
    h = lambda px, py: 0
    R.ground(-10, -10, 24, 20, h)
    put("wk_camp", 0.0, 0.0)
    put("wk_camp_logs_3", 0.0, 0.0)
    put_crane(0.0, 0.0, WK.CAMP_CRANE, 180.0, drop=3.6, load="logs")
    smx, smy = 5.5 * T, 0.0
    put("wk_sawmill", smx, smy)
    put("wk_sawmill_logs_3", smx, smy)
    put("wk_sawmill_timber_3", smx, smy)
    put("wk_sawmill_saw", smx, smy, 0.2)
    put("wk_sawmill_wheel", smx + WK.MILL_WHEEL[0], smy + WK.MILL_WHEEL[1], WK.MILL_WHEEL[2], pitch=0.4)
    put_crane(smx, smy, WK.MILL_CRANE, -90.0, drop=2.6, load="timber")
    WK.forest(-140.0, -100.0, -17.0, 100.0, 5, density=0.3)
    R.place(R.layout([[(1.5, -6.0 + k) for k in range(13)], [(x, -1.5) for x in range(3, 10)]], h))
    wagon("veh_wagon_log", "veh_load_logs", 1.5 * T, 0.0, math.pi / 2)
    C.review_world(sun_el=38.0, sun_az=140.0)
    shoot(out, [("crane_camp_4", (2.0, 0.0, 1.5), 4 * T, -30.0), ("crane_mill_4", (smx, smy, 3.0), 4.5 * T, -30.0), ("crane_both_12", (2.75 * T, 0.0, 1.0), 12 * T, -30.0),
                ("crane_close", (smx + WK.MILL_CRANE[0], smy + WK.MILL_CRANE[1], 3.0), 1.6 * T, -30.0), ("crane_wheel", (smx, smy - 4.0, 2.0), 1.6 * T, -30.0)])


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    rev = next((a[7:] for a in argv if a.startswith("review=")), "")
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    for r in rev.split(","):
        if r and ("review_" + r) in globals():
            globals()["review_" + r]()
