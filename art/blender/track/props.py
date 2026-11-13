"""Lineside furniture (prop_rail_*): one builder per asset on the kit's trim sheet. Front faces -Y: the side that faces the track or the
approaching train. Moving parts are their own meshes with the origin at the pivot.

Painted ironwork uses the neutral "paint" strip with a vertex tint (black, bottle green, signal red); painted wood the "white" strip;
tarred and creosoted wood the "timber" strip; brass the polished "steel" strip with a yellow tint.
"""
import math
import os
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector

import kit
import plain
from kit import BLACK, GREEN, GREY, OAK, RAIL_TOP, RED, TAR, WHITE
from lib import compat, shapes
from lib import uv as uvlib

MAT = "m_rail_trim"
RES = (1920, 1080)
BRASS = (1.0, 0.74, 0.30)
BLACKWOOD = (0.075, 0.075, 0.08)      # black paint on the white-paint (wood) strip
SILVER = (0.50, 0.47, 0.42)           # bare timber bleached silver-grey by years of weather, on the white (fine grain) strip
BARE_IRON = (0.42, 0.34, 0.29)        # where paint has worn off ironwork: dark, rusting metal, on the iron strip
TIMBER = "m_timber_rail"
# suggested age per prop for the engine's weathering layer (0 new, 0.5 lived-in, 0.9 old)
AGES = {"prop_rail_signal_semaphore_a": 0.5, "prop_rail_buffer_stop": 0.7, "prop_rail_water_crane": 0.55, "prop_rail_telegraph_pole": 0.7, "prop_rail_fence_8m": 0.8,
        "prop_rail_milepost": 0.6, "prop_rail_gradient_post": 0.6, "prop_rail_hut": 0.7, "prop_rail_crossing_deck": 0.65, "prop_rail_crossing_gate": 0.5,
        "prop_rail_point_lever": 0.6}


class Asm:
    """Collects the parts of one asset: maps each into a strip of the trim sheet, gives it a tint, joins and bakes at the end."""

    def __init__(self, seed=1, mat=MAT):
        self.parts = []
        self.n = seed * 131
        self.mat = mat

    def _add(self, ob, tint, strip=None, slot=None):
        """The slot is named by weathering class (docs/art/weathering.md): painted wood, painted iron, bare timber, bare iron, brass, bare steel, brick."""
        kit.tint(ob, tint)
        if slot is None:
            slot = kit.CLASS_SLOTS.get(strip, self.mat)
            if strip == "steel" and max(tint) - min(tint) < 0.08:
                slot = kit.CLASS_SLOTS["bare_steel"]        # bright, unpainted steel (a grip polished by hands), not brass
        shapes.set_material(ob, slot)
        self.parts.append(ob)
        return ob

    def box(self, ob, strip, tint, grain="Z", end=None, slot=None):
        self.n += 1
        kit.box_map(ob, strip, grain, self.n, end_strip=end)
        return self._add(ob, tint, strip, slot)

    def wrap(self, ob, strip, tint, along="v", slot=None):
        self.n += 1
        kit.metre_map(ob, strip, along, self.n)
        return self._add(ob, tint, strip, slot)

    def slot(self, ob, slot):
        kit.tint(ob, (1, 1, 1))
        shapes.set_material(ob, slot)
        self.parts.append(ob)
        return ob

    # shorthand for the common materials
    def timber(self, size, at, grain="Z", tint=(0.9, 0.88, 0.86), chamfer=0.012, rot=None, jitter=0.004, name="timber"):
        self.n += 1
        return self.box(kit.block(size, at, chamfer, jitter, self.n, name=name, rot=rot), "timber", tint, grain, "endgrain")

    def white(self, size, at, grain="Z", tint=WHITE, chamfer=0.008, rot=None, name="white"):
        self.n += 1
        return self.box(kit.block(size, at, chamfer, 0.0015, self.n, name=name, rot=rot), "white", tint, grain, "white")

    def iron(self, size, at, tint=BLACK, grain="Z", chamfer=0.006, rot=None, name="iron", strip="paint"):
        self.n += 1
        return self.box(kit.block(size, at, chamfer, 0.0, self.n, name=name, rot=rot), strip, tint, grain)

    def rod(self, pts, r=0.012, tint=BLACK, n=6, strip="paint", name="rod", subdiv=0):
        return self.wrap(shapes.sweep(shapes.circle_section(r, n), pts, name=name, path_subdiv=subdiv), strip, tint)

    def bolt(self, at, r=0.016, h=0.014, tint=BLACK, up=(0, 0, 1), strip="paint"):
        return self.box(kit.dome_bolt(at, r, h, "bolt", up=up), strip, tint)

    def done(self, name, **kw):
        kw.setdefault("samples", 48)
        kw.setdefault("floor", 0.45)
        return kit.finish(self.parts, name, **kw)


def post(w0, w1, z0, z1, at=(0.0, 0.0), d0=None, d1=None, chamfer=0.012, name="post", lean=(0.0, 0.0), point=0.0):
    """A square timber post tapering from w0 at z0 to w1 at z1 (d0, d1 for a different depth). point > 0 gives it a weathered pyramid top."""
    d0 = d0 or w0
    d1 = d1 or w1
    rs = []
    zs = [z0, (z0 + z1) / 2, z1]
    for z in zs:
        t = (z - z0) / (z1 - z0)
        w, d = w0 + (w1 - w0) * t, d0 + (d1 - d0) * t
        rs.append([(at[0] + x + lean[0] * (z - z0), at[1] + y + lean[1] * (z - z0), z) for x, y in shapes.rect_section(w, d, chamfer)])
    if point:
        rs.append([(at[0] + x + lean[0] * (z1 - z0), at[1] + y + lean[1] * (z1 - z0), z1 + point) for x, y in shapes.rect_section(w1 * 0.35, d1 * 0.35, chamfer * 0.3)])
    return kit.loft(rs, name, smooth=35.0)


def disc(r, t, at, axis="Y", segs=20, name="disc", bevel=0.006):
    """A solid disc of radius r and thickness t facing along an axis."""
    b = min(bevel, t * 0.3, r * 0.2)
    ob = shapes.lathe([(0.0, -t / 2), (r - b, -t / 2), (r, -t / 2 + b), (r, t / 2 - b), (r - b, t / 2), (0.0, t / 2)], segs, name=name, close_bottom=False)
    rot = {"Y": (90, 0, 0), "X": (0, 90, 0), "Z": (0, 0, 0)}[axis]
    return kit.place(ob, at, rot)


def ring(r_in, r_out, t, at, axis="Y", segs=20, name="ring"):
    """A flat ring (a bezel, a handwheel rim) facing along an axis."""
    ob = shapes.lathe([(r_in, -t / 2), (r_out, -t / 2), (r_out, t / 2), (r_in, t / 2), (r_in, -t / 2)], segs, name=name, close_bottom=False)
    rot = {"Y": (90, 0, 0), "X": (0, 90, 0), "Z": (0, 0, 0)}[axis]
    return kit.place(ob, at, rot)


def lamp(a, at, lens_dir=(0, -1, 0), lens_slot="emit_rail_lamp", size=0.19):
    """An oil lamp case with a bullseye lens and a vented top. `at` is the centre of the case."""
    x, y, z = at
    a.iron((size, size, size * 1.3), at, BLACK, chamfer=0.012, name="lamp_case")
    top = shapes.lathe([(size * 0.36, 0.0), (size * 0.4, 0.02), (size * 0.2, 0.05), (size * 0.26, 0.07), (size * 0.26, 0.085), (0.0, 0.11)], 10, name="lamp_top", close_bottom=False,
                       center=(x, y, z + size * 0.64))
    a.wrap(top, "steel", BRASS)
    d = Vector(lens_dir)
    axis = "Y" if abs(d.y) > 0.5 else "X"
    lens_at = (x + d.x * (size / 2 + 0.006), y + d.y * (size / 2 + 0.006), z)
    a.wrap(ring(size * 0.3, size * 0.4, 0.02, lens_at, axis, 14, "lamp_bezel"), "steel", BRASS)
    a.slot(disc(size * 0.31, 0.022, (lens_at[0] + d.x * 0.004, lens_at[1] + d.y * 0.004, lens_at[2]), axis, 14, "lamp_lens", 0.008), lens_slot)
    return lens_at


