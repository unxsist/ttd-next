"""Beyond, a first look (night 4, 16 November): the launch field of the Crane, the company's first launcher.

  space_crane_a         the Crane standing: two stages, 73 m, our own design (a stage 1 of 5.4 m stepping down through a
                        ribbed interstage to a 4.3 m upper stage under a wider 5.0 m fairing), white with the company's
                        deep red and cream (docs/art/colour.md 5, pair 1); a flown first stage, sooted from the base up
  space_crane_a_flame   its flame: the nine engines' plume as one emissive body, origin at the nozzle exit plane, hanging -Z
  space_pad_a           the pad: a concrete hardstand with the flame trench, the launch table, the service tower with its
                        access arm (part space_pad_a_arm), the deluge water tower, lightning masts, floodlights, pipework
  space_hangar_a        the horizontal assembly hangar: profiled steel, a door half open on a second Crane lying on its
                        cradle, transporter rails out of the door, a rail siding along its side
  space_tanks_a         the tank farm: two oxygen spheres, three methane cylinders in a bund, pipe racks, vent stacks

Built on the village and industry kits (vg.Geo, ik slots). Blender metres, Z up, fronts to -Y, origin on the ground at the
centre of the footprint (the rocket: the base of its aft skirt; the flame: the nozzle exit plane).
"""
import math
import os
import random
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
_IND = os.path.abspath(os.path.join(HERE, "..", "industry"))
if _IND not in sys.path:
    sys.path.append(_IND)

import ik  # noqa: E402
from ik import jit, srgb, vg  # noqa: E402
from lib.sdf import Noise  # noqa: E402

NZ = Noise(48)
TAU = 2.0 * math.pi

# ---------------------------------------------------------------------------------------------------- slots
ik.slot("m_air_paint_crane", tex=None, rough=0.42, flat=(1, 1, 1))            # the launcher's white and livery paint (air_paint)
ik.slot("m_air_composite_crane", tex=None, rough=0.6, flat=(1, 1, 1))         # legs, interstage: dark composite
ik.slot("m_air_metal_hot_crane", tex=None, rough=0.45, flat=(1, 1, 1), metal=0.8)   # engine bells: heat-tinted metal
ik.slot("m_paint_steel_tower", tex=None, rough=0.55, flat=(1, 1, 1))          # painted structural steel (weathers as air_paint)
ik.slot("m_paint_steel_tank", tex=None, rough=0.4, flat=(1, 1, 1))            # tank paint
ik.slot("m_apron_concrete", tex=None, rough=0.86, flat=(1, 1, 1))             # the hardstand's slabs (weathers as airfield paving)
ik.slot("m_alu_clad", tex=None, rough=0.45, flat=(1, 1, 1))                   # profiled cladding
ik.slot("emit_flame", tex=None, rough=0.5, flat=(1.0, 0.75, 0.4), emit=30.0)
ik.slot("emit_lamp_flood", tex=None, rough=0.5, flat=(1.0, 0.92, 0.8), emit=4.0)

WHITE = srgb("#E2DFD6")
CREAM = srgb("#E6DCC4")
RED = srgb("#9E2A2B")
CHAR = srgb("#2C2C2E")
STEEL = srgb("#55585A")
STEEL_RED = srgb("#7E3B2C")
CONC = srgb("#9A968D")
CONC_DARK = srgb("#6F6B64")
TANKW = srgb("#D9D7D0")


def shell(g, profile, segs, mat, colfn, theta0=0.0, cap_bottom=False, cap_top=False):
    """A surface of revolution about Z from [(r, z)] (bottom to top), with a colour per vertex: colfn(theta, z, r) -> rgb."""
    verts, cols = [], []
    for r, z in profile:
        for j in range(segs):
            t = theta0 + TAU * j / segs
            verts.append((r * math.cos(t), r * math.sin(t), z))
            cols.append(colfn(t, z, r))
    faces, uvs = [], []
    s = 0.0
    arcs = [0.0]
    for i in range(1, len(profile)):
        s += math.hypot(profile[i][0] - profile[i - 1][0], profile[i][1] - profile[i - 1][1])
        arcs.append(s)
    rmax = max(r for r, _ in profile)
    for i in range(len(profile) - 1):
        for j in range(segs):
            j1 = (j + 1) % segs
            a, b, c, d = i * segs + j, i * segs + j1, (i + 1) * segs + j1, (i + 1) * segs + j
            faces.append((a, b, c, d))
            u0, u1 = TAU * rmax * j / segs, TAU * rmax * (j + 1) / segs
            uvs += [(u0, arcs[i]), (u1, arcs[i]), (u1, arcs[i + 1]), (u0, arcs[i + 1])]
    n = len(profile)
    if cap_bottom:
        faces.append(tuple(reversed(range(segs))))
        uvs += [(verts[k][0], verts[k][1]) for k in reversed(range(segs))]
    if cap_top:
        faces.append(tuple((n - 1) * segs + j for j in range(segs)))
        uvs += [(verts[(n - 1) * segs + j][0], verts[(n - 1) * segs + j][1]) for j in range(segs)]
    g.add(np.array(verts), faces, mat, np.array(cols), uv=uvs)


# ---------------------------------------------------------------------------------------------------- traced marks
MARKS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(HERE))), "art", "2d", "pass5", "space", "crane_marks", "crane_marks.png")
CROP_WORD = (0.025, 0.17, 0.52, 0.43)      # x0, y0, x1, y1 as fractions, y from the top
CROP_BIRD = (0.55, 0.1, 0.985, 0.5)
_MASKS = {}


def mark_mask(crop, cols):
    """The dark shapes of 2d's Crane marks (GPT image) in a crop, sampled to a boolean grid `cols` wide, trimmed to the ink."""
    key = (crop, cols)
    if key in _MASKS:
        return _MASKS[key]
    import bpy
    if not os.path.exists(MARKS):
        print("space: marks not found:", MARKS)
        _MASKS[key] = None
        return None
    im = bpy.data.images.load(MARKS, check_existing=True)
    w, h = im.size
    px = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(px)
    a = px.reshape(h, w, 4)[::-1, :, 0]          # top row first
    x0, y0, x1, y1 = crop
    a = a[int(y0 * h):int(y1 * h), int(x0 * w):int(x1 * w)]
    hh, ww = a.shape
    rows = max(1, int(round(cols * hh / ww)))
    ys = ((np.arange(rows) + 0.5) / rows * hh).astype(int)
    xs = ((np.arange(cols) + 0.5) / cols * ww).astype(int)
    m = a[ys[:, None], xs[None, :]] < 0.5
    rr, cc = np.where(m.any(1))[0], np.where(m.any(0))[0]
    m = m[rr[0]:rr[-1] + 1, cc[0]:cc[-1] + 1] if len(rr) else None
    _MASKS[key] = m
    return m


def _rects(m):
    """Runs of ink per row, joined down the rows while they stay the same: (c0, c1, r0, r1)."""
    out, open_ = [], {}
    for r in range(m.shape[0] + 1):
        runs = set()
        if r < m.shape[0]:
            row = m[r]
            d = np.diff(np.concatenate([[0], row.astype(np.int8), [0]]))
            for c0, c1 in zip(np.where(d == 1)[0], np.where(d == -1)[0]):
                runs.add((int(c0), int(c1)))
        nxt = {}
        for run, r0 in open_.items():
            if run in runs:
                nxt[run] = r0
            else:
                out.append((run[0], run[1], r0, r))
        for run in runs:
            if run not in nxt:
                nxt[run] = r
        open_ = nxt
    return out


