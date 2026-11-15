"""Airport buildings of four eras (category `airport`): sheds, hangars, terminals, control towers, the windsock.

    tools/buildpc/bl.sh aircraft art/blender/aircraft/ap_buildings.py [--only=terminal_1930_a] [--noexport] [--norender]

Buildings follow the contract's building rules: origin on the ground at the footprint's centre, sunk 10 cm, whole tiles with a
0.5 m margin. **Their -Y side faces the apron** (the airside: hangar doors, the terminal's gates, the tower's view); the
landside entrance is at +Y. Moving parts: the windsock (yaws to the wind), radar antennas (spin), jet bridges (swing).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import ac_kit as K  # noqa: E402
import ap_kit  # noqa: E402,F401  (its slots: lamps, paint)
import rs  # noqa: E402
import standards as S  # noqa: E402
from lib import shapes  # noqa: E402

CATEGORY = "airport"
srgb = S._srgb
MATS = {
    "m_plaster_white": (srgb(214, 208, 194), 0.82, 0.0),
    "m_brick_red": (srgb(132, 70, 52), 0.85, 0.0),
    "m_stone_concrete": (srgb(150, 146, 138), 0.86, 0.0),
    "m_stone_concrete_white": (srgb(206, 204, 198), 0.80, 0.0),
    "m_iron_corrugated": (srgb(150, 152, 150), 0.55, 0.6),
    "m_paint_steel": (srgb(70, 78, 84), 0.55, 0.2),
    "m_paint_steel_light": (srgb(176, 180, 182), 0.5, 0.2),
    "m_roof_felt": (srgb(52, 50, 48), 0.9, 0.0),
    "m_windsock_orange": (srgb(222, 96, 30), 0.75, 0.0),
    "m_windsock_white": (srgb(220, 218, 210), 0.75, 0.0),
    "m_timber_board": (srgb(118, 92, 66), 0.82, 0.0),
    "nosnow_door_dark": (srgb(22, 22, 23), 0.9, 0.0),
    "glass_tower": (srgb(26, 34, 40), 0.05, 0.0),
    # quality pass: the colour an airport of each era was painted in (fixed; docs/art/colour.md)
    "m_paint_steel_green": (srgb(46, 92, 66), 0.45, 0.1),       # 1930s deco: window frames, hangar doors, speed lines
    "m_paint_steel_blue": (srgb(40, 92, 138), 0.45, 0.1),       # 1960s spandrel panels, hangar door leaves
    "m_paint_steel_orange": (srgb(204, 102, 36), 0.45, 0.1),    # 1960s name panel, accents
    "m_paint_steel_red": (srgb(176, 38, 30), 0.45, 0.1),        # obstruction red: tower crowns, hangar eaves
    "m_paint_steel_zinc": (srgb(150, 168, 178), 0.38, 0.3),     # blue-grey standing-seam roofs of the 1990s on
    "m_flag_cloth": (srgb(186, 40, 34), 0.8, 0.0),
    "m_paint_steel_oxide": (srgb(124, 58, 44), 0.55, 0.2),      # red-oxide painted steel vaults and roofs (1930s, 1960s)
    "m_roof_gravel": (srgb(150, 140, 122), 0.95, 0.0),          # 1960s flat roofs: pale gravel ballast
}
S.MATERIALS.update(MATS)
SURFACES = {
    "m_plaster_white": ("plaster_cream", 0.6, 0.6, 0.6, False),
    "m_brick_red": ("brick_red", 1.0, 1.0, 0.6, False),
    "m_stone_concrete": ("concrete_board_1965", 0.95, 0.6, 0.8, False),
    "m_stone_concrete_white": ("concrete_white_2045", 0.9, 0.5, 0.8, False),
    "m_iron_corrugated": ("corrugated_steel_weathered", 0.95, 0.9, 1.0, False),
    "m_roof_felt": ("cinder_ash", 0.4, 0.3, 0.5, False),
    "m_timber_board": ("timber_weathered", 0.9, 1.0, 0.8, False),
    "m_paint_steel_light": ("film_aged", 0.75, 0.15, 1.0, False),
    "m_paint_steel": ("paint_enamel_worn", 0.6, 0.25, 1.0, False),
    "m_paint_steel_green": ("paint_enamel_worn", 0.5, 0.2, 1.0, False),
    "m_paint_steel_blue": ("paint_enamel_worn", 0.5, 0.2, 1.0, False),
    "m_paint_steel_orange": ("paint_enamel_worn", 0.5, 0.2, 1.0, False),
    "m_paint_steel_red": ("paint_enamel_worn", 0.5, 0.2, 1.0, False),
    "m_paint_steel_zinc": ("film_aged", 0.5, 0.15, 1.0, False),
    "m_paint_steel_oxide": ("paint_enamel_worn", 0.6, 0.25, 1.0, False),
    "m_roof_gravel": ("cinder_ash", 0.5, 0.4, 0.5, False),
    "m_windsock_orange": ("doped_fabric", 0.6, 0.2, 0.5, False),
    "m_windsock_white": ("doped_fabric", 0.6, 0.2, 0.5, False),
}
SINK = 0.1


def args():
    a = {}
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for s in argv:
        if s.startswith("--"):
            k, _, v = s[2:].partition("=")
            a[k] = v if v else True
    return a


# ================================================================ helpers

def blk(x0, x1, y0, y1, z0, z1, slot, ch=0.02, name="blk", part=None):
    """A chamfered block between the given bounds, metre UVs per face."""
    sx, sy, sz = abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)
    ob = shapes.chamfered_box((sx, sy, sz), chamfer=min(ch, 0.4 * min(sx, sy, sz)), name=name, mat=slot, part=part or name)
    rs.xf(ob, Matrix.Translation(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)))
    rs.material(slot)
    shapes.set_material(ob, slot)
    from lib import uv
    try:
        uv.box_metres(ob)
    except Exception:  # noqa: BLE001
        pass
    return ob


def prism(profile, y0, y1, slot, name="prism", part=None, axis="Y"):
    """A closed prism: profile [(x, z)] counter-clockwise, extruded along Y from y0 to y1 (axis "X": profile (y, z) along X)."""
    n = len(profile)
    verts = []
    for y in (y0, y1):
        for (a, z) in profile:
            verts.append((a, y, z) if axis == "Y" else (y, a, z))
    faces = [(j, (j + 1) % n, n + (j + 1) % n, n + j) for j in range(n)]
    faces += [tuple(range(n))[::-1], tuple(range(n, 2 * n))]
    uvs = []
    acc = [0.0]
    for j in range(n):
        p, q = profile[j], profile[(j + 1) % n]
        acc.append(acc[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))
    for j in range(n):
        uvs += [(acc[j], y0), (acc[j + 1], y0), (acc[j + 1], y1), (acc[j], y1)]
    uvs += [(p[0], p[1]) for p in profile[::-1]] + [(p[0], p[1]) for p in profile]
    ob = K.mesh_uv(name, verts, faces, uvs, [slot] * len(faces), part or name, smooth=False)
    rs.recalc(ob)
    rs.sharp(ob, 30.0)
    return ob


def arch_profile(w, h_eave, h_crown, n=16, t=0.0):
    """A barrel roof's outline: the eaves at +/- w/2, h_eave; a circular arc through the crown."""
    pts = []
    for k in range(n + 1):
        a = math.pi * k / n
        x = (w / 2) * math.cos(a)
        z = h_eave + (h_crown - h_eave) * math.sin(a)
        pts.append((x, z + t))
    return pts


def window_band(x0, x1, y, z0, z1, mull=1.2, face=-1, slot="glass_window", frame="m_paint_steel", name="band", depth=0.06, mw=0.06, transoms=()):
    """A run of glazing on a wall face at y (facing -Y when face is -1): dark panes proud of the wall with mullions."""
    obs = [blk(x0, x1, y + face * 0.01, y + face * (0.01 + depth * 0.4), z0, z1, slot, ch=0.004, name=name)]
    n = max(1, int(round((x1 - x0) / mull)))
    for k in range(n + 1):
        x = x0 + (x1 - x0) * k / n
        obs.append(blk(x - mw / 2, x + mw / 2, y + face * 0.01, y + face * (0.01 + depth), z0 - 0.03, z1 + 0.03, frame, ch=0.006, name=name + "_m"))
    for z in (z0, z1) + tuple(transoms):
        obs.append(blk(x0 - 0.03, x1 + 0.03, y + face * 0.01, y + face * (0.01 + depth), z - mw / 2, z + mw / 2, frame, ch=0.006, name=name + "_t"))
    return obs


def window_band_x(x, y0, y1, z0, z1, mull=1.2, face=1, slot="glass_window", frame="m_paint_steel", name="bandx", depth=0.06, mw=0.06):
    """The same on a wall facing +X (face 1) or -X (face -1)."""
    obs = [blk(x + face * 0.01, x + face * (0.01 + depth * 0.4), y0, y1, z0, z1, slot, ch=0.004, name=name)]
    n = max(1, int(round((y1 - y0) / mull)))
    for k in range(n + 1):
        y = y0 + (y1 - y0) * k / n
        obs.append(blk(x + face * 0.01, x + face * (0.01 + depth), y - mw / 2, y + mw / 2, z0 - 0.03, z1 + 0.03, frame, ch=0.006, name=name + "_m"))
    for z in (z0, z1):
        obs.append(blk(x + face * 0.01, x + face * (0.01 + depth), y0 - 0.03, y1 + 0.03, z - mw / 2, z + mw / 2, frame, ch=0.006, name=name + "_t"))
    return obs


def railing(pts, h=1.05, slot="m_paint_steel", post=1.5, name="railing"):
    """A handrail with posts and a mid rail along a polyline at its z."""
    obs = []
    P = [Vector(p) for p in pts]
    obs.append(rs.tube([tuple(p + Vector((0, 0, h))) for p in P], 0.025, slot=slot, n=6, name=name))
    obs.append(rs.tube([tuple(p + Vector((0, 0, h * 0.5))) for p in P], 0.015, slot=slot, n=6, name=name))
    for a, b in zip(P[:-1], P[1:]):
        n = max(1, int((b - a).length / post))
        for k in range(n + 1):
            q = a.lerp(b, k / n)
            obs.append(rs.tube([tuple(q), tuple(q + Vector((0, 0, h)))], 0.02, slot=slot, n=6, name=name + "_p"))
    return obs


def corrugated_wall_x(x, y0, y1, z0, z1, face=1, slot="m_iron_corrugated", pitch=0.076, name="corr"):
    """A plain sheet; the corrugation is the texture's (its normal map), the laps every 2.5 m are geometry."""
    obs = [blk(x - face * 0.03, x, y0, y1, z0, z1, slot, ch=0.004, name=name)]
    y = y0
    while y < y1 - 0.5:
        y += 2.4
        if y < y1 - 0.3:
            obs.append(blk(x, x + face * 0.012, y - 0.03, y + 0.03, z0, z1, slot, ch=0.003, name=name + "_lap"))
    return obs


def flagpole(x, y, h=8.0, name="flagpole", flag=True):
    out = [rs.tube([(x, y, -SINK), (x, y, h)], 0.04, slot="m_paint_steel_light", n=8, name=name),
           rs.revolve([(0.0, h), (0.07, h), (0.07, h + 0.08), (0.0, h + 0.1)], axis="Z", seg=8, slot="m_brass", name=name + "_ball")]
    if flag:             # a flag hanging out in a light breeze: a gently waved cloth, 1.8 x 1.2 m
        v, f = [], []
        n = 8
        for t in (0.0, 0.012):                   # two skins a cloth's thickness apart, closed at the edges
            for i in range(n + 1):
                u = i / n
                dx = 0.05 + 1.8 * u
                wv = 0.08 * math.sin(u * math.pi * 1.6) * u + t
                for zz in (h - 0.2, h - 1.4 + 0.12 * u):
                    v.append((x + dx, y + wv, zz))
        m = 2 * (n + 1)
        for i in range(n):
            a = 2 * i
            f.append((a, a + 2, a + 3, a + 1))
            f.append((m + a + 1, m + a + 3, m + a + 2, m + a))
            f.append((a, m + a, m + a + 2, a + 2))
            f.append((a + 1, a + 3, m + a + 3, m + a + 1))
        f.append((2 * n, 2 * n + 1, m + 2 * n + 1, m + 2 * n))
        f.append((0, m, m + 1, 1))
        fl = rs.mesh(name + "_flag", v, f, "m_flag_cloth", part="flag")
        rs.recalc(fl)
        out.append(fl)
    return out


