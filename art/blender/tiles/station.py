"""The station kit and the depot of step 1b (the notes of step 1b-assets): platform halves and ends, fences, canopies,
lamps, benches, nameboards, the station building and the engine shed, around 1900.

Pivots (the contract): every platform part at the tile's centre on the track formation, +X along the station, authored
for the FRONT half of the tile (x 0..8 m); `_l` parts on the left (+Y), `_r` the mirror. The back half of a tile is the
same parts turned 180 degrees with left and right swapped. The depot: the tile's centre on the floor, doors to +X.

Usage: bl.sh <label> art/blender/tiles/station.py [export] [review] [only=<prefix>]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

T = C.TILE
P = 0.95            # platform top above the formation
Y0 = 1.75           # platform face from the track's centre line
FACE_BOT = -0.30    # face walls reach below the formation so nothing floats
RAMP_X = 5.3        # an end slab's ramp starts here and reaches the formation at x = 8

# the station's palette (sRGB, roughness, metallic) and review textures; the Unreal side sets the same up from the glb
C.PALETTE.update({
    "st_paving": ((0.66, 0.58, 0.46), 0.92, 0.0),
    "st_plat_body": ((0.47, 0.37, 0.33), 0.9, 0.0),
    "st_glazing": ((0.27, 0.33, 0.37), 0.35, 0.0),
    "st_coping": ((0.84, 0.81, 0.74), 0.88, 0.0),
    "st_edge_line": ((0.90, 0.89, 0.84), 0.8, 0.0),
    "st_brick": ((0.52, 0.30, 0.23), 0.9, 0.0),
    "st_brick_dark": ((0.36, 0.22, 0.18), 0.9, 0.0),
    "st_dressing": ((0.80, 0.75, 0.64), 0.88, 0.0),
    "st_slate": ((0.37, 0.39, 0.43), 0.8, 0.0),
    "st_ridge": ((0.50, 0.30, 0.22), 0.8, 0.0),
    "st_paint_green": ((0.19, 0.31, 0.23), 0.55, 0.0),
    "st_paint_cream": ((0.87, 0.83, 0.72), 0.6, 0.0),
    "st_window": ((0.11, 0.13, 0.15), 0.2, 0.0),
    "st_rooflight": ((0.20, 0.23, 0.25), 0.55, 0.0),
    "st_canopy_roof": ((0.47, 0.49, 0.51), 0.6, 0.15),
    "st_iron": ((0.17, 0.18, 0.18), 0.6, 0.3),
    "st_wood": ((0.56, 0.41, 0.27), 0.8, 0.0),
    "st_hedge": ((0.26, 0.37, 0.15), 0.9, 0.0),
    "st_lamp_glass": ((0.96, 0.93, 0.80), 0.3, 0.0),
    "st_clock_face": ((0.94, 0.92, 0.86), 0.5, 0.0),
    "st_terracotta": ((0.66, 0.38, 0.25), 0.85, 0.0),
    "st_gold": ((0.74, 0.58, 0.30), 0.4, 0.8),
    "st_flower": ((0.72, 0.24, 0.26), 0.8, 0.0),
    "st_flower_w": ((0.92, 0.88, 0.70), 0.8, 0.0),
    "st_flower_y": ((0.86, 0.70, 0.24), 0.8, 0.0),
    "st_flower_b": ((0.42, 0.40, 0.66), 0.8, 0.0),
    "st_soil": ((0.25, 0.19, 0.14), 0.95, 0.0),
    "st_poster": ((0.90, 0.87, 0.78), 0.7, 0.0),
    "st_whitewash": ((0.80, 0.78, 0.72), 0.9, 0.0),
    "dp_ash": ((0.36, 0.35, 0.34), 0.95, 0.0),
    "st_floor_dark": ((0.16, 0.15, 0.14), 0.95, 0.0),
    "dp_yard": ((0.40, 0.37, 0.33), 0.95, 0.0),
    "dp_door": ((0.42, 0.20, 0.15), 0.7, 0.0),
    "vh_coal": ((0.09, 0.09, 0.095), 0.7, 0.0),
})
C.REVIEW_TEX.update({"st_plat_body": ("tex_plat_pavior", 4.0, 1.0), "st_paving": ("tex_paving", 4.0, 0.7), "st_brick": ("tex_brick", 2.0), "st_brick_dark": ("tex_brick", 2.0),
                     "st_slate": ("tex_slate", 2.0), "dp_yard": ("tex_ballast", 2.0, 0.6)})


# ------------------------------------------------------------------ helpers

def mirror_y(g):
    """The mirror of a part across the track (y -> -y), faces turned so they still face out."""
    m = C.Geo()
    m.v = [(x, -y, z) for x, y, z in g.v]
    m.f = [(tuple(reversed(idx)), s, list(reversed(uvs)), col, sm) for idx, s, uvs, col, sm in g.f]
    return m


def quad(g, a, b, c, d, slot, col=(1, 1, 1)):
    g.poly([a, b, c, d], slot, col=col)


def tone(rng, lo=0.92, hi=1.06):
    t = float(rng.uniform(lo, hi))
    return (t, t, t)


def bar(g, p0, p1, w, h, slot, col=(1, 1, 1)):
    """A rectangular bar from p0 to p1 (w across horizontally, h across the other way)."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    d = p1 - p0
    ln = float(np.linalg.norm(d))
    ax = d / ln
    side = np.cross([0, 0, 1.0], ax)
    if np.linalg.norm(side) < 1e-6:
        side = np.array([1.0, 0, 0])
    side /= np.linalg.norm(side)
    up = np.cross(ax, side)
    mid = (p0 + p1) / 2
    xf = lambda q: mid + q[0] * ax + q[1] * side + q[2] * up
    g.box((0, 0, 0), (ln, w, h), slot, xf=xf, col=col)


def zigzag_strip(g, x0, x1, y, z_top, depth, teeth_w, slot, facing=-1, thick=0.03):
    """A valance: a board along X at y hanging from z_top, its lower edge cut in V-teeth; two faces back to back plus
    a top edge. facing -1: the front face looks to -Y."""
    n = max(1, int(round((x1 - x0) / teeth_w)))
    tw = (x1 - x0) / n
    body = depth * 0.55
    for side, yy in ((facing, y + facing * thick / 2), (-facing, y - facing * thick / 2)):
        pts = [(x0, yy, z_top)]
        pts.append((x0, yy, z_top - depth))
        for k in range(n):
            xa = x0 + k * tw
            pts.append((xa + tw / 2, yy, z_top - body))
            pts.append((xa + tw, yy, z_top - depth))
        pts.append((x1, yy, z_top))
        # the outline goes clockwise seen from -Y: reverse it for the +Y face
        if side > 0:
            pts = pts[::-1]
        # the face polygon of a sawtooth is concave: fan it from points on the top edge instead
        top_pts = []
        for k in range(n + 1):
            top_pts.append((x0 + k * tw, yy, z_top))
        for k in range(n):
            xa = x0 + k * tw
            a = (xa, yy, z_top)
            b = (xa + tw, yy, z_top)
            lo0 = (xa, yy, z_top - depth)
            mid = (xa + tw / 2, yy, z_top - body)
            lo1 = (xa + tw, yy, z_top - depth)
            poly = [a, lo0, mid, lo1, b]
            if side < 0:
                g.poly(poly, slot)
            else:
                g.poly(poly[::-1], slot)
    g.box(((x0 + x1) / 2, y, z_top - 0.01), (x1 - x0, thick, 0.02), slot)


# ------------------------------------------------------------------ the platform slab

def slab(end=False):
    """Half a platform slab on the left of the track: y from Y0 to 8, x 0..8; with end: a ramp down at x = 8."""
    g = C.Geo()
    rng = np.random.default_rng(3 if end else 2)

    def top(x):          # the walking surface's height at x
        if not end or x <= RAMP_X:
            return P
        return P + (0.04 - P) * (x - RAMP_X) / (8.0 - RAMP_X)

    xs = [0.0, 8.0] if not end else [0.0, RAMP_X, 8.0]
    yc = Y0 + 0.50       # inner edge of the edge band (the coping's back)
    yb = Y0 + 1.50       # the edge band of light flags ends here; the body of the platform from here to y = 8
    # the body: a darker, warmer, finer surface (one strip per x span, the ramp sloped)
    for xa, xb in zip(xs[:-1], xs[1:]):
        quad(g, (xa, yb, top(xa)), (xb, yb, top(xb)), (xb, 8.0, top(xb)), (xa, 8.0, top(xa)), "st_plat_body")
    # the edge band: light stone flags 0.8 m along, each its own tone, on a darker joint bed 1 cm lower
    for xa, xb in zip(xs[:-1], xs[1:]):
        quad(g, (xa, yc, top(xa) - 0.012), (xb, yc, top(xb) - 0.012), (xb, yb, top(xb) - 0.012), (xa, yb, top(xa) - 0.012), "st_coping", col=(0.55, 0.53, 0.5))
    cuts = sorted(set([0.8 * k for k in range(11)] + ([RAMP_X] if end else [])))
    for k, (xa, xb) in enumerate(zip(cuts[:-1], cuts[1:])):
        t = tone(rng, 0.9, 1.06)
        ga, gb = xa + 0.006, xb - 0.006
        quad(g, (ga, yc + 0.006, top(ga)), (gb, yc + 0.006, top(gb)), (gb, yb - 0.006, top(gb)), (ga, yb - 0.006, top(ga)), "st_coping", col=t)
    # a dressed kerb between the band and the body
    for xa, xb in zip(xs[:-1], xs[1:]):
        quad(g, (xa, yb - 0.02, top(xa) + 0.01), (xb, yb - 0.02, top(xb) + 0.01), (xb, yb + 0.1, top(xb) + 0.01), (xa, yb + 0.1, top(xa) + 0.01), "st_dressing")
    # the face wall to the track (brick), the outer wall at y = 8 (brick, shows when no row beside it or a lower one)
    fy = Y0 + 0.05
    for xa, xb in zip(xs[:-1], xs[1:]):
        quad(g, (xa, fy, FACE_BOT), (xb, fy, FACE_BOT), (xb, fy, top(xb) - 0.12), (xa, fy, top(xa) - 0.12), "st_brick")
        quad(g, (xb, 8.0, FACE_BOT), (xa, 8.0, FACE_BOT), (xa, 8.0, top(xa)), (xb, 8.0, top(xb)), "st_brick")
    # a blue-brick plinth course along the foot of the face wall
    for xa, xb in zip(xs[:-1], xs[1:]):
        quad(g, (xa, fy - 0.03, FACE_BOT), (xb, fy - 0.03, FACE_BOT), (xb, fy - 0.03, 0.42), (xa, fy - 0.03, 0.42), "st_brick_dark")
        quad(g, (xa, fy - 0.03, 0.42), (xb, fy - 0.03, 0.42), (xb, fy, 0.45), (xa, fy, 0.45), "st_brick_dark")
    # the coping: stone blocks of 1 m along the edge with a rounded nose, overhanging the face by 5 cm
    nose = [(Y0, -0.05), (Y0 + 0.01, -0.02), (Y0 + 0.03, 0.0)]       # (y, dz below the top) round the nose
    for k in range(8):
        xa, xb = float(k), float(k + 1)
        za, zb = top(xa), top(xb)
        t = tone(rng, 0.94, 1.05)
        sec = [(Y0 + 0.05, -0.12), (Y0, -0.12)] + nose + [(yc, 0.0)]
        ring = lambda x, z: [np.array([x, y, z + dz]) for y, dz in sec]
        # ends: rings at xa, xb (top follows the ramp)
        ra, rb = ring(xa + 0.004, za), ring(xb - 0.004, zb)
        ia, ib = [g.vert(p) for p in ra], [g.vert(p) for p in rb]
        for j in range(len(sec) - 1):
            g.face([ia[j], ia[j + 1], ib[j + 1], ib[j]][::-1], "st_coping", col=t)
        # the white edge line painted along the nose's top
        lz_a, lz_b = za + 0.003, zb + 0.003
        quad(g, (xa, Y0 + 0.03, lz_a), (xb, Y0 + 0.03, lz_b), (xb, Y0 + 0.24, lz_b), (xa, Y0 + 0.24, lz_a), "st_edge_line")
    if end:
        # the ramp's foot: a low end face and a nosing
        quad(g, (8.0, 8.0, top(8.0)), (8.0, fy, top(8.0) - 0.01), (8.0, fy, FACE_BOT), (8.0, 8.0, FACE_BOT), "st_brick")
        g.box((7.93, (yc + 8.0) / 2, 0.025), (0.14, 8.0 - yc, 0.06), "st_coping")
    return g