def trace(g, mask, where, w, h, mat, col, step=0.4):
    """The mask as thin geometry fitted into w x h (aspect kept, centred): where(s, t) -> (point, outward normal), s along the
    reading direction 0..w, t up the letters 0..h. Runs are cut every `step` metres so they follow a curved surface."""
    if mask is None:
        return
    rows, cols = mask.shape
    sc = min(w / cols, h / rows)
    s0, t0 = (w - cols * sc) / 2, (h - rows * sc) / 2
    V, F = [], []
    for (c0, c1, r0, r1) in _rects(mask):
        a0, a1 = s0 + c0 * sc, s0 + c1 * sc
        b0, b1 = t0 + (rows - r1) * sc, t0 + (rows - r0) * sc
        n = max(1, int(math.ceil((a1 - a0) / step)))
        k0 = len(V)
        nrm = None
        for i in range(n + 1):
            sa = a0 + (a1 - a0) * i / n
            for tb in (b0, b1):
                p, nrm = where(sa, tb)
                V.append(tuple(p))
        for i in range(n):
            q = k0 + 2 * i
            f = (q, q + 2, q + 3, q + 1)
            P = [np.array(V[j]) for j in f]
            if np.dot(np.cross(P[1] - P[0], P[3] - P[0]), nrm) < 0:
                f = tuple(reversed(f))
            F.append(f)
    if F:
        g.add(np.array(V), F, mat, col)


def _streak(t, z, scale=1.0, seed=0.0):
    """0..1 soot / grime streaks running up a body: high along a few angles, broken along the length."""
    a = NZ.fbm(np.array([[math.cos(t) * 3.0 * scale + seed, math.sin(t) * 3.0 * scale, z * 0.04]], np.float32), 3)[0]
    b = NZ.fbm(np.array([[math.cos(t) * 9.0 + seed, math.sin(t) * 9.0, z * 0.25]], np.float32), 2)[0]
    return float(np.clip(0.5 + 0.9 * a + 0.35 * b, 0.0, 1.0))


# ---------------------------------------------------------------------------------------------------- the Crane
R1, R2, RF = 2.7, 2.15, 2.5
Z_IS0, Z_IS1 = 44.0, 47.5       # interstage
Z_S2 = 59.5                     # top of stage 2
Z_TIP = 73.0


def build_crane():
    g = vg.Geo(seed=48)
    rng = random.Random(48)

    def stage1_col(t, z, r):
        c = np.array(WHITE)
        if 33.0 <= z <= 37.5:
            c = np.array(RED)
        if 23.6 <= z <= 25.2:
            c = np.array(srgb("#8D8C88"))      # the intertank's bare band
        # a flown first stage: soot from the engines up, in streaks, heaviest low and on the downwind side
        soot = math.exp(-max(z - 1.0, 0.0) / 9.0) * (0.35 + 0.65 * _streak(t, z, 1.0, 3.0))
        soot += 0.25 * math.exp(-max(z - 1.0, 0.0) / 22.0) * _streak(t, z, 2.0, 11.0)
        soot = min(soot, 0.92)
        c = c * (1.0 - soot) + np.array(srgb("#3A3633")) * soot
        # rain and handling grime: a faint cool film, uneven
        c = c * (0.94 + 0.06 * _streak(t, z * 3.0, 3.0, 7.0))
        # panels: each barrel section and each of its twelve skins a touch different (repairs, a repainted skin)
        pr = random.Random(int((t % TAU) / TAU * 12) * 131 + int(max(z - 2.6, 0.0) / 2.4) * 7)
        c = c * (0.955 + 0.06 * pr.random())
        return tuple(c)

    prof = [(R1 + 0.14, 0.0), (R1 + 0.14, 0.35), (R1 + 0.06, 1.2), (R1, 2.6)]
    for k in range(int((Z_IS0 - 2.6) / 2.4)):           # ring frames: a 2 cm step every 2.4 m
        z = 2.6 + (k + 1) * 2.4
        if z > Z_IS0 - 0.5:
            break
        prof += [(R1, z - 0.06), (R1 + 0.018, z - 0.05), (R1 + 0.018, z + 0.05), (R1, z + 0.06)]
    for z in (3.4, 4.4, 6.2, 8.6, 11.0, 13.4, 16.0, 20.6, 23.6, 25.2, 33.0, 37.5):
        prof += [(R1, z - 0.02), (R1, z + 0.02)]
    prof = sorted(set(prof), key=lambda p: (p[1], -p[0]))
    prof += [(R1, Z_IS0)]
    shell(g, prof, 72, "m_air_paint_crane", stage1_col, cap_bottom=True)

    # the interstage: dark composite, ribbed, stepping down to the upper stage
    def is_col(t, z, r):
        return tuple(np.array(CHAR) * (0.85 + 0.25 * _streak(t, z, 2.0, 5.0)))
    shell(g, [(R1 + 0.02, Z_IS0), (R1 + 0.02, Z_IS0 + 1.4), (R2 + 0.25, Z_IS1 - 0.3), (R2, Z_IS1)], 72, "m_air_composite_crane", is_col)
    for k in range(36):
        t = TAU * k / 36
        a = ((R1 + 0.05) * math.cos(t), (R1 + 0.05) * math.sin(t), Z_IS0 + 0.1)
        b = ((R1 + 0.05) * math.cos(t), (R1 + 0.05) * math.sin(t), Z_IS0 + 1.4)
        c = ((R2 + 0.28) * math.cos(t), (R2 + 0.28) * math.sin(t), Z_IS1 - 0.32)
        g.beam(a, b, 0.09, 0.07, "m_air_composite_crane", CHAR, up=(math.cos(t), math.sin(t), 0))
        g.beam(b, c, 0.09, 0.07, "m_air_composite_crane", CHAR, up=(math.cos(t), math.sin(t), 0))

    # stage 2 and the fairing
    def s2_col(t, z, r):
        c = np.array(WHITE)
        if z < Z_IS1 + 0.8:
            c = np.array(srgb("#B9B6AE"))
        if Z_S2 - 0.1 <= z <= Z_S2 + 1.6:
            c = np.array(RED)          # the boattail ring under the fairing
        elif z > Z_S2:
            c = np.array(CREAM)
        return tuple(c * (0.95 + 0.05 * _streak(t, z * 2.0, 2.5, 9.0)))
    prof2 = [(R2, Z_IS1)]
    for z in (50.0, 52.4, 54.8, 57.2):
        prof2 += [(R2, z - 0.05), (R2 + 0.015, z - 0.04), (R2 + 0.015, z + 0.04), (R2, z + 0.05)]
    prof2 += [(R2, Z_IS1 + 0.78), (R2, Z_IS1 + 0.82), (R2, Z_S2 - 0.12), (R2, Z_S2), (R2 + 0.05, Z_S2 + 0.1), (RF, Z_S2 + 1.58), (RF, Z_S2 + 1.62), (RF, 66.0)]
    # an ogive nose from r = RF at z = 66 to the tip
    L = Z_TIP - 66.0
    rho = (RF * RF + L * L) / (2 * RF)
    for k in range(1, 15):
        x = L * k / 14.0
        y = math.sqrt(max(rho * rho - (L - x) ** 2, 0.0)) + RF - rho
        prof2.append((max(y, 0.0), 66.0 + x))
    prof2[-1] = (0.0, Z_TIP)
    shell(g, prof2, 72, "m_air_paint_crane", s2_col)
    # the fairing's seam (two halves) and its separation rail
    for s in (-1, 1):
        g.box((s * (RF + 0.005) - 0.025, -0.03, Z_S2 + 1.7), (s * (RF + 0.005) + 0.025, 0.03, 66.0), "m_air_paint_crane", tuple(np.array(CREAM) * 0.8))

    # the name up stage 1 (reading upward, as on real launchers) on the -Y and +Y sides, and the bird on the fairing
    word = mark_mask(CROP_WORD, 300)
    bird = mark_mask(CROP_BIRD, 220)
    for th0 in (-math.pi / 2, math.pi / 2):
        def on_body(sv, tv, th0=th0, r=R1 + 0.008, z0=7.0, hh=2.6):
            th = th0 - (tv - hh / 2) / r
            return (r * math.cos(th), r * math.sin(th), z0 + sv), (math.cos(th), math.sin(th), 0.0)
        trace(g, word, on_body, 15.5, 2.6, "m_air_paint_crane", tuple(np.array(RED) * 0.95))

        def on_fairing(sv, tv, th0=th0, r=RF + 0.008, zc=63.6, ww=3.6):
            th = th0 + (sv - ww / 2) / r * (1 if th0 < 0 else -1)
            return (r * math.cos(th), r * math.sin(th), zc - 0.9 + tv), (math.cos(th), math.sin(th), 0.0)
        trace(g, bird, on_fairing, 3.6, 1.8, "m_air_paint_crane", tuple(np.array(RED) * 0.95))

    # the raceway: a conduit up the +X side of both stages
    for z0, z1, r in ((3.0, Z_IS0 - 0.2, R1), (Z_IS1 + 0.5, Z_S2 - 0.3, R2)):
        g.box((r - 0.02, -0.17, z0), (r + 0.17, 0.17, z1), "m_air_paint_crane", tuple(np.array(WHITE) * 0.86), bevel=True)

    # four landing legs, folded flat against stage 1 (at 45 degrees), with their feet at the skirt
    for k in range(4):
        t = math.radians(45 + 90 * k)
        c, s = math.cos(t), math.sin(t)
        n_out = np.array([c, s, 0.0])
        tan = np.array([-s, c, 0.0])
        for (z0, z1, w, out) in ((0.4, 15.5, 1.0, 0.26), (12.0, 15.2, 0.6, 0.38)):
            base = n_out * (R1 + 0.02)
            p0 = base + tan * (-w / 2) + np.array([0, 0, z0])
            p1 = base + tan * (w / 2) + np.array([0, 0, z0])
            q0 = p0 + n_out * out
            q1 = p1 + n_out * out
            ztop = np.array([0, 0, z1 - z0])
            g.hexa([p0, p1, q1, q0, p0 + ztop, p1 + ztop, q1 + ztop * 0.97, q0 + ztop * 0.97], "m_air_composite_crane",
                   tuple(np.array(CHAR) * 1.1), bevel=True)
        # the foot pad, at the skirt
        fc = n_out * (R1 + 0.5)
        g.lathe([(0.0, 0.05), (0.55, 0.05), (0.6, 0.25), (0.0, 0.32)], 16, "m_air_composite_crane", CHAR, center=(fc[0], fc[1], 0.0))

    # the engines: nine bells under the heat shield
    g.lathe([(0.0, 0.25), (R1 + 0.1, 0.25), (R1 + 0.1, 0.42), (0.0, 0.42)], 48, "m_air_composite_crane", srgb("#2A2826"))
    pos = [(0.0, 0.0)] + [(1.85 * math.cos(TAU * k / 8 + 0.39), 1.85 * math.sin(TAU * k / 8 + 0.39)) for k in range(8)]
    for x, y in pos:
        prof_b = [(0.36, 0.3), (0.3, 0.0), (0.26, -0.15), (0.36, -0.45), (0.5, -0.9), (0.6, -1.35), (0.64, -1.55)]
        g.lathe(prof_b, 24, "m_air_metal_hot_crane", srgb("#5A4E44"), center=(x, y, 0.0), cap_ends=False)
        g.lathe([(0.6, -1.5), (0.0, -1.2)], 24, "nosnow_under", (0.02, 0.02, 0.02), center=(x, y, 0.0), cap_ends=False)   # the dark throat
    g.anchor("nozzle", (0.0, 0.0, -1.55))
    g.anchor("vent_s1", (R1 + 0.2, 0.0, 42.5))       # oxygen venting from the top of stage 1's tank while it stands fuelled
    g.anchor("vent_s2", (R2 + 0.2, 0.0, 57.5))
    g.anchor("tip", (0.0, 0.0, Z_TIP))
    return dict(main=g)