def antenna_mast(x, y, z, h=4.0, name="mast"):
    obs = [rs.tube([(x, y, z), (x, y, z + h)], 0.035, slot="m_paint_steel_light", n=6, name=name)]
    for k in range(3):
        zz = z + h * (0.45 + 0.2 * k)
        obs.append(rs.tube([(x - 0.4 + 0.08 * k, y, zz), (x + 0.4 - 0.08 * k, y, zz)], 0.012, slot="m_paint_steel_light", n=5, name=name + "_x"))
    return obs


def radar(pid, pv, w=3.2, h=0.9):
    """A rotating surveillance radar antenna at pv (its turntable), spinning about Z."""
    x, y, z = pv
    obs = [rs.revolve([(0.0, 0.0), (0.35, 0.0), (0.3, 0.45), (0.12, 0.6), (0.0, 0.6)], axis="Z", at=(x, y, z), seg=12, slot="m_paint_steel_light", name="turntable")]
    # a curved reflector: a strip of a cylinder, facing +Y
    verts, faces = [], []
    n = 10
    for i in range(n + 1):
        a = math.radians(-35 + 70 * i / n)
        for k, zz in enumerate((0.55, 0.55 + h)):
            r = 1.6
            verts.append((x + w / 2 * math.sin(a) * 1.0 * (r / 1.6), y - 0.25 + r * (1 - math.cos(a)) * 0.35, z + zz))
    for i in range(n):
        a = 2 * i
        faces.append((a, a + 2, a + 3, a + 1))
        faces.append((a + 1, a + 3, a + 2, a))
    obs.append(rs.mesh("reflector", verts, faces, "m_paint_steel_light", part="radar", smooth=False))
    obs.append(rs.tube([(x, y, z + 0.6), (x, y - 0.25, z + 0.9)], 0.05, slot="m_paint_steel_light", n=6, name="feed_arm"))
    ob = rs.join(obs, pid, "radar")
    return ob


# ================================================================ the grass field (1919-1935)

def shed_1920():
    """A timber office and booking hut by the grass field: weatherboard, a tin roof, a porch and a bench."""
    out = []
    W, D, H = 5.2, 3.6, 2.6
    out.append(blk(-W / 2 - 0.15, W / 2 + 0.15, -D / 2 - 0.15, D / 2 + 0.15, -SINK, 0.3, "m_stone_concrete", name="base"))
    out.append(blk(-W / 2, W / 2, -D / 2, D / 2, 0.3, H, "m_paint_cream", name="walls"))
    for z in np.arange(0.45, H, 0.18):        # weatherboard laps
        for (y, f) in ((-D / 2, -1), (D / 2, 1)):
            out.append(blk(-W / 2, W / 2, y, y + f * 0.02, z - 0.012, z, "m_paint_cream", ch=0.004, name="lap"))
        for (x, f) in ((-W / 2, -1), (W / 2, 1)):
            out.append(blk(x, x + f * 0.02, -D / 2, D / 2, z - 0.012, z, "m_paint_cream", ch=0.004, name="lap"))
    ridge = H + 1.0
    roof = prism([(-D / 2 - 0.45, H - 0.02), (D / 2 + 0.45, H - 0.02), (D / 2 + 0.45, H + 0.05), (0.0, ridge + 0.06), (-D / 2 - 0.45, H + 0.05)], -W / 2 - 0.35, W / 2 + 0.35,
                 "m_iron_corrugated", name="roof", axis="X")
    out.append(roof)
    for f in (-1, 1):
        out.append(prism([(-D / 2, H), (D / 2, H), (0.0, ridge)], f * W / 2 - 0.01 * f, f * W / 2, "m_paint_cream", name="gable", axis="X"))
    # door and windows on the field side (-Y)
    out.append(blk(-0.45, 0.45, -D / 2 - 0.05, -D / 2 + 0.02, 0.3, 2.3, "m_paint_green", name="door"))
    out += window_band(-2.2, -1.0, -D / 2, 1.0, 2.0, mull=0.4, frame="m_paint_green", name="win")
    out += window_band(1.0, 2.2, -D / 2, 1.0, 2.0, mull=0.4, frame="m_paint_green", name="win")
    out += window_band(-1.0, 1.0, D / 2, 1.0, 2.0, mull=0.5, face=1, frame="m_paint_green", name="win_back")
    # porch roof on two posts, a bench, a notice board, an oil drum
    out.append(blk(-1.4, 1.4, -D / 2 - 1.3, -D / 2, 2.35, 2.42, "m_iron_corrugated", name="porch"))
    for x in (-1.3, 1.3):
        out.append(blk(x - 0.05, x + 0.05, -D / 2 - 1.25, -D / 2 - 1.15, 0.3, 2.35, "m_paint_green", name="post"))
    out.append(blk(-1.3, -0.6, -D / 2 - 0.45, -D / 2 - 0.1, 0.42, 0.47, "m_timber_board", name="bench"))
    for x in (-1.25, -0.65):
        out.append(blk(x - 0.03, x + 0.03, -D / 2 - 0.4, -D / 2 - 0.15, 0.0, 0.42, "m_timber_board", name="bench_leg"))
    out.append(blk(0.7, 1.6, -D / 2 - 0.03, -D / 2 - 0.0, 1.2, 1.9, "m_paint_green", name="board"))
    out.append(rs.revolve([(0.0, 0.0), (0.29, 0.0), (0.29, 0.88), (0.0, 0.88)], axis="Z", at=(W / 2 + 0.6, -D / 2 + 0.4, -0.02), seg=14, slot="m_paint_red",
                          name="drum"))
    out.append(rs.tube([(-W / 2 + 0.3, D / 2 - 0.3, ridge - 0.3), (-W / 2 + 0.3, D / 2 - 0.3, ridge + 0.9)], 0.08, slot="m_iron", n=8, name="stovepipe"))
    anchors = {"chimney_a": (-W / 2 + 0.3, D / 2 - 0.3, ridge + 0.95), "door": (0.0, -D / 2 - 0.3, 0.3)}
    return out, {}, anchors, [1, 1], "Timber booking office and hut at a 1920s grass field: cream weatherboard, a corrugated-iron roof, a porch, a bench, a stove pipe"


def windsock():
    """A striped windsock on a lattice-braced mast. The sock is a part that yaws to the wind about the mast."""
    out = []
    H = 6.5
    out.append(blk(-0.4, 0.4, -0.4, 0.4, -SINK, 0.15, "m_stone_concrete", name="base"))
    out.append(rs.tube([(0.0, 0.0, 0.15), (0.0, 0.0, H)], 0.06, slot="m_paint_cream", n=10, name="mast"))
    for k in range(4):
        a = 2 * math.pi * k / 4 + math.pi / 4
        out.append(K.wire((0.0, 0.0, H * 0.7), (2.4 * math.cos(a), 2.4 * math.sin(a), 0.05), r=0.006))
        out.append(blk(2.4 * math.cos(a) - 0.06, 2.4 * math.cos(a) + 0.06, 2.4 * math.sin(a) - 0.06, 2.4 * math.sin(a) + 0.06, -0.2, 0.08, "m_stone_concrete", name="peg"))
    # the sock: a frustum of fabric in five bands, drooping a little, from a ring on a swivel; along -Y at rest
    sock = []
    L, r0, r1 = 3.6, 0.45, 0.16
    verts, faces, uvs, sl = [], [], [], []
    nseg, nr = 20, 14
    for i in range(nseg + 1):
        t = i / nseg
        r = r0 + (r1 - r0) * t
        droop = 0.55 * t ** 1.8
        y = -0.5 - L * t
        for j in range(nr):
            a = 2 * math.pi * j / nr
            verts.append((r * math.cos(a), y, H - 0.2 - droop + r * math.sin(a) * (1 - 0.15 * t)))
    for i in range(nseg):
        band = int(i / nseg * 5)
        for j in range(nr):
            j2 = (j + 1) % nr
            faces.append((i * nr + j, i * nr + j2, (i + 1) * nr + j2, (i + 1) * nr + j))
            uvs += [(j * 0.2, i * 0.18), (j2 * 0.2, i * 0.18), (j2 * 0.2, (i + 1) * 0.18), (j * 0.2, (i + 1) * 0.18)]
            sl.append("m_windsock_orange" if band % 2 == 0 else "m_windsock_white")
    sk = K.mesh_uv("sock", verts, faces, uvs, sl, "sock")
    # two-sided: the inside of the sock shows
    me = sk.data
    bm_faces = [tuple(reversed(f)) for f in faces]
    sk2 = K.mesh_uv("sock_in", verts, bm_faces, uvs, sl, "sock")
    ring = rs.tube([(r0 * math.cos(2 * math.pi * k / 16), -0.5, H - 0.2 + r0 * math.sin(2 * math.pi * k / 16)) for k in range(17)], 0.02, slot="m_paint_steel",
                   n=6, name="ring")
    arm = rs.tube([(0.0, 0.0, H - 0.2), (0.0, -0.5, H - 0.2)], 0.025, slot="m_paint_steel", n=6, name="arm")
    swivel = rs.revolve([(0.0, -0.1), (0.08, -0.1), (0.08, 0.12), (0.0, 0.14)], axis="Z", at=(0.0, 0.0, H - 0.2), seg=10, slot="m_paint_steel", name="swivel")
    part = rs.join([sk, sk2, ring, arm, swivel], "airport_windsock_a_sock", "sock")
    parts = {"airport_windsock_a_sock": ([part], (0.0, 0.0, H - 0.2), {"kind": "rotor", "axis": [0, 0, 1], "rest_deg": 0.0,
                                                                         "note": "yaws so the sock streams downwind (along -Y at 0 degrees)"})}
    return out, parts, {"sock_top": (0.0, 0.0, H)}, [1, 1], "Windsock: orange and white fabric on a guyed mast; the sock yaws to the wind"


def hangar_1920():
    """A gabled hangar of the 1920s: timber frame, corrugated iron, big folding timber doors on the field side (-Y), one open."""
    out = []
    W, D, He, Hr = 14.2, 10.8, 4.4, 7.4             # wide enough for the biplane's 14 m span
    out.append(blk(-W / 2, W / 2, -D / 2, D / 2, -SINK, 0.08, "m_stone_concrete", name="floor"))
    for f in (-1, 1):
        out += corrugated_wall_x(f * W / 2, -D / 2, D / 2, 0.0, He, face=f, name="side")
    out.append(blk(-W / 2, W / 2, D / 2 - 0.03, D / 2, 0.0, He, "m_iron_corrugated", name="back"))
    out.append(prism([(-W / 2, He), (W / 2, He), (0.0, Hr)], D / 2 - 0.03, D / 2, "m_iron_corrugated", name="back_gable"))
    out.append(prism([(-W / 2 - 0.4, He - 0.05), (W / 2 + 0.4, He - 0.05), (W / 2 + 0.4, He + 0.03), (0.0, Hr + 0.05), (-W / 2 - 0.4, He + 0.03)], -D / 2 - 0.3,
                     D / 2 + 0.3, "m_iron_corrugated", name="roof"))
    # front: a timber gable over the door head, four folding door leaves, the right pair folded back
    out.append(prism([(-W / 2, He - 0.6), (W / 2, He - 0.6), (W / 2, He), (0.0, Hr), (-W / 2, He)], -D / 2, -D / 2 + 0.06, "m_timber_board", name="front_gable"))
    out.append(blk(-W / 2, W / 2, -D / 2 - 0.1, -D / 2 + 0.06, He - 0.75, He - 0.6, "m_timber_board", name="door_head"))
    lw = W / 4
    for k in range(4):
        x0 = -W / 2 + k * lw
        if k >= 2:
            continue
        out.append(blk(x0 + 0.02, x0 + lw - 0.02, -D / 2 - 0.08, -D / 2 - 0.02, 0.05, He - 0.75, "m_paint_green", name="leaf"))
        for z in (0.9, 2.2):
            out.append(blk(x0 + 0.1, x0 + lw - 0.1, -D / 2 - 0.11, -D / 2 - 0.08, z, z + 0.12, "m_paint_green", name="rail"))
    for k in range(2):   # the right-hand leaves slid across behind the left ones on their own track
        x0 = -W / 2 + k * lw
        out.append(blk(x0 + 0.02, x0 + lw - 0.02, -D / 2 - 0.2, -D / 2 - 0.14, 0.05, He - 0.75, "m_paint_green", name="leaf_open"))
    out.append(blk(-W / 2 + 0.2, W / 2 - 0.2, -D / 2 + 0.4, D / 2 - 0.2, 0.0, He - 0.1, "nosnow_door_dark", name="inside"))
    # a lean-to workshop on the left with a window and a chimney
    out.append(blk(-W / 2 + 0.5, 1.5, D / 2, D / 2 + 2.6, -SINK, 2.7, "m_timber_board", name="leanto"))     # workshop lean-to at the back
    out.append(prism([(D / 2 + 2.8, 2.65), (D / 2, 3.4), (D / 2, 3.47), (D / 2 + 2.8, 2.72)][::-1], -W / 2 + 0.35, 1.65, "m_iron_corrugated", name="leanto_roof",
                     axis="X"))
    out += window_band(-4.5, -2.5, D / 2 + 2.6, 1.0, 2.0, mull=0.4, face=1, frame="m_paint_green", name="lt_win")
    out.append(rs.tube([(-5.0, D / 2 + 1.8, 2.9), (-5.0, D / 2 + 1.8, 4.2)], 0.09, slot="m_iron", n=8, name="chimney"))
    out.append(rs.revolve([(0.0, 0.0), (0.29, 0.0), (0.29, 0.88), (0.0, 0.88)], axis="Z", at=(W / 2 - 0.5, D / 2 + 0.6, -0.02), seg=14, slot="m_paint_red", name="drum"))
    out.append(rs.revolve([(0.0, 0.0), (0.29, 0.0), (0.29, 0.88), (0.0, 0.88)], axis="Z", at=(W / 2 - 1.2, D / 2 + 0.7, -0.02), seg=14, slot="m_paint_green",
                          name="drum"))
    anchors = {"door": (0.0, -D / 2, 0.0), "chimney_a": (-5.0, D / 2 + 1.8, 4.25), "aircraft_in": (0.0, 0.0, 0.08)}
    return out, {}, anchors, [2, 2], "Gabled hangar of the 1920s: corrugated iron on a timber frame, folding green doors on the field side (-Y) with two leaves folded back, a lean-to workshop"


