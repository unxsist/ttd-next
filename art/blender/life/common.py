"""The life area's shared pipeline: painted-miniature assets from signed distance fields and from hard-surface parts.

Every asset here is finished the way a model builder paints a figure:
  1. the form (an SDF sculpt meshed fine, or hard-surface parts with real chamfers), every vertex tagged with a paint;
  2. a game mesh (the sculpt decimated, or the parts themselves);
  3. bakes from that geometry onto the game mesh: the paint (clean blocks of colour), ambient occlusion and curvature
     (the darker wash in the folds), convex edges (the dry-brushed highlight), a tangent normal map for sculpts;
  4. one material slot, three embedded textures (albedo, normal, ORM), exported through ttd.wb.

Nothing here draws a texture: colours are flat paints, everything else is baked from the geometry.
"""
import contextlib
import json
import math
import os
import random
import sys
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
ART_BLENDER = os.path.dirname(HERE)
if ART_BLENDER not in sys.path:
    sys.path.insert(0, ART_BLENDER)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import lib  # noqa: E402
from lib import bake, compat, export, img, report, rig, sdf, shapes, uv  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []) if a.startswith("--"))
WORK = os.path.join(os.getcwd(), "work", "life")          # bake maps: stay on the build PC
SUMMARY = {}
CREASE = 0.0      # cloth creases on top of the cloth noise (wardrobe.py sets it; the 1905 cast was built without)
T0 = time.time()