def build_flame():
    """The plume of nine engines at sea level: one body, white-hot at the nozzles, through yellow and orange to a red tail,
    with the turbulence of real flame (a noisy surface) and a few shock diamonds near the top. Emissive; the engine scales it."""
    g = vg.Geo(seed=7)
    L = 46.0
    prof = []
    for k in range(40):
        u = k / 39.0
        z = -L * u ** 1.15
        # widens fast out of the nozzles, swells, then narrows to a ragged tail
        r = 2.55 + 1.6 * math.sin(min(u * 2.2, 1.0) * math.pi / 2) - 3.4 * max(u - 0.55, 0.0) ** 1.4 * 2.2
        r = max(r, 0.25) * (1.0 + (0.06 * math.sin(u * 60.0) if u < 0.25 else 0.0))   # shock diamonds near the top
        prof.append((r, z))
    prof.append((0.0, -L - 1.0))
    segs = 40
    verts, cols, faces = [], [], []
    for i, (r, z) in enumerate(prof):
        u = min(-z / L, 1.0)
        for j in range(segs):
            t = TAU * j / segs
            n = NZ.fbm(np.array([[math.cos(t) * 1.6, math.sin(t) * 1.6, z * 0.14]], np.float32), 3)[0]
            rr = r * (1.0 + 0.35 * n * min(u * 3.0, 1.0)) if r > 0 else 0.0
            verts.append((rr * math.cos(t), rr * math.sin(t), z))
            # white-hot -> yellow -> orange -> dark red
            stops = [(0.0, (1.0, 0.97, 0.88)), (0.12, (1.0, 0.86, 0.5)), (0.4, (1.0, 0.55, 0.16)), (0.75, (0.75, 0.24, 0.05)), (1.0, (0.3, 0.07, 0.02))]
            for (u0, c0), (u1, c1) in zip(stops, stops[1:]):
                if u <= u1:
                    f = (u - u0) / (u1 - u0)
                    c = tuple(c0[q] + (c1[q] - c0[q]) * f for q in range(3))
                    break
            k2 = 0.85 + 0.3 * n
            cols.append(tuple(min(cc * k2, 1.0) for cc in c))
    for i in range(len(prof) - 1):
        for j in range(segs):
            j1 = (j + 1) % segs
            faces.append((i * segs + j, i * segs + j1, (i + 1) * segs + j1, (i + 1) * segs + j))
    faces.append(tuple(reversed(range(segs))))
    faces = [tuple(reversed(f)) for f in faces]      # the profile runs downward: turn every face to face out
    g.add(np.array(verts), faces, "emit_flame", np.array(cols))
    return dict(main=g)


# ---------------------------------------------------------------------------------------------------- the pad
PLINTH = 13.0       # half size of the hardstand's top
DECK = 9.0          # its height
HOLE = 4.0          # half size of the opening over the trench
TABLE = 15.5        # where the rocket's skirt stands


