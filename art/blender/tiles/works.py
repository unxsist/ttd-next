"""The first production chain's models (step 2a, the notes of step 2a-assets): the woodcutters' camp and its log pile, the
sawmill with its log deck and timber yard, the log (bolster) wagon and the wagons' loads, goods piles for a platform,
small goods models for the interface's pictures, and the two signal parts that shipped as stand-ins.

Pivots (the contract, the notes of step 2a-assets): the camp at the centre of its 2 x 2 footprint on the ground, +X its open
side (the loading bank); the sawmill at the centre of its 3 x 2 footprint, logs in at -X, timber out at +X, the loading
bank along -Y; fill-level parts in place in their works' frame. Vehicles and loads as the other vehicles (the middle on
the rail top). Platform goods as the station kit's middle parts. Goods models on a round plinth, pivot under its centre.

Built from the town kit's vocabulary (town.py: walls, windows, doors, roofs, chimneys) and its palette, so the works sit
in the same world as the houses.

Usage: bl.sh <label> art/blender/tiles/works.py [export] [review] [gallery] [only=<prefix,...>]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import vehicles as VH  # noqa: E402

T = C.TILE
UP = np.array([0.0, 0.0, 1.0])
box, cyl, bar = TW.box, TW.cyl, TW.bar

C.PALETTE.update({
    "wk_bark": ((0.50, 0.41, 0.31), 0.92, 0.0),          # spruce and oak bark, toned per log by vertex colour
    "wk_logend": ((0.86, 0.72, 0.50), 0.85, 0.0),        # fresh cut ends: what makes a pile read as logs from far
    "wk_plank": ((0.86, 0.74, 0.55), 0.8, 0.0),          # sawn timber, fresh and light
    "wk_sticker": ((0.55, 0.45, 0.33), 0.85, 0.0),       # the sticks between plank layers, a little weathered
    # trodden earth and wood chips (vertex colour darkens it). 2b: (0.70, 0.60, 0.45) turned orange in the game's warm
    # low light beside the green land; a quieter, greyer earth now
    "wk_ground": ((0.62, 0.57, 0.50), 0.97, 0.0),
    "wk_sawdust": ((0.88, 0.76, 0.56), 0.97, 0.0),
    "wk_felt": ((0.42, 0.36, 0.30), 0.9, 0.0),          # boarded roofs on the huts, weathered silver-brown
    # n5-camp: the camp's forest floor (moss, needles, leaf litter: the wood floor's texture in the game)
    "wk_moss": ((0.40, 0.43, 0.25), 0.95, 0.0),
    # n5-camp: the sawmill's hall roof, a clear terracotta of its own (the town's tw_rooftile takes the houses' paints)
    "wk_roof": ((0.64, 0.35, 0.25), 0.85, 0.0),
    "wk_iron": ((0.20, 0.21, 0.22), 0.55, 0.4),
    "wk_steel": ((0.62, 0.63, 0.64), 0.35, 0.8),         # saw blades
    "wk_engine": ((0.18, 0.30, 0.22), 0.5, 0.0),         # the portable engine's green
    "wk_belt": ((0.42, 0.30, 0.20), 0.8, 0.0),           # leather belts
    "wk_water": ((0.15, 0.21, 0.18), 0.1, 0.0),
    "gd_coal": ((0.10, 0.10, 0.105), 0.85, 0.0),
    "wk_lamp_case": ((0.055, 0.055, 0.06), 0.7, 0.0),
    "wk_band": ((1.0, 1.0, 1.0), 1.0, 0.0),
    "vh_rope": ((0.74, 0.66, 0.50), 0.9, 0.0),
    "gd_iron": ((0.52, 0.56, 0.62), 0.5, 0.2),          # 2b: lighter, bluer and less metallic ((0.46, 0.47, 0.49), 0.6 read as coal from far)
    "gd_plinth": ((0.78, 0.75, 0.69), 0.9, 0.0),
    "gd_brick": ((0.66, 0.34, 0.25), 0.9, 0.0),
})
C.REVIEW_TEX.update({"wk_ground": ("tex_road_gravel", 3.0, 0.6), "wk_felt": ("tex_weatherboard", 1.5, 0.8), "wk_moss": ("tex_needles", 3.0, 0.6),
                     "wk_roof": ("tex_rooftile", 2.0)})

META = {}          # id -> extra sidecar fields
PARTS = {}


def part(name, **meta):
    def deco(fn):
        PARTS[name] = fn
        if meta:
            META[name] = meta
        return fn
    return deco


def tone(rng, a=0.08):
    t = float(rng.uniform(1 - a, 1 + a * 0.4))
    return (t, t, t)


def warm(rng, a=0.1):
    t = float(rng.uniform(1 - a, 1.0))
    return (t, t * float(rng.uniform(0.96, 1.0)), t * float(rng.uniform(0.92, 1.0)))


# ------------------------------------------------------------------ logs, planks, piles

def log(g, p0, p1, r, rng, n=9, r1=None, ends=True, dark=1.0):
    """A log from p0 to p1: bark sides (smooth, a little irregular), light cut ends with a darker ring of bark. dark < 1:
    a felled trunk in the wood (n5-camp): darker, damp bark and greyed, weathered ends, never the pale of sawn wood."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    ax = p1 - p0
    ax /= np.linalg.norm(ax)
    t = np.cross(ax, [0, 0, 1]) if abs(ax[2]) < 0.9 else np.cross(ax, [1, 0, 0])
    t /= np.linalg.norm(t)
    u = np.cross(ax, t)
    r1 = r if r1 is None else r1
    a0 = float(rng.uniform(0, 2 * math.pi))
    wob = [float(rng.uniform(0.92, 1.06)) for _ in range(n)]
    bark = warm(rng, 0.22)
    if dark != 1.0:
        bark = (bark[0] * dark, bark[1] * dark * 1.01, bark[2] * dark * 0.97)

    def ring(c, rr):
        return [g.vert(c + rr * wob[k] * (math.cos(a0 + 2 * math.pi * k / n) * t + math.sin(a0 + 2 * math.pi * k / n) * u)) for k in range(n)]
    a, b = ring(p0, r), ring(p1, r1)
    for k in range(n):
        k2 = (k + 1) % n
        g.face([a[k], a[k2], b[k2], b[k]], "wk_bark", col=bark, smooth=True)
    if ends:
        e = warm(rng, 0.12)
        if dark != 1.0:
            e = (e[0] * 0.62, e[1] * 0.61, e[2] * 0.66)
        for ring_ids, c, rr, sgn in ((a, p0, r, -1), (b, p1, r1, 1)):
            # the bark rim, then the light face, a hair proud of the rim
            inner = [g.vert(c + sgn * ax * 0.01 + rr * 0.86 * wob[k] * (math.cos(a0 + 2 * math.pi * k / n) * t + math.sin(a0 + 2 * math.pi * k / n) * u)) for k in range(n)]
            for k in range(n):
                k2 = (k + 1) % n
                q = [ring_ids[k], ring_ids[k2], inner[k2], inner[k]]
                g.face(q if sgn > 0 else q[::-1], "wk_bark", col=(bark[0] * 0.8, bark[1] * 0.8, bark[2] * 0.8))
            g.face(inner if sgn > 0 else inner[::-1], "wk_logend", col=e)


def log_stack(g, x0, y_mid, length, base_n, layers, rng, r=0.28, along="y", z0=0.0, x_dir=1, steps=True, dark=1.0):
    """Logs lying `along` y (or x), stacked as a pyramid: base_n logs on the bottom row starting at x0 and going
    x_dir, each layer one fewer, nesting in the hollows. Returns the top z."""
    top = z0
    for l in range(layers):
        n = base_n - l
        if n <= 0:
            break
        for i in range(n):
            rr = r * float(rng.uniform(0.82, 1.1))
            c = x0 + x_dir * (r + (i + l * 0.5) * 2 * r * 0.98)
            z = z0 + r + l * r * 1.72
            ln = length * float(rng.uniform(0.92, 1.0))
            off = float(rng.uniform(-0.25, 0.25))
            if along == "y":
                p0, p1 = (c, y_mid - ln / 2 + off, z), (c, y_mid + ln / 2 + off, z)
            else:
                p0, p1 = (y_mid - ln / 2 + off, c, z), (y_mid + ln / 2 + off, c, z)
            log(g, p0, p1, rr, rng, r1=rr * float(rng.uniform(0.85, 0.95)), dark=dark)
            top = max(top, z + rr)
    return top


def bearers(g, xs, y0, y1, z=0.0, w=0.22, h=0.2, along="x", slot="wk_sticker", rng=None):
    """Timber bearers (skids) on the ground, lying along x across [y0, y1] at each of xs (or turned)."""
    rng = rng or np.random.default_rng(3)
    for x in xs:
        c = tone(rng, 0.12)
        if along == "x":
            box(g, y0, x - w / 2, z, y1, x + w / 2, z + h, slot, col=c)
        else:
            box(g, x - w / 2, y0, z, x + w / 2, y1, z + h, slot, col=c)


def plank_stack(g, cx, cy, length, width, layers, rng, along="x", z0=0.0, board=0.055, plank_w=0.24, roof=False):
    """Sawn planks in layers with sticks across between them (stickered to dry), on two or three bearers. Planks lie
    along `along`. Returns the top z."""
    nb = 3 if length > 3 else 2
    sx = [(-length / 2 + 0.3) + k * (length - 0.6) / (nb - 1) for k in range(nb)]
    z = z0
    for s in sx:
        p = (cx + s, cy) if along == "x" else (cx, cy + s)
        c = tone(rng, 0.1)
        if along == "x":
            box(g, p[0] - 0.12, cy - width / 2 - 0.05, z, p[0] + 0.12, cy + width / 2 + 0.05, z + 0.22, "wk_sticker", col=c)
        else:
            box(g, cx - width / 2 - 0.05, p[1] - 0.12, z, cx + width / 2 + 0.05, p[1] + 0.12, z + 0.22, "wk_sticker", col=c)
    z += 0.22
    n = max(1, int(width / plank_w))
    pw = width / n
    for l in range(layers):
        for k in range(n):
            off = float(rng.uniform(-0.08, 0.08))
            c = warm(rng, 0.1)
            a = -width / 2 + (k + 0.5) * pw
            if along == "x":
                box(g, cx - length / 2 + off, cy + a - pw / 2 + 0.012, z, cx + length / 2 + off, cy + a + pw / 2 - 0.012, z + board, "wk_plank", col=c)
            else:
                box(g, cx + a - pw / 2 + 0.012, cy - length / 2 + off, z, cx + a + pw / 2 - 0.012, cy + length / 2 + off, z + board, "wk_plank", col=c)
        z += board
        if l < layers - 1 and l % 2 == 1:            # sticks every second layer
            for s in sx:
                if along == "x":
                    box(g, cx + s - 0.025, cy - width / 2, z, cx + s + 0.025, cy + width / 2, z + 0.035, "wk_sticker")
                else:
                    box(g, cx - width / 2, cy + s - 0.025, z, cx + width / 2, cy + s + 0.025, z + 0.035, "wk_sticker")
            z += 0.035
    if roof:                                          # a few loose boards laid on top against the rain
        for k in range(3):
            a = -width / 2 + (k + 0.5) * width / 3
            if along == "x":
                box(g, cx - length / 2 - 0.15, cy + a - width / 6, z, cx + length / 2 + 0.15, cy + a + width / 6 - 0.02, z + 0.04, "wk_sticker", col=(0.8, 0.8, 0.8))
            else:
                box(g, cx + a - width / 6, cy - length / 2 - 0.15, z, cx + a + width / 6 - 0.02, cy + length / 2 + 0.15, z + 0.04, "wk_sticker", col=(0.8, 0.8, 0.8))
        z += 0.04
    return z