def fence(end=False):
    """A painted paling fence on the slab's outer edge with a low hedge inside it (left side). With end: it follows
    the ramp of an end slab down to its foot."""
    g = C.Geo()
    rng = np.random.default_rng(5)
    yf = 7.88

    def top(x):
        if not end or x <= RAMP_X:
            return P
        return P + (0.04 - P) * (x - RAMP_X) / (8.0 - RAMP_X)

    # posts every 2 m (at 0 shared with the neighbour half, so start at 1 and centre them)
    for x in (1.0, 3.0, 5.0, 7.0):
        z0 = top(x)
        g.box((x, yf, z0 + 0.6), (0.1, 0.1, 1.2), "st_paint_green")
        g.box((x, yf, z0 + 1.23), (0.14, 0.14, 0.06), "st_paint_green")
    # two rails
    for zr in (0.3, 0.95):
        xs = np.linspace(0.0, 8.0, 9 if end else 2)
        for xa, xb in zip(xs[:-1], xs[1:]):
            bar(g, (xa, yf + 0.03, top(xa) + zr), (xb, yf + 0.03, top(xb) + zr), 0.04, 0.08, "st_paint_green")
    # palings
    n = 40
    for k in range(n):
        x = (k + 0.5) * 8.0 / n
        z0 = top(x)
        h = 1.05 + 0.02 * math.sin(k * 0.7)
        g.box((x, yf + 0.07, z0 + 0.05 + h / 2), (0.075, 0.022, h), "st_paint_cream", col=tone(rng, 0.97, 1.02), bottom=False)
        # pointed top
        g.poly([(x - 0.0375, yf + 0.059, z0 + 0.05 + h), (x + 0.0375, yf + 0.059, z0 + 0.05 + h), (x, yf + 0.059, z0 + 0.13 + h)], "st_paint_cream")
        g.poly([(x + 0.0375, yf + 0.081, z0 + 0.05 + h), (x - 0.0375, yf + 0.081, z0 + 0.05 + h), (x, yf + 0.081, z0 + 0.13 + h)], "st_paint_cream")
    # the hedge: a lumpy clipped hedge 0.7 m high, 0.55 m deep, just inside the fence (only along the level part)
    hx1 = 8.0 if not end else RAMP_X - 0.2
    nx, nz = int(hx1 / 0.25), 4
    y_in, y_out = yf - 0.62, yf - 0.08
    hh = 0.72
    grid = []
    for i in range(nx + 1):
        x = hx1 * i / nx
        col_ring = []
        sec = [(y_out, 0.0), (y_in + 0.05, 0.0), (y_in, hh * 0.45), (y_in + 0.06, hh * 0.9), (y_in + 0.2, hh), (y_out - 0.15, hh), (y_out, hh * 0.92), (y_out + 0.001, 0.02)]
        for j, (yy, zz) in enumerate(sec):
            j_in = 0 < j < len(sec) - 1
            jit = 0.04 * float(rng.uniform(-1, 1)) if j_in and 0 < i < nx else 0.0
            jz = 0.03 * float(rng.uniform(-1, 1)) if j_in and 0 < i < nx else 0.0
            col_ring.append(g.vert((x, yy + (jit if j < 4 else 0), P + zz + jz)))
        grid.append(col_ring)
    for i in range(nx):
        for j in range(len(grid[0]) - 1):
            t = tone(rng, 0.82, 1.12)
            g.face([grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]], "st_hedge", col=t, smooth=True)
    if end:      # close the hedge's end
        g.face(grid[-1][::-1], "st_hedge")
    return g


# ------------------------------------------------------------------ the canopy

def canopy():
    """An umbrella canopy over a half slab, from the edge band to the tile's edge (y 2.6 .. 8), so the canopies of two
    rows beside each other meet over an island as one covered spine: a line of dark green fluted iron columns at
    y = 5.3 (x = 4) with cast brackets, a zinc-grey ridged roof with standing seams and a glazed strip along the ridge,
    cut valances along both eaves and gable boards at x = 0 and 8 (hidden where two canopies meet). x 0..8."""
    g = C.Geo()
    yc, ye0, ye1 = 5.3, 2.6, 8.0
    ze, zr = P + 3.3, P + 4.05          # eaves, ridge
    G, CR, R, GL = "st_paint_green", "st_paint_cream", "st_canopy_roof", "st_glazing"
    half = yc - ye0
    zat = lambda d: zr - (zr - ze) * d / half          # the roof's height at a distance d from the ridge
    # column with base and capital
    x = 4.0
    g.lathe([(0.2, P), (0.2, P + 0.12), (0.14, P + 0.18), (0.1, P + 0.35), (0.075, P + 0.5), (0.075, ze - 0.55), (0.1, ze - 0.45),
             (0.16, ze - 0.38), (0.13, ze - 0.3), (0.13, ze - 0.12)], G, axis="z", center=(x, yc, 0), n=12, cap0=False, cap1=True)
    for s in (-1, 1):                     # brackets across, out to the purlins
        pts = [(x, yc, ze - 0.4), (x, yc + s * 0.55, ze - 0.28), (x, yc + s * 1.1, ze - 0.06), (x, yc + s * 1.6, zat(1.6) - 0.16)]
        for p0, p1 in zip(pts[:-1], pts[1:]):
            bar(g, p0, p1, 0.05, 0.06, G)
        bar(g, (x, yc, ze - 0.36), (x, yc + s * 1.6, zat(1.6) - 0.2), 0.035, 0.035, G)
        bar(g, (x, yc, ze - 0.42), (x + s * 1.3, yc, ze - 0.02), 0.04, 0.05, G)      # along the line
    # beams: under the ridge and two purlins
    g.box((4.0, yc, ze - 0.06), (8.0, 0.14, 0.18), G)
    for y in (yc - 1.6, yc + 1.6):
        g.box((4.0, y, zat(1.6) - 0.14), (8.0, 0.08, 0.12), G)
    # the roof: on each slope a glazed strip by the ridge (0.9 m) and zinc down to the eave; 6 cm thick
    th = 0.06
    dg = 0.9
    for s, ye in ((-1, ye0), (1, ye1)):
        yg = yc + s * dg
        for (y_a, z_a), (y_b, z_b), slot in (((ye, ze), (yg, zat(dg)), R), ((yg, zat(dg)), (yc, zr), GL)):
            pts = [(0.0, y_a, z_a), (8.0, y_a, z_a), (8.0, y_b, z_b), (0.0, y_b, z_b)]
            pts = pts if s < 0 else [pts[1], pts[0], pts[3], pts[2]]
            g.poly(pts, slot)
            g.poly([(p[0], p[1], p[2] - th) for p in pts][::-1], R, col=(0.7, 0.7, 0.7))
        g.poly([(0.0, ye, ze - th), (8.0, ye, ze - th), (8.0, ye, ze), (0.0, ye, ze)][::(-1 if s > 0 else 1)], R)
        for k in range(16):               # standing seams on the zinc
            xx = 0.25 + 0.5 * k
            bar(g, (xx, ye, ze + 0.015), (xx, yg, zat(dg) + 0.015), 0.035, 0.05, R, col=(0.72, 0.72, 0.72))
        for k in range(14):               # glazing bars
            xx = (k + 0.5) * 8.0 / 14
            bar(g, (xx, yg, zat(dg) + 0.02), (xx, yc, zr + 0.02), 0.03, 0.04, G)
        bar(g, (0.0, yg, zat(dg) + 0.02), (8.0, yg, zat(dg) + 0.02), 0.06, 0.05, G)      # the glazing's lower frame
    g.box((4.0, yc, zr + 0.04), (8.0, 0.16, 0.08), G)                                  # ridge cap
    # cut valances along both eaves, a gutter behind each; gable boards at x = 0 and 8
    zigzag_strip(g, 0.0, 8.0, ye0 - 0.015, ze + 0.02, 0.38, 0.16, CR, facing=-1)
    zigzag_strip(g, 0.0, 8.0, ye1 - 0.015, ze + 0.02, 0.38, 0.16, CR, facing=1)
    for ye, s in ((ye0, -1), (ye1, 1)):
        g.box((4.0, ye - s * 0.1, ze - 0.02), (8.0, 0.12, 0.1), G)
    for x, s in ((0.0, -1), (8.0, 1)):
        tri = [(x, ye0, ze - th), (x, ye1, ze - th), (x, yc, zr)]
        if s < 0:
            tri = tri[::-1]
        g.poly(tri, CR)
        g.poly([(x, ye0, ze - th), (x, ye1, ze - th), (x, ye1, ze - 0.36), (x, ye0, ze - 0.36)][::(-1 if s > 0 else 1)], CR)
    return g


# ------------------------------------------------------------------ furniture

def lamp():
    """A cast-iron platform lamp post with a square lantern and a ladder bar, near the outer edge."""
    g = C.Geo()
    x, y = 4.9, 6.2
    G = "st_paint_green"
    g.lathe([(0.17, P), (0.17, P + 0.1), (0.12, P + 0.16), (0.09, P + 0.45), (0.07, P + 0.55), (0.05, P + 0.62), (0.045, P + 2.45),
             (0.07, P + 2.5), (0.07, P + 2.56)], G, axis="z", center=(x, y, 0), n=10, cap0=False)
    g.box((x, y, P + 2.3), (0.03, 0.6, 0.03), G)                      # ladder bar
    # lantern: tapered glass box with a frame, a cap and a finial
    zl = P + 2.56
    g.lathe([(0.13, zl), (0.2, zl + 0.42)], "st_lamp_glass", axis="z", center=(x, y, 0), n=4, cap0=True, cap1=False, smooth=False)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        bar(g, (x + 0.13 * math.cos(a) * 1.0, y + 0.13 * math.sin(a), zl), (x + 0.2 * math.cos(a), y + 0.2 * math.sin(a), zl + 0.42), 0.02, 0.02, G)
    g.lathe([(0.24, zl + 0.42), (0.24, zl + 0.46), (0.12, zl + 0.58), (0.04, zl + 0.62), (0.04, zl + 0.7), (0.0, zl + 0.72)], G, axis="z",
            center=(x, y, 0), n=4, cap0=True, smooth=False)
    return g


def bench():
    """A slatted platform bench with cast-iron ends, facing the track, and a four-wheeled luggage barrow."""
    g = C.Geo()
    rng = np.random.default_rng(9)
    bx, by = 1.5, 6.65
    W, I = "st_wood", "st_iron"
    for dx in (-0.8, 0.0, 0.8):
        # cast end frames: leg, seat bracket, back post
        bar(g, (bx + dx, by - 0.22, P), (bx + dx, by - 0.2, P + 0.45), 0.05, 0.05, I)
        bar(g, (bx + dx, by + 0.18, P), (bx + dx, by + 0.2, P + 0.85), 0.05, 0.05, I)
        bar(g, (bx + dx, by - 0.24, P + 0.45), (bx + dx, by + 0.2, P + 0.43), 0.05, 0.05, I)
    for k in range(4):              # seat slats
        g.box((bx, by - 0.18 + k * 0.12, P + 0.47), (1.85, 0.09, 0.035), W, col=tone(rng))
    for k in range(3):              # back slats, leaning back
        z = P + 0.6 + k * 0.11
        g.box((bx, by + 0.17 + k * 0.012, z), (1.85, 0.03, 0.08), W, col=tone(rng))
    # a wooden tub with a clipped shrub and a few flowers
    tx, ty = 0.55, 5.3
    g.lathe([(0.0, P), (0.3, P), (0.34, P + 0.45), (0.0, P + 0.45)], W, axis="z", center=(tx, ty, 0), n=8, cap0=False, cap1=False, smooth=False)
    for zz in (P + 0.1, P + 0.36):
        g.lathe([(0.31 + (zz - P) * 0.09, zz - 0.03), (0.32 + (zz - P) * 0.09, zz + 0.03)], I, axis="z", center=(tx, ty, 0), n=8, smooth=False, cap0=False, cap1=False)
    shrub = [(0.0, P + 0.42), (0.3, P + 0.45), (0.42, P + 0.65), (0.4, P + 0.9), (0.28, P + 1.08), (0.0, P + 1.15)]
    g.lathe(shrub, "st_hedge", axis="z", center=(tx, ty, 0), n=10, cap0=False, cap1=False)
    for k in range(7):
        a = k * 2.4
        g.box((tx + 0.33 * math.cos(a), ty + 0.33 * math.sin(a), P + 0.7 + 0.12 * math.sin(k * 1.7)), (0.07, 0.07, 0.07), "st_flower" if k % 2 else "st_flower_w")
    # the barrow: deck, two big wheels, two small, handle
    ox, oy = 3.2, 4.0
    g.box((ox, oy, P + 0.42), (1.45, 0.62, 0.05), W, col=tone(rng))
    for s in (-1, 1):
        g.box((ox, oy + s * 0.3, P + 0.36), (1.45, 0.04, 0.08), I)
        g.cylinder((ox - 0.3, oy + s * 0.34, P + 0.3), (ox - 0.3, oy + s * 0.38, P + 0.3), 0.3, I, n=12)
        g.cylinder((ox + 0.55, oy + s * 0.3, P + 0.13), (ox + 0.55, oy + s * 0.34, P + 0.13), 0.13, I, n=10)
        bar(g, (ox + 0.72, oy + s * 0.27, P + 0.45), (ox + 1.25, oy + s * 0.2, P + 0.95), 0.03, 0.03, I)
    bar(g, (ox + 1.25, oy - 0.22, P + 0.95), (ox + 1.25, oy + 0.22, P + 0.95), 0.03, 0.03, W)
    # a trunk and a hamper on the barrow
    g.box((ox - 0.15, oy, P + 0.62), (0.75, 0.48, 0.36), "st_brick_dark", col=(1.1, 1.0, 0.9))
    g.box((ox - 0.15, oy, P + 0.805), (0.77, 0.5, 0.02), I)
    g.box((ox + 0.45, oy - 0.05, P + 0.58), (0.4, 0.36, 0.28), W, col=(1.2, 1.1, 0.85))
    return g


def board():
    """A blank nameboard on two posts near the outer edge, facing the track: cream face, dark green frame."""
    g = C.Geo()
    bx, by, w, h, z0 = 2.2, 7.4, 2.5, 0.55, P + 1.25
    G = "st_paint_green"
    for dx in (-w / 2 + 0.12, w / 2 - 0.12):
        g.box((bx + dx, by + 0.04, (P + z0 + h + 0.15) / 2), (0.08, 0.08, z0 + h + 0.15 - P), G)
        g.lathe([(0.05, z0 + h + 0.15), (0.06, z0 + h + 0.18), (0.0, z0 + h + 0.25)], G, axis="z", center=(bx + dx, by + 0.04, 0), n=8, cap0=True)
    g.box((bx, by, z0 + h / 2), (w, 0.05, h), "st_paint_cream")
    frame = 0.06
    for zz in (z0 + frame / 2, z0 + h - frame / 2):
        g.box((bx, by - 0.03, zz), (w + 0.02, 0.03, frame), G)
    for xx in (bx - w / 2 + frame / 2, bx + w / 2 - frame / 2):
        g.box((xx, by - 0.03, z0 + h / 2), (frame, 0.03, h), G)
    return g


# ------------------------------------------------------------------ the middle of the platform (round 2)
# Each stands on a half slab inside x 0.3 .. 3.6, y 3.3 .. 6.9 (clear of the canopy column at (4, 5.3), the lamp at
# (4.9, 6.2), the nameboard at y 7.4 and the fence): the game puts at most one of st_bench / st_mid_* on a half.

def blob(g, c, r, h, slot, n=7, col=(1, 1, 1), rng=None):
    """A small rounded clump (a shrub, a flower head, a sack): a squashed lathe."""
    k = 1.0 if rng is None else float(rng.uniform(0.85, 1.15))
    prof = [(0.0, c[2]), (r * 0.8 * k, c[2] + h * 0.08), (r * k, c[2] + h * 0.45), (r * 0.7 * k, c[2] + h * 0.85), (0.0, c[2] + h)]
    g.lathe(prof, slot, axis="z", center=(c[0], c[1], 0), n=n, cap0=False, cap1=False, col=col)


