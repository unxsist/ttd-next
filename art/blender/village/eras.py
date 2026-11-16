"""Houses and flats across the eras (docs/art/eras.md, section 7: the houses-and-flats share of the build list).

The terraces and semis are the 1905 house builder (house.build_house) with period settings and what is behind and around
them (outriggers, yards, privies, gardens, sheds) built here; the flats and towers are built here from the same kit (Shell,
openings, rooms behind the glass, t2050's balconies and roofs). Every window has a room behind it, some lit.

Ids, sizes, occupants and priorities are the bible's. Each era must read from the game camera in two seconds:
  1890  sooty red brick and slate, chimney stacks in rows, bays, yards and privies behind, washing over the yards
  1930  hipped red tile, two-storey bays, pebbledash over brick, front walls and long gardens with sheds
  1965  precast concrete panels in lawns, balcony stacks, deck access, roof plant, sodium-lit stair towers: cold war modern
  1995  the same tower overclad in terracotta and cream panels, white windows, glazed-in balconies, dishes, a metal roof crown
  2040s white concrete frames, timber, floor-to-ceiling glass, planted terraces, green roofs and solar glass
"""
import math
import random

import numpy as np

import house
import mats
import parts as pt
import roof as rf
import t2050 as T
import vg

Z = np.array([0.0, 0.0, 1.0])
GALV, ANTH, ALU, CAP, CASE = T.GALV, T.ANTH, T.ALU, T.CAP, T.CASE
CURT_60 = [mats.srgb(h) for h in ("#B8642E", "#8A6A3A", "#6E7A4A", "#C9A24A", "#8A4A3A", "#D8CDB8", "#5E6A7A", "#E2DAC8")]
CURT_95 = [mats.srgb(h) for h in ("#D8D2C4", "#9AA6B4", "#B8A88E", "#7A8A9A", "#E4DED2", "#A8564A")]
PAINT_60 = [mats.srgb(h) for h in ("#3E5A7A", "#A8432E", "#C99A2E", "#4E6A4A", "#6A6E72", "#2E3A44", "#D8D0BE")]
WASH = T.CLOTH


def _plants_on():
    pt.ROOMS = True


# ================================================================ small parts shared by the eras
def table_light(g, x, y, rng, n=2, z=0.0, r=0.32, col=None):
    """A table and its chairs for balconies seen from far above: a top, a stem, chairs of seat and back only."""
    col = col or vg.tint(rng.choice(T.CHAIR), rng, 0.08, 0.02)
    g.lathe([(r, 0.72), (r, 0.745), (0.0, 0.745)], 8, "m_alu", tuple(min(1.0, v * 1.3) for v in col), center=(x, y, z), cap_ends=False)
    g.box((x - 0.02, y - 0.02, z), (x + 0.02, y + 0.02, z + 0.72), "m_zinc", GALV, skip=("z0", "z1"))
    a0 = rng.uniform(0, 360)
    for i in range(n):
        a = math.radians(a0 + 360.0 * i / n + rng.uniform(-20, 20))
        cx, cy = x + (r + 0.32) * math.cos(a), y + (r + 0.32) * math.sin(a)
        g.push(vg.translate(cx, cy, z) @ vg.rot_z(math.degrees(a) - 90 + rng.uniform(-20, 20)))
        g.box((-0.2, -0.2, 0.0), (0.2, 0.2, 0.45), "m_alu", col, skip=("z0",))
        g.box((-0.2, 0.17, 0.45), (0.2, 0.2, 0.85), "m_alu", col, skip=("z0",))
        g.pop()


def frame_quads(g, x0, x1, z0, z1, y, t, slot, col):
    """A window frame as four front faces only (towers have hundreds of windows: no backs, no ends)."""
    for (a, b, c, d) in (((x0, z0), (x1, z0), (x1, z0 + t), (x0, z0 + t)), ((x0, z1 - t), (x1, z1 - t), (x1, z1), (x0, z1)),
                         ((x0, z0 + t), (x0 + t, z0 + t), (x0 + t, z1 - t), (x0, z1 - t)), ((x1 - t, z0 + t), (x1, z0 + t), (x1, z1 - t), (x1 - t, z1 - t))):
        g.quad((a[0], y, a[1]), (b[0], y, b[1]), (c[0], y, c[1]), (d[0], y, d[1]), slot, col)


def stick(g, x0, x1, z0, z1, y0, y1, slot, col):
    """A mullion or rail: front and two sides (or top and bottom when it is wider than tall)."""
    g.box((x0, y0, z0), (x1, y1, z1), slot, col, skip=("y1", "z0", "z1") if (z1 - z0) > (x1 - x0) else ("y1", "x0", "x1"))


def cheap_window(g, w, h, rng, frame_col=ANTH, frame_slot="m_alu", mull=(), transom=None, y0=0.08, t=0.05, lit_p=0.15, curtains=None, modes=None,
                 room_w=(9.0, 9.0), floor_dz=-0.9, furniture=False, room_wall=None, room_depth=2.6, lamp=None):
    """A window in its opening's frame (x along the wall, y in, z from its foot): frame, glass, mullions, the room behind,
    curtains or a blind. About 40 triangles."""
    frame_quads(g, -w / 2, w / 2, 0.0, h, y0, t, frame_slot, frame_col)
    xa, xb, za, zb = -w / 2 + t, w / 2 - t, t, h - t
    gy = y0 + 0.03
    g.quad((xa, gy, za), (xb, gy, za), (xb, gy, zb), (xa, gy, zb), "glass_window")
    for m in mull:
        x = xa + (xb - xa) * m
        stick(g, x - 0.025, x + 0.025, za, zb, y0, y0 + 0.03, frame_slot, frame_col)
    if transom:
        zt = za + (zb - za) * transom
        stick(g, xa, xb, zt - 0.025, zt + 0.025, y0, y0 + 0.03, frame_slot, frame_col)
    T.room_behind(g, w, h, rng, y0 + 0.2, floor_dz=floor_dz, lit=rng.random() < lit_p, room_w=room_w, furniture=furniture, wall=room_wall, depth=room_depth)
    if lamp:                      # a landing lamp: low-pressure sodium in the 1960s, white after
        g.box((-0.18, y0 + 0.5, h - 0.05), (0.18, y0 + 0.7, h + 0.05), "emit_sodium" if lamp == "sodium" else "emit_room", (1.0, 1.0, 1.0))
    mode = rng.choices(*(modes or (["curtains", "blind", "none", "net"], [45, 15, 25, 15])))[0]
    yy = y0 + 0.14
    if mode == "curtains":
        c = np.array(rng.choice(curtains or mats.CURTAIN)) * rng.uniform(0.75, 0.95)
        for sgn, f in ((-1, rng.uniform(0.12, 0.3)), (1, rng.uniform(0.1, 0.42))):
            xe, xi = sgn * (w / 2 - 0.03), sgn * (w / 2 - 0.03 - w * f)
            a, b = (xe, xi) if sgn < 0 else (xi, xe)
            g.add([(a, yy, 0.03), (b, yy, 0.03), (b, yy, h - 0.05), (a, yy, h - 0.05)], [(0, 1, 2, 3)], "nosnow_interior", np.array([c * 0.8, c, c, c * 0.8]))
    elif mode == "blind":
        zb_ = h * rng.uniform(0.55, 0.85)
        c = np.array(rng.choice(curtains or mats.CURTAIN)) * 0.7
        g.add([(-w / 2 + 0.06, yy, zb_), (w / 2 - 0.06, yy, zb_), (w / 2 - 0.06, yy, h - 0.06), (-w / 2 + 0.06, yy, h - 0.06)], [(0, 1, 2, 3)], "nosnow_interior", c)
    elif mode == "net":           # net curtains, the 1960s window: half-height, grey-white through the glass
        zt = h * rng.uniform(0.5, 0.75)
        c = np.array((0.42, 0.42, 0.4))
        g.add([(-w / 2 + 0.05, yy, 0.04), (w / 2 - 0.05, yy, 0.04), (w / 2 - 0.05, yy, zt), (-w / 2 + 0.05, yy, zt)], [(0, 1, 2, 3)], "nosnow_interior", c)


def win(g, sh, wall, s, z0, w, h, rng, reveal=0.22, sill=("m_stone_concrete", (0.86, 0.86, 0.86)), **kw):
    """Cuts an opening in the shell and puts a cheap window in it, with a sill that throws the rain off."""
    f = sh.opening(wall, s, w, z0, h, reveal=reveal)
    L = sh.wall_len(wall)
    g.push(f)
    kw.setdefault("room_w", (s - 0.2, L - s - 0.2))
    cheap_window(g, w, h, rng, **kw)
    if sill:
        g.box((-w / 2 - 0.05, -0.05, -0.05), (w / 2 + 0.05, 0.08, 0.0), sill[0], vg.tint(sill[1], rng, 0.04, 0.0), skip=("y1", "z0"))
    g.pop()


def door_in(g, sh, wall, s, z0, w, h, rng, col, reveal=0.18, glazed=0.0, slot="m_paint"):
    """A door in the shell: a leaf (with a glazed panel when asked), a step's worth of threshold."""
    f = sh.opening(wall, s, w, z0, h, reveal=reveal)
    g.push(f)
    c = vg.tint(col, rng, 0.06, 0.02)
    g.box((-w / 2, 0.08, 0.0), (w / 2, 0.13, h), slot, c, skip=("y1",))
    if glazed:
        g.quad((-w / 2 + 0.12, 0.075, h * (1 - glazed)), (w / 2 - 0.12, 0.075, h * (1 - glazed)), (w / 2 - 0.12, 0.075, h - 0.12), (-w / 2 + 0.12, 0.075, h - 0.12), "glass_window")
    g.box((w / 2 - 0.14, 0.04, 0.95), (w / 2 - 0.1, 0.08, 1.08), "m_zinc", GALV)
    g.pop()


