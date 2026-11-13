"""The permanent-way kit: shared dimensions, the two texture sets, materials, UV mapping into the trim atlas, and the small
builders every track part and lineside prop stands on.

Texture sets (built from the GPT image swatches in art/2d/track/, never painted in code; see textures()):
  ballast   1024 x 1024, tiles every 2 m: base colour, normal, ORM. Slot m_track_ballast.
  trim      2048 x 2048, 4 m x 4 m at 512 px/m, horizontal strips that tile along U: sleeper timber, rail iron, dark iron,
            polished steel, white paint, signal red, end grain, brick. Slot m_track_trim (track parts, 2048) and
            m_rail_trim (lineside props, the same sheet at 1024).
Vertex colour on every part: RGB = tint x baked ambient occlusion (the contract's convention), exported as COLOR_0.
"""
import json
import math
import os
import random
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import bmesh  # noqa: E402
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import lib  # noqa: E402
from lib import bake, compat, export, img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

sys.path.insert(0, os.path.join(lib.ROOT, "art", "tools"))
import asset_textures as tex  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []) if a.startswith("--"))
WORK = os.path.join(lib.ROOT, "art", "work", "track")
TODAY = "2026-11-12"
WEATHER = "noweather" not in ARGS       # what each track part carries itself: uneven stone, the cinder foot of the shoulder, sleeper to sleeper tone
BAKE_GENERIC = "bakestains" in ARGS     # also bake the stripe, the rail rust and the verge that the engine's weathering layer adds (never for export)

# ---------------------------------------------------------------- dimensions (metres)

GAUGE = wb.GAUGE                 # 1.435 between the gauge faces
RAIL_TOP = wb.RAIL_TOP           # 0.45 above the terrain surface
RAIL_H = 0.150                   # bullhead rail, a touch heavier than the real 95 lb section so it reads
HEAD_W = 0.075
SEAT = 0.040                     # thickness of the chair seat under the rail foot
SLEEPER_TOP = RAIL_TOP - RAIL_H - SEAT      # 0.26
SLEEPER_L, SLEEPER_W, SLEEPER_T = 2.60, 0.25, 0.13
SPACING = 2.0 / 3.0              # three sleepers per 2 m
CANT = math.atan(1.0 / 20.0)     # rails lean in 1 in 20
BED_TOP_HALF = 1.70              # the level top of the ballast: 3.4 m wide
BED_BASE_HALF = 2.30             # where the shoulder meets the terrain: 4.6 m wide
BED_CROWN = 0.215                # ballast top at the centre line
BED_EDGE = 0.190                 # ballast top at the shoulder break
BED_NARROW_HALF = 1.50           # the deck / platform edge: fits a platform face 1.55 m from the centre line
RAIL_FOOT_X = GAUGE / 2 + HEAD_W / 2 + RAIL_H * math.sin(CANT)   # x of the rail foot centre (the chair centre): about 0.7625

ATLAS_M = 4.0
ATLAS_PX = 2048
PX_PER_M = ATLAS_PX / ATLAS_M
BALLAST_TILE_M = 1.0             # the library's ballast_fine photograph covers 0.99 m: laid at 1 m it repeats twice per 2 m panel
WEEDY_TILE_M = 2.0               # ballast_weedy covers 1.62 m; laid at 2 m so the siding panel still repeats every 2 m
WORLD = os.environ.get("TTD_TEXTURES_WORLD") or r"C:\ttd\textures\world"     # the built shared library (art/2d/world) on the build PC


def lib_maps(name):
    """A surface of the shared photographic library as {"albedo", "normal", "orm", "height"} float arrays, or None when it is not built here."""
    d = os.path.join(WORLD, name)
    if not os.path.exists(os.path.join(d, "albedo.png")):
        return None
    out = {}
    for k in ("albedo", "normal", "orm", "height"):
        q = os.path.join(d, k + ".png")
        out[k] = img.load(q)[..., :3].astype(np.float32) if os.path.exists(q) else None
    return out


def _fit(a, size):
    return a if a.shape[0] == size and a.shape[1] == size else tex.resize_periodic(a, size, size)

SRC = {  # GPT image sources: (path, tile size in metres)
    "ballast": ("art/2d/track/ballast/ballast.png", 2.0),
    "timber": ("art/2d/track/timber/sleeper_timber.png", 2.0),
    "iron": ("art/2d/track/iron/rail_iron.png", 1.0),
    "steel": ("art/2d/track/steel/rail_steel.png", 0.5),
    "paint_white": ("art/2d/track/paint_white/paint_white_timber.png", 1.0),
    "endgrain": ("art/2d/track/endgrain/timber_endgrain.png", 0.5),
    "brick": ("art/2d/track/brick/brick.png", 1.0),
}
PLACEHOLDER_COLOUR = {"ballast": (0.52, 0.49, 0.44), "timber": (0.36, 0.26, 0.18), "iron": (0.40, 0.27, 0.19), "steel": (0.76, 0.75, 0.73),
                      "paint_white": (0.9, 0.88, 0.82), "endgrain": (0.38, 0.28, 0.2), "brick": (0.58, 0.3, 0.22)}