def ground_patch(g, x0, y0, x1, y1, seed, slot="wk_ground", z=0.025, cell=1.6, light=None, rough=0.18, base=0.68, var=0.06, hue=0.0, tint=None):
    """An irregular patch of trodden ground over a rectangle (ragged edges so grass shows round it), a vertex tone per
    corner; light(x, y) -> 0..1 lightens towards wood chips. Raised z, skirts to -0.3 so it never floats."""
    rng = np.random.default_rng(seed)
    nx, ny = max(2, int((x1 - x0) / cell)), max(2, int((y1 - y0) / cell))
    xs, ys = np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1)
    ids, cols = {}, {}
    for i in range(nx + 1):
        for j in range(ny + 1):
            x, y = xs[i], ys[j]
            edge = i in (0, nx) or j in (0, ny)
            if edge:          # pull edge points in by a little noise: a ragged outline
                cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
                f = float(rng.uniform(0.0, rough))
                x, y = x + (cx - x) * f * 2 / max(nx, 1) * 3, y + (cy - y) * f * 2 / max(ny, 1) * 3
            else:
                x += float(rng.uniform(-0.3, 0.3)) * cell
                y += float(rng.uniform(-0.3, 0.3)) * cell
            ids[i, j] = g.vert((x, y, z + (0 if edge else float(rng.uniform(0, 0.02)))))
            v = base + float(rng.uniform(-var, var))
            if light:
                v = v + (1.0 - v) * float(np.clip(light(x, y), 0, 1))
            cols[i, j] = (v, v * float(rng.uniform(0.97, 1.0)), v * float(rng.uniform(0.94, 1.0)))
            if hue:           # n5-camp: a forest floor goes greener (moss) and browner (needles, leaf litter) in patches
                hh = float(rng.uniform(-hue, hue))
                cols[i, j] = (cols[i, j][0] * (1 + hh), cols[i, j][1], cols[i, j][2] * (1 + hh * 0.6))
            if tint:
                cols[i, j] = tuple(cols[i, j][k] * tint[k] for k in range(3))
    for i in range(nx):
        for j in range(ny):
            # one tone a cell (corner colours would need per-corner faces; the cell tone carries the patchiness)
            c = tuple(np.mean([cols[i, j], cols[i + 1, j], cols[i + 1, j + 1], cols[i, j + 1]], axis=0))
            g.face([ids[i, j], ids[i + 1, j], ids[i + 1, j + 1], ids[i, j + 1]], slot, col=c)
    # skirt
    ring = [ids[i, 0] for i in range(nx)] + [ids[nx, j] for j in range(ny)] + [ids[i, ny] for i in range(nx, 0, -1)] + [ids[0, j] for j in range(ny, 0, -1)]
    for k in range(len(ring)):
        a, b = ring[k], ring[(k + 1) % len(ring)]
        pa, pb = g.v[a], g.v[b]
        g.face([b, a, g.vert((pa[0], pa[1], -0.3)), g.vert((pb[0], pb[1], -0.3))], slot, col=(0.6, 0.6, 0.6))


def stump(g, x, y, rng, r=None, dark=1.0):
    r = r or float(rng.uniform(0.25, 0.42))
    h = float(rng.uniform(0.3, 0.65))
    tilt = float(rng.uniform(-0.04, 0.04))
    log(g, (x, y, -0.2), (x + tilt, y, h), r * 1.15, rng, n=9, r1=r, dark=dark)
    # a few root flares
    for k in range(3):
        a = float(rng.uniform(0, 2 * math.pi))
        bar(g, (x + math.cos(a) * r * 0.6, y + math.sin(a) * r * 0.6, 0.18), (x + math.cos(a) * r * 1.6, y + math.sin(a) * r * 1.6, -0.05), r * 0.45, r * 0.35,
            "wk_bark", col=tuple(c * dark for c in warm(rng, 0.2)))


def wheel(g, c, r, w, slot, spokes=8, axis="y", hub=None):
    """A cart wheel standing in the x-z plane (axle along y): a rim, spokes, a hub."""
    cx, cy, cz = c
    n = 16
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        p0 = (cx + r * math.cos(a0), cy, cz + r * math.sin(a0))
        p1 = (cx + r * math.cos(a1), cy, cz + r * math.sin(a1))
        bar(g, p0, p1, w, 0.08, slot)
    for k in range(spokes):
        a = 2 * math.pi * k / spokes
        bar(g, (cx, cy, cz), (cx + r * 0.95 * math.cos(a), cy, cz + r * 0.95 * math.sin(a)), 0.05, 0.05, slot)
    cyl(g, (cx, cy - w, cz), (cx, cy + w, cz), r * 0.16, hub or "wk_iron", n=8)


def roof_boards(g, x0, x1, y0, y1, ze, pitch, slot="wk_felt", over=0.3):
    """A plain gable roof along x with a little thickness (for huts and sheds)."""
    return TW.roof(g, x0, x1, y0, y1, ze, pitch, axis="x", ends=("gable", "gable"), over=over, og=over, slot=slot, ridge=slot,
                   gable_slot="tw_board", thick=0.1, gutter=False)


# ------------------------------------------------------------------ the woodcutters' camp

CAMP_PILE = (3.2, 11.4)      # x range of the log pile (along the bank)
CAMP_CRANE = (14.0, 6.0, 1.1)   # 2b: where the yard crane stands on the bank


def log_hut(g, x0, y0, x1, y1, rng, door_side="+x", h=2.3):
    """A hut of round logs laid horizontally, crossing at the corners, a felt roof, a plank door, a small window, a stove
    pipe. Returns the pipe's top."""
    r = 0.14
    n = int(h / (r * 1.85))
    for k in range(n):
        z = r + k * r * 1.85
        # logs along x on even courses lie on the y walls' logs; the overlap at the corners shows the notching
        if k % 2 == 0:
            for y in (y0, y1):
                log(g, (x0 - 0.35, y, z), (x1 + 0.35, y, z), r, rng, n=7)
        else:
            for x in (x0, x1):
                log(g, (x, y0 - 0.35, z), (x, y1 + 0.35, z), r, rng, n=7)
    # infill wall faces behind the logs (no gaps to see through)
    TW.walls(g, x0 + 0.05, x1 - 0.05, y0 + 0.05, y1 - 0.05, 0, h, "tw_board", col=(0.6, 0.6, 0.6))
    ze = n * r * 1.85
    zf = roof_boards(g, x0 - 0.1, x1 + 0.1, y0 - 0.1, y1 + 0.1, ze, 32.0)
    # gable ends: boards
    k = math.tan(math.radians(32.0))
    hw = (y1 - y0) / 2 + 0.1
    for x, s in ((x0 - 0.05, -1), (x1 + 0.05, 1)):
        pts = [(x, y0 - 0.1, ze), (x, y1 + 0.1, ze), (x, (y0 + y1) / 2, ze + k * hw)]
        TW.opoly(g, pts, "tw_board", np.array([s, 0, 0.0]))
    # door and window on the door side
    if door_side == "+x":
        w = TW.Wall(g, (x1 + 0.16, y0), (1, 0), y1 - y0)
    else:
        w = TW.Wall(g, (x0 - 0.16, y1), (-1, 0), y1 - y0)
    w.rect(0.9, 0.0, 1.85, 1.9, 0, 0.05, "tw_door", col=(0.75, 0.62, 0.5))
    w.rect(w.L - 1.6, 0.95, w.L - 0.8, 1.6, 0, 0.04, "tw_trim", col=(0.6, 0.55, 0.5))
    w.rect(w.L - 1.52, 1.02, w.L - 0.88, 1.53, 0, 0.06, "tw_glass")
    # stove pipe through the roof
    px, py = x0 + 1.0, y0 + (y1 - y0) * 0.3
    top = zf(px, py) + 0.9
    cyl(g, (px, py, ze - 0.2), (px, py, top), 0.09, "wk_iron", n=8)
    TW.opoly(g, [(px - 0.2, py - 0.2, top + 0.12), (px + 0.2, py - 0.2, top + 0.12), (px + 0.2, py + 0.2, top + 0.12), (px - 0.2, py + 0.2, top + 0.12)], "wk_iron", UP)
    return [round(px, 3), round(py, 3), round(top + 0.05, 3)]


def portable_engine(g, x, y, yaw, rng):
    """A small portable steam engine on four wheels: boiler, smokebox and chimney, firebox, cylinder on top, flywheel."""
    sub = C.Geo()
    # boiler along +x
    cyl(sub, (-1.2, 0, 1.25), (1.0, 0, 1.25), 0.48, "wk_engine", n=14)
    for xb in (-0.9, -0.2, 0.5):
        cyl(sub, (xb, 0, 1.25), (xb + 0.05, 0, 1.25), 0.5, "vh_brass", n=14)
    cyl(sub, (1.0, 0, 1.25), (1.45, 0, 1.25), 0.5, "wk_iron", n=14)             # smokebox
    cyl(sub, (1.25, 0, 1.6), (1.25, 0, 3.0), 0.13, "wk_iron", n=10, r1=0.16)     # chimney
    cyl(sub, (1.25, 0, 3.0), (1.25, 0, 3.12), 0.2, "vh_copper", n=10)
    box(sub, -2.1, -0.55, 0.6, -1.2, 0.55, 1.75, "wk_engine")                   # firebox
    box(sub, -2.12, -0.3, 0.75, -2.1, 0.3, 1.2, "wk_iron")                       # fire door
    cyl(sub, (-0.6, 0, 1.85), (0.4, 0, 1.85), 0.16, "wk_iron", n=10)             # cylinder on top
    cyl(sub, (-0.2, 0, 1.73), (-0.2, 0, 2.05), 0.1, "vh_brass", n=8)             # safety valve
    # flywheel on the -y side
    wheel(sub, (-0.7, -0.65, 1.55), 0.55, 0.06, "wk_iron", spokes=6)
    # wheels: big rear, small front
    for wx, wr in ((-1.6, 0.7), (0.9, 0.5)):
        for s in (-1, 1):
            wheel(sub, (wx, s * 0.7, wr), wr, 0.07, "tw_wood", spokes=10)
        cyl(sub, (wx, -0.72, wr), (wx, 0.72, wr), 0.05, "wk_iron", n=6)
    bar(sub, (1.4, 0, 0.55), (2.6, 0, 0.35), 0.08, 0.08, "tw_wood")               # the shafts' stub
    c, s = math.cos(yaw), math.sin(yaw)
    g.extend(sub, xf=lambda p: np.array([x + p[0] * c - p[1] * s, y + p[0] * s + p[1] * c, p[2]]))
    # chimney top in world coords
    return [round(x + 1.25 * c, 3), round(y + 1.25 * s, 3), 3.12]


def saw_bench(g, x, y, rng, z0=0.0):
    """A circular saw bench: a table on legs, a blade standing through it, a half-cut log on the table."""
    L, W = 3.0, 1.0
    sub = C.Geo()
    _saw_bench(sub, x, y, rng, L, W)
    g.extend(sub, xf=lambda p: p + np.array([0, 0, z0]))


def _saw_bench(g, x, y, rng, L, W):
    box(g, x - L / 2, y - W / 2, 0.82, x + L / 2, y + W / 2, 0.9, "tw_wood")
    for dx in (-L / 2 + 0.15, L / 2 - 0.15):
        for dy in (-W / 2 + 0.1, W / 2 - 0.1):
            box(g, x + dx - 0.06, y + dy - 0.06, 0, x + dx + 0.06, y + dy + 0.06, 0.82, "tw_wood")
    # the blade, a thin disc
    g.lathe([(0.0, -0.005), (0.42, -0.005), (0.42, 0.005), (0.0, 0.005)], "wk_steel", axis="y", center=(x + 0.2, y, 0.9), n=20, smooth=False)
    log(g, (x - 1.4, y + 0.05, 1.12), (x - 0.25, y + 0.05, 1.12), 0.2, rng)
    # pulley below and the belt to the engine's flywheel (towards +y by 4.2 m)
    cyl(g, (x + 0.2, y - 0.6, 0.45), (x + 0.2, y - 0.5, 0.45), 0.2, "wk_iron", n=10)


# n5-camp (2026-11-24): the camp is where trees are felled, not where wood is sawn. the player took a camp for the mill;
# the portable engine, the saw bench, the sawn boards and the sawdust left the camp and live only at the sawmill. A
# clearing in the wood: a mossy floor (wk_moss, the wood floor's own texture) with dark trodden ways where the men and
# the horse walk, stumps, felled trunks in their bark, brush heaps, the log hut, a bark shelter by a fire, a sawbuck
# with the two-man saw, axes in a block, the timber cart; dark logs waiting by the bank. Nothing pale, no chimney.
CAMP_DARK = 0.64            # the camp's bark: damp and dark beside the sawmill's fresh logs

# where the men walk (game/Source/Waybill/Private/WbWorksLife.cpp BuildCamp: the sawyers' ways home, the horse's drag)
CAMP_WALKS = [
    [(-12.0, -8.8), (-8.5, -8.9), (-4.6, -8.9), (-4.4, -6.2), (-5.5, 2.0), (-4.6, 5.0), (-4.0, 7.2), (-4.35, 9.0)],
    [(-12.0, -4.9), (-7.4, -4.6), (-6.6, 2.0), (-4.8, 5.0), (-4.0, 7.2)],
    [(-4.35, 9.0), (-3.3, 6.0)],                                                # hut door to the fire
    [(0.6, 1.8), (3.0, 0.4)],                                                   # the fire to the pile
    [(-15.6, -13.0), (-2.0, -12.9), (5.0, -12.7), (11.0, -12.9)],               # the horse's drag way
]
CAMP_FIRE = (-1.2, 3.4)
CAMP_SHELTER = (-0.4, 6.9, 10.6)        # x middle, y front (open, towards the fire), y back


