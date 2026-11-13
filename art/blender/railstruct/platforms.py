"""The platform kit: 8 m modules along Y that chain seamlessly, the island canopy and the footbridge.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/platforms.py [-- --only=side,ramp,canopy,bridge] [--noexport]

The numbers everything is built to (and the sidecars state):
  tile 8 m; a track runs along Y through x = 0 of its tile; rail top 0.45 m above the terrain.
  platform face 1.55 m from the track centre line; platform top 0.95 m above rail top = 1.40 m above the terrain.
  a side platform therefore occupies x = 1.55 .. 4.00 of the track's own tile (2.45 m), and two back to back make a
  4.90 m island between two tracks 8 m apart.
Origins: platform modules have their origin on the track centre line on the terrain, platform on the +X side; rotate
180 degrees about Z for the other side. The island canopy has its origin on the island's centre line on the terrain; the
footbridge at the midpoint between the two tracks it spans, on the terrain. All of them share that z datum, so every
piece of a station is placed at the terrain height of the track.

PLAN: do the modules chain with no seam and no doubled post; does the white edge line read from the far camera; does
the footbridge clear a train (deck underside 4.8 m above rail top) and land on both platforms; is every tread, coping and
roof real geometry for snow?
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
from railstruct.rs import CREAM, CREAM_LT, GREEN, GREEN_LT, LEAD, OFFWHITE, STONE, TIMBER, TIMBER_LT, ZINC  # noqa: E402

F = 1.40          # platform top above the terrain
FACE = 1.55       # platform face from the track centre line
BACK = 4.00       # the tile edge
HALF = 4.0
B, S_, P = "m_brick", "m_stone", "m_paint"
DIMS = {"tile": 8.0, "rail_top_z": 0.45, "platform_face_x": FACE, "platform_top_z": F, "platform_back_x": BACK, "platform_width": BACK - FACE}


def along_y(origin=(0, 0, 0), fall=0.0):
    """A frame whose x runs along world +Y (falling `fall` metres per metre), y toward world -X, z up."""
    return rs.frame_axes(origin, (0, 1, -fall), (-1, 0, 0), (0, 0, 1))


def _platform_top(g, x_a, x_b, fall=0.0, fence=True, posts=(1.0, 3.0, 5.0, 7.0), y0=-HALF):
    """Coping with its white line, flags, back edging and fence from local x_a to x_b along the platform (0 = y0)."""
    with g.at(M=along_y((0, y0, 0), fall)):
        L = x_b - x_a
        n = max(1, round(L / 0.8))
        st = L / n
        for i in range(n):
            a, b = x_a + i * st + 0.004, x_a + (i + 1) * st - 0.004
            g.box(S_, (a, -(FACE + 0.52), F - 0.12), (b, -FACE, F), ch=0.022, tint=STONE, jit=0.06)
            if g.rng.random() < 0.84:          # the whitewashed edge line: renewed by hand, scuffed by boots, gone in places
                la = a + 0.012 + (g.rng.uniform(0.05, 0.35) if g.rng.random() < 0.35 else 0.0)
                lb = b - 0.012 - (g.rng.uniform(0.05, 0.30) if g.rng.random() < 0.35 else 0.0)
                wl = g.rng.uniform(0.085, 0.11)
                g.box(P, (la, -(FACE + 0.075 + wl), F - 0.002), (lb, -(FACE + 0.075), F + 0.003), tint=g.jit((0.50, 0.49, 0.45), 0.22), skip=("-z",))
        rs.paving(g, x_a, -(BACK - 0.22), x_b, -(FACE + 0.52), F, rows=3)
        rs.coping_row(g, x_a, x_b, -BACK, -(BACK - 0.22), F - 0.12, F, block=0.8)
        g.box(B, (x_a, -(FACE + 0.07), F - 0.27), (x_b, -(FACE + 0.035), F - 0.115), ch=0.01)        # the corbel course under the coping
    if fence:
        with g.at(M=rs.frame_axes((BACK - 0.10, y0, 0), (0, 1, -fall), (-1, 0, 0), (0, 0, 1))):
            rs.picket_fence(g, x_a, x_b, F, h=1.10, post_xs=[p for p in posts if x_a < p < x_b])


def build_platform(seed=1, fence=True):
    g = rs.Geo(seed, period_y=8.0)
    z1 = F - 0.115
    g.poly(B, [(FACE + 0.07, HALF, -0.12), (FACE + 0.07, -HALF, -0.12), (FACE + 0.07, -HALF, z1), (FACE + 0.07, HALF, z1)], (-1, 0, 0))
    g.poly(B, [(BACK - 0.04, -HALF, -0.12), (BACK - 0.04, HALF, -0.12), (BACK - 0.04, HALF, z1), (BACK - 0.04, -HALF, z1)], (1, 0, 0))
    for y, d in ((-HALF, -1), (HALF, 1)):
        g.poly(B, [(FACE + 0.07, y, -0.12), (BACK - 0.04, y, -0.12), (BACK - 0.04, y, F - 0.012), (FACE + 0.07, y, F - 0.012)], (0, d, 0))
    _platform_top(g, 0.0, 8.0, fence=fence)
    g.anchor("platform_edge_a", (FACE, -HALF, F))
    g.anchor("platform_edge_b", (FACE, HALF, F))
    return g


def build_ramp(seed=2, mirror=False, fence=True):
    """The sloping end, all of it inside one tile: level with the platform at y = -4, down to the ground 7.6 m on, a white
    gate across its foot. It stands ON the platform's last tile (never on the tile beyond: there the line curves or a
    turnout begins)."""
    g = rs.Geo(seed, period_y=8.0)
    run = 7.6
    t = (F - 0.02) / run
    M = np.diag([1.0, -1.0, 1.0, 1.0]) if mirror else np.eye(4)
    with g.at(M=M):
        z1 = F - 0.115
        ye = -HALF + run
        for x, d in ((FACE + 0.07, -1), (BACK - 0.04, 1)):
            g.poly(B, [(x, -HALF, -0.12), (x, ye, -0.12), (x, ye, z1 - run * t), (x, -HALF, z1)], (d, 0, 0))
        g.poly(B, [(FACE + 0.07, -HALF, -0.12), (BACK - 0.04, -HALF, -0.12), (BACK - 0.04, -HALF, F - 0.012), (FACE + 0.07, -HALF, F - 0.012)], (0, -1, 0))
        _platform_top(g, 0.0, run, fall=t, fence=fence, posts=(1.0, 3.0, 5.0, 7.0))
        g.box(S_, (FACE, ye - 0.02, -0.12), (BACK, ye + 0.22, 0.045), ch=0.02, tint=g.jit(STONE, 0.05))     # the kerb at the foot
        # a white paling gate across the foot: the platform ends here, inside its own tile, and nobody walks on down the line
        W = (BACK - 0.10) - (FACE + 0.30)
        with g.at(M=rs.frame_axes((BACK - 0.10, ye - 0.36, 0.0), (-1, 0, 0), (0, -1, 0), (0, 0, 1))):
            rs.picket_fence(g, 0.0, W, 0.07, h=1.10, post_xs=[0.06, W - 0.06])
        g.anchor("platform_edge_a", (FACE, -HALF, F))
        g.anchor("ramp_foot", ((FACE + BACK) / 2, ye, 0.0))
    return g


# ---------------------------------------------------------------- the island canopy

CAN_HALF = 2.25          # the valances hang 0.20 m inside the platform faces of a 4.90 m island
CAN_EDGE = F + 3.10      # top of the roof at the edge
CAN_FALL = 10.0


def _canopy_roof_z(x):
    return CAN_EDGE + (CAN_HALF - abs(x)) * math.tan(math.radians(CAN_FALL))


def build_canopy(seed=3, _period=8.0):
    """A free-standing umbrella canopy for an island platform: one row of columns on the centre line, curved cantilever
    brackets, a shallow zinc roof with batten rolls, a dagger valance along both edges. Chains along Y."""
    g = rs.Geo(seed)
    c, s = math.cos(math.radians(CAN_FALL)), math.sin(math.radians(CAN_FALL))
    S = CAN_HALF / c
    zr = _canopy_roof_z(0.0)
    cols = (-2.0, 2.0)
    for side, along, up in ((-1, (0, -1, 0), (c, 0, s)), (1, (0, 1, 0), (-c, 0, s))):
        p0 = (side * CAN_HALF, HALF if side < 0 else -HALF, CAN_EDGE)
        with g.at(M=rs.roof_frame(p0, along, up)):
            g.box(P, (0, 0, -0.085), (8.0, S, -0.004), tint=CREAM_LT, skip=("-x", "+x"))
            n = 14
            SG = S * 0.56                 # zinc below, a band of glazing above it up to the ridge
            for i in range(n):
                g.box("m_matte", (i * 8.0 / n, -0.02, 0.0), ((i + 1) * 8.0 / n, SG, 0.013), tint=g.jit(ZINC, 0.16, 0.03), skip=("-z", "-x", "+x"))
                a, b = i * 8.0 / n + 0.03, (i + 1) * 8.0 / n - 0.03
                g.poly("glass_window", [(a, SG + 0.03, 0.022), (b, SG + 0.03, 0.022), (b, S - 0.07, 0.022), (a, S - 0.07, 0.022)], (0, 0, 1))
            g.box(P, (0.0, SG, -0.02), (8.0, SG + 0.05, 0.05), ch=0.012, tint=CREAM_LT, skip=("-x", "+x"))            # the glazing's bottom rail
            g.box(P, (0.0, S - 0.09, -0.02), (8.0, S, 0.04), tint=CREAM_LT, skip=("-x", "+x"))
            g.poly("nosnow_paint", [(0.0, SG, 0.004), (8.0, SG, 0.004), (8.0, S, 0.004), (0.0, S, 0.004)], (0, 0, 1), (0.06, 0.06, 0.055))      # dark under the glass
            for i in range(1, n + 1):       # a roll (below) and a glazing bar (above) on every joint; the one on the module boundary belongs to this module's far end
                x = i * 8.0 / n if side > 0 else (i - 1) * 8.0 / n
                g.box("m_matte", (x - 0.024, -0.02, 0.008), (x + 0.024, SG + 0.01, 0.052), ch=0.012, tint=g.jit(ZINC, 0.05))
                g.box(P, (x - 0.02, SG + 0.04, -0.012), (x + 0.02, S - 0.02, 0.05), ch=0.01, tint=CREAM_LT)
            for yy in (0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5):
                g.box(P, (yy - 0.04, 0.05, -0.22), (yy + 0.04, S, -0.08), ch=0.008, tint=CREAM)
        xe = side * CAN_HALF
        g.box(P, (min(xe, xe - side * 0.055), -HALF, CAN_EDGE - 0.21), (max(xe, xe - side * 0.055), HALF, CAN_EDGE + 0.015), tint=CREAM_LT, skip=("-y", "+y"))
        rs.dagger_boards(g, -HALF, HALF, CAN_EDGE - 0.025, 0.50, min(xe + side * 0.032, xe - side * 0.012), max(xe + side * 0.032, xe - side * 0.012), axis="x")
        g.box(P, (min(xe + side * 0.03, xe + side * 0.042), -HALF, CAN_EDGE - 0.08), (max(xe + side * 0.03, xe + side * 0.042), HALF, CAN_EDGE - 0.035), tint=CREAM, skip=("-y", "+y"))
    g.box("m_matte", (-0.09, -HALF, zr - 0.02), (0.09, HALF, zr + 0.06), ch=0.03, tint=LEAD, skip=("-y", "+y"))        # the ridge roll
    zb1 = zr - 0.085 / c - 0.02
    zb0 = zb1 - 0.24
    g._iron = True
    g.box(P, (-0.08, -HALF, zb0), (0.08, HALF, zb1), ch=0.012, tint=GREEN, skip=("-y", "+y"))                         # the spine beam
    for cy in cols:
        rs.iron_column(g, 0.0, cy, F, zb0 - F, k=1.15)
        with g.at((0, cy, 0)):
            for sgn in (-1, 1):
                rs.scroll_bracket(g, zb0 - 0.24, 1.95, sgn, x0=0.06, rise=0.85, t=0.03, rings=False)
                g.box(P, (min(0, sgn * 2.0), -0.05, zb0 + 0.02), (max(0, sgn * 2.0), 0.05, zb0 + 0.14), ch=0.01, tint=GREEN,
                      warp=lambda v: np.stack([v[:, 0], v[:, 1], v[:, 2] - np.abs(v[:, 0]) * math.tan(math.radians(CAN_FALL)) * 0.92], 1))
        with g.at((0, cy, 0), rot_z=90):
            for sgn in (-1, 1):
                rs.scroll_bracket(g, zb0, 0.85, sgn, x0=0.06)
    g._iron = False
    g.anchor("soot_a", (-CAN_HALF + 0.1, 0.0, CAN_EDGE - 0.35))
    g.anchor("soot_b", (CAN_HALF - 0.1, 0.0, CAN_EDGE - 0.35))
    g.anchor("column_a", (0, cols[0], F))
    g.anchor("column_b", (0, cols[1], F))
    return g


def build_canopy_end(seed=4):
    """The gable-end valance that closes a run of platform_canopy_8m: stands in the plane y = 0 facing -Y."""
    g = rs.Geo(seed)
    t = math.tan(math.radians(CAN_FALL))
    zr = _canopy_roof_z(0.0)
    g.prism(P, [(-CAN_HALF, CAN_EDGE - 0.21), (CAN_HALF, CAN_EDGE - 0.21), (CAN_HALF, CAN_EDGE + 0.015), (0, zr + 0.015), (-CAN_HALF, CAN_EDGE + 0.015)], 0.0, 0.055, axis="y",
            tint=CREAM_LT)
    rs.dagger_boards(g, -CAN_HALF, CAN_HALF, lambda x: _canopy_roof_z(x) - 0.03, 0.50, -0.032, 0.012, axis="y")
    g.prism(P, [(-CAN_HALF - 0.03, CAN_EDGE - 0.085), (0, zr - 0.085), (CAN_HALF + 0.03, CAN_EDGE - 0.085), (CAN_HALF + 0.03, CAN_EDGE - 0.04), (0, zr - 0.04), (-CAN_HALF - 0.03, CAN_EDGE - 0.04)],
            -0.042, -0.03, axis="y", tint=CREAM)
    rs.finial_ball(g, 0.0, 0.01, zr + 0.01, r=0.07, mat=P, tint=GREEN)
    return g


# ---------------------------------------------------------------- the footbridge

DECK = 5.50          # walking surface: the girders' underside is 4.80 m above rail top
BW = 1.50            # width between the girders
XS = 7.10            # stair centre lines, on the back half of each side platform
YL0, YL1 = -3.32, -1.82      # the landings (as deep as the span is wide)
YF = 3.32            # the stairs' feet


def _girder(g, x0, x1, z, fall=0.0, origin=(0, 0, 0), xdir=(1, 0, 0), posts=None, top=1.32, chord=True):
    """One lattice side in a frame whose x runs along the girder (falling `fall` per metre for a stair side)."""
    ydir = np.cross((0, 0, 1), xdir)
    M = rs.frame_axes(origin, (xdir[0], xdir[1], -fall), ydir, (0, 0, 1))
    with g.at(M=M):
        if chord:
            g.box(P, (x0, -0.03, z - 0.24), (x1, 0.07, z + 0.02), ch=0.012, tint=GREEN)
        g.box(P, (x0, -0.02, z + top - 0.07), (x1, 0.06, z + top), ch=0.014, tint=GREEN)
        g.box(P, (x0, -0.005, z + 0.02), (x1, 0.045, z + 0.09), ch=0.008, tint=CREAM)
        rs.lattice(g, x0, x1, z + 0.09, z + top - 0.07, pitch=0.44, bar=0.055)
        for px in (posts or []):
            g.box(P, (px - 0.035, -0.012, z - 0.02), (px + 0.035, 0.052, z + top - 0.03), ch=0.008, tint=CREAM)


def build_footbridge(seed=5):
    g = rs.Geo(seed)
    g._iron = True          # all of it is riveted iron under paint; only the deck and treads are timber
    with g.at(M=np.diag([1.0, -1.0, 1.0, 1.0])):      # built with the stairs toward +Y, then mirrored: they come down toward -Y, the front
        yb = (YL0 + YL1) / 2
        rise = DECK - F
        run = YF - YL1
        nst = 23
        going = run / nst
        riser = rise / (nst + 1)
        fall = rise / (run + going)
        T = "m_matte"
        # the span
        xa = XS - BW / 2
        with g.group("span"):
            n = round(2 * xa / 0.21)
            for i in range(n):
                a, b = -xa + i * 2 * xa / n + 0.004, -xa + (i + 1) * 2 * xa / n - 0.004
                g.box(T, (a, yb - BW / 2 - 0.02, DECK - 0.05), (b, yb + BW / 2 + 0.02, DECK), tint=g.jit(TIMBER_LT, 0.10, 0.03))
            g.box("nosnow_paint", (-xa, yb - BW / 2, DECK - 0.20), (xa, yb + BW / 2, DECK - 0.05), tint=GREEN, skip=("+z",))
            ps = [-xa + 0.04 + i * (2 * xa - 0.08) / 6 for i in range(7)]
            _girder(g, -xa, xa, DECK, origin=(0, yb - BW / 2 - 0.05, 0), posts=ps)
            _girder(g, -xa, xa, DECK, origin=(0, yb + BW / 2 + 0.05, 0), xdir=(-1, 0, 0), posts=ps)
            g.anchor("soot_a", (-4.0, yb, DECK - 0.35))
            g.anchor("soot_b", (4.0, yb, DECK - 0.35))
        for sx in (-1, 1):
            with g.group("stair_w" if sx < 0 else "stair_e"):
                x0, x1 = sx * XS - BW / 2, sx * XS + BW / 2
                xo = x0 if sx < 0 else x1                    # the outer side, at the back of the platform
                xi = x1 if sx < 0 else x0                    # the inner side, where the span arrives
                # landing
                n = round((YL1 - YL0) / 0.21)
                for i in range(n):
                    a, b = YL0 + i * (YL1 - YL0) / n + 0.004, YL0 + (i + 1) * (YL1 - YL0) / n - 0.004
                    g.box(T, (x0 - 0.02, a, DECK - 0.05), (x1 + 0.02, b, DECK), tint=g.jit(TIMBER_LT, 0.10, 0.03))
                g.box("nosnow_paint", (x0, YL0, DECK - 0.20), (x1, YL1, DECK - 0.05), tint=GREEN, skip=("+z",))
                _girder(g, 0.0, YL1 - YL0, DECK, origin=(xo + (0.05 if sx > 0 else -0.05), YL0 if sx < 0 else YL1, 0), xdir=(0, 1, 0) if sx < 0 else (0, -1, 0),
                        posts=[0.04, YL1 - YL0 - 0.04])
                _girder(g, 0.0, BW + 0.1, DECK, origin=(x1 + 0.05, YL0 - 0.05, 0), xdir=(-1, 0, 0), posts=[0.04, BW + 0.06])
                # the flight
                for i in range(nst):
                    y = YL1 + i * going
                    z = DECK - (i + 1) * riser
                    g.box(T, (x0 + 0.02, y - 0.02, z - 0.045), (x1 - 0.02, y + going + 0.015, z), ch=0.008, tint=g.jit(TIMBER_LT, 0.10, 0.03))
                    g.box("nosnow_paint", (x0 + 0.03, y + going - 0.012, z - riser + 0.0), (x1 - 0.03, y + going + 0.008, z - 0.04), tint=GREEN)
                for xs_ in (x0 - 0.02, x1 + 0.05):
                    # stringer and balustrade, sheared along the flight
                    with g.at(M=rs.frame_axes((xs_, YL1, 0), (0, 1, -fall), (-1, 0, 0), (0, 0, 1))):
                        L = run + going
                        g.box(P, (0.0, -0.03, DECK - riser - 0.34), (L, 0.07, DECK - riser + 0.04), ch=0.012, tint=GREEN)
                        g.box(P, (0.0, -0.02, DECK + 1.25 - riser), (L, 0.06, DECK + 1.32 - riser), ch=0.014, tint=GREEN)
                        rs.lattice(g, 0.0, L, DECK - riser + 0.06, DECK + 1.25 - riser, pitch=0.44, bar=0.055)
                        for px in (0.04, L / 3, 2 * L / 3, L - 0.04):
                            g.box(P, (px - 0.035, -0.012, DECK - riser - 0.02), (px + 0.035, 0.052, DECK + 1.29 - riser), ch=0.008, tint=CREAM)
                # newels at the foot
                for xn in (x0 - 0.03, x1 + 0.03):
                    g.box(P, (xn - 0.06, YF - 0.02, F - 0.03), (xn + 0.06, YF + 0.10, F + 1.42), ch=0.012, tint=GREEN)
                    g.convex(P, [(xn - 0.075, YF - 0.035, F + 1.42), (xn + 0.075, YF - 0.035, F + 1.42), (xn + 0.075, YF + 0.115, F + 1.42), (xn - 0.075, YF + 0.115, F + 1.42), (xn, YF + 0.04, F + 1.55)],
                             [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (0, 1, 2, 3)], GREEN)
                # columns: four under the landing with cross bracing, a pair under the middle of the flight
                hc = DECK - 0.20 - F
                for cx in (x0 + 0.10, x1 - 0.10):
                    for cy in (YL0 + 0.12, YL1 - 0.12):
                        rs.iron_column(g, cx, cy, F, hc, seg=10, k=0.95)
                    ym = YL1 + run * 0.52
                    hm = (DECK - riser - 0.34 - fall * (ym - YL1)) - F
                    rs.iron_column(g, cx, ym, F, hm, seg=10, k=0.9)
                sec = [(-0.018, -0.018), (0.018, -0.018), (0.018, 0.018), (-0.018, 0.018)]
                for cy in (YL0 + 0.12, YL1 - 0.12):
                    g.sweep(P, sec, [(x0 + 0.10, cy, F + 0.7), (x1 - 0.10, cy, F + hc - 0.6)], tint=GREEN_LT, smooth=False)
                    g.sweep(P, sec, [(x1 - 0.10, cy, F + 0.7), (x0 + 0.10, cy, F + hc - 0.6)], tint=GREEN_LT, smooth=False)
                g.box(P, (x0 + 0.02, YL0 + 0.04, DECK - 0.34), (x1 - 0.02, YL0 + 0.20, DECK - 0.20), ch=0.01, tint=GREEN)
                g.box(P, (x0 + 0.02, YL1 - 0.20, DECK - 0.34), (x1 - 0.02, YL1 - 0.04, DECK - 0.20), ch=0.01, tint=GREEN)
                g.anchor("stair_foot_w" if sx < 0 else "stair_foot_e", (sx * XS, YF, F))
    return g


def PLATFORM_SHADE():
    """The strip along the edge that every boot and barrow wheel has crossed, worn pale; the fence paint going."""
    return rs.weather(seed=5, along="y", worn=[(FACE - 0.05, -9.0, FACE + 1.05, 9.0, -0.3, F + 0.3, 0.75)], peel=0.75)


def CANOPY_SHADE():
    return rs.weather(seed=7, along="y", peel=0.6, rust_feet=[F])


def BRIDGE_SHADE():
    """Paint failing on the lattice and rust at the feet of the columns (the soot above the tracks comes from its anchors)."""
    return rs.weather(seed=6, peel=0.5, rust_feet=[F])


# ---------------------------------------------------------------- the run

def _one(g, asset_id, notes, footprint=None, extra=None, ground=False, cam=("far", "near"), export=True, shade=None, gz=0.0, **kw):
    rs.quick_report(g, asset_id, ignore=("ground_contact", "attachments", "not_too_perfect"))
    ob = rs.finish(g, asset_id, shade=shade or PLATFORM_SHADE())
    print(asset_id, "tris", shapes.tri_count(ob))
    if export:
        rs.export_asset(ob, asset_id, anchors=g.anchors, footprint=footprint, notes=notes, ground=ground, extra=dict(DIMS=DIMS, **(extra or {})), wmask_ground_z=gz)
    if cam:
        rs.shots(ob, asset_id, cam, **kw)
    return ob


def main():
    only = rs.ARGS.get("only", "side,ramp,canopy,bridge").split(",")
    ex = "noexport" not in rs.ARGS
    kit = ("Platform kit module, 8 m along Y, chains seamlessly. Origin on the track centre line on the terrain (not the footprint centre: exported with ground=False); "
           "the platform is on the +X side, x = 1.55 .. 4.00, top at z = 1.40. Rotate 180 degrees about Z for a platform on the other side of the track. The ends are closed with "
           "brick so a module can stand alone. Vertex colour RGB is tint and must multiply base colour.")
    if "side" in only:
        lib.reset()
        _one(build_platform(1, fence=True), "platform_side_8m", kit + " The back edge has a white paling fence with posts at y = -3, -1, 1, 3, so chained modules keep an even 2 m rhythm.",
             export=ex, az=235.0)
        lib.reset()
        _one(build_platform(1, fence=False), "platform_side_plain_8m", kit + " No fence: use it in front of station_building_a (whose apron meets its back edge) and back to back "
             "for an island platform.", export=ex, cam=())
    if "ramp" in only:
        lib.reset()
        _one(build_ramp(2), "platform_ramp_8m", kit + " The sloping end: level with the platform at y = -4 and down to the ground at y = +3.6. Place it after the last platform "
             "module in +Y. For the -Y end use platform_ramp_8m_m (its mirror image).", export=ex, az=235.0)
        lib.reset()
        _one(build_ramp(2, mirror=True), "platform_ramp_8m_m", kit + " The mirror image of platform_ramp_8m: level with the platform at y = +4, down to the ground at y = -3.6.", export=ex, cam=())
        for mir, nm in ((False, "platform_ramp_plain_8m"), (True, "platform_ramp_plain_8m_m")):
            lib.reset()
            _one(build_ramp(2, mirror=mir, fence=False), nm, kit + " The sloping end without a fence, for the ends of an island platform (two back to back). "
                 + ("Mirror image: level at y = +4, down to the ground at y = -3.6." if mir else "Level with the platform at y = -4, down to the ground at y = +3.6."), export=ex, cam=())
    if "canopy" in only:
        can = ("Free-standing island canopy, 8 m along Y, chains seamlessly. Origin on the island's centre line on the TERRAIN (ground=False): the columns stand on the platform "
               "top at z = 1.40, at y = -2 and +2. 4.5 m wide, so its valances hang 0.20 m inside the faces of a 4.90 m island made of two platform_side_plain_8m back to back. "
               "Close each end of a run with platform_canopy_end.")
        lib.reset()
        _one(build_canopy(3), "platform_canopy_8m", can, export=ex, shade=CANOPY_SHADE(), gz=F)
        lib.reset()
        _one(build_canopy_end(4), "platform_canopy_end", "The gable-end valance of platform_canopy_8m. Same origin convention (island centre line, terrain); it stands in the plane "
             "y = 0 facing -Y: place it at the canopy run's -Y end (y = -4 of the last module), or rotated 180 degrees at the +Y end.", export=ex, cam=(), shade=CANOPY_SHADE(), gz=None)
    if "bridge" in only:
        lib.reset()
        note = ("Lattice footbridge over two tracks 8 m apart. Origin at the midpoint between the two tracks on the terrain; the tracks run along Y at x = -4 and x = +4. The stairs "
                "stand on the back half of two side platforms (platform tops at z = 1.40, faces at x = -5.55 and +5.55) and descend toward -Y (the front); their feet are at y = -3.32. Walking "
                "surface at z = 5.50; the girders' underside is 5.26 above the terrain = 4.81 m above rail top. 15.9 x 6.9 m: it needs a 3 x 1 tile strip across the tracks by the "
                "margin rule although it spans two track tiles. Columns stand on the platforms, so nothing reaches the terrain: ground=False.")
        _one(build_footbridge(5), "footbridge_a", note, footprint=[3, 1], export=ex, cam=("far", "near"), ground_z=0.0, shade=BRIDGE_SHADE(), gz=F,
             extra=dict(track_openings=[dict(min=[-5.55, -100.0, -1.0], max=[5.55, 100.0, 5.26])]))       # between the platform faces, under the girders


if __name__ == "__main__":
    main()