# ---------------------------------------------------------------- the semaphore signal

SIG_H = 6.6
SIG_PIVOT = (0.0, -0.170, 5.75)


def _sig_w(z):
    return 0.27 - (z + 0.25) * (0.105 / (SIG_H + 0.25))


def build_semaphore():
    """A lower-quadrant home signal on a tapered timber post: finial, lamp, ladder, down rod and balance weight. The arm with its spectacle
    is a separate part (pivot at SIG_PIVOT). The arm points to -X as seen from the front (-Y), the side a driver approaches from."""
    a = Asm(1)
    a.box(post(_sig_w(-0.25), _sig_w(1.15), -0.25, 1.15, name="post_base"), "white", BLACKWOOD, "Z", "white")
    a.box(post(_sig_w(1.15), _sig_w(SIG_H), 1.15, SIG_H, name="post"), "white", WHITE, "Z", "white")
    a.white((0.215, 0.215, 0.05), (0, 0, SIG_H + 0.02), name="post_cap")
    fin = shapes.lathe([(0.085, 0.0), (0.09, 0.025), (0.06, 0.05), (0.04, 0.075), (0.045, 0.10), (0.075, 0.125), (0.095, 0.165), (0.095, 0.195), (0.075, 0.235), (0.04, 0.262),
                        (0.024, 0.285), (0.017, 0.40), (0.0, 0.56)], 14, name="finial", close_bottom=False, center=(0, 0, SIG_H + 0.04))
    a.wrap(fin, "paint", RED)
    a.iron((0.37, 0.37, 0.07), (0, 0, 0.02), (0.62, 0.5, 0.42), chamfer=0.012, name="post_shoe", strip="iron")               # rusting where it stands in the wet
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.bolt((sx * 0.15, sy * 0.15, 0.052), 0.02, 0.016, BRASS, strip="steel")
    px, py, pz = SIG_PIVOT
    a.iron((0.15, 0.085, 0.15), (0, py + 0.047, pz), BLACK, name="bearing")
    for gz in (1.9, 3.2, 4.5):
        a.iron((0.05, 0.03, 0.035), (0.152 - 0.008 * (gz - 1.0) / 4.7, -0.137, gz), BRASS, strip="steel", name="rod_guide")
    # the lamp behind the red glass
    lx = 0.36
    a.iron((0.22, 0.05, 0.045), (0.19, -0.05, pz - 0.14), BLACK, name="lamp_bracket")
    a.iron((0.045, 0.05, 0.16), (0.10, -0.05, pz - 0.07), BLACK, name="lamp_bracket_up")
    lens = lamp(a, (lx, -0.045, pz))
    # the down rod and the balance weight
    a.rod([(0.135, -0.135, pz - 0.06), (0.17, -0.14, 1.02)], 0.011, BLACK, name="down_rod")
    a.iron((0.07, 0.10, 0.13), (0.155, -0.10, 0.95), BLACK, name="weight_bracket")
    a.iron((0.66, 0.028, 0.055), (0.40, -0.165, 0.95), BLACK, grain="X", name="weight_lever", rot=(0, 4, 0))
    a.wrap(disc(0.125, 0.075, (0.66, -0.165, 0.93), "Y", 16, "weight"), "paint", BLACK)
    a.bolt((0.155, -0.182, 0.95), 0.02, 0.014, up=(0, -1, 0))
    # the ladder at the back
    top_y = _sig_w(5.3) / 2 + 0.03
    for sx in (-0.19, 0.19):
        st = shapes.sweep(shapes.rect_section(0.045, 0.03, 0.006), [(sx, 1.05, -0.1), (sx, top_y, 5.35)], name="ladder_stile")
        a.wrap(st, "paint", BLACK)
    n = 18
    for i in range(n):
        t = (i + 0.7) / n
        y, z = 1.05 + (top_y - 1.05) * t, -0.1 + 5.45 * t
        a.rod([(-0.19, y, z), (0.19, y, z)], 0.011, BARE_IRON, 5, strip="iron", name="rung")          # boots have had the paint off every rung
    a.iron((0.42, 0.05, 0.03), (0, top_y - 0.02, 5.33), BLACK, grain="X", name="ladder_stay")
    return a, {"light_lamp": lens, "arm_pivot": SIG_PIVOT, "soot_lamp": (lx, -0.045, pz + 0.22)}


def build_semaphore_arm():
    """The arm and spectacle, origin at the pivot, horizontal (danger). Red with a white band in front, white with a black band behind."""
    a = Asm(2)
    a.box(kit.block((1.32, 0.03, 0.27), (-0.62, 0, 0), 0.006, name="arm_board"), "red", (1, 1, 1), "X", "red")
    a.white((0.17, 0.007, 0.272), (-1.0, -0.016, 0), "Z", name="arm_band")
    a.white((1.30, 0.007, 0.262), (-0.62, 0.016, 0), "X", name="arm_back")
    a.white((0.17, 0.006, 0.264), (-1.0, 0.021, 0), "Z", BLACKWOOD, name="arm_back_band")
    plate = kit.prism([(-0.06, -0.075), (0.10, -0.31), (0.235, -0.405), (0.37, -0.33), (0.49, -0.04), (0.42, 0.105), (0.30, 0.125), (-0.06, 0.075)], -0.009, 0.009, "Y", "spectacle", chamfer=0.004)
    a.box(plate, "paint", BLACK, "X")
    for (gx, gz), slot in (((0.36, 0.0), "glass_rail_red"), ((0.36 * math.cos(math.radians(50)), -0.36 * math.sin(math.radians(50))), "glass_rail_green")):
        a.wrap(ring(0.085, 0.112, 0.034, (gx, 0, gz), "Y", 16, "glass_bezel"), "paint", BLACK)
        a.slot(disc(0.087, 0.026, (gx, 0, gz), "Y", 16, "glass", 0.008), slot)
    a.wrap(disc(0.045, 0.06, (0, 0, 0), "Y", 12, "arm_boss"), "paint", BLACK)
    return a


# ---------------------------------------------------------------- the buffer stop

def build_buffer_stop():
    """A rail-built buffer stop: per side an upright rail bent up to the beam and a raking back stay, a red timber beam, a tail lamp. It
    stands over the last 2.7 m of a track: origin on the centre line at the middle of its footprint, the beam toward -Y (the train)."""
    a = Asm(3)
    prof, _ = plain.rail_profile()
    sec = [(float(x), float(z) - 0.075) for x, z in prof]
    for sx in (-1, 1):
        x = sx * 1.02
        up = shapes.sweep(sec, [(x, 0.45, 0.375), (x, -0.25, 0.375), (x, -0.72, 0.50), (x, -0.98, 0.80), (x, -1.08, 1.20), (x, -1.10, 1.66)], name="stop_upright", path_subdiv=3)
        a.wrap(up, "iron", (0.88, 0.84, 0.8))
        stay = shapes.sweep(sec, [(x, 1.32, 0.36), (x, -0.98, 1.40)], name="stop_stay")
        a.wrap(stay, "iron", (0.82, 0.78, 0.74))
        for y in (0.30, 1.22):
            a.timber((0.30, 0.34, 0.42), (x, y, 0.09), "Y", TAR, name="stop_foot")
            for bx in (-0.09, 0.09):
                a.bolt((x + bx, y, 0.30), 0.02, 0.016, (0.3, 0.27, 0.25), strip="iron")
        a.iron((0.07, 0.33, 0.37), (x, -1.25, 1.50), BLACK, name="beam_strap")
        for bz in (1.40, 1.60):
            a.bolt((x, -1.418, bz), 0.022, 0.016, BLACK, up=(0, -1, 0))
    a.rod([(-1.02, -1.0, 0.86), (1.02, -1.0, 0.86)], 0.016, (0.3, 0.27, 0.25), strip="iron", name="stop_tie")
    a.box(kit.block((2.62, 0.30, 0.34), (0, -1.25, 1.50), 0.018, 0.004, 3, name="stop_beam"), "red", (1, 1, 1), "X", "red")
    a.iron((0.2, 0.2, 0.03), (0, -1.25, 1.685), BLACK, name="lamp_foot")
    lens = lamp(a, (0, -1.25, 1.80), lens_slot="glass_rail_red", size=0.17)
    return a, {"buffer_face": (0, -1.40, 1.50), "light_lamp": lens}