# ================================================================ 1930s: art-deco terminal with its tower, barrel-vault hangar

def terminal_1930():
    out = []
    W, D = 21.0, 9.0
    H1, H2 = 3.6, 7.0
    out.append(blk(-W / 2 - 0.3, W / 2 + 0.3, -D / 2 - 0.3, D / 2 + 0.3, -SINK, 0.25, "m_stone_concrete", name="plinth"))
    # main block with rounded ends (a plate in plan with radiused corners, extruded up)
    out.append(rs.plate([(-W / 2, -D / 2, 3.0), (W / 2, -D / 2, 3.0), (W / 2, D / 2, 0.3), (-W / 2, D / 2, 0.3)], H2 - 0.25, "m_plaster_white", frame="+Z", at=H2,
                        name="block", grid=1.2))
    for z in (H1, H2):                          # cornice bands
        out.append(rs.plate([(-W / 2 - 0.12, -D / 2 - 0.12, 3.12), (W / 2 + 0.12, -D / 2 - 0.12, 3.12), (W / 2 + 0.12, D / 2 + 0.12, 0.42),
                             (-W / 2 - 0.12, D / 2 + 0.12, 0.42)], 0.22, "m_plaster_white", frame="+Z", at=z + 0.12, name="cornice", grid=1.5))
    # long horizontal window bands on the airside and the landside, steel frames
    for (y, f) in ((-D / 2, -1), (D / 2, 1)):
        out += window_band(-W / 2 + 3.2, W / 2 - 3.2, y, 1.2, 2.9, mull=0.9, face=f, frame="m_paint_steel_green", name="win_lo", transoms=(2.2,))
        out += window_band(-W / 2 + 3.2, W / 2 - 3.2, y, 4.5, 5.2, mull=0.9, face=f, frame="m_paint_steel_green", name="win_hi")
        out += window_band(-W / 2 + 3.2, W / 2 - 3.2, y, 5.95, 6.5, mull=0.9, face=f, frame="m_paint_steel_green", name="win_hi2")
    # the rounded front corners: wrap-around glazing in facets, and three speed lines round the top storey
    R = 3.0
    for fx in (-1, 1):
        cx, cy = fx * (W / 2 - R), -D / 2 + R
        for k in range(4):
            a = math.radians(-90 + (k + 0.5) * 22.5) if fx > 0 else math.radians(-90 - (k + 0.5) * 22.5)
            for (z0, z1) in ((1.2, 2.9), (4.5, 6.2)):
                g = blk(-0.52, 0.52, -0.035, 0.0, z0, z1, "glass_window", ch=0.004, name="wrap_glass")
                m = blk(-0.03, 0.03, -0.06, 0.0, z0 - 0.03, z1 + 0.03, "m_paint_steel_green", ch=0.004, name="wrap_mull")
                rs.xf(m, Matrix.Translation((0.55, 0, 0)))
                for o in (g, m):
                    rs.xf(o, Matrix.Translation((cx + (R + 0.035) * math.cos(a), cy + (R + 0.035) * math.sin(a), 0.0)) @ Matrix.Rotation(a + math.pi / 2, 4, "Z"))
                    out.append(o)
    for z in (5.3, 5.55, 5.8):
        out.append(rs.plate([(-W / 2 - 0.05, -D / 2 - 0.05, 3.05), (W / 2 + 0.05, -D / 2 - 0.05, 3.05), (W / 2 + 0.05, D / 2 + 0.05, 0.35),
                             (-W / 2 - 0.05, D / 2 + 0.05, 0.35)], 0.07, "m_paint_steel_green", frame="+Z", at=z + 0.07, name="speed_line", grid=1.5))
    # entrance on the landside (+Y): a canopy with the name panel above, a stepped porch
    out.append(blk(-3.2, 3.2, D / 2, D / 2 + 2.6, 3.1, 3.3, "m_plaster_white", name="canopy"))
    out.append(blk(-2.0, 2.0, D / 2 + 0.01, D / 2 + 0.05, 0.25, 2.8, "nosnow_door_dark", name="entrance"))
    out.append(blk(-3.6, 3.6, D / 2, D / 2 + 3.0, -SINK, 0.2, "m_stone_concrete", name="porch"))
    out.append(blk(-1.8, 1.8, D / 2 + 0.3, D / 2 + 0.36, 3.5, 4.3, "m_paint_steel_green", name="name_panel"))
    # the control tower: a drum rising from the airside middle, a glazed cab, a gallery and a mast
    ty = -D / 2 + 1.0
    out.append(rs.revolve([(0.0, 0.0), (2.6, 0.0), (2.6, 10.2), (0.0, 10.2)], axis="Z", at=(0.0, ty, 0.2), seg=36, slot="m_plaster_white", name="drum"))
    for z in (H1, H2, 10.2):
        out.append(rs.revolve([(0.0, z), (2.75, z), (2.75, z + 0.2), (0.0, z + 0.2)], axis="Z", at=(0.0, ty, 0.2), seg=36, slot="m_plaster_white", name="drum_band"))
    for k in range(12):        # vertical slit windows up the drum (deco fins)
        a = 2 * math.pi * k / 12 + math.pi / 2
        if math.sin(a) > 0.2:
            continue
        x, y = 2.62 * math.cos(a), ty + 2.62 * math.sin(a)
        out.append(rs.revolve([(0.0, 0.0), (0.14, 0.0), (0.14, 2.6), (0.0, 2.6)], axis="Z", at=(x, y, H2 + 0.5), seg=6, slot="glass_window", name="slit"))
    cab_z = 10.4
    out.append(rs.revolve([(0.0, 0.0), (2.35, 0.0), (2.35, 0.9), (2.2, 0.9), (2.2, 2.6), (2.5, 2.6), (2.5, 2.85), (0.0, 2.85)], axis="Z", at=(0.0, ty, cab_z), seg=36,
                          slot="m_plaster_white", name="cab"))
    out.append(rs.revolve([(2.21, 0.95), (2.26, 0.95), (2.26, 2.55), (2.21, 2.55)], axis="Z", at=(0.0, ty, cab_z), seg=36, slot="glass_tower", name="cab_glass"))
    for k in range(12):
        a = 2 * math.pi * k / 12
        out.append(rs.tube([(2.27 * math.cos(a), ty + 2.27 * math.sin(a), cab_z + 0.92), (2.27 * math.cos(a), ty + 2.27 * math.sin(a), cab_z + 2.58)], 0.04,
                           slot="m_paint_steel_green", n=6, name="cab_mull"))
    ring = [(2.95 * math.cos(2 * math.pi * k / 36), ty + 2.95 * math.sin(2 * math.pi * k / 36), cab_z) for k in range(37)]
    out.append(rs.revolve([(2.55, -0.05), (3.0, -0.05), (3.0, 0.05), (2.55, 0.05)], axis="Z", at=(0.0, ty, cab_z), seg=36, slot="m_plaster_white", name="gallery"))
    out += railing(ring, h=1.0, post=1.2, name="gallery_rail")
    out += antenna_mast(0.0, ty, cab_z + 2.85, h=4.5)
    # roof terrace for spectators: railings round the roof, a stair house
    rz = H2 + 0.12
    out += railing([(-W / 2 + 0.4, -D / 2 + 0.4, rz), (W / 2 - 0.4, -D / 2 + 0.4, rz), (W / 2 - 0.4, D / 2 - 0.4, rz), (-W / 2 + 0.4, D / 2 - 0.4, rz),
                    (-W / 2 + 0.4, -D / 2 + 0.4, rz)], h=1.0, post=1.8, name="terrace_rail")
    out.append(blk(4.0, 7.0, 0.5, 3.5, H2, H2 + 2.6, "m_plaster_white", name="stair_house"))
    out += flagpole(-W / 2 + 1.0, D / 2 + 2.0, 9.0)
    out += flagpole(W / 2 - 1.0, D / 2 + 2.0, 9.0)
    anchors = {"door": (0.0, D / 2 + 0.3, 0.2), "gate_a": (-5.0, -D / 2 - 0.5, 0.0), "gate_b": (5.0, -D / 2 - 0.5, 0.0), "tower_cab": (0.0, ty, cab_z + 1.6),
               "beacon": (0.0, ty, cab_z + 7.4)}
    return out, {}, anchors, [3, 2], ("Art-deco terminal of the 1930s with its control tower: white render with rounded ends, long steel-framed window bands, a "
                                      "glazed tower cab with a gallery, a roof terrace for spectators, a canopied entrance on the landside (+Y)")


def hangar_1930():
    out = []
    W, D, He, Hc = 21.0, 20.0, 6.0, 11.5
    out.append(blk(-W / 2, W / 2, -D / 2, D / 2, -SINK, 0.1, "m_stone_concrete", name="floor"))
    for f in (-1, 1):                          # brick side walls with buttresses and windows
        x = f * W / 2
        out.append(blk(x - f * 0.35, x, -D / 2, D / 2, 0.0, He, "m_brick_red", name="side"))
        for y in np.linspace(-D / 2 + 0.3, D / 2 - 0.3, 6):
            out.append(blk(x, x + f * 0.35, y - 0.3, y + 0.3, 0.0, He - 0.4, "m_brick_red", name="buttress"))
        for y0 in np.linspace(-D / 2 + 1.2, D / 2 - 4.2, 5):
            out += window_band_x(x, y0 + 0.6, y0 + 2.6, 2.4, 4.8, mull=0.5, face=f, frame="m_paint_steel", name="side_win")
    arch = arch_profile(W + 0.6, He, Hc, n=20)
    outer = [(x, z + 0.08) for (x, z) in arch]
    inner = [(x * 0.985, z) for (x, z) in arch[::-1]]
    out.append(prism(outer + inner, -D / 2 - 0.4, D / 2 + 0.4, "m_paint_steel_oxide", name="vault"))
    out.append(prism([(-W / 2, 0.0), (W / 2, 0.0)] + [(x, z) for (x, z) in arch_profile(W, He, Hc - 0.1, n=20)], D / 2 - 0.3, D / 2, "m_brick_red", name="back"))
    # front: the door head is a deep steel beam; above it the arch is glazed; doors are steel leaves on a track, one bay open
    out.append(blk(-W / 2, W / 2, -D / 2 - 0.1, -D / 2 + 0.4, He - 0.8, He, "m_paint_steel", name="door_beam"))
    tymp = [(x, z) for (x, z) in arch_profile(W, He, Hc - 0.1, n=20)]
    out.append(prism([(-W / 2, He), (W / 2, He)] + tymp[1:-1], -D / 2, -D / 2 + 0.06, "m_paint_steel", name="tympanum"))
    out.append(blk(-W / 2 + 1.0, W / 2 - 1.0, -D / 2 - 0.02, -D / 2 - 0.0, He + 0.4, He + 3.6, "glass_window", name="fanlight"))
    for k in range(9):
        x = -W / 2 + 1.0 + k * (W - 2.0) / 8
        out.append(blk(x - 0.05, x + 0.05, -D / 2 - 0.06, -D / 2, He + 0.3, He + 3.7, "m_paint_steel", name="fan_mull"))
    lw = W / 6
    for k in range(6):
        if k in (2, 3):
            continue                            # the middle bay stands open
        x0 = -W / 2 + k * lw
        out.append(blk(x0 + 0.03, x0 + lw - 0.03, -D / 2 - 0.25, -D / 2 - 0.12, 0.05, He - 0.8, "m_paint_steel_green", name="leaf"))
        for z in (1.2, 2.6, 4.0):
            out.append(blk(x0 + 0.1, x0 + lw - 0.1, -D / 2 - 0.28, -D / 2 - 0.25, z, z + 0.08, "m_paint_steel_green", name="leaf_rib"))
    out.append(blk(-W / 2 + 0.4, W / 2 - 0.4, -D / 2 + 0.5, D / 2 - 0.5, 0.0, He - 0.2, "nosnow_door_dark", name="inside"))
    out.append(blk(-W / 2 - 0.5, W / 2 + 0.5, -D / 2 - 0.6, -D / 2 - 0.45, -0.02, 0.06, "m_paint_steel", name="door_track"))
    anchors = {"door": (0.0, -D / 2, 0.0), "aircraft_in": (0.0, 0.0, 0.1)}
    return out, {}, anchors, [3, 3], "Barrel-vault hangar of the 1930s: a corrugated steel vault on brick side walls with buttresses and steel windows, a glazed fanlight over steel sliding doors, the middle bay open"


