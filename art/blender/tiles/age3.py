"""The third age's works (step 4a, the notes of step 4a-third-age sections 3, 9 and 15; contract in the notes of step 4a):
the oil well with its two nodding beams, the refinery, the cement works with its kiln drum; their fill levels; oil and
cement on a wagon, a platform, a crane hook, in the tray and on the pictures' plinth; diesel as a good and a fuel.

Frames as every works (the notes of step 2b-assets): the centre of the footprint on the levelled ground; a source's open side
+X; a placed works takes its inputs at -X, gives at +X, its loading bank along -Y. The look of about 1950: pale concrete,
silver tanks, steel painted dusty yellow and pale grey, dark green pump jacks; clean, never grimy. Each works is known
from above by its landmark: two beams and a white tank disc; four silver tank discs and three columns; four round pale
silos and the long kiln drum.

Usage: bl.sh <label> art/blender/tiles/age3.py [export] [review=works] [only=<prefix,...>]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import town as TW  # noqa: E402
import works as WK  # noqa: E402
import age as AG  # noqa: E402
import iron as IR  # noqa: E402
import age2 as A2  # noqa: E402

T = C.TILE
UP = np.array([0.0, 0.0, 1.0])
box, cyl, bar = TW.box, TW.cyl, TW.bar
tone, warm = WK.tone, WK.warm
_before = set(AG.PARTS)
part = AG.part
META = AG.META

# Registered at import; metal at 0.15 or less (metal goes black in the game), colour in the tint.
C.PALETTE.update({
    "wk_concrete": ((0.76, 0.74, 0.69), 0.92, 0.0),      # pale concrete of about 1950: silos, piers, the control house
    "wk_concrete_dk": ((0.60, 0.59, 0.56), 0.92, 0.0),   # its shaded, weathered-in parts: plinths, bands (never dirt)
    "wk_tank": ((0.68, 0.72, 0.77), 0.38, 0.12),         # silver-painted tanks and columns: cool blue-grey, never cream in the low sun
    "wk_tank_white": ((0.90, 0.90, 0.88), 0.6, 0.0),     # the oil well's small white tank
    "wk_pipe_y": ((0.80, 0.64, 0.30), 0.55, 0.0),        # dusty yellow pipes and handrails
    "wk_pipe_g": ((0.64, 0.66, 0.68), 0.55, 0.05),       # pale grey pipe racks
    "wk_jack": ((0.34, 0.52, 0.37), 0.5, 0.0),           # the pump jacks' clean mid green (second pass: lighter, reads on the pad)
    "wk_jack_cw": ((0.80, 0.78, 0.72), 0.6, 0.0),        # their pale counterweights
    "wk_jack_head": ((0.80, 0.50, 0.22), 0.5, 0.0),      # the horse heads' warm ochre
    "wk_kerb": ((0.78, 0.76, 0.71), 0.9, 0.0),           # the oil well pad's concrete kerb
    "wk_fence_pale": ((0.86, 0.85, 0.80), 0.7, 0.0),     # a low pale fence
    "wk_jack_dk": ((0.15, 0.17, 0.16), 0.55, 0.0),       # their counterweights and gear boxes
    "wk_gravel": ((0.66, 0.63, 0.58), 0.97, 0.0),        # the gravel pads of the well and the refinery
    "wk_bund": ((0.47, 0.50, 0.36), 0.95, 0.0),          # the grassed earth bund round the tanks
    "wk_kiln": ((0.55, 0.50, 0.44), 0.6, 0.05),          # the kiln drum: warm grey steel
    "wk_flame": ((1.0, 0.55, 0.18), 0.5, 0.0),           # the flare's small flame (emissive: wk_glow's look)
    "gd_drum_k": ((0.10, 0.10, 0.11), 0.55, 0.0),        # oil drums: black, a soft sheen
    "gd_drum_r": ((0.58, 0.22, 0.17), 0.55, 0.0),        # diesel drums: dusty red
    "gd_cream": ((0.88, 0.82, 0.66), 0.6, 0.0),          # their cream band
    "gd_sack": ((0.60, 0.60, 0.58), 0.95, 0.0),          # cement sacks: grey paper
    "gd_cement": ((0.84, 0.83, 0.80), 0.97, 0.0),        # cement powder: paler than the hopper, so its heap reads
    "wk_clay": ((0.57, 0.55, 0.50), 0.95, 0.0),
    "wk_oil": ((0.05, 0.05, 0.05), 0.2, 0.0),            # an oil sheen (small: a drop, a dome's ring)
})


def drum(g, x, y, z, slot="gd_drum_k", band=None, r=0.29, h=0.88, lying=False, yaw=0.0):
    """A 200-litre drum: a cylinder with two rolling hoops and a lid; standing, or lying along yaw."""
    if lying:
        d = np.array([math.cos(yaw), math.sin(yaw), 0.0]) * h / 2
        c = np.array([x, y, z + r])
        g.cylinder(tuple(c - d), tuple(c + d), r, slot, n=12)
        for f in (-0.3, 0.3):
            g.cylinder(tuple(c + d * f * 2 - d * 0.03), tuple(c + d * f * 2 + d * 0.03), r + 0.02, "wk_iron", n=12, caps=False)
        return
    g.cylinder((x, y, z), (x, y, z + h), r, slot, n=12)
    for zz in (0.3, 0.6):
        g.cylinder((x, y, z + h * zz - 0.02), (x, y, z + h * zz + 0.02), r + 0.02, "wk_iron", n=12, caps=False)
    if band:
        g.cylinder((x, y, z + h * 0.72), (x, y, z + h * 0.86), r + 0.005, band, n=12, caps=False)
    g.cylinder((x + r * 0.45, y, z + h), (x + r * 0.45, y, z + h + 0.03), 0.04, "wk_iron", n=6)


def drum_stack(g, x0, y0, cols, rows, layers, slot, band, rng, z0=0.0, pallet=True):
    """Drums standing on pallets, in rows; `layers` on top of each other (a pallet between)."""
    z = z0
    for l in range(layers):
        if pallet:
            box(g, x0 - 0.35, y0 - 0.35, z, x0 + cols * 0.64 - 0.29, y0 + rows * 0.64 - 0.29, z + 0.12, "wk_sticker", col=tone(rng, 0.1))
            z += 0.12
        for i in range(cols):
            for j in range(rows):
                drum(g, x0 + i * 0.64, y0 + j * 0.64, z, slot, band)
        z += 0.92


def tank(g, cx, cy, r, h, rng, slot="wk_tank", rail=True, ladder=True):
    """A round storage tank: a shell with stiffening rings, a shallow cone roof, a spiral stair, a rail at the roof edge."""
    g.lathe([(r, 0.0), (r, h)], slot, axis="z", center=(cx, cy, 0), n=32, cap0=False, cap1=False)
    g.lathe([(r + 0.06, -0.2), (r + 0.06, 0.25), (r, 0.3)], "wk_concrete", axis="z", center=(cx, cy, 0), n=32, cap0=False, cap1=False)
    for z in np.arange(h * 0.25, h, h * 0.25):
        g.lathe([(r + 0.03, z - 0.05), (r + 0.03, z + 0.05)], slot, axis="z", center=(cx, cy, 0), n=32, cap0=False, cap1=False, col=(0.86, 0.86, 0.87))
    g.lathe([(r + 0.05, h), (r * 0.7, h + r * 0.12), (0.4, h + r * 0.2), (0.0, h + r * 0.21)], slot, axis="z", center=(cx, cy, 0), n=32, cap0=False, cap1=True,
            col=(1.06, 1.06, 1.06))
    g.cylinder((cx, cy, h + r * 0.2), (cx, cy, h + r * 0.2 + 0.4), 0.3, slot, n=10)
    if rail:
        IR.ring_rail(g, cx, cy, r - 0.15, h + 0.05, 0.0, 359.0, h=0.9, n=28, slot="wk_pipe_y")
    if ladder:                                     # a spiral stair up the shell, in yellow
        for k in range(14):
            a0, a1 = math.radians(200 + k * 6), math.radians(200 + (k + 1) * 6)
            z0, z1 = h * k / 14, h * (k + 1) / 14
            bar(g, (cx + (r + 0.45) * math.cos(a0), cy + (r + 0.45) * math.sin(a0), z0 + 0.9), (cx + (r + 0.45) * math.cos(a1), cy + (r + 0.45) * math.sin(a1), z1 + 0.9),
                0.05, 0.05, "wk_pipe_y")
            bar(g, (cx + (r + 0.3) * math.cos(a0), cy + (r + 0.3) * math.sin(a0), z0), (cx + (r + 0.3) * math.cos(a1), cy + (r + 0.3) * math.sin(a1), z1),
                0.5, 0.06, "wk_pipe_g")


def pipe_run(g, pts, r=0.18, slot="wk_pipe_y"):
    for a, b in zip(pts[:-1], pts[1:]):
        g.cylinder(a, b, r, slot, n=8, caps=False)
    for p in pts[1:-1]:
        TW.ico(g, p, r * 1.15, slot)


def rack(g, x0, x1, y, h, rng, w=2.0, pipes=(("wk_pipe_y", 0.2), ("wk_pipe_g", 0.16), ("wk_pipe_g", 0.24), ("wk_pipe_y", 0.14))):
    """A pipe rack along X: steel portal bents every 4 m, a deck of pipes in yellow and pale grey."""
    for x in np.arange(x0, x1 + 0.1, 4.0):
        for s in (-1, 1):
            box(g, x - 0.12, y + s * w / 2 - 0.12, 0.0, x + 0.12, y + s * w / 2 + 0.12, h, "wk_pipe_g")
        box(g, x - 0.12, y - w / 2 - 0.15, h - 0.25, x + 0.12, y + w / 2 + 0.15, h, "wk_pipe_g")
    for k, (sl, r) in enumerate(pipes):
        yy = y - w / 2 + 0.3 + k * (w - 0.6) / max(1, len(pipes) - 1)
        g.cylinder((x0 - 0.2, yy, h + r), (x1 + 0.2, yy, h + r), r, sl, n=8)


def column(g, cx, cy, r, h, rng, platforms=4):
    """A distillation column: a tall silver cylinder on a concrete skirt, ringed platforms with yellow rails, a caged
    ladder, a domed top with a vent; the tallest is the refinery's landmark."""
    g.lathe([(r + 0.3, 0.0), (r + 0.3, 1.2), (r, 1.4)], "wk_concrete", axis="z", center=(cx, cy, 0), n=20, cap0=False, cap1=False)
    g.lathe([(r, 1.4), (r, h - r * 0.6), (r * 0.6, h - 0.1), (0.0, h)], "wk_tank", axis="z", center=(cx, cy, 0), n=20, cap0=False, cap1=True)
    for k in range(platforms):
        z = 3.0 + (h - 5.0) * (k + 0.5) / platforms
        IR.ring_deck(g, cx, cy, r, r + 0.9, z, 0.0, 360.0, slot="wk_pipe_g", thick=0.1, n=18)
        IR.ring_rail(g, cx, cy, r + 0.85, z, 0.0, 359.0, h=0.9, n=18, slot="wk_pipe_y")
        g.lathe([(r + 0.02, z - 0.6), (r + 0.02, z - 0.45)], "wk_tank", axis="z", center=(cx, cy, 0), n=20, cap0=False, cap1=False, col=(0.86, 0.86, 0.87))
    lx = cx + r + 0.4
    for s in (-0.25, 0.25):
        box(g, lx - 0.03, cy + s - 0.03, 0.0, lx + 0.03, cy + s + 0.03, h - 1.0, "wk_pipe_y")
    for z in np.arange(2.5, h - 1.0, 0.7):                     # the cage's hoops
        g.lathe([(0.42, z), (0.42, z + 0.04)], "wk_pipe_y", axis="z", center=(lx + 0.1, cy, 0), n=8, cap0=False, cap1=False)
    g.cylinder((cx, cy, h - 0.1), (cx, cy, h + 1.2), 0.1, "wk_pipe_g", n=6)
    pipe_run(g, [(cx + r * 0.7, cy - r * 0.7, h - 1.5), (cx + r + 0.8, cy - r - 0.8, h - 1.5), (cx + r + 0.8, cy - r - 0.8, 4.4)], r=0.14, slot="wk_pipe_g")


