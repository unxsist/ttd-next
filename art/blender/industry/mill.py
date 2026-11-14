"""industry_flour_mill: a steam roller mill of about 1905 on 2 x 2 tiles (15 m square inside the margin).

Front (-Y) is the yard and the street. From the game camera (south-west, looking north-east):
  - the mill: five floors of red brick with buff brick bands at every floor, rows of segmental-arched windows, iron tie
    plates where the floors bear, a slate roof, a round window in the west gable;
  - the lucam: a weatherboarded hoist housing jutting from the front wall under its own little gable, the loading doors
    stacked below it on every floor (some open), the hoist chain hanging from its beam with a sack of grain on the way up;
  - the engine and boiler wing to the east, the square chimney behind it;
  - a setted yard: a cart with sacks of grain under the hoist, flour sacks stacked on a barrow by the cart door, a timber
    canopy over the door, flour dust pale on the setts, the sills, the doors and everything near them.
"""
import math
import random

import numpy as np

import ik
from ik import Z, jit, srgb, mats, vg, pt, rf

AID = "industry_flour_mill"
FLOUR_SACK = srgb("#C8C0AE")
GRAIN_SACK = srgb("#A88E68")
FLOOR = [0.0, 3.4, 6.4, 9.4, 12.4]
X0, X1, Y0, Y1 = -7.1, 2.5, -1.2, 6.2
ZP = 15.4
XL = -2.3              # the lucam's column


def dust_patch(g, cx, cy, rx, ry, rng, zfn, base=(0.42, 0.41, 0.39)):
    """Flour dust lying on the ground: pale in the middle, thinning out to nothing at a ragged edge."""
    n = 16
    rings = (0.0, 0.35, 0.7, 1.0)
    tints = (0.8, 0.72, 0.6, None)
    verts, cols = [], []
    off = rng.uniform(0, 6.28)
    for k, rr in enumerate(rings):
        for i in range(n if rr > 0 else 1):
            a = 2 * math.pi * i / n
            wob = 1.0 + 0.25 * math.sin(3 * a + off) + 0.15 * math.sin(5 * a + 2 * off) + rng.uniform(-0.2, 0.2) * (rr > 0.5)
            x, y = cx + rr * rx * wob * math.cos(a), cy + rr * ry * wob * math.sin(a)
            verts.append((x, y, zfn(x, y) + 0.012))
            t = tints[k]
            cols.append(base if t is None else (t, t * 0.99, t * 0.97))
    faces = [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)]
    for k in range(len(rings) - 2):
        b0 = 1 + k * n
        b1 = b0 + n
        for i in range(n):
            faces.append((b0 + i, b1 + i, b1 + (i + 1) % n, b0 + (i + 1) % n))
    g.add(verts, faces, "m_flour", np.array(cols))


def hanging_sack(g, x, y, z_top, rng, col=GRAIN_SACK, L=0.9, r=0.24):
    """A sack on the hoist chain: hanging by its tied neck, bellied out below."""
    prof = [(0.0, -L), (r * 0.7, -L + 0.02), (r * 0.98, -L * 0.82), (r, -L * 0.5), (r * 0.85, -L * 0.22), (r * 0.32, -0.08), (r * 0.28, -0.04), (r * 0.42, 0.0), (0.0, 0.02)]
    g.lathe(prof, 12, "m_matte", jit(col, rng, 0.06), center=(x, y, z_top), squash=(1.0, 0.72))