# ---------------------------------------------------------------- the water crane

def build_water_crane():
    """A cast-iron water column in the company's green: fluted base, swan-neck arm parked along +X (parallel to the track), leather bag,
    brass handwheel toward the track (-Y). Origin at the column's base."""
    a = Asm(4)
    col = shapes.lathe([(0.0, -0.12), (0.36, -0.12), (0.36, 0.05), (0.33, 0.08), (0.24, 0.10), (0.22, 0.26), (0.165, 0.36), (0.15, 0.44), (0.135, 0.50), (0.125, 1.6), (0.115, 2.95),
                        (0.15, 3.0), (0.15, 3.10), (0.12, 3.15), (0.105, 3.45), (0.135, 3.50), (0.135, 3.58), (0.09, 3.64), (0.045, 3.76), (0.0, 3.80)], 20, name="column", seed=4)
    a.wrap(col, "paint", GREEN)
    for bz, br in ((0.52, 0.136), (1.52, 0.127), (2.90, 0.117)):
        a.wrap(shapes.lathe([(br - 0.004, 0.0), (br + 0.012, 0.012), (br + 0.012, 0.05), (br - 0.004, 0.062)], 20, name="column_band", close_bottom=False, center=(0, 0, bz)), "steel", BRASS)
    arm = shapes.sweep(shapes.circle_section(0.078, 12), [(0.0, 0, 3.28), (0.22, 0, 3.36), (0.7, 0, 3.40), (1.7, 0, 3.40), (2.12, 0, 3.34), (2.30, 0, 3.12), (2.32, 0, 2.95)], name="crane_arm", path_subdiv=3)
    a.wrap(arm, "paint", GREEN)
    a.wrap(ring(0.07, 0.10, 0.05, (2.32, 0, 2.96), "Z", 12, "arm_collar"), "steel", BRASS)
    bag = shapes.sweep(shapes.circle_section(0.085, 10, 0.06, 2), [(2.32, 0, 2.97), (2.325, 0.01, 2.6), (2.33, 0.0, 2.25), (2.34, -0.015, 1.98)], scale=lambda t: 1.0 - 0.22 * t, name="bag", path_subdiv=2)
    a.wrap(bag, "iron", (0.62, 0.5, 0.42))
    a.rod([(0.0, 0, 3.74), (1.35, 0, 3.46)], 0.016, BLACK, name="arm_stay")
    # the handwheel
    a.rod([(0, -0.10, 1.18), (0, -0.30, 1.18)], 0.02, BLACK, name="wheel_spindle")
    a.wrap(ring(0.18, 0.22, 0.034, (0, -0.28, 1.18), "Y", 20, "wheel_rim"), "steel", BRASS)
    for k in range(4):
        ang = math.radians(45 + 90 * k)
        a.rod([(0, -0.28, 1.18), (0.19 * math.cos(ang), -0.28, 1.18 + 0.19 * math.sin(ang))], 0.013, BRASS, 5, strip="steel", name="wheel_spoke")
    a.wrap(disc(0.04, 0.05, (0, -0.28, 1.18), "Y", 10, "wheel_hub"), "steel", BRASS)
    return a, {"spout": (2.34, -0.015, 1.98), "valve_wheel": (0, -0.30, 1.18)}


# ---------------------------------------------------------------- the telegraph pole

def build_telegraph_pole():
    """A creosoted pole with two cross-arms, eight porcelain insulators and a zinc cap. No wires: anchors wire_0..7 are the insulator tops."""
    a = Asm(5)
    pole = shapes.lathe([(0.0, -0.3), (0.135, -0.3), (0.13, 0.0), (0.115, 2.5), (0.10, 5.0), (0.088, 7.35)], 12, name="pole", seed=5, wobble=0.03, wobble_freq=0.6, lean=1.7, lean_dir=70, close_top=True)
    a.wrap(pole, "white", (SILVER[0] * 0.86, SILVER[1] * 0.84, SILVER[2] * 0.82), slot=TIMBER)          # creosote long gone grey
    k = math.tan(math.radians(1.7))
    lx, ly = k * math.cos(math.radians(70)), k * math.sin(math.radians(70))
    top = (lx * 7.35, ly * 7.35)
    a.wrap(shapes.lathe([(0.105, 0.0), (0.11, 0.03), (0.0, 0.12)], 12, name="pole_cap", close_bottom=False, center=(top[0], top[1], 7.34)), "paint", GREY)
    anchors = {}
    i = 0
    for z, ln, xs in ((6.95, 1.55, (-0.66, -0.3, 0.3, 0.66)), (6.45, 1.25, (-0.52, -0.22, 0.22, 0.52))):
        cx, cy = lx * z, ly * z
        a.box(kit.block((ln, 0.085, 0.11), (cx, cy - 0.11, z), 0.01, 0.003, int(z * 10), name="cross_arm", rot=(0, random.Random(int(z * 10)).uniform(-2.2, 2.2), 0)),
              "white", (SILVER[0] * 0.8, SILVER[1] * 0.8, SILVER[2] * 0.8), "X", "endgrain", slot=TIMBER)
        a.bolt((cx, cy - 0.158, z), 0.018, 0.014, BLACK, up=(0, -1, 0))
        for x in xs:
            a.rod([(cx + x, cy - 0.11, z + 0.04), (cx + x, cy - 0.11, z + 0.15)], 0.011, BLACK, 5, name="pin")
            ins = shapes.lathe([(0.014, 0.0), (0.043, 0.012), (0.047, 0.05), (0.032, 0.064), (0.04, 0.08), (0.032, 0.098), (0.0, 0.106)], 10, name="insulator", close_bottom=False,
                               center=(cx + x, cy - 0.11, z + 0.105))
            a.wrap(ins, "white", (1.0, 1.0, 0.98), along="u")
            anchors[f"wire_{i}"] = (cx + x, cy - 0.11, z + 0.175)
            i += 1
    for sx in (-1, 1):
        a.iron((0.03, 0.012, 0.62), (lx * 6.9 + sx * 0.22, ly * 6.9 - 0.158, 6.73), BLACK, rot=(0, sx * 42, 0), name="arm_brace")
    return a, anchors


# ---------------------------------------------------------------- the lineside fence

FENCE_WIRES = (0.24, 0.44, 0.64, 0.84, 1.04, 1.22)


def build_fence():
    """Eight metres of post-and-wire lineside fence along X: four timber posts 2 m apart and six wires. It tiles: the next segment's posts
    continue the spacing and the wires meet at mid span."""
    a = Asm(6)
    rng = random.Random(6)
    for i, x in enumerate((-3.0, -1.0, 1.0, 3.0)):
        w = rng.uniform(0.115, 0.14)
        p = post(w, w * 0.94, -0.22, 1.30 + rng.uniform(-0.03, 0.04), (x + rng.uniform(-0.02, 0.02), rng.uniform(-0.015, 0.015)), chamfer=0.012, name=f"fence_post_{i}",
                 lean=(rng.uniform(-0.02, 0.02) + (0.07 if i == 2 else 0.0), rng.uniform(-0.025, 0.025) + (0.05 if i == 2 else 0.0)), point=0.07)
        v = rng.uniform(0.72, 1.0)                           # one post has started to go over
        a.box(p, "white", (SILVER[0] * v, SILVER[1] * v, SILVER[2] * v * rng.uniform(0.9, 1.0)), "Z", "endgrain", slot=TIMBER)
    for z in FENCE_WIRES:
        pts = []
        for k in range(17):
            x = -4.0 + 0.5 * k
            span = ((x + 3.0) % 2.0) / 2.0          # 0 at a post, 0.5 at mid span
            pts.append((x, -0.068, z - 0.014 * math.sin(math.pi * span) + rng.uniform(-0.002, 0.002) * (0 < k < 16)))
        a.rod(pts, 0.0075, (0.50, 0.42, 0.37), 4, strip="iron", name="fence_wire")        # rusted wire
    return a, {}


