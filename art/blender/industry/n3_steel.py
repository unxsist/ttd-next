"""Night 3: the iron and steel chain. An iron ore mine, an ironworks with its blast furnaces, a works that makes goods from
the steel, each in an early (about 1890-1900) and a modern variant.

Built on the industry kit (ik), the town kit (tk) and the village kit (vg, parts, roof), so the brick, slate, iron and
grime are the 1905 industries' own. New slots, through ik.slot() (the night's GPT textures land during the night; until
then they are flat colours):
  m_ore_iron         iron ore lying in heaps, bins and wagons: red-brown, no weathering of its own (matte grime only)
  m_plate_riveted    riveted, rusted steel plate: furnace and stove shells (plain grime: the photograph carries the rust)
  m_paving_steelyard the steelworks' and mine's yard (weathers as paving)
  m_clad_profiled    profiled steel cladding of the modern sheds, levelled grey, coloured by the tint
  m_coil_ends, m_plate_stack   the ends of a stack of steel coils, the edges of a stack of plate
Coke is m_coal tinted silver-grey; slag is m_coal_spoil tinted near black.
"""
import math
import os
import random

import numpy as np

import ik
import tk
from ik import Z, jit, srgb, mats, vg, pt, rf
import colliery as C
import more

# ---------------------------------------------------------------- slots

_N3 = os.path.join(ik.ROOT, "art", "2d", "night3")


ik.slot("glass_cab", tex=None, tile=1.0, rough=0.06, flat=(0.04, 0.05, 0.06), alpha=0.3)   # machines' cab glass (industry decay leaves it)

def _n3(*keys):
    """The night-3 texture folder whose name holds all the keys (the 2D work names them), or None."""
    if os.path.isdir(_N3):
        for d in sorted(os.listdir(_N3)):
            if all(k in d for k in keys) and os.path.isdir(os.path.join(_N3, d)):
                return d
    return None


ORE = srgb("#7A4632")            # haematite ore, damp: red-brown
ORE_DUST = (0.86, 0.66, 0.56)     # the multiplier red ore dust lays on a yard
PLATE = srgb("#4C4440")           # riveted steel plate gone rusty and sooted
COKE = (0.62, 0.62, 0.64)         # tint of m_coal: coke is a silvery grey-black
SLAG = (0.42, 0.41, 0.42)         # tint of m_coal_spoil: furnace slag

ik.slot("m_ore_iron", "industry_ore_heap", tile=2.2, rough=(0.88, -0.05, 0.03), flat=ORE, normal=1.2)
# riveted plate: its photograph carries the rust, so it weathers as plain grime (an m_iron_* name would rust it twice)
ik.slot("m_plate_riveted", "industry_plate_riveted", tile=2.6, rough=(0.62, -0.06, 0.05), flat=PLATE, normal=0.8)
ik.slot("m_paving_steelyard", "industry_yard_steelworks", tile=4.5, rough=(0.9, -0.05, 0.03), flat=srgb("#4A4542"), normal=1.0)
# profiled steel cladding: levelled grey so each building's vertex tint gives it its own colour (green, blue, cream)
ik.slot("m_clad_profiled", "industry_cladding_profiled", tile=3.2, rough=(0.55, -0.05, 0.04), flat=srgb("#7E8677"), normal=0.9, mean="#8A8C88", sat=0.15)
ik.slot("m_coil_ends", "industry_steel_coil_ends", tile=3.0, rough=(0.5, -0.06, 0.05), flat=srgb("#595552"), normal=1.0)
ik.slot("m_plate_stack", "industry_steel_plate_stack", tile=2.0, rough=(0.55, -0.06, 0.05), flat=srgb("#53504E"), normal=1.0)

_N = (" Front (-Y) is the gate and the road or siding side. Origin at the middle of the footprint on the levelled yard (z = 0). Vertex "
      "colour RGB is the tint and must multiply base colour. The yard's own ground is part of the mesh and covers the whole footprint a "
      "few cm proud, its rim sunk 7 cm below z = 0; puddles are flat sheets on slot glass_water_puddle set into hollows of it.")


# ---------------------------------------------------------------- helpers

def house(g, rng, x0, y0, x1, y1, zp, pitch, axis, ops=(), roof="slate", tint=(0.86, 0.86, 0.9), soot=0.8, seed=0, quoins=True, hip=(0.0, 0.0),
          dust=None, story=None, plinth=0.7):
    """A brick industrial building: shell, openings, stone plinth band, quoins, a slate course roof (tk.course_roof: real
    lapped courses at a thousand triangles, not the village's slate-by-slate roof) and downpipes. ops: [(wall, s, w, z0, h,
    kind)] kind = "arch" (iron-framed many-paned window), "dark" (an open doorway with the dark inside), "door" (plank doors,
    shut) or "doorop" (one leaf open). Returns (roof piece, shell)."""
    roofp, sh = C._building(x0, y0, x1, y1, zp, pitch, axis, seed, hip=hip, story=story)
    made = []
    for (k, s, w, z0, h, kind) in ops:
        if kind == "arch":
            made.append((kind, w, h, sh.opening(k, s, w, z0, h, arch="seg", rise=w * 0.18, arch_n=8, reveal=0.32)))
        else:
            made.append((kind, w, h, sh.opening(k, s, w, z0, h, arch="seg", rise=0.25, arch_n=8, reveal=0.35)))

    def shade(v):
        t = min(max(v[2] / 1.6, 0.0), 1.0)
        up = min(max((v[2] - zp + 1.0) / 1.5, 0.0), 1.0)
        return (0.74 + 0.26 * t * t * (3 - 2 * t)) * (1.0 - (1.0 - soot) * up)
    sh.build(g, lambda k, s_, z: ("m_brick_red", (0.86, 0.84, 0.82) if z < plinth else (1.0, 1.0, 1.0)), clip=roofp.wall_clip(), zsplit=[plinth, zp],
             uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.0)
    pt.band(g, sh, plinth, 0.12, 0.04, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04))
    if quoins:
        pt.quoins(g, sh, corners=(0, 1, 2, 3), z0=plinth + 0.12, z1=zp - 0.05, col=jit(srgb("#B9B2A2"), rng, 0.04))
    rslot = "m_roof_slate" if roof == "slate" else "m_corrugated"
    if axis == "x":
        tk.course_roof(g, x0, x1, y0, y1, zp, pitch, rng, slot=rslot, col=tint, oh=0.3, verge=0.25)
        eaves = [((x0, y0), (x1, y0), (0, -1)), ((x0, y1), (x1, y1), (0, 1))]
    else:
        tk.course_roof_y(g, x0, x1, y0, y1, zp, pitch, rng, slot=rslot, col=tint, oh=0.3, verge=0.25)
        eaves = [((x0, y0), (x0, y1), (-1, 0)), ((x1, y0), (x1, y1), (1, 0))]
    for (a, b, out) in eaves:
        L = math.dist(a, b)
        if L > 4.0:
            p = (a[0] + (b[0] - a[0]) * 0.04 + out[0] * 0.2, a[1] + (b[1] - a[1]) * 0.04 + out[1] * 0.2)
            pt.downpipe(g, (p[0], p[1], zp - 0.1), (a[0] + (b[0] - a[0]) * 0.04, a[1] + (b[1] - a[1]) * 0.04), kick=out)
    for kind, w, h, f in made:
        g.push(f)
        if kind == "arch":
            ik.arched_window(g, w, h, w * 0.18, rng, nx=max(2, int(w / 0.45)), nz=max(3, int(h / 0.55)), broken=0.07)
        elif kind == "dark":
            g.add([(-w / 2, 1.6, -0.05), (w / 2, 1.6, -0.05), (w / 2, 1.6, h + 0.4), (-w / 2, 1.6, h + 0.4)], [(0, 1, 2, 3)], "nosnow_interior", (0.025, 0.022, 0.02))
        else:
            more._big_door(g, w, h, rng, (0.5, 0.46, 0.42), open_deg=(0, 0) if kind == "door" else (0, 80))
            if kind == "doorop":
                g.add([(-w / 2, 1.6, -0.05), (w / 2, 1.6, -0.05), (w / 2, 1.6, h + 0.4), (-w / 2, 1.6, h + 0.4)], [(0, 1, 2, 3)], "nosnow_interior", (0.025, 0.022, 0.02))
        g.pop()
    return roofp, sh


def girder(g, a, b, depth, up, col, rng, w=0.14, panel=1.4, slot="m_iron"):
    """A riveted lattice girder from a to b: top and bottom chords, verticals and alternating diagonals in one plane."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    up = np.asarray(up, float)
    up = up / np.linalg.norm(up)
    L = np.linalg.norm(b - a)
    t = (b - a) / L
    side = np.cross(t, up)
    for z in (0.0, depth):
        g.beam(a + up * z, b + up * z, w, w * 0.9, slot, jit(col, rng, 0.03), up=up)
    n = max(1, int(round(L / panel)))
    for i in range(n + 1):
        p = a + t * (L * i / n)
        g.beam(p + up * 0.05, p + up * (depth - 0.05), w * 0.55, w * 0.55, slot, col, up=side)
        if i < n:
            q = a + t * (L * (i + 1) / n)
            if i % 2:
                g.beam(p + up * 0.05, q + up * (depth - 0.05), w * 0.4, w * 0.4, slot, col, up=side)
            else:
                g.beam(p + up * (depth - 0.05), q + up * 0.05, w * 0.4, w * 0.4, slot, col, up=side)


def tower_frame(g, cx, cy, half, z0, z1, rng, col, levels=5, post=0.26, slot="m_iron"):
    """A four-post braced steel tower (a lift tower, a headframe's legs): posts, girts at each level, X bracing per face."""
    zs = np.linspace(z0, z1, levels + 1)
    c = [(cx - half, cy - half), (cx + half, cy - half), (cx + half, cy + half), (cx - half, cy + half)]
    for (x, y) in c:
        g.beam((x, y, z0 - 0.15), (x, y, z1), post, post, slot, jit(col, rng, 0.04), up=(1, 0, 0))
        g.box((x - post, y - post, z0 - 0.15), (x + post, y + post, z0 + 0.35), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)
    for i, z in enumerate(zs[1:]):
        for k in range(4):
            p, q = c[k], c[(k + 1) % 4]
            g.beam((p[0], p[1], z), (q[0], q[1], z), 0.16, 0.2, slot, col, up=Z)
            za = zs[i] + 0.15
            if (i + k) % 2:
                p, q = q, p
            g.beam((p[0], p[1], za), (q[0], q[1], z - 0.12), 0.07, 0.07, slot, col, up=Z)


def railing(g, pts, z, rng, col, h=1.05, post_every=1.4):
    """An iron handrail round a platform edge (pts: x, y polyline at deck level z; each corner post once)."""
    closed = math.dist(pts[0], pts[-1]) < 1e-6
    for j, (a, b) in enumerate(zip(pts[:-1], pts[1:])):
        L = math.dist(a, b)
        n = max(1, int(L / post_every))
        for i in range(n + 1):
            if i == 0 and (j > 0 or closed):
                continue
            x = a[0] + (b[0] - a[0]) * i / n
            y = a[1] + (b[1] - a[1]) * i / n
            g.beam((x, y, z), (x, y, z + h), 0.045, 0.045, "m_iron", col, up=(1, 0, 0))
        for zz in (h * 0.5, h):
            g.beam((a[0], a[1], z + zz), (b[0], b[1], z + zz), 0.04, 0.04, "m_iron", col, up=Z)


def deck(g, x0, y0, x1, y1, z, rng, col, slot="m_iron", t=0.12, rail=True, open_sides=()):
    """A steel-plated platform with its edge beams and a handrail on the edges not listed in open_sides (0 = -Y, 1 = +X,
    2 = +Y, 3 = -X). The rail runs as one polyline from the open side round, so no corner post is doubled."""
    g.box((x0, y0, z - t), (x1, y1, z), slot, jit(col, rng, 0.04))
    g.box((x0 + 0.1, y0 + 0.1, z - t - 0.3), (x1 - 0.1, y1 - 0.1, z - t), "nosnow_under", (0.2, 0.19, 0.18))
    if rail:
        corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        if not open_sides:
            railing(g, corners + [corners[0]], z, rng, col)
            return
        k0 = (open_sides[0] + 1) % 4
        run = [corners[k0]]
        for i in range(4):
            k = (k0 + i) % 4
            if k in open_sides:
                if len(run) > 1:
                    railing(g, run, z, rng, col)
                run = [corners[(k + 1) % 4]]
            else:
                run.append(corners[(k + 1) % 4])
        if len(run) > 1:
            railing(g, run, z, rng, col)


def ring_pipe(g, cx, cy, z, r, pr, col, segs=24, slot="m_plate_riveted"):
    """A pipe bent round in a ring (a bustle main)."""
    path = [(cx + r * math.cos(2 * math.pi * i / segs), cy + r * math.sin(2 * math.pi * i / segs), z) for i in range(segs + 1)]
    g.tube(path, pr, slot, col, segs=10, caps=False)


def ore_wagon(g, x, y, rt, rng, load=True, axis="x"):
    """A side-tipping ore wagon of the 1890s: the five-plank wagon with a heaped load of ore."""
    ik.wagon(g, x, y, rt, rng, load="empty", body_col=jit(srgb("#5A3A2E"), rng, 0.08), axis=axis)
    if load:
        L, W = 4.88, 2.24
        g.push(vg.translate(x, y, rt) @ (vg.rot_z(0) if axis == "x" else vg.rot_z(90)))
        ik.load(g, -L / 2 + 0.07, L / 2 - 0.07, -W / 2 + 0.05, W / 2 - 0.05, 1.02 + 0.93 - 0.14, 0.42, "m_ore_iron", (0.92, 0.92, 0.92), seed=rng.randrange(9999), n=8)
        g.pop()


def red_dust(cx, cy, r, k=0.7):
    """A pad tint: red ore dust strongest within r of (cx, cy)."""
    def fn(X, Y):
        f = ik.smooth(1.0 - np.hypot(X - cx, Y - cy) / r) * k
        return np.stack([1.0 - f * (1 - ORE_DUST[0]), 1.0 - f * (1 - ORE_DUST[1]), 1.0 - f * (1 - ORE_DUST[2])], 1)
    return fn


def piles(g, cargo, xs, ys, zfn):
    """Anchors pile_<cargo>_0..N for the engine's stock loads (Engine C draws one load per anchor, its length along the
    asset's Y): a neat block on clear level yard, each the centre of one 3.2 m x 2.2 m load at the yard surface."""
    i = 0
    for y in ys:
        for x in xs:
            g.anchor(f"pile_{cargo}_{i}", (round(x, 3), round(y, 3), round(float(zfn(x, y)), 3)))
            i += 1
    return i


# ================================================================ the iron ore mine of 1890

MINE_SHEAVE = "industry_ironmine_1890_a_sheave"
M_SX, M_SY = -5.0, 0.6            # shaft centre
M_R = 1.35                         # sheave radius
M_ZAX = 14.2                       # sheave axle height
M_YAX = M_SY + M_R                 # ropes hang from the front of the wheels into the shaft
M_XS = (M_SX - 0.75, M_SX + 0.75)
M_ZBANK = 4.2


def mine_sheave(seed=11):
    """A sheave wheel of the steel headgear: a grooved rim, six double spokes, a hub. Turns about X."""
    g = vg.Geo(seed)
    rng = random.Random(seed)
    R = M_R
    g.push(vg.frame((0, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    col = jit(srgb("#2E2C2A"), rng, 0.05)
    g.lathe([(R - 0.12, -0.065), (R + 0.045, -0.075), (R + 0.045, -0.045), (R - 0.025, -0.012), (R - 0.025, 0.012), (R + 0.045, 0.045), (R + 0.045, 0.075),
             (R - 0.12, 0.065), (R - 0.12, -0.065)], 36, "m_iron", col, cap_ends=False)
    for k in range(6):
        a = 2 * math.pi * (k + 0.5) / 6
        c, s = math.cos(a), math.sin(a)
        for dz in (-0.05, 0.05):
            g.beam((0.2 * c, 0.2 * s, dz), ((R - 0.1) * c, (R - 0.1) * s, dz * 0.5), 0.06, 0.05, "m_iron", jit(col, rng, 0.04), up=(0, 0, 1), taper=0.75)
    g.lathe([(0.0, -0.18), (0.22, -0.18), (0.24, -0.13), (0.24, 0.13), (0.22, 0.18), (0.0, 0.18)], 12, "m_iron", col)
    g.lathe([(0.0, -0.5), (0.075, -0.5), (0.075, 0.5), (0.0, 0.5)], 8, "m_iron", jit(ik.RUST, rng, 0.05))
    g.pop()
    return g


def mine_headgear(g, rng):
    """Steel headgear of riveted box legs: four battered legs over the shaft braced at three stages, two back legs raking
    to the winding house, the sheave deck with its handrail, a ladder, the ropes, a cage at the bank."""
    col = jit(srgb("#3A3633"), rng, 0.04)
    zt = M_ZAX - 0.7
    top = {(sx, sy): np.array([M_SX + sx * 1.15, M_YAX + (-1.5 if sy < 0 else 0.9), zt]) for sx in (-1, 1) for sy in (-1, 1)}
    foot = {(sx, sy): np.array([M_SX + sx * 1.9, (M_SY - 2.1 if sy < 0 else M_SY + 2.5), -0.1]) for sx in (-1, 1) for sy in (-1, 1)}
    for k in top:
        g.beam(foot[k], top[k], 0.32, 0.32, "m_plate_riveted", jit(col, rng, 0.05), up=(1, 0, 0))
        g.box(foot[k] + (-0.45, -0.45, -0.12), foot[k] + (0.45, 0.45, 0.5), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)

    def at(k, z):
        f, t = foot[k], top[k]
        return f + (t - f) * (z - f[2]) / (t[2] - f[2])
    levels = [M_ZBANK - 0.2, 8.0, 11.2, zt - 0.25]
    faces = (((-1, -1), (1, -1)), ((-1, 1), (1, 1)), ((-1, -1), (-1, 1)), ((1, -1), (1, 1)))
    for z in levels:
        for (a, b) in faces:
            g.beam(at(a, z), at(b, z), 0.14, 0.2, "m_iron", col, up=Z)
    for i in range(len(levels) - 1):
        za, zb = levels[i], levels[i + 1]
        for (a, b) in faces:
            g.beam(at(a, za + 0.1), at(b, zb - 0.1), 0.07, 0.07, "m_iron", col, up=Z)
            g.beam(at(b, za + 0.1), at(a, zb - 0.1), 0.07, 0.07, "m_iron", col, up=Z)
    for sx in (-1, 1):
        a = np.array([M_SX + sx * 1.0, M_YAX + 0.7, zt - 0.3])
        b = np.array([M_SX + sx * 1.6, 7.6, -0.1])
        g.beam(a, b, 0.3, 0.3, "m_plate_riveted", jit(col, rng, 0.05), up=(1, 0, 0))
        g.box(b + (-0.45, -0.45, -0.12), b + (0.45, 0.45, 0.5), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)
        for f in (0.33, 0.66):
            p = a + (b - a) * f
            g.beam(p, at((sx, 1), p[2]), 0.08, 0.12, "m_iron", col, up=Z)
    px0, px1, py0, py1 = M_SX - 1.5, M_SX + 1.5, M_YAX - 1.75, M_YAX + 1.15
    for k in range(int((px1 - px0) / 0.3)):
        xa = px0 + k * 0.3
        if any(abs(xa + 0.15 - xs) < 0.24 for xs in M_XS):
            continue
        g.box((xa + 0.01, py0, zt), (xa + 0.29, py1, zt + 0.04), "m_iron", jit(col, rng, 0.06))
    for xs in M_XS:
        for sx in (-1, 1):
            g.box((xs + sx * 0.5 - 0.12, M_YAX - 0.2, zt + 0.04), (xs + sx * 0.5 + 0.12, M_YAX + 0.2, M_ZAX - 0.06), "m_iron", jit(ik.SOOT, rng, 0.05), bevel=True)
        g.beam((xs - 0.55, M_YAX, M_ZAX), (xs + 0.55, M_YAX, M_ZAX), 0.1, 0.1, "m_iron", ik.SOOT, up=Z)
    railing(g, [(px0, py0), (px1, py0), (px1, py1), (px0, py1), (px0, py0)], zt + 0.04, rng, col)
    k = (1, -1)
    pt.ladder(g, at(k, M_ZBANK + 0.1) + (0.35, -0.2, 0), at(k, zt) + (0.35, -0.2, 0.95), rng, w=0.42)
    # ropes from the winding drum (in the house's gable at y = 7.6, z = 6.4) over the wheels and down the shaft
    for i, xs in enumerate(M_XS):
        R = M_R - 0.01
        P = np.array([7.6, 6.4])
        d = P - np.array([M_YAX, M_ZAX])
        a0 = math.atan2(d[1], d[0]) + math.acos(R / np.linalg.norm(d))
        arc = [(xs, M_YAX + R * math.cos(a), M_ZAX + R * math.sin(a)) for a in np.linspace(a0, math.radians(180), 8)]
        ik.rope(g, [(xs, 7.6, 6.4)] + arc[:1])
        ik.rope(g, arc)
        zc = M_ZBANK + 2.3 if i == 0 else M_ZBANK - 0.5
        ik.rope(g, [arc[-1], (xs, M_YAX - R, zc)])
    cx = M_XS[0]
    cc = jit(srgb("#34312E"), rng, 0.05)
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((cx + sx * 0.55 - 0.04, M_SY + sy * 0.48 - 0.04, M_ZBANK), (cx + sx * 0.55 + 0.04, M_SY + sy * 0.48 + 0.04, M_ZBANK + 2.15), "m_iron", cc)
    g.box((cx - 0.62, M_SY - 0.54, M_ZBANK + 2.15), (cx + 0.62, M_SY + 0.54, M_ZBANK + 2.23), "m_iron", cc)
    for sx in (-1, 1):
        ik.rope(g, [(cx + sx * 0.45, M_SY, M_ZBANK + 2.23), (cx, M_SY, M_ZBANK + 2.3)], r=0.014)
    for xs in M_XS:
        for sy in (-1, 1):
            g.box((xs - 0.06, M_SY + sy * 0.6 - 0.05, M_ZBANK - 0.3), (xs + 0.06, M_SY + sy * 0.6 + 0.05, zt - 0.3), "m_timber_bare", jit(ik.TIMBER, rng, 0.06))


def mine_bank(g, rng):
    """The bank: a timber deck at 4.2 m round the shaft on trestles, a gantry carrying the tub way forward to the ore bins
    over the loading road and right to the kilns' charging level, tubs of ore on it."""
    tim = "m_timber_bare"
    col = (0.55, 0.45, 0.4)          # pitch pine gone red with ore dust
    x0, x1, y0, y1 = M_SX - 3.2, M_SX + 2.6, M_SY - 2.6, M_SY + 2.2
    z = M_ZBANK
    for k in range(int((x1 - x0) / 0.28)):
        xa = x0 + k * 0.28
        if M_SX - 1.4 < xa + 0.14 < M_SX + 1.4 and M_SY - 0.9 < 0 < M_SY + 0.9:
            g.box((xa + 0.01, y0, z - 0.08), (xa + 0.27, M_SY - 0.85, z), tim, jit(col, rng, 0.1))
            g.box((xa + 0.01, M_SY + 0.85, z - 0.08), (xa + 0.27, y1, z), tim, jit(col, rng, 0.1))
            continue
        g.box((xa + 0.01, y0, z - 0.08), (xa + 0.27, y1, z), tim, jit(col, rng, 0.1))
    for x in (x0 + 0.3, x1 - 0.3):
        for y in (y0 + 0.3, y1 - 0.3):
            g.beam((x, y, -0.1), (x, y, z - 0.08), 0.24, 0.24, tim, jit(col, rng, 0.06), up=(1, 0, 0))
    railing(g, [(x0, y1), (x0, y0), (x1 - 2.2, y0)], z, rng, jit(srgb("#3A3633"), rng, 0.05))
    # the gantry forward to the bins: two trestles, stringers, a tub way, a tub of ore
    ya, yb = y0, -5.0
    for y in (ya - 1.0, (ya + yb) / 2):
        ik.trestle(g, M_SX - 0.3, y, z - 0.08, 1.4, rng, slot=tim, col=col, along="x")
    for sx in (-0.6, 0.6):
        g.beam((M_SX - 0.3 + sx, ya, z - 0.14), (M_SX - 0.3 + sx, yb, z - 0.14), 0.18, 0.26, tim, jit(col, rng, 0.06), up=Z)
    ik.tramrails(g, (M_SX - 0.3, ya + 0.6, z + 0.04), (M_SX - 0.3, yb + 0.3, z + 0.04), rng)
    # the incline to the kilns' top (z 6.8 at x = 3.3): stringers on trestles, rails, a tub climbing
    a = np.array([x1 - 0.2, M_SY + 0.6, z])
    b = np.array([3.4, M_SY + 0.6, 6.85])
    n = 3
    for i in range(1, n):
        p = a + (b - a) * i / n
        ik.trestle(g, p[0], p[1], p[2] - 0.08, 1.4, rng, slot=tim, col=col, along="y")
    for sy in (-0.6, 0.6):
        g.beam(a + (0, sy, -0.14), b + (0, sy, -0.14), 0.18, 0.26, tim, jit(col, rng, 0.06), up=Z)
    ik.tramrails(g, a + (0.3, 0, 0), b - (0.2, 0, 0), rng)
    tdir = (b - a) / np.linalg.norm(b - a)
    tp = a + (b - a) * 0.55
    ik.tub(g, tuple(tp + (0, 0, 0.06)), 0, rng, load=False)
    for (x, y) in ((M_SX + 1.6, M_SY - 1.6), (M_SX - 2.2, M_SY + 1.4)):
        g.push(vg.translate(x, y, z + 0.01))
        ik.tub(g, (0, 0, 0), rng.uniform(-10, 10), rng, load=False)
        ik.load(g, -0.45, 0.45, -0.33, 0.33, 0.78, 0.22, "m_ore_iron", (0.92, 0.92, 0.92), seed=rng.randrange(999), n=5)
        g.pop()
    return tdir


def mine_bins(g, rng, pad):
    """Ore bins over the loading road: three timber hoppers on trestles, their chutes, a horse cart backed under one."""
    tim = "m_timber"
    col = (0.6, 0.5, 0.45)
    yb = -6.6
    for i, x in enumerate((-8.4, -5.3, -2.2)):
        for sx in (-1.25, 1.25):
            for sy in (-1.3, 1.3):
                g.beam((x + sx, yb + sy, -0.1), (x + sx, yb + sy, 5.6), 0.26, 0.26, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=(1, 0, 0))
        for sy in (-1.3, 1.3):
            g.beam((x - 1.3, yb + sy, 2.4), (x + 1.3, yb + sy, 2.4), 0.2, 0.26, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=Z)
        # the hopper: boarded walls from 3.0 to 5.6 m, a sloping bottom to a chute toward -Y
        zb0, zb1 = 3.0, 5.6
        for (a, b) in (((x - 1.3, yb - 1.3), (x + 1.3, yb - 1.3)), ((x + 1.3, yb - 1.3), (x + 1.3, yb + 1.3)), ((x + 1.3, yb + 1.3), (x - 1.3, yb + 1.3)),
                       ((x - 1.3, yb + 1.3), (x - 1.3, yb - 1.3))):
            ik.board_wall(g, a, b, zb0, zb1, rng, slot=tim, col=jit(col, rng, 0.06), lap=0.26)
        g.box((x - 1.25, yb - 1.25, zb1 - 0.4), (x + 1.25, yb + 1.25, zb1 - 0.3), "m_ore_iron", (0.85, 0.85, 0.85))
        ik.heap(g, x, yb, 1.2, 1.2, 0.5, "m_ore_iron", (0.9, 0.9, 0.9), seed=40 + i, base=zb1 - 0.32, rings=4, segs=14, rough=0.25, sink=0.02, skirt=1.0)
        # chute
        p0 = np.array([x, yb - 1.3, zb0 + 0.2])
        p1 = np.array([x, yb - 2.6, 2.1])
        g.beam(p0, p1, 0.9, 0.08, "m_iron", jit(ik.RUST, rng, 0.08), up=(0, 0.6, 0.8))
        for sx in (-1, 1):
            g.beam(p0 + (sx * 0.45, 0, 0.12), p1 + (sx * 0.45, 0, 0.12), 0.05, 0.25, "m_iron", jit(ik.RUST, rng, 0.08), up=(0, 0.6, 0.8))
        ik.load(g, x - 0.38, x + 0.38, yb - 2.4, yb - 1.4, 2.35 + (yb - 1.9 - (yb - 2.6)) * 0.0, 0.08, "m_ore_iron", (0.9, 0.9, 0.9), seed=60 + i, n=3)
    # the tub way runs out over the open bins on two stringers; a plank walk beside it
    for sy in (-0.45, 0.45):
        g.beam((-9.9, yb + sy, 5.62), (-0.7, yb + sy, 5.62), 0.2, 0.24, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=Z)
    ik.tramrails(g, (-9.6, yb, 5.78), (-0.9, yb, 5.78), rng, sleepers=True)
    g.box((-9.9, yb + 0.9, 5.6), (-0.7, yb + 1.45, 5.68), "m_timber_bare", jit(ik.TIMBER, rng, 0.08))
    railing(g, [(-9.9, yb + 1.45), (-0.7, yb + 1.45)], 5.68, rng, jit(srgb("#3A3633"), rng, 0.05))
    # spilt ore under the chutes, ruts of the carts along the road
    for x in (-8.4, -5.3, -2.2):
        ik.heap(g, x, yb - 2.9, 1.1, 0.7, 0.18, "m_ore_iron", (0.85, 0.85, 0.85), seed=int(abs(x) * 10), base=pad.height(x, yb - 2.9) - 0.05, rings=4, segs=14, rough=0.3,
                sink=0.03)
    g.push(vg.translate(-5.3, yb - 3.0, pad.height(-5.3, yb - 3.0) - 0.02) @ vg.rot_z(-90))
    more.cart(g, 0.0, 0.0, rng, col=jit(srgb("#4A3A30"), rng, 0.06))
    g.pop()
    g.anchor("loading_a", (-5.3, yb - 3.0, 1.0))
    g.anchor("loading_b", (-2.2, yb - 3.0, 1.0))


def mine_kilns(g, rng):
    """The calcining kilns: a battery of three stone kilns against the bank on the east side, drawing arches on the
    west face with the roasting ore glowing in two of them, the kiln mouths on top, the charging deck and its tub way."""
    x0, x1, y0, y1 = 3.0, 10.3, -2.6, 9.2
    zt = 6.8
    st = jit(srgb("#8E8478"), rng, 0.04)
    sh = pt.Shell(x0, y0, x1, y1, -0.2, zt)
    arches = [sh.opening(3, s, 2.0, 0.0, 1.9, arch="round", arch_n=8, reveal=0.8) for s in (2.2, 6.0, 9.8)]
    front = sh.opening(0, 4.0, 2.0, 0.0, 1.9, arch="round", arch_n=8, reveal=0.8)
    sh.build(g, lambda k, s, z: ("m_stone_rubble", jit(st, rng, 0.02) if z > 1.0 else tuple(c * 0.86 for c in st)), zsplit=[1.0, 3.4], uvoff=(rng.uniform(0, 2), 0),
             shade=lambda v: (0.72 + 0.28 * min(max(v[2] / 2.0, 0), 1)) * (1.0 - 0.22 * min(max((v[2] - 4.0) / 2.8, 0), 1)), cell=2.0, bevel=False)
    arches.append(front)
    # battered buttresses between the arches and at the corners, a string course of dressed stone at 3.4 m, voussoirs
    def buttress(px, py, nx, ny, w=0.9, out=1.0):
        tx, ty = -ny, nx
        b0 = [(px + tx * w / 2, py + ty * w / 2), (px - tx * w / 2, py - ty * w / 2)]
        lo = [(b0[0][0] + nx * out, b0[0][1] + ny * out), (b0[1][0] + nx * out, b0[1][1] + ny * out)]
        hi = [(b0[0][0] + nx * 0.18, b0[0][1] + ny * 0.18), (b0[1][0] + nx * 0.18, b0[1][1] + ny * 0.18)]
        zt_ = zt - 0.7
        g.hexa([(b0[1][0], b0[1][1], -0.15), (lo[1][0], lo[1][1], -0.15), (lo[0][0], lo[0][1], -0.15), (b0[0][0], b0[0][1], -0.15),
                (b0[1][0], b0[1][1], zt_), (hi[1][0], hi[1][1], zt_), (hi[0][0], hi[0][1], zt_), (b0[0][0], b0[0][1], zt_)], "m_stone_rubble", jit(st, rng, 0.04))
    for y in (y0 + 0.45, y0 + 4.1, y0 + 7.9, y1 - 0.45):
        buttress(x0, y, -1, 0)
    for x in (x0 + 0.45, x0 + 6.0, x1 - 0.45):
        buttress(x, y0, 0, -1)
    for y in (y0 + 3.0, y1 - 3.0):
        buttress(x1, y, 1, 0, out=0.6)
    for k, (a, b) in enumerate((((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x0, y1), (x0, y0)))):
        a, b = np.array(a), np.array(b)
        t = (b - a) / np.linalg.norm(b - a)
        n = np.array([t[1], -t[0]])
        g.beam((*(a + n * 0.06), 3.45), (*(b + n * 0.06), 3.45), 0.14, 0.16, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04), up=Z, ext=(0.05, 0.05))
    for f in arches:
        g.push(f)
        for i in range(9):
            a0, a1 = math.pi * i / 9, math.pi * (i + 1) / 9
            r0, r1 = 1.0, 1.42
            pts = [(r0 * math.cos(a0), -0.03, 1.9 + r0 * math.sin(a0)), (r1 * math.cos(a0), -0.03, 1.9 + r1 * math.sin(a0)),
                   (r1 * math.cos(a1), -0.03, 1.9 + r1 * math.sin(a1)), (r0 * math.cos(a1), -0.03, 1.9 + r0 * math.sin(a1))]
            g.extrude([(x_ + 0.0, y_, z_) for (x_, y_, z_) in pts], (0, 0.06, 0), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.06))
        g.pop()
    lit = (0, 2, 3)
    for i, f in enumerate(arches):
        g.push(f)
        g.add([(-1.0, 1.6, -0.05), (1.0, 1.6, -0.05), (1.0, 1.6, 2.9), (-1.0, 1.6, 2.9)], [(0, 1, 2, 3)], "nosnow_interior", (0.02, 0.016, 0.014))
        if i in lit:
            g.box((-0.7, 1.2, 0.0), (0.7, 1.55, 0.55), "emit_hearth", (0.55, 0.42, 0.36))
            g.anchor(f"light_kiln_{'abcd'[i]}", tuple(g.xf((0.0, 1.0, 0.4))))
        ik.heap(g, 0.0, -0.9, 1.0, 0.7, 0.35, "m_ore_iron", (0.62, 0.48, 0.5), seed=80 + i, base=0.0, rings=4, segs=14, rough=0.3, sink=0.04)
        g.pop()
    # the top: a cope round the edge, three kiln mouths, the charging deck of planks and iron, the smoke over them
    g.box((x0 - 0.15, y0 - 0.15, zt - 0.05), (x1 + 0.15, y1 + 0.15, zt + 0.1), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04))
    g.box((x0 + 0.1, y0 + 0.1, zt + 0.1), (x1 - 0.1, y1 - 0.1, zt + 0.16), "m_paving_cinder", (0.62, 0.48, 0.42))
    for i, y in enumerate((y0 + 2.0, (y0 + y1) / 2, y1 - 2.0)):
        cx = (x0 + x1) / 2 + 0.8
        g.lathe([(1.5, 0.0), (1.5, 0.45), (1.25, 0.45), (1.25, 0.1)], 16, "m_stone_rubble", jit(st, rng, 0.04), center=(cx, y, zt + 0.15), cap_ends=False)
        g.add([(cx + 1.25 * math.cos(a), y + 1.25 * math.sin(a), zt + 0.3) for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)], [tuple(range(16))], "nosnow_interior",
              (0.03, 0.02, 0.018))
        g.anchor(f"smoke_kiln_{'abc'[i]}", (cx, y, zt + 0.6))
    ik.tramrails(g, (x0 + 0.4, M_SY + 0.6, zt + 0.2), (x0 + 0.4, y1 - 0.6, zt + 0.2), rng)
    railing(g, [(x1 - 0.05, y0 + 0.05), (x1 - 0.05, y1 - 0.05)], zt + 0.16, rng, jit(srgb("#3A3633"), rng, 0.05))
    # calcined ore drawn out of the arches, heaped on the west side
    return (x0, y0, x1, y1)


