"""Deco and Wire (1918-1949): the interwar town's new landmarks.

pub_1935_roadhouse_a   the roadhouse on the bypass: brewers' Tudor, half-timbered gables, a big red tile roof, a car park
fire_1935_a            the fire station: brick, red engine doors, a hose-drying tower
"""
import math
import random

import numpy as np

import cv
from cv import Z, jit, srgb, mats, vg, pt, rf, tk, ik, DRESS

import house


def _framing(g, sh, wall, z0, z_plate, piece, rng, gable=False, tint=(0.5, 0.46, 0.42)):
    ops = [o for o in sh.openings if o["wall"] == wall]
    house._timber(g, sh, wall, z0, piece, rng, dict(tint=tint, spacing=0.55), ops, gable=gable, z_plate=z_plate)


def build_roadhouse(seed=1934):
    """pub_1935_roadhouse_a, 3 x 3 tiles (24 x 24 m), on a main road (front -Y to it): the roadhouse of 1934, the
    brewers' Tudor pub of the new arterial roads. A long two-storey range of red-brown brick below and white render with
    black-stained timber framing above, two big jettied gables to the road with bargeboards and canted bays of leaded
    lights, a central porch, a steep hipped roof of red clay tile with tall clustered chimneys, a sign on a post by the road,
    a tarmac car park with white bays in front, a low wall with flower beds. From above: a big red-tiled roof with two
    gables and black-and-white fronts beside a car park."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"
    P = []
    brick, bt = "m_brick_red_deep", (1.0, 0.97, 0.95)
    ren = "m_plaster_white"
    x0, x1, y0, y1 = -10.4, 10.4, 0.6, 9.4
    zf, ze = 3.3, 6.2
    pitch = 50.0
    main = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "x", (1.0, 1.0), oh=0.45, verge=(0.0, 0.0), verge_kind=(None, None), hip_pitch=55.0, sag=0.02, seed=seed)
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    ops = []
    for s in (9.0, 11.8):
        ops.append(("case", sh.opening(0, s, 1.5, 0.9, 1.6, reveal=0.25), 1.5, 1.6))
        ops.append(("case", sh.opening(0, s, 1.4, zf + 0.75, 1.3, reveal=0.2), 1.4, 1.3))
    for k in (1, 3):
        for s in (2.4, 6.2):
            ops.append(("case", sh.opening(k, s, 1.5, 0.9, 1.6, reveal=0.25), 1.5, 1.6))
            ops.append(("case", sh.opening(k, s, 1.4, zf + 0.75, 1.3, reveal=0.2), 1.4, 1.3))
    for s in (2.5, 7.0, 13.8, 18.3):
        ops.append(("case", sh.opening(2, s, 1.5, 0.9, 1.6, reveal=0.25), 1.5, 1.6))
        ops.append(("case", sh.opening(2, s, 1.2, zf + 0.75, 1.3, reveal=0.2), 1.2, 1.3))
    back_door = sh.opening(2, 10.4, 1.1, 0.0, 2.1, reveal=0.25)
    front_door = sh.opening(0, 0.0 - x0, 1.2, 0.0, 2.2, reveal=0.25)

    def mat(k, s, z):
        if z < zf + 0.02:
            return (brick, bt)
        return (ren, (1.0, 1.0, 0.98), vg.paint_alpha("render", 0))
    sh.build(g, mat, zsplit=[zf + 0.02], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze, top_dark=0.04), cell=2.0)
    for k in (0, 1, 2, 3):
        _framing(g, sh, k, zf, ze, None, rng)
    cv.hipped_roof(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_clay_b", col=(1.0, 0.96, 0.94), oh=0.45)
    # the two big gables to the road, jettied over the ground floor, with canted bays below
    gw, gz = 6.2, ze + 0.1
    gpitch = 55.0
    for sgn in (-1, 1):
        gx0, gx1 = (x0 + 0.6, x0 + 0.6 + gw) if sgn < 0 else (x1 - 0.6 - gw, x1 - 0.6)
        gy0 = y0 - 2.4
        gp = rf.ridge_piece(gx0 - 0.3, gx1 + 0.3, gy0 - 0.35, y0 + 3.5, gz, gpitch, "y", (0.0, 0.0), oh=0.3, verge=(0.45, 0.0), verge_kind=("barge", None), sag=0.02,
                            seed=seed + 2 + sgn)
        lower = pt.Shell(gx0, gy0, gx1, y0 + 0.2, -0.25, zf)
        upper = pt.Shell(gx0 - 0.3, gy0 - 0.35, gx1 + 0.3, y0 + 0.2, zf, gp.z_ridge)
        bay = lower.opening(0, gw / 2, 3.2, 0.7, 2.0, reveal=0.2)
        lower.build(g, (brick, bt), walls=(0, 1, 3), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze), cell=2.0)
        uops = [upper.opening(0, gw / 2 + 0.3, 2.6, zf + 0.75, 1.4, reveal=0.2), upper.opening(0, gw / 2 + 0.3, 0.9, gz + 1.0, 0.9, reveal=0.2)]
        upper.build(g, lambda k, s, z: (ren, (1.0, 1.0, 0.98), vg.paint_alpha("render", 0)), clip=gp.wall_clip(), walls=(0, 1, 3), zsplit=[gz],
                    uvoff=(rng.uniform(0, 2), 0), cell=2.0)
        _framing(g, upper, 0, zf, gz, gp, rng, gable=True)
        _framing(g, upper, 1 if sgn > 0 else 3, zf, gz, gp, rng)
        g.box((gx0 - 0.35, gy0 - 0.4, zf - 0.22), (gx1 + 0.35, y0 + 0.2, zf + 0.02), "m_timber", jit((0.5, 0.46, 0.42), rng, 0.05), bevel=True)   # the jetty bressumer
        tk.course_roof_y(g, gx0 - 0.3, gx1 + 0.3, gy0 - 0.35, y0 + 3.5, gz, gpitch, rng, slot="m_roof_clay_b", col=(1.0, 0.96, 0.94), oh=0.3, verge=0.45)
        # bargeboards, carved: two boards down the rakes and a finial
        zr = gp.z_ridge
        gcx = (gx0 + gx1) / 2
        for sx in (-1, 1):
            a = np.array([gcx + sx * (gw / 2 + 0.75), gy0 - 0.75, gz - 0.25])
            b = np.array([gcx, gy0 - 0.75, zr + 0.25])
            g.beam(a, b, 0.32, 0.06, "m_timber", jit((0.5, 0.46, 0.42), rng, 0.05), up=(0, -1, 0), bevel=True)
        g.lathe([(0.0, 0.0), (0.08, 0.0), (0.06, 0.6), (0.0, 0.8)], 6, "m_timber", (0.5, 0.46, 0.42), center=(gcx, gy0 - 0.75, zr + 0.1))
        # the canted bay: three faces of leaded lights on a brick base under a little tiled roof
        g.push(bay)
        bw, bd, bh = 3.2, 0.8, 2.0
        pts = [(-bw / 2, 0.0), (-bw / 2 + bd, -bd), (bw / 2 - bd, -bd), (bw / 2, 0.0)]
        for (a, b) in zip(pts[:-1], pts[1:]):
            L = math.hypot(b[0] - a[0], b[1] - a[1])
            fr = vg.frame((a[0], a[1], 0.0), (b[0] - a[0], b[1] - a[1], 0.0), None)
            g.push(fr)
            g.box((0.0, -0.05, -0.75), (L, 0.25, 0.0), brick, bt)
            g.push(vg.translate(L / 2, 0.0, 0.0))
            pt.window(g, L - 0.12, bh, rng, kind="casement", panes=(3, 4), col=jit(srgb("#E8E4D8"), rng, 0.03), head=None, with_sill=False, interior="curtains")
            g.pop()
            g.pop()
        g.prism([(p[0], p[1]) for p in pts] + [(bw / 2, 0.25), (-bw / 2, 0.25)], bh, bh + 0.12, "m_timber", (0.5, 0.46, 0.42))
        g.add([(-bw / 2 - 0.1, 0.0, bh + 0.12), (bw / 2 + 0.1, 0.0, bh + 0.12), (bw / 2 - bd + 0.05, -bd - 0.1, bh + 0.12), (-bw / 2 + bd - 0.05, -bd - 0.1, bh + 0.12)],
              [(3, 2, 1, 0)], "m_roof_clay_b", (0.95, 0.9, 0.88))
        g.pop()
        for f in uops:
            g.push(f)
            w = 2.6 if f is uops[0] else 0.9
            h = 1.4 if f is uops[0] else 0.9
            pt.window(g, w, h, rng, kind="casement", panes=(3 if w > 2 else 1, 3), col=jit(srgb("#E8E4D8"), rng, 0.03), head=None, interior="curtains")
            g.pop()
    # tall clustered chimneys with twisted shafts (here: octagonal), on the ridge and the back slope
    for (cx, cy, nm) in ((-4.2, 6.6, "chimney_a"), (4.2, 6.6, "chimney_b")):
        zb = main.height(cx, cy) - 0.6
        g.box((cx - 0.75, cy - 0.45, zb), (cx + 0.75, cy + 0.45, main.z_ridge + 0.4), brick, bt, bevel=True)
        for dx in (-0.4, 0.4):
            g.lathe([(0.26, 0.0), (0.26, 1.6), (0.32, 1.75), (0.32, 1.9), (0.22, 1.9)], 8, brick, bt, center=(cx + dx, cy, main.z_ridge + 0.4))
        g.anchor(nm, (cx, cy, main.z_ridge + 2.3))
    # the porch in the middle: an oak frame with a little gabled tile roof, the door, a lantern
    px = 0.0
    for sx in (-1, 1):
        g.box((px + sx * 1.1 - 0.1, y0 - 1.5, 0.0), (px + sx * 1.1 + 0.1, y0 - 1.3, 2.6), "m_timber", jit((0.5, 0.46, 0.42), rng, 0.05), bevel=True)
    tk.course_roof_y(g, px - 1.4, px + 1.4, y0 - 1.7, y0 + 0.2, 2.6, 50.0, rng, slot="m_roof_clay_b", col=(1.0, 0.96, 0.94), oh=0.2, verge=0.2)
    g.push(front_door)
    dcol = jit(srgb("#3A2A1E"), rng, 0.05)
    pt.door(g, 1.2, 2.2, rng, col=dcol, frame_col=jit((0.5, 0.46, 0.42), rng, 0.04), panels=4, planks=True, steps=1)
    g.pop()
    g.anchor("door", (px, y0 - 2.0, 0.0))
    for kind, f, w, h in ops:
        g.push(f)
        pt.window(g, w, h, rng, kind="casement", panes=(2, 3), col=jit(srgb("#E8E4D8"), rng, 0.03), head=None, interior=rng.choice(["curtains", "lace", None]))
        g.pop()
    g.push(back_door)
    pt.door(g, 1.1, 2.1, rng, col=dcol, frame_col=dcol, planks=True, steps=1, worn=0.4)
    g.pop()
    # the car park: tarmac with white bays, a low brick wall with beds along the road, the sign on its post
    tk.lane(g, -11.4, -11.4, 11.4, y0 - 2.8, rng, slot="m_paving_gravel", col=(0.42, 0.42, 0.43), z=0.04, seed=seed + 5, puddles=2, water=(0.35, 0.35, 0.37))
    for i in range(9):
        x = -10.5 + i * 2.6
        g.box((x - 0.05, -6.6, 0.05), (x + 0.05, -1.4, 0.065), "m_matte", (1.4, 1.4, 1.35))
    g.box((-10.5, -6.65, 0.05), (10.3, -6.55, 0.065), "m_matte", (1.4, 1.4, 1.35))
    pt.low_wall(g, (-11.3, -11.2), (6.0, -11.2), rng, h=0.7, th=0.3, slot=brick, col=bt, coping=ik.STONE_GREY, piers=True)
    for k in range(4):
        ik.plant(P, rng.choice(("flowers_patch_a", "flowers_patch_b")), (-9.0 + k * 4.4, -10.6, 0.04), rng, 0.8)
    # the sign: an oak post with a painted board (2d's pub sign) and the house's name in letters on the road side
    sx_, sy_ = 9.0, -10.4
    g.box((sx_ - 0.13, sy_ - 0.13, -0.1), (sx_ + 0.13, sy_ + 0.13, 4.6), "m_timber", jit((0.5, 0.46, 0.42), rng, 0.05), bevel=True)
    g.beam((sx_, sy_, 4.3), (sx_ - 1.5, sy_, 4.3), 0.12, 0.14, "m_timber", jit((0.5, 0.46, 0.42), rng, 0.05), up=Z)
    g.push(vg.translate(sx_ - 0.85, sy_, 4.2))
    import town_signs
    if not town_signs.board(g, "display_1890", "pubsign", 3, 0.0, -0.04, -1.25, 1.2, w=0.9):
        g.box((-0.45, -0.04, -1.25), (0.45, 0.04, -0.05), "m_paint", srgb("#7A2E22"))
    else:
        g.push(vg.rot_z(180))
        town_signs.board(g, "display_1890", "pubsign", 3, 0.0, -0.04, -1.25, 1.2, w=0.9)
        g.pop()
    g.box((-0.5, -0.03, -1.3), (0.5, 0.03, 0.0), "m_timber", (0.45, 0.42, 0.38))
    g.pop()
    try:
        import civic_signs
        g.push(sh.frame(0, (x1 - x0) / 2, 0.0))
        civic_signs.board(g, "civic_1930", 4, 0.0, -0.06, zf + 0.05, 0.5, w=4.0)
        g.pop()
    except Exception:  # noqa: BLE001
        pass
    return {"main": g, "plants": P, "age": 0.5}


def build_fire_station(seed=1936):
    """fire_1935_a, 2 x 2 tiles (16 x 16 m), on a main road (front -Y to it): a fire station of 1936 in brown brick with
    pale stone bands. Three tall engine-house doors in the ground floor (painted, red by default: each station its own
    colour), the officers' flats above with steel windows in horizontal bands, a flat roof behind a parapet, and at the
    side a slim hose-drying tower of 17 m with louvres at the top and a flagpole; the name in steel letters over the doors,
    an apron of concrete in front with a painted yellow box. From above: a flat roof, a square tower, a wide apron."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"
    P = []
    brick, bt = rng.choice([("m_brick_wirecut", (1.0, 0.98, 0.96)), ("m_brick_red_stock", (1.0, 0.97, 0.95))])
    x0, x1, y0, y1 = -7.2, 4.4, -2.6, 7.2
    zg, ze = 5.2, 9.6
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    doors = [sh.opening(0, s, 3.2, 0.0, 4.2, reveal=0.3) for s in (2.0, 6.0, 10.0)]
    ups = [sh.opening(0, s, 3.0, zg + 1.0, 1.5, reveal=0.25) for s in (2.0, 6.0, 10.0)]
    sides = [sh.opening(3, s, 2.4, zg + 1.0, 1.5, reveal=0.25) for s in (3.0, 7.0)] + [sh.opening(2, s, 2.4, zg + 1.0, 1.5, reveal=0.25) for s in (3.0, 9.0)]
    sh.build(g, (brick, bt), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze, top_dark=0.05), cell=2.0, zsplit=[zg])
    for z, h, pr in ((zg - 0.4, 0.4, 0.12), (ze - 0.35, 0.35, 0.18), (0.0, 0.5, 0.06)):
        pt.band(g, sh, z, h, pr, "m_ashlar_trim", DRESS)
    tk.flat_roof(g, x0, y0, x1, y1, ze, rng, parapet=0.7, wall=0.3, parapet_slot=brick, parapet_col=bt, seed=seed + 1)
    red = jit(srgb("#9A2A22"), rng, 0.04)
    with g.paint("garage", base=red, slots=("m_paint",)):
        for f in doors:
            g.push(f)
            # folding doors of four leaves, glazed in the top third, half of them folded open on one bay
            for i in range(4):
                xa, xb = -1.6 + i * 0.8, -1.6 + (i + 1) * 0.8
                g.box((xa + 0.02, 0.1, 0.0), (xb - 0.02, 0.18, 4.2), "m_paint", red, bevel=True)
                g.box((xa + 0.1, 0.07, 2.9), (xb - 0.1, 0.1, 4.0), "glass_window", (1, 1, 1))
                for zz in (0.6, 1.8):
                    g.box((xa + 0.1, 0.07, zz), (xb - 0.1, 0.1, zz + 0.9), "m_paint", tuple(c * 0.85 for c in red))
            g.pop()
    for f in ups:
        g.push(f)
        tk.ribbon(g, 3.0, 1.5, rng, bay=0.75, frame=srgb("#2A2C2A"), slot="m_iron", depth=0.6)
        g.pop()
    for f in sides:
        g.push(f)
        tk.ribbon(g, 2.4, 1.5, rng, bay=0.6, frame=srgb("#2A2C2A"), slot="m_iron", depth=0.6)
        g.pop()
    try:
        import civic_signs
        civic_signs.board(g, "civic_1930", 0, (x0 + x1) / 2, y0 - 0.03, zg - 0.3, 0.42, w=4.2)
    except Exception:  # noqa: BLE001
        pass
    # the hose tower on the +X side
    hx0, hx1, hy0, hy1 = x1, x1 + 2.8, 1.0, 3.8
    zt = 16.8
    hsh = pt.Shell(hx0, hy0, hx1, hy1, -0.25, zt)
    louv = [hsh.opening(k, 1.4, 1.6, zt - 2.6, 1.9, reveal=0.25) for k in (0, 1, 2)]
    slits = [hsh.opening(1, 1.4, 0.5, z, 1.4, reveal=0.25) for z in (3.0, 7.0, 10.6)]
    hsh.build(g, (brick, bt), walls=(0, 1, 2), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=zt, top_dark=0.06), cell=2.0)
    pt.band(g, hsh, zt - 3.0, 0.25, 0.1, "m_ashlar_trim", DRESS, walls=(0, 1, 2))
    tk.flat_roof(g, hx0 - 0.3, hy0, hx1, hy1, zt, rng, parapet=0.45, wall=0.25, parapet_slot=brick, parapet_col=bt, seed=seed + 2, puddles=0, edges=(0, 1, 2))
    for f in louv:
        g.push(f)
        for k in range(7):
            zz = 0.12 + k * 0.25
            g.hexa([(-0.78, 0.0, zz), (0.78, 0.0, zz), (0.78, 0.16, zz + 0.14), (-0.78, 0.16, zz + 0.14),
                    (-0.78, 0.0, zz + 0.03), (0.78, 0.0, zz + 0.03), (0.78, 0.16, zz + 0.17), (-0.78, 0.16, zz + 0.17)], "m_paint", (0.25, 0.27, 0.26))
        g.quad((-0.8, 0.3, 0.0), (0.8, 0.3, 0.0), (0.8, 0.3, 1.9), (-0.8, 0.3, 1.9), "nosnow_interior", mats.DARK)
        g.pop()
    for f in slits:
        g.push(f)
        tk.ribbon(g, 0.5, 1.4, rng, bay=0.5, frame=srgb("#2A2C2A"), slot="m_iron", depth=0.4, blinds=0.0)
        g.pop()
    cv.flag(g, (hx0 + 1.4, hy0 + 1.4, zt + 0.5), 5.0, rng, col=jit(srgb("#2A4A8A"), rng, 0.04), w=1.5, fh=0.9)
    # the apron: concrete with expansion joints and a yellow hatched box, a bell on a bracket, a hose drying on the tower
    tk.lane(g, -7.45, -7.45, 7.45, y0 - 0.02, rng, slot="m_paving_slab", col=(0.82, 0.82, 0.8), z=0.05, seed=seed + 3, puddles=1)
    yel = jit(srgb("#D9B22E"), rng, 0.04)
    for (a, b) in (((-7.0, -6.6), (5.0, -6.6)), ((-7.0, -2.9), (5.0, -2.9))):
        g.box((a[0], a[1] - 0.06, 0.06), (b[0], a[1] + 0.06, 0.075), "m_matte", yel)
    for k in range(8):
        x = -6.4 + k * 1.5
        g.beam((x, -6.5, 0.07), (x + 1.1, -3.0, 0.07), 0.1, 0.01, "m_matte", yel, up=Z)
    g.lathe([(0.0, 0.0), (0.22, 0.0), (0.2, 0.06), (0.14, 0.32), (0.04, 0.38), (0.0, 0.38)], 10, "m_brass", mats.BRASS, center=(x0 + 0.6, y0 - 0.32, zg - 1.0))
    g.beam((x0 + 0.6, y0 + 0.02, zg - 0.5), (x0 + 0.6, y0 - 0.32, zg - 0.5), 0.04, 0.04, "m_iron", ik.IRON, up=Z)
    g.anchor("door", (x0 + 6.0, y0 - 1.0, 0.0))
    g.anchor("bell", (x0 + 0.6, y0 - 0.32, zg - 0.8))
    # the yard behind: a drill yard of concrete, a mess-room lean-to
    tk.lane(g, -7.45, y1 + 0.02, 7.45, 7.45, rng, slot="m_paving_slab", col=(0.78, 0.78, 0.76), z=0.04, seed=seed + 4, puddles=1)
    return {"main": g, "plants": P, "age": 0.5}


