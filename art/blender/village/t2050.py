"""The buildings of the 2050 market town: what grew between and in place of the 1905 houses.

Same kit as the old village (vg.Geo, parts.Shell), same photographic library, a fifteen-year-old town: larch boards gone
silver, brick, fair-faced concrete with rain under every sill, sedum roofs with grass seeding into them, solar, heat pumps,
bicycles, washing and plants on the balconies. Real sizes throughout: 20 mm balusters, 55 mm window frames, 1.70 x 1.04 m
panels. Plants are never sculpted here: they are the flora area's real plants (exported .glb), set into the planters and
joined into the building's mesh under their own foliage_ slots (merge_plants).
"""
import math
import os
import random

import numpy as np

import mats
import parts as pt
import vg

Z = np.array([0.0, 0.0, 1.0])
ANTH = mats.srgb("#3B3E41")        # anthracite powder coat (m_alu)
ALU = mats.srgb("#A3A5A4")         # anodised aluminium: sills, copings, flashings (m_alu)
CASE = mats.srgb("#B9BAB6")        # equipment casings (m_alu)
CAP = mats.srgb("#7C7E7E")         # copings and flashings after fifteen years (m_alu)
GALV = (0.5, 0.51, 0.52)           # galvanised steel (m_zinc)
RUST = mats.srgb("#6B4A36")        # weathering steel (m_iron)
EARTH = mats.srgb("#3A2E25")
RUBBER = (0.025, 0.025, 0.027)
CANVAS = [mats.srgb(h) for h in ("#C9BFA8", "#9FA79A", "#A9584C", "#CFC8B6", "#7F8FA0", "#BFA25E")]
CLOTH = [mats.srgb(h) for h in ("#D8D4CA", "#9DB0C2", "#B8695C", "#E0D6B6", "#6F7F8F", "#B5C4A6", "#4A5568", "#D4A59E", "#E4E0D8",
                                 "#A8382E", "#2F4E86", "#C99A2E", "#3E6A48", "#C86A4A")]     # and the bright ones: a red shirt, a blue sheet, a yellow frock
BIKE = [mats.srgb(h) for h in ("#2E3A44", "#7A2E2A", "#3E5C4A", "#B8B4A8", "#B9832E", "#3A4F7A", "#1D1E20")]
RUGS = [mats.srgb(h) for h in ("#A65A42", "#C9A65E", "#5E7A78", "#D8D0BE", "#7A4A5A", "#4E5E7A", "#B88A6A")]
CHAIR = [mats.srgb(h) for h in ("#5E6E64", "#8A5A46", "#4F5C6E", "#9A9688", "#3F4245")]
DOORS = [mats.srgb(h) for h in ("#3F5A4C", "#7C3B32", "#40526C", "#8A6A3C", "#4A4D50", "#6A7A5A")]


# ---------------------------------------------------------------- small helpers
def ring_xy(g, x0, y0, x1, y1, z0, z1, t, slot, col, out=0.0, bevel=False):
    """A flat rectangular ring (a coping, a rim): four members of width t lying on the rectangle, overhanging it by `out`."""
    g.box((x0 - out, y0 - out, z0), (x1 + out, y0 + t, z1), slot, col, bevel=bevel)
    g.box((x0 - out, y1 - t, z0), (x1 + out, y1 + out, z1), slot, col, bevel=bevel)
    g.box((x0 - out, y0 + t, z0), (x0 + t, y1 - t, z1), slot, col, bevel=bevel)
    g.box((x1 - t, y0 + t, z0), (x1 + out, y1 - t, z1), slot, col, bevel=bevel)


def grid(g, x0, y0, x1, y1, z, slot, rng, cell=1.3, var=0.1, base=(1.0, 1.0, 1.0), skirt=0.0, warm=0.0):
    """A horizontal surface cut into cells, each vertex with its own tone, so the surface has drifts (a tint needs
    vertices where it changes). warm: how far the drier drifts go toward brown."""
    nx, ny = max(1, int(round((x1 - x0) / cell))), max(1, int(round((y1 - y0) / cell)))
    xs, ys = np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1)
    ph = [rng.uniform(0, 6.28) for _ in range(4)]
    k = [rng.uniform(0.25, 0.7) for _ in range(4)]
    verts, cols = [], []
    for y in ys:
        for x in xs:
            n = 0.5 * math.sin(x * k[0] + y * k[1] + ph[0]) + 0.5 * math.sin(x * k[2] - y * k[3] + ph[1]) + rng.uniform(-0.5, 0.5)
            v = 1.0 + var * n
            w = max(0.0, n) * warm
            verts.append((x, y, z))
            cols.append((base[0] * v * (1 + 0.25 * w), base[1] * v * (1 - 0.05 * w), base[2] * v * (1 - 0.35 * w)))
    faces = [(j * (nx + 1) + i, j * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i) for j in range(ny) for i in range(nx)]
    g.add(verts, faces, slot, np.clip(np.array(cols), 0.0, 1.0))
    if skirt > 0:
        c = tuple(b * 0.75 for b in base)
        g.box((x0, y0, z - skirt), (x1, y1, z - 0.001), slot, c, skip=("z0", "z1"))


def plant(g, P, kind, p, rng, scale=1.0):
    """Asks for one of the flora area's real plants at local point p (see merge_plants)."""
    P.append((kind, tuple(float(v) for v in g.xf(p)), rng.uniform(0.0, 360.0), scale * rng.uniform(0.85, 1.15)))


def band(g, sh, z, h=0.05, proud=0.035, slot="m_alu", col=CAP, walls=(0, 1, 2, 3)):
    """A drip flashing or string right round the building at height z: where rain leaves the wall and streaks start."""
    for k in walls:
        L = sh.wall_len(k)
        g.push(sh.frame(k, L / 2, z))
        g.box((-L / 2 - proud, -proud, 0.0), (L / 2 + proud, 0.0, h), slot, col)
        g.pop()


