"""Village materials: the slot table, the GPT-image swatches behind it, and the palette.

Every slot is standard glTF PBR (base colour, normal, ORM) with a tiling texture shared by the whole kit, multiplied by the
vertex colour "Color" (tint per tile, per board, per paint colour). Slots without a swatch are flat colours carried entirely
by the vertex tint. The swatches are GPT-image outputs in art/2d/village/swatch_*/ (or the shared ones in art/2d/world/ when
they exist); this module only cleans them (delight, heal the seams) and derives normal and roughness maps from them.
"""
import json
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
WORK = os.path.join(ROOT, "art", "work", "village", "tex")
WORLD = os.environ.get("TTD_TEXTURES") or r"C:\ttd\textures\world"   # the shared library, built on the build PC by the world-texture work


def srgb(hexstr):
    """'#RRGGBB' to linear RGB."""
    h = hexstr.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(((x + 0.055) / 1.055) ** 2.4 if x > 0.04045 else x / 12.92 for x in c)


# slot -> swatch (folder name under art/2d/village/swatch_<name>/<name>.png), tile size in metres, roughness rule,
#         flat: the colour used while a swatch is missing (linear), mean: pull the swatch's mean colour to this (sRGB hex)
SLOTS = {
    # masonry and roofs: the shared photographic library (art/2d/world), used at its own colour; tints stay near 1
    "m_brick_red": dict(tex="brick_red", world="brick_red", tile=2.0, rough=(0.9, -0.06, 0.03), flat=srgb("#86513F"), normal=1.2, mean="#86513F", sat=1.35),   # the photograph is grey-brown (#6F5B4D): lifted to a real red brick
    "m_brick_buff": dict(tex="brick_brown", world="brick_buff", tile=2.2, rough=(0.9, -0.06, 0.03), flat=srgb("#B09270"), normal=1.2, mean="#B09270", sat=1.25),
    # the town's clays and roofs (2d and colour, 15 Nov: art/2d/world/, built into the shared library on the build PC); repeat sizes from the library
    "m_brick_red_stock": dict(tex="brick_red", world="brick_red_b", tile=2.6, rough=(0.9, -0.06, 0.03), flat=srgb("#9D6648"), normal=1.2),
    "m_brick_red_deep": dict(tex="brick_red", world="brick_red_c", tile=2.6, rough=(0.88, -0.06, 0.03), flat=srgb("#733C2F"), normal=1.1),
    "m_brick_yellow": dict(tex="brick_brown", world="brick_yellow_b", tile=2.6, rough=(0.9, -0.06, 0.03), flat=srgb("#B38E5B"), normal=1.2),
    "m_brick_wirecut": dict(tex="brick_brown", world="brick_buff_b", tile=2.6, rough=(0.88, -0.06, 0.03), flat=srgb("#A58566"), normal=1.0),
    "m_brick_engineering": dict(tex="brick_brown", world="brick_engineering_b", tile=2.6, rough=(0.8, -0.06, 0.03), flat=srgb("#5F5757"), normal=1.0),
    "m_brick_purple": dict(tex="brick_brown", world="brick_purple_b", tile=2.6, rough=(0.9, -0.06, 0.03), flat=srgb("#735850"), normal=1.2),
    "m_brick_polychrome": dict(tex="brick_red", world="brick_polychrome_b", tile=2.6, rough=(0.9, -0.06, 0.03), flat=srgb("#8A5A44"), normal=1.2),
    "m_roof_slate_b": dict(tex="slate", world="roof_slate_b", tile=2.6, rough=(0.78, -0.08, 0.04), flat=srgb("#575961"), normal=0.35, rows=12),
    "m_roof_clay_b": dict(tex="roof_clay", world="roof_tile_clay_b", tile=2.4, rough=(0.93, -0.04, 0.03), flat=srgb("#98573E"), normal=0.15, rows=24),
    "m_roof_clay_c": dict(tex="roof_clay", world="roof_tile_clay_c", tile=2.4, rough=(0.93, -0.04, 0.03), flat=srgb("#865142"), normal=0.15, rows=24),
    "m_roof_clay_pantile": dict(tex="roof_clay", world="roof_pantile_b", tile=2.6, rough=(0.92, -0.04, 0.03), flat=srgb("#B4633E"), normal=0.2, rows=12),
    "m_roof_clay_concrete": dict(tex="roof_clay", world="roof_concrete_tile", tile=2.6, rough=(0.9, -0.04, 0.03), flat=srgb("#7F4E3B"), normal=0.2, rows=10),
    "m_roof_clay_concrete_grey": dict(tex="roof_clay", world="roof_concrete_tile_grey", tile=2.6, rough=(0.9, -0.04, 0.03), flat=srgb("#6D635C"), normal=0.2, rows=10),
    "m_brick_lime": dict(tex="brick_brown", world="brick_buff", tile=2.2, rough=(0.9, -0.06, 0.03), flat=srgb("#CFC6AE"), normal=1.2, mean="#CFC6AE", sat=0.8),   # limewashed brick
    "m_plaster": dict(tex="plaster", world="plaster_cream", tile=2.0, rough=(0.92, -0.04, 0.02), flat=srgb("#B5A98B"), normal=0.12),
    "m_plaster_ochre": dict(tex="plaster", world="plaster_ochre", tile=2.0, rough=(0.92, -0.04, 0.02), flat=srgb("#B89765"), normal=0.12),
    # dressed stone in single pieces (sills, lintels, copings, steps, quoins): the plaster photograph levelled to limestone, no block joints
    "m_ashlar_trim": dict(tex="plaster", world="plaster_cream", tile=2.0, rough=(0.9, -0.04, 0.02), flat=srgb("#B3A88F"), normal=0.12, mean="#B3A88F", sat=0.7),
    "m_stone_ashlar": dict(tex="stone_ashlar", world="limestone_ashlar", tile=2.4, rough=(0.9, -0.05, 0.03), flat=srgb("#8F897B"), normal=1.0),
    "m_stone_rubble": dict(tex="stone_rubble", world="stone_rubble", tile=2.4, rough=(0.92, -0.05, 0.03), flat=srgb("#867D6F"), normal=1.3),
    # roofs: the photographed courses; `rows` is the number of courses in the photograph (the geometry's gauge follows it)
    "m_roof_clay": dict(tex="roof_clay", world="roof_tile_clay", tile=1.0, rough=(0.93, -0.04, 0.03), flat=srgb("#8E5640"), normal=0.15, rows=23, mean="#8E5640", sat=1.3),   # source #665242: lifted to real clay
    "m_roof_slate": dict(tex="slate", world="roof_slate", tile=1.0, rough=(0.78, -0.08, 0.04), flat=srgb("#6A6A6A"), normal=0.35, rows=12),
    # plain fired clay and plain slate (ridge tiles, chimney pots, replaced tiles): my own swatches, levelled to the photographs
    "m_roof_clay_plain": dict(tex="roof_clay", tile=1.0, rough=(0.93, -0.04, 0.03), flat=srgb("#8E5640"), normal=0.15, mean="#8E5640", sat=1.0),
    "m_roof_slate_plain": dict(tex="slate", tile=1.0, rough=(0.78, -0.08, 0.04), flat=srgb("#545A64"), normal=0.35, mean="#545A64", sat=1.0),
    "m_timber": dict(tex="timber", world="timber_dark", tile=1.0, rough=(0.85, -0.06, 0.03), flat=srgb("#554F49"), normal=0.5),          # tarred and dark oak
    "m_timber_bare": dict(tex="timber", world="timber_weathered", tile=1.0, rough=(0.9, -0.06, 0.03), flat=srgb("#827B70"), normal=0.5),   # bare grey wood
    "m_cobble": dict(tex="cobble", world="cobblestone", tile=2.0, rough=(0.88, -0.06, 0.03), flat=srgb("#8C8374"), normal=1.4, mean="#8C8374", sat=1.0),   # warm grey setts, not near black
    "m_paving": dict(tex="cobble", world="paving_flagstone", tile=2.0, rough=(0.88, -0.06, 0.03), flat=srgb("#A39A88"), normal=1.0, mean="#A39A88", sat=1.0),   # pale buff flags
    "m_paint": dict(tex=None, tile=1.0, rough=0.5, flat=(1, 1, 1)),               # painted joinery only (peels to grey wood in the engine); colour from the tint
    "m_iron": dict(tex=None, tile=1.0, rough=0.55, flat=(1, 1, 1)),               # painted cast and wrought iron: gutters, pipes, railings, hinges, hoops
    "m_brass": dict(tex=None, tile=1.0, rough=0.38, flat=(1, 1, 1), metal=1.0),   # door furniture, bells, gilding
    "m_matte": dict(tex=None, tile=1.0, rough=0.9, flat=(1, 1, 1)),               # lead, canvas, sacking, produce: matte, colour from the tint
    "nosnow_interior": dict(tex=None, tile=1.0, rough=0.95, flat=(1, 1, 1)),      # what is behind the glass: darkness and curtains
    "nosnow_under": dict(tex=None, tile=1.0, rough=0.95, flat=(1, 1, 1)),         # undersides that must never take snow
    "glass_window": dict(tex=None, tile=1.0, rough=0.06, flat=(0.04, 0.05, 0.06), alpha=0.3),
    "emit_hearth": dict(tex=None, tile=1.0, rough=0.5, flat=(1.0, 0.42, 0.08), emit=6.0),
    "emit_window": dict(tex=None, tile=1.0, rough=0.5, flat=(1.0, 0.72, 0.38), emit=1.5),
    "emit_room": dict(tex=None, tile=1.0, rough=0.9, flat=(1.0, 0.78, 0.52), emit=0.8),   # 2050: the ceiling of a room with the lights on, seen through the glass
    # ---- the 2050 town (t2050.py). Slot names choose the weathering class: m_stone_* weathers as ashlar (rain streaks, algae, moss),
    # m_timber_* as timber (silvers, damp at the foot), m_iron as iron (rust), m_paving_* as paving, everything else as plain grime
    "m_stone_concrete": dict(tex="concrete_2050", tile=2.4, rough=(0.86, -0.05, 0.03), flat=srgb("#8C8A84"), normal=0.35),   # the structures artist's photograph
    # larch cladding gone silver: the photographed boards a little narrower (13 cm), cooler, and with the board-to-board contrast
    # taken down (colflat), because a whole facade of it must read as one silver wall of boards and not as patches
    "m_timber_clad": dict(tex="timber", world="timber_weathered", tile=2.0, rough=(0.9, -0.06, 0.03), flat=srgb("#8C877F"), normal=0.5, mean="#8C877F", sat=0.6, colflat=0.65,
                          cover_scale=0.78),
    "m_timber_new": dict(tex="timber", world="timber_weathered", tile=2.0, rough=(0.85, -0.06, 0.03), flat=srgb("#9A8262"), normal=0.5, mean="#978365", sat=0.8, colflat=0.5,
                         cover_scale=0.78),   # replaced boards and glulam: larch that has not gone grey yet
    # the eras (eras.py): white concrete of The Quiet, white render of the 1930s
    "m_stone_concrete_white": dict(tex="concrete_2050", tile=2.4, rough=(0.84, -0.05, 0.03), flat=srgb("#C9C6BE"), normal=0.3, mean="#C4C1B8", sat=0.35),
    "m_plaster_white": dict(tex="plaster", world="plaster_cream", tile=2.0, rough=(0.92, -0.04, 0.02), flat=srgb("#D2CFC6"), normal=0.12, mean="#CFCBC0", sat=0.3),
    "emit_sodium": dict(tex=None, tile=1.0, rough=0.5, flat=(1.0, 0.5, 0.12), emit=3.0),      # low-pressure sodium lamps in the stair towers of the 1960s
    "m_lawn": dict(tex="hedge", world="grass_flock_a", tile=7.2, rough=(0.92, -0.03, 0.02), flat=srgb("#6A7235"), normal=0.8),   # a mown front lawn
    "m_planting": dict(tex="hedge", world="leaf_surface_broadleaf", tile=0.9, rough=(0.85, -0.04, 0.03), flat=srgb("#5E7A3A"), normal=0.6),   # dense planting in planters, seen from above
    "m_sedum": dict(tex="sedum_2050", tile=3.0, rough=(0.95, -0.02, 0.02), flat=srgb("#66703F"), normal=0.6),
    "m_solar": dict(tex="solar_2050", tile=0.66, rough=0.22, flat=srgb("#171A22"), raw=True),
    "m_paving_gravel": dict(tex="cobble", world="ballast_fine", tile=1.5, rough=(0.92, -0.04, 0.03), flat=srgb("#8A8378"), normal=1.0),
    "m_sign_cafe": dict(tex="sign_cafe", tile=1.0, rough=0.45, flat=srgb("#2F4A3C"), raw=True),
    "m_sign_shop": dict(tex="sign_shop", tile=1.0, rough=0.45, flat=srgb("#8A4B3A"), raw=True),
    # the town's signs (art/blender/town/signs.py): fascias, enamel, ghost signs and posters of an era packed in one atlas; UVs are atlas UVs
    "m_signs_1890": dict(tex="signs_1890", tile=1.0, rough=0.55, flat=srgb("#5A4A3A"), raw=True),
    "m_signs_1930": dict(tex="signs_1930", tile=1.0, rough=0.4, flat=srgb("#2A3A30"), raw=True),
    "m_signs_1965": dict(tex="signs_1965", tile=1.0, rough=0.4, flat=srgb("#B8642E"), raw=True),
    "m_signs_1995": dict(tex="signs_1995", tile=1.0, rough=0.4, flat=srgb("#2E4A5A"), raw=True),
    "m_signs_city": dict(tex="signs_city", tile=1.0, rough=0.35, flat=srgb("#2A2C30"), raw=True),
    "m_signs_2045": dict(tex="signs_2045", tile=1.0, rough=0.5, flat=srgb("#3A3C3E"), raw=True),
    "m_display_1890": dict(tex="display_1890", tile=1.0, rough=0.7, flat=srgb("#6A5A48"), raw=True),
    "m_alu": dict(tex=None, tile=1.0, rough=0.42, flat=(1, 1, 1), metal=0.0),      # powder-coated aluminium and coated steel: frames, copings, casings; colour from the tint
    "m_zinc": dict(tex=None, tile=1.0, rough=0.5, flat=(1, 1, 1), metal=0.85),     # galvanised steel and zinc: posts, railings, standing seams
    # review scenes only (never exported): a photographic ground
    "m_review_grass": dict(tex="hedge", world="grass_rough", tile=4.0, rough=(0.9, 0, 0), flat=srgb("#656440"), normal=1.0),
    "m_review_pasture": dict(tex="hedge", world="pasture", tile=10.0, rough=(0.9, 0, 0), flat=srgb("#6C7431"), normal=1.0),
    "m_review_lane": dict(tex="hedge", world="earth_path", tile=6.0, rough=(0.9, 0, 0), flat=srgb("#837665"), normal=1.0),
}

