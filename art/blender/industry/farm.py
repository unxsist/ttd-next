"""industry_farm: a working arable farm yard of about 1905 that ships grain, on 2 x 2 tiles (15 m square inside the margin).

Front (-Y) is the lane, with the field gate standing open. From the game camera (south-west, looking north-east):
  - the barn across the back: tarred weatherboard on a brick plinth under an old clay roof, half-hipped, its midstrey
    porch out into the yard with the great doors folded back onto the threshing floor;
  - the cart shed down the west side, open to the yard, carts in it;
  - the stack yard on the east: a round corn rick on staddle stones with a thatched cone and a long rick on the ground;
  - the granary on nine staddle stones in the south-east corner, its door up a flight of stone steps that stop short,
    sacks of grain waiting at their foot and on a cart in the yard;
  - a yard of mud and straw, ruts from the gate to the barn, puddles, the pump and its trough, a hen house on wheels,
    the muck heap.
Matches barn_a and farmhouse_a (same clay tile, same brick, same timber) so it can stand beside them.
"""
import math
import random

import numpy as np

import ik
from ik import Z, jit, srgb, mats, vg, pt, rf

AID = "industry_farm"
TAR = (0.66, 0.62, 0.6)        # tarred weatherboard (m_timber already dark): the granary
GREY = (0.9, 0.87, 0.83)       # oak and elm boards never tarred, gone silver: the barn and the cart shed


def _plinth(g, rng, a, b, out, h=0.55, th=0.3):
    a, b, out = np.asarray(a, float), np.asarray(b, float), np.asarray(out, float)
    t = (b - a) / np.linalg.norm(b - a)
    p0 = a - t * 0.06 + out * 0.07
    p1 = b + t * 0.06 + out * 0.07
    q0, q1 = p0 - out * th, p1 - out * th
    lo = np.minimum.reduce([p0, p1, q0, q1])
    hi = np.maximum.reduce([p0, p1, q0, q1])
    g.box((lo[0], lo[1], -0.15), (hi[0], hi[1], h), "m_brick_red", jit((0.82, 0.78, 0.76), rng, 0.04), bevel=True, uvoff=(rng.uniform(0, 2), 0))
    g.box((lo[0] - 0.02, lo[1] - 0.02, h - 0.02), (hi[0] + 0.02, hi[1] + 0.02, h + 0.04), "m_brick_red", jit((0.62, 0.58, 0.56), rng, 0.04), uvoff=(rng.uniform(0, 2), 0))