# ---------------------------------------------------------------- mile and gradient posts

def build_milepost():
    """A cast-iron milepost: a square post on a black foot carrying two round-headed plates set at an angle, one toward each direction of the line,
    each with a raised black rim and raised studs where the figures would be (no figures: studs mark the quarters). It has settled a little."""
    a = Asm(7)
    lean = (0.018, -0.012)
    a.box(post(0.15, 0.145, -0.2, 0.24, name="mile_foot", lean=lean), "paint", BLACK, "Z")
    a.box(post(0.13, 0.115, 0.24, 0.80, name="mile_post", lean=lean, chamfer=0.016), "paint", (0.93, 0.92, 0.88), "Z")
    a.iron((0.17, 0.17, 0.035), (lean[0] * 0.44, lean[1] * 0.44, 0.245), BLACK, chamfer=0.01, name="mile_collar")
    arc = [(0.145 * math.cos(math.radians(t)), 0.20 + 0.145 * math.sin(math.radians(t))) for t in range(0, 181, 20)]
    prof = [(-0.145, 0.0), (0.145, 0.0)] + arc
    cx, cz = lean[0] * 1.0, 0.74
    for s_, studs in ((-1, 3), (1, 1)):
        rot = (0, 0, s_ * 40)
        c, sn = math.cos(math.radians(s_ * 40)), math.sin(math.radians(s_ * 40))
        at = (cx + s_ * 0.105, -0.085 + lean[1], cz)
        rim = kit.prism([(x * 1.09, -0.012 + z * 1.07) for x, z in prof], -0.004, 0.022, "Y", "mile_rim", chamfer=0.004)
        a.box(kit.place(rim, at, rot), "paint", BLACK, "X")
        face = kit.prism(prof, -0.014, 0.0, "Y", "mile_face", chamfer=0.003)
        a.box(kit.place(face, at, rot), "paint", (0.93, 0.92, 0.88), "X")
        for k in range(studs):                               # raised studs for the quarter miles
            dx = (k - (studs - 1) / 2) * 0.07
            stud = kit.dome_bolt((dx, -0.013, 0.20), 0.019, 0.012, "mile_stud", up=(0, -1, 0))
            a.box(kit.place(stud, at, rot), "paint", BLACK, "X")
    return a, {}


def build_gradient_post():
    """A white gradient post: one arm tilted up, the other down, black tips. No figures."""
    a = Asm(8)
    a.box(post(0.15, 0.14, -0.2, 0.22, name="grad_foot"), "white", BLACKWOOD, "Z", "white")
    a.box(post(0.14, 0.125, 0.22, 1.42, name="grad_post", point=0.05), "white", WHITE, "Z", "white")
    a.white((0.74, 0.032, 0.15), (-0.40, -0.086, 1.20), "X", name="grad_arm_level")
    a.white((0.74, 0.032, 0.15), (0.395, -0.086, 1.20 - 0.37 * math.sin(math.radians(9))), "X", rot=(0, 9, 0), name="grad_arm_fall")
    for x, z in ((-0.745, 1.20), (0.76, 1.20 - 0.74 * math.sin(math.radians(9)))):
        a.white((0.06, 0.036, 0.155), (x, -0.086, z), "Z", BLACKWOOD, name="grad_tip")
    a.bolt((0, -0.10, 1.2), 0.02, 0.014, BLACK, up=(0, -1, 0))
    return a, {}


# ---------------------------------------------------------------- the platelayers' hut

HUT_W, HUT_D, HUT_EAVES, HUT_RISE = 3.4, 2.5, 1.95, 0.80


def build_hut():
    """A platelayers' hut built of old sleepers stood on end, a tarred felt roof with battens, a green plank door and a small window on the
    front (-Y), a brick chimney outside the right-hand gable."""
    a = Asm(9)
    rng = random.Random(9)

    def shade():                                             # old sleepers, the creosote long weathered to a silvered brown
        v = rng.uniform(0.78, 1.0)
        return (0.50 * v, 0.40 * v * rng.uniform(0.95, 1.03), 0.31 * v * rng.uniform(0.92, 1.05))

    nb = 13
    bw = HUT_W / nb
    for wall_y in (-HUT_D / 2, HUT_D / 2):
        for i in range(nb):
            x = -HUT_W / 2 + bw * (i + 0.5)
            if wall_y < 0 and abs(x) < 0.5:
                continue                                     # the doorway
            h = HUT_EAVES + rng.uniform(-0.03, 0.02)
            b = kit.block((bw - rng.uniform(0.004, 0.012), 0.125, h + 0.12), (x, wall_y + rng.uniform(-0.008, 0.008), h / 2 - 0.06), 0.012, 0.005, rng.randrange(1 << 20), name="hut_sleeper")
            a.box(b, "white", shade(), "Z", "endgrain", slot=TIMBER)
    ng = 10
    gw = HUT_D / ng
    half = HUT_D / 2

    def zt(y):
        return HUT_EAVES + HUT_RISE * (1 - abs(y) / half) - 0.02

    for sx in (-1, 1):
        for i in range(ng):
            y0, y1 = -half + gw * i + 0.004, -half + gw * (i + 1) - 0.004
            xw = sx * (HUT_W / 2 - 0.0625) + rng.uniform(-0.006, 0.006)
            b = kit.prism([(y0, -0.12), (y1, -0.12), (y1, zt(y1)), (y0, zt(y0))], xw - 0.0625, xw + 0.0625, "X", "hut_gable", chamfer=0.008)
            a.box(b, "white", shade(), "Z", "endgrain", slot=TIMBER)
    # the roof: two slabs of tarred felt with battens and a ridge board
    pitch = math.degrees(math.atan(HUT_RISE / half))
    over = 0.30
    slope = (half + over) / math.cos(math.radians(pitch))
    for s in (-1, 1):
        ym = s * (half + over) / 2
        zm = HUT_EAVES + HUT_RISE * (1 - abs(ym) / half) + 0.045
        a.timber((HUT_W + 0.56, slope, 0.05), (0, ym, zm), "X", (0.50, 0.49, 0.52), chamfer=0.012, rot=(-s * pitch, 0, 0), name="hut_roof")      # tarred: matte and dark
        for bx in (-1.65, -0.83, 0.0, 0.83, 1.65):
            a.timber((0.055, slope + 0.01, 0.022), (bx, ym, zm + 0.036 / math.cos(math.radians(pitch))), "Y", (0.36, 0.35, 0.37), chamfer=0.006, rot=(-s * pitch, 0, 0), name="hut_batten")
    a.timber((HUT_W + 0.6, 0.15, 0.055), (0, 0, HUT_EAVES + HUT_RISE + 0.085), "X", (0.36, 0.35, 0.37), name="hut_ridge")
    # the door: three planks, two ledges, a latch
    fy = -half - 0.02
    for i in range(3):
        a.white((0.262, 0.035, 1.84), (-0.268 + 0.268 * i, fy, 0.90), "Z", (GREEN[0] * 1.8, GREEN[1] * 1.8, GREEN[2] * 1.8), name="hut_door")
    for z in (0.35, 1.50):
        a.white((0.78, 0.03, 0.11), (0, fy - 0.03, z), "X", (GREEN[0] * 1.55, GREEN[1] * 1.55, GREEN[2] * 1.55), name="hut_ledge")
    a.timber((1.10, 0.15, 0.13), (0, -half - 0.005, 1.90), "X", (0.7, 0.68, 0.66), name="hut_lintel")
    a.iron((0.035, 0.03, 0.12), (0.30, fy - 0.03, 0.98), BLACK, name="hut_latch")
    a.timber((0.95, 0.34, 0.16), (0, -half - 0.21, 0.02), "X", (0.72, 0.7, 0.68), name="hut_step")
    # a shovel and a pick leaning on the wall beside the door
    for tx, tilt, head in ((-0.72, 9.0, "shovel"), (-0.95, -7.0, "pick")):
        top = (tx + math.sin(math.radians(tilt)) * 1.25, -half - 0.075, 1.27)
        foot = (tx, -half - 0.26, 0.02)
        a.rod([foot, top], 0.019, OAK, 6, strip="white", name="tool_shaft")
        if head == "shovel":
            a.iron((0.2, 0.02, 0.27), (foot[0], foot[1] + 0.012, 0.14), (0.42, 0.42, 0.44), chamfer=0.006, rot=(16, 0, 0), name="shovel_blade")
        else:
            a.iron((0.5, 0.04, 0.045), (top[0], top[1] - 0.004, top[2] - 0.03), (0.34, 0.33, 0.33), grain="X", chamfer=0.008, rot=(0, 6, 0), name="pick_head")
    # the window
    wx = 1.05
    a.white((0.56, 0.05, 0.56), (wx, -half - 0.075, 1.28), "X", name="hut_window_frame")
    a.slot(kit.block((0.44, 0.02, 0.44), (wx, -half - 0.098, 1.28), 0.004, name="hut_window_glass"), "glass_rail_lamp")
    a.white((0.03, 0.03, 0.45), (wx, -half - 0.106, 1.28), "Z", name="hut_window_bar")
    a.white((0.45, 0.03, 0.03), (wx, -half - 0.106, 1.28), "X", name="hut_window_bar_h")
    a.white((0.64, 0.09, 0.04), (wx, -half - 0.09, 0.985), "X", name="hut_window_sill")
    # the chimney: stacked lengths of brickwork, each exactly the brick strip's height, so the courses run through
    hb = kit.ATLAS["strips"]["brick"]["h_m"]
    cx = HUT_W / 2 + 0.26
    n = int(math.ceil(3.25 / hb))
    for i in range(n):
        sooty = 1.0 - 0.45 * max(0.0, (i - (n - 3)) / 2.0)          # the top courses black with smoke
        a.box(kit.block((0.52, 0.74, hb), (cx, 0, -0.10 + hb * (i + 0.5)), 0.004, name="hut_chimney"), "brick", (sooty, sooty, sooty), "X")
    ztop = -0.10 + hb * n
    a.box(kit.block((0.62, 0.84, hb), (cx, 0, ztop - hb * 0.5 + 0.11), 0.006, name="hut_chimney_corbel"), "brick", (0.45, 0.43, 0.42), "X")
    pot = shapes.lathe([(0.0, 0.0), (0.13, 0.0), (0.125, 0.04), (0.105, 0.07), (0.095, 0.30), (0.115, 0.33), (0.115, 0.36), (0.08, 0.36), (0.08, 0.1)], 12, name="hut_pot", close_bottom=False,
                       center=(cx, 0, ztop + 0.10))
    a.wrap(pot, "iron", (0.62, 0.42, 0.32), slot="m_brick_rail")
    return a, {"door": (0, -half - 0.05, 0.0), "chimney_a": (cx, 0, ztop + 0.48)}