def battens(g, sh, walls, z0, z1, rng, step=0.3, w=0.045, d=0.026, top=None, base=(1.0, 0.98, 0.95)):
    """Cover battens on board cladding, every `step` along the wall, stopping round the openings (call after the openings
    are cut). top(p) -> the highest z at a wall point (under a sloping roof). Front and sides only: 6 triangles a length."""
    for k in walls:
        L = sh.wall_len(k)
        ops = [o for o in sh.openings if o["wall"] == k]
        n = int(L / step)
        off = (L - n * step) / 2
        for i in range(n + 1):
            sp = off + i * step
            if sp < 0.08 or sp > L - 0.08:
                continue
            zt = z1 if top is None else min(z1, top(sh.point(k, sp, 0.0)))
            spans = [(z0, zt)]
            for o in ops:
                if o["s0"] - 0.07 < sp < o["s1"] + 0.07:
                    cut = (o["z0"] - 0.07, o["z1"] + 0.06)
                    spans = [q for (a, b) in spans for q in ((a, min(b, cut[0])), (max(a, cut[1]), b)) if q[1] - q[0] > 0.12]
            c = vg.tint(base, rng, 0.07, 0.02)
            for (a, b) in spans:
                g.push(sh.frame(k, sp, a))
                g.box((-w / 2, -d, 0.0), (w / 2, 0.0, b - a), "m_timber_clad", c, skip=("y1", "z0", "z1"), uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
                g.pop()


# ---------------------------------------------------------------- windows and doors
WALLS_IN = [mats.srgb(h) for h in ("#D9D3C6", "#E2DDD2", "#CFC6B4", "#D8CFC4", "#C9CDC6", "#E0D2BC")]
FLOORS_IN = [mats.srgb(h) for h in ("#8A6A4A", "#A88A66", "#6E5A48", "#9C9A94", "#7A5E44")]
STUFF_IN = [mats.srgb(h) for h in ("#3E4448", "#5A4A3C", "#6E6A62", "#2E3A44", "#7A5A44", "#4A5A4A", "#8A8478", "#B8A88C")]


def room_behind(g, w, h, rng, y_glass, floor_dz=-0.9, lit=False, depth=2.7, room_w=(9.0, 9.0), furniture=True, wall=None):
    """The room behind a window, in the window's frame (x along the wall, y into the building, z from the window's foot):
    floor, back and side walls, ceiling, a piece of furniture against the back wall and a picture. Daylight comes in by the
    window; a lit room's ceiling glows warm (emit_room). Every face looks into the room."""
    W = w / 2 + rng.uniform(0.6, 1.2)
    WL, WR = min(W, room_w[0]), min(W, room_w[1])          # never wider than the building on either side
    y1, y2 = y_glass, y_glass + depth
    fz, cz = floor_dz, h + rng.uniform(0.25, 0.4)
    wc = np.array(wall if wall is not None else rng.choice(WALLS_IN)) * 0.85
    fc = np.array(rng.choice(FLOORS_IN))
    g.add([(-WL, y1, fz), (WR, y1, fz), (WR, y2, fz), (-WL, y2, fz)], [(0, 1, 2, 3)], "nosnow_interior", fc)
    g.add([(-WL, y2, fz), (WR, y2, fz), (WR, y2, cz), (-WL, y2, cz)], [(0, 1, 2, 3)], "nosnow_interior", wc)
    g.add([(-WL, y1, fz), (-WL, y2, fz), (-WL, y2, cz), (-WL, y1, cz)], [(0, 1, 2, 3)], "nosnow_interior", wc * 0.92)
    g.add([(WR, y2, fz), (WR, y1, fz), (WR, y1, cz), (WR, y2, cz)], [(0, 1, 2, 3)], "nosnow_interior", wc * 0.92)
    g.add([(-WL, y2, cz), (WR, y2, cz), (WR, y1, cz), (-WL, y1, cz)], [(0, 1, 2, 3)], "emit_room" if lit else "nosnow_interior", (1.0, 1.0, 1.0) if lit else wc * 1.05)
    if not furniture:
        return
    # against the back wall: a sofa, a sideboard or shelves; a picture or a mirror above it
    k = rng.random()
    x = rng.uniform(-WL + 0.9, WR - 0.9) if WL + WR > 2.0 else (WR - WL) / 2
    sc = vg.tint(rng.choice(STUFF_IN), rng, 0.1, 0.03)
    if k < 0.45:
        g.box((x - 0.9, y2 - 0.85, fz), (x + 0.9, y2 - 0.02, fz + 0.42), "nosnow_interior", sc)
        g.box((x - 0.9, y2 - 0.25, fz + 0.42), (x + 0.9, y2 - 0.02, fz + 0.85), "nosnow_interior", tuple(v * 0.9 for v in sc))
    elif k < 0.8:
        g.box((x - 0.7, y2 - 0.45, fz), (x + 0.7, y2 - 0.02, fz + 0.8), "nosnow_interior", sc)
    else:
        g.box((x - 0.5, y2 - 0.35, fz), (x + 0.5, y2 - 0.02, min(cz - 0.1, fz + 2.0)), "nosnow_interior", sc)
    pc = vg.tint(rng.choice(STUFF_IN + WALLS_IN), rng, 0.15, 0.05)
    g.box((x - 0.35, y2 - 0.03, fz + 1.2), (x + 0.35, y2 - 0.01, fz + 1.7), "nosnow_interior", pc)


def opening(g, sh, wall, s, z0, w, h, rng, kind="win", frame=ANTH, mull=(), transom=None, sill=True, interior=None, rail=False, leaf=None, reveal=0.3, lit=None, inside=True):
    """A window or door of 2050 in the shell: a slim aluminium-clad timber frame set back in the reveal, one sheet of glass
    per light, a pressed sill that stands 4.5 cm proud. kind "win": glazed, `mull` = mullions at these fractions of the width,
    `transom` = one at this fraction of the height. "door": a solid leaf with a slim light. "glazed": a glazed entrance door
    (kick plates, a push bar). rail: a balustrade across the opening (a French window)."""
    f = sh.opening(wall, s, w, z0, h, reveal=reveal)
    g.push(f)
    t, y0 = 0.055, 0.16
    pt._ring(g, -w / 2, w / 2, 0.0, h, y0, y0 + 0.07, t, "m_alu", frame)
    xa, xb, za, zb = -w / 2 + t, w / 2 - t, t, h - t
    gy = y0 + 0.035
    if kind == "door":
        col = leaf or rng.choice(DOORS)
        g.box((xa, y0 + 0.012, za - t + 0.01), (xb, y0 + 0.06, zb), "m_paint", vg.tint(col, rng, 0.06, 0.02))
        lx = xb - 0.3 if rng.random() < 0.5 else xa + 0.14
        g.quad((lx, y0 + 0.008, 0.55), (lx + 0.16, y0 + 0.008, 0.55), (lx + 0.16, y0 + 0.008, zb - 0.3), (lx, y0 + 0.008, zb - 0.3), "glass_window")
        g.box((xb - 0.1, y0 - 0.03, 0.95), (xb - 0.07, y0 + 0.012, 1.2), "m_zinc", GALV)
        g.box((xa, y0 + 0.004, za - t + 0.01), (xb, y0 + 0.012, 0.16), "m_zinc", GALV)
    else:
        g.quad((xa, gy, za), (xb, gy, za), (xb, gy, zb), (xa, gy, zb), "glass_window")
        for m in mull:
            x = xa + (xb - xa) * m
            g.box((x - 0.0275, y0, za), (x + 0.0275, y0 + 0.07, zb), "m_alu", frame)
        if transom:
            zt = za + (zb - za) * transom
            g.box((xa, y0, zt - 0.0275), (xb, y0 + 0.07, zt + 0.0275), "m_alu", frame)
        if kind == "glazed":
            g.box((xa, y0 + 0.02, za), (xb, y0 + 0.05, 0.22), "m_zinc", GALV)
            g.box((xa + 0.1, y0 - 0.02, 1.02), (xb - 0.1, y0 + 0.0, 1.06), "m_zinc", GALV)
        mode = interior or rng.choices(["none", "blind", "drapes"], [36, 30, 34])[0]
        lit = (rng.random() < 0.22) if lit is None else lit
        if inside:
            L = sh.wall_len(wall)
            room_behind(g, w, h, rng, reveal + 0.01, floor_dz=max(-0.9 if sill else -0.02, -z0 + 0.02), lit=lit, room_w=(s - 0.15, L - s - 0.15))
        if mode == "blind":        # a roller blind part way down, pale cloth
            zb = h * rng.uniform(0.55, 0.85)
            bc = np.array(rng.choice(mats.CURTAIN)) * 0.9
            g.add([(-w / 2 + 0.06, y0 + 0.12, zb), (w / 2 - 0.06, y0 + 0.12, zb), (w / 2 - 0.06, y0 + 0.12, h - 0.06), (-w / 2 + 0.06, y0 + 0.12, h - 0.06)], [(0, 1, 2, 3)], "nosnow_interior", bc)
        if mode == "drapes":       # plain curtains drawn to the sides, or half across
            c = np.array(rng.choice(mats.CURTAIN)) * rng.uniform(0.7, 0.95)
            yy = y0 + 0.16
            for sgn, f in ((-1, rng.uniform(0.1, 0.3)), (1, rng.uniform(0.08, 0.45))):
                xe, xi = sgn * (w / 2 - 0.02), sgn * (w / 2 - 0.02 - w * f)
                a, b = (xe, xi) if sgn < 0 else (xi, xe)
                g.add([(a, yy, 0.02), (b, yy, 0.02), (b, yy, h - 0.04), (a, yy, h - 0.04)], [(0, 1, 2, 3)], "nosnow_interior", np.array([c * 0.8, c, c, c * 0.8]))
    if sill:
        g.box((-w / 2 - 0.04, -0.045, -0.032), (w / 2 + 0.04, y0, 0.0), "m_alu", vg.tint(ALU, rng, 0.05, 0.0))
    if rail:
        rail_run(g, (-w / 2 + 0.02, -0.06, 0.02), (w / 2 - 0.02, -0.06, 0.02), rng, posts=False)
    g.pop()
    return f


def rail_run(g, a, b, rng, h=1.05, kind="bars", col=GALV, posts=True, end_posts=(True, True)):
    """A balustrade from a to b (points at floor level, in the current frame). "bars": 20 mm galvanised balusters at 11 cm
    under a flat handrail; "slats": upright larch slats; "sheet": folded sheet panels, one of them a later replacement."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    d = b - a
    L = float(np.linalg.norm(d))
    if L < 0.05:
        return
    t = d / L
    n = np.cross(Z, t)
    g.beam(a + Z * h, b + Z * h, 0.05, 0.014, "m_zinc", col, up=Z)
    g.beam(a + Z * 0.09, b + Z * 0.09, 0.03, 0.03, "m_zinc", col, up=Z)
    if posts:
        k = max(1, int(math.ceil(L / 1.7)))
        for i in range(k + 1):
            if (i == 0 and not end_posts[0]) or (i == k and not end_posts[1]):
                continue
            p = a + t * (L * i / k)
            g.beam(p - Z * 0.16, p + Z * h, 0.045, 0.045, "m_zinc", col, up=n)
    if kind == "bars":
        m = max(2, int(L / 0.11))
        for i in range(1, m):
            p = a + t * (L * i / m)
            g.beam(p + Z * 0.1, p + Z * (h - 0.007), 0.02, 0.02, "m_zinc", col, up=n)
    elif kind == "slats":
        m = max(2, int(L / 0.085))
        for i in range(1, m):
            p = a + t * (L * i / m)
            g.beam(p + Z * 0.1, p + Z * (h - 0.01), 0.045, 0.02, "m_timber_clad", vg.tint((0.95, 0.95, 0.95), rng, 0.08, 0.02), up=n)
    else:
        k = max(1, int(round(L / 1.1)))
        odd = rng.randrange(k)
        for i in range(k):
            pa, pb = a + t * (L * i / k + 0.03), a + t * (L * (i + 1) / k - 0.03)
            c = (0.4, 0.41, 0.42) if i == odd and k > 2 else vg.tint(ANTH, rng, 0.05, 0.0)
            g.beam(pa + Z * 0.56, pb + Z * 0.56, 0.006, 0.86, "m_alu", c, up=Z)


# ---------------------------------------------------------------- things people own
def bike(g, x, y, rz, rng, col=None, lean=7.0, crate=False):
    """A bicycle leaning where it was left: real tube sizes, tyres as rings (the spokes are below what the game camera resolves)."""
    col = col or rng.choice(BIKE)
    m = vg.translate(x, y, 0.0) @ vg.rot_z(rz)
    tl = np.eye(4)
    c, s = math.cos(math.radians(lean)), math.sin(math.radians(lean))
    tl[1, 1], tl[1, 2], tl[2, 1], tl[2, 2] = c, -s, s, c
    g.push(m @ tl)
    for xw in (-0.52, 0.52):
        g.push(vg.frame((xw, 0.0, 0.345), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
        g.lathe([(0.305, -0.018), (0.345, -0.018), (0.345, 0.018), (0.305, 0.018), (0.305, -0.018)], 14, "m_matte", RUBBER, cap_ends=False)
        g.lathe([(0.29, -0.009), (0.305, -0.009), (0.305, 0.009), (0.29, 0.009)], 14, "m_zinc", GALV, cap_ends=False)
        g.lathe([(0.03, -0.04), (0.03, 0.04), (0.0, 0.04)], 6, "m_zinc", GALV, cap_ends=False)
        for k in range(3):
            a = math.radians(60 * k + rng.uniform(0, 50))
            g.beam((-0.3 * math.cos(a), -0.3 * math.sin(a), 0.0), (0.3 * math.cos(a), 0.3 * math.sin(a), 0.0), 0.004, 0.004, "m_zinc", GALV, up=(0, 0, 1))
        g.pop()
    R, F, B, S, H, Hb = (-0.52, 0, 0.345), (0.52, 0, 0.345), (-0.08, 0, 0.29), (-0.24, 0, 0.86), (0.37, 0, 0.9), (0.41, 0, 0.72)
    for (p, q, w) in ((S, B, 0.03), (B, Hb, 0.034), (S, H, 0.03), (R, B, 0.022), (R, S, 0.02), (Hb, F, 0.026), (H, Hb, 0.034), (H, (0.35, 0, 1.02), 0.024), ((-0.26, 0, 0.84), (-0.27, 0, 0.93), 0.024)):
        g.beam(p, q, w, w, "m_alu", col, up=(0, 1, 0))
    g.beam((0.35, -0.27, 1.02), (0.35, 0.27, 1.02), 0.022, 0.022, "m_zinc", GALV, up=Z)
    g.box((-0.4, -0.065, 0.92), (-0.14, 0.065, 0.965), "m_matte", (0.04, 0.035, 0.03))
    g.beam((-0.08, -0.09, 0.29), (-0.08, 0.09, 0.29), 0.03, 0.03, "m_zinc", GALV, up=Z)
    if crate:
        g.box((-0.78, -0.17, 0.72), (-0.34, 0.17, 0.74), "m_zinc", GALV)
        g.box((-0.74, -0.16, 0.74), (-0.38, 0.16, 0.96), "m_timber_clad", (0.9, 0.9, 0.9), skip=("z1",))
    g.pop()


def bike_stand(g, x, y, rz):
    """A hoop stand of 48 mm galvanised tube."""
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    path = [(-0.4, 0, -0.05), (-0.4, 0, 0.62), (-0.36, 0, 0.74), (-0.26, 0, 0.8), (0.26, 0, 0.8), (0.36, 0, 0.74), (0.4, 0, 0.62), (0.4, 0, -0.05)]
    g.tube(path, 0.024, "m_zinc", GALV, segs=6)
    g.pop()


def heat_pump(g, x, y, rz, rng, big=False, z=0.0):
    """An air-source heat pump: the outdoor unit with its fan behind a grille, on rubber feet."""
    w, d, h = (1.1, 0.42, 1.25) if big else (0.95, 0.36, 0.82)
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    c = vg.tint(CASE, rng, 0.06, 0.0)
    g.box((-w / 2, -d / 2, 0.09), (w / 2, d / 2, 0.09 + h), "m_alu", c, bevel=True)
    for sx in (-w / 2 + 0.08, w / 2 - 0.2):
        g.box((sx, -d / 2 + 0.02, 0.0), (sx + 0.12, d / 2 - 0.02, 0.09), "m_matte", RUBBER)
    fans = (0.36, 0.86) if big else (0.5,)
    r = 0.27 if big else 0.3
    for fz in fans:
        g.push(vg.frame((-w * 0.12, -d / 2 - 0.002, 0.09 + h * fz), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
        g.lathe([(r, 0.0), (0.0, 0.0)], 14, "nosnow_interior", (0.02, 0.02, 0.022), cap_ends=False)
        g.lathe([(r, 0.0), (r + 0.025, 0.0), (r + 0.025, 0.02), (r, 0.02)], 14, "m_alu", ANTH, cap_ends=False)
        g.lathe([(0.07, 0.004), (0.07, 0.03), (0.0, 0.03)], 8, "m_alu", ANTH, cap_ends=False)
        for k in range(4):
            a = math.radians(45 * k)
            g.beam((-r * math.cos(a), -r * math.sin(a), 0.016), (r * math.cos(a), r * math.sin(a), 0.016), 0.012, 0.008, "m_alu", ANTH, up=(0, 0, 1))
        g.pop()
    g.box((w / 2 - 0.2, -d / 2 - 0.004, 0.2), (w / 2 - 0.03, -d / 2, 0.09 + h - 0.1), "m_alu", tuple(v * 0.8 for v in c))
    g.pop()


def planter(g, P, rng, x0, y0, x1, y1, h=0.5, kind="steel", z=0.0, plants=("grass_tuft_a", "grass_tuft_a", "grass_tuft_b"), step=0.55, scale=1.0):
    """A planter: weathering steel, larch boards or concrete, earth to within 5 cm of the rim, and real plants in it."""
    slot, col = {"steel": ("m_iron", RUST), "timber": ("m_timber_clad", (0.92, 0.92, 0.92)), "concrete": ("m_stone_concrete", (1.0, 1.0, 1.0))}[kind]
    col = vg.tint(col, rng, 0.07, 0.02)
    t = 0.012 if kind == "steel" else 0.045
    g.box((x0, y0, z - 0.02), (x1, y1, z + h - 0.05), slot, col, skip=("z0",))
    ring_xy(g, x0, y0, x1, y1, z + h - 0.05, z + h, t, slot, col)
    g.quad((x0 + t, y0 + t, z + h - 0.045), (x1 - t, y0 + t, z + h - 0.045), (x1 - t, y1 - t, z + h - 0.045), (x0 + t, y1 - t, z + h - 0.045), "m_matte", EARTH)
    long_x = (x1 - x0) >= (y1 - y0)
    L = (x1 - x0) if long_x else (y1 - y0)
    n = max(1, int(round(L / step)))
    for i in range(n):
        f = (i + 0.5) / n + rng.uniform(-0.12, 0.12) / n
        px, py = (x0 + L * f, (y0 + y1) / 2) if long_x else ((x0 + x1) / 2, y0 + L * f)
        kind_p = rng.choice(plants)
        if kind_p:
            plant(g, P, kind_p, (px, py, z + h - 0.06), rng, scale * {"grass_tuft_a": 0.85, "grass_tuft_b": 0.6, "flowers_patch_a": 0.42, "flowers_patch_b": 0.42, "bush_b": 0.36}.get(kind_p, 1.0))


def parasol(g, x, y, z, rng, col=None, r=1.35, up=True):
    """A market parasol: eight panels of sun-bleached canvas on a steel pole in a concrete foot, open or furled."""
    col = np.array(col or rng.choice(CANVAS))
    g.box((x - 0.24, y - 0.24, z), (x + 0.24, y + 0.24, z + 0.09), "m_stone_concrete", (0.9, 0.9, 0.9))
    g.tube([(x, y, z + 0.09), (x, y, z + 2.42)], 0.021, "m_zinc", GALV, segs=6)
    with g.paint("canvas", base=col, slots=("m_matte",)):      # the canvas repaints per instance (docs/art/town-colour.md)
        _parasol_canvas(g, x, y, z, rng, col, r, up)


def _parasol_canvas(g, x, y, z, rng, col, r, up):
    if not up:
        g.lathe([(0.03, 1.05), (0.1, 1.3), (0.075, 2.15), (0.0, 2.38)], 8, "m_matte", col * 0.92, center=(x, y, z))
        return
    a0 = rng.uniform(0, 45)
    rim = [(x + r * math.cos(math.radians(a0 + 45 * i)), y + r * math.sin(math.radians(a0 + 45 * i)), z + 2.02 + rng.uniform(-0.015, 0.015)) for i in range(8)]
    top, low = (x, y, z + 2.4), (x, y, z + 2.37)
    for i in range(8):
        p, q = rim[i], rim[(i + 1) % 8]
        k = 0.9 + 0.1 * ((i * 5) % 3) / 2
        g.add([p, q, top], [(0, 1, 2)], "m_matte", np.clip(np.array([col * k, col * k, col * k * 1.12]), 0, 1))
        g.add([q, p, low], [(0, 1, 2)], "nosnow_under", col * 0.5)
        g.beam(low, ((p[0] + low[0]) / 2 + (p[0] - low[0]) * 0.47, (p[1] + low[1]) / 2 + (p[1] - low[1]) * 0.47, p[2] - 0.012), 0.014, 0.014, "m_zinc", GALV, up=Z)


def chair(g, x, y, rz, rng, col):
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    g.box((-0.2, -0.2, 0.43), (0.2, 0.2, 0.455), "m_alu", col)
    for (sx, sy) in ((-0.19, -0.19), (0.165, -0.19), (-0.19, 0.165), (0.165, 0.165)):
        g.box((sx, sy, 0.0), (sx + 0.025, sy + 0.025, 0.85 if sy > 0 else 0.43), "m_alu", col)
    g.box((-0.19, 0.17, 0.6), (0.19, 0.185, 0.83), "m_alu", col)
    g.pop()


def table_set(g, x, y, rng, n=2, col=None, z=0.0, r=0.33, a0=None, jit=18.0):
    """A bistro table and its chairs, left as people leave them. a0: the direction of the first chair (None = any)."""
    col = col or vg.tint(rng.choice(CHAIR), rng, 0.08, 0.02)
    g.push(vg.translate(x, y, z))
    g.lathe([(r, 0.715), (r, 0.74), (0.0, 0.74)], 12, "m_alu", tuple(min(1.0, v * 1.3) for v in col), cap_ends=False)
    g.tube([(0, 0, 0.02), (0, 0, 0.72)], 0.022, "m_zinc", GALV, segs=6)
    g.lathe([(0.2, 0.0), (0.2, 0.02), (0.0, 0.02)], 8, "m_zinc", GALV, cap_ends=False)
    a0 = rng.uniform(0, 360) if a0 is None else a0
    for i in range(n):
        a = math.radians(a0 + 360.0 * i / n + rng.uniform(-jit, jit))
        d = r + rng.uniform(0.22, 0.4)
        chair(g, d * math.cos(a), d * math.sin(a), math.degrees(a) - 90 + rng.uniform(-25, 25), rng, col)
    g.pop()


def airer(g, x, y, rz, rng, z=0.0):
    """A folding clothes airer with the wash on it."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    for yy in (-0.27, -0.09, 0.09, 0.27):
        g.beam((-0.7, yy, 0.95), (0.7, yy, 0.95), 0.012, 0.012, "m_zinc", GALV, up=Z)
    for sx in (-0.45, 0.45):
        g.beam((sx, -0.3, 0.0), (sx, 0.3, 0.95), 0.016, 0.016, "m_zinc", GALV, up=(1, 0, 0))
        g.beam((sx, 0.3, 0.0), (sx, -0.3, 0.95), 0.016, 0.016, "m_zinc", GALV, up=(1, 0, 0))
    xx = -0.66
    while xx < 0.5:
        w = rng.uniform(0.22, 0.5)
        yy = rng.choice((-0.27, -0.09, 0.09, 0.27))
        ln = rng.uniform(0.3, 0.7)
        c = vg.tint(rng.choice(CLOTH), rng, 0.08, 0.03)
        g.box((xx, yy - 0.012, 0.957 - ln), (xx + w, yy - 0.004, 0.962), "m_matte", c)
        g.box((xx, yy + 0.004, 0.957 - ln * rng.uniform(0.5, 1.0)), (xx + w, yy + 0.012, 0.962), "m_matte", c)
        g.box((xx, yy - 0.012, 0.955), (xx + w, yy + 0.012, 0.966), "m_matte", c)
        xx += w + rng.uniform(0.03, 0.14)
    g.pop()


def bench(g, x, y, rz, rng, L=1.7):
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    for sx in (-L / 2 + 0.2, L / 2 - 0.32):
        g.box((sx, -0.2, 0.0), (sx + 0.12, 0.2, 0.42), "m_stone_concrete", (0.95, 0.95, 0.95), bevel=True)
    for yy in (-0.19, -0.06, 0.07):
        g.box((-L / 2, yy, 0.42), (L / 2, yy + 0.11, 0.465), "m_timber_clad", vg.tint((0.95, 0.95, 0.95), rng, 0.06, 0.02), uvrot=True, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
    g.pop()


def wheelie_bin(g, x, y, rz, rng, lid=None):
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    body = vg.tint((0.07, 0.075, 0.075), rng, 0.15, 0.0)
    g.hexa([(-0.24, -0.3, 0.05), (0.24, -0.3, 0.05), (0.24, 0.3, 0.05), (-0.24, 0.3, 0.05), (-0.29, -0.36, 1.0), (0.29, -0.36, 1.0), (0.29, 0.36, 1.0), (-0.29, 0.36, 1.0)], "m_matte", body)
    g.box((-0.31, -0.39, 1.0), (0.31, 0.4, 1.05), "m_matte", lid or rng.choice([mats.srgb("#3C5A3E"), mats.srgb("#3A4C6A"), mats.srgb("#5A5C5E"), mats.srgb("#7A5A2E")]))
    g.pop()


def solar_rows(g, rng, xa, xb, ys, z, tilt=12.0, gone=1, slot_gap=0.03):
    """Rows of panels on a flat roof, tilted to the south (-Y) on aluminium frames with concrete ballast. Each panel is ten by
    six cells of the photograph inside a 25 mm frame; one or two have been replaced (a blacker glass), and one is out."""
    ct, st = math.cos(math.radians(tilt)), math.sin(math.radians(tilt))
    u, v, n = np.array([1.70, 0.0, 0.0]), np.array([0.0, ct, st]) * 1.04, np.array([0.0, -st, ct])
    spots = [(i, y) for y in ys for i in range(int((xb - xa + slot_gap) / (1.70 + slot_gap)))]
    out = set(rng.sample(range(len(spots)), min(gone, len(spots))))
    newer = set(rng.sample(range(len(spots)), min(2, len(spots))))
    for k, (i, y) in enumerate(spots):
        p = np.array([xa + i * (1.70 + slot_gap), y, z + 0.16])
        # the frame under it: a ballast block at the front, two legs at the back
        g.box((p[0] + 0.25, y - 0.1, z), (p[0] + 1.45, y + 0.2, z + 0.1), "m_stone_concrete", (0.85, 0.85, 0.85))
        back = p + v
        for sx in (0.25, 1.45):
            g.beam((p[0] + sx, back[1], z), (p[0] + sx, back[1], back[2] - 0.03), 0.04, 0.04, "m_zinc", GALV, up=(1, 0, 0))
            g.beam((p[0] + sx, y, p[2] - 0.035), (p[0] + sx, back[1], back[2] - 0.035), 0.04, 0.03, "m_zinc", GALV, up=n)
        if k in out:
            continue
        b = p - n * 0.035
        g.hexa([b, b + u, b + u + v, b + v, p, p + u, p + u + v, p + v], "m_alu", vg.tint(ALU, rng, 0.04, 0.0))
        q = p + u * (0.025 / 1.70) + v * (0.025 / 1.04) + n * 0.0015
        uu, vv = u * (1.65 / 1.70), v * (0.99 / 1.04)
        c = (0.78, 0.8, 0.86) if k in newer else vg.tint((1.0, 1.0, 1.0), rng, 0.05, 0.0)
        g.quad(q, q + uu, q + uu + vv, q + vv, "m_solar", tuple(min(1.0, x) for x in c), uv=[(0, 0), (1.65, 0), (1.65, 0.99), (0, 0.99)])


def solar_on_slope(g, rng, origin, udir, vdir, nu, nv, gone=1):
    """Panels laid on a pitched roof: origin = the lower left corner of the field, udir along the eave, vdir up the slope."""
    u0, v0 = np.asarray(udir, np.float64), np.asarray(vdir, np.float64)
    u0, v0 = u0 / np.linalg.norm(u0), v0 / np.linalg.norm(v0)
    n = np.cross(u0, v0)
    out = set(rng.sample(range(nu * nv), min(gone, nu * nv)))
    for j in range(nv):
        for i in range(nu):
            p = np.asarray(origin, np.float64) + u0 * (i * 1.72) + v0 * (j * 1.06) + n * 0.09
            if (j * nu + i) in out:
                g.beam(p - n * 0.06, p + u0 * 1.7 - n * 0.06, 0.04, 0.04, "m_zinc", GALV, up=n)
                g.beam(p + v0 * 1.0 - n * 0.06, p + u0 * 1.7 + v0 * 1.0 - n * 0.06, 0.04, 0.04, "m_zinc", GALV, up=n)
                continue
            u, v = u0 * 1.70, v0 * 1.04
            b = p - n * 0.035
            g.hexa([b, b + u, b + u + v, b + v, p, p + u, p + u + v, p + v], "m_alu", vg.tint(ANTH, rng, 0.04, 0.0))
            q = p + u0 * 0.025 + v0 * 0.025 + n * 0.0015
            g.quad(q, q + u0 * 1.65, q + u0 * 1.65 + v0 * 0.99, q + v0 * 0.99, "m_solar", vg.tint((0.95, 0.95, 0.95), rng, 0.05, 0.0),
                   uv=[(0, 0), (1.65, 0), (1.65, 0.99), (0, 0.99)])


def flat_roof(g, rng, x0, y0, x1, y1, zd, zp, pt_w=0.3, sedum=True, gravel=0.5, coping=CAP, lining=(0.3, 0.31, 0.32)):
    """What is inside the parapet of a flat roof: the lining of the upstand, a coping that overhangs both ways (rain leaves
    it and streaks the wall), a margin of gravel, and the sedum mat, 7 cm up, in drifts of green, bronze and dry."""
    g.box((x0 + 0.04, y0 + 0.04, zd - 0.05), (x1 - 0.04, y0 + pt_w, zp - 0.005), "m_alu", lining, skip=("z0",))
    g.box((x0 + 0.04, y1 - pt_w, zd - 0.05), (x1 - 0.04, y1 - 0.04, zp - 0.005), "m_alu", lining, skip=("z0",))
    g.box((x0 + 0.04, y0 + pt_w, zd - 0.05), (x0 + pt_w, y1 - pt_w, zp - 0.005), "m_alu", lining, skip=("z0",))
    g.box((x1 - pt_w, y0 + pt_w, zd - 0.05), (x1 - 0.04, y1 - pt_w, zp - 0.005), "m_alu", lining, skip=("z0",))
    ring_xy(g, x0, y0, x1, y1, zp - 0.005, zp + 0.04, pt_w + 0.03, "m_alu", coping, out=0.035)
    ix0, iy0, ix1, iy1 = x0 + pt_w, y0 + pt_w, x1 - pt_w, y1 - pt_w
    grid(g, ix0, iy0, ix1, iy1, zd, "m_paving_gravel", rng, cell=2.5, var=0.08, base=(0.92, 0.92, 0.92))
    if sedum:
        grid(g, ix0 + gravel, iy0 + gravel, ix1 - gravel, iy1 - gravel, zd + 0.07, "m_sedum", rng, cell=1.2, var=0.14, base=(0.93, 0.93, 0.93), skirt=0.07, warm=0.5)
    return ix0, iy0, ix1, iy1


def balcony(g, sh, wall, s, z, w, d, rng, P, kind="bars", life=(), soffit=(0.42, 0.43, 0.44)):
    """A balcony hung on a galvanised frame: steel edge, larch deck, balustrade on three sides, and what people keep on it."""
    g.push(sh.frame(wall, s, z))
    c = vg.tint(GALV, rng, 0.05, 0.0)
    g.box((-w / 2, -d, -0.2), (w / 2, 0.0, -0.032), "m_zinc", c)
    g.box((-w / 2 + 0.025, -d + 0.025, -0.032), (w / 2 - 0.025, 0.0, 0.0), "m_timber_clad", vg.tint((0.9, 0.9, 0.9), rng, 0.06, 0.02), uvrot=True, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)), skip=("z0",))
    e = 0.03
    rail_run(g, (-w / 2 + e, -0.02, 0.0), (-w / 2 + e, -d + e, 0.0), rng, kind=kind, end_posts=(False, True))
    rail_run(g, (-w / 2 + e, -d + e, 0.0), (w / 2 - e, -d + e, 0.0), rng, kind=kind, end_posts=(False, False))
    rail_run(g, (w / 2 - e, -d + e, 0.0), (w / 2 - e, -0.02, 0.0), rng, kind=kind, end_posts=(True, False))
    for item in life:
        if item == "table":
            table_set(g, rng.uniform(-w * 0.2, w * 0.2), -d * 0.5, rng, n=2, r=0.3)
        elif item == "airer":
            airer(g, rng.choice((-1, 1)) * (w / 2 - 0.85), -d * 0.5, rng.uniform(-8, 8), rng)
        elif item == "trough":
            x = rng.uniform(-w / 2 + 0.2, w / 2 - 1.3)
            planter(g, P, rng, x, -d + 0.07, x + 1.1, -d + 0.33, h=0.34, kind=rng.choice(("steel", "timber")), plants=("grass_tuft_a",), step=0.4, scale=0.9)
        elif item == "box":       # a box hooked on the outside of the rail, the way window boxes are in 2050 as in 1905
            x = rng.uniform(-w / 2 + 0.2, w / 2 - 1.0)
            planter(g, P, rng, x, -d - 0.17, x + 0.8, -d - 0.005, h=0.17, kind="timber", z=0.72, plants=("grass_tuft_a",), step=0.4, scale=0.7)
        elif item == "pots":
            for _ in range(rng.randint(2, 3)):
                x, y = rng.uniform(-w / 2 + 0.25, w / 2 - 0.25), rng.uniform(-d + 0.25, -0.3)
                r = rng.uniform(0.13, 0.19)
                g.lathe([(r * 0.7, 0.0), (r, r * 1.7), (r * 0.9, r * 1.7), (r * 0.85, r * 1.55), (0.0, r * 1.55)], 8, "m_roof_clay_plain", vg.tint((1.0, 0.95, 0.9), rng, 0.08, 0.02), center=(x, y, 0.0))
                plant(g, P, "grass_tuft_b" if r > 0.18 else "grass_tuft_a", (x, y, r * 1.5), rng, 0.5 if r > 0.18 else 0.7)
        elif item == "parasol":
            parasol(g, rng.uniform(-w * 0.2, w * 0.2), -d * 0.55, 0.0, rng, r=1.05, up=rng.random() < 0.8)
        elif item == "rug":       # an outdoor rug, faded, a little crooked
            c = np.array(rng.choice(RUGS))
            rx, ry, a = rng.uniform(-w * 0.15, w * 0.15), -d * 0.5, math.radians(rng.uniform(-6, 6))
            hw, hd = rng.uniform(0.6, 0.85), rng.uniform(0.4, 0.55)
            pts = [(rx + ca * hw * sx - sa * hd * sy, ry + sa * hw * sx + ca * hd * sy, 0.006) for (sx, sy) in ((-1, -1), (1, -1), (1, 1), (-1, 1)) for ca, sa in ((math.cos(a), math.sin(a)),)]
            g.add(pts, [(0, 1, 2, 3)], "m_matte", np.array([c * 0.9, c, c * 1.05, c * 0.95]))
        elif item == "lounger":   # a folding deck chair with its canvas, turned to the sun
            lc = np.array(rng.choice(CANVAS))
            x = rng.choice((-1, 1)) * (w / 2 - 0.55)
            g.push(vg.translate(x, -d * 0.5, 0.0) @ vg.rot_z(rng.uniform(-20, 20)))
            for sx in (-0.28, 0.28):
                g.beam((sx, -0.55, 0.0), (sx, 0.35, 0.95), 0.03, 0.02, "m_timber_clad", (0.9, 0.9, 0.9), up=(1, 0, 0))
                g.beam((sx, 0.3, 0.0), (sx, -0.45, 0.45), 0.03, 0.02, "m_timber_clad", (0.9, 0.9, 0.9), up=(1, 0, 0))
            g.add([(-0.26, -0.5, 0.36), (0.26, -0.5, 0.36), (0.26, 0.28, 0.88), (-0.26, 0.28, 0.88)], [(0, 1, 2, 3)], "m_matte", lc)
            g.add([(-0.26, -0.5, 0.355), (0.26, -0.5, 0.355), (0.26, 0.28, 0.875), (-0.26, 0.28, 0.875)], [(3, 2, 1, 0)], "nosnow_under", lc * 0.6)
            g.pop()
        elif item == "bike":
            bike(g, rng.uniform(-w * 0.15, w * 0.15), -0.28, rng.uniform(-4, 4), rng, lean=-9.0)
        elif item == "screen":    # a privacy cloth tied inside the front rail, sun-bleached, sagging between its ties
            xa, xb = (-w / 2 + 0.08, rng.uniform(-0.2, w / 2 - 0.1)) if rng.random() < 0.5 else (rng.uniform(-w / 2 + 0.1, 0.2), w / 2 - 0.08)
            c = np.array(rng.choice(CANVAS)) * 0.95
            n = max(2, int((xb - xa) / 0.5))
            for i in range(n):
                a, b = xa + (xb - xa) * i / n, xa + (xb - xa) * (i + 1) / n
                top_a, top_b = 0.98 - 0.03 * (i % 2), 0.98 - 0.03 * ((i + 1) % 2)
                k = 0.93 + 0.07 * (i % 2)
                for yy, order in ((-d + 0.062, (0, 1, 2, 3)), (-d + 0.068, (3, 2, 1, 0))):
                    g.add([(a, yy, 0.12), (b, yy, 0.12), (b, yy, top_b), (a, yy, top_a)], [order], "m_matte", c * k)
    g.pop()