def barn(g, rng):
    x0, x1, y0, y1, zpl, zp = -7.2, 1.9, 2.65, 6.98, 0.6, 3.7
    pitch = 50.0
    main = rf.ridge_piece(x0, x1, y0, y1, zp, pitch, "x", (0.45, 0.45), oh=0.35, verge=(0.2, 0.2), verge_kind=("barge", "barge"), sag=0.13, seed=201)
    main.barge_col = srgb("#3A2A1E")
    main.story = dict(new=0.08, slip=0.03, missing=3, patch=True)
    px0, px1, py0 = -3.75, -0.85, 1.25
    zpp = 3.35
    porch = rf.ridge_piece(px0, px1, py0, 4.65, zpp, pitch, "y", (0.0, 0.0), oh=0.3, verge=(0.22, 0.0), verge_kind=("barge", None), sag=0.06, seed=202)
    porch.barge_col = srgb("#3A2A1E")
    porch.story = dict(new=0.06, slip=0.02, missing=1, patch=False)
    W = y1 - y0
    zr = zp + W / 2 * math.tan(math.radians(pitch))
    zh = zp + 0.55 * (zr - zp)
    half = ((W - W * 0.45) / 2, (W + W * 0.45) / 2)
    # plinths
    _plinth(g, rng, (x0, y0), (px0, y0), (0, -1))
    _plinth(g, rng, (px1, y0), (x1, y0), (0, -1))
    _plinth(g, rng, (x1, y0), (x1, y1), (1, 0))
    _plinth(g, rng, (x1, y1), (x0, y1), (0, 1))
    _plinth(g, rng, (x0, y1), (x0, y0), (-1, 0))
    _plinth(g, rng, (px0, py0), (px0, y0), (-1, 0))
    _plinth(g, rng, (px1, y0), (px1, py0), (1, 0))
    # the long walls and the gable ends in weatherboard
    ik.board_wall(g, (x0, y0), (px0, y0), zpl, zp, rng, slot="m_timber_bare", col=GREY, out=(0, -1))
    ik.board_wall(g, (px1, y0), (x1, y0), zpl, zp, rng, slot="m_timber_bare", col=GREY, out=(0, -1))
    ik.board_wall(g, (x1, y1), (x0, y1), zpl, zp, rng, slot="m_timber_bare", col=GREY, out=(0, 1), gaps=[(3.6, 6.0, 0.0, 3.0)])
    ik.board_gable(g, (x1, y0), (x1, y1), zpl, zp, zh, rng, slot="m_timber_bare", col=GREY, out=(1, 0), half=half, gaps=[(1.9, 2.5, 4.0, 4.5)])
    ik.board_gable(g, (x0, y1), (x0, y0), zpl, zp, zh, rng, slot="m_timber_bare", col=GREY, out=(-1, 0), half=half, gaps=[(1.9, 2.5, 4.0, 4.5)])
    # the owl holes in the gablets
    for (xg, sgn) in ((x1, 1), (x0, -1)):
        g.box((xg - 0.05, (y0 + y1) / 2 - 0.28, 4.0), (xg + 0.05, (y0 + y1) / 2 + 0.28, 4.48), "nosnow_interior", (0.01, 0.01, 0.01))
    # the back doors (a small pair, shut)
    g.box((x1 - 6.0, y1 + 0.005, 0.6), (x1 - 3.6, y1 + 0.05, 3.0), "m_timber", jit((0.6, 0.56, 0.52), rng, 0.05))
    # the porch: side walls, the front gable over the great doors
    ik.board_wall(g, (px0, py0), (px0, y0), zpl, zpp, rng, slot="m_timber_bare", col=GREY, out=(-1, 0))
    ik.board_wall(g, (px1, y0), (px1, py0), zpl, zpp, rng, slot="m_timber_bare", col=GREY, out=(1, 0))
    Wp = px1 - px0
    zrp = zpp + Wp / 2 * math.tan(math.radians(pitch))
    ik.board_gable(g, (px0, py0), (px1, py0), zpp - 0.25, zpp - 0.25, zrp - 0.15, rng, slot="m_timber_bare", col=GREY, out=(0, -1))
    g.beam((px0, py0, zpp - 0.25), (px1, py0, zpp - 0.25), 0.22, 0.26, "m_timber", jit((0.6, 0.55, 0.5), rng, 0.04), up=Z)
    for xx in (px0, px1):
        g.box((xx - 0.12, py0 - 0.12, -0.1), (xx + 0.12, py0 + 0.12, zpp - 0.2), "m_timber", jit((0.6, 0.55, 0.5), rng, 0.04))
    # the great doors folded back against the porch's sides
    for (xx, sgn) in ((px0, -1), (px1, 1)):
        g.push(vg.translate(xx, py0, 0.0) @ vg.rot_z(sgn * -95))
        nb = 6
        for i in range(nb):
            a, b = -sgn * 1.4 * i / nb, -sgn * 1.4 * (i + 1) / nb
            g.box((min(a, b) + 0.005, -0.03, 0.08 + rng.uniform(0, 0.04)), (max(a, b) - 0.005, 0.02, 3.05), "m_timber", jit((0.62, 0.57, 0.53), rng, 0.1, 0.03), uvrot=True)
        for zb in (0.4, 1.6, 2.7):
            g.box((min(0, -sgn * 1.4) + 0.03, -0.055, zb), (max(0, -sgn * 1.4) - 0.03, -0.03, zb + 0.14), "m_timber", jit((0.6, 0.55, 0.5), rng, 0.05))
        g.beam((-sgn * 0.08, -0.045, 0.5), (-sgn * 1.3, -0.045, 2.7), 0.12, 0.025, "m_timber", jit((0.6, 0.55, 0.5), rng, 0.05), up=(0, -1, 0))
        g.pop()
    # inside: the dark barn, the threshing floor, straw on it, a heap of sheaves at the back
    g.add([(px0 + 0.05, 6.65, -0.02), (px1 - 0.05, 6.65, -0.02), (px1 - 0.05, 6.65, 3.6), (px0 + 0.05, 6.65, 3.6)], [(0, 1, 2, 3)], "nosnow_interior", (0.025, 0.022, 0.02))
    for xx in (px0 + 0.05, px1 - 0.05):
        sgn = 1 if xx < -2 else -1
        pts = [(xx, py0 + 0.3, -0.02), (xx, 6.65, -0.02), (xx, 6.65, 3.6), (xx, py0 + 0.3, 3.3)]
        g.add(pts if sgn > 0 else pts[::-1], [(0, 1, 2, 3)], "nosnow_interior", (0.035, 0.03, 0.026))
    g.add([(px0 + 0.05, py0 + 0.3, 3.3), (px1 - 0.05, py0 + 0.3, 3.3), (px1 - 0.05, 6.65, 3.6), (px0 + 0.05, 6.65, 3.6)][::-1], [(0, 1, 2, 3)], "nosnow_interior", (0.02, 0.018, 0.016))
    g.box((px0 + 0.1, py0 + 0.2, -0.05), (px1 - 0.1, 6.55, 0.06), "m_timber_bare", jit((0.75, 0.7, 0.62), rng, 0.05))
    ik.heap(g, (px0 + px1) / 2, 5.95, 1.3, 0.6, 1.4, "m_hay_rick", (0.6, 0.55, 0.48), seed=203, base=0.04, rings=5, segs=16, rough=0.15, sink=0.0)
    ik.straw(g, (px0 + px1) / 2, py0 + 1.5, 1.2, 1.4, rng, n=50, zfn=lambda x, y: 0.06)
    # corner boards on the barn and the porch
    for (cx, cy) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1), (px0, py0), (px1, py0)):
        g.box((cx - 0.07, cy - 0.07, zpl - 0.02), (cx + 0.07, cy + 0.07, zp if (cx, cy) not in ((px0, py0), (px1, py0)) else zpp - 0.2), "m_timber", jit((0.5, 0.46, 0.44), rng, 0.04))
    info = rf.build(g, [main, porch], rf.style("clay", (0.9, 0.82, 0.76), var=0.18), seed=201)
    for (a, b, out, gut, piece) in info["eaves"]:
        if gut and piece is main and out[1] > 0.5:
            t = (b - a) / np.linalg.norm(b - a)
            pt.downpipe(g, a + out * 0.045 - Z * 0.11 + t * 0.2, tuple((a + t * 0.45 - out * (piece.oh - 0.065))[:2]), kick=(out[0], out[1]))
    g.anchor("door", ((px0 + px1) / 2, py0 - 0.8, 0.0))
    return main


