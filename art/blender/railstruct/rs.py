"""railstruct kit: the geometry accumulator, the materials and the building units that every railway structure here is made of.

    from railstruct import rs            (art/blender on sys.path)
    g = rs.Geo(seed=1)
    with g.at((x, y, 0), n=(0, -1, 0)):  # a wall-local frame: x along the wall, y = 0 on its face, +y into the wall, z up
        rs.wall(g, "m_brick", 9.2, -0.12, 5.2, openings=[...])
    ob = g.to_object("station_building_a")

Conventions: metres, Z up, fronts face -Y. Every face carries a material slot, a tint (written to the vertex colour "Col",
which multiplies the base colour, as the asset contract says) and a part name for the geometry report. UVs are a box
projection in world metres divided by the material's tile size, so brick courses line up round every corner.
"""
import math
import os
import random
import sys
from contextlib import contextmanager

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))

import lib  # noqa: E402
from lib import bake, compat, export, img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

# ---------------------------------------------------------------- palette (linear RGB tints)

WHITE = (1.0, 1.0, 1.0)
# Flat slots take their colour from these tints (linear RGB). They were retaken on 2026-11-13 against the photographic
# world library (art/2d/world/index.json, mean_colour): old paint is greyer and darker than a paint chart.
STONE = (1.0, 0.99, 0.97)            # over the limestone textures
STONE_FLAT = (0.27, 0.25, 0.20)      # when a stone slot has no texture
CREAM = (0.40, 0.34, 0.23)
CREAM_LT = (0.50, 0.44, 0.31)        # the library's planks_painted_cream is #B9AC94
GREEN = (0.055, 0.085, 0.055)        # the company's green after years outdoors (wrought_iron_paint is #455242)
GREEN_LT = (0.075, 0.105, 0.070)
BLACK = (0.028, 0.028, 0.030)
OFFWHITE = (0.34, 0.33, 0.30)
SLATE = (0.115, 0.135, 0.175)
SLATE_DK = (0.06, 0.07, 0.09)
CLAY = (0.17, 0.088, 0.058)          # old ridge tiles and pots (roof_tile_clay is #6F5949)
LEAD = (0.20, 0.21, 0.22)
ZINC = (0.16, 0.168, 0.175)
PAVING = (0.92, 0.92, 0.92)          # over the flagstone photograph
BRASS = (0.52, 0.38, 0.15)
COAL = (0.85, 0.85, 0.85)            # over the coal photograph
SOOT = (0.03, 0.028, 0.027)
ENAMEL_BLUE = (0.02, 0.045, 0.15)
ENAMEL_RED = (0.22, 0.03, 0.03)
ENAMEL_GREEN = (0.03, 0.09, 0.05)
TIMBER = (0.13, 0.095, 0.065)        # creosoted
TIMBER_LT = (0.22, 0.195, 0.16)      # the library's timber_weathered is #827B70

# Slots are named by material class, so the shared weathering layer (docs/art/weathering.md) can tell brick from slate
# from painted timber from painted iron. `tex` names a swatch; without it the slot is white and takes its colour from
# the vertex colour.
MATS = {
    "m_brick": dict(color=(0.36, 0.13, 0.075), rough=0.85, tex="brick_rail"),
    "m_ashlar": dict(color=STONE_FLAT, rough=0.8, tex="limestone_ashlar"),            # coursed walling
    "m_ashlar_trim": dict(color=STONE_FLAT, rough=0.8, tex="limestone_plain"),        # dressed stone: quoins, sills, copings, voussoirs
    "m_ashlar_wet": dict(color=STONE_FLAT, rough=0.32, tex="limestone_plain"),        # stone that water runs over (a weir): the engine lays its water on this slot
    "m_cobble_wet": dict(color=(0.17, 0.155, 0.13), rough=0.30, tex="cobblestone"),   # a weir's glacis of pitched setts, under the sheet: the library's worn setts
    "m_stone_rubble": dict(color=STONE_FLAT, rough=0.85, tex="stone_rubble"),         # coursed rubble walling: the library's old limestone wall
    "m_gravel": dict(color=(0.17, 0.15, 0.12), rough=0.9, tex="river_bank_detail"),   # silt and shingle: the library's river margin, close up
    "m_earth": dict(color=(0.20, 0.17, 0.13), rough=0.93, tex="earth_path"),          # made ground behind a wall: the library's trodden earth
    # ---- 2050 (guideway_station_a)
    "m_stone_concrete": dict(color=(0.26, 0.255, 0.245), rough=0.82, tex="concrete_2050"),      # fair-faced concrete; weathers as the ashlar class (crust, streaks, lichen)
    "m_plaster": dict(color=(0.6, 0.58, 0.52), rough=0.88, tex="plaster_cream"),                    # render: the library's old limewashed render (deco white)
    "m_stone_concrete_white": dict(color=(0.7, 0.69, 0.66), rough=0.6, tex="concrete_white_2045"),   # smooth white precast concrete (2045)
    "m_stone_concrete_board": dict(color=(0.3, 0.3, 0.29), rough=0.85, tex="concrete_board_1965"),   # board-marked concrete (1965)
    "m_paving_2050": dict(color=(0.33, 0.32, 0.30), rough=0.6, tex="floor_2050"),               # platform and concourse floor slabs, fifteen years walked on
    "m_timber_boards": dict(color=(0.22, 0.195, 0.16), rough=0.8, tex="timber_weathered"),      # glulam and cladding: the library's weathered boards
    "foliage_roofgarden": dict(color=(0.16, 0.18, 0.07), rough=0.95, tex="meadow_flowers_detail"),   # a flowering green roof: the library's hay meadow, close up
    "m_solar": dict(color=WHITE, rough=0.16),                                         # photovoltaic glass
    "glass_clear": dict(color=(0.10, 0.13, 0.13), rough=0.03, alpha=0.28),            # free-standing glass you see THROUGH (screens, balustrades, lift shafts, shop fronts)
    "m_steel": dict(color=WHITE, rough=0.38, metal=0.9),                              # stainless, galvanised and anodised metal
    "m_cloth": dict(color=WHITE, rough=0.9),                                          # awnings and parasols
    "emit_led": dict(color=(0.92, 0.95, 1.0), rough=0.3),                             # LED lighting
    "emit_screen": dict(color=(1.0, 0.62, 0.18), rough=0.3),                          # the lit rows of a departure display
    "m_paving": dict(color=(0.20, 0.18, 0.15), rough=0.85, tex="paving_flagstone"),   # flags: the library's York stone
    "m_roof_slate": dict(color=(0.14, 0.14, 0.15), rough=0.62, tex="roof_slate"),      # the library's old Welsh slate roof
    "m_roof_clay": dict(color=WHITE, rough=0.86),                                     # ridge tiles, chimney pots
    "m_lead": dict(color=WHITE, rough=0.7),                                           # lead and zinc sheet
    "m_timber": dict(color=WHITE, rough=0.86),                                        # bare and creosoted timber
    "m_paint_timber": dict(color=WHITE, rough=0.45),                                  # painted joinery
    "m_iron_paint": dict(color=WHITE, rough=0.42),                                    # painted cast and wrought iron
    "m_iron": dict(color=WHITE, rough=0.5, metal=0.6),                                # bare iron and steel
    "m_brass": dict(color=WHITE, rough=0.32, metal=1.0),
    "m_enamel": dict(color=WHITE, rough=0.2),
    "m_signs_1890": dict(color=WHITE, rough=0.3, tex="signs_1890"),     # the town's sign atlas (art/blender/town/town_signs.py): real enamel signs
    "m_coal": dict(color=(0.055, 0.055, 0.055), rough=0.45, tex="coal"),
    "m_road": dict(color=(0.20, 0.185, 0.165), rough=0.9),
    "glass_window": dict(color=(0.015, 0.022, 0.03), rough=0.04),
    "glass_water": dict(color=(0.018, 0.032, 0.026), rough=0.05),
    "emit_lamp": dict(color=(1.0, 0.78, 0.42), rough=0.3),
    "foliage_weeds": dict(color=WHITE, rough=0.9),
    "nosnow_dark": dict(color=WHITE, rough=0.9),
    "nosnow_paint": dict(color=WHITE, rough=0.45),
    "nosnow_brick": dict(color=(0.36, 0.13, 0.075), rough=0.85, tex="brick_rail"),
    "nosnow_ashlar_trim": dict(color=STONE_FLAT, rough=0.8, tex="limestone_plain"),
    "nosnow_ashlar": dict(color=STONE_FLAT, rough=0.8, tex="limestone_ashlar"),
}
# the generators say what a thing is finished like; this says which slot that is
ROUTE = {"m_stone": "m_ashlar_trim", "nosnow_stone": "nosnow_ashlar_trim", "m_slate": "m_roof_slate", "m_metal": "m_brass"}


def route(mat, tint, iron=False):
    if mat == "m_paint":
        return "m_iron_paint" if iron else "m_paint_timber"
    if mat == "m_matte":            # matt things, told apart by what colour they are
        r, g_, b = tint[0], tint[1], tint[2]
        if r > 2.2 * g_:
            return "m_roof_clay"
        if r > 1.25 * b:
            return "m_timber"
        return "m_lead"
    return ROUTE.get(mat, mat)


def _iron(fn):
    """Everything painted inside this builder is painted iron, not painted timber."""
    def wrapped(g, *a, **k):
        old = g._iron
        g._iron = True
        try:
            return fn(g, *a, **k)
        finally:
            g._iron = old
    wrapped.__doc__, wrapped.__name__ = fn.__doc__, fn.__name__
    return wrapped


# Textured slots. `world` names a texture of the shared world library (art/2d/world, built on the build PC into C:\ttd\textures\world):
# the walls here are the same brick and ashlar as the village's. `tex` is this area's own swatch, used for what the library
# does not have (dressed stone without joints) and as the fall-back when the library is not there.
TEX_SRC = {"brick_rail": "swatch_brick_rail", "limestone_plain": "swatch_limestone_plain", "limestone_ashlar": "swatch_limestone_ashlar",
           "concrete_2050": "swatch_concrete_2050", "floor_2050": "swatch_floor_2050", "concrete_white_2045": "swatch_concrete_white_2045",
           "concrete_board_1965": "swatch_concrete_board_1965"}
TEX_OPTS = {"brick_rail": dict(normal=1.3, rough=(0.86, -0.06, 0.03)), "limestone_plain": dict(normal=0.22, rough=(0.82, -0.05, 0.03)),
            "limestone_ashlar": dict(normal=1.1, rough=(0.82, -0.06, 0.03))}
TEX_TILE = {"brick_rail": 2.25, "limestone_plain": 1.5, "limestone_ashlar": 2.4, "concrete_2050": 2.4, "floor_2050": 2.4}
TEX_OPTS.update({"concrete_2050": dict(normal=0.5, rough=(0.80, -0.05, 0.03)), "floor_2050": dict(normal=0.8, rough=(0.58, -0.08, 0.04))})
TEX_TILE.update({"concrete_white_2045": 2.4, "concrete_board_1965": 2.4})
TEX_OPTS.update({"concrete_white_2045": dict(normal=0.35, rough=(0.62, -0.05, 0.03)), "concrete_board_1965": dict(normal=1.1, rough=(0.84, -0.05, 0.03))})
WORLD = {"brick_rail": "brick_red", "limestone_ashlar": "limestone_ashlar", "roof_slate": "roof_slate", "paving_flagstone": "paving_flagstone",
         "coal": "coal", "cobblestone": "cobblestone", "stone_rubble": "stone_rubble", "river_bank_detail": "river_bank_detail", "earth_path": "earth_path",
         "timber_weathered": "timber_weathered", "meadow_flowers_detail": "meadow_flowers_detail",
         "plaster_cream": "plaster_cream"}                                                             # texture -> the world photograph used for it
MATCH = {"limestone_plain": "limestone_ashlar"}                                     # own swatch -> world texture whose colour it is levelled to
WORLD_LIB = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")
TEX_DIR = os.path.join(lib.ROOT, "art", "work", "railstruct", "tex")
_tex_cache = {}
_world_index = None
USED_TEXTURES = {}          # slot texture -> where it came from, for the asset log


def world_entry(name):
    """The world library's index entry for a texture, or None when the library (or the texture) is not there."""
    global _world_index
    if _world_index is None:
        try:
            import json
            with open(os.path.join(WORLD_LIB, "index.json"), encoding="utf-8") as f:
                _world_index = {e["name"]: e for e in json.load(f)["textures"]}
        except Exception as e:  # noqa: BLE001
            print("texture: no world library at", WORLD_LIB, repr(e))
            _world_index = {}
    e = _world_index.get(name)
    if e and all(os.path.exists(os.path.join(WORLD_LIB, e["files"][k])) for k in ("albedo", "normal", "orm")):
        return e
    return None


def _hex_lin(h):
    c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5)], np.float32)
    return img.to_lin(c)


