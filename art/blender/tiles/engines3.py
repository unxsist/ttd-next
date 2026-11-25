"""The third age's rolling stock (step 4a, the notes of step 4a-third-age sections 5 and 15, decision 17.2; contract in
the notes of step 4a): the Wagtail (a small hood diesel), the Swift and the Godwit (each a twin unit: two short
bodies of half a tile, each with one cab at its outer end, close-coupled by a concertina gangway; one mesh per engine,
the rear half the same mesh turned round), their bogies and wheelsets, the tank wagon and the cement hopper.

Every vehicle stays 8 m over buffers, 2.8 m wide, 4.0 m high at most; origin the middle of the vehicle on the rail top,
+X front (for a half: +X its cab's end). Bogies are their own meshes with their origin at the bogie's centre on the rail
top; the wheels are wheelsets as every vehicle's (origin on the axle). Our own designs: no real class, livery or emblem.

Usage: bl.sh <label> art/blender/tiles/engines3.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import vehicles as VH  # noqa: E402
import town as TW  # noqa: E402

C.PALETTE.update({
    "vh_roof3": ((0.66, 0.67, 0.66), 0.6, 0.0),        # the diesels' pale grey roofs and the Godwit's lower band
    "vh_grille": ((0.14, 0.15, 0.16), 0.6, 0.0),       # grilles and louvres: dark slats
    "vh_bellows": ((0.12, 0.12, 0.12), 0.85, 0.0),     # the gangway's concertina
    "vh_tank": ((0.62, 0.64, 0.66), 0.42, 0.12),       # the tank wagon's silver-grey tank
    "vh_hopper": ((0.58, 0.59, 0.58), 0.75, 0.0),      # the cement hopper: mid grey, so the powder reads
})
P = "eng_paint"
TOP = 3.98
BOGIE_R = 0.5          # veh_wheelset_diesel
BOGIE_R_L = 0.56       # veh_wheelset_diesel_l (the Godwit's larger wheels)
TANK_R, TANK_ZC = 1.05, 2.15
HOPPER_TOP = 3.62


def check_size(g, name, half=False):
    v = np.array(g.v)
    lo, hi = v.min(0), v.max(0)
    size = hi - lo
    print(f"SIZE {name}: x {lo[0]:.3f}..{hi[0]:.3f} width {size[1]:.3f} height {hi[2]:.3f}")
    assert lo[0] >= -4.001 and hi[0] <= 4.001 and size[1] <= 2.801 and hi[2] <= 4.001, f"{name} breaks the size rule"


def prism_x(g, x0, x1, sec, slot, col=(1, 1, 1), caps=True):
    """A body along X from a section (y, z) points counter-clockwise seen from +X."""
    lo = [np.array([x0, y, z]) for y, z in sec]
    hi = [np.array([x1, y, z]) for y, z in sec]
    g.prism(lo, hi, slot, col=col, cap_lo=caps, cap_hi=caps)


def rounded_section(hw, z0, z1, rr, n=6):
    """A box section with rounded top corners of radius rr (counter-clockwise from the bottom right)."""
    pts = [(hw, z0), (hw, z1 - rr)]
    for k in range(1, n):
        a = math.pi / 2 * k / n
        pts.append((hw - rr + rr * math.cos(a), z1 - rr + rr * math.sin(a)))
    pts.append((hw - rr, z1))
    pts.append((-hw + rr, z1))
    for k in range(1, n):
        a = math.pi / 2 + math.pi / 2 * k / n
        pts.append((-hw + rr + rr * math.cos(a), z1 - rr + rr * math.sin(a)))
    pts.append((-hw, z1 - rr))
    pts.append((-hw, z0))
    return pts


def grille(g, x0, x1, z0, z1, y, side, slats=None):
    """Louvres on a body side at y: a dark panel with pale slats across it."""
    g.box(((x0 + x1) / 2, y + side * 0.006, (z0 + z1) / 2), (x1 - x0, 0.012, z1 - z0), "vh_grille")
    n = slats or max(3, int((z1 - z0) / 0.09))
    for k in range(n):
        z = z0 + (z1 - z0) * (k + 0.5) / n
        g.box(((x0 + x1) / 2, y + side * 0.014, z), (x1 - x0 - 0.04, 0.012, 0.025), P, col=(0.7, 0.7, 0.7))


def window(g, x0, x1, z0, z1, y, side):
    g.box(((x0 + x1) / 2, y + side * 0.008, (z0 + z1) / 2), (x1 - x0 + 0.06, 0.012, z1 - z0 + 0.06), "vh_roof3")
    g.box(((x0 + x1) / 2, y + side * 0.014, (z0 + z1) / 2), (x1 - x0, 0.012, z1 - z0), "vh_window")


def handrail(g, x0, x1, y, z, h=0.9, step=0.9):
    for x in np.arange(x0, x1 + 0.01, step):
        g.box((x, y, z + h / 2), (0.035, 0.035, h), "vh_cream")
    g.cylinder((x0, y, z + h), (x1, y, z + h), 0.022, "vh_cream", n=6)
    g.cylinder((x0, y, z + h * 0.5), (x1, y, z + h * 0.5), 0.018, "vh_cream", n=6)


def headlamp(g, x, y, z, sign=1):
    g.cylinder((x, y, z), (x + sign * 0.06, y, z), 0.11, "vh_roof3", n=12)
    g.cylinder((x + sign * 0.06, y, z), (x + sign * 0.07, y, z), 0.085, "vh_lamp", n=12)


def underframe(g, x0, x1, z=1.15, w=2.66):
    g.box(((x0 + x1) / 2, 0, z), (x1 - x0, w, 0.24), "vh_black")
    for y in (-w / 2 + 0.06, w / 2 - 0.06):
        g.box(((x0 + x1) / 2, y, z - 0.1), (x1 - x0, 0.1, 0.32), "vh_black")


def end_beam(g, x, sign, z=1.05, buffers=True):
    """A buffer beam with buffers and a coupling at an outer end (sign +1: +X)."""
    if buffers:
        VH.buffers(g, x, sign, z=z, beam_slot="vh_black", beam=(0.14, 2.6, 0.48))
    for y in (-0.5, 0.5):                                   # hoses
        g.cylinder((x + sign * 0.05, y, z - 0.25), (x + sign * 0.12, y, z - 0.55), 0.035, "vh_bellows", n=6)


# ================================================================== the Wagtail (a small hood diesel, 8 m)

WT_BOGIES = (2.05, -2.05)
WT_AXLES = (-1.0, 1.0)
WT_EXHAUST = (2.45, 0.0, 2.95)


def wagtail():
    g = C.Geo()
    zf = 1.32                                    # the walkway's top
    underframe(g, -3.7, 3.7)
    g.box((0, 0, zf - 0.04), (7.4, 2.76, 0.08), "vh_black")                       # the walkway
    g.box((0, -1.36, zf - 0.14), (7.4, 0.04, 0.22), P)                          # its valance in the body colour
    g.box((0, 1.36, zf - 0.14), (7.4, 0.04, 0.22), P)
    g.box((0, -1.38, zf - 0.2), (7.4, 0.012, 0.04), "vh_cream")
    g.box((0, 1.38, zf - 0.2), (7.4, 0.012, 0.04), "vh_cream")
    end_beam(g, 3.78, 1)
    end_beam(g, -3.78, -1)
    # the long bonnet to +X: rounded top edges, louvres, a cream band, the radiator at the front, a lamp
    bx0, bx1, bh = 0.3, 3.55, 2.62
    sec = rounded_section(0.92, zf, bh, 0.22)
    prism_x(g, bx0, bx1, sec, P)
    for s in (-1, 1):
        for (a, b) in ((0.6, 1.5), (1.8, 2.7)):
            grille(g, a, b, zf + 0.35, bh - 0.35, s * 0.92, s)
        g.box(((bx0 + bx1) / 2, s * 0.926, 2.05), (bx1 - bx0, 0.012, 0.06), "vh_cream")
    g.box((bx1 + 0.006, 0, (zf + bh) / 2 + 0.1), (0.012, 1.3, bh - zf - 0.5), "vh_grille")
    for k in range(7):
        g.box((bx1 + 0.014, 0, zf + 0.35 + k * 0.12), (0.012, 1.24, 0.03), P, col=(0.7, 0.7, 0.7))
    headlamp(g, bx1, 0.0, bh - 0.12)
    for y in (-0.6, 0.6):
        headlamp(g, bx1 + 0.05, y, zf + 0.25)
    g.lathe([(0.12, bh - 0.02), (0.1, WT_EXHAUST[2] - 0.05), (0.13, WT_EXHAUST[2])], "vh_black", axis="z", center=(WT_EXHAUST[0], 0, 0), n=10, cap0=False, cap1=False)
    g.box((1.3, 0, bh + 0.05), (1.0, 0.7, 0.1), "vh_grille")                     # a fan hatch on the bonnet's top
    # the tall cab near the rear, windows all round, a pale grey roof that overhangs a little
    cx0, cx1, ch = -2.35, 0.3, 3.62
    prism_x(g, cx0, cx1, rounded_section(1.28, zf, ch - 0.2, 0.12), P)
    for s in (-1, 1):
        y = s * 1.28
        window(g, cx0 + 0.25, cx0 + 1.1, 2.45, 3.15, y, s)
        window(g, cx0 + 1.4, cx1 - 0.25, 2.45, 3.15, y, s)
        g.box(((cx0 + cx1) / 2, y + s * 0.006, 2.2), (cx1 - cx0, 0.012, 0.06), "vh_cream")
        g.box((cx0 + 1.25, y + s * 0.006, 1.85), (0.75, 0.012, 1.0), P, col=(0.8, 0.8, 0.8))        # the door
    for (x, sg) in ((cx1, 1), (cx0, -1)):
        for y in (-0.62, 0.62):
            g.box((x + sg * 0.008, y, 2.85), (0.012, 0.95, 0.75), "vh_roof3")
            g.box((x + sg * 0.014, y, 2.85), (0.012, 0.85, 0.65), "vh_window")
    VH.roof(g, cx0 - 0.12, cx1 + 0.12, 2.74, 0.2, 0.07, ch, "vh_roof3")
    g.box(((cx0 + cx1) / 2, 0, ch + 0.06), (0.5, 0.4, 0.12), "vh_roof3")       # the horn's housing
    # the short rear bonnet
    prism_x(g, -3.55, cx0, rounded_section(0.92, zf, 2.35, 0.2), P)
    for s in (-1, 1):
        grille(g, -3.3, -2.6, zf + 0.3, 2.0, s * 0.92, s)
    headlamp(g, -3.55, 0.0, 2.2, -1)
    for y in (-0.6, 0.6):
        headlamp(g, -3.6, y, zf + 0.25, -1)
    # handrails along the walkways and at the ends, steps
    for s in (-1, 1):
        handrail(g, bx0 + 0.2, bx1, s * 1.28, zf)
        handrail(g, -3.55, cx0 - 0.1, s * 1.28, zf)
        for x in (3.5, -3.5):
            g.box((x, s * 1.3, 0.85), (0.4, 0.2, 0.03), "vh_black")
            g.box((x, s * 1.3, 0.55), (0.4, 0.2, 0.03), "vh_black")
    # under the frame: the fuel tank and battery box between the bogies
    g.box((0.0, 0, 0.75), (1.6, 2.0, 0.55), "vh_black")
    return g


# ================================================================== the twin units' halves

SW_BOGIE = 0.9
SW_AXLES = (-1.65, 0.0, 1.65)
SW_EXHAUST = (-0.6, 0.0, 3.95)
GW_BOGIE = 0.9
GW_AXLES = (-1.7, 0.0, 1.7)
GW_EXHAUST = (-0.2, 0.0, 3.98)


def gangway(g, x, sign=-1):
    """The inner end's half of the concertina gangway: black folds standing out to x + sign * 0.05 (the other half's
    meets it), a pale frame round the door in the bulkhead."""
    for k in range(4):
        xa = x + sign * (k * 0.012)
        g.box((xa + sign * 0.006, 0, 2.3), (0.012, 1.25 - (k % 2) * 0.06, 2.0 - (k % 2) * 0.06), "vh_bellows")
    g.box((x - sign * 0.02, 0, 2.3), (0.03, 1.4, 2.15), "vh_roof3")


def swift_half():
    """Half of a long boxy mainline diesel: a rounded cab at +X with two windscreens and a headlamp, side windows and
    grilles toward the inner end, a cream waist band, a pale grey roof; the inner end a plain bulkhead with the gangway."""
    g = C.Geo()
    z0, zs, zr = 1.18, 3.28, 3.95
    hw = 1.38
    underframe(g, -3.95, 3.75, z=1.12, w=2.7)
    end_beam(g, 3.78, 1)
    # the body: straight sides, a curved roof; at +X the cab's nose rounds in plan and leans back
    sec = [(hw, z0), (hw, zs)] + [(hw * math.cos(a) * 0.98, zs + (zr - zs) * math.sin(a)) for a in np.linspace(0.25, math.pi - 0.25, 9)] + [(-hw, zs), (-hw, z0)]
    prism_x(g, -3.95, 2.6, sec, P, caps=False)
    # the nose: sections shrinking in width and leaning back towards the front
    xs = [2.6, 3.0, 3.35, 3.6, 3.78]
    for xa, xb in zip(xs[:-1], xs[1:]):
        fa = 1.0 - ((xa - 2.6) / 1.18) ** 2 * 0.28
        fb = 1.0 - ((xb - 2.6) / 1.18) ** 2 * 0.28
        ta = ((xa - 2.6) / 1.18) ** 1.5 * 0.35
        tb = ((xb - 2.6) / 1.18) ** 1.5 * 0.35
        sa = [(y * fa, z0 + (z - z0) * (1 - ta * (z - z0) / (zr - z0))) for y, z in sec]
        sb = [(y * fb, z0 + (z - z0) * (1 - tb * (z - z0) / (zr - z0))) for y, z in sec]
        lo = [np.array([xa, y, z]) for y, z in sa]
        hi = [np.array([xb, y, z]) for y, z in sb]
        g.prism(lo, hi, P, cap_lo=False, cap_hi=(xb == xs[-1]))
    # the cab's windscreens: two, laid on the nose's sloping top just proud of it (seen from the camera and from above);
    # a pale grey frame round them, a cream panel under them
    def nose_top(x, y):
        t = ((x - 2.6) / 1.18) ** 1.5 * 0.35
        f = 1.0 - ((x - 2.6) / 1.18) ** 2 * 0.28
        yy = min(abs(y) / f, hw * 0.98)
        a = math.acos(min(1.0, yy / (hw * 0.98)))
        zsec = zs + (zr - zs) * math.sin(a) if a > 0.25 else zs + (zr - zs) * math.sin(0.25) * (1 - (yy - hw * 0.98 * math.cos(0.25)) / (hw * 0.02 + 1e-6))
        return z0 + (zsec - z0) * (1 - t * (zsec - z0) / (zr - z0))
    for (ya, yb) in ((-0.95, -0.12), (0.12, 0.95)):
        xa, xb = 3.36, 3.7
        for slot, inset, lift in (("vh_roof3", 0.0, 0.02), ("vh_window", 0.06, 0.035)):
            q = [(xa + inset, ya + inset, nose_top(xa + inset, ya + inset) + lift), (xa + inset, yb - inset, nose_top(xa + inset, yb - inset) + lift),
                 (xb - inset, yb - inset, nose_top(xb - inset, yb - inset) + lift), (xb - inset, ya + inset, nose_top(xb - inset, ya + inset) + lift)]
            TW.opoly(g, q, slot, np.array([0.6, 0, 1.0]))
    headlamp(g, 3.76, 0.0, 2.05)
    for y in (-0.75, 0.75):
        headlamp(g, 3.8, y, 1.5)
    # the cream waist band all round the sides and the nose, pale grey roof
    for s in (-1, 1):
        g.box((-0.7, s * (hw + 0.006), 2.42), (6.5, 0.012, 0.13), "vh_cream")
        q = [(2.55, s * (hw + 0.006), 2.36), (3.62, s * (hw * 0.75), 2.36), (3.62, s * (hw * 0.75), 2.48), (2.55, s * (hw + 0.006), 2.48)]
        TW.opoly(g, q, "vh_cream", np.array([0.3, s, 0.0]))
    roof = [(hw * math.cos(a) * 0.99, zs + (zr - zs) * math.sin(a) + 0.01) for a in np.linspace(0.25, math.pi - 0.25, 9)]
    for (ya, za), (yb, zb) in zip(roof[:-1], roof[1:]):
        TW.opoly(g, [(-3.95, ya, za), (2.6, ya, za), (2.6, yb, zb), (-3.95, yb, zb)], "vh_roof3", np.array([0, (ya + yb) / 2, (za + zb) / 2 - zs]))
    # the sides: the cab door and window at the front, a row of windows, grilles toward the inner end
    for s in (-1, 1):
        y = s * hw
        window(g, 2.05, 2.5, 2.6, 3.1, y, s)
        g.box((1.7, y + s * 0.006, 2.1), (0.6, 0.012, 1.7), P, col=(0.82, 0.82, 0.82))
        for x in (0.6, 0.0, -0.6):
            window(g, x - 0.22, x + 0.22, 2.62, 3.05, y, s)
        for (a, b) in ((-3.5, -2.35), (-2.15, -1.0)):
            grille(g, a, b, 2.58, 3.15, y, s)
        g.box((-0.6, y + s * 0.01, 1.7), (6.4, 0.012, 0.05), P, col=(0.7, 0.7, 0.7))
    for x in (-2.8, -1.4):                                         # roof fittings: exhaust and a fan
        g.box((x, 0, zr + 0.01), (0.8, 0.7, 0.05), "vh_grille")
    g.box((SW_EXHAUST[0], 0, zr - 0.02), (0.45, 0.25, 0.08), "vh_black")
    # the inner end: a plain bulkhead and the gangway
    gangway(g, -3.95)
    # under the frame: fuel tank and battery boxes ahead of and behind the bogie
    g.box((-2.6, 0, 0.78), (2.0, 2.0, 0.55), "vh_black")
    g.box((3.0, 0, 0.82), (0.6, 2.2, 0.4), "vh_black")
    return g


def godwit_half():
    """Half of a heavier, squarer diesel: a flat-fronted cab, big side grilles, two roof fans; maroon with a pale grey
    lower band and roof; taller and squarer than the Swift."""
    g = C.Geo()
    z0, zs, zr = 1.16, 3.55, 3.97
    hw = 1.37
    underframe(g, -3.95, 3.8, z=1.1, w=2.72)
    end_beam(g, 3.78, 1)
    sec = [(hw, z0), (hw, zs), (hw - 0.25, zr - 0.06), (hw - 0.55, zr), (-hw + 0.55, zr), (-hw + 0.25, zr - 0.06), (-hw, zs), (-hw, z0)]
    prism_x(g, -3.95, 3.55, sec, P, caps=False)
    # the flat front, leaning back a little above the waist; the windscreens; the lamps
    front_lo = [np.array([3.55, y, z]) for y, z in sec]
    front_hi = [np.array([3.78 - 0.18 * max(0.0, (z - 2.5) / (zr - 2.5)), y * 0.99, z]) for y, z in sec]
    g.prism(front_lo, front_hi, P, cap_lo=False, cap_hi=True)
    for y in (-0.55, 0.55):
        q = [(3.74, y - 0.45, 2.75), (3.74, y + 0.45, 2.75), (3.64, y + 0.45, 3.35), (3.64, y - 0.45, 3.35)]
        TW.opoly(g, [np.array(p) + np.array([0.02, 0, 0]) for p in q], "vh_window", np.array([1.0, 0, 0.2]))
    g.box((3.8, 0, 2.15), (0.03, 2.4, 0.22), "vh_roof3")                         # a pale grey band across the front
    headlamp(g, 3.8, 0.0, 2.4)
    for y in (-0.85, 0.85):
        headlamp(g, 3.82, y, 1.55)
    # the pale grey lower band and roof, the sides' grilles and windows
    for s in (-1, 1):
        y = s * hw
        g.box((-0.2, y + s * 0.006, 1.42), (7.5, 0.012, 0.5), "vh_roof3")
        window(g, 2.8, 3.3, 2.75, 3.3, y, s)
        g.box((2.3, y + s * 0.006, 2.2), (0.65, 0.012, 1.9), P, col=(0.82, 0.82, 0.82))
        for (a, b) in ((-3.6, -2.3), (-2.1, -0.8), (-0.6, 0.7), (0.9, 1.8)):
            grille(g, a, b, 2.15, 3.3, y, s)
    top = [(hw - 0.25, zr - 0.06), (hw - 0.55, zr), (-hw + 0.55, zr), (-hw + 0.25, zr - 0.06)]
    for (ya, za), (yb, zb) in zip(top[:-1], top[1:]):
        TW.opoly(g, [(-3.95, ya, za + 0.01), (3.55, ya, za + 0.01), (3.55, yb, zb + 0.01), (-3.95, yb, zb + 0.01)], "vh_roof3", np.array([0, (ya + yb) / 2, 1.0]))
    for x in (-2.6, -0.9):                                                    # two roof fans: round grilles in a ring
        g.lathe([(0.62, zr - 0.03), (0.62, zr + 0.0)], "vh_roof3", axis="z", center=(x, 0, 0), n=20, cap0=False, cap1=False)
        g.lathe([(0.0, zr + 0.0), (0.6, zr + 0.0)], "vh_grille", axis="z", center=(x, 0, 0), n=20, cap0=False, cap1=False)
        for k in range(4):
            a = math.pi * k / 4
            bar(g, (x - 0.58 * math.cos(a), -0.58 * math.sin(a), zr + 0.015), (x + 0.58 * math.cos(a), 0.58 * math.sin(a), zr + 0.015), 0.04, 0.02, "vh_roof3")
    g.box((GW_EXHAUST[0] + 1.0, 0, zr), (0.5, 0.3, 0.06), "vh_black")
    gangway(g, -3.95)
    g.box((-2.65, 0, 0.75), (2.0, 2.2, 0.6), "vh_black")
    g.box((3.1, 0, 0.8), (0.6, 2.3, 0.45), "vh_black")
    return g


def bar(g, p0, p1, w, h, slot):
    TW.bar(g, p0, p1, w, h, slot)


# ================================================================== bogies and wheelsets

def bogie(axles, r):
    """A bogie frame (no wheels): two side frames with axleboxes and coil springs over each axle, a bolster across,
    brake cylinders. Origin the bogie's centre on the rail top; its wheelsets go at (x + dx, 0, r)."""
    g = C.Geo()
    x0, x1 = min(axles) - r - 0.25, max(axles) + r + 0.25
    for s in (-1, 1):
        y = s * 1.02
        g.box(((x0 + x1) / 2, y, r + 0.1), (x1 - x0, 0.12, 0.26), "vh_black")
        g.box(((x0 + x1) / 2, y, r + 0.3), (x1 - x0 - 0.4, 0.12, 0.1), "vh_black")
        for a in axles:
            g.box((a, y, r), (0.32, 0.18, 0.32), "vh_iron")
            for dx in (-0.22, 0.22):
                g.cylinder((a + dx, y, r + 0.16), (a + dx, y, r + 0.42), 0.08, "vh_iron", n=8)
        for a, b in zip(axles[:-1], axles[1:]):
            g.box(((a + b) / 2, y * 1.06, r - 0.05), (0.28, 0.12, 0.3), "vh_black")
    g.box((0.0, 0, r + 0.32), (0.5, 2.1, 0.22), "vh_black")
    return g