def downpipe(g, x, y, z_top, z_bottom=0.1, r=0.05, out=(0.0, -1.0)):
    """A zinc downpipe with a hopper head under the parapet outlet."""
    ox, oy = out
    cx, cy = x + ox * (r + 0.02), y + oy * (r + 0.02)
    g.box((cx - 0.09, cy - 0.09, z_top - 0.26), (cx + 0.09, cy + 0.09, z_top), "m_zinc", GALV)
    g.tube([(cx, cy, z_top - 0.26), (cx, cy, z_bottom + 0.14), (cx + ox * 0.05, cy + oy * 0.05, z_bottom)], r, "m_zinc", GALV, segs=8)


def vent(g, x, y, z, rng, h=0.6, r=0.07):
    """A soil stack or extract through the roof with its cowl."""
    g.tube([(x, y, z), (x, y, z + h)], r, "m_zinc", GALV, segs=8)
    g.lathe([(r + 0.06, h), (r + 0.06, h + 0.03), (0.0, h + 0.09)], 8, "m_zinc", GALV, center=(x, y, z), cap_ends=False)


def paving(g, rng, x0, y0, x1, y1, slot="m_paving", z=0.02, col=(0.95, 0.95, 0.95)):
    """A paved surface inside the footprint: a slab 2 cm above the ground, its edge buried."""
    g.box((x0, y0, -0.12), (x1, y1, z), slot, vg.tint(col, rng, 0.04, 0.01), skip=("z0",), uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))