_CACHE = {}
_TEX = {}


_TILE = {}


def tile_of(slot):
    """Metres covered by one repeat of the slot's texture: (along U, along V)."""
    return _TILE.get(slot, (1.0, 1.0))


def _source(name):
    if name.startswith(("signs_", "display_")):
        town = os.path.join(HERE, "..", "town")
        if town not in sys.path:
            sys.path.append(town)
        import town_signs
        try:
            return town_signs.build(name)
        except Exception as e:  # noqa: BLE001  (a missing sign atlas must not stop a build: the slot falls back to its flat colour)
            print(f"mats: sign atlas {name} failed: {type(e).__name__}: {e}")
            return None
    for p in (os.path.join(ROOT, "art", "2d", "world", name + ".png"), os.path.join(ROOT, "art", "2d", "world", name, name + ".png"),
              os.path.join(ROOT, "art", "2d", "village", "swatch_" + name, name + ".png"),
              os.path.join(ROOT, "art", "2d", "village", name + "_2050", name + ".png"),
              os.path.join(ROOT, "art", "2d", "railstruct", "swatch_" + name, name + ".png")):
        if os.path.exists(p):
            return p
    return None


def prepare_textures(size=1024, verbose=True):
    """Processes every available swatch once (cached in art/work/village/tex on the machine that builds). Call before building."""
    sys.path.insert(0, os.path.join(ROOT, "art", "tools"))
    import asset_textures as tex
    from lib import bake, img
    os.makedirs(WORK, exist_ok=True)
    report = {}
    world = {}
    try:
        with open(os.path.join(WORLD, "index.json")) as f:
            wi = json.load(f)
        world = {t["name"]: t for t in (wi["textures"].values() if isinstance(wi["textures"], dict) else wi["textures"])}
    except Exception as e:  # noqa: BLE001
        print("mats: no shared world library here:", e)
    for slot, s in SLOTS.items():
        name = s.get("tex")
        if not name:
            continue
        wname = s.get("world")
        if wname in world and all(os.path.exists(os.path.join(WORLD, world[wname]["files"][k])) for k in ("albedo", "normal", "orm")):
            t = world[wname]
            paths = {"a": os.path.join(WORLD, t["files"]["albedo"]), "n": os.path.join(WORLD, t["files"]["normal"]), "orm": os.path.join(WORLD, t["files"]["orm"])}
            if s.get("mean") or s.get("sat") is not None:
                # same surface, levelled to a neutral so the vertex tint decides the colour (plaster, dressed stone)
                out = os.path.join(WORK, f"world_{slot}_a.png")
                st = os.stat(paths["a"])
                tag = os.path.join(WORK, f"world_{slot}.txt")
                key = f"{st.st_size}:{s.get('mean')}:{s.get('sat')}:{s.get('colflat')}"
                if not (os.path.exists(out) and os.path.exists(tag) and open(tag).read() == key):
                    lin = img.to_lin(img.load(paths["a"])[..., :3])
                    if s.get("colflat"):
                        # upright boards: pull each column of the photograph toward the mean tone (board against board), keep grain and knots
                        y = np.maximum(img.luma(lin), 1e-4)
                        colm = y.mean(0, keepdims=True)
                        lin = lin * ((y.mean() / colm) ** s["colflat"])[..., None]
                    if s.get("sat") is not None:
                        y = img.luma(lin)[..., None]
                        lin = y + (lin - y) * s["sat"]
                    if s.get("mean"):
                        lin = lin * (np.array(srgb(s["mean"]), np.float32) / np.maximum(lin.reshape(-1, 3).mean(0), 1e-4))
                    img.save(out, img.to_srgb(np.clip(lin, 0, 1)))
                    with open(tag, "w") as f:
                        f.write(key)
                paths["a"] = out
            _TEX[slot] = paths
            cm = t["covers_m"]
            _TILE[slot] = (float(cm[0]), float(cm[1])) if hasattr(cm, "__len__") else (float(cm), float(cm))
            if s.get("cover_scale"):
                _TILE[slot] = (_TILE[slot][0] * s["cover_scale"], _TILE[slot][1] * s["cover_scale"])
            report[slot] = {"source": "art/2d/world/" + wname, "shared": True, "covers_m": _TILE[slot]}
            if verbose:
                print(f"mats: {slot}: shared world texture {wname}, covers {_TILE[slot]}")
            continue
        src = _source(name)
        if not src:
            if verbose:
                print(f"mats: {slot}: no swatch '{name}' yet, flat colour")
            continue
        st = os.stat(src)
        key = f"{st.st_size}:{size}:{s.get('mean')}:{s.get('sat')}:{s['rough']}:{s.get('normal')}:{s['tile']}:v4"
        meta_path = os.path.join(WORK, slot + ".json")
        paths = {k: os.path.join(WORK, f"{slot}_{k}.png") for k in ("a", "n", "orm")}
        meta = None
        if os.path.exists(meta_path) and all(os.path.exists(p) for p in paths.values()):
            with open(meta_path) as f:
                meta = json.load(f)
            if meta.get("key") != key:
                meta = None
        if meta is None and s.get("raw"):
            a = img.load(src)[..., :3]
            nrm = np.zeros(a.shape[:2] + (3,), np.float32)
            nrm[...] = (0.5, 0.5, 1.0)
            img.save(paths["a"], a)
            img.save(paths["n"], nrm)
            bake.pack_orm(np.ones(a.shape[:2], np.float32), np.full(a.shape[:2], float(s["rough"]), np.float32), 0.0, paths["orm"])
            meta = {"key": key, "source": os.path.relpath(src, ROOT).replace("\\", "/"), "info": {"raw": True}}
            with open(meta_path, "w") as f:
                json.dump(meta, f, indent=1)
            if verbose:
                print(f"mats: {slot}: {name} used as photographed")
        if meta is None:
            rgb = img.load(src)[..., :3]
            a, nrm, r, h, info = tex.process_swatch(rgb, s["tile"], size, s.get("normal", 1.0), s["rough"])
            if s.get("mean") or s.get("sat") is not None:
                lin = img.to_lin(a)
                if s.get("sat") is not None:
                    y = img.luma(lin)[..., None]
                    lin = y + (lin - y) * s["sat"]
                if s.get("mean"):
                    tgt = np.array(srgb(s["mean"]), np.float32)
                    lin = lin * (tgt / np.maximum(lin.reshape(-1, 3).mean(0), 1e-4))
                a = img.to_srgb(np.clip(lin, 0, 1))
            img.save(paths["a"], a)
            img.save(paths["n"], nrm)
            bake.pack_orm(np.ones_like(r), r, 0.0, paths["orm"])
            meta = {"key": key, "source": os.path.relpath(src, ROOT).replace("\\", "/"), "info": info}
            with open(meta_path, "w") as f:
                json.dump(meta, f, indent=1)
            if verbose:
                print(f"mats: {slot}: processed {name}: seam {info['seam_before']['score']} -> {info['seam_after']['score']}, gates {info['gates']}")
        _TEX[slot] = paths
        _TILE[slot] = (float(s["tile"]), float(s["tile"]))
        report[slot] = meta
    return report


