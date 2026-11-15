"""Surfaces of the rolling stock (second pass): which library texture gives each livery slot its micro surface.

The exported materials stay flat factors per slot (standards.MATERIALS), so the fleet shares one material instance per slot
name. What a slot's surface is made of is listed here and written into every sidecar (`surfaces`), for the Unreal master
materials to sample by the mesh's first UV layer, which is in metres (u, v = metres; v runs along the vehicle on side and top
faces). The review renders use exactly this table, through dress().

Every texture is a GPT image from the shared libraries (C:\\ttd\\textures\\world, art/2d/world/README.md) or from this area's own
(C:\\ttd\\textures\\rolling, built by surfaces_build.py from art/2d/rolling/<name>/albedo.png). Nothing is drawn in code: the
albedo is used as a gain (divided by its own mean, so the slot keeps its livery colour), the normal and roughness as they are.
"""
import json
import os

import bpy
import numpy as np

import standards as S

TEX = os.environ.get("TTD_TEXTURES", r"C:\ttd\textures")

# slot: (texture, albedo gain 0..1, normal strength, roughness spread, rotate the grain 90 degrees)
#   albedo gain   how much of the texture's own tone variation (albedo / mean) is multiplied into the slot colour
#   rough spread  roughness = slot roughness + spread * (texture roughness - its mean)
PAINT = "paint_enamel_worn"        # this area's photograph of worn engine enamel; falls back to the library's clean paint
PAINT_FALLBACK = "wrought_iron_paint"
FILM = "film_aged"                 # this area's photograph of fifteen-year-old livery film; falls back to the enamel
SURFACES = {
    "m_paint_green": (PAINT, 0.85, 0.14, 1.0, False),
    "m_paint_black": (PAINT, 0.55, 0.18, 1.0, False),
    "m_paint_black_matt": ("cinder_ash", 0.55, 0.30, 0.6, False),
    "m_paint_film_ivory": (FILM, 0.85, 0.12, 1.0, False),      # 2050: aged livery film (washing-plant scratches, traffic film)
    "m_paint_film_green": (FILM, 0.70, 0.12, 1.0, False),
    "m_paint_film_white": (FILM, 0.45, 0.08, 0.8, False),
    "m_paint_film_grey": (FILM, 0.70, 0.16, 1.0, False),
    "m_paint_film_dark": (FILM, 0.55, 0.16, 1.0, False),
    "m_paint_red": (PAINT, 0.70, 0.14, 1.0, False),
    "m_paint_claret": ("sleeper_timber", 0.36, 0.30, 0.8, False),     # coach panels: the grain of the wood through paint and varnish
    "m_paint_cream": ("sleeper_timber", 0.26, 0.28, 0.8, False),
    "m_paint_grey": ("timber_weathered", 0.75, 1.0, 0.8, False),
    "nosnow_wheel_green": (PAINT, 0.70, 0.18, 1.0, False),
    "nosnow_black": (PAINT, 0.50, 0.30, 1.2, False),
    "m_roof": ("cinder_ash", 0.25, 0.35, 0.5, False),
    "m_wood": ("timber_weathered", 0.80, 1.0, 0.8, False),
    "m_wood_grey": ("timber_weathered", 0.85, 1.0, 0.8, False),
    "m_wood_bare": ("sleeper_timber", 0.55, 0.8, 0.6, False),
    "m_iron": (PAINT, 0.55, 0.35, 1.2, False),
    "m_wood_dark": ("timber_dark", 0.80, 1.0, 0.8, False),
    "nosnow_interior": ("timber_dark", 0.60, 0.8, 0.6, False),
    "m_coal": ("coal", 0.90, 1.6, 0.6, False),
    "m_coal_bright": ("coal", 0.90, 1.2, 0.6, False),
    # night 3 freight (sources: GPT image, art/2d/night3/industry_*, built by surfaces_build.py; bark from the world library)
    "m_paint_black_tank": ("tank_paint", 0.80, 0.18, 1.0, False),
    "m_paint_tank_grey": ("tank_paint", 0.85, 0.18, 1.0, False),
    "m_paint_bauxite": (PAINT, 0.80, 0.16, 1.0, False),
    "m_paint_wagon_steel": (PAINT, 0.80, 0.20, 1.0, False),
    "m_load_bark": ("bark_conifer", 0.95, 1.2, 0.6, False),
    "m_load_logend": ("log_ends", 0.95, 0.8, 0.6, False),
    "m_load_plank": ("timber_stack", 0.70, 0.6, 0.6, False),
    "m_load_plank_end": ("timber_stack", 0.95, 0.8, 0.6, False),
    "m_load_sticker": ("timber_weathered", 0.80, 0.8, 0.6, False),
    "m_load_ore": ("ore_heap", 0.95, 1.4, 0.6, False),
    "m_load_ore_bright": ("ore_heap", 0.80, 1.2, 0.6, False),
    "m_load_plate": ("tank_paint", 0.90, 0.30, 0.8, False),       # mottled mill scale (the stack scan printed edge stripes on the plate tops)
    "m_load_coil": ("tank_paint", 0.90, 0.30, 0.8, False),        # mottled mill scale (the coil-ends scan would print eyes on every coil)
}

_index = {}
_stats = {}
GLOW = 0.0                         # review renders: how strongly lit glass glows (0 by day; stage sets it for dusk)


def _lib_index(lib):
    if lib not in _index:
        p = os.path.join(TEX, lib, "index.json")
        try:
            with open(p, encoding="utf-8") as f:
                d = json.load(f)
            _index[lib] = {e["name"]: e for e in d["textures"]}
        except Exception:  # noqa: BLE001
            _index[lib] = {}
    return _index[lib]