# ================================================================== the oil well (2 x 2, a source)

JACKS = ((-5.5, 7.0), (-5.5, -7.5))        # the two pump jacks' Samson posts (x, y); the beam along X, its head to -X
JACK_S = 1.35                              # second look: the jacks 35 % larger, so they read at the default camera
BEAM_Z = 5.2 * JACK_S                      # the beam's pivot height (on the Samson post's bearing)
BEAM_SWING = 11.0                          # degrees each way about Y
OW_TANK = (7.0, 9.0, 3.3, 5.6)             # x, y, r, h (second pass: larger)
OW_RACK = (13.6, -10.0, 2.0)               # the loading rack over the siding: x, y0, y1
OW_DRUMS = (5.0, -15.0, 12.5, -7.5)        # where the drums stand (fill levels)
OW_CRANE = (13.4, 12.6, 0.0)


def pump_jack(g, x, y, rng):
    """A pump jack without its beam: the base skid, the Samson post (an A-frame in green), the gear box and its two
    cranks with round counterweights, the pitman arms up to the beam's tail; the wellhead and its rod under the head."""
    box(g, x - 3.6, y - 1.0, -0.2, x + 3.4, y + 1.0, 0.35, "wk_concrete")
    box(g, x - 3.2, y - 0.7, 0.35, x + 3.1, y + 0.7, 0.6, "wk_jack_dk")
    for e in (-0.75, 0.75):                                   # the Samson post: two legs a side meeting at the bearing
        bar(g, (x - 1.2, y + e, 0.6), (x, y + 0.25 * np.sign(e), BEAM_Z - 0.3), 0.22, 0.22, "wk_jack")
        bar(g, (x + 1.2, y + e, 0.6), (x, y + 0.25 * np.sign(e), BEAM_Z - 0.3), 0.22, 0.22, "wk_jack")
    box(g, x - 0.3, y - 0.45, BEAM_Z - 0.45, x + 0.3, y + 0.45, BEAM_Z - 0.15, "wk_jack_dk")          # the bearing
    gx = x + 2.4
    box(g, gx - 0.6, y - 0.55, 0.6, gx + 0.6, y + 0.55, 1.8, "wk_jack_dk")                             # the gear box
    for s in (-1, 1):                                         # cranks and their round counterweights
        g.lathe([(0.0, -0.12), (0.95, -0.12), (0.95, 0.12), (0.0, 0.12)], "wk_jack_cw", axis="y", center=(gx + 0.3, y + s * 0.72, 1.3), n=16, smooth=False)
        g.lathe([(0.0, -0.04), (0.5, -0.04), (0.5, 0.04), (0.0, 0.04)], "wk_jack", axis="y", center=(gx + 0.3, y + s * 0.86, 1.3), n=12, smooth=False)
        bar(g, (gx + 0.3, y + s * 0.86, 1.3), (x + 2.9, y + s * 0.55, BEAM_Z - 0.35), 0.1, 0.1, "wk_jack")     # pitman arms
    box(g, gx + 0.9, y - 0.3, 0.6, gx + 1.6, y + 0.3, 1.3, "wk_pipe_g")                                 # the motor
    # the wellhead under the horse head: a flanged stack of valves, the polished rod up to the bridle
    wx = x - 3.0
    g.cylinder((wx, y, 0.0), (wx, y, 1.1), 0.22, "wk_pipe_g", n=10)
    g.cylinder((wx, y, 0.5), (wx, y, 0.62), 0.34, "wk_pipe_y", n=10)
    for s in (-1, 1):
        g.cylinder((wx, y, 0.85), (wx, y + s * 0.6, 0.85), 0.1, "wk_pipe_y", n=8)
    g.cylinder((wx, y, 1.1), (wx, y, 2.6), 0.035, "wk_iron", n=6)
    return (wx, y)


def beam_geo(g):
    """The nodding beam in its own frame: the pivot (the Samson post's bearing) at the origin, the beam along X, the horse
    head at -X over the wellhead (3.0 m out), the tail at +X where the pitman arms hang."""
    box(g, -2.6, -0.3, -0.33, 3.1, 0.3, 0.33, "wk_jack")                       # the walking beam (thick: it must read from far)
    box(g, -2.6, -0.34, -0.36, 3.1, 0.34, -0.28, "wk_jack_dk")
    box(g, -2.6, -0.34, 0.28, 3.1, 0.34, 0.36, "wk_jack")
    # the horse head: a curved plate front, its cheeks, the bridle wires down to the rod
    pts = [(-2.6 - 0.9 * math.sin(a), 0.9 * math.cos(a) - 0.1) for a in np.linspace(-0.9, 1.4, 10)]
    for s in (-1, 1):
        q = [np.array([-2.5, s * 0.36, 0.6]), np.array([-2.5, s * 0.36, -0.9])] + [np.array([px, s * 0.36, pz]) for px, pz in pts[::-1]]
        TW.opoly(g, q, "wk_jack_head", np.array([0, s, 0.0]))
    for (a, b) in zip(pts[:-1], pts[1:]):
        q = [(a[0], -0.36, a[1]), (b[0], -0.36, b[1]), (b[0], 0.36, b[1]), (a[0], 0.36, a[1])]
        mid = np.array([(a[0] + b[0]) / 2 + 2.6, 0.0, (a[1] + b[1]) / 2 + 0.1])
        nrm = np.cross(np.subtract(q[1], q[0]), np.subtract(q[3], q[0]))
        g.poly(q if np.dot(nrm, mid) > 0 else q[::-1], "wk_jack_head")
    for s in (-0.12, 0.12):
        bar(g, (-3.0, s, -0.6), (-3.0, s, -2.6), 0.03, 0.03, "wk_iron")
    box(g, -3.15, -0.2, -2.68, -2.85, 0.2, -2.6, "wk_iron")                     # the carrier bar
    box(g, 2.7, -0.6, -0.4, 3.1, 0.6, -0.2, "wk_jack_dk")                       # the equaliser at the tail
    return g


