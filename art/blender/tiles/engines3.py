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
    "vh_bellows": ((0.20, 0.20, 0.21), 0.85, 0.0),     # the gangway's concertina: dark grey
    "vh_tank": ((0.50, 0.52, 0.54), 0.55, 0.0),        # the tank wagon's silver-grey tank: painted, never metal (black) or white
    "vh_wagtail": ((0.40, 0.44, 0.27), 0.5, 0.0),      # the Wagtail's dusty olive
    "vh_swift": ((0.33, 0.45, 0.59), 0.5, 0.0),        # the Swift's dusty mid blue
    "vh_godwit": ((0.44, 0.14, 0.12), 0.5, 0.0),       # the Godwit's maroon
    "vh_cream3": ((0.88, 0.82, 0.64), 0.5, 0.0),       # the diesels' cream bands and faces
    "vh_grey3": ((0.66, 0.66, 0.64), 0.6, 0.0),        # the Godwit's pale grey skirt and face
    "vh_roof3d": ((0.38, 0.39, 0.40), 0.7, 0.0),       # machine-room roofs, the Wagtail's walkways
    "vh_walk": ((0.24, 0.25, 0.26), 0.8, 0.0),         # the roof's walkway strip
    "vh_beam": ((0.68, 0.24, 0.15), 0.5, 0.0),         # warm signal red buffer beams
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


SLAT = ["vh_roof3d"]     # the slats take the body colour of the engine being built (set by each builder)


def grille(g, x0, x1, z0, z1, y, side, slats=None):
    """Louvres on a body side at y: a dark panel with pale slats across it."""
    g.box(((x0 + x1) / 2, y + side * 0.006, (z0 + z1) / 2), (x1 - x0, 0.012, z1 - z0), "vh_grille")
    n = slats or max(3, int((z1 - z0) / 0.09))
    for k in range(n):
        z = z0 + (z1 - z0) * (k + 0.5) / n
        g.box(((x0 + x1) / 2, y + side * 0.014, z), (x1 - x0 - 0.04, 0.012, 0.025), SLAT[0], col=(0.8, 0.8, 0.8))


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


def end_beam(g, x, sign, z=1.05, buffers=True, beam_slot="vh_black"):
    """A buffer beam with buffers and a coupling at an outer end (sign +1: +X)."""
    if buffers:
        VH.buffers(g, x, sign, z=z, beam_slot=beam_slot, beam=(0.14, 2.6, 0.48))
    for y in (-0.5, 0.5):                                   # hoses
        g.cylinder((x + sign * 0.05, y, z - 0.25), (x + sign * 0.12, y, z - 0.55), 0.035, "vh_bellows", n=6)


# ================================================================== shared: zoned bodies

def body_loft(g, rings, slot_of, zc=2.4, cap_front=None, cap_back=None):
    """A body lofted through rings of 3D points (all rings the same length, each a closed loop round the body). The face
    between ring i and i+1 over the loop's edge k takes slot_of(k, xmid) (the edge index names the zone: band, roof...).
    Caps: slot for the first / last ring's polygon (None: open)."""
    for i in range(len(rings) - 1):
        a, b = rings[i], rings[i + 1]
        n = len(a)
        for k in range(n):
            k2 = (k + 1) % n
            q = [a[k], a[k2], b[k2], b[k]]
            m = np.mean(q, axis=0)
            slot = slot_of(k, float(m[0]))
            if slot is None:
                continue
            TW.opoly(g, [tuple(p) for p in q], slot, np.array([0.0, m[1], m[2] - zc]))
    for ring, slot, d in ((rings[0], cap_back, -1.0), (rings[-1], cap_front, 1.0)):
        if slot:
            TW.opoly(g, [tuple(p) for p in ring], slot, np.array([d, 0.0, 0.0]))


def zones_of(sec_z):
    """The zone of each edge of a section, named by the z of its lower end (a lookup made by the builder)."""
    return sec_z


# ================================================================== the Wagtail (a small hood diesel, 8 m)

WT_BOGIES = (2.05, -2.05)
WT_AXLES = (-1.0, 1.0)
WT_EXHAUST = (2.45, 0.0, 2.95)
WT = "vh_wagtail"


