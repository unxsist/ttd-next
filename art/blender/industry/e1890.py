"""Brick and Steam (1850-1917): shop_1890_a, the three-storey shop with flats over that lines a Victorian main street.

1 x 2 tiles (8 x 16 m), front (-Y) to the street. The side walls at x = +/-4 are party walls on the tile edges (blank
brick gables), so shops and terraces chain into a street; the footprint margin is broken there on purpose (as the
village terraces do). Behind: a two-storey back wing, a yard of setts with a privy and wash-house, a wall and gate to
the back alley.
"""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf

import more


BRICKS = [("m_brick_red", (1.0, 1.0, 1.0)), ("m_brick_buff", (1.0, 0.98, 0.95)), ("m_brick_red", (0.88, 0.84, 0.82))]
PAINT = [srgb("#2F4A3C"), srgb("#5A2A2A"), srgb("#2A3A52"), srgb("#3A3530"), srgb("#4A3A2A"), srgb("#1E3A34")]
AWNINGS = [(srgb("#8A3D33"), srgb("#C9C0AB")), (srgb("#3F5A49"), srgb("#C9C0AB")), (srgb("#3F506B"), srgb("#C9C0AB")), (srgb("#A8843A"), srgb("#C9C0AB"))]


def build_shop(seed=1890, variant=0):
    rng = random.Random(seed + variant * 17)
    g = vg.Geo(seed)
    g.era = "1890"      # paint schemes per instance (docs/art/town-colour.md)
    brick, btint = BRICKS[variant % len(BRICKS)]
    paint = jit(PAINT[(seed + variant) % len(PAINT)], rng, 0.04)
    x0, x1, y0, y1 = -4.0, 4.0, -6.2, 2.4
    zg, z1, z2, zp = 3.95, 7.05, 9.95, 9.95       # ground floor top, first floor top, eaves
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 34.0, "x", (0.0, 0.0), oh=0.08, verge=(0.0, 0.0), verge_kind=(None, None), sag=0.05, seed=seed)
    roofp.story = dict(new=0.06, slip=0.02, missing=1, patch=True)
    # the back wing: two storeys, its own pitched roof running back into the main roof
    wx0, wx1, wy0, wy1, wzp = -4.0, 0.25, 2.4, 6.7, 5.7
    wing = rf.leanto_piece(wx0, wx1, wy0 - 0.3, wy1, wzp - 0.5, 30.0, fall="+x", oh=0.22, side=(0.0, 0.18), verge_kind=(None, "plain"), seed=seed + 1)
    wing.story = dict(new=0.08, slip=0.03, missing=1, patch=True)
    sh = pt.Shell(x0, y0, x1, y1, -0.2, roofp.z_ridge)
    shop = sh.opening(0, 4.0, 7.2, 0.0, zg, reveal=0.25)
    wins1 = [sh.opening(0, s, 1.1, z1 - 2.95, 2.1, reveal=0.24) for s in (1.45, 4.0, 6.55)]
    wins2 = [sh.opening(0, s, 1.0, z2 - 2.55, 1.65, reveal=0.24) for s in (1.45, 4.0, 6.55)]
    back = [sh.opening(2, s, 0.95, zz, 1.6, reveal=0.22) for s in (1.0, 2.6) for zz in (z1 - 2.6, z2 - 2.4)]
    bdoor = sh.opening(2, 1.9, 0.95, 0.0, 2.15, reveal=0.22)
    soot = lambda v: (0.78 + 0.22 * min(max(v[2] / 1.4, 0.0), 1.0)) * (1.0 - 0.12 * min(max((v[2] - 8.0) / 3.0, 0.0), 1.0))

    def mat(k, s, z):
        if k in (1, 3):
            return (brick, tuple(c * 0.94 for c in btint))
        return (brick, btint)
    sh.build(g, mat, clip=roofp.wall_clip(), zsplit=[zg, z1, zp], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    # stone dressings: a string course over the shop, a sill band, the cornice and blocking course at the eaves
    st = jit(srgb("#B9B2A2"), rng, 0.03)
    pt.band(g, sh, zg + 0.18, 0.16, 0.06, "m_ashlar_trim", st, walls=(0,))
    pt.band(g, sh, z1 - 3.05, 0.1, 0.05, "m_ashlar_trim", st, walls=(0,))
    pt.band(g, sh, zp - 0.32, 0.18, 0.1, "m_ashlar_trim", st, walls=(0,))
    g.box((x0, y0 - 0.22, zp - 0.14), (x1, y0 + 0.25, zp + 0.06), "m_ashlar_trim", st, bevel=True)
    g.box((x0, y0 - 0.06, zp + 0.06), (x1, y0 + 0.25, zp + 0.62), brick, btint, uvoff=(rng.uniform(0, 2), 0))
    g.box((x0, y0 - 0.1, zp + 0.62), (x1, y0 + 0.3, zp + 0.72), "m_ashlar_trim", st, bevel=True)
    # brick piers either side of the shop front, with stone caps
    for sx in (-1, 1):
        g.box((sx * 4.0 - 0.38 * (sx > 0), y0 - 0.08, -0.2), (sx * 4.0 + 0.38 * (sx < 0), y0 + 0.05, zg + 0.18), brick, btint, uvoff=(rng.uniform(0, 2), 0))
    g.push(shop)
    tk.shopfront(g, 7.2, zg, rng, era="1890", col=paint, door="left" if variant % 2 == 0 else "right", fascia=0.92)     # a deep board: it reads from the game camera
    g.pop()
    g.anchor("door", (x0 + 0.95 if variant % 2 == 0 else x1 - 0.95, y0 - 0.9, 0.0))
    # the awning, let down over the window
    more.awning(g, x0 + 0.45, x1 - 0.45, y0 - 0.12, zg - 0.85, rng, AWNINGS[(seed + variant) % len(AWNINGS)], out=1.55, drop=0.45, plain=variant % 2 == 1)
    # a projecting enamel sign on a wrought bracket at the first floor, double-sided, seen side-on from the street
    import town_signs
    px = x1 - 0.5 if variant % 2 == 0 else x0 + 0.5
    g.push(vg.translate(px, y0, zg + 0.75) @ vg.rot_z(90))      # local -x is out from the wall
    k = rng.randrange(1000)
    sw = town_signs.board(g, "signs_1890", "enamel", k, -0.55, 0.0, 0.0, 0.55)
    if sw:
        g.push(vg.rot_z(180))
        town_signs.board(g, "signs_1890", "enamel", k, 0.55, 0.0, 0.0, 0.55)
        g.pop()
        with g.paint("iron", base=mats.IRON, slots=("m_iron",)):
            g.beam((0.0, 0.0, 0.62), (-0.55 - sw * 0.5 - 0.15, 0.0, 0.62), 0.025, 0.025, "m_iron", mats.IRON, up=Z)
            g.beam((0.0, 0.0, 0.05), (-0.45, 0.0, 0.6), 0.02, 0.02, "m_iron", mats.IRON, up=Z)
    g.pop()
    for f in wins1:
        g.push(f)
        pt.window(g, 1.1, 2.1, rng, kind="sash", panes=(1, 2), col=jit(mats.WHITE, rng, 0.04), head="keystone", interior=rng.choice(["curtains", "lace", "both"]))
        # a pediment hood on consoles
        g.box((-0.72, -0.24, 2.32), (0.72, 0.08, 2.42), "m_ashlar_trim", st, bevel=True)
        g.extrude([(-0.74, -0.24, 2.42), (0.74, -0.24, 2.42), (0.0, -0.24, 2.7)], (0, 0.32, 0), "m_ashlar_trim", st, bevel=True)
        g.pop()
    for f in wins2:
        g.push(f)
        pt.window(g, 1.0, 1.65, rng, kind="sash", panes=(1, 2), col=jit(mats.WHITE, rng, 0.04), head="stone", interior=rng.choice(["curtains", "lace", "blind", None]))
        g.pop()
    for f in back:
        g.push(f)
        pt.window(g, 0.95, 1.6, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="arch", worn=0.5)
        g.pop()
    g.push(bdoor)
    pt.door(g, 0.95, 2.1, rng, col=jit(srgb("#4A3A2A"), rng, 0.05), frame_col=jit(srgb("#4A3A2A"), rng, 0.05), planks=True, steps=1, worn=0.4)
    g.pop()
    # the back wing
    wsh = pt.Shell(wx0, wy0, wx1, wy1, -0.2, wing.z_ridge)
    wd = wsh.opening(1, 1.4, 0.9, 0.0, 2.05, reveal=0.2)
    ww = [wsh.opening(1, 3.1, 0.9, 0.9, 1.25, reveal=0.2), wsh.opening(1, 2.6, 0.9, 3.4, 1.4, reveal=0.2)]
    wsh.build(g, (brick, tuple(c * 0.92 for c in btint)), clip=wing.wall_clip(), walls=(1, 2, 3), zsplit=[wzp], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    g.push(wd)
    pt.door(g, 0.9, 2.05, rng, col=jit(srgb("#3A4A3A"), rng, 0.05), frame_col=jit(srgb("#3A4A3A"), rng, 0.05), planks=True, steps=1, worn=0.5)
    g.pop()
    for f in ww:
        g.push(f)
        pt.window(g, 0.9, 1.3, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="arch", worn=0.6, interior="none")
        g.pop()
    info = rf.build(g, [roofp, wing], (rf.style("slate", (1.0, 1.0, 1.0), var=0.18, mat="m_roof_slate_b") if variant != 1 else rf.style("clay", (1.0, 1.0, 1.0), var=0.18, mat="m_roof_clay_c")), seed=seed)
    tk.downpipes(g, info, pred=lambda out: out[1] > 0.5 or out[0] > 0.5)
    # stacks on the party walls at the ridge, pots for every flue
    ry = (y0 + y1) / 2
    for sx, name in ((-1, "chimney_a"), (1, "chimney_b")):
        x = sx * (4.0 - 0.3)
        tk.stack(g, x, ry, roofp.height(x, ry) - 0.6, roofp.z_ridge + 0.95, rng, [roofp], w=0.6, d=1.15, slot=brick, pots=3 if sx < 0 else 2, name=name)
    pt.chimney(g, -2.0, 6.1, wing.height(-2.0, 6.1) - 0.5, wing.z_ridge + 0.7, 0.5, 0.45, brick, (0.86, 0.8, 0.78), 1, [wing], rng, "chimney_c")
    # the yard: setts, the privy and wash-house in the corner, the wall and gate to the back alley, a dustbin, a tub
    yx0, yx1, yy0, yy1 = wx1, 3.95, y1, 7.45
    tk.lane(g, yx0, yy0, yx1, yy1, rng, slot="m_cobble", col=(0.86, 0.84, 0.8), z=0.05, seed=seed + 3, puddles=1)
    tk.lane(g, -3.95, -7.5, 3.95, y0 + 0.1, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.08, seed=seed + 4, puddles=0)
    pt.low_wall(g, (yx0, 7.3), (3.95, 7.3), rng, h=1.8, th=0.23, slot=brick, col=tuple(c * 0.9 for c in btint), coping=ik.STONE_GREY, gate=(1.0, 1.95), piers=False)
    pt.low_wall(g, (3.85, y1 + 0.1), (3.85, 7.3), rng, h=1.75, th=0.22, slot=brick, col=tuple(c * 0.9 for c in btint), coping=ik.STONE_GREY, piers=False)
    gx = yx0 + 1.0
    g.push(vg.translate(gx, 7.3, 0.0) @ vg.rot_z(-70))
    for i in range(6):
        g.box((i * 0.16 + 0.005, -0.03, 0.05), ((i + 1) * 0.16 - 0.005, 0.0, 1.7), "m_paint", jit(srgb("#3A4038"), rng, 0.08))
    g.pop()
    px0, px1, py0, py1 = 1.9, 3.7, 5.6, 7.15
    lean = rf.leanto_piece(px0, px1, py0, py1, 2.0, 18.0, fall="-y", oh=0.18, side=(0.08, 0.05), gutter=False, seed=seed + 5)
    psh = pt.Shell(px0, py0, px1, py1, -0.1, lean.z_ridge)
    pd = psh.opening(0, 0.55, 0.75, 0.0, 1.85, reveal=0.12)
    pd2 = psh.opening(0, 1.4, 0.6, 0.9, 0.6, reveal=0.12)
    psh.build(g, (brick, tuple(c * 0.86 for c in btint)), clip=lean.wall_clip(), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    g.push(pd)
    pt.door(g, 0.75, 1.85, rng, col=jit(srgb("#4A5A4A"), rng, 0.06), frame_col=jit(srgb("#4A5A4A"), rng, 0.06), planks=True, with_steps=False, knob=False, worn=0.5)
    g.pop()
    g.push(pd2)
    g.quad((-0.3, 0.12, 0.0), (0.3, 0.12, 0.0), (0.3, 0.12, 0.6), (-0.3, 0.12, 0.6), "nosnow_interior", (0.02, 0.02, 0.02))
    g.pop()
    rf.build(g, [lean], rf.style("clay", (1.0, 1.0, 1.0), var=0.2, mat="m_roof_clay_pantile"), seed=seed + 5)
    more.barrel(g, 1.0, 3.2, rng, h=0.85, r=0.3)
    pt.bucket(g, 0.75, 4.8, rng, r=0.24, h=0.6)
    # a washing line across the yard with the week's wash
    a, b = np.array([0.5, 6.4, 2.1]), np.array([3.7, 3.1, 2.1])
    sag = [a + (b - a) * f - Z * 0.12 * 4 * f * (1 - f) for f in np.linspace(0, 1, 7)]
    ik.rope(g, sag, r=0.006, col=srgb("#C8C2B0"))
    for f in (0.2, 0.42, 0.62, 0.8):
        p = a + (b - a) * f - Z * 0.12 * 4 * f * (1 - f)
        t = (b - a) / np.linalg.norm(b - a)
        w = rng.uniform(0.35, 0.7)
        h = rng.uniform(0.4, 0.8)
        c = jit(rng.choice([srgb("#E8E2D4"), srgb("#C8C8C0"), srgb("#8A9AAA"), srgb("#B8A890")]), rng, 0.05)
        g.add([p - t * w / 2, p + t * w / 2, p + t * w / 2 - Z * h, p - t * w / 2 - Z * h], [(0, 1, 2, 3)], "m_matte", c)
        g.add([p - t * w / 2, p - t * w / 2 - Z * h, p + t * w / 2 - Z * h, p + t * w / 2], [(0, 1, 2, 3)], "m_matte", c)
    # a ghost sign high on the west gable, above the roofs next door: an advertisement painted on the brick a lifetime ago
    import town_signs
    g.push(sh.frame(3, 4.3, 7.4))
    if not town_signs.board(g, "signs_1890", "ghost", rng.randrange(1000), 0.0, -0.008, 0.0, 2.3):
        g.quad((-1.8, -0.006, 0.0), (1.8, -0.006, 0.0), (1.8, -0.006, 1.6), (-1.8, -0.006, 1.6), "m_matte", jit(srgb("#8E7E6A"), rng, 0.06))
    g.pop()
    return {"main": g, "parts": [], "age": 0.7}


def build_gasworks(seed=1881):
    """industry_gasworks_1880_a: the town gasworks on 5 x 5 tiles: a gasholder of 30 m in a two-tier guide frame of
    cast-iron columns and lattice girders, its bell part-risen and stained; a brick retort house with a long louvred
    ridge and a stack, a coke yard with heaps and barrows, a purifier shed, the walled yard."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    hx, hy, hr = -3.9, 3.9, 14.0
    ncol = 16
    zbell = 13.5 + rng.uniform(-1.0, 1.0)
    # the tank wall and the bell: a riveted iron cylinder, rust and grey paint
    g.lathe([(hr + 0.3, -0.2), (hr + 0.3, 2.4), (hr + 0.1, 2.5), (hr + 0.1, -0.2)], 48, "m_brick_red", (0.78, 0.7, 0.66), center=(hx, hy, 0.0), cap_ends=False)
    rings = int(zbell / 1.6)
    for k in range(rings):
        za, zb = 2.0 + k * (zbell - 2.0) / rings, 2.0 + (k + 1) * (zbell - 2.0) / rings
        c = jit(srgb("#5C5E58"), rng, 0.08)
        g.lathe([(hr - 0.35, za), (hr - 0.35, zb)], 48, "m_iron", c, center=(hx, hy, 0.0), cap_ends=False)
        g.lathe([(hr - 0.33, zb - 0.04), (hr - 0.3, zb - 0.04), (hr - 0.3, zb + 0.04), (hr - 0.33, zb + 0.04)], 48, "m_iron", tuple(cc * 0.8 for cc in c), center=(hx, hy, 0.0),
                cap_ends=False)
    g.lathe([(hr - 0.35, zbell), (hr - 0.6, zbell + 0.5), (hr * 0.6, zbell + 1.4), (0.0, zbell + 1.7)], 48, "m_iron", jit(srgb("#55574F"), rng, 0.05), center=(hx, hy, 0.0),
            cap_ends=False)
    # the guide frame: columns in two tiers, lattice girders round each tier, a ladder and a walkway at the top
    ztier = [0.0, 14.0, 27.0]
    for i in range(ncol):
        a = 2 * math.pi * i / ncol
        p = np.array([hx + (hr + 0.9) * math.cos(a), hy + (hr + 0.9) * math.sin(a)])
        g.lathe([(0.0, -0.2), (0.55, -0.2), (0.55, 0.6), (0.35, 0.8), (0.0, 0.8)], 8, "m_ashlar_trim", ik.STONE_GREY, center=(p[0], p[1], 0.0))
        for t in range(2):
            z0, z1 = ztier[t] + 0.8, ztier[t + 1]
            r0, r1 = (0.32, 0.26) if t == 0 else (0.26, 0.2)
            g.lathe([(r0, z0), (r1, z1)], 10, "m_iron", jit(srgb("#4A4C46"), rng, 0.05), center=(p[0], p[1], 0.0), cap_ends=False)
            g.lathe([(r1 + 0.12, z1 - 0.35), (r1 + 0.12, z1), (0.0, z1)], 10, "m_iron", jit(srgb("#4A4C46"), rng, 0.05), center=(p[0], p[1], 0.0), cap_ends=False)
        a2 = 2 * math.pi * (i + 1) / ncol
        q = np.array([hx + (hr + 0.9) * math.cos(a2), hy + (hr + 0.9) * math.sin(a2)])
        for t in (1, 2):
            zt = ztier[t]
            for dz in (-0.05, -1.05):
                g.beam((p[0], p[1], zt + dz), (q[0], q[1], zt + dz), 0.12, 0.12, "m_iron", srgb("#45473F"), up=Z)
            for f in np.linspace(0, 1, 7)[:-1]:
                m0 = p + (q - p) * f
                m1 = p + (q - p) * (f + 1 / 6)
                g.beam((m0[0], m0[1], zt - 1.05), (m1[0], m1[1], zt - 0.05), 0.05, 0.05, "m_iron", srgb("#45473F"), up=Z)
        for t in range(2):
            z0, z1 = ztier[t] + 1.0, ztier[t + 1] - 1.2
            g.beam((p[0], p[1], z0), (q[0], q[1], z1), 0.05, 0.05, "m_iron", srgb("#45473F"), up=Z)
            g.beam((q[0], q[1], z0), (p[0], p[1], z1), 0.05, 0.05, "m_iron", srgb("#45473F"), up=Z)
    pt.ladder(g, (hx + hr + 1.75, hy, 0.0), (hx + hr + 1.35, hy, 26.0), rng, w=0.42)
    g.anchor("gasholder", (hx, hy, zbell + 1.7))
    # the retort house: a long brick hall with a louvred ridge, a stack at the end
    rx0, rx1, ry0, ry1, rz = 2.0, 15.4, -18.0, -8.0, 9.0
    rr = rf.ridge_piece(rx0, rx1, ry0, ry1, rz, 30.0, "x", (0.0, 0.0), oh=0.3, verge=(0.22, 0.22), verge_kind=("plain", "plain"), sag=0.06, seed=seed + 1)
    rr.story = dict(new=0.05, slip=0.03, missing=2, patch=True)
    rsh = pt.Shell(rx0, ry0, rx1, ry1, -0.2, rr.z_ridge)
    rw = [rsh.opening(0, s, 1.4, 1.5, 5.4, arch="round", arch_n=10, reveal=0.35) for s in (1.6, 4.4, 7.2, 10.0, 12.4)]
    rd = rsh.opening(3, 5.0, 3.0, 0.0, 3.8, arch="seg", rise=0.4, arch_n=10, reveal=0.4)
    rsh.build(g, ("m_brick_red", (0.82, 0.75, 0.7)), clip=rr.wall_clip(), zsplit=[0.8, rz], uvoff=(rng.uniform(0, 2), 0),
              shade=lambda v: (0.75 + 0.25 * min(max(v[2] / 1.6, 0), 1)) * (1.0 - 0.2 * min(max((v[2] - 6) / 4, 0), 1)), cell=2.5)
    for f in rw:
        g.push(f)
        ik.arched_window(g, 1.4, 5.4, 0.7, rng, nx=3, nz=9, broken=0.08, brick_slot="m_brick_buff")
        g.pop()
    g.push(rd)
    import more
    more._big_door(g, 3.0, 3.8, rng, (0.5, 0.46, 0.42), open_deg=(0, 85))
    g.add([(-1.6, 6.0, -0.05), (1.6, 6.0, -0.05), (1.6, 6.0, 4.2), (-1.6, 6.0, 4.2)], [(0, 1, 2, 3)], "nosnow_interior", (0.02, 0.018, 0.016))
    g.box((-0.6, 4.0, 0.6), (0.6, 4.05, 1.2), "emit_hearth", (1, 1, 1))
    g.pop()
    rf.build(g, [rr], rf.style("slate", (1.0, 1.0, 1.0), var=0.2, mat="m_roof_slate_b"), seed=seed + 1)
    zr = rr.z_ridge
    g.box((rx0 + 1.0, (ry0 + ry1) / 2 - 0.8, zr - 0.2), (rx1 - 1.0, (ry0 + ry1) / 2 + 0.8, zr + 1.0), "m_timber", jit(ik.TAR, rng, 0.05))
    for k in range(int((rx1 - rx0 - 2) / 0.4)):
        x = rx0 + 1.2 + k * 0.4
        for sy in (-1, 1):
            g.beam((x, (ry0 + ry1) / 2 + sy * 0.82, zr), (x, (ry0 + ry1) / 2 + sy * 0.82, zr + 0.9), 0.04, 0.2, "m_timber", jit(ik.TAR, rng, 0.05), up=(0, sy * 0.5, 0.85))
    rb = rf.ridge_piece(rx0 + 0.8, rx1 - 0.8, (ry0 + ry1) / 2 - 1.0, (ry0 + ry1) / 2 + 1.0, zr + 1.0, 25.0, "x", (0.0, 0.0), oh=0.2, verge=(0.12, 0.12),
                        verge_kind=("plain", "plain"), gutter=False, seed=seed + 2)
    rf.build(g, [rb], rf.style("clay", (1.0, 1.0, 1.0), var=0.2, mat="m_roof_clay_c"), seed=seed + 2)
    ik.square_stack(g, 17.6, -15.6, 0.0, 26.0, 2.2, 1.4, rng, name="chimney_a")
    for zz in range(4):
        g.anchor(f"soot_retort_{zz}", (rx0 + 3 + zz * 4, ry0 - 0.5, rz))
    # the coke yard: heaps of coke, barrows, a purifier shed in corrugated iron
    pad = ik.Pad(-19.45, 19.45, -19.45, 19.45, z=0.12, step=0.6, seed=seed + 3, relief=0.03, water=(0.35, 0.35, 0.37))
    for (cx, cy, rx, ry) in ((-14.0, -14.0, 1.2, 0.6), (8.0, -4.0, 0.8, 1.0), (-15.0, 13.0, 1.0, 0.5)):
        pad.dip(cx, cy, rx, ry, 0.08)
    pad.hole(rx0 + 0.1, ry0 + 0.1, rx1 - 0.1, ry1 - 0.1)
    pad.tints.append(lambda X, Y: np.stack([np.full(X.shape, 0.7), np.full(X.shape, 0.69), np.full(X.shape, 0.67)], 1))
    pad.build(g, "m_paving_cinder", (0.85, 0.83, 0.8), var=0.2, wet=0.5)
    for (cx, cy, rx, ry, h) in ((-12.0, -13.5, 4.0, 2.6, 1.8), (-4.0, -15.0, 3.0, 2.2, 1.3)):
        ik.heap(g, cx, cy, rx, ry, h, "m_coal_spoil", (0.55, 0.54, 0.52), seed=abs(int(cx * 10)) + 7, base=pad.height(cx, cy) - 0.1, rings=8, segs=28, rough=0.15, sink=0.06)
    px0, px1, py0, py1 = 12.0, 18.6, -2.0, 10.0
    th = math.radians(20)
    for (a_, b_) in (((px0, py0), (px1, py0)), ((px1, py0), (px1, py1)), ((px1, py1), (px0, py1)), ((px0, py1), (px0, py0))):
        a_, b_ = np.array(a_), np.array(b_)
        L = np.linalg.norm(b_ - a_)
        t = (b_ - a_) / L
        for k in range(int(L / 0.76)):
            pa = a_ + t * L * k / int(L / 0.76)
            pb = a_ + t * L * (k + 1) / int(L / 0.76)
            ik.corrugated(g, (pa[0], pa[1], -0.1), (pb[0], pb[1], -0.1), (pb[0], pb[1], 4.0), jit((0.85, 0.83, 0.8), rng, 0.12, 0.04))
    xm = (px0 + px1) / 2
    zr2 = 4.0 + (px1 - px0) / 2 * math.tan(th)
    for k in range(int((py1 - py0) / 0.76) + 1):
        ya, yb = py0 - 0.2 + k * 0.76, py0 - 0.2 + (k + 1) * 0.76 + 0.02
        ik.corrugated(g, (px0 - 0.25, yb, 4.0 - 0.09), (px0 - 0.25, ya, 4.0 - 0.09), (xm, ya, zr2), jit((0.8, 0.78, 0.76), rng, 0.14, 0.05))
        ik.corrugated(g, (px1 + 0.25, ya, 4.0 - 0.09), (px1 + 0.25, yb, 4.0 - 0.09), (xm, yb, zr2), jit((0.8, 0.78, 0.76), rng, 0.14, 0.05))
    for (yg, sgn) in ((py0, -1), (py1, 1)):
        pts = [(px0, yg + sgn * 0.004, 4.0), (px1, yg + sgn * 0.004, 4.0), (xm, yg + sgn * 0.004, zr2)]
        g.add(pts if sgn < 0 else pts[::-1], [(0, 1, 2)], "m_corrugated", (0.8, 0.78, 0.76), uv=[(p[0], p[2]) for p in pts])
    # the yard wall and gate
    pt.low_wall(g, (-19.25, -19.22), (-6.0, -19.22), rng, h=2.2, th=0.35, slot="m_brick_red", col=(0.8, 0.74, 0.7), coping=ik.STONE_GREY, piers=False)
    pt.low_wall(g, (-1.0, -19.22), (19.25, -19.22), rng, h=2.2, th=0.35, slot="m_brick_red", col=(0.8, 0.74, 0.7), coping=ik.STONE_GREY, piers=False)
    for gx in (-6.0, -1.0):
        g.box((gx - 0.4, -19.45, -0.2), (gx + 0.4, -18.85, 2.9), "m_brick_red", (0.78, 0.72, 0.68), bevel=True)
        g.box((gx - 0.45, -19.5 + 0.02, 2.9), (gx + 0.45, -18.8, 3.05), "m_ashlar_trim", ik.STONE_GREY, bevel=True)
    pt.iron_gate(g, (-5.5, -19.15), (-1.5, -19.15), h=2.0)
    g.anchor("door", (-3.5, -20.0, 0.0))
    return {"main": g, "parts": [], "age": 0.8}


def _turret_face(g, c, phi, apo, side, z0, z1):
    """The frame of one face of an octagonal turret: origin at the face's middle on the ground, x along it, y inward."""
    n = np.array([math.cos(math.radians(phi)), math.sin(math.radians(phi))])
    o = c + n * apo
    return vg.frame((o[0], o[1], 0.0), (-n[1], n[0], 0.0), (-n[0], -n[1], 0.0))


def build_corner(seed=1893):
    """shop_1890_corner_a: the corner public house of 1890 on 2 x 2 tiles, four storeys: red brick with stone dressings,
    a ground floor in dark green glazed faience with tall windows (frosted lower lights, plain glass above), an octagonal
    corner turret over the corner door rising past the eaves to an ogee cap in lead with a finial, a blank sign hanging
    from an iron bracket, a lantern over the door, the cellar flap in the footway with barrels by it, sash windows under
    pediments and segmental heads, a slate roof gabled to the side street, stacks on the party wall, a back wing and a
    yard of setts with empties. The corner is at -X/-Y: the front faces -Y, the side street -X; the +X wall stands on the
    tile edge as a party wall (strict=False). Signs carry no lettering."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"      # paint schemes per instance (docs/art/town-colour.md): faience is the tile group, the fascia the fascia group
    import town_signs
    brick, btint = "m_brick_red", (0.96, 0.92, 0.9)
    st = jit(srgb("#B9B2A2"), rng, 0.03)
    green = jit(srgb("#22382E"), rng, 0.03)
    tile = g.paint("tile", base=green, slots=("m_glazed_faience",))
    x0, x1, y0, y1 = -6.6, 8.0, -6.2, 2.4
    zg, z1, z2, z3 = 4.3, 7.6, 10.6, 13.3            # pub storey top, first, second floor tops, eaves
    roofp = rf.ridge_piece(x0, x1, y0, y1, z3, 32.0, "x", (0.0, 0.0), oh=0.1, verge=(0.15, 0.0), verge_kind=("plain", None), sag=0.0, seed=seed)
    sh = pt.Shell(x0, y0, x1, y1, -0.2, roofp.z_ridge)
    L0, L3 = x1 - x0, y1 - y0
    TUR = 1.75                                      # how far along each street wall the turret takes
    front = [s for s in (3.2, 5.7, 8.2, 10.7, 13.2)]
    side = [1.6, 3.9]
    pub0 = [sh.opening(0, s, 1.9, 0.75, 3.1, reveal=0.2) for s in front[:-1]]
    door0 = sh.opening(0, front[-1], 1.3, 0.0, 2.75, reveal=0.25)
    pub3 = [sh.opening(3, s, 1.9, 0.75, 3.1, reveal=0.2) for s in side]
    up = [(k, s, zz, hh, sh.opening(k, s, 1.15, zz, hh, reveal=0.24)) for k, ss in ((0, front), (3, side + [6.1])) for s in ss
          for (zz, hh) in ((z1 - 2.85, 2.2), (z2 - 2.6, 1.95), (z3 - 2.35, 1.6))]
    back = [sh.opening(2, s, 1.0, zz, 1.6, reveal=0.22) for s in (6.0, 9.0, 12.0) for zz in (z1 - 2.6, z2 - 2.4)]
    bdoor = sh.opening(2, 3.0, 1.1, 0.0, 2.2, reveal=0.22)
    soot = lambda v: (0.8 + 0.2 * min(max(v[2] / 1.4, 0.0), 1.0)) * (1.0 - 0.14 * min(max((v[2] - 10.0) / 4.0, 0.0), 1.0))

    def mat(k, s, z):
        if z < zg + 0.05 and k in (0, 3):
            return ("m_glazed_faience", green)
        return (brick, btint if k in (0, 3) else tuple(c * 0.93 for c in btint))
    with tile:
        sh.build(g, mat, clip=roofp.wall_clip(), zsplit=[zg + 0.05, z1, z2, z3], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    # the pub front: faience pilasters between the windows, a deep fascia with a blank gilt-edged board, a cornice
    for k, ss, L in ((0, [TUR] + [(a + b) / 2 for a, b in zip(front, front[1:])] + [L0 - 0.3], L0), (3, [0.35] + [(side[0] + side[1]) / 2, L3 - TUR], L3)):
        for s in ss:
            g.push(sh.frame(k, s, 0.0))
            with g.paint("tile", base=green, slots=("m_glazed_faience",)):
                g.box((-0.28, -0.12, 0.0), (0.28, 0.02, zg - 0.7), "m_glazed_faience", jit(green, rng, 0.03), bevel=True)
                g.box((-0.34, -0.2, zg - 0.95), (0.34, 0.02, zg - 0.7), "m_glazed_faience", jit(green, rng, 0.03), bevel=True)
            g.pop()
        g.push(sh.frame(k, L / 2, 0.0))
        fcol = jit(srgb("#1C2A24"), rng, 0.03)
        with g.paint("fascia", base=fcol, slots=("m_paint",)):
            g.box((-L / 2, -0.24, zg - 0.7), (L / 2, 0.02, zg), "m_paint", fcol, bevel=True)
            g.box((-L / 2 + 0.5, -0.255, zg - 0.6), (L / 2 - 0.5, -0.24, zg - 0.1), "m_paint", tuple(c * 0.7 for c in fcol))
        # the house's name, sign-written on the board (the sign atlas's "THE RAILWAY TAVERN"), and the brewer's on the side
        town_signs.board(g, "signs_1890", "fascia", 6 if k == 0 else 3, 0.0, -0.262, zg - 0.58, 0.46, w=min(0.46 * 8.0, L - 1.4))
        for zz in (zg - 0.62, zg - 0.12):
            g.box((-L / 2 + 0.48, -0.262, zz), (L / 2 - 0.48, -0.25, zz + 0.03), "m_brass", mats.BRASS)
        g.box((-L / 2, -0.36, zg), (L / 2, 0.04, zg + 0.16), "m_ashlar_trim", st, bevel=True)
        g.pop()
    for f in pub0 + pub3:
        g.push(f)
        _pub_window(g, 1.9, 3.1, rng, green)
        g.pop()
    g.push(door0)
    pt.door(g, 1.3, 2.4, rng, col=jit(srgb("#1C2A24"), rng, 0.04), frame_col=green, panels=4, fanlight=0.3, steps=1)
    g.pop()
    # the upper floors: sashes under pediments on the first floor, segmental heads above, a sill band, the cornice
    for (k, s, zz, hh, f) in up:
        g.push(f)
        fl = 0 if zz < z1 else (1 if zz < z2 else 2)
        pt.window(g, 1.15, hh, rng, kind="sash", panes=(1, 2) if fl < 2 else (2, 2), col=jit(mats.WHITE, rng, 0.04), head="keystone" if fl == 1 else "stone",
                  interior=rng.choice(["curtains", "lace", "both", "blind", None]))
        if fl == 0:
            g.box((-0.74, -0.24, hh + 0.2), (0.74, 0.08, hh + 0.3), "m_ashlar_trim", st, bevel=True)
            g.extrude([(-0.76, -0.24, hh + 0.3), (0.76, -0.24, hh + 0.3), (0.0, -0.24, hh + 0.58)], (0, 0.32, 0), "m_ashlar_trim", st, bevel=True)
        g.pop()
    for f in back:
        g.push(f)
        pt.window(g, 1.0, 1.6, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="arch", worn=0.5)
        g.pop()
    g.push(bdoor)
    pt.door(g, 1.1, 2.2, rng, col=jit(srgb("#3A3A30"), rng, 0.05), frame_col=jit(srgb("#3A3A30"), rng, 0.05), planks=True, steps=1, worn=0.4)
    g.pop()
    # a ghost sign high on the party wall (+X), above the roofs of the terraces next door: painted on the brick a lifetime ago
    g.push(vg.translate(x1 + 0.012, (y0 + y1) / 2, 0.0) @ vg.rot_z(90))      # faces +X
    town_signs.board(g, "signs_1890", "ghost", rng.randrange(1000), 0.0, 0.0, z1 + 1.9, 3.6)
    g.pop()
    pt.band(g, sh, z1 - 3.0, 0.12, 0.05, "m_ashlar_trim", st, walls=(0, 3))
    pt.band(g, sh, z2 - 2.75, 0.1, 0.05, "m_ashlar_trim", st, walls=(0, 3))
    pt.band(g, sh, z3 - 0.36, 0.22, 0.12, "m_ashlar_trim", st, walls=(0, 3))
    # the roof: slate courses, gabled to the side street, stacks on the party wall and the back wall
    tk.course_roof(g, x0, x1 - 0.15, y0, y1, z3, 32.0, rng, slot="m_roof_slate_b", col=(1.0, 1.0, 1.0), oh=0.18, verge=0.15)
    ry = (y0 + y1) / 2
    tk.stack(g, x1 - 0.35, ry, roofp.height(x1 - 0.35, ry) - 0.6, roofp.z_ridge + 1.0, rng, [roofp], w=0.6, d=1.3, slot=brick, pots=4, name="chimney_a")
    tk.stack(g, 1.5, y1 - 0.35, roofp.height(1.5, y1 - 0.4) - 0.5, roofp.z_ridge + 0.6, rng, [roofp], w=1.1, d=0.55, slot=brick, pots=3, name="chimney_b")
    # the corner turret: eight faces of brick on a faience ground storey, windows on the outer five, a lead ogee cap
    c = np.array([x0 + 1.1, y0 + 1.1])
    rv = 1.95
    apo = rv * math.cos(math.radians(22.5))
    side_len = 2 * rv * math.sin(math.radians(22.5))
    zt = z3 + 2.4
    for phi in (90.0, 135.0, 180.0, 225.0, 270.0, 315.0, 0.0, 45.0):
        outer = phi in (135.0, 180.0, 225.0, 270.0, 315.0)
        if not outer and phi in (90.0, 0.0, 45.0):
            continue                                 # inside the block
        g.push(_turret_face(g, c, phi, apo, side_len, 0.0, zt))
        tsh = pt.Shell(-side_len / 2, 0.0, side_len / 2, 0.3, -0.2, zt)
        ops = []
        main = phi in (180.0, 225.0, 270.0)
        if phi == 225.0:
            ops.append(("door", tsh.opening(0, side_len / 2, 1.15, 0.0, 2.8, reveal=0.25)))
        elif main:
            ops.append(("pub", tsh.opening(0, side_len / 2, 1.0, 0.75, 3.1, reveal=0.2)))
        if main:
            for (zz, hh) in ((z1 - 2.85, 2.2), (z2 - 2.6, 1.95), (z3 - 2.35, 1.6), (z3 + 0.45, 1.3)):
                ops.append((("win", hh), tsh.opening(0, side_len / 2, 0.8, zz, hh, reveal=0.2)))
        with g.paint("tile", base=green, slots=("m_glazed_faience",)):
            tsh.build(g, lambda k, s, z: ("m_glazed_faience", green) if z < zg + 0.05 else (brick, btint), walls=(0,), zsplit=[zg + 0.05, z3],
                      uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
        for kind, f in ops:
            g.push(f)
            if kind == "door":
                pt.door(g, 1.15, 2.45, rng, col=jit(srgb("#1C2A24"), rng, 0.04), frame_col=green, panels=4, fanlight=0.32, steps=1, anchor="door")
            elif kind == "pub":
                _pub_window(g, 1.0, 3.1, rng, green)
            else:
                pt.window(g, 0.8, kind[1], rng, kind="sash", panes=(1, 2), col=jit(mats.WHITE, rng, 0.04), head="stone", interior=rng.choice(["curtains", "lace", None]))
            g.pop()
        g.pop()
    ring = [(c[0] + rv * math.cos(math.radians(22.5 + 45 * k)), c[1] + rv * math.sin(math.radians(22.5 + 45 * k))) for k in range(8)]
    big = [(c[0] + (rv + 0.18) * math.cos(math.radians(22.5 + 45 * k)), c[1] + (rv + 0.18) * math.sin(math.radians(22.5 + 45 * k))) for k in range(8)]
    for zz, hh, pts in ((zg, 0.16, big), (z3 - 0.36, 0.22, big), (zt - 0.25, 0.3, big)):
        g.prism(pts, zz, zz + hh, "m_ashlar_trim", st)
    g.prism(ring, zt - 0.3, zt + 0.05, "m_ashlar_trim", st, cap_bottom=False)
    g.push(vg.translate(c[0], c[1], zt + 0.05) @ vg.rot_z(22.5))
    g.lathe([(rv + 0.1, 0.0), (rv + 0.1, 0.12), (rv * 0.86, 0.5), (rv * 0.55, 1.25), (rv * 0.32, 1.85), (rv * 0.14, 2.5), (rv * 0.07, 2.75), (0.0, 2.85)], 8, "m_zinc",
            jit(srgb("#5A6062"), rng, 0.04), cap_ends=False)
    g.pop()
    g.lathe([(0.0, 0.0), (0.06, 0.0), (0.04, 0.5), (0.1, 0.6), (0.0, 0.75), (0.02, 1.3), (0.0, 1.35)], 8, "m_iron", ik.IRON, center=(c[0], c[1], zt + 2.85))
    # the sign on its bracket from the turret (no words: a painted panel in a gilt frame), the lantern over the door
    sp = c + np.array([-1.0, -1.0]) / math.sqrt(2) * (apo + 0.05)
    dd = np.array([-1.0, -1.0]) / math.sqrt(2)
    tip = sp + dd * 0.9
    g.beam((sp[0], sp[1], z1 - 0.6), (tip[0], tip[1], z1 - 0.6), 0.05, 0.05, "m_iron", ik.IRON, up=Z)
    mid = sp + dd * 0.6
    g.beam((sp[0], sp[1], z1 - 1.2), (mid[0], mid[1], z1 - 0.62), 0.03, 0.03, "m_iron", ik.IRON, up=Z)
    bc = sp + dd * 0.55
    g.push(vg.translate(bc[0], bc[1], z1 - 0.62) @ vg.rot_z(225.0))
    g.box((-0.36, -0.03, -1.1), (0.36, 0.03, -0.08), "m_paint", jit(srgb("#3A2A1E"), rng, 0.04), bevel=True)
    # the painted sign itself, both faces (2d's pub signs: THE RAILWAY TAVERN first)
    if not town_signs.board(g, "display_1890", "pubsign", 0, 0.0, -0.034, -1.04, 0.9, w=0.64):
        g.box((-0.31, -0.035, -1.04), (0.31, 0.035, -0.14), "m_paint", jit(srgb("#7A2E22"), rng, 0.05))
    else:
        g.push(vg.rot_z(180))
        town_signs.board(g, "display_1890", "pubsign", 0, 0.0, -0.034, -1.04, 0.9, w=0.64)
        g.pop()
    g.pop()
    lp = c + np.array([-1.0, -1.0]) / math.sqrt(2) * (apo + 0.55)
    g.beam((lp[0] + 0.35, lp[1] + 0.35, 3.3), (lp[0], lp[1], 3.3), 0.04, 0.04, "m_iron", ik.IRON, up=Z)
    g.box((lp[0] - 0.17, lp[1] - 0.17, 2.85), (lp[0] + 0.17, lp[1] + 0.17, 3.25), "glass_window", (1, 1, 1))
    g.box((lp[0] - 0.2, lp[1] - 0.2, 3.25), (lp[0] + 0.2, lp[1] + 0.2, 3.32), "m_iron", ik.IRON)
    # the footways inside the plot, the cellar flap with barrels by it
    pad = tk.lane(g, -7.45, -7.5, 7.95, y0 + 0.1, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.08, seed=seed + 4, puddles=1)
    tk.lane(g, -7.45, y0 + 0.1, x0 + 0.1, 7.45, rng, slot="m_paving", col=(0.88, 0.86, 0.83), z=0.08, seed=seed + 5, puddles=0)
    fx = x0 + 5.0
    zz = pad.height(fx, -6.85)
    for sx in (-1, 1):
        g.box((fx + sx * 0.02 - (0.62 if sx < 0 else 0.0), -7.25, zz - 0.02), (fx + sx * 0.02 + (0.62 if sx > 0 else 0.0), -6.4, zz + 0.012), "m_timber_bare",
              jit(srgb("#5A4E40"), rng, 0.08))
    for k in range(3):
        g.push(vg.translate(0.0, 0.0, zz))
        more.barrel(g, fx + 1.3 + k * 0.66, -6.8 + (0.05 if k % 2 else -0.05), rng, h=0.82, r=0.29)
        g.pop()
    # the back wing on the side street, the yard with its wall, gate and empties
    wx0, wx1, wy0, wy1, wz = x0, -1.0, y1, 7.2, 7.4
    wing = rf.ridge_piece(wx0, wx1, wy0, wy1, wz, 35.0, "y", (0.0, 0.0), oh=0.2, verge=(0.0, 0.18), verge_kind=(None, "plain"), sag=0.04, seed=seed + 2)
    wsh = pt.Shell(wx0, wy0, wx1, wy1, -0.2, wing.z_ridge)
    wwin = [wsh.opening(3, s, 1.0, zz, 1.5, reveal=0.22) for s in (1.4, 3.4) for zz in (1.0, 4.4)]
    wdoor = wsh.opening(1, 2.4, 1.0, 0.0, 2.15, reveal=0.22)
    wsh.build(g, (brick, tuple(c * 0.9 for c in btint)), clip=wing.wall_clip(), walls=(1, 2, 3), zsplit=[wz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    for f in wwin:
        g.push(f)
        pt.window(g, 1.0, 1.5, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.05), head="arch", worn=0.4)
        g.pop()
    g.push(wdoor)
    pt.door(g, 1.0, 2.15, rng, col=jit(srgb("#3A4A3A"), rng, 0.05), frame_col=jit(srgb("#3A4A3A"), rng, 0.05), planks=True, steps=1, worn=0.5)
    g.pop()
    tk.course_roof_y(g, wx0, wx1, wy0, wy1, wz, 35.0, rng, col=(0.82, 0.82, 0.86), oh=0.2, verge=0.15)
    pt.chimney(g, -3.8, wy1 - 0.4, wing.height(-3.8, wy1 - 0.5) - 0.5, wing.z_ridge + 0.6, 0.55, 0.5, brick, (0.86, 0.8, 0.78), 2, [wing], rng, "chimney_c")
    tk.lane(g, wx1, y1, 7.95, 7.45, rng, slot="m_cobble", col=(0.86, 0.84, 0.8), z=0.05, seed=seed + 3, puddles=1)
    pt.low_wall(g, (wx1, 7.3), (7.85, 7.3), rng, h=1.9, th=0.23, slot=brick, col=tuple(c * 0.9 for c in btint), coping=ik.STONE_GREY, gate=(4.0, 2.2), piers=False)
    for k in range(5):
        more.crate(g, 5.6 + (k % 3) * 0.6, 4.6 + (k // 3) * 0.45, 0.06 + 0.0, rng, w=0.5, d=0.36, h=0.3, rz=rng.uniform(-6, 6))
    for k in range(4):
        more.barrel(g, 1.0 + k * 0.7, 6.6, rng, h=0.8, r=0.28)
    g.anchor("door_b", (3.0, y1 + 0.9, 0.0))
    P = []
    pr = random.Random(seed + 7)
    ik.weeds_along(P, (wx1 + 0.2, 7.1), (7.7, 7.1), pr, lambda x, y: 0.05, every=1.4, off=(0.0, 0.2), side=1, big=0.0, skip=0.5)
    # hanging baskets of flowers on wrought brackets over the fascia, along both fronts: the pub's summer colour
    for (bx_, by_, ox, oy) in ((-2.2, y0, 0.0, -1.0), (2.6, y0, 0.0, -1.0), (6.9, y0, 0.0, -1.0), (x0, -3.2, -1.0, 0.0), (x0, 0.6, -1.0, 0.0)):
        zb = zg + 0.55
        tip = (bx_ + ox * 0.55, by_ + oy * 0.55)
        g.beam((bx_, by_, zb + 0.5), (tip[0], tip[1], zb + 0.5), 0.025, 0.025, "m_iron", ik.IRON, up=Z)
        g.beam((bx_, by_, zb + 0.15), (bx_ + ox * 0.35, by_ + oy * 0.35, zb + 0.48), 0.018, 0.018, "m_iron", ik.IRON, up=Z)
        g.tube([(tip[0], tip[1], zb + 0.5), (tip[0], tip[1], zb + 0.08)], 0.004, "m_iron", ik.IRON, segs=3)
        g.lathe([(0.0, -0.18), (0.18, -0.12), (0.3, 0.02), (0.31, 0.06), (0.0, 0.05)], 10, "m_iron", (0.06, 0.06, 0.05), center=(tip[0], tip[1], zb))
        ik.plant(P, "flowers_patch_b", (tip[0], tip[1], zb + 0.04), pr, 0.38)
        ik.plant(P, "flowers_patch_a", (tip[0] + 0.05, tip[1] - 0.04, zb - 0.06), pr, 0.3)
    return {"main": g, "parts": [], "plants": P, "age": 0.7}


def _pub_window(g, w, h, rng, green):
    """A public house window: a dark green frame, the lower lights frosted (a pale glass with a little pattern, no words),
    clear glass above in small panes, a dark room behind."""
    y0 = 0.08
    g.box((-w / 2, y0 - 0.02, 0.0), (w / 2, y0 + 0.06, 0.07), "m_paint", green, skip=("y1",))
    g.box((-w / 2, y0 - 0.02, h - 0.07), (w / 2, y0 + 0.06, h), "m_paint", green, skip=("y1",))
    for x in (-w / 2 + 0.035, 0.0, w / 2 - 0.035):
        g.box((x - 0.035, y0 - 0.02, 0.07), (x + 0.035, y0 + 0.06, h - 0.07), "m_paint", green, skip=("y1", "z0", "z1"))
    zf = h * 0.55
    g.box((-w / 2 + 0.07, y0 - 0.015, zf - 0.03), (w / 2 - 0.07, y0 + 0.05, zf + 0.03), "m_paint", green, skip=("y1",))
    g.quad((-w / 2, y0 + 0.02, 0.07), (w / 2, y0 + 0.02, 0.07), (w / 2, y0 + 0.02, zf), (-w / 2, y0 + 0.02, zf), "m_matte", jit(srgb("#B8BEB4"), rng, 0.04))
    for k in range(3):                                      # the etched pattern: a band and a border, a shade darker
        zz = 0.25 + k * (zf - 0.5) / 2
        g.quad((-w / 2 + 0.1, y0 + 0.015, zz), (w / 2 - 0.1, y0 + 0.015, zz), (w / 2 - 0.1, y0 + 0.015, zz + 0.05), (-w / 2 + 0.1, y0 + 0.015, zz + 0.05), "m_matte",
               jit(srgb("#9AA298"), rng, 0.04))
    for i in range(1, 4):
        x = -w / 2 + w * i / 4
        g.box((x - 0.012, y0, zf + 0.03), (x + 0.012, y0 + 0.04, h - 0.07), "m_paint", green, skip=("y1", "z0", "z1"))
    g.box((-w / 2 + 0.07, y0, zf + (h - zf) * 0.5 - 0.012), (w / 2 - 0.07, y0 + 0.04, zf + (h - zf) * 0.5 + 0.012), "m_paint", green, skip=("y1", "x0", "x1"))
    g.quad((-w / 2, y0 + 0.02, zf), (w / 2, y0 + 0.02, zf), (w / 2, y0 + 0.02, h), (-w / 2, y0 + 0.02, h), "glass_window")
    t = rng.uniform(0.03, 0.06)
    g.quad((-w / 2, y0 + 1.0, 0.0), (w / 2, y0 + 1.0, 0.0), (w / 2, y0 + 1.0, h), (-w / 2, y0 + 1.0, h), "nosnow_interior", (t, t * 0.96, t * 0.9))