# ---------------------------------------------------------------- the level crossing

DECK_Y = 3.0          # half the road width the deck carries
DECK_TOP = RAIL_TOP - 0.004


def build_crossing_deck():
    """A timber level-crossing deck for one track: baulks between and outside the rails, flush with the rail tops, and packed-stone ramps down
    to the road on both sides. The road runs along X (8 m of it), the track along Y; the deck is 6 m wide. It lies over a plain track panel."""
    a = Asm(10, mat=MAT)
    rng = random.Random(10)
    xs = [(-0.52 + 0.26 * i, 0.252) for i in range(5)]
    for s in (-1, 1):
        xs += [(s * (0.955 + 0.297 * i), 0.289) for i in range(4)]
    for x, w in xs:
        ln = 2 * DECK_Y + rng.uniform(-0.05, 0.05)
        v = rng.uniform(0.7, 0.98)
        b = kit.block((w, ln, 0.11), (x, rng.uniform(-0.02, 0.02), DECK_TOP - 0.055 + rng.uniform(-0.004, 0.0)), 0.014, 0.004, rng.randrange(1 << 20), name="deck_baulk")
        a.box(b, "white", (0.56 * v, 0.46 * v, 0.35 * v), "Y", "endgrain", slot=TIMBER)
        for sy in (-1, 1):
            a.bolt((x, sy * (DECK_Y - 0.35), DECK_TOP - 0.004), 0.022, 0.012, (0.3, 0.27, 0.25), strip="iron")
            a.bolt((x, sy * 0.9, DECK_TOP - 0.004), 0.022, 0.012, (0.3, 0.27, 0.25), strip="iron")
    for sy in (-1, 1):                                       # the bearers the baulks rest on, closing the ends
        a.timber((1.27, 0.22, 0.20), (0, sy * (DECK_Y - 0.12), 0.245), "X", TAR, name="deck_bearer")
        for s in (-1, 1):
            a.timber((1.20, 0.22, 0.20), (s * 1.40, sy * (DECK_Y - 0.12), 0.245), "X", TAR, name="deck_bearer")
    ang = math.degrees(math.atan((DECK_TOP + 0.02) / 2.0))
    for s in (-1, 1):
        ramp = kit.prism([(2.0, DECK_TOP - 0.006), (4.0, -0.02), (4.0, -0.12), (2.0, -0.12)] if s > 0 else [(-4.0, -0.12), (-4.0, -0.02), (-2.0, DECK_TOP - 0.006), (-2.0, -0.12)],
                         -DECK_Y, DECK_Y, "Y", "deck_ramp", chamfer=0.0)
        uvlib.box_metres(ramp)
        uv, _ = compat.active_uv_data(ramp)
        compat.set_uv_data(ramp, uv / kit.BALLAST_TILE_M)
        kit.tint(ramp, (0.86, 0.83, 0.8))
        shapes.set_material(ramp, "m_track_ballast")
        a.parts.append(ramp)
        for sy in (-1, 1):
            a.timber((2.08, 0.17, 0.2), (s * 3.0, sy * (DECK_Y + 0.02), 0.19), "X", TAR, rot=(0, s * ang, 0), name="deck_kerb")
    return a, {"road_axis": (1, 0, 0), "gate_post_0": (-2.75, -DECK_Y - 0.25, 0), "gate_post_1": (-2.75, DECK_Y + 0.25, 0), "gate_post_2": (2.75, -DECK_Y - 0.25, 0),
               "gate_post_3": (2.75, DECK_Y + 0.25, 0)}


GATE_HINGE = (0.19, 0.0, 0.0)
GATE_L = 3.0


def build_gate_post():
    a = Asm(11)
    a.box(post(0.27, 0.26, -0.25, 0.3, name="gate_post_foot"), "white", BLACKWOOD, "Z", "white")
    a.box(post(0.26, 0.24, 0.3, 1.72, name="gate_post", point=0.09), "white", WHITE, "Z", "white")
    for z in (0.42, 1.36):
        a.iron((0.12, 0.05, 0.05), (0.15, 0, z), BLACK, grain="X", name="gate_hinge_pin")
    return a, {"hinge": GATE_HINGE}


def build_gate_leaf():
    """The gate leaf, origin on the hinge axis at ground level, closed across the road along +X: a white five-bar gate with a diagonal brace and
    a red disc."""
    a = Asm(12)
    z0, z1 = 0.26, 1.42
    a.white((0.11, 0.085, z1 - z0 + 0.16), (0.055, 0, (z0 + z1) / 2 + 0.03), "Z", name="gate_hang_stile")
    a.white((0.095, 0.08, z1 - z0 + 0.06), (GATE_L - 0.05, 0, (z0 + z1) / 2), "Z", name="gate_fall_stile")
    a.white((GATE_L - 0.06, 0.08, 0.105), (GATE_L / 2, 0, z1 - 0.05), "X", name="gate_top_rail")
    a.white((GATE_L - 0.06, 0.075, 0.095), (GATE_L / 2, 0, z0 + 0.05), "X", name="gate_bottom_rail")
    for z in (0.555, 0.80, 1.05):
        a.white((GATE_L - 0.12, 0.034, 0.078), (GATE_L / 2, 0.0, z), "X", name="gate_bar")
    ln = math.hypot(GATE_L - 0.2, z1 - z0 - 0.15)
    a.white((ln, 0.03, 0.085), (GATE_L / 2, -0.035, (z0 + z1) / 2), "X", rot=(0, -math.degrees(math.atan2(z1 - z0 - 0.15, GATE_L - 0.2)), 0), name="gate_brace")
    a.white((0.085, 0.03, z1 - z0 - 0.1), (GATE_L / 2, 0.035, (z0 + z1) / 2), "Z", name="gate_mid_stile")
    a.wrap(disc(0.34, 0.03, (GATE_L / 2, -0.06, 0.93), "Y", 24, "gate_disc"), "paint", RED)
    a.wrap(disc(0.34, 0.012, (GATE_L / 2, 0.062, 0.93), "Y", 24, "gate_disc_back"), "paint", RED)
    for z in (0.42, 1.36):
        a.iron((0.62, 0.012, 0.05), (0.30, -0.048, z), BLACK, grain="X", name="gate_strap")
    a.iron((0.05, 0.03, 0.2), (GATE_L - 0.05, -0.05, 0.95), BLACK, name="gate_latch")
    return a