def mine_yard(g, rng):
    pad = ik.Pad(-11.45, 11.45, -11.45, 11.45, z=0.12, step=0.55, seed=31, relief=0.035, water=(0.36, 0.22, 0.17))
    pad.hole(-8.4, 6.0, -1.6, 11.0)       # the winding house
    pad.hole(-11.0, 3.6, -8.6, 11.0)      # the boiler house
    pad.hole(3.1, -2.5, 10.2, 9.1)        # the kilns
    for (cx, cy, rx, ry, d) in ((-1.0, -9.6, 1.1, 0.5, 0.08), (2.5, -3.6, 0.8, 0.6, 0.08), (-9.8, -2.4, 0.7, 0.9, 0.08)):
        pad.dip(cx, cy, rx, ry, d)
    for (a, b) in (((-11.4, -9.4), (1.5, -9.4)), ((-11.4, -10.6), (1.5, -10.6))):
        pad.rut(a, b, 0.2, 0.05)
    pad.tints.append(red_dust(-3.0, -6.0, 9.0, 0.75))
    pad.tints.append(red_dust(2.0, 3.0, 6.0, 0.6))
    pad.build(g, "m_paving_steelyard", (1.0, 0.94, 0.9), var=0.2, wet=0.45)
    return pad


def build_ironmine(seed=1890):
    """industry_ironmine_1890_a: an ironstone mine of about 1890 on 3 x 3 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = mine_yard(g, rng)
    mine_headgear(g, rng)
    mine_bank(g, rng)
    mine_bins(g, rng, pad)
    mine_kilns(g, rng)
    # the winding house behind the shaft, the boiler house beside it, the chimney
    house(g, rng, -8.3, 6.1, -1.7, 10.9, 5.4, 30.0, "y", ops=[(0, 1.6, 1.1, 1.0, 2.6, "arch"), (0, 5.0, 1.1, 1.0, 2.6, "arch"), (3, 2.4, 1.1, 1.0, 2.6, "arch"),
                                                             (1, 2.4, 1.3, 0.0, 2.4, "door")], seed=seed + 1, tint=(0.82, 0.8, 0.84))
    g.box((M_XS[0] - 0.3, 6.0, 6.0), (M_XS[1] + 0.3, 6.12, 6.8), "nosnow_interior", (0.02, 0.02, 0.02))      # the rope hole in the gable
    house(g, rng, -10.9, 3.7, -8.7, 10.9, 3.6, 22.0, "y", ops=[(3, 2.0, 1.3, 0.0, 2.4, "doorop"), (3, 5.0, 1.0, 1.0, 1.7, "arch")], seed=seed + 2, roof="slate",
          tint=(0.78, 0.76, 0.8), quoins=False)
    ik.round_chimney(g, -9.8, 1.8, 0.0, 21.0, 0.8, 0.56, rng, name="chimney_a", plinth=2.6, plinth_w=1.95)
    g.anchor("steam_a", (-6.8, 11.0, 7.0))
    # ore heaps: raw ore by the kilns' foot, calcined ore drawn from the arches
    ik.heap(g, 1.1, 1.6, 1.6, 2.4, 1.3, "m_ore_iron", (0.98, 0.98, 0.98), seed=71, base=pad.height(1.1, 1.6) - 0.1, rings=6, segs=20, rough=0.22, sink=0.06)
    ik.heap(g, 1.4, 7.3, 1.4, 1.6, 0.9, "m_ore_iron", (0.7, 0.55, 0.58), seed=72, base=pad.height(1.4, 7.3) - 0.1, rings=5, segs=18, rough=0.25, sink=0.05)
    # the stock ground in the front right corner: the engine stacks the ore it holds here (pile_ore_0..5)
    piles(g, "ore", (5.0, 7.4, 9.8), (-9.4, -6.0), pad.height)
    ik.lumps(g, ik.scatter_pts(rng, 30, -4.5, -8.0, 5.5, 1.6, zfn=pad.height), 0.07, "m_ore_iron", (0.85, 0.85, 0.85), rng)
    # barrows, a tub off its rails, pit props, a sleeper fence along the back
    for (x, y, rz) in ((0.2, -2.0, 30.0), (-1.2, 4.6, -60.0)):
        C._barrow(g, x, y, rz, rng, pad, load=False)
    g.push(vg.translate(-0.4, -4.2, pad.height(-0.4, -4.2)))
    ik.tub(g, (0, 0, 0), 18.0, rng, load=False, tilt=12.0)
    g.pop()
    for k in range(9):
        z = pad.height(-10.2, -6.0) + 0.12 + (k // 3) * 0.2
        y = -7.2 + (k % 3) * 0.22 + (k // 3) * 0.1
        g.push(vg.frame((-10.2, y, z), (0, 0, 1), (0, 1, 0), (1, 0, 0)))
        g.lathe([(0.1, -1.1), (0.11, 1.1)], 7, "m_timber_bare", jit(ik.TIMBER, rng, 0.08), cap_ends=True)
        g.pop()
    C.sleeper_fence(g, (-1.5, 11.25), (11.25, 11.25), rng, pad.height)
    C.sleeper_fence(g, (11.25, 11.25), (11.25, -3.2), rng, pad.height)
    g.anchor("door", (-11.6, -10.0, 0.0))
    P = []
    pr = random.Random(seed + 9)
    zf = pad.height
    ik.weeds_along(P, (-1.0, 11.0), (11.0, 11.0), pr, zf, every=1.4, side=1, big=0.2, skip=0.45)
    ik.weeds_along(P, (11.0, 11.0), (11.0, -2.0), pr, zf, every=1.5, side=1, big=0.2, skip=0.45)
    ik.weeds_along(P, (-11.1, -7.6), (-11.1, 3.0), pr, zf, every=1.5, side=-1, big=0.1, skip=0.5)
    parts = []
    for i, xs in enumerate(M_XS):
        parts.append(dict(mesh=MINE_SHEAVE, kind="rotor", at=[round(xs, 3), round(M_YAX, 3), M_ZAX], axis=[1.0, 0.0, 0.0], radius=round(M_R + 0.05, 3),
                          spin=1 if i == 0 else -1, geo=mine_sheave, show_deg=30.0 * i, axis_vec=(1.0, 0.0, 0.0)))
    return {"main": g, "parts": parts, "plants": P, "age": 0.8}


ASSETS = {}

ASSETS["industry_ironmine_1890_a"] = dict(
    build=build_ironmine, category="building", footprint=[3, 3], footprint_m=[24.0, 24.0], age=0.8, bevel=0.008, strict=True,
    extra=dict(industry="iron_mine", era="brick_and_steam", years=[1850, 1955], cargo={"produces": ["iron_ore"]}),
    cam={"far": dict(shot=(170.0, 135.0, 1.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(46.0, 85.0, 2.0, 28.0), target=(-3.0, -4.0, 4.5))},
    notes="Ironstone mine of about 1890 on 3 x 3 tiles: steel headgear of riveted box legs over the shaft with two sheave wheels (one rotor mesh, "
          "used twice, turning opposite ways about +X at 'at'), the bank deck at 4.2 m on timber trestles with a cage at bank and tubs of ore, a "
          "gantry forward to three timber ore bins on trestles over the loading road along the front (y = -9.5; a cart under a chute: anchors "
          "loading_a, loading_b), the stock ground in the front right corner where the engine stacks ore (pile_ore_0..5), an incline up to a battery of three stone calcining kilns on the east side (battered buttresses, drawing "
          "arches on its west and front faces, three glowing on emit_hearth: anchors light_kiln_a, light_kiln_c, light_kiln_d; smoke rises from the kiln mouths: smoke_kiln_a..c), a brick winding house behind "
          "the shaft (steam_a, its exhaust) and a boiler house with a 21 m round chimney (chimney_a), raw and calcined ore heaps, red ore "
          "dust over the whole yard, pit props, barrows, a sleeper fence. Gate at the front left (door)." + _N)


# ================================================================ the ironworks of 1900

FURN = ((-7.5, 2.0), (7.0, 2.0))       # the two blast furnaces
Z_MANTLE, Z_DECK = 8.5, 23.0
STOVES = ((-13.0, 13.8), (-7.0, 13.8), (2.0, 13.8), (8.0, 13.8))
Z_BLAST = 10.5                          # hot-blast main and bustle pipes


def blast_furnace(g, rng, cx, cy, tag, dust_dx):
    """A blast furnace of about 1900: a stone plinth, the hearth in a jacket of iron staves and bands, the bosh, the mantle
    ring on eight cast-iron columns, the stack in riveted rings going rusty and black toward the top, the bustle main round
    it with its tuyere pipes, the charging floor on four columns, the bell top, gas uptakes, bleeders and the downcomer to
    a dust catcher. The taphole glows."""
    plate = jit(PLATE, rng, 0.05)
    g.lathe([(4.7, -0.2), (4.7, 0.9), (3.4, 0.9)], 28, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), center=(cx, cy, 0.0), cap_ends=False)
    # hearth: bands of iron round the brick, staves between
    g.lathe([(3.35, 0.9), (3.35, 4.8)], 28, "m_plate_riveted", tuple(c * 0.8 for c in plate), center=(cx, cy, 0.0), cap_ends=False)
    for z in np.linspace(1.4, 4.4, 5):
        g.lathe([(3.36, z - 0.09), (3.46, z - 0.06), (3.46, z + 0.06), (3.36, z + 0.09)], 28, "m_iron", ik.SOOT, center=(cx, cy, 0.0), cap_ends=False)
    # bosh, widening to the mantle
    g.lathe([(3.35, 4.8), (4.1, Z_MANTLE)], 28, "m_plate_riveted", tuple(c * 0.85 for c in plate), center=(cx, cy, 0.0), cap_ends=False)
    g.lathe([(4.1, Z_MANTLE - 0.05), (4.55, Z_MANTLE), (4.55, Z_MANTLE + 0.6), (4.0, Z_MANTLE + 0.6)], 28, "m_iron", ik.SOOT, center=(cx, cy, 0.0), cap_ends=False)
    for i in range(8):
        a = 2 * math.pi * (i + 0.5) / 8
        p = (cx + 4.35 * math.cos(a), cy + 4.35 * math.sin(a))
        g.lathe([(0.0, 0.85), (0.24, 0.85), (0.2, Z_MANTLE - 0.25), (0.34, Z_MANTLE - 0.05), (0.0, Z_MANTLE - 0.05)], 8, "m_iron", ik.SOOT, center=(p[0], p[1], 0.0))
    # the stack: riveted rings, each its own colour, sooted and rusted toward the top
    rings = 10
    zs, ze = Z_MANTLE + 0.6, Z_DECK
    for k in range(rings):
        za, zb = zs + (ze - zs) * k / rings, zs + (ze - zs) * (k + 1) / rings
        ra, rb = 4.0 - 1.3 * k / rings, 4.0 - 1.3 * (k + 1) / rings
        f = (k + 0.5) / rings
        c = tuple(cc * (1.0 - 0.3 * f) * rng.uniform(0.92, 1.06) for cc in plate)
        g.lathe([(ra, za), (rb, zb)], 28, "m_plate_riveted", c, center=(cx, cy, 0.0), cap_ends=False, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
        g.lathe([(rb - 0.01, zb - 0.06), (rb + 0.05, zb - 0.04), (rb + 0.05, zb + 0.04), (rb - 0.01, zb + 0.06)], 28, "m_iron", tuple(cc * 0.75 for cc in c),
                center=(cx, cy, 0.0), cap_ends=False)
    # the bustle main and the tuyere pipes going down and in to the hearth
    ring_pipe(g, cx, cy, Z_BLAST, 5.3, 0.48, tuple(c * 0.9 for c in plate))
    for i in range(10):
        a = 2 * math.pi * i / 10
        ca, sa = math.cos(a), math.sin(a)
        ik.pipe(g, [(cx + 5.3 * ca, cy + 5.3 * sa, Z_BLAST - 0.4), (cx + 5.25 * ca, cy + 5.25 * sa, 6.0), (cx + 4.0 * ca, cy + 4.0 * sa, 4.3),
                    (cx + 3.45 * ca, cy + 3.45 * sa, 4.1)], 0.13, col=ik.SOOT, slot="m_iron", segs=6)
    # the charging floor on four columns (outside the bustle main), its handrail, the bell top and hopper, gas uptakes, bleeders
    d = 4.6
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = cx + sx * (d - 0.4), cy + sy * (d - 0.4)
            g.beam((x, y, -0.1), (x, y, Z_DECK - 0.15), 0.42, 0.42, "m_plate_riveted", jit(ik.SOOT, rng, 0.05), up=(1, 0, 0))
            g.box((x - 0.5, y - 0.5, -0.15), (x + 0.5, y + 0.5, 0.5), "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), bevel=True)
    for (a_, b_) in (((-d + 0.4, -d + 0.4), (d - 0.4, -d + 0.4)), ((d - 0.4, -d + 0.4), (d - 0.4, d - 0.4)), ((d - 0.4, d - 0.4), (-d + 0.4, d - 0.4)),
                     ((-d + 0.4, d - 0.4), (-d + 0.4, -d + 0.4))):
        for z in (Z_DECK * 0.55, ):
            g.beam((cx + a_[0], cy + a_[1], z), (cx + b_[0], cy + b_[1], z), 0.2, 0.3, "m_iron", ik.SOOT, up=Z)
    deck(g, cx - d, cy - d, cx + d, cy + d, Z_DECK, rng, jit(srgb("#3A3633"), rng, 0.05), open_sides=(3,) if cx < 0 else (1,))
    g.lathe([(2.75, Z_DECK), (2.6, Z_DECK + 1.0), (1.3, Z_DECK + 2.2), (1.3, Z_DECK + 2.9), (0.0, Z_DECK + 2.9)], 20, "m_plate_riveted", tuple(c * 0.6 for c in plate),
            center=(cx, cy, 0.0), cap_ends=False)
    g.lathe([(1.0, Z_DECK + 2.9), (1.6, Z_DECK + 4.0), (1.5, Z_DECK + 4.1), (0.9, Z_DECK + 3.0)], 16, "m_iron", ik.SOOT, center=(cx, cy, 0.0), cap_ends=False)
    zu = Z_DECK + 5.4
    for sgn in (-1, 1):
        x = cx + sgn * 1.9
        ik.pipe(g, [(x, cy, Z_DECK + 1.0), (x, cy, zu)], 0.5, col=tuple(c * 0.7 for c in plate), slot="m_plate_riveted", segs=12)
        ik.pipe(g, [(x, cy, zu), (x, cy, zu + 2.36)], 0.26, col=ik.SOOT, slot="m_iron", segs=8)
        g.lathe([(0.0, 0.0), (0.45, 0.0), (0.4, 0.2), (0.0, 0.25)], 10, "m_iron", ik.SOOT, center=(x, cy, zu + 2.4))
        g.anchor(f"steam_bleeder_{tag}{'ab'[(sgn + 1) // 2]}", (x, cy, zu + 2.7))
    ik.pipe(g, [(cx - 1.9, cy, zu - 0.2), (cx + 1.9, cy, zu - 0.2)], 0.55, col=tuple(c * 0.7 for c in plate), slot="m_plate_riveted", segs=12)
    # the downcomer: from the crossover over to the dust catcher and down into its top
    dx = cx + dust_dx
    dy = cy + 2.4
    ik.pipe(g, [(cx, cy, zu - 0.2), (cx + dust_dx * 0.5, cy + 1.2, zu - 0.6), (dx, dy, zu - 2.0), (dx, dy, 10.0)], 0.6, col=tuple(c * 0.75 for c in plate),
            slot="m_plate_riveted", segs=12)
    g.lathe([(0.0, 3.0), (1.0, 3.0), (1.75, 4.0), (1.75, 8.6), (0.65, 10.0), (0.0, 10.0)], 20, "m_plate_riveted", jit(plate, rng, 0.05), center=(dx, dy, 0.0))
    for i in range(4):
        a = 2 * math.pi * (i + 0.5) / 4
        p = (dx + 1.45 * math.cos(a), dy + 1.45 * math.sin(a))
        g.beam((p[0], p[1], -0.1), (p[0], p[1], 4.4), 0.26, 0.26, "m_iron", ik.SOOT, up=(1, 0, 0))
    # the taphole glowing at the foot, toward the cast house
    g.box((cx - 0.5, cy - 3.55, 0.95), (cx + 0.5, cy - 3.3, 1.45), "emit_hearth", (0.4, 0.3, 0.25))
    g.anchor(f"light_tap_{tag}", (cx, cy - 3.8, 1.2))
    g.anchor(f"smoke_top_{tag}", (cx, cy, Z_DECK + 4.2))


def cowper(g, rng, cx, cy, h=24.0, r=2.7, plate=None):
    """A hot-blast stove: a tall riveted cylinder on a stone plinth with a domed top, its valves and a ladder."""
    plate = jit(plate or PLATE, rng, 0.06)
    g.lathe([(r + 0.25, -0.2), (r + 0.25, 0.7), (r, 0.7)], 20, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.05), center=(cx, cy, 0.0), cap_ends=False)
    n = 6
    for k in range(n):
        za, zb = 0.7 + (h - 0.7) * k / n, 0.7 + (h - 0.7) * (k + 1) / n
        f = (k + 0.5) / n
        c = tuple(cc * (1.0 - 0.18 * f) * rng.uniform(0.93, 1.06) for cc in plate)
        g.lathe([(r, za), (r, zb)], 20, "m_plate_riveted", c, center=(cx, cy, 0.0), cap_ends=False, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
        if k % 2:
            g.lathe([(r - 0.01, zb - 0.05), (r + 0.05, zb - 0.03), (r + 0.05, zb + 0.03), (r - 0.01, zb + 0.05)], 20, "m_iron", tuple(cc * 0.75 for cc in c),
                    center=(cx, cy, 0.0), cap_ends=False)
    dome = [(r * math.cos(t), h + r * 0.85 * math.sin(t)) for t in np.linspace(0, math.pi / 2, 6)]
    g.lathe(dome, 20, "m_plate_riveted", tuple(c * 0.7 for c in plate), center=(cx, cy, 0.0), cap_ends=False)
    pt.ladder(g, (cx + r + 0.38, cy - 0.6, 0.6), (cx + r + 0.14, cy - 0.6, h + 0.6), rng, w=0.42)
    for z in (h - 0.3, h * 0.5):
        g.lathe([(r + 0.02, z), (r + 0.9, z), (r + 0.9, z + 0.06), (r + 0.02, z + 0.06)], 16, "m_iron", ik.SOOT, center=(cx, cy, 0.0), cap_ends=False, arc=(-38.0, 38.0))
    g.box((cx - 0.5, cy - r - 0.6, 1.0), (cx + 0.5, cy - r + 0.2, 2.0), "m_iron", ik.SOOT)


def lift_tower(g, rng, cx, cy, deck_x, z_top=26.0):
    """A vertical lift tower that took the barrows of ore, coke and limestone up to the charging floor: four braced steel
    posts, a pulley house on top, a cage part way up, the bridge girder to the furnace's charging floor."""
    col = jit(srgb("#3A3633"), rng, 0.05)
    tower_frame(g, cx, cy, 1.45, 0.0, z_top, rng, col, levels=7)
    g.box((cx - 1.7, cy - 1.7, z_top), (cx + 1.7, cy + 1.7, z_top + 0.12), "m_iron", col)
    ph = z_top + 0.12
    for (a, b) in (((cx - 1.6, cy - 1.6), (cx + 1.6, cy - 1.6)), ((cx + 1.6, cy - 1.6), (cx + 1.6, cy + 1.6)), ((cx + 1.6, cy + 1.6), (cx - 1.6, cy + 1.6)),
                   ((cx - 1.6, cy + 1.6), (cx - 1.6, cy - 1.6))):
        n = 4
        for k in range(n):
            pa = (a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n)
            pb = (a[0] + (b[0] - a[0]) * (k + 1) / n, a[1] + (b[1] - a[1]) * (k + 1) / n)
            ik.corrugated(g, (pa[0], pa[1], ph), (pb[0], pb[1], ph), (pb[0], pb[1], ph + 2.4), jit((0.72, 0.68, 0.64), rng, 0.12, 0.04))
    roofp = [(cx - 1.85, cy - 1.85), (cx + 1.85, cy - 1.85), (cx + 1.85, cy + 1.85), (cx - 1.85, cy + 1.85)]
    g.prism(roofp, ph + 2.4, ph + 2.55, "m_iron", ik.SOOT)
    zc = rng.uniform(9.0, 15.0)
    g.box((cx - 1.15, cy - 1.15, zc), (cx + 1.15, cy + 1.15, zc + 0.12), "m_iron", col)
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((cx + sx * 1.1 - 0.04, cy + sy * 1.1 - 0.04, zc), (cx + sx * 1.1 + 0.04, cy + sy * 1.1 + 0.04, zc + 2.1), "m_iron", col)
    g.box((cx - 1.15, cy - 1.15, zc + 2.1), (cx + 1.15, cy + 1.15, zc + 2.2), "m_iron", col)
    for k in range(2):
        g.push(vg.translate(cx - 0.4 + k * 0.8, cy, zc + 0.12) @ vg.rot_z(90))
        g.box((-0.5, -0.3, 0.3), (0.5, 0.3, 0.75), "m_iron", jit(srgb("#3A3530"), rng, 0.08))
        ik.load(g, -0.45, 0.45, -0.25, 0.25, 0.7, 0.18, "m_ore_iron" if k else "m_coal", (0.9, 0.9, 0.9) if k else COKE, seed=rng.randrange(999), n=4)
        g.pop()
    ik.rope(g, [(cx, cy, zc + 2.2), (cx, cy, ph + 1.0)], r=0.03)
    # the bridge girder to the charging floor at Z_DECK
    sgn = 1 if deck_x > cx else -1
    a = np.array([cx + sgn * 1.45, cy, Z_DECK - 1.6])
    b = np.array([deck_x, cy, Z_DECK - 1.6])
    for sy in (-0.9, 0.9):
        girder(g, a + (0, sy, 0), b + (0, sy, 0), 1.6, (0, 0, 1), col, rng, w=0.12, panel=1.2)
    g.box((min(a[0], b[0]), cy - 0.9, Z_DECK - 0.12), (max(a[0], b[0]), cy + 0.9, Z_DECK), "m_iron", col)