def _ground(g, x0, x1, y0, y1, rng, colfn=None, step=4.0, z=0.04, mat="m_apron_concrete"):
    """A slab of concrete over a rectangle, a few cm proud, its rim sunk, slab joints every 6 m, stained by colfn(x, y)."""
    nx, ny = max(2, int((x1 - x0) / step)), max(2, int((y1 - y0) / step))
    verts, cols = [], []
    for j in range(ny + 1):
        for i in range(nx + 1):
            x = x0 + (x1 - x0) * i / nx
            y = y0 + (y1 - y0) * j / ny
            edge = i == 0 or j == 0 or i == nx or j == ny
            verts.append((x, y, -0.15 if edge else z + 0.01 * NZ.fbm(np.array([[x * 0.2, y * 0.2, 1.0]], np.float32), 2)[0]))
            n = NZ.fbm(np.array([[x * 0.05, y * 0.05, 3.0]], np.float32), 3)[0]
            c = np.array(CONC) * (0.9 + 0.22 * n)
            # oil and water stains in patches, rust bleeding from the edges, a green film where the water lies
            st = NZ.fbm(np.array([[x * 0.11 + 40.0, y * 0.11, 9.0]], np.float32), 3)[0]
            if st > 0.18:
                c = c * (1.0 - min((st - 0.18) * 1.6, 0.45))
            wet = NZ.fbm(np.array([[x * 0.03, y * 0.03 + 70.0, 2.0]], np.float32), 2)[0]
            if wet > 0.25:
                c = c * (1.0 - 0.25 * min((wet - 0.25) * 3.0, 1.0)) + np.array(srgb("#56603F")) * 0.25 * min((wet - 0.25) * 3.0, 1.0)
            if colfn:
                c = colfn(x, y, c)
            cols.append(tuple(np.clip(c, 0, 1)))
    faces = [(j * (nx + 1) + i, j * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i) for j in range(ny) for i in range(nx)]
    g.add(np.array(verts), faces, mat, np.array(cols))
    # slab joints: dark lines every 6 m
    for x in np.arange(math.ceil(x0 / 6.0) * 6.0, x1, 6.0):
        g.box((x - 0.03, y0 + 0.5, z + 0.005), (x + 0.03, y1 - 0.5, z + 0.02), "m_apron_concrete", tuple(np.array(CONC) * 0.55))
    for y in np.arange(math.ceil(y0 / 6.0) * 6.0, y1, 6.0):
        g.box((x0 + 0.5, y - 0.03, z + 0.005), (x1 - 0.5, y + 0.03, z + 0.02), "m_apron_concrete", tuple(np.array(CONC) * 0.55))


def vehicle(g, x, y, yaw, rng, kind="van", col=None):
    """A modern service vehicle of the 2040s, seen from far: a van, a tanker lorry or a pickup. Front at local -Y."""
    col = col or jit(srgb("#E4E2DC"), rng, 0.04)
    g.push(vg.translate(x, y, 0.0) @ vg.rot_z(yaw))
    L = {"van": 5.6, "tanker": 12.5, "pickup": 5.3}[kind]
    W = 2.05 if kind != "tanker" else 2.5
    for yy in ((-L / 2 + 0.9, L / 2 - 1.0) if kind != "tanker" else (-L / 2 + 1.1, L / 2 - 2.6, L / 2 - 1.2)):
        for sx in (-1, 1):
            g.box((sx * W / 2 - 0.15 * (sx > 0), yy - 0.38, 0.0), (sx * W / 2 + 0.15 * (sx < 0), yy + 0.38, 0.76), "nosnow_under", (0.05, 0.05, 0.05))
    if kind == "tanker":
        g.box((-W / 2, -L / 2, 0.55), (W / 2, -L / 2 + 2.4, 3.3), "m_paint_steel_tank", jit(srgb("#3D4F63"), rng, 0.05), bevel=True)
        g.box((-W / 2 - 0.02, -L / 2 + 0.3, 1.9), (W / 2 + 0.02, -L / 2 + 2.0, 2.9), "glass_window", (0.08, 0.09, 0.1))
        g.push(vg.translate(0.0, 1.2, 2.1) @ np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1]], float))
        g.lathe([(0.0, -4.4), (1.05, -4.35), (1.2, -4.0), (1.2, 4.0), (1.05, 4.35), (0.0, 4.4)], 20, "m_paint_steel_tank", jit(srgb("#D8D6D0"), rng, 0.03))
        g.pop()
        g.box((-0.9, -L / 2 + 2.5, 0.6), (0.9, L / 2, 0.95), "nosnow_under", (0.12, 0.12, 0.12))
    else:
        cab = 1.6 if kind == "van" else 2.4
        top = 2.4 if kind == "van" else 1.75
        g.box((-W / 2, -L / 2, 0.45), (W / 2, L / 2, 1.2), "m_paint_steel_tank", col, bevel=True)
        g.hexa([(-W / 2, -L / 2 + 0.2, 1.2), (W / 2, -L / 2 + 0.2, 1.2), (W / 2, -L / 2 + cab, 1.2), (-W / 2, -L / 2 + cab, 1.2),
                (-W / 2 + 0.1, -L / 2 + 1.0, top), (W / 2 - 0.1, -L / 2 + 1.0, top), (W / 2 - 0.1, -L / 2 + cab, top), (-W / 2 + 0.1, -L / 2 + cab, top)], "glass_window", (0.08, 0.09, 0.1))
        if kind == "van":
            g.box((-W / 2, -L / 2 + cab, 1.2), (W / 2, L / 2, top), "m_paint_steel_tank", col, bevel=True)
    g.pop()


def _lattice_column(g, x, y, z0, z1, w, col, rng, level=4.0):
    """A square lattice mast (w across) from z0 to z1: four legs, rings and X bracing on each face."""
    h = z1 - z0
    n = max(1, int(h / level))
    for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        g.box((x + sx * w / 2 - 0.15, y + sy * w / 2 - 0.15, z0), (x + sx * w / 2 + 0.15, y + sy * w / 2 + 0.15, z1), "m_paint_steel_tower", jit(col, rng, 0.04), bevel=True)
    corners = [(x - w / 2, y - w / 2), (x + w / 2, y - w / 2), (x + w / 2, y + w / 2), (x - w / 2, y + w / 2)]
    for k in range(n + 1):
        z = z0 + h * k / n
        for a in range(4):
            p, q = corners[a], corners[(a + 1) % 4]
            g.beam((p[0], p[1], z), (q[0], q[1], z), 0.18, 0.22, "m_paint_steel_tower", jit(col, rng, 0.04))
            if k < n:
                zz = z0 + h * (k + 1) / n
                g.beam((p[0], p[1], z), (q[0], q[1], zz), 0.1, 0.12, "m_paint_steel_tower", jit(col, rng, 0.04), up=(0, 0, 1))
                g.beam((q[0], q[1], z), (p[0], p[1], zz), 0.1, 0.12, "m_paint_steel_tower", jit(col, rng, 0.04), up=(0, 0, 1))


def _floodlight(g, x, y, h, face_deg, rng):
    g.lathe([(0.0, -0.3), (0.42, -0.3), (0.36, 1.0), (0.24, h * 0.5), (0.17, h), (0.0, h)], 12, "m_paint_steel_tower", jit(srgb("#8C8E8E"), rng, 0.04), center=(x, y, 0))
    g.push(vg.translate(x, y, h) @ vg.rot_z(face_deg))
    g.box((-1.6, -0.3, -0.1), (1.6, 0.3, 0.1), "m_paint_steel_tower", srgb("#6E7070"))
    for i in range(4):
        for j in range(2):
            cx, cz = -1.2 + 0.8 * i, 0.35 + 0.6 * j
            g.box((cx - 0.32, -0.55, cz - 0.25), (cx + 0.32, 0.05, cz + 0.25), "m_paint_steel_tower", srgb("#4A4C4E"), bevel=True)
            g.box((cx - 0.27, -0.57, cz - 0.2), (cx + 0.27, -0.55, cz + 0.2), "emit_lamp_flood", (1.0, 0.95, 0.85))
    g.pop()