def wagtail():
    """Seen from above: a long olive bonnet, a tall cab with a pale roof, a short bonnet; grey walkways with pale
    handrails either side; red buffer beams at both ends."""
    g = C.Geo()
    SLAT[0] = WT
    zf = 1.32                                    # the walkway's top
    underframe(g, -3.7, 3.7)
    g.box((0, 0, zf - 0.04), (7.4, 2.76, 0.08), "vh_roof3d")                    # the walkway, mid grey: reads round the bonnets
    for s in (-1, 1):
        g.box((0, s * 1.36, zf - 0.17), (7.4, 0.04, 0.26), WT)                  # its valance in the body colour, a cream line
        g.box((0, s * 1.385, zf - 0.12), (7.4, 0.012, 0.06), "vh_cream")
    end_beam(g, 3.78, 1, beam_slot="vh_beam")
    end_beam(g, -3.78, -1, beam_slot="vh_beam")
    # the long bonnet to +X: rounded top edges, louvres, a cream band, the radiator at the front, lamps, the stack
    bx0, bx1, bh, bw = 0.25, 3.55, 2.45, 0.8
    prism_x(g, bx0, bx1, rounded_section(bw, zf, bh, 0.2), WT)
    for s in (-1, 1):
        for (a, b) in ((0.55, 1.45), (1.75, 2.65)):
            grille(g, a, b, zf + 0.3, bh - 0.4, s * bw, s)
        g.box(((bx0 + bx1) / 2, s * (bw + 0.006), bh - 0.25), (bx1 - bx0, 0.012, 0.09), "vh_cream")
    g.box((bx1 + 0.006, 0, (zf + bh) / 2 + 0.05), (0.012, 1.2, bh - zf - 0.45), "vh_grille")
    for k in range(6):
        g.box((bx1 + 0.014, 0, zf + 0.33 + k * 0.12), (0.012, 1.14, 0.03), WT)
    headlamp(g, bx1, 0.0, bh - 0.12)
    for y in (-0.6, 0.6):
        headlamp(g, bx1 + 0.05, y, zf + 0.22)
    for x in (1.0, 2.0):                                                       # louvred hatches on the bonnet's top
        g.box((x, 0, bh + 0.02), (0.75, 0.9, 0.05), "vh_grille")
        for k in range(5):
            g.box((x - 0.3 + k * 0.15, 0, bh + 0.05), (0.04, 0.9, 0.02), WT)
    g.lathe([(0.13, bh - 0.02), (0.11, WT_EXHAUST[2] - 0.05), (0.15, WT_EXHAUST[2])], "vh_black", axis="z", center=(WT_EXHAUST[0], 0, 0),
            n=12, cap0=False, cap1=False)
    # the cab: a tower well above the bonnets, windows all round, a pale roof that overhangs
    cx0, cx1, ch = -2.3, 0.25, 3.82
    prism_x(g, cx0, cx1, rounded_section(1.25, zf, ch - 0.18, 0.1), WT)
    for s in (-1, 1):
        y = s * 1.25
        window(g, cx0 + 0.22, cx0 + 1.05, 2.6, 3.35, y, s)
        window(g, cx0 + 1.4, cx1 - 0.22, 2.6, 3.35, y, s)
        g.box(((cx0 + cx1) / 2, y + s * 0.006, 2.35), (cx1 - cx0, 0.012, 0.09), "vh_cream")
        g.box((cx0 + 1.22, y + s * 0.006, 1.9), (0.7, 0.012, 0.9), WT, col=(0.82, 0.82, 0.82))       # the door
    for (x, sg) in ((cx1, 1), (cx0, -1)):
        for y in (-0.6, 0.6):
            g.box((x + sg * 0.008, y, 3.0), (0.012, 0.92, 0.8), "vh_roof3")
            g.box((x + sg * 0.014, y, 3.0), (0.012, 0.82, 0.7), "vh_window")
    VH.roof(g, cx0 - 0.15, cx1 + 0.15, 2.8, 0.18, 0.07, ch - 0.18, "vh_roof3")
    g.box(((cx0 + cx1) / 2, 0, ch + 0.04), (0.6, 0.35, 0.1), "vh_roof3d")       # the horns' housing
    # the short rear bonnet
    prism_x(g, -3.55, cx0, rounded_section(bw, zf, 2.25, 0.18), WT)
    for s in (-1, 1):
        grille(g, -3.3, -2.6, zf + 0.25, 1.95, s * bw, s)
        g.box(((-3.55 + cx0) / 2, s * (bw + 0.006), 2.0), (cx0 + 3.55, 0.012, 0.09), "vh_cream")
    g.box((-3.0, 0, 2.27), (0.6, 0.8, 0.05), "vh_grille")
    headlamp(g, -3.55, 0.0, 2.1, -1)
    for y in (-0.6, 0.6):
        headlamp(g, -3.6, y, zf + 0.22, -1)
    for s in (-1, 1):                                                          # pale handrails, steps
        handrail(g, bx0 + 0.2, bx1, s * 1.3, zf)
        handrail(g, -3.55, cx0 - 0.1, s * 1.3, zf)
        for x in (3.5, -3.5):
            g.box((x, s * 1.3, 0.85), (0.4, 0.2, 0.03), "vh_black")
            g.box((x, s * 1.3, 0.55), (0.4, 0.2, 0.03), "vh_black")
    for x in (3.62, -3.62):                                                    # end handrails
        g.cylinder((x, -1.2, zf + 0.9), (x, 1.2, zf + 0.9), 0.022, "vh_cream", n=6)
    g.box((0.0, 0, 0.75), (1.6, 2.0, 0.55), "vh_black")                       # fuel tank and batteries
    return g