@part("wk_oilwell")
def oilwell():
    g = C.Geo()
    rng = np.random.default_rng(401)
    # second pass: a pale gravel pad over the whole 2 x 2, raised a hand's width (0.14 m) with a concrete kerb, so no
    # grass shows through whatever the game clears; lighter ways from the gate to the jacks, the tank and the rack; a
    # low pale fence round three sides, open at +X
    P0, P1 = -15.4, 15.6
    box(g, P0, P0, -0.3, P1, -P0, 0.12, "wk_gravel", col=(0.97, 0.97, 0.96))
    for (a, b, c, d) in ((P0, P0, P1, P0 + 0.3), (P0, -P0 - 0.3, P1, -P0), (P0, P0, P0 + 0.3, -P0), (P1 - 0.3, P0, P1, -P0)):
        box(g, a, b, -0.3, c, d, 0.2, "wk_kerb")
    WK.ground_patch(g, -14.6, -1.6, 15.0, 1.2, 403, slot="wk_gravel", cell=1.4, rough=0.3, base=0.86, z=0.125)
    WK.ground_patch(g, 10.6, -14.6, 15.0, 3.0, 405, slot="wk_gravel", cell=1.4, rough=0.3, base=0.84, z=0.13)
    WK.ground_patch(g, 4.4, -14.6, 10.6, -7.0, 406, slot="wk_gravel", cell=1.4, rough=0.3, base=0.82, z=0.125)
    for (a, b) in (((-15.0, -15.0), (-15.0, 15.0)), ((-15.0, 15.0), (11.0, 15.0)), ((-15.0, -15.0), (11.0, -15.0))):
        TW.rail_fence(g, a, b, h=1.0, slot="wk_fence_pale")
    heads = []
    for (x, y) in JACKS:
        sub = C.Geo()
        hx, hy = pump_jack(sub, 0.0, 0.0, rng)
        g.extend(sub, xf=lambda p, x=x, y=y: np.array([x + p[0] * JACK_S, y + p[1] * JACK_S, p[2] * JACK_S]))
        heads.append((x + hx * JACK_S, y + hy * JACK_S))
        WK.ground_patch(g, x - 5.4, y - 2.6, x + 5.0, y + 2.6, 404 + int(y), slot="wk_gravel", cell=1.3, rough=0.3, base=0.8, z=0.13)
    # the small white tank, its bund of low concrete, a stair
    tx, ty, tr, th = OW_TANK
    box(g, tx - tr - 1.0, ty - tr - 1.0, -0.2, tx + tr + 1.0, ty + tr + 1.0, 0.1, "wk_concrete")
    for (a, b, c, d) in ((tx - tr - 1.0, ty - tr - 1.0, tx + tr + 1.0, ty - tr - 0.8), (tx - tr - 1.0, ty + tr + 0.8, tx + tr + 1.0, ty + tr + 1.0),
                         (tx - tr - 1.0, ty - tr - 1.0, tx - tr - 0.8, ty + tr + 1.0), (tx + tr + 0.8, ty - tr - 1.0, tx + tr + 1.0, ty + tr + 1.0)):
        box(g, a, b, 0.0, c, d, 0.6, "wk_concrete")
    tank(g, tx, ty, tr, th, rng, slot="wk_tank_white")
    # the pipes: each wellhead to the tank, the tank to the rack; on low concrete sleepers
    for (wx, wy) in heads:
        pipe_run(g, [(wx, wy, 0.85), (wx - 0.9, wy, 0.85), (wx - 0.9, wy, 0.4), (-0.6, wy, 0.4), (-0.6, ty - 3.4, 0.4), (tx - tr, ty - 3.4, 0.4),
                     (tx - tr, ty - 3.4, 0.9)], r=0.11)
    pipe_run(g, [(tx + tr, ty - 1.0, 0.6), (OW_RACK[0] - 0.4, ty - 1.0, 0.6), (OW_RACK[0] - 0.4, OW_RACK[2], 0.6), (OW_RACK[0] - 0.4, OW_RACK[1], 0.6)],
             r=0.16, slot="wk_pipe_g")
    for x in np.arange(-0.4, tx - tr, 2.0):
        box(g, x - 0.15, ty - 3.8, 0.0, x + 0.15, ty - 3.0, 0.3, "wk_concrete")
    # the loading rack at the +X edge: a slim steel gantry along Y with a walkway, two loading arms over the siding
    rx, ry0, ry1 = OW_RACK
    zr = 4.6
    for y in np.arange(ry0, ry1 + 0.1, 3.0):
        box(g, rx - 0.12, y - 0.12, 0.0, rx + 0.12, y + 0.12, zr, "wk_pipe_g")
        box(g, rx - 0.4, y - 0.4, -0.2, rx + 0.4, y + 0.4, 0.15, "wk_concrete")
    box(g, rx - 0.7, ry0 - 0.3, zr - 0.15, rx + 0.7, ry1 + 0.3, zr, "wk_pipe_g")
    AG.railing(g, (rx + 0.65, ry0 - 0.2, zr), (rx + 0.65, ry1 + 0.2, zr), h=1.0, step=1.5, slot="wk_pipe_y", w=0.06)
    AG.railing(g, (rx - 0.65, ry0 - 0.2, zr), (rx - 0.65, ry1 + 0.2, zr), h=1.0, step=1.5, slot="wk_pipe_y", w=0.06)
    g.cylinder((rx, ry0, zr + 0.3), (rx, ry1, zr + 0.3), 0.14, "wk_pipe_y", n=8)
    for y in (ry0 + 2.5, ry1 - 2.5):                        # loading arms swung out over the track, a drop pipe
        bar(g, (rx, y, zr + 0.3), (rx + 2.0, y, zr + 0.1), 0.1, 0.1, "wk_pipe_y")
        g.cylinder((rx + 2.0, y, zr + 0.1), (rx + 2.0, y, zr - 1.4), 0.09, "wk_pipe_y", n=8)
    for k in range(8):                                     # the stair up to the walkway
        box(g, rx - 1.5 + k * 0.18, ry1 + 0.5, k * zr / 8, rx - 1.3 + k * 0.18, ry1 + 1.3, k * zr / 8 + 0.06, "wk_pipe_g")
    # a small pump house of concrete, a tool rack, a lamp
    px0, px1, py0, py1 = -13.6, -9.6, 11.0, 14.6
    ws = TW.walls(g, px0, px1, py0, py1, 0.0, 2.6, "wk_concrete")
    TW.door(ws["+x"], ws["+x"].L * 0.5, dw=0.9, dh=2.0, z0=0.0, fan=False)
    TW.window(ws["-y"], ws["-y"].L * 0.5, 1.0, 1.4, 0.9, panes=(3, 2), head=None)
    box(g, px0 - 0.3, py0 - 0.3, 2.6, px1 + 0.3, py1 + 0.3, 2.8, "wk_concrete_dk")
    TW.street_lamp(g, 10.0, 0.8, h=3.6)
    TW.street_lamp(g, -12.0, -1.0, h=3.6)
    beams = [[round(x, 3), round(y, 3), BEAM_Z] for x, y in JACKS]
    META["wk_oilwell"] = {
        "origin": "the centre of the 2 x 2 footprint on the ground; +X the open side (the loading rack over the siding)",
        "points": {"crane": list(OW_CRANE), "beams": beams},
        "parts": {"wk_oilwell_beam": {"turns": "about Y", "at": beams, "swing_deg": BEAM_SWING,
                                      "note": "draw the same beam at each point; rock it about Y by +-swing (about 6 s a nod); still while asleep"},
                  "crane": {"at": list(OW_CRANE), "out_deg": 0, "rest_deg": 210}}}
    return g


@part("wk_oilwell_beam", origin="on the Samson post's bearing: turn about Y (the beam along X, the horse head at -X)")
def oilwell_beam():
    g = C.Geo()
    g.extend(beam_geo(C.Geo()), xf=lambda p: np.asarray(p) * JACK_S)
    return g


def oilwell_oil(level):
    """Black oil drums by the rack, 0 (bare pallets) .. 4 (a full stack)."""
    g = C.Geo()
    rng = np.random.default_rng(420 + level)
    x0, y0, x1, y1 = OW_DRUMS
    spots = [(x, y) for y in np.arange(y0 + 0.6, y1 - 1.2, 2.2) for x in np.arange(x0 + 0.5, x1 - 1.2, 2.2)]
    n = {0: 0, 1: 2, 2: 4, 3: 7, 4: len(spots)}[level]
    for i, (x, y) in enumerate(spots):
        if i < n:
            drum_stack(g, x, y, 3, 3, 2 if (level == 4 or (level == 3 and i % 2 == 0)) else 1, "gd_drum_k", None, rng)
        else:
            box(g, x - 0.35, y - 0.35, 0.0, x + 1.63, y + 1.63, 0.12, "wk_sticker", col=tone(rng, 0.1))
    g.v = [(v[0], v[1], v[2] + 0.12) for v in g.v]           # on the raised pad (second pass)
    return g


