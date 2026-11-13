"""Props of the life area: platform and street furniture, luggage, horse-drawn vehicles, things on the water, farm dressing.

    tools/buildpc/bl.sh life art/blender/life/props.py [--only=prop_life_bench,...] [--noreview]

Hard-surface props are built from chamfered boards, lathed and swept parts (common.block / turned / rod / wheel), each with
a paint; common.finish bakes paint, the wash and the dry-brushed edges into one texture set. Soft things (sacks, hay, a
scarecrow, boat hulls) are SDF sculpts. Fronts face -Y. Vehicle wheels are separate `wheelset` parts (asset contract).
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402
import common as C  # noqa: E402
from common import Field, Frame, INDEX, at, block, paint_where, rod, rx, ry, rz, sdf, shapes, tint, turned, wheel, wheelset  # noqa: E402
import figure  # noqa: E402

REG = {}
HERO = ("prop_life_lamp_gas_a", "prop_life_bench_a", "prop_life_cart_hay", "prop_life_well")      # these also get a macro shot and a critique sheet


def asset(fn):
    REG[fn.__name__] = fn
    return fn


def prism(outline, thick, paint, loc=(0, 0, 0), rot=(0, 0, 0), bevel=0.006, name="prism", vj=0.04, seed=0):
    """A 2D outline [(x, z)] extruded `thick` along Y (centred), with a real bevel."""
    n = len(outline)
    v = [(x, -thick / 2, z) for x, z in outline] + [(x, thick / 2, z) for x, z in outline]
    f = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)]
    ob = shapes.from_arrays(name, v, f, smooth=False)
    shapes.cleanup(ob)
    if bevel:
        shapes.bevel_stack(ob, width=bevel, segments=1, apply=True, smooth=35.0)
    at(ob, loc, rot)
    return tint(ob, paint, vj, seed)


def lump(F, voxel, tris, name="lump"):
    """An SDF field as a painted, decimated, smooth game mesh that joins the hard-surface parts of a prop."""
    high = F.mesh(voxel, name=name + "_h")
    low = C.game_mesh(high, tris, name)
    shapes.remove(high)
    return low


def ring(r, z, w=0.05, t=0.008, paint="iron", seg=18, loc=(0, 0, 0), rot=(0, 0, 0)):
    ob = shapes.lathe([(r - 0.004, z - w / 2), (r + t, z - w / 2), (r + t, z + w / 2), (r - 0.004, z + w / 2), (r - 0.004, z - w / 2)], seg, close_bottom=False)
    C._close_ring(ob)
    shapes.smooth_shade(ob, 40.0)
    at(ob, loc, rot)
    return tint(ob, paint)


def placed(parts, loc=(0, 0, 0), yaw=0.0, rot=None):
    for o in parts:
        at(o, loc, rot or (0, 0, yaw))
    return parts


# ---------------------------------------------------------------- lamps

def lantern(z0, k=1.0, paint="iron_green"):
    """A tapered four-sided gas lantern standing on z0: frame, roof and finial (painted parts), glass panes, mantle."""
    b, t, h = 0.105 * k, 0.185 * k, 0.33 * k
    ps = [block((2 * b + 0.035, 2 * b + 0.035, 0.022), (0, 0, z0), paint, 0.006)]
    for sx in (-1, 1):
        for sy in (-1, 1):
            ps.append(rod([(sx * b, sy * b, z0), (sx * t, sy * t, z0 + h)], 0.012 * k, paint, 6))
    c = [(-t, -t), (t, -t), (t, t), (-t, t)]
    for i in range(4):
        ps.append(rod([(*c[i], z0 + h), (*c[(i + 1) % 4], z0 + h)], 0.013 * k, paint, 6))
    zr = z0 + h
    roof = shapes.lathe([(0.0, zr - 0.004), (t * 1.58, zr - 0.004), (t * 1.58, zr + 0.012), (t * 0.62, zr + 0.105 * k), (0.058 * k, zr + 0.135 * k), (0.058 * k, zr + 0.16 * k), (0.085 * k, zr + 0.17 * k),
                         (0.07 * k, zr + 0.195 * k), (0.02 * k, zr + 0.215 * k), (0.018 * k, zr + 0.25 * k), (0.0, zr + 0.265 * k)], 4)
    roof.data.shade_flat()
    ps.append(tint(at(roof, rot=(0, 0, 45)), paint))
    ps.append(rod([(0, 0, z0), (0, 0, z0 + 0.09 * k)], 0.012 * k, "brass", 6))
    ps.append(turned([(0.0, zr + 0.20 * k), (0.03 * k, zr + 0.215 * k), (0.02 * k, zr + 0.24 * k), (0.008 * k, zr + 0.27 * k), (0.0, zr + 0.285 * k)], paint="brass", segments=8))
    v, f = [], []
    for i in range(4):
        (x0, y0), (x1, y1) = c[i], c[(i + 1) % 4]
        kb = b / t
        n = len(v)
        v += [(x0 * kb, y0 * kb, z0 + 0.012), (x1 * kb, y1 * kb, z0 + 0.012), (x1, y1, z0 + h), (x0, y0, z0 + h)]
        f.append((n, n + 1, n + 2, n + 3))
    glass = shapes.from_arrays("glass", v, f, smooth=False)
    glass.data.materials.append(C.simple_material("glass_lamp", (0.75, 0.85, 0.82), 0.05, alpha=0.25))
    mantle = shapes.lathe([(0.0, z0 + 0.085 * k), (0.022 * k, z0 + 0.09 * k), (0.03 * k, z0 + 0.13 * k), (0.022 * k, z0 + 0.175 * k), (0.0, z0 + 0.185 * k)], 8)
    mantle.data.materials.append(C.simple_material("emit_lamp", (1.0, 0.82, 0.45), 0.4, emission=6.0))
    return ps, [glass, mantle], (0.0, 0.0, z0 + 0.135 * k)


@asset
def prop_life_lamp_gas_a():
    paint = "iron_green"
    prof = [(0.0, -0.12), (0.19, -0.12), (0.19, 0.05), (0.165, 0.075), (0.13, 0.11), (0.118, 0.16), (0.118, 0.44), (0.137, 0.47), (0.105, 0.52), (0.082, 0.60), (0.066, 0.72), (0.077, 0.76),
            (0.058, 0.80), (0.050, 1.20), (0.041, 2.28), (0.062, 2.32), (0.062, 2.36), (0.040, 2.40), (0.036, 2.56), (0.0, 2.56)]
    ps = [turned(prof, paint=paint, segments=16)]
    for i in range(8):      # flutes on the pedestal
        a = math.radians(45 * i + 22.5)
        ps.append(rod([(0.118 * math.cos(a), 0.118 * math.sin(a), 0.17), (0.118 * math.cos(a), 0.118 * math.sin(a), 0.43)], 0.016, paint, 6))
    ps.append(rod([(-0.27, 0, 2.22), (0.27, 0, 2.22)], 0.014, paint, 8))        # the lamplighter's ladder bar
    for sx in (-1, 1):
        ps.append(turned([(0, -0.026), (0.02, -0.018), (0.026, 0.0), (0.02, 0.018), (0, 0.026)], (sx * 0.285, 0, 2.22), paint, 8))
    z0 = 2.66
    for sx in (-1, 1):
        for sy in (-1, 1):
            ps.append(rod([(sx * 0.02, sy * 0.02, 2.46), (sx * 0.10, sy * 0.10, 2.52), (sx * 0.13, sy * 0.13, z0)], 0.012, paint, 6, subdiv=2))
    lp, extras, light = lantern(z0, 1.25)
    for o in ps + lp + extras:
        at(o, rot=(0.5, -0.7, 0))          # nothing stands perfectly plumb after thirty years
    extras = extras + [C.weeds([(0.20, 0.06, 0.8), (-0.16, 0.14, 0.7), (0.02, -0.21, 0.6)], 3)]
    return dict(parts=ps + lp, extras=extras, anchors={"light": light}, keep_origin=True, about="a cast-iron gas lamp post, 3.4 m, glazed lantern",
                notes="Slots: m_ (painted iron), glass_lamp (four panes), emit_lamp (the mantle). Anchor `light` is the mantle. The pedestal goes 12 cm into the ground.")


@asset
def prop_life_lamp_wall_a():
    paint = "iron_green"
    ps = [block((0.16, 0.03, 0.46), (0, -0.015, 0.0), paint, 0.008)]
    ps.append(rod([(0, -0.03, -0.14), (0, -0.20, -0.16), (0, -0.40, -0.05), (0, -0.50, 0.12)], 0.016, paint, 8, subdiv=3))
    ps.append(rod([(0, -0.03, 0.14), (0, -0.25, 0.10), (0, -0.50, 0.12)], 0.013, paint, 8, subdiv=3))
    ps.append(rod([(0, -0.16, -0.155), (0, -0.20, -0.06), (0, -0.16, 0.02), (0, -0.11, -0.04), (0, -0.15, -0.09)], 0.009, paint, 6, subdiv=3))   # a scroll
    lp, extras, light = lantern(0.14, 0.82)
    for o in lp + extras:
        at(o, (0, -0.50, 0))
    return dict(parts=ps + lp, extras=extras, anchors={"light": (0.0, -0.50, light[2])}, ground=False, foot="none", about="a bracket gas lamp for building walls",
                notes="Origin on the wall face at the middle of the back plate; the lamp reaches 0.5 m out toward -Y. Mount it about 2.6 m up. Slots as the lamp post.")


# ---------------------------------------------------------------- platform furniture

@asset
def prop_life_bench_a():
    ps = []
    half = 0.86
    sec = (0.05, 0.024)
    for sx in (-1, 1):
        x = sx * half
        ps.append(rod([(x, 0.20, -0.06), (x, 0.17, 0.42), (x, 0.21, 0.62), (x, 0.29, 0.90)], paint="iron_green", flat=sec, subdiv=2))
        ps.append(rod([(x, -0.25, -0.06), (x, -0.21, 0.42)], paint="iron_green", flat=sec))
        ps.append(rod([(x, -0.23, 0.42), (x, 0.19, 0.42)], paint="iron_green", flat=sec))
        ps.append(rod([(x, -0.215, 0.42), (x, -0.27, 0.55), (x, -0.22, 0.655), (x, -0.02, 0.675), (x, 0.215, 0.63)], paint="iron_green", flat=sec, subdiv=3))
        ps.append(rod([(x, -0.245, 0.05), (x, -0.02, 0.27), (x, 0.195, 0.05)], paint="iron_green", flat=(0.03, 0.016), subdiv=2))     # an arch between the legs
        for y in (-0.25, 0.20):
            ps.append(block((0.07, 0.09, 0.03), (x, y + 0.005, 0.0), "iron_green", 0.008))
    for i, y in enumerate((-0.205, -0.125, -0.045, 0.035, 0.115)):
        ps.append(block((1.84, 0.068, 0.028), (0, y, 0.448 + (0.004 if i in (0, 4) else 0.0)), "wood", 0.007, seed=i, vj=0.10, rot=(0, 0, 0.25 * (i - 2))))
    for i, (y, z) in enumerate(((0.196, 0.58), (0.222, 0.70), (0.262, 0.82))):
        ps.append(block((1.84, 0.034, 0.085), (0, y, z), "wood", 0.007, seed=9 + i, vj=0.10, rot=(-17, 0, 0)))
    return dict(parts=ps, anchors={"seat_left": (-0.45, 0.03, 0.462), "seat_right": (0.45, 0.03, 0.462), "seat_middle": (0.0, 0.03, 0.462)},
                extra={"seat_height": 0.462}, about="a platform bench with cast-iron ends and varnished slats, 1.84 m",
                notes="Sitters face -Y. The seat anchors lie on the seat surface (0.462 m up): a seated figure's origin goes straight below one, on the ground "
                      "(seated figures are built for a 0.46 m seat).")


def trunk(size, loc=(0, 0, 0), yaw=0.0, paint="leather", seed=0, brass=True, tilt=0.0):
    sx, sy, sz = size
    ps = [block(size, (0, 0, sz / 2), paint, 0.022, seed=seed, vj=0.10)]
    for dx in (-sx * 0.27, sx * 0.27):
        ps.append(block((0.045, sy + 0.012, sz + 0.012), (dx, 0, sz / 2), "leather_dark", 0.005))
    ps.append(block((sx + 0.010, sy + 0.010, 0.018), (0, 0, sz * 0.70), "leather_dark", 0.004))
    if brass:
        for cx in (-1, 1):
            for cy in (-1, 1):
                for cz in (0, 1):
                    ps.append(block((0.06, 0.06, 0.06), (cx * (sx / 2 - 0.024), cy * (sy / 2 - 0.024), 0.024 + cz * (sz - 0.048)), "brass", 0.016))
    ps.append(rod([(-0.06, -sy / 2 - 0.010, sz * 0.5), (0, -sy / 2 - 0.034, sz * 0.5), (0.06, -sy / 2 - 0.010, sz * 0.5)], 0.010, "leather_dark", 6, subdiv=1))
    for o in ps:
        at(o, (0, 0, 0), (tilt, 0, 0))
        at(o, loc, (0, 0, yaw))
    return ps


def hatbox(loc, r=0.2, h=0.24, paint="paint_cream", band="claret"):
    ps = [turned([(0, 0), (r, 0), (r, h * 0.72), (r + 0.008, h * 0.72), (r + 0.008, h), (0, h)], loc, paint, 18)]
    ps.append(ring(r + 0.002, h * 0.36, 0.03, 0.005, band, 18, loc))
    return ps


def hamper(loc, size=(0.62, 0.42, 0.36), yaw=0.0):
    sx, sy, sz = size
    ps = [block((sx, sy, sz * 0.78), (0, 0, sz * 0.39), "wicker", 0.03, vj=0.08), block((sx + 0.02, sy + 0.02, sz * 0.22), (0, 0, sz * 0.89), "wicker", 0.03, seed=3, vj=0.12)]
    for z in (0.12, 0.24):
        ps.append(block((sx + 0.012, sy + 0.012, 0.016), (0, 0, sz * z / 0.36), "straw_dark", 0.004))
    ps.append(rod([(-0.05, -sy / 2 - 0.012, sz * 0.82), (0, -sy / 2 - 0.03, sz * 0.74), (0.05, -sy / 2 - 0.012, sz * 0.82)], 0.009, "leather_dark", 6, subdiv=1))
    return placed(ps, loc, yaw)


@asset
def prop_life_trunks():
    ps = trunk((0.95, 0.55, 0.52), (0.0, 0.05, -0.02), 6, "leather", 1)
    ps += trunk((0.70, 0.42, 0.24), (-0.06, 0.06, 0.494), -9, "tan", 2, brass=False)
    ps += trunk((0.62, 0.20, 0.42), (0.52, -0.42, -0.02), 80, "bottle", 3, brass=False, tilt=-9)
    ps += hatbox((-0.58, -0.30, -0.01))
    return dict(parts=ps, tex=1024, weather=0.6, foot="none", about="a small stack of luggage: a cabin trunk, two cases and a hat box")


@asset
def prop_life_luggage_trolley():
    ps = []
    for i in range(6):
        ps.append(block((0.145, 1.70, 0.035), (-0.3875 + i * 0.155, 0, 0.50), "wood", 0.006, seed=i, vj=0.12))
    for y in (-0.62, 0.62):
        ps.append(block((0.92, 0.09, 0.07), (0, y, 0.45), "wood_dark", 0.008))
        ps.append(rod([(-0.50, y, 0.21), (0.50, y, 0.21)], 0.022, "iron", 8))
        for sx in (-1, 1):
            ps.append(block((0.05, 0.07, 0.26), (sx * 0.36, y, 0.32), "iron", 0.008))
            ws = wheel(0.21, 0.05, 6, 0.055, 0.12, "paint_red", "iron", "iron", seed=int(y * 10) + sx, seg=14)
            ps += placed(ws, (sx * 0.50, y, 0.21))
    for y in (-0.83, 0.83):     # end racks
        for sx in (-1, 1):
            ps.append(block((0.05, 0.045, 0.62), (sx * 0.40, y, 0.80), "wood", 0.008, seed=3))
        for z in (0.80, 1.06):
            ps.append(block((0.92, 0.035, 0.06), (0, y, z), "wood", 0.008, seed=5, vj=0.1))
    ps.append(rod([(0, -0.86, 0.45), (0, -1.15, 0.62), (0, -1.38, 0.95)], 0.02, "iron", 8, subdiv=2))        # the draw bar
    ps.append(rod([(-0.16, -1.38, 0.95), (0.16, -1.38, 0.95)], 0.019, "wood_pale", 8))
    ps += trunk((0.84, 0.52, 0.46), (0.0, -0.36, 0.512), 88, "leather", 1)
    ps += trunk((0.72, 0.46, 0.34), (0.03, 0.42, 0.512), 92, "claret", 2, brass=False)
    ps += trunk((0.60, 0.38, 0.20), (-0.02, 0.40, 0.846), 80, "tan", 3, brass=False)
    ps += hamper((0.0, -0.33, 0.966), yaw=6)
    ps += hatbox((0.16, 0.36, 1.04), 0.17, 0.20)
    return dict(parts=ps, tex=1024, about="a four-wheel platform barrow loaded with trunks, cases, a hamper and a hat box",
                notes="The draw bar points to -Y. A static prop: the wheels are part of the mesh.")


def churn(loc, yaw=0.0, seed=0, lean=0.0):
    prof = [(0.0, 0.0), (0.186, 0.0), (0.192, 0.012), (0.192, 0.035), (0.185, 0.045), (0.152, 0.50), (0.136, 0.555), (0.110, 0.598), (0.106, 0.64), (0.134, 0.662), (0.142, 0.678), (0.126, 0.688),
            (0.120, 0.70), (0.062, 0.716), (0.030, 0.722), (0.038, 0.748), (0.0, 0.752)]
    ps = [turned(prof, paint="zinc", segments=20, seed=seed, vj=0.07)]
    ps.append(ring(0.168, 0.27, 0.03, 0.004, "zinc", 20))
    for s in (-1, 1):
        ps.append(rod([(s * 0.128, 0, 0.575), (s * 0.185, 0, 0.56), (s * 0.19, 0, 0.50), (s * 0.158, 0, 0.47)], 0.010, "zinc", 6, subdiv=1))
    for o in ps:
        at(o, (0, 0, 0), (lean, 0, 0))
        at(o, loc, (0, 0, yaw))
    return ps


@asset
def prop_life_milk_churns():
    ps = []
    for i, (x, y, yaw, lean) in enumerate(((-0.40, 0.08, 10, 0), (0.02, 0.16, 70, 0), (0.44, 0.05, 130, 0), (-0.20, -0.30, 200, 0), (0.24, -0.30, 310, 2.0))):
        ps += churn((x, y, -0.01), yaw, i, lean)
    return dict(parts=ps, about="five conical milk churns waiting for the train")


def crate(size, loc=(0, 0, 0), yaw=0.0, seed=0, paint="wood_pale"):
    sx, sy, sz = size
    ps = [block((sx - 0.034, sy - 0.034, sz - 0.03), (0, 0, sz / 2), "wood_dark", 0.004)]
    n = 3
    for i in range(n):
        z, h = sz * (i + 0.5) / n, sz / n - 0.022
        for s in (-1, 1):
            ps.append(block((sx, 0.018, h), (0, s * (sy / 2 - 0.009), z), paint, 0.004, seed=seed + i, vj=0.14))
            ps.append(block((0.018, sy - 0.042, h - 0.004), (s * (sx / 2 - 0.0105), 0, z), paint, 0.004, seed=seed + i + 5, vj=0.14))
    for i in range(3):
        ps.append(block((sx / 3 - 0.016, sy - 0.006, 0.018), (-sx / 3 + i * sx / 3, 0, sz - 0.007), paint, 0.004, seed=seed + 20 + i, vj=0.14))
    for cx in (-1, 1):
        for cy in (-1, 1):
            ps.append(block((0.04, 0.04, sz + 0.004), (cx * (sx / 2 - 0.008), cy * (sy / 2 - 0.008), sz / 2), paint, 0.006, seed=seed + 30, vj=0.10))
    return placed(ps, loc, yaw)


@asset
def prop_life_crates():
    ps = crate((0.80, 0.55, 0.50), (-0.20, 0.08, -0.01), 4, 1)
    ps += crate((0.62, 0.46, 0.40), (-0.16, 0.06, 0.484), -13, 2, "wood")
    ps += crate((0.70, 0.50, 0.44), (0.58, -0.10, -0.01), 22, 3)
    ps += crate((0.46, 0.34, 0.30), (0.40, -0.62, -0.01), -30, 4, "wood")
    return dict(parts=ps, tex=1024, about="four slatted goods crates, stacked")


def barrel(loc=(0, 0, 0), rot=(0, 0, 0), seed=0, h=0.92, re=0.265, rm=0.335, paint="wood"):
    zs = np.linspace(0.0, h, 9)
    side = [(re + (rm - re) * math.sin(math.pi * z / h) ** 0.8, z) for z in zs]
    prof = [(0.0, 0.035), (re - 0.03, 0.035), (re - 0.028, 0.0)] + side + [(re - 0.028, h), (re - 0.03, h - 0.035), (0.0, h - 0.035)]
    b = shapes.lathe(prof, 20, seed=seed)
    b.data.shade_flat()
    ps = [tint(b, paint, 0.06, seed)]
    for z in (0.07, 0.25, h - 0.25, h - 0.07):
        r = re + (rm - re) * math.sin(math.pi * z / h) ** 0.8
        ps.append(ring(r, z, 0.045, 0.007, "iron", 20))
    for o in ps:
        at(o, (0, 0, 0), rot)
        at(o, loc)
    return ps


@asset
def prop_life_barrels():
    ps = barrel((-0.36, 0.14, -0.01), (0, 0, 10), 1)
    ps += barrel((0.36, 0.20, -0.01), (0, 0, 140), 2, paint="wood_dark")
    ps += barrel((0.05, -0.50, 0.325), (0, 90, 8), 3)
    for sy in (-1, 1):       # chocks under the lying barrel
        ps.append(prism([(-0.09, 0.0), (0.09, 0.0), (-sy * 0.05, 0.10)], 0.30, "wood_pale", (0.50, -0.50 + sy * 0.27, -0.005), (0, 0, 98), 0.004))
    return dict(parts=ps, tex=1024, about="three coopered barrels, one on its side on chocks")


@asset
def prop_life_sacks():
    F = Field(3)
    rng = random.Random(5)

    def sack(c, yaw, pitch=0.0, size=(0.21, 0.36, 0.115)):
        R = rz(yaw) @ rx(pitch)
        F.box(c, size, 0.10, "sack", R=R, k=0.0, cloth=0.012, cloth_f=(9.0, 9.0, 9.0))
        e = np.asarray(c) + R @ np.array([0, -size[1] - 0.03, 0.0])
        F.cap(np.asarray(c) + R @ np.array([0, -size[1] + 0.04, 0.0]), e, 0.07, 0.035, "sack", k=0.04, cloth=0.008)
        F.ell(e + R @ np.array([0, -0.02, 0.0]), (0.075, 0.03, 0.06), "sack", k=0.02, cloth=0.01)
        F.add(lambda P, e=e.astype(np.float32), a=(R @ np.array([0, 1.0, 0.0])): sdf.torus(P, e + np.asarray(a, np.float32) * 0.012, 0.036, 0.011, axis=a), e - 0.08, e + 0.08, "rope")
    sack((-0.24, 0.02, 0.11), 6)
    sack((0.22, 0.06, 0.11), -8)
    sack((0.66, -0.02, 0.11), 14)
    sack((0.0, 0.03, 0.315), 96)
    sack((0.44, 0.10, 0.31), 80)
    sack((-0.70, 0.02, 0.33), 5, pitch=62)
    F.add(lambda P: P[:, 2] + 0.01, (-3, -3, -1), (3, 3, -0.01), "sack", cut=True)
    high = F.mesh(0.008, name="sacks_h", shift=(-0.02, -0.05))
    low = C.game_mesh(high, 3000, "sacks")
    return dict(low=low, highs=[high], about="a pile of six tied grain sacks")


@asset
def prop_life_postbox():
    body = [(0.0, 0.10), (0.202, 0.10), (0.202, 1.16), (0.218, 1.18), (0.218, 1.21), (0.202, 1.23), (0.202, 1.37), (0.252, 1.39), (0.258, 1.42), (0.238, 1.45), (0.17, 1.53), (0.06, 1.582), (0.0, 1.59)]
    ps = [turned(body, paint="paint_red", segments=24)]
    ps.append(turned([(0.0, -0.10), (0.238, -0.10), (0.238, 0.07), (0.218, 0.10), (0.205, 0.13), (0.0, 0.13)], paint="black", segments=24))
    ps.append(block((0.21, 0.04, 0.036), (0, -0.19, 1.295), "black", 0.006))
    ps.append(block((0.25, 0.07, 0.022), (0, -0.20, 1.328), "paint_red", 0.006))
    ps.append(block((0.105, 0.012, 0.15), (0, -0.200, 1.02), "paint_cream", 0.004))
    ps.append(block((0.125, 0.010, 0.17), (0, -0.196, 1.02), "black", 0.004))
    ps.append(block((0.012, 0.014, 0.05), (0.13, -0.158, 0.72), "brass", 0.003))
    return dict(parts=ps, weather=0.85, extras=[C.weeds([(0.24, 0.10, 0.7), (-0.22, 0.16, 0.8), (0.05, 0.26, 0.6)], 5)], keep_origin=True, about="a red pillar box, no lettering",
                notes="The posting slot faces -Y. The blank cream plate is deliberate: no text on any asset.")


@asset
def prop_life_signpost():
    ps = [turned([(0.0, -0.15), (0.066, -0.15), (0.066, 2.62), (0.085, 2.64), (0.085, 2.68), (0.05, 2.71), (0.04, 2.76), (0.062, 2.80), (0.05, 2.85), (0.0, 2.90)], paint="paint_white", segments=8)]
    ps.append(turned([(0.0, -0.15), (0.072, -0.15), (0.072, 0.52), (0.08, 0.54), (0.08, 0.57), (0.0, 0.57)], paint="black", segments=8))
    arm = [(0.0, -0.085), (0.80, -0.085), (0.92, 0.0), (0.80, 0.085), (0.0, 0.085)]
    for i, (z, yaw, k) in enumerate(((2.46, 14, 1.0), (2.26, 172, 0.86), (2.06, -84, 0.74))):
        ps.append(prism([(x * k, zz) for x, zz in arm], 0.036, "paint_white", (0, 0, z), (0, 0, yaw), 0.006, seed=i))
        ps.append(prism([(0.05, -0.097), (0.80 * k - 0.02, -0.097), (0.80 * k - 0.02, -0.079), (0.05, -0.079)], 0.040, "black", (0, 0, z), (0, 0, yaw), 0.0))
        ps.append(ring(0.068, z, 0.21, 0.007, "iron", 8))
    for o in ps:
        at(o, rot=(1.8, -1.2, 0))          # it leans a little
    return dict(parts=ps, keep_origin=True, extras=[C.weeds([(0.12, 0.05), (-0.10, 0.10, 0.8), (0.03, -0.13, 0.9), (-0.06, -0.08, 0.6)], 7, 0.30)],
                about="a white finger post with three blank arms",
                notes="The origin is the foot of the post (the arms overhang, so it is not the centre of the bounds). The arms are blank on purpose (no text on any asset).")


@asset
def prop_life_well():
    ps = []
    rng = random.Random(4)
    r = 0.72
    for k in range(4):
        n = 13 - (k % 2)
        for i in range(n):
            a = 2 * math.pi * (i + 0.5 * (k % 2)) / n + rng.uniform(-0.03, 0.03)
            w = 2 * math.pi * r / n - 0.012
            ps.append(block((w * rng.uniform(0.94, 1.03), 0.22 * rng.uniform(0.92, 1.08), 0.215), (r * math.cos(a), r * math.sin(a), 0.045 + k * 0.212), "stone" if rng.random() > 0.3 else "stone_dark",
                            0.022, (rng.uniform(-2, 2), rng.uniform(-2, 2), math.degrees(a) + 90 + rng.uniform(-3, 3)), 0.008, rng.randrange(999), 0.12))
    for i in range(10):
        a = 2 * math.pi * i / 10
        ps.append(block((0.47, 0.30, 0.075), (r * math.cos(a), r * math.sin(a), 0.818 + 0.004 * (i % 2)), "stone", 0.02, (0, 0, math.degrees(a) + 90), 0.006, i, 0.10))
    ps.append(turned([(0.0, 0.50), (0.62, 0.50), (0.62, 0.52), (0.0, 0.52)], paint="water", segments=20))
    for sx in (-1, 1):
        ps.append(block((0.11, 0.11, 2.25), (sx * 0.78, 0, 1.05), "wood_dark", 0.012, seed=sx + 2, vj=0.1))
        ps.append(block((0.09, 0.62, 0.07), (sx * 0.78, 0, 2.05), "wood_dark", 0.01, rot=(0, 0, 0)))
    for s in (-1, 1):       # a little roof of boards
        for i in range(5):
            ps.append(block((0.38, 0.56, 0.028), (-0.78 + i * 0.39, s * 0.235, 2.265 + 0.004 * (i % 2)), "wood_grey", 0.006, (s * 33, 0, 0), 0.0, i + (5 if s > 0 else 0), 0.14))
    ps.append(block((2.0, 0.07, 0.07), (0, 0, 2.43), "wood_dark", 0.012))
    ps.append(turned([(0.0, -0.74), (0.075, -0.74), (0.075, 0.74), (0.0, 0.74)], (0, 0, 1.45), "wood", 12, rot=(0, 90, 0)))            # the windlass
    ps.append(rod([(0.74, 0, 1.45), (0.95, 0, 1.45), (0.95, -0.02, 1.20), (1.12, -0.02, 1.20)], 0.016, "iron", 8))
    ps.append(rod([(0.10, 0, 1.38), (0.10, 0.0, 1.02)], 0.011, "rope", 6))
    ps.append(turned([(0.0, 0.0), (0.105, 0.0), (0.13, 0.25), (0.118, 0.25), (0.098, 0.03), (0.0, 0.03)], (0.10, 0.0, 0.78), "wood_pale", 12))
    ps.append(ring(0.118, 0.12, 0.03, 0.005, "iron", 12, (0.10, 0, 0.78)))
    ps.append(rod([(-0.02, 0, 1.02), (0.10, 0, 1.11), (0.22, 0, 1.02)], 0.008, "iron", 6, subdiv=2))
    wd = [(0.92 * math.cos(a), 0.92 * math.sin(a), random.Random(i).uniform(0.6, 1.2)) for i, a in enumerate((0.3, 1.1, 2.0, 2.6, 3.7, 4.4, 5.1, 5.9))]
    return dict(parts=ps, tex=1024, extras=[C.weeds(wd, 11, 0.30)], about="a round stone well with a windlass, a bucket and a little board roof")


@asset
def prop_life_water_trough():
    ps = [block((1.9, 0.62, 0.10), (0, 0, 0.02), "stone", 0.02, jitter=0.006, seed=1)]
    for s in (-1, 1):
        ps.append(block((1.9, 0.11, 0.44), (0, s * 0.255, 0.27), "stone", 0.025, jitter=0.008, seed=2 + s, vj=0.1))
        ps.append(block((0.11, 0.42, 0.44), (s * 0.895, 0, 0.27), "stone_dark", 0.025, jitter=0.008, seed=5 + s, vj=0.1))
    ps.append(block((1.70, 0.42, 0.02), (0, 0, 0.42), "water", 0.002, vj=0.0))
    # the pump at one end
    ps.append(block((0.42, 0.42, 0.10), (1.25, 0, 0.0), "stone_dark", 0.02, seed=9))
    ps.append(turned([(0.0, 0.0), (0.10, 0.0), (0.10, 0.05), (0.068, 0.08), (0.062, 0.86), (0.085, 0.88), (0.085, 1.18), (0.095, 1.20), (0.06, 1.24), (0.03, 1.28), (0.0, 1.30)], (1.25, 0, 0.04), "iron_green", 14))
    ps.append(rod([(1.19, 0, 1.02), (1.02, 0, 1.04), (0.93, 0, 0.98), (0.92, 0, 0.90)], 0.032, "iron_green", 8, subdiv=2))
    ps.append(rod([(1.27, 0, 1.22), (1.42, 0.0, 1.30), (1.62, 0.0, 1.06), (1.66, 0, 0.82)], 0.016, "iron_green", 8, subdiv=2))
    ps.append(turned([(0.0, 0.0), (0.12, 0.0), (0.15, 0.27), (0.137, 0.27), (0.112, 0.03), (0.0, 0.03)], (-1.22, -0.48, -0.01), "wood_pale", 12, rot=(0, 0, 0)))      # a bucket left by the trough
    ps.append(ring(0.133, 0.13, 0.03, 0.005, "iron", 12, (-1.22, -0.48, -0.01)))
    ps.append(rod([(-1.35, -0.48, 0.25), (-1.22, -0.48, 0.40), (-1.09, -0.48, 0.25)], 0.008, "iron", 6, subdiv=2))
    wd = [(-0.8, 0.36), (-0.2, 0.38, 0.8), (0.5, 0.37, 1.1), (0.98, 0.2, 0.7), (-1.0, -0.2, 0.6), (1.5, 0.22, 0.9), (1.05, -0.3, 0.7)]
    return dict(parts=ps, extras=[C.weeds(wd, 13, 0.28)], about="a stone water trough with a cast-iron hand pump and a bucket")


@asset
def prop_life_handcart():
    ps = []
    for i in range(5):
        ps.append(block((0.156, 1.42, 0.03), (-0.32 + i * 0.16, 0, 0.74), "wood", 0.006, seed=i, vj=0.12))
    for s in (-1, 1):
        ps.append(block((0.03, 1.42, 0.16), (s * 0.41, 0, 0.81), "paint_green", 0.006, rot=(0, s * 12, 0), seed=7))
        ps.append(rod([(s * 0.36, -0.60, 0.70), (s * 0.36, 0.72, 0.70), (s * 0.33, 1.25, 0.80), (s * 0.31, 1.52, 0.84)], paint="wood_pale", flat=(0.05, 0.05), subdiv=1))
        ps.append(block((0.05, 0.05, 0.72), (s * 0.34, 0.80, 0.34), "wood_pale", 0.008, rot=(-6, 0, 0)))
    for y in (-0.71, 0.71):
        ps.append(block((0.80, 0.03, 0.15), (0, y, 0.81), "paint_green", 0.006, seed=11))
    ps.append(rod([(-0.52, 0, 0.44), (0.52, 0, 0.44)], 0.022, "iron", 8))
    for s in (-1, 1):
        ps.append(block((0.05, 0.08, 0.26), (s * 0.36, 0, 0.57), "iron", 0.008))
        ps += placed(wheel(0.44, 0.05, 12, 0.07, 0.15, "paint_red", "iron", "wood_dark", seed=3 + s), (s * 0.50, 0, 0.44))
    return dict(parts=ps, tex=1024, about="a two-wheel costermonger's hand cart", notes="The handles are at +Y, the cart is pushed toward -Y. A static prop: the wheels are part of the mesh.")


# ---------------------------------------------------------------- horse-drawn vehicles

def shafts(y0, y1, z0, z1, half0=0.50, half1=0.43, paint="wood_pale"):
    ps = []
    for s in (-1, 1):
        ps.append(rod([(s * half0, y0 + 0.25, z0), (s * (half0 * 0.6 + half1 * 0.4), y0 * 0.62 + y1 * 0.38, z0 + (z1 - z0) * 0.45), (s * half1, y1, z1)], paint=paint, flat=(0.062, 0.062), subdiv=2))
        ps.append(ring(0.036, 0.0, 0.05, 0.006, "iron", 8, (s * half1, y1 + 0.03, z1), (90, 0, 0)))
    return ps


@asset
def prop_life_cart_hay():
    ps = []
    z = 0.98
    for i in range(7):
        ps.append(block((0.178, 2.30, 0.04), (-0.54 + i * 0.18, 0.05, z), "wood", 0.007, seed=i, vj=0.13))
    for s in (-1, 1):
        ps.append(block((0.08, 2.5, 0.10), (s * 0.50, 0.0, z - 0.07), "wood_dark", 0.01, seed=20 + s))
        for k, zz in enumerate((0.16, 0.34)):       # flared side rails
            ps.append(block((0.035, 2.34, 0.13), (s * (0.66 + k * 0.07), 0.05, z + zz), "paint_blue", 0.007, rot=(0, s * 20, 0), seed=30 + k, vj=0.10))
        for y in (-0.95, -0.2, 0.55, 1.12):
            ps.append(block((0.05, 0.05, 0.50), (s * 0.685, y, z + 0.23), "wood_pale", 0.008, rot=(0, s * 20, 0), seed=int(y * 10)))
    for y, lean in ((-1.14, 18), (1.24, -18)):     # hay ladders front and back
        for s in (-1, 1):
            ps.append(block((0.05, 0.05, 1.25), (s * 0.52, y - math.sin(math.radians(lean)) * 0.55, z + 0.58), "wood_pale", 0.008, rot=(lean, 0, 0), seed=3))
        for zz in (0.35, 0.75, 1.12):
            ps.append(block((1.16, 0.04, 0.045), (0, y - math.sin(math.radians(lean)) * zz, z + zz * 0.96), "wood_pale", 0.008, seed=int(zz * 10), vj=0.1))
    ps.append(block((1.20, 0.26, 0.04), (0, -1.10, z + 0.46), "wood", 0.008))        # the driver's board
    ps.append(block((1.5, 0.12, 0.12), (0, 0.10, z - 0.16), "wood_dark", 0.012))
    ps += shafts(-1.20, -3.25, z - 0.06, 1.16)
    F = Field(2)
    nzh = sdf.Noise(11)

    def hayfn(P):
        d = sdf.ellipsoid(P, (0, 0.10, z + 0.50), (0.74, 1.20, 0.52))
        d = sdf.smin(d, sdf.ellipsoid(P, (0.05, -0.25, z + 0.78), (0.56, 0.72, 0.36)), 0.15)
        d = sdf.smin(d, sdf.ellipsoid(P, (-0.06, 0.50, z + 0.74), (0.58, 0.66, 0.34)), 0.15)
        d = sdf.smin(d, sdf.ellipsoid(P, (0.70, 0.2, z + 0.40), (0.20, 0.80, 0.18)), 0.10)      # hay hanging over the rails
        d = sdf.smin(d, sdf.ellipsoid(P, (-0.70, -0.1, z + 0.38), (0.20, 0.80, 0.20)), 0.10)
        near = np.abs(d) < 0.15
        if near.any():
            Q = P[near]
            d[near] += (0.045 * nzh.fbm(Q * 3.5, 2) + 0.024 * nzh.fbm(Q * np.array([11.0, 11.0, 16.0], np.float32), 2)
                        + 0.012 * nzh.ridged(Q * np.array([30.0, 30.0, 9.0], np.float32), 2)).astype(np.float32)
        return d

    def haypaint(P):
        return np.where(nzh.fbm(P * 5.0, 2) > 0.14, INDEX["straw_dark"], INDEX["hay"]).astype(np.int32)
    F.add(hayfn, (-1.05, -1.25, z), (1.05, 1.45, z + 1.3), haypaint)
    F.add(lambda P: P[:, 2] - (z + 0.03), (-3, -3, -1), (3, 3, z + 0.03), "hay", cut=True)
    ps.append(lump(F, 0.014, 3800, "hay"))
    ps.append(rod([(0.20, 0.55, z + 0.95), (0.52, 0.95, z + 1.78)], 0.019, "wood_pale", 6, name="pitchfork"))
    wid = "prop_life_cart_hay_wheels"
    return dict(parts=ps, tex=1024, anchors={"hitch": (0.0, -2.55, 0.0), "seat": (0.0, -1.10, z + 0.48)},
                wheels=[dict(id=wid, radius=0.72, track=1.60, at=(0.0, 0.10, 0.72), spokes=12, paint="paint_red", width=0.075, hub_r=0.12)],
                about="a two-wheel farm cart with hay ladders and a load of hay",
                notes="Front (shafts) toward -Y. `hitch` is where the horse's origin goes (on the ground between the shafts), `seat` is the driver's board: a seated "
                      "figure's origin goes seat_height (0.46 m) below it. The wheels are the separate part " + wid + " (kind wheelset).")


@asset
def prop_life_wagon_delivery():
    ps = []
    z = 1.02
    L, W, Hh = 2.7, 1.42, 1.38
    ps.append(block((W, L, 0.06), (0, 0.30, z), "wood_dark", 0.01))
    for s in (-1, 1):       # panelled sides
        ps.append(block((0.035, L - 0.02, Hh), (s * (W / 2 - 0.02), 0.30, z + Hh / 2), "paint_green", 0.008, seed=1 + s))
        for y in np.linspace(0.30 - L / 2 + 0.03, 0.30 + L / 2 - 0.03, 5):
            ps.append(block((0.03, 0.06, Hh), (s * (W / 2 + 0.008), float(y), z + Hh / 2), "paint_green", 0.008, vj=0.12, seed=int(y * 7)))
        for zz in (0.05, 0.62, Hh - 0.05):
            ps.append(block((0.03, L, 0.07), (s * (W / 2 + 0.010), 0.30, z + zz), "paint_green", 0.008, vj=0.12, seed=int(zz * 9)))
        ps.append(block((0.012, L - 0.3, 0.50), (s * (W / 2 + 0.003), 0.30, z + 0.98), "paint_cream", 0.004, vj=0.03))
    ps.append(block((W - 0.05, 0.035, Hh), (0, 0.30 - L / 2 + 0.62, z + Hh / 2), "paint_green", 0.008))           # the bulkhead behind the driver
    ps.append(block((W - 0.05, 0.035, Hh), (0, 0.30 + L / 2 - 0.02, z + Hh / 2), "paint_green", 0.008, seed=4))    # rear doors
    ps.append(block((0.03, 0.02, Hh - 0.1), (0, 0.30 + L / 2 + 0.002, z + Hh / 2), "black", 0.004))
    for s in (-1, 1):
        ps.append(block((0.05, 0.016, 0.10), (s * 0.12, 0.30 + L / 2 + 0.006, z + 0.70), "brass", 0.004))
    # the arched canvas roof, with a hood over the seat
    n = 9
    arc = [(-(W / 2 + 0.06) * math.cos(math.pi * i / (n - 1)), 0.24 * math.sin(math.pi * i / (n - 1))) for i in range(n)]
    sec = arc + [(x * 0.97, zz - 0.035) for x, zz in arc[::-1]]
    roof = shapes.sweep([(x, zz) for x, zz in sec], [(0, 0.30 - L / 2 - 0.30, z + Hh + 0.01), (0, 0.30 + L / 2 + 0.06, z + Hh + 0.01)], name="roof", up=(0, 0, 1))
    shapes.cleanup(roof)
    shapes.smooth_shade(roof, 50.0)
    ps.append(tint(roof, "canvas"))
    for y in (0.30 - L / 2 - 0.28, 0.30 + L / 2 + 0.04):
        ps.append(block((W + 0.16, 0.03, 0.05), (0, y, z + Hh - 0.01), "paint_green", 0.006))
    # the driver's seat and footboard
    ps.append(block((W - 0.1, 0.36, 0.05), (0, 0.30 - L / 2 + 0.40, z + 0.50), "wood", 0.01))
    ps.append(block((W - 0.1, 0.05, 0.50), (0, 0.30 - L / 2 + 0.20, z + 0.25), "paint_green", 0.01))
    ps.append(block((W - 0.2, 0.42, 0.04), (0, 0.30 - L / 2 - 0.12, z + 0.045), "wood_dark", 0.008, rot=(-14, 0, 0)))
    for s in (-1, 1):
        ps.append(rod([(s * (W / 2 - 0.05), 0.30 - L / 2 - 0.28, z + 0.10), (s * (W / 2 - 0.02), 0.30 - L / 2 - 0.29, z + Hh - 0.02)], 0.016, "iron", 8))
        ps += lantern_small((s * (W / 2 + 0.07), 0.30 - L / 2 + 0.52, z + 0.95))
    # undercarriage: springs and perch
    for y in (-0.62, 1.12):
        ps.append(block((1.30, 0.10, 0.08), (0, y, z - 0.30 if y > 0 else z - 0.20), "wood_dark", 0.012))
        for s in (-1, 1):
            ps.append(rod([(s * 0.52, y - 0.42, z - 0.06), (s * 0.52, y, z - 0.24 if y > 0 else z - 0.16), (s * 0.52, y + 0.42, z - 0.06)], paint="iron", flat=(0.05, 0.03), subdiv=2))
    ps.append(block((0.09, 1.8, 0.08), (0, 0.25, z - 0.26), "wood_dark", 0.012))
    ps += shafts(-1.36, -3.35, z - 0.26, 1.16, 0.46, 0.43, "paint_red")
    return dict(parts=ps, tex=1024, anchors={"hitch": (0.0, -2.65, 0.0), "seat": (0.0, -0.65, z + 0.525)},
                wheels=[dict(id="prop_life_wagon_delivery_wheels_front", radius=0.46, track=1.52, at=(0.0, -0.62, 0.46), spokes=10, paint="paint_red", width=0.06, hub_r=0.10),
                        dict(id="prop_life_wagon_delivery_wheels_rear", radius=0.62, track=1.62, at=(0.0, 1.12, 0.62), spokes=12, paint="paint_red", width=0.065, hub_r=0.11)],
                about="a four-wheel covered delivery wagon in bottle green with a canvas roof, no lettering",
                notes="Front (shafts) toward -Y. Anchors `hitch` (the horse's origin, on the ground) and `seat` (the driver's seat surface). Two wheelset parts: front and rear. "
                      "The cream side panel is blank on purpose (no lettering).")


def lantern_small(loc):
    ps = [block((0.07, 0.07, 0.11), (0, 0, 0), "black", 0.012), block((0.085, 0.085, 0.02), (0, 0, 0.062), "brass", 0.006), block((0.05, 0.012, 0.07), (0, -0.036, 0.0), "paint_cream", 0.004),
          turned([(0, 0.07), (0.022, 0.075), (0.016, 0.10), (0, 0.11)], paint="brass", segments=8)]
    return placed(ps, loc)


@asset
def prop_life_carriage():
    ps = []
    z = 0.92
    ps.append(block((0.96, 1.20, 0.045), (0, 0.0, z), "black", 0.01))
    for s in (-1, 1):          # the curved sides of the body
        ps.append(prism([(-0.62, 0.0), (0.60, 0.0), (0.62, 0.30), (0.30, 0.34), (-0.20, 0.20), (-0.62, 0.16)], 0.03, "black", (s * 0.48, 0, z), (0, 0, 90), 0.006))
    ps.append(block((0.94, 0.03, 0.42), (0, 0.61, z + 0.21), "black", 0.008))
    ps.append(prism([(-0.48, 0.0), (0.48, 0.0), (0.48, 0.34), (0.30, 0.44), (-0.30, 0.44), (-0.48, 0.34)], 0.028, "black", (0, -0.63, z + 0.02), (-12, 0, 0), 0.006))      # the dashboard
    ps.append(block((0.90, 0.44, 0.07), (0, 0.24, z + 0.43), "claret", 0.03, seed=2))                # the seat cushion
    ps.append(block((0.90, 0.07, 0.34), (0, 0.50, z + 0.62), "claret", 0.03, rot=(-10, 0, 0), seed=3))
    ps.append(block((0.94, 0.46, 0.38), (0, 0.25, z + 0.21), "black", 0.012))
    for s in (-1, 1):
        ps.append(rod([(s * 0.47, 0.02, z + 0.46), (s * 0.49, 0.03, z + 0.62), (s * 0.49, 0.42, z + 0.66), (s * 0.47, 0.56, z + 0.78)], 0.012, "brass", 6, subdiv=2))
        ps.append(rod([(s * 0.56, -0.48, z - 0.02), (s * 0.56, 0.0, z - 0.22), (s * 0.56, 0.48, z - 0.02)], paint="iron", flat=(0.045, 0.028), subdiv=2))      # leaf springs
        ps.append(rod([(s * 0.56, -0.48, z - 0.02), (s * 0.56, 0.0, z - 0.10), (s * 0.56, 0.48, z - 0.02)], paint="iron", flat=(0.045, 0.02), subdiv=2))
        ps += lantern_small((s * 0.56, -0.50, z + 0.34))
        ps.append(rod([(s * 0.50, -0.42, z - 0.30), (s * 0.50, -0.52, z - 0.42)], 0.012, "iron", 6))
    ps.append(block((0.30, 0.20, 0.02), (0.36, -0.47, z - 0.42), "iron", 0.004))            # the step
    ps.append(rod([(-0.60, 0, z - 0.24), (0.60, 0, z - 0.24)], 0.03, "iron", 8))
    ps += shafts(-0.55, -2.55, z - 0.04, 1.02, 0.40, 0.36, "paint_yellow")
    return dict(parts=ps, tex=1024, anchors={"hitch": (0.0, -1.95, 0.0), "seat": (0.0, 0.20, z + 0.468)},
                wheels=[dict(id="prop_life_carriage_wheels", radius=0.66, track=1.40, at=(0.0, 0.0, 0.66), spokes=14, paint="paint_yellow", width=0.045, hub_r=0.085)],
                extra={"draught": "a pony: scale animal_horse_a / animal_horse_b by about 0.8 at the hitch"},
                about="a pony trap: a light two-wheel carriage, black with a claret seat, yellow wheels and brass lamps",
                notes="Front (shafts) toward -Y. `hitch` is on the ground between the shafts, for a pony (the draught horse scaled to about 0.8); `seat` is the cushion top. "
                      "The wheels are the separate part prop_life_carriage_wheels (kind wheelset).")


# ---------------------------------------------------------------- on and by the water

def hull_field(F, L=3.6, beam=1.30, depth=0.48, keel=-0.13, flat=False, paint_out="paint_white", paint_in="wood", strake="paint_green", wall=0.035):
    h = L / 2

    def outer(P, grow=0.0):
        y = P[:, 1]
        u = np.clip(np.abs(y) / h, 0.0, 1.0)
        if flat:       # a punt: square in plan, the bottom rising at both ends
            b = np.full(len(P), beam / 2, np.float32) + grow
            zk = keel + np.clip((u - 0.72) / 0.28, 0.0, 1.0) * (depth - 0.06)
            zs = np.full(len(P), keel + depth, np.float32)
            d = np.maximum(np.abs(P[:, 0]) - b, np.maximum(zk - grow - P[:, 2], np.abs(y) - h - grow))
        else:
            fwd = y < 0
            b = (beam / 2) * np.where(fwd, (1.0 - u ** 2.1) ** 0.62, (1.0 - 0.55 * u ** 3.0)) + grow
            zk = keel + 0.10 * u * u
            zs = keel + depth + 0.14 * u ** 2.2
            t = np.clip((P[:, 2] - zk + grow) / (zs - zk), 0.0, 1.5)
            d = (np.abs(P[:, 0]) - b * np.clip(t, 1e-3, 1.0) ** 0.42) * 0.75
            d = np.maximum(d, np.maximum(zk - grow - P[:, 2], y - h * 0.96 - grow))
        return d, zs

    def shell(P):
        d, zs = outer(P)
        di, _ = outer(P, -wall)
        return np.maximum(np.maximum(d, -di), P[:, 2] - zs)

    def pnt(P):
        d, zs = outer(P)
        di, _ = outer(P, -wall)
        o = np.full(len(P), INDEX[paint_out], np.int32)
        o[P[:, 2] > zs - 0.075] = INDEX[strake]
        o[di < 0.012] = INDEX[paint_in]
        o[(P[:, 2] > zs - 0.012)] = INDEX[paint_in]
        return o
    F.add(shell, (-beam / 2 - 0.05, -h - 0.05, keel - 0.05), (beam / 2 + 0.05, h + 0.05, keel + depth + 0.2), pnt)
    return outer


@asset
def prop_life_rowboat():
    F = Field(1)
    hull_field(F)
    ps = [lump(F, 0.011, 2600, "hull")]
    for y, w in ((-0.75, 1.02), (0.25, 1.22)):
        ps.append(block((w, 0.24, 0.035), (0, y, 0.17), "wood_pale", 0.008, seed=int(y * 4), vj=0.1))
    ps.append(block((1.02, 0.42, 0.035), (0, 1.43, 0.19), "wood_pale", 0.008))
    ps.append(block((0.34, 0.5, 0.03), (0, -1.38, 0.22), "wood_pale", 0.008))
    for i in range(4):
        ps.append(block((0.20, 2.3, 0.022), (-0.31 + i * 0.205, 0.1, -0.055), "wood_grey", 0.005, seed=i, vj=0.12))        # bottom boards
    for s in (-1, 1):
        ps.append(rod([(s * 0.30, -1.25, 0.24), (s * 0.36, 1.25, 0.215)], 0.022, "wood_pale", 8))                          # oars shipped along the thwarts
        ps.append(block((0.11, 0.62, 0.022), (s * 0.375, 1.52, 0.21), "wood_pale", 0.006, rot=(0, 0, s * 1.5)))
        ps.append(block((0.04, 0.10, 0.06), (s * 0.615, 0.42, 0.40), "brass", 0.01))
    ps.append(rod([(0.0, -1.70, 0.44), (0.05, -1.45, 0.30), (0.0, -1.30, 0.26)], 0.012, "rope", 6, subdiv=2))
    return dict(parts=ps, tex=1024, ground=False, foot="water", anchors={"seat": (0.0, 0.25, 0.19), "mooring": (0.0, -1.78, 0.42)}, extra={"waterline": 0.0},
                about="a clinker rowing boat, white with a green sheer strake, oars shipped",
                notes="Origin at the waterline (z = 0) amidships; the bow points to -Y. The keel is 13 cm under water.")


@asset
def prop_life_punt():
    F = Field(2)
    hull_field(F, L=5.2, beam=0.95, depth=0.36, keel=-0.10, flat=True, paint_out="paint_green", paint_in="wood", strake="wood_pale", wall=0.04)
    ps = [lump(F, 0.012, 2000, "punt")]
    for y in (-2.2, 2.2):
        ps.append(block((0.90, 0.75, 0.03), (0, y, 0.235), "wood_pale", 0.008, seed=int(y), vj=0.08))          # the till and the bow deck
    for i, y in enumerate((-1.2, -0.4, 0.4, 1.2)):
        ps.append(block((0.88, 0.09, 0.06), (0, y, -0.03), "wood_dark", 0.008, seed=i))
    for i in range(4):
        ps.append(block((0.20, 3.5, 0.022), (-0.31 + i * 0.205, 0.0, 0.0), "wood_grey", 0.005, seed=i, vj=0.12))
    ps.append(block((0.82, 0.52, 0.09), (0, 0.9, 0.06), "claret", 0.04, seed=3))
    ps.append(block((0.82, 0.10, 0.36), (0, 1.22, 0.20), "claret", 0.04, rot=(-18, 0, 0), seed=4))
    ps.append(rod([(0.36, -2.5, 0.30), (0.33, 1.9, 0.26)], 0.024, "wood_pale", 8))                       # the pole
    return dict(parts=ps, tex=1024, ground=False, foot="water", anchors={"seat": (0.0, 0.9, 0.105), "stand": (0.0, -2.2, 0.25)}, extra={"waterline": 0.0},
                about="a flat-bottomed river punt with a cushioned seat and its pole", notes="Origin at the waterline (z = 0) amidships; the till (where the punter stands) is at -Y.")


@asset
def prop_life_jetty():
    ps = []
    rng = random.Random(3)
    zt = 0.55
    for i in range(26):
        ps.append(block((1.42 + rng.uniform(-0.03, 0.03), 0.148, 0.04), (rng.uniform(-0.012, 0.012), -1.95 + i * 0.156, zt), "wood_grey", 0.007, (0, 0, rng.uniform(-0.8, 0.8)), 0.003, i, 0.16))
    for s in (-1, 1):
        ps.append(block((0.09, 4.1, 0.14), (s * 0.56, 0, zt - 0.09), "wood_dark", 0.012, seed=s + 5))
    for j, y in enumerate((-1.85, -0.6, 0.65, 1.85)):
        ps.append(block((1.56, 0.10, 0.12), (0, y, zt - 0.20), "wood_dark", 0.012, seed=j))
        for s in (-1, 1):
            top = zt + (0.42 if j in (0, 3) else -0.02)
            p = turned([(0.0, -1.25), (0.085, -1.25), (0.095, 0.0), (0.09, top - 0.03), (0.07, top), (0.0, top)], (s * 0.72, y, 0), "wood_dark", 10, wobble=0.04, seed=j * 2 + s + 2, vj=0.12)
            at(p, rot=(rng.uniform(-2, 2), rng.uniform(-2, 2), 0))
            ps.append(p)
    for k in range(4):      # a coil of rope and a mooring ring
        ps.append(ring(0.15 - k * 0.012, zt + 0.035 + k * 0.022, 0.024, 0.014, "rope", 14, (0.40, -1.5, 0)))
    ps.append(ring(0.05, 0.0, 0.018, 0.008, "iron", 10, (-0.72, -1.85, zt + 0.25), (0, 90, 0)))
    for i in range(3):      # a short ladder down to the water at the end
        ps.append(rod([(-0.2, -2.06, zt - 0.15 - i * 0.26), (0.2, -2.06, zt - 0.15 - i * 0.26)], 0.018, "wood_pale", 6))
    for s in (-1, 1):
        ps.append(block((0.045, 0.045, 1.2), (s * 0.2, -2.06, zt - 0.5), "wood_pale", 0.008))
    return dict(parts=ps, tex=1024, foot="water", weather=1.2, keep_origin=True, anchors={"mooring_left": (-0.8, -1.2, 0.0), "mooring_right": (0.8, -1.2, 0.0), "shore": (0.0, 2.05, zt)},
                extra={"waterline": 0.0, "deck_height": zt + 0.02},
                about="a short timber jetty on round piles, 4.1 m long, with a rope coil and a ladder",
                notes="z = 0 is the water surface: the deck is 0.57 m above it and the piles go 1.25 m down. The shore end is at +Y, the water end at -Y.")


# ---------------------------------------------------------------- farm and garden dressing

@asset
def prop_life_scarecrow():
    F = Field(6)
    rag = dict(cloth=0.012, cloth_f=(10.0, 10.0, 5.0))
    F.cap((0, 0, -0.12), (0.02, 0, 1.78), 0.035, 0.03, "wood_grey")
    F.cap((-0.72, 0.0, 1.40), (0.74, 0.01, 1.44), 0.026, 0.026, "wood_grey")
    F.ell((0, 0, 1.12), (0.21, 0.13, 0.36), "dusty_blue", **rag)                               # an old coat
    F.ell((0, 0, 1.38), (0.25, 0.12, 0.10), "dusty_blue", k=0.06, **rag)
    F.add(lambda P: sdf.torus(P, np.array([0.0, 0.0, 1.50], np.float32), 0.085, 0.035, axis=(0.1, 0.1, 1)), (-0.15, -0.15, 1.44), (0.15, 0.15, 1.56), "red", cloth=0.008)   # a scarf
    F.cap((0.05, -0.09, 1.50), (0.09, -0.13, 1.28), 0.035, 0.028, "red", k=0.01, cloth=0.008)
    for s in (-1, 1):
        F.cap((s * 0.22, 0, 1.40), (s * 0.60, 0.0, 1.38 + s * 0.015), 0.085, 0.07, "dusty_blue", k=0.04, **rag)
        F.ell((s * 0.69, 0.0, 1.40), (0.09, 0.05, 0.06), "hay", k=0.02, cloth=0.02, cloth_f=(30.0, 12.0, 12.0))      # straw at the cuffs
    F.box((0, 0, 0.74), (0.20, 0.10, 0.10), 0.05, "dusty_blue", k=0.03, cloth=0.03, cloth_f=(16.0, 16.0, 4.0))        # the ragged hem
    F.ell((-0.06, -0.105, 1.05), (0.05, 0.03, 0.05), "tweed", k=0.01)                          # a patch
    F.ell((0.01, -0.01, 1.66), (0.125, 0.125, 0.145), "sack", k=0.0, cloth=0.008, cloth_f=(12.0, 12.0, 12.0))
    F.ell((0.0, 0, 1.52), (0.10, 0.09, 0.05), "hay", k=0.02, cloth=0.02, cloth_f=(30.0, 30.0, 10.0))
    Hh = Frame((0, 0, 0), (0.01, -0.01, 1.76), ry(8) @ rx(-6), 1.25)
    for fn, lo_, hi_, p in figure.hat_parts("strawhat", "straw_dark", "brown", "red"):
        F.local(fn, lo_, hi_, p, frame=Hh)
    high = F.mesh(0.007, name="scarecrow_h")
    low = C.game_mesh(high, 2600, "scarecrow")
    return dict(low=low, highs=[high], weather=1.3, extras=[C.weeds([(0.08, 0.04), (-0.07, 0.06, 0.8), (0.0, -0.09, 0.9)], 31, 0.32)],
                about="a scarecrow: an old coat and a sack head on a cross of poles")


@asset
def prop_life_beehives():
    ps = []

    def wbc(loc, yaw, seed):
        q = []
        for s in (-1, 1):
            for t in (-1, 1):
                q.append(block((0.05, 0.05, 0.30), (s * 0.22, t * 0.22, 0.10), "paint_white", 0.008, rot=(t * 7, -s * 7, 0)))
        q.append(block((0.60, 0.72, 0.03), (0, -0.04, 0.25), "paint_white", 0.006))
        for i in range(3):
            w = 0.56 - i * 0.02
            lift = shapes.lathe([(0.0, 0.0), (w * 0.72, 0.0), (w * 0.685, 0.19), (0.0, 0.19)], 4)
            lift.data.shade_flat()
            q.append(tint(at(lift, (0, 0, 0.265 + i * 0.185), (0, 0, 45)), "paint_white", 0.05, seed + i))
        q.append(prism([(-0.33, 0.0), (0.33, 0.0), (0.33, 0.03), (0.0, 0.17), (-0.33, 0.03)], 0.66, "paint_white", (0, 0, 0.82), (0, 0, 0), 0.008, seed=seed))
        q.append(block((0.20, 0.02, 0.02), (0, -0.285, 0.275), "black", 0.004))
        return placed(q, loc, yaw)

    ps += wbc((-0.75, 0.05, 0), 6, 1)
    ps += wbc((0.10, 0.12, 0), -5, 2)
    ps.append(block((0.50, 0.50, 0.05), (0.92, -0.02, 0.36), "wood_grey", 0.008))
    for s in (-1, 1):
        for t in (-1, 1):
            ps.append(block((0.05, 0.05, 0.42), (0.92 + s * 0.19, -0.02 + t * 0.19, 0.16), "wood_grey", 0.008))
    skep = shapes.lathe([(0.0, 0.0), (0.21, 0.0)] + [(0.215 * math.cos(math.radians(a)) ** 0.6, 0.02 + 0.34 * math.sin(math.radians(a))) for a in range(0, 91, 9)], 18)
    v = shapes.verts_of(skep)
    rr = np.hypot(v[:, 0], v[:, 1])
    k = 1.0 + 0.035 * np.sin(v[:, 2] * 150.0) * (rr > 0.03)          # coils of straw rope
    v[:, 0] *= k
    v[:, 1] *= k
    shapes.set_verts(skep, v)
    shapes.smooth_shade(skep, 60.0)
    ps.append(tint(at(skep, (0.92, -0.02, 0.385)), "straw"))
    ps.append(block((0.07, 0.03, 0.035), (0.92, -0.225, 0.40), "black", 0.006))
    wd = [(-1.0, 0.3), (-0.5, 0.36, 0.8), (0.1, 0.42, 1.1), (0.45, -0.2, 0.7), (1.2, 0.2, 0.9), (0.7, 0.25, 0.8), (-0.75, -0.25, 0.6)]
    return dict(parts=ps, extras=[C.weeds(wd, 17, 0.30)], about="two white hives with gabled roofs and a straw skep on a stool")


def cloth(w, h, paint, loc, seed=0, yaw=0.0, nx=9, nz=7, thick=0.012, shape=None):
    """A piece of washing hanging from its top edge: a closed thin sheet with wind in it. shape(u, v) -> bool keeps a grid cell."""
    rng = random.Random(seed)
    ph, amp = rng.uniform(0, 6.28), rng.uniform(0.03, 0.06)
    verts, faces = [], []
    idx = {}
    for side in (0, 1):
        for j in range(nz + 1):
            for i in range(nx + 1):
                u, v = i / nx, j / nz
                y = (amp * math.sin(u * 5.0 + ph) * v + 0.035 * v * v * math.sin(u * 11.0 + ph * 2)) + (thick if side else 0.0)
                idx[(side, i, j)] = len(verts)
                verts.append(((u - 0.5) * w * (1 - 0.06 * v * math.sin(ph + 3 * u)), y, -v * h))
    for j in range(nz):
        for i in range(nx):
            if shape and not shape((i + 0.5) / nx, (j + 0.5) / nz):
                continue
            a, b, c, d = idx[(0, i, j)], idx[(0, i + 1, j)], idx[(0, i + 1, j + 1)], idx[(0, i, j + 1)]
            faces.append((a, d, c, b))
            a, b, c, d = idx[(1, i, j)], idx[(1, i + 1, j)], idx[(1, i + 1, j + 1)], idx[(1, i, j + 1)]
            faces.append((a, b, c, d))
    ob = shapes.from_arrays("cloth", verts, faces, smooth=True)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    edges = [e for e in bm.edges if e.is_boundary]
    try:
        bmesh.ops.bridge_loops(bm, edges=edges)
    except Exception:  # noqa: BLE001
        pass
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    shapes.smooth_shade(ob, 60.0)
    at(ob, loc, (0, 0, yaw))
    return tint(ob, paint, 0.03, seed)


WASHING = [(-1.55, 0.95, 1.05, "paint_white", None), (-0.55, 0.62, 0.72, "dusty_blue", lambda u, v: not (v < 0.25 and (u < 0.2 or u > 0.8)) or v < 0.12),
           (0.25, 0.50, 0.82, "cream", lambda u, v: v < 0.3 or abs(u - 0.5) > 0.1), (1.0, 0.70, 0.52, "red", None), (1.70, 0.40, 0.44, "paint_white", None)]
LINE_HALF = 2.2


def line_sag(x):
    return 1.98 - 0.16 * (1 - (x / LINE_HALF) ** 2)


def washing_parts():
    """The washing alone, with its pegs, where it hangs on the clothesline: the animated prop_life_washing_a is made of these (washing.py)."""
    ps = []
    for i, (x, w, h, p, shp) in enumerate(WASHING):
        ps.append(cloth(w, h, p, (x, -0.006, line_sag(x) + 0.012), i + 2, shape=shp, nx=11, nz=9))
        for dx in (-w * 0.38, w * 0.38):
            ps.append(block((0.016, 0.03, 0.07), (x + dx, 0, line_sag(x) + 0.01), "wood_pale", 0.004))
    return ps


@asset
def prop_life_clothesline_bare():
    """The clothesline without its washing: posts, line, prop and basket. The washing that moves in the wind (prop_life_washing_a) hangs on it:
    same origin, the middle of the line."""
    ps = []
    half = LINE_HALF
    for s in (-1, 1):
        ps.append(block((0.09, 0.09, 2.35), (s * half, 0, 0.98), "wood_grey", 0.012, rot=(0, -s * 2.5, 0), seed=s + 3, vj=0.1))
        ps.append(block((0.07, 0.55, 0.06), (s * (half - 0.04), 0, 2.05), "wood_grey", 0.01, seed=s + 6))
    xs = np.linspace(-half, half, 15)
    ps.append(rod([(float(x), 0.0, line_sag(float(x))) for x in xs], 0.008, "rope", 5))
    ps.append(rod([(0.62, 0.30, -0.05), (0.60, 0.02, line_sag(0.6) - 0.01), (0.60, -0.06, line_sag(0.6) + 0.12)], 0.02, "wood_pale", 6))             # the prop
    ps.append(turned([(0.0, 0.0), (0.22, 0.0), (0.27, 0.26), (0.255, 0.26), (0.21, 0.03), (0.0, 0.03)], (-1.2, -0.55, -0.01), "wicker", 14))
    ps.append(turned([(0.0, 0.0), (0.21, 0.0), (0.16, 0.10), (0.0, 0.13)], (-1.2, -0.55, 0.14), "paint_white", 12, wobble=0.08, seed=4))
    wd = [(-2.28, 0.08), (-2.12, -0.1, 0.7), (2.28, -0.06), (2.1, 0.1, 0.8), (0.66, 0.34, 0.6)]
    return dict(parts=ps, tex=1024, extras=[C.weeds(wd, 19, 0.30)], keep_origin=True, about="a clothesline between two posts, a prop and a laundry basket; the washing is prop_life_washing_a",
                notes="4.4 m between the posts, along X. The origin is the middle of the line on the ground: prop_life_washing_a (animated) shares it.")


@asset
def prop_life_clothesline():
    ps = []
    half = 2.2
    for s in (-1, 1):
        ps.append(block((0.09, 0.09, 2.35), (s * half, 0, 0.98), "wood_grey", 0.012, rot=(0, -s * 2.5, 0), seed=s + 3, vj=0.1))
        ps.append(block((0.07, 0.55, 0.06), (s * (half - 0.04), 0, 2.05), "wood_grey", 0.01, seed=s + 6))
    sag = lambda x: 1.98 - 0.16 * (1 - (x / half) ** 2)  # noqa: E731
    xs = np.linspace(-half, half, 15)
    ps.append(rod([(float(x), 0.0, sag(float(x))) for x in xs], 0.008, "rope", 5))
    items = [(-1.55, 0.95, 1.05, "paint_white", None), (-0.55, 0.62, 0.72, "dusty_blue", lambda u, v: not (v < 0.25 and (u < 0.2 or u > 0.8)) or v < 0.12),
             (0.25, 0.50, 0.82, "cream", lambda u, v: v < 0.3 or abs(u - 0.5) > 0.1), (1.0, 0.70, 0.52, "red", None), (1.70, 0.40, 0.44, "paint_white", None)]
    for i, (x, w, h, p, shp) in enumerate(items):
        ps.append(cloth(w, h, p, (x, -0.006, sag(x) + 0.012), i + 2, shape=shp))
        for dx in (-w * 0.38, w * 0.38):
            ps.append(block((0.016, 0.03, 0.07), (x + dx, 0, sag(x) + 0.01), "wood_pale", 0.004))
    ps.append(rod([(0.62, 0.30, -0.05), (0.60, 0.02, sag(0.6) - 0.01), (0.60, -0.06, sag(0.6) + 0.12)], 0.02, "wood_pale", 6))             # the prop
    ps.append(turned([(0.0, 0.0), (0.22, 0.0), (0.27, 0.26), (0.255, 0.26), (0.21, 0.03), (0.0, 0.03)], (-1.2, -0.55, -0.01), "wicker", 14))
    ps.append(turned([(0.0, 0.0), (0.21, 0.0), (0.16, 0.10), (0.0, 0.13)], (-1.2, -0.55, 0.14), "paint_white", 12, wobble=0.08, seed=4))
    wd = [(-2.28, 0.08), (-2.12, -0.1, 0.7), (2.28, -0.06), (2.1, 0.1, 0.8), (0.66, 0.34, 0.6)]
    return dict(parts=ps, tex=1024, extras=[C.weeds(wd, 19, 0.30)], about="a clothesline between two posts with washing, a prop and a laundry basket",
                notes="4.4 m between the posts, along X.")


@asset
def prop_life_woodpile():
    ps = []
    rng = random.Random(8)
    for s in (-1, 1):
        ps.append(block((0.07, 0.07, 1.25), (s * 0.98, 0, 0.52), "wood_grey", 0.01, rot=(0, s * -3, 0), seed=s))
    y_len = 0.42
    z = 0.09
    row = 0
    while z < 1.02:
        x = -0.86 + (0.05 if row % 2 else 0.0)
        while x < 0.84:
            r = rng.uniform(0.065, 0.105)
            L = y_len * rng.uniform(0.9, 1.08)
            log = shapes.lathe([(0.0, 0.0), (r, 0.0), (r * rng.uniform(0.92, 1.0), L), (0.0, L)], 7, wobble=0.10, seed=rng.randrange(999))
            vv = shapes.verts_of(log)
            rr = np.hypot(vv[:, 0], vv[:, 1])
            idx = np.where(rr < 0.01, INDEX["wood_pale"], INDEX["wood_dark" if rng.random() > 0.35 else "wood"]).astype(np.int32)
            log.data.shade_flat()
            C.set_paint(log, idx, np.full(len(vv), rng.uniform(0.85, 1.12), np.float32))
            at(log, (x + r, -L / 2 + rng.uniform(-0.02, 0.02), z + rng.uniform(-0.006, 0.006)), (-90, rng.uniform(0, 360), 0))
            ps.append(log)
            x += 2 * r + 0.004
        z += 0.158
        row += 1
    # the chopping block and the axe left in it
    ps.append(turned([(0.0, 0.0), (0.24, 0.0), (0.225, 0.42), (0.0, 0.42)], (1.55, -0.25, -0.02), "wood", 12, wobble=0.06, seed=2))
    ps.append(turned([(0.0, 0.0), (0.20, 0.0), (0.0, 0.004)], (1.55, -0.25, 0.402), "wood_pale", 12))
    ps.append(rod([(1.55, -0.28, 0.44), (1.32, -0.42, 0.98)], 0.018, "wood_pale", 6))
    ps.append(prism([(-0.05, 0.0), (0.05, -0.012), (0.075, 0.13), (-0.05, 0.11)], 0.03, "steel", (1.57, -0.265, 0.385), (0, -25, 30), 0.004))
    wd = [(-1.08, 0.1), (-0.6, 0.3, 0.8), (0.2, 0.3, 1.0), (1.06, 0.12, 0.8), (1.3, -0.05, 0.6), (1.75, -0.1, 0.7)]
    return dict(parts=ps, tex=1024, extras=[C.weeds(wd, 23, 0.30)], about="a stack of split firewood between stakes, with the chopping block and an axe")


@asset
def prop_life_wheelbarrow():
    ps = []
    ps.append(block((0.50, 0.80, 0.025), (0, 0.10, 0.46), "wood", 0.006, rot=(4, 0, 0)))
    for s in (-1, 1):
        ps.append(prism([(-0.40, 0.0), (0.42, 0.0), (0.50, 0.26), (-0.50, 0.30)], 0.025, "paint_blue", (s * 0.29, 0.10, 0.47), (4, s * -14, 90), 0.005, seed=s))
        ps.append(rod([(s * 0.11, -0.72, 0.24), (s * 0.24, -0.1, 0.42), (s * 0.30, 0.62, 0.50), (s * 0.33, 1.05, 0.58)], paint="wood_pale", flat=(0.045, 0.05), subdiv=1))
        ps.append(block((0.045, 0.05, 0.50), (s * 0.29, 0.50, 0.23), "wood_pale", 0.008, rot=(8, 0, 0)))
    ps.append(prism([(-0.25, 0.0), (0.25, 0.0), (0.34, 0.30), (-0.34, 0.30)], 0.025, "paint_blue", (0, -0.31, 0.46), (-22, 0, 0), 0.005))
    ps += placed(wheel(0.24, 0.05, 6, 0.05, 0.16, "paint_red", "iron", "wood_dark", seed=5), (0, -0.72, 0.24))
    ps.append(rod([(-0.12, -0.72, 0.24), (0.12, -0.72, 0.24)], 0.014, "iron", 6))
    return dict(parts=ps, about="a wooden wheelbarrow, blue boards and a red wheel", notes="The wheel is at -Y, the handles at +Y. A static prop.")


@asset
def prop_life_plough():
    ps = []
    ps.append(rod([(0, -1.25, 0.52), (0, -0.5, 0.62), (0, 0.15, 0.56), (0, 0.42, 0.30)], paint="paint_blue", flat=(0.06, 0.09), subdiv=2))        # the beam
    for s in (-1, 1):
        ps.append(rod([(s * 0.05, 0.30, 0.22), (s * 0.14, 0.9, 0.62), (s * 0.24, 1.45, 0.94), (s * 0.26, 1.62, 0.92)], paint="wood_pale", flat=(0.04, 0.05), subdiv=2))   # the stilts
    ps.append(rod([(-0.2, 1.05, 0.71), (0.2, 1.05, 0.71)], 0.014, "iron", 6))
    mb = prism([(-0.42, 0.0), (0.30, 0.0), (0.44, 0.20), (0.20, 0.42), (-0.30, 0.34)], 0.022, "steel", (0.10, 0.22, 0.02), (0, -22, 78), 0.004)                # the mouldboard
    ps.append(mb)
    ps.append(prism([(-0.26, 0.0), (0.20, 0.0), (0.20, 0.10)], 0.03, "steel", (-0.02, -0.26, 0.01), (0, 0, 84), 0.004))                                    # the share
    ps.append(prism([(-0.035, 0.0), (0.035, 0.06), (0.03, 0.52), (-0.03, 0.52)], 0.016, "steel", (0, -0.36, 0.06), (14, 0, 90), 0.003))                    # the coulter
    ps.append(block((0.05, 0.06, 0.36), (0, 0.36, 0.22), "paint_blue", 0.008))
    ps.append(rod([(0.0, -1.0, 0.52), (0.0, -1.02, 0.30)], 0.016, "iron", 6))
    ps.append(rod([(-0.30, -1.02, 0.20), (0.24, -1.02, 0.28)], 0.014, "iron", 6))
    ps += placed(wheel(0.20, 0.035, 6, 0.04, 0.08, "paint_red", "iron", "iron", seed=1), (-0.30, -1.02, 0.20))
    ps += placed(wheel(0.28, 0.035, 8, 0.04, 0.08, "paint_red", "iron", "iron", seed=2), (0.24, -1.02, 0.28))
    ps.append(rod([(0, -1.25, 0.52), (0, -1.42, 0.50)], 0.012, "iron", 6))
    ps.append(ring(0.045, 0.0, 0.016, 0.008, "iron", 8, (0, -1.46, 0.50), (0, 90, 0)))
    wd = [(0.25, 0.1, 0.9), (-0.2, -0.5, 0.8), (0.3, -0.95, 0.7), (-0.15, 0.6, 0.9), (0.05, -0.2, 1.1)]
    return dict(parts=ps, weather=1.25, extras=[C.weeds(wd, 29, 0.34)], about="a horse plough: blue beam, steel mouldboard and share, two wheels, wooden stilts",
                notes="The hake (hitch ring) is at -Y, the handles at +Y. Stands with its share on the ground.", anchors={"hitch_ring": (0.0, -1.46, 0.50)})


# ---------------------------------------------------------------- build

def build(aid, review_it=True):
    spec = REG[aid]()
    cat = "prop"
    ground = spec.get("ground", True)
    wheels = spec.get("wheels", [])
    parts_side = [{"mesh": w["id"], "kind": "wheelset", "at": list(w["at"]), "radius": w["radius"], "track": w["track"]} for w in wheels]
    extra = {"about": spec.get("about", "")}
    extra.update(spec.get("extra", {}))
    if "low" in spec:
        ob = C.finish(aid, cat, spec["low"], spec["highs"], sculpt=True, tex=spec.get("tex", 512), anchors=spec.get("anchors"), notes=spec.get("notes", ""), extra=extra, ground=ground,
                      extras=spec.get("extras", ()), weather=spec.get("weather", 1.0), foot=spec.get("foot", "ground"))
    else:
        low = shapes.join(spec["parts"], aid)
        centred = ground and not wheels and not spec.get("keep_origin")
        if centred:      # the origin at the centre of the footprint
            lo, hi = shapes.bounds([low])
            dx, dy = -(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2
            for o in [low] + list(spec.get("extras", ())):
                at(o, (dx, dy, 0))
            if spec.get("anchors"):
                spec["anchors"] = {k: (v[0] + dx, v[1] + dy, v[2]) for k, v in spec["anchors"].items()}
        ob = C.finish(aid, cat, low, None, sculpt=False, tex=spec.get("tex", 512), anchors=spec.get("anchors"), parts=parts_side, notes=spec.get("notes", ""), extra=extra,
                      ground=ground and not wheels and not spec.get("keep_origin"), extras=spec.get("extras", ()), weather=spec.get("weather", 1.0),
                      foot=spec.get("foot", "ground" if (ground or wheels) else "none"))
    shown = [ob]
    for w in wheels:
        ws = wheelset(w["id"], w["radius"], w["track"], w.get("width", 0.07), w.get("spokes", 12), w.get("paint", "wood"), w.get("hub_r", 0.11), seed=len(w["id"]))
        wo = C.finish(w["id"], cat, ws, None, sculpt=False, tex=512, prefix="nosnow_", ground=False, check=False, foot="none", weather=1.1,
                      notes=f"Wheelset of {aid}: two spoked wheels on their axle, origin at the axle centre, spins about X. Radius {w['radius']} m, track {w['track']} m.",
                      extra={"about": "wheelset", "parent": aid, "radius": w["radius"]})
        if review_it:
            wo.matrix_world = Matrix.Translation(w["at"])
        shown.append(wo)
    bpy.context.view_layer.update()
    if review_it:
        C.review(shown, aid, figure=True)
        if aid in HERO:
            lo, hi = shapes.bounds(shown)
            tz = hi.z - 0.45 if aid == "prop_life_lamp_gas_a" else lo.z + (hi.z - lo.z) * 0.45
            C.review(shown, aid, figure=True, shots=("macro",), res=(1600, 900), samples=64, target=((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, tz))
        if aid in HERO and "nosheet" not in C.ARGS:
            try:
                C.rig.critique_sheet(shown, C.wb.out("sheet", aid + "_sheet.png"), aid.upper(), rubric=C.rig.RUBRICS["prop"], fast=True)
            except Exception:  # noqa: BLE001
                import traceback
                traceback.print_exc()
    C.hide(shown)
    return shown


def main():
    C.reset()
    for aid in REG:
        if not C.only(aid):
            continue
        try:
            build(aid, "noreview" not in C.ARGS)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            C.SUMMARY[aid] = {"id": aid, "error": repr(e)}
            C.hide([o for o in bpy.data.objects if o.type == "MESH" and not o.hide_render])
            print("LIFE", aid, "FAILED", repr(e))
    C.write_summary("summary_props.json")


if __name__ == "__main__":
    main()