def wheelset_disc(r):
    """A diesel's wheelset: disc wheels (no spokes, no crank), the axle."""
    return VH.wheelset(r, 0, "vh_iron", counterweight=False)


# ================================================================== wagons

def tank_wagon():
    g = C.Geo()
    for y in (-1.0, 1.0):
        g.box((0, y, 0.72), (6.9, 0.12, 0.3), "vh_black")
    VH.buffers(g, 3.45, 1, beam_slot="vh_black", beam=(0.15, 2.45, 0.36))
    VH.buffers(g, -3.45, -1, beam_slot="vh_black", beam=(0.15, 2.45, 0.36))
    VH.axle_guards(g, VH.WAGON_AXLES, z_top=0.6, half=0.95, wheel_r=VH.WAGON_WHEEL_R)
    g.box((0, 0, 0.93), (6.8, 2.2, 0.1), "vh_black")
    for x in (-2.4, 0.0, 2.4):                                     # cradles
        g.box((x, 0, 1.1), (0.25, 1.9, 0.3), "vh_black")
    # the tank: a cylinder with dished ends, a band at each cradle, the dome with its lid, the walkway round the dome
    L = 3.25
    g.lathe([(0.0, -L - 0.25), (TANK_R * 0.6, -L - 0.2), (TANK_R * 0.92, -L - 0.08), (TANK_R, -L), (TANK_R, L), (TANK_R * 0.92, L + 0.08),
             (TANK_R * 0.6, L + 0.2), (0.0, L + 0.25)], "vh_tank", axis="x", center=(0, 0, TANK_ZC), n=24)
    for x in (-2.4, 0.0, 2.4):
        g.lathe([(TANK_R + 0.02, x - 0.06), (TANK_R + 0.02, x + 0.06)], "vh_black", axis="x", center=(0, 0, TANK_ZC), n=24, cap0=False, cap1=False)
    g.lathe([(0.45, TANK_ZC + TANK_R - 0.1), (0.45, TANK_ZC + TANK_R + 0.24), (0.5, TANK_ZC + TANK_R + 0.28), (0.0, TANK_ZC + TANK_R + 0.33)], "vh_tank", axis="z",
            center=(0, 0, 0), n=16, cap0=False, cap1=False, col=(0.94, 0.94, 0.95))
    g.box((0, 0, TANK_ZC + TANK_R + 0.02), (1.8, 1.2, 0.05), "vh_black")
    for s in (-1, 1):
        for x in (-0.9, 0.9):
            g.box((x, s * 0.6, TANK_ZC + TANK_R + 0.32), (0.03, 0.03, 0.64), "vh_cream")
        g.cylinder((-0.9, s * 0.6, TANK_ZC + TANK_R + 0.64), (0.9, s * 0.6, TANK_ZC + TANK_R + 0.64), 0.02, "vh_cream", n=6)
    for x in (-0.18, 0.18):
        g.box((x, -1.16, (1.0 + TANK_ZC + 0.9) / 2), (0.03, 0.03, TANK_ZC - 0.1), "vh_black")
    for z in np.arange(1.2, TANK_ZC + 0.9, 0.3):
        g.box((0.0, -1.16, z), (0.36, 0.03, 0.03), "vh_black")
    g.cylinder((-L - 0.1, 0, TANK_ZC - TANK_R + 0.1), (-L - 0.1, 0, 0.95), 0.08, "vh_black", n=8)   # the outlet
    return g