def find(name):
    """(folder, entry) of a texture: this area's library first, then the world library. None when it does not exist."""
    for lib in ("rolling", "world"):
        e = _lib_index(lib).get(name)
        d = os.path.join(TEX, lib, name)
        if e and os.path.exists(os.path.join(d, "albedo.png")):
            return d, e
    return None, None


def resolve(slot):
    """(texture name, folder, entry, spec) for a slot, after fallbacks; None when the slot has no surface texture."""
    spec = SURFACES.get(slot)
    if not spec:
        return None
    name = spec[0]
    d, e = find(name)
    if d is None and name == FILM:
        name = PAINT
        d, e = find(name)
    if d is None and name == PAINT:
        name = PAINT_FALLBACK
        d, e = find(name)
    if d is None:
        return None
    return name, d, e, spec


def table(slots):
    """The sidecar's `surfaces` entry for the slots of one mesh."""
    out = {}
    for s in slots:
        r = resolve(s)
        if r:
            name, d, e, spec = r
            out[s] = {"texture": name, "library": os.path.basename(os.path.dirname(d)), "covers_m": e["covers_m"], "albedo_gain": spec[1], "normal_strength": spec[2],
                      "roughness_spread": spec[3], "uv": "TEXCOORD_0 in metres"}
    return out


def _image(path, data):
    im = bpy.data.images.load(path, check_existing=True)
    im.colorspace_settings.name = "Non-Color" if data else "sRGB"
    return im


def _mean(path, data):
    if path not in _stats:
        im = _image(path, data)
        px = np.empty(im.size[0] * im.size[1] * 4, np.float32)
        im.pixels.foreach_get(px)
        px = px.reshape(-1, 4)[::7, :3].astype(np.float64)
        if not data:
            px = np.where(px <= 0.04045, px / 12.92, ((px + 0.055) / 1.055) ** 2.4)
        _stats[path] = px.mean(0)
    return _stats[path]


def dress(on=True, vertex_colour=True):
    """Review renders: gives every livery material its surface (texture gain, normal, roughness spread) and the vertex colour
    multiply, the way the game's master materials will. Call it AFTER exporting: the exported materials are plain factors."""
    from weather.nodes import B
    for m in bpy.data.materials:
        if not m.get("rs") or m.name not in S.MATERIALS or "wx_original" in m:      # (the weathering preview's copies carry the flag too)
            continue
        slot = m.name
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        for n in list(nt.nodes):
            if n != bsdf and n.type != "OUTPUT_MATERIAL":
                nt.nodes.remove(n)
        col, rough, metal = S.MATERIALS[slot]
        bsdf.inputs["Base Color"].default_value = (*col, 1.0)
        bsdf.inputs["Roughness"].default_value = rough
        if slot in getattr(S, "LIT_GLASS", {}):       # its exported colour is the light inside; by day it is a dark pane
            dark = S.LIT_GLASS[slot]
            bsdf.inputs["Base Color"].default_value = (*dark, 1.0)
            bsdf.inputs["Emission Color"].default_value = (*col, 1.0)
            bsdf.inputs["Emission Strength"].default_value = float(GLOW)
            bsdf.inputs["Alpha"].default_value = 0.55       # tinted: the room behind it shows, not the far side's trees
        if not on or slot.startswith(("emit_", "glass_")):
            continue
        b = B(nt)
        C = (*col, 1.0)
        r = resolve(slot)
        if r:
            name, d, e, (_, gain, nstr, spread, rot) = r
            tc = b.node("ShaderNodeTexCoord")
            u, v, _ = b.sep(tc.outputs["UV"])
            cu, cv = e["covers_m"]
            vec = b.xyz(b.div(v, cu), b.div(u, cv), 0.0) if rot else b.xyz(b.div(u, cu), b.div(v, cv), 0.0)
            if gain > 0:
                mean = _mean(os.path.join(d, "albedo.png"), False)
                a, _ = b.image(_image(os.path.join(d, "albedo.png"), False), vec)
                g = b.mixc(a, (1.0 / mean[0], 1.0 / mean[1], 1.0 / mean[2], 1.0), 1.0, "MULTIPLY")     # albedo / its mean
                # keep the slot's hue: use the gain's luminance mostly, a little of its colour
                gl = b.luma(g)
                g = b.mixc(b.rgb(gl, gl, gl), g, 0.35)
                C = b.mixc(C, b.mixc(C, g, 1.0, "MULTIPLY"), gain)
            if nstr > 0 and os.path.exists(os.path.join(d, "normal.png")):
                nc, _ = b.image(_image(os.path.join(d, "normal.png"), True), vec)
                nm = b.node("ShaderNodeNormalMap")
                nm.inputs["Strength"].default_value = nstr
                nt.links.new(nc, nm.inputs["Color"])
                nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
            if spread > 0 and os.path.exists(os.path.join(d, "orm.png")):
                oc, _ = b.image(_image(os.path.join(d, "orm.png"), True), vec)
                _, og, _ = b.sepc(oc)
                rm = float(_mean(os.path.join(d, "orm.png"), True)[1])
                b.put(bsdf.inputs["Roughness"], b.sat(b.add(rough, b.mul(b.sub(og, rm), spread))))
        if vertex_colour:
            vc = b.node("ShaderNodeVertexColor", layer_name="Color").outputs["Color"]
            C = b.mixc(C, vc, 1.0, "MULTIPLY")
        b.put(bsdf.inputs["Base Color"], C)