def washing_line(g, a, b, rng, z=1.75, sag=0.12, n=None):
    """A line between two points with the wash on it, hanging still."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    d = b - a
    L = float(np.linalg.norm(d[:2]))
    if L < 0.4:
        return
    t = d / np.linalg.norm(d)
    k = 4
    pts = [a + d * (i / k) + Z * (z - a[2] - sag * 4 * (i / k) * (1 - i / k)) for i in range(k + 1)]
    for p, q in zip(pts[:-1], pts[1:]):
        g.beam(p, q, 0.006, 0.006, "m_matte", (0.55, 0.55, 0.52), up=Z)
    nrm = np.cross(Z, t)
    s = rng.uniform(0.1, 0.3)
    while s < L - 0.3:
        w_ = rng.uniform(0.25, 0.65)
        f = (s + w_ / 2) / L
        p = a + d * f
        zz = z - sag * 4 * f * (1 - f) - 0.01
        ln = rng.uniform(0.35, 0.85) if w_ > 0.35 else rng.uniform(0.25, 0.45)
        c = vg.tint(rng.choice(WASH), rng, 0.08, 0.03)
        c0 = p - t * w_ / 2 + nrm * rng.uniform(-0.01, 0.01)
        c1 = p + t * w_ / 2
        g.add([(c0[0], c0[1], zz - ln), (c1[0], c1[1], zz - ln * rng.uniform(0.85, 1.0)), (c1[0], c1[1], zz), (c0[0], c0[1], zz)], [(0, 1, 2, 3)], "m_matte", c)
        g.add([(c0[0] + nrm[0] * 0.01, c0[1] + nrm[1] * 0.01, zz - ln), (c0[0] + nrm[0] * 0.01, c0[1] + nrm[1] * 0.01, zz), (c1[0] + nrm[0] * 0.01, c1[1] + nrm[1] * 0.01, zz),
               (c1[0] + nrm[0] * 0.01, c1[1] + nrm[1] * 0.01, zz - ln)], [(0, 1, 2, 3)], "m_matte", tuple(v * 0.85 for v in c))
        s += w_ + rng.uniform(0.04, 0.2)


def rotary_dryer(g, x, y, rng, r=1.4, z=0.0):
    """A rotary clothes dryer on the lawn with the wash on two of its sides."""
    g.tube([(x, y, z - 0.2), (x, y, z + 1.75)], 0.022, "m_zinc", GALV, segs=6)
    a0 = rng.uniform(0, 90)
    tips = []
    for i in range(4):
        a = math.radians(a0 + 90 * i)
        tip = (x + r * math.cos(a), y + r * math.sin(a), z + 1.85)
        g.beam((x, y, z + 1.72), tip, 0.015, 0.015, "m_zinc", GALV, up=Z)
        tips.append(np.array(tip))
    for i in rng.sample(range(4), 2):
        p, q = tips[i], tips[(i + 1) % 4]
        washing_line(g, p * 0.85 + np.array([x, y, z + 1.85]) * 0.15, q * 0.85 + np.array([x, y, z + 1.85]) * 0.15, rng, z=z + 1.84, sag=0.02)


def aerial(g, x, y, z, rng, h=3.0, n=4):
    """A television aerial: a mast and yagi elements, the roofline of the 1960s."""
    g.tube([(x, y, z), (x, y, z + h)], 0.025, "m_zinc", GALV, segs=6)
    for k in range(n):
        zz = z + h - 0.25 - k * 0.45
        a = math.radians(rng.uniform(0, 180))
        dx, dy = math.cos(a), math.sin(a)
        g.beam((x - dx * 0.9, y - dy * 0.9, zz), (x + dx * 0.9, y + dy * 0.9, zz), 0.015, 0.015, "m_zinc", GALV, up=Z)
        for j in range(5):
            f = -0.8 + j * 0.4
            px, py = x + dx * f, y + dy * f
            g.beam((px - dy * 0.35, py + dx * 0.35, zz), (px + dy * 0.35, py - dx * 0.35, zz), 0.01, 0.01, "m_zinc", GALV, up=Z)


def dish(g, x, y, z, rng, out=(0.0, -1.0), r=0.32):
    """A satellite dish on a wall bracket (the 1990s on every balcony)."""
    o = np.array([out[0], out[1], 0.0])
    c = np.array([x, y, z]) + o * 0.35
    g.beam((x, y, z), c, 0.03, 0.03, "m_zinc", GALV, up=Z)
    g.push(vg.frame(tuple(c), (o[1], -o[0], 0.0), None, tuple(o * 0.85 + Z * 0.5)))
    g.lathe([(0.0, 0.0), (r * 0.6, 0.03), (r, 0.09), (r, 0.1), (r * 0.6, 0.04), (0.0, 0.01)], 10, "m_alu", (0.75, 0.75, 0.74))
    g.beam((0, 0, 0.1), (0, r * 0.2, 0.5), 0.02, 0.02, "m_alu", (0.3, 0.3, 0.3), up=(1, 0, 0))
    g.pop()


def panel_grid(rng, n=400):
    """Per-panel tints for precast concrete: a stable random shade per (wall, column, floor)."""
    cache = {}

    def tint(k, col, fl, base=(1.0, 1.0, 1.0), var=0.06):
        key = (k, col, fl)
        if key not in cache:
            v = 1.0 + rng.uniform(-var, var)
            cache[key] = (base[0] * v, base[1] * v * rng.uniform(0.99, 1.01), base[2] * v * rng.uniform(0.98, 1.02))
        return cache[key]
    return tint


# ================================================================ 1890: the town terrace
def _yard_roof(rng):
    """The roofs of the back: re-roofed piecemeal over the years, slate and three clays mixed (colour, 15 Nov: from the game
    camera a terrace is mostly roof, and every roof one grey slate read as a grey town)."""
    kind, slot = rng.choice((("slate", "m_roof_slate_b"), ("clay", "m_roof_clay_b"), ("clay", "m_roof_clay_c"), ("clay", "m_roof_clay_pantile"), ("slate", "m_roof_slate")))
    return rf.style(kind, (1.0, 1.0, 1.0), mat=slot)


def _yard_house(g, P, rng, info, xa, xb, side, y_back, z_eave, kind):
    """One house's back: the outrigger (kitchen and scullery under a lean-to), the yard with its privy and coal store, the
    wall to the alley with a gate, the dustbin, a tin bath on a nail, the wash on a line. side = -1 for the left house."""
    sl = "m_brick_red"
    tone = info["params"].get("wall_tint", (1, 1, 1)) if "params" in info else (1, 1, 1)
    party_x = xa if side < 0 else xb
    ow = 2.5 if kind == "a" else 2.2
    ox0, ox1 = (party_x, party_x + ow) if side < 0 else (party_x - ow, party_x)
    od = 3.8 if kind == "a" else 2.8
    oy0, oy1 = y_back, y_back + od
    two = kind == "a"
    zt = (z_eave - 0.6) if two else 2.75
    pitch = 18.0 if two else 22.0
    piece = rf.leanto_piece(ox0, ox1, oy0 - 0.02, oy1, zt, pitch, fall="+x" if side < 0 else "-x", oh=0.18, side=(0.0, 0.12), verge_kind=("plain", "plain"), gutter=True, seed=rng.randrange(999))
    sh = pt.Shell(ox0, oy0, ox1, oy1, -0.15, zt + ow * math.tan(math.radians(pitch)) + 0.3)
    yard_wall = 1 if side < 0 else 3
    Ly = sh.wall_len(yard_wall)
    # back door and the kitchen window on the yard side; the scullery window at the back; a bedroom over
    def add_w(wall, s, z, w, h, kind_="sash", panes=(2, 1)):
        f = sh.opening(wall, s, w, z, h, reveal=0.12)
        g.push(f)
        pt.window(g, w, h, rng, kind=kind_, panes=panes, col=mats.WHITE, head="arch", brick=mats.srgb("#8A4A34"), set_back=0.085)
        g.pop()
    pt.ROOM_DEPTH = ow - 0.5          # the outrigger is narrow: its rooms stop short of the party wall
    s_door = 0.55 if side > 0 else Ly - 0.55
    f = sh.opening(yard_wall, s_door, 0.82, 0.12, 2.0, reveal=0.12)
    g.push(f)
    pt.door(g, 0.82, 2.0, rng, col=vg.tint(rng.choice(list(mats.DOOR.values())), rng, 0.05, 0.02), panels=4, steps=1, planks=True, worn=0.6)
    g.pop()
    add_w(yard_wall, Ly / 2 + (0.35 if side > 0 else -0.35), 1.0, 0.9, 1.15)
    add_w(2, sh.wall_len(2) / 2, 1.0, 0.75, 0.95)
    if two:
        add_w(yard_wall, Ly / 2, 3.95, 0.85, 1.25)
    sh.build(g, (sl, tone), clip=piece.wall_clip(), walls=(1, 2, 3), uvoff=(rng.uniform(0, 2), 0.0))
    pt.ROOM_DEPTH = 2.6
    rf.build(g, [piece], _yard_roof(rng), seed=rng.randrange(999))
    pt.chimney(g, (ox0 + ox1) / 2 + side * 0.6, oy0 + 0.6, zt, zt + ow * math.tan(math.radians(pitch)) + 1.0, 0.5, 0.5, sl, (0.85, 0.8, 0.78), 1, [piece], rng, None)
    # the yard: walls 1.8 m, the privy and coal store against the back wall, a gate to the alley
    yb = 7.3 if kind == "a" else 6.95
    px0, px1 = (party_x, party_x + 1.25) if side < 0 else (party_x - 1.25, party_x)
    py0 = yb - 1.3
    psh = pt.Shell(px0, py0, px1, yb, -0.15, 2.35)
    pp = rf.leanto_piece(px0, px1, py0, yb, 1.95, 16.0, fall="-y", oh=0.12, side=(0.0, 0.0), verge_kind=("plain", "plain"), gutter=False, seed=rng.randrange(999))
    dws = 1 if side < 0 else 3
    f = psh.opening(0, psh.wall_len(0) / 2, 0.7, 0.05, 1.75, reveal=0.1)
    g.push(f)
    dc = vg.tint(rng.choice((mats.srgb("#2B4A3C"), mats.srgb("#7A3326"), mats.srgb("#3E5682"), mats.srgb("#57402E"))), rng, 0.06, 0.02)
    with g.paint("garage", base=dc, slots=("m_paint",)):      # the privy door, painted (green, red oxide, blue, brown), repainting with the years
        g.box((-0.35, 0.05, 0.0), (0.35, 0.09, 1.75), "m_paint", dc, uvrot=False)
    g.box((-0.25, 0.04, 1.45), (0.25, 0.05, 1.55), "nosnow_interior", (0.02, 0.02, 0.02))      # the vent slot over the privy door
    g.pop()
    psh.build(g, (sl, (0.92, 0.88, 0.86)), clip=pp.wall_clip(), walls=(0, dws), uvoff=(rng.uniform(0, 2), 0.0))
    rf.build(g, [pp], _yard_roof(rng), seed=rng.randrange(999))
    # walls round the yard: to the neighbour (on the party line beyond the outrigger) and to the alley, with a gate
    xm = 0.0
    yard_x0, yard_x1 = (xa, xm) if side < 0 else (xm, xb)
    xw = (yard_x0 + 0.13) if side < 0 else (yard_x1 - 0.13)       # the wall on the party line, kept inside the tile (its piers too)
    pt.low_wall(g, (xw, oy1, 0.0), (xw, yb - 0.12, 0.0), rng, h=1.8, th=0.23, slot=sl, col=(0.88, 0.84, 0.82), piers=False) if "piers" in pt.low_wall.__code__.co_varnames else \
        g.box((xw - 0.115, oy1, -0.1), (xw + 0.115, yb - 0.12, 1.8), sl, (0.88, 0.84, 0.82), bevel=True)
    gx = (yard_x0 + yard_x1) / 2 + side * 0.15
    for (a, b) in (((px1 if side < 0 else yard_x0), gx - 0.5), (gx + 0.5, (yard_x1 if side < 0 else px0))):
        if b - a > 0.2:
            pt.low_wall(g, (a, yb - 0.12, 0.0), (b, yb - 0.12, 0.0), rng, h=1.8, th=0.23, slot=sl, col=(0.88, 0.84, 0.82))
    gc_ = vg.tint(rng.choice((mats.srgb("#2B4A3C"), mats.srgb("#7A3326"), mats.srgb("#57402E"), mats.srgb("#3A3A36"))), rng, 0.06, 0.02)
    with g.paint("garage", base=gc_, slots=("m_paint",)):     # the yard gate to the alley, painted
        g.box((gx - 0.5, yb - 0.2, 0.05), (gx + 0.5, yb - 0.16, 1.7), "m_paint", gc_)
    # the yard floor: blue bricks and flags, a drain
    g.box((min(yard_x0, yard_x1), y_back, -0.1), (max(yard_x0, yard_x1), yb - 0.12, 0.03), "m_paving", (0.78, 0.76, 0.74), skip=("z0",), uvoff=(rng.uniform(0, 2), 0))
    # life in the yard
    bx = (ox1 + 0.35) if side < 0 else (ox0 - 0.35)
    g.lathe([(0.22, 0.0), (0.25, 0.68), (0.27, 0.7), (0.0, 0.74)], 10, "m_zinc", vg.tint(GALV, rng, 0.1, 0.0), center=(bx, oy1 + 0.4, 0.02))    # a galvanised dustbin
    tb = sh.point(2, sh.wall_len(2) * 0.3, 1.2, 0.04)
    g.push(vg.frame(tuple(tb), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
    g.lathe([(0.0, 0.0), (0.3, 0.02), (0.36, 0.25), (0.34, 0.26)], 10, "m_zinc", (0.42, 0.43, 0.44), squash=(1.6, 1.0))     # a tin bath on a nail
    g.pop()
    if rng.random() < 0.85:
        a = (bx, oy1 + 0.1, 0.0)
        b_ = ((yard_x1 - 0.2) if side < 0 else (yard_x0 + 0.2), yb - 0.4, 0.0)
        g.tube([(b_[0], b_[1], 0.0), (b_[0], b_[1], 2.0)], 0.03, "m_timber_bare", (0.8, 0.78, 0.74), segs=5)
        washing_line(g, (ox1 if side < 0 else ox0, oy0 + 1.0, 1.95), (b_[0], b_[1], 1.95), rng, z=1.95)
    if rng.random() < 0.5:
        pt.barrel(g, bx + side * -0.0, oy0 + 0.5, rng, h=0.8, r=0.26)


def build_terrace_1890(kind="a", seed=1890, wall=None, roof=None, tall=False):
    """1x2 tiles, two houses: long-row town terrace with bay fronts and front yards behind railings ("a"), or the plain
    two-up two-down of the works streets with its doorsteps on the pavement ("b"). Outriggers, yards, privies behind."""
    _plants_on()
    rng = random.Random(seed)
    a = kind == "a"
    yf = -6.35 if a else -7.0
    d = 7.4 if a else 6.3
    p = dict(seed=seed, age=0.62 if a else 0.74, w=8.0, d=d, x=0.0, y_front=yf, floor=0.3 if a else 0.2, storeys=2, h_ground=3.05 if a else 2.7, h_upper=2.75 if a else 2.45,
             pitch=36.0 if a else 33.0, axis="x", roof="slate", party=True, plot=(8.0, 16.0),
             wall="m_brick_red", wall_tint=(0.93, 0.88, 0.86) if a else (0.78, 0.74, 0.74), plinth=None,
             ground=("w", "d", "d", "w") if a else ("d", "w", "w", "d"), upper_cols=("w", "w", "w", "w"),
             win=dict(kind="sash", panes=(2, 1), w=0.98 if a else 0.9, h=1.7 if a else 1.45, head="stone" if a else "arch", brick=mats.srgb("#7E4632")),
             win_up=dict(h=1.5 if a else 1.3), sill_h=0.85, stone=mats.srgb("#C8BFAE") if a else mats.srgb("#9A9284"),
             door=dict(col="claret", panels=4, fanlight=0.35 if a else 0.25, hood=None), trim=mats.WHITE, flowerboxes=0.0, side_windows=0, gable_win=False, back=True,
             chimneys=(dict(pos="left", pots=3, w=0.9, d=0.6), dict(pos="center", pots=4, w=1.1, d=0.6), dict(pos="right", pots=3, w=0.9, d=0.6)),
             garden=dict(kind=None), verge="plain", verge_oh=0.0, eave_oh=0.26, sag=0.05, string=mats.srgb("#C8BFAE") if a else None,
             bay=[dict(x=-2.775, w=2.15, d=0.62, cant=0.5, storeys=1, post=0.045, cornice=0.03, roof="tile", roof_slot="m_roof_slate_plain", roof_tint=(0.9, 0.9, 0.95), mat=("m_brick_red", (0.93, 0.88, 0.86))), dict(x=2.775, w=2.15, d=0.62, cant=0.5, storeys=1, post=0.045, cornice=0.03, roof="tile", roof_slot="m_roof_slate_plain", roof_tint=(0.9, 0.9, 0.95), mat=("m_brick_red", (0.93, 0.88, 0.86)))] if a else None,
             ties=((0, 0.6, 3.6),) if not a else (), era="1890")
    if wall:          # a variant in another clay (the street mixes them row by row): the front walls, the bays and the yard walls
        p["wall"] = wall
        if p["bay"]:
            for bb in p["bay"]:
                bb["mat"] = (wall, bb["mat"][1])
    if tall:      # the better street: lofty rooms, tall sashes, a steeper roof (rows of different heights street to street)
        p["h_ground"], p["h_upper"], p["pitch"] = 3.5, 3.3, 40.0
        p["win"] = dict(p["win"], h=2.05)
        p["win_up"] = dict(h=1.85)
    roof = roof or (("slate", "m_roof_slate_b") if a else ("clay", "m_roof_clay_pantile"))     # the darker slate; pantile on the works houses
    if roof:          # and another roof: (style, slot), e.g. ("clay", "m_roof_clay_b")
        p["roof"] = roof[0]
        p["roof_style"] = {"mat": roof[1]}
    P = []

    def extra(g, rng_, info):
        for side, (xa, xb) in ((-1, (-4.0, 0.0)), (1, (0.0, 4.0))):
            _yard_house(g, P, rng, dict(info, params=p), xa, xb, side, info["y1"], info["z_plate"], kind)
        # the party wall between the two outriggers and the yards: on the line x = 0 behind the main house
        if a:
            # the front yards: a dwarf wall with iron railings and a gate to each door, a tiled path, a scraper
            for sgn in (-1, 1):
                xd = sgn * 0.925
                g.unit = 1 if sgn < 0 else 2
                railing = g.paint("iron", base=mats.IRON, slots=("m_iron",))
                railing.__enter__()
                for (x0, x1) in ((sgn * 4.0, xd + sgn * 0.55), (xd - sgn * 0.55, 0.0)):
                    lo, hi = min(x0, x1), max(x0, x1)
                    if hi - lo < 0.2:
                        continue
                    g.box((lo, -7.45, -0.1), (hi, -7.2, 0.5), "m_brick_red", (0.86, 0.82, 0.8), bevel=True)
                    g.box((lo, -7.47, 0.5), (hi, -7.18, 0.58), "m_ashlar_trim", (0.85, 0.83, 0.8), bevel=True)
                    n = int((hi - lo) / 0.13)
                    for i in range(n + 1):
                        x = lo + 0.06 + (hi - lo - 0.12) * i / max(n, 1)
                        g.box((x - 0.009, -7.33, 0.58), (x + 0.009, -7.31, 1.42), "m_iron", mats.IRON)
                        g.lathe([(0.0, 0.0), (0.02, 0.04), (0.0, 0.11)], 4, "m_iron", mats.IRON, center=(x, -7.32, 1.42))
                    g.box((lo, -7.335, 1.36), (hi, -7.305, 1.39), "m_iron", mats.IRON)
                    g.box((lo, -7.335, 0.68), (hi, -7.305, 0.7), "m_iron", mats.IRON)
                pt.iron_gate(g, (xd - 0.55, -7.32, 0.0), (xd + 0.45, -7.32, 0.0), h=1.05)
                railing.__exit__()
                g.unit = 0
                g.box((xd - 0.55, -7.2, -0.05), (xd + 0.55, yf, 0.04), "m_paving", (0.72, 0.62, 0.58), skip=("z0",))      # quarry-tile path
                for x0, x1 in ((sgn * 3.95, xd + sgn * 0.6),):
                    lo, hi = min(x0, x1), max(x0, x1)
                    g.box((lo, -7.15, -0.05), (hi, yf - 0.7, 0.02), "m_paving_gravel", (0.7, 0.68, 0.64), skip=("z0",))
                if rng.random() < 0.7:
                    T.plant(g, P, "grass_tuft_a", (sgn * 3.2, -6.95, 0.0), rng, 0.8)
                if rng.random() < 0.75:      # a bed of flowers in the front yard: the colour a street of red brick has in summer
                    T.plant(g, P, rng.choice(("flowers_patch_a", "flowers_patch_b")), (sgn * 2.4, -6.85, 0.0), rng, 0.55)
        else:
            # doorsteps straight onto the pavement: a whitened step at each door (the housewife's pride)
            for sgn in (-1, 1):
                g.box((sgn * 2.775 - 0.55, yf - 0.32, -0.05), (sgn * 2.775 + 0.55, yf, 0.2), "m_ashlar_trim", (0.95, 0.94, 0.9), bevel=True)

    p["extra"] = extra
    g, info = house.build_house(seed, **{k: v for k, v in p.items() if k != "seed"})
    return {"main": g, "plants": P, "age": p["age"]}


# ================================================================ 1930: the semi-detached pair
def privet(g, rng, x0, y0, x1, y1, h):
    """A clipped privet hedge: the photographed leaf surface on a hedge that is square-cut but never quite straight (a
    little high here, a bulge there, a darker inside where the clippers do not reach)."""
    n = max(2, int((x1 - x0) / 0.5))
    xs = np.linspace(x0, x1, n + 1)
    top = [h + rng.uniform(-0.05, 0.05) for _ in xs]
    bul = [rng.uniform(-0.04, 0.05) for _ in xs]
    dk = (0.55, 0.62, 0.45)
    for i in range(n):
        xa, xb = xs[i], xs[i + 1]
        ta, tb = top[i], top[i + 1]
        ba, bb = bul[i], bul[i + 1]
        cl = [tuple(v * rng.uniform(0.9, 1.08) for v in dk) for _ in range(4)]
        g.add([(xa, y0 - ba, 0.0), (xb, y0 - bb, 0.0), (xb, y0 - bb * 0.5, tb), (xa, y0 - ba * 0.5, ta)], [(0, 1, 2, 3)], "m_planting", np.array(cl) * 0.85)
        g.add([(xb, y1 + bb, 0.0), (xa, y1 + ba, 0.0), (xa, y1 + ba * 0.5, ta), (xb, y1 + bb * 0.5, tb)], [(0, 1, 2, 3)], "m_planting", np.array(cl) * 0.8)
        g.add([(xa, y0 - ba * 0.5, ta), (xb, y0 - bb * 0.5, tb), (xb, y1 + bb * 0.5, tb), (xa, y1 + ba * 0.5, ta)], [(0, 1, 2, 3)], "m_planting", np.array(cl))
    for (xe, ti, sg) in ((x0, top[0], -1), (x1, top[-1], 1)):
        pts = [(xe, y0, 0.0), (xe, y1, 0.0), (xe, y1, ti), (xe, y0, ti)]
        g.add(pts, [(3, 2, 1, 0) if sg < 0 else (0, 1, 2, 3)], "m_planting", np.array([dk] * 4) * 0.8)


def rose_head(g, rng, x, y, z):
    """The head of a standard rose: a ball of leaves with a scatter of flowers."""
    g.lathe([(0.0, -0.2), (0.17, -0.12), (0.22, 0.0), (0.17, 0.13), (0.0, 0.2)], 8, "m_planting", (0.55, 0.62, 0.45), center=(x, y, z))
    c = rng.choice([mats.srgb("#B8243A"), mats.srgb("#E07A8A"), mats.srgb("#F0D8C8"), mats.srgb("#D8B23A")])
    for k in range(7):
        a = rng.uniform(0, 6.28)
        e = rng.uniform(-0.6, 1.0)
        p = (x + 0.2 * math.cos(a) * math.cos(e), y + 0.2 * math.sin(a) * math.cos(e), z + 0.2 * math.sin(e))
        g.box((p[0] - 0.035, p[1] - 0.035, p[2] - 0.03), (p[0] + 0.035, p[1] + 0.035, p[2] + 0.03), "m_matte", vg.tint(c, rng, 0.1, 0.02))


def build_semi_1930(kind="a", seed=1930):
    """2x2 tiles: a pair of semis under one hipped tile roof, two-storey canted bays at the outer ends, pebbledash over a
    brick ground floor ("a") or all brick with mock-timber gables over the bays ("b"); low front walls, gates, paths, a
    shed and a washing line in each back garden, a fence down the middle."""
    _plants_on()
    rng = random.Random(seed)
    a = kind == "a"
    yf = -4.0
    p = dict(seed=seed, age=0.18 if a else 0.22, w=13.7, d=8.0, x=0.0, y_front=yf, floor=0.3, storeys=2, h_ground=2.75, h_upper=2.6, pitch=40.0, axis="x",
             hip=(1.0, 1.0), roof="clay", roof_tint=(1.18, 0.9, 0.78), plot=(16.0, 16.0), party=False,
             wall="m_brick_red", wall_tint=(1.0, 0.95, 0.92), upper=("m_plaster", mats.srgb("#DAD5C9")) if a else None, plinth=None,
             ground=("w", "d", "d", "w"), upper_cols=("w", "w", "w", "w"),
             win=dict(kind="casement", panes=(2, 3), w=1.5, h=1.35, head="arch", brick=mats.srgb("#8A4A36")), win_up=dict(w=1.3, h=1.15), sill_h=0.85,
             door=dict(col="green" if a else "brown", panels=2, fanlight=0.0, hood="flat"), trim=mats.WHITE, flowerboxes=0.0, side_windows=1, gable_win=False, back=True,
             chimneys=(dict(pos="center", pots=4, w=1.2, d=0.6, rise=1.2), dict(pos="left", pots=2, w=0.65, d=0.5, rise=1.0), dict(pos="right", pots=2, w=0.65, d=0.5, rise=1.0)),
             garden=dict(kind=None), eave_oh=0.42, sag=0.015, roof_style=dict(tint_exact=(1.0, 0.7, 0.58) if a else (0.96, 0.66, 0.55)),
             bay=[dict(x=-4.92, w=2.7, d=0.75, cant=0.55, storeys=2, post=0.04, cornice=0.03, roof="tile", mat=("m_brick_red", (1.0, 0.95, 0.92))), dict(x=4.92, w=2.7, d=0.75, cant=0.55, storeys=2, post=0.04, cornice=0.03, roof="tile", mat=("m_brick_red", (1.0, 0.95, 0.92)))])
    if not a:
        p["dormers"] = (dict(s=1.9375, w=2.9, h=1.3, hip=0.0, cheek=("m_plaster_white", (0.92, 0.91, 0.88))), dict(s=11.7625, w=2.9, h=1.3, hip=0.0, cheek=("m_plaster_white", (0.92, 0.91, 0.88))))
    P = []

    def extra(g, rng_, info):
        y1 = info["y1"]
        if not a:
            # mock timbering in the dormer gables: a tie beam, a king post, braces, all in black over the white render
            for dm in p["dormers"]:
                dw, dh = dm["w"], dm["h"]
                dxc = info["x0"] + dm["s"]
                yd = info["y0"] + 0.3
                zs = info["main"].height(dxc, yd) - 0.06 + 0.2
                zp = zs + dh + 0.2
                zr = zp + dw / 2 * math.tan(math.radians(50.0))
                yy = yd - 0.025
                blk = (0.05, 0.045, 0.04)
                g.beam((dxc - dw / 2 + 0.05, yy, zp), (dxc + dw / 2 - 0.05, yy, zp), 0.16, 0.05, "m_timber", blk, up=(0, -1, 0))
                g.beam((dxc, yy, zp), (dxc, yy, zr - 0.15), 0.14, 0.05, "m_timber", blk, up=(0, -1, 0))
                for sx in (-1, 1):
                    g.beam((dxc + sx * dw * 0.38, yy, zp + 0.05), (dxc + sx * 0.1, yy, zp + (zr - zp) * 0.6), 0.1, 0.05, "m_timber", blk, up=(0, -1, 0))
                    g.beam((dxc + sx * (dw / 2 - 0.08), yy, zs - 0.2), (dxc + sx * (dw / 2 - 0.08), yy, zp), 0.12, 0.05, "m_timber", blk, up=(0, -1, 0))
        for sgn in (-1, 1):
            xd = sgn * 1.675
            # front: low brick wall with piers, a gate and a path to the door, a gap for a car on the outer side
            lo, hi = (-7.45, -3.0) if sgn < 0 else (3.0, 7.45)
            gate = (xd - 0.5, xd + 0.5)
            segs = [(min(lo, hi), min(gate)), (max(gate), max(lo, hi))] if sgn < 0 else [(min(lo, hi), min(gate)), (max(gate), max(lo, hi))]
            # a dwarf brick wall on the street line with a clipped privet hedge behind it, a gate to the path, and a gap
            # at the outer side where a later owner broke through for a drive
            segs = ((-5.0, -2.2), (-1.15, -0.2)) if sgn < 0 else ((0.2, 1.15), (2.2, 5.0))
            for (x0, x1) in segs:
                g.box((x0, -7.45, -0.1), (x1, -7.25, 0.45), "m_brick_red", (0.95, 0.9, 0.86), bevel=True)
                g.box((x0 - 0.02, -7.47, 0.45), (x1 + 0.02, -7.23, 0.52), "m_brick_red", (0.8, 0.72, 0.7), bevel=True)
                privet(g, rng, x0 + 0.05, -7.2, x1 - 0.05, -6.6, 1.25)
            # the lawn and the flower border under the bay
            lx0, lx1 = (-5.0, -2.25) if sgn < 0 else (1.15 + 1.1, 5.0)
            lx0, lx1 = (min(lx0, lx1), max(lx0, lx1)) if sgn < 0 else (2.25, 5.0)
            T.grid(g, lx0, -6.55, lx1, yf - 1.0, 0.03, "m_lawn", rng, cell=1.0, var=0.08, base=(0.95, 0.97, 0.9))
            bx0, bx1 = (sgn * 4.92 - 1.3, sgn * 4.92 + 1.3)
            bx0, bx1 = max(min(bx0, bx1), -7.0), min(max(bx0, bx1), 7.0)
            g.box((bx0, yf - 1.0, -0.05), (bx1, yf - 0.78, 0.06), "m_matte", T.EARTH, skip=("z0",))
            for k in range(2):
                T.plant(g, P, "grass_tuft_a", (bx0 + 0.6 + k * (bx1 - bx0 - 1.2), yf - 0.9, 0.04), rng, 0.6)
            for k in range(4):                    # the border's flowers
                rose_head(g, rng, bx0 + 0.35 + k * (bx1 - bx0 - 0.7) / 3, yf - 0.89, 0.2)
            for k in range(3):                    # three standard roses along the path, the 1930s front garden
                rx = xd + sgn * 0.75
                ry = -6.2 + k * 0.7
                g.beam((rx, ry, 0.0), (rx, ry, 0.95), 0.02, 0.02, "m_timber", (0.5, 0.45, 0.4))
                rose_head(g, rng, rx, ry, 1.0)
            g.box((xd - 0.55, -7.2, -0.05), (xd + 0.55, yf, 0.03), "m_paving", (0.8, 0.78, 0.75), skip=("z0",), uvoff=(rng.uniform(0, 2), 0))
            g.box((xd - 0.5, -7.33, 0.02), (xd + 0.45, -7.29, 0.95), "m_paint", vg.tint(mats.WHITE, rng, 0.06, 0.01))
            # a concrete drive to the side: strips for the wheels (cars came to these streets)
            for xs in ((-7.2, -6.6), (-5.9, -5.3)) if sgn < 0 else ((5.3, 5.9), (6.6, 7.2)):
                g.box((xs[0], -7.2, -0.05), (xs[1], yf - 0.1, 0.03), "m_paving", (0.75, 0.74, 0.72), skip=("z0",))
            # back garden: a shed, a path, a line with washing, a fence to the neighbour
            sx0, sx1 = (-7.3, -5.3) if sgn < 0 else (5.3, 7.3)
            sh = pt.Shell(sx0, 5.9, sx1, 7.4, -0.1, 2.3)
            pc = rf.leanto_piece(sx0, sx1, 5.9, 7.4, 1.9, 12.0, fall="-y", oh=0.12, side=(0.08, 0.08), verge_kind=("plain", "plain"), gutter=False, seed=rng.randrange(999))
            f = sh.opening(0, 1.2 if sgn < 0 else 0.8, 0.75, 0.05, 1.8, reveal=0.05)
            g.push(f)
            g.box((-0.375, 0.02, 0.0), (0.375, 0.05, 1.8), "m_timber_bare", (0.85, 0.82, 0.78))
            g.pop()
            sh.build(g, ("m_timber", vg.tint((0.8, 0.75, 0.68), rng, 0.06, 0.02)), clip=pc.wall_clip(), uvoff=(rng.uniform(0, 2), 0.0))
            g.box((sx0 - 0.1, 5.8, 2.06), (sx1 + 0.1, 7.45, 2.1 if sgn < 0 else 2.1), "m_matte", (0.06, 0.06, 0.06))       # roofing felt
            g.box((xd - 0.45, y1, -0.05), (xd + 0.45, 5.85, 0.03), "m_paving", (0.78, 0.76, 0.72), skip=("z0",))
            px = sgn * 3.8
            for yy in (y1 + 0.5, 6.9):
                g.tube([(px, yy, 0.0), (px, yy, 2.1)], 0.03, "m_timber_bare", (0.8, 0.78, 0.74), segs=5)
            washing_line(g, (px, y1 + 0.5, 2.0), (px, 6.9, 2.0), rng, z=2.0, sag=0.1)
        # close-boarded fence down the middle and round the back
        for (a_, b_) in (((0.0, y1), (0.0, 7.45)), ((-7.4, 7.38), (7.4, 7.38))):
            a3, b3 = np.array([a_[0], a_[1], 0.0]), np.array([b_[0], b_[1], 0.0])
            L = np.linalg.norm(b3 - a3)
            t = (b3 - a3) / L
            g.beam(a3 + Z * 0.85, b3 + Z * 0.85, 0.022, 1.7, "m_timber_bare", vg.tint((0.72, 0.66, 0.6), rng, 0.05, 0.02), up=Z)
            for i in range(int(L / 1.8) + 1):
                q = a3 + t * min(L, i * 1.8)
                g.box((q[0] - 0.05, q[1] - 0.05, 0.0), (q[0] + 0.05, q[1] + 0.05, 1.75), "m_timber", (0.8, 0.75, 0.7))

    p["extra"] = extra
    g, info = house.build_house(seed, **{"era": "1930", **{k: v for k, v in p.items() if k != "seed"}})
    return {"main": g, "plants": P, "age": p["age"]}


# ================================================================ 1965: the point block (and its 1995 overcladding)
def _balcony_60(g, sh, wall, s, z, w, d, rng, P, clad=False):
    """A precast balcony of the point block: slab, solid front and sides with a painted steel rail on top, and what people
    keep there (wash on a line, a chair, a pram, plants, a bike). Overclad (1995): glazed in, with a dish on the bracket."""
    g.push(sh.frame(wall, s, z))
    c = vg.tint((0.9, 0.9, 0.88), rng, 0.05, 0.01)
    g.box((-w / 2, -d, -0.2), (w / 2, 0.0, 0.0), "m_stone_concrete", c, skip=("y1",))
    if clad:
        pc = vg.tint(mats.srgb("#A35A40") if rng.random() < 0.5 else mats.srgb("#D9D1BE"), rng, 0.04, 0.01)
        with g.paint("panel_b", base=pc, slots=("m_alu",)):
            g.box((-w / 2, -d, 0.0), (w / 2, -d + 0.06, 0.95), "m_alu", pc, skip=("y1",))
            for (x0_, x1_) in ((-w / 2, -w / 2 + 0.06), (w / 2 - 0.06, w / 2)):
                g.box((x0_, -d, 0.0), (x1_, 0.0, 0.95), "m_alu", pc, skip=("y1",))
        # glazed in: white frames, three lights across, from the parapet to the slab above
        zt = 2.5
        g.quad((-w / 2 + 0.06, -d + 0.03, 0.95), (w / 2 - 0.06, -d + 0.03, 0.95), (w / 2 - 0.06, -d + 0.03, zt), (-w / 2 + 0.06, -d + 0.03, zt), "glass_window")
        for f in (0.0, 1 / 3, 2 / 3, 1.0):
            x = -w / 2 + 0.06 + (w - 0.12) * f
            stick(g, x - 0.03, x + 0.03, 0.95, zt, -d, -d + 0.05, "m_alu", (0.8, 0.8, 0.78))
        stick(g, -w / 2, w / 2, 0.92, 1.0, -d - 0.01, -d + 0.05, "m_alu", (0.8, 0.8, 0.78))
        if rng.random() < 0.55:
            dish(g, rng.choice((-1, 1)) * (w / 2 - 0.4), -d + 0.3, 1.6, rng)
        if rng.random() < 0.5:
            c2 = np.array(rng.choice(CURT_95)) * 0.85
            g.add([(-w / 2 + 0.1, -d + 0.1, 1.0), (-w / 2 + 0.9, -d + 0.1, 1.0), (-w / 2 + 0.9, -d + 0.1, 2.45), (-w / 2 + 0.1, -d + 0.1, 2.45)], [(0, 1, 2, 3)], "nosnow_interior", c2)
    else:
        with g.paint("panel_b", base=c, slots=("m_alu",)):       # the balcony fronts: painted sheet panels, the facade's second colour
            g.box((-w / 2, -d, 0.0), (w / 2, -d + 0.1, 0.98), "m_alu", c, skip=("y1",))
            for (x0_, x1_) in ((-w / 2, -w / 2 + 0.1), (w / 2 - 0.1, w / 2)):
                g.box((x0_, -d, 0.0), (x1_, 0.0, 0.98), "m_alu", c, skip=("y1",))
        rc = vg.tint(rng.choice((mats.srgb("#3E5A4A"), mats.srgb("#2E3A44"), mats.srgb("#6A3A2E"))), rng, 0.08, 0.02)
        with g.paint("iron", base=rc, slots=("m_iron",)):
            g.box((-w / 2, -d - 0.01, 0.98), (w / 2, -d + 0.07, 1.03), "m_iron", rc)
        items = rng.sample(["wash", "wash", "chair", "pram", "pots", "bike", "none", "box"], 2)
        for it in items:
            if it == "wash":
                washing_line(g, (-w / 2 + 0.12, -d * 0.45, 1.75), (w / 2 - 0.12, -d * 0.45, 1.75), rng, z=1.75, sag=0.05)
            elif it == "chair":
                T.chair(g, rng.uniform(-w / 4, w / 4), -d * 0.5, rng.uniform(0, 360), rng, vg.tint(rng.choice(PAINT_60), rng, 0.1, 0.03))
            elif it == "pram":
                x = rng.uniform(-w / 3, w / 3)
                pc = vg.tint(rng.choice(PAINT_60), rng, 0.1, 0.03)
                g.box((x - 0.4, -d * 0.6, 0.35), (x + 0.4, -d * 0.6 + 0.45, 0.75), "m_matte", pc)
                g.box((x - 0.4, -d * 0.6, 0.75), (x - 0.05, -d * 0.6 + 0.45, 0.95), "m_matte", tuple(v * 0.8 for v in pc))
                for wx in (x - 0.3, x + 0.3):
                    g.lathe([(0.0, -0.02), (0.15, -0.02), (0.15, 0.02), (0.0, 0.02)], 8, "m_matte", (0.03, 0.03, 0.03), center=(wx, -d * 0.6 - 0.02, 0.15), squash=(1.0, 1.0))
            elif it == "pots":
                for _ in range(2):
                    x = rng.uniform(-w / 2 + 0.3, w / 2 - 0.3)
                    g.lathe([(0.1, 0.0), (0.14, 0.24), (0.0, 0.22)], 8, "m_roof_clay_plain", (1, 0.95, 0.9), center=(x, -d + 0.25, 0.0))
            elif it == "bike":
                T.bike(g, rng.uniform(-0.3, 0.3), -0.3, rng.uniform(-3, 3), rng, lean=-8.0)
            elif it == "box":
                g.box((rng.uniform(-w / 2 + 0.2, 0), -0.6, 0.0), (rng.uniform(0.2, w / 2 - 0.2), -0.2, rng.uniform(0.3, 0.7)), "m_matte", vg.tint(mats.srgb("#8A7A5E"), rng, 0.1, 0.03))
    g.pop()


def build_point(seed=1965, clad=False, variant="a"):
    """3x3 tiles: a point block of twenty storeys in precast concrete panels standing in its lawn: balcony stacks on three
    faces, the stair and lift tower on the north with sodium lamps on its landings, the lift motor room and tank room on
    the flat roof, TV aerials; an entrance canopy, a bin store, a drying green. 160 people. clad=True: the same block in
    1995, overclad in terracotta and cream panels, white windows, balconies glazed in, dishes, a metal crown."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1995" if clad else "1965"      # paint schemes per instance (docs/art/town-colour.md): the facade's colours are panel_a/panel_b/accent
    PA, REF = vg.paint_alpha, (lambda grp: vg.paint_ref(g.era, grp))
    P = []
    x0, x1, y0, y1 = -9.6, 9.6, -9.0, 9.0
    zf, hg, hu, n = 0.2, 3.1, 2.72, 19
    z1 = zf + hg
    floors = [z1 + i * hu for i in range(n)]
    zr = z1 + n * hu
    zp = zr + 0.9
    sh = pt.Shell(x0, y0, x1, y1, -0.5, zp)
    LX, LY = x1 - x0, y1 - y0
    tint = panel_grid(rng)
    if clad:
        fr = dict(frame_col=(0.8, 0.8, 0.78), frame_slot="m_alu", curtains=CURT_95, lit_p=0.18, modes=(["curtains", "blind", "none"], [45, 30, 25]))
    else:
        fr = dict(frame_col=mats.srgb("#59605F"), frame_slot="m_alu", curtains=CURT_60, lit_p=0.15, modes=(["curtains", "net", "none", "blind"], [42, 33, 15, 10]))
    W = lambda wall, s, z, w, h, **k: win(g, sh, wall, s, z, w, h, rng, **{**fr, "transom": None if clad else 0.72, "mull": (0.5,) if w > 1.3 else (), **k})
    # ---- ground floor: the entrance, the pram store and the bin store, two flats' windows each side
    W(0, LX / 2, zf, 2.8, 2.55, mull=(0.33, 0.66), transom=0.82, sill=None, floor_dz=-0.02, lit_p=0.6, modes=(["none"], [1]), room_wall=mats.srgb("#C8C2A8"))
    for s in (3.0, LX - 3.0):
        W(0, s, zf + 1.0, 2.0, 1.3)
    for s in (9.0, 14.0):
        W(1, s, zf + 1.0, 1.8, 1.3)
    for s in ((4.5, 9.0) if variant == "a" else (2.6, LY - 2.6)):
        W(3, s, zf + 1.0, 1.8, 1.3)
    for s in (3.0, LX - 3.0):
        W(2, s, zf + 1.0, 1.8, 1.3)
    door_in(g, sh, 1, 4.0, zf, 1.6, 2.2, rng, mats.srgb("#3E5A4A") if not clad else mats.srgb("#3A4A5E"))
    if variant == "a":
        door_in(g, sh, 3, LY - 3.5, zf, 1.6, 2.2, rng, mats.srgb("#6A6E72"))
    # ---- the nineteen floors of flats
    bal = []
    for i, z in (enumerate(floors) if variant == "a" else ()):
        for sb in (3.6, LX - 3.6):
            W(0, sb - 1.0, z, 0.85, 2.1, mull=(), transom=None, sill=None, floor_dz=-0.02)
            W(0, sb + 0.55, z + 0.85, 1.6, 1.25)
            bal.append((0, sb, z))
        for sm in (7.9, 11.3):
            W(0, sm, z + 0.85, 2.1, 1.25)
        W(1, 2.5, z + 0.85, 1.8, 1.25)
        W(1, 6.4, z + 1.0, 1.1, 1.1)
        W(1, 11.0, z, 0.85, 2.1, mull=(), transom=None, sill=None, floor_dz=-0.02)
        W(1, 12.55, z + 0.85, 1.6, 1.25)
        bal.append((1, 11.6, z))
        W(1, 15.8, z + 0.85, 1.8, 1.25)
        for (s, w) in ((2.2, 1.8), (6.0, 1.8), (9.6, 0.7), (12.6, 1.8), (16.0, 1.8)):
            W(3, s, z + (1.0 if w < 1 else 0.85), w, 1.1 if w < 1 else 1.25)
        for s in (2.4, 5.4, 13.8, 16.8):
            W(2, s, z + 0.85, 1.5, 1.25)
    if variant == "b":
        # variant B: balconies at the front corners, alternating left and right floor by floor; three tall windows between;
        # the back with a middle stack of balconies; the stair core on the west side
        for i, z in enumerate(floors):
            sb = 1.75 if i % 2 == 0 else LX - 1.75
            so = LX - 1.75 if i % 2 == 0 else 1.75
            W(0, sb - 0.75, z, 0.85, 2.1, mull=(), transom=None, sill=None, floor_dz=-0.02)
            W(0, sb + 0.65, z + 0.85, 1.2, 1.25)
            bal.append((0, sb, z))
            W(0, so, z + 0.85, 1.9, 1.25)
            for sm in (6.1, 9.6, 13.1):
                W(0, sm, z + 0.6, 1.3, 1.6, mull=())
            for s_ in (2.2, 5.6, 12.4, 15.8):
                W(2, s_, z + 0.85, 1.6, 1.25)
            W(2, LX / 2 - 0.6, z, 0.85, 2.1, mull=(), transom=None, sill=None, floor_dz=-0.02)
            W(2, LX / 2 + 0.75, z + 0.85, 1.2, 1.25)
            bal.append((2, LX / 2, z))
            for s_ in (2.4, 6.3, 11.7, 15.6):
                W(1, s_, z + 0.85, 1.7, 1.25)
            for s_ in (2.6, LY - 2.6):
                W(3, s_, z + 0.85, 1.7, 1.25)
    if clad:
        corner = lambda k, s: s < 2.4 or s > sh.wall_len(k) - 2.4
        TERRA, CREAM, BLUE, DARK = mats.srgb("#9C5640"), mats.srgb("#D6CDB9"), mats.srgb("#3F5C80"), mats.srgb("#4A4C4E")

        def mat(k, s, z):
            if z < z1:
                return ("m_alu", DARK)
            fl = int((z - z1) / hu)
            grp = "accent" if fl >= n - 3 else ("panel_a" if corner(k, s) or fl < 3 else "panel_b")
            return ("m_alu", tint(k, int(s / 1.2), fl, REF(grp), 0.035), PA(grp))
    else:
        def mat(k, s, z):
            if z < 0.62:
                return ("m_brick_red", (0.46, 0.42, 0.45))            # a plinth of blue engineering brick
            if z < z1:
                return ("m_stone_concrete", tint(k, int(s / 2.4), -1, (0.82, 0.82, 0.8)))
            fl = int((z - z1) / hu)
            rel = z - (z1 + fl * hu)
            if variant == "b":       # vertical panel stripes: exposed-aggregate panels between smooth coloured ones, 1.2 m apart
                col_ = int(s / 2.4)
                if col_ % 2 == 1:
                    return ("m_alu", tint(k, col_, fl, REF("panel_a"), 0.04), PA("panel_a"))
                return ("m_stone_concrete", tint(k, col_, fl, (0.8, 0.79, 0.74), 0.04))
            if rel < 0.85:           # the spandrel panels: the horizontal bands of colour (painted or enamelled panels)
                return ("m_alu", tint(k, int(s / 3.6), fl * 2 + 1, REF("panel_a"), 0.04), PA("panel_a"))      # enamelled infill panels: smooth, so the colour reads clean
            return ("m_stone_concrete", tint(k, int(s / 3.6), fl * 2, (0.97, 0.96, 0.93), 0.05))
    sh.build(g, mat, zsplit=[0.62, z1] + floors + [zr], uvoff=(rng.uniform(0, 2), 0.0), cell=(3.6 if variant == "a" else 2.4), bevel=False)
    for z in ([z1] + floors[1:] + [zr]) if variant == "a" else ([z1] + floors[1::2] + [zr]):
        if clad:
            if (floors.index(z) if z in floors else 0) % 3 == 0:
                T.band(g, sh, z - 0.02, h=0.04, proud=0.03, col=(0.55, 0.56, 0.56))
        else:
            T.band(g, sh, z - 0.14, h=0.24, proud=0.035, slot="m_stone_concrete", col=(0.93, 0.92, 0.9))
    for (k, s, z) in bal:
        _balcony_60(g, sh, k, s, z, 3.4, 1.25, rng, P, clad=clad)
    # ---- the stair and lift tower on the north: landing lights, sodium-lit at dusk
    if variant == "a":
        st = pt.Shell(-2.2, y1, 2.2, y1 + 1.7, -0.5, zp + 3.1)
        ow, sides = 2, (1, 3)
    else:                                   # variant B: the core on the west side, a slot of glass running up it
        st = pt.Shell(x0 - 1.7, -2.2, x0, 2.2, -0.5, zp + 3.1)
        ow, sides = 3, (0, 2)
    for i, z in enumerate(floors):
        win(g, st, ow, 2.2, z - 1.0, 1.0, 1.6, rng, frame_col=fr["frame_col"], lit_p=0.0, modes=(["none"], [1]), room_wall=mats.srgb("#A8B49A"), floor_dz=-0.3,
            room_depth=1.4, lamp="sodium" if not clad else "white")
        for k_ in sides:
            win(g, st, k_, 0.85, z - 0.7, 0.45, 1.2, rng, frame_col=fr["frame_col"], lit_p=0.0, modes=(["none"], [1]), room_depth=1.0, sill=None)
    door_in(g, st, ow, 2.2, zf, 1.0, 2.1, rng, mats.srgb("#6A6E72"))
    st.build(g, (lambda k, s, z: ("m_stone_concrete", (0.9, 0.9, 0.88)) if not clad else ("m_alu", tint(k, int(s / 1.2), int(z / 2.72), mats.srgb("#3F5C80"), 0.03))),
             walls=(0, 1, 2, 3) if variant == "a" else (0, 2, 3), zsplit=[f for f in floors], uvoff=(rng.uniform(0, 2), 0.0), cell=2.4, bevel=False)
    if variant == "a":
        g.box((-2.25, y1 - 0.05, zp + 3.1), (2.25, y1 + 1.75, zp + 3.25), "m_stone_concrete", (0.85, 0.85, 0.85), skip=("z0",))
        for zl in (zp + 0.6, zp + 1.6):          # louvres of the lift motor room
            g.box((-1.2, y1 + 1.71, zl), (1.2, y1 + 1.74, zl + 0.6), "m_alu", (0.25, 0.26, 0.26))
    else:
        g.box((x0 - 1.75, -2.25, zp + 3.1), (x0 + 0.05, 2.25, zp + 3.25), "m_stone_concrete", (0.85, 0.85, 0.85), skip=("z0",))
        for zl in (zp + 0.6, zp + 1.6):
            g.box((x0 - 1.74, -1.2, zl), (x0 - 1.71, 1.2, zl + 0.6), "m_alu", (0.25, 0.26, 0.26))
    # ---- the roof
    T.flat_roof(g, rng, x0, y0, x1, y1, zr, zp, sedum=False, gravel=0.6, coping=(0.62, 0.62, 0.6) if not clad else (0.7, 0.7, 0.68))
    tx = -7.0 if variant == "a" else 2.6
    g.box((tx, 2.0, zr), (tx + 4.2, 6.2, zr + 2.7), "m_stone_concrete", (0.9, 0.9, 0.88), skip=("z0",))      # the tank room
    g.box((tx + 0.4, 1.97, zr + 1.2), (tx + 3.8, 2.0, zr + 2.2), "m_alu", (0.25, 0.26, 0.26))
    for (x, y) in ((5.0, -4.0), (6.5, 4.5), (-5.5, -5.5), (2.0, -6.5)):
        T.vent(g, x, y, zr + 0.05, rng, h=rng.uniform(0.5, 0.9), r=0.09)
    if clad:
        # the 1995 crown: a shallow curved metal roof on steel posts over the plant, and the phone masts at the corners
        nseg, rise, cx0, cx1, cy0, cy1 = 10, 2.2, x0 + 0.4, x1 - 0.4, y0 + 0.4, y1 - 0.4
        prof = [(cx0 + (cx1 - cx0) * i / nseg, zp + 2.6 + rise * math.sin(math.pi * i / nseg)) for i in range(nseg + 1)]
        zc = vg.tint(mats.srgb("#6F7F86"), rng, 0.04, 0.0)
        for (xa, za), (xb, zb) in zip(prof[:-1], prof[1:]):
            g.quad((xa, cy0, za), (xb, cy0, zb), (xb, cy1, zb), (xa, cy1, za), "m_zinc", zc)
            g.quad((xa, cy1, za - 0.02), (xb, cy1, zb - 0.02), (xb, cy0, zb - 0.02), (xa, cy0, za - 0.02), "nosnow_under", (0.3, 0.3, 0.3))
            for ys_ in np.arange(cy0 + 0.3, cy1, 0.6):
                g.quad((xa, ys_ - 0.012, za), (xb, ys_ - 0.012, zb), (xb, ys_ - 0.012, zb + 0.035), (xa, ys_ - 0.012, za + 0.035), "m_zinc", tuple(v * 0.85 for v in zc))
                g.quad((xb, ys_ + 0.012, zb), (xa, ys_ + 0.012, za), (xa, ys_ + 0.012, za + 0.035), (xb, ys_ + 0.012, zb + 0.035), "m_zinc", tuple(v * 0.85 for v in zc))
        for xx in (cx0, cx1):
            for yy in np.linspace(cy0 + 0.2, cy1 - 0.2, 4):
                g.beam((xx, yy, zp), (xx, yy, zp + 2.62), 0.15, 0.15, "m_zinc", GALV, up=(1, 0, 0))
        for (x, y) in ((x0 + 0.6, y0 + 0.6), (x1 - 0.6, y0 + 0.6), (x0 + 0.6, y1 - 0.6)):
            g.tube([(x, y, zp + 2.6), (x, y, zp + 7.0)], 0.06, "m_zinc", GALV, segs=6)
            for a_ in (0, 120, 240):
                ca, sa = math.cos(math.radians(a_)), math.sin(math.radians(a_))
                g.box((x + ca * 0.12 - 0.12, y + sa * 0.12 - 0.04, zp + 5.6), (x + ca * 0.12 + 0.12, y + sa * 0.12 + 0.04, zp + 6.9), "m_alu", (0.82, 0.82, 0.8))
    else:
        for (ax, ay, ah) in (((4.5, 3.0, 4.0), (-4.0, -4.5, 3.2)) if variant == "a" else ((-5.5, 5.0, 3.6), (3.5, -5.0, 3.0), (-2.0, -2.0, 2.6))):
            aerial(g, ax, ay, zr + 0.05, rng, h=ah, n=4)
    # ---- the ground: canopy, path, apron, bin store, drying green, planters
    g.push(sh.frame(0, LX / 2, zf + 2.62))
    if clad:
        g.box((-2.4, -2.0, 0.0), (2.4, 0.0, 0.06), "m_alu", (0.75, 0.75, 0.74))
        g.quad((-2.3, -1.95, 0.065), (2.3, -1.95, 0.065), (2.3, -0.05, 0.065), (-2.3, -0.05, 0.065), "glass_window")
        for sx in (-2.2, 2.2):
            g.beam((sx, -1.9, -2.62), (sx, -1.9, 0.0), 0.1, 0.1, "m_zinc", GALV, up=(1, 0, 0))
    else:
        g.box((-2.2, -1.8, 0.0), (2.2, 0.0, 0.22), "m_stone_concrete", (0.86, 0.86, 0.84))
        for sx in (-2.0, 2.0):
            g.beam((sx, -1.6, -2.62), (sx, -1.6, 0.0), 0.2, 0.2, "m_stone_concrete", (0.86, 0.86, 0.84), up=(1, 0, 0))
    g.pop()
    T.paving(g, rng, -1.4, -11.45, 1.4, y0, "m_paving")
    for (a_, b_) in (((x0 - 1.0, y0 - 1.0), (x1 + 1.0, y0)), ((x0 - 1.0, y0), (x0, y1 + 1.0)), ((x1, y0), (x1 + 1.0, y1 + 1.0)), ((x0, y1), (x1, y1 + 1.0))):
        T.paving(g, rng, a_[0], a_[1], b_[0], b_[1], "m_paving", z=0.015, col=(0.82, 0.82, 0.8))
    g.box((x0 - 0.9, 4.6, -0.1), (x0 - 0.1, 8.4, 1.95), "m_brick_red", (0.6, 0.55, 0.55), bevel=True)          # the bin store
    for (cx, cy) in ((-5.0, -10.2), (5.0, -10.2)):                                                             # concrete planters at the path
        g.box((cx - 1.0, cy - 0.45, -0.05), (cx + 1.0, cy + 0.45, 0.55), "m_stone_concrete", (0.85, 0.85, 0.83), bevel=True)
        g.quad((cx - 0.92, cy - 0.37, 0.5), (cx + 0.92, cy - 0.37, 0.5), (cx + 0.92, cy + 0.37, 0.5), (cx - 0.92, cy + 0.37, 0.5), "m_matte", T.EARTH)
        for k in range(3):     # the estate's bedding plants in the concrete planters
            T.plant(g, P, ("grass_tuft_a", "flowers_patch_a" if cx < 0 else "flowers_patch_b", "grass_tuft_a")[k], (cx - 0.6 + 0.6 * k, cy, 0.5), rng, 0.55 if k == 1 else 0.7)
    rotary_dryer(g, 10.4, -6.0, rng, r=0.95)
    rotary_dryer(g, 10.4, 2.5, rng, r=0.95)
    if clad:
        T.bike_stand(g, -6.0, -10.6, 0.0)
        T.bike(g, -6.0, -10.45, rng.uniform(-3, 3), rng, lean=-7.0)
        g.tube([(7.5, -10.8, 0.0), (7.5, -10.8, 5.0)], 0.06, "m_zinc", GALV, segs=6)     # the CCTV pole
        g.box((7.35, -10.95, 4.8), (7.65, -10.65, 5.05), "m_alu", (0.8, 0.8, 0.78))
    g.anchor("door", (0.0, y0 - 2.2, zf))
    return {"main": g, "plants": P, "age": 0.35 if clad else 0.55}


