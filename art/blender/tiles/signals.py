"""The signals of step 1c: six semaphores of about 1900, our own designs (the notes of step 1c-signals section 6, names
and pivots in the notes of step 1c-assets).

Post frame (every `sg_*_post` and the lamp glows): the origin on the track's centre line at the formation, +X the
direction of travel of the trains the signal governs; the post stands on their right at y = -2.60 m. Arm frame
(`sg_block_arm`, `sg_path_arm`): the origin on the spindle, which is at SPINDLE in the post frame; the blade reaches
outward (-Y), the spectacle is on the short inner end (+Y). Danger: as exported; clear: the free end up 45 degrees.

Told apart at 40 tiles: block = cream post, red arm; path = a wide cream lattice post on a dark green foot, white arm with a round end;
entry = a yellow disc and band, exit = a blue board and band, combo = both; one-way = a red arrow vane (white outline) on top.
Usage: bl.sh <label> art/blender/tiles/signals.py [export] [review] [export=<folder>]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

PY = -2.60                         # the post's centre, metres off the track's centre line (right of travel)
SPINDLE = (-0.26, PY, 5.60)        # the arm's pivot in the post frame
LENS = (-0.19, PY + 0.45, 5.60)    # the lamp's lens (its front face), facing -X
SPEC_R = 0.45                      # spectacle glasses from the spindle, on the inner side
FOOT = -0.60                       # buried foot of every post

C.PALETTE.update({
    "sg_cream": ((0.86, 0.83, 0.74), 0.7, 0.0),
    "sg_black": ((0.07, 0.07, 0.075), 0.55, 0.1),
    "sg_iron": ((0.20, 0.20, 0.19), 0.55, 0.4),
    "sg_stone": ((0.60, 0.57, 0.51), 0.9, 0.0),
    "sg_red": ((0.68, 0.10, 0.08), 0.45, 0.0),
    "sg_white": ((0.93, 0.91, 0.85), 0.5, 0.0),
    "sg_yellow": ((0.92, 0.70, 0.13), 0.5, 0.0),
    "sg_blue": ((0.17, 0.36, 0.70), 0.5, 0.0),
    "sg_green": ((0.13, 0.24, 0.17), 0.5, 0.15),
    "sg_gilt": ((0.82, 0.63, 0.29), 0.3, 0.9),
    "sg_lens": ((0.30, 0.26, 0.18), 0.12, 0.0),
    "sg_lamp_red": ((1.0, 0.10, 0.05), 0.4, 0.0),
    "sg_lamp_green": ((0.20, 1.0, 0.55), 0.4, 0.0),
})


# ------------------------------------------------------------------ helpers

def face_out(g, pts, slot, hint):
    """A flat polygon whose normal points along hint (the order is turned round when it does not)."""
    p = [np.asarray(q, float) for q in pts]
    n = np.cross(p[1] - p[0], p[2] - p[0])
    if np.dot(n, hint) < 0:
        p = p[::-1]
    g.poly(p, slot)


def rod(g, p0, p1, r, slot, n=4):
    g.cylinder(p0, p1, r, slot, n=n, smooth=n > 6)


def ring_x(g, c, r_in, r_out, thick, slot, n=20):
    """An annulus round the X axis at c (a spectacle ring, a disc's rim)."""
    c = np.asarray(c, float)
    xs = (c[0] - thick / 2, c[0] + thick / 2)
    pt = lambda x, r, a: np.array([x, c[1] + r * math.cos(a), c[2] + r * math.sin(a)])
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        am = (a0 + a1) / 2
        rad = np.array([0, math.cos(am), math.sin(am)])
        face_out(g, [pt(xs[0], r_out, a0), pt(xs[0], r_out, a1), pt(xs[1], r_out, a1), pt(xs[1], r_out, a0)], slot, rad)
        face_out(g, [pt(xs[0], r_in, a0), pt(xs[0], r_in, a1), pt(xs[1], r_in, a1), pt(xs[1], r_in, a0)], slot, -rad)
        for x, s in ((xs[0], -1), (xs[1], 1)):
            face_out(g, [pt(x, r_in, a0), pt(x, r_out, a0), pt(x, r_out, a1), pt(x, r_in, a1)], slot, (s, 0, 0))


def square_post(g, y, z0, z1, w0, w1, bands, x=0.0):
    """A tapered square post from z0 (width w0) to z1 (w1), painted in bands [(z_top, slot)] from the bottom."""
    w = lambda z: w0 + (w1 - w0) * (z - z0) / (z1 - z0)
    ring = lambda z: [np.array([x + sx * w(z) / 2, y + sy * w(z) / 2, z]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    zb = z0
    for i, (zt, slot) in enumerate(bands):
        g.prism(ring(zb), ring(zt), slot, cap_lo=i == 0, cap_hi=i == len(bands) - 1)
        zb = zt


def blade(g, segs, half_h, t, edge, round_end=False):
    """The arm's blade in the arm frame: segments [(y_from, y_to, front slot, back slot)] going outward (-Y); half
    height half_h(y); t the half thickness. With round_end the last segment ends in a half disc."""
    for i, (ya, yb, fs, bs) in enumerate(segs):
        last = i == len(segs) - 1
        if last and round_end:
            hr = half_h(ya)
            yc = ya - 0.0
            n = 10
            arc = [(yc - hr * math.sin(math.pi * k / n), hr * math.cos(math.pi * k / n)) for k in range(n + 1)]
            for x, slot, s in ((-t, fs, -1), (t, bs, 1)):
                face_out(g, [(x, y, z) for y, z in arc], slot, (s, 0, 0))
            for k in range(n):
                (y0, z0), (y1, z1) = arc[k], arc[k + 1]
                face_out(g, [(-t, y0, z0), (-t, y1, z1), (t, y1, z1), (t, y0, z0)], edge, (0, (y0 + y1) / 2 - yc, (z0 + z1) / 2))
            continue
        ha, hb = half_h(ya), half_h(yb)
        face_out(g, [(-t, ya, -ha), (-t, yb, -hb), (-t, yb, hb), (-t, ya, ha)], fs, (-1, 0, 0))
        face_out(g, [(t, ya, -ha), (t, yb, -hb), (t, yb, hb), (t, ya, ha)], bs, (1, 0, 0))
        face_out(g, [(-t, ya, ha), (-t, yb, hb), (t, yb, hb), (t, ya, ha)], edge, (0, 0, 1))
        face_out(g, [(-t, ya, -ha), (-t, yb, -hb), (t, yb, -hb), (t, ya, -ha)], edge, (0, 0, -1))
        if i == 0:
            face_out(g, [(-t, ya, -ha), (t, ya, -ha), (t, ya, ha), (-t, ya, ha)], edge, (0, 1, 0))
        if last:
            face_out(g, [(-t, yb, -hb), (t, yb, -hb), (t, yb, hb), (-t, yb, hb)], edge, (0, -1, 0))


# ------------------------------------------------------------------ the arm

def arm(kind):
    """Spindle frame. kind 'block': red, square end, white stripe; 'path': white, a round end, a black band."""
    g = C.Geo()
    t = 0.022
    if kind == "block":
        hh = lambda y: 0.20 + 0.05 * (-y - 0.15) / 2.0
        segs = [(-0.15, -1.52, "sg_red", "sg_red_back"), (-1.52, -1.80, "sg_white", "sg_black"), (-1.80, -2.15, "sg_red", "sg_red_back")]
        blade(g, segs, hh, t, "sg_black")
        # a thin dark border along the front's top and bottom edges
        for s in (1, -1):
            g.box((-t - 0.004, -1.15, s * (hh(-1.15) - 0.018)), (0.008, 2.0, 0.036), "sg_black")
    else:
        hh = lambda y: 0.21 + 0.05 * (-y - 0.15) / 2.1
        segs = [(-0.15, -1.40, "sg_white", "sg_white"), (-1.40, -1.66, "sg_black", "sg_black"), (-1.66, -1.98, "sg_white", "sg_white"),
                (-1.98, -2.25, "sg_white", "sg_white")]
        blade(g, segs, hh, t, "sg_black", round_end=True)
        for s in (1, -1):
            g.box((-t - 0.004, -1.07, s * (hh(-1.07) - 0.018)), (0.008, 1.84, 0.036), "sg_black")
    # hub on the spindle, the spectacle casting with two open rings (the lamp's glow shows through the right one)
    g.cylinder((-0.05, 0, 0), (0.05, 0, 0), 0.085, "sg_iron", n=12)
    g.cylinder((-0.07, 0, 0), (-0.05, 0, 0), 0.05, "sg_black", n=10)
    ring_in, ring_out = 0.13, 0.165
    for a, slot in ((0.0, "sg_red"), (math.pi / 4, "sg_lamp_green")):
        c = np.array([0.0, SPEC_R * math.cos(a), SPEC_R * math.sin(a)])
        ring_x(g, c, ring_in, ring_out, 0.035, "sg_black")
        # a thin coloured glass rim inside the ring (reads as the glass from the side; the middle stays open)
        ring_x(g, c, ring_in - 0.02, ring_in, 0.012, "sg_red" if slot == "sg_red" else "sg_green_glass")
        d = c / np.linalg.norm(c)
        rod(g, d * 0.07, c - d * ring_out, 0.022, "sg_black")
    # the web between the two rings and the blade's root plate
    a0, a1 = np.array([0, SPEC_R, 0]), np.array([0, SPEC_R * math.cos(math.pi / 4), SPEC_R * math.sin(math.pi / 4)])
    rod(g, a0 + (0, 0.04, 0.16), a1 + (0.0, 0.16, 0.04), 0.018, "sg_black")
    g.box((0, -0.12, 0), (0.06, 0.16, 0.36), "sg_black")
    return g


C.PALETTE["sg_green_glass"] = ((0.20, 0.70, 0.45), 0.15, 0.0)
C.PALETTE["sg_red_back"] = ((0.50, 0.09, 0.07), 0.6, 0.0)     # the back of the block arm: a duller red, so a block signal never reads as a path signal from behind


# ------------------------------------------------------------------ the posts

def foot(g, w=0.8):
    g.box((0, PY, (FOOT + 0.12) / 2), (w, w, 0.12 - FOOT), "sg_stone")
    g.box((0, PY, 0.15), (w * 0.72, w * 0.72, 0.06), "sg_stone")


def lamp(g):
    """The lamp case on its bracket beside the post, its lens to -X at LENS."""
    lx, ly, lz = LENS
    g.box((lx + 0.17, ly, lz), (0.34, 0.26, 0.40), "sg_black")
    g.cylinder((lx + 0.17, ly, lz + 0.20), (lx + 0.17, ly, lz + 0.30), 0.07, "sg_black", n=10)
    g.cylinder((lx + 0.17, ly, lz + 0.30), (lx + 0.17, ly, lz + 0.38), 0.11, "sg_black", n=10, r1=0.02)
    g.cylinder((lx - 0.012, ly, lz), (lx + 0.002, ly, lz), 0.125, "sg_black", n=16)          # lens hood ring
    g.cylinder((lx - 0.006, ly, lz), (lx + 0.004, ly, lz), 0.10, "sg_lens", n=16)
    g.box((lx + 0.17, (ly + PY) / 2, lz - 0.23), (0.08, abs(ly - PY) + 0.1, 0.06), "sg_iron")   # bracket
    # spindle bearing from the post's face to the arm
    sx, sy, sz = SPINDLE
    g.box(((sx + 0.06) / 2 - 0.02, sy, sz), (abs(sx) - 0.02, 0.10, 0.14), "sg_iron")


def balance_lever(g, z=1.25, x=-0.17):
    """The counterweight lever on the post's face with its down rod to the spindle and a wire pulley at the foot."""
    g.box((x - 0.02, PY + 0.02, z), (0.05, 0.62, 0.06), "sg_iron", yaw=0.0)
    g.cylinder((x - 0.05, PY - 0.30, z), (x + 0.01, PY - 0.30, z), 0.1, "sg_black", n=10)
    rod(g, (x - 0.02, PY + 0.25, z), (SPINDLE[0] + 0.03, PY + 0.10, SPINDLE[2] - 0.12), 0.012, "sg_iron")
    g.box((0.0, PY + 0.32, 0.25), (0.35, 0.22, 0.22), "sg_iron")
    g.cylinder((-0.09, PY + 0.32, 0.30), (0.09, PY + 0.32, 0.30), 0.09, "sg_black", n=10)


def ladder(g, z0, z1, x=0.26, half=0.17, w_at=None):
    for s in (-1, 1):
        rod(g, (x, PY + s * half, z0), (x, PY + s * half, z1), 0.018, "sg_iron")
    z = z0 + 0.3
    while z < z1 - 0.1:
        rod(g, (x, PY - half, z), (x, PY + half, z), 0.012, "sg_iron")
        z += 0.32
    # stays back to the post
    for zz in (z0 + 1.6, z1 - 0.4):
        rod(g, (x, PY, zz), (0.08, PY, zz), 0.012, "sg_iron")


def finial(g, z, slot, tall=False, x=0.0):
    prof = [(0.06, 0.0), (0.06, 0.06), (0.10, 0.10), (0.11, 0.16), (0.08, 0.22), (0.035, 0.26), (0.035, 0.34)]
    if tall:
        prof += [(0.09, 0.40), (0.11, 0.48), (0.09, 0.56), (0.03, 0.62), (0.03, 0.78), (0.0, 0.95)]
    else:
        prof += [(0.0, 0.44)]
    g.lathe([(r, z + t) for r, t in prof], slot, axis="z", center=(x, PY, 0), n=10)


def marker_disc(g, z):
    """Entry: a yellow disc with a black rim on a bracket in front of the post."""
    c = (-0.27, PY, z)
    g.cylinder((c[0] - 0.02, PY, z), (c[0] + 0.02, PY, z), 0.46, "sg_yellow", n=24, smooth=False)
    ring_x(g, c, 0.44, 0.51, 0.06, "sg_black", n=24)
    g.box((-0.18, PY, z), (0.16, 0.10, 0.10), "sg_iron")


def marker_board(g, z):
    """Exit: a blue square board with a white border."""
    x = -0.27
    g.box((x, PY, z), (0.04, 0.80, 0.80), "sg_blue")
    for dy, dz, sy, sz in ((0, 0.43, 0.92, 0.06), (0, -0.43, 0.92, 0.06), (0.43, 0, 0.06, 0.80), (-0.43, 0, 0.06, 0.80)):
        g.box((x, PY + dy, z + dz), (0.06, sy, sz), "sg_white")
    g.box((-0.18, PY, z), (0.16, 0.10, 0.10), "sg_iron")


def block_post(entry=False, exit_=False):
    g = C.Geo()
    foot(g)
    bands = [(0.7, "sg_black")]
    if exit_:
        bands += [(1.9, "sg_cream"), (3.25, "sg_blue")]
    if entry:
        bands += [(3.3, "sg_cream"), (4.6, "sg_yellow")]
    bands += [(6.45, "sg_cream")]
    square_post(g, PY, 0.12, 6.45, 0.32, 0.22, bands)
    # cap and finial
    g.box((0, PY, 6.49), (0.30, 0.30, 0.08), "sg_black")
    finial(g, 6.53, "sg_black")
    lamp(g)
    balance_lever(g)
    ladder(g, 0.12, 5.35)
    # a small standing plate under the lamp for the lamp man, on the track side
    g.box((0.05, PY + 0.36, 5.05), (0.55, 0.50, 0.04), "sg_iron")
    for dx in (-0.2, 0.3):
        rod(g, (dx, PY + 0.58, 5.07), (dx, PY + 0.58, 5.32), 0.01, "sg_iron")
    rod(g, (-0.2, PY + 0.58, 5.32), (0.3, PY + 0.58, 5.32), 0.01, "sg_iron")
    if entry:
        marker_disc(g, 3.95)
    if exit_:
        marker_board(g, 2.55)
    return g


def lattice_post(oneway=False):
    g = C.Geo()
    foot(g, 0.95)
    z0, z1 = 0.18, 6.55
    w0, w1 = 0.50, 0.26
    g.box((0, PY, 0.20), (0.62, 0.62, 0.05), "sg_iron")
    hw = lambda z: (w0 + (w1 - w0) * (z - z0) / (z1 - z0)) / 2
    corners = ((-1, -1), (1, -1), (1, 1), (-1, 1))
    ZW = 1.20                       # above its foot the lattice is painted cream: a wide bright post that reads from far (dark green it vanished into the grass)
    col = lambda z: "sg_green" if z < ZW else "sg_cream"
    for sx, sy in corners:
        pm = (sx * hw(ZW), PY + sy * hw(ZW), ZW)
        rod(g, (sx * hw(z0), PY + sy * hw(z0), z0), pm, 0.032, "sg_green")
        rod(g, pm, (sx * hw(z1), PY + sy * hw(z1), z1), 0.034, "sg_cream")
    # lattice on the four faces, battens every few panels
    n = 14
    zs = [z0 + (z1 - z0) * k / n for k in range(n + 1)]
    for f in range(4):
        (ax, ay), (bx, by) = corners[f], corners[(f + 1) % 4]
        for k in range(n):
            za, zb = zs[k], zs[k + 1]
            pa = np.array([ax * hw(za), PY + ay * hw(za), za]) if k % 2 == 0 else np.array([bx * hw(za), PY + by * hw(za), za])
            pb = np.array([bx * hw(zb), PY + by * hw(zb), zb]) if k % 2 == 0 else np.array([ax * hw(zb), PY + ay * hw(zb), zb])
            rod(g, pa, pb, 0.016, col((za + zb) / 2))
            if k % 4 == 0:
                rod(g, (ax * hw(za), PY + ay * hw(za), za), (bx * hw(za), PY + by * hw(za), za), 0.02, col(za))
    # cap plate, a cornice and a gilt finial
    g.box((0, PY, z1 + 0.03), (0.40, 0.40, 0.06), "sg_black")
    g.box((0, PY, z1 + 0.10), (0.30, 0.30, 0.08), "sg_black")
    # a cream panel inside the head of the lattice, so the head reads as one bright block from far
    g.box((0, PY, (ZW + z1) / 2 + 0.15), (0.22, 0.22, z1 - ZW - 0.3), "sg_cream")
    finial(g, z1 + 0.14, "sg_gilt", tall=True)
    # a solid shaft behind the spindle so the bearing has something to sit on
    g.box((0, PY, SPINDLE[2]), (0.30, 0.30, 0.5), "sg_cream")
    lamp(g)
    balance_lever(g, x=-0.27)
    ladder(g, 0.2, 5.0, x=0.42)
    # the lamp platform with a railing, on the track side and the back
    g.box((0.10, PY + 0.22, 5.0), (0.85, 0.84, 0.05), "sg_iron")
    for (xa, ya), (xb, yb) in (((-0.32, 0.60), (0.52, 0.60)), ((0.52, 0.60), (0.52, -0.17))):
        rod(g, (xa, PY + ya, 5.62), (xb, PY + yb, 5.62), 0.012, "sg_iron")
        for (x, y) in ((xa, ya), (xb, yb)):
            rod(g, (x, PY + y, 5.02), (x, PY + y, 5.62), 0.012, "sg_iron")
    if oneway:
        arrow_vane(g, z1 + 1.12)
        arrow_board(g, 4.45)
    return g


def prism_flat(g, outline, z0, z1, top, side):
    """A flat convex shape (outline CCW from above) between z0 and z1."""
    lo = [np.array([x, y, z0]) for x, y in outline]
    hi = [np.array([x, y, z1]) for x, y in outline]
    n = len(outline)
    for k in range(n):
        k2 = (k + 1) % n
        mid = (lo[k] + lo[k2]) / 2
        cen = np.mean(lo, axis=0)
        face_out(g, [lo[k], lo[k2], hi[k2], hi[k]], side, mid - cen)
    face_out(g, hi, top, (0, 0, 1))
    face_out(g, lo, side, (0, 0, -1))


def arrow_vane(g, z):
    """One way: a white arrow lying flat over the finial, pointing +X, with a black outline under it."""
    for dz, grow, slot in ((0.0, 0.07, "sg_white"), (0.045, 0.0, "sg_red")):
        shaft = [(-0.95 - grow, -0.15 - grow), (0.30, -0.15 - grow), (0.30, 0.15 + grow), (-0.95 - grow, 0.15 + grow)]
        head = [(0.25, -0.48 - grow), (1.00 + grow * 1.6, 0.0), (0.25, 0.48 + grow)]
        tail = [(-0.95 - grow, -0.30 - grow), (-0.66 + grow, -0.30 - grow), (-0.66 + grow, 0.30 + grow), (-0.95 - grow, 0.30 + grow)]
        for o in (shaft, head, tail):
            prism_flat(g, [(x, PY + y) for x, y in o], z + dz, z + dz + 0.045, slot, "sg_black")
    rod(g, (0, PY, z - 0.25), (0, PY, z), 0.03, "sg_gilt", n=8)


def arrow_board(g, z):
    """A small black board with a white arrow pointing +X, under the lamp, seen from the side of the line."""
    x = -0.30
    g.box((x, PY, z), (0.04, 0.10, 0.40), "sg_iron")
    bx, by = 0.0, PY - 0.33
    g.box((bx, by, z), (0.80, 0.035, 0.38), "sg_black")
    for s in (1, -1):
        yy = by + s * 0.02
        face_out(g, [(-0.30, yy, z - 0.05), (0.12, yy, z - 0.05), (0.12, yy, z + 0.05), (-0.30, yy, z + 0.05)], "sg_red", (0, s, 0))
        face_out(g, [(0.10, yy, z - 0.14), (0.32, yy, z), (0.10, yy, z + 0.14)], "sg_red", (0, s, 0))
    g.box((0.0, PY - 0.24, z), (0.1, 0.16, 0.08), "sg_iron")


def glow(slot):
    g = C.Geo()
    lx, ly, lz = LENS
    prof = [(0.0, lx - 0.11), (0.06, lx - 0.095), (0.095, lx - 0.06), (0.115, lx - 0.025), (0.12, lx + 0.005)]
    g.lathe(prof, slot, axis="x", center=(0, ly, lz), n=16, smooth=True)
    return g


ASSETS = {
    "sg_block_post": lambda: block_post(),
    "sg_entry_post": lambda: block_post(entry=True),
    "sg_exit_post": lambda: block_post(exit_=True),
    "sg_combo_post": lambda: block_post(entry=True, exit_=True),
    "sg_path_post": lambda: lattice_post(),
    "sg_path_oneway_post": lambda: lattice_post(oneway=True),
    "sg_block_arm": lambda: arm("block"),
    "sg_path_arm": lambda: arm("path"),
    "sg_lamp_red": lambda: glow("sg_lamp_red"),
    "sg_lamp_green": lambda: glow("sg_lamp_green"),
}


def export_all():
    for name, fn in ASSETS.items():
        g = fn()
        meta = {"origin": "post frame: track centre line on the formation, +X the direction of travel governed; post at y = %.2f" % PY}
        if name.endswith("_arm"):
            meta = {"origin": "the spindle; place at the post's transform + spindle_in_post_frame", "spindle_in_post_frame": list(SPINDLE),
                    "clear": "free end (-Y) up 45 degrees: Blender rotation -45 about X; Unreal FRotator(0, 0, -45)"}
        C.export_asset(g.to_object(name), name, meta)


# ------------------------------------------------------------------ review

def place(name, x, y, yaw=0.0, arm_deg=0.0, z=0.0):
    import bpy
    from mathutils import Matrix
    cache = place.__dict__.setdefault("cache", {})
    if name not in cache:
        cache[name] = ASSETS[name]().to_object("_" + name).data
    ob = bpy.data.objects.new(name, cache[name])
    bpy.context.scene.collection.objects.link(ob)
    ob.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(yaw, 4, "Z")
    return ob


def review():
    """The six on a straight line, each with its arm, half at danger and half clear, from the game camera."""
    import bpy
    from mathutils import Matrix
    import review as R
    C.clear_scene()
    R.ground(-4, -2, 8, 4, lambda px, py: 0)
    R.place(R.layout([[(x, .5) for x in range(-4, 4)]], lambda px, py: 0))
    R.place(R.layout([[(x, -1.5) for x in range(-4, 4)]], lambda px, py: 0), prefix="trk2")
    kinds = [("block", "sg_block_arm"), ("entry", "sg_block_arm"), ("exit", "sg_block_arm"), ("combo", "sg_block_arm"),
             ("path", "sg_path_arm"), ("path_oneway", "sg_path_arm")]
    for i, (k, armn) in enumerate(kinds):
        for row, (ty, clear, yaw) in enumerate(((8.0, False, 0.0), (-24.0, True, math.pi))):
            x = -40.0 + 16.0 * i
            post = place(f"sg_{k}_post", x, ty, yaw)
            a = place(armn, 0, 0)
            a.matrix_world = post.matrix_world @ Matrix.Translation(SPINDLE) @ Matrix.Rotation(math.radians(-45 if clear else 0), 4, "X")
            place("sg_lamp_green" if clear else "sg_lamp_red", 0, 0).matrix_world = post.matrix_world
    for o in bpy.data.objects:
        if o.name.startswith("_"):
            o.hide_render = True
    C.review_world(sun_el=35.0, sun_az=130.0)
    out = os.path.join(C.OUT, "signals")
    for name, tgt, w, yaw in (("sig_12", (-8.0, -8.0, 2.0), 192.0, -30.0), ("sig_40", (-8.0, -8.0, 2.0), 640.0, -30.0),
                              ("sig_close", (-24.0, 6.0, 4.0), 22.0, -35.0), ("sig_close_path", (24.0, 6.0, 4.0), 22.0, -35.0),
                              ("sig_close_back", (-8.0, -22.0, 4.0), 40.0, 150.0), ("sig_12_yaw90", (-8.0, -8.0, 2.0), 192.0, 60.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=96, label="art-rail")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for a in argv:
        if a.startswith("export="):
            C.EXPORT = os.path.join(a.split("=", 1)[1], "tiles")
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
