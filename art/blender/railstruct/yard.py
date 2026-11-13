"""The rest of the railway's architecture: the tunnel portal, the signal box, the water tower, the goods shed, the coal
stage, and (if time allowed) the stone road bridge and a retaining wall module.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/yard.py [-- --only=tunnel,signal,water,goods,coal,roadbridge,wall] [--noexport]

All in the same brick, limestone, slate, cream and bottle green as station_building_a, from the same kit (rs.py).
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct.rs import (BLACK, BRASS, CLAY, COAL, CREAM, CREAM_LT, ENAMEL_BLUE, GREEN, GREEN_LT, LEAD, OFFWHITE, PAVING, SOOT, STONE, TIMBER, TIMBER_LT,  # noqa: E402
                           ZINC, Opening)

B, S_, A, P = "m_brick", "m_stone", "m_ashlar", "m_paint"
ASH_T = (0.95, 0.95, 0.95)


# ---------------------------------------------------------------- tunnel_portal_a

T_R = 2.75           # radius of the horseshoe
T_ZC = 3.45          # its centre above the terrain: the crown is at 6.20 = 5.75 m above rail top
T_SW = math.radians(20.0)     # how far the arc carries on below its centre line
T_HW = 5.6           # half width of the portal face
T_TOP = 7.25         # string course level
T_BORE = 6.0


def _horseshoe(grow=0.0, n=30, z0=-0.3):
    """The opening's edge from its bottom left, up and over, to its bottom right."""
    r = T_R + grow
    xj = (T_R * math.cos(T_SW)) + grow
    pts = [(-xj, z0)]
    for k in range(n + 1):
        a = -(math.pi / 2 + T_SW) + k * (math.pi + 2 * T_SW) / n
        pts.append((r * math.sin(a), T_ZC + r * math.cos(a)))
    pts.append((xj, z0))
    return pts