def build_point_clad(seed=1965):
    return build_point(seed, clad=True)


# ================================================================ 1960: the deck-access slab
def build_slab(seed=1960, half=31.2, n=9, towers=(-19.5, 19.5), deck_every=1, variant="a"):
    """8x2 tiles: a slab of ten storeys in precast panels with an access deck on every floor along its street side, front
    doors and kitchen windows along each deck, two stair and lift towers whose glazed landings glow sodium orange, a
    passage through the ground floor, stores behind painted doors, living rooms and drying balconies on the far side, plant
    rooms and aerials on the roof. 200 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "1965"      # paint schemes per instance: deck parapets panel_a, back spandrels panel_b, rails iron
    PA, REF = vg.paint_alpha, (lambda grp: vg.paint_ref(g.era, grp))
    P = []
    x0, x1, y0, y1 = -half, half, -4.3, 6.2
    yd = -5.9                     # the outer edge of the decks
    zf, hg, hu = 0.2, 3.0, 2.8
    z1 = zf + hg
    floors = [z1 + i * hu for i in range(n)]
    zr = z1 + n * hu
    zp = zr + 0.9
    sh = pt.Shell(x0, y0, x1, y1, -0.5, zp)
    LX, LY = x1 - x0, y1 - y0
    tint = panel_grid(rng)
    nfl = int(round(LX / 5.2))
    sc = half / 31.2
    deck_floors = [z for i, z in enumerate(floors) if i % deck_every == 0]
    tw = 4.6
    fr = dict(frame_col=mats.srgb("#59605F"), frame_slot="m_alu", curtains=CURT_60, lit_p=0.14, modes=(["curtains", "net", "none", "blind"], [40, 35, 15, 10]))
    W = lambda wall, s, z, w, h, **k: win(g, sh, wall, s, z, w, h, rng, **{**fr, "transom": 0.72, "mull": (0.5,) if w > 1.3 else (), **k})
    in_tower = lambda x, m=0.4: any(abs(x - tx) < tw / 2 + m for tx in towers)
    # ---- ground floor: stores behind painted doors, the bin rooms, a passage through to the back
    for j in range(int(LX / 2.6)):
        x = x0 + 1.3 + j * 2.6
        if abs(x) < 3.4 or in_tower(x, 0.9):
            continue
        door_in(g, sh, 0, x - x0, zf, 1.0, 2.1, rng, rng.choice(PAINT_60))
    sh.opening(0, LX / 2, 5.4, zf - 0.2, 2.9, reveal=0.2)
    sh.opening(2, LX / 2, 5.4, zf - 0.2, 2.9, reveal=0.2)
    T.room(g, -2.7, y0 + 0.2, 2.7, y1 - 0.2, zf - 0.2, zf + 2.7, wall=(0.55, 0.54, 0.5), ceil=(0.4, 0.4, 0.38), floor=("m_paving", (0.7, 0.7, 0.68)), walls=("x0", "x1"))
    # ---- the decks' side: per flat a front door and the kitchen window; the far side: living rooms and bedrooms
    for i, z in enumerate(floors):
        for j in range(nfl):
            c = 2.6 + j * 5.2
            xd, xw = x0 + c - 1.3, x0 + c + 0.9
            if z in deck_floors:
                if not in_tower(xd, 0.5):
                    door_in(g, sh, 0, c - 1.3, z, 0.9, 2.1, rng, rng.choice(PAINT_60), glazed=0.3)
                if not in_tower(xw, 0.9):
                    W(0, c + 0.9, z + 1.0, 1.8, 1.1)
            else:           # the maisonette's upper floor: bedrooms over the deck below
                for xs_ in (c - 1.3, c + 1.1):
                    if not in_tower(x0 + xs_, 0.9):
                        W(0, xs_, z + 0.85, 1.6, 1.25)
            W(2, c - 1.2, z + 0.85, 2.6, 1.25)
            W(2, c + 1.5, z + 0.85, 1.4, 1.25)
    mural = variant == "a"          # the west end carries a 1970s mural (2d's murals), so no windows there
    for z in floors[::2]:
        for k_ in ((1,) if mural else (1, 3)):
            W(k_, LY / 2, z + 1.0, 0.7, 1.1)

    def mat(k, s, z):
        if z < 0.62:
            return ("m_brick_red", (0.46, 0.42, 0.45))
        if z < z1:
            return ("m_stone_concrete", tint(k, int(s / 3.6), -1, (0.8, 0.8, 0.78)))
        fl = int((z - z1) / hu)
        rel = z - (z1 + fl * hu)
        if variant == "b":       # another estate's panels: warm buff with dark exposed-aggregate spandrels
            base = (0.62, 0.58, 0.52) if rel < 0.85 else (1.0, 0.95, 0.85)
        else:
            base = (0.86, 0.85, 0.82) if rel < 0.85 else (0.97, 0.96, 0.93)
        if k == 1 and variant != "b":        # the east gable: coloured mosaic panels floor to roof, read from across the estate (unit 1: not the decks' scheme)
            return ("m_alu", tint(k, int(s / 1.2), fl, REF("panel_a"), 0.035), PA("panel_a", 1))
        if rel < 0.85 and k == 2 and variant != "b":      # the back's spandrel bands: the facade's second colour
            return ("m_alu", tint(k, int(s / 3.6), fl * 2 + 1, REF("panel_b"), 0.04), PA("panel_b"))
        return ("m_stone_concrete", tint(k, int(s / 3.6), fl * 2 + (rel < 0.85), base, 0.05))
    sh.build(g, mat, zsplit=[0.62, z1] + floors + [zr], uvoff=(rng.uniform(0, 2), 0.0), cell=3.6, bevel=False)
    if mural:
        import town_signs
        g.push(sh.frame(3, LY / 2, 0.0))
        town_signs.board(g, "signs_1965", "mural", rng.randrange(1000), 0.0, -0.012, floors[1], min(10.5, zr - floors[1] - 1.0), w=7.0)
        g.pop()
    for z in floors[1:] + [zr]:
        T.band(g, sh, z - 0.14, h=0.24, proud=0.035, slot="m_stone_concrete", col=(0.93, 0.92, 0.9), walls=(1, 2, 3))
    # ---- the decks: slab, precast parapet panels, a painted rail, and what people leave outside their doors
    spans = []
    xa = x0
    for tx in towers:
        spans.append((xa, tx - tw / 2))
        xa = tx + tw / 2
    spans.append((xa, x1))
    rc = mats.srgb("#3E5A4A")
    for i, z in enumerate(floors):
        if z not in deck_floors:
            continue
        for (sa, sb) in spans:
            g.box((sa, yd, z - 0.24), (sb, y0, z), "m_stone_concrete", (0.88, 0.88, 0.86), skip=("y1",))
            npan = max(1, int(round((sb - sa) / 2.6)))
            for k in range(npan):
                pa, pb = sa + (sb - sa) * k / npan, sa + (sb - sa) * (k + 1) / npan
                # the deck parapets: the long bands of colour down the street side (painted precast panels)
                with g.paint("panel_a", base=(0.95, 0.94, 0.9), slots=("m_alu",)):
                    g.box((pa + 0.01, yd, z), (pb - 0.01, yd + 0.12, z + 1.0), "m_alu", tint(9, k + int(sa), i, (0.95, 0.94, 0.9), 0.05), skip=("y1",))
                g.box((pa + 0.01, yd + 0.04, z + 0.42), (pb - 0.01, yd + 0.045, z + 0.46), "nosnow_interior", (0.2, 0.2, 0.2))   # the groove in the panel
            with g.paint("iron", base=rc, slots=("m_iron",)):
                g.box((sa, yd - 0.01, z + 1.0), (sb, yd + 0.07, z + 1.05), "m_iron", rc)
        for _ in range(rng.randint(2, 4)):
            x = rng.uniform(x0 + 1.5, x1 - 1.5)
            if in_tower(x, 0.6):
                continue
            it = rng.choice(("pram", "bike", "pots", "airer", "bin", "mat"))
            if it == "bike":
                g.push(vg.translate(0.0, 0.0, z))
                T.bike(g, x, yd + 0.4, rng.uniform(-3, 3), rng, lean=8.0)
                g.pop()
            elif it == "airer":
                T.airer(g, x, (yd + y0) / 2, rng.uniform(-8, 8), rng, z=z)
            elif it == "pots":
                for dx in (0.0, 0.4):
                    g.lathe([(0.1, 0.0), (0.14, 0.24), (0.0, 0.22)], 8, "m_roof_clay_plain", (1, 0.95, 0.9), center=(x + dx, y0 - 0.25, z))
            elif it == "bin":
                g.lathe([(0.22, 0.0), (0.25, 0.68), (0.27, 0.7), (0.0, 0.74)], 8, "m_zinc", vg.tint(GALV, rng, 0.1, 0.0), center=(x, y0 - 0.35, z))
            elif it == "pram":
                pc = vg.tint(rng.choice(PAINT_60), rng, 0.1, 0.03)
                g.box((x - 0.4, y0 - 0.75, z + 0.35), (x + 0.4, y0 - 0.3, z + 0.75), "m_matte", pc)
            else:
                g.box((x - 0.35, y0 - 0.5, z + 0.002), (x + 0.35, y0 - 0.05, z + 0.012), "m_matte", vg.tint(mats.srgb("#6E5A3E"), rng, 0.1, 0.03))
    # ---- the stair and lift towers: open to the decks at the sides, a glazed landing strip on the front, sodium lamps
    for tx in towers:
        ts = pt.Shell(tx - tw / 2, -7.3, tx + tw / 2, y0, -0.5, zp + 3.0)
        for z in floors:
            ts.opening(1, 2.25, 1.25, z, 2.3, reveal=0.2)
            ts.opening(3, 0.75, 1.25, z, 2.3, reveal=0.2)
            win(g, ts, 0, tw / 2, z + 1.2, 1.4, 1.9, rng, frame_col=fr["frame_col"], lit_p=0.0, modes=(["none"], [1]), room_wall=mats.srgb("#B4BCA0"), floor_dz=-0.4,
                room_depth=2.0, lamp="sodium", sill=None, transom=0.5)
        door_in(g, ts, 0, tw / 2, zf, 1.4, 2.2, rng, mats.srgb("#3A3D40"), glazed=0.6)
        ts.build(g, ("m_stone_concrete", (0.86, 0.86, 0.84)), walls=(0, 1, 3), zsplit=floors, uvoff=(rng.uniform(0, 2), 0.0), cell=3.6, bevel=False)
        g.box((tx - tw / 2 - 0.05, -7.35, zp + 3.0), (tx + tw / 2 + 0.05, y0, zp + 3.15), "m_stone_concrete", (0.85, 0.85, 0.83), skip=("z0",))
        for zl in (zp + 0.7, zp + 1.7):
            g.box((tx - 1.2, -7.33, zl), (tx + 1.2, -7.3, zl + 0.6), "m_alu", (0.25, 0.26, 0.26))
    # ---- drying balconies on the far side: every other flat (A); B: a balcony to every flat, on the deck floors only
    for i, z in enumerate(floors):
        if variant == "b" and z not in deck_floors:
            continue
        for j in (range(0, nfl, 2) if variant == "a" else range(nfl)):
            s_ = 2.6 + j * 5.2 + (2.6 if (i % 2 and variant == "a") else 0.0)
            if s_ > LX - 2.0:
                continue
            g.push(sh.frame(2, s_, z))
            g.box((-1.3, -1.0, -0.2), (1.3, 0.0, 0.0), "m_stone_concrete", (0.88, 0.88, 0.86), skip=("y1",))
            g.box((-1.3, -1.0, 0.0), (1.3, -0.9, 1.0), "m_stone_concrete", tint(7, j, i, (0.94, 0.93, 0.9)), skip=("y1",))
            if rng.random() < 0.6:
                washing_line(g, (-1.2, -0.5, 1.7), (1.2, -0.5, 1.7), rng, z=1.7, sag=0.04)
            g.pop()
    # ---- the roof
    T.flat_roof(g, rng, x0, y0, x1, y1, zr, zp, sedum=False, gravel=0.6, coping=(0.62, 0.62, 0.6))
    if variant == "a":
        for (x, y) in ((-26.0 * sc, 2.0), (-8.0 * sc, 3.5), (8.0 * sc, 0.5), (27.0 * sc, 3.0)):
            T.vent(g, x, y, zr + 0.05, rng, h=rng.uniform(0.5, 0.9), r=0.09)
        for x in ((-12.0 * sc, 4.0 * sc, 22.0 * sc) if half > 20 else (-8.0, 6.0)):
            aerial(g, x, 2.5, zr + 0.05, rng, h=3.2, n=4)
        g.box((-4.0, 1.0, zr), (4.0, 4.5, zr + 2.4), "m_stone_concrete", (0.9, 0.9, 0.88), skip=("z0",))          # the tank room
    else:
        # B: a long low plant housing along the back edge, louvred, and a row of chimneys of the district heating flues
        plant_room(g, rng, -20.0, 2.6, 18.0, 5.4, zr, 1.7)
        for x in (-25.0, 22.0, 25.0):
            g.box((x - 0.4, 1.0, zr), (x + 0.4, 1.8, zr + 2.6), "m_brick_red", (0.6, 0.55, 0.52), skip=("z0",))
            g.box((x - 0.45, 0.95, zr + 2.6), (x + 0.45, 1.85, zr + 2.7), "m_stone_concrete", (0.7, 0.7, 0.68))
        for x in (-14.0, -2.0, 10.0):
            aerial(g, x, -1.5, zr + 0.05, rng, h=2.6, n=3)
        # the exposed stair tower at the west gable: a concrete cage with open landings and a lift shaft
        sx0, sx1 = x0 - 2.1, x0
        cage = pt.Shell(sx0, -2.4, sx1, 4.0, -0.5, zp + 2.4)
        for z in floors:
            cage.opening(3, 3.2, 4.2, z + 0.9, 1.25, reveal=0.25)
            cage.opening(0, 1.05, 1.5, z, 2.2, reveal=0.25)
        cage.build(g, ("m_stone_concrete", (0.8, 0.79, 0.76)), walls=(0, 2, 3), zsplit=floors, uvoff=(rng.uniform(0, 2), 0.0), cell=3.6, bevel=False)
        for z in floors:                                             # the flights and landings showing through the openings
            g.box((sx0 + 0.3, -2.1, z - 0.2), (sx1 - 0.2, 3.7, z), "m_stone_concrete", (0.7, 0.7, 0.68))
            g.box((sx0 + 0.35, 0.8, z + 0.95), (sx0 + 0.37, 3.6, z + 1.0), "m_iron", mats.srgb("#3E5A4A"))
            g.box((sx0 + 0.45, 3.0, z + 2.2), (sx0 + 0.75, 3.3, z + 2.3), "emit_sodium", (1.0, 1.0, 1.0))
        g.box((sx0 - 0.05, -2.45, zp + 2.4), (sx1 + 0.05, 4.05, zp + 2.55), "m_stone_concrete", (0.75, 0.75, 0.73), skip=("z0",))
        # the mural on the east gable: one framed enamel panel in the upper middle, about a third of the gable, of the
        # kind a 1960s council commissioned: a sun over a river and the town's blocks, in large flat shapes. Sixty
        # years have faded the enamel toward chalk and grey, and rain runs down over it from the coping.
        def faded(hexc, k=0.55):
            c = np.array(mats.srgb(hexc))
            grey = np.full(3, c.mean())
            return tuple(np.clip((c * (1 - k) + grey * k) * 0.85 + 0.06, 0, 1))
        g.push(sh.frame(1, 0.0, 0.0))
        pw, ph = 5.4, 10.2
        px0 = (LY - pw) / 2
        pz0 = zr - 1.6 - ph
        fy = -0.06                                           # the panel stands 6 cm proud on its frame
        g.box((px0 - 0.18, fy - 0.04, pz0 - 0.18), (px0 + pw + 0.18, 0.0, pz0 + ph + 0.18), "m_alu", (0.42, 0.42, 0.4), skip=("y1",))   # the steel frame
        def rect(xa, za, xb, zb, c, d=0.0):
            g.quad((px0 + xa, fy - 0.045 - d, pz0 + za), (px0 + xb, fy - 0.045 - d, pz0 + za), (px0 + xb, fy - 0.045 - d, pz0 + zb), (px0 + xa, fy - 0.045 - d, pz0 + zb), "m_paint", c)
        rect(0.0, 0.0, pw, ph, faded("#C9BFA6", 0.3))                                         # the ground: chalky cream
        rect(0.0, ph * 0.62, pw, ph, faded("#6E8FA6", 0.45), 0.003)                           # the sky band, a pale blue
        sun_c, sun_r = (pw * 0.62, ph * 0.8), 1.15                                            # the sun: an ochre disc
        n = 20
        pts = [(px0 + sun_c[0] + sun_r * math.cos(2 * math.pi * k / n), fy - 0.052, pz0 + sun_c[1] + sun_r * math.sin(2 * math.pi * k / n)) for k in range(n)]
        g.add(pts, [tuple(range(n))[::-1]], "m_paint", faded("#D99A2E", 0.4))
        for k, zz in enumerate((ph * 0.44, ph * 0.38, ph * 0.32)):                           # the river: three bands of blue-green
            rect(0.0, zz, pw, zz + 0.32, faded(("#3E6A6E", "#567E7A", "#2E5260")[k], 0.45), 0.006)
        xs = 0.2                                                                               # the town: stepped blocks, slab and tower
        for (w, h, c) in ((0.9, 1.6, "#8A4A3A"), (0.7, 2.6, "#5A5E62"), (1.1, 1.2, "#B8642E"), (0.6, 3.4, "#4A4E52"), (1.0, 2.0, "#8A6A4A"), (0.7, 1.4, "#7A3E3A")):
            rect(xs, ph * 0.5, xs + w, ph * 0.5 + h, faded(c, 0.5), 0.009)
            for wz in np.arange(ph * 0.5 + 0.3, ph * 0.5 + h - 0.2, 0.45):                   # their windows, as dark slits
                rect(xs + 0.12, wz, xs + w - 0.12, wz + 0.1, faded("#2E3236", 0.3), 0.012)
            xs += w + 0.05
        rect(0.0, 0.0, pw, ph * 0.3, faded("#6E7A4A", 0.5), 0.003)                           # the fields below the river
        for k in range(4):                                                                     # furrows as long diagonals
            x0_ = 0.3 + k * 1.3
            g.add([(px0 + x0_, fy - 0.058, pz0 + 0.2), (px0 + x0_ + 0.18, fy - 0.058, pz0 + 0.2), (px0 + x0_ + 1.0, fy - 0.058, pz0 + ph * 0.28), (px0 + x0_ + 0.82, fy - 0.058, pz0 + ph * 0.28)],
                  [(3, 2, 1, 0)], "m_paint", faded("#5A6438", 0.5))
        # rain: dark streaks from the coping over the panel and down the concrete below it (cut as strips, so the tint has vertices)
        for k in range(9):
            xr = rng.uniform(-0.1, pw + 0.1)
            ln = rng.uniform(ph * 0.3, ph + 1.2)
            wr = rng.uniform(0.04, 0.1)
            ztop = pz0 + ph + 0.18
            cs = np.array([[0.62, 0.61, 0.58], [0.62, 0.61, 0.58], [0.4, 0.4, 0.38], [0.4, 0.4, 0.38]])      # darkest at the coping, fading down
            g.add([(px0 + xr, fy - 0.07, ztop - ln), (px0 + xr + wr, fy - 0.07, ztop - ln), (px0 + xr + wr, fy - 0.07, ztop), (px0 + xr, fy - 0.07, ztop)],
                  [(3, 2, 1, 0)], "m_matte", cs)
        g.pop()
    # ---- the ground: a paved forecourt, bins, the passage
    T.paving(g, rng, x0, -7.45, x1, y0, "m_paving", z=0.015, col=(0.82, 0.82, 0.8))
    T.paving(g, rng, -2.7, y1, 2.7, 7.45, "m_paving", z=0.015, col=(0.82, 0.82, 0.8))
    for x in (-half + 3.2, -half + 3.9, half - 4.6, half - 3.9, half - 3.2):
        g.lathe([(0.3, 0.0), (0.33, 1.05), (0.35, 1.08), (0.0, 1.12)], 10, "m_zinc", vg.tint(GALV, rng, 0.12, 0.0), center=(x, -6.8, 0.0))   # the big communal bins
    if variant == "b":
        g.anchor("door_b", (x0 - 1.0, -2.9, zf))
    g.anchor("door", (towers[0], -7.6, zf))
    if len(towers) > 1:
        g.anchor("door_b", (towers[1], -7.6, zf))
    return {"main": g, "plants": P, "age": 0.6}


# ================================================================ The Quiet: white concrete frames, timber, glass, planting
def facade(g, P, rng, a, b, levels, nb, st, ends=(True, True)):
    """A framed facade from a to b (the outside on the right of a->b, as the Shell walks): a white concrete slab edge at
    every floor, piers between bays, and in each bay floor-to-ceiling glass with a room behind, or a timber panel with a
    window, or a balcony with its planter and its household. levels: [(z, h, kind)]; st: the style (see the callers)."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    d = b - a
    L = float(np.linalg.norm(d))
    t = d / L
    n_in = np.array([-t[1], t[0]])            # into the building
    g.push(vg.frame((a[0], a[1], 0.0), (t[0], t[1], 0.0), (n_in[0], n_in[1], 0.0), (0, 0, 1)))
    pw, sh_ = st.get("pier", 0.36), st.get("slab", 0.36)
    wc = st.get("white", (0.95, 0.95, 0.93))
    bw = L / nb
    for li, (z, h, kind) in enumerate(levels):
        # the slab edge under this floor (and the coping on top of the last one)
        g.box((0.0, -0.06, z - sh_), (L, 0.0, z), "m_stone_concrete_white", vg.tint(wc, rng, 0.02, 0.0), skip=("y1",), uvoff=(rng.uniform(0, 2), 0))
        zt = z + h - sh_
        for i in range(nb):
            bx0, bx1 = i * bw, (i + 1) * bw
            ea = pw if (i > 0 or ends[0]) else 0.0
            eb = pw if (i < nb - 1 or ends[1]) else 0.0
            # piers between bays (white), full storey
            if i > 0 or ends[0]:
                g.box((bx0 - (pw / 2 if i > 0 else 0.0), -st.get("pier_out", 0.04), z), (bx0 + pw / 2, 0.0, zt), "m_stone_concrete_white", vg.tint(wc, rng, 0.02, 0.0), skip=("y1", "z0", "z1"))
            if i == nb - 1 and ends[1]:
                g.box((bx1 - pw / 2, -st.get("pier_out", 0.04), z), (bx1, 0.0, zt), "m_stone_concrete_white", vg.tint(wc, rng, 0.02, 0.0), skip=("y1", "z0", "z1"))
            xa, xb = bx0 + (pw / 2 if i > 0 else (pw if ends[0] else 0.0)), bx1 - (pw / 2 if i < nb - 1 else (pw if ends[1] else 0.0))
            typ = st["bay"](li, i, kind, rng)
            _bay_2045(g, P, rng, xa, xb, z, zt, typ, st, li, i)
    zl = levels[-1][0] + levels[-1][1]
    g.box((0.0, -0.06, zl - sh_), (L, 0.0, zl), "m_stone_concrete_white", vg.tint(wc, rng, 0.02, 0.0), skip=("y1",))
    g.pop()


