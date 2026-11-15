"""Night 3: the modern variants of two of the original 1905 industries, so a county of the 1960s and after does not keep
Edwardian pits and steam-age power stations:

  industry_colliery_1960_a        a nationalised-era colliery: a steel tower headgear with two big sheave wheels (rotor
                                  parts, industry_colliery_1960_a_sheave), a clad heapstead round the shaft top, a brick
                                  winding engine house, a clad coal preparation plant (washery), a covered gallery down
                                  to a rapid-loading bunker over the siding, steel mineral wagons, pithead baths and
                                  canteen in buff brick, a fan house with its evase, a small shaped spoil tip half grassed
                                  over, a concrete car park
  industry_power_station_1960_a   a compact coal-fired station of the 1960s: a brick boiler house with long vertical strips
                                  of patent glazing, a turbine hall with a curtain-wall bay, a 70 m concrete chimney, a coal
                                  unloading shed over the siding, a gallery up to a junction tower and across into the
                                  boiler house, an ash silo, a transformer compound with gantries and insulators, a switch
                                  house (its cooling towers are the separate industry_power_1965_tower_a)

Both on core 3's footprints (3 x 3), front -Y, origin at the middle of the footprint on the levelled yard."""
import math
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt
import n3_steel as S        # its slots (m_clad_profiled, m_paving_steelyard, m_plate_riveted) and helpers

# the library's photographed rough grass (as n3_decay's overgrowth: one material for both)
mats.SLOTS.setdefault("m_overgrowth", dict(tex="hedge", world="grass_rough", tile=3.0, rough=(0.92, -0.04, 0.03), flat=srgb("#5A6634"), normal=1.0))

_N = (" Front (-Y) is the gate and the siding side. Origin at the middle of the footprint on the levelled yard (z = 0). Vertex "
      "colour RGB is the tint and must multiply base colour. The yard's own ground is part of the mesh and covers the whole footprint a "
      "few cm proud, its rim sunk below z = 0; puddles are flat sheets on slot glass_water_puddle set into hollows of it. The siding "
      "is the industry's own (not the player's track): along X at the front, rail tops about 0.3 m up, a buffer stop at the -X end.")

NCB_GREY = srgb("#59625C")        # the headgear's paint: a grey-green gone dull
BUFF = (0.96, 0.92, 0.86)
REDB = (0.86, 0.8, 0.78)
FRAME = srgb("#2A2C2A")           # steel window frames, black paint gone grey
GREY_DOOR = srgb("#3E4A56")


# ---------------------------------------------------------------- shared pieces

def mineral_wagon(g, x, y, rt, rng, load=True, body_col=None):
    """A steel 16-ton mineral wagon of the 1950s: a welded steel body with pressed stanchions, a side door and top flap
    in the middle of each side, steel underframe on two axles; rust-brown or grey paint gone patchy, coal heaped in it.
    Its length along X, on rails whose tops are at rt."""
    body_col = body_col or rng.choice([srgb("#6A3E2E"), srgb("#5C5A54"), srgb("#5E4434")])
    g.push(vg.translate(x, y, rt))
    L, W, zf, H = 5.0, 2.36, 1.0, 1.32
    wr = 0.47
    under = jit(srgb("#2C2A28"), rng, 0.05)
    for sx in (-1.37, 1.37):
        for sy in (-1, 1):
            ik.wheel(g, (sx, sy * 0.7175, wr), wr, rng, axis="y")
        g.beam((sx, -0.8, wr), (sx, 0.8, wr), 0.11, 0.11, "m_iron", ik.IRON, up=Z)
        for sy in (-1, 1):
            g.box((sx - 0.2, sy * 0.97 - 0.05, 0.46), (sx + 0.2, sy * 0.97 + 0.05, zf - 0.3), "m_iron", under)                     # W-irons
            g.box((sx - 0.14, sy * 1.0 - 0.09, 0.36), (sx + 0.14, sy * 1.0 + 0.09, 0.62), "m_iron", jit(srgb("#3A3530"), rng, 0.1))  # axleboxes
            g.beam((sx - 0.55, sy * 1.0, 0.7), (sx + 0.55, sy * 1.0, 0.7), 0.08, 0.05, "m_iron", under, up=Z)                       # springs
    for sy in (-1, 1):
        g.box((-L / 2 + 0.04, sy * 0.97 - 0.06, zf - 0.32), (L / 2 - 0.04, sy * 0.97 + 0.06, zf - 0.025), "m_iron", under)            # solebars
    for sxe in (-1, 1):
        g.box((sxe * L / 2 - 0.08 * (sxe > 0), -1.12, zf - 0.34), (sxe * L / 2 + 0.08 * (sxe < 0), 1.12, zf - 0.02), "m_iron", under)  # headstocks
        for sy in (-1, 1):
            g.push(vg.frame((sxe * L / 2, sy * 0.87, 1.07), (0, sxe, 0), (0, 0, 1), (sxe, 0, 0)))
            g.lathe([(0.0, 0.0), (0.09, 0.0), (0.09, 0.22), (0.06, 0.24), (0.06, 0.4), (0.2, 0.42), (0.2, 0.46), (0.0, 0.47)], 10, "m_iron", under)
            g.pop()
    # the body: side plates in four panels (each painted a little differently), ends, a floor
    t = 0.03
    for sy in (-1, 1):
        for k in range(4):
            xa, xb = -L / 2 + k * L / 4, -L / 2 + (k + 1) * L / 4
            skip = ["z0"] + (["x0"] if k > 0 else []) + (["x1"] if k < 3 else [])
            g.box((xa, sy * W / 2 - t, zf), (xb, sy * W / 2 + t, zf + H), "m_iron", jit(body_col, rng, 0.08, 0.03), skip=tuple(skip))
        yo = sy * (W / 2 + t)
        for xs in (-2.1, -1.2, -0.62, 0.62, 1.2, 2.1):          # pressed stanchions, standing proud
            g.box((xs - 0.05, yo - 0.035 * (sy < 0), zf - 0.05), (xs + 0.05, yo + 0.035 * (sy > 0), zf + H + 0.012), "m_iron", jit(body_col, rng, 0.06))
        # the side door between the middle stanchions: its frame strips; the top flap over it
        for (xa, xb, za, zb) in ((-0.56, 0.56, zf + 0.05, zf + 0.09), (-0.56, 0.56, zf + 0.82, zf + 0.86), (-0.56, -0.52, zf + 0.09, zf + 0.82),
                                 (0.52, 0.56, zf + 0.09, zf + 0.82)):
            g.box((xa, yo - 0.02 * (sy < 0), za), (xb, yo + 0.02 * (sy > 0), zb), "m_iron", jit(body_col, rng, 0.05))
        g.box((-0.56, yo - 0.025 * (sy < 0), zf + H - 0.3), (0.56, yo + 0.025 * (sy > 0), zf + H - 0.06), "m_iron", jit(body_col, rng, 0.05))
    for sxe in (-1, 1):
        g.box((sxe * L / 2 - t, -W / 2, zf), (sxe * L / 2 + t, W / 2, zf + H), "m_iron", jit(body_col, rng, 0.06), skip=("z0",))
    g.box((-L / 2 + 0.04, -W / 2 + 0.04, zf - 0.03), (L / 2 - 0.04, W / 2 - 0.04, zf + 0.02), "m_iron", under)
    if load:
        ik.load(g, -L / 2 + 0.05, L / 2 - 0.05, -W / 2 + 0.05, W / 2 - 0.05, zf + H - 0.1, 0.38, "m_coal", (0.9, 0.9, 0.9), seed=rng.randrange(9999), n=8)
    else:
        g.box((-L / 2 + 0.06, -W / 2 + 0.06, zf + 0.021), (L / 2 - 0.06, W / 2 - 0.06, zf + 0.04), "m_coal", (0.6, 0.6, 0.6))
    g.pop()


def palisade(g, a, b, rng, zfn, h=2.1, col=None, first=True):
    """A steel palisade fence from a to b: posts (first: one at a too), two rails, pales."""
    col = col or jit(srgb("#3E4A44"), rng, 0.05)
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = float(np.linalg.norm(b - a))
    t = (b - a) / L
    nrm = (t[1], -t[0], 0.0)
    for i in range(0 if first else 1, int(L / 2.6) + 1):
        p = a + t * min(i * 2.6, L)
        z = zfn(p[0], p[1])
        g.box((p[0] - 0.05, p[1] - 0.05, z - 0.1), (p[0] + 0.05, p[1] + 0.05, z + h - 0.1), "m_iron", col)
    z0 = zfn(*((a + b) / 2))
    for zz in (0.35, h - 0.45):
        g.beam((a[0] + nrm[0] * 0.07, a[1] + nrm[1] * 0.07, z0 + zz), (b[0] + nrm[0] * 0.07, b[1] + nrm[1] * 0.07, z0 + zz), 0.05, 0.04, "m_iron", col, up=Z)
    n = int(L / 0.16)
    for i in range(n):
        p = a + t * (L * (i + 0.5) / n)
        z = zfn(p[0], p[1])
        q = (p[0] + nrm[0] * 0.11, p[1] + nrm[1] * 0.11)
        g.beam((q[0], q[1], z + 0.05), (q[0], q[1], z + h - rng.uniform(0.0, 0.05)), 0.065, 0.012, "m_iron", jit(col, rng, 0.05), up=nrm)


def glazing(g, w, h, rng, bay=0.45, row=0.9, col=FRAME, depth=3.0, tone=None):
    """Steel patent glazing or a steel-framed industrial window in an opening (x along the wall, y into it, origin at
    the bottom middle): glass, a grid of slim glazing bars, the dark room behind."""
    y0 = 0.08
    g.quad((-w / 2, y0 + 0.02, 0.0), (w / 2, y0 + 0.02, 0.0), (w / 2, y0 + 0.02, h), (-w / 2, y0 + 0.02, h), "glass_window")
    n = max(1, int(round(w / bay)))
    m = max(1, int(round(h / row)))
    t = 0.04
    for i in range(n + 1):
        x = -w / 2 + w * i / n
        g.box((x - t / 2, y0 - 0.02, 0.0), (x + t / 2, y0 + 0.04, h), "m_iron", col)
    for j in range(m + 1):
        z = h * j / m
        g.box((-w / 2, y0 - 0.015, max(z - t / 2, 0.0)), (w / 2, y0 + 0.035, min(z + t / 2, h)), "m_iron", col)
    g.push(vg.translate(0, y0, 0))
    tk.interior(g, w, h, depth, rng, tone)
    g.pop()