# ================================================================== the twin units' halves

SW_BOGIE = 0.9
SW_AXLES = (-1.65, 0.0, 1.65)
SW_EXHAUST = (0.15, 0.0, 3.7)
GW_BOGIE = 0.9
GW_AXLES = (-1.7, 0.0, 1.7)
GW_EXHAUST = (0.5, 0.0, 3.92)
INNER = -3.62           # each half's body ends here; the gangway fills -3.62 .. -4.0 (a dark joint 0.76 m wide between halves)


def gangway(g, x=INNER, sign=-1, z0=1.35, z1=3.35, hw=0.82):
    """The inner end's half of the concertina gangway: dark grey folds from the bulkhead out to x -4.0, a dark frame."""
    n = 7
    L = abs(-4.0 - x)
    for k in range(n):
        xa = x + sign * L * k / n
        xb = x + sign * L * (k + 1) / n
        d = 0.0 if k % 2 == 0 else 0.07
        g.box(((xa + xb) / 2, 0, (z0 + z1) / 2), (abs(xb - xa) + 0.002, 2 * (hw - d), z1 - z0 - 2 * d), "vh_bellows")
    g.box((x - sign * 0.02, 0, (z0 + z1) / 2), (0.04, 2 * hw + 0.2, z1 - z0 + 0.2), "vh_black")
    g.box((x + sign * 0.05, 0, 1.12), (0.3, 1.2, 0.12), "vh_black")            # the drawbar's cover