def _cubicle_row(g, rng, xa, xb, yb, sy, ren, cols):
    """A short row of changing cubicles from xa to xb, back wall at yb, doors facing -sy."""
    yf = yb - sy * 1.8
    g.box((xa, min(yb, yb + sy * 0.2), -0.1), (xb, max(yb, yb + sy * 0.2), 2.3), ren, (1.0, 1.0, 0.98))
    g.box((xa - 0.1, min(yf - sy * 0.6, yb + sy * 0.2), 2.3), (xb + 0.1, max(yf - sy * 0.6, yb + sy * 0.2), 2.45), ren, (0.96, 0.96, 0.94), bevel=True)
    for i, x in enumerate(np.arange(xa + 0.1, xb - 0.95, 1.0)):
        c = jit(cols[(i * 3 + 1) % len(cols)], rng, 0.05)
        with g.paint("door", unit=1 + i % 7, base=c, slots=("m_paint",)):
            g.box((x + 0.06, min(yf, yf + sy * 0.04), 0.25), (x + 0.94, max(yf, yf + sy * 0.04), 2.0), "m_paint", c)
        g.box((x - 0.04, min(yf, yb), 0.0), (x + 0.04, max(yf, yb), 2.3), ren, (0.98, 0.98, 0.96))


FAI = "m_glazed_faience"
BRONZE = srgb("#4A3A26")