def cement_hopper():
    g = C.Geo()
    for y in (-1.0, 1.0):
        g.box((0, y, 0.72), (6.9, 0.12, 0.3), "vh_black")
    VH.buffers(g, 3.45, 1, beam_slot="vh_black", beam=(0.15, 2.45, 0.36))
    VH.buffers(g, -3.45, -1, beam_slot="vh_black", beam=(0.15, 2.45, 0.36))
    VH.axle_guards(g, VH.WAGON_AXLES, z_top=0.6, half=0.95, wheel_r=VH.WAGON_WHEEL_R)
    # the body: vertical sides, the ends sloping in to two outlets underneath, a shallow roof with the long hatch
    S = "vh_hopper"
    hw = 1.32
    side = [(-3.35, 1.95), (-2.6, 1.05), (-0.25, 1.05), (0.0, 1.35), (0.25, 1.05), (2.6, 1.05), (3.35, 1.95), (3.35, 3.35), (-3.35, 3.35)]
    for s in (-1, 1):
        TW.opoly(g, [(x, s * hw, z) for x, z in side], S, np.array([0, s, 0.0]))
        for x in np.arange(-3.0, 3.1, 0.75):                           # stiffeners
            zb = max(1.1, min(3.3, 1.95 - (3.35 - abs(x)) * 0.0)) if abs(x) > 2.6 else 1.1
            g.box((x, s * (hw + 0.02), (zb + 3.33) / 2), (0.08, 0.04, 3.33 - zb), S, col=(0.88, 0.88, 0.87))
    for (pa, pb) in zip(side[:-1], side[1:]):
        q = [(pa[0], -hw, pa[1]), (pb[0], -hw, pb[1]), (pb[0], hw, pb[1]), (pa[0], hw, pa[1])]
        nrm = np.cross(np.subtract(q[1], q[0]), np.subtract(q[3], q[0]))
        mid = np.array([(pa[0] + pb[0]) / 2, 0.0, (pa[1] + pb[1]) / 2 - 2.2])
        g.poly(q if np.dot(nrm, mid) > 0 else q[::-1], S, col=(0.92, 0.92, 0.91))
    sec = [(hw, 3.35), (hw * 0.6, 3.52), (0.0, 3.58), (-hw * 0.6, 3.52), (-hw, 3.35)]
    for (ya, za), (yb, zb) in zip(sec[:-1], sec[1:]):
        TW.opoly(g, [(-3.35, ya, za), (3.35, ya, za), (3.35, yb, zb), (-3.35, yb, zb)], S, np.array([0, (ya + yb) / 2, 1.0]), col=(1.04, 1.04, 1.03))
    for x in (-3.35, 3.35):
        TW.opoly(g, [(x, y, z) for y, z in sec] + [(x, -hw, 3.35)], S, np.array([np.sign(x), 0, 0.0]))
    g.box((0, 0, HOPPER_TOP - 0.03), (5.6, 0.5, 0.06), "vh_grille")                         # the long roof hatch
    for x in np.arange(-2.6, 2.7, 1.3):
        g.box((x, 0, HOPPER_TOP), (0.08, 0.6, 0.04), S)
    for x in (-1.6, 1.6):                                                                  # outlets
        g.box((x, 0, 1.0), (0.5, 0.6, 0.3), "vh_black")
    for s in (-1, 1):                                                                      # end ladders and a walkway
        for y in (-0.25, 0.25):
            g.box((s * 3.4, y, 2.3), (0.03, 0.03, 2.4), "vh_black")
        for z in np.arange(1.2, 3.5, 0.3):
            g.box((s * 3.4, 0, z), (0.03, 0.5, 0.03), "vh_black")
    return g