def build_tunnel(seed=21):
    """A stone portal: horseshoe arch of separate voussoirs with a keystone, rock-faced flanks, string course and parapet,
    wing walls retreating into the hill, and 6 m of soot-dark lined bore closed at the back. Front (-Y) is the open air."""
    g = rs.Geo(seed)
    with g.group("face"):
        out = _horseshoe(0.0)
        rs.face_with_hole(g, A, _horseshoe(0.22), -3.55, 3.55, -0.3, T_TOP - 0.42, (0.0, T_ZC), ASH_T)
        # the ring: wedge stones round the horseshoe, then long-and-short stones down the jambs
        a_end = math.pi / 2 + T_SW
        nv = 27
        rs.arch_ring(g, 0.0, T_ZC, T_R, -a_end, a_end, -0.10, 0.45, ring=0.58, n=nv, key=nv // 2, key_grow=1.3, key_proud=0.06, ch=0.025)
        xj = T_R * math.cos(T_SW)
        zj = T_ZC - T_R * math.sin(T_SW)
        nj = 6
        for i in range(nj):
            za, zb = -0.3 + i * (zj + 0.3) / nj, -0.3 + (i + 1) * (zj + 0.3) / nj
            wj = 0.78 if i % 2 == 0 else 0.56
            for sx in (-1, 1):
                x0, x1 = sorted((sx * xj, sx * (xj + wj)))
                g.box(S_, (x0, -0.10, za + 0.005), (x1, 0.45, zb - 0.005), ch=0.025, tint=STONE, jit=0.07)
        # rock-faced flanks and the band over the arch
        with g.at((-T_HW, 0, 0)):
            rs.rusticated(g, T_HW - 3.55, -0.3, T_TOP, proud=0.07, rough=0.04)
        with g.at((3.55, 0, 0)):
            rs.rusticated(g, T_HW - 3.55, -0.3, T_TOP, proud=0.07, rough=0.04, start=1)
        with g.at((-3.55, 0, 0)):
            rs.rusticated(g, 7.10, T_TOP - 0.42, T_TOP, proud=0.07, rough=0.04)
        # corbels, string course, parapet, coping
        g.poly(A, [(-T_HW, 0.0, T_TOP - 0.05), (T_HW, 0.0, T_TOP - 0.05), (T_HW, 0.0, T_TOP + 0.5), (-T_HW, 0.0, T_TOP + 0.5)], (0, -1, 0), (0.55, 0.55, 0.55))
        n = round(2 * T_HW / 0.6)
        for i in range(n):
            cx = -T_HW + (i + 0.5) * 2 * T_HW / n
            g.box(S_, (cx - 0.12, -0.20, T_TOP - 0.02), (cx + 0.12, 0.05, T_TOP + 0.22), ch=0.025, tint=STONE, jit=0.06)
        rs.coping_row(g, -T_HW - 0.12, T_HW + 0.12, -0.26, 0.65, T_TOP + 0.22, T_TOP + 0.48, block=1.05, ch=0.04)
        g.box(A, (-T_HW, -0.02, T_TOP + 0.48), (T_HW, 0.55, T_TOP + 1.25), tint=ASH_T, skip=("-z",))
        rs.coping_row(g, -T_HW - 0.06, T_HW + 0.06, -0.09, 0.62, T_TOP + 1.25, T_TOP + 1.42, block=0.95, ch=0.045)
        g.box(A, (-T_HW, 0.0, -0.3), (T_HW, 0.60, T_TOP + 0.3), tint=ASH_T, skip=("-y", "+y", "-z", "+z"))     # the ends of the face wall
    with g.group("bore"):
        # the lining: darker the deeper it goes, and a black end so nothing shows through
        steps = [(0.0, 0.50), (1.2, 0.26), (3.0, 0.10), (T_BORE, 0.03)]
        for (ya, ta), (yb, tb) in zip(steps[:-1], steps[1:]):
            for k in range(len(out) - 1):
                p, q = out[k], out[k + 1]
                mid = ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
                t_ = (ta + tb) / 2
                g.poly("nosnow_ashlar", [(p[0], ya, p[1]), (q[0], ya, q[1]), (q[0], yb, q[1]), (p[0], yb, p[1])], (-mid[0], 0, T_ZC - mid[1]), (t_, t_ * 0.95, t_ * 0.9),
                       smooth=True)
        g.poly("nosnow_dark", [(p[0], T_BORE, p[1]) for p in out], (0, -1, 0), (0.004, 0.004, 0.004))
        g.poly("nosnow_dark", [(-out[0][0], 0.3, 0.02), (out[0][0], 0.3, 0.02), (out[0][0], T_BORE, 0.02), (-out[0][0], T_BORE, 0.02)], (0, 0, 1), (0.02, 0.019, 0.018))
    with g.group("wings"):
        th = math.radians(52.0)
        for sx in (-1, 1):
            n_ = (sx * math.cos(th), -math.sin(th), 0.0)
            with g.at((sx * T_HW, 0.30, 0.0), n=n_):
                rs.wing_wall(g, 6.5, T_TOP + 0.20, 0.42, -0.3, d=1 if sx > 0 else -1, thick=0.8)
    g.anchor("soot_crown", (0.0, -0.15, 6.35))
    g.anchor("soot_bore", (0.0, 0.9, 5.6))
    g.anchor("portal", (0.0, 0.0, 0.45))
    g.anchor("smoke", (0.0, 0.2, 6.3))
    return g


# ---------------------------------------------------------------- signal_box_a

def _glazing(g, w, z0, z1, n, tint=CREAM_LT, door_at=None):
    """A run of large windows in a wall-local frame from x = 0 to w: mullions, a sill rail, two glazing bars each, glass."""
    st = w / n
    g.box(P, (0, -0.03, z0 - 0.09), (w, 0.10, z0), ch=0.012, tint=tint)
    g.box(P, (0, -0.03, z1), (w, 0.10, z1 + 0.12), ch=0.012, tint=tint)
    for i in range(n + 1):
        g.box(P, (i * st - 0.045, -0.02, z0), (i * st + 0.045, 0.09, z1), ch=0.008, tint=tint)
    for i in range(n):
        a, b = i * st + 0.045, (i + 1) * st - 0.045
        for k in (1, 2):
            zz = z0 + (z1 - z0) * k / 3
            g.box(P, (a, 0.01, zz - 0.016), (b, 0.045, zz + 0.016), tint=tint)
        g.box(P, ((a + b) / 2 - 0.016, 0.01, z0), ((a + b) / 2 + 0.016, 0.045, z1), tint=tint)
        g.poly("glass_window", [(a, 0.035, z0), (b, 0.035, z0), (b, 0.035, z1), (a, 0.035, z1)], (0, -1, 0))


def _boarding(g, w, z0, z1, tint=CREAM_LT, board=0.16):
    """Horizontal weatherboards in a wall-local frame: each board its own lapped strip."""
    n = max(1, round((z1 - z0) / board))
    h = (z1 - z0) / n
    for i in range(n):
        g.convex(P, [(0, 0.0, z0 + i * h), (w, 0.0, z0 + i * h), (w, -0.028, z0 + i * h), (0, -0.028, z0 + i * h), (0, 0.0, z0 + (i + 1) * h + 0.01), (w, 0.0, z0 + (i + 1) * h + 0.01),
                     (w, -0.008, z0 + (i + 1) * h + 0.01), (0, -0.008, z0 + (i + 1) * h + 0.01)],
                 [(0, 1, 2, 3), (4, 5, 6, 7), (2, 3, 7, 6), (0, 3, 7, 4), (1, 2, 6, 5)], g.jit(tint, 0.03))


def build_signal_box(seed=31):
    """1 x 1 tile. Brick locking room, glazed timber operating floor looking out over the track (-Y), outside stair on
    the east end, hipped slate roof with finials, a stove pipe."""
    g = rs.Geo(seed)
    X0, X1, Y0, Y1 = -2.75, 2.35, -2.05, 1.45
    ZB, ZS, ZT = 2.75, 3.55, 5.05          # top of the brick, window sill, window head
    W, D = X1 - X0, Y1 - Y0
    with g.group("base"):
        with g.at((X0, Y0, 0), n=(0, -1, 0)):
            ops = [rs.window(g, 1.25, 1.05, w=0.75, h=1.05, bars=(1, 1)), rs.window(g, W - 1.25, 1.05, w=0.75, h=1.05, bars=(1, 1))]
            rs.wall(g, B, W, -0.12, ZB, ops)
            rs.coping_row(g, 0, W, -0.06, 0.02, -0.12, 0.34, block=1.1, ch=0.03)
            rs.enamel_sign(g, W / 2, 1.35, 1.6, 0.36, ENAMEL_BLUE)
            rs.weeds(g, 0.2, W - 0.2, n=9, reach=0.2)
        with g.at((X1, Y1, 0), n=(0, 1, 0)):
            rs.wall(g, B, W, -0.12, ZB, [])
            rs.weeds(g, 0.2, W - 0.2, n=14)
            rs.coping_row(g, 0, W, -0.06, 0.02, -0.12, 0.34, block=1.1, ch=0.03)
        with g.at((X0, Y1, 0), n=(-1, 0, 0)):
            ops = [rs.door(g, D / 2, 0.03, w=0.9, h=2.0, fan=0.30)]
            rs.wall(g, B, D, -0.12, ZB, ops)
        with g.at((X1, Y0, 0), n=(1, 0, 0)):
            rs.wall(g, B, D, -0.12, ZB, [])
            rs.coping_row(g, 0, D, -0.06, 0.02, -0.12, 0.34, block=1.1, ch=0.03)
        for (cx, cy, sx, sy, st) in ((X0, Y0, 1, 1, 0), (X1, Y0, -1, 1, 1), (X0, Y1, 1, -1, 1), (X1, Y1, -1, -1, 0)):
            with g.at((cx, cy, 0)):
                rs.quoins(g, -0.10, ZB + 0.012, sx=sx, sy=sy, start=st)
        rs.coping_row(g, X0 - 0.05, X1 + 0.05, Y0 - 0.06, Y0 + 0.30, ZB - 0.02, ZB + 0.10, block=0.9)        # the stone band the timber stands on
        rs.coping_row(g, X0 - 0.05, X1 + 0.05, Y1 - 0.30, Y1 + 0.06, ZB - 0.02, ZB + 0.10, block=0.9)
        for xx in (X0, X1):
            with g.at((xx, 0, 0), rot_z=90):
                rs.coping_row(g, Y0 + 0.31, Y1 - 0.31, -0.30 if xx == X0 else -0.06, 0.06 if xx == X0 else 0.30, ZB - 0.024, ZB + 0.096, block=0.9)
    with g.group("cabin"):
        z0 = ZB + 0.10
        for (org, n, w, glazed) in (((X0, Y0, 0), (0, -1, 0), W, 6), ((X1, Y0, 0), (1, 0, 0), D, 0), ((X1, Y1, 0), (0, 1, 0), W, -1), ((X0, Y1, 0), (-1, 0, 0), D, 4)):
            with g.at(org, n=n):
                if glazed > 0:
                    _boarding(g, w, z0, ZS - 0.09)
                    _glazing(g, w, ZS, ZT, glazed)
                elif glazed == 0:            # the east end: a door onto the stair landing and two lights
                    _boarding(g, w, z0, ZS - 0.09)
                    _glazing(g, w, ZS, ZT, 4)
                    g.box(P, (0.22, -0.05, z0), (1.14, 0.06, ZT), ch=0.01, tint=GREEN)
                    g.box(P, (0.32, -0.065, z0 + 0.15), (1.04, -0.04, z0 + 0.95), ch=0.012, tint=GREEN_LT)
                    g.poly("glass_window", [(0.32, -0.055, z0 + 1.10), (1.04, -0.055, z0 + 1.10), (1.04, -0.055, ZT - 0.12), (0.32, -0.055, ZT - 0.12)], (0, -1, 0))
                    g.lathe("m_metal", [(0, -0.07), (0.03, -0.055), (0.03, -0.03), (0.014, -0.02), (0.014, 0.0), (0, 0.0)], 8, center=(0.95, -0.05, z0 + 1.02), axis="y", tint=BRASS)
                else:                        # the back: boarded, one small light
                    _boarding(g, w, z0, ZT + 0.12)
                    g.box(P, (w / 2 - 0.45, -0.045, ZS + 0.3), (w / 2 + 0.45, 0.02, ZS + 1.2), ch=0.012, tint=CREAM)
                    g.poly("glass_window", [(w / 2 - 0.38, -0.05, ZS + 0.37), (w / 2 + 0.38, -0.05, ZS + 0.37), (w / 2 + 0.38, -0.05, ZS + 1.13), (w / 2 - 0.38, -0.05, ZS + 1.13)], (0, -1, 0))
                g.poly("nosnow_paint", [(0, 0.105, z0), (w, 0.105, z0), (w, 0.105, ZT + 0.14), (0, 0.105, ZT + 0.14)], (0, -1, 0), (0.05, 0.045, 0.04))      # dark behind the glass
        for (cx, cy) in ((X0, Y0), (X1, Y0), (X0, Y1), (X1, Y1)):
            g.box(P, (cx - 0.096, cy - 0.096, z0), (cx + 0.096, cy + 0.096, ZT + 0.14), ch=0.014, tint=GREEN)
    with g.group("roof"):
        zr = rs.hipped_roof(g, X0, Y0, X1, Y1, ZT + 0.14, pitch=33.0, ov=0.55)
        ze = ZT + 0.14 - 0.55 * math.tan(math.radians(33.0))
        rs.gutter(g, (X0 - 0.5, Y0 - 0.55 - 0.075, ze - 0.01), (X1 + 0.5, Y0 - 0.55 - 0.075, ze - 0.01))
        rs.downpipe(g, (X0 - 0.3, Y0 - 0.63, ze - 0.07), (X0 - 0.06, Y0 - 0.065), 0.0)
        # the stove pipe through the back slope
        sec = [(0.07 * math.cos(a), 0.07 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 10, endpoint=False)]
        px, py = X0 + 1.1, Y1 - 0.7
        g.sweep("m_iron", sec, [(px, py, zr - 0.9), (px, py, zr + 0.55)], tint=(0.05, 0.05, 0.055))
        g.lathe("m_iron", [(0.07, 0.0), (0.15, -0.02), (0.15, 0.02), (0.02, 0.16), (0, 0.16)], 10, center=(px, py, zr + 0.60), tint=(0.05, 0.05, 0.055))
        g.anchor("chimney_a", (px, py, zr + 0.78))
    with g.group("stair"):
        # east end: a timber stair along the wall up to a landing at the cabin door
        z0 = ZB + 0.10
        xs0, xs1 = X1 + 0.06, X1 + 1.02
        yl0, yl1 = Y0 + 0.10, Y0 + 1.30            # the landing, at the front
        g.box("m_matte", (xs0, yl0, z0 - 0.07), (xs1, yl1, z0), ch=0.008, tint=TIMBER_LT)
        nst = 15
        going = (3.06 - yl1) / nst
        riser = z0 / (nst + 1)
        for i in range(nst):
            yy = yl1 + i * going
            zz = z0 - (i + 1) * riser
            g.box("m_matte", (xs0 + 0.02, yy - 0.02, zz - 0.045), (xs1 - 0.02, yy + going + 0.015, zz), ch=0.008, tint=g.jit(TIMBER_LT, 0.08))
        fall = riser / going
        L = (nst + 1) * going
        for xx in (xs0, xs1 - 0.07):
            with g.at(M=rs.frame_axes((xx, yl1, 0), (0, 1, -fall), (-1, 0, 0), (0, 0, 1))):
                g.box(P, (0.0, -0.07, z0 - riser - 0.30), (L - 0.37 / fall, 0.0, z0 - riser + 0.03), ch=0.01, tint=GREEN)
        with g.at(M=rs.frame_axes((xs1, yl1, 0), (0, 1, -fall), (-1, 0, 0), (0, 0, 1))):
            g.box(P, (0.0, 0.0, z0 - riser + 0.92), (L, 0.07, z0 - riser + 0.99), ch=0.012, tint=CREAM_LT)
            g.box(P, (0.0, 0.015, z0 - riser + 0.48), (L, 0.055, z0 - riser + 0.53), ch=0.008, tint=CREAM_LT)
            for px_ in np.linspace(0.05, L - 0.40, 5):
                g.box(P, (px_ - 0.04, 0.0, z0 - riser - 0.05), (px_ + 0.04, 0.08, z0 - riser + 0.99), ch=0.01, tint=CREAM_LT)
        for (a, b, c, d_) in ((xs1 - 0.07, yl0, xs1, yl1), (xs0, yl0, xs1, yl0 + 0.07)):
            g.box(P, (a, b, z0 + 0.92), (c, d_, z0 + 0.99), ch=0.012, tint=CREAM_LT)
            g.box(P, (a, b, z0 + 0.46), (c, d_, z0 + 0.51), ch=0.008, tint=CREAM_LT)
        for (px_, py_) in ((xs1 - 0.04, yl0 + 0.04), (xs1 - 0.04, yl1 - 0.04), (xs0 + 0.04, yl0 + 0.04)):
            g.box(P, (px_ - 0.05, py_ - 0.05, -0.1 if px_ > xs0 + 0.2 else z0 - 0.1), (px_ + 0.05, py_ + 0.05, z0 + 1.02), ch=0.012, tint=GREEN)
    g.anchor("door", (X0 - 0.5, (Y0 + Y1) / 2, 0.0))
    return g


# ---------------------------------------------------------------- water_tower_a

def build_water_tower(seed=41):
    """1 x 1 tile. A square brick tower with stone dressings carrying a bolted iron panel tank, open to the sky with the
    water showing; an iron ladder, a delivery pipe."""
    g = rs.Geo(seed)
    H = 1.85                # half width of the brick tower
    ZT = 6.30               # top of the brick
    TK = 2.40               # half width of the tank
    TZ0, TZ1 = ZT + 0.42, ZT + 2.30
    with g.group("tower"):
        for i, (org, n) in enumerate((((-H, -H, 0), (0, -1, 0)), ((H, -H, 0), (1, 0, 0)), ((H, H, 0), (0, 1, 0)), ((-H, H, 0), (-1, 0, 0)))):
            with g.at(org, n=n):
                ops = [rs.door(g, H, 0.03, w=1.0, h=2.05, rise=0.5)] if i == 0 else [rs.window(g, H, 1.5, w=0.7, h=1.3, bars=(1, 1))]
                ops.append(rs.window(g, H, 3.9, w=0.7, h=1.2, bars=(1, 1)))
                rs.wall(g, B, 2 * H, -0.12, ZT, ops)
                if i:
                    rs.coping_row(g, 0, 2 * H, -0.06, 0.02, -0.12, 0.36, block=1.2, ch=0.03)
                else:
                    rs.coping_row(g, 0, ops[0].x0 - 0.36, -0.06, 0.02, -0.12, 0.36, block=1.2, ch=0.03)
                    rs.coping_row(g, ops[0].x1 + 0.36, 2 * H, -0.06, 0.02, -0.12, 0.36, block=1.2, ch=0.03)
                rs.coping_row(g, -0.04, 2 * H + 0.04, -0.04, 0.02, 3.05, 3.20, block=0.95)
                # the corbelled head: three brick oversails and a stone table
                for k in range(3):
                    g.box(B, (-0.05 * (k + 1), -0.05 * (k + 1), ZT - 0.42 + 0.12 * k + 0.005 * (i % 2)), (2 * H + 0.05 * (k + 1), 0.02, ZT - 0.30 + 0.12 * k + 0.005 * (i % 2)), ch=0.01)
                rs.coping_row(g, -0.22, 2 * H + 0.22, -0.22, 0.05, ZT - 0.06, ZT + 0.12, block=0.95, ch=0.035)
        for (cx, cy, sx, sy, st) in ((-H, -H, 1, 1, 0), (H, -H, -1, 1, 1), (-H, H, 1, -1, 1), (H, H, -1, -1, 0)):
            with g.at((cx, cy, 0)):
                rs.quoins(g, -0.10, ZT - 0.45, sx=sx, sy=sy, start=st)
        g.poly(S_, [(-H - 0.2, -H - 0.2, ZT + 0.11), (H + 0.2, -H - 0.2, ZT + 0.11), (H + 0.2, H + 0.2, ZT + 0.11), (-H - 0.2, H + 0.2, ZT + 0.11)], (0, 0, 1), STONE)
    with g.group("tank"):
        g._iron = True
        # the bearers the tank sits on
        for yy in (-1.5, -0.5, 0.5, 1.5):
            g.box("m_paint", (-TK - 0.05, yy - 0.07, ZT + 0.11), (TK + 0.05, yy + 0.07, TZ0 - 0.006), ch=0.012, tint=BLACK)
        tk_t = (0.040, 0.070, 0.047)
        for si, (org, n) in enumerate((((-TK, -TK, 0), (0, -1, 0)), ((TK, -TK, 0), (1, 0, 0)), ((TK, TK, 0), (0, 1, 0)), ((-TK, TK, 0), (-1, 0, 0)))):
            with g.at((org[0], org[1], 0.005 * (si % 2)), n=n):
                w = 2 * TK
                g.poly(P, [(0, 0, TZ0), (w, 0, TZ0), (w, 0, TZ1), (0, 0, TZ1)], (0, -1, 0), tk_t)
                g.poly("nosnow_paint", [(0, 0.10, TZ0 + 0.1), (w, 0.10, TZ0 + 0.1), (w, 0.10, TZ1), (0, 0.10, TZ1)], (0, 1, 0), (0.02, 0.05, 0.035))
                npn = 4
                for i in range(npn + 1):
                    xx = min(max(i * w / npn, 0.045), w - 0.045)
                    g.box(P, (xx - 0.045, -0.06, TZ0), (xx + 0.045, 0.0, TZ1), ch=0.012, tint=BLACK)
                zm = (TZ0 + TZ1) / 2
                for zz, hh in ((TZ0 + 0.05, 0.05), (zm, 0.04), (TZ1 - 0.06, 0.06)):
                    g.box(P, (-0.02, -0.075, zz - hh), (w + 0.02, 0.0, zz + hh), ch=0.012, tint=BLACK)
                for i in range(npn):                       # a row of bolt heads up every flange would be noise at this size: one boss per panel instead
                    for zz in ((TZ0 + zm) / 2, (zm + TZ1) / 2):
                        cxp = (i + 0.5) * w / npn
                        g.box(P, (cxp - 0.30, -0.02, zz - 0.24), (cxp + 0.30, 0.0, zz + 0.24), ch=0.018, tint=g.jit(tk_t, 0.08))
                g.box(P, (-0.05, -0.08, TZ1 - 0.01), (w + 0.05, 0.12, TZ1 + 0.05), ch=0.015, tint=BLACK)       # the rim
        g.poly("nosnow_paint", [(-TK, -TK, TZ0 + 0.001), (TK, -TK, TZ0 + 0.001), (TK, TK, TZ0 + 0.001), (-TK, TK, TZ0 + 0.001)], (0, 0, -1), (0.02, 0.05, 0.035))
        g.poly("glass_water", [(-TK + 0.1, -TK + 0.1, TZ1 - 0.22), (TK - 0.1, -TK + 0.1, TZ1 - 0.22), (TK - 0.1, TK - 0.1, TZ1 - 0.22), (-TK + 0.1, TK - 0.1, TZ1 - 0.22)], (0, 0, 1))
        for xx in (-0.8, 0.8):                             # two tie rods across the open top
            g.box(P, (xx - 0.03, -TK, TZ1 - 0.02), (xx + 0.03, TK, TZ1 + 0.03), tint=BLACK)
    with g.group("fittings"):
        # the ladder up the east side, clear of the oversailing tank
        lx = TK + 0.12
        sec = [(-0.02, -0.02), (0.02, -0.02), (0.02, 0.02), (-0.02, 0.02)]
        for yy in (-0.24, 0.24):
            g.sweep(P, sec, [(lx, yy, -0.05), (lx, yy, TZ1 + 0.9), (lx - 0.25, yy, TZ1 + 1.0), (lx - 0.45, yy, TZ1 + 0.05)], tint=BLACK, smooth=False)
        z = 0.35
        while z < TZ1 + 0.85:
            g.box(P, (lx - 0.015, -0.24, z - 0.015), (lx + 0.015, 0.24, z + 0.015), tint=BLACK)
            z += 0.30
        for zz in (2.0, 4.2, ZT - 0.2):
            g.box(P, (H, -0.26, zz - 0.02), (lx, -0.22, zz + 0.02), tint=BLACK)
            g.box(P, (H, 0.22, zz - 0.02), (lx, 0.26, zz + 0.02), tint=BLACK)
        # the delivery pipe down the track side to a stop valve
        secp = [(0.065 * math.cos(a), 0.065 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 10, endpoint=False)]
        g.sweep(P, secp, [(-1.0, -TK + 0.2, TZ0 + 0.05), (-1.0, -TK + 0.2, TZ0 - 0.2), (-1.0, -H - 0.14, ZT - 0.75), (-1.0, -H - 0.14, 0.7), (-1.0, -H - 0.45, 0.45)], tint=BLACK)
        g.lathe("m_metal", [(0, -0.02), (0.14, -0.02), (0.14, 0.02), (0, 0.02)], 12, center=(-1.0, -H - 0.14, 1.25), axis="y", tint=BRASS)
    g._iron = False
    g.anchor("water_out", (-1.0, -H - 0.45, 0.45))
    return g


# ---------------------------------------------------------------- goods_shed_a

def build_goods_shed(seed=51):
    """1 x 2 tiles, long axis Y. A track runs through at x = 0 (the tile centre) under an arched door in each gable, beside
    an inside platform at the standard face distance and height; the road side (+X) has a cart door with a stone dock
    and a canopy. The mesh occupies x = -2.65 .. 3.95."""
    g = rs.Geo(seed)
    X0, X1, Y0, Y1 = -2.55, 3.30, -7.40, 7.40
    ZE, PITCH = 5.70, 35.0
    W, L = X1 - X0, Y1 - Y0
    rise = W / 2 * math.tan(math.radians(PITCH))
    F = 1.40
    DZ1, DR = 4.65, 0.62          # rail door: springing and rise (crown 5.27 = 4.82 above rail top)
    DW = 3.0
    with g.group("walls"):
        for sy, (org, n) in ((-1, ((X0, Y0, 0), (0, -1, 0))), (1, ((X1, Y1, 0), (0, 1, 0)))):
            with g.at(org, n=n):
                cx = (0.0 - X0) if sy < 0 else (X1 - 0.0)
                o = Opening(cx - DW / 2, cx + DW / 2, -0.12, DZ1, rise=DR, reveal=0.34, sill=False)
                rs.wall(g, B, W, -0.12, ZE, [o], reveal=0.34)
                pts, (acx, acz, r, a) = o.arc(2)
                nk = 15
                rs.arch_ring(g, acx, acz, r, -a, a, -0.05, 0.34, ring=0.42, n=nk, key=nk // 2, key_grow=1.3, key_proud=0.035, ch=0.02)
                nj = 12
                hj = (DZ1 + 0.12) / nj
                for i in range(nj):
                    wj = 0.42 if i % 2 == 0 else 0.26
                    for s in (-1, 1):
                        xa = o.x0 if s < 0 else o.x1
                        g.box(S_, (min(xa, xa + s * wj), -0.045, -0.12 + i * hj + 0.004), (max(xa, xa + s * wj), 0.34, -0.12 + (i + 1) * hj - 0.004), ch=0.016, tint=STONE, jit=0.07)
                rs.coped_gable(g, W, ZE, rise)
                g.lathe(S_, [(0, -0.05), (0.34, -0.05), (0.40, -0.02), (0.40, 0.0)], 18, center=(W / 2, 0.0, ZE + 0.95), axis="y", tint=g.jit(STONE, 0.04))
                g.lathe("glass_window", [(0, -0.052), (0.26, -0.052)], 14, center=(W / 2, 0.0, ZE + 0.95), axis="y", smooth=False)
        # west side: four bays between brick piers, a lunette-high window in each
        with g.at((X0, Y1, 0), n=(-1, 0, 0)):
            ops = [rs.window(g, L * (i + 0.5) / 4, 3.0, w=1.1, h=1.5, bars=(2, 2)) for i in range(4)]
            rs.wall(g, B, L, -0.12, ZE, ops)
            for i in range(5):
                px = min(max(i * L / 4, 0.42), L - 0.42)
                g.box(B, (px - 0.30, -0.14, -0.12), (px + 0.30, 0.02, ZE - 0.55), ch=0.012)
                g.box(S_, (px - 0.33, -0.17, ZE - 0.55), (px + 0.33, 0.02, ZE - 0.40), ch=0.025, tint=STONE, jit=0.11)
            rs.coping_row(g, 0, L, -0.06, 0.02, -0.12, 0.36, block=1.2, ch=0.03)
            g.box(B, (0.30, -0.05, ZE - 0.40), (L - 0.30, 0.02, ZE - 0.24), ch=0.012)
        # road side: the cart door on its stone dock, a window each side
        with g.at((X1, Y0, 0), n=(1, 0, 0)):
            cd = Opening(L / 2 - 1.35, L / 2 + 1.35, F - 0.05, F + 2.75, reveal=0.20, sill=False)
            ops = [rs.window(g, L * 0.17, 3.0, w=1.1, h=1.5, bars=(2, 2)), cd, rs.window(g, L * 0.83, 3.0, w=1.1, h=1.5, bars=(2, 2))]
            rs.wall(g, B, L, -0.12, ZE, ops, reveal=0.20)
            g.box(S_, (cd.x0 - 0.22, -0.035, cd.z1), (cd.x1 + 0.22, 0.20, cd.z1 + 0.30), ch=0.02, tint=STONE, jit=0.11)
            g.box(S_, (cd.x0 - 0.20, -0.42, -0.12), (cd.x1 + 0.20, 0.25, F - 0.05), ch=0.03, tint=STONE, jit=0.11)                 # the dock
            # the sliding door, half open, of vertical boards
            nb = 9
            for i in range(nb):
                a = cd.x0 - 0.9 + i * 1.75 / nb
                g.box(P, (a + 0.004, 0.10, F - 0.04), (a + 1.75 / nb - 0.004, 0.15, cd.z1 + 0.05), ch=0.006, tint=g.jit(GREEN, 0.06))
            g.box(P, (cd.x0 - 0.9, 0.085, cd.z1 - 0.12), (cd.x0 + 0.85, 0.165, cd.z1 + 0.02), ch=0.008, tint=GREEN_LT)
            g.box("m_iron", (cd.x0 - 1.1, 0.06, cd.z1 + 0.06), (cd.x1 + 0.1, 0.10, cd.z1 + 0.11), tint=(0.06, 0.06, 0.065))
            for i in range(5):
                px = min(max(i * L / 4, 0.42), L - 0.42)
                if abs(px - L / 2) > 1.8:
                    g.box(B, (px - 0.30, -0.14, -0.12), (px + 0.30, 0.02, ZE - 0.55), ch=0.012)
                    g.box(S_, (px - 0.33, -0.17, ZE - 0.55), (px + 0.33, 0.02, ZE - 0.40), ch=0.025, tint=STONE, jit=0.11)
            rs.coping_row(g, 0, cd.x0 - 0.22, -0.06, 0.02, -0.12, 0.36, block=1.2, ch=0.03)
            rs.coping_row(g, cd.x1 + 0.22, L, -0.06, 0.02, -0.12, 0.36, block=1.2, ch=0.03)
            g.box(B, (0.30, -0.05, ZE - 0.40), (L - 0.30, 0.02, ZE - 0.24), ch=0.012)
            # the cart canopy: a lean-to on two iron brackets, zinc on boards, a dagger valance
            cz, cw, ca, cb = F + 3.55, 0.58, L / 2 - 2.1, L / 2 + 2.1
            g.convex(P, [(ca, 0.0, cz + 0.16), (cb, 0.0, cz + 0.16), (cb, -cw, cz), (ca, -cw, cz), (ca, 0.0, cz + 0.08), (cb, 0.0, cz + 0.08), (cb, -cw, cz - 0.08), (ca, -cw, cz - 0.08)],
                     [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (0, 3, 7, 4)], CREAM_LT)
            g.convex("m_matte", [(ca - 0.02, 0.0, cz + 0.175), (cb + 0.02, 0.0, cz + 0.175), (cb + 0.02, -cw - 0.02, cz + 0.012), (ca - 0.02, -cw - 0.02, cz + 0.012),
                                 (ca - 0.02, 0.0, cz + 0.162), (cb + 0.02, 0.0, cz + 0.162), (cb + 0.02, -cw - 0.02, cz + 0.0), (ca - 0.02, -cw - 0.02, cz + 0.0)],
                     [(0, 1, 2, 3), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (0, 3, 7, 4)], ZINC)
            rs.dagger_boards(g, ca, cb, cz - 0.01, 0.34, -cw - 0.02, -cw + 0.03, axis="y")
            for bx in (ca + 0.25, cb - 0.25):
                with g.at((bx, 0.0, 0.0), rot_z=-90):
                    rs.scroll_bracket(g, cz - 0.08, 0.54, sgn=1, x0=0.0, rise=0.75, t=0.02, rings=False)
        for (cx, cy, sx, sy, st) in ((X0, Y0, 1, 1, 0), (X1, Y0, -1, 1, 1), (X0, Y1, 1, -1, 1), (X1, Y1, -1, -1, 0)):
            with g.at((cx, cy, 0)):
                rs.quoins(g, -0.10, ZE - 0.27, sx=sx, sy=sy, start=st)
    with g.group("inside"):
        dk = (0.34, 0.33, 0.32)
        xi0, xi1, yi0, yi1 = X0 + 0.34, X1 - 0.20, Y0 + 0.34, Y1 - 0.34
        NB = "nosnow_brick"
        # the inside faces of the four walls, with the same doorways (seen through the open doors)
        with g.at((xi1, yi0, 0), n=(0, 1, 0)):
            rs.wall(g, NB, xi1 - xi0, -0.10, ZE + 0.3, [Opening(xi1 - DW / 2, xi1 + DW / 2, -0.10, DZ1, rise=DR, reveal=0.0)], tint=dk)
        with g.at((xi0, yi1, 0), n=(0, -1, 0)):
            rs.wall(g, NB, xi1 - xi0, -0.10, ZE + 0.3, [Opening(-xi0 - DW / 2, -xi0 + DW / 2, -0.10, DZ1, rise=DR, reveal=0.0)], tint=dk)
        with g.at((xi0, yi0, 0), n=(1, 0, 0)):
            rs.wall(g, NB, yi1 - yi0, -0.10, ZE, [], tint=dk)
        with g.at((xi1, yi1, 0), n=(-1, 0, 0)):
            rs.wall(g, NB, yi1 - yi0, -0.10, ZE, [Opening(yi1 - 1.35, yi1 + 1.35, F - 0.05, F + 2.75, reveal=0.0)], tint=dk)
        g.box(S_, (1.55, Y0 + 0.34, F - 0.14), (2.10, Y1 - 0.34, F), ch=0.022, tint=g.jit(PAVING, 0.03))
        g.box("nosnow_brick", (1.62, Y0 + 0.34, -0.10), (X1 - 0.20, Y1 - 0.34, F - 0.14), tint=(0.5, 0.5, 0.5), skip=("+z", "-z"))
        for i in range(14):
            ya = Y0 + 0.36 + i * (L - 0.72) / 14
            g.box("m_matte", (2.10, ya + 0.006, F - 0.06), (X1 - 0.20, ya + (L - 0.72) / 14 - 0.006, F - 0.005), tint=g.jit(TIMBER_LT, 0.10))
        # a few crates and sacks on the platform so the open doors show a working shed
        for (bx, by, sz) in ((2.55, -4.6, 0.62), (2.75, -3.8, 0.5), (2.5, 3.1, 0.7), (2.8, 5.2, 0.55), (2.45, 5.9, 0.45)):
            g.box("m_matte", (bx - sz / 2, by - sz / 2, F - 0.01), (bx + sz / 2, by + sz / 2, F + sz * 0.8), ch=0.02, tint=g.jit(TIMBER_LT, 0.15))
    with g.group("roof"):
        ov = 0.25
        c, s = math.cos(math.radians(PITCH)), math.sin(math.radians(PITCH))
        t = math.tan(math.radians(PITCH))
        xr, zr = (X0 + X1) / 2, ZE + rise
        slope = (W / 2 + ov) / c
        ya, yb = Y0 + 0.30, Y1 - 0.30
        ze = ZE - ov * t
        with g.at(M=rs.roof_frame((X1 + ov, ya, ze), (0, 1, 0), (-c, 0, s))):
            rs.slate_slope(g, yb - ya, slope)
        with g.at(M=rs.roof_frame((X0 - ov, yb, ze), (0, -1, 0), (c, 0, s))):
            rs.slate_slope(g, yb - ya, slope)
        rs.ridge_tiles(g, (xr, ya, zr + 0.035), (xr, yb, zr + 0.035), PITCH)
        rs.gutter(g, (X1 + ov + 0.075, ya + 0.02, ze - 0.01), (X1 + ov + 0.075, yb - 0.02, ze - 0.01))
        rs.gutter(g, (X0 - ov - 0.075, ya + 0.02, ze - 0.01), (X0 - ov - 0.075, yb - 0.02, ze - 0.01))
        rs.downpipe(g, (X1 + ov + 0.075, yb - 0.4, ze - 0.07), (X1 + 0.065, yb - 0.4), 0.0)
        rs.downpipe(g, (X0 - ov - 0.075, ya + 0.4, ze - 0.07), (X0 - 0.065, ya + 0.4), 0.0)
    g.anchor("soot_door_a", (0.0, Y0 - 0.1, 5.25))
    g.anchor("soot_door_b", (0.0, Y1 + 0.1, 5.25))
    g.anchor("door", (X1 + 0.6, 0.0, F))
    g.anchor("platform_edge_a", (1.55, Y0 + 0.34, F))
    g.anchor("platform_edge_b", (1.55, Y1 - 0.34, F))
    return g


# ---------------------------------------------------------------- coal_stage_a

def build_coal_stage(seed=61):
    """1 x 1 tile. A brick-faced coaling platform at wagon-floor height with a stone edge, bins of old sleepers heaped
    with coal, a hand crane with its tub, steps at one end. Front (-Y) is the track side."""
    g = rs.Geo(seed)
    X0, X1, Y0, Y1 = -2.5, 3.3, -2.2, 2.2
    H = 1.45
    with g.group("platform"):
        g.box(B, (X0, Y0, -0.12), (X1, Y1, H - 0.12), skip=("+z",))
        rs.coping_row(g, X0 - 0.04, X1 + 0.04, Y0 - 0.04, Y0 + 0.42, H - 0.12, H, block=0.82, ch=0.022)
        rs.coping_row(g, X0 - 0.04, X1 + 0.04, Y1 - 0.30, Y1 + 0.04, H - 0.12, H, block=0.82, ch=0.022)
        for xx in ((X0 - 0.04, X0 + 0.30), (X1 - 0.30, X1 + 0.04)):
            with g.at(rot_z=90):
                rs.coping_row(g, Y0 + 0.42, Y1 - 0.30, -xx[1], -xx[0], H - 0.12, H, block=0.82, ch=0.022)
        rs.paving(g, X0 + 0.30, Y0 + 0.42, X1 - 0.30, Y1 - 0.30, H - 0.02, tint=(0.62, 0.60, 0.58))
        # brick piers on the track face
        for px in (X0 + 0.3, -1.1, 1.1, X1 - 0.3):
            g.box(B, (px - 0.25, Y0 - 0.10, -0.12), (px + 0.25, Y0 + 0.02, H - 0.14), ch=0.012)
    with g.group("bins"):
        # bins of upright sleepers along the back and between
        def sleeper_wall(x0, y0, x1, y1, h=1.15):
            n = max(1, round(math.hypot(x1 - x0, y1 - y0) / 0.26))
            for i in range(n):
                t0, t1 = i / n, (i + 1) / n
                ax, ay, bx, by = x0 + (x1 - x0) * t0, y0 + (y1 - y0) * t0, x0 + (x1 - x0) * t1, y0 + (y1 - y0) * t1
                hh = h * (1 + g.rng.uniform(-0.05, 0.06))
                lo = (min(ax, bx) + 0.006 if abs(x1 - x0) > 0.1 else ax - 0.07, min(ay, by) + 0.006 if abs(y1 - y0) > 0.1 else ay - 0.07, H - 0.05)
                hi = (max(ax, bx) - 0.006 if abs(x1 - x0) > 0.1 else ax + 0.07, max(ay, by) - 0.006 if abs(y1 - y0) > 0.1 else ay + 0.07, H + hh)
                g.box("m_matte", lo, hi, ch=0.015, tint=g.jit(TIMBER, 0.18, 0.04))

        sleeper_wall(X0 + 0.45, Y1 - 0.45, X1 - 1.9, Y1 - 0.45)
        g.box("m_matte", (X0 + 0.36, Y1 - 0.36, H + 0.62), (X1 - 1.81, Y1 - 0.25, H + 0.74), ch=0.012, tint=g.jit(TIMBER, 0.1))          # walings bolted along the backs
        for wx in (X0 + 0.36, -0.46, X1 - 1.81):
            g.box("m_matte", (wx - 0.11, Y0 + 1.3, H + 0.62), (wx, Y1 - 0.3, H + 0.74), ch=0.012, tint=g.jit(TIMBER, 0.1))
        for bx in np.linspace(X0 + 0.7, X1 - 2.1, 6):
            g.box("m_iron", (bx - 0.02, Y1 - 0.24, H + 0.65), (bx + 0.02, Y1 - 0.225, H + 0.71), tint=(0.08, 0.08, 0.085))
        sleeper_wall(X0 + 0.45, Y0 + 1.25, X0 + 0.45, Y1 - 0.45)
        sleeper_wall(-0.55, Y0 + 1.25, -0.55, Y1 - 0.45)
        sleeper_wall(X1 - 1.9, Y0 + 1.6, X1 - 1.9, Y1 - 0.45)
        rs.heap(g, -1.3, 0.55, H - 0.03, 0.80, 1.45, 1.25, rings=7, seg=18, rough=0.3, lumps=46)
        rs.heap(g, 0.42, 0.60, H - 0.03, 1.02, 1.40, 0.98, rings=7, seg=18, rough=0.3, lumps=46)
        rs.heap(g, -1.25, -1.0, H - 0.03, 0.75, 0.5, 0.34, rings=4, seg=12, rough=0.3, lumps=18)
        rs.heap(g, 0.45, -0.95, H - 0.03, 0.8, 0.45, 0.3, rings=4, seg=12, rough=0.3, lumps=18)
    with g.group("crane"):
        g._iron = True
        cx, cy = X1 - 0.95, Y0 + 0.95
        g.lathe("m_paint", [(0, 0), (0.24, 0), (0.24, 0.08), (0.14, 0.14), (0.11, 0.5), (0.085, 2.6), (0.11, 2.66), (0.11, 2.74), (0, 2.78)], 12, center=(cx, cy, H - 0.03), tint=BLACK)
        sec = [(-0.035, -0.05), (0.035, -0.05), (0.035, 0.05), (-0.035, 0.05)]
        tip = (cx - 1.25, cy - 1.15, H + 3.35)
        g.sweep("m_paint", sec, [(cx, cy, H + 1.3), tip], tint=BLACK, smooth=False)
        g.sweep("m_paint", [(-0.015, -0.015), (0.015, -0.015), (0.015, 0.015), (-0.015, 0.015)], [(cx, cy, H + 2.7), tip], tint=BLACK, smooth=False)
        g.sweep("m_iron", [(-0.008, -0.008), (0.008, -0.008), (0.008, 0.008), (-0.008, 0.008)], [tip, (tip[0], tip[1], H + 1.25)], tint=(0.08, 0.08, 0.085), smooth=False)
        g.lathe("m_paint", [(0, -0.09), (0.09, -0.06), (0.09, 0.06), (0, 0.09)], 10, center=(tip[0], tip[1], tip[2]), axis="x", tint=BLACK)
        # the tub, half full
        g.lathe("m_iron", [(0, 0.0), (0.26, 0.0), (0.33, 0.52), (0.35, 0.55), (0.31, 0.55), (0.25, 0.06), (0, 0.06)], 12, center=(tip[0], tip[1], H + 0.62), tint=(0.10, 0.10, 0.105))
        rs.heap(g, tip[0], tip[1], H + 1.02, 0.29, 0.29, 0.20, rings=3, seg=10)
    with g.group("steps"):
        g._iron = False
        # brick steps up the west end
        n = 8
        for i in range(n):
            g.box(S_, (X0 - 0.95, Y1 - 0.02 - (i + 1) * 0.28, -0.12), (X0, Y1 - 0.02 - i * 0.28, H - (i + 1) * (H / (n + 1))), ch=0.02, tint=STONE, jit=0.06)
    g.anchor("coal", (-1.3, 0.40, H + 1.0))
    g.anchor("soot_coal", (-0.4, 0.4, H + 0.4))
    return g


# ---------------------------------------------------------------- retaining_wall_8m

def build_retaining_wall(seed=71, h=4.0, _p=8.0):
    """An 8 m module of rock-faced limestone retaining wall, along Y. The face is the plane x = 0 looking toward -X, the
    foot is at z = 0, the retained ground is on +X; plinth course below, coping stones on top. Chains along Y."""
    g = rs.Geo(seed, period_y=8.0)
    with g.at((0, 4.0, 0), n=(-1, 0, 0)):
        rs.rusticated(g, 8.0, 0.42, h - 0.22, proud=0.06, rough=0.035)
        rs.coping_row(g, 0.0, 8.0, -0.15, 0.05, -0.15, 0.42, block=1.0, ch=0.04)
        rs.coping_row(g, 0.0, 8.0, -0.13, 0.60, h - 0.22, h, block=0.8, ch=0.04)
    g.anchor("top_a", (0.0, -4.0, h))
    g.anchor("top_b", (0.0, 4.0, h))
    return g


# ---------------------------------------------------------------- bridge_road_stone_a

def build_road_bridge(seed=81):
    """A small humpback stone bridge carrying a lane over the river: one segmental arch of 5 m in the middle of its two
    tiles (16 m). The road runs along Y; z = 0 is the road level where the lane meets it (y = -8, +8), level approaches
    between walls for 4 m at either end, then the hump, its crown 0.85 m higher. The banks fall away under the
    approaches (the land is 2 m below the road at y = +/-4), so the approach walls go down like the abutments."""
    g = rs.Geo(seed)
    HWD, RW = 2.15, 1.80              # half width over the spandrels, half width of the carriageway
    SP, ZS, RISE, RING, ZB = 2.5, -1.9, 1.9, 0.42, -6.0
    AP = 8.0                          # where the approaches end
    r = (SP * SP + RISE * RISE) / (2 * RISE)
    cz = ZS + RISE - r
    a = math.asin(SP / r)

    def zr(y):
        return 0.85 * math.cos(math.pi * y / 8.0) ** 2 if abs(y) < 4.0 else 0.0

    with g.group("arch"):
        nv = 15
        cuts = [-HWD - 0.045, -0.72, 0.72, HWD + 0.045]
        with g.at(M=rs.frame_axes((0, 0, 0), (0, 1, 0), (-1, 0, 0), (0, 0, 1))):
            for k in range(nv):
                a0, a1 = -a + k * 2 * a / nv, -a + (k + 1) * 2 * a / nv
                key = k == nv // 2
                st = [cuts[0]] + [c + (0.2 if (k + j) % 2 else -0.2) for j, c in enumerate(cuts[1:-1])] + [cuts[-1]]
                for j in range(len(st) - 1):
                    rs.arch_ring(g, 0.0, cz, r, a0, a1, st[j] - (0.045 if key and j == 0 else 0.0) + 0.003, st[j + 1] + (0.045 if key and j == len(st) - 2 else 0.0) - 0.003,
                                 ring=RING * (1.25 if key else 1.0), n=1, ch=0.022, gap=0.005)
            for k in range(16):
                a0, a1 = -a + k * 2 * a / 16, -a + (k + 1) * 2 * a / 16
                rb = r + 0.06
                am = (a0 + a1) / 2
                g.poly(A, [(rb * math.sin(a0), -HWD, cz + rb * math.cos(a0)), (rb * math.sin(a1), -HWD, cz + rb * math.cos(a1)), (rb * math.sin(a1), HWD, cz + rb * math.cos(a1)),
                           (rb * math.sin(a0), HWD, cz + rb * math.cos(a0))], (-math.sin(am), 0, -math.cos(am)), (0.3, 0.29, 0.27))
    with g.group("walls"):
        rr = r + 0.22
        ys = sorted(set([-4.0, 4.0, -SP, SP] + [rr * math.sin(t) for t in np.linspace(-a, a, 15)] + list(np.linspace(-AP, AP, 33))))

        def bottom(y):
            return cz + math.sqrt(max(rr * rr - y * y, 0.0)) if abs(y) < SP + 0.1 else ZB

        for sx in (-1, 1):
            for i in range(len(ys) - 1):
                y0, y1 = ys[i], ys[i + 1]
                nz_ = max(1, int(math.ceil((zr(y0) - min(bottom(y0), bottom(y1))) / 0.6)))
                for j in range(nz_):                 # in cells: the river's line needs vertices
                    b0, b1, t0, t1 = bottom(y0), bottom(y1), zr(y0) + 0.02, zr(y1) + 0.02
                    g.poly(A, [(sx * HWD, y0, b0 + (t0 - b0) * j / nz_), (sx * HWD, y1, b1 + (t1 - b1) * j / nz_), (sx * HWD, y1, b1 + (t1 - b1) * (j + 1) / nz_),
                               (sx * HWD, y0, b0 + (t0 - b0) * (j + 1) / nz_)], (sx, 0, 0), ASH_T)
        for sy in (-1, 1):              # the abutment faces the river runs past, with a springer course
            g.poly(A, [(-HWD, sy * SP, ZB), (HWD, sy * SP, ZB), (HWD, sy * SP, ZS + 0.12), (-HWD, sy * SP, ZS + 0.12)], (0, -sy, 0), ASH_T)
            with g.at((-sy * (HWD + 0.03), sy * SP, 0), n=(0, -sy, 0)):
                rs.coping_row(g, -0.05, 2 * HWD + 0.11, -0.10, 0.05, ZS - 0.22, ZS + 0.0, block=0.9, ch=0.03)
            g.poly(A, [(-HWD, sy * AP, ZB), (HWD, sy * AP, ZB), (HWD, sy * AP, -0.02), (-HWD, sy * AP, -0.02)], (0, sy, 0), ASH_T)
    with g.group("deck"):
        n = 32
        for i in range(n):
            y0, y1 = -AP + i * 2 * AP / n, -AP + (i + 1) * 2 * AP / n
            sl = (zr(y1) - zr(y0)) / (y1 - y0)
            g.poly("m_road", [(-RW, y0, zr(y0)), (RW, y0, zr(y0)), (RW, y1, zr(y1)), (-RW, y1, zr(y1))], (0, 0, 1), g.jit((1.0, 1.0, 1.0), 0.05))
            for sx in (-1, 1):
                # the frame runs along the road with the hump's slope; local y runs outward from the kerb line
                M = rs.frame_axes((sx * RW, y0, zr(y0)), (0, 1, sl), (sx, 0, 0), (0, 0, 1))
                with g.at(M=M):
                    L = y1 - y0
                    T = HWD - RW
                    end0, end1 = i == 0, i == n - 1
                    g.box(A, (0, 0.0, -0.05), (L, T, 0.82), tint=ASH_T, skip=("-z", "-x", "+x"))
                    g.box(S_, (0.004, -0.06, 0.82), (L - 0.004, T + 0.06, 0.97), ch=0.016, tint=STONE, jit=0.10)
                    g.box(S_, (0.004, T - 0.02, -0.16), (L - 0.004, T + 0.09, 0.0), ch=0.018, tint=STONE, jit=0.10)       # the string course under the parapet
        for sx in (-1, 1):
            for sy in (-AP / 3.7 + 0.08, AP / 3.7 - 0.08):          # terminal piers where the lane comes on
                px, py = sx * (RW + (HWD - RW) / 2), sy * 3.70
                g.box(A, (px - 0.30, py - 0.28, ZB), (px + 0.30, py + 0.28, 1.12), tint=ASH_T, skip=("-z",))
                g.box(S_, (px - 0.37, py - 0.35 if sy < 0 else py - 0.35, 1.12), (px + 0.37, py + 0.35, 1.30), ch=0.04, tint=STONE, jit=0.11)
                g.convex(S_, [(px - 0.30, py - 0.28, 1.30), (px + 0.30, py - 0.28, 1.30), (px + 0.30, py + 0.28, 1.30), (px - 0.30, py + 0.28, 1.30), (px, py, 1.52)],
                         [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], g.jit(STONE, 0.04))
    g.anchor("road_a", (0.0, -AP, 0.0))
    g.anchor("road_b", (0.0, AP, 0.0))
    g.anchor("crown", (0.0, 0.0, 0.85))
    return g


# ---------------------------------------------------------------- run

def _one(g, asset_id, notes, footprint, export=True, ground=True, extra=None, shots=("far", "near"), shade=None, **kw):
    rs.quick_report(g, asset_id, ignore=() if ground else ("ground_contact", "attachments", "not_too_perfect"))
    ob = rs.finish(g, asset_id, shade=shade or yard_shade(asset_id, g))
    print(asset_id, "tris", shapes.tri_count(ob))
    if export:
        rs.export_asset(ob, asset_id, anchors=g.anchors, footprint=footprint, notes=notes, ground=ground, extra=extra, wmask_ground_z=GROUND_Z.get(asset_id, 0.0))
    if shots:
        rs.shots(ob, asset_id, shots, **kw)
    return ob


def yard_shade(asset_id, g):
    """Each asset's own history, the part the shared weathering layer cannot know."""
    if asset_id == "tunnel_portal_a":            # forty years of exhaust rolling out under the crown: the fan above it
        return rs.weather(seed=21, soot=[(0.0, -0.25, 6.0)], soot_r=3.3)
    if asset_id == "signal_box_a":
        return rs.weather(seed=31, peel=0.45)
    if asset_id == "goods_shed_a":               # engines draw through both doors; paint goes first at the foot of the cart door
        return rs.weather(seed=51, soot=[(0.0, -7.55, 5.2), (0.0, 7.55, 5.2)], soot_r=2.0, peel=0.45,
                          worn=[(3.3, -1.6, 4.0, 1.6, 1.2, 1.5, 0.8)])
    if asset_id == "coal_stage_a":               # coal dust and oil trodden into everything near the bins
        return rs.weather(seed=61, dust=((-0.4, 0.3, 1.6), 4.6), peel=0.6, rust_feet=[1.42])
    if asset_id == "water_tower_a":              # the delivery pipe weeps; the tank rusts at its seams
        return rs.weather(seed=41, peel=0.55, drips=[(-1.0, -1.95, 5.6, 0.0)],
                          stains=[(sx * 2.4, sy * 2.4, 6.70, 0.5, 2.6, (0.80, 0.62, 0.50), 0.7) for sx in (-1, 1) for sy in (-1, 1)])
    if asset_id == "bridge_road_stone_a":
        return rs.weather(seed=81, tide=(-2.75, 2.2))
    if asset_id == "retaining_wall_8m":
        return rs.weather(seed=71, along="y")
    return rs.weather(seed=len(asset_id) * 7)


GROUND_Z = {"bridge_road_stone_a": -3.0}          # where the weathering mask's ground is, when it is not z = 0


VC = " Vertex colour RGB is tint and must multiply base colour."


def main():
    only = rs.ARGS.get("only", "tunnel,signal,water,goods,coal,roadbridge,wall").split(",")
    ex = "noexport" not in rs.ARGS
    if "tunnel" in only:
        lib.reset()
        _one(build_tunnel(), "tunnel_portal_a", "Stone tunnel portal. Origin at the track centre on the terrain at the portal face; the track runs along Y, the open air is -Y and the "
             "hill +Y. Horseshoe opening 5.17 m wide at its narrowest, crown 6.20 above the terrain = 5.75 m above rail top. The face wall is 11.2 m wide and 8.67 m high; 6 m of "
             "soot-dark lined bore behind it ends in a black wall, so nothing shows through: hide the track beyond y = 6. Two wing walls retreat into the hill at 52 degrees. "
             "ground=False: the origin is at the portal face, not the footprint centre. Anchors: portal (rail top at the face), smoke (where exhaust rolls out under the crown)." + VC,
             None, ex, ground=False, extra={"opening": {"min_width": 5.17, "crown_z": 6.20, "bore_depth": T_BORE}}, az=200.0)
    if "signal" in only:
        lib.reset()
        _one(build_signal_box(), "signal_box_a", "Signal box, 1 x 1 tile. The glazed front looks out over the track at -Y; the outside stair is on the +X end. "
             "Anchors: chimney_a (stove pipe), door (locking room door, -X end)." + VC, [1, 1], ex, shots=("far", "near"))
    if "water" in only:
        lib.reset()
        _one(build_water_tower(), "water_tower_a", "Water tower, 1 x 1 tile: brick tower, bolted iron panel tank open to the sky (the water is the glass_water slot). The delivery "
             "pipe comes down the -Y (track) side: anchor water_out, for a water crane's supply." + VC, [1, 1], ex)
    if "goods" in only:
        lib.reset()
        _one(build_goods_shed(), "goods_shed_a", "Goods shed, 1 x 2 tiles, long axis Y. Origin on the terrain at the tile pair's centre, which is also the centre line of the track "
             "that runs through the shed along Y under the arched doors (3.0 m wide, crown 4.82 m above rail top). Inside, a platform on the +X side with its face 1.55 m from the "
             "track centre and its top at z = 1.40. The road side is +X: cart door on a stone dock under a canopy. The mesh occupies x = -2.9 .. 3.95 (it is set toward the road "
             "side of its tiles so the track can pass at the tile centre)." + VC, [1, 2], ex, az=140.0,
             extra=dict(track_openings=[dict(min=[-1.52, -100.0, -1.0], max=[1.55, 100.0, 5.27])]))       # through the doors, beside the inside platform
    if "coal" in only:
        lib.reset()
        _one(build_coal_stage(), "coal_stage_a", "Coal stage, 1 x 1 tile: a brick coaling platform 1.45 m high with sleeper-built bins, coal heaps and a hand crane. Front (-Y) is "
             "the track side. Anchor coal: the top of the main heap." + VC, [1, 1], ex)


    if "roadbridge" in only:
        lib.reset()
        _one(build_road_bridge(), "bridge_road_stone_a", "Humpback stone road bridge over the river: 16 m, the whole of its two-tile footprint. Origin at the road centre over the "
             "crown's foot, at road level; the road runs along Y and meets the lane at z = 0 at y = -8 and +8 (anchors road_a, road_b), level between walls for 4 m, then rising "
             "0.85 m over the crown (anchor crown). One segmental arch of 5.0 m springing at z = -1.9; abutments and approach walls go down to z = -6.0, so the banks may fall "
             "away under the approaches (Hollowbrook: water at z = -3.0, the land 2 m under the road at y = +/-4). 4.3 m over the parapets, 3.6 m of carriageway on slot "
             "m_road (a plain strip: give it the lane's material). ground=False: z = 0 is the road, not the river bed." + VC, None, ex, ground=False, az=250.0, ground_z=-3.0,
             extra=dict(site=dict(road_z=0.0, length_m=16.0, springing_z=-1.9, water_below_springing_m=">= 0.6", body_bottom_z=-6.0)))
    if "wall" in only:
        lib.reset()
        _one(build_retaining_wall(), "retaining_wall_8m", "Retaining wall module, 8 m along Y, 4.0 m high: rock-faced limestone on a plinth course under coping stones. The face is "
             "the plane x = 0 looking toward -X, the foot at z = 0, the retained ground on +X (the back is open: bury it). Chains along Y; every course ends in a joint at the "
             "module ends. ground=False: the origin is on the face line, not the footprint centre." + VC, None, ex, ground=False, az=235.0)


if __name__ == "__main__":
    main()