for _lv in range(5):
    AG.PARTS[f"wk_oilwell_oil_{_lv}"] = (lambda lv=_lv: oilwell_oil(lv))
    META[f"wk_oilwell_oil_{_lv}"] = {"origin": "as wk_oilwell (in place)", "level": _lv}


# ================================================================== the refinery (4 x 3, placed by the player)

RF_TANKS = ((-20.0, 11.0, 6.0, 8.0), (-6.0, 11.0, 6.0, 8.0), (-20.0, -3.5, 4.2, 6.5), (-8.0, -3.5, 4.2, 6.5))
RF_BUND = (-27.6, -9.4, 0.4, 18.6)
RF_COLS = ((12.0, 9.0, 1.5, 30.0), (17.0, 12.0, 1.2, 24.0), (8.0, 14.0, 1.0, 20.0))
RF_FLARE = (27.0, 18.0, 22.0)                 # the flare stack's tip: x, y, z
RF_IN = (-30.5, -18.5, -21.0, -12.0)           # oil drums in (x0, y0, x1, y1)
RF_OUT = (19.5, -18.5, 30.5, -9.0)             # diesel drums out
RF_CRANE = (25.0, -21.9, 1.1)


@part("wk_refinery")
def refinery():
    g = C.Geo()
    rng = np.random.default_rng(411)
    way = lambda x, y: max(0.0, 0.6 - abs(y + 18.5) / 3.0) + (0.3 if x > 18 else 0.0)
    WK.ground_patch(g, -31.6, -20.6, 31.6, 23.6, 413, slot="wk_gravel", cell=1.9, rough=0.06, light=way, base=0.74)
    bh = A2.bank(g, -28.0, 28.0)
    # the tank farm in a grassed earth bund, a concrete floor inside
    bx0, by0, bx1, by1 = RF_BUND
    box(g, bx0 + 1.0, by0 + 1.0, -0.2, bx1 - 1.0, by1 - 1.0, 0.06, "wk_concrete", col=(0.92, 0.92, 0.92))
    AG.mound(g, bx0, by0, bx1, by0 + 1.2, 1.1, "wk_bund", 414, cell=0.6, run=0.6, tone_a=0.08)
    AG.mound(g, bx0, by1 - 1.2, bx1, by1, 1.1, "wk_bund", 415, cell=0.6, run=0.6, tone_a=0.08)
    AG.mound(g, bx0, by0, bx0 + 1.2, by1, 1.1, "wk_bund", 416, cell=0.6, run=0.6, tone_a=0.08)
    AG.mound(g, bx1 - 1.2, by0, bx1, by1, 1.1, "wk_bund", 417, cell=0.6, run=0.6, tone_a=0.08)
    for (cx, cy, r, h) in RF_TANKS:
        tank(g, cx, cy, r, h, rng)
    # the columns on a concrete plinth, their pipework down to the racks
    box(g, 5.0, 5.5, -0.2, 20.5, 16.5, 0.3, "wk_concrete")
    for (cx, cy, r, h) in RF_COLS:
        column(g, cx, cy, r, h, rng, platforms=5 if h > 25 else 4)
    # heaters beside the columns: a squat box with a short stack
    box(g, 4.0, 0.5, 0.0, 10.0, 4.0, 5.0, "wk_concrete_dk")
    box(g, 3.8, 0.3, 5.0, 10.2, 4.2, 5.3, "wk_concrete")
    g.lathe([(0.55, 5.3), (0.45, 12.0), (0.55, 12.4)], "wk_pipe_g", axis="z", center=(8.6, 2.2, 0), n=12, cap0=False, cap1=False)
    # pipe racks: along the bund's +X side to the columns, along the bank to the out bay, up to the flare
    rack(g, 2.0, 22.0, 3.5 + 1.6, 4.0, rng)
    rack(g, -26.0, 2.0, -12.0, 3.6, rng, w=1.6, pipes=(("wk_pipe_y", 0.18), ("wk_pipe_g", 0.2), ("wk_pipe_g", 0.14)))
    pipe_run(g, [(2.0, 4.0, 4.4), (0.0, 4.0, 4.4), (0.0, 4.0, 1.0), (-2.0, 4.0, 1.0)], r=0.2)
    pipe_run(g, [(22.0, 5.1, 4.4), (24.5, 5.1, 4.4), (24.5, -8.0, 4.4), (24.5, -8.0, 1.4)], r=0.18)
    for (cx, cy, r, h) in RF_TANKS:                 # each tank's pipe to the rack
        pipe_run(g, [(cx + r * 0.7, cy - r * 0.7, 0.6), (cx + r * 0.7, -12.0, 0.6), (cx + r * 0.7, -12.0, 3.6)], r=0.14, slot="wk_pipe_g")
    # the flare stack: a slim tower on three legs, a small calm flame at its tip (the glow point)
    fx, fy, fz = RF_FLARE
    for k in range(3):
        a = math.radians(30 + 120 * k)
        bar(g, (fx + 2.4 * math.cos(a), fy + 2.4 * math.sin(a), 0.0), (fx + 0.3 * math.cos(a), fy + 0.3 * math.sin(a), fz - 4.0), 0.14, 0.14, "wk_pipe_g")
        box(g, fx + 2.4 * math.cos(a) - 0.4, fy + 2.4 * math.sin(a) - 0.4, -0.2, fx + 2.4 * math.cos(a) + 0.4, fy + 2.4 * math.sin(a) + 0.4, 0.2, "wk_concrete")
    g.cylinder((fx, fy, 0.0), (fx, fy, fz - 0.4), 0.3, "wk_pipe_g", n=10)
    for z in np.arange(3.0, fz - 1.0, 3.0):
        g.cylinder((fx, fy, z), (fx, fy, z + 0.25), 0.36, "wk_pipe_y", n=10)
    g.cylinder((fx, fy, fz - 0.4), (fx, fy, fz), 0.42, "wk_iron", n=10)
    g.lathe([(0.32, fz), (0.36, fz + 0.5), (0.2, fz + 1.1), (0.0, fz + 1.5)], "wk_glow", axis="z", center=(fx, fy, 0), n=10, cap0=True, cap1=False)
    pipe_run(g, [(24.5, 5.1, 4.4), (24.5, fy, 4.4), (fx, fy, 4.4)], r=0.16, slot="wk_pipe_g")
    # the control house: pale concrete, a flat roof with a thin edge, long windows
    hx0, hx1, hy0, hy1 = 22.0, 30.0, 6.0, 13.0
    ws = TW.walls(g, hx0, hx1, hy0, hy1, 0.0, 3.6, "wk_concrete")
    for side in ("-y", "-x", "+y"):
        w = ws[side]
        w.face(0.8, 1.2, w.L - 0.8, 2.6, "tw_glass", d=0.02)
        for s in np.arange(0.8, w.L - 0.7, 1.2):
            w.rect(s - 0.04, 1.2, s + 0.04, 2.6, 0.0, 0.05, "wk_pipe_g")
    TW.door(ws["+x"], ws["+x"].L * 0.5, dw=1.0, dh=2.2, z0=0.0, fan=False)
    box(g, hx0 - 0.4, hy0 - 0.4, 3.6, hx1 + 0.4, hy1 + 0.4, 3.85, "wk_concrete_dk")
    box(g, hx0 - 0.3, hy0 - 0.3, 3.85, hx1 + 0.3, hy1 + 0.3, 3.9, "tw_lead")
    # a loading gantry along the bank: steel posts, a pipe, loading arms out over the siding
    for x in np.arange(-20.0, 21.0, 5.0):
        box(g, x - 0.12, -21.2, bh, x + 0.12, -20.9, bh + 4.4, "wk_pipe_g")
    box(g, -20.2, -21.6, bh + 4.2, 20.2, -20.6, bh + 4.4, "wk_pipe_g")
    g.cylinder((-20.2, -21.1, bh + 4.65), (20.2, -21.1, bh + 4.65), 0.16, "wk_pipe_y", n=8)
    for x in (-15.0, -5.0, 5.0, 15.0):
        bar(g, (x, -21.1, bh + 4.6), (x, -23.4, bh + 4.2), 0.09, 0.09, "wk_pipe_y")
        g.cylinder((x, -23.4, bh + 4.2), (x, -23.4, bh + 2.7), 0.08, "wk_pipe_y", n=8)
    # the in bay's low walls (concrete) and the yard's lamps, the boundary fence
    for (a, b, c, d) in ((RF_IN[0] - 0.4, RF_IN[1], RF_IN[0], RF_IN[3]), (RF_IN[0] - 0.4, RF_IN[3], RF_IN[2], RF_IN[3] + 0.4)):
        box(g, a, b, -0.2, c, d, 1.0, "wk_concrete")
    A2.lamp_row(g, ((-24.0, -14.0), (2.0, -16.0), (18.0, -8.0), (14.0, 20.0), (-28.0, 20.0)))
    for (a, b) in (((-31.5, 23.5), (31.5, 23.5)), ((-31.5, 23.5), (-31.5, -10.0)), ((31.5, 23.5), (31.5, -6.0))):
        TW.railings(g, a, b, h=1.6)
    META["wk_refinery"] = {
        "origin": "the centre of the 4 x 3 footprint on the ground; oil in at -X, diesel out at +X, the loading bank along -Y",
        "glow": [[fx, fy, fz + 0.6]], "glow_name": "wk_refinery.flare",
        "points": {"flare": [fx, fy, fz + 0.6], "crane": list(RF_CRANE), "heater_stack": [8.6, 2.2, 12.4]},
        "parts": {"crane": {"at": list(RF_CRANE), "out_deg": -90, "rest_deg": 60}}}
    return g


