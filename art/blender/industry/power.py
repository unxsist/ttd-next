"""industry_power_station: an early municipal electricity works, about 1905, on 3 x 3 tiles (23 m square inside the margin).

Front (-Y) is the street and the coal siding. From the game camera (south-west, looking north-east):
  - the generating hall at the left: red brick with buff brick bands, gable to the street with great doors and a big
    round-headed window, tall round-headed windows between pilasters down its long west side, a glazed lantern on the ridge;
  - the boiler house behind and to the right, lower, with a louvred ventilator the length of its ridge, and two tall round
    chimneys behind it;
  - the coal: a siding along the front from the east edge to a stop block, wagons on it, a bucket elevator in a
    corrugated-iron tower lifting coal from the wagon hopper by a covered gantry into the boiler house, brick-walled coal
    staithes heaped high, coal dust everywhere east of the hall;
  - a timber cooling tower at the back left over its pond, steam always coming off it;
  - a fenced transformer compound and a little switch house at the back right, wires on insulators.
"""
import math
import random

import numpy as np

import ik
from ik import Z, jit, srgb, mats, vg, pt, rf

AID = "industry_power_station"
BUFF = (1.0, 1.0, 1.0)


def _hall(g, rng):
    """The generating hall."""
    x0, x1, y0, y1, zp = -10.8, -2.15, -6.5, 6.4, 8.2
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 30.0, "y", (0.0, 0.0), oh=0.35, verge=(0.25, 0.25), verge_kind=("plain", "plain"), sag=0.04, seed=61)
    roofp.story = dict(new=0.05, slip=0.02, missing=1, patch=True)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)
    W = x1 - x0
    fr_door = sh.opening(0, W / 2, 2.8, 0.0, 3.4, arch="seg", rise=0.35, arch_n=10, reveal=0.36)
    fr_big = sh.opening(0, W / 2, 3.2, 4.7, 2.3, arch="round", arch_n=10, reveal=0.36)
    fr_fl = [sh.opening(0, s, 0.95, 1.4, 2.5, arch="round", arch_n=10, reveal=0.3) for s in (1.3, W - 1.3)]
    side = []
    nb = 5
    for i in range(nb):
        s = (y1 - y0) * (i + 0.5) / nb
        side.append((3, s, sh.opening(3, s, 1.45, 1.45, 4.1, arch="round", arch_n=10, reveal=0.34)))
    for i in range(2):
        s = (y1 - y0) * (i + 0.5) / nb
        side.append((1, s, sh.opening(1, s, 1.45, 1.45, 4.1, arch="round", arch_n=10, reveal=0.34)))
    back = [sh.opening(2, s, 1.2, 2.0, 3.0, arch="round", arch_n=10, reveal=0.3) for s in (2.0, W - 2.0)]

    def shade(v):
        t = min(max(v[2] / 1.8, 0.0), 1.0)
        up = min(max((v[2] - zp + 1.2) / 1.5, 0.0), 1.0)
        return (0.76 + 0.24 * t * t * (3 - 2 * t)) * (1.0 - 0.14 * up)

    def mat(k, s, z):
        if z < 0.9:
            return ("m_brick_red", (0.8, 0.76, 0.74))
        if 5.45 < z < 5.85 or 3.0 < z < 3.2:
            return ("m_brick_buff", (0.96, 0.94, 0.9))
        return ("m_brick_red", (1.0, 1.0, 1.0))
    sh.build(g, mat, clip=roofp.wall_clip(), zsplit=[0.9, 3.0, 3.2, 5.45, 5.85, zp], uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.0)
    pt.band(g, sh, 0.9, 0.14, 0.05, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.03))
    pt.band(g, sh, 5.5, 0.12, 0.03, "m_brick_buff", (0.9, 0.88, 0.84), walls=(0, 1, 3))
    pt.band(g, sh, zp - 0.32, 0.22, 0.09, "m_brick_buff", (0.88, 0.86, 0.82), walls=(1, 3))
    # pilasters between the bays of the long sides
    for wall in (1, 3):
        for i in range(nb + 1):
            s = (y1 - y0) * i / nb
            if wall == 1 and s > (y1 - y0) * 2.05 / nb:
                continue
            g.push(sh.frame(wall, min(max(s, 0.3), y1 - y0 - 0.3), 0))
            g.box((-0.3, -0.16, -0.15), (0.3, 0.02, zp - 0.3), "m_brick_red", (0.95, 0.92, 0.9), bevel=True, uvoff=(rng.uniform(0, 2), 0))
            g.box((-0.36, -0.2, 0.75), (0.36, 0.04, 0.95), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
            g.pop()
    # stone gable coping: the front gable stands up as a low parapet with kneelers
    g.push(fr_door)
    pt.door(g, 2.8, 3.4, rng, col=jit(srgb("#3D4A42"), rng, 0.04), frame_col=jit(srgb("#3D4A42"), rng, 0.04), planks=True, with_steps=False, worn=0.35, anchor="door")
    # a stone surround: jambs and a keyed arch
    for sx in (-1, 1):
        g.box((sx * 1.4 - 0.22 * (sx < 0), -0.06, 0.0), (sx * 1.4 + 0.22 * (sx > 0), 0.05, 3.4), "m_ashlar_trim", jit(ik.STONE, rng, 0.03), bevel=True)
    g.box((-0.2, -0.08, 3.38), (0.2, 0.06, 3.95), "m_ashlar_trim", jit(ik.STONE, rng, 0.03), bevel=True)
    g.pop()
    g.push(fr_big)
    ik.arched_window(g, 3.2, 2.3, 1.6, rng, nx=6, nz=5, broken=0.03, brick_slot="m_brick_buff")
    g.pop()
    for f in fr_fl:
        g.push(f)
        ik.arched_window(g, 0.95, 2.5, 0.475, rng, nx=2, nz=5, brick_slot="m_brick_buff")
        g.pop()
    for (wall, s, f) in side:
        g.push(f)
        ik.arched_window(g, 1.45, 4.1, 0.725, rng, nx=3, nz=8, broken=0.04, brick_slot="m_brick_buff")
        g.pop()
    for f in back:
        g.push(f)
        ik.arched_window(g, 1.2, 3.0, 0.6, rng, nx=3, nz=6, brick_slot="m_brick_buff")
        g.pop()
    # a blank stone roundel in the gable where a town would put its arms (no lettering)
    zr = roofp.z_ridge
    g.push(vg.frame(((x0 + x1) / 2, y0 - 0.02, zr - 1.4), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
    g.lathe([(0.0, 0.0), (0.42, 0.0), (0.45, 0.04), (0.45, 0.09), (0.38, 0.11), (0.0, 0.1)], 18, "m_ashlar_trim", jit(ik.STONE, rng, 0.03))
    g.pop()
    info = rf.build(g, [roofp], rf.style("slate", (0.84, 0.84, 0.88), var=0.2), seed=61)
    for (a, b, out, gut, piece) in info["eaves"]:
        if gut and np.linalg.norm(b - a) > 3 and out[0] < 0:
            t = (b - a) / np.linalg.norm(b - a)
            for f in (0.0, 1.0):
                aa = a if f == 0 else b - t * 0.8
                pt.downpipe(g, aa + out * 0.045 - Z * 0.11 + t * 0.15, tuple((aa + t * 0.4 - out * (piece.oh - 0.065))[:2]), kick=(out[0], out[1]))
    # the lantern on the ridge: glazed sides in iron, a lead-covered roof of its own
    xm = (x0 + x1) / 2
    lw, la, lb = 0.85, y0 + 1.6, y1 - 1.6
    zb = zr - 0.25
    zt = zb + 1.15
    for sx in (-1, 1):
        g.box((xm + sx * lw - 0.04, la, zb), (xm + sx * lw + 0.04, lb, zb + 0.25), "m_paint", jit(srgb("#3A3E3A"), rng, 0.04))
        g.quad((xm + sx * lw, la, zb + 0.25), (xm + sx * lw, lb, zb + 0.25), (xm + sx * lw, lb, zt - 0.1), (xm + sx * lw, la, zt - 0.1), "glass_window") if sx > 0 else \
            g.quad((xm + sx * lw, lb, zb + 0.25), (xm + sx * lw, la, zb + 0.25), (xm + sx * lw, la, zt - 0.1), (xm + sx * lw, lb, zt - 0.1), "glass_window")
        n = int((lb - la) / 0.42)
        for k in range(n + 1):
            yy = la + (lb - la) * k / n
            g.box((xm + sx * lw - 0.025, yy - 0.02, zb + 0.25), (xm + sx * lw + 0.025, yy + 0.02, zt - 0.1), "m_paint", jit(srgb("#3A3E3A"), rng, 0.04))
        g.box((xm + sx * lw - 0.025, la, (zb + zt) / 2), (xm + sx * lw + 0.025, lb, (zb + zt) / 2 + 0.03), "m_paint", srgb("#3A3E3A"))
    for yy in (la, lb):
        g.box((xm - lw, yy - 0.04, zb), (xm + lw, yy + 0.04, zt - 0.1), "m_paint", jit(srgb("#3A3E3A"), rng, 0.04))
    g.box((xm - lw + 0.05, la + 0.05, zb + 0.24), (xm + lw - 0.05, lb - 0.05, zb + 0.26), "nosnow_interior", (0.02, 0.02, 0.02))
    lr = rf.ridge_piece(xm - lw, xm + lw, la, lb, zt - 0.1, 26.0, "y", (0.0, 0.0), oh=0.22, verge=(0.15, 0.15), verge_kind=("plain", "plain"), gutter=False, sag=0.0, seed=62)
    rf.build(g, [lr], rf.style("slate", (0.8, 0.8, 0.84), var=0.15), seed=62)
    # the engines' exhaust through the roof
    zr_ = roofp.height(x0 + 1.4, 3.6)
    ik.pipe(g, [(x0 + 1.4, 3.6, zr_ - 0.4), (x0 + 1.4, 3.6, zr_ + 2.2)], 0.15, ik.SOOT)
    g.lathe([(0.15, 0.0), (0.25, 0.08), (0.25, 0.3), (0.2, 0.34), (0.15, 0.3)], 10, "m_iron", ik.SOOT, center=(x0 + 1.4, 3.6, zr_ + 2.2), cap_ends=False)
    g.anchor("steam_a", (x0 + 1.4, 3.6, zr_ + 2.55))
    return roofp


def _boiler_house(g, rng):
    x0, x1, y0, y1, zp = -2.15, 6.3, -1.0, 8.5, 6.6
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 27.0, "y", (0.0, 0.0), oh=0.3, verge=(0.22, 0.22), verge_kind=("plain", "plain"), sag=0.07, seed=71)
    roofp.story = dict(new=0.07, slip=0.03, missing=2, patch=True)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)
    W = x1 - x0
    fr_doors = sh.opening(0, 2.0, 2.4, 0.0, 3.0, arch="seg", rise=0.3, arch_n=10, reveal=0.32)
    fr_conv = sh.opening(0, 5.15, 1.3, 6.85, 1.1, reveal=0.3)
    wins = [(sh.opening(0, s, 1.1, 1.5, 2.6, arch="seg", rise=0.22, arch_n=10, reveal=0.3), 1.1, 2.6) for s in (W - 1.2,)]
    wins += [(sh.opening(1, s, 1.2, 1.6, 3.0, arch="seg", rise=0.22, arch_n=10, reveal=0.3), 1.2, 3.0) for s in (1.6, 4.6, 7.6)]

    def shade(v):
        t = min(max(v[2] / 1.6, 0.0), 1.0)
        up = min(max((v[2] - zp + 1.0) / 1.5, 0.0), 1.0)
        return (0.7 + 0.3 * t * t * (3 - 2 * t)) * (1.0 - 0.22 * up)
    sh.build(g, ("m_brick_red", (0.94, 0.92, 0.9)), clip=roofp.wall_clip(), zsplit=[0.8, zp], uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.0)
    pt.band(g, sh, 0.8, 0.12, 0.04, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.03), walls=(0, 1, 2))
    pt.band(g, sh, zp - 0.3, 0.2, 0.08, "m_brick_buff", (0.8, 0.78, 0.74), walls=(1,))
    g.push(fr_doors)
    import more
    more._big_door(g, 2.4, 3.1, rng, (0.5, 0.47, 0.45), open_deg=(0, 70))
    g.add([(-1.4, 4.5, -0.05), (1.4, 4.5, -0.05), (1.4, 4.5, 3.6), (-1.4, 4.5, 3.6), (-1.4, 0.32, -0.05), (1.4, 0.32, -0.05), (1.4, 0.32, 3.6), (-1.4, 0.32, 3.6)],
          [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", (0.03, 0.025, 0.02))
    g.box((-0.9, 3.0, 0.75), (-0.5, 3.04, 1.0), "emit_hearth", (1, 1, 1))
    g.anchor("light_firing", (-0.7, 2.6, 0.9))
    g.pop()
    g.push(fr_conv)
    g.add([(-0.65, 0.4, 0.0), (0.65, 0.4, 0.0), (0.65, 0.4, 1.1), (-0.65, 0.4, 1.1)], [(0, 1, 2, 3)], "nosnow_interior", (0.01, 0.01, 0.01))
    g.pop()
    for (f, w, h) in wins:
        g.push(f)
        ik.arched_window(g, w, h, 0.22, rng, nx=3, nz=5, broken=0.08, brick_slot="m_brick_buff")
        g.pop()
    info = rf.build(g, [roofp], rf.style("slate", (0.78, 0.78, 0.82), var=0.22), seed=71)
    # the ventilator the length of the ridge: louvred sides, its own little slate roof
    xm = (x0 + x1) / 2
    zr = roofp.z_ridge
    la, lb = y0 + 1.0, y1 - 1.0
    g.box((xm - 0.7, la, zr - 0.35), (xm + 0.7, lb, zr + 0.1), "m_timber", jit(ik.TAR, rng, 0.05))
    for k in range(int((lb - la) / 0.5)):
        yy = la + 0.25 + k * 0.5
        for sx in (-1, 1):
            for j in range(4):
                zz = zr + 0.15 + j * 0.17
                g.beam((xm + sx * 0.66, yy - 0.22, zz), (xm + sx * 0.66, yy + 0.22, zz), 0.13, 0.02, "m_timber", jit(ik.TAR, rng, 0.05), up=(sx * 0.45, 0, 0.9))
        g.box((xm - 0.7, yy - 0.26, zr + 0.1), (xm + 0.7, yy - 0.22, zr + 0.85), "m_timber", jit(ik.TAR, rng, 0.05))
    vr = rf.ridge_piece(xm - 0.75, xm + 0.75, la, lb, zr + 0.85, 28.0, "y", (0.0, 0.0), oh=0.25, verge=(0.12, 0.12), verge_kind=("plain", "plain"), gutter=False, sag=0.03, seed=72)
    rf.build(g, [vr], rf.style("slate", (0.72, 0.72, 0.76), var=0.2), seed=72)
    g.anchor("soot_boilers", (xm, 4.0, zr + 1.2))
    return roofp


def _coal(g, rng, pad):
    """The siding, the wagons, the hopper and bucket elevator, the covered gantry into the boiler house, the staithes."""
    z = pad.height(5.0, -9.4) - 0.02
    rt = ik.siding(g, -1.6, 11.45, -9.4, z, rng, stop="x0")
    ik.wagon(g, 2.6, -9.4, rt, rng, load="coal", body_col=srgb("#4D4944"), coal_h=0.18)
    ik.wagon(g, 8.4, -9.4, rt, rng, load="coal", body_col=ik.OXIDE, coal_h=0.4)
    # the hopper pit under the first wagon: a grating between the rails, coal spilt round it
    g.box((1.6, -10.1, z + 0.02), (4.4, -8.7, z + 0.06), "m_iron", jit(srgb("#2A2826"), rng, 0.05))
    ik.lumps(g, ik.scatter_pts(rng, 30, 3.0, -8.0, 2.4, 1.4, zfn=pad.height), 0.06, "m_coal", (0.8, 0.8, 0.8), rng)
    # the elevator tower: a timber frame clad in corrugated iron, a pent roof, the head with its pulley
    ex0, ex1, ey0, ey1, ez = 2.3, 3.7, -7.6, -6.2, 10.2
    sheets = []
    for (a, b) in (((ex0, ey0), (ex1, ey0)), ((ex1, ey0), (ex1, ey1)), ((ex1, ey1), (ex0, ey1)), ((ex0, ey1), (ex0, ey0))):
        a, b = np.array(a), np.array(b)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        nsh = max(1, int(round(L / 0.72)))
        for k in range(nsh):
            pa = a + t * L * k / nsh
            pb = a + t * L * (k + 1) / nsh
            zb = -0.1
            while zb < ez - 0.1:
                zt = min(zb + 2.4, ez)
                ik.corrugated(g, (pa[0], pa[1], zb), (pb[0], pb[1], zb), (pb[0], pb[1], zt), jit((0.86, 0.84, 0.82), rng, 0.14, 0.05))
                zb = zt - 0.08
    th = math.radians(18)
    g.add([(ex0 - 0.2, ey0 - 0.2, ez + 0.2), (ex1 + 0.2, ey0 - 0.2, ez + 0.2), (ex1 + 0.2, ey1 + 0.2, ez + 0.2 + 1.8 * math.tan(th)), (ex0 - 0.2, ey1 + 0.2, ez + 0.2 + 1.8 * math.tan(th))],
          [(0, 1, 2, 3)], "m_corrugated", (0.8, 0.78, 0.76), uv=[(0, 0), (1.8, 0), (1.8, 1.9), (0, 1.9)])
    for (a, b) in (((ex0, ey0), (ex1, ey0)), ((ex0, ey1), (ex1, ey1)), ((ex0, ey0), (ex0, ey1)), ((ex1, ey0), (ex1, ey1))):
        pass
    for (xa, ya) in ((ex0, ey0), (ex1, ey0), (ex1, ey1), (ex0, ey1)):
        g.box((xa - 0.07, ya - 0.07, -0.1), (xa + 0.07, ya + 0.07, ez + 0.25), "m_timber", jit(ik.TAR, rng, 0.05))
    g.box((ex0 + 0.1, ey0 - 0.01, 0.0), (ex1 - 0.1, ey0 + 0.02, 2.0), "nosnow_interior", (0.012, 0.011, 0.01))
    # the covered gantry from the elevator head into the boiler house gable
    a = np.array([3.0, ey1, 9.1])
    b = np.array([3.0, -0.75, 7.4])
    d = (b - a) / np.linalg.norm(b - a)
    side = np.array([1.0, 0, 0])
    up = np.cross(side, d)
    hw, hh = 0.62, 1.05
    corners = lambda p: [p - side * hw, p + side * hw, p + side * hw + up * hh, p - side * hw + up * hh]
    A, B = corners(a), corners(b)
    L = np.linalg.norm(b - a)
    for (i, j) in ((0, 1), (1, 2), (2, 3), (3, 0)):
        p0, p1, p2 = A[i], A[j], B[j]
        if (i, j) == (0, 1):
            g.add([A[1], A[0], B[0], B[1]], [(0, 1, 2, 3)], "m_timber", jit(ik.TAR, rng, 0.05))
            continue
        ik.corrugated(g, A[i], A[j], B[j], jit((0.84, 0.82, 0.8), rng, 0.1, 0.04))
    # its lattice of timbers underneath and a trestle in the middle
    m = a + (b - a) * 0.5
    ik.trestle(g, m[0], m[1], m[2] - 0.1, 1.5, rng, along="y", col=(0.55, 0.52, 0.5))
    # coal staithes: brick walls between bays, coal heaped high in them
    sx0, sx1, sy0, sy1 = 5.2, 11.3, -6.9, -1.9
    hw_ = 1.5
    bc = (0.8, 0.76, 0.74)
    g.box((sx0, sy1 - 0.34, -0.15), (sx1, sy1, hw_), "m_brick_red", bc, bevel=True, uvoff=(rng.uniform(0, 2), 0))
    g.box((sx0 - 0.06, sy1 - 0.38, hw_), (sx1 + 0.06, sy1 + 0.04, hw_ + 0.12), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    xs = [sx0, sx0 + (sx1 - sx0) / 3, sx0 + 2 * (sx1 - sx0) / 3, sx1]
    for x in xs:
        xa = min(max(x - 0.17, sx0), sx1 - 0.34)
        g.box((xa, sy0, -0.15), (xa + 0.34, sy1 - 0.3, hw_), "m_brick_red", bc, bevel=True, uvoff=(rng.uniform(0, 2), 0))
        g.box((xa - 0.04, sy0 - 0.04, hw_), (xa + 0.38, sy1 - 0.3, hw_ + 0.12), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    for i in range(3):
        cx = (xs[i] + xs[i + 1]) / 2
        hh_ = [2.6, 2.1, 1.3][i]
        ik.heap(g, cx, (sy0 + sy1) / 2 - 0.3, (xs[i + 1] - xs[i]) / 2 + 0.05, (sy1 - sy0) / 2 + 0.25, hh_, "m_coal", (0.9, 0.9, 0.9), seed=81 + i,
                base=pad.height(cx, -4.0) - 0.1, top=0.1, rings=8, segs=26, rough=0.12, sink=0.1, rot=0, power=1.1)
    # spilt coal and a barrow in front
    ik.lumps(g, ik.scatter_pts(rng, 40, 8.2, -7.6, 3.0, 0.8, zfn=pad.height), 0.06, "m_coal", (0.8, 0.8, 0.8), rng)
    return rt


def _cooling_tower(g, rng, pad):
    """A natural-draught cooling tower of timber over its pond: louvred air inlets low down, boarded above, open at the top."""
    cx, cy = -7.9, 9.1
    w0x, w0y, w1x, w1y = 5.4, 4.0, 3.9, 2.8
    H = 11.2
    zi = 3.4                 # top of the louvred inlets
    tim = "m_timber"
    col = (0.62, 0.6, 0.58)

    def corner(sx, sy, z):
        f = z / H
        return np.array([cx + sx * (w0x + (w1x - w0x) * f) / 2, cy + sy * (w0y + (w1y - w0y) * f) / 2, z])
    # the pond: a brick kerb round it, water a little below
    px0, px1, py0, py1 = cx - 3.2, cx + 3.2, cy - 2.3, cy + 2.2
    for (a, b) in (((px0, py0), (px1, py0)), ((px1, py0), (px1, py1)), ((px1, py1), (px0, py1)), ((px0, py1), (px0, py0))):
        g.beam((a[0], a[1], 0.1), (b[0], b[1], 0.1), 0.34, 0.5, "m_brick_red", (0.72, 0.68, 0.66), up=Z, ext=(0.17, 0.17), courses=True)
        g.beam((a[0], a[1], 0.37), (b[0], b[1], 0.37), 0.4, 0.06, "m_ashlar_trim", ik.STONE_GREY, up=Z, ext=(0.2, 0.2))
    g.quad((px0 + 0.1, py0 + 0.1, 0.12), (px1 - 0.1, py0 + 0.1, 0.12), (px1 - 0.1, py1 - 0.1, 0.12), (px0 + 0.1, py1 - 0.1, 0.12), "glass_water_pond")
    g.quad((px0 + 0.1, py0 + 0.1, -0.5), (px1 - 0.1, py0 + 0.1, -0.5), (px1 - 0.1, py1 - 0.1, -0.5), (px0 + 0.1, py1 - 0.1, -0.5), "m_stone_rubble", (0.25, 0.27, 0.22))
    # legs, girts, braces
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.beam(corner(sx, sy, 0.0) + (0, 0, -0.3), corner(sx, sy, H), 0.24, 0.24, tim, jit(col, rng, 0.06), up=(1, 0, 0))
    for z in (zi, H - 0.15):
        for (a, b) in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            g.beam(corner(*a, z), corner(*b, z), 0.2, 0.24, tim, jit(col, rng, 0.06), up=Z)
    # louvres round the inlets: slats sloping in, a little gap between each
    for (a, b, sx, sy) in (((-1, -1), (1, -1), 0, -1), ((1, -1), (1, 1), 1, 0), ((1, 1), (-1, 1), 0, 1), ((-1, 1), (-1, -1), -1, 0)):
        k = 0.45
        while k < zi - 0.1:
            p, q = corner(*a, k), corner(*b, k)
            outv = np.array([sx, sy, 0.0])
            g.beam(p + outv * 0.08, q + outv * 0.08, 0.3, 0.025, tim, jit(col, rng, 0.08), up=(sx * 0.55, sy * 0.55, 0.83))
            k += 0.26
        # the boarding above: upright boards
        p0, p1 = corner(*a, zi), corner(*b, zi)
        q0, q1 = corner(*a, H), corner(*b, H)
        nbd = int(np.linalg.norm(p1 - p0) / 0.22)
        for i in range(nbd):
            f0, f1 = i / nbd, (i + 1) / nbd - 0.004
            c = jit(col, rng, 0.09, 0.03)
            pts = [p0 + (p1 - p0) * f0, p0 + (p1 - p0) * f1, q0 + (q1 - q0) * f1, q0 + (q1 - q0) * f0]
            outv = np.array([sx, sy, 0.0]) * 0.01 * (i % 2)
            pts = [pp + outv for pp in pts]
            nrm = np.cross(pts[1] - pts[0], pts[3] - pts[0])
            if nrm @ np.array([sx, sy, 0.0]) < 0:
                pts = pts[::-1]
            g.add(pts, [(0, 1, 2, 3)], tim, c, uvrot=True, uvoff=(rng.uniform(0, 3), 0))
    # dark inside, and the fill seen through the louvres
    g.box((cx - w0x / 2 + 0.25, cy - w0y / 2 + 0.25, 0.4), (cx + w0x / 2 - 0.25, cy + w0y / 2 - 0.25, zi - 0.2), "nosnow_interior", (0.03, 0.035, 0.03))
    g.add([corner(-1, -1, H - 0.3) + (0.1, 0.1, 0), corner(1, -1, H - 0.3) + (-0.1, 0.1, 0), corner(1, 1, H - 0.3) + (-0.1, -0.1, 0), corner(-1, 1, H - 0.3) + (0.1, -0.1, 0)],
          [(0, 1, 2, 3)], "nosnow_interior", (0.02, 0.02, 0.02))
    # the hot water main climbing to the top, and its spray troughs
    ik.pipe(g, [(cx + w0x / 2 + 0.4, cy - 1.0, 0.0), (cx + w0x / 2 + 0.4, cy - 1.0, 2.0), (cx + (w0x + (w1x - w0x) * 0.9) / 2 + 0.3, cy - 1.0, H * 0.9),
                (cx + w1x / 2 - 0.2, cy - 1.0, H + 0.2)], 0.14, jit(srgb("#3A3632"), rng, 0.05), segs=10)
    ik.pipe(g, [(-2.2, 2.4, 0.4), (-4.4, 2.4, 0.4), (-4.4, 8.1, 0.4), (cx + w0x / 2 + 0.4, cy - 1.0, 0.4)], 0.15, jit(srgb("#3A3632"), rng, 0.05), segs=10)
    # a ladder up the side and a little railed walk at the top
    pt.ladder(g, corner(-1, -1, 0.2) + (-0.2, -0.25, 0), corner(-1, -1, H) + (-0.2, -0.25, 0.6), rng, w=0.42)
    g.anchor("steam_b", (cx, cy, H + 0.4))
    g.anchor("steam_c", (cx + 0.9, cy + 0.4, H + 0.3))


def _transformers(g, rng, pad):
    """A fenced compound with two transformers and an H-pole of insulators, and the little brick switch house."""
    x0, x1, y0, y1 = 6.9, 11.25, 0.2, 7.6
    # iron railings
    for (a, b) in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
        a, b = np.array(a), np.array(b)
        L = np.linalg.norm(b - a)
        n = int(L / 0.14)
        for i in range(n + 1):
            p = a + (b - a) * i / n
            if (a[1] == y0 and b[1] == y0) and 8.4 < p[0] < 9.6:
                continue
            g.box((p[0] - 0.012, p[1] - 0.012, -0.1), (p[0] + 0.012, p[1] + 0.012, 1.55 + (0.12 if i % 2 else 0.0)), "m_iron", (0.11, 0.12, 0.11))
        for zz in (0.12, 1.42):
            g.beam((a[0], a[1], zz), (b[0], b[1], zz), 0.03, 0.05, "m_iron", (0.11, 0.12, 0.11), up=Z)
    for k, (tx, ty) in enumerate(((8.0, 3.2), (10.0, 3.2))):
        z = pad.height(tx, ty)
        g.box((tx - 0.8, ty - 0.7, z - 0.1), (tx + 0.8, ty + 0.7, z + 0.25), "m_stone_concrete" if "m_stone_concrete" in mats.SLOTS else "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04),
              bevel=True)
        c = jit(srgb("#3D4238"), rng, 0.05)
        g.box((tx - 0.5, ty - 0.42, z + 0.25), (tx + 0.5, ty + 0.42, z + 1.65), "m_iron", c, bevel=True)
        for i in range(9):
            yy = ty - 0.36 + i * 0.09
            for sx in (-1, 1):
                g.box((tx + sx * 0.5 - (0.12 if sx < 0 else 0), yy - 0.008, z + 0.4), (tx + sx * 0.5 + (0.12 if sx > 0 else 0), yy + 0.008, z + 1.5), "m_iron", c)
        g.box((tx - 0.55, ty - 0.47, z + 1.65), (tx + 0.55, ty + 0.47, z + 1.72), "m_iron", c)
        for bx in (-0.25, 0.0, 0.25):
            g.lathe([(0.0, 0.0), (0.06, 0.0), (0.06, 0.05), (0.09, 0.08), (0.05, 0.12), (0.09, 0.16), (0.05, 0.2), (0.08, 0.24), (0.035, 0.3), (0.0, 0.32)], 8, "m_matte",
                    srgb("#5A3424"), center=(tx + bx, ty, z + 1.72))
    # the H-pole with its crossarms and insulators, wires down to the bushings and away along the hall's wall
    for px in (8.2, 9.8):
        g.beam((px, 6.6, -0.3), (px, 6.6, 7.6), 0.22, 0.22, "m_timber", jit(ik.TAR, rng, 0.05), up=(1, 0, 0), taper=0.75)
    for zz in (6.4, 7.2):
        g.beam((7.6, 6.6, zz), (10.4, 6.6, zz), 0.1, 0.12, "m_timber", jit(ik.TAR, rng, 0.05), up=Z)
        for ix in (7.8, 8.6, 9.4, 10.2):
            g.lathe([(0.0, 0.0), (0.04, 0.0), (0.06, 0.06), (0.04, 0.1), (0.06, 0.15), (0.0, 0.18)], 8, "m_matte", srgb("#E6E2D6"), center=(ix, 6.6, zz + 0.06))
    wire = srgb("#3A3A38")
    for k, ix in enumerate((7.8, 8.6, 9.4)):
        tx = 8.0 if k < 2 else 10.0
        ik.rope(g, [(ix, 6.6, 6.65), (ix + (tx - ix) * 0.5, 4.9, 4.6), (tx - 0.25 + 0.25 * k, 3.2, pad.height(tx, 3.2) + 2.0)], r=0.008, col=wire)
    for ix in (7.8, 8.6, 9.4, 10.2):
        sag = [(ix + (6.4 - ix) * f, 6.6 + (4.6 - 6.6) * f, 7.42 - 0.6 * 4 * f * (1 - f) - 0.9 * f) for f in np.linspace(0, 1, 7)]
        ik.rope(g, sag, r=0.008, col=wire)
    # the switch house
    sx0, sx1, sy0, sy1, zp = 7.6, 10.9, 8.4, 11.15, 3.2
    roofp = rf.ridge_piece(sx0, sx1, sy0, sy1, zp, 35.0, "x", (0.0, 0.0), oh=0.25, verge=(0.18, 0.18), verge_kind=("plain", "plain"), sag=0.03, seed=91)
    sh = pt.Shell(sx0, sy0, sx1, sy1, -0.15, roofp.z_ridge)
    d = sh.opening(0, 1.0, 1.0, 0.0, 2.1, reveal=0.22)
    w = sh.opening(0, 2.45, 0.9, 1.0, 1.3, arch="seg", rise=0.12, arch_n=10, reveal=0.2)
    sh.build(g, ("m_brick_red", (0.96, 0.94, 0.92)), clip=roofp.wall_clip(), zsplit=[0.6, zp], uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 1.4, 0), 1),
             cell=2.0)
    pt.band(g, sh, 0.6, 0.1, 0.03, "m_ashlar_trim", ik.STONE_GREY)
    g.push(d)
    pt.door(g, 1.0, 2.1, rng, col=jit(srgb("#3D4A42"), rng, 0.05), frame_col=jit(srgb("#3D4A42"), rng, 0.05), planks=True, steps=1, worn=0.3)
    g.pop()
    g.push(w)
    ik.arched_window(g, 0.9, 1.3, 0.12, rng, nx=2, nz=3)
    g.pop()
    rf.build(g, [roofp], rf.style("slate", (0.82, 0.82, 0.86), var=0.2), seed=91)


def _forecourt(g, rng, pad):
    """Setts in front of the hall, a gas lamp, a cable drum waiting on a handcart, the gate posts."""
    # the lamp
    lx, ly = -2.9, -7.4
    z = pad.height(lx, ly)
    g.lathe([(0.0, 0.0), (0.16, 0.0), (0.16, 0.1), (0.1, 0.2), (0.07, 0.6), (0.05, 0.62), (0.045, 3.0), (0.07, 3.05), (0.0, 3.06)], 10, "m_iron", (0.12, 0.13, 0.12),
            center=(lx, ly, z - 0.05))
    g.beam((lx - 0.4, ly, z + 2.85), (lx + 0.4, ly, z + 2.85), 0.03, 0.03, "m_iron", (0.12, 0.13, 0.12), up=Z)
    g.lathe([(0.0, 0.0), (0.12, 0.02), (0.2, 0.4), (0.24, 0.44), (0.12, 0.6), (0.03, 0.66), (0.0, 0.7)], 8, "m_iron", (0.12, 0.13, 0.12), center=(lx, ly, z + 3.06))
    g.lathe([(0.0, 0.03), (0.11, 0.03), (0.18, 0.39), (0.0, 0.39)], 8, "glass_window", (1, 1, 1), center=(lx, ly, z + 3.06))
    # a cable drum on a handcart
    cx, cy = -4.4, -9.2
    z = pad.height(cx, cy)
    g.push(vg.translate(cx, cy, z) @ vg.rot_z(25))
    for sy in (-1, 1):
        ik.wheel(g, (0.0, sy * 0.62, 0.42), 0.42, rng, axis="y", col=jit(srgb("#5A4A3A"), rng, 0.05))
    g.box((-0.9, -0.55, 0.42), (0.9, 0.55, 0.5), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))
    g.beam((0.9, -0.3, 0.46), (2.1, -0.25, 0.1), 0.05, 0.06, "m_timber_bare", ik.TIMBER, up=Z)
    g.beam((0.9, 0.3, 0.46), (2.1, 0.25, 0.1), 0.05, 0.06, "m_timber_bare", ik.TIMBER, up=Z)
    g.push(vg.frame((0.0, -0.36, 1.12), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, 0.0), (0.62, 0.0), (0.62, 0.06), (0.36, 0.06), (0.36, 0.66), (0.62, 0.66), (0.62, 0.72), (0.0, 0.72)], 18, "m_timber_bare", jit((0.92, 0.84, 0.72), rng, 0.05))
    g.lathe([(0.37, 0.07), (0.5, 0.07), (0.52, 0.2), (0.52, 0.5), (0.5, 0.65), (0.37, 0.65)], 18, "m_matte", srgb("#2C2A28"), cap_ends=False)
    g.pop()
    g.pop()
    # gate piers at the forecourt's front corners, the gates open
    for gx in (-10.6, -2.6):
        z = pad.height(gx, -11.1)
        g.box((gx - 0.28, -11.25, z - 0.15), (gx + 0.28, -10.7, z + 1.9), "m_brick_red", (0.9, 0.86, 0.84), bevel=True, uvoff=(rng.uniform(0, 2), 0))
        g.box((gx - 0.34, -11.31, z + 1.9), (gx + 0.34, -10.64, z + 2.06), "m_ashlar_trim", ik.STONE, bevel=True)
        g.lathe([(0.0, 0.0), (0.12, 0.0), (0.16, 0.08), (0.12, 0.2), (0.0, 0.24)], 10, "m_ashlar_trim", ik.STONE, center=(gx, -10.975, z + 2.06))
    for (gx, sgn) in ((-10.32, 1), (-2.88, -1)):
        z = pad.height(gx, -11.0)
        g.push(vg.translate(gx, -10.95, z) @ vg.rot_z(sgn * 100))       # the gates stand open into the forecourt
        for i in range(14):
            xx = sgn * (0.1 + i * 0.13) if sgn > 0 else -(0.1 + i * 0.13)
            g.box((abs(xx) - 0.012 if sgn > 0 else -abs(xx) - 0.012, -0.012, 0.1), (abs(xx) + 0.012 if sgn > 0 else -abs(xx) + 0.012, 0.012, 1.6), "m_iron", (0.11, 0.12, 0.11))
        for zz in (0.15, 1.45):
            g.box((0.0 if sgn > 0 else -1.95, -0.02, zz), (1.95 if sgn > 0 else 0.0, 0.02, zz + 0.05), "m_iron", (0.11, 0.12, 0.11))
        g.pop()