def material(slot):
    """The Blender material for a slot (made once): Principled, texture x vertex colour, glTF-exportable."""
    if slot in _CACHE:
        return _CACHE[slot]
    s = SLOTS[slot]
    from lib import export
    if slot in _TEX:
        p = _TEX[slot]
        m = export.pbr_material(slot, p["a"], p["n"], p["orm"])
    else:
        m = bpy.data.materials.new(slot)
        m.use_nodes = True
        m.use_backface_culling = True
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if slot not in _TEX:
        r = s["rough"]
        bsdf.inputs["Roughness"].default_value = r[0] if isinstance(r, tuple) else r
        bsdf.inputs["Metallic"].default_value = s.get("metal", 0.0)
    flat = s["flat"]
    if slot.startswith("emit_"):
        bsdf.inputs["Base Color"].default_value = (*flat, 1)
        bsdf.inputs["Emission Color"].default_value = (*flat, 1)
        bsdf.inputs["Emission Strength"].default_value = s.get("emit", 2.0)
    elif slot.startswith("glass_"):
        bsdf.inputs["Base Color"].default_value = (*flat, 1)
        bsdf.inputs["Alpha"].default_value = s.get("alpha", 0.5)
        bsdf.inputs["Specular IOR Level"].default_value = 1.0
        m.surface_render_method = "BLENDED" if hasattr(m, "surface_render_method") else m.surface_render_method
    else:
        attr = nt.nodes.new("ShaderNodeVertexColor")
        attr.layer_name = "Color"
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs["Factor"].default_value = 1.0
        link = next((l for l in nt.links if l.to_socket == bsdf.inputs["Base Color"]), None)
        if link:
            src = link.from_socket
            nt.links.remove(link)
            nt.links.new(src, mix.inputs["A"])
        else:
            mix.inputs["A"].default_value = (*flat, 1) if slot not in _TEX else (1, 1, 1, 1)
        nt.links.new(attr.outputs["Color"], mix.inputs["B"])
        nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
    m.diffuse_color = (*flat, 1)
    _CACHE[slot] = m
    return m