def granary(g, rng, pad):
    x0, x1, y0, y1 = 3.0, 6.6, -6.85, -3.65
    zs = 0.62
    for x in (x0 + 0.3, (x0 + x1) / 2, x1 - 0.3):
        for y in (y0 + 0.3, (y0 + y1) / 2, y1 - 0.3):
            ik.staddle(g, x, y, rng, h=zs)
    for y in (y0 + 0.3, (y0 + y1) / 2, y1 - 0.3):
        g.beam((x0 - 0.05, y, zs + 0.09), (x1 + 0.05, y, zs + 0.09), 0.2, 0.18, "m_timber", jit((0.62, 0.56, 0.52), rng, 0.05), up=Z)
    zf = zs + 0.2
    g.box((x0 - 0.04, y0 - 0.04, zf), (x1 + 0.04, y1 + 0.04, zf + 0.07), "m_timber", jit((0.6, 0.55, 0.5), rng, 0.04))
    zp = zf + 2.0
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 48.0, "x", (1.0, 1.0), oh=0.3, sag=0.06, seed=211)
    roofp.story = dict(new=0.06, slip=0.02, missing=1, patch=False)
    zfl = zf + 0.07
    ik.board_wall(g, (x0, y0), (x1, y0), zfl, zp, rng, col=TAR, out=(0, -1))
    ik.board_wall(g, (x1, y0), (x1, y1), zfl, zp, rng, col=TAR, out=(1, 0))
    ik.board_wall(g, (x1, y1), (x0, y1), zfl, zp, rng, col=TAR, out=(0, 1))
    dy = (y0 + y1) / 2
    ik.board_wall(g, (x0, y1), (x0, y0), zfl, zp, rng, col=TAR, out=(-1, 0), gaps=[(1.2, 2.05, zfl, zfl + 1.75)])
    for (cx, cy) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
        g.box((cx - 0.06, cy - 0.06, zf), (cx + 0.06, cy + 0.06, zp), "m_timber", jit((0.5, 0.46, 0.44), rng, 0.04))
    # the door, ajar, and the dark inside
    g.add([(x0 + 0.35, dy - 0.45, zfl), (x0 + 0.35, dy + 0.45, zfl), (x0 + 0.35, dy + 0.45, zfl + 1.75), (x0 + 0.35, dy - 0.45, zfl + 1.75)], [(0, 1, 2, 3)][::-1],
          "nosnow_interior", (0.02, 0.018, 0.016))
    g.add([(x0 + 0.35, dy - 0.45, zfl), (x0 + 0.35, dy + 0.45, zfl), (x0 + 0.35, dy + 0.45, zfl + 1.75), (x0 + 0.35, dy - 0.45, zfl + 1.75)][::-1], [(0, 1, 2, 3)],
          "nosnow_interior", (0.02, 0.018, 0.016))
    g.push(vg.translate(x0 - 0.02, dy + 0.42, zfl) @ vg.rot_z(-130))
    for i in range(4):
        g.box((i * 0.21 + 0.004, -0.03, 0.02), ((i + 1) * 0.21 - 0.004, 0.0, 1.72), "m_timber", jit((0.62, 0.57, 0.53), rng, 0.08), uvrot=True)
    g.box((0.04, -0.05, 0.3), (0.8, -0.03, 0.42), "m_timber", jit((0.6, 0.55, 0.5), rng, 0.05))
    g.box((0.04, -0.05, 1.3), (0.8, -0.03, 1.42), "m_timber", jit((0.6, 0.55, 0.5), rng, 0.05))
    g.pop()
    # the stone steps: they stop short of the door so no rat can run up them
    for i in range(4):
        z = pad.height(x0 - 1.0, dy) - 0.05
        top = z + 0.2 * (i + 1)
        xa = x0 - 0.35 - 0.3 * (4 - i)
        g.box((xa, dy - 0.5, z - 0.1), (x0 - 0.33, dy + 0.5, top), "m_stone_rubble", jit(srgb("#A49C8E"), rng, 0.05), bevel=True)
    info = rf.build(g, [roofp], rf.style("clay", (0.86, 0.76, 0.7), var=0.22), seed=211)
    g.anchor("door_b", (x0 - 1.6, dy, 0.0))
    # sacks of grain waiting at the foot of the steps
    for k, (sx, sy, sz, rz) in enumerate(((1.4, -4.3, 0.0, 10), (1.4, -4.8, 0.0, -6), (1.4, -5.3, 0.0, 4), (1.4, -4.55, 0.27, 80), (1.85, -6.2, 0.0, 95))):
        pt.sack(g, sx, sy, rz, rng, L=0.85, r=0.22, col=jit(srgb("#A88E68"), rng, 0.08), z=pad.height(sx, sy) - 0.02 + sz)
    return roofp