def _seg_dist(px, py, a, b):
    ax, ay = a
    bx, by = b
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / max(dx * dx + dy * dy, 1e-9)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def walk_dist(x, y):
    return min(_seg_dist(x, y, w[k], w[k + 1]) for w in CAMP_WALKS for k in range(len(w) - 1))


def trodden_way(g, pts, w, rng, z=0.055, slot="wk_ground", base=0.44):
    """A trodden way along a polyline: a ragged strip of dark earth, a little wider at the bends, tapering at the ends."""
    pts = [np.array(p, float) for p in pts]
    dense = []
    for k in range(len(pts) - 1):
        a, b = pts[k], pts[k + 1]
        n = max(1, int(np.linalg.norm(b - a) / 0.9))
        for i in range(n):
            dense.append(a + (b - a) * i / n)
    dense.append(pts[-1])
    left, right, cols = [], [], []
    m = len(dense)
    for i, p in enumerate(dense):
        d = dense[min(i + 1, m - 1)] - dense[max(i - 1, 0)]
        d /= max(np.linalg.norm(d), 1e-6)
        nrm = np.array([-d[1], d[0]])
        taper = min(1.0, 0.45 + 0.55 * min(i, m - 1 - i) / 2.0)
        hl = w / 2 * taper * float(rng.uniform(0.75, 1.2))
        hr = w / 2 * taper * float(rng.uniform(0.75, 1.2))
        left.append(g.vert((p[0] + nrm[0] * hl, p[1] + nrm[1] * hl, z)))
        right.append(g.vert((p[0] - nrm[0] * hr, p[1] - nrm[1] * hr, z)))
        v = base + float(rng.uniform(-0.05, 0.05))
        cols.append((v, v * 0.9, v * 0.78))            # brown earth, not the grey of the gravel (nor orange clay)
    for i in range(m - 1):
        c = tuple((np.array(cols[i]) + np.array(cols[i + 1])) / 2)
        g.face([right[i], right[i + 1], left[i + 1], left[i]], slot, col=c)


def brush_heap(g, x, y, r, rng):
    """Lopped branches in a loose heap (what is left when a trunk is limbed): grey-brown sticks and dark needle sprays,
    some of them browned."""
    for k in range(16):
        a = float(rng.uniform(0, 2 * math.pi))
        ln = float(rng.uniform(1.2, 2.4)) * r
        z0 = float(rng.uniform(0.05, 0.35)) * r
        cl = lambda v: float(np.clip(v, -15.6, 15.6))          # inside the camp's 2 x 2 tiles
        p0 = (cl(x - math.cos(a) * ln * 0.4), cl(y - math.sin(a) * ln * 0.4), z0)
        p1 = (cl(x + math.cos(a) * ln * 0.6), cl(y + math.sin(a) * ln * 0.6), z0 + float(rng.uniform(-0.1, 0.4)) * r)
        bar(g, p0, p1, 0.07, 0.07, "wk_bark", col=tuple(c * 0.7 for c in warm(rng, 0.25)))
    for k in range(11):
        a = float(rng.uniform(0, 2 * math.pi))
        rr = float(np.sqrt(rng.uniform(0, 1))) * r * 0.9
        cx, cy = float(np.clip(x + math.cos(a) * rr, -15.0, 15.0)), float(np.clip(y + math.sin(a) * rr, -15.0, 15.0))
        h = 0.35 * r * (1.0 - rr / r) + 0.12
        brown = k % 4 == 0
        col = (0.95, 0.72, 0.5) if brown else (float(rng.uniform(0.55, 0.8)),) * 3
        TW.ico(g, (cx, cy, h), float(rng.uniform(0.35, 0.6)) * r * 0.7, "tw_hedge", col=col, squash=0.45, rng=rng, jitter=0.3)


def fire_place(g, x, y, rng):
    """A ring of stones, ash and charred ends, a tripod with the kettle, three logs to sit on."""
    for k in range(10):
        a = 2 * math.pi * k / 10 + float(rng.uniform(-0.1, 0.1))
        TW.ico(g, (x + math.cos(a) * 0.75, y + math.sin(a) * 0.75, 0.08), float(rng.uniform(0.14, 0.2)), "tw_stone", col=tone(rng, 0.2),
               squash=0.7, rng=rng, jitter=0.2)
    g.lathe([(0.66, 0.04), (0.4, 0.1), (0.0, 0.13)], "gd_coal", axis="z", center=(x, y, 0.0), n=12, col=(0.55, 0.55, 0.55), cap0=False)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.4
        log(g, (x + math.cos(a) * 0.55, y + math.sin(a) * 0.55, 0.12), (x + math.cos(a) * 0.08, y + math.sin(a) * 0.08, 0.2), 0.07, rng, n=6, dark=0.35)
    top = (x, y, 1.45)
    for k in range(3):
        a = 2 * math.pi * k / 3 + 0.9
        bar(g, (x + math.cos(a) * 0.95, y + math.sin(a) * 0.95, 0.0), top, 0.05, 0.05, "tw_timber")
    bar(g, (x, y, 1.42), (x, y, 0.85), 0.015, 0.015, "wk_iron")
    g.lathe([(0.0, 0.42), (0.2, 0.45), (0.24, 0.6), (0.21, 0.78), (0.12, 0.84), (0.0, 0.84)], "wk_iron", axis="z", center=(x, y, 0.0), n=12)
    for k, a in enumerate((2.2, 3.5, 4.9)):
        cx, cy = x + math.cos(a) * 1.9, y + math.sin(a) * 1.9
        t = np.array([-math.sin(a), math.cos(a)]) * 0.75
        log(g, (cx - t[0], cy - t[1], 0.2), (cx + t[0], cy + t[1], 0.2), 0.2, rng, dark=CAMP_DARK)


def bark_shelter(g, cx, y0, y1, rng, hw=1.6, h=2.0):
    """An A-frame of poles thatched with bark slabs, open at y0 towards the fire, closed at the back; brush to lie on."""
    n = int((y1 - y0) / 0.42)
    for s in (-1, 1):
        for k in range(n):
            ya = y0 + k * (y1 - y0) / n - 0.04
            yb = ya + (y1 - y0) / n + 0.08
            lo = 0.04 + float(rng.uniform(-0.03, 0.03))
            d = 0.06 * (k % 2)
            col = tuple(c * 0.62 for c in warm(rng, 0.25))
            TW.opoly(g, [(cx + s * (hw + d), ya, lo), (cx + s * (hw + d), yb, lo), (cx + s * 0.02, yb, h + d), (cx + s * 0.02, ya, h + d)], "wk_bark",
                     np.array([s, 0, hw / h]), col=col)
            TW.opoly(g, [(cx + s * (hw + d - 0.05), ya, lo), (cx + s * 0.04, ya, h + d - 0.07), (cx + s * 0.04, yb, h + d - 0.07), (cx + s * (hw + d - 0.05), yb, lo)],
                     "wk_bark", np.array([-s, 0, -hw / h]), col=tuple(c * 0.5 for c in col))
    TW.opoly(g, [(cx - hw, y1, 0.0), (cx + hw, y1, 0.0), (cx, y1, h)], "wk_bark", np.array([0, 1, 0.0]), col=(0.45, 0.42, 0.4))
    TW.opoly(g, [(cx - hw + 0.1, y1 - 0.05, 0.0), (cx, y1 - 0.05, h - 0.1), (cx + hw - 0.1, y1 - 0.05, 0.0)], "wk_bark", np.array([0, -1, 0.0]), col=(0.3, 0.28, 0.27))
    for yy in (y0 - 0.1, y1 + 0.05):                 # crossed poles at both ends, poking out over the ridge
        for s in (-1, 1):
            bar(g, (cx + s * (hw + 0.1), yy, -0.05), (cx - s * 0.35, yy, h + 0.45), 0.08, 0.08, "tw_timber")
    bar(g, (cx, y0 - 0.3, h + 0.05), (cx, y1 + 0.3, h + 0.05), 0.09, 0.09, "tw_timber")
    for k in range(5):                                # spruce brush laid on the floor inside
        TW.ico(g, (cx + float(rng.uniform(-0.7, 0.7)), y0 + 0.6 + k * (y1 - y0 - 1.0) / 4, 0.08), 0.5, "tw_hedge", col=(0.62, 0.62, 0.62),
               squash=0.25, rng=rng, jitter=0.25)


def sawbuck(g, x, y, rng):
    """A sawbuck (two X trestles and a rail) with a short trunk on it, the two-man crosscut saw leaning against it, wedges
    and a maul in the chips at its foot."""
    for dx in (-0.7, 0.7):
        for s in (-1, 1):
            bar(g, (x + dx, y - s * 0.55, 0.0), (x + dx, y + s * 0.45, 1.25), 0.09, 0.09, "tw_wood", col=(0.72, 0.72, 0.72))
    bar(g, (x - 0.9, y, 0.42), (x + 0.9, y, 0.42), 0.08, 0.08, "tw_wood", col=(0.7, 0.7, 0.7))
    log(g, (x - 1.7, y, 1.05), (x + 1.5, y + 0.1, 1.05), 0.27, rng, dark=CAMP_DARK)
    # the crosscut saw: a long blade with its teeth down, two upright handles, leaning on the near trestle
    sx, sy = x + 0.05, y - 0.75
    box(g, sx - 0.9, sy - 0.006, 0.55, sx + 0.9, sy + 0.006, 0.72, "wk_steel")
    box(g, sx - 0.8, sy - 0.006, 0.5, sx + 0.8, sy + 0.006, 0.55, "wk_iron")
    for e in (-1, 1):
        bar(g, (sx + e * 0.98, sy, 0.45), (sx + e * 0.98, sy, 1.0), 0.05, 0.05, "tw_wood")
    for k in range(3):
        box(g, x + 1.2 + k * 0.16, y - 0.6, 0.0, x + 1.28 + k * 0.16, y - 0.5, 0.12, "wk_iron")
    bar(g, (x - 1.4, y - 0.7, 0.05), (x - 0.6, y - 1.1, 0.05), 0.04, 0.04, "tw_wood")
    box(g, x - 1.5, y - 0.75, 0.0, x - 1.3, y - 0.6, 0.14, "wk_iron")


def chopping_block(g, x, y, rng, axe=True):
    log(g, (x, y, 0.0), (x, y, 0.6), 0.32, rng, dark=CAMP_DARK)
    if axe:
        bar(g, (x, y, 0.62), (x + 0.55, y + 0.35, 0.95), 0.04, 0.04, "tw_wood")
        box(g, x - 0.05, y - 0.08, 0.58, x + 0.1, y + 0.08, 0.72, "wk_steel")


