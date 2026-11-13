"""windmill_tower_a: the tower mill on the knoll. A tapering whitewashed brick tower on a tarred plinth, a boarded ogee cap,
a reefing gallery, four lattice sails (two clothed) and a fantail.

Moving parts (rotors): the sails turn about the windshaft, which is tilted 8 degrees up from horizontal toward the street
(-Y); the fantail turns about X. The sails are about 22 m across and sweep outside the 2 x 2 tile footprint.
"""
import math
import random

import numpy as np

import mats
import vg
from lib.sdf import Noise

Z = np.array([0.0, 0.0, 1.0])
NZ = Noise(23)
WHITE = mats.srgb("#EEE9DC")
TAR = (0.22, 0.21, 0.21)          # tint of the brick: tarred
CAP = (0.72, 0.62, 0.56)           # tint of the timber swatch: weathered boards
SAILWHITE = mats.srgb("#F1EDE2")
CANVAS = mats.srgb("#E3D7B8")

H_CURB = 13.4
R_BASE, R_TOP = 3.45, 2.25
TILT = 8.0
HUB = (0.0, -3.25, 14.55)
FAN = (0.0, 4.35, 16.05)


def radius(z):
    return R_BASE + (R_TOP - R_BASE) * min(max(z / H_CURB, 0.0), 1.0)


def _on_tower(g, ang_deg, z, proud=0.0):
    """A frame on the tower's surface at an angle (0 = street side, -Y; clockwise seen from above) and height:
    x along the wall, y into it, z up the batter."""
    a = math.radians(ang_deg)
    out = np.array([-math.sin(a), -math.cos(a), 0.0])
    r = radius(z) + proud
    p = out * r + Z * z
    slope = (R_BASE - R_TOP) / H_CURB
    up = Z - out * slope
    up /= np.linalg.norm(up)
    xdir = np.cross(-out, up)
    xdir /= np.linalg.norm(xdir)
    ydir = np.cross(up, xdir)
    return vg.frame(p, xdir, ydir, up)


def _window(g, ang, z, rng, w=0.62, h=0.95):
    g.push(_on_tower(g, ang, z))
    # a brick-arched surround standing proud of the whitewash, the sash deep inside it
    g.box((-w / 2 - 0.1, -0.1, -0.1), (w / 2 + 0.1, 0.3, 0.0), "m_ashlar_trim", mats.STONE_GREY, bevel=True)
    for sx in (-1, 1):
        g.box((sx * (w / 2 + 0.05) - 0.05, -0.02, 0.0), (sx * (w / 2 + 0.05) + 0.05, 0.3, h), "m_brick_lime", (1.0, 1.0, 1.0), bevel=True)
    n = 7
    for i in range(n):
        a0, a1 = -w / 2 - 0.1 + (w + 0.2) * i / n, -w / 2 - 0.1 + (w + 0.2) * (i + 1) / n
        g.box((a0 + 0.004, -0.027, h), (a1 - 0.004, 0.3, h + 0.2), "m_brick_red", vg.tint((0.97, 0.93, 0.9), rng, 0.07, 0.02), uvrot=True)
    import parts as pt
    # the wall is cut away behind the surround: the sash sits 11 cm inside it, dark behind the glass
    g.quad((-w / 2 - 0.02, 0.27, -0.02), (w / 2 + 0.02, 0.27, -0.02), (w / 2 + 0.02, 0.27, h + 0.02), (-w / 2 - 0.02, 0.27, h + 0.02), "nosnow_interior", mats.DARK)
    g.quad((-w / 2 + 0.04, 0.128, 0.04), (w / 2 - 0.04, 0.128, 0.04), (w / 2 - 0.04, 0.128, h - 0.04), (-w / 2 + 0.04, 0.128, h - 0.04), "glass_window")
    pt._ring(g, -w / 2, w / 2, 0.0, h, 0.11, 0.16, 0.05, "m_paint", mats.WHITE)
    g.box((-0.011, 0.112, 0.05), (0.011, 0.135, h - 0.05), "m_paint", mats.WHITE)
    for zz in (h * 0.36, h * 0.68):
        g.box((-w / 2 + 0.05, 0.112, zz - 0.011), (w / 2 - 0.05, 0.135, zz + 0.011), "m_paint", mats.WHITE)
    g.pop()


