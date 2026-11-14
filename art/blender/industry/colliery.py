"""industry_colliery: a small colliery in hill country, about 1905, on 3 x 3 tiles (23 m square inside the margin).

Front (-Y) is the yard's railway side. From the game camera (south-west, looking north-east):
  - the pit: a timber headframe over the shaft at (-4, -0.6), its two sheave wheels 13.6 m up (rotor parts, turning
    opposite ways: one cage rises while the other falls), the bank deck at 4.4 m with tubs on it and a cage at the bank;
  - behind it the winding engine house (brick, tall round-headed windows, the ropes going in high in its gable), the
    boiler house beside it and the chimney behind that;
  - the screens on timber trestles over the colliery's own siding, chutes dropping into the wagons standing under them;
  - the spoil tip at the back right, a tub way climbing to it on trestles and a tub tipping at its end;
  - a lamp room by the gate, pit props stacked, a land-sale heap with a cart, cinders, coal dust, black puddles.
"""
import math
import random

import numpy as np

import ik
from ik import Z, jit, srgb, mats, vg, pt, rf

AID = "industry_colliery"
SHEAVE_ID = "industry_colliery_sheave"
SX, SY = -4.0, -0.6          # shaft centre
R_SHEAVE = 1.5
Z_AXLE = 13.6
Y_AXLE = SY + R_SHEAVE        # the cage ropes hang from the front of the wheels
X_SHEAVES = (SX - 0.85, SX + 0.85)
Z_BANK = 4.4


def sheave(seed=7):
    """One sheave wheel at its hub, turning about X: a grooved rim, eight spokes, a hub on its shaft."""
    g = vg.Geo(seed)
    rng = random.Random(seed)
    R = R_SHEAVE
    g.push(vg.frame((0, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    col = jit(srgb("#2B2B2A"), rng, 0.05)
    g.lathe([(R - 0.14, -0.07), (R + 0.05, -0.08), (R + 0.05, -0.05), (R - 0.03, -0.014), (R - 0.03, 0.014), (R + 0.05, 0.05), (R + 0.05, 0.08), (R - 0.14, 0.07),
             (R - 0.14, -0.07)], 40, "m_iron", col, cap_ends=False)
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        c, s = math.cos(a), math.sin(a)
        g.beam((0.2 * c, 0.2 * s, 0), ((R - 0.12) * c, (R - 0.12) * s, 0), 0.075, 0.12, "m_iron", jit(col, rng, 0.04), up=(0, 0, 1), taper=0.7)
    g.lathe([(0.0, -0.2), (0.25, -0.2), (0.27, -0.15), (0.27, 0.15), (0.25, 0.2), (0.0, 0.2)], 14, "m_iron", col)
    g.lathe([(0.0, -0.55), (0.085, -0.55), (0.085, 0.55), (0.0, 0.55)], 10, "m_iron", jit(ik.RUST, rng, 0.05))
    g.pop()
    return g


def _building(x0, y0, x1, y1, zp, pitch, axis, seed, hip=(0.0, 0.0), oh=0.3, verge=(0.25, 0.25), sag=0.05, story=None):
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, pitch, axis, hip, oh=oh, verge=verge, verge_kind=("plain", "plain"), sag=sag, seed=seed)
    roofp.story = story or dict(new=0.06, slip=0.025, missing=1, patch=True)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)
    return roofp, sh


def _finish(g, rng, sh, roofp, zp, kind="slate", tint=(0.9, 0.9, 0.92), soot=0.82, plinth=0.7, quoins=True, pipes=True):
    def shade(v):
        t = min(max(v[2] / 1.6, 0.0), 1.0)
        up = min(max((v[2] - zp + 1.0) / 1.5, 0.0), 1.0)
        return (0.74 + 0.26 * t * t * (3 - 2 * t)) * (1.0 - (1.0 - soot) * up)

    def mat(k, s, z):
        return ("m_brick_red", (0.86, 0.84, 0.82) if z < plinth else (1.0, 1.0, 1.0))
    sh.build(g, mat, clip=roofp.wall_clip(), zsplit=[plinth, zp], uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.0)
    pt.band(g, sh, plinth, 0.12, 0.04, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04))
    if quoins:
        pt.quoins(g, sh, corners=(0, 1, 2, 3), z0=plinth + 0.12, z1=zp - 0.05, col=jit(mats.srgb("#B9B2A2"), rng, 0.04))
    info = rf.build(g, [roofp], rf.style(kind, tint, var=0.2), seed=roofp.seed)
    if pipes:
        for (a, b, out, gut, piece) in info["eaves"]:
            if gut and np.linalg.norm(b - a) > 3:
                t = (b - a) / np.linalg.norm(b - a)
                pt.downpipe(g, a + out * 0.045 - Z * 0.11 + t * 0.15, tuple((a + t * 0.4 - out * (piece.oh - 0.065))[:2]), kick=(out[0], out[1]))
    return info


