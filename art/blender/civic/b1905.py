"""Brick and Steam, late (1895-1917): the Edwardian additions to the town centre that every later era keeps.

hotel_1890_station_a   the station hotel: five storeys under French pavilion roofs, a porte-cochere, rows of stacks
post_1905_a            the head post office: red brick and white stone, a cupola on the corner, the royal-free name panel
library_1905_a         the free library: Edwardian baroque, a copper dome over the entrance, tall reading-room windows
police_1890_a          the police station: brick with stone bands, a blue lamp over the door, a yard with a cell block
"""
import math
import random

import numpy as np

import cv
from cv import Z, jit, srgb, mats, vg, pt, rf, tk, ik, DRESS

import church

PORTLAND = (1.12, 1.1, 1.06)          # pale Portland stone dressings: m_ashlar_trim tinted up
IRON_G = srgb("#2E4A3A")


def _mansard(g, x0, x1, y0, y1, z0, h, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), steep=72.0, top=15.0):
    """A French pavilion (mansard) roof over a rectangle: a steep lower slope, a shallow top, all four sides, as lapped
    courses; returns the top's height. Iron cresting round the top."""
    ins = h / math.tan(math.radians(steep))
    zt = z0 + h
    a0 = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)]
    a1 = [(x0 + ins, y0 + ins, zt), (x1 - ins, y0 + ins, zt), (x1 - ins, y1 - ins, zt), (x0 + ins, y1 - ins, zt)]
    for k in range(4):
        cv._strips(g, a0[k], a0[(k + 1) % 4], a1[k], a1[(k + 1) % 4], rng, slot, col, gauge=0.22)
    W = min(x1 - x0, y1 - y0) / 2 - ins
    zr = zt + W * math.tan(math.radians(top))
    cx0, cx1, cy0, cy1 = x0 + ins, x1 - ins, y0 + ins, y1 - ins
    if (x1 - x0) >= (y1 - y0):
        r0, r1 = (cx0 + W, (cy0 + cy1) / 2, zr), (cx1 - W, (cy0 + cy1) / 2, zr)
    else:
        r0, r1 = ((cx0 + cx1) / 2, cy0 + W, zr), ((cx0 + cx1) / 2, cy1 - W, zr)
    c = [(cx0, cy0, zt), (cx1, cy0, zt), (cx1, cy1, zt), (cx0, cy1, zt)]
    if (x1 - x0) >= (y1 - y0):
        cv._strips(g, c[0], c[1], r0, r1, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
        cv._strips(g, c[2], c[3], r1, r0, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
        cv._strips(g, c[1], c[2], r1, r1, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
        cv._strips(g, c[3], c[0], r0, r0, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
    else:
        cv._strips(g, c[1], c[2], r0, r1, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
        cv._strips(g, c[3], c[0], r1, r0, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
        cv._strips(g, c[0], c[1], r0, r0, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
        cv._strips(g, c[2], c[3], r1, r1, rng, "m_zinc", (0.55, 0.57, 0.6), gauge=1.0)
    for k in range(4):
        cv.cresting(g, c[k][:2], c[(k + 1) % 4][:2], zt, h=0.5, step=0.7)
    return zt, ins


def _dormer(g, x, y_face, z, rng, w=1.0, h=1.4, out=(0, -1), slot="m_roof_slate_b"):
    """A pedimented dormer on a mansard: a little stone-framed window with a segmental pediment, facing `out`."""
    ang = math.degrees(math.atan2(out[1], out[0])) + 90.0
    g.push(vg.translate(x, y_face, z) @ vg.rot_z(ang))
    g.box((-w / 2 - 0.15, -0.1, 0.0), (w / 2 + 0.15, 0.9, h + 0.15), "m_ashlar_trim", PORTLAND, bevel=True)
    pt.window(g, w, h, rng, kind="sash", panes=(1, 2), col=mats.WHITE, head=None, with_sill=False, set_back=0.0)
    g.extrude([(-w / 2 - 0.3, -0.12, h + 0.15), (w / 2 + 0.3, -0.12, h + 0.15), (0.0, -0.12, h + 0.6)], (0, 1.0, 0), "m_ashlar_trim", PORTLAND, bevel=True)
    g.pop()


def build_station_hotel(seed=1888):
    """hotel_1890_station_a, 4 x 3 tiles (32 x 24 m), on the station square (front -Y): the railway hotel of 1888. Four
    storeys of red brick with pale stone bands and window dressings over a rusticated stone ground floor, and a fifth in
    steep slate mansards with pedimented dormers: two corner pavilions and a central one higher still, each under its own
    pavilion roof with iron cresting; a glazed porte-cochere on iron columns at the door, the hotel's name in gilt, many
    tall stacks, a flag. From above: three slate pavilion roofs with grey zinc tops, a forest of chimneys."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = "m_brick_red", (0.98, 0.94, 0.92)
    x0, x1, y0, y1 = -15.0, 15.0, -6.4, 8.4
    floors = [0.0, 4.4, 7.8, 11.0]
    ze = 14.2
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    L0, L1 = x1 - x0, y1 - y0
    ops = []
    for k, L in ((0, L0), (1, L1), (2, L0), (3, L1)):
        n = int(L / (2.6 if k == 0 else 3.8))
        for i in range(n):
            s = L * (i + 0.5) / n
            if k == 0 and abs(s - L0 / 2) < 2.0:
                continue
            ops.append(("ground", sh.opening(k, s, 1.3, 1.0, 2.6, arch="round", rise=0.65, reveal=0.32)))
            for j, zf in enumerate(floors[1:]):
                ops.append((("first", "second", "third")[j], sh.opening(k, s, 1.2, zf + 0.8, 2.2 - 0.25 * j, reveal=0.28)))
    door = sh.opening(0, L0 / 2, 2.2, 0.0, 2.9, arch="round", rise=1.1, reveal=0.5)
    st = (1.04, 1.02, 0.98)

    def mat(k, s, z):
        return ("m_stone_ashlar", st) if z < floors[1] else (brick, bt)
    sh.build(g, mat, zsplit=floors[1:], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze + 5.0, top_dark=0.12), cell=2.0, bevel=False)
    for zf in floors[1:]:
        pt.band(g, sh, zf - 0.3, 0.3, 0.12, "m_ashlar_trim", PORTLAND)
    pt.band(g, sh, ze - 0.5, 0.5, 0.35, "m_ashlar_trim", PORTLAND)
    pt.quoins(g, sh, corners=(0, 1, 2, 3), z0=floors[1], z1=ze - 0.5, col=PORTLAND, size=(0.6, 0.32, 0.42))
    # the mansards: a long middle roof between three pavilions (two at the ends, one higher in the middle)
    zt, ins = _mansard(g, x0 + 7.0, x1 - 7.0, y0 + 0.3, y1 - 0.3, ze, 3.4, rng)
    for (px0, px1, h) in ((x0 - 0.2, x0 + 7.2, 4.4), (x1 - 7.2, x1 + 0.2, 4.4), (-3.6, 3.6, 6.2)):
        if h > 5:
            # the middle pavilion stands on a raised attic storey of brick
            g.box((px0, y0 - 0.25, ze - 0.2), (px1, y0 + 6.0, ze + 1.6), brick, bt)
            pt_z = ze + 1.6
            g.box((px0 - 0.15, y0 - 0.4, pt_z - 0.25), (px1 + 0.15, y0 + 6.1, pt_z), "m_ashlar_trim", PORTLAND, bevel=True)
            _mansard(g, px0, px1, y0 - 0.25, y0 + 6.0, pt_z, h - 1.6, rng)
        else:
            _mansard(g, px0, px1, y0 - 0.2, y1 + 0.2, ze, h, rng)
    for x in np.arange(x0 + 2.0, x1 - 1.0, 3.2):
        if abs(x) < 4.2:
            continue
        _dormer(g, x, y0 + ins * 0.5 + (0.0 if abs(x) < 8 else -0.1), ze + 0.7, rng)
        _dormer(g, -x, y1 - ins * 0.5, ze + 0.7, rng, out=(0, 1))
    # the stacks: tall, in rows on the party lines between the rooms
    for k, x in enumerate((-10.5, -6.5, 6.5, 10.5)):
        for y in (y0 + 2.6, y1 - 2.6):
            g.box((x - 0.45, y - 1.1, ze + 2.0), (x + 0.45, y + 1.1, ze + 6.2), brick, bt, bevel=True)
            g.box((x - 0.55, y - 1.2, ze + 6.0), (x + 0.55, y + 1.2, ze + 6.25), "m_ashlar_trim", PORTLAND)
            for j in range(4):
                g.lathe([(0.12, 0.0), (0.12, 0.5), (0.16, 0.6), (0.0, 0.6)], 8, "m_brick_red", srgb("#9A5A3A"), center=(x, y - 0.75 + j * 0.5, ze + 6.25))
        g.anchor(f"chimney_{'abcd'[k]}", (x, y0 + 2.6, ze + 6.9))
    cv.flag(g, (0.0, y0 + 2.8, ze + 6.4), 4.5, rng, col=jit(srgb("#7A1E22"), rng, 0.04))
    # the windows: round-headed in the stone ground floor, dressed and corniced above
    sash = jit(srgb("#E8E2D2"), rng, 0.03)
    for kind, f in ops:
        g.push(f)
        if kind == "ground":
            cv.arched_sash(g, 1.3, 2.6, 0.65, rng, col=sash, panes=(1, 2), keystone=True, head_col=PORTLAND)
        else:
            w = 1.2
            h = 2.2 - 0.25 * ("first", "second", "third").index(kind)
            pt.window(g, w, h, rng, kind="sash", panes=(1, 1), col=sash, head="stone", sill_col=PORTLAND,
                      interior=rng.choice(["curtains", "lace", "both", "blind"]))
            if kind == "first":
                g.box((-w / 2 - 0.25, -0.28, h + 0.12), (w / 2 + 0.25, 0.05, h + 0.3), "m_ashlar_trim", PORTLAND, bevel=True)
        g.pop()
    g.push(door)
    pt.door(g, 2.2, 2.9, rng, col=jit(srgb("#3A2618"), rng, 0.05), frame_col=jit(srgb("#3A2618"), rng, 0.05), panels=6, steps=0, with_steps=False)
    g.pop()
    # the porte-cochere: a glazed iron canopy on four columns over the door, the name in gilt on its fascia
    iron = jit(srgb("#2E4A3A"), rng, 0.04)
    with g.paint("iron", base=iron, slots=("m_iron", "m_paint")):
        for sx in (-1, 1):
            for yy in (y0 - 4.6, y0 - 0.6):
                g.lathe([(0.14, 0.0), (0.09, 0.3), (0.08, 3.6), (0.16, 3.8), (0.0, 3.8)], 8, "m_iron", iron, center=(sx * 3.2, yy, 0.0))
        g.box((-3.5, y0 - 4.9, 3.8), (3.5, y0 + 0.02, 4.0), "m_iron", iron)
        g.box((-3.55, y0 - 4.95, 4.0), (3.55, y0 - 4.85, 4.7), "m_paint", jit(srgb("#1E2A24"), rng, 0.04))
    g.add([(-3.4, y0 - 4.8, 4.05), (3.4, y0 - 4.8, 4.05), (3.4, y0, 4.6), (-3.4, y0, 4.6)], [(0, 1, 2, 3)], "glass_window")
    import civic_signs
    civic_signs.board(g, "civic_1905", 0, 0.0, y0 - 4.96, 4.12, 0.5, w=4.0)
    g.anchor("door", (0.0, y0 - 2.0, 0.0))
    tk.lane(g, -15.4, -11.4, 15.4, y0 - 0.02, rng, slot="m_paving", col=(0.92, 0.9, 0.86), z=0.06, seed=seed + 1, puddles=1)
    tk.lane(g, -15.4, y1 + 0.02, 15.4, 11.4, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 2, puddles=1)
    for x in (-8.0, 8.0):
        cv.lamp_standard(g, x, -10.8, rng, h=4.0)
    return {"main": g, "plants": P, "age": 0.7}


def build_post_office(seed=1906):
    """post_1905_a, 2 x 2 tiles (16 x 16 m) on a corner of the high street (corner at -X/-Y; the +X wall a party wall,
    strict=False): the head post office of 1906 in Edwardian baroque. Bright red brick in broad bands with white Portland
    stone, a rusticated stone ground floor with big round-arched windows, a canted corner with the door and an open
    cupola over it in green copper, a deep cornice and a balustrade, a slate roof, the name in gilt letters, a pillar box by
    the door. From above: a red-and-white corner block with a green cupola."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = "m_brick_red_stock", (1.05, 0.98, 0.95)
    x0, x1, y0, y1 = -6.8, 7.6, -6.3, 4.0
    zg, ze = 5.0, 11.6
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    L0, L3 = x1 - x0, y1 - y0
    ops = []
    for k, ss in ((0, (4.2, 7.6, 11.0)), (3, (L3 - 4.2, L3 - 7.6))):
        for s in ss:
            ops.append(("hall", sh.opening(k, s, 2.0, 0.8, 3.0, arch="round", rise=1.0, reveal=0.4)))
            ops.append(("first", sh.opening(k, s, 1.3, zg + 1.0, 2.2, reveal=0.3)))
            ops.append(("second", sh.opening(k, s, 1.2, zg + 4.0, 1.5, reveal=0.28)))
    for s in (3.0, 7.0, 11.0):
        for zz in (1.0, zg + 1.0, zg + 4.0):
            ops.append(("back", sh.opening(2, s, 1.1, zz, 1.6, reveal=0.26)))

    def mat(k, s, z):
        if k in (1, 2):
            return ("m_brick_red", (0.9, 0.86, 0.84))
        if z < zg:
            return ("m_stone_ashlar", (1.1, 1.08, 1.04))
        return (brick, bt)
    sh.build(g, mat, zsplit=[zg, zg + 1.6, zg + 3.2], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze + 3, top_dark=0.08), cell=2.0)
    for z in (zg + 1.55, zg + 3.15):                     # Portland stone bands across the brick
        pt.band(g, sh, z, 0.32, 0.03, "m_ashlar_trim", PORTLAND, walls=(0, 3), bevel=False)
    pt.band(g, sh, zg - 0.3, 0.35, 0.16, "m_ashlar_trim", PORTLAND, walls=(0, 3))
    pt.band(g, sh, ze - 0.6, 0.6, 0.5, "m_ashlar_trim", PORTLAND, walls=(0, 3))
    pt.quoins(g, sh, corners=(0,), z0=zg, z1=ze - 0.6, col=PORTLAND, size=(0.6, 0.32, 0.42))
    import b1880
    b1880._balustrade(g, (x0 + 3.0, y0 - 0.15), (x1 - 0.3, y0 - 0.15), ze + 0.05, rng, col=PORTLAND)
    b1880._balustrade(g, (x0 - 0.15, y1 - 0.3), (x0 - 0.15, y0 + 3.0), ze + 0.05, rng, col=PORTLAND)
    cv.hipped_roof(g, x0 + 0.4, x1, y0 + 0.4, y1, ze + 0.1, 30.0, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=-0.1, hips=(True, False))
    # the corner: a canted stone entrance bay carried up, the open cupola on it
    cx, cy = x0 + 1.2, y0 + 1.2
    g.prism([(x0 - 0.3, y0 + 2.6), (x0 - 0.3, y0 + 0.9), (x0 + 0.9, y0 - 0.3), (x0 + 2.6, y0 - 0.3), (x0 + 2.6, y0 + 2.6)], -0.2, ze + 0.9, "m_stone_ashlar",
             (1.1, 1.08, 1.04), bevel=True)
    a, b = np.array([x0 - 0.3, y0 + 0.9]), np.array([x0 + 0.9, y0 - 0.3])
    m = (a + b) / 2
    nrm = np.array([-1.0, -1.0]) / math.sqrt(2)
    g.push(vg.frame((m[0] + nrm[0] * 0.01, m[1] + nrm[1] * 0.01, 0.0), (b[0] - a[0], b[1] - a[1], 0.0), None))
    g.box((-0.75, -0.02, 0.0), (0.75, 0.1, 2.9), "nosnow_interior", mats.DARK)
    pt.door(g, 1.4, 2.6, rng, col=jit(srgb("#3A2618"), rng, 0.05), frame_col=jit(srgb("#3A2618"), rng, 0.05), panels=6, steps=1)
    g.box((-0.9, -0.3, 3.0), (0.9, 0.0, 3.25), "m_ashlar_trim", PORTLAND, bevel=True)
    g.pop()
    zc = ze + 0.9
    for k in range(8):                       # the open cupola: eight columns, a drum, a copper dome
        an = 2 * math.pi * k / 8
        g.lathe([(0.12, 0.0), (0.1, 2.0), (0.16, 2.1), (0.0, 2.1)], 6, "m_ashlar_trim", PORTLAND, center=(cx + 1.1 * math.cos(an), cy + 1.1 * math.sin(an), zc))
    g.lathe([(1.45, 0.0), (1.45, 0.3), (0.0, 0.3)], 16, "m_ashlar_trim", PORTLAND, center=(cx, cy, zc - 0.3))
    g.lathe([(1.35, 2.1), (1.35, 2.45), (0.0, 2.45)], 16, "m_ashlar_trim", PORTLAND, center=(cx, cy, zc))
    g.lathe([(1.3, 0.0), (1.2, 0.5), (0.9, 1.05), (0.5, 1.45), (0.2, 1.62), (0.0, 1.66)], 16, "m_matte", jit(cv.VERDIGRIS, rng, 0.04), center=(cx, cy, zc + 2.45),
            cap_ends=False)
    g.lathe([(0.0, 0.0), (0.08, 0.05), (0.05, 0.5), (0.12, 0.6), (0.0, 0.85)], 8, "m_brass", mats.BRASS, center=(cx, cy, zc + 4.1))
    g.anchor("door", (x0 - 0.6, y0 - 0.6, 0.0))
    # the name over the front's middle bay, gilt on stone
    import civic_signs
    civic_signs.board(g, "civic_1905", 1, x0 + 7.6, y0 - 0.03, ze - 1.2, 0.5, w=4.0)
    sash = jit(srgb("#E8E2D2"), rng, 0.03)
    for kind, f in ops:
        g.push(f)
        if kind == "hall":
            cv.arched_sash(g, 2.0, 3.0, 1.0, rng, col=sash, panes=(2, 3), keystone=True, head_col=PORTLAND)
        elif kind == "first":
            pt.window(g, 1.3, 2.2, rng, kind="sash", panes=(1, 2), col=sash, head="stone", sill_col=PORTLAND, interior=rng.choice(["blind", None]))
            g.extrude([(-0.9, -0.28, 2.35), (0.9, -0.28, 2.35), (0.0, -0.28, 2.85)], (0, 0.33, 0), "m_ashlar_trim", PORTLAND, bevel=True)
        elif kind == "second":
            pt.window(g, 1.2, 1.5, rng, kind="sash", panes=(1, 2), col=sash, head="keystone", sill_col=PORTLAND)
        else:
            pt.window(g, 1.1, 1.6, rng, kind="sash", panes=(2, 2), col=sash, head="arch", brick="m_brick_red", worn=0.3)
        g.pop()
    # the pillar box by the door, red: the street's brightest dot
    pbx, pby = x0 + 3.6, y0 - 0.75
    red = jit(srgb("#B8281E"), rng, 0.03)
    g.lathe([(0.0, 0.0), (0.27, 0.0), (0.27, 0.12), (0.24, 0.16), (0.24, 1.3), (0.28, 1.36), (0.26, 1.46), (0.14, 1.58), (0.0, 1.62)], 14, "m_paint", red,
            center=(pbx, pby, 0.05))
    g.box((pbx - 0.12, pby - 0.26, 1.08), (pbx + 0.12, pby - 0.22, 1.14), "m_paint", (0.02, 0.02, 0.02))
    tk.lane(g, -7.45, -7.45, 7.45, y0 - 0.02, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.06, seed=seed + 4, puddles=1)
    tk.lane(g, -7.45, y0 - 0.02, x0 - 0.32, 7.45, rng, slot="m_paving", col=(0.88, 0.86, 0.83), z=0.06, seed=seed + 5, puddles=0)
    tk.lane(g, x0 + 0.02, y1 + 0.02, 7.45, 7.4, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 6, puddles=1)
    return {"main": g, "plants": P, "age": 0.55}


def build_library(seed=1905):
    """library_1905_a, 3 x 2 tiles (24 x 16 m), on a main street (front -Y): a free library of 1905, Edwardian baroque.
    A single tall storey on a basement, red brick with white stone, a big central entrance bay of stone with paired
    columns, a segmental pediment and a copper dome on a drum over it, tall round-headed reading-room windows either side,
    a deep cornice and parapet, a slate roof with a long glazed lantern over the reading room, steps and lamps. From
    above: a green dome, a glass lantern, a stone front."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = "m_brick_red_stock", (1.05, 0.98, 0.95)
    x0, x1, y0, y1 = -10.8, 10.8, -3.2, 6.8
    zb, ze = 1.2, 8.6
    sh = pt.Shell(x0, y0, x1, y1, -0.25, ze)
    L0 = x1 - x0
    ops = [sh.opening(0, s, 2.0, zb + 0.9, 4.2, arch="round", rise=1.0, reveal=0.4) for s in (2.6, 6.2, 15.8, 19.4)]
    ops += [sh.opening(k, s, 1.8, zb + 0.9, 4.0, arch="round", rise=0.9, reveal=0.4) for k in (1, 3) for s in (2.8, 7.2)]
    ops += [sh.opening(2, s, 1.6, zb + 1.2, 3.4, arch="round", rise=0.8, reveal=0.4) for s in (3.0, 8.0, 14.0, 19.0)]
    sh.build(g, lambda k, s, z: ("m_stone_ashlar", (1.1, 1.08, 1.04)) if z < zb else (brick, bt), zsplit=[zb], uvoff=(rng.uniform(0, 2), 0),
             shade=cv.soot(z_top=ze + 3, top_dark=0.08), cell=2.0)
    pt.band(g, sh, zb - 0.2, 0.3, 0.14, "m_ashlar_trim", PORTLAND)
    pt.band(g, sh, ze - 0.7, 0.7, 0.5, "m_ashlar_trim", PORTLAND)
    pt.band(g, sh, ze, 0.6, 0.04, "m_ashlar_trim", PORTLAND, walls=(0, 1, 3))
    pt.quoins(g, sh, corners=(0, 1), z0=zb, z1=ze - 0.7, col=PORTLAND, size=(0.6, 0.32, 0.42))
    cv.hipped_roof(g, x0 + 0.3, x1 - 0.3, y0 + 0.3, y1, ze + 0.1, 28.0, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=-0.1)
    zr = ze + 0.1 + ((y1 - y0 - 0.3) / 2) * math.tan(math.radians(28.0))
    ly = (y0 + y1) / 2
    g.box((-6.0, ly - 1.2, zr - 0.4), (6.0, ly + 1.2, zr + 0.6), "m_iron", IRON_G)
    for sy in (-1, 1):
        g.add([(-6.0, ly + sy * 1.3, zr + 0.6), (6.0, ly + sy * 1.3, zr + 0.6), (6.0, ly, zr + 1.4), (-6.0, ly, zr + 1.4)], [(0, 1, 2, 3) if sy < 0 else (3, 2, 1, 0)],
              "glass_window")
    # the entrance bay: stone, paired columns, a segmental pediment, then the drum and dome
    g.box((-3.4, y0 - 1.2, -0.1), (3.4, y0 + 0.4, ze + 0.6), "m_stone_ashlar", (1.1, 1.08, 1.04), bevel=True)
    g.box((-1.1, y0 - 1.25, zb), (1.1, y0 - 1.15, zb + 3.2), "nosnow_interior", mats.DARK)
    g.push(vg.translate(0.0, y0 - 1.2, zb))
    pt.door(g, 1.6, 2.6, rng, col=jit(srgb("#3A2618"), rng, 0.05), frame_col=jit(srgb("#3A2618"), rng, 0.05), panels=6, steps=0, with_steps=False)
    g.pop()
    for sx in (-1, 1):
        for dx in (1.6, 2.5):
            g.lathe([(0.26, 0.0), (0.24, 0.15), (0.21, 5.6), (0.28, 5.8), (0.34, 6.0), (0.0, 6.0)], 12, "m_ashlar_trim", PORTLAND, center=(sx * dx, y0 - 1.7, zb))
    g.box((-3.2, y0 - 2.1, zb + 6.0), (3.2, y0 - 1.1, zb + 6.7), "m_ashlar_trim", PORTLAND, bevel=True)
    seg = pt.arch_points(6.6, "seg", 1.1, n=10)
    prof = [(-3.3 + s, zb + 6.7 + dz) for s, dz in seg]
    for (p, q) in zip(prof[:-1], prof[1:]):
        g.beam((p[0], y0 - 1.6, p[1] + 0.12), (q[0], y0 - 1.6, q[1] + 0.12), 1.1, 0.24, "m_ashlar_trim", PORTLAND, up=Z, bevel=True)
    g.add([(-3.3, y0 - 2.12, zb + 6.7)] + [(p[0], y0 - 2.12, p[1]) for p in prof[1:-1]] + [(3.3, y0 - 2.12, zb + 6.7)], [tuple(reversed(range(len(prof))))],
          "m_ashlar_trim", PORTLAND)
    try:
        import civic_signs
        civic_signs.board(g, "civic_1890", 5, 0.0, y0 - 2.14, zb + 6.08, 0.5, w=3.8)
    except Exception:  # noqa: BLE001
        pass
    dz0 = ze + 0.6
    g.lathe([(2.2, 0.0), (2.2, 1.6), (2.45, 1.7), (2.45, 1.95), (2.1, 1.95)], 16, "m_stone_ashlar", (1.1, 1.08, 1.04), center=(0.0, y0 + 0.6, dz0))
    dome = [(2.1, 0.0), (2.0, 0.6), (1.75, 1.2), (1.35, 1.75), (0.8, 2.15), (0.4, 2.3)]
    g.lathe(dome, 16, "m_matte", jit(cv.VERDIGRIS, rng, 0.04), center=(0.0, y0 + 0.6, dz0 + 1.95), cap_ends=False)
    for k in range(8):
        a = 2 * math.pi * k / 8
        g.tube([((r + 0.04) * math.cos(a), y0 + 0.6 + (r + 0.04) * math.sin(a), dz0 + 1.95 + z) for r, z in dome], 0.05, "m_matte", tuple(c * 0.85 for c in cv.VERDIGRIS),
               segs=4)
    g.lathe([(0.42, 0.0), (0.42, 0.7), (0.5, 0.75), (0.0, 1.3)], 8, "m_ashlar_trim", PORTLAND, center=(0.0, y0 + 0.6, dz0 + 4.2))
    g.lathe([(0.0, 0.0), (0.08, 0.05), (0.05, 0.5), (0.0, 0.7)], 8, "m_brass", mats.BRASS, center=(0.0, y0 + 0.6, dz0 + 5.5))
    for i in range(4):
        g.box((-2.6 + i * 0.15, y0 - 4.0 + i * 0.45, -0.1), (2.6 - i * 0.15, y0 - 1.2, 0.3 * (i + 1)), "m_ashlar_trim", PORTLAND, bevel=True)
    g.anchor("door", (0.0, y0 - 4.2, 0.0))
    sash = jit(srgb("#E8E2D2"), rng, 0.03)
    for f in ops:
        g.push(f)
        cv.arched_sash(g, 2.0 if abs(f[0][0]) > 0.5 else 1.8, 4.2 if abs(f[0][0]) > 0.5 else 4.0, 1.0 if abs(f[0][0]) > 0.5 else 0.9, rng, col=sash, panes=(2, 4),
                       keystone=True, head_col=PORTLAND)
        g.pop()
    tk.lane(g, -11.4, -7.45, 11.4, y0 - 0.02, rng, slot="m_paving", col=(0.92, 0.9, 0.86), z=0.06, seed=seed + 1, puddles=1)
    for x in (-4.0, 4.0):
        cv.lamp_standard(g, x, -6.8, rng, h=3.8)
    tk.lane(g, -11.4, y1 + 0.02, 11.4, 7.45, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 2, puddles=0)
    return {"main": g, "plants": P, "age": 0.55}


def build_police_station(seed=1891):
    """police_1890_a, 2 x 2 tiles (16 x 16 m), on a main street (front -Y): the police station of 1891. Two storeys and an
    attic of red brick with stone bands and a steep gable to the street, a stone doorcase with the blue lamp over it on an
    iron bracket, barred windows to the cell block behind, a yard wall with a gate for the van, the station's noticeboard.
    From above: a slate roof with a big street gable, a walled yard."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    brick, bt = "m_brick_red", (0.98, 0.94, 0.92)
    x0, x1, y0, y1 = -6.6, 4.6, -5.0, 3.4
    ze, pitch = 6.8, 50.0
    main = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "x", (0.0, 0.0), oh=0.0, verge=(-0.1, -0.1), verge_kind=(None, None), sag=0.0, seed=seed)
    sh = pt.Shell(x0, y0, x1, y1, -0.25, main.z_ridge)
    ops = [("sash", sh.opening(0, s, 1.2, zz, 1.9, reveal=0.26)) for s in (1.6, 8.6) for zz in (1.0, 4.2)]
    ops += [("sash", sh.opening(k, s, 1.1, zz, 1.8, reveal=0.26)) for k in (1, 3) for s in (2.4, 6.0) for zz in (1.0, 4.2)]
    door = sh.opening(0, 5.1, 1.2, 0.0, 2.5, reveal=0.32)
    sh.build(g, (brick, bt), clip=main.wall_clip(), zsplit=[ze], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze + 4, top_dark=0.1), cell=2.0)
    for z in (0.0, 3.4, ze - 0.3):
        pt.band(g, sh, z, 0.3 if z else 0.6, 0.08, "m_ashlar_trim", DRESS)
    tk.course_roof(g, x0, x1, y0, y1, ze, pitch, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=0.3, verge=-0.05)
    zr = main.z_ridge
    for xe in (x0, x1):
        cv.gable_coping(g, (xe, y0 - 0.05), (xe, y1 + 0.05), ze, zr, rng, w=0.4)
    # the street gable: a cross gable over the door with the station's name panel
    gx0, gx1 = -1.0, 3.4
    gp = rf.ridge_piece(gx0, gx1, y0 - 0.6, y0 + 3.0, ze, 55.0, "y", (0.0, 0.0), oh=0.0, verge=(-0.1, 0.0), verge_kind=(None, None), sag=0.0, seed=seed + 1)
    gsh = pt.Shell(gx0, y0 - 0.6, gx1, y0 + 0.2, -0.25, gp.z_ridge)
    gw = gsh.opening(0, 2.2, 1.6, 4.2, 1.9, reveal=0.26)
    gsh.build(g, (brick, bt), clip=gp.wall_clip(), walls=(0, 1, 3), zsplit=[ze], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=ze + 4, top_dark=0.1), cell=2.0)
    tk.course_roof_y(g, gx0, gx1, y0 - 0.6, y0 + 3.0, ze, 55.0, rng, slot="m_roof_slate_b", col=(0.95, 0.96, 1.0), oh=0.3, verge=-0.05)
    cv.gable_coping(g, (gx0 - 0.05, y0 - 0.6), (gx1 + 0.05, y0 - 0.6), ze, gp.z_ridge, rng, w=0.4)
    g.push(gw)
    pt.window(g, 1.6, 1.9, rng, kind="sash", panes=(2, 2), col=mats.WHITE, head="stone")
    g.pop()
    g.box((gx0 + 0.6, y0 - 0.66, ze + 0.6), (gx1 - 0.6, y0 - 0.6, ze + 1.3), "m_ashlar_trim", DRESS)
    for kind, f in ops:
        g.push(f)
        pt.window(g, 1.2, 1.9, rng, kind="sash", panes=(1, 2), col=mats.WHITE, head="stone", interior=rng.choice(["blind", None]))
        g.pop()
    g.push(door)
    pt.door(g, 1.2, 2.5, rng, col=jit(srgb("#1E2A44"), rng, 0.04), frame_col=mats.WHITE, panels=4, steps=2)
    g.box((-1.0, -0.3, 0.0), (-0.75, 0.02, 3.2), "m_ashlar_trim", DRESS, bevel=True)
    g.box((0.75, -0.3, 0.0), (1.0, 0.02, 3.2), "m_ashlar_trim", DRESS, bevel=True)
    g.box((-1.15, -0.4, 3.0), (1.15, 0.02, 3.4), "m_ashlar_trim", DRESS, bevel=True)
    import civic_signs
    civic_signs.board(g, "civic_1905", 2, 0.0, -0.42, 3.05, 0.28, w=2.0)
    # the blue lamp on its bracket over the door
    g.beam((0.0, -0.4, 3.9), (0.0, -1.0, 3.9), 0.04, 0.04, "m_iron", ik.IRON)
    g.box((-0.18, -1.18, 3.4), (0.18, -0.82, 3.86), "emit_window", srgb("#2A4AD0"))
    g.box((-0.22, -1.22, 3.86), (0.22, -0.78, 3.95), "m_iron", ik.IRON)
    g.anchor("light_blue", (0.0, -1.0, 3.6))
    g.pop()
    g.anchor("door", (x0 + 5.1, y0 - 1.2, 0.0))
    # the cell block behind: single storey, barred windows, a yard wall with the van gate
    cx0, cx1, cy0, cy1 = -6.6, 0.0, y1, 7.0
    csh = pt.Shell(cx0, cy0, cx1, cy1, -0.25, 3.4)
    bars = [csh.opening(1, s, 0.6, 1.8, 0.6, reveal=0.3) for s in (1.0, 2.6)] + [csh.opening(2, s, 0.6, 1.8, 0.6, reveal=0.3) for s in (1.4, 3.3, 5.2)]
    csh.build(g, (brick, (0.92, 0.88, 0.86)), walls=(1, 2, 3), uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=4.0, top_dark=0.05), cell=2.0)
    tk.flat_roof(g, cx0, cy0, cx1, cy1, 3.4, rng, parapet=0.3, wall=0.23, parapet_slot=brick, parapet_col=(0.92, 0.88, 0.86), seed=seed + 2, puddles=1)
    for f in bars:
        g.push(f)
        g.box((-0.3, 0.25, 0.0), (0.3, 0.3, 0.6), "nosnow_interior", mats.DARK)
        for x in (-0.2, -0.07, 0.07, 0.2):
            g.box((x - 0.012, 0.05, 0.0), (x + 0.012, 0.08, 0.6), "m_iron", ik.IRON)
        g.pop()
    pt.low_wall(g, (0.2, 7.2), (7.4, 7.2), rng, h=2.4, th=0.3, slot=brick, col=(0.92, 0.88, 0.86), coping=ik.STONE_GREY, piers=False)
    pt.low_wall(g, (7.15, -7.2), (7.15, 7.2), rng, h=2.4, th=0.3, slot=brick, col=(0.92, 0.88, 0.86), coping=ik.STONE_GREY, gate=(4.0, 7.2), piers=True)
    tk.lane(g, x1 + 0.02, y0, 7.1, 7.0, rng, slot="m_paving_setts", col=(0.84, 0.82, 0.78), z=0.05, seed=seed + 3, puddles=2)
    tk.lane(g, -7.45, -7.45, 7.45, y0 - 0.02, rng, slot="m_paving", col=(0.9, 0.88, 0.85), z=0.06, seed=seed + 4, puddles=1)
    g.push(vg.translate(-4.0, y0 - 0.06, 0.0))
    with g.paint("joinery", base=srgb("#1E2A44"), slots=("m_paint",)):
        g.box((-0.6, -0.08, 1.0), (0.6, 0.0, 2.0), "m_paint", srgb("#1E2A44"), bevel=True)
    for k in range(3):
        g.quad((-0.5 + k * 0.34, -0.085, 1.1), (-0.2 + k * 0.34, -0.085, 1.1), (-0.2 + k * 0.34, -0.085, 1.85), (-0.5 + k * 0.34, -0.085, 1.85), "m_matte",
               jit(srgb("#D8D0BC"), rng, 0.05))
    g.pop()
    return {"main": g, "plants": P, "age": 0.65}


def build_cottage_hospital(seed=1902):
    """hospital_1902_a, 4 x 3 tiles (32 x 24 m), at the edge of the better side of town (front -Y): a cottage hospital of
    1902 in the Arts and Crafts manner. A central two-storey block with a big hipped clay roof and a white cupola, single-
    storey ward wings either side with tall sash windows and open verandas for the patients' beds on the south, roughcast
    over brick, tall stacks, the name carved over the door, a lawn with a drive and a flagpole. From above: three red roofs
    in a shallow U round a lawn, a cupola, verandas."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1890"
    P = []
    ren = "m_plaster"
    rc = (1.08, 1.06, 1.0)

    def rmat(k, s, z):
        return ("m_brick_red", (0.95, 0.9, 0.88)) if z < 0.7 else (ren, rc, vg.paint_alpha("render", 0))
    # the central block
    cx0, cx1, cy0, cy1, cz = -5.0, 5.0, -2.0, 8.0, 6.6
    csh = pt.Shell(cx0, cy0, cx1, cy1, -0.25, cz)
    cops = [csh.opening(0, s, 1.2, zz, 1.9, reveal=0.25) for s in (2.0, 8.0) for zz in (1.0, 4.0)] + [csh.opening(0, 5.0, 1.6, 4.0, 1.9, reveal=0.25)]
    cdoor = csh.opening(0, 5.0, 1.6, 0.0, 2.5, arch="round", rise=0.8, reveal=0.35)
    csh.build(g, rmat, zsplit=[0.7], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=cz + 3, top_dark=0.05), cell=2.0)
    zr = cv.hipped_roof(g, cx0, cx1, cy0, cy1, cz, 45.0, rng, slot="m_roof_clay_b", col=(1.0, 0.97, 0.95), oh=0.45)
    import b1880
    b1880._cupola(g, 0.0, (cy0 + cy1) / 2, zr - 0.6, rng, w=1.5)
    for (sx, nm) in ((-1, "chimney_a"), (1, "chimney_b")):
        x = sx * 3.2
        g.box((x - 0.4, 4.2, cz + 1.0), (x + 0.4, 5.4, zr + 1.2), "m_brick_red", (0.95, 0.9, 0.88), bevel=True)
        g.anchor(nm, (x, 4.8, zr + 1.6))
    sash = mats.WHITE
    for f in cops:
        g.push(f)
        pt.window(g, 1.2 if f is not cops[-1] else 1.6, 1.9, rng, kind="sash", panes=(2, 2), col=sash, head=None, interior=rng.choice(["blind", None]))
        g.pop()
    g.push(cdoor)
    pt.door(g, 1.6, 2.5, rng, col=jit(srgb("#2F4A3C"), rng, 0.05), frame_col=sash, panels=4, steps=2)
    g.pop()
    try:
        import civic_signs
        civic_signs.board(g, "civic_1905", 3, 0.0, cy0 - 0.03, 3.45, 0.42, w=3.4)
    except Exception:  # noqa: BLE001
        pass
    g.anchor("door", (0.0, cy0 - 1.2, 0.0))
    # the ward wings, single storey, verandas on the street side
    for sgn in (-1, 1):
        wx0, wx1 = (-14.6, cx0) if sgn < 0 else (cx1, 14.6)
        wy0, wy1, wz = 0.0, 7.4, 4.0
        wsh = pt.Shell(wx0, wy0, wx1, wy1, -0.25, wz)
        L = wx1 - wx0
        wins = [wsh.opening(k, s, 1.3, 0.9, 2.6, reveal=0.25) for k in (0, 2) for s in np.arange(1.4, L - 0.8, 2.4)]
        wsh.build(g, rmat, walls=(0, 2, 3) if sgn < 0 else (0, 1, 2), zsplit=[0.7], uvoff=(rng.uniform(0, 2), 0), shade=cv.soot(z_top=wz + 3, top_dark=0.05), cell=2.0)
        cv.hipped_roof(g, wx0 - (0.0 if sgn < 0 else 1.0), wx1 + (1.0 if sgn < 0 else 0.0), wy0, wy1, wz, 42.0, rng, slot="m_roof_clay_b", col=(1.0, 0.97, 0.95),
                       oh=0.4, hips=(sgn < 0, sgn > 0))
        for f in wins:
            g.push(f)
            pt.window(g, 1.3, 2.6, rng, kind="sash", panes=(2, 3), col=sash, head=None, interior=rng.choice(["blind", None, "curtains"]))
            g.pop()
        # the veranda: a lean-to of glass on white posts, beds wheeled out under it
        vy = wy0 - 2.4
        wc = jit(srgb("#E8E4DA"), rng, 0.03)
        with g.paint("joinery", base=wc, slots=("m_paint",)):
            for x in np.arange(wx0 + 0.3, wx1 - 0.2, 2.4):
                g.box((x - 0.07, vy - 0.07, 0.0), (x + 0.07, vy + 0.07, 2.7), "m_paint", wc)
            g.beam((wx0 + 0.2, vy, 2.7), (wx1 - 0.2, vy, 2.7), 0.14, 0.2, "m_paint", wc, up=Z)
        g.add([(wx0 + 0.2, vy - 0.2, 2.75), (wx1 - 0.2, vy - 0.2, 2.75), (wx1 - 0.2, wy0, 3.3), (wx0 + 0.2, wy0, 3.3)], [(0, 1, 2, 3)], "glass_window")
        g.box((wx0 + 0.2, vy, -0.1), (wx1 - 0.2, wy0, 0.12), "m_paving", (0.9, 0.88, 0.85))
        for x in np.arange(wx0 + 1.4, wx1 - 1.0, 2.4):
            g.box((x - 0.45, vy + 0.4, 0.12), (x + 0.45, vy + 2.2, 0.6), "m_matte", (0.95, 0.94, 0.9))
            g.box((x - 0.45, vy + 1.9, 0.6), (x + 0.45, vy + 2.2, 0.85), "m_matte", (0.95, 0.94, 0.9))
    # the lawn, the drive, the flagpole, the boundary wall
    tk.lane(g, -2.0, -11.4, 2.0, cy0 - 0.4, rng, slot="m_paving_gravel", col=(0.95, 0.9, 0.82), z=0.03, seed=seed + 1, puddles=1)
    g.add([(-15.4, -10.8, 0.04), (-2.0, -10.8, 0.04), (-2.0, -2.6, 0.04), (-15.4, -2.6, 0.04)], [(0, 1, 2, 3)], "m_lawn", (1.0, 1.04, 0.95))
    g.add([(2.0, -10.8, 0.04), (15.4, -10.8, 0.04), (15.4, -2.6, 0.04), (2.0, -2.6, 0.04)], [(0, 1, 2, 3)], "m_lawn", (1.0, 1.04, 0.95))
    cv.flag(g, (-8.0, -8.0, 0.0), 8.0, rng, col=jit(srgb("#7A1E22"), rng, 0.04))
    pt.low_wall(g, (-15.4, -11.2), (15.4, -11.2), rng, h=0.9, th=0.3, slot="m_brick_red", col=(0.95, 0.9, 0.88), coping=ik.STONE_GREY, gate=(13.6, 17.8), piers=True)
    for i, (x, y) in enumerate(((-12.0, -7.0), (12.0, -7.0), (-14.0, 10.0), (14.0, 10.0))):
        g.anchor(f"tree_{i}", (x, y, 0.0))
    return {"main": g, "plants": P, "age": 0.55}
