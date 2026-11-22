"""The train of step 1a: a side tank engine, an open wagon (with a coal load and empty) and a four-wheel coach, around
1900. Each is 8 m over buffers, at most 2.8 m wide and 4.0 m high (the notes of step 1a-land-and-track section 1).

Origin of a body: the middle of the vehicle on the rail top (0.535 m above the track's formation), +X to the front,
+Y left, Z up. Bodies carry no wheels: the wheelsets are their own meshes (origin on the axle, which runs along Y) so
the game can turn them, placed at (axle x, 0, wheel radius) in the body's frame. The engine's coupling rods are one
mesh per side, moved round the crank circle with the wheels.

Painted slots (eng_paint, coach_lower, coach_upper, wagon_paint) take their livery from the material instance:
art/unreal/tiles_assets.py makes MI_<slot> (the default) and MI_<slot>__<livery> for the others.
Usage: bl.sh <label> art/blender/tiles/vehicles.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

RAIL_HALF = 0.795      # wheel tread centre from the track centre
# 1b: the covered van's own painted slot (red-brown by default; art/unreal/tiles_assets.py makes __grey and __brown)
# art-rail (day 2026-11-22): the closest zoom. A deep engine green instead of lime (the warm grade pushed it yellow),
# lining as a black band with a gold line in it (vh_lining), polished brass boiler bands, coal that glints.
C.PALETTE.update({"eng_paint": ((0.15, 0.31, 0.19), 0.38, 0.0), "vh_lining": ((0.86, 0.66, 0.30), 0.35, 0.4),
                  "vh_coal": ((0.07, 0.07, 0.075), 0.32, 0.0), "vh_rod": ((0.66, 0.66, 0.64), 0.28, 1.0)})
C.PALETTE.update({"van_paint": ((0.47, 0.25, 0.18), 0.8, 0.0), "vh_roof": ((0.58, 0.58, 0.55), 0.9, 0.0),
                  "vh_brass": ((0.76, 0.58, 0.27), 0.22, 0.95), "vh_copper": ((0.70, 0.38, 0.22), 0.28, 0.95)})
# hero-3 (day 2026-11-22): the open wagons' other loads: a sheeted load under a tarpaulin with its ropes, sawn timber,
# crates with barrels and sacks. Clean and natural: no dirt, no rust.
C.PALETTE.update({"vh_tarp": ((0.24, 0.27, 0.23), 0.85, 0.0), "vh_rope": ((0.74, 0.66, 0.50), 0.9, 0.0),
                  "vh_timber": ((0.80, 0.66, 0.46), 0.8, 0.0), "vh_crate": ((0.66, 0.52, 0.36), 0.8, 0.0),
                  "vh_sack": ((0.82, 0.76, 0.62), 0.95, 0.0), "vh_barrel": ((0.50, 0.33, 0.20), 0.6, 0.0)})


# ------------------------------------------------------------------ parts shared by all three

def buffers(g, x_beam, sign, z=1.05, beam_slot="vh_black", beam=(0.15, 2.5, 0.45), housing_len=0.24, over=4.0):
    """A buffer beam at x_beam (its outer face) and two buffers reaching `over` from the middle; sign +1 front."""
    g.box((x_beam - sign * beam[0] / 2, 0, z), beam, beam_slot)
    head = over - 0.04
    for y in (-0.87, 0.87):
        g.box((x_beam + sign * 0.02, y, z), (0.04, 0.32, 0.32), "vh_iron")
        g.cylinder((x_beam + sign * 0.04, y, z), (sign * (head - 0.02), y, z), 0.1, "vh_iron", n=12, r1=0.075)
        g.cylinder((sign * (head - 0.02), y, z), (sign * over, y, z), 0.18, "vh_buffer", n=18)
    # coupling hook and a slack link of the screw coupling
    g.box((x_beam + sign * 0.11, 0, z - 0.02), (0.2, 0.07, 0.14), "vh_iron")
    g.box((x_beam + sign * 0.17, 0, z - 0.12), (0.1, 0.05, 0.05), "vh_iron")


def axle_guards(g, xs, z_top=0.85, half=1.0, wheel_r=0.45):
    """W-irons, axleboxes and leaf springs on the solebars over each axle."""
    for x in xs:
        for y in (-half, half):
            g.box((x, y, wheel_r), (0.26, 0.12, 0.26), "vh_iron")                   # axlebox
            g.box((x, y, wheel_r + 0.19), (1.05, 0.09, 0.05), "vh_iron")              # spring leaves
            g.box((x, y, wheel_r + 0.15), (0.85, 0.09, 0.04), "vh_iron")
            g.box((x, y, wheel_r + 0.11), (0.5, 0.09, 0.04), "vh_iron")
            for dx in (-0.48, 0.48):
                g.box((x + dx, y, (wheel_r + 0.22 + z_top) / 2), (0.06, 0.08, z_top - wheel_r - 0.2), "vh_iron")


def arc_section(width, rise, thick, z0, n=10):
    """A shallow roof arc across Y (seen from +X, counter-clockwise): outer edge then inner edge."""
    half = width / 2
    r = (half * half + rise * rise) / (2 * rise)
    top = []
    for k in range(n + 1):
        y = half - width * k / n
        top.append((y, z0 + rise - (r - math.sqrt(max(r * r - y * y, 0.0)))))
    bot = [(y, z - thick) for y, z in reversed(top)]
    return top + bot


def roof(g, x0, x1, width, rise, thick, z0, slot):
    sec = arc_section(width, rise, thick, z0)
    ring = lambda x: [np.array([x, y, z]) for y, z in sec]
    g.prism(ring(x0), ring(x1), slot)


def frame_rect(g, x0, x1, z0, z1, y, slot, w=0.035, proud=0.012, side=1, col=(1, 1, 1)):
    """A rectangular frame of beading on a side face at y (side +1 faces +Y)."""
    yy = y + side * proud / 2
    g.box(((x0 + x1) / 2, yy, z1 - w / 2), (x1 - x0, proud, w), slot, col=col)
    g.box(((x0 + x1) / 2, yy, z0 + w / 2), (x1 - x0, proud, w), slot, col=col)
    g.box((x0 + w / 2, yy, (z0 + z1) / 2), (w, proud, z1 - z0), slot, col=col)
    g.box((x1 - w / 2, yy, (z0 + z1) / 2), (w, proud, z1 - z0), slot, col=col)


def lining(g, x0, x1, z0, z1, y, side=1):
    """An engine's panel lining: a black band 7 cm wide with a gold line 3 cm wide inside it, standing a little proud."""
    frame_rect(g, x0, x1, z0, z1, y, "vh_black", w=0.075, proud=0.006, side=side)
    frame_rect(g, x0 + 0.022, x1 - 0.022, z0 + 0.022, z1 - 0.022, y, "vh_lining", w=0.03, proud=0.010, side=side)


# ------------------------------------------------------------------ wheelsets

CRANK_A0 = {1: math.pi / 2, -1: 0.0}     # crank angle at rest, measured from +Z towards +X, per side (+1 is +Y)