def sign(g, sh, wall, s, z, slot, rng, size=0.62):
    """A projecting sign on a steel bracket: the photographed panel on both faces."""
    g.push(sh.frame(wall, s, z))
    g.beam((0, 0.0, size + 0.07), (0, -size - 0.16, size + 0.07), 0.03, 0.03, "m_zinc", GALV, up=Z)
    g.box((-0.015, -size - 0.12, 0.0), (0.015, -0.12, size), "m_alu", ANTH)
    for sx, order in ((-0.017, ((0, -0.12, 0), (0, -size - 0.12, 0), (0, -size - 0.12, size), (0, -0.12, size))), (0.017, ((0, -size - 0.12, 0), (0, -0.12, 0), (0, -0.12, size), (0, -size - 0.12, size)))):
        g.quad(*[(sx, p[1], p[2]) for p in order], slot, (1.0, 1.0, 1.0), uv=[(0, 0), (1, 0), (1, 1), (0, 1)])
    g.pop()


def awning(g, sh, wall, s, z, w, rng, col, reach=1.5, drop=0.55):
    """A folding-arm awning, out: sun-bleached acrylic cloth sagging a little between its arms, a valance at the front."""
    g.push(sh.frame(wall, s, z))
    col = np.array(col)
    g.box((-w / 2, -0.14, -0.02), (w / 2, 0.0, 0.12), "m_alu", ANTH)
    n = 6
    for i in range(n):
        xa, xb = -w / 2 + w * i / n, -w / 2 + w * (i + 1) / n
        sag_a, sag_b = 0.05 * math.sin(math.pi * i / n), 0.05 * math.sin(math.pi * (i + 1) / n)
        k = 0.92 + 0.08 * ((i * 7) % 3) / 2
        pts = [(xa, -0.1, 0.06), (xb, -0.1, 0.06), (xb, -reach, 0.06 - drop - sag_b), (xa, -reach, 0.06 - drop - sag_a)]
        g.add(pts, [(3, 2, 1, 0)], "m_matte", np.clip(np.array([col * k, col * k, col * k * 1.1, col * k * 1.1]), 0, 1))
        g.add(pts, [(0, 1, 2, 3)], "nosnow_under", col * 0.55)
        val = [(xa, -reach, 0.06 - drop - sag_a), (xb, -reach, 0.06 - drop - sag_b), (xb, -reach, -0.1 - drop - sag_b), (xa, -reach, -0.1 - drop - sag_a)]
        g.add(val, [(0, 1, 2, 3)], "m_matte", col * k)
        g.add([(x, y + 0.004, z) for (x, y, z) in val], [(3, 2, 1, 0)], "nosnow_under", col * 0.6)
    for sx in (-w / 2 + 0.15, w / 2 - 0.15):
        g.beam((sx, -0.1, 0.02), (sx - 0.5 * (1 if sx < 0 else -1), -reach * 0.55, 0.02 - drop * 0.5), 0.03, 0.04, "m_alu", ANTH, up=Z)
        g.beam((sx - 0.5 * (1 if sx < 0 else -1), -reach * 0.55, 0.02 - drop * 0.5), (sx, -reach + 0.03, 0.04 - drop), 0.03, 0.04, "m_alu", ANTH, up=Z)
    g.pop()


# ---------------------------------------------------------------- the flora area's plants, joined in
def merge_plants(ob, plants):
    """Joins the asked-for real plants (art/blender/flora exports: leaves as opaque geometry on foliage_ slots) into the
    building's mesh. Their colour attribute becomes the building's (RGB = the plant's own light and tint, A = sway)."""
    if not plants:
        return ob
    import bpy
    from mathutils import Matrix
    from weather import assets
    cache, made = {}, []
    for (kind, p, rz, sc) in plants:
        for mid in ([kind + "_wood", kind + "_foliage"] if kind.startswith("bush") else [kind]):
            if mid not in cache:
                path = os.path.join(assets.EXPORT, "nature", mid + ".glb")
                if not os.path.exists(path):
                    print("t2050: no plant", path)
                    cache[mid] = None
                    continue
                try:
                    src = assets.import_glb(path, name="_plant_src_" + mid)
                except Exception as e:  # noqa: BLE001
                    print("t2050: plant", mid, "did not import:", str(e)[-120:])
                    cache[mid] = None
                    continue
                _conform(src)
                for i, m in enumerate(src.data.materials):       # the importer makes foliage_grass.001 for every file: one material per slot name
                    base = m.name.split(".")[0]
                    canon = _MATS.setdefault(base, m)
                    try:
                        canon.name
                    except ReferenceError:
                        canon = _MATS[base] = m
                    if canon is not m:
                        src.data.materials[i] = canon
                    elif m.name != base:
                        m.name = base
                cache[mid] = src
            src = cache[mid]
            if src is None:
                continue
            dup = bpy.data.objects.new("_plant", src.data.copy())
            bpy.context.scene.collection.objects.link(dup)
            dup.matrix_world = Matrix.Translation(p) @ Matrix.Rotation(math.radians(rz), 4, "Z") @ Matrix.Scale(sc, 4)
            made.append(dup)
    if not made:
        return ob
    bpy.context.view_layer.update()
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    for o in made + [ob]:
        o.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.join()
    for src in cache.values():
        if src is not None:
            bpy.data.objects.remove(src, do_unlink=True)
    me = ob.data
    while len(me.uv_layers) > 1:
        me.uv_layers.remove(me.uv_layers[len(me.uv_layers) - 1])
    if "Color" in me.color_attributes:
        me.color_attributes.active_color = me.color_attributes["Color"]
    print(f"t2050: {len(plants)} plants joined into {ob.name}: {len(me.polygons)} faces")
    return ob


_MATS = {}


def _conform(ob):
    """An imported plant gets the layers a village mesh has: one UV layer "UVMap", one per-vertex float colour "Color"."""
    me = ob.data
    nv = len(me.vertices)
    rgba = np.ones((nv, 4), np.float32)
    if len(me.color_attributes):
        ca = me.color_attributes[0]
        buf = np.empty(len(ca.data) * 4, np.float32)
        ca.data.foreach_get("color", buf)
        buf = buf.reshape(-1, 4)
        if ca.domain == "CORNER":
            vi = np.empty(len(me.loops), np.int32)
            me.loops.foreach_get("vertex_index", vi)
            rgba[vi] = buf
        else:
            rgba = buf
        for name in [a.name for a in me.color_attributes]:
            me.color_attributes.remove(me.color_attributes[name])
    col = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
    col.data.foreach_set("color", np.ascontiguousarray(rgba, np.float32).ravel())
    while len(me.uv_layers) > 1:
        me.uv_layers.remove(me.uv_layers[len(me.uv_layers) - 1])
    if len(me.uv_layers):
        me.uv_layers[0].name = "UVMap"