def build():
    rng = random.Random(1906)
    g = vg.Geo(1906)
    pad = ik.Pad(-11.45, 11.45, -11.45, 11.45, z=0.13, step=0.5, seed=17, relief=0.025, water=(0.4, 0.4, 0.42))
    pad.hole(-10.7, -6.4, -2.25, 6.3)
    pad.hole(-2.05, -0.9, 6.2, 8.4)
    pad.hole(7.7, 8.5, 10.8, 11.05)
    for (cx, cy, rx, ry, dpt) in ((0.4, -4.4, 1.2, 0.8, 0.1), (4.6, -3.2, 0.8, 1.1, 0.09), (-1.2, -10.7, 1.0, 0.5, 0.08), (6.2, 9.8, 0.9, 0.6, 0.08), (-0.9, 3.2, 0.8, 1.2, 0.09)):
        pad.dip(cx, cy, rx, ry, dpt)
    for (a, b) in (((0.0, -11.4), (-0.6, -6.0)), ((1.5, -11.4), (0.9, -6.0))):
        pad.rut(a, b, 0.2, 0.05)

    def tint(X, Y):
        # coal dust east of the hall and round the staithes and the siding; the forecourt and the switch house cleaner
        k = 0.66 + 0.3 * ik.smooth((-X - 1.5) / 2.0) + 0.12 * ik.smooth((Y - 1.0) / 3.0) * ik.smooth((X - 6.5) / 1.0)
        k = np.minimum(k, 1.0)
        return np.stack([k, k * 0.99, k * 0.97], 1)
    pad.tints.append(tint)
    pad.build(g, "m_paving_cinder", (0.85, 0.83, 0.8), var=0.18, wet=0.5)
    # setts over the forecourt, laid on top of the cinders
    sp = ik.Pad(-10.75, -2.3, -11.3, -6.45, z=0.21, step=0.45, seed=19, relief=0.012, water=(0.6, 0.6, 0.62))
    sp.dip(-6.0, -9.6, 1.3, 0.6, 0.06)
    sp.build(g, "m_paving_setts", (0.9, 0.88, 0.85), var=0.12, wet=0.4)
    _hall(g, rng)
    _boiler_house(g, rng)
    _coal(g, rng, pad)
    _cooling_tower(g, rng, pad)
    _transformers(g, rng, pad)
    _forecourt(g, rng, sp)
    ik.round_chimney(g, -0.5, 9.95, 0.0, 28.0, 1.08, 0.78, rng, name="chimney_a", plinth=3.4, plinth_w=2.5)
    ik.round_chimney(g, 3.9, 9.95, 0.0, 31.0, 1.12, 0.8, rng, name="chimney_b", plinth=3.4, plinth_w=2.55)
    # the flue between them along the back of the boiler house, a low brick duct
    g.box((-0.2, 8.45, -0.1), (3.6, 9.5, 1.6), "m_brick_red", (0.78, 0.74, 0.72), bevel=True, uvoff=(rng.uniform(0, 2), 0))
    g.box((-0.26, 8.4, 1.6), (3.66, 9.55, 1.72), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    P = []
    pr = random.Random(78)
    zf = pad.height
    E = 11.1
    ik.weeds_along(P, (-10.85, 6.5), (-10.85, -6.4), pr, zf, every=0.7, off=(0.0, 0.2), side=1, big=0.3)
    ik.weeds_along(P, (E, -E), (E, -10.7), pr, zf, every=0.8, side=-1, big=0.3)
    ik.weeds_along(P, (E, -8.1), (E, -1.6), pr, zf, every=0.9, side=-1, big=0.2, skip=0.5)
    ik.weeds_along(P, (-1.6, -7.95), (11.2, -7.95), pr, zf, every=1.2, off=(0.0, 0.2), side=-1, big=0.1, skip=0.6)
    ik.weeds_along(P, (6.9, 0.2), (10.9, 0.2), pr, zf, every=0.6, off=(0.0, 0.3), side=1, big=0.3)
    ik.weeds_along(P, (6.9, 7.6), (6.9, 0.2), pr, zf, every=0.6, off=(0.0, 0.3), side=1, big=0.3)
    ik.weeds_along(P, (6.9, 7.6), (6.9, 0.2), pr, zf, every=0.8, off=(0.0, 0.3), side=-1, big=0.2, skip=0.4)
    ik.weeds_along(P, (-11.0, 6.6), (-4.6, 6.6), pr, zf, every=0.6, off=(0.0, 0.2), side=1, big=0.4)
    ik.weeds_along(P, (-4.5, 6.7), (-4.5, 11.0), pr, zf, every=0.6, off=(0.0, 0.25), side=1, big=0.4)
    ik.weeds_along(P, (5.2, -1.5), (10.9, -1.5), pr, zf, every=0.7, off=(0.0, 0.2), side=-1, big=0.3)
    return {"main": g, "parts": [], "plants": P, "age": 0.7}