def _door(g, ang, z, rng, w=1.05, h=2.0, col=None, anchor=None):
    col = col or mats.DOOR["bottle"]
    g.push(_on_tower(g, ang, z))
    for sx in (-1, 1):
        g.box((sx * (w / 2 + 0.09) - 0.09, -0.03, -0.05), (sx * (w / 2 + 0.09) + 0.09, 0.4, h), "m_brick_red", (1.0, 1.0, 1.0), bevel=True, uvoff=(rng.uniform(0, 1), 0))
    n = 11
    for i in range(n):
        a0, a1 = -w / 2 - 0.18 + (w + 0.36) * i / n, -w / 2 - 0.18 + (w + 0.36) * (i + 1) / n
        g.box((a0 + 0.004, -0.036, h), (a1 - 0.004, 0.4, h + 0.24), "m_brick_red", vg.tint((0.97, 0.93, 0.9), rng, 0.07, 0.02), uvrot=True)
    g.box((-w / 2, 0.14, 0.0), (w / 2, 0.2, h), "m_paint", tuple(c * 0.8 for c in col))
    nb = 5
    for i in range(nb):
        a, b = -w / 2 + w * i / nb + 0.005, -w / 2 + w * (i + 1) / nb - 0.005
        g.box((a, 0.125, 0.02), (b, 0.14, h - 0.02), "m_paint", vg.tint(col, rng, 0.06, 0.01))
        hh = rng.uniform(0.06, 0.2)
        g.box((a, 0.121, 0.02), (b, 0.126, 0.02 + hh), "m_timber_bare", vg.tint((0.9, 0.88, 0.85), rng, 0.08, 0.02))      # paint gone at the foot
    for zb in (0.3, h - 0.4):
        g.box((-w / 2 + 0.03, 0.113, zb), (w / 2 - 0.03, 0.125, zb + 0.08), "m_iron", mats.IRON)
    if anchor:
        g.box((-w / 2 - 0.3, -0.75, -0.3), (w / 2 + 0.3, 0.2, -0.02), "m_ashlar_trim", mats.STONE_GREY, bevel=True)
        g.box((-w / 2 - 0.5, -1.1, -0.45), (w / 2 + 0.5, 0.2, -0.19), "m_ashlar_trim", tuple(c * 0.95 for c in mats.STONE_GREY), bevel=True)
        g.anchor(anchor, (0, -1.2, -0.2))
    g.pop()