def refinery_oil(level):
    g = C.Geo()
    rng = np.random.default_rng(440 + level)
    x0, y0, x1, y1 = RF_IN
    spots = [(x, y) for y in np.arange(y0 + 0.6, y1 - 1.2, 2.2) for x in np.arange(x0 + 0.6, x1 - 1.2, 2.2)]
    n = {0: 0, 1: 3, 2: 6, 3: 9, 4: len(spots)}[level]
    for i, (x, y) in enumerate(spots):
        if i < n:
            drum_stack(g, x, y, 3, 3, 2 if level == 4 and i % 2 else 1, "gd_drum_k", None, rng)
        else:
            box(g, x - 0.35, y - 0.35, 0.0, x + 1.63, y + 1.63, 0.12, "wk_sticker", col=tone(rng, 0.1))
    return g


def refinery_diesel(level):
    g = C.Geo()
    rng = np.random.default_rng(450 + level)
    x0, y0, x1, y1 = RF_OUT
    spots = [(x, y) for y in np.arange(y0 + 0.6, y1 - 1.2, 2.2) for x in np.arange(x0 + 0.6, x1 - 1.2, 2.2)]
    n = {0: 0, 1: 4, 2: 8, 3: 13, 4: len(spots)}[level]
    for i, (x, y) in enumerate(spots):
        if i < n:
            drum_stack(g, x, y, 3, 3, 2 if level >= 3 and i % 3 == 0 else 1, "gd_drum_r", "gd_cream", rng)
        else:
            box(g, x - 0.35, y - 0.35, 0.0, x + 1.63, y + 1.63, 0.12, "wk_sticker", col=tone(rng, 0.1))
    return g


for _lv in range(5):
    AG.PARTS[f"wk_refinery_oil_{_lv}"] = (lambda lv=_lv: refinery_oil(lv))
    AG.PARTS[f"wk_refinery_diesel_{_lv}"] = (lambda lv=_lv: refinery_diesel(lv))
    for _f in ("oil", "diesel"):
        META[f"wk_refinery_{_f}_{_lv}"] = {"origin": "as wk_refinery (in place)", "level": _lv}


# ================================================================== the cement works (3 x 4, placed by the player)
# footprint x -24 .. 24 (three tiles), y -32 .. 32 (four); clay and coal in at -X, cement out at +X, the bank along -Y

CW_SILOS = tuple((11.0, y) for y in (2.0, 8.6, 15.2, 21.8))
CW_SILO_R, CW_SILO_H = 3.1, 28.0
CW_DRUM_A = np.array([-4.0, -14.0, 3.0])      # the kiln drum's lower (firing) end
CW_DRUM_B = np.array([-4.0, 22.0, 6.2])       # its upper (feed) end
CW_DRUM_R = 1.7
CW_STACK = (-4.0, 27.5, 26.0)                 # the preheater's stack top: the thin white plume
CW_CLAY = (-23.0, -8.0, -14.0, 6.0)
CW_COAL = (-23.0, 9.0, -14.0, 23.0)
CW_OUT = (14.0, -25.0, 22.5, -9.0)            # cement sacks on pallets
CW_CRANE = (19.0, -29.9, 1.1)


def silo(g, cx, cy, rng):
    r, h = CW_SILO_R, CW_SILO_H
    g.lathe([(r + 0.3, -0.2), (r + 0.3, 1.0), (r, 1.2), (r, h), (r + 0.15, h), (r + 0.15, h + 0.35)], "wk_concrete", axis="z", center=(cx, cy, 0), n=28,
            cap0=False, cap1=False)
    for z in np.arange(3.0, h - 1.0, 2.5):                     # the slipform lifts: faint bands
        g.lathe([(r + 0.01, z), (r + 0.01, z + 0.06)], "wk_concrete_dk", axis="z", center=(cx, cy, 0), n=28, cap0=False, cap1=False)
    g.lathe([(r + 0.15, h + 0.35), (0.0, h + 0.4)], "wk_concrete", axis="z", center=(cx, cy, 0), n=28, cap0=False, cap1=False, col=(1.06, 1.06, 1.05))
    # the outlet under it at the +X side: a hopper on a cone, a chute to the out bay
    g.lathe([(0.0, 1.5), (0.9, 2.6), (0.9, 3.0)], "wk_concrete_dk", axis="z", center=(cx + r + 0.6, cy, 0), n=12, cap0=False, cap1=False)


