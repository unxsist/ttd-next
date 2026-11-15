"""Brick and Steam (1850-1917): the civic landmarks that every later era keeps (docs/art/eras.md 6.1 "what survives").

civic_1880_townhall_a   the town hall with its clock tower, High Victorian Gothic in red brick and pale stone
"""
import math
import random

import numpy as np

import cv
from cv import Z, jit, srgb, mats, vg, pt, rf, tk, ik, DRESS

import church


def _lancet_opening(sh, k, s, w, z0, h, rise, reveal=0.3):
    return sh.opening(k, s, w, z0, h, arch="point", rise=rise, reveal=reveal)


def build_townhall(seed=1879):
    """civic_1880_townhall_a, 4 x 3 tiles (32 x 24 m), front (-Y) to the market square.

    A main range of two tall storeys between two gabled wings that step forward, a clock tower in the middle of the front
    rising to a steep verdigris pavilion roof, and the assembly hall behind. Ground floor in rusticated sandstone, the
    upper floor (the council chamber) red brick with pale stone bands and pointed traceried windows. Steep slate roofs with
    iron cresting, stone-coped gables with finials, stacks, a flag on the left gable. In front: a paved forecourt, steps
    up to the tower door, lamp standards, railings on a dwarf wall. Reads from above as: blue-grey slate, a green cap, a
    tower, two gables to the square."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick = "m_brick_red"
    btint = (0.98, 0.94, 0.92)
    stone = "m_stone_ashlar"
    st = jit((1.02, 1.0, 0.96), rng, 0.02)
    zg, z1, ze = 4.8, 10.6, 12.2            # ground floor top (sandstone), council chamber top, main eaves
    sh_soot = cv.soot(z_top=20.0)

    def wallmat(k, s, z):
        if z < zg + 0.02:
            return (stone, st)
        return (brick, btint)

    # ------------------------------------------------------------------ the main range (between the wings)
    mx0, mx1, my0, my1 = -8.0, 8.0, -7.4, 5.4
    msh = pt.Shell(mx0, my0, mx1, my1, -0.25, ze)
    front_s = [1.6, 4.3, 11.7, 14.4]
    lower_m = [(msh.opening(0, s, 1.5, 0.9, 2.6, reveal=0.32), 1.5, 2.6) for s in front_s]
    upper_m = [(_lancet_opening(msh, 0, s, 1.7, zg + 1.0, 3.0, 1.2), 1.7, 3.0, 1.2) for s in front_s]
    back_m = [(msh.opening(2, s, 1.2, 1.0, 2.2, reveal=0.26), 1.2, 2.2) for s in (1.7, 14.3)]
    msh.build(g, wallmat, walls=(0, 2), zsplit=[zg + 0.02], uvoff=(rng.uniform(0, 2), 0), shade=sh_soot, cell=2.0, bevel=False)

    # ------------------------------------------------------------------ the wings, gables to the square
    wz = 13.2
    wings = []
    for sgn in (-1, 1):
        x0, x1 = (-14.9, -8.0) if sgn < 0 else (8.0, 14.9)
        y0, y1 = -8.6, 5.4
        piece = rf.ridge_piece(x0, x1, y0, y1, wz, 58.0, "y", (0.0, 0.0), oh=0.0, verge=(-0.2, -0.2), verge_kind=(None, None), sag=0.0, seed=seed + sgn)
        sh = pt.Shell(x0, y0, x1, y1, -0.25, piece.z_ridge)
        W = x1 - x0
        ops = []
        # the gable front: two windows below, a big three-light window above, a small light in the apex
        for s in (W * 0.3, W * 0.7):
            ops.append(("sash", sh.opening(0, s, 1.4, 0.9, 2.6, reveal=0.32), 1.4, 2.6, 0))
        ops.append(("lancet3", _lancet_opening(sh, 0, W / 2, 3.0, zg + 1.0, 3.6, 1.8, reveal=0.34), 3.0, 3.6, 1.8))
        ops.append(("lancet1", _lancet_opening(sh, 0, W / 2, 0.8, wz + 0.9, 1.5, 0.5, reveal=0.26), 0.8, 1.5, 0.5))
        # the outer side wall: three bays of windows on both floors
        side_k = 3 if sgn < 0 else 1
        L = sh.wall_len(side_k)
        for s in (L * 0.2, L * 0.5, L * 0.8):
            ops.append(("sash", sh.opening(side_k, s, 1.3, 0.9, 2.5, reveal=0.3), 1.3, 2.5, 0))
            ops.append(("lancet1", _lancet_opening(sh, side_k, s, 1.1, zg + 1.0, 3.0, 0.8), 1.1, 3.0, 0.8))
        # inner side wall: the bit that returns in front of the main range
        sh.build(g, wallmat, clip=piece.wall_clip(), walls=(0, 1, 2, 3), zsplit=[zg + 0.02, wz], uvoff=(rng.uniform(0, 2), 0), shade=sh_soot, cell=2.0, bevel=False)
        pt.quoins(g, sh, corners=(0, 1), z0=zg + 0.05, z1=wz, col=DRESS, size=(0.55, 0.3, 0.42))
        wings.append((x0, x1, y0, y1, piece, sh, ops))
        tk.course_roof_y(g, x0, x1, y0, y1, wz, 58.0, rng, slot="m_roof_slate_b", col=(1.0, 1.0, 1.02), oh=0.25, verge=-0.05)
        zr = piece.z_ridge
        for yy in (y0, y1):
            cv.gable_coping(g, (x0 - 0.05, yy), (x1 + 0.05, yy), wz, zr, rng)
        cv.cresting(g, ((x0 + x1) / 2, y0 + 0.4), ((x0 + x1) / 2, y1 - 0.3), zr + 0.14, step=0.5)
        # a stack on the outer slope
        xs = x0 + 1.4 if sgn < 0 else x1 - 1.4
        tk.stack(g, xs, 2.5, piece.height(xs, 2.5) - 0.6, zr - 0.6, rng, [piece], w=0.75, d=1.5, slot=brick, pots=4, name=f"chimney_{'a' if sgn < 0 else 'b'}")

    # ------------------------------------------------------------------ the main roof: it runs into the wings' roofs
    tk.course_roof(g, -11.2, 11.2, my0, my1, ze, 47.0, rng, slot="m_roof_slate_b", col=(0.98, 0.99, 1.02), oh=0.3, verge=0.0)
    zr_main = ze + (my1 - my0) / 2 * math.tan(math.radians(47.0))
    cv.cresting(g, (-8.6, (my0 + my1) / 2), (-3.2, (my0 + my1) / 2), zr_main + 0.13)
    cv.cresting(g, (3.2, (my0 + my1) / 2), (8.6, (my0 + my1) / 2), zr_main + 0.13)
    # dormers on the back slope (light into the roof space): plain, slate-hung
    for xd in (-4.5, 4.5):
        yd = my1 - 1.6
        zd = ze + (my1 - yd) * math.tan(math.radians(47.0))
        g.box((xd - 0.9, yd - 0.3, zd - 1.4), (xd + 0.9, yd + 0.05, zd + 0.3), "m_roof_slate_b", (0.9, 0.9, 0.94), skip=("y0",))
        g.extrude([(xd - 1.05, yd + 0.05, zd + 0.3), (xd + 1.05, yd + 0.05, zd + 0.3), (xd, yd + 0.05, zd + 1.05)], (0, -1.7, 0), "m_roof_slate_b", (0.9, 0.9, 0.94))
        g.push(vg.frame((xd, yd + 0.05, zd - 1.2), (-1, 0, 0), (0, -1, 0)))
        pt.window(g, 1.2, 1.2, rng, kind="casement", panes=(2, 2), col=mats.WHITE, head=None, with_sill=False)
        g.pop()

    # ------------------------------------------------------------------ the assembly hall behind
    hx0, hx1, hy0, hy1, hz = -6.0, 6.0, my1, 11.2, 9.6
    hpiece = rf.ridge_piece(hx0, hx1, hy0, hy1, hz, 50.0, "y", (0.0, 0.0), oh=0.0, verge=(0.0, -0.2), verge_kind=(None, None), sag=0.0, seed=seed + 5)
    hsh = pt.Shell(hx0, hy0, hx1, hy1, -0.25, hpiece.z_ridge)
    hall_ops = []
    for k in (1, 3):
        for s in (1.5, 4.0):
            hall_ops.append((hsh.opening(k, s, 1.4, 3.2, 3.4, arch="round", rise=0.7, reveal=0.3), 1.4, 3.4, 0.7))
    hall_door = hsh.opening(2, 6.0, 1.8, 0.0, 2.6, arch="seg", rise=0.35, reveal=0.32)
    hall_rose = hsh.opening(2, 6.0, 2.6, 4.2, 2.8, arch="point", rise=1.4, reveal=0.3)
    hsh.build(g, (brick, tuple(c * 0.95 for c in btint)), clip=hpiece.wall_clip(), walls=(1, 2, 3), zsplit=[hz], uvoff=(rng.uniform(0, 2), 0), shade=sh_soot, cell=2.0, bevel=False)
    tk.course_roof_y(g, hx0, hx1, 2.0, hy1, hz, 50.0, rng, slot="m_roof_slate_b", col=(0.96, 0.97, 1.0), oh=0.3, verge=-0.05)
    cv.gable_coping(g, (hx0 - 0.05, hy1), (hx1 + 0.05, hy1), hz, hpiece.z_ridge, rng)
    # a louvred ventilator on the hall's ridge (the hall is heated by gas): a little lantern with a lead cap
    vy = 8.4
    zv = hpiece.z_ridge
    g.box((-0.6, vy - 0.6, zv - 0.6), (0.6, vy + 0.6, zv + 1.1), "m_paint", jit(srgb("#E6E0D2"), rng, 0.03), bevel=True)
    for k in range(5):
        for sgn in (-1, 1):
            g.box((-0.62, vy + sgn * 0.62 - 0.02, zv + 0.1 + k * 0.18), (0.62, vy + sgn * 0.62 + 0.02, zv + 0.18 + k * 0.18), "m_paint", (0.06, 0.06, 0.06))
    cv.pyramid_cap(g, 0.0, vy, zv + 1.1, 0.8, 1.2, "m_matte", jit(cv.VERDIGRIS, rng, 0.05))

    # ------------------------------------------------------------------ the clock tower
    tx0, tx1, ty0, ty1 = -2.7, 2.7, -9.9, -4.6
    zt = 29.8                                   # top of the belfry walls
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.25, zt)
    TW = tx1 - tx0
    t_door = tsh.opening(0, TW / 2, 2.2, 0.0, 2.7, arch="point", rise=1.5, reveal=0.55)
    t_ops = []
    t_ops.append(("lancet2", _lancet_opening(tsh, 0, TW / 2, 1.9, zg + 1.0, 3.4, 1.3), 1.9, 3.4, 1.3))
    for k in (0, 1, 3):
        t_ops.append(("lancet1", _lancet_opening(tsh, k, (TW if k == 0 else tsh.wall_len(k)) / 2, 0.75, 14.2, 2.6, 0.5, reveal=0.25), 0.75, 2.6, 0.5))
    for k in range(4):
        L = tsh.wall_len(k)
        for s in (L / 2 - 0.75, L / 2 + 0.75):
            t_ops.append(("louvre", _lancet_opening(tsh, k, s, 0.95, 25.9, 2.4, 0.6, reveal=0.3), 0.95, 2.4, 0.6))

    def tmat(k, s, z):
        if z < zg + 0.02:
            return (stone, st)
        return (brick, btint)
    tsh.build(g, tmat, zsplit=[zg + 0.02, 12.6, 21.0, 25.4], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zt), cell=2.0, bevel=False)
    pt.quoins(g, tsh, corners=(0, 1), z0=zg + 0.05, z1=zt - 0.4, col=DRESS, size=(0.55, 0.3, 0.42))
    # stone bands round the tower: the clock stage and the belfry stand on deep string courses
    for zb, hb, pr in ((zg, 0.24, 0.12), (12.6, 0.18, 0.08), (21.0, 0.3, 0.14), (25.4, 0.22, 0.1), (zt - 0.3, 0.42, 0.22)):
        pt.band(g, tsh, zb, hb, pr, "m_ashlar_trim", DRESS)
    # clock faces on all four sides
    for k in range(4):
        L = tsh.wall_len(k)
        g.push(tsh.frame(k, L / 2, 0.0))
        cv.clock_face(g, 0.0, 0.0, 23.2, 1.15, rng, hour=4.2, minute=12.0, dial=srgb("#1F2D55"), marks="gilt")
        g.pop()
    # the parapet with corner pinnacles, then the steep green pavilion roof, cresting and a vane
    for (cx, cy) in ((tx0, ty0), (tx1, ty0), (tx1, ty1), (tx0, ty1)):
        cv.pinnacle(g, cx, cy, zt + 0.1, rng, h=2.0, w=0.5)
    for (a, b) in (((tx0, ty0), (tx1, ty0)), ((tx1, ty0), (tx1, ty1)), ((tx1, ty1), (tx0, ty1)), ((tx0, ty1), (tx0, ty0))):
        a3, b3 = np.array([a[0], a[1], zt + 0.1]), np.array([b[0], b[1], zt + 0.1])
        g.beam(a3 + Z * 0.35, b3 + Z * 0.35, 0.3, 0.7, "m_ashlar_trim", jit(DRESS, rng, 0.02), up=Z, bevel=True, ext=(-0.25, -0.25))
    tcx, tcy = (tx0 + tx1) / 2, (ty0 + ty1) / 2
    zc0 = zt + 0.25
    cv.pyramid_cap(g, tcx, tcy, zc0, TW / 2 - 0.35, 6.4, "m_matte", jit(cv.VERDIGRIS, rng, 0.04), concave=0.45)
    # little lucarnes on the cap's four faces: gabled, louvred
    for k, (dx, dy) in enumerate(((0, -1), (1, 0), (0, 1), (-1, 0))):
        off = (TW / 2 - 0.35) * 0.55
        cx, cy = tcx + dx * off, tcy + dy * off
        g.push(vg.translate(cx, cy, zc0 + 1.6) @ vg.rot_z(math.degrees(math.atan2(dy, dx)) + 90.0))
        g.box((-0.38, -0.35, 0.0), (0.38, 0.35, 0.9), "m_matte", jit(cv.VERDIGRIS, rng, 0.04))
        g.extrude([(-0.48, -0.42, 0.9), (0.48, -0.42, 0.9), (0.0, -0.42, 1.35)], (0, 0.8, 0), "m_matte", jit(cv.VERDIGRIS, rng, 0.04))
        g.box((-0.26, -0.37, 0.08), (0.26, -0.35, 0.78), "nosnow_interior", mats.DARK)
        g.pop()
    ztip = zc0 + 6.4
    g.lathe([(0.0, 0.0), (0.12, 0.0), (0.08, 0.4), (0.18, 0.55), (0.0, 0.75), (0.03, 2.2), (0.0, 2.3)], 8, "m_iron", jit(mats.IRON, rng, 0.04), center=(tcx, tcy, ztip - 0.2))
    g.box((tcx - 0.02, tcy - 0.55, ztip + 1.55), (tcx + 0.02, tcy + 0.55, ztip + 1.7), "m_brass", mats.BRASS)
    g.extrude([(tcx - 0.015, tcy + 0.55, ztip + 1.45), (tcx - 0.015, tcy + 0.9, ztip + 1.62), (tcx - 0.015, tcy + 0.55, ztip + 1.82)], (0.03, 0, 0), "m_brass", mats.BRASS)
    g.anchor("bell", (tcx, tcy, 27.0))
    g.anchor("vane", (tcx, tcy, ztip + 1.6))

    # ------------------------------------------------------------------ what fills the openings
    sash_col = jit(srgb("#E8E2D2"), rng, 0.03)

    def fill_lancet(f, w, h, rise, lights, louvres=False):
        g.push(f)
        church.lancet(g, w, h, rise, rng, lights=lights, depth=0.3, hood=True, louvres=louvres, jewel=False)
        g.pop()

    for (f, w, h) in lower_m:
        g.push(f)
        pt.window(g, w, h, rng, kind="sash", panes=(1, 2), col=sash_col, head="stone", interior=rng.choice(["blind", None, "curtains"]))
        g.pop()
    for (f, w, h, rise) in upper_m:
        fill_lancet(f, w, h, rise, 2)
    for (f, w, h) in back_m:
        g.push(f)
        pt.window(g, w, h, rng, kind="sash", panes=(2, 2), col=sash_col, head="stone")
        g.pop()
    for (x0, x1, y0, y1, piece, sh, ops) in wings:
        for kind, f, w, h, rise in ops:
            if kind == "sash":
                g.push(f)
                pt.window(g, w, h, rng, kind="sash", panes=(1, 2), col=sash_col, head="stone", interior=rng.choice(["blind", None, "curtains"]))
                g.pop()
            elif kind == "lancet3":
                fill_lancet(f, w, h, rise, 3)
            elif kind == "lancet2":
                fill_lancet(f, w, h, rise, 2)
            elif kind == "lancet1":
                fill_lancet(f, w, h, rise, 1)
    for kind, f, w, h, rise in t_ops:
        fill_lancet(f, w, h, rise, 2 if kind == "lancet2" else 1, louvres=(kind == "louvre"))
    for (f, w, h, rise) in hall_ops:
        g.push(f)
        cv.arched_sash(g, w, h, rise, rng, col=sash_col, panes=(2, 3), head_slot="m_ashlar_trim")
        g.pop()
    fill_lancet(hall_rose, 2.6, 2.8, 1.4, 3)
    g.push(hall_door)
    pt.door(g, 1.8, 2.5, rng, col=jit(srgb("#3A2A20"), rng, 0.05), frame_col=jit(srgb("#3A2A20"), rng, 0.05), planks=True, steps=1, worn=0.4)
    g.pop()
    # the tower door: a pair of heavy panelled doors under the arch, steps up to them, a lantern on a bracket each side
    g.push(t_door)
    dcol = jit(srgb("#2B3A30"), rng, 0.04)
    with g.paint("door", base=dcol, slots=("m_paint",)):
        for sgn in (-1, 1):
            g.box((0.0 if sgn > 0 else -1.08, 0.42, 0.0), (1.08 if sgn > 0 else 0.0, 0.5, 2.7), "m_paint", dcol, bevel=True)
            for zz in (0.3, 1.4):
                g.box(((0.18 if sgn > 0 else -0.9), 0.4, zz), ((0.9 if sgn > 0 else -0.18), 0.43, zz + 0.9), "m_paint", tuple(c * 0.85 for c in dcol), bevel=True)
    g.add([(-1.1, 0.48, 2.7), (1.1, 0.48, 2.7), (0.0, 0.48, 4.15)], [(0, 1, 2)], "glass_window")
    church.hood_mould(g, [(-1.1 + s, 2.7 + dz) for s, dz in pt.arch_points(2.2, "point", 1.5, n=6)], 0.0, 2.7)
    g.pop()
    g.anchor("door", (tcx, ty0 - 0.2, 0.0))
    pt.band(g, msh, zg, 0.24, 0.12, "m_ashlar_trim", DRESS, walls=(0, 2))
    for w_ in wings:
        pt.band(g, w_[5], zg, 0.24, 0.12, "m_ashlar_trim", DRESS, walls=(0, 1, 2, 3))
        pt.band(g, w_[5], wz - 0.3, 0.3, 0.16, "m_ashlar_trim", DRESS, walls=(1, 3))
    pt.band(g, msh, ze - 0.36, 0.36, 0.2, "m_ashlar_trim", DRESS, walls=(0, 2))
    pt.band(g, msh, z1 - 4.6, 0.12, 0.05, "m_ashlar_trim", DRESS, walls=(0,))
    # the name, carved over the tower door (2d's civic lettering when it lands; plain panel until then)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1890", 0, 0.0, ty0 - 0.08, zg + 0.1, 0.5, w=4.0)
    except Exception:  # noqa: BLE001
        pass
    # rainwater: downpipes at the wings' inner corners, hoppers at the eaves
    for x in (-8.15, 8.15):
        pt.downpipe(g, (x, my0 - 0.1, ze - 0.1), (x, my0 + 0.02), col=jit(srgb("#2A2C2A"), rng, 0.04))

    # ------------------------------------------------------------------ the forecourt
    tk.lane(g, -15.5, -11.5, 15.5, my0 + 0.05, rng, slot="m_paving", col=(0.92, 0.9, 0.86), z=0.06, seed=seed + 11, puddles=1)
    # steps up to the tower door: four broad stone steps
    for i in range(4):
        z = 0.06 + 0.15 * (i + 1)
        y_out = ty0 - 1.5 + i * 0.36
        g.box((-2.4 + i * 0.12, y_out, -0.1), (2.4 - i * 0.12, ty0 + 0.02, z), "m_ashlar_trim", jit(DRESS, rng, 0.03), bevel=True)
    # railings on a dwarf wall along the front, open in the middle, and down the sides to the wings
    cv.railing(g, (-15.0, -11.1), (15.0, -11.1), h=1.0, gate=(11.7, 18.3), rng=rng)
    for x in (-15.0, 15.0):
        cv.railing(g, (x, -11.1), (x, -8.7), h=1.0, rng=rng)
    for x in (-5.8, 5.8):
        cv.lamp_standard(g, x, -10.6, rng, h=3.8)
    # the borough flag on the left gable
    cv.flag(g, (-11.55, -7.9, 18.7), 4.4, rng, col=jit(srgb("#7A1E22"), rng, 0.04))
    # flower beds either side of the steps (the municipal bedding of a Victorian town square)
    for sx in (-1, 1):
        x0b, x1b = (-7.6, -3.4) if sx < 0 else (3.4, 7.6)
        g.box((x0b, -9.4, -0.05), (x1b, -8.0, 0.24), "m_ashlar_trim", jit(DRESS, rng, 0.03), bevel=True)
        g.box((x0b + 0.12, -9.28, 0.2), (x1b - 0.12, -8.12, 0.26), "m_matte", srgb("#3B2F24"))
        # clipped box round bedding in the municipal colours: red, yellow and white as a carpet of small plants
        g.hedge((x0b + 0.15, -9.25, 0.2), (x1b - 0.15, -9.0, 0.55), "m_planting", jit((0.42, 0.52, 0.32), rng, 0.05), cell=0.2, rnd=0.08, lump=0.02, seed=rng.randrange(999))
        for k in range(int((x1b - x0b - 0.6) / 0.16)):
            for j in range(4):
                x = x0b + 0.35 + k * 0.16 + rng.uniform(-0.03, 0.03)
                y = -8.85 + j * 0.17 + rng.uniform(-0.03, 0.03)
                c = (srgb("#B8281E"), srgb("#D9A82A"), srgb("#E6E2D6"))[(k // 3 + j) % 3]
                g.box((x - 0.06, y - 0.06, 0.24), (x + 0.06, y + 0.06, 0.24 + rng.uniform(0.12, 0.2)), "m_planting", jit(c, rng, 0.08), skip=("z0",))
    return {"main": g, "plants": P, "age": 0.65}


def _pilaster(g, x, y, z0, z1, rng, w=0.62, proud=0.16, col=DRESS, slot="m_ashlar_trim"):
    """A flat stone pilaster on a front facing -Y (its wall face at y): a base, a shaft, a moulded capital."""
    g.box((x - w / 2 - 0.08, y - proud - 0.06, z0), (x + w / 2 + 0.08, y + 0.02, z0 + 0.55), slot, jit(col, rng, 0.02), bevel=True)
    g.box((x - w / 2, y - proud, z0 + 0.55), (x + w / 2, y + 0.02, z1 - 0.45), slot, jit(col, rng, 0.02), bevel=True)
    g.box((x - w / 2 - 0.1, y - proud - 0.08, z1 - 0.45), (x + w / 2 + 0.1, y + 0.02, z1), slot, jit(col, rng, 0.02), bevel=True)


def build_chapel(seed=1884):
    """civic_1885_chapel_a, 2 x 3 tiles (16 x 24 m): a nonconformist chapel of 1884, the classical box of the northern
    and Welsh towns. A pale sandstone front to the street: four giant pilasters, a full pediment with a round window and
    the chapel's name and date, two tiers of round-headed windows (the gallery inside), a pair of doors up a flight of
    steps. Plain red-brick sides with two tiers of arched windows, a shallow slate roof, a small vestry behind with its own
    stack, railings and gate piers in front, a gravel yard down the side. Reads from above as a long low slate roof with a
    pale stone gable to the street."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    x0, x1, y0, y1 = -6.6, 6.6, -8.2, 9.4
    ze = 10.6
    pitch = 27.0
    piece = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "y", (0.0, 0.0), oh=0.0, verge=(-0.1, 0.25), verge_kind=(None, "plain"), sag=0.02, seed=seed)
    zr = piece.z_ridge
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zr)
    W, L = x1 - x0, y1 - y0
    stone, st = "m_stone_ashlar", jit((1.04, 1.02, 0.98), rng, 0.02)
    brick, bt = rng.choice([("m_brick_red", (0.96, 0.92, 0.9)), ("m_brick_red_stock", (1.0, 0.97, 0.95)), ("m_brick_polychrome", (1.0, 1.0, 1.0))])
    zl = 4.4                               # the gallery floor: lower windows below, upper above
    ops = []
    # the front: doors in the outer bays, a tall window in the middle on both tiers
    bays = [W * 0.2, W * 0.5, W * 0.8]
    ops.append(("door", sh.opening(0, bays[0], 1.5, 0.75, 2.6, arch="round", rise=0.75, reveal=0.4), 1.5, 2.6, 0.75))
    ops.append(("door", sh.opening(0, bays[2], 1.5, 0.75, 2.6, arch="round", rise=0.75, reveal=0.4), 1.5, 2.6, 0.75))
    ops.append(("win", sh.opening(0, bays[1], 1.6, 1.2, 2.2, arch="round", rise=0.8, reveal=0.32), 1.6, 2.2, 0.8))
    for s in bays:
        ops.append(("win", sh.opening(0, s, 1.6, zl + 0.9, 3.2, arch="round", rise=0.8, reveal=0.32), 1.6, 3.2, 0.8))
    # the sides: five bays, two tiers
    for k in (1, 3):
        for i in range(5):
            s = 2.3 + i * (L - 4.6) / 4
            ops.append(("win", sh.opening(k, s, 1.4, 1.1, 2.2, arch="seg", rise=0.3, reveal=0.3), 1.4, 2.2, 0.3))
            ops.append(("win", sh.opening(k, s, 1.4, zl + 1.0, 3.0, arch="round", rise=0.7, reveal=0.3), 1.4, 3.0, 0.7))
    ops.append(("oculus", sh.opening(0, W / 2, 1.6, ze + 0.75, 0.8, arch="round", rise=0.8, reveal=0.3), 1.6, 0.8, 0.8))

    def mat(k, s, z):
        return (stone, st) if k == 0 else (brick, bt)
    sh.build(g, mat, clip=piece.wall_clip(), zsplit=[ze], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zr, top_dark=0.08), cell=2.0)
    pt.quoins(g, sh, corners=(2, 3), z0=0.2, z1=ze - 0.3, col=DRESS)
    # the classical front: plinth, four giant pilasters, entablature, pediment
    pt.band(g, sh, 0.0, 0.75, 0.08, "m_ashlar_trim", DRESS, walls=(0,))
    for s in (0.35, W * 0.35, W * 0.65, W - 0.35):
        _pilaster(g, x0 + s, y0, 0.7, ze - 0.9, rng)
    pt.band(g, sh, ze - 0.9, 0.55, 0.22, "m_ashlar_trim", DRESS, walls=(0,))          # frieze
    pt.band(g, sh, ze - 0.35, 0.35, 0.42, "m_ashlar_trim", DRESS, walls=(0,))         # cornice
    pt.band(g, sh, ze - 0.35, 0.3, 0.12, "m_ashlar_trim", DRESS, walls=(1, 3))       # the cornice carried round as an eaves course
    pt.band(g, sh, zl, 0.22, 0.1, "m_ashlar_trim", DRESS, walls=(0, 1, 3))            # the gallery string course
    # raking cornices of the pediment
    for sx in (-1, 1):
        a = np.array([sx * (W / 2 + 0.3), y0 - 0.2, ze + 0.05])
        b = np.array([0.0, y0 - 0.2, zr + 0.25])
        g.beam(a, b, 0.5, 0.36, "m_ashlar_trim", jit(DRESS, rng, 0.02), up=(-sx * math.sin(math.radians(pitch)), 0.0, math.cos(math.radians(pitch))), bevel=True,
               ext=(0.1, 0.25))
    g.lathe([(0.0, 0.0), (0.3, 0.0), (0.3, 0.2), (0.18, 0.3), (0.22, 0.75), (0.0, 0.85)], 8, "m_ashlar_trim", DRESS, center=(0.0, y0 - 0.1, zr + 0.45))
    for sx in (-1, 1):
        g.lathe([(0.0, 0.0), (0.26, 0.0), (0.26, 0.15), (0.16, 0.25), (0.2, 0.6), (0.0, 0.7)], 8, "m_ashlar_trim", DRESS, center=(sx * (W / 2 - 0.1), y0 - 0.1, ze + 0.05))
    # the name and date in the frieze (2d's lettering when it lands)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1890", 3, 0.0, y0 - 0.245, ze - 0.86, 0.46, w=min(0.46 * 8.0, W * 0.6))
    except Exception:  # noqa: BLE001
        pass
    # the roof: slate in courses, the front gable hidden behind the pediment
    tk.course_roof_y(g, x0, x1, y0 + 0.2, y1, ze, pitch, rng, slot="m_roof_slate_b", col=(0.97, 0.98, 1.0), oh=0.35, verge=0.25)
    for xv in (-2.6, 2.6):     # ventilators on the ridge line, as chapels had for the gas lighting
        yv = 1.0 + xv
        zv = piece.height(0.0, yv)
        g.box((-0.35, yv - 0.35, zv - 0.3), (0.35, yv + 0.35, zv + 0.75), "m_iron", jit(srgb("#3A3E3C"), rng, 0.05))
        cv.pyramid_cap(g, 0.0, yv, zv + 0.75, 0.48, 0.5, "m_iron", jit(srgb("#3A3E3C"), rng, 0.05), concave=0.0)
    # what fills the openings
    sash = jit(srgb("#E6E0D0"), rng, 0.03)
    for kind, f, w, h, rise in ops:
        g.push(f)
        if kind == "win":
            cv.arched_sash(g, w, h, rise, rng, col=sash, panes=(2, 4 if h > 2.5 else 3), keystone=rise >= w / 2 - 1e-3,
                           head_slot="m_ashlar_trim")
        elif kind == "oculus":
            cv.disc(g, 0.0, 0.25, h + 0.0, 0.78, "glass_window", (1, 1, 1), n=20)
            g.box((-0.85, 0.3, h - 0.85), (0.85, 0.4, h + 0.85), "nosnow_interior", mats.DARK)
            for a in (0.0, 90.0):
                c, s_ = math.cos(math.radians(a)), math.sin(math.radians(a))
                g.beam((-0.8 * c, 0.22, h - 0.8 * s_), (0.8 * c, 0.22, h + 0.8 * s_), 0.04, 0.04, "m_paint", sash, up=(0, 1, 0))
        else:
            dcol = jit(srgb("#3B2A22"), rng, 0.05)
            pt.door(g, w, h, rng, col=dcol, frame_col=dcol, panels=6, fanlight=0.0, steps=0, with_steps=False)
            # the fanlight over the door
            pts = pt.arch_points(w, "round", rise, n=8)
            out = [(-w / 2, h)] + [(p[0] - w / 2, h + p[1]) for p in pts[1:-1]] + [(w / 2, h)]
            g.add([(x, 0.15, z) for x, z in reversed(out)], [tuple(range(len(out)))], "glass_window")
            g.box((-w / 2, 0.2, h - 0.05), (w / 2, 0.3, h + rise), "nosnow_interior", mats.DARK)
            # the stone arch with a keystone
            for (p, q) in zip(out[:-1], out[1:]):
                d = np.array(q) - np.array(p)
                n_ = np.array([-d[1], d[0]]) / max(np.linalg.norm(d), 1e-9)
                quad = [p, q, (q[0] + n_[0] * 0.3, q[1] + n_[1] * 0.3), (p[0] + n_[0] * 0.3, p[1] + n_[1] * 0.3)]
                g.extrude([(qx, -0.04, qz) for qx, qz in quad], (0, 0.07, 0), "m_ashlar_trim", DRESS)
        g.pop()
    # the steps up to the doors: one broad flight across the front, worn in the middle of each door
    for i in range(5):
        z = 0.15 * (i + 1)
        g.box((x0 - 0.2 + i * 0.05, y0 - 2.4 + i * 0.42, -0.1), (x1 + 0.2 - i * 0.05, y0 + 0.02, z), "m_ashlar_trim", jit(DRESS, rng, 0.03), bevel=True)
    for s in (bays[0], bays[2]):
        g.anchor("door" if s == bays[0] else "door_b", (x0 + s, y0 - 2.4, 0.0))
    # railings and gate piers at the front of the plot, the yard down the +X side
    cv.railing(g, (-7.2, -11.1), (7.2, -11.1), h=1.05, gate=(5.2, 9.2), rng=rng)
    for x in (-7.2, 7.2):
        cv.railing(g, (x, -11.1), (x, y0 - 0.2), h=1.05, rng=rng)
    cv.lamp_standard(g, -1.6, -10.9, rng, h=3.3)
    tk.lane(g, -7.4, -11.0, 7.4, y0 - 2.4, rng, slot="m_paving", col=(0.9, 0.88, 0.84), z=0.05, seed=seed + 3, puddles=1)
    tk.lane(g, x1 + 0.1, y0 - 2.4, 7.4, 11.4, rng, slot="m_paving_gravel", col=(0.85, 0.82, 0.78), z=0.04, seed=seed + 4, puddles=1)
    # the vestry and schoolroom behind: single storey, brick, its own little gable and stack
    vx0, vx1, vy0, vy1, vz = -5.2, 4.0, y1, 10.8, 3.8
    vp = rf.ridge_piece(vx0, vx1, vy0, vy1, vz, 35.0, "x", (0.0, 0.0), oh=0.0, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.03, seed=seed + 2)
    vsh = pt.Shell(vx0, vy0, vx1, vy1, -0.25, vp.z_ridge)
    vw = [vsh.opening(2, s, 1.2, 1.0, 1.7, arch="seg", rise=0.25, reveal=0.25) for s in (2.0, 4.6, 7.2)]
    vd = vsh.opening(1, 1.0, 1.0, 0.0, 2.2, reveal=0.25)
    vsh.build(g, (brick, tuple(c * 0.92 for c in bt)), clip=vp.wall_clip(), walls=(1, 2, 3), zsplit=[vz], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=6.0), cell=2.0)
    tk.course_roof(g, vx0, vx1, vy0 - 1.0, vy1, vz, 35.0, rng, slot="m_roof_slate_b", col=(0.92, 0.93, 0.97), oh=0.25, verge=0.2)
    for f in vw:
        g.push(f)
        pt.window(g, 1.2, 1.7, rng, kind="sash", panes=(2, 2), col=sash, head="arch", worn=0.4)
        g.pop()
    g.push(vd)
    pt.door(g, 1.0, 2.2, rng, col=jit(srgb("#2F4A3C"), rng, 0.05), frame_col=sash, panels=4, steps=1)
    g.pop()
    pt.chimney(g, vx0 + 0.6, (vy0 + vy1) / 2, vp.height(vx0 + 0.6, (vy0 + vy1) / 2) - 0.4, vp.z_ridge + 0.8, 0.6, 0.55, brick, bt, 2, [vp], rng, "chimney_a")
    # downpipes on the sides, a noticeboard by the gate
    for x in (x0 - 0.06, x1 + 0.06):
        for y in (y0 + 0.4, y1 - 0.4):
            pt.downpipe(g, (x, y, ze - 0.1), (x0 if x < 0 else x1, y), col=jit(srgb("#2A2C2A"), rng, 0.04))
    g.push(vg.translate(4.2, -11.0, 0.0))
    g.box((-0.05, -0.05, 0.0), (0.05, 0.05, 1.6), "m_paint", (0.15, 0.15, 0.14))
    g.box((0.95, -0.05, 0.0), (1.05, 0.05, 1.6), "m_paint", (0.15, 0.15, 0.14))
    with g.paint("joinery", base=srgb("#2B3A55"), slots=("m_paint",)):
        g.box((-0.1, -0.08, 0.9), (1.1, 0.05, 1.8), "m_paint", srgb("#2B3A55"), bevel=True)
    for k in range(3):
        g.quad((0.05 + k * 0.35, -0.085, 1.05), (0.33 + k * 0.35, -0.085, 1.05), (0.33 + k * 0.35, -0.085, 1.6), (0.05 + k * 0.35, -0.085, 1.6), "m_matte",
               jit(srgb("#D8D0BC"), rng, 0.05))
    g.pop()
    return {"main": g, "plants": P, "age": 0.7}