# ---------------------------------------------------------------- the point lever

LEVER_PIVOT = (0.0, 0.0, 0.36)


def build_point_lever():
    """A weighted ground lever for hand points on two timbers, its rod toward the track (-Y). The lever arm is a separate part (pivot at
    LEVER_PIVOT, swinging in the XZ plane, parallel to the track)."""
    a = Asm(13)
    for sx in (-1, 1):
        a.timber((0.25, 1.30, 0.14), (sx * 0.30, 0, 0.01), "Y", TAR, name="lever_timber")
    a.iron((0.92, 0.34, 0.03), (0, 0, 0.09), BLACK, grain="X", name="lever_plate")
    for sy in (-1, 1):
        ch = kit.prism([(-0.22, 0.10), (0.22, 0.10), (0.075, 0.43), (-0.075, 0.43)], sy * 0.05 - 0.011, sy * 0.05 + 0.011, "Y", "lever_cheek", chamfer=0.004)
        a.box(ch, "paint", BLACK, "X")
        a.bolt((0, sy * 0.062, LEVER_PIVOT[2]), 0.03, 0.02, BLACK, up=(0, sy, 0))
    for bx in (-0.38, 0.38):
        for by in (-0.11, 0.11):
            a.bolt((bx, by, 0.105), 0.02, 0.014, BLACK)
    a.rod([(0, -0.02, 0.272), (0, -1.25, 0.272)], 0.016, (0.3, 0.27, 0.25), strip="iron", name="lever_rod")
    a.iron((0.03, 0.03, 0.13), (0, -0.03, 0.31), BLACK, name="lever_crank")
    return a, {"rod_end": (0, -1.25, 0.272), "arm_pivot": LEVER_PIVOT}


def build_point_lever_arm():
    """The lever arm, origin at the pivot, standing straight up: a tapered bar with a white-painted weight and a bright grip."""
    a = Asm(14)
    bar = post(0.05, 0.034, -0.10, 1.0, d0=0.026, d1=0.02, chamfer=0.005, name="lever_bar")
    a.box(bar, "paint", BLACK, "Z")
    a.box(disc(0.16, 0.085, (0, 0, 0.46), "Y", 18, "lever_weight"), "white", WHITE, "X", "white")
    a.wrap(disc(0.06, 0.10, (0, 0, 0.46), "Y", 12, "lever_weight_boss"), "paint", BLACK)
    grip = shapes.lathe([(0.0, 0.0), (0.018, 0.0), (0.022, 0.04), (0.024, 0.11), (0.018, 0.15), (0.0, 0.16)], 8, name="lever_grip", center=(0, 0, 0.99))
    a.wrap(grip, "steel", (0.9, 0.9, 0.9))
    return a


# ---------------------------------------------------------------- build, export, review

def _centre(ob):
    """Moves a mesh so its footprint's centre is at the origin; returns the shift."""
    v = shapes.verts_of(ob)
    lo, hi = v.min(0), v.max(0)
    d = np.array([-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, 0.0])
    shapes.set_verts(ob, v + d)
    return d


def _posed(ob, at, rot=None, axis="Y", name=None):
    """A copy of a moving part at its pivot (and angle) for the review renders."""
    d = shapes.duplicate(ob, name or ob.name + "_posed")
    d.hide_render = d.hide_viewport = False
    m = Matrix.Translation(Vector(at))
    if rot:
        m = m @ Matrix.Rotation(math.radians(rot), 4, axis)
    d.matrix_world = m
    bpy.context.view_layer.update()
    return d