# ---------------------------------------------------------------- the paints
# name: (sRGB colour, roughness, metallic, wash). Natural colours: the dyes, cloth and skin of 1905 as daylight shows them, nothing
# brighter than the real thing (the bright reds and blues of the first pass read as paint); satin on leather and painted metal, matte on cloth. `wash` scales how much the recess shading bites.
PAINT = {
    # people
    "skin": ((0.78, 0.59, 0.48), 0.70, 0.0, 0.75),
    "skin_fair": ((0.82, 0.66, 0.56), 0.70, 0.0, 0.75),
    "skin_tan": ((0.68, 0.49, 0.37), 0.70, 0.0, 0.75),
    "hair_dark": ((0.17, 0.12, 0.09), 0.60, 0.0, 0.9),
    "hair_brown": ((0.33, 0.20, 0.11), 0.60, 0.0, 0.9),
    "hair_auburn": ((0.45, 0.22, 0.10), 0.60, 0.0, 0.9),
    "hair_fair": ((0.70, 0.54, 0.28), 0.60, 0.0, 0.9),
    "hair_grey": ((0.60, 0.58, 0.55), 0.60, 0.0, 0.9),
    # cloth
    "charcoal": ((0.235, 0.235, 0.255), 0.85, 0.0, 1.0),
    "black": ((0.105, 0.105, 0.115), 0.62, 0.0, 0.8),
    "navy": ((0.115, 0.175, 0.340), 0.80, 0.0, 1.0),
    "tweed": ((0.42, 0.30, 0.18), 0.92, 0.0, 1.0),
    "brown": ((0.36, 0.24, 0.15), 0.90, 0.0, 1.0),
    "tan": ((0.64, 0.50, 0.33), 0.90, 0.0, 1.0),
    "khaki": ((0.50, 0.45, 0.30), 0.90, 0.0, 1.0),
    "cream": ((0.88, 0.82, 0.66), 0.88, 0.0, 1.0),
    "white": ((0.92, 0.91, 0.87), 0.85, 0.0, 1.0),
    "ochre": ((0.64, 0.49, 0.24), 0.88, 0.0, 1.0),
    "claret": ((0.42, 0.11, 0.14), 0.82, 0.0, 1.0),
    "bottle": ((0.08, 0.29, 0.18), 0.82, 0.0, 1.0),
    "moss": ((0.30, 0.40, 0.24), 0.90, 0.0, 1.0),
    "grey_green": ((0.40, 0.48, 0.38), 0.90, 0.0, 1.0),
    "dusty_blue": ((0.35, 0.43, 0.54), 0.88, 0.0, 1.0),
    "deep_blue": ((0.13, 0.19, 0.34), 0.85, 0.0, 1.0),
    "mauve": ((0.47, 0.37, 0.44), 0.88, 0.0, 1.0),
    "rose": ((0.68, 0.47, 0.46), 0.88, 0.0, 1.0),
    "red": ((0.50, 0.13, 0.11), 0.75, 0.0, 0.9),
    "flag_green": ((0.10, 0.41, 0.20), 0.86, 0.0, 0.9),
    "straw": ((0.87, 0.72, 0.38), 0.90, 0.0, 1.0),
    "grey": ((0.50, 0.50, 0.50), 0.88, 0.0, 1.0),
    "grey_light": ((0.70, 0.70, 0.68), 0.88, 0.0, 1.0),
    # leather, wood, metal, the rest
    "leather": ((0.36, 0.19, 0.09), 0.55, 0.0, 0.9),
    "leather_dark": ((0.21, 0.12, 0.07), 0.50, 0.0, 0.9),
    "wicker": ((0.66, 0.48, 0.24), 0.85, 0.0, 1.2),
    "wood": ((0.58, 0.36, 0.17), 0.80, 0.0, 1.1),
    "wood_pale": ((0.70, 0.56, 0.36), 0.85, 0.0, 1.1),
    "wood_dark": ((0.27, 0.18, 0.11), 0.85, 0.0, 1.0),
    "wood_grey": ((0.47, 0.43, 0.37), 0.90, 0.0, 1.1),
    "paint_green": ((0.07, 0.25, 0.15), 0.50, 0.0, 0.9),
    "paint_red": ((0.72, 0.09, 0.07), 0.45, 0.0, 0.9),
    "paint_cream": ((0.89, 0.84, 0.69), 0.55, 0.0, 1.0),
    "paint_white": ((0.93, 0.92, 0.88), 0.55, 0.0, 1.0),
    "paint_blue": ((0.16, 0.30, 0.50), 0.50, 0.0, 0.9),
    "paint_claret": ((0.42, 0.07, 0.11), 0.45, 0.0, 0.9),
    "paint_yellow": ((0.86, 0.66, 0.16), 0.50, 0.0, 1.0),
    "iron": ((0.085, 0.09, 0.10), 0.45, 0.0, 0.6),
    "iron_green": ((0.06, 0.17, 0.11), 0.42, 0.0, 0.7),
    "steel": ((0.52, 0.53, 0.55), 0.38, 1.0, 0.9),
    "zinc": ((0.66, 0.68, 0.69), 0.52, 1.0, 1.0),
    "brass": ((0.86, 0.62, 0.22), 0.30, 1.0, 0.8),
    "copper": ((0.80, 0.42, 0.24), 0.32, 1.0, 0.8),
    "stone": ((0.66, 0.62, 0.54), 0.92, 0.0, 1.1),
    "stone_dark": ((0.42, 0.40, 0.37), 0.92, 0.0, 1.1),
    "brick": ((0.62, 0.30, 0.20), 0.92, 0.0, 1.1),
    "hay": ((0.83, 0.67, 0.30), 0.95, 0.0, 1.3),
    "straw_dark": ((0.62, 0.48, 0.22), 0.95, 0.0, 1.2),
    "sack": ((0.70, 0.60, 0.42), 0.95, 0.0, 1.2),
    "rope": ((0.62, 0.52, 0.34), 0.95, 0.0, 1.2),
    "canvas": ((0.80, 0.76, 0.62), 0.92, 0.0, 1.1),
    "canvas_green": ((0.25, 0.33, 0.22), 0.92, 0.0, 1.1),
    "water": ((0.10, 0.25, 0.26), 0.15, 0.0, 0.5),
    "soil": ((0.30, 0.22, 0.15), 0.95, 0.0, 1.0),
    # animals
    "cow_black": ((0.075, 0.07, 0.07), 0.86, 0.0, 0.6),
    "cow_white": ((0.86, 0.84, 0.78), 0.90, 0.0, 1.0),
    "cow_brown": ((0.42, 0.22, 0.12), 0.86, 0.0, 0.9),
    "cow_pink": ((0.78, 0.58, 0.53), 0.72, 0.0, 0.9),
    "horn": ((0.80, 0.75, 0.62), 0.50, 0.0, 0.9),
    "hoof": ((0.16, 0.13, 0.11), 0.72, 0.0, 0.6),
    "wool": ((0.87, 0.83, 0.72), 0.97, 0.0, 1.5),
    "sheep_face": ((0.15, 0.13, 0.12), 0.75, 0.0, 0.6),
    "horse_bay": ((0.30, 0.165, 0.10), 0.74, 0.0, 0.9),
    "horse_grey": ((0.60, 0.59, 0.57), 0.80, 0.0, 1.0),
    "horse_black": ((0.10, 0.08, 0.07), 0.74, 0.0, 0.6),
    "feather_white": ((0.92, 0.91, 0.86), 0.80, 0.0, 1.0),
    "feather_brown": ((0.40, 0.29, 0.18), 0.80, 0.0, 1.0),
    "duck_green": ((0.05, 0.27, 0.16), 0.40, 0.0, 0.8),
    "beak": ((0.88, 0.60, 0.12), 0.50, 0.0, 0.9),
    "bird_dark": ((0.07, 0.07, 0.085), 0.70, 0.0, 0.5),
    # faces (added after the first pass: new names go at the end, so the indices baked into older assets stay what they were)
    "eye": ((0.12, 0.085, 0.07), 0.45, 0.0, 0.6),
    "lip": ((0.66, 0.44, 0.40), 0.62, 0.0, 0.75),
    "newsprint": ((0.74, 0.72, 0.64), 0.92, 0.0, 1.0),
    "print": ((0.47, 0.46, 0.43), 0.92, 0.0, 1.0),
    # the decades (art-people, 2026-11-15): cloth of 1918 to 2050, more colour as the years go on; skin and hair for a mixed town
    "skin_olive": ((0.66, 0.50, 0.38), 0.68, 0.0, 0.75),
    "skin_brown": ((0.47, 0.32, 0.22), 0.66, 0.0, 0.75),
    "skin_deep": ((0.30, 0.20, 0.14), 0.62, 0.0, 0.75),
    "hair_black": ((0.095, 0.085, 0.08), 0.55, 0.0, 0.9),
    "hair_blonde": ((0.80, 0.68, 0.45), 0.60, 0.0, 0.9),
    "hair_white": ((0.82, 0.81, 0.78), 0.62, 0.0, 0.9),
    "camel": ((0.659, 0.541, 0.369), 0.88, 0.0, 1.0),
    "burgundy": ((0.416, 0.133, 0.196), 0.84, 0.0, 1.0),
    "forest": ((0.204, 0.314, 0.227), 0.86, 0.0, 1.0),
    "slate_blue": ((0.27, 0.33, 0.43), 0.86, 0.0, 1.0),
    "oatmeal": ((0.74, 0.68, 0.57), 0.92, 0.0, 1.0),
    "mac_beige": ((0.71, 0.62, 0.45), 0.70, 0.0, 1.0),
    "pastel_blue": ((0.58, 0.69, 0.80), 0.86, 0.0, 1.0),
    "pastel_pink": ((0.84, 0.62, 0.63), 0.86, 0.0, 1.0),
    "pastel_mint": ((0.612, 0.784, 0.69), 0.86, 0.0, 1.0),
    "cherry": ((0.722, 0.204, 0.18), 0.80, 0.0, 1.0),
    "denim": ((0.247, 0.345, 0.471), 0.90, 0.0, 1.0),
    "denim_light": ((0.42, 0.51, 0.64), 0.90, 0.0, 1.0),
    "denim_dark": ((0.13, 0.16, 0.25), 0.88, 0.0, 1.0),
    "mustard": ((0.757, 0.588, 0.18), 0.88, 0.0, 1.0),
    "orange70": ((0.784, 0.392, 0.165), 0.86, 0.0, 1.0),
    "rust": ((0.55, 0.24, 0.12), 0.88, 0.0, 1.0),
    "brown70": ((0.38, 0.23, 0.12), 0.88, 0.0, 1.0),
    "olive": ((0.36, 0.37, 0.20), 0.88, 0.0, 1.0),
    "teal": ((0.18, 0.486, 0.51), 0.84, 0.0, 1.0),
    "red_bright": ((0.769, 0.169, 0.169), 0.78, 0.0, 1.0),
    "blue_bright": ((0.165, 0.31, 0.651), 0.78, 0.0, 1.0),
    "yellow_bright": ((0.91, 0.761, 0.188), 0.78, 0.0, 1.0),
    "green_bright": ((0.12, 0.52, 0.30), 0.78, 0.0, 1.0),
    "purple": ((0.357, 0.235, 0.541), 0.82, 0.0, 1.0),
    "fuchsia": ((0.722, 0.227, 0.471), 0.80, 0.0, 1.0),
    "grey_marl": ((0.55, 0.55, 0.56), 0.94, 0.0, 1.0),
    "black_tech": ((0.10, 0.10, 0.11), 0.55, 0.0, 0.8),
    "puffer_dark": ((0.088, 0.09, 0.10), 0.50, 0.0, 0.8),
    "khaki_green": ((0.40, 0.42, 0.30), 0.88, 0.0, 1.0),
    "sage": ((0.557, 0.635, 0.529), 0.88, 0.0, 1.0),
    "sand": ((0.804, 0.729, 0.588), 0.90, 0.0, 1.0),
    "offwhite": ((0.91, 0.902, 0.878), 0.88, 0.0, 1.0),
    "clay": ((0.68, 0.44, 0.33), 0.88, 0.0, 1.0),
    "ink": ((0.10, 0.13, 0.20), 0.84, 0.0, 1.0),
    "hivis_yellow": ((0.839, 0.886, 0.227), 0.70, 0.0, 1.0),
    "hivis_orange": ((0.98, 0.42, 0.06), 0.70, 0.0, 1.0),
    "reflect": ((0.72, 0.73, 0.74), 0.35, 0.0, 0.9),
    "sole_white": ((0.88, 0.87, 0.84), 0.70, 0.0, 1.0),
    "plastic_white": ((0.86, 0.86, 0.84), 0.45, 0.0, 1.0),
    "plastic_blue": ((0.15, 0.32, 0.62), 0.45, 0.0, 1.0),
    "phone_black": ((0.09, 0.09, 0.095), 0.25, 0.0, 0.6),
    "cup_white": ((0.90, 0.88, 0.84), 0.55, 0.0, 1.0),
    "cornflower": ((0.435, 0.525, 0.71), 0.86, 0.0, 1.0),
    "cobalt": ((0.18, 0.353, 0.675), 0.82, 0.0, 1.0),
    "rust45": ((0.69, 0.345, 0.227), 0.86, 0.0, 1.0),
    "mustard45": ((0.788, 0.627, 0.227), 0.86, 0.0, 1.0),
    "madder": ((0.549, 0.231, 0.18), 0.86, 0.0, 1.0),
    "shawl_mustard": ((0.659, 0.525, 0.204), 0.90, 0.0, 1.0),
    "shawl_blue": ((0.306, 0.392, 0.533), 0.90, 0.0, 1.0),
}
NAMES = list(PAINT)
INDEX = {n: i for i, n in enumerate(NAMES)}
_srgb = np.array([PAINT[n][0] for n in NAMES], np.float32)
PAL_LIN = np.where(_srgb <= 0.04045, _srgb / 12.92, ((_srgb + 0.055) / 1.055) ** 2.4).astype(np.float32)
PAL_SURF = np.array([[PAINT[n][1], PAINT[n][2], min(PAINT[n][3] / 1.5, 1.0)] for n in NAMES], np.float32)
# How strongly a paint shows the grain of the timber under it (the shared world texture timber_dark): bare wood fully, painted boards faintly.
GRAIN = {"wood": 1.0, "wood_pale": 1.0, "wood_dark": 1.0, "wood_grey": 1.0, "paint_green": 0.4, "paint_red": 0.4, "paint_cream": 0.4, "paint_white": 0.4, "paint_blue": 0.4,
         "paint_claret": 0.35, "paint_yellow": 0.4}
# What a surface is, for the weathering pass: 0 nothing (skin, hair, water), 1 bare wood, 2 painted timber, 3 painted iron, 4 bright metal, 5 stone,
# 6 cloth and other soft things, 7 hide, wool and feathers.
def _cls(n):
    if n.startswith(("skin", "hair")) or n in ("water", "beak", "horn"):
        return 0
    if n in ("wood", "wood_pale", "wood_dark", "wood_grey", "wicker"):
        return 1
    if n.startswith("paint_"):
        return 2
    if n in ("iron", "iron_green"):
        return 3
    if n in ("zinc", "steel", "brass", "copper"):
        return 4
    if n in ("stone", "stone_dark", "brick"):
        return 5
    if n.startswith(("cow_", "horse_", "feather_", "duck_", "sheep_")) or n in ("wool", "hoof", "bird_dark"):
        return 7
    return 6


PAL_AUX = np.array([[GRAIN.get(n, 0.0), _cls(n) / 10.0, 0.0] for n in NAMES], np.float32)
GRAIN_TEX = os.path.join(lib.ROOT, "art", "2d", "world", "timber_dark", "albedo.png")
GRAIN_SIZE = (1.83, 1.80)      # metres the swatch covers (art/2d/world/README.md); 11 boards across, grain along v


def pidx(name):
    return INDEX[name]