def build_pad():
    g = vg.Geo(seed=11)
    rng = random.Random(11)
    H = 36.0     # half size of the footprint (9 x 9 tiles = 72 m)

    def scorch(x, y, c):
        # the trench mouth (+X) and the deck around the hole: blackened by every launch
        d = math.hypot(max(x - PLINTH, 0.0) * 0.7, y * 1.1)
        if x > PLINTH - 2:
            k = math.exp(-d / 9.0) * (0.55 + 0.45 * NZ.fbm(np.array([[x * 0.15, y * 0.15, 5.0]], np.float32), 2)[0])
            c = c * (1 - min(k, 0.85)) + np.array(srgb("#2E2B28")) * min(k, 0.85)
        return c

    _ground(g, -H + 0.5, H - 0.5, -H + 0.5, H - 0.5, rng, scorch)

    # the hardstand: concrete walls round a flame trench that runs out to +X
    w = PLINTH
    blocks = [((-w, -w), (w, -HOLE)), ((-w, HOLE), (w, w)), ((-w, -HOLE), (-HOLE, HOLE))]
    for (x0, y0), (x1, y1) in blocks:
        g.box((x0, y0, -0.3), (x1, y1, DECK), "m_stone_concrete", jit(CONC, rng, 0.04), bevel=True)
    # the trench floor and its deflector (a curved wedge under the rocket, turning the flame to +X)
    g.box((-HOLE, -HOLE, -0.3), (w + 1.0, HOLE, 0.6), "m_stone_concrete", tuple(np.array(CONC_DARK) * 0.6))
    for k in range(10):
        a0, a1 = k / 10.0, (k + 1) / 10.0
        x0, x1 = -HOLE + 8.0 * a0, -HOLE + 8.0 * a1
        z0, z1 = 0.6 + 7.0 * (1 - a0) ** 2, 0.6 + 7.0 * (1 - a1) ** 2
        g.hexa([(x0, -HOLE, 0.5), (x1, -HOLE, 0.5), (x1, HOLE, 0.5), (x0, HOLE, 0.5), (x0, -HOLE, z0), (x1, -HOLE, z1), (x1, HOLE, z1), (x0, HOLE, z0)],
               "m_stone_concrete", tuple(np.array(srgb("#3B3632")) * (0.8 + 0.1 * k / 10)))
    # the deck over the trench beyond the hole, so it reads as a tunnel with a dark mouth
    g.box((HOLE, -HOLE - 0.1, DECK - 1.2), (w, HOLE + 0.1, DECK), "m_stone_concrete", jit(CONC, rng, 0.04), bevel=True)
    # a scorched band round the opening on the deck
    for (x0, y0, x1, y1) in ((-HOLE - 2.5, -HOLE - 2.5, HOLE + 2.5, -HOLE), (-HOLE - 2.5, HOLE, HOLE + 2.5, HOLE + 2.5), (-HOLE - 2.5, -HOLE, -HOLE, HOLE), (HOLE, -HOLE, HOLE + 2.5, HOLE)):
        g.box((x0, y0, DECK), (x1, y1, DECK + 0.03), "m_stone_concrete", jit(srgb("#3A3633"), rng, 0.08))
    # a ramp up the -X side for the transporter
    g.hexa([(-w - 34, -5.0, -0.2), (-w, -5.0, -0.2), (-w, 5.0, -0.2), (-w - 34, 5.0, -0.2), (-w - 34, -5.0, 0.0), (-w, -5.0, DECK), (-w, 5.0, DECK), (-w - 34, 5.0, 0.0)],
           "m_stone_concrete", jit(CONC, rng, 0.03))
    for s in (-3.5, 3.5):    # transporter rails up the ramp and across the deck
        g.hexa([(-w - 34, s - 0.06, 0.02), (-w, s - 0.06, DECK + 0.02), (-w, s + 0.06, DECK + 0.02), (-w - 34, s + 0.06, 0.02),
                (-w - 34, s - 0.06, 0.16), (-w, s - 0.06, DECK + 0.16), (-w, s + 0.06, DECK + 0.16), (-w - 34, s + 0.06, 0.16)], "nosnow_steel_track", (0.8, 0.78, 0.75))
        g.box((-w, s - 0.06, DECK), (-HOLE - 1.0, s + 0.06, DECK + 0.16), "nosnow_steel_track", (0.8, 0.78, 0.75))
    # a handrail round the deck
    for (a, b) in (((-w, -w), (w, -w)), ((w, w), (-w, w))):
        n = int(abs(b[0] - a[0]) / 2.0)
        for i in range(n + 1):
            x = a[0] + (b[0] - a[0]) * i / n
            g.box((x - 0.03, a[1] - 0.03, DECK), (x + 0.03, a[1] + 0.03, DECK + 1.1), "m_zinc", (0.8, 0.8, 0.78))
        g.box((min(a[0], b[0]), a[1] - 0.025, DECK + 1.05), (max(a[0], b[0]), a[1] + 0.025, DECK + 1.1), "m_zinc", (0.8, 0.8, 0.78))

    # the launch table: a steel ring on four legs over the opening
    tc = srgb("#3E3F40")
    for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        g.box((sx * 3.9 - 0.7, sy * 3.9 - 0.7, DECK), (sx * 3.9 + 0.7, sy * 3.9 + 0.7, TABLE - 1.3), "m_paint_steel_tower", jit(tc, rng, 0.04), bevel=True)
    g.lathe([(3.15, TABLE - 1.4), (4.6, TABLE - 1.4), (4.6, TABLE), (3.15, TABLE)], 48, "m_paint_steel_tower", tuple(np.array(tc) * 0.75), cap_ends=False)
    g.lathe([(3.15, TABLE), (3.15, TABLE - 1.4)], 48, "m_paint_steel_tower", (0.03, 0.03, 0.03), cap_ends=False)
    g.lathe([(4.6, TABLE - 1.4), (4.6, TABLE)], 48, "m_paint_steel_tower", tuple(np.array(tc) * 0.6), cap_ends=False)
    for k in range(8):       # hold-down clamps
        t = TAU * k / 8 + 0.2
        g.push(vg.translate(3.0 * math.cos(t), 3.0 * math.sin(t), TABLE) @ vg.rot_z(math.degrees(t)))
        g.box((-0.1, -0.35, -0.1), (0.55, 0.35, 0.9), "m_paint_steel_tower", srgb("#8A6A2A"), bevel=True)
        g.pop()
    g.anchor("rocket", (0.0, 0.0, TABLE))
    g.anchor("trench_mouth", (w + 1.0, 0.0, 3.5))
    g.anchor("exhaust", (0.0, 0.0, 4.0))

    # the service tower: 9 m square lattice, 84 m, behind the rocket (+Y), with floors, a crane jib and its access arm
    tx, ty, tw = 0.0, 12.5, 8.0
    _lattice_column(g, tx, ty, DECK, DECK + 84.0, tw, STEEL_RED, rng)
    for z in np.arange(DECK + 6.0, DECK + 84.0, 12.0):
        g.box((tx - tw / 2 - 0.4, ty - tw / 2 - 0.4, z), (tx + tw / 2 + 0.4, ty + tw / 2 + 0.4, z + 0.25), "m_paint_steel_tower", srgb("#5E5A55"))
    # a clad stair and lift core in the tower
    g.box((tx - 1.8, ty + 0.2, DECK), (tx + 1.8, ty + 3.6, DECK + 86.0), "m_alu_clad", srgb("#B7B4AC"), bevel=True)
    # the jib crane on top
    g.box((tx - 0.6, ty - 0.6, DECK + 84.0), (tx + 0.6, ty + 0.6, DECK + 90.0), "m_paint_steel_tower", srgb("#C79A2E"), bevel=True)
    g.beam((tx, ty + 6.0, DECK + 89.6), (tx, ty - 14.0, DECK + 89.6), 0.9, 1.1, "m_paint_steel_tower", srgb("#C79A2E"))
    # umbilical arms (fixed) to stage 1's top and stage 2
    for zr in (TABLE + 40.0, TABLE + 52.0):
        g.beam((tx - 1.5, ty - tw / 2, zr), (tx - 1.5, R1 + 0.6, zr), 1.3, 1.6, "m_paint_steel_tower", jit(STEEL, rng, 0.05))
        g.tube([(tx - 0.8, ty - tw / 2, zr - 0.6), (tx - 0.8, R1 + 1.4, zr - 0.6), (tx - 0.5, R1 + 0.15, zr - 1.4)], 0.18, "m_air_composite_crane", CHAR, segs=8)
    g.anchor("vent_tower", (tx, ty - tw / 2, TABLE + 40.0))
    arm_at = (tx + 0.8, ty - tw / 2, TABLE + 63.0)
    g.anchor("arm", arm_at)

    # the deluge water tower: a sphere on four legs, behind and to the left
    wx, wy, wz = -26.0, 24.0, 34.0
    for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        g.beam((wx + sx * 6.5, wy + sy * 6.5, 0.0), (wx + sx * 3.5, wy + sy * 3.5, wz - 4.0), 0.6, 0.6, "m_paint_steel_tank", jit(TANKW, rng, 0.03), up=(0, 0, 1))
    prof = [(math.sin(a) * 6.2, wz + -math.cos(a) * 6.2) for a in np.linspace(0.0, math.pi, 17)]
    prof[0], prof[-1] = (0.0, prof[0][1]), (0.0, prof[-1][1])
    g.lathe(prof, 36, "m_paint_steel_tank", TANKW, center=(wx, wy, 0.0))
    g.lathe([(0.7, 0.0), (0.7, wz - 5.0)], 12, "m_paint_steel_tank", TANKW, center=(wx, wy, 0.0), cap_ends=False)
    # its main to the deck
    g.tube([(wx, wy, 0.9), (wx, -PLINTH - 2.0 + 30.0, 0.9), (-PLINTH - 1.0, PLINTH - 3.0, 0.9), (-PLINTH - 0.2, PLINTH - 3.0, DECK - 1.0)], 0.75, "m_paint_steel_tank", tuple(np.array(TANKW) * 0.9), segs=12)
    g.anchor("deluge", (0.0, 0.0, DECK + 0.5))

    # lightning masts, three, much taller than the tower
    for (mx, my) in ((30.0, -27.0), (-29.0, 30.0), (29.0, 29.0)):
        g.lathe([(0.0, -0.3), (1.1, -0.3), (0.9, 2.0), (0.55, 60.0), (0.3, 112.0), (0.0, 113.0)], 14, "m_paint_steel_tower", jit(srgb("#8E908F"), rng, 0.04), center=(mx, my, 0.0))
        g.box((mx - 0.04, my - 0.04, 113.0), (mx + 0.04, my + 0.04, 118.0), "m_zinc", (0.7, 0.7, 0.7))
    # floodlights at the corners, aimed at the rocket
    for (fx, fy) in ((-32.0, -32.0), (32.0, -32.0), (32.0, 32.0), (-32.0, 32.0)):
        _floodlight(g, fx, fy, 26.0, math.degrees(math.atan2(-fx, fy)) + 180.0, rng)
    # pipework out of the -Y side to the tank farm
    for k, (r, col) in enumerate(((0.45, TANKW), (0.35, srgb("#C8B25A")), (0.3, srgb("#9A9C9E")))):
        y0 = -PLINTH - 0.3
        x = -6.0 + 2.2 * k
        g.tube([(x, -1.0, DECK - 0.8), (x, y0 + 0.4, DECK - 0.8), (x, y0 - 1.2, DECK - 2.5), (x, y0 - 1.2, 1.1 + 0.6 * k), (x, -H + 1.0, 1.1 + 0.6 * k)], r, "m_paint_steel_tank", col, segs=12)
    for y in np.arange(-PLINTH - 3.0, -H + 1.0, -5.0):
        g.box((-7.2, y - 0.15, 0.0), (-0.6, y + 0.15, 0.5), "m_paint_steel_tower", STEEL)
        for x in (-7.0, -0.8):
            g.box((x - 0.12, y - 0.12, 0.0), (x + 0.12, y + 0.12, 2.6), "m_paint_steel_tower", STEEL)
        g.box((-7.2, y - 0.15, 2.4), (-0.6, y + 0.15, 2.6), "m_paint_steel_tower", STEEL)
    g.anchor("vent_pad", (-4.0, -H + 2.0, 2.5))
    vehicle(g, -27.0, -30.0, 15.0, rng, "van")
    vehicle(g, -22.0, -31.5, 12.0, rng, "pickup", srgb("#B9442F"))
    # a perimeter fence along the footprint's edge, posts and three wires, open where the ramp and the pipes go out
    for (a, b) in (((-H + 0.6, -H + 0.6), (H - 0.6, -H + 0.6)), ((H - 0.6, -H + 0.6), (H - 0.6, H - 0.6)), ((H - 0.6, H - 0.6), (-H + 0.6, H - 0.6)), ((-H + 0.6, H - 0.6), (-H + 0.6, -H + 0.6))):
        a, b = np.array(a), np.array(b)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        for k in range(int(L / 3.0) + 1):
            p = a + t * k * 3.0
            if abs(p[0] - (-H + 0.6)) < 0.1 and abs(p[1]) < 7.0:
                continue
            if abs(p[1] - (-H + 0.6)) < 0.1 and -8.0 < p[0] < 1.0:
                continue
            g.box((p[0] - 0.04, p[1] - 0.04, -0.1), (p[0] + 0.04, p[1] + 0.04, 2.4), "m_zinc", (0.62, 0.62, 0.6))
        for z in (0.6, 1.4, 2.3):
            g.beam((a[0], a[1], z), (b[0], b[1], z), 0.025, 0.025, "m_zinc", (0.6, 0.6, 0.58))

    # the access arm: a boxed walkway with a white room at its end, pivoting on the tower's corner; at rest along -Y onto the
    # rocket's fairing (0 degrees), swung back to +X (90 degrees) before launch
    arm = vg.Geo(seed=12)
    L = arm_at[1] - (RF + 0.4)
    arm.box((-1.6, -L, -1.2), (0.0, 0.0, 1.4), "m_alu_clad", srgb("#9C9A94"), bevel=True)
    arm.box((-2.1, -L - 0.1, -1.4), (0.5, -L + 2.6, 1.8), "m_alu_clad", srgb("#D6D3CB"), bevel=True)
    arm.box((-1.7, -L + 0.4, -1.8), (-0.1, -0.2, -1.2), "m_paint_steel_tower", STEEL)
    parts = [dict(mesh="space_pad_a_arm", kind="rotor", at=list(arm_at), axis=[0, 0, 1], geo=arm, notes="swings from 0 (on the rocket) to +90 degrees about +Z")]
    return dict(main=g, parts=parts)