def reset():
    """After lib.reset() (a new empty scene) the cached materials are gone."""
    _CACHE.clear()


# ---------------------------------------------------------------- palette (linear RGB tints)
# Tints multiply a swatch: (1, 1, 1) leaves it as painted. Flat slots take their whole colour from the tint.
WHITE = srgb("#DAD5C8")          # old white paint on joinery and fences: never white
CREAM = srgb("#D2C7AA")
OCHRE = srgb("#C9A560")
PINK = srgb("#D9B8A4")
STONE = (1.0, 0.98, 0.93)        # tints of m_ashlar_trim, which is limestone already
STONE_GREY = (0.82, 0.82, 0.83)
MORTAR = (0.93, 0.92, 0.9)
LEAD = srgb("#6A6F74")
IRON = srgb("#26282A")
SOOT = srgb("#2E2B28")
DARK = (0.012, 0.011, 0.012)     # interiors
DOOR = {"green": srgb("#3A5A38"), "bottle": srgb("#2B4A3C"), "blue": srgb("#3A4E6E"), "red": srgb("#84302A"), "claret": srgb("#6A2A30"), "brown": srgb("#57402E"),
        "black": srgb("#2A2C30"), "teal": srgb("#365C5E"), "ochre": srgb("#A88438"), "white": WHITE, "cream": CREAM, "sage": srgb("#7C8C6C")}
CLAY_POT = (1.0, 0.95, 0.9)     # tint of m_roof_clay_plain
BRASS = srgb("#B8954A")
LEAF = (1.0, 1.0, 0.95)            # tints of the hedge swatch, which is already green
LEAF_DARK = (0.72, 0.8, 0.72)
SOIL = srgb("#4A382A")
FLOWERS = [srgb(h) for h in ("#D8364A", "#E86A8E", "#F2D8E0", "#F4F0E4", "#E8B93A", "#8E6BC0", "#D94A2E", "#F08A9E")]
CURTAIN = [srgb(h) for h in ("#E9E2CF", "#D9CDB0", "#B8C4B0", "#C9A9A0", "#E4DCC8", "#A9B6C4")]