@part("wk_cementworks")
def cementworks():
    g = C.Geo()
    rng = np.random.default_rng(421)
    way = lambda x, y: max(0.0, 0.6 - abs(y + 26.5) / 3.0) + max(0.0, 0.4 - abs(x + 10.0) / 5.0)
    WK.ground_patch(g, -23.6, -28.6, 23.6, 31.6, 423, slot="wk_gravel", cell=1.9, rough=0.06, light=way, base=0.8)
    bh = A2.bank(g, -21.0, 21.0, by0=-31.7, by1=-28.4)
    # the four silos on a common concrete raft, the gallery across their tops, the stair tower at their -Y end
    box(g, 7.0, -1.8, -0.2, 15.0, 25.6, 0.3, "wk_concrete")
    for (cx, cy) in CW_SILOS:
        silo(g, cx, cy, rng)
    zt = CW_SILO_H + 0.4
    box(g, 9.8, -1.5, zt, 12.2, 25.4, zt + 2.4, "wk_concrete", col=(0.95, 0.95, 0.94))       # the top gallery
    for y in np.arange(-0.5, 25.0, 1.6):
        box(g, 9.78, y, zt + 1.0, 9.8, y + 0.9, zt + 1.7, "tw_glass")
        box(g, 12.2, y, zt + 1.0, 12.22, y + 0.9, zt + 1.7, "tw_glass")
    box(g, 9.6, -1.7, zt + 2.4, 12.4, 25.6, zt + 2.6, "wk_concrete_dk")
    sx0, sx1, sy0, sy1 = 8.8, 13.2, -6.0, -2.0                 # the stair tower
    ws = TW.walls(g, sx0, sx1, sy0, sy1, 0.0, zt + 3.4, "wk_concrete")
    for z in np.arange(2.0, zt + 2.0, 3.2):
        ws["-y"].face(1.6, z, 2.8, z + 1.4, "tw_glass", d=0.02)
    box(g, sx0 - 0.2, sy0 - 0.2, zt + 3.4, sx1 + 0.2, sy1 + 0.2, zt + 3.6, "wk_concrete_dk")
    # the kiln: the long inclined drum on concrete piers with tyres (the drum itself is wk_cementworks_drum), the firing
    # hood at its lower end, the preheater tower with its stack at the upper end
    a, b = CW_DRUM_A, CW_DRUM_B
    L = float(np.linalg.norm(b - a))
    u = (b - a) / L
    for f in (0.12, 0.42, 0.72, 0.95):
        p = a + u * L * f
        box(g, p[0] - 2.2, p[1] - 1.0, -0.2, p[0] + 2.2, p[1] + 1.0, p[2] - CW_DRUM_R - 0.25, "wk_concrete")
        box(g, p[0] - 2.4, p[1] - 1.1, p[2] - CW_DRUM_R - 0.25, p[0] + 2.4, p[1] + 1.1, p[2] - CW_DRUM_R, "wk_concrete_dk")
        for s in (-1, 1):                                       # the support rollers
            g.cylinder((p[0] + s * 1.2, p[1] - 0.5, p[2] - CW_DRUM_R + 0.15), (p[0] + s * 1.2, p[1] + 0.5, p[2] - CW_DRUM_R + 0.15), 0.4, "wk_iron", n=10)
    hx0, hx1, hy0, hy1 = a[0] - 3.4, a[0] + 3.4, a[1] - 6.0, a[1] - 0.6      # the firing hood: a concrete house
    ws = TW.walls(g, hx0, hx1, hy0, hy1, 0.0, 7.5, "wk_concrete")
    for side in ("-x", "+x", "-y"):
        ws[side].face(ws[side].L * 0.3, 4.4, ws[side].L * 0.7, 6.2, "tw_glass", d=0.02)
    box(g, hx0 - 0.3, hy0 - 0.3, 7.5, hx1 + 0.3, hy1 + 0.3, 7.75, "wk_concrete_dk")
    px0, px1, py0, py1 = b[0] - 3.8, b[0] + 3.8, b[1] + 1.0, b[1] + 8.4      # the preheater tower
    ws = TW.walls(g, px0, px1, py0, py1, 0.0, 19.0, "wk_concrete")
    for side in ("-x", "+x", "-y", "+y"):
        for z in (3.0, 8.0, 13.0):
            ws[side].face(ws[side].L * 0.25, z, ws[side].L * 0.75, z + 1.6, "tw_glass", d=0.02)
    box(g, px0 - 0.3, py0 - 0.3, 19.0, px1 + 0.3, py1 + 0.3, 19.3, "wk_concrete_dk")
    sx, sy, sz = CW_STACK
    g.lathe([(0.9, 19.3), (0.8, sz - 0.4), (0.95, sz - 0.3), (0.95, sz), (0.7, sz)], "wk_concrete", axis="z", center=(sx, sy, 0), n=16, cap0=False, cap1=False)
    g.lathe([(0.7, sz), (0.7, sz - 0.8)], "wk_dark", axis="z", center=(sx, sy, 0), n=16, cap0=False, cap1=False)
    # the slim enclosed conveyor from the preheater's foot up to the silos' gallery
    c0 = np.array([b[0] + 3.8, b[1] + 4.0, 3.0])
    c1 = np.array([9.8, 23.0, zt + 1.0])
    d = c1 - c0
    ln = float(np.linalg.norm(d))
    side = np.cross(UP, d / ln)
    side /= np.linalg.norm(side)
    upv = np.cross(d / ln, side)
    for k in range(int(ln / 1.0)):
        t0, t1 = k / int(ln / 1.0), (k + 1) / int(ln / 1.0)
        p0, p1 = c0 + d * t0, c0 + d * t1
        g.box((0, 0, 0), (ln / int(ln / 1.0), 1.4, 1.5), "wk_sheet" if k % 2 else "wk_concrete", xf=lambda q, p0=p0, p1=p1: (p0 + p1) / 2 + q[0] * d / ln + q[1] * side + q[2] * upv,
              col=(0.95, 0.95, 0.95))
    for f in (0.3, 0.65):                                       # its trestles
        p = c0 + d * f
        bar(g, (p[0], p[1] - 0.8, 0.0), (p[0], p[1], p[2] - 0.8), 0.2, 0.2, "wk_pipe_g")
        bar(g, (p[0], p[1] + 0.8, 0.0), (p[0], p[1], p[2] - 0.8), 0.2, 0.2, "wk_pipe_g")
    # the stockyard: two concrete-walled bays at -X, open towards the kiln
    for bay in (CW_CLAY, CW_COAL):
        xa, ya, xb, yb = bay
        for (q0, q1, q2, q3) in ((xa - 0.5, ya - 0.5, xa, yb + 0.5), (xa - 0.5, ya - 0.5, xb, ya), (xa - 0.5, yb, xb, yb + 0.5)):
            box(g, q0, q1, -0.3, q2, q3, 2.2, "wk_concrete")
            box(g, q0 - 0.05, q1 - 0.05, 2.2, q2 + 0.05, q3 + 0.05, 2.32, "wk_concrete_dk")
    # the loading shed over the siding: a long steel shed along the bank with hopper chutes, its roof in sheeting
    lx0, lx1, ly0, ly1 = -14.0, 14.0, -29.4, -24.0
    for x in np.arange(lx0, lx1 + 0.1, 4.0):
        for y in (ly0, ly1):
            box(g, x - 0.15, y - 0.15, 0.0 if y > -28 else bh, x + 0.15, y + 0.15, 7.0, "wk_pipe_g")
    A2.corrugated(TW.Wall(g, (lx1, ly1), (0, 1), lx1 - lx0), 0.0, lx1 - lx0, 3.0, 7.0, rng=rng)
    TW.roof(g, lx0, lx1, ly0 - 1.5, ly1, 7.0, 15.0, axis="x", ends=("gable", "gable"), over=0.4, og=0.3, slot="wk_sheet_roof", ridge="wk_pipe_g",
            gable_slot="wk_sheet", thick=0.1, gutter=False, rng=rng)
    for x in np.arange(lx0 + 3.0, lx1 - 2.0, 7.0):
        g.lathe([(0.0, 3.6), (1.0, 4.6), (1.0, 6.6), (0.0, 6.7)], "wk_concrete_dk", axis="z", center=(x, -27.0, 0), n=12, cap0=False, cap1=False)
        g.cylinder((x, -27.0, 3.6), (x, -29.6, 3.2), 0.22, "wk_pipe_g", n=8)
    # a small office of concrete, lamps, the boundary
    ox0, ox1, oy0, oy1 = 15.0, 22.0, 26.0, 30.6
    ws = TW.walls(g, ox0, ox1, oy0, oy1, 0.0, 3.4, "wk_concrete")
    ws["-y"].face(1.0, 1.1, ws["-y"].L - 1.0, 2.5, "tw_glass", d=0.02)
    TW.door(ws["-x"], ws["-x"].L * 0.5, dw=1.0, dh=2.2, z0=0.0, fan=False)
    box(g, ox0 - 0.4, oy0 - 0.4, 3.4, ox1 + 0.4, oy1 + 0.4, 3.65, "wk_concrete_dk")
    A2.lamp_row(g, ((-16.0, -20.0), (4.0, -20.0), (20.0, -6.0), (-12.0, 28.0), (6.0, 28.0)))
    for (pa, pb) in (((-23.5, 31.5), (23.5, 31.5)), ((-23.5, 31.5), (-23.5, -27.0)), ((23.5, 31.5), (23.5, -6.0))):
        TW.railings(g, pa, pb, h=1.6)
    axis = [round(float(c), 4) for c in u]
    mid = [round(float(c), 3) for c in (a + b) / 2]
    META["wk_cementworks"] = {
        "origin": "the centre of the 3 x 4 footprint on the ground (x three tiles, y four); clay and coal in at -X, cement out at +X, the loading bank along -Y",
        "smoke": [list(CW_STACK)], "smoke_name": "wk_cementworks.plume", "glow": [[a[0], a[1] - 0.6, a[2]]], "glow_name": "wk_cementworks.kiln",
        "points": {"plume": list(CW_STACK), "drum": mid, "drum_axis": axis, "crane": list(CW_CRANE)},
        "parts": {"wk_cementworks_drum": {"turns": "about its own axis (drum_axis)", "at": mid, "axis": axis,
                                          "note": "draw at `at`; its mesh is authored along that axis already: turn it about drum_axis (a slow turn, about 20 s a round)"},
                  "crane": {"at": list(CW_CRANE), "out_deg": -90, "rest_deg": 60}}}
    return g


@part("wk_cementworks_drum", origin="the drum's middle on its axis; turn about the sidecar's axis")
def cementworks_drum():
    """The kiln drum: a long steel tube with riding rings (tyres) and a girth gear, its firing end glowing a little."""
    g = C.Geo()
    a, b = CW_DRUM_A, CW_DRUM_B
    m = (a + b) / 2
    L = float(np.linalg.norm(b - a))
    u = (b - a) / L
    sub = C.Geo()
    sub.lathe([(0.0, -L / 2), (CW_DRUM_R, -L / 2), (CW_DRUM_R, L / 2), (0.0, L / 2)], "wk_kiln", axis="x", n=24, smooth=True)
    for f in (0.12, 0.42, 0.72, 0.95):
        x = -L / 2 + L * f
        sub.lathe([(CW_DRUM_R + 0.18, x - 0.3), (CW_DRUM_R + 0.18, x + 0.3)], "wk_iron", axis="x", n=24, cap0=False, cap1=False)
    sub.lathe([(CW_DRUM_R + 0.32, -L * 0.2 - 0.25), (CW_DRUM_R + 0.32, -L * 0.2 + 0.25)], "wk_jack_dk", axis="x", n=24, cap0=False, cap1=False)
    for k in range(6):                                           # bands of shading round it so the turn shows
        x = -L / 2 + L * (k + 0.5) / 6
        sub.lathe([(CW_DRUM_R + 0.01, x - 0.6), (CW_DRUM_R + 0.01, x + 0.6)], "wk_kiln", axis="x", n=24, cap0=False, cap1=False, col=(0.85, 0.85, 0.85))
    sub.lathe([(0.0, -L / 2 - 0.01), (CW_DRUM_R * 0.6, -L / 2 - 0.01)], "wk_glow", axis="x", n=16, cap0=False, cap1=False)
    side = np.cross(UP, u)
    side /= np.linalg.norm(side)
    upv = np.cross(u, side)
    g.extend(sub, xf=lambda p: p[0] * u + p[1] * side + p[2] * upv)
    return g


def cw_clay(level):
    return IR.bay_fill(CW_CLAY, "wk_clay", level, 460)


def cw_coal(level):
    return IR.bay_fill(CW_COAL, "wk_coal", level, 470)