# name, height in metres, source, options. Order is top to bottom on the sheet.
STRIPS = [
    ("timber", 1.5, "timber", {"normal": 1.15, "rough": 0.86, "grade": "sleeper"}),
    ("iron", 0.5, "iron", {"normal": 0.4, "rough": 0.78, "grade": "rust"}),
    ("paint", 0.1875, "iron", {"normal": 0.3, "rough": 0.45, "grade": "paint"}),
    ("steel", 0.125, "steel", {"normal": 0.3, "rough": 0.2, "metal": 1.0}),
    ("white", 0.375, "paint_white", {"normal": 0.4, "rough": 0.62}),
    ("red", 0.125, "paint_white", {"normal": 0.4, "rough": 0.55, "grade": "red"}),
    ("endgrain", 0.5, "endgrain", {"normal": 1.4, "rough": 0.9, "heal": False, "grade": "sleeper"}),
    ("brick", 0.375, "brick", {"normal": 1.3, "rough": 0.88, "heal": False, "within": True}),
]
GUTTER = 16
# strip of the trim sheet -> slot name (the slot's prefix picks the weathering class in the engine)
CLASS_SLOTS = {"white": "m_paint_rail", "red": "m_paint_rail", "paint": "m_paint_iron_rail", "timber": "m_timber_rail", "endgrain": "m_timber_rail",
               "iron": "m_iron_rail", "steel": "m_brass_rail", "brick": "m_brick_rail", "bare_steel": "nosnow_steel_rail"}
ATLAS = {}        # filled by textures(): {"strips": {name: {"v0", "v1", "h_m", "y0", "y1"}}, "placeholders": [...]}
MATS = {}
_HEIGHT = {}


# ---------------------------------------------------------------- textures

def _crc(s):
    return zlib.crc32(s.encode()) & 0x7FFFFFFF


def _source(key):
    """(rgb array, is_placeholder). A missing GPT image gets a flat noisy stand-in so work can go on; it is reported loudly and never called finished."""
    path = os.path.join(lib.ROOT, SRC[key][0])
    if os.path.exists(path):
        return img.load(path)[..., :3].astype(np.float32), False
    rs = np.random.RandomState(_crc(key))
    n = rs.uniform(-1, 1, (512, 512)).astype(np.float32)
    n = img.blur(n, 1.2) * 2.5 + img.blur(n, 6.0) * 6.0
    if key in ("timber", "paint_white", "steel"):
        n = img.blur(rs.uniform(-1, 1, (512, 1)).astype(np.float32) * np.ones((1, 512), np.float32), 0.8) * 3.0
    a = np.clip(np.asarray(PLACEHOLDER_COLOUR[key], np.float32) * (1.0 + 0.12 * n[..., None]), 0, 1)
    print(f"WARNING: texture source missing, using a placeholder: {SRC[key][0]}")
    return a, True


def _grade(a, kind):
    """Colour grading of a GPT swatch (a map derived from the image, in linear light)."""
    lin = img.to_lin(a)
    y = img.luma(lin)[..., None]
    if kind == "sleeper":      # the swatch came out mahogany red and too even: pull it to creosote umber and open up the grain
        m = float(y.mean())
        lin = (y + (lin - y) * 0.62)
        yy = img.luma(lin)[..., None]
        lin = lin * np.clip(1.0 + (yy / max(m, 1e-4) - 1.0) * 0.9, 0.3, 2.2)
        lin = lin * np.array((0.86, 0.84, 0.86), np.float32) * 1.12
    elif kind == "rust":       # rail sides, chairs and fishplates: the swatch's own dark rust brown, a touch duller (the photographic target has no orange)
        lin = (y + (lin - y) * 0.88) * np.array((0.98, 0.86, 0.76), np.float32)
    elif kind == "paint":      # satin paint on ironwork: the iron swatch's faint mottle in neutral light grey; the vertex tint gives the colour
        lin = np.clip(0.62 * (1.0 + (y / max(float(y.mean()), 1e-4) - 1.0) * 0.35), 0.0, 1.0) * np.ones(3, np.float32)
    elif kind == "red":        # signal red over the painted-wood grain
        lin = y / max(float(y.mean()), 1e-4) * np.array((0.50, 0.035, 0.03), np.float32)
    return img.to_srgb(np.clip(lin, 0.0, 1.0))


def _cavity_ao(h, k=0.9, lo=0.6):
    """A small-scale occlusion channel from a height map: crevices darker."""
    return np.clip(1.0 - k * np.maximum(img.blur(h, 5.0) - h, 0.0) * 2.0, lo, 1.0)