def mid_flowers():
    """A raised flower bed in a dressed stone kerb, edged with clipped box, planted with clumps in four colours."""
    g = C.Geo()
    rng = np.random.default_rng(41)
    x0, x1, y0, y1 = 0.45, 3.45, 4.6, 6.2
    walls_box(g, x0, x1, y0, y1, P, P + 0.28, "st_dressing")
    g.poly([(x0, y0, P + 0.28), (x1, y0, P + 0.28), (x1, y1, P + 0.28), (x0, y1, P + 0.28)], "st_dressing", col=(0.9, 0.9, 0.9))
    g.poly([(x0 + 0.1, y0 + 0.1, P + 0.3), (x1 - 0.1, y0 + 0.1, P + 0.3), (x1 - 0.1, y1 - 0.1, P + 0.3), (x0 + 0.1, y1 - 0.1, P + 0.3)], "st_soil")
    for xa, xb, ya, yb in ((x0 + 0.12, x1 - 0.12, y0 + 0.12, y0 + 0.3), (x0 + 0.12, x1 - 0.12, y1 - 0.3, y1 - 0.12)):
        g.box(((xa + xb) / 2, (ya + yb) / 2, P + 0.42), (xb - xa, yb - ya, 0.24), "st_hedge")
    slots = ["st_flower", "st_flower_w", "st_flower_y", "st_flower_b"]
    for i in range(7):
        for j in range(3):
            x = x0 + 0.38 + i * 0.37 + float(rng.uniform(-0.06, 0.06))
            y = y0 + 0.5 + j * 0.3 + float(rng.uniform(-0.05, 0.05))
            slot = slots[(i + 2 * j + int(rng.integers(0, 2))) % 4] if j != 1 else slots[(i // 2) % 2]
            blob(g, (x, y, P + 0.3), 0.15, 0.3, "st_hedge" if (i + j) % 3 == 0 else slot, rng=rng)
    blob(g, (1.95, 5.4, P + 0.3), 0.32, 1.1, "st_hedge", n=9)            # a clipped cone in the middle
    return g


def mid_shelter():
    """A small timber waiting shelter, open to the track: green framing, panelled lower walls, glazed upper walls,
    a zinc roof with a valance, a bench inside."""
    g = C.Geo()
    G, CR = "st_paint_green", "st_paint_cream"
    x0, x1, y0, y1 = 0.5, 3.5, 5.0, 6.8
    zt = P + 2.45
    # back and ends: lower panels, glazed upper part between posts
    for (a, b) in (((x0, y1), (x1, y1)), ((x0, y0), (x0, y1)), ((x1, y1), (x1, y0))):
        ax, ay = a
        bx, by = b
        dx, dy = bx - ax, by - ay
        ln = math.hypot(dx, dy)
        nx, ny = dy / ln, -dx / ln
        # outward normal: back faces +y, ends face -x / +x
        out = (nx, ny) if (nx * ((ax + bx) / 2 - 2.0) + ny * ((ay + by) / 2 - 5.9)) > 0 else (-nx, -ny)
        def face(z0, z1, slot, inset=0.0, col=(1, 1, 1)):
            o = (out[0] * inset, out[1] * inset)
            pts = [(ax + o[0], ay + o[1], z0), (bx + o[0], by + o[1], z0), (bx + o[0], by + o[1], z1), (ax + o[0], ay + o[1], z1)]
            n = np.cross(np.subtract(pts[1], pts[0]), np.subtract(pts[3], pts[0]))
            if n[0] * out[0] + n[1] * out[1] < 0:
                pts = pts[::-1]
            g.poly(pts, slot, col=col)
            g.poly(pts[::-1], slot, col=(0.6, 0.6, 0.6))
        face(P, P + 1.0, G)
        face(P + 1.0, zt - 0.15, "st_window")
        face(zt - 0.15, zt, G)
        g.box(((ax + bx) / 2 + out[0] * 0.03, (ay + by) / 2 + out[1] * 0.03, P + 1.02), (abs(dx) + 0.06, abs(dy) + 0.06, 0.06), CR)
        n = max(1, int(ln / 0.6))
        for k in range(1, n):
            t = k / n
            g.box((ax + dx * t + out[0] * 0.02, ay + dy * t + out[1] * 0.02, (P + 1.0 + zt) / 2), (0.04 if dx else 0.04, 0.04, zt - P - 1.0), CR)
    for (x, y) in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
        g.box((x, y, (P + zt) / 2), (0.1, 0.1, zt - P), G)
    # roof: a shallow zinc lean-to falling to the front, a valance along the front
    q = [(x0 - 0.2, y0 - 0.35, zt + 0.05), (x1 + 0.2, y0 - 0.35, zt + 0.05), (x1 + 0.2, y1 + 0.1, zt + 0.45), (x0 - 0.2, y1 + 0.1, zt + 0.45)]
    g.poly(q, "st_canopy_roof")
    g.poly([(p[0], p[1], p[2] - 0.05) for p in q][::-1], "st_canopy_roof", col=(0.6, 0.6, 0.6))
    for k in range(9):
        xx = x0 - 0.1 + k * (x1 - x0 + 0.2) / 8
        bar(g, (xx, y0 - 0.35, zt + 0.07), (xx, y1 + 0.1, zt + 0.47), 0.03, 0.04, "st_canopy_roof", col=(0.75, 0.75, 0.75))
    zigzag_strip(g, x0 - 0.2, x1 + 0.2, y0 - 0.36, zt + 0.06, 0.22, 0.12, CR, facing=-1)
    # the bench inside along the back
    for k in range(3):
        g.box(((x0 + x1) / 2, y1 - 0.45 + k * 0.11, P + 0.46), (x1 - x0 - 0.2, 0.09, 0.035), "st_wood")
    g.box(((x0 + x1) / 2, y1 - 0.1, P + 0.75), (x1 - x0 - 0.2, 0.03, 0.4), "st_wood")
    for x in (x0 + 0.3, (x0 + x1) / 2, x1 - 0.3):
        g.box((x, y1 - 0.34, P + 0.22), (0.05, 0.4, 0.44), "st_iron")
    return g


def crate(g, c, size, rng, slot="st_wood"):
    t = tone(rng, 0.8, 1.1)
    g.box((c[0], c[1], c[2] + size[2] / 2), size, slot, col=t)
    for dz in (0.2, 0.8):          # battens round it
        g.box((c[0], c[1], c[2] + size[2] * dz), (size[0] + 0.02, size[1] + 0.02, 0.05), slot, col=(t[0] * 0.75,) * 3)


def barrel(g, c, rng, h=0.85, r=0.3):
    t = tone(rng, 0.85, 1.05)
    g.lathe([(0.0, c[2]), (r * 0.85, c[2]), (r, c[2] + h * 0.5), (r * 0.85, c[2] + h), (0.0, c[2] + h)], "st_wood", axis="z", center=(c[0], c[1], 0), n=12, cap0=False, cap1=False, col=t)
    for zz in (0.12, 0.88):
        rr = r * (0.85 + 0.15 * (1 - abs(zz - 0.5) * 2) ) + 0.008
        g.lathe([(rr, c[2] + h * zz - 0.03), (rr, c[2] + h * zz + 0.03)], "st_iron", axis="z", center=(c[0], c[1], 0), n=12, cap0=False, cap1=False)


def churn(g, c):
    g.lathe([(0.0, c[2]), (0.17, c[2]), (0.17, c[2] + 0.5), (0.1, c[2] + 0.62), (0.1, c[2] + 0.72), (0.12, c[2] + 0.74), (0.0, c[2] + 0.76)], "st_dressing", axis="z",
            center=(c[0], c[1], 0), n=12, cap0=False, cap1=False, col=(0.95, 0.95, 0.97))


def mid_goods():
    """Goods waiting for a train: stacked crates, barrels, a row of milk churns, sacks on a pallet."""
    g = C.Geo()
    rng = np.random.default_rng(53)
    crate(g, (0.9, 6.2, P), (0.9, 0.7, 0.6), rng)
    crate(g, (1.75, 6.25, P), (0.7, 0.6, 0.55), rng)
    crate(g, (1.2, 6.2, P + 0.6), (0.7, 0.6, 0.5), rng)
    crate(g, (0.95, 5.45, P), (0.6, 0.6, 0.45), rng)
    for x, y in ((2.6, 6.3), (3.2, 6.25), (2.9, 5.75)):
        barrel(g, (x, y, P), rng)
    for k in range(5):
        churn(g, (1.0 + k * 0.38, 4.25 + (k % 2) * 0.05, P))
    g.box((2.9, 4.6, P + 0.06), (1.0, 0.8, 0.12), "st_wood", col=(0.7, 0.7, 0.7))
    for i in range(3):
        for j in range(2):
            blob(g, (2.6 + i * 0.3, 4.4 + j * 0.4, P + 0.12), 0.17, 0.3, "st_poster", n=6, col=(0.95, 0.9, 0.78), rng=rng)
    return g


def mid_luggage():
    """Luggage on the platform: two barrows with trunks, cases and hampers, a sack truck."""
    g = C.Geo()
    rng = np.random.default_rng(61)
    W, I = "st_wood", "st_iron"
    for ox, oy, rot in ((1.3, 4.3, 0.0), (2.3, 6.0, 0.25)):
        h = C.Geo()
        h.box((0, 0, P + 0.42), (1.45, 0.62, 0.05), W, col=tone(rng))
        for s in (-1, 1):
            h.box((0, s * 0.3, P + 0.36), (1.45, 0.04, 0.08), I)
            h.cylinder((-0.3, s * 0.34, P + 0.3), (-0.3, s * 0.38, P + 0.3), 0.3, I, n=12)
            h.cylinder((0.55, s * 0.3, P + 0.13), (0.55, s * 0.34, P + 0.13), 0.13, I, n=10)
            bar(h, (0.72, s * 0.27, P + 0.45), (1.25, s * 0.2, P + 0.95), 0.03, 0.03, I)
        bar(h, (1.25, -0.22, P + 0.95), (1.25, 0.22, P + 0.95), 0.03, 0.03, W)
        z = P + 0.445
        for (dx, sx, sy, sz, slot, col) in ((-0.3, 0.7, 0.5, 0.38, "st_brick_dark", (1.0, 0.85, 0.7)), (0.35, 0.55, 0.45, 0.3, "st_paint_green", (1, 1, 1)),
                                            (-0.25, 0.5, 0.35, 0.22, "st_wood", (0.55, 0.42, 0.32))):
            h.box((dx, 0, z + sz / 2), (sx, sy, sz), slot, col=col)
            h.box((dx, 0, z + sz + 0.01), (sx + 0.02, sy + 0.02, 0.02), I)
            z = z + sz if dx < 0 else z
        cs, sn = math.cos(rot), math.sin(rot)
        g.extend(h, xf=lambda q, ox=ox, oy=oy, cs=cs, sn=sn: np.array([ox + q[0] * cs - q[1] * sn, oy + q[0] * sn + q[1] * cs, q[2]]))
    # a hamper and a hat box on the slab, a sack truck leaning
    g.box((3.1, 4.4, P + 0.2), (0.5, 0.4, 0.4), W, col=(1.0, 0.92, 0.7))
    g.lathe([(0.0, P), (0.18, P), (0.18, P + 0.25), (0.0, P + 0.25)], "st_poster", axis="z", center=(3.2, 4.95, 0), n=10, cap0=False, cap1=False, col=(0.75, 0.6, 0.5))
    bar(g, (0.55, 6.3, P + 0.1), (0.75, 6.4, P + 1.2), 0.04, 0.04, I)
    bar(g, (0.55, 6.7, P + 0.1), (0.75, 6.8, P + 1.2), 0.04, 0.04, I)
    g.cylinder((0.5, 6.25, P + 0.12), (0.5, 6.85, P + 0.12), 0.12, I, n=10)
    return g


def mid_posters():
    """Two poster boards on posts facing the track, a bench between them and a weighing machine."""
    g = C.Geo()
    rng = np.random.default_rng(71)
    G = "st_paint_green"
    cols = [(0.62, 0.22, 0.2), (0.25, 0.35, 0.55), (0.75, 0.6, 0.3), (0.3, 0.45, 0.32), (0.85, 0.82, 0.7)]
    for bx in (0.95, 3.0):
        for dx in (-0.55, 0.55):
            g.box((bx + dx, 6.75, P + 0.95), (0.07, 0.07, 1.9), G)
        g.box((bx, 6.72, P + 1.35), (1.25, 0.05, 1.0), G)
        for k in range(2):
            c = cols[int(rng.integers(0, len(cols)))]
            g.box((bx - 0.3 + k * 0.6, 6.69, P + 1.35), (0.52, 0.01, 0.86), "st_poster", col=c)
            g.box((bx - 0.3 + k * 0.6, 6.685, P + 1.55), (0.4, 0.008, 0.18), "st_poster", col=(0.95, 0.93, 0.85))
    for k in range(3):
        g.box((1.98, 6.3 + k * 0.11, P + 0.46), (1.0, 0.09, 0.035), "st_wood", col=tone(rng))
    for dx in (-0.4, 0.4):
        g.box((1.98 + dx, 6.42, P + 0.22), (0.05, 0.4, 0.44), "st_iron")
    # weighing machine
    g.box((3.2, 5.6, P + 0.06), (0.6, 0.5, 0.12), "st_iron")
    g.box((3.2, 5.8, P + 0.8), (0.22, 0.12, 1.4), "st_paint_cream", col=(0.8, 0.3, 0.25))
    g.lathe([(0.0, 5.73), (0.2, 5.73)], "st_clock_face", axis="y", center=(3.2, 0, P + 1.35), n=14, cap0=False, cap1=False)
    return g


def mid_clock():
    """A two-faced clock on a fluted cast-iron post in a round bed of flowers."""
    g = C.Geo()
    rng = np.random.default_rng(81)
    cx, cy = 2.0, 5.1
    G = "st_paint_green"
    g.lathe([(0.0, P), (0.85, P), (0.9, P + 0.18), (0.0, P + 0.18)], "st_dressing", axis="z", center=(cx, cy, 0), n=16, cap0=False, cap1=False)
    g.lathe([(0.0, P + 0.19), (0.78, P + 0.19)], "st_soil", axis="z", center=(cx, cy, 0), n=16, cap0=False, cap1=False)
    for k in range(12):
        a = 2 * math.pi * k / 12
        slot = ["st_flower", "st_flower_w", "st_flower_y"][k % 3]
        blob(g, (cx + 0.55 * math.cos(a), cy + 0.55 * math.sin(a), P + 0.18), 0.16, 0.28, slot, n=6, rng=rng)
    g.lathe([(0.2, P + 0.18), (0.2, P + 0.4), (0.12, P + 0.5), (0.09, P + 0.6), (0.08, P + 2.2), (0.12, P + 2.3), (0.12, P + 2.35)], G, axis="z",
            center=(cx, cy, 0), n=10, cap0=False)
    zc = P + 2.75
    g.box((cx, cy, zc), (0.22, 0.86, 0.86), G)
    for s in (-1, 1):
        x = cx + s * 0.112
        prof = [(0.36, x), (0.0, x)] if s > 0 else [(0.0, x), (0.36, x)]
        g.lathe(prof, "st_clock_face", axis="x", center=(0, cy, zc), n=20, cap0=False, cap1=False)
        bar(g, (x + s * 0.01, cy, zc), (x + s * 0.01, cy, zc + 0.26), 0.02, 0.02, "st_iron")
        bar(g, (x + s * 0.01, cy, zc), (x + s * 0.01, cy + 0.16, zc - 0.06), 0.02, 0.02, "st_iron")
    g.lathe([(0.12, zc + 0.43), (0.12, zc + 0.5), (0.0, zc + 0.75)], G, axis="z", center=(cx, cy, 0), n=8, cap0=True)
    return g


def mid_water():
    """A water column for the engines by the platform edge, its arm swung along the line, with a fire brazier
    (for frosty nights) and a coal scuttle. Meant for halves near a platform end."""
    g = C.Geo()
    G = "st_paint_green"
    wx, wy = 2.2, 2.95
    g.lathe([(0.3, P), (0.3, P + 0.2), (0.2, P + 0.28), (0.16, P + 0.45), (0.13, P + 2.5), (0.18, P + 2.6), (0.18, P + 2.75)], G, axis="z", center=(wx, wy, 0), n=14, cap0=False)
    g.box((wx, wy, P + 2.85), (0.3, 0.3, 0.2), G)
    bar(g, (wx + 0.1, wy, P + 2.9), (wx - 1.9, wy, P + 2.9), 0.16, 0.16, G)
    bar(g, (wx, wy, P + 3.0), (wx + 0.8, wy, P + 3.0), 0.09, 0.09, "st_iron")
    g.lathe([(0.09, P + 1.7), (0.11, P + 2.0), (0.11, P + 2.9)], "st_iron", axis="z", center=(wx - 1.85, wy, 0), n=10, cap0=True)
    g.box((wx + 0.45, wy, P + 0.45), (0.06, 0.06, 0.9), "st_iron")                 # the valve wheel post
    g.lathe([(0.16, P + 0.9), (0.16, P + 0.94)], "st_iron", axis="z", center=(wx + 0.45, wy, 0), n=12, cap0=True, cap1=True)
    # brazier on three legs and a scuttle
    bx, by = 3.2, 3.9
    for k in range(3):
        a = 2 * math.pi * k / 3
        bar(g, (bx + 0.2 * math.cos(a), by + 0.2 * math.sin(a), P), (bx + 0.1 * math.cos(a), by + 0.1 * math.sin(a), P + 0.55), 0.03, 0.03, "st_iron")
    g.lathe([(0.12, P + 0.5), (0.2, P + 0.95)], "st_iron", axis="z", center=(bx, by, 0), n=10, cap0=True, cap1=False)
    g.lathe([(0.0, P + 0.85), (0.17, P + 0.85), (0.1, P + 0.98), (0.0, P + 1.0)], "vh_coal", axis="z", center=(bx, by, 0), n=10, cap0=False, cap1=False)
    g.box((2.75, 4.3, P + 0.15), (0.35, 0.25, 0.3), "st_iron")
    return g


# ------------------------------------------------------------------ the station building

def window(g, x, y, s, z0, w, h, arch=True, panes=(2, 2), sill=True, frame_slot="st_paint_cream", depth=0.1, inset=False):
    """A sash window in a wall face at y (s: the face looks to s*Y): dark glass set back, a cream frame and glazing
    bars, a stone sill and a segmental head with a keystone."""
    yf = y + s * 0.001
    gy = y - s * depth if inset else y + s * 0.006
    if not inset:            # on a solid wall: a dark brick surround, the glass just proud of it
        g.poly([(x - w / 2 - 0.05, y + s * 0.003, z0 - 0.03), (x + w / 2 + 0.05, y + s * 0.003, z0 - 0.03), (x + w / 2 + 0.05, y + s * 0.003, z0 + h + 0.02),
                (x - w / 2 - 0.05, y + s * 0.003, z0 + h + 0.02)][::(1 if s < 0 else -1)], "st_brick_dark")
    # reveal (the opening's sides) in brick, glass at the back
    g.poly([(x - w / 2, gy, z0), (x + w / 2, gy, z0), (x + w / 2, gy, z0 + h), (x - w / 2, gy, z0 + h)][::(1 if s < 0 else -1)], "st_window")
    for a, b in (((x - w / 2, z0), (x - w / 2, z0 + h)), ((x + w / 2, z0 + h), (x + w / 2, z0))) if inset else ():
        pts = [(a[0], yf, a[1]), (b[0], yf, b[1]), (b[0], gy, b[1]), (a[0], gy, a[1])]
        g.poly(pts[::(-1 if s < 0 else 1)], "st_brick")
    if inset:
        g.poly([(x - w / 2, yf, z0 + h), (x + w / 2, yf, z0 + h), (x + w / 2, gy, z0 + h), (x - w / 2, gy, z0 + h)][::(-1 if s < 0 else 1)], "st_brick")
    # frame and bars
    fy = gy + s * 0.022
    fw = 0.06
    g.box((x, fy, z0 + fw / 2), (w, 0.05, fw), frame_slot)
    g.box((x, fy, z0 + h - fw / 2), (w, 0.05, fw), frame_slot)
    g.box((x - w / 2 + fw / 2, fy, z0 + h / 2), (fw, 0.05, h), frame_slot)
    g.box((x + w / 2 - fw / 2, fy, z0 + h / 2), (fw, 0.05, h), frame_slot)
    g.box((x, fy, z0 + h / 2), (w, 0.06, 0.05), frame_slot)               # meeting rail
    nx, nz = panes
    for k in range(1, nx):
        g.box((x - w / 2 + w * k / nx, fy + s * 0.005, z0 + h / 2), (0.025, 0.03, h), frame_slot)
    if nz > 2:
        for k in (1, 3):
            g.box((x, fy + s * 0.005, z0 + h * k / 4), (w, 0.03, 0.025), frame_slot)
    if sill:
        g.box((x, y + s * 0.05, z0 - 0.05), (w + 0.2, 0.14, 0.08), "st_dressing")
    if arch:
        # a segmental brick arch in dressing stone with a keystone
        n = 7
        for k in range(n):
            a0 = math.radians(-35 + 70 * k / n)
            a1 = math.radians(-35 + 70 * (k + 1) / n)
            rr = w / 2 / math.sin(math.radians(35))
            cz = z0 + h - rr * math.cos(math.radians(35))
            r2 = rr + 0.2
            pts = [(x + rr * math.sin(a0), cz + rr * math.cos(a0)), (x + rr * math.sin(a1), cz + rr * math.cos(a1)),
                   (x + r2 * math.sin(a1), cz + r2 * math.cos(a1)), (x + r2 * math.sin(a0), cz + r2 * math.cos(a0))]
            pp = [(px, y + s * 0.025, pz) for px, pz in pts]
            pp = pp if s < 0 else pp[::-1]
            slot = "st_dressing" if k == n // 2 else "st_brick_dark"
            g.poly(pp, slot, col=(1.0, 1.0, 1.0) if k == n // 2 else (1.25, 1.15, 1.1))
        g.box((x, y + s * 0.04, z0 + h + 0.17), (0.16, 0.05, 0.3), "st_dressing")
    else:
        g.box((x, y + s * 0.04, z0 + h + 0.1), (w + 0.2, 0.08, 0.2), "st_dressing")


def walls_box(g, x0, x1, y0, y1, z0, z1, slot="st_brick", skip=()):
    """Four outer walls of a block (no top, no bottom), each a quad facing out."""
    faces = {"-y": [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
             "+y": [(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)],
             "-x": [(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)],
             "+x": [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]}
    for k, pts in faces.items():
        if k not in skip:
            g.poly(pts, slot)


def gable_roof_x(g, x0, x1, y0, y1, ze, zr, over=0.3, slot="st_slate", thick=0.12, ridge_slot="st_ridge"):
    """A pitched roof with its ridge along X over the block x0..x1, y0..y1, eaves at ze, ridge at zr; overhangs by
    `over`; the gable ends get bargeboards. Returns the slope's z at a y (for chimneys)."""
    yc = (y0 + y1) / 2
    half = (y1 - y0) / 2 + over
    slope = (zr - ze) / ((y1 - y0) / 2)
    zo = ze - over * slope
    xa, xb = x0 - over * 0.7, x1 + over * 0.7
    for s in (-1, 1):
        ye = yc + s * half
        pts = [(xa, ye, zo), (xb, ye, zo), (xb, yc, zr), (xa, yc, zr)]
        g.poly(pts if s < 0 else pts[::-1], slot)
        low = [(p[0], p[1], p[2] - thick) for p in pts]
        g.poly(low[::-1] if s < 0 else low, "st_paint_cream", col=(0.7, 0.7, 0.7))
        # the eave's front edge (fascia) and a gutter
        f = [(xa, ye, zo - thick), (xb, ye, zo - thick), (xb, ye, zo), (xa, ye, zo)]
        g.poly(f if s < 0 else f[::-1], "st_paint_cream")
        g.cylinder((xa, ye + s * 0.06, zo - thick - 0.02), (xb, ye + s * 0.06, zo - thick - 0.02), 0.06, "st_iron", n=8, caps=True)
    # gable-end edges of the roof slab
    for x, sx in ((xa, -1), (xb, 1)):
        for s in (-1, 1):
            ye = yc + s * half
            q = [(x, ye, zo - thick), (x, yc, zr - thick), (x, yc, zr), (x, ye, zo)]
            if (sx > 0) == (s > 0):
                q = q[::-1]
            g.poly(q, "st_paint_cream")
    # ridge tiles: a row of small rolls
    g.cylinder((xa, yc, zr + 0.02), (xb, yc, zr + 0.02), 0.075, ridge_slot, n=8)
    return lambda y: zr - slope * abs(y - yc)


def gable_wall(g, x, y0, y1, ze, zr, sx, slot="st_brick"):
    """The triangle of a gable end wall at x (facing sx*X) from the eaves to the ridge."""
    yc = (y0 + y1) / 2
    tri = [(x, y0, ze), (x, y1, ze), (x, yc, zr)]
    g.poly(tri if sx > 0 else tri[::-1], slot)


def chimney(g, x, y, z_base, z_top, w=0.7, d=0.5):
    g.box((x, y, (z_base + z_top) / 2), (w, d, z_top - z_base), "st_brick", bottom=False)
    g.box((x, y, z_top - 0.25), (w + 0.1, d + 0.1, 0.08), "st_dressing")
    g.box((x, y, z_top + 0.04), (w + 0.08, d + 0.08, 0.08), "st_dressing")
    for k, dx in enumerate((-w / 4, w / 4)):
        g.lathe([(0.11, z_top + 0.08), (0.1, z_top + 0.3), (0.12, z_top + 0.36), (0.12, z_top + 0.4), (0.0, z_top + 0.4)], "st_terracotta",
                axis="z", center=(x + dx, y, 0), n=10, cap0=False)


def quoins(g, x, y, z0, z1, sx, sy):
    """Alternating dressed stones on a wall corner at (x, y); sx, sy: which way the two faces look."""
    k = 0
    z = z0
    while z < z1 - 0.05:
        h = min(0.28, z1 - z)
        long_x = k % 2 == 0
        lx, ly = (0.42, 0.24) if long_x else (0.24, 0.42)
        g.box((x - sx * lx / 2 + sx * 0.02, y - sy * ly / 2 + sy * 0.02, z + h / 2), (lx, ly, h - 0.02), "st_dressing")
        z += h
        k += 1


def building():
    """The station building on the left of the track, over the whole tile's slab: x -7..7, y 3.6..8 (front to the
    platform at -Y). A brick hall with a slate roof, a central gabled pavilion with the door and a clock, a
    two-storey station house at the +X end with its gable to the platform, sash windows, chimneys, a fretted awning over
    the front, lamps and benches."""
    g = C.Geo()
    rng = np.random.default_rng(21)
    yf, yb = 4.25, 7.35               # main front and back walls (the back door's hood and the churns stay inside y = 8)
    ypf = 3.65                        # the pavilion's front
    x0, x1 = -6.8, 6.8
    zb = P                            # on the platform
    zp = zb + 0.45                    # top of the plinth
    ze = zb + 3.75                    # eaves
    zr = ze + 1.6                     # ridge
    xw0 = 3.2                         # the station house: x xw0..x1, two storeys
    ze2, zr2 = zb + 6.2, zb + 7.55
    # plinth and walls
    walls_box(g, x0 - 0.05, x1 + 0.05, yf - 0.05, yb + 0.05, zb, zp, "st_dressing")
    g.box((0, (yf + yb) / 2, zp + 0.02), (x1 - x0 + 0.14, yb - yf + 0.14, 0.06), "st_dressing")
    walls_box(g, x0, x1, yf, yb, zp, ze, skip=("-y",))
    # the front wall in pieces round the pavilion
    pv0, pv1 = -1.9, 1.9
    g.poly([(x0, yf, zp), (pv0, yf, zp), (pv0, yf, ze), (x0, yf, ze)], "st_brick")
    g.poly([(pv1, yf, zp), (x1, yf, zp), (x1, yf, ze), (pv1, yf, ze)], "st_brick")
    # string course under the eaves and a band at sill height
    for zz, hh in ((ze - 0.18, 0.12), (zb + 1.35, 0.07)):
        g.box((0, yf - 0.02, zz), (x1 - x0, 0.06, hh), "st_dressing")
        g.box((0, yb + 0.02, zz), (x1 - x0, 0.06, hh), "st_dressing")
        for x in (x0 - 0.02, x1 + 0.02):
            g.box((x, (yf + yb) / 2, zz), (0.06, yb - yf, hh), "st_dressing")
    for (x, y, sx, sy) in ((x0, yf, -1, -1), (x0, yb, -1, 1)):
        quoins(g, x, y, zp, ze, sx, sy)
    for (x, y, sx, sy) in ((x1, yf, 1, -1), (x1, yb, 1, 1)):
        quoins(g, x, y, zp, ze2, sx, sy)
    for (y, sy) in ((yf, -1), (yb, 1)):
        quoins(g, xw0, y, ze, ze2, -1, sy)
    # roof of the hall with a gable at -X (the house closes it at +X)
    slope_z = gable_roof_x(g, x0, xw0, yf, yb, ze, zr, over=0.35)
    gable_wall(g, x0, yf, yb, ze, zr, -1)
    # the station house's upper storey, a band at the floor, its roof with the ridge across (gables front and back)
    walls_box(g, xw0, x1, yf, yb, ze, ze2)
    for zz in (ze2 - 0.18,):
        g.box(((xw0 + x1) / 2, yf - 0.02, zz), (x1 - xw0, 0.06, 0.12), "st_dressing")
        g.box(((xw0 + x1) / 2, yb + 0.02, zz), (x1 - xw0, 0.06, 0.12), "st_dressing")
        g.box((x1 + 0.02, (yf + yb) / 2, zz), (0.06, yb - yf, 0.12), "st_dressing")
    g2 = C.Geo()
    gable_roof_x(g2, yf, yb, -x1, -xw0, ze2, zr2, over=0.12)
    gable_wall(g2, yf, -x1, -xw0, ze2, zr2, -1)
    gable_wall(g2, yb, -x1, -xw0, ze2, zr2, 1)
    g.extend(g2, xf=lambda q: np.array([-q[1], q[0], q[2]]))
    xw = (xw0 + x1) / 2
    for y, s in ((yf, -1), (yb, 1)):                 # bargeboards with a finial on both gables
        for sx in (-1, 1):
            bar(g, (xw + sx * 1.9, y + s * 0.1, ze2 - 0.12), (xw, y + s * 0.1, zr2 + 0.03), 0.05, 0.2, "st_paint_cream")
        g.lathe([(0.05, zr2), (0.05, zr2 + 0.3), (0.0, zr2 + 0.6)], "st_paint_cream", axis="z", center=(xw, y + s * 0.1, 0), n=8)
    # the pavilion: brick block from ypf to the main wall, its own gable to the platform, taller
    pze, pzr = ze + 0.75, zr + 0.2
    walls_box(g, pv0, pv1, ypf, yf + 0.01, zp, pze, skip=("+y",))
    walls_box(g, pv0 - 0.05, pv1 + 0.05, ypf - 0.05, yf, zb, zp, "st_dressing", skip=("+y",))
    for (x, sx) in ((pv0, -1), (pv1, 1)):
        quoins(g, x, ypf, zp, pze, sx, -1)
    # pavilion roof: ridge along Y from the front over the main roof
    yc_ridge_end = (yf + yb) / 2
    over = 0.3
    half = (pv1 - pv0) / 2 + over
    pslope = (pzr - pze) / ((pv1 - pv0) / 2)
    pzo = pze - over * pslope
    ya, yb2 = ypf - 0.25, yc_ridge_end
    for s in (-1, 1):
        xe = s * half
        pts = [(xe, ya, pzo), (xe, yb2, pzo), (0, yb2, pzr), (0, ya, pzr)]
        g.poly(pts if s > 0 else pts[::-1], "st_slate")
        low = [(p[0], p[1], p[2] - 0.12) for p in pts]
        g.poly(low[::-1] if s > 0 else low, "st_paint_cream", col=(0.7, 0.7, 0.7))
        g.cylinder((xe + s * 0.06, ya, pzo - 0.14), (xe + s * 0.06, yb2, pzo - 0.14), 0.06, "st_iron", n=8)
    g.cylinder((0, ya, pzr + 0.02), (0, yb2, pzr + 0.02), 0.075, "st_ridge", n=8)
    # pavilion gable wall, bargeboards with a little fretwork and a finial
    tri = [(pv0, ypf, pze), (pv1, ypf, pze), (0, ypf, pzr)]
    g.poly(tri, "st_brick")
    for s in (-1, 1):
        bar(g, (s * half, ya - 0.02, pzo - 0.02), (0, ya - 0.02, pzr + 0.02), 0.06, 0.24, "st_paint_cream")
    g.lathe([(0.06, pzr), (0.06, pzr + 0.35), (0.1, pzr + 0.4), (0.0, pzr + 0.75)], "st_paint_cream", axis="z", center=(0, ya, 0), n=8)
    g.box((0, ypf - 0.03, pze - 0.1), (pv1 - pv0, 0.08, 0.14), "st_dressing")
    # the clock in the gable: a round dial with a dark rim and gilt hands
    cz = pze + 0.38
    cy = ypf - 0.04
    g.lathe([(0.0, cy - 0.06), (0.44, cy - 0.06), (0.44, cy + 0.02)], "st_paint_green", axis="y", center=(0, 0, cz), n=24, cap0=False, cap1=False)
    g.lathe([(0.0, cy - 0.065), (0.37, cy - 0.065)], "st_clock_face", axis="y", center=(0, 0, cz), n=24, cap0=False, cap1=False)
    for k in range(12):
        a = 2 * math.pi * k / 12
        g.box((0.31 * math.sin(a), cy - 0.075, cz + 0.31 * math.cos(a)), (0.03, 0.01, 0.06 if k % 3 else 0.1), "st_iron", yaw=0,
              xf=None)
    bar(g, (0, cy - 0.085, cz), (0.0, cy - 0.085, cz + 0.27), 0.02, 0.025, "st_gold")
    bar(g, (0, cy - 0.09, cz), (0.18, cy - 0.09, cz - 0.08), 0.02, 0.03, "st_gold")
    # the door: double doors in an arched opening with a fanlight, stone surround and steps
    dz0, dw, dh = zb, 1.5, 2.45
    g.poly([(-dw / 2, ypf - 0.006, dz0), (dw / 2, ypf - 0.006, dz0), (dw / 2, ypf - 0.006, dz0 + dh), (-dw / 2, ypf - 0.006, dz0 + dh)], "st_paint_green")
    for s in (-1, 1):
        g.poly([(s * dw / 2, ypf - 0.006, dz0), (s * dw / 2, ypf, dz0), (s * dw / 2, ypf, dz0 + dh + 0.55), (s * dw / 2, ypf - 0.006, dz0 + dh + 0.55)][::(1 if s > 0 else -1)], "st_dressing")
        for k in range(2):           # door panels
            g.box((s * dw / 4, ypf - 0.02, dz0 + 0.55 + k * 1.05), (dw / 2 - 0.2, 0.03, 0.8), "st_paint_green", col=(0.8, 0.8, 0.8))
        g.box((s * 0.06, ypf - 0.04, dz0 + 1.2), (0.03, 0.04, 0.12), "st_gold")
    g.box((0, ypf - 0.02, dz0 + dh / 2), (0.04, 0.03, dh), "st_iron")
    g.poly([(-dw / 2, ypf - 0.006, dz0 + dh), (dw / 2, ypf - 0.006, dz0 + dh), (dw / 2, ypf - 0.006, dz0 + dh + 0.55), (-dw / 2, ypf - 0.006, dz0 + dh + 0.55)], "st_window")
    g.box((0, ypf - 0.03, dz0 + dh + 0.03), (dw, 0.05, 0.06), "st_paint_cream")
    for k in (-1, 0, 1):
        g.box((k * 0.37, ypf - 0.03, dz0 + dh + 0.28), (0.03, 0.04, 0.5), "st_paint_cream")
    # door surround: pilasters and a pediment-like cornice
    for s in (-1, 1):
        g.box((s * (dw / 2 + 0.14), ypf - 0.04, dz0 + (dh + 0.6) / 2), (0.24, 0.1, dh + 0.6), "st_dressing")
    g.box((0, ypf - 0.07, dz0 + dh + 0.72), (dw + 0.65, 0.16, 0.16), "st_dressing")
    g.box((0, ypf - 0.04, dz0 + dh + 0.62), (dw + 0.5, 0.1, 0.06), "st_dressing")
    # windows: the front (to the platform) and the back (to the road)
    for x in (-5.4, -4.0, -2.75, 2.75, 4.0, 5.4):
        window(g, x, yf, -1, zb + 1.15, 0.85, 1.75, panes=(2, 4))
    for x in (-5.4, -4.0, -2.6, 2.6, 4.0, 5.4):
        window(g, x, yb, 1, zb + 1.15, 0.85, 1.75, panes=(2, 4))
    for x in (4.25, 5.75):
        window(g, x, yf, -1, zb + 4.0, 0.8, 1.5, panes=(2, 4))
        window(g, x, yb, 1, zb + 4.0, 0.8, 1.5, panes=(2, 4))
    # a small round window in the house's front gable
    g.lathe([(0.0, yf - 0.004), (0.26, yf - 0.004)], "st_window", axis="y", center=(xw, 0, ze2 + 0.6), n=16, cap0=False, cap1=False)
    g.lathe([(0.26, yf - 0.006), (0.36, yf - 0.006)], "st_dressing", axis="y", center=(xw, 0, ze2 + 0.6), n=16, cap0=False, cap1=False)
    # the back door (to the road) with a small hood
    g.poly([(0.65, yb + 0.002, zb), (-0.65, yb + 0.002, zb), (-0.65, yb + 0.002, zb + 2.4), (0.65, yb + 0.002, zb + 2.4)], "st_paint_green")
    g.box((0, yb + 0.03, zb + 2.55), (1.7, 0.06, 0.3), "st_dressing")
    for k in range(2):
        g.box((0, yb + 0.02, zb + 0.6 + k * 1.0), (1.0, 0.02, 0.75), "st_paint_green", col=(0.8, 0.8, 0.8))
    g.box((0, yb + 0.27, zb + 2.75), (1.9, 0.55, 0.06), "st_slate")
    for s in (-1, 1):
        bar(g, (s * 0.85, yb, zb + 2.35), (s * 0.85, yb + 0.5, zb + 2.72), 0.05, 0.05, "st_paint_cream")
    # gable ends: a round window each, two windows below
    for x, sx in ((x0, -1), (x1, 1)):
        for yy, wz, wh in ((5.1, zb + 1.15, 1.7), (6.5, zb + 1.15, 1.7)) + (((5.1, zb + 4.0, 1.5), (6.5, zb + 4.0, 1.5)) if sx > 0 else ()):
            yc0 = (yf + yb) / 2
            w2 = C.Geo()
            window(w2, (yc0 - yy) if sx > 0 else (yy - yc0), 0.0, 1, wz, 0.8, wh, panes=(2, 4))
            if sx > 0:
                g.extend(w2, xf=lambda q, x=x, yc0=yc0: np.array([x + q[1], yc0 - q[0], q[2]]))
            else:
                g.extend(w2, xf=lambda q, x=x, yc0=yc0: np.array([x - q[1], yc0 + q[0], q[2]]))
        if sx > 0:
            continue
        # round window in the gable
        zc = ze + 0.65
        g.lathe([(0.3, x + sx * 0.002), (0.0, x + sx * 0.002)] if sx > 0 else [(0.0, x + sx * 0.002), (0.3, x + sx * 0.002)], "st_window", axis="x",
                center=(0, (yf + yb) / 2, zc), n=16, cap0=False, cap1=False)
        g.lathe([(0.42, x + sx * 0.002), (0.3, x + sx * 0.002)] if sx > 0 else [(0.3, x + sx * 0.002), (0.42, x + sx * 0.002)], "st_dressing", axis="x",
                center=(0, (yf + yb) / 2, zc), n=16, cap0=False, cap1=False)
    # chimneys: one on each gable, one tall on the ridge behind the pavilion
    chimney(g, x0 + 0.45, (yf + yb) / 2, zr - 0.6, zr + 1.05, w=0.75, d=0.55)
    chimney(g, -3.6, (yf + yb) / 2 + 0.6, slope_z((yf + yb) / 2 + 0.6) - 0.3, zr + 0.85, w=0.6, d=0.5)
    chimney(g, x1 - 0.5, (yf + yb) / 2, zr2 - 1.0, zr2 + 0.9, w=0.6, d=0.75)
    # the awning along the front, either side of the pavilion: glazed lean-to on cast brackets with a valance
    za, ya_out = zb + 3.05, 2.55
    for xa, xb in ((x0 + 0.1, pv0 - 0.35), (pv1 + 0.35, x1 - 0.1)):
        q = [(xa, ya_out, za), (xb, ya_out, za), (xb, yf, za + 0.45), (xa, yf, za + 0.45)]
        g.poly(q, "st_canopy_roof")
        g.poly([(p[0], p[1], p[2] - 0.05) for p in q][::-1], "st_canopy_roof", col=(0.75, 0.75, 0.75))
        nrib = int((xb - xa) / 0.5)
        for k in range(nrib + 1):
            x = xa + (xb - xa) * k / nrib
            bar(g, (x, ya_out, za + 0.02), (x, yf, za + 0.47), 0.03, 0.035, "st_canopy_roof", col=(0.9, 0.9, 0.9))
        zigzag_strip(g, xa, xb, ya_out - 0.01, za + 0.02, 0.32, 0.16, "st_paint_cream", facing=-1)
        for x in np.linspace(xa + 0.4, xb - 0.4, 3):
            pts = [(x, yf, za - 0.75), (x, yf - 0.6, za - 0.45), (x, yf - 1.2, za - 0.15), (x, ya_out + 0.05, za - 0.02)]
            for a, b in zip(pts[:-1], pts[1:]):
                bar(g, a, b, 0.05, 0.05, "st_paint_green")
            bar(g, (x, yf, za - 0.05), (x, ya_out + 0.05, za - 0.05), 0.05, 0.06, "st_paint_green")
    # wall lamps by the door, a bench against the front wall, a poster board, drainpipes
    for s in (-1, 1):
        x = s * 1.35
        bar(g, (x, ypf, zb + 2.6), (x, ypf - 0.3, zb + 2.6), 0.03, 0.03, "st_iron")
        g.lathe([(0.08, zb + 2.45), (0.12, zb + 2.75)], "st_lamp_glass", axis="z", center=(x, ypf - 0.32, 0), n=4, cap0=True, cap1=False, smooth=False)
        g.lathe([(0.15, zb + 2.75), (0.0, zb + 2.9)], "st_iron", axis="z", center=(x, ypf - 0.32, 0), n=4, cap0=True, smooth=False)
    for xb in (-4.7, 4.7):
        for k in range(3):
            g.box((xb, yf - 0.32 + k * 0.1, zb + 0.46), (1.6, 0.08, 0.035), "st_wood", col=tone(rng))
        for dx in (-0.7, 0.7):
            bar(g, (xb + dx, yf - 0.4, zb), (xb + dx, yf - 0.35, zb + 0.46), 0.05, 0.05, "st_iron")
            bar(g, (xb + dx, yf - 0.06, zb), (xb + dx, yf - 0.04, zb + 0.9), 0.05, 0.05, "st_iron")
        g.box((xb, yf - 0.05, zb + 0.72), (1.6, 0.03, 0.3), "st_wood", col=tone(rng))
    for x in (-3.35, 3.35):
        g.box((x, yf - 0.03, zb + 1.85), (0.75, 0.04, 1.0), "st_paint_green")
        g.box((x, yf - 0.055, zb + 1.85), (0.62, 0.01, 0.86), "st_paint_cream", col=(0.95, 0.9, 0.8))
    for (x, y) in ((x0 + 0.08, yf - 0.08), (x1 - 0.08, yf - 0.08), (x0 + 0.08, yb + 0.08), (x1 - 0.08, yb + 0.08)):
        g.cylinder((x, y, zb + 0.05), (x, y, ze - 0.05), 0.045, "st_iron", n=8)
    # iron cresting along the hall's ridge (reads from above as a fine dark line with finials)
    for xa_, xb_ in ((x0 - 0.2, -0.3), (0.3, xw0 - 0.1)):
        g.box(((xa_ + xb_) / 2, (yf + yb) / 2, zr + 0.2), (xb_ - xa_, 0.03, 0.025), "st_iron")
        n_ = int((xb_ - xa_) / 0.25)
        for k in range(n_ + 1):
            xk = xa_ + (xb_ - xa_) * k / n_
            g.box((xk, (yf + yb) / 2, zr + 0.13), (0.02, 0.02, 0.16 if k % 2 else 0.24), "st_iron")
    # the road side: two notice boards, a lamp on a bracket over the door, tubs either side of it
    for x in (-2.2, 2.2):
        g.box((x, yb + 0.03, zb + 1.6), (1.1, 0.05, 0.8), "st_paint_green")
        g.box((x, yb + 0.06, zb + 1.6), (0.96, 0.01, 0.66), "st_poster", col=(0.92, 0.9, 0.82))
        g.box((x - 0.2, yb + 0.067, zb + 1.7), (0.4, 0.005, 0.3), "st_poster", col=(0.6, 0.25, 0.22))
    bar(g, (0.0, yb, zb + 3.2), (0.0, yb + 0.45, zb + 3.2), 0.03, 0.03, "st_iron")
    g.lathe([(0.08, zb + 2.95), (0.12, zb + 3.2)], "st_lamp_glass", axis="z", center=(0.0, yb + 0.45, 0), n=4, cap0=True, cap1=False, smooth=False)
    g.lathe([(0.16, zb + 3.2), (0.0, zb + 3.35)], "st_iron", axis="z", center=(0.0, yb + 0.45, 0), n=4, cap0=True, smooth=False)
    for x in (-0.95, 0.95):
        g.lathe([(0.0, zb), (0.22, zb), (0.25, zb + 0.4), (0.0, zb + 0.4)], "st_wood", axis="z", center=(x, yb + 0.32, 0), n=8, cap0=False, cap1=False, smooth=False)
        blob(g, (x, yb + 0.32, zb + 0.38), 0.24, 0.55, "st_hedge", n=8)
        for k in range(4):
            a_ = k * 1.6
            g.box((x + 0.16 * math.cos(a_), yb + 0.32 + 0.16 * math.sin(a_), zb + 0.75), (0.06, 0.06, 0.06), "st_flower")
    # milk churns and a sack trolley by the back door (the road side)
    for k, dx in enumerate((1.45, 1.81, 2.17)):
        yy = yb + 0.3
        g.lathe([(0.0, zb), (0.17, zb), (0.17, zb + 0.5), (0.1, zb + 0.62), (0.1, zb + 0.72), (0.0, zb + 0.72)], "st_dressing", axis="z",
                center=(dx, yy, 0), n=12, cap0=False, cap1=False, smooth=True)
    return g


# ------------------------------------------------------------------ the depot

def arch_ring(cx, cy, cz, r_in, r_out, a0, a1, n, axis_plane="yz"):
    """Points of an arch band in a vertical plane: a list of quads [(inner a, inner b, outer b, outer a)]."""
    quads = []
    for k in range(n):
        u0 = a0 + (a1 - a0) * k / n
        u1 = a0 + (a1 - a0) * (k + 1) / n
        ia = (r_in * math.cos(u0), r_in * math.sin(u0))
        ib = (r_in * math.cos(u1), r_in * math.sin(u1))
        oa = (r_out * math.cos(u0), r_out * math.sin(u0))
        ob = (r_out * math.cos(u1), r_out * math.sin(u1))
        quads.append((ia, ib, ob, oa))
    return quads


def wall_with_arch(g, x, y0, y1, z0, z1, ay0, ay1, spring, rise, sx, slot="st_brick", n=10, thick=0.45, gable=None, inner_slot=None):
    """A wall in the plane x = const facing sx*X (and its inner face, thick back) with an arched opening
    (ay0..ay1, straight sides to `spring`, a segmental head `rise` high). gable: (z_eave, z_ridge) adds the triangle."""
    w = ay1 - ay0
    yc = (ay0 + ay1) / 2
    half = w / 2
    r = (half * half + rise * rise) / (2 * rise)
    cz = spring + rise - r
    amax = math.asin(half / r)
    head = []
    for k in range(n + 1):
        a = -amax + 2 * amax * k / n
        head.append((yc + r * math.sin(a), cz + r * math.cos(a)))
    for face, xx in ((sx, x), (-sx, x - sx * thick)):
        # the wall around the opening as strips: left of it, right of it, and above it column by column
        polys = [[(y0, z0), (ay0, z0), (ay0, z1), (y0, z1)], [(ay1, z0), (y1, z0), (y1, z1), (ay1, z1)]]
        for (ya, za), (yb, zb) in zip(head[:-1], head[1:]):
            polys.append([(ya, za), (yb, zb), (yb, z1), (ya, z1)])
        for pl in polys:
            if abs(pl[0][0] - pl[1][0]) < 1e-6 and abs(pl[2][1] - pl[1][1]) < 1e-6:
                continue
            pts = [(xx, yy, zz) for yy, zz in pl]
            # pl is CCW seen from +X looking back? Points go +y then up: seen from +X that is CCW when y points left.
            g.poly(pts if face > 0 else pts[::-1], slot if face == sx else (inner_slot or slot))
        if gable:
            zeave, zridge = gable
            ym = (y0 + y1) / 2
            tri = [(xx, y0, z1), (xx, y1, z1), (xx, ym, zridge)]
            g.poly(tri if face > 0 else tri[::-1], slot if face == sx else (inner_slot or slot))
    # reveals of the opening
    for k in range(len(head) - 1):
        (ya, za), (yb, zb) = head[k], head[k + 1]
        pts = [(x, ya, za), (x, yb, zb), (x - sx * thick, yb, zb), (x - sx * thick, ya, za)]
        g.poly(pts[::-1] if sx > 0 else pts, slot)
    for yy, s in ((ay0, 1), (ay1, -1)):
        pts = [(x, yy, z0), (x, yy, spring), (x - sx * thick, yy, spring), (x - sx * thick, yy, z0)]
        g.poly(pts[::-1] if (s * sx) > 0 else pts, slot)
    return head


DOOR_HINGE_X, DOOR_HINGE_Y = 6.12, 2.0      # art-rail: the doors' hinges (x1 + 0.12, +-2.0); depot_door_l at +Y, _r at -Y


def door_leaf(s, rng):
    """One planked door leaf in its own frame (art-rail, day 2026-11-22): origin on the hinge, local x along the leaf,
    the cream face (inside when shut) on the side ci of local y."""
    ci = -1.0 if s > 0 else 1.0
    lf = C.Geo()
    for k in range(10):
        lf.box((0.1 + k * 0.193, 0.0, 2.15), (0.181, 0.07, 4.3), "dp_door", col=tone(rng, 0.9, 1.05), bottom=False)
    lf.box((0.97, ci * 0.04, 2.15), (1.86, 0.012, 4.15), "st_paint_cream")
    for zz in (0.5, 2.15, 3.8):
        lf.box((0.97, -ci * 0.06, zz), (1.86, 0.04, 0.14), "dp_door", col=(0.8, 0.8, 0.8))
    for (za, zb_) in ((0.5, 2.15), (2.15, 3.8)):
        bar(lf, (0.12, -ci * 0.06, za), (1.82, -ci * 0.06, zb_), 0.04, 0.12, "dp_door", col=(0.8, 0.8, 0.8))
    for zz in (0.8, 3.5):
        lf.box((0.5, -ci * 0.085, zz), (1.0, 0.02, 0.06), "st_iron")
    lf.box((0.0, 0.0, 2.15), (0.08, 0.08, 4.3), "st_iron")
    return lf


def depot_door(s):
    """depot_door_l (s +1) or _r (s -1): the leaf SHUT across the doorway, its origin on its hinge. The game turns it
    about Z to open it: +135 degrees in Blender for _l (Unreal yaw -135), -135 for _r (Unreal yaw +135)."""
    rng = np.random.default_rng(31 + (s > 0))
    lf = door_leaf(s, rng)
    d = np.array([0.0, -s, 0.0])
    yv = np.array([1.0, 0.0, 0.0]) if s > 0 else np.array([-1.0, 0.0, 0.0])
    g = C.Geo()
    g.extend(lf, xf=lambda q: q[0] * d + q[1] * yv + np.array([0, 0, q[2]]))
    return g


def depot(doors=True):
    """An engine shed of one road, about 1900: x -7..7, y -4..4, doors at +X; brick with pilasters and arched
    windows, a slate roof with roof lights and a smoke vent, open planked doors, rails and a pit inside; a water crane,
    a coal stage and a lamp in the yard; a cinder yard over the tile."""
    g = C.Geo()
    rng = np.random.default_rng(31)
    x0, x1, y0, y1 = -7.0, 6.0, -4.0, 4.0          # the shed stops at 6 so its doors can stand open inside the tile
    ze, zr = 4.4, 6.05
    th = 0.45
    # the yard: cinders over the tile, a little inside its edges
    g.poly([(-7.9, -7.9, 0.025), (7.9, -7.9, 0.025), (7.9, 7.9, 0.025), (-7.9, 7.9, 0.025)], "dp_yard")
    # floor inside, the pit between the rails, rails from the back wall to the tile's centre (the game's track goes on)
    g.poly([(x0 + th, y0 + th, 0.05), (0.0, y0 + th, 0.05), (0.0, y1 - th, 0.05), (x0 + th, y1 - th, 0.05)], "st_floor_dark")
    g.poly([(0.0, y0 + th, 0.05), (x1, y0 + th, 0.05), (x1, -2.4, 0.05), (0.0, -2.4, 0.05)], "st_floor_dark")
    g.poly([(0.0, 2.4, 0.05), (x1, 2.4, 0.05), (x1, y1 - th, 0.05), (0.0, y1 - th, 0.05)], "st_floor_dark")
    g.poly([(x0 + 0.8, -0.55, -0.6), (-0.6, -0.55, -0.6), (-0.6, 0.55, -0.6), (x0 + 0.8, 0.55, -0.6)], "st_floor_dark", col=(0.5, 0.5, 0.5))
    for s in (-1, 1):
        g.poly([(x0 + 0.8, s * 0.55, 0.06), (-0.6, s * 0.55, 0.06), (-0.6, s * 0.55, -0.6), (x0 + 0.8, s * 0.55, -0.6)][::(-1 if s > 0 else 1)], "st_brick_dark")
        g.box(((x0 + th - 0.05) / 2, s * 0.795, 0.33), (-(x0 + th), 0.07, 0.15), "st_iron")
        g.box(((x0 + th - 0.05) / 2, s * 0.795, 0.425), (-(x0 + th), 0.075, 0.04), "tk_railhead")
    for k in range(int(-(x0 + th) / 0.65)):
        g.box((x0 + th + 0.3 + k * 0.65, 0, 0.12), (0.25, 2.5, 0.13), "st_wood", col=(0.6, 0.55, 0.5))
    # side walls: plinth, brick between pilasters, arched windows (outer face and an inner face)
    g.box((0, y0 + 0.02, 0.3), (x1 - x0 + 0.16, 0.12, 0.6), "st_brick_dark")
    g.box((0, y1 - 0.02, 0.3), (x1 - x0 + 0.16, 0.12, 0.6), "st_brick_dark")
    piers = [float(v) for v in np.linspace(x0, x1, 5)]
    for s, y in ((-1, y0), (1, y1)):
        for k in range(len(piers) - 1):
            xa, xb = piers[k] + 0.3, piers[k + 1] - 0.3
            xm = (xa + xb) / 2
            wy, wz0, wz1 = 1.5, 1.4, 3.1
            wtop = wz1 + 0.75
            # wall around the window: four quads on the outer face, the same inside
            for face, yy in ((s, y), (-s, y - s * th)):
                parts = [((xa, 0.0), (xb, 0.0), (xb, wz0), (xa, wz0)), ((xa, wtop), (xb, wtop), (xb, ze), (xa, ze)),
                         ((xa, wz0), (xm - wy / 2, wz0), (xm - wy / 2, wtop), (xa, wtop)),
                         ((xm + wy / 2, wz0), (xb, wz0), (xb, wtop), (xm + wy / 2, wtop))]
                for pl in parts:
                    pts = [(px, yy, pz) for px, pz in pl]
                    g.poly(pts if face < 0 else pts[::-1], "st_brick" if face == s else "st_whitewash")
            # the arched head over the window as a filled half-disc of brick around the glass
            n = 8
            r = wy / 2
            for kk in range(n):
                a0, a1 = math.pi * kk / n, math.pi * (kk + 1) / n
                p_in = [(xm + r * math.cos(a0), wz1 + r * math.sin(a0) * 0.7), (xm + r * math.cos(a1), wz1 + r * math.sin(a1) * 0.7)]
                pts = [(p_in[0][0], y, p_in[0][1]), (p_in[1][0], y, p_in[1][1]), (p_in[1][0], y, wtop), (p_in[0][0], y, wtop)]
                g.poly(pts if s > 0 else pts[::-1], "st_brick")
                ro = r + 0.14
                q = [(xm + r * math.cos(a0), wz1 + r * math.sin(a0) * 0.7), (xm + r * math.cos(a1), wz1 + r * math.sin(a1) * 0.7),
                     (xm + ro * math.cos(a1), wz1 + ro * math.sin(a1) * 0.7 + 0.04), (xm + ro * math.cos(a0), wz1 + ro * math.sin(a0) * 0.7 + 0.04)]
                pts = [(px, y + s * 0.02, pz) for px, pz in q]
                g.poly(pts if s > 0 else pts[::-1], "st_dressing")
            # glass set back, iron glazing bars
            gy = y - s * 0.2
            outline = [(xm - wy / 2, wz0), (xm + wy / 2, wz0), (xm + wy / 2, wz1)] + \
                      [(xm + r * math.cos(math.pi * kk / 8), wz1 + r * math.sin(math.pi * kk / 8) * 0.7) for kk in range(1, 8)] + [(xm - wy / 2, wz1)]
            pts = [(px, gy, pz) for px, pz in outline]
            g.poly(pts[::-1] if s > 0 else pts, "st_window")
            for kk in range(1, 4):
                g.box((xm - wy / 2 + wy * kk / 4, gy + s * 0.02, (wz0 + wz1 + 0.3) / 2), (0.03, 0.03, wz1 + 0.3 - wz0), "st_iron")
            for kk in range(1, 5):
                g.box((xm, gy + s * 0.02, wz0 + (wz1 - wz0) * kk / 4), (wy, 0.03, 0.03), "st_iron")
            # reveals and sill
            for xx, sgn in ((xm - wy / 2, 1), (xm + wy / 2, -1)):
                pts = [(xx, y, wz0), (xx, gy, wz0), (xx, gy, wz1 + 0.3), (xx, y, wz1 + 0.3)]
                g.poly(pts[::-1] if (sgn * s) > 0 else pts, "st_brick")
            g.box((xm, y + s * 0.06, wz0 - 0.04), (wy + 0.2, 0.16, 0.08), "st_dressing")
        # pilasters, with a stone cap
        for x in piers:
            g.box((x, y + s * 0.1, ze / 2), (0.6, 0.2, ze), "st_brick", bottom=False, col=(0.92, 0.92, 0.92))
            g.box((x, y + s * 0.12, ze - 0.1), (0.7, 0.26, 0.15), "st_dressing")
        # a corbel course under the eaves
        g.box((0, y + s * 0.06, ze - 0.12), (x1 - x0 + 0.4, 0.12, 0.2), "st_brick", col=(0.85, 0.85, 0.85))
    # front gable with the doorway (at +X) and the back gable (at -X) with a round window
    head = wall_with_arch(g, x1, y0, y1, 0.0, ze, -1.95, 1.95, 4.3, 0.75, 1, gable=(ze, zr), thick=th, inner_slot="st_whitewash")
    # voussoirs round the doorway
    n = len(head) - 1
    for k in range(n):
        (ya, za), (yb, zb) = head[k], head[k + 1]
        cy, cz0 = 0.0, 4.3 + 0.75 - ((1.95 ** 2 + 0.75 ** 2) / (2 * 0.75))
        def out(p):
            v = np.array([p[0] - cy, p[1] - cz0])
            v = v / np.linalg.norm(v) * (np.linalg.norm(v) + 0.32)
            return (cy + v[0], cz0 + v[1])
        oa, ob = out((ya, za)), out((yb, zb))
        pts = [(x1 + 0.03, ya, za), (x1 + 0.03, yb, zb), (x1 + 0.03, ob[0], ob[1]), (x1 + 0.03, oa[0], oa[1])]
        g.poly(pts, "st_dressing" if k in (0, n // 2, n - 1) else "st_brick_dark", col=(1, 1, 1) if k in (0, n // 2, n - 1) else (1.3, 1.2, 1.15))
    for s in (-1, 1):                              # stone jambs (impost blocks) at the spring
        g.box((x1 + 0.03, s * 2.12, 4.3 - 0.1), (0.08, 0.38, 0.2), "st_dressing")
    # front pilasters at the corners and a stone band at the eaves across the gable
    for s in (-1, 1):
        g.box((x1 + 0.1, s * 3.7, ze / 2), (0.2, 0.6, ze), "st_brick", bottom=False, col=(0.92, 0.92, 0.92))
        g.box((x1 + 0.12, s * 3.7, ze - 0.1), (0.26, 0.7, 0.15), "st_dressing")
    g.box((x1 + 0.05, 0, ze + 0.0), (0.1, 8.2, 0.1), "st_dressing")
    # the oculus in the front gable, and a datestone-like roundel
    for xx, sx in ((x1, 1), (x0, -1)):
        zc = ze + 1.05
        prof_g = [(0.42, xx + sx * 0.01), (0.0, xx + sx * 0.01)] if sx > 0 else [(0.0, xx + sx * 0.01), (0.42, xx + sx * 0.01)]
        prof_s = [(0.58, xx + sx * 0.015), (0.42, xx + sx * 0.015)] if sx > 0 else [(0.42, xx + sx * 0.015), (0.58, xx + sx * 0.015)]
        g.lathe(prof_g, "st_window", axis="x", center=(0, 0, zc), n=20, cap0=False, cap1=False)
        g.lathe(prof_s, "st_dressing", axis="x", center=(0, 0, zc), n=20, cap0=False, cap1=False)
        for a in range(4):
            aa = a * math.pi / 4
            bar(g, (xx + sx * 0.02, -0.42 * math.cos(aa), zc - 0.42 * math.sin(aa)), (xx + sx * 0.02, 0.42 * math.cos(aa), zc + 0.42 * math.sin(aa)), 0.025, 0.025, "st_iron")
    # back wall: plain with two blind arches
    for face, xx in ((-1, x0), (1, x0 + th)):
        pts = [(xx, y1, 0.0), (xx, y0, 0.0), (xx, y0, ze), (xx, y1, ze)]
        g.poly(pts if face < 0 else pts[::-1], "st_brick" if face < 0 else "st_whitewash")
        tri = [(xx, y1, ze), (xx, y0, ze), (xx, 0.0, zr)]
        g.poly(tri if face < 0 else tri[::-1], "st_brick" if face < 0 else "st_whitewash")
    for yy in (-1.8, 1.8):
        g.box((x0 - 0.03, yy, 2.2), (0.06, 1.5, 3.0), "st_brick", col=(0.8, 0.8, 0.8))
    g.box((x0 - 0.1, 0, ze / 2), (0.2, 0.6, ze), "st_brick", col=(0.92, 0.92, 0.92))
    # the roof: slate slopes with a cream fascia, roof lights, the smoke vent on the ridge
    slope_z = gable_roof_x(g, x0, x1, y0, y1, ze, zr, over=0.4)
    for s in (-1, 1):
        for xc in [float(v) for v in np.linspace(x0 + 2.0, x1 - 1.6, 4)]:
            ya, yb_ = s * 1.0, s * 3.0
            za, zb_ = slope_z(ya) + 0.03, slope_z(yb_) + 0.03
            pts = [(xc - 0.6, yb_, zb_), (xc + 0.6, yb_, zb_), (xc + 0.6, ya, za), (xc - 0.6, ya, za)]
            g.poly(pts if s < 0 else pts[::-1], "st_rooflight")
            for dx in (-0.6, 0.0, 0.6):
                bar(g, (xc + dx, yb_, zb_ + 0.02), (xc + dx, ya, za + 0.02), 0.04, 0.04, "st_iron")
    # smoke vent: a raised louvred ridge with its own little roof, along the middle 9 m
    vx0, vx1 = -4.5, 3.5
    g.box((0, 0, zr + 0.25), (vx1 - vx0, 0.9, 0.5), "st_paint_cream", col=(0.55, 0.55, 0.52))
    for k in range(int((vx1 - vx0) / 0.3)):
        x = vx0 + 0.15 + k * 0.3
        for s in (-1, 1):
            g.box((x, s * 0.47, zr + 0.25), (0.03, 0.03, 0.45), "st_paint_cream")
    for s in (-1, 1):
        q = [(vx0 - 0.2, s * 0.85, zr + 0.5), (vx1 + 0.2, s * 0.85, zr + 0.5), (vx1 + 0.2, 0.0, zr + 0.8), (vx0 - 0.2, 0.0, zr + 0.8)]
        g.poly(q if s < 0 else q[::-1], "st_slate")
    for x in (vx0 - 0.2, vx1 + 0.2):
        tri = [(x, -0.85, zr + 0.5), (x, 0.85, zr + 0.5), (x, 0.0, zr + 0.8)]
        g.poly(tri if x > 0 else tri[::-1], "st_paint_cream")
    g.cylinder((vx0 - 0.2, 0, zr + 0.81), (vx1 + 0.2, 0, zr + 0.81), 0.06, "st_ridge", n=8)
    # the doors: two planked leaves standing open at 45 degrees to the front wall, planked and braced outside (red),
    # painted cream inside (the side that now faces the line), with strap hinges
    c45 = math.sqrt(0.5)
    if not doors:                    # keep the random sequence of the rest of the shed as it was
        for _ in range(20):
            tone(rng, 0.9, 1.05)
    for s in ((-1, 1) if doors else ()):
        hinge = np.array([x1 + 0.12, s * 2.0, 0.0])
        d = np.array([c45, s * c45, 0.0])
        n_in = np.array([c45, -s * c45, 0.0])            # the face that was inside when shut
        yv = -n_in if s > 0 else n_in                     # local y, chosen so the frame stays right-handed
        ci = -1.0 if s > 0 else 1.0                       # the side of local y the cream face is on
        lf = C.Geo()
        for k in range(10):
            lf.box((0.1 + k * 0.193, 0.0, 2.15), (0.181, 0.07, 4.3), "dp_door", col=tone(rng, 0.9, 1.05), bottom=False)
        lf.box((0.97, ci * 0.04, 2.15), (1.86, 0.012, 4.15), "st_paint_cream")
        for zz in (0.5, 2.15, 3.8):
            lf.box((0.97, -ci * 0.06, zz), (1.86, 0.04, 0.14), "dp_door", col=(0.8, 0.8, 0.8))
        for (za, zb_) in ((0.5, 2.15), (2.15, 3.8)):
            bar(lf, (0.12, -ci * 0.06, za), (1.82, -ci * 0.06, zb_), 0.04, 0.12, "dp_door", col=(0.8, 0.8, 0.8))
        for zz in (0.8, 3.5):
            lf.box((0.5, -ci * 0.085, zz), (1.0, 0.02, 0.06), "st_iron")
        lf.box((0.0, 0.0, 2.15), (0.08, 0.08, 4.3), "st_iron")
        g.extend(lf, xf=lambda q, hinge=hinge, d=d, yv=yv: hinge + q[0] * d + q[1] * yv + np.array([0, 0, q[2]]))
    # an ash pit between the rails in front of the doors (the game's track runs over it), a heap of ash and a barrow
    g.poly([(x1 + 0.4, -0.64, 0.372), (7.9, -0.64, 0.372), (7.9, 0.64, 0.372), (x1 + 0.4, 0.64, 0.372)], "dp_ash")
    for yy in (-0.67, 0.67):
        g.box(((x1 + 0.4 + 7.9) / 2, yy, 0.36), (7.9 - x1 - 0.4, 0.05, 0.05), "st_brick_dark")
    rng2 = np.random.default_rng(9)
    import vehicles as V
    hv = C.Geo()
    V.coal_heap(hv, 3.0, 4.9, -6.5, -5.0, 0.03, 0.5, seed=12, nx=10, ny=8)
    for i, f in enumerate(hv.f):
        hv.f[i] = (f[0], "dp_ash", f[2], f[3], f[4])
    g.extend(hv)
    # louvred ventilators on both roof slopes
    for sgn in (-1, 1):
        for xv in (-3.0, 1.5):
            zv = slope_z(sgn * 2.0)
            g.box((xv, sgn * 2.0, zv + 0.15), (0.7, 0.6, 0.5), "st_paint_cream", col=(0.5, 0.5, 0.48))
            for k in range(4):
                g.box((xv, sgn * 2.0 + sgn * 0.31, zv + 0.0 + k * 0.1), (0.62, 0.02, 0.03), "st_iron")
            g.box((xv, sgn * 2.0, zv + 0.45), (0.85, 0.75, 0.06), "st_slate")
    # the water crane: a fluted column with a swinging arm along the line and a leather bag
    wx, wy = 6.2, -5.4
    g.lathe([(0.32, 0.0), (0.32, 0.25), (0.2, 0.32), (0.16, 0.5), (0.13, 2.6), (0.18, 2.7), (0.18, 2.85)], "st_paint_green", axis="z", center=(wx, wy, 0), n=14, cap0=False)
    g.box((wx, wy, 2.95), (0.3, 0.3, 0.2), "st_paint_green")
    bar(g, (wx + 0.1, wy, 3.0), (wx - 2.1, wy + 0.3, 3.0), 0.18, 0.18, "st_paint_green")
    bar(g, (wx, wy, 3.1), (wx + 0.9, wy, 3.1), 0.1, 0.1, "st_iron")
    g.lathe([(0.1, 1.3), (0.12, 1.6), (0.12, 3.0)], "st_iron", axis="z", center=(wx - 2.05, wy + 0.3, 0), n=10, cap0=True, cap1=True)
    g.lathe([(0.0, 0.025), (0.9, 0.025), (0.9, 0.06), (0.0, 0.06)], "st_dressing", axis="z", center=(wx, wy, 0), n=16, cap0=False, cap1=False)
    # the coal stage: a brick base with a timber deck, coal on it, tubs and a jib
    cx0, cx1, cy0, cy1 = -3.0, 3.0, 4.7, 7.4
    walls_box(g, cx0, cx1, cy0, cy1, 0.0, 1.2, "st_brick")
    g.box(((cx0 + cx1) / 2, (cy0 + cy1) / 2, 1.24), (cx1 - cx0 + 0.2, cy1 - cy0 + 0.2, 0.08), "st_wood")
    for k in range(13):
        g.box((cx0 + 0.25 + k * 0.46, (cy0 + cy1) / 2, 1.285), (0.42, cy1 - cy0 + 0.18, 0.012), "st_wood", col=tone(rng, 0.85, 1.1))
    import vehicles as V
    V.coal_heap(g, cx0 + 0.4, cx0 + 3.4, cy0 + 0.9, cy1 - 0.2, 1.29, 0.7, seed=4, nx=14, ny=8)
    for k, x in enumerate((1.2, 1.9, 2.5)):
        g.lathe([(0.0, 1.29), (0.26, 1.29), (0.32, 1.75), (0.0, 1.75)], "st_iron", axis="z", center=(x, cy0 + 0.6 + 0.4 * (k % 2), 0), n=10, cap0=False, cap1=False)
    for x in (cx0 + 0.2, cx1 - 0.2):
        g.box((x, cy0 + 0.1, 2.3), (0.15, 0.15, 2.0), "st_wood")
    bar(g, (cx1 - 0.2, cy0 + 0.1, 3.3), (cx1 - 0.2, cy0 - 1.2, 3.0), 0.12, 0.12, "st_wood")
    g.lathe([(0.03, 2.2), (0.03, 3.0)], "st_iron", axis="z", center=(cx1 - 0.2, cy0 - 1.15, 0), n=6)
    # a yard lamp
    lx, ly = 7.3, 4.7
    g.lathe([(0.17, 0.0), (0.17, 0.12), (0.09, 0.3), (0.05, 0.4), (0.045, 3.2), (0.07, 3.26)], "st_paint_green", axis="z", center=(lx, ly, 0), n=10, cap0=False)
    g.lathe([(0.13, 3.26), (0.2, 3.66)], "st_lamp_glass", axis="z", center=(lx, ly, 0), n=4, cap0=True, cap1=False, smooth=False)
    g.lathe([(0.24, 3.66), (0.12, 3.8), (0.0, 3.9)], "st_paint_green", axis="z", center=(lx, ly, 0), n=4, cap0=True, smooth=False)
    # buffer stop at the back wall inside, and a few sleepers stacked by the shed
    g.box((x0 + th + 0.25, 0, 0.75), (0.25, 2.2, 0.35), "st_paint_cream", col=(0.6, 0.3, 0.22))
    for k in range(4):
        g.box((-5.0, -5.3 - 0.0, 0.08 + k * 0.14), (2.6, 0.26, 0.14), "st_wood", col=(0.55, 0.48, 0.42))
        g.box((-5.0, -5.6 + 0.0, 0.08 + k * 0.14), (2.6, 0.26, 0.14), "st_wood", col=(0.52, 0.46, 0.4)) if k < 3 else None
    return g


# ------------------------------------------------------------------ export and review

PARTS = {
    "st_plat_half": lambda: slab(False),
    "st_plat_end": lambda: slab(True),
    "st_fence": lambda: fence(False),
    "st_fence_end": lambda: fence(True),
    "st_canopy": canopy,
    "st_lamp": lamp,
    "st_bench": bench,
    "st_board": board,
    "st_building": building,
    "st_mid_flowers": mid_flowers,
    "st_mid_shelter": mid_shelter,
    "st_mid_goods": mid_goods,
    "st_mid_luggage": mid_luggage,
    "st_mid_posters": mid_posters,
    "st_mid_clock": mid_clock,
    "st_mid_water": mid_water,
}


def build(name):
    """A part by its full name (with _l / _r)."""
    base, side = name[:-2], name[-1]
    g = PARTS[base]()
    return g if side == "l" else mirror_y(g)


def export_all(only=None):
    meta = {"origin": "the tile's centre on the track formation; +X along the station; authored for the front half (x 0..8)",
            "platform_top_m": P, "face_from_centre_m": Y0}
    out = {}
    for base in PARTS:
        for side in ("l", "r"):
            name = f"{base}_{side}"
            if only and not name.startswith(only):
                continue
            out[name] = C.export_asset(build(name).to_object(name), name, meta)
    if not only or "depot_shed".startswith(only):
        # art-rail (day 2026-11-22): the shed without its doors; the doors are their own meshes the game swings open
        out["depot_shed"] = C.export_asset(depot(doors=False).to_object("depot_shed"), "depot_shed",
                                           {"origin": "the tile's centre on the floor (formation); doors to +X; the doors are depot_door_l/_r"})
        for side, s in (("l", 1), ("r", -1)):
            out[f"depot_door_{side}"] = C.export_asset(depot_door(s).to_object(f"depot_door_{side}"), f"depot_door_{side}",
                                                       {"origin": "on the door's hinge; shut across the doorway",
                                                        "hinge_in_shed_m": [DOOR_HINGE_X, s * DOOR_HINGE_Y, 0.0],
                                                        "open": "turn about Z: Blender %+d degrees, Unreal yaw %+d" % (135 * s, -135 * s)})
    return out


_mesh_cache = {}


def mesh_data(name):
    import bpy
    if name not in _mesh_cache:
        if name == "depot_shed":
            g = depot()
        else:
            g = build(name)
        ob = g.to_object("_" + name)
        ob.hide_render = True
        ob.hide_viewport = True
        _mesh_cache[name] = ob.data
    return _mesh_cache[name]


def put(name, x, y, z, yaw):
    import bpy
    ob = bpy.data.objects.new(name, mesh_data(name))
    ob.location = (x, y, z)
    ob.rotation_euler = (0, 0, yaw)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def hsh(*a):
    h = 2166136261
    for v in a:
        h = ((h ^ (v & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return h


def station_parts(tx0, ty0, rows, length, z=0.0):
    """The parts of a station along +X: rows across (+Y), `length` tiles along, by the contract's rules.
    Returns [(name, x, y, z, yaw)] and the track lines."""
    parts = []
    lines = []
    mid = (length - 1) // 2
    for r in range(rows):
        ty = ty0 + r
        lines.append([(tx0 + i, ty + 0.5) for i in range(-1, length + 2)])
        for p in range(length):
            tx = tx0 + p
            cx, cy = (tx + 0.5) * T, (ty + 0.5) * T
            end_back, end_front = p == 0, p == length - 1
            side_lo, side_hi = r > 0, r < rows - 1
            building_side = "lo" if (r == 0 and p == mid) else None
            # four halves: (which slab side of the tile, yaw, part side, is it the front half)
            for front in (True, False):
                yaw = 0.0 if front else math.pi
                is_end = end_front if front else end_back
                for tile_side in ("hi", "lo"):          # hi: +Y of the tile (left looking along +X)
                    part_side = ("l" if tile_side == "hi" else "r") if front else ("r" if tile_side == "hi" else "l")
                    neighbour = side_hi if tile_side == "hi" else side_lo
                    slab_name = ("st_plat_end_" if is_end else "st_plat_half_") + part_side
                    parts.append((slab_name, cx, cy, z, yaw))
                    if building_side == tile_side:
                        if front:
                            parts.append(("st_building_" + part_side, cx, cy, z, yaw))
                        continue
                    if not neighbour:
                        parts.append((("st_fence_end_" if is_end else "st_fence_") + part_side, cx, cy, z, yaw))
                    hv = hsh(tx, ty, 1 if front else 0, 1 if tile_side == "hi" else 0)
                    # canopies by the tile's column along the station, so every row is covered on the same tiles and
                    # the canopies of neighbouring rows meet over an island as one spine
                    if length >= 3 and not end_back and not end_front and (hsh(tx, 7) % 4) != 0:
                        parts.append(("st_canopy_" + part_side, cx, cy, z, yaw))
                    if hv % 2 == 0:
                        parts.append(("st_lamp_" + part_side, cx, cy, z, yaw))
                    m = (hv >> 3) % 10
                    if is_end:
                        extra = "st_mid_water_" if m % 3 == 0 else ("st_bench_" if m % 3 == 1 else None)
                    else:
                        extra = ["st_bench_", "st_bench_", "st_mid_flowers_", "st_mid_shelter_", "st_mid_goods_", "st_mid_luggage_",
                                 "st_mid_posters_", "st_mid_clock_", None, None][m]
                    if extra:
                        parts.append((extra + part_side, cx, cy, z, yaw))
                    if (r == 0 or r == rows - 1) and is_end and not neighbour:
                        parts.append(("st_board_" + part_side, cx, cy, z, yaw))
    return parts, lines


def rotate_parts(parts, lines, off_tiles):
    """A station built along +X turned 90 degrees (so it runs along +Y), then moved by whole tiles."""
    ox, oy = off_tiles[0] * T, off_tiles[1] * T
    p2 = [(n, -y + ox, x + oy, z, yaw + math.pi / 2) for n, x, y, z, yaw in parts]
    l2 = [[(-b + off_tiles[0], a + off_tiles[1]) for a, b in ln] for ln in lines]
    return p2, l2


LAYOUT = []        # every placed mesh of the review scene: (mesh id, x, y, z, yaw radians), for the Unreal review


def put_logged(name, x, y, z, yaw):
    LAYOUT.append((name, x, y, z, yaw))
    return put(name, x, y, z, yaw)


def review(which=("all",)):
    import json
    import review as R
    import vehicles as V
    out = os.path.join(C.OUT, "station")
    C.clear_scene()
    _mesh_cache.clear()
    LAYOUT.clear()
    h = lambda px, py: 0
    R.ground(-6, -8, 24, 20, h)
    lines = []
    # along X: a 3 x 5 with the building, a 2 x 3, a 1 x 1, a 1 x 2 by the depot; along Y: a 2 x 4
    sets = [station_parts(6, 1, 3, 5), station_parts(1, -2, 2, 3), station_parts(-4, -2, 1, 1), station_parts(0, 5, 1, 2)]
    sets.append(rotate_parts(*station_parts(0, 0, 2, 4), (16, -7)))
    for parts, ln in sets:
        lines += ln
        for name, x, y, z, yaw in parts:
            put_logged(name, x, y, z, yaw)
    track_parts = R.layout(lines, h) + R.layout([[(-2.5, 5.5), (-2, 5.5), (-1, 5.5)]], h)
    R.place(track_parts)
    for pid, loc, yaw in track_parts:
        LAYOUT.append((pid, loc[0], loc[1], loc[2], yaw))
    # a depot facing +X at (-3, 5) with track out of its doors
    put_logged("depot_shed", -2.5 * T, 5.5 * T, 0.0, 0.0)
    # trains: a goods train at the big station, a passenger train in the station along Y
    rail_top = 0.535
    trains = [(["veh_tender_engine", "veh_covered_van", "veh_wagon_coal", "veh_covered_van"], ((6 + 4.6) * T, 2.5 * T), 0.0),
              (["veh_tank_engine", "veh_coach", "veh_coach"], (14.5 * T, -3.4 * T), math.pi / 2)]
    for kinds, (x0, y0), yaw in trains:
        for i, k in enumerate(kinds):
            x, y = x0 - 8.0 * i * math.cos(yaw), y0 - 8.0 * i * math.sin(yaw)
            b = V.assemble(k, x, y, yaw, phase=0.0)
            b.location.z = rail_top
            LAYOUT.append((k, x, y, rail_top, yaw))
            gear, rod_x = V.running_gear(k)
            for ws, ax in gear:
                r = V.WHEELSETS[ws][0]
                LAYOUT.append((ws, x + ax * math.cos(yaw), y + ax * math.sin(yaw), rail_top + r, yaw))
            if rod_x is not None:
                for side in (1, -1):
                    a = V.CRANK_A0[side]
                    lx, ly, lz = rod_x + V.CRANK_R * math.sin(a), side * 1.0, V.ENGINE_WHEEL_R + V.CRANK_R * math.cos(a)
                    LAYOUT.append(("veh_tank_rod", x + lx * math.cos(yaw) - ly * math.sin(yaw), y + lx * math.sin(yaw) + ly * math.cos(yaw),
                                   rail_top + lz, yaw + (0 if side > 0 else math.pi)))
    os.makedirs(C.EXPORT, exist_ok=True)
    with open(os.path.join(C.EXPORT, "_r1b_layout.json"), "w", encoding="utf-8") as f:
        json.dump({"axes": "Blender metres, yaw radians about +Z", "parts": [[n, round(x, 4), round(y, 4), round(z, 4), round(yaw, 6)] for n, x, y, z, yaw in LAYOUT]}, f)
    print("LAYOUT", len(LAYOUT), "parts")
    C.review_world()
    # the game's closest zoom shows 12 tiles across (cam.fov 18, cam.min_tiles 12): judge there, and wider
    shots = (("r1b_station_3x5_12", (8.5 * T, 2.5 * T, 2.0), 12 * T, -30.0), ("r1b_station_y_12", (15.0 * T, -5.0 * T, 2.0), 12 * T, -60.0),
             ("r1b_depot_12", (-1.5 * T, 4.0 * T, 2.0), 12 * T, -30.0), ("r1b_wide_30", (5.0 * T, 2.0 * T, 2.0), 30 * T, -30.0),
             ("r1b_building_6", (8.5 * T, 1.0 * T, 3.0), 6 * T, -35.0), ("r1b_station_back_12", (8.5 * T, 2.5 * T, 2.0), 12 * T, 150.0),
             ("r1b_depot_doors_4", (-2.2 * T, 5.5 * T, 2.0), 4 * T, 60.0), ("r1b_building_front_4", (8.5 * T, 1.4 * T, 3.0), 4 * T, 165.0))
    for name, tgt, w, yaw in shots:
        C.game_camera(tgt, w, yaw=yaw, lens=36.0 / (2 * math.tan(math.radians(9.0))))
        C.render_still(os.path.join(out, name + ".jpg"), samples=96, label="r1b-art")

if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for a in argv:
        if a.startswith("export="):        # a folder of one's own (C:/ttd/export is read by every checkout's import)
            C.EXPORT = os.path.join(a.split("=", 1)[1], "tiles")
    only = next((a[5:] for a in argv if a.startswith("only=")), None)
    C.clear_scene()
    if not argv or "export" in argv:
        export_all(only)
    if "review" in argv:
        review()