def swift_half():
    """Half of the mainline diesel: low, with a rounded nose; dusty blue with a broad cream band that wraps round the
    nose; a cream face with two big windscreens on the raked front; side windows at the cab, a row of grilles along the
    machine room; a pale cab roof, a darker machine-room roof with two dark fans, an exhaust port and a walkway strip;
    the inner end a bulkhead with the concertina gangway. Bogie, frame and tanks dark below."""
    g = C.Geo()
    B = "vh_swift"
    SLAT[0] = B
    z0, zb0, zb1, zs, zr = 1.28, 2.12, 2.52, 3.08, 3.62
    hw = 1.38
    underframe(g, -3.95, 3.75, z=1.12, w=2.66)
    end_beam(g, 3.78, 1, beam_slot="vh_black")
    arc = [(hw * math.cos(a) * 0.985, zs + (zr - zs) * math.sin(a)) for a in np.linspace(0.22, math.pi - 0.22, 11)]
    sec = [(hw, z0), (hw, zb0), (hw, zb1), (hw, zs)] + arc + [(-hw, zs), (-hw, zb1), (-hw, zb0), (-hw, z0)]
    zone = ["low", "band", "up"] + ["roof"] * (len(arc) + 1) + ["up", "band", "low", "bottom"]
    zone[3] = "shoulder"
    zone[3 + len(arc)] = "shoulder"
    assert len(zone) == len(sec)
    roof_y = [abs(p[0]) for p in arc]
    # stations: the straight body, then the nose (narrowing in plan, the part above the band raked back)
    xn, xr, xf = 2.55, 2.85, 3.8                 # nose begins, rake begins, the front face
    stations = [INNER, -2.0, -0.4, 1.0, 1.75, xn, xr, 3.08, 3.35, 3.6, xf]

    def ring(x):
        t = max(0.0, (x - xn) / (xf - xn))
        f = 1.0 - 0.26 * t * t
        r = max(0.0, (x - xr) / (xf - xr))
        top = zr - (zr - (zb1 + 0.08)) * r ** 1.1          # the roof line falls to just over the band at the front
        pts = []
        for y, z in sec:
            zz = z if z <= zb1 else zb1 + (z - zb1) * (top - zb1) / (zr - zb1)
            pts.append(np.array([x, y * f, zz]))
        return pts
    rings = [ring(x) for x in stations]

    def slot_of(k, xm):
        zk = zone[k]
        if zk == "bottom":
            return "vh_black"
        if zk == "low":
            return B
        if zk == "band":
            return "vh_cream3"
        nose = xm > xr
        if zk in ("up", "shoulder"):
            if nose and 3.08 < xm < 3.6:
                return "vh_window"                         # the windscreens wrap round to the sides
            return "vh_cream3" if nose else B
        # roof faces: the edge's y at its middle
        yk = (abs(sec[k][0]) + abs(sec[(k + 1) % len(sec)][0])) / 2
        if nose:
            if 3.08 < xm < 3.6 and 0.3 < yk < 1.2:
                return "vh_window"                         # two big windscreens either side of a cream pillar
            return "vh_cream3"
        if xm > 1.75:
            return "vh_roof3"                              # the cab's pale roof
        if yk < 0.42:
            return "vh_walk"                               # the darker walkway strip down the machine room
        return "vh_roof3d"
    body_loft(g, rings, slot_of, zc=2.3, cap_front=B, cap_back=B)
    # the front face below the band: the cream band across it, the headlamp and lamps, a cream bar
    fw = hw * (1.0 - 0.26)
    g.box((xf + 0.006, 0, (zb0 + zb1) / 2), (0.012, 2 * fw, zb1 - zb0), "vh_cream3")
    headlamp(g, xf, 0.0, 1.85)
    for y in (-0.7, 0.7):
        headlamp(g, xf + 0.02, y, 1.55)
    # the sides: the cab door and a window behind the nose; a row of grilles along the machine room in the upper zone;
    # a lower row of louvres; a thin cream line low down
    for s in (-1, 1):
        y = s * hw
        window(g, 2.05, 2.45, 2.62, 2.98, y, s)
        g.box((1.55, y + s * 0.006, 1.95), (0.62, 0.012, 1.25), B, col=(0.8, 0.8, 0.8))
        for (a, b) in ((-3.3, -2.25), (-2.05, -1.0), (-0.8, 0.25), (0.45, 1.1)):
            grille(g, a, b, 2.62, 2.98, y, s, slats=4)
        for (a, b) in ((-2.9, -1.9), (-0.6, 0.4)):
            grille(g, a, b, 1.45, 1.95, y, s, slats=5)
        g.box((-0.2, y + s * 0.008, 1.36), (7.0, 0.012, 0.05), "vh_cream3")
    # the roof's fittings: two dark round fans in pale rings, the exhaust port
    for x in (-2.65, -1.25):
        fan(g, x, zr, 0.5)
    g.box((SW_EXHAUST[0], 0, zr + 0.02), (0.5, 0.32, 0.08), "vh_black")
    g.box((SW_EXHAUST[0], 0, zr + 0.065), (0.38, 0.2, 0.02), "vh_grille")
    g.box((INNER + 0.01, 0, (z0 + zr) / 2), (0.02, 2 * hw - 0.1, zr - z0 - 0.15), B)      # the bulkhead
    gangway(g, INNER, -1, z0=1.38, z1=3.25, hw=0.8)
    g.box((-2.65, 0, 0.8), (1.9, 2.0, 0.55), "vh_black")                                   # fuel tank, battery boxes
    g.box((3.1, 0, 0.84), (0.5, 2.2, 0.4), "vh_black")
    return g


def fan(g, x, z, r):
    """A round roof fan: a pale ring and a dark grille with a cross of bars, seen at once from above."""
    g.lathe([(r + 0.08, z - 0.03), (r + 0.08, z + 0.06), (r, z + 0.06)], "vh_roof3", axis="z", center=(x, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.0, z + 0.04), (r, z + 0.04)], "vh_grille", axis="z", center=(x, 0, 0), n=24, cap0=False, cap1=False)
    for k in range(3):
        a = math.pi * k / 3
        bar(g, (x - r * math.cos(a), -r * math.sin(a), z + 0.06), (x + r * math.cos(a), r * math.sin(a), z + 0.06), 0.04, 0.025, "vh_roof3d")
    g.cylinder((x, 0, z + 0.04), (x, 0, z + 0.1), 0.1, "vh_roof3d", n=10)