def sails():
    """The sail cross, modelled with the windshaft along local -Y, then tilted. Origin at the hub centre."""
    g = vg.Geo(77)
    rng = random.Random(77)
    R, r0 = 10.9, 2.3
    tilt = np.eye(4)
    c, s = math.cos(math.radians(-TILT)), math.sin(math.radians(-TILT))
    tilt[1, 1], tilt[1, 2], tilt[2, 1], tilt[2, 2] = c, -s, s, c
    g.push(tilt)
    # the poll end: an iron cross-box the stocks pass through, on the windshaft
    g.box((-0.36, -0.3, -0.36), (0.36, 0.3, 0.36), "m_iron", mats.IRON, bevel=True)
    g.push(vg.frame((0, 0.25, 0), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, 0.0), (0.24, 0.0), (0.26, 0.9), (0.3, 1.5), (0.0, 1.5)], 12, "m_timber", (0.5, 0.46, 0.44))
    g.pop()
    for k in range(4):
        rot = np.eye(4)
        a = math.radians(90 * k)
        rot[0, 0], rot[0, 2], rot[2, 0], rot[2, 2] = math.cos(a), math.sin(a), -math.sin(a), math.cos(a)
        g.push(rot)
        # the stock, tapering to the tip
        g.beam((0, -0.02, 0.0), (0, -0.02, R + 0.15), 0.27, 0.23, "m_paint", SAILWHITE, up=(0, 1, 0), taper=0.5, bevel=True)
        # weather: the whole frame is pitched a little about the stock
        p = math.radians(-11.0)
        pm = np.eye(4)
        pm[0, 0], pm[0, 1], pm[1, 0], pm[1, 1] = math.cos(p), -math.sin(p), math.sin(p), math.cos(p)
        g.push(pm)
        wd0, wd1, lead = 1.95, 1.55, 0.38
        nb = int((R - r0) / 0.43)
        zs = [r0 + (R - r0) * i / nb for i in range(nb + 1)]
        wd = lambda z: wd0 + (wd1 - wd0) * (z - r0) / (R - r0)
        for z in zs:
            g.beam((-lead, -0.12, z), (wd(z), -0.12, z), 0.05, 0.035, "m_paint", vg.tint(SAILWHITE, rng, 0.04, 0.01), up=(0, 1, 0))
        for f in (1.0, 0.5):
            g.beam((wd0 * f, -0.12, r0), (wd1 * f, -0.12, R), 0.05, 0.045, "m_paint", SAILWHITE, up=(0, 1, 0), ext=(0.03, 0.03))
        g.beam((-lead, -0.12, r0), (-lead, -0.12, R), 0.035, 0.05, "m_paint", SAILWHITE, up=(0, 1, 0), ext=(0.03, 0.03))
        # the leading board
        g.hexa([(-lead, -0.15, r0), (-0.14, -0.15, r0), (-0.14, -0.135, r0), (-lead, -0.135, r0), (-lead, -0.15, R), (-0.14, -0.15, R), (-0.14, -0.135, R), (-lead, -0.135, R)],
               "m_paint", SAILWHITE)
        if k % 2 == 0:
            # canvas, set full: it bellies between the sail bars
            verts, faces, cols = [], [], []
            for i, z in enumerate(zs):
                for zz, bel in ((z, 0.0), ((z + zs[i + 1]) / 2 if i < nb else z, 0.045)):
                    if i == nb and bel:
                        continue
                    for x in (0.02, wd(zz) * 0.5, wd(zz) - 0.02):
                        b2 = bel * (1.0 if 0.1 < x < wd(zz) - 0.1 else 0.3)
                        verts.append((x, -0.15 + b2 * 0.0 - 0.012 + b2, zz))
                        cols.append(np.array(CANVAS) * (1.0 - 1.6 * b2 + rng.uniform(-0.03, 0.03)))
            rows = len(verts) // 3
            for r in range(rows - 1):
                for q in range(2):
                    a0 = r * 3 + q
                    faces.append((a0, a0 + 1, a0 + 4, a0 + 3))
            g.add(verts, faces, "m_matte", np.array(cols))
            # the back of the cloth: its own faces, a hair behind
            g.add([(x, y + 0.006, z) for x, y, z in verts], [tuple(reversed(f)) for f in faces], "m_matte", np.array(cols) * 0.85)
        g.pop()
        g.pop()
    g.pop()
    return g


def fantail():
    """The fan: eight pitched blades on a hub, spinning about X. Origin at the hub centre."""
    g = vg.Geo(78)
    rng = random.Random(78)
    g.push(vg.frame((-0.2, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, 0.0), (0.16, 0.0), (0.18, 0.2), (0.16, 0.4), (0.0, 0.4)], 10, "m_iron", mats.IRON)
    g.pop()
    n = 8
    for k in range(n):
        a = 2 * math.pi * k / n
        rot = np.eye(4)
        rot[1, 1], rot[1, 2], rot[2, 1], rot[2, 2] = math.cos(a), -math.sin(a), math.sin(a), math.cos(a)
        g.push(rot)
        g.beam((0, 0, 0.1), (0, 0, 1.4), 0.05, 0.05, "m_paint", SAILWHITE)
        p = math.radians(32)
        pm = np.eye(4)
        pm[0, 0], pm[0, 1], pm[1, 0], pm[1, 1] = math.cos(p), -math.sin(p), math.sin(p), math.cos(p)
        g.push(pm)
        g.box((-0.012, -0.2, 0.42), (0.012, 0.2, 1.22), "m_paint", vg.tint(SAILWHITE, rng, 0.03, 0.01))
        g.box((-0.014, -0.2, 1.22), (0.014, 0.2, 1.42), "m_paint", mats.srgb("#B5332A"))
        g.pop()
        g.pop()
    return g


