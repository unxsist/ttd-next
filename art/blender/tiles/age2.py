"""The second age's works (step 3, the notes of step 3-second-age section 13; contract in the notes of step 3):
the clay pit, the brickworks and the steelworks, their fill levels and moving parts, clay, bricks and steel on a
wagon, a platform, a crane hook, in the tray and on the pictures' plinth.

Pivots and points follow the first age's contract (the notes of step 2b-assets): a works at the centre of its footprint
on the ground; a source's open side +X; a placed works takes its inputs at -X, gives at +X and has its loading bank
along -Y. Sliding parts in place in their works' frame; turning parts on their own pivot.

The look: the first age was timber, plaster, plain brick and red oxide. The second age is later and richer: dressed
brick with stone sills and string courses, a square chimney, steel frames painted grey-blue, galvanised sheeting,
clerestories. The steelworks must never read as another ironworks: grey-blue steel and sheeting, not brick.

Usage: bl.sh <label> art/blender/tiles/age2.py [export] [review=works,claypit,brick,steel,goods] [only=<prefix,...>]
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
import age as AG  # noqa: E402
import iron as IR  # noqa: E402
import station as STN  # noqa: E402,F401  (registers the station kit's slots: st_brick, st_slate are textured in the game)

T = C.TILE
UP = np.array([0.0, 0.0, 1.0])
box, cyl, bar = TW.box, TW.cyl, TW.bar
tone, warm = WK.tone, WK.warm
_before = set(AG.PARTS)
part = AG.part
META = AG.META

# Registered at import (a slot made later exports flat). Metal stays at 0.15 or less: metal slots go black in the game.
C.PALETTE.update({
    "wk_clay": ((0.57, 0.55, 0.50), 0.95, 0.0),          # pale grey-ochre clay: the pit's faces, heaps, loads
    "wk_puddle": ((0.28, 0.31, 0.31), 0.14, 0.0),
    "wk_pond": ((0.20, 0.27, 0.29), 0.05, 0.0),
    "wk_spoil_pale": ((0.74, 0.72, 0.66), 0.95, 0.0),   # third pass: the clay pit's spoil heap, pale grey         # the clay pit's pond: dark, smooth, so it catches the sky and the sun        # rainwater in the pit's floor: small, so its glints read as wet
    "gd_greenbrick": ((0.82, 0.73, 0.60), 0.92, 0.0),    # unfired bricks drying on the racks: pale buff
    "wk_kilntile": ((0.62, 0.30, 0.20), 0.85, 0.0),      # third pass: the kiln's roof in red clay tile, seen from above
    "wk_girder": ((0.33, 0.38, 0.45), 0.58, 0.1),        # steelwork painted grey-blue: frames, gantry, chimneys
    "wk_sheet": ((0.60, 0.61, 0.62), 0.62, 0.05),
    "wk_sheet_roof": ((0.26, 0.30, 0.36), 0.62, 0.05),
    "st_hall_glass": ((0.78, 0.83, 0.84), 0.5, 0.0),      # as halls2.py: glazing seen from outside (opaque in the game)    # the sheeted roofs: darker than the walls, so the shed has a lid        # galvanised corrugated sheeting, walls and roof
    "gd_steel": ((0.35, 0.38, 0.43), 0.48, 0.12),        # rolled steel: girders and rails, darker and bluer than iron bars
})

# ------------------------------------------------------------------ small parts shared by the three works


def bank(g, x0, x1, by0=-23.7, by1=-20.4, bh=1.1, ramp=3.0):
    """The loading bank along -Y: stone faced, a dressed edge, a plank top, ramps at both ends (as the ironworks')."""
    box(g, x0, by0, -0.4, x1, by1, bh - 0.1, "tw_stone")
    box(g, x0, by0 - 0.06, bh - 0.12, x1, by1, bh, "tw_dressing")
    box(g, x0, by0 + 0.6, bh, x1, by1, bh + 0.02, "rd_plank")
    for x, s in ((x0, -1), (x1, 1)):
        TW.opoly(g, [(x, by0, bh), (x, by1, bh), (x + s * ramp, by1, 0.0), (x + s * ramp, by0, 0.0)], "tw_stone", np.array([s, 0, 1.0]))
        TW.opoly(g, [(x, by0, bh), (x + s * ramp, by0, 0.0), (x, by0, 0.0)], "tw_stone", np.array([0, -1, 0.0]))
        TW.opoly(g, [(x, by1, bh), (x + s * ramp, by1, 0.0), (x, by1, 0.0)], "tw_stone", np.array([0, 1, 0.0]))
    return bh


def square_chimney(g, cx, cy, z0, top, w0=2.4, w1=1.7, slot="st_brick", bands=(), cap="tw_dressing"):
    """A tall square brick chimney, tapering, on a plinth with a stone string course, an oversailing corbelled cap with
    a stone coping, iron bands; the landmark of a brickworks (one, never round)."""
    box(g, cx - w0 / 2 - 0.35, cy - w0 / 2 - 0.35, z0 - 0.3, cx + w0 / 2 + 0.35, cy + w0 / 2 + 0.35, z0 + 3.2, slot)
    box(g, cx - w0 / 2 - 0.45, cy - w0 / 2 - 0.45, z0 + 3.2, cx + w0 / 2 + 0.45, cy + w0 / 2 + 0.45, z0 + 3.5, "tw_dressing")
    zb, zt = z0 + 3.5, top - 1.4
    ring = lambda w, z: [np.array([cx + sx * w / 2, cy + sy * w / 2, z]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    g.prism(ring(w0, zb), ring(w1, zt), slot, cap_lo=False, cap_hi=False)
    wt = lambda z: w0 + (w1 - w0) * (z - zb) / (zt - zb)
    for z in bands:                                         # iron bands round the shaft
        w = wt(z) + 0.06
        g.prism(ring(w, z), ring(w, z + 0.16), "wk_iron", cap_lo=False, cap_hi=False)
    # the cap: two corbelled courses, a plain frieze, a stone coping, the dark flue
    w = w1
    for (z_a, z_b, dw, sl) in ((zt, zt + 0.25, 0.18, slot), (zt + 0.25, zt + 0.5, 0.36, slot), (zt + 0.5, top - 0.25, 0.3, "st_brick_dark"),
                               (top - 0.25, top, 0.46, cap)):
        box(g, cx - (w + dw) / 2, cy - (w + dw) / 2, z_a, cx + (w + dw) / 2, cy + (w + dw) / 2, z_b, sl)
    box(g, cx - w / 2 + 0.25, cy - w / 2 + 0.25, top - 0.6, cx + w / 2 - 0.25, cy + w / 2 - 0.25, top + 0.01, "wk_dark")
    return [cx, cy, top]


def corrugated(w, s0, s1, z0, z1, slot="wk_sheet", pitch=1.0, rng=None, d=0.0):
    """Sheeting on a wall: sheets a metre wide, each its own tone, a rib at each lap that catches the light."""
    rng = rng or np.random.default_rng(int(abs(s0 * 7 + z0 * 3)) + 2)
    n = max(1, int(round((s1 - s0) / pitch)))
    for k in range(n):
        a, b = s0 + (s1 - s0) * k / n, s0 + (s1 - s0) * (k + 1) / n
        t = float(rng.uniform(0.9, 1.07))
        w.face(a, z0, b, z1, slot, d=d, col=(t, t, t * 1.01))
        w.rect(b - 0.05, z0, b + 0.05, z1, d, d + 0.05, slot, col=(t * 1.08, t * 1.08, t * 1.08), sides=True)


def i_beam(g, p0, p1, h, w, slot="gd_steel", col=(1, 1, 1), web=0.06, flange=0.05, up=None):
    """An I-section from p0 to p1 lying on its bottom flange (or `up` as its web's direction)."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    ax = (p1 - p0) / np.linalg.norm(p1 - p0)
    upv = np.asarray(up if up is not None else UP, float)
    side = np.cross(upv, ax)
    side /= np.linalg.norm(side)
    upv = np.cross(ax, side)
    ln = float(np.linalg.norm(p1 - p0))
    mid = (p0 + p1) / 2
    for zc, sz in ((flange / 2, (ln, w, flange)), (h - flange / 2, (ln, w, flange)), (h / 2, (ln, web, h - 2 * flange))):
        g.box((0, 0, 0), sz, slot, xf=lambda q, zc=zc: mid + q[0] * ax + q[1] * side + (q[2] + zc) * upv, col=col, bottom=True)


def lamp_row(g, pts, h=3.8):
    for x, y in pts:
        TW.street_lamp(g, x, y, h=h)


# ================================================================== the clay pit (2 x 2, a source)

PIT_C = (-4.2, 0.0)                    # the pit's centre (second pass: the hollow takes most of the footprint)
PIT_HALF = (11.6, 15.7)                # its outline: a rounded rectangle at ground level, x -15.8 .. 7.4
PIT_R = 6.0
# (inward distance from the outline, height): a narrow grassed outer bank, the rim, four broad stepped terraces of
# clay (a face 0.45 m across, a bench 1.2 m), the floor. The ground cannot be dug: the hollow is a raised rim
PIT_PROFILE = [(0.0, 0.0), (0.9, 3.1), (1.3, 3.12), (1.75, 2.38), (2.95, 2.34), (3.4, 1.62), (4.6, 1.58), (5.05, 0.86), (6.25, 0.82), (6.7, 0.14)]
POND = (-4.0, 3.6, 3.4, 5.0)           # the pond in the bottom: centre x, y, half sizes
CP_STAGE = (8.6, 15.3, -9.8, 1.4)      # the loading stage on posts at the +X edge: x0, x1, y0, y1
CP_DECK = 4.6
CP_HEAP = (7.8, 4.4, 14.8, 15.3)       # the clay heap on the ground by the stage, under the crane's reach (second pass: was x 2.4 .. 12.4)
CP_SMOKE = (12.6, -13.4, 5.2)          # the drum shed's stove pipe
CP_CRANE = (13.4, 12.6, 0.0)
CP_DRUM = (10.6, -12.9, 2.7)           # the winding drum's axle, along X (third pass: in the open on its frame, larger)
INC_Y = -4.2                           # the incline's centre line
INC_FOOT = np.array([-9.0, INC_Y, 0.14])
INC_HEAD = np.array([8.6, INC_Y, CP_DECK])
TUB_FOOT = INC_FOOT + np.array([1.2, 0.0, 0.0])


def pit_sdf(x, y):
    """Signed distance inside the pit's outline (positive inside), a gentle wobble so it is dug, not drawn."""
    cx, cy = PIT_C
    hx, hy = PIT_HALF
    qx, qy = abs(x - cx) - (hx - PIT_R), abs(y - cy) - (hy - PIT_R)
    out = math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - PIT_R
    return -out


def prof_h(d):
    if d <= 0:
        return 0.0
    for (d0, h0), (d1, h1) in zip(PIT_PROFILE[:-1], PIT_PROFILE[1:]):
        if d <= d1:
            return h0 + (h1 - h0) * (d - d0) / (d1 - d0)
    return PIT_PROFILE[-1][1]


def pit_h(x, y):
    return prof_h(pit_sdf(x, y))


def rr_point(cx, cy, hx, hy, r, t):
    """A point on a rounded rectangle by its angle t (radians), as a ray from the centre would meet it."""
    dx, dy = math.cos(t), math.sin(t)
    # march along the ray to the outline (the outline is convex: a bisection is enough)
    lo, hi = 0.0, math.hypot(hx, hy) + 1.0
    for _ in range(30):
        m = (lo + hi) / 2
        x, y = m * dx, m * dy
        qx, qy = abs(x) - (hx - r), abs(y) - (hy - r)
        out = math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - r
        if out > 0:
            hi = m
        else:
            lo = m
    return cx + lo * dx, cy + lo * dy


def clay_pit_bowl(g, rng):
    """The pit: rings of the rounded outline shrunk step by step, joined; strata in tones; a floor with puddles."""
    cx, cy = PIT_C
    hx, hy = PIT_HALF
    N = 120
    ts = [2 * math.pi * k / N for k in range(N)]
    wob = [0.28 * math.sin(3 * t + 0.7) + 0.2 * math.sin(7 * t + 2.1) + float(rng.uniform(-0.08, 0.08)) for t in ts]
    # third pass: an irregular, rounded outline (never a square from above): every ring scaled in and out round the
    # centre by the same slow wave, the north-west corner pulled in for the spoil heap
    shape = [0.87 + 0.08 * math.sin(2 * t + 0.8) + 0.06 * math.sin(3 * t + 2.4) + 0.03 * math.sin(5 * t + 2.0) for t in ts]
    rings = []
    for (d, h) in PIT_PROFILE:
        ring = []
        for k, t in enumerate(ts):
            dd = d + (wob[k] * min(1.0, d / 1.5) if d > 0 else 0.0)
            x, y = rr_point(cx, cy, max(hx - dd, 0.5), max(hy - dd, 0.5), max(PIT_R - dd, 0.6), t)
            x, y = cx + (x - cx) * shape[k], cy + (y - cy) * shape[k]
            x = min(max(x, -15.8), 15.8)
            y = min(max(y, -15.8), 15.8)
            jit = float(rng.uniform(-0.06, 0.06)) if 0 < d < PIT_PROFILE[-1][0] else 0.0
            ring.append(g.vert((x, y, h + jit if d > 0 else -0.25)))
        rings.append(ring)
    for i in range(len(rings) - 1):
        (d0, h0), (d1, h1) = PIT_PROFILE[i], PIT_PROFILE[i + 1]
        face = abs(h1 - h0) > 0.3
        for k in range(N):
            k2 = (k + 1) % N
            q = [rings[i][k], rings[i][k2], rings[i + 1][k2], rings[i + 1][k]]
            if i == 0:                                       # the outer bank: grassed over, the land's own grass
                g.face(q, "land", col=C.GRASS_VC)
                continue
            if i == 1:                                       # the rim: trodden turf at the lip
                g.face(q, "land", col=tuple(c * 0.92 for c in C.GRASS_VC))
                continue
            # third pass: the steps read from above: every bench pale, every face clearly darker
            t = float(rng.uniform(0.94, 1.0))
            if face:
                t *= 0.56
                g.face(q, "wk_clay", col=(t * 1.02, t, t * 0.96))
            else:
                g.face(q, "wk_clay", col=(t * 1.0, t * 0.99, t * 0.95))
    # the floor: a fan from the innermost ring's centre, damp and darker
    hf = PIT_PROFILE[-1][1]
    mid = g.vert((cx + 0.3, cy, hf))
    for k in range(N):
        g.face([rings[-1][k], rings[-1][(k + 1) % N], mid], "wk_clay", col=(0.74, 0.72, 0.69))
    for k in range(9):                                       # damp and trodden patches: darker, ragged
        px, py, r = float(rng.uniform(-10.0, -4.2)), float(rng.uniform(-9.0, 9.0)), float(rng.uniform(0.8, 1.8))
        t = float(rng.uniform(0.6, 0.72))
        TW.opoly(g, [(px + r * float(rng.uniform(0.6, 1.2)) * math.cos(a), py + r * float(rng.uniform(0.6, 1.2)) * math.sin(a), hf + 0.012)
                     for a in np.linspace(0, 2 * math.pi, 9, endpoint=False)], "wk_clay", UP, col=(t, t * 0.98, t * 0.96))
    # the pond in the bottom: rainwater over most of the floor's far half, a darker damp margin, reeds at one end
    px, py, hx, hy = POND
    ring = []
    for k in range(28):
        a = 2 * math.pi * k / 28
        wob = 1.0 + 0.08 * math.sin(3 * a + 0.4) + 0.05 * math.sin(7 * a)
        ring.append((px + hx * wob * math.cos(a), py + hy * wob * math.sin(a)))
    TW.opoly(g, [(x + (px - x) * -0.12, y + (py - y) * -0.12, hf + 0.012) for x, y in ring], "wk_clay", UP, col=(0.55, 0.53, 0.5))
    TW.opoly(g, [(x, y, hf + 0.03) for x, y in ring], "wk_pond", UP)
    for k in range(14):
        a = float(rng.uniform(-0.6, 0.6)) + math.pi / 2
        rx, ry = px + hx * 0.95 * math.cos(a), py + hy * 0.97 * math.sin(a)
        for j in range(4):
            bx, by = rx + float(rng.uniform(-0.3, 0.3)), ry + float(rng.uniform(-0.3, 0.3))
            bar(g, (bx, by, hf), (bx + float(rng.uniform(-0.1, 0.1)), by + float(rng.uniform(-0.1, 0.1)), hf + float(rng.uniform(0.6, 1.1))), 0.03, 0.03,
                "tw_hedge")
    for (qx, qy, r) in ((-1.5, -9.5, 0.8), (-7.5, -7.0, 0.6)):           # two puddles on the near side
        pts = [(qx + r * float(rng.uniform(0.7, 1.15)) * math.cos(a) * 1.3, qy + r * float(rng.uniform(0.7, 1.15)) * math.sin(a), hf + 0.025)
               for a in np.linspace(0, 2 * math.pi, 10, endpoint=False)]
        TW.opoly(g, pts, "wk_puddle", UP)
    # cut clay in the floor: a few spits of fresh face, blocks lying ready, a spade stuck in
    for k in range(10):
        x, y = float(rng.uniform(-8.6, 0.2)), float(rng.uniform(-8.5, -1.0))
        if abs(y - INC_Y) < 1.4:
            continue
        s = float(rng.uniform(0.3, 0.5))
        g.box((x, y, hf + s * 0.35), (s * 1.4, s, s * 0.7), "wk_clay", yaw=float(rng.uniform(0, 3)), col=tone(rng, 0.1))
    return hf


def incline(g, rng):
    """The tub incline: a timber trestle from the pit floor up over the bank to the loading stage, two light rails on it,
    a rope down the middle; a tub way on the floor to where the men dig."""
    ln = float(np.linalg.norm(INC_HEAD - INC_FOOT))
    u = (INC_HEAD - INC_FOOT) / ln
    Y = np.array([0.0, 1.0, 0.0])
    P = lambda s, e, z=0.0: INC_FOOT + u * s + Y * e + UP * z
    # the deck and its stringers
    for e in (-0.75, 0.75):
        bar(g, P(0.3, e, -0.25), P(ln, e, -0.25), 0.22, 0.3, "tw_timber")
        bar(g, P(0.0, e * 0.4, 0.02), P(ln, e * 0.4, 0.02), 0.06, 0.08, "wk_iron")
    for s in np.arange(0.4, ln, 0.6):
        bar(g, P(s, -0.85, -0.06), P(s, 0.85, -0.06), 0.16, 0.08, "tk_sleeper", col=tone(rng, 0.12))
    bar(g, P(0.6, 0.0, 0.08), P(ln, 0.0, 0.08), 0.03, 0.03, "vh_rope")
    for s in np.arange(1.0, ln - 0.5, 2.2):                      # rollers for the rope
        p = P(s, 0, 0.05)
        g.cylinder(tuple(p - Y * 0.18), tuple(p + Y * 0.18), 0.06, "wk_iron", n=6)
    # bents down to the ground where the deck is high enough over it
    for s in np.arange(1.6, ln - 0.6, 2.4):
        top = P(s, 0, -0.4)
        gz = pit_h(top[0], top[1] - 1.0) if top[0] < 2.2 else 0.0
        if top[2] - gz < 0.5:
            continue
        for e in (-0.95, 0.95):
            box(g, top[0] - 0.13, top[1] + e - 0.13, gz - 0.2, top[0] + 0.13, top[1] + e + 0.13, top[2], "tw_timber", col=tone(rng, 0.1))
        box(g, top[0] - 0.14, top[1] - 1.15, top[2] - 0.25, top[0] + 0.14, top[1] + 1.15, top[2], "tw_timber")
        if top[2] - gz > 2.0:
            bar(g, (top[0], top[1] - 0.95, gz + 0.3), (top[0], top[1] + 0.95, top[2] - 0.4), 0.08, 0.18, "tw_timber")
    # the tub way on the floor from the foot to the face being dug (south), two tubs on it
    x = INC_FOOT[0] + 0.6
    for e in (-0.3, 0.3):
        box(g, x + e - 0.03, -8.6, 0.14, x + e + 0.03, INC_Y - 0.4, 0.22, "wk_iron", bottom=True)
    for y in np.arange(-8.4, INC_Y - 0.4, 0.8):
        box(g, x - 0.55, y - 0.09, 0.1, x + 0.55, y + 0.09, 0.16, "tk_sleeper", col=tone(rng, 0.12))
    AG.tub(g, x, -7.6, 0.2, rng=rng, along="y")
    AG.tub(g, x, -6.0, 0.2, load="wk_clay", rng=rng, along="y")
    return ln, u


def stage(g, rng):
    """The loading stage at the +X edge: a timber deck on posts, a boarded hopper on it with two chutes over the edge,
    a railing, a chute down to the heap at its +Y end."""
    x0, x1, y0, y1 = CP_STAGE
    fl = CP_DECK
    xs = np.linspace(x0 + 0.2, x1 - 0.2, 4)
    ys = np.linspace(y0 + 0.2, y1 - 0.2, 5)
    for x in xs:
        for y in ys:
            box(g, x - 0.17, y - 0.17, -0.2, x + 0.17, y + 0.17, fl, "tw_timber", col=tone(rng, 0.1))
            box(g, x - 0.4, y - 0.4, -0.3, x + 0.4, y + 0.4, 0.2, "tw_stone")
    for x in (xs[0], xs[-1]):
        for ya, yb in zip(ys[:-1], ys[1:]):
            bar(g, (x, ya, 0.4), (x, yb, fl - 0.5), 0.1, 0.2, "tw_timber")
    for y in ys:
        bar(g, (xs[0], y, 0.4), (xs[-1], y, fl - 0.5), 0.1, 0.2, "tw_timber")
    box(g, x0 - 0.1, y0 - 0.1, fl - 0.3, x1 + 0.1, y1 + 0.1, fl, "rd_plank")
    # the hopper: a boarded box on the deck's outer half, open on top, sloping to the chutes
    hx0, hx1, hy0, hy1, top = 11.2, 15.2, -8.6, 0.4, fl + 1.7
    for k in range(6):
        z0, z1 = fl + k * (top - fl) / 6, fl + (k + 1) * (top - fl) / 6 - 0.02
        c = tone(rng, 0.12)
        box(g, hx0, hy0, z0, hx1, hy0 + 0.1, z1, "tw_board", col=c, bottom=True)
        box(g, hx0, hy1 - 0.1, z0, hx1, hy1, z1, "tw_board", col=c, bottom=True)
        box(g, hx0, hy0, z0, hx0 + 0.1, hy1, z1, "tw_board", col=c, bottom=True)
        box(g, hx1 - 0.1, hy0, z0, hx1, hy1, z1, "tw_board", col=c, bottom=True)
    for x in (hx0, hx1):
        for y in (hy0, (hy0 + hy1) / 2, hy1):
            box(g, x - 0.12, y - 0.12, fl, x + 0.12, y + 0.12, top + 0.1, "tw_timber")
    box(g, hx0 + 0.1, hy0 + 0.1, fl + 0.5, hx1 - 0.1, hy1 - 0.1, fl + 0.56, "wk_dark")
    for y in (-6.5, -0.5):                                        # the spouts, as the coal pit's (x 15.8)
        AG.chute(g, x1 + 0.02, y, fl + 0.25, reach=0.5, drop=0.5)
    AG.railing(g, (x0 + 0.1, y0 + 0.1, fl), (x0 + 0.1, INC_Y - 1.1, fl), step=1.4)
    AG.railing(g, (x0 + 0.1, INC_Y + 1.1, fl), (x0 + 0.1, y1 - 0.1, fl), step=1.4)
    AG.railing(g, (x0 + 0.1, y1 - 0.1, fl), (hx0, y1 - 0.1, fl), step=1.4)
    # the chute from the stage's +Y end down to the heap
    bar(g, (10.2, y1, fl + 0.4), (8.0, 6.2, 2.4), 1.1, 0.12, "tw_timber")
    for s in (-1, 1):
        bar(g, (10.2 + s * 0.55, y1, fl + 0.65), (8.0 + s * 0.55, 6.2, 2.65), 0.08, 0.5, "tw_timber")
    for s in (-1, 1):
        box(g, 9.0 + s * 0.6 - 0.1, 3.4 - 0.1, -0.2, 9.0 + s * 0.6 + 0.1, 3.4 + 0.1, 3.4, "tw_timber")
    # a tub tipped at the head of the incline, one waiting
    AG.tub(g, 10.0, INC_Y + 2.0, fl, rng=rng, along="y")
    return fl


def drum_shed(g, rng):
    """The winding engine (third pass: seen from above): a small boarded engine house with a felt roof and a stove pipe,
    and in the open beside it, on a timber frame, the large red winding drum with its rope wound on, the rope running
    to the incline's head."""
    x0, x1, y0, y1, h = 12.4, 15.4, -15.4, -10.6, 3.2
    box(g, x0 - 0.1, y0 - 0.1, -0.3, x1 + 0.1, y1 + 0.1, 0.5, "st_brick")
    ws = TW.walls(g, x0, x1, y0, y1, 0.5, h, "tw_board")
    TW.window(ws["+x"], ws["+x"].L * 0.5, 1.4, 1.0, 1.0, panes=(2, 2), rng=rng)
    TW.door(ws["+y"], ws["+y"].L * 0.5, dw=1.0, dh=2.1, z0=0.5, fan=False)
    cyl(g, (CP_SMOKE[0], CP_SMOKE[1], h - 0.4), (CP_SMOKE[0], CP_SMOKE[1], CP_SMOKE[2] - 0.15), 0.14, "wk_iron", n=8)
    g.cylinder((CP_SMOKE[0], CP_SMOKE[1], CP_SMOKE[2] - 0.18), (CP_SMOKE[0], CP_SMOKE[1], CP_SMOKE[2]), 0.22, "wk_iron", n=8)
    TW.roof(g, x0, x1, y0, y1, h, 30.0, axis="x", ends=("gable", "gable"), over=0.35, og=0.3, slot="wk_felt", ridge="wk_felt", gable_slot="tw_board",
            thick=0.1, gutter=False, rng=rng)
    dx, dy, dz = CP_DRUM
    r = 1.25
    for sx in (-1.55, 1.55):                                     # the frame: two A-trestles carrying the axle
        for e in (-1.2, 1.2):
            bar(g, (dx + sx, dy + e, 0.0), (dx + sx, dy, dz + 0.1), 0.24, 0.24, "tw_timber")
        bar(g, (dx + sx, dy - 0.9, 0.9), (dx + sx, dy + 0.9, 0.9), 0.14, 0.14, "tw_timber")
        box(g, dx + sx - 0.3, dy - 1.5, -0.3, dx + sx + 0.3, dy + 1.5, 0.15, "tw_stone")
    g.lathe([(0.0, -1.3), (r + 0.18, -1.3), (r + 0.18, -1.15), (r, -1.12), (r, 1.12), (r + 0.18, 1.15), (r + 0.18, 1.3), (0.0, 1.3)], "wk_red", axis="x",
            center=(dx, dy, dz), n=20, smooth=False)
    for k in range(7):
        g.lathe([(r + 0.04, -1.0 + k * 0.32), (r + 0.04, -0.86 + k * 0.32)], "vh_rope", axis="x", center=(dx, dy, dz), n=16, cap0=False, cap1=False)
    g.cylinder((dx - 1.8, dy, dz), (dx + 1.8, dy, dz), 0.12, "wk_iron", n=8)
    g.lathe([(0.0, -0.08), (0.9, -0.08), (0.9, 0.08), (0.0, 0.08)], "wk_iron", axis="x", center=(dx + 1.95, dy, dz), n=16, smooth=False)   # the gear wheel
    bar(g, (dx, dy + r * 0.7, dz + r * 0.7), (INC_HEAD[0], INC_Y, INC_HEAD[2] + 0.1), 0.035, 0.035, "vh_rope")


@part("wk_claypit")
def claypit():
    g = C.Geo()
    rng = np.random.default_rng(301)
    # the yard east of the pit: trodden clay, lighter along the ways to the stage and the heap
    way = lambda x, y: max(0.0, 0.5 - abs(y - INC_Y) / 6.0) + (0.25 if x > 9 else 0.0)
    WK.ground_patch(g, 6.6, -15.6, 15.7, 15.6, 303, slot="wk_ground", cell=1.5, rough=0.1, light=way, tint=(1.02, 1.0, 0.95))
    clay_pit_bowl(g, rng)
    incline(g, rng)
    stage(g, rng)
    drum_shed(g, rng)
    # third pass: tubs of clay on the incline, a pale spoil heap at the pit's north-west corner
    d = INC_HEAD - INC_FOOT
    a_ = math.atan2(d[2], d[0])
    ca, sa = math.cos(a_), math.sin(a_)
    for f in (0.18, 0.62, 0.86):
        sub = C.Geo()
        AG.tub(sub, 0.0, 0.0, 0.0, slot="wk_red", load="wk_clay", rng=rng)
        p0 = TUB_FOOT + (INC_HEAD - INC_FOOT - np.array([1.2, 0, 0])) * f
        g.extend(sub, xf=lambda p, p0=p0: p0 + np.array([p[0] * ca - p[2] * sa, p[1], p[0] * sa + p[2] * ca + 0.08]))
    AG.mound(g, -15.7, 9.6, -7.2, 15.7, 2.6, "wk_spoil_pale", 377, cell=0.6, run=2.8, tone_a=0.14, lumps=40, lump_r=(0.12, 0.28))
    AG.tub(g, -8.4, 9.4, 0.6, load="wk_spoil_pale", rng=rng, along="y")
    # the clay heap's stance: sleeper walls at its back (-X) and +Y
    x0, y0, x1, y1 = CP_HEAP
    AG.sleeper_wall(g, (x0 - 0.2, y1 + 0.2), (x1 + 0.1, y1 + 0.2), h=1.0, rng=rng)
    AG.sleeper_wall(g, (x0 - 0.2, y0), (x0 - 0.2, y1 + 0.2), h=1.0, rng=rng)
    # on the benches and the floor: barrows of clay, spades stuck in, planks across a face, a tub waiting
    for (bx, by, bz, yaw) in ((-2.0, -6.8, 0.14, 0.4), (-12.5, 2.0, 1.58, -0.8), (0.6, 9.5, 2.34, 2.0)):
        sub = C.Geo()
        sub.cylinder((0.62, -0.05, 0.22), (0.62, 0.05, 0.22), 0.22, "tw_timber", n=10)
        sub.prism([np.array(p) for p in ((-0.2, -0.3, 0.32), (0.45, -0.28, 0.3), (0.45, 0.28, 0.3), (-0.2, 0.3, 0.32))],
                  [np.array(p) for p in ((-0.4, -0.38, 0.62), (0.55, -0.34, 0.6), (0.55, 0.34, 0.6), (-0.4, 0.38, 0.62))], "tw_board", cap_hi=False)
        AG.mound(sub, -0.36, -0.32, 0.5, 0.32, 0.18, "wk_clay", 41, cell=0.2, run=0.25, z0=0.56)
        for s_ in (-1, 1):
            bar(sub, (-0.3, s_ * 0.3, 0.4), (-1.05, s_ * 0.34, 0.55), 0.05, 0.05, "tw_timber")
            bar(sub, (-0.25, s_ * 0.3, 0.3), (-0.3, s_ * 0.3, 0.0), 0.05, 0.05, "tw_timber")
        g.extend(sub, xf=lambda p, bx=bx, by=by, bz=bz, yaw=yaw: np.array([bx + p[0] * math.cos(yaw) - p[1] * math.sin(yaw), by + p[0] * math.sin(yaw) + p[1] * math.cos(yaw), bz + p[2]]))
    for k, (sx, sy, sz) in enumerate(((-3.0, -7.6, 0.14), (-2.6, -7.9, 0.14), (-12.0, 3.0, 1.58))):
        bar(g, (sx, sy, sz), (sx + 0.12, sy - 0.15, sz + 1.15), 0.04, 0.04, "tw_timber")
        box(g, sx - 0.1, sy - 0.05, sz, sx + 0.1, sy + 0.05, sz + 0.3, "wk_iron")
    WK.plank_stack(g, 10.2, 2.8, 2.4, 0.9, 4, rng, along="y")
    TW.street_lamp(g, 8.0, 2.6, h=3.6)
    TW.street_lamp(g, 15.0, 3.4, h=3.6)
    META["wk_claypit"] = {
        "origin": "the centre of the 2 x 2 footprint on the ground; +X the open side (the loading stage and its chutes)",
        "smoke": [list(CP_SMOKE)], "smoke_name": "wk_claypit.smoke",
        "points": {"smoke": list(CP_SMOKE), "crane": list(CP_CRANE), "tub": AG.r3(TUB_FOOT), "drum": list(CP_DRUM)},
        "parts": {"wk_claypit_tub": {"slides": AG.r3(INC_HEAD - INC_FOOT - np.array([1.2, 0, 0])), "note": "in place at the incline's foot; offset = t x slides"},
                  "crane": {"at": list(CP_CRANE), "out_deg": 0, "rest_deg": 210}}}
    return g


@part("wk_claypit_tub", origin="as wk_claypit (in place, at the incline's foot): slides by t x the sidecar's slides")
def claypit_tub():
    """One tub of clay on the incline, authored at its foot and tilted to the incline's slope."""
    g = C.Geo()
    sub = C.Geo()
    AG.tub(sub, 0.0, 0.0, 0.0, slot="wk_red", load="wk_clay", rng=np.random.default_rng(305))
    d = INC_HEAD - INC_FOOT
    a = math.atan2(d[2], d[0])
    ca, sa = math.cos(a), math.sin(a)
    g.extend(sub, xf=lambda p: TUB_FOOT + np.array([p[0] * ca - p[2] * sa, p[1], p[0] * sa + p[2] * ca + 0.08]))
    return g


META.setdefault("wk_claypit_tub", {})["slides"] = AG.r3(INC_HEAD - INC_FOOT - np.array([1.2, 0, 0]))


def claypit_clay(level):
    """The clay heap at fill level 0 (the empty stance: a smeared floor) .. 4 (full, about 3 m), and clay in the
    stage's hopper from level 2."""
    g = C.Geo()
    x0, y0, x1, y1 = CP_HEAP
    spec = {0: None, 1: (0.45, 0.8, 20), 2: (0.65, 1.5, 40), 3: (0.85, 2.2, 60), 4: (1.0, 2.9, 80)}[level]
    if spec is None:
        WK.ground_patch(g, x0 + 0.1, y0 + 0.4, x1 - 2.0, y1 - 0.1, 331, slot="wk_clay", z=0.04, cell=1.5, rough=0.3, base=0.8)
        return g
    f, h, lumps = spec
    AG.mound(g, x0, y1 - (y1 - y0) * f, x0 + (x1 - x0) * f, y1, h, "wk_clay", 340 + level, cell=0.7, run=h * 1.3, walls=("-x", "+y"), lumps=lumps,
             lump_r=(0.15, 0.32), tone_a=0.18)
    if level >= 2:
        AG.mound(g, 11.32, -8.48, 15.08, 0.28, 0.4 + 0.35 * (level - 2), "wk_clay", 350 + level, cell=0.6, run=0.5, walls=("-x", "+x", "-y", "+y"),
                 z0=CP_DECK + 0.55, tone_a=0.15)
    return g


for _lv in range(5):
    AG.PARTS[f"wk_claypit_clay_{_lv}"] = (lambda lv=_lv: claypit_clay(lv))
    META[f"wk_claypit_clay_{_lv}"] = {"origin": "as wk_claypit (in place)", "level": _lv}


# ================================================================== the brickworks (3 x 3, placed by the player)

BW_KILN = (-13.0, 13.0, -10.2, 0.8)    # x0, x1, y0, y1 of the continuous kiln
BW_CHIM = (0.0, -4.7)
BW_SMOKE = (0.0, -4.7, 28.0)
BW_GLOW = (-1.6, -10.6, 1.0)
BW_CRANE = (19.0, -21.9, 1.1)
BW_CLAY = (-23.0, -19.2, -14.0, -9.0)  # the clay bay (input): x0, y0, x1, y1
BW_YARD = (14.6, -19.4, 23.4, 4.6)     # the brick stacks (output)
BW_MOULD = (-22.6, -15.6, -6.6, 5.4)   # the moulding shed: x0, x1, y0, y1
BW_SHEDS = ((-21.0, 6.0, 7.0, 12.8), (-21.0, 6.0, 15.4, 21.2))
BW_WISPS = tuple((x, -4.7) for x in (-10.0, -6.5, -3.0, 3.0, 6.5, 10.0))    # third pass: the kiln's fire-hole cowls on its ridge


def kiln(g, rng):
    """The continuous kiln: a long low brick block on a stone footing, a row of arched wicket doors along both sides
    (some glowing where the fire is, some bricked up, some open and dark), a stone string course, a slate roof over the
    firing floor with vent louvres along the ridge, and the square chimney rising from its middle."""
    x0, x1, y0, y1 = BW_KILN
    ze = 4.4
    L = x1 - x0
    box(g, x0 - 0.2, y0 - 0.2, -0.4, x1 + 0.2, y1 + 0.2, 0.35, "tw_stone")
    ws = TW.walls(g, x0, x1, y0, y1, 0.35, ze, "st_brick")
    n = 11
    hot = {3, 4, 5}                                              # where the fire is: the wickets glow
    for side in ("-y", "+y"):
        w = ws[side]
        for k in range(n):
            s = 1.2 + k * (L - 2.4) / (n - 1)
            IR.arch_slab(w, s, 0.85, 0.35, 1.75, "tw_dressing", d=0.04)
            if side == "-y" and k in hot:
                IR.arch_slab(w, s, 0.62, 0.35, 1.75, "wk_glow", d=0.07)
            elif k % 3 == 1:                                     # bricked up for the burn: a darker brick infill
                IR.arch_slab(w, s, 0.62, 0.35, 1.75, "st_brick_dark", d=0.07)
            else:
                IR.arch_slab(w, s, 0.62, 0.35, 1.75, "wk_dark", d=0.07)
    for side in ("-x", "+x"):                                    # the ends: a broad arch to the flue, pilasters
        w = ws[side]
        IR.arch_slab(w, w.L / 2, 1.5, 0.35, 2.3, "tw_dressing", d=0.04)
        IR.arch_slab(w, w.L / 2, 1.2, 0.35, 2.3, "wk_dark", d=0.07)
    for side in ("-y", "+y", "-x", "+x"):
        w = ws[side]
        for s in (0.3, w.L - 0.3):
            w.rect(s - 0.3, 0.35, s + 0.3, ze, 0.0, 0.1, "st_brick_dark")
    TW.bands(ws, ("-y", "+y", "-x", "+x"), 2.95, 3.12, "tw_dressing", d=0.06)     # the stone string course
    TW.bands(ws, ("-y", "+y", "-x", "+x"), ze - 0.32, ze - 0.12, "st_brick_dark", d=0.05)
    # small square feed-hole windows in the upper wall, under the eaves
    for side in ("-y", "+y"):
        w = ws[side]
        for k in range(n - 1):
            s = 1.2 + (k + 0.5) * (L - 2.4) / (n - 1)
            w.rect(s - 0.25, 3.45, s + 0.25, 3.85, 0.0, 0.03, "wk_dark")
            w.rect(s - 0.32, 3.38, s + 0.32, 3.45, 0.0, 0.06, "tw_dressing")
    TW.roof(g, x0, x1, y0, y1, ze, 27.0, axis="x", ends=("hip", "hip"), over=0.45, og=0.4, slot="wk_kilntile", ridge="tw_ridge", rng=rng)
    k = math.tan(math.radians(27.0))
    yc = (y0 + y1) / 2
    zt = ze + k * (y1 - y0) / 2
    # third pass: the fire holes along the ridge, the kiln's sign from above: a brick cowl over each chamber, its mouth
    # glowing, a wisp from each (BW_WISPS)
    for (cx_, cy_) in BW_WISPS:
        box(g, cx_ - 0.55, cy_ - 0.55, zt - 0.6, cx_ + 0.55, cy_ + 0.55, zt + 0.75, "st_brick")
        box(g, cx_ - 0.65, cy_ - 0.65, zt + 0.75, cx_ + 0.65, cy_ + 0.65, zt + 0.9, "tw_dressing")
        box(g, cx_ - 0.38, cy_ - 0.38, zt + 0.78, cx_ + 0.38, cy_ + 0.38, zt + 0.92, "wk_glow")
    return ze


def drying_shed(g, x0, x1, y0, y1, rng):
    """An open drying shed: timber posts, a slate roof, and inside long racks (hacks) of pale unfired bricks, set
    open-wise so the air goes through."""
    h = 3.1
    xs = np.arange(x0 + 0.2, x1, 3.0)
    for x in list(xs) + [x1 - 0.2]:
        for y in (y0 + 0.2, y1 - 0.2):
            box(g, x - 0.13, y - 0.13, 0.0, x + 0.13, y + 0.13, h, "tw_timber", col=tone(rng, 0.1))
            box(g, x - 0.25, y - 0.25, -0.2, x + 0.25, y + 0.25, 0.12, "tw_stone")
    for y in (y0 + 0.2, y1 - 0.2):
        box(g, x0, y - 0.15, h - 0.3, x1, y + 0.15, h, "tw_timber")
    box(g, x0 + 0.1, y0 + 0.1, -0.2, x1 - 0.1, y1 - 0.1, 0.06, "wk_ground", col=(0.85, 0.82, 0.78))
    # third pass: an open slatted roof (louvre boards with wide gaps, a ridge board) so the racks show from above
    k = math.tan(math.radians(26.0))
    yc = (y0 + y1) / 2
    hw = (y1 - y0) / 2 + 0.4
    for x in list(xs) + [x1 - 0.2]:
        for sg in (-1, 1):
            bar(g, (x, yc + sg * hw, h - 0.2), (x, yc, h + k * hw), 0.12, 0.16, "tw_timber")
    for sg in (-1, 1):
        for j in range(7):
            f = (j + 0.5) / 7
            yy = yc + sg * hw * (1 - f)
            zz = h + k * hw * f
            box(g, x0 - 0.4, yy - 0.2, zz - 0.04, x1 + 0.4, yy + 0.2, zz + 0.04, "tw_board", col=tone(rng, 0.1))
    box(g, x0 - 0.4, yc - 0.25, h + k * hw - 0.05, x1 + 0.4, yc + 0.25, h + k * hw + 0.1, "tw_timber")
    # the hacks: long rows a brick high at a time, each column of bricks its own tone, a gap every metre for the air
    for y in np.arange(y0 + 1.1, y1 - 0.8, 1.15):
        x = x0 + 0.8
        while x < x1 - 1.0:
            ln = 0.9
            hh = float(rng.uniform(1.0, 1.45))
            for c in range(3):
                t = float(rng.uniform(0.88, 1.06))
                box(g, x + c * ln / 3 + 0.01, y - 0.22, 0.06, x + (c + 1) * ln / 3 - 0.01, y + 0.22, 0.06 + hh, "gd_greenbrick", col=(t, t * 0.98, t * 0.95))
            x += ln + 0.12


def brick_pallet(g, cx, cy, courses, rng, yaw=0.0, top_bricks=True, z0=0.0, scale=1.0):
    """Red bricks on a pallet: courses as bands of tone (each course its own), the top course as single bricks so a
    stack reads as bricks from above."""
    sub = C.Geo()
    S = 1.1 * scale
    for y in (-0.42, 0.0, 0.42):
        sub.box((0, y * S, 0.05), (S, 0.1 * S, 0.1), "wk_sticker")
    sub.box((0, 0, 0.12), (S * 1.02, S * 1.02, 0.04), "wk_sticker", col=(0.85, 0.85, 0.85))
    z = 0.14
    H = 0.09 * scale
    for c in range(courses - (1 if top_bricks else 0)):
        t = float(rng.uniform(0.88, 1.08))
        sub.box((0, 0, z + H / 2), (S * 0.98, S * 0.98, H - 0.008), "gd_brick", col=(t, t * float(rng.uniform(0.92, 1.0)), t * 0.95))
        z += H
    if top_bricks:
        nl, nw = 4, 8
        for i in range(nl):
            for j in range(nw):
                c = warm(rng, 0.16)
                a = -S * 0.49 + (i + 0.5) * S * 0.98 / nl
                b = -S * 0.49 + (j + 0.5) * S * 0.98 / nw
                sub.box((a, b, z + H / 2), (S * 0.98 / nl - 0.014, S * 0.98 / nw - 0.014, H - 0.008), "gd_brick", col=c)
        z += H
    ca, sa = math.cos(yaw), math.sin(yaw)
    g.extend(sub, xf=lambda p: np.array([cx + p[0] * ca - p[1] * sa, cy + p[0] * sa + p[1] * ca, z0 + p[2]]))
    return z0 + z


def mould_shed(g, rng):
    """Where the clay is tempered and moulded: a brick building with a slate roof, its gable to the clay bay, a pug-mill
    house with a stub chimney, a door to the kiln."""
    x0, x1, y0, y1 = BW_MOULD
    h = 4.6
    ws, zf = AG.brick_house(g, x0, x1, y0, y1, h, rng, axis="y", ends=("gable", "gable"), door=("+x", 0.3, 2.2, 2.6), wall="st_brick",
                            roof_slot="st_slate", windows=(("+x", 0.75), ("-x", 0.25), ("-x", 0.7), ("+y", 0.5)), win=(1.2, 1.9))
    TW.window(ws["-y"], ws["-y"].L * 0.5, 1.4, 1.6, 2.0, panes=(3, 3), head="arch", rng=rng)
    TW.bands(ws, ("+x", "-x", "+y", "-y"), 2.4, 2.55, "tw_dressing", d=0.05)
    k = math.tan(math.radians(35.0))
    for y, sgn in ((y0, -1), (y1, 1)):
        TW.opoly(g, [(x0, y, h), (x1, y, h), ((x0 + x1) / 2, y, h + k * (x1 - x0) / 2)], "st_brick", np.array([0, sgn, 0.0]))
    TW.chimney(g, x0 + 1.4, y1 - 2.0, h, h + 4.8, w=0.9, d=0.9, pots=0, slot="st_brick", rng=rng)


def bw_clay(level):
    """The clay bay (input) at fill level 0 .. 4."""
    return IR.bay_fill(BW_CLAY, "wk_clay", level, 360)


def bw_bricks(level):
    """Red bricks on pallets in the yard (output), 0 (bare pallets) .. 4 (every place stacked high)."""
    g = C.Geo()
    rng = np.random.default_rng(370 + level)
    x0, y0, x1, y1 = BW_YARD
    places = [(x, y) for y in np.arange(y0 + 1.0, y1 - 0.6, 1.62) for x in (x0 + 1.0, x0 + 2.75, x0 + 4.5, x0 + 6.25)]
    n_full = {0: 0, 1: 8, 2: 22, 3: 40, 4: len(places)}[level]
    for i, (x, y) in enumerate(places):
        if i < n_full:
            courses = int(rng.integers(*{1: (4, 7), 2: (6, 9), 3: (8, 11), 4: (9, 12)}[level]))
            brick_pallet(g, x, y, courses, rng, yaw=float(rng.uniform(-0.04, 0.04)))
        else:
            for yy in (-0.42, 0.0, 0.42):
                box(g, x - 0.55, y + yy - 0.05, 0.0, x + 0.55, y + yy + 0.05, 0.1, "wk_sticker", col=tone(rng, 0.12))
    return g


@part("wk_brickworks")
def brickworks():
    g = C.Geo()
    rng = np.random.default_rng(311)
    way = lambda x, y: (max(0.0, 0.6 - abs(y + 18.0) / 3.5) + (0.25 if x > 14 else 0.0) + 0.2 * math.sin(x * 0.29) * math.sin(y * 0.31))
    WK.ground_patch(g, -23.6, -20.4, 23.6, 23.6, 313, slot="wk_ground", cell=1.9, rough=0.06, light=way, tint=(1.0, 0.97, 0.94))
    bh = bank(g, -21.0, 21.0)
    kiln(g, rng)
    square_chimney(g, BW_CHIM[0], BW_CHIM[1], 0.0, BW_SMOKE[2], bands=(9.0, 14.0, 19.0, 23.5))
    mould_shed(g, rng)
    for (a, b, c, d) in BW_SHEDS:
        drying_shed(g, a, b, c, d, rng)
    # the clay bay: brick walls on three sides, open to the moulding shed (+X), a dressed coping
    IR.stockyard_walls(g, BW_CLAY, rng)
    # a tramway of barrows: planks from the bay to the shed door, from the shed to the kiln
    box(g, -14.0, -12.0, 0.0, -6.6, -10.6, 0.08, "rd_plank")
    box(g, -6.6, -12.6, 0.0, 14.0, -11.0, 0.07, "tw_setts")
    # setts along the kiln's front and down to the bank
    box(g, -13.4, -15.8, -0.2, 14.4, -12.6, 0.07, "tw_setts")
    box(g, 6.0, -20.4, -0.2, 14.4, -15.8, 0.07, "tw_setts")
    # the office and a weighbridge hut at the yard's gate
    WK.office(g, 15.6, 10.4, 21.6, 15.0, rng)
    IR.boundary_wall(g, (-23.5, 23.5), (23.5, 23.5))
    IR.boundary_wall(g, (23.5, 23.5), (23.5, 6.6), gaps=((7.0, 11.0),))
    IR.boundary_wall(g, (-23.5, 23.5), (-23.5, 7.0))
    # third pass: fired bricks always standing in the yard before the kiln, stacked on pallets in rows (the output's
    # fill levels add to the stacks in the brick yard at +X)
    for j, yy in enumerate((-18.9, -17.6, -14.4)):
        for i in range(9):
            xx = -11.6 + i * 1.45
            if j == 2 and i in (3, 4):
                continue
            brick_pallet(g, xx, yy, 7 + int(rng.integers(0, 5)), rng, yaw=float(rng.uniform(-0.04, 0.04)))
    # fired bricks waiting by the crane, a barrow, barrels, lamps
    for k, x in enumerate((13.2, 14.6, 16.0, 11.8)):
        brick_pallet(g, x, -21.9, 6 + k % 3, rng, z0=bh + 0.02, scale=0.9)
    for k in range(3):
        TW.barrel(g, -10.0 + k * 0.8, -21.4, h=0.9, r=0.3)
    lamp_row(g, ((-14.4, -13.6), (14.6, -13.4), (-4.0, 4.0), (10.0, 4.2)))
    META["wk_brickworks"] = {
        "origin": "the centre of the 3 x 3 footprint on the ground; clay in at -X, bricks out at +X, the loading bank along -Y",
        "smoke": [list(BW_SMOKE)], "smoke_name": "wk_brickworks.smoke", "glow": [list(BW_GLOW)], "glow_name": "wk_brickworks.glow",
        "wisps": [[x, y, round(4.4 + math.tan(math.radians(27.0)) * 5.5 + 0.95, 2)] for x, y in BW_WISPS], "wisps_name": "wk_brickworks.wisp",
        "points": {"smoke": list(BW_SMOKE), "glow": list(BW_GLOW), "crane": list(BW_CRANE)},
        "parts": {"crane": {"at": list(BW_CRANE), "out_deg": -90, "rest_deg": 60}}}
    return g


for _lv in range(5):
    AG.PARTS[f"wk_brickworks_clay_{_lv}"] = (lambda lv=_lv: bw_clay(lv))
    AG.PARTS[f"wk_brickworks_bricks_{_lv}"] = (lambda lv=_lv: bw_bricks(lv))
    for _f in ("clay", "bricks"):
        META[f"wk_brickworks_{_f}_{_lv}"] = {"origin": "as wk_brickworks (in place)", "level": _lv}


# ================================================================== the steelworks (4 x 3, placed by the player)

SW_SHED = (-8.0, 14.0, -15.0, 13.0)    # x0, x1, y0, y1: the converter shed, its ridge along Y, open at -Y
SW_EAVES = 13.0
SW_CONV = (3.0, -9.0, 4.4)             # the converter's trunnion axis (along Y)
SW_GLOW = (3.0, -11.6, 1.2)
SW_APRON = (3.0, -17.6)                # second pass: the casting apron before the open end, where a ladle pours in the open
SW_STEAM = ((3.0, -17.6, 4.5), (3.0, 0.0, 22.2))      # steam off the apron's moulds; heat off the clerestory
SW_SMOKE = ((1.0, 18.6, 28.0), (7.0, 18.6, 28.0))
SW_CRANE = (25.0, -21.9, 1.1)
SW_IRON = (-30.5, 5.0, -19.5, 20.5)    # the iron bay (input)
SW_COAL = (-30.5, -17.5, -19.5, -3.0)  # the coal bay (input)
SW_YARD = (19.2, -18.4, 31.0, 8.0)     # girders and rails (output)


def steel_frame_shed(g, x0, x1, y0, y1, ze, pitch, rng, open_end="-y", bay=4.0, plinth=1.6, clerestory=True):
    """A tall shed of steel portal frames clad in sheeting on a low brick plinth, a band of glazing under the eaves, a
    sheeted roof with a glazed clerestory along the ridge; one gable end open on its frames and bracing."""
    W = x1 - x0
    xc = (x0 + x1) / 2
    k = math.tan(math.radians(pitch))
    zr = ze + k * W / 2
    ys = list(np.arange(y0, y1 + 0.01, bay))
    # the frames: H columns, raking rafters with a tie and struts, knee braces
    for y in ys:
        for x in (x0, x1):
            box(g, x - 0.28, y - 0.2, -0.2, x + 0.28, y + 0.2, ze + 0.2, "wk_girder")
            box(g, x - 0.4, y - 0.3, -0.3, x + 0.4, y + 0.3, 0.25, "tw_stone")
        for s in (-1, 1):
            xa = x0 if s < 0 else x1
            bar(g, (xa, y, ze + 0.1), (xc, y, zr + 0.1), 0.28, 0.4, "wk_girder")
        bar(g, (x0 + 0.3, y, ze - 0.6), (x1 - 0.3, y, ze - 0.6), 0.16, 0.2, "wk_girder")          # the tie
        for f in (0.25, 0.5, 0.75):
            xf = x0 + W * f
            zf = ze + k * (W / 2 - abs(xf - xc))
            bar(g, (xf, y, ze - 0.6), (xf, y, zf), 0.1, 0.12, "wk_girder")
            if f != 0.5:
                xg = x0 + W * (f + (0.25 if f < 0.5 else -0.25))
                zg = ze + k * (W / 2 - abs(xg - xc))
                bar(g, (xf, y, ze - 0.6), (xg, y, zg), 0.08, 0.1, "wk_girder")
    # side walls: brick plinth, sheeting, a glazing band high up, eaves beam
    ws = {"+x": TW.Wall(g, (x1 + 0.3, y0), (1, 0), y1 - y0), "-x": TW.Wall(g, (x0 - 0.3, y1), (-1, 0), y1 - y0)}
    for side, w in ws.items():
        w.rect(0.0, -0.3, w.L, plinth, 0.0, 0.25, "st_brick")
        w.rect(0.0, plinth, w.L, plinth + 0.15, 0.0, 0.3, "tw_dressing")
        corrugated(w, 0.0, w.L, plinth + 0.15, ze - 2.6, rng=rng)
        w.face(0.0, ze - 2.6, w.L, ze - 1.2, "tw_glass", d=0.02)
        for s in np.arange(0.0, w.L + 0.01, 1.0):
            w.rect(s - 0.04, ze - 2.6, s + 0.04, ze - 1.2, 0.0, 0.06, "wk_girder")
        w.rect(0.0, ze - 1.25, w.L, ze - 1.15, 0.0, 0.07, "wk_girder")
        corrugated(w, 0.0, w.L, ze - 1.2, ze + 0.2, rng=rng)
        w.rect(0.0, ze + 0.1, w.L, ze + 0.35, 0.0, 0.3, "wk_girder")
        for s in np.arange(bay, w.L - 0.1, bay):                              # the columns show outside as pilasters
            w.rect(s - 0.2, plinth + 0.15, s + 0.2, ze + 0.1, 0.0, 0.14, "wk_girder")
    # the gable ends: the closed one sheeted, the open one on its frame with cross bracing above the opening
    for y, sgn in ((y0, -1), (y1, 1)):
        is_open = (open_end == "-y" and sgn < 0) or (open_end == "+y" and sgn > 0)
        yy = y + sgn * 0.25
        gab = TW.Wall(g, (x0, yy) if sgn < 0 else (x1, yy), (0, sgn), W)
        zo = 9.0 if is_open else plinth + 0.15
        if not is_open:
            gab.rect(0.0, -0.3, W, plinth, 0.0, 0.2, "st_brick")
            gab.rect(0.0, plinth, W, plinth + 0.15, 0.0, 0.25, "tw_dressing")
            corrugated(gab, 0.0, W, zo, ze, rng=rng)
            for s in (W * 0.3, W * 0.7):
                gab.face(s - 1.4, 3.0, s + 1.4, 7.5, "tw_glass", d=0.03)
                gab.rect(s - 1.55, 2.9, s + 1.55, 3.0, 0.0, 0.08, "wk_girder")
        else:
            corrugated(gab, 0.0, W, zo, ze, rng=rng)
            for s in np.arange(0.0, W + 0.01, W / 4):
                gab.rect(s - 0.2, 0.0, s + 0.2, zo, 0.0, 0.3, "wk_girder") if 0.1 < s < W - 0.1 else None
            gab.rect(0.0, zo - 0.5, W, zo, 0.0, 0.32, "wk_girder")
        # the gable triangle: sheeting with a louvred round vent
        for kk in range(8):
            a, b = W * kk / 8, W * (kk + 1) / 8
            za = ze + k * (W / 2 - abs(a - W / 2))
            zb = ze + k * (W / 2 - abs(b - W / 2))
            t = float(rng.uniform(0.92, 1.05))
            pts = [gab.p(a, ze), gab.p(b, ze), gab.p(b, zb), gab.p(a, za)]
            TW.opoly(g, pts, "wk_sheet", np.array([0, sgn, 0.0]), col=(t, t, t))
            TW.opoly(g, [gab.p(a, ze, -0.05), gab.p(b, ze, -0.05), gab.p(b, zb, -0.05), gab.p(a, za, -0.05)], "wk_sheet", np.array([0, -sgn, 0.0]),
                     col=(0.6, 0.6, 0.6))
        TW.opoly(g, [gab.p(W / 2 + 1.0 * math.cos(a), ze + 1.6 + 1.0 * math.sin(a), 0.04) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)],
                 "wk_dark", np.array([0, sgn, 0.0]))
    # inside faces of the side walls (seen through the open end): darker sheeting
    for x, sgn in ((x0 + 0.25, 1), (x1 - 0.25, -1)):
        TW.opoly(g, [(x, y0, 0.0), (x, y1, 0.0), (x, y1, ze), (x, y0, ze)], "wk_sheet", np.array([sgn, 0, 0.0]), col=(0.42, 0.42, 0.44))
    # the roof: sheeting, a clerestory with glazed sides along the ridge
    TW.roof(g, x0 - 0.3, x1 + 0.3, y0 - 0.25, y1 + 0.25, ze + 0.25, pitch, axis="y", ends=("gable", "gable"), over=0.5, og=0.5, slot="wk_sheet_roof",
            ridge="wk_girder", gable_slot="wk_sheet", thick=0.12, gutter=True, rng=rng)
    # roof lights: a glazed panel in each bay of both slopes (light strips in the dark sheeting, seen from above)
    rz = lambda x: ze + 0.25 + k * (W / 2 + 0.3 - abs(x - xc)) + 0.07
    for sgn in (-1, 1):
        xa_, xb_ = xc + sgn * 2.2, xc + sgn * 4.6
        for yb_ in ys[:-1]:
            ya_, yz_ = yb_ + 0.7, yb_ + bay - 0.7
            TW.opoly(g, [(xa_, ya_, rz(xa_)), (xb_, ya_, rz(xb_)), (xb_, yz_, rz(xb_)), (xa_, yz_, rz(xa_))], "st_hall_glass", np.array([sgn * 0.4, 0, 1.0]))
            for t in np.linspace(0.15, 0.85, 4):
                x_ = xa_ + (xb_ - xa_) * t
                bar(g, (x_, ya_, rz(x_) + 0.02), (x_, yz_, rz(x_) + 0.02), 0.05, 0.04, "wk_girder")
    if not clerestory:
        for yv in np.linspace(y0 + 2.5, y1 - 2.5, 3):                                         # cowl ventilators on the ridge
            g.cylinder((xc, yv, zr), (xc, yv, zr + 1.2), 0.35, "wk_girder", n=10)
            g.lathe([(0.55, zr + 1.2), (0.55, zr + 1.35), (0.0, zr + 1.75)], "wk_sheet_roof", axis="z", center=(xc, yv, 0), n=10, cap0=True, cap1=False)
    if clerestory:
        cw = 2.8
        zt = ze + 0.25 + k * (W / 2 + 0.3)
        cy0, cy1 = y0 + 1.0, y1 - 1.0
        for x, sgn in ((xc - cw / 2, -1), (xc + cw / 2, 1)):
            TW.opoly(g, [(x, cy0, zt - 0.8), (x, cy1, zt - 0.8), (x, cy1, zt + 1.4), (x, cy0, zt + 1.4)], "tw_glass", np.array([sgn, 0, 0.0]))
            for y in np.arange(cy0, cy1 + 0.01, 1.0):
                box(g, x - 0.06, y - 0.04, zt - 0.8, x + 0.06, y + 0.04, zt + 1.4, "wk_girder")
        for y, sgn in ((cy0, -1), (cy1, 1)):
            TW.opoly(g, [(xc - cw / 2, y, zt - 0.8), (xc + cw / 2, y, zt - 0.8), (xc + cw / 2, y, zt + 1.4), (xc - cw / 2, y, zt + 1.4)], "wk_sheet",
                     np.array([0, sgn, 0.0]))
        TW.roof(g, xc - cw / 2, xc + cw / 2, cy0, cy1, zt + 1.4, pitch, axis="y", ends=("gable", "gable"), over=0.4, og=0.3, slot="wk_sheet_roof",
                ridge="wk_girder", gable_slot="wk_sheet", thick=0.1, gutter=False, rng=rng)
    return zr


def converter_geo(g, at, tilt=0.0):
    """The Bessemer-like converter: a pear-shaped vessel of plate on two trunnions along Y, the mouth glowing; tilt in
    degrees about Y (0 upright)."""
    sub = C.Geo()
    prof = [(0.0, -2.2), (1.2, -2.15), (1.55, -1.7), (1.65, -0.6), (1.65, 0.6), (1.45, 1.4), (0.95, 2.1), (0.72, 2.45), (0.78, 2.6)]
    sub.lathe(prof, "wk_stove", axis="z", n=20, cap0=True, cap1=False)
    sub.lathe([(0.66, 2.6), (0.62, 2.2)], "wk_dark", axis="z", n=20, cap0=False, cap1=False)
    sub.lathe([(0.0, 2.25), (0.62, 2.25)], "wk_glow", axis="z", n=20, cap0=False, cap1=False)
    for z in (-1.4, -0.3, 0.9):
        sub.lathe([(1.69 if z < 1 else 1.5, z), (1.69 if z < 1 else 1.5, z + 0.2)], "wk_girder", axis="z", n=20, cap0=False, cap1=False)
    sub.lathe([(1.7, -0.35), (1.85, -0.35), (1.85, 0.35), (1.7, 0.35)], "wk_girder", axis="z", n=20, cap0=False, cap1=False, smooth=False)   # the trunnion ring
    for s in (-1, 1):
        sub.cylinder((0, s * 1.8, 0), (0, s * 2.45, 0), 0.32, "wk_iron", n=12)
    sub.cylinder((0, 2.45, 0), (0, 2.75, 0), 0.75, "wk_girder", n=16)        # the turning gear's wheel
    a = math.radians(tilt)
    ca, sa = math.cos(a), math.sin(a)
    g.extend(sub, xf=lambda p: np.array([at[0] + p[0] * ca + p[2] * sa, at[1] + p[1], at[2] - p[0] * sa + p[2] * ca]))


def gantry(g, x0, x1, y, h, rng):
    """A travelling gantry crane over the stockyard: two A-frame legs on rails along Y, a box girder across with a
    crab and a hook hanging; grey-blue steel."""
    for x in (x0, x1):
        for e in (-1, 1):
            bar(g, (x, y + e * 2.2, 0.6), (x, y + e * 0.5, h - 0.3), 0.32, 0.32, "wk_girder")
        box(g, x - 0.35, y - 2.6, 0.2, x + 0.35, y + 2.6, 0.75, "wk_girder")                     # the bogie beam
        for e in (-2.0, 2.0):
            g.cylinder((x - 0.4, y + e, 0.32), (x + 0.4, y + e, 0.32), 0.3, "wk_iron", n=10)
        bar(g, (x, y - 1.3, 3.5), (x, y + 1.3, 3.5), 0.18, 0.18, "wk_girder")
        bar(g, (x, y - 1.6, 1.2), (x, y + 0.9, h - 1.2), 0.1, 0.12, "wk_girder")
    for e in (-0.5, 0.5):
        box(g, x0 - 0.8, y + e - 0.22, h - 0.4, x1 + 0.8, y + e + 0.22, h + 0.9, "wk_girder")
    box(g, x0 - 0.8, y - 0.75, h + 0.9, x1 + 0.8, y + 0.75, h + 1.0, "wk_girder")
    for x in np.arange(x0, x1 + 0.1, 1.5):                                      # stiffeners on the girder's faces
        for e in (-0.73, 0.73):
            box(g, x - 0.04, y + e - 0.03, h - 0.4, x + 0.04, y + e + 0.03, h + 0.9, "wk_girder", col=(0.8, 0.8, 0.8))
    cx = (x0 + x1) / 2 - 2.5
    box(g, cx - 1.0, y - 0.9, h + 1.0, cx + 1.0, y + 0.9, h + 1.9, "wk_red")                     # the crab, in red oxide
    for e in (-0.45, 0.45):                                                                    # a bundle of iron bars on the hook
        box(g, cx - 1.1, y + e - 0.2, 3.0, cx + 1.1, y + e + 0.2, 3.35, "gd_iron", col=tone(rng, 0.1))
    bar(g, (cx, y, 3.6), (cx - 0.8, y, 3.35), 0.03, 0.03, "wk_iron")
    bar(g, (cx, y, 3.6), (cx + 0.8, y, 3.35), 0.03, 0.03, "wk_iron")
    box(g, cx - 0.7, y - 0.95, h + 1.9, cx + 0.7, y + 0.95, h + 2.0, "wk_dark")
    bar(g, (cx, y, h - 0.3), (cx, y, 3.6), 0.04, 0.04, "wk_iron")
    g.lathe([(0.0, 3.0), (0.25, 3.05), (0.25, 3.6), (0.0, 3.65)], "wk_red", axis="z", center=(cx, y, 0), n=8, smooth=False)
    # the rails along Y
    for x in (x0, x1):
        box(g, x - 0.05, -18.6, 0.0, x + 0.05, 21.0, 0.14, "wk_iron", bottom=True)


def ladle(g, x, y, rng):
    """A ladle of steel on its bogie, the top glowing."""
    g.lathe([(0.0, 0.7), (0.9, 0.7), (1.15, 1.0), (1.3, 2.4), (1.38, 2.5)], "wk_iron", axis="z", center=(x, y, 0), n=16, cap0=True, cap1=False)
    g.lathe([(0.0, 2.3), (1.25, 2.3)], "wk_glow", axis="z", center=(x, y, 0), n=16, cap0=False, cap1=False)
    box(g, x - 1.4, y - 0.9, 0.3, x + 1.4, y + 0.9, 0.7, "wk_girder")
    for e in (-1.0, 1.0):
        for s in (-1, 1):
            g.cylinder((x + e, y + s * 0.7, 0.3), (x + e, y + s * 0.95, 0.3), 0.3, "wk_iron", n=10)
    for s in (-1, 1):
        g.cylinder((x, y + s * 1.3, 2.0), (x, y + s * 1.6, 2.0), 0.16, "wk_iron", n=8)


def sw_iron(level):
    """The iron bay (input): stacks of iron bars on bearers, 0 (bearers) .. 4 (every place stacked)."""
    g = C.Geo()
    rng = np.random.default_rng(410 + level)
    x0, y0, x1, y1 = SW_IRON
    places = [(x, y) for y in np.arange(y0 + 1.6, y1 - 0.9, 2.6) for x in (x0 + 1.5, x0 + 4.2, x0 + 6.9, x0 + 9.4)]
    n_full = {0: 0, 1: 5, 2: 11, 3: 17, 4: len(places)}[level]
    for i, (x, y) in enumerate(places):
        if i < n_full:
            IR.iron_stack(g, x, y, int(rng.integers(*{1: (2, 5), 2: (4, 8), 3: (6, 11), 4: (9, 14)}[level])), rng, size=2.0)
        else:
            for s in (-0.6, 0.6):
                box(g, x - 1.0, y + s * 1.0 - 0.1, 0.0, x + 1.0, y + s * 1.0 + 0.1, 0.16, "wk_sticker", col=tone(rng, 0.12))
    return g


def steel_stack(g, cx, cy, layers, rng, length=6.0, kind="girder", z0=0.0, bearers=True):
    """Girders or rails laid side by side in layers on bearers, along X."""
    z = z0
    if bearers:
        for s in (-0.38, 0.0, 0.38):
            box(g, cx + s * length - 0.12, cy - 0.85, z, cx + s * length + 0.12, cy + 0.85, z + 0.18, "wk_sticker", col=tone(rng, 0.12))
        z += 0.18
    for l in range(layers):
        if kind == "girder":
            n, pitch, h, w = 5, 0.32, 0.3, 0.17
        else:
            n, pitch, h, w = 9, 0.18, 0.15, 0.12
        for k in range(n):
            y = cy - (n - 1) * pitch / 2 + k * pitch
            c = tone(rng, 0.14)
            off = float(rng.uniform(-0.15, 0.15))
            if kind == "girder":
                i_beam(g, (cx - length / 2 + off, y, z), (cx + length / 2 + off, y, z), h, w, col=c)
            else:
                box(g, cx - length / 2 + off, y - w / 2, z, cx + length / 2 + off, y + w / 2, z + 0.03, "gd_steel", col=c)        # the foot
                box(g, cx - length / 2 + off, y - 0.012, z + 0.03, cx + length / 2 + off, y + 0.012, z + h - 0.04, "gd_steel", col=c)
                box(g, cx - length / 2 + off, y - 0.035, z + h - 0.04, cx + length / 2 + off, y + 0.035, z + h, "gd_steel", col=(c[0] * 1.15, c[1] * 1.15, c[2] * 1.15))
        z += h + 0.01
        if l % 2 == 1:                                           # packing between pairs of layers
            for s in (-0.3, 0.3):
                box(g, cx + s * length - 0.06, cy - 0.8, z, cx + s * length + 0.06, cy + 0.8, z + 0.06, "wk_sticker")
            z += 0.06
    return z


def sw_steel(level):
    """Girders and rails in the yard (output), 0 (bearers) .. 4 (every place stacked)."""
    g = C.Geo()
    rng = np.random.default_rng(430 + level)
    x0, y0, x1, y1 = SW_YARD
    places = [(x, y, "girder" if (k + j) % 3 else "rail") for j, y in enumerate(np.arange(y0 + 1.3, y1 - 0.8, 2.25)) for k, x in enumerate((x0 + 3.1, x0 + 8.7))]
    n_full = {0: 0, 1: 3, 2: 9, 3: 15, 4: len(places)}[level]
    for i, (x, y, kind) in enumerate(places):
        if i < n_full:
            layers = int(rng.integers(*{1: (1, 3), 2: (2, 4), 3: (3, 6), 4: (4, 7)}[level]))
            steel_stack(g, x, y, layers, rng, length=5.4, kind=kind)
        else:
            for s in (-0.38, 0.0, 0.38):
                box(g, x + s * 5.4 - 0.12, y - 0.85, 0.0, x + s * 5.4 + 0.12, y + 0.85, 0.18, "wk_sticker", col=tone(rng, 0.12))
    return g


def casting_apron(g, rng):
    """Before the open end, in the open where the game camera sees it: a row of ingot moulds on a cast-iron floor, half
    of them filled and glowing, a ladle hung from a small travelling crane pouring a glowing stream into one, a spill of
    hot slag on the floor; steam rises here (SW_STEAM)."""
    ax, ay = SW_APRON
    box(g, ax - 9.0, ay - 1.9, -0.2, ax + 8.0, ay + 1.9, 0.1, "wk_iron", col=(0.8, 0.8, 0.82))
    for i in range(10):
        x = ax - 8.0 + i * 1.6
        hot = i in (2, 3, 4, 5, 6)
        g.box((x, ay - 0.4, 0.9), (0.85, 0.85, 1.6), "wk_iron", col=tone(rng, 0.1))
        g.box((x, ay - 0.4, 1.71), (0.6, 0.6, 0.04), "wk_glow" if hot else "wk_dark")
    # the crane: two portal legs, a beam along the row, a red crab, the ladle hanging and tipped
    for xx in (ax - 8.6, ax + 7.6):
        for e in (-1.6, 1.6):
            bar(g, (xx, ay + e, 0.1), (xx, ay + e * 0.4, 7.2), 0.26, 0.26, "wk_girder")
        bar(g, (xx, ay - 1.6, 2.5), (xx, ay + 1.6, 2.5), 0.14, 0.14, "wk_girder")
    for e in (-0.35, 0.35):
        box(g, ax - 9.0, ay + e - 0.18, 7.2, ax + 8.0, ay + e + 0.18, 7.9, "wk_girder")
    lx = ax - 1.6
    box(g, lx - 0.8, ay - 0.7, 7.9, lx + 0.8, ay + 0.7, 8.6, "wk_red")
    for e in (-0.9, 0.9):
        bar(g, (lx, ay + e * 0.5, 7.2), (lx, ay + e, 4.2), 0.05, 0.05, "wk_iron")
    sub = C.Geo()
    sub.lathe([(0.0, -1.0), (0.75, -1.0), (0.95, -0.7), (1.05, 0.5), (1.1, 0.6)], "wk_iron", axis="z", n=16, cap0=True, cap1=False)
    sub.lathe([(0.0, 0.45), (0.98, 0.45)], "wk_glow", axis="z", n=16, cap0=False, cap1=False)
    sub.cylinder((0, -1.2, 0.0), (0, 1.2, 0.0), 0.12, "wk_iron", n=8)
    a = math.radians(32.0)
    ca, sa = math.cos(a), math.sin(a)
    g.extend(sub, xf=lambda p: np.array([lx + p[0] * ca + p[2] * sa, ay + p[1], 4.2 - p[0] * sa + p[2] * ca]))
    lip = (lx + 1.1 * ca + 0.6 * sa, ay, 4.2 - 1.1 * sa + 0.6 * ca)
    g.cylinder(lip, (lip[0] + 0.15, ay - 0.4, 1.74), 0.11, "wk_glow", n=8)                      # the stream
    TW.opoly(g, [(ax + 4.5 + 0.9 * math.cos(t), ay + 1.2 + 0.5 * math.sin(t), 0.13) for t in np.linspace(0, 2 * math.pi, 10, endpoint=False)], "wk_glow", UP)


@part("wk_steelworks")
def steelworks():
    g = C.Geo()
    rng = np.random.default_rng(321)
    way = lambda x, y: (max(0.0, 0.6 - abs(y + 19.3) / 3.0) + max(0.0, 0.5 - abs(x + 17.0) / 4.0) + (0.3 if x > 18 else 0.0)
                        + 0.25 * math.sin(x * 0.31 + 1.0) * math.sin(y * 0.27))
    WK.ground_patch(g, -31.6, -20.6, 31.6, 23.6, 323, slot="wk_cinder", cell=1.9, rough=0.06, light=way, tint=(0.97, 0.99, 1.03))
    bh = bank(g, -28.0, 28.0)
    x0, x1, y0, y1 = SW_SHED
    steel_frame_shed(g, x0, x1, y0, y1, SW_EAVES, 22.0, rng)
    # the floor inside: cast iron plates, a casting pit with a row of ingot moulds before the open end, two glowing
    box(g, x0 + 0.3, y0, -0.2, x1 - 0.3, y1, 0.08, "wk_cinder", col=(0.7, 0.7, 0.72))
    cx, cy, cz = SW_CONV
    for s in (-1, 1):                                            # the converter's stands (the vessel is wk_steelworks_converter)
        yy = cy + s * 2.6
        for e in (-1, 1):
            bar(g, (cx + e * 1.6, yy, 0.0), (cx + e * 0.3, yy, cz - 0.2), 0.4, 0.4, "wk_girder")
        box(g, cx - 0.6, yy - 0.35, cz - 0.55, cx + 0.6, yy + 0.35, cz - 0.15, "wk_girder")
        box(g, cx - 2.0, yy - 0.6, -0.2, cx + 2.0, yy + 0.6, 0.3, "tw_stone")
    box(g, cx - 2.6, cy - 2.0, 0.08, cx + 2.6, cy + 2.0, 0.14, "wk_dark")       # the pit under the vessel
    box(g, cx - 1.6, cy - 1.4, 0.1, cx + 1.6, cy + 1.4, 0.16, "wk_glow", bottom=True)
    ladle(g, cx + 4.8, cy - 0.6, rng)
    for i in range(9):                                           # ingot moulds along the open end, the first glowing
        x = x0 + 2.4 + i * 1.6
        hot = i in (3, 4, 5)
        g.box((x, y0 + 2.4, 0.75), (0.7, 0.7, 1.5), "wk_iron", col=tone(rng, 0.1))
        g.box((x, y0 + 2.4, 1.52), (0.46, 0.46, 0.04), "wk_glow" if hot else "wk_dark")
    box(g, x0 + 1.6, y0 + 1.6, 0.0, x1 - 6.0, y0 + 3.2, 0.08, "wk_iron")
    casting_apron(g, rng)
    for e in (-0.5, 0.5):                                        # a short track out of the open end to the yard
        box(g, x0 + 0.6, y0 + 4.2 + e - 0.04, 0.0, 31.0, y0 + 4.2 + e + 0.04, 0.14, "wk_iron", bottom=True)
    # a cupola (the iron's melting furnace) against the shed's -X side: a steel stack on legs with a charging stage
    ux, uy = x0 - 2.2, -4.0
    g.lathe([(1.25, 1.6), (1.25, 12.0), (0.9, 12.8), (0.6, 13.4), (0.6, 17.5), (0.75, 17.8)], "wk_girder", axis="z", center=(ux, uy, 0), n=16, cap0=True,
            cap1=False)
    g.lathe([(0.0, 17.2), (0.55, 17.2)], "wk_dark", axis="z", center=(ux, uy, 0), n=16, cap0=False, cap1=False)
    for z in (3.0, 5.0, 7.0, 9.0, 11.0):
        IR.hoop(g, ux, uy, 1.29, z, h=0.16, slot="wk_iron", n=16)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        bar(g, (ux + 1.6 * math.cos(a), uy + 1.6 * math.sin(a), 0.0), (ux + 1.1 * math.cos(a), uy + 1.1 * math.sin(a), 1.7), 0.22, 0.22, "wk_girder")
    box(g, ux - 2.4, uy - 2.2, 8.8, ux + 1.6, uy + 2.4, 9.0, "rd_plank", bottom=True)
    AG.railing(g, (ux - 2.4, uy - 2.2, 9.0), (ux - 2.4, uy + 2.4, 9.0), step=1.2, slot="wk_girder", w=0.07)
    for (px, py) in ((ux - 2.3, uy - 2.1), (ux - 2.3, uy + 2.3)):
        box(g, px - 0.12, py - 0.12, 0.0, px + 0.12, py + 0.12, 8.8, "wk_girder")
    box(g, ux + 0.6, uy - 0.6, 0.2, ux + 1.4, uy + 0.6, 1.4, "wk_glow")              # the tapping spout's glow at the foot
    # the hoist up to the charging stage: an inclined steel ladder way from the yard
    bar(g, (x0 - 10.0, uy - 1.6, 0.0), (ux - 2.4, uy - 1.6, 9.0), 0.2, 0.3, "wk_girder")
    bar(g, (x0 - 10.0, uy + 1.6, 0.0), (ux - 2.4, uy + 1.6, 9.0), 0.2, 0.3, "wk_girder")
    for f in np.linspace(0.05, 0.95, 12):
        p = np.array([x0 - 10.0 + (ux - 2.4 - x0 + 10.0) * f, uy, 9.0 * f])
        bar(g, p + np.array([0, -1.6, 0]), p + np.array([0, 1.6, 0]), 0.1, 0.1, "wk_girder")
    # the engine house and boilers behind (+Y): sheeting on a brick plinth, a lower roof; the two slender steel stacks
    hx0, hx1, hy0, hy1 = -6.0, 12.0, 13.6, 22.6
    steel_frame_shed(g, hx0, hx1, hy0, hy1, 7.0, 22.0, rng, open_end="none", bay=4.5, plinth=1.2, clerestory=False)
    for (sx, sy, top) in SW_SMOKE:
        box(g, sx - 1.3, sy - 1.3, -0.3, sx + 1.3, sy + 1.3, 2.2, "st_brick")
        box(g, sx - 1.4, sy - 1.4, 2.2, sx + 1.4, sy + 1.4, 2.45, "tw_dressing")
        g.lathe([(0.95, 2.45), (0.95, 3.2), (0.82, 4.0), (0.72, top - 0.6), (0.86, top - 0.5), (0.86, top), (0.62, top)], "wk_girder", axis="z",
                center=(sx, sy, 0), n=18, cap0=False, cap1=False)
        g.lathe([(0.62, top), (0.62, top - 0.8)], "wk_dark", axis="z", center=(sx, sy, 0), n=18, cap0=False, cap1=False)
        TW.opoly(g, [(sx + 0.62 * math.cos(a), sy + 0.62 * math.sin(a), top - 0.8) for a in np.linspace(0, 2 * math.pi, 18, endpoint=False)], "wk_dark", UP)
        for z in np.arange(6.0, top - 1.0, 3.5):
            IR.hoop(g, sx, sy, 0.78, z, h=0.14, slot="wk_iron", n=18)
        for k in range(3):                                       # the guy wires
            a = math.radians(30 + 120 * k)
            bar(g, (sx, sy, top - 4.0), (sx + 9.0 * math.cos(a), sy + 9.0 * math.sin(a) * 0.4, 0.0), 0.025, 0.025, "wk_iron")
    # a water tank on steel legs, a small office of brick and sheeting
    tx, ty = 26.4, 18.4
    for k in range(4):
        a = math.radians(45 + 90 * k)
        bar(g, (tx + 2.3 * math.cos(a), ty + 2.3 * math.sin(a), 0.0), (tx + 1.6 * math.cos(a), ty + 1.6 * math.sin(a), 7.0), 0.22, 0.22, "wk_girder")
    g.lathe([(0.0, 7.0), (2.1, 7.0), (2.1, 9.8), (1.6, 10.5), (0.0, 10.7)], "wk_girder", axis="z", center=(tx, ty, 0), n=20, cap0=True, cap1=False)
    for z in (7.6, 8.5, 9.4):
        IR.hoop(g, tx, ty, 2.14, z, h=0.1, slot="wk_iron", n=20)
    WK.office(g, 20.4, 13.6, 26.0, 17.0, rng)
    # the stockyard: stone walls round the iron and coal bays, the gantry over both
    for bay in (SW_IRON, SW_COAL):
        xa, ya, xb, yb = bay
        for (a, b, c, d) in ((xa - 0.5, ya - 0.5, xa, yb + 0.5), (xa - 0.5, ya - 0.5, xb, ya), (xa - 0.5, yb, xb, yb + 0.5)):
            box(g, a, b, -0.4, c, d, 2.2, "tw_stone")
            box(g, a - 0.06, b - 0.06, 2.2, c + 0.06, d + 0.06, 2.34, "tw_dressing")
    gantry(g, -31.0, -16.0, 1.4, 9.6, rng)
    # the yard: setts by the open end, lamps, the boundary
    box(g, x0 - 1.0, -20.4, -0.2, x1 + 3.0, y0 - 0.2, 0.07, "tw_setts")
    lamp_row(g, ((-14.4, -12.0), (16.4, -11.6), (16.4, 4.0), (-14.4, 9.0), (-2.0, -18.0)))
    IR.boundary_wall(g, (-31.5, 23.5), (31.5, 23.5))
    IR.boundary_wall(g, (31.5, 23.5), (31.5, 9.6), gaps=((7.0, 11.0),))
    # steel waiting on the bank by the crane
    steel_stack(g, 19.6, -22.0, 2, rng, length=4.6, kind="girder", z0=bh + 0.02)
    steel_stack(g, 13.4, -22.0, 3, rng, length=4.6, kind="rail", z0=bh + 0.02)
    META["wk_steelworks"] = {
        "origin": "the centre of the 4 x 3 footprint on the ground; iron and coal in at -X, steel out at +X, the loading bank along -Y",
        "smoke": [list(p) for p in SW_SMOKE], "smoke_name": "wk_steelworks.smoke", "glow": [list(SW_GLOW)], "glow_name": "wk_steelworks.glow",
        "points": {"smoke": list(SW_SMOKE[0]), "smoke2": list(SW_SMOKE[1]), "glow": list(SW_GLOW), "converter": list(SW_CONV), "crane": list(SW_CRANE),
                   "apron": [SW_APRON[0], SW_APRON[1], 1.6], "steam": list(SW_STEAM[0]), "steam2": list(SW_STEAM[1])},
        "steam": [list(p) for p in SW_STEAM], "steam_name": "wk_steelworks.steam", "glow2": [SW_APRON[0], SW_APRON[1], 1.6],
        "parts": {"wk_steelworks_converter": {"turns": "about Y", "at": list(SW_CONV), "note": "upright at 0; tilts to pour, about +-80 degrees"},
                  "crane": {"at": list(SW_CRANE), "out_deg": -90, "rest_deg": 60}}}
    return g


@part("wk_steelworks_converter", origin="on the trunnion axis (along Y): turn about Y; upright at 0", place=list(SW_CONV))
def steelworks_converter():
    g = C.Geo()
    converter_geo(g, (0.0, 0.0, 0.0))
    return g


for _lv in range(5):
    AG.PARTS[f"wk_steelworks_iron_{_lv}"] = (lambda lv=_lv: sw_iron(lv))
    AG.PARTS[f"wk_steelworks_coal_{_lv}"] = (lambda lv=_lv: IR.bay_fill(SW_COAL, "wk_coal", lv, 640))
    AG.PARTS[f"wk_steelworks_steel_{_lv}"] = (lambda lv=_lv: sw_steel(lv))
    for _f in ("iron", "coal", "steel"):
        META[f"wk_steelworks_{_f}_{_lv}"] = {"origin": "as wk_steelworks (in place)", "level": _lv}


# ================================================================== loads, platform piles, crane loads, goods, tray piles

@part("veh_load_clay", origin="as veh_wagon_empty (the middle of the vehicle on the rail top); draw at the open wagon's transform")
def load_clay():
    """Clay heaped in the open wagon: pale grey-ochre, in lumps and spits, heaped a little higher than ore."""
    g = C.Geo()
    AG.mound(g, -3.3, -1.12, 3.3, 1.12, 0.5, "wk_clay", 71, cell=0.3, run=0.8, z0=1.72, lumps=50, lump_r=(0.1, 0.18), tone_a=0.14)
    return g


@part("veh_load_steel", origin="as veh_wagon_log (the middle of the vehicle on the rail top); draw at the bolster wagon's transform")
def load_steel():
    """Steel on the bolster wagon: I-girders in three layers between the stanchions, packing between, two chains over
    (made for the pictures of Steel wagons; the plan carries steel in no wagon)."""
    g = C.Geo()
    rng = np.random.default_rng(73)
    z = 1.225
    for l in range(3):
        n = 5 if l < 2 else 4
        for k in range(n):
            y = -(n - 1) * 0.21 + k * 0.42
            i_beam(g, (-3.3 + float(rng.uniform(-0.1, 0.1)), y, z), (3.3 + float(rng.uniform(-0.1, 0.1)), y, z), 0.26, 0.2, col=tone(rng, 0.12))
        z += 0.27
        for x in (-2.6, 0.0, 2.6):
            box(g, x - 0.06, -1.0, z, x + 0.06, 1.0, z + 0.05, "wk_sticker", bottom=True)
        z += 0.05
    for x in (-1.3, 1.3):
        for (ya, za), (yb, zb) in zip([(-1.12, 1.3), (-1.0, z), (1.0, z)], [(-1.0, z), (1.0, z), (1.12, 1.3)]):
            bar(g, (x, ya, za), (x, yb, zb), 0.035, 0.035, "vh_iron")
    return g


@part("gd_oil_derrick", origin=WK.GD_ORIGIN)
def gd_oil_derrick():
    """Oil, for the locked node beyond the third age's gate: a small timber derrick, barrels at its foot, on the plinth."""
    g = C.Geo()
    WK.plinth(g)
    rng = np.random.default_rng(611)
    h, b0, b1 = 1.55, 0.36, 0.08
    for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        bar(g, (-0.2 + sx * b0, -0.15 + sy * b0, 0.12), (-0.2 + sx * b1, -0.15 + sy * b1, 0.12 + h), 0.035, 0.035, "tw_timber")
    for f in (0.2, 0.45, 0.7):
        bb = b0 + (b1 - b0) * f
        z = 0.12 + h * f
        for (ax, ay), (bx, by) in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            bar(g, (-0.2 + ax * bb, -0.15 + ay * bb, z), (-0.2 + bx * bb, -0.15 + by * bb, z), 0.025, 0.025, "tw_timber")
    box(g, -0.32, -0.27, 0.12 + h, -0.08, -0.03, 0.12 + h + 0.05, "tw_timber")
    for (x, y) in ((0.38, 0.28), (0.5, -0.12), (0.18, 0.5), (0.52, 0.22)):
        g.cylinder((x, y, 0.12), (x, y, 0.42), 0.12, "vh_barrel", n=12, col=warm(rng, 0.1))
        g.lathe([(0.122, 0.2), (0.122, 0.22)], "wk_iron", axis="z", center=(x, y, 0), n=12, cap0=False, cap1=False)
        g.lathe([(0.122, 0.33), (0.122, 0.35)], "wk_iron", axis="z", center=(x, y, 0), n=12, cap0=False, cap1=False)
    TW.opoly(g, [(-0.05 + 0.4 * math.cos(a), 0.35 + 0.22 * math.sin(a), 0.122) for a in np.linspace(0, 2 * math.pi, 10, endpoint=False)], "wk_coal", UP)
    return g


PZ = WK.PZ
GD_PLAT = "the platform tile's centre on the formation, +X along the station; authored on the front-left half (_r mirrored)"


def goods_clay(size):
    g = C.Geo()
    rng = np.random.default_rng(510 + size)
    x0, y0, x1, y1 = AG.goods_bay(g, rng)
    h, f = {1: (0.5, 0.6), 2: (0.85, 0.85), 3: (1.25, 1.0)}[size]
    AG.mound(g, x0, y1 - (y1 - y0) * f, x1, y1, h, "wk_clay", 520 + size, cell=0.35, run=h * 1.15, walls=("-x", "+x", "+y"), z0=PZ, lumps=10 * size,
             lump_r=(0.08, 0.15), tone_a=0.15)
    return g


def goods_bricks(size):
    g = C.Geo()
    rng = np.random.default_rng(530 + size)
    spots = {1: [(1.4, 4.6, 7)], 2: [(1.4, 4.6, 9), (2.7, 4.6, 7), (1.4, 5.9, 5)], 3: [(1.4, 3.9, 10), (2.7, 3.9, 9), (4.0, 3.9, 8), (1.4, 5.2, 9), (2.7, 5.2, 10),
                                                                                    (4.0, 5.2, 7), (2.05, 6.45, 6)]}[size]
    for (x, y, c) in spots:
        brick_pallet(g, x, y, c, rng, yaw=float(rng.uniform(-0.05, 0.05)), z0=PZ)
    return g


def goods_steel(size):
    g = C.Geo()
    rng = np.random.default_rng(540 + size)
    if size == 1:
        steel_stack(g, 2.4, 4.6, 1, rng, length=3.6, kind="girder", z0=PZ)
    elif size == 2:
        steel_stack(g, 2.4, 4.0, 2, rng, length=3.6, kind="girder", z0=PZ)
        steel_stack(g, 2.4, 6.0, 2, rng, length=3.6, kind="rail", z0=PZ)
    else:
        steel_stack(g, 2.4, 4.0, 4, rng, length=3.6, kind="girder", z0=PZ)
        steel_stack(g, 2.4, 6.0, 4, rng, length=3.6, kind="rail", z0=PZ)
    return g


for _s in (1, 2, 3):
    for _k, _fn in (("clay", goods_clay), ("bricks", goods_bricks), ("steel", goods_steel)):
        AG.PARTS[f"st_goods_{_k}_{_s}_l"] = (lambda s=_s, fn=_fn: fn(s))
        AG.PARTS[f"st_goods_{_k}_{_s}_r"] = (lambda s=_s, fn=_fn: WK.mirror(fn(s)))
        META[f"st_goods_{_k}_{_s}_l"] = META[f"st_goods_{_k}_{_s}_r"] = {"origin": GD_PLAT}


def crane_load(kind):
    g = C.Geo()
    rng = np.random.default_rng(560 + len(kind))
    if kind == "clay":
        for s in (-1, 1):
            bar(g, (0, 0, 0), (0, s * 0.52, -0.7), 0.04, 0.04, "wk_iron")
        g.lathe([(0.34, -1.5), (0.5, -0.7), (0.52, -0.7), (0.36, -1.52)], "wk_iron", axis="z", n=14, cap0=False, cap1=False)
        g.lathe([(0.0, -1.5), (0.34, -1.5)], "wk_iron", axis="z", n=14, cap0=False, cap1=False)
        g.lathe([(0.52, -0.74), (0.52, -0.66)], "wk_red", axis="z", n=14, cap0=False, cap1=False)
        g.lathe([(0.49, -0.74), (0.3, -0.58), (0.0, -0.48)], "wk_clay", axis="z", n=14, cap0=False, cap1=False)
        for k in range(10):
            a, rr = float(rng.uniform(0, 6.28)), float(rng.uniform(0, 0.36))
            t = float(rng.uniform(0.85, 1.1))
            AG.lump(g, (rr * math.cos(a), rr * math.sin(a), -0.58 + 0.1 * (1 - rr / 0.4)), float(rng.uniform(0.08, 0.13)), "wk_clay", (t, t, t * 0.97), rng)
    elif kind == "bricks":
        AG.sling(g, 0.5, 0.75)
        for s in (-1, 1):
            bar(g, (0, 0, 0), (0, s * 0.5, -0.75), 0.035, 0.035, "wk_iron")
        brick_pallet(g, 0.0, 0.0, 6, rng, z0=-1.5, scale=0.95)
        for x in (-0.5, 0.5):
            box(g, x - 0.03, -0.55, -1.52, x + 0.03, 0.55, -1.36, "wk_iron", bottom=True)
    return g


for _k in ("clay", "bricks"):
    AG.PARTS[f"wk_crane_load_{_k}"] = (lambda k=_k: crane_load(k))
    META[f"wk_crane_load_{_k}"] = {"origin": "the hook's point (its top): draw it 0.6 m under the hook's pivot"}


@part("gd_clay", origin=WK.GD_ORIGIN)
def gd_clay():
    """A heap of clay on the plinth with cut blocks leaning on it and a spade: pale grey-ochre, soft, not earth."""
    g = C.Geo()
    WK.plinth(g)
    rng = np.random.default_rng(601)
    g.lathe([(0.64, 0.115), (0.52, 0.26), (0.3, 0.44), (0.0, 0.5)], "wk_clay", axis="z", n=16, cap0=False, cap1=False)
    for k in range(28):
        a = float(rng.uniform(0, 2 * math.pi))
        rr = float(np.sqrt(rng.uniform(0, 1))) * 0.55
        z = 0.12 + 0.38 * (1 - rr / 0.64) ** 0.8
        t = float(rng.uniform(0.86, 1.08))
        AG.lump(g, (rr * math.cos(a), rr * math.sin(a), z + 0.02), float(rng.uniform(0.07, 0.12)), "wk_clay", (t, t, t * 0.97), rng, squash=0.6)
    for k, a in enumerate((0.3, 1.9, 3.6)):                                    # spits of cut clay round the foot
        x, y = 0.6 * math.cos(a), 0.6 * math.sin(a)
        g.box((x, y, 0.2), (0.26, 0.16, 0.16), "wk_clay", yaw=a + 0.4, col=tone(rng, 0.08))
    bar(g, (-0.18, -0.25, 0.3), (0.12, 0.2, 0.95), 0.035, 0.035, "tw_timber")
    g.box((-0.24, -0.33, 0.24), (0.14, 0.03, 0.2), "wk_iron", yaw=0.98)
    return g


@part("gd_steel", origin=WK.GD_ORIGIN)
def gd_steel():
    """Rolled steel: two I-girders with two rails crosswise on them."""
    g = C.Geo()
    WK.plinth(g)
    rng = np.random.default_rng(602)
    for y in (-0.3, 0.3):
        i_beam(g, (-0.66, y, 0.12), (0.66, y, 0.12), 0.24, 0.2, col=tone(rng, 0.08))
    for x in (-0.42, -0.14, 0.14, 0.42):
        c = tone(rng, 0.1)
        box(g, x - 0.07, -0.66, 0.36, x + 0.07, 0.66, 0.38, "gd_steel", col=c)
        box(g, x - 0.012, -0.66, 0.38, x + 0.012, 0.66, 0.49, "gd_steel", col=c)
        box(g, x - 0.04, -0.66, 0.49, x + 0.04, 0.66, 0.53, "gd_steel", col=(c[0] * 1.15, c[1] * 1.15, c[2] * 1.15))
    return g


def pile_clay(size):
    g = C.Geo()
    r, h = ((0.45, 0.24), (0.65, 0.42), (0.84, 0.62))[size - 1]
    g.lathe([(r, 0.0), (r * 0.78, h * 0.5), (r * 0.42, h * 0.9), (0.0, h)], "wk_clay", axis="z", n=18, cap0=False, cap1=False)
    rng = np.random.default_rng(610 + size)
    for k in range(10 * size):
        a = float(rng.uniform(0, 2 * math.pi))
        rr = float(np.sqrt(rng.uniform(0, 1))) * r * 0.9
        z = h * (1 - (rr / r) ** 1.4)
        t = float(rng.uniform(0.86, 1.08))
        AG.lump(g, (rr * math.cos(a), rr * math.sin(a), z), float(rng.uniform(0.05, 0.09)) * (1 + 0.3 * size), "wk_clay", (t, t, t * 0.97), rng, squash=0.6)
    return g


def pile_bricks(size):
    g = C.Geo()
    rng = np.random.default_rng(620 + size)
    if size == 1:
        brick_pallet(g, 0.0, 0.0, 3, rng, scale=0.62)
    elif size == 2:
        brick_pallet(g, -0.18, -0.18, 6, rng, scale=0.62)
        brick_pallet(g, 0.32, 0.36, 3, rng, scale=0.62)
    else:
        for (x, y, c) in ((-0.38, -0.38, 9), (0.38, -0.38, 7), (-0.38, 0.38, 7), (0.38, 0.38, 10)):
            brick_pallet(g, x, y, c, rng, scale=0.66)
    return g


def pile_steel(size):
    g = C.Geo()
    rng = np.random.default_rng(630 + size)
    layers = {1: 1, 2: 2, 3: 4}[size]
    z = 0.0
    for s in (-0.5, 0.5):
        box(g, s * 0.7 - 0.07, -0.8, z, s * 0.7 + 0.07, 0.8, z + 0.1, "wk_sticker", col=tone(rng, 0.1))
    z = 0.1
    for l in range(layers):
        n = 4 if l % 2 == 0 else 3
        for k in range(n):
            y = -(n - 1) * 0.19 + k * 0.38
            i_beam(g, (-0.84, y, z), (0.84, y, z), 0.2, 0.15, col=tone(rng, 0.1))
        z += 0.2
    return g


for _s in (1, 2, 3):
    for _k, _fn in (("clay", pile_clay), ("bricks", pile_bricks), ("steel", pile_steel)):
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


def review_works(quick=False):
    """The three works of the second age with the first age's ironworks beside them for the family, a siding along the
    banks, a clay train and an iron train, at the game camera's 12 tiles and the 40-tile view."""
    import review as R
    out = os.path.join(C.OUT, "age2")
    C.clear_scene()
    AG._cache.clear()
    WK._cache.clear()
    h = lambda px, py: 0
    R.ground(-20, -14, 40, 30, h)
    put = AG.put
    # the clay pit at the left, its open side to a siding; the brickworks; the steelworks; the ironworks beyond
    px, py = -9.0 * T, 0.0
    put("wk_claypit", px, py)
    put("wk_claypit_clay_3", px, py)
    put("wk_claypit_tub", px + 0.45 * (INC_HEAD - INC_FOOT)[0], py, 0.45 * (INC_HEAD - INC_FOOT)[2])
    AG.put_crane(px, py, CP_CRANE, 210.0)
    bx, by = -2.0 * T, 0.0
    put("wk_brickworks", bx, by)
    put("wk_brickworks_clay_3", bx, by)
    put("wk_brickworks_bricks_3", bx, by)
    AG.put_crane(bx, by, BW_CRANE, -30.0, drop=2.8, load="bricks")
    sx, sy = 6.0 * T, 0.0
    put("wk_steelworks", sx, sy)
    put("wk_steelworks_iron_3", sx, sy)
    put("wk_steelworks_coal_4", sx, sy)
    put("wk_steelworks_steel_3", sx, sy)
    put("wk_steelworks_converter", sx + SW_CONV[0], sy + SW_CONV[1], SW_CONV[2], pitch=math.radians(-35.0))
    AG.put_crane(sx, sy, SW_CRANE, 60.0)
    ix, iy = 6.0 * T, 6.0 * T
    put("wk_ironworks", ix, iy)
    put("wk_ironworks_ore_3", ix, iy)
    put("wk_ironworks_coal_3", ix, iy)
    put("wk_ironworks_iron_3", ix, iy)
    WK.forest(-250.0, 130.0, 300.0, 260.0, 7, density=0.18)
    line = [(x, -2.0) for x in range(-12, 13)]
    R.place(R.layout([line, [(-7.0, -1.5 + k) for k in range(4)]], h))
    y = -2.0 * T
    for i, (kind, load) in enumerate((("veh_wagon_empty", "veh_load_clay"), ("veh_wagon_empty", "veh_load_clay"), ("veh_wagon_empty", "veh_load_clay"),
                                      ("veh_wagon_log", "veh_load_iron"), ("veh_wagon_log", "veh_load_iron"))):
        AG.wagon(kind, load, -80.0 + i * 8.0 if i < 3 else 60.0 + i * 8.0, y, 0.0)
    for i, k in enumerate(["st_goods_clay_1_l", "st_goods_clay_3_l", "st_goods_bricks_1_l", "st_goods_bricks_3_l", "st_goods_steel_1_l", "st_goods_steel_3_l"]):
        put(k, (-4.0 + i) * T, -4.5 * T)
    for i, k in enumerate(["gd_clay", "gd_bricks", "gd_steel", "gd_iron"]):
        put(k, 4.0 * T + i * 2.6, -4.5 * T)
    for i, k in enumerate(["gd_pile_clay_3", "gd_pile_bricks_3", "gd_pile_steel_3", "gd_pile_clay_1", "gd_pile_bricks_1", "gd_pile_steel_1"]):
        put(k, 4.0 * T + i * 2.2, -5.2 * T)
    for i, k in enumerate(["wk_crane_load_clay", "wk_crane_load_bricks"]):
        put(k, 8.0 * T + i * 3.0, -4.5 * T, 2.0)
    C.review_world(sun_el=38.0, sun_az=140.0)
    shots = [("works_12", (-1.5 * T, 0.0, 4.0), 12 * T, -30.0), ("claypit_6", (px + 2.0, 0.0, 2.0), 5.0 * T, -30.0),
             ("brick_6", (bx, by, 5.0), 6.0 * T, -30.0), ("steel_6", (sx, sy, 6.0), 7.0 * T, -30.0), ("works_40", (0.0, 2.0 * T, 0.0), 40 * T, -30.0),
             ("steel_iron_12", (sx, 3.0 * T, 5.0), 12 * T, -30.0), ("claypit_back_5", (px, 0.0, 2.0), 4.5 * T, 150.0),
             ("brick_back_6", (bx, by, 5.0), 6.0 * T, 150.0), ("steel_back_7", (sx, sy, 6.0), 7.0 * T, 150.0),
             ("steel_open_3", (sx + 3.0, sy - 12.0, 4.0), 2.6 * T, -20.0), ("goods_6", (0.5 * T, -4.6 * T, 1.0), 9.0 * T, -30.0)]
    if quick:
        shots = shots[:5]
    AG.shoot(out, shots)


def review_levels():
    import review as R
    out = os.path.join(C.OUT, "age2")
    C.clear_scene()
    AG._cache.clear()
    WK._cache.clear()
    R.ground(-14, -10, 28, 20, lambda px, py: 0)
    for lv in range(5):
        AG.put(f"wk_claypit_clay_{lv}", -90.0 + lv * 16.0, 60.0)
        AG.put(f"wk_brickworks_bricks_{lv}", -100.0 + lv * 14.0, 20.0)
        AG.put(f"wk_brickworks_clay_{lv}", -20.0 + lv * 12.0, 40.0)
        AG.put(f"wk_steelworks_steel_{lv}", -100.0 + lv * 16.0, -30.0)
        AG.put(f"wk_steelworks_iron_{lv}", 40.0 + lv * 14.0, -40.0)
    C.review_world(sun_el=38.0, sun_az=140.0)
    AG.shoot(out, [("levels", (-20.0, 10.0, 1.0), 14 * T, -30.0)])


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    rev = next((a[7:] for a in argv if a.startswith("review=")), "")
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    for r in rev.split(","):
        if r and ("review_" + r) in globals():
            globals()["review_" + r](quick="quick" in argv) if r == "works" else globals()["review_" + r]()