def wheelset(radius, spokes, slot_centre, counterweight=False):
    """Two wheels and their axle; origin on the axle, the axle along Y. With counterweight: the engine's driving
    wheels, a crank boss at CRANK_A0 on each side and the counterweight opposite it."""
    g = C.Geo()
    r = radius
    for side in (1, -1):
        # profile from the inner face (flange) outward, t across the rail
        t0 = RAIL_HALF - 0.065
        prof = [(0.12, t0 - 0.03), (r + 0.035, t0 - 0.03), (r + 0.035, t0 - 0.005), (r, t0 + 0.02), (r - 0.012, t0 + 0.13), (r - 0.07, t0 + 0.13),
                (r - 0.07, t0 + 0.11), (0.14, t0 + 0.11), (0.14, t0 + 0.17), (0.0, t0 + 0.17)]
        if side < 0:
            prof = [(rr, -t) for rr, t in reversed(prof)]
        g.lathe(prof, "vh_iron", axis="y", n=32, smooth=False, cap0=False, cap1=False)
        # centre: spokes and hub in the wheel's colour on a dark disc
        face_t = side * (t0 + 0.105)
        g.lathe([(r - 0.07, face_t - 0.01 * side), (0.0, face_t - 0.01 * side)] if side > 0 else [(0.0, face_t - 0.01 * side), (r - 0.07, face_t - 0.01 * side)],
                "vh_black", axis="y", n=32, cap0=False, cap1=False, smooth=False)
        for k in range(spokes):
            a = 2 * math.pi * (k + 0.5) / spokes
            rr = (r - 0.07 + 0.12) / 2
            ln = r - 0.07 - 0.12
            cx, cz = math.sin(a) * rr, math.cos(a) * rr
            xf = lambda q, a=a, cx=cx, cz=cz: np.array([cx + q[0] * math.cos(a) + q[2] * math.sin(a), q[1], cz - q[0] * math.sin(a) + q[2] * math.cos(a)])
            g.box((0, face_t - side * 0.03, 0), (0.05, 0.06, ln), slot_centre, xf=xf)
        g.lathe([(0.17, side * (t0 + 0.06)), (0.17, side * (t0 + 0.2))] if side > 0 else [(0.17, side * (t0 + 0.2)), (0.17, side * (t0 + 0.06))],
                slot_centre, axis="y", n=16, smooth=True)
        if counterweight:
            a0 = CRANK_A0[side]
            for k in range(7):
                a = a0 + math.pi + (k - 3) * 0.18
                rr = r - 0.17
                g.box((math.sin(a) * rr, face_t - side * 0.03, math.cos(a) * rr), (0.16, 0.06, 0.14), slot_centre,
                      xf=None, yaw=0.0)
            cx, cz = math.sin(a0) * CRANK_R, math.cos(a0) * CRANK_R
            g.cylinder((cx, face_t - side * 0.02, cz), (cx, face_t + side * 0.05, cz), 0.09, slot_centre, n=14)
    g.cylinder((0, -RAIL_HALF + 0.1, 0), (0, RAIL_HALF - 0.1, 0), 0.08, "vh_iron", n=10)
    return g


def coupling_rod(crank_xs, pin_r=0.06):
    """One side's coupling rod over the crank pins at crank_xs; origin on the middle pin, pins along Y."""
    g = C.Geo()
    x0, x1 = min(crank_xs) - 0.12, max(crank_xs) + 0.12
    g.box(((x0 + x1) / 2, 0, 0), (x1 - x0, 0.04, 0.09), "vh_iron")
    for x in crank_xs:
        g.cylinder((x, -0.03, 0), (x, 0.05, 0), 0.085, "vh_iron", n=14)
        g.cylinder((x, 0.05, 0), (x, 0.09, 0), pin_r, "vh_brass", n=10)
    return g


CON_ROD_L = 1.70        # art-rail: the tank engine's connecting rod, crank pin (middle axle) to crosshead
CYL_Z = 0.82            # the cylinders' axis above the rail top


def con_rod():
    """The connecting rod, origin on the big end (the crank pin), along +X to the small end at CON_ROD_L; polished."""
    g = C.Geo()
    L = CON_ROD_L
    ring = lambda x, h: [np.array([x, -0.025, -h]), np.array([x, 0.025, -h]), np.array([x, 0.025, h]), np.array([x, -0.025, h])]
    g.prism(ring(0.08, 0.055), ring(L - 0.06, 0.035), "vh_rod")
    g.cylinder((0, -0.035, 0), (0, 0.035, 0), 0.1, "vh_rod", n=14)
    g.cylinder((L, -0.03, 0), (L, 0.03, 0), 0.065, "vh_rod", n=12)
    g.cylinder((0, 0.035, 0), (0, 0.06, 0), 0.05, "vh_brass", n=10)
    return g


def crosshead():
    """The crosshead between the slide bars with the piston rod into the cylinder; origin on the crosshead pin."""
    g = C.Geo()
    g.box((0.0, 0.0, 0.0), (0.26, 0.13, 0.16), "vh_iron")
    g.cylinder((0, -0.08, 0), (0, 0.08, 0), 0.04, "vh_rod", n=10)
    g.cylinder((0.13, 0, 0), (1.05, 0, 0), 0.035, "vh_rod", n=10)
    return g


# ------------------------------------------------------------------ the tank engine

ENGINE_AXLES = [-1.55, 0.0, 1.55]
ENGINE_WHEEL_R = 0.65
CRANK_R = 0.28