def godwit_half():
    """Half of the heavy diesel: taller and squarer than the Swift; maroon over a pale grey skirt; a flat, slightly raked
    front with a pale grey panel round two windscreens that wraps round the corners to the cab's side windows; big
    louvre panels along the sides; a pale cab roof and a dark machine-room roof with two big fans and the exhaust."""
    g = C.Geo()
    B = "vh_godwit"
    SLAT[0] = B
    z0, zg, zw0, zw1, zs, zr = 1.22, 1.72, 2.72, 3.34, 3.48, 3.87
    hw = 1.37
    underframe(g, -3.95, 3.8, z=1.1, w=2.7)
    end_beam(g, 3.78, 1, beam_slot="vh_black")
    top = [(hw - 0.22, zr - 0.05), (hw - 0.5, zr), (0.42, zr), (-0.42, zr), (-hw + 0.5, zr), (-hw + 0.22, zr - 0.05)]
    sec = [(hw, z0), (hw, zg), (hw, 2.6), (hw, zw0), (hw, zw1), (hw, zs)] + top + [(-hw, zs), (-hw, zw1), (-hw, zw0), (-hw, 2.6), (-hw, zg), (-hw, z0)]
    zone = ["skirt", "mid", "lowcab", "win", "upcab", "shoulder", "roof", "roof", "walk", "roof", "roof", "shoulder", "upcab", "win", "lowcab", "mid",
            "skirt", "bottom"]
    assert len(zone) == len(sec)
    xn, xf = 3.4, 3.8
    stations = [INNER, -2.0, -0.2, 1.4, 2.2, 3.0, xn, 3.6, xf]

    def ring(x):
        r = max(0.0, (x - xn) / (xf - xn))
        pts = []
        for y, z in sec:
            lean = 0.2 * max(0.0, (z - 2.6) / (zr - 2.6)) * r          # the front's upper part leans back
            pts.append(np.array([x - lean, y * (1.0 - 0.03 * r), z]))
        return pts
    rings = [ring(x) for x in stations]

    def slot_of(k, xm):
        zk = zone[k]
        if zk == "bottom":
            return "vh_black"
        if zk == "skirt":
            return "vh_grey3"
        nose = xm > xn - 0.01
        if zk in ("lowcab", "upcab", "win") and xm > 3.0:
            if zk == "win" and 3.0 < xm < 3.4:
                return "vh_window"                          # the cab's side window
            return "vh_grey3" if (nose or zk != "lowcab") else B
        if zk in ("mid", "lowcab", "win", "upcab"):
            return B
        if zk == "walk":
            return "vh_roof3" if xm > 2.2 else "vh_walk"
        return "vh_roof3" if xm > 2.2 else "vh_roof3d"
    body_loft(g, rings, slot_of, zc=2.5, cap_front=B, cap_back=B)
    # the front: the pale grey panel, two windscreens on the raked part, the grey skirt across, lamps
    def front(y, z, d=0.0):
        lean = 0.2 * max(0.0, (z - 2.6) / (zr - 2.6))
        return (xf - lean + d, y, z)
    fy = hw * 0.97
    TW.opoly(g, [front(-fy, 2.6, 0.006), front(fy, 2.6, 0.006), front(fy, zs, 0.006), front(-fy, zs, 0.006)], "vh_grey3", np.array([1.0, 0, 0.15]))
    for y in (-0.62, 0.62):
        TW.opoly(g, [front(y - 0.48, zw0, 0.012), front(y + 0.48, zw0, 0.012), front(y + 0.48, zw1, 0.012), front(y - 0.48, zw1, 0.012)], "vh_window",
                 np.array([1.0, 0, 0.15]))
    g.box((xf + 0.006, 0, (z0 + zg) / 2), (0.012, 2 * fy, zg - z0), "vh_grey3")
    headlamp(g, xf, 0.0, 2.3)
    for y in (-0.85, 0.85):
        headlamp(g, xf + 0.02, y, 1.95)
    # the sides: the cab door, big louvre panels along the machine room, a pale line over the skirt
    for s in (-1, 1):
        y = s * hw
        g.box((2.5, y + s * 0.006, 2.25), (0.62, 0.012, 1.75), B, col=(0.8, 0.8, 0.8))
        for (a, b) in ((-3.3, -2.15), (-1.95, -0.8), (-0.6, 0.55), (0.75, 1.9)):
            grille(g, a, b, 2.2, 3.35, y, s, slats=9)
        g.box((-0.2, y + s * 0.008, zg + 0.03), (7.3, 0.012, 0.06), "vh_cream3")
    for x in (-2.7, -1.05):
        fan(g, x, zr, 0.68)
    g.box((GW_EXHAUST[0], 0, zr + 0.02), (0.6, 0.36, 0.08), "vh_black")
    g.box((GW_EXHAUST[0], 0, zr + 0.065), (0.46, 0.24, 0.02), "vh_grille")
    g.box((INNER + 0.01, 0, (z0 + zr) / 2), (0.02, 2 * hw - 0.1, zr - z0 - 0.15), B)
    gangway(g, INNER, -1, z0=1.35, z1=3.5, hw=0.82)
    g.box((-2.65, 0, 0.77), (1.9, 2.2, 0.6), "vh_black")
    g.box((3.1, 0, 0.82), (0.5, 2.3, 0.45), "vh_black")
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
        "origin": ORIGIN, "length_over_buffers_m": 8.0, "liveries": "none: its own colours (vh_wagtail dusty olive); no eng_paint slot",
        "bogies": bogie_meta("veh_bogie_2axle", WT_BOGIES, WT_AXLES, "veh_wheelset_diesel", BOGIE_R), "exhaust": list(WT_EXHAUST),
        "note": "a bogie turns about Z at (x, 0, 0) with the track; its wheelsets at (x + dx, 0, radius) turn about Y"})
    sw = swift_half()
    check_size(sw, "veh_swift_half")
    C.export_asset(sw.to_object("veh_swift_half"), "veh_swift_half", {
        "origin": ORIGIN + " (the cab's end)", "length_over_buffers_m": 8.0, "liveries": "none: its own colours (vh_swift dusty blue, vh_cream3); no eng_paint slot",
        "twin": {"front": "Swift (16): this mesh as it is", "rear": "SwiftRear (17): the same mesh turned 180 degrees about Z, right behind (its origin 8 m back)",
                 "inner_end_x": -4.0, "note": "the two halves meet at their inner ends (x -4.0 each) with the gangway; they bend at that point on curves"},
        "bogies": bogie_meta("veh_bogie_3axle", (SW_BOGIE,), SW_AXLES, "veh_wheelset_diesel", BOGIE_R), "exhaust": list(SW_EXHAUST)})
    gw = godwit_half()
    check_size(gw, "veh_godwit_half")
    C.export_asset(gw.to_object("veh_godwit_half"), "veh_godwit_half", {
        "origin": ORIGIN + " (the cab's end)", "length_over_buffers_m": 8.0, "liveries": "none: its own colours (vh_godwit maroon, vh_grey3); no eng_paint slot",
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
    put("veh_swift_half", swift_half, 20.0, y)
    put("veh_swift_half", swift_half, 12.0, y, math.pi)
    running(20.0, y, 0.0, (SW_BOGIE,), SW_AXLES, BOGIE_R, "veh_bogie_3axle", "veh_wheelset_diesel")
    running(12.0, y, math.pi, (SW_BOGIE,), SW_AXLES, BOGIE_R, "veh_bogie_3axle", "veh_wheelset_diesel")
    y = 40.0
    put("veh_godwit_half", godwit_half, 20.0, y)
    put("veh_godwit_half", godwit_half, 12.0, y, math.pi)
    running(20.0, y, 0.0, (GW_BOGIE,), GW_AXLES, BOGIE_R_L, "veh_bogie_3axle", "veh_wheelset_diesel_l")
    running(12.0, y, math.pi, (GW_BOGIE,), GW_AXLES, BOGIE_R_L, "veh_bogie_3axle", "veh_wheelset_diesel_l")
    C.review_world()
    out = os.path.join(C.OUT, "age3")
    for name, tgt, w, yaw, tilt in (("diesels_family", (12.0, 24.0, 1.5), 44.0, -30.0, 38.0), ("diesels_steep", (12.0, 24.0, 1.5), 44.0, -30.0, 62.0),
                                    ("wagtail_close", (12.0, 8.0, 1.8), 20.0, -30.0, 38.0), ("swift_close", (16.0, 24.0, 1.8), 20.0, -30.0, 38.0),
                                    ("godwit_close", (16.0, 40.0, 1.8), 20.0, -30.0, 38.0), ("diesels_side", (14.0, 24.0, 1.8), 40.0, 0.0, 12.0),
                                    ("diesels_front", (18.0, 24.0, 1.8), 30.0, -150.0, 30.0)):
        C.game_camera(tgt, w, yaw=yaw, tilt=tilt)
        C.render_still(os.path.join(out, name + ".jpg"), samples=48, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