def _stamp():
    out = {}
    for key, (rel, _) in SRC.items():
        p = os.path.join(lib.ROOT, rel)
        out[key] = round(os.path.getmtime(p), 1) if os.path.exists(p) else None
    out["_kit"] = round(os.path.getmtime(os.path.join(HERE, "kit.py")), 1)
    for name in ("ballast_fine", "ballast_weedy", "sleeper_timber"):
        q = os.path.join(WORLD, name, "albedo.png")
        out["lib_" + name] = round(os.path.getmtime(q), 1) if os.path.exists(q) else None
    return out


def textures(force=False):
    """Builds (or reuses) the two texture sets under art/work/track and fills ATLAS. Returns ATLAS."""
    os.makedirs(WORK, exist_ok=True)
    meta_path = os.path.join(WORK, "atlas.json")
    stamp = _stamp()
    if not force and "retex" not in ARGS and os.path.exists(meta_path):
        with open(meta_path) as f:
            meta = json.load(f)
        if meta.get("stamp") == stamp:
            ATLAS.clear()
            ATLAS.update(meta)
            return ATLAS
    print("textures: building the ballast set and the trim sheet")
    placeholders = []
    info = {}
    # ballast: the library's photograph with its real height map (normal and ORM as the library built them)
    lb = lib_maps("ballast_fine")
    if lb is None:
        raise RuntimeError("the shared texture library is not built at " + WORLD + " (ballast_fine)")
    a = _fit(lb["albedo"], 1024)
    h = img.luma(_fit(lb["height"], 1024))
    img.save(os.path.join(WORK, "track_ballast_bc.png"), a)
    img.save(os.path.join(WORK, "track_ballast_n.png"), _fit(lb["normal"], 1024))
    img.save(os.path.join(WORK, "track_ballast_orm.png"), _fit(lb["orm"], 1024))
    np.save(os.path.join(WORK, "ballast_h.npy"), h.astype(np.float32))
    lw = lib_maps("ballast_weedy")
    if lw is not None:
        for suffix, key in (("bc", "albedo"), ("n", "normal"), ("orm", "orm")):
            img.save(os.path.join(WORK, f"track_ballast_weedy_{suffix}.png"), _fit(lw[key], 1024))
    lt = lib_maps("sleeper_timber")
    # the trim sheet
    S = ATLAS_PX
    albedo = np.zeros((S, S, 3), np.float32)
    normal = np.zeros((S, S, 3), np.float32)
    normal[...] = (0.5, 0.5, 1.0)
    orm = np.zeros((S, S, 3), np.float32)
    orm[...] = (1.0, 0.85, 0.0)
    strips = {}
    cache = {}
    ypx = GUTTER
    bands = []
    for name, h_m, key, opt in STRIPS:
        if name == "timber" and lt is not None:
            # eight sleeper faces side by side in the photograph: turned a quarter so each is a horizontal band of the strip
            tile_px = int(round(2.0 * PX_PER_M))
            ta = _fit(np.rot90(lt["albedo"]).copy(), tile_px)
            tn = np.rot90(lt["normal"]).copy()
            tn = _fit(np.stack([1.0 - tn[..., 1], tn[..., 0], tn[..., 2]], -1), tile_px)
            to = _fit(np.rot90(lt["orm"]).copy(), tile_px)
            h_px = int(round(h_m * PX_PER_M))
            reps = int(math.ceil(S / tile_px))
            albedo[ypx:ypx + h_px] = np.tile(ta, (1, reps, 1))[:h_px, :S]
            normal[ypx:ypx + h_px] = np.tile(tn, (1, reps, 1))[:h_px, :S]
            oo = np.tile(to, (1, reps, 1))[:h_px, :S]
            orm[ypx:ypx + h_px, :, 0] = oo[..., 0]
            orm[ypx:ypx + h_px, :, 1] = oo[..., 1]
            orm[ypx:ypx + h_px, :, 2] = 0.0
            for g in range(1, GUTTER // 2 + 1):
                for arr in (albedo, normal, orm):
                    arr[ypx - g] = arr[ypx]
                    arr[ypx + h_px + g - 1] = arr[ypx + h_px - 1]
            # where one sleeper face ends and the next begins: the darkest rows (the gaps between the timbers)
            prof = img.blur(img.luma(ta).mean(1)[:, None], 2.0)[:, 0]
            order = np.argsort(prof)
            cuts = []
            for r in order:
                if all(min(abs(int(r) - c), tile_px - abs(int(r) - c)) > 0.07 * tile_px for c in cuts):
                    cuts.append(int(r))
                if len(cuts) == 8:
                    break
            cuts = sorted(cuts)
            for c0, c1 in zip(cuts[:-1], cuts[1:]):
                if c1 <= h_px - 2:
                    bands.append([round(c0 / PX_PER_M, 4), round(c1 / PX_PER_M, 4)])
            strips[name] = {"y0": ypx, "y1": ypx + h_px, "v0": 1.0 - (ypx + h_px) / S, "v1": 1.0 - ypx / S, "h_m": h_m, "source": "lib:sleeper_timber",
                            "tile_m": 2.0, "within": False}
            ypx += h_px + GUTTER
            continue
        if key not in cache:
            rgb, ph = _source(key)
            if ph:
                placeholders.append(key)
            tile_px = int(round(SRC[key][1] * PX_PER_M))
            a, _, _, _, inf = tex.process_swatch(rgb, SRC[key][1], tile_px, do_heal=opt.get("heal", True) and not ph,
                                                 delight_radius=0.3 if key in ("endgrain", "brick") else 0.125)
            info[key] = inf
            cache[key] = a
        a = cache[key]
        if opt.get("grade"):
            a = _grade(a, opt["grade"])
        h_px = int(round(h_m * PX_PER_M))
        if name == "brick" and key not in placeholders:
            # the strip must hold a whole number of courses, so stacked lengths of brickwork carry their courses through
            prof = img.luma(a).mean(1)
            prof = prof - prof.mean()
            ac = np.correlate(np.concatenate([prof, prof]), prof, mode="valid")[:len(prof)]
            lo_, hi_ = int(0.045 * PX_PER_M), int(0.11 * PX_PER_M)
            lag = lo_ + int(np.argmax(ac[lo_:hi_]))
            courses = max(1, int(round(a.shape[0] / lag)))
            period = a.shape[0] / courses
            n_c = max(k for k in (4, 2, 1) if k * period <= 206 or k == 1)      # an even number of courses, so the bond alternates when lengths are stacked
            h_px = int(round(n_c * period))
            h_m = h_px / PX_PER_M
            info["brick_courses"] = {"per_tile": courses, "in_strip": n_c, "course_m": round(period / PX_PER_M, 4)}
        reps_x = int(math.ceil(S / a.shape[1]))
        reps_y = int(math.ceil(h_px / a.shape[0]))
        block = np.tile(a, (reps_y, reps_x, 1))[:h_px, :S]
        hh = tex.height_from_luma(block, tex.BANDS["fine"])
        nn = tex.normal_from_height(hh, opt.get("normal", 1.0))
        rr = tex.roughness_rules(block, hh, opt.get("rough", 0.85), -0.06, 0.03)
        ao = _cavity_ao(hh, 0.6, 0.7)
        albedo[ypx:ypx + h_px] = block
        normal[ypx:ypx + h_px] = nn
        orm[ypx:ypx + h_px, :, 0] = ao
        orm[ypx:ypx + h_px, :, 1] = rr
        orm[ypx:ypx + h_px, :, 2] = opt.get("metal", 0.0)
        for g in range(1, GUTTER // 2 + 1):          # bleed the edge rows into the gutters so mipmaps don't mix strips
            for arr in (albedo, normal, orm):
                arr[ypx - g] = arr[ypx]
                arr[ypx + h_px + g - 1] = arr[ypx + h_px - 1]
        strips[name] = {"y0": ypx, "y1": ypx + h_px, "v0": 1.0 - (ypx + h_px) / S, "v1": 1.0 - ypx / S, "h_m": h_m, "source": key, "tile_m": SRC[key][1],
                        "within": bool(opt.get("within"))}
        ypx += h_px + GUTTER
        if ypx > S:
            raise ValueError("trim sheet overflow")
    for suffix, arr in (("bc", albedo), ("n", normal), ("orm", orm)):
        img.save(os.path.join(WORK, f"track_trim_{suffix}.png"), arr)
        img.save(os.path.join(WORK, f"rail_trim_{suffix}.png"), img.resize(arr, S // 2, S // 2, "box"))
    img.save_jpg(os.path.join(WORK, "track_trim_preview.jpg"), img.resize(albedo, 1024, 1024, "box"))
    ATLAS.clear()
    ATLAS.update({"stamp": stamp, "strips": strips, "placeholders": sorted(set(placeholders)), "info": info, "size": S, "metres": ATLAS_M,
                  "timber_bands": bands, "weedy": lw is not None})
    with open(meta_path, "w") as f:
        json.dump(ATLAS, f, indent=1)
    print("textures: done; placeholders:", ATLAS["placeholders"] or "none")
    for k, v in info.items():
        if "seam_before" not in v:
            print(f"  {k}: {v}")
            continue
        print(f"  {k}: seam {v['seam_before']['score']} -> {v['seam_after']['score']}, gates {v['gates']}")
    return ATLAS


def ballast_height():
    """The ballast height map (0..1, 1024 x 1024, tiles), and a low-passed copy for moving vertices."""
    if "h" not in _HEIGHT:
        h = np.load(os.path.join(WORK, "ballast_h.npy"))
        _HEIGHT["h"] = h
        lp = img.blur(h, 11.0)                                       # about a centimetre: what a 3 cm grid can carry
        _HEIGHT["lp"] = (lp - lp.mean()) / (lp.std() + 1e-6)          # zero mean, unit deviation
        big = img.blur(h, 110.0)
        _HEIGHT["big"] = (big - big.mean()) / (big.std() + 1e-6)
    return _HEIGHT


def sample_periodic(a, u, v):
    """Bilinear sample of a tiling [row, col] array at UV (v up)."""
    hgt, wid = a.shape[:2]
    x = (np.asarray(u, np.float64) % 1.0) * wid - 0.5
    y = ((1.0 - np.asarray(v, np.float64)) % 1.0) * hgt - 0.5
    x0 = np.floor(x).astype(int)
    y0 = np.floor(y).astype(int)
    fx, fy = x - x0, y - y0
    x1, y1 = (x0 + 1) % wid, (y0 + 1) % hgt
    x0 %= wid
    y0 %= hgt
    return (a[y0, x0] * (1 - fx) + a[y0, x1] * fx) * (1 - fy) + (a[y1, x0] * (1 - fx) + a[y1, x1] * fx) * fy


# ---------------------------------------------------------------- materials

def _material(name, prefix_files, rough=0.85):
    """A Principled material the glTF exporter reads: base colour texture x vertex colour, normal map, ORM (occlusion through the glTF output group)."""
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    bsdf.inputs["Roughness"].default_value = rough

    def image(suffix, space):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(WORK, f"{prefix_files}_{suffix}.png"), check_existing=True)
        n.image.colorspace_settings.name = space
        return n

    bc = image("bc", "sRGB")
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Color"
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs[0].default_value = 1.0
    nt.links.new(bc.outputs["Color"], mix.inputs[6])
    nt.links.new(vc.outputs["Color"], mix.inputs[7])
    nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(image("n", "Non-Color").outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    sp = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(image("orm", "Non-Color").outputs["Color"], sp.inputs["Color"])
    nt.links.new(sp.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sp.outputs["Blue"], bsdf.inputs["Metallic"])
    g = nt.nodes.new("ShaderNodeGroup")
    g.node_tree = export._gltf_output_group()
    nt.links.new(sp.outputs["Red"], g.inputs["Occlusion"])
    return m


def _plain(name, colour, rough=0.4, metal=0.0, emit=0.0, alpha=1.0):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*colour, 1.0)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (*colour, 1.0)
        b.inputs["Emission Strength"].default_value = emit
    if alpha < 1.0:
        b.inputs["Alpha"].default_value = alpha
    m.diffuse_color = (*colour, 1.0)
    return m


def materials():
    """Creates the kit's materials (after textures()). Slot names carry the contract's prefixes."""
    textures()
    MATS["m_track_ballast"] = _material("m_track_ballast", "track_ballast", 0.92)
    MATS["m_track_trim"] = _material("m_track_trim", "track_trim")
    MATS["m_rail_trim"] = _material("m_rail_trim", "rail_trim")
    # the running band of the rail head: its own slot, so the engine weathers it as steel polished by wheels (class steel_run), not as rusty iron
    MATS["nosnow_steel_track"] = _material("nosnow_steel_track", "track_trim")
    if ATLAS.get("weedy"):
        MATS["m_track_ballast_weedy"] = _material("m_track_ballast_weedy", "track_ballast_weedy", 0.92)
    # the lineside furniture's slots are named by weathering class (docs/art/weathering.md); all read the same sheet
    for slot in CLASS_SLOTS.values():
        MATS[slot] = _material(slot, "rail_trim")
    MATS["glass_rail_red"] = _plain("glass_rail_red", (0.55, 0.02, 0.02), 0.08)
    MATS["glass_rail_green"] = _plain("glass_rail_green", (0.02, 0.38, 0.30), 0.08)
    MATS["glass_rail_lamp"] = _plain("glass_rail_lamp", (0.75, 0.72, 0.6), 0.06)
    MATS["emit_rail_lamp"] = _plain("emit_rail_lamp", (1.0, 0.72, 0.32), 0.5, emit=2.5)
    return MATS


# ---------------------------------------------------------------- UVs into the trim sheet

def strip_v(strip, band, across):
    s = ATLAS["strips"][strip]
    return s["v1"] - (band + across) / ATLAS_M


def _loop_data(ob):
    me = ob.data
    n = len(me.loops)
    vi = np.empty(n, np.int32)
    me.loops.foreach_get("vertex_index", vi)
    P = shapes.verts_of(ob)[vi]
    total = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_total", total)
    nor = np.empty(len(me.polygons) * 3, np.float32)
    me.polygons.foreach_get("normal", nor)
    N = np.repeat(nor.reshape(-1, 3), total, axis=0)
    return P, N, total


def box_map(ob, strip, grain="X", seed=0, end_strip=None, mat=None):
    """Planar-maps every face into a strip of the trim sheet at true scale: the strip's length (its grain) runs along the object's `grain`
    axis. Faces square to the grain (end faces) go into end_strip (the end-grain tiles for timber) or stay in the strip. Each face
    direction gets its own random place on the strip. Call it per piece, before joining."""
    P, N, total = _loop_data(ob)
    g = "XYZ".index(grain)
    rs = np.random.RandomState(abs(seed * 7919 + 13) % (2 ** 31))
    dom = np.argmax(np.abs(N), axis=1)
    uvs = np.zeros((len(P), 2), np.float64)
    s = ATLAS["strips"][strip]
    for d in range(3):
        for sign in (1, -1):
            m = (dom == d) & (np.sign(N[:, d]) == sign)
            if not m.any():
                continue
            if d != g:
                other = [i for i in range(3) if i not in (d, g)][0]
                along, across = P[m, g], P[m, other]
                ext = float(across.max() - across.min())
                a0 = across - across.min()
                if ext > s["h_m"] - 0.004:
                    a0 = a0 * (s["h_m"] - 0.004) / ext
                    ext = s["h_m"] - 0.004
                band = rs.uniform(0.002, max(s["h_m"] - ext - 0.002, 0.002))
                run = float(along.max() - along.min())
                if s.get("within") and run <= s["tile_m"]:        # a source that does not tile along U: stay inside one copy of it
                    u0 = rs.randint(0, int(ATLAS_M / s["tile_m"])) * s["tile_m"] + rs.uniform(0, s["tile_m"] - run)
                else:
                    u0 = rs.uniform(0, ATLAS_M)
                uvs[m, 0] = (along - along.min() + u0) / ATLAS_M
                uvs[m, 1] = strip_v(strip, band, a0)
            else:
                es_name = end_strip or strip
                es = ATLAS["strips"][es_name]
                a1, a2 = [i for i in range(3) if i != d]
                p1, p2 = P[m, a1] - P[m, a1].min(), P[m, a2] - P[m, a2].min()
                e1, e2 = float(p1.max()), float(p2.max())
                if es_name == "endgrain":
                    k = min(0.46 / max(e1, e2, 1e-6), 1.0)
                    p1, p2, e1, e2 = p1 * k, p2 * k, e1 * k, e2 * k
                    tile = rs.randint(0, 8)
                    uvs[m, 0] = (tile * 0.5 + rs.uniform(0.02, max(0.48 - e1, 0.02)) + p1) / ATLAS_M
                    uvs[m, 1] = strip_v(es_name, rs.uniform(0.02, max(0.48 - e2, 0.02)), p2)
                else:
                    if e2 > es["h_m"] - 0.004:
                        p2 = p2 * (es["h_m"] - 0.004) / e2
                        e2 = es["h_m"] - 0.004
                    if es.get("within") and e1 <= es["tile_m"]:
                        u0 = rs.randint(0, int(ATLAS_M / es["tile_m"])) * es["tile_m"] + rs.uniform(0, es["tile_m"] - e1)
                    else:
                        u0 = rs.uniform(0, ATLAS_M)
                    uvs[m, 0] = (p1 + u0) / ATLAS_M
                    uvs[m, 1] = strip_v(es_name, rs.uniform(0.002, max(es["h_m"] - e2 - 0.002, 0.002)), p2)
    compat.set_uv_data(ob, uvs)
    if mat:
        shapes.set_material(ob, mat)
    return ob


def metre_map(ob, strip, along="v", seed=0, mat=None, fit=False):
    """Maps a builder's metre UVs (sweep and loft: v along; lathe: u around) into a strip: the `along` axis runs along the strip."""
    uv, _ = compat.active_uv_data(ob)
    uv = uv.astype(np.float64)
    a = uv[:, 1] if along == "v" else uv[:, 0]
    b = uv[:, 0] if along == "v" else uv[:, 1]
    s = ATLAS["strips"][strip]
    rs = np.random.RandomState(abs(seed * 104729 + 7) % (2 ** 31))
    b0 = b - b.min()
    ext = float(b0.max())
    if ext > s["h_m"] - 0.004 or fit:
        b0 = b0 * (s["h_m"] - 0.004) / max(ext, 1e-6)
        ext = s["h_m"] - 0.004
    band = rs.uniform(0.002, max(s["h_m"] - ext - 0.002, 0.002))
    out = np.stack([(a + rs.uniform(0, ATLAS_M)) / ATLAS_M, strip_v(strip, band, b0)], 1)
    compat.set_uv_data(ob, out)
    if mat:
        shapes.set_material(ob, mat)
    return ob


# ---------------------------------------------------------------- tint and finish

def tint(ob, rgb):
    """Stores a per-part tint (multiplied with the baked AO into the exported vertex colour)."""
    me = ob.data
    if "tint" in me.color_attributes:
        me.color_attributes.remove(me.color_attributes["tint"])
    ca = me.color_attributes.new("tint", "FLOAT_COLOR", "POINT")
    data = np.ones((len(me.vertices), 4), np.float32)
    data[:, :3] = np.asarray(rgb, np.float32)
    ca.data.foreach_set("color", data.ravel())
    return ob


def tint_array(ob, rgb):
    """A per-vertex tint: rgb is (N, 3). This is where the track's authored weathering lives (stains, oil, rust dust)."""
    me = ob.data
    if "tint" in me.color_attributes:
        me.color_attributes.remove(me.color_attributes["tint"])
    ca = me.color_attributes.new("tint", "FLOAT_COLOR", "POINT")
    data = np.ones((len(me.vertices), 4), np.float32)
    data[:, :3] = np.clip(np.asarray(rgb, np.float32), 0.0, 1.0)
    ca.data.foreach_set("color", data.ravel())
    return ob


def _read_tint(ob):
    me = ob.data
    n = len(me.vertices)
    if "tint" not in me.color_attributes:
        return np.ones((n, 3), np.float32)
    a = np.empty(n * 4, np.float32)
    me.color_attributes["tint"].data.foreach_get("color", a)
    a = a.reshape(-1, 4)
    out = a[:, :3].copy()
    out[a[:, 3] < 0.5] = 1.0            # parts joined without a tint come through as white with alpha 0
    me.color_attributes.remove(me.color_attributes["tint"])
    return out


def finish(parts, name, ao=True, samples=48, strength=0.9, floor=0.42, occluders=(), ground=True):
    """Joins parts into the asset's one mesh and bakes tint x ambient occlusion into the vertex colour 'Color'.
    occluders: objects that shade the asset during the bake but are not part of it (the neighbouring panels)."""
    ob = shapes.join([p for p in parts if p], name)
    t = _read_tint(ob)
    if ao:
        a = bake.vertex_ao(ob, samples, tint=t, ground=ground, strength=strength, floor=floor)
        ob["ao_mean"] = float(a.mean())
    else:
        me = ob.data
        col = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
        col.data.foreach_set("color", np.concatenate([t, np.zeros((len(t), 1), np.float32)], 1).ravel())
        me.color_attributes.active_color = col
    return ob


def get_colour(ob):
    me = ob.data
    a = np.empty(len(me.vertices) * 4, np.float32)
    me.color_attributes["Color"].data.foreach_get("color", a)
    return a.reshape(-1, 4)


def set_colour(ob, a):
    ob.data.color_attributes["Color"].data.foreach_set("color", np.asarray(a, np.float32).ravel())
    ob.data.update()


# tints for the neutral "paint" strip and the white paint strip (linear RGB multipliers)
BLACK = (0.045, 0.045, 0.05)
GREEN = (0.045, 0.16, 0.085)        # the company's bottle green
RED = (0.98, 0.10, 0.075)           # signal red on the paint strip
GREY = (0.33, 0.33, 0.34)
WHITE = (1.0, 0.99, 0.96)           # on the white strip
TAR = (0.42, 0.40, 0.42)            # on the timber strip: tarred or very old timber
OAK = (0.86, 0.66, 0.40)            # on the white strip: bare weathered oak or larch


# ---------------------------------------------------------------- small builders

def orient_outward(V, F):
    """Flips the faces if the mesh's signed volume about its centroid is negative."""
    V = np.asarray(V, np.float64)
    c = V.mean(0)
    vol = 0.0
    for f in F:
        a = V[f[0]] - c
        for k in range(1, len(f) - 1):
            vol += float(np.dot(a, np.cross(V[f[k]] - c, V[f[k + 1]] - c)))
    return vol >= 0.0


def loft(rings, name="loft", cap_start=True, cap_end=True, smooth=None, part=None):
    """A skin through rings ([R][M] points, each ring a closed loop), with centroid-fan caps. UVs in metres: u around the ring (from point 0),
    v along. Faces are oriented outward whatever the winding. Returns the object; ob["n_side"] = number of side faces (caps come after)."""
    R = np.asarray(rings, np.float64)
    nr, m = R.shape[0], R.shape[1]
    V = R.reshape(-1, 3)
    per = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.roll(R, -1, 1) - R, axis=2).mean(0))])
    along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(R[1:] - R[:-1], axis=2).mean(1))])
    F, UV = [], []
    for i in range(nr - 1):
        for j in range(m):
            j1 = (j + 1) % m
            F.append((i * m + j, i * m + j1, (i + 1) * m + j1, (i + 1) * m + j))
            UV += [(per[j], along[i]), (per[j + 1], along[i]), (per[j + 1], along[i + 1]), (per[j], along[i + 1])]
    n_side = len(F)
    extra = []
    for which, ring, on in ((0, 0, cap_start), (1, nr - 1, cap_end)):
        if not on:
            continue
        c = len(V) + len(extra)
        cen = R[ring].mean(0)
        extra.append(cen)
        for j in range(m):
            j1 = (j + 1) % m
            F.append((c, ring * m + j1, ring * m + j) if which == 0 else (c, ring * m + j, ring * m + j1))
            UV += [(0.0, 0.0)] * 3
    if extra:
        V = np.concatenate([V, np.array(extra)], 0)
    if not orient_outward(V, F[:n_side]):
        F = [tuple(reversed(f)) for f in F]
        UV2 = []
        k = 0
        for f in F:
            UV2 += list(reversed(UV[k:k + len(f)]))
            k += len(f)
        UV = UV2
    ob = shapes.from_arrays(name, V, F, UV, part=part)
    ob["n_side"] = n_side
    if smooth is not None:
        shapes.smooth_shade(ob, smooth)
    return ob