# ---------------------------------------------------------------------------------------------------- the hangar
def build_hangar():
    g = vg.Geo(seed=21)
    rng = random.Random(21)
    W, D, Hh = 16.0, 30.0, 19.0       # half width (X), half depth (Y), wall height
    _ground(g, -23.5, 23.5, -39.5, 35.5, rng)
    clad = srgb("#B9BAB6")
    # walls: profiled cladding, a vertical rib every 0.9 m, a darker plinth band, grime low and under the eaves
    def wall(a, b, gaps=()):
        a, b = np.array(a, float), np.array(b, float)
        L = np.linalg.norm(b - a)
        t = (b - a) / L
        n = np.array([t[1], -t[0]])
        k = 0
        for s in np.arange(0.0, L, 3.0):
            s1 = min(s + 3.0, L)
            for (gs0, gs1, gz1) in gaps:
                if gs0 <= s and s1 <= gs1:
                    p0, p1 = a + t * s, a + t * s1
                    g.quad((p0[0], p0[1], gz1), (p1[0], p1[1], gz1), (p1[0], p1[1], Hh), (p0[0], p0[1], Hh), "m_alu_clad", jit(clad, rng, 0.03))
                    break
            else:
                p0, p1 = a + t * s, a + t * s1
                g.quad((p0[0], p0[1], -0.1), (p1[0], p1[1], -0.1), (p1[0], p1[1], Hh), (p0[0], p0[1], Hh), "m_alu_clad", jit(clad, rng, 0.03))
                g.quad((p0[0] + n[0] * 0.05, p0[1] + n[1] * 0.05, -0.1), (p1[0] + n[0] * 0.05, p1[1] + n[1] * 0.05, -0.1),
                       (p1[0] + n[0] * 0.05, p1[1] + n[1] * 0.05, 1.6), (p0[0] + n[0] * 0.05, p0[1] + n[1] * 0.05, 1.6), "m_stone_concrete", jit(CONC, rng, 0.04))
            k += 1
        for s in np.arange(0.45, L, 0.9):
            inside = any(gs0 <= s <= gs1 for (gs0, gs1, _z) in gaps)
            z0 = max([gz for (gs0, gs1, gz) in gaps if gs0 <= s <= gs1] or [1.6])
            if inside and z0 >= Hh - 0.5:
                continue
            p = a + t * s + n * 0.04
            g.beam((p[0], p[1], z0), (p[0], p[1], Hh), 0.14, 0.08, "m_alu_clad", tuple(np.array(clad) * rng.uniform(0.86, 0.95)), up=(n[0], n[1], 0.0))
    door_w = 13.0
    wall((-W, -D), (W, -D), gaps=[(W - door_w, W + door_w, 16.5)])      # the front (-Y): the great door's opening, 26 m wide
    wall((W, -D), (W, D))
    wall((W, D), (-W, D))
    wall((-W, D), (-W, -D))
    # the door leaves, slid aside to the left and right, half open
    for (x0, x1, yo) in ((-19.5, -13.0, 1.9), (-13.0, -6.5, 1.2), (6.5, 13.0, 1.2), (13.0, 19.5, 1.9)):    # four leaves, slid aside
        g.box((x0, -D - yo, -0.05), (x1, -D - yo + 0.6, 16.8), "m_alu_clad", jit(srgb("#9FA3A2"), rng, 0.03), bevel=True)
        for xx in np.arange(x0 + 0.3, x1, 0.9):
            g.box((xx - 0.07, -D - yo - 0.08, 0.0), (xx + 0.07, -D - yo, 16.8), "m_alu_clad", tuple(np.array(srgb("#9FA3A2")) * 0.9))
    g.box((-W - 0.5, -D - 1.6, 16.5), (W + 0.5, -D - 0.2, 18.2), "m_paint_steel_tower", srgb("#4A4C4D"))
    # the dark hall inside, seen through the gap
    g.box((-W + 0.2, -D + 0.2, -0.05), (W - 0.2, D - 0.2, 0.06), "nosnow_interior", (0.06, 0.058, 0.055))
    g.box((-W + 0.2, D - 0.4, 0.0), (W - 0.2, D - 0.2, Hh), "nosnow_interior", (0.035, 0.035, 0.035))
    # the roof: a low pitch, ribbed, with roof lights and solar panels on the south slope
    pitch = 4.0
    zr = Hh + W * math.tan(math.radians(pitch))
    for s in (-1, 1):
        p = [(s * (W + 0.4), -D - 0.4, Hh - 0.03), (0.0, -D - 0.4, zr), (0.0, D + 0.4, zr), (s * (W + 0.4), D + 0.4, Hh - 0.03)]
        if s > 0:
            p = [p[0], p[3], p[2], p[1]]
        g.poly(p, "m_zinc", jit(srgb("#9EA09E"), rng, 0.03))
        for y in np.arange(-D, D, 6.0):
            for x0 in np.arange(1.5, W - 1.0, 2.4):
                if s > 0 and rng.random() < 0.85:      # solar rows on the +X slope
                    zz = Hh + (W - x0 - 1.0) * math.tan(math.radians(pitch)) + 0.18
                    g.box((x0, y + 0.4, zz), (x0 + 2.0, y + 5.6, zz + 0.06), "m_solar", (1, 1, 1))
        for y in np.arange(-D + 3.0, D, 12.0):        # roof lights
            g.box((-W * 0.6, y, zr - 0.6 + 0.05), (-W * 0.2, y + 2.0, zr - 0.1), "glass_window", (0.4, 0.42, 0.45))
    g.beam((0.0, -D - 0.5, zr + 0.1), (0.0, D + 0.5, zr + 0.1), 0.5, 0.25, "m_zinc", srgb("#8C8E8C"))
    # plant on the roof and an annexe of offices on the -X side
    g.box((-W - 9.0, -D + 6.0, -0.1), (-W, -D + 26.0, 8.0), "m_alu_clad", srgb("#7C8584"), bevel=True)
    for z in (2.2, 5.6):
        g.box((-W - 9.05, -D + 7.0, z), (-W - 9.0, -D + 25.0, z + 1.6), "glass_window", (0.25, 0.27, 0.3))
    g.box((-W - 9.4, -D + 5.6, 8.0), (-W + 0.2, -D + 26.4, 8.4), "m_zinc", srgb("#6E716F"))
    # transporter rails out of the door toward the pad, and the second Crane lying on its cradles, half out
    for s in (-3.5, 3.5):
        g.box((s - 0.08, -39.5, 0.04), (s + 0.08, D - 2.0, 0.22), "nosnow_steel_track", (0.82, 0.8, 0.76))
    g.push(vg.translate(0.0, 10.0, 4.2) @ np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0], [0, 0, 0, 1]], float))
    def lie_col(t, z, r):
        return tuple(np.array(WHITE) * (0.9 + 0.08 * _streak(t, z, 1.5, 1.0)) if not (33 < z < 37.5) else np.array(RED))
    shell(g, [(R1 + 0.1, 0.0), (R1, 2.6), (R1, 44.0), (R1 + 0.02, 45.4)], 48, "m_air_paint_crane", lie_col, cap_bottom=True, cap_top=True)
    g.pop()
    for y in (-30.0, -18.0, -6.0, 6.0):
        g.box((-3.4, y - 0.8, 0.1), (3.4, y + 0.8, 1.6), "m_paint_steel_tower", srgb("#C79A2E"), bevel=True)
        g.box((-3.0, y - 0.6, 1.6), (3.0, y + 0.6, 2.2), "m_paint_steel_tower", srgb("#3C3D3E"))
    # the rail siding along the +X side: freight comes in here (tank wagons, modules)
    g.push(vg.translate(W + 4.5, 0.0, 0.0) @ vg.rot_z(90.0))
    ik.siding(g, -39.0, 34.0, 0.0, 0.05, rng, stop="x0", rust=0.8)
    g.pop()
    g.box((W + 0.2, -D + 2.0, -0.1), (W + 2.8, D - 2.0, 1.1), "m_stone_concrete", jit(CONC, rng, 0.03), bevel=True)    # loading dock
    for y in np.arange(-D + 4.0, D - 4.0, 8.0):
        g.box((W - 0.05, y, 1.1), (W + 0.05, y + 4.5, 5.0), "m_alu_clad", srgb("#7A7E7D"))       # dock doors
    # clutter: containers, a forklift's pallets, a skip, cable drums
    for (x, y, rot, c) in ((-21.0, -36.0, 0, srgb("#6E3A2C")), (-21.0, -33.2, 3, srgb("#36556A")), (21.5, -36.0, 90, srgb("#8A8D8C"))):
        g.push(vg.translate(x, y, 0.0) @ vg.rot_z(rot))
        g.box((-3.0, -1.2, 0.0), (3.0, 1.2, 2.6), "m_paint_steel_tank", jit(c, rng, 0.05), bevel=True)
        for xx in np.arange(-2.8, 3.0, 0.3):
            g.box((xx - 0.05, -1.24, 0.1), (xx + 0.05, 1.24, 2.5), "m_paint_steel_tank", tuple(np.array(c) * 0.85))
        g.pop()
    word = mark_mask(CROP_WORD, 360)
    bird = mark_mask(CROP_BIRD, 260)
    # on the +X long wall (the siding side, toward the pad and the sea once laid), reading from -Y to +Y as seen from outside
    trace(g, word, lambda sv, tv: ((W + 0.13, -D + 12.0 + sv, 10.0 + tv), (1.0, 0.0, 0.0)), 34.0, 5.6, "m_paint_steel_tank", tuple(np.array(RED) * 0.9))
    trace(g, bird, lambda sv, tv: ((W + 0.13, D - 14.0 + sv, 10.6 + tv), (1.0, 0.0, 0.0)), 9.0, 4.4, "m_paint_steel_tank", tuple(np.array(RED) * 0.9))
    vehicle(g, -W - 4.0, -D - 4.0, 80.0, rng, "van", srgb("#2E4A6A"))
    vehicle(g, -W - 4.5, -D + 1.5, 86.0, rng, "van")
    vehicle(g, -W - 3.0, -D + 30.0, 2.0, rng, "pickup")
    g.anchor("door", (0.0, -D, 0.0))
    g.anchor("siding_end", (W + 4.5, 34.0, 0.3))
    return dict(main=g)