@part("wk_camp")
def camp():
    g = C.Geo()
    rng = np.random.default_rng(21)
    smoke = []
    # the floor: moss, needles and leaf litter (the wood floor's texture), patchy; dark trodden ways over it; the ground
    # by the pile and the bank trodden bare
    ground_patch(g, -15.6, -15.6, 15.6, 15.6, 5, slot="wk_moss", cell=1.6, base=0.86, var=0.12, hue=0.12, rough=0.3)
    # trodden bare only at the bank's foot, where the logs are rolled up the skids; moss runs on under the stacks
    ground_patch(g, 10.4, -11.0, 13.0, 10.6, 6, z=0.045, cell=1.2, base=0.48, var=0.07, rough=0.8, tint=(1.0, 0.9, 0.78))
    for k, w in enumerate(CAMP_WALKS):
        trodden_way(g, w, 2.2 if w[0][0] < -15.0 else 1.3, rng)     # the horse's drag way is wider
    ground_patch(g, CAMP_FIRE[0] - 2.4, CAMP_FIRE[1] - 2.3, CAMP_FIRE[0] + 2.4, CAMP_FIRE[1] + 2.2, 9, z=0.05, cell=0.8, base=0.46, var=0.05, rough=0.9, tint=(1.0, 0.9, 0.78))
    # the loading bank along +x: timber faced on the open side, an earth top, sloping back down to the pile
    bx0, bx1, bh = 12.6, 15.5, 1.1
    earth = (0.5, 0.45, 0.39)
    box(g, bx0, -13.0, -0.3, bx1, 13.0, bh, "wk_ground", col=earth)
    for y in np.arange(-13.0, 13.01, 1.3):                                   # posts on the face
        box(g, bx1, y - 0.09, -0.3, bx1 + 0.18, y + 0.09, bh + 0.05, "tw_timber", col=tone(rng))
    for z in np.arange(-0.1, bh, 0.26):                                       # planks behind the posts
        box(g, bx1 - 0.02, -13.0, z, bx1 + 0.06, 13.0, z + 0.24, "tw_board", col=tone(rng, 0.12))
    box(g, bx1 - 0.25, -13.0, bh, bx1 + 0.2, 13.0, bh + 0.08, "tw_timber")     # the kerb on top
    # a grassed-over top (moss) with a trodden line along it where the men walk to the crane
    ground_patch(g, bx0 - 0.05, -13.0, bx1 - 0.25, 13.0, 11, slot="wk_moss", z=bh + 0.015, cell=1.3, base=0.8, var=0.1, hue=0.1, rough=0.0)
    trodden_way(g, [(13.7, -12.6), (13.8, 0.0), (13.7, 12.6)], 1.0, rng, z=bh + 0.03)
    for y, s in ((-13.0, -1), (13.0, 1)):                                    # earth ramps down at the ends
        TW.opoly(g, [(bx0, y, bh), (bx1, y, bh), (bx1, y + s * 3.0, -0.05), (bx0, y + s * 3.0, -0.05)], "wk_ground", np.array([0, s, 1.0]), col=earth)
        for xx in (bx0, bx1):
            TW.opoly(g, [(xx, y, bh), (xx, y + s * 3.0, -0.05), (xx, y, -0.05)], "wk_ground", np.array([1 if xx == bx1 else -1, 0, 0.0]), col=earth)
    # skids from the pile up onto the bank, for rolling logs
    for y in (-8.5, -3.0, 3.0, 8.5):
        bar(g, (CAMP_PILE[1] - 0.3, y, 0.05), (bx0 + 0.6, y, bh + 0.02), 0.2, 0.16, "wk_bark", col=(0.55, 0.55, 0.55))
    # (2b: the derrick left this mesh; the yard crane wk_crane_* stands at CAMP_CRANE, the notes of step 2b-assets section 6)
    # a hand winch on the bank: a timber frame with a drum and handles (for hauling logs up)
    hx, hy = 14.0, 11.0
    for dy in (-0.6, 0.6):
        box(g, hx - 0.08, hy + dy - 0.08, bh, hx + 0.08, hy + dy + 0.08, bh + 1.3, "tw_timber")
    cyl(g, (hx, hy - 0.6, bh + 1.0), (hx, hy + 0.6, bh + 1.0), 0.18, "tw_timber", n=10)
    cyl(g, (hx, hy - 0.75, bh + 1.0), (hx, hy + 0.75, bh + 1.0), 0.04, "wk_iron", n=6)
    # the log hut the men live in, its firewood, a bark shelter by the fire
    smoke.append(log_hut(g, -10.5, 6.5, -4.5, 11.5, rng, door_side="+x"))
    TW.woodpile(g, -7.5, 12.6, 0.0, rng, ln=3.0)
    fire_place(g, CAMP_FIRE[0], CAMP_FIRE[1], rng)
    bark_shelter(g, CAMP_SHELTER[0], CAMP_SHELTER[1], CAMP_SHELTER[2], rng)
    # an open lean-to for the tools: axes, saws and a peavey on the back wall, a grindstone under its eaves
    lx0, lx1, ly0, ly1 = -12.0, -8.0, -3.5, 1.5
    for x in (lx0, lx1):
        for y in (ly0, ly1):
            box(g, x - 0.1, y - 0.1, 0, x + 0.1, y + 0.1, 2.6 if x == lx0 else 2.1, "tw_timber")
    TW.walls(g, lx0, lx0 + 0.08, ly0, ly1, 0, 2.6, "tw_board", skip=("+x",), col=(0.75, 0.75, 0.75))
    TW.lean_to(g, lx0, lx1, ly0, ly1, 2.1, 2.7, "+x", slot="wk_felt", over=0.3, thick=0.08)
    for k, y in enumerate(np.linspace(ly0 + 0.6, ly1 - 0.6, 5)):            # saws and axes on the back wall
        box(g, lx0 + 0.1, y - 0.04, 1.0, lx0 + 0.13, y + 0.04, 2.0, "wk_steel" if k % 2 == 0 else "tw_wood")
    gx, gy = -9.0, -2.4
    g.lathe([(0.0, -0.08), (0.45, -0.08), (0.45, 0.08), (0.0, 0.08)], "tw_stone", axis="y", center=(gx, gy, 0.85), n=16, smooth=False)
    for dy in (-0.3, 0.3):
        bar(g, (gx - 0.4, gy + dy, 0.0), (gx, gy + dy, 0.85), 0.08, 0.08, "tw_wood")
        bar(g, (gx + 0.4, gy + dy, 0.0), (gx, gy + dy, 0.85), 0.08, 0.08, "tw_wood")
    # the sawbuck with the crosscut saw, and blocks with their axes
    sawbuck(g, 0.4, -4.2, rng)
    chopping_block(g, -3.4, 8.0, rng)
    chopping_block(g, -1.9, -7.2, rng)
    TW.barrel(g, -3.6, 10.2, h=0.9, r=0.3)
    # the timber cart: four wheels, a frame, a pole, two logs chained on
    cx, cy = -6.0, -10.5
    for wx in (-1.3, 1.3):
        for s in (-1, 1):
            wheel(g, (cx + wx, cy + s * 0.75, 0.55), 0.55, 0.06, "tw_wood", spokes=10)
    box(g, cx - 1.8, cy - 0.5, 0.75, cx + 1.8, cy + 0.5, 0.88, "tw_wood")
    for wx in (-1.3, 1.3):
        box(g, cx + wx - 0.12, cy - 0.85, 0.88, cx + wx + 0.12, cy + 0.85, 1.05, "tw_timber")
    bar(g, (cx + 1.8, cy, 0.8), (cx + 4.0, cy, 0.25), 0.1, 0.1, "tw_wood")
    for dy in (-0.3, 0.3):
        log(g, (cx - 2.6, cy + dy, 1.32), (cx + 2.4, cy + dy, 1.32), 0.27, rng, dark=CAMP_DARK)
    log(g, (cx - 2.4, cy, 1.78), (cx + 2.2, cy, 1.78), 0.24, rng, dark=CAMP_DARK)
    for wx in (-1.0, 1.0):
        bar(g, (cx + wx, cy - 0.62, 1.05), (cx + wx, cy, 2.04), 0.03, 0.03, "wk_iron")
        bar(g, (cx + wx, cy + 0.62, 1.05), (cx + wx, cy, 2.04), 0.03, 0.03, "wk_iron")
    # felled trunks in their bark with the stubs of their branches (the first is the sawyers' and the axeman's:
    # WbWorksLife.cpp), brush heaps where they were limbed, and stumps where the trees stood
    for (x0, y0, x1, y1, r) in ((-14.5, -6.5, -5.0, -7.5, 0.36), (-13.5, 4.0, -7.5, 3.0, 0.28), (-15.4, 14.3, -10.2, 13.5, 0.32)):
        log(g, (x0, y0, r), (x1, y1, r * 0.8), r, rng, r1=r * 0.7, dark=CAMP_DARK)
        for k in range(3):                                       # branch stubs
            f = 0.3 + 0.2 * k
            px, py = x0 + (x1 - x0) * f, y0 + (y1 - y0) * f
            a = float(rng.uniform(0.6, 2.4)) * (1 if k % 2 else -1)
            bar(g, (px, py, r * 1.2), (px + 0.2, py + math.cos(a) * 0.6, r + 0.5), 0.07, 0.07, "wk_bark", col=(0.7, 0.7, 0.7))
    for (x, y, r) in ((-8.9, 14.4, 1.3), (-14.4, 8.6, 1.5), (-14.3, -9.5, 1.2), (-3.4, 13.6, 1.1), (-14.8, 0.2, 1.0)):
        brush_heap(g, x, y, r, rng)
    keep_out = [(-11.6, -3.4, 6.0, 12.4), (-12.6, -7.6, -4.2, 2.2), (-8.0, -3.9, -11.6, -9.2), (CAMP_SHELTER[0] - 2.1, CAMP_SHELTER[0] + 2.1, 6.2, 11.2),
                (CAMP_FIRE[0] - 2.4, CAMP_FIRE[0] + 2.4, CAMP_FIRE[1] - 2.4, CAMP_FIRE[1] + 2.4), (-1.6, 2.2, -5.6, -3.0), (1.8, 16.0, -16.0, 16.0),
                (-14.8, -4.6, -9.2, -4.4)]                  # the sawyers and the axeman at the first trunk (WbWorksLife.cpp)
    trunks = (((-14.5, -6.5), (-5.0, -7.5)), ((-13.5, 4.0), (-7.5, 3.0)), ((-15.4, 14.3), (-10.2, 13.5)))
    heaps = ((-8.9, 14.4, 1.6), (-14.4, 8.6, 1.8), (-14.3, -9.5, 1.5), (-3.4, 13.6, 1.4), (-14.8, 0.2, 1.3))
    placed = []
    tries = 0
    while len(placed) < 26 and tries < 4000:
        tries += 1
        x, y = float(rng.uniform(-15.2, 1.6)), float(rng.uniform(-11.4, 15.2))
        if any(a < x < b and c < y < d for a, b, c, d in keep_out):
            continue
        if walk_dist(x, y) < 1.2 or any(_seg_dist(x, y, a, b) < 0.9 for a, b in trunks) or any(math.hypot(x - hx_, y - hy_) < hr for hx_, hy_, hr in heaps):
            continue
        if any(math.hypot(x - px, y - py) < 1.6 for px, py in placed):
            continue
        placed.append((x, y))
        stump(g, max(x, -14.9), min(y, 14.9), rng, dark=CAMP_DARK)      # root flares inside the footprint
    META["wk_camp"] = {"origin": "the centre of the 2 x 2 footprint on the ground; +X the open side (the loading bank)", "smoke": smoke,
                       "points": {"crane": list(CAMP_CRANE), "fire": [CAMP_FIRE[0], CAMP_FIRE[1], 0.2]},
                       "parts": {"crane": {"at": list(CAMP_CRANE), "out_deg": 0, "rest_deg": 150}}}
    return g


def camp_logs(level):
    """The camp's log pile at fill level 0 (the bearers) .. 4 (full): two bays of logs along Y beside the bank."""
    g = C.Geo()
    rng = np.random.default_rng(40 + level)
    x0 = CAMP_PILE[0]
    bays = ((-6.0, 9.0), (5.5, 8.0))              # (y middle, log length)
    for ym, ln in bays:
        bearers(g, [ym - ln / 2 + 1.0, ym, ym + ln / 2 - 1.0], x0, CAMP_PILE[1], along="x", rng=rng, slot="wk_bark")
    fill = {0: (), 1: ((0, 5, 1),), 2: ((0, 9, 3), (1, 5, 1)), 3: ((0, 13, 4), (1, 10, 3)), 4: ((0, 14, 6), (1, 14, 5))}[level]
    for bay, base_n, layers in fill:
        ym, ln = bays[bay]
        log_stack(g, x0 + (CAMP_PILE[1] - x0 - base_n * 0.55) * 0.5 if base_n * 0.55 < CAMP_PILE[1] - x0 else x0, ym, ln, base_n, layers, rng, r=0.29, along="y", z0=0.2,
                  dark=CAMP_DARK)
    return g


for _lv in range(5):
    PARTS[f"wk_camp_logs_{_lv}"] = (lambda lv=_lv: camp_logs(lv))
    META[f"wk_camp_logs_{_lv}"] = {"origin": "as wk_camp (in place)", "level": _lv}


# ------------------------------------------------------------------ the sawmill

SMOKE = (13.0, 6.0, 17.0)
SHED = (-10.5, 9.0, -4.0, 8.0)        # x0, x1, y0, y1 (n5-camp: 19.5 x 12 m, was 18 x 10: more hall from far)
FLOOR = 0.9


SHED_H = 5.4          # n5-camp: eaves 5.4 m over the floor (was 4.2): a hall that stands up from the yard