def cast_house(g, rng, x0, x1, y0, y1, zp=7.6):
    """The cast house in front of both furnaces: brick walls opened in tall arches, a corrugated iron roof with a louvred
    ridge, the sand floor with its pig beds, a cast running and glowing in one bed."""
    roofp = rf.ridge_piece(x0, x1, y0, y1, zp, 24.0, "x", (0.0, 0.0), oh=0.35, verge=(0.3, 0.3), verge_kind=("plain", "plain"), sag=0.0, seed=901)
    sh = pt.Shell(x0, y0, x1, y1, -0.2, roofp.z_ridge)
    W = x1 - x0
    nb = 8
    fr = [sh.opening(0, (i + 0.5) * W / nb, 2.5, 0.0, 4.6, arch="seg", rise=0.5, arch_n=8, reveal=0.45) for i in range(nb)]
    gb = [sh.opening(k, s, 2.4, 0.0, 4.4, arch="seg", rise=0.45, arch_n=8, reveal=0.45) for k in (1, 3) for s in (2.0, 5.4)]
    sh.build(g, ("m_brick_red", (0.66, 0.6, 0.58)), clip=roofp.wall_clip(), walls=(0, 1, 3), zsplit=[0.6, zp], uvoff=(rng.uniform(0, 2), 0),
             shade=lambda v: (0.72 + 0.28 * min(max(v[2] / 1.6, 0), 1)) * (1.0 - 0.35 * min(max((v[2] - 4.5) / 3.5, 0), 1)), cell=2.5)
    pt.band(g, sh, zp - 0.3, 0.2, 0.08, "m_ashlar_trim", jit(ik.STONE_GREY, rng, 0.04), walls=(0, 1, 3))
    for f in fr + gb:
        g.push(f)
        g.add([(-1.25, 0.35, 0.0), (1.25, 0.35, 0.0), (1.25, 0.35, 0.02), (-1.25, 0.35, 0.02)], [(0, 1, 2, 3)], "m_paving_cinder", (0.5, 0.48, 0.46))
        g.pop()
    # the floor: sand, the pig beds in ridges, the dark of the shed above
    g.box((x0 + 0.3, y0 + 0.3, -0.1), (x1 - 0.3, y1 - 0.1, 0.25), "m_paving_mud", (0.62, 0.52, 0.44))
    for k in range(int((W - 1.0) / 0.7)):
        x = x0 + 0.8 + k * 0.7
        g.box((x - 0.12, y0 + 0.9, 0.25), (x + 0.12, y1 - 1.5, 0.36), "m_paving_mud", (0.5, 0.42, 0.36))
    g.add([(x0 + 0.3, y1 - 0.1, zp - 0.2), (x1 - 0.3, y1 - 0.1, zp - 0.2), (x1 - 0.3, y0 + 0.3, zp - 0.2), (x0 + 0.3, y0 + 0.3, zp - 0.2)], [(0, 1, 2, 3)],
          "nosnow_interior", (0.03, 0.028, 0.026))
    # a cast running: the main runner from each furnace and the beds in front of the left one, some still bright, some
    # cooling dull red, some crusted grey. The engine multiplies emit_ tints by 14 (orange base), so a floor of beds at
    # tints near 1 blows out white; these stay at 0.01-0.24 (night 3, seen in the v0.4 game frames).
    cr = random.Random(7071)
    hot = lambda k: tuple(k * c for c in (1.0, 0.62, 0.5))
    for fx in (FURN[0][0], FURN[1][0]):
        g.box((fx - 0.22, y0 + 1.6, 0.27), (fx + 0.22, y1 + 0.6, 0.34), "emit_hearth", hot(0.24) if fx < 0 else hot(0.012))
    xa, xb = FURN[0][0] - 5.6, FURN[0][0] + 5.6
    g.box((xa, y0 + 1.5, 0.27), (xb, y0 + 1.75, 0.33), "emit_hearth", hot(0.2))
    for k in range(int((xb - xa) / 0.7)):
        x = xa + 0.35 + k * 0.7
        u = cr.random()
        t = cr.uniform(0.12, 0.2) if u < 0.35 else (cr.uniform(0.035, 0.07) if u < 0.7 else cr.uniform(0.006, 0.016))
        g.box((x - 0.08, y0 + 1.75, 0.27), (x + 0.08, y1 - 1.5, 0.31), "emit_hearth", hot(t))
    g.anchor("light_cast_a", (FURN[0][0], (y0 + y1) / 2, 0.8))
    g.anchor("light_cast_b", (FURN[1][0], (y0 + y1) / 2, 0.8))
    g.anchor("smoke_cast", ((x0 + x1) / 2, (y0 + y1) / 2, roofp.z_ridge + 1.2))
    # the roof: corrugated sheets lapped two to a slope, a louvred ridge ventilator its whole length
    zr = roofp.z_ridge
    ym = (y0 + y1) / 2
    oh = 0.35
    for sgn in (-1, 1):
        ye = (y0 - oh) if sgn < 0 else (y1 + oh)
        ze = zp - oh * math.tan(math.radians(24))
        n = int((W + 0.6) / 0.76)
        for k in range(n):
            xa_ = x0 - 0.3 + k * (W + 0.6) / n
            xb_ = x0 - 0.3 + (k + 1) * (W + 0.6) / n + 0.03
            for row in range(2):
                f0, f1 = row * 0.5, min(row * 0.5 + 0.56, 1.0)
                p0 = (xa_, ye + (ym - ye) * f0, ze + (zr - ze) * f0 + 0.02 * row)
                p1 = (xb_, ye + (ym - ye) * f0, ze + (zr - ze) * f0 + 0.02 * row)
                p2 = (xb_, ye + (ym - ye) * f1, ze + (zr - ze) * f1 + 0.02 * row)
                if sgn < 0:
                    ik.corrugated(g, p0, p1, p2, jit((0.62, 0.58, 0.55), rng, 0.14, 0.05))
                else:
                    ik.corrugated(g, p1, p0, (xa_, p2[1], p2[2]), jit((0.62, 0.58, 0.55), rng, 0.14, 0.05))
    g.box((x0 + 1.0, ym - 0.9, zr - 0.3), (x1 - 1.0, ym + 0.9, zr + 1.0), "nosnow_interior", (0.03, 0.03, 0.03))
    for k in range(int((W - 2) / 0.45)):
        x = x0 + 1.2 + k * 0.45
        for sy in (-1, 1):
            g.beam((x, ym + sy * 0.92, zr), (x, ym + sy * 0.92, zr + 0.95), 0.04, 0.24, "m_timber", jit(ik.TAR, rng, 0.06), up=(0, sy * 0.5, 0.85))
    for sgn in (-1, 1):
        p0 = (x0 + 0.7, ym + sgn * 1.25, zr + 0.95)
        p1 = (x1 - 0.7, ym + sgn * 1.25, zr + 0.95)
        p2 = (x1 - 0.7, ym, zr + 1.5)
        if sgn < 0:
            ik.corrugated(g, p0, p1, p2, jit((0.55, 0.52, 0.5), rng, 0.1, 0.04))
        else:
            ik.corrugated(g, p1, p0, (x0 + 0.7, ym, zr + 1.5), jit((0.55, 0.52, 0.5), rng, 0.1, 0.04))
    return roofp


def ladle_car(g, rng, x, y, rt, tilt=0.0):
    """A slag ladle car: a cast-iron cup on a four-wheeled frame, the slag in it crusted black and glowing at the lip."""
    g.push(vg.translate(x, y, rt))
    for sx in (-0.9, 0.9):
        for sy in (-1, 1):
            ik.wheel(g, (sx, sy * 0.7175, 0.42), 0.42, rng, axis="y")
    g.box((-1.5, -0.95, 0.75), (1.5, 0.95, 1.05), "m_iron", ik.SOOT)
    g.push(vg.translate(0, 0, 1.05) @ vg.frame((0, 0, 0), (math.cos(math.radians(tilt)), 0, math.sin(math.radians(tilt))), (0, 1, 0)))
    g.lathe([(0.0, 0.0), (0.85, 0.05), (1.25, 0.9), (1.4, 1.6), (1.3, 1.6), (1.15, 0.95), (0.8, 0.2), (0.0, 0.18)], 16, "m_plate_riveted", jit(srgb("#2E2A27"), rng, 0.05))
    g.lathe([(0.0, 1.45), (1.32, 1.45)], 16, "m_coal_spoil", SLAG, cap_ends=False)
    g.lathe([(1.0, 1.47), (1.3, 1.47)], 16, "emit_hearth", (0.35, 0.18, 0.12), cap_ends=False)
    g.pop()
    g.pop()


def steel_yard(g, rng):
    pad = ik.Pad(-19.45, 19.45, -19.45, 19.45, z=0.12, step=0.95, seed=57, relief=0.035, water=(0.3, 0.27, 0.26))
    pad.hole(-13.7, -10.7, 13.7, -3.4)             # the cast house floor
    pad.hole(1.4, -19.1, 12.2, -13.2)              # the engine house
    for (cx, cy, rx, ry, d) in ((-17.0, -9.5, 1.0, 0.6, 0.08), (12.0, 17.5, 0.8, 0.6, 0.08), (-4.0, 18.0, 1.2, 0.5, 0.08), (17.5, -6.0, 0.6, 0.9, 0.08)):
        pad.dip(cx, cy, rx, ry, d)
    pad.tints.append(red_dust(-11.0, -14.0, 10.0, 0.8))
    pad.tints.append(red_dust(-16.0, 2.0, 5.0, 0.6))
    pad.build(g, "m_paving_steelyard", (0.96, 0.95, 0.94), var=0.22, wet=0.5)
    return pad


def build_steelworks(seed=1900):
    """industry_steelworks_1900_a: an ironworks of about 1900 on 5 x 5 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = steel_yard(g, rng)
    for i, ((cx, cy), dxd) in enumerate(zip(FURN, (4.6, -4.2))):
        blast_furnace(g, rng, cx, cy, "ab"[i], dxd)
    for (sx, sy) in STOVES:
        cowper(g, rng, sx, sy)
    # the hot-blast main along the stoves, its branches to each furnace's bustle main
    yb = STOVES[0][1] - 2.7 - 0.9
    ik.pipe(g, [(STOVES[0][0] - 1.0, yb, Z_BLAST), (STOVES[-1][0] + 1.0, yb, Z_BLAST)], 0.55, col=jit(PLATE, rng, 0.05), slot="m_plate_riveted", segs=12)
    for (sx, sy) in STOVES:
        ik.pipe(g, [(sx, sy - 2.65, Z_BLAST), (sx, yb, Z_BLAST)], 0.42, col=jit(PLATE, rng, 0.05), slot="m_plate_riveted", segs=10)
    for (cx, cy) in FURN:
        ik.pipe(g, [(cx, yb, Z_BLAST), (cx, cy + 5.3, Z_BLAST)], 0.5, col=jit(PLATE, rng, 0.05), slot="m_plate_riveted", segs=12)
    for x in np.linspace(STOVES[0][0], STOVES[-1][0], 6):
        g.beam((x, yb, -0.1), (x, yb, Z_BLAST - 0.5), 0.3, 0.3, "m_iron", ik.SOOT, up=(1, 0, 0))
    ik.round_chimney(g, -10.0, 17.8, 0.0, 44.0, 1.2, 0.85, rng, name="chimney_a", plinth=3.4, plinth_w=2.9)
    ik.round_chimney(g, 5.0, 17.8, 0.0, 44.0, 1.2, 0.85, rng, name="chimney_b", plinth=3.4, plinth_w=2.9)
    for (sx, sy) in STOVES:
        cx_ = -10.0 if sx < 0 else 5.0
        ik.pipe(g, [(sx, sy + 2.0, 1.2), (sx, 16.4, 1.2), (cx_ + (0.9 if sx > cx_ else -0.9), 16.4, 1.2)], 0.38, col=jit(srgb("#3A3530"), rng, 0.05), slot="m_iron", segs=8)
    lift_tower(g, rng, -15.6, FURN[0][1], FURN[0][0] - 4.6)
    lift_tower(g, rng, 15.6, FURN[1][1], FURN[1][0] + 4.6)
    cast_house(g, rng, -13.8, 13.8, -10.8, -3.3)
    # the blowing engine house in front, its chimney
    house(g, rng, 1.5, -19.0, 12.1, -13.3, 9.4, 28.0, "x", ops=[(0, s, 1.5, 1.2, 5.6, "arch") for s in (1.6, 4.1, 6.5, 9.0)] +
          [(3, 2.85, 1.5, 1.2, 5.6, "arch"), (2, 2.0, 2.2, 0.0, 3.2, "doorop"), (1, 2.85, 1.5, 1.2, 5.6, "arch")], seed=seed + 3, tint=(0.8, 0.8, 0.84), soot=0.7)
    ik.round_chimney(g, -0.9, -16.0, 0.0, 34.0, 1.0, 0.7, rng, name="chimney_c", plinth=3.0, plinth_w=2.4)
    g.anchor("steam_engine", (6.8, -13.0, 11.0))
    # the siding along the front with ore wagons, the stockyard heaps of ore and coke, limestone
    rt = ik.siding(g, -19.45, -3.4, -17.6, pad.height(-12.0, -17.6) - 0.05, rng, stop="x1")
    ore_wagon(g, -13.2, -17.6, rt, rng)
    ik.heap(g, -14.5, -13.4, 4.4, 1.9, 2.0, "m_ore_iron", (0.95, 0.95, 0.95), seed=91, base=pad.height(-14.5, -13.4) - 0.12, rings=7, segs=26, rough=0.25, sink=0.06)
    ik.heap(g, -6.4, -13.4, 3.6, 1.8, 1.8, "m_coal", COKE, seed=92, base=pad.height(-6.4, -13.4) - 0.12, rings=7, segs=24, rough=0.22, sink=0.06)
    ik.heap(g, -17.4, -5.5, 1.6, 2.6, 1.1, "m_coal_spoil", (0.92, 0.9, 0.84), seed=93, base=pad.height(-17.4, -5.5) - 0.1, rings=5, segs=18, rough=0.2, sink=0.05)
    for (x, y, rz) in ((-11.0, -11.6, 20.0), (-9.6, -11.8, -15.0), (-16.6, -1.6, 80.0)):
        C._barrow(g, x, y, rz, rng, pad, load=True)
    # the slag: a ladle line along the front of the cast house to the slag tip in the front right corner
    rt2 = ik.siding(g, 6.0, 19.45, -12.15, pad.height(12.0, -12.15) - 0.05, rng, gap=0.8)
    ladle_car(g, rng, 14.6, -12.15, rt2, tilt=-32.0)
    ik.heap(g, 16.4, -16.6, 3.0, 2.7, 2.6, "m_coal_spoil", SLAG, seed=94, base=pad.height(16.4, -16.6) - 0.15, top=0.25, rings=8, segs=24, rough=0.3, sink=0.08,
            power=1.2, skirt=1.04)
    g.box((14.3, -14.2, 2.0), (15.6, -13.6, 2.4), "emit_hearth", (0.4, 0.22, 0.14))
    g.anchor("light_slag", (15.0, -14.0, 2.3))
    # a gate and a sleeper fence on the open edges
    C.sleeper_fence(g, (-19.25, 19.25), (-12.5, 19.25), rng, pad.height)
    C.sleeper_fence(g, (19.25, 19.25), (19.25, 6.0), rng, pad.height)
    g.anchor("door", (-1.0, -19.8, 0.0))
    g.anchor("loading_a", (-12.0, -17.6, 1.5))
    # the stock ground behind the right furnace's lift tower: the engine stacks the iron and steel here (pile_steel_0..5)
    piles(g, "steel", (13.0, 15.4, 17.8), (10.0, 13.4), pad.height)
    P = []
    pr = random.Random(seed + 9)
    zf = pad.height
    ik.weeds_along(P, (-19.0, 19.0), (-12.8, 19.0), pr, zf, every=1.6, side=-1, big=0.1, skip=0.5)
    ik.weeds_along(P, (19.2, 19.0), (19.2, 15.6), pr, zf, every=1.6, side=1, big=0.1, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.8}


ASSETS["industry_steelworks_1900_a"] = dict(
    build=build_steelworks, category="building", footprint=[5, 5], footprint_m=[40.0, 40.0], age=0.8, bevel=0.008, strict=True,
    extra=dict(industry="steel_mill", era="brick_and_steam", years=[1850, 1960], cargo={"accepts": ["iron_ore", "coal"], "produces": ["steel"]}),
    cam={"far": dict(shot=(230.0, 135.0, 1.4, 40.0), target=(0, 0, 9.0)), "near": dict(shot=(70.0, 85.0, 2.0, 24.0), target=(-4.0, -8.0, 9.0))},
    notes="Ironworks of about 1900 on 5 x 5 tiles, the chain's landmark: two blast furnaces 23 m to the charging floor (riveted stacks rusting "
          "black toward the top, bustle mains with tuyere pipes, bell tops, gas uptakes, bleeders: anchors steam_bleeder_aa/ab/ba/bb and "
          "smoke_top_a/b; downcomers to dust catchers; the tapholes glow on emit_hearth: light_tap_a/b), four hot-blast stoves 24 m high behind "
          "them on a hot-blast main, two 44 m round chimneys (chimney_a/b), a lift tower beside each furnace with its bridge to the charging "
          "floor, the cast house in front of both (brick arcade, corrugated roof with a louvred ridge, sand floor and pig beds; a cast runs and "
          "glows in the left bed: light_cast_a/b, smoke_cast), a blowing engine house with tall arched windows at the front and a 34 m chimney "
          "(chimney_c, steam_engine), a siding along the front (y = -17.6, buffer stop at x = -3.4) with an ore wagon (loading_a), ore and coke "
          "heaps, limestone, a stock ground behind the right lift tower where the engine stacks the steel (pile_steel_0..5), a ladle line to a slag tip in the front right corner with a ladle tipping and its slag glowing (light_slag), red "
          "ore dust and soot over everything. Gate at the front middle (door)." + _N)


# ================================================================ the engineering works of 1890

def sawtooth(g, rng, x0, x1, y0, y1, nbay, zw, rise=2.8):
    """North-light roofs over a machine shop: bays with their ridges along X, a slated south slope rising to the peak and
    the glazing dropping steeply to the north (+Y) in an iron frame, a valley gutter between bays, the dark shop under the
    glass, the gable ends following the teeth."""
    D = (y1 - y0) / nbay
    for i in range(nbay):
        ya = y0 + i * D
        yb = ya + D
        ypk = ya + D * 0.72
        zpk = zw + rise
        nsl = 7
        gl = 0.62                                   # patent glazing on the south slope above this fraction: daylight both ways
        for k in range(nsl):
            f0, f1 = k / nsl, min((k + 1.25) / nsl, 1.0)
            if f0 >= gl:
                break
            f1 = min(f1, gl + 0.04)
            y_a, y_b = ya + (ypk - ya) * f0, ya + (ypk - ya) * f1
            z_a, z_b = zw + (zpk - zw) * f0, zw + (zpk - zw) * f1
            g.add([(x0 - 0.15, y_a, z_a + 0.015), (x1 + 0.15, y_a, z_a + 0.015), (x1 + 0.15, y_b, z_b), (x0 - 0.15, y_b, z_b)], [(0, 1, 2, 3)], "m_roof_slate",
                  jit((0.78, 0.78, 0.82), rng, 0.05), uv=[(0, 0), (x1 - x0, 0), (x1 - x0, 0.4), (0, 0.4)], uvoff=(rng.uniform(0, 1), 0))
        yg, zg = ya + (ypk - ya) * gl, zw + (zpk - zw) * gl
        g.add([(x0, yg, zg + 0.03), (x1, yg, zg + 0.03), (x1, ypk, zpk), (x0, ypk, zpk)], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
        for x in np.arange(x0 + 0.6, x1, 0.62):
            g.beam((x, yg, zg + 0.06), (x, ypk, zpk + 0.03), 0.04, 0.04, "m_iron", srgb("#2A2C2A"), up=(0, -0.7, 0.7))
        g.beam((x0, yg, zg + 0.05), (x1, yg, zg + 0.05), 0.12, 0.06, "m_iron", ik.SOOT, up=(0, -0.7, 0.7))
        g.add([(x0, ypk, zpk), (x1, ypk, zpk), (x1, yb - 0.15, zw + 0.1), (x0, yb - 0.15, zw + 0.1)], [(0, 1, 2, 3)], "glass_window", (1, 1, 1))
        for x in np.arange(x0 + 0.6, x1, 1.25):
            g.beam((x, ypk, zpk + 0.02), (x, yb - 0.15, zw + 0.12), 0.05, 0.05, "m_iron", srgb("#2A2C2A"), up=(0, 0.6, 0.8))
        for k in range(int((x1 - x0) / 3.0)):          # a light here and there painted over or boarded
            if rng.random() < 0.3:
                xa = x0 + 0.6 + k * 3.0
                g.add([(xa, ypk - 0.01, zpk - 0.04), (xa + 1.25, ypk - 0.01, zpk - 0.04), (xa + 1.25, yb - 0.17, zw + 0.06), (xa, yb - 0.17, zw + 0.06)][::-1], [(0, 1, 2, 3)],
                      "m_paint", jit(srgb("#5A6058"), rng, 0.08))
        g.box((x0 - 0.15, yb - 0.25, zw - 0.05), (x1 + 0.15, yb + 0.05, zw + 0.15), "m_iron", ik.IRON)
        g.beam((x0 - 0.15, ypk, zpk + 0.04), (x1 + 0.15, ypk, zpk + 0.04), 0.12, 0.08, "m_roof_slate_plain", (0.7, 0.7, 0.74), up=Z)
        g.add([(x0 + 0.2, yb - 0.3, zw - 0.6), (x1 - 0.2, yb - 0.3, zw - 0.6), (x1 - 0.2, ya + 0.3, zw - 0.6), (x0 + 0.2, ya + 0.3, zw - 0.6)], [(0, 1, 2, 3)],
              "nosnow_interior", (0.05, 0.05, 0.045))
        for xg, sgn in ((x0, -1), (x1, 1)):
            pts = [(xg, ya, zw), (xg, yb, zw), (xg, ypk, zpk)]
            if sgn < 0:
                pts = pts[::-1]
            g.add(pts, [(0, 1, 2)], "m_brick_red", (0.86, 0.8, 0.76), uv=[(p[1], p[2]) for p in pts])
    return zw + rise


def case(g, x, y, z, rng, w=0.9, d=0.7, h=0.7, rz=0.0):
    """A packing case for machinery going out: planked sides, battens round the edges, a stencilled panel (no words)."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    c = jit(srgb("#9A8468"), rng, 0.1)
    g.box((-w / 2, -d / 2, 0.0), (w / 2, d / 2, h), "m_timber_bare", c, uvoff=(rng.uniform(0, 2), 0))
    bc = tuple(cc * 0.85 for cc in c)
    for sy in (-1, 1):
        for zz in (0.0, h - 0.06):
            g.box((-w / 2 - 0.02, sy * d / 2 - 0.02 * (sy < 0), zz), (w / 2 + 0.02, sy * d / 2 + 0.02 * (sy > 0), zz + 0.06), "m_timber_bare", bc)
        for xx in (-w / 2, w / 2 - 0.06):
            g.box((xx, sy * d / 2 - 0.02 * (sy < 0), 0.06), (xx + 0.06, sy * d / 2 + 0.02 * (sy > 0), h - 0.06), "m_timber_bare", bc)
    g.box((-w * 0.25, -d / 2 - 0.022, h * 0.35), (w * 0.25, -d / 2 - 0.02, h * 0.62), "m_paint", jit(srgb("#2A2826"), rng, 0.1))
    g.pop()