# ================================================================ 1960s: concrete terminal, concrete tower, steel hangar

def terminal_1960():
    out = []
    W, D, H = 29.6, 10.6, 8.4
    out.append(blk(-W / 2 - 0.2, W / 2 + 0.2, -D / 2 - 0.2, D / 2 + 0.2, -SINK, 0.2, "m_stone_concrete", name="plinth"))
    # ground floor recessed glass, upper floor a curtain between concrete fins, a deep fascia
    out.append(blk(-W / 2 + 0.8, W / 2 - 0.8, -D / 2 + 0.8, D / 2 - 0.8, 0.2, 3.9, "m_stone_concrete", name="core"))
    for (y, f) in ((-D / 2 + 0.8, -1), (D / 2 - 0.8, 1)):
        out += window_band(-W / 2 + 1.0, W / 2 - 1.0, y, 0.3, 3.6, mull=1.5, face=f, frame="m_paint_steel", name="gf_glass", transoms=(2.6,))
    out.append(blk(-W / 2, W / 2, -D / 2, D / 2, 3.9, 4.4, "m_stone_concrete", name="slab1"))
    out.append(blk(-W / 2 + 0.2, W / 2 - 0.2, -D / 2 + 0.2, D / 2 - 0.2, 4.4, 7.2, "m_stone_concrete", name="upper"))
    for (y, f) in ((-D / 2 + 0.2, -1), (D / 2 - 0.2, 1)):
        out += window_band(-W / 2 + 0.6, W / 2 - 0.6, y, 5.35, 7.1, mull=1.0, face=f, frame="m_paint_steel_light", name="uf_glass")
        out.append(blk(-W / 2 + 0.6, W / 2 - 0.6, y + f * 0.02, y + f * 0.07, 4.45, 5.3, "m_paint_steel_blue", name="spandrel"))
        for x in np.arange(-W / 2 + 0.6, W / 2 - 0.5, 3.0):
            out.append(blk(x - 0.12, x + 0.12, y, y + f * 0.6, 3.9, H, "m_stone_concrete", name="fin"))
    out.append(blk(-W / 2 - 0.3, W / 2 + 0.3, -D / 2 - 0.3, D / 2 + 0.3, 7.2, H, "m_stone_concrete", name="fascia"))
    out.append(blk(-W / 2 + 0.3, W / 2 - 0.3, -D / 2 + 0.3, D / 2 - 0.3, H, H + 0.05, "m_roof_gravel", name="roof"))
    # roof: plant room, spectators' deck railing on the airside half
    out.append(blk(-4.0, 4.0, 1.0, 5.0, H, H + 2.4, "m_stone_concrete", name="plant"))
    for x in (-2.5, 0.0, 2.5):
        out.append(blk(x - 0.6, x + 0.6, 1.4, 2.2, H + 2.4, H + 2.9, "m_paint_steel_light", name="vent"))
    rz = H
    out += railing([(-W / 2 + 0.5, 0.0, rz), (-W / 2 + 0.5, -D / 2 + 0.5, rz), (W / 2 - 0.5, -D / 2 + 0.5, rz), (W / 2 - 0.5, 0.0, rz)], h=1.1, post=2.0,
                   name="deck_rail")
    # landside canopy on thin columns
    out.append(blk(-9.0, 9.0, D / 2, D / 2 + 2.6, 3.9, 4.25, "m_stone_concrete", name="canopy"))
    for x in (-8.0, -2.7, 2.7, 8.0):
        out.append(rs.tube([(x, D / 2 + 2.2, -SINK), (x, D / 2 + 2.2, 3.9)], 0.15, slot="m_paint_steel", n=10, name="col"))
    out.append(blk(-6.0, 6.0, D / 2 + 0.31, D / 2 + 0.36, 4.55, 5.5, "m_paint_steel_orange", name="name_panel"))
    # airside: two covered walkways out to the stands at gates
    for x in (-8.0, 8.0):          # gate porches on the airside
        out.append(blk(x - 1.4, x + 1.4, -D / 2 - 1.5, -D / 2, 2.6, 2.8, "m_stone_concrete", name="walk_roof"))
        for dx in (-1.2, 1.2):
            out.append(rs.tube([(x + dx, -D / 2 - 1.3, -SINK), (x + dx, -D / 2 - 1.3, 2.6)], 0.07, slot="m_paint_steel", n=8, name="walk_col"))
    anchors = {"door": (0.0, D / 2 + 0.5, 0.2), "gate_a": (-8.0, -D / 2 - 1.6, 0.0), "gate_b": (8.0, -D / 2 - 1.6, 0.0)}
    return out, {}, anchors, [4, 2], "Concrete terminal of the 1960s: a glazed ground floor under a curtain wall between board-marked concrete fins and a deep fascia, a spectators' deck, a landside canopy, two covered walkways to the gates"


def tower_1960():
    out = []
    s = 2.0
    Hs, cab = 21.0, 21.0
    out.append(blk(-3.0, 3.0, -3.0, 3.0, -SINK, 2.8, "m_stone_concrete", name="base"))
    out.append(blk(-s, s, -s, s, 2.8, Hs, "m_stone_concrete", name="shaft"))
    for z in np.arange(4.0, Hs - 1.0, 3.2):
        out += window_band(-0.5, 0.5, -s, z, z + 1.2, mull=1.0, face=-1, frame="m_paint_steel", name="stair_win")
    # octagonal cab: a floor slab, sloped glazing, a roof slab with an overhang, a catwalk
    out.append(rs.revolve([(0.0, 0.0), (2.95, 0.0), (2.95, 0.35), (0.0, 0.35)], axis="Z", at=(0.0, 0.0, cab), seg=8, slot="m_stone_concrete", name="cab_floor"))
    out.append(rs.revolve([(2.5, 0.35), (2.8, 2.9), (2.73, 2.9), (2.43, 0.35)], axis="Z", at=(0.0, 0.0, cab), seg=8, slot="glass_tower", name="cab_glass"))
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        r0, r1 = 2.52 / math.cos(math.pi / 8), 2.82 / math.cos(math.pi / 8)
        out.append(rs.tube([(r0 * math.cos(a), r0 * math.sin(a), cab + 0.35), (r1 * math.cos(a), r1 * math.sin(a), cab + 2.9)], 0.05, slot="m_paint_steel", n=6,
                           name="cab_mull"))
    out.append(rs.revolve([(0.0, 2.9), (3.18, 2.9), (3.18, 3.3), (0.0, 3.3)], axis="Z", at=(0.0, 0.0, cab), seg=8, slot="m_paint_steel_red", name="cab_roof"))
    ring = [(3.1 * math.cos(2 * math.pi * k / 8 + math.pi / 8) / math.cos(math.pi / 8), 3.1 * math.sin(2 * math.pi * k / 8 + math.pi / 8) / math.cos(math.pi / 8),
             cab + 0.35) for k in range(9)]
    out += railing(ring, h=1.05, post=1.3, name="catwalk_rail")
    out += antenna_mast(1.0, 1.0, cab + 3.3, h=4.0)
    pv = (-1.2, -0.6, cab + 3.3)
    rad = radar("tower_1960_a_radar", pv)
    parts = {"tower_1960_a_radar": ([rad], pv, {"kind": "rotor", "axis": [0, 0, 1], "rpm_hint": 12, "note": "surveillance radar antenna, turns about Z"})}
    anchors = {"cab": (0.0, 0.0, cab + 1.6), "beacon": (1.0, 1.0, cab + 7.3), "door": (0.0, 3.0, 0.0)}
    return out, parts, anchors, [1, 1], "Concrete control tower of the 1960s: a board-marked shaft with stair windows, an octagonal cab with sloped glazing, a catwalk, a mast and a turning radar"


def hangar_1960():
    out = []
    W, D, H = 26.0, 28.6, 14.0
    out.append(blk(-W / 2, W / 2, -D / 2, D / 2, -SINK, 0.1, "m_stone_concrete", name="floor"))
    for f in (-1, 1):
        out += corrugated_wall_x(f * W / 2, -D / 2, D / 2, 0.0, H - 2.0, face=f, name="side")
        for y in np.arange(-D / 2, D / 2 + 0.1, 6.0):
            out.append(blk(f * W / 2, f * (W / 2 + 0.3), y - 0.2, y + 0.2, 0.0, H - 2.0, "m_paint_steel", name="column"))
        out += window_band_x(f * W / 2, -D / 2 + 2.0, D / 2 - 2.0, H - 4.6, H - 3.0, mull=1.5, face=f, frame="m_paint_steel", name="clerestory")
    out.append(blk(-W / 2, W / 2, D / 2 - 0.05, D / 2, 0.0, H - 2.0, "m_iron_corrugated", name="back"))
    out.append(blk(-W / 2 - 0.5, W / 2 + 0.5, -D / 2 - 0.6, D / 2 + 0.5, H - 2.0, H - 1.6, "m_paint_steel_red", name="eaves"))
    out.append(prism([(-W / 2 - 0.5, H - 1.6), (W / 2 + 0.5, H - 1.6), (W / 2 + 0.5, H - 1.35), (0.0, H), (-W / 2 - 0.5, H - 1.35)], -D / 2 - 0.6, D / 2 + 0.5,
                     "m_paint_steel_oxide", name="roof"))
    # door: a deep lattice girder over the opening, six leaves, two pushed aside
    out.append(blk(-W / 2, W / 2, -D / 2 - 0.4, -D / 2 + 0.4, H - 4.6, H - 2.0, "m_paint_steel", name="girder_web"))
    for k in range(16):
        x = -W / 2 + 1.0 + k * (W - 2.0) / 15
        out.append(blk(x - 0.08, x + 0.08, -D / 2 - 0.45, -D / 2 - 0.4, H - 4.5, H - 2.1, "m_paint_steel_light", name="girder_post"))
    lw = W / 6
    for k in range(6):
        if k in (2, 3):
            continue
        x0 = -W / 2 + k * lw
        out.append(blk(x0 + 0.04, x0 + lw - 0.04, -D / 2 - 0.7, -D / 2 - 0.5, 0.05, H - 4.6, "m_paint_steel_blue", name="leaf"))
        out += window_band(x0 + 0.6, x0 + lw - 0.6, -D / 2 - 0.7, 5.5, 6.8, mull=1.0, face=-1, frame="m_paint_steel", name="leaf_win")
    out.append(blk(-W / 2 + 0.4, W / 2 - 0.4, -D / 2 + 0.6, D / 2 - 0.5, 0.0, H - 2.4, "nosnow_door_dark", name="inside"))
    out.append(blk(-W / 2 - 2.4, -W / 2, -6.0, 6.0, -SINK, 4.0, "m_stone_concrete", name="workshops"))
    out += window_band_x(-W / 2 - 2.4, -5.0, 5.0, 1.2, 3.0, mull=1.2, face=-1, frame="m_paint_steel", name="ws_win")
    anchors = {"door": (0.0, -D / 2, 0.0), "aircraft_in": (0.0, 0.0, 0.1)}
    return out, {}, anchors, [4, 4], "Steel jet hangar of the 1960s: corrugated cladding on a steel frame with clerestory glazing, a lattice girder over a 30 m door of six leaves (the middle two open), a concrete workshop wing"