def tank_engine():
    g = C.Geo()
    P = "eng_paint"
    zf = 1.36                                    # top of the footplate
    bz = 2.13                                    # boiler centre
    # frames, footplate, valance, buffer beams
    for y in (-0.62, 0.62):
        g.box((-0.05, y, 0.85), (7.0, 0.05, 0.95), "vh_black")
    g.box((0, 0, zf - 0.03), (7.4, 2.6, 0.06), "vh_black")
    for y in (-1.285, 1.285):
        g.box((0, y, zf - 0.12), (7.3, 0.03, 0.18), "vh_black")
    buffers(g, 3.75, 1, beam_slot="vh_red", beam=(0.14, 2.5, 0.5))
    buffers(g, -3.75, -1, beam_slot="vh_red", beam=(0.14, 2.5, 0.5))
    # lamps on the buffer beams
    for x in (3.62, -3.62):
        g.box((x, 0.0, zf + 0.12), (0.16, 0.2, 0.24), "vh_black")
        g.box((x + math.copysign(0.085, x), 0.0, zf + 0.12), (0.01, 0.12, 0.12), "vh_lamp")
    # smokebox, saddle, door
    g.box((2.65, 0, 1.6), (0.7, 1.1, 0.5), "vh_black")
    g.lathe([(0.75, 2.3), (0.75, 3.12)], "vh_black", axis="x", center=(0, 0, bz), n=32, cap0=True, cap1=False)
    g.lathe([(0.75, 3.12), (0.7, 3.14), (0.62, 3.18), (0.45, 3.22), (0.0, 3.235)], "vh_black", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    g.box((3.24, 0, bz), (0.03, 0.05, 0.3), "vh_iron")
    for dz in (-0.25, 0.25):
        g.box((3.2, 0.15, bz + dz), (0.04, 0.5, 0.04), "vh_iron")
    # boiler with bands, handrails
    g.lathe([(0.70, -0.85), (0.70, 2.3)], P, axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for x in (-0.2, 0.9, 2.25):
        g.lathe([(0.714, x - 0.035), (0.714, x + 0.035)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for y in (-0.66, 0.66):
        g.cylinder((-0.8, y, bz + 0.42), (3.0, y, bz + 0.42), 0.015, "vh_brass", n=6)
        for x in (0.2, 1.4, 2.6):
            g.box((x, y * 0.97, bz + 0.40), (0.02, 0.06, 0.06), "vh_iron")
    # chimney, dome, safety valves, whistle
    g.lathe([(0.27, bz + 0.6), (0.2, bz + 0.78), (0.18, bz + 1.45), (0.21, bz + 1.6)],
            "vh_black", axis="z", center=(2.72, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.21, bz + 1.6), (0.255, bz + 1.72), (0.255, bz + 1.8), (0.16, bz + 1.81), (0.0, bz + 1.81)],
            "vh_copper", axis="z", center=(2.72, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.5, 3.13), (0.5, 3.16)], "vh_iron", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for y in (-0.8, 0.0, 0.8):
        g.box((3.6, y, zf + 0.1), (0.05, 0.05, 0.2), "vh_iron")            # lamp irons
    for y in (-0.95, 0.95):
        g.box((2.55, y, zf + 0.17), (0.45, 0.3, 0.34), P)                  # sandboxes
        g.box((2.55, y, zf + 0.355), (0.47, 0.32, 0.03), "vh_black")
    g.lathe([(0.44, bz + 0.45), (0.44, bz + 0.62), (0.41, bz + 0.74), (0.37, bz + 0.88), (0.30, bz + 1.0), (0.19, bz + 1.08), (0.0, bz + 1.11)],
            "vh_brass", axis="z", center=(0.95, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.2, bz + 0.6), (0.17, bz + 0.78), (0.09, bz + 0.82), (0.06, bz + 1.0), (0.09, bz + 1.02), (0.0, bz + 1.04)],
            "vh_brass", axis="z", center=(-0.45, 0, 0), n=16, cap0=False, cap1=False)
    g.cylinder((-0.7, 0.25, bz + 0.65), (-0.7, 0.25, bz + 1.15), 0.035, "vh_brass", n=8)
    # side tanks with a black top edge and lining
    for s in (-1, 1):
        yc = s * 1.0
        g.box((0.68, yc, (zf + 2.56) / 2), (2.96, 0.56, 2.56 - zf), P)
        g.box((0.68, yc, 2.575), (2.98, 0.58, 0.03), "vh_black")
        lining(g, -0.68, 2.04, zf + 0.1, 2.44, s * 1.28, side=s)
        # sandbox filler and tank filler
        g.cylinder((1.9, yc, 2.59), (1.9, yc, 2.66), 0.11, "vh_black", n=12)
        g.box((0.68, yc + s * 0.283, 1.95), (0.5, 0.012, 0.24), "vh_brass")       # number plate
        g.box((0.68, yc + s * 0.29, 1.95), (0.42, 0.004, 0.16), "vh_red")
    # cab: front and rear walls with spectacle windows, sides with an opening, an arched roof
    cx0, cx1 = -2.45, -0.8
    for x, s in ((cx1 - 0.03, 1), (cx0 + 0.03, -1)):
        g.box((x, 0, (zf + 3.4) / 2), (0.06, 2.6, 3.4 - zf), P)
        for y in (-0.82, 0.82):
            for rr, d, slot in ((0.19, 0.02, "vh_brass"), (0.15, 0.021, "vh_window")):
                prof = [(rr, 0.0), (rr, d)] if s > 0 else [(rr, -d), (rr, 0.0)]
                g.lathe(prof, slot, axis="x", center=(x + s * 0.03, y, 2.95), n=16, cap0=s < 0, cap1=s > 0)
    for s in (-1, 1):
        y = s * 1.28
        g.box(((cx0 + cx1) / 2, y, (zf + 2.35) / 2), (cx1 - cx0, 0.05, 2.35 - zf), P)       # lower side sheet
        g.box((cx1 - 0.18, y, (2.35 + 3.4) / 2), (0.36, 0.05, 3.4 - 2.35), P)              # front pillar
        g.box((cx0 + 0.15, y, (2.35 + 3.4) / 2), (0.30, 0.05, 3.4 - 2.35), P)              # rear pillar
        g.box(((cx0 + cx1) / 2, y + s * 0.03, 2.36), (cx1 - cx0 - 0.6, 0.02, 0.05), "vh_wood")  # cab-side beading
        lining(g, cx0 + 0.08, cx1 - 0.08, zf + 0.1, 2.25, y, side=s)
        g.cylinder((cx1 - 0.42, y + s * 0.04, zf + 0.15), (cx1 - 0.42, y + s * 0.04, 2.6), 0.015, "vh_brass", n=6)   # grab rail
        g.box((cx1 - 0.6, s * 1.22, 0.95), (0.35, 0.18, 0.03), "vh_black")                  # steps
        g.box((cx1 - 0.6, s * 1.22, 0.62), (0.35, 0.18, 0.03), "vh_black")
        g.box((cx1 - 0.6, s * 1.30, 0.95), (0.03, 0.03, 0.75), "vh_black")
    roof(g, cx0 - 0.08, cx1 + 0.1, 2.7, 0.32, 0.05, 3.42, "vh_black")
    # the boiler's back head inside the cab (seen through the opening)
    g.box((-1.1, 0, 2.2), (0.6, 1.4, 1.6), "vh_black")
    # bunker with coal
    g.box((-3.1, 0, (zf + 2.5) / 2), (1.2, 2.45, 2.5 - zf), P)
    g.box((-3.1, 0, 2.515), (1.22, 2.47, 0.03), "vh_black")
    for s in (-1, 1):
        lining(g, -3.62, -2.58, zf + 0.1, 2.4, s * 1.225, side=s)
    coal_heap(g, -3.62, -2.55, -1.12, 1.12, 2.5, 0.28, seed=3, nx=12, ny=11)
    # outside cylinders, slide bars, piston rods
    for s in (-1, 1):
        y = s * 1.06
        g.lathe([(0.28, 2.25), (0.31, 2.27), (0.31, 2.33), (0.28, 2.35), (0.28, 3.12), (0.31, 3.14), (0.31, 3.2), (0.2, 3.22), (0.0, 3.23)],
                P, axis="x", center=(0, y, 0.82), n=20, cap1=False)
        g.box((1.85, y, 0.92), (0.9, 0.05, 0.04), "vh_iron")
        g.box((1.85, y, 0.72), (0.9, 0.05, 0.04), "vh_iron")
    return g        # art-rail: the piston rods move with the crossheads (veh_crosshead, veh_con_rod)


def coal_heap(g, x0, x1, y0, y1, z0, h, seed=1, nx=24, ny=10):
    """A heap of coal: a domed, lumpy surface over a rectangle, meeting z0 at its edges."""
    rng = np.random.default_rng(seed)
    ids = []
    for i in range(nx + 1):
        row = []
        for j in range(ny + 1):
            u, v = i / nx, j / ny
            x, y = x0 + (x1 - x0) * u, y0 + (y1 - y0) * v
            dome = (1 - abs(2 * u - 1) ** 3) * (1 - abs(2 * v - 1) ** 2)
            edge = 0 < i < nx and 0 < j < ny
            z = z0 + h * dome + (rng.uniform(-0.035, 0.045) if edge else 0.0)
            if edge:
                x += rng.uniform(-0.3, 0.3) * (x1 - x0) / nx
                y += rng.uniform(-0.3, 0.3) * (y1 - y0) / ny
            row.append(g.vert((x, y, z)))
        ids.append(row)
    for i in range(nx):
        for j in range(ny):
            tone = float(rng.uniform(0.75, 1.3))
            a, b, c, d = ids[i][j], ids[i + 1][j], ids[i + 1][j + 1], ids[i][j + 1]
            g.face([a, b, c], "vh_coal", col=(tone, tone, tone))
            g.face([a, c, d], "vh_coal", col=(tone, tone, tone))


# ------------------------------------------------------------------ the open wagon

WAGON_AXLES = [-1.9, 1.9]
WAGON_WHEEL_R = 0.46


def open_wagon(coal=True):
    g = C.Geo()
    P = "wagon_paint"
    rng = np.random.default_rng(11)
    # underframe
    for y in (-1.0, 1.0):
        g.box((0, y, 0.72), (6.9, 0.12, 0.3), P)
    for x in (-1.0, 0.0, 1.0):
        g.box((x, 0, 0.72), (0.1, 1.9, 0.22), P)
    buffers(g, 3.45, 1, beam_slot=P, beam=(0.15, 2.45, 0.36))
    buffers(g, -3.45, -1, beam_slot=P, beam=(0.15, 2.45, 0.36))
    axle_guards(g, WAGON_AXLES, z_top=0.6, half=0.95, wheel_r=WAGON_WHEEL_R)
    # brake lever along one side, brake blocks
    g.box((0.4, -1.12, 0.62), (2.2, 0.03, 0.06), "vh_iron")
    for x in WAGON_AXLES:
        for y in (-0.8, 0.8):
            g.box((x + (0.5 if x < 0 else -0.5), y, WAGON_WHEEL_R), (0.08, 0.1, 0.3), "vh_wood")
    for y in (-1.06, 1.06):
        g.box((0.0, y, 0.5), (0.06, 0.04, 0.35), "vh_iron")
    # floor
    g.box((0, 0, 0.93), (6.8, 2.36, 0.08), "vh_wood")
    # sides and ends: planks with their own tone, 1 cm apart
    z0, z1, n = 0.97, 2.15, 5
    ph = (z1 - z0) / n
    for k in range(n):
        zc = z0 + ph * (k + 0.5)
        for s in (-1, 1):
            t = float(rng.uniform(0.9, 1.08))
            g.box((0, s * 1.17, zc), (6.8, 0.07, ph - 0.012), P, col=(t, t, t))
        for sx in (-1, 1):
            t = float(rng.uniform(0.9, 1.08))
            g.box((sx * 3.365, 0, zc), (0.07, 2.27, ph - 0.012), P, col=(t, t, t))
    # ironwork: corner plates, end and side stanchions, diagonal straps, door hinges, top rail
    for s in (-1, 1):
        y = s * 1.21
        for x in (-3.36, 3.36):
            g.box((x, y, (z0 + z1) / 2), (0.12, 0.02, z1 - z0 + 0.04), "vh_iron")
        for x in (-2.2, -0.75, 0.75, 2.2):
            g.box((x, y, (z0 + z1) / 2), (0.07, 0.025, z1 - z0), "vh_iron")
        for x0, x1 in ((-2.15, -0.8), (0.8, 2.15)):
            d = np.array([x1 - x0, 0, z1 - z0 - 0.1])
            ln = float(np.linalg.norm(d))
            pitch = math.atan2(d[2], d[0]) * (1 if x0 < 0 else -1)
            mid = np.array([(x0 + x1) / 2, y, (z0 + z1) / 2])
            xf = lambda q, mid=mid, pitch=pitch: mid + np.array([q[0] * math.cos(pitch) - q[2] * math.sin(pitch), q[1], q[0] * math.sin(pitch) + q[2] * math.cos(pitch)])
            g.box((0, 0, 0), (ln, 0.02, 0.05), "vh_iron", xf=xf)
        for zh in (z0 + 0.15, z1 - 0.15):
            g.box((0, y, zh), (1.45, 0.02, 0.05), "vh_iron")
        g.box((0, s * 1.215, z1 - 0.02), (6.8, 0.03, 0.05), "vh_iron")
        g.box((0.0, s * 1.22, z0 + 0.5), (0.06, 0.03, 0.12), "vh_iron")      # door catch
    for x in (-3.4, 3.4):
        g.box((x, 0, z1 - 0.02), (0.03, 2.35, 0.05), "vh_iron")
    if coal is True or coal == "coal":
        coal_heap(g, -3.33, 3.33, -1.135, 1.135, 1.95, 0.55, seed=5, nx=32, ny=12)
    elif coal == "tarp":
        wagon_tarp(g, z1)
    elif coal == "timber":
        wagon_timber(g, z0, rng)
    elif coal == "crates":
        wagon_crates(g, z0, rng)
    return g


def wagon_tarp(g, z1):
    """A load sheeted over a ridge: the tarpaulin's two slopes from the top rails to a ridge, sagging a little between
    the ropes, its ends folded down, and rope lashings over it to the side rails."""
    ridge, half = z1 + 0.62, 1.2
    nx = 6
    xs = np.linspace(-3.42, 3.42, nx + 1)
    for s in (-1, 1):
        for k in range(nx):
            xa, xb = xs[k], xs[k + 1]
            sag = 0.06
            # each bay a slightly sagging panel: ridge to eave in 3 rows
            rows = [(0.0, ridge), (0.45, ridge - 0.22 - sag), (0.85, ridge - 0.45 - sag * 0.6), (half + 0.04, z1 - 0.1)]
            for r in range(len(rows) - 1):
                (y0, za), (y1, zb) = rows[r], rows[r + 1]
                pts = [(xa, s * y0, za), (xb, s * y0, za), (xb, s * y1, zb), (xa, s * y1, zb)]
                if s < 0:
                    pts = pts[::-1]
                g.poly(pts, "vh_tarp", col=(1.0, 1.0, 1.0) if k % 2 == 0 else (0.94, 0.95, 0.94))
    # ends: a folded triangle down to the end boards
    for x, s in ((3.43, 1), (-3.43, -1)):
        pts = [(x, -half - 0.04, z1 - 0.1), (x, half + 0.04, z1 - 0.1), (x, 0.0, ridge)]
        g.poly(pts if s > 0 else pts[::-1], "vh_tarp", col=(0.9, 0.9, 0.9))
    # ropes over the sheet at each bay line, down to the rails
    for x in xs[1:-1]:
        for s in (-1, 1):
            for (y0, za), (y1, zb) in (((0.0, ridge), (0.45, ridge - 0.22)), ((0.45, ridge - 0.22), (0.85, ridge - 0.45)), ((0.85, ridge - 0.45), (half + 0.05, z1 - 0.12))):
                g.cylinder((x, s * y0, za + 0.015), (x, s * y1, zb + 0.015), 0.018, "vh_rope", n=5, caps=False)
    g.cylinder((-3.45, 0, ridge + 0.01), (3.45, 0, ridge + 0.01), 0.03, "vh_tarp", n=6)        # the ridge's fold


def wagon_timber(g, z0, rng):
    """Sawn timber: two stacks of planks laid along the wagon, layer on layer, their ends showing light, held by stakes."""
    zt = z0 + 0.06
    for layer in range(9):
        z = zt + 0.08 + layer * 0.155
        w = 2.12 if layer < 7 else 1.7 - (layer - 7) * 0.5
        n = int(w / 0.26)
        for k in range(n):
            y = -w / 2 + (k + 0.5) * (w / n)
            t = float(rng.uniform(0.88, 1.08))
            off = float(rng.uniform(-0.12, 0.12))
            g.box((off, y, z), (6.55 + off * 0.2, w / n - 0.025, 0.14), "vh_timber", col=(t, t * 0.98, t * 0.95))
    for x in (-2.4, 0.0, 2.4):
        for s in (-1, 1):
            g.box((x, s * 1.19, z0 + 1.05), (0.07, 0.06, 1.25), "vh_wood")        # stakes
    for x in (-1.6, 1.6):
        g.cylinder((x, -1.12, zt + 1.48), (x, 1.12, zt + 1.48), 0.015, "vh_iron", n=5)  # chains over the top


def wagon_crates(g, z0, rng):
    """Mixed goods: crates of a few sizes, a row of barrels on their ends with iron hoops, sacks in a heap."""
    zf = z0 + 0.06
    # crates at the ends, two high
    for x0, sgn in ((-3.3, 1), (3.3, -1)):
        x = x0 + sgn * 0.45
        for y in (-0.6, 0.55):
            t = float(rng.uniform(0.9, 1.06))
            h = float(rng.uniform(0.62, 0.78))
            g.box((x, y, zf + h / 2), (0.86, 1.0, h), "vh_crate", col=(t, t, t))
            for zz in (zf + 0.08, zf + h - 0.08):
                g.box((x, y, zz), (0.88, 1.02, 0.05), "vh_crate", col=(t * 0.8, t * 0.8, t * 0.8))     # battens
            if y < 0:
                h2 = float(rng.uniform(0.5, 0.6))
                g.box((x + 0.05, y + 0.08, zf + h + h2 / 2), (0.7, 0.8, h2), "vh_crate", col=(t * 1.05, t, t * 0.95))
    # barrels in the middle, two rows
    for x in (-1.75, -1.1, -0.45):
        for y in (-0.55, 0.55):
            g.lathe([(0.27, zf), (0.31, zf + 0.22), (0.32, zf + 0.42), (0.31, zf + 0.62), (0.27, zf + 0.84)], "vh_barrel", axis="z", center=(x, y, 0), n=12, cap0=False)
            for zz in (zf + 0.14, zf + 0.7):
                g.lathe([(0.305, zz), (0.305, zz + 0.04)], "vh_iron", axis="z", center=(x, y, 0), n=12, cap0=False, cap1=False)
    # sacks in a heap: soft boxes, a little turned
    k = 0
    for layer, (n, z) in enumerate(((6, zf + 0.15), (4, zf + 0.43), (2, zf + 0.7))):
        for i in range(n):
            x = 0.35 + (i % 2) * 0.75 + float(rng.uniform(-0.05, 0.05)) + layer * 0.18
            y = -0.75 + (i // 2) * 0.62 + layer * 0.3
            t = float(rng.uniform(0.92, 1.05))
            g.box((x + 0.4, y, z), (0.7, 0.5, 0.3), "vh_sack", yaw=float(rng.uniform(-0.15, 0.15)), col=(t, t, t * 0.97))
            k += 1


# ------------------------------------------------------------------ the coach

COACH_AXLES = [-2.2, 2.2]
COACH_WHEEL_R = 0.475


def coach():
    g = C.Geo()
    LO, HI = "coach_lower", "coach_upper"
    zb, zw, zt = 0.98, 2.02, 3.12          # body bottom, waist, cantrail
    hx, hy = 3.55, 1.25
    # underframe
    for y in (-1.0, 1.0):
        g.box((0, y, 0.74), (7.0, 0.12, 0.3), "vh_black")
    buffers(g, 3.6, 1, beam_slot="vh_black", beam=(0.15, 2.5, 0.36))
    buffers(g, -3.6, -1, beam_slot="vh_black", beam=(0.15, 2.5, 0.36))
    axle_guards(g, COACH_AXLES, z_top=0.6, half=0.95, wheel_r=COACH_WHEEL_R)
    g.box((0, 0, 0.62), (1.6, 0.9, 0.25), "vh_black")          # gas cylinder / battery box
    # body: lower panels and upper panels as one shell each
    g.box((0, 0, (zb + zw) / 2), (2 * hx, 2 * hy, zw - zb), LO)
    g.box((0, 0, (zw + zt) / 2), (2 * hx, 2 * hy, zt - zw), HI, bottom=False)
    # footboards
    for s in (-1, 1):
        g.box((0, s * (hy + 0.07), 0.86), (6.6, 0.15, 0.04), "vh_wood", col=(1.0, 0.95, 0.85))
        g.box((0, s * (hy + 0.06), 0.5), (5.8, 0.12, 0.04), "vh_wood", col=(1.0, 0.95, 0.85))
        for x in (-2.6, -0.9, 0.9, 2.6):
            g.box((x, s * (hy + 0.05), 0.68), (0.05, 0.05, 0.38), "vh_iron")
    # four compartments: a door in each, quarter lights either side, beading, handles
    comp = 2 * hx / 4
    for s in (-1, 1):
        y = s * hy
        for k in range(4):
            xc = -hx + comp * (k + 0.5)
            dw = 0.66
            # door outline (a dark gap line) and its droplight
            frame_rect(g, xc - dw / 2, xc + dw / 2, zb + 0.06, zt - 0.08, y, "vh_black", w=0.018, proud=0.004, side=s)
            frame_rect(g, xc - 0.22, xc + 0.22, 2.12, 2.86, y + s * 0.004, HI, w=0.045, proud=0.014, side=s, col=(0.78, 0.76, 0.72))
            g.box((xc, y + s * 0.005, 2.49), (0.36, 0.01, 0.66), "vh_window")
            g.box((xc + 0.26, y + s * 0.02, 1.95), (0.03, 0.04, 0.12), "vh_brass")       # handle
            g.box((xc - 0.25, y + s * 0.015, 2.0), (0.025, 0.03, 0.5), "vh_brass")       # grab rail
            for q in (-1, 1):
                qx = xc + q * (dw / 2 + 0.2)
                frame_rect(g, qx - 0.16, qx + 0.16, 2.12, 2.86, y + s * 0.004, HI, w=0.045, proud=0.014, side=s, col=(0.78, 0.76, 0.72))
                g.box((qx, y + s * 0.005, 2.49), (0.24, 0.01, 0.66), "vh_window")
                # lower panel beading
                frame_rect(g, qx - 0.18, qx + 0.18, zb + 0.14, zw - 0.1, y, LO, w=0.035, proud=0.014, side=s, col=(0.62, 0.6, 0.6))
                frame_rect(g, qx - 0.14, qx + 0.14, zb + 0.18, zw - 0.14, y + s * 0.006, "vh_green_line", w=0.012, proud=0.004, side=s)
            frame_rect(g, xc - 0.26, xc + 0.26, zb + 0.14, zw - 0.1, y + s * 0.004, LO, w=0.035, proud=0.014, side=s, col=(0.62, 0.6, 0.6))
        # waist and cantrail mouldings
        g.box((0, y + s * 0.008, zw), (2 * hx, 0.016, 0.05), "vh_black")
        g.box((0, y + s * 0.012, zw + 0.045), (2 * hx, 0.008, 0.018), "vh_green_line")
        g.box((0, y + s * 0.012, zw - 0.045), (2 * hx, 0.008, 0.018), "vh_green_line")
        g.box((0, y + s * 0.008, zt - 0.03), (2 * hx, 0.016, 0.05), LO)
    # ends: beading and a grab rail
    for x, s in ((hx, 1), (-hx, -1)):
        g.box((x + s * 0.006, 0, zw), (0.012, 2 * hy, 0.05), "vh_black")
        g.box((x + s * 0.03, 0.9, 1.9), (0.03, 0.03, 0.7), "vh_iron")
    # roof with rain strips and lamp tops
    roof(g, -hx - 0.1, hx + 0.1, 2.62, 0.42, 0.06, zt + 0.42, "vh_roof")
    rr = (1.31 ** 2 + 0.42 ** 2) / 0.84
    zroof = lambda y: zt + 0.84 - (rr - math.sqrt(rr * rr - y * y))     # the roof's top surface across Y
    for s in (-1, 1):
        g.box((0, s * 1.05, zroof(1.05) + 0.015), (2 * hx + 0.1, 0.04, 0.04), "vh_iron")          # rain strips
        g.box((0, s * 0.62, zroof(0.62) + 0.01), (2 * hx + 0.1, 0.03, 0.025), "vh_roof", col=(0.78, 0.78, 0.78))
    for k in range(4):                    # lamp tops, low (the roof is at the 4 m limit)
        xc = -hx + comp * (k + 0.5)
        g.lathe([(0.15, zroof(0.15) - 0.02), (0.15, 3.975), (0.06, 3.99), (0.0, 3.995)], "vh_iron", axis="z", center=(xc, 0, 0), n=14, cap0=False)
    for k in range(3):                    # torpedo ventilators between the lamps
        xv = -hx + comp * (k + 1)
        for s in (-1, 1):
            g.lathe([(0.0, xv - 0.2), (0.05, xv - 0.12), (0.05, xv + 0.12), (0.0, xv + 0.2)], "vh_iron", axis="x", center=(0, s * 0.45, zroof(0.45) + 0.03), n=8, cap0=False, cap1=False)
    return g



# ------------------------------------------------------------------ the tender engine

TENDER_ENGINE_AXLES = [2.25, 0.70, -0.85]          # the coupled wheels (veh_wheelset_engine), rods about the middle one
TENDER_AXLES = [-2.2, -3.25]                       # the tender's wheels (veh_wheelset_small)


def splasher(g, x, r, y, w, slot, line_slot):
    """A curved splasher over a coupled wheel: an arc of sheet from the footplate over the wheel, with a brass beading."""
    n = 12
    zc = ENGINE_WHEEL_R
    top, side = [], []
    for k in range(n + 1):
        a = math.pi * k / n
        px, pz = x + r * math.cos(a), zc + r * math.sin(a)
        top.append((px, pz))
    for k in range(n):
        (xa, za), (xb, zb) = top[k], top[k + 1]
        za, zb = max(za, 1.36), max(zb, 1.36)
        # the outer face (looking out of the engine, to sign(y))
        s = 1 if y > 0 else -1
        yo = y + s * w / 2
        pts = [(xa, yo, 1.36), (xb, yo, 1.36), (xb, yo, zb), (xa, yo, za)]
        g.poly(pts if s > 0 else pts[::-1], slot)
        # the curved top
        q = [(xa, y - w / 2, za), (xb, y - w / 2, zb), (xb, y + w / 2, zb), (xa, y + w / 2, za)]
        g.poly(q[::-1], slot)
        # beading along the edge
        bar_q = [(xa, yo + s * 0.012, za - 0.03), (xb, yo + s * 0.012, zb - 0.03), (xb, yo + s * 0.012, zb + 0.005), (xa, yo + s * 0.012, za + 0.005)]
        g.poly(bar_q if s > 0 else bar_q[::-1], line_slot)


def tender_engine():
    """A six-coupled goods engine with inside cylinders and a short six-wheel-looking tender, one rigid 8 m vehicle:
    front buffers at +4, the tender's at -4."""
    g = C.Geo()
    P = "eng_paint"
    zf = 1.36
    bz = 2.25
    br = 0.72
    # frames and footplate of the engine, valance, buffer beam
    for y in (-0.62, 0.62):
        g.box((1.0, y, 0.85), (5.6, 0.05, 0.95), "vh_black")
    g.box((1.05, 0, zf - 0.03), (5.5, 2.5, 0.06), "vh_black")
    for y in (-1.235, 1.235):
        g.box((1.05, y, zf - 0.1), (5.4, 0.03, 0.16), "vh_black")
    buffers(g, 3.78, 1, beam_slot="vh_red", beam=(0.14, 2.5, 0.5))
    g.box((3.66, 0.0, zf + 0.12), (0.16, 0.2, 0.24), "vh_black")                       # lamp
    g.box((3.75, 0.0, zf + 0.12), (0.01, 0.12, 0.12), "vh_lamp")
    for y in (-0.8, 0.8):                                                            # lamp irons
        g.box((3.68, y, zf + 0.1), (0.05, 0.05, 0.2), "vh_iron")
    # splashers over the coupled wheels, with brass beading; sandboxes on the leading ones
    for x in TENDER_ENGINE_AXLES:
        for y in (-1.0, 1.0):
            splasher(g, x, ENGINE_WHEEL_R + 0.08, y, 0.36, P, "vh_brass")
    for y in (-1.0, 1.0):
        g.box((1.48, y, zf + 0.2), (0.4, 0.3, 0.4), P)
        g.box((1.48, y, zf + 0.41), (0.42, 0.32, 0.03), "vh_black")
    # smokebox on a saddle, its door with hinges and a dart handle
    g.box((2.95, 0, 1.68), (0.75, 1.0, 0.6), "vh_black")
    g.lathe([(br + 0.05, 2.6), (br + 0.05, 3.32)], "vh_black", axis="x", center=(0, 0, bz), n=32, cap0=True, cap1=False)
    g.lathe([(br + 0.05, 3.32), (br, 3.34), (br - 0.08, 3.38), (0.5, 3.42), (0.0, 3.44)], "vh_black", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    g.lathe([(0.56, 3.33), (0.56, 3.36)], "vh_iron", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for dz in (-0.28, 0.28):
        g.box((3.42, 0.18, bz + dz), (0.04, 0.55, 0.05), "vh_iron")
    g.cylinder((3.44, 0, bz), (3.52, 0, bz), 0.05, "vh_iron", n=8)
    g.box((3.53, 0, bz), (0.03, 0.04, 0.3), "vh_iron")
    # boiler with bands, handrails on knobs
    g.lathe([(br, -0.15), (br, 2.6)], P, axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for x in (0.25, 1.05, 1.85, 2.58):
        g.lathe([(br + 0.014, x - 0.035), (br + 0.014, x + 0.035)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for y in (-0.7, 0.7):
        g.cylinder((-0.1, y, bz + 0.38), (3.25, y, bz + 0.38), 0.016, "vh_brass", n=6)
        for x in (0.3, 1.4, 2.4, 3.15):
            g.box((x, y * 0.98, bz + 0.37), (0.02, 0.07, 0.06), "vh_iron")
    # firebox: a round-topped casing a little larger, with the washout plugs
    g.lathe([(br + 0.06, -0.95), (br + 0.06, -0.15)], P, axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    g.box((-0.55, 0, 1.75), (0.8, 1.5, 0.75), P)
    g.lathe([(br + 0.075, -0.17), (br + 0.075, -0.13)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    # chimney with a copper cap, a tall brass dome, brass safety valves, a whistle
    g.lathe([(0.3, bz + 0.6), (0.21, bz + 0.78), (0.19, bz + 1.35), (0.205, bz + 1.45)], "vh_black", axis="z", center=(3.0, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.205, bz + 1.45), (0.26, bz + 1.56), (0.26, bz + 1.64), (0.17, bz + 1.65), (0.0, bz + 1.65)], "vh_copper", axis="z", center=(3.0, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.46, bz + 0.5), (0.46, bz + 0.66), (0.42, bz + 0.8), (0.37, bz + 0.95), (0.29, bz + 1.08), (0.17, bz + 1.15), (0.0, bz + 1.18)],
            "vh_brass", axis="z", center=(1.25, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.28, bz + 0.62), (0.24, bz + 0.78), (0.12, bz + 0.84), (0.09, bz + 1.08), (0.12, bz + 1.1), (0.0, bz + 1.12)],
            "vh_brass", axis="z", center=(-0.55, 0, 0), n=16, cap0=False, cap1=False)
    g.cylinder((-0.85, -0.25, bz + 0.7), (-0.85, -0.25, bz + 1.18), 0.035, "vh_brass", n=8)
    # cab: front spectacle plate, sides with a cut-out, a roof with rain strips, the back open to the tender
    cx0, cx1 = -1.85, -0.95
    zt = 3.38
    g.box((cx1 - 0.03, 0, (zf + zt) / 2), (0.06, 2.5, zt - zf), P)
    for y in (-0.78, 0.78):
        for rr, d, slot in ((0.2, 0.025, "vh_brass"), (0.16, 0.026, "vh_window")):
            g.lathe([(rr, 0.0), (rr, d)], slot, axis="x", center=(cx1, y, 2.98), n=16, cap0=False, cap1=True)
    for s in (-1, 1):
        y = s * 1.23
        g.box(((cx0 + cx1) / 2, y, (zf + 2.3) / 2), (cx1 - cx0, 0.05, 2.3 - zf), P)
        g.box((cx1 - 0.15, y, (2.3 + zt) / 2), (0.3, 0.05, zt - 2.3), P)
        g.box((cx0 + 0.08, y, (2.3 + zt) / 2), (0.16, 0.05, zt - 2.3), P)
        g.box(((cx0 + cx1) / 2, y + s * 0.03, 2.31), (cx1 - cx0, 0.03, 0.05), "vh_wood")
        lining(g, cx0 + 0.06, cx1 - 0.06, zf + 0.08, 2.2, y, side=s)
        g.cylinder((cx0 + 0.25, y + s * 0.04, zf + 0.1), (cx0 + 0.25, y + s * 0.04, 2.55), 0.016, "vh_brass", n=6)
        g.box(((cx0 + cx1) / 2 + 0.05, y + s * 0.03, 1.85), (0.46, 0.012, 0.22), "vh_brass")              # number plate
        g.box(((cx0 + cx1) / 2 + 0.05, y + s * 0.037, 1.85), (0.38, 0.004, 0.14), "vh_red")
        g.box((cx0 + 0.25, s * 1.18, 0.95), (0.32, 0.18, 0.03), "vh_black")              # steps
        g.box((cx0 + 0.25, s * 1.18, 0.6), (0.32, 0.18, 0.03), "vh_black")
        g.box((cx0 + 0.25, s * 1.26, 0.92), (0.03, 0.03, 0.7), "vh_black")
        # the reversing rod along the right side, from the cab to the front
        if s < 0:
            g.box((0.9, y + s * 0.02, zf + 0.35), (3.6, 0.03, 0.04), "vh_iron")
    roof(g, cx0 - 0.25, cx1 + 0.06, 2.62, 0.3, 0.05, zt + 0.3, "vh_black")
    for s in (-1, 1):
        g.box(((cx0 + cx1) / 2 - 0.1, s * 1.0, zt + 0.24), (cx1 - cx0 + 0.3, 0.03, 0.03), "vh_black")
    g.box((-1.2, 0, 2.15), (0.4, 1.4, 1.5), "vh_black")              # backhead, seen through the cab openings
    g.box(((cx0 + cx1) / 2, 0, zf + 0.02), (cx1 - cx0, 2.4, 0.04), "vh_wood")
    # the tender: frames, tank with a flared top, coal, tool boxes, water filler, handrails
    tx0, tx1 = -3.72, -1.98
    for y in (-0.95, 0.95):
        g.box(((tx0 + tx1) / 2, y, 0.8), (tx1 - tx0 + 0.1, 0.08, 0.45), "vh_black")
    g.box(((tx0 + tx1) / 2, 0, 1.12), (tx1 - tx0 + 0.1, 2.36, 0.08), "vh_black")
    buffers(g, -3.75, -1, beam_slot="vh_red", beam=(0.14, 2.4, 0.42))
    axle_guards(g, TENDER_AXLES, z_top=1.05, half=0.98, wheel_r=WAGON_WHEEL_R)
    zt0, zt1 = 1.16, 2.45
    g.box(((tx0 + tx1) / 2, 0, (zt0 + zt1) / 2), (tx1 - tx0, 2.3, zt1 - zt0), P)
    for s in (-1, 1):
        # the flare: an outward-leaning coping
        a = [(tx0, s * 1.15, zt1), (tx1, s * 1.15, zt1), (tx1, s * 1.27, zt1 + 0.22), (tx0, s * 1.27, zt1 + 0.22)]
        g.poly(a[::-1] if s > 0 else a, P)
        b = [(tx0, s * 1.13, zt1), (tx1, s * 1.13, zt1), (tx1, s * 1.25, zt1 + 0.22), (tx0, s * 1.25, zt1 + 0.22)]
        g.poly(b if s > 0 else b[::-1], "vh_black")
        g.cylinder((tx0, s * 1.27, zt1 + 0.22), (tx1, s * 1.27, zt1 + 0.22), 0.02, "vh_black", n=6)
        lining(g, tx0 + 0.1, tx1 - 0.1, zt0 + 0.1, zt1 - 0.1, s * 1.15, side=s)
        g.cylinder((tx0 + 0.06, s * 1.19, zt0 + 0.1), (tx0 + 0.06, s * 1.19, zt1 + 0.1), 0.016, "vh_brass", n=6)
        g.cylinder((tx1 - 0.06, s * 1.19, zt0 + 0.1), (tx1 - 0.06, s * 1.19, zt1 + 0.1), 0.016, "vh_brass", n=6)
        g.box((tx0 + 0.2, s * 1.18, 0.95), (0.3, 0.16, 0.03), "vh_black")
    # the back plate with its flare, the coal space and the water filler at the back
    g.box((tx0 + 0.02, 0, zt1 + 0.12), (0.04, 2.3, 0.24), P)
    coal_heap(g, tx0 + 0.45, tx1, -1.12, 1.12, zt1, 0.42, seed=8, nx=12, ny=12)
    g.box((tx0 + 0.22, 0, zt1 + 0.05), (0.4, 2.2, 0.1), "vh_black")
    g.cylinder((tx0 + 0.22, 0.5, zt1 + 0.1), (tx0 + 0.22, 0.5, zt1 + 0.24), 0.16, "vh_black", n=14)
    for y in (-0.75, 0.75):
        g.box((tx1 - 0.05, y, zt1 + 0.12), (0.12, 0.5, 0.24), "vh_black")              # tool boxes at the front
    g.box((tx0 + 0.08, 0.0, zf + 0.12), (0.16, 0.2, 0.24), "vh_black")                  # tail lamp
    g.box((tx0 - 0.0, 0.0, zf + 0.12), (0.01, 0.12, 0.12), "vh_red")
    # the fall plate and the gap between engine and tender
    g.box((-1.92, 0, zf + 0.01), (0.2, 1.4, 0.03), "vh_iron")
    return g


# ------------------------------------------------------------------ the covered van

def covered_van():
    """A four-wheel covered goods van: vertical planking in outside framing with diagonal braces, sliding doors on
    each side, an arched roof, end vents."""
    g = C.Geo()
    P = "van_paint"
    rng = np.random.default_rng(17)
    for y in (-1.0, 1.0):
        g.box((0, y, 0.72), (6.9, 0.12, 0.3), "vh_black")
    for x in (-1.0, 0.0, 1.0):
        g.box((x, 0, 0.72), (0.1, 1.9, 0.22), "vh_black")
    buffers(g, 3.45, 1, beam_slot="vh_black", beam=(0.15, 2.45, 0.36))
    buffers(g, -3.45, -1, beam_slot="vh_black", beam=(0.15, 2.45, 0.36))
    axle_guards(g, WAGON_AXLES, z_top=0.6, half=0.95, wheel_r=WAGON_WHEEL_R)
    # brake gear: lever along one side, V-hangers, blocks
    g.box((0.4, -1.12, 0.62), (2.2, 0.03, 0.06), "vh_iron")
    for x in WAGON_AXLES:
        for y in (-0.8, 0.8):
            g.box((x + (0.5 if x < 0 else -0.5), y, WAGON_WHEEL_R), (0.08, 0.1, 0.3), "vh_wood")
    hx, hy = 3.3, 1.2
    zb, zt = 0.88, 2.72
    g.box((0, 0, (zb + zt) / 2), (2 * hx, 2 * hy, zt - zb), P, col=(0.96, 0.96, 0.96))
    # planks: vertical boards on the sides and ends, each its own tone
    n = 44
    for s in (-1, 1):
        for k in range(n):
            x = -hx + (k + 0.5) * 2 * hx / n
            g.box((x, s * (hy + 0.01), (zb + zt) / 2), (2 * hx / n - 0.012, 0.02, zt - zb - 0.02), P, col=tone_v(rng), bottom=False)
    for sx in (-1, 1):
        for k in range(16):
            y = -hy + (k + 0.5) * 2 * hy / 16
            g.box((sx * (hx + 0.01), y, (zb + zt) / 2 - 0.1), (0.02, 2 * hy / 16 - 0.012, zt - zb - 0.2), P, col=tone_v(rng), bottom=False)
    # outside framing: corner posts, middle posts, top and bottom rails, diagonal braces (in the body colour, darker)
    F = (0.78, 0.78, 0.78)
    for s in (-1, 1):
        y = s * (hy + 0.04)
        for x in (-hx + 0.05, -1.6, -0.75, 0.75, 1.6, hx - 0.05):
            g.box((x, y, (zb + zt) / 2), (0.1, 0.05, zt - zb), P, col=F)
        g.box((0, y, zb + 0.06), (2 * hx, 0.05, 0.12), P, col=F)
        g.box((0, y, zt - 0.05), (2 * hx, 0.05, 0.1), P, col=F)
        for x0, x1 in ((-hx + 0.1, -1.65), (1.65, hx - 0.1)):
            d = np.array([x1 - x0, 0, zt - zb - 0.25])
            ln = float(np.linalg.norm(d))
            pitch = math.atan2(d[2], d[0]) * (1 if x0 < 0 else -1)
            mid = np.array([(x0 + x1) / 2, y, (zb + zt) / 2])
            xf = lambda q, mid=mid, pitch=pitch: mid + np.array([q[0] * math.cos(pitch) - q[2] * math.sin(pitch), q[1], q[0] * math.sin(pitch) + q[2] * math.cos(pitch)])
            g.box((0, 0, 0), (ln, 0.05, 0.1), P, col=F, xf=xf)
        # the sliding door: a planked leaf proud of the side, its top rail and hangers, a handle and a label board
        yd = s * (hy + 0.09)
        g.box((0.0, yd, (zb + zt) / 2 + 0.02), (1.5, 0.05, zt - zb - 0.12), P, col=(0.9, 0.9, 0.9))
        for k in range(1, 8):
            g.box((-0.75 + k * 1.5 / 8, yd + s * 0.026, (zb + zt) / 2 + 0.02), (0.012, 0.004, zt - zb - 0.14), "vh_black")
        g.box((0.0, yd + s * 0.03, zb + 0.95), (1.5, 0.03, 0.08), P, col=F)
        bar_d = np.array([1.4, 0, zt - zb - 0.3])
        g.box((0.0, s * (hy + 0.13), zt - 0.02), (3.4, 0.04, 0.05), "vh_iron")              # door rail
        g.box((0.0, s * (hy + 0.13), zb + 0.02), (3.4, 0.04, 0.04), "vh_iron")
        g.box((0.6, yd + s * 0.04, zb + 0.95), (0.05, 0.04, 0.2), "vh_iron")
        g.box((-1.2, y + s * 0.02, zb + 1.3), (0.4, 0.02, 0.25), "vh_black")
    # ends: vents near the top, a grab rail
    for sx in (-1, 1):
        g.box((sx * (hx + 0.03), 0, zt - 0.25), (0.02, 1.4, 0.18), "vh_black")
        for k in range(5):
            g.box((sx * (hx + 0.04), -0.56 + k * 0.28, zt - 0.25), (0.02, 0.2, 0.025), P)
        g.box((sx * (hx + 0.05), 0.85, zb + 0.9), (0.03, 0.03, 0.8), "vh_iron")
    roof(g, -hx - 0.12, hx + 0.12, 2.6, 0.32, 0.05, zt + 0.32, "vh_roof")
    for k in range(13):                   # roof ribs (the carlines' cover strips)
        xr = -hx + 0.05 + k * (2 * hx - 0.1) / 12
        roof(g, xr - 0.03, xr + 0.03, 2.64, 0.325, 0.03, zt + 0.345, "vh_iron")
    g.box((1.1, 0, zt + 0.655), (0.75, 0.62, 0.07), "vh_roof", col=(0.85, 0.85, 0.85))     # a roof hatch
    g.box((1.1, 0, zt + 0.695), (0.81, 0.68, 0.025), "vh_iron")
    return g


def tone_v(rng):
    t = float(rng.uniform(0.9, 1.04))
    return (t, t, t)


# ------------------------------------------------------------------ export and review

def check_size(g, name):
    v = np.array(g.v)
    lo, hi = v.min(0), v.max(0)
    size = hi - lo
    print(f"SIZE {name}: length {size[0]:.3f} width {size[1]:.3f} height {hi[2]:.3f}")
    assert size[0] <= 8.001 and size[1] <= 2.8 and hi[2] <= 4.0, f"{name} breaks the size rule"


def export_all(only=None):
    meta_common = {"origin": "the middle of the vehicle on the rail top (0.535 m above the formation); +X front", "length_over_buffers_m": 8.0}
    for name, g, extra in (("veh_tank_engine", tank_engine(), {"axles_x": ENGINE_AXLES, "wheel_radius": ENGINE_WHEEL_R, "wheelset": "veh_wheelset_engine",
                                                                 "rods": {"mesh": "veh_tank_rod", "side_y": 1.0, "crank_radius": CRANK_R,
                                                                          "crank_at_rest_deg": {"+Y": 90, "-Y": 0},
                                                                          "place": "for wheel turn t about +Y (Blender): (R sin(a0 + t), +-1.0, wheel_radius + R cos(a0 + t)); the -Y rod is the same mesh turned 180 degrees about Z"}}),
                           ("veh_wagon_coal", open_wagon(True), {"axles_x": WAGON_AXLES, "wheel_radius": WAGON_WHEEL_R, "wheelset": "veh_wheelset_small"}),
                           ("veh_wagon_empty", open_wagon(False), {"axles_x": WAGON_AXLES, "wheel_radius": WAGON_WHEEL_R, "wheelset": "veh_wheelset_small"}),
                           ("veh_wagon_tarp", open_wagon("tarp"), {"axles_x": WAGON_AXLES, "wheel_radius": WAGON_WHEEL_R, "wheelset": "veh_wheelset_small"}),
                           ("veh_wagon_timber", open_wagon("timber"), {"axles_x": WAGON_AXLES, "wheel_radius": WAGON_WHEEL_R, "wheelset": "veh_wheelset_small"}),
                           ("veh_wagon_crates", open_wagon("crates"), {"axles_x": WAGON_AXLES, "wheel_radius": WAGON_WHEEL_R, "wheelset": "veh_wheelset_small"}),
                           ("veh_coach", coach(), {"axles_x": COACH_AXLES, "wheel_radius": COACH_WHEEL_R, "wheelset": "veh_wheelset_coach"}),
                           ("veh_tender_engine", tender_engine(), {"axles_x": TENDER_ENGINE_AXLES + TENDER_AXLES,
                                                                   "wheelsets": [{"mesh": "veh_wheelset_engine", "x": x, "radius": ENGINE_WHEEL_R} for x in TENDER_ENGINE_AXLES]
                                                                   + [{"mesh": "veh_wheelset_small", "x": x, "radius": WAGON_WHEEL_R} for x in TENDER_AXLES],
                                                                   "rods": {"mesh": "veh_tank_rod", "middle_axle_x": TENDER_ENGINE_AXLES[1], "side_y": 1.0, "crank_radius": CRANK_R,
                                                                            "crank_at_rest_deg": {"+Y": 90, "-Y": 0},
                                                                            "place": "as on the tank engine, moved forward by middle_axle_x"}}),
                           ("veh_covered_van", covered_van(), {"axles_x": WAGON_AXLES, "wheel_radius": WAGON_WHEEL_R, "wheelset": "veh_wheelset_small"})):
        check_size(g, name)
        if only and not name.startswith(only):
            continue
        m = dict(meta_common)
        m.update(extra)
        C.export_asset(g.to_object(name), name, m)
    for name, g, r in (("veh_wheelset_engine", wheelset(ENGINE_WHEEL_R, 14, "eng_paint", counterweight=True), ENGINE_WHEEL_R),
                       ("veh_wheelset_small", wheelset(WAGON_WHEEL_R, 8, "vh_iron"), WAGON_WHEEL_R),
                       ("veh_wheelset_coach", wheelset(COACH_WHEEL_R, 10, "vh_wood"), COACH_WHEEL_R)):
        C.export_asset(g.to_object(name), name, {"origin": "on the axle, the axle along Y; turn about Y", "wheel_radius": r})
    C.export_asset(con_rod().to_object("veh_con_rod"), "veh_con_rod",
                   {"origin": "the big end on the crank pin; along +X to the small end", "length_m": CON_ROD_L, "cylinder_z_m": CYL_Z})
    C.export_asset(crosshead().to_object("veh_crosshead"), "veh_crosshead", {"origin": "the crosshead pin; the piston rod runs +X"})
    C.export_asset(coupling_rod([a for a in ENGINE_AXLES]).to_object("veh_tank_rod"), "veh_tank_rod",
                   {"origin": "on the middle crank pin; place at (crank x + R cos(phase), side y, R + R sin(phase)) in the engine's frame, no rotation"})


WHEELSETS = {"veh_wheelset_engine": (ENGINE_WHEEL_R, 14, "eng_paint", True), "veh_wheelset_small": (WAGON_WHEEL_R, 8, "vh_iron", False),
             "veh_wheelset_coach": (COACH_WHEEL_R, 10, "vh_wood", False)}


def running_gear(kind):
    """[(wheelset, axle x)] and the x of the rods' middle axle (None: no rods) of a vehicle kind."""
    e, sm, co = "veh_wheelset_engine", "veh_wheelset_small", "veh_wheelset_coach"
    return {"veh_tank_engine": ([(e, x) for x in ENGINE_AXLES], 0.0),
            "veh_tender_engine": ([(e, x) for x in TENDER_ENGINE_AXLES] + [(sm, x) for x in TENDER_AXLES], TENDER_ENGINE_AXLES[1]),
            "veh_wagon_coal": ([(sm, x) for x in WAGON_AXLES], None), "veh_wagon_empty": ([(sm, x) for x in WAGON_AXLES], None),
            "veh_covered_van": ([(sm, x) for x in WAGON_AXLES], None), "veh_coach": ([(co, x) for x in COACH_AXLES], None)}[kind]


def assemble(kind, x, y, yaw, phase=0.0):
    """A vehicle placed in a review scene: its body plus wheelsets (and rods), as the game would."""
    import bpy
    builders = {"veh_tank_engine": tank_engine, "veh_tender_engine": tender_engine, "veh_wagon_coal": lambda: open_wagon(True),
                "veh_wagon_empty": lambda: open_wagon(False), "veh_coach": coach, "veh_covered_van": covered_van}
    cache = assemble.__dict__.setdefault("cache", {})
    if kind not in cache:
        cache[kind] = builders[kind]().to_object("_" + kind).data
    gear, rod_x = running_gear(kind)
    obs = []
    body = bpy.data.objects.new(kind, cache[kind])
    obs.append(body)
    for ws, ax in gear:
        if ws not in cache:
            cache[ws] = wheelset(*WHEELSETS[ws]).to_object("_" + ws).data
        r = WHEELSETS[ws][0]
        w = bpy.data.objects.new(ws, cache[ws])
        w.parent = body
        w.location = (ax, 0, r)
        w.rotation_euler = (0, phase * ENGINE_WHEEL_R / r, 0)
        obs.append(w)
    if rod_x is not None:
        if "rod" not in cache:
            cache["rod"] = coupling_rod(ENGINE_AXLES).to_object("_rod").data
        for side in (1, -1):
            rd = bpy.data.objects.new("rod", cache["rod"])
            rd.parent = body
            a = CRANK_A0[side] + phase
            rd.location = (rod_x + CRANK_R * math.sin(a), side * 1.0, ENGINE_WHEEL_R + CRANK_R * math.cos(a))
            rd.rotation_euler = (0, 0, 0 if side > 0 else math.pi)
            obs.append(rd)
    body.location = (x, y, 0)
    body.rotation_euler = (0, 0, yaw)
    for o in obs:
        bpy.context.scene.collection.objects.link(o)
    for k, v in ((o.name, o) for o in bpy.data.objects if o.name.startswith("_")):
        v.hide_render = True
    return body


def review():
    """The train on a ground of tiles, from the game camera, close and middle distance."""
    import review as R
    C.clear_scene()
    R.ground(-3, -2, 6, 5, lambda px, py: 0)
    track_parts = R.layout([[(-3, .5), (-2, .5), (-1, .5), (0, .5), (1, .5), (2, .5), (3, .5)]], lambda px, py: 0)
    R.place(track_parts)
    rail_top = 0.535
    order = ["veh_tender_engine", "veh_covered_van", "veh_wagon_coal", "veh_covered_van", "veh_tank_engine", "veh_coach", "veh_coach"]
    for i, k in enumerate(order):
        b = assemble(k, 12.0 - 8.0 * i, 8.0, 0.0, phase=0.6)
        b.location.z = rail_top
    C.review_world()
    out = os.path.join(C.OUT, "train")
    for name, tgt, w, yaw in (("train_close", (-4.0, 8.0, 1.5), 40.0, -30.0), ("tender_engine_close", (12.0, 8.0, 1.6), 11.0, -55.0),
                              ("tank_engine_close", (-20.0, 8.0, 1.6), 11.0, -40.0), ("van_close", (4.0, 8.0, 1.5), 11.0, 150.0),
                              ("train_mid", (-8.0, 8.0, 1.5), 90.0, -30.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=128, label="r1b-art")

if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for a in argv:
        if a.startswith("export="):        # a folder of one's own (C:/ttd/export is read by every checkout's import)
            C.EXPORT = os.path.join(a.split("=", 1)[1], "tiles")
    C.clear_scene()
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