# ================================================================ the apartment block
def build_apartments(seed=2050):
    """Five floors on 2 x 2 tiles: a brick ground floor on a concrete plinth, four floors of larch gone silver, two stacks of
    balconies to the street, a sedum roof with solar and the heat pumps, a concrete stair head. 22 people."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    x0, x1, y0, y1 = -7.3, 7.3, -4.9, 5.5
    zf, hg, hu, nu = 0.15, 3.2, 3.0, 4
    z1 = zf + hg
    zd = z1 + nu * hu + 0.12            # the roof deck
    zp = zd + 0.6                       # the top of the parapet
    sh = pt.Shell(x0, y0, x1, y1, -0.15, zp)
    LX, LY = x1 - x0, y1 - y0
    floors = [z1 + i * hu for i in range(nu)]
    bal_s, bal_w, bal_d = (2.45, LX - 2.45), 3.5, 1.55

    # ---- the street front
    opening(g, sh, 0, LX / 2, zf, 1.9, 2.5, rng, kind="glazed", mull=(0.5,), transom=0.84, sill=False, interior="none")
    for s in bal_s:
        opening(g, sh, 0, s, zf + 0.02, 2.3, 2.3, rng, mull=(0.5,), sill=False)
    for s in (4.6, LX - 4.6):
        opening(g, sh, 0, s, zf + 1.15, 0.9, 1.3, rng)
    for i, z in enumerate(floors):
        for s in bal_s:
            opening(g, sh, 0, s, z + 0.02, 2.3, 2.28, rng, mull=(0.5,), sill=False)
        a, b = (5.5, LX - 5.5) if i % 2 == 0 else (LX - 5.5, 5.5)
        opening(g, sh, 0, a, z + 0.9, 1.5, 1.5, rng, mull=(0.36,))
        opening(g, sh, 0, b, z + 0.02, 1.0, 2.28, rng, rail=True, sill=False)
    # ---- the sides: two windows a floor and a slim one where the bathrooms are
    for wall in (1, 3):
        for i, z in enumerate([zf] + floors):
            zz = z if i else zf
            opening(g, sh, wall, 2.5, zz + 0.9, 1.2, 1.5, rng, mull=(0.4,))
            opening(g, sh, wall, LY - 2.5, zz + 0.9, 1.2, 1.5, rng, mull=(0.6,))
            if i and (i + wall) % 2 == 0:
                opening(g, sh, wall, LY / 2 + 0.2, zz + 1.35, 0.6, 1.0, rng, interior="blind")
    opening(g, sh, 3, LY / 2, zf, 1.05, 2.25, rng, kind="door", leaf=mats.srgb("#4A4D50"), sill=False)       # the bicycle store
    # ---- the back: bedrooms, and the stair's tall lights between the floors
    for i, z in enumerate([zf] + floors):
        for s in (2.0, 5.0, LX - 5.0, LX - 2.0):
            opening(g, sh, 2, s, z + 0.9, 1.25, 1.5, rng, mull=(0.42,))
        opening(g, sh, 2, LX / 2, z + 0.72, 1.0, 1.95, rng, transom=0.5, interior="none")
    opening(g, sh, 2, LX - 3.5, zf, 1.0, 2.2, rng, kind="door", leaf=mats.srgb("#4A4D50"), sill=False)

    tones = [vg.tint((1.0, 0.98, 0.95), rng, 0.03, 0.008) for _ in range(nu + 1)]
    brick = vg.tint((1.0, 0.98, 0.96), rng, 0.02, 0.01)

    def mat(k, s, z):
        if z < 0.4:
            return ("m_stone_concrete", (0.92, 0.92, 0.92))
        if z < z1:
            return ("m_brick_red", brick)
        return ("m_timber_clad", tones[min(nu, int((z - z1) / hu))])

    sh.build(g, mat, zsplit=[0.4, z1] + floors[1:] + [zd], uvoff=(rng.uniform(0, 2.0), 0.0), cell=1.5)
    band(g, sh, 0.38, h=0.03, proud=0.03, slot="m_stone_concrete", col=(0.9, 0.9, 0.9))
    battens(g, sh, (0, 1, 2, 3), z1 + 0.03, zp - 0.02, rng)
    for z in [z1] + floors[1:]:
        band(g, sh, z - 0.03, h=0.045, proud=0.04)
    # a panel of boards that was replaced after a van backed into the corner: newer larch, not yet grey
    g.push(sh.frame(3, LY - 1.15, z1 + 0.02))
    g.box((-0.72, -0.014, 0.0), (0.72, 0.0, 2.6), "m_timber_new", (0.93, 0.9, 0.86), uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
    g.pop()

    # ---- balconies: two stacks on galvanised posts, each with its own household
    sets = [("rug", "table", "box", "screen"), ("airer", "pots", "lounger"), ("rug", "trough", "table", "parasol"), ("pots", "bike", "screen"), ("rug", "lounger", "trough"),
            ("airer", "box", "rug"), ("pots", "table", "parasol"), ("rug", "trough", "airer")]
    rng.shuffle(sets)
    for j, s in enumerate(bal_s):
        for i, z in enumerate(floors):
            balcony(g, sh, 0, s, z, bal_w, bal_d, rng, P, kind="bars", life=sets[(j * nu + i) % len(sets)])
        for sx in (-bal_w / 2 + 0.06, bal_w / 2 - 0.06):
            p = sh.point(0, s + sx, 0.0, bal_d - 0.06)
            g.beam((p[0], p[1], -0.1), (p[0], p[1], floors[-1] - 0.03), 0.1, 0.1, "m_zinc", vg.tint(GALV, rng, 0.04, 0.0), up=(1, 0, 0))
            g.box((p[0] - 0.16, p[1] - 0.16, -0.12), (p[0] + 0.16, p[1] + 0.16, 0.06), "m_stone_concrete", (0.9, 0.9, 0.9))
    # the entrance: a thin steel canopy, the letter boxes, the bell panel
    g.push(sh.frame(0, LX / 2, zf + 2.62))
    g.box((-1.35, -1.25, 0.0), (1.35, 0.0, 0.07), "m_zinc", GALV)
    for sx in (-1.3, 1.3):
        g.beam((sx, -1.2, 0.03), (sx, -0.02, 0.62), 0.016, 0.016, "m_zinc", GALV, up=(1, 0, 0))
    g.pop()
    g.push(sh.frame(0, LX / 2 - 1.5, zf + 0.95))
    g.box((-0.38, -0.09, 0.0), (0.38, 0.0, 0.62), "m_alu", vg.tint(ALU, rng, 0.03, 0.0), bevel=True)
    for r in range(3):
        for c in range(4):
            g.box((-0.36 + c * 0.18, -0.094, 0.03 + r * 0.2), (-0.2 + c * 0.18, -0.09, 0.2 + r * 0.2), "m_alu", ANTH)
    g.pop()
    g.anchor("door", (0.0, y0 - 0.4, zf))

    # ---- the roof
    ix0, iy0, ix1, iy1 = flat_roof(g, rng, x0, y0, x1, y1, zd, zp)
    cx0, cx1, cy0, cy1 = -1.7, 1.7, 1.6, iy1 - 0.25
    core = pt.Shell(cx0, cy0, cx1, cy1, zd - 0.02, zd + 2.45)
    opening(g, core, 3, (cy1 - cy0) / 2, zd + 0.12, 0.95, 2.05, rng, kind="door", leaf=mats.srgb("#55585A"), sill=False)
    core.build(g, ("m_stone_concrete", (0.97, 0.97, 0.97)), uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)), cell=1.6)
    green_top(g, rng, cx0, cy0, cx1, cy1, zd + 2.45)
    for (sx, sy) in ((-5.6, 4.3), (-3.7, 4.3)):
        roof_light(g, rng, sx, sy, zd + 0.07)
    tray(g, [(ix0 + 0.6, cy0 - 0.35, zd + 0.1), (cx0 - 0.05, cy0 - 0.35, zd + 0.1)])
    g.box((cx0 + 0.6, cy0 - 0.05, zd + 0.1), (cx0 + 1.1, cy0, zd + 2.2), "m_zinc", GALV)       # the cable going down into the core
    solar_rows(g, rng, ix0 + 0.75, ix1 - 0.7, (iy0 + 0.75, iy0 + 2.55, iy0 + 4.35), zd + 0.07, gone=1)
    solar_rows(g, rng, ix0 + 0.75, cx0 - 0.6, (cy0 + 0.6,), zd + 0.07, gone=0)
    heat_pump(g, cx1 + 1.3, cy0 + 1.0, 90.0, rng, big=True, z=zd + 0.05)
    heat_pump(g, cx1 + 1.3, cy0 + 2.4, 90.0, rng, big=True, z=zd + 0.05)
    for (x, y) in ((cx1 + 3.2, cy0 + 0.4), (cx1 + 3.9, cy0 + 2.9), (cx0 - 0.5, iy1 - 0.8)):
        vent(g, x, y, zd + 0.05, rng, h=rng.uniform(0.45, 0.8))
    g.box((cx1 + 2.6, iy1 - 1.5, zd + 0.05), (cx1 + 3.5, iy1 - 0.6, zd + 0.3), "m_alu", vg.tint(CASE, rng, 0.04, 0.0), bevel=True)       # the roof hatch
    # grass and weeds have seeded into the mat, as they do after fifteen summers
    for _ in range(4):
        x, y = rng.uniform(ix0 + 0.8, ix1 - 0.8), rng.uniform(iy0 + 0.6, iy1 - 0.6)
        if cx0 - 0.6 < x < cx1 + 2.2 and y > cy0 - 0.5:
            continue
        plant(g, P, "grass_tuft_a", (x, y, zd + 0.06), rng, 0.8)
    downpipe(g, x0, y1 - 0.6, zp - 0.5, out=(-1.0, 0.0))
    downpipe(g, x1, y1 - 0.6, zp - 0.5, out=(1.0, 0.0))

    # ---- the ground: path, terraces under the balconies, planters to the street, bicycles, the bins behind
    paving(g, rng, -1.5, -7.48, 1.5, y0, "m_paving")
    paving(g, rng, x0, y0 - 0.9, x1, y0, "m_paving_gravel", z=0.01, col=(0.9, 0.9, 0.9))
    for j, s in enumerate(bal_s):
        px = x0 + s
        paving(g, rng, px - bal_w / 2, y0 - bal_d, px + bal_w / 2, y0, "m_timber_clad", z=0.05, col=(0.88, 0.88, 0.88))
        table_set(g, px + rng.uniform(-0.5, 0.5), y0 - 0.85, rng, n=2, z=0.05)
    planter(g, P, rng, x0 + 0.35, -7.15, -1.9, -6.65, h=0.55, kind="steel", plants=("grass_tuft_a", "grass_tuft_a", "grass_tuft_b"), step=0.6)
    planter(g, P, rng, 4.6, -7.15, x1 - 0.35, -6.65, h=0.55, kind="steel", plants=("grass_tuft_a", "grass_tuft_b", "grass_tuft_a"), step=0.6)
    for i in range(3):
        bike_stand(g, 2.15 + i * 0.75, -6.3, 90.0)
    bike(g, 2.32, -6.25, 90.0 + rng.uniform(-4, 4), rng, lean=6.0)
    bike(g, 3.02, -6.4, -90.0 + rng.uniform(-4, 4), rng, lean=5.0, crate=True)
    bike(g, 3.86, -6.2, 90.0 + rng.uniform(-5, 5), rng, lean=-6.0)
    bench(g, -2.6, y0 - 0.45, 0.0, rng, L=1.5)
    # behind: the bin store of larch slats, a heat pump for the ground-floor flats, nettles in the corner nobody mows
    bx0, bx1, by0, by1 = 3.2, 6.4, y1 + 0.55, y1 + 1.5
    paving(g, rng, x0, y1, x1, y1 + 1.9, "m_paving_gravel", z=0.01, col=(0.88, 0.88, 0.88))
    for i, c in enumerate((mats.srgb("#3C5A3E"), mats.srgb("#3A4C6A"), mats.srgb("#5A5C5E"), mats.srgb("#7A5A2E"))):
        wheelie_bin(g, bx0 + 0.45 + i * 0.75, (by0 + by1) / 2, 180.0 + rng.uniform(-6, 6), rng, lid=c)
    rail_run(g, (bx0, by1 + 0.1, 0.0), (bx1, by1 + 0.1, 0.0), rng, h=1.35, kind="slats")
    rail_run(g, (bx0, by0 - 0.35, 0.0), (bx0, by1 + 0.1, 0.0), rng, h=1.35, kind="slats")
    heat_pump(g, -6.4, y1 + 0.35, 180.0, rng)
    heat_pump(g, -5.25, y1 + 0.35, 180.0, rng)
    plant(g, P, "flowers_patch_b", (x0 + 1.0, y1 + 1.0, 0.0), rng, 0.65)
    plant(g, P, "grass_tuft_b", (x1 - 0.7, y1 + 1.2, 0.0), rng, 0.75)
    bike(g, -1.4, y1 + 0.32, 4.0, rng, lean=9.0)
    return {"main": g, "plants": P, "age": 0.5}


# ---------------------------------------------------------------- more parts: shop fronts, the market, roof terraces
def fascia(g, sh, wall, sa, sb, z0, z1, col, rng, proud=0.035, patch=None):
    """A painted fascia board over a shop front (no lettering: the sign hangs beside it). patch: (sa, sb) repainted later."""
    g.push(sh.frame(wall, 0.0, z0))
    c = vg.tint(col, rng, 0.05, 0.02)
    g.box((sa, -proud, 0.0), (sb, 0.0, z1 - z0), "m_paint", c)
    g.box((sa - 0.02, -proud - 0.03, z1 - z0), (sb + 0.02, 0.0, z1 - z0 + 0.03), "m_alu", ALU)
    if patch:
        g.box((patch[0], -proud - 0.006, 0.0), (patch[1], -proud, z1 - z0), "m_paint", tuple(min(1.0, v * 1.25) for v in col))
    g.pop()


def a_board(g, x, y, rz, rng):
    """A pavement board outside a cafe: two leaning panels, blank and chalk-smeared."""
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    c = vg.tint((0.09, 0.1, 0.095), rng, 0.2, 0.0)
    g.hexa([(-0.28, -0.25, 0.0), (0.28, -0.25, 0.0), (0.28, -0.22, 0.0), (-0.28, -0.22, 0.0), (-0.28, -0.035, 0.92), (0.28, -0.035, 0.92), (0.28, -0.01, 0.92), (-0.28, -0.01, 0.92)], "m_paint", c)
    g.hexa([(-0.28, 0.22, 0.0), (0.28, 0.22, 0.0), (0.28, 0.25, 0.0), (-0.28, 0.25, 0.0), (-0.28, 0.01, 0.92), (0.28, 0.01, 0.92), (0.28, 0.035, 0.92), (-0.28, 0.035, 0.92)], "m_paint", c)
    g.pop()


def stall_table(g, x, y, rz, rng, w=2.0, crates=3, tilt=14.0):
    """A trestle table with crates of produce tipped toward the customer (-Y)."""
    import more
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    g.box((-w / 2, -0.38, 0.74), (w / 2, 0.38, 0.775), "m_timber_clad", vg.tint((0.95, 0.95, 0.95), rng, 0.05, 0.02), uvrot=True)
    for sx in (-w / 2 + 0.15, w / 2 - 0.15):
        g.beam((sx, -0.34, 0.0), (sx, 0.3, 0.74), 0.03, 0.03, "m_zinc", GALV, up=(1, 0, 0))
        g.beam((sx, 0.34, 0.0), (sx, -0.3, 0.74), 0.03, 0.03, "m_zinc", GALV, up=(1, 0, 0))
    kinds = list(more.PRODUCE)
    for i in range(crates):
        cx = -w / 2 + (i + 0.5) * w / crates
        more.crate(g, cx, 0.02, 0.8, rng, rng.choice(kinds), tilt=tilt, rz=rng.uniform(-5, 5))
    g.pop()


def room(g, x0, y0, x1, y1, z0, z1, wall=(0.2, 0.17, 0.13), ceil=(0.12, 0.1, 0.08), floor=("m_stone_concrete", (0.8, 0.8, 0.8)), walls=("y1", "x0", "x1")):
    """The inside of a hall seen through an open door: floor, the far wall, the side walls and the ceiling, facing inward."""
    g.quad((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), floor[0], floor[1])
    g.quad((x0, y1, z1), (x1, y1, z1), (x1, y0, z1), (x0, y0, z1), "nosnow_interior", ceil)
    if "y1" in walls:
        g.quad((x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1), "nosnow_interior", wall)
    if "x0" in walls:
        g.quad((x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1), "nosnow_interior", wall)
    if "x1" in walls:
        g.quad((x1, y1, z0), (x1, y0, z0), (x1, y0, z1), (x1, y1, z1), "nosnow_interior", wall)


def deck(g, rng, x0, y0, x1, y1, z, along_x=True):
    """Larch decking on a roof terrace or a ground terrace: a 4 cm layer of boards."""
    g.box((x0, y0, z), (x1, y1, z + 0.04), "m_timber_clad", vg.tint((0.9, 0.9, 0.9), rng, 0.05, 0.02), skip=("z0",), uvrot=along_x, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))


def stair_head(g, rng, x0, y0, x1, y1, z, h=2.3, door_wall=0, slot="m_stone_concrete", tint=(0.97, 0.97, 0.97)):
    """The box a stair comes up in on a roof terrace: a door, a flat top with a coping."""
    sh = pt.Shell(x0, y0, x1, y1, z - 0.02, z + h)
    L = sh.wall_len(door_wall)
    opening(g, sh, door_wall, L / 2, z + 0.08, 0.92, 2.02, rng, kind="door", leaf=mats.srgb("#55585A"), sill=False)
    sh.build(g, (slot, tint), uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)), cell=1.6)
    green_top(g, rng, x0, y0, x1, y1, z + h)
    return sh


def green_top(g, rng, x0, y0, x1, y1, z):
    """The flat top of a stair head or plant box: a coping round a sedum mat, a weed or two."""
    ring_xy(g, x0, y0, x1, y1, z, z + 0.12, 0.08, "m_alu", CAP, out=0.04)
    grid(g, x0 + 0.08, y0 + 0.08, x1 - 0.08, y1 - 0.08, z + 0.07, "m_sedum", rng, cell=0.9, var=0.14, base=(0.93, 0.93, 0.93), warm=0.5)
    g.quad((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), "m_alu", CAP)


def roof_light(g, rng, x, y, z, w=0.95, d=0.95):
    """A flat roof light: an insulated upstand, an aluminium frame and one sheet of glass, dust and a leaf or two on it."""
    g.box((x - w / 2, y - d / 2, z), (x + w / 2, y + d / 2, z + 0.28), "m_alu", vg.tint(CAP, rng, 0.05, 0.0))
    ring_xy(g, x - w / 2, y - d / 2, x + w / 2, y + d / 2, z + 0.28, z + 0.33, 0.06, "m_alu", ANTH, out=0.02)
    g.quad((x - w / 2 + 0.06, y - d / 2 + 0.06, z + 0.32), (x + w / 2 - 0.06, y - d / 2 + 0.06, z + 0.32), (x + w / 2 - 0.06, y + d / 2 - 0.06, z + 0.32), (x - w / 2 + 0.06, y + d / 2 - 0.06, z + 0.32), "glass_window")
    g.quad((x - w / 2 + 0.06, y - d / 2 + 0.06, z + 0.29), (x - w / 2 + 0.06, y + d / 2 - 0.06, z + 0.29), (x + w / 2 - 0.06, y + d / 2 - 0.06, z + 0.29), (x + w / 2 - 0.06, y - d / 2 + 0.06, z + 0.29), "nosnow_interior", (0.35, 0.33, 0.3))


def tray(g, path):
    """A galvanised cable tray on little feet across a flat roof."""
    for a, b in zip(path[:-1], path[1:]):
        g.beam(a, b, 0.15, 0.05, "m_zinc", GALV, up=Z)
        a_, b_ = np.asarray(a), np.asarray(b)
        n = max(1, int(np.linalg.norm(b_ - a_) / 1.2))
        for i in range(n + 1):
            p = a_ + (b_ - a_) * i / n
            g.box((p[0] - 0.06, p[1] - 0.1, p[2] - 0.1), (p[0] + 0.06, p[1] + 0.1, p[2] - 0.025), "m_matte", (0.06, 0.06, 0.06))


def pergola(g, rng, x0, y0, x1, y1, z, h=2.25):
    """A pergola of larch posts and joists gone grey, for shade on a roof terrace."""
    c = (0.95, 0.95, 0.95)
    for (x, y) in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
        g.beam((x, y, z), (x, y, z + h), 0.09, 0.09, "m_timber_clad", vg.tint(c, rng, 0.06, 0.02), up=(1, 0, 0))
    for y in (y0, y1):
        g.beam((x0 - 0.25, y, z + h + 0.07), (x1 + 0.25, y, z + h + 0.07), 0.07, 0.14, "m_timber_clad", vg.tint(c, rng, 0.06, 0.02), up=Z)
    n = max(3, int((x1 - x0) / 0.55))
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n
        g.beam((x, y0 - 0.3, z + h + 0.2), (x, y1 + 0.3, z + h + 0.2), 0.045, 0.12, "m_timber_clad", vg.tint(c, rng, 0.08, 0.02), up=Z)


def window_box(g, P, sh, wall, s, z, w, rng):
    """A larch box on brackets under a window, with what the household grows in it."""
    g.push(sh.frame(wall, s, z))
    planter(g, P, rng, -w / 2, -0.24, w / 2, -0.05, h=0.18, kind="timber", z=-0.22, plants=("grass_tuft_a",), step=0.38, scale=0.7)
    g.pop()


# ================================================================ the corner building: cafe and shop under three floors of flats
def build_corner(seed=2051):
    """2 x 1 tiles on a street corner (the side street is to the west, -X): a fair-faced concrete ground floor with a cafe at
    the corner and a shop beside it, two floors of buff brick, a set-back top floor in larch behind a roof terrace. 12 people."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    x0, x1, y0, y1 = -6.2, 7.4, -2.2, 3.25
    zf, hg, hu = 0.1, 3.7, 3.0
    z1 = zf + hg
    z2, z3 = z1 + hu, z1 + 2 * hu           # z3: the terrace
    zpa = z3 + 1.08
    sh = pt.Shell(x0, y0, x1, y1, -0.15, zpa)
    LX, LY = x1 - x0, y1 - y0
    GREEN, RED = mats.srgb("#3E5A4A"), mats.srgb("#8A4B3A")
    zs = zf + 0.42
    # ---- ground floor
    opening(g, sh, 0, 2.25, zs, 3.5, 2.6, rng, mull=(0.34, 0.67), transom=0.8, interior="none")
    opening(g, sh, 0, 5.05, zf, 1.1, 3.02, rng, kind="glazed", transom=0.76, sill=False, interior="none")
    opening(g, sh, 0, 6.8, zf, 0.98, 2.3, rng, kind="door", leaf=mats.srgb("#3A3D40"), sill=False)
    opening(g, sh, 0, 8.45, zf, 1.1, 3.02, rng, kind="glazed", transom=0.76, sill=False, interior="none")
    opening(g, sh, 0, 11.3, zs, 3.6, 2.6, rng, mull=(0.5,), transom=0.8, interior="none")
    opening(g, sh, 3, 3.35, zs, 3.5, 2.6, rng, mull=(0.33, 0.66), transom=0.8, interior="none")
    opening(g, sh, 3, 0.75, zf, 0.9, 2.2, rng, kind="door", leaf=mats.srgb("#4A4D50"), sill=False)
    opening(g, sh, 2, 2.0, zf, 0.95, 2.2, rng, kind="door", leaf=mats.srgb("#4A4D50"), sill=False)
    opening(g, sh, 2, 6.8, zf, 0.95, 2.2, rng, kind="door", leaf=mats.srgb("#4A4D50"), sill=False)
    for s in (4.6, 9.2, 11.6):
        opening(g, sh, 2, s, zf + 1.9, 1.2, 0.9, rng, interior="blind")
    # what stands inside the glass: counters and shelves, dim
    for (cx, w, col) in ((x0 + 2.25, 2.6, (0.16, 0.12, 0.09)), (x0 + 11.3, 2.8, (0.2, 0.17, 0.12))):
        g.box((cx - w / 2, y0 + 0.75, zf), (cx + w / 2, y0 + 1.2, zf + 1.05), "nosnow_interior", col)
        g.box((cx - w / 2 + 0.1, y0 + 0.8, zf + 1.05), (cx + w / 2 - 0.2, y0 + 1.1, zf + 1.3), "nosnow_interior", (0.3, 0.26, 0.2))
    # ---- two floors of flats
    for i, z in enumerate((z1, z2)):
        fr = (1.6, 12.0) if i == 0 else (4.4, 9.2)
        for s in (1.6, 4.4, 9.2, 12.0):
            if s in fr:
                opening(g, sh, 0, s, z + 0.04, 1.1, 2.25, rng, rail=True, sill=False)
            else:
                opening(g, sh, 0, s, z + 0.9, 1.4, 1.5, rng, mull=(0.38,))
                if rng.random() < 0.75:
                    window_box(g, P, sh, 0, s, z + 0.9, 1.3, rng)
        opening(g, sh, 0, 6.8, z + 1.0, 0.7, 1.4, rng, interior="blind")
        opening(g, sh, 3, 1.5, z + 0.9, 1.2, 1.5, rng, mull=(0.4,))
        if i == 0:
            opening(g, sh, 3, 4.0, z + 0.04, 1.1, 2.25, rng, rail=True, sill=False)
        else:
            opening(g, sh, 3, 4.0, z + 0.04, 1.6, 2.25, rng, mull=(0.5,), sill=False)
            balcony(g, sh, 3, 4.0, z, 2.4, 1.05, rng, P, kind="bars", life=("pots", "table"))
        for s in (1.5, 4.2, 9.4, 12.1):
            opening(g, sh, 2, s, z + 0.9, 1.25, 1.5, rng, mull=(0.42,))
        opening(g, sh, 2, 6.8, z + 0.72, 0.9, 1.9, rng, transom=0.5, interior="none")
        opening(g, sh, 1, 2.8, z + 1.0, 1.0, 1.3, rng)
    brick = vg.tint((1.0, 0.99, 0.97), rng, 0.02, 0.01)

    def mat(k, s, z):
        return ("m_stone_concrete", (0.97, 0.97, 0.97)) if z < z1 else ("m_brick_buff", brick)

    sh.build(g, mat, zsplit=[z1, z2, z3], uvoff=(rng.uniform(0, 2.0), 0.0), cell=1.5)
    band(g, sh, z1 - 0.1, h=0.12, proud=0.045, slot="m_stone_concrete", col=(0.93, 0.93, 0.93))
    band(g, sh, z3 - 0.02, h=0.045, proud=0.035)
    # ---- fascias, signs, awnings: the cafe's faded green wraps the corner, the shop's red has one length repainted
    fz0, fz1 = zf + 3.1, zf + 3.5
    fascia(g, sh, 0, 0.25, 5.75, fz0, fz1, GREEN, rng)
    fascia(g, sh, 3, 1.45, LY - 0.25, fz0, fz1, GREEN, rng)
    fascia(g, sh, 0, 7.75, LX - 0.25, fz0, fz1, RED, rng, patch=(10.4, 12.2))
    sign(g, sh, 0, 0.34, z1 + 0.25, "m_sign_cafe", rng)
    sign(g, sh, 0, LX - 0.34, z1 + 0.25, "m_sign_shop", rng)
    awning(g, sh, 0, 2.25, zf + 3.06, 3.7, rng, mats.srgb("#B9B49E"), reach=1.15, drop=0.4)
    awning(g, sh, 3, 3.35, zf + 3.06, 3.7, rng, mats.srgb("#B9B49E"), reach=1.15, drop=0.4)
    awning(g, sh, 0, 11.3, zf + 3.06, 3.8, rng, mats.srgb("#A8665A"), reach=1.15, drop=0.4)
    g.anchor("door", (x0 + 6.8, y0 - 0.3, zf))
    g.anchor("door_b", (x0 + 5.05, y0 - 0.3, zf))
    # ---- the pavement terrace: flags, cafe tables on two sides, the shop's crates, bicycles
    paving(g, rng, -7.45, -3.45, x1, y0, "m_paving")
    paving(g, rng, -7.45, y0, x0, y1, "m_paving")
    cc = vg.tint(rng.choice(CHAIR), rng, 0.05, 0.02)
    table_set(g, -6.83, 1.25, rng, n=2, col=cc, r=0.3, a0=90.0, jit=7.0)
    table_set(g, -6.83, -0.75, rng, n=2, col=cc, r=0.3, a0=90.0, jit=7.0)
    table_set(g, x0 + 1.3, -2.88, rng, n=2, col=cc, r=0.3, a0=0.0, jit=7.0)
    table_set(g, x0 + 3.3, -2.9, rng, n=2, col=cc, r=0.3, a0=0.0, jit=7.0)
    a_board(g, x0 + 4.6, -2.95, rng.uniform(-12, 12), rng)
    planter(g, P, rng, -7.25, -3.4, -6.6, -2.85, h=0.6, kind="steel", plants=("grass_tuft_a",), step=0.32)
    wheelie_bin(g, -6.85, 3.0, 90.0, rng)
    stall_table(g, x0 + 11.3, -2.75, 0.0, rng, w=2.4, crates=4)
    bike_stand(g, 6.55, -2.85, 0.0)
    bike(g, 6.5, -2.72, rng.uniform(-3, 3), rng, lean=-7.0)
    bike(g, 6.45, -3.0, 180.0 + rng.uniform(-3, 3), rng, lean=7.0, crate=True)
    bike(g, x0 + 7.55, y0 - 0.3, rng.uniform(-3, 3), rng, lean=10.0)
    # ---- the terrace level and the set-back top floor
    flat_roof(g, rng, x0, y0, x1, y1, z3 + 0.1, zpa, sedum=False)
    bx0, bx1, by0, by1 = x0 + 1.5, x1 - 0.36, y0 + 1.55, y1 - 0.36
    zb0, zbd, zbp = z3 + 0.08, z3 + 2.95, z3 + 3.32
    shb = pt.Shell(bx0, by0, bx1, by1, zb0, zbp)
    LB = bx1 - bx0
    for s in (2.0, LB / 2, LB - 2.0):
        opening(g, shb, 0, s, zb0 + 0.08, 2.0, 2.22, rng, mull=(0.5,), sill=False)
        opening(g, shb, 2, s, zb0 + 1.0, 1.2, 1.35, rng, mull=(0.42,))
    opening(g, shb, 3, (by1 - by0) / 2, zb0 + 0.08, 1.5, 2.22, rng, mull=(0.5,), sill=False)
    shb.build(g, ("m_timber_clad", vg.tint((1.0, 0.98, 0.95), rng, 0.03, 0.01)), uvoff=(rng.uniform(0, 2.0), 0.0), cell=1.5)
    battens(g, shb, (0, 1, 2, 3), zb0 + 0.05, zbp - 0.02, rng)
    rx0, ry0, rx1, ry1 = flat_roof(g, rng, bx0, by0, bx1, by1, zbd, zbp, gravel=0.35)
    solar_rows(g, rng, rx0 + 0.55, rx1 - 3.0, (ry0 + 0.5, ry0 + 1.95), zbd + 0.07, gone=1)
    heat_pump(g, rx1 - 1.4, ry0 + 0.9, 90.0, rng, big=True, z=zbd + 0.05)
    heat_pump(g, rx1 - 1.4, ry0 + 2.3, 90.0, rng, z=zbd + 0.05)
    vent(g, rx1 - 2.5, ry1 - 0.45, zbd + 0.05, rng)
    vent(g, rx0 + 0.4, ry1 - 0.4, zbd + 0.05, rng, h=0.5)
    for _ in range(3):
        plant(g, P, "grass_tuft_a", (rng.uniform(rx0 + 0.6, rx1 - 3.2), rng.uniform(ry1 - 0.8, ry1 - 0.4), zbd + 0.06), rng, 0.8)
    # the roof terrace in front of it and round the west end: deck, planters, the households' things
    zt = z3 + 0.1
    deck(g, rng, x0 + 0.32, y0 + 0.32, x1 - 0.32, by0, zt)
    deck(g, rng, x0 + 0.32, by0, bx0, y1 - 0.32, zt, along_x=False)
    planter(g, P, rng, x0 + 0.4, y0 + 0.36, x0 + 1.4, y0 + 1.0, h=0.55, kind="steel", z=zt + 0.04, plants=("grass_tuft_b", "flowers_patch_a"), step=0.45)
    planter(g, P, rng, x0 + 3.0, y0 + 0.36, x0 + 5.6, y0 + 0.72, h=0.45, kind="timber", z=zt + 0.04, plants=("grass_tuft_a", "flowers_patch_a", "grass_tuft_a"), step=0.62)
    planter(g, P, rng, x0 + 8.3, y0 + 0.36, x0 + 10.9, y0 + 0.72, h=0.45, kind="timber", z=zt + 0.04, plants=("grass_tuft_a", "grass_tuft_b", "grass_tuft_a"), step=0.62)
    table_set(g, x0 + 0.95, 1.2, rng, n=3, z=zt + 0.04, r=0.33)
    parasol(g, x0 + 0.95, 2.15, zt + 0.04, rng, r=1.05, up=True)
    airer(g, x0 + 7.0, y0 + 0.95, rng.uniform(-6, 6), rng, z=zt + 0.04)
    table_set(g, x0 + 12.3, y0 + 0.95, rng, n=2, z=zt + 0.04, r=0.3, a0=0.0, jit=10.0)
    downpipe(g, x0 + 1.0, y1, zpa - 0.45, out=(0.0, 1.0))
    downpipe(g, x1 - 1.0, y1, zpa - 0.45, out=(0.0, 1.0))
    return {"main": g, "plants": P, "age": 0.48}