# ================================================================ 1990s on: glass terminal with jet bridges, slender tower, big hangar

def terminal_2000():
    out = []
    W, D, H = 41.0, 15.6, 12.0
    out.append(blk(-W / 2 - 0.3, W / 2 + 0.3, -D / 2 - 0.3, D / 2 + 0.3, -SINK, 0.3, "m_stone_concrete_white", name="plinth"))
    out.append(blk(-W / 2 + 0.5, W / 2 - 0.5, -D / 2 + 0.5, D / 2 - 0.5, 0.3, H - 0.6, "nosnow_door_dark", name="inside"))
    for (y, f) in ((-D / 2 + 0.5, -1), (D / 2 - 0.5, 1)):
        out += window_band(-W / 2 + 0.5, W / 2 - 0.5, y, 0.35, H - 0.7, mull=1.6, face=f, frame="m_paint_steel_light", name="curtain", transoms=(4.5, 8.0), mw=0.08)
    for f in (-1, 1):
        out += window_band_x(f * (W / 2 - 0.5), -D / 2 + 0.5, D / 2 - 0.5, 0.35, H - 0.7, mull=1.6, face=f, frame="m_paint_steel_light", name="curtain_end")
    out.append(blk(-W / 2 + 0.6, W / 2 - 0.6, -D / 2 + 0.6, D / 2 - 0.6, 4.4, 4.7, "m_stone_concrete_white", name="mezz"))
    # the wave roof: a thin curved slab overhanging 3 m, on tree-like tapered columns
    nx = 24
    prof_top, prof_bot = [], []
    for k in range(nx + 1):
        x = -W / 2 - 1.8 + (W + 3.6) * k / nx
        z = H + 1.2 * math.sin(math.pi * k / nx * 2.0 - math.pi / 2) * 0.5 + 0.6
        prof_top.append((x, z + 0.55))
        prof_bot.append((x, z))
    out.append(prism(prof_bot + prof_top[::-1], -D / 2 - 2.4, D / 2 + 2.2, "m_paint_steel_zinc", name="roof", axis="Y"))
    for x in np.linspace(-W / 2 + 2.0, W / 2 - 2.0, 7):
        for y in (-D / 2 - 1.6, D / 2 + 1.5):
            out.append(rs.revolve([(0.0, 0.0), (0.28, 0.0), (0.2, H - 0.5), (0.35, H), (0.0, H)], axis="Z", at=(float(x), y, 0.3), seg=12, slot="m_paint_steel_light",
                                  name="column"))
    # landside forecourt canopy and the entrance doors
    out.append(blk(-12.0, 12.0, D / 2 - 0.4, D / 2 - 0.35, 0.35, 3.2, "nosnow_door_dark", name="doors"))
    # airside: two gate rotundas at the end of fixed links; the movable bridges are parts
    parts = {}
    anchors = {"door": (0.0, D / 2 + 1.0, 0.3)}
    for i, x in enumerate((-12.0, 12.0)):
        pier = []
        y0 = -D / 2 - 0.3
        pier.append(blk(x - 1.4, x + 1.4, y0 - 8.0, y0, 4.2, 7.0, "m_paint_steel_light", name="link"))
        pier += window_band_x(x + 1.4, y0 - 7.8, y0 - 0.2, 4.6, 6.6, mull=1.2, face=1, frame="m_paint_steel_light", name="link_win")
        pier += window_band_x(x - 1.4, y0 - 7.8, y0 - 0.2, 4.6, 6.6, mull=1.2, face=-1, frame="m_paint_steel_light", name="link_win")
        for y in (y0 - 4.0, y0 - 7.4):
            pier.append(rs.tube([(x, y, -SINK), (x, y, 4.2)], 0.25, slot="m_stone_concrete_white", n=12, name="link_col"))
        rot = (x, y0 - 9.6)
        pier.append(rs.revolve([(0.0, 0.0), (2.0, 0.0), (2.0, 3.2), (0.0, 3.2)], axis="Z", at=(rot[0], rot[1], 4.0), seg=20, slot="m_paint_steel_light", name="rotunda"))
        pier.append(rs.tube([(rot[0], rot[1], -SINK), (rot[0], rot[1], 4.0)], 0.45, slot="m_stone_concrete_white", n=14, name="rotunda_col"))
        # the bridge: an outer tunnel that swings and tilts at the rotunda, and the cab with the inner tunnel that slides out of it
        LO, LI, LC = 9.0, 9.4, 2.6               # outer tunnel, inner tunnel, cab lengths
        y_o = rot[1] - 1.8                       # the outer tunnel starts at the rotunda's face
        b = [blk(rot[0] - 1.4, rot[0] + 1.4, y_o - LO, y_o, 4.3, 7.0, "m_paint_steel_light", name="tunnel")]
        b += window_band_x(rot[0] + 1.4, y_o - LO + 0.4, y_o - 0.4, 5.2, 6.3, mull=2.0, face=1, frame="m_paint_steel", name="tunnel_win")
        b += window_band_x(rot[0] - 1.4, y_o - LO + 0.4, y_o - 0.4, 5.2, 6.3, mull=2.0, face=-1, frame="m_paint_steel", name="tunnel_win")
        for yy in np.arange(y_o - LO + 0.2, y_o, 1.5):
            b.append(blk(rot[0] - 1.44, rot[0] + 1.44, yy - 0.05, yy + 0.05, 4.26, 7.04, "m_paint_steel", ch=0.01, name="rib"))
        b.append(blk(rot[0] - 1.5, rot[0] + 1.5, y_o - LO - 0.12, y_o - LO, 4.2, 7.1, "m_paint_steel", ch=0.01, name="mouth"))
        # cab part, built retracted: the inner tunnel inside the outer one, the cab and its bellows beyond, the drive column under it
        c = []
        y_c = y_o - LO - 0.15                    # the cab's back face when retracted
        c.append(blk(rot[0] - 1.25, rot[0] + 1.25, y_c, y_c + LI, 4.4, 6.85, "m_paint_steel_light", name="inner"))
        c.append(blk(rot[0] - 1.65, rot[0] + 1.65, y_c - LC, y_c, 4.15, 7.15, "m_paint_steel", ch=0.04, name="cab"))
        c += window_band(rot[0] - 1.3, rot[0] + 1.3, y_c - LC, 5.3, 6.6, mull=0.9, face=-1, frame="m_paint_steel", name="cab_win")
        c.append(blk(rot[0] - 1.35, rot[0] + 1.35, y_c - LC - 0.55, y_c - LC, 4.35, 6.95, "nosnow_door_dark", ch=0.06, name="bellows"))
        c.append(blk(rot[0] - 1.45, rot[0] + 1.45, y_c - LC - 0.62, y_c - LC - 0.55, 4.25, 4.4, "nosnow_black_rubber", name="bumper"))
        ly = y_c + 1.2
        for dx in (-0.8, 0.8):
            c.append(rs.tube([(rot[0] + dx, ly, 0.75), (rot[0] + dx, ly, 4.4)], 0.13, slot="m_paint_steel", n=8, name="leg"))
        c.append(blk(rot[0] - 1.3, rot[0] + 1.3, ly - 0.5, ly + 0.5, 0.45, 0.75, "m_paint_steel", name="axle_beam"))
        for dx in (-1.0, 1.0):
            c += K.wheel((rot[0] + dx, ly, 0.45), 0.45, 0.3, name="bridge_wheel")
        reach0 = rot[1] - (y_c - LC - 0.62)       # rotunda pivot to the bumper, retracted
        pid = "terminal_2000_a_pier"
        ppv = (x, y0, 0.0)
        if i == 0:
            parts[pid] = (pier, ppv, {"kind": "fixed", "note": "glazed link and gate rotunda on columns: reaches 12 m over the apron from the airside "
                                                               "face; drawn wherever listed, never moves"})
        else:
            for o in pier:
                shapes.remove(o)
            parts[f"{pid}#{i}"] = ([], ppv, {"kind": "fixed", "mesh": pid})
        mid, cid = "terminal_2000_a_bridge", "terminal_2000_a_bridge_cab"
        pv = (rot[0], rot[1], 4.3)
        cpv = (rot[0], y_c - LC - 0.62, 4.3)      # the cab part's pivot: the bumper's foot, centre
        cab_entry = {"mesh": cid, "kind": "jet_bridge_cab", "at": [0.0, round(cpv[1] - pv[1], 4), 0.0], "slide_axis": [0, -1, 0],
                     "slide_m": [0.0, 8.0], "yaw_deg": [0.0, 0.0],
                     "note": "nested in the bridge: slides along the bridge's own -Y by 0..8 m (the inner tunnel stays inside the outer one); the bumper "
                             "at its pivot meets the door sill"}
        e = {"kind": "jet_bridge", "axis": [0, 0, 1], "rest_deg": 0.0, "yaw_deg": [-70.0, 70.0], "pitch_axis": [1, 0, 0], "pitch_deg": [-12.0, 4.0],
             "reach_m": [round(reach0, 2), round(reach0 + 8.0, 2)], "floor_z": 4.3,
             "note": "swings about Z and tilts about its own X at the rotunda; its cab (nested part) telescopes out to reach a door. To dock: yaw so the bridge "
                     "points at the door, pitch = atan2(sill - 4.3, horizontal distance), slide = distance - reach_m[0] (0..8)"}
        if i == 0:
            e["parts"] = [cab_entry]
            parts[mid] = (b, pv, e)
            parts[cid] = (c, cpv, {"kind": "jet_bridge_cab", "nested_in": mid, "note": "the bridge's cab and inner tunnel"})
        else:
            for o in b + c:
                shapes.remove(o)
            e2 = dict(e)
            e2["mesh"] = mid
            e2["parts"] = [cab_entry]
            parts[f"{mid}#{i}"] = ([], pv, e2)
        anchors[f"gate_{'ab'[i]}"] = (rot[0], cpv[1], 4.3)
    return out, parts, anchors, [6, 3], ("Glass terminal of the 1990s on: a tall curtain wall under a wave roof on tapered columns, a mezzanine inside, two glazed links "
                                         "to gate rotundas with swinging jet bridges (parts)")


def tower_2000():
    out = []
    Hs, cab = 38.0, 38.0
    out.append(blk(-3.4, 3.4, -3.4, 3.4, -SINK, 4.0, "m_stone_concrete_white", name="base"))
    out.append(rs.revolve([(0.0, 0.0), (2.4, 0.0), (1.9, Hs * 0.6), (1.75, Hs), (0.0, Hs)], axis="Z", at=(0.0, 0.0, 0.0), seg=28, slot="m_stone_concrete_white",
                          name="shaft"))
    out.append(rs.revolve([(1.95, 6.0), (2.05, 6.0), (1.82, Hs - 1.0), (1.72, Hs - 1.0)], axis="Z", at=(0.0, -0.4, 0.0), seg=28, slot="glass_window", name="stair_glass"))
    # flared cab: underside cone, glass leaning out, a crown
    out.append(rs.revolve([(1.75, -2.0), (3.0, 0.0), (3.0, 0.4), (0.0, 0.4), (0.0, -2.0)], axis="Z", at=(0.0, 0.0, cab), seg=16, slot="m_stone_concrete_white",
                          name="cab_under"))
    out.append(rs.revolve([(2.8, 0.4), (3.3, 3.4), (3.23, 3.4), (2.73, 0.4)], axis="Z", at=(0.0, 0.0, cab), seg=16, slot="glass_tower", name="cab_glass"))
    for k in range(16):
        a = 2 * math.pi * k / 16
        out.append(rs.tube([(2.82 * math.cos(a), 2.82 * math.sin(a), cab + 0.4), (3.32 * math.cos(a), 3.32 * math.sin(a), cab + 3.4)], 0.04, slot="m_paint_steel", n=6,
                           name="cab_mull"))
    out.append(rs.revolve([(0.0, 3.4), (3.42, 3.4), (3.42, 3.75), (2.8, 4.6), (0.0, 4.6)], axis="Z", at=(0.0, 0.0, cab), seg=16, slot="m_paint_steel_red", name="crown"))
    out += antenna_mast(-1.2, 1.2, cab + 4.6, h=6.0)
    out.append(rs.revolve([(0.0, 0.0), (0.9, 0.0), (0.9, 0.2), (0.85, 1.6), (0.0, 1.8)], axis="Z", at=(1.4, -0.5, cab + 4.6), seg=16, slot="m_paint_steel_light",
                          name="radome"))
    out.append(blk(-3.4, -3.3, -1.0, 1.0, 0.0, 2.8, "nosnow_door_dark", name="door"))
    anchors = {"cab": (0.0, 0.0, cab + 1.8), "beacon": (-1.2, 1.2, cab + 10.6), "door": (-3.4, 0.0, 0.0)}
    return out, {}, anchors, [1, 1], "Control tower of the 1990s on: a slender tapered shaft of white concrete with a glazed stair, a flared cab with outward-leaning glass, a crown, a mast and a radome"


