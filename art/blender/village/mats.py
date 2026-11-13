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
    "m_brick_red": dict(tex="brick_red", world="brick_red", tile=2.0, rough=(0.9, -0.06, 0.03), flat=srgb("#A8482F"), normal=1.2),
    "m_brick_buff": dict(tex="brick_brown", world="brick_buff", tile=2.2, rough=(0.9, -0.06, 0.03), flat=srgb("#8F6A48"), normal=1.2),
    "m_brick_lime": dict(tex="brick_brown", world="brick_buff", tile=2.2, rough=(0.9, -0.06, 0.03), flat=srgb("#DDD0B0"), normal=1.2, mean="#E2D6B8", sat=0.45),   # limewashed brick
    "m_plaster": dict(tex="plaster", world="plaster_cream", tile=2.0, rough=(0.92, -0.04, 0.02), flat=(0.85, 0.85, 0.85), normal=0.12, mean="#E9E5DC", sat=0.25),
    "m_stone_ashlar": dict(tex="stone_ashlar", world="limestone_ashlar", tile=2.4, rough=(0.9, -0.05, 0.03), flat=srgb("#D9CBA8"), normal=1.0),
    "m_stone_rubble": dict(tex="stone_rubble", world="stone_rubble", tile=2.4, rough=(0.92, -0.05, 0.03), flat=srgb("#B9AE96"), normal=1.3),
    "m_roof_clay": dict(tex="roof_clay", tile=1.0, rough=(0.93, -0.04, 0.03), flat=srgb("#B5552E"), normal=0.15, mean="#B0563A"),
    "m_roof_slate": dict(tex="slate", tile=1.0, rough=(0.78, -0.08, 0.04), flat=srgb("#5E6A78"), normal=0.35),
    "m_timber": dict(tex="timber", tile=1.0, rough=(0.85, -0.06, 0.03), flat=srgb("#6A4A32"), normal=0.5, mean="#6A4A32"),
    "m_cobble": dict(tex="cobble", world="cobblestone", tile=2.0, rough=(0.88, -0.06, 0.03), flat=srgb("#9A948A"), normal=1.4),
    "m_paint": dict(tex=None, tile=1.0, rough=0.42, flat=(1, 1, 1)),              # satin painted wood and iron; colour from the tint
    "m_matte": dict(tex=None, tile=1.0, rough=0.9, flat=(1, 1, 1)),               # canvas, lead, soil, clay pots: matte, colour from the tint
    "nosnow_interior": dict(tex=None, tile=1.0, rough=0.95, flat=(1, 1, 1)),      # what is behind the glass: darkness and curtains
    "nosnow_under": dict(tex=None, tile=1.0, rough=0.95, flat=(1, 1, 1)),         # undersides that must never take snow
    "glass_window": dict(tex=None, tile=1.0, rough=0.03, flat=(0.04, 0.055, 0.07), alpha=0.3),
    "foliage_hedge": dict(tex="hedge", tile=0.9, rough=(0.8, -0.05, 0.05), flat=srgb("#4F7A2E"), normal=0.9, mean="#5C8A38"),
    "foliage_flower": dict(tex=None, tile=1.0, rough=0.6, flat=(1, 1, 1)),
    "emit_hearth": dict(tex=None, tile=1.0, rough=0.5, flat=(1.0, 0.42, 0.08), emit=6.0),
    "emit_window": dict(tex=None, tile=1.0, rough=0.5, flat=(1.0, 0.72, 0.38), emit=1.5),
}

_CACHE = {}
_TEX = {}


_TILE = {}


def tile_of(slot):
    """Metres covered by one repeat of the slot's texture: (along U, along V)."""
    return _TILE.get(slot, (1.0, 1.0))


def _source(name):
    for p in (os.path.join(ROOT, "art", "2d", "world", name + ".png"), os.path.join(ROOT, "art", "2d", "world", name, name + ".png"),
              os.path.join(ROOT, "art", "2d", "village", "swatch_" + name, name + ".png")):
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
                key = f"{st.st_size}:{s.get('mean')}:{s.get('sat')}"
                if not (os.path.exists(out) and os.path.exists(tag) and open(tag).read() == key):
                    lin = img.to_lin(img.load(paths["a"])[..., :3])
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
WHITE = srgb("#F2EDE0")          # window joinery, picket fences
CREAM = srgb("#EFE3C4")
OCHRE = srgb("#DDB56A")
PINK = srgb("#E8C4AE")
STONE = srgb("#D8CDB2")          # dressed stone sills, lintels, copings (on m_plaster)
STONE_GREY = srgb("#B8B2A2")
MORTAR = srgb("#CFC4B0")
LEAD = srgb("#6E7378")
IRON = srgb("#2A2C2E")
SOOT = srgb("#3A3632")
DARK = (0.012, 0.011, 0.012)     # interiors
DOOR = {"green": srgb("#3F6B3A"), "bottle": srgb("#2A5540"), "blue": srgb("#35527E"), "red": srgb("#9E2B25"), "claret": srgb("#7A2530"), "brown": srgb("#5E3E28"),
        "black": srgb("#2A2C30"), "teal": srgb("#33696C"), "ochre": srgb("#B8892E"), "white": WHITE, "cream": CREAM, "sage": srgb("#8A9E72")}
CLAY_POT = srgb("#B5633A")
BRASS = srgb("#C9A24A")
LEAF = (1.0, 1.0, 0.95)            # tints of the hedge swatch, which is already green
LEAF_DARK = (0.72, 0.8, 0.72)
SOIL = srgb("#4A382A")
FLOWERS = [srgb(h) for h in ("#D8364A", "#E86A8E", "#F2D8E0", "#F4F0E4", "#E8B93A", "#8E6BC0", "#D94A2E", "#F08A9E")]
CURTAIN = [srgb(h) for h in ("#E9E2CF", "#D9CDB0", "#B8C4B0", "#C9A9A0", "#E4DCC8", "#A9B6C4")]