def shed_frame(g, rng):
    x0, x1, y0, y1 = SHED
    # stone footing and the timber floor
    box(g, x0 - 0.2, y0 - 0.2, -0.4, x1 + 0.2, y1 + 0.2, FLOOR - 0.12, "tw_stone")
    box(g, x0 - 0.1, y0 - 0.1, FLOOR - 0.12, x1 + 0.1, y1 + 0.1, FLOOR, "rd_plank")
    ze = FLOOR + SHED_H
    posts_x = np.linspace(x0, x1, 7)
    for x in posts_x:
        for y in (y0, y1):
            box(g, x - 0.14, y - 0.14, FLOOR, x + 0.14, y + 0.14, ze, "tw_timber", col=tone(rng))
            # knee braces to the plate
            for sx in (-1, 1):
                if x0 < x + sx * 0.9 < x1:
                    bar(g, (x, y, ze - 1.1), (x + sx * 0.9, y, ze - 0.1), 0.1, 0.12, "tw_timber")
        # tie beam across
        box(g, x - 0.1, y0, ze - 0.3, x + 0.1, y1, ze, "tw_timber")
    for y in (y0, y1):
        box(g, x0 - 0.15, y - 0.16, ze - 0.3, x1 + 0.15, y + 0.16, ze, "tw_timber")       # wall plates
        # a low boarded skirt along the bank side (waist high), open above, so the saw shows; the far side boarded up
        if y == y0:
            box(g, x0, y - 0.05, FLOOR, x1, y + 0.05, FLOOR + 0.9, "tw_board", col=(0.85, 0.85, 0.85))
    # n5-camp: the far side (+y) and the two ends boarded to the plate, with a row of small windows and the doors the
    # logs come in by (-x, the slip at y 1) and the planks go out by (+x, y -3.6 .. -1.2)
    wb = TW.Wall(g, (x1, y1 + 0.06), (0, 1), x1 - x0)
    wb.rect(0.0, FLOOR, x1 - x0, ze - 0.3, -0.12, 0.0, "tw_board", col=(0.82, 0.82, 0.82))
    for k in range(6):
        s0 = 1.9 + k * 3.1
        wb.rect(s0 - 0.08, FLOOR + 2.55, s0 + 1.28, FLOOR + 3.85, 0.0, 0.05, "tw_trim", col=(0.72, 0.7, 0.66))
        wb.rect(s0, FLOOR + 2.65, s0 + 1.2, FLOOR + 3.75, 0.0, 0.07, "tw_glass")
    for x, nrm, door in ((x0 - 0.06, (-1, 0), (1.0 - 1.4, 1.0 + 1.4)), (x1 + 0.06, (1, 0), (-3.6, -1.2))):
        # the end wall in pieces round its door (s runs along the wall to the right seen from outside)
        if nrm[0] < 0:
            w = TW.Wall(g, (x, y1), nrm, y1 - y0)
            d0, d1 = y1 - door[1], y1 - door[0]
        else:
            w = TW.Wall(g, (x, y0), nrm, y1 - y0)
            d0, d1 = door[0] - y0, door[1] - y0
        w.rect(0.0, FLOOR, d0, ze - 0.3, -0.12, 0.0, "tw_board", col=(0.82, 0.82, 0.82))
        w.rect(d1, FLOOR, y1 - y0, ze - 0.3, -0.12, 0.0, "tw_board", col=(0.82, 0.82, 0.82))
        w.rect(d0, FLOOR + 3.4, d1, ze - 0.3, -0.12, 0.0, "tw_board", col=(0.82, 0.82, 0.82))
        w.rect(d0 - 0.12, FLOOR, d0, FLOOR + 3.5, 0.0, 0.08, "tw_timber")
        w.rect(d1, FLOOR, d1 + 0.12, FLOOR + 3.5, 0.0, 0.08, "tw_timber")
        w.rect(d0 - 0.12, FLOOR + 3.4, d1 + 0.12, FLOOR + 3.55, 0.0, 0.08, "tw_timber")
    # boarded gable ends above the tie beams, with a hoist door at -x for the logs to come in under
    pitch = 30.0
    k = math.tan(math.radians(pitch))
    hw = (y1 - y0) / 2
    for x, s in ((x0, -1), (x1, 1)):
        pts = [(x, y0, ze), (x, y1, ze), (x, (y0 + y1) / 2, ze + k * hw)]
        TW.opoly(g, pts, "tw_board", np.array([s, 0, 0.0]))
    # the roof: red tiles (n5-camp: slate read as a dark smudge from 40 tiles; the town's red reads as a building), with a
    # raised louvre along the ridge (the sawmill's tell-tale)
    zr = TW.roof(g, x0, x1, y0, y1, ze, pitch, axis="x", ends=("gable", "gable"), over=0.6, og=0.5, slot="wk_roof", ridge="tw_ridge",
                 thick=0.14, gutter=True, rng=rng)
    zt = ze + k * hw
    lx0, lx1, lw = x0 + 2.0, x1 - 2.0, 1.1
    box(g, lx0, (y0 + y1) / 2 - lw / 2, zt - 0.1, lx1, (y0 + y1) / 2 + lw / 2, zt + 0.55, "tw_board", col=(0.7, 0.7, 0.7))
    for x in np.arange(lx0 + 0.3, lx1, 0.45):                                  # louvre slats
        for s in (-1, 1):
            box(g, x - 0.04, (y0 + y1) / 2 + s * (lw / 2 + 0.01) - 0.02, zt, x + 0.04, (y0 + y1) / 2 + s * (lw / 2 + 0.01) + 0.02, zt + 0.5, "tw_timber")
    TW.roof(g, lx0, lx1, (y0 + y1) / 2 - lw / 2, (y0 + y1) / 2 + lw / 2, zt + 0.55, pitch, axis="x", over=0.35, og=0.25, slot="wk_roof",
            ridge="tw_ridge", thick=0.1, gutter=False, rng=rng)
    return ze


def saw_frame(g, x, y, rng):
    """A vertical frame saw: two iron columns, a top beam, the sash with its blades in the middle, a flywheel and crank
    below the floor, a log on the carriage half through it."""
    z0 = FLOOR
    for dy in (-1.1, 1.1):
        box(g, x - 0.22, y + dy - 0.18, z0 - 0.5, x + 0.22, y + dy + 0.18, z0 + 3.6, "wk_engine")
        box(g, x - 0.3, y + dy - 0.26, z0 + 3.4, x + 0.3, y + dy + 0.26, z0 + 3.7, "wk_iron")
    box(g, x - 0.25, y - 1.4, z0 + 3.6, x + 0.25, y + 1.4, z0 + 3.95, "wk_engine")         # the top beam
    # (2b: the sash with its blades is wk_sawmill_saw, the flywheel wk_sawmill_wheel outside the shed: sawmill_saw, sawmill_wheel)
    # the carriage rails along x and the carriage with a log, half sawn
    for dy in (-0.5, 0.5):
        box(g, SHED[0] + 0.6, y + dy - 0.04, z0, SHED[1] - 4.0, y + dy + 0.04, z0 + 0.08, "wk_iron")
    box(g, x - 5.2, y - 0.6, z0 + 0.08, x - 0.6, y + 0.6, z0 + 0.32, "tw_timber")
    for xx in (x - 4.8, x - 1.0):
        box(g, xx - 0.12, y - 0.6, z0 + 0.32, xx + 0.12, y + 0.6, z0 + 0.45, "wk_iron")
    log(g, (x - 5.4, y, z0 + 0.8), (x + 0.4, y, z0 + 0.8), 0.36, rng)
    # boards already through, on the other side
    plank_stack(g, x + 2.4, y, 3.0, 1.0, 5, rng, along="x", z0=z0)


def line_shaft(g, y, ze, x0, x1, drops):
    """A line shaft along x under the tie beams with hangers, pulleys and belts down to each machine (x, y, z)."""
    zs = ze - 0.55
    cyl(g, (x0, y, zs), (x1, y, zs), 0.05, "wk_iron", n=8)
    for x in np.arange(x0 + 0.5, x1, 3.0):
        bar(g, (x, y, zs), (x, y, ze - 0.3), 0.06, 0.06, "wk_iron")
    for (mx, my, mz) in drops:
        g.lathe([(0.0, -0.08), (0.32, -0.08), (0.32, 0.08), (0.0, 0.08)], "tw_wood", axis="x", center=(mx, y, zs), n=12)
        bar(g, (mx - 0.04, y, zs + 0.3), (mx - 0.04, my, mz), 0.14, 0.012, "wk_belt")
        bar(g, (mx + 0.04, y, zs - 0.3), (mx + 0.04, my, mz), 0.14, 0.012, "wk_belt")


def boiler_house(g, rng):
    """A brick boiler house with a slate roof, an arched door and windows, and the tall round chimney behind it."""
    x0, x1, y0, y1 = 10.0, 16.0, 0.0, 5.0
    h = 4.2
    box(g, x0 - 0.1, y0 - 0.1, -0.4, x1 + 0.1, y1 + 0.1, 0.25, "tw_stone")
    ws = TW.walls(g, x0, x1, y0, y1, 0.25, h, "tw_brick")
    w = ws["-y"]
    TW.door(w, w.L * 0.35, dw=1.6, dh=2.6, z0=0.25, fan=True)
    TW.window(w, w.L * 0.75, 1.3, 1.0, 1.6, panes=(3, 3), head="arch", rng=rng)
    for k in ("+x", "+y"):
        ww = ws[k]
        for s in (0.3, 0.7):
            TW.window(ww, ww.L * s, 1.3, 0.9, 1.5, panes=(2, 3), head="arch", rng=rng)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), h - 0.35, h - 0.2, "tw_brick_dark")
    TW.roof(g, x0, x1, y0, y1, h, 35.0, axis="x", ends=("hip", "hip"), over=0.35, og=0.3, slot="tw_slate", ridge="tw_ridge_slate", rng=rng)
    # the chimney: a square plinth, a round tapering shaft with oversailing courses near the top, an iron band or two
    cx, cy, top = SMOKE
    # n5-camp: stouter (1.3 m at the foot, was 0.95) with a pale stone cap that catches the light from far; the top
    # stays at 17 m, where the game puts the smoke (WbChainDraw.cpp)
    rb, rt = 1.3, 0.82
    box(g, cx - 1.6, cy - 1.6, -0.4, cx + 1.6, cy + 1.6, 2.6, "tw_brick")
    box(g, cx - 1.72, cy - 1.72, 2.6, cx + 1.72, cy + 1.72, 2.9, "tw_dressing")
    g.lathe([(rb, 2.9), (rt, top - 1.2), (rt, top - 1.0)], "tw_brick", axis="z", center=(cx, cy, 0), n=20, cap0=False, cap1=False)
    g.lathe([(rt, top - 1.0), (rt + 0.2, top - 0.85), (rt + 0.2, top - 0.4), (rt + 0.08, top - 0.25)], "tw_brick_dark", axis="z",
            center=(cx, cy, 0), n=20, cap0=False, cap1=False)
    g.lathe([(rt + 0.08, top - 0.25), (rt + 0.1, top - 0.25), (rt + 0.1, top), (rt - 0.2, top)], "tw_dressing", axis="z", center=(cx, cy, 0), n=20,
            cap0=False, cap1=False)
    g.lathe([(rt - 0.2, top), (rt - 0.2, top - 0.6)], "wk_lamp_case", axis="z", center=(cx, cy, 0), n=20, cap0=False, cap1=False)    # the dark flue inside
    TW.opoly(g, [(cx + (rt - 0.2) * math.cos(a), cy + (rt - 0.2) * math.sin(a), top - 0.6) for a in np.linspace(0, 2 * math.pi, 20, endpoint=False)], "wk_lamp_case", UP)
    for zb in (6.5, 10.5, 13.5):
        r = rb + (rt - rb) * (zb - 2.9) / (top - 1.2 - 2.9)
        g.lathe([(r + 0.03, zb), (r + 0.03, zb + 0.12)], "wk_iron", axis="z", center=(cx, cy, 0), n=20, cap0=False, cap1=False)
    # a coal heap and a barrow by the boiler house door
    box(g, 14.4, 5.3, -0.2, 16.6, 8.2, 0.05, "tw_stone")
    VH.coal_heap(g, 14.5, 16.5, 5.4, 8.1, 0.05, 0.8, seed=9, nx=12, ny=10)


def office(g, x0, y0, x1, y1, rng):
    """A small weatherboarded office with a gable to the cart way, a door, two windows and a stove chimney."""
    h = 2.7
    box(g, x0 - 0.1, y0 - 0.1, -0.3, x1 + 0.1, y1 + 0.1, 0.3, "tw_stone")
    ws = TW.walls(g, x0, x1, y0, y1, 0.3, h, "tw_board")
    w = ws["-y"]
    TW.door(w, w.L * 0.3, dw=0.9, dh=2.0, z0=0.3, fan=False)
    TW.window(w, w.L * 0.72, 1.15, 0.9, 1.1, panes=(2, 2), rng=rng)
    TW.window(ws["+x"], ws["+x"].L * 0.5, 1.15, 0.9, 1.1, panes=(2, 2), rng=rng)
    TW.roof(g, x0, x1, y0, y1, h, 38.0, axis="y", ends=("gable", "gable"), over=0.3, og=0.25, slot="tw_rooftile", ridge="tw_ridge", rng=rng)
    TW.chimney(g, x1 - 0.6, (y0 + y1) / 2 + 0.4, h, h + 2.0, w=0.5, d=0.5, pots=1, rng=rng)