def set_paint(ob, idx, value_jitter=None):
    """Writes the paint of every vertex (an index array or one paint name) into the two colour attributes the bakes read:
    `paint` (linear RGB) and `surf` (roughness, metallic, wash / 1.5). value_jitter: per-vertex multiplier array."""
    me = ob.data
    n = len(me.vertices)
    if isinstance(idx, str):
        idx = np.full(n, INDEX[idx], np.int32)
    idx = np.asarray(idx, np.int32)
    col = PAL_LIN[idx]
    if value_jitter is not None:
        col = np.clip(col * np.asarray(value_jitter, np.float32).reshape(-1, 1), 0.0, 1.0)
    for name, rgb in (("paint", col), ("surf", PAL_SURF[idx]), ("aux", PAL_AUX[idx])):
        if name in me.color_attributes:
            me.color_attributes.remove(me.color_attributes[name])
        a = me.color_attributes.new(name, "FLOAT_COLOR", "POINT")
        a.data.foreach_set("color", np.concatenate([rgb, np.ones((n, 1), np.float32)], 1).astype(np.float32).ravel())
    return ob


def tint(ob, paint, jitter=0.0, seed=0):
    """One paint for a whole hard-surface part, with an optional value shift (a board is never the colour of its neighbour)."""
    rng = random.Random(seed)
    k = 1.0 + rng.uniform(-jitter, jitter)
    set_paint(ob, paint, np.full(len(ob.data.vertices), k, np.float32))
    if GRAIN.get(paint):       # metre UVs (u across, v along the grain); every part picks its own board of the swatch and its own place along it
        if not ob.data.uv_layers:
            uv.box_metres(ob)
        import zlib
        key = repr((paint, seed, len(ob.data.vertices), round(float(ob.data.vertices[0].co.x), 3), round(float(ob.data.vertices[0].co.z), 3)))
        rr = random.Random(zlib.crc32(key.encode()))
        a, _ = compat.active_uv_data(ob)
        a = a.copy()
        a[:, 0] = np.clip(a[:, 0] - a[:, 0].min(), 0.0, 9.5) + 10.0 * rr.randrange(0, 11)
        a[:, 1] += rr.uniform(0.0, GRAIN_SIZE[1])
        compat.set_uv_data(ob, a)
    ob["paint"] = paint
    return ob


# ---------------------------------------------------------------- rotations and frames

def rx(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]], np.float64)


def ry(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]], np.float64)


def rz(deg):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], np.float64)


class Frame:
    """A rigid local frame with a uniform scale: world = R @ ((local - pivot_local) * k) + pivot_world."""

    def __init__(self, pivot_local=(0, 0, 0), pivot_world=(0, 0, 0), R=None, k=1.0):
        self.pl = np.asarray(pivot_local, np.float64)
        self.pw = np.asarray(pivot_world, np.float64)
        self.R = np.eye(3) if R is None else np.asarray(R, np.float64)
        self.k = float(k)

    def w(self, p):
        return self.R @ ((np.asarray(p, np.float64) - self.pl) * self.k) + self.pw

    def local(self, P):
        return (((P - self.pw.astype(np.float32)) @ self.R.astype(np.float32)) / self.k + self.pl.astype(np.float32)).astype(np.float32)


WORLD = Frame()


# ---------------------------------------------------------------- the sculpt: a field of painted parts