def _bay_2045(g, P, rng, xa, xb, z, zt, typ, st, li, i):
    w = xb - xa
    h = zt - z
    cx = (xa + xb) / 2
    timber = st["timber"](li, rng)
    lit_p = st.get("lit", 0.2)
    recess = 0.28
    # the reveal: soffit and sill faces between the frame line and the glass
    g.quad((xa, 0.0, zt), (xb, 0.0, zt), (xb, recess, zt), (xa, recess, zt), "m_stone_concrete_white", (0.8, 0.8, 0.78))
    if typ in ("glass", "balcony", "shop", "lobby"):
        g.push(vg.translate(cx, recess, z))
        frame = st.get("frame", ANTH)
        nm = st.get("mull", 1)
        cheap_window(g, w, h, rng, frame_col=frame, frame_slot="m_alu", mull=tuple((k_ + 1) / (nm + 1) for k_ in range(nm)), transom=None if typ != "shop" else 0.8,
                     y0=0.0, lit_p=0.55 if typ in ("shop", "lobby") else lit_p, curtains=CURT_95, modes=(["none", "blind", "curtains"], [55, 25, 20]) if typ not in ("shop", "lobby") else (["none"], [1]),
                     floor_dz=-0.02, room_depth=5.0 if typ in ("shop", "lobby") else 3.5, room_w=(w / 2 + 0.2, w / 2 + 0.2), room_wall=mats.srgb("#D8CBB4") if typ != "lobby" else mats.srgb("#B89A72"),
                     furniture=typ == "shop")
        g.pop()
        # vertical timber fins over the glass: the tower's timber, a sunshade that weathers
        for k in range(st.get("fins", 0)):
            fx = xa + w * (k + 1) / (st["fins"] + 1)
            g.box((fx - 0.03, -0.32, z + 0.02), (fx + 0.03, 0.0, zt - 0.02), timber[0], timber[1], skip=("y1", "z0", "z1"))
    else:   # a timber panel with a window
        ww = min(1.4, w - 0.9)
        wx0, wx1 = cx - ww / 2, cx + ww / 2
        wz0, wz1 = z + 0.75, min(zt - 0.25, z + 2.45)
        for (p, q) in (((xa, z), (xb, wz0)), ((xa, wz1), (xb, zt)), ((xa, wz0), (wx0, wz1)), ((wx1, wz0), (xb, wz1))):
            g.quad((p[0], 0.0, p[1]), (q[0], 0.0, p[1]), (q[0], 0.0, q[1]), (p[0], 0.0, q[1]), timber[0], timber[1], uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
        # vertical battens over the boards (only where asked: they cost)
        for k in range(int(w / 0.3) if st.get("battens") else 0):
            bx = xa + 0.15 + k * 0.3
            if wx0 - 0.05 < bx < wx1 + 0.05:
                for (za, zb) in ((z, wz0 - 0.03), (wz1 + 0.03, zt)):
                    g.box((bx - 0.022, -0.026, za), (bx + 0.022, 0.0, zb), timber[0], tuple(v * rng.uniform(0.93, 1.03) for v in timber[1]), skip=("y1", "z0", "z1"))
            else:
                g.box((bx - 0.022, -0.026, z), (bx + 0.022, 0.0, zt), timber[0], tuple(v * rng.uniform(0.93, 1.03) for v in timber[1]), skip=("y1", "z0", "z1"))
        for (p, q) in (((wx0, wz0), (wx1, wz0)), ((wx0, wz1), (wx1, wz1))):
            pass
        g.quad((wx0, 0.0, wz1), (wx1, 0.0, wz1), (wx1, 0.18, wz1), (wx0, 0.18, wz1), timber[0], tuple(v * 0.7 for v in timber[1]))
        g.quad((wx0, 0.18, wz0), (wx1, 0.18, wz0), (wx1, 0.0, wz0), (wx0, 0.0, wz0), "m_alu", CAP)
        g.quad((wx0, 0.0, wz0), (wx0, 0.18, wz0), (wx0, 0.18, wz1), (wx0, 0.0, wz1), timber[0], tuple(v * 0.8 for v in timber[1]))
        g.quad((wx1, 0.18, wz0), (wx1, 0.0, wz0), (wx1, 0.0, wz1), (wx1, 0.18, wz1), timber[0], tuple(v * 0.8 for v in timber[1]))
        g.push(vg.translate(cx, 0.18, wz0))
        cheap_window(g, ww, wz1 - wz0, rng, frame_col=st.get("frame", ANTH), y0=0.0, lit_p=lit_p, curtains=CURT_95, modes=(["none", "blind", "curtains"], [50, 30, 20]),
                     room_w=(ww / 2 + 0.6, ww / 2 + 0.6), room_depth=3.0, room_wall=mats.srgb("#D8CBB4"))
        g.pop()
    if typ == "balcony":
        bd = st.get("balcony_d", 1.6)
        g.box((xa - 0.18, -bd, z - 0.24), (xb + 0.18, 0.0, z), "m_stone_concrete_white", vg.tint(st.get("white", (0.95,) * 3), rng, 0.02, 0.0), skip=("y1",))
        g.box((xa - 0.12, -bd + 0.02, z), (xb + 0.12, -0.02, z + 0.03), "m_timber_clad", (0.92, 0.92, 0.92), skip=("y1", "z0"), uvrot=True)
        # glass balustrade with a slim rail, then the planter along the front, spilling green
        for yy, order in ((-bd + 0.04, (0, 1, 2, 3)), (-bd + 0.05, (3, 2, 1, 0))):
            g.add([(xa - 0.1, yy, z + 0.05), (xb + 0.1, yy, z + 0.05), (xb + 0.1, yy, z + 1.05), (xa - 0.1, yy, z + 1.05)], [order], "glass_window")
        g.box((xa - 0.1, -bd + 0.02, z + 1.05), (xb + 0.1, -bd + 0.07, z + 1.09), "m_alu", (0.75, 0.75, 0.74))
        if st.get("planted", True):
            pz = z + 0.03
            px0, px1 = xa - 0.05, xb + 0.05
            g.box((px0, -bd + 0.08, pz), (px1, -bd + 0.62, pz + 0.55), "m_stone_concrete_white", (0.9, 0.9, 0.88), skip=("y1", "z0"))
            # the planting: dense leaves just over the rim, in drifts of lighter and darker green (and the odd dry patch)
            T.grid(g, px0 + 0.04, -bd + 0.12, px1 - 0.04, -bd + 0.58, pz + 0.6, "m_planting", rng, cell=0.45, var=0.22, base=(0.72, 0.74, 0.62), warm=0.5)
            g.box((px0 + 0.02, -bd + 0.07, pz + 0.5), (px1 - 0.02, -bd + 0.12, pz + 0.6), "m_planting", (0.6, 0.62, 0.52), skip=("y1", "z0", "z1"))
            if st.get("plants") and li <= 2 and rng.random() < st["plants"]:
                for k in range(int((px1 - px0) / 1.1)):
                    T.plant(g, P, "grass_tuft_a", (px0 + 0.5 + k * 1.1, -bd + 0.35, pz + 0.55), rng, 0.8)
        life = rng.random() if st.get("life", True) else 1.0
        if life < 0.35:
            table_light(g, cx + rng.uniform(-0.5, 0.5), -bd * 0.4, rng, n=2, z=z + 0.03, r=0.3)
        elif life < 0.5:
            T.airer(g, cx, -bd * 0.45, rng.uniform(-6, 6), rng, z=z + 0.03)
        elif life < 0.62:
            T.parasol(g, cx, -bd * 0.45, z + 0.03, rng, r=0.95, up=True)
        elif life < 0.75:      # a rug, the brightest thing on a balcony from above
            c = np.array(rng.choice(T.RUGS))
            g.add([(cx - 0.75, -bd * 0.75, z + 0.04), (cx + 0.75, -bd * 0.75, z + 0.04), (cx + 0.75, -bd * 0.2, z + 0.04), (cx - 0.75, -bd * 0.2, z + 0.04)], [(0, 1, 2, 3)], "m_matte", c)


def _timber_mix(lower=8):
    """Which timber a bay shows: the tower's own larch goes silver low down and on the weather sides, stays honey up high
    and under the balconies."""
    def f(li, rng):
        if li < lower and rng.random() < 0.75:
            return ("m_timber_clad", vg.tint((1.0, 0.98, 0.95), rng, 0.05, 0.02))
        return ("m_timber_new", vg.tint((1.0, 0.97, 0.93), rng, 0.06, 0.02))
    return f


def build_tower_timber(seed=2045):
    """3x3 tiles: the timber-hybrid tower of The Quiet, 28 storeys: a white concrete frame, larch fins and panels, floor-to-
    ceiling glass, planted balconies that wind up the corners floor by floor; a double-height glazed lobby and cafe under a
    timber canopy; a roof garden under a solar pergola, the window-cleaning crane. 250 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P = []
    R = 9.6
    zf, hl, hu, n = 0.15, 5.0, 3.1, 27
    levels = [(zf, hl, "lobby")] + [(zf + hl + i * hu, hu, "res") for i in range(n)]
    ztop = zf + hl + n * hu

    def bay(li, i, kind, rng_):
        if kind == "lobby":
            return "lobby"
        corner = (i == 0) if (li % 2 == 0) else (i == 4)
        if corner:
            return "balcony"
        return "glass" if rng_.random() < 0.62 else "timber"
    st = dict(bay=bay, timber=_timber_mix(9), fins=2, lit=0.18, balcony_d=1.7, planted=True, plants=0.3, frame=ANTH, pier=0.42, pier_out=0.16, slab=0.26)
    corners = [(-R, -R), (R, -R), (R, R), (-R, R)]
    for k in range(4):
        facade(g, P, rng, corners[k], corners[(k + 1) % 4], levels, 5, st)
    # the corner piers, full height, and the roof
    for (x, y) in corners:
        g.box((x - 0.3, y - 0.3, -0.3), (x + 0.3, y + 0.3, ztop + 1.2), "m_stone_concrete_white", (0.95, 0.95, 0.93), skip=("z0",))
    T.flat_roof(g, rng, -R, -R, R, R, ztop, ztop + 1.1, sedum=True, gravel=0.6, coping=(0.85, 0.85, 0.83))
    # the roof garden: decks and planters, a solar pergola, the lift overrun, the cleaning crane on its track
    T.deck(g, rng, -6.5, -6.5, 2.0, 1.0, ztop + 0.08)
    for (x0_, y0_, x1_, y1_) in ((-7.0, -7.6, 2.5, -7.0), (-7.6, -7.0, -7.0, 1.5)):
        T.planter(g, P, rng, x0_, y0_, x1_, y1_, h=0.6, kind="timber", z=ztop + 0.12, plants=("grass_tuft_a",), step=1.2, scale=0.9)
    table_light(g, -3.0, -3.0, rng, n=4, z=ztop + 0.12, r=0.45)
    table_light(g, -1.0, -0.8, rng, n=3, z=ztop + 0.12, r=0.4)
    for x in (-6.5, -2.0, 2.0):
        for y in (-6.5, 1.0):
            g.beam((x, y, ztop + 0.1), (x, y, ztop + 2.8), 0.12, 0.12, "m_stone_concrete_white", (0.92, 0.92, 0.9), up=(1, 0, 0))
    for k in range(5):
        for j in range(3):
            q = np.array([-6.5 + k * 1.72, -6.5 + j * 2.6, ztop + 2.85])
            g.quad(q, q + (1.7, 0, 0), q + (1.7, 2.55, 0), q + (0, 2.55, 0), "m_solar", (0.95, 0.95, 0.95), uv=[(0, 0), (1.7, 0), (1.7, 2.55), (0, 2.55)])
            g.quad(q + (0, 2.55, -0.02), q + (1.7, 2.55, -0.02), q + (1.7, 0, -0.02), q + (0, 0, -0.02), "nosnow_under", (0.3, 0.3, 0.3))
    g.box((3.0, 2.0, ztop), (7.6, 7.6, ztop + 3.4), "m_stone_concrete_white", (0.93, 0.93, 0.91), skip=("z0",))
    T.green_top(g, rng, 3.0, 2.0, 7.6, 7.6, ztop + 3.4)
    for x in (-R + 0.6, R - 0.6):
        g.box((x - 0.1, -R + 0.8, ztop + 1.1), (x + 0.1, R - 0.8, ztop + 1.25), "m_zinc", GALV)
    g.box((-R + 0.4, 4.6, ztop + 1.25), (R - 0.4, 5.4, ztop + 2.3), "m_alu", (0.88, 0.88, 0.86))          # the cleaning crane's gantry
    g.box((-0.6, 4.4, ztop + 2.3), (0.6, 5.6, ztop + 3.4), "m_alu", (0.88, 0.88, 0.86))
    g.beam((0.0, 5.0, ztop + 3.2), (0.0, -R - 0.9, ztop + 3.2), 0.35, 0.45, "m_alu", (0.88, 0.88, 0.86), up=Z)
    g.box((-0.9, -R - 1.1, ztop + 1.4), (0.9, -R - 0.6, ztop + 1.9), "m_alu", (0.8, 0.8, 0.78))
    for xx in (-0.7, 0.7):
        g.beam((xx, -R - 0.85, ztop + 3.0), (xx, -R - 0.85, ztop + 1.9), 0.02, 0.02, "m_zinc", GALV, up=(1, 0, 0))
    # the street: a timber canopy over the lobby on the two street sides, cafe tables, bikes, benches, planters
    zc = zf + hl - 0.4
    for (p0, p1) in (((-R - 1.8, -R - 1.8), (R + 1.0, -R)), ((-R - 1.8, -R), (-R, R + 1.0))):
        g.box((p0[0], p0[1], zc), (p1[0], p1[1], zc + 0.35), "m_timber_new", (0.95, 0.92, 0.88), skip=())
    T.paving(g, rng, -11.45, -11.45, 11.45, -R, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    T.paving(g, rng, -11.45, -R, -R, 11.45, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    for k in range(3):
        table_light(g, -6.0 + k * 2.3, -10.6, rng, n=2, r=0.32)
    T.parasol(g, -3.7, -10.2, 0.0, rng, r=1.1, up=True)
    for k in range(3):
        T.bike_stand(g, 2.5 + k * 2.0, -10.6, 0.0)
    for k in range(2):
        T.bike(g, 2.5 + k * 2.0, -10.75, rng.uniform(-3, 3), rng, lean=-6.0)
    T.bench(g, -10.7, -3.0, 90.0, rng)
    T.planter(g, P, rng, -11.3, 2.0, -10.6, 6.0, h=0.5, kind="concrete", plants=("grass_tuft_b", "grass_tuft_a"), step=0.8, scale=0.8)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.3}


def build_court(seed=2040):
    """6x6 tiles: the courtyard block of The Quiet. Four wings round a garden: five storeys to the south so the sun gets
    in, six east and west, seven to the north; white concrete frames, larch panels and fins, deep planted balconies to
    the court and the south; workshops and a cafe behind big glass on the street, a gate through each long wing; green
    roofs with solar glass pergolas, a roof terrace and a rooftop greenhouse; in the court paths, raised beds, a timber
    play frame, benches and bikes, and four spots for real trees (anchors tree_a..d). 300 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P = []
    E, I = 22.5, 11.0
    zf, hg, hu = 0.15, 3.8, 3.05
    lv = lambda nf, ground="res": [(zf, hg, ground)] + [(zf + hg + i * hu, hu, "res") for i in range(nf - 1)]
    top = lambda nf: zf + hg + (nf - 1) * hu
    NS, NW, NN = 5, 6, 7

    def bay_out(li, i, kind, rng_):
        if kind == "shop":
            return "shop"
        return "glass" if rng_.random() < 0.45 else "timber"

    def bay_court(li, i, kind, rng_):
        if li == 0:
            return "glass" if rng_.random() < 0.6 else "timber"
        return "balcony" if (i + li) % 2 == 0 else ("glass" if rng_.random() < 0.5 else "timber")

    def bay_south(li, i, kind, rng_):
        if kind == "shop":
            return "shop"
        return "balcony" if (li > 0 and i % 3 == 1) else ("glass" if rng_.random() < 0.55 else "timber")
    S_out = dict(bay=bay_south, timber=_timber_mix(2), fins=0, lit=0.2, life=False, balcony_d=0.95, planted=True, plants=0.12, pier=0.32)
    O_out = dict(bay=bay_out, timber=_timber_mix(2), fins=1, lit=0.2, planted=True, plants=0.0, pier=0.32)
    C_in = dict(bay=bay_court, timber=_timber_mix(3), fins=0, lit=0.22, balcony_d=2.0, planted=True, plants=0.1, pier=0.32)
    # the south wing: shops on the street, a gate in the middle
    facade(g, P, rng, (-E, -E), (-2.0, -E), lv(NS, "shop"), 6, S_out)
    facade(g, P, rng, (2.0, -E), (E, -E), lv(NS, "shop"), 6, S_out)
    facade(g, P, rng, (E, -E), (E, -I), lv(NS), 3, O_out)
    facade(g, P, rng, (-E, -I), (-E, -E), lv(NS), 3, O_out)
    facade(g, P, rng, (I, -I), (2.0, -I), lv(NS), 3, C_in)
    facade(g, P, rng, (-2.0, -I), (-I, -I), lv(NS), 3, C_in)
    # the gate: a passage through the south wing at the ground floor, its upper floors bridging over
    gate_lv = lv(NS)[1:]
    facade(g, P, rng, (-2.0, -E), (2.0, -E), gate_lv, 1, S_out, ends=(False, False))
    facade(g, P, rng, (2.0, -I), (-2.0, -I), gate_lv, 1, C_in, ends=(False, False))
    T.room(g, -2.0, -E, 2.0, -I, zf - 0.05, zf + hg - 0.36, wall=(0.6, 0.58, 0.54), ceil=(0.5, 0.42, 0.32), floor=("m_paving", (0.85, 0.85, 0.83)), walls=("x0", "x1"))
    # east and west wings
    facade(g, P, rng, (E, -I), (E, I), lv(NW), 6, O_out)
    facade(g, P, rng, (I, I), (I, -I), lv(NW), 6, C_in)
    facade(g, P, rng, (-E, I), (-E, -I), lv(NW), 6, O_out)
    facade(g, P, rng, (-I, -I), (-I, I), lv(NW), 6, C_in)
    top_w = [lv(NW)[-1]]
    facade(g, P, rng, (I, -I), (E, -I), top_w, 3, O_out)          # their south ends, above the lower south wing
    facade(g, P, rng, (-E, -I), (-I, -I), top_w, 3, O_out)
    # the north wing
    facade(g, P, rng, (E, E), (2.0, E), lv(NN), 5, O_out)
    facade(g, P, rng, (-2.0, E), (-E, E), lv(NN), 5, O_out)
    facade(g, P, rng, (2.0, E), (-2.0, E), lv(NN)[1:], 1, O_out, ends=(False, False))
    facade(g, P, rng, (-E, E), (-E, I), lv(NN), 3, O_out)
    facade(g, P, rng, (E, I), (E, E), lv(NN), 3, O_out)
    facade(g, P, rng, (-I, I), (-2.0, I), lv(NN), 3, C_in)
    facade(g, P, rng, (2.0, I), (I, I), lv(NN), 3, C_in)
    facade(g, P, rng, (-2.0, I), (2.0, I), lv(NN)[1:], 1, C_in, ends=(False, False))
    T.room(g, -2.0, I, 2.0, E, zf - 0.05, zf + hg - 0.36, wall=(0.6, 0.58, 0.54), ceil=(0.5, 0.42, 0.32), floor=("m_paving", (0.85, 0.85, 0.83)), walls=("x0", "x1"))
    top_n = [lv(NN)[-1]]
    facade(g, P, rng, (-E, I), (-I, I), top_n, 3, O_out)
    facade(g, P, rng, (I, I), (E, I), top_n, 3, O_out)
    # ---- the roofs
    zs, zw, zn = top(NS), top(NW), top(NN)
    T.flat_roof(g, rng, -E, -E, E, -I, zs, zs + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    T.flat_roof(g, rng, -E, -I, -I, I, zw, zw + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    T.flat_roof(g, rng, I, -I, E, I, zw, zw + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    T.flat_roof(g, rng, -E, I, E, E, zn, zn + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    # the south roof is the terrace everyone uses: deck, planters, tables, a parasol, washing
    T.deck(g, rng, -12.0, -21.5, 12.0, -16.0, zs + 0.1)
    for k in range(4):
        table_light(g, -9.0 + k * 5.5, -18.5, rng, n=3, z=zs + 0.14, r=0.4)
    T.parasol(g, -3.5, -18.5, zs + 0.14, rng, r=1.3)
    T.parasol(g, 7.5, -18.5, zs + 0.14, rng, r=1.3)
    T.planter(g, P, rng, -12.0, -15.9, 12.0, -15.4, h=0.55, kind="timber", z=zs + 0.14, plants=("grass_tuft_a",), step=1.6, scale=0.9)
    airer_spots = ((14.0, -19.0), (-15.5, -18.0))
    for (x, y) in airer_spots:
        T.airer(g, x, y, rng.uniform(-10, 10), rng, z=zs + 0.08)
    # solar glass pergolas on the north and east roofs, a greenhouse on the west roof
    for (x0_, y0_, x1_, y1_, z_) in ((-20.0, 13.0, 20.0, 20.5, zn), (13.0, -9.0, 20.5, 9.0, zw)):
        for x in np.arange(x0_, x1_ + 0.01, 4.0):
            for y in (y0_, y1_):
                g.beam((x, y, z_ + 0.1), (x, y, z_ + 2.7), 0.1, 0.1, "m_zinc", GALV, up=(1, 0, 0))
        nx, ny = int((x1_ - x0_) / 1.72), int((y1_ - y0_) / 1.06)
        for ix in range(nx):
            for iy in range(ny):
                if rng.random() < 0.04:
                    continue
                q = np.array([x0_ + ix * 1.72, y0_ + iy * 1.06, z_ + 2.75])
                g.quad(q, q + (1.7, 0, 0), q + (1.7, 1.04, 0), q + (0, 1.04, 0), "m_solar", vg.tint((0.95, 0.95, 0.95), rng, 0.04, 0.0), uv=[(0, 0), (1.7, 0), (1.7, 1.04), (0, 1.04)])
        g.quad((x0_, y1_, z_ + 2.73), (x1_, y1_, z_ + 2.73), (x1_, y0_, z_ + 2.73), (x0_, y0_, z_ + 2.73), "nosnow_under", (0.35, 0.35, 0.35))
    gx0, gx1, gy0, gy1 = -20.5, -13.5, -6.0, 2.0
    g.box((gx0, gy0, zw + 0.1), (gx1, gy1, zw + 0.5), "m_stone_concrete_white", (0.9, 0.9, 0.88), skip=("z0",))
    for (p, q, r_, s_) in (((gx0, gy0), (gx1, gy0), (gx1, gy1), (gx0, gy1)),):
        pass
    for yy, order in ((gy0, (0, 1, 2, 3)), (gy1, (1, 0, 3, 2))):
        g.add([(gx0, yy, zw + 0.5), (gx1, yy, zw + 0.5), (gx1, yy, zw + 2.6), (gx0, yy, zw + 2.6)], [order], "glass_window")
    for xx, order in ((gx0, (1, 0, 3, 2)), (gx1, (0, 1, 2, 3))):
        g.add([(xx, gy0, zw + 0.5), (xx, gy1, zw + 0.5), (xx, gy1, zw + 2.6), (xx, gy0, zw + 2.6)], [order], "glass_window")
    for yy in (gy0, gy1):
        g.add([(gx0, yy, zw + 2.6), (gx1, yy, zw + 2.6), (gx1, (gy0 + gy1) / 2, zw + 3.6), (gx0, (gy0 + gy1) / 2, zw + 3.6)], [(0, 1, 2, 3) if yy == gy0 else (1, 0, 3, 2)], "glass_window")
    for x in np.arange(gx0, gx1 + 0.01, 1.0):
        g.beam((x, gy0, zw + 0.5), (x, gy0, zw + 2.6), 0.04, 0.04, "m_alu", (0.85, 0.85, 0.83), up=(1, 0, 0))
        g.beam((x, gy0, zw + 2.6), (x, (gy0 + gy1) / 2, zw + 3.6), 0.04, 0.04, "m_alu", (0.85, 0.85, 0.83), up=Z)
    for k in range(3):
        g.box((gx0 + 0.5 + k * 2.2, gy0 + 1.0, zw + 0.5), (gx0 + 2.2 + k * 2.2, gy1 - 1.0, zw + 1.2), "m_timber_new", (0.9, 0.88, 0.84))
        g.quad((gx0 + 0.55 + k * 2.2, gy0 + 1.05, zw + 1.21), (gx0 + 2.15 + k * 2.2, gy0 + 1.05, zw + 1.21), (gx0 + 2.15 + k * 2.2, gy1 - 1.05, zw + 1.21), (gx0 + 0.55 + k * 2.2, gy1 - 1.05, zw + 1.21), "m_sedum", (0.8, 1.0, 0.75))
    # ---- the court
    T.paving(g, rng, -I, -I, I, -7.5, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    T.paving(g, rng, -1.2, -7.5, 1.2, I, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    T.paving(g, rng, -I, 7.5, I, I, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    for (x0_, y0_, x1_, y1_) in ((-9.5, -5.5, -3.0, -3.5), (3.0, 2.5, 9.5, 4.5), (-9.5, 2.5, -4.5, 4.5)):
        T.planter(g, P, rng, x0_, y0_, x1_, y1_, h=0.45, kind="timber", plants=("grass_tuft_b", "grass_tuft_a", "grass_tuft_a"), step=1.6, scale=0.8)
    # the play frame: posts, a platform, a slide
    px, py = 5.5, -3.5
    for (dx, dy) in ((-1.0, -0.8), (1.0, -0.8), (-1.0, 0.8), (1.0, 0.8)):
        g.beam((px + dx, py + dy, 0.0), (px + dx, py + dy, 2.4), 0.12, 0.12, "m_timber_new", (0.9, 0.88, 0.84), up=(1, 0, 0))
    g.box((px - 1.05, py - 0.85, 1.2), (px + 1.05, py + 0.85, 1.28), "m_timber_new", (0.9, 0.88, 0.84))
    g.add([(px + 1.05, py - 0.35, 1.25), (px + 1.05, py + 0.35, 1.25), (px + 3.2, py + 0.35, 0.15), (px + 3.2, py - 0.35, 0.15)], [(0, 1, 2, 3), (3, 2, 1, 0)][:1], "m_alu", (0.75, 0.76, 0.75))
    g.add([(px + 1.05, py - 0.35, 1.245), (px + 3.2, py - 0.35, 0.145), (px + 3.2, py + 0.35, 0.145), (px + 1.05, py + 0.35, 1.245)], [(0, 1, 2, 3)], "nosnow_under", (0.5, 0.5, 0.5))
    g.box((px - 1.6, py - 1.4, -0.05), (px + 3.6, py + 1.4, 0.03), "m_paving_gravel", (0.85, 0.82, 0.76), skip=("z0",))
    for (x, y, r) in ((-8.5, -1.0, 0.0), (8.5, 6.0, 180.0)):
        T.bench(g, x, y, r, rng)
    for k in range(5):
        T.bike_stand(g, -9.5 + k * 0.85, 9.6, 90.0)
        if k % 2 == 0:
            T.bike(g, -9.35 + k * 0.85, 9.6, 90.0 + rng.uniform(-5, 5), rng, lean=6.0 * rng.choice((-1, 1)), crate=rng.random() < 0.3)
    for k, (x, y) in enumerate(((-6.0, 0.5), (6.5, 0.5), (-6.0, -8.8), (7.0, 8.8))):
        g.anchor(f"tree_{'abcd'[k]}", (x, y, 0.0))
    # ---- the street: the cafe's tables, bikes, a bench
    T.paving(g, rng, -23.45, -23.45, 23.45, -E, "m_paving", z=0.015, col=(0.9, 0.9, 0.88))
    for k in range(3):            # the cafe's tables, in the court by the gate
        table_light(g, -6.5 + k * 2.2, -9.0, rng, n=2, r=0.32)
    for k in range(2):
        T.bike(g, 9.0 + k * 1.8, -22.95, rng.uniform(-3, 3), rng, lean=-7.0)
    g.anchor("door", (0.0, -E - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.3}


# ================================================================ the rest of P1, era by era
def build_semi_1930_b(seed=1931):
    """semi B: the pair in red brick throughout, a gabled dormer over each bay rendered white with mock timbering."""
    out = build_semi_1930("b", seed)
    return out


def _deco_corner(g, cx, cy, sx, z, R, run_x, run_y, rng):
    """A deco balcony wrapping a front corner: a straight run along the front, one down the side, a quarter round between,
    a solid rendered parapet with a tube rail. sx = -1 for the left corner."""
    wc = vg.tint((0.97, 0.97, 0.95), rng, 0.02, 0.0)
    a0, a1 = (180.0, 270.0) if sx < 0 else (270.0, 360.0)
    g.lathe([(0.0, -0.18), (R, -0.18), (R, 0.0), (0.0, 0.0)], 8, "m_plaster_white", wc, center=(cx, cy, z), arc=(a0, a1), cap_ends=False)
    g.lathe([(R - 0.1, 0.0), (R, 0.0), (R, 0.95), (R - 0.1, 0.95), (R - 0.1, 0.0)], 8, "m_plaster_white", wc, center=(cx, cy, z), arc=(a0, a1), cap_ends=False)
    g.lathe([(R - 0.06, 1.12), (R - 0.04, 1.12), (R - 0.04, 1.14), (R - 0.06, 1.14), (R - 0.06, 1.12)], 8, "m_iron", mats.IRON, center=(cx, cy, z), arc=(a0, a1), cap_ends=False)
    # the straight runs
    xa, xb = (cx, cx + run_x) if sx < 0 else (cx - run_x, cx)
    g.box((xa, cy - R, z - 0.18), (xb, cy, z), "m_plaster_white", wc, skip=("y1",))
    g.box((xa, cy - R, z), (xb, cy - R + 0.1, z + 0.95), "m_plaster_white", wc, skip=("y1",))
    g.box((xa, cy - R + 0.02, z + 1.12), (xb, cy - R + 0.04, z + 1.14), "m_iron", mats.IRON)
    xs0, xs1 = (cx - R, cx) if sx < 0 else (cx, cx + R)
    g.box((xs0, cy, z - 0.18), (xs1, cy + run_y, z), "m_plaster_white", wc)
    xp0, xp1 = (cx - R, cx - R + 0.1) if sx < 0 else (cx + R - 0.1, cx + R)
    g.box((xp0, cy, z), (xp1, cy + run_y, z + 0.95), "m_plaster_white", wc)


def build_deco_flats(seed=1935):
    """4x2 tiles: a four-storey deco block in white render: Crittall windows in horizontal bands, balconies wrapping the
    two front corners on curved rendered parapets, a stair tower with a tall glazed strip rising as a fin over the roof,
    speed lines under the parapet, a flat roof. 32 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    x0, x1, y0, y1 = -14.0, 14.0, -5.0, 6.0
    zf, h, n = 0.35, 3.0, 4
    floors = [zf + i * h for i in range(n)]
    zt = zf + n * h
    zp = zt + 0.8
    sh = pt.Shell(x0, y0, x1, y1, -0.5, zp)
    LX, LY = x1 - x0, y1 - y0
    GREEN = mats.srgb("#2F4A3C")
    fr = dict(frame_col=GREEN, frame_slot="m_paint", curtains=mats.CURTAIN, lit_p=0.15, modes=(["curtains", "net", "none"], [50, 25, 25]))
    W = lambda wall, s, z, w, hh, **k: win(g, sh, wall, s, z, w, hh, rng, **{**fr, "mull": (0.33, 0.66) if w > 2 else (0.5,), "transom": 0.68, "t": 0.04,
                                                                          "sill": ("m_plaster_white", (0.9, 0.9, 0.88)), **k})
    for i, z in enumerate(floors):
        for s in (5.5, 9.4, 18.6, 22.5):
            W(0, s, z + 0.85, 2.7, 1.45)
        if i:
            W(0, 1.3, z, 0.85, 2.1, mull=(), transom=None, sill=None, floor_dz=-0.02)
            W(0, LX - 1.3, z, 0.85, 2.1, mull=(), transom=None, sill=None, floor_dz=-0.02)
        else:
            W(0, 1.6, z + 0.85, 1.6, 1.45)
            W(0, LX - 1.6, z + 0.85, 1.6, 1.45)
        for s in (2.2, 6.2, 11.0, 17.0, 21.8, 25.8):
            W(2, s, z + 0.85, 2.0 if s not in (11.0, 17.0) else 1.2, 1.45)
        for k_ in (1, 3):
            W(k_, LY / 2 + 1.5, z + 0.85, 1.6, 1.45)
    tint = panel_grid(rng)
    g.era = "1930"      # the render repaints per instance (white, cream, eau de nil, pale pink: docs/art/town-colour.md)
    REF = np.asarray(vg.paint_ref("1930", "render"))
    sh.build(g, lambda k, s, z: ("m_plaster_white", tuple(REF * np.asarray(tint(k, int(s / 4.0), int(z / 1.5), (0.97, 0.96, 0.93), 0.025)) / 0.97), vg.paint_alpha("render"))
             if z > 0.4 else ("m_brick_red", (0.5, 0.42, 0.4)),
             zsplit=[0.4] + floors + [zt], uvoff=(rng.uniform(0, 2), 0.0), cell=4.0)
    for z in floors[1:]:
        T.band(g, sh, z + 0.77, h=0.07, proud=0.05, slot="m_plaster_white", col=(0.93, 0.93, 0.9))
    for k in range(3):
        T.band(g, sh, zt + 0.12 + k * 0.17, h=0.06, proud=0.045, slot="m_plaster_white", col=(0.93, 0.93, 0.9), walls=(0, 1, 3))
    # the corner balconies on the three upper floors
    for z in floors[1:]:
        _deco_corner(g, x0, y0, -1, z, 1.35, 2.6, 2.4, rng)
        _deco_corner(g, x1, y0, 1, z, 1.35, 2.6, 2.4, rng)
        for (bx, sx) in ((x0 + 1.2, -1), (x1 - 1.2, 1)):
            if rng.random() < 0.5:
                T.chair(g, bx, y0 - 0.7, rng.uniform(0, 360), rng, vg.tint(rng.choice(T.CHAIR), rng, 0.08, 0.02))
            if rng.random() < 0.4:
                g.lathe([(0.12, 0.0), (0.16, 0.3), (0.0, 0.28)], 8, "m_roof_clay_plain", (1, 0.95, 0.9), center=(bx + sx * 0.8, y0 - 1.05, z))
    # the stair tower: a tall glazed strip, the entrance under a flat canopy, a fin over the roof
    st = pt.Shell(-1.9, y0 - 1.3, 1.9, y0, -0.5, zp + 2.6)
    for i, z in enumerate(floors):
        if i:
            win(g, st, 0, 1.9, z - 0.4, 1.3, 2.7, rng, frame_col=GREEN, frame_slot="m_paint", lit_p=0.0, modes=(["none"], [1]), mull=(0.5,), transom=0.33, room_wall=mats.srgb("#D8D0B8"),
                floor_dz=-0.2, room_depth=1.2, lamp="white", sill=None, t=0.04)
    door_in(g, st, 0, 1.9, zf, 1.6, 2.4, rng, mats.srgb("#2F4A3C"), glazed=0.55)
    st.build(g, ("m_plaster_white", (0.98, 0.98, 0.96)), zsplit=floors, uvoff=(rng.uniform(0, 2), 0.0), cell=4.0)
    g.box((-2.6, y0 - 2.1, zf + 2.7), (2.6, y0 - 1.3, zf + 2.86), "m_plaster_white", (0.95, 0.95, 0.93))
    g.box((-0.25, y0 - 1.42, zp), (0.25, y0 - 1.3, zp + 2.5), "m_plaster_white", (0.95, 0.95, 0.93))
    T.flat_roof(g, rng, x0, y0, x1, y1, zt, zp, sedum=False, gravel=0.6, coping=(0.9, 0.9, 0.88), lining=(0.32, 0.3, 0.28))
    for (x, y) in ((-9.0, 2.0), (8.0, 3.5)):
        g.box((x - 0.4, y - 0.4, zt), (x + 0.4, y + 0.4, zt + 1.6), "m_brick_red", (0.7, 0.62, 0.6))
        g.box((x - 0.45, y - 0.45, zt + 1.6), (x + 0.45, y + 0.45, zt + 1.68), "m_plaster_white", (0.9, 0.9, 0.88))
    aerial(g, 3.0, 4.0, zt + 0.05, rng, h=2.4, n=3)
    # a low rendered wall with a gate to the street, a path
    for (a_, b_) in ((-15.4, -2.0), (2.0, 15.4)):
        g.box((a_, -7.45, -0.1), (b_, -7.2, 0.7), "m_plaster_white", (0.9, 0.9, 0.87), bevel=True)
    T.paving(g, rng, -1.6, -7.2, 1.6, y0 - 1.3, "m_paving")
    g.anchor("door", (0.0, y0 - 2.0, zf))
    return {"main": g, "plants": P, "age": 0.5}


def build_estate_1960(seed=1960):
    """3x2 tiles: a council terrace of four in buff brick under a shallow concrete tile roof, big windows, coloured panels
    under the upper ones, canopies over the doors, open-plan front lawns with paths, sheds and fences at the back. 14 people."""
    _plants_on()
    rng = random.Random(seed)
    cols = ("w", "d", "d", "w", "w", "d", "d", "w")
    p = dict(age=0.55, w=21.6, d=7.6, x=0.0, y_front=-3.4, floor=0.2, storeys=2, h_ground=2.55, h_upper=2.45, pitch=17.0, axis="x", roof="slate", roof_tint=(0.62, 0.6, 0.6),
             plot=(24.0, 16.0), party=False, wall="m_brick_buff", wall_tint=(0.95, 0.92, 0.88), plinth=None, ground=cols, upper_cols=("w",) * 8,
             win=dict(kind="fixed", panes=(2, 1), w=1.75, h=1.25, head=None), win_up=dict(w=1.6, h=1.15), sill_h=0.85, door=dict(col="blue", panels=0, fanlight=0.0, hood="flat"),
             trim=mats.srgb("#D8D6CE"), flowerboxes=0.0, side_windows=1, gable_win=False, back=True, verge="plain", verge_oh=0.25, eave_oh=0.35, sag=0.0,
             chimneys=(dict(pos=(-5.4, 1.0), pots=1, w=0.5, d=0.5, rise=0.7), dict(pos=(5.4, 1.0), pots=1, w=0.5, d=0.5, rise=0.7)), garden=dict(kind=None), units=4)
    P = []
    xs = house._cols(21.6, 8)

    def extra(g, rng_, info):
        y0, y1, z1 = info["y0"], info["y1"], info["z1"]
        for i, s in enumerate(xs):
            x = -10.8 + s
            c = vg.tint(rng.choice((mats.srgb("#3E5A7A"), mats.srgb("#A8432E"), mats.srgb("#C99A2E"), mats.srgb("#4E6A4A"), mats.srgb("#D8D0BE"))), rng, 0.05, 0.02)
            with g.paint("panel_a", unit=1 + i // 2, base=c):     # the coloured panel under the upper window: each house its own, per instance
                g.box((x - 0.8, y0 - 0.03, z1 + 0.05), (x + 0.8, y0, z1 + 0.82), "m_paint", c, skip=("y1",))
            if cols[i] == "d":
                g.box((x - 0.45, -7.45, -0.05), (x + 0.45, y0, 0.03), "m_paving", (0.82, 0.82, 0.8), skip=("z0",))
        for k in range(4):
            xc = -8.1 + k * 5.4
            if k:
                g.box((xc - 2.7 - 0.02, y1 + 0.1, 0.0), (xc - 2.7 + 0.02, 7.4, 1.4), "m_timber_bare", (0.7, 0.65, 0.6))
            g.box((xc - 1.0, 5.6, -0.05), (xc + 0.6, 7.3, 2.0), "m_timber", vg.tint((0.8, 0.75, 0.68), rng, 0.08, 0.02))
            g.box((xc - 1.1, 5.5, 2.0), (xc + 0.7, 7.4, 2.06), "m_matte", (0.06, 0.06, 0.06))
            if rng.random() < 0.7:
                washing_line(g, (xc + 1.2, y1 + 0.5, 1.9), (xc + 1.2, 7.2, 1.9), rng, z=1.9)
            T.plant(g, P, "grass_tuft_a", (xc - 1.8, -6.6, 0.0), rng, 0.6)
        g.box((-11.4, 7.35, 0.0), (11.4, 7.42, 1.5), "m_timber_bare", (0.7, 0.66, 0.6))

    p["extra"] = extra
    g, info = house.build_house(seed, era="1965", **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_house_1995(seed=1995):
    """2x2 tiles: a brick detached house of the 1990s with a concrete tile roof, white windows, a porch canopy, an
    attached garage with an up-and-over door, a block-paved drive, an open front lawn, bins and a dish. 4 people."""
    _plants_on()
    rng = random.Random(seed)
    WHITE = (0.86, 0.86, 0.84)
    p = dict(age=0.32, w=8.6, d=7.6, x=-1.9, y_front=-2.8, floor=0.2, storeys=2, h_ground=2.5, h_upper=2.45, pitch=35.0, axis="x", roof="clay", roof_tint=(0.72, 0.6, 0.55),
             hip=(0.0, 0.0), plot=(16.0, 16.0), party=False, wall="m_brick_red", wall_tint=(1.0, 0.9, 0.82), plinth=None, ground=("w", "d", "w"), upper_cols=("w", "w", "w"),
             win=dict(kind="casement", panes=(1, 1), w=1.45, h=1.25, head="arch", brick=mats.srgb("#8A5040")), win_up=dict(w=1.3, h=1.15), sill_h=0.9, win_col=WHITE, trim=WHITE,
             door=dict(col="white", panels=4, fanlight=0.0, hood=None), flowerboxes=0.0, side_windows=1, gable_win=True, back=True, verge="plain", verge_oh=0.25, eave_oh=0.3, sag=0.0,
             chimneys=(dict(pos="left", pots=1, w=0.6, d=0.5, rise=0.7),), garden=dict(kind=None),
             porch=dict(x=0.0, w=1.9, d=0.9, h=2.3))
    if "white" not in mats.DOOR:
        mats.DOOR["white"] = (0.82, 0.82, 0.8)
    P = []

    def extra(g, rng_, info):
        y0, y1 = info["y0"], info["y1"]
        gx0, gx1, gy0, gy1 = 2.4, 5.6, y0 + 0.4, y1 - 0.8
        gsh = pt.Shell(gx0, gy0, gx1, gy1, -0.15, 4.2)
        piece = rf.ridge_piece(gx0, gx1, gy0, gy1, 2.45, 30.0, "y", (0.0, 0.0), oh=0.25, verge=(0.2, 0.0), verge_kind=("barge", None), gutter=True, sag=0.0, seed=rng.randrange(999))
        f = gsh.opening(0, (gx1 - gx0) / 2, 2.4, 0.02, 2.05, reveal=0.12)
        g.push(f)
        g.box((-1.2, 0.06, 0.0), (1.2, 0.1, 2.05), "m_alu", (0.82, 0.82, 0.8), skip=("y1",))
        for k in range(12):
            g.box((-1.2, 0.05, 0.1 + k * 0.165), (1.2, 0.06, 0.12 + k * 0.165), "m_alu", (0.7, 0.7, 0.68))
        g.pop()
        gsh.build(g, ("m_brick_red", (1.0, 0.9, 0.82)), clip=piece.wall_clip(), uvoff=(rng.uniform(0, 2), 0.0))
        rf.build(g, [piece], rf.style("clay", (0.72, 0.6, 0.55)), seed=rng.randrange(999))
        g.box((gx0 - 0.1, -7.45, -0.05), (gx1 + 0.1, gy0, 0.03), "m_paving", (0.88, 0.72, 0.64), skip=("z0",), uvoff=(rng.uniform(0, 2), 0))   # block-paved drive
        g.box((-2.4, -7.45, -0.05), (-1.4, y0, 0.03), "m_paving", (0.85, 0.78, 0.72), skip=("z0",))
        T.wheelie_bin(g, gx1 + 0.55, gy0 + 0.6, 90.0, rng, lid=mats.srgb("#3A4C6A"))
        T.wheelie_bin(g, gx1 + 0.55, gy0 + 1.4, 90.0, rng, lid=mats.srgb("#3C5A3E"))
        dish(g, -6.2, 1.0, 4.8, rng, out=(-1.0, 0.0))
        for (a_, b_) in (((-7.4, y1 + 0.2), (-7.4, 7.4)), ((-7.4, 7.4), (7.4, 7.4)), ((7.4, 7.4), (7.4, y1 - 0.5))):
            a3, b3 = np.array([a_[0], a_[1], 0.0]), np.array([b_[0], b_[1], 0.0])
            g.beam(a3 + Z * 0.9, b3 + Z * 0.9, 0.022, 1.8, "m_timber_bare", vg.tint((0.72, 0.6, 0.5), rng, 0.05, 0.02), up=Z)
        T.table_set(g, -3.5, y1 + 1.5, rng, n=4, r=0.45)
        T.parasol(g, -3.5, y1 + 1.5, 0.0, rng, r=1.2, up=False)
        for k in range(3):
            T.plant(g, P, "grass_tuft_a", (-6.8 + k * 0.6, -3.4, 0.0), rng, 0.7)

    p["extra"] = extra
    g, info = house.build_house(seed, era="1995", **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_flats_1995(seed=1996, half=15.0, n=5, accent=None, roof_rise=2.4):
    """4x2 tiles: a postmodern block of five storeys: brick below, cream render and blue panels above, white windows,
    steel balconies with glass fronts, a glazed stair tower with its own curved cap, a curved metal roof over the whole,
    dishes, a bike shelter and a block-paved forecourt. 40 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    x0, x1, y0, y1 = -half, half, -5.6, 6.4
    zf, h = 0.2, 2.9
    floors = [zf + i * h for i in range(n)]
    zt = zf + n * h
    sh = pt.Shell(x0, y0, x1, y1, -0.5, zt + 0.25)
    LX, LY = x1 - x0, y1 - y0
    WHITE = (0.86, 0.86, 0.84)
    BLUE = accent or mats.srgb("#3F5C80")
    fr = dict(frame_col=WHITE, frame_slot="m_alu", curtains=CURT_95, lit_p=0.18, modes=(["curtains", "blind", "none"], [45, 30, 25]))
    W = lambda wall, s, z, w, hh, **k: win(g, sh, wall, s, z, w, hh, rng, **{**fr, "mull": (0.5,) if w > 1.2 else (), **k})
    bals = [LX * f for f in ((0.1, 0.3, 0.7, 0.9) if half > 13 else (0.17, 0.5, 0.83))]
    bal = []
    for i, z in enumerate(floors):
        for s in bals:
            if i:
                W(0, s - 0.6, z, 0.9, 2.1, sill=None, floor_dz=-0.02)
                W(0, s + 0.75, z + 0.85, 1.3, 1.3)
                bal.append(s)
            else:
                W(0, s, z + 0.85, 1.8, 1.3)
        for s in [LX * f for f in (0.083, 0.217, 0.35, 0.65, 0.783, 0.917)]:
            W(2, s, z + 0.85, 1.4, 1.3)
        for k_ in (1, 3):
            W(k_, LY / 2, z + 0.85, 1.2, 1.3)
    tint = panel_grid(rng)
    fb = floors[min(3, n - 2)]

    def mat(k, s, z):
        if z < fb:
            return ("m_brick_buff" if z > 0.5 else "m_brick_red", (0.98, 0.94, 0.88) if z > 0.5 else (0.6, 0.5, 0.48))
        if (k in (1, 3)) or (k == 0 and LX / 2 - 2.0 < s < LX / 2 + 2.0):
            return ("m_alu", tint(k, int(s / 1.5), int(z / 1.45), BLUE, 0.03))
        return ("m_plaster", tint(k, int(s / 3.0), int(z / 2.9), (0.98, 0.96, 0.9), 0.02))
    sh.build(g, mat, zsplit=[0.5] + floors + [zt], uvoff=(rng.uniform(0, 2), 0.0), cell=3.0)
    T.band(g, sh, fb - 0.05, h=0.12, proud=0.05, slot="m_ashlar_trim", col=(0.9, 0.88, 0.84))
    for i, z in enumerate(floors[1:]):
        for s in bals:
            g.push(sh.frame(0, s, z))
            g.box((-1.5, -1.3, -0.15), (1.5, 0.0, 0.0), "m_zinc", vg.tint(GALV, rng, 0.04, 0.0), skip=("y1",))
            for yy, order in ((-1.27, (0, 1, 2, 3)), (-1.26, (3, 2, 1, 0))):
                g.add([(-1.45, yy, 0.05), (1.45, yy, 0.05), (1.45, yy, 1.05), (-1.45, yy, 1.05)], [order], "glass_window")
            g.box((-1.5, -1.3, 1.05), (1.5, -1.24, 1.09), "m_zinc", GALV)
            for sx in (-1.47, 1.47):
                g.box((sx - 0.025, -1.3, 0.0), (sx + 0.025, -1.25, 1.05), "m_zinc", GALV)
            if rng.random() < 0.5:
                dish(g, rng.choice((-1.1, 1.1)), -0.75, 1.3, rng)
            life = rng.random()
            if life < 0.4:
                table_light(g, 0.2, -0.65, rng, n=2, r=0.28)
            elif life < 0.65:
                T.airer(g, 0.0, -0.65, rng.uniform(-8, 8), rng)
            g.pop()
    # the stair tower in the middle of the front: glazed, with a curved cap
    st = pt.Shell(-1.8, y0 - 1.0, 1.8, y0, -0.5, zt + 1.6)
    for z in floors[1:]:
        win(g, st, 0, 1.8, z - 0.5, 2.6, 2.5, rng, frame_col=WHITE, lit_p=0.0, modes=(["none"], [1]), mull=(0.5,), transom=0.5, room_depth=1.0, lamp="white", sill=None, floor_dz=-0.2)
    door_in(g, st, 0, 1.8, zf, 1.6, 2.3, rng, (0.25, 0.27, 0.3), glazed=0.6, slot="m_alu")
    st.build(g, ("m_brick_buff", (0.98, 0.94, 0.88)), zsplit=floors, uvoff=(rng.uniform(0, 2), 0.0), cell=3.0)
    # the curved metal roof over the whole block, running along x, and the cap over the stair
    nseg, rise = 10, roof_rise
    zc = vg.tint(mats.srgb("#5E7078"), rng, 0.04, 0.0)
    ya, yb = y0 - 0.6, y1 + 0.6
    prof = [(ya + (yb - ya) * i / nseg, zt + 0.25 + rise * math.sin(math.pi * i / nseg)) for i in range(nseg + 1)]
    for (pa, za), (pb, zb) in zip(prof[:-1], prof[1:]):
        g.quad((x0 - 0.45, pa, za), (x1 + 0.45, pa, za), (x1 + 0.45, pb, zb), (x0 - 0.45, pb, zb), "m_zinc", zc)
        g.quad((x0 - 0.45, pb, zb - 0.03), (x1 + 0.45, pb, zb - 0.03), (x1 + 0.45, pa, za - 0.03), (x0 - 0.45, pa, za - 0.03), "nosnow_under", (0.4, 0.4, 0.4))
    for xx in (x0 - 0.45, x1 + 0.45):
        pts = [(xx, p_[0], p_[1]) for p_ in prof] + [(xx, yb, zt + 0.25), (xx, ya, zt + 0.25)]
        if xx < 0:
            g.add(pts, [tuple(reversed(range(len(pts))))], "m_alu", (0.84, 0.84, 0.82))
        else:
            g.add(pts, [tuple(range(len(pts)))], "m_alu", (0.84, 0.84, 0.82))
    for xs_ in np.arange(x0 - 0.3, x1 + 0.31, 0.6):            # standing seams: the roof reads as metal
        for (pa, za), (pb, zb) in zip(prof[:-1], prof[1:]):
            for dx in (-0.012, 0.012):
                g.quad((xs_ + dx, pa, za), (xs_ + dx, pb, zb), (xs_ + dx, pb, zb + 0.035), (xs_ + dx, pa, za + 0.035), "m_zinc", tuple(v * 0.85 for v in zc)) if dx < 0 else \
                    g.quad((xs_ + dx, pb, zb), (xs_ + dx, pa, za), (xs_ + dx, pa, za + 0.035), (xs_ + dx, pb, zb + 0.035), "m_zinc", tuple(v * 0.85 for v in zc))
    g.box((x0, y0, zt), (x1, y1, zt + 0.25), "m_alu", (0.84, 0.84, 0.82), skip=("z0",))
    # the forecourt: block paving, a bike shelter, bins
    g.box((x0, -7.45, -0.05), (x1, y0, 0.03), "m_paving", (0.88, 0.74, 0.66), skip=("z0",), uvoff=(rng.uniform(0, 2), 0))
    bx = half - 6.0
    g.box((bx, -7.3, 2.2), (bx + 5.0, -5.9, 2.26), "glass_window")
    for x in (bx + 0.1, bx + 4.9):
        g.box((x - 0.04, -7.25, 0.0), (x + 0.04, -7.17, 2.2), "m_zinc", GALV)
    for k in range(3):
        T.bike(g, bx + 0.8 + k * 1.5, -6.6, rng.uniform(-3, 3), rng, lean=8.0)
    for k in range(3):
        T.wheelie_bin(g, -half + 1.5 + k * 0.75, -6.9, 180.0, rng)
    g.anchor("door", (0.0, y0 - 1.3, zf))
    return {"main": g, "plants": P, "age": 0.32}


def build_row_2040(seed=2041):
    """3x2 tiles: three townhouses of three storeys, each its own: larch, brick, silvered larch; floor-to-ceiling glass,
    white slab edges, roof terraces with solar panels behind them, front gardens with bikes, a cargo bike and a timber bin
    store, small back gardens. 10 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P = []
    y0, y1 = -4.4, 5.6
    zf, hg, hu = 0.25, 3.2, 3.0
    levels = [(zf, hg, "res"), (zf + hg, hu, "res"), (zf + hg + hu, hu, "res")]
    zt = zf + hg + 2 * hu
    looks = [lambda li, r: ("m_timber_new", vg.tint((1.0, 0.97, 0.93), r, 0.05, 0.02)),
             lambda li, r: ("m_brick_red", vg.tint((0.95, 0.88, 0.84), r, 0.03, 0.01)),
             lambda li, r: ("m_timber_clad", vg.tint((1.0, 0.98, 0.95), r, 0.05, 0.02))]
    for k in range(3):
        xa, xb = -9.0 + k * 6.0, -3.0 + k * 6.0

        def bay(li, i, kind, rng_, k=k):
            if li == 0:
                return "glass" if i == (k % 2) else "timber"
            return "balcony" if (li == 1 and i == 1 - (k % 2)) else ("glass" if rng_.random() < 0.55 else "timber")
        st = dict(bay=bay, timber=looks[k], fins=1 if k != 1 else 0, lit=0.2, balcony_d=0.9, planted=True, plants=0.0, pier=0.3)
        facade(g, P, rng, (xa, y0), (xb, y0), levels, 2, st)
        facade(g, P, rng, (xb, y1), (xa, y1), levels, 2, dict(st, bay=lambda li, i, kind, r: "glass" if r.random() < 0.5 else "timber"))
        if k == 0:
            facade(g, P, rng, (xa, y1), (xa, y0), levels, 3, dict(st, bay=lambda li, i, kind, r: "timber"))
        if k == 2:
            facade(g, P, rng, (xb, y0), (xb, y1), levels, 3, dict(st, bay=lambda li, i, kind, r: "timber"))
        ix0, iy0, ix1, iy1 = T.flat_roof(g, rng, xa, y0, xb, y1, zt, zt + 1.05, sedum=False, gravel=0.3, coping=(0.85, 0.85, 0.83))
        T.deck(g, rng, ix0, iy0, ix1, iy0 + 4.0, zt + 0.04)
        T.solar_rows(g, rng, ix0 + 0.2, ix1 - 0.2, (iy0 + 4.6, iy0 + 6.4), zt + 0.07, gone=0)
        T.planter(g, P, rng, ix0 + 0.05, iy0 + 0.05, ix1 - 0.05, iy0 + 0.45, h=0.45, kind="timber", z=zt + 0.08, plants=("grass_tuft_a",), step=0.8)
        if k == 1:
            T.parasol(g, (ix0 + ix1) / 2, iy0 + 2.2, zt + 0.08, rng, r=1.1)
        table_light(g, (ix0 + ix1) / 2 + 0.6, iy0 + 2.4, rng, n=2, z=zt + 0.08)
        # the front garden: a path, a planter, the bike, a bin store
        T.paving(g, rng, xa + 0.6, -7.45, xa + 1.8, y0, "m_paving", col=(1.02, 1.02, 1.0))
        T.planter(g, P, rng, xa + 2.4, -6.4, xb - 0.4, -5.9, h=0.45, kind="timber" if k != 1 else "steel", plants=("grass_tuft_a",), step=0.6)
        g.box((xb - 1.6, -7.4, -0.02), (xb - 0.3, -6.6, 1.25), "m_timber_clad", (0.95, 0.95, 0.95))
        T.green_top(g, rng, xb - 1.6, -7.4, xb - 0.3, -6.6, 1.25)
        if k != 2:
            T.bike(g, xa + 3.6, -7.0, rng.uniform(-3, 3), rng, lean=-7.0, crate=k == 0)
        if k < 2:
            g.box((xb - 0.05, y1, 0.0), (xb + 0.05, 7.4, 1.6), "m_timber_bare", (0.75, 0.7, 0.65))
    g.box((-9.0, 7.3, 0.0), (9.0, 7.4, 1.6), "m_timber_bare", (0.75, 0.7, 0.65))
    g.anchor("door", (-7.0, -7.0, zf))
    return {"main": g, "plants": P, "age": 0.25}


def build_tower_white(seed=2046):
    """4x4 tiles: the landmark tower by the station, 42 storeys of white concrete and glass: a white frame, glass between,
    three sky gardens (double-height, recessed, planted), a crown of white fins over the plant floors, a tall lobby. 400
    people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P = []
    R = 13.2
    zf, hl, hu, n = 0.15, 6.0, 3.35, 41
    levels = [(zf, hl, "lobby")] + [(zf + hl + i * hu, hu, "sky" if i in (13, 27) else "res") for i in range(n)]
    ztop = zf + hl + n * hu

    def bay(li, i, kind, rng_):
        if kind == "lobby":
            return "lobby"
        if kind == "sky":
            return "balcony"
        return "glass" if rng_.random() < 0.9 else "timber"
    st = dict(bay=bay, timber=lambda li, r: ("m_stone_concrete_white", vg.tint((0.95, 0.95, 0.93), r, 0.02, 0.0)), fins=0, lit=0.2, balcony_d=1.4, planted=True, plants=0.0,
              frame=(0.62, 0.64, 0.66), pier=0.5, white=(0.97, 0.97, 0.95), mull=0, life=False)
    c = [(-R, -R), (R, -R), (R, R), (-R, R)]
    for k in range(4):
        facade(g, P, rng, c[k], c[(k + 1) % 4], levels, 6, st)
    for (x, y) in c:
        g.box((x - 0.45, y - 0.45, -0.3), (x + 0.45, y + 0.45, ztop + 9.0), "m_stone_concrete_white", (0.96, 0.96, 0.94), skip=("z0",))
    T.flat_roof(g, rng, -R, -R, R, R, ztop, ztop + 1.2, sedum=True, gravel=0.6, coping=(0.9, 0.9, 0.88))
    # the crown: white fins rising round the plant
    for k in range(4):
        a, b = np.array(c[k]), np.array(c[(k + 1) % 4])
        for f in np.linspace(0.08, 0.92, 9):
            p = a + (b - a) * f
            hgt = 9.0 * (1.0 - abs(f - 0.5) * 0.9)
            g.box((p[0] - 0.12, p[1] - 0.12, ztop), (p[0] + 0.12, p[1] + 0.12, ztop + hgt), "m_stone_concrete_white", (0.95, 0.95, 0.93), skip=("z0",))
    g.box((-6.0, -6.0, ztop), (6.0, 6.0, ztop + 4.5), "m_stone_concrete_white", (0.9, 0.9, 0.88), skip=("z0",))
    T.green_top(g, rng, -6.0, -6.0, 6.0, 6.0, ztop + 4.5)
    T.paving(g, rng, -15.45, -15.45, 15.45, -R, "m_paving", col=(1.02, 1.02, 1.0))
    for k in range(3):
        table_light(g, -8.0 + k * 2.4, -14.4, rng, n=2)
    for k in range(4):
        T.bike_stand(g, 4.0 + k * 1.6, -14.4, 0.0)
        if k % 2 == 0:
            T.bike(g, 4.0 + k * 1.6, -14.55, rng.uniform(-3, 3), rng, lean=-6.0)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.22}



def build_maison(seed=1965):
    """4x2 tiles: a six-storey maisonette block in precast panels: two-storey flats reached from access decks on every
    second floor, bedrooms over each deck, one lift and stair tower glowing sodium at its landings. 60 people."""
    return build_slab(seed, half=15.35, n=6, towers=(10.2,), deck_every=2)


def build_walkup(seed=1961):
    """3x2 tiles: four-storey walk-up flats on an old plot: buff brick with concrete floor bands, a flat roof, an open
    stairwell in the middle of the front with its concrete flights and railings showing, balconies with coloured infill
    panels, net curtains. 36 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    x0, x1, y0, y1 = -11.2, 11.2, -4.8, 6.0
    zf, hg, hu, n = 0.25, 2.8, 2.75, 3
    floors = [zf] + [zf + hg + i * hu for i in range(n)]
    zt = zf + hg + n * hu
    zp = zt + 0.7
    sh = pt.Shell(x0, y0, x1, y1, -0.5, zp)
    LX, LY = x1 - x0, y1 - y0
    fr = dict(frame_col=mats.srgb("#59605F"), frame_slot="m_alu", curtains=CURT_60, lit_p=0.15, modes=(["curtains", "net", "none", "blind"], [40, 35, 15, 10]))
    W = lambda wall, s, z, w, hh, **k: win(g, sh, wall, s, z, w, hh, rng, **{**fr, "transom": 0.72, "mull": (0.5,) if w > 1.3 else (), **k})
    sh.opening(0, LX / 2, 2.6, -0.2, zt - 0.2 + 0.2, reveal=2.4)        # the open stairwell, full height
    for i, z in enumerate(floors):
        for s in (2.2, 6.6, LX - 6.6, LX - 2.2):
            if i and s in (2.2, LX - 2.2):
                W(0, s - 0.6, z, 0.85, 2.1, sill=None, floor_dz=-0.02, mull=(), transom=None)
                W(0, s + 0.65, z + 0.85, 1.3, 1.25)
            else:
                W(0, s, z + 0.85, 1.9, 1.25)
        for s in (2.0, 5.4, 9.0, LX - 9.0, LX - 5.4, LX - 2.0):
            W(2, s, z + 0.85, 1.6 if s not in (9.0, LX - 9.0) else 0.8, 1.25)
        for k_ in (1, 3):
            W(k_, LY / 2, z + 0.85, 1.4, 1.25)
    tint = panel_grid(rng)
    sh.build(g, lambda k, s, z: ("m_brick_buff", (0.98, 0.95, 0.9)) if z > 0.5 else ("m_brick_red", (0.5, 0.45, 0.46)), zsplit=[0.5] + floors + [zt],
             uvoff=(rng.uniform(0, 2), 0.0), cell=3.6, bevel=False)
    for z in floors[1:] + [zt]:
        T.band(g, sh, z - 0.12, h=0.22, proud=0.04, slot="m_stone_concrete", col=(0.9, 0.9, 0.88))
    # the stairwell: a back wall, flights, landings and railings, a lamp on each landing
    cx = 0.0
    g.add([(cx - 1.3, y0 + 2.4, -0.1), (cx + 1.3, y0 + 2.4, -0.1), (cx + 1.3, y0 + 2.4, zt), (cx - 1.3, y0 + 2.4, zt)], [(0, 1, 2, 3)], "m_stone_concrete", (0.75, 0.75, 0.73))
    for (xa_, side_) in ((cx - 1.3, 1), (cx + 1.3, -1)):
        g.add([(xa_, y0, -0.1), (xa_, y0 + 2.4, -0.1), (xa_, y0 + 2.4, zt), (xa_, y0, zt)], [(0, 1, 2, 3) if side_ > 0 else (3, 2, 1, 0)], "m_brick_buff", (0.85, 0.82, 0.78))
    for i, z in enumerate(floors[1:] + [zt]):
        zl = z - 0.0
        zh = zl - (hu if i else hg) / 2
        g.box((cx - 1.3, y0 + 1.2, zh - 0.15), (cx + 1.3, y0 + 2.4, zh), "m_stone_concrete", (0.85, 0.85, 0.83))
        g.hexa([(cx - 1.3, y0 + 1.2, zh - 0.25), (cx, y0 + 1.2, zh - 0.25), (cx, y0, zl - 0.2), (cx - 1.3, y0, zl - 0.2),
                (cx - 1.3, y0 + 1.2, zh), (cx, y0 + 1.2, zh), (cx, y0, zl), (cx - 1.3, y0, zl)], "m_stone_concrete", (0.82, 0.82, 0.8))
        g.box((cx - 1.3, y0 - 0.2, zl - 0.2), (cx + 1.3, y0 + 0.2, zl), "m_stone_concrete", (0.86, 0.86, 0.84))
        g.box((cx - 1.3, y0 - 0.2, zl + 1.0), (cx + 1.3, y0 - 0.16, zl + 1.04), "m_iron", mats.srgb("#3E5A4A"))
        for k in range(14):
            xx = cx - 1.25 + k * 0.19
            g.box((xx - 0.008, y0 - 0.19, zl), (xx + 0.008, y0 - 0.17, zl + 1.0), "m_iron", mats.srgb("#3E5A4A"))
        if i < 3:
            g.box((cx - 0.15, y0 + 2.2, zl + 2.2), (cx + 0.15, y0 + 2.38, zl + 2.32), "emit_sodium", (1.0, 1.0, 1.0))
    # balconies at the front ends: slab, steel railing with coloured infill panels
    for z in floors[1:]:
        for s in (2.2, LX - 2.2):
            g.push(sh.frame(0, s, z))
            g.box((-1.6, -1.15, -0.18), (1.6, 0.0, 0.0), "m_stone_concrete", (0.88, 0.88, 0.86), skip=("y1",))
            c = vg.tint(rng.choice((mats.srgb("#3E6A8A"), mats.srgb("#C9873A"), mats.srgb("#8A4A3A"), mats.srgb("#D8D0BE"))), rng, 0.05, 0.02)
            g.box((-1.55, -1.13, 0.1), (1.55, -1.1, 0.85), "m_paint", c, skip=("y1",))
            g.box((-1.6, -1.15, 0.95), (1.6, -1.08, 1.0), "m_iron", mats.IRON)
            for xx in (-1.57, 0.0, 1.57):
                g.box((xx - 0.02, -1.15, 0.0), (xx + 0.02, -1.11, 0.95), "m_iron", mats.IRON)
            if rng.random() < 0.6:
                washing_line(g, (-1.45, -0.6, 1.75), (1.45, -0.6, 1.75), rng, z=1.75, sag=0.04)
            g.pop()
    T.flat_roof(g, rng, x0, y0, x1, y1, zt, zp, sedum=False, gravel=0.5, coping=(0.62, 0.62, 0.6))
    aerial(g, -6.0, 2.0, zt + 0.05, rng, h=2.6, n=3)
    aerial(g, 6.5, 3.0, zt + 0.05, rng, h=2.2, n=3)
    T.paving(g, rng, -1.4, -7.45, 1.4, y0, "m_paving", col=(0.82, 0.82, 0.8))
    for k in range(3):
        g.lathe([(0.22, 0.0), (0.25, 0.68), (0.27, 0.7), (0.0, 0.74)], 8, "m_zinc", vg.tint(GALV, rng, 0.1, 0.0), center=(8.5 + k * 0.6, -6.9, 0.0))
    rotary_dryer(g, -8.5, 6.9, rng, r=0.6)
    g.anchor("door", (0.0, y0 - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.55}



def build_flats_2000_row(seed=2000):
    """3x2 tiles: four-storey flats on a terrace plot: brick below, coloured render panels above, a shallow curved metal
    roof, glass-fronted balconies to the street. 30 people."""
    return build_flats_1995(seed, half=11.0, n=4, accent=mats.srgb("#A35A40"), roof_rise=1.4)


def build_flats_2000_infill(seed=2001):
    """2x2 tiles: five-storey infill flats on a single old plot between older buildings: a shop with a fascia and big
    glass on the ground floor, three floors of brick with glass balconies, a rendered top floor set back behind a
    terrace. Blank party walls on both sides. 20 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    x0, x1, y0, y1 = -7.5, 7.5, -5.0, 6.5
    zf, hg, h = 0.15, 3.6, 2.9
    floors = [zf, zf + hg, zf + hg + h, zf + hg + 2 * h]
    zt = zf + hg + 3 * h
    sh = pt.Shell(x0, y0, x1, y1, -0.5, zt + 0.25)
    LX, LY = x1 - x0, y1 - y0
    WHITE = (0.86, 0.86, 0.84)
    fr = dict(frame_col=(0.3, 0.32, 0.34), frame_slot="m_alu", curtains=CURT_95, lit_p=0.2, modes=(["curtains", "blind", "none"], [40, 30, 30]))
    W = lambda wall, s, z, w, hh, **k: win(g, sh, wall, s, z, w, hh, rng, **{**fr, "mull": (0.5,) if w > 1.4 else (), **k})
    W(0, 4.6, zf + 0.15, 7.6, 2.9, mull=(0.33, 0.66), transom=0.8, sill=None, floor_dz=-0.05, lit_p=0.7, furniture=True, modes=(["none"], [1]), room_wall=mats.srgb("#D8D0C0"))
    door_in(g, sh, 0, 10.4, zf, 1.1, 2.4, rng, (0.3, 0.32, 0.34), glazed=0.7, slot="m_alu")
    door_in(g, sh, 0, 12.8, zf, 1.0, 2.3, rng, (0.25, 0.27, 0.3), glazed=0.5, slot="m_alu")
    for z in floors[1:]:
        for s in (3.0, LX - 3.0):
            W(0, s - 0.7, z, 0.9, 2.15, sill=None, floor_dz=-0.02)
            W(0, s + 0.75, z + 0.85, 1.3, 1.3)
        W(0, LX / 2, z + 0.85, 1.6, 1.3)
        for s in (2.5, 6.0, 9.5, 12.5):
            W(2, s, z + 0.85, 1.4, 1.3)
    sh.build(g, lambda k, s, z: ("m_brick_red", (0.95, 0.86, 0.8)) if z > zf + hg - 0.05 else ("m_stone_concrete", (0.75, 0.75, 0.74)),
             walls=(0, 1, 2, 3), zsplit=[zf + hg] + floors + [zt], uvoff=(rng.uniform(0, 2), 0.0), cell=3.0, bevel=False)
    # the shop fascia and sign band
    g.push(sh.frame(0, LX / 2, zf + hg - 0.62))
    g.era = "1995"
    fc = vg.tint(mats.srgb("#2E4A5A"), rng, 0.05, 0.02)
    with g.paint("fascia", base=fc, slots=("m_paint",)):      # the shop's fascia repaints per instance; its name from 2d's 1990s fascias
        g.box((-LX / 2 + 0.2, -0.12, 0.0), (LX / 2 - 0.2, 0.0, 0.6), "m_paint", fc)
    import town_signs
    town_signs.board(g, "signs_1995", "fascia", rng.randrange(1000), 0.0, -0.122, 0.04, 0.52, w=min(0.52 * 8.0, LX - 0.8))
    g.pop()
    T.sign(g, sh, 0, 0.4, zf + hg - 0.4, "m_sign_shop", rng, size=0.5)
    for z in floors[1:]:
        for s in (3.0, LX - 3.0):
            g.push(sh.frame(0, s, z))
            g.box((-1.4, -1.2, -0.15), (1.4, 0.0, 0.0), "m_zinc", vg.tint(GALV, rng, 0.04, 0.0), skip=("y1",))
            for yy, order in ((-1.17, (0, 1, 2, 3)), (-1.16, (3, 2, 1, 0))):
                g.add([(-1.35, yy, 0.05), (1.35, yy, 0.05), (1.35, yy, 1.05), (-1.35, yy, 1.05)], [order], "glass_window")
            g.box((-1.4, -1.2, 1.05), (1.4, -1.14, 1.09), "m_zinc", GALV)
            if rng.random() < 0.5:
                table_light(g, 0.2, -0.6, rng, n=2, r=0.28)
            g.pop()
    T.band(g, sh, zt - 0.02, h=0.27, proud=0.04, slot="m_ashlar_trim", col=(0.9, 0.88, 0.84))
    # the set-back top floor in render behind a terrace
    tsh = pt.Shell(x0 + 0.3, y0 + 2.2, x1 - 0.3, y1 - 0.3, zt + 0.2, zt + 3.2)
    for s in (2.5, 7.2, 11.9):
        win(g, tsh, 0, s, zt + 0.25, 2.2, 2.3, rng, **{**fr, "mull": (0.5,)}, sill=None, floor_dz=-0.02)
    tsh.build(g, ("m_plaster", (0.97, 0.95, 0.9)), walls=(0, 1, 2, 3), uvoff=(rng.uniform(0, 2), 0.0), cell=3.0, bevel=False)
    T.flat_roof(g, rng, x0 + 0.3, y0 + 2.2, x1 - 0.3, y1 - 0.3, zt + 3.2, zt + 3.6, sedum=False, gravel=0.4, coping=(0.75, 0.75, 0.74))
    T.deck(g, rng, x0 + 0.1, y0 + 0.1, x1 - 0.1, y0 + 2.2, zt + 0.22)
    T.rail_run(g, (x0 + 0.1, y0 + 0.08, zt + 0.25), (x1 - 0.1, y0 + 0.08, zt + 0.25), rng)
    T.parasol(g, -3.5, y0 + 1.2, zt + 0.26, rng, r=1.0)
    table_light(g, -3.5, y0 + 1.1, rng, n=3, z=zt + 0.26)
    T.planter(g, P, rng, 2.0, y0 + 0.2, 6.8, y0 + 0.6, h=0.45, kind="steel", z=zt + 0.26, plants=("grass_tuft_a",), step=0.8)
    T.heat_pump(g, 5.5, y1 - 1.0, 180.0, rng, z=zt + 3.25)
    T.paving(g, rng, x0, -7.45, x1, y0, "m_paving", col=(0.9, 0.88, 0.85))
    T.stall_table(g, -3.2, -6.5, 0.0, rng, w=2.2, crates=3)
    T.bike(g, 4.5, -6.8, rng.uniform(-3, 3), rng, lean=-7.0)
    g.anchor("door", (2.9, y0 - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.3}


def _quiet_block(seed, half, n, people_note=None, roof_terrace=True):
    """The 2030s flats on an old plot: a white concrete ground floor, larch above, deep planted balconies, a green roof
    with a solar glass pergola, bikes at the door."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    y0, y1 = -5.2, 6.4
    zf, hg, hu = 0.15, 3.6, 3.05
    levels = [(zf, hg, "shop")] + [(zf + hg + i * hu, hu, "res") for i in range(n - 1)]
    zt = zf + hg + (n - 1) * hu

    def bay_front(li, i, kind, rng_):
        if kind == "shop":
            return "shop" if i != 1 else "glass"
        return "balcony" if (i + li) % 2 == 0 else ("glass" if rng_.random() < 0.5 else "timber")
    nb = int(round(2 * half / 3.8))
    st = dict(bay=bay_front, timber=_timber_mix(2), fins=1, lit=0.22, balcony_d=1.7, planted=True, plants=0.6, pier=0.32)
    stb = dict(st, bay=lambda li, i, kind, r: "glass" if r.random() < 0.5 else "timber", fins=0)
    sts = dict(st, bay=lambda li, i, kind, r: "timber", fins=0)
    facade(g, P, rng, (-half, y0), (half, y0), levels, nb, st)
    facade(g, P, rng, (half, y1), (-half, y1), levels, nb, stb)
    facade(g, P, rng, (-half, y1), (-half, y0), levels, 3, sts)
    facade(g, P, rng, (half, y0), (half, y1), levels, 3, sts)
    ix0, iy0, ix1, iy1 = T.flat_roof(g, rng, -half, y0, half, y1, zt, zt + 1.1, sedum=True, gravel=0.4, coping=(0.85, 0.85, 0.83))
    if roof_terrace:
        T.deck(g, rng, ix0, iy0, ix1, iy0 + 3.4, zt + 0.1)
        table_light(g, -half / 2, iy0 + 1.8, rng, n=4, z=zt + 0.14, r=0.42)
        T.parasol(g, half / 3, iy0 + 1.8, zt + 0.14, rng, r=1.1)
    zc = zt + 2.8
    for x in np.arange(ix0 + 0.2, ix1, 3.6):
        for y in (iy0 + 3.6, iy1 - 0.2):
            g.beam((x, y, zt + 0.1), (x, y, zc), 0.1, 0.1, "m_stone_concrete_white", (0.92, 0.92, 0.9), up=(1, 0, 0))
    nx, ny = int((ix1 - ix0 - 0.2) / 1.72), int((iy1 - iy0 - 3.8) / 1.06)
    for ix in range(nx):
        for iy in range(ny):
            q = np.array([ix0 + 0.2 + ix * 1.72, iy0 + 3.6 + iy * 1.06, zc + 0.05])
            g.quad(q, q + (1.7, 0, 0), q + (1.7, 1.04, 0), q + (0, 1.04, 0), "m_solar", vg.tint((0.95, 0.95, 0.95), rng, 0.04, 0.0), uv=[(0, 0), (1.7, 0), (1.7, 1.04), (0, 1.04)])
    g.quad((ix0 + 0.2, iy1 - 0.2, zc + 0.03), (ix0 + 0.2 + nx * 1.72, iy1 - 0.2, zc + 0.03), (ix0 + 0.2 + nx * 1.72, iy0 + 3.6, zc + 0.03), (ix0 + 0.2, iy0 + 3.6, zc + 0.03), "nosnow_under", (0.35, 0.35, 0.35))
    T.paving(g, rng, -half - 0.4, -7.45, half + 0.4, y0, "m_paving", col=(1.03, 1.03, 1.0))
    for k in range(max(2, int(half / 3))):
        T.bike_stand(g, -half + 1.2 + k * 1.6, -6.9, 0.0)
        if k % 2 == 0:
            T.bike(g, -half + 1.2 + k * 1.6, -7.0, rng.uniform(-3, 3), rng, lean=-6.0, crate=k == 0)
    T.planter(g, P, rng, half - 4.0, -7.2, half - 0.6, -6.7, h=0.5, kind="concrete", plants=("grass_tuft_a", "grass_tuft_b"), step=0.7)
    table_light(g, half - 6.5, -6.5, rng, n=2)
    g.anchor("door", (0.0, y0 - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.22}


def build_flats_2035_infill(seed=2035):
    """2x2 tiles: five-storey timber infill flats on a single old plot. 24 people."""
    return _quiet_block(seed, 7.0, 5, roof_terrace=False)


def build_flats_2035_row(seed=2036):
    """3x2 tiles: five-storey timber flats on a terrace plot, a roof terrace. 36 people."""
    return _quiet_block(seed, 11.0, 5, roof_terrace=True)


def build_tower_2005(seed=2005):
    """3x3 tiles: the 28-storey residential tower of the 2000s, the only high-rise of its era: a grey and white panel
    frame, glass balconies stacked up two faces, a band of terracotta panels, a projecting roof blade over the plant
    floor, a double-height glazed lobby. 220 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    R = 9.9
    zf, hl, hu, n = 0.15, 5.0, 3.0, 27
    levels = [(zf, hl, "lobby")] + [(zf + hl + i * hu, hu, "res") for i in range(n)]
    ztop = zf + hl + n * hu
    TERRA = mats.srgb("#A35A40")

    def bay(li, i, kind, rng_):
        if kind == "lobby":
            return "lobby"
        return "balcony" if i in (1, 3) else ("glass" if rng_.random() < 0.55 else "timber")

    def panel(li, rng_):
        return ("m_alu", vg.tint(TERRA if 0 < li < 4 else mats.srgb("#B9BAB6"), rng_, 0.03, 0.01))
    st = dict(bay=bay, timber=panel, fins=0, lit=0.2, balcony_d=1.2, planted=False, plants=0.0, pier=0.4, white=(0.82, 0.83, 0.84), frame=(0.4, 0.42, 0.44), mull=1)
    stp = dict(st, bay=lambda li, i, kind, r: "lobby" if kind == "lobby" else ("glass" if r.random() < 0.45 else "timber"))
    c = [(-R, -R), (R, -R), (R, R), (-R, R)]
    for k in range(4):
        facade(g, P, rng, c[k], c[(k + 1) % 4], levels, 5, st if k in (0, 3) else stp)
    T.flat_roof(g, rng, -R, -R, R, R, ztop, ztop + 1.0, sedum=False, gravel=0.6, coping=(0.75, 0.76, 0.76))
    plant_room(g, rng, -4.5, -3.0, 4.5, 5.0, ztop, 3.4, roof_edge=(-R, -R, R, R, ztop + 1.0))
    g.box((-R - 0.6, -R - 0.6, ztop + 3.6), (R + 0.6, R + 0.6, ztop + 3.9), "m_alu", (0.78, 0.79, 0.8))         # the roof blade
    for (x, y) in ((-R + 0.4, -R + 0.4), (R - 0.4, -R + 0.4), (-R + 0.4, R - 0.4), (R - 0.4, R - 0.4)):
        g.beam((x, y, ztop + 1.0), (x, y, ztop + 3.6), 0.25, 0.25, "m_alu", (0.7, 0.71, 0.72), up=(1, 0, 0))
    for (x, y) in ((6.0, 6.0), (-6.5, -6.5)):
        g.tube([(x, y, ztop), (x, y, ztop + 6.5)], 0.06, "m_zinc", GALV, segs=6)
        for a_ in (0, 120, 240):
            ca, sa = math.cos(math.radians(a_)), math.sin(math.radians(a_))
            g.box((x + ca * 0.12 - 0.12, y + sa * 0.12 - 0.04, ztop + 5.0), (x + ca * 0.12 + 0.12, y + sa * 0.12 + 0.04, ztop + 6.3), "m_alu", (0.82, 0.82, 0.8))
    T.paving(g, rng, -11.45, -11.45, 11.45, -R, "m_paving", col=(0.9, 0.86, 0.82))
    T.bench(g, -6.0, -11.0, 0.0, rng)
    for k in range(3):
        T.bike_stand(g, 3.0 + k * 1.8, -11.0, 0.0)
    T.bike(g, 3.0, -11.1, rng.uniform(-3, 3), rng, lean=-6.0)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.3}


# ================================================================ The Quiet, second design: sleek and calm (plan, 2026-11-14)
# Fewer, larger elements: a continuous white slab edge at every floor, floor-to-ceiling glass with slim mullions set back
# behind it, deep loggias in a calm rhythm (at the corners of the towers), warm timber soffits, tall larch panels or white
# fins as the verticals, planter edges along every loggia with dense planting, stepped terraces near the top, a crisp
# white crown, a lit glazed ground floor with shops. Anchors shrub_* and tree_* mark where the map plants real shrubs and
# small trees.
LOGGIA_D = 1.8
GLASS_R = 0.32


def _q(g, p0, p1, p2, p3, slot, col, uv=None):
    g.quad(p0, p1, p2, p3, slot, col, uv=uv)


def sleek_face(g, P, A, rng, a, b, levels, st, start=("pier", 0.0), end=("pier", 0.0), face_id="f", li0=0):
    """One face from a to b (outside on the right of a->b). levels [(z, h, kind)] (kind "lobby", "res", "sky").
    st: zones(L) -> [(xa, xb, kind)] with kind "loggia" | "glass" | "panel" | "fin"; colours and options.
    start/end: ("loggia", r) when the corner there is an open corner loggia whose neighbour recess is r; ("pier", w)
    for a white pier of width w; ("none", 0)."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    d = b - a
    L = float(np.linalg.norm(d))
    t = d / L
    n_in = np.array([-t[1], t[0]])
    g.push(vg.frame((a[0], a[1], 0.0), (t[0], t[1], 0.0), (n_in[0], n_in[1], 0.0), (0, 0, 1)))
    sh = st.get("slab", 0.3)
    W = st.get("white", (0.95, 0.95, 0.93))
    SOFF = st.get("soffit", (0.98, 0.9, 0.8))
    zones = st["zones"](L)
    rs = start[1] if start[0] == "loggia" else 0.0
    re_ = end[1] if end[0] == "loggia" else 0.0
    life = st.get("life", 0.35)

    def rec(kind, li_kind):
        if li_kind == "lobby":
            return 0.7
        if li_kind == "sky":
            return 3.2
        return LOGGIA_D if kind == "loggia" else GLASS_R
    for li_, (z, h, lk) in enumerate(levels):
        li = li_ + li0
        zc = z + h - sh                          # the ceiling: underside of the next slab
        # the slab edge band under this level (a level on the ground has none)
        if z > 0.5:
            bs, bc = st.get("band", ("m_stone_concrete_white", W))
            _q(g, (0, -0.02, z - sh), (L, -0.02, z - sh), (L, -0.02, z), (0, -0.02, z), bs, vg.tint(bc, rng, 0.015, 0.0))
        for (xa, xb, kind) in zones:
            r = rec(kind, lk)
            xa_ = max(xa, rs) if xa <= 0.01 else xa
            xb_ = min(xb, L - re_) if xb >= L - 0.01 else xb
            xa_q = rs if (xa <= 0.01 and start[0] == "loggia") else xa       # the corner square at the start belongs to the face before
            # deck (top of the slab) and the warm soffit (underside of the slab above), between the edge and the glass
            if z > 0.5 or lk == "lobby":
                _q(g, (xa_q, 0.0, z + 0.004), (xb, 0.0, z + 0.004), (xb, r, z + 0.004), (xa_q, r, z + 0.004), ("m_timber_clad" if st.get("planters", True) else "m_paving") if r > 1.0 else st.get("band", ("m_stone_concrete_white", W))[0],
                   (0.9, 0.9, 0.9) if r > 1.0 else W)
            _q(g, (xa_q, r, zc), (xb, r, zc), (xb, 0.0, zc), (xa_q, 0.0, zc), st.get("soffit_slot", "m_timber_new"), vg.tint(SOFF, rng, 0.03, 0.01))
            # returns where the recess changes between zones
            for (xe, side) in ((xa, -1), (xb, 1)):
                if (side < 0 and xa <= 0.01) or (side > 0 and xb >= L - 0.01):
                    continue
                if r > GLASS_R + 0.05:
                    p = [(xe, GLASS_R, z), (xe, r, z), (xe, r, zc), (xe, GLASS_R, zc)]
                    g.add(p, [(0, 1, 2, 3) if side > 0 else (3, 2, 1, 0)], "m_stone_concrete_white", W)
            # the glass wall with slim mullions, and the room behind it
            gy = r
            _q(g, (xa_, gy, z), (xb_, gy, z), (xb_, gy, zc), (xa_, gy, zc), "glass_window", (1, 1, 1))
            step = st.get("mull", 1.5) if kind != "fin" else 99.0
            nm = max(1, int(round((xb_ - xa_) / step)))
            for k in range(nm + 1):
                xm = xa_ + (xb_ - xa_) * k / nm
                _q(g, (xm - 0.025, gy - 0.02, z), (xm + 0.025, gy - 0.02, z), (xm + 0.025, gy - 0.02, zc), (xm - 0.025, gy - 0.02, zc), "m_alu", st.get("frame", (0.66, 0.67, 0.68)))
            # rooms: about one per 4.5 m; in a corner loggia only the far part (the neighbour's room fills the corner)
            ra = xa_ + (2.6 if (xa <= 0.01 and start[0] == "loggia") else 0.0)
            rb = xb_
            nr = max(1, int(round((rb - ra) / st.get("room_w", 5.5))))
            for k in range(nr):
                c0, c1 = ra + (rb - ra) * k / nr, ra + (rb - ra) * (k + 1) / nr
                if c1 - c0 < 0.8:
                    continue
                lit = rng.random() < (0.6 if lk == "lobby" else st.get("lit", 0.2))
                g.push(vg.translate((c0 + c1) / 2, 0.0, z))
                T.room_behind(g, c1 - c0 - 0.1, zc - z, rng, gy + 0.02, floor_dz=0.0, lit=lit, depth=2.5 if r > 1 else (5.0 if lk == "lobby" else 3.4),
                              room_w=((c1 - c0) / 2 - 0.05, (c1 - c0) / 2 - 0.05), furniture=lk == "lobby" or (li < st.get("furnish_upto", 8) and rng.random() < 0.6),
                              wall=mats.srgb("#D8C8AE") if lk == "lobby" else None)
                m = rng.random()
                if lk != "lobby" and m < 0.45:          # a curtain or a blind behind the glass
                    cc = np.array(rng.choice(CURT_95)) * rng.uniform(0.7, 0.95)
                    w_ = (c1 - c0) * rng.uniform(0.2, 0.45)
                    x0c = c0 + 0.05 if rng.random() < 0.5 else c1 - 0.05 - w_
                    zt_ = zc - 0.05 if m < 0.3 else zc - 0.05
                    zb_ = z + 0.02 if m < 0.3 else zc - (zc - z) * rng.uniform(0.3, 0.6)
                    g.add([(x0c - (c0 + c1) / 2, gy + 0.1, zb_ - z), (x0c + w_ - (c0 + c1) / 2, gy + 0.1, zb_ - z), (x0c + w_ - (c0 + c1) / 2, gy + 0.1, zt_ - z),
                           (x0c - (c0 + c1) / 2, gy + 0.1, zt_ - z)], [(0, 1, 2, 3)], "nosnow_interior", np.array([cc * 0.8, cc, cc, cc * 0.8]))
                g.pop()
            if lk == "lobby":
                continue
            if kind == "panel":                     # a tall larch panel over the glass, storey after storey; stained or ceramic in colour per instance
                tm = st["timber"](li, rng)
                with g.paint("panel_a", base=st.get("panel_ref", tm[1])):
                    _q(g, (xa, GLASS_R - 0.06, z), (xb, GLASS_R - 0.06, z), (xb, GLASS_R - 0.06, zc), (xa, GLASS_R - 0.06, zc), tm[0], tm[1])
            if r > 1.0:                             # a loggia: planter edge with dense planting, glass balustrade, life
                pz = z
                pc = vg.tint(W, rng, 0.02, 0.0)
                px0 = xa_q if xa <= 0.01 and start[0] == "loggia" else xa
                px1 = xb
                if st.get("planters", True):
                    g.box((px0, 0.02, pz), (px1, 0.6, pz + 0.55), "m_stone_concrete_white", pc, skip=("z0",))
                    T.grid(g, px0 + 0.06, 0.08, px1 - 0.06, 0.54, pz + 0.62, "m_planting", rng, cell=1.3, var=0.25, base=(0.72, 0.75, 0.62), warm=0.4)
                    g.box((px0 + 0.03, 0.04, pz + 0.55), (px1 - 0.03, 0.08, pz + 0.66), "m_planting", (0.62, 0.65, 0.54), skip=("y1", "z0", "z1"))
                else:                                # a plain upstand under the glass balustrade (the 1990s balcony)
                    bs_, bc_ = st.get("band", ("m_stone_concrete_white", W))
                    _q(g, (px0, 0.0, pz), (px1, 0.0, pz), (px1, 0.0, pz + 0.55), (px0, 0.0, pz + 0.55), bs_, bc_)
                _q(g, (px0, 0.6, pz + 0.55), (px1, 0.6, pz + 0.55), (px1, 0.6, pz + 1.1), (px0, 0.6, pz + 1.1), "glass_window", (1, 1, 1))
                _q(g, (px1, 0.61, pz + 0.55), (px0, 0.61, pz + 0.55), (px0, 0.61, pz + 1.1), (px1, 0.61, pz + 1.1), "glass_window", (1, 1, 1))
                if xb >= L - 0.01 and end[0] == "loggia":         # the slim column at the open corner
                    g.tube([(L - 0.35, 0.35, pz + 0.55), (L - 0.35, 0.35, zc)], 0.11, "m_stone_concrete_white", W, segs=8)
                if not st.get("planters", True):
                    pass
                elif lk == "sky":
                    A.append(("tree", g.xf(((px0 + px1) / 2, 1.9, pz + 0.05))))
                elif li % st.get("shrub_every", 2) == 0 and li <= st.get("shrub_upto", 99):
                    A.append(("shrub", g.xf(((px0 + px1) / 2 + rng.uniform(-0.6, 0.6), 0.33, pz + 0.62))))
                if li <= st.get("tufts_upto", 3) and st.get("planters", True):
                    for k in range(2):
                        T.plant(g, P, "grass_tuft_a", (px0 + 0.6 + k * (px1 - px0 - 1.2), 0.33, pz + 0.58), rng, 0.8)
                lv = rng.random()
                cx = (px0 + px1) / 2 + rng.uniform(-0.6, 0.6)
                if lv < life * 0.45:
                    table_light(g, cx, 1.25, rng, n=2, z=pz + 0.01, r=0.3)
                elif lv < life * 0.7:
                    T.parasol(g, cx, 1.2, pz + 0.01, rng, r=0.9, up=True)
                elif lv < life * 0.85:
                    T.airer(g, cx, 1.2, rng.uniform(-8, 8) + 0.0, rng, z=pz + 0.01)
                elif lv < life:
                    c = np.array(rng.choice(T.RUGS))
                    _q(g, (cx - 0.8, 0.8, pz + 0.01), (cx + 0.8, 0.8, pz + 0.01), (cx + 0.8, 1.6, pz + 0.01), (cx - 0.8, 1.6, pz + 0.01), "m_matte", c)
        # the white pier at the start corner
        if start[0] == "pier" and start[1] > 0:
            pw = start[1]
            g.box((-0.02, -0.06, z - (sh if z > 0.5 else 0.0)), (pw, 0.4, zc), "m_stone_concrete_white", vg.tint(W, rng, 0.015, 0.0), skip=("y1", "x0", "z0", "z1"))
    zl = levels[-1][0] + levels[-1][1]
    bs, bc = st.get("band", ("m_stone_concrete_white", W))
    _q(g, (0, -0.02, zl - sh), (L, -0.02, zl - sh), (L, -0.02, zl + 0.15), (0, -0.02, zl + 0.15), bs, vg.tint(bc, rng, 0.015, 0.0))
    # white fins: full-height blades standing proud of the slab edges, each from the foot of its zone to the top
    for (xa, xb, kind) in zones:
        if kind == "fin":
            nf = max(1, int(round((xb - xa) / st.get("fin_step", 1.6))))
            for k in range(nf):
                xf = xa + (xb - xa) * (k + 0.5) / nf
                z0 = levels[1][0] - sh if levels[0][2] == "lobby" else levels[0][0]
                g.box((xf - 0.09, -0.55, z0), (xf + 0.09, GLASS_R, zl), "m_stone_concrete_white", vg.tint(W, rng, 0.015, 0.0), skip=("y1", "z0"))
    g.pop()


def _rect_faces(g, P, A, rng, x0, y0, x1, y1, levels, st, corner="loggia", li0=0):
    """Four sleek faces round a rectangle (counter-clockwise from the street side), corners all loggias or all piers."""
    c = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    for k in range(4):
        if corner == "loggia":
            s_, e_ = ("loggia", LOGGIA_D), ("loggia", LOGGIA_D)
        else:
            s_, e_ = ("pier", 0.6), ("none", 0.0)
        sleek_face(g, P, A, rng, c[k], c[(k + 1) % 4], levels, st, start=s_, end=e_, face_id=str(k), li0=li0)


def _terrace(g, P, A, rng, rects, z, keep_out, W=(0.95, 0.95, 0.93), trees=2, edges=()):
    """The roof of a lower stage seen beside the stage above: a deck, planters along the open edges, tree anchors."""
    for (x0, y0, x1, y1) in rects:
        T.deck(g, rng, x0, y0, x1, y1, z + 0.02, along_x=(x1 - x0) > (y1 - y0))
    for (ax, ay, bx, by) in edges:
        lo, hi = (min(ax, bx), max(ax, bx)), (min(ay, by), max(ay, by))
        if hi[0] - lo[0] > hi[1] - lo[1]:
            yy = ay
            g.box((lo[0], yy - 0.3, z), (hi[0], yy + 0.3, z + 0.65), "m_stone_concrete_white", W, skip=("z0",))
            T.grid(g, lo[0] + 0.06, yy - 0.24, hi[0] - 0.06, yy + 0.24, z + 0.72, "m_planting", rng, cell=0.7, var=0.25, base=(0.72, 0.75, 0.62), warm=0.4)
        else:
            xx = ax
            g.box((xx - 0.3, lo[1], z), (xx + 0.3, hi[1], z + 0.65), "m_stone_concrete_white", W, skip=("z0",))
            T.grid(g, xx - 0.24, lo[1] + 0.06, xx + 0.24, hi[1] - 0.06, z + 0.72, "m_planting", rng, cell=0.7, var=0.25, base=(0.72, 0.75, 0.62), warm=0.4)
    for (x0, y0, x1, y1) in rects[:trees]:
        A.append(("tree", np.array([(x0 + x1) / 2, (y0 + y1) / 2, z + 0.05])))
        T.plant(g, P, "grass_tuft_b", ((x0 + x1) / 2 + 0.6, (y0 + y1) / 2 + 0.4, z + 0.05), rng, 0.7)
    if rects:
        x0, y0, x1, y1 = rects[0]
        table_light(g, x0 + 1.5 if x1 - x0 > 3 else (x0 + x1) / 2, y0 + 1.6 if y1 - y0 > 3 else (y0 + y1) / 2, rng, n=3, z=z + 0.06, r=0.4)


def _crown(g, P, A, rng, x0, y0, x1, y1, z, W=(0.95, 0.95, 0.93), solar=True, h=3.4):
    """The crown: a roof garden under a crisp white frame that continues the slab edges, solar glass over half of it."""
    T.flat_roof(g, rng, x0, y0, x1, y1, z, z + 1.1, sedum=True, gravel=0.5, coping=W)
    zt = z + h
    for (xa, ya) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
        g.box((xa - 0.18 if xa == x0 else xa - 0.36, ya - 0.18 if ya == y0 else ya - 0.36, z + 1.1), (xa + 0.18 if xa == x0 else xa, ya + 0.18 if ya == y0 else ya, zt), "m_stone_concrete_white", W, skip=("z0",))
    for (p, q) in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
        lo = (min(p[0], q[0]), min(p[1], q[1]))
        hi = (max(p[0], q[0]), max(p[1], q[1]))
        g.box((lo[0] - 0.02, lo[1] - 0.02, zt - 0.45), (hi[0] + 0.02 if hi[0] > lo[0] else lo[0] + 0.36, hi[1] + 0.02 if hi[1] > lo[1] else lo[1] + 0.36, zt), "m_stone_concrete_white", W)
    if solar:
        nx, ny = int((x1 - x0 - 0.8) / 1.72), int((y1 - y0) * 0.5 / 1.06)
        for ix in range(nx):
            for iy in range(ny):
                q = np.array([x0 + 0.4 + ix * 1.72, y1 - 0.4 - (iy + 1) * 1.06, zt - 0.3])
                g.quad(q, q + (1.7, 0, 0), q + (1.7, 1.04, 0), q + (0, 1.04, 0), "m_solar", vg.tint((0.95, 0.95, 0.95), rng, 0.04, 0.0), uv=[(0, 0), (1.7, 0), (1.7, 1.04), (0, 1.04)])
        g.quad((x0 + 0.4, y1 - 0.4, zt - 0.32), (x0 + 0.4 + nx * 1.72, y1 - 0.4, zt - 0.32), (x0 + 0.4 + nx * 1.72, y1 - 0.4 - ny * 1.06, zt - 0.32), (x0 + 0.4, y1 - 0.4 - ny * 1.06, zt - 0.32),
               "nosnow_under", (0.4, 0.4, 0.4))
    T.deck(g, rng, x0 + 0.6, y0 + 0.6, (x0 + x1) / 2, (y0 + y1) / 2, z + 0.1)
    table_light(g, x0 + 2.2, y0 + 2.2, rng, n=4, z=z + 0.14, r=0.45)
    T.parasol(g, x0 + 4.6, y0 + 2.0, z + 0.14, rng, r=1.2)
    for (fx, fy) in ((0.75, 0.3), (0.3, 0.75), (0.75, 0.72)):
        A.append(("tree", np.array([x0 + (x1 - x0) * fx, y0 + (y1 - y0) * fy, z + 0.08])))
    T.plant(g, P, "grass_tuft_b", (x0 + (x1 - x0) * 0.6, y0 + (y1 - y0) * 0.35, z + 0.08), rng, 0.8)


def _street_floor(g, P, rng, x0, y0, x1, y1, z_canopy, W=(0.95, 0.95, 0.93), sides=("s", "w"), dp=2.6):
    """In front of the lit ground floor: a deep canopy with a timber soffit on the street sides, tables, bikes, planters."""
    for sd in sides:
        if sd == "s":
            g.box((x0 - 0.3, y0 - dp, z_canopy), (x1 + 0.3, y0, z_canopy + 0.35), "m_stone_concrete_white", W, skip=("z0",))
            _q(g, (x0 - 0.3, y0, z_canopy), (x1 + 0.3, y0, z_canopy), (x1 + 0.3, y0 - dp, z_canopy), (x0 - 0.3, y0 - dp, z_canopy), "m_timber_new", (0.98, 0.9, 0.8))
            # the canopy's edge in the building's accent colour (per instance)
            ac = vg.paint_ref(g.era, "accent") if g.era else (0.6, 0.5, 0.3)
            with g.paint("accent"):
                g.box((x0 - 0.32, y0 - dp - 0.02, z_canopy + 0.04), (x1 + 0.32, y0 - dp, z_canopy + 0.3), "m_alu", ac, skip=("y1", "z0"))

        else:
            g.box((x0 - dp, y0 - 0.3, z_canopy), (x0, y1 + 0.3, z_canopy + 0.35), "m_stone_concrete_white", W, skip=("z0",))
            _q(g, (x0, y0 - 0.3, z_canopy), (x0, y1 + 0.3, z_canopy), (x0 - dp, y1 + 0.3, z_canopy), (x0 - dp, y0 - 0.3, z_canopy), "m_timber_new", (0.98, 0.9, 0.8))


def _anchors(g, A):
    ks = {"shrub": 0, "tree": 0}
    for (kind, p) in A:
        ks[kind] += 1
        g.anchors[f"{kind}_{ks[kind]:02d}"] = [round(float(v), 3) for v in p]


def _zones_tower(n_panels=2, kind="panel", cw=5.2):
    """Corner loggias at both ends, the middle: glass with tall panels (or fins) in a calm rhythm."""
    def z(L):
        mid0, mid1 = cw, L - cw
        out = [(0.0, cw, "loggia")]
        if kind == "fin":
            out.append((mid0, mid1, "fin"))
        else:
            M = mid1 - mid0
            pw = 1.6
            gaps = n_panels + 1
            gw = (M - n_panels * pw) / gaps
            x = mid0
            for k in range(n_panels):
                out.append((x, x + gw, "glass"))
                out.append((x + gw, x + gw + pw, "panel"))
                x += gw + pw
            out.append((x, mid1, "glass"))
        out.append((L - cw, L, "loggia"))
        return out
    return z


def build_tower_timber2(seed=2045):
    """3x3 tiles, 28 storeys, 250 people: the timber-hybrid tower, second design. White slab bands at every floor, corner
    loggias planted along their edges, tall larch panels between floor-to-ceiling glass, two stepped terraces near the
    top on the street and east sides, a white crown frame over a roof garden, a lit double-height ground floor."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P, A = [], []
    R = 10.6
    zf, hl, hu = 0.15, 5.2, 3.15
    st = dict(zones=_zones_tower(2, "panel"), timber=lambda li, r: ("m_timber_new", vg.tint((1.0, 0.95, 0.9) if li > 8 else (0.92, 0.9, 0.88), r, 0.04, 0.02)),
              lit=0.2, life=0.4, shrub_every=3, shrub_upto=12, tufts_upto=2)
    groups = [((-R, -R, R, R), 0, 21), ((-R, -R + 3.6, R - 3.6, R), 21, 25), ((-R, -R + 7.2, R - 7.2, R), 25, 28)]
    zs = lambda i: zf + hl + (i - 1) * hu if i > 0 else zf
    for gi, ((x0, y0, x1, y1), f0, f1) in enumerate(groups):
        levels = [((zs(i)), (hl if i == 0 else hu), "lobby" if i == 0 else "res") for i in range(f0, f1)]
        _rect_faces(g, P, A, rng, x0, y0, x1, y1, levels, st, corner="loggia", li0=f0)
        if gi + 1 < len(groups):
            nx0, ny0, nx1, ny1 = groups[gi + 1][0]
            zt = zs(f1)
            _terrace(g, P, A, rng, [(nx1, y0 + 0.4, x1 - 0.4, y1 - 0.4), (x0 + 0.4, y0 + 0.4, nx1, ny0)], zt, None,
                     edges=((x1 - 0.5, y0 + 0.4, x1 - 0.5, y1 - 0.4), (x0 + 0.4, y0 + 0.5, x1 - 0.4, y0 + 0.5)))
    x0, y0, x1, y1 = groups[-1][0]
    _crown(g, P, A, rng, x0, y0, x1, y1, zs(28))
    _street_floor(g, P, rng, -R + 0.3, -R, R - 0.3, R, zf + hl - 0.3, dp=0.8)
    T.paving(g, rng, -11.45, -11.45, 11.45, -R, "m_paving", z=0.015, col=(1.03, 1.03, 1.0))
    T.paving(g, rng, -11.45, -R, -R, 11.45, "m_paving", z=0.015, col=(1.03, 1.03, 1.0))
    for k in range(3):
        table_light(g, -6.0 + k * 2.3, -10.5, rng, n=2, r=0.32)
    for k in range(3):
        T.bike_stand(g, 3.0 + k * 2.0, -10.9, 0.0)
    for k in range(2):
        T.bike(g, 3.0 + k * 2.0, -10.85, rng.uniform(-3, 3), rng, lean=-6.0)
    _anchors(g, A)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.3}


def build_tower_white2(seed=2046):
    """4x4 tiles, 42 storeys, 400 people: the landmark by the station, second design. White slab bands and white fins,
    corner loggias, two double-height sky gardens with trees, a setback top with a terrace, a white crown frame."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P, A = [], []
    R = 14.4
    zf, hl, hu = 0.15, 6.0, 3.35
    st = dict(zones=_zones_tower(kind="fin", cw=6.4), fin_step=2.0, lit=0.18, life=0.2, shrub_every=4, shrub_upto=10, tufts_upto=1, white=(0.97, 0.97, 0.95))
    sky = (14, 28)
    zs = lambda i: zf + hl + (i - 1) * hu if i > 0 else zf
    levels = []
    for i in range(0, 37):
        if i in sky:
            levels.append((zs(i), hu * 2 if False else hu, "sky"))
        else:
            levels.append((zs(i), hl if i == 0 else hu, "lobby" if i == 0 else "res"))
    _rect_faces(g, P, A, rng, -R, -R, R, R, levels, st, corner="loggia")
    top = [(zs(i), hu, "res") for i in range(37, 42)]
    _rect_faces(g, P, A, rng, -R, -R + 4.0, R - 4.0, R, top, st, corner="loggia", li0=37)
    _terrace(g, P, A, rng, [(R - 4.0, -R + 0.4, R - 0.4, R - 0.4), (-R + 0.4, -R + 0.4, R - 4.0, -R + 4.0)], zs(37), None,
             edges=((R - 0.5, -R + 0.4, R - 0.5, R - 0.4), (-R + 0.4, -R + 0.5, R - 0.4, -R + 0.5)))
    _crown(g, P, A, rng, -R, -R + 4.0, R - 4.0, R, zs(42), h=4.5)
    _street_floor(g, P, rng, -R + 0.3, -R, R - 0.3, R, zf + hl - 0.3, dp=1.0)
    T.paving(g, rng, -15.45, -15.45, 15.45, -R, "m_paving", z=0.015, col=(1.03, 1.03, 1.0))
    for k in range(3):
        table_light(g, -8.0 + k * 2.4, -14.6, rng, n=2)
    for k in range(3):
        T.bike_stand(g, 4.0 + k * 2.0, -14.8, 0.0)
    T.bike(g, 4.0, -14.75, rng.uniform(-3, 3), rng, lean=-6.0)
    _anchors(g, A)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.22}



def build_court2(seed=2040):
    """6x6 tiles: the courtyard block of The Quiet. Four wings round a garden: five storeys to the south so the sun gets
    in, six east and west, seven to the north; white concrete frames, larch panels and fins, deep planted balconies to
    the court and the south; workshops and a cafe behind big glass on the street, a gate through each long wing; green
    roofs with solar glass pergolas, a roof terrace and a rooftop greenhouse; in the court paths, raised beds, a timber
    play frame, benches and bikes, and four spots for real trees (anchors tree_a..d). 300 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P = []
    E, I = 22.5, 11.0
    zf, hg, hu = 0.15, 3.8, 3.05
    lv = lambda nf, ground="res": [(zf, hg, ground)] + [(zf + hg + i * hu, hu, "res") for i in range(nf - 1)]
    top = lambda nf: zf + hg + (nf - 1) * hu
    NS, NW, NN = 5, 6, 7

    def bay_out(li, i, kind, rng_):
        if kind == "shop":
            return "shop"
        return "glass" if rng_.random() < 0.45 else "timber"

    def bay_court(li, i, kind, rng_):
        if li == 0:
            return "glass" if rng_.random() < 0.6 else "timber"
        return "balcony" if (i + li) % 2 == 0 else ("glass" if rng_.random() < 0.5 else "timber")

    def bay_south(li, i, kind, rng_):
        if kind == "shop":
            return "shop"
        return "balcony" if (li > 0 and i % 3 == 1) else ("glass" if rng_.random() < 0.55 else "timber")
    def zones_pattern(pat, margin=0.6):
        def z(L):
            out, x = [(0.0, margin, "glass")], margin
            unit = sum(w for (w, k) in pat)
            n = max(1, int((L - 2 * margin) / unit))
            sc = (L - 2 * margin) / (n * unit)
            for _ in range(n):
                for (w, k) in pat:
                    out.append((x, x + w * sc, k))
                    x += w * sc
            out[-1] = (out[-1][0], L - margin, out[-1][2])
            out.append((L - margin, L, "glass"))
            return out
        return z
    tm = lambda li, r: ("m_timber_new", vg.tint((1.0, 0.95, 0.9) if li > 1 else (0.92, 0.9, 0.88), r, 0.04, 0.02))
    S_out = dict(zones=zones_pattern([(1.6, "panel"), (3.2, "glass"), (3.2, "loggia")]), timber=tm, lit=0.22, life=0.3, shrub_every=2, shrub_upto=4, tufts_upto=-1)
    O_out = dict(zones=zones_pattern([(1.6, "panel"), (4.0, "glass")]), timber=tm, lit=0.22, life=0.3)
    C_in = dict(zones=zones_pattern([(3.6, "loggia"), (1.6, "panel"), (2.4, "glass")]), timber=tm, lit=0.25, life=0.45, shrub_every=3, shrub_upto=6, tufts_upto=-1)
    A = []
    lvs = lambda nf, ground="res": [(zf, hg, "lobby" if ground == "shop" else "res")] + [(zf + hg + i * hu, hu, "res") for i in range(nf - 1)]
    F = lambda a, b, levels, st_, li0=0: sleek_face(g, P, A, rng, a, b, levels, st_, start=("none", 0.0), end=("none", 0.0), li0=li0)
    # the south wing: shops on the street, a gate in the middle
    F((-E, -E), (-2.4, -E), lvs(NS, "shop"), S_out)
    F((2.4, -E), (E, -E), lvs(NS, "shop"), S_out)
    F((E, -E), (E, -I), lvs(NS), O_out)
    F((-E, -I), (-E, -E), lvs(NS), O_out)
    F((I, -I), (2.4, -I), lvs(NS), C_in)
    F((-2.4, -I), (-I, -I), lvs(NS), C_in)
    F((-2.4, -E), (2.4, -E), lvs(NS)[1:], S_out, 1)
    F((2.4, -I), (-2.4, -I), lvs(NS)[1:], C_in, 1)
    T.room(g, -2.4, -E, 2.4, -I, zf - 0.05, zf + hg - 0.32, wall=(0.6, 0.58, 0.54), ceil=(0.62, 0.5, 0.38), floor=("m_paving", (0.85, 0.85, 0.83)), walls=("x0", "x1"))
    # east and west wings
    F((E, -I), (E, I), lvs(NW), O_out)
    F((I, I), (I, -I), lvs(NW), C_in)
    F((-E, I), (-E, -I), lvs(NW, "shop"), O_out)
    F((-I, -I), (-I, I), lvs(NW), C_in)
    F((I, -I), (E, -I), [lvs(NW)[-1]], O_out, NW - 1)
    F((-E, -I), (-I, -I), [lvs(NW)[-1]], O_out, NW - 1)
    # the north wing, a gate through it too
    F((E, E), (2.4, E), lvs(NN), O_out)
    F((-2.4, E), (-E, E), lvs(NN), O_out)
    F((2.4, E), (-2.4, E), lvs(NN)[1:], O_out, 1)
    F((-E, E), (-E, I), lvs(NN), O_out)
    F((E, I), (E, E), lvs(NN), O_out)
    F((-I, I), (-2.4, I), lvs(NN), C_in)
    F((2.4, I), (I, I), lvs(NN), C_in)
    F((-2.4, I), (2.4, I), lvs(NN)[1:], C_in, 1)
    T.room(g, -2.4, I, 2.4, E, zf - 0.05, zf + hg - 0.32, wall=(0.6, 0.58, 0.54), ceil=(0.62, 0.5, 0.38), floor=("m_paving", (0.85, 0.85, 0.83)), walls=("x0", "x1"))
    F((-E, I), (-I, I), [lvs(NN)[-1]], O_out, NN - 1)
    F((I, I), (E, I), [lvs(NN)[-1]], O_out, NN - 1)
    # white piers at every corner, outer and inner, full height of the higher wing there
    for (cx, cy, nf) in ((-E, -E, NS), (E, -E, NS), (E, E, NN), (-E, E, NN), (-I, -I, NW), (I, -I, NW), (I, I, NN), (-I, I, NN),
                         (E, -I, NW), (-E, -I, NW), (E, I, NN), (-E, I, NN)):
        ztop = zf + hg + (nf - 1) * hu + 0.15
        g.box((cx - 0.38, cy - 0.38, -0.1), (cx + 0.38, cy + 0.38, ztop), "m_stone_concrete_white", (0.95, 0.95, 0.93), skip=("z0",))
    for (gx, gy) in ((-2.4, -E), (2.4, -E), (-2.4, -I), (2.4, -I), (-2.4, E), (2.4, E), (-2.4, I), (2.4, I)):
        g.box((gx - 0.3, gy - 0.3, -0.1), (gx + 0.3, gy + 0.3, zf + hg), "m_stone_concrete_white", (0.95, 0.95, 0.93), skip=("z0",))
    # ---- the roofs
    zs, zw, zn = top(NS), top(NW), top(NN)
    T.flat_roof(g, rng, -E, -E, E, -I, zs, zs + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    T.flat_roof(g, rng, -E, -I, -I, I, zw, zw + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    T.flat_roof(g, rng, I, -I, E, I, zw, zw + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    T.flat_roof(g, rng, -E, I, E, E, zn, zn + 1.1, sedum=True, gravel=0.5, coping=(0.85, 0.85, 0.83))
    # the south roof is the terrace everyone uses: deck, planters, tables, a parasol, washing
    T.deck(g, rng, -12.0, -21.5, 12.0, -16.0, zs + 0.1)
    for k in range(4):
        table_light(g, -9.0 + k * 5.5, -18.5, rng, n=3, z=zs + 0.14, r=0.4)
    T.parasol(g, -3.5, -18.5, zs + 0.14, rng, r=1.3)
    T.parasol(g, 7.5, -18.5, zs + 0.14, rng, r=1.3)
    T.planter(g, P, rng, -12.0, -15.9, 12.0, -15.4, h=0.55, kind="timber", z=zs + 0.14, plants=("grass_tuft_a",), step=1.6, scale=0.9)
    airer_spots = ((14.0, -19.0), (-15.5, -18.0))
    for (x, y) in airer_spots:
        T.airer(g, x, y, rng.uniform(-10, 10), rng, z=zs + 0.08)
    # solar glass pergolas on the north and east roofs, a greenhouse on the west roof
    for (x0_, y0_, x1_, y1_, z_) in ((-20.0, 13.0, 20.0, 20.5, zn), (13.0, -9.0, 20.5, 9.0, zw)):
        for x in np.arange(x0_, x1_ + 0.01, 4.0):
            for y in (y0_, y1_):
                g.beam((x, y, z_ + 0.1), (x, y, z_ + 2.7), 0.1, 0.1, "m_zinc", GALV, up=(1, 0, 0))
        nx, ny = int((x1_ - x0_) / 1.72), int((y1_ - y0_) / 1.06)
        for ix in range(nx):
            for iy in range(ny):
                if rng.random() < 0.04:
                    continue
                q = np.array([x0_ + ix * 1.72, y0_ + iy * 1.06, z_ + 2.75])
                g.quad(q, q + (1.7, 0, 0), q + (1.7, 1.04, 0), q + (0, 1.04, 0), "m_solar", vg.tint((0.95, 0.95, 0.95), rng, 0.04, 0.0), uv=[(0, 0), (1.7, 0), (1.7, 1.04), (0, 1.04)])
        g.quad((x0_, y1_, z_ + 2.73), (x1_, y1_, z_ + 2.73), (x1_, y0_, z_ + 2.73), (x0_, y0_, z_ + 2.73), "nosnow_under", (0.35, 0.35, 0.35))
    gx0, gx1, gy0, gy1 = -20.5, -13.5, -6.0, 2.0
    g.box((gx0, gy0, zw + 0.1), (gx1, gy1, zw + 0.5), "m_stone_concrete_white", (0.9, 0.9, 0.88), skip=("z0",))
    for (p, q, r_, s_) in (((gx0, gy0), (gx1, gy0), (gx1, gy1), (gx0, gy1)),):
        pass
    for yy, order in ((gy0, (0, 1, 2, 3)), (gy1, (1, 0, 3, 2))):
        g.add([(gx0, yy, zw + 0.5), (gx1, yy, zw + 0.5), (gx1, yy, zw + 2.6), (gx0, yy, zw + 2.6)], [order], "glass_window")
    for xx, order in ((gx0, (1, 0, 3, 2)), (gx1, (0, 1, 2, 3))):
        g.add([(xx, gy0, zw + 0.5), (xx, gy1, zw + 0.5), (xx, gy1, zw + 2.6), (xx, gy0, zw + 2.6)], [order], "glass_window")
    for yy in (gy0, gy1):
        g.add([(gx0, yy, zw + 2.6), (gx1, yy, zw + 2.6), (gx1, (gy0 + gy1) / 2, zw + 3.6), (gx0, (gy0 + gy1) / 2, zw + 3.6)], [(0, 1, 2, 3) if yy == gy0 else (1, 0, 3, 2)], "glass_window")
    for x in np.arange(gx0, gx1 + 0.01, 1.0):
        g.beam((x, gy0, zw + 0.5), (x, gy0, zw + 2.6), 0.04, 0.04, "m_alu", (0.85, 0.85, 0.83), up=(1, 0, 0))
        g.beam((x, gy0, zw + 2.6), (x, (gy0 + gy1) / 2, zw + 3.6), 0.04, 0.04, "m_alu", (0.85, 0.85, 0.83), up=Z)
    for k in range(3):
        g.box((gx0 + 0.5 + k * 2.2, gy0 + 1.0, zw + 0.5), (gx0 + 2.2 + k * 2.2, gy1 - 1.0, zw + 1.2), "m_timber_new", (0.9, 0.88, 0.84))
        g.quad((gx0 + 0.55 + k * 2.2, gy0 + 1.05, zw + 1.21), (gx0 + 2.15 + k * 2.2, gy0 + 1.05, zw + 1.21), (gx0 + 2.15 + k * 2.2, gy1 - 1.05, zw + 1.21), (gx0 + 0.55 + k * 2.2, gy1 - 1.05, zw + 1.21), "m_sedum", (0.8, 1.0, 0.75))
    # ---- the court
    T.paving(g, rng, -I, -I, I, -7.5, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    T.paving(g, rng, -1.2, -7.5, 1.2, I, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    T.paving(g, rng, -I, 7.5, I, I, "m_paving", z=0.015, col=(0.92, 0.92, 0.9))
    for (x0_, y0_, x1_, y1_) in ((-9.5, -5.5, -3.0, -3.5), (3.0, 2.5, 9.5, 4.5), (-9.5, 2.5, -4.5, 4.5)):
        T.planter(g, P, rng, x0_, y0_, x1_, y1_, h=0.45, kind="timber", plants=("grass_tuft_b", "grass_tuft_a", "grass_tuft_a"), step=1.6, scale=0.8)
    # the play frame: posts, a platform, a slide
    px, py = 5.5, -3.5
    for (dx, dy) in ((-1.0, -0.8), (1.0, -0.8), (-1.0, 0.8), (1.0, 0.8)):
        g.beam((px + dx, py + dy, 0.0), (px + dx, py + dy, 2.4), 0.12, 0.12, "m_timber_new", (0.9, 0.88, 0.84), up=(1, 0, 0))
    g.box((px - 1.05, py - 0.85, 1.2), (px + 1.05, py + 0.85, 1.28), "m_timber_new", (0.9, 0.88, 0.84))
    g.add([(px + 1.05, py - 0.35, 1.25), (px + 1.05, py + 0.35, 1.25), (px + 3.2, py + 0.35, 0.15), (px + 3.2, py - 0.35, 0.15)], [(0, 1, 2, 3), (3, 2, 1, 0)][:1], "m_alu", (0.75, 0.76, 0.75))
    g.add([(px + 1.05, py - 0.35, 1.245), (px + 3.2, py - 0.35, 0.145), (px + 3.2, py + 0.35, 0.145), (px + 1.05, py + 0.35, 1.245)], [(0, 1, 2, 3)], "nosnow_under", (0.5, 0.5, 0.5))
    g.box((px - 1.6, py - 1.4, -0.05), (px + 3.6, py + 1.4, 0.03), "m_paving_gravel", (0.85, 0.82, 0.76), skip=("z0",))
    for (x, y, r) in ((-8.5, -1.0, 0.0), (8.5, 6.0, 180.0)):
        T.bench(g, x, y, r, rng)
    for k in range(5):
        T.bike_stand(g, -9.5 + k * 0.85, 9.6, 90.0)
        if k % 2 == 0:
            T.bike(g, -9.35 + k * 0.85, 9.6, 90.0 + rng.uniform(-5, 5), rng, lean=6.0 * rng.choice((-1, 1)), crate=rng.random() < 0.3)
    for (x, y) in ((-6.0, 0.5), (6.5, 0.5), (-6.0, -8.8), (7.0, 8.8)):
        A.append(("tree", np.array([x, y, 0.0])))
    # ---- the street: the cafe's tables, bikes, a bench
    T.paving(g, rng, -23.45, -23.45, 23.45, -E, "m_paving", z=0.015, col=(0.9, 0.9, 0.88))
    for k in range(3):            # the cafe's tables, in the court by the gate
        table_light(g, -6.5 + k * 2.2, -9.0, rng, n=2, r=0.32)
    for k in range(2):
        T.bike(g, 9.0 + k * 1.8, -22.95, rng.uniform(-3, 3), rng, lean=-7.0)
    _anchors(g, A)
    g.anchor("door", (0.0, -E - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.3}


# ================================================================ the second batch: 1925 council pair, 1975 semi, 2005 townhouses, 1995 glass tower, 2035 mid-rise
def _front_garden(g, P, rng, segs, ys, path_xs, hedge=True, wall=True, lawn=None, roses=0, yf=-4.0):
    """A front garden across the plot: a dwarf wall and/or clipped privet along the street line (segments segs), paths to
    the doors, a lawn, a few standard roses."""
    for (x0, x1) in segs:
        if wall:
            g.box((x0, -7.42, -0.1), (x1, -7.22, 0.45), "m_brick_red", (0.95, 0.9, 0.86), bevel=True)
            g.box((x0 - 0.02, -7.44, 0.45), (x1 + 0.02, -7.2, 0.52), "m_brick_red", (0.8, 0.72, 0.7), bevel=True)
        if hedge:
            privet(g, rng, x0 + 0.05, -7.2 if wall else -7.4, x1 - 0.05, -6.6 if wall else -6.8, 1.2)
    for ui, xd in enumerate(path_xs):
        g.box((xd - 0.55, -7.4, -0.05), (xd + 0.55, yf, 0.03), "m_paving", (0.8, 0.78, 0.75), skip=("z0",), uvoff=(rng.uniform(0, 2), 0))
        # a painted timber gate with a sunray top (the 1930s suburban gate), each house's its own colour, and a bed of flowers by the path
        gc = vg.tint(mats.srgb("#3E6A48"), rng, 0.05, 0.01)
        with g.paint("garage", unit=1 + ui % 7, base=gc, slots=("m_paint",)):
            g.push(vg.translate(xd, -7.3, 0.0) @ vg.rot_z(rng.uniform(-14, 8)))
            for sx in (-0.48, 0.42):
                g.box((sx, -0.025, 0.0), (sx + 0.06, 0.025, 0.95), "m_paint", gc)
            g.box((-0.48, -0.025, 0.12), (0.48, 0.025, 0.2), "m_paint", gc)
            g.box((-0.48, -0.025, 0.55), (0.48, 0.025, 0.62), "m_paint", gc)
            for k in range(7):
                a_ = math.radians(15 + 150 * k / 6)
                g.beam((0.0, 0.0, 0.2), (0.44 * math.cos(a_), 0.0, 0.2 + 0.72 * math.sin(a_)), 0.035, 0.02, "m_paint", gc, up=(0, 1, 0))
            g.pop()
        if rng.random() < 0.8:
            T.plant(g, P, rng.choice(("flowers_patch_a", "flowers_patch_b")), (xd + rng.choice((-1.0, 1.0)), -6.3, 0.0), rng, 0.6)
    for (x0, x1, y0, y1) in (lawn or ()):
        T.grid(g, x0, y0, x1, y1, 0.03, "m_lawn", rng, cell=1.0, var=0.08, base=(0.95, 0.97, 0.9))
    for k in range(roses):
        x = path_xs[k % len(path_xs)] + rng.choice((-0.75, 0.75))
        y = -6.0 + (k // len(path_xs)) * 0.7
        g.beam((x, y, 0.0), (x, y, 0.95), 0.02, 0.02, "m_timber", (0.5, 0.45, 0.4))
        rose_head(g, rng, x, y, 1.0)


def build_council_1925(seed=1925):
    """2x2 tiles: a garden-suburb cottage pair of the 1920s: red brick under a steep, deep clay roof that sweeps low, hipped
    at the ends, two gabled dormers, small-paned casements, tall chimneys, a shared porch hood, privet and a gate to each
    house, lawns, a vegetable plot and a shed behind. 8 people."""
    _plants_on()
    rng = random.Random(seed)
    yf = -3.6
    p = dict(age=0.4, w=13.0, d=7.4, x=0.0, y_front=yf, floor=0.25, storeys=1, h_ground=2.7, knee=1.0, pitch=52.0, axis="x", hip=(0.7, 0.7), roof="clay",
             roof_style=dict(tint_exact=(0.98, 0.72, 0.6)), plot=(16.0, 16.0), party=False, wall="m_brick_red", wall_tint=(1.0, 0.92, 0.86), plinth=None,
             ground=("w", "w", "d", "d", "w", "w"), upper_cols=(), win=dict(kind="casement", panes=(2, 3), w=1.25, h=1.25, head="arch", brick=mats.srgb("#8A4A36")),
             sill_h=0.85, door=dict(col="green", panels=2, fanlight=0.0, hood="flat"), trim=mats.WHITE, flowerboxes=0.0, side_windows=1, gable_win=False, back=True,
             dormers=(dict(s=3.0, w=1.9, h=1.2, hip=0.0), dict(s=10.0, w=1.9, h=1.2, hip=0.0)), eave_oh=0.45, sag=0.02, garden=dict(kind=None),
             chimneys=(dict(pos="center", pots=4, w=1.1, d=0.6, rise=1.6),))
    P = []

    def extra(g, rng_, info):
        y1 = info["y1"]
        _front_garden(g, P, rng, ((-7.4, -1.6), (-0.6, 0.6), (1.6, 7.4)), None, (-1.1, 1.1), lawn=((-6.8, -1.8, -6.4, yf - 0.4), (1.8, 6.8, -6.4, yf - 0.4)), roses=4, yf=yf)
        for sgn in (-1, 1):
            # behind: a vegetable plot in rows, a shed, a line of washing
            x0, x1 = sorted((sgn * 1.0, sgn * 6.6))
            g.box((x0, y1 + 1.2, -0.05), (x1, 5.6, 0.04), "m_matte", T.EARTH, skip=("z0",))
            for k in range(5):
                xx = x0 + 0.5 + k * (x1 - x0 - 1.0) / 4
                for j in range(3):
                    if (k + j) % 3 == 0:
                        T.plant(g, P, "grass_tuft_a", (xx, y1 + 1.4 + j * 0.9, 0.04), rng, 0.45)
            g.box((sgn * 6.4 - 0.9, 6.0, -0.05), (sgn * 6.4 + 0.9, 7.3, 2.0), "m_timber", vg.tint((0.8, 0.75, 0.68), rng, 0.08, 0.02))
            g.box((sgn * 6.4 - 1.0, 5.9, 2.0), (sgn * 6.4 + 1.0, 7.4, 2.06), "m_matte", (0.06, 0.06, 0.06))
            washing_line(g, (sgn * 0.6, y1 + 0.6, 1.9), (sgn * 0.6, 5.8, 1.9), rng, z=1.9)
        g.box((-0.02, y1, 0.0), (0.02, 7.4, 1.4), "m_timber_bare", (0.7, 0.65, 0.6))
        g.box((-7.4, 7.35, 0.0), (7.4, 7.42, 1.4), "m_timber_bare", (0.7, 0.66, 0.6))

    p["extra"] = extra
    g, info = house.build_house(seed, era="1930", **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_semi_1975(seed=1975):
    """2x2 tiles: a 1970s private semi pair: a shallow concrete-tile roof, buff brick below and dark-stained boards above,
    wide picture windows, a flat-roofed garage at each end with an up-and-over door, an open-plan front lawn with no wall,
    a concrete drive, a carriage lamp by each door. 7 people."""
    _plants_on()
    rng = random.Random(seed)
    yf = -3.4
    BOARD = ("m_timber", (0.55, 0.45, 0.38))
    p = dict(age=0.45, w=10.0, d=7.6, x=0.0, y_front=yf, floor=0.15, storeys=2, h_ground=2.45, h_upper=2.4, pitch=22.0, axis="x", roof="clay",
             roof_style=dict(tint_exact=(0.62, 0.5, 0.46)), plot=(16.0, 16.0), party=False, wall="m_brick_buff", wall_tint=(0.98, 0.9, 0.78), upper=BOARD, plinth=None,
             ground=("w", "d", "d", "w"), upper_cols=("w", "w", "w", "w"), win=dict(kind="fixed", panes=(3, 1), w=2.3, h=1.35, head=None), win_up=dict(w=1.6, h=1.1),
             sill_h=0.75, door=dict(col="brown", panels=0, fanlight=0.0, hood="flat"), trim=mats.srgb("#D8D6CE"), win_col=mats.srgb("#D8D6CE"), flowerboxes=0.0,
             side_windows=0, gable_win=True, back=True, verge="plain", verge_oh=0.3, eave_oh=0.4, sag=0.0, garden=dict(kind=None),
             chimneys=(dict(pos="center", pots=2, w=0.7, d=0.5, rise=0.6),))
    P = []

    def extra(g, rng_, info):
        y0, y1 = info["y0"], info["y1"]
        for sgn in (-1, 1):
            gx0, gx1 = sorted((sgn * 5.0, sgn * 7.3))
            sh = pt.Shell(gx0, y0 + 0.2, gx1, y0 + 5.8, -0.1, 2.5)
            f = sh.opening(0, (gx1 - gx0) / 2, 2.1, 0.02, 2.0, reveal=0.1)
            g.push(f)
            g.box((-1.05, 0.05, 0.0), (1.05, 0.09, 2.0), "m_alu", vg.tint(rng.choice((mats.srgb("#8A6A3C"), mats.srgb("#3E5A4A"), mats.srgb("#C9C3B2"))), rng, 0.05, 0.02), skip=("y1",))
            for k in range(10):
                g.box((-1.05, 0.04, 0.12 + k * 0.19), (1.05, 0.05, 0.14 + k * 0.19), "m_alu", (0.5, 0.48, 0.45))
            g.pop()
            sh.build(g, ("m_brick_buff", (0.98, 0.9, 0.78)), walls=(0, 1, 2, 3), uvoff=(rng.uniform(0, 2), 0.0))
            g.box((gx0 - 0.05, y0 + 0.15, 2.5), (gx1 + 0.05, y0 + 5.85, 2.62), "m_matte", (0.07, 0.07, 0.07))
            g.box((gx0 - 0.08, y0 + 0.12, 2.42), (gx1 + 0.08, y0 + 0.2, 2.66), "m_paint", (0.82, 0.8, 0.76))
            g.box((gx0 + 0.1, -7.45, -0.05), (gx1 - 0.1, y0 + 0.2, 0.03), "m_paving", (0.78, 0.77, 0.74), skip=("z0",))
            xd = sgn * 1.25
            g.box((xd - 0.5, -7.45, -0.05), (xd + 0.5, yf, 0.03), "m_paving", (0.8, 0.78, 0.74), skip=("z0",))
            lx0, lx1 = sorted((sgn * 1.85, sgn * 4.9))
            T.grid(g, lx0, -7.45, lx1, yf - 0.3, 0.03, "m_lawn", rng, cell=1.0, var=0.08, base=(0.97, 1.0, 0.9))
            g.box((xd + sgn * 0.75 - 0.06, yf - 0.05, 1.7), (xd + sgn * 0.75 + 0.06, yf + 0.02, 1.95), "emit_window", (1.0, 1.0, 1.0))      # the carriage lamp
            T.plant(g, P, "grass_tuft_a", (sgn * 3.4, -5.0, 0.03), rng, 0.6)
        for (a_, b_) in (((-7.4, y1 + 0.2), (-7.4, 7.4)), ((-7.4, 7.4), (7.4, 7.4)), ((7.4, 7.4), (7.4, y1 + 0.2)), ((0.0, y1), (0.0, 7.4))):
            a3, b3 = np.array([a_[0], a_[1], 0.0]), np.array([b_[0], b_[1], 0.0])
            g.beam(a3 + Z * 0.9, b3 + Z * 0.9, 0.022, 1.8, "m_timber_bare", vg.tint((0.6, 0.5, 0.42), rng, 0.05, 0.02), up=Z)
        for sgn in (-1, 1):
            rotary_dryer(g, sgn * 3.5, 5.2, rng, r=0.8)

    p["extra"] = extra
    g, info = house.build_house(seed, era="1965", **p)
    return {"main": g, "plants": P, "age": p["age"]}


def build_town_2005(seed=2005):
    """3x2 tiles: a row of three townhouses of the 2000s, three storeys: red brick with a band of cream render at the top
    floor, a gable to the street on each house, white uPVC windows, Juliet balconies, a garage door in each ground floor,
    a block-paved forecourt with bins and a car-width space each, a dish and small back gardens. 10 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    y0, y1 = -4.6, 5.0
    zf, h = 0.15, 2.7
    WHITE = (0.86, 0.86, 0.84)
    fr = dict(frame_col=WHITE, frame_slot="m_alu", curtains=CURT_95, lit_p=0.18, modes=(["curtains", "blind", "none"], [40, 35, 25]))
    for k in range(3):
        xa, xb = -9.0 + k * 6.0, -3.0 + k * 6.0
        zt = zf + 3 * h
        pitch = 42.0
        ridge = zt + 3.0 * math.tan(math.radians(pitch))
        pc = rf.ridge_piece(xa, xb, y0, y1, zt, pitch, "y", (0.0, 0.0), oh=0.25, verge=(0.15, 0.15), verge_kind=("plain", "plain"), gutter=True, sag=0.0, seed=rng.randrange(999))
        sh = pt.Shell(xa, y0, xb, y1, -0.4, ridge + 0.3)
        W = lambda wall, s, z, w, hh, **kw: win(g, sh, wall, s, z, w, hh, rng, **{**fr, "mull": (0.5,) if w > 1.2 else (), "sill": ("m_ashlar_trim", (0.9, 0.88, 0.84)), **kw})
        door_in(g, sh, 0, 1.6, zf, 2.4, 2.1, rng, vg.tint(rng.choice((mats.srgb("#3A4E6E"), mats.srgb("#D8D6CE"), mats.srgb("#4A4D50"))), rng, 0.04, 0.01), slot="m_alu")
        door_in(g, sh, 0, 4.5, zf, 1.0, 2.2, rng, vg.tint(rng.choice(T.DOORS), rng, 0.05, 0.02), glazed=0.4)
        W(0, 3.0, zf + h + 0.02, 1.0, 2.1, sill=None, floor_dz=-0.02, mull=())
        W(0, 4.6, zf + h + 0.8, 1.2, 1.3)
        W(0, 1.4, zf + h + 0.8, 1.2, 1.3)
        W(0, 3.0, zf + 2 * h + 0.75, 2.2, 1.3)
        W(0, 3.0, zt + 0.8, 0.9, 1.0, mull=(), room_depth=0.9, floor_dz=-0.05, room_w=(0.5, 0.5))
        for z in (zf, zf + h, zf + 2 * h):
            W(2, 1.6, z + 0.8, 1.4, 1.3)
            W(2, 4.4, z + 0.8, 1.2, 1.3)
        tone = (1.0, 0.92, 0.84) if k != 1 else (0.92, 0.84, 0.8)

        def mat(kk, s_, z, tone=tone):
            return ("m_plaster", (0.98, 0.95, 0.9)) if z > zf + 2 * h - 0.05 else ("m_brick_red", tone)
        sh.build(g, mat, clip=pc.wall_clip(), walls=(0, 2) + ((3,) if k == 0 else ()) + ((1,) if k == 2 else ()), zsplit=[zf + 2 * h], uvoff=(rng.uniform(0, 2), 0.0))
        rf.build(g, [pc], rf.style("clay", (1, 1, 1), tint_exact=(0.55, 0.47, 0.44)), seed=rng.randrange(999))
        g.push(sh.frame(0, 3.0, zf + h + 0.02))
        rail_x = 0.55
        g.box((-rail_x, -0.08, 0.55), (rail_x, -0.05, 0.95), "glass_window")
        g.box((-rail_x, -0.09, 0.95), (rail_x, -0.04, 0.99), "m_zinc", GALV)
        g.pop()
        T.paving(g, rng, xa + 0.05, -7.45, xb - 0.05, y0, "m_paving", col=(0.9, 0.74, 0.66))
        T.wheelie_bin(g, xb - 0.5, -5.2, 180.0, rng)
        T.wheelie_bin(g, xb - 1.2, -5.2, 180.0, rng, lid=mats.srgb("#3C5A3E"))
        if k != 1:
            dish(g, xa + 5.6, y0 + 0.02, zt - 0.5, rng)
        if k < 2:
            g.box((xb - 0.04, y1, 0.0), (xb + 0.04, 7.4, 1.8), "m_timber_bare", (0.7, 0.6, 0.5))
        T.table_set(g, xa + 3.0, y1 + 1.2, rng, n=2, r=0.3)
    g.box((-9.0, 7.33, 0.0), (9.0, 7.4, 1.8), "m_timber_bare", (0.7, 0.6, 0.5))
    g.anchor("door", (-4.5, y0 - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.28}


def build_tower_1995_glass(seed=1995):
    """3x3 tiles, 18 storeys: the glass tower of the station quarter in the 1990s: blue-green glass curtain wall in
    horizontal bands (dark spandrel glass at every floor), a two-storey granite base with shops and an entrance canopy,
    offices on the lower floors, flats above with recessed balconies at the corners, a plant crown and the window-cleaning
    cradle on the roof. 170 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P, A = [], []
    R = 10.8
    zf, hb, hu = 0.15, 7.0, 3.3
    SPAN = mats.srgb("#2E4A50")
    GRAN = (0.7, 0.68, 0.66)
    office = dict(zones=_zones_tower(0, "glass", cw=4.8), band=("m_alu", SPAN), white=SPAN, soffit=(0.55, 0.57, 0.58), soffit_slot="m_alu", frame=(0.55, 0.6, 0.62),
                  mull=1.5, lit=0.35, life=0.0, planters=False, slab=0.55)
    flats = dict(office, zones=_zones_tower(0, "glass", cw=4.8), lit=0.2, life=0.3)
    zones_glass = lambda L: [(0.0, L, "glass")]
    levels_off = [(zf + hb + i * hu, hu, "res") for i in range(6)]
    levels_flat = [(zf + hb + i * hu, hu, "res") for i in range(6, 16)]
    c = [(-R, -R), (R, -R), (R, R), (-R, R)]
    for k in range(4):
        sleek_face(g, P, A, rng, c[k], c[(k + 1) % 4], levels_off, dict(office, zones=zones_glass), start=("pier", 0.5), end=("none", 0.0))
        sleek_face(g, P, A, rng, c[k], c[(k + 1) % 4], levels_flat, flats, start=("loggia", LOGGIA_D), end=("loggia", LOGGIA_D), li0=6)
    zt = zf + hb + 16 * hu
    # the granite base: two storeys, shop windows behind square piers, a deep canopy over the entrance
    base = pt.Shell(-R, -R, R, R, -0.4, zf + hb)
    for k in range(4):
        L = base.wall_len(k)
        for s_ in np.arange(2.7, L - 1.0, 5.4):
            win(g, base, k, s_, zf + 0.1, 4.2, 3.4, rng, frame_col=(0.3, 0.32, 0.34), mull=(0.5,),
                transom=0.85, sill=None, floor_dz=-0.05, lit_p=0.6, furniture=True, modes=(["none"], [1]), room_w=(2.0, 2.0), room_wall=mats.srgb("#D8D0C0"))
            win(g, base, k, s_, zf + 3.9, 4.2, 2.4, rng, frame_col=(0.3, 0.32, 0.34), mull=(0.33, 0.66), sill=None, floor_dz=-0.9, lit_p=0.4, room_w=(2.0, 2.0))
    base.build(g, ("m_ashlar_trim", GRAN), uvoff=(rng.uniform(0, 2), 0.0), cell=2.7, bevel=False)
    T.band(g, base, zf + hb - 0.35, h=0.35, proud=0.12, slot="m_ashlar_trim", col=(0.62, 0.6, 0.58))
    g.box((-4.0, -R - 0.62, zf + 3.6), (4.0, -R, zf + 3.85), "m_alu", (0.75, 0.76, 0.77))        # the entrance canopy, cantilevered on steel ties
    for sx in (-3.8, 3.8):
        g.beam((sx, -R - 0.6, zf + 3.85), (sx, -R, zf + 5.2), 0.03, 0.03, "m_zinc", GALV, up=(1, 0, 0))
    # the roof: plant crown in louvred metal, the cleaning cradle on its track
    T.flat_roof(g, rng, -R, -R, R, R, zt, zt + 1.0, sedum=False, gravel=0.6, coping=(0.6, 0.62, 0.62))
    plant_room(g, rng, -6.0, -5.0, 6.0, 6.0, zt, 3.6, roof_edge=(-R, -R, R, R, zt + 1.0))
    for x in (-R + 0.6, R - 0.6):
        g.box((x - 0.1, -R + 0.8, zt + 1.0), (x + 0.1, R - 0.8, zt + 1.15), "m_zinc", GALV)
    g.box((-R + 0.4, -8.0, zt + 1.15), (R - 0.4, -7.2, zt + 2.0), "m_alu", (0.8, 0.8, 0.78))
    g.beam((0.0, -7.6, zt + 2.6), (0.0, -R - 0.55, zt + 2.6), 0.3, 0.4, "m_alu", (0.8, 0.8, 0.78), up=Z)
    g.box((-1.6, -R - 0.62, zt - 9.0), (1.6, -R - 0.3, zt - 8.4), "m_alu", (0.78, 0.78, 0.76))       # the cradle, part way down the face
    for xx in (-1.4, 1.4):
        g.beam((xx, -R - 0.45, zt + 2.5), (xx, -R - 0.45, zt - 8.4), 0.015, 0.015, "m_zinc", GALV, up=(1, 0, 0))
    T.paving(g, rng, -11.45, -11.45, 11.45, -R, "m_paving", z=0.015, col=(0.82, 0.8, 0.78))
    for k in range(3):
        T.bike_stand(g, 5.0 + k * 1.8, -11.0, 0.0)
    T.bike(g, 5.0, -10.85, rng.uniform(-3, 3), rng, lean=-6.0)
    g.tube([(-8.0, -11.0, 0.0), (-8.0, -11.0, 5.0)], 0.06, "m_zinc", GALV, segs=6)
    g.box((-8.15, -11.15, 4.8), (-7.85, -10.85, 5.05), "m_alu", (0.8, 0.8, 0.78))
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.32}


def build_tower_2035_mid(seed=2035):
    """3x3 tiles, 16 storeys: the timber mid-rise of the station quarter: a white concrete ground floor and core, pale
    larch facades (greyed low down), deep planted balconies in the middle of each face, stepping back on two sides over
    the top four floors, a green roof under solar glass. 180 people."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P, A = [], []
    R = 10.8
    zf, hl, hu = 0.15, 4.6, 3.35

    def zones(L):
        m0, m1 = L / 2 - 3.6, L / 2 + 3.6
        out, x = [], 0.0
        for (a_, b_, k_) in ((0.0, m0, "side"), (m0, m1, "loggia"), (m1, L, "side")):
            if k_ == "loggia":
                out.append((a_, b_, "loggia"))
                continue
            n = 3
            w = (b_ - a_) / n
            for i in range(n):
                out.append((a_ + i * w, a_ + i * w + w * 0.45, "panel"))
                out.append((a_ + i * w + w * 0.45, a_ + (i + 1) * w, "glass"))
        return out
    tm = lambda li, r: ("m_timber_clad" if li < 5 else "m_timber_new", vg.tint((1.0, 0.98, 0.95) if li < 5 else (1.0, 0.97, 0.92), r, 0.04, 0.02))
    st = dict(zones=zones, timber=tm, lit=0.22, life=0.45, shrub_every=2, shrub_upto=11, tufts_upto=2, slab=0.32)
    zs = lambda i: zf + hl + (i - 1) * hu if i > 0 else zf
    groups = [((-R, -R, R, R), 0, 12), ((-R, -R + 3.4, R - 3.4, R), 12, 16)]
    for gi, ((x0, y0, x1, y1), f0, f1) in enumerate(groups):
        levels = [(zs(i), hl if i == 0 else hu, "lobby" if i == 0 else "res") for i in range(f0, f1)]
        _rect_faces(g, P, A, rng, x0, y0, x1, y1, levels, st, corner="pier", li0=f0)
        if gi == 0:
            nx0, ny0, nx1, ny1 = groups[1][0]
            _terrace(g, P, A, rng, [(nx1, y0 + 0.4, x1 - 0.4, y1 - 0.4), (x0 + 0.4, y0 + 0.4, nx1, ny0)], zs(f1), None,
                     edges=((x1 - 0.5, y0 + 0.4, x1 - 0.5, y1 - 0.4), (x0 + 0.4, y0 + 0.5, x1 - 0.4, y0 + 0.5)))
    x0, y0, x1, y1 = groups[-1][0]
    _crown(g, P, A, rng, x0, y0, x1, y1, zs(16), h=3.0)
    _street_floor(g, P, rng, -R + 0.3, -R, R - 0.3, R, zf + hl - 0.3, dp=0.6)
    T.paving(g, rng, -11.45, -11.45, 11.45, -R, "m_paving", z=0.015, col=(1.03, 1.03, 1.0))
    for k in range(3):
        table_light(g, -6.0 + k * 2.3, -10.5, rng, n=2, r=0.32)
    for k in range(3):
        T.bike_stand(g, 3.0 + k * 2.0, -10.9, 0.0)
    T.bike(g, 3.0, -10.85, rng.uniform(-3, 3), rng, lean=-6.0)
    _anchors(g, A)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.25}



def build_point_b(seed=1966):
    """Variant B of the 1965 point block (same footprint and height class): vertical panel stripes, corner balconies
    alternating floor by floor, three tall windows between, a middle balcony stack at the back, the stair core on the west."""
    return build_point(seed, variant="b")



def plant_room(g, rng, x0, y0, x1, y1, z, h, roof_edge=None):
    """Roof plant as it really looks after years up there: a box clad in grey cement-board panels that the rain has
    streaked below the coping and the roof has dirtied at the foot, a band of dark louvres on two faces, a felt top with
    a fan unit, two galvanised ducts running down to the roof, and a two-rail edge protection round the roof edge."""
    cols = {}
    walls = [((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))]
    zr = [z, z + 0.35, z + h - 0.3, z + h]
    for k, (a, b) in enumerate(walls):
        a, b = np.array(a, float), np.array(b, float)
        L = float(np.linalg.norm(b - a))
        n = max(2, int(L / 0.6))
        verts, cl, faces = [], [], []
        streak = [rng.random() < 0.35 for _ in range(n + 1)]
        base = rng.uniform(0.5, 0.58)
        for i in range(n + 1):
            p = a + (b - a) * i / n
            for j, zz in enumerate(zr):
                v = base * rng.uniform(0.94, 1.04)
                if j == 0:
                    v *= 0.55                       # roof dirt and splash at the foot
                elif j == 1:
                    v *= 0.8
                if streak[i] and j in (1, 2):
                    v *= 0.62 if j == 2 else 0.78  # a rain streak from the coping down
                verts.append((p[0], p[1], zz))
                cl.append((v, v * 0.99, v * 0.96))
        for i in range(n):
            for j in range(3):
                q = i * 4 + j
                faces.append((q, q + 4, q + 5, q + 1))
        g.add(verts, faces, "m_stone_concrete", np.array(cl))
        if k in (0, 2):                             # a band of dark louvres
            t = (b - a) / L
            nrm = np.array([t[1], -t[0], 0.0])
            for zz in np.arange(z + 1.0, z + h - 0.6, 0.18):
                p0 = a + t * (L * 0.2)
                p1 = a + t * (L * 0.62)
                g.beam(np.array([p0[0], p0[1], zz]) + nrm * 0.04, np.array([p1[0], p1[1], zz]) + nrm * 0.04, 0.12, 0.02, "m_alu", (0.16, 0.17, 0.18), up=Z)
    g.quad((x0, y0, z + h), (x1, y0, z + h), (x1, y1, z + h), (x0, y1, z + h), "m_matte", (0.1, 0.1, 0.1))
    ring_xy = T.ring_xy
    ring_xy(g, x0, y0, x1, y1, z + h, z + h + 0.1, 0.12, "m_alu", (0.36, 0.37, 0.38), out=0.04)
    T.heat_pump(g, (x0 + x1) / 2, (y0 + y1) / 2, 0.0, rng, big=True, z=z + h)
    for f in (0.3, 0.7):                            # two ducts down the side to the roof
        xd = x0 + (x1 - x0) * f
        g.beam((xd, y0 - 0.3, z + h - 0.6), (xd, y0 - 0.3, z + 0.3), 0.45, 0.35, "m_zinc", (0.42, 0.43, 0.44), up=(0, 1, 0))
        g.beam((xd, y0 - 0.3, z + 0.3), (xd, y0 - 1.6, z + 0.3), 0.45, 0.35, "m_zinc", (0.42, 0.43, 0.44), up=Z)
    if roof_edge:
        ex0, ey0, ex1, ey1, ez = roof_edge
        m = 0.55
        pts = [(ex0 + m, ey0 + m), (ex1 - m, ey0 + m), (ex1 - m, ey1 - m), (ex0 + m, ey1 - m)]
        for i in range(4):
            a, b = np.array(pts[i]), np.array(pts[(i + 1) % 4])
            L = float(np.linalg.norm(b - a))
            for zz in (ez + 0.55, ez + 1.1):
                g.beam((a[0], a[1], zz), (b[0], b[1], zz), 0.04, 0.04, "m_zinc", (0.5, 0.48, 0.42), up=Z)
            for k in range(int(L / 2.4) + 1):
                p = a + (b - a) * min(1.0, k * 2.4 / L)
                g.beam((p[0], p[1], ez - 0.05), (p[0], p[1], ez + 1.12), 0.05, 0.05, "m_zinc", (0.5, 0.48, 0.42), up=(1, 0, 0))



def build_slab_b(seed=1962):
    """flats_1960_slab_b: another estate's slab, same footprint, height and people as A: warm buff panels with dark
    spandrels, maisonettes on access decks every second floor, one lift tower off-centre, an exposed stair tower at the
    west gable, a faded enamel mural on the east gable, a long plant housing and flues on the roof."""
    return build_slab(seed, half=29.1, n=9, towers=(13.0,), deck_every=2, variant="b")


def build_tower_2005_b(seed=2006):
    """tower_2005_b: the second residential tower of the 2000s, same footprint, height class and people as A. A charcoal
    spandrel grid with a tight vertical glazing rhythm and open corner balconies, a two-storey glazed lobby, the top three
    floors set back behind a terrace, and a crown of vertical aluminium fins screening the plant: no box, no blade."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P, A = [], []
    R = 9.9
    zf, hl, hu = 0.15, 5.6, 3.0
    CHAR = mats.srgb("#3A3C3E")
    st = dict(zones=_zones_tower(0, "glass", cw=4.4), band=("m_alu", CHAR), white=CHAR, soffit=(0.42, 0.43, 0.44), soffit_slot="m_alu", frame=(0.28, 0.29, 0.3),
              mull=1.1, lit=0.22, life=0.3, planters=False, slab=0.62)
    zs = lambda i: zf + hl + (i - 1) * hu if i > 0 else zf
    low = [(zs(i), hl if i == 0 else hu, "lobby" if i == 0 else "res") for i in range(0, 25)]
    _rect_faces(g, P, A, rng, -R, -R, R, R, low, st, corner="loggia")
    Rt = R - 2.2
    top = [(zs(i), hu, "res") for i in range(25, 28)]
    _rect_faces(g, P, A, rng, -Rt, -Rt, Rt, Rt, top, dict(st, life=0.0), corner="pier", li0=25)
    z25, zt = zs(25), zs(28)
    # the terrace round the set-back floors: paving, a glass balustrade on the edge, tables
    for (x0_, y0_, x1_, y1_) in ((-R, -R, R, -Rt), (-R, Rt, R, R), (-R, -Rt, -Rt, Rt), (Rt, -Rt, R, Rt)):
        g.box((x0_ + 0.05, y0_ + 0.05, z25 - 0.04), (x1_ - 0.05, y1_ - 0.05, z25 + 0.02), "m_paving", (0.8, 0.8, 0.78), skip=("z0",), uvoff=(rng.uniform(0, 2), 0))
    for (a_, b_) in (((-R + 0.1, -R + 0.1), (R - 0.1, -R + 0.1)), ((R - 0.1, -R + 0.1), (R - 0.1, R - 0.1)), ((R - 0.1, R - 0.1), (-R + 0.1, R - 0.1)), ((-R + 0.1, R - 0.1), (-R + 0.1, -R + 0.1))):
        g.add([(a_[0], a_[1], z25 + 0.1), (b_[0], b_[1], z25 + 0.1), (b_[0], b_[1], z25 + 1.1), (a_[0], a_[1], z25 + 1.1)], [(0, 1, 2, 3), (3, 2, 1, 0)], "glass_window")
        g.beam((a_[0], a_[1], z25 + 1.12), (b_[0], b_[1], z25 + 1.12), 0.05, 0.04, "m_zinc", GALV, up=Z)
    for (x, y) in ((-6.0, -R + 1.1), (5.0, -R + 1.1), (R - 1.1, 3.0)):
        table_light(g, x, y, rng, n=2, z=z25 + 0.04, r=0.3)
    T.parasol(g, -6.0, -R + 1.1, z25 + 0.04, rng, r=0.9)
    # the crown: a roof over the top floor, and vertical fins round the plant above it
    T.flat_roof(g, rng, -Rt, -Rt, Rt, Rt, zt, zt + 0.6, sedum=False, gravel=0.5, coping=(0.3, 0.31, 0.32))
    plant_room(g, rng, -4.0, -3.0, 4.0, 4.0, zt, 2.6)
    zc = zt + 4.2
    FIN = (0.72, 0.73, 0.74)
    for (a_, b_) in (((-Rt, -Rt), (Rt, -Rt)), ((Rt, -Rt), (Rt, Rt)), ((Rt, Rt), (-Rt, Rt)), ((-Rt, Rt), (-Rt, -Rt))):
        a3, b3 = np.array(a_, float), np.array(b_, float)
        L = float(np.linalg.norm(b3 - a3))
        t = (b3 - a3) / L
        nrm = np.array([t[1], -t[0]])
        for k in range(int(L / 0.75) + 1):
            p = a3 + t * min(L, k * 0.75)
            q0, q1 = p - nrm * 0.05, p + nrm * 0.4
            g.add([(q0[0], q0[1], zt + 0.6), (q1[0], q1[1], zt + 0.6), (q1[0], q1[1], zc), (q0[0], q0[1], zc)], [(0, 1, 2, 3), (3, 2, 1, 0)], "m_alu", FIN)
        g.beam((a3[0], a3[1], zc), (b3[0], b3[1], zc), 0.45, 0.25, "m_alu", (0.6, 0.61, 0.62), up=Z)
    T.paving(g, rng, -11.45, -11.45, 11.45, -R, "m_paving", z=0.015, col=(0.88, 0.86, 0.83))
    T.bench(g, 5.0, -10.9, 0.0, rng)
    for k in range(3):
        T.bike_stand(g, -7.0 + k * 1.8, -10.9, 0.0)
    T.bike(g, -7.0, -10.75, rng.uniform(-3, 3), rng, lean=-6.0)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.3}


# ================================================================ 2030-2050: centre office block and terraced tower
def _zones_rhythm(unit, pat, margin=0.5):
    """Zones repeating a pattern [(width, kind)] across a face, scaled to fit."""
    def z(L):
        out, x = [(0.0, margin, "panel")], margin
        u = sum(w for (w, k) in pat)
        n = max(1, int(round((L - 2 * margin) / u)))
        sc = (L - 2 * margin) / (n * u)
        for _ in range(n):
            for (w, k) in pat:
                out.append((x, x + w * sc, k))
                x += w * sc
        out.append((x, L, "panel"))
        return out
    return z


def build_office_2040(seed=2040):
    """4x3 tiles, class 4, centre plot: an office and mixed-use block of the 2040s, ten storeys. A two-storey lit glazed
    ground floor of shops and a cafe under a deep timber soffit; above, calm white slab bands with floor-to-ceiling glass
    behind tall vertical larch louvres in pairs; a planted loggia slot cut into each long face every other floor; the
    top two floors set back behind planted terraces; a solar-glass canopy on slim white columns over the roof garden."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P, A = [], []
    X, Y = 15.2, 9.6
    zf, hl, hu = 0.15, 6.2, 3.6
    zs = lambda i: zf + hl + (i - 1) * hu if i > 0 else zf
    louvres = _zones_rhythm(1, [(0.22, "panel"), (1.3, "glass"), (0.22, "panel"), (1.3, "glass"), (0.22, "panel"), (4.0, "loggia")])
    tm = lambda li, r: ("m_timber_new" if li > 3 else "m_timber_clad", vg.tint((1.0, 0.96, 0.9), r, 0.05, 0.02))
    st = dict(zones=louvres, timber=tm, lit=0.4, life=0.3, shrub_every=2, shrub_upto=9, tufts_upto=-1, slab=0.42, mull=1.3)
    sts = dict(st, zones=_zones_rhythm(1, [(0.22, "panel"), (1.3, "glass"), (0.22, "panel"), (1.3, "glass")]))
    low = [(zs(i), hl if i == 0 else hu, "lobby" if i == 0 else "res") for i in range(0, 8)]
    c = [(-X, -Y), (X, -Y), (X, Y), (-X, Y)]
    for k in range(4):
        sleek_face(g, P, A, rng, c[k], c[(k + 1) % 4], low, st if k in (0, 2) else sts, start=("pier", 0.7), end=("none", 0.0))
    Xt, Yt = X - 3.2, Y - 2.6
    top = [(zs(i), hu, "res") for i in range(8, 10)]
    ct = [(-Xt, -Yt), (Xt, -Yt), (Xt, Yt), (-Xt, Yt)]
    for k in range(4):
        sleek_face(g, P, A, rng, ct[k], ct[(k + 1) % 4], top, dict(sts, life=0.0), start=("pier", 0.5), end=("none", 0.0), li0=8)
    z8 = zs(8)
    _terrace(g, P, A, rng, [(-X + 0.4, -Y + 0.4, X - 0.4, -Yt), (-X + 0.4, Yt, X - 0.4, Y - 0.4)], z8, None, trees=2,
             edges=((-X + 0.4, -Y + 0.55, X - 0.4, -Y + 0.55), (-X + 0.4, Y - 0.55, X - 0.4, Y - 0.55)))
    for (x0_, y0_, x1_, y1_) in ((-X + 0.4, -Yt, -Xt, Yt), (Xt, -Yt, X - 0.4, Yt)):
        T.deck(g, rng, x0_, y0_, x1_, y1_, z8 + 0.02, along_x=False)
    for (x, y) in ((-X + 1.6, 0.0), (X - 1.6, -2.0)):
        A.append(("shrub", np.array([x, y, z8 + 0.06])))
    _crown(g, P, A, rng, -Xt, -Yt, Xt, Yt, zs(10), h=3.6)
    _street_floor(g, P, rng, -X + 0.3, -Y, X - 0.3, Y, zf + hl - 0.4, sides=("s",), dp=0.9)
    T.paving(g, rng, -15.45, -11.45, 15.45, -Y, "m_paving", z=0.015, col=(1.03, 1.03, 1.0))
    for k in range(4):
        table_light(g, -11.0 + k * 2.3, -10.6, rng, n=2, r=0.3)
    T.parasol(g, -8.7, -10.6, 0.0, rng, r=0.8)
    for k in range(4):
        T.bike_stand(g, 4.0 + k * 1.6, -10.7, 0.0)
        if k % 2 == 0:
            T.bike(g, 4.0 + k * 1.6, -10.85, rng.uniform(-3, 3), rng, lean=-6.0)
    T.planter(g, P, rng, 11.0, -11.3, 14.8, -10.8, h=0.5, kind="concrete", plants=("grass_tuft_a", "grass_tuft_b"), step=0.8)
    _anchors(g, A)
    g.anchor("door", (0.0, -Y - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.25}


def build_tower_terrace_2040(seed=2041):
    """3x3 tiles, class 5, 22 storeys: a terraced residential tower of the 2040s. The plan steps back from the south-west
    corner every three floors, alternately on the street face and the west face, so the tower climbs as a staircase of
    planted terraces to a slim top; white composite slab bands, warm larch panels, corner loggias; each terrace has a
    deck, a planted edge and a tree anchor; a solar crown on the last step; a lit ground floor."""
    _plants_on()
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = "2045"      # paint schemes per instance (docs/art/town-colour.md)
    P, A = [], []
    R = 10.8
    zf, hl, hu = 0.15, 5.0, 3.15
    zs = lambda i: zf + hl + (i - 1) * hu if i > 0 else zf
    tm = lambda li, r: ("m_timber_clad" if li < 7 else "m_timber_new", vg.tint((1.0, 0.98, 0.94), r, 0.05, 0.02))
    st = dict(zones=_zones_tower(2, "panel", cw=4.2), timber=tm, lit=0.22, life=0.35, shrub_every=3, shrub_upto=20, tufts_upto=1, slab=0.3,
              white=(0.93, 0.92, 0.89))
    steps = [(0, 7, (-R, -R, R, R))]
    x0, y0, x1, y1 = -R, -R, R, R
    f = 7
    k = 0
    while f < 22:
        if k % 2 == 0:
            y0 += 3.0
        else:
            x0 += 3.0
        k += 1
        nf = min(3, 22 - f)
        steps.append((f, f + nf, (x0, y0, x1, y1)))
        f += nf
    for si, (f0, f1, (ax0, ay0, ax1, ay1)) in enumerate(steps):
        levels = [(zs(i), hl if i == 0 else hu, "lobby" if i == 0 else "res") for i in range(f0, f1)]
        _rect_faces(g, P, A, rng, ax0, ay0, ax1, ay1, levels, st, corner="loggia", li0=f0)
        if si + 1 < len(steps):
            nx0, ny0, nx1, ny1 = steps[si + 1][2]
            z = zs(f1)
            if ny0 > ay0:
                rect = (ax0 + 0.4, ay0 + 0.4, ax1 - 0.4, ny0)
                edge = (ax0 + 0.4, ay0 + 0.55, ax1 - 0.4, ay0 + 0.55)
            else:
                rect = (ax0 + 0.4, ay0 + 0.4, nx0, ay1 - 0.4)
                edge = (ax0 + 0.55, ay0 + 0.4, ax0 + 0.55, ay1 - 0.4)
            _terrace(g, P, A, rng, [rect], z, None, trees=1, edges=(edge,))
    ax0, ay0, ax1, ay1 = steps[-1][2]
    _crown(g, P, A, rng, ax0, ay0, ax1, ay1, zs(22), h=3.2)
    _street_floor(g, P, rng, -R + 0.3, -R, R - 0.3, R, zf + hl - 0.3, dp=0.6)
    T.paving(g, rng, -11.45, -11.45, 11.45, -R, "m_paving", z=0.015, col=(1.03, 1.03, 1.0))
    T.paving(g, rng, -11.45, -R, -R, 11.45, "m_paving", z=0.015, col=(1.03, 1.03, 1.0))
    for k in range(3):
        table_light(g, -6.0 + k * 2.3, -10.5, rng, n=2, r=0.32)
    for k in range(3):
        T.bike_stand(g, 3.0 + k * 2.0, -10.9, 0.0)
    T.bike(g, 3.0, -10.85, rng.uniform(-3, 3), rng, lean=-6.0)
    _anchors(g, A)
    g.anchor("door", (0.0, -R - 0.5, zf))
    return {"main": g, "plants": P, "age": 0.22}
