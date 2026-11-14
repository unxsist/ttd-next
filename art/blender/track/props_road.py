"""Street furniture of the decades (docs/art/asset-contract.md, "Roads", "Street furniture"): category prop, origin on the
ground at the foot, the side that faces the road toward -Y.

  tools/buildpc/bl.sh track art/blender/track/props_road.py --only=export,review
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
from lib import compat, img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

tex = kit.tex
ARGS = kit.ARGS
SAMPLES = int(ARGS.get("samples", 48))

PAINT = "m_paint_iron_road"          # painted cast iron and steel: weathers as iron (paint over rust)
CONC = "m_stone_concrete_road"       # precast concrete: weathers as ashlar
GALV = "m_galv_road"                 # galvanised steel: matte class
TIMBER = "m_timber_road"             # creosoted pole: timber class
GLASS = "glass_road"
GLASS_CLEAR = "glass_clear"
RUBBER = "nosnow_dark_road"
EMIT = {"emit_lamp": (1.0, 0.78, 0.45), "emit_lamp_gas": (1.0, 0.72, 0.36), "emit_lamp_sodium": (1.0, 0.55, 0.12), "emit_lamp_led": (0.92, 0.95, 1.0),
        "emit_red": (1.0, 0.06, 0.03), "emit_amber": (1.0, 0.5, 0.02), "emit_green": (0.1, 1.0, 0.55), "emit_beacon": (1.0, 0.55, 0.05),
        "emit_display": (0.85, 0.9, 0.95), "emit_lamp_warm": (1.0, 0.82, 0.6)}
SETS = {PAINT: ("road_paintbase", 1.0), CONC: ("guideway_concrete", 2.4), GALV: ("road_galv", 1.0), TIMBER: ("road_timber", 2.0)}

GREEN = (0.05, 0.11, 0.07)
BLACK = (0.05, 0.05, 0.055)
GREY = (0.34, 0.35, 0.35)
WHITE = (0.86, 0.85, 0.82)
CREAM = (0.78, 0.74, 0.62)
RED = (0.55, 0.05, 0.04)


def log(msg):
    print("RP:", msg)
    sys.stdout.flush()


def textures():
    w = kit.WORK
    if "retex" not in ARGS and all(os.path.exists(os.path.join(w, f"{n}_bc.png")) for n in ("road_paintbase", "road_galv", "road_timber")):
        return
    galv = img.load(os.path.join(lib.ROOT, "art/2d/track/steel_galv/steel_galv.png"))[..., :3].astype(np.float32)
    a, nrm, r, h, _ = tex.process_swatch(galv, 1.0, 1024, normal=0.3, rough=(0.5, -0.06, 0.03), delight_radius=0.3)
    lin = img.to_lin(np.clip(a, 0, 1))
    for name, k, metal, rough in (("road_galv", 1.5, 0.6, r), ("road_paintbase", 1.9, 0.0, np.clip(r * 0.9 + 0.05, 0, 1))):
        y = img.luma(lin)[..., None]
        base = np.clip((y + (lin - y) * 0.2) * k, 0.0, 1.0)
        for suffix, arr in (("bc", img.to_srgb(base)), ("n", nrm), ("orm", np.stack([kit._cavity_ao(h, 0.6, 0.75), rough, np.full_like(rough, metal)], -1))):
            img.save(os.path.join(w, f"{name}_{suffix}.png"), arr)
    m = kit.lib_maps("timber_weathered")
    fit = lambda q: tex.resize_periodic(q, 1024, 1024)  # noqa: E731
    for suffix, key in (("bc", "albedo"), ("n", "normal"), ("orm", "orm")):
        img.save(os.path.join(w, f"road_timber_{suffix}.png"), fit(m[key]))


def materials():
    textures()
    for slot, (name, _) in SETS.items():
        kit._material(slot, name, 0.6)
    kit._plain(GLASS, (0.55, 0.58, 0.56), 0.05)
    kit._plain(GLASS_CLEAR, (0.7, 0.75, 0.76), 0.03, alpha=0.28)
    kit._plain(RUBBER, (0.03, 0.03, 0.03), 0.6)
    for k, c in EMIT.items():
        kit._plain(k, c, 0.3, emit=3.0)


# ---------------------------------------------------------------- building blocks

class Asm:
    def __init__(self):
        self.parts = []
        self.anchors = {}

    def add(self, ob, slot, tint=(1, 1, 1), uv=True):
        if uv and slot in SETS:
            box_uv(ob, SETS[slot][1])
        elif not ob.data.uv_layers:
            compat.set_uv_data(ob, np.zeros((len(ob.data.loops), 2)))
        shapes.set_material(ob, slot)
        kit.tint(ob, tint)
        self.parts.append(ob)
        return ob

    def box(self, size, at, slot, tint=(1, 1, 1), ch=0.006, rot=None):
        return self.add(kit.block(size, at, chamfer=ch, rot=rot), slot, tint)

    def lathe(self, prof, at, slot, tint=(1, 1, 1), segs=16, rot=None):
        ob = shapes.lathe(prof, segs, name="lathe", close_bottom=True)
        m = Matrix.Translation(Vector(at))
        if rot is not None:
            from mathutils import Euler
            m = m @ Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
        ob.matrix_world = m
        shapes.apply_transform(ob)
        return self.add(ob, slot, tint)

    def tube(self, path, r, slot, tint=(1, 1, 1), sides=10, caps=True):
        ob = shapes.sweep(shapes.circle_section(r, sides), [tuple(p) for p in path], cap_start=caps, cap_end=caps, name="tube")
        shapes.smooth_shade(ob, 50.0)
        return self.add(ob, slot, tint)

    def finish(self, name):
        ob = kit.finish(self.parts, name, ao=True, samples=24, strength=0.85, floor=0.45, ground=True)
        return ob


def box_uv(ob, period):
    P, N, _ = kit._loop_data(ob)
    dom = np.argmax(np.abs(N), 1)
    uv = np.zeros((len(P), 2))
    for dax in range(3):
        m = dom == dax
        a1, a2 = [i for i in range(3) if i != dax]
        uv[m, 0] = P[m, a1] / period
        uv[m, 1] = P[m, a2] / period
    compat.set_uv_data(ob, uv)


def arc(p0, p1, bulge, n=10):
    """Points from p0 to p1 bowed upward by `bulge` (a swan neck or a bracket)."""
    p0, p1 = np.array(p0, float), np.array(p1, float)
    out = []
    for i in range(n + 1):
        t = i / n
        q = p0 * (1 - t) + p1 * t
        q[2] += bulge * math.sin(t * math.pi) * (1 - t * 0.4)
        out.append(tuple(q))
    return out


# ---------------------------------------------------------------- the lamps

def lamp_gas():
    A = Asm()
    A.lathe([(0.17, -0.08), (0.17, 0.0), (0.16, 0.12), (0.13, 0.16), (0.13, 0.42), (0.11, 0.48), (0.085, 0.55), (0.0, 0.55)], (0, 0, 0), PAINT, GREEN, 12)
    A.lathe([(0.075, 0.5), (0.068, 1.6), (0.055, 2.7), (0.0, 2.7)], (0, 0, 0), PAINT, GREEN, 12)
    for z in (0.62, 1.6, 2.62):
        A.lathe([(0.0, z - 0.03), (0.088, z - 0.03), (0.095, z), (0.088, z + 0.03), (0.0, z + 0.03)], (0, 0, 0), PAINT, GREEN, 12)
    A.box((0.62, 0.04, 0.04), (0, 0, 2.66), PAINT, GREEN)                       # the ladder bar
    for sx in (-1, 1):
        A.lathe([(0.0, -0.02), (0.022, -0.02), (0.022, 0.0), (0.0, 0.0)], (sx * 0.31, 0, 2.66), PAINT, GREEN, 8)
    A.lathe([(0.0, 2.70), (0.07, 2.70), (0.05, 2.80), (0.0, 2.80)], (0, 0, 0), PAINT, GREEN, 8)
    # the lantern: four tapering panes in a frame, a pyramid cap and a finial
    zb, zt = 2.82, 3.28
    A.lathe([(0.0, zb - 0.02), (0.13, zb - 0.02), (0.13, zb + 0.02), (0.0, zb + 0.02)], (0, 0, 0), PAINT, GREEN, 4, rot=(0, 0, 45))
    A.lathe([(0.0, zb), (0.12, zb + 0.02), (0.20, zt), (0.0, zt)], (0, 0, 0), GLASS, (1, 1, 1), 4, rot=(0, 0, 45))
    for k in range(4):
        a = math.radians(45 + 90 * k)
        A.tube([(0.12 * math.cos(a), 0.12 * math.sin(a), zb + 0.02), (0.205 * math.cos(a), 0.205 * math.sin(a), zt)], 0.009, PAINT, GREEN, 6)
    A.lathe([(0.0, zt - 0.02), (0.235, zt - 0.02), (0.235, zt + 0.02), (0.06, zt + 0.22), (0.03, zt + 0.25), (0.0, zt + 0.25)], (0, 0, 0), PAINT, GREEN, 4, rot=(0, 0, 45))
    A.lathe([(0.0, zt + 0.25), (0.03, zt + 0.27), (0.012, zt + 0.36), (0.0, zt + 0.38)], (0, 0, 0), PAINT, GREEN, 8)
    A.lathe([(0.0, zb + 0.10), (0.03, zb + 0.14), (0.02, zb + 0.22), (0.0, zb + 0.22)], (0, 0, 0), "emit_lamp_gas", (1, 1, 1), 8)
    A.anchors["light"] = [0.0, 0.0, zb + 0.17]
    return A, dict(era_from=1850, era_to=1935, height=round(zt + 0.38, 2), notes="Cast-iron gas lamp: fluted column, ladder bar, four-pane lantern.")


def lamp_1930():
    A = Asm()
    A.box((0.30, 0.24, 0.9), (0, 0, 0.40), PAINT, GREEN, ch=0.02)                  # the base with its door
    A.box((0.16, 0.02, 0.5), (0, -0.125, 0.45), PAINT, GREEN, ch=0.004)
    A.lathe([(0.10, 0.84), (0.085, 1.2), (0.065, 5.2), (0.0, 5.2)], (0, 0, 0), PAINT, GREEN, 12)
    neck = arc((0, 0, 5.15), (0, -1.15, 5.65), 0.35, 12)
    A.tube(neck, 0.042, PAINT, GREEN, 10)
    # the lantern: a cast hood over an open glass bowl
    hx, hy, hz = 0.0, -1.2, 5.62
    A.lathe([(0.0, 0.0), (0.05, 0.0), (0.22, -0.10), (0.24, -0.14), (0.0, -0.14)], (hx, hy, hz), PAINT, GREEN, 16)
    A.lathe([(0.0, -0.36), (0.12, -0.33), (0.2, -0.22), (0.22, -0.14), (0.0, -0.14)], (hx, hy, hz), GLASS, (1, 1, 1), 16)
    A.lathe([(0.0, -0.28), (0.05, -0.25), (0.04, -0.18), (0.0, -0.18)], (hx, hy, hz), "emit_lamp", (1, 1, 1), 8)
    A.anchors["light"] = [hx, hy, hz - 0.24]
    return A, dict(era_from=1925, era_to=1960, height=5.9, notes="Steel lamp post with a swan neck and an open glass bowl, tungsten lamp; the lamp hangs over the road at -Y.")


def lamp_1960():
    A = Asm()
    n = 16
    zs = np.linspace(-0.3, 7.6, 17)
    rings = []
    for z in zs:
        w = 0.22 - 0.09 * (max(z, 0) / 7.6)
        rings.append([(w / 2 * math.cos(math.radians(45 + 90 * k + d)) * 1.41, w / 2 * math.sin(math.radians(45 + 90 * k + d)) * 1.41, z) for k in range(4) for d in (-30, 30)])
    col = kit.loft(rings, "column")
    A.add(col, CONC, (0.92, 0.91, 0.88))
    A.box((0.24, 0.06, 0.5), (0, -0.12, 1.0), PAINT, GREY, ch=0.005)              # the service door
    br = arc((0, 0, 7.45), (0, -1.6, 7.95), 0.25, 10)
    A.tube(br, 0.055, CONC, (0.9, 0.9, 0.88), 8)
    # the lantern: a long canopy with a dished glass bowl beneath, low-pressure sodium
    A.box((0.30, 0.95, 0.12), (0, -1.95, 7.96), PAINT, GREY, ch=0.03)
    A.box((0.24, 0.85, 0.07), (0, -1.95, 7.87), GLASS, (1, 1, 1), ch=0.025)
    A.box((0.06, 0.6, 0.03), (0, -1.95, 7.86), "emit_lamp_sodium", (1, 1, 1), ch=0.01)
    A.anchors["light"] = [0.0, -1.95, 7.84]
    return A, dict(era_from=1955, era_to=1995, height=8.05, notes="Precast concrete lamp column with a concrete bracket and a long sodium lantern over the road at -Y.")


def lamp_led():
    A = Asm()
    A.lathe([(0.11, -0.15), (0.11, 0.25), (0.085, 0.3), (0.07, 4.0), (0.05, 7.8), (0.0, 7.8)], (0, 0, 0), GALV, (0.92, 0.92, 0.93), 16)
    A.lathe([(0.0, -0.05), (0.2, -0.05), (0.2, 0.02), (0.0, 0.02)], (0, 0, 0), GALV, (0.7, 0.7, 0.7), 8)
    A.tube([(0, 0.0, 7.7), (0, -0.4, 7.85), (0, -1.4, 7.95)], 0.035, GALV, (0.9, 0.9, 0.92), 10)
    A.box((0.24, 0.62, 0.07), (0, -1.65, 7.96), PAINT, (0.3, 0.31, 0.32), ch=0.025, rot=(5, 0, 0))
    A.box((0.18, 0.46, 0.012), (0, -1.66, 7.92), "emit_lamp_led", (1, 1, 1), ch=0.004, rot=(5, 0, 0))
    A.anchors["light"] = [0.0, -1.66, 7.9]
    return A, dict(era_from=2000, era_to=2050, height=8.0, notes="Slim galvanised steel column with a flat LED head over the road at -Y.")


def pole_power():
    A = Asm()
    A.lathe([(0.15, -1.0), (0.14, 0.0), (0.12, 4.0), (0.10, 8.4), (0.07, 8.6), (0.0, 8.6)], (0, 0, 0), TIMBER, (0.62, 0.55, 0.48), 12)
    A.box((1.9, 0.11, 0.11), (0, 0, 8.05), TIMBER, (0.7, 0.62, 0.55), ch=0.012)
    for sx in (-1, 1):
        A.tube([(0, 0.06, 7.55), (sx * 0.65, 0.06, 8.0)], 0.018, GALV, (0.6, 0.55, 0.5), 6)
    xs = (-0.85, -0.3, 0.3, 0.85)
    for i, x in enumerate(xs):
        A.tube([(x, 0, 8.1), (x, 0, 8.2)], 0.012, GALV, (0.6, 0.58, 0.55), 6, caps=False)
        A.lathe([(0.0, 0.0), (0.045, 0.0), (0.05, 0.04), (0.035, 0.06), (0.045, 0.09), (0.03, 0.12), (0.0, 0.12)], (x, 0, 8.18), GLASS, (0.5, 0.3, 0.2), 10)
        A.anchors[f"wire_{i}"] = [x, 0.0, 8.31]
    A.anchors["service"] = [0.0, -0.15, 7.2]
    return A, dict(era_from=1920, era_to=1980, height=8.7, notes="Creosoted wooden pole carrying a low-voltage line on four porcelain insulators; wires run along X between anchors wire_0..3.")


def bollard():
    A = Asm()
    A.lathe([(0.12, -0.12), (0.12, 0.0), (0.10, 0.06), (0.085, 0.12), (0.085, 0.7), (0.095, 0.74), (0.09, 0.8), (0.06, 0.88), (0.0, 0.9)], (0, 0, 0), PAINT, BLACK, 14)
    A.lathe([(0.0, 0.70), (0.091, 0.70), (0.091, 0.78), (0.0, 0.78)], (0, 0, 0), PAINT, WHITE, 14)
    return A, dict(era_from=1925, era_to=2050, height=0.9, notes="Cast-iron bollard, black with a white band.")


def beacon():
    A = Asm()
    A.lathe([(0.1, -0.1), (0.1, 0.05), (0.06, 0.1), (0.0, 0.1)], (0, 0, 0), PAINT, BLACK, 12)
    for k in range(10):
        z0 = 0.1 + k * 0.22
        A.lathe([(0.0, z0), (0.045, z0), (0.045, z0 + 0.22), (0.0, z0 + 0.22)], (0, 0, 0), PAINT, BLACK if k % 2 == 0 else WHITE, 10)
    A.lathe([(0.0, 2.3), (0.06, 2.3), (0.06, 2.34), (0.0, 2.34)], (0, 0, 0), PAINT, BLACK, 10)
    A.lathe([(0.0, 2.34)] + [(0.16 * math.sin(math.radians(a)), 2.5 - 0.16 * math.cos(math.radians(a))) for a in range(20, 181, 20)], (0, 0, 0), "emit_beacon", (1, 1, 1), 16)
    A.anchors["light"] = [0.0, 0.0, 2.5]
    return A, dict(era_from=1934, era_to=2050, height=2.66, notes="The flashing amber globe of a zebra crossing on a black-and-white post (emit_beacon flashes about once a second).")


def traffic_light():
    A = Asm()
    A.lathe([(0.075, -0.2), (0.07, 0.0), (0.06, 3.3), (0.0, 3.3)], (0, 0, 0), PAINT, GREY, 12)
    A.lathe([(0.0, 0.0), (0.08, 0.0), (0.08, 0.35), (0.0, 0.35)], (0, 0, 0), PAINT, BLACK, 12)
    hz = 2.6
    A.box((0.30, 0.24, 0.96), (0, -0.18, hz), PAINT, BLACK, ch=0.03)
    A.box((0.50, 0.02, 1.14), (0, -0.05, hz), PAINT, BLACK, ch=0.01)                  # the backboard, its white border
    A.box((0.52, 0.015, 1.16), (0, -0.04, hz), PAINT, WHITE, ch=0.005)
    for k, slot in enumerate(("emit_red", "emit_amber", "emit_green")):
        z = hz + 0.30 - 0.30 * k
        A.lathe([(0.0, 0.0), (0.105, 0.0), (0.105, 0.012), (0.0, 0.025)], (0, -0.30, z), slot, (1, 1, 1), 16, rot=(90, 0, 0))
        A.lathe([(0.115, 0.0), (0.12, 0.0), (0.12, 0.14), (0.115, 0.14)], (0, -0.30, z), PAINT, BLACK, 12, rot=(90, 0, 0))
    A.box((0.24, 0.14, 0.5), (0, -0.04, 1.1), PAINT, GREY, ch=0.02)                    # the push-button box
    A.anchors.update({"light_red": [0, -0.33, hz + 0.3], "light_amber": [0, -0.33, hz], "light_green": [0, -0.33, hz - 0.3]})
    return A, dict(era_from=1960, era_to=2050, height=3.3, notes="Three-aspect traffic signal on a post, facing -Y; lamps emit_red, emit_amber, emit_green, dark unless lit.")


def bus_stop_1930():
    A = Asm()
    A.lathe([(0.04, -0.4), (0.04, 2.5), (0.0, 2.52)], (0, 0, 0), PAINT, GREEN, 10)
    A.box((0.44, 0.02, 0.34), (0.0, -0.05, 2.25), PAINT, CREAM, ch=0.012)              # the flag: a blank enamel plate, no lettering
    A.box((0.46, 0.012, 0.36), (0.0, -0.04, 2.25), PAINT, RED, ch=0.004)
    A.box((0.3, 0.02, 0.14), (0.0, -0.05, 1.85), PAINT, CREAM, ch=0.008)               # the timetable frame
    return A, dict(era_from=1925, era_to=1960, height=2.52, notes="Bus stop of the 1930s: a green post with a blank enamel flag (no lettering) and a timetable frame.")


def bus_stop_1960():
    A = Asm()
    A.box((3.2, 1.5, 0.12), (0, 0.15, 0.0), CONC, (0.85, 0.85, 0.82), ch=0.01)
    for x in (-1.5, 1.5):
        for y in (0.75, -0.45):
            A.box((0.07, 0.07, 2.3), (x, y, 1.18), PAINT, (0.3, 0.32, 0.3), ch=0.006)
    A.box((3.3, 1.55, 0.08), (0, 0.15, 2.36), CONC, (0.8, 0.8, 0.78), ch=0.01)          # a precast roof slab
    A.box((3.0, 0.03, 1.6), (0, 0.76, 1.1), GLASS, (1, 1, 1), ch=0.004)
    A.box((3.0, 0.08, 0.08), (0, 0.76, 0.3), PAINT, (0.3, 0.32, 0.3))
    A.box((3.0, 0.08, 0.08), (0, 0.76, 1.92), PAINT, (0.3, 0.32, 0.3))
    for x in (-1.5, 1.5):
        A.box((0.03, 1.1, 1.6), (x, 0.2, 1.1), GLASS, (1, 1, 1), ch=0.004)
    A.box((2.2, 0.35, 0.05), (0, 0.55, 0.5), TIMBER, (0.75, 0.68, 0.58), ch=0.008)
    A.box((0.05, 0.3, 0.42), (-0.9, 0.55, 0.27), PAINT, (0.3, 0.32, 0.3))
    A.box((0.05, 0.3, 0.42), (0.9, 0.55, 0.27), PAINT, (0.3, 0.32, 0.3))
    A.lathe([(0.04, -0.3), (0.04, 2.6), (0.0, 2.62)], (1.9, -0.4, 0), PAINT, (0.3, 0.32, 0.3), 10)
    A.box((0.4, 0.02, 0.3), (1.9, -0.45, 2.35), PAINT, CREAM, ch=0.01)
    return A, dict(era_from=1955, era_to=1995, height=2.62, notes="Bus shelter of the 1960s: concrete base and roof slab, steel frame, glass back and ends, a timber bench; its flag post on the kerb side.")


def bus_stop_2000():
    A = Asm()
    A.box((3.6, 1.5, 0.06), (0, 0.15, 0.0), CONC, (0.9, 0.9, 0.88), ch=0.005)
    for x in (-1.75, 1.75):
        for y in (0.8, -0.5):
            A.box((0.08, 0.08, 2.5), (x, y, 1.27), GALV, (0.92, 0.92, 0.94), ch=0.01)
    A.box((3.75, 1.6, 0.1), (0, 0.15, 2.55), GALV, (0.9, 0.9, 0.92), ch=0.03)
    A.box((3.4, 1.4, 0.02), (0, 0.15, 2.49), GLASS_CLEAR, (1, 1, 1), ch=0.003)
    A.box((3.4, 0.02, 2.1), (0, 0.8, 1.2), GLASS_CLEAR, (1, 1, 1), ch=0.003)
    A.box((0.02, 1.1, 2.1), (-1.75, 0.2, 1.2), GLASS_CLEAR, (1, 1, 1), ch=0.003)
    A.box((0.14, 1.25, 1.9), (1.75, 0.15, 1.15), GALV, (0.85, 0.85, 0.87), ch=0.01)    # the lit panel at the end (blank: no adverts)
    for sx in (-1, 1):
        A.box((0.01, 1.1, 1.7), (1.75 + sx * 0.071, 0.15, 1.15), "emit_display", (1, 1, 1), ch=0.002)
    A.box((1.8, 0.28, 0.05), (-0.3, 0.6, 0.62), GALV, (0.8, 0.8, 0.82), ch=0.01)
    return A, dict(era_from=1995, era_to=2050, height=2.6, notes="Glass bus shelter of today: galvanised frame, clear glass back, end and roof, a blank lit panel at its +X end.")


def lamp_2040():
    A = Asm()
    A.lathe([(0.07, -0.12), (0.07, 0.1), (0.05, 0.15), (0.045, 4.4), (0.0, 4.4)], (0, 0, 0), PAINT, (0.62, 0.60, 0.56), 16)
    A.tube([(0, 0.0, 4.35), (0, -0.25, 4.55), (0, -0.55, 4.6)], 0.025, PAINT, (0.62, 0.60, 0.56), 10)
    A.lathe([(0.0, 0.0), (0.16, 0.0), (0.17, 0.02), (0.17, 0.06), (0.06, 0.09), (0.0, 0.09)], (0, -0.62, 4.52), PAINT, (0.62, 0.60, 0.56), 20)
    A.lathe([(0.0, -0.005), (0.14, -0.005), (0.14, 0.002), (0.0, 0.002)], (0, -0.62, 4.52), "emit_lamp_warm", (1, 1, 1), 20)
    A.anchors["light"] = [0.0, -0.62, 4.5]
    return A, dict(era_from=2030, era_to=2050, height=4.7, notes="Low slim LED lamp of the 2040s, warm white, a shallow disc head over the footway at -Y; painted warm grey.")


PROPS = {"prop_road_lamp_gas": lamp_gas, "prop_road_lamp_1930": lamp_1930, "prop_road_lamp_1960": lamp_1960, "prop_road_lamp_led": lamp_led,
         "prop_road_pole_power": pole_power, "prop_road_bollard": bollard, "prop_road_beacon": beacon, "prop_road_traffic_light": traffic_light,
         "prop_road_lamp_2040": lamp_2040, "prop_road_bus_stop_1930": bus_stop_1930, "prop_road_bus_stop_1960": bus_stop_1960, "prop_road_bus_stop_2000": bus_stop_2000}


def export_all():
    lib.reset()
    materials()
    which = ARGS.get("ids", "")
    made = []
    for aid, fn in PROPS.items():
        if which and aid not in which.split(","):
            continue
        A, info = fn()
        ob = A.finish(aid)
        notes = info.pop("notes")
        info["age"] = 0.5
        side = wb.export_asset(ob, aid, "prop", vertex_color="ACTIVE", ground=True, anchors=A.anchors, notes=notes, extra=info, strict=False)
        made.append((aid, side["tris"], side["problems"]))
        shapes.remove(ob)
    log("EXPORT DONE: " + "; ".join(f"{a} {t}{' PROBLEMS ' + str(p) if p else ''}" for a, t, p in made))


def review():
    """The furniture beside the road kit: each era's street with its lamps, poles, stops and signals, from the exported files."""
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

    def put(cat, aid, x, y, rz=0.0):
        ob, side = load(cat, aid)
        c = shapes.duplicate(ob, f"x_{aid}_{len(placed)}")
        c.hide_render = c.hide_viewport = False
        c.matrix_world = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        placed.append((c, side))

    # four streets side by side along Y, each eight tiles long, each with its era's furniture on the +X footway, facing the road (-X)
    eras = [("cobble", "prop_road_lamp_gas", None, "prop_road_bus_stop_1930", ["prop_rail_telegraph_pole"]),
            ("cobble", "prop_road_lamp_1930", "prop_road_pole_power", "prop_road_bus_stop_1930", ["prop_road_bollard"]),
            ("tarmac", "prop_road_lamp_1960", "prop_road_pole_power", "prop_road_bus_stop_1960", ["prop_road_traffic_light", "prop_road_beacon"]),
            ("cycle", "prop_road_lamp_led", None, "prop_road_bus_stop_2000", ["prop_road_traffic_light", "prop_road_bollard"]),
            ("shared", "prop_road_lamp_2040", None, None, ["prop_road_bollard"])]
    for e, (surface, lamp, pole, stop, extras) in enumerate(eras):
        x0 = e * 14.0
        for j in range(6):
            aid = f"road_{surface}_straight"
            if surface == "tarmac" and j == 3 and e == 2:
                aid = "road_tarmac_straight_zebra"
            put("road", aid, x0, j * 8.0)
        kx = x0 + {"cobble": 3.2, "shared": 3.3}.get(surface, 3.45)
        for j in range(0, 6, 2):
            put("prop", lamp, kx, j * 8.0 + 2.0, -90.0)
        put("prop", lamp, x0 - kx + x0, 24.0 + 6.0, 90.0)
        if pole:
            for j in (1, 3, 5):
                put("prop", pole, x0 - (kx - x0) - 0.3, j * 8.0 + 4.0, 90.0)
        if stop:
            put("prop", stop, kx + (0.9 if stop.endswith("1930") else 1.1), 9.0, -90.0)
        for k, ex in enumerate(extras):
            cat = "prop"
            if ex == "prop_road_beacon" or (ex == "prop_road_traffic_light" and e == 2):
                put(cat, ex, kx, 24.0 - 1.6, -90.0)
                put(cat, ex, x0 - (kx - x0), 24.0 + 1.6, 90.0)
            elif ex == "prop_road_bollard":
                for b in range(4):
                    put(cat, ex, kx - 0.1, 30.0 + b * 1.4, 0.0)
            else:
                put(cat, ex, kx, 34.0 + k, -90.0)
    for c, side in placed:
        lt = (side.get("anchors") or {}).get("light")
        if lt and side.get("category") == "prop":
            w = c.matrix_world @ Vector(lt)
            log(f"check {c.name}: foot ({c.matrix_world.translation.x:.2f}, {c.matrix_world.translation.y:.2f}), light ({w.x:.2f}, {w.y:.2f}, {w.z:.2f})")
    g = flora_scene.ground(size=220.0, step=1.0, seed=5)
    V = shapes.verts_of(g)
    V[:, 2] = V[:, 2] * 0.2 - 0.02
    shapes.set_verts(g, V)
    bpy.context.view_layer.update()
    for c, side in placed:
        try:
            preview.apply(c, age=float(side.get("age", 0.5)), damp=0.35, soot=0.2, category=side.get("category", "prop"), mask=(side.get("wmask") or {}).get("path"),
                          world=side.get("category") == "road")
        except Exception as ex:  # noqa: BLE001
            log(f"weathering preview failed on {c.name}: {ex!r}")
    everything = [c for c, _ in placed] + [g]
    GAME = dict(sun_az=292.0, sun_el=24.0)
    tall = (34.0, 85.0, 2.8, 24.0)
    frames = [("rp_1_all_mid", "mid", (21.0, 20.0, 2.0), 225.0), ("rp_2_gas_near", tall, (3.4, 18.0, 2.5), 235.0), ("rp_3_1930_near", tall, (17.4, 18.0, 3.0), 235.0),
              ("rp_4_1960_near", tall, (31.4, 18.0, 4.0), 235.0), ("rp_5_today_near", tall, (45.4, 18.0, 4.0), 235.0),
              ("rp_6_2040_near", tall, (59.4, 18.0, 2.5), 235.0)]
    only = ARGS.get("frames", "")
    for name, shot, tgt, az in frames:
        if only and not any(k in name for k in only.split(",")):
            continue
        try:
            wb.gamecam(everything, wb.out(name + ".jpg"), shot=shot, az=az, target=Vector(tgt), figure=True, ground=False, look="None", samples=SAMPLES, **GAME)
            log("rendered " + name)
        except Exception as ex:  # noqa: BLE001
            log(f"FAILED {name}: {ex!r}")
    log("REVIEW DONE")


def main():
    only = ARGS.get("only", "export").split(",")
    if "export" in only:
        export_all()
    if "review" in only:
        review()


if __name__ == "__main__":
    main()