class Field:
    """A union of SDF parts, each with a paint and a bounding box (parts are only evaluated near themselves, which makes a
    60-part figure at 4 mm voxels a matter of seconds). Call it as fn(P); paint_at(V) says which part owns each vertex."""

    def __init__(self, seed=0):
        self.parts = []
        self.noise = sdf.Noise(seed)
        self.skin = None            # the bone (or fn(P) -> {bone: weights}) the parts added from now on follow: rig.weights reads it
        self.soft = None            # (group, fn(P) -> 0..1): the parts added from now on are hair or cloth that follows through (cloth.py)
        self.xf = (1.0, 0.0, (0.0, 0.0))

    def add(self, fn, lo, hi, paint, k=0.0, bias=0.0, cloth=0.0, cut=False, cloth_f=(13.0, 13.0, 4.5)):
        self.parts.append({"fn": fn, "lo": np.asarray(lo, np.float32), "hi": np.asarray(hi, np.float32), "paint": paint, "k": float(k),
                           "bias": float(bias), "cloth": float(cloth), "cut": cut, "cloth_f": np.asarray(cloth_f, np.float32), "skin": self.skin, "soft": self.soft})
        return self.parts[-1]

    # primitives, in a frame
    def cap(self, a, b, ra, rb=None, paint="grey", k=0.0, frame=WORLD, **kw):
        rb = ra if rb is None else rb
        a, b = frame.w(a), frame.w(b)
        ra, rb = ra * frame.k, rb * frame.k
        r = max(ra, rb)
        af, bf = a.astype(np.float32), b.astype(np.float32)
        return self.add(lambda P: sdf.capsule(P, af, bf, ra, rb), np.minimum(a, b) - r, np.maximum(a, b) + r, paint, k, **kw)

    def ell(self, c, r, paint="grey", k=0.0, frame=WORLD, R=None, **kw):
        """An ellipsoid at local centre c with radii r, optionally rotated by R (3x3) inside the frame."""
        cw = frame.w(c)
        rr = np.asarray(r, np.float32)
        Rw = (frame.R @ (np.eye(3) if R is None else R)).astype(np.float32)
        cf = cw.astype(np.float32)
        fk = frame.k
        ext = float(max(r)) * fk

        def fn(P):
            return sdf.ellipsoid(((P - cf) @ Rw) / fk, (0, 0, 0), rr) * fk

        return self.add(fn, cw - ext, cw + ext, paint, k, **kw)

    def box(self, c, half, r=0.0, paint="grey", k=0.0, frame=WORLD, R=None, **kw):
        cw = frame.w(c)
        hh = np.asarray(half, np.float32)
        Rw = (frame.R @ (np.eye(3) if R is None else R)).astype(np.float32)
        cf = cw.astype(np.float32)
        fk = frame.k
        ext = float(np.linalg.norm(hh)) * fk

        def fn(P):
            return sdf.box(((P - cf) @ Rw) / fk, (0, 0, 0), hh, r) * fk

        return self.add(fn, cw - ext, cw + ext, paint, k, **kw)

    def local(self, fn_local, lo, hi, paint="grey", k=0.0, frame=WORLD, **kw):
        """Any field written in a frame's local coordinates; lo/hi are its local bounds."""
        lo, hi = np.asarray(lo, np.float64), np.asarray(hi, np.float64)
        cs = np.array([frame.w((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
        fk = frame.k
        if callable(paint):
            pf = paint
            paint = lambda Q: pf(frame.local(Q))  # noqa: E731
        return self.add(lambda P: fn_local(frame.local(P)) * fk, cs.min(0), cs.max(0), paint, k, **kw)

    def bounds(self, pad=0.03):
        lo = np.min([p["lo"] for p in self.parts if not p["cut"]], 0) - pad
        hi = np.max([p["hi"] for p in self.parts if not p["cut"]], 0) + pad
        return lo, hi

    def _mask(self, P, p, pad):
        lo, hi = p["lo"] - pad, p["hi"] + pad
        if P[:, 0].max() < lo[0] or P[:, 0].min() > hi[0]:
            return None
        m = (P[:, 0] >= lo[0]) & (P[:, 0] <= hi[0]) & (P[:, 1] >= lo[1]) & (P[:, 1] <= hi[1]) & (P[:, 2] >= lo[2]) & (P[:, 2] <= hi[2])
        return m if m.any() else None

    def _eval(self, p, Q):
        d = p["fn"](Q).astype(np.float32)
        if p["cloth"] > 0.0:
            near = np.abs(d) < max(0.03, p["cloth"] * 3.0)
            if near.any():
                q = Q[near] * p["cloth_f"]
                d[near] += p["cloth"] * self.noise.fbm(q, 2).astype(np.float32)
                if CREASE > 0.0:      # creases: narrow ridges across the long axis of a sleeve or leg, drapes down a coat (the bake carries them)
                    d[near] -= p["cloth"] * CREASE * (self.noise.ridged(q * np.float32(1.7), 1).astype(np.float32) - 0.35)
        return d

    def __call__(self, P):
        d = np.full(len(P), 1.0, np.float32)
        for p in self.parts:
            m = self._mask(P, p, 0.06 + p["k"])
            if m is None:
                continue
            dd = self._eval(p, P[m])
            d[m] = np.maximum(d[m], -dd) if p["cut"] else sdf.smin(d[m], dd, p["k"])
        return d

    def paint_at(self, V):
        V = np.asarray(V, np.float32)
        best = np.full(len(V), 1e9, np.float32)
        idx = np.zeros(len(V), np.int32)
        for p in self.parts:
            if p["cut"]:
                continue
            m = self._mask(V, p, 0.04)
            if m is None:
                continue
            Q = V[m]
            dd = self._eval(p, Q) - p["bias"]
            pi = p["paint"]
            pi = np.full(len(Q), INDEX[pi], np.int32) if isinstance(pi, str) else np.asarray(pi(Q), np.int32)
            better = dd < best[m]
            sel = np.flatnonzero(m)[better]
            best[sel] = dd[better]
            idx[sel] = pi[better]
        return idx

    def owner_at(self, V):
        """The index of the part each point belongs to (the nearest part's surface, as paint_at decides it)."""
        V = np.asarray(V, np.float32)
        best = np.full(len(V), 1e9, np.float32)
        idx = np.zeros(len(V), np.int32)
        for i, p in enumerate(self.parts):
            if p["cut"]:
                continue
            m = self._mask(V, p, 0.06)
            if m is None:
                continue
            dd = self._eval(p, V[m]) - p["bias"]
            better = dd < best[m]
            sel = np.flatnonzero(m)[better]
            best[sel] = dd[better]
            idx[sel] = i
        return idx

    def to_field(self, V):
        """Mesh coordinates (after mesh()'s shift, scale and drop) back to the field's own."""
        scale, drop, shift = self.xf
        P = np.asarray(V, np.float64).copy()
        P[:, 2] += drop
        P /= scale
        P[:, 0] += shift[0]
        P[:, 1] += shift[1]
        return P.astype(np.float32)

    def to_mesh(self, p):
        """One point of the field in mesh coordinates."""
        scale, drop, shift = self.xf
        q = np.asarray(p, np.float64).copy()
        q[0] -= shift[0]
        q[1] -= shift[1]
        q = q * scale
        q[2] -= drop
        return q

    def mesh(self, voxel=0.0045, name="sculpt", scale=1.0, drop=0.0, shift=(0.0, 0.0)):
        """Meshes the field, paints the vertices, moves by -shift in x and y, then scales about the origin and lowers by `drop` metres."""
        lo, hi = self.bounds()
        self.xf = (float(scale), float(drop), (float(shift[0]), float(shift[1])))
        ob = sdf.mesh(self, lo, hi, voxel, name=name)
        V = shapes.verts_of(ob)
        set_paint(ob, self.paint_at(V))
        V[:, 0] -= shift[0]
        V[:, 1] -= shift[1]
        V = V * scale
        V[:, 2] -= drop
        shapes.set_verts(ob, V)
        ob.data.shade_smooth()
        return ob


def game_mesh(high, tris, name, keep=None, keep_density=1.9):
    """The decimated game mesh of a sculpt, made watertight again: collapse decimation sometimes leaves a lone vertex or a small hole.
    keep: fn(V) -> 0..1 over the high poly's vertices: where it is 1 (a head, the hands) the mesh ends up `keep_density` times as dense as an even
    decimation would leave it, and the rest pays for that out of the same triangle count."""
    import bmesh
    if keep is None:
        low = sdf.low_from_high(high, tris, name)
    else:
        low = shapes.duplicate(high, name)
        sdf.decimate(low, int(tris * keep_density))                 # evenly, to the density the kept parts will have
        thin = 1.0 - np.clip(np.asarray(keep(shapes.verts_of(low)), np.float32), 0.0, 1.0)
        vg = low.vertex_groups.new(name="thin")                     # the decimate modifier collapses what is in its group first
        for w_ in np.unique(np.round(thin, 2)):
            vg.add(np.flatnonzero(np.abs(thin - w_) < 0.006).tolist(), float(w_), "REPLACE")
        for _ in range(4):
            t = shapes.tri_count(low)
            if t <= tris:
                break
            m = low.modifiers.new("dec", "DECIMATE")
            m.decimate_type = "COLLAPSE"
            m.ratio = tris / t * 0.997
            m.use_collapse_triangulate = True
            m.vertex_group = "thin"
            m.vertex_group_factor = 1.0
            compat.apply_modifier(low, m.name)
        low.vertex_groups.clear()
        low.data.shade_smooth()
    bm = bmesh.new()
    bm.from_mesh(low.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-6)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    wire = [e for e in bm.edges if not e.link_faces]
    if wire:
        bmesh.ops.delete(bm, geom=wire, context="EDGES")
    for _ in range(6):      # fins: triangles left hanging by one edge where a thin part collapsed
        fins = [f for f in bm.faces if sum(1 for e in f.edges if e.is_boundary) >= 2]
        if not fins:
            break
        bmesh.ops.delete(bm, geom=fins, context="FACES")
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    edges = [e for e in bm.edges if e.is_boundary]
    if edges:
        bmesh.ops.holes_fill(bm, edges=edges, sides=0)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(low.data)
    bm.free()
    low.data.validate()
    low.data.update()
    low.data.shade_smooth()
    return low


def paint_where(*rules, default="grey"):
    """A paint function from (predicate(P) -> bool array, paint name) rules; the first rule that holds wins."""
    def fn(P):
        out = np.full(len(P), INDEX[default], np.int32)
        done = np.zeros(len(P), bool)
        for pred, name in rules:
            m = pred(P) & ~done
            out[m] = INDEX[name]
            done |= m
        return out
    return fn


# ---------------------------------------------------------------- hard-surface parts (props, vehicles, furniture)

def at(ob, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """Places a part (degrees), baking the transform into the mesh."""
    m = Matrix.Translation(Vector(loc)) @ Matrix.Rotation(math.radians(rot[2]), 4, "Z") @ Matrix.Rotation(math.radians(rot[1]), 4, "Y") @ \
        Matrix.Rotation(math.radians(rot[0]), 4, "X") @ Matrix.Diagonal((*scale, 1.0))
    ob.matrix_world = m @ ob.matrix_world
    shapes.apply_transform(ob)
    return ob


def block(size, loc=(0, 0, 0), paint="wood", chamfer=0.012, rot=(0, 0, 0), jitter=0.0, seed=0, vj=0.06, name="block"):
    """A chamfered board or block, centred at loc."""
    ob = shapes.chamfered_box(size, min(chamfer, min(size) * 0.3), jitter, seed, name=name)
    at(ob, loc, rot)
    return tint(ob, paint, vj, seed)


def turned(profile, loc=(0, 0, 0), paint="wood", segments=20, rot=(0, 0, 0), subdiv=0, wobble=0.0, seed=0, vj=0.04, name="turned", smooth=50.0):
    """A lathed part from [(r, z)], placed at loc."""
    ob = shapes.lathe(profile, segments, name=name, subdiv=subdiv, wobble=wobble, seed=seed)
    shapes.smooth_shade(ob, smooth)
    at(ob, loc, rot)
    return tint(ob, paint, vj, seed)


def rod(path, r=0.02, paint="iron", n=8, name="rod", subdiv=0, flat=None, vj=0.03, seed=0, scale=None):
    """A round bar (or a flat strap with flat=(w, h)) along a 3D path."""
    sec = shapes.rect_section(flat[0], flat[1], min(flat) * 0.25) if flat else shapes.circle_section(r, n)
    ob = shapes.sweep(sec, path, name=name, path_subdiv=subdiv, scale=scale)
    shapes.smooth_shade(ob, 50.0)
    return tint(ob, paint, vj, seed)


def wheel(radius=0.6, width=0.07, spokes=12, hub_r=0.11, hub_w=0.2, paint="wood", tyre="iron", hub="wood_dark", seed=0, name="wheel", seg=None):
    """A spoked cart wheel in the YZ plane, axle along X, centred on the origin: felloe, iron tyre, turned hub, tapered spokes.
    Returns a list of painted parts."""
    rng = random.Random(seed)
    parts = []
    seg = seg or (32 if radius > 0.4 else 16)
    fel = 0.075 * radius / 0.6 + 0.02
    rim = shapes.lathe([(radius - fel, -width / 2), (radius - 0.012, -width / 2), (radius - 0.006, -width / 2 + 0.006), (radius - 0.006, width / 2 - 0.006),
                        (radius - 0.012, width / 2), (radius - fel, width / 2), (radius - fel - 0.008, width / 2 - 0.012), (radius - fel - 0.008, -width / 2 + 0.012), (radius - fel, -width / 2)],
                       seg, name=name + "_felloe", close_bottom=False)
    _close_ring(rim)
    shapes.smooth_shade(rim, 40.0)
    parts.append(tint(at(rim, rot=(0, 90, 0)), paint, 0.04, seed))
    ty = shapes.lathe([(radius - 0.014, -width / 2 - 0.004), (radius, -width / 2 - 0.004), (radius + 0.004, -width / 2 + 0.004), (radius + 0.004, width / 2 - 0.004),
                       (radius, width / 2 + 0.004), (radius - 0.014, width / 2 + 0.004), (radius - 0.014, -width / 2 - 0.004)], seg, name=name + "_tyre", close_bottom=False)
    _close_ring(ty)
    shapes.smooth_shade(ty, 40.0)
    parts.append(tint(at(ty, rot=(0, 90, 0)), tyre, 0.0, seed))
    hb = shapes.lathe([(0.0, -hub_w / 2), (hub_r * 0.55, -hub_w / 2), (hub_r * 0.62, -hub_w / 2 + 0.015), (hub_r, -hub_w * 0.18), (hub_r, hub_w * 0.18),
                       (hub_r * 0.7, hub_w / 2 - 0.02), (hub_r * 0.5, hub_w / 2), (0.0, hub_w / 2)], 12, name=name + "_hub")
    shapes.smooth_shade(hb, 40.0)
    parts.append(tint(at(hb, rot=(0, 90, 0)), hub, 0.0, seed))
    a0 = rng.uniform(0, 360)
    for i in range(spokes):
        a = math.radians(a0 + 360.0 * i / spokes)
        d = (0.0, math.cos(a), math.sin(a))
        r0, r1 = hub_r * 0.8, radius - fel * 0.6
        sp = shapes.sweep(shapes.rect_section(0.05, 0.036, 0.01), [(0, d[1] * r0, d[2] * r0), (0, d[1] * r1, d[2] * r1)], scale=lambda t: 1.0 - 0.3 * t,
                          name=f"{name}_spoke{i}", up=(1, 0, 0))
        shapes.smooth_shade(sp, 40.0)
        parts.append(tint(sp, paint, 0.06, seed + i))
    return parts


def _close_ring(ob):
    """A lathe whose profile is a closed loop leaves the seam between its last and first ring open: bridge it."""
    import bmesh
    return shapes.cleanup(ob, merge=2e-4)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    edges = [e for e in bm.edges if e.is_boundary]
    if edges:
        try:
            bmesh.ops.bridge_loops(bm, edges=edges)
        except Exception:  # noqa: BLE001
            bmesh.ops.holes_fill(bm, edges=edges)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()


def wheelset(asset_id, radius, track, width=0.07, spokes=12, paint="wood", hub_r=0.11, seed=0, axle_r=0.035, tyre="iron", hub="wood_dark"):
    """Two wheels on an axle along X, origin at the axle centre: the contract's `wheelset` part. Returns the joined painted object."""
    parts = []
    for s in (-1, 1):
        ws = wheel(radius, width, spokes, hub_r, 0.2, paint, tyre, hub, seed + (1 if s > 0 else 7), name=f"w{s}")
        for o in ws:
            at(o, (s * track / 2, 0, 0), rot=(0, 0, 0) if s > 0 else (0, 0, 180))
        parts += ws
    ax = rod([(-track / 2 - 0.02, 0, 0), (track / 2 + 0.02, 0, 0)], axle_r, "iron", 8, name="axle")
    parts.append(ax)
    return shapes.join(parts, asset_id)


# ---------------------------------------------------------------- finishing: bake, material, export, review

def _emit_geometry(kind):
    """An emission material that shows world position (x * 0.08 + 0.5) or the world normal (x * 0.5 + 0.5), for EMIT bakes."""
    m = bpy.data.materials.new("_emit_" + kind)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    em = nt.nodes.new("ShaderNodeEmission")
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    vm = nt.nodes.new("ShaderNodeVectorMath")
    vm.operation = "MULTIPLY_ADD"
    k = 0.08 if kind == "position" else 0.5
    vm.inputs[1].default_value = (k, k, k)
    vm.inputs[2].default_value = (0.5, 0.5, 0.5)
    nt.links.new(geo.outputs["Position" if kind == "position" else "Normal"], vm.inputs[0])
    nt.links.new(vm.outputs[0], em.inputs["Color"])
    nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
    return m


def _lin(rgb):
    a = np.asarray(rgb, np.float32)
    return np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4).astype(np.float32)


DIRT, DUST, RUST, MOSS, ALGAE = _lin((0.36, 0.28, 0.19)), _lin((0.66, 0.60, 0.50)), _lin((0.42, 0.20, 0.09)), _lin((0.27, 0.33, 0.13)), _lin((0.13, 0.17, 0.10))
GREY_WOOD, BARE_WOOD = _lin((0.52, 0.50, 0.46)), _lin((0.56, 0.45, 0.32))


def _weather(lin, rough, pos, nrm, cls, ao, wear, valid, strength, foot, seed):
    """What happened here: the weathering of a baked albedo, from the geometry alone (height above the ground, which way a face looks, how
    hidden it is, where its edges are) broken up by 3D noise, so nothing is an even coat. Per kind of surface:
      bare wood   greys where the weather reaches it, stays warm where sheltered; damp and green low down
      paint       chips to the wood at edges and in patches, fades on top, takes dirty rain streaks on its sides
      iron        rusts in its joints and near the ground, dust on top, edges polished by use
      metal       water stains and rust specks (zinc, steel), tarnish in the recesses (brass)
      stone       moss on tops, shaded sides and low down; streaks; pale lichen spots
      cloth       dust on hems and shoes;  hide: mud on the legs and the belly
    foot = "ground" adds splashed earth near z = 0; "water" a dark green band at the waterline; "none" neither."""
    if strength <= 0.0:
        return lin, rough
    v = valid > 0.5
    P = pos[v].astype(np.float32)
    nz_ = sdf.Noise(seed)
    f = lambda q: np.clip(0.5 + 0.95 * nz_.fbm(q.astype(np.float32), 2), 0.0, 1.0).astype(np.float32)  # noqa: E731
    n1 = f(P * 2.1 + 3.0)
    n2 = f(P * 8.5 + 11.0)
    n3 = f(P * np.array([27.0, 27.0, 2.0], np.float32) + 5.0)
    N = nrm[v]
    h = P[:, 2]
    up = np.clip(N[:, 2], 0.0, 1.0)
    side = np.clip(1.0 - np.abs(N[:, 2]) * 1.6, 0.0, 1.0)
    north = np.clip(N[:, 1], 0.0, 1.0)
    low = np.clip(1.0 - h / 0.5, 0.0, 1.0) ** 1.6
    blotch = np.clip((n1 - 0.45) * 3.0, 0.0, 1.0)
    streak = side * np.clip((n3 - 0.52) * 4.0, 0.0, 1.0) * (0.4 + 0.6 * n1)
    occl = np.clip(1.0 - ao[v] * 1.1, 0.0, 1.0)
    wr = wear[v]
    c = np.rint(cls[v] * 10.0).astype(np.int32)
    col = lin[v].copy()
    ro = rough[v].copy()
    W = float(strength)

    def mix(mask, target, amount):
        k = np.clip(amount, 0.0, 1.0)[mask][:, None]
        col[mask] = col[mask] * (1.0 - k) + np.asarray(target, np.float32) * k

    m = c == 1          # bare wood
    if m.any():
        grey = (0.25 + 0.75 * up) * (0.35 + 0.65 * blotch) * (0.55 + 0.45 * ao[v])
        luma = col @ np.array([0.3, 0.55, 0.15], np.float32)
        k = np.clip(0.62 * W * grey, 0, 1)[m][:, None]
        col[m] = col[m] * (1 - k) + (GREY_WOOD * (0.55 + 1.6 * luma[m][:, None])) * k
        mix(m, ALGAE, 0.42 * W * low * n1 * (0.5 + 0.5 * north))
        col[m] *= (1.0 - 0.20 * W * streak[m])[:, None]
    m = c == 2          # painted timber
    if m.any():
        chip = np.clip(wr * 1.5 + (n2 - 0.66) * 2.4 * (0.4 + 0.6 * up), 0.0, 1.0) * np.clip((n2 - 0.34) * 3.0, 0.0, 1.0)
        fade = up * (0.35 + 0.65 * n1)
        luma = col @ np.array([0.3, 0.55, 0.15], np.float32)
        k = np.clip(0.30 * W * fade, 0, 1)[m][:, None]
        col[m] = col[m] * (1 - k) + (luma[m][:, None] * 1.15 + 0.02) * k
        mix(m, BARE_WOOD, 0.85 * W * chip)
        col[m] *= (1.0 - 0.26 * W * streak[m])[:, None]
        ro[m] += 0.16 * W * (fade + chip)[m]
    m = c == 3          # painted iron
    if m.any():
        rust = np.clip(occl * 1.4 + low * 0.55 + (n2 - 0.62) * 1.6, 0.0, 1.0) * (0.3 + 0.7 * n1)
        mix(m, RUST, 0.55 * W * rust)
        mix(m, DUST, 0.24 * W * up * n1 + 0.14 * W * streak)
        k = np.clip(0.35 * wr, 0, 1)[m][:, None]
        col[m] = col[m] * (1 - k) + np.clip(col[m] * 2.4 + 0.04, 0, 1) * k
        ro[m] += 0.22 * W * rust[m]
    m = c == 4          # bright metal
    if m.any():
        col[m] *= (1.0 - 0.30 * W * blotch[m] - 0.35 * W * occl[m])[:, None]
        mix(m, RUST, 0.45 * W * np.clip((n2 - 0.70) * 6.0, 0.0, 1.0) * (0.3 + 0.7 * low))
        col[m] *= (1.0 - 0.22 * W * streak[m])[:, None]
        ro[m] += 0.20 * W * blotch[m]
    m = c == 5          # stone
    if m.any():
        moss = np.clip(up * 0.7 + north * 0.5 + low * 0.6 - 0.35, 0.0, 1.0) * np.clip((n1 - 0.40) * 3.0, 0.0, 1.0)
        mix(m, MOSS, 0.62 * W * moss)
        col[m] *= (1.0 - 0.26 * W * streak[m])[:, None]
        mix(m, DUST * 1.25, 0.32 * W * np.clip((n2 - 0.70) * 6.0, 0.0, 1.0))
    m = c == 6          # cloth, leather, straw
    if m.any():
        mix(m, DUST, 0.42 * W * np.clip(1.0 - h / 0.30, 0.0, 1.0) * (0.45 + 0.55 * n2))
        col[m] *= (1.0 - 0.10 * W * blotch[m])[:, None]
    m = c == 7          # hide, wool, feathers
    if m.any():
        mix(m, DIRT, 0.55 * W * np.clip(1.0 - h / 0.42, 0.0, 1.0) * (0.35 + 0.65 * n2) + 0.22 * W * np.clip(-N[:, 2] - 0.25, 0.0, 1.0) * n1)
    if foot == "ground":
        splash = np.clip(1.0 - h / 0.30, 0.0, 1.0) ** 1.4 * (0.30 + 0.80 * n2)
        mix((c >= 1) & (c <= 5), DIRT, 0.62 * W * splash)
    elif foot == "water":
        band = np.clip(1.0 - np.abs(h - 0.04) / 0.16, 0.0, 1.0) * (0.55 + 0.45 * n2) + np.clip(-h / 0.1, 0.0, 1.0)
        mix(c >= 1, ALGAE, 0.75 * W * band)
    lin = lin.copy()
    rough = rough.copy()
    lin[v] = np.clip(col, 0.0, 1.0)
    rough[v] = np.clip(ro, 0.2, 1.0)
    return lin, rough


@contextlib.contextmanager
def gpu_turn(label="(life bakes)"):
    """One turn at the build PC's shared GPU for all the bakes of a batch: lib.gpulock.turn takes the lock once and one child Blender does every
    bake inside it (integrator, 2026-11-15), so nine bakes are not nine queues and nine Blender starts."""
    import lib.gpulock as gl
    with gl.turn(label=label):
        yield


def _compose(asset_id, low, highs, tex, sculpt, wash, edge, extrusion, ray, prefix="m_", weather=1.0, foot="ground"):
    """Unwrap, bake, paint: one asset on its own (flush() runs the three steps over a batch, with the bakes of all of them in one GPU turn)."""
    st, grain = _prep(asset_id, low, sculpt, tex)
    with gpu_turn():
        B = _bakes(asset_id, low, highs, tex, sculpt, extrusion, ray, grain)
    _paint(asset_id, low, tex, sculpt, wash, edge, prefix, weather, foot, grain, *B)
    return st


def _prep(asset_id, low, sculpt, tex):
    os.makedirs(os.path.join(WORK, asset_id), exist_ok=True)
    shapes.triangulate(low)
    grain = (not sculpt) and len(low.data.uv_layers) > 0 and os.path.exists(GRAIN_TEX)
    if grain:
        src, layer = compat.active_uv_data(low)
        compat.set_uv_data(low, src.copy(), "metres")
        low.data.uv_layers.active = layer
        layer.active_render = True
    elif not low.data.uv_layers:
        low.data.uv_layers.new(name="UVMap")
    st = uv.smart(low, 66.0, 0.012 if tex <= 512 else 0.008)
    return st, grain


EMIT_NUMPY = False      # the attribute and position bakes in numpy instead of five Cycles bakes (wardrobe.py sets it: each GPU bake is a child Blender now)


def _emit_numpy(low, highs, tex):
    """What the five EMIT bakes give, without the GPU: the low mesh's UV triangles rasterised in numpy (world position and normal
    per texel, linear, top row first), and the high sculpt's paint, surf and aux read at the nearest point of its surface (BVH).
    Texels outside the islands are filled from their neighbours as the bake's margin would. Returns {name: [tex, tex, 4]}."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    me = low.data
    me.calc_loop_triangles()
    nt = len(me.loop_triangles)
    tri_loops = np.empty(nt * 3, np.int32)
    me.loop_triangles.foreach_get("loops", tri_loops)
    tri_loops = tri_loops.reshape(nt, 3)
    li = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", li)
    uvl, _ = compat.active_uv_data(low)
    uvl = np.asarray(uvl, np.float64).reshape(-1, 2)
    V = shapes.verts_of(low).astype(np.float64)
    mw = np.array(low.matrix_world, np.float64)
    V = V @ mw[:3, :3].T + mw[:3, 3]
    VN = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("normal", VN)
    VN = VN.reshape(-1, 3).astype(np.float64) @ mw[:3, :3].T
    pos = np.zeros((tex, tex, 3), np.float64)
    nrm = np.zeros((tex, tex, 3), np.float64)
    cov = np.zeros((tex, tex), np.float32)
    for t in range(nt):
        lo3 = tri_loops[t]
        uv3 = uvl[lo3] * tex
        x = uv3[:, 0]
        y = (1.0 - uvl[lo3][:, 1]) * tex                 # row 0 at the top
        x0, x1 = int(max(np.floor(x.min()), 0)), int(min(np.ceil(x.max()), tex - 1))
        y0, y1 = int(max(np.floor(y.min()), 0)), int(min(np.ceil(y.max()), tex - 1))
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-12:
            continue
        a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        c = 1.0 - a - b
        inside = (a >= -1e-4) & (b >= -1e-4) & (c >= -1e-4)
        if not inside.any():
            continue
        vi = li[lo3]
        w = np.stack([a[inside], b[inside], c[inside]], 1)
        rr, cc = (gy[inside] - 0.5).astype(np.int64), (gx[inside] - 0.5).astype(np.int64)
        pos[rr, cc] = w @ V[vi]
        nrm[rr, cc] = w @ VN[vi]
        cov[rr, cc] = 1.0
    n_ = np.linalg.norm(nrm, axis=-1, keepdims=True)
    nrm = np.where(n_ > 1e-8, nrm / np.maximum(n_, 1e-8), 0.0)
    out = {"position": np.clip(pos * 0.08 + 0.5, 0.0, 1.0), "normal": nrm * 0.5 + 0.5}
    # the high's attributes at the nearest point of its surface
    trees = []
    for h in highs:
        hm = h.data
        hm.calc_loop_triangles()
        HV = shapes.verts_of(h).astype(np.float64)
        hw = np.array(h.matrix_world, np.float64)
        HV = HV @ hw[:3, :3].T + hw[:3, 3]
        ht = np.empty(len(hm.loop_triangles) * 3, np.int32)
        hm.loop_triangles.foreach_get("vertices", ht)
        ht = ht.reshape(-1, 3)
        attrs = {}
        for name in ("paint", "surf", "aux"):
            col = np.empty(len(hm.vertices) * 4, np.float32)
            hm.color_attributes[name].data.foreach_get("color", col)
            attrs[name] = col.reshape(-1, 4)
        trees.append((BVHTree.FromPolygons([Vector(v) for v in HV], ht.tolist()), HV, ht, attrs))
    rows, cols = np.nonzero(cov > 0.5)
    P = pos[rows, cols]
    res = {name: np.zeros((tex, tex, 4), np.float32) for name in ("paint", "surf", "aux")}
    best = np.full(len(P), 1e9)
    pick = [None] * len(P)
    for ti, (tree, HV, ht, attrs) in enumerate(trees):
        for i, p in enumerate(P):
            loc, _n, fi, dist = tree.find_nearest(Vector(p))
            if fi is not None and dist < best[i]:
                best[i] = dist
                pick[i] = (ti, fi, loc)
    vals = {name: np.zeros((len(P), 4), np.float32) for name in res}
    for i, pk in enumerate(pick):
        if pk is None:
            continue
        ti, fi, loc = pk
        _t, HV, ht, attrs = trees[ti]
        tv = ht[fi]
        k = tv[int(np.argmin(((HV[tv] - np.array(loc)) ** 2).sum(1)))]      # the face's nearest vertex: paints are per vertex, so no blending across a boundary
        for name in vals:
            vals[name][i] = attrs[name][k]
    for name in res:
        res[name][rows, cols] = vals[name]
    out.update(res)
    for name in list(out):
        a = out[name].astype(np.float32)
        if a.shape[-1] == 3:
            a = np.concatenate([a, np.ones(a.shape[:2] + (1,), np.float32)], -1)
        if name in ("position", "normal"):          # fill as the bake's margin does: from the neighbours (the paints keep their misses at 0: _paint fills them)
            a[..., :3] = img.bleed(a[..., :3], cov)
        out[name] = a
    return out


def _bakes(asset_id, low, highs, tex, sculpt, extrusion, ray, grain):
    """Every Cycles bake of one asset. Call it inside gpu_turn()."""
    d = os.path.join(WORK, asset_id)
    maps = ("normal", "ao", "curvature") if sculpt else ("ao", "edge")
    srcs = highs if sculpt else None
    geo, coords = {}, None
    baked = bake.bake_maps(low, srcs, tex, maps, d, asset_id, ao_samples=48, extrusion=extrusion, ray=ray, margin=8, bevel_radius=0.012)
    if EMIT_NUMPY and sculpt and srcs:
        t0 = time.time()
        geo = _emit_numpy(low, srcs, tex)
        geo["position"], geo["normal"] = geo["position"][..., :3], geo["normal"][..., :3]
        print(f"LIFE emit in numpy {asset_id}: {time.time() - t0:.1f} s", flush=True)
        if grain:
            coords = bake.uv_coords(low, "metres", tex, margin=8)
        return baked, geo, coords
    for name in ("paint", "surf", "aux"):
        em = bake.emit_attribute_material(name)
        geo[name] = bake.bake_one(low, srcs or [], "EMIT", tex, 1, extrusion, ray, 8, None, high_materials=em)
        bpy.data.materials.remove(em)
    for kind in ("position", "normal"):
        em = _emit_geometry(kind)
        geo[kind] = bake.bake_one(low, srcs or [], "EMIT", tex, 1, extrusion, ray, 8, None, high_materials=em)[..., :3]
        bpy.data.materials.remove(em)
    if grain:
        coords = bake.uv_coords(low, "metres", tex, margin=8)
    return baked, geo, coords


def _paint(asset_id, low, tex, sculpt, wash, edge, prefix, weather, foot, grain, baked, geo, coords):
    """The painter's part, in numpy: paint, grain, wash, dry-brush, weathering; then the material."""
    d = os.path.join(WORK, asset_id)
    paint, surf, aux = geo["paint"], geo["surf"], geo["aux"]
    ao = np.clip(baked["ao"]["array"][..., 0], 0.0, 1.0)
    lin = np.clip(paint[..., :3], 0.0, 1.0)
    pos = (geo["position"] - 0.5) / 0.08
    nrm = geo["normal"] * 2.0 - 1.0
    if grain:
        uv.drop_layer(low, "metres")
        g = img.to_lin(img.load(GRAIN_TEX)[..., :3])
        board = np.mod(np.floor(coords[..., 0] / 10.0), 11.0)
        w = 0.125
        t = np.mod(coords[..., 0], 2 * w)
        t = np.where(t < w, t, 2 * w - t)
        pitch = GRAIN_SIZE[0] / 11.0
        tc = np.stack([(board * pitch + 0.02 + t) / GRAIN_SIZE[0], coords[..., 1] / GRAIN_SIZE[1]], -1)
        gs = bake.sample_tiled(g, tc, (1.0, 1.0))[..., :3]
        ratio = gs / np.maximum(g.reshape(-1, 3).mean(0), 1e-4)
        k = np.clip(aux[..., 0:1], 0.0, 1.0)
        lin = np.clip(lin * (1.0 + (ratio - 1.0) * 1.7 * k), 0.0, 1.0)
    # a ray that found no sculpt leaves a black texel: every paint has some roughness, so roughness 0 marks the misses; fill them from their neighbours
    valid = (surf[..., 0] > 0.05).astype(np.float32)
    if valid.min() < 0.5:
        lin = img.bleed(lin, valid)
        surf = np.concatenate([img.bleed(surf[..., :3], valid), surf[..., 3:]], -1)
        ao = np.where(valid > 0.5, ao, 0.7)
    wk = np.clip(surf[..., 2] * 1.5, 0.0, 1.5)
    if sculpt:
        wear, cav = bake.masks_from_curvature(baked["curvature"]["array"])
    else:
        e = np.clip(baked["edge"]["array"][..., 0], 0.0, 1.0)
        wear, cav = e, np.zeros_like(e)
    # the wash: recesses and occluded folds go darker and a little cooler; the dry-brush: convex edges go lighter
    shade = np.clip((cav * 0.75 + np.clip(1.0 - ao * 1.08, 0.0, 1.0) * 0.95) * wash * wk, 0.0, 0.85)
    washed = lin * np.array((0.50, 0.44, 0.48), np.float32) * 0.5
    lin = lin * (1.0 - shade[..., None]) + washed * shade[..., None]
    hi = np.clip(wear * edge, 0.0, 0.6)[..., None]
    lin = lin + (np.clip(lin * 2.1 + 0.07, 0.0, 1.0) - lin) * hi
    rough = np.clip(surf[..., 0] + shade * 0.1 - wear * 0.08, 0.2, 1.0)
    import zlib
    lin, rough = _weather(lin, rough, pos, nrm, aux[..., 1], ao, np.clip(wear, 0.0, 1.0), (surf[..., 0] > 0.05).astype(np.float32), weather, foot,
                          zlib.crc32(asset_id.encode()) % 100000)
    alb = os.path.join(d, asset_id + "_albedo.png")
    img.save(alb, img.to_srgb(np.clip(lin, 0.0, 1.0)))
    orm = os.path.join(d, asset_id + "_orm.png")
    bake.pack_orm(np.clip(0.35 + 0.65 * ao, 0, 1), rough, np.clip(surf[..., 1], 0.0, 1.0), orm)
    mat = export.pbr_material(prefix + asset_id, alb, baked["normal"]["path"] if sculpt else None, orm)
    low.data.materials.clear()
    low.data.materials.append(mat)
    low.data.polygons.foreach_set("material_index", [0] * len(low.data.polygons))
    for name in ("paint", "surf", "aux", "curvature", "_ao"):
        if name in low.data.color_attributes:
            low.data.color_attributes.remove(low.data.color_attributes[name])


def weeds(spots, seed=0, height=0.22, blades=7, name="weeds"):
    """Grass and weeds at the foot of a thing that has stood there a while: tufts of bent blades at (x, y[, scale]) spots, in their own
    `foliage_weeds` slot (Unreal's foliage master tints and sways it; two-sided). About 14 triangles a tuft."""
    rng = random.Random(seed)
    v, f = [], []
    for sp in spots:
        x, y = sp[0], sp[1]
        k = sp[2] if len(sp) > 2 else 1.0
        for _ in range(blades):
            a = rng.uniform(0, 2 * math.pi)
            r0 = rng.uniform(0.0, 0.05) * k
            hh = height * k * rng.uniform(0.55, 1.25)
            out = rng.uniform(0.25, 0.75) * hh
            w = rng.uniform(0.012, 0.022) * k
            bx, by = x + math.cos(a) * r0, y + math.sin(a) * r0
            tx, ty = -math.sin(a) * w, math.cos(a) * w
            n = len(v)
            v += [(bx - tx, by - ty, -0.03), (bx + tx, by + ty, -0.03),
                  (bx + math.cos(a) * out * 0.45 + tx * 0.6, by + math.sin(a) * out * 0.45 + ty * 0.6, hh * 0.62),
                  (bx + math.cos(a) * out * 0.45 - tx * 0.6, by + math.sin(a) * out * 0.45 - ty * 0.6, hh * 0.62),
                  (bx + math.cos(a) * out, by + math.sin(a) * out, hh)]
            f += [(n, n + 1, n + 2, n + 3), (n + 3, n + 2, n + 4)]
    ob = shapes.from_arrays(name, v, f, smooth=True)
    m = bpy.data.materials.get("foliage_weeds")
    if not m:
        m = bpy.data.materials.new("foliage_weeds")
        m.use_nodes = True
        m.use_backface_culling = False
        b = m.node_tree.nodes.get("Principled BSDF")
        b.inputs["Base Color"].default_value = (0.13, 0.24, 0.045, 1.0)
        b.inputs["Roughness"].default_value = 0.9
    ob.data.materials.append(m)
    return ob


def simple_material(name, color, roughness=0.3, emission=0.0, alpha=1.0):
    """An untextured slot for glass_ and emit_ parts (Unreal replaces them by prefix)."""
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*color, 1.0)
    b.inputs["Roughness"].default_value = roughness
    if emission > 0.0:
        b.inputs["Emission Color"].default_value = (*color, 1.0)
        b.inputs["Emission Strength"].default_value = emission
    if alpha < 1.0:
        b.inputs["Alpha"].default_value = alpha
        try:
            b.inputs["Transmission Weight"].default_value = 0.6
        except Exception:  # noqa: BLE001
            pass
    return m


QUEUE = []
BATCH = int(ARGS.get("batch", 8)) if "noreview" in ARGS else 1      # assets baked per GPU turn; with review renders each asset is finished at once


def finish(asset_id, category, low, highs=None, *, tex=512, sculpt=False, wash=1.0, edge=0.5, anchors=None, parts=None, notes="", extra=None,
           ground=True, extras=(), prefix="m_", plan_kind=None, budget=None, smooth=None, check=True, weather=1.0, foot="ground", on_ready=None, cage=None):
    """Bakes, paints, joins untextured extras (glass_, emit_, foliage_ slots), checks and exports. Returns the game mesh object.
      cage      metres the bake's cage stands outside the game mesh (default 1.2 % of the size, 1 to 2 cm)
      on_ready  fn(ob) -> dict or None, called when the textures are on the mesh and before the export: the animated assets pose the mesh,
                bake their vertex textures there and return what goes into the sidecar (the "vat" block)
      low     the game mesh (one object, painted for hard-surface assets)
      highs   the sculpt(s) the bakes read when sculpt=True; they are deleted afterwards
      extras  objects that keep their own simple material slot
    With --noreview the work is queued and done in batches (flush), so the bakes of several assets share one turn at the build PC's GPU."""
    low.name = asset_id
    low.data.name = asset_id
    QUEUE.append(dict(id=asset_id, category=category, low=low, highs=list(highs or []), tex=tex, sculpt=sculpt, wash=wash, edge=edge, anchors=anchors, parts=parts,
                      notes=notes, extra=extra, ground=ground, extras=list(extras), prefix=prefix, plan_kind=plan_kind, budget=budget, smooth=smooth, check=check,
                      weather=weather, foot=foot, on_ready=on_ready, cage=cage))
    if BATCH > 1:
        hide([low] + list(highs or []) + list(extras))
    if len(QUEUE) >= BATCH:
        flush()
    return low


def flush():
    """Finishes every queued asset: unwrap them all (CPU), bake them all in ONE turn at the shared GPU, then paint and export them (CPU)."""
    jobs = QUEUE[:]
    del QUEUE[:]
    if not jobs:
        return
    batch = len(jobs) > 1 or BATCH > 1
    for j in jobs:
        j["t0"] = time.time()
        j["info"] = {"id": j["id"], "category": j["category"]}
        low = j["low"]
        try:
            hide([low], False)
            size = max(shapes.bounds([low])[1] - shapes.bounds([low])[0])
            j["extrusion"] = j.get("cage") or max(0.01, min(0.02, size * 0.012))           # cage: how far outside the game mesh the bake starts looking
            #                                                 (where decimation cut a rounded form short by more than this, the bake finds nothing: a pale patch)
            if j["check"]:
                lo, hi = shapes.bounds([low])
                plan = {"asset": j["id"], "budget_tris": j["budget"] or wb.TRI_CEILING.get(j["category"], 8000),
                        "ground": {"sink_min": -0.002, "sink_max": 0.2},
                        "parts": [{"name": j["id"], "center": list((lo + hi) / 2), "size": list(hi - lo), "attach": "ground" if j["ground"] else "free",
                                   "islands": [1, 9999], "allow_primitive": True, "flat_ok": True, **({"kind": j["plan_kind"]} if j["plan_kind"] else {})}],
                        "thresholds": {"mirror_min": 0.0, "repeat_cv_min": 0.0}}
                low["part"] = j["id"]
                rep = report.check([low], plan, verbose=False)
                j["info"]["report_failed"] = [f for f in rep["failed"]]
                for c in rep["checks"]:
                    if not c["pass"]:
                        print("LIFE check", j["id"], c["check"], str(c["detail"])[:260].replace("\n", " "))
            j["st"], j["grain"] = _prep(j["id"], low, j["sculpt"], j["tex"])
        except Exception as e:  # noqa: BLE001
            traceback.print_exc()
            j["info"]["error"] = repr(e)
        finally:
            if batch:
                hide([low])
    with gpu_turn(f"(life: bakes of {len(jobs)} assets)"):
        for j in jobs:
            if "error" in j["info"]:
                continue
            try:
                hide([j["low"]] + j["highs"], False)
                j["B"] = _bakes(j["id"], j["low"], j["highs"], j["tex"], j["sculpt"], j["extrusion"], 0.12 if j["sculpt"] else j["extrusion"] * 2.5, j["grain"])
            except Exception as e:  # noqa: BLE001
                traceback.print_exc()
                j["info"]["error"] = repr(e)
            finally:
                if batch:
                    hide([j["low"]] + j["highs"])
    for j in jobs:
        info, low = j["info"], j["low"]
        try:
            if "error" not in info:
                hide([low] + j["extras"], False)
                _paint(j["id"], low, j["tex"], j["sculpt"], j["wash"], j["edge"], j["prefix"], j["weather"], j["foot"], j["grain"], *j["B"])
                info["uv"] = {k: (round(v, 3) if isinstance(v, float) else v) for k, v in j["st"].items() if k in ("px_per_m", "uv_coverage", "stretch_p95")}
                if j["smooth"] is not None:
                    shapes.smooth_shade(low, j["smooth"])
                ob = shapes.join([low] + j["extras"], j["id"]) if j["extras"] else low
                if j.get("on_ready"):
                    more = j["on_ready"](ob)
                    if more:
                        j["extra"] = {**(j["extra"] or {}), **more}
                side = wb.export_asset(ob, j["id"], j["category"], anchors=j["anchors"], parts=j["parts"], notes=j["notes"], ground=j["ground"], strict=False, extra=j["extra"])
                info.update(tris=side["tris"], bytes=side["bytes"], problems=side["problems"], seconds=round(time.time() - j["t0"], 1))
        except Exception as e:  # noqa: BLE001
            traceback.print_exc()
            info["error"] = repr(e)
        for h in j["highs"]:
            try:
                shapes.remove(h)
            except Exception:  # noqa: BLE001
                pass
        j.pop("B", None)
        if batch:
            hide([low])
        SUMMARY[j["id"]] = info
        print("LIFE", json.dumps(info))


def write_summary(name="summary.json"):
    flush()
    p = wb.out(name)
    old = {}
    if os.path.exists(p):
        try:
            old = json.load(open(p))
        except Exception:  # noqa: BLE001
            old = {}
    old.update(SUMMARY)
    with open(p, "w") as f:
        json.dump(old, f, indent=1)
    bad = {k: v for k, v in SUMMARY.items() if v.get("error") or v.get("problems") or v.get("report_failed")}
    print(f"LIFE summary: {len(SUMMARY)} assets, {len(bad)} with notes, {time.time() - T0:.0f} s")
    for k, v in bad.items():
        print("  ", k, v.get("error") or "", v.get("problems") or "", v.get("report_failed") or "")


def hide(obs, state=True):
    for o in (obs if isinstance(obs, (list, tuple)) else [obs]):
        o.hide_render = state
        o.hide_viewport = state


def review(obs, name, shots=("far", "near"), figure=True, res=(960, 540), samples=36, **kw):
    """The game-camera review renders of one asset (or a group): <name>_far.jpg, <name>_near.jpg under TTD_OUT/review."""
    obs = obs if isinstance(obs, (list, tuple)) else [obs]
    for s in shots:
        try:
            wb.gamecam(obs, wb.out("review", f"{name}_{s}.jpg"), shot=s, figure=figure, res=res, samples=samples, **kw)
        except Exception:  # noqa: BLE001
            traceback.print_exc()


def reset():
    lib.reset()


SKIP = set()       # ids a build script must leave alone (build_all.py puts the animated ids here, so the static first pass cannot overwrite them)


def guard_animated():
    """Called by the first-pass build scripts (people.py, animals.py, build_all.py): everything alive is animated now and built by
    motion_all.py under the ids the first pass used, so the static versions must not be exported over them. --first-pass lifts the guard
    (for the record only). Returns True when the guard is on."""
    if "first-pass" in ARGS:
        return False
    import actors
    import herd
    SKIP.update({spec["id"] for spec in actors.CAST} | {aid for aid, _ in herd.HERD})
    return True


def only(asset_id):
    """--only=a,b limits a build script to some assets (prefix match)."""
    if asset_id in SKIP:
        return False
    sel = ARGS.get("only")
    if not sel:
        return True
    return any(asset_id.startswith(s) for s in sel.split(","))