# ---------------------------------------------------------------------------------------------------- the tank farm
def build_tanks():
    g = vg.Geo(seed=31)
    rng = random.Random(31)
    _ground(g, -23.5, 23.5, -19.5, 19.5, rng)
    # the bund: a low concrete wall round the methane tanks
    for (a, b) in (((-22, -18), (4, -18)), ((4, -18), (4, 18)), ((4, 18), (-22, 18)), ((-22, 18), (-22, -18))):
        x0, x1 = sorted((a[0], b[0]))
        y0, y1 = sorted((a[1], b[1]))
        g.box((x0 - 0.25, y0 - 0.25, -0.1), (x1 + 0.25, y1 + 0.25, 1.2), "m_stone_concrete", jit(CONC, rng, 0.03), bevel=True)
    # three horizontal methane tanks on saddles
    for k, y in enumerate((-11.0, 0.0, 11.0)):
        g.push(vg.translate(-9.0, y, 3.6) @ np.array([[0, 0, 1, 0], [0, 1, 0, 0], [-1, 0, 0, 0], [0, 0, 0, 1]], float))
        prof = [(0.0, -12.5), (1.6, -12.3), (2.6, -11.4), (3.0, -10.0)] + [(3.0, z) for z in (-6.0, 0.0, 6.0)] + [(3.0, 10.0), (2.6, 11.4), (1.6, 12.3), (0.0, 12.5)]
        shell(g, prof, 40, "m_paint_steel_tank", lambda t, z, r: tuple(np.array(TANKW) * (0.88 + 0.1 * _streak(t, z, 1.5, k + 2.0) - 0.12 * max(-math.sin(t), 0) ** 3)))
        g.pop()
        for x in (-18.0, -9.0, 0.0):
            g.box((x - 0.6, y - 2.4, 0.0), (x + 0.6, y + 2.4, 1.6), "m_stone_concrete", jit(CONC, rng, 0.04), bevel=True)
        # a walkway on top
        g.box((-20.0, y - 0.5, 6.62), (2.0, y + 0.5, 6.7), "m_paint_steel_tower", srgb("#C79A2E"))
    # two oxygen spheres on legs
    for (sx, sy) in ((14.0, -9.0), (14.0, 9.0)):
        zc = 9.0
        for k in range(8):
            t = TAU * k / 8
            g.beam((sx + 5.2 * math.cos(t), sy + 5.2 * math.sin(t), 0.0), (sx + 5.0 * math.cos(t), sy + 5.0 * math.sin(t), zc), 0.45, 0.45, "m_paint_steel_tank", TANKW, up=(0, 0, 1))
        prof = [(math.sin(a) * 6.0, zc - math.cos(a) * 6.0) for a in np.linspace(0, math.pi, 19)]
        prof[0], prof[-1] = (0.0, prof[0][1]), (0.0, prof[-1][1])
        shell(g, prof, 40, "m_paint_steel_tank", lambda t, z, r: tuple(np.array(TANKW) * (0.9 + 0.08 * _streak(t, z, 1.2, sx + sy) - 0.15 * max(9.0 - z, 0) / 6.0)))
        g.lathe([(0.0, zc + 6.0), (0.4, zc + 6.0), (0.4, zc + 7.2), (0.0, zc + 7.2)], 10, "m_paint_steel_tank", STEEL, center=(sx, sy, 0))
        g.tube([(sx, sy, zc + 7.0), (sx, sy, zc + 7.6), (sx - 1.5, sy, zc + 7.6)], 0.12, "m_paint_steel_tank", STEEL, segs=6)
    vehicle(g, 15.5, 16.0 - 0.0 - 32.0 + 0.0, 90.0, rng, "tanker")
    g.anchor("vent_a", (14.0 - 1.5, -9.0, 16.6))
    g.anchor("vent_b", (14.0 - 1.5, 9.0, 16.6))
    # vent stack and pipe rack to the pad (-X out of the farm)
    g.lathe([(0.0, 0.0), (0.5, 0.0), (0.35, 22.0), (0.0, 22.0)], 12, "m_paint_steel_tower", srgb("#8E908F"), center=(0.0, -16.0, 0.0))
    g.anchor("vent_stack", (0.0, -16.0, 22.2))
    for x in np.arange(-22.0, 22.0, 4.0):
        g.box((x - 0.12, 15.5 - 0.12, 0.0), (x + 0.12, 15.5 + 0.12, 3.0), "m_paint_steel_tower", STEEL)
        g.box((x - 0.15, 14.6, 2.8), (x + 0.15, 16.4, 3.0), "m_paint_steel_tower", STEEL)
    for k, (r, col) in enumerate(((0.35, TANKW), (0.3, srgb("#C8B25A")), (0.25, srgb("#9A9C9E")))):
        yy = 14.9 + 0.6 * k
        g.tube([(23.4, yy, 3.0 + r), (-23.4, yy, 3.0 + r)], r, "m_paint_steel_tank", col, segs=10)
    # a control hut and a fence line
    g.box((6.0, -2.0, -0.1), (10.0, 2.0, 3.0), "m_alu_clad", srgb("#7C8584"), bevel=True)
    for x in np.arange(-23.0, 23.0, 3.0):
        g.box((x - 0.04, -19.0 - 0.04, 0.0), (x + 0.04, -19.0 + 0.04, 2.4), "m_zinc", (0.7, 0.7, 0.68))
    g.box((-23.0, -19.02, 0.2), (23.0, -18.98, 2.3), "m_zinc", (0.55, 0.56, 0.55))
    return dict(main=g)