def build_department_store(seed=1931):
    """store_1930_dept_a, 4 x 2 tiles (32 x 16 m) on the high street (front -Y; the side walls are party walls on the tile
    edges, strict=False): the department store of 1931, GARRETT & LOWE. Four storeys faced in cream faience: piers rising
    the full height between six bays of bronze-framed windows, green faience spandrels between the floors, a central bay
    carried up as a stepped tower with the name in letters and a flagpole, a deep canopy over the footway on the whole
    front, display windows of goods below, a flat roof with a lift motor room. From above: a pale block among brick, the
    stepped tower, a dark canopy band along the street."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"
    P = []
    x0, x1, y0, y1 = -15.5, 15.5, -4.8, 6.6
    zg = 5.0
    floors = [zg, zg + 3.8, zg + 7.6, zg + 11.4]
    ze = floors[-1]
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    L0 = x1 - x0
    nb = 6
    bw = L0 / nb
    shop = sh.opening(0, L0 / 2, L0 - 1.0, 0.0, zg - 0.2, reveal=0.12)
    wins = []
    for i in range(nb):
        s = bw * (i + 0.5)
        for zf in floors[:-1]:
            wins.append(sh.opening(0, s, bw - 1.2, zf + 0.75, 2.4, reveal=0.22))
    backw = [sh.opening(2, bw * (i + 0.5), 2.4, zf + 0.9, 1.9, reveal=0.25) for i in range(nb) for zf in floors[:-1]]
    loading = sh.opening(2, L0 / 2, 3.6, 0.0, 3.6, reveal=0.3)
    cream = (1.0, 1.0, 1.0)

    def mat(k, s, z):
        if k == 0:
            return (FAI, cream, vg.paint_alpha("tile", 0))
        return ("m_brick_red_stock", (0.95, 0.92, 0.9))
    sh.build(g, mat, zsplit=[zg] + floors, uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze, top_dark=0.05), cell=2.0)
    # piers between the bays, proud of the front, a little wider at the top; green spandrels between floors
    green = jit(srgb("#2F5A3C"), rng, 0.03)
    with g.paint("tile", base=cream, slots=(FAI,)):
        for i in range(nb + 1):
            x = x0 + bw * i
            g.box((x - 0.35, y0 - 0.3, zg), (x + 0.35, y0 + 0.02, ze + 0.9), FAI, jit(cream, rng, 0.02), bevel=True)
            g.box((x - 0.45, y0 - 0.38, ze + 0.5), (x + 0.45, y0 + 0.02, ze + 1.1), FAI, jit(cream, rng, 0.02), bevel=True)
        g.box((x0, y0 - 0.15, ze), (x1, y0 + 0.02, ze + 0.9), FAI, jit(cream, rng, 0.02), bevel=True)
    with g.paint("accent", base=green, slots=(FAI,)):
        for i in range(nb):
            for zf in floors[1:-1]:
                xa, xb = x0 + bw * i + 0.4, x0 + bw * (i + 1) - 0.4
                g.box((xa, y0 - 0.06, zf - 0.6), (xb, y0 + 0.02, zf + 0.7), FAI, jit(green, rng, 0.03))
                for k in range(3):     # a chevron of gilt lines in each spandrel
                    g.box((xa + 0.3, y0 - 0.075, zf - 0.35 + k * 0.35), (xb - 0.3, y0 - 0.06, zf - 0.32 + k * 0.35), "m_brass", srgb("#B8923A"))
    # the central tower: the two middle piers carried up as a stepped block with the name
    tx0, tx1 = x0 + bw * 2.6, x0 + bw * 3.4
    for k, (dz, inset) in enumerate(((3.4, 0.0), (1.6, 0.6), (1.0, 1.2))):
        zb = ze + 0.9 + sum(d for d, _ in ((3.4, 0.0), (1.6, 0.6), (1.0, 1.2))[:k])
        with g.paint("tile", base=cream, slots=(FAI,)):
            g.box((tx0 + inset, y0 - 0.3 + inset * 0.3, zb), (tx1 - inset, y0 + 2.4 - inset * 0.5, zb + dz), FAI, jit(cream, rng, 0.02), bevel=True)
        for j in range(5 if k == 0 else 0):         # vertical fins of the deco tower
            xf = tx0 + 0.4 + j * (tx1 - tx0 - 0.8) / 4
            g.box((xf - 0.07, y0 - 0.42, zb + 0.2), (xf + 0.07, y0 - 0.3, zb + dz - 0.2), FAI, jit(cream, rng, 0.02))
    try:
        import civic_signs
        civic_signs.board(g, "civic_1930", 3, (tx0 + tx1) / 2, y0 - 0.45, ze + 1.4, 0.7, w=min(0.7 * 8.0, tx1 - tx0 - 0.3))
    except Exception:  # noqa: BLE001
        pass
    cv.flag(g, ((tx0 + tx1) / 2, y0 + 1.0, ze + 6.9), 4.0, rng, col=jit(srgb("#2F5A3C"), rng, 0.04))
    # windows: bronze frames, blinds; the display windows behind the canopy; the loading door at the back
    for f in wins:
        g.push(f)
        tk.ribbon(g, bw - 1.2, 2.4, rng, bay=(bw - 1.2) / 3, frame=BRONZE, slot="m_brass", depth=0.8, sill=False, blinds=0.4)
        g.pop()
    for f in backw:
        g.push(f)
        pt.window(g, 2.4, 1.9, rng, kind="casement", panes=(3, 3), col=srgb("#2A2C2A"), head=None, with_sill=True)
        g.pop()
    g.push(shop)
    tk.shopfront(g, L0 - 1.0, zg - 0.2, rng, era="1930", col=jit(srgb("#141414"), rng, 0.02), fascia=0.6)
    g.pop()
    g.push(loading)
    pt.door(g, 3.6, 3.6, rng, col=jit(srgb("#3E4A3A"), rng, 0.05), frame_col=jit(srgb("#3E4A3A"), rng, 0.05), planks=True, steps=0, with_steps=False, worn=0.5)
    g.pop()
    # the canopy over the footway: a flat slab on hangers, black and bronze fascia, a soffit with lamps
    cz = zg - 0.2
    with g.paint("fascia", base=srgb("#141414"), slots=("m_paint",)):
        g.box((x0 + 0.2, y0 - 2.6, cz), (x1 - 0.2, y0 + 0.02, cz + 0.55), "m_paint", srgb("#141414"), bevel=True)
    g.box((x0 + 0.2, y0 - 2.62, cz + 0.2), (x1 - 0.2, y0 - 2.58, cz + 0.28), "m_brass", srgb("#B8923A"))
    g.add([(x0 + 0.25, y0 - 2.55, cz - 0.01), (x1 - 0.25, y0 - 2.55, cz - 0.01), (x1 - 0.25, y0 - 0.05, cz - 0.01), (x0 + 0.25, y0 - 0.05, cz - 0.01)], [(3, 2, 1, 0)],
          "nosnow_under", (0.8, 0.78, 0.72))
    for x in np.arange(x0 + 2.0, x1 - 1.9, 4.0):
        g.beam((x, y0 - 2.4, cz + 0.55), (x, y0 + 0.02, cz + 2.0), 0.05, 0.05, "m_iron", ik.IRON)
        g.box((x - 0.15, y0 - 1.4, cz - 0.08), (x + 0.15, y0 - 1.1, cz), "emit_window", (1, 1, 1))
    # the flat roof with a lift motor room and a water tank, a back yard of concrete
    tk.flat_roof(g, x0, y0, x1, y1, ze, rng, parapet=0.0, wall=0.25, seed=seed + 1, edges=())
    tk.plant_room(g, -3.0, 1.0, 3.0, 4.6, ze, 2.8, rng, slot="m_brick_red_stock", col=(0.95, 0.92, 0.9))
    g.anchor("door", (0.0, y0 - 1.0, 0.0))
    tk.lane(g, -16.0, -7.45, 16.0, y0 - 0.02, rng, slot="m_paving", col=(0.92, 0.9, 0.86), z=0.06, seed=seed + 2, puddles=0)
    tk.lane(g, -15.5, y1 + 0.02, 15.5, 7.45, rng, slot="m_paving_slab", col=(0.8, 0.8, 0.78), z=0.05, seed=seed + 3, puddles=1)
    return {"main": g, "plants": P, "age": 0.45}


def build_lido(seed=1937):
    """baths_1935_lido_a, 5 x 4 tiles (40 x 32 m), at the edge or in a park (front -Y to the road): an open-air lido of
    1937. A white rendered entrance block with a drum, a flagpole and the name in letters; behind it a pool of 33 x 14 m
    of turquoise water, a fountain cascade at one end and a stepped concrete diving stage at the other, white coping,
    sunbathing terraces, and rows of changing cubicles with doors painted in many colours along both sides under flat
    canopies. From above: a turquoise rectangle in a white frame, a ring of coloured doors."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"
    P = []
    ren = "m_plaster_white"
    W, D = 19.2, 15.2                      # the walls' half extents
    # the entrance block on -Y: a long low block with a drum in the middle
    ex0, ex1, ey0, ey1 = -10.0, 10.0, -11.8, -7.6
    esh = pt.Shell(ex0, ey0, ex1, ey1, -0.25, 4.6)
    eops = [esh.opening(0, s, 3.2, 1.1, 1.4, reveal=0.2) for s in (2.6, 6.4, 13.6, 17.4)]
    esh.build(g, lambda k, s, z: (ren, (1.0, 1.0, 0.98), vg.paint_alpha("render", 0)), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=5.0, top_dark=0.03), cell=2.0)
    tk.flat_roof(g, ex0, ey0, ex1, ey1, 4.6, rng, parapet=0.4, wall=0.22, parapet_slot=ren, parapet_col=(1.0, 1.0, 0.98), coping=ren, coping_col=(0.95, 0.95, 0.93),
                 seed=seed + 1)
    for f in eops:
        g.push(f)
        tk.ribbon(g, 3.2, 1.4, rng, bay=0.8, frame=srgb("#2E5A3C"), slot="m_iron", depth=0.5, blinds=0.2)
        g.pop()
    pt.band(g, esh, 4.2, 0.12, 0.05, ren, (0.92, 0.92, 0.9), walls=(0, 1, 3), bevel=False)
    pt.band(g, esh, 3.9, 0.12, 0.05, ren, (0.92, 0.92, 0.9), walls=(0, 1, 3), bevel=False)
    # the drum: a glazed cylinder over the turnstiles, a flat lid, the name on its front
    dc = (0.0, ey0 - 0.2)
    g.lathe([(3.0, -0.2), (3.0, 1.2)], 20, ren, (1.0, 1.0, 0.98), center=(dc[0], dc[1], 0.0), arc=(180.0, 360.0), cap_ends=False)
    g.lathe([(2.9, 1.2), (2.9, 5.6)], 20, "glass_window", (1, 1, 1), center=(dc[0], dc[1], 0.0), arc=(180.0, 360.0), cap_ends=False)
    g.lathe([(2.4, 1.2), (2.4, 5.6)], 20, "nosnow_interior", (0.04, 0.04, 0.04), center=(dc[0], dc[1], 0.0), arc=(180.0, 360.0), cap_ends=False)
    for k in range(11):
        a = math.radians(180 + 18 * k)
        p0 = np.array([dc[0] + 2.95 * math.cos(a), dc[1] + 2.95 * math.sin(a), 1.2])
        g.beam(p0, p0 + Z * 4.4, 0.06, 0.08, "m_iron", srgb("#2E5A3C"), up=(math.cos(a), math.sin(a), 0))
    g.lathe([(3.3, 5.6), (3.3, 6.1), (0.0, 6.1)], 20, ren, (1.0, 1.0, 0.98), center=(dc[0], dc[1], 0.0), arc=(180.0, 360.0), cap_ends=False)
    g.add([(dc[0] - 3.3, dc[1], 6.1), (dc[0] + 3.3, dc[1], 6.1), (dc[0] + 3.3, dc[1], 5.6), (dc[0] - 3.3, dc[1], 5.6)], [(0, 1, 2, 3)], ren, (1.0, 1.0, 0.98))
    try:
        import civic_signs
        g.push(vg.translate(0.0, dc[1] - 3.32, 0.0))
        civic_signs.board(g, "civic_1930", 2, 0.0, 0.0, 5.65, 0.42, w=2.6)
        g.pop()
    except Exception:  # noqa: BLE001
        pass
    cv.flag(g, (0.0, dc[1], 6.1), 4.5, rng, col=jit(srgb("#2A4A8A"), rng, 0.04))
    g.anchor("door", (0.0, ey0 - 3.6, 0.0))
    # the boundary walls, white render with a coping
    for (a, b) in (((-W, ey1), (-W, D)), ((-W, D), (W, D)), ((W, D), (W, ey1))):
        g.beam((a[0], a[1], 1.1), (b[0], b[1], 1.1), 0.3, 2.6, ren, (1.0, 1.0, 0.98), up=Z, bevel=True)
        g.beam((a[0], a[1], 2.45), (b[0], b[1], 2.45), 0.4, 0.12, ren, (0.92, 0.92, 0.9), up=Z, bevel=True)
    # terraces of pale concrete flags round the pool, the pool itself with a white coping
    px, py0, py1 = 15.5, -4.2, 8.4
    for k, (ax0, ay0, ax1, ay1) in enumerate(((-W + 0.15, ey1, W - 0.15, py0 - 0.5), (-W + 0.15, py1 + 0.5, W - 0.15, D - 0.15),
                                              (-W + 0.15, py0 - 0.5, -px - 0.5, py1 + 0.5), (px + 0.5, py0 - 0.5, W - 0.15, py1 + 0.5))):
        tk.lane(g, ax0, ay0, ax1, ay1, rng, slot="m_paving_slab", col=(1.0, 0.99, 0.95), z=0.06, seed=seed + 2 + k, puddles=1 if k < 2 else 0, water=(0.6, 0.62, 0.62))
    water = jit(srgb("#4FA4B4"), rng, 0.03)
    g.add([(-px, py0, 0.02), (px, py0, 0.02), (px, py1, 0.02), (-px, py1, 0.02)], [(0, 1, 2, 3)], "nosnow_pool_water", water)
    for k in range(5):                         # the lane ropes' floats as dotted lines on the water
        y = py0 + (py1 - py0) * (k + 1) / 6
        g.box((-px + 0.5, y - 0.05, 0.02), (px - 0.5, y + 0.05, 0.07), "m_matte", srgb("#C8342A") if k % 2 else srgb("#E6E2D6"))
    for (a, b) in (((-px - 0.5, py0 - 0.5), (px + 0.5, py0)), ((-px - 0.5, py1), (px + 0.5, py1 + 0.5)), ((-px - 0.5, py0), (-px, py1)), ((px, py0), (px + 0.5, py1))):
        g.box((a[0], a[1], -0.05), (b[0], b[1], 0.16), "m_ashlar_trim", (1.08, 1.08, 1.06), bevel=True)
    # the diving stage at +X: three stepped concrete platforms on a fin, ladders
    for k, (zt, out) in enumerate(((1.0, 1.0), (3.0, 1.6), (5.0, 2.2))):
        g.box((px + 0.7 - out, -1.0 + k * 0.4, zt - 0.2), (px + 1.6, 1.0 - k * 0.4, zt), "m_stone_concrete_white", (1.0, 1.0, 1.0), bevel=True)
    g.box((px + 0.9, -0.25, 0.0), (px + 1.7, 0.25, 5.0), "m_stone_concrete_white", (1.0, 1.0, 1.0), bevel=True)
    # the cascade fountain at -X: three tiers, water spilling (a white sheet)
    for k, (r, z) in enumerate(((1.8, 0.6), (1.2, 1.3), (0.7, 1.9))):
        g.lathe([(r, z - 0.3), (r, z), (0.0, z)], 12, "m_stone_concrete_white", (1.0, 1.0, 1.0), center=(-px - 1.5, 2.1, 0.0))
        g.lathe([(r + 0.05, z - 0.02), (r + 0.25, z - 0.6)], 12, "m_matte", (0.85, 0.9, 0.92), center=(-px - 1.5, 2.1, 0.0), cap_ends=False)
    g.anchor("fountain", (-px - 1.5, 2.1, 2.2))
    # the changing cubicles along both long sides: a row of doors in many colours under a flat canopy
    cols = [srgb(h) for h in ("#C8342A", "#2A5AA0", "#E0B42A", "#3E7A4A", "#E6E2D6", "#D2662A", "#2F7F86")]
    for sy in (-1, 1):
        yb = (py1 + 4.4) if sy > 0 else (py0 - 3.6)
        yf = yb - sy * 1.8
        xs = np.arange(-15.0, 15.01, 1.0)
        if sy < 0:
            for (xa, xb) in ((-15.5, -10.4), (10.4, 15.5)):
                _cubicle_row(g, rng, xa, xb, yb, sy, ren, cols)
            continue
        g.box((-15.5, min(yb, yb + sy * 0.2), -0.1), (15.5, max(yb, yb + sy * 0.2), 2.3), ren, (1.0, 1.0, 0.98))
        g.box((-15.6, min(yf - sy * 0.6, yb + sy * 0.2), 2.3), (15.6, max(yf - sy * 0.6, yb + sy * 0.2), 2.45), ren, (0.96, 0.96, 0.94), bevel=True)
        for i, x in enumerate(xs[:-1]):
            c = jit(cols[(i * 3 + (sy > 0)) % len(cols)], rng, 0.05)
            with g.paint("door", unit=1 + i % 7, base=c, slots=("m_paint",)):
                g.box((x + 0.06, min(yf, yf + sy * 0.04), 0.25), (x + 0.94, max(yf, yf + sy * 0.04), 2.0), "m_paint", c)
            g.box((x - 0.04, min(yf, yb), 0.0), (x + 0.04, max(yf, yb), 2.3), ren, (0.98, 0.98, 0.96))
        g.box((-15.5, min(yf, yb), 2.25), (15.5, max(yf, yb), 2.3), ren, (0.96, 0.96, 0.94))
    # deck chairs and towels on the terraces
    for k in range(18):
        x = rng.uniform(-15.0, 15.0)
        y = rng.choice((py0 - 1.6, py1 + 1.6)) + rng.uniform(-0.4, 0.4)
        c = jit(rng.choice(cols), rng, 0.06)
        g.push(vg.translate(x, y, 0.07) @ vg.rot_z(rng.uniform(-20, 20)))
        if k % 2:
            g.box((-0.35, -0.8, 0.0), (0.35, 0.8, 0.012), "m_matte", c)
        else:
            g.add([(-0.28, -0.6, 0.35), (0.28, -0.6, 0.35), (0.28, 0.3, 0.12), (-0.28, 0.3, 0.12)], [(0, 1, 2, 3)], "m_matte", c)
            g.add([(-0.28, 0.3, 0.12), (0.28, 0.3, 0.12), (0.28, 0.75, 0.75), (-0.28, 0.75, 0.75)], [(0, 1, 2, 3)], "m_matte", c)
        g.pop()
    return {"main": g, "plants": P, "age": 0.45}