def fill(g, rng, made):
    """What goes in each Shell opening: made [(kind, w, h, frame)]."""
    for kind, w, h, f in made:
        g.push(f)
        if kind == "ribbon":
            tk.ribbon(g, w, h, rng, bay=1.0, frame=tk.ALU_DARK, slot="m_alu", glass="glass_window", depth=1.2, sill=False, blinds=0.15, open_some=0.05)
        elif kind == "vstrip":
            glazing(g, w, h, rng, bay=0.45, row=0.9, depth=1.4)
        elif kind == "tall":
            glazing(g, w, h, rng, bay=0.37, row=0.46, depth=1.2)
        elif kind == "curtain":
            tk.curtain(g, w, h, rng, bay=1.4, floor=3.0, spandrel=0.5, mull=tk.ALU_DARK, glass="glass_office", spandrel_col=srgb("#3A4A4C"), depth=6.0, blinds=0.0)
        elif kind == "door":
            g.box((-w / 2, 0.06, 0.0), (w / 2, 0.1, h), "m_paint", jit(GREY_DOOR, rng, 0.06))
            g.box((-w / 2 - 0.3, -0.6, h + 0.05), (w / 2 + 0.3, 0.05, h + 0.17), "m_stone_precast", (0.8, 0.79, 0.76))
        elif kind == "roller":
            for zz in np.arange(h, 0.05, -0.18):
                g.box((-w / 2, 0.06, max(zz - 0.17, 0.0)), (w / 2, 0.1, zz), "m_zinc", jit(srgb("#7E8284"), rng, 0.02))
            g.box((-w / 2 - 0.1, -0.24, h - 0.05), (w / 2 + 0.1, -0.02, h + 0.4), "m_zinc", srgb("#6A6E70"))
        elif kind == "hole":
            g.quad((-w / 2, 0.3, 0.0), (w / 2, 0.3, 0.0), (w / 2, 0.3, h), (-w / 2, 0.3, h), "nosnow_interior", (0.01, 0.01, 0.01))
        elif kind == "louvre":
            g.quad((-w / 2, 0.35, 0.0), (w / 2, 0.35, 0.0), (w / 2, 0.35, h), (-w / 2, 0.35, h), "nosnow_interior", (0.02, 0.02, 0.02))
            for zz in np.arange(0.12, h - 0.05, 0.2):
                g.beam((-w / 2, 0.12, zz), (w / 2, 0.12, zz), 0.16, 0.015, "m_alu", tk.ALU_DARK, up=(0, -0.6, 0.8))
            for xx in np.linspace(-w / 2 + 0.02, w / 2 - 0.02, max(2, int(w / 2.4) + 1)):
                g.box((xx - 0.03, 0.03, 0.0), (xx + 0.03, 0.2, h), "m_alu", tk.ALU_DARK)
        g.pop()


def flat_block(g, rng, x0, y0, x1, y1, zt, mat, ops=(), parapet=0.5, wall_slot="m_brick_red", wall_col=REDB, coping="m_stone_precast",
               coping_col=(0.82, 0.81, 0.78), roof_col=(0.42, 0.42, 0.4), walls=(0, 1, 2, 3), seed=0, zsplit=(), reveal=0.16):
    """A flat-roofed block: its shell (mat: (slot, tint) or fn(k, s, z)), openings ops [(wall, s, w, z0, h, kind)] (cut
    before the build), a gravel roof behind a parapet. Returns the shell."""
    sh = pt.Shell(x0, y0, x1, y1, -0.15, zt)
    made = [(kind, w, h, sh.opening(k, s, w, z0, h, reveal=reveal)) for (k, s, w, z0, h, kind) in ops]
    sh.build(g, mat, walls=walls, zsplit=list(zsplit), uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.8 + 0.2 * min(max(v[2] / 2.0, 0), 1), cell=2.5,
             bevel=False)
    fill(g, rng, made)
    roof(g, rng, x0, y0, x1, y1, zt, parapet=parapet, wall_slot=wall_slot, wall_col=wall_col, coping=coping, coping_col=coping_col, roof_col=roof_col,
         edges=walls, seed=seed)
    return sh


def roof(g, rng, x0, y0, x1, y1, zt, parapet=0.5, wall_slot="m_brick_red", wall_col=REDB, coping="m_stone_precast", coping_col=(0.82, 0.81, 0.78),
         roof_col=(0.42, 0.42, 0.4), edges=(0, 1, 2, 3), seed=0):
    """A gravel flat roof (tk.flat_roof's, laid to falls with ponding) behind a parapet and coping whose corners butt
    rather than overlap: the runs along X go the full length, the runs along Y stop against them (overlapping coplanar
    copings render as black squares at every corner). The parapet stands 12 mm inside the wall face."""
    tk.flat_roof(g, x0, y0, x1, y1, zt, rng, parapet=0.0, surface="m_paving_gravel", col=roof_col, puddles=1 if min(x1 - x0, y1 - y0) > 4.0 else 0,
                 seed=seed, edges=edges)
    if parapet <= 0:
        return
    w, i = 0.25, 0.012
    E = set(edges)
    corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    for k in edges:
        a, b = np.array(corners[k], float), np.array(corners[(k + 1) % 4], float)
        t = (b - a) / np.linalg.norm(b - a)
        n = np.array([t[1], -t[0]])                   # outward
        m = lambda p, off, zz: np.array([*(p - n * off), zz])
        if k % 2 == 0:
            ew, ec = (-i, -i), (0.04, 0.04)
        else:
            ew = tuple(-(i + w) if nb in E else -i for nb in ((k - 1) % 4, (k + 1) % 4))
            ec = tuple(-(w + 0.04) if nb in E else 0.04 for nb in ((k - 1) % 4, (k + 1) % 4))
        g.beam(m(a, w * 0.5 + i, zt + parapet / 2 - 0.2), m(b, w * 0.5 + i, zt + parapet / 2 - 0.2), w, parapet + 0.4, wall_slot, jit(wall_col, rng, 0.03),
               up=Z, ext=ew, courses=True, uvoff=(rng.uniform(0, 2), 0))
        g.beam(m(a, w * 0.5, zt + parapet + 0.04), m(b, w * 0.5, zt + parapet + 0.04), w + 0.08, 0.08, coping, jit(coping_col, rng, 0.03), up=Z, ext=ec,
               bevel=True)


def band(g, x0, y0, x1, y1, z, h, proud, slot, col, walls=(0, 1, 2, 3)):
    """A string course round a block, standing `proud` of its faces, its corners butted (the runs along X go round the
    corner, those along Y stop against them)."""
    W = set(walls)
    if 0 in W:
        g.box((x0 - proud * (3 in W), y0 - proud, z), (x1 + proud * (1 in W), y0 + 0.02, z + h), slot, col)
    if 2 in W:
        g.box((x0 - proud * (3 in W), y1 - 0.02, z), (x1 + proud * (1 in W), y1 + proud, z + h), slot, col)
    for k, xa, xb in ((1, x1 - 0.02, x1 + proud), (3, x0 - proud, x0 + 0.02)):
        if k in W:
            g.box((xa, y0 + 0.02 if 0 in W else y0, z), (xb, y1 - 0.02 if 2 in W else y1, z + h), slot, col)