# ------------------------------------------------------------------ export

ORIGIN = "the middle of the vehicle on the rail top (0.535 m above the formation); +X front"


def bogie_meta(mesh, xs, axles, wmesh, r):
    return [{"mesh": mesh, "x": x, "axles": [{"mesh": wmesh, "dx": a, "radius": r} for a in axles]} for x in xs]


def export_all():
    wt = wagtail()
    check_size(wt, "veh_wagtail")
    C.export_asset(wt.to_object("veh_wagtail"), "veh_wagtail", {
        "origin": ORIGIN, "length_over_buffers_m": 8.0, "liveries": "eng_paint: the default (green) is the Wagtail's",
        "bogies": bogie_meta("veh_bogie_2axle", WT_BOGIES, WT_AXLES, "veh_wheelset_diesel", BOGIE_R), "exhaust": list(WT_EXHAUST),
        "note": "a bogie turns about Z at (x, 0, 0) with the track; its wheelsets at (x + dx, 0, radius) turn about Y"})
    sw = swift_half()
    check_size(sw, "veh_swift_half")
    C.export_asset(sw.to_object("veh_swift_half"), "veh_swift_half", {
        "origin": ORIGIN + " (the cab's end)", "length_over_buffers_m": 8.0, "liveries": "eng_paint: draw in `blue` (dusty blue)",
        "twin": {"front": "Swift (16): this mesh as it is", "rear": "SwiftRear (17): the same mesh turned 180 degrees about Z, right behind (its origin 8 m back)",
                 "inner_end_x": -4.0, "note": "the two halves meet at their inner ends (x -4.0 each) with the gangway; they bend at that point on curves"},
        "bogies": bogie_meta("veh_bogie_3axle", (SW_BOGIE,), SW_AXLES, "veh_wheelset_diesel", BOGIE_R), "exhaust": list(SW_EXHAUST)})
    gw = godwit_half()
    check_size(gw, "veh_godwit_half")
    C.export_asset(gw.to_object("veh_godwit_half"), "veh_godwit_half", {
        "origin": ORIGIN + " (the cab's end)", "length_over_buffers_m": 8.0, "liveries": "eng_paint: draw in `maroon`",
        "twin": {"front": "Godwit (18): this mesh as it is", "rear": "GodwitRear (19): the same mesh turned 180 degrees about Z, right behind (its origin 8 m back)",
                 "inner_end_x": -4.0},
        "bogies": bogie_meta("veh_bogie_3axle", (GW_BOGIE,), GW_AXLES, "veh_wheelset_diesel_l", BOGIE_R_L), "exhaust": list(GW_EXHAUST)})
    for name, g, meta in (("veh_bogie_2axle", bogie(WT_AXLES, BOGIE_R), {"axles_dx": list(WT_AXLES), "wheel_radius": BOGIE_R}),
                          ("veh_bogie_3axle", bogie(SW_AXLES, BOGIE_R), {"axles_dx": list(SW_AXLES), "wheel_radius": BOGIE_R,
                                                                          "note": "the Godwit's wheelsets sit at dx +-1.70 with radius 0.56 in the same frame"})):
        C.export_asset(g.to_object(name), name, {"origin": "the bogie's centre on the rail top: turn about Z with the track", **meta})
    for name, r in (("veh_wheelset_diesel", BOGIE_R), ("veh_wheelset_diesel_l", BOGIE_R_L)):
        C.export_asset(wheelset_disc(r).to_object(name), name, {"origin": "on the axle, the axle along Y; turn about Y", "wheel_radius": r})
    for name, fn, load in (("veh_tank_wagon", tank_wagon, "veh_load_oil"), ("veh_cement_hopper", cement_hopper, "veh_load_cement")):
        g = fn()
        check_size(g, name)
        C.export_asset(g.to_object(name), name, {
            "origin": ORIGIN, "length_over_buffers_m": 8.0, "axles_x": list(VH.WAGON_AXLES),
            "wheelsets": [{"mesh": "veh_wheelset_small", "x": x, "radius": VH.WAGON_WHEEL_R} for x in VH.WAGON_AXLES],
            "load": f"{load} at the wagon's transform while it carries its good (the load mark)"})