def build_school_1935(seed=1935):
    """school_1935_a, 5 x 3 tiles (40 x 24 m), front (-Y) to the road over its playground: a county elementary school of
    1935. A tall assembly hall in the middle under a hipped clay roof with a little lead clock turret and the school's
    name, long single-storey classroom wings either side with whole walls of steel windows facing the playground (light
    and air), a flat veranda canopy along them on slim posts, brown brick with a stone plinth, a tarmac playground with
    white lines and a low wall with railings, a bicycle shed. From above: three hipped red roofs in a line, a turret, a
    big lined playground."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1930"
    P = []
    brick, bt = rng.choice([("m_brick_red_stock", (0.98, 0.95, 0.93)), ("m_brick_wirecut", (1.0, 0.98, 0.96))])
    soot = cv.soot(z_top=9.0, top_dark=0.04)
    # the hall
    hx0, hx1, hy0, hy1, hz = -5.2, 5.2, -2.4, 8.4, 7.4
    hsh = pt.Shell(hx0, hy0, hx1, hy1, -0.25, hz)
    hw = [hsh.opening(k, s, 1.6, 2.2, 4.4, reveal=0.3) for k in (1, 3) for s in (2.0, 5.4, 8.8)]
    hf = hsh.opening(0, 5.2, 4.6, 3.0, 3.4, reveal=0.3)
    hd = hsh.opening(0, 5.2, 2.2, 0.0, 2.6, reveal=0.35)
    hsh.build(g, (brick, bt), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
    pt.band(g, hsh, 0.0, 0.6, 0.06, "m_ashlar_trim", DRESS)
    pt.band(g, hsh, hz - 0.3, 0.3, 0.12, "m_ashlar_trim", DRESS)
    zr = cv.hipped_roof(g, hx0, hx1, hy0, hy1, hz, 45.0, rng, slot="m_roof_clay_b", col=(1.0, 0.96, 0.94), oh=0.4)
    sash = jit(srgb("#E6E2D6"), rng, 0.03)
    for f in hw:
        g.push(f)
        pt.window(g, 1.6, 4.4, rng, kind="casement", panes=(3, 8), col=sash, head="stone", with_sill=True)
        g.pop()
    g.push(hf)
    pt.window(g, 4.6, 3.4, rng, kind="casement", panes=(6, 5), col=sash, head="stone")
    g.pop()
    g.push(hd)
    pt.door(g, 2.2, 2.6, rng, col=jit(srgb("#2E5A3C"), rng, 0.05), frame_col=sash, panels=6, steps=1)
    g.pop()
    g.anchor("door", (0.0, hy0 - 1.0, 0.0))
    try:
        import civic_signs
        civic_signs.board(g, "civic_1930", 1, 0.0, hy0 - 0.03, 2.75, 0.3, w=2.4)
    except Exception:  # noqa: BLE001
        pass
    # the clock turret on the hall's roof: a square louvred stage, a clock face to the front, a lead dome, a vane
    tz = zr - 0.8
    g.box((-0.9, 2.1, tz), (0.9, 3.9, tz + 2.2), "m_paint", jit(srgb("#E6E2D6"), rng, 0.03), bevel=True)
    for k in range(4):
        g.box((-0.92, 2.08, tz + 1.6 + k * 0.15), (0.92, 3.92, tz + 1.66 + k * 0.15), "m_paint", (0.2, 0.2, 0.2))
    g.push(vg.translate(0.0, 2.08, 0.0))
    cv.clock_face(g, 0.0, 0.0, tz + 1.0, 0.45, rng, dial=srgb("#E6E2D6"))
    g.pop()
    g.anchor("bell", (0.0, 3.0, tz + 1.7))
    g.lathe([(1.15, 0.0), (1.0, 0.3), (0.6, 0.85), (0.2, 1.15), (0.0, 1.25)], 12, "m_matte", jit(cv.LEAD, rng, 0.04), center=(0.0, 3.0, tz + 2.2), cap_ends=False)
    g.lathe([(0.0, 0.0), (0.04, 0.0), (0.03, 1.0), (0.0, 1.05)], 6, "m_iron", ik.IRON, center=(0.0, 3.0, tz + 3.4))
    g.box((-0.02, 2.65, tz + 4.1), (0.02, 3.35, tz + 4.2), "m_brass", mats.BRASS)
    # the classroom wings
    for sgn in (-1, 1):
        wx0, wx1 = (-19.0, hx0) if sgn < 0 else (hx1, 19.0)
        wy0, wy1, wz = 0.2, 7.6, 4.2
        wsh = pt.Shell(wx0, wy0, wx1, wy1, -0.25, wz)
        L = wx1 - wx0
        front = [wsh.opening(0, L * (i + 0.5) / 4, L / 4 - 0.9, 0.8, 2.9, reveal=0.2) for i in range(4)]
        back = [wsh.opening(2, L * (i + 0.5) / 4, 2.2, 1.2, 1.9, reveal=0.25) for i in range(4)]
        endw = wsh.opening(3 if sgn < 0 else 1, 3.7, 1.0, 0.0, 2.2, reveal=0.25)
        wsh.build(g, (brick, bt), walls=(0, 2, 3) if sgn < 0 else (0, 1, 2), uvoff=(rng.uniform(0, 2), 0), shade=soot, cell=2.0)
        pt.band(g, wsh, 0.0, 0.6, 0.06, "m_ashlar_trim", DRESS, walls=(0, 2, 3) if sgn < 0 else (0, 1, 2))
        cv.hipped_roof(g, wx0 - (0.0 if sgn < 0 else 1.0), wx1 + (1.0 if sgn < 0 else 0.0), wy0, wy1, wz, 40.0, rng, slot="m_roof_clay_b", col=(1.0, 0.96, 0.94), oh=0.35,
                       hips=(sgn < 0, sgn > 0))
        for f in front:
            g.push(f)
            pt.window(g, L / 4 - 0.9, 2.9, rng, kind="casement", panes=(8, 4), col=sash, head=None, with_sill=True)
            g.pop()
        for f in back:
            g.push(f)
            pt.window(g, 2.2, 1.9, rng, kind="casement", panes=(4, 3), col=sash, head=None)
            g.pop()
        g.push(endw)
        pt.door(g, 1.0, 2.2, rng, col=jit(srgb("#2E5A3C"), rng, 0.05), frame_col=sash, panels=4, steps=1)
        g.pop()
        # the veranda: a flat canopy on slim steel posts along the playground front
        vy = wy0 - 2.0
        g.box((wx0 + 0.3, vy, 3.1), (wx1 - 0.3, wy0 + 0.02, 3.25), "m_stone_concrete_white", (0.95, 0.95, 0.93), bevel=True)
        with g.paint("accent", base=srgb("#2E5A3C"), slots=("m_paint",)):
            g.box((wx0 + 0.3, vy - 0.02, 3.0), (wx1 - 0.3, vy + 0.1, 3.3), "m_paint", srgb("#2E5A3C"))
            for x in np.arange(wx0 + 0.6, wx1 - 0.5, 2.6):
                g.box((x - 0.05, vy + 0.1, 0.0), (x + 0.05, vy + 0.2, 3.05), "m_paint", srgb("#2E5A3C"))
        g.box((wx0 + 0.3, vy, -0.1), (wx1 - 0.3, wy0, 0.08), "m_paving_slab", (0.85, 0.85, 0.83))
    # the playground: tarmac with white lines (a netball court, hopscotch), a low wall and railings, gates
    tk.lane(g, -19.4, -11.4, 19.4, -2.0, rng, slot="m_paving_gravel", col=(0.42, 0.42, 0.43), z=0.04, seed=seed + 3, puddles=2, water=(0.35, 0.35, 0.37))
    white = (1.5, 1.5, 1.45)

    def ln(a, b):
        a, b = np.array(a, float), np.array(b, float)
        t = (b - a) / np.linalg.norm(b - a)
        n = np.array([-t[1], t[0]]) * 0.05
        g.add([(*(a - n), 0.06), (*(b - n), 0.06), (*(b + n), 0.06), (*(a + n), 0.06)], [(0, 1, 2, 3)], "m_matte", white)
    cx0, cx1, cy0, cy1 = -15.0, 0.0, -10.4, -3.4
    for (a, b) in (((cx0, cy0), (cx1, cy0)), ((cx1, cy0), (cx1, cy1)), ((cx1, cy1), (cx0, cy1)), ((cx0, cy1), (cx0, cy0)), ((-10.0, cy0), (-10.0, cy1)), ((-5.0, cy0), (-5.0, cy1))):
        ln(a, b)
    for k in range(8):
        y = -9.8 + k * 0.6
        ln((4.0, y), (4.6, y))
        ln((4.0, y), (4.0, y + 0.6))
        ln((4.6, y), (4.6, y + 0.6))
    cv.railing(g, (-19.3, -11.2), (19.3, -11.2), h=1.1, gate=(16.5, 19.5), rng=rng, wall_slot=brick, wall_col=bt, dwarf=0.7)
    for x in (-19.3, 19.3):
        cv.railing(g, (x, -11.2), (x, -2.2), h=1.1, rng=rng, wall_slot=brick, wall_col=bt, dwarf=0.7)
    # the bicycle shed by the gate: a corrugated lean-to with a row of bicycle stands
    ik.corrugated(g, (10.0, -10.8, 2.3), (10.0, -8.6, 2.0), (16.0, -8.6, 2.0), col=(0.8, 0.78, 0.76))
    for x in (10.2, 13.0, 15.8):
        g.box((x - 0.05, -8.7, 0.0), (x + 0.05, -8.6, 2.0), "m_iron", ik.IRON)
        g.box((x - 0.05, -10.8, 0.0), (x + 0.05, -10.7, 2.3), "m_iron", ik.IRON)
    tk.lane(g, -19.4, 8.0, 19.4, 11.4, rng, slot="m_paving_slab", col=(0.8, 0.8, 0.78), z=0.04, seed=seed + 4, puddles=1)
    return {"main": g, "plants": P, "age": 0.45}