def run(main, made):
    from ttd import wb
    main.log("lineside furniture")
    P = {}       # id -> {"ob", "extra": [posed moving parts]}
    SIDES = {}   # id -> sidecar, as exported

    def ex(ob, asset_id, category, **kw):
        e = dict(kw.pop("extra", None) or {})
        root = asset_id[:-4] if asset_id.endswith("_arm") else asset_id[:-5] if asset_id.endswith("_leaf") else asset_id
        e.setdefault("age", AGES.get(root, 0.55))
        if root != asset_id:
            kw.setdefault("part_kind", "rotor")
        side = main.export(ob, asset_id, category, extra=e, **kw)
        SIDES[asset_id] = side
        return side

    def shots(asset_id, objs, which=("far", "near")):
        if "norender" in kit.ARGS or not main.want("props"):
            return
        for o in objs:
            o.hide_render = False
        for i, s in enumerate(which):
            path = wb.out(f"{asset_id}_{i + 1:02d}_{s}.jpg")
            if "resume" in kit.ARGS and os.path.exists(path):      # a crashed run (the GPU is shared) carries on where it stopped
                continue
            wb.gamecam(objs, path, shot=s, samples=main.SAMPLES, res=RES)
        for o in objs:
            o.hide_render = True

    def anchors_of(d, shift=None):
        out = {}
        for k, v in d.items():
            v = np.array(v, float)
            out[k] = (v + shift).tolist() if shift is not None and k != "road_axis" else v.tolist()
        return out

    # the signal
    a, anc = build_semaphore()
    ob = a.done("prop_rail_signal_semaphore_a")
    arm = build_semaphore_arm().done("prop_rail_signal_semaphore_a_arm", ground=False)
    ex(arm, "prop_rail_signal_semaphore_a_arm", "prop", ground=False, notes="Moving part of prop_rail_signal_semaphore_a: the arm with its spectacle, origin at the pivot, horizontal (danger).")
    ex(ob, "prop_rail_signal_semaphore_a", "prop", ground=False, anchors=anchors_of(anc),
                parts=[{"mesh": "prop_rail_signal_semaphore_a_arm", "kind": "rotor", "at": list(SIG_PIVOT), "axis": [0, 1, 0], "rest_deg": 0.0, "clear_deg": -50.0}],
                extra={"height": SIG_H + 0.56, "origin": "post base (not the footprint centre: the ladder leans back to +Y)"},
                notes="Lower-quadrant home signal. Origin at the post's base. Front (-Y) faces the approaching train; the arm points to -X; it stands on the left of its track. "
                      "The arm drops to clear: rotate the arm part by clear_deg about +Y at the pivot; the green glass then stands before the lamp (anchor light_lamp).")
    P["prop_rail_signal_semaphore_a"] = {"ob": ob, "extra": [(arm, SIG_PIVOT, 0.0, "Y")]}
    # the buffer stop
    a, anc = build_buffer_stop()
    ob = a.done("prop_rail_buffer_stop")
    ex(ob, "prop_rail_buffer_stop", "prop", ground=True, anchors=anchors_of(anc), extra={"length": 2.8, "stands_on": "track: origin on the centre line, z = 0 at the terrain surface"},
                notes="Rail-built buffer stop over the last 2.8 m of a track: the beam toward -Y, where the train comes from. Its frame stands outside the running rails (x = +-1.02), "
                      "so the plain panel under it can run through to y = +1.4.")
    P["prop_rail_buffer_stop"] = {"ob": ob, "extra": []}
    # the water crane
    a, anc = build_water_crane()
    ob = a.done("prop_rail_water_crane")
    ex(ob, "prop_rail_water_crane", "prop", ground=False, anchors=anchors_of(anc), extra={"height": 3.8, "origin": "column base (not the footprint centre: the arm reaches 2.4 m to +X)"},
                notes="Water column. Origin at the column's base. The arm is parked along +X, parallel to the track; the track is on the -Y side, its centre line about 2.6 m away.")
    P["prop_rail_water_crane"] = {"ob": ob, "extra": []}
    # the telegraph pole
    a, anc = build_telegraph_pole()
    ob = a.done("prop_rail_telegraph_pole")
    ex(ob, "prop_rail_telegraph_pole", "prop", ground=True, anchors=anchors_of(anc), extra={"height": 7.46},
                notes="Telegraph pole, no wires: anchors wire_0..7 are the insulator tops (upper arm 0..3, lower arm 4..7, -X to +X). The cross-arms are on the -Y face and run along X: "
                      "turn the pole so X is square to the line of poles.")
    P["prop_rail_telegraph_pole"] = {"ob": ob, "extra": []}
    # the fence
    a, anc = build_fence()
    ob = a.done("prop_rail_fence_8m")
    V = shapes.verts_of(ob)
    col = kit.get_colour(ob)
    for xe in (-4.0, 4.0):                # the wire ends carry the same colour at both ends, so segments meet without a step
        m = np.abs(V[:, 0] - xe) < 1e-3
        col[m, :3] = col[np.abs(np.abs(V[:, 0]) - 4.0) < 1e-3, :3].mean(0)
    kit.set_colour(ob, col)
    ex(ob, "prop_rail_fence_8m", "prop", ground=True, extra={"length": 8.0, "tiles_along": "X", "post_xs": [-3.0, -1.0, 1.0, 3.0], "wire_zs": list(FENCE_WIRES), "height": 1.37},
                notes="Post-and-wire lineside fence, 8 m along X (x = -4 to 4), tiles end to end. The wires are on the -Y face of the posts: that side faces the railway.")
    P["prop_rail_fence_8m"] = {"ob": ob, "extra": []}
    for asset_id, fn, note in (("prop_rail_milepost", build_milepost, "Milepost, blank faces angled to both directions of the line. Front (-Y) faces the track."),
                               ("prop_rail_gradient_post", build_gradient_post, "Gradient post, blank arms. Front (-Y) faces the track; the arms run along the line (X).")):
        a, anc = fn()
        ob = a.done(asset_id)
        _centre(ob)
        ex(ob, asset_id, "prop", ground=True, notes=note)
        P[asset_id] = {"ob": ob, "extra": []}
    # the hut
    a, anc = build_hut()
    ob = a.done("prop_rail_hut")
    shift = _centre(ob)
    ex(ob, "prop_rail_hut", "prop", ground=True, footprint_tiles=[1, 1], anchors=anchors_of(anc, shift), extra={"height": 3.9},
                notes="Platelayers' hut of old sleepers, 4.0 x 3.1 m over the roof and chimney. Door and window on the front (-Y), which faces the track. Brick chimney on +X.")
    P["prop_rail_hut"] = {"ob": ob, "extra": []}
    # the level crossing
    a, anc = build_crossing_deck()
    ob = a.done("prop_rail_crossing_deck")
    ex(ob, "prop_rail_crossing_deck", "prop", ground=True, anchors={k: v for k, v in anchors_of(anc).items() if k != "road_axis"},
                extra={"road_along": "X", "road_length": 8.0, "road_width": 2 * DECK_Y, "deck_top": round(DECK_TOP, 3), "flangeway": 0.07, "stands_on": "a plain track panel: origin on the track centre line"},
                notes="Timber level-crossing deck for one track. The road runs along X from x = -4 to 4 and is 6 m wide (y = -3 to 3); the track runs along Y under it. Lay it over plain panels: "
                      "the baulks stand between and outside the rails, flush with the rail top; the stone ramps (ballast material) cover the shoulders and fall to the road at x = +-4.")
    P["prop_rail_crossing_deck"] = {"ob": ob, "extra": []}
    a, anc = build_gate_post()
    ob = a.done("prop_rail_crossing_gate")
    gshift = _centre(ob)                     # the hinge pins put the footprint's centre 4 cm off the post's
    hinge = [GATE_HINGE[0] + float(gshift[0]), GATE_HINGE[1] + float(gshift[1]), 0.0]
    leaf = build_gate_leaf().done("prop_rail_crossing_gate_leaf", ground=False)
    ex(leaf, "prop_rail_crossing_gate_leaf", "prop", ground=False, extra={"leaf_length": GATE_L},
                notes="Moving part of prop_rail_crossing_gate: the gate leaf, origin on the hinge axis at ground level, lying along +X.")
    ex(ob, "prop_rail_crossing_gate", "prop", ground=True, anchors={"hinge": hinge},
                parts=[{"mesh": "prop_rail_crossing_gate_leaf", "kind": "rotor", "at": [round(v, 4) for v in hinge], "axis": [0, 0, 1], "rest_deg": 0.0, "swing_deg": [-90.0, 90.0]}],
                extra={"leaf_length": GATE_L, "height": 1.81},
                notes="Level-crossing gate: the post is this mesh, the leaf its moving part. At rest the leaf lies along +X from the hinge (3 m): two gates close a 6 m road, four a crossing. "
                      "The red disc faces -Y.")
    P["prop_rail_crossing_gate"] = {"ob": ob, "extra": [(leaf, tuple(hinge), 0.0, "Z")]}
    # the point lever
    a, anc = build_point_lever()
    ob = a.done("prop_rail_point_lever")
    arm = build_point_lever_arm().done("prop_rail_point_lever_arm", ground=False)
    ex(arm, "prop_rail_point_lever_arm", "prop", ground=False, notes="Moving part of prop_rail_point_lever: the lever arm, origin at the pivot, standing straight up.")
    ex(ob, "prop_rail_point_lever", "prop", ground=False, anchors=anchors_of(anc), extra={"origin": "centre of the lever's base (not the footprint centre: the rod reaches 1.25 m to -Y)"},
                parts=[{"mesh": "prop_rail_point_lever_arm", "kind": "rotor", "at": list(LEVER_PIVOT), "axis": [0, 1, 0], "rest_deg": -38.0, "thrown_deg": 38.0}],
                notes="Ground lever for hand points. Front (-Y) faces the track: its rod reaches 1.25 m toward it and meets the blades' drive rod (track_point_blades.drive_rod_end) when the lever "
                      "stands 2.87 m from the track centre line, level with the toe + 0.03 m. The arm swings parallel to the track between rest_deg and thrown_deg about +Y.")
    P["prop_rail_point_lever"] = {"ob": ob, "extra": [(arm, LEVER_PIVOT, -38.0, "Y")]}

    for asset_id, d in P.items():
        d["ob"].hide_render = True
        for e in d["extra"]:
            e[0].hide_render = True
    small = ("prop_rail_milepost", "prop_rail_gradient_post", "prop_rail_point_lever")
    tall = ("prop_rail_signal_semaphore_a", "prop_rail_telegraph_pole")
    for asset_id, d in P.items():
        posed = [_posed(o, at, rot, ax) for o, at, rot, ax in d["extra"]]
        which = ("far", "near", "macro") if asset_id in small else ("far", "mid") if asset_id in tall else ("far", "near")
        shots(asset_id, [d["ob"]] + posed, which)
        if asset_id in tall and "norender" not in kit.ARGS and main.want("props"):      # the top of a tall thing, close
            objs = [d["ob"]] + posed
            for o in objs:
                o.hide_render = False
            top = 5.7 if "signal" in asset_id else 6.8
            if not ("resume" in kit.ARGS and os.path.exists(wb.out(f"{asset_id}_03_top.jpg"))):
                wb.gamecam(objs, wb.out(f"{asset_id}_03_top.jpg"), shot=(13.0, 85.0, 2.8, 14.0), target=(0, 0, top), figure=False, samples=main.SAMPLES, res=RES)
            for o in objs:
                o.hide_render = True
        for o in posed:
            shapes.remove(o)
    made["_props"] = P
    if "setshot" in kit.ARGS:
        set_shot(main, P, SIDES)
    if "sheets" in main.ONLY:
        from lib import rig
        d = P["prop_rail_signal_semaphore_a"]
        objs = [d["ob"]] + [_posed(o, at, rot, ax) for o, at, rot, ax in d["extra"]]
        for o in objs:
            o.hide_render = o.hide_viewport = False
        try:
            rig.critique_sheet(objs, wb.out("sheet", "prop_rail_signal_semaphore_a_sheet.png"), "SEMAPHORE SIGNAL", rubric=rig.RUBRICS["prop"], fast=main.FAST)
        except Exception as e:  # noqa: BLE001
            main.log(f"critique sheet failed: {e!r}")
        for o in objs:
            o.hide_render = True
    if main.want("family"):
        family(main, made, P)