# ================================================================ the terrace of three narrow town houses
def build_terrace(seed=2052):
    """2 x 1 tiles: three houses of five metres, each built by its own family's architect: buff brick, larch, red brick; three
    floors, and on top two roof terraces and a sedum roof with solar. 9 people."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    y0, y1 = -2.6, 3.3
    zf = 0.3
    houses = [dict(x0=-7.5, x1=-2.5, wall="m_brick_buff", h=(2.9, 2.8, 2.8), par=1.02, roof="terrace"),
              dict(x0=-2.5, x1=2.5, wall="m_timber_clad", h=(2.9, 2.8, 2.75), par=0.42, roof="green"),
              dict(x0=2.5, x1=7.5, wall="m_brick_red", h=(3.0, 2.9, 2.9), par=1.05, roof="pergola")]
    LY = y1 - y0
    for k, H in enumerate(houses):
        xa, xb = H["x0"], H["x1"]
        za = zf + H["h"][0]
        zb = za + H["h"][1]
        zd = zb + H["h"][2] + 0.12
        zp = zd + H["par"]
        sh = pt.Shell(xa, y0, xb, y1, -0.15, zp)
        dcol = vg.tint(DOORS[(k * 2 + 1) % len(DOORS)], rng, 0.05, 0.02)
        if k == 0:
            opening(g, sh, 0, 1.05, zf, 1.0, 2.3, rng, kind="door", leaf=dcol, sill=False)
            opening(g, sh, 0, 3.4, zf + 0.6, 2.2, 1.75, rng, mull=(0.5,))
            opening(g, sh, 0, 2.5, za + 0.8, 3.2, 1.6, rng, mull=(0.33, 0.66))
            for s in (1.3, 3.7):
                opening(g, sh, 0, s, zb + 0.9, 1.1, 1.5, rng)
            window_box(g, P, sh, 0, 3.7, zb + 0.9, 1.0, rng)
        elif k == 1:
            opening(g, sh, 0, 3.95, zf, 1.0, 2.3, rng, kind="door", leaf=dcol, sill=False)
            opening(g, sh, 0, 1.65, zf + 0.5, 2.2, 1.9, rng, mull=(0.5,))
            for s in (1.3, 3.7):
                opening(g, sh, 0, s, za + 0.04, 1.1, 2.25, rng, rail=True, sill=False)
            opening(g, sh, 0, 2.5, zb + 0.9, 2.6, 1.5, rng, mull=(0.3, 0.7))
            window_box(g, P, sh, 0, 2.5, zb + 0.9, 2.2, rng)
        else:
            opening(g, sh, 0, 1.05, zf, 1.0, 2.3, rng, kind="door", leaf=dcol, sill=False)
            opening(g, sh, 0, 3.45, zf + 0.6, 2.0, 1.8, rng, mull=(0.5,))
            opening(g, sh, 0, 1.4, za + 0.9, 1.2, 1.5, rng, mull=(0.4,))
            opening(g, sh, 0, 3.6, za + 0.04, 1.1, 2.25, rng, rail=True, sill=False)
            opening(g, sh, 0, 1.4, zb + 0.04, 1.1, 2.25, rng, rail=True, sill=False)
            opening(g, sh, 0, 3.6, zb + 0.9, 1.2, 1.5, rng, mull=(0.6,))
            window_box(g, P, sh, 0, 1.4, za + 0.9, 1.1, rng)
        # the garden side
        opening(g, sh, 2, 1.6, zf + 0.02, 1.7, 2.25, rng, mull=(0.5,), sill=False)
        opening(g, sh, 2, 3.8, zf + 0.9, 1.1, 1.4, rng)
        for z in (za, zb):
            opening(g, sh, 2, 1.4, z + 0.9, 1.2, 1.5, rng, mull=(0.4,))
            opening(g, sh, 2, 3.6, z + 0.9, 1.2, 1.5, rng, mull=(0.6,))
        tone = vg.tint((1.0, 0.98, 0.95) if H["wall"] == "m_timber_clad" else (1.0, 0.99, 0.97), rng, 0.03, 0.01)

        def mat(kk, s, z, slot=H["wall"], tone=tone):
            return ("m_stone_concrete", (0.92, 0.92, 0.92)) if z < 0.32 else (slot, tone)

        sh.build(g, mat, walls=(0, 2) if k == 1 else (0, 1, 2, 3), zsplit=[0.32, za, zb, zd], uvoff=(rng.uniform(0, 2.0), 0.0), cell=1.5)
        if H["wall"] == "m_timber_clad":
            battens(g, sh, (0, 2), 0.34, zp - 0.02, rng)
            for z in (za, zb):
                band(g, sh, z - 0.03, h=0.045, proud=0.04, walls=(0, 2))
        # the step up to the door
        ds = 3.95 if k == 1 else 1.05
        g.box((xa + ds - 0.65, y0 - 0.45, -0.1), (xa + ds + 0.65, y0, zf - 0.02), "m_stone_concrete", (0.93, 0.93, 0.93), bevel=True)
        g.box((xa + ds - 0.65, y0 - 0.75, -0.1), (xa + ds + 0.65, y0 - 0.45, zf - 0.16), "m_stone_concrete", (0.93, 0.93, 0.93), bevel=True)
        if k == 0:
            g.anchor("door", (xa + ds, y0 - 0.8, 0.0))
        # the strip in front: a planter under the big window, a pot by the door, the bicycle
        ws = 3.4 if k != 1 else 1.65
        planter(g, P, rng, xa + ws - 1.05, y0 - 0.5, xa + ws + 1.05, y0 - 0.12, h=0.5, kind=("timber", "steel", "concrete")[k], plants=("grass_tuft_a", "grass_tuft_a", "flowers_patch_a", "grass_tuft_b"), step=0.55)
        if k != 1:
            bike(g, xa + ws + rng.uniform(-0.2, 0.2), y0 - 0.62, rng.uniform(-3, 3) + (180 if k else 0), rng, lean=(8.0 if k else -8.0), crate=(k == 2))
        # the roof
        ix0, iy0, ix1, iy1 = flat_roof(g, rng, xa, y0, xb, y1, zd, zp, sedum=(H["roof"] == "green"), gravel=0.35)
        if H["roof"] == "green":
            solar_rows(g, rng, ix0 + 0.4, ix1 - 0.3, (iy0 + 0.6, iy0 + 2.3, iy0 + 4.0), zd + 0.07, gone=0)
            heat_pump(g, ix1 - 0.75, iy1 - 0.45, 180.0, rng, z=zd + 0.05)
            vent(g, ix0 + 0.5, iy1 - 0.4, zd + 0.05, rng)
            plant(g, P, "grass_tuft_b", (ix0 + 1.6, iy1 - 0.6, zd + 0.06), rng, 0.7)
        else:
            deck(g, rng, ix0, iy0, ix1, iy1, zd, along_x=(k == 0))
            zt = zd + 0.04
            left = (k == 0)
            sx0, sx1 = (ix0, ix0 + 2.1) if left else (ix1 - 2.1, ix1)
            stair_head(g, rng, sx0, iy1 - 2.5, sx1, iy1, zt, h=2.3, door_wall=0, slot="m_timber_clad" if k == 0 else "m_stone_concrete")
            hx = ix1 - 0.7 if left else ix0 + 0.7
            heat_pump(g, hx, iy1 - 0.4, 180.0, rng, z=zt)
            vent(g, hx + (0.75 if not left else -0.75), iy1 - 0.4, zt, rng, h=0.5)
            planter(g, P, rng, ix0 + 0.05, iy0 + 0.04, ix1 - 0.05, iy0 + 0.4, h=0.45, kind="timber" if k == 0 else "steel", z=zt,
                    plants=("grass_tuft_a", "grass_tuft_a", "flowers_patch_a", "grass_tuft_b"), step=0.6)
            if H["roof"] == "pergola":
                pergola(g, rng, ix0 + 0.4, iy0 + 0.75, ix1 - 0.4, iy0 + 2.9, zt)
                table_set(g, (ix0 + ix1) / 2, iy0 + 1.8, rng, n=4, z=zt, r=0.42)
                airer(g, ix0 + 1.0, iy1 - 1.1, 90.0 + rng.uniform(-8, 8), rng, z=zt)
            else:
                parasol(g, ix1 - 1.55, iy0 + 1.75, zt, rng, r=1.2, up=True)
                table_set(g, ix1 - 1.55, iy0 + 1.6, rng, n=3, z=zt, r=0.36)
                airer(g, ix1 - 1.0, iy1 - 1.5, 90.0 + rng.uniform(-8, 8), rng, z=zt)
                planter(g, P, rng, ix0 + 0.05, iy0 + 0.5, ix0 + 0.6, iy0 + 1.6, h=0.6, kind="steel", z=zt, plants=("grass_tuft_b", "grass_tuft_a"), step=0.5)
        downpipe(g, xa + 0.35, y1, zp - 0.4 if H["roof"] != "green" else zd - 0.1, out=(0.0, 1.0), r=0.04)
    return {"main": g, "plants": P, "age": 0.45}


# ================================================================ the market hall
def build_market(seed=2053):
    """2 x 2 tiles: a hall of glulam frames and larch boards on a brick plinth under a zinc roof laid with solar on both
    slopes, a glazed gable to the street with the middle bay open, stalls under a steel canopy. Nobody lives here."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    W = 7.0
    x0, x1, y0, y1 = -W, W, -6.0, 6.9
    zf, ze, pitch = 0.06, 5.6, 24.0
    tn = math.tan(math.radians(pitch))
    zr = ze + W * tn
    sh = pt.Shell(x0, y0, x1, y1, -0.15, zr + 0.1)
    LX, LY = x1 - x0, y1 - y0
    k = math.hypot(tn, 1.0)
    clip = [(np.array([-tn, 0.0, 1.0]) / k, (ze + W * tn - 0.02) / k), (np.array([tn, 0.0, 1.0]) / k, (ze + W * tn - 0.02) / k)]
    # ---- the street gable: three bays between glulam posts, the middle one open
    sh.opening(0, LX / 2, 4.4, zf, 3.7, reveal=0.2)
    for s in (2.6, LX - 2.6):
        opening(g, sh, 0, s, zf + 0.95, 3.5, 2.8, rng, mull=(0.33, 0.66), transom=0.72, interior="none", inside=False)
    for (s, w) in ((2.6, 3.5), (LX / 2, 4.4), (LX - 2.6, 3.5)):
        opening(g, sh, 0, s, 4.25, w, 1.0, rng, mull=(0.5,) if w < 4 else (0.33, 0.66), interior="none", sill=False, inside=False)
    # the folding doors of the middle bay, pushed open to each side
    g.push(sh.frame(0, LX / 2, zf))
    for sgn in (-1, 1):
        for j in range(2):
            xa = sgn * (2.2 - 0.06 - j * 0.07)
            g.box((min(xa, xa - sgn * 0.05), -0.02 - j * 0.02, 0.02), (max(xa, xa - sgn * 0.05), 0.95, 3.66), "m_timber_clad", vg.tint((0.9, 0.9, 0.9), rng, 0.05, 0.02))
    g.pop()
    # ---- the long sides: a ribbon of high lights, a pair of doors on the west
    for wall in (1, 3):
        for i in range(4):
            opening(g, sh, wall, 1.9 + i * 3.05, 3.9, 2.3, 0.95, rng, mull=(0.5,), interior="none", inside=False)
    opening(g, sh, 3, 6.4, zf, 1.9, 2.45, rng, kind="door", leaf=mats.srgb("#4F5C4E"), sill=False)
    opening(g, sh, 2, 3.2, zf, 1.0, 2.2, rng, kind="door", leaf=mats.srgb("#4A4D50"), sill=False)
    opening(g, sh, 2, LX - 3.2, zf, 2.4, 2.6, rng, kind="door", leaf=mats.srgb("#5A5D5E"), sill=False)
    opening(g, sh, 2, LX / 2, 4.0, 3.0, 1.2, rng, mull=(0.33, 0.66), interior="none", inside=False)
    tone = vg.tint((1.0, 0.98, 0.95), rng, 0.03, 0.01)

    def mat(kk, s, z):
        if z < 1.1:
            return ("m_brick_red", (1.0, 0.98, 0.96))
        return ("m_timber_clad", tone)

    sh.build(g, mat, clip=clip, zsplit=[1.1, ze], uvoff=(rng.uniform(0, 2.0), 0.0), cell=1.5)
    band(g, sh, 1.08, h=0.05, proud=0.04)
    battens(g, sh, (0, 1, 2, 3), 1.14, zr, rng, step=0.36, top=lambda p: ze + (W - abs(p[0])) * tn - 0.08)
    # the glulam posts of the gable, proud of the boards, and the frame's feet in steel shoes
    for s in (0.22, 4.6, LX - 4.6, LX - 0.22):
        p = sh.point(0, s, 0.0, 0.03)
        top = ze + (W - abs(p[0])) * tn - 0.35
        g.beam((p[0], p[1], 0.25), (p[0], p[1], top), 0.22, 0.1, "m_timber_new", vg.tint((0.86, 0.84, 0.82), rng, 0.04, 0.01), up=(0, 1, 0))
        g.box((p[0] - 0.14, p[1] - 0.08, 0.0), (p[0] + 0.14, p[1] + 0.06, 0.25), "m_zinc", GALV)
    # ---- inside, as far as the open bay shows it
    room(g, x0 + 0.2, y0 + 0.21, x1 - 0.2, y1 - 0.2, zf, ze - 0.3)
    for (x, y, rz) in ((-2.6, y0 + 2.6, 90.0), (2.7, y0 + 3.4, 90.0), (-0.2, y0 + 6.0, 0.0)):
        stall_table(g, x, y, rz, rng, w=2.2, crates=3)
    for (x, y) in ((-2.0, y0 + 1.6), (0.0, y0 + 1.6), (2.0, y0 + 1.6), (0.0, y0 + 4.5)):
        g.box((x - 0.01, y - 0.01, ze - 1.6), (x + 0.01, y + 0.01, ze - 0.3), "nosnow_interior", (0.03, 0.03, 0.03))
        g.lathe([(0.2, 0.0), (0.06, 0.16), (0.0, 0.16)], 8, "nosnow_interior", (0.05, 0.05, 0.05), center=(x, y, ze - 1.76), cap_ends=False)
        g.lathe([(0.0, 0.0), (0.17, 0.0)][::-1], 8, "emit_window", (1.0, 1.0, 1.0), center=(x, y, ze - 1.755), cap_ends=False)
    # ---- the roof: zinc with standing seams, a field of panels on each slope, a lantern along the ridge
    oh, t = 0.36, 0.2
    for sgn in (-1, 1):
        ex, rz_ = sgn * (W + oh), zr + 0.18
        ez = ze - oh * tn + 0.18
        v = [(ex, y0 - 0.3, ez), (0.0, y0 - 0.3, rz_), (0.0, y1 + 0.3, rz_), (ex, y1 + 0.3, ez)]
        lo = [(p[0], p[1], p[2] - t) for p in v]
        ring = (v + lo) if sgn < 0 else ([v[1], v[0], v[3], v[2]] + [lo[1], lo[0], lo[3], lo[2]])
        # hexa wants the bottom ring first
        b, tp = ring[4:], ring[:4]
        zc = vg.tint((0.2, 0.215, 0.23), rng, 0.04, 0.0)          # zinc after fifteen years: dark blue-grey, not bright
        g.hexa([b[0], b[1], b[2], b[3], tp[0], tp[1], tp[2], tp[3]] if sgn < 0 else [b[0], b[1], b[2], b[3], tp[0], tp[1], tp[2], tp[3]], "m_zinc", zc)
        sl = np.array([-sgn * 1.0, 0.0, tn]) / k
        n = np.array([sgn * tn, 0.0, 1.0]) / k
        e0 = np.array([ex, 0.0, ez])
        L = (W + oh) * k
        m = int((LY + 0.6) / 0.5)
        for i in range(m + 1):
            y = y0 - 0.3 + (LY + 0.6) * i / m
            a = e0 + np.array([0.0, y, 0.0]) + n * 0.012
            g.beam(a, a + sl * (L - 0.25), 0.012, 0.025, "m_zinc", zc, up=n)
        # the panels: six along, four up, in black frames
        org = e0 + sl * 1.35 + np.array([0.0, (5.2 if sgn < 0 else -5.2), 0.0])
        solar_on_slope(g, rng, org, (0.0, -1.0 if sgn < 0 else 1.0, 0.0), sl, 6, 4, gone=1 if sgn < 0 else 0)
        # gutter and downpipe
        g.beam((ex + sgn * 0.02, y0 - 0.3, ez - 0.14), (ex + sgn * 0.02, y1 + 0.3, ez - 0.14), 0.13, 0.1, "m_zinc", GALV, up=Z)
        downpipe(g, sgn * W, y1 - 0.4, ez - 0.2, out=(sgn * 1.0, 0.0), r=0.045)
    g.box((-0.45, y0 + 1.2, zr + 0.12), (0.45, y1 - 1.2, zr + 0.5), "m_alu", ANTH)
    for sgn in (-1, 1):
        g.quad(*([(sgn * 0.46, y0 + 1.3, zr + 0.2), (sgn * 0.46, y1 - 1.3, zr + 0.2), (sgn * 0.46, y1 - 1.3, zr + 0.45), (sgn * 0.46, y0 + 1.3, zr + 0.45)][::sgn]), "glass_window")
    g.box((-0.55, y0 + 1.1, zr + 0.5), (0.55, y1 - 1.1, zr + 0.55), "m_zinc", GALV)
    # ---- the forecourt: flags, a steel canopy on brackets along the front, stalls and bicycles under it
    paving(g, rng, -7.45, -7.45, 7.45, y0, "m_paving")
    g.push(sh.frame(0, LX / 2, 3.85))
    g.box((-LX / 2 + 0.2, -1.3, 0.0), (LX / 2 - 0.2, 0.0, 0.09), "m_zinc", vg.tint(GALV, rng, 0.04, 0.0))
    for i in range(6):
        x = -LX / 2 + 0.5 + i * (LX - 1.0) / 5
        g.beam((x, -1.25, 0.05), (x, -0.02, 0.85), 0.018, 0.018, "m_zinc", GALV, up=(1, 0, 0))
    g.pop()
    stall_table(g, -4.4, y0 - 0.75, 0.0, rng, w=2.4, crates=4)
    stall_table(g, 4.4, y0 - 0.75, 0.0, rng, w=2.2, crates=3)
    planter(g, P, rng, -2.75, y0 - 0.7, -2.35, y0 - 0.1, h=0.6, kind="steel", plants=("flowers_patch_a",), step=0.6)
    planter(g, P, rng, 2.35, y0 - 0.7, 2.75, y0 - 0.1, h=0.6, kind="steel", plants=("grass_tuft_b",), step=0.6)
    for i in range(2):
        bike_stand(g, 5.2 + i * 1.25, -6.85, 0.0)
    bike(g, 5.15, -6.7, rng.uniform(-4, 4), rng, lean=-6.0)
    bike(g, 6.45, -7.0, 180.0 + rng.uniform(-4, 4), rng, lean=6.0)
    bike(g, -6.4, -6.85, rng.uniform(-4, 4), rng, lean=-8.0, crate=True)
    bench(g, -0.2, -7.1, 0.0, rng, L=1.8)
    heat_pump(g, -4.6, y1 + 0.3, 180.0, rng, big=False)
    heat_pump(g, -3.4, y1 + 0.3, 180.0, rng, big=False)
    plant(g, P, "flowers_patch_b", (5.6, y1 + 0.1, 0.0), rng, 0.45)
    g.anchor("door", (0.0, y0 - 0.3, zf))
    return {"main": g, "plants": P, "age": 0.5}