def hangar_2000():
    out = []
    W, D, He, Hc = 36.0, 36.0, 14.0, 20.0
    out.append(blk(-W / 2, W / 2, -D / 2, D / 2, -SINK, 0.1, "m_stone_concrete_white", name="floor"))
    for f in (-1, 1):
        out += corrugated_wall_x(f * W / 2, -D / 2, D / 2, 0.0, He, face=f, slot="m_iron_corrugated", name="side")
        out += window_band_x(f * W / 2, -D / 2 + 1.0, D / 2 - 1.0, He - 2.2, He - 0.6, mull=2.0, face=f, frame="m_paint_steel_light", name="strip")
    arch = arch_profile(W + 1.0, He, Hc, n=24)
    k = 0.15
    outer = [(x, z + 0.1) for (x, z) in arch]
    inner = [(x * 0.99, z - 0.05) for (x, z) in arch[::-1]]
    roof = prism(outer + inner, -D / 2 - 1.0, D / 2 + 0.5, "m_paint_steel_zinc", name="roof")
    out.append(roof)
    out.append(prism([(-W / 2, 0.0), (W / 2, 0.0)] + arch_profile(W, He, Hc - 0.2, n=24), D / 2 - 0.1, D / 2, "m_iron_corrugated", name="back"))
    out.append(prism([(-W / 2, He - 1.5), (W / 2, He - 1.5)] + arch_profile(W, He, Hc - 0.2, n=24), -D / 2, -D / 2 + 0.1, "m_paint_steel_light", name="front_head"))
    out.append(blk(-W / 2 + 0.5, W / 2 - 0.5, -D / 2 - 0.05, -D / 2, He - 1.4, He - 0.4, "glass_window", name="head_glass"))
    lw = W / 8
    for kk in range(8):
        if kk in (3, 4):
            continue
        x0 = -W / 2 + kk * lw
        out.append(blk(x0 + 0.04, x0 + lw - 0.04, -D / 2 - 0.6, -D / 2 - 0.4, 0.05, He - 1.5, "m_paint_steel_blue", name="leaf"))
        for z in np.arange(2.0, He - 2.0, 2.4):
            out.append(blk(x0 + 0.1, x0 + lw - 0.1, -D / 2 - 0.63, -D / 2 - 0.6, z, z + 0.05, "m_paint_steel_light", name="leaf_line"))
    out.append(blk(-W / 2 + 0.4, W / 2 - 0.4, -D / 2 + 0.6, D / 2 - 0.5, 0.0, He - 0.5, "nosnow_door_dark", name="inside"))
    out.append(blk(W / 2, W / 2 + 0.4, -8.0, 8.0, -SINK, 9.0, "m_stone_concrete_white", name="annex"))
    anchors = {"door": (0.0, -D / 2, 0.0), "aircraft_in": (0.0, 0.0, 0.1)}
    return out, {}, anchors, [5, 5], "Maintenance hangar of the 1990s on: a shallow steel arch over clad walls with strip glazing, a glazed door head over eight sliding leaves (the middle two open)"


def approach_light():
    """One bar of the approach lighting beyond a runway's end: a frangible mast, a crossbar of five lamps facing -Y (the approach).
    The engine lays one every 30 m out from the threshold and lights them in sequence; anchors light_0..4."""
    out = []
    H = 2.4
    out.append(blk(-0.35, 0.35, -0.35, 0.35, -SINK, 0.12, "m_stone_concrete", name="base"))
    out.append(rs.tube([(0.0, 0.0, 0.12), (0.0, 0.0, H)], 0.05, slot="m_paint_red", n=8, name="mast"))
    for z in (0.7, 1.4):
        out.append(rs.tube([(0.0, -0.02, z), (0.0, 0.02, z + 0.04)], 0.06, slot="m_paint_cream", n=8, name="band"))
    out.append(rs.bar([(-2.1, 0.0, H), (2.1, 0.0, H)], 0.06, 0.12, slot="m_paint_steel", name="crossbar", up=(0, 0, 1)))
    anchors = {}
    for k, x in enumerate((-2.0, -1.0, 0.0, 1.0, 2.0)):
        out.append(rs.revolve([(0.0, -0.12), (0.09, -0.12), (0.11, 0.0), (0.11, 0.08), (0.0, 0.08)], axis="Y", at=(x, -0.06, H + 0.12), seg=12, slot="nosnow_light_body",
                              name="lamp"))
        out.append(rs.revolve([(0.0, -0.135), (0.09, -0.125), (0.09, -0.115), (0.0, -0.115)], axis="Y", at=(x, -0.06, H + 0.12), seg=12, slot="emit_runway_edge",
                              name="lens"))
        anchors[f"light_{k}"] = (x, -0.2, H + 0.12)
    return out, {}, anchors, [1, 1], "Approach light bar: a red-and-white frangible mast with a crossbar of five lamps facing the approach (-Y)"


# ================================================================ detail: the things that make a facade and a roof read as used

def letters(x0, x1, y, z, h, face=-1, seed=1, slot="m_paint_steel_light", depth=0.06, axis="x"):
    """A run of raised block letters on a facade (abstract: no real name), with word gaps. Along X at y (axis "x") or along Y at
    x = y (axis "y")."""
    rng = np.random.default_rng(seed)
    out, a = [], x0
    while a < x1:
        if rng.random() < 0.13 and a > x0:
            a += h * 0.55
            continue
        w = h * rng.uniform(0.42, 0.78)
        if a + w > x1:
            break
        top = z + h * rng.uniform(0.9, 1.0)
        if axis == "x":
            out.append(blk(a, a + w, y, y + face * depth, z, top, slot, ch=0.004, name="letter"))
        else:
            out.append(blk(y, y + face * depth, a, a + w, z, top, slot, ch=0.004, name="letter"))
        a += w + h * 0.14
    return out


def roof_plant(x0, x1, y0, y1, z, seed=1, n=5, slot="m_paint_steel_light"):
    """Air-handling units with their fans, a duct run, vent stacks and a roof hatch, scattered on a flat roof."""
    rng = np.random.default_rng(seed)
    out = []
    placed = []
    for k in range(n * 3):
        if len(placed) >= n:
            break
        w, d, h = rng.uniform(1.2, 2.4), rng.uniform(0.9, 1.4), rng.uniform(0.8, 1.3)
        x = rng.uniform(x0 + w / 2, x1 - w / 2)
        y = rng.uniform(y0 + d / 2, y1 - d / 2)
        if any(abs(x - px) < (w + pw) / 2 + 0.6 and abs(y - py) < (d + pd) / 2 + 0.6 for px, py, pw, pd in placed):
            continue
        placed.append((x, y, w, d))
        out.append(blk(x - w / 2, x + w / 2, y - d / 2, y + d / 2, z, z + h, slot, ch=0.03, name="ahu"))
        out.append(blk(x - w / 2 - 0.08, x + w / 2 + 0.08, y - d / 2 - 0.08, y + d / 2 + 0.08, z, z + 0.15, "m_paint_steel", ch=0.01, name="ahu_frame"))
        nf = max(1, int(w / 0.8))
        for i in range(nf):
            fx = x - w / 2 + (i + 0.5) * w / nf
            out.append(rs.revolve([(0.0, 0.0), (0.3, 0.0), (0.3, 0.06), (0.0, 0.04)], axis="Z", at=(fx, y, z + h), seg=14, slot="nosnow_air_intake", name="fan"))
        if rng.random() < 0.6:
            out.append(rs.bar([(x + w / 2, y, z + h * 0.5), (x + w / 2 + rng.uniform(1.5, 3.5), y, z + h * 0.5)], 0.4, 0.35, slot=slot, name="duct", up=(0, 0, 1)))
    for k in range(n):
        vx, vy = rng.uniform(x0, x1), rng.uniform(y0, y1)
        out.append(rs.tube([(vx, vy, z), (vx, vy, z + rng.uniform(0.6, 1.2))], rng.uniform(0.06, 0.14), slot="m_paint_steel", n=8, name="vent"))
    hx, hy = rng.uniform(x0 + 1, x1 - 1), rng.uniform(y0 + 1, y1 - 1)
    out.append(blk(hx - 0.5, hx + 0.5, hy - 0.5, hy + 0.5, z, z + 0.45, "m_paint_steel", ch=0.02, name="hatch"))
    return out


def downpipe(x, y, z_top, out_dir=(0.0, -1.0), r=0.05, slot="m_paint_steel", name="downpipe"):
    """A rainwater pipe from the eaves to a shoe above the ground, held off the wall by brackets."""
    ox, oy = out_dir
    p_top = (x + ox * 0.12, y + oy * 0.12, z_top)
    obs = [rs.tube([(x + ox * 0.35, y + oy * 0.35, z_top + 0.05), p_top, (x + ox * 0.12, y + oy * 0.12, 0.35), (x + ox * 0.25, y + oy * 0.25, 0.12)], r,
                   slot=slot, n=8, name=name, fillet=0.08)]
    for z in np.arange(1.2, z_top - 0.3, 2.0):
        obs.append(rs.tube([(x, y, z), (x + ox * 0.12, y + oy * 0.12, z)], 0.015, slot=slot, n=5, name=name + "_bracket"))
    return obs


def roof_lights(W, D, H, rise, n=5, skip=0.6):
    """Glazed strips on both slopes of a low gable roof running along Y (ridge at x = 0, eaves at +/- W/2 lower by `rise`)."""
    obs = []
    for f in (-1, 1):
        for k in range(n):
            y0 = -D / 2 + 2.0 + k * (D - 4.0) / n
            y1 = y0 + (D - 4.0) / n - skip * 3
            xa, xb = f * W * 0.17, f * W * 0.25
            za, zb = H - rise * abs(xa) / (W / 2), H - rise * abs(xb) / (W / 2)
            v = [(xa, y0, za + 0.04), (xb, y0, zb + 0.04), (xb, y1, zb + 0.04), (xa, y1, za + 0.04)]
            obs.append(rs.mesh("rooflight", v, [(0, 1, 2, 3)] if f > 0 else [(3, 2, 1, 0)], "glass_window", part="rooflights", smooth=False))
    return obs


def personnel_door(x, y, face, w=1.0, h=2.2, slot="m_paint_steel", name="pdoor", axis="y"):
    """A steel personnel door with a small canopy and a lamp above it, on a wall at y facing face (axis "y"), or at x (axis "x")."""
    obs = []
    if axis == "y":
        obs.append(blk(x - w / 2, x + w / 2, y, y + face * 0.05, 0.0, h, slot, ch=0.01, name=name))
        obs.append(blk(x - w / 2 - 0.3, x + w / 2 + 0.3, y, y + face * 0.9, h + 0.25, h + 0.33, "m_paint_steel_light", ch=0.01, name=name + "_canopy"))
        obs.append(blk(x - 0.12, x + 0.12, y + face * 0.05, y + face * 0.2, h + 0.5, h + 0.7, "emit_lamp", ch=0.01, name=name + "_lamp"))
    else:
        obs.append(blk(x, x + face * 0.05, y - w / 2, y + w / 2, 0.0, h, slot, ch=0.01, name=name))
        obs.append(blk(x, x + face * 0.9, y - w / 2 - 0.3, y + w / 2 + 0.3, h + 0.25, h + 0.33, "m_paint_steel_light", ch=0.01, name=name + "_canopy"))
        obs.append(blk(x + face * 0.05, x + face * 0.2, y - 0.12, y + 0.12, h + 0.5, h + 0.7, "emit_lamp", ch=0.01, name=name + "_lamp"))
    return obs