# ------------------------------------------------------------------ review

def review():
    import bpy
    import review as R
    C.clear_scene()
    R.ground(-3, -2, 7, 5, lambda px, py: 0)
    R.place(R.layout([[(x, .5) for x in range(-3, 4)], [(x, 1.5) for x in range(-3, 4)], [(x, 2.5) for x in range(-3, 4)]], lambda px, py: 0))
    cache = {}

    def mesh(name, fn):
        if name not in cache:
            ob = fn().to_object("_" + name)
            ob.hide_render = True
            cache[name] = ob.data
        return cache[name]

    def put(name, fn, x, y, yaw=0.0, z=0.535, livery=None):
        o = bpy.data.objects.new(name, mesh(name, fn))
        o.location = (x, y, z)
        o.rotation_euler = (0, 0, yaw)
        bpy.context.scene.collection.objects.link(o)
        if livery:
            mat = bpy.data.materials.get("eng_paint__" + livery)
            if mat is None:
                mat = C.material("eng_paint").copy()
                mat.name = "eng_paint__" + livery
                col = C.srgb({"blue": (0.15, 0.21, 0.33), "maroon": (0.33, 0.10, 0.09)}[livery]) + (1.0,)
                for n in mat.node_tree.nodes:
                    if n.type == "MIX" and n.data_type == "RGBA":
                        n.inputs[6].default_value = col
            for i, s in enumerate(o.data.materials):
                if s and s.name == "eng_paint":
                    o.material_slots[i].link = "OBJECT"
                    o.material_slots[i].material = mat
        return o

    def running(x, y, yaw, bogies_, axles, r, bmesh, wname):
        c, s = math.cos(yaw), math.sin(yaw)
        for bx in bogies_:
            put(bmesh, lambda: bogie(axles, BOGIE_R), x + bx * c, y + bx * s, yaw)
            for a in axles:
                put(wname, lambda: wheelset_disc(r), x + (bx + a) * c, y + (bx + a) * s, yaw, z=0.535 + r)

    def wagon_ws(x, y):
        for a in VH.WAGON_AXLES:
            put("ws", lambda: VH.wheelset(*VH.WHEELSETS["veh_wheelset_small"]), x + a, y, 0.0, z=0.535 + VH.WAGON_WHEEL_R)
    y = 8.0
    put("veh_wagtail", wagtail, 20.0, y)
    running(20.0, y, 0.0, WT_BOGIES, WT_AXLES, BOGIE_R, "veh_bogie_2axle", "veh_wheelset_diesel")
    for i, (name, fn) in enumerate((("veh_tank_wagon", tank_wagon), ("veh_tank_wagon", tank_wagon), ("veh_cement_hopper", cement_hopper))):
        put(name, fn, 12.0 - 8 * i, y)
        wagon_ws(12.0 - 8 * i, y)
    y = 24.0
    put("veh_swift_half", swift_half, 20.0, y, livery="blue")
    put("veh_swift_half", swift_half, 12.0, y, math.pi, livery="blue")
    running(20.0, y, 0.0, (SW_BOGIE,), SW_AXLES, BOGIE_R, "veh_bogie_3axle", "veh_wheelset_diesel")
    running(12.0, y, math.pi, (SW_BOGIE,), SW_AXLES, BOGIE_R, "veh_bogie_3axle", "veh_wheelset_diesel")
    y = 40.0
    put("veh_godwit_half", godwit_half, 20.0, y, livery="maroon")
    put("veh_godwit_half", godwit_half, 12.0, y, math.pi, livery="maroon")
    running(20.0, y, 0.0, (GW_BOGIE,), GW_AXLES, BOGIE_R_L, "veh_bogie_3axle", "veh_wheelset_diesel_l")
    running(12.0, y, math.pi, (GW_BOGIE,), GW_AXLES, BOGIE_R_L, "veh_bogie_3axle", "veh_wheelset_diesel_l")
    C.review_world()
    out = os.path.join(C.OUT, "age3")
    for name, tgt, w, yaw in (("diesels_family", (12.0, 24.0, 1.5), 44.0, -30.0), ("wagtail_close", (12.0, 8.0, 1.8), 20.0, -30.0),
                              ("swift_close", (16.0, 24.0, 1.8), 20.0, -30.0), ("godwit_close", (16.0, 40.0, 1.8), 20.0, -30.0),
                              ("diesels_side", (14.0, 24.0, 1.8), 40.0, 0.0), ("diesels_front", (18.0, 24.0, 1.8), 30.0, -150.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=48, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