def mill_block(g, rng):
    roofp = rf.ridge_piece(X0, X1, Y0, Y1, ZP, 35.0, "x", (0.0, 0.0), oh=0.35, verge=(0.25, 0.25), verge_kind=("plain", "plain"), sag=0.05, seed=301)
    roofp.story = dict(new=0.05, slip=0.02, missing=1, patch=True)
    lw0, lw1, ly0 = XL - 0.85, XL + 0.85, Y0 - 1.35
    zl0, zlp = 13.55, ZP + 0.1
    lucam = rf.ridge_piece(lw0, lw1, ly0, Y0 + 2.4, zlp, 42.0, "y", (0.0, 0.0), oh=0.22, verge=(0.2, 0.0), verge_kind=("barge", None), gutter=False, sag=0.03, seed=302)
    lucam.barge_col = srgb("#5A5248")
    sh = pt.Shell(X0, Y0, X1, Y1, -0.15, roofp.z_ridge)
    W, D = X1 - X0, Y1 - Y0
    wins, doors, plates = [], [], []
    bays_front = [0.95, 2.85, 6.75, 8.65]
    sL = XL - X0
    for fi, zf in enumerate(FLOOR):
        top = fi == len(FLOOR) - 1
        for s in bays_front:
            wins.append((0, s, sh.opening(0, s, 1.0, zf + 0.95, 1.45, arch="seg", rise=0.16, arch_n=10, reveal=0.32)))
        if fi == 0:
            doors.append(("cart", sh.opening(0, sL, 2.5, 0.0, 2.9, arch="seg", rise=0.3, arch_n=10, reveal=0.36)))
        else:
            doors.append(("load", sh.opening(0, sL, 1.25, zf + 0.12, 2.05, reveal=0.24)))
        for s in (1.5, 3.7, 5.9):
            wins.append((3, s, sh.opening(3, s, 1.0, zf + 0.95, 1.45, arch="seg", rise=0.16, arch_n=10, reveal=0.32)))
        for s in (1.2, 3.6, 6.0, 8.4):
            if fi == 0 and s < 2:
                continue
            wins.append((2, s, sh.opening(2, s, 1.0, zf + 0.95, 1.45, arch="seg", rise=0.16, arch_n=10, reveal=0.32)))
        if fi >= 2:
            for s in (1.4, 3.7, 6.0):
                wins.append((1, s, sh.opening(1, s, 1.0, zf + 0.95, 1.45, arch="seg", rise=0.16, arch_n=10, reveal=0.32)))
    oc = sh.opening(3, D / 2, 1.0, ZP + 0.6, 0.6, arch="round", arch_n=10, reveal=0.3)

    bands = [zf + 0.0 for zf in FLOOR[1:]] + [ZP - 0.45]

    def mat(k, s, z):
        if z < 0.8:
            return ("m_brick_red", (0.82, 0.78, 0.76))
        for zb in bands:
            if zb - 0.12 < z < zb + 0.18:
                return ("m_brick_buff", (0.94, 0.92, 0.88))
        return ("m_brick_red", (1.0, 1.0, 1.0))

    def shade(v):
        t = min(max(v[2] / 1.8, 0.0), 1.0)
        up = min(max((v[2] - ZP + 1.0) / 1.2, 0.0), 1.0)
        return (0.78 + 0.22 * t * t * (3 - 2 * t)) * (1.0 - 0.12 * up)
    zs = [0.8] + sum(([zb - 0.12, zb + 0.18] for zb in bands), []) + [ZP]
    sh.build(g, mat, clip=roofp.wall_clip(), zsplit=zs, uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.0)
    pt.band(g, sh, 0.8, 0.14, 0.05, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.03))
    pt.band(g, sh, ZP - 0.3, 0.24, 0.08, "m_brick_buff", (0.86, 0.84, 0.8), walls=(0, 2))
    for k, s, f in wins:
        g.push(f)
        ik.arched_window(g, 1.0, 1.45, 0.16, rng, nx=3, nz=4, broken=0.04, brick_slot="m_brick_buff", col=jit(srgb("#3B3A36"), rng, 0.05),
                         head="brick" if k in (0, 3) else None)
        # flour on the sills near the loading column
        if k == 0 and abs(s - sL) < 2.5:
            g.box((-0.55, -0.075, -0.02), (0.55, 0.05, -0.008), "m_flour", (0.92, 0.9, 0.88))
        g.pop()
    for kind, f in doors:
        g.push(f)
        if kind == "cart":
            import more
            more._big_door(g, 2.5, 3.0, rng, (0.78, 0.76, 0.72), open_deg=(100, 96), y=0.03)
            g.add([(-1.5, 3.6, -0.05), (1.5, 3.6, -0.05), (1.5, 3.6, 3.4), (-1.5, 3.6, 3.4), (-1.5, 0.36, -0.05), (1.5, 0.36, -0.05), (1.5, 0.36, 3.4), (-1.5, 0.36, 3.4)],
                  [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", (0.06, 0.058, 0.055))
            # the inside is white with flour: a floor and sacks just in the gloom
            g.box((-1.4, 0.4, 0.0), (1.4, 3.5, 0.03), "m_flour", (0.5, 0.49, 0.47))
            for (sx, sy, rz) in ((-0.8, 2.6, 0), (-0.3, 2.7, 4), (0.2, 2.6, -3), (-0.55, 2.65, 2)):
                pt.sack(g, sx, sy, rz + 90, rng, L=0.8, r=0.22, col=jit(FLOUR_SACK, rng, 0.05), z=0.03 + (0.27 if sx == -0.55 else 0.0))
            g.anchor("door", (0.0, -1.0, 0.0))
        else:
            # the loading door: two leaves, the dust on them, one floor's doors standing open
            open_ = rng.random() < 0.5
            col = jit((0.86, 0.84, 0.8), rng, 0.05)
            for sgn in (-1, 1):
                g.push(vg.translate(sgn * 0.62, 0.06, 0.0) @ vg.rot_z(sgn * 100 if open_ else 0))
                for i in range(3):
                    a, b = -sgn * 0.62 * i / 3, -sgn * 0.62 * (i + 1) / 3
                    g.box((min(a, b) + 0.004, -0.03, 0.02), (max(a, b) - 0.004, 0.02, 2.02), "m_timber_bare", jit(col, rng, 0.06), uvrot=True)
                for zb in (0.3, 1.6):
                    g.box((min(0, -sgn * 0.62) + 0.03, -0.05, zb), (max(0, -sgn * 0.62) - 0.03, -0.03, zb + 0.12), "m_iron", ik.IRON)
                g.pop()
            g.add([(-0.7, 0.5, -0.02), (0.7, 0.5, -0.02), (0.7, 0.5, 2.1), (-0.7, 0.5, 2.1)], [(0, 1, 2, 3)], "nosnow_interior", (0.05, 0.048, 0.045))
            g.box((-0.75, -0.18, -0.12), (0.75, 0.24, 0.0), "m_ashlar_trim", ik.STONE, bevel=True)
            g.box((-0.6, -0.17, 0.0), (0.6, 0.15, 0.012), "m_flour", (0.95, 0.93, 0.9))
        g.pop()
    # tie plates where every floor's beams bear on the walls
    for fi, zf in enumerate(FLOOR[1:]):
        for s in (1.9, 3.85, 5.75, 7.7):
            pt.tie_plate(g, sh, 0, s, zf + 0.45, rng)
        for s in (2.6, 4.8):
            pt.tie_plate(g, sh, 3, s, zf + 0.45, rng)
    g.push(oc)
    ik.arched_window(g, 1.0, 0.6, 0.5, rng, nx=2, nz=2, brick_slot="m_brick_buff")
    g.pop()
    # the lucam: weatherboard on a timber frame, carried on raking struts, the hoist beam out of its gable
    tc = (0.88, 0.85, 0.8)
    ik.board_wall(g, (lw0, Y0 + 0.02), (lw0, ly0), zl0, zlp, rng, slot="m_timber_bare", col=tc, out=(-1, 0))
    ik.board_wall(g, (lw1, ly0), (lw1, Y0 + 0.02), zl0, zlp, rng, slot="m_timber_bare", col=tc, out=(1, 0))
    zrl = zlp + (lw1 - lw0) / 2 * math.tan(math.radians(42))
    ik.board_gable(g, (lw0, ly0), (lw1, ly0), zl0, zlp, zrl - 0.1, rng, slot="m_timber_bare", col=tc, out=(0, -1), gaps=[(0.35, 1.35, zl0 + 0.15, zl0 + 2.0)])
    g.box((lw0 - 0.04, ly0 - 0.04, zl0 - 0.2), (lw1 + 0.04, Y0, zl0 + 0.02), "m_timber", jit((0.6, 0.56, 0.52), rng, 0.04))
    for sx in (lw0 + 0.12, lw1 - 0.12):
        g.beam((sx, Y0 - 0.02, zl0 - 1.7), (sx, ly0 + 0.25, zl0 - 0.12), 0.12, 0.14, "m_timber", jit((0.6, 0.56, 0.52), rng, 0.04), up=(1, 0, 0))
    g.add([(XL - 0.5, ly0 + 0.3, zl0 + 0.15), (XL + 0.5, ly0 + 0.3, zl0 + 0.15), (XL + 0.5, ly0 + 0.3, zl0 + 2.0), (XL - 0.5, ly0 + 0.3, zl0 + 2.0)], [(0, 1, 2, 3)],
          "nosnow_interior", (0.04, 0.038, 0.035))
    g.box((XL - 0.1, ly0 - 1.05, zrl - 0.55), (XL + 0.1, ly0 + 0.4, zrl - 0.35), "m_timber", jit((0.6, 0.56, 0.52), rng, 0.04))
    g.push(vg.frame((XL, ly0 - 0.9, zrl - 0.62), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
    g.lathe([(0.0, -0.04), (0.16, -0.04), (0.16, 0.04), (0.0, 0.04)], 12, "m_iron", ik.IRON)
    g.pop()
    zs_ = 7.2
    ik.rope(g, [(XL, ly0 - 0.9 - 0.16, zrl - 0.62), (XL, ly0 - 0.9 - 0.16, zs_ + 0.02)], r=0.014, col=srgb("#3A3632"))
    hanging_sack(g, XL, ly0 - 1.06, zs_, rng)
    ik.rope(g, [(XL, ly0 - 0.9 + 0.16, zrl - 0.62), (XL + 0.03, ly0 - 0.9 + 0.16, 1.4)], r=0.012, col=srgb("#5A5048"))
    g.anchor("hoist", (XL, ly0 - 1.06, zs_))
    info = rf.build(g, [roofp, lucam], rf.style("slate", (0.84, 0.84, 0.88), var=0.2), seed=301)
    for (a, b, out, gut, piece) in info["eaves"]:
        if gut and piece is roofp and np.linalg.norm(b - a) > 3:
            t = (b - a) / np.linalg.norm(b - a)
            pt.downpipe(g, a + out * 0.045 - Z * 0.11 + t * 0.15, tuple((a + t * 0.4 - out * (piece.oh - 0.065))[:2]), kick=(out[0], out[1]))
    # the canopy over the cart door: boards on two iron brackets, flour on top
    ca, cb = XL - 1.7, XL + 1.7
    zc = 3.75
    g.hexa([(ca, Y0 - 1.3, zc - 0.05), (cb, Y0 - 1.3, zc - 0.05), (cb, Y0, zc + 0.35), (ca, Y0, zc + 0.35), (ca, Y0 - 1.3, zc + 0.02), (cb, Y0 - 1.3, zc + 0.02),
            (cb, Y0, zc + 0.42), (ca, Y0, zc + 0.42)], "m_timber", jit((0.62, 0.58, 0.54), rng, 0.04))
    g.hexa([(ca + 0.1, Y0 - 1.15, zc + 0.022), (cb - 0.1, Y0 - 1.15, zc + 0.022), (cb - 0.1, Y0 - 0.1, zc + 0.395), (ca + 0.1, Y0 - 0.1, zc + 0.395),
            (ca + 0.1, Y0 - 1.15, zc + 0.032), (cb - 0.1, Y0 - 1.15, zc + 0.032), (cb - 0.1, Y0 - 0.1, zc + 0.405), (ca + 0.1, Y0 - 0.1, zc + 0.405)], "m_flour", (0.82, 0.8, 0.77))
    for xx in (ca + 0.2, cb - 0.2):
        g.beam((xx, Y0 - 0.01, zc - 1.0), (xx, Y0 - 1.1, zc - 0.02), 0.05, 0.08, "m_iron", ik.IRON, up=(1, 0, 0))
    return roofp


def wing(g, rng):
    x0, x1, y0, y1, zp = X1 - 0.02, 6.95, 0.6, 4.7, 5.4
    roofp = rf.ridge_piece(x0 + 0.02, x1, y0, y1, zp, 34.0, "x", (0.0, 1.0), oh=0.3, verge=(0.0, 0.2), verge_kind=(None, "plain"), sag=0.06, seed=311)
    roofp.story = dict(new=0.06, slip=0.03, missing=1, patch=True)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)
    d = sh.opening(0, 1.1, 1.4, 0.0, 2.5, arch="seg", rise=0.2, arch_n=10, reveal=0.3)
    w2 = sh.opening(1, 1.4, 1.2, 1.3, 2.6, arch="round", arch_n=10, reveal=0.3)
    w3 = sh.opening(1, 2.9, 1.0, 1.3, 1.6, arch="seg", rise=0.15, arch_n=10, reveal=0.3)

    def shade(v):
        t = min(max(v[2] / 1.6, 0.0), 1.0)
        return 0.74 + 0.26 * t * t * (3 - 2 * t)
    sh.build(g, ("m_brick_red", (0.95, 0.93, 0.92)), clip=roofp.wall_clip(), zsplit=[0.8, zp], walls=(0, 1, 2), uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.0)
    pt.band(g, sh, 0.8, 0.12, 0.04, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.03), walls=(0, 1, 2))
    for f, w, h, r in ((w2, 1.2, 2.6, 0.6), (w3, 1.0, 1.6, 0.15)):
        g.push(f)
        ik.arched_window(g, w, h, r, rng, nx=3, nz=5, brick_slot="m_brick_buff", col=jit(srgb("#3B3A36"), rng, 0.05))
        g.pop()
    g.push(d)
    pt.door(g, 1.4, 2.5, rng, col=jit(srgb("#3D4A42"), rng, 0.05), frame_col=jit(srgb("#3D4A42"), rng, 0.05), planks=True, steps=1, worn=0.3)
    g.pop()
    rf.build(g, [roofp], rf.style("slate", (0.8, 0.8, 0.84), var=0.22), seed=311)
    zr = roofp.height(5.6, 3.6)
    ik.pipe(g, [(5.6, 3.6, zr - 0.4), (5.6, 3.6, zr + 1.8)], 0.1, ik.SOOT)
    g.lathe([(0.1, 0.0), (0.17, 0.06), (0.17, 0.24), (0.13, 0.28), (0.1, 0.25)], 10, "m_iron", ik.SOOT, center=(5.6, 3.6, zr + 1.8), cap_ends=False)
    g.anchor("steam_a", (5.6, 3.6, zr + 2.1))


def yard(g, rng, pad):
    import more
    # the cart under the hoist, sacks of grain on it, its shafts down
    cx, cy = XL - 0.3, -4.4
    g.push(vg.translate(cx, cy, pad.height(cx, cy) - 0.03) @ vg.rot_z(178))
    more.cart(g, 0.0, 0.0, rng, col=jit(srgb("#5E4A3A"), rng, 0.06))
    for (sx, sy, sz, rz) in ((-0.27, -0.55, 0.0, 90), (0.27, -0.6, 0.0, 92), (-0.27, 0.25, 0.0, 88), (0.0, -0.2, 0.27, 90)):
        pt.sack(g, sx, sy, rz, rng, L=0.78, r=0.21, col=jit(GRAIN_SACK, rng, 0.07), z=0.79 + sz)
    g.pop()
    # flour sacks stacked on a sack barrow by the door, and more on the setts
    bx, by = XL + 2.0, -2.2
    z = pad.height(bx, by)
    g.push(vg.translate(bx, by, z) @ vg.rot_z(-20))
    g.beam((-0.22, 0.25, 0.08), (-0.2, 0.45, 1.35), 0.04, 0.05, "m_timber_bare", ik.TIMBER, up=(1, 0, 0))
    g.beam((0.22, 0.25, 0.08), (0.2, 0.45, 1.35), 0.04, 0.05, "m_timber_bare", ik.TIMBER, up=(1, 0, 0))
    g.box((-0.25, -0.1, 0.02), (0.25, 0.25, 0.05), "m_iron", ik.IRON)
    for sx in (-1, 1):
        ik.wheel(g, (sx * 0.3, 0.3, 0.13), 0.13, rng, axis="x")
    for k in range(2):
        g.push(vg.frame((0.0, 0.12, 0.05 + k * 0.42), (1, 0, 0), (0, 1, 0)))
        g.lathe([(0.0, 0.0), (0.2, 0.01), (0.24, 0.12), (0.22, 0.3), (0.12, 0.38), (0.0, 0.4)], 10, "m_matte", jit(FLOUR_SACK, rng, 0.05), squash=(1.0, 0.7))
        g.pop()
    g.pop()
    for k, (sx, sy, sz, rz) in enumerate(((XL + 2.8, -1.85, 0.0, 5), (XL + 2.8, -2.35, 0.0, -4), (XL + 2.8, -2.1, 0.26, 2), (XL + 3.5, -1.9, 0.0, 85))):
        pt.sack(g, sx, sy, rz, rng, L=0.8, r=0.22, col=jit(FLOUR_SACK, rng, 0.05), z=pad.height(sx, sy) - 0.02 + sz)
    # flour dust where it is handled
    for (dx, dy, rx, ry) in ((XL, -1.9, 1.9, 1.0), (XL + 2.6, -2.2, 1.3, 0.8), (XL - 0.3, -3.6, 1.0, 0.7)):
        dust_patch(g, dx, dy, rx, ry, rng, pad.height)
    # a water butt and a ladder at the wing, bins of sweepings
    more.barrel(g, X1 + 0.5, 0.2, rng, h=1.0, r=0.33)
    pt.ladder(g, (-5.9, Y0 - 1.25, pad.height(-5.9, Y0 - 1.25)), (-5.85, Y0 - 0.12, 4.3), rng, w=0.42)
    pt.bucket(g, -5.2, Y0 - 0.6, rng)
    # the yard's wall along the west side and the gate piers at the street
    for gx in (-7.0, 2.2):
        zz = pad.height(gx, -7.1)
        g.box((gx - 0.25, -7.35, zz - 0.15), (gx + 0.25, -6.85, zz + 1.85), "m_brick_red", (0.9, 0.86, 0.84), bevel=True, uvoff=(rng.uniform(0, 2), 0))
        g.box((gx - 0.31, -7.41, zz + 1.85), (gx + 0.31, -6.79, zz + 2.0), "m_ashlar_trim", ik.STONE, bevel=True)
    pt.low_wall(g, (-7.1, -6.85), (-7.1, Y0 - 0.1), rng, h=1.6, th=0.24, slot="m_brick_red", col=(0.92, 0.88, 0.86), coping=ik.STONE_GREY, piers=False)


def build():
    rng = random.Random(1908)
    g = vg.Geo(1908)
    pad = ik.Pad(-7.45, 7.45, -7.45, 7.45, z=0.12, step=0.45, seed=29, relief=0.02, water=(0.62, 0.6, 0.58))
    pad.hole(X0 + 0.1, Y0 + 0.1, X1 - 0.1, Y1 - 0.1)
    pad.hole(X1 + 0.1, 0.7, 6.85, 4.6)
    for (cx, cy, rx, ry, dpt) in ((-5.2, -4.6, 0.9, 0.5, 0.07), (1.4, -5.8, 1.0, 0.6, 0.08), (5.4, -1.6, 0.8, 1.1, 0.08), (-6.2, 3.2, 0.6, 1.0, 0.07)):
        pad.dip(cx, cy, rx, ry, dpt)
    for (a, b) in (((XL - 1.0, -7.4), (XL - 1.0, -2.0)), ((XL + 0.4, -7.4), (XL + 0.4, -2.0))):
        pad.rut(a, b, 0.2, 0.035)

    def tint(X, Y):
        k = 0.9 - 0.1 * ik.smooth(1.0 - np.abs(X - XL + 0.3) / 1.4) * ik.smooth((-Y - 1.5) / 1.0)
        return np.stack([k, k * 0.99, k * 0.97], 1)
    pad.tints.append(tint)
    pad.build(g, "m_paving_setts", (0.92, 0.9, 0.87), var=0.14, wet=0.42)
    mill_block(g, rng)
    wing(g, rng)
    # the chimney stands in the yard against the boiler house's front, where the game camera sees it
    cx, cy = 5.75, -0.35
    g.box((cx - 0.85, cy - 0.85, -0.15), (cx + 0.85, cy + 0.85, 2.6), "m_brick_red", (0.88, 0.85, 0.83), bevel=True, uvoff=(rng.uniform(0, 2), 0))
    g.box((cx - 0.92, cy - 0.92, 2.6), (cx + 0.92, cy + 0.92, 2.78), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    g.box((cx - 0.25, cy - 0.87, 0.0), (cx + 0.25, cy - 0.84, 0.75), "m_iron", ik.SOOT)
    ik.square_stack(g, cx, cy, 2.78, 20.5, 1.55, 1.0, rng, name="chimney_a")
    yard(g, rng, pad)
    P = []
    pr = random.Random(80)
    zf = pad.height
    ik.weeds_along(P, (-6.85, -6.8), (-6.85, -1.4), pr, zf, every=0.5, off=(0.0, 0.2), side=1, big=0.3)
    ik.weeds_along(P, (-7.0, 6.5), (7.0, 6.5), pr, zf, every=0.6, off=(0.0, 0.45), side=-1, big=0.4)
    ik.weeds_along(P, (7.0, 7.0), (7.0, -7.0), pr, zf, every=0.7, off=(0.0, 0.2), side=1, big=0.35, skip=0.4)
    ik.weeds_along(P, (-6.7, -7.15), (-3.6, -7.15), pr, zf, every=0.6, off=(0.0, 0.15), side=-1, big=0.2, skip=0.5)
    ik.weeds_along(P, (1.6, -7.15), (7.0, -7.15), pr, zf, every=0.6, off=(0.0, 0.15), side=-1, big=0.25, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.65}