def engine_house(g, rng):
    """The winding engine house: a tall brick box, gable to the headframe, round-headed windows, the ropes going in high up."""
    x0, x1, y0, y1, zp = -7.0, -1.0, 5.4, 11.1, 7.4
    roofp, sh = _building(x0, y0, x1, y1, zp, 33.0, "y", 31, verge=(0.22, 0.22), sag=0.06)
    fr_holes = [sh.opening(0, (x - x0), 0.55, 6.2, 0.6, reveal=0.4) for x in X_SHEAVES]
    fr_front = sh.opening(0, 3.0, 1.15, 1.2, 3.2, arch="round", arch_n=10, reveal=0.3)
    side = []
    for wall in (1, 3):
        for s in (1.55, 4.15):
            side.append(sh.opening(wall, s, 1.3, 1.5, 3.9, arch="round", arch_n=10, reveal=0.32))
    fr_door = sh.opening(2, 1.6, 1.25, 0.0, 2.4, arch="seg", rise=0.18, arch_n=10, reveal=0.3)
    fr_oc = sh.opening(0, 3.0, 0.7, zp + 0.15, 0.6, arch="round", arch_n=10, reveal=0.3)
    info = _finish(g, rng, sh, roofp, zp, "slate", (0.86, 0.86, 0.9))
    for f in fr_holes:
        g.push(f)
        g.box((-0.4, 0.4, -0.1), (0.4, 0.42, 0.8), "nosnow_interior", (0.01, 0.01, 0.01))
        g.box((-0.4, -0.04, -0.12), (0.4, 0.3, 0.0), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
        g.pop()
    g.push(fr_front)
    ik.arched_window(g, 1.15, 3.2, 0.575, rng, nx=3, nz=7)
    g.pop()
    for f in side:
        g.push(f)
        ik.arched_window(g, 1.3, 3.9, 0.65, rng, nx=3, nz=8, broken=0.05)
        g.pop()
    g.push(fr_oc)
    ik.arched_window(g, 0.7, 0.6, 0.35, rng, nx=2, nz=2, sill=True)
    g.pop()
    g.push(fr_door)
    pt.door(g, 1.25, 2.4, rng, col=jit(srgb("#3A3F38"), rng, 0.06), frame_col=jit(srgb("#3A3F38"), rng, 0.05), planks=True, steps=1, worn=0.25)
    g.pop()
    # stone gable copings would be a mason's job; here the slates oversail. The exhaust pipe through the roof, its steam
    zr = roofp.height(-2.2, 9.6)
    ik.pipe(g, [(-2.2, 9.6, zr - 0.5), (-2.2, 9.6, zr + 2.6)], 0.12, jit(ik.SOOT, rng, 0.05))
    g.lathe([(0.12, 0.0), (0.2, 0.05), (0.2, 0.25), (0.16, 0.3), (0.12, 0.28)], 10, "m_iron", ik.SOOT, center=(-2.2, 9.6, zr + 2.6), cap_ends=False)
    g.anchor("steam_a", (-2.2, 9.6, zr + 2.9))
    # a ridge ventilator
    zrid = roofp.z_ridge
    g.box((-4.35, 7.2, zrid - 0.2), (-3.65, 9.4, zrid + 0.55), "m_timber", jit(ik.TAR, rng, 0.05))
    g.box((-4.5, 7.05, zrid + 0.55), (-3.5, 9.55, zrid + 0.62), "m_iron", jit(srgb("#4A4A4C"), rng, 0.05))
    for k in range(6):
        yy = 7.3 + k * 0.36
        for sx in (-1, 1):
            g.beam((-4.0 + sx * 0.37, yy, zrid + 0.08), (-4.0 + sx * 0.37, yy + 0.24, zrid + 0.45), 0.03, 0.12, "m_timber", jit(ik.TAR, rng, 0.05), up=(sx, 0, 0))
    return roofp


def boiler_house(g, rng):
    """Lower, with a corrugated iron roof, the firing doors open on its gable to the yard and a coal heap in front."""
    x0, x1, y0, y1, zp = -11.15, -7.05, 1.0, 8.55, 4.4
    sh = pt.Shell(x0, y0, x1, y1, -0.15, zp + (x1 - x0) / 2 * math.tan(math.radians(24)))
    fr = sh.opening(0, 2.05, 2.2, 0.0, 2.7, arch="seg", rise=0.3, arch_n=10, reveal=0.3)
    wins = [sh.opening(3, s, 0.9, 1.6, 1.4, arch="seg", rise=0.14, arch_n=10, reveal=0.24) for s in (1.4, 3.6, 5.8)]
    th = math.radians(24)
    zr = zp + (x1 - x0) / 2 * math.tan(th)
    xm = (x0 + x1) / 2
    clip = [((-math.sin(th), 0, math.cos(th)), -math.sin(th) * x0 + math.cos(th) * zp), ((math.sin(th), 0, math.cos(th)), math.sin(th) * x1 + math.cos(th) * zp)]

    def shade(v):
        t = min(max(v[2] / 1.6, 0.0), 1.0)
        return 0.7 + 0.3 * t

    sh.build(g, ("m_brick_red", jit((0.95, 0.93, 0.92), rng, 0.03)), clip=[(np.array(n), d - 0.02) for n, d in clip], zsplit=[0.6, zp], uvoff=(rng.uniform(0, 2), 0), shade=shade,
             cell=2.0)
    pt.band(g, sh, 0.6, 0.1, 0.03, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04))
    # the roof: corrugated sheets on both slopes, each sheet its own shade of rust, a rolled ridge
    oh = 0.25
    for sgn in (-1, 1):
        xe = x0 - oh * math.cos(th) if sgn < 0 else x1 + oh * math.cos(th)
        ze = zp - oh * math.sin(th)
        nsh = int((y1 - y0 + 0.4) / 0.76) + 1
        for k in range(nsh):
            ya = y0 - 0.2 + k * (y1 - y0 + 0.4) / nsh
            yb = ya + (y1 - y0 + 0.4) / nsh + 0.02
            c = jit((0.92, 0.9, 0.88), rng, 0.12, 0.04)
            lift = rng.uniform(0.0, 0.012)
            a = (xe, ya, ze + lift)
            b = (xe, yb, ze + lift)
            cc = (xm, yb, zr + 0.02 + lift)
            if sgn < 0:
                ik.corrugated(g, b, a, (xm, ya, zr + 0.02 + lift), c)
            else:
                ik.corrugated(g, a, b, cc, c)
    g.beam((xm, y0 - 0.22, zr + 0.06), (xm, y1 + 0.22, zr + 0.06), 0.3, 0.06, "m_iron", jit(srgb("#4A4744"), rng, 0.05), up=Z)
    # the shell is open at the -X... no: wall 1 (x1) is the engine house's side; inside dark
    g.push(fr)
    g.add([(-1.4, 4.0, -0.05), (1.4, 4.0, -0.05), (1.4, 4.0, 3.2), (-1.4, 4.0, 3.2), (-1.4, 0.3, -0.05), (1.4, 0.3, -0.05), (1.4, 0.3, 3.2), (-1.4, 0.3, 3.2)],
          [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", (0.03, 0.025, 0.02))
    # two boiler fronts in the gloom, one firing door glowing
    for bx in (-0.55, 0.55):
        g.push(vg.frame((bx, 2.2, 1.1), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
        g.lathe([(0.0, 0.0), (0.5, 0.0), (0.52, 0.05), (0.52, 0.1), (0.0, 0.1)], 14, "m_iron", (0.06, 0.055, 0.05))
        g.pop()
        g.box((bx - 0.17, 2.08, 0.72), (bx + 0.17, 2.12, 0.92), "emit_hearth" if bx < 0 else "m_iron", (1, 1, 1) if bx < 0 else (0.05, 0.05, 0.05))
    g.anchor("light_firing", (-0.55, 1.6, 0.9))
    g.pop()
    for f in wins:
        g.push(f)
        ik.arched_window(g, 0.9, 1.4, 0.14, rng, nx=3, nz=4, broken=0.1)
        g.pop()
    # safety-valve steam
    g.anchor("steam_b", (-9.4, 6.4, zr + 1.2))
    ik.pipe(g, [(-9.4, 6.4, zr - 0.3), (-9.4, 6.4, zr + 1.1)], 0.07, ik.SOOT)


def office(g, rng):
    """The lamp room and the manager's office by the gate: one storey, slate, a chimney smoking."""
    x0, x1, y0, y1, zp = -11.15, -7.6, -4.6, -1.1, 3.1
    roofp, sh = _building(x0, y0, x1, y1, zp, 35.0, "x", 41, verge=(0.22, 0.22), sag=0.04)
    d = sh.opening(0, 1.0, 0.95, 0.0, 2.05, reveal=0.2)
    w1 = sh.opening(0, 2.6, 0.95, 1.0, 1.2, reveal=0.18)
    w2 = sh.opening(1, 1.7, 0.95, 1.0, 1.2, reveal=0.18)
    _finish(g, rng, sh, roofp, zp, "slate", (0.86, 0.86, 0.9), plinth=0.5, quoins=False)
    g.push(d)
    pt.door(g, 0.95, 2.05, rng, col=jit(mats.DOOR["bottle"], rng, 0.06), frame_col=mats.WHITE, planks=True, steps=1, worn=0.3, anchor="door")
    g.pop()
    for f in (w1, w2):
        g.push(f)
        pt.window(g, 0.95, 1.2, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="stone", interior="blind", worn=0.4)
        g.pop()
    pt.chimney(g, -10.1, -2.85, roofp.height(-10.1, -2.85) - 0.5, roofp.z_ridge + 0.9, 0.55, 0.5, "m_brick_red", (0.8, 0.74, 0.72), 1, [roofp], rng, "chimney_b")
    # the lamp-room hatch: a little counter shutter, propped open
    g.push(w2)
    g.box((-0.5, -0.5, 1.2), (0.5, -0.05, 1.24), "m_timber", jit(ik.TAR, rng, 0.05))
    g.pop()


def headframe(g, rng):
    """The timber headframe: four battered legs round the shaft, girts and braces, back stays raking to the engine house,
    the sheave platform with its handrail, a ladder, the ropes."""
    tim = "m_timber_bare"
    col = (0.62, 0.58, 0.55)          # pitch pine, tarred long ago and sooted since
    xl, xr = SX - 1.55, SX + 1.55
    yf, yb = SY - 1.7, SY + 3.0
    zt = Z_AXLE - 0.75                 # the platform
    top = {(sx, sy): np.array([SX + sx * 1.25, (Y_AXLE - 1.75 if sy < 0 else Y_AXLE + 1.05), zt]) for sx in (-1, 1) for sy in (-1, 1)}
    foot = {(sx, sy): np.array([SX + sx * 2.05, (yf - 0.55 if sy < 0 else yb + 0.2), -0.15]) for sx in (-1, 1) for sy in (-1, 1)}
    for k in top:
        g.beam(foot[k], top[k], 0.28, 0.28, tim, jit(col, rng, 0.07), up=(1, 0, 0))
        # a stone pad under each leg
        g.box(foot[k] + (-0.4, -0.4, -0.1), foot[k] + (0.4, 0.4, 0.42), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)

    def at(k, z):
        f, t = foot[k], top[k]
        return f + (t - f) * (z - f[2]) / (t[2] - f[2])
    levels = [Z_BANK - 0.2, 7.8, 10.6, zt - 0.3]
    for z in levels:
        for (a, b) in (((-1, -1), (1, -1)), ((-1, 1), (1, 1)), ((-1, -1), (-1, 1)), ((1, -1), (1, 1))):
            g.beam(at(a, z), at(b, z), 0.16, 0.2, tim, jit(col, rng, 0.07), up=Z)
    for i in range(len(levels) - 1):
        za, zb = levels[i], levels[i + 1]
        for j, (a, b) in enumerate((((-1, -1), (1, -1)), ((-1, 1), (1, 1)), ((-1, -1), (-1, 1)), ((1, -1), (1, 1)))):
            # one diagonal per face and stage, leaning alternately, as a millwright braced it
            if (i + j) % 2:
                a, b = b, a
            g.beam(at(a, za + 0.12), at(b, zb - 0.12), 0.08, 0.14, tim, jit(col, rng, 0.07), up=Z)
    # back stays: they take the pull of the ropes
    for sx in (-1, 1):
        a = np.array([SX + sx * 1.15, Y_AXLE + 0.9, zt - 0.4])
        b = np.array([SX + sx * 1.9, 4.75, -0.15])
        g.beam(a, b, 0.27, 0.27, tim, jit(col, rng, 0.07), up=(1, 0, 0))
        g.box(b + (-0.45, -0.45, -0.1), b + (0.45, 0.45, 0.45), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)
        for f in (0.35, 0.68):
            p = a + (b - a) * f
            g.beam(p, at((sx, 1), p[2]), 0.1, 0.16, tim, jit(col, rng, 0.07), up=Z)
    # the platform: decking with slots for the wheels, bearers, plummer blocks, handrail
    px0, px1 = SX - 1.6, SX + 1.6
    py0, py1 = Y_AXLE - 1.95, Y_AXLE + 1.3
    for k in range(int((px1 - px0) / 0.24)):
        xa = px0 + k * 0.24
        if any(abs(xa + 0.12 - xs) < 0.22 for xs in X_SHEAVES):
            continue
        g.box((xa + 0.005, py0, zt), (xa + 0.235, py1, zt + 0.06), tim, jit(col, rng, 0.1))
    for xs in X_SHEAVES:
        for sx in (-1, 1):
            g.box((xs + sx * 0.6 - 0.13, py0 + 0.1, zt - 0.3), (xs + sx * 0.6 + 0.13, py1 - 0.1, zt + 0.42), tim, jit(col, rng, 0.06))
            g.box((xs + sx * 0.6 - 0.14, Y_AXLE - 0.22, zt + 0.42), (xs + sx * 0.6 + 0.14, Y_AXLE + 0.22, Z_AXLE - 0.05), "m_iron", jit(ik.SOOT, rng, 0.05), bevel=True)
        g.beam((xs - 0.62, Y_AXLE, Z_AXLE), (xs + 0.62, Y_AXLE, Z_AXLE), 0.11, 0.11, "m_iron", ik.SOOT, up=Z)
    for (a, b) in (((px0, py0), (px1, py0)), ((px1, py0), (px1, py1)), ((px1, py1), (px0, py1)), ((px0, py1), (px0, py0))):
        L = math.dist(a, b)
        n = max(2, int(L / 1.3))
        for i in range(n + 1):
            x = a[0] + (b[0] - a[0]) * i / n
            y = a[1] + (b[1] - a[1]) * i / n
            g.beam((x, y, zt + 0.05), (x, y, zt + 1.05), 0.07, 0.07, tim, jit(col, rng, 0.08), up=(1, 0, 0))
        for zz in (0.55, 1.05):
            g.beam((a[0], a[1], zt + zz), (b[0], b[1], zt + zz), 0.06, 0.08, tim, jit(col, rng, 0.08), up=Z)
    # a ladder up the right front leg, from the bank to the platform
    k = (1, -1)
    ik.pt.ladder(g, at(k, Z_BANK + 0.1) + (0.3, -0.25, 0), at(k, zt) + (0.3, -0.25, 0.9), rng, w=0.42)
    # the ropes: over each wheel from the engine house, and down into the shaft; the wrap over the top of the wheel
    for i, xs in enumerate(X_SHEAVES):
        R = R_SHEAVE - 0.01
        P = np.array([5.62, 6.5])
        d = P - np.array([Y_AXLE, Z_AXLE])
        a0 = math.atan2(d[1], d[0]) + math.acos(R / np.linalg.norm(d))      # where the rope from the engine house meets the wheel
        arc = [(xs, Y_AXLE + R * math.cos(a), Z_AXLE + R * math.sin(a)) for a in np.linspace(a0, math.radians(180), 9)]
        ik.rope(g, [(xs, 5.62, 6.5)] + arc[:1])
        ik.rope(g, arc)
        zc = Z_BANK + 2.35 if i == 0 else Z_BANK - 0.5
        ik.rope(g, [arc[-1], (xs, Y_AXLE - R, zc)])
    # the cage at the bank (left), its rope's chains; the other cage is down the shaft
    cx = X_SHEAVES[0]
    cc = jit(srgb("#34332F"), rng, 0.05)
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((cx + sx * 0.6 - 0.04, SY + sy * 0.5 - 0.04, Z_BANK), (cx + sx * 0.6 + 0.04, SY + sy * 0.5 + 0.04, Z_BANK + 2.2), "m_iron", cc)
        g.box((cx + sx * 0.6 - 0.04, SY - 0.5, Z_BANK + 1.0), (cx + sx * 0.6 + 0.04, SY + 0.5, Z_BANK + 1.06), "m_iron", cc)
    g.box((cx - 0.66, SY - 0.56, Z_BANK + 2.2), (cx + 0.66, SY + 0.56, Z_BANK + 2.28), "m_iron", cc)
    g.box((cx - 0.66, SY - 0.56, Z_BANK - 0.02), (cx + 0.66, SY + 0.56, Z_BANK + 0.04), "m_iron", cc)
    for sx in (-1, 1):
        ik.rope(g, [(cx + sx * 0.5, SY, Z_BANK + 2.28), (cx, SY, Z_BANK + 2.35)], r=0.014)
    ik.tub(g, (cx, SY, Z_BANK + 0.04), 0, rng, load=True)
    # guides: timber runners either side of each cage, down the shaft
    for xs in X_SHEAVES:
        for sy in (-1, 1):
            g.box((xs - 0.07, SY + sy * 0.62 - 0.05, Z_BANK - 0.3), (xs + 0.07, SY + sy * 0.62 + 0.05, zt - 0.3), tim, jit(col, rng, 0.06))


def bank(g, rng):
    """The pit bank: a timber deck round the shaft at 4.4 m on trestles, tub rails from the cage to the screens, a bridge
    across to the screens, a railing, tubs waiting."""
    tim = "m_timber_bare"
    col = (0.44, 0.42, 0.4)            # the deck of a pit bank: black with coal dust
    x0, x1, y0, y1 = -7.0, -0.6, -3.1, 1.9
    zt = Z_BANK
    for k in range(int((x1 - x0) / 0.26)):
        xa = x0 + k * 0.26
        spans = [(y0, y1)]
        if X_SHEAVES[1] - 0.75 < xa + 0.13 < X_SHEAVES[1] + 0.75:
            spans = [(y0, SY - 0.75), (SY + 0.75, y1)]        # the open shaft where the other cage is down
        for (ya, yb) in spans:
            g.box((xa + 0.006, ya + rng.uniform(-0.03, 0.03), zt - 0.07), (xa + 0.254, yb + rng.uniform(-0.03, 0.03), zt), tim, jit(col, rng, 0.12, 0.03), uvrot=True,
                  uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
    for xb in (x0 + 0.25, x1 - 0.35):
        ik.trestle(g, xb, (y0 + y1) / 2, zt - 0.07, (y1 - y0) - 0.8, rng, along="x", col=col)
    for yb in (y0 + 0.15, y1 - 0.15):
        g.beam((x0, yb, zt - 0.2), (x1, yb, zt - 0.2), 0.22, 0.3, tim, jit(col, rng, 0.06), up=Z)
    # railing along the open edges
    for (a, b) in (((x0, y0), (x1 - 2.4, y0)), ((x0, y0), (x0, y1)), ((x0, y1), (x1, y1))):
        L = math.dist(a, b)
        n = max(2, int(L / 1.6))
        for i in range(n + 1):
            x = a[0] + (b[0] - a[0]) * i / n
            y = a[1] + (b[1] - a[1]) * i / n
            g.beam((x, y, zt), (x, y, zt + 1.0), 0.08, 0.08, tim, jit(col, rng, 0.08), up=(1, 0, 0))
        g.beam((a[0], a[1], zt + 1.0), (b[0], b[1], zt + 1.0), 0.07, 0.09, tim, jit(col, rng, 0.08), up=Z)
    # the bridge to the screens
    for k in range(10):
        ya = -5.3 + k * 0.33
        g.box((x1 - 0.1, ya + 0.004, zt - 0.07), (0.6, ya + 0.326, zt), tim, jit(col, rng, 0.12, 0.03))
    ik.trestle(g, -0.1, -4.6, zt - 0.07, 1.6, rng, along="y", col=col)
    # tub rails: cage -> along the deck -> over the bridge -> into the screens
    path = [(X_SHEAVES[0] + 0.7, SY, zt), (-1.6, SY, zt), (-0.6, -2.4, zt), (-0.2, -4.4, zt), (0.9, -4.4, zt)]
    for a, b in zip(path[:-1], path[1:]):
        ik.tramrails(g, a, b, rng, sleepers=False)
    for (p, h) in (((-2.4, SY, zt), 0), ((-3.3, SY, zt), 0), ((-0.35, -3.6, zt), -76)):
        ik.tub(g, p, h, rng, load=True)
    ik.tub(g, (-6.0, 1.1, zt), 90, rng, load=False)
    ik.tub(g, (-6.0, 0.0, zt), 90, rng, load=False)
    # the shaft collar under the deck: a brick ring at ground level, fenced
    g.lathe([(1.25, -0.2), (1.25, 0.9), (1.05, 0.9), (1.05, 0.5)], 16, "m_brick_red", (0.6, 0.56, 0.54), center=(SX, SY, 0.0), cap_ends=False, squash=(1.25, 0.95))
    g.add([(SX + 1.3 * math.cos(a), SY + 1.0 * math.sin(a), 0.5) for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)], [tuple(range(16))], "nosnow_interior", (0.008, 0.008, 0.008))


def screens(g, rng):
    """The screens: a timber-framed shed clad in corrugated iron on trestles over the siding, chutes into the wagons."""
    x0, x1, y0, y1 = 0.4, 8.2, -8.95, -3.45
    zf, ze = Z_BANK, 8.0
    th = math.radians(22)
    ym = (y0 + y1) / 2
    zr = ze + (y1 - y0) / 2 * math.tan(th)
    tim, col = "m_timber_bare", (0.6, 0.57, 0.54)
    # trestle legs either side of the track, braced
    for xb in (x0 + 0.25, 2.9, 5.6, x1 - 0.25):
        for yb in (y0 + 0.2, y1 - 0.2):
            g.beam((xb, yb, -0.15), (xb, yb, zf - 0.25), 0.3, 0.3, tim, jit(col, rng, 0.06), up=(1, 0, 0))
            g.box((xb - 0.35, yb - 0.35, -0.12), (xb + 0.35, yb + 0.35, 0.35), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)
        g.beam((xb, y0 + 0.2, zf - 0.6), (xb, y1 - 0.2, zf - 0.6), 0.26, 0.4, tim, jit(col, rng, 0.06), up=Z)
    for yb in (y0 + 0.2, y1 - 0.2):
        g.beam((x0, yb, zf - 0.25), (x1, yb, zf - 0.25), 0.3, 0.42, tim, jit(col, rng, 0.06), up=Z)
        for (xa, xb) in ((x0 + 0.25, 2.9), (2.9, 5.6), (5.6, x1 - 0.25)):
            g.beam((xa, yb, 0.6), (xb, yb, zf - 0.7), 0.12, 0.22, tim, jit(col, rng, 0.06), up=(0, 1, 0))
    g.box((x0, y0, zf - 0.12), (x1, y1, zf), tim, jit(col, rng, 0.05))
    # walls: corrugated sheets on studs, windows along the front and the east end, a door from the bridge at the west end
    def sheets(a, b, za, zb, holes=(), tilt=0.0):
        a, b = np.asarray(a, float), np.asarray(b, float)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        n = np.array([t[1], -t[0], 0.0])
        cuts = np.arange(0.0, L + 1e-6, 0.76)
        if cuts[-1] < L - 0.05:
            cuts = np.append(cuts, L)
        for i in range(len(cuts) - 1):
            s0, s1 = cuts[i], cuts[i + 1]
            spans = [(za, zb)]
            for (h0, h1, hz0, hz1) in holes:
                if s1 > h0 and s0 < h1:
                    nxt = []
                    for (q0, q1) in spans:
                        if hz0 > q0:
                            nxt.append((q0, min(hz0, q1)))
                        if hz1 < q1:
                            nxt.append((max(hz1, q0), q1))
                    spans = nxt
            c = jit((0.9, 0.88, 0.86), rng, 0.14, 0.05)
            off = n * rng.uniform(0.0, 0.012)
            for (q0, q1) in spans:
                if q1 - q0 < 0.04:
                    continue
                pa = np.array([*(a[:2] + t[:2] * s0), q0]) + off
                pb = np.array([*(a[:2] + t[:2] * s1), q0]) + off
                pc = np.array([*(a[:2] + t[:2] * s1), q1]) + off
                ik.corrugated(g, pa, pb, pc, c)
    wf = [(0.9 + 1.55 * i, 1.6 + 1.55 * i, zf + 1.2, zf + 2.1) for i in range(5)]
    sheets((x0, y0, 0), (x1, y0, 0), zf - 0.1, ze, holes=wf)
    sheets((x1, y0, 0), (x1, y1, 0), zf - 0.1, ze, holes=[(1.6, 3.2, zf + 1.2, zf + 2.1)])
    sheets((x1, y1, 0), (x0, y1, 0), zf - 0.1, ze, holes=[(0.1, 1.0, zf, zf + 2.0), (2.0, 3.2, zf + 1.2, zf + 2.1), (4.4, 5.6, zf + 1.2, zf + 2.1)])
    g.push(vg.frame((x1 - 0.55, y1, zf), (-1, 0, 0), (0, -1, 0)))
    g.add([(-0.45, 0.05, 0.0), (0.45, 0.05, 0.0), (0.45, 0.05, 2.0), (-0.45, 0.05, 2.0)], [(0, 1, 2, 3)], "nosnow_interior", (0.012, 0.011, 0.01))
    g.pop()
    sheets((x0, y1, 0), (x0, y0, 0), zf - 0.1, ze, holes=[(0.6, 1.7, zf, zf + 2.1)])
    # gable triangles (corrugated, cut to the slope)
    for xg, sgn in ((x0, -1), (x1, 1)):
        pts = [(xg + sgn * 0.004, y0, ze), (xg + sgn * 0.004, y1, ze), (xg + sgn * 0.004, ym, zr)]
        if sgn < 0:
            pts = pts[::-1]
        g.add(pts, [(0, 1, 2)], "m_corrugated", jit((0.88, 0.86, 0.84), rng, 0.08), uv=[(p[1], p[2]) for p in pts])
    # windows: timber frames, small panes, some gone
    for (s0, s1, z0, z1) in wf:
        fr = vg.frame((x0 + (s0 + s1) / 2, y0, z0), (1, 0, 0), (0, 1, 0))
        g.push(fr)
        pt.window(g, s1 - s0, z1 - z0, rng, kind="fixed", panes=(3, 2), col=jit(srgb("#4A4640"), rng, 0.06), head=None, with_sill=False, interior="none",
                  damage=rng.choice([None, None, "cracked", "boarded"]))
        g.pop()
    for (fr, w, h) in ((vg.frame((x1, y0 + 2.4, zf + 1.2), (0, 1, 0), (-1, 0, 0)), 1.6, 0.9),
                       (vg.frame((x1 - 2.6, y1, zf + 1.2), (-1, 0, 0), (0, -1, 0)), 1.2, 0.9),
                       (vg.frame((x0 + (x1 - x0) - 5.0, y1, zf + 1.2), (-1, 0, 0), (0, -1, 0)), 1.2, 0.9)):
        g.push(fr)
        pt.window(g, w, h, rng, kind="fixed", panes=(3, 2), col=jit(srgb("#4A4640"), rng, 0.06), head=None, with_sill=False, interior="none")
        g.pop()
    g.push(vg.frame((x0, y1 - 1.15, zf), (0, -1, 0), (1, 0, 0)))
    g.add([(-0.55, 0.05, 0.0), (0.55, 0.05, 0.0), (0.55, 0.05, 2.1), (-0.55, 0.05, 2.1)], [(0, 1, 2, 3)], "nosnow_interior", (0.012, 0.011, 0.01))
    g.pop()
    # the roof: corrugated sheets down both slopes, a rolled ridge, a louvred ventilator
    oh = 0.3
    for sgn in (-1, 1):
        ye = y0 - oh * math.cos(th) if sgn < 0 else y1 + oh * math.cos(th)
        ze_ = ze - oh * math.sin(th)
        nsh = int((x1 - x0 + 0.5) / 0.76) + 1
        for k in range(nsh):
            xa = x0 - 0.25 + k * (x1 - x0 + 0.5) / nsh
            xb = xa + (x1 - x0 + 0.5) / nsh + 0.02
            c = jit((0.86, 0.84, 0.82), rng, 0.16, 0.05)
            lift = rng.uniform(0.0, 0.012)
            if sgn < 0:
                ik.corrugated(g, (xa, ye, ze_ + lift), (xb, ye, ze_ + lift), (xb, ym, zr + 0.02 + lift), c)
            else:
                ik.corrugated(g, (xb, ye, ze_ + lift), (xa, ye, ze_ + lift), (xa, ym, zr + 0.02 + lift), c)
    g.beam((x0 - 0.27, ym, zr + 0.06), (x1 + 0.27, ym, zr + 0.06), 0.32, 0.06, "m_iron", jit(srgb("#4A4744"), rng, 0.05), up=Z)
    for (xa, xb) in ((2.2, 3.8), (5.0, 6.6)):
        g.box((xa, ym - 0.45, zr - 0.2), (xb, ym + 0.45, zr + 0.75), "m_timber", jit(ik.TAR, rng, 0.05))
        g.box((xa - 0.12, ym - 0.6, zr + 0.75), (xb + 0.12, ym + 0.6, zr + 0.82), "m_iron", jit(srgb("#4A4744"), rng, 0.05))
        for k in range(5):
            zz = zr + 0.0 + k * 0.15
            for sy in (-1, 1):
                g.beam((xa + 0.05, ym + sy * 0.47, zz), (xb - 0.05, ym + sy * 0.47, zz), 0.12, 0.02, "m_timber", jit(ik.TAR, rng, 0.05), up=(0, sy * 0.4, 0.92))
    # chutes: steel troughs from the floor down over the track, black with coal
    for xc in (2.4, 6.0):
        g.beam((xc, -4.5, zf - 0.2), (xc, -6.05, 3.3), 0.85, 0.32, "m_iron", jit(srgb("#2E2C2A"), rng, 0.06), up=Z)
        g.box((xc - 0.3, -6.25, 3.1), (xc + 0.3, -6.0, 3.3), "m_iron", jit(srgb("#2E2C2A"), rng, 0.06))
    g.anchor("loading_a", (2.4, -6.2, 3.0))
    g.anchor("loading_b", (6.0, -6.2, 3.0))
    g.anchor("dust_screens", (4.3, -6.2, 4.0))
    return (x0, y0, x1, y1)


def tip(g, rng, pad):
    """The spoil tip at the back right, a tub way climbing to it on trestles, a tub tipping at its end."""
    cx, cy = 6.95, 6.95
    h = ik.heap(g, cx, cy, 4.0, 3.95, 3.7, "m_coal_spoil", (0.95, 0.95, 0.95), seed=55, top=0.14, segs=48, rings=16, rough=0.06, sink=0.12, rot=15, var=0.18,
                skirt=1.06, power=1.1, tint_fn=lambda V: np.where((V[:, 2] > 2.9)[:, None], (0.55, 0.55, 0.56), (1.0, 1.0, 1.0)))
    a = np.array([7.65, -3.3, Z_BANK])
    b = np.array([7.15, 5.9, h(7.15, 5.9) + 0.55])
    tim, col = "m_timber_bare", (0.64, 0.6, 0.56)
    ik.tramrails(g, a, b, rng)
    n = 4
    for i in range(n + 1):
        p = a + (b - a) * i / n
        gz = h(p[0], p[1]) if math.hypot(p[0] - cx, p[1] - cy) < 4.5 else 0.0
        if p[2] - gz > 0.6:
            ik.trestle(g, p[0], p[1], p[2] - 0.08, 1.1, rng, along="y", col=col, z0=gz - 0.12)
        elif i == n:
            for s in (-1, 1):
                g.beam((p[0] + s * 0.55, p[1], gz - 0.3), (p[0] + s * 0.55, p[1], p[2] - 0.1), 0.18, 0.18, tim, jit(col, rng, 0.06), up=(1, 0, 0))
    d = (b - a) / np.linalg.norm(b - a)
    side = np.cross(d, Z)
    for s in (-1, 1):
        g.beam(a + side * s * 0.55 - Z * 0.1, b + side * s * 0.55 - Z * 0.1, 0.18, 0.24, tim, jit(col, rng, 0.06), up=Z)
    ik.tub(g, tuple(b - d * 0.3), math.degrees(math.atan2(d[1], d[0])), rng, load=False, tilt=-38.0)
    ik.tub(g, tuple(a + (b - a) * 0.55), math.degrees(math.atan2(d[1], d[0])), rng, load=False)
    # a fan of fresh dark spoil where the tub empties
    ik.heap(g, 7.05, 7.0, 1.0, 1.3, 0.4, "m_coal_spoil", (0.45, 0.44, 0.43), seed=56, base=h(7.05, 7.0) - 0.2, rings=5, segs=16, rough=0.2, sink=0.05)
    ik.lumps(g, ik.scatter_pts(rng, 18, 7.0, 7.4, 1.4, 1.8, zfn=h), 0.09, "m_coal_spoil", (0.7, 0.68, 0.66), rng)
    return h


def yard(g, rng):
    """The colliery's ground: cinders and coal dust, black puddles, ruts, land-sale coal with a cart, pit props, the siding
    with wagons under the screens."""
    pad = ik.Pad(-11.45, 11.45, -11.45, 11.45, z=0.13, step=0.5, seed=13, relief=0.03, water=(0.32, 0.32, 0.34))
    for (x0, y0, x1, y1) in ((-6.9, 5.5, -1.1, 11.0), (-11.0, 1.1, -7.1, 8.4), (-11.0, -4.5, -7.7, -1.2)):
        pad.hole(x0, y0, x1, y1)
    for (cx, cy, rx, ry, dpt) in ((-2.3, -2.6, 1.0, 0.65, 0.09), (1.6, -1.2, 0.7, 1.0, 0.09), (3.9, -10.5, 0.9, 0.42, 0.08), (-0.8, 3.6, 0.8, 0.55, 0.09)):
        pad.dip(cx, cy, rx, ry, dpt)
    for (a, b) in (((5.5, -11.4), (0.9, -10.6)), ((5.5, -9.8), (0.9, -9.2))):
        pad.rut(a, b, 0.2, 0.05)

    def dust(X, Y):
        # coal dust: blackest under the screens and along the siding, greyer toward the tip, browner by the gate
        k = 0.62 + 0.25 * ik.smooth((np.abs(Y + 6.2) - 1.4) / 3.0)
        k = k * (1.0 - 0.25 * ik.smooth(1.0 - np.hypot(X - 4.3, Y + 6.2) / 4.5))
        return np.stack([k, k * 0.99, k * 0.97], 1)
    pad.tints.append(dust)
    pad.build(g, "m_paving_cinder", (0.82, 0.8, 0.78), var=0.2, wet=0.5)
    # coal spilt under the screens, between and beside the rails
    for xc in (2.4, 6.0):
        ik.heap(g, xc, -6.2, 1.5, 0.9, 0.22, "m_coal", (0.85, 0.85, 0.85), seed=int(xc * 10), base=pad.height(xc, -6.2) - 0.05, rings=5, segs=18, rough=0.3, sink=0.04)
        ik.lumps(g, ik.scatter_pts(rng, 26, xc, -6.2, 2.4, 1.8, zfn=pad.height), 0.06, "m_coal", (0.8, 0.8, 0.8), rng)
    return pad


def props(g, rng, pad):
    """Pit props stacked by the siding, a land-sale coal heap with a cart backed up to it, barrows, a boiler-coal heap."""
    for (cx, cy, nl, L) in ((-9.0, -10.0, 6, 2.2), (-6.0, -10.1, 5, 1.9)):
        z = pad.height(cx, cy) - 0.03
        r = 0.09
        for layer in range(nl):
            n = nl - layer + 2
            for i in range(n):
                y = cy - (n - 1) * r + i * 2 * r + rng.uniform(-0.01, 0.01)
                rr = r * rng.uniform(0.85, 1.15)
                zz = z + rr + layer * r * 1.7
                xo = rng.uniform(-0.12, 0.12)
                g.push(vg.frame((cx + xo - L / 2, y, zz), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
                g.lathe([(rr, 0.0), (rr * 0.97, L)], 7, "m_timber_bare", jit((0.95, 0.88, 0.78), rng, 0.08, 0.03), cap_ends=False, uvoff=(rng.uniform(0, 2), 0))
                ends = jit((1.0, 0.9, 0.74), rng, 0.08, 0.03)
                for (zc_, rad, flip) in ((-0.004, rr, True), (L + 0.004, rr * 0.97, False)):
                    ring = [(rad * math.cos(2 * math.pi * q / 7), rad * math.sin(2 * math.pi * q / 7), zc_) for q in range(7)]
                    g.add(ring, [tuple(reversed(range(7))) if flip else tuple(range(7))], "m_timber_bare", ends)
                g.pop()
        for sx in (-1, 1):
            g.beam((cx + sx * 0.7, cy - 0.7, z - 0.1), (cx + sx * 0.72, cy - 0.7, z + nl * r * 1.7 + 0.2), 0.1, 0.1, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=(1, 0, 0))
            g.beam((cx + sx * 0.7, cy + 0.7, z - 0.1), (cx + sx * 0.68, cy + 0.7, z + nl * r * 1.7 + 0.2), 0.1, 0.1, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=(1, 0, 0))
    # land-sale coal and the coal merchant's cart
    ik.heap(g, -1.9, -9.3, 2.1, 1.3, 1.15, "m_coal", (0.9, 0.9, 0.9), seed=71, base=pad.height(-1.9, -9.3) - 0.08, rings=8, segs=28, rough=0.16, sink=0.06, rot=8)
    ik.lumps(g, ik.scatter_pts(rng, 30, -1.9, -9.3, 3.0, 2.0, zfn=pad.height), 0.07, "m_coal", (0.85, 0.85, 0.85), rng)
    g.push(vg.translate(1.7, -10.05, pad.height(1.7, -10.05) - 0.03) @ vg.rot_z(92))
    import more
    more.cart(g, 0.0, 0.0, rng, col=jit(srgb("#3E4A3E"), rng, 0.06))
    ik.load(g, -0.58, 0.58, -0.9, 0.9, 0.76, 0.32, "m_coal", (0.85, 0.85, 0.85), seed=72, n=8)
    g.pop()
    # boiler coal in front of the firing doors, with a barrow and a shovel's worth spilt
    ik.heap(g, -9.2, -0.1, 1.5, 0.75, 0.75, "m_coal", (0.9, 0.9, 0.9), seed=73, base=pad.height(-9.2, -0.1) - 0.06, rings=7, segs=24, rough=0.18, sink=0.05)
    _barrow(g, -7.4, 0.3, 30, rng, pad)
    _barrow(g, 0.6, 0.9, -110, rng, pad, load=False)
    pt.bucket(g, -7.4, -2.0, rng)
    more.barrel(g, -7.3, -3.9, rng, h=0.85, r=0.29)


def _barrow(g, x, y, rz, rng, pad, load=True):
    """A navvy's barrow: a timber tray on a little iron wheel, two handles."""
    z = pad.height(x, y)
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    c = jit(srgb("#5A4A3A"), rng, 0.08)
    g.hexa([(-0.3, -0.35, 0.32), (0.3, -0.35, 0.32), (0.3, 0.35, 0.32), (-0.3, 0.35, 0.32), (-0.42, -0.5, 0.62), (0.42, -0.5, 0.62), (0.42, 0.45, 0.62), (-0.42, 0.45, 0.62)],
           "m_timber_bare", c, skip=("z1",))
    if load:
        ik.load(g, -0.36, 0.36, -0.42, 0.4, 0.5, 0.16, "m_coal", (0.85, 0.85, 0.85), seed=rng.randrange(999), n=5)
    for sx in (-1, 1):
        g.beam((sx * 0.25, -0.75, 0.2), (sx * 0.3, 1.0, 0.55), 0.05, 0.06, "m_timber_bare", c, up=Z)
        g.beam((sx * 0.25, 0.7, 0.55), (sx * 0.25, 0.7, 0.0), 0.04, 0.04, "m_timber_bare", c, up=(1, 0, 0))
    ik.wheel(g, (0.0, -0.78, 0.2), 0.2, rng, axis="x")
    g.pop()


def sleeper_fence(g, a, b, rng, zfn, h=1.7):
    """A boundary of old sleepers stood on end, close together, each its own height and lean, a gap here and there."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = np.linalg.norm(b - a)
    t = (b - a) / L
    n = np.array([t[1], -t[0]])
    k = 0.0
    while k < L - 0.1:
        w = rng.uniform(0.22, 0.27)
        if rng.random() < 0.04:
            k += w + rng.uniform(0.1, 0.5)
            continue
        p = a + t * (k + w / 2)
        z0 = zfn(p[0], p[1]) - 0.4
        hh = h + rng.uniform(-0.15, 0.1)
        lean = n * rng.uniform(-0.05, 0.05) + t * rng.uniform(-0.03, 0.03)
        c = jit((0.5, 0.47, 0.44), rng, 0.16, 0.03)
        g.beam((p[0], p[1], z0), (p[0] + lean[0], p[1] + lean[1], z0 + 0.4 + hh), w - 0.012, 0.13, "m_timber", c, up=(n[0], n[1], 0.0), uvoff=(rng.uniform(0, 3), 0))
        k += w
    for zz in (0.5, 1.35):
        g.beam((a[0] + n[0] * 0.09, a[1] + n[1] * 0.09, zfn(a[0], a[1]) + zz), (b[0] + n[0] * 0.09, b[1] + n[1] * 0.09, zfn(b[0], b[1]) + zz), 0.05, 0.1, "m_iron",
               jit(ik.RUST, rng, 0.05), up=(0, 0, 1))


def siding_and_wagons(g, rng, pad):
    z = pad.height(0.0, -6.2) - 0.02
    rt = ik.siding(g, -10.7, 11.45, -6.2, z, rng, stop="x0")
    ik.wagon(g, 2.45, -6.2, rt, rng, load="coal", body_col=ik.OXIDE, coal_h=0.42)
    ik.wagon(g, 8.4, -6.2, rt, rng, load="coal", body_col=srgb("#55524C"), coal_h=0.3)
    ik.wagon(g, -7.6, -6.2, rt, rng, load="empty", body_col=srgb("#4A3A30"))
    return rt


def build():
    rng = random.Random(1905)
    g = vg.Geo(1905)
    pad = yard(g, rng)
    siding_and_wagons(g, rng, pad)
    engine_house(g, rng)
    boiler_house(g, rng)
    office(g, rng)
    headframe(g, rng)
    bank(g, rng)
    screens(g, rng)
    tip(g, rng, pad)
    props(g, rng, pad)
    sleeper_fence(g, (-0.6, 11.25), (11.25, 11.25), rng, pad.height)
    sleeper_fence(g, (11.25, 11.25), (11.25, -4.5), rng, pad.height)
    ik.round_chimney(g, -9.55, 10.0, 0.0, 24.0, 1.0, 0.72, rng, name="chimney_a", plinth=3.2, plinth_w=2.45)
    # grass and weeds where nothing treads: the yard's edges, the tip's toe, the feet of walls, trestles and sleeper ends
    P = []
    pr = random.Random(77)
    zf = pad.height
    E = 11.1
    ik.weeds_along(P, (-E, E), (E, E), pr, zf, every=1.1, side=1, big=0.35)
    ik.weeds_along(P, (E, E), (E, -4.6), pr, zf, every=1.2, side=1, big=0.3)
    ik.weeds_along(P, (E, -7.8), (E, -E), pr, zf, every=1.2, side=1, big=0.3)
    ik.weeds_along(P, (-E, -E), (-E, -7.8), pr, zf, every=1.2, side=1, big=0.3)
    ik.weeds_along(P, (-E, -4.8), (-E, E), pr, zf, every=1.4, side=1, big=0.2, skip=0.5)
    ik.weeds_along(P, (E, -E), (5.5, -E), pr, zf, every=1.1, side=1, big=0.4)
    ik.weeds_ring(P, 6.95, 6.95, 4.15, pr, zf, n=14, big=0.45)
    for (a, b) in (((-10.6, -7.62), (11.2, -7.62)), ((-10.6, -4.78), (11.2, -4.78))):
        ik.weeds_along(P, a, b, pr, zf, every=1.1, off=(0.0, 0.2), side=1 if a[1] < -6 else -1, big=0.1, skip=0.55)
    ik.weeds_along(P, (-11.15, -1.0), (-7.6, -1.0), pr, zf, every=0.6, off=(0.05, 0.25), side=-1, big=0.3)
    for (x, y) in ((0.65, -8.75), (0.65, -3.65), (8.0, -3.65), (-6.75, -2.7), (-0.95, 1.5), (-2.4, 4.6), (-5.6, 4.6)):
        ik.weeds_ring(P, x, y, 0.45, pr, zf, n=3, big=0.3)
    parts = []
    for i, xs in enumerate(X_SHEAVES):
        parts.append(dict(mesh=SHEAVE_ID, kind="rotor", at=[round(xs, 3), round(Y_AXLE, 3), Z_AXLE], axis=[1.0, 0.0, 0.0], radius=round(R_SHEAVE + 0.05, 3),
                          spin=1 if i == 0 else -1, geo=sheave, show_deg=22.5 * i, axis_vec=(1.0, 0.0, 0.0)))
    return {"main": g, "parts": parts, "plants": P, "age": 0.8}