def prism(profile, lo, hi, axis="Y", name="prism", chamfer=0.0, smooth=30.0, part=None):
    """A 2D profile extruded between lo and hi along an axis, with an optional chamfered rim at both ends (rings inset by `chamfer`).
    profile: [(a, b)] in the two other axes, in XYZ order (axis Y: (x, z); axis X: (y, z); axis Z: (x, y))."""
    p = np.asarray(profile, np.float64)
    cen = p.mean(0)
    ax = "XYZ".index(axis)
    oth = [i for i in range(3) if i != ax]

    def ring(t, inset):
        q = p.copy()
        if inset:
            d = q - cen
            ln = np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
            q = q - d / ln * np.minimum(inset, ln * 0.5)
        out = np.zeros((len(q), 3))
        out[:, oth[0]] = q[:, 0]
        out[:, oth[1]] = q[:, 1]
        out[:, ax] = t
        return out

    if chamfer > 0:
        rings = [ring(lo, chamfer), ring(lo + chamfer, 0), ring(hi - chamfer, 0), ring(hi, chamfer)]
    else:
        rings = [ring(lo, 0), ring(hi, 0)]
    return loft(rings, name, smooth=smooth, part=part)


def block(size, at=(0, 0, 0), chamfer=0.006, jitter=0.0, seed=0, name="block", rot=None, part=None):
    """shapes.chamfered_box placed at a point (its centre), optionally rotated (a Matrix or Euler tuple in degrees), transform applied."""
    ob = shapes.chamfered_box(size, chamfer, jitter, seed, name=name, part=part)
    m = Matrix.Translation(Vector(at))
    if rot is not None:
        if not isinstance(rot, Matrix):
            from mathutils import Euler
            rot = Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
        m = m @ rot
    ob.matrix_world = m
    shapes.apply_transform(ob)
    return ob