def hand_crane(g, x, y, rng):
    """A timber post crane on the loading bank: a post on a base, a jib reaching out over the track side, a chain."""
    zb = 1.1
    box(g, x - 0.7, y - 0.7, zb, x + 0.7, y + 0.7, zb + 0.25, "tw_timber")
    box(g, x - 0.18, y - 0.18, zb + 0.25, x + 0.18, y + 0.18, zb + 5.2, "tw_timber")
    bar(g, (x, y, zb + 5.0), (x, y - 2.3, zb + 4.8), 0.2, 0.24, "tw_timber")
    bar(g, (x, y, zb + 3.0), (x, y - 1.8, zb + 4.75), 0.14, 0.14, "tw_timber")
    bar(g, (x, y - 2.15, zb + 4.7), (x, y - 2.15, zb + 2.3), 0.04, 0.04, "wk_iron")
    box(g, x - 0.12, y - 2.25, zb + 2.15, x + 0.12, y - 2.05, zb + 2.3, "wk_iron")
    cyl(g, (x - 0.35, y - 0.3, zb + 1.2), (x + 0.35, y - 0.3, zb + 1.2), 0.2, "wk_iron", n=10)            # the winch drum
    for s in (-1, 1):
        bar(g, (x + s * 0.4, y - 0.3, zb + 1.2), (x + s * 0.4, y - 0.65, zb + 1.5), 0.04, 0.04, "wk_iron")


@part("wk_sawmill")
def sawmill():
    g = C.Geo()
    rng = np.random.default_rng(33)
    # the yard: gravel and chips over most of the site, lighter round the shed and the timber yard
    # (n5-camp: paler all over, sawdust and chips: the camp's floor is dark moss, the mill's yard is light)
    light = lambda x, y: 0.4 + (0.3 if (SHED[0] - 2 < x < SHED[1] + 2 and SHED[2] - 3 < y < SHED[3] + 2) else 0.0) + (0.2 if x > 15 else 0.0)
    ground_patch(g, -11.5, -12.4, 23.7, 15.2, 7, light=light, cell=2.0, rough=0.1)
    ground_patch(g, -23.6, -12.4, -11.5, -2.0, 8, light=lambda x, y: 0.3, cell=2.0, rough=0.1)
    # the loading bank along -y: stone faced on the track side, a plank top, ramps at both ends
    by0, by1, bh = -15.7, -12.4, 1.1
    box(g, -20.5, by0, -0.4, 20.5, by1, bh - 0.1, "tw_stone")
    box(g, -20.5, by0 - 0.06, bh - 0.12, 20.5, by1, bh, "tw_dressing")
    box(g, -20.5, by0 + 0.6, bh, 20.5, by1, bh + 0.02, "rd_plank")
    for x, s in ((-20.5, -1), (20.5, 1)):
        TW.opoly(g, [(x, by0, bh), (x, by1, bh), (x + s * 3.0, by1, 0.0), (x + s * 3.0, by0, 0.0)], "tw_stone", np.array([s, 0, 1.0]))
        TW.opoly(g, [(x, by0, bh), (x + s * 3.0, by0, 0.0), (x, by0, 0.0)], "tw_stone", np.array([0, -1, 0.0]))
        TW.opoly(g, [(x, by1, bh), (x + s * 3.0, by1, 0.0), (x, by1, 0.0)], "tw_stone", np.array([0, 1, 0.0]))
    # (2b: the hand crane left this mesh; the yard crane wk_crane_* stands at MILL_CRANE)
    flywheel_frame(g)
    # bollards / a few sacks of sawdust and a barrow on the bank
    for k in range(3):
        g.box((-6.0 + k * 0.7, -13.2, bh + 0.3), (0.55, 0.4, 0.5), "vh_sack", yaw=float(rng.uniform(-0.2, 0.2)), col=tone(rng))
    # the log pond at the intake end: a stone kerb and still water, logs afloat; a slip up into the shed
    px0, px1, py0, py1 = -23.4, -12.0, -1.0, 14.6
    for (a, b, c, d) in ((px0, py0, px1, py0 + 0.5), (px0, py1 - 0.5, px1, py1), (px0, py0, px0 + 0.5, py1), (px1 - 0.5, py0, px1, py1)):
        box(g, a, b, -0.4, c, d, 0.35, "tw_stone")
    box(g, px0 + 0.5, py0 + 0.5, -0.4, px1 - 0.5, py1 - 0.5, 0.1, "wk_water")
    for k in range(7):
        x = float(rng.uniform(px0 + 2.0, px1 - 2.0))
        y = float(rng.uniform(py0 + 1.5, py1 - 1.5))
        a = float(rng.uniform(-0.5, 0.5)) + (math.pi / 2 if k % 3 == 0 else 0)
        ln = float(rng.uniform(4.0, 6.0))
        dx, dy = math.cos(a) * ln / 2, math.sin(a) * ln / 2
        dx, dy = float(np.clip(dx, px0 + 0.9 - x, px1 - 0.9 - x)), float(np.clip(dy, py0 + 0.9 - y, py1 - 0.9 - y))
        log(g, (x - dx, y - dy, 0.12), (x + dx, y + dy, 0.12), 0.3, rng)
    # the slip (jack ladder): an inclined timber trough from the pond into the shed's -x end, with a log on its way
    sy = 1.0
    bar(g, (px1 - 2.5, sy, -0.1), (SHED[0] + 0.5, sy, FLOOR + 0.1), 1.0, 0.2, "tw_timber")
    for s in (-1, 1):
        bar(g, (px1 - 2.5, sy + s * 0.55, 0.15), (SHED[0] + 0.5, sy + s * 0.55, FLOOR + 0.4), 0.1, 0.35, "tw_timber")
    log(g, (px1 - 1.2, sy, 0.55), (SHED[0] - 0.5, sy, FLOOR + 0.6), 0.3, rng)
    # the shed and what is in it
    ze = shed_frame(g, rng)
    saw_frame(g, -1.0, 1.0, rng)
    saw_bench(g, 5.5, 4.2, rng, z0=FLOOR)
    line_shaft(g, 3.4, ze, SHED[0] + 1.0, SHED[1] - 0.5, [(-0.1, 2.65, FLOOR + 0.4), (5.7, 3.6, FLOOR + 0.45)])
    # the boiler house and chimney at the +x end, the steam pipe into the shed
    boiler_house(g, rng)
    cyl(g, (10.0, 2.5, 3.6), (SHED[1] - 0.2, 2.5, 3.6), 0.09, "wk_iron", n=8)
    # the office in front, a sawdust heap and a heap of slabs behind
    office(g, 1.0, -8.6, 5.0, -5.6, rng)
    g.lathe([(2.6, 0.0), (2.0, 0.8), (1.0, 1.5), (0.0, 1.7)], "wk_sawdust", axis="z", center=(4.0, 10.8, 0.0), n=18, cap0=False)
    for k in range(9):
        a = float(rng.uniform(-0.25, 0.25))
        bar(g, (6.9 + k * 0.05, 9.0 + k * 0.32, 0.12 + (k % 3) * 0.12), (9.4 + k * 0.05, 9.0 + k * 0.32 + a, 0.12 + (k % 3) * 0.12), 0.28, 0.08, "wk_bark", col=warm(rng, 0.2))
    # n5-camp: sawn boards stickered to dry behind the shed and on the cart way in front, always there (the stock's
    # timber is the yard at +x): the pale square stacks that say "sawmill" from far, whatever the yard holds
    for i, (x, y) in enumerate(((-8.4, 10.3), (-8.4, 13.4), (-4.0, 10.3), (-4.0, 13.4), (-7.4, -6.9), (-3.9, -6.9))):
        plank_stack(g, x, y, 3.4 if i < 4 else 3.0, 1.9, (18, 26, 22, 14, 20, 15)[i], rng, along="x", roof=(i in (0, 2, 4)))
    # a cart way along the front: a gravel strip (the patch already covers it), and a timber cart waiting
    cx, cy = -6.0, -10.2
    for wx in (-1.3, 1.3):
        for s in (-1, 1):
            wheel(g, (cx + wx, cy + s * 0.75, 0.55), 0.55, 0.06, "tw_wood", spokes=10)
    box(g, cx - 1.8, cy - 0.6, 0.75, cx + 1.8, cy + 0.6, 0.88, "tw_wood")
    plank_stack(g, cx, cy, 3.4, 1.1, 5, rng, along="x", z0=0.66)
    bar(g, (cx + 1.8, cy, 0.8), (cx + 4.0, cy, 0.25), 0.1, 0.1, "tw_wood")
    # a paling fence along the +y edge, with a gate
    TW.paling(g, (-11.0, 15.6), (23.6, 15.6), h=1.1, gaps=((4.0, 7.5),), slot="tw_fence")
    TW.paling(g, (23.6, 15.6), (23.6, -11.8), h=1.1, slot="tw_fence")
    META["wk_sawmill"] = {"origin": "the centre of the 3 x 2 footprint on the ground; logs in at -X, timber out at +X, the loading bank along -Y",
                          "smoke": [list(SMOKE)], "smoke_name": "wk_sawmill.smoke",
                          "points": {"crane": list(MILL_CRANE), "wheel": list(MILL_WHEEL), "saw": [SAW_AT[0], SAW_AT[1], FLOOR + 1.675]},
                          "parts": {"crane": {"at": list(MILL_CRANE), "out_deg": -90, "rest_deg": 60},
                                    "wk_sawmill_wheel": {"turns": "about Y", "at": list(MILL_WHEEL)},
                                    "wk_sawmill_saw": {"slides": [0, 0, 0.3], "note": "in place; up and down by +-0.3"}}}
    return g



SAW_AT = (-1.0, 1.0)             # the saw frame in the shed
MILL_WHEEL = (-0.1, -4.75, 1.9)  # 2b: the saw's flywheel, outside the shed's bank side where the game camera sees it
MILL_CRANE = (14.0, -13.9, 1.1)  # 2b: where the yard crane stands on the bank


def flywheel_frame(g):
    """The flywheel's outer bearing on a timber A-frame beside the shed, its shaft into the shed, a low guard rail."""
    wx, wy, wz = MILL_WHEEL
    yo = wy - 0.42
    for sx in (-1, 1):
        bar(g, (wx + sx * 0.95, yo, 0.0), (wx, yo, wz + 0.05), 0.2, 0.2, "tw_timber")
    box(g, wx - 1.2, yo - 0.2, -0.3, wx + 1.2, yo + 0.2, 0.16, "tw_stone")
    box(g, wx - 0.2, yo - 0.14, wz - 0.16, wx + 0.2, yo + 0.14, wz + 0.2, "wk_iron")
    cyl(g, (wx, yo, wz), (wx, SHED[2] + 0.6, wz), 0.07, "wk_iron", n=8)
    for sx in (-1, 1):                                             # the guard: posts and a rail on the open side
        box(g, wx + sx * 1.75 - 0.06, yo - 0.5, 0.0, wx + sx * 1.75 + 0.06, yo - 0.38, 1.1, "tw_timber")
    bar(g, (wx - 1.75, yo - 0.44, 1.05), (wx + 1.75, yo - 0.44, 1.05), 0.08, 0.08, "tw_timber")


@part("wk_sawmill_saw", origin="as wk_sawmill (in place): slides up and down by +-0.3 m")
def sawmill_saw():
    """The saw's sash: two crossheads and the blades between them, running in the frame's columns."""
    g = C.Geo()
    x, y = SAW_AT
    z0 = FLOOR
    box(g, x - 0.1, y - 0.85, z0 + 0.75, x + 0.1, y + 0.85, z0 + 0.95, "wk_iron", bottom=True)
    box(g, x - 0.1, y - 0.85, z0 + 2.4, x + 0.1, y + 0.85, z0 + 2.6, "wk_iron", bottom=True)
    for s in (-1, 1):
        box(g, x - 0.07, y + s * 0.85 - 0.05, z0 + 0.75, x + 0.07, y + s * 0.85 + 0.05, z0 + 2.6, "wk_iron")
    for k in range(6):
        yy = y - 0.6 + k * 0.24
        box(g, x - 0.07, yy - 0.008, z0 + 0.95, x + 0.07, yy + 0.008, z0 + 2.4, "wk_steel")
    return g