def set_shot(main, P, sides):
    """--setshot: the lineside furniture in one row, as just exported, on the photographic ground with the neutral look: clean, then under
    the weathering preview (the engine's shared layer as Blender shows it) at each prop's suggested age."""
    from ttd import wb
    from weather import preview
    objs, meta = [], []

    def put(asset_id, at, rz=0.0):
        d = P[asset_id]
        M = Matrix.Translation(Vector(at)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        o = shapes.duplicate(d["ob"], f"set_{len(objs)}")
        o.hide_render = o.hide_viewport = False
        o.matrix_world = M
        objs.append(o)
        meta.append((o, asset_id))
        for part, piv, rot, ax in d["extra"]:
            e = shapes.duplicate(part, f"set_{len(objs)}")
            e.hide_render = e.hide_viewport = False
            e.matrix_world = M @ Matrix.Translation(Vector(piv)) @ Matrix.Rotation(math.radians(rot), 4, ax)
            objs.append(e)
            meta.append((e, part.name))

    put("prop_rail_fence_8m", (2.0, 4.2, 0))
    put("prop_rail_fence_8m", (10.0, 4.2, 0))
    put("prop_rail_fence_8m", (18.0, 4.2, 0))
    put("prop_rail_telegraph_pole", (-1.2, 2.6, 0))
    put("prop_rail_signal_semaphore_a", (1.6, 0.4, 0))
    put("prop_rail_milepost", (4.0, -0.6, 0))
    put("prop_rail_gradient_post", (5.6, -0.4, 0))
    put("prop_rail_point_lever", (7.6, -0.2, 0))
    put("prop_rail_hut", (11.4, 1.4, 0))
    put("prop_rail_water_crane", (15.2, 0.2, 0))
    put("prop_rail_crossing_gate", (18.6, -0.6, 0))
    put("prop_rail_buffer_stop", (20.6, 1.8, 0), -20)
    bpy.context.view_layer.update()
    fig = main.figure((8.9, -1.2, 0), 200)
    ground = main.photo_ground()
    everything = objs + [fig, ground]
    kw = dict(figure=False, ground=False, samples=main.SAMPLES, look="None")
    wide = dict(shot=(80.0, 135.0, 2.0, 30.0), target=(10.5, 1.0, 1.6))
    wb.gamecam(everything, wb.out("props_1_clean.jpg"), **wide, **kw)
    for o, aid in meta:
        side = sides.get(aid) or {}
        mask = os.path.join(wb.export_dir(), "prop", side["wmask"]["file"]) if side.get("wmask") else None
        try:
            preview.apply(o, age=float(side.get("age", 0.55)), damp=0.35, soot=0.5, seed=len(aid), category="prop", mask=mask, anchors=side.get("anchors"))
        except Exception as e:  # noqa: BLE001
            main.log(f"weathering preview failed on {aid}: {e!r}")
    wb.gamecam(everything, wb.out("props_2_weathered.jpg"), **wide, **kw)
    wb.gamecam(everything, wb.out("props_3_near_weathered.jpg"), shot=(26.0, 85.0, 2.8, 22.0), target=(4.2, 0.2, 1.5), **kw)
    for o in objs + [fig, ground]:
        shapes.remove(o)


def family(main, made, P):
    """Everything the track area made, together on grass from the game camera."""
    main.log("family shot")
    for k, v in made.items():
        if k != "_props":
            main.hide(v[0])
    objs = []

    def put(ob, at=(0, 0, 0), rz=0.0, mirror=False):
        d = shapes.duplicate(ob, f"fam_{len(objs)}")
        d.hide_render = d.hide_viewport = False
        if mirror:
            v = shapes.verts_of(d)
            v[:, 0] *= -1
            shapes.set_verts(d, v)
        d.matrix_world = Matrix.Translation(Vector(at)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        objs.append(d)
        return d

    def prop(asset_id, at, rz=0.0):
        d = P[asset_id]
        m = Matrix.Translation(Vector(at)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        put(d["ob"], at, rz)
        for o, piv, rot, ax in d["extra"]:
            e = shapes.duplicate(o, f"fam_{len(objs)}")
            e.hide_render = e.hide_viewport = False
            e.matrix_world = m @ Matrix.Translation(Vector(piv)) @ Matrix.Rotation(math.radians(rot), 4, ax)
            objs.append(e)

    # the main line: 26 m, a turnout's dressing near the front, a level crossing further on, a buffer stop on a short siding piece
    order = ["a", "b", "c", "a", "b", "8m", "a", "b", "c"]
    y = 0.0
    for k in order:
        put(made[k][0], (0, y, 0))
        y += made[k][1]
    put(made["check"][0], (0, 6.0, 0))
    # a second, short track beside it with the blades, the crossing and the buffer stop
    sx = 6.2
    for i in range(4):
        put(made["bed"][0], (sx, 2.0 * i, 0))
        put(made["rail_bare"][0], (sx, 2.0 * i, 0))
        put(made["rail_bare"][0], (sx, 2.0 * i, 0), mirror=True)
    for i in range(12):
        yy = plain.SPACING * (i + 0.5)
        put(made["sleeper_long" if 0.9 < yy < 3.8 else "sleeper"][0], (sx + (0.35 if 0.9 < yy < 3.8 else 0), yy, 0))
    put(made["blades"][0], (sx, 2 / 3, 0))
    prop("prop_rail_point_lever", (sx + 2.87, 2 / 3 + 0.03, 0), -90)
    put(made["platform"][0], (sx, 8.0, 0))
    put(made["deck"][0], (sx, 10.0, 0))
    put(made["a"][0], (sx, 12.0, 0))
    prop("prop_rail_buffer_stop", (sx, 12.6, 0), 0)
    put(made["frog"][0], (sx + 4.6, 9.0, 0))
    for yy in (8.0, 8.667, 9.333, 10.0):
        put(made["sleeper_long"][0], (sx + 4.6, yy, 0))
    # along the main line
    prop("prop_rail_signal_semaphore_a", (-3.2, 2.2, 0), 0)
    prop("prop_rail_telegraph_pole", (-4.9, 9.5, 0), 0)
    prop("prop_rail_telegraph_pole", (-4.9, 26.5, 0), 0)
    for i in range(3):
        prop("prop_rail_fence_8m", (-6.0, 4.0 + 8.0 * i, 0), 90)
    prop("prop_rail_milepost", (-3.0, 6.0, 0), 90)
    prop("prop_rail_gradient_post", (-3.0, 11.8, 0), 90)
    prop("prop_rail_water_crane", (2.9, 16.5, 0), -90)
    prop("prop_rail_hut", (-4.4, 14.6, 0), 90)
    prop("prop_rail_crossing_deck", (0, 21.0, 0), 0)
    for gx in (-2.75, 2.75):
        prop("prop_rail_crossing_gate", (gx, 21.0 - 3.25, 0), 90)
        prop("prop_rail_crossing_gate", (gx, 21.0 + 3.25, 0), -90)
    fig = main.figure((3.0, 5.0, 0), 200)
    all_ = objs + [fig]
    m = main.rotate_all(all_, 60.0, (2.5, 12, 0))
    c = m @ Vector((2.5, 12.0, 0.5))
    big = (2560, 1440)
    main.shoot(all_, "track_family.jpg", (120.0, 135.0, 2.0, 38.0), c, res=big)
    main.shoot(all_, "track_family_b.jpg", (75.0, 135.0, 2.0, 34.0), m @ Vector((1.0, 7.0, 0.8)), res=big)
    for o in all_:
        shapes.remove(o)