def build_windmill(seed=9):
    rng = random.Random(seed)
    g = vg.Geo(seed)
    # ------------------------------------------------------------ the tower: a lathe with an airbrushed skin
    zg = 4.55
    doors = [(38, 0.32, 1.05, 2.0, dict(anchor="door")), (218, 0.32, 0.95, 2.0, dict(col=mats.DOOR["bottle"])), (128, zg + 0.1, 0.85, 1.85, {})]
    wins = [(-52, 1.9), (128, 1.75), (308 - 90, 5.6), (38, 5.9), (-52, 8.3), (128, 8.6), (38, 10.9), (218, 10.9), (-10, 11.4)]
    WW, WH = 0.62, 0.95
    # every opening as (lathe angle in degrees, z0, z1, half width in metres): the wall is left out behind its surround
    holes = [((270.0 - a) % 360.0, z - 0.03, z + h + 0.03, w / 2 + 0.03) for (a, z, w, h, _k) in doors] + [((270.0 - a) % 360.0, z - 0.03, z + WH + 0.03, WW / 2 + 0.03) for (a, z) in wins]

    def col_at(a, z):
        if z <= 0.96:
            return np.array(TAR) * (1 + 0.15 * NZ.fbm(np.array([[math.cos(a) * 3, math.sin(a) * 3, z * 2]], np.float32), 2)[0])
        streak = NZ.fbm(np.array([[math.cos(a) * 9.0, math.sin(a) * 9.0, z * 0.18]], np.float32), 2)[0]
        patch = NZ.fbm(np.array([[math.cos(a) * 1.3 + 5, math.sin(a) * 1.3, z * 0.4]], np.float32), 2)[0]
        low = max(0.0, 1 - (z - 1.0) / 2.5)
        # rain runs down from the cap and from under the gallery: stronger streaks just below both
        drip = max(0.0, 1 - (H_CURB - z) / 3.5) + max(0.0, 1 - abs(4.0 - z) / 1.6) * (1.0 if z < 4.4 else 0.0)
        k = 1.0 - (0.06 + 0.12 * drip) * max(streak, 0) - 0.05 * patch - 0.1 * low * low
        return np.array((1.0, 1.0, 1.0)) * k * np.array([1.0, 1.0 - 0.02 * low, 1.0 - 0.06 * low])

    def arcs_at(za, zb, extra=0.0):
        """The parts of the full circle that are wall between za and zb: [(start, end)] in degrees."""
        cut = sorted((th, math.degrees((hw + extra) / radius(z0))) for (th, z0, z1, hw) in holes if z0 < zb - 1e-6 and z1 > za + 1e-6)
        if not cut:
            return [(0.0, 360.0)]
        out = []
        for i, (th, d) in enumerate(cut):
            nth, nd = cut[(i + 1) % len(cut)]
            t0, t1 = th + d, nth - nd + (360.0 if i == len(cut) - 1 else 0.0)
            if t1 - t0 > 1.0:
                out.append((t0, t1))
        return out

    def skin(prof, slot, za, zb, extra=0.0, col=None):
        for (t0, t1) in arcs_at(za, zb, extra):
            full = t1 - t0 >= 359.99
            n = max(2, int(round(48 * (t1 - t0) / 360.0)))
            ang = np.radians(np.linspace(t0, t1, n + 1))[:(n if full else n + 1)]
            cc = np.array([col if col is not None else col_at(a, z) for (_r, z) in prof for a in ang])
            g.lathe(prof, n, slot, cc, cap_ends=False, arc=(t0, t1), uvoff=(math.radians(t0) * R_BASE, prof[0][1] if col is None else 0.0))

    zs = {-0.15, 0.0, 0.95, 1.0, H_CURB} | {1.0 + (H_CURB - 1.0) * i / 30 for i in range(1, 30)}
    for (_th, z0, z1, _hw) in holes:
        zs |= {max(z0, -0.15), min(z1, H_CURB)}
    zs = sorted(zs)
    zz = [zs[0]]
    for z in zs[1:]:
        if z - zz[-1] > 0.04:
            zz.append(z)
        elif any(abs(z - h_[1]) < 1e-6 or abs(z - h_[2]) < 1e-6 for h_ in holes):
            zz[-1] = z       # an opening's edge wins over a plain ring that is almost on it
    for za, zb in zip(zz[:-1], zz[1:]):
        skin([(radius(za), za), (radius(zb), zb)], "m_brick_red" if zb <= 1.0 + 1e-6 else "m_brick_lime", za, zb)
    # raised brick bands (the lowest one stops at the doorways; the others pass clear of every opening)
    for z in (1.0, 4.35, 7.6, H_CURB - 0.35):
        r = radius(z)
        skin([(r + 0.012, z - 0.07), (r + 0.045, z - 0.05), (r + 0.045, z + 0.05), (r + 0.008, z + 0.08)], "m_brick_red" if z < 1.1 else "m_brick_lime", z - 0.07, z + 0.08, extra=0.2,
             col=TAR if z < 1.1 else (0.95, 0.95, 0.95))
    # ------------------------------------------------------------ doors and windows, staggered up the tower, set into the wall
    for (a, z, w, h, kw) in doors:
        _door(g, a, z, rng, w=w, h=h, **kw)
    for (a, z) in wins:
        _window(g, a, z, rng, w=WW, h=WH)
    # ------------------------------------------------------------ the gallery
    rg0, rg1 = radius(zg) - 0.05, radius(zg) + 1.38
    g.lathe([(rg0, zg - 0.09), (rg1, zg - 0.09), (rg1, zg), (rg0, zg)], 24, "m_timber", (0.78, 0.74, 0.68), cap_ends=False)
    nposts = 24
    for i in range(nposts):
        a = 2 * math.pi * (i + 0.5) / nposts
        ca, sa = math.cos(a), math.sin(a)
        lean = rng.uniform(-0.01, 0.01)
        g.beam((rg1 * ca - 0.06 * ca, rg1 * sa - 0.06 * sa, zg), ((rg1 - 0.06 + lean) * ca, (rg1 - 0.06 + lean) * sa, zg + 1.05), 0.075, 0.075, "m_paint", mats.WHITE, up=(ca, sa, 0))
        # deck boards read as radial joints
        g.beam((rg0 * ca, rg0 * sa, zg + 0.004), (rg1 * ca, rg1 * sa, zg + 0.004), 0.012, 0.01, "m_paint", (0.08, 0.07, 0.06), up=Z)
        if i % 2 == 0:
            # raking struts down to the tower
            zt = zg - 1.75
            rt = radius(zt) - 0.05
            g.beam(((rg1 - 0.15) * ca, (rg1 - 0.15) * sa, zg - 0.09), (rt * ca, rt * sa, zt), 0.11, 0.13, "m_timber", (0.7, 0.66, 0.6), up=Z)
            g.beam((rg0 * ca, rg0 * sa, zg - 0.16), ((rg1 - 0.02) * ca, (rg1 - 0.02) * sa, zg - 0.16), 0.1, 0.14, "m_timber", (0.7, 0.66, 0.6), up=Z)
    for (zz, rr) in ((zg + 1.05, 0.04), (zg + 0.55, 0.028)):
        ring = [((rg1 - 0.06) * math.cos(2 * math.pi * i / 48), (rg1 - 0.06) * math.sin(2 * math.pi * i / 48), zz) for i in range(49)]
        g.tube(ring, rr, "m_paint", mats.WHITE, segs=6)
    # ------------------------------------------------------------ the cap: a boarded ogee with a ball finial
    zc = H_CURB
    g.lathe([(R_TOP + 0.12, zc - 0.45), (R_TOP + 0.3, zc - 0.42), (R_TOP + 0.3, zc + 0.02)], 32, "m_timber", tuple(c * 0.9 for c in CAP), cap_ends=False)
    ogee = [(2.72, 0.0), (2.74, 0.1), (2.66, 0.4), (2.48, 0.8), (2.1, 1.25), (1.5, 1.65), (0.95, 1.95), (0.6, 2.35), (0.42, 2.85), (0.34, 3.3), (0.3, 3.55), (0.0, 3.6)]
    g.lathe([(r, zc + z) for r, z in ogee], 32, "m_timber", CAP, cap_ends=False)
    for i in range(28):
        a = 2 * math.pi * (i + 0.5) / 28
        pts = [((r + 0.008) * math.cos(a), (r + 0.008) * math.sin(a), zc + z) for r, z in ogee[:-1]]
        g.tube(pts, 0.022, "m_timber", tuple(min(c * 1.2, 1.0) for c in CAP), segs=4)
    g.lathe([(0.0, 0.0), (0.12, 0.02), (0.14, 0.2), (0.3, 0.42), (0.34, 0.62), (0.26, 0.82), (0.1, 0.95), (0.05, 1.3), (0.0, 1.32)], 12, "m_brass", mats.BRASS, center=(0, 0, zc + 3.5))
    # the breast of the cap, where the windshaft comes out, and its weather beam
    hx, hy, hz = HUB
    g.box((-0.75, -R_TOP - 0.5, zc + 0.15), (0.75, -1.2, zc + 1.75), "m_timber", tuple(c * 0.92 for c in CAP), bevel=True)
    g.box((-1.3, -R_TOP - 0.62, zc + 0.02), (1.3, -R_TOP - 0.36, zc + 0.3), "m_paint", mats.WHITE, bevel=True)
    # ------------------------------------------------------------ the fantail's frame behind the cap
    fx, fy, fz = FAN
    for sx in (-1, 1):
        g.beam((sx * 0.95, 1.4, zc + 0.5), (sx * 0.62, fy + 0.25, fz + 0.1), 0.12, 0.14, "m_timber", (1.0, 0.92, 0.82), up=Z, bevel=True)
        g.beam((sx * 0.95, 2.0, zc + 0.1), (sx * 0.62, fy - 0.9, zc + 0.1), 0.1, 0.12, "m_timber", (1.0, 0.92, 0.82), up=Z)
        g.beam((sx * 0.62, fy - 0.9, zc + 0.1), (sx * 0.62, fy + 0.05, fz - 0.15), 0.09, 0.1, "m_timber", (1.0, 0.92, 0.82), up=(0, 1, 0))
        g.box((sx * 0.62 - 0.07, fy - 0.12, fz - 0.14), (sx * 0.62 + 0.07, fy + 0.12, fz + 0.14), "m_iron", mats.IRON)
    g.beam((-0.62, fy - 0.9, zc + 0.1), (0.62, fy - 0.9, zc + 0.1), 0.09, 0.1, "m_timber", (1.0, 0.92, 0.82), up=Z)
    g.beam((-0.7, fy, fz), (0.7, fy, fz), 0.06, 0.06, "m_iron", mats.IRON, up=Z)
    # ------------------------------------------------------------ at the foot: a cobbled apron, millstones, sacks
    g.lathe([(R_BASE + 0.02, -0.12), (R_BASE + 1.9, -0.12), (R_BASE + 1.9, 0.04), (R_BASE + 0.02, 0.05)], 36, "m_cobble", (0.95, 0.93, 0.9), cap_ends=False)
    for (ang, lean) in ((75, 22), (98, 30)):
        a = math.radians(ang)
        out = np.array([-math.sin(a), -math.cos(a), 0.0])
        p = out * (R_BASE + 0.42) + Z * 0.62
        tang = np.cross(Z, out)
        axis = out * math.cos(math.radians(lean)) + Z * math.sin(math.radians(lean))
        g.push(vg.frame(p, tang, np.cross(axis, tang), axis))
        g.lathe([(0.12, -0.08), (0.62, -0.08), (0.64, -0.05), (0.64, 0.05), (0.62, 0.08), (0.12, 0.08), (0.12, -0.08)], 20, "m_ashlar_trim", vg.tint(mats.STONE_GREY, rng, 0.06, 0.02),
                cap_ends=False)
        g.pop()
    for (ang, dr, rz) in ((20, 0.5, 10), (26, 0.95, 70), (14, 1.0, -30)):
        a = math.radians(ang)
        px, py = -math.sin(a) * (R_BASE + dr), -math.cos(a) * (R_BASE + dr)
        g.push(vg.translate(px, py, 0.05) @ vg.rot_z(rz))
        g.blob((0, 0, 0.2), (0.42, 0.27, 0.2), "m_matte", vg.tint(mats.srgb("#D8CBA8"), rng, 0.06, 0.02), seed=rng.randrange(999), detail=1, lump=0.12, flat_base=0.1)
        g.pop()
    return {"main": g, "parts": [
        dict(mesh="windmill_tower_a_sails", kind="rotor", at=[round(v, 3) for v in HUB], axis=[0.0, round(-math.cos(math.radians(TILT)), 4), round(math.sin(math.radians(TILT)), 4)],
             radius=11.05, geo=sails(), show_deg=28.0, axis_vec=(0.0, -math.cos(math.radians(TILT)), math.sin(math.radians(TILT))),
             note="the sail cross; spins about the windshaft, which rises 8 degrees toward -Y. Anticlockwise seen from the street. The tips reach x = +/-11 m: about 3 m beyond the 16 m tile block on each side"),
        dict(mesh="windmill_tower_a_fantail", kind="rotor", at=[round(v, 3) for v in FAN], axis=[1.0, 0.0, 0.0], radius=1.45, geo=fantail(), show_deg=10.0, axis_vec=(1.0, 0.0, 0.0),
             note="the fantail behind the cap; spins fast about X when the wind shifts, slowly otherwise")]}