def _slope_strips(g, ea, eb, ra, rb, t0, t1, rng, kind, slot="m_roof_slate_b", col=(1.0, 1.0, 1.0), gauge=0.24, bar_col=None, bar_step=0.62):
    """One band of a pitched roof plane between t0 and t1 (0 at the eave line ea-eb, 1 at the ridge line ra-rb). kind
    "slate": courses as lapped strips (the shadow lines read as slates); "glass": patent glazing, a sheet of glass with
    iron glazing bars running down the slope. The plane's normal must face up and out: ea->eb runs so that (eb-ea) x
    (ra-ea) points up."""
    ea, eb, ra, rb = (np.asarray(p, float) for p in (ea, eb, ra, rb))
    A = lambda t: ea + (ra - ea) * t
    B = lambda t: eb + (rb - eb) * t
    up_len = np.linalg.norm(ra - ea)
    along = np.linalg.norm(eb - ea)
    nrm = np.cross(eb - ea, ra - ea)
    nrm /= np.linalg.norm(nrm)
    if kind == "slate":
        n = max(1, int((t1 - t0) * up_len / gauge))
        for k in range(n):
            a0, a1 = t0 + (t1 - t0) * k / n, min(t1, t0 + (t1 - t0) * (k + 1.35) / n)
            lift = nrm * 0.012
            pts = [A(a0) + lift, B(a0) + lift, B(a1), A(a1)]
            v0 = a0 * up_len
            g.add(pts, [(0, 1, 2, 3)], slot, jit(col, rng, 0.04, 0.012),
                  uv=[(0.0, v0), (along, v0), (along, v0 + (a1 - a0) * up_len), (0.0, v0 + (a1 - a0) * up_len)], uvoff=(rng.uniform(0, 1), 0.0))
    else:
        bar_col = bar_col or IRON_GREEN
        pts = [A(t0) + nrm * 0.005, B(t0) + nrm * 0.005, B(t1) + nrm * 0.005, A(t1) + nrm * 0.005]
        g.add(pts, [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
        g.add([pts[3] - nrm * 0.25, pts[2] - nrm * 0.25, pts[1] - nrm * 0.25, pts[0] - nrm * 0.25], [(0, 1, 2, 3)], "nosnow_under", (0.05, 0.05, 0.05))
        nb = max(2, int(along / bar_step))
        d = (eb - ea) / along
        for i in range(nb + 1):
            p0 = A(t0) + d * (along * i / nb) + nrm * 0.03
            p1 = A(t1) + d * (along * i / nb) + nrm * 0.03
            g.beam(p0, p1, 0.045, 0.05, "m_iron", bar_col, up=tuple(nrm))
        for t in (t0, t1):
            g.beam(A(t) + nrm * 0.03, B(t) + nrm * 0.03, 0.14, 0.06, "m_iron", bar_col, up=tuple(nrm))
        # lead flashings at the band's edges
        for t in (t0, t1):
            g.beam(A(t) + nrm * 0.015, B(t) + nrm * 0.015, 0.3, 0.02, "m_matte", cv.LEAD, up=tuple(nrm))


IRON_GREEN = srgb("#2E4A3A")
AWN = [(srgb("#8A3D33"), srgb("#D8CFB8")), (srgb("#3F5A49"), srgb("#D8CFB8")), (srgb("#3F506B"), srgb("#D8CFB8")), (srgb("#A8843A"), srgb("#D8CFB8")),
       (srgb("#6B2A3A"), srgb("#D8CFB8"))]


def build_market_hall(seed=1878):
    """market_1880_hall_a, 4 x 3 tiles (32 x 24 m), front (-Y) to the market square: a covered market of 1878.

    A two-storey front range of shops in red brick and buff stone, broken in the middle by a tall gabled entrance with a
    great round arch, the clock and the hall's name over it. Behind, the hall itself: low brick outer walls with iron
    windows, aisles under lean-to roofs, a raised nave with a clerestory, and long bands of patent glazing either side of
    every ridge, with a louvred lantern along the nave's ridge. From above: a big pale-and-dark striped roof of glass and
    slate, the landmark of a market town."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = "m_brick_red", (0.97, 0.93, 0.91)
    X0, X1 = -14.9, 14.9
    fy0, fy1, fz = -9.8, -5.8, 8.4               # the front range
    hy1 = 10.4                                     # back wall of the hall
    hz = 6.0                                       # the hall's outer walls
    nx = 7.0                                       # nave half width
    nz = 9.0                                       # nave walls (clerestory top)
    npitch = 30.0
    iron = jit(IRON_GREEN, rng, 0.04)
    sash = jit(srgb("#E6DFCE"), rng, 0.03)
    soot = cv.soot(z_top=14.0)

    # ------------------------------------------------------------------ front range, in two halves either side of the entrance
    ex = 4.2                                        # the entrance block's half width
    shops = []
    for sgn in (-1, 1):
        x0, x1 = (X0, -ex) if sgn < 0 else (ex, X1)
        piece = rf.ridge_piece(x0, x1, fy0, fy1, fz, 38.0, "x", (1.0 if sgn < 0 else 0.0, 0.0 if sgn < 0 else 1.0), oh=0.3, verge=(0.0, 0.0),
                               verge_kind=(None, None), hip_pitch=45.0, sag=0.0, seed=seed + sgn)
        sh = pt.Shell(x0, fy0, x1, fy1, -0.25, piece.z_ridge)
        L = x1 - x0
        n = 3
        for i in range(n):
            s = L * (i + 0.5) / n
            shops.append(("shop", sh.opening(0, s, L / n - 0.7, 0.0, 3.9, reveal=0.12), L / n - 0.7, 3.9))
            shops.append(("up", sh.opening(0, s, 1.3, 5.0, 2.2, arch="round", rise=0.65, reveal=0.3), 1.3, 2.2, 0.65))
        side_k = 3 if sgn < 0 else 1
        shops.append(("up", sh.opening(side_k, 2.6, 1.3, 5.0, 2.2, arch="round", rise=0.65, reveal=0.3), 1.3, 2.2, 0.65))
        shops.append(("sash", sh.opening(side_k, 2.6, 1.3, 1.0, 2.4, reveal=0.3), 1.3, 2.4))

        def fm(k, s, z):
            return (brick, bt)
        sh.build(g, fm, clip=piece.wall_clip(), walls=(0, 1, 2, 3) if True else (), zsplit=[4.4, fz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
        pt.band(g, sh, 4.3, 0.3, 0.14, "m_ashlar_trim", DRESS, walls=(0, side_k))
        pt.band(g, sh, fz - 0.35, 0.35, 0.22, "m_ashlar_trim", DRESS, walls=(0, side_k, 2))
        pt.band(g, sh, 4.95, 0.12, 0.06, "m_ashlar_trim", DRESS, walls=(0, side_k))
        pt.quoins(g, sh, corners=(0,) if sgn < 0 else (1,), z0=4.6, z1=fz - 0.4, col=DRESS)
        cv.hipped_roof(g, x0, x1, fy0, fy1, fz, 38.0, rng, slot="m_roof_clay_b", col=(1.0, 0.97, 0.95), oh=0.3, hips=(sgn < 0, sgn > 0))
        tk.stack(g, x0 + L * 0.5, (fy0 + fy1) / 2, piece.z_ridge - 0.4, piece.z_ridge + 1.3, rng, [piece], w=1.8, d=0.6, slot=brick, pots=5,
                 name=f"chimney_{'a' if sgn < 0 else 'b'}")
    # ------------------------------------------------------------------ the entrance block: a tall gable with the great arch
    ez = 11.2
    epitch = 52.0
    ep = rf.ridge_piece(-ex, ex, fy0 - 0.4, fy1 + 1.0, ez, epitch, "y", (0.0, 0.0), oh=0.0, verge=(-0.2, 0.0), verge_kind=(None, None), sag=0.0, seed=seed + 9)
    esh = pt.Shell(-ex, fy0 - 0.4, ex, fy1 + 1.0, -0.25, ep.z_ridge)
    arch_w, arch_h, arch_r = 4.6, 3.6, 2.3
    e_arch = esh.opening(0, ex, arch_w, 0.0, arch_h, arch="round", rise=arch_r, reveal=6.1)
    e_win = [esh.opening(0, ex + dx, 1.0, 7.0, 2.4, arch="round", rise=0.5, reveal=0.3) for dx in (-1.4, 0.0, 1.4)]
    esh.build(g, (brick, bt), clip=ep.wall_clip(), walls=(0, 1, 3), zsplit=[ez, 6.0], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    pt.quoins(g, esh, corners=(0, 1), z0=0.1, z1=ez - 0.3, col=DRESS)
    tk.course_roof_y(g, -ex, ex, fy0 - 0.4, fy1 + 1.0, ez, epitch, rng, slot="m_roof_clay_b", col=(1.0, 0.98, 0.96), oh=0.25, verge=-0.05)
    cv.flag(g, (0.0, fy0 + 0.2, ep.z_ridge - 0.25), 4.0, rng, col=jit(srgb("#2A4A8A"), rng, 0.04))
    cv.gable_coping(g, (-ex - 0.05, fy0 - 0.4), (ex + 0.05, fy0 - 0.4), ez, ep.z_ridge, rng)
    cv.cresting(g, (0.0, fy0 - 0.2), (0.0, fy1 + 0.6), ep.z_ridge + 0.14)
    pt.band(g, esh, 6.0, 0.4, 0.2, "m_ashlar_trim", DRESS, walls=(0, 1, 3))
    pt.band(g, esh, ez - 0.35, 0.35, 0.2, "m_ashlar_trim", DRESS, walls=(0,))
    # the great arch: stone voussoirs, a keystone, iron gates folded back, the dark hall beyond
    g.push(e_arch)
    pts = pt.arch_points(arch_w, "round", arch_r, n=14)
    out = [(p[0] - arch_w / 2, arch_h + p[1]) for p in pts]
    for i, (p, q) in enumerate(zip(out[:-1], out[1:])):
        d = np.array(q) - np.array(p)
        n_ = np.array([-d[1], d[0]]) / max(np.linalg.norm(d), 1e-9)
        o = 0.55
        quad = [p, q, (q[0] + n_[0] * o, q[1] + n_[1] * o), (p[0] + n_[0] * o, p[1] + n_[1] * o)]
        g.extrude([(qx, -0.08, qz) for qx, qz in quad], (0, 0.14, 0), "m_ashlar_trim" if i % 2 else "m_stone_ashlar", jit(DRESS, rng, 0.03))
    g.hexa([(-0.25, -0.12, arch_h + arch_r - 0.05), (0.25, -0.12, arch_h + arch_r - 0.05), (0.25, 0.08, arch_h + arch_r - 0.05), (-0.25, 0.08, arch_h + arch_r - 0.05),
            (-0.34, -0.12, arch_h + arch_r + 0.7), (0.34, -0.12, arch_h + arch_r + 0.7), (0.34, 0.08, arch_h + arch_r + 0.7), (-0.34, 0.08, arch_h + arch_r + 0.7)],
           "m_ashlar_trim", DRESS, bevel=True)
    # the fanlight of iron and glass in the arch's head
    fan = [(-arch_w / 2, arch_h)] + out[1:-1] + [(arch_w / 2, arch_h)]
    g.add([(x, 0.3, z) for x, z in reversed(fan)], [tuple(range(len(fan)))], "glass_window")
    with g.paint("iron", base=iron, slots=("m_iron",)):
        g.box((-arch_w / 2, 0.25, arch_h - 0.08), (arch_w / 2, 0.36, arch_h + 0.04), "m_iron", iron)
        for k in range(1, 8):
            a = math.pi * k / 8
            g.beam((0.0, 0.28, arch_h), (arch_r * 0.97 * math.cos(a), 0.28, arch_h + arch_r * 0.97 * math.sin(a)), 0.04, 0.05, "m_iron", iron, up=(0, 1, 0))
        # the gates, folded back against the reveals
        for sgn in (-1, 1):
            gx = sgn * (arch_w / 2 - 0.08)
            for k in range(14):
                yy = 0.6 + k * 0.1
                g.box((gx - 0.012, yy - 0.012, 0.05), (gx + 0.012, yy + 0.012, arch_h - 0.1), "m_iron", iron)
            for zz in (0.25, arch_h - 0.3):
                g.box((gx - 0.02, 0.55, zz), (gx + 0.02, 2.0, zz + 0.05), "m_iron", iron)
    g.pop()
    # the passage floor and the dark hall seen through the arch
    g.box((-arch_w / 2, fy0 - 0.4, -0.1), (arch_w / 2, fy1 + 1.0, 0.08), "m_paving", (0.85, 0.83, 0.8))
    g.box((-arch_w / 2 + 0.05, fy1 + 0.9, 0.0), (arch_w / 2 - 0.05, fy1 + 1.0, arch_h + arch_r), "nosnow_interior", (0.03, 0.028, 0.025))
    for f in e_win:
        g.push(f)
        cv.arched_sash(g, 1.0, 2.4, 0.5, rng, col=sash, panes=(1, 3))
        g.pop()
    g.push(esh.frame(0, ex, 0.0))
    cv.clock_face(g, 0.0, 0.0, 11.4, 0.85, rng, dial=srgb("#1E3B2C"), marks="gilt")
    try:
        import civic_signs
        civic_signs.board(g, "civic_1890", 1, 0.0, -0.13, 6.45, 0.42, w=3.4)
    except Exception:  # noqa: BLE001
        pass
    g.pop()
    g.anchor("door", (0.0, fy0 - 0.8, 0.0))

    # ------------------------------------------------------------------ the hall: outer walls, aisles, nave, glazing
    osh = pt.Shell(X0, fy1, X1, hy1, -0.25, hz)
    o_ops = []
    for k in (1, 3):
        L = osh.wall_len(k)
        for i in range(4):
            o_ops.append((osh.opening(k, 2.4 + i * (L - 4.8) / 3, 2.2, 1.6, 2.6, arch="seg", rise=0.45, reveal=0.32), 2.2, 2.6, 0.45))
    for s in (3.0, 9.0, 21.4, 27.4):
        o_ops.append((osh.opening(2, s, 2.2, 1.6, 2.6, arch="seg", rise=0.45, reveal=0.32), 2.2, 2.6, 0.45))
    back_door = osh.opening(2, 15.2, 3.4, 0.0, 3.2, arch="seg", rise=0.5, reveal=0.4)
    osh.build(g, (brick, tuple(c * 0.95 for c in bt)), walls=(1, 2, 3), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    pt.band(g, osh, hz - 0.3, 0.3, 0.18, "m_ashlar_trim", DRESS, walls=(1, 2, 3))
    pt.band(g, osh, 1.0, 0.16, 0.06, "m_ashlar_trim", DRESS, walls=(1, 2, 3))
    for (f, w, h, rise) in o_ops:
        g.push(f)
        with g.paint("iron", base=iron, slots=("m_iron",)):
            ik.arched_window(g, w, h, rise, rng, nx=4, nz=5, col=iron, broken=0.02, head="brick", brick_slot=brick, interior=0.4)
        g.pop()
    g.push(back_door)
    dcol = jit(srgb("#2E4A3A"), rng, 0.05)
    pt.door(g, 3.4, 3.2, rng, col=dcol, frame_col=dcol, planks=True, steps=0, with_steps=False, worn=0.5)
    g.pop()
    g.anchor("door_b", (0.0, hy1 + 0.6, 0.0))
    # the nave's clerestory walls and gables
    npiece = rf.ridge_piece(-nx, nx, fy1, hy1, nz, npitch, "y", (0.0, 0.0), oh=0.0, verge=(0.0, 0.0), verge_kind=(None, None), sag=0.0, seed=seed + 11)
    nsh = pt.Shell(-nx, fy1, nx, hy1, hz - 0.6, npiece.z_ridge)
    c_ops = []
    for k in (1, 3):
        L = nsh.wall_len(k)
        for i in range(7):
            c_ops.append(nsh.opening(k, 1.4 + i * (L - 2.8) / 6, 1.7, hz + 0.45, 2.2, reveal=0.25))
    lun = [nsh.opening(2, nx, 8.0, nz + 0.05, 0.05, arch="seg", rise=3.2, reveal=0.3)]
    nsh.build(g, (brick, bt), clip=npiece.wall_clip(), zsplit=[nz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    pt.band(g, nsh, nz - 0.3, 0.3, 0.16, "m_ashlar_trim", DRESS, walls=(1, 3))
    for f in c_ops:
        g.push(f)
        with g.paint("iron", base=iron, slots=("m_iron",)):
            ik.arched_window(g, 1.7, 2.2, 0.0, rng, nx=3, nz=3, col=iron, broken=0.02, head=None, interior=0.3)
        g.pop()
    for f in lun:
        g.push(f)
        with g.paint("iron", base=iron, slots=("m_iron",)):
            ik.arched_window(g, 8.0, 0.05, 3.2, rng, nx=10, nz=1, col=iron, broken=0.0, head="brick", brick_slot=brick, interior=0.5, sill=False)
        g.pop()
    # roofs: aisles fall from the clerestory foot to the outer walls; the nave's two slopes; glass bands near each top
    with g.paint("iron", base=iron, slots=("m_iron",)):
        ya, yb = fy1 - 0.05, hy1 + 0.35
        for sgn in (-1, 1):
            xo, xi = sgn * (abs(X0) + 0.35), sgn * nx
            zo, zi = hz - 0.12, hz + 0.75
            if sgn < 0:
                ea, eb, ra, rb = (xo, ya, zo), (xo, yb, zo), (xi, ya, zi), (xi, yb, zi)
                ea, eb, ra, rb = eb, ea, rb, ra
            else:
                ea, eb, ra, rb = (xo, ya, zo), (xo, yb, zo), (xi, ya, zi), (xi, yb, zi)
            _slope_strips(g, ea, eb, ra, rb, 0.0, 0.45, rng, "slate")
            _slope_strips(g, ea, eb, ra, rb, 0.45, 1.0, rng, "glass", bar_col=iron)
            g.beam((xo + sgn * 0.08, ya, zo - 0.08), (xo + sgn * 0.08, yb, zo - 0.08), 0.16, 0.12, "m_iron", ik.IRON, up=Z)     # gutter
        zr = npiece.z_ridge
        for sgn in (-1, 1):
            xo = sgn * (nx + 0.35)
            zo = nz - 0.35 * math.tan(math.radians(npitch))
            if sgn < 0:
                ea, eb, ra, rb = (xo, yb, zo), (xo, ya, zo), (0.0, yb, zr), (0.0, ya, zr)
            else:
                ea, eb, ra, rb = (xo, ya, zo), (xo, yb, zo), (0.0, ya, zr), (0.0, yb, zr)
            _slope_strips(g, ea, eb, ra, rb, 0.0, 0.38, rng, "slate")
            _slope_strips(g, ea, eb, ra, rb, 0.38, 0.8, rng, "glass", bar_col=iron)
            _slope_strips(g, ea, eb, ra, rb, 0.8, 1.0, rng, "slate")
        # the lantern on the nave's ridge: louvred sides, its own little roof
        lw, lh = 1.5, 1.3
        g.box((-lw, ya + 0.6, zr - 0.6), (lw, yb - 0.6, zr + 0.05), "m_iron", iron)
        for k in range(5):
            zz = zr + 0.12 + k * lh / 5
            for sgn in (-1, 1):
                g.beam((sgn * lw, ya + 0.6, zz), (sgn * lw, yb - 0.6, zz), 0.04, 0.12, "m_paint", (0.86, 0.85, 0.8), up=(sgn * 0.6, 0, 0.8))
        g.box((-lw + 0.08, ya + 0.6, zr), (lw - 0.08, yb - 0.6, zr + lh), "nosnow_interior", (0.03, 0.03, 0.03))
        for yy in (ya + 0.6, yb - 0.6):          # the lantern's boarded ends
            g.box((-lw - 0.05, yy - 0.06, zr - 0.6), (lw + 0.05, yy + 0.06, zr + lh + 0.02), "m_paint", (0.86, 0.85, 0.8))
        for yy in np.arange(ya + 0.6, yb - 0.5, 2.0):
            for sgn in (-1, 1):
                g.box((sgn * lw - 0.05, yy - 0.05, zr), (sgn * lw + 0.05, yy + 0.05, zr + lh), "m_iron", iron)
        lz = zr + lh
        g.beam((-lw - 0.3, ya + 0.4, lz), (0.0, ya + 0.4, lz + 0.75), 0.02, 0.02, "m_iron", iron)
        for sgn in (-1, 1):
            if sgn < 0:
                ea, eb, ra, rb = (-lw - 0.3, yb - 0.4, lz), (-lw - 0.3, ya + 0.4, lz), (0.0, yb - 0.4, lz + 0.8), (0.0, ya + 0.4, lz + 0.8)
            else:
                ea, eb, ra, rb = (lw + 0.3, ya + 0.4, lz), (lw + 0.3, yb - 0.4, lz), (0.0, ya + 0.4, lz + 0.8), (0.0, yb - 0.4, lz + 0.8)
            _slope_strips(g, ea, eb, ra, rb, 0.0, 1.0, rng, "slate", col=(0.92, 0.93, 0.96))
        for yy in (ya + 0.4, yb - 0.4):
            g.add([(-lw - 0.3, yy, lz), (lw + 0.3, yy, lz), (0.0, yy, lz + 0.8)], [(0, 1, 2)] if yy < 0 else [(2, 1, 0)], "m_iron", iron)
        cv.cresting(g, (0.0, ya + 0.6), (0.0, yb - 0.6), lz + 0.8, h=0.36)
    # the shops of the front range
    import more
    unit = 0
    for item in shops:
        if item[0] == "shop":
            _, f, w, h = item
            unit = unit % 7 + 1
            g.push(f)
            with g.paint("fascia", unit=unit):
                tk.shopfront(g, w, h, rng, era="1890")
            if unit % 3 != 2:               # the blinds let down over the footway: market-day colour spilling out of the hall
                ac = rng.choice(AWN)
                with g.paint("canvas", unit=unit, base=ac[0], slots=("m_matte",)):
                    more.awning(g, -w / 2 + 0.3, w / 2 - 0.3, -0.12, h - 0.6, rng, ac, out=1.3, drop=0.4, plain=rng.random() < 0.4)
            g.pop()
        elif item[0] == "up":
            _, f, w, h, rise = item
            g.push(f)
            cv.arched_sash(g, w, h, rise, rng, col=sash, panes=(1, 2), keystone=True)
            g.pop()
        else:
            _, f, w, h = item
            g.push(f)
            pt.window(g, w, h, rng, kind="sash", panes=(2, 2), col=sash, head="stone")
            g.pop()
    # downpipes along the hall's sides, the footway in front, a weighbridge plate and crates by the back door
    for k in (1, 3):
        L = osh.wall_len(k)
        for s in (0.4, L * 0.5, L - 0.4):
            p = osh.point(k, s, 0.0, 0.1)
            pt.downpipe(g, (p[0], p[1], hz - 0.1), (p[0], p[1]), col=jit(srgb("#2A2C2A"), rng, 0.04))
    tk.lane(g, X0 - 0.2, -11.5, X1 + 0.2, fy0 - 0.02, rng, slot="m_paving", col=(0.92, 0.9, 0.86), z=0.06, seed=seed + 21, puddles=1)
    tk.lane(g, X0 - 0.2, hy1 + 0.02, X1 + 0.2, 11.5, rng, slot="m_paving_setts", col=(0.88, 0.86, 0.82), z=0.05, seed=seed + 22, puddles=1)
    import more
    for k in range(6):
        more.crate(g, -2.6 + (k % 3) * 0.62, hy1 + 0.35 + (k // 3) * 0.42, 0.05 + 0.0, rng, w=0.55, d=0.38, h=0.28, rz=rng.uniform(-8, 8))
    for k in range(3):
        g.push(vg.translate(3.0 + k * 0.7, hy1 + 0.5, 0.05))
        more.barrel(g, 0.0, 0.0, rng, h=0.8, r=0.28)
        g.pop()
    return {"main": g, "plants": P, "age": 0.7}


def _lucam(g, cx, y_wall, z0, z1, rng, w=2.4, d=1.3, slot="m_timber", col=None, roof_col=(0.95, 0.96, 1.0)):
    """A lucam: the timber hoist house that sticks out of a warehouse's top floor over the loading doors, boarded, with a
    gabled slate roof, a door in its face and a cat-head beam with chain and hook. Faces -Y; its back is the wall at y_wall."""
    col = col or ik.TAR
    yf = y_wall - d
    ik.board_wall(g, (cx - w / 2, yf), (cx + w / 2, yf), z0, z1, rng, slot=slot, col=col)
    for sx in (-1, 1):
        ik.board_wall(g, (cx + sx * w / 2, y_wall), (cx + sx * w / 2, yf), z0, z1, rng, slot=slot, col=col, out=(sx, 0.0))
    g.box((cx - w / 2 - 0.04, yf - 0.04, z0 - 0.25), (cx + w / 2 + 0.04, y_wall, z0), "m_timber_bare", jit(ik.TIMBER, rng, 0.05))
    # the door in the lucam's face, dark inside
    g.box((cx - 0.55, yf - 0.05, z0 + 0.35), (cx + 0.55, yf + 0.02, z1 - 0.45), "nosnow_interior", mats.DARK)
    with g.paint("door", base=srgb("#4A3A2A"), slots=("m_paint",)):
        g.box((cx - 0.62, yf - 0.06, z0 + 0.3), (cx - 0.55, yf - 0.02, z1 - 0.4), "m_paint", srgb("#4A3A2A"))
        g.box((cx + 0.55, yf - 0.06, z0 + 0.3), (cx + 0.62, yf - 0.02, z1 - 0.4), "m_paint", srgb("#4A3A2A"))
    # the gabled roof, ridge along Y
    pitch = 40.0
    zr = z1 + (w / 2 + 0.15) * math.tan(math.radians(pitch))
    for sx in (-1, 1):
        ea = (cx + sx * (w / 2 + 0.15), yf - 0.25, z1)
        eb = (cx + sx * (w / 2 + 0.15), y_wall + 0.6, z1)
        ra = (cx, yf - 0.25, zr)
        rb = (cx, y_wall + 0.6, zr)
        if sx < 0:
            ea, eb, ra, rb = eb, ea, rb, ra
        _slope_strips(g, ea, eb, ra, rb, 0.0, 1.0, rng, "slate", col=roof_col)
    ik.board_gable(g, (cx - w / 2, yf), (cx + w / 2, yf), z1, z1, zr - 0.05, rng, slot=slot, col=col)
    # the cat-head beam, chain and hook
    g.beam((cx, yf + 0.3, z1 - 0.15), (cx, yf - 0.7, z1 - 0.15), 0.22, 0.26, "m_timber_bare", jit(ik.TIMBER, rng, 0.05), up=Z)
    g.lathe([(0.0, 0.0), (0.09, 0.0), (0.09, 0.06), (0.0, 0.06)], 8, "m_iron", ik.IRON, center=(cx, yf - 0.6, z1 - 0.32))
    zh = z0 - rng.uniform(1.5, 5.0)
    ik.rope(g, [(cx, yf - 0.6, z1 - 0.3), (cx, yf - 0.6, zh)], r=0.018, col=srgb("#2A2826"))
    g.lathe([(0.0, 0.0), (0.06, 0.05), (0.04, 0.2), (0.0, 0.22)], 6, "m_iron", ik.IRON, center=(cx, yf - 0.6, zh - 0.2))
    return zr


def build_warehouse(seed=1876):
    """warehouse_1880_quay_a, 3 x 2 tiles (24 x 16 m), front (-Y) to the quay or the river: a five-storey corn warehouse of
    the 1870s. Plain sooty brick on a blue engineering-brick plinth, rows of small segment-headed iron windows, three
    stacks of loading doors (some open, a dark floor behind) under three timber lucams that break the eaves with their
    own little gables, cat-heads with chains, a slate roof with a long ventilator, the merchant's name painted big on
    the gable end, cart arches on the ground floor, sacks and a sack barrow on the setts. From above: a long slate roof
    with three gablets along the water side."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = rng.choice([("m_brick_red", (0.9, 0.86, 0.84)), ("m_brick_red_stock", (0.92, 0.88, 0.86)), ("m_brick_yellow", (0.86, 0.84, 0.82))])
    x0, x1, y0, y1 = -11.1, 11.1, -5.6, 6.9
    floors = [0.0, 3.6, 6.8, 10.0, 13.2]
    ze = 16.4
    pitch = 36.0
    piece = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "x", (0.0, 0.0), oh=0.0, verge=(-0.1, -0.1), verge_kind=(None, None), sag=0.04, seed=seed)
    zr = piece.z_ridge
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zr)
    L0, L1 = x1 - x0, y1 - y0
    doors_s = [L0 * 0.2, L0 * 0.5, L0 * 0.8]
    ops = []
    for s in doors_s:
        ops.append(("cart", sh.opening(0, s, 2.8, 0.0, 2.9, arch="seg", rise=0.45, reveal=0.45), 2.8, 2.9, 0.45))
        for zf in floors[1:]:
            ops.append(("load", sh.opening(0, s, 1.3, zf + 0.15, 2.2, reveal=0.25), 1.3, 2.2, 0.0))
    # windows: between the loading stacks on the front, all along the back, four bays on the ends
    for k, ss in ((0, [L0 * f for f in (0.07, 0.35, 0.65, 0.93)]), (2, [L0 * (i + 0.5) / 6 for i in range(6)]), (1, [L1 * f for f in (0.25, 0.5, 0.75)]), (3, [L1 * f for f in (0.25, 0.5, 0.75)])):
        for s in ss:
            for i, zf in enumerate(floors):
                if k == 0 and i == 0:
                    continue
                if k in (1, 3) and i == 0 and abs(s - L1 * 0.5) < 0.1:
                    continue
                ops.append(("win", sh.opening(k, s, 1.0, zf + 1.0, 1.35, arch="seg", rise=0.18, reveal=0.32), 1.0, 1.35, 0.18))
    ops.append(("door", sh.opening(3, L1 * 0.5, 1.4, 0.0, 2.4, reveal=0.35), 1.4, 2.4, 0.0))
    soot = cv.soot(z_top=zr, top_dark=0.2)

    def mat(k, s, z):
        if z < 0.9:
            return ("m_brick_engineering", (0.95, 0.95, 0.95))
        return (brick, bt)
    sh.build(g, mat, clip=piece.wall_clip(), zsplit=[0.9, ze], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    pt.band(g, sh, 0.85, 0.1, 0.05, "m_brick_engineering", (0.9, 0.9, 0.9))
    pt.band(g, sh, ze - 0.3, 0.3, 0.16, "m_brick_engineering", (0.85, 0.85, 0.85), walls=(0, 2))
    # tie plates where the floor beams are anchored: rows of small iron S-plates
    for zf in floors[1:]:
        for k in (0, 2):
            for s in np.arange(1.5, L0, 3.2):
                p = sh.point(k, s, zf - 0.1, 0.03)
                n = sh.walls[k]["n"]
                g.box((p[0] - 0.12 * abs(n[1]) - 0.02, p[1] - 0.12 * abs(n[0]) - 0.02, p[2] - 0.12), (p[0] + 0.12 * abs(n[1]) + 0.02, p[1] + 0.12 * abs(n[0]) + 0.02, p[2] + 0.12),
                      "m_iron", ik.RUST)
    # the roof, a long ridge ventilator, the lucams breaking the eaves
    tk.course_roof(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_clay_pantile", col=(0.96, 0.93, 0.9), oh=0.25, verge=0.15)
    for xa, xb in ((-8.0, -2.0), (2.0, 8.0)):
        g.box((xa, -0.45 + (y0 + y1) / 2, zr), (xb, 0.45 + (y0 + y1) / 2, zr + 0.6), "m_timber", jit(ik.TAR, rng, 0.05))
        for sy in (-1, 1):
            yy = (y0 + y1) / 2 + sy * 0.6
            ea, eb = (xa - 0.1, yy, zr + 0.55), (xb + 0.1, yy, zr + 0.55)
            ra, rb = (xa - 0.1, (y0 + y1) / 2, zr + 0.95), (xb + 0.1, (y0 + y1) / 2, zr + 0.95)
            if sy > 0:
                ea, eb, ra, rb = eb, ea, rb, ra
            _slope_strips(g, ea, eb, ra, rb, 0.0, 1.0, rng, "slate", col=(0.9, 0.92, 0.96))
    for s in doors_s:
        _lucam(g, x0 + s, y0, floors[-1] + 0.15, ze + 1.6, rng)
    # what fills the openings
    wcol = jit(srgb("#2A2C2B"), rng, 0.06)
    dcol = jit(rng.choice([srgb("#4A3626"), srgb("#3E4A3A"), srgb("#5A2E22")]), rng, 0.05)
    for kind, f, w, h, rise in ops:
        g.push(f)
        if kind == "win":
            ik.arched_window(g, w, h, rise, rng, nx=2, nz=3, col=wcol, broken=0.08, head="brick" if f[0][0] > -0.5 else None, brick_slot=brick, interior=0.35)
        elif kind == "load":
            if rng.random() < 0.35:            # open: the leaves folded back, the dark floor inside, a sack on the sill
                g.box((-w / 2, 0.3, 0.0), (w / 2, 0.36, h), "nosnow_interior", (0.025, 0.022, 0.02))
                with g.paint("door", base=dcol, slots=("m_paint",)):
                    for sx in (-1, 1):
                        xa = sx * (w / 2 + 0.05)
                        g.box((min(xa, xa + sx * 0.05), -0.62, 0.02), (max(xa, xa + sx * 0.05), 0.0, h - 0.02), "m_paint", dcol)
            else:
                pt.door(g, w, h, rng, col=dcol, frame_col=dcol, planks=True, steps=0, with_steps=False, worn=0.6)
            g.box((-w / 2 - 0.1, -0.12, -0.12), (w / 2 + 0.1, 0.25, 0.0), "m_timber_bare", jit(ik.TIMBER, rng, 0.05))
        elif kind == "cart":
            pt.door(g, w, h, rng, col=dcol, frame_col=dcol, planks=True, steps=0, with_steps=False, worn=0.7)
            g.add([(-w / 2, 0.08, h)] + [(p[0] - w / 2, 0.08, h + p[1]) for p in pt.arch_points(w, "seg", rise, n=6)[1:-1]] + [(w / 2, 0.08, h)],
                  [tuple(reversed(range(7)))], "m_timber", jit(ik.TAR, rng, 0.05))
        else:
            pt.door(g, w, h, rng, col=dcol, frame_col=dcol, panels=4, steps=1)
        g.pop()
    # the merchant's name painted big on the +X gable end (2d's lettering when it lands), and a smaller one on the front
    try:
        import civic_signs
        g.push(vg.translate(x1 + 0.012, (y0 + y1) / 2, 0.0) @ vg.rot_z(90))
        civic_signs.board(g, "civic_1890", 9, 0.0, 0.0, floors[3] + 0.4, 1.2, w=min(1.2 * 8.0, L1 - 1.0))
        g.pop()
        civic_signs.board(g, "civic_1890", 9, 0.0, y0 - 0.012, floors[1] - 0.95, 0.7, w=5.6)
    except Exception:  # noqa: BLE001
        pass
    # downpipes, the setts in front, sacks and a sack barrow, a hand crane at the -X end
    for x in (x0 + 0.3, x1 - 0.3):
        pt.downpipe(g, (x, y0 - 0.1, ze - 0.1), (x, y0), col=jit(srgb("#2A2C2A"), rng, 0.04))
    tk.lane(g, -11.4, -7.3, 11.4, y0 - 0.02, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.06, seed=seed + 1, puddles=2)
    tk.lane(g, -11.4, y1 + 0.02, 11.4, 7.4, rng, slot="m_paving_setts", col=(0.82, 0.8, 0.76), z=0.05, seed=seed + 2, puddles=0)
    for k in range(9):
        x = doors_s[k % 3] + x0 + rng.uniform(-1.5, 1.5)
        y = y0 - rng.uniform(0.5, 1.2)
        pt.sack(g, x, y, rng.uniform(0, 180), rng, z=0.06)
        if rng.random() < 0.4:
            pt.sack(g, x + rng.uniform(-0.1, 0.1), y + rng.uniform(-0.1, 0.1), rng.uniform(0, 180), rng, z=0.4)
    # a sack barrow leaning by the middle door
    bx, by = x0 + doors_s[1] + 1.9, y0 - 0.45
    for sx in (-0.22, 0.22):
        g.beam((bx + sx, by - 0.5, 0.15), (bx + sx, by - 0.05, 1.3), 0.04, 0.05, "m_timber_bare", jit(ik.TIMBER, rng, 0.05), up=(0, -1, 0))
    for sx in (-0.28, 0.28):
        ik.wheel(g, (bx + sx, by - 0.5, 0.2), 0.16, rng, axis="x")
    g.anchor("door", (x0 + doors_s[1], y0 - 0.5, 0.0))
    g.anchor("hoist_0", (x0 + doors_s[0], y0 - 1.9, ze))
    g.anchor("hoist_1", (x0 + doors_s[1], y0 - 1.9, ze))
    g.anchor("hoist_2", (x0 + doors_s[2], y0 - 1.9, ze))
    return {"main": g, "plants": P, "age": 0.8}


def _cupola(g, cx, cy, z, rng, w=1.7, col=None):
    """A school's bell turret on the ridge: a square boarded base, an open louvred bell stage on corner posts, an ogee lead
    cap and a weathervane. White-painted timber, the landmark that says 'school' from the air."""
    col = col or jit(srgb("#E8E4DA"), rng, 0.03)
    with g.paint("joinery", base=col, slots=("m_paint",)):
        g.box((cx - w / 2, cy - w / 2, z - 0.8), (cx + w / 2, cy + w / 2, z + 0.9), "m_paint", col, bevel=True)
        g.box((cx - w / 2 - 0.08, cy - w / 2 - 0.08, z + 0.9), (cx + w / 2 + 0.08, cy + w / 2 + 0.08, z + 1.02), "m_paint", col, bevel=True)
        zb0, zb1 = z + 1.02, z + 2.4
        for sx in (-1, 1):
            for sy in (-1, 1):
                g.box((cx + sx * (w / 2 - 0.1) - 0.08, cy + sy * (w / 2 - 0.1) - 0.08, zb0), (cx + sx * (w / 2 - 0.1) + 0.08, cy + sy * (w / 2 - 0.1) + 0.08, zb1), "m_paint", col)
        for k in range(4):
            zz = zb0 + 0.25 + k * 0.25
            for (ax, ay, bx, by) in ((-1, -1, 1, -1), (1, -1, 1, 1), (1, 1, -1, 1), (-1, 1, -1, -1)):
                g.beam((cx + ax * (w / 2 - 0.12), cy + ay * (w / 2 - 0.12), zz), (cx + bx * (w / 2 - 0.12), cy + by * (w / 2 - 0.12), zz), 0.03, 0.14, "m_paint", col,
                       up=(0, 0, 1))
        g.box((cx - w / 2 + 0.2, cy - w / 2 + 0.2, zb0), (cx + w / 2 - 0.2, cy + w / 2 - 0.2, zb1), "nosnow_interior", mats.DARK)
        g.box((cx - w / 2 - 0.12, cy - w / 2 - 0.12, zb1), (cx + w / 2 + 0.12, cy + w / 2 + 0.12, zb1 + 0.16), "m_paint", col, bevel=True)
    g.lathe([(w * 0.7, 0.0), (w * 0.62, 0.25), (w * 0.38, 0.6), (w * 0.2, 0.95), (w * 0.12, 1.2), (0.0, 1.3)], 4, "m_matte", jit(cv.LEAD, rng, 0.05),
            center=(cx, cy, zb1 + 0.16), arc=(45.0, 405.0), cap_ends=False)
    zt = zb1 + 1.46
    g.lathe([(0.0, 0.0), (0.05, 0.0), (0.03, 1.2), (0.0, 1.25)], 6, "m_iron", ik.IRON, center=(cx, cy, zt))
    g.box((cx - 0.02, cy - 0.4, zt + 0.9), (cx + 0.02, cy + 0.4, zt + 1.0), "m_brass", mats.BRASS)
    g.anchor("bell", (cx, cy, (zb0 + zb1) / 2))
    return zt + 1.25


def build_board_school(seed=1895):
    """school_1895_board_a, 4 x 3 tiles (32 x 24 m), front (-Y) to the street over its playground: a board school of
    1895. One long two-storey range of red brick with buff terracotta bands, three tall gables to the playground, each
    with a great window of many panes on both floors (the classrooms) and a smaller one in the apex, a steep slate roof,
    a white bell turret on the ridge, tall chimney stacks; two porches (the old BOYS and GIRLS doors) at the ends; a
    walled asphalt playground in front with railings, gate piers and a lamp; a lavatory block and a shelter at the back."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = rng.choice([("m_brick_red", (0.98, 0.94, 0.92)), ("m_brick_red_deep", (1.0, 0.98, 0.96)), ("m_brick_red_stock", (1.0, 0.97, 0.95))])
    x0, x1, y0, y1 = -12.4, 12.4, -1.6, 6.8
    ze = 8.6
    pitch = 50.0
    main = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "x", (0.0, 0.0), oh=0.0, verge=(-0.1, -0.1), verge_kind=(None, None), sag=0.0, seed=seed)
    zr = main.z_ridge
    sh = pt.Shell(x0, y0, x1, y1, -0.25, zr)
    ops = []
    L0, L1 = x1 - x0, y1 - y0
    # the back (+Y): classrooms on both floors lit from the north too
    for i in range(7):
        s = L0 * (i + 0.5) / 7
        for zf in (0.9, 5.0):
            ops.append(("sash", sh.opening(2, s, 1.5, zf, 2.6, reveal=0.32), 1.5, 2.6, 0.0))
    for k in (1, 3):
        ops.append(("sash", sh.opening(k, L1 * 0.5, 1.4, 5.0, 2.6, reveal=0.32), 1.4, 2.6, 0.0))
    # the front between the gables: windows on both floors
    gab = [-8.6, 0.0, 8.6]
    gw = 6.2
    for xc in (-4.3, 4.3):
        for zf in (0.9, 5.0):
            ops.append(("sash", sh.opening(0, xc - x0, 1.5, zf, 2.6, reveal=0.32), 1.5, 2.6, 0.0))
    soot = cv.soot(z_top=zr, top_dark=0.1)

    def mat(k, s, z):
        return (brick, bt)
    sh.build(g, mat, clip=main.wall_clip(), zsplit=[ze], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    tk.course_roof(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_clay_b", col=(1.0, 0.98, 0.96), oh=0.3, verge=-0.05)
    for xe in (x0, x1):
        cv.gable_coping(g, (xe, y0 - 0.05), (xe, y1 + 0.05), ze, zr, rng, slot="m_ashlar_trim", col=srgb("#D8B48A"))
    terra = jit(srgb("#C9895E"), rng, 0.03)          # buff-red terracotta bands
    pt.band(g, sh, 0.6, 0.2, 0.06, "m_ashlar_trim", terra)
    pt.band(g, sh, 4.4, 0.3, 0.1, "m_ashlar_trim", terra)
    pt.band(g, sh, ze - 0.35, 0.35, 0.16, "m_ashlar_trim", terra, walls=(0, 2))
    # the three tall gables to the playground: each a cross-wing with its own steep roof running back into the main one
    gz = 9.4
    gpitch = 55.0
    for xc in gab:
        gx0, gx1 = xc - gw / 2, xc + gw / 2
        gy0, gy1 = y0 - 1.2, y0 + 3.0
        gp = rf.ridge_piece(gx0, gx1, gy0, gy1, gz, gpitch, "y", (0.0, 0.0), oh=0.0, verge=(-0.1, 0.0), verge_kind=(None, None), sag=0.0, seed=seed + int(xc))
        gsh = pt.Shell(gx0, gy0, gx1, y0 + 0.2, -0.25, gp.z_ridge)
        gops = []
        for zf, h, rise in ((0.9, 2.9, 0.4), (5.0, 3.1, 0.5)):
            gops.append(("big", gsh.opening(0, gw / 2, 3.6, zf, h, arch="seg", rise=rise, reveal=0.34), 3.6, h, rise))
        gops.append(("small", gsh.opening(0, gw / 2, 1.0, gz + 0.9, 1.5, arch="round", rise=0.5, reveal=0.3), 1.0, 1.5, 0.5))
        gsh.build(g, mat, clip=gp.wall_clip(), walls=(0, 1, 3), zsplit=[gz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
        pt.band(g, gsh, 0.6, 0.2, 0.06, "m_ashlar_trim", terra, walls=(0, 1, 3))
        pt.band(g, gsh, 4.4, 0.3, 0.1, "m_ashlar_trim", terra, walls=(0, 1, 3))
        tk.course_roof_y(g, gx0, gx1, gy0, gy1 + 1.4, gz, gpitch, rng, slot="m_roof_clay_b", col=(1.0, 0.98, 0.96), oh=0.25, verge=-0.05)
        cv.gable_coping(g, (gx0 - 0.05, gy0), (gx1 + 0.05, gy0), gz, gp.z_ridge, rng, col=srgb("#D8B48A"))
        for kind, f, w, h, rise in gops:
            g.push(f)
            if kind == "big":
                # a great school window: three lights of small panes, the middle one taller, in a brick arch with terracotta
                ik.arched_window(g, w, h, rise, rng, nx=6, nz=7, col=jit(srgb("#E4DED0"), rng, 0.03), broken=0.0, frame_slot="m_paint", head="brick", brick_slot=brick,
                                 interior=0.4)
                for xm in (-w / 6, w / 6):
                    g.box((xm - 0.07, -0.06, 0.0), (xm + 0.07, 0.12, h), "m_ashlar_trim", terra, bevel=True)
            else:
                cv.arched_sash(g, w, h, rise, rng, col=jit(srgb("#E4DED0"), rng, 0.03), panes=(2, 2), head_slot="m_ashlar_trim", head_col=terra)
            g.pop()
        # the date panel under the apex (2d's carved lettering when it lands)
        if xc == 0.0:
            try:
                import civic_signs
                civic_signs.board(g, "civic_1890", 2, 0.0, gy0 - 0.03, gz - 0.45, 0.38, w=3.0)
            except Exception:  # noqa: BLE001
                pass
    # the bell turret on the ridge in the middle, stacks at the ends and between the gables
    _cupola(g, 0.0, (y0 + y1) / 2, zr, rng)
    for xs, nm in ((x0 + 0.8, "chimney_a"), (x1 - 0.8, "chimney_b"), (-4.3, "chimney_c"), (4.3, "chimney_d")):
        ys = y1 - 1.0
        tk.stack(g, xs, ys, main.height(xs, ys) - 0.6, zr + 1.4, rng, [main], w=0.8, d=1.4 if abs(xs) > 10 else 0.8, slot=brick, pots=3 if abs(xs) > 10 else 2, name=nm)
    # the porches at the ends: single storey, gabled, a door each
    for sgn, nm in ((-1, "door"), (1, "door_b")):
        px0, px1 = (x0 - 2.2, x0) if sgn < 0 else (x1, x1 + 2.2)
        py0, py1 = y0 + 0.8, y0 + 4.2
        pp = rf.ridge_piece(px0, px1, py0, py1, 3.2, 45.0, "x", (0.0, 0.0), oh=0.0, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.0, seed=seed + sgn)
        psh = pt.Shell(px0, py0, px1, py1, -0.25, pp.z_ridge)
        pd = psh.opening(0, 1.1, 1.2, 0.0, 2.3, arch="round", rise=0.6, reveal=0.3)
        psh.build(g, mat, clip=pp.wall_clip(), walls=(0, 1, 3) if sgn > 0 else (0, 3, 2), zsplit=[3.2], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
        tk.course_roof(g, px0 + (0.0 if sgn < 0 else -0.3), px1 + (0.3 if sgn < 0 else 0.0), py0, py1, 3.2, 45.0, rng, slot="m_roof_clay_b", col=(1.0, 0.97, 0.95), oh=0.2, verge=0.15)
        g.push(pd)
        pt.door(g, 1.2, 2.3, rng, col=jit(rng.choice([srgb("#2F4A3C"), srgb("#5A2A22"), srgb("#2A3A55")]), rng, 0.05), frame_col=mats.WHITE, panels=4, fanlight=0.0, steps=1)
        g.pop()
        g.anchor(nm, (psh.point(0, 1.1, 0.0, 0.8)[0], psh.point(0, 1.1, 0.0, 0.8)[1], 0.0))
    sash = jit(srgb("#E4DED0"), rng, 0.03)
    for kind, f, w, h, rise in ops:
        g.push(f)
        pt.window(g, w, h, rng, kind="sash", panes=(3, 3), col=sash, head="arch", brick=brick)
        g.pop()
    for x in (x0 + 0.1, x1 - 0.1, -4.3 - 1.4, 4.3 + 1.4):
        pt.downpipe(g, (x, y0 - 0.1, ze - 0.1), (x, y0), col=jit(srgb("#2A2C2A"), rng, 0.04))
    # the playground: asphalt behind a brick wall with railings, gate piers, a lamp; a shelter shed against the west wall
    tk.lane(g, -15.4, -11.3, 15.4, y0 - 1.25, rng, slot="m_paving_gravel", col=(0.5, 0.5, 0.51), z=0.05, seed=seed + 31, puddles=3, water=(0.4, 0.4, 0.42))
    cv.railing(g, (-15.3, -11.2), (15.3, -11.2), h=1.1, gate=(5.0, 7.6), rng=rng, wall_slot=brick, wall_col=bt, dwarf=0.9)
    for x in (-15.3, 15.3):
        cv.railing(g, (x, -11.2), (x, y0 - 1.2), h=1.1, rng=rng, wall_slot=brick, wall_col=bt, dwarf=0.9)
    cv.lamp_standard(g, -9.0, -10.6, rng, h=3.5)
    # shelter: a lean-to on posts against the -X boundary
    sx0, sx1, sy0, sy1 = -15.2, -12.6, -9.5, -4.0
    for yy in np.arange(sy0, sy1 + 0.01, (sy1 - sy0) / 3):
        g.box((sx1 - 0.08, yy - 0.08, 0.0), (sx1 + 0.08, yy + 0.08, 2.4), "m_paint", jit(srgb("#3E3A34"), rng, 0.05))
    ik.corrugated(g, (sx0, sy0, 2.9), (sx1 + 0.3, sy0, 2.35), (sx1 + 0.3, sy1, 2.35), col=(0.8, 0.78, 0.76))
    g.box((sx0, sy0, -0.05), (sx0 + 0.25, sy1, 2.9), brick, bt)
    # the lavatory block and coal store behind, a back yard of setts
    lx0, lx1, ly0, ly1 = -6.0, 6.0, 8.6, 11.0
    lp = rf.ridge_piece(lx0, lx1, ly0, ly1, 2.6, 30.0, "x", (1.0, 1.0), oh=0.2, verge=(0.0, 0.0), verge_kind=(None, None), hip_pitch=40.0, sag=0.0, seed=seed + 41)
    lsh = pt.Shell(lx0, ly0, lx1, ly1, -0.25, lp.z_ridge)
    for s in (1.5, 4.0, 8.0, 10.5):
        lsh.opening(0, s, 0.8, 0.0, 2.0, reveal=0.2)
    lsh.build(g, mat, clip=lp.wall_clip(), zsplit=[2.6], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    cv.hipped_roof(g, lx0, lx1, ly0, ly1, 2.6, 30.0, rng, slot="m_roof_clay_b", col=(0.98, 0.95, 0.93), oh=0.2)
    for s in (1.5, 4.0, 8.0, 10.5):
        g.push(lsh.frame(0, s, 0.0))
        pt.door(g, 0.8, 2.0, rng, col=jit(srgb("#3E5A46"), rng, 0.06), frame_col=jit(srgb("#3E5A46"), rng, 0.06), planks=True, steps=0, with_steps=False, worn=0.5)
        g.pop()
    tk.lane(g, -15.4, y1 + 0.02, 15.4, 11.4, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 43, puddles=1)
    return {"main": g, "plants": P, "age": 0.7}


def _balustrade(g, a, b, z, rng, h=0.95, step=0.34, col=DRESS):
    """A stone balustrade along a-b on a parapet at z: a plinth, turned balusters, a coping rail, dies at the ends."""
    a3, b3 = np.array([a[0], a[1], z]), np.array([b[0], b[1], z])
    t = b3 - a3
    L = np.linalg.norm(t)
    t /= L
    g.beam(a3 + Z * 0.1, b3 + Z * 0.1, 0.42, 0.2, "m_ashlar_trim", jit(col, rng, 0.02), up=Z, bevel=True)
    g.beam(a3 + Z * (h - 0.08), b3 + Z * (h - 0.08), 0.46, 0.16, "m_ashlar_trim", jit(col, rng, 0.02), up=Z, bevel=True)
    n = max(2, int(L / step))
    for i in range(1, n):
        p = a3 + t * (L * i / n)
        g.lathe([(0.0, 0.2), (0.09, 0.2), (0.12, 0.3), (0.07, 0.55), (0.06, h - 0.25), (0.1, h - 0.16), (0.0, h - 0.16)], 6, "m_ashlar_trim", col, center=tuple(p))
    for p in (a3, b3):
        g.box((p[0] - 0.25, p[1] - 0.25, z), (p[0] + 0.25, p[1] + 0.25, z + h + 0.05), "m_ashlar_trim", jit(col, rng, 0.02), bevel=True)


def build_bank(seed=1888):
    """bank_1890_a, 2 x 2 tiles (16 x 16 m) on a street corner (the corner at -X/-Y: front to -Y, side street to -X; the
    +X wall stands on the tile edge as a party wall, strict=False). A country bank of 1888 in the Italian palazzo manner,
    all in warm sandstone: a tall banking hall of round-arched windows over a rusticated plinth, pedimented windows above,
    a deep cornice and a balustrade hiding a low slate roof, a portico of two columns at the door, and a corner pavilion one
    storey higher under a green copper dome with a lantern, the bank's name in gilt on black glass over the door. From
    above: a pale stone block with a green dome on the corner, among brick and slate."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    stone = "m_stone_ashlar"
    st = jit((1.08, 1.04, 0.96), rng, 0.02)
    x0, x1, y0, y1 = -6.8, 7.5, -5.5, 4.0
    zg, z1, ze = 5.4, 9.4, 12.6
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze + 0.2)
    L0, L3 = x1 - x0, y1 - y0
    pav = 4.4                                     # the corner pavilion's side
    ops = []
    front_g = [pav + 1.5, 8.85, 12.4]
    side_g = [pav + 1.4, 7.6]
    door_s = 8.85
    for s in front_g:
        if s == door_s:
            ops.append(("door", sh.opening(0, s, 1.8, 0.45, 3.1, arch="round", rise=0.9, reveal=0.5)))
        else:
            ops.append(("hall", sh.opening(0, s, 1.9, 1.0, 3.0, arch="round", rise=0.95, reveal=0.42)))
    for s in side_g:
        ops.append(("hall", sh.opening(3, L3 - s, 1.9, 1.0, 3.0, arch="round", rise=0.95, reveal=0.42)))
    for k, ss in ((0, front_g), (3, [L3 - s for s in side_g])):
        for s in ss:
            ops.append(("first", sh.opening(k, s, 1.3, zg + 0.9, 2.3, reveal=0.32)))
            ops.append(("second", sh.opening(k, s, 1.1, z1 + 0.7, 1.7, reveal=0.3)))
    for s in (3.0, 7.0, 11.0):
        for zz in (1.2, zg + 0.9, z1 + 0.7):
            ops.append(("back", sh.opening(2, s, 1.1, zz, 1.9, reveal=0.28)))
    soot = cv.soot(z_top=ze, top_dark=0.08)

    def mat(k, s, z):
        if k in (1, 2):
            return ("m_brick_red", (0.9, 0.86, 0.84))      # party wall and the back in common brick
        return (stone, st)
    sh.build(g, mat, uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0, zsplit=[zg, z1])
    # rusticated plinth, string courses, the big cornice; balustrade on the two street fronts
    pt.band(g, sh, 0.0, 0.9, 0.1, "m_ashlar_trim", DRESS, walls=(0, 3))
    pt.band(g, sh, zg - 0.25, 0.32, 0.16, "m_ashlar_trim", DRESS, walls=(0, 3))
    pt.band(g, sh, z1 - 0.15, 0.18, 0.08, "m_ashlar_trim", DRESS, walls=(0, 3))
    pt.band(g, sh, ze - 0.6, 0.6, 0.5, "m_ashlar_trim", DRESS, walls=(0, 3))
    pt.quoins(g, sh, corners=(0,), z0=zg + 0.1, z1=ze - 0.6, col=DRESS, size=(0.6, 0.32, 0.4))
    for zc in np.arange(1.35, zg - 0.4, 0.5):       # channelled rustication between the arches: thin dark lines in the stone
        for k, segs in ((0, [(pav + 0.05, front_g[0] - 1.3), (front_g[0] + 1.3, door_s - 1.3), (door_s + 1.3, front_g[2] - 1.3), (front_g[2] + 1.3, L0 - 0.2)]),
                        (3, [(0.2, L3 - side_g[1] - 1.3), (L3 - side_g[1] + 1.3, L3 - side_g[0] - 1.3), (L3 - side_g[0] + 1.3, L3 - pav - 0.05)])):
            for (s0, s1) in segs:
                if s1 - s0 < 0.3:
                    continue
                p0, p1 = sh.point(k, s0, zc, 0.004), sh.point(k, s1, zc, 0.004)
                n = sh.walls[k]["n"]
                g.beam(p0, p1, 0.006, 0.035, stone, tuple(c * 0.55 for c in st), up=Z)
    _balustrade(g, (x0 + pav, y0 - 0.15), (x1 - 0.3, y0 - 0.15), ze + 0.05, rng)
    _balustrade(g, (x0 - 0.15, y1 - 0.3), (x0 - 0.15, y0 + pav), ze + 0.05, rng)
    # the low hipped slate roof behind the balustrade
    rp = rf.ridge_piece(x0 + 0.4, x1, y0 + 0.4, y1, ze + 0.1, 28.0, "x", (1.0, 0.0), oh=-0.1, verge=(0.0, 0.0), verge_kind=(None, None), hip_pitch=30.0, sag=0.0,
                        seed=seed + 1)
    cv.hipped_roof(g, x0 + 0.4, x1, y0 + 0.4, y1, ze + 0.1, 28.0, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=-0.1, hips=(True, False))
    tk.stack(g, x1 - 0.4, (y0 + y1) / 2, rp.height(x1 - 0.4, (y0 + y1) / 2) - 0.5, rp.z_ridge + 1.3, rng, [rp], w=0.7, d=2.2, slot="m_brick_red", pots=4, name="chimney_a")
    tk.stack(g, 1.0, y1 - 0.4, rp.height(1.0, y1 - 0.4) - 0.5, rp.z_ridge + 1.0, rng, [rp], w=1.4, d=0.6, slot="m_brick_red", pots=3, name="chimney_b")
    # the corner pavilion: carried a storey higher, its own cornice, then a drum and the copper dome with a lantern
    px0, py0 = x0 - 0.2, y0 - 0.2
    psh = pt.Shell(px0, py0, px0 + pav + 0.2, py0 + pav + 0.2, -0.25, ze + 3.2)
    pops = []
    for k in (0, 3):
        pops.append(("hall", psh.opening(k, (pav + 0.2) / 2, 1.6, 1.0, 3.0, arch="round", rise=0.8, reveal=0.42)))
        pops.append(("first", psh.opening(k, (pav + 0.2) / 2, 1.2, zg + 0.9, 2.3, reveal=0.32)))
        pops.append(("second", psh.opening(k, (pav + 0.2) / 2, 1.0, z1 + 0.7, 1.7, reveal=0.3)))
        pops.append(("oculus", psh.opening(k, (pav + 0.2) / 2, 1.0, ze + 1.0, 0.5, arch="round", rise=0.5, reveal=0.3)))
    psh.build(g, (stone, st), walls=(0, 1, 2, 3), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0, zsplit=[zg, z1, ze])
    pt.quoins(g, psh, corners=(0, 1, 3), z0=zg + 0.1, z1=ze + 2.6, col=DRESS, size=(0.6, 0.32, 0.4))
    pt.band(g, psh, 0.0, 0.9, 0.1, "m_ashlar_trim", DRESS, walls=(0, 3))
    pt.band(g, psh, zg - 0.25, 0.32, 0.16, "m_ashlar_trim", DRESS, walls=(0, 3))
    pt.band(g, psh, ze - 0.6, 0.6, 0.5, "m_ashlar_trim", DRESS, walls=(0, 1, 2, 3))
    pt.band(g, psh, ze + 2.7, 0.5, 0.36, "m_ashlar_trim", DRESS, walls=(0, 1, 2, 3))
    pcx, pcy = px0 + (pav + 0.2) / 2, py0 + (pav + 0.2) / 2
    zd = ze + 3.2
    g.lathe([(1.95, 0.0), (1.95, 0.5), (1.75, 0.6), (1.75, 1.1)], 16, "m_ashlar_trim", jit(DRESS, rng, 0.02), center=(pcx, pcy, zd))
    dome = [(1.85, 0.0)]
    for i in range(1, 9):
        a = math.radians(90.0 * i / 8)
        dome.append((1.85 * math.cos(a) * (1.0 + 0.08 * math.sin(2 * a)), 2.2 * math.sin(a)))
    dome[-1] = (0.0, 2.2)
    dome = [(r, z) for r, z in dome[:-1]] + [(0.42, 2.18)]
    g.lathe(dome, 16, "m_matte", jit(cv.VERDIGRIS, rng, 0.04), center=(pcx, pcy, zd + 1.1), cap_ends=False)
    for k in range(8):                              # the ribs of the dome
        a = 2 * math.pi * k / 8
        pts3 = [(pcx + (r + 0.04) * math.cos(a), pcy + (r + 0.04) * math.sin(a), zd + 1.1 + z) for r, z in dome]
        g.tube(pts3, 0.05, "m_matte", jit(tuple(c * 0.85 for c in cv.VERDIGRIS), rng, 0.03), segs=4)
    zl = zd + 1.1 + 2.18
    for k in range(6):
        a = 2 * math.pi * k / 6
        g.box((pcx + 0.36 * math.cos(a) - 0.05, pcy + 0.36 * math.sin(a) - 0.05, zl), (pcx + 0.36 * math.cos(a) + 0.05, pcy + 0.36 * math.sin(a) + 0.05, zl + 0.8),
              "m_ashlar_trim", DRESS)
    g.lathe([(0.32, 0.0), (0.32, 0.8)], 8, "nosnow_interior", mats.DARK, center=(pcx, pcy, zl), cap_ends=False)
    g.lathe([(0.48, 0.0), (0.48, 0.1), (0.3, 0.35), (0.06, 0.7), (0.1, 0.9), (0.0, 1.15)], 8, "m_matte", jit(cv.VERDIGRIS, rng, 0.04), center=(pcx, pcy, zl + 0.8))
    g.lathe([(0.0, 0.0), (0.09, 0.05), (0.0, 0.3)], 8, "m_brass", mats.BRASS, center=(pcx, pcy, zl + 1.95))
    # the portico at the door: two columns on pedestals, an entablature with the bank's name, a segmental pediment
    dx = x0 + door_s
    for sx in (-1, 1):
        cx_ = dx + sx * 1.55
        g.box((cx_ - 0.42, y0 - 1.05, 0.0), (cx_ + 0.42, y0 - 0.21, 1.0), "m_ashlar_trim", jit(DRESS, rng, 0.02), bevel=True)
        g.lathe([(0.31, 0.0), (0.3, 0.1), (0.27, 0.2), (0.25, 3.2), (0.3, 3.35), (0.38, 3.55), (0.0, 3.55)], 12, "m_ashlar_trim", jit(DRESS, rng, 0.02),
                center=(cx_, y0 - 0.63, 1.0))
    g.box((dx - 2.1, y0 - 1.15, 4.55), (dx + 2.1, y0 + 0.02, 5.25), "m_ashlar_trim", jit(DRESS, rng, 0.02), bevel=True)
    g.box((dx - 2.25, y0 - 1.3, 5.25), (dx + 2.25, y0 + 0.02, 5.45), "m_ashlar_trim", jit(DRESS, rng, 0.02), bevel=True)
    g.box((dx - 1.6, y0 - 1.17, 4.62), (dx + 1.6, y0 - 1.15, 5.17), "m_paint", (0.02, 0.02, 0.02))
    try:
        import civic_signs
        civic_signs.board(g, "civic_1890", 4, dx, y0 - 1.18, 4.66, 0.46, w=3.1)
    except Exception:  # noqa: BLE001
        pass
    seg = pt.arch_points(4.4, "seg", 0.65, n=10)
    prof = [(dx - 2.2 + s, 5.45 + dz) for s, dz in seg]
    for (p, q) in zip(prof[:-1], prof[1:]):
        g.beam((p[0], y0 - 0.65, p[1] + 0.1), (q[0], y0 - 0.65, q[1] + 0.1), 1.3, 0.22, "m_ashlar_trim", jit(DRESS, rng, 0.02), up=Z, bevel=True)
    g.add([(dx - 2.2, y0 - 1.25, 5.45)] + [(p[0], y0 - 1.25, p[1]) for p in prof[1:-1]] + [(dx + 2.2, y0 - 1.25, 5.45)],
          [tuple(reversed(range(len(prof))))], "m_ashlar_trim", DRESS)
    for i in range(3):                               # steps up into the portico
        g.box((dx - 2.0 + i * 0.1, y0 - 1.9 + i * 0.3, -0.1), (dx + 2.0 - i * 0.1, y0 + 0.02, 0.15 + 0.15 * i), "m_ashlar_trim", jit(DRESS, rng, 0.03), bevel=True)
    # what fills the openings
    sash = jit(srgb("#E2DCCB"), rng, 0.03)
    for j, (kind, f) in enumerate(ops + pops):
        mine = j < len(ops)
        g.push(f)
        if kind == "hall":
            w = 1.9 if mine else 1.6
            cv.arched_sash(g, w, 3.0, w / 2, rng, col=sash, panes=(1, 2), keystone=True)
        elif kind == "door":
            dcol = jit(srgb("#3A2618"), rng, 0.05)
            pt.door(g, 1.8, 3.1, rng, col=dcol, frame_col=dcol, panels=6, steps=0, with_steps=False)
            out = [(-0.9, 3.1)] + [(p[0] - 0.9, 3.1 + p[1]) for p in pt.arch_points(1.8, "round", 0.9, n=8)[1:-1]] + [(0.9, 3.1)]
            g.add([(x, 0.15, z) for x, z in reversed(out)], [tuple(range(len(out)))], "glass_window")
            g.box((-0.9, 0.2, 3.0), (0.9, 0.3, 4.05), "nosnow_interior", mats.DARK)
        elif kind == "first":
            w = 1.3 if mine else 1.2
            pt.window(g, w, 2.3, rng, kind="sash", panes=(1, 2), col=sash, head="stone", interior=rng.choice(["blind", "curtains", None]))
            g.box((-w / 2 - 0.2, -0.26, 2.42), (w / 2 + 0.2, 0.05, 2.56), "m_ashlar_trim", DRESS, bevel=True)
            g.extrude([(-w / 2 - 0.22, -0.26, 2.56), (w / 2 + 0.22, -0.26, 2.56), (0.0, -0.26, 2.95)], (0, 0.31, 0), "m_ashlar_trim", DRESS, bevel=True)
        elif kind == "second":
            pt.window(g, 1.1 if mine else 1.0, 1.7, rng, kind="sash", panes=(1, 2), col=sash, head="keystone", interior=rng.choice(["lace", None]))
        elif kind == "oculus":
            cv.disc(g, 0.0, 0.25, 0.75, 0.48, "glass_window", (1, 1, 1), n=14)
            g.box((-0.55, 0.3, 0.2), (0.55, 0.4, 1.3), "nosnow_interior", mats.DARK)
        else:
            pt.window(g, 1.1, 1.9, rng, kind="sash", panes=(2, 2), col=sash, head="arch", brick="m_brick_red", worn=0.4)
        g.pop()
    g.anchor("door", (dx, y0 - 2.0, 0.0))
    # the footways inside the plot, a lamp on the corner, the back yard with its wall and gate
    tk.lane(g, -7.45, -7.45, 7.45, y0 - 0.02, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.06, seed=seed + 4, puddles=1)
    tk.lane(g, -7.45, y0 - 0.02, x0 - 0.22, 7.45, rng, slot="m_paving", col=(0.88, 0.86, 0.83), z=0.06, seed=seed + 5, puddles=0)
    tk.lane(g, x0 + 0.02, y1 + 0.02, 7.45, 7.4, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 6, puddles=1)
    pt.low_wall(g, (x0, 7.2), (7.4, 7.2), rng, h=2.1, th=0.23, slot="m_brick_red", col=(0.9, 0.86, 0.84), coping=ik.STONE_GREY, gate=(9.0, 2.4), piers=False)
    cv.lamp_standard(g, -6.9, -6.9, rng, h=3.7)
    return {"main": g, "plants": P, "age": 0.55}


def _gothic_chapel(g, x0, x1, y0, y1, rng, ze=5.4, pitch=55.0, stone="m_stone_rubble", seed=0, front_window=True, bell=False):
    """A small Gothic chapel (ridge along Y, gable to -Y): rubble walls with dressed quoins, lancets, a steep slate roof
    with coped gables and a cross on the front apex."""
    piece = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "y", (0.0, 0.0), oh=0.0, verge=(-0.1, -0.1), verge_kind=(None, None), sag=0.02, seed=seed)
    sh = pt.Shell(x0, y0, x1, y1, -0.25, piece.z_ridge)
    W, L = x1 - x0, y1 - y0
    ops = []
    if front_window:
        ops.append((_lancet_opening(sh, 0, W / 2, 2.0, 1.8, 2.6, 1.6, reveal=0.32), 2.0, 2.6, 1.6, 3))
    for k in (1, 3):
        for s in np.linspace(1.6, L - 1.6, max(2, int(L / 3.0))):
            ops.append((_lancet_opening(sh, k, s, 0.7, 1.4, 2.0, 0.45, reveal=0.28), 0.7, 2.0, 0.45, 1))
    ops.append((_lancet_opening(sh, 2, W / 2, 1.4, 1.8, 2.2, 0.9, reveal=0.3), 1.4, 2.2, 0.9, 2))
    sh.build(g, (stone, (1.0, 1.0, 1.0)), clip=piece.wall_clip(), zsplit=[ze], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=piece.z_ridge, top_dark=0.06), cell=2.0)
    pt.quoins(g, sh, corners=(0, 1, 2, 3), z0=0.1, z1=ze - 0.2, col=DRESS)
    tk.course_roof_y(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_clay_c", col=(1.0, 0.98, 0.96), oh=0.25, verge=-0.05)
    for yy in (y0, y1):
        cv.gable_coping(g, (x0 - 0.05, yy), (x1 + 0.05, yy), ze, piece.z_ridge, rng, w=0.36, h=0.2, finial=False)
    cx = (x0 + x1) / 2
    zr = piece.z_ridge
    g.box((cx - 0.06, y0 - 0.06, zr + 0.2), (cx + 0.06, y0 + 0.06, zr + 1.3), "m_ashlar_trim", DRESS, bevel=True)
    g.box((cx - 0.3, y0 - 0.06, zr + 0.85), (cx + 0.3, y0 + 0.06, zr + 0.97), "m_ashlar_trim", DRESS, bevel=True)
    for f, w, h, rise, lights in ops:
        g.push(f)
        church.lancet(g, w, h, rise, rng, lights=lights, depth=0.28, hood=lights > 1, jewel=False)
        g.pop()
    return piece, sh


def build_cemetery(seed=1868):
    """cemetery_1870_a, 6 x 6 tiles (48 x 48 m), at the town's edge, front (-Y) to the road: the municipal cemetery of
    about 1868. A lychgate in a railed front wall, a gravel avenue to the twin mortuary chapels (Anglican and Nonconformist)
    joined by a carriage arch under a tower and broach spire, a superintendent's lodge by the gate, rubble walls round the
    other sides, and some two hundred graves in rows: headstones of many shapes and greys, crosses, chest tombs, kerbed
    plots with white chippings, two obelisks. Anchors tree_0.. mark where the map should plant yews, limes and holly."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    H = 23.2
    F = -H + 2.0                                   # the front line (the lychgate stands over it)
    # the boundary: railings on a dwarf wall at the front, rubble walls elsewhere
    cv.railing(g, (-H, F), (H, F), h=1.2, gate=(H - 2.0, H + 2.0), rng=rng, wall_slot="m_stone_rubble", wall_col=(1.0, 1.0, 1.0), dwarf=0.6)
    for (a, b) in (((H, F), (H, H)), ((H, H), (-H, H)), ((-H, H), (-H, F))):
        church.yard_wall(g, a, b, rng, h=1.5, th=0.42)
    # the lychgate over the front gap
    lw, ld = 4.2, 2.6
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((sx * lw / 2 - 0.12, F + sy * ld / 2 - 0.12, -0.1), (sx * lw / 2 + 0.12, F + sy * ld / 2 + 0.12, 2.5), "m_timber_bare", jit(ik.TIMBER, rng, 0.05), bevel=True)
        g.box((sx * lw / 2 - 0.25, F - ld / 2 - 0.15, -0.1), (sx * lw / 2 + 0.25, F + ld / 2 + 0.15, 0.55), "m_stone_rubble", (1.0, 1.0, 1.0), bevel=True)
        g.beam((sx * lw / 2, F - ld / 2 - 0.3, 2.55), (sx * lw / 2, F + ld / 2 + 0.3, 2.55), 0.22, 0.2, "m_timber_bare", jit(ik.TIMBER, rng, 0.05), up=Z)
    for sy in (-1, 1):
        g.beam((-lw / 2 - 0.3, F + sy * ld / 2, 2.62), (lw / 2 + 0.3, F + sy * ld / 2, 2.62), 0.2, 0.18, "m_timber_bare", jit(ik.TIMBER, rng, 0.05), up=Z)
    lz, lpitch = 2.7, 50.0
    lzr = lz + (ld / 2 + 0.55) * math.tan(math.radians(lpitch))
    for sy in (-1, 1):
        ea, eb = (-lw / 2 - 0.5, F + sy * (ld / 2 + 0.55), lz), (lw / 2 + 0.5, F + sy * (ld / 2 + 0.55), lz)
        ra, rb = (-lw / 2 - 0.5, F, lzr), (lw / 2 + 0.5, F, lzr)
        if sy > 0:
            ea, eb, ra, rb = eb, ea, rb, ra
        _slope_strips(g, ea, eb, ra, rb, 0.0, 1.0, rng, "slate", slot="m_roof_clay_b", col=(1.0, 0.98, 0.96), gauge=0.2)
    for sx in (-1, 1):
        ik.board_gable(g, (sx * (lw / 2 + 0.3), F - ld / 2 - 0.4 if sx < 0 else F + ld / 2 + 0.4), (sx * (lw / 2 + 0.3), F + ld / 2 + 0.4 if sx < 0 else F - ld / 2 - 0.4),
                       lz, lz, lzr - 0.1, rng, slot="m_timber_bare", col=ik.TIMBER, out=(sx, 0.0))
    with g.paint("joinery", base=srgb("#3A4A3A"), slots=("m_paint",)):
        for sx in (-1, 1):                     # the gates, standing open
            gx = sx * (lw / 2 - 0.25)
            g.box((gx - 0.03, F - 0.1, 0.12), (gx + 0.03, F + 1.6, 1.35), "m_paint", srgb("#3A4A3A"))
    g.box((-1.3, F - 0.4, 0.0), (1.3, F + 0.4, 0.75), "m_ashlar_trim", jit(DRESS, rng, 0.03), bevel=True)     # the coffin stone
    g.anchor("door", (0.0, F - 1.6, 0.0))
    # the avenue and the cross paths
    tk.lane(g, -1.6, F + 1.4, 1.6, 0.0, rng, slot="m_paving_gravel", col=(0.92, 0.88, 0.8), z=0.03, seed=seed + 1, puddles=1)
    tk.lane(g, -H + 0.5, -9.2, H - 0.5, -7.6, rng, slot="m_paving_gravel", col=(0.92, 0.88, 0.8), z=0.03, seed=seed + 2, puddles=0)
    tk.lane(g, -1.6, 13.0, 1.6, H - 0.5, rng, slot="m_paving_gravel", col=(0.92, 0.88, 0.8), z=0.03, seed=seed + 3, puddles=0)
    tk.lane(g, -H + 0.5, 15.6, H - 0.5, 17.2, rng, slot="m_paving_gravel", col=(0.92, 0.88, 0.8), z=0.03, seed=seed + 4, puddles=0)
    # the chapels: two, either side of a carriage arch under the tower and spire
    _gothic_chapel(g, -11.2, -3.6, 1.0, 12.0, rng, seed=seed + 5)
    _gothic_chapel(g, 3.6, 11.2, 1.0, 12.0, rng, seed=seed + 6)
    tx0, tx1, ty0, ty1 = -2.6, 2.6, 2.6, 7.8
    zt = 12.0
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.25, zt)
    arches = [tsh.opening(k, 2.6, 3.2, 0.0, 2.9, arch="point", rise=2.0, reveal=5.2) for k in (0, 2)]
    tops = [_lancet_opening(tsh, k, 2.6, 0.7, 8.4, 2.2, 0.45, reveal=0.3) for k in range(4)]
    tsh.build(g, ("m_stone_rubble", (1.0, 1.0, 1.0)), zsplit=[6.2], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zt, top_dark=0.05), cell=2.0)
    pt.quoins(g, tsh, corners=(0, 1, 2, 3), z0=0.1, z1=zt - 0.2, col=DRESS)
    pt.band(g, tsh, 6.2, 0.2, 0.1, "m_ashlar_trim", DRESS)
    pt.band(g, tsh, zt - 0.3, 0.3, 0.16, "m_ashlar_trim", DRESS)
    for f in tops:
        g.push(f)
        church.lancet(g, 0.7, 2.2, 0.45, rng, lights=1, depth=0.28, hood=True, louvres=True)
        g.pop()
    for k, f in zip((0, 2), arches):
        g.push(f)
        church.hood_mould(g, [(-1.6 + s, 2.9 + dz) for s, dz in pt.arch_points(3.2, "point", 2.0, n=6)], 0.0, 2.9)
        g.pop()
    g.box((tx0 + 0.3, ty0 - 0.1, -0.1), (tx1 - 0.3, ty1 + 0.1, 0.06), "m_paving", (0.85, 0.83, 0.8))
    # the broach spire, slated, with lucarnes at its foot
    cx, cy = 0.0, (ty0 + ty1) / 2
    spire = [(3.7, 0.0), (2.9, 1.4), (2.2, 3.0), (1.2, 6.0), (0.5, 8.6), (0.0, 10.4)]
    g.lathe(spire, 8, "m_roof_slate_b", (0.9, 0.92, 0.96), center=(cx, cy, zt - 0.05), arc=(22.5, 382.5), cap_ends=False)
    for k in range(4):                              # broaches: the corners of the square tower turning into the octagon
        a = math.radians(45 + 90 * k)
        c = np.array([cx + 2.6 * math.sqrt(2) * math.cos(a), cy + 2.6 * math.sqrt(2) * math.sin(a), zt - 0.05])
        p1 = np.array([cx + 3.4 * math.cos(a - math.radians(22.5)), cy + 3.4 * math.sin(a - math.radians(22.5)), zt - 0.05])
        p2 = np.array([cx + 3.4 * math.cos(a + math.radians(22.5)), cy + 3.4 * math.sin(a + math.radians(22.5)), zt - 0.05])
        top = np.array([cx + 2.2 * math.cos(a), cy + 2.2 * math.sin(a), zt + 2.6])
        g.add([c, p2, top], [(0, 1, 2)], "m_roof_slate_b", (0.86, 0.88, 0.92))
        g.add([c, top, p1], [(0, 1, 2)], "m_roof_slate_b", (0.86, 0.88, 0.92))
    g.lathe([(0.0, 0.0), (0.06, 0.0), (0.04, 1.4), (0.0, 1.45)], 6, "m_iron", ik.IRON, center=(cx, cy, zt + 10.3))
    g.box((cx - 0.02, cy - 0.35, zt + 11.2), (cx + 0.02, cy + 0.35, zt + 11.3), "m_brass", mats.BRASS)
    # low cloister walls joining the tower to the chapels, with a pointed doorway each side
    for sx in (-1, 1):
        a, b = sx * 2.6, sx * 3.6
        g.box((min(a, b), 3.4, -0.1), (max(a, b), 7.0, 3.6), "m_stone_rubble", (1.0, 1.0, 1.0), bevel=True)
        g.box((min(a, b) - 0.05, 3.3, 3.6), (max(a, b) + 0.05, 7.1, 3.8), "m_ashlar_trim", DRESS, bevel=True)
    g.anchor("bell", (cx, cy, 9.5))
    # the lodge by the gate (-X side): a small Gothic cottage with a tall stack, smoke from the superintendent's fire
    lx0, lx1, ly0, ly1 = -H + 0.8, -H + 8.4, F + 1.2, F + 7.4
    lp = rf.ridge_piece(lx0, lx1, ly0, ly1, 3.6, 52.0, "x", (0.0, 0.0), oh=0.0, verge=(0.3, 0.3), verge_kind=("barge", "barge"), sag=0.03, seed=seed + 9)
    lsh = pt.Shell(lx0, ly0, lx1, ly1, -0.25, lp.z_ridge)
    lwins = [lsh.opening(1, s, 1.1, 0.9, 1.6, arch="point", rise=0.45, reveal=0.25) for s in (1.6, 4.6)] + [lsh.opening(0, 2.0, 1.1, 0.9, 1.6, reveal=0.25)]
    ldoor = lsh.opening(0, 5.4, 1.0, 0.0, 2.1, arch="point", rise=0.45, reveal=0.25)
    lsh.build(g, ("m_stone_rubble", (1.0, 1.0, 1.0)), clip=lp.wall_clip(), zsplit=[3.6], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=7.0), cell=2.0)
    pt.quoins(g, lsh, corners=(0, 1, 2, 3), z0=0.1, z1=3.4, col=DRESS)
    tk.course_roof(g, lx0, lx1, ly0, ly1, 3.6, 52.0, rng, slot="m_roof_clay_c", col=(1.0, 0.98, 0.96), oh=0.3, verge=0.3)
    pt.chimney(g, lx0 + 1.0, (ly0 + ly1) / 2, lp.height(lx0 + 1.0, (ly0 + ly1) / 2) - 0.4, lp.z_ridge + 1.2, 0.7, 0.6, "m_brick_red", (0.95, 0.9, 0.88), 2, [lp], rng,
               "chimney_a")
    for f in lwins:
        g.push(f)
        pt.window(g, 1.1, 1.6, rng, kind="casement", panes=(2, 3), col=jit(srgb("#E4DED0"), rng, 0.03), head=None, interior=rng.choice(["curtains", "lace"]))
        g.pop()
    g.push(ldoor)
    pt.door(g, 1.0, 2.1, rng, col=jit(srgb("#2F4A3C"), rng, 0.05), frame_col=jit(srgb("#2F4A3C"), rng, 0.05), planks=True, steps=1)
    g.pop()
    # the graves: rows either side of the avenue and along the cross paths, kept clear of the buildings and paths
    def free(x, y):
        if abs(x) < 2.6 and y < 13.5:
            return False
        if -9.8 < y < -7.0 or 15.0 < y < 17.8:
            return False
        if -12.0 < x < 12.0 and 0.0 < y < 13.0:
            return False
        if x < lx1 + 1.0 and y < ly1 + 1.0:
            return False
        if abs(x) < 3.0 and y < F + 3.0:
            return False
        return abs(x) < H - 1.2 and F + 1.2 < y < H - 1.2
    n_graves = 0
    for y in np.arange(F + 1.8, H - 1.2, 2.3):
        for x in np.arange(-H + 1.6, H - 1.2, 1.25):
            jx, jy = x + rng.uniform(-0.15, 0.15), y + rng.uniform(-0.12, 0.12)
            if not free(jx, jy) or rng.random() < 0.22:
                continue
            q = rng.random()
            n_graves += 1
            if q < 0.07:              # a chest tomb
                c = jit(rng.choice([(0.95, 0.94, 0.9), (0.8, 0.8, 0.78)]), rng, 0.06)
                g.box((jx - 0.5, jy - 0.9, -0.1), (jx + 0.5, jy + 0.9, 0.85), "m_ashlar_trim", c, bevel=True)
                g.box((jx - 0.58, jy - 0.98, 0.85), (jx + 0.58, jy + 0.98, 0.98), "m_ashlar_trim", c, bevel=True)
            elif q < 0.17:            # a kerbed plot with white chippings and a low headstone
                c = jit((0.95, 0.95, 0.93), rng, 0.05)
                g.box((jx - 0.5, jy - 0.95, -0.05), (jx + 0.5, jy + 0.95, 0.14), "m_ashlar_trim", c, bevel=True)
                g.box((jx - 0.4, jy - 0.85, 0.1), (jx + 0.4, jy + 0.85, 0.15), "m_paving_gravel", (1.25, 1.25, 1.22))
                cv.gravestone(g, jx, jy + 0.95, rng, h=rng.uniform(0.55, 0.8))
            else:
                cv.gravestone(g, jx, jy + 0.9, rng)
    for (ox, oy) in ((-5.0, -12.5), (6.5, 20.0)):          # two obelisks of the town's worthies
        c = jit((0.9, 0.9, 0.88), rng, 0.04)
        g.box((ox - 0.7, oy - 0.7, -0.1), (ox + 0.7, oy + 0.7, 0.5), "m_ashlar_trim", c, bevel=True)
        g.box((ox - 0.5, oy - 0.5, 0.5), (ox + 0.5, oy + 0.5, 1.5), "m_ashlar_trim", c, bevel=True)
        g.lathe([(0.42, 0.0), (0.24, 3.6), (0.0, 4.0)], 4, "m_ashlar_trim", c, center=(ox, oy, 1.5), arc=(45.0, 405.0), cap_ends=False)
    print(f"cemetery: {n_graves} graves")
    # where the map plants the trees: yews by the chapels and the gate, limes along the avenue
    trees = [(-4.0, F + 2.0), (4.0, F + 2.0), (-3.4, -14.0), (3.4, -14.0), (-3.4, -3.0), (3.4, -3.0), (-13.5, 14.0), (13.5, 14.0), (-H + 2.5, H - 2.5),
             (H - 2.5, H - 2.5), (H - 2.5, F + 2.5), (-3.4, 20.0), (3.4, 20.0)]
    for i, (x, y) in enumerate(trees):
        g.anchor(f"tree_{i}", (x, y, 0.0))
    return {"main": g, "plants": P, "age": 0.75}


def build_bandstand(seed=1898):
    """park_1890_bandstand_a, 3 x 3 tiles (24 x 24 m), inside a park the map lays out: a cast-iron bandstand of the 1890s.
    An octagon about 8 m across on a stone and brick plinth with steps, eight slender columns with lacy brackets, a
    railing round the stage, and an ogee roof in painted zinc (the colour comes per instance: cream and green, red and
    cream, blue and white), a finial and a lyre vane. Round it a ring of gravel, a ring of bedding, benches facing the
    stage. From above: a coloured octagon in a gravel ring, the park's centre."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    R = 4.2
    zs = 1.2                                       # the stage floor
    n = 8
    rot = 22.5
    ring = lambda r, k: (r * math.cos(math.radians(rot + 45 * k)), r * math.sin(math.radians(rot + 45 * k)))
    # the plinth: brick with a stone cap, steps up on the -Y side
    g.prism([ring(R + 0.3, k) for k in range(n)], -0.2, zs - 0.12, "m_brick_red", (0.95, 0.9, 0.88), bevel=True)
    g.prism([ring(R + 0.42, k) for k in range(n)], zs - 0.12, zs, "m_ashlar_trim", jit(DRESS, rng, 0.02), bevel=True)
    g.prism([ring(R + 0.25, k) for k in range(n)], zs, zs + 0.03, "m_timber_bare", jit(ik.TIMBER, rng, 0.05))
    for i in range(6):
        y = -(R + 0.45) - 0.32 * (i + 1)
        g.box((-1.1, y, -0.1), (1.1, -(R + 0.2), zs - 0.2 * (i + 1)), "m_ashlar_trim", jit(DRESS, rng, 0.03), bevel=True)
    iron = jit(srgb("#2E4A3A"), rng, 0.04)
    cream = jit(srgb("#D8CCAE"), rng, 0.03)
    zt = zs + 3.2
    with g.paint("iron", base=iron, slots=("m_iron",)):
        for k in range(n):
            x, y = ring(R, k)
            g.lathe([(0.0, 0.0), (0.14, 0.0), (0.14, 0.12), (0.07, 0.25), (0.06, 2.9), (0.11, 3.05), (0.14, 3.2), (0.0, 3.2)], 8, "m_iron", iron, center=(x, y, zs))
            # lacy brackets: two curved spandrels toward the neighbours
            for dk in (-1, 1):
                x2, y2 = ring(R, k + dk * 0.5)
                for t in np.linspace(0.15, 0.85, 4):
                    px, py = x + (x2 - x) * t, y + (y2 - y) * t
                    zz = zt - 0.1 - 0.75 * (1 - t) ** 2
                    g.beam((px, py, zt - 0.05), (px, py, zz), 0.02, 0.02, "m_iron", iron)
                g.beam((x, y, zt - 0.85), (x2, y2, zt - 0.05), 0.03, 0.03, "m_iron", iron)
        # the frieze round the top and the railing round the stage
        for k in range(n):
            a, b = ring(R, k), ring(R, k + 1)
            g.beam((a[0], a[1], zt - 0.05), (b[0], b[1], zt - 0.05), 0.14, 0.22, "m_iron", iron, up=Z)
            if k == 6:          # the opening at the steps (between ring points 6 and 7 is the -Y side? keep it open)
                continue
            for zz in (zs + 0.15, zs + 0.95):
                g.beam((a[0], a[1], zz), (b[0], b[1], zz), 0.03, 0.04, "m_iron", iron, up=Z)
            for t in np.linspace(0.08, 0.92, 9):
                px, py = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                g.beam((px, py, zs + 0.15), (px, py, zs + 0.95), 0.014, 0.014, "m_iron", iron)
    # the roof: a painted zinc ogee in eight panels, cream and the colour in alternate panels, a finial and a lyre vane
    prof = [(R + 0.55, 0.0), (R + 0.4, 0.25), (R * 0.82, 0.75), (R * 0.55, 1.6), (R * 0.32, 2.35), (R * 0.2, 2.85), (R * 0.12, 3.1), (0.0, 3.25)]
    for k in range(n):
        with g.paint("canvas" if k % 2 else "trim", base=(cream if k % 2 == 0 else jit(srgb("#7A2E26"), rng, 0.03)), slots=("m_paint",)):
            # one panel: a strip of the surface of revolution between two angles
            a0, a1 = math.radians(rot + 45 * k), math.radians(rot + 45 * (k + 1))
            V, F = [], []
            for i, (r, z) in enumerate(prof):
                V.append((r * math.cos(a0), r * math.sin(a0), zt + 0.06 + z))
                V.append((r * math.cos(a1), r * math.sin(a1), zt + 0.06 + z))
            for i in range(len(prof) - 1):
                F.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
            g.add(V, [f for f in F], "m_paint", cream if k % 2 == 0 else jit(srgb("#7A2E26"), rng, 0.03))
    for k in range(n):                     # rolled seams on the hips
        a = math.radians(rot + 45 * k)
        g.tube([(r * math.cos(a), r * math.sin(a), zt + 0.08 + z) for r, z in prof], 0.035, "m_iron", iron, segs=4)
    g.prism([ring(R + 0.58, k) for k in range(n)], zt - 0.02, zt + 0.12, "m_iron", iron)
    g.add([(*ring(R + 0.5, k), zt + 0.02) for k in reversed(range(n))], [tuple(range(n))], "nosnow_under", (0.75, 0.72, 0.66))   # the boarded ceiling
    ztop = zt + 3.31
    g.lathe([(0.0, 0.0), (0.12, 0.0), (0.16, 0.25), (0.06, 0.45), (0.09, 0.62), (0.03, 0.9), (0.0, 1.2)], 8, "m_brass", mats.BRASS, center=(0, 0, ztop))
    g.tube([(0.0, 0.0, ztop + 1.2), (0.0, 0.0, ztop + 1.9)], 0.015, "m_iron", ik.IRON, segs=4)
    # the music stands and chairs on the stage, waiting for Sunday
    for k in range(7):
        a = math.radians(-60 + 120 * k / 6 + 90)
        x, y = 2.6 * math.cos(a), 2.6 * math.sin(a)
        g.box((x - 0.2, y - 0.2, zs + 0.03), (x + 0.2, y + 0.2, zs + 0.47), "m_paint", (0.1, 0.1, 0.09))
        g.beam((x * 0.8, y * 0.8, zs + 0.03), (x * 0.8, y * 0.8, zs + 1.1), 0.015, 0.015, "m_iron", ik.IRON)
        g.box((x * 0.8 - 0.2, y * 0.8 - 0.02, zs + 1.05), (x * 0.8 + 0.2, y * 0.8 + 0.02, zs + 1.3), "m_iron", ik.IRON)
    # the gravel ring, the bedding ring, benches facing the stage
    gr = [(9.0 * math.cos(2 * math.pi * k / 24), 9.0 * math.sin(2 * math.pi * k / 24)) for k in range(24)]
    gi = [((R + 0.5) * math.cos(2 * math.pi * k / 24), (R + 0.5) * math.sin(2 * math.pi * k / 24)) for k in range(24)]
    V = [(x, y, 0.035) for x, y in gr] + [(x, y, 0.035) for x, y in gi]
    F = [(k, (k + 1) % 24, 24 + (k + 1) % 24, 24 + k) for k in range(24)]
    g.add(V, F, "m_paving_gravel", (0.96, 0.92, 0.84))
    g.add([(x, y, -0.2) for x, y in gr] + [(x, y, 0.035) for x, y in gr], [(k + 24, (k + 1) % 24 + 24, (k + 1) % 24, k) for k in range(24)], "m_paving_gravel",
          (0.85, 0.82, 0.76))
    br0, br1 = 9.0, 9.9
    for k in range(24):
        a0, a1 = 2 * math.pi * k / 24, 2 * math.pi * (k + 1) / 24
        if abs(math.degrees(a0) - 270) < 20 or abs(math.degrees(a1) - 270) < 20:
            continue                       # the path in from the south
        g.add([(br0 * math.cos(a0), br0 * math.sin(a0), 0.06), (br1 * math.cos(a0), br1 * math.sin(a0), 0.06), (br1 * math.cos(a1), br1 * math.sin(a1), 0.06),
               (br0 * math.cos(a1), br0 * math.sin(a1), 0.06)], [(0, 3, 2, 1)], "m_matte", srgb("#3B2F24"))
        bed = (srgb("#B8281E"), srgb("#D9A82A"), srgb("#E6E2D6"), srgb("#7A3A8A"))
        for j in range(10):
            a = a0 + (a1 - a0) * (j + 0.5) / 10
            for rr in (br0 + 0.22, br0 + 0.45, br0 + 0.68):
                x, y = rr * math.cos(a), rr * math.sin(a)
                c = bed[(k + j // 4 + int(rr * 3)) % 4] if rr < br0 + 0.6 else (0.3, 0.42, 0.24)
                g.box((x - 0.09, y - 0.09, 0.06), (x + 0.09, y + 0.09, 0.06 + rng.uniform(0.12, 0.22)), "m_planting", jit(c, rng, 0.08), skip=("z0",))
    tk.lane(g, -1.4, -11.4, 1.4, -9.0, rng, slot="m_paving_gravel", col=(0.96, 0.92, 0.84), z=0.035, seed=seed + 1, puddles=0)
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        if abs(math.degrees(a) - 270) < 30:
            continue
        x, y = 7.6 * math.cos(a), 7.6 * math.sin(a)
        cv.park_bench(g, x, y, math.degrees(a) - 90.0 + 180.0, rng)
    g.anchor("stage", (0.0, 0.0, zs))
    g.anchor("door", (0.0, -(R + 2.4), 0.0))
    return {"main": g, "plants": P, "age": 0.55}


def build_brewery(seed=1882):
    """brewery_1880_a, 4 x 3 tiles (32 x 24 m), at the town's edge or by the works, front (-Y) to the road: a tower brewery
    of the 1880s. A six-storey brewhouse tower of red brick with yellow-brick bands and round-arched windows, a slate
    pyramid roof with a big louvred lantern (steam), the brewer's name painted high on its front; a round chimney of
    32 m; a malt kiln with a pyramid roof and a white cowl; a long single-storey fermenting and cask range with louvred
    ridge vents; a yard of setts behind iron gates, stacked casks and crates. From above: a tower, a chimney, a cowl."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = "m_brick_red", (0.96, 0.92, 0.9)
    band_slot, band_col = "m_brick_yellow", (1.0, 0.98, 0.95)
    soot = cv.soot(z_top=22.0, top_dark=0.18)
    # ---------------------------------------------------------------- the brewhouse tower
    tx0, tx1, ty0, ty1 = -6.4, 3.6, -3.6, 6.4
    ze = 19.6
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.25, ze)
    t_ops = []
    floors = [0.0, 4.2, 7.4, 10.4, 13.4, 16.4]
    for k in range(4):
        L = tsh.wall_len(k)
        for s in ((L * 0.25, L * 0.5, L * 0.75) if k == 0 else (L * 0.3, L * 0.7)):
            for i, zf in enumerate(floors):
                if k == 0 and i == 0 and abs(s - L * 0.5) < 0.1:
                    continue
                h = 2.6 if i == 0 else 1.9
                t_ops.append((tsh.opening(k, s, 1.2, zf + 0.9, h, arch="round", rise=0.6, reveal=0.32), 1.2, h, 0.6))
    t_door = tsh.opening(0, (tx1 - tx0) * 0.5, 2.6, 0.0, 3.0, arch="seg", rise=0.4, reveal=0.4)
    tsh.build(g, (brick, bt), zsplit=floors[1:], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    for zf in floors[1:]:
        pt.band(g, tsh, zf - 0.32, 0.32, 0.03, band_slot, band_col, bevel=False)
    pt.band(g, tsh, ze - 0.45, 0.45, 0.24, "m_ashlar_trim", DRESS)
    pt.quoins(g, tsh, corners=(0, 1, 2, 3), z0=0.2, z1=ze - 0.5, col=srgb("#D6BE8C"))
    tcx, tcy = (tx0 + tx1) / 2, (ty0 + ty1) / 2
    cv.pyramid_cap(g, tcx, tcy, ze, (tx1 - tx0) / 2 + 0.35, 3.6, "m_roof_slate_b", (0.95, 0.96, 1.0), concave=0.0)
    # the lantern: louvred on all sides, its own small pyramid roof, steam rising from it (anchor)
    lw = 1.9
    zl = ze + 2.6
    g.box((tcx - lw, tcy - lw, zl - 0.6), (tcx + lw, tcy + lw, zl), "m_timber", jit(ik.TAR, rng, 0.05))
    for k in range(6):
        zz = zl + 0.12 + k * 0.28
        for (ax, ay, bx, by, nx_, ny_) in ((-1, -1, 1, -1, 0, -1), (1, -1, 1, 1, 1, 0), (1, 1, -1, 1, 0, 1), (-1, 1, -1, -1, -1, 0)):
            g.beam((tcx + ax * lw, tcy + ay * lw, zz), (tcx + bx * lw, tcy + by * lw, zz), 0.03, 0.2, "m_paint", jit(srgb("#E2DCCC"), rng, 0.03), up=(nx_ * 0.6, ny_ * 0.6, 0.8))
    g.box((tcx - lw + 0.08, tcy - lw + 0.08, zl), (tcx + lw - 0.08, tcy + lw - 0.08, zl + 1.75), "nosnow_interior", mats.DARK)
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((tcx + sx * lw - 0.07, tcy + sy * lw - 0.07, zl), (tcx + sx * lw + 0.07, tcy + sy * lw + 0.07, zl + 1.8), "m_paint", jit(srgb("#E2DCCC"), rng, 0.03))
    cv.pyramid_cap(g, tcx, tcy, zl + 1.8, lw + 0.3, 1.6, "m_roof_slate_b", (0.92, 0.93, 0.97), concave=0.0)
    g.lathe([(0.0, 0.0), (0.05, 0.0), (0.03, 1.0), (0.0, 1.05)], 6, "m_iron", ik.IRON, center=(tcx, tcy, zl + 3.4))
    g.anchor("steam_a", (tcx, tcy, zl + 1.0))
    # the brewer's name painted high on the tower's front (2d's lettering), and a hoist beam with a cask on the chain
    try:
        import civic_signs
        civic_signs.board(g, "civic_1890", 8, tcx, ty0 - 0.012, floors[4] - 0.6, 1.05, w=min(1.05 * 8.0, tx1 - tx0 - 0.6))
    except Exception:  # noqa: BLE001
        pass
    for f, w, h, rise in t_ops:
        g.push(f)
        ik.arched_window(g, w, h, rise, rng, nx=2, nz=2, col=jit(srgb("#2A2C2B"), rng, 0.06), broken=0.04, head=None, interior=0.3)
        g.pop()
    g.push(t_door)
    pt.door(g, 2.6, 3.0, rng, col=jit(srgb("#2E4A3A"), rng, 0.05), frame_col=jit(srgb("#2E4A3A"), rng, 0.05), planks=True, steps=0, with_steps=False, worn=0.6)
    g.pop()
    g.anchor("door", (tcx, ty0 - 1.0, 0.0))
    # ---------------------------------------------------------------- the chimney behind the tower
    ik.round_chimney(g, 9.6, 7.8, 0.0, 32.0, 1.05, 0.7, rng, name="chimney_a", plinth=3.2)
    # ---------------------------------------------------------------- the malt kiln on the -X side: square, pyramid roof, white cowl
    kx0, kx1, ky0, ky1 = -14.6, -7.4, -0.6, 6.6
    kz = 8.6
    ksh = pt.Shell(kx0, ky0, kx1, ky1, -0.25, kz)
    k_ops = [ksh.opening(0, 3.6, 1.0, zz, 1.4, arch="seg", rise=0.18, reveal=0.3) for zz in (1.2, 5.0)] + [ksh.opening(3, 3.6, 1.0, 5.0, 1.4, arch="seg", rise=0.18, reveal=0.3)]
    ksh.build(g, (brick, tuple(c * 0.94 for c in bt)), zsplit=[4.2], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    pt.band(g, ksh, 4.0, 0.3, 0.03, band_slot, band_col, bevel=False)
    kcx, kcy = (kx0 + kx1) / 2, (ky0 + ky1) / 2
    cv.pyramid_cap(g, kcx, kcy, kz, (kx1 - kx0) / 2 + 0.3, 5.2, "m_roof_slate_b", (0.95, 0.96, 1.0), concave=0.15)
    zc = kz + 4.1
    white = jit(srgb("#E8E4DA"), rng, 0.03)
    with g.paint("joinery", base=white, slots=("m_paint",)):
        g.box((kcx - 0.75, kcy - 0.75, zc), (kcx + 0.75, kcy + 0.75, zc + 1.3), "m_paint", white, bevel=True)
        g.lathe([(0.0, 0.0), (0.95, 0.0), (0.95, 0.9), (0.6, 1.6), (0.0, 1.9)], 10, "m_paint", white, center=(kcx, kcy, zc + 1.3), arc=(0.0, 300.0))
        g.box((kcx - 0.04, kcy - 1.7, zc + 2.2), (kcx + 0.04, kcy + 0.1, zc + 2.55), "m_paint", white)
    g.lathe([(0.0, 0.0), (0.04, 0.0), (0.03, 0.6), (0.0, 0.62)], 6, "m_iron", ik.IRON, center=(kcx, kcy, zc + 3.2))
    for f in k_ops:
        g.push(f)
        ik.arched_window(g, 1.0, 1.4, 0.18, rng, nx=2, nz=2, col=jit(srgb("#2A2C2B"), rng, 0.06), broken=0.1, head="brick", brick_slot=brick, interior=0.3)
        g.pop()
    g.anchor("smoke_kiln", (kcx, kcy, zc + 1.8))
    # ---------------------------------------------------------------- the fermenting and cask range on the +X side
    rx0, rx1, ry0, ry1, rz = 4.4, 14.8, -5.4, 4.4, 5.6
    rp = rf.ridge_piece(rx0, rx1, ry0, ry1, rz, 32.0, "y", (0.0, 0.0), oh=0.0, verge=(0.2, 0.2), verge_kind=("plain", "plain"), sag=0.03, seed=seed + 3)
    rsh = pt.Shell(rx0, ry0, rx1, ry1, -0.25, rp.z_ridge)
    r_ops = [rsh.opening(0, s, 1.4, 1.4, 2.4, arch="seg", rise=0.3, reveal=0.3) for s in (2.2, 8.2)] + [rsh.opening(1, s, 1.4, 1.4, 2.4, arch="seg", rise=0.3, reveal=0.3)
                                                                                                         for s in (2.0, 5.0, 8.0)]
    r_door = rsh.opening(0, 5.2, 2.6, 0.0, 3.0, arch="seg", rise=0.35, reveal=0.35)
    rsh.build(g, (brick, tuple(c * 0.92 for c in bt)), clip=rp.wall_clip(), zsplit=[rz], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    tk.course_roof_y(g, rx0, rx1, ry0, ry1, rz, 32.0, rng, slot="m_roof_clay_pantile", col=(0.95, 0.92, 0.9), oh=0.3, verge=0.2)
    rcx = (rx0 + rx1) / 2
    zr = rp.z_ridge
    g.box((rcx - 0.6, ry0 + 1.0, zr - 0.2), (rcx + 0.6, ry1 - 1.0, zr + 0.8), "m_timber", jit(ik.TAR, rng, 0.05))
    for k in range(3):
        zz = zr + 0.05 + k * 0.25
        for sx in (-1, 1):
            g.beam((rcx + sx * 0.62, ry0 + 1.0, zz), (rcx + sx * 0.62, ry1 - 1.0, zz), 0.03, 0.18, "m_paint", jit(srgb("#E2DCCC"), rng, 0.03), up=(sx * 0.6, 0, 0.8))
    for sx in (-1, 1):
        ea, eb = (rcx + sx * 0.95, ry0 + 0.8, zr + 0.75), (rcx + sx * 0.95, ry1 - 0.8, zr + 0.75)
        ra, rb = (rcx, ry0 + 0.8, zr + 1.15), (rcx, ry1 - 0.8, zr + 1.15)
        if sx < 0:
            ea, eb, ra, rb = eb, ea, rb, ra
        _slope_strips(g, ea, eb, ra, rb, 0.0, 1.0, rng, "slate", col=(0.9, 0.92, 0.96))
    g.anchor("steam_b", (rcx, (ry0 + ry1) / 2, zr + 0.8))
    for f in r_ops:
        g.push(f)
        ik.arched_window(g, 1.4, 2.4, 0.3, rng, nx=3, nz=4, col=jit(srgb("#2A2C2B"), rng, 0.06), broken=0.05, head="brick", brick_slot=brick, interior=0.3)
        g.pop()
    g.push(r_door)
    pt.door(g, 2.6, 3.0, rng, col=jit(srgb("#5A2E22"), rng, 0.05), frame_col=jit(srgb("#5A2E22"), rng, 0.05), planks=True, steps=0, with_steps=False, worn=0.6)
    g.pop()
    # ---------------------------------------------------------------- the yard: setts, a wall with iron gates to the road, casks
    tk.lane(g, -15.4, -11.4, 15.4, -5.4, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 5, puddles=3)
    tk.lane(g, -15.4, -5.4, tx0, -0.6, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 6, puddles=1)
    pt.low_wall(g, (-15.3, -11.2), (15.3, -11.2), rng, h=2.0, th=0.35, slot=brick, col=tuple(c * 0.92 for c in bt), coping=ik.STONE_GREY, gate=(13.2, 17.6), piers=True,
                pier_h=2.6)
    gcol = jit(srgb("#2E3A30"), rng, 0.05)
    with g.paint("iron", base=gcol, slots=("m_iron",)):
        for sx in (-1, 1):                 # the gates, folded back inside the wall
            gx = sx * 2.1
            for k in range(10):
                yy = -11.0 + k * 0.2
                g.box((gx - 0.012, yy - 0.012, 0.1), (gx + 0.012, yy + 0.012, 2.2), "m_iron", gcol)
            for zz in (0.3, 1.2, 2.1):
                g.box((gx - 0.02, -11.0, zz), (gx + 0.02, -9.2, zz + 0.05), "m_iron", gcol)
    import more
    for k in range(14):                    # casks stacked on their sides in the yard and stood on end by the doors
        if k < 8:
            row, col_ = divmod(k, 4)
            x, y = -12.6 + col_ * 0.7, -8.6 + row * 0.62
            g.push(vg.translate(x, y, 0.35) @ vg.frame((0, 0, 0), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
            more.barrel(g, 0.0, 0.0, rng, h=0.82, r=0.3)
            g.pop()
        else:
            x, y = rng.uniform(5.0, 13.5), rng.uniform(-8.8, -6.2)
            g.push(vg.translate(x, y, 0.05))
            more.barrel(g, 0.0, 0.0, rng, h=0.8, r=0.28)
            g.pop()
    for k in range(3):
        more.crate(g, -3.0 + (k % 3) * 0.6, -6.4, 0.05, rng, w=0.55, d=0.38, h=0.3, rz=rng.uniform(-8, 8))
    return {"main": g, "plants": P, "age": 0.8}


def _cr2(u, v):
    return float(u[0] * v[1] - u[1] * v[0])


def build_football_ground(seed=1906):
    """ground_1910_football_a, 13 x 9 tiles (104 x 72 m), at the town's edge, front (-Y) to the road: a town football
    ground of about 1906. A pitch of 92 x 54 m mown in stripes with white lines and goals with nets; along the -Y side the
    main stand, a long timber and corrugated-iron stand with seats on a rake, a pitched roof on iron columns and a gable
    in the middle facing the pitch with the club's clock; its back of brick to the road with turnstile doors; cinder banks
    of terracing with timber steps and crush barriers round the other three sides behind a white picket rail. From above:
    a striped green rectangle with white lines, a long roof along one side: unmistakable."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    PX, PY0, PY1 = 44.0, -22.4, 28.0        # the pitch: x in +-44, y from PY0 to PY1 (50 m)
    pcy = (PY0 + PY1) / 2
    # the grass: mown stripes across the pitch, a worn goalmouth, the surround a duller green
    n = 14
    for i in range(n):
        x0 = -PX - 2.0 + (2 * PX + 4.0) * i / n
        x1 = -PX - 2.0 + (2 * PX + 4.0) * (i + 1) / n
        c = (1.06, 1.1, 1.0) if i % 2 == 0 else (0.8, 0.86, 0.8)
        g.quad((x0, PY0 - 2.0, 0.04), (x1, PY0 - 2.0, 0.04), (x1, PY1 + 2.0, 0.04), (x0, PY1 + 2.0, 0.04), "m_lawn", c, uvoff=(rng.uniform(0, 3), 0))
    for sx in (-1, 1):                      # bare earth in the goalmouths
        g.add([(sx * (PX - 0.3), pcy - 6.0, 0.045), (sx * (PX - 9.0), pcy - 3.5, 0.045), (sx * (PX - 9.0), pcy + 3.5, 0.045), (sx * (PX - 0.3), pcy + 6.0, 0.045)],
              [(0, 1, 2, 3) if sx > 0 else (3, 2, 1, 0)], "m_review_lane", (1.0, 0.88, 0.72))
    # white lines
    W = 0.12
    zl = 0.05
    white = (1.6, 1.6, 1.55)

    def line(a, b):
        a, b = np.array(a, float), np.array(b, float)
        t = (b - a) / np.linalg.norm(b - a)
        nn = np.array([-t[1], t[0]]) * W / 2
        g.add([(*(a - nn), zl), (*(b - nn), zl), (*(b + nn), zl), (*(a + nn), zl)], [(0, 1, 2, 3)], "m_matte", white)

    def circle(cx, cy, r, a0=0.0, a1=360.0, k=40):
        pts = [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / k)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / k))) for i in range(k + 1)]
        for p, q in zip(pts[:-1], pts[1:]):
            line(p, q)
    line((-PX, PY0), (PX, PY0))
    line((PX, PY0), (PX, PY1))
    line((PX, PY1), (-PX, PY1))
    line((-PX, PY1), (-PX, PY0))
    line((0.0, PY0), (0.0, PY1))
    circle(0.0, pcy, 9.15)
    for sx in (-1, 1):
        xg = sx * PX
        line((xg, pcy - 20.15), (xg - sx * 16.5, pcy - 20.15))
        line((xg - sx * 16.5, pcy - 20.15), (xg - sx * 16.5, pcy + 20.15))
        line((xg - sx * 16.5, pcy + 20.15), (xg, pcy + 20.15))
        line((xg, pcy - 9.15), (xg - sx * 5.5, pcy - 9.15))
        line((xg - sx * 5.5, pcy - 9.15), (xg - sx * 5.5, pcy + 9.15))
        line((xg - sx * 5.5, pcy + 9.15), (xg, pcy + 9.15))
        circle(xg - sx * 11.0, pcy, 9.15, (127.0 if sx > 0 else -53.0), (233.0 if sx > 0 else 53.0), 16)
        # the goal: white posts and bar, a grey net sloping back
        for sy in (-1, 1):
            g.box((xg - 0.06, pcy + sy * 3.66 - 0.06, 0.0), (xg + 0.06, pcy + sy * 3.66 + 0.06, 2.44), "m_paint", white)
        g.box((xg - 0.06, pcy - 3.72, 2.38), (xg + 0.06, pcy + 3.72, 2.5), "m_paint", white)
        back = xg + sx * 2.0
        g.add([(xg, pcy - 3.66, 2.44), (xg, pcy + 3.66, 2.44), (back, pcy + 3.66, 0.0), (back, pcy - 3.66, 0.0)], [(0, 1, 2, 3) if sx < 0 else (3, 2, 1, 0)], "m_matte",
              (0.3, 0.3, 0.29))
        for sy in (-1, 1):
            g.add([(xg, pcy + sy * 3.66, 2.44), (xg, pcy + sy * 3.66, 0.0), (back, pcy + sy * 3.66, 0.0)], [(0, 1, 2) if sx * sy > 0 else (2, 1, 0)], "m_matte", (0.3, 0.3, 0.29))
        for sy in (-1, 1):                   # corner flags
            g.tube([(xg, sy * 0 + (PY0 if sy < 0 else PY1), 0.0), (xg, (PY0 if sy < 0 else PY1), 1.5)], 0.02, "m_paint", white, segs=4)
            g.add([(xg, (PY0 if sy < 0 else PY1), 1.5), (xg - sx * 0.45, (PY0 if sy < 0 else PY1), 1.35), (xg, (PY0 if sy < 0 else PY1), 1.2)], [(0, 1, 2)], "m_matte",
                  srgb("#C8342A"))
    # the picket rail round the pitch
    rail_c = jit(srgb("#E6E2D6"), rng, 0.03)
    with g.paint("joinery", base=rail_c, slots=("m_paint",)):
        for (a, b) in (((-PX - 3.0, PY1 + 3.0), (PX + 3.0, PY1 + 3.0)), ((PX + 3.0, PY1 + 3.0), (PX + 3.0, PY0 - 3.0)), ((-PX - 3.0, PY0 - 3.0), (-PX - 3.0, PY1 + 3.0))):
            a3, b3 = np.array([a[0], a[1], 0.0]), np.array([b[0], b[1], 0.0])
            for zz in (0.5, 0.95):
                g.beam(a3 + Z * zz, b3 + Z * zz, 0.05, 0.08, "m_paint", rail_c, up=Z)
            L = np.linalg.norm(b3 - a3)
            for i in range(int(L / 2.5) + 1):
                p = a3 + (b3 - a3) * (i * 2.5 / L)
                g.beam(p, p + Z * 1.0, 0.08, 0.08, "m_paint", rail_c)
    # the terraces: cinder banks with timber step edges and crush barriers on three sides
    def terrace(a, b, depth, steps, out):
        a, b, out = np.array(a, float), np.array(b, float), np.array(out, float)
        for i in range(steps):
            d0, d1 = depth * i / steps, depth * (i + 1) / steps
            z0, z1 = 0.32 * i, 0.32 * (i + 1)
            p0, p1 = a + out * d0, b + out * d0
            q0, q1 = a + out * d1, b + out * d1
            g.add([(*p0, z1), (*p1, z1), (*q1, z1), (*q0, z1)], [(0, 1, 2, 3) if _cr2(b - a, out) > 0 else (3, 2, 1, 0)], "m_paving_cinder", (0.9, 0.88, 0.85))
            g.add([(*p0, z0), (*p1, z0), (*p1, z1), (*p0, z1)], [(0, 1, 2, 3) if _cr2(b - a, out) < 0 else (3, 2, 1, 0)], "m_timber_bare", jit(ik.TIMBER, rng, 0.05))
            if i % 3 == 2:
                L = np.linalg.norm(b - a)
                t = (b - a) / L
                for s in np.arange(2.0, L - 1.0, 9.0):
                    c0 = a + t * s + out * (d0 + 0.3)
                    c1 = a + t * (s + 6.0) + out * (d0 + 0.3)
                    g.beam((*c0, z1 + 1.05), (*c1, z1 + 1.05), 0.06, 0.06, "m_iron", ik.IRON, up=Z)
                    for c in (c0, c1):
                        g.beam((*c, z1), (*c, z1 + 1.05), 0.05, 0.05, "m_iron", ik.IRON)
        e = np.array([out[0], out[1]]) * depth
        z = 0.32 * steps
        g.add([(*(a + e), z), (*(b + e), z), (*(b + e), -0.2), (*(a + e), -0.2)], [(0, 1, 2, 3) if _cr2(b - a, out) < 0 else (3, 2, 1, 0)], "m_review_grass",
              (0.9, 0.92, 0.88))
    terrace((-PX - 3.6, PY1 + 3.6), (PX + 3.6, PY1 + 3.6), 3.5, 9, (0.0, 1.0))
    terrace((PX + 3.6, PY0 - 2.0), (PX + 3.6, PY1 + 3.6), 3.5, 9, (1.0, 0.0))
    terrace((-PX - 3.6, PY1 + 3.6), (-PX - 3.6, PY0 - 2.0), 3.5, 9, (-1.0, 0.0))
    # the main stand along -Y
    sx0, sx1 = -28.0, 28.0
    sy0, sy1 = -35.2, PY0 - 3.4              # back wall at sy0, front edge toward the pitch at sy1
    zb = 6.4                                  # top of the back wall
    zf = 4.6                                  # the roof's front edge (eaves over the pitch side)
    brick, bt = "m_brick_red", (0.94, 0.9, 0.88)
    bsh = pt.Shell(sx0, sy0, sx1, sy0 + 0.4, -0.25, zb)
    turn = [bsh.opening(0, s, 1.0, 0.0, 2.2, reveal=0.25) for s in (6.0, 14.0, 42.0, 50.0)]
    office = [bsh.opening(0, s, 1.2, 3.4, 1.4, reveal=0.25) for s in (20.0, 24.0, 32.0, 36.0)]
    bsh.build(g, (brick, bt), walls=(0, 1, 3), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zb), cell=2.0)
    pt.band(g, bsh, zb - 0.25, 0.25, 0.1, "m_ashlar_trim", DRESS, walls=(0,))
    for f in turn:
        g.push(f)
        pt.door(g, 1.0, 2.2, rng, col=jit(srgb("#2E3A55"), rng, 0.05), frame_col=jit(srgb("#2E3A55"), rng, 0.05), planks=True, steps=0, with_steps=False, worn=0.5)
        g.pop()
    for f in office:
        g.push(f)
        pt.window(g, 1.2, 1.4, rng, kind="sash", panes=(2, 2), col=mats.WHITE, head="stone")
        g.pop()
    # the seating: a timber rake from the back wall down to a paddock wall at the front
    nrows = 12
    for i in range(nrows):
        y0r = sy0 + 0.6 + i * (sy1 - sy0 - 2.6) / nrows
        y1r = y0r + (sy1 - sy0 - 2.6) / nrows
        zz = 4.4 - i * 0.32
        g.box((sx0 + 0.3, y0r, zz - 0.32), (sx1 - 0.3, y1r, zz), "m_timber_bare", jit(ik.TIMBER, rng, 0.04))
        g.box((sx0 + 0.3, y0r + 0.1, zz), (sx1 - 0.3, y0r + 0.38, zz + 0.42), "m_paint", jit(srgb("#7A2A24"), rng, 0.05))
    g.box((sx0, sy1 - 2.1, -0.1), (sx1, sy1 - 1.9, 1.1), brick, bt)          # the paddock wall
    g.box((sx0, sy0 + 0.4, -0.1), (sx0 + 0.3, sy1 - 1.9, zb), brick, bt)
    g.box((sx1 - 0.3, sy0 + 0.4, -0.1), (sx1, sy1 - 1.9, zb), brick, bt)
    # columns and the roof: corrugated iron falling from the back to the front, a central gable facing the pitch
    for x in np.arange(sx0 + 4.0, sx1 - 3.9, 8.0):
        g.box((x - 0.1, sy1 - 2.4, 1.0), (x + 0.1, sy1 - 2.2, zf), "m_iron", jit(srgb("#2E4A3A"), rng, 0.05))
    roof_c = (0.82, 0.8, 0.78)
    ik.corrugated(g, (sx0 - 0.4, sy1 - 1.4, zf), (sx0 - 0.4, sy0 - 0.3, zb + 1.2), (sx1 + 0.4, sy0 - 0.3, zb + 1.2), col=roof_c)
    g.add([(sx0 - 0.4, sy1 - 1.4, zf - 0.05), (sx1 + 0.4, sy1 - 1.4, zf - 0.05), (sx1 + 0.4, sy0 - 0.3, zb + 1.15), (sx0 - 0.4, sy0 - 0.3, zb + 1.15)], [(0, 1, 2, 3)],
          "nosnow_under", (0.35, 0.33, 0.3))
    fascia = jit(srgb("#2E4A3A"), rng, 0.04)
    with g.paint("ironwork_ind", base=fascia, slots=("m_paint",)):
        g.box((sx0 - 0.4, sy1 - 1.5, zf - 0.6), (sx1 + 0.4, sy1 - 1.4, zf + 0.05), "m_paint", fascia)
        # the gable in the middle: a pediment of boards with the club's clock
        gx0, gx1 = -5.0, 5.0
        zg = zf + 3.4
        g.add([(gx0, sy1 - 1.45, zf), (gx1, sy1 - 1.45, zf), (0.0, sy1 - 1.45, zg)], [(0, 1, 2)], "m_paint", fascia)
    for sx in (-1, 1):                         # the gable's roof running back into the main roof
        ea, eb = (sx * 5.4, sy1 - 1.6, zf - 0.05), (sx * 5.4, sy1 - 7.5, zf + 1.4)
        ra, rb = (0.0, sy1 - 1.6, zf + 3.5), (0.0, sy1 - 7.5, zf + 3.5)
        if sx > 0:
            ea, eb, ra, rb = eb, ea, rb, ra
        _slope_strips(g, ea, eb, ra, rb, 0.0, 1.0, rng, "slate", slot="m_corrugated", col=roof_c, gauge=0.6)
    g.push(vg.translate(0.0, sy1 - 1.5, 0.0))
    cv.clock_face(g, 0.0, 0.0, zf + 1.4, 0.55, rng)
    g.pop()
    cv.flag(g, (0.0, sy1 - 1.6, zg), 3.5, rng, col=jit(srgb("#2A4A8A"), rng, 0.04))
    tk.lane(g, -51.3, -35.3, 51.3, sy0 - 0.05, rng, slot="m_paving_cinder", col=(0.9, 0.88, 0.85), z=0.04, seed=seed + 1, puddles=2)
    g.anchor("door", (6.0 + sx0, sy0 - 0.8, 0.0))
    return {"main": g, "plants": P, "age": 0.65}