def cart_shed(g, rng, pad):
    x0, x1, y0, y1, zp = -7.0, -4.0, -6.9, 0.8, 2.55
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 45.0, "y", (0.0, 0.0), oh=0.3, verge=(0.22, 0.22), verge_kind=("barge", "barge"), sag=0.1, seed=221)
    roofp.barge_col = srgb("#3A2A1E")
    roofp.story = dict(new=0.07, slip=0.03, missing=2, patch=True)
    W = x1 - x0
    zr = zp + W / 2
    _plinth(g, rng, (x0, y1), (x0, y0), (-1, 0), h=0.4)
    ik.board_wall(g, (x0, y1), (x0, y0), 0.4, zp, rng, slot="m_timber_bare", col=GREY, out=(-1, 0))
    _plinth(g, rng, (x0, y0), (x1, y0), (0, -1), h=0.4)
    ik.board_gable(g, (x0, y0), (x1, y0), 0.4, zp, zr - 0.1, rng, slot="m_timber_bare", col=GREY, out=(0, -1))
    _plinth(g, rng, (x1, y1), (x0, y1), (0, 1), h=0.4)
    ik.board_gable(g, (x1, y1), (x0, y1), 0.4, zp, zr - 0.1, rng, slot="m_timber_bare", col=GREY, out=(0, 1))
    # the open side: oak posts on stone pads, a plate, knee braces
    n = 3
    for i in range(n + 1):
        y = y0 + 0.12 + (y1 - y0 - 0.24) * i / n
        g.box((x1 - 0.2, y - 0.2, -0.12), (x1 + 0.2, y + 0.2, 0.22), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)
        g.beam((x1, y, 0.22), (x1 + rng.uniform(-0.02, 0.02), y, zp), 0.2, 0.2, "m_timber", jit((0.66, 0.6, 0.55), rng, 0.06), up=(1, 0, 0), bevel=True)
        for sgn in (-1, 1):
            if (i == 0 and sgn < 0) or (i == n and sgn > 0):
                continue
            g.beam((x1, y, zp - 0.75), (x1, y + sgn * 0.7, zp - 0.08), 0.11, 0.13, "m_timber", jit((0.66, 0.6, 0.55), rng, 0.06), up=(1, 0, 0))
    g.beam((x1, y0, zp - 0.02), (x1, y1, zp - 0.02), 0.22, 0.22, "m_timber", (0.66, 0.6, 0.55), up=Z, bevel=True)
    import more
    more.room(g, x0 + 0.05, x1 - 0.05, y0 + 0.05, y1 - 0.05, -0.02, zp - 0.05, (0.3, 0.22, 0.17))
    rf.build(g, [roofp], rf.style("clay", (0.88, 0.78, 0.72), var=0.22), seed=221)
    # two carts in their bays, shafts out to the yard; firewood and old sacks in the third
    for (cy, col) in ((-4.3, srgb("#3C5A6E")), (-1.6, srgb("#6E4632"))):
        g.push(vg.translate(-5.55, cy, pad.height(-5.55, cy) - 0.04) @ vg.rot_z(90 + rng.uniform(-4, 4)))
        more.cart(g, 0.0, 0.0, rng, col=jit(col, rng, 0.06))
        g.pop()
    for k in range(4):
        z = pad.height(-6.3, -6.2) + k * 0.16
        for j in range(5 - k):
            g.push(vg.frame((-6.95, -6.55 + j * 0.17 + k * 0.08, z + 0.08), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
            g.lathe([(0.075, 0.0), (0.075, 1.0)], 6, "m_timber_bare", jit((0.9, 0.82, 0.72), rng, 0.1), cap_ends=False)
            g.pop()


def ricks(g, rng, pad):
    # the round rick on its staddles
    cx, cy, r = 5.05, 5.02, 1.95
    zs = 0.62
    for k in range(7):
        a = 2 * math.pi * k / 7 + 0.2
        ik.staddle(g, cx + (r - 0.35) * math.cos(a), cy + (r - 0.35) * math.sin(a), rng, h=zs)
    ik.staddle(g, cx, cy, rng, h=zs)
    g.lathe([(0.0, zs + 0.18), (r + 0.05, zs + 0.18), (r + 0.05, zs + 0.02), (0.0, zs + 0.02)], 14, "m_timber", jit((0.6, 0.55, 0.5), rng, 0.05), center=(cx, cy, 0))
    zb = zs + 0.18
    g.lathe([(r * 0.9, zb), (r * 0.98, zb + 0.6), (r * 1.05, zb + 1.3), (r * 1.1, zb + 1.9), (r * 1.13, zb + 2.25), (0.0, zb + 2.25)], 26, "m_hay_rick", (0.88, 0.84, 0.76),
            center=(cx, cy, 0), cap_ends=False)
    ze = zb + 2.1
    g.lathe([(r * 1.22, ze - 0.05), (r * 1.2, ze + 0.12), (r * 0.9, ze + 0.75), (r * 0.5, ze + 1.55), (r * 0.18, ze + 2.05), (0.06, ze + 2.2), (0.0, ze + 2.22)], 26,
            "m_hay_thatch", (0.92, 0.9, 0.86), center=(cx, cy, 0), cap_ends=False)
    for prof_ in ([(0.0, ze - 0.05), (r * 1.22, ze - 0.05)], [(r * 1.22, ze - 0.05), (0.0, ze - 0.05)]):      # the thatch's underside, whichever way it faces
        g.lathe(prof_, 26, "m_hay_rick", (0.5, 0.46, 0.4), center=(cx, cy, 0), cap_ends=False)
    # a straw finial and the thatching spars round the eave
    g.lathe([(0.0, 0.0), (0.06, 0.02), (0.11, 0.18), (0.04, 0.3), (0.07, 0.4), (0.0, 0.55)], 8, "m_hay_rick", (0.9, 0.86, 0.78), center=(cx, cy, ze + 2.15))
    for k in range(18):
        a = 2 * math.pi * k / 18
        g.beam((cx + r * 1.17 * math.cos(a), cy + r * 1.17 * math.sin(a), ze + 0.2), (cx + r * 1.0 * math.cos(a + 0.12), cy + r * 1.0 * math.sin(a + 0.12), ze + 0.62),
               0.018, 0.018, "m_timber_bare", (0.85, 0.8, 0.72), up=Z)
    # the long rick on the ground, a third of it cut away
    x0, x1, y0, y1 = 3.75, 6.35, -2.05, 1.95
    zb, ze, zr = -0.08, 2.75, 4.05
    hw = (x1 - x0) / 2
    xm = (x0 + x1) / 2
    prof = [(0.0, 0.86), (0.7, 0.95), (1.5, 1.04), (2.2, 1.1), (ze - zb, 1.14)]       # built out course by course to the eaves, to throw off the rain
    for (za, ka), (zb_, kb) in zip(prof[:-1], prof[1:]):
        ra = [(xm - hw * ka, y0 - 0.0), (xm + hw * ka, y0), (xm + hw * ka, y1), (xm - hw * ka, y1)]
        for i in range(4):
            p, q = ra[i], ra[(i + 1) % 4]
            pa = np.array([xm + (p[0] - xm) / ka * ka, p[1], zb + za])
            pb = np.array([xm + (q[0] - xm) / ka * ka, q[1], zb + za])
            pc = np.array([xm + (q[0] - xm) / ka * kb, q[1], zb + zb_])
            pd = np.array([xm + (p[0] - xm) / ka * kb, p[1], zb + zb_])
            g.add([pa, pb, pc, pd], [(0, 1, 2, 3)], "m_hay_rick", jit((0.84, 0.8, 0.72), rng, 0.04),
                  uv=[(0, za), (np.linalg.norm(pb - pa), za), (np.linalg.norm(pc - pd), zb_), (0, zb_)])
    # the thatched roof: hipped, with a thick eave
    o = 0.28 + hw * 0.14
    E = [(x0 - o, y0 - o), (x1 + o, y0 - o), (x1 + o, y1 + o), (x0 - o, y1 + o)]
    R0, R1 = (xm, y0 + 0.9), (xm, y1 - 0.9)
    eave = [np.array([p[0], p[1], zb + ze - 0.05]) for p in E]
    lip = [np.array([p[0], p[1], zb + ze + 0.22]) for p in E]
    ra, rb = np.array([R0[0], R0[1], zr]), np.array([R1[0], R1[1], zr])
    th = "m_hay_thatch"
    tc = (0.9, 0.88, 0.84)
    for i in range(4):
        g.add([eave[i], eave[(i + 1) % 4], lip[(i + 1) % 4], lip[i]], [(0, 1, 2, 3)], th, (0.6, 0.57, 0.52))
    g.add([lip[0], lip[1], ra], [(0, 1, 2)], th, tc, uv=[(0, 0), (x1 - x0 + 2 * o, 0), ((x1 - x0) / 2 + o, 1.6)])
    g.add([lip[1], lip[2], rb, ra], [(0, 1, 2, 3)], th, tc, uv=[(0, 0), (y1 - y0 + 2 * o, 0), (y1 - y0 + o - 0.9, 1.9), (0.9 + o, 1.9)])
    g.add([lip[2], lip[3], rb], [(0, 1, 2)], th, tc, uv=[(0, 0), (x1 - x0 + 2 * o, 0), ((x1 - x0) / 2 + o, 1.6)])
    g.add([lip[3], lip[0], ra, rb], [(0, 1, 2, 3)], th, tc, uv=[(0, 0), (y1 - y0 + 2 * o, 0), (y1 - y0 + o - 0.9, 1.9), (0.9 + o, 1.9)])
    g.add([eave[3], eave[2], eave[1], eave[0]], [(0, 1, 2, 3)], "m_hay_rick", (0.4, 0.36, 0.32))
    g.beam(ra, rb, 0.16, 0.12, th, (0.8, 0.78, 0.74), up=Z)
    pt.ladder(g, (x0 - 1.0, 0.6, pad.height(x0 - 1.0, 0.6)), (x0 - 0.12, 0.4, zb + ze + 0.4), rng, w=0.45)
    ik.straw(g, x0 - 0.7, -0.2, 1.0, 1.8, rng, n=40, zfn=pad.height)
    ik.heap(g, x0 - 0.45, -1.0, 0.7, 0.9, 0.35, "m_hay_rick", (0.8, 0.76, 0.68), seed=231, base=pad.height(x0 - 0.45, -1.0) - 0.05, rings=4, segs=14, rough=0.25, sink=0.03)


def yardstuff(g, rng, pad):
    # the pump and its trough against the barn
    px, py = 0.35, 2.1
    z = pad.height(px, py)
    g.box((px - 0.3, py - 0.25, z - 0.1), (px + 0.3, py + 0.25, z + 0.12), "m_stone_rubble", jit(srgb("#A49C8E"), rng, 0.05), bevel=True)
    g.lathe([(0.0, 0.0), (0.12, 0.0), (0.12, 0.08), (0.09, 0.12), (0.085, 1.05), (0.11, 1.1), (0.11, 1.22), (0.07, 1.3), (0.0, 1.32)], 10, "m_iron",
            jit(srgb("#2F3A33"), rng, 0.05), center=(px, py, z + 0.12))
    g.beam((px, py - 0.08, z + 0.92), (px, py - 0.34, z + 0.86), 0.05, 0.05, "m_iron", srgb("#2F3A33"), up=Z)
    g.beam((px + 0.1, py, z + 1.32), (px + 0.85, py + 0.05, z + 1.02), 0.04, 0.05, "m_iron", srgb("#2F3A33"), up=Z)
    tx, ty = px, py - 0.95
    g.box((tx - 0.6, ty - 0.3, z - 0.1), (tx + 0.6, ty + 0.3, z + 0.45), "m_stone_rubble", jit(srgb("#9A9284"), rng, 0.05), bevel=True)
    g.quad((tx - 0.5, ty - 0.2, z + 0.38), (tx + 0.5, ty - 0.2, z + 0.38), (tx + 0.5, ty + 0.2, z + 0.38), (tx - 0.5, ty + 0.2, z + 0.38), "glass_water_pond")
    g.anchor("pump", (px, py - 0.6, 0.0))
    pt.bucket(g, tx + 0.9, ty - 0.1, rng)
    # the hen house on its iron wheels
    hx, hy = -1.4, -5.6
    z = pad.height(hx, hy)
    g.push(vg.translate(hx, hy, z) @ vg.rot_z(-12))
    for sx in (-0.6, 0.6):
        for sy in (-1, 1):
            ik.wheel(g, (sx, sy * 0.58, 0.22), 0.22, rng, axis="y")
    g.box((-0.85, -0.55, 0.4), (0.85, 0.55, 0.46), "m_timber", jit((0.6, 0.55, 0.5), rng, 0.05))
    hc = jit(srgb("#7E6C56"), rng, 0.06)
    for (a, b, o) in (((-0.85, -0.55), (0.85, -0.55), (0, -1)), ((0.85, -0.55), (0.85, 0.55), (1, 0)), ((0.85, 0.55), (-0.85, 0.55), (0, 1)), ((-0.85, 0.55), (-0.85, -0.55), (-1, 0))):
        n = int(math.dist(a, b) / 0.15)
        for i in range(n):
            f0, f1 = i / n, (i + 1) / n - 0.01
            p = (a[0] + (b[0] - a[0]) * f0, a[1] + (b[1] - a[1]) * f0)
            q = (a[0] + (b[0] - a[0]) * f1, a[1] + (b[1] - a[1]) * f1)
            ztop = 1.3 + 0.25 * ((p[1] + q[1]) / 2 + 0.55) / 1.1
            lo = (min(p[0], q[0]) - (0.012 if o[0] == 0 else 0.0) + min(o[0], 0) * 0.025, min(p[1], q[1]) + min(o[1], 0) * 0.025)
            hi = (max(p[0], q[0]) + max(o[0], 0) * 0.025, max(p[1], q[1]) + max(o[1], 0) * 0.025)
            g.box((lo[0], lo[1], 0.46), (hi[0] + 0.0001, hi[1] + 0.0001, ztop), "m_paint", jit(hc, rng, 0.08, 0.02), uvrot=True)
    g.hexa([(-0.95, -0.7, 1.28), (0.95, -0.7, 1.28), (0.95, 0.68, 1.58), (-0.95, 0.68, 1.58), (-0.95, -0.7, 1.32), (0.95, -0.7, 1.32), (0.95, 0.68, 1.62), (-0.95, 0.68, 1.62)],
           "m_matte", srgb("#575450"))
    g.box((0.2, -0.58, 0.5), (0.45, -0.56, 0.78), "nosnow_interior", (0.01, 0.01, 0.01))
    g.beam((0.32, -0.6, 0.5), (0.32, -1.25, 0.0), 0.24, 0.025, "m_timber_bare", (0.85, 0.8, 0.74), up=Z)
    g.pop()
    g.anchor("hens", (hx + 0.4, hy - 1.2, 0.0))
    # the muck heap by the cart shed, straw in it
    mh = ik.heap(g, -2.85, -3.3, 1.25, 0.95, 0.85, "m_paving_mud", (0.42, 0.36, 0.3), seed=241, base=pad.height(-2.85, -3.3) - 0.05, rings=7, segs=22, rough=0.18, sink=0.05)
    ik.straw(g, -2.85, -3.3, 1.1, 0.85, rng, n=40, zfn=lambda x, y: mh(x, y) + 0.01, col=srgb("#8E7C56"))
    # a fork stuck in it
    g.beam((-2.6, -3.2, mh(-2.6, -3.2) - 0.2), (-2.3, -3.0, mh(-2.6, -3.2) + 1.2), 0.03, 0.03, "m_timber_bare", (0.85, 0.8, 0.72), up=(1, 0, 0))
    # the cart loaded with sacks, standing in the yard ready to go
    import more
    cxp, cyp = -0.2, -2.6
    g.push(vg.translate(cxp, cyp, pad.height(cxp, cyp) - 0.04) @ vg.rot_z(8))
    more.cart(g, 0.0, 0.0, rng, col=jit(srgb("#5A6A4A"), rng, 0.06))
    for (sx, sy, sz, rz) in ((-0.27, -0.55, 0.0, 90), (0.27, -0.55, 0.0, 90), (-0.27, 0.2, 0.0, 88), (0.27, 0.2, 0.0, 92), (0.0, -0.15, 0.27, 90)):
        pt.sack(g, sx, sy, rz, rng, L=0.75, r=0.2, col=jit(srgb("#A88E68"), rng, 0.08), z=0.79 + sz)
    g.pop()
    # the water butt at the barn corner, a wheelbarrow, a field gate standing open, the front fence
    more.barrel(g, 1.55, 2.25, rng, h=1.0, r=0.33)
    ik.rails_fence(g, [(-7.3, -7.3), (-2.7, -7.3)], rng, h=1.15)
    ik.rails_fence(g, [(0.5, -7.3), (2.75, -7.3)], rng, h=1.15)
    gx, gy = 0.5, -7.3
    z = pad.height(gx, gy)
    g.box((gx - 0.1, gy - 0.1, z - 0.2), (gx + 0.1, gy + 0.1, z + 1.4), "m_timber_bare", jit(ik.TIMBER, rng, 0.05))
    g.push(vg.translate(gx, gy, z) @ vg.rot_z(78))
    for zz in (0.25, 0.48, 0.71, 0.94, 1.17):
        g.box((0.05, -0.025, zz - 0.04), (3.0, 0.025, zz + 0.04), "m_timber_bare", jit((0.9, 0.88, 0.84), rng, 0.06))
    for xx in (0.1, 1.5, 2.95):
        g.box((xx - 0.04, -0.03, 0.15), (xx + 0.04, 0.03, 1.25), "m_timber_bare", jit((0.9, 0.88, 0.84), rng, 0.06))
    g.beam((0.15, 0.0, 0.25), (1.45, 0.0, 1.17), 0.06, 0.04, "m_timber_bare", (0.9, 0.88, 0.84), up=(0, 1, 0))
    g.pop()


def build():
    rng = random.Random(1907)
    g = vg.Geo(1907)
    pad = ik.Pad(-7.45, 7.45, -7.45, 7.45, z=0.14, step=0.4, seed=23, relief=0.04, water=(1.0, 0.92, 0.82))
    pad.hole(-7.0, 2.85, 1.7, 6.85)
    pad.hole(-3.65, 1.45, -0.95, 2.85)
    for (cx, cy, rx, ry, dpt) in ((-1.0, -2.0, 1.1, 0.7, 0.1), (1.3, -5.6, 0.9, 0.6, 0.1), (-2.5, 0.6, 0.8, 0.5, 0.09), (1.9, 0.9, 0.6, 0.9, 0.08)):
        pad.dip(cx, cy, rx, ry, dpt)
    for (a, b) in (((-1.9, -7.4), (-2.9, 1.4)), ((-0.5, -7.4), (-1.5, 1.4))):
        pad.rut(a, b, 0.22, 0.06)

    def tint(X, Y):
        # trodden darker along the ruts and round the pump and the barn door; drier and paler toward the ricks
        k = 0.92 - 0.12 * ik.smooth(1.0 - np.abs(X + 1.7 + (Y + 7.4) * 0.11) / 1.6) + 0.1 * ik.smooth((X - 2.5) / 2.0)
        return np.stack([k, k * 0.98, k * 0.95], 1)
    pad.tints.append(tint)
    pad.build(g, "m_paving_mud", (0.95, 0.92, 0.88), var=0.18, wet=0.45)
    barn(g, rng)
    granary(g, rng, pad)
    cart_shed(g, rng, pad)
    ricks(g, rng, pad)
    yardstuff(g, rng, pad)
    ik.straw(g, -0.5, -1.5, 3.5, 5.0, rng, n=160, zfn=pad.height)
    ik.straw(g, 3.0, 2.5, 1.5, 1.5, rng, n=40, zfn=pad.height)
    P = []
    pr = random.Random(79)
    zf = pad.height
    E = 7.15
    ik.weeds_along(P, (-7.0, -7.05), (-2.7, -7.05), pr, zf, every=0.45, off=(0.0, 0.25), side=-1, big=0.45, flowers=0.12)
    ik.weeds_along(P, (0.5, -7.05), (2.75, -7.05), pr, zf, every=0.45, off=(0.0, 0.25), side=-1, big=0.45, flowers=0.12)
    ik.weeds_along(P, (E, -3.3), (E, E), pr, zf, every=0.6, side=-1, big=0.45, flowers=0.1)
    ik.weeds_along(P, (2.3, E), (E, E), pr, zf, every=0.6, off=(0.0, 0.12), side=1, big=0.5)
    ik.weeds_along(P, (-6.9, 0.8), (-6.9, -6.9), pr, zf, every=0.6, off=(0.05, 0.2), side=-1, big=0.4)
    ik.weeds_along(P, (-7.2, 2.5), (-3.85, 2.5), pr, zf, every=0.6, off=(0.0, 0.2), side=1, big=0.3)
    ik.weeds_along(P, (-0.75, 2.5), (1.9, 2.5), pr, zf, every=0.7, off=(0.0, 0.2), side=1, big=0.3, skip=0.5)
    ik.weeds_ring(P, 5.05, 5.02, 2.15, pr, zf, n=14, big=0.35)
    for (x, y) in ((3.3, -6.55), (6.3, -6.55), (6.3, -3.95), (4.8, -3.95)):
        ik.weeds_ring(P, x, y, 0.3, pr, zf, n=3, big=0.2)
    ik.weeds_along(P, (3.0, -3.45), (6.6, -3.45), pr, zf, every=0.5, off=(0.0, 0.15), side=-1, big=0.3)
    return {"main": g, "parts": [], "plants": P, "age": 0.75}