def place(ob, at=(0, 0, 0), rot=None):
    """Moves (and rotates, Euler degrees XYZ) an object and bakes the transform."""
    m = Matrix.Translation(Vector(at))
    if rot is not None:
        from mathutils import Euler
        m = m @ Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
    ob.matrix_world = m @ ob.matrix_world
    shapes.apply_transform(ob)
    return ob


def mirror_x(ob):
    """Mirrors a mesh in the YZ plane and flips its faces so they still point out."""
    v = shapes.verts_of(ob)
    v[:, 0] *= -1
    shapes.set_verts(ob, v)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    return ob


def dome_bolt(at, r=0.015, h=0.014, name="bolt", segs=8, up=(0, 0, 1)):
    """A round-headed bolt or spike head, its base sunk 3 mm into what it holds."""
    ob = shapes.lathe([(r * 0.98, -0.003), (r, h * 0.35), (r * 0.72, h * 0.82), (0.0, h)], segs, name=name, close_bottom=True)
    q = Vector((0, 0, 1)).rotation_difference(Vector(up).normalized())
    ob.matrix_world = Matrix.Translation(Vector(at)) @ q.to_matrix().to_4x4()
    shapes.apply_transform(ob)
    return ob


def export_part(ob, asset_id, category, **kw):
    """wb.export_asset with the kit's defaults: vertex colour on. Notes placeholder textures in the sidecar."""
    notes = kw.pop("notes", "")
    if ATLAS.get("placeholders") and (category == "prop" or ATLAS["placeholders"] != ["brick"]):
        notes = (notes + " " if notes else "") + f"PLACEHOLDER TEXTURES in use for: {', '.join(ATLAS['placeholders'])}."
    extra = kw.pop("extra", {}) or {}
    extra.setdefault("texture_sets", sorted({"track_ballast_weedy" if m.name == "m_track_ballast_weedy" else "track_ballast" if m.name == "m_track_ballast"
                                             else "track_trim" if m.name in ("m_track_trim", "nosnow_steel_track") else "rail_trim"
                                             for m in ob.data.materials if m and m.name.startswith(("m_", "nosnow_"))}))
    return wb.export_asset(ob, asset_id, category, vertex_color="ACTIVE", notes=notes, extra=extra, **kw)