# ================================================================ the infill house
def build_infill(seed=2054):
    """1 x 1 tile, between two 1905 cottages: a narrow house of three floors in larch with a brick foot, a monopitch zinc
    roof falling to the back with panels on it, a balcony over the door. 4 people."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    P = []
    x0, x1, y0, y1 = -2.9, 2.9, -2.1, 3.0
    zf, hs = 0.2, (2.75, 2.7, 2.6)
    za = zf + hs[0]
    zb = za + hs[1]
    zt = zb + hs[2]                       # the eaves at the back
    rise = (y1 - y0) * math.tan(math.radians(14.0))
    sh = pt.Shell(x0, y0, x1, y1, -0.15, zt + rise + 0.6)
    LX, LY = x1 - x0, y1 - y0
    tn = math.tan(math.radians(14.0))
    k = math.hypot(tn, 1.0)
    clip = [(np.array([0.0, tn, 1.0]) / k, (zt + rise + y0 * tn + 0.32) / k)]
    opening(g, sh, 0, 1.2, zf, 1.0, 2.3, rng, kind="door", leaf=mats.srgb("#7C3B32"), sill=False)
    opening(g, sh, 0, 3.95, zf + 0.55, 2.2, 1.75, rng, mull=(0.5,))
    opening(g, sh, 0, 1.7, za + 0.04, 2.2, 2.25, rng, mull=(0.5,), sill=False)
    opening(g, sh, 0, 4.5, za + 0.9, 1.1, 1.4, rng)
    opening(g, sh, 0, LX / 2, zb + 0.75, 3.6, 1.7, rng, mull=(0.3, 0.7))
    for z in (zf, za, zb):
        opening(g, sh, 2, 1.6, z + 0.9, 1.3, 1.45, rng, mull=(0.42,))
        opening(g, sh, 2, 4.2, z + 0.9, 1.1, 1.45, rng)
    for wall in (1, 3):
        opening(g, sh, wall, LY / 2, zb + 1.1, 0.8, 1.1, rng, interior="blind")
    tone = vg.tint((1.0, 0.98, 0.95), rng, 0.03, 0.01)

    def mat(kk, s, z):
        if z < 0.32:
            return ("m_stone_concrete", (0.92, 0.92, 0.92))
        return ("m_brick_red", (1.0, 0.98, 0.96)) if z < za else ("m_timber_clad", tone)

    sh.build(g, mat, clip=clip, zsplit=[0.32, za, zb], uvoff=(rng.uniform(0, 2.0), 0.0), cell=1.4)
    battens(g, sh, (0, 1, 2, 3), za + 0.03, zt + rise + 1.0, rng, top=lambda p: zt + rise + y0 * tn + 0.32 - tn * p[1] - 0.08)
    band(g, sh, za - 0.03, h=0.045, proud=0.04)
    band(g, sh, zb - 0.03, h=0.045, proud=0.04, walls=(0, 2))
    balcony(g, sh, 0, 1.7, za, 2.6, 1.1, rng, P, kind="bars", life=("pots", "table", "screen"))
    window_box(g, P, sh, 0, 4.5, za + 0.9, 1.0, rng)
    # the roof: high at the street, falling to the back; zinc, standing seams, six panels
    oh = 0.3
    a = np.array([x0 - oh, y0 - oh, zt + rise + (0 + oh) * tn + 0.34])
    sl = np.array([0.0, 1.0, -tn]) / k
    n = np.array([0.0, tn, 1.0]) / k
    L = (LY + 2 * oh) * k
    u = np.array([LX + 2 * oh, 0.0, 0.0])
    zc = vg.tint((0.2, 0.215, 0.23), rng, 0.04, 0.0)          # zinc after fifteen years: dark blue-grey, not bright
    top = [a, a + u, a + u + sl * L, a + sl * L]
    bot = [p - n * 0.2 for p in top]
    g.hexa(bot + top, "m_zinc", zc)
    for i in range(int((LX + 2 * oh) / 0.5) + 1):
        p = a + np.array([i * 0.5, 0.0, 0.0]) + n * 0.012
        g.beam(p, p + sl * L, 0.012, 0.025, "m_zinc", zc, up=n)
    org = a + u * (0.9 / (LX + 2 * oh)) + sl * (L - 0.6) + n * 0.0
    solar_on_slope(g, rng, org, (1.0, 0.0, 0.0), -sl, 3, 2, gone=0)
    g.beam((x0 - oh, y1 + oh + 0.05, zt + 0.12), (x1 + oh, y1 + oh + 0.05, zt + 0.12), 0.12, 0.1, "m_zinc", GALV, up=Z)
    downpipe(g, x1 - 0.3, y1, zt + 0.05, out=(0.0, 1.0), r=0.04)
    # the foot: a step, a planter, the bicycle, the heat pump at the side
    g.box((x0 + 0.5, y0 - 0.5, -0.1), (x0 + 1.9, y0, zf - 0.02), "m_stone_concrete", (0.93, 0.93, 0.93), bevel=True)
    planter(g, P, rng, x0 + 2.9, y0 - 0.6, x0 + 5.0, y0 - 0.12, h=0.5, kind="timber", plants=("grass_tuft_a", "flowers_patch_a", "grass_tuft_b"), step=0.55)
    bike(g, x0 + 3.9, y0 - 0.95, 180.0 + rng.uniform(-4, 4), rng, lean=7.0)
    heat_pump(g, x0 - 0.3, 1.2, -90.0, rng)
    wheelie_bin(g, x1 + 0.08, y1 - 0.6, 90.0, rng)
    paving(g, rng, x0 - 0.55, y0 - 1.3, x1 + 0.55, y0, "m_paving_gravel", z=0.01, col=(0.9, 0.9, 0.9))
    g.anchor("door", (x0 + 1.2, y0 - 0.55, 0.0))
    return {"main": g, "plants": P, "age": 0.42}