def texture_set(name):
    """The three maps of a textured slot and the metres one tile covers: (albedo, normal, ORM, (tile_u, tile_v)), or None.
    From the shared world library when it has the texture; otherwise this area's GPT swatch, processed once (delight,
    heal the seams, grade, derive normal and roughness)."""
    if name in _tex_cache:
        return _tex_cache[name]
    res = None
    if name.startswith("signs_"):          # a town sign atlas (UVs are atlas UVs, so one tile covers 1 x 1)
        town = os.path.join(lib.ROOT, "art", "blender", "town")
        if town not in sys.path:
            sys.path.append(town)
        try:
            import town_signs
            alb = town_signs.build(name)
            os.makedirs(TEX_DIR, exist_ok=True)
            n_, o_ = os.path.join(TEX_DIR, "flat_n.png"), os.path.join(TEX_DIR, "flat_orm_r03.png")
            if not os.path.exists(n_):
                img.save(n_, np.ones((8, 8, 3), np.float32) * np.array((0.5, 0.5, 1.0), np.float32))
            if not os.path.exists(o_):
                img.save(o_, np.ones((8, 8, 3), np.float32) * np.array((1.0, 0.3, 0.0), np.float32))
            res = (alb, n_, o_, (1.0, 1.0))
            USED_TEXTURES[name] = "town/" + name + " (2d's sign sheets)"
        except Exception as e:  # noqa: BLE001
            print("texture:", name, "sign atlas failed:", e)
        _tex_cache[name] = res
        return res
    we = world_entry(WORLD[name]) if name in WORLD else None
    if we:
        res = tuple(os.path.join(WORLD_LIB, we["files"][k]) for k in ("albedo", "normal", "orm")) + ((float(we["covers_m"][0]), float(we["covers_m"][1])),)
        USED_TEXTURES[name] = "world/" + WORLD[name]
        print("texture:", name, "-> world library", WORLD[name], we["covers_m"])
    elif name in TEX_SRC:
        src = os.path.join(lib.ROOT, "art", "2d", "railstruct", TEX_SRC[name], name + ".png")
        if os.path.exists(src):
            os.makedirs(TEX_DIR, exist_ok=True)
            me = world_entry(MATCH[name]) if name in MATCH else None
            tag = ("p1m" + me["mean_colour"].strip("#")) if (me and me.get("mean_colour")) else "v5"
            a, n, o = (os.path.join(TEX_DIR, f"{name}_{tag}_{k}.png") for k in ("a", "n", "orm"))
            if not (os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(src)):
                import asset_textures as tex
                opts = TEX_OPTS[name]
                rgb = img.load(src)[..., :3]
                alb, nrm, r, h, info = tex.process_swatch(rgb, TEX_TILE[name], 1024, opts["normal"], opts["rough"])
                print("texture:", name, info["seam_before"], "->", info["seam_after"], info["gates"])
                # grade the swatch into the key art's palette (maps derived from the GPT image, nothing painted)
                lum = alb.mean(-1, keepdims=True)
                if tag != "v5":          # level the dressed stone to the world library's limestone, so trim and walling are one stone
                    lin = img.to_lin(alb)
                    lin = lin * (_hex_lin(me["mean_colour"]) / np.maximum(lin.reshape(-1, 3).mean(0), 1e-4)) * 1.06
                    alb = np.clip(img.to_srgb(lin), 0.0, 1.0)
                elif name.startswith("limestone"):
                    alb = np.clip((lum + (alb - lum) * 0.80) * np.array([1.04, 1.02, 0.985], np.float32), 0.0, 1.0)
                elif name.endswith(("_2050", "_2045", "_1965")):
                    pass                                         # a photograph: kept as it is
                else:
                    alb = np.clip((lum + (alb - lum) * 0.90) * np.array([0.93, 0.90, 0.90], np.float32), 0.0, 1.0)
                img.save(a, alb)
                img.save(n, nrm)
                bake.pack_orm(1.0, r, 0.0, o)
            res = (a, n, o, (TEX_TILE[name], TEX_TILE[name]))
            USED_TEXTURES[name] = "railstruct/" + TEX_SRC[name] + ("" if tag == "v5" else " levelled to world/" + MATCH[name])
        else:
            print("texture:", name, "is not there yet, the slot stays a flat colour")
    else:
        print("texture:", name, "is not in the world library on this machine, the slot stays a flat colour")
    _tex_cache[name] = res
    return res


def slot_tile(slot):
    """Metres covered by one tile of a slot's texture, (u, v); (1, 1) for flat slots."""
    spec = MATS[slot]
    if spec.get("tex"):
        t = texture_set(spec["tex"])
        if t:
            return t[3]
    return (1.0, 1.0)


def material(name):
    """The slot's material: glTF-exportable (texture or colour straight into the Principled BSDF). preview_tints() adds the
    vertex-colour multiply for Cycles."""
    m = bpy.data.materials.get(name)
    if m:
        return m
    spec = MATS[name]
    tex = texture_set(spec["tex"]) if spec.get("tex") else None
    if tex:
        m = export.pbr_material(name, tex[0], tex[1], tex[2], spec["rough"])
    else:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        m.use_backface_culling = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*spec["color"], 1.0)
        b.inputs["Roughness"].default_value = spec["rough"]
        b.inputs["Metallic"].default_value = spec.get("metal", 0.0)
        if name.startswith("glass_"):
            b.inputs["Specular IOR Level"].default_value = 1.0
        if spec.get("alpha") is not None:                 # see-through: exported as alpha blend
            b.inputs["Alpha"].default_value = spec["alpha"]
            for attr, val in (("surface_render_method", "BLENDED"), ("blend_method", "BLEND")):
                try:
                    setattr(m, attr, val)
                except Exception:  # noqa: BLE001  (the name differs between versions)
                    pass
    if name.startswith("foliage_"):
        m.use_backface_culling = False
    m.diffuse_color = (*spec["color"], 1.0)
    return m


def preview_tints(on=True):
    """Cycles shows vertex colours only if the material multiplies them in; the glTF exporter wants the plain link. Call
    preview_tints(True) before review renders and preview_tints(False) before an export."""
    for name in MATS:
        m = bpy.data.materials.get(name)
        if not m or not m.use_nodes:
            continue
        nt = m.node_tree
        b = nt.nodes.get("Principled BSDF")
        mix = nt.nodes.get("rs_tint")
        if on and not mix:
            mix = nt.nodes.new("ShaderNodeMix")
            mix.name = "rs_tint"
            mix.data_type = "RGBA"
            mix.blend_type = "MULTIPLY"
            mix.inputs[0].default_value = 1.0
            col = nt.nodes.new("ShaderNodeVertexColor")
            col.name = "rs_col"
            col.layer_name = "Col"
            sock = b.inputs["Base Color"]
            if sock.is_linked:
                nt.links.new(sock.links[0].from_socket, mix.inputs[6])
            else:
                mix.inputs[6].default_value = sock.default_value[:]
            nt.links.new(col.outputs["Color"], mix.inputs[7])
            nt.links.new(mix.outputs[2], sock)
        elif not on and mix:
            sock = b.inputs["Base Color"]
            src = mix.inputs[6].links[0].from_socket if mix.inputs[6].is_linked else None
            nt.nodes.remove(mix)
            nt.nodes.remove(nt.nodes["rs_col"])
            if src:
                nt.links.new(src, sock)


# ---------------------------------------------------------------- the accumulator

def frame(origin=(0, 0, 0), n=None, rot_z=0.0):
    """A 4x4 frame. With n (a horizontal outward normal): x runs along the wall (left to right seen from outside), +y goes
    into the wall, z is up. Otherwise a rotation of rot_z degrees about Z."""
    M = np.eye(4)
    if n is not None:
        n = np.asarray(n, float)
        n = n / np.linalg.norm(n)
        x = np.cross((0, 0, 1), n)
        M[:3, 0], M[:3, 1], M[:3, 2] = x, -n, (0, 0, 1)
    elif rot_z:
        a = math.radians(rot_z)
        M[:3, 0], M[:3, 1] = (math.cos(a), math.sin(a), 0), (-math.sin(a), math.cos(a), 0)
    M[:3, 3] = origin
    return M


def frame_axes(origin, x, y, z):
    M = np.eye(4)
    M[:3, 0], M[:3, 1], M[:3, 2], M[:3, 3] = x, y, z, origin
    return M