def sack_pallet(g, cx, cy, layers, rng, z0=0.0, scale=1.0):
    """Cement sacks on a pallet: layers of five sacks, alternate layers turned, each sack a soft cushion."""
    S = scale
    box(g, cx - 0.6 * S, cy - 0.6 * S, z0, cx + 0.6 * S, cy + 0.6 * S, z0 + 0.12, "wk_sticker", col=tone(rng, 0.1))
    z = z0 + 0.12
    for l in range(layers):
        for k in range(3):
            t = float(rng.uniform(0.92, 1.05))
            if l % 2 == 0:
                g.box((cx, cy - 0.4 * S + k * 0.4 * S, z + 0.09 * S), (1.1 * S, 0.38 * S, 0.18 * S), "gd_sack", col=(t, t, t * 0.98))
            else:
                g.box((cx - 0.4 * S + k * 0.4 * S, cy, z + 0.09 * S), (0.38 * S, 1.1 * S, 0.18 * S), "gd_sack", col=(t, t, t * 0.98))
        z += 0.19 * S
    return z


def cw_cement(level):
    g = C.Geo()
    rng = np.random.default_rng(480 + level)
    x0, y0, x1, y1 = CW_OUT
    spots = [(x, y) for y in np.arange(y0 + 0.9, y1 - 0.6, 1.5) for x in np.arange(x0 + 0.9, x1 - 0.6, 1.5)]
    n = {0: 0, 1: 8, 2: 20, 3: 36, 4: len(spots)}[level]
    for i, (x, y) in enumerate(spots):
        if i < n:
            sack_pallet(g, x, y, int(rng.integers(*{1: (3, 6), 2: (4, 8), 3: (6, 10), 4: (7, 11)}[level])), rng)
        else:
            box(g, x - 0.6, y - 0.6, 0.0, x + 0.6, y + 0.6, 0.12, "wk_sticker", col=tone(rng, 0.1))
    return g


for _lv in range(5):
    AG.PARTS[f"wk_cementworks_clay_{_lv}"] = (lambda lv=_lv: cw_clay(lv))
    AG.PARTS[f"wk_cementworks_coal_{_lv}"] = (lambda lv=_lv: cw_coal(lv))
    AG.PARTS[f"wk_cementworks_cement_{_lv}"] = (lambda lv=_lv: cw_cement(lv))
    for _f in ("clay", "coal", "cement"):
        META[f"wk_cementworks_{_f}_{_lv}"] = {"origin": "as wk_cementworks (in place)", "level": _lv}


# ================================================================== loads, platform piles, crane loads, goods, piles

@part("veh_load_oil", origin="as veh_tank_wagon (the middle of the vehicle on the rail top); draw at the tank wagon's transform when it carries oil")
def load_oil():
    """The tank wagon's load mark: a dark oil run down the tank's side from the dome, a black-brown sheen round the dome."""
    g = C.Geo()
    import engines3 as E3
    zc, r = E3.TANK_ZC, E3.TANK_R
    g.lathe([(0.42, zc + r + 0.02), (0.56, zc + r + 0.02), (0.56, zc + r + 0.04), (0.42, zc + r + 0.04)], "wk_oil", axis="z", center=(0.0, 0, 0), n=16,
            smooth=False)
    for s in (-1, 1):
        for (x0, w0, n) in ((-0.15, 0.34, 9), (0.55, 0.2, 6), (-0.8, 0.16, 5)):     # three dark runs down each side from the dome
            pts = []
            for k in range(n + 1):
                a = math.radians(84 - k * 10)
                pts.append((s * r * math.cos(a) * 1.006, zc + r * math.sin(a) * 1.006))
            for k in range(n):
                w = w0 * (1.0 - 0.6 * k / n)
                (ya, za), (yb, zb) = pts[k], pts[k + 1]
                q = [(x0 - w, ya, za), (x0 + w, ya, za), (x0 + w * 0.85, yb, zb), (x0 - w * 0.85, yb, zb)]
                TW.opoly(g, q, "wk_oil", np.array([0.0, (ya + yb) / 2, (za + zb) / 2 - zc]))
            TW.ico(g, (x0, pts[-1][0], pts[-1][1] - 0.04), w0 * 0.55, "wk_oil", squash=1.3)
    return g


@part("veh_load_cement", origin="as veh_cement_hopper; draw at the hopper's transform when it carries cement")
def load_cement():
    """The hopper's load mark: pale grey powder heaped at its open roof hatch."""
    g = C.Geo()
    import engines3 as E3
    box(g, -2.8, -0.3, E3.HOPPER_TOP - 0.02, 2.8, 0.3, E3.HOPPER_TOP + 0.01, "wk_dark")          # the hatch open
    AG.mound(g, -2.7, -0.55, 2.7, 0.55, 0.32, "gd_cement", 501, cell=0.2, run=0.35, z0=E3.HOPPER_TOP + 0.01, tone_a=0.1)
    for x in (-3.3, 3.3):                                                                     # spilt powder on the end platforms
        AG.mound(g, x - 0.15, -0.5, x + 0.15, 0.5, 0.06, "gd_cement", 502 + int(x), cell=0.1, run=0.1, z0=3.36, tone_a=0.1)
    return g


PZ = WK.PZ
GD_PLAT = "the platform tile's centre on the formation, +X along the station; authored on the front-left half (_r mirrored)"


def goods_oil(size):
    g = C.Geo()
    rng = np.random.default_rng(520 + size)
    spots = {1: [(1.2, 4.4)], 2: [(1.2, 4.0), (3.2, 4.0)], 3: [(1.2, 3.8), (3.2, 3.8), (1.2, 5.8)]}[size]
    for (x, y) in spots:
        drum_stack(g, x, y, 3, 3, 1, "gd_drum_k", None, rng, z0=PZ)
    if size == 3:
        for k in range(3):
            drum(g, 3.0 + k * 0.62, 6.2, PZ, "gd_drum_k", lying=True, yaw=math.pi / 2)
    return g


def goods_cement(size):
    g = C.Geo()
    rng = np.random.default_rng(530 + size)
    spots = {1: [(1.4, 4.6, 5)], 2: [(1.4, 4.2, 7), (2.9, 4.2, 5), (1.4, 5.6, 4)], 3: [(1.4, 3.9, 9), (2.9, 3.9, 8), (4.0, 3.9, 6), (1.4, 5.3, 7), (2.9, 5.3, 9),
                                                                                     (2.2, 6.6, 5)]}[size]
    for (x, y, n) in spots:
        sack_pallet(g, x, y, n, rng, z0=PZ)
    return g


def goods_diesel(size):
    g = C.Geo()
    rng = np.random.default_rng(540 + size)
    spots = {1: [(1.2, 4.4)], 2: [(1.2, 4.0), (3.2, 4.0)], 3: [(1.2, 3.8), (3.2, 3.8), (1.2, 5.8)]}[size]
    for (x, y) in spots:
        drum_stack(g, x, y, 3, 3, 1, "gd_drum_r", "gd_cream", rng, z0=PZ)
    return g


for _s in (1, 2, 3):
    for _k, _fn in (("oil", goods_oil), ("cement", goods_cement), ("diesel", goods_diesel)):
        AG.PARTS[f"st_goods_{_k}_{_s}_l"] = (lambda s=_s, fn=_fn: fn(s))
        AG.PARTS[f"st_goods_{_k}_{_s}_r"] = (lambda s=_s, fn=_fn: WK.mirror(fn(s)))
        META[f"st_goods_{_k}_{_s}_l"] = META[f"st_goods_{_k}_{_s}_r"] = {"origin": GD_PLAT}


def crane_load(kind):
    g = C.Geo()
    rng = np.random.default_rng(560 + len(kind))
    AG.sling(g, 0.5, 0.7)
    for s in (-1, 1):
        bar(g, (0, 0, 0), (0, s * 0.5, -0.7), 0.035, 0.035, "wk_iron")
    if kind == "oil":
        box(g, -0.6, -0.6, -1.55, 0.6, 0.6, -1.45, "wk_sticker")
        for i in range(2):
            for j in range(2):
                drum(g, -0.3 + i * 0.6, -0.3 + j * 0.6, -1.45, "gd_drum_k", None)
    else:
        sack_pallet(g, 0.0, 0.0, 5, rng, z0=-1.55, scale=0.9)
    for x in (-0.5, 0.5):
        box(g, x - 0.03, -0.62, -1.57, x + 0.03, 0.62, -1.4, "wk_iron", bottom=True)
    return g


for _k in ("oil", "cement"):
    AG.PARTS[f"wk_crane_load_{_k}"] = (lambda k=_k: crane_load(k))
    META[f"wk_crane_load_{_k}"] = {"origin": "the hook's point (its top): draw it 0.6 m under the hook's pivot"}


@part("gd_oil", origin=WK.GD_ORIGIN)
def gd_oil():
    """Oil: a black drum on the plinth with a glossy drop beside it."""
    g = C.Geo()
    WK.plinth(g)
    drum(g, -0.1, 0.05, 0.12, "gd_drum_k", r=0.4, h=1.0)
    TW.ico(g, (0.42, -0.35, 0.34), 0.13, "wk_oil", squash=1.0)
    g.lathe([(0.0, 0.2), (0.1, 0.27), (0.04, 0.42), (0.0, 0.48)], "wk_oil", axis="z", center=(0.42, -0.35, 0), n=10)
    TW.opoly(g, [(0.42 + 0.22 * math.cos(a), -0.35 + 0.16 * math.sin(a), 0.125) for a in np.linspace(0, 2 * math.pi, 10, endpoint=False)], "wk_oil", UP)
    return g


