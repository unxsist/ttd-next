"""station_building_a: the country station of Hollowbrook, about 1905. The hero of the railway architecture.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/station.py [-- --fast] [--noexport]

PLAN
  A single-storey booking-office range under a slate roof with a taller cross-gabled station master's house at its east
  end, in warm red-brown brick with pale limestone quoins, sills, lintels and coped gables. A lean-to canopy on four
  bottle-green cast-iron columns with a cream dagger-board valance runs along the platform side of the range.
  2 x 1 tiles; everything fits 15.0 x 7.0 m. Front (-Y) is the platform side.

  Split level, because a platform top is 1.40 m above the terrain: the platform-side floor and the building's own paved
  apron are at z = 1.40 and the apron's edge is at y = -3.98, so it meets the back of a platform module standing in the
  track tile (whose back edge is the tile edge, y = -4.0, with the track centre at y = -8.0). The road side (+Y) goes
  down to the terrain at z = 0 and has the public entrance at road level.

  The asset must pass:
   1. From the far camera, do the slate roof, the cross gable and the two tall chimneys identify it as a station?
   2. Does the cream valance on green columns read at gameplay zoom?
   3. Is the platform door right against a 1.7 m person (2.2 m leaf)?
   4. Does every roof, sill, coping and ledge exist as geometry for snow?
   5. Does it sit in the key art's palette: warm brick, pale stone, blue-grey slate, cream and bottle green?
   6. No text, no numerals, no readable clock face.
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import report, rig, shapes  # noqa: E402
from ttd import wb  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct.rs import (BLACK, BRASS, CLAY, CREAM, CREAM_LT, ENAMEL_BLUE, ENAMEL_GREEN, ENAMEL_RED, GREEN, GREEN_LT, LEAD, OFFWHITE, PAVING,  # noqa: E402
                           STONE, ZINC, Opening)

F = 1.40                                   # platform level above the terrain
RX0, RX1, RY0, RY1 = -7.10, 2.50, -1.70, 2.55    # the range (booking office, waiting room)
ZE, PITCH = 5.20, 40.0
HX0, HX1, HY0, HY1 = 2.50, 7.10, -2.00, 2.55     # the station master's house, a storey and a half
HZE, HPITCH = 6.30, 45.0
APRON_Y = -3.95                            # the brick face of the apron; its coping reaches -3.98
CONCEPT = os.path.join(lib.ROOT, "art", "2d", "railstruct", "station_building_a_turnaround", "station_building_a_turnaround.png")


def canopy(g, x0=-7.40, x1=2.46, y_wall=RY0, y_edge=-3.90, z_wall=4.70, fall_deg=6.0, cols=(-6.9, -3.87, -0.84, 2.14), col_y=-3.45):
    """The platform canopy: a lean-to zinc roof with batten rolls on rafters, a beam on cast-iron columns with scroll
    brackets, and a dagger-board valance on the front and the open end."""
    t = math.tan(math.radians(fall_deg))
    c, s = math.cos(math.radians(fall_deg)), math.sin(math.radians(fall_deg))
    depth = y_wall - y_edge
    z_edge = z_wall - depth * t
    L, S = x1 - x0, depth / c
    P = "m_paint"
    M = rs.roof_frame((x0, y_edge, z_edge), (1, 0, 0), (0, c, s))
    with g.at(M=M):
        g.box(P, (0, 0, -0.085), (L, S, -0.004), ch=0.008, tint=CREAM_LT)                  # boarded deck
        n = round(L / 0.56)
        for i in range(n):
            g.box("m_matte", (i * L / n - (0.015 if i == 0 else 0.0), -0.02, 0.0), ((i + 1) * L / n + (0.004 if i == n - 1 else 0.0), S, 0.013), tint=g.jit(ZINC, 0.16, 0.03),
                  skip=("-z",) + (("-x",) if i else ()) + (("+x",) if i < n - 1 else ()))                                                                 # zinc sheets
        for i in range(n + 1):
            x = min(max(i * L / n, 0.03), L - 0.03)
            g.box("m_matte", (x - 0.024, -0.02, 0.008), (x + 0.024, S, 0.052), ch=0.012, tint=g.jit(ZINC, 0.05))   # batten rolls
        for x in sorted(set([0.10, L - 0.07] + [cx - x0 for cx in cols] + [(cols[i] + cols[i + 1]) / 2 - x0 for i in range(len(cols) - 1)])):
            g.box(P, (x - 0.04, 0.06, -0.23), (x + 0.04, S - 0.02, -0.08), ch=0.008, tint=CREAM)                    # rafters
    g.box("m_matte", (x0, y_wall - 0.035, z_wall - 0.03), (x1, y_wall + 0.01, z_wall + 0.17), ch=0.008, tint=LEAD)   # flashing
    g.box(P, (x0, y_wall - 0.09, z_wall - 0.30), (x1, y_wall + 0.015, z_wall - 0.12), ch=0.01, tint=CREAM)          # wall plate
    # the beam on the columns
    zr = z_edge + (col_y - y_edge) * t           # roof plane above the columns
    z_b1 = zr - 0.085 / c - 0.13
    z_b0 = z_b1 - 0.20
    g.box(P, (x0 + 0.03, col_y - 0.07, z_b0), (x1 - 0.01, col_y + 0.07, z_b1), ch=0.012, tint=GREEN)
    # fascia and valance, front and the open west end
    zf = z_edge - 0.004
    g.box(P, (x0 - 0.01, y_edge - 0.005, zf - 0.20), (x1, y_edge + 0.05, zf + 0.02), ch=0.01, tint=CREAM_LT)

    def dagger(u0, u1, top, drop):
        w = u1 - u0
        return [(u0 + 0.005, top), (u1 - 0.005, top), (u1 - 0.005, top - drop + w * 0.55), ((u0 + u1) / 2, top - drop), (u0 + 0.005, top - drop + w * 0.55)]

    nb = round(L / 0.135)
    for i in range(nb):
        u0, u1 = x0 + i * L / nb, x0 + (i + 1) * L / nb
        drop = 0.50 * (1 + g.rng.uniform(-0.012, 0.012))
        g.prism(P, dagger(u0, u1, zf - 0.02, drop), y_edge - 0.024, y_edge + 0.012, axis="y", tint=g.jit(CREAM_LT, 0.10, 0.03))
    g.box(P, (x0 - 0.012, y_edge - 0.036, zf - 0.075), (x1, y_edge - 0.022, zf - 0.03), ch=0.004, tint=CREAM)    # cover bead
    ne = round(depth / 0.135)
    g.prism(P, [(y_edge, zf - 0.20), (y_wall, zf - 0.20 + depth * t), (y_wall, zf + 0.004 + depth * t), (y_edge, zf + 0.004)], x0 - 0.01, x0 + 0.045, axis="x", tint=CREAM_LT)
    for i in range(ne):
        u0, u1 = y_edge + i * depth / ne, y_edge + (i + 1) * depth / ne
        top = zf - 0.02 + ((u0 + u1) / 2 - y_edge) * t
        g.prism(P, dagger(u0, u1, top, 0.50), x0 - 0.030, x0 + 0.008, axis="x", tint=g.jit(CREAM_LT, 0.10, 0.03))
    # columns and brackets
    H = z_b0 - F
    col = [(0, 0.0), (0.15, 0.0), (0.15, 0.06), (0.125, 0.085), (0.125, 0.30), (0.105, 0.33), (0.088, 0.37), (0.076, 0.42), (0.070, 0.50), (0.058, H - 0.52), (0.058, H - 0.47),
           (0.078, H - 0.455), (0.078, H - 0.42), (0.058, H - 0.405), (0.056, H - 0.24), (0.075, H - 0.16), (0.115, H - 0.07), (0.13, H - 0.05), (0.13, H), (0, H)]
    sec = [(-0.016, -0.02), (0.016, -0.02), (0.016, 0.02), (-0.016, 0.02)]        # a cast bracket: 32 mm web
    g._iron = True
    for cx in cols:
        g.lathe(P, col, 12, center=(cx, col_y, F + 0.012), tint=GREEN)
        g.box("m_stone", (cx - 0.21, col_y - 0.21, F - 0.03), (cx + 0.21, col_y + 0.21, F + 0.035), ch=0.02, tint=g.jit(STONE, 0.04))
        for sgn in (-1, 1):
            R = 0.98
            if not (x0 + 0.1 < cx + sgn * R < x1 - 0.05):
                R = max(0.3, min(R, (cx - x0 - 0.12) if sgn < 0 else (x1 - cx - 0.1)))
            path = [(cx + sgn * (0.05 + (R - 0.05) * (1 - math.cos(a))), col_y, z_b0 - R + R * math.sin(a)) for a in np.linspace(0, math.pi / 2, 9)]
            g.sweep(P, sec, path, tint=GREEN, up=(0, 1, 0))
            for (rr, k) in ((0.30 * R, 0.36), (0.16 * R, 0.66)):
                ccx, ccz = cx + sgn * (0.06 + rr + (R * 0.02)), z_b0 - 0.015 - rr
                if k > 0.5:
                    ccx, ccz = cx + sgn * (0.06 + 2 * 0.30 * R + rr * 0.9), z_b0 - 0.015 - rr
                ring = [(ccx + rr * math.cos(a), col_y, ccz + rr * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)]
                dd, ss = (0.014, 0.013) if k < 0.5 else (0.011, 0.010)       # the two rings on planes of their own
                g.sweep(P, [(-ss, -dd), (ss, -dd), (ss, dd), (-ss, dd)], ring, closed=True, tint=GREEN_LT, up=(0, 1, 0))
    g._iron = False
    g.anchor("soot_canopy_a", (x0 + 0.3 * (x1 - x0), y_edge + 0.1, z_edge - 0.25))
    g.anchor("soot_canopy_b", (x0 + 0.75 * (x1 - x0), y_edge + 0.1, z_edge - 0.25))
    return z_edge


def bench(g, x, y_back, z, length=1.9, tint=GREEN):
    """A platform bench against a wall (its back at y_back, facing -Y): cast-iron ends, timber slats."""
    P = "m_paint"
    end = [(-0.60, 0.0), (-0.53, 0.0), (-0.50, 0.38), (-0.16, 0.38), (-0.13, 0.0), (-0.06, 0.0), (-0.07, 0.43), (-0.02, 0.86), (-0.07, 0.87), (-0.15, 0.47), (-0.60, 0.47)]
    g._iron = True
    for ex in (x - length / 2 + 0.09, x, x + length / 2 - 0.09):
        g.prism(P, [(y_back + a, z + b) for a, b in end], ex - 0.022, ex + 0.022, axis="x", tint=BLACK)
    g._iron = False
    for i in range(5):
        yy = y_back - 0.58 + i * 0.092
        g.box(P, (x - length / 2, yy, z + 0.466), (x + length / 2, yy + 0.075, z + 0.50), ch=0.008, tint=g.jit(tint, 0.06))
    for i in range(3):
        zz = z + 0.57 + i * 0.105
        yy = y_back - 0.135 + i * 0.022
        g.box(P, (x - length / 2, yy, zz), (x + length / 2, yy + 0.03, zz + 0.082), ch=0.008, tint=g.jit(tint, 0.06))


def clock(g, x, y_wall, z):
    """A double-faced drum clock on a wrought-iron bracket standing out from the wall toward -Y. Blank cream dials: the
    game has no clock time to show, and nothing on an asset may be readable."""
    P = "m_paint"
    g._iron = True
    arm = 0.98
    yc, zc, r = y_wall - arm, z - 0.50, 0.33
    sec = [(-0.016, -0.022), (0.016, -0.022), (0.016, 0.022), (-0.016, 0.022)]
    g.box(P, (x - 0.07, y_wall - 0.02, z - 0.62), (x + 0.07, y_wall + 0.01, z + 0.62), ch=0.008, tint=BLACK)
    g.sweep(P, sec, [(x, y_wall, z), (x, yc - 0.12, z)], tint=BLACK, up=(1, 0, 0))
    g.sweep(P, sec, [(x, y_wall - 0.60 * math.sin(a), z + 0.56 * math.cos(a)) for a in np.linspace(0.02, math.pi / 2, 9)],
            tint=BLACK, up=(1, 0, 0))
    g.sweep(P, sec, [(x, y_wall - 0.02 - 0.42 * (1 - math.cos(a)), z - 0.55 + 0.52 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 8)], tint=BLACK, up=(1, 0, 0))
    ring = [(x, yc + 0.05 + 0.09 * math.cos(a), z + 0.13 + 0.09 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 12, endpoint=False)]
    g.sweep(P, [(-0.011, -0.016), (0.011, -0.016), (0.011, 0.016), (-0.011, 0.016)], ring, closed=True, tint=BLACK, up=(1, 0, 0))
    g.box(P, (x - 0.02, yc - 0.03, zc + r - 0.02), (x + 0.02, yc + 0.03, z + 0.02), ch=0.006, tint=BLACK)       # hanger
    t = 0.10
    g.lathe(P, [(r - 0.055, -t), (r - 0.055, -t - 0.02), (r, -t - 0.032), (r + 0.025, -t), (r + 0.025, t), (r, t + 0.032), (r - 0.055, t + 0.02), (r - 0.055, t)], 20,
            center=(x, yc, zc), axis="x", tint=BLACK)
    g.lathe("m_enamel", [(0, -t), (r - 0.055, -t)], 20, center=(x, yc, zc), axis="x", tint=CREAM_LT, smooth=False)
    g.lathe("m_enamel", [(r - 0.055, t), (0, t)], 20, center=(x, yc, zc), axis="x", tint=CREAM_LT, smooth=False)
    for sgn in (-1, 1):
        prof = [(0, 0), (0.03, 0.0), (0.022, 0.018), (0, 0.022)]
        prof = prof if sgn > 0 else [(rr, -zz) for rr, zz in reversed(prof)]
        g.lathe("m_metal", prof, 8, center=(x + sgn * (t - 0.004), yc, zc), axis="x", tint=BRASS)
    g.anchor("clock", (x, yc, zc))
    g._iron = False


def build_station(seed=1):
    g = rs.Geo(seed)
    B, S_, P = "m_brick", "m_stone", "m_paint"
    tan_r, tan_h = math.tan(math.radians(PITCH)), math.tan(math.radians(HPITCH))
    rw, hw = RY1 - RY0, HX1 - HX0
    r_rise, h_rise = rw / 2 * tan_r, hw / 2 * tan_h
    WZ = F + 0.90                                            # window sills on the platform floor

    # ------------------------------------------------ the apron: the building's own strip of platform
    with g.group("apron"):
        g.box(B, (-7.48, APRON_Y, -0.12), (7.48, RY0 + 0.10, F - 0.10), skip=("+z",))
        rs.coping_row(g, -7.48, 7.48, APRON_Y - 0.03, APRON_Y + 0.37, F - 0.10, F, block=0.74)
        for sx in (-1, 1):
            xa, xb = sorted((sx * 7.48, sx * 7.10))
            n = 3
            for i in range(n):
                ya = APRON_Y + 0.375 + i * (RY0 - APRON_Y - 0.375) / n
                g.box(S_, (xa, ya + 0.004, F - 0.10), (xb, ya + (RY0 - APRON_Y - 0.375) / n - 0.004, F), ch=0.02, tint=STONE, jit=0.06)
        rs.paving(g, -7.10, APRON_Y + 0.37, 7.10, RY0 + 0.02, F, rows=4)
        with g.at((-7.40, RY0 - 0.04, 0), n=(-1, 0, 0)):
            rs.picket_fence(g, 0.0, 1.80, F, h=1.10)
        with g.at((7.40, RY0 - 0.04 - 1.80 - 0.30, 0), n=(1, 0, 0)):
            rs.picket_fence(g, 0.0, 1.80, F, h=1.10)

    # ------------------------------------------------ walls, with their joinery
    with g.group("walls"):
        # range, platform side
        with g.at((RX0, RY0, 0), n=(0, -1, 0)):
            ops = [rs.window(g, 1.50, WZ, jambs=True), rs.door(g, 4.60, F, w=1.50, h=2.25, fan=0.45, double=True, step=False), rs.window(g, 7.50, WZ, jambs=True)]
            rs.wall(g, B, RX1 - RX0, F - 0.06, ZE, ops)
            for (ca, cb) in (((7.30, WZ + 0.30), (7.41, WZ + 0.52)), ((7.41, WZ + 0.52), (7.36, WZ + 0.70)), ((7.36, WZ + 0.70), (7.47, WZ + 0.93))):
                g.convex("m_lead", [(ca[0] - 0.003, 0.155, ca[1]), (ca[0] + 0.003, 0.155, ca[1]), (cb[0] + 0.003, 0.155, cb[1]), (cb[0] - 0.003, 0.155, cb[1])], [(0, 1, 2, 3)], (0.55, 0.57, 0.6))
            rs.enamel_sign(g, 3.05, F + 1.45, 1.05, 0.62, ENAMEL_RED, item=5)
            rs.enamel_sign(g, 6.15, F + 1.45, 0.95, 0.62, ENAMEL_GREEN, item=0)
            rs.wall_lamp(g, 5.62, F + 2.72, arm=0.50, name="light_a")
            g.anchor("door", (4.60, -0.5, F))
        # range, road side: the public entrance at road level, under an arch
        with g.at((RX1, RY1, 0), n=(0, 1, 0)):
            ent = rs.door(g, 4.60, 0.03, w=1.64, h=2.30, double=True, rise=0.82, panels=3)
            ops = [rs.window(g, 1.60, WZ, jambs=True), ent, rs.window(g, 7.60, WZ, jambs=True)]
            rs.wall(g, B, RX1 - RX0, -0.12, ZE, ops)
            for a, b in ((0.0, ent.x0 - 0.36), (ent.x1 + 0.36, RX1 - RX0)):
                rs.coping_row(g, a, b, -0.035, 0.02, F - 0.09, F + 0.07, block=0.9)
                rs.coping_row(g, a, b, -0.06, 0.02, -0.12, 0.36, block=1.15, ch=0.03)
            rs.weeds(g, 0.3, ent.x0 - 0.7, n=13)
            rs.weeds(g, ent.x1 + 0.8, RX1 - RX0 - 0.3, n=13)
            g.anchor("door_road", (4.60, -0.5, 0.0))
            rs.wall_lamp(g, 4.60, 4.05, arm=0.26, name="light_b")
        # range, west end with its coped gable
        with g.at((RX0, RY1, 0), n=(-1, 0, 0)):
            ops = [rs.window(g, rw / 2, WZ, jambs=True)]
            rs.wall(g, B, rw, -0.12, ZE, ops)
            rs.coping_row(g, 0.0, rw, -0.035, 0.02, F - 0.09, F + 0.07, block=0.9)
            rs.coping_row(g, 0.0, rw, -0.06, 0.02, -0.12, 0.36, block=1.15, ch=0.03)
            rs.weeds(g, 0.2, rw - 0.5, n=12, reach=0.22)
            rs.coped_gable(g, rw, ZE, r_rise)
            g.lathe(S_, [(0, -0.05), (0.26, -0.05), (0.30, -0.02), (0.30, 0.0)], 16, center=(rw / 2, 0.0, ZE + 0.62), axis="y", tint=g.jit(STONE, 0.04))
            g.lathe("nosnow_dark", [(0, -0.052), (0.15, -0.052)], 12, center=(rw / 2, 0.0, ZE + 0.62), axis="y", tint=rs.SOOT, smooth=False)
        # house, platform gable
        with g.at((HX0, HY0, 0), n=(0, -1, 0)):
            ops = [rs.window(g, hw / 2, WZ, w=1.25, h=1.80, bars=(2, 2), jambs=True), rs.window(g, hw / 2, F + 3.48, w=0.95, h=1.10, jambs=True)]
            rs.wall(g, B, hw, F - 0.06, HZE, ops)
            rs.coped_gable(g, hw, HZE, h_rise)
            rs.enamel_sign(g, 0.80, F + 1.40, 0.56, 0.62, ENAMEL_BLUE, item=12)
            rs.wall_lamp(g, 0.80, F + 2.95, arm=0.55, name="light_c")
        # house, east side
        with g.at((HX1, HY0, 0), n=(1, 0, 0)):
            hd = HY1 - HY0
            ops = [rs.window(g, 1.30, WZ, w=0.95, jambs=True), rs.window(g, 3.30, WZ, w=0.95, jambs=True)]
            rs.wall(g, B, hd, -0.12, HZE, ops)
            rs.coping_row(g, 0.0, hd, -0.035, 0.02, F - 0.09, F + 0.07, block=0.9)
            rs.coping_row(g, 0.0, hd, -0.06, 0.02, -0.12, 0.36, block=1.15, ch=0.03)
            rs.weeds(g, 0.4, hd - 0.2, n=10, reach=0.2)
        # house, road gable: the station master's own door
        with g.at((HX1, HY1, 0), n=(0, 1, 0)):
            hdoor = rs.door(g, 1.15, 0.03, w=0.98, h=2.10, fan=0.36)
            ops = [hdoor, rs.window(g, 3.25, WZ, h=1.80, jambs=True), rs.window(g, hw / 2 + 0.2, F + 3.48, w=0.95, h=1.10, jambs=True)]
            rs.wall(g, B, hw, -0.12, HZE, ops)
            rs.coping_row(g, hdoor.x1 + 0.22, hw, -0.035, 0.02, F - 0.09, F + 0.07, block=0.9)
            rs.coping_row(g, hdoor.x1 + 0.22, hw, -0.06, 0.02, -0.12, 0.36, block=1.15, ch=0.03)
            rs.coping_row(g, 0.0, hdoor.x0 - 0.22, -0.06, 0.02, -0.12, 0.36, block=1.15, ch=0.03)
            rs.weeds(g, hdoor.x1 + 0.6, hw - 0.2, n=11)
            rs.coped_gable(g, hw, HZE, h_rise)
        # house, west side: only what shows above and in front of the range
        with g.at((HX0, HY1, 0), n=(-1, 0, 0)):
            rs.wall(g, B, HY1 - HY0, F - 0.06, HZE, [])

    with g.group("stone"):
        zq = ZE - 0.27
        with g.at((RX0, RY0, 0)):
            rs.quoins(g, F + 0.02, zq, sx=1, sy=1)
        with g.at((RX0, RY1, 0)):
            rs.quoins(g, -0.10, zq, sx=1, sy=-1, start=1)
        hq = HZE - 0.27
        with g.at((HX1, HY0, 0)):
            rs.quoins(g, -0.10, hq, sx=-1, sy=1)
        with g.at((HX1, HY1, 0)):
            rs.quoins(g, -0.10, hq, sx=-1, sy=-1, start=1)
        with g.at((HX0, HY0, 0)):
            rs.quoins(g, F + 0.02, hq, sx=1, sy=1, start=1)
        with g.at((HX0, HY1, 0)):
            rs.quoins(g, ZE + 0.20, hq, sx=1, sy=-1)
        # eaves corbel courses in brick: the shadow line under every eave
        for (org, n, w) in (((RX0, RY0, 0), (0, -1, 0), RX1 - RX0), ((RX1, RY1, 0), (0, 1, 0), RX1 - RX0)):
            with g.at(org, n=n):
                g.box(B, (0.30, -0.04, ZE - 0.45), (w, 0.02, ZE - 0.33), ch=0.012)
                g.box(B, (0.30, -0.085, ZE - 0.336), (w, 0.02, ZE - 0.215), ch=0.012)
        for (org, n, w) in (((HX1, HY0, 0), (1, 0, 0), HY1 - HY0), ((HX0, HY1, 0), (-1, 0, 0), HY1 - HY0)):
            with g.at(org, n=n):
                g.box(B, (0.30, -0.04, HZE - 0.48), (w - 0.30, 0.02, HZE - 0.36), ch=0.012)
                g.box(B, (0.30, -0.085, HZE - 0.366), (w - 0.30, 0.02, HZE - 0.245), ch=0.012)

    # ------------------------------------------------ roofs
    with g.group("roof"):
        ov = 0.30
        yr, zr = (RY0 + RY1) / 2, ZE + r_rise
        cr, sr = math.cos(math.radians(PITCH)), math.sin(math.radians(PITCH))
        slope = (rw / 2 + ov) / cr
        xa, xb = RX0 + 0.305, HX0 + 0.012
        ze_edge = ZE - ov * tan_r
        x_meet = HX0 + (zr - HZE)                          # where the range's ridge reaches the house's slope
        s0 = (HZE - 0.45 - ze_edge) / sr                   # the range's roof runs on into the house's west slope: only its top part shows there
        with g.at(M=rs.roof_frame((xa, RY0 - ov, ze_edge), (1, 0, 0), (0, cr, sr))):
            rs.slate_slope(g, xb - xa, slope)
        with g.at(M=rs.roof_frame((HX0, RY0 - ov + s0 * cr, ze_edge + s0 * sr), (1, 0, 0), (0, cr, sr))):
            rs.slate_slope(g, x_meet + 0.12 - HX0, slope - s0)
        with g.at(M=rs.roof_frame((xb, RY1 + ov, ze_edge), (-1, 0, 0), (0, -cr, sr))):
            rs.slate_slope(g, xb - xa, slope, moss=0.55)          # the road side faces north
        with g.at(M=rs.roof_frame((x_meet + 0.12, RY1 + ov - s0 * cr, ze_edge + s0 * sr), (-1, 0, 0), (0, -cr, sr))):
            rs.slate_slope(g, x_meet + 0.12 - HX0, slope - s0)
        rs.ridge_tiles(g, (xa, yr, zr + 0.035), (x_meet + 0.05, yr, zr + 0.035), PITCH)
        # the two valleys, in lead: from the house's eave edge on each range slope up to the ridge
        zv = HZE - 0.25 * tan_h
        for sgn in (-1, 1):
            yv = yr + sgn * (zr - zv) / tan_r
            g.sweep("m_matte", [(-0.13, 0.0), (0.13, 0.0), (0.13, 0.014), (-0.13, 0.014)], [(HX0 - 0.25, yv, zv + 0.045), (x_meet, yr, zr + 0.04)], tint=LEAD, smooth=False)
        xb = HX0
        rs.gutter(g, (xa + 0.02, RY0 - ov - 0.075, ze_edge - 0.01), (xb - 0.02, RY0 - ov - 0.075, ze_edge - 0.01))
        rs.gutter(g, (xa + 0.02, RY1 + ov + 0.075, ze_edge - 0.01), (xb - 0.02, RY1 + ov + 0.075, ze_edge - 0.01))
        rs.downpipe(g, (xa + 0.35, RY0 - ov - 0.075, ze_edge - 0.07), (xa + 0.35, RY0 - 0.065), F)
        rs.downpipe(g, (xa + 0.35, RY1 + ov + 0.075, ze_edge - 0.07), (xa + 0.35, RY1 + 0.065), 0.0)
        # the house
        hov = 0.25
        xr, zh = (HX0 + HX1) / 2, HZE + h_rise
        ch_, sh = math.cos(math.radians(HPITCH)), math.sin(math.radians(HPITCH))
        hslope = (hw / 2 + hov) / ch_
        ya, yb = HY0 + 0.305, HY1 - 0.305
        zh_edge = HZE - hov * tan_h
        with g.at(M=rs.roof_frame((HX1 + hov, ya, zh_edge), (0, 1, 0), (-ch_, 0, sh))):
            rs.slate_slope(g, yb - ya, hslope)
        with g.at(M=rs.roof_frame((HX0 - hov, yb, zh_edge), (0, -1, 0), (ch_, 0, sh))):
            rs.slate_slope(g, yb - ya, hslope)
        rs.ridge_tiles(g, (xr, ya, zh + 0.035), (xr, yb, zh + 0.035), HPITCH)
        rs.gutter(g, (HX1 + hov + 0.075, ya + 0.02, zh_edge - 0.01), (HX1 + hov + 0.075, yb - 0.02, zh_edge - 0.01))
        rs.gutter(g, (HX0 - hov - 0.075, ya + 0.02, zh_edge - 0.01), (HX0 - hov - 0.075, yb - 0.02, zh_edge - 0.01))
        rs.downpipe(g, (HX1 + hov + 0.075, yb - 0.35, zh_edge - 0.07), (HX1 + 0.065, yb - 0.35), 0.0)

    with g.group("chimneys"):
        rs.chimney(g, -4.30, yr, zr - 0.8, zr + 2.45, w=1.02, d=0.60, pots=2, name="chimney_a", z_flash=zr + 0.16)
        rs.chimney(g, xr, 0.85, zh - 0.8, zh + 1.75, w=0.60, d=0.98, pots=2, name="chimney_b", z_flash=zh + 0.16)

    with g.group("canopy"):
        canopy(g)

    with g.group("details"):
        bench(g, 0.40, RY0 - 0.02, F)
        # the day's traffic left standing about: churns for the milk train, crates off the last goods, the lamp man's ladder
        for (cx_, cy_, kk) in ((-4.55, -2.05, 1.0), (-4.18, -2.0, 1.0), (-4.38, -2.38, 0.96), (-3.98, -2.34, 1.0), (-4.72, -2.42, 0.94)):
            rs.churn(g, cx_ + g.rng.uniform(-0.03, 0.03), cy_ + g.rng.uniform(-0.03, 0.03), F, kk)
        rs.crate(g, 2.05, -2.05, F, 0.72, 0.5, 0.46, rot=4.0)
        rs.crate(g, 2.02, -2.08, F + 0.46, 0.56, 0.42, 0.36, rot=-7.0)
        rs.crate(g, 1.42, -2.12, F, 0.5, 0.5, 0.42, rot=11.0)
        with g.at((RX0, RY0, 0), n=(0, -1, 0)):
            rs.ladder(g, 8.95, F, F + 2.75, lean=0.72)
        clock(g, 6.45, HY0, F + 3.25)

    return g


def station_shade(g):
    """What only this station knows: the flags worn pale at its doors and along the walk under the canopy, the valance
    and the joinery fading and peeling (most where the weather comes from), rust creeping up the feet of the columns."""
    worn = [(-3.5, -3.3, -1.5, RY0 + 0.05, F - 0.1, F + 0.1, 0.9),          # in front of the booking hall doors
            (-6.6, -2.75, 2.2, -2.15, F - 0.1, F + 0.1, 0.55),              # the walk along the building
            (-3.4, RY1, -1.6, RY1 + 0.9, -0.3, 0.2, 0.9)]                   # the entrance step on the road side
    return rs.weather(seed=3, worn=worn, peel=0.55, rust_feet=[F])


PLAN = {
    "asset": "station_building_a", "budget_tris": [20000, 60000], "ground": {"sink_min": 0.05, "sink_max": 0.15},
    # gap_m raised from 1 cm to 7 cm: the report samples gaps at vertices, so a stone collar round a chimney stack, a bench slat lying across its
    # iron ends or a canopy rafter let into the deck reads as "apart" although the solids overlap. Every such piece here is embedded, not hovering.
    "thresholds": {"gap_m": 0.07},
    # walls are faces with reveals, not closed solids (the inside is never seen), and every stone, slate and board is its own island on purpose
    "parts": [{"name": n, "attach": a, "islands": [1, 99999], "open": True, "flat_ok": True, "allow_primitive": True}
              for n, a in (("apron", "ground"), ("walls", "ground"), ("stone", "walls"), ("roof", "walls"), ("chimneys", "roof"), ("canopy", "apron"), ("details", "walls"))],
}

EXTRA = {
    "floor_z": F,
    "platform_side": {"apron_edge_y": -3.98, "apron_top_z": F, "note": "meets the back edge of platform_side_plain_8m standing in the track tile (track centre at y = -8.0)"},
    "dims": {"range": [RX0, RY0, RX1, RY1], "house": [HX0, HY0, HX1, HY1], "eaves_z": [ZE, HZE]},
}
NOTES = ("Split level: the platform-side floor and the paved apron under the canopy are at z = 1.40 (platform top above terrain); the road side (+Y) stands on the terrain at z = 0 "
         "with the public entrance at road level. The mesh is 15.0 x 7.0 m and is set 0.5 m toward -Y in its 2 x 1 footprint so the apron edge (y = -3.98) meets the back of the "
         "platform in the track tile; use platform_side_plain_8m (no fence) in front of it. Vertex colour RGB is the tint of every painted, slate, clay and stone part: it must "
         "multiply base colour. Anchors: chimney_a, chimney_b (pot tops), door (platform side), door_road, clock (centre of the blank drum clock), light_a / light_b / light_c (the flames of three gas lanterns whose panes are the emit_lamp slot). No text anywhere.")


def main():
    lib.reset()
    g = build_station(1)
    print("station tris:", g.tris())
    if "coincident" in rs.ARGS:
        for part in sorted(set(g.fpart)):
            print("coincident part:", part)
            g.coincident(part, top=6)
        return
    shade = station_shade(g)
    parts = g.to_objects("station_building_a", by_part=True, shade=shade)
    rep = report.check(parts, PLAN, out=wb.out("station_building_a_report.json"))
    for o in parts:
        shapes.remove(o)
    ob = rs.finish(g, "station_building_a", shade=shade)
    if "noexport" not in rs.ARGS:
        rs.export_asset(ob, "station_building_a", anchors=g.anchors, footprint=[2, 1], notes=NOTES, extra=EXTRA)
    rs.preview_tints(True)
    rs.gamecam(ob, wb.out("station_building_a_01_far.jpg"), shot="far")
    rs.gamecam(ob, wb.out("station_building_a_02_near.jpg"), shot="near")
    if "fast" not in rs.ARGS and "norender" not in rs.ARGS:
        rs.gamecam(ob, wb.out("station_building_a_03_macro.jpg"), shot="macro", az=205.0, target=(4.9, -2.3, 4.3), figure=False)
        rs.gamecam(ob, wb.out("station_building_a_06_macro_canopy.jpg"), shot="macro", target=(-2.2, -2.6, 3.0), figure=False)
        rs.gamecam(ob, wb.out("station_building_a_04_road.jpg"), shot="mid", az=20.0)
        rs.gamecam(ob, wb.out("station_building_a_05_near_east.jpg"), shot="near", az=150.0, target=(4.0, -1.5, 4.0))
        views = {"front": {"az": 180, "el": 0, "index": 0}, "side": {"az": 90, "el": 0, "index": 1}, "three": {"az": 215, "el": 35, "index": 2}}
        if "nosheet" in rs.ARGS:
            return rep
        try:        # the pairwise critique: the concept's three-quarter view against the same view of the asset, in both orders
            view = rs.gamecam(ob, wb.out("station_building_a_view.png"), shot=(62.0, 85.0, 16.0, 35.0), az=215.0, tilt_shift=False, res=(1280, 1280))
            rig.pair(rig.concept_crop(CONCEPT, 2), view, wb.out("station_building_a_pair"), ("CONCEPT", "RENDER"))
        except Exception as e:  # noqa: BLE001
            print("pair failed:", repr(e))
        try:
            rig.critique_sheet([ob], wb.out("station_building_a_sheet.png"), "STATION BUILDING A", CONCEPT if os.path.exists(CONCEPT) else None, views=views, report=rep,
                               rubric=rig.RUBRICS["building"], use_gpu="cpu" not in rs.ARGS, fast="cpu" in rs.ARGS)
        except Exception as e:  # noqa: BLE001
            print("critique sheet failed:", repr(e))
    return rep


if __name__ == "__main__":
    main()