def flood_lamps(x0, x1, y, z, n, face=-1):
    """Floodlights over a hangar door: short arms with a lamp box tilted down."""
    obs = []
    for x in np.linspace(x0, x1, n):
        obs.append(rs.tube([(float(x), y, z), (float(x), y + face * 0.6, z + 0.1)], 0.03, slot="m_paint_steel", n=6, name="lamp_arm"))
        obs.append(blk(float(x) - 0.25, float(x) + 0.25, y + face * 0.5, y + face * 0.8, z - 0.15, z + 0.1, "m_paint_steel", ch=0.02, name="lamp_box"))
        obs.append(blk(float(x) - 0.22, float(x) + 0.22, y + face * 0.5, y + face * 0.78, z - 0.17, z - 0.15, "emit_lamp", ch=0.005, name="lamp_lens"))
    return obs


def fire_point(x, y, face=-1, axis="y"):
    """A red fire-hose cabinet and an extinguisher on a stand by a wall."""
    obs = []
    if axis == "y":
        obs.append(blk(x - 0.4, x + 0.4, y, y + face * 0.3, 0.9, 1.7, "m_paint_red", ch=0.02, name="hose_cab"))
        obs.append(rs.revolve([(0.0, 0.0), (0.09, 0.0), (0.09, 0.55), (0.04, 0.65), (0.0, 0.65)], axis="Z", at=(x + 0.8, y + face * 0.3, 0.0), seg=10,
                              slot="m_paint_red", name="extinguisher"))
    else:
        obs.append(blk(x, x + face * 0.3, y - 0.4, y + 0.4, 0.9, 1.7, "m_paint_red", ch=0.02, name="hose_cab"))
        obs.append(rs.revolve([(0.0, 0.0), (0.09, 0.0), (0.09, 0.55), (0.04, 0.65), (0.0, 0.65)], axis="Z", at=(x + face * 0.3, y + 0.8, 0.0), seg=10,
                              slot="m_paint_red", name="extinguisher"))
    return obs


def detail_terminal_1960(out, anchors):
    W, D, H = 29.6, 10.6, 8.4
    for (y, f) in ((-D / 2 + 0.8, -1), (D / 2 - 0.8, 1)):     # doors and a lit interior strip behind the ground-floor glass
        for x in (-8.0, 8.0, 0.0):
            out.append(blk(x - 0.9, x + 0.9, y + f * 0.07, y + f * 0.09, 0.25, 2.5, "m_paint_steel", ch=0.004, name="door_frame"))
        out.append(blk(-W / 2 + 1.2, W / 2 - 1.2, y - f * 0.4, y - f * 0.38, 2.8, 3.2, "m_plaster_white", ch=0.004, name="ceiling_strip"))
    for x in np.arange(-W / 2 + 2.0, W / 2 - 1.0, 4.0):            # planters along the landside
        out.append(blk(x - 0.6, x + 0.6, D / 2 + 2.35, D / 2 + 2.85, -SINK, 0.5, "m_stone_concrete", ch=0.03, name="planter"))
    for (y, f) in ((-D / 2 - 0.3, -1), (D / 2 + 0.3, 1)):                   # spandrel band under the curtain, the name on the fascia
        out.append(blk(-W / 2 + 0.6, W / 2 - 0.6, y + f * 0.0, y - f * 0.05, 4.42, 4.75, "m_paint_steel", ch=0.004, name="spandrel"))
    out += letters(-6.0, 6.0, D / 2 + 0.3, 7.45, 0.6, face=1, seed=3)
    out += letters(-9.0, 2.0, -D / 2 - 0.3, 7.45, 0.6, face=-1, seed=7)
    out += roof_plant(-W / 2 + 1.0, W / 2 - 1.0, 0.6, D / 2 - 0.8, H + 0.05, seed=11, n=5)
    for x in (-W / 2 + 0.6, -W / 2 + 9.6, W / 2 - 9.6, W / 2 - 0.6):
        out += downpipe(x, D / 2 + 0.3, H - 0.1, (0.0, 1.0))
    for x in (-W / 2 + 1.0, W / 2 - 1.0):                                  # benches on the spectators' deck
        out.append(blk(x - 0.9, x + 0.9, -D / 2 + 1.2, -D / 2 + 1.6, H + 0.42, H + 0.48, "m_timber_board", name="bench"))
    out.append(blk(-1.2, 1.2, -D / 2 - 0.31, -D / 2 - 0.36, 4.9, 5.6, "m_paint_steel", name="clock_board"))
    out.append(rs.revolve([(0.0, 0.0), (0.3, 0.0), (0.3, 0.06), (0.0, 0.06)], axis="Y", at=(0.0, -D / 2 - 0.42, 5.25), seg=20, slot="m_paint_cream", name="clock"))
    return out