def _canted_bay(g, sh, wall, s, z0, z1, rng, w=2.6, d=0.8, brick=("m_brick_red", (1.0, 1.0, 1.0)), sash=None, floors=2, fz=None, roof="lead"):
    """A canted bay on wall k centred at s: three faces of sash windows on one or two floors, stone mullions, a lead or slate
    roof. Built in the wall's frame (x along the wall, -y out of it)."""
    sash = sash or mats.WHITE
    g.push(sh.frame(wall, s, 0.0))
    pts = [(-w / 2, 0.0), (-w / 2 + d * 0.8, -d), (w / 2 - d * 0.8, -d), (w / 2, 0.0)]
    zs = [z0] + (fz or []) + [z1]
    for (a, b) in zip(pts[:-1], pts[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        fr = vg.frame((a[0], a[1], 0.0), (b[0] - a[0], b[1] - a[1], 0.0), None)
        g.push(fr)
        g.box((0.0, -0.02, -0.2), (L, 0.3, z0 + 0.8), brick[0], brick[1])
        for (za, zb) in zip(zs[:-1], zs[1:]):
            g.push(vg.translate(L / 2, 0.0, za + 0.8))
            pt.window(g, L - 0.24, zb - za - 1.4, rng, kind="sash", panes=(1, 2), col=sash, head=None, with_sill=True, interior=rng.choice(["curtains", "lace", None]))
            g.pop()
            g.box((0.0, -0.06, zb - 0.6), (L, 0.3, zb), brick[0], brick[1])
            g.box((-0.02, -0.1, zb - 0.62), (L + 0.02, 0.3, zb - 0.5), "m_ashlar_trim", DRESS)
        for x in (0.0, L):
            g.box((x - 0.12, -0.06, z0 + 0.8), (x + 0.12, 0.3, z1), "m_ashlar_trim", DRESS)
        g.pop()
    top = [(p[0], p[1]) for p in pts]
    if roof == "lead":
        g.prism([(-w / 2 - 0.1, 0.1)] + [(p[0] * 1.03, p[1] - 0.12) for p in top[1:3]] + [(w / 2 + 0.1, 0.1)], z1, z1 + 0.25, "m_ashlar_trim", DRESS)
        g.add([(-w / 2, 0.05, z1 + 0.25), (w / 2, 0.05, z1 + 0.25), (top[2][0], top[2][1], z1 + 0.25), (top[1][0], top[1][1], z1 + 0.25)], [(3, 2, 1, 0)], "m_matte", cv.LEAD)
    g.pop()


def build_villa(seed=1872):
    """house_1880_villa_a, 2 x 2 tiles (16 x 16 m), on the better side of town: a detached villa of about 1872 in
    polychrome brick. Two storeys and an attic, a steep gable to the street with fretted bargeboards, a canted bay through
    both floors under it, a slim three-storey tower with a pyramid roof and iron cresting at the corner, a gabled porch, a
    glass conservatory at the side, tall stacks, a front garden behind a dwarf wall with iron railings and gate piers, a
    gravel drive. From above: a busy slate roofscape with a tower and a glass roof among trees' places."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = rng.choice([("m_brick_polychrome", (1.0, 1.0, 1.0)), ("m_brick_yellow", (1.0, 0.98, 0.95)), ("m_brick_red", (0.98, 0.95, 0.93))])
    x0, x1, y0, y1 = -4.0, 5.4, -2.6, 5.8
    ze, pitch = 6.6, 48.0
    main = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "x", (1.0, 1.0), oh=0.4, verge=(0.0, 0.0), verge_kind=(None, None), hip_pitch=55.0, sag=0.0, seed=seed)
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    L0 = x1 - x0
    ops = [("sash", sh.opening(0, s, 1.1, zz, 2.0 if zz < 2 else 1.7, reveal=0.24)) for s in (6.8,) for zz in (1.0, 4.1)]
    ops += [("sash", sh.opening(k, s, 1.1, zz, 1.9, reveal=0.24)) for k in (1, 2, 3) for s in (2.2, 5.8) for zz in (1.0, 4.1) if not (k == 3 and s == 5.8 and zz < 2)]
    pdoor = sh.opening(0, 4.6, 1.1, 0.0, 2.4, reveal=0.3)
    soot = cv.soot(z_top=ze + 4.0, top_dark=0.08)
    sh.build(g, (brick, bt), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    for z in (0.0, 3.6, ze - 0.3):
        pt.band(g, sh, z, 0.3 if z else 0.5, 0.08, "m_ashlar_trim", DRESS)
    cv.hipped_roof(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=0.4)
    zr = ze + (y1 - y0) / 2 * math.tan(math.radians(pitch))
    # the street gable: a cross wing to -Y with fretted bargeboards and the bay through both floors
    gx0, gx1 = x0 + 0.2, x0 + 4.2
    gp = rf.ridge_piece(gx0, gx1, y0 - 1.0, y0 + 2.0, ze, 55.0, "y", (0.0, 0.0), oh=0.35, verge=(0.4, 0.0), verge_kind=("barge", None), sag=0.0, seed=seed + 1)
    gsh = pt.Shell(gx0, y0 - 1.0, gx1, y0 + 0.2, -0.25, gp.z_ridge)
    gw = gsh.opening(0, 2.0, 0.9, ze + 0.6, 1.4, arch="round", rise=0.45, reveal=0.24)
    gsh.build(g, (brick, bt), clip=gp.wall_clip(), walls=(0, 1, 3), zsplit=[ze], uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    tk.course_roof_y(g, gx0, gx1, y0 - 1.0, y0 + 2.4, ze, 55.0, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=0.35, verge=0.4)
    gcx = (gx0 + gx1) / 2
    bcol = jit(srgb("#E3D9C0"), rng, 0.04)
    with g.paint("joinery", base=bcol, slots=("m_paint",)):
        for sx in (-1, 1):
            a = np.array([gcx + sx * (2.0 + 0.62), y0 - 1.4, ze - 0.45])
            b = np.array([gcx, y0 - 1.4, gp.z_ridge + 0.35])
            g.beam(a, b, 0.3, 0.04, "m_paint", bcol, up=(0, -1, 0))
            for k in range(1, 8):           # the fretwork: little pendants under the board
                p = a + (b - a) * k / 8
                g.box((p[0] - 0.03, p[1] - 0.02, p[2] - 0.35), (p[0] + 0.03, p[1] + 0.02, p[2] - 0.1), "m_paint", bcol)
        g.lathe([(0.0, 0.0), (0.06, 0.0), (0.04, 0.9), (0.0, 1.0)], 6, "m_paint", bcol, center=(gcx, y0 - 1.4, gp.z_ridge + 0.2))
    _canted_bay(g, gsh, 0, 2.0, 0.0, ze - 0.1, rng, w=2.8, d=0.85, brick=(brick, bt), fz=[3.4])
    g.push(gw)
    cv.arched_sash(g, 0.9, 1.4, 0.45, rng, panes=(1, 2), keystone=False)
    g.pop()
    # the corner tower (+X/-Y): slim, three storeys, a steep pyramid roof with cresting
    tx0, ty0, tw = x1 - 2.8, y0 - 0.6, 2.8
    tsh = pt.Shell(tx0, ty0, tx0 + tw, ty0 + tw, -0.25, ze + 3.4)
    tops = [tsh.opening(k, tw / 2, 0.8, ze + 1.0, 1.6, arch="round", rise=0.4, reveal=0.22) for k in (0, 1)]
    tsh.build(g, (brick, bt), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0, zsplit=[ze])
    pt.band(g, tsh, ze - 0.3, 0.3, 0.08, "m_ashlar_trim", DRESS)
    pt.band(g, tsh, ze + 3.1, 0.3, 0.14, "m_ashlar_trim", DRESS)
    cv.pyramid_cap(g, tx0 + tw / 2, ty0 + tw / 2, ze + 3.4, tw / 2 + 0.3, 4.2, "m_roof_slate_b", (0.92, 0.93, 0.97), concave=0.3)
    with g.paint("iron", base=IRON_GREEN, slots=("m_iron",)):
        g.lathe([(0.0, 0.0), (0.05, 0.0), (0.03, 1.2), (0.0, 1.25)], 6, "m_iron", IRON_GREEN, center=(tx0 + tw / 2, ty0 + tw / 2, ze + 7.5))
    for f in tops:
        g.push(f)
        cv.arched_sash(g, 0.8, 1.6, 0.4, rng, panes=(1, 2), keystone=False)
        g.pop()
    # the porch: stone columns, a little gable
    g.push(pdoor)
    pt.door(g, 1.1, 2.4, rng, col=jit(rng.choice([srgb("#2F4A3C"), srgb("#5E1F1F"), srgb("#1E2A44")]), rng, 0.05), frame_col=mats.WHITE, panels=4, fanlight=0.0, steps=2)
    g.pop()
    px = x0 + 4.6
    for sx in (-1, 1):
        g.lathe([(0.14, 0.0), (0.12, 2.5), (0.18, 2.65), (0.0, 2.65)], 8, "m_ashlar_trim", DRESS, center=(px + sx * 0.95, y0 - 1.5, 0.0))
    pp = rf.ridge_piece(px - 1.2, px + 1.2, y0 - 1.8, y0 + 0.1, 2.7, 50.0, "y", (0.0, 0.0), oh=0.1, verge=(0.15, 0.0), verge_kind=("plain", None), sag=0.0, seed=seed + 2)
    tk.course_roof_y(g, px - 1.2, px + 1.2, y0 - 1.8, y0 + 0.2, 2.7, 50.0, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=0.15, verge=0.15)
    g.anchor("door", (px, y0 - 2.4, 0.0))
    for kind, f in ops:
        g.push(f)
        pt.window(g, 1.1, 1.9, rng, kind="sash", panes=(1, 2), col=mats.WHITE, head="keystone", interior=rng.choice(["curtains", "lace", "both", None]))
        g.pop()
    # the stacks
    for (cx, cy, nm) in ((x0 + 0.5, 1.6, "chimney_a"), (x1 - 0.5, 3.6, "chimney_b")):
        pt.chimney(g, cx, cy, main.height(cx, cy) - 0.5, zr + 1.3, 0.62, 1.3, brick, bt, 3, [main], rng, nm)
    # the conservatory on the -X side: white-painted timber and glass, a ridged glass roof
    cx0, cx1, cy0, cy1 = x0 - 3.0, x0, 0.4, 4.6
    white = jit(srgb("#E8E4DA"), rng, 0.03)
    g.box((cx0, cy0, -0.1), (cx1, cy1, 0.6), brick, bt)
    with g.paint("joinery", base=white, slots=("m_paint",)):
        for (a, b) in (((cx0, cy0), (cx0, cy1)), ((cx0, cy0), (cx1, cy0)), ((cx0, cy1), (cx1, cy1))):
            a3, b3 = np.array([a[0], a[1], 0.6]), np.array([b[0], b[1], 0.6])
            L = np.linalg.norm(b3 - a3)
            t = (b3 - a3) / L
            n = np.array([t[1], -t[0], 0.0])
            g.add([a3 + n * 0.0, b3, b3 + Z * 2.0, a3 + Z * 2.0], [(0, 1, 2, 3)] if (a[0] == cx0 and b[0] == cx0) or a[1] == cy1 else [(3, 2, 1, 0)], "glass_window")
            for k in range(int(L / 0.6) + 1):
                p = a3 + t * min(L, k * 0.6)
                g.box((p[0] - 0.03, p[1] - 0.03, 0.6), (p[0] + 0.03, p[1] + 0.03, 2.6), "m_paint", white)
            g.beam(a3 + Z * 2.0, b3 + Z * 2.0, 0.08, 0.1, "m_paint", white, up=Z)
        for sgn in (-1, 1):
            ym = (cy0 + cy1) / 2
            ea, eb = (cx0, ym + sgn * 2.1, 2.6), (cx1, ym + sgn * 2.1, 2.6)
            ra, rb = (cx0, ym, 3.5), (cx1, ym, 3.5)
            q = [ea, eb, rb, ra] if sgn < 0 else [eb, ea, ra, rb]
            g.add(q, [(0, 1, 2, 3)], "glass_window")
            for k in range(6):
                x = cx0 + (cx1 - cx0) * k / 5
                g.beam((x, ym + sgn * 2.1, 2.62), (x, ym, 3.52), 0.04, 0.05, "m_paint", white)
    g.add([(cx0, cy0, 0.6), (cx1, cy0, 0.6), (cx1, cy1, 0.6), (cx0, cy1, 0.6)], [(0, 1, 2, 3)], "nosnow_interior", (0.06, 0.08, 0.05))
    # the garden: dwarf wall and railings, gate piers, a gravel drive and path, tree anchors
    cv.railing(g, (-7.3, -7.2), (7.3, -7.2), h=1.0, gate=(9.0, 12.0), rng=rng, wall_slot=brick, wall_col=bt, dwarf=0.5)
    for x in (-7.3, 7.3):
        pt.low_wall(g, (x, -7.2), (x, 7.2), rng, h=1.6, th=0.23, slot=brick, col=bt, coping=ik.STONE_GREY, piers=False)
    tk.lane(g, 1.6, -7.0, 4.6, y0 - 0.4, rng, slot="m_paving_gravel", col=(0.95, 0.9, 0.82), z=0.03, seed=seed + 3, puddles=1)
    tk.lane(g, px - 0.6, y0 - 2.6, px + 0.6, y0 - 1.6, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.04, seed=seed + 4, puddles=0)
    for i, (x, y) in enumerate(((-5.0, -5.2), (5.8, 6.2), (-6.0, 6.4))):
        g.anchor(f"tree_{i}", (x, y, 0.0))
    return {"main": g, "plants": P, "age": 0.6}


def build_mansion_flats(seed=1899):
    """flats_1900_mansion_a, 4 x 2 tiles (32 x 16 m), on a main road near the centre (front -Y; the side walls are party
    walls on the tile edges, strict=False): mansion flats of 1899. Five storeys of hard red brick with bands of buff
    terracotta, three stacks of canted bays rising the full height to shaped Dutch gables, iron balconies on the
    flats between them, two stone-framed entrances with the block's name over them, a slate roof behind the gables with
    rows of tall stacks, area railings to the basement. From above: three shaped gables, a long slate roof, many stacks."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = "m_brick_red_deep", (1.0, 0.97, 0.95)
    terra = jit(srgb("#C9895E"), rng, 0.03)
    x0, x1, y0, y1 = -16.0, 16.0, -4.4, 6.4
    floors = [0.0, 3.4, 6.5, 9.6, 12.7]
    ze = 15.6
    pitch = 45.0
    mp = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "x", (0.0, 0.0), oh=0.0, verge=(-0.1, -0.1), verge_kind=(None, None), sag=0.0, seed=seed)
    sh = pt.Shell(x0, y0, x1, y1, -0.25, mp.z_ridge)
    L0 = x1 - x0
    bays = [5.0, 16.0, 27.0]
    mids = [10.5, 21.5]
    ops = []
    for s in mids:
        for zf in floors:
            ops.append(("sash", sh.opening(0, s - 1.4, 1.2, zf + 0.9, 2.0, reveal=0.24)))
            ops.append(("sash", sh.opening(0, s + 1.4, 1.2, zf + 0.9, 2.0, reveal=0.24)))
    doors = [sh.opening(0, s, 1.4, 0.0, 2.6, arch="round", rise=0.7, reveal=0.4) for s in (1.6, L0 - 1.6)]
    for s in np.arange(2.0, L0 - 1.0, 4.0):
        for zf in floors:
            ops.append(("sash_b", sh.opening(2, s, 1.1, zf + 1.0, 1.8, reveal=0.24)))
    soot = cv.soot(z_top=ze + 4.0, top_dark=0.12)
    sh.build(g, (brick, bt), clip=mp.wall_clip(), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0, zsplit=floors[1:] + [ze])
    for zf in floors[1:]:
        pt.band(g, sh, zf - 0.35, 0.35, 0.06, "m_ashlar_trim", terra, walls=(0,))
    pt.band(g, sh, ze - 0.4, 0.4, 0.22, "m_ashlar_trim", terra, walls=(0, 2))
    tk.course_roof(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=0.3, verge=-0.1)
    zr = ze + (y1 - y0) / 2 * math.tan(math.radians(pitch))
    for s in bays:
        # the bay stack: a canted bay on every floor, then a shaped Dutch gable rising above the eaves
        _canted_bay(g, sh, 0, s, 0.0, ze - 0.05, rng, w=3.4, d=0.9, brick=(brick, bt), fz=floors[1:])
        x = x0 + s
        gw, gh = 4.4, 4.6
        prof = [(-gw / 2, 0.0), (-gw / 2, 1.0), (-gw / 2 + 0.6, 1.5), (-gw / 2 + 0.6, 2.6), (-0.9, 3.2), (-0.9, 4.0), (0.0, gh), (0.9, 4.0), (0.9, 3.2),
                (gw / 2 - 0.6, 2.6), (gw / 2 - 0.6, 1.5), (gw / 2, 1.0), (gw / 2, 0.0)]
        g.extrude([(x + px, y0 - 0.9, ze - 0.1 + pz) for px, pz in prof], (0, 0.5, 0), brick, bt)
        for (p, q) in zip(prof[:-1], prof[1:]):
            if abs(p[0] - q[0]) > 1e-6:          # copings on the level and sloping steps of the shaped gable
                g.beam((x + p[0], y0 - 0.95, ze - 0.1 + p[1] + 0.08), (x + q[0], y0 - 0.95, ze - 0.1 + q[1] + 0.08), 0.62, 0.16, "m_ashlar_trim", terra, up=(0, 0, 1),
                       ext=(0.05, 0.05))
        g.push(vg.translate(x, y0 - 0.92, ze + 1.0))
        cv.arched_sash(g, 1.0, 1.6, 0.5, rng, panes=(1, 2), keystone=False, head_col=terra)
        g.pop()
        # the gable's roof running back to the main ridge
        for sx in (-1, 1):
            ea, eb = (x + sx * (gw / 2 + 0.05), y0 - 0.4, ze + 0.85), (x + sx * (gw / 2 + 0.05), y0 + 4.0, ze + 0.85)
            ra, rb = (x, y0 - 0.4, ze + gh - 0.3), (x, y0 + 4.0, ze + gh - 0.3)
            if sx < 0:
                ea, eb, ra, rb = eb, ea, rb, ra
            cv._strips(g, ea, eb, ra, rb, rng, "m_roof_slate_b", (0.95, 0.96, 1.0), gauge=0.3)
    # iron balconies on the flats between the bays, floors 1 to 4
    iron = jit(IRON_GREEN, rng, 0.04)
    with g.paint("iron", base=iron, slots=("m_iron",)):
        for s in mids:
            x = x0 + s
            for zf in floors[1:]:
                g.box((x - 2.4, y0 - 0.9, zf - 0.1), (x + 2.4, y0 + 0.02, zf + 0.05), "m_ashlar_trim", DRESS)
                g.beam((x - 2.4, y0 - 0.9, zf + 1.0), (x + 2.4, y0 - 0.9, zf + 1.0), 0.04, 0.05, "m_iron", iron, up=Z)
                for xx in np.arange(x - 2.35, x + 2.4, 0.12):
                    g.box((xx - 0.008, y0 - 0.91, zf + 0.05), (xx + 0.008, y0 - 0.89, zf + 1.0), "m_iron", iron)
                for xx in (x - 2.4, x + 2.4):
                    g.box((xx - 0.02, y0 - 0.9, zf + 0.05), (xx + 0.02, y0, zf + 1.0), "m_iron", iron)
    # stacks along the ridge on the party walls and between
    for k, xs in enumerate((x0 + 0.4, x0 + 10.5, x0 + 21.5, x1 - 0.4)):
        g.box((xs - 0.4, (y0 + y1) / 2 - 1.1, zr - 1.0), (xs + 0.4, (y0 + y1) / 2 + 1.1, zr + 1.6), brick, bt, bevel=True)
        for j in range(4):
            g.lathe([(0.12, 0.0), (0.12, 0.5), (0.16, 0.6), (0.0, 0.6)], 8, "m_brick_red", srgb("#9A5A3A"), center=(xs, (y0 + y1) / 2 - 0.75 + j * 0.5, zr + 1.6))
        g.anchor(f"chimney_{'abcd'[k]}", (xs, (y0 + y1) / 2, zr + 2.2))
    sash = jit(srgb("#E8E2D2"), rng, 0.03)
    for kind, f in ops:
        g.push(f)
        pt.window(g, 1.2 if kind == "sash" else 1.1, 2.0 if kind == "sash" else 1.8, rng, kind="sash", panes=(1, 2) if kind == "sash" else (2, 2), col=sash,
                  head="stone", interior=rng.choice(["curtains", "lace", "both", None]))
        g.pop()
    for i, f in enumerate(doors):
        g.push(f)
        pt.door(g, 1.4, 2.6, rng, col=jit(srgb("#2F4A3C"), rng, 0.05), frame_col=jit(srgb("#2F4A3C"), rng, 0.05), panels=4, steps=0, with_steps=False)
        out = [(-0.7, 2.6)] + [(p[0] - 0.7, 2.6 + p[1]) for p in pt.arch_points(1.4, "round", 0.7, n=8)[1:-1]] + [(0.7, 2.6)]
        g.add([(x, 0.15, z) for x, z in reversed(out)], [tuple(range(len(out)))], "glass_window")
        g.box((-1.1, -0.3, 0.0), (-0.85, 0.02, 3.8), "m_ashlar_trim", DRESS, bevel=True)
        g.box((0.85, -0.3, 0.0), (1.1, 0.02, 3.8), "m_ashlar_trim", DRESS, bevel=True)
        g.box((-1.25, -0.4, 3.4), (1.25, 0.02, 3.9), "m_ashlar_trim", DRESS, bevel=True)
        g.pop()
        g.anchor("door" if i == 0 else "door_b", (x0 + (1.6 if i == 0 else L0 - 1.6), y0 - 1.2, 0.0))
    # area railings along the front, the footway
    cv.railing(g, (x0 + 3.0, y0 - 1.5), (x1 - 3.0, y0 - 1.5), h=1.0, rng=rng, dwarf=0.25)
    tk.lane(g, x0, -7.45, x1, y0 - 0.02, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.06, seed=seed + 1, puddles=1)
    tk.lane(g, x0 + 0.3, y1 + 0.02, x1 - 0.3, 7.45, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 2, puddles=1)
    return {"main": g, "plants": P, "age": 0.7}


def build_almshouses(seed=1862):
    """almshouse_1860_a, 4 x 2 tiles (32 x 16 m), in a quiet street (front -Y): almshouses of 1862, eight one-storey
    dwellings with attics in a Tudor-Gothic row of pale stone, steep clay-tile roofs with gabled dormers, tall clustered
    stacks in pairs, a central gabled hall with a bellcote and a clock and the founder's arms, each door under its own
    pointed arch, front gardens behind a low wall, a path and a pump. From above: a long red-brown roof with a row of
    dormers and stacks, a bellcote in the middle, green strips of garden."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    stone = ("m_stone_rubble", (1.0, 1.0, 1.0))
    x0, x1, y0, y1 = -14.9, 14.9, 0.0, 6.2
    ze, pitch = 3.2, 52.0
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    L0 = x1 - x0
    unit_w = (L0 - 4.4) / 8
    ops = []
    for u in range(8):
        s0 = u * unit_w + (4.4 if u >= 4 else 0.0)
        ops.append((u, "door", sh.opening(0, s0 + unit_w * 0.3, 0.9, 0.0, 1.9, arch="point", rise=0.4, reveal=0.32)))
        ops.append((u, "win", sh.opening(0, s0 + unit_w * 0.7, 1.0, 0.8, 1.3, reveal=0.3)))
        ops.append((u, "back", sh.opening(2, L0 - (s0 + unit_w * 0.5), 0.9, 0.9, 1.2, reveal=0.3)))
    sh.build(g, stone, uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=8.0, top_dark=0.06), cell=2.0)
    pt.quoins(g, sh, corners=(0, 1, 2, 3), z0=0.1, z1=ze - 0.2, col=DRESS)
    pt.band(g, sh, ze - 0.25, 0.25, 0.1, "m_ashlar_trim", DRESS)
    zr = cv.hipped_roof(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_clay_c", col=(1.0, 0.97, 0.95), oh=0.35, hips=(False, False))
    for xe in (x0, x1):
        tri = [(xe, y0, ze), (xe, y1, ze), (xe, (y0 + y1) / 2, zr)]
        g.add(tri if xe > 0 else tri[::-1], [(0, 1, 2)], stone[0], stone[1])
        cv.gable_coping(g, (xe, y0 - 0.1), (xe, y1 + 0.1), ze, zr, rng, w=0.36, h=0.2)
    # gabled dormers, one per dwelling
    for u in range(8):
        s0 = u * unit_w + (4.4 if u >= 4 else 0.0)
        dx = x0 + s0 + unit_w * 0.7
        yd = y0 + 0.4
        zd = ze + 0.2
        g.box((dx - 0.65, yd - 0.1, zd - 0.6), (dx + 0.65, yd + 1.6, zd + 1.2), stone[0], stone[1])
        for sx in (-1, 1):
            ea, eb = (dx + sx * 0.8, yd - 0.25, zd + 1.15), (dx + sx * 0.8, yd + 1.8, zd + 1.15)
            ra, rb = (dx, yd - 0.25, zd + 2.0), (dx, yd + 1.8, zd + 2.0)
            if sx < 0:
                ea, eb, ra, rb = eb, ea, rb, ra
            cv._strips(g, ea, eb, ra, rb, rng, "m_roof_clay_c", (1.0, 0.97, 0.95), gauge=0.2)
        g.add([(dx - 0.65, yd - 0.1, zd + 1.2), (dx + 0.65, yd - 0.1, zd + 1.2), (dx, yd - 0.1, zd + 1.95)], [(0, 1, 2)], stone[0], stone[1])
        g.push(vg.translate(dx, yd - 0.1, zd))
        pt.window(g, 0.7, 0.9, rng, kind="casement", panes=(2, 3), col=jit(srgb("#E4DED0"), rng, 0.03), head=None, with_sill=True, interior="curtains")
        g.pop()
    # clustered stacks between pairs of dwellings
    for k in range(4):
        s = (2 * k + 1) * unit_w + (4.4 if k >= 2 else 0.0)
        cx, cy = x0 + s, (y0 + y1) / 2 + 0.6
        zb = ze + (y1 - cy) * math.tan(math.radians(pitch)) - 0.4
        g.box((cx - 0.55, cy - 0.35, zb), (cx + 0.55, cy + 0.35, zr + 0.4), stone[0], stone[1], bevel=True)
        for dx in (-0.25, 0.25):
            g.lathe([(0.2, 0.0), (0.2, 1.6), (0.26, 1.7), (0.26, 1.85), (0.17, 1.85)], 8, "m_brick_red", srgb("#9A5A3A"), center=(cx + dx, cy, zr + 0.4))
        g.anchor(f"chimney_{'abcd'[k]}", (cx, cy, zr + 2.3))
    # the central hall: taller, gabled to the street, a bellcote, a clock and the founder's arms
    hx0, hx1 = -2.2, 2.2
    hp = rf.ridge_piece(hx0, hx1, y0 - 0.8, y1, 5.6, 55.0, "y", (0.0, 0.0), oh=0.0, verge=(-0.1, 0.0), verge_kind=(None, None), sag=0.0, seed=seed + 3)
    hsh = pt.Shell(hx0, y0 - 0.8, hx1, y1, -0.25, hp.z_ridge)
    hd = hsh.opening(0, 2.2, 1.3, 0.0, 2.3, arch="point", rise=0.6, reveal=0.4)
    hw = hsh.opening(0, 2.2, 1.6, 3.1, 1.6, arch="point", rise=0.7, reveal=0.32)
    hsh.build(g, stone, clip=hp.wall_clip(), walls=(0, 2), zsplit=[5.6], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=10.0, top_dark=0.06), cell=2.0)
    pt.quoins(g, hsh, corners=(0, 1), z0=0.1, z1=5.4, col=DRESS)
    tk.course_roof_y(g, hx0, hx1, y0 - 0.8, y1, 5.6, 55.0, rng, slot="m_roof_clay_c", col=(1.0, 0.97, 0.95), oh=0.3, verge=-0.05)
    cv.gable_coping(g, (hx0 - 0.05, y0 - 0.8), (hx1 + 0.05, y0 - 0.8), 5.6, hp.z_ridge, rng, w=0.36, h=0.2, finial=False)
    g.box((-0.45, y0 - 1.0, hp.z_ridge - 0.2), (0.45, y0 - 0.4, hp.z_ridge + 1.2), "m_ashlar_trim", DRESS, bevel=True)
    g.box((-0.3, y0 - 1.02, hp.z_ridge + 0.3), (0.3, y0 - 0.4, hp.z_ridge + 1.0), "nosnow_interior", mats.DARK)
    g.lathe([(0.0, 0.0), (0.18, 0.02), (0.22, 0.4), (0.0, 0.45)], 10, "m_brass", srgb("#7A6A3A"), center=(0.0, y0 - 0.7, hp.z_ridge + 0.4))
    g.extrude([(-0.55, y0 - 1.0, hp.z_ridge + 1.2), (0.55, y0 - 1.0, hp.z_ridge + 1.2), (0.0, y0 - 1.0, hp.z_ridge + 1.8)], (0, 0.6, 0), "m_ashlar_trim", DRESS, bevel=True)
    g.anchor("bell", (0.0, y0 - 0.7, hp.z_ridge + 0.6))
    g.push(vg.translate(0.0, y0 - 0.8, 0.0))
    cv.clock_face(g, 0.0, 0.0, 6.9, 0.42, rng, dial=srgb("#1F2D55"), marks="gilt")
    g.box((-0.45, -0.08, 5.05), (0.45, 0.0, 5.75), "m_paint", jit(srgb("#7A1E22"), rng, 0.04))      # the founder's arms, painted
    g.box((-0.12, -0.1, 5.2), (0.12, -0.07, 5.6), "m_brass", mats.BRASS)
    g.pop()
    g.push(hd)
    pt.door(g, 1.3, 2.3, rng, col=jit(srgb("#3A2A1E"), rng, 0.05), frame_col=jit(srgb("#3A2A1E"), rng, 0.05), planks=True, steps=1)
    g.pop()
    g.push(hw)
    church.lancet(g, 1.6, 1.6, 0.7, rng, lights=2, depth=0.28, hood=True, jewel=False)
    g.pop()
    g.anchor("door", (0.0, y0 - 1.6, 0.0))
    # the dwellings' doors and windows: each door its own colour
    for (u, kind, f) in ops:
        g.push(f)
        if kind == "door":
            pt.door(g, 0.9, 1.9, rng, col=jit(rng.choice([srgb("#2F4A3C"), srgb("#5E1F1F"), srgb("#1E2A44"), srgb("#7A2620")]), rng, 0.05),
                    frame_col=jit(srgb("#3A2A1E"), rng, 0.04), planks=True, steps=1, paint=("joinery", "door"))
            g.add([(-0.45, 0.1, 1.9)] + [(p[0] - 0.45, 0.1, 1.9 + p[1]) for p in pt.arch_points(0.9, "point", 0.4, n=6)[1:-1]] + [(0.45, 0.1, 1.9)],
                  [tuple(reversed(range(7)))], "m_timber", jit(ik.TAR, rng, 0.05))
        else:
            pt.window(g, 1.0, 1.3 if kind == "win" else 1.2, rng, kind="casement", panes=(2, 3), col=jit(srgb("#E4DED0"), rng, 0.03), head="stone",
                      interior=rng.choice(["curtains", "lace", None]), flowerbox=kind == "win" and rng.random() < 0.5)
        g.pop()
    # front gardens: a low stone wall with gate gaps, flagged paths, bedding by each door; the pump
    pt.low_wall(g, (-15.3, -7.2), (15.3, -7.2), rng, h=0.7, th=0.32, slot="m_stone_rubble", col=(1.0, 1.0, 1.0), coping=ik.STONE_GREY, gate=(14.6, 16.0), piers=True)
    tk.lane(g, -0.7, -7.0, 0.7, y0 - 0.85, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.04, seed=seed + 4, puddles=0)
    tk.lane(g, -15.2, -2.0, 15.2, y0 - 0.05, rng, slot="m_paving", col=(0.88, 0.86, 0.83), z=0.04, seed=seed + 5, puddles=0)
    bed = (srgb("#B8281E"), srgb("#D9A82A"), srgb("#E6E2D6"), srgb("#7A3A8A"), srgb("#C86A8A"))
    for x in np.arange(-14.8, 14.9, 0.42):
        if abs(x) < 1.0:
            continue
        for y in (-6.3, -5.9, -2.6):
            c = bed[int((x + 15) * 1.7 + y) % len(bed)] if rng.random() < 0.7 else (0.3, 0.42, 0.24)
            g.box((x - 0.15, y - 0.15, 0.03), (x + 0.15, y + 0.15, 0.03 + rng.uniform(0.15, 0.4)), "m_planting", jit(c, rng, 0.08), skip=("z0",))
    g.box((-1.6, -4.6, 0.0), (-1.3, -4.3, 1.5), "m_iron", ik.IRON)
    g.box((-1.75, -4.75, 0.0), (-1.15, -4.15, 0.25), "m_ashlar_trim", DRESS)
    tk.lane(g, -15.3, y1 + 0.4, 15.3, 7.4, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.04, seed=seed + 6, puddles=0)
    return {"main": g, "plants": P, "age": 0.7}