@part("gd_diesel", origin=WK.GD_ORIGIN)
def gd_diesel():
    """Diesel: a dusty red fuel can with a cream band, its spout and handle."""
    g = C.Geo()
    WK.plinth(g)
    can(g, 0.0, 0.0, 0.12, 1.0)
    return g


def can(g, x, y, z, s):
    """A jerrycan-like fuel can of our own: a flat upright can with a cream band, a three-bar handle and a spout."""
    w, d, h = 0.62 * s, 0.3 * s, 0.82 * s
    g.box((x, y, z + h / 2), (w, d, h), "gd_drum_r")
    for e in (-1, 1):
        g.box((x, y + e * (d / 2 + 0.005), z + h * 0.45), (w * 0.8, 0.01, h * 0.55), "gd_drum_r", col=(0.86, 0.86, 0.86))
    g.box((x, y, z + h * 0.58), (w + 0.01, d + 0.01, h * 0.12), "gd_cream")
    for k in range(3):
        g.box((x - w * 0.3 + k * w * 0.3, y, z + h + 0.06 * s), (0.06 * s, 0.08 * s, 0.12 * s), "gd_drum_r")
    g.box((x, y, z + h + 0.14 * s), (w * 0.75, 0.08 * s, 0.04 * s), "gd_drum_r")
    g.cylinder((x + w * 0.38, y, z + h), (x + w * 0.5, y, z + h + 0.12 * s), 0.05 * s, "wk_iron", n=8)


@part("gd_cement", origin=WK.GD_ORIGIN)
def gd_cement():
    """Cement: three pale grey paper sacks, two lying and one leaning on them."""
    g = C.Geo()
    WK.plinth(g)
    rng = np.random.default_rng(611)
    for (x, y, yaw) in ((-0.2, -0.22, 0.1), (0.15, 0.2, -0.2)):
        TW.ico(g, (x, y, 0.27), 0.35, "gd_sack", col=tone(rng, 0.05), squash=0.42, rng=rng, jitter=0.05, sub=1)
    TW.ico(g, (0.05, 0.0, 0.52), 0.3, "gd_sack", col=tone(rng, 0.05), squash=0.45, rng=rng, jitter=0.05, sub=1)
    return g


@part("gd_electricity", origin=WK.GD_ORIGIN)
def gd_electricity():
    """Electricity, for the locked node beyond the fourth age's gate: a small lattice catenary mast with its arm, an
    insulator string and the contact wire, on the plinth."""
    g = C.Geo()
    WK.plinth(g)
    h = 1.45
    for sx in (-0.08, 0.08):
        for sy in (-0.08, 0.08):
            g.cylinder((-0.3 + sx, sy, 0.12), (-0.3 + sx * 0.6, sy * 0.6, 0.12 + h), 0.018, "wk_pipe_g", n=6)
    for k in range(8):
        z0, z1 = 0.12 + h * k / 8, 0.12 + h * (k + 1) / 8
        bar(g, (-0.38, -0.08, z0), (-0.22, 0.08, z1), 0.012, 0.012, "wk_pipe_g")
        bar(g, (-0.22, -0.08, z0), (-0.38, 0.08, z1), 0.012, 0.012, "wk_pipe_g")
    bar(g, (-0.3, 0.0, 0.12 + h - 0.1), (0.55, 0.0, 0.12 + h - 0.05), 0.04, 0.05, "wk_pipe_g")
    bar(g, (-0.3, 0.0, 0.12 + h - 0.45), (0.45, 0.0, 0.12 + h - 0.1), 0.025, 0.025, "wk_pipe_g")
    for k in range(4):
        TW.ico(g, (0.45, 0.0, 0.12 + h - 0.15 - k * 0.07), 0.04, "gd_drum_r")
    g.cylinder((0.45, -0.75, 0.12 + h - 0.42), (0.45, 0.75, 0.12 + h - 0.42), 0.012, "wk_iron", n=6)
    return g


def pile_oil(size):
    g = C.Geo()
    rng = np.random.default_rng(620 + size)
    if size == 1:
        drum(g, 0.0, 0.0, 0.0, "gd_drum_k", r=0.26, h=0.78)
    elif size == 2:
        for (x, y) in ((-0.28, -0.2), (0.28, -0.2), (0.0, 0.3)):
            drum(g, x, y, 0.0, "gd_drum_k", r=0.26, h=0.78)
    else:
        for (x, y) in ((-0.55, -0.3), (0.0, -0.3), (0.55, -0.3), (-0.28, 0.25), (0.28, 0.25)):
            drum(g, x, y, 0.0, "gd_drum_k", r=0.26, h=0.78)
        drum(g, 0.0, -0.05, 0.8, "gd_drum_k", r=0.26, h=0.78)
    return g


def pile_diesel(size):
    g = C.Geo()
    if size == 1:
        can(g, 0.0, 0.0, 0.0, 0.8)
    elif size == 2:
        for (x, y) in ((-0.35, -0.1), (0.35, -0.1), (0.0, 0.35)):
            can(g, x, y, 0.0, 0.7)
    else:
        for (x, y) in ((-0.55, -0.35), (0.0, -0.35), (0.55, -0.35), (-0.3, 0.25), (0.3, 0.25)):
            can(g, x, y, 0.0, 0.7)
        can(g, 0.0, -0.05, 0.6, 0.7)
    return g


def pile_cement(size):
    g = C.Geo()
    rng = np.random.default_rng(630 + size)
    if size == 1:
        sack_pallet(g, 0.0, 0.0, 2, rng, scale=0.7)
    elif size == 2:
        sack_pallet(g, 0.0, 0.0, 5, rng, scale=0.75)
    else:
        sack_pallet(g, -0.35, 0.0, 7, rng, scale=0.7)
        sack_pallet(g, 0.45, 0.15, 5, rng, scale=0.7)
    return g


for _s in (1, 2, 3):
    for _k, _fn in (("oil", pile_oil), ("diesel", pile_diesel), ("cement", pile_cement)):
        AG.PARTS[f"gd_pile_{_k}_{_s}"] = (lambda s=_s, fn=_fn: fn(s))
        META[f"gd_pile_{_k}_{_s}"] = {"origin": IR.PILE_ORIGIN}


# ------------------------------------------------------------------ export and review

MINE = [k for k in AG.PARTS if k not in _before]


def export_all(only=None):
    for name in MINE:
        if only and not any(name.startswith(o) for o in only.split(",")):
            continue
        g = AG.PARTS[name]()
        C.export_asset(g.to_object(name), name, dict(META.get(name, {})))


def review_works():
    """The three works side by side with a siding, from the game camera and from straight above."""
    import review as R
    out = os.path.join(C.OUT, "age3")
    C.clear_scene()
    AG._cache.clear()
    WK._cache.clear()
    R.ground(-16, -10, 36, 24, lambda px, py: 0)
    put = AG.put
    put("wk_oilwell", -8.0 * T, 0.0)
    put("wk_oilwell_oil_3", -8.0 * T, 0.0)
    for (x, y) in JACKS:
        put("wk_oilwell_beam", -8.0 * T + x, y, BEAM_Z, pitch=math.radians(8.0))
    put("wk_refinery", 0.0, 0.5 * T)
    put("wk_refinery_oil_3", 0.0, 0.5 * T)
    put("wk_refinery_diesel_3", 0.0, 0.5 * T)
    put("wk_cementworks", 8.0 * T, 1.0 * T)
    for f in ("clay_3", "coal_3", "cement_3"):
        put(f"wk_cementworks_{f}", 8.0 * T, 1.0 * T)
    m = (CW_DRUM_A + CW_DRUM_B) / 2
    put("wk_cementworks_drum", 8.0 * T + m[0], 1.0 * T + m[1], m[2])
    R.place(R.layout([[(x, -1.5) for x in range(-12, 14)]], lambda px, py: 0))
    C.review_world(sun_el=38.0, sun_az=140.0)
    shots = [("works3_40", (0.0, 0.5 * T, 0.0), 40 * T, -45.0), ("works3_12", (0.0, 0.5 * T, 4.0), 12 * T, -30.0),
             ("oilwell_6", (-8.0 * T, 0.0, 2.0), 4.5 * T, -30.0), ("refinery_6", (0.0, 0.5 * T, 6.0), 7.0 * T, -30.0),
             ("cement_6", (8.0 * T, 1.0 * T, 6.0), 7.0 * T, -30.0)]
    AG.shoot(out, shots)
    import bpy
    cam = bpy.context.scene.camera
    for name, tgt, w in (("works3_top", (0.0, 0.5 * T, 0.0), 26 * T), ("oilwell_top", (-8.0 * T, 0.0, 0.0), 3.0 * T)):
        C.game_camera(tgt, w, tilt=88.0, yaw=-90.0, lens=AG.LENS)
        C.render_still(os.path.join(out, name + ".jpg"), samples=32, label="s3-art")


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