def roof_seams(profile, y0, y1, pitch=1.2, lift=0.03, slot="m_paint_steel_light", glass=(), name="seam"):
    """Standing seams across a curved roof: a thin rib following the roof's top profile [(x, z)] at every `pitch` along Y, and
    glazed strips (y_a, y_b) laid on the curve."""
    obs = []
    for y in np.arange(y0 + pitch / 2, y1, pitch):
        obs.append(rs.tube([(x, float(y), z + lift) for (x, z) in profile], 0.022, slot=slot, n=5, name=name))
    for (ya, yb) in glass:
        verts, faces = [], []
        for i, (x, z) in enumerate(profile[2:-2]):
            verts += [(x, ya, z + 0.035), (x, yb, z + 0.035)]
        for i in range(len(verts) // 2 - 1):
            faces.append((2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1))
        obs.append(rs.mesh("roof_glass", verts, faces, "glass_window", part="rooflights", smooth=False))
    return obs


def detail_terminal_2000(out, anchors):
    W, D, H = 41.0, 15.6, 12.0
    nx = 24
    top = []
    for k in range(nx + 1):
        x = -W / 2 - 1.8 + (W + 3.6) * k / nx
        z = H + 1.2 * math.sin(math.pi * k / nx * 2.0 - math.pi / 2) * 0.5 + 0.6 + 0.55
        top.append((x, z))
    out += roof_seams(top, -D / 2 - 2.4, D / 2 + 2.2, pitch=1.3, glass=((-2.6, -1.2), (2.4, 3.8)))
    for x in np.arange(-W / 2 + 1.3, W / 2 - 1.0, 1.6):                    # brise-soleil fins on the airside curtain
        out.append(blk(x - 0.03, x + 0.03, -D / 2 + 0.5, -D / 2 - 0.25, 4.7, H - 0.8, "m_paint_steel_light", ch=0.004, name="fin"))
    out += letters(-10.0, 10.0, D / 2 - 0.45, H - 2.1, 1.1, face=1, seed=21, slot="m_paint_steel")
    out += letters(-16.0, -2.0, -D / 2 + 0.45, H - 2.0, 0.9, face=-1, seed=23, slot="m_paint_steel")
    out.append(blk(-12.5, 12.5, D / 2 + 0.2, D / 2 + 2.0, 3.6, 3.85, "m_paint_steel_light", name="door_canopy"))
    for x in (-12.0, -4.0, 4.0, 12.0):
        out.append(rs.tube([(x, D / 2 + 1.8, 0.3), (x, D / 2 + 1.8, 3.6)], 0.1, slot="m_paint_steel_light", n=10, name="canopy_col"))
    for x in np.arange(-W / 2 + 1.0, W / 2, 1.8):                          # bollards along the kerb
        out.append(rs.revolve([(0.0, 0.0), (0.1, 0.0), (0.1, 0.8), (0.0, 0.86)], axis="Z", at=(float(x), D / 2 + 2.6, 0.0), seg=10, slot="m_paint_steel",
                              name="bollard"))
    return out


def detail_tower_1960(out, anchors):
    cab = 21.0
    for z in np.arange(5.9, cab - 0.5, 3.2):                     # cast floor bands round the shaft
        out.append(blk(-2.08, 2.08, -2.08, 2.08, z, z + 0.22, "m_stone_concrete", ch=0.01, name="band"))
    for (y, f) in ((-3.0, -1), (3.0, 1)):                       # the base block's windows
        out += window_band(-2.6, -0.9, y, 0.9, 2.2, mull=0.6, face=f, frame="m_paint_steel", name="base_win")
        out += window_band(0.9, 2.6, y, 0.9, 2.2, mull=0.6, face=f, frame="m_paint_steel", name="base_win")
    for x, f in ((-3.0, -1), (3.0, 1)):
        out += window_band_x(x, -2.4, 2.4, 0.9, 2.2, mull=0.8, face=f, frame="m_paint_steel", name="base_win")
    out.append(blk(-3.15, 3.15, -3.15, 3.15, 2.8, 2.98, "m_stone_concrete", ch=0.01, name="base_coping"))
    out.append(blk(-2.6, 2.6, -2.6, 2.6, cab - 1.6, cab, "m_stone_concrete", ch=0.02, name="equipment_floor"))
    out += window_band(-1.8, 1.8, -2.6, cab - 1.3, cab - 0.4, mull=0.6, face=-1, frame="m_paint_steel", name="eq_win")
    out.append(blk(-0.9, 0.9, 2.0, 3.0, -SINK, 2.6, "m_stone_concrete", name="porch"))
    out.append(blk(-0.6, 0.6, 3.0, 3.02, 0.1, 2.2, "m_paint_green", name="door"))
    out.append(blk(-0.8, 0.2, -0.4, 0.6, cab + 3.3, cab + 4.1, "m_paint_steel_light", ch=0.03, name="ahu"))
    out.append(rs.tube([(2.0, 0.0, 2.8), (2.0, 0.0, cab)], 0.04, slot="m_copper", n=6, name="lightning_tape"))
    for z in np.arange(3.6, cab - 0.6, 2.6):
        out.append(blk(2.0, 2.06, -0.5, 0.5, z, z + 0.04, "m_paint_steel", name="cable_tray"))
    return out


def detail_tower_2000(out, anchors):
    out.append(blk(-3.4, -3.3, -1.6, 1.6, 2.9, 3.2, "m_paint_steel_light", name="door_canopy"))
    # the base block glazed on its long sides, a plant level and a balcony ring under the cab, lightning rod and obstruction lights
    for (y, f) in ((-3.4, -1), (3.4, 1)):
        out += window_band(-2.8, 2.8, y, 0.6, 3.4, mull=0.9, face=f, frame="m_paint_steel_light", name="base_glass")
    out.append(blk(-3.48, 3.48, -3.48, 3.48, 4.0, 4.25, "m_stone_concrete_white", ch=0.02, name="base_coping"))
    cab = 38.0
    out.append(rs.revolve([(0.0, cab - 6.0), (2.2, cab - 6.0), (2.2, cab - 3.2), (0.0, cab - 3.2)], axis="Z", seg=24, slot="m_stone_concrete_white", name="plant"))
    for k in range(10):                               # louvre bands round the plant level
        a = 2 * math.pi * k / 10
        out.append(blk(-0.45, 0.45, -0.02, 0.02, cab - 5.6, cab - 3.6, "m_paint_steel", ch=0.004, name="louvre"))
        rs.xf(out[-1], Matrix.Translation((2.22 * math.cos(a), 2.22 * math.sin(a), 0.0)) @ Matrix.Rotation(a + math.pi / 2, 4, "Z"))
    for z in np.arange(6.5, cab - 7.0, 3.6):          # floor lines up the shaft
        r = 2.4 - 0.5 * min(1.0, z / (cab * 0.6)) - 0.15 * max(0.0, (z - cab * 0.6) / (cab * 0.4))
        out.append(rs.revolve([(r - 0.02, z), (r + 0.05, z), (r + 0.05, z + 0.12), (r - 0.02, z + 0.12)], axis="Z", seg=28, slot="m_stone_concrete_white",
                              name="floor_line"))
    ring = [(3.38 * math.cos(2 * math.pi * k / 24), 3.38 * math.sin(2 * math.pi * k / 24), cab + 0.05) for k in range(25)]
    out += railing(ring, h=1.05, post=1.2, slot="m_paint_steel_light", name="cab_rail")
    out.append(rs.revolve([(0.0, cab - 0.25), (3.45, cab - 0.25), (3.45, cab + 0.05), (0.0, cab + 0.05)], axis="Z", seg=24, slot="m_stone_concrete_white",
                          name="balcony"))
    out.append(rs.tube([(-1.2, 1.2, cab + 10.6), (-1.2, 1.2, cab + 12.4)], 0.02, slot="m_copper", n=5, name="rod"))
    for a in (0.0, 2.1, 4.2):
        out.append(rs.revolve([(0.0, 0.0), (0.07, 0.0), (0.07, 0.1), (0.0, 0.14)], axis="Z", at=(3.42 * math.cos(a), 3.42 * math.sin(a), cab + 4.6), seg=8,
                              slot="emit_beacon", name="obstruction"))
    out += letters(-1.4, 1.4, -3.42, 3.3, 0.35, face=-1, seed=31, slot="m_paint_steel")
    return out


def detail_hangar_1960(out, anchors):
    W, D, H = 26.0, 28.6, 14.0
    out += personnel_door(W / 2 + 0.02, 6.0, 1, axis="x")
    out += personnel_door(-6.0, D / 2, 1)
    out += flood_lamps(-W / 2 + 2.0, W / 2 - 2.0, -D / 2 - 0.45, H - 4.8, 5)
    out += fire_point(W / 2 + 0.3, -D / 2 + 2.0, 1, axis="x")
    out += roof_lights(W + 1.0, D, H, 1.35, n=4, skip=0.4)
    out += letters(-7.0, 7.0, -D / 2 - 0.46, H - 3.7, 1.0, face=-1, seed=41, slot="m_paint_cream")
    for f in (-1, 1):
        for y in (-D / 2 + 0.6, D / 2 - 0.6):
            out += downpipe(f * (W / 2 + 0.35), y, H - 2.0, (f * 1.0, 0.0))
    out.append(blk(-W / 2 - 0.05, -W / 2 + 0.02, 7.0, 8.2, 0.0, 2.3, "m_paint_steel", name="side_door"))
    return out


def detail_hangar_2000(out, anchors):
    W, D, He = 36.0, 36.0, 14.0
    out += personnel_door(-W / 2 - 0.02, 4.0, -1, axis="x")
    out += personnel_door(-W / 2 - 0.02, -6.0, -1, w=3.0, h=3.2, axis="x")
    out += flood_lamps(-W / 2 + 2.0, W / 2 - 2.0, -D / 2 - 0.12, He - 1.7, 6)
    out += fire_point(-W / 2 - 0.02, -D / 2 + 2.0, -1, axis="x")
    arch = [(x, z + 0.1) for (x, z) in arch_profile(W + 1.0, He, 20.0, n=24)]
    for x0 in np.linspace(-W / 2, W / 2, 13)[1:-1]:          # seams run down the arch, so lay them along Y at each x
        z = He + (20.0 - He) * math.sqrt(max(0.0, 1.0 - (x0 / ((W + 1.0) / 2)) ** 2)) + 0.13
        out.append(rs.tube([(float(x0), -D / 2 - 1.0, z), (float(x0), D / 2 + 0.5, z)], 0.025, slot="m_paint_steel_light", n=5, name="seam"))
    for (xa, xb) in ((-9.0, -6.5), (6.5, 9.0)):
        za = He + (20.0 - He) * math.sqrt(1.0 - (xa / ((W + 1.0) / 2)) ** 2) + 0.15
        zb = He + (20.0 - He) * math.sqrt(1.0 - (xb / ((W + 1.0) / 2)) ** 2) + 0.15
        v = [(xa, -D / 2 + 2.0, za), (xb, -D / 2 + 2.0, zb), (xb, D / 2 - 2.0, zb), (xa, D / 2 - 2.0, za)]
        out.append(rs.mesh("rooflight", v, [(0, 1, 2, 3)] if xa < 0 else [(0, 1, 2, 3)], "glass_window", part="rooflights", smooth=False))
    out += letters(-9.0, 9.0, -D / 2 - 0.08, He - 3.2, 1.4, face=-1, seed=51, slot="m_paint_steel")
    for y in np.linspace(-D / 2 + 3.0, D / 2 - 3.0, 6):                    # ridge vents along the crown
        out.append(blk(-0.8, 0.8, y - 0.6, y + 0.6, 20.0, 20.7, "m_paint_steel", ch=0.03, name="ridge_vent"))
    for f in (-1, 1):
        for y in (-D / 2 + 0.5, 0.0, D / 2 - 0.5):
            out += downpipe(f * W / 2, y, He, (f * 1.0, 0.0), r=0.07)
    return out


def detail_hangar_1930(out, anchors):
    W, D, He = 21.0, 20.0, 6.0
    out += personnel_door(-1.5, D / 2, 1)
    out += flood_lamps(-W / 2 + 2.0, W / 2 - 2.0, -D / 2 - 0.1, He - 0.9, 4, face=-1)
    out += fire_point(3.0, D / 2, 1)
    out += letters(-5.0, 5.0, -D / 2 - 0.12, He - 0.65, 0.5, face=-1, seed=61, slot="m_paint_cream")
    for f in (-1, 1):
        for y in (-D / 2 + 0.2, D / 2 - 0.2):
            out += downpipe(f * (W / 2 + 0.05), y, He - 0.1, (f * 1.0, 0.0))
    return out


def detail_terminal_1930(out, anchors):
    W, D = 21.0, 9.0
    out += letters(-2.6, 2.6, D / 2 + 2.6, 3.32, 0.45, face=1, seed=71, slot="m_paint_steel", depth=0.05)
    out += letters(-W / 2 + 3.5, -W / 2 + 9.0, -D / 2 - 0.13, 3.75, 0.42, face=-1, seed=73, slot="m_paint_steel")
    for x in (-W / 2 + 0.3, W / 2 - 0.3):
        out += downpipe(x, D / 2 + 0.05, 7.0, (0.0, 1.0))
    return out


def detail_hangar_1920(out, anchors):
    W, D, He = 14.2, 10.8, 4.4
    out.append(blk(-2.6, 2.6, -D / 2 - 0.02, -D / 2 - 0.07, He + 0.5, He + 1.4, "m_paint_cream", name="sign_board"))
    out += letters(-2.3, 2.3, -D / 2 - 0.07, He + 0.7, 0.5, face=-1, seed=81, slot="m_paint_green", depth=0.02)
    return out


DETAILS = {"terminal_1960_a": detail_terminal_1960, "terminal_2000_a": detail_terminal_2000, "tower_1960_a": detail_tower_1960, "tower_2000_a": detail_tower_2000,
           "hangar_1960_a": detail_hangar_1960, "hangar_2000_a": detail_hangar_2000, "hangar_1930_a": detail_hangar_1930, "terminal_1930_a": detail_terminal_1930,
           "hangar_1920_a": detail_hangar_1920}


BUILDINGS = {
    "airport_shed_1920_a": shed_1920, "airport_windsock_a": windsock, "hangar_1920_a": hangar_1920,
    "terminal_1930_a": terminal_1930, "hangar_1930_a": hangar_1930,
    "terminal_1960_a": terminal_1960, "tower_1960_a": tower_1960, "hangar_1960_a": hangar_1960,
    "terminal_2000_a": terminal_2000, "tower_2000_a": tower_2000, "hangar_2000_a": hangar_2000,
    "airport_approach_light_a": approach_light,
}
ERA = {"airport_shed_1920_a": 1919, "airport_windsock_a": 1919, "hangar_1920_a": 1919, "terminal_1930_a": 1932, "hangar_1930_a": 1932, "terminal_1960_a": 1958,
       "tower_1960_a": 1958, "hangar_1960_a": 1958, "terminal_2000_a": 1990, "tower_2000_a": 1990, "hangar_2000_a": 1990,
       "airport_approach_light_a": 1950}


def make(bid):
    """Builds a building's pieces and moves everything so its footprint's bounding box is centred on the origin."""
    out, parts, anchors, tiles, notes = BUILDINGS[bid]()
    if bid in DETAILS:
        out = DETAILS[bid](list(out), anchors)
    out = [o for o in out if o is not None]
    lo, hi = shapes.bounds(out)
    c = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, 0.0))
    if c.length > 0.02:
        M = Matrix.Translation(-c)
        for o in out:
            rs.xf(o, M)
        for mid, (pobjs, pv, e) in list(parts.items()):
            for o in pobjs:
                rs.xf(o, M)
            parts[mid] = (pobjs, tuple(Vector(pv) - c), e)
        anchors = {k: tuple(Vector(v) - c) for k, v in anchors.items()}
    return out, parts, anchors, tiles, notes


def build(bid):
    K.init()
    out, parts, anchors, tiles, notes = make(bid)
    body = rs.join([o for o in out if o is not None], bid, "building")
    pobs = {}
    for mid, (objs, pv, e) in parts.items():
        pobs[mid] = (rs.join(objs, mid, e["kind"]) if objs else None, Vector(pv), e)
    return body, pobs, anchors, tiles, notes


def export(bid, body, pobs, anchors, tiles, notes, a):
    from ttd import wb
    import ac_export
    surf = ac_export.install_surfaces()
    surf.SURFACES.update(SURFACES)
    entries = []
    for mid, (ob, pv, e) in pobs.items():
        src = e.get("mesh", mid)
        if not e.get("nested_in"):
            ent = {"mesh": src, "kind": e["kind"], "at": [round(v, 4) for v in pv]}
            ent.update({k: v for k, v in e.items() if k not in ("mesh", "kind")})
            entries.append(ent)
        if ob is not None and not a.get("noexport"):
            cp = shapes.duplicate(ob, src + "_x")
            K.at_origin(cp, pv)
            cp.name = src
            wb.export_asset(cp, src, CATEGORY, ground=False, notes=f"moving part of {bid}: {e.get('note', '')}; origin at its pivot",
                            extra={"part_of": bid, "surfaces": surf.table([m.name for m in cp.data.materials if m]), "age": 0.5}, part_kind=e["kind"],
                            wmask_ground_z=None)
            shapes.remove(cp)
    ex = {"era": ERA[bid], "surfaces": surf.table([m.name for m in body.data.materials if m]), "age": 0.5, "airside": "-Y",
          "material_params": {m.name: {"base_color_linear": list(S.MATERIALS[m.name][0]), "roughness": S.MATERIALS[m.name][1], "metallic": S.MATERIALS[m.name][2]}
                              for m in body.data.materials if m and m.name in S.MATERIALS}}
    if not a.get("noexport"):
        wb.export_asset(body, bid, CATEGORY, footprint_tiles=tiles, parts=entries, anchors=anchors, ground=True, notes=notes + ". Airside (apron) at -Y.",
                        extra=ex, strict=False)
    surf.dress(True, False)
    __import__('ac_export').glass_opaque()


def main():
    a = args()
    only = a.get("only")
    ids = only.split(",") if only else list(BUILDINGS)
    for bid in ids:
        body, pobs, anchors, tiles, notes = build(bid)
        print(f"{bid}: {shapes.tri_count(body)} tris, parts {[(m, shapes.tri_count(o)) for m, (o, _, _) in pobs.items() if o]}")
        if a.get("local"):
            from ac_local import local_shot
            local_shot(bid, [body] + [o for o, _, _ in pobs.values() if o], os.environ.get("AC_LOCAL_OUT", "/tmp"), a.get("views", "q").split(","), 6)
            continue
        export(bid, body, pobs, anchors, tiles, notes, a)
        if not a.get("norender"):
            from ttd import wb
            import ac_export
            from weather import preview
            objs = [body] + [o for o, _, _ in pobs.values() if o]
            for o in objs:
                try:
                    preview.apply(o, age=0.55, damp=0.3, soot=0.3, seed=len(bid), category="airport")
                except Exception as e:  # noqa: BLE001
                    print("preview failed:", e)
            ac_export.glass_opaque()
            g = ac_export.meadow_ground() if bid in ("airport_shed_1920_a", "airport_windsock_a", "hangar_1920_a") else ac_export.review_ground(False)
            objs = [body] + [o for o, _, _ in pobs.values() if o]
            lo, hi = shapes.bounds(objs)
            size = max(hi.x - lo.x, hi.y - lo.y, hi.z - lo.z)
            for shot in a.get("shots", "far,near").split(","):
                sh = (max(150.0, size * 4.5), 135.0, 2.0, 40.0) if shot == "far" else (max(50.0, size * 2.4), 85.0, 2.8, 30.0)
                tgt = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, hi.z * 0.4))
                wb.gamecam(objs, wb.out(f"{bid}_{shot}.jpg"), shot=sh, target=tgt, samples=int(a.get("samples", 48)), ground=False)
            shapes.remove(g)


if __name__ == "__main__":
    main()
