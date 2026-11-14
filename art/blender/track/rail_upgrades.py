"""The railway's later eras (docs/art/eras.md; the contract's track frame): track upgraded in place, electrification, colour
lights, noise walls and level crossings with barriers.

  track_panel_concrete_2m          1965: flat-bottom welded rail on concrete sleepers with steel clips, on the same ballast bed
  track_panel_slab_2m              1995: slab track, no ballast: a concrete base layer, a precast slab, rails on fastening plates
  track_catenary_mast_1965_a       an H-section steel mast with a cantilever and registration arm, beside one track
  track_catenary_portal_1965_a     a steel portal over two tracks 8 m apart (two tiles), with a drop arm over each
  track_catenary_mast_1995_a       a slim tubular mast with a tubular cantilever
  track_catenary_wire_8m           the contact wire, the catenary (messenger) wire and droppers for one 8 m tile
  prop_rail_signal_colour_1965     a four-aspect colour light on a post with a ladder
  prop_rail_signal_colour_2000     a compact LED three-aspect head on a short post
  prop_rail_noisewall_8m           a 3 m noise wall: absorbent panels below, glazing above
  prop_rail_crossing_barrier_1965  + _boom   a lifting barrier with its light mast (two red, one amber)
  prop_rail_crossing_barrier_2000  + _boom   the same of today (LED lamps, galvanised)
  prop_rail_crossing_deck_concrete a level crossing surface of concrete panels with asphalt ramps, for tarmac roads

  tools/buildpc/bl.sh track art/blender/track/rail_upgrades.py --only=export,review
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import kit  # noqa: E402
import lib  # noqa: E402
import plain  # noqa: E402
import props_road as pr  # noqa: E402
import roads  # noqa: E402
from lib import compat, shapes  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = kit.ARGS
SAMPLES = int(ARGS.get("samples", 48))
RAIL_TOP = kit.RAIL_TOP
GAUGE = kit.GAUGE
SLEEPER = "m_concrete_sleeper"         # matte class: grime, no moss
CONTACT_Z = RAIL_TOP + 5.10           # contact wire height above the terrain (5.1 m over the rail)
MESSENGER_Z = RAIL_TOP + 6.30
GALV, PAINT, CONC, GLASS = pr.GALV, pr.PAINT, pr.CONC, pr.GLASS


def log(msg):
    print("RU:", msg)
    sys.stdout.flush()


pr.SETS["m_tarmac_road"] = ("road_asphalt", 2.0)          # the crossing deck's tarmac, mapped like the furniture's sets


def materials():
    kit.materials()
    roads.road_materials()
    pr.materials()
    kit._material(SLEEPER, "guideway_concrete", 0.85) if os.path.exists(os.path.join(kit.WORK, "guideway_concrete_bc.png")) else \
        kit._material(SLEEPER, "road_kerb_concrete", 0.85)


# ---------------------------------------------------------------- flat-bottom rail

FB_HALF = [(0.075, 0.0), (0.075, 0.011), (0.030, 0.026), (0.0085, 0.046), (0.0085, 0.133), (0.020, 0.141), (0.036, 0.145), (0.036, 0.166),
           (0.030, 0.1715)]
FB_H = 0.1725


def fb_profile():
    pts = FB_HALF + [(0.0, FB_H)] + [(-x, z) for x, z in reversed(FB_HALF[1:])]
    return np.array(pts)


def fb_rail(side, y0=0.0, y1=2.0, seg=0.25, seed=0, rust=1.0):
    """A flat-bottom rail, canted 1 in 20, its gauge face at +-GAUGE/2 and its top at RAIL_TOP. The middle of the head's top is polished
    steel (slot nosnow_steel_track), the rest rail iron (m_track_trim)."""
    prof = fb_profile()
    m = len(prof)
    x, z = plain.rail_ring_xz(side, prof, True)
    ys = np.linspace(y0, y1, int(round((y1 - y0) / seg)) + 1)
    V = np.concatenate([np.stack([x, np.full(m, y), z], 1) for y in ys])
    top = {len(FB_HALF) - 1, len(FB_HALF)}               # the two segments either side of the crown
    seglen = np.hypot(np.diff(np.append(prof[:, 0], prof[0, 0])), np.diff(np.append(prof[:, 1], prof[0, 1])))
    arc = np.concatenate([[0.0], np.cumsum(seglen)])
    rs = np.random.RandomState(seed)
    u0 = rs.uniform(0, kit.ATLAS_M)
    F, UV, mats = [], [], []
    for i in range(len(ys) - 1):
        ua, ub = (ys[i] + u0) / kit.ATLAS_M, (ys[i + 1] + u0) / kit.ATLAS_M
        for j in range(m):
            j1 = (j + 1) % m
            F.append((i * m + j, (i + 1) * m + j, (i + 1) * m + j1, i * m + j1))
            if j in top:
                va, vb = kit.strip_v("steel", 0.01, 0.0), kit.strip_v("steel", 0.01, seglen[j])
                mats.append("nosnow_steel_track")
            else:
                k = min(1.0, 0.48 / arc[-1])
                va, vb = kit.strip_v("iron", 0.006, arc[j] * k), kit.strip_v("iron", 0.006, arc[j + 1] * k)
                mats.append("m_track_trim")
            UV += [(ua, va), (ub, va), (ub, vb), (ua, vb)]
    if kit.orient_outward(V, F) is False:
        F = [tuple(reversed(f)) for f in F]
        UV2 = []
        for q in range(len(F)):
            UV2 += list(reversed(UV[4 * q:4 * q + 4]))
        UV = UV2
    ob = shapes.from_arrays("rail", V, F, UV, smooth=False)
    shapes.smooth_shade(ob, 40.0)
    me = ob.data
    me.materials.clear()
    for s in ("m_track_trim", "nosnow_steel_track"):
        me.materials.append(bpy.data.materials[s])
    me.polygons.foreach_set("material_index", np.array([0 if q == "m_track_trim" else 1 for q in mats], np.int32))
    kit.tint(ob, (0.82 * rust, 0.74 * rust, 0.66 * rust))
    return ob


def rail_foot_x(side):
    return side * (GAUGE / 2 + 0.036)


# ---------------------------------------------------------------- the panels

def clip(A, x, y, side):
    """A steel spring clip (an open loop pressing the rail foot) and its cast shoulder."""
    sx = side
    A.box((0.05, 0.1, 0.05), (x + sx * 0.105, y, 0.268 + 0.025), pr.PAINT, (0.32, 0.28, 0.25), ch=0.006)
    path = [(x + sx * 0.12, y - 0.04, 0.29), (x + sx * 0.06, y - 0.04, 0.305), (x + sx * 0.045, y, 0.300), (x + sx * 0.06, y + 0.04, 0.305), (x + sx * 0.12, y + 0.04, 0.29)]
    A.tube(path, 0.0085, pr.PAINT, (0.30, 0.24, 0.2), 6, caps=True)


def build_concrete_panel(seed=21):
    A = pr.Asm()
    bed = plain.build_bed(2.0, laps=True, mat="m_track_ballast")
    A.parts.append(bed)
    rs = np.random.RandomState(seed)
    for i, yc in enumerate(plain.sleeper_ys(2.0)):
        # a monobloc sleeper: wider and deeper under the rail seats, waisted in the middle
        xs = [-1.25, -1.05, -0.55, -0.25, 0.25, 0.55, 1.05, 1.25]
        hz = [0.17, 0.21, 0.21, 0.175, 0.175, 0.21, 0.21, 0.17]
        wb_ = [0.26, 0.30, 0.30, 0.24, 0.24, 0.30, 0.30, 0.26]
        wt = [0.20, 0.22, 0.22, 0.17, 0.17, 0.22, 0.22, 0.20]
        top = 0.268
        rings = []
        for x, h, b, t in zip(xs, hz, wb_, wt):
            rings.append([(x, yc - b / 2, top - h), (x, yc + b / 2, top - h), (x, yc + t / 2, top), (x, yc - t / 2, top)])
        sl = kit.loft(rings, "sleeper")
        pr.box_uv(sl, 2.4)
        shapes.set_material(sl, SLEEPER)
        g = rs.uniform(0.78, 0.95)
        kit.tint(sl, (g, g * 0.98, g * 0.94))
        A.parts.append(sl)
        for side in (-1, 1):
            fx = rail_foot_x(side)
            A.box((0.17, 0.2, 0.0095), (fx, yc, top + 0.00475), pr.RUBBER, (1, 1, 1), ch=0.002)      # the rail pad, up to the rail foot
            clip(A, fx, yc, side)
            clip(A, fx, yc, -side)
    for side in (-1, 1):
        A.parts.append(fb_rail(side, seed=seed + side))
    return A


def build_slab_panel(seed=23):
    A = pr.Asm()
    # the hydraulically bound base layer and the precast slab: a cross-section lofted along the panel, a ring every 0.25 m
    sec = [(-1.65, -0.25), (1.65, -0.25), (1.65, 0.03), (1.6, 0.05), (1.29, 0.05), (1.29, 0.228), (1.27, 0.248), (-1.27, 0.248), (-1.29, 0.228),
           (-1.29, 0.05), (-1.6, 0.05), (-1.65, 0.03)]
    ys = np.linspace(0.0, 2.0, 9)
    body = kit.loft([[(x, float(y), z) for x, z in sec] for y in ys], "slab", cap_start=False, cap_end=False)
    pr.box_uv(body, 2.4)
    shapes.set_material(body, CONC)
    P = shapes.verts_of(body)
    t = np.ones((len(P), 3)) * 0.95
    t[P[:, 2] < 0.06] *= 0.78                                     # the base layer darker, wetter
    t[np.abs(P[:, 0]) < 0.4] *= 0.85                              # a dark band down the middle where brake dust settles
    kit.tint_array(body, t)
    A.parts.append(body)
    for yc in plain.sleeper_ys(2.0):
        for side in (-1, 1):
            fx = rail_foot_x(side)
            A.box((0.38, 0.30, 0.012), (fx, yc, 0.254), pr.RUBBER, (1, 1, 1), ch=0.003)                  # the base plate pad
            A.box((0.34, 0.26, 0.0175), (fx, yc, 0.26875), pr.PAINT, (0.28, 0.27, 0.27), ch=0.004)    # the plate, up to the rail foot
            for k in (-1, 1):
                x = fx + k * 0.12
                A.box((0.06, 0.16, 0.035), (x, yc, 0.27 + 0.017), pr.PAINT, (0.18, 0.17, 0.17), ch=0.008)  # guide plates
                A.tube([(x + k * 0.015, yc - 0.05, 0.31), (x - k * 0.035, yc, 0.296), (x + k * 0.015, yc + 0.05, 0.31)], 0.008, pr.PAINT, (0.22, 0.2, 0.18), 6)
                A.lathe([(0.0, 0.0), (0.016, 0.0), (0.016, 0.02), (0.0, 0.022)], (x + k * 0.02, yc, 0.31), pr.PAINT, (0.2, 0.19, 0.18), 6)
    for side in (-1, 1):
        A.parts.append(fb_rail(side, seed=seed + side, rust=1.05))
    return A


# ---------------------------------------------------------------- catenary

def h_column(A, x, y, z0, z1, w=0.30, d=0.20, slot=None, tint=(1.0, 1.0, 0.98)):
    """An H-section steel column: two flanges and a web."""
    slot = slot or GALV
    for k in (-1, 1):
        A.box((w, 0.018, z1 - z0), (x, y + k * (d / 2 - 0.009), (z0 + z1) / 2), slot, tint, ch=0.003)
    A.box((0.014, d - 0.03, z1 - z0), (x, y, (z0 + z1) / 2), slot, tint, ch=0.002)


def insulator(A, a, b, r=0.045):
    """A stack of sheds along a line from a to b (a porcelain or composite insulator)."""
    a, b = np.array(a, float), np.array(b, float)
    n = 6
    A.tube([tuple(a), tuple(b)], r * 0.35, GLASS, (0.35, 0.3, 0.28), 8)
    for k in range(1, n):
        c = a + (b - a) * k / n
        d = (b - a) / np.linalg.norm(b - a)
        ob = shapes.lathe([(0.0, -0.008), (r, -0.004), (r, 0.004), (0.0, 0.008)], 12, name="shed", close_bottom=True)
        q = Vector((0, 0, 1)).rotation_difference(Vector(d))
        ob.matrix_world = Matrix.Translation(Vector(c)) @ q.to_matrix().to_4x4()
        shapes.apply_transform(ob)
        A.add(ob, GLASS, (0.35, 0.3, 0.28))


def cantilever(A, xm, tubular=False):
    """From a mast at x = xm (> 0) to the wire over x = 0: the bracket tube, the stay, the registration arm."""
    zt, zb = MESSENGER_Z + 0.25, CONTACT_Z + 0.35
    r = 0.04 if tubular else 0.03
    insulator(A, (xm - 0.05, 0, zt), (xm - 0.6, 0, zt - 0.04))
    insulator(A, (xm - 0.05, 0, zb), (xm - 0.6, 0, zb + 0.02))
    A.tube([(xm - 0.6, 0, zt - 0.04), (-0.35, 0, MESSENGER_Z + 0.02)], r * 0.8, GALV, (0.8, 0.8, 0.82), 8)        # the stay
    A.tube([(xm - 0.6, 0, zb + 0.02), (-0.45, 0, zb - 0.02)], r, GALV, (0.8, 0.8, 0.82), 8)                       # the bracket tube
    A.tube([(0.15, 0, MESSENGER_Z + 0.02), (0.15, 0, zb)], 0.02, GALV, (0.75, 0.75, 0.75), 6)
    A.tube([(-0.35, 0, zb - 0.01), (0.25, 0, CONTACT_Z + 0.02)], 0.016, GALV, (0.75, 0.75, 0.75), 6)              # the registration arm
    A.box((0.06, 0.05, 0.05), (0.0, 0.0, CONTACT_Z + 0.03), PAINT, (0.45, 0.35, 0.25), ch=0.006)                 # the clamp
    A.box((0.08, 0.06, 0.06), (0.0, 0.0, MESSENGER_Z + 0.03), PAINT, (0.45, 0.35, 0.25), ch=0.006)


def build_mast_1965():
    A = pr.Asm()
    xm = 3.1
    A.box((0.7, 0.7, 0.45), (xm, 0.0, 0.05), CONC, (0.85, 0.85, 0.82), ch=0.03)          # the foundation block
    h_column(A, xm, 0.0, 0.25, MESSENGER_Z + 0.55)
    cantilever(A, xm)
    A.anchors.update({"contact": [0.0, 0.0, CONTACT_Z], "messenger": [0.0, 0.0, MESSENGER_Z]})
    return A, dict(era_from=1955, era_to=1995, notes="Catenary mast of 1965: an H-section steel column 3.1 m to the +X side of the track centre, cantilever to the wires over x = 0. "
                   "Origin on the ground at the track's centre line where the mast stands; one about every 48 to 64 m (six to eight tiles), wires between (track_catenary_wire_8m).")


def build_mast_1995():
    A = pr.Asm()
    xm = 3.0
    A.lathe([(0.32, -0.3), (0.32, 0.12), (0.0, 0.12)], (xm, 0, 0), CONC, (0.9, 0.9, 0.88), 20)
    A.lathe([(0.23, 0.12), (0.23, 0.16), (0.12, 0.17), (0.11, 2.0), (0.09, MESSENGER_Z + 0.6), (0.0, MESSENGER_Z + 0.62)], (xm, 0, 0), GALV, (0.9, 0.9, 0.92), 16)
    cantilever(A, xm, tubular=True)
    A.anchors.update({"contact": [0.0, 0.0, CONTACT_Z], "messenger": [0.0, 0.0, MESSENGER_Z]})
    return A, dict(era_from=1990, era_to=2050, notes="Tubular cantilever catenary mast of the high-speed era, 3.0 m to the +X side; origin on the ground at the track centre line where it stands.")


def build_portal_1965():
    A = pr.Asm()
    x0, x1 = -3.2, 8.0 + 3.2                                      # two tracks, 8 m apart (two tiles): over x = 0 and x = 8
    for x in (x0, x1):
        A.box((0.8, 0.8, 0.45), (x, 0.0, 0.05), CONC, (0.85, 0.85, 0.82), ch=0.03)
        h_column(A, x, 0.0, 0.25, MESSENGER_Z + 1.25, w=0.34, d=0.24)
    zb = MESSENGER_Z + 0.95
    for dz in (0.0, 0.5):                                           # a lattice boom: two chords and diagonals
        for dy in (-0.25, 0.25):
            A.box((x1 - x0 + 0.3, 0.06, 0.06), ((x0 + x1) / 2, dy, zb + dz), GALV, (0.95, 0.95, 0.93), ch=0.005)
    n = 16
    for k in range(n):
        xa = x0 + (x1 - x0) * k / n
        xb = x0 + (x1 - x0) * (k + 1) / n
        for dy in (-0.25, 0.25):
            A.tube([(xa, dy, zb), (xb, dy, zb + 0.5)] if k % 2 == 0 else [(xa, dy, zb + 0.5), (xb, dy, zb)], 0.018, GALV, (0.95, 0.95, 0.93), 5)
    for xt in (0.0, 8.0):                                           # a drop over each track: insulators, a short cantilever
        A.tube([(xt + 0.3, 0, zb), (xt + 0.3, 0, CONTACT_Z + 0.5)], 0.035, GALV, (0.65, 0.65, 0.62), 8)
        insulator(A, (xt + 0.3, 0, MESSENGER_Z + 0.5), (xt + 0.3, 0, MESSENGER_Z + 0.12))
        A.tube([(xt + 0.3, 0, MESSENGER_Z + 0.12), (xt, 0, MESSENGER_Z + 0.03)], 0.02, GALV, (0.75, 0.75, 0.75), 6)
        A.tube([(xt + 0.3, 0, CONTACT_Z + 0.5), (xt + 0.25, 0, CONTACT_Z + 0.25), (xt - 0.3, 0, CONTACT_Z + 0.04)], 0.016, GALV, (0.75, 0.75, 0.75), 6)
        A.box((0.06, 0.05, 0.05), (xt, 0.0, CONTACT_Z + 0.03), PAINT, (0.45, 0.35, 0.25), ch=0.006)
        A.box((0.08, 0.06, 0.06), (xt, 0.0, MESSENGER_Z + 0.03), PAINT, (0.45, 0.35, 0.25), ch=0.006)
    A.anchors.update({"contact_0": [0.0, 0.0, CONTACT_Z], "messenger_0": [0.0, 0.0, MESSENGER_Z], "contact_1": [8.0, 0.0, CONTACT_Z],
                      "messenger_1": [8.0, 0.0, MESSENGER_Z]})
    return A, dict(era_from=1955, era_to=1995, tracks_x=[0.0, 8.0],
                   notes="Catenary portal of 1965 over two parallel tracks 8 m apart (two tiles): origin on the ground at the centre line of the -X track; "
                         "the other track at x = 8. Columns 3.2 m outside each track.")


def build_wire_8m():
    """Contact wire and messenger with droppers for one tile along +Y from y = 0 (like a track panel), a vertex every 0.5 m so it bends."""
    A = pr.Asm()
    ys = np.linspace(0.0, 8.0, 17)
    A.tube([(0.0, float(y), CONTACT_Z) for y in ys], 0.0062, PAINT, (0.42, 0.30, 0.22), 6, caps=False)            # copper gone brown
    A.tube([(0.0, float(y), MESSENGER_Z) for y in ys], 0.0055, PAINT, (0.42, 0.30, 0.22), 6, caps=False)
    for y in (2.0, 6.0):
        A.tube([(0.0, y, CONTACT_Z + 0.005), (0.0, y, MESSENGER_Z - 0.005)], 0.0025, PAINT, (0.4, 0.3, 0.22), 4, caps=False)
    return A, dict(era_from=1930, era_to=2050, notes="Overhead wires for one tile, laid along the track like a panel (y = 0 .. 8, x = 0 the track centre). "
                   "Contact wire 5.1 m above the rail, messenger 1.2 m above it, droppers every 4 m. Bend it with the track.")


# ---------------------------------------------------------------- colour lights

def signal_head(A, at, aspects, w=0.36, pitch=0.24, led=False):
    """A head facing -Y with lenses top to bottom, hoods, and a backboard with a white border."""
    x, y, z = at
    h = pitch * len(aspects) + 0.12
    A.box((w * 0.75, 0.22, h), (x, y + 0.06, z), PAINT, (0.05, 0.05, 0.055), ch=0.03)
    A.box((w * 1.55, 0.02, h + 0.24), (x, y + 0.18, z), PAINT, (0.04, 0.04, 0.045), ch=0.02)
    A.box((w * 1.6, 0.012, h + 0.29), (x, y + 0.19, z), PAINT, (0.86, 0.85, 0.82), ch=0.01)
    for k, slot in enumerate(aspects):
        zk = z + h / 2 - 0.06 - pitch * (k + 0.5)
        r = 0.085 if not led else 0.07
        A.lathe([(0.0, 0.0), (r, 0.0), (r, 0.01), (0.0, 0.02)], (x, y - 0.06, zk), slot, (1, 1, 1), 18, rot=(90, 0, 0))
        A.lathe([(r + 0.01, 0.0), (r + 0.016, 0.0), (r + 0.016, 0.16 if not led else 0.1), (r + 0.01, 0.16 if not led else 0.1)], (x, y - 0.06, zk), PAINT,
                (0.05, 0.05, 0.055), 14, rot=(90, 0, 0))
        A.anchors[f"light_{k}"] = [x, y - 0.1, zk]


def build_signal_1965():
    A = pr.Asm()
    A.box((0.6, 0.6, 0.3), (0, 0, 0.0), CONC, (0.85, 0.85, 0.82), ch=0.02)
    A.lathe([(0.09, 0.15), (0.08, 4.6), (0.0, 4.6)], (0, 0, 0), PAINT, (0.3, 0.31, 0.3), 12)
    for z in np.arange(0.5, 3.8, 0.3):                              # the ladder
        A.box((0.36, 0.025, 0.025), (0, 0.22, float(z)), GALV, (0.6, 0.6, 0.6), ch=0.004)
    for x in (-0.18, 0.18):
        A.box((0.025, 0.03, 3.5), (x, 0.22, 2.1), GALV, (0.6, 0.6, 0.6), ch=0.004)
    A.box((0.8, 0.6, 0.04), (0, 0.15, 3.85), GALV, (0.55, 0.55, 0.55), ch=0.01)    # the platform
    for x in (-0.38, 0.38):
        A.tube([(x, 0.42, 3.86), (x, 0.42, 4.75)], 0.015, GALV, (0.6, 0.6, 0.6), 6)
    A.tube([(-0.38, 0.42, 4.75), (0.38, 0.42, 4.75)], 0.015, GALV, (0.6, 0.6, 0.6), 6)
    signal_head(A, (0, -0.15, 4.75), ["emit_amber", "emit_green", "emit_red", "emit_amber"])
    return A, dict(era_from=1955, era_to=2050, notes="Four-aspect colour light signal (top to bottom: yellow, green, red, yellow; anchors light_0..3), facing -Y "
                   "toward the approaching train, on a post with a ladder and platform. Stands 3.2 m left of its track's centre line, as the semaphore.")


def build_signal_2000():
    A = pr.Asm()
    A.lathe([(0.2, -0.2), (0.2, 0.08), (0.0, 0.08)], (0, 0, 0), CONC, (0.88, 0.88, 0.86), 16)
    A.lathe([(0.07, 0.08), (0.065, 3.2), (0.0, 3.2)], (0, 0, 0), GALV, (0.88, 0.88, 0.9), 12)
    signal_head(A, (0, -0.12, 3.35), ["emit_green", "emit_amber", "emit_red"], w=0.3, pitch=0.2, led=True)
    A.box((0.25, 0.15, 0.35), (0, 0.12, 1.2), GALV, (0.8, 0.8, 0.82), ch=0.01)     # the location box on the post
    return A, dict(era_from=1990, era_to=2050, notes="Compact LED three-aspect signal (green, yellow, red; anchors light_0..2) on a short galvanised post, facing -Y.")


# ---------------------------------------------------------------- noise wall

def build_noisewall():
    A = pr.Asm()
    for y in (-4.0, 0.0):                                           # posts at the start and the middle: the next length brings the one at +4
        h_column(A, 0.0, y, -0.3, 3.05, w=0.16, d=0.16, tint=(0.9, 0.9, 0.9))
    for k in range(2):
        yc = -2.0 + 4.0 * k
        for z0, z1 in ((0.0, 0.5), (0.5, 1.0), (1.0, 1.5), (1.5, 2.0)):
            A.box((0.12, 3.82, z1 - z0 - 0.01), (0.0, yc, (z0 + z1) / 2), pr.CONC, (0.62, 0.63, 0.62), ch=0.01)    # absorbent panels
            for r in np.arange(-1.8, 1.9, 0.3):
                A.box((0.02, 0.05, z1 - z0 - 0.04), (-0.07, yc + float(r), (z0 + z1) / 2), pr.CONC, (0.55, 0.56, 0.55), ch=0.004)
        A.box((0.03, 3.82, 0.95), (0.0, yc, 2.5), pr.GLASS_CLEAR, (1, 1, 1), ch=0.003)
        for z in (2.02, 2.98):
            A.box((0.08, 3.82, 0.05), (0.0, yc, z), GALV, (0.6, 0.6, 0.6), ch=0.006)
    return A, dict(era_from=1990, era_to=2050, notes="Noise wall, 8 m along Y (y = -4 .. 4), origin at its base's middle on the ground; the ribbed absorbent face toward -X "
                   "(the track). Lay lengths end to end; each brings the posts at -4 and 0.")


# ---------------------------------------------------------------- level crossing barriers

def build_barrier(era):
    A = pr.Asm()
    led = era == 2000
    A.box((0.8, 0.6, 0.25), (0, 0, 0.0), CONC, (0.86, 0.86, 0.84), ch=0.02)
    A.box((0.42, 0.42, 1.1), (0, 0, 0.67), GALV if led else PAINT, (0.85, 0.85, 0.87) if led else (0.9, 0.88, 0.8), ch=0.03)       # the barrier machine
    A.box((0.1, 0.1, 0.25), (0.26, 0, 1.0), PAINT, (0.1, 0.1, 0.1), ch=0.01)
    # the light mast beside it: two red lamps either side, an amber between above, on a black board with a white border
    mx = -0.6
    A.lathe([(0.07, 0.12), (0.065, 3.4), (0.0, 3.4)], (mx, 0, 0), GALV if led else PAINT, (0.85, 0.85, 0.87) if led else (0.25, 0.26, 0.25), 12)
    A.box((1.15, 0.03, 0.5), (mx, -0.12, 2.55), PAINT, (0.04, 0.04, 0.045), ch=0.015)
    A.box((1.2, 0.02, 0.55), (mx, -0.11, 2.55), PAINT, (0.86, 0.85, 0.82), ch=0.01)
    for k, (dx, slot) in enumerate(((-0.38, "emit_red"), (0.38, "emit_red"))):
        A.lathe([(0.0, 0.0), (0.1, 0.0), (0.1, 0.012), (0.0, 0.024)], (mx + dx, -0.15, 2.5), slot, (1, 1, 1), 18, rot=(90, 0, 0))
        A.lathe([(0.11, 0.0), (0.118, 0.0), (0.118, 0.14), (0.11, 0.14)], (mx + dx, -0.15, 2.5), PAINT, (0.04, 0.04, 0.045), 14, rot=(90, 0, 0))
        A.anchors[f"light_red_{'l' if k == 0 else 'r'}"] = [mx + dx, -0.2, 2.5]
    A.lathe([(0.0, 0.0), (0.08, 0.0), (0.08, 0.012), (0.0, 0.022)], (mx, -0.15, 2.86), "emit_amber", (1, 1, 1), 16, rot=(90, 0, 0))
    A.lathe([(0.09, 0.0), (0.096, 0.0), (0.096, 0.12), (0.09, 0.12)], (mx, -0.15, 2.86), PAINT, (0.04, 0.04, 0.045), 14, rot=(90, 0, 0))
    A.anchors["light_amber"] = [mx, -0.2, 2.86]
    A.box((0.2, 0.12, 0.25), (mx, 0.1, 3.0), PAINT, (0.85, 0.82, 0.3) if not led else (0.8, 0.8, 0.82), ch=0.01)       # the alarm
    A.anchors["boom_pivot"] = [0.0, 0.0, 1.05]
    return A, dict(era_from=1960 if not led else 1995, era_to=1999 if not led else 2050,
                   notes=f"Level crossing barrier of {era}: the machine at the origin (on the ground at the road's edge, the road to +X), the light mast beside it facing "
                         "-Y (the road traffic). The boom is its own mesh (_boom), kind rotor about Y at boom_pivot: 0 = down across the road, 85 = raised. "
                         "Lamps emit_red flash alternately, emit_amber before them.")


def build_boom(era):
    A = pr.Asm()
    L = 6.0
    n = 12
    for k in range(n):                                              # red and white bands
        x0, x1 = 0.15 + (L - 0.15) * k / n, 0.15 + (L - 0.15) * (k + 1) / n
        A.box((x1 - x0 - 0.002, 0.08, 0.1 if era == 1965 else 0.12), ((x0 + x1) / 2, 0, 0), PAINT, (0.6, 0.05, 0.04) if k % 2 == 0 else (0.88, 0.87, 0.84), ch=0.008)
    A.box((0.3, 0.16, 0.2), (0.0, 0, 0), PAINT, (0.2, 0.2, 0.2), ch=0.02)
    A.box((0.6, 0.1, 0.1), (-0.45, 0, 0), PAINT, (0.25, 0.25, 0.25), ch=0.01)          # the counterweight arm
    for x in (2.0, 4.0, L - 0.2):                                   # lamps on the boom
        A.lathe([(0.0, 0.0), (0.045, 0.0), (0.045, 0.03), (0.0, 0.035)], (x, -0.05, 0.08), "emit_red", (1, 1, 1), 10, rot=(90, 0, 0))
    if era == 2000:                                                 # the skirt of today's boom
        for k in range(10):
            x = 0.6 + 0.5 * k
            A.tube([(x, 0, -0.06), (x, 0, -0.55)], 0.008, GALV, (0.85, 0.85, 0.85), 5)
        A.tube([(0.6, 0, -0.55), (5.1, 0, -0.55)], 0.01, GALV, (0.85, 0.85, 0.85), 5)
    return A, {}


def build_deck_concrete():
    """A level crossing for a tarmac road over plain track, as the timber deck: the road along X from -4 to 4, 6 m wide (y -3 .. 3).
    Concrete panels with steel edges between and outside the rails (tops 4 mm under the rail top, 7 cm flangeways), asphalt ramps
    over the ballast shoulders down to the road at x = +-4."""
    A = pr.Asm()
    top = RAIL_TOP - 0.004
    gin = GAUGE / 2 - 0.07                                           # the inner panel's edge, a flangeway inside each gauge face
    gout = GAUGE / 2 + 0.072 + 0.06
    for k in range(3):                                              # the inner panels, three across the road
        yc = -2.0 + 2.0 * k
        A.box((2 * gin, 1.98, 0.17), (0.0, yc, top - 0.095), CONC, (0.62, 0.62, 0.6), ch=0.01)          # its top 1 cm under the tarmac skin
        A.box((2 * gin - 0.02, 1.96, 0.012), (0.0, yc, top - 0.006), "m_tarmac_road", (0.75, 0.75, 0.75), ch=0.002)
        for side in (-1, 1):
            A.box((0.02, 1.98, 0.05), (side * (gin - 0.01), yc, top - 0.025), GALV, (0.5, 0.48, 0.45), ch=0.003)
            A.box((1.2, 1.98, 0.17), (side * (gout + 0.6), yc, top - 0.095), CONC, (0.62, 0.62, 0.6), ch=0.01)
            A.box((1.18, 1.96, 0.012), (side * (gout + 0.6), yc, top - 0.006), "m_tarmac_road", (0.75, 0.75, 0.75), ch=0.002)
    # asphalt ramps from the outer panels down to the road at x = +-4
    for side in (-1, 1):
        xa, xb = gout + 1.2, 4.0
        prof = [(xa, top), (xb, 0.02), (xb, -0.12), (xa, -0.12)]
        ob = kit.prism([(side * x, z) for x, z in prof] if side > 0 else [(side * x, z) for x, z in reversed(prof)], -3.0, 3.0, "Y", name="ramp", chamfer=0.0)
        A.add(ob, "m_tarmac_road", (0.95, 0.95, 0.95))
    return A, dict(era_from=1950, era_to=2050, notes="Level crossing deck for tarmac roads: lies over plain panels (they stay under it), road along X from -4 to 4, 6 m wide; "
                   "concrete panels with tarmac tops between and outside the rails, flangeways 7 cm, asphalt ramps to the road at x = +-4.")


# ---------------------------------------------------------------- export and review

PIECES = [  # id, builder, category, kwargs for export
    ("track_panel_concrete_2m", lambda: (build_concrete_panel(), dict(era_from=1955, era_to=2050, length=2.0,
                                          notes="Plain line of the 1960s on: flat-bottom continuous welded rail on concrete sleepers with steel clips, on the plain bed. "
                                                "Ids, frame, length and ends as track_panel_a (y = 0 .. 2, rail top 0.45); tiles with itself, not with the bullhead panels.")), "track"),
    ("track_panel_slab_2m", lambda: (build_slab_panel(), dict(era_from=1990, era_to=2050, length=2.0,
                                      notes="Slab track of the high-speed era: no ballast; a concrete base layer 3.3 m wide (its top 5 cm above the terrain) and a slab 2.58 m "
                                            "wide, rails on fastening plates every 0.667 m. y = 0 .. 2, rail top 0.45.")), "track"),
    ("track_catenary_mast_1965_a", build_mast_1965, "track"),
    ("track_catenary_portal_1965_a", build_portal_1965, "track"),
    ("track_catenary_mast_1995_a", build_mast_1995, "track"),
    ("track_catenary_wire_8m", build_wire_8m, "track"),
    ("prop_rail_signal_colour_1965", build_signal_1965, "prop"),
    ("prop_rail_signal_colour_2000", build_signal_2000, "prop"),
    ("prop_rail_noisewall_8m", build_noisewall, "prop"),
    ("prop_rail_crossing_barrier_1965", lambda: build_barrier(1965), "prop"),
    ("prop_rail_crossing_barrier_1965_boom", lambda: build_boom(1965), "prop"),
    ("prop_rail_crossing_barrier_2000", lambda: build_barrier(2000), "prop"),
    ("prop_rail_crossing_barrier_2000_boom", lambda: build_boom(2000), "prop"),
    ("prop_rail_crossing_deck_concrete", build_deck_concrete, "prop"),
]


def export_all():
    lib.reset()
    materials()
    which = ARGS.get("ids", "")
    made = []
    for aid, fn, cat in PIECES:
        if which and aid not in which.split(","):
            continue
        A, info = fn()
        if isinstance(A, tuple):
            A, info = A
        ob = kit.finish(A.parts, aid, ao=True, samples=24, strength=0.85, floor=0.45, ground=not aid.endswith("_boom"))
        info = dict(info)
        notes = info.pop("notes", "")
        length = info.pop("length", None)
        info["age"] = 0.5
        parts = []
        if aid.startswith("prop_rail_crossing_barrier") and not aid.endswith("_boom"):
            parts = [{"mesh": aid + "_boom", "kind": "rotor", "at": A.anchors["boom_pivot"], "axis": [0, 1, 0], "rest_deg": 0, "clear_deg": 85}]
        kw = dict(ground=not (aid.endswith("_boom") or aid.startswith("track_panel") or aid == "track_catenary_wire_8m"))
        if aid.endswith("_boom"):
            kw["part_kind"] = "rotor"
        if aid.startswith("track_panel") or aid == "track_catenary_wire_8m":
            kw["wmask_ground_z"] = 0.0
        side = wb.export_asset(ob, aid, cat, vertex_color="ACTIVE", anchors=A.anchors, parts=parts, notes=notes, extra=info, length=length, strict=False, **kw)
        made.append((aid, side["tris"], side["problems"]))
        shapes.remove(ob)
    log("EXPORT DONE: " + "; ".join(f"{a} {t}{' PROBLEMS ' + str(p) if p else ''}" for a, t, p in made))


def review():
    """An electrified double track: a run of 1965 track (concrete sleepers) under portals and masts with wires, a colour light, a level
    crossing with barriers on a tarmac road; beside it a run of slab track with 1995 masts and a noise wall."""
    from weather import assets, preview
    sys.path.append(os.path.join(HERE, "..", "flora"))
    import scene as flora_scene
    lib.reset()
    root = wb.export_dir()
    cache = {}

    def load(cat, aid):
        if aid not in cache:
            with open(os.path.join(root, cat, aid + ".json")) as f:
                side = json.load(f)
            ob = assets.import_glb(os.path.join(root, cat, aid + ".glb"), aid)
            if "wmask" in side:
                side["wmask"]["path"] = os.path.join(root, cat, side["wmask"]["file"])
                i = side["wmask"].get("texcoord", len(ob.data.uv_layers) - 1)
                if 0 <= i < len(ob.data.uv_layers):
                    ob.data.uv_layers[i].name = "wmask"
            ob.hide_render = ob.hide_viewport = True
            cache[aid] = (ob, side)
        return cache[aid]

    placed = []

    def put(cat, aid, x, y, z=0.0, rz=0.0, extra_rot=None):
        ob, side = load(cat, aid)
        c = shapes.duplicate(ob, f"x_{aid}_{len(placed)}")
        c.hide_render = c.hide_viewport = False
        m = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        if extra_rot is not None:
            m = m @ extra_rot
        c.matrix_world = m
        placed.append((c, side))
        return c

    L = 64.0
    for xt in (0.0, 8.0):                                           # the 1965 double track
        for k in range(int(L / 2)):
            put("track", "track_panel_concrete_2m", xt, -L / 2 + 2.0 * k)
        for k in range(int(L / 8)):
            put("track", "track_catenary_wire_8m", xt, -L / 2 + 8.0 * k)
    put("track", "track_catenary_portal_1965_a", 0.0, -24.0)
    put("track", "track_catenary_portal_1965_a", 0.0, 24.0)
    put("track", "track_catenary_mast_1965_a", 0.0, 0.0)
    put("track", "track_catenary_mast_1965_a", 8.0, 0.0)
    put("prop", "prop_rail_signal_colour_1965", -3.2, -14.0)
    # a tarmac road crossing both tracks at y = 12
    for xr in (-32.0, -24.0, -16.0, -8.0, 16.0, 24.0):               # tiles end to end with the decks (x -4 .. 12)
        put("road", "road_tarmac_straight", xr, 12.0, 0.0, 90.0)
    put("prop", "prop_rail_crossing_deck_concrete", 0.0, 12.0)
    put("prop", "prop_rail_crossing_deck_concrete", 8.0, 12.0)
    for (bx, by, rz) in ((-4.3, 15.4, -90.0), (12.3, 8.6, 90.0)):       # each faces the traffic coming to it, its boom across that half of the road
        put("prop", "prop_rail_crossing_barrier_1965", bx, by, 0.0, rz)
        put("prop", "prop_rail_crossing_barrier_1965_boom", bx, by, 1.05, rz)
    # the slab track of today beside it, with tubular masts, a modern signal and a noise wall
    xs = 46.0
    for k in range(int(L / 2)):
        put("track", "track_panel_slab_2m", xs, -L / 2 + 2.0 * k)
    for k in range(int(L / 8)):
        put("track", "track_catenary_wire_8m", xs, -L / 2 + 8.0 * k)
    for y in (-24.0, 16.0):
        put("track", "track_catenary_mast_1995_a", xs, y)
    put("prop", "prop_rail_signal_colour_2000", xs - 3.2, -6.0)
    for k in range(int(L / 8)):
        put("prop", "prop_rail_noisewall_8m", xs + 5.0, -L / 2 + 4.0 + 8.0 * k, 0.0, 0.0)
    for (bx, by, rz) in ((xs - 4.6, 30.0, 180.0),):
        put("prop", "prop_rail_crossing_barrier_2000", bx, by, 0.0, rz)
        put("prop", "prop_rail_crossing_barrier_2000_boom", bx, by, 1.05, rz, Matrix.Rotation(math.radians(-85), 4, "Y"))
    g = flora_scene.ground(size=220.0, step=1.0, seed=5)
    V = shapes.verts_of(g)
    V[:, 2] = V[:, 2] * 0.2 - 0.03
    shapes.set_verts(g, V)
    bpy.context.view_layer.update()
    for c, side in placed:
        try:
            preview.apply(c, age=float(side.get("age", 0.5)), damp=0.35, soot=0.3, category=side.get("category", "track"),
                          mask=(side.get("wmask") or {}).get("path"), world=side.get("category") in ("track", "road"))
        except Exception as e:  # noqa: BLE001
            log(f"weathering preview failed on {c.name}: {e!r}")
    everything = [c for c, _ in placed] + [g]
    GAME = dict(sun_az=292.0, sun_el=24.0)
    tall = (34.0, 85.0, 2.8, 22.0)
    frames = [("ru_1_far", "far", (6.0, 8.0, 2.0), 225.0), ("ru_2_portal_near", tall, (4.0, 24.0, 4.0), 235.0),
              ("ru_3_crossing_near", "near", (4.0, 12.0, 1.0), 200.0), ("ru_4_concrete_macro", "macro", (0.0, -6.0, 0.3), 225.0),
              ("ru_5_slab_near", tall, (xs, -10.0, 3.0), 235.0), ("ru_6_slab_macro", "macro", (xs, -2.0, 0.3), 225.0)]
    only = ARGS.get("frames", "")
    for name, shot, tgt, az in frames:
        if only and not any(k in name for k in only.split(",")):
            continue
        try:
            wb.gamecam(everything, wb.out(name + ".jpg"), shot=shot, az=az, target=Vector(tgt), figure=True, ground=False, look="None", samples=SAMPLES, **GAME)
            log("rendered " + name)
        except Exception as e:  # noqa: BLE001
            log(f"FAILED {name}: {e!r}")
    log("REVIEW DONE")


def main():
    only = ARGS.get("only", "export").split(",")
    if "export" in only:
        export_all()
    if "review" in only:
        review()


if __name__ == "__main__":
    main()