@part("wk_sawmill_wheel", origin="on the axle, the axle along Y: turn about Y", place=list(MILL_WHEEL))
def sawmill_wheel():
    """The flywheel, 2.8 m across: a heavy rim, six curved-looking spokes, a hub; engine green with a bright rim."""
    g = C.Geo()
    r = 1.4
    g.lathe([(r - 0.2, -0.12), (r, -0.12), (r, 0.12), (r - 0.2, 0.12), (r - 0.2, -0.12)], "wk_engine", axis="y", n=28, smooth=False, cap0=False, cap1=False)
    g.lathe([(r + 0.005, -0.09), (r + 0.005, 0.09)], "wk_steel", axis="y", n=28, smooth=False, cap0=False, cap1=False)
    for k in range(6):
        a = 2 * math.pi * k / 6
        bar(g, (0.2 * math.sin(a), 0, 0.2 * math.cos(a)), ((r - 0.15) * math.sin(a), 0, (r - 0.15) * math.cos(a)), 0.12, 0.14, "wk_engine")
    g.lathe([(0.0, -0.2), (0.3, -0.2), (0.3, 0.2), (0.0, 0.2)], "wk_engine", axis="y", n=12, smooth=False)
    box(g, -0.12, -0.14, r - 0.5, 0.12, 0.14, r - 0.2, "vh_brass", bottom=True)      # a brass oiler on one spoke: the turn shows
    return g


LOG_DECK = (-23.0, -11.0, -12.0, -3.2)       # x0, x1, y0, y1 of the intake log deck


def sawmill_logs(level):
    """The intake log deck at fill level 0 (skids) .. 4 (full): logs along Y between the bank and the pond."""
    g = C.Geo()
    rng = np.random.default_rng(60 + level)
    x0, x1, y0, y1 = LOG_DECK
    ym, ln = (y0 + y1) / 2, (y1 - y0) - 0.8
    bearers(g, [y0 + 1.2, ym, y1 - 1.2], x0, x1, along="x", rng=rng)
    fill = {0: (), 1: (6, 1), 2: (12, 2), 3: (18, 4), 4: (20, 6)}[level]
    if fill:
        base_n, layers = fill
        span = base_n * 0.56
        start = x1 - span if span < x1 - x0 else x0
        log_stack(g, start, ym, ln, base_n, layers, rng, r=0.29, along="y", z0=0.2)
    return g


YARD = [(x, y) for y in (-10.0, -7.2, -4.4, -1.6, 9.6, 12.4) for x in (12.8, 16.6, 20.6)] + [(x, y) for y in (1.4, 4.2, 7.0) for x in (18.4, 21.9)]


def sawmill_timber(level):
    """The timber yard at fill level 0 (bearers) .. 4 (full): stacks of stickered planks, filled from the bank end."""
    g = C.Geo()
    rng = np.random.default_rng(80 + level)
    n_full = {0: 0, 1: 4, 2: 9, 3: 15, 4: len(YARD)}[level]
    for i, (x, y) in enumerate(YARD):
        if i < n_full:
            layers = {1: (6, 12), 2: (8, 16), 3: (12, 24), 4: (20, 34)}[level]
            layers = int(rng.integers(*layers))
            plank_stack(g, x, y, 3.2, 1.8, layers, rng, along="x", roof=(i % 3 == 0))
        else:
            for s in (-1.2, 0.0, 1.2):
                box(g, x + s - 0.12, y - 0.95, 0.0, x + s + 0.12, y + 0.95, 0.22, "wk_sticker", col=tone(rng, 0.12))
    return g


for _lv in range(5):
    PARTS[f"wk_sawmill_logs_{_lv}"] = (lambda lv=_lv: sawmill_logs(lv))
    META[f"wk_sawmill_logs_{_lv}"] = {"origin": "as wk_sawmill (in place)", "level": _lv}
    PARTS[f"wk_sawmill_timber_{_lv}"] = (lambda lv=_lv: sawmill_timber(lv))
    META[f"wk_sawmill_timber_{_lv}"] = {"origin": "as wk_sawmill (in place)", "level": _lv}


# ------------------------------------------------------------------ the log wagon and loads

BOLSTERS = (-2.6, 0.0, 2.6)


@part("veh_wagon_log", axles_x=VH.WAGON_AXLES, wheel_radius=VH.WAGON_WHEEL_R, wheelset="veh_wheelset_small",
      origin="the middle of the vehicle on the rail top (0.535 m above the formation); +X front", length_over_buffers_m=8.0)
def log_wagon():
    """A bolster wagon: the open wagon's underframe and buffers, a low planked deck, three bolsters with iron stanchions."""
    g = C.Geo()
    P = "wagon_paint"
    for y in (-1.0, 1.0):
        g.box((0, y, 0.72), (6.9, 0.12, 0.3), P)
    for x in (-1.0, 0.0, 1.0):
        g.box((x, 0, 0.72), (0.1, 1.9, 0.22), P)
    VH.buffers(g, 3.45, 1, beam_slot=P, beam=(0.15, 2.45, 0.36))
    VH.buffers(g, -3.45, -1, beam_slot=P, beam=(0.15, 2.45, 0.36))
    VH.axle_guards(g, VH.WAGON_AXLES, z_top=0.6, half=0.95, wheel_r=VH.WAGON_WHEEL_R)
    g.box((0.4, -1.12, 0.62), (2.2, 0.03, 0.06), "vh_iron")
    for x in VH.WAGON_AXLES:
        for y in (-0.8, 0.8):
            g.box((x + (0.5 if x < 0 else -0.5), y, VH.WAGON_WHEEL_R), (0.08, 0.1, 0.3), "vh_wood")
    rng = np.random.default_rng(12)
    for k in range(9):                                            # the deck, planks across
        t = float(rng.uniform(0.9, 1.06))
        g.box((-3.0 + k * 0.75, 0, 0.92), (0.72, 2.3, 0.07), "vh_wood", col=(t, t, t))
    for y in (-1.17, 1.17):                                       # sole bars painted, with the wagon's number plate
        g.box((0, y, 0.85), (6.85, 0.06, 0.2), P)
        g.box((0.6 if y > 0 else -0.6, y * 1.02, 0.85), (0.35, 0.02, 0.14), "vh_cream")
    for x in BOLSTERS:
        g.box((x, 0, 1.08), (0.3, 2.42, 0.24), "vh_wood")
        g.box((x, 0, 1.21), (0.32, 2.44, 0.03), "vh_iron")
        for s in (-1, 1):
            g.box((x, s * 1.17, 1.65), (0.09, 0.09, 1.1), "vh_iron")     # stanchions
            g.box((x, s * 1.17, 1.15), (0.14, 0.14, 0.12), "vh_iron")
    VH.check_size(g, "veh_wagon_log")
    return g


@part("veh_load_logs", origin="as veh_wagon_log (the middle of the vehicle on the rail top); draw at the wagon's transform")
def load_logs():
    """Long logs on the bolsters, three layers, chained on with two chains."""
    g = C.Geo()
    rng = np.random.default_rng(14)
    r = 0.26
    z0 = 1.225
    rows = ((4, 0.0), (3, 0.5), (2, 1.0))
    top = z0
    for l, (n, off) in enumerate(rows):
        for i in range(n):
            y = -(n - 1) * r * 1.02 + i * 2 * r * 1.02
            z = z0 + r + l * r * 1.72
            rr = r * float(rng.uniform(0.9, 1.06))
            x0 = -3.55 + float(rng.uniform(-0.15, 0.15))
            x1 = 3.55 + float(rng.uniform(-0.15, 0.15))
            log(g, (x0, y, z), (x1, y, z), rr, rng, r1=rr * 0.86)
            top = max(top, z + rr)
    # chains round the bundle: from the stanchion foot, hugging the outer logs, over the top
    zc, yc = z0 + r, 0.0
    hull = [(-1.12, z0 + 0.3), (-1.08, zc + 0.15), (-0.95, zc + 0.55), (-0.7, zc + 0.95), (-0.3, top + 0.02), (0.3, top + 0.02), (0.7, zc + 0.95),
            (0.95, zc + 0.55), (1.08, zc + 0.15), (1.12, z0 + 0.3)]
    for x in (-1.3, 1.3):
        for (ya, za), (yb, zb) in zip(hull[:-1], hull[1:]):
            bar(g, (x, ya, za), (x, yb, zb), 0.035, 0.035, "vh_iron")
    return g


@part("veh_load_timber", origin="as veh_wagon_empty (the middle of the vehicle on the rail top); draw at the open wagon's transform")
def load_timber():
    """Sawn planks in the open wagon: the same stacking as veh_wagon_timber, without the wagon."""
    g = C.Geo()
    VH.wagon_timber(g, 0.97, np.random.default_rng(11))
    return g


# ------------------------------------------------------------------ goods on a platform

def mirror(g):
    """The _r part: y negated, faces reversed so they still face out."""
    m = C.Geo()
    m.v = [(x, -y, z) for x, y, z in g.v]
    m.f = [(tuple(reversed(idx)), s, list(reversed(uv)), c, sm) for idx, s, uv, c, sm in g.f]
    return m


PZ = 0.95          # the platform top


def goods_logs(size):
    g = C.Geo()
    rng = np.random.default_rng(100 + size)
    bearers(g, [1.0, 3.7], 2.8, 6.7, z=PZ, along="y", rng=rng)
    base_n, layers = {1: (3, 1), 2: (5, 2), 3: (6, 3)}[size]
    log_stack(g, 2.75 + (6.75 - 2.75 - base_n * 0.6) / 2, 2.35, 3.8, base_n, layers, rng, r=0.3, along="x", z0=PZ + 0.2)
    return g


def goods_timber(size):
    g = C.Geo()
    rng = np.random.default_rng(110 + size)
    if size == 1:
        plank_stack(g, 2.35, 4.6, 3.6, 1.5, 7, rng, along="x", z0=PZ)
    elif size == 2:
        plank_stack(g, 2.35, 4.6, 3.6, 1.5, 15, rng, along="x", z0=PZ, roof=True)
    else:
        plank_stack(g, 2.35, 3.6, 3.6, 1.4, 16, rng, along="x", z0=PZ, roof=True)
        plank_stack(g, 2.35, 5.75, 3.6, 1.4, 11, rng, along="x", z0=PZ)
    return g


for _s in (1, 2, 3):
    for _k, _fn in (("logs", goods_logs), ("timber", goods_timber)):
        PARTS[f"st_goods_{_k}_{_s}_l"] = (lambda s=_s, fn=_fn: fn(s))
        PARTS[f"st_goods_{_k}_{_s}_r"] = (lambda s=_s, fn=_fn: mirror(fn(s)))
        META[f"st_goods_{_k}_{_s}_l"] = META[f"st_goods_{_k}_{_s}_r"] = {
            "origin": "the platform tile's centre on the formation, +X along the station; authored on the front-left half (_r mirrored)"}


# ------------------------------------------------------------------ goods models for the pictures

def plinth(g):
    g.lathe([(0.0, 0.0), (0.8, 0.0), (0.8, 0.09), (0.76, 0.12), (0.0, 0.12)], "gd_plinth", axis="z", n=40, cap0=False, cap1=False, smooth=False)


GD_ORIGIN = "the centre of the round plinth, underneath; the goods on it inside x and y -0.8 .. 0.8"


@part("gd_logs", origin=GD_ORIGIN)
def gd_logs():
    g = C.Geo()
    plinth(g)
    rng = np.random.default_rng(201)
    r = 0.2
    for l, n in enumerate((3, 2, 1)):
        for i in range(n):
            x = -(n - 1) * r * 1.02 + i * 2 * r * 1.02
            z = 0.12 + r + l * r * 1.72
            log(g, (x, -0.55 + float(rng.uniform(-0.04, 0.04)), z), (x, 0.55, z), r * float(rng.uniform(0.94, 1.04)), rng, n=14)
    return g


@part("gd_timber", origin=GD_ORIGIN)
def gd_timber():
    g = C.Geo()
    plinth(g)
    rng = np.random.default_rng(202)
    z = 0.12
    for l in range(6):
        for k in range(4):
            x = -0.45 + k * 0.3
            c = warm(rng, 0.08)
            box(g, x - 0.135, -0.52 + float(rng.uniform(-0.03, 0.03)), z, x + 0.135, 0.52, z + 0.08, "wk_plank", col=c)
        z += 0.08
        if l % 2 == 1 and l < 5:
            for y in (-0.38, 0.38):
                box(g, -0.58, y - 0.03, z, 0.58, y + 0.03, z + 0.04, "wk_sticker")
            z += 0.04
    return g