def bicycle(g, x, y, z, heading, rng, lean=10.0):
    """A plain black roadster bicycle leaning on a wall: two wheels, the frame, bars, a saddle."""
    col = jit(rng.choice([srgb("#1E1E1E"), srgb("#2A2E34"), srgb("#3A2A26")]), rng, 0.08)
    c, s = math.cos(math.radians(lean)), math.sin(math.radians(lean))
    g.push(vg.translate(x, y, z) @ vg.rot_z(heading) @ vg.frame((0, 0, 0), (1, 0, 0), (0, c, s), (0, -s, c)))
    r = 0.34
    for wx in (-0.53, 0.53):
        g.push(vg.frame((wx, 0, r), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
        g.lathe([(r - 0.035, -0.016), (r, -0.016), (r, 0.016), (r - 0.035, 0.016), (r - 0.035, -0.016)], 16, "m_matte", srgb("#1A1A1A"), cap_ends=False)
        g.lathe([(0.0, -0.03), (0.04, -0.03), (0.04, 0.03), (0.0, 0.03)], 6, "m_iron", col)
        g.pop()
    bb, seat, head = np.array([0.0, 0, 0.3]), np.array([-0.16, 0, 0.82]), np.array([0.4, 0, 0.84])
    for a, b in ((bb, seat), (bb, head - np.array([0.03, 0, 0.1])), (seat - np.array([0.02, 0, 0.06]), head - np.array([0.02, 0, 0.02])),
                 (bb, np.array([-0.53, 0, r])), (seat, np.array([-0.53, 0, r])), (head, np.array([0.53, 0, r]))):
        g.beam(a, b, 0.028, 0.028, "m_iron", col, up=(0, 1, 0))
    g.beam(head + np.array([0.0, -0.26, 0.08]), head + np.array([0.0, 0.26, 0.08]), 0.025, 0.025, "m_iron", col, up=Z)
    g.box((-0.27, -0.05, 0.84), (-0.04, 0.05, 0.9), "m_matte", srgb("#2A2420"))
    g.pop()


# ================================================================ the colliery of about 1960

SHEAVE60 = "industry_colliery_1960_a_sheave"
C_SX, C_SY = -6.0, 0.8            # the shaft
C_R = 1.9                         # sheave radius
C_ZAX = 22.0                      # axle height
C_YAX = C_SY + C_R                # the cage ropes hang from the front of the wheels into the shaft
C_XS = (C_SX - 1.1, C_SX + 1.1)
C_ZT = C_ZAX - C_R - 0.25         # the sheave deck
C_ZBANK = 8.6                     # the heapstead's roof
C_SIDING = -9.0
C_ROPE = (6.0, 9.3)               # where the winding ropes go into the engine house (y, z)


def sheave60(seed=17):
    """A big sheave wheel of the 1950s: a deep grooved rim, ten spokes of rolled section, a heavy hub. Turns about X."""
    g = vg.Geo(seed)
    rng = random.Random(seed)
    R = C_R
    g.push(vg.frame((0, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    col = jit(srgb("#3A3E3A"), rng, 0.05)
    g.lathe([(R - 0.16, -0.09), (R + 0.06, -0.1), (R + 0.06, -0.06), (R - 0.04, -0.018), (R - 0.04, 0.018), (R + 0.06, 0.06), (R + 0.06, 0.1), (R - 0.16, 0.09),
             (R - 0.16, -0.09)], 44, "m_iron", col, cap_ends=False)
    for k in range(10):
        a = 2 * math.pi * (k + 0.5) / 10
        c, s = math.cos(a), math.sin(a)
        g.beam((0.26 * c, 0.26 * s, 0), ((R - 0.14) * c, (R - 0.14) * s, 0), 0.07, 0.13, "m_iron", jit(col, rng, 0.04), up=(0, 0, 1), taper=0.7)
    g.lathe([(0.0, -0.24), (0.3, -0.24), (0.32, -0.18), (0.32, 0.18), (0.3, 0.24), (0.0, 0.24)], 14, "m_iron", col)
    g.lathe([(0.0, -0.62), (0.1, -0.62), (0.1, 0.62), (0.0, 0.62)], 10, "m_iron", jit(ik.RUST, rng, 0.05))
    g.pop()
    return g


def colliery_yard(g, rng):
    pad = ik.Pad(-11.45, 11.45, -11.45, 11.45, z=0.1, step=0.5, seed=61, relief=0.025, water=(0.3, 0.3, 0.32))
    for (x0, y0, x1, y1) in ((-11.0, -7.0, -5.6, -2.6), (-9.5, -1.6, -2.6, 3.6), (-11.0, 6.0, -1.5, 11.2), (3.5, 1.0, 11.0, 7.6), (-0.9, 7.0, 2.6, 9.4)):
        pad.hole(x0 + 0.2, y0 + 0.2, x1 - 0.2, y1 - 0.2)
    for (cx, cy, rx, ry, d) in ((1.0, 0.8, 0.9, 0.5, 0.08), (10.0, -0.6, 0.7, 0.5, 0.08), (0.0, 4.2, 0.7, 0.8, 0.08), (2.2, -7.2, 0.8, 0.35, 0.07)):
        pad.dip(cx, cy, rx, ry, d)
    for (a, b) in (((0.4, -11.4), (0.5, -1.0)), ((1.8, -11.4), (1.9, -1.0))):
        pad.rut(a, b, 0.22, 0.05)

    def dust(X, Y):
        # coal dust: blackest under the bunker, along the siding and by the washery; greyer toward the baths
        k = 0.8 + 0.15 * ik.smooth((np.abs(Y - C_SIDING) - 1.4) / 3.5)
        k = k * (1.0 - 0.3 * ik.smooth(1.0 - np.hypot(X - 8.4, Y - C_SIDING) / 4.5))
        k = k * (1.0 - 0.2 * ik.smooth(1.0 - np.hypot(X - 7.0, Y + 1.0) / 6.0))
        k = k + 0.12 * ik.smooth(1.0 - np.hypot(X + 7.0, Y + 5.0) / 4.0)
        return np.stack([k, k * 0.99, k * 0.97], 1)
    pad.tints.append(dust)
    pad.build(g, "m_paving_cinder", (0.86, 0.84, 0.82), var=0.2, wet=0.5)
    return pad


def headgear(g, rng):
    """A steel tower headgear of the 1950s: four battered box-section legs braced in stages by box struts and X bracing,
    the sheave deck with its handrail, A-frame pedestals carrying the wheels' bearings, a caged ladder, the ropes."""
    col = jit(NCB_GREY, rng, 0.04)
    base = [(C_SX - 2.7, C_SY - 1.9), (C_SX + 2.7, C_SY - 1.9), (C_SX + 2.7, C_SY + 4.0), (C_SX - 2.7, C_SY + 4.0)]
    top = [(C_SX - 1.6, C_SY - 0.9), (C_SX + 1.6, C_SY - 0.9), (C_SX + 1.6, C_SY + 2.9), (C_SX - 1.6, C_SY + 2.9)]
    zt = C_ZT
    zl = zt - 0.4                  # the legs' tops, under the deck

    def leg(i, t):
        return np.array([base[i][0] + (top[i][0] - base[i][0]) * t, base[i][1] + (top[i][1] - base[i][1]) * t, -0.2 + (zl + 0.2) * t])
    for i in range(4):
        g.beam(leg(i, 0.0), leg(i, 1.0), 0.55, 0.55, "m_iron", jit(col, rng, 0.03), up=(1, 0, 0))
        g.box((base[i][0] - 0.45, base[i][1] - 0.45, -0.2), (base[i][0] + 0.45, base[i][1] + 0.45, 0.45), "m_stone_concrete", (0.78, 0.77, 0.74), bevel=True)
    stages = [0.24, 0.5, 0.72, 0.89, 1.0]
    for j, t in enumerate(stages):
        for i in range(4):          # struts along X and along Y a little different in depth: their ends meet inside the legs
            g.beam(leg(i, t), leg((i + 1) % 4, t), 0.3, 0.36 if i % 2 == 0 else 0.32, "m_iron", jit(col, rng, 0.03), up=Z)
        if j < len(stages) - 1:
            t2 = stages[j + 1]
            for i in range(4):
                g.beam(leg(i, t), leg((i + 1) % 4, t2), 0.13, 0.17 if i % 2 == 0 else 0.15, "m_iron", jit(col, rng, 0.03), up=Z)
                g.beam(leg((i + 1) % 4, t), leg(i, t2), 0.11, 0.16 if i % 2 == 0 else 0.14, "m_iron", jit(col, rng, 0.03), up=Z)
    S.deck(g, top[0][0] - 0.4, top[0][1] - 0.4, top[2][0] + 0.4, top[2][1] + 0.4, zt + 0.05, rng, col)
    # the bearing pedestals: an A-frame of rolled section each side of each wheel, a bearing block on top
    for xs in C_XS:
        for dx in (-0.45, 0.45):
            for sy in (-1, 1):
                g.beam((xs + dx, C_YAX + sy * 1.3, zt + 0.05), (xs + dx, C_YAX + sy * 0.12, C_ZAX - 0.2), 0.16, 0.2, "m_iron", jit(col, rng, 0.03), up=(1, 0, 0))
            g.box((xs + dx - 0.16, C_YAX - 0.28, C_ZAX - 0.3), (xs + dx + 0.16, C_YAX + 0.28, C_ZAX + 0.16), "m_iron", jit(srgb("#3A3632"), rng, 0.06))
            g.box((xs + dx - 0.12, C_YAX - 1.4, zt + 0.05), (xs + dx + 0.12, C_YAX + 1.4, zt + 0.25), "m_iron", jit(col, rng, 0.03))
    # the ladder up the front-left leg from the heapstead roof, caged
    a, b = leg(0, 0.45), leg(0, 1.0) + np.array([0.0, 0.0, 0.45])
    for sx in (-0.25, 0.25):
        g.beam(a + np.array([sx, -0.45, 0.0]), b + np.array([sx, -0.45, 0.0]), 0.04, 0.04, "m_iron", ik.SOOT, up=(1, 0, 0))
    for k in range(2, 11):
        p = a + (b - a) * k / 11 + np.array([0.0, -0.75, 0.0])
        g.lathe([(0.42, -0.02), (0.44, -0.02), (0.44, 0.02), (0.42, 0.02)], 10, "m_iron", ik.SOOT, center=tuple(p), arc=(200.0, 340.0), cap_ends=False)
    # the ropes: down into the shaft from the wheels' fronts; from where they leave the wheels' backs to the engine house
    D = math.hypot(C_ROPE[0] - C_YAX, C_ROPE[1] - C_ZAX)
    phi = math.atan2(C_ROPE[1] - C_ZAX, C_ROPE[0] - C_YAX) + math.acos(C_R / D)
    ty, tz = C_YAX + C_R * math.cos(phi), C_ZAX + C_R * math.sin(phi)
    for xs in C_XS:
        ik.rope(g, [(xs, C_YAX - C_R, C_ZAX), (xs, C_YAX - C_R, C_ZBANK - 0.5)], r=0.022, col=srgb("#2E2C2A"))
        ik.rope(g, [(xs, ty, tz), (xs, C_ROPE[0] + 0.1, C_ROPE[1] + 0.3)], r=0.022, col=srgb("#2E2C2A"))


def heapstead(g, rng):
    """The heapstead round the shaft top: a clad steel building on a brick ground storey, strip windows to the bank
    level, a roller shutter, the gallery to the washery out of its side."""
    x0, y0, x1, y1, zt = -9.5, -1.6, -2.6, 3.6, C_ZBANK
    clad = jit(S.CLAD_GREEN, rng, 0.03)

    def mat(k, s_, z):
        return ("m_brick_red", REDB) if z < 3.2 else ("m_clad_profiled", clad)
    flat_block(g, rng, x0, y0, x1, y1, zt, mat, zsplit=[3.2],
               ops=[(0, 3.5, 5.6, 5.4, 1.2, "ribbon"), (3, 2.6, 4.0, 5.4, 1.2, "ribbon"), (0, 1.3, 2.0, 0.0, 2.6, "roller"), (1, 2.8, 1.0, 0.0, 2.2, "door"),
                    (2, 3.0, 4.0, 5.4, 1.2, "ribbon")],
               wall_slot="m_clad_profiled", wall_col=clad, coping="m_alu", coping_col=tk.ALU, seed=611)
    band(g, x0, y0, x1, y1, 3.15, 0.12, 0.04, "m_alu", tk.ALU_DARK)


def winder_house(g, rng):
    """The winding engine house: brick with tall steel windows in a regular rhythm, a flat roof, the rope holes high in
    its front, a lantern of roof lights, the winder's vent on the roof (steam_a)."""
    x0, y0, x1, y1, zt = -11.0, 6.0, -1.5, 11.2, 10.2
    ops = [(0, s, 1.1, 2.0, 6.0, "tall") for s in (1.9, 7.45, 8.75)] + [(3, s, 1.1, 2.0, 6.0, "tall") for s in (1.4, 2.8, 4.2)] + \
          [(0, xs - x0, 0.7, C_ROPE[1] - 0.3, 0.7, "hole") for xs in C_XS] + [(1, 1.6, 1.0, 0.0, 2.3, "door"), (2, 1.8, 3.2, 0.0, 3.6, "roller")]
    flat_block(g, rng, x0, y0, x1, y1, zt, ("m_brick_red", REDB), ops=ops, parapet=0.7, seed=612)
    band(g, x0, y0, x1, y1, 8.6, 0.3, 0.05, "m_stone_precast", (0.84, 0.83, 0.8))
    g.box((-5.2, 8.0, zt - 0.1), (-2.4, 10.2, zt + 0.8), "m_alu", tk.ALU_DARK)            # the roof light lantern
    g.box((-5.05, 8.15, zt + 0.8), (-2.55, 10.05, zt + 0.92), "glass_window", (1, 1, 1), skip=("z0",))
    g.lathe([(0.25, zt - 0.1), (0.25, zt + 2.2), (0.32, zt + 2.3), (0.0, zt + 2.35)], 10, "m_iron", ik.SOOT, center=(-9.4, 9.6, 0.0), cap_ends=False)
    g.anchor("steam_a", (-9.4, 9.6, zt + 2.45))


def fan_house(g, rng):
    """The mine's ventilation fan: a brick fan house, the evase (a flared steel-plate stack) rising from it, warm air
    from the workings steaming out of it on a cold day (steam_b)."""
    x0, y0, x1, y1, zt = -0.9, 7.0, 2.6, 9.4, 3.6
    flat_block(g, rng, x0, y0, x1, y1, zt, ("m_brick_red", REDB), ops=[(0, 0.9, 0.9, 0.0, 2.1, "door"), (1, 1.2, 1.2, 1.2, 1.0, "louvre")], parapet=0.3, seed=613)
    cx, cy = 1.2, 8.2
    rings = [(0.55, zt - 0.1), (0.62, 5.0), (0.85, 6.4), (1.1, 7.2)]
    for (r0, z0), (r1, z1) in zip(rings[:-1], rings[1:]):
        g.hexa([(cx - r0, cy - r0, z0), (cx + r0, cy - r0, z0), (cx + r0, cy + r0, z0), (cx - r0, cy + r0, z0),
                (cx - r1, cy - r1, z1), (cx + r1, cy - r1, z1), (cx + r1, cy + r1, z1), (cx - r1, cy + r1, z1)], "m_plate_riveted",
               jit((0.86, 0.82, 0.78), rng, 0.05), skip=("z0", "z1"))
    r = rings[-1][0]
    e = 0.06
    for (lo, hi, sk) in (((cx - r - e, cy - r - e), (cx + r + e, cy - r + e), ()), ((cx - r - e, cy + r - e), (cx + r + e, cy + r + e), ()),
                         ((cx - r - e, cy - r + e), (cx - r + e, cy + r - e), ("y0", "y1")), ((cx + r - e, cy - r + e), (cx + r + e, cy + r - e), ("y0", "y1"))):
        g.box((lo[0], lo[1], 7.15), (hi[0], hi[1], 7.3), "m_iron", ik.SOOT, skip=sk)
    g.add([(cx - r + 0.05, cy - r + 0.05, 6.9), (cx + r - 0.05, cy - r + 0.05, 6.9), (cx + r - 0.05, cy + r - 0.05, 6.9), (cx - r + 0.05, cy + r - 0.05, 6.9)],
          [(0, 1, 2, 3)], "nosnow_interior", (0.01, 0.01, 0.01))
    g.anchor("steam_b", (cx, cy, 7.5))


def baths(g, rng, pad):
    """The pithead baths and canteen: a long two-storey block of buff brick with strip windows and a precast band, a
    stair tower carrying the boiler flue (chimney_a), an entrance canopy toward the car park, bicycles against the wall."""
    x0, y0, x1, y1, zt = -11.0, -7.0, -5.6, -2.6, 7.0
    ops = [(0, 2.7, 4.4, 1.0, 1.5, "ribbon"), (0, 2.7, 4.4, 4.4, 1.4, "ribbon"), (3, 3.4, 1.6, 4.4, 1.4, "ribbon"), (1, 1.2, 1.4, 0.0, 2.3, "door"),
           (1, 3.3, 1.4, 1.0, 1.5, "ribbon"), (1, 3.3, 1.4, 4.4, 1.4, "ribbon"), (2, 2.4, 1.8, 4.4, 1.4, "ribbon")]
    flat_block(g, rng, x0, y0, x1, y1, zt, ("m_brick_buff", BUFF), ops=ops, wall_slot="m_brick_buff", wall_col=BUFF, seed=614)
    band(g, x0, y0, x1, y1, 3.4, 0.3, 0.05, "m_stone_precast", (0.84, 0.83, 0.8), walls=(0, 1))
    # the stair tower, standing a little proud of the block's back corner
    tx0, ty0, tx1, ty1 = -11.25, -4.6, -9.0, -2.4
    flat_block(g, rng, tx0, ty0, tx1, ty1, 9.4, ("m_brick_buff", jit(BUFF, rng, 0.02)), ops=[(3, 1.1, 0.6, 1.0, 7.6, "vstrip")], wall_slot="m_brick_buff",
               wall_col=BUFF, seed=615, parapet=0.4)
    fx, fy = -10.6, -2.15
    g.lathe([(0.0, 0.2), (0.2, 0.2), (0.2, 15.5), (0.24, 15.5), (0.24, 15.8), (0.0, 15.8)], 10, "m_iron", jit(srgb("#3A3836"), rng, 0.06), center=(fx, fy, 0.0))
    for z in (3.0, 6.0, 9.0, 12.0):
        g.box((fx - 0.05, ty1 - 0.02, z - 0.05), (fx + 0.05, fy - 0.15, z + 0.05), "m_iron", ik.SOOT)
    g.anchor("chimney_a", (fx, fy, 15.9))
    # the entrance canopy, cantilevered over the door
    g.box((x1 - 0.05, -6.6, 2.6), (x1 + 1.0, -5.0, 2.78), "m_stone_precast", (0.82, 0.81, 0.78), bevel=True)
    for i, yy in enumerate((-4.05, -3.55, -3.0)):
        bicycle(g, x1 + 0.12, yy, pad.height(x1 + 0.4, yy), 90.0 + rng.uniform(-6, 6), rng, lean=rng.uniform(8, 14))


def car_park(g, rng, pad):
    """A concrete hardstanding by the baths: bays nosing toward a walk along the baths' side, the paint worn."""
    hs = ik.Pad(-5.5, -0.7, -7.3, -1.9, z=0.165, step=0.6, seed=64, relief=0.008, water=(0.4, 0.4, 0.42))
    hs.dip(-2.4, -5.6, 0.8, 0.5, 0.04)
    hs.build(g, "m_stone_concrete", (0.66, 0.66, 0.64), var=0.2, wet=0.4)
    paint = (0.72, 0.7, 0.62)

    def line(a, b, w=0.1):
        a, b = np.asarray(a, float), np.asarray(b, float)
        L = float(np.linalg.norm(b - a))
        t = (b - a) / L
        n = np.array([-t[1], t[0]]) * w / 2
        m = int(L / 0.6)
        for k in range(m):
            if rng.random() < 0.18:
                continue                                      # worn away
            p, q = a + t * (k * L / m), a + t * ((k + 1) * L / m)
            zs = [float(hs.height(*pp)) + 0.012 for pp in (p - n, q - n, q + n, p + n)]
            g.add([(*(p - n), zs[0]), (*(q - n), zs[1]), (*(q + n), zs[2]), (*(p + n), zs[3])], [(0, 1, 2, 3)], "m_paint", jit(paint, rng, 0.05))
    for yy in (-7.0, -4.6, -2.2):
        line((-4.4, yy), (-1.0, yy))
    line((-4.4, -7.0), (-4.4, -2.2))


def washery(g, rng):
    """The coal preparation plant: a steel-framed building clad in profiled sheet, stepped (the upper storey over the
    jigs and screens), strip windows, a loading shutter, roof extract fans."""
    clad = jit(S.CLAD_GREY, rng, 0.03)
    x0, y0, x1, y1 = 3.5, 1.0, 11.0, 7.6
    flat_block(g, rng, x0, y0, x1, y1, 9.2, ("m_clad_profiled", clad),
               ops=[(0, 1.6, 2.4, 6.0, 1.0, "ribbon"), (3, 1.5, 1.8, 6.0, 1.0, "ribbon"), (0, 5.2, 3.4, 0.0, 4.0, "roller"), (2, 3.0, 4.0, 6.0, 1.0, "ribbon"),
                    (3, 3.4, 0.9, 3.0, 2.1, "door")],
               parapet=0.4, wall_slot="m_clad_profiled", wall_col=clad, coping="m_alu", coping_col=tk.ALU_DARK, seed=616)
    steel = jit(srgb("#3A3632"), rng, 0.05)
    S.deck(g, 2.65, 3.8, 3.45, 4.6, 3.0, rng, steel, open_sides=(1, 2))
    S.steel_stair(g, (3.05, 7.3, 0.1), (3.05, 4.6, 3.0), rng, steel, w=0.8)
    for xx in (2.7, 3.4):
        g.box((xx - 0.05, 3.85, -0.1), (xx + 0.05, 3.95, 2.87), "m_iron", steel)
    # the slurry main along the front, on brackets, turning down to a drain at the corner
    pc = jit(srgb("#4A4846"), rng, 0.05)
    ik.pipe(g, [(3.7, 0.84, 7.7), (10.55, 0.84, 7.7), (10.75, 0.84, 7.5), (10.75, 0.84, 0.05)], 0.11, pc)
    for xx in np.arange(4.2, 10.6, 1.6):
        g.box((xx - 0.04, 0.84, 7.56), (xx + 0.04, 0.99, 7.64), "m_iron", ik.SOOT)
    clad2 = jit(clad, rng, 0.02)
    flat_block(g, rng, 6.0, y0 + 0.6, x1 - 0.3, y1 - 0.4, 15.6, ("m_clad_profiled", clad2),
               ops=[(0, 0.95, 1.2, 12.6, 1.0, "ribbon"), (0, 4.0, 0.9, 12.6, 1.0, "ribbon"), (3, 2.8, 3.6, 12.6, 1.0, "ribbon"), (1, 2.8, 3.0, 12.6, 1.0, "ribbon")],
               parapet=0.4, wall_slot="m_clad_profiled", wall_col=clad2, coping="m_alu", coping_col=tk.ALU_DARK, seed=617)
    for (fx, fy) in ((7.4, 4.0), (9.4, 5.6)):
        g.lathe([(0.0, 15.5), (0.5, 15.5), (0.5, 16.2), (0.6, 16.3), (0.6, 16.45), (0.0, 16.55)], 12, "m_alu", jit(tk.ALU, rng, 0.04), center=(fx, fy, 0.0))


def bunker(g, rng):
    """The rapid-loading bunker over the siding: a clad steel bunker on four concrete legs, its riveted hopper and
    chute down over the wagon, a control cabin on its side, the gallery from the washery into its top."""
    bx, by = 8.4, C_SIDING
    for sx in (-2.4, 2.4):
        for sy in (-1.9, 1.9):
            g.box((bx + sx - 0.28, by + sy - 0.28, -0.1), (bx + sx + 0.28, by + sy + 0.28, 6.7), "m_stone_concrete", (0.74, 0.73, 0.7), bevel=True)
    g.box((bx - 2.7, by - 2.2, 6.6), (bx + 2.7, by + 2.2, 7.2), "m_stone_concrete", (0.72, 0.71, 0.68), bevel=True)
    g.box((bx - 2.5, by - 2.0, 7.1), (bx + 2.5, by + 2.0, 11.4), "m_clad_profiled", jit(S.CLAD_GREY, rng, 0.04), skip=("z0",))
    g.box((bx - 2.62, by - 2.12, 11.35), (bx + 2.62, by + 2.12, 11.55), "m_alu", tk.ALU_DARK)
    g.hexa([(bx - 0.5, by - 0.5, 4.6), (bx + 0.5, by - 0.5, 4.6), (bx + 0.5, by + 0.5, 4.6), (bx - 0.5, by + 0.5, 4.6),
            (bx - 2.0, by - 1.7, 6.6), (bx + 2.0, by - 1.7, 6.6), (bx + 2.0, by + 1.7, 6.6), (bx - 2.0, by + 1.7, 6.6)], "m_plate_riveted", jit((0.86, 0.82, 0.78), rng, 0.05),
           skip=("z1",))
    g.box((bx - 0.35, by - 0.35, 3.4), (bx + 0.35, by + 0.35, 4.6), "m_plate_riveted", jit((0.8, 0.78, 0.75), rng, 0.05), skip=("z1",))
    g.box((bx - 0.6, by - 0.5, 3.9), (bx - 0.35, by + 0.5, 4.1), "m_iron", ik.SOOT)                 # the gate's ram
    # the control cabin hung on its +X side, glazed toward the wagon
    g.box((bx + 2.5, by - 1.0, 7.6), (bx + 2.95, by + 1.0, 9.6), "m_clad_profiled", jit(S.CLAD_GREEN, rng, 0.04))
    g.box((bx + 2.95, by - 0.8, 8.4), (bx + 2.97, by + 0.8, 9.3), "glass_cab", (1, 1, 1))
    g.anchor("loading_a", (bx, by, 3.3))
    S.conveyor(g, rng, np.array([bx, by + 1.7, 8.6]), np.array([bx, 1.9, 12.0]), jit(srgb("#4A4A48"), rng, 0.04), legs=False)


def spoil_tip(g, rng, pad, P):
    """A small tip of shale along the back, shaped into a long low mound: the older western end grassed over, the
    newer end bare and dark."""
    cx, cy = 7.3, 9.3
    z0 = pad.height(cx, cy) - 0.08
    ik.heap(g, cx, cy, 3.8, 1.9, 1.6, "m_coal_spoil", (0.92, 0.92, 0.92), seed=62, top=0.2, segs=36, rings=10, rough=0.08, sink=0.12, var=0.18,
            skirt=1.05, power=1.15, base=z0)
    hg = ik.heap(g, cx - 1.0, cy, 3.1, 1.96, 1.6, "m_overgrowth", (0.86, 0.9, 0.78), seed=63, top=0.2, segs=32, rings=9, rough=0.08, sink=0.05, var=0.22,
                 skirt=1.04, power=1.15, base=z0 + 0.04)
    pr = random.Random(65)
    for k in range(14):
        x, y = cx - 1.0 + pr.uniform(-2.4, 1.4), cy + pr.uniform(-1.4, 1.4)
        h = float(hg(x, y))
        if h > 0.15:
            ik.plant(P, "flowers_patch_a" if k % 7 == 3 else "grass_tuft_a", (x, y, z0 + 0.04 + h), pr, pr.uniform(0.7, 1.1))


def build_colliery(seed=1960):
    """industry_colliery_1960_a: a colliery of the nationalised industry, about 1960, on 3 x 3 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = colliery_yard(g, rng)
    z = pad.height(0.0, C_SIDING) - 0.02
    rt = ik.siding(g, -11.0, 11.45, C_SIDING, z, rng, stop="x0")
    mineral_wagon(g, 8.4, C_SIDING, rt, rng, load=True)
    mineral_wagon(g, -7.4, C_SIDING, rt, rng, load=False)
    # the level crossing where the road comes in over the siding: timber panels between and beside the rails
    for (ya, yb) in ((C_SIDING - 0.62, C_SIDING + 0.62), (C_SIDING - 1.3, C_SIDING - 0.78), (C_SIDING + 0.78, C_SIDING + 1.3)):
        g.box((-0.1, ya, rt - 0.12), (2.3, yb, rt - 0.02), "m_timber_bare", jit(srgb("#6A5E4E"), rng, 0.08))
    P = []
    headgear(g, rng)
    heapstead(g, rng)
    winder_house(g, rng)
    fan_house(g, rng)
    baths(g, rng, pad)
    car_park(g, rng, pad)
    washery(g, rng)
    bunker(g, rng)
    spoil_tip(g, rng, pad, P)
    # the gallery from the heapstead into the washery
    S.conveyor(g, rng, np.array([-3.0, 1.6, 5.0]), np.array([3.8, 3.0, 6.4]), jit(srgb("#4A4A48"), rng, 0.04), ground=pad.height)
    # a boiler-coal heap by the washery, coal spilt under the bunker and along the siding
    ik.heap(g, 10.6, -3.4, 0.7, 1.8, 1.0, "m_coal", (0.9, 0.9, 0.9), seed=66, base=pad.height(10.6, -3.4) - 0.08, rings=6, segs=22, rough=0.22, sink=0.05)
    ik.heap(g, 8.4, C_SIDING, 2.0, 1.0, 0.16, "m_coal", (0.85, 0.85, 0.85), seed=67, base=pad.height(8.4, C_SIDING) - 0.05, rings=5, segs=18, rough=0.3, sink=0.04)
    ik.lumps(g, ik.scatter_pts(rng, 30, 6.0, C_SIDING + 1.6, 4.0, 0.5, zfn=pad.height), 0.06, "m_coal", (0.8, 0.8, 0.8), rng)
    # the stock ground in front of the washery: the engine stacks coal here (pile_coal_0..5)
    S.piles(g, "coal", (3.6, 6.0, 8.4), (-5.0, -1.6), pad.height)
    # a mine car off its rails by the heapstead, a stack of pit props
    ik.tub(g, (-1.6, 4.4, pad.height(-1.6, 4.4)), 25.0, rng, load=False)
    for k in range(8):
        zz = pad.height(0.4, 6.0) + 0.1 + (k // 3) * 0.19
        y = 5.6 + (k % 3) * 0.21 + (k // 3) * 0.1
        g.push(vg.frame((0.4, y, zz), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
        g.lathe([(0.0, -1.1), (0.1, -1.1), (0.11, 1.1), (0.0, 1.1)], 7, "m_timber_bare", jit(ik.TIMBER, rng, 0.08))
        g.pop()
    g.anchor("door", (1.1, -11.9, 0.0))
    pr = random.Random(seed + 9)
    zf = pad.height
    ik.weeds_along(P, (11.1, -6.4), (11.1, 0.6), pr, zf, every=1.3, side=1, big=0.15, skip=0.45)
    ik.weeds_along(P, (-1.2, 11.1), (2.8, 11.1), pr, zf, every=1.2, side=1, big=0.1, skip=0.4)
    ik.weeds_along(P, (-11.1, -1.0), (-11.1, 5.6), pr, zf, every=1.2, side=-1, big=0.1, skip=0.4)
    for (a, b) in (((-10.8, C_SIDING - 1.35), (11.0, C_SIDING - 1.35)), ((-10.8, C_SIDING + 1.35), (5.6, C_SIDING + 1.35))):
        ik.weeds_along(P, a, b, pr, zf, every=1.3, off=(0.0, 0.2), side=1 if a[1] < C_SIDING else -1, big=0.05, skip=0.6)
    parts = []
    for i, xs in enumerate(C_XS):
        parts.append(dict(mesh=SHEAVE60, kind="rotor", at=[round(xs, 3), round(C_YAX, 3), C_ZAX], axis=[1.0, 0.0, 0.0], radius=round(C_R + 0.06, 3),
                          spin=1 if i == 0 else -1, geo=sheave60, show_deg=18.0 * i, axis_vec=(1.0, 0.0, 0.0)))
    return {"main": g, "parts": parts, "plants": P, "age": 0.65}


# ================================================================ the power station of about 1960

P_SIDING = -9.6
CHIM = (6.8, 8.6)


def ps_yard(g, rng):
    pad = ik.Pad(-11.45, 11.45, -11.45, 11.45, z=0.1, step=0.6, seed=81, relief=0.02, water=(0.36, 0.36, 0.38))
    for (x0, y0, x1, y1) in ((-10.5, -2.5, 1.5, 11.0), (1.5, -7.6, 5.4, -3.6), (8.2, 2.6, 11.0, 5.4), (6.4, -11.3, 11.2, -7.9)):
        pad.hole(x0 + 0.2, y0 + 0.2, x1 - 0.2, y1 - 0.2)
    for (cx, cy, rx, ry, d) in ((3.0, -1.6, 1.0, 0.5, 0.08), (-1.3, -7.6, 0.6, 0.35, 0.07), (7.6, -1.6, 0.6, 0.9, 0.08), (-0.3, 0.6, 0.7, 0.4, 0.06)):
        pad.dip(cx, cy, rx, ry, d)
    for (a, b) in (((-1.9, -11.4), (-1.8, -2.6)), ((-0.6, -11.4), (-0.5, -2.6))):
        pad.rut(a, b, 0.2, 0.03)

    def dust(X, Y):
        k = 0.84 + 0.14 * ik.smooth((np.abs(Y - P_SIDING) - 1.4) / 3.0)
        k = k * (1.0 - 0.25 * ik.smooth(1.0 - np.hypot(X - 8.4, Y - P_SIDING) / 4.0))
        return np.stack([k, k, k * 0.98], 1)
    pad.tints.append(dust)
    pad.build(g, "m_stone_concrete", (0.8, 0.8, 0.78), var=0.18, wet=0.42)
    return pad


def boiler_and_turbine(g, rng):
    """The boiler house (brick, 26 m, long vertical strips of patent glazing, a louvred top storey) and the turbine hall
    in front of it (brick piers, a curtain-wall bay, a loading door), flat roofs; the flue duct to the chimney on a
    trestle, vents on the turbine hall (steam_a, steam_b)."""
    brick = (0.8, 0.66, 0.6)
    x0, x1 = -10.5, 1.5
    by0, by1, bz = 3.5, 11.0, 26.0
    ops = [(0, s, 0.9, 16.2, 6.9, "vstrip") for s in (1.6, 4.3, 7.0, 9.7)] + [(3, s, 0.9, 6.0, 16.6, "vstrip") for s in (1.8, 5.6)] + \
          [(1, 2.6, 0.9, 6.0, 12.0, "vstrip")] + [(2, s, 0.9, 6.0, 16.6, "vstrip") for s in (2.0, 6.0, 10.0)] + \
          [(k, L / 2, L - 1.2, 23.6, 1.8, "louvre") for k, L in ((0, 12.0), (1, 7.5), (2, 12.0), (3, 7.5))]
    flat_block(g, rng, x0, by0, x1, by1, bz, ("m_brick_red", brick), ops=ops, parapet=0.9, wall_slot="m_brick_red", wall_col=brick, seed=811)
    # on the boiler house roof: a long louvred monitor over the boilers, the lift motor room, two extract vents
    mx0, mx1, my0, my1, mz = -9.0, 0.0, 6.2, 8.4, 27.7
    g.box((mx0, my0, bz - 0.1), (mx1, my1, mz), "m_clad_profiled", jit(S.CLAD_GREY, rng, 0.03), skip=("z0",), uvoff=(rng.uniform(0, 2), 0))
    g.box((mx0 - 0.1, my0 - 0.1, mz - 0.02), (mx1 + 0.1, my1 + 0.1, mz + 0.14), "m_alu", tk.ALU_DARK, skip=("z0",))
    for yy, sg in ((my0, -1), (my1, 1)):
        xs = (mx0 + 0.3, mx1 - 0.3) if sg < 0 else (mx1 - 0.3, mx0 + 0.3)      # wound to face out (-Y, then +Y)
        yq = yy + sg * 0.015
        g.quad((xs[0], yq, bz + 0.5), (xs[1], yq, bz + 0.5), (xs[1], yq, mz - 0.25), (xs[0], yq, mz - 0.25), "nosnow_interior", (0.03, 0.03, 0.03))
        for zz in np.arange(bz + 0.62, mz - 0.3, 0.2):
            g.beam((mx0 + 0.3, yy + sg * 0.07, zz), (mx1 - 0.3, yy + sg * 0.07, zz), 0.13, 0.014, "m_alu", tk.ALU_DARK, up=(0, sg * 0.6, 0.8))
        ya, yb = sorted((yy + sg * 0.02, yy + sg * 0.13))
        for xx in np.linspace(mx0 + 0.3, mx1 - 0.3, 6):
            g.box((xx - 0.04, ya, bz + 0.45), (xx + 0.04, yb, mz - 0.2), "m_alu", tk.ALU_DARK)
    g.box((-10.1, 9.0, bz - 0.1), (-8.3, 10.6, bz + 2.6), "m_brick_red", (0.74, 0.6, 0.55), uvoff=(rng.uniform(0, 2), 0), skip=("z0",))
    g.box((-10.16, 8.94, bz + 2.6), (-8.24, 10.66, bz + 2.72), "m_stone_precast", (0.82, 0.81, 0.78), bevel=True)
    g.box((-9.6, 8.96, bz + 0.05), (-8.8, 9.0, bz + 2.1), "m_paint", jit(GREY_DOOR, rng, 0.06))
    for (vx, vy) in ((-3.0, 4.6), (-6.6, 10.0)):
        g.lathe([(0.35, bz - 0.1), (0.35, bz + 1.0), (0.45, bz + 1.05), (0.45, bz + 1.25), (0.0, bz + 1.3)], 12, "m_alu", jit(tk.ALU, rng, 0.04),
                center=(vx, vy, 0.0), cap_ends=False)
    # the turbine hall
    ty0, ty1, tz = -2.5, 3.5, 15.0
    sh = pt.Shell(x0, ty0, x1, ty1, -0.15, tz)
    ops = [(0, 3.8, 5.6, 1.0, 12.0, "curtain"), (0, 8.1, 1.1, 0.0, 2.3, "door"), (0, 10.1, 2.4, 0.0, 4.2, "roller"), (3, 3.0, 0.9, 3.0, 10.0, "vstrip"),
           (1, 3.0, 0.9, 3.0, 10.0, "vstrip")]
    made = [(kind, w, h, sh.opening(k, s, w, z0, h, reveal=0.16)) for (k, s, w, z0, h, kind) in ops]
    sh.build(g, ("m_brick_red", brick), walls=(0, 1, 3), uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.82 + 0.18 * min(max(v[2] / 2.0, 0), 1), cell=2.5,
             bevel=False)
    fill(g, rng, made)
    # brick piers proud of the front: one between the curtain wall and the doors, one wrapping each corner
    for (pa, pb) in ((x0 - 0.06, x0 + 0.54), (-3.8, -3.2), (x1 - 0.54, x1 + 0.06)):
        g.box((pa, ty0 - 0.25, -0.15), (pb, ty0 + 0.02, tz + 0.55), "m_brick_red", (0.74, 0.6, 0.55), uvoff=(rng.uniform(0, 2), 0))
    roof(g, rng, x0, ty0, x1, ty1, tz, parapet=0.6, wall_slot="m_brick_red", wall_col=brick, edges=(0, 1, 3), seed=812)
    for i, (vx, vy) in enumerate(((-6.0, 0.5), (-2.0, 0.5))):
        g.box((vx - 0.8, vy - 0.8, tz - 0.1), (vx + 0.8, vy + 0.8, tz + 1.4), "m_clad_profiled", jit(S.CLAD_GREY, rng, 0.04))
        g.lathe([(0.45, tz + 1.3), (0.45, tz + 3.2), (0.5, tz + 3.25), (0.0, tz + 3.3)], 10, "m_iron", ik.SOOT, center=(vx, vy, 0.0), cap_ends=False)
        g.anchor(f"steam_{'ab'[i]}", (vx, vy, tz + 3.4))
    precipitator(g, rng)
    g.anchor("door", (-1.3, -11.9, 0.0))


def precipitator(g, rng):
    """The electrostatic precipitator between the boiler house and the chimney: a tall clad casing on steel columns, its
    dust hoppers under it, the rapping gear housings along its roof, flue ducts in from the boiler and out to the stack,
    a dust pipe away to the ash silo."""
    px0, px1, py0, py1, pz0, pz1 = 1.9, 4.6, 6.6, 10.6, 12.0, 21.5
    steel = jit(srgb("#3A3632"), rng, 0.05)
    clad = jit(S.CLAD_GREY, rng, 0.03)
    g.box((px0, py0, pz0), (px1, py1, pz1), "m_clad_profiled", clad, uvoff=(rng.uniform(0, 2), 0))
    g.box((px0 - 0.08, py0 - 0.08, pz1 - 0.02), (px1 + 0.08, py1 + 0.08, pz1 + 0.16), "m_alu", tk.ALU_DARK, skip=("z0",))
    for k in range(4):
        yy = py0 + 0.6 + k * (py1 - py0 - 1.2) / 3
        g.box((px0 + 0.5, yy - 0.3, pz1 + 0.1), (px1 - 0.5, yy + 0.3, pz1 + 0.75), "m_clad_profiled", jit(clad, rng, 0.03))
    for (hx0, hx1) in ((px0, (px0 + px1) / 2), ((px0 + px1) / 2, px1)):
        for (hy0, hy1) in ((py0, (py0 + py1) / 2), ((py0 + py1) / 2, py1)):
            cx, cy = (hx0 + hx1) / 2, (hy0 + hy1) / 2
            g.hexa([(cx - 0.18, cy - 0.18, pz0 - 2.2), (cx + 0.18, cy - 0.18, pz0 - 2.2), (cx + 0.18, cy + 0.18, pz0 - 2.2), (cx - 0.18, cy + 0.18, pz0 - 2.2),
                    (hx0 + 0.04, hy0 + 0.04, pz0 + 0.02), (hx1 - 0.04, hy0 + 0.04, pz0 + 0.02), (hx1 - 0.04, hy1 - 0.04, pz0 + 0.02), (hx0 + 0.04, hy1 - 0.04, pz0 + 0.02)],
                   "m_plate_riveted", jit((0.8, 0.78, 0.76), rng, 0.05), skip=("z1",))
            g.box((cx - 0.12, cy - 0.12, pz0 - 2.6), (cx + 0.12, cy + 0.12, pz0 - 2.2), "m_iron", steel, skip=("z1",))
    for xx in (px0 + 0.05, (px0 + px1) / 2, px1 - 0.1):
        for yy in (py0 + 0.05, py1 - 0.05):
            g.box((xx - 0.15, yy - 0.15, -0.05), (xx + 0.15, yy + 0.15, pz0 - 0.01), "m_iron", steel)
    for z in (pz0 - 0.3, 6.0):
        for (a, b) in (((px0 + 0.05, py0 + 0.05), (px1 - 0.05, py0 + 0.05)), ((px0 + 0.05, py1 - 0.05), (px1 - 0.05, py1 - 0.05)),
                       ((px0 + 0.05, py0 + 0.05), (px0 + 0.05, py1 - 0.05)), ((px1 - 0.05, py0 + 0.05), (px1 - 0.05, py1 - 0.05))):
            g.beam((a[0], a[1], z), (b[0], b[1], z), 0.14 if a[1] == b[1] else 0.12, 0.3 if a[1] == b[1] else 0.26, "m_iron", steel, up=Z)
    duct = jit((0.72, 0.7, 0.68), rng, 0.05)
    g.box((1.3, 7.6, 17.6), (px0 + 0.2, 9.6, 21.0), "m_plate_riveted", duct, skip=("x0", "x1"))
    g.box((px1 - 0.2, 7.8, 15.2), (CHIM[0] - 1.6, 9.4, 18.4), "m_plate_riveted", duct, skip=("x0",))
    for xx in (px0 - 0.25, px1 + 0.3):
        y0_, y1_, z0_, z1_ = (7.6, 9.6, 17.6, 21.0) if xx < px0 else (7.8, 9.4, 15.2, 18.4)
        g.box((xx - 0.07, y0_ - 0.07, z0_ - 0.07), (xx + 0.07, y1_ + 0.07, z1_ + 0.07), "m_iron", ik.SOOT)
    ik.pipe(g, [(3.25, 7.1, pz0 - 2.4), (3.4, 4.0, 9.9), (3.7, 2.2, 10.2), (4.0, 1.0, 13.7)], 0.1, jit(srgb("#4A4846"), rng, 0.05))


def coal_plant(g, rng, pad):
    """The coal unloading shed the siding runs through (hoppers under the track), the gallery up from it to the
    junction tower (a bucket elevator inside), the high gallery across into the boiler house's bunker bay."""
    hx0, hx1, hy0, hy1, hz = 6.4, 11.2, P_SIDING - 1.7, P_SIDING + 1.7, 6.0
    sh = pt.Shell(hx0, hy0, hx1, hy1, -0.15, hz)
    holes = [(2.9, 4.6, sh.opening(k, 1.7, 2.9, 0.0, 4.6, reveal=0.12)) for k in (1, 3)]
    louv = [("louvre", 1.8, 0.8, sh.opening(2, 1.2, 1.8, 4.6, 0.8, reveal=0.1))]
    sh.build(g, lambda k, s_, z: ("m_stone_precast", (0.8, 0.79, 0.76)) if z < 1.2 else ("m_clad_profiled", jit(S.CLAD_GREY, rng, 0.02)), zsplit=[1.2],
             uvoff=(rng.uniform(0, 2), 0), cell=2.0, bevel=False)
    for w, h, f in holes:                         # the track openings: a steel lintel over each
        g.push(f)
        g.box((-w / 2 - 0.15, -0.12, h - 0.06), (w / 2 + 0.15, 0.04, h + 0.28), "m_iron", ik.SOOT)
        g.pop()
    fill(g, rng, louv)
    g.box((hx0 - 0.12, hy0 - 0.12, hz), (hx1 + 0.12, hy1 + 0.12, hz + 0.22), "m_alu", tk.ALU_DARK)
    # inside: dark walls and a soffit, so the end openings read as a sooty interior
    g.add([(hx0 + 0.3, hy0 + 0.4, 0.0), (hx1 - 0.3, hy0 + 0.4, 0.0), (hx1 - 0.3, hy0 + 0.4, hz - 0.1), (hx0 + 0.3, hy0 + 0.4, hz - 0.1)], [(3, 2, 1, 0)], "nosnow_interior",
          (0.03, 0.03, 0.03))
    g.add([(hx0 + 0.3, hy1 - 0.4, 0.0), (hx1 - 0.3, hy1 - 0.4, 0.0), (hx1 - 0.3, hy1 - 0.4, hz - 0.1), (hx0 + 0.3, hy1 - 0.4, hz - 0.1)], [(0, 1, 2, 3)], "nosnow_interior",
          (0.03, 0.03, 0.03))
    g.add([(hx0 + 0.3, hy0 + 0.4, hz - 0.1), (hx1 - 0.3, hy0 + 0.4, hz - 0.1), (hx1 - 0.3, hy1 - 0.4, hz - 0.1), (hx0 + 0.3, hy1 - 0.4, hz - 0.1)], [(3, 2, 1, 0)],
          "nosnow_interior", (0.025, 0.025, 0.025))
    g.anchor("loading_a", (8.4, P_SIDING, 2.6))
    # the junction tower
    tx0, tx1, ty0, ty1, tz = 8.2, 11.0, 2.6, 5.4, 15.0
    tsh = pt.Shell(tx0, ty0, tx1, ty1, -0.15, tz)
    made = [("ribbon", 1.6, 0.9, tsh.opening(1, 1.4, 1.6, 12.2, 0.9, reveal=0.1)), ("door", 0.9, 2.1, tsh.opening(0, 2.4, 0.9, 5.0, 2.1, reveal=0.1)),
            ("ribbon", 1.2, 0.9, tsh.opening(3, 1.4, 1.2, 8.4, 0.9, reveal=0.1))]
    tsh.build(g, lambda k, s_, z: ("m_stone_precast", (0.82, 0.81, 0.78)) if z < 2.6 else ("m_clad_profiled", jit(S.CLAD_GREY, rng, 0.02)), zsplit=[2.6],
              uvoff=(rng.uniform(0, 2), 0), cell=2.0, bevel=False)
    fill(g, rng, made)
    g.box((tx0 - 0.1, ty0 - 0.1, tz), (tx1 + 0.1, ty1 + 0.1, tz + 0.25), "m_alu", tk.ALU_DARK)
    col = jit(srgb("#3A3632"), rng, 0.05)
    S.deck(g, 10.15, 1.85, 11.05, ty0, 5.0, rng, col, open_sides=(0, 2))
    S.steel_stair(g, (10.6, -2.2, 0.1), (10.6, 1.85, 5.0), rng, col)
    gcol = jit(srgb("#4A4A48"), rng, 0.04)
    S.conveyor(g, rng, np.array([9.3, hy1 - 0.3, 3.2]), np.array([9.3, ty0 + 0.3, 5.8]), gcol, ground=pad.height)
    S.conveyor(g, rng, np.array([tx0 + 0.3, 4.4, 11.0]), np.array([1.2, 4.4, 11.0]), gcol, ground=pad.height)


def ash_silo(g, rng, pad):
    """The ash silo: a steel cylinder on four legs over a lorry bay, a coned bottom, the ash pipe from the boiler house,
    ash spilt grey under it."""
    cx, cy, r = 4.2, 0.6, 1.5
    z0, z1 = 5.2, 13.0
    for (sx, sy) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        g.box((cx + sx * 1.1 - 0.15, cy + sy * 1.1 - 0.15, -0.1), (cx + sx * 1.1 + 0.15, cy + sy * 1.1 + 0.15, z0 + 0.4), "m_iron", jit(srgb("#3A3632"), rng, 0.05))
    for (a, b) in (((cx - 1.1, cy - 1.1), (cx + 1.1, cy - 1.1)), ((cx + 1.1, cy - 1.1), (cx + 1.1, cy + 1.1)), ((cx + 1.1, cy + 1.1), (cx - 1.1, cy + 1.1)),
                   ((cx - 1.1, cy + 1.1), (cx - 1.1, cy - 1.1))):
        g.beam((a[0], a[1], 4.6), (b[0], b[1], 4.6), 0.14, 0.22, "m_iron", jit(srgb("#3A3632"), rng, 0.05), up=Z)
    g.lathe([(0.25, z0 - 1.6), (r, z0), (r, z1), (r * 0.3, z1 + 0.7), (0.0, z1 + 0.75)], 18, "m_plate_riveted", jit((0.88, 0.86, 0.84), rng, 0.04), center=(cx, cy, 0.0),
            cap_ends=False)
    for zz in np.linspace(z0 + 1.2, z1 - 0.6, 4):
        g.lathe([(r + 0.005, zz - 0.04), (r + 0.04, zz - 0.04), (r + 0.04, zz + 0.04), (r + 0.005, zz + 0.04)], 18, "m_iron", ik.SOOT, center=(cx, cy, 0.0), cap_ends=False)
    ik.pipe(g, [(1.2, 2.6, 12.0), (2.6, 1.8, 12.6), (cx - 0.5, cy + 0.5, z1 + 0.4)], 0.16, jit(srgb("#4A4846"), rng, 0.05))
    ik.heap(g, cx, cy, 1.2, 1.0, 0.12, "m_paving_cinder", (0.62, 0.62, 0.62), seed=82, base=pad.height(cx, cy) - 0.05, rings=4, segs=14, rough=0.3, sink=0.03)


def transformer(g, rng, x, y):
    """A generator transformer: the tank with banks of cooling radiators each side, the conservator on brackets, three
    tall bushings, on a plinth; the busbar duct from the turbine hall into it."""
    col = jit(srgb("#5C6660"), rng, 0.04)
    g.box((x - 1.6, y - 1.2, 0.0), (x + 1.6, y + 1.2, 0.35), "m_stone_concrete", (0.76, 0.75, 0.72), bevel=True)
    g.box((x - 1.0, y - 0.8, 0.3), (x + 1.0, y + 0.8, 2.8), "m_paint", col, bevel=True)
    for sx in (-1, 1):
        for k in range(7):
            yy = y - 0.69 + k * 0.23
            xa, xb = (x - 1.45, x - 0.98) if sx < 0 else (x + 0.98, x + 1.45)
            g.box((xa, yy - 0.03, 0.6), (xb, yy + 0.03, 2.5), "m_paint", jit(col, rng, 0.03))
        g.beam((x + sx * 1.2, y - 0.75, 2.52), (x + sx * 1.2, y + 0.75, 2.52), 0.08, 0.08, "m_paint", col, up=Z)
        g.beam((x + sx * 1.2, y - 0.75, 0.58), (x + sx * 1.2, y + 0.75, 0.58), 0.08, 0.08, "m_paint", col, up=Z)
    for bx in (x - 0.6, x + 0.6):
        g.box((bx - 0.06, y + 0.3, 2.75), (bx + 0.06, y + 0.6, 3.0), "m_paint", col)
    g.push(vg.frame((x, y + 0.45, 3.2), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, -0.85), (0.27, -0.85), (0.3, -0.8), (0.3, 0.8), (0.27, 0.85), (0.0, 0.85)], 12, "m_paint", col)
    g.pop()
    for k in range(3):
        bx = x - 0.6 + k * 0.6
        g.lathe([(0.12, 2.75)] + [(0.18 if i % 2 else 0.13, 2.9 + i * 0.12) for i in range(10)] + [(0.05, 4.1), (0.0, 4.15)], 10, "m_matte",
                jit(srgb("#7A5A44"), rng, 0.05), center=(bx, y - 0.3, 0.0), cap_ends=False)
    # the isolated-phase busbar duct from the generator in the turbine hall
    g.box((x - 0.45, y + 0.78, 2.0), (x + 0.45, -2.45, 2.6), "m_alu", jit(srgb("#7E8480"), rng, 0.04))
    g.box((x - 0.1, -3.6, -0.1), (x + 0.1, -3.4, 2.0), "m_iron", jit(srgb("#3A3632"), rng, 0.05))


def insulators(g, rng, a, b, n=8):
    """A string of porcelain discs from a to b."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    L = float(np.linalg.norm(d))
    zdir = d / L
    xdir = np.cross(zdir, Z) if abs(zdir[2]) < 0.9 else np.array([1.0, 0, 0])
    xdir /= np.linalg.norm(xdir)
    g.push(vg.frame(a, xdir, np.cross(zdir, xdir), zdir))
    prof = [(0.0, 0.0)]
    for i in range(n):
        z = L * (i + 0.5) / n
        prof += [(0.03, z - 0.04), (0.13, z - 0.012), (0.13, z + 0.012), (0.03, z + 0.03)]
    prof += [(0.0, L)]
    g.lathe(prof, 8, "m_matte", jit(srgb("#7A5A44"), rng, 0.04))
    g.pop()


def gantry(g, rng, x0, x1, y, h, col):
    """A lattice steel gantry of the switching compound: two lattice columns and a lattice beam."""
    for x in (x0, x1):
        for (dx, dy) in ((-0.25, -0.25), (0.25, -0.25), (0.25, 0.25), (-0.25, 0.25)):
            g.beam((x + dx, y + dy, -0.1), (x + dx * 0.6, y + dy * 0.6, h + 0.8), 0.06, 0.06, "m_iron", col, up=(1, 0, 0))
        for k in range(int(h / 0.9)):
            z = k * 0.9
            for sy in (-1, 1):
                g.beam((x - 0.24, y + sy * 0.24, z), (x + 0.24, y + sy * 0.24, z + 0.9), 0.03, 0.03, "m_iron", col, up=(0, 1, 0))
            g.beam((x + 0.24, y - 0.24, z + 0.45), (x + 0.24, y + 0.24, z + 0.9), 0.03, 0.03, "m_iron", col, up=(1, 0, 0))
    for dz in (0.0, 0.8):
        for sy in (-1, 1):
            g.beam((x0, y + sy * 0.2, h + dz), (x1, y + sy * 0.2, h + dz), 0.06, 0.06, "m_iron", col, up=Z)
    n = int((x1 - x0) / 0.8)
    for k in range(n):
        xa, xb = x0 + k * (x1 - x0) / n, x0 + (k + 1) * (x1 - x0) / n
        for sy in (-1, 1):
            g.beam((xa, y + sy * 0.2, h), (xb, y + sy * 0.2, h + 0.8), 0.03, 0.03, "m_iron", col, up=(0, 1, 0))


def compound(g, rng, pad):
    """The transformer compound: gravel within a palisade, two transformers, two gantries with the conductors strung
    between them on strain insulators and droppers down to the bushings; the switch house beside it."""
    x0, x1, y0, y1 = -10.6, -2.7, -8.0, -3.0
    gp = ik.Pad(x0, x1, y0, y1, z=0.15, step=0.6, seed=83, relief=0.012, water=(0.4, 0.4, 0.42))
    gp.build(g, "m_paving_gravel", (0.62, 0.62, 0.6), var=0.15, wet=0.3)
    T = ((-8.2, -5.5), (-4.6, -5.5))
    for (tx, ty) in T:
        transformer(g, rng, tx, ty)
    col = jit(srgb("#6A6E6C"), rng, 0.04)
    gy0, gy1, h = -7.3, -3.85, 7.0
    gantry(g, rng, -10.2, -3.0, gy0, h, col)
    gantry(g, rng, -10.2, -3.0, gy1, h, col)
    wire = srgb("#6A6E70")
    for (tx, ty) in T:
        for k in range(3):
            bx = tx - 0.6 + k * 0.6
            insulators(g, rng, (bx, gy0 + 0.25, h - 0.1), (bx, gy0 + 1.05, h - 0.25), n=7)
            insulators(g, rng, (bx, gy1 - 0.25, h - 0.1), (bx, gy1 - 1.05, h - 0.25), n=7)
            mid = (bx, (gy0 + gy1) / 2, h - 0.75)
            ik.rope(g, [(bx, gy0 + 1.05, h - 0.25), (bx, gy0 + 1.6, h - 0.55), mid, (bx, gy1 - 1.6, h - 0.55), (bx, gy1 - 1.05, h - 0.25)], r=0.016, col=wire)
            ik.rope(g, [mid, (bx, ty - 0.1, (h + 4.1) / 2), (bx, ty - 0.3, 4.15)], r=0.014, col=wire)
    zf = lambda x, y: 0.1
    palisade(g, (x0, y0), (x1, y0), rng, zf, h=2.2)
    palisade(g, (x0, y0), (x0, y1), rng, zf, h=2.2, first=False)
    palisade(g, (x1, y0), (x1, y1), rng, zf, h=2.2, first=False)
    flat_block(g, rng, 1.5, -7.6, 5.4, -3.6, 6.0, ("m_brick_red", (0.82, 0.7, 0.64)),
               ops=[(0, 1.0, 1.1, 0.0, 2.3, "door"), (0, 2.8, 1.6, 3.2, 1.6, "ribbon"), (1, 2.6, 2.6, 3.2, 1.6, "ribbon"), (3, 2.0, 2.6, 3.2, 1.6, "ribbon")],
               wall_col=(0.82, 0.7, 0.64), seed=814, parapet=0.5)


def cable_drum(g, rng, x, y, z, axis="y"):
    """A wooden cable drum: two plank flanges, the core wound with black cable; standing on its rims or lying flat."""
    r, hw = 0.7, 0.36
    if axis == "y":
        g.push(vg.frame((x, y, z + r - 0.02), (1, 0, 0), (0, 0, 1), (0, -1, 0)))
    else:
        g.push(vg.translate(x, y, z + hw - 0.02))
    wood = jit(srgb("#7A6650"), rng, 0.08)
    for sz in (-1, 1):
        g.lathe([(0.0, sz * hw), (r, sz * hw), (r, sz * (hw - 0.05)), (0.0, sz * (hw - 0.05))], 16, "m_timber_bare", wood)
    g.lathe([(0.48, -hw + 0.05), (0.52, -0.1), (0.52, 0.1), (0.48, hw - 0.05)], 16, "m_matte", srgb("#161616"), cap_ends=False)
    g.pop()


def build_power_station(seed=1961):
    """industry_power_station_1960_a: a compact coal-fired power station of about 1960 on 3 x 3 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = ps_yard(g, rng)
    z = pad.height(0.0, P_SIDING) - 0.02
    rt = ik.siding(g, -11.0, 11.45, P_SIDING, z, rng, stop="x0")
    mineral_wagon(g, 8.4, P_SIDING, rt, rng, load=True)
    mineral_wagon(g, 2.45, P_SIDING, rt, rng, load=True)
    mineral_wagon(g, -6.0, P_SIDING, rt, rng, load=False)
    for (ya, yb) in ((P_SIDING - 0.62, P_SIDING + 0.62), (P_SIDING - 1.3, P_SIDING - 0.78), (P_SIDING + 0.78, P_SIDING + 1.3)):
        g.box((-2.2, ya, rt - 0.12), (-0.4, yb, rt - 0.02), "m_timber_bare", jit(srgb("#6A5E4E"), rng, 0.08))
    boiler_and_turbine(g, rng)
    S.concrete_stack(g, rng, CHIM[0], CHIM[1], 70.0, 2.0, 1.4, name="chimney_a")
    g.box((CHIM[0] - 2.4, CHIM[1] - 2.4, -0.1), (CHIM[0] + 2.4, CHIM[1] + 2.4, 0.6), "m_stone_concrete", (0.76, 0.75, 0.72), bevel=True)
    coal_plant(g, rng, pad)
    ash_silo(g, rng, pad)
    compound(g, rng, pad)
    # the fuel oil tank for lighting up the boilers, on its plinth
    g.box((5.6, -6.8, -0.1), (8.4, -4.0, 0.25), "m_stone_concrete", (0.74, 0.73, 0.7), bevel=True)
    g.lathe([(1.1, 0.2), (1.1, 2.6), (0.95, 2.75), (0.0, 2.8)], 16, "m_paint", jit(srgb("#5A5C56"), rng, 0.05), center=(7.0, -5.4, 0.0), cap_ends=False)
    for (dx, dy, axis) in ((6.4, -2.9, "y"), (7.5, -1.7, "z")):
        cable_drum(g, rng, dx, dy, pad.height(dx, dy), axis)
    ik.heap(g, 8.4, P_SIDING, 2.0, 1.0, 0.14, "m_coal", (0.85, 0.85, 0.85), seed=84, base=pad.height(8.4, P_SIDING) - 0.05, rings=5, segs=18, rough=0.3, sink=0.04)
    palisade(g, (11.15, -7.6), (11.15, 1.6), rng, pad.height)
    P = []
    pr = random.Random(seed + 9)
    zf = pad.height
    ik.weeds_along(P, (11.0, -7.4), (11.0, 1.4), pr, zf, every=1.3, side=-1, big=0.1, skip=0.45)
    ik.weeds_along(P, (-10.8, P_SIDING + 1.35), (5.8, P_SIDING + 1.35), pr, zf, every=1.4, off=(0.0, 0.2), side=-1, big=0.05, skip=0.6)
    ik.weeds_along(P, (-10.8, -8.2), (-2.9, -8.2), pr, zf, every=1.2, side=-1, big=0.05, skip=0.5)
    ik.weeds_ring(P, CHIM[0], CHIM[1], 2.6, pr, zf, n=6, big=0.1)
    return {"main": g, "parts": [], "plants": P, "age": 0.6}


ASSETS = {}

ASSETS["industry_colliery_1960_a"] = dict(
    build=build_colliery, category="building", footprint=[3, 3], footprint_m=[24.0, 24.0], age=0.65, bevel=0.008, strict=True,
    extra=dict(industry="colliery", era="concrete_and_sodium", years=[1960, 0], cargo={"produces": ["coal"]}),
    cam={"far": dict(shot=(170.0, 135.0, 1.4, 40.0), target=(0, 0, 6.0)), "near": dict(shot=(52.0, 85.0, 2.0, 28.0), target=(0.0, -3.0, 7.0))},
    notes="Colliery of the nationalised industry, about 1960, on 3 x 3 tiles: a steel tower headgear over the shaft (box legs braced in "
          "stages, a sheave deck at 20 m with two big sheave wheels: one rotor mesh, industry_colliery_1960_a_sheave, used twice, turning "
          "opposite ways about +X at 'at'), a clad heapstead round the shaft top, the brick winding engine house behind with the ropes going "
          "into its front (steam_a, its vent), a fan house with its flared evase (steam_b), pithead baths and canteen in buff brick with a stair "
          "tower carrying the boiler flue (chimney_a), a concrete car park with bicycles against the baths, the clad coal preparation plant "
          "(washery) fed by a gallery from the heapstead, a gallery from it down into a rapid-loading bunker over the siding (loading_a) "
          "with a loaded steel mineral wagon under it, a small shaped spoil tip along the back half grassed over, a boiler-coal heap, the "
          "stock ground in front of the washery where the engine stacks coal (pile_coal_0..5), a level crossing where the road comes in over "
          "the siding (door)." + _N)

ASSETS["industry_power_station_1960_a"] = dict(
    build=build_power_station, category="building", footprint=[3, 3], footprint_m=[24.0, 24.0], age=0.6, bevel=0.008, strict=True,
    extra=dict(industry="power_station", era="concrete_and_sodium", years=[1960, 0], cargo={"accepts": ["coal"]}),
    cam={"far": dict(shot=(260.0, 135.0, 1.4, 40.0), target=(0, 0, 14.0)), "near": dict(shot=(60.0, 85.0, 2.0, 28.0), target=(-2.0, -4.0, 9.0))},
    notes="Compact coal-fired power station of about 1960 on 3 x 3 tiles: a brick boiler house 26 m high with long vertical strips of "
          "patent glazing and a louvred top storey, the turbine hall in front with a curtain-wall bay, brick piers and a loading door, vents "
          "on its roof (steam_a, steam_b), a 70 m concrete chimney with red and white bands (chimney_a) fed by a flue duct on a trestle, the "
          "coal unloading shed the siding runs through (loading_a, a loaded wagon inside), a gallery up to a junction tower and a high "
          "gallery across into the boiler house, an ash silo on legs, the transformer compound (two transformers with busbar ducts from the "
          "turbine hall, two lattice gantries with the conductors strung on strain insulators and dropped to the bushings, gravel within a "
          "palisade), a brick switch house, a fuel oil tank. Its cooling towers are the separate industry_power_1965_tower_a, placed beside "
          "it. Gate at the front middle over a level crossing (door)." + _N)