class Geo:
    def __init__(self, seed=0, period_y=None):
        self.period_y = period_y      # kit modules that chain along Y: textures repeat a whole number of times in this length
        self.fuv = []
        self.verts = []
        self.nv = 0
        self.faces = []
        self.fmat = []
        self.ftint = []
        self.fsmooth = []
        self.fpart = []
        self.fuvo = []
        self.fadd = []
        self.falpha = []
        self.nadd = 0
        self._iron = False
        self.M = np.eye(4)
        self.rng = random.Random(seed)
        self.part = "body"
        self.anchors = {}

    # ---- frames
    @contextmanager
    def at(self, origin=(0, 0, 0), n=None, rot_z=0.0, M=None):
        old = self.M
        self.M = old @ (M if M is not None else frame(origin, n, rot_z))
        try:
            yield self
        finally:
            self.M = old

    @contextmanager
    def group(self, part):
        old = self.part
        self.part = part
        try:
            yield self
        finally:
            self.part = old

    def world(self, p):
        return (self.M[:3, :3] @ np.asarray(p, float)) + self.M[:3, 3]

    def anchor(self, name, p):
        self.anchors[name] = [round(float(x), 4) for x in self.world(p)]

    def jit(self, tint, amount=0.06, hue=0.0):
        """A tint with its value moved by +-amount (and each channel by +-hue): no two blocks alike."""
        k = 1.0 + self.rng.uniform(-amount, amount)
        return tuple(max(0.0, c * k * (1.0 + self.rng.uniform(-hue, hue))) for c in tint)

    # ---- raw adds
    def add(self, mat, verts, faces, tint=WHITE, smooth=False, uvo=None, alpha=None, uv=None):
        """alpha: wind sway per corner of each face for foliage_ slots (0 = rigid, the default everywhere else)."""
        mat = route(mat, tint, self._iron)
        v = np.asarray(verts, float).reshape(-1, 3)
        w = v @ self.M[:3, :3].T + self.M[:3, 3]
        flip = np.linalg.det(self.M[:3, :3]) < 0
        base = self.nv
        self.verts.append(w)
        self.nv += len(w)
        if uvo is None:
            uvo = (self.rng.random(), self.rng.random()) if mat in ("m_ashlar_trim", "nosnow_ashlar_trim", "m_paving") else (0.0, 0.0)
        self.nadd += 1
        for fi, f in enumerate(faces):
            self.fadd.append(self.nadd)
            self.falpha.append(None if alpha is None else tuple(reversed(alpha[fi])) if flip else tuple(alpha[fi]))
            self.fuv.append(None if uv is None else tuple(reversed(uv[fi])) if flip else tuple(uv[fi]))
            f = tuple(base + i for i in (reversed(f) if flip else f))
            self.faces.append(f)
            self.fmat.append(mat)
            self.ftint.append(tint)
            self.fsmooth.append(smooth)
            self.fpart.append(self.part)
            self.fuvo.append(uvo)

    def poly(self, mat, pts, toward=None, tint=WHITE, smooth=False, uvo=None):
        """One polygon, wound so that its normal points along `toward` (a local direction)."""
        p = np.asarray(pts, float)
        f = list(range(len(p)))
        if toward is not None:
            nrm = np.zeros(3)
            for i in range(len(p)):
                nrm += np.cross(p[i], p[(i + 1) % len(p)])
            if np.dot(nrm, toward) < 0:
                f.reverse()
        self.add(mat, p, [f], tint, smooth, uvo)

    def convex(self, mat, verts, faces, tint=WHITE, smooth=False, uvo=None):
        """A convex solid: every face is wound to point away from the centroid."""
        v = np.asarray(verts, float)
        c = v.mean(0)
        out = []
        for f in faces:
            p = v[list(f)]
            nrm = np.zeros(3)
            for i in range(len(p)):
                nrm += np.cross(p[i] - c, p[(i + 1) % len(p)] - c)
            out.append(tuple(f) if np.dot(nrm, p.mean(0) - c) >= 0 else tuple(reversed(f)))
        self.add(mat, v, out, tint, smooth, uvo)

    # ---- primitives
    def box(self, mat, lo, hi, ch=0.0, tint=WHITE, jit=0.0, warp=None, smooth=False, uvo=None, skip=(), grow=True):
        """An axis-aligned box in the current frame with every edge chamfered by ch (a real bevel that catches the sun).
        warp(verts) -> verts bends it (voussoirs, battered blocks). skip: main faces to leave out, of "-x +x -y +y -z +z"."""
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float)
        if jit:
            tint = self.jit(tint, jit)
        if grow:
            # every block is 1.5 to 3 mm oversize, each by its own amount: stacked and abutting pieces bed into one another
            # instead of lying face on face (no coincident faces to flicker), and no two courses are quite level
            e = np.array([self.rng.uniform(0.0015, 0.003) for _ in range(6)])
            lo, hi = lo - e[:3], hi + e[3:]
        c = min(ch, 0.45 * float((hi - lo).min()))
        if c <= 1e-5:
            v = np.array([[(lo[0], hi[0])[i], (lo[1], hi[1])[j], (lo[2], hi[2])[k]] for i in (0, 1) for j in (0, 1) for k in (0, 1)])
            fs = {"-x": (0, 1, 3, 2), "+x": (4, 6, 7, 5), "-y": (0, 4, 5, 1), "+y": (2, 3, 7, 6), "-z": (0, 2, 6, 4), "+z": (1, 5, 7, 3)}
            faces = [f for k, f in fs.items() if k not in skip]
        else:
            v = []
            for i in (0, 1):
                for j in (0, 1):
                    for k in (0, 1):
                        X, Y, Z = (lo[0], hi[0])[i], (lo[1], hi[1])[j], (lo[2], hi[2])[k]
                        sx, sy, sz = (1, -1)[i] * c, (1, -1)[j] * c, (1, -1)[k] * c
                        v += [(X, Y + sy, Z + sz), (X + sx, Y, Z + sz), (X + sx, Y + sy, Z)]
            v = np.array(v)

            def vid(i, j, k, a):
                return 3 * (i * 4 + j * 2 + k) + a

            loop = ((0, 0), (1, 0), (1, 1), (0, 1))
            faces = []
            for s, key in ((0, "-x"), (1, "+x")):
                if key not in skip:
                    faces.append(tuple(vid(s, j, k, 0) for j, k in loop))
            for s, key in ((0, "-y"), (1, "+y")):
                if key not in skip:
                    faces.append(tuple(vid(i, s, k, 1) for i, k in loop))
            for s, key in ((0, "-z"), (1, "+z")):
                if key not in skip:
                    faces.append(tuple(vid(i, j, s, 2) for i, j in loop))
            for j in (0, 1):
                for k in (0, 1):
                    faces.append((vid(0, j, k, 1), vid(1, j, k, 1), vid(1, j, k, 2), vid(0, j, k, 2)))
            for i in (0, 1):
                for k in (0, 1):
                    faces.append((vid(i, 0, k, 0), vid(i, 1, k, 0), vid(i, 1, k, 2), vid(i, 0, k, 2)))
            for i in (0, 1):
                for j in (0, 1):
                    faces.append((vid(i, j, 0, 0), vid(i, j, 1, 0), vid(i, j, 1, 1), vid(i, j, 0, 1)))
            for i in (0, 1):
                for j in (0, 1):
                    for k in (0, 1):
                        faces.append((vid(i, j, k, 0), vid(i, j, k, 1), vid(i, j, k, 2)))
        if warp is not None:
            v = np.asarray(warp(v), float)
        self.convex(mat, v, faces, tint, smooth, uvo)

    def tile(self, mat, x0, y0, x1, y1, z, ch=0.012, tint=WHITE, jit=0.0):
        """A paving slab seen from above only: its top, and a chamfer down to the joint."""
        if jit:
            tint = self.jit(tint, jit)
        v = [(x0, y0, z - ch), (x1, y0, z - ch), (x1, y1, z - ch), (x0, y1, z - ch),
             (x0 + ch, y0 + ch, z), (x1 - ch, y0 + ch, z), (x1 - ch, y1 - ch, z), (x0 + ch, y1 - ch, z)]
        self.add(mat, v, [(4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], tint)

    def prism(self, mat, poly, t0, t1, axis="y", tint=WHITE, jit=0.0, caps=True, smooth=False, uvo=None):
        """A polygon extruded along an axis. axis "y": poly is (x, z); "x": poly is (y, z); "z": poly is (x, y)."""
        if jit:
            tint = self.jit(tint, jit)
        p = np.asarray(poly, float)
        n = len(p)
        area = 0.5 * sum(p[i][0] * p[(i + 1) % n][1] - p[(i + 1) % n][0] * p[i][1] for i in range(n))
        lo, hi = min(t0, t1), max(t0, t1)

        def pt(a, b, t):
            return {"y": (a, t, b), "x": (t, a, b), "z": (a, b, t)}[axis]

        v = [pt(a, b, lo) for a, b in p] + [pt(a, b, hi) for a, b in p]
        faces = [(((i + 1) % n), i, n + i, n + (i + 1) % n) for i in range(n)]
        if caps:
            faces += [tuple(range(n)), tuple(reversed(range(n, 2 * n)))]
        flip = (area < 0) != (axis != "y")
        if flip:
            faces = [tuple(reversed(f)) for f in faces]
        self.add(mat, v, faces, tint, smooth, uvo)

    def lathe(self, mat, profile, seg=12, center=(0, 0, 0), tint=WHITE, axis="z", smooth=True, arc=None):
        """A surface of revolution: profile [(r, z)] bottom to top; r = 0 makes a pole. axis "z" (default), "x" or "y" lays
        it down. arc = (a0, a1) in degrees for a part turn (open ends)."""
        full = arc is None
        a0, a1 = (0.0, 360.0) if full else arc
        cols = seg if full else seg + 1
        ang = [math.radians(a0 + (a1 - a0) * j / seg) for j in range(cols)]
        v, rings = [], []
        for r, z in profile:
            if r < 1e-6:
                rings.append([len(v)])
                v.append((0.0, 0.0, z))
            else:
                rings.append(list(range(len(v), len(v) + cols)))
                v += [(r * math.cos(a), r * math.sin(a), z) for a in ang]
        faces = []
        for i in range(len(profile) - 1):
            a, b = rings[i], rings[i + 1]
            if len(a) == 1 and len(b) == 1:
                continue
            for j in range(seg if full else cols - 1):
                j1 = (j + 1) % cols
                if len(a) == 1:
                    faces.append((a[0], b[j1], b[j]))
                elif len(b) == 1:
                    faces.append((a[j], a[j1], b[0]))
                else:
                    faces.append((a[j], a[j1], b[j1], b[j]))
        v = np.array(v)
        if axis == "x":
            v = np.stack([v[:, 2], v[:, 0], v[:, 1]], 1)
        elif axis == "y":
            v = np.stack([v[:, 1], v[:, 2], v[:, 0]], 1)
        v = v + np.asarray(center, float)
        self.add(mat, v, faces, tint, smooth)

    def sweep(self, mat, section, path, closed=False, caps=True, tint=WHITE, smooth=True, up=(0, 0, 1)):
        """A closed CCW 2D section [(side, up)] carried along a 3D path (parallel transport, no twist)."""
        P = np.asarray(path, float)
        n, m = len(P), len(section)
        tan = np.zeros_like(P)
        for i in range(n):
            a = P[(i - 1) % n] if (closed or i > 0) else P[i]
            b = P[(i + 1) % n] if (closed or i < n - 1) else P[i]
            d = b - a
            tan[i] = d / max(np.linalg.norm(d), 1e-9)
        ref = np.asarray(up, float)
        if abs(np.dot(ref, tan[0])) > 0.95:
            ref = np.array((1.0, 0, 0)) if abs(tan[0][0]) < 0.9 else np.array((0, 1.0, 0))
        side = np.cross(ref, tan[0])
        side /= np.linalg.norm(side)
        v = []
        S = np.asarray(section, float)
        for i in range(n):
            if i:
                side = side - tan[i] * np.dot(side, tan[i])
                side /= max(np.linalg.norm(side), 1e-9)
            upv = np.cross(tan[i], side)
            v.append(P[i] + S[:, 0:1] * side + S[:, 1:2] * upv)
        v = np.concatenate(v, 0)
        faces = []
        for i in range(n if closed else n - 1):
            i1 = (i + 1) % n
            for j in range(m):
                j1 = (j + 1) % m
                faces.append((i * m + j, i * m + j1, i1 * m + j1, i1 * m + j))
        if caps and not closed:
            faces.append(tuple(reversed(range(m))))
            faces.append(tuple((n - 1) * m + j for j in range(m)))
        self.add(mat, v, faces, tint, smooth)

    # ---- out
    def to_objects(self, name, by_part=False, shade=None):
        """One mesh object (or one per part, for the geometry report): slots, tints as the colour attribute "Col", box UVs in
        tiles, smooth groups. shade(points (N, 3), normals (N, 3)) -> (N,) multiplies the tints per face corner."""
        V = np.concatenate(self.verts, 0) if self.verts else np.zeros((0, 3))
        parts = sorted(set(self.fpart)) if by_part else [None]
        obs = []
        for part in parts:
            idx = [i for i in range(len(self.faces)) if part is None or self.fpart[i] == part]
            used = sorted(set(k for i in idx for k in self.faces[i]))
            remap = {k: j for j, k in enumerate(used)}
            v = V[used]
            faces = [tuple(remap[k] for k in self.faces[i]) for i in idx]
            me = bpy.data.meshes.new(name if part is None else f"{name}.{part}")
            me.from_pydata(v.tolist(), [], faces)
            slots = []
            for i in idx:
                if self.fmat[i] not in slots:
                    slots.append(self.fmat[i])
            for s in slots:
                me.materials.append(material(s))
            me.polygons.foreach_set("material_index", [slots.index(self.fmat[i]) for i in idx])
            me.polygons.foreach_set("use_smooth", [bool(self.fsmooth[i]) for i in idx])
            me.update()
            # per-corner data
            nl = len(me.loops)
            lv = np.empty(nl, np.int32)
            me.loops.foreach_get("vertex_index", lv)
            tot = np.empty(len(faces), np.int32)
            me.polygons.foreach_get("loop_total", tot)
            fn = np.empty(len(faces) * 3, np.float64)
            me.polygons.foreach_get("normal", fn)
            fn = np.repeat(fn.reshape(-1, 3), tot, 0)
            P = v[lv]
            starts = np.concatenate([[0], np.cumsum(tot)[:-1]])
            tint = np.repeat(np.array([self.ftint[i] for i in idx], np.float64), tot, 0)
            if shade is not None:
                mats = np.repeat(np.array([self.fmat[i] for i in idx], dtype=object), tot)
                k = np.asarray(shade(P, fn, mats, tint), np.float64)
                tint = tint * (k[:, None] if k.ndim == 1 else k)
            alpha = np.zeros(nl)
            starts = np.concatenate([[0], np.cumsum(tot)[:-1]])
            for j, i in enumerate(idx):
                if self.falpha[i] is not None:
                    alpha[starts[j]:starts[j] + tot[j]] = self.falpha[i]
            col = np.concatenate([tint, alpha[:, None]], 1).astype(np.float32)
            ca = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
            ca.data.foreach_set("color", col.ravel())
            me.color_attributes.active_color = ca
            me.color_attributes.render_color_index = 0
            # box UVs in metres / tile
            tiles = {m_: slot_tile(m_) for m_ in slots}
            tile = np.repeat(np.array([tiles[self.fmat[i]] for i in idx], np.float64), tot, 0)
            uvo = np.repeat(np.array([self.fuvo[i] for i in idx], np.float64), tot, 0)
            # walls of any heading: u runs along the wall's own horizontal direction (z x n), v is height, so courses stay level
            # and a bond is not squashed on a wing wall set at an angle; everything flatter than 60 degrees is mapped from above
            vert = np.abs(fn[:, 2]) < 0.5
            tx, ty = -fn[:, 1], fn[:, 0]
            nrm = np.maximum(np.sqrt(tx * tx + ty * ty), 1e-9)
            u = np.where(vert, (P[:, 0] * tx + P[:, 1] * ty) / nrm, P[:, 0])
            w = np.where(vert, P[:, 2], P[:, 1])
            if self.period_y:        # a kit module: along Y the texture repeats a whole number of times in one module
                pu = self.period_y / np.maximum(np.round(self.period_y / tile[:, 0]), 1.0)
                pv = self.period_y / np.maximum(np.round(self.period_y / tile[:, 1]), 1.0)
                along = vert & (np.abs(ty / nrm) > 0.9)
                tile = np.stack([np.where(along, pu, tile[:, 0]), np.where(~vert, pv, tile[:, 1])], 1)
            uv = np.stack([u / tile[:, 0] + uvo[:, 0], w / tile[:, 1] + uvo[:, 1]], 1).astype(np.float32)
            for j, i in enumerate(idx):
                if self.fuv[i] is not None:
                    uv[starts[j]:starts[j] + tot[j]] = self.fuv[i]
            layer = me.uv_layers.new(name="UVMap")
            layer.data.foreach_set("uv", uv.ravel())
            me.set_sharp_from_angle(angle=math.radians(42.0))
            ob = bpy.data.objects.new(me.name, me)
            bpy.context.scene.collection.objects.link(ob)
            ob["part"] = part or name
            obs.append(ob)
        return obs

    def coincident(self, part=None, top=10):
        """Faces of one piece that lie wholly on a face of another (what the geometry report calls coincident): every
        corner within 1 mm of the other face's plane and inside its outline, normals parallel. Prints the worst pairs."""
        V = np.concatenate(self.verts, 0)
        F = []
        for i, f in enumerate(self.faces):
            if part is not None and self.fpart[i] != part:
                continue
            p = V[list(f)]
            n = np.zeros(3)
            for k in range(len(p)):
                n += np.cross(p[k], p[(k + 1) % len(p)])
            area = np.linalg.norm(n) / 2
            if area > 1e-5:
                F.append((self.fadd[i], n / (2 * area), p, p.min(0) - 2e-3, p.max(0) + 2e-3, area, self.fmat[i], self.ftint[i]))
        LO = np.array([f[3] for f in F])
        HI = np.array([f[4] for f in F])
        N = np.array([f[1] for f in F])
        pairs = {}
        for i, (ad, n, p, lo, hi, area, mat, tint) in enumerate(F):
            near = np.all((LO <= hi) & (HI >= lo), axis=1) & (np.abs(N @ n) > 0.995)
            for j in np.flatnonzero(near):
                bd, bn, bp = F[j][0], F[j][1], F[j][2]
                if bd == ad:
                    continue
                if np.abs((p - bp[0]) @ bn).max() > 0.001:
                    continue
                inside = True                      # every corner of this face inside the other's (convex) outline
                for k in range(len(bp)):
                    e = bp[(k + 1) % len(bp)] - bp[k]
                    if (np.cross(e, p - bp[k]) @ bn).min() < -1e-4 * np.linalg.norm(e):
                        inside = False
                        break
                if inside:
                    key = (min(ad, bd), max(ad, bd))
                    e_ = pairs.setdefault(key, [0.0, p.mean(0), mat, tint, F[j][6], F[j][7]])
                    e_[0] += area
        out = sorted(pairs.values(), key=lambda e: -e[0])
        print(f"coincident: {sum(e[0] for e in out) * 1e4:.0f} cm2 in {len(out)} pairs of pieces")
        for e in out[:top]:
            print(f"coincident: {e[0] * 1e4:.0f} cm2 near {np.round(e[1], 2)}: {e[2]} {np.round(e[3], 2)} on {e[4]} {np.round(e[5], 2)}")
        return out

    def to_object(self, name, shade=None):
        return self.to_objects(name, False, shade)[0]

    def tris(self):
        return sum(len(f) - 2 for f in self.faces)


def weather(seed=0, along=None, drift=0.05, worn=(), stains=(), tide=None, soot=(), soot_r=2.6, dust=None, peel=0.0, rust_feet=(),
            drips=(), **_old):
    """The part of an asset's history that the shared weathering layer cannot know (docs/art/weathering.md, "What the
    generic layer cannot do"), written into the vertex colours. Dust, damp feet, streaks under sills, moss and chimney soot
    are NOT here: the engine lays those on every asset from its mask, and baking them too would apply them twice.

      along      "y" for kit modules: nothing here varies along Y, so chained modules meet without a step
      drift      tone drifting from unit to unit and patch to patch (a fraction)
      worn       [(x0, y0, x1, y1, z0, z1, k)]: upward faces inside the box are worn pale by feet (platform edge, doorways)
      stains     [(x, y, z_top, half_width, length, (r, g, b), k)]: a run down the vertical face below a spout or a pipe
      tide       (z, depth): the dark, green band the river leaves on a pier below z, with a pale line at its top
      soot       points whose smoke has blackened what is round and above them (a tunnel crown): the fan, not the film
      dust       ((x, y, z), radius): coal dust and oil trodden round a coal stage
      peel       0..1: paint on timber fading, chalking and gone to bare grey wood in patches; paint on iron rusting through
      rust_feet  z levels where cast iron stands on stone: rust creeps up 0.3 m from each
      drips      [(x, y, z_top, z_bottom)]: a pipe that weeps: dark, wet and green below it"""
    from lib.sdf import Noise
    nz = Noise(seed + 17)

    def fn(P, N, M=None, T=None):
        P = np.asarray(P, np.float64)
        Tb = np.maximum(np.asarray(T, np.float64), 1e-3) if T is not None else np.full((len(P), 3), 0.3)
        Pf = P.astype(np.float32)
        if along == "y":
            Pf = Pf * np.array([1.0, 0.0, 1.0], np.float32)
        k = np.ones((len(P), 3))
        vert = (np.abs(N[:, 2]) < 0.5).astype(np.float64)
        up = np.clip((N[:, 2] - 0.5) * 2.0, 0.0, 1.0)
        big = nz.fbm(Pf * np.array([0.30, 0.30, 0.22], np.float32), 3)
        fine = nz.fbm(Pf * np.array([2.3, 2.3, 0.9], np.float32) + 31.0, 2)
        k *= (1.0 + drift * big + 0.4 * drift * fine)[:, None]
        is_paint = np.array([str(m).startswith(("m_paint", "nosnow_paint")) for m in M]) if M is not None else np.zeros(len(P), bool)
        is_iron = np.array([str(m) == "m_iron_paint" for m in M]) if M is not None else np.zeros(len(P), bool)
        for (x0, y0, x1, y1, z0, z1, kk) in worn:
            d = np.minimum.reduce([P[:, 0] - x0, x1 - P[:, 0], P[:, 1] - y0, y1 - P[:, 1]])
            m = np.clip(d / 0.22 + 0.4 * fine, 0.0, 1.0) * ((P[:, 2] > z0) & (P[:, 2] < z1)) * up * kk
            k = k * (1 - m[:, None]) + k * m[:, None] * np.array([1.30, 1.27, 1.20])
        nl_ = np.maximum(np.hypot(N[:, 0], N[:, 1]), 1e-6)
        for (sx, sy, zt, hw, ln, col, kk) in stains:
            # measured along the wall, so a ring stone or a pier standing a hand proud of the wall plane is stained with it
            dx_, dy_ = P[:, 0] - sx, P[:, 1] - sy
            d = np.abs(dx_ * (-N[:, 1] / nl_) + dy_ * (N[:, 0] / nl_))
            off = np.abs(dx_ * N[:, 0] / nl_ + dy_ * N[:, 1] / nl_)
            t = (zt - P[:, 2]) / ln
            m = (np.clip(1.0 - d / (hw * (1.0 + 0.8 * np.clip(t, 0, 1))), 0.0, 1.0) * np.clip(1.0 - t, 0.0, 1.0) ** 0.7 * (t > -0.02) * vert * kk
                 * (off < 0.6))
            m = np.clip(m * (0.8 + 0.5 * fine), 0.0, 1.0)[:, None]
            k = k * (1 - m) + k * m * np.asarray(col, np.float64)
        for (sx, sy, zt, zb) in drips:
            d = np.hypot(P[:, 0] - sx, P[:, 1] - sy)
            m = (np.clip(1.0 - d / 0.45, 0.0, 1.0) * ((P[:, 2] < zt) & (P[:, 2] > zb - 0.3)) * 0.75)[:, None]
            k = k * (1 - m) + k * m * np.array([0.42, 0.50, 0.36])
        if tide is not None:
            zt, depth = tide
            t = np.clip((zt - P[:, 2]) / max(depth, 1e-3), 0.0, 1.0)
            m = ((P[:, 2] < zt + 0.05 * (1 + fine)) * (0.80 + 0.2 * t) * (np.abs(N[:, 2]) < 0.8))[:, None]
            k = k * (1 - m) + k * m * np.array([0.30, 0.38, 0.24])
            line = (np.clip(1.0 - np.abs(P[:, 2] - zt - 0.12) / 0.16, 0.0, 1.0) * vert * 0.7)[:, None]
            k = k * (1 - line) + k * line * np.array([1.55, 1.53, 1.45])           # the pale lime line the water leaves
        for sp in soot:
            d = (P - np.asarray(sp, np.float64)) * np.array([1.0, 1.0, 0.6])
            d[:, 2] = np.where(d[:, 2] < 0, d[:, 2] * 2.2, d[:, 2])                  # smoke goes up: the fan is above its source
            m = np.clip(1.0 - np.linalg.norm(d, axis=1) / soot_r, 0.0, 1.0) ** 1.3 * (0.8 + 0.4 * fine)
            k *= (1.0 - 0.62 * np.clip(m, 0.0, 1.0))[:, None]
        if dust is not None:
            d = np.linalg.norm(P - np.asarray(dust[0], np.float64), axis=1)
            m = np.clip(1.0 - d / dust[1], 0.0, 1.0) * (0.55 + 0.5 * np.clip(big + 0.5, 0, 1))
            k *= (1.0 - 0.55 * np.clip(m, 0.0, 1.0))[:, None]
        WOOD, RUST = np.array([0.21, 0.19, 0.165]), np.array([0.22, 0.095, 0.045])
        if peel > 0 and M is not None:
            Pq = P.astype(np.float32)          # paint fails board by board: it does not have to run on across a module joint
            pt = nz.fbm(Pq * np.array([1.1, 1.1, 0.8], np.float32) + 71.0, 3)
            sp_ = nz.fbm(Pq * np.array([9.0, 9.0, 6.0], np.float32) + 13.0, 2)
            # paint on timber: chalked and faded a little everywhere, gone to grey wood in patches
            fade = (is_paint * peel * 0.42)[:, None]
            k = k * (1 - fade) + k * (0.62 + 0.48 * Tb.mean(1, keepdims=True) / Tb) * fade
            bare = (is_paint * np.clip((pt * 1.5 + sp_ * 0.9 - 0.42 + peel * 0.55) * 2.2, 0.0, 1.0) * min(1.0, peel * 1.3))[:, None]
            k = k * (1 - bare) + (WOOD * (0.85 + 0.3 * fine[:, None]) / Tb) * bare
            # paint on iron: rust breaking through in spots
            rust = (is_iron * np.clip((sp_ * 1.3 + pt * 0.7 - 0.48 + peel * 0.4) * 2.5, 0.0, 1.0) * peel)[:, None]
            k = k * (1 - rust) + (RUST / Tb) * rust
        for zf in rust_feet:
            t = np.clip(1.0 - (P[:, 2] - zf) / (0.26 + 0.10 * fine), 0.0, 1.0) * (P[:, 2] > zf - 0.1)
            m = (is_iron * np.clip(t, 0, 1) ** 1.2 * 0.85)[:, None]
            k = k * (1 - m) + (RUST * (0.9 + 0.4 * fine[:, None]) / Tb) * m
        return np.clip(k, 0.0, 12.0)
    return fn


def ground_shade(lo=0.80, height=0.5, floor_z=0.0):
    """Kept for old callers: the standard story tints."""
    return weather(seed=1)


# ---------------------------------------------------------------- walls and openings

class Opening:
    def __init__(self, x0, x1, z0, z1, rise=0.0, reveal=None, sill=True):
        """A hole in a wall, in wall-local metres: x0..x1, z0..z1, with an arch of `rise` above z1 (0 = flat head)."""
        self.x0, self.x1, self.z0, self.z1, self.rise, self.reveal, self.sill = x0, x1, z0, z1, rise, reveal, sill

    @property
    def top(self):
        return self.z1 + self.rise

    def arc(self, n=14, grow=0.0):
        """Points along the arch from the left springing to the right, optionally on a ring `grow` metres outside it."""
        w = self.x1 - self.x0
        r = (w * w / 4 + self.rise ** 2) / (2 * self.rise)
        cz = self.z1 + self.rise - r
        cx = (self.x0 + self.x1) / 2
        a = math.asin(min(1.0, w / (2 * r)))
        return [(cx - (r + grow) * math.sin(a - 2 * a * k / n), cz + (r + grow) * math.cos(a - 2 * a * k / n)) for k in range(n + 1)], (cx, cz, r, a)


def wall(g, mat, w, z0, z1, openings=(), reveal=0.15, tint=WHITE, x0=0.0, cell=0.34):
    """A wall face in the current wall-local frame (y = 0 is the face, outside is -y), from x0 to w and z0 to z1, with its
    openings cut out and their reveals built."""
    xs = sorted(set([x0, w] + [o.x0 for o in openings] + [o.x1 for o in openings]))
    zs = sorted(set([z0, z1] + [min(max(o.z0, z0), z1) for o in openings] + [min(o.top, z1) for o in openings]))
    out = (0, -1, 0)
    for i in range(len(xs) - 1):
        for j in range(len(zs) - 1):
            cx, cz = (xs[i] + xs[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2
            if any(o.x0 < cx < o.x1 and o.z0 < cz < o.top for o in openings):
                continue
            # in cells of about `cell` metres: the weathering tints (damp foot, streaks, soot, tone drift) need vertices to live on
            nx, nz_ = max(1, round((xs[i + 1] - xs[i]) / cell)), max(1, round((zs[j + 1] - zs[j]) / cell))
            ax = np.linspace(xs[i], xs[i + 1], nx + 1)
            az = np.linspace(zs[j], zs[j + 1], nz_ + 1)
            V = [(x_, 0.0, z_) for z_ in az for x_ in ax]
            F = [(q * (nx + 1) + p_, q * (nx + 1) + p_ + 1, (q + 1) * (nx + 1) + p_ + 1, (q + 1) * (nx + 1) + p_) for q in range(nz_) for p_ in range(nx)]
            g.add(mat, V, F, tint)
    for o in openings:
        d = o.reveal if o.reveal is not None else reveal
        if d <= 1e-6:
            continue
        g.poly(mat, [(o.x0, 0, o.z0), (o.x0, d, o.z0), (o.x0, d, o.z1), (o.x0, 0, o.z1)], (1, 0, 0), tint)
        g.poly(mat, [(o.x1, 0, o.z0), (o.x1, d, o.z0), (o.x1, d, o.z1), (o.x1, 0, o.z1)], (-1, 0, 0), tint)
        if o.sill and o.z0 > z0 + 1e-6:
            g.poly(mat, [(o.x0, 0, o.z0), (o.x1, 0, o.z0), (o.x1, d, o.z0), (o.x0, d, o.z0)], (0, 0, 1), tint)
        if o.rise <= 0:
            g.poly(mat, [(o.x0, 0, o.z1), (o.x1, 0, o.z1), (o.x1, d, o.z1), (o.x0, d, o.z1)], (0, 0, -1), tint)
        else:
            pts, (cx, cz, r, a) = o.arc()
            n = len(pts) - 1
            for k in range(n):
                p, q = pts[k], pts[k + 1]
                corner = (o.x0, o.top) if k < n // 2 else (o.x1, o.top)
                g.poly(mat, [(corner[0], 0, corner[1]), (p[0], 0, p[1]), (q[0], 0, q[1])], out, tint)
                mid = ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
                g.poly(mat, [(p[0], 0, p[1]), (q[0], 0, q[1]), (q[0], d, q[1]), (p[0], d, p[1])], (cx - mid[0], 0, cz - mid[1]), tint, smooth=True)


def quoins(g, z0, z1, h=0.30, long=0.46, short=0.24, proud=0.028, sx=1, sy=1, mat="m_stone", start=0):
    """Corner stones up an external corner. The current frame's origin is the corner; the two wall faces run from it along
    sx * x and sy * y (so the corner's outside is the -sx, -sy quadrant). Alternating long and short, each its own block."""
    n = max(1, round((z1 - z0) / h))
    hh = (z1 - z0) / n
    for i in range(n):
        a, b = (long, short) if (i + start) % 2 == 0 else (short, long)
        a *= 1 + g.rng.uniform(-0.05, 0.05)
        b *= 1 + g.rng.uniform(-0.05, 0.05)
        g.box(mat, (-sx * proud, -sy * proud, z0 + i * hh + 0.004), (sx * a, sy * b, z0 + (i + 1) * hh - 0.004), ch=0.014, tint=STONE, jit=0.07)


def chamfer_unit(lo, hi, c):
    """Chamfered box vertices and faces in parameter space, with a different chamfer per axis (c = (cx, cy, cz))."""
    lo, hi = np.asarray(lo, float), np.asarray(hi, float)
    v = []
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                X, Y, Z = (lo[0], hi[0])[i], (lo[1], hi[1])[j], (lo[2], hi[2])[k]
                sx, sy, sz = (1, -1)[i] * c[0], (1, -1)[j] * c[1], (1, -1)[k] * c[2]
                v += [(X, Y + sy, Z + sz), (X + sx, Y, Z + sz), (X + sx, Y + sy, Z)]

    def vid(i, j, k, a):
        return 3 * (i * 4 + j * 2 + k) + a

    loop = ((0, 0), (1, 0), (1, 1), (0, 1))
    faces = []
    for s in (0, 1):
        faces.append(tuple(vid(s, j, k, 0) for j, k in loop))
        faces.append(tuple(vid(i, s, k, 1) for i, k in loop))
        faces.append(tuple(vid(i, j, s, 2) for i, j in loop))
    for j in (0, 1):
        for k in (0, 1):
            faces.append((vid(0, j, k, 1), vid(1, j, k, 1), vid(1, j, k, 2), vid(0, j, k, 2)))
    for i in (0, 1):
        for k in (0, 1):
            faces.append((vid(i, 0, k, 0), vid(i, 1, k, 0), vid(i, 1, k, 2), vid(i, 0, k, 2)))
    for i in (0, 1):
        for j in (0, 1):
            faces.append((vid(i, j, 0, 0), vid(i, j, 1, 0), vid(i, j, 1, 1), vid(i, j, 0, 1)))
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                faces.append((vid(i, j, k, 0), vid(i, j, k, 1), vid(i, j, k, 2)))
    return np.array(v), faces


def arch_ring(g, cx, cz, r, a0, a1, y0, y1, ring=0.45, n=None, key=None, key_grow=1.2, key_proud=0.03, mat="m_stone", tint=STONE,
              ch=0.02, jit=0.07, gap=0.006, block=0.34, key_proud_back=0.0):
    """An arch ring of separate wedge stones in the local XZ plane: centre (cx, cz), intrados radius r, from angle a0 to a1
    (radians from straight up, positive toward +x), from y0 (front) to y1 (back). key: index of the keystone, or None."""
    arc = abs(a1 - a0) * (r + ring / 2)
    n = n or max(3, int(round(arc / block)))
    da = (a1 - a0) / n
    for k in range(n):
        is_key = key is not None and k == key
        rr = ring * (key_grow if is_key else 1.0) * (1 + g.rng.uniform(-0.025, 0.025))
        yy0 = y0 - (key_proud if is_key else 0.0)
        b0, b1 = a0 + k * da, a0 + (k + 1) * da
        gm = gap / (r + rr / 2) * (1 if da > 0 else -1)
        b0, b1 = b0 + gm, b1 - gm
        rm = r + rr / 2
        v, faces = chamfer_unit((0, yy0, 0), (1, y1 + (key_proud_back if is_key else 0.0), 1), (ch / (abs(b1 - b0) * rm), ch, ch / rr))
        ang = b0 + (b1 - b0) * v[:, 0]
        rad = r + v[:, 2] * rr
        w = np.stack([cx + rad * np.sin(ang), v[:, 1], cz + rad * np.cos(ang)], 1)
        g.convex(mat, w, faces, g.jit(tint, jit))


# ---------------------------------------------------------------- joinery

def window(g, x, z, w=1.05, h=1.95, d=0.10, bars=(1, 1), lintel=True, sill=True, frame_tint=CREAM_LT, stone="m_stone", arch=0.0, jambs=False):
    """A sash window in a wall-local frame, centred on x with its sill at z: stone sill and lintel with a keystone, box
    frame, two sashes (the upper one forward) with glazing bars, glass. Returns the Opening for wall()."""
    x0, x1 = x - w / 2, x + w / 2
    if sill:
        g.box(stone, (x0 - 0.10, -0.075, z - 0.11), (x1 + 0.10, d + 0.03, z + 0.005), ch=0.018, tint=STONE, jit=0.11)
    if lintel:
        g.box(stone, (x0 - 0.17, -0.032, z + h - 0.004), (x1 + 0.17, d, z + h + 0.25), ch=0.018, tint=STONE, jit=0.11)
        g.box(stone, (x - 0.10, -0.055, z + h - 0.02), (x + 0.10, 0.05, z + h + 0.285), ch=0.016, tint=STONE, jit=0.11)
    if jambs:        # long-and-short stones down both jambs, as at the corners
        nj = max(3, round(h / 0.31))
        hj = h / nj
        for i in range(nj):
            wj = 0.30 if i % 2 == 0 else 0.17
            for sgn in (-1, 1):
                xa = x0 if sgn < 0 else x1
                g.box(stone, (min(xa, xa + sgn * wj), -0.028, z + i * hj + 0.004), (max(xa, xa + sgn * wj), d, z + (i + 1) * hj - 0.004), ch=0.013, tint=STONE, jit=0.07)
    fw, fd = 0.062, 0.085
    P = "m_paint"
    g.box(P, (x0, d, z), (x0 + fw, d + fd, z + h), ch=0.008, tint=frame_tint)
    g.box(P, (x1 - fw, d, z), (x1, d + fd, z + h), ch=0.008, tint=frame_tint)
    g.box(P, (x0 + fw - 0.004, d + 0.002, z + h - fw), (x1 - fw + 0.004, d + fd - 0.002, z + h - 0.002), ch=0.008, tint=frame_tint)
    g.box(P, (x0 + fw - 0.004, d - 0.012, z + 0.002), (x1 - fw + 0.004, d + fd - 0.002, z + 0.05), ch=0.008, tint=frame_tint)
    zi0, zi1 = z + 0.05, z + h - fw
    zm = (zi0 + zi1) / 2
    sw = 0.052
    e = 0.004       # every member is let 4 mm into the one it meets: no face lies on another
    for (za, zb, yy, nb) in ((zm - 0.02, zi1 + e, d + 0.012, bars[0]), (zi0 - e, zm + 0.02, d + 0.042, bars[1])):
        a, b = x0 + fw - e, x1 - fw + e
        g.box(P, (a, yy, za), (a + sw, yy + 0.04, zb), ch=0.006, tint=frame_tint)
        g.box(P, (b - sw, yy, za), (b, yy + 0.04, zb), ch=0.006, tint=frame_tint)
        g.box(P, (a + sw - e, yy + 0.001, zb - sw), (b - sw + e, yy + 0.039, zb), ch=0.006, tint=frame_tint)
        g.box(P, (a + sw - e, yy + 0.001, za), (b - sw + e, yy + 0.039, za + sw), ch=0.006, tint=frame_tint)
        for i in range(nb):
            bx = a + (b - a) * (i + 1) / (nb + 1)
            g.box(P, (bx - 0.011, yy + 0.004, za + sw - e), (bx + 0.011, yy + 0.034, zb - sw + e), tint=frame_tint)       # a 22 mm glazing bar
    g.poly("glass_window", [(x0 + fw, d + 0.06, z), (x1 - fw, d + 0.06, z), (x1 - fw, d + 0.06, z + h), (x0 + fw, d + 0.06, z + h)], (0, -1, 0))
    return Opening(x0, x1, z, z + h, reveal=d + 0.06)


def door(g, x, z, w=1.0, h=2.15, fan=0.42, d=0.13, double=False, rise=0.0, tint=GREEN, frame_tint=CREAM_LT, surround=True, step=True,
         stone="m_stone", panels=3):
    """A panelled door in a wall-local frame, centred on x, threshold at z: stone lintel or arch ring, frame, a fanlight
    (flat, or filling the arch when rise > 0), raised panels, a brass knob, a stone step. Returns the Opening."""
    x0, x1 = x - w / 2, x + w / 2
    P = "m_paint"
    fw = 0.075
    o = Opening(x0, x1, z, z + h + (fan if rise <= 0 else 0.0), rise=rise, reveal=d + 0.07, sill=False)
    ztop = o.z1
    if surround:
        if rise > 0:
            pts, (cx, cz, r, a) = o.arc(2)
            nk = max(7, int(round(2 * a * r / 0.24)) | 1)
            arch_ring(g, cx, cz, r, -a, a, -0.045, d, ring=0.30, n=nk, key=nk // 2, key_grow=1.35, key_proud=0.03, ch=0.016)
            # jamb stones, long and short
            nj = max(3, round((ztop - z) / 0.31))
            hj = (ztop - z) / nj
            for i in range(nj):
                wj = 0.34 if i % 2 == 0 else 0.22
                for s in (-1, 1):
                    xa = x0 if s < 0 else x1
                    g.box(stone, (xa, -0.04, z + i * hj + 0.004), (xa + s * wj, d, z + (i + 1) * hj - 0.004), ch=0.014, tint=STONE, jit=0.07)
        else:
            g.box(stone, (x0 - 0.18, -0.03, ztop - 0.004), (x1 + 0.18, d, ztop + 0.26), ch=0.018, tint=STONE, jit=0.11)
            g.box(stone, (x - 0.10, -0.055, ztop - 0.02), (x + 0.10, 0.05, ztop + 0.295), ch=0.016, tint=STONE, jit=0.11)
    if step:
        g.box(stone, (x0 - 0.16, -0.36, z - 0.16), (x1 + 0.16, d + 0.05, z + 0.012), ch=0.02, tint=STONE, jit=0.11)
    # frame
    g.box(P, (x0, d, z), (x0 + fw, d + 0.10, ztop), ch=0.008, tint=frame_tint)
    g.box(P, (x1 - fw, d, z), (x1, d + 0.10, ztop), ch=0.008, tint=frame_tint)
    g.box(P, (x0 + fw - 0.004, d + 0.002, z + h), (x1 - fw + 0.004, d + 0.098, z + h + 0.07), ch=0.008, tint=frame_tint)      # transom
    if rise > 0:
        pts, _ = o.arc(12)
        ins, _ = o.arc(12, grow=-fw)
        for k in range(12):
            g.convex(P, [(pts[k][0], d, pts[k][1]), (pts[k + 1][0], d, pts[k + 1][1]), (ins[k + 1][0], d, ins[k + 1][1]), (ins[k][0], d, ins[k][1]),
                         (pts[k][0], d + 0.10, pts[k][1]), (pts[k + 1][0], d + 0.10, pts[k + 1][1]), (ins[k + 1][0], d + 0.10, ins[k + 1][1]), (ins[k][0], d + 0.10, ins[k][1])],
                     [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6)], frame_tint)
        cxm = x
        for bi, ang in enumerate((-50, 0, 50)):  # radial glazing bars of the fanlight, each on its own plane where they meet
            s, c = math.sin(math.radians(ang)), math.cos(math.radians(ang))
            d = d + 0.006
            L = (w / 2) * 0.98
            g.convex(P, [(cxm - 0.016 * c, d + 0.03, ztop + 0.016 * s), (cxm + 0.016 * c, d + 0.03, ztop - 0.016 * s), (cxm + 0.016 * c + L * s, d + 0.03, ztop - 0.016 * s + L * c * (rise / (w / 2))),
                         (cxm - 0.016 * c + L * s, d + 0.03, ztop + 0.016 * s + L * c * (rise / (w / 2))),
                         (cxm - 0.016 * c, d + 0.06, ztop + 0.016 * s), (cxm + 0.016 * c, d + 0.06, ztop - 0.016 * s), (cxm + 0.016 * c + L * s, d + 0.06, ztop - 0.016 * s + L * c * (rise / (w / 2))),
                         (cxm - 0.016 * c + L * s, d + 0.06, ztop + 0.016 * s + L * c * (rise / (w / 2)))],
                     [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], frame_tint)
        d = d - 0.018
        g.poly("glass_window", [(p[0], d + 0.07, p[1]) for p in pts], (0, -1, 0))
    else:
        g.box(P, (x0 + fw - 0.004, d + 0.002, ztop - fw), (x1 - fw + 0.004, d + 0.098, ztop - 0.002), ch=0.008, tint=frame_tint)
        g.box(P, (x - 0.016, d + 0.03, z + h + 0.066), (x + 0.016, d + 0.06, ztop - fw + 0.004), tint=frame_tint)
        g.poly("glass_window", [(x0 + fw, d + 0.07, z + h), (x1 - fw, d + 0.07, z + h), (x1 - fw, d + 0.07, ztop), (x0 + fw, d + 0.07, ztop)], (0, -1, 0))
    # leaves
    leaves = [(x0 + fw - 0.004, x - 0.006), (x + 0.006, x1 - fw + 0.004)] if double else [(x0 + fw - 0.004, x1 - fw + 0.004)]
    for li, (a, b) in enumerate(leaves):
        g.box(P, (a, d + 0.035, z + 0.002), (b, d + 0.085, z + h + 0.004), ch=0.006, tint=tint)
        cols = 1 if double else 2
        st = 0.11
        pw = ((b - a) - st * (cols + 1)) / cols
        zs = [0.0, 0.30, 0.66, 1.0] if panels == 3 else [0.0, 0.5, 1.0]
        for ci in range(cols):
            pa = a + st + ci * (pw + st)
            for r_ in range(len(zs) - 1):
                za = z + 0.16 + (h - 0.16 - 0.12) * zs[r_]
                zb = z + 0.16 + (h - 0.16 - 0.12) * zs[r_ + 1] - 0.11
                g.box(P, (pa, d + 0.018, za), (pa + pw, d + 0.036, zb), ch=0.012, tint=g.jit((tint[0] * 0.8, tint[1] * 0.8, tint[2] * 0.8), 0.04))
        kx = b - 0.06 if (not double or li == 0) else a + 0.06
        g.lathe("m_metal", [(0, -0.078), (0.022, -0.075), (0.034, -0.055), (0.03, -0.035), (0.016, -0.02), (0.016, 0.0), (0, 0.0)], 8,
                center=(kx, d + 0.035, z + 1.02), axis="y", tint=BRASS)
    return o


def enamel_sign(g, x, z, w=0.9, h=0.45, colour=ENAMEL_BLUE, border=CREAM_LT, item=None):
    """An enamel sign on a wall (wall-local frame). With item (an index into the town's 1890 sign atlas, 2d's invented
    enamel signs) the plate is that sign, at its own aspect for height h; without, a blank plate: a cream rim round a field."""
    if item is not None:
        try:
            town = os.path.join(lib.ROOT, "art", "blender", "town")
            if town not in sys.path:
                sys.path.append(town)
            import town_signs
            its = town_signs.items("signs_1890", "enamel")
        except Exception:  # noqa: BLE001
            its = []
        if its:
            it = its[item % len(its)]
            u0, v0, u1, v1 = it["uv"]
            w = h * it["aspect"]
            g.box("m_enamel", (x - w / 2 - 0.01, -0.012, z - 0.01), (x + w / 2 + 0.01, 0.012, z + h + 0.01), ch=0.003, tint=(0.12, 0.12, 0.12))
            g.add("m_signs_1890", [(x - w / 2, -0.016, z), (x + w / 2, -0.016, z), (x + w / 2, -0.016, z + h), (x - w / 2, -0.016, z + h)], [(0, 1, 2, 3)],
                  tint=WHITE, uv=[[(u0, v0), (u1, v0), (u1, v1), (u0, v1)]])
            return
    g.box("m_enamel", (x - w / 2, -0.028, z), (x + w / 2, 0.012, z + h), ch=0.004, tint=border)
    g.box("m_enamel", (x - w / 2 + 0.035, -0.033, z + 0.035), (x + w / 2 - 0.035, -0.02, z + h - 0.035), ch=0.003, tint=colour)
    for sx in (-1, 1):
        for sz in (0, 1):
            g.box("m_metal", (x + sx * (w / 2 - 0.02) - 0.008, -0.036, z + (h - 0.04) * sz + 0.012), (x + sx * (w / 2 - 0.02) + 0.008, -0.012, z + (h - 0.04) * sz + 0.028), tint=BRASS)


# ---------------------------------------------------------------- roofs

def roof_frame(p0, along, up):
    """The frame of one roof slope: origin at the lower left corner of the eave edge, x along the eaves, y up the slope,
    z the outward normal (along x up)."""
    a = np.asarray(along, float)
    a /= np.linalg.norm(a)
    u = np.asarray(up, float)
    u /= np.linalg.norm(u)
    return frame_axes(p0, a, u, np.cross(a, u))


def slate_slope(g, length, slope, deck=0.11, soffit=CREAM_LT, skip=None, mat="m_slate", hip=(0.0, 0.0), moss=0.0, patch=True, tint=WHITE, **_old):
    """One roof slope in a roof_frame: a deck with a painted underside and fascia, and on it the library's photograph of
    an old slate roof, laid so that its twelve courses per tile run true up the slope from the eaves (the relief of
    the slates is in its normal map; the slates themselves are 6 mm thick and are not modelled one by one any more).
    One rectangle of courses is a tone newer: the patch where the roof was mended.
    hip = (left, right): how far each end closes in per metre up the slope (cos(pitch) for a 45 degree hip on plan)."""
    kl, kr = hip
    if kl or kr:
        outline = [(0, 0), (length, 0), (length - kr * slope, slope), (kl * slope, slope)]
        if outline[2][0] - outline[3][0] < 0.02:
            outline = outline[:2] + [((outline[2][0] + outline[3][0]) / 2, slope)]
        g.prism("m_paint", outline, -deck, -0.004, axis="z", tint=soffit)
    else:
        g.box("m_paint", (0, 0, -deck), (length, slope, -0.004), ch=0.01, tint=soffit, skip=("+z",))
    tu, tv = slot_tile("m_roof_slate")
    gauge = tv / 12.0 if tv > 1.5 else 0.216
    over = 0.035                                   # the eaves course overhangs the fascia
    n = int(math.ceil((slope + over) / gauge))
    uo, vo = g.rng.random(), g.rng.randrange(12) / 12.0
    pw, ph = g.rng.uniform(1.0, 1.9), g.rng.randrange(3, 6)
    px0, pi0 = g.rng.uniform(0.15, 0.7) * max(length - pw, 0.5), g.rng.randrange(2, max(3, n - ph - 1))
    zt = 0.010
    for i in range(n):
        s0, s1 = i * gauge - over, min((i + 1) * gauge - over, slope)
        if s1 - s0 < 1e-4:
            continue
        sm = max((s0 + s1) / 2, 0.0)
        lo, hi = kl * sm - 0.012, length - kr * sm + 0.012
        if hi - lo < 0.03:
            continue
        cuts = [lo, hi]
        if patch and pi0 <= i < pi0 + ph and lo < px0 < px0 + pw < hi:
            cuts = [lo, px0, px0 + pw, hi]
        for c in range(len(cuts) - 1):
            xa, xb = cuts[c], cuts[c + 1]
            tt = (tint[0] * 1.16, tint[1] * 1.17, tint[2] * 1.22) if (len(cuts) == 4 and c == 1) else tint
            V = [(xa, s0, zt + 0.004), (xb, s0, zt + 0.004), (xb, s1, zt), (xa, s1, zt)]
            UV = [[(xa / tu + uo, (s0 + over) / tv + vo), (xb / tu + uo, (s0 + over) / tv + vo), (xb / tu + uo, (s1 + over) / tv + vo), (xa / tu + uo, (s1 + over) / tv + vo)]]
            g.add(mat, V, [(0, 1, 2, 3)], tt, uv=UV)
    lo, hi = -0.012, length + 0.012
    g.add(mat, [(lo, -over, -0.004), (hi, -over, -0.004), (hi, -over, zt + 0.004), (lo, -over, zt + 0.004)], [(0, 1, 2, 3)], (0.5, 0.5, 0.5))     # the eaves edge


def hipped_roof(g, x0, y0, x1, y1, z_e, pitch=32.0, ov=0.45, finials=True, tint=SLATE, ridge=CLAY):
    """A hipped slate roof over the wall rectangle x0..x1, y0..y1 (long axis along X) with its eaves at z_e on the wall
    line: four slopes, clay ridge and hip tiles, a finial at each end of the ridge. Returns the ridge height."""
    c, s, t = math.cos(math.radians(pitch)), math.sin(math.radians(pitch)), math.tan(math.radians(pitch))
    hd = (y1 - y0) / 2
    S = (hd + ov) / c
    ze = z_e - ov * t
    yc = (y0 + y1) / 2
    zr = z_e + hd * t
    for p0, along, up, L in (((x0 - ov, y0 - ov, ze), (1, 0, 0), (0, c, s), x1 - x0 + 2 * ov), ((x1 + ov, y1 + ov, ze), (-1, 0, 0), (0, -c, s), x1 - x0 + 2 * ov),
                             ((x1 + ov, y0 - ov, ze), (0, 1, 0), (-c, 0, s), y1 - y0 + 2 * ov), ((x0 - ov, y1 + ov, ze), (0, -1, 0), (c, 0, s), y1 - y0 + 2 * ov)):
        with g.at(M=roof_frame(p0, along, up)):
            slate_slope(g, L, S, hip=(c, c))
    ra, rb = (x0 + hd, yc, zr + 0.035), (x1 - hd, yc, zr + 0.035)
    ridge_tiles(g, ra, rb, pitch, tint=ridge)
    hp = math.degrees(math.atan(t / math.sqrt(2.0)))
    for (cx, cy), end in (((x0 - ov, y0 - ov), ra), ((x0 - ov, y1 + ov), ra), ((x1 + ov, y0 - ov), rb), ((x1 + ov, y1 + ov), rb)):
        ridge_tiles(g, (cx, cy, ze + 0.045), (end[0], end[1], end[2] + 0.01), hp, tint=ridge)
    if finials:
        for e in (ra, rb):
            g.lathe("m_paint", [(0, 0.0), (0.07, 0.0), (0.075, 0.06), (0.04, 0.10), (0.03, 0.22), (0.06, 0.27), (0.065, 0.33), (0.03, 0.40), (0.015, 0.62), (0, 0.66)], 10,
                    center=(e[0], e[1], e[2] + 0.04), tint=GREEN)
    return zr


def ridge_tiles(g, p0, p1, pitch_deg, tile_len=0.46, r=0.11, tint=CLAY, mat="m_matte", roll=True):
    """Clay ridge tiles from p0 to p1 (world points in the current frame): each an angled saddle with a roll on top."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    L = np.linalg.norm(p1 - p0)
    d = (p1 - p0) / L
    side = np.cross((0, 0, 1), d)
    n = max(1, round(L / tile_len))
    tl = L / n
    t = math.tan(math.radians(pitch_deg))
    wing = 0.19
    prof = [(-wing, -wing * t - 0.004), (-wing, -wing * t + 0.028), (-0.05, 0.03 - 0.05 * t + 0.02), (-0.028, 0.075), (0.0, 0.092), (0.028, 0.075),
            (0.05, 0.03 - 0.05 * t + 0.02), (wing, -wing * t + 0.028), (wing, -wing * t - 0.004), (0.0, -0.03)]
    M = frame_axes(p0, d, side, (0, 0, 1))
    with g.at(M=M):
        for i in range(n):
            a, b = i * tl + 0.004, (i + 1) * tl - 0.004
            tt = g.jit(tint, 0.10, 0.03)
            if g.rng.random() < 0.14:
                tt = tuple(c * 0.7 + 0.3 * 0.62 for c in tt)       # where the birds sit
            g.prism(mat, [(-y, z) for y, z in prof], a, b, axis="x", tint=tt)


@_iron
def gutter(g, p0, p1, r=0.058, tint=BLACK, mat="m_paint"):
    """A half-round iron gutter from p0 to p1 (the centre line of its top edge)."""
    sec = [(r * math.cos(a), r * math.sin(a)) for a in np.linspace(math.pi, 2 * math.pi, 7)]
    sec += [((r - 0.006) * math.cos(a), (r - 0.006) * math.sin(a) + 0.0) for a in np.linspace(2 * math.pi, math.pi, 7)]
    g.sweep(mat, sec, [p0, p1], tint=tint)


@_iron
def downpipe(g, top, wall_xy, z_bottom, r=0.036, tint=BLACK, mat="m_paint", collars=True):
    """A round downpipe from the gutter outlet `top` (x, y, z), swan-necked back to the wall point wall_xy (the pipe's
    centre line against the wall) and down to z_bottom, with a shoe at the foot."""
    tx, ty, tz = top
    wx, wy = wall_xy
    sec = [(r * math.cos(a), r * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)]
    dz = max(0.25, 0.9 * math.hypot(wx - tx, wy - ty))
    path = [(tx, ty, tz), (tx, ty, tz - 0.10), (wx, wy, tz - 0.10 - dz), (wx, wy, z_bottom + 0.12)]
    dx, dy = wx - tx, wy - ty
    L = max(math.hypot(dx, dy), 1e-6)
    path.append((wx - dx / L * 0.10, wy - dy / L * 0.10, z_bottom + 0.03))
    g.sweep(mat, sec, path, tint=tint)
    if collars:
        z = tz - 0.10 - dz - 0.25
        while z > z_bottom + 0.5:
            g.lathe(mat, [(r + 0.012, -0.03), (r + 0.016, 0.0), (r + 0.012, 0.03)], 8, center=(wx, wy, z), tint=tint)
            z -= 1.5


def chimney(g, x, y, z_base, z_top, w=0.95, d=0.58, pots=2, name=None, mat="m_brick", pot_tint=CLAY, z_flash=None):
    """A brick stack with a stepped stone-and-brick cap, lead flashing at the roof and clay pots. Centre (x, y)."""
    g.box(mat, (x - w / 2, y - d / 2, z_base), (x + w / 2, y + d / 2, z_top - 0.36), ch=0.012, skip=("-z",))
    g.box("m_matte", (x - w / 2 - 0.02, y - d / 2 - 0.02, z_base), (x + w / 2 + 0.02, y + d / 2 + 0.02, z_flash if z_flash is not None else z_base + 0.42), ch=0.01, tint=LEAD, skip=("-z",))
    g.box("m_stone", (x - w / 2 - 0.05, y - d / 2 - 0.05, z_top - 0.80), (x + w / 2 + 0.05, y + d / 2 + 0.05, z_top - 0.70), ch=0.02, tint=STONE, jit=0.04)
    g.box(mat, (x - w / 2 - 0.045, y - d / 2 - 0.045, z_top - 0.37), (x + w / 2 + 0.045, y + d / 2 + 0.045, z_top - 0.27), ch=0.012)
    g.box(mat, (x - w / 2 - 0.09, y - d / 2 - 0.09, z_top - 0.27), (x + w / 2 + 0.09, y + d / 2 + 0.09, z_top - 0.16), ch=0.012)
    g.box("m_stone", (x - w / 2 - 0.13, y - d / 2 - 0.13, z_top - 0.16), (x + w / 2 + 0.13, y + d / 2 + 0.13, z_top), ch=0.03, tint=STONE, jit=0.04)
    g.box("m_matte", (x - w / 2 + 0.06, y - d / 2 + 0.06, z_top - 0.01), (x + w / 2 - 0.06, y + d / 2 - 0.06, z_top + 0.05), ch=0.03, tint=(0.33, 0.31, 0.28))
    long_x = w >= d
    span = (w if long_x else d) - 0.38
    cx_all, cz_top = [], 0.0
    for i in range(pots):
        t = (i / (pots - 1) - 0.5) if pots > 1 else 0.0
        px, py = (x + t * span, y) if long_x else (x, y + t * span)
        hgt = 0.52 * (1 + g.rng.uniform(-0.08, 0.10))
        prof = [(0, 0.0), (0.135, 0.0), (0.14, 0.05), (0.118, 0.085), (0.105, 0.12), (0.098, hgt - 0.12), (0.118, hgt - 0.10), (0.122, hgt - 0.055), (0.108, hgt - 0.045),
                (0.112, hgt), (0.088, hgt), (0.085, hgt - 0.20), (0, hgt - 0.20)]
        g.lathe("m_matte", prof, 12, center=(px, py, z_top + 0.03), tint=g.jit(pot_tint, 0.10, 0.04))
        g.lathe("nosnow_dark", [(0.084, hgt - 0.195), (0, hgt - 0.195)], 12, center=(px, py, z_top + 0.03), tint=SOOT, smooth=False)
        cx_all.append((px, py))
        cz_top = max(cz_top, z_top + 0.03 + hgt)
    if name:
        g.anchor(name, (sum(p[0] for p in cx_all) / len(cx_all), sum(p[1] for p in cx_all) / len(cx_all), cz_top))


def finial_ball(g, x, y, z, r=0.13, mat="m_stone", tint=STONE):
    prof = [(0, 0), (r * 0.95, 0), (r * 0.95, r * 0.25), (r * 0.5, r * 0.45), (r * 0.42, r * 0.8)]
    prof += [(r * math.sin(a), r * 1.75 - r * math.cos(a)) for a in np.linspace(0.45, math.pi, 8)]
    g.lathe(mat, prof, 12, center=(x, y, z), tint=g.jit(tint, 0.04))


def coped_gable(g, w, z_e, rise, thick=0.30, up=0.20, mat="m_brick", stone="m_stone", finial=True, kneel=0.14):
    """The gable above eaves level in a wall-local frame (x 0..w along the wall, z_e the eaves): a solid brick triangle that
    stands `up` above the roof plane as a parapet, coping stones stepping up both rakes, kneelers and an apex stone.
    Returns the z of the apex stone's top."""
    pitch = math.atan2(rise, w / 2)
    k = up / math.cos(pitch)
    g.prism(mat, [(0, z_e), (w, z_e), (w, z_e + k), (w / 2, z_e + rise + k), (0, z_e + k)], 0.0, thick, axis="y")
    L = math.hypot(w / 2, rise)
    nst = max(3, round(L / 0.62))
    for side in (0, 1):
        ex = (math.cos(pitch), 0, math.sin(pitch)) if side == 0 else (-math.cos(pitch), 0, math.sin(pitch))
        ez = np.cross(ex, (0, 1, 0)) if side == 0 else np.cross((0, 1, 0), ex)
        org = (0, 0, z_e + k) if side == 0 else (w, 0, z_e + k)
        with g.at(M=frame_axes(org, ex, (0, 1, 0), ez)):
            a0 = 0.22
            st = (L - a0) / nst
            for i in range(nst):
                g.box(stone, (a0 + i * st + 0.004, -0.05, -0.02), (a0 + (i + 1) * st - 0.004, thick + 0.05, 0.115), ch=0.02, tint=STONE, jit=0.07)
        xa, xb = (-kneel, 0.36) if side == 0 else (w - 0.36, w + kneel)
        xc, xd = (-kneel - 0.03, 0.26) if side == 0 else (w - 0.26, w + kneel + 0.03)
        g.box(stone, (xc, -0.07, z_e - 0.25), (xd, thick + 0.07, z_e - 0.03), ch=0.022, tint=STONE, jit=0.11)
        g.box(stone, (xa, -0.055, z_e - 0.03), (xb, thick + 0.055, z_e + k + 0.20), ch=0.025, tint=STONE, jit=0.11)
    zc = z_e + rise + k
    zs = zc - 0.24 * math.tan(pitch)
    g.prism(stone, [(w / 2 - 0.24, zs - 0.05), (w / 2 + 0.24, zs - 0.05), (w / 2 + 0.24, zs + 0.13), (w / 2 + 0.10, zc + 0.22), (w / 2 - 0.10, zc + 0.22), (w / 2 - 0.24, zs + 0.13)],
            -0.06, thick + 0.06, axis="y", tint=g.jit(STONE, 0.04))
    if finial:
        finial_ball(g, w / 2, thick / 2, zc + 0.21)
    return zc + 0.22


def picket_fence(g, x0, x1, z, h=1.1, pitch=0.13, tint=OFFWHITE, mat="m_paint", posts=True, post_every=1.9, post_xs=None):
    """A white paling fence along local x from x0 to x1 standing on z: posts with pyramid caps, two rails, pointed pales
    each with a little lean of its own."""
    L = x1 - x0
    for rz in (0.28, 0.82):
        g.box(mat, (x0, 0.012, z + h * rz - 0.035), (x1, 0.062, z + h * rz + 0.035), ch=0.006, tint=tint)
    n = max(2, int(L / pitch))
    for i in range(n):
        cx = x0 + (i + 0.5) * L / n
        hh = h * (1 + g.rng.uniform(-0.012, 0.012))
        lean = g.rng.uniform(-0.006, 0.006)
        wv = 0.068
        g.prism(mat, [(cx - wv / 2, z - 0.012), (cx + wv / 2, z - 0.012), (cx + wv / 2 + lean, z + hh - 0.07), (cx + lean, z + hh), (cx - wv / 2 + lean, z + hh - 0.07)],
                0.0, 0.022, axis="y", tint=g.jit(tint, 0.04))
    if posts:
        npst = max(2, int(round(L / post_every)) + 1)
        for px in (post_xs if post_xs is not None else [x0 + 0.06 + (L - 0.12) * i / (npst - 1) for i in range(npst)]):
            g.box(mat, (px - 0.055, 0.02, z - 0.02), (px + 0.055, 0.13, z + h + 0.066), ch=0.01, tint=tint)
            g.box(mat, (px - 0.07, 0.005, z + h + 0.06), (px + 0.07, 0.145, z + h + 0.10), ch=0.012, tint=tint)
            g.convex(mat, [(px - 0.055, 0.02, z + h + 0.10), (px + 0.055, 0.02, z + h + 0.10), (px + 0.055, 0.13, z + h + 0.10), (px - 0.055, 0.13, z + h + 0.10), (px, 0.075, z + h + 0.17)],
                     [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], tint)


def paving(g, x0, y0, x1, y1, z, rows=None, slab=0.62, tint=PAVING, mat="m_paving", jit=0.0, cell=0.30):
    """A paved surface at z in the current frame: the library's photograph of worn York stone flags (their joints and
    relief are in its maps), on a grid fine enough for the worn strips and stains of weather() to live on."""
    nx, ny = max(1, round((x1 - x0) / cell)), max(1, round((y1 - y0) / cell))
    ax, ay = np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1)
    V = [(x_, y_, z + 0.004) for y_ in ay for x_ in ax]          # 4 mm proud: whatever stands on the nominal level beds into the flags, nothing is coincident
    F = [(q * (nx + 1) + p_, q * (nx + 1) + p_ + 1, (q + 1) * (nx + 1) + p_ + 1, (q + 1) * (nx + 1) + p_) for q in range(ny) for p_ in range(nx)]
    g.add(mat, V, F, tint)


def coping_row(g, x0, x1, y0, y1, z0, z1, block=0.75, mat="m_stone", tint=STONE, ch=0.02, jit=0.11):
    """A row of coping stones along local x."""
    n = max(1, round((x1 - x0) / block))
    st = (x1 - x0) / n
    for i in range(n):
        g.box(mat, (x0 + i * st + 0.004, y0, z0), (x0 + (i + 1) * st - 0.004, y1, z1), ch=ch, tint=tint, jit=jit)


def rusticated(g, w, z0, z1, x0=0.0, course=0.42, block=(0.70, 1.05), proud=0.05, bevel=0.045, rough=0.03, mat="m_stone", tint=STONE, jit=0.08, start=0):
    """Rock-faced ashlar in a wall-local frame (y = 0 is the joint plane, outside is -y), from x0 to w and z0 to z1: every
    block is its own piece with deep V joints all round and a rough-hewn face (an off-centre peak, a different one per
    block), courses breaking joint."""
    n = max(1, round((z1 - z0) / course))
    chh = (z1 - z0) / n
    for i in range(n):
        za, zb = z0 + i * chh, z0 + (i + 1) * chh
        x = x0 - (g.rng.uniform(0.35, 0.6) * block[0] if (i + start) % 2 else 0.0)
        while x < w - 1e-6:
            L = g.rng.uniform(*block)
            a, b = max(x, x0), min(x + L, w)
            if w - b < 0.30:
                b = w
            x = x + L if b < w else w
            if b - a < 0.05:
                continue
            p = proud * (1 + g.rng.uniform(-0.25, 0.25))
            bv = min(bevel, (b - a) * 0.3, chh * 0.3)
            us = [a, a + bv, (a + b) / 2 + g.rng.uniform(-0.2, 0.2) * (b - a), b - bv, b]
            vs = [za, za + bv, (za + zb) / 2 + g.rng.uniform(-0.2, 0.2) * chh, zb - bv, zb]
            verts = []
            for jz in range(5):
                for jx in range(5):
                    edge = jx in (0, 4) or jz in (0, 4)
                    inner = jx in (1, 3) or jz in (1, 3)
                    yy = 0.0 if edge else (-p + g.rng.uniform(-0.006, 0.006) if inner else -p - g.rng.uniform(0.4, 1.0) * rough)
                    verts.append((us[jx], yy, vs[jz]))
            faces = [(jz * 5 + jx, jz * 5 + jx + 1, (jz + 1) * 5 + jx + 1, (jz + 1) * 5 + jx) for jz in range(4) for jx in range(4)]
            g.add(mat, verts, faces, g.jit(tint, jit, 0.015))


def face_with_hole(g, mat, outline, x0, x1, z0, z1, centre, tint=WHITE, y=0.0):
    """A wall face in the wall-local frame (outside is -y) with an opening of any shape that reaches its bottom edge:
    outline is the opening's edge [(x, z)] from its bottom left corner up and over to its bottom right, centre a point
    inside it. The face is a fan of pieces between the opening and the rectangle x0..x1, z0..z1."""
    def hit(p):
        dx, dz = p[0] - centre[0], p[1] - centre[1]
        best = None
        for edge, (lim, ax) in enumerate(((x0, 0), (z1, 1), (x1, 0), (z0, 1))):
            d = dx if ax == 0 else dz
            if abs(d) < 1e-9:
                continue
            tt = (lim - centre[ax]) / d
            if tt <= 0:
                continue
            q = (centre[0] + dx * tt, centre[1] + dz * tt)
            if x0 - 1e-6 <= q[0] <= x1 + 1e-6 and z0 - 1e-6 <= q[1] <= z1 + 1e-6 and (best is None or tt < best[0]):
                best = (tt, q, edge)
        return best[1], best[2]

    corners = {(3, 0): (x0, z0), (0, 1): (x0, z1), (1, 2): (x1, z1), (2, 3): (x1, z0)}
    Q = [hit(p) for p in outline]
    for k in range(len(outline) - 1):
        (qa, ea), (qb, eb) = Q[k], Q[k + 1]
        pts = [outline[k], outline[k + 1], qb]
        if ea != eb and (ea, eb) in corners:
            pts.append(corners[(ea, eb)])
        pts.append(qa)
        clean = []
        for p in pts:
            if not clean or math.hypot(p[0] - clean[-1][0], p[1] - clean[-1][1]) > 1e-5:
                clean.append(p)
        if len(clean) > 2 and math.hypot(clean[0][0] - clean[-1][0], clean[0][1] - clean[-1][1]) < 1e-5:
            clean.pop()
        if len(clean) >= 3:
            g.poly(mat, [(p[0], y, p[1]) for p in clean], (0, -1, 0), tint)


def wing_wall(g, wl, z_top, kf, z_bot, d=1, thick=0.9, mat="m_ashlar", tint=WHITE, pier=True, cope=True):
    """A retaining wing wall in a wall-local frame, from the origin along d * x for wl metres: its top falls kf per metre
    under sheared coping stones and it ends in a square pier with a pyramid cap."""
    def top(u):
        return z_top - abs(u) * kf

    xa, xb = (0.0, wl) if d > 0 else (-wl, 0.0)
    pts = [(xa, z_bot), (xb, z_bot), (xb, top(xb)), (xa, top(xa))]
    g.poly(mat, [(p[0], 0.0, p[1]) for p in pts], (0, -1, 0), tint)
    g.poly(mat, [(p[0], thick, p[1]) for p in pts], (0, 1, 0), tint)
    if cope:
        with g.at(M=frame_axes((0, 0, z_top), (1, 0, -kf * d), (0, 1, 0), (0, 0, 1))):
            coping_row(g, xa + (0.05 if d > 0 else 0.5), xb - (0.5 if d > 0 else 0.05), -0.07, thick + 0.07, -0.02, 0.20, block=0.95, ch=0.035)
    if pier:
        xe = xb if d > 0 else xa
        ze = top(xe)
        g.box(mat, (xe - 0.55, -0.12, z_bot), (xe + 0.55, thick + 0.12, ze + 0.35), tint=tint, skip=("-z",))
        g.box("m_stone", (xe - 0.63, -0.20, ze + 0.35), (xe + 0.63, thick + 0.20, ze + 0.55), ch=0.04, tint=STONE, jit=0.11)
        g.convex("m_stone", [(xe - 0.55, -0.12, ze + 0.55), (xe + 0.55, -0.12, ze + 0.55), (xe + 0.55, thick + 0.12, ze + 0.55), (xe - 0.55, thick + 0.12, ze + 0.55),
                             (xe, thick / 2, ze + 0.85)], [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], g.jit(STONE, 0.04))


def heap(g, cx, cy, z, rx, ry, h, mat="m_coal", tint=COAL, rings=5, seg=14, rough=0.22, lumps=0, lump=0.11):
    """A heap of loose lumps (coal, stone): a faceted mound, every facet a little different, with `lumps` separate
    pieces lying on it and spilled round its foot."""
    v = [(cx + g.rng.uniform(-0.1, 0.1) * rx, cy + g.rng.uniform(-0.1, 0.1) * ry, z + h)]
    for i in range(1, rings + 1):
        t = i / rings
        for j in range(seg):
            a = 2 * math.pi * (j + 0.5 * (i % 2)) / seg
            k = t * (1 + g.rng.uniform(-rough, rough) * 0.5)
            zz = z + h * max(0.0, (1 - t) ** 1.25) * (1 + g.rng.uniform(-rough, rough)) - (0.05 if i == rings else 0.0)
            v.append((cx + rx * k * math.cos(a), cy + ry * k * math.sin(a), zz))
    faces = [(0, 1 + j, 1 + (j + 1) % seg) for j in range(seg)]
    for i in range(1, rings):
        a0, b0 = 1 + (i - 1) * seg, 1 + i * seg
        for j in range(seg):
            j1 = (j + 1) % seg
            if i % 2:
                faces += [(a0 + j, b0 + j, a0 + j1), (a0 + j1, b0 + j, b0 + j1)]
            else:
                faces += [(a0 + j, b0 + j, b0 + j1), (a0 + j, b0 + j1, a0 + j1)]
    for f in faces:
        g.add(mat, [v[i] for i in f], [(0, 1, 2)], g.jit(tint, 0.5))
    for _ in range(lumps):
        a, t = g.rng.uniform(0, 2 * math.pi), g.rng.uniform(0.0, 1.12) ** 0.7
        zz = z + h * max(0.0, 1 - t) ** 1.25
        sz = lump * g.rng.uniform(0.6, 1.5)
        with g.at((cx + rx * t * math.cos(a), cy + ry * t * math.sin(a), zz + sz * 0.25), rot_z=g.rng.uniform(0, 90)):
            g.box(mat, (-sz * g.rng.uniform(0.4, 0.6), -sz * g.rng.uniform(0.35, 0.55), -sz * 0.4), (sz * g.rng.uniform(0.4, 0.6), sz * g.rng.uniform(0.35, 0.55), sz * g.rng.uniform(0.25, 0.5)),
                  ch=sz * 0.18, tint=g.jit(tint, 0.6))


# ---------------------------------------------------------------- ironwork and canopy parts

def dagger_boards(g, a0, a1, top, drop, t0, t1, axis="y", pitch=0.135, tint=CREAM_LT, mat="m_paint"):
    """A dagger-board valance: separate pointed boards from a0 to a1 along the polygon's first axis, hanging `drop` below
    top (a number, or a function of the position), let into whatever is behind them (t0..t1 on the extrusion axis)."""
    n = max(1, round(abs(a1 - a0) / pitch))
    for i in range(n):
        u0, u1 = a0 + i * (a1 - a0) / n, a0 + (i + 1) * (a1 - a0) / n
        u0, u1 = min(u0, u1), max(u0, u1)
        w = u1 - u0
        tp = top((u0 + u1) / 2) if callable(top) else top
        d = drop * (1 + g.rng.uniform(-0.012, 0.012))
        g.prism(mat, [(u0 + 0.005, tp), (u1 - 0.005, tp), (u1 - 0.005, tp - d + w * 0.55), ((u0 + u1) / 2, tp - d), (u0 + 0.005, tp - d + w * 0.55)], t0, t1, axis=axis,
                tint=g.jit(tint, 0.035))


@_iron
def iron_column(g, x, y, z, H, tint=GREEN, seg=12, base=True, k=1.0, mat="m_paint"):
    """A cast-iron column standing on z, H tall: plinth, swelling base, tapered shaft, astragal, flared capital."""
    col = [(0, 0.0), (0.15 * k, 0.0), (0.15 * k, 0.06), (0.125 * k, 0.085), (0.125 * k, 0.30), (0.105 * k, 0.33), (0.088 * k, 0.37), (0.076 * k, 0.42), (0.070 * k, 0.50),
           (0.058 * k, H - 0.52), (0.058 * k, H - 0.47), (0.078 * k, H - 0.455), (0.078 * k, H - 0.42), (0.058 * k, H - 0.405), (0.056 * k, H - 0.24), (0.075 * k, H - 0.16),
           (0.115 * k, H - 0.07), (0.13 * k, H - 0.05), (0.13 * k, H), (0, H)]
    g.lathe(mat, col, seg, center=(x, y, z - 0.03), tint=tint)
    if base:
        g.box("m_stone", (x - 0.21 * k, y - 0.21 * k, z - 0.05), (x + 0.21 * k, y + 0.21 * k, z + 0.035), ch=0.02, tint=g.jit(STONE, 0.04))


@_iron
def scroll_bracket(g, z_top, R, sgn=1, x0=0.05, rise=None, tint=GREEN, tint2=GREEN_LT, t=0.016, mat="m_paint", rings=True):
    """A cast spandrel bracket in the local XZ plane at y = 0: a quarter arc from the column (x = x0, R below z_top) out to
    x = sgn * R at z_top, with two rings in the corner. rise: the arc's height if it is not R (an elliptical arc)."""
    rise = rise or R
    sec = [(-t, -t), (t, -t), (t, t), (-t, t)]
    path = [(sgn * (x0 + (R - x0) * (1 - math.cos(a))), 0.0, z_top - rise + rise * math.sin(a)) for a in np.linspace(0, math.pi / 2, 10)]
    g.sweep(mat, sec, path, tint=tint, up=(0, 1, 0))
    if rings:
        r1 = 0.30 * min(R, rise)
        r2 = 0.16 * min(R, rise)
        for rr, cx in ((r1, x0 + 0.01 + r1), (r2, x0 + 0.01 + 2 * r1 + r2 * 0.9)):
            ring = [(sgn * (cx + rr * math.cos(a)), 0.0, z_top - 0.015 - rr + rr * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)]
            g.sweep(mat, [(-t * 0.75, -t * 0.8), (t * 0.75, -t * 0.8), (t * 0.75, t * 0.8), (-t * 0.75, t * 0.8)], ring, closed=True, tint=tint2, up=(0, 1, 0))


def _clip_x(poly, x0, x1):
    """Clips a convex polygon [(x, z)] to x0 <= x <= x1."""
    for lim, keep in ((x0, lambda p: p[0] >= x0 - 1e-9), (x1, lambda p: p[0] <= x1 + 1e-9)):
        out = []
        for i in range(len(poly)):
            a, b = poly[i], poly[(i + 1) % len(poly)]
            if keep(a):
                out.append(a)
            if keep(a) != keep(b):
                tt = (lim - a[0]) / (b[0] - a[0])
                out.append((lim, a[1] + tt * (b[1] - a[1])))
        poly = out
        if len(poly) < 3:
            return []
    return poly


@_iron
def lattice(g, x0, x1, z0, z1, pitch=0.42, bar=0.05, t=0.010, tint=CREAM_LT, mat="m_paint"):
    """A riveted lattice panel in the local XZ plane: flat bars at +-45 degrees in two layers (y 0..t and t..2t)."""
    h = z1 - z0
    w = bar / math.sqrt(2.0)
    n0 = int(math.floor((x0 - h) / pitch)) - 1
    n1 = int(math.ceil(x1 / pitch)) + 1
    for i in range(n0, n1 + 1):
        xa = i * pitch + (x0 % pitch)
        for layer, d in ((0, 1), (1, -1)):
            if d > 0:
                poly = [(xa - w, z0), (xa + w, z0), (xa + h + w, z1), (xa + h - w, z1)]
            else:
                poly = [(xa + h - w, z0), (xa + h + w, z0), (xa + w, z1), (xa - w, z1)]
            poly = _clip_x(poly, x0, x1)
            if len(poly) >= 3:
                g.prism(mat, poly, layer * (t + 0.002), layer * (t + 0.002) + t, axis="y", tint=g.jit(tint, 0.03))


@_iron
def wall_lamp(g, x, z, arm=0.55, name=None, tint=BLACK):
    """A gas lantern on a scrolled iron bracket, in a wall-local frame (it stands out toward -y). The panes are the
    emit_lamp slot, so the engine can light it at dusk and in winter; the anchor is the flame."""
    P = "m_paint"
    sec = [(-0.014, -0.014), (0.014, -0.014), (0.014, 0.014), (-0.014, 0.014)]
    g.box(P, (x - 0.05, -0.03, z - 0.30), (x + 0.05, 0.012, z + 0.14), ch=0.006, tint=tint)
    g.sweep(P, sec, [(x, 0.01, z + 0.08), (x, -arm, z + 0.08)], tint=tint, up=(1, 0, 0))
    g.sweep(P, sec, [(x, -0.01 - 0.34 * (1 - math.cos(a)), z - 0.26 + 0.34 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 7)], tint=tint, up=(1, 0, 0))
    cy, cz = -arm, z + 0.08
    g.lathe(P, [(0.16, -0.225), (0.185, -0.215), (0.17, -0.20), (0.03, -0.12), (0.012, -0.10), (0.012, 0.0)], 6, center=(x, cy, cz), tint=tint, smooth=False)       # the hood
    g.lathe("emit_lamp", [(0.085, -0.50), (0.15, -0.225)], 6, center=(x, cy, cz), smooth=False)                                                             # the panes
    g.lathe(P, [(0, -0.56), (0.05, -0.55), (0.095, -0.52), (0.095, -0.50), (0.0, -0.50)], 6, center=(x, cy, cz), tint=tint, smooth=False)                      # the base
    for k in range(6):
        a = 2 * math.pi * k / 6
        g.sweep(P, [(-0.007, -0.007), (0.007, -0.007), (0.007, 0.007), (-0.007, 0.007)],
                [(x + 0.087 * math.cos(a), cy + 0.087 * math.sin(a), cz - 0.50), (x + 0.152 * math.cos(a), cy + 0.152 * math.sin(a), cz - 0.225)], tint=tint, smooth=False)
    g.lathe("m_metal", [(0, 0.0), (0.022, 0.0), (0.012, 0.03), (0.02, 0.05), (0, 0.075)], 6, center=(x, cy, cz), tint=BRASS)
    if name:
        g.anchor(name, (x, cy, cz - 0.36))


def quick_report(g, asset_id, budget=(20, 60000), ignore=(), gap=0.07):
    """The geometry report for a kit-built asset, as one part in which every stone, slate and board is its own island by
    design. The gap threshold is 7 cm because the report samples gaps at vertices and cannot see a rail crossing a pale
    mid-span or a collar round a stack. ignore: checks that do not apply (ground_contact for pieces whose origin is not
    on the ground: platforms' canopies, the footbridge, the viaduct). Returns the report; prints one line."""
    from lib import report
    plan = {"asset": asset_id, "budget_tris": list(budget), "ground": {"sink_min": 0.0, "sink_max": 0.2}, "thresholds": {"gap_m": gap},
            "parts": [{"name": asset_id, "attach": "ground", "islands": [1, 99999], "open": True, "flat_ok": True, "allow_primitive": True}]}
    ob = self_ob = g.to_object(asset_id)
    ob["part"] = asset_id
    rep = report.check([ob], plan, out=wb.out(asset_id + "_report.json"), verbose=False)
    shapes.remove(self_ob)
    bad = [c for c in rep["checks"] if not c["pass"] and c["check"] not in ignore]
    print(f"report: {asset_id}: " + ("PASS" if not bad else "FAIL " + "; ".join(f"{c['check']}: {str(c['detail'])[:260]}" for c in bad)))
    rep["pass_applicable"] = not bad
    if "coincident" in ARGS:
        g.coincident(None, top=7)
    return rep


# ---------------------------------------------------------------- the lived-in layer: weeds and clutter

WEED = (0.095, 0.145, 0.050)


def weeds(g, x0, x1, n=14, reach=0.30, h=0.34, y=0.0, z=0.0, tint=WEED, clump=True):
    """Grass and nettles along the foot of a wall, in a wall-local frame (they grow on the outside, -y): `n` tufts
    between x0 and x1, gathered into a few clumps with bare lengths between, each a fan of blades. Slot foliage_weeds;
    vertex alpha is the sway (0 at the root, 1 at the tip)."""
    centres = [g.rng.uniform(x0, x1) for _ in range(max(1, n // 5))] if clump else None
    for _ in range(n):
        cx = (g.rng.choice(centres) + g.rng.gauss(0, 0.45)) if clump else g.rng.uniform(x0, x1)
        cx = min(max(cx, x0), x1)
        cy = y - g.rng.uniform(0.03, reach)
        hh = h * g.rng.uniform(0.5, 1.5)
        tt = g.jit(tint, 0.25, 0.12)
        V, F, A = [], [], []
        for b in range(g.rng.randrange(6, 11)):
            a = g.rng.uniform(0, 2 * math.pi)
            lean = g.rng.uniform(0.05, 0.42) * hh
            w = g.rng.uniform(0.012, 0.03)
            bx, by = cx + g.rng.uniform(-0.05, 0.05), cy + g.rng.uniform(-0.05, 0.05)
            tip = (bx + lean * math.cos(a), by + lean * math.sin(a), z + hh * g.rng.uniform(0.6, 1.0))
            mid = (bx + 0.45 * lean * math.cos(a), by + 0.45 * lean * math.sin(a), z + 0.55 * (tip[2] - z))
            px, py = -math.sin(a) * w, math.cos(a) * w
            i0 = len(V)
            V += [(bx - px, by - py, z - 0.03), (bx + px, by + py, z - 0.03), (mid[0] + px * 0.7, mid[1] + py * 0.7, mid[2]), (mid[0] - px * 0.7, mid[1] - py * 0.7, mid[2]), tip]
            F += [(i0, i0 + 1, i0 + 2, i0 + 3), (i0 + 3, i0 + 2, i0 + 4)]
            A += [(0.0, 0.0, 0.5, 0.5), (0.5, 0.5, 1.0)]
        g.add("foliage_weeds", V, F, tt, alpha=A)


def churn(g, x, y, z, k=1.0, tint=(0.40, 0.42, 0.43)):
    """A milk churn, the thing every country platform has standing about."""
    prof = [(0, 0.0), (0.165, 0.0), (0.175, 0.03), (0.172, 0.40), (0.135, 0.51), (0.108, 0.55), (0.108, 0.615), (0.128, 0.635), (0.128, 0.665), (0.05, 0.675), (0, 0.675)]
    g.lathe("m_iron", [(r * k, zz * k) for r, zz in prof], 12, center=(x, y, z - 0.01), tint=g.jit(tint, 0.10))


def crate(g, x, y, z, sx=0.6, sy=0.45, sz=0.4, rot=0.0, tint=TIMBER_LT):
    """A slatted packing crate."""
    with g.at((x, y, z), rot_z=rot):
        g.box("m_matte", (-sx / 2 + 0.012, -sy / 2 + 0.012, 0.0), (sx / 2 - 0.012, sy / 2 - 0.012, sz - 0.01), tint=g.jit((tint[0] * 0.8, tint[1] * 0.8, tint[2] * 0.8), 0.1))
        n = 3
        for i in range(n):
            za = 0.01 + i * (sz - 0.02) / n
            for sgn in (-1, 1):
                g.box("m_matte", (-sx / 2, sgn * sy / 2 - 0.012, za + 0.012), (sx / 2, sgn * sy / 2 + 0.012, za + (sz - 0.02) / n - 0.012), ch=0.005, tint=g.jit(tint, 0.16))
                g.box("m_matte", (sgn * sx / 2 - 0.012, -sy / 2, za + 0.012), (sgn * sx / 2 + 0.012, sy / 2, za + (sz - 0.02) / n - 0.012), ch=0.005, tint=g.jit(tint, 0.16))
        g.box("m_matte", (-sx / 2 - 0.01, -sy / 2 - 0.01, sz - 0.03), (sx / 2 + 0.01, sy / 2 + 0.01, sz), ch=0.006, tint=g.jit(tint, 0.12))


def ladder(g, x, z0, z1, lean=0.9, w=0.42, tint=TIMBER_LT):
    """A ladder left leaning against a wall (wall-local frame): feet `lean` metres out, top against the wall at z1."""
    n = max(3, int((z1 - z0) / 0.29))
    sec = [(-0.02, -0.03), (0.02, -0.03), (0.02, 0.03), (-0.02, 0.03)]
    for sgn in (-1, 1):
        g.sweep("m_matte", sec, [(x + sgn * w / 2, -lean, z0 - 0.02), (x + sgn * w / 2, -0.03, z1)], tint=g.jit(tint, 0.1), smooth=False, up=(1, 0, 0))
    for i in range(1, n):
        t = i / n
        g.box("m_matte", (x - w / 2, -lean * (1 - t) - 0.015 - 0.03 * t, z0 + (z1 - z0) * t - 0.015), (x + w / 2, -lean * (1 - t) + 0.015 - 0.03 * t, z0 + (z1 - z0) * t + 0.015), tint=g.jit(tint, 0.12))


# ---------------------------------------------------------------- finishing, export, review

def finish(g, name, shade=None):
    """The one mesh of an asset, ready for wb.export_asset. Without a shade of its own it gets the standard weather()."""
    ob = g.to_object(name, shade=shade if shade is not None else weather(seed=len(name)))
    shapes.triangulate(ob)
    return ob


AGE = {"station_building_a": 0.45, "platform_canopy_8m": 0.5, "platform_canopy_end": 0.5, "footbridge_a": 0.5, "viaduct_arch_8m": 0.7, "viaduct_abutment": 0.7,
       "viaduct_pier_base": 0.7, "tunnel_portal_a": 0.7, "signal_box_a": 0.45, "water_tower_a": 0.6, "goods_shed_a": 0.55, "coal_stage_a": 0.75,
       "bridge_road_stone_a": 0.7, "retaining_wall_8m": 0.65}        # suggested age for the weathering layer; platforms 0.5


def export_asset(ob, asset_id, anchors=None, footprint=None, notes="", ground=True, extra=None, category="building", wmask_ground_z="auto", strict=True,
                 parts=None, part_kind=None):
    """wmask_ground_z: the ground the weathering mask measures contact dirt from: "auto" (z = 0), a height, or None for
    pieces that do not stand on anything at their own origin (viaduct, canopy end)."""
    preview_tints(False)
    extra = dict(extra or {})
    extra.setdefault("age", AGE.get(asset_id, 0.5))
    side = wb.export_asset(ob, asset_id, category, footprint_tiles=footprint, anchors=anchors or {}, notes=notes, vertex_color="ACTIVE",
                           ground=ground, extra=extra, wmask_ground_z=wmask_ground_z, strict=strict, parts=parts, part_kind=part_kind)
    preview_tints(True)
    return side


def gamecam(objects, path, **kw):
    """wb.gamecam for this area. the build PC's GPU is shared by every job and Cycles dies when its memory runs out, so:
      --norender        skip every render (exports and reports only: seconds)
      --samples=N       samples per pixel (default 64; the denoiser is on)
      --res=W           render width (default 1920; height follows 16:9 unless the call sets res)"""
    if "norender" in ARGS:
        return path
    kw.setdefault("samples", int(ARGS.get("samples", 64)))
    if "res" in ARGS and "res" not in kw:
        w = int(ARGS["res"])
        kw["res"] = (w, w * 9 // 16)
    preview_tints(True)
    return wb.gamecam(objects, path, **kw)


def shots(objects, asset_id, which=("far", "near"), **kw):
    for i, s in enumerate(which):
        gamecam(objects, wb.out(f"{asset_id}_{i + 1:02d}_{s}.jpg"), shot=s, **kw)


ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
if "cpumask" in ARGS:      # bake the weathering masks on the CPU at below-normal priority (a long GPU queue)
    os.environ["TTD_WMASK_DEVICE"] = "CPU"
if "nomask" in ARGS:            # trial builds: skip the weathering mask bake
    os.environ["TTD_WMASK"] = "0"