@part("gd_coal", origin=GD_ORIGIN)
def gd_coal():
    g = C.Geo()
    plinth(g)
    rng = np.random.default_rng(203)
    heap = C.Geo()
    TW.ico(heap, (0, 0, 0.12), 0.6, "gd_coal", squash=0.7, rng=rng, jitter=0.12, sub=1)
    g.extend(heap, xf=lambda p: np.array([p[0], p[1], max(p[2], 0.115)]))
    for k in range(60):                      # lumps all over the heap, each its own tone: coal reads as lumps, not a dome
        a = float(rng.uniform(0, 2 * math.pi))
        rr = float(np.sqrt(rng.uniform(0, 1))) * 0.62
        x, y = rr * math.cos(a), rr * math.sin(a)
        z = 0.12 + 0.42 * math.sqrt(max(0.0, 1 - (rr / 0.62) ** 2))
        TW.ico(g, (x, y, z), float(rng.uniform(0.05, 0.1)), "gd_coal", col=tone(rng, 0.35), squash=0.8, rng=rng, jitter=0.25)
    return g


# (2b: gd_iron is remade in iron.py)


@part("gd_bricks", origin=GD_ORIGIN)
def gd_bricks():
    """A neat stack of bricks on a low pallet: courses laid in alternate directions, each brick its own tone."""
    g = C.Geo()
    plinth(g)
    rng = np.random.default_rng(205)
    z = 0.12
    for y in (-0.38, 0.0, 0.38):                                  # the pallet
        box(g, -0.5, y - 0.05, z, 0.5, y + 0.05, z + 0.06, "wk_sticker")
    z += 0.06
    box(g, -0.52, -0.5, z, 0.52, 0.5, z + 0.03, "wk_sticker", col=(0.85, 0.85, 0.85))
    z += 0.03
    L, W, H, gap = 0.32, 0.155, 0.1, 0.012
    for course in range(6):
        along_x = course % 2 == 0
        nl, nw = 3, 6                                             # 3 bricks long by 6 wide: a square course
        for i in range(nl):
            for j in range(nw):
                a0 = -0.48 + i * L
                b0 = -0.465 + j * W
                c = warm(rng, 0.16)
                if along_x:
                    box(g, a0 + gap / 2, b0 + gap / 2, z, a0 + L - gap / 2, b0 + W - gap / 2, z + H - gap, "gd_brick", col=c)
                else:
                    box(g, b0 + gap / 2, a0 + gap / 2, z, b0 + W - gap / 2, a0 + L - gap / 2, z + H - gap, "gd_brick", col=c)
        z += H
    return g


# ------------------------------------------------------------------ the signal parts

@part("sg_band", origin="centred on the track's centre line; the game scales it along X to the piece's length and lifts it to the rail top",
      fade="vertex colour: RGB and alpha both carry the fade (1 over the middle 1.5 m, 0 at the edges at +-1.35 m)")
def sg_band():
    """A flat ribbon across the ballast, in strips across so the vertex colour fades to 0 at both edges."""
    g = C.Geo()
    ys = [-1.35, -1.1, -0.9, -0.75, 0.75, 0.9, 1.1, 1.35]
    fade = lambda y: float(np.clip((1.35 - abs(y)) / 0.6, 0, 1)) ** 1.5
    xs = [-0.5, 0.5]
    for i in range(len(ys) - 1):
        ya, yb = ys[i], ys[i + 1]
        fa, fb = fade(ya), fade(yb)
        idx = [g.vert((xs[0], ya, 0.0)), g.vert((xs[1], ya, 0.0)), g.vert((xs[1], yb, 0.0)), g.vert((xs[0], yb, 0.0))]
        g.f.append((tuple(idx), "wk_band", [(xs[0], ya), (xs[1], ya), (xs[1], yb), (xs[0], yb)], ("fade", fa, fa, fb, fb), False))
    return g


@part("sg_lamp_back", origin="the signal post's frame (as the lamp glows): the disc behind the lamp at (-0.17, -2.15, 5.6), its face to -X")
def sg_lamp_back():
    g = C.Geo()
    c = (-0.17, -2.15, 5.6)
    # the case: a disc with a rolled rim towards the lamp, and a small hood over its top
    g.lathe([(0.0, 0.035), (0.19, 0.035), (0.21, 0.02), (0.215, -0.01), (0.2, -0.035), (0.0, -0.035)], "wk_lamp_case", axis="x", center=c, n=20, cap0=False, cap1=False)
    for k in range(7):
        a0, a1 = math.pi * (0.15 + 0.7 * k / 7), math.pi * (0.15 + 0.7 * (k + 1) / 7)
        p = lambda a, x: (c[0] + x, c[1] + 0.2 * math.cos(a), c[2] + 0.2 * math.sin(a))
        TW.opoly(g, [p(a0, -0.035), p(a1, -0.035), p(a1, -0.13), p(a0, -0.13)], "wk_lamp_case", np.array([0, math.cos((a0 + a1) / 2), math.sin((a0 + a1) / 2)]))
        TW.opoly(g, [p(a0, -0.035), p(a0, -0.13), p(a1, -0.13), p(a1, -0.035)], "wk_lamp_case", -np.array([0, math.cos((a0 + a1) / 2), math.sin((a0 + a1) / 2)]))
    return g


# ------------------------------------------------------------------ export and review

def to_object(name, g):
    """Geo.to_object, plus the per-corner fade of sg_band (RGB and alpha) when a face carries one."""
    fades = []
    for k, (idx, s, uv, col, sm) in enumerate(g.f):
        if isinstance(col, tuple) and len(col) == 5 and col[0] == "fade":
            fades.append((k, col[1:]))
            g.f[k] = (idx, s, uv, (1, 1, 1), sm)
    ob = g.to_object(name)
    if fades:
        col = ob.data.color_attributes["Col"]
        starts = [p.loop_start for p in ob.data.polygons]
        for k, fs in fades:
            for j, f in enumerate(fs):
                col.data[starts[k] + j].color = (f, f, f, f)
    return ob


def export_all(only=None):
    for name, fn in PARTS.items():
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        g = fn()
        meta = dict(META.get(name, {}))
        C.export_asset(to_object(name, g), name, meta)


_cache = {}


def mesh_data(name):
    if name not in _cache:
        fn = PARTS.get(name) or {"veh_wagon_empty": lambda: VH.open_wagon(False)}[name]
        ob = to_object("_" + name, fn())
        ob.hide_render = True
        ob.hide_viewport = True
        _cache[name] = ob.data
    return _cache[name]


def put(name, x, y, z=0.0, yaw=0.0):
    import bpy
    ob = bpy.data.objects.new(name, mesh_data(name))
    ob.location = (x, y, z)
    ob.rotation_euler = (0, 0, yaw)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def wagon(kind, load, x, y, yaw=0.0):
    """A wagon body with its wheelsets (as the game draws it), plus a load at the same transform."""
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


def forest(x0, y0, x1, y1, seed, density=0.06):
    """Trees from the tree kit (linked copies of a few lod1 meshes) over a rectangle, for the review scene."""
    import bpy
    import trees as TR
    rng = np.random.default_rng(seed)
    if "trees" not in _cache:
        meshes = []
        for i, (kind, size) in enumerate((("oak", "l"), ("spruce", "l"), ("birch", "l"), ("lime", "s"), ("spruce", "s"))):
            gg, H = TR.build(kind, size, 1, 300 + i)
            ob = gg.to_object("_tree%d" % i)
            ob.hide_render = True
            meshes.append(ob.data)
        _cache["trees"] = meshes
    n = int((x1 - x0) * (y1 - y0) * density / 16)
    for k in range(n):
        x, y = float(rng.uniform(x0, x1)), float(rng.uniform(y0, y1))
        ob = bpy.data.objects.new("tree", _cache["trees"][int(rng.integers(0, 5))])
        ob.location = (x, y, 0)
        ob.rotation_euler = (0, 0, float(rng.uniform(0, 6.28)))
        sc = float(rng.uniform(0.85, 1.2))
        ob.scale = (sc, sc, sc)
        bpy.context.scene.collection.objects.link(ob)


def review(quick=False):
    """A scene: a camp at a wood's edge with a siding, a sawmill with a station beside its bank, a log train; the game
    camera at 4, 12 and 40 tiles across."""
    import review as R
    out = os.path.join(C.OUT, "works")
    C.clear_scene()
    _cache.clear()
    h = lambda px, py: 0
    R.ground(-18, -14, 40, 32, h)
    # the camp at the corner (0, 0) tiles; the wood behind it (-X); the track along column 1.5 (x = 24 m) running along Y
    put("wk_camp", 0.0, 0.0)
    put("wk_camp_logs_4", 0.0, 0.0)
    forest(-110.0, -90.0, -15.0, 90.0, 5, density=0.35)
    forest(-15.0, 17.0, 6.0, 90.0, 6, density=0.25)
    forest(-15.0, -90.0, 6.0, -17.0, 7, density=0.25)
    forest(60.0, 70.0, 220.0, 140.0, 8, density=0.2)
    line = [(1.5, -6.0 + k) for k in range(15)]
    # the sawmill at tile corner (8, 2) + half: centre (8*16+... ) make it 3 x 2 tiles: x from 7 to 10 tiles, y from 1 to 3
    smx, smy = 8.5 * T, 2.0 * T
    put("wk_sawmill", smx, smy)
    put("wk_sawmill_logs_3", smx, smy)
    put("wk_sawmill_timber_4", smx, smy)
    # a track along the sawmill's -Y side (row 0, y = 8 m), joined to the camp's line by a curve
    line2 = [(x, 0.5) for x in range(3, 13)]
    R.place(R.layout([line, line2], h))
    # a log train on the camp siding, and a timber wagon by the sawmill
    for i in range(4):
        wagon("veh_wagon_log", "veh_load_logs" if i < 3 else None, 1.5 * T, -2.0 * T + i * 8.0, math.pi / 2)
    wagon("veh_wagon_empty", "veh_load_timber", smx + 12.0, 0.5 * T, 0.0)
    wagon("veh_wagon_empty", "veh_load_timber", smx + 4.0, 0.5 * T, 0.0)
    wagon("veh_wagon_log", "veh_load_logs", smx - 14.0, 0.5 * T, 0.0)
    # a goods gallery off to the side: the platform piles and the goods models
    for i, k in enumerate(["st_goods_logs_1_l", "st_goods_logs_2_l", "st_goods_logs_3_l", "st_goods_timber_1_l", "st_goods_timber_2_l", "st_goods_timber_3_l"]):
        put(k, (6.5 + i) * T, 9.5 * T)
    for i, k in enumerate([n for n in ("gd_logs", "gd_timber", "gd_coal") if n in PARTS]):
        put(k, 6.4 * T + i * 2.6, 11.5 * T)
    C.review_world(sun_el=38.0, sun_az=140.0)
    lens = 36.0 / (2 * math.tan(math.radians(9.0)))
    shots = [("camp_4", (2.0, 0.0, 1.5), 4 * T, -30.0), ("sawmill_4", (smx, smy, 3.0), 4.5 * T, -30.0),
             ("camp_12", (8.0, 0.0, 1.0), 12 * T, -30.0), ("sawmill_12", (smx, smy, 1.0), 12 * T, -30.0),
             ("both_40", (4.5 * T, 1.0 * T, 0.0), 40 * T, -30.0),
             ("wagons_2", (1.5 * T, -1.5 * T, 1.5), 2.2 * T, 30.0), ("goods_3", (9.0 * T, 9.5 * T, 1.5), 3.5 * T, -30.0),
             ("icons_1", (6.4 * T + 3.9, 11.5 * T, 0.5), 13.0, -30.0), ("sawmill_back_4", (smx, smy, 3.0), 4.5 * T, 150.0)]
    if quick:
        shots = shots[:5]
    for name, tgt, w, yaw in shots:
        C.game_camera(tgt, w, yaw=yaw, lens=lens)
        C.render_still(os.path.join(out, name + ".jpg"), samples=48, label="art-works")


def goods_review():
    """The goods models alone on a light ground, from the game camera's angle, close (for judging the pictures)."""
    import review as R
    out = os.path.join(C.OUT, "works")
    C.clear_scene()
    _cache.clear()
    R.ground(-1, -1, 2, 2, lambda a, b: 0)
    names = ["gd_logs", "gd_timber", "gd_coal", "gd_iron", "gd_bricks"]
    for i, k in enumerate(names):
        put(k, -5.2 + i * 2.6, 0.0)
    C.review_world(sun_el=38.0, sun_az=140.0)
    lens = 36.0 / (2 * math.tan(math.radians(9.0)))
    C.game_camera((0.0, 0.0, 0.5), 15.0, yaw=-30.0, lens=lens, res=(1720, 720))
    C.render_still(os.path.join(out, "goods_models.jpg"), samples=64, label="art-works")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review(quick="quick" in argv)
    if "goods" in argv:
        goods_review()