def steel_stock(g, rng, x, y, z):
    """Steel bought in for the works: rolled joists on timber bearers, a stack of plate, bundles of bar."""
    col = jit(srgb("#4A403A"), rng, 0.06)
    for by in (-0.9, 0.9):
        g.box((x - 0.15, y + by - 0.12, z), (x + 3.4, y + by + 0.12, z + 0.2), "m_timber_bare", jit(ik.TIMBER, rng, 0.08))
    for k in range(5):
        for j in range(2 if k < 3 else 1):
            zz = z + 0.2 + j * 0.32
            yy = y - 1.3 + k * 0.6 + j * 0.3
            g.box((x - 0.4, yy - 0.07, zz + 0.03), (x + 4.2, yy + 0.07, zz + 0.27), "m_iron", jit(col, rng, 0.08), skip=("z0", "z1"))
            g.box((x - 0.4, yy - 0.16, zz), (x + 4.2, yy + 0.16, zz + 0.03), "m_iron", jit(col, rng, 0.08), skip=("z0",))
            g.box((x - 0.4, yy - 0.16, zz + 0.27), (x + 4.2, yy + 0.16, zz + 0.3), "m_iron", jit(col, rng, 0.08))
    for k in range(6):
        g.box((x + 5.0 + rng.uniform(-0.04, 0.04), y - 1.2 + rng.uniform(-0.04, 0.04), z + k * 0.05), (x + 7.4, y + 0.4, z + (k + 1) * 0.05 - 0.004), "m_iron",
              jit(col, rng, 0.1))
    for b in range(2):
        for k in range(9):
            g.push(vg.frame((x + 5.0, y + 0.9 + b * 0.55 + (k % 3) * 0.07, z + 0.05 + (k // 3) * 0.07), (1, 0, 0), (0, 1, 0), (0, 0, 1)))
            g.push(vg.frame((0, 0, 0), (0, 0, 1), (0, 1, 0), (-1, 0, 0)))
            g.lathe([(0.03, 0.0), (0.03, 3.0)], 6, "m_iron", jit(ik.RUST, rng, 0.08), cap_ends=False)
            g.pop()
            g.pop()


def build_factory(seed=1891):
    """industry_factory_1890_a: an engineering works of about 1890 on 4 x 4 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = ik.Pad(-15.45, 15.45, -15.45, 15.45, z=0.11, step=0.8, seed=61, relief=0.03, water=(0.34, 0.33, 0.32))
    pad.hole(-15.0, -14.4, -3.7, -9.5)           # the office
    pad.hole(-15.0, -8.4, 8.6, 14.6)             # the shops
    pad.hole(9.6, 6.2, 15.0, 14.6)               # the engine and boiler house
    for (cx, cy, rx, ry, d) in ((3.0, -12.0, 1.0, 0.6, 0.08), (12.5, -2.0, 0.8, 1.0, 0.08), (5.0, 1.5, 0.6, 0.5, 0.06)):
        pad.dip(cx, cy, rx, ry, d)
    for (a, b) in (((-1.5, -15.4), (9.2, -4.0)), ((-0.3, -15.4), (10.2, -4.4))):
        pad.rut(a, b, 0.2, 0.05)
    pad.tints.append(lambda X, Y: np.stack([np.full(X.shape, 0.8), np.full(X.shape, 0.79), np.full(X.shape, 0.78)], 1))
    pad.build(g, "m_paving_setts", (0.86, 0.84, 0.82), var=0.18, wet=0.45)
    # the offices along the street: two storeys of red brick with stone dressings, sashes, a door under a pediment
    ox0, ox1, oy0, oy1, oz = -15.0, -3.7, -14.5, -9.4, 7.2
    roofp, sh = C._building(ox0, oy0, ox1, oy1, oz, 34.0, "x", seed + 1)
    W = ox1 - ox0
    wins = [(0, s, 1.15, z0, h) for s in (1.4, 3.4, 7.9, 9.9) for (z0, h) in ((0.9, 2.1), (4.4, 2.0))] + [(0, 5.65, 1.15, 4.4, 2.0)] + \
           [(3, s, 1.15, z0, h) for s in (1.6, 3.8) for (z0, h) in ((0.9, 2.1), (4.4, 2.0))]
    wo = [(w_, sh.opening(k, s_, w_, z0, h, reveal=0.24)) for (k, s_, w_, z0, h) in wins]
    do = sh.opening(0, W / 2, 1.3, 0.0, 2.6, arch="round", arch_n=8, reveal=0.3)
    sh.build(g, lambda k, s_, z: ("m_brick_red", (0.88, 0.84, 0.82) if z < 0.7 else (1.0, 1.0, 1.0)), clip=roofp.wall_clip(), zsplit=[0.7, 3.9, oz],
             uvoff=(rng.uniform(0, 2), 0), shade=lambda v: (0.8 + 0.2 * min(max(v[2] / 1.4, 0), 1)) * (1.0 - 0.15 * min(max((v[2] - 5.5) / 1.7, 0), 1)), cell=2.0)
    st = jit(srgb("#B9B2A2"), rng, 0.04)
    pt.band(g, sh, 0.7, 0.12, 0.04, "m_ashlar_trim", st, walls=(0, 1, 3))
    pt.band(g, sh, 3.9, 0.18, 0.06, "m_ashlar_trim", st, walls=(0, 3))
    pt.band(g, sh, oz - 0.3, 0.24, 0.12, "m_ashlar_trim", st, walls=(0, 3))
    pt.quoins(g, sh, corners=(0, 3), z0=0.82, z1=oz - 0.35, col=st)
    for (w_, f) in wo:
        g.push(f)
        pt.window(g, w_, 2.0, rng, kind="sash", panes=(2, 2), col=jit(mats.WHITE, rng, 0.04), head="stone", sill_col=st, interior=rng.choice(["blind", "curtains", None]))
        g.pop()
    g.push(do)
    pt.door(g, 1.3, 2.6, rng, col=jit(srgb("#2E3A30"), rng, 0.05), frame_col=jit(srgb("#2E3A30"), rng, 0.05), panels=4, fanlight=0.3, steps=2, anchor="door")
    g.box((-1.1, -0.35, 2.7), (1.1, 0.05, 2.85), "m_ashlar_trim", st, bevel=True)
    g.extrude([(-1.15, -0.35, 2.85), (1.15, -0.35, 2.85), (0.0, -0.35, 3.4)], (0, 0.4, 0), "m_ashlar_trim", st, bevel=True)
    g.pop()
    tk.course_roof(g, ox0, ox1, oy0, oy1, oz, 34.0, rng, col=(0.84, 0.84, 0.88), oh=0.3, verge=0.25)
    ry = (oy0 + oy1) / 2
    for x, nm in ((ox0 + 0.4, "chimney_b"), (ox1 - 0.4, None)):
        tk.stack(g, x, ry, roofp.height(x, ry) - 0.5, roofp.z_ridge + 0.8, rng, [roofp], w=0.6, d=1.0, pots=2, name=nm)
    # the gate beside the offices, open, its piers
    for gx in (-3.3, 0.9):
        g.box((gx - 0.38, -15.4, -0.15), (gx + 0.38, -14.7, 2.6), "m_brick_red", (0.86, 0.8, 0.78), bevel=True)
        g.box((gx - 0.44, -15.44, 2.6), (gx + 0.44, -14.66, 2.78), "m_ashlar_trim", st, bevel=True)
    pt.low_wall(g, (0.9, -15.05), (15.25, -15.05), rng, h=2.0, th=0.3, slot="m_brick_red", col=(0.84, 0.78, 0.74), coping=ik.STONE_GREY, piers=False)
    for sgn, gx in ((-1, -2.9), (1, 0.5)):
        g.push(vg.translate(gx, -14.9, 0.0) @ vg.rot_z(sgn * -100.0))
        pt.iron_gate(g, (0.0, 0.0), (sgn * -1.9, 0.0), h=1.9)
        g.pop()
    # the machine shops: brick walls with iron windows, four north-light bays, a doorway with a rail into the yard
    sx0, sx1, sy0, sy1, sz = -15.0, 8.6, -8.4, 14.6, 5.4
    ssh = pt.Shell(sx0, sy0, sx1, sy1, -0.2, sz)
    sw = [ssh.opening(3, s, 1.6, 1.3, 3.0, arch="seg", rise=0.3, arch_n=8, reveal=0.3) for s in np.arange(1.9, sy1 - sy0 - 1.0, 3.6)]
    sw += [ssh.opening(0, s, 1.6, 1.3, 3.0, arch="seg", rise=0.3, arch_n=8, reveal=0.3) for s in (13.4, 16.8)]
    sw += [ssh.opening(1, s, 1.6, 1.3, 3.0, arch="seg", rise=0.3, arch_n=8, reveal=0.3) for s in (14.0, 17.4)]
    bigd = ssh.opening(0, 20.6, 3.4, 0.0, 3.8, arch="seg", rise=0.4, arch_n=8, reveal=0.4)
    dock = [ssh.opening(1, s, 2.6, 1.1, 2.8, reveal=0.35) for s in (3.0, 7.0)]
    ssh.build(g, ("m_brick_red", (0.84, 0.78, 0.74)), zsplit=[0.6], uvoff=(rng.uniform(0, 2), 0),
              shade=lambda v: (0.78 + 0.22 * min(max(v[2] / 1.4, 0), 1)) * (1.0 - 0.12 * min(max((v[2] - 4.0) / 1.4, 0), 1)), cell=2.5)
    for f in sw:
        g.push(f)
        ik.arched_window(g, 1.6, 3.0, 0.3, rng, nx=3, nz=6, broken=0.06)
        g.pop()
    g.push(bigd)
    more._big_door(g, 3.4, 3.8, rng, (0.5, 0.46, 0.42), open_deg=(0, 88))
    g.add([(-1.7, 3.0, -0.05), (1.7, 3.0, -0.05), (1.7, 3.0, 4.3), (-1.7, 3.0, 4.3)], [(0, 1, 2, 3)], "nosnow_interior", (0.025, 0.022, 0.02))
    g.pop()
    for f in dock:
        g.push(f)
        more._big_door(g, 2.6, 2.8, rng, (0.5, 0.46, 0.42), open_deg=(0, 0) if f is dock[0] else (75, 80))
        g.add([(-1.3, 2.5, -0.05), (1.3, 2.5, -0.05), (1.3, 2.5, 3.2), (-1.3, 2.5, 3.2)], [(0, 1, 2, 3)], "nosnow_interior", (0.025, 0.022, 0.02))
        g.pop()
    sawtooth(g, rng, sx0, sx1, sy0, sy1, 4, sz)
    ik.tramrails(g, (0.6, -8.6, 0.1), (0.6, -15.0, 0.1), rng, gauge=0.76)
    # the loading dock along the shops' east wall with a canopy, a dray backed up, crates and casks
    dx0, dx1, dy0, dy1 = sx1, sx1 + 1.6, -6.4, 4.2
    g.box((dx0, dy0, -0.1), (dx1, dy1, 1.1), "m_brick_red", (0.78, 0.72, 0.7), bevel=True)
    g.box((dx0, dy0 - 0.05, 1.1), (dx1 + 0.1, dy1 + 0.05, 1.22), "m_ashlar_trim", st, bevel=True)
    for y in np.linspace(dy0 + 0.3, dy1 - 0.3, 4):
        g.beam((dx1 + 0.45, y, 1.2), (dx1 + 0.45, y, 4.1), 0.14, 0.14, "m_iron", ik.IRON, up=(1, 0, 0))
    th = math.radians(10)
    for k in range(int((dy1 - dy0 + 0.6) / 0.76)):
        ya, yb_ = dy0 - 0.3 + k * 0.76, dy0 - 0.3 + (k + 1) * 0.76 + 0.02
        ik.corrugated(g, (dx1 + 0.9, yb_, 4.1), (dx1 + 0.9, ya, 4.1), (sx1 + 0.02, ya, 4.1 + (dx1 + 0.9 - sx1) * math.tan(th)), jit((0.72, 0.68, 0.64), rng, 0.12, 0.04))
    for k in range(5):
        case(g, dx0 + 0.75, dy0 + 0.7 + k * 1.1, 1.22, rng, w=1.0, d=0.8, h=rng.uniform(0.6, 0.95), rz=rng.uniform(-5, 5))
    for k in range(3):
        g.push(vg.translate(0, 0, 1.22))
        more.barrel(g, dx0 + 0.8, dy1 - 0.6 - k * 0.7, rng, h=0.8, r=0.28)
        g.pop()
    g.anchor("loading_a", (dx1 + 0.2, -0.8, 1.22))
    # the stock ground in front of the dock: the engine stacks the goods here (pile_goods_0..5)
    piles(g, "goods", (11.95, 14.35), (-9.0, -5.6, -2.2), pad.height)
    # the yard: steel stock, castings, crates, a hand crane
    steel_stock(g, rng, 1.6, -11.0, pad.height(3.0, -11.0) - 0.02)
    zc = pad.height(12.5, -12.8) - 0.02
    for k in range(7):                               # cast-iron pipes stacked on timbers
        row = 0 if k < 4 else 1
        yy = -14.1 + (k if k < 4 else k - 3.5) * 0.56
        g.push(vg.frame((10.8, yy, zc + 0.3 + row * 0.5), (0, 0, 1), (0, 1, 0), (1, 0, 0)))
        g.lathe([(0.22, 0.0), (0.27, 0.0), (0.27, 0.25), (0.24, 0.3), (0.24, 3.4), (0.2, 3.4), (0.2, 0.3), (0.22, 0.25)], 10, "m_iron", jit(ik.RUST, rng, 0.08),
                cap_ends=False)
        g.pop()
    for xx in (11.2, 13.6):
        g.box((xx - 0.1, -14.5, zc), (xx + 0.1, -11.9, zc + 0.08), "m_timber_bare", jit(ik.TIMBER, rng, 0.08))
    cx_, cy_ = 6.2, -4.2
    z = pad.height(cx_, cy_)
    g.lathe([(0.0, -0.1), (0.42, -0.1), (0.42, 0.4), (0.0, 0.4)], 10, "m_ashlar_trim", ik.STONE_GREY, center=(cx_, cy_, z))
    g.beam((cx_, cy_, 0.4), (cx_, cy_, 6.2), 0.26, 0.26, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=(1, 0, 0))
    g.beam((cx_, cy_, 1.2), (cx_ - 4.6, cy_ - 2.0, 5.6), 0.22, 0.22, "m_timber_bare", jit(ik.TIMBER, rng, 0.06), up=(0, 0, 1))
    ik.rope(g, [(cx_, cy_, 6.0), (cx_ - 4.6, cy_ - 2.0, 5.6), (cx_ - 4.6, cy_ - 2.0, 2.6)], r=0.02)
    g.lathe([(0.0, 0.0), (0.06, 0.0), (0.12, -0.12), (0.06, -0.22), (0.0, -0.22)], 8, "m_iron", ik.IRON, center=(cx_ - 4.6, cy_ - 2.0, 2.6))
    g.box((cx_ - 0.35, cy_ + 0.2, 1.0), (cx_ + 0.35, cy_ + 0.5, 1.6), "m_iron", jit(ik.OXIDE, rng, 0.05))
    # the engine and boiler house at the back, the square stack
    house(g, rng, 9.6, 6.2, 15.0, 14.6, 5.2, 30.0, "y", ops=[(3, 2.4, 1.3, 1.0, 2.6, "arch"), (0, 2.7, 2.0, 0.0, 2.8, "doorop"), (1, 4.2, 1.3, 1.0, 2.6, "arch")],
          seed=seed + 4, tint=(0.8, 0.8, 0.84), soot=0.75)
    ik.square_stack(g, 12.4, 3.6, 0.0, 27.0, 2.3, 1.45, rng, name="chimney_a")
    g.anchor("steam_a", (12.3, 14.6, 6.5))
    for (x, y) in ((11.0, 1.6), (13.8, 1.6)):
        ik.heap(g, x, y, 0.9, 0.7, 0.45, "m_coal", (0.9, 0.9, 0.9), seed=int(x * 7), base=pad.height(x, y) - 0.08, rings=4, segs=14, rough=0.25, sink=0.04)
    P = []
    pr = random.Random(seed + 9)
    zf = pad.height
    ik.weeds_along(P, (15.2, 5.6), (15.2, 0.0), pr, zf, every=1.4, side=1, big=0.15, skip=0.45)
    ik.weeds_along(P, (15.2, -11.0), (15.2, -14.6), pr, zf, every=1.4, side=1, big=0.15, skip=0.45)
    ik.weeds_along(P, (1.4, -14.8), (15.0, -14.8), pr, zf, every=1.4, side=-1, big=0.1, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.75}


ASSETS["industry_factory_1890_a"] = dict(
    build=build_factory, category="building", footprint=[4, 4], footprint_m=[32.0, 32.0], age=0.75, bevel=0.008, strict=True,
    extra=dict(industry="factory", era="brick_and_steam", years=[1850, 1945], cargo={"accepts": ["steel"], "produces": ["goods"]}),
    cam={"far": dict(shot=(200.0, 135.0, 1.4, 40.0), target=(0, 0, 4.0)), "near": dict(shot=(56.0, 85.0, 2.0, 24.0), target=(2.0, -8.0, 3.5))},
    notes="Engineering works of about 1890 on 4 x 4 tiles, making goods from steel: a two-storey brick office along the street (sashes, stone "
          "bands and quoins, a door under a pediment: anchor door, two stacks: chimney_b), an open iron gate into a setted yard, machine shops "
          "behind with iron windows and four north-light (sawtooth) bays, a big doorway with a narrow-gauge rail out into the yard, a loading dock "
          "with a canopy on the shops' east side (packing cases and casks on it: loading_a at its edge), a stock ground in front of it "
          "where the engine stacks the goods (pile_goods_0..5), steel stock on bearers (joists, plate, "
          "bar), castings, a timber yard crane, an engine and boiler house at the back with a 27 m square stack (chimney_a, steam_a), coal by "
          "the boilers." + _N)


# ================================================================ modern helpers

CLAD_GREY = (0.82, 0.84, 0.86)
CLAD_BLUE = (0.72, 0.82, 0.95)       # tints on m_clad_profiled multiply a levelled grey photograph: keep them near 1, the hue only
CLAD_GREEN = (0.74, 0.82, 0.72)
CLAD_CREAM = srgb("#C8C2AE")


def clad_shed(g, rng, x0, y0, x1, y1, ze, pitch, col, ops=(), dado=1.8, dado_slot="m_brick_buff", rooflights=4, walls=(0, 1, 2, 3), seed=0,
              roof_col=None, monitor=False, band=None):
    """A portal-frame shed of the 1960s on: profiled steel cladding over a dado of brick or blockwork, a shallow roof of
    profiled sheet with its ribs running down the slope and strips of translucent roof lights, gutters, downpipes. Ridge
    along X. ops: [(wall, s, w, h, kind)] kind = "shutter" (a roller shutter, closed), "shutter_up" (raised, the dark
    inside), "door" (a personnel door) or "louvre" (a louvred vent high up). Returns the ridge height."""
    roofp = rf.ridge_piece(x0, x1, y0, y1, ze, pitch, "x", (0.0, 0.0), oh=0.25, verge=(0.15, 0.15), verge_kind=("plain", "plain"), sag=0.0, seed=seed)
    sh = pt.Shell(x0, y0, x1, y1, -0.15, roofp.z_ridge)
    made = []
    for (k, s_, w, h, kind) in ops:
        z0 = 0.0 if kind in ("shutter", "shutter_up", "door") else (1.2 if kind.startswith("dock") else ze - h - 0.8)
        made.append((kind, w, h, sh.opening(k, s_, w, z0, h, reveal=0.12)))
    ccol = jit(col, rng, 0.03)
    bcol = jit(band[2], rng, 0.03) if band else None

    def wall_mat(k, s_, z):
        if z < dado:
            return (dado_slot, (0.9, 0.88, 0.86))
        if band and band[0] - 1e-3 <= z <= band[1] + 1e-3 and z < ze + 1e-3:
            return ("m_clad_profiled", bcol)
        return ("m_clad_profiled", ccol)
    sh.build(g, wall_mat, clip=roofp.wall_clip(), walls=walls, zsplit=[dado] + ([band[0], band[1]] if band else []), uvoff=(rng.uniform(0, 3), 0),
             shade=lambda v: 0.86 + 0.14 * min(max((v[2] - dado) / 3.0, 0), 1), cell=3.0, bevel=False)
    if band:
        for k in walls:
            w_ = sh.walls[k]
            n = np.array([w_["n"][0], w_["n"][1], 0.0])
            for zz in band[:2]:
                g.beam(sh.point(k, 0.0, zz, 0.0) + n * 0.035, sh.point(k, w_["L"], zz, 0.0) + n * 0.035, 0.06, 0.05, "m_alu", tk.ALU, up=Z)
    # a flashing over the dado, corner trims
    for k in walls:
        w_ = sh.walls[k]
        a = sh.point(k, 0.0, dado, 0.0)
        b = sh.point(k, w_["L"], dado, 0.0)
        n = np.array([w_["n"][0], w_["n"][1], 0.0])
        g.beam(a + n * 0.04, b + n * 0.04, 0.08, 0.06, "m_alu", tk.ALU, up=Z)
    for (cx, cy), need in (((x0, y0), (0, 3)), ((x1, y0), (0, 1)), ((x1, y1), (1, 2)), ((x0, y1), (2, 3))):
        if all(k in walls for k in need):
            g.box((cx - 0.09, cy - 0.09, dado), (cx + 0.09, cy + 0.09, ze), "m_alu", jit(col, rng, 0.03))
    for kind, w, h, f in made:
        g.push(f)
        if kind.startswith("dock"):
            # a dock door: a black dock shelter round it, rubber buffers, the leveller's lip, a light
            for sx in (-1, 1):
                g.box((sx * (w / 2 + 0.3) - 0.3, -0.7, -0.2), (sx * (w / 2 + 0.3) + 0.3, -0.02, h - 0.005), "m_matte", (0.06, 0.06, 0.06))
                g.box((sx * (w / 2 - 0.25) - 0.18, -0.25, -0.5), (sx * (w / 2 - 0.25) + 0.18, -0.02, -0.15), "m_matte", (0.05, 0.05, 0.05))
            g.box((-w / 2 - 0.6, -0.71, h), (w / 2 + 0.6, -0.02, h + 0.6), "m_matte", (0.06, 0.06, 0.06))
            g.box((-w / 2, -0.08, -0.06), (w / 2, 0.08, 0.006), "m_iron", jit(srgb("#C8A23A"), rng, 0.08))
            g.box((w / 2 + 0.75, -0.22, h - 0.2), (w / 2 + 1.0, -0.02, h - 0.05), "m_alu", tk.ALU_DARK)
            kind = "shutter" if kind == "dock" else "shutter_up"
        if kind in ("shutter", "shutter_up"):
            hs = h if kind == "shutter" else 0.6
            g.add([(-w / 2, 0.08, h - hs), (w / 2, 0.08, h - hs), (w / 2, 0.08, h), (-w / 2, 0.08, h)], [(0, 1, 2, 3)], "m_clad_profiled",
                  jit(srgb("#8A8E90"), rng, 0.05), uv=[(h - hs, 0), (h - hs, w), (h, w), (h, 0)])
            g.box((-w / 2 - 0.12, -0.05, h + 0.01), (w / 2 + 0.12, 0.12, h + 0.5), "m_alu", jit(col, rng, 0.04))
            for sx in (-1, 1):
                g.box((sx * w / 2 - 0.08, -0.04, 0.0), (sx * w / 2 + 0.08, 0.08, h), "m_paint", jit(srgb("#C8A23A"), rng, 0.08))
            if kind == "shutter_up":
                g.add([(-w / 2, 3.0, -0.05), (w / 2, 3.0, -0.05), (w / 2, 3.0, h), (-w / 2, 3.0, h)], [(0, 1, 2, 3)], "nosnow_interior", (0.04, 0.04, 0.04))
        elif kind == "door":
            g.box((-w / 2, 0.06, 0.0), (w / 2, 0.1, h), "m_paint", jit(srgb("#3E4A56"), rng, 0.06))
            g.box((-w / 2 - 0.3, -0.5, h + 0.05), (w / 2 + 0.3, 0.05, h + 0.15), "m_alu", tk.ALU)
        elif kind == "louvre":
            for zz in np.arange(0.1, h, 0.15):
                g.beam((-w / 2, 0.02, zz), (w / 2, 0.02, zz), 0.12, 0.02, "m_alu", tk.ALU_DARK, up=(0, -0.7, 0.7))
            g.add([(-w / 2, 0.3, 0.0), (w / 2, 0.3, 0.0), (w / 2, 0.3, h), (-w / 2, 0.3, h)], [(0, 1, 2, 3)], "nosnow_interior", (0.03, 0.03, 0.03))
        g.pop()
    # the roof: two planes of profiled sheet (ribs down the slope), roof lights, a ridge capping, gutters
    th = math.radians(pitch)
    zr = roofp.z_ridge
    ym = (y0 + y1) / 2
    rc = roof_col or jit((0.78, 0.8, 0.82), rng, 0.03)
    oh = 0.25
    for sgn in (-1, 1):
        ye = (y0 - oh) if sgn < 0 else (y1 + oh)
        ze_ = ze - oh * math.tan(th)
        L = math.hypot(ym - ye, zr - ze_)
        pts = [(x0 - 0.15, ye, ze_), (x1 + 0.15, ye, ze_), (x1 + 0.15, ym, zr), (x0 - 0.15, ym, zr)]
        if sgn > 0:
            pts = [pts[1], pts[0], pts[3], pts[2]]
        g.add(pts, [(0, 1, 2, 3)], "m_clad_profiled", rc, uv=[(0, 0), (x1 - x0 + 0.3, 0), (x1 - x0 + 0.3, L), (0, L)] if sgn < 0 else
              [(x1 - x0 + 0.3, 0), (0, 0), (0, L), (x1 - x0 + 0.3, L)])
        n = rooflights
        for i in range(n):
            xa = x0 + (i + 0.5) * (x1 - x0) / n - 0.9
            for f0, f1 in ((0.25, 0.4), (0.6, 0.75)):
                pa = (xa, ye + (ym - ye) * f0, ze_ + (zr - ze_) * f0 + 0.03)
                pb = (xa + 1.8, ye + (ym - ye) * f0, ze_ + (zr - ze_) * f0 + 0.03)
                pc = (xa + 1.8, ye + (ym - ye) * f1, ze_ + (zr - ze_) * f1 + 0.03)
                pd = (xa, ye + (ym - ye) * f1, ze_ + (zr - ze_) * f1 + 0.03)
                q = [pa, pb, pc, pd] if sgn < 0 else [pb, pa, pd, pc]
                g.add(q, [(0, 1, 2, 3)], "m_matte", jit(srgb("#B8BAAA"), rng, 0.05))
        g.beam((x0 - 0.15, ye, ze_ - 0.1), (x1 + 0.15, ye, ze_ - 0.1), 0.18, 0.15, "m_alu", tk.ALU_DARK, up=Z)
    g.beam((x0 - 0.15, ym, zr + 0.06), (x1 + 0.15, ym, zr + 0.06), 0.5, 0.06, "m_alu", jit(rc, rng, 0.03), up=Z)
    for (x, y_) in ((x0 + 0.3, y0 - 0.12), (x1 - 0.3, y0 - 0.12), (x0 + 0.3, y1 + 0.12), (x1 - 0.3, y1 + 0.12)):
        g.beam((x, y_, -0.05), (x, y_, ze - 0.15), 0.1, 0.1, "m_alu", tk.ALU_DARK, up=(1, 0, 0))
    if monitor:
        mw = (y1 - y0) * 0.18
        g.box((x0 + 2.0, ym - mw, zr - 0.3), (x1 - 2.0, ym + mw, zr + 1.6), "m_clad_profiled", jit(col, rng, 0.03))
        g.box((x0 + 1.8, ym - mw - 0.3, zr + 1.6), (x1 - 1.8, ym + mw + 0.3, zr + 1.75), "m_alu", jit(rc, rng, 0.03))
        for x in np.arange(x0 + 2.5, x1 - 2.0, 2.0):
            for sy in (-1, 1):
                g.box((x, ym + sy * mw - 0.03 * (sy < 0), zr + 0.3), (x + 1.2, ym + sy * mw + 0.03 * (sy > 0), zr + 1.4), "m_alu", tk.ALU_DARK)
    return zr


def steel_stair(g, a, b, rng, col, w=0.9):
    """A steel stair with stringers and a handrail from a to b."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    t = d / np.linalg.norm(d)
    side = np.cross(t, Z)
    side /= np.linalg.norm(side)
    for sg in (-1, 1):
        g.beam(a + side * sg * w / 2, b + side * sg * w / 2, 0.05, 0.22, "m_iron", col, up=np.cross(side, t))
        g.beam(a + side * sg * w / 2 + Z * 1.0, b + side * sg * w / 2 + Z * 1.0, 0.04, 0.04, "m_iron", col, up=Z)
    n = max(2, int((b[2] - a[2]) / 0.22))
    for i in range(1, n):
        p = a + d * i / n
        g.box((p[0] - abs(side[0]) * w / 2 - 0.13 * abs(t[0]), p[1] - abs(side[1]) * w / 2 - 0.13 * abs(t[1]), p[2] - 0.03),
              (p[0] + abs(side[0]) * w / 2 + 0.13 * abs(t[0]), p[1] + abs(side[1]) * w / 2 + 0.13 * abs(t[1]), p[2]), "m_iron", col)


def conveyor(g, rng, a, b, col, w=1.6, h=1.6, clad=True, legs=True, ground=None):
    """An inclined belt conveyor in a gallery: a lattice truss, a clad housing over the belt (or open with the belt and
    its idlers), trestle legs to the ground under it."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    L = np.linalg.norm(d)
    t = d / L
    side = np.cross(t, Z)
    side /= np.linalg.norm(side)
    up = np.cross(side, t)
    for sg in (-1, 1):
        girder(g, a + side * sg * w / 2, b + side * sg * w / 2, 0.9, up, col, rng, w=0.1, panel=1.6)
    if clad:
        # the gallery: a box of profiled sheet over the truss, a walkway down one side
        q = [a + up * 0.9 + side * -w / 2, b + up * 0.9 + side * -w / 2, b + up * (0.9 + h) + side * -w / 2, a + up * (0.9 + h) + side * -w / 2]
        g.add(q, [(0, 1, 2, 3)], "m_clad_profiled", jit(CLAD_GREY, rng, 0.04), uv=[(0, 0), (L, 0), (L, h), (0, h)])
        q = [b + up * 0.9 + side * w / 2, a + up * 0.9 + side * w / 2, a + up * (0.9 + h) + side * w / 2, b + up * (0.9 + h) + side * w / 2]
        g.add(q, [(0, 1, 2, 3)], "m_clad_profiled", jit(CLAD_GREY, rng, 0.04), uv=[(0, 0), (L, 0), (L, h), (0, h)])
        q = [a + up * (0.9 + h) + side * -w / 2 - side * 0.1, b + up * (0.9 + h) + side * -w / 2 - side * 0.1, b + up * (0.9 + h) + side * w / 2 + side * 0.1,
             a + up * (0.9 + h) + side * w / 2 + side * 0.1]
        g.add(q[::-1], [(0, 1, 2, 3)], "m_clad_profiled", jit((0.7, 0.72, 0.74), rng, 0.04), uv=[(0, 0), (0, w), (L, w), (L, 0)])
    else:
        g.add([a + up * 0.95 + side * -0.5, b + up * 0.95 + side * -0.5, b + up * 0.95 + side * 0.5, a + up * 0.95 + side * 0.5], [(0, 1, 2, 3)], "m_matte",
              (0.08, 0.08, 0.08))
        n = int(L / 1.5)
        for i in range(n):
            p = a + t * (L * (i + 0.5) / n) + up * 0.85
            g.beam(p - side * 0.55, p + side * 0.55, 0.12, 0.12, "m_iron", ik.SOOT, up=t)
    if legs:
        n = max(1, int(L / 7.0))
        for i in range(1, n + 1):
            p = a + t * (L * i / (n + 1))
            if p[2] < 1.0:
                continue
            zg = ground(p[0], p[1]) if ground else 0.0
            for sg in (-1, 1):
                g.beam(np.array([p[0], p[1], zg - 0.1]) + side * sg * (w / 2 + 0.3), p + side * sg * w / 2, 0.2, 0.2, "m_iron", col, up=t)
            g.beam(p + side * -(w / 2 + 0.2) - Z * 0.2, p + side * (w / 2 + 0.2) - Z * 0.2, 0.18, 0.2, "m_iron", col, up=Z)


# ================================================================ the open-pit ore mine of 1970

def _rrect(x0, y0, x1, y1, r, n=4):
    """A rounded rectangle outline, CCW from above."""
    pts = []
    for (cx, cy, a0) in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def quarry(g, rng, x0, x1, y0, y1, levels, P=None):
    """A benched opencast working cut into a raised ore body: the ground rises from the working floor at the front (y0) in
    steep faces of broken red ore and rock, each topped by a bench with a haul track, to the unworked top with its soil and
    grass, the sides falling away as spoil slopes. levels: [(y_face_foot, y_face_top, z_bench)] from the front. One height
    grid, each quad on ore (faces), the yard (benches) or soil (the top). Returns height(x, y)."""
    rs = np.random.RandomState(7)
    off = rs.uniform(0, 40, 3)

    def terr(X, Y):
        H = np.zeros_like(X)
        for (ya, yb, zt) in levels:
            f = ik.smooth((Y - ya) / max(yb - ya, 1e-3))
            H = np.maximum(H, zt * f)
        side = ik.smooth(np.minimum(X - x0, x1 - X) / 4.5)
        back = ik.smooth((y1 - Y) / 1.2)
        P3 = np.stack([X.ravel() * 0.9 + off[0], Y.ravel() * 0.9 + off[1], np.full(X.size, off[2])], 1).astype(np.float32)
        nz = ik.NZ.fbm(P3, 3).reshape(X.shape)
        return H * side * back + 0.35 * nz * np.clip(H / 3.0, 0, 1)
    nx = int((x1 - x0) / 0.55)
    ny = int((y1 - y0) / 0.3)
    xs, ys = np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    H = terr(X, Y) + 0.08
    V = np.stack([X.ravel(), Y.ravel(), H.ravel()], 1)
    groups = {"m_ore_iron": [], "m_paving_steelyard": [], "m_paving_mud": []}
    top = max(z for (_, _, z) in levels)
    for i in range(nx):
        for j in range(ny):
            q = (i * (ny + 1) + j, (i + 1) * (ny + 1) + j, (i + 1) * (ny + 1) + j + 1, i * (ny + 1) + j + 1)
            z = H.ravel()[list(q)]
            slope = (z.max() - z.min()) / 0.55
            zc = z.mean()
            if zc > top - 0.35:
                groups["m_paving_mud"].append(q)
            else:
                groups["m_ore_iron" if slope > 0.9 else "m_paving_steelyard"].append(q)
    P3 = np.stack([V[:, 0] * 0.35 + off[1], V[:, 1] * 0.35 + off[2], np.full(len(V), off[0])], 1).astype(np.float32)
    nz = ik.NZ.fbm(P3, 2)
    # the benches are ore too, trodden and dusty: one slot, so no stair of material changes where the slope eases
    groups["m_ore_iron"] += groups.pop("m_paving_steelyard")
    slope_k = np.zeros(len(V))
    Hm = H.ravel()
    gy = np.gradient(H, axis=1).ravel() / ((y1 - y0) / ny)
    slope_k = np.clip(np.abs(gy) / 1.2, 0.0, 1.0)
    for slot, faces in groups.items():
        if not faces:
            continue
        if slot == "m_ore_iron":
            base = np.array([0.66, 0.58, 0.56])[None, :] * (1 - slope_k)[:, None] + np.array([0.96, 0.9, 0.88])[None, :] * slope_k[:, None]
        else:
            base = np.array([0.62, 0.66, 0.48])[None, :]
        C = base * (1.0 + 0.18 * nz)[:, None]
        g.add(V, faces, slot, C)
    # grass and weeds on the unworked top and the spoil slopes at the sides
    if P is not None:
        pr = random.Random(5)
        for _ in range(26):
            x, y = pr.uniform(x0 + 1.0, x1 - 1.0), pr.uniform(levels[-1][1] + 0.4, y1 - 0.6)
            ik.plant(P, "grass_tuft_a", (x, y, float(terr(np.array([[x]]), np.array([[y]]))[0, 0]) + 0.06), pr, 1.0)
    return lambda x, y: float(terr(np.array([[x]]), np.array([[y]]))[0, 0]) + 0.08


# ---------------------------------------------------------------- heavy plant (shared by the 1970 mine and steelworks)

PLANT_YELLOW = srgb("#B3A066")       # plant yellow, faded by twenty summers to a chalky ochre
MUD = srgb("#6A5040")                 # the mud of the pit, a red-brown


def dirty(col, k):
    """A tint dulled toward the pit's mud by k (0 clean .. 1 all mud)."""
    return tuple(c * (1 - k) + m * k for c, m in zip(col, MUD))


def cbox(g, lo, hi, slot, col, ch=0.15, bottom=True):
    """A box with its vertical edges chamfered (cab and machinery-house corners rounded off by the press brake)."""
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    ch = min(ch, (x1 - x0) / 3, (y1 - y0) / 3)
    out = [(x0 + ch, y0), (x1 - ch, y0), (x1, y0 + ch), (x1, y1 - ch), (x1 - ch, y1), (x0 + ch, y1), (x0, y1 - ch), (x0, y0 + ch)]
    g.prism(out, z0, z1, slot, col, cap_bottom=bottom)


def chips(g, rng, a, u, v, n, col_bg):
    """Paint chips and rust spots on a panel: small quads a hair proud of the plane a + s u + t v (s, t in 0..1)."""
    a, u, v = (np.asarray(p, float) for p in (a, u, v))
    nrm = np.cross(u, v)
    nrm = nrm / np.linalg.norm(nrm) * 0.004
    for _ in range(n):
        s, t = rng.uniform(0.05, 0.9), rng.uniform(0.05, 0.9)
        w, h = rng.uniform(0.04, 0.16), rng.uniform(0.03, 0.12)
        p = a + u * s + v * t + nrm
        du, dv = u / np.linalg.norm(u) * w, v / np.linalg.norm(v) * h
        c = jit(rng.choice([srgb("#5A3E2E"), srgb("#3A3632"), srgb("#7A5A3A")]), rng, 0.1)
        g.add([p, p + du, p + du + dv, p + dv], [(0, 1, 2, 3)], "m_matte", c)


def tyre(g, rng, at, r=0.95, w=0.62, axis="y", lugs=16, mud=0.5):
    """An earthmover tyre: a lathed carcass with shoulders and a tread band, chevron lugs round it, a steel wheel rim,
    caked mud on the lower part."""
    fr = vg.frame(at, (1, 0, 0), (0, 0, 1), (0, 1, 0)) if axis == "y" else vg.frame(at, (0, 1, 0), (0, 0, 1), (1, 0, 0))
    g.push(fr)
    rub = (0.05, 0.048, 0.046)
    g.lathe([(r * 0.55, -w / 2), (r * 0.82, -w / 2 - 0.03), (r - 0.07, -w / 2 + 0.02), (r - 0.04, -w / 2 + 0.08), (r - 0.04, w / 2 - 0.08), (r - 0.07, w / 2 - 0.02),
             (r * 0.82, w / 2 + 0.03), (r * 0.55, w / 2)], 20, "m_matte", rub, cap_ends=False)
    g.lathe([(0.0, -w / 2 + 0.02), (r * 0.55, -w / 2 + 0.02)], 14, "m_iron", jit(srgb("#4A4844"), rng, 0.05), cap_ends=False)
    g.lathe([(0.0, w / 2 - 0.02), (r * 0.55, w / 2 - 0.02)][::-1], 14, "m_iron", jit(srgb("#4A4844"), rng, 0.05), cap_ends=False)
    g.lathe([(0.0, w / 2 + 0.06), (0.22, w / 2 + 0.06), (0.22, w / 2 - 0.02)], 10, "m_iron", ik.SOOT, cap_ends=False)
    for k in range(lugs):
        a = 2 * math.pi * k / lugs
        for side in (-1, 1):
            g.push(vg.frame((0, 0, 0), (math.cos(a), math.sin(a), 0), (-math.sin(a), math.cos(a), 0)))
            g.box((r - 0.05, -0.06 + side * 0.05, side * 0.05 if side > 0 else -w / 2 + 0.04), (r + 0.045, 0.06 + side * 0.05, w / 2 - 0.04 if side > 0 else -0.05),
                  "m_matte", rub)
            g.pop()
    g.pop()
    if mud > 0:
        # caked mud on the tyre's lower half, outer face
        for _ in range(int(6 * mud)):
            a = rng.uniform(math.pi * 1.1, math.pi * 1.9)
            p = np.asarray(at, float) + np.array([math.cos(a) * r * 0.8, 0.0, math.sin(a) * r * 0.8])
            n = (0, 1, 0) if axis == "y" else (1, 0, 0)
            sz = rng.uniform(0.12, 0.3)
            g.blob(tuple(p + np.array(n) * (w / 2 + 0.02) * (1 if rng.random() < 0.5 else -1)), (sz, sz * 0.5 if axis == "x" else sz, sz * 0.6), "m_matte",
                   jit(MUD, rng, 0.1), seed=rng.randrange(9999), detail=0, lump=0.3)


def crawler(g, rng, y, L=6.2, W=1.25, H=1.3, col=None):
    """A crawler track along X at side y: the side frame, the track belt in shoes with grousers running round the drive
    tumbler and the idler, the bottom rollers, mud packed in."""
    col = col or PLANT_YELLOW
    R = H / 2
    xa, xb = -L / 2 + R, L / 2 - R
    path = []
    for t in np.linspace(0, 1, 9):
        path.append((xa + (xb - xa) * t, -R))
    for a in np.linspace(-math.pi / 2, math.pi / 2, 9)[1:]:
        path.append((xb + R * math.cos(a), R * math.sin(a)))
    for t in np.linspace(1, 0, 9)[1:]:
        path.append((xa + (xb - xa) * t, R))
    for a in np.linspace(math.pi / 2, 3 * math.pi / 2, 9)[1:]:
        path.append((xa + R * math.cos(a), R * math.sin(a)))
    pts3 = [(px, y, pz + R + 0.02) for (px, pz) in path]
    shoe = jit(srgb("#3A3632"), rng, 0.05)
    g.sweep([(-W / 2, -0.06), (W / 2, -0.06), (W / 2, 0.06), (-W / 2, 0.06)], pts3 + [pts3[0]], "m_iron", shoe, up=(0, 1, 0), caps=False)
    # grousers: one bar per shoe across the belt
    per = 0.4
    tot = 2 * (xb - xa) + 2 * math.pi * R
    n = int(tot / per)
    for i in range(n):
        s_ = i * tot / n
        if s_ < xb - xa:
            px, pz, nx, nz = xa + s_, -R, 0.0, -1.0
        elif s_ < xb - xa + math.pi * R:
            a = -math.pi / 2 + (s_ - (xb - xa)) / R
            px, pz, nx, nz = xb + R * math.cos(a), R * math.sin(a), math.cos(a), math.sin(a)
        elif s_ < 2 * (xb - xa) + math.pi * R:
            px, pz, nx, nz = xb - (s_ - (xb - xa) - math.pi * R), R, 0.0, 1.0
        else:
            a = math.pi / 2 + (s_ - 2 * (xb - xa) - math.pi * R) / R
            px, pz, nx, nz = xa + R * math.cos(a), R * math.sin(a), math.cos(a), math.sin(a)
        c = (px + nx * 0.08, y, pz + nz * 0.08 + R + 0.02)
        g.push(vg.frame(c, (nz, 0, -nx), (0, 1, 0), (nx, 0, nz)))
        g.box((-0.035, -W / 2, -0.03), (0.035, W / 2, 0.06), "m_iron", jit(shoe, rng, 0.08), skip=("z0",))
        g.pop()
    # the side frame inside the loop, rollers, tumbler and idler
    g.box((xa, y - W / 2 + 0.08, 0.32), (xb, y + W / 2 - 0.08, H - 0.12), "m_paint", dirty(col, 0.55))
    for k in range(5):
        rx = xa + 0.3 + k * (xb - xa - 0.6) / 4
        g.push(vg.frame((rx, y, 0.3), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        g.lathe([(0.0, -W / 2 + 0.1), (0.18, -W / 2 + 0.1), (0.18, W / 2 - 0.1), (0.0, W / 2 - 0.1)], 10, "m_iron", ik.SOOT)
        g.pop()
    for (ex, teeth) in ((xa, True), (xb, False)):
        g.push(vg.frame((ex, y, R + 0.02), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        g.lathe([(0.0, -W / 2 - 0.06), (R - 0.12, -W / 2 - 0.06), (R - 0.12, -W / 2 + 0.02), (R - 0.12, W / 2 - 0.02), (R - 0.12, W / 2 + 0.06), (0.0, W / 2 + 0.06)], 14,
                "m_iron", dirty(col, 0.6) if not teeth else ik.SOOT)
        g.pop()
    for _ in range(5):
        mx = rng.uniform(xa, xb)
        g.blob((mx, y + rng.choice((-1, 1)) * (W / 2 + 0.03), rng.uniform(0.15, 0.5)), (rng.uniform(0.2, 0.45), 0.08, rng.uniform(0.1, 0.25)), "m_matte",
               jit(MUD, rng, 0.1), seed=rng.randrange(9999), detail=0, lump=0.3)


def excavator(g, rng, x, y, z, rz, col=None, scale=1.0, raised=False):
    """An electric rope shovel of the 1970s: crawlers with shoes and grousers, the carbody and swing circle, the machinery
    house with its rounded corners, louvres and handrails, a counterweight at the back, the operator's cab at the front left,
    the A-frame, a box boom with stiffeners and its point sheaves, the suspension ropes, the twin dipper handle through the
    shipper shaft, the dipper with its teeth and door, the hoist ropes. Paint faded to chalky ochre, chipped, mud low down."""
    col = col or jit(PLANT_YELLOW, rng, 0.03)
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz) @ np.diag([scale, scale, scale, 1.0]))
    for sy in (-1.75, 1.75):
        crawler(g, rng, sy, col=col)
    cbox(g, (-1.9, -1.2, 0.5), (1.9, 1.2, 1.35), "m_paint", dirty(col, 0.5), ch=0.5)
    g.lathe([(0.0, 1.35), (2.15, 1.35), (2.15, 1.55), (0.0, 1.55)], 24, "m_iron", ik.SOOT)
    g.box((-3.8, -2.35, 1.55), (2.7, 2.35, 1.85), "m_iron", jit(srgb("#3E3A36"), rng, 0.05))
    # the machinery house and its counterweight, louvres down both sides, a crowned roof with a handrail
    hc = jit(col, rng, 0.03)
    cbox(g, (-3.5, -2.2, 1.85), (1.6, 2.2, 4.75), "m_paint", hc, ch=0.4)
    g.box((-4.05, -2.25, 1.75), (-3.45, 2.25, 3.7), "m_paint", dirty(hc, 0.35), skip=("z0",))
    for sy in (-1, 1):
        yy = sy * 2.2
        for k in range(3):
            xa = -2.9 + k * 1.3
            for zz in np.arange(2.7, 3.9, 0.16):
                g.beam((xa, yy + sy * 0.02, zz), (xa + 0.9, yy + sy * 0.02, zz), 0.12, 0.02, "m_alu", tk.ALU_DARK, up=(0, -sy * 0.7, 0.7))
            g.add([(xa, yy - sy * 0.002, 2.6), (xa + 0.9, yy - sy * 0.002, 2.6), (xa + 0.9, yy - sy * 0.002, 4.0), (xa, yy - sy * 0.002, 4.0)][::sy], [(0, 1, 2, 3)],
                  "nosnow_interior", (0.03, 0.03, 0.03))
        chips(g, rng, (-3.3, yy + sy * 0.005, 1.9), (4.6, 0, 0), (0, 0, 0.6), 10, hc)
    g.box((-3.4, -2.1, 4.75), (1.5, 2.1, 4.85), "m_paint", dirty(hc, 0.2))
    railing(g, [(-3.4, -2.1), (1.5, -2.1), (1.5, 2.1), (-3.4, 2.1), (-3.4, -2.1)], 4.85, rng, jit(srgb("#3A3632"), rng, 0.05), h=0.95, post_every=1.2)
    steel_stair(g, (-0.6, 2.95, 1.6), (-3.0, 2.95, 4.85), rng, jit(srgb("#3A3632"), rng, 0.05), w=0.7)
    # the cab: rounded corners, windows on three sides, a sun visor, the door
    cc = jit(col, rng, 0.03)
    cbox(g, (1.6, -2.35, 1.85), (3.0, -0.95, 4.35), "m_paint", cc, ch=0.28)
    g.box((1.55, -2.45, 4.35), (3.15, -0.85, 4.48), "m_paint", dirty(cc, 0.2))
    g.add([(3.002, -2.15, 3.0), (3.002, -1.15, 3.0), (3.002, -1.15, 4.15), (3.002, -2.15, 4.15)], [(0, 1, 2, 3)], "glass_cab", (1, 1, 1))
    g.add([(1.9, -2.352, 3.0), (2.65, -2.352, 3.0), (2.65, -2.352, 4.15), (1.9, -2.352, 4.15)][::-1], [(0, 1, 2, 3)], "glass_cab", (1, 1, 1))
    g.box((3.0, -2.3, 4.2), (3.35, -1.0, 4.26), "m_paint", dirty(cc, 0.3))
    # the A-frame
    apex = np.array([-0.5, 0.0, 10.4])
    for sy in (-1, 1):
        g.beam((-1.3, sy * 1.6, 4.85), apex + (0, sy * 0.4, 0), 0.32, 0.4, "m_paint", hc, up=(1, 0, 0))
        g.beam((-3.3, sy * 1.5, 4.85), apex + (0, sy * 0.4, 0), 0.28, 0.34, "m_paint", hc, up=(1, 0, 0))
    g.push(vg.frame(apex + (0, 0, 0.1), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
    g.lathe([(0.0, -0.55), (0.45, -0.55), (0.45, 0.55), (0.0, 0.55)], 12, "m_iron", ik.SOOT)
    g.pop()
    # the boom: a tapering box with stiffener bands, its foot pin, the point sheaves
    foot = np.array([2.3, 0.0, 2.1])
    point = np.array([11.4, 0.0, 11.2])
    g.beam(foot, point, 0.78, 1.0, "m_paint", hc, up=(-0.7, 0, 0.7), taper=0.62)
    t = (point - foot) / np.linalg.norm(point - foot)
    for f in np.linspace(0.12, 0.88, 7):
        p = foot + (point - foot) * f
        wf = 1.0 - 0.38 * f
        g.beam(p - t * 0.05, p + t * 0.05, 0.84 * wf, 1.06 * wf, "m_paint", dirty(hc, 0.15), up=(-0.7, 0, 0.7))
    chips(g, rng, foot + (0, -0.4, 0.3), point - foot, (0, 0, 0.4), 8, hc)
    for sy in (-0.32, 0.32):
        g.push(vg.frame(point + (0.1, sy, 0.2), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
        g.lathe([(0.0, -0.12), (0.62, -0.12), (0.62, 0.12), (0.0, 0.12)], 16, "m_iron", ik.SOOT)
        g.pop()
    for sy in (-0.35, 0.35):
        ik.rope(g, [apex + (0, sy, 0.1), point + (-0.4, sy, 0.7)], r=0.04)
    # the shipper shaft saddle, the twin dipper handle, the dipper
    sad = foot + (point - foot) * 0.42
    g.box((sad[0] - 0.55, -0.75, sad[2] - 0.4), (sad[0] + 0.55, 0.75, sad[2] + 0.5), "m_paint", dirty(hc, 0.25))
    hb = sad + np.array([-1.6, 0, 0.9])
    he = np.array([7.6, 0.0, 7.0]) if raised else np.array([10.4, 0.0, 3.2])
    for sy in (-0.48, 0.48):
        g.beam(hb + (0, sy, 0), he + (0, sy, 0), 0.32, 0.42, "m_paint", dirty(hc, 0.2), up=(0, 1, 0))
    d = (he - hb) / np.linalg.norm(he - hb)
    g.push(vg.frame(he, (d[0], 0, d[2]), (0, 1, 0), (-d[2], 0, d[0])))
    dc = jit((0.78, 0.76, 0.74), rng, 0.05)
    g.hexa([(-0.6, -1.05, -1.2), (1.6, -1.15, -1.0), (1.6, 1.15, -1.0), (-0.6, 1.05, -1.2), (-0.6, -1.0, 0.9), (1.9, -1.1, 0.9), (1.9, 1.1, 0.9), (-0.6, 1.0, 0.9)],
           "m_plate_riveted", dc)
    for k in range(5):
        yy = -0.9 + k * 0.45
        g.hexa([(1.85, yy - 0.12, -1.0), (2.35, yy - 0.06, -0.95), (2.35, yy + 0.06, -0.95), (1.85, yy + 0.12, -1.0),
                (1.85, yy - 0.12, -0.75), (2.35, yy - 0.06, -0.88), (2.35, yy + 0.06, -0.88), (1.85, yy + 0.12, -0.75)], "m_iron", jit(srgb("#5A5650"), rng, 0.05))
    ik.load(g, -0.5, 1.7, -0.95, 0.95, 0.85, 0.35, "m_ore_iron", (0.9, 0.9, 0.9), seed=rng.randrange(999), n=5)
    g.pop()
    for sy in (-0.3, 0.3):
        ik.rope(g, [point + (0.6, sy, 0.0), he + np.array([1.2, sy, 1.4])], r=0.045)
    g.pop()


def dump_truck(g, rng, x, y, z, rz, load=True):
    """A rigid haul truck of the 1970s (about 35 t): the cab on the left deck over the front axle with its windows, the
    radiator grille and the deck's handrail and ladder, a shaped dump body with ribs and a canopy over the cab, the hoist
    rams, lugged tyres (duals at the back), faded yellow, mud up the lower third."""
    col = jit(PLANT_YELLOW, rng, 0.04)
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    fa, ra = 2.05, -1.75
    for sy in (-1.42, 1.42):
        tyre(g, rng, (fa, sy, 0.95), axis="y")
    for sy in (-1.12, -1.82, 1.12, 1.82):
        tyre(g, rng, (ra, sy, 0.95), axis="y", mud=0.4)
    low = dirty(col, 0.6)
    for sy in (-0.5, 0.5):
        g.box((-3.0, sy - 0.12, 0.75), (3.1, sy + 0.12, 1.3), "m_iron", dirty(srgb("#3A3632"), 0.4))
    g.box((ra - 0.25, -1.4, 0.75), (ra + 0.25, 1.4, 1.15), "m_iron", ik.SOOT)
    g.box((3.35, -1.9, 0.65), (3.7, 1.9, 1.0), "m_paint", dirty(col, 0.5))
    g.box((3.0, -0.95, 0.95), (3.36, 0.95, 2.2), "m_paint", dirty(col, 0.3))
    for zz in np.arange(1.05, 2.15, 0.13):
        g.beam((3.37, -0.85, zz), (3.37, 0.85, zz), 0.05, 0.1, "m_iron", ik.SOOT, up=(0.7, 0, 0.7))
    g.box((0.9, -0.95, 1.3), (3.0, 0.95, 2.3), "m_paint", col)
    g.box((1.85, -2.0, 2.2), (3.55, 2.0, 2.32), "m_iron", jit(srgb("#3E3A36"), rng, 0.05))
    railing(g, [(3.55, -2.0), (3.55, 2.0)], 2.32, rng, jit(srgb("#3A3632"), rng, 0.05), h=0.9, post_every=1.0)
    pt.ladder(g, (3.62, -1.55, 0.62), (3.5, -1.55, 2.25), rng, w=0.42)
    cc = jit(col, rng, 0.03)
    cbox(g, (1.0, -1.98, 2.32), (2.75, -0.5, 4.2), "m_paint", cc, ch=0.18)
    g.box((0.95, -2.03, 4.2), (2.8, -0.45, 4.3), "m_paint", dirty(cc, 0.2))
    g.add([(2.752, -1.85, 3.2), (2.752, -0.65, 3.2), (2.752, -0.65, 4.05), (2.752, -1.85, 4.05)], [(0, 1, 2, 3)], "glass_cab", (1, 1, 1))
    g.add([(1.25, -1.982, 3.2), (2.5, -1.982, 3.2), (2.5, -1.982, 4.05), (1.25, -1.982, 4.05)][::-1], [(0, 1, 2, 3)], "glass_cab", (1, 1, 1))
    g.add([(1.25, -0.498, 3.2), (2.5, -0.498, 3.2), (2.5, -0.498, 4.05), (1.25, -0.498, 4.05)], [(0, 1, 2, 3)], "glass_cab", (1, 1, 1))
    g.beam((2.6, -2.0, 3.9), (2.9, -2.45, 3.9), 0.04, 0.04, "m_iron", ik.SOOT, up=Z)
    g.box((2.85, -2.5, 3.6), (2.9, -2.4, 3.95), "m_matte", (0.05, 0.05, 0.05))
    # the dump body: a floor rising to the tail, flared sides with ribs and a top rail, a front wall and the canopy over the cab
    bc = jit(col, rng, 0.03)
    zf = 2.05
    fl = [(0.85, zf), (-3.0, zf), (-4.0, zf + 0.75)]
    for (a_, b_) in zip(fl[:-1], fl[1:]):
        g.add([(a_[0], -1.75, a_[1]), (b_[0], -1.75, b_[1]), (b_[0], 1.75, b_[1]), (a_[0], 1.75, a_[1])][::-1], [(0, 1, 2, 3)], "m_paint", dirty(bc, 0.3))
    for sy in (-1, 1):
        q = [(0.85, sy * 1.75, zf), (-4.0, sy * 1.75, zf + 0.75), (-4.0, sy * 1.98, 3.55), (1.05, sy * 1.98, 3.75)]
        g.add(q if sy > 0 else q[::-1], [(0, 1, 2, 3)], "m_paint", bc)
        g.add(q[::-1] if sy > 0 else q, [(0, 1, 2, 3)], "m_paint", dirty(bc, 0.4))
        for xr in np.linspace(-3.5, 0.5, 5):
            zt = 3.55 + (xr + 4.0) / 5.05 * 0.2
            zb = zf + max(0.0, (-3.0 - xr)) * 0.75
            g.box((xr - 0.07, sy * 1.98 - 0.05 + (0.05 if sy < 0 else 0), zb), (xr + 0.07, sy * 1.98 + (0.05 if sy > 0 else 0), zt), "m_paint", dirty(bc, 0.15))
        g.beam((-4.05, sy * 2.0, 3.55), (1.1, sy * 2.0, 3.76), 0.14, 0.14, "m_paint", dirty(bc, 0.1), up=Z)
        chips(g, rng, (-3.8, sy * 1.99 + sy * 0.003, 2.4), (4.4, 0, 0.15), (0, 0, 1.0), 9, bc)
        for _ in range(6):
            mx = rng.uniform(-3.6, 0.6)
            g.blob((mx, sy * 2.0, zf + 0.2), (rng.uniform(0.2, 0.5), 0.06, rng.uniform(0.1, 0.3)), "m_matte", jit(MUD, rng, 0.1), seed=rng.randrange(9999), detail=0,
                   lump=0.3)
    g.add([(0.85, -1.75, zf), (0.85, 1.75, zf), (1.05, 1.98, 3.75), (1.05, -1.98, 3.75)], [(0, 1, 2, 3)], "m_paint", bc)
    g.add([(1.05, -1.98, 3.75), (1.05, 1.98, 3.75), (1.05, 1.98, 4.55), (1.05, -1.98, 4.55)], [(0, 1, 2, 3)], "m_paint", bc)
    g.box((1.05, -2.02, 4.45), (3.05, 2.02, 4.6), "m_paint", dirty(bc, 0.15))
    for sy in (-0.7, 0.7):
        ik.pipe(g, [(0.4, sy, 1.3), (0.6, sy, zf - 0.05)], 0.11, col=tk.ALU, slot="m_alu", segs=6)
    if load:
        ik.load(g, -3.6, 0.75, -1.7, 1.7, zf + 0.9, 0.85, "m_ore_iron", (0.9, 0.9, 0.9), seed=rng.randrange(999), n=6)
    g.pop()


def build_ironmine_modern(seed=1970):
    """industry_ironmine_1970_a: an opencast ore working of about 1970 on 3 x 3 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = ik.Pad(-11.45, 11.45, -11.45, 11.45, z=0.1, step=0.6, seed=71, relief=0.03, water=(0.36, 0.22, 0.17))
    for (cx, cy, rx, ry, d) in ((6.0, -9.5, 1.0, 0.6, 0.08), (-8.5, -9.0, 0.8, 0.9, 0.08), (-3.0, -2.0, 1.4, 0.7, 0.1)):
        pad.dip(cx, cy, rx, ry, d)
    for (a_, b_) in (((-11.4, -8.6), (11.4, -8.6)), ((-11.4, -10.2), (11.4, -10.2)), ((-4.0, -1.0), (4.0, -8.0))):
        pad.rut(a_, b_, 0.3, 0.06)
    pad.tints.append(red_dust(-1.0, -3.0, 13.0, 0.85))
    pad.build(g, "m_paving_steelyard", (1.0, 0.9, 0.86), var=0.2, wet=0.45)
    # the working: three benches up into the ore body behind the floor
    P = []
    levels = [(0.2, 1.7, 3.4), (3.6, 4.9, 6.6), (6.8, 8.0, 9.6)]
    hq = quarry(g, rng, -11.4, 11.4, -0.4, 11.4, levels, P)
    # broken ore at the foot of each face, boulders
    for (ya, yb, zt) in levels:
        zprev = 0.1 if ya < 1 else max(z for (y_, _, z) in levels if y_ < ya)
        for _ in range(9):
            x = rng.uniform(-7.0, 7.0)
            y = ya - rng.uniform(0.1, 0.5)
            ik.heap(g, x, y, rng.uniform(0.7, 1.3), rng.uniform(0.4, 0.7), rng.uniform(0.3, 0.7), "m_ore_iron", (0.85, 0.8, 0.78), seed=rng.randrange(999),
                    base=hq(x, y) - 0.1, rings=3, segs=10, rough=0.35, sink=0.02)
        for _ in range(10):
            x = rng.uniform(-7.5, 7.5)
            y = ya - rng.uniform(0.2, 1.2)
            sz = rng.uniform(0.18, 0.4)
            g.blob((x, y, hq(x, y) + sz * 0.4), (sz, sz * 0.8, sz * 0.6), "m_ore_iron", jit((0.8, 0.72, 0.7), rng, 0.1), seed=rng.randrange(9999), detail=0, lump=0.35)
    # the shovel at the foot of the bottom face, loading a truck
    # a mid-size shovel at the foot of the face, swung round with a full dipper over the crusher hopper; a loaded truck
    # pulling away toward the bunker
    excavator(g, rng, -4.0, -2.4, hq(-4.0, -2.4) - 0.05, 0.0, scale=0.8, raised=True)
    dump_truck(g, rng, 0.0, -6.6, pad.height(0.0, -6.6) - 0.02, 0.0, load=True)
    # the crusher hopper on the floor and the clad conveyor up to the loading bunker over the road at the front right
    hx, hy = 4.2, -1.8
    zf = pad.height(hx, hy) - 0.05
    g.box((hx - 1.6, hy - 1.6, zf), (hx + 1.6, hy + 1.6, zf + 2.6), "m_stone_concrete", (0.78, 0.74, 0.7))
    g.hexa([(hx - 1.5, hy - 1.5, zf + 2.6), (hx + 1.5, hy - 1.5, zf + 2.6), (hx + 1.5, hy + 1.5, zf + 2.6), (hx - 1.5, hy + 1.5, zf + 2.6),
            (hx - 2.2, hy - 2.2, zf + 4.2), (hx + 2.2, hy - 2.2, zf + 4.2), (hx + 2.2, hy + 2.2, zf + 4.2), (hx - 2.2, hy + 2.2, zf + 4.2)], "m_plate_riveted",
           jit((0.86, 0.82, 0.78), rng, 0.05), skip=("z1",))
    ik.heap(g, hx, hy, 1.9, 1.9, 0.6, "m_ore_iron", (0.9, 0.9, 0.9), seed=81, base=zf + 3.6, rings=4, segs=14, rough=0.3, sink=0.02, skirt=1.0)
    steel_stair(g, (hx - 2.4, hy + 1.0, zf), (hx - 2.4, hy - 1.6, zf + 4.2), rng, jit(srgb("#3A3632"), rng, 0.05))
    bx, by = 6.8, -7.6
    a = np.array([hx + 0.6, hy - 1.0, zf + 1.4])
    b = np.array([bx - 1.0, by + 2.6, 10.0])
    conveyor(g, rng, a, b, jit(srgb("#4A4A48"), rng, 0.04), ground=pad.height)
    for sx in (-2.45, 2.45):
        for sy in (-2.0, 2.0):
            g.box((bx + sx - 0.3, by + sy - 0.35, -0.1), (bx + sx + 0.3, by + sy + 0.35, 6.4), "m_stone_concrete", (0.76, 0.75, 0.72), bevel=True)
    g.box((bx - 2.6, by - 2.6, 6.4), (bx + 2.6, by + 2.6, 7.0), "m_stone_concrete", (0.74, 0.73, 0.7), bevel=True)
    g.box((bx - 2.5, by - 2.5, 7.0), (bx + 2.5, by + 2.5, 11.2), "m_clad_profiled", jit(CLAD_GREY, rng, 0.04))
    g.box((bx - 2.7, by - 2.7, 11.2), (bx + 2.7, by + 2.7, 11.4), "m_alu", tk.ALU_DARK)
    g.hexa([(bx - 0.6, by - 0.6, 4.4), (bx + 0.6, by - 0.6, 4.4), (bx + 0.6, by + 0.6, 4.4), (bx - 0.6, by + 0.6, 4.4),
            (bx - 2.2, by - 2.2, 6.4), (bx + 2.2, by - 2.2, 6.4), (bx + 2.2, by + 2.2, 6.4), (bx - 2.2, by + 2.2, 6.4)], "m_plate_riveted", jit((0.86, 0.82, 0.78), rng, 0.05),
           skip=("z1",))
    steel_stair(g, (bx + 3.3, by + 2.4, 0.1), (bx + 3.3, by - 2.2, 7.0), rng, jit(srgb("#3A3632"), rng, 0.05))
    g.anchor("loading_a", (bx, by, 4.0))
    dump_truck(g, rng, bx, by + 0.4, pad.height(bx, by), 90.0, load=False)
    # the stock ground by the road: the engine stacks the ore here (pile_ore_0..5); the site cabin, a fuel tank
    piles(g, "ore", (-10.0, -7.6, -5.2), (-9.9, -6.5), pad.height)
    cxo, cyo = 0.6, -10.2
    g.box((cxo - 2.0, cyo - 1.2, 0.1), (cxo + 2.0, cyo + 1.2, 2.7), "m_clad_profiled", jit(CLAD_GREEN, rng, 0.04))
    g.box((cxo - 2.1, cyo - 1.3, 2.7), (cxo + 2.1, cyo + 1.3, 2.85), "m_alu", tk.ALU_DARK)
    for xx in (cxo - 1.2, cxo + 0.8):
        g.box((xx - 0.45, cyo - 1.22, 1.1), (xx + 0.45, cyo - 1.2, 2.1), "glass_window", (1, 1, 1))
    g.box((cxo + 1.4, cyo - 1.22, 0.1), (cxo + 1.9, cyo - 1.2, 2.2), "m_paint", jit(srgb("#3E4A56"), rng, 0.05))
    g.push(vg.frame((9.2, -2.2, 1.25), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, -1.6), (0.9, -1.6), (0.9, 1.6), (0.0, 1.6)], 14, "m_paint", jit(srgb("#3E5A3E"), rng, 0.06))
    g.pop()
    for sx in (-1.0, 1.0):
        g.box((8.6 + sx - 0.1, -2.8, 0.0), (8.6 + sx + 0.1, -1.6, 0.5), "m_stone_concrete", (0.76, 0.75, 0.72))
    g.anchor("door", (0.0, -11.8, 0.0))
    pr = random.Random(seed + 9)
    zf_ = pad.height
    ik.weeds_along(P, (-11.1, -11.1), (-11.1, -1.0), pr, zf_, every=1.4, side=-1, big=0.1, skip=0.5)
    ik.weeds_along(P, (11.1, -1.0), (11.1, -11.0), pr, zf_, every=1.4, side=1, big=0.1, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.6}


ASSETS["industry_ironmine_1970_a"] = dict(
    build=build_ironmine_modern, category="building", footprint=[3, 3], footprint_m=[24.0, 24.0], age=0.6, bevel=0.008, strict=True,
    extra=dict(industry="iron_mine", era="concrete_and_sodium", years=[1955, 2100], cargo={"produces": ["iron_ore"]}),
    cam={"far": dict(shot=(170.0, 135.0, 1.4, 40.0), target=(0, 0, 0.0)), "near": dict(shot=(46.0, 85.0, 2.0, 32.0), target=(0.0, -2.0, -1.0))},
    notes="Opencast ore working of about 1970 on 3 x 3 tiles: the ore body rises behind the working floor in three benched faces of broken "
          "red ore and rock (3.4, 6.6 and 9.6 m), haul benches between, the unworked top under soil and grass, the sides falling away as spoil "
          "slopes (all above z = 0: nothing is dug below the terrain); an electric rope shovel at the foot of the bottom face swinging "
          "a full dipper over the crusher hopper, a loaded dump truck pulling away, a crusher hopper on the floor and a clad conveyor gallery up to a steel loading bunker on concrete legs over the loading road "
          "at the front right (an empty truck waits under it: loading_a), the stock ground by the road where the engine stacks "
          "ore (pile_ore_0..5), a site cabin, a fuel tank, red dust and ruts over "
          "the floor. Gate at the front middle (door)." + _N)



# ================================================================ the integrated steelworks of 1970

BF = (-8.6, 4.4)              # the blast furnace
BF_TOP = 36.0
STOVES70 = ((-16.3, 16.3), (-10.1, 16.3), (-3.9, 16.3))     # west and back, where the game camera sees two of them past the tower
DUSTC = (-0.8, 3.0)


def concrete_stack(g, rng, x, y, h, r0, r1, name=None, bands=True):
    """A tall reinforced concrete stack: a tapering shell in pour rings, two red and white bands under the top for
    aircraft, a platform with a handrail near the top, the soot of its own smoke on the lip."""
    n = 12
    for k in range(n):
        za, zb = h * k / n, h * (k + 1) / n
        ra, rb = r0 + (r1 - r0) * k / n, r0 + (r1 - r0) * (k + 1) / n
        c = jit((0.78, 0.77, 0.74), rng, 0.03)
        if bands and k >= n - 2:
            c = jit(srgb("#A8463A") if k % 2 else srgb("#D8D4CC"), rng, 0.04)
        if k == n - 1:
            c = tuple(cc * 0.55 for cc in c)
        g.lathe([(ra, za), (rb, zb)], 20, "m_stone_concrete" if not (bands and k >= n - 2) else "m_paint", c, center=(x, y, 0.0), cap_ends=False)
    g.lathe([(r1, h), (r1 + 0.15, h), (r1 + 0.15, h + 0.4), (r1 - 0.25, h + 0.4), (r1 - 0.25, h - 1.0)], 20, "m_stone_concrete", (0.3, 0.29, 0.28), center=(x, y, 0.0),
            cap_ends=False)
    g.add([(x + (r1 - 0.25) * math.cos(a), y + (r1 - 0.25) * math.sin(a), h - 0.6) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)], [tuple(range(14))],
          "nosnow_interior", (0.01, 0.01, 0.01))
    zp = h * 0.86
    rp = r0 + (r1 - r0) * 0.86
    g.lathe([(rp - 0.02, zp), (rp + 1.1, zp), (rp + 1.1, zp + 0.1), (rp - 0.02, zp + 0.1)], 20, "m_iron", ik.SOOT, center=(x, y, 0.0), cap_ends=False)
    pts = [(x + (rp + 1.05) * math.cos(a), y + (rp + 1.05) * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 17)]
    for a_, b_ in zip(pts[:-1], pts[1:]):
        g.beam((a_[0], a_[1], zp + 1.05), (b_[0], b_[1], zp + 1.05), 0.04, 0.04, "m_iron", ik.SOOT, up=Z)
    if name:
        g.anchor(name, (x, y, h + 0.5))


def modern_furnace(g, rng, cx, cy):
    """A big blast furnace of about 1970 in its steel tower: the hearth in cooling staves with their water pipes, the
    bosh and the welded stack, the bustle main and tuyeres, the tower's four corner columns and braced floors, the top
    with its four uptakes, bleeders and the downcomer to the dust catcher. The tapholes glow in the cast house."""
    plate = jit((0.95, 0.92, 0.9), rng, 0.04)        # a tint on the riveted plate photograph, which carries its own rust
    g.lathe([(6.6, -0.2), (6.6, 1.0), (5.4, 1.0)], 32, "m_stone_concrete", (0.7, 0.68, 0.66), center=(cx, cy, 0.0), cap_ends=False)
    g.lathe([(5.4, 1.0), (5.4, 9.0)], 32, "m_plate_riveted", tuple(c * 0.85 for c in plate), center=(cx, cy, 0.0), cap_ends=False)
    for z in np.linspace(1.8, 8.2, 7):
        g.lathe([(5.41, z - 0.12), (5.55, z - 0.08), (5.55, z + 0.08), (5.41, z + 0.12)], 32, "m_iron", ik.SOOT, center=(cx, cy, 0.0), cap_ends=False)
    g.lathe([(5.4, 9.0), (6.2, 13.0)], 32, "m_plate_riveted", plate, center=(cx, cy, 0.0), cap_ends=False)
    rings = 8
    for k in range(rings):
        za, zb = 13.0 + (BF_TOP - 13.0) * k / rings, 13.0 + (BF_TOP - 13.0) * (k + 1) / rings
        ra, rb = 6.2 - 1.9 * k / rings, 6.2 - 1.9 * (k + 1) / rings
        c = tuple(cc * (1.0 - 0.25 * (k + 0.5) / rings) * rng.uniform(0.94, 1.05) for cc in plate)
        g.lathe([(ra, za), (rb, zb)], 32, "m_plate_riveted", c, center=(cx, cy, 0.0), cap_ends=False, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
    ring_pipe(g, cx, cy, 14.5, 7.4, 0.75, tuple(c * 0.85 for c in plate), segs=28)
    for i in range(14):
        a = 2 * math.pi * i / 14
        ca, sa = math.cos(a), math.sin(a)
        ik.pipe(g, [(cx + 7.4 * ca, cy + 7.4 * sa, 13.8), (cx + 7.3 * ca, cy + 7.3 * sa, 9.0), (cx + 5.6 * ca, cy + 5.6 * sa, 7.0)], 0.18, col=ik.SOOT, slot="m_iron", segs=6)
    # the tower: four corner columns, floors at intervals, X bracing on the outer faces
    d = 8.6
    col = jit(srgb("#7E7870"), rng, 0.04)
    cs = [(cx - d, cy - d), (cx + d, cy - d), (cx + d, cy + d), (cx - d, cy + d)]
    for (x, y) in cs:
        g.beam((x, y, -0.1), (x, y, BF_TOP + 4.0), 0.7, 0.7, "m_iron", col, up=(1, 0, 0))
        g.box((x - 0.8, y - 0.8, -0.15), (x + 0.8, y + 0.8, 0.4), "m_stone_concrete", (0.72, 0.7, 0.68))
    floors = [11.0, 20.0, 28.0, BF_TOP]
    for z in floors:
        for k in range(4):
            p_, q_ = cs[k], cs[(k + 1) % 4]
            g.beam((p_[0], p_[1], z), (q_[0], q_[1], z), 0.45, 0.8, "m_iron", col, up=Z)
    for i, (za, zb) in enumerate(zip([0.5] + floors[:-1], floors)):
        for k in range(4):
            if k == 0 and za < 11.5:
                continue
            p_, q_ = cs[k], cs[(k + 1) % 4]
            g.beam((p_[0], p_[1], za + 0.4), (q_[0], q_[1], zb - 0.4), 0.25, 0.25, "m_iron", col, up=Z)
            g.beam((q_[0], q_[1], za + 0.4), (p_[0], p_[1], zb - 0.4), 0.25, 0.25, "m_iron", col, up=Z)
    # the top floor is a ring of grating round the throat, not a slab over the whole tower (the stoves show past it)
    deck(g, cx - 5.4, cy - 5.4, cx + 5.4, cy + 5.4, BF_TOP, rng, jit(srgb("#6A6660"), rng, 0.04))
    for k in range(4):
        p_, q_ = cs[k], cs[(k + 1) % 4]
        m_ = ((p_[0] + q_[0]) / 2, (p_[1] + q_[1]) / 2)
        g.beam((m_[0], m_[1], BF_TOP - 0.3), (cx + (m_[0] - cx) * 0.63, cy + (m_[1] - cy) * 0.63, BF_TOP - 0.3), 0.4, 0.6, "m_iron", col, up=Z)
    deck(g, cx - 4.0, cy - 4.0, cx + 4.0, cy + 4.0, BF_TOP + 4.0, rng, jit(srgb("#6A6660"), rng, 0.04))
    for (x, y) in ((cx - 3.8, cy - 3.8), (cx + 3.8, cy - 3.8), (cx + 3.8, cy + 3.8), (cx - 3.8, cy + 3.8)):
        g.beam((x, y, BF_TOP), (x, y, BF_TOP + 3.9), 0.3, 0.3, "m_iron", col, up=(1, 0, 0))
    steel_stair(g, (cx + d - 1.0, cy - d - 1.2, 0.1), (cx + d - 1.0, cy - d + 6.0, 11.0), rng, jit(srgb("#C8A23A"), rng, 0.06))
    # the top: the bell-less top's hopper, four uptakes rising and joining, the bleeders, the downcomer
    g.lathe([(4.3, BF_TOP), (3.6, BF_TOP + 2.0), (2.2, BF_TOP + 3.0), (2.2, BF_TOP + 6.0), (0.0, BF_TOP + 6.0)], 20, "m_plate_riveted", tuple(c * 0.7 for c in plate),
            center=(cx, cy, 0.0), cap_ends=False)
    zu = BF_TOP + 9.0
    ups = [(cx + 3.0 * math.cos(a), cy + 3.0 * math.sin(a)) for a in (math.radians(45), math.radians(135), math.radians(225), math.radians(315))]
    for (x, y) in ups:
        ik.pipe(g, [(x, y, BF_TOP + 1.0), (x, y, zu)], 0.75, col=tuple(c * 0.75 for c in plate), slot="m_plate_riveted", segs=12)
        ik.pipe(g, [(x, y, zu), (x, y, zu + 3.2)], 0.35, col=ik.SOOT, slot="m_iron", segs=8)
        g.lathe([(0.0, 0.0), (0.6, 0.0), (0.5, 0.25), (0.0, 0.3)], 10, "m_iron", ik.SOOT, center=(x, y, zu + 3.18))
    ik.pipe(g, [ups[0] + (zu - 0.6,), ups[1] + (zu - 0.6,)], 0.8, col=tuple(c * 0.75 for c in plate), slot="m_plate_riveted", segs=12)
    ik.pipe(g, [ups[3] + (zu - 0.6,), ups[2] + (zu - 0.6,)], 0.8, col=tuple(c * 0.75 for c in plate), slot="m_plate_riveted", segs=12)
    dx, dy = DUSTC
    ik.pipe(g, [(cx, ups[0][1], zu - 0.6), (cx + 3.0, cy + 1.0, zu - 1.5), (dx, dy, zu - 6.0), (dx, dy, 17.5)], 1.0, col=tuple(c * 0.75 for c in plate),
            slot="m_plate_riveted", segs=12)
    ik.pipe(g, [(cx, ups[3][1], zu - 0.6), (cx, ups[0][1], zu - 0.6)], 0.8, col=tuple(c * 0.75 for c in plate), slot="m_plate_riveted", segs=12)
    g.lathe([(0.0, 4.0), (1.2, 4.0), (2.8, 6.5), (2.8, 15.0), (1.0, 17.5), (0.0, 17.5)], 22, "m_plate_riveted", jit(plate, rng, 0.05), center=(dx, dy, 0.0))
    for i in range(4):
        a = 2 * math.pi * (i + 0.5) / 4
        g.beam((dx + 2.4 * math.cos(a), dy + 2.4 * math.sin(a), -0.1), (dx + 2.4 * math.cos(a), dy + 2.4 * math.sin(a), 7.0), 0.45, 0.45, "m_iron", col, up=(1, 0, 0))
    for k in range(4):
        g.anchor(f"steam_bleeder_{'abcd'[k]}", (ups[k][0], ups[k][1], zu + 3.6))
    g.anchor("smoke_top", (cx, cy, BF_TOP + 6.5))
    for sx in (-1.5, 1.5):
        g.box((cx + sx - 0.5, cy - 5.6, 1.1), (cx + sx + 0.5, cy - 5.35, 1.7), "emit_hearth", (0.4, 0.3, 0.25))
    g.anchor("light_tap", (cx, cy - 6.0, 1.4))


def coil(g, rng, x, y, z, axis="y", r=0.95, r_in=0.3, w=1.3):
    """A coil of hot-rolled strip lying on its side: banded, its eye dark, the steel blue-black going rusty at the edges."""
    c = jit(srgb("#3E3C3C"), rng, 0.08)
    fr = vg.frame((x, y, z + r), (1, 0, 0), (0, 0, 1), (0, 1, 0)) if axis == "y" else vg.frame((x, y, z + r), (0, 1, 0), (0, 0, 1), (1, 0, 0))
    g.push(fr)
    g.lathe([(r_in, -w / 2), (r - 0.04, -w / 2), (r, -w / 2 + 0.04), (r, w / 2 - 0.04), (r - 0.04, w / 2), (r_in, w / 2)], 14, "m_iron", c, cap_ends=False)
    g.lathe([(r_in, w / 2), (r_in, -w / 2)], 10, "nosnow_interior", (0.03, 0.03, 0.03), cap_ends=False)
    for zz in (-0.3, 0.3):
        g.lathe([(r + 0.002, zz - 0.02), (r + 0.012, zz - 0.02), (r + 0.012, zz + 0.02), (r + 0.002, zz + 0.02)], 14, "m_iron", jit(ik.RUST, rng, 0.1), cap_ends=False)
    g.pop()


def gantry_crane(g, rng, x0, x1, y0, y1, h, col, xm=None):
    """A goliath crane over a stock yard, on rails along X at y0 and y1 (from x0 to x1), standing at xm: two box girders
    across the span with stiffener ribs, a walkway with its handrail along one, end ties; at each end an A-frame of two box
    legs on a sill beam with a two-wheeled bogie at each end on the rail; the trolley on the girders with its hoist house,
    the operator's cab under it, four falls of hoist rope and the hook block; a ladder up one leg. Faded yellow, dirty low."""
    xm = (x0 + x1) / 2 if xm is None else xm
    col = jit(PLANT_YELLOW, rng, 0.03)
    for y in (y0, y1):
        g.beam((x0, y, 0.12), (x1, y, 0.12), 0.1, 0.14, "m_iron", ik.SOOT, up=Z)
        g.beam((x0, y, 0.205), (x1, y, 0.205), 0.07, 0.03, "nosnow_steel_track", (0.85, 0.83, 0.8), up=Z)
    gx = (xm - 0.85, xm + 0.85)
    ga, gb = y0 - 0.2, y1 + 0.2
    for x in gx:
        g.box((x - 0.32, ga, h - 0.8), (x + 0.32, gb, h + 0.6), "m_paint", col)
        for yy in np.arange(ga + 0.6, gb - 0.3, 1.25):
            for sx in (-1, 1):
                g.box((x + sx * 0.32 - (0.035 if sx < 0 else 0.0), yy - 0.04, h - 0.8), (x + sx * 0.32 + (0.035 if sx > 0 else 0.0), yy + 0.04, h + 0.6), "m_paint",
                      dirty(col, 0.12))
        g.box((x - 0.06, ga, h + 0.6), (x + 0.06, gb, h + 0.72), "m_iron", ik.SOOT)
    for yy in (ga, gb):
        g.box((gx[0] - 0.32, yy - 0.15 if yy == ga else yy, h - 0.8), (gx[1] + 0.32, yy if yy == ga else yy + 0.15, h + 0.6), "m_paint", dirty(col, 0.1))
    wx = gx[1] + 0.32
    g.box((wx, ga, h - 0.86), (wx + 0.75, gb, h - 0.8), "m_iron", jit(srgb("#3A3632"), rng, 0.05))
    railing(g, [(wx + 0.75, ga), (wx + 0.75, gb)], h - 0.8, rng, jit(srgb("#3A3632"), rng, 0.05), h=1.0, post_every=1.4)
    chips(g, rng, (gx[0] - 0.325, ga + 0.4, h - 0.7), (0, gb - ga - 0.8, 0), (0, 0, 1.2), 10, col)
    # the legs: an A-frame at each rail, on a sill beam with bogies
    for y in (y0, y1):
        sgn = -1 if y == y0 else 1
        g.box((xm - 2.9, y - 0.35, 0.7), (xm + 2.9, y + 0.35, 1.25), "m_paint", dirty(col, 0.45))
        for bx in (xm - 2.4, xm + 2.4):
            g.box((bx - 0.75, y - 0.3, 0.25), (bx + 0.75, y + 0.3, 0.75), "m_paint", dirty(col, 0.6))
            for wxx in (bx - 0.45, bx + 0.45):
                g.push(vg.frame((wxx, y, 0.42), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
                g.lathe([(0.0, -0.12), (0.32, -0.12), (0.34, -0.06), (0.34, 0.12), (0.0, 0.12)], 12, "m_iron", ik.SOOT)
                g.pop()
        for sx in (-1, 1):
            g.beam((xm + sx * 2.3, y, 1.2), (gx[(sx + 1) // 2], y - sgn * 0.0, h - 0.8), 0.55, 0.6, "m_paint", col, up=(0, 1, 0), taper=0.75)
        g.beam((xm - 1.35, y, 4.5), (xm + 1.35, y, 4.5), 0.3, 0.34, "m_paint", col, up=Z)
    pt.ladder(g, (xm + 2.0, y1 + 0.45, 1.3), (gx[1] + 0.05, y1 + 0.45, h - 0.9), rng, w=0.42)
    # the trolley, its hoist house, the cab under it, the ropes and the hook
    yc = y0 + (y1 - y0) * 0.42
    g.box((xm - 1.25, yc - 1.3, h + 0.72), (xm + 1.25, yc + 1.3, h + 1.0), "m_paint", dirty(col, 0.15))
    for sx in (-0.85, 0.85):
        for sy in (-1.0, 1.0):
            g.push(vg.frame((xm + sx, yc + sy, h + 0.86), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
            g.lathe([(0.0, -0.08), (0.2, -0.08), (0.2, 0.08), (0.0, 0.08)], 10, "m_iron", ik.SOOT)
            g.pop()
    cbox(g, (xm - 1.1, yc - 1.1, h + 1.0), (xm + 0.9, yc + 1.1, h + 2.3), "m_paint", col, ch=0.2)
    g.box((xm - 1.15, yc - 1.15, h + 2.3), (xm + 0.95, yc + 1.15, h + 2.38), "m_paint", dirty(col, 0.2))
    for zz in np.arange(h + 1.3, h + 2.1, 0.14):
        g.beam((xm + 0.92, yc - 0.6, zz), (xm + 0.92, yc + 0.6, zz), 0.1, 0.02, "m_alu", tk.ALU_DARK, up=(0.7, 0, 0.7))
    cb = (xm + 1.0, yc - 0.7, h - 2.9)
    cbox(g, cb, (cb[0] + 1.5, cb[1] + 1.4, h - 1.0), "m_paint", col, ch=0.15)
    g.box((xm + 0.95, cb[1] - 0.05, h - 1.0), (cb[0] + 1.55, cb[1] + 1.45, h - 0.92), "m_paint", dirty(col, 0.2))
    g.add([(cb[0] + 1.502, cb[1] + 0.15, h - 2.6), (cb[0] + 1.502, cb[1] + 1.25, h - 2.6), (cb[0] + 1.502, cb[1] + 1.25, h - 1.3), (cb[0] + 1.502, cb[1] + 0.15, h - 1.3)],
          [(0, 1, 2, 3)], "glass_cab", (1, 1, 1))
    g.add([(cb[0] + 0.2, cb[1] - 0.002, h - 2.6), (cb[0] + 1.3, cb[1] - 0.002, h - 2.6), (cb[0] + 1.3, cb[1] - 0.002, h - 1.3), (cb[0] + 0.2, cb[1] - 0.002, h - 1.3)][::-1],
          [(0, 1, 2, 3)], "glass_cab", (1, 1, 1))
    g.beam((cb[0] + 0.3, yc, h - 0.95), (cb[0] + 0.3, yc, h + 0.72), 0.12, 0.12, "m_iron", ik.SOOT, up=(1, 0, 0))
    zh = h - 4.2
    for sx in (-0.22, 0.22):
        for sy in (-0.22, 0.22):
            ik.rope(g, [(xm + sx, yc + sy, h + 0.72), (xm + sx * 0.8, yc + sy * 0.8, zh + 0.6)], r=0.022)
    g.box((xm - 0.4, yc - 0.3, zh), (xm + 0.4, yc + 0.3, zh + 0.65), "m_paint", jit(srgb("#B8902C"), rng, 0.05))
    g.lathe([(0.0, 0.0), (0.05, 0.0), (0.16, -0.18), (0.12, -0.42), (0.02, -0.5), (0.0, -0.5)], 8, "m_iron", ik.SOOT, center=(xm, yc, zh))


def gas_holder(g, rng, x, y, r, h):
    """A waterless gas holder: a polygon of steel panels between vertical stanchions, a domed roof, a stair winding up."""
    n = 16
    col = jit((0.76, 0.84, 0.78), rng, 0.04)
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        c = jit(col, rng, 0.04)
        p0 = (x + r * math.cos(a0), y + r * math.sin(a0))
        p1 = (x + r * math.cos(a1), y + r * math.sin(a1))
        g.add([(p0[0], p0[1], 0.2), (p1[0], p1[1], 0.2), (p1[0], p1[1], h), (p0[0], p0[1], h)], [(0, 1, 2, 3)], "m_clad_profiled", c,
              uv=[(0, 0), (2 * r * math.sin(math.pi / n), 0), (2 * r * math.sin(math.pi / n), h), (0, h)])
        g.beam((p0[0], p0[1], 0.0), (p0[0], p0[1], h + 0.3), 0.3, 0.3, "m_iron", tuple(cc * 0.7 for cc in col), up=(math.cos(a0), math.sin(a0), 0))
    for z in np.linspace(h * 0.25, h, 4):
        g.lathe([(r + 0.0, z - 0.1), (r + 0.25, z - 0.1), (r + 0.25, z + 0.05), (r, z + 0.05)], n, "m_iron", tuple(cc * 0.7 for cc in col), center=(x, y, 0.0), cap_ends=False,
                )
    g.lathe([(r, h), (r * 0.7, h + 1.6), (r * 0.3, h + 2.3), (0.0, h + 2.4)], n, "m_iron", tuple(cc * 0.85 for cc in col), center=(x, y, 0.0), cap_ends=False)
    g.lathe([(0.0, -0.1), (r + 0.4, -0.1), (r + 0.4, 0.2), (0.0, 0.2)], n, "m_stone_concrete", (0.72, 0.7, 0.68), center=(x, y, 0.0))
    pts = [(x + (r + 0.9) * math.cos(a), y + (r + 0.9) * math.sin(a), 0.2 + h * (a - math.pi) / (2 * math.pi)) for a in np.linspace(math.pi, 3 * math.pi, 26)]
    for p0, p1 in zip(pts[:-1], pts[1:]):
        g.beam(p0, p1, 0.9, 0.06, "m_iron", ik.SOOT, up=Z)
        g.beam(np.array(p0) + (0, 0, 1.0), np.array(p1) + (0, 0, 1.0), 0.04, 0.04, "m_iron", ik.SOOT, up=Z)


def build_steelworks_modern(seed=1970):
    """industry_steelworks_1970_a: an integrated steelworks of about 1970 on 5 x 5 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = ik.Pad(-19.45, 19.45, -19.45, 19.45, z=0.12, step=0.95, seed=58, relief=0.03, water=(0.3, 0.27, 0.26))
    pad.hole(-17.6, -9.4, 0.4, -1.6)               # the cast house
    pad.hole(3.5, -5.3, 18.8, 14.3)                # the steel plant
    pad.hole(-18.8, -18.8, -12.5, -12.5)           # the stock house
    for (cx, cy, rx, ry, d) in ((-6.0, -11.5, 1.2, 0.6, 0.08), (8.0, -8.0, 0.8, 1.0, 0.08), (-17.5, 8.0, 0.9, 0.6, 0.08)):
        pad.dip(cx, cy, rx, ry, d)
    pad.tints.append(red_dust(-16.0, -16.0, 7.0, 0.7))
    pad.build(g, "m_paving_steelyard", (0.96, 0.95, 0.94), var=0.22, wet=0.5)
    modern_furnace(g, rng, *BF)
    for (sx, sy) in STOVES70:
        cowper(g, rng, sx, sy, h=32.0, r=2.9, plate=(0.92, 0.9, 0.88))
    yb = STOVES70[0][1] - 2.9 - 1.1
    ik.pipe(g, [(STOVES70[0][0] - 1.0, yb, 14.5), (STOVES70[-1][0] + 1.0, yb, 14.5)], 0.75, col=jit((0.9, 0.88, 0.85), rng, 0.05), slot="m_plate_riveted", segs=12)
    for (sx, sy) in STOVES70:
        ik.pipe(g, [(sx, sy - 2.85, 14.5), (sx, yb, 14.5)], 0.55, col=jit((0.9, 0.88, 0.85), rng, 0.05), slot="m_plate_riveted", segs=10)
    ik.pipe(g, [(BF[0], yb, 14.5), (BF[0], BF[1] + 7.4, 14.5)], 0.75, col=jit((0.9, 0.88, 0.85), rng, 0.05), slot="m_plate_riveted", segs=12)
    concrete_stack(g, rng, 0.9, 14.6, 62.0, 2.0, 1.45, name="chimney_a")
    # the waste-gas flue: a short stub from each stove into one main behind them, to the stack
    fy = 18.85
    for (sx, sy) in STOVES70:
        ik.pipe(g, [(sx + 1.2, sy + 1.9, 1.4), (sx + 1.2, fy - 0.45, 1.4)], 0.42, col=jit(srgb("#4A4540"), rng, 0.05), slot="m_iron", segs=8)
    ik.pipe(g, [(STOVES70[0][0] + 0.5, fy, 1.4), (0.9, fy, 1.4), (0.9, 16.4, 1.4)], 0.5, col=jit(srgb("#4A4540"), rng, 0.05), slot="m_iron", segs=8)
    # the cast house: a clad shed in front of the furnace, its roof monitor, the glow in its open end
    clad_shed(g, rng, -17.4, -9.2, 0.2, -1.8, 9.0, 8.0, (0.95, 0.8, 0.68), ops=[(3, 3.7, 5.0, 6.0, "shutter_up"), (0, 4.0, 4.0, 5.0, "shutter_up"),
                                                                          (0, 12.0, 3.0, 2.0, "louvre")], dado=1.5, dado_slot="m_stone_concrete", rooflights=0,
              seed=seed + 1, monitor=True)
    g.box((-15.6, -8.6, 0.25), (-12.0, -7.2, 0.35), "emit_hearth", (0.1, 0.062, 0.05))
    g.box((-15.4, -8.4, 0.35), (-14.6, -2.4, 0.42), "emit_hearth", (0.24, 0.15, 0.12))
    g.anchor("light_cast", (-14.0, -6.0, 1.0))
    g.anchor("smoke_cast", (-8.6, -5.5, 13.0))
    # the stock house and the skip incline rising to the furnace top over the cast house
    clad_shed(g, rng, -18.9, -18.9, -12.4, -12.4, 7.5, 6.0, (0.86, 0.84, 0.78), ops=[(1, 3.4, 3.6, 4.4, "shutter_up")], rooflights=1, seed=seed + 2)
    a = np.array([-15.0, -13.0, 6.0])
    b = np.array([BF[0] - 1.0, BF[1] - 3.2, BF_TOP + 2.5])
    conveyor(g, rng, a, b, jit(srgb("#5A5650"), rng, 0.04), w=2.2, h=1.8, clad=False, ground=pad.height)
    sk = a + (b - a) * 0.58
    t = (b - a) / np.linalg.norm(b - a)
    g.push(vg.frame(sk, t, np.cross(Z, t) / np.linalg.norm(np.cross(Z, t))))
    g.box((-1.2, -0.7, 0.95), (1.2, 0.7, 2.3), "m_plate_riveted", jit((0.8, 0.78, 0.76), rng, 0.05))
    g.pop()
    # the BOS steel plant: a tall converter aisle and a lower charging aisle in blue-grey cladding, fume stacks behind
    clad_shed(g, rng, 3.4, -5.4, 11.2, 14.4, 28.0, 6.0, CLAD_BLUE, ops=[(0, 3.9, 5.6, 9.0, "shutter_up"), (3, 4.0, 4.0, 3.0, "louvre"), (3, 14.0, 4.0, 3.0, "louvre")],
              dado=2.4, dado_slot="m_stone_concrete", rooflights=0, seed=seed + 3, monitor=True)
    clad_shed(g, rng, 11.2, -5.4, 18.9, 14.4, 19.0, 6.0, (0.82, 0.88, 0.94), ops=[(0, 4.0, 5.0, 7.0, "shutter"), (1, 6.0, 5.0, 7.0, "shutter_up")], dado=2.4,
              dado_slot="m_stone_concrete", rooflights=3, seed=seed + 4, walls=(0, 1, 2))
    g.box((5.6, -5.75, 0.3), (9.0, -4.9, 2.6), "emit_hearth", (0.35, 0.22, 0.16))
    g.anchor("light_bos", (7.3, -6.0, 2.0))
    for (x, y) in ((6.2, 17.2), (10.4, 17.2)):
        g.lathe([(1.25, 0.0), (1.25, 48.0), (1.1, 48.4)], 18, "m_plate_riveted", jit((0.9, 0.88, 0.86), rng, 0.04), center=(x, y, 0.0), cap_ends=False)
        g.lathe([(1.26, 44.0), (1.32, 44.0), (1.32, 48.0), (1.26, 48.0)], 18, "m_iron", ik.SOOT, center=(x, y, 0.0), cap_ends=False)
        g.add([(x + 1.05 * math.cos(a), y + 1.05 * math.sin(a), 47.5) for a in np.linspace(0, 2 * math.pi, 12, endpoint=False)], [tuple(range(12))], "nosnow_interior",
              (0.01, 0.01, 0.01))
        ik.pipe(g, [(x, y - 1.2, 22.0), (x, 14.4 + 0.3, 22.0)], 0.9, col=jit((0.9, 0.88, 0.86), rng, 0.04), slot="m_plate_riveted", segs=10)
        for sx in (-1, 1):
            g.beam((x + sx * 1.8, y + 1.8, -0.1), (x + sx * 0.9, y + 0.9, 30.0), 0.3, 0.3, "m_iron", ik.SOOT, up=(1, 0, 0))
    g.anchor("chimney_b", (6.2, 17.2, 48.5))
    g.anchor("chimney_c", (10.4, 17.2, 48.5))
    # the hot-metal line: a track from the cast house's open end to the steel plant's door, a torpedo ladle car on it
    TY = -10.2
    rt = ik.siding(g, -16.6, 7.0, TY, pad.height(-4.0, TY) - 0.04, rng, gap=0.8)
    tx = 5.2
    for bxx in (tx - 3.4, tx + 3.4):
        for sx in (-0.7, 0.7):
            for sy in (-1, 1):
                ik.wheel(g, (bxx + sx, TY + sy * 0.7175, rt + 0.45), 0.45, rng, axis="y")
        g.box((bxx - 1.2, TY - 1.0, rt + 0.8), (bxx + 1.2, TY + 1.0, rt + 1.3), "m_iron", ik.SOOT)
    g.push(vg.frame((tx, TY, rt + 2.5), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, -5.6), (0.9, -5.4), (1.6, -3.6), (1.75, -1.0), (1.75, 1.0), (1.6, 3.6), (0.9, 5.4), (0.0, 5.6)], 16, "m_plate_riveted",
            jit((0.62, 0.6, 0.58), rng, 0.05))
    g.pop()
    g.lathe([(0.0, 0.0), (0.55, 0.0), (0.55, 0.5), (0.0, 0.5)], 12, "m_iron", ik.SOOT, center=(tx, TY, rt + 4.15))
    g.lathe([(0.0, 0.5), (0.4, 0.5)], 12, "emit_hearth", (0.45, 0.26, 0.16), center=(tx, TY, rt + 4.16), cap_ends=False)
    g.anchor("light_torpedo", (tx, TY, rt + 4.8))
    # a pipe rack along the plant's west side: gas, water, oxygen
    for y in np.arange(-1.0, 14.0, 3.0):
        g.beam((2.0, y, -0.1), (2.0, y, 7.0), 0.3, 0.3, "m_iron", ik.SOOT, up=(1, 0, 0))
        g.beam((1.2, y, 7.0), (2.8, y, 7.0), 0.25, 0.3, "m_iron", ik.SOOT, up=Z)
    for k, (dxp, r_, c_) in enumerate(((-0.45, 0.35, srgb("#817B76")), (0.0, 0.22, srgb("#3E5A7A")), (0.4, 0.18, srgb("#7A3A30")))):
        ik.pipe(g, [(2.0 + dxp, -1.5, 7.15 + r_), (2.0 + dxp, 13.5, 7.15 + r_)], r_, col=jit(c_, rng, 0.05), slot="m_iron", segs=8)
    # the gas holder, the gas main to it from the dust catcher on trestles
    gas_holder(g, rng, 12.6, -12.4, 5.2, 26.0)
    # (high, east of the cast house, over the pipe rack and the hot-metal line, down into the holder's inlet)
    # (high between the cast house and the steel plant, along in front of the plant, down into the holder's base)
    ik.pipe(g, [(DUSTC[0] + 1.6, DUSTC[1] - 1.8, 9.0), (2.4, -1.0, 12.0), (2.4, -6.8, 12.0), (7.8, -6.8, 12.0), (7.8, -6.8, 1.0), (9.2, -8.6, 1.0)], 0.6,
            col=jit((0.9, 0.88, 0.86), rng, 0.04), slot="m_plate_riveted", segs=10)
    for xx in (1.8, 3.0):
        g.beam((xx, -4.6, -0.1), (xx, -4.6, 11.3), 0.25, 0.25, "m_iron", ik.SOOT, up=(1, 0, 0))
    g.beam((1.6, -4.6, 11.3), (3.2, -4.6, 11.3), 0.3, 0.3, "m_iron", ik.SOOT, up=Z)
    for yy in (-6.2, -7.4):
        g.beam((5.2, yy, -0.1), (5.2, yy, 11.3), 0.25, 0.25, "m_iron", ik.SOOT, up=(1, 0, 0))
    g.beam((5.2, -6.0, 11.3), (5.2, -7.6, 11.3), 0.3, 0.3, "m_iron", ik.SOOT, up=Z)
    # the coil yard in front: coils in rows on the ground, a plate stack, the goliath crane over them
    # the coil yard under the goliath crane: the engine lays out the coils it holds here (pile_steel_0..7); a stack of plate
    piles(g, "steel", (-8.6, -6.2, -3.8, -1.4), (-16.9, -13.5), pad.height)
    for k in range(4):
        z0 = pad.height(5.6, -15.6) + k * 0.32
        g.box((4.0 + rng.uniform(-0.05, 0.05), -17.4, z0), (7.6 + rng.uniform(-0.05, 0.05), -14.8, z0 + 0.3), "m_plate_stack", jit((0.92, 0.9, 0.9), rng, 0.05),
              uvrot=True)
    gantry_crane(g, rng, -11.6, 4.4, -19.0, -11.75, 12.0, jit(srgb("#8C7840"), rng, 0.05), xm=2.8)
    # a rail siding along the front edge for the coils going out, a flat wagon
    g.anchor("loading_a", (-3.0, -15.0, 1.0))
    g.anchor("door", (6.0, -19.8, 0.0))
    P = []
    pr = random.Random(seed + 9)
    ik.weeds_along(P, (-19.0, 19.0), (-19.0, 0.0), pr, pad.height, every=1.6, side=-1, big=0.1, skip=0.5)
    ik.weeds_along(P, (19.0, -6.0), (19.0, -19.0), pr, pad.height, every=1.6, side=1, big=0.1, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.65}


ASSETS["industry_steelworks_1970_a"] = dict(
    build=build_steelworks_modern, category="building", footprint=[5, 5], footprint_m=[40.0, 40.0], age=0.65, bevel=0.008, strict=True,
    extra=dict(industry="steel_mill", era="concrete_and_sodium", years=[1955, 2100], cargo={"accepts": ["iron_ore", "coal"], "produces": ["steel"]}),
    cam={"far": dict(shot=(260.0, 135.0, 1.4, 40.0), target=(0, 0, 12.0)), "near": dict(shot=(80.0, 85.0, 2.0, 24.0), target=(-4.0, -10.0, 8.0))},
    notes="Integrated steelworks of about 1970 on 5 x 5 tiles: one big blast furnace in its four-column steel tower (36 m to the top floor, "
          "four uptakes and bleeders to 48 m: steam_bleeder_a..d, smoke_top; the downcomer to a dust catcher), three hot-blast stoves 32 m "
          "high with their main, a 62 m concrete stack banded red and white (chimney_a), the cast house in rust-brown cladding with a roof "
          "monitor (its open end glows: light_cast, smoke_cast), a stock house and the skip incline climbing over the cast house to the "
          "furnace top, the BOS steel plant in blue-grey cladding (a tall converter aisle and a charging aisle, the converter's glow at its "
          "open door: light_bos) with two 48 m fume stacks behind (chimney_b, chimney_c), a waterless gas holder 26 m high with the gas main "
          "to it on trestles, the hot-metal line from the cast house to the steel plant with a torpedo ladle car (its mouth glows: "
          "light_torpedo), a pipe rack, the coil yard in front, where the engine lays out the coils (pile_steel_0..7), with a goliath crane parked at the east "
          "end of its rails, a stack of plate: loading_a. Gate at the "
          "front (door)." + _N)



# ================================================================ the factory of 1990

def trailer(g, rng, x, y, rz, L=12.0, col=None):
    """A box semi-trailer parked on its landing legs: a white body gone grey at the bottom, a rear frame and doors, a
    tandem axle, the landing legs at the front."""
    col = col or jit(srgb("#D8D6D0"), rng, 0.03)
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rz))
    g.box((-1.27, -L / 2, 1.25), (1.27, L / 2, 4.0), "m_clad_profiled", col, uvrot=True)
    g.box((-1.29, L / 2 - 0.05, 1.22), (1.29, L / 2 + 0.03, 4.02), "m_alu", tk.ALU)
    g.box((-1.29, -L / 2 - 0.03, 1.22), (1.29, -L / 2 + 0.05, 4.02), "m_alu", tk.ALU)
    g.box((-0.9, -L / 2, 1.0), (0.9, L / 2, 1.25), "m_iron", ik.SOOT)
    for yy in (L / 2 - 2.6, L / 2 - 1.3):
        for sx in (-1.05, 1.05):
            g.push(vg.frame((sx, yy, 0.52), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
            g.lathe([(0.0, -0.25), (0.52, -0.25), (0.52, 0.25), (0.0, 0.25)], 12, "m_matte", (0.05, 0.05, 0.05))
            g.pop()
    for sx in (-0.8, 0.8):
        g.box((sx - 0.07, -L / 2 + 2.2, 0.0), (sx + 0.07, -L / 2 + 2.4, 1.0), "m_iron", ik.SOOT)
    g.pop()


def stillage(g, rng, x, y, z, rz=0.0, col=None, load=True):
    """A steel mesh stillage (1.2 x 1.0 x 0.9 m): corner posts with feet, top and bottom frames, a few bars a side, parts
    in it under a grey shadow."""
    col = col or jit(srgb("#5A6268"), rng, 0.08)
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    w, d, h = 1.2, 1.0, 0.9
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.box((sx * w / 2 - 0.04, sy * d / 2 - 0.04, 0.0), (sx * w / 2 + 0.04, sy * d / 2 + 0.04, h + 0.06), "m_iron", col)
    for zz in (0.12, h):
        for (a_, b_) in (((-w / 2, -d / 2), (w / 2, -d / 2)), ((w / 2, -d / 2), (w / 2, d / 2)), ((w / 2, d / 2), (-w / 2, d / 2)), ((-w / 2, d / 2), (-w / 2, -d / 2))):
            g.beam((a_[0], a_[1], zz), (b_[0], b_[1], zz), 0.03, 0.04, "m_iron", col, up=Z)
    for k in range(1, 5):
        xx = -w / 2 + w * k / 5
        for sy in (-1, 1):
            g.beam((xx, sy * d / 2, 0.12), (xx, sy * d / 2, h), 0.012, 0.012, "m_iron", col, up=(0, 1, 0))
    for k in range(1, 4):
        yy = -d / 2 + d * k / 4
        for sx in (-1, 1):
            g.beam((sx * w / 2, yy, 0.12), (sx * w / 2, yy, h), 0.012, 0.012, "m_iron", col, up=(1, 0, 0))
    g.box((-w / 2 + 0.03, -d / 2 + 0.03, 0.12), (w / 2 - 0.03, d / 2 - 0.03, 0.15), "m_iron", tuple(c * 0.8 for c in col))
    if load:
        for k in range(rng.randint(3, 7)):
            px, py = rng.uniform(-0.4, 0.4), rng.uniform(-0.3, 0.3)
            g.box((px - 0.15, py - 0.1, 0.15 + k * 0.08), (px + 0.15, py + 0.1, 0.22 + k * 0.08), "m_iron", jit(srgb("#7A7E80"), rng, 0.1))
    g.pop()


def skip_bin(g, rng, x, y, z, rz=0.0, col=None, fill="rubbish"):
    """A builder's skip: a tapered steel bin with lifting lugs and side ribs, half full."""
    col = col or jit(srgb("#3E6A4A"), rng, 0.06)
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    L0, L1, W0, W1, H = 2.6, 3.6, 1.6, 1.8, 1.2
    g.hexa([(-L0 / 2, -W0 / 2, 0.05), (L0 / 2, -W0 / 2, 0.05), (L0 / 2, W0 / 2, 0.05), (-L0 / 2, W0 / 2, 0.05),
            (-L1 / 2, -W1 / 2, H), (L1 / 2, -W1 / 2, H), (L1 / 2, W1 / 2, H), (-L1 / 2, W1 / 2, H)], "m_paint", col, skip=("z1",))
    g.box((-L0 / 2 + 0.05, -W0 / 2 + 0.05, 0.08), (L0 / 2 - 0.05, W0 / 2 - 0.05, 0.1), "m_paint", tuple(c * 0.6 for c in col))
    for sy in (-1, 1):
        for xr in (-0.9, 0.0, 0.9):
            yy = sy * (W0 / 2 + (W1 - W0) / 2 * 0.5) + sy * 0.03
            g.box((xr - 0.05, yy - 0.03, 0.15), (xr + 0.05, yy + 0.03, H - 0.05), "m_paint", tuple(c * 0.85 for c in col))
        g.box((-1.25, sy * (W1 / 2 + 0.02) - 0.05, H - 0.4), (-1.05, sy * (W1 / 2 + 0.02) + 0.05, H - 0.2), "m_iron", ik.SOOT)
        g.box((1.05, sy * (W1 / 2 + 0.02) - 0.05, H - 0.4), (1.25, sy * (W1 / 2 + 0.02) + 0.05, H - 0.2), "m_iron", ik.SOOT)
    for k in range(9):
        px, py = rng.uniform(-1.2, 1.2), rng.uniform(-0.6, 0.6)
        sz = rng.uniform(0.15, 0.35)
        c = jit(rng.choice([srgb("#8A7A62"), srgb("#5A5E62"), srgb("#B0A894"), srgb("#3A3A3A")]), rng, 0.1)
        g.box((px - sz, py - sz * 0.7, 0.3 + rng.uniform(0, 0.4)), (px + sz, py + sz * 0.7, 0.3 + rng.uniform(0.45, 0.8)), "m_matte", c)
    g.pop()


def bike_stand(g, rng, x, y, z, rz=0.0):
    """A Sheffield stand: one bent steel tube, an inverted U."""
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    pts = [(-0.35, 0.0, -0.05), (-0.35, 0.0, 0.62)] + \
          [(-0.35 + 0.35 * (1 - math.cos(a)), 0.0, 0.62 + 0.18 * math.sin(a)) for a in np.linspace(0.3, math.pi - 0.3, 6)] + [(0.35, 0.0, 0.62), (0.35, 0.0, -0.05)]
    g.tube(pts, 0.025, "m_alu", jit(tk.ALU, rng, 0.05), segs=6)
    g.pop()


def tyre_marks(g, rng, pts, z_fn, w=0.28, col=(0.2, 0.2, 0.2), dz=0.008):
    """Rubber marks of lorries' tyres along a polyline on the yard: a pair of thin dark strips, a hair proud."""
    P = np.asarray(pts, float)
    for off in (-0.95, 0.95):
        for a_, b_ in zip(P[:-1], P[1:]):
            t = (b_ - a_) / np.linalg.norm(b_ - a_)
            n = np.array([-t[1], t[0]])
            p0, p1 = a_ + n * (off - w / 2), b_ + n * (off - w / 2)
            p2, p3 = b_ + n * (off + w / 2), a_ + n * (off + w / 2)
            c = jit(col, rng, 0.15)
            n_ = max(1, int(np.linalg.norm(b_ - a_) / 0.8))
            for i in range(n_):
                f0, f1 = i / n_, (i + 1) / n_
                q = [p0 + (p1 - p0) * f0, p0 + (p1 - p0) * f1, p3 + (p2 - p3) * f1, p3 + (p2 - p3) * f0]
                g.add([(v[0], v[1], z_fn(*v) + dz) for v in q], [(0, 1, 2, 3)], "m_matte", c)


def forklift(g, rng, x, y, z, rz=0.0):
    """A counterbalance forklift: body and counterweight, the seat under an overhead guard, the mast with its forks
    lowered, small solid tyres; works orange gone dull."""
    col = jit(srgb("#B8703A"), rng, 0.05)
    g.push(vg.translate(x, y, z) @ vg.rot_z(rz))
    for (wx, r) in ((0.55, 0.32), (-0.75, 0.28)):
        for sy in (-0.5, 0.5):
            g.push(vg.frame((wx, sy, r), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
            g.lathe([(0.0, -0.12), (r * 0.55, -0.12), (r, -0.1), (r, 0.1), (r * 0.55, 0.12), (0.0, 0.12)], 12, "m_matte", (0.05, 0.05, 0.05))
            g.pop()
    cbox(g, (-1.1, -0.55, 0.25), (0.75, 0.55, 0.95), "m_paint", col, ch=0.12)
    cbox(g, (-1.25, -0.55, 0.25), (-0.7, 0.55, 1.15), "m_paint", dirty(col, 0.3), ch=0.2)
    g.box((-0.6, -0.25, 0.95), (-0.15, 0.25, 1.3), "m_matte", (0.08, 0.08, 0.08))
    for sx in (0.6, -0.85):
        for sy in (-0.5, 0.5):
            g.beam((sx, sy, 0.95), (sx * 0.9, sy, 2.1), 0.05, 0.05, "m_paint", (0.12, 0.12, 0.12), up=(1, 0, 0))
    g.box((-0.9, -0.55, 2.1), (0.65, 0.55, 2.16), "m_paint", (0.12, 0.12, 0.12))
    for sy in (-0.35, 0.35):
        g.box((0.85, sy - 0.05, 0.1), (0.95, sy + 0.05, 2.3), "m_iron", ik.SOOT)
        g.box((0.95, sy - 0.06, 0.08), (2.0, sy + 0.06, 0.13), "m_iron", ik.SOOT)
        g.box((0.95, sy - 0.06, 0.08), (1.0, sy + 0.06, 0.9), "m_iron", ik.SOOT)
    g.box((0.85, -0.42, 2.25), (0.95, 0.42, 2.32), "m_iron", ik.SOOT)
    g.pop()


def build_factory_modern(seed=1990):
    """industry_factory_1990_a: a works on an industrial estate of about 1990, 4 x 4 tiles."""
    rng = random.Random(seed)
    g = vg.Geo(seed)
    pad = ik.Pad(-15.45, 15.45, -15.45, 15.45, z=0.1, step=0.8, seed=91, relief=0.02, water=(0.42, 0.42, 0.44))
    pad.hole(-15.0, -3.0, 15.0, 15.0)
    pad.hole(-15.0, -9.0, -6.0, -3.0)
    for (cx, cy, rx, ry, d) in ((5.0, -6.0, 1.0, 0.6, 0.06), (13.5, -14.0, 0.9, 0.4, 0.06), (1.6, -13.8, 0.7, 0.4, 0.05)):
        pad.dip(cx, cy, rx, ry, d)

    def oil(X, Y):
        k = np.ones_like(X)
        for (cx, cy) in ((-0.8, -6.0), (3.8, -6.0)):
            k = k * (1.0 - 0.28 * ik.smooth(1.0 - np.hypot((X - cx) / 1.6, (Y - cy) / 3.0)))
        return np.stack([k, k, k * 0.98], 1)
    pad.tints.append(oil)
    pad.build(g, "m_stone_concrete", (0.86, 0.86, 0.84), var=0.15, wet=0.4)
    zf_ = pad.height
    # the main shed and the annex: grey profiled cladding with a faded blue band under the eaves, blockwork dado, docks
    clad_shed(g, rng, -15.0, -3.0, 8.0, 15.0, 8.0, 6.0, (0.9, 0.92, 0.94), ops=[(0, 14.2, 3.0, 3.6, "dock"), (0, 18.8, 3.0, 3.6, "dock_up"), (0, 11.3, 1.0, 2.2, "door"),
                                                                            (3, 9.0, 3.0, 1.2, "louvre"), (2, 6.0, 4.0, 4.6, "shutter")],
              dado=2.2, dado_slot="m_stone_precast", rooflights=5, seed=seed + 1, band=(6.2, 8.0, (0.58, 0.74, 0.92)))
    clad_shed(g, rng, 8.0, 3.0, 15.0, 15.0, 6.2, 6.0, (0.78, 0.86, 0.78), ops=[(0, 3.5, 4.0, 4.4, "shutter_up"), (1, 6.0, 3.0, 1.0, "louvre")],
              dado=2.2, dado_slot="m_stone_precast", rooflights=2, seed=seed + 2, walls=(0, 1, 2), band=(5.0, 6.2, (0.58, 0.74, 0.92)))
    g.box((-0.35, -3.6, -0.1), (8.0, -3.0, 1.2), "m_stone_concrete", (0.74, 0.74, 0.72))
    for x0_ in (-0.33, 7.58):
        g.box((x0_, -3.625, 0.0), (x0_ + 0.4, -3.6, 1.18), "m_paint", jit(srgb("#C8A23A"), rng, 0.05), skip=("y1",))
    # roof extract fans and a plant platform on the main shed
    for (fx, fy) in ((-10.0, 3.2), (-4.0, 3.2), (2.0, 3.2), (-7.0, 10.6)):
        zr = 8.0 + (6.0 - abs(fy - 6.0)) * math.tan(math.radians(6.0))
        g.lathe([(0.0, zr - 0.1), (0.55, zr - 0.1), (0.55, zr + 0.5), (0.65, zr + 0.6), (0.65, zr + 0.75), (0.0, zr + 0.85)], 12, "m_alu", jit(tk.ALU, rng, 0.04),
                center=(fx, fy, 0.0))
    g.anchor("loading_a", (-0.8, -9.5, 0.0))
    g.anchor("loading_b", (3.8, -9.5, 0.0))
    # dock bay markings, the wheel guides at each dock, the lorries' tyre marks swinging in from the gate
    for xm in (-3.1, 1.5, 6.1):
        c_ = jit(srgb("#C8A23A"), rng, 0.06)
        ys_ = np.linspace(-14.6, -3.7, 12)
        for ya_, yb_ in zip(ys_[:-1], ys_[1:]):
            g.add([(xm - 0.06, ya_, zf_(xm, ya_) + 0.016), (xm + 0.06, ya_, zf_(xm, ya_) + 0.016), (xm + 0.06, yb_, zf_(xm, yb_) + 0.016),
                   (xm - 0.06, yb_, zf_(xm, yb_) + 0.016)], [(0, 1, 2, 3)], "m_paint", c_)
    for xm in (-0.8, 3.8):
        for sx in (-1.45, 1.45):
            ik.pipe(g, [(xm + sx, -7.4, 0.15), (xm + sx, -7.4, 0.55), (xm + sx, -3.9, 0.55), (xm + sx, -3.9, 0.15)], 0.06, col=jit(srgb("#C8A23A"), rng, 0.05),
                    slot="m_paint", segs=6)
    tyre_marks(g, rng, [(1.6, -15.2), (1.8, -12.6), (2.9, -10.2), (3.8, -7.0), (3.8, -4.4)], zf_)
    tyre_marks(g, rng, [(1.0, -15.2), (0.6, -12.6), (-0.4, -10.0), (-0.8, -7.0)], zf_, dz=0.012)
    # the office: brick, two storeys of ribbon windows, a glazed entrance bay on its front with a canopy on slim columns
    ox0, ox1, oy0, oy1, oz = -15.0, -6.0, -9.0, -3.0, 6.8
    osh = pt.Shell(ox0, oy0, ox1, oy1, -0.15, oz)
    rib = [(w_, h_, osh.opening(k, s_, w_, z0, h_, reveal=0.15)) for (k, s_, w_, z0, h_) in ((0, 2.9, 4.6, 0.9, 1.6), (0, 2.9, 4.6, 4.1, 1.5), (3, 3.0, 4.4, 0.9, 1.6),
                                                                                         (3, 3.0, 4.4, 4.1, 1.5), (1, 3.4, 3.2, 4.1, 1.5))]
    osh.build(g, lambda k, s_, z: ("m_brick_red", (0.92, 0.78, 0.7)) if z < oz - 0.6 else ("m_plaster_white", (0.92, 0.92, 0.9)), zsplit=[3.4, oz - 0.6],
              uvoff=(rng.uniform(0, 2), 0), shade=lambda v: 0.86 + 0.14 * min(max(v[2] / 2.0, 0), 1), cell=2.0, bevel=False, walls=(0, 1, 3))
    pt.band(g, osh, 3.4, 0.24, 0.05, "m_stone_precast", (0.86, 0.85, 0.82), walls=(0, 1, 3), bevel=False)
    for (w_, h_, f) in rib:
        g.push(f)
        tk.ribbon(g, w_, h_, rng, bay=1.15, frame=tk.ALU_DARK, glass="glass_office", depth=3.0, sill=False, blinds=0.4, open_some=0.0)
        g.box((-w_ / 2 - 0.05, -0.1, -0.06), (w_ / 2 + 0.05, 0.02, 0.012), "m_alu", tk.ALU_DARK)
        g.pop()
    tk.flat_roof(g, ox0, oy0, ox1, oy1, oz, rng, parapet=0.5, wall=0.2, parapet_slot="m_plaster_white", parapet_col=(0.9, 0.9, 0.88), coping="m_alu",
                 coping_col=tk.ALU_DARK, surface="m_paving_gravel", col=(0.5, 0.5, 0.49), puddles=1, seed=seed + 3, edges=(0, 1, 3))
    g.box((-12.6, -6.8, oz), (-10.4, -5.0, oz + 1.2), "m_alu", jit(tk.ALU, rng, 0.04))
    ex0, ex1, ey0 = -9.6, -6.08, -10.3
    esh = pt.Shell(ex0, ey0, ex1, oy0 + 0.25, -0.15, oz + 0.7)
    ent = esh.opening(0, (ex1 - ex0) / 2, ex1 - ex0 - 0.6, 0.0, oz + 0.2, reveal=0.12)
    esh.build(g, ("m_brick_red", (0.86, 0.72, 0.64)), walls=(0, 1, 3), cell=2.0, bevel=False, uvoff=(rng.uniform(0, 2), 0))
    g.push(ent)
    tk.curtain(g, ex1 - ex0 - 0.6, oz + 0.2, rng, bay=1.0, floor=3.4, spandrel=0.35, mull=tk.ALU_DARK, glass="glass_office", depth=1.0, blinds=0.0)
    g.pop()
    g.box((ex0 - 0.1, ey0 - 0.1, oz + 0.7), (ex1 + 0.1, oy0 + 0.25, oz + 0.85), "m_alu", tk.ALU_DARK)
    g.box((ex0 - 0.6, ey0 - 1.5, 3.05), (ex1 + 0.5, ey0, 3.3), "m_alu", tk.ALU_DARK)
    g.box((ex0 - 0.55, ey0 - 1.45, 3.04), (ex1 + 0.45, ey0 - 0.05, 3.05), "nosnow_under", (0.6, 0.6, 0.6))
    for x_ in (ex0 - 0.3, ex1 + 0.2):
        g.beam((x_, ey0 - 1.3, -0.05), (x_, ey0 - 1.3, 3.05), 0.12, 0.12, "m_alu", tk.ALU_DARK, up=(1, 0, 0))
    for k in range(3):
        g.box((ex0 + 0.4 + k * 1.2, ey0 - 0.9, 3.02), (ex0 + 0.9 + k * 1.2, ey0 - 0.7, 3.035), "emit_window", (0.9, 0.95, 1.0))
    g.anchor("door", ((ex0 + ex1) / 2, ey0 - 0.6, 0.0))
    # the forecourt of slabs with bike stands; flagpoles
    fz = zf_(-7.8, -11.0)
    g.box((-10.3, -12.0, fz - 0.1), (-4.4, oy0 - 0.02, fz + 0.06), "m_paving_slab", (0.86, 0.85, 0.82))
    for k in range(4):
        bike_stand(g, rng, -5.2, -11.4 + k * 0.75, fz + 0.06, 90.0)
    for k in range(3):
        g.beam((-4.8 + k * 0.0, -9.6 - k * 0.6, fz), (-4.8, -9.6 - k * 0.6, fz + 7.4), 0.06, 0.06, "m_alu", tk.ALU, up=(1, 0, 0), taper=0.6)
    # the car park: asphalt within precast kerbs, two staff bays marked, a planting strip along the front
    cx0, cx1, cy0, cy1 = -15.2, -10.5, -14.6, -9.3
    cz = zf_(-12.8, -12.0)
    g.box((cx0, cy0, cz - 0.1), (cx1, cy1, cz + 0.03), "m_stone_concrete", (0.34, 0.34, 0.35))
    for (a_, b_) in (((cx0, cy0), (cx1, cy0)), ((cx1, cy0), (cx1, cy1)), ((cx0, cy1), (cx1, cy1))):
        g.beam((a_[0], a_[1], cz + 0.06), (b_[0], b_[1], cz + 0.06), 0.15, 0.2, "m_stone_precast", (0.86, 0.86, 0.84), up=Z)
    for k in range(3):
        x = cx0 + 0.2 + k * 2.3
        g.add([(x - 0.05, cy0 + 0.2, cz + 0.035), (x + 0.05, cy0 + 0.2, cz + 0.035), (x + 0.05, cy0 + 4.9, cz + 0.035), (x - 0.05, cy0 + 4.9, cz + 0.035)], [(0, 1, 2, 3)],
              "m_paint", (0.86, 0.86, 0.82))
    for k in range(2):
        g.anchor(f"park_{'ab'[k]}", (cx0 + 1.35 + k * 2.3, (cy0 + cy1) / 2, cz + 0.03))
    bz = zf_(-10.0, -15.0)
    g.box((-15.2, -15.4, bz - 0.1), (-4.4, -14.75, bz + 0.25), "m_stone_precast", (0.84, 0.84, 0.82))
    g.box((-15.1, -15.3, bz + 0.25), (-4.5, -14.85, bz + 0.3), "m_paving_mud", (0.42, 0.36, 0.3))
    P = []
    pr = random.Random(seed + 9)
    for k in range(13):
        x = -14.8 + k * 0.8
        ik.plant(P, "flowers_patch_b" if k % 4 == 1 else "grass_tuft_a", (x, -15.05, bz + 0.28), pr, 0.42 if k % 4 == 1 else 0.9)
    for k in range(6):
        x = -14.5 + k * 1.8
        g.blob((x, -15.05, bz + 0.55), (0.45, 0.3, 0.38), "m_matte", jit(srgb("#4A5A32"), rng, 0.12), seed=rng.randrange(9999), detail=1, lump=0.25, col_var=0.2)
    g.box((-10.3, -14.75, fz - 0.1), (-4.4, -12.0, fz + 0.05), "m_paving_slab", (0.84, 0.83, 0.8))
    g.box((-10.2, -14.6, fz + 0.05), (-8.2, -12.2, fz + 0.3), "m_stone_precast", (0.84, 0.84, 0.82))
    g.box((-10.1, -14.5, fz + 0.3), (-8.3, -12.3, fz + 0.32), "m_paving_mud", (0.42, 0.36, 0.3))
    for k in range(3):
        g.blob((-9.2, -14.0 + k * 0.75, fz + 0.65), (0.5, 0.35, 0.42), "m_matte", jit(srgb("#4E5E36"), rng, 0.12), seed=rng.randrange(9999), detail=1, lump=0.25,
               col_var=0.2)
    # a smoking shelter by the shed wall: a steel frame, a curved clear roof, a bin
    shx, shy = -4.6, -4.0
    for (px_, py_) in ((shx - 1.1, shy - 0.6), (shx + 1.1, shy - 0.6)):
        g.beam((px_, py_, zf_(px_, py_)), (px_, py_, 2.3), 0.07, 0.07, "m_paint", jit(srgb("#3E4A56"), rng, 0.05), up=(1, 0, 0))
    for k in range(6):
        a0, a1 = math.pi * k / 6, math.pi * (k + 1) / 6
        y0_, z0_ = shy - 0.6 + 0.6 * (1 - math.cos(a0)), 2.3 + 0.35 * math.sin(a0)
        y1_, z1_ = shy - 0.6 + 0.6 * (1 - math.cos(a1)), 2.3 + 0.35 * math.sin(a1)
        g.add([(shx - 1.2, y0_, z0_), (shx + 1.2, y0_, z0_), (shx + 1.2, y1_, z1_), (shx - 1.2, y1_, z1_)][::-1], [(0, 1, 2, 3)], "m_matte", (0.72, 0.76, 0.74))
    g.box((shx - 1.0, shy + 0.3, 0.45), (shx + 1.0, shy + 0.55, 0.5), "m_timber_bare", jit(srgb("#8A7A62"), rng, 0.08))
    g.lathe([(0.0, 0.0), (0.2, 0.0), (0.2, 0.9), (0.0, 0.9)], 10, "m_paint", jit(srgb("#2E4A3A"), rng, 0.06), center=(shx + 1.5, shy - 0.4, zf_(shx + 1.5, shy - 0.4)))
    # the yard: skips, stacks of stillages, pallets, a caged LPG tank, floodlights
    skip_bin(g, rng, 6.9, -13.6, zf_(6.9, -13.6), 90.0)
    skip_bin(g, rng, 6.9, -9.6, zf_(6.9, -9.6), 90.0, col=jit(srgb("#3A5A7A"), rng, 0.06))
    for k in range(6):
        x_, y_ = 6.3 + (k % 2) * 1.3, -6.9 + (k // 2) * 1.1
        for j in range(1 + (k % 3 != 2)):
            stillage(g, rng, x_, y_, zf_(x_, y_) + j * 0.96, rz=rng.uniform(-3, 3), load=(j == 0 or rng.random() < 0.5))
    forklift(g, rng, 4.0, -8.8, zf_(4.0, -8.8), 35.0)
    for k in range(3):
        x_, y_ = -3.8 + 0.0, -6.0 - k * 1.1
        for j in range(rng.randint(4, 8)):
            g.box((x_ - 0.6, y_ - 0.5, zf_(x_, y_) + j * 0.15), (x_ + 0.6, y_ + 0.5, zf_(x_, y_) + j * 0.15 + 0.14), "m_timber_bare", jit(srgb("#B09878"), rng, 0.08))
    tx, ty = 13.0, 0.2
    g.push(vg.frame((tx, ty, 1.1), (0, 1, 0), (0, 0, 1), (1, 0, 0)))
    g.lathe([(0.0, -1.6), (0.6, -1.5), (0.8, -1.2), (0.8, 1.2), (0.6, 1.5), (0.0, 1.6)], 14, "m_paint", (0.9, 0.9, 0.88))
    g.pop()
    for sx in (-0.8, 0.8):
        g.box((tx + sx - 0.12, ty - 0.6, 0.0), (tx + sx + 0.12, ty + 0.6, 0.45), "m_stone_concrete", (0.76, 0.75, 0.72))
    cx0_, cx1_, cy0_, cy1_ = 10.8, 15.2, -1.4, 1.8
    cc = jit(srgb("#5A6A5E"), rng, 0.05)
    corners = [(cx0_, cy0_), (cx1_, cy0_), (cx1_, cy1_), (cx0_, cy1_), (cx0_, cy0_)]
    for (a_, b_) in zip(corners[:-1], corners[1:]):
        L = math.dist(a_, b_)
        n = max(1, int(L / 1.6))
        for i in range(n + 1):
            if i == 0:
                continue
            px_, py_ = a_[0] + (b_[0] - a_[0]) * i / n, a_[1] + (b_[1] - a_[1]) * i / n
            g.beam((px_, py_, 0.0), (px_, py_, 2.2), 0.06, 0.06, "m_iron", cc, up=(1, 0, 0))
        for zz in (0.1, 1.1, 2.2):
            g.beam((a_[0], a_[1], zz), (b_[0], b_[1], zz), 0.04, 0.04, "m_iron", cc, up=Z)
        for i in range(int(L / 0.15)):
            f = (i + 0.5) / int(L / 0.15)
            px_, py_ = a_[0] + (b_[0] - a_[0]) * f, a_[1] + (b_[1] - a_[1]) * f
            g.beam((px_, py_, 0.1), (px_, py_, 2.2), 0.01, 0.01, "m_iron", cc, up=(1, 0, 0))
    for (lx, ly) in ((-3.6, -14.2), (8.0, -4.4)):
        g.lathe([(0.0, 0.0), (0.14, 0.0), (0.09, 8.0), (0.0, 8.0)], 8, "m_paint", jit(srgb("#5A6268"), rng, 0.05), center=(lx, ly, zf_(lx, ly) - 0.05))
        g.box((lx - 0.35, ly - 0.25, 7.8), (lx + 0.35, ly + 0.25, 8.1), "m_alu", tk.ALU_DARK)
        g.anchor(f"light_flood_{'ab'[0 if lx < 0 else 1]}", (lx, ly, 7.75))
    # the dust extractor, its cyclone and the slim flue at the back of the annex
    g.lathe([(0.0, 6.2), (0.9, 6.2), (0.9, 8.6), (0.25, 10.0), (0.25, 10.4), (0.0, 10.4)], 14, "m_alu", jit(tk.ALU, rng, 0.04), center=(13.6, 9.0, 0.0))
    ik.pipe(g, [(13.6, 9.0, 10.4), (13.6, 9.0, 11.2), (11.6, 9.0, 11.2), (11.6, 9.0, 7.4)], 0.22, col=tk.ALU, slot="m_alu", segs=8)
    g.lathe([(0.12, 6.0), (0.12, 12.5), (0.16, 12.6)], 8, "m_alu", tk.ALU_DARK, center=(10.2, 12.0, 0.0), cap_ends=False)
    g.anchor("chimney_a", (10.2, 12.0, 12.7))
    # the stock ground on the right of the yard: the engine stacks the goods here (pile_goods_0..5)
    piles(g, "goods", (9.4, 11.8, 14.2), (-11.4, -8.0), pad.height)
    # the box trailer at the first dock
    trailer(g, rng, -0.8, -9.5, 0.0, L=11.2)
    # the palisade fence along the front with its gate open, the barrier
    for (xa, xb) in ((-4.3, -1.6), (5.4, 15.3)):
        for x in np.arange(xa, xb, 0.24):
            z = zf_(x, -15.2)
            g.beam((x, -15.25, z - 0.1), (x, -15.25, z + 2.2), 0.05, 0.03, "m_paint", jit(srgb("#2E4A3A"), rng, 0.04), up=(0, -1, 0))
        for zz in (0.4, 1.8):
            g.beam((xa, -15.2, zz), (xb, -15.2, zz), 0.06, 0.04, "m_paint", srgb("#2E4A3A"), up=Z)
    g.box((5.0, -15.3, 0.0), (5.3, -14.9, 1.2), "m_paint", jit(srgb("#C8A23A"), rng, 0.05))
    g.beam((5.15, -15.1, 1.05), (-1.2, -15.1, 1.05), 0.07, 0.07, "m_paint", (0.85, 0.82, 0.78), up=Z)
    for k in range(int(6.2 / 0.25)):
        if k % 2:
            x = 4.9 - k * 0.25
            g.box((x - 0.125, -15.14, 1.0), (x + 0.125, -15.06, 1.1), "m_paint", (0.75, 0.15, 0.12))
    ik.weeds_along(P, (15.2, -2.6), (15.2, -5.6), pr, zf_, every=1.6, side=1, big=0.1, skip=0.5)
    ik.weeds_along(P, (15.2, -13.6), (15.2, -15.0), pr, zf_, every=1.6, side=1, big=0.1, skip=0.5)
    return {"main": g, "parts": [], "plants": P, "age": 0.45}


ASSETS["industry_factory_1990_a"] = dict(
    build=build_factory_modern, category="building", footprint=[4, 4], footprint_m=[32.0, 32.0], age=0.45, bevel=0.008, strict=True,
    extra=dict(industry="factory", era="contemporary", years=[1945, 2100], cargo={"accepts": ["steel"], "produces": ["goods"]}),
    cam={"far": dict(shot=(200.0, 135.0, 1.4, 40.0), target=(0, 0, 3.0)), "near": dict(shot=(56.0, 85.0, 2.0, 24.0), target=(0.0, -8.0, 3.0))},
    notes="Factory on an industrial estate of about 1990 on 4 x 4 tiles, making goods from steel: a portal-frame shed in grey profiled "
          "cladding with a faded blue band under the eaves over a blockwork dado, roof lights and extract fans, two dock doors with black dock "
          "shelters and yellow wheel guides (one open: loading_a, loading_b), a lower green annex with the same band and a roller shutter, a dust "
          "extractor and a slim flue (chimney_a), a two-storey brick office with ribbon windows and a rendered top, a glazed entrance bay with a "
          "canopy and its lights (door), a forecourt with bike stands and flagpoles, a kerbed car park with two staff bays "
          "(park_a, park_b), planting along the front, a smoking shelter, a concrete yard with yellow bay lines, oil stains and lorries' tyre "
          "marks, a box trailer at the first dock, a forklift, skips, stacked stillages, pallets, a caged LPG tank, floodlights (light_flood_a/b), a stock "
          "ground on the right where the engine stacks the goods (pile_goods_0..5), a palisade fence and a striped barrier at the gate." + _N)
