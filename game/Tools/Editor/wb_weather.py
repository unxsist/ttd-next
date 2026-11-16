"""The weathering layer of the asset master materials (docs/art/weathering.md, "Engine specification").

  MPC_Weather            globals: north, damp, age bias, an age override for review runs, layer gains
  T_wx_*                 the six shared overlay textures (C:\\ttd\\weather\\overlays\\packed)
  MF_Weathering_<stamp>  the material function every opaque master calls last, before the season
  MI_Wx_<class>          not made: the class numbers go straight into each asset's instances
                         (class_parameters), so there is one shader per master and no permutations

One source for the numbers: art/blender/weather/recipe.json, the file the Blender preview reads.
The formulas below are art/blender/weather/preview.py (_wrap), line for line; where the engine
differs, a comment says so.

What the engine does differently, on purpose:
  - No static switches. Every optional texture read sits in a branch on a class number, and every
    overlay is read with a mip level computed from the size of a pixel on the surface, so the
    reads are legal inside branches, there is one shader per master instead of one per class,
    and there are no screen-space derivatives to go wrong at silhouettes and projection seams.
  - Up-facing surfaces of chained pieces are laid out in true world space, so track on a curve
    and platforms at any angle run on without a seam.
  - Spinning parts measure "height above the ground" at their axle, not in their own turning frame.
  - A detail layer (waviness and fine roughness) for flat-coloured surfaces. Not in the recipe:
    its strength per class is DETAIL below.

Other material builders (the railway's masters) weather their surfaces with:
    import wb_weather
    w = wb_weather.call(g, wb_weather.latest_function(), base_colour, roughness, metallic, world_normal)
    # w outputs: BaseColor, Roughness, Metallic, Normal, Sky (1 = open to the sky: gate snow with it), Wet
and their instances take wb_weather.class_parameters(slot, category) and asset_parameters(sidecar, ...).
"""
import json
import os
import re
import struct as pystruct
import zlib

import unreal
from content_lib import EAL, F1, F3, F4, MAT, MEL, PROJECT_DIR, TEX, Graph, get_or_create, import_texture, load, log, struct

S = unreal.MaterialSamplerType
REPO = os.path.abspath(os.path.join(PROJECT_DIR, ".."))
RECIPE_PATH = os.path.join(REPO, "art", "blender", "weather", "recipe.json")
WEATHER_DIR = os.environ.get("TTD_WEATHER", r"C:\ttd\weather")
OVERLAYS = os.path.join(WEATHER_DIR, "overlays", "packed")
WX_TEX = f"{TEX}/Weather"
SOOT_RADIUS = {"smoke": 2.4, "chimney": 1.8, "soot": 2.0}

# Per-instance custom data (shared layout: WbWeather.h, rail_materials.py uses 2..6 for the track bend).
PID_AGE, PID_DAMP, PID_SOOT, PID_SEED = 7, 8, 9, 10
# rail (site fit): where the ground or the water an instance stands in is, in metres above its origin; below -500 = not
# set, the asset's own WxGround. A bridge pier's origin is at the deck: only whoever places it knows where the water is.
# 2000 is added when the line is water (FWbWeatherInstance::bInWater): then the wet band and the green line are drawn at it.
PID_GROUND = 11

# The class numbers travel as eight vectors. Order matters only here.
PACK = [
    ("WxK0", ("var", "inst", "fade", "wash")),
    ("WxK1", ("film", "streak", "leak", "stain")),
    ("WxK2", ("cracks", "efflo", "wear", "under_rough")),
    ("WxK3", ("under_metal", "rust", "bloom", "algae")),
    ("WxK4", ("damp_h", "moss", "soot_self", "soot_src")),
    ("WxK5", ("dust", "dust_h", "splash", "bird")),
    ("WxK6", ("oil", "stripe", "railrust", "verge")),
    ("WxK7", ("porous", "rvar", "detail", "on")),
    ("WxK8", ("polish", "bright", "spare_b", "spare_c")),
]
COLOURS = [("WxFadeTint", "fade_tint"), ("WxWashCol", "wash_col"), ("WxDustCol", "dust_col"), ("WxStreakCol", "streak_col"),
           ("WxUnderCol", "under_col"), ("WxEarthCol", "earth_col"), ("WxLowDustCol", "low_dust_col")]

# Surface detail per class (not in the recipe: the engine's own). Waviness of the surface as a
# fraction of the full effect: sheet metal and paint show it in their reflections, masonry has
# its own normal map and needs little.
DETAIL = {"loco_paint": 1.0, "loco_black": 1.0, "coach_roof": 0.8, "wagon_timber": 0.6, "bright_metal": 0.5, "steel_run": 0.4,
          "underframe": 0.7, "glass": 0.25, "paint_timber": 0.7, "timber": 0.5, "iron": 0.8, "plaster": 0.6, "matte": 0.5, "prop": 0.6,
          "roof_slate": 0.3}
# Steel that is polished by running (tyres, rods, crossheads on their own slot) keeps its surface on a moving part:
# dust and brake dust settle on the wheel centres and the frames, not on what rubs.
POLISH = {"steel_run": 1.0}

_recipe = None


def recipe():
    global _recipe
    if _recipe is None:
        with open(RECIPE_PATH, encoding="utf-8") as f:
            _recipe = json.load(f)
    return _recipe


# ------------------------------------------------------------------------------------------
# Paint schemes per instance (docs/art/town-colour.md section 3; the reference is art/blender/town/paint.py)

PAINT_ERAS = ("1890", "1930", "1965", "1995", "2045")


def _srgb_to_linear(h):
    c = [int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5)]
    return [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]


def paint_hlsl():
    """The body of the PaintVC custom node: the vertex colour, repainted by the instance's scheme when its alpha carries a
    paint code. Inputs: VC (float3), VA (alpha), Rnd (custom data 0), PaintEra (the asset's era, -1: no paint codes),
    Year (MPC_Weather.WxYear). The table is the recipe's "paint", linear, as a constant array (5 eras x rows x 8).
    Two encodings (recipe "paint": "step"): 2 (the default) byte = 255 - 2 (8 g + u), 15 groups, paint when
    15 <= byte <= 239; 1 byte = 255 - (8 g + u), 30 groups, paint when 8 <= byte <= 247 (needs the alpha byte to
    arrive exactly through import and Nanite). A group missing from an era's table keeps its authored colour."""
    p = recipe().get("paint")
    if not p:
        return "return VC;"
    step = int(p.get("step", 2))
    rows_per_era = 32 if step == 1 else 16
    max_g = 30 if step == 1 else 15
    groups = p["groups"]
    rows = []
    for e in PAINT_ERAS:
        for gi in range(rows_per_era):
            for s in range(8):
                v = [1.0, 1.0, 1.0]
                if 1 <= gi <= min(len(groups), max_g):
                    cols = p["eras"].get(e, {}).get(groups[gi - 1])
                    if cols:
                        v = _srgb_to_linear(cols[s % len(cols)])
                rows.append("float3(%.5f,%.5f,%.5f)" % tuple(v))
    mask = 0
    for g in p["repaint"]:
        if groups.index(g) + 1 <= max_g:
            mask |= 1 << (groups.index(g) + 1)
    years = [float(p["era_years"][e]) for e in PAINT_ERAS]
    if step == 1:
        decode = ("if (b < 8.0 || b > 247.0) { return C; }\n", "float k = 255.0 - b;\n")
    else:
        decode = ("if (b < 15.0 || b > 239.0) { return C; }\n", "float k = round((255.0 - b) * 0.5);\n")
    n = len(rows)
    return (
        "float3 C = VC;\n"
        "float b = round(VA * 255.0);\n"
        "if (Dbg > 0.5) {\n"
        "  // debug (wx.paint_debug 1): a coded surface on an asset with a paint era in a flat colour per group; coded but no\n"
        "  // era: magenta; not coded: dark grey. One frame shows whether the codes and the eras reach the pixel.\n"
        "  bool coded = %s;\n"
        "  if (!coded) { return float3(0.03, 0.03, 0.03); }\n"
        "  if (PaintEra < 0.0) { return float3(1.0, 0.0, 1.0); }\n"
        "  float kd = %s; float gd = floor(kd / 8.0);\n"
        "  float hd = frac(gd * 0.137 + 0.05) * 6.0;\n"
        "  return saturate(float3(abs(hd - 3.0) - 1.0, 2.0 - abs(hd - 2.0), 2.0 - abs(hd - 4.0)));\n"
        "}\n"
        "if (PaintEra < 0.0) { return C; }\n"
        % (("b >= 8.0 && b <= 247.0" if step == 1 else "b >= 15.0 && b <= 239.0"), ("255.0 - b" if step == 1 else "round((255.0 - b) * 0.5)"))
        + decode[0] +
        "static const float3 Pal[%d] = { " % n + ", ".join(rows) + " };\n"
        + decode[1] +
        "float g = floor(k / 8.0); float u = k - 8.0 * g;\n"
        "float s = floor(8.0 * frac(sin(Rnd * 91.7 + u * 12.9898 + 0.31) * 43758.5453));\n"
        "int ae = clamp(int(PaintEra + 0.5), 0, 4); int e = ae; int gi = clamp(int(g), 0, %d);\n" % (rows_per_era - 1) +
        "if (((uint(%d) >> uint(gi)) & 1u) != 0u) {\n" % mask +
        "  float y = Year - %.1f * frac(Rnd * 7.13 + 0.17);\n" % float(p["lag_years"]) +
        "  int ye = y >= %.1f ? 4 : y >= %.1f ? 3 : y >= %.1f ? 2 : y >= %.1f ? 1 : 0;\n" % (years[4], years[3], years[2], years[1]) +
        "  e = max(ae, ye);\n"
        "}\n"
        "float3 R = Pal[(ae * %d + gi) * 8];\n" % rows_per_era +
        "float3 P = Pal[(e * %d + gi) * 8 + clamp(int(s), 0, 7)];\n" % rows_per_era +
        "return C * clamp(P / max(R, 0.002), 0.0, 40.0);"
    )


def recipe_stamp():
    return str(int(os.path.getmtime(RECIPE_PATH)))


def classify(slot_name, category=None):
    """The weathering class of a material slot (None: not weathered): the first matching rule of recipe.json."""
    name = re.sub(r"\.\d+$", "", slot_name)
    for rx, cat, cls in recipe()["slots"]:
        if (cat is None or cat == category) and re.search(rx, name):
            return cls
    return None


def class_numbers(cls):
    k = dict(recipe()["defaults"])
    k.update(recipe()["classes"].get(cls, {}))
    # preview.py: the low dust is always the pale earth dust, even on classes whose own film is dark.
    k["low_dust_col"] = k["dust_col"] if k["dust_col"][0] > 0.15 else recipe()["defaults"]["dust_col"]
    k["detail"] = DETAIL.get(cls, 0.35)
    k["polish"] = POLISH.get(cls, 0.0)
    k["bright"] = k["spare_b"] = k["spare_c"] = 0.0
    k["on"] = 1.0
    return k


def rail_head_numbers():
    """The running band of the rails (slots nosnow_steel_track*). The recipe does not weather it: it is polished by
    every wheel. The engine only makes it read from far away (see "bright" in the shader)."""
    k = class_numbers("matte")
    for name, fields in PACK:
        for f in fields:
            k[f] = 0.0
    k["damp_h"] = k["dust_h"] = 1.0
    k["bright"] = 1.0
    k["on"] = 1.0
    return k


def class_parameters(slot_name, category):
    """(class, {vector parameter: rgba}) for a material instance. Unweathered slots get WxK7.a = 0."""
    cls = classify(slot_name, category)
    if slot_name.startswith("nosnow_steel_track"):
        cls, k = "rail_head", rail_head_numbers()
    elif cls is None:
        return None, {"WxK7": (0.0, 0.0, 0.0, 0.0)}
    else:
        k = class_numbers(cls)
    vectors = {name: tuple(float(k[f]) for f in fields) for name, fields in PACK}
    for name, field in COLOURS:
        vectors[name] = tuple(float(v) for v in k[field]) + (1.0,)
    return cls, vectors


def soot_sources(anchors):
    """[(x, y, z, radius)] in the asset's Blender metres, from the sidecar's smoke, chimney_* and soot_* anchors."""
    out = []
    for name, p in sorted((anchors or {}).items()):
        for key, rad in SOOT_RADIUS.items():
            if name.startswith(key):
                out.append((float(p[0]), float(p[1]), float(p[2]), rad))
                break
    return out[:4]


def chains(asset_id, category):
    """Pieces that are laid end to end weather as one thing: their overlays are laid out in world space."""
    # rail (the decades): road modules chain tile to tile like track (docs/art/asset-contract.md, "Roads").
    return (category in ("track", "road") or asset_id.startswith(("track_", "road_", "platform_", "viaduct_", "bridge_", "retaining_wall", "tunnel_"))
            or "fence" in asset_id or "_wall_" in asset_id)


def asset_parameters(asset_id, category, sidecar, part_of=None):
    """Per-asset numbers: (scalars, vectors). part_of: (kind, height of the part's origin above the rail or ground,
    radius) when the mesh is a moving part of another asset."""
    scalars, vectors = {}, {}
    ground = float(recipe()["defaults"].get("ground", 0.0))
    bounds = sidecar.get("bounds") or {}
    zmin = (bounds.get("min") or [0, 0, 0])[2]
    spin = 0.0
    if part_of:
        kind, height, radius = part_of
        ground = -height                       # parts hang below their parent: measure from the rail top (proof.py)
        spin = -1.0                            # a moving part (rods, crossheads, bogies): marked, not spinning
        if kind in ("wheelset", "rotor", "wheel"):   # rail (the decades): a road vehicle's wheel spins too
            spin = max(float(radius or 0.0), 0.01)
    elif zmin < -1.0:
        ground = zmin + 0.12                   # a viaduct arch hangs 17 m below its deck: measure from its lowest point
    scalars["WxGround"] = ground
    scalars["WxSpin"] = spin
    scalars["WxWorld"] = 1.0 if chains(asset_id, category) and not part_of else 0.0
    # integration: the village's sidecars call it suggested_age, rolling stock and track age; read both.
    age = sidecar.get("age", sidecar.get("suggested_age"))
    if age is None:
        age = suggested_age(asset_id, category)
    # look (2050 film): a thing of another era than 1905 is younger than its kind: an era-2050 building is fifteen
    # years old where a 1905 cottage has stood for decades. recipe.json "era_age" scales an age that is only a
    # suggestion (suggested_age, or the kind's); an age its artist states ("age") is kept.
    era = str(sidecar.get("era", ""))
    if era and "age" not in sidecar:
        age = float(age) * float(recipe().get("era_age", {}).get(era, 1.0))
    scalars["WxAge"] = float(age)
    for i in range(4):
        vectors[f"WxSoot{i}"] = (0.0, 0.0, 0.0, 0.0)
    for i, (x, y, z, r) in enumerate(soot_sources(sidecar.get("anchors"))):
        vectors[f"WxSoot{i}"] = (x, y, z, r)
    return scalars, vectors


def suggested_age(asset_id, category):
    """The asset's own default age, used when the game sets none per instance (recipe.json, instance_age)."""
    ages = recipe().get("instance_age", {})
    table = (("loco_express", "loco_express"), ("loco_", "loco_goods"), ("tender_", "loco_express"), ("coach_", "coach"), ("wagon_", "wagon"),
             ("track_", "track_main"), ("station_", "station"), ("platform_", "station"), ("viaduct_", "viaduct"), ("church", "church"),
             ("farm", "farm"), ("barn", "farm"), ("house_", "house"), ("prop_", "prop"),
             # rail (the decades): road modules wear like the main line; road vehicles like coaches and wagons
             ("road_", "track_main"), ("car_", "coach"), ("bus_", "coach"), ("tram_", "coach"), ("pod_", "coach"),
             ("van_", "wagon"), ("lorry_", "wagon"))
    for prefix, key in table:
        if asset_id.startswith(prefix) and key in ages:
            return ages[key]
    return recipe()["world_default"]["age"]


# ------------------------------------------------------------------------------------------
# Textures

def _png(path, w, h, rgba):
    """Writes a flat RGBA PNG (the defaults of texture parameters must be of the right kind)."""
    def chunk(tag, data):
        return pystruct.pack(">I", len(data)) + tag + data + pystruct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    row = b"\x00" + bytes(rgba) * w
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", pystruct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(row * h)) + chunk(b"IEND", b""))


def _flat_texture(name, rgba, kind):
    tex = load(f"{WX_TEX}/{name}")
    if tex is not None:
        return tex
    tmp = os.path.join(PROJECT_DIR, "Saved", f"{name}.png")
    os.makedirs(os.path.dirname(tmp), exist_ok=True)
    _png(tmp, 8, 8, rgba)
    return import_data_texture(tmp, WX_TEX, name, kind)


def import_data_texture(filename, dest, name, kind, clamp=False, clamp_v=False, lod_bias=0):
    """kind: 'bc7' (four linear channels), 'bc7_color' (sRGB colour with a linear alpha), 'mask' (linear, three channels),
    'normal' (a normal map)."""
    path = f"{dest}/{name}"
    tex = load(path)
    stamp = f"{int(os.path.getmtime(filename))}/{kind}/{int(clamp)}{int(clamp_v)}/{lod_bias}"
    if tex is not None and EAL.get_metadata_tag(tex, "wb_src_mtime") == stamp:
        return tex
    tex = import_texture(filename, dest, name, {"bc7_color": "color", "normal": "normal"}.get(kind, "mask"))
    C = unreal.TextureCompressionSettings
    A = unreal.TextureAddress
    if kind in ("bc7", "bc7_color"):
        tex.set_editor_property("compression_settings", C.TC_BC7)
    if kind != "normal":
        tex.set_editor_property("srgb", kind == "bc7_color")
    tex.set_editor_property("address_x", A.TA_CLAMP if clamp else A.TA_WRAP)
    tex.set_editor_property("address_y", A.TA_CLAMP if (clamp or clamp_v) else A.TA_WRAP)
    tex.set_editor_property("lod_bias", lod_bias)
    EAL.set_metadata_tag(tex, "wb_src_mtime", stamp)
    EAL.save_loaded_asset(tex)
    return tex


def default_mask():
    """No mask: the numbers preview.py uses when an asset has none (a little grime everywhere, open to the sky)."""
    return _flat_texture("T_WxMaskDefault", (31, 0, 0, 255), "bc7")


def flat_normal():
    """A truly flat normal map: the default of the Normal parameter. (/Engine/EngineMaterials/DefaultNormal is a relief,
    and showed as brickwork on every painted panel.)"""
    return _flat_texture("T_WxFlatNormal", (128, 128, 255, 255), "normal")


def white_mask():
    """White, of the Masks kind: the default ORM (occlusion 1, and roughness and metallic are then the factors alone)."""
    return _flat_texture("T_WxWhiteMask", (255, 255, 255, 255), "mask")


def overlay_textures():
    out = {}
    for name, kind, clamp_v in (("wx_macro", "bc7", False), ("wx_mid", "bc7", False), ("wx_fine", "bc7", False), ("wx_strip", "bc7", True),
                                ("wx_moss", "bc7_color", False), ("wx_rust", "bc7_color", False)):
        src = os.path.join(OVERLAYS, name + ".png")
        if not os.path.exists(src):
            raise RuntimeError(f"weather overlay missing: {src} (tools/buildpc/bl.sh weather art/blender/weather/overlays.py)")
        out[name] = import_data_texture(src, WX_TEX, f"T_{name}", kind, clamp_v=clamp_v)
    return out


def import_mask(png, asset_id, category, size):
    """An asset's weathering mask. Everything but hero rolling stock and big buildings loses its first mip (the spec)."""
    hero = category == "rolling" or size >= 1024
    return import_data_texture(png, f"{WX_TEX}/Masks", f"T_{asset_id}_wmask", "bc7", clamp=True, lod_bias=0 if hero else 1)


# ------------------------------------------------------------------------------------------
# The parameter collection

def build_mpc():
    mpc, _ = get_or_create("MPC_Weather", MAT, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars = {"WxDampGlobal": 0.0, "WxAgeBias": 0.0, "WxAgeOverride": -1.0, "WxSootOverride": -1.0, "WxOff": 0.0, "WxDetail": 1.0, "WxLodBias": 0.5,
               "WxMossPatch": 0.6, "WxStreakVary": 1.0, "WxNearBreak": 1.0, "WxYear": 1905.0, "WxInstGain": 1.0, "WxPaintDebug": 0.0}
    # WxNorth: the horizontal direction away from the sun, in map axes (x east, y north).
    vectors = {"WxNorth": (0.0, 1.0, 0.0, 0.0), "WxGainA": (1.0, 1.0, 1.0, 1.0), "WxGainB": (1.0, 1.0, 1.0, 1.0)}
    mpc.set_editor_property("scalar_parameters", [struct(unreal.CollectionScalarParameter, parameter_name=k, default_value=v) for k, v in scalars.items()])
    mpc.set_editor_property("vector_parameters", [struct(unreal.CollectionVectorParameter, parameter_name=k, default_value=unreal.LinearColor(*v)) for k, v in vectors.items()])
    EAL.save_loaded_asset(mpc)
    log("MPC_Weather")
    return mpc


# ------------------------------------------------------------------------------------------
# The function

def _defines():
    lines = []
    for name, fields in PACK:
        for i, f in enumerate(fields):
            lines.append(f"#define k_{f} {name[2:]}.{'xyzw'[i]}")
    return "\n".join(lines) + "\n"


def _undefs():
    return "\n" + "\n".join(f"#undef k_{f}" for _, fields in PACK for f in fields) + "\n"


# Inputs: C R Mt (the surface), NW (its world normal, with the normal map), M (the mask), LP (instance-local cm),
# WP (world cm), WR (world position turned into the instance's frame, cm), NL (instance-local normal), VN (world vertex
# normal), XW YW ZW (the instance's axes in world space), Cam (to the camera, world), Depth (cm), TanFov, ViewSize,
# Inst (age, damp, soot, seed: -1 = not set), Asset (WxGround, WxSpin, WxWorld, WxAge), Soot0..3, K0..K7, colours,
# Glob (damp, age bias, age override, soot override), Glob2 (off, detail, lod bias, 0), North, GainA, GainB, textures.
CODE = r"""
ONormal = NW; OSky = 1.0; OWet = 0.0; ORough = R; OMetal = Mt;
if (k_on < 0.5 || Glob2.x > 0.5) { return C; }

// ---------------------------------------------------------------- the instance's numbers
float age = Inst.x < -0.5 ? Asset.w : Inst.x;
age = saturate(age + Glob.y);
if (Glob.z >= 0.0) { age = Glob.z; }
float damp = saturate((Inst.y < -0.5 ? 0.3 : Inst.y) + Glob.x);
float soot = Inst.z < -0.5 ? 0.5 : Inst.z;
if (Glob.w >= 0.0) { soot = Glob.w; }
float world = Asset.z;
float seed = world > 0.5 ? 0.0 : Inst.w;
#define E(a0, a1) smoothstep(a0, a1, age)

// ---------------------------------------------------------------- where am I (Blender axes: metres, y flipped)
float3 Pl = float3(LP.x, -LP.y, LP.z) * 0.01;
float3 Pw = float3(WP.x, -WP.y, WP.z) * 0.01;
float3 Pr = float3(WR.x, -WR.y, WR.z) * 0.01;
float3 Nl = normalize(float3(NL.x, -NL.y, NL.z));
float3 N = normalize(float3(VN.x, -VN.y, VN.z));
float3 off = 7.0 * frac(seed * float3(0.137, 0.211, 0.073));
float3 Pt = lerp(Pl + off, Pw, world);          // up-facing surfaces of chained pieces: true world space
float3 Ps = lerp(Pl + off, Pr, world);          // their sides: the world, seen in the piece's own frame
float3 an = abs(Nl);
float2 uvP; float3 axU, axV;                     // the plane the surface faces most, and its axes in the instance's frame (Unreal)
if (an.z >= an.x && an.z >= an.y) { uvP = Pt.xy; axU = XW; axV = -YW; }
else if (an.x > an.y) { uvP = Ps.yz; axU = -YW; axV = ZW; }
else { uvP = Ps.xz; axU = XW; axV = ZW; }
float u = an.x > an.y ? Ps.y : Ps.x;
float up = saturate(N.z);
float side = 1.0 - abs(N.z);
float sideish = 1.0 - smoothstep(0.6, 0.98, N.z);
float h = Pl.z - Asset.x;
float spinR = max(Asset.y, 0.0);                 // Asset.y: a wheel's radius, or -1 for a moving part that does not spin
bool movingPart = Asset.y != 0.0;
if (spinR > 0.0) { h = -Asset.x; }               // a wheel's height above the rail is its axle's, whichever way it has turned
float north = saturate(dot(N, normalize(North.xyz)));
float sky = M.a, shelter = 1.0 - M.a;
OSky = sky;

// ---------------------------------------------------------------- how big is a pixel here (metres), and the mips that follow
float pxm = Depth * 0.01 * 2.0 * TanFov.x / max(ViewSize.x, 1.0);
pxm *= 1.0 / sqrt(max(abs(dot(normalize(VN), normalize(Cam))), 0.3));
float tw, th;
TexFine.GetDimensions(tw, th);
float lodBase = log2(max(pxm * tw, 1e-6)) + Glob2.z;      // for a texture that covers one metre
#define LOD(covers) max(lodBase - log2(covers), 0.0)

float4 T1 = TexMacro.SampleLevel(TexMacroSampler, uvP / 4.0, LOD(4.0));
float4 T2 = TexMacro.SampleLevel(TexMacroSampler, uvP / 11.0 + 0.37, LOD(11.0));
float4 Tm = TexMid.SampleLevel(TexMidSampler, uvP / 2.0, LOD(2.0));
float4 Tf = TexFine.SampleLevel(TexFineSampler, uvP, LOD(1.0));
float Gr = T1.r, Gr2 = T2.r;
float macro = 0.55 * Gr + 0.65 * Gr2;
float So = Tm.r, Al = Tm.g, Ws = Tm.b, Cr = Tm.a;
float Du = Tf.r, Ch = Tf.g, Oi = Tf.b, Bd = Tf.a;

float3 C0 = C; float R0 = R; float M0 = Mt;       // the surface as the asset made it

// ---------------------------------------------------------------- 1 tone and fading
float h1 = frac(abs(sin(seed * 12.9898) * 43758.5453));
float h2 = frac(abs(sin(seed * 78.233) * 12543.21));
// colour (night 4): the global gain on the per-instance tone (Glob3.z, wx.inst_gain): no two buildings' brick, stone,
// concrete or render alike, warm and cool, without a re-import of the class numbers
float tone = 1.0 + k_inst * Glob3.z * (2.0 * h1 - 1.0);
float warm = 0.5 * k_inst * Glob3.z * (2.0 * h2 - 1.0);
C *= tone * float3(1.0 + warm, 1.0, 1.0 - warm);
C *= 1.0 + 2.4 * k_var * GainA.x * (0.6 * Gr2 + 0.4 * Gr - 0.38);
float f = saturate(k_fade * GainA.x * E(0.1, 0.9) * (0.35 + 0.65 * sky) * (0.25 + 1.5 * macro));
C = lerp(C, dot(C, float3(0.2126, 0.7152, 0.0722)) * FadeTint.rgb, f);

// ---------------------------------------------------------------- 2 wash in the recesses, dust film where rain does not wash
float g = saturate(1.6 * k_wash * GainA.y * E(0.0, 0.5) * M.r * (0.5 + macro));
C = lerp(C, WashCol.rgb, 0.85 * g);
float d0 = saturate(k_film * GainA.y * E(0.05, 0.7) * (0.25 + macro) * (0.15 + 1.1 * shelter * side + 0.45 * up) * (0.5 + 1.2 * Du));
C = lerp(C, DustCol.rgb, 0.7 * d0);

// ---------------------------------------------------------------- 3 streaks, stains, cracks
float st = 0.0;
float dRun = (1.0 - M.b) * 2.5;                  // metres below the run-off source
[branch] if ((k_streak > 0.0 || k_leak > 0.0) && M.b > 0.02)
{
    // The engine's own (Glob3.x, wx.streak_vary; 0 = the recipe as written): one strip of streaks under every ledge of
    // every asset reads as a stamp. The blotch overlay is read once more on the line of the source itself (same place
    // along the wall, the height the water starts from), so the number is the same all the way down a run: it slides
    // the strip sideways, makes the runs of this ledge longer or shorter and this ledge wetter or drier than the next.
    float Gs = TexMacro.SampleLevel(TexMacroSampler, float2(u / 3.1 + 0.23, (Pl.z + dRun) / 3.1 + off.x), LOD(3.1)).r;
    float vary = Glob3.x;
    float us = u / 2.0 + vary * 1.9 * Gs;
    float vs = clamp(dRun / (2.0 * lerp(1.0, 0.55 + 1.1 * Gs, vary)), 0.003, 0.997);
    // The strip hangs from the top of its image (v = 0 in Unreal). u wraps, v is clamped.
    float4 Tsr = TexStrip.SampleLevel(TexStripSampler, float2(us, vs), LOD(2.0));
    float Lk = TexStrip.SampleLevel(TexStripSampler, float2(us + 0.31, vs), LOD(2.0)).g;
    float s0 = smoothstep(0.02, 0.3, M.b) * sideish * E(0.05, 0.6) * (0.25 + 0.75 * sky) * lerp(1.0, 0.45 + 1.3 * Gs, vary);
    float runs = 2.4 * k_streak * Tsr.r * (0.15 + 1.3 * smoothstep(0.2, 0.7, Gr));
    float leaks = 1.8 * k_leak * Lk * smoothstep(0.3, 0.55, Gr2);
    float beard = 0.55 * k_streak * M.b * M.b * (0.15 + 1.1 * macro);
    st = saturate(s0 * (runs + leaks + beard) * GainA.z);
    C = lerp(C, StreakCol.rgb, st);
}
float ws = saturate(1.5 * k_stain * E(0.15, 0.8) * Ws * (0.3 + macro));
C = lerp(C, C * float3(0.62, 0.56, 0.48), ws);
float ef = saturate(1.5 * k_efflo * E(0.2, 0.8) * Ws * sky * side);
C = lerp(C, float3(0.72, 0.70, 0.66), 0.55 * ef);
float cr = saturate(2.0 * k_cracks * E(0.3, 1.0) * Cr);
C = lerp(C, 0.35 * C, cr);

// ---------------------------------------------------------------- 4 wear: the layer below shows; rust
float t = k_wear * GainA.w * E(0.15, 1.0);
float w = t > 0.0 ? smoothstep(1.0 - t, 1.0 - t + 0.12, 0.62 * M.g + 0.5 * Ch * (0.35 + 0.65 * macro) + 0.1 * (Du - 0.2)) : 0.0;
C = lerp(C, UnderCol.rgb, w);
float ru = 0.0;
[branch] if (k_rust > 0.0 || k_bloom > 0.0)
{
    float4 Ru = TexRust.SampleLevel(TexRustSampler, uvP, LOD(1.0));
    ru = saturate(k_rust * E(0.3, 0.9) * w * (0.5 + Ru.a) + 1.5 * k_bloom * E(0.35, 1.0) * Ru.a * (0.3 + 0.7 * M.r + 0.4 * macro));
    C = lerp(C, 0.8 * Ru.rgb, ru);
}

// ---------------------------------------------------------------- 5 what grows: algae at the damp foot, moss and lichen
float a0 = pow(saturate(1.0 - h / max(k_damp_h, 0.01)), 1.5);
float al = saturate(2.0 * k_algae * GainB.x * E(0.1, 0.8) * (0.5 + damp) * (1.7 * Al + 0.25) * a0 * (0.45 + 0.55 * north));
C = lerp(C, C * float3(0.50, 0.56, 0.38), 0.8 * al);
C = lerp(C, float3(0.09, 0.11, 0.06), 0.25 * al);
float mo = 0.0;
[branch] if (k_moss > 0.0)
{
    float field = (0.8 * up * up + 0.9 * M.r * up + 0.5 * a0) * (0.6 + 0.7 * north) * (0.3 + 0.7 * sky)
                * 8.0 * k_moss * GainB.x * E(0.1, 0.75) * (0.6 + 0.8 * damp) * (0.05 + 1.7 * macro);
    float clump = 0.12 + 1.25 * smoothstep(0.22, 0.6, Gr2);
    [branch] if (field * clump > 0.30)
    {
        float4 Mo = TexMoss.SampleLevel(TexMossSampler, uvP, LOD(1.0));
        mo = Mo.a * smoothstep(0.30, 0.75, field * clump);
        // The engine's own (Glob2.w, wx.moss_patch; 0 = the recipe as written): the moss overlay repeats every metre, and
        // a roof where every rosette shows reads as an even sprinkle. The 4 m blotch thins it into patches with bare slate between.
        mo *= lerp(1.0, smoothstep(0.16, 0.50, Gr), Glob2.w);
        C = lerp(C, 0.75 * Mo.rgb, mo);
    }
}

// ---------------------------------------------------------------- 6 what settles: soot, low dust, splash, droppings, oil
float sf = 0.0;
float4 src[4] = { Soot0, Soot1, Soot2, Soot3 };
for (int i = 0; i < 4; i++)
{
    if (src[i].w > 0.0)
    {
        float dist = distance(Pl, src[i].xyz);
        float close = pow(saturate(1.0 - dist / src[i].w), 1.3);
        float below = 0.9 * M.b * saturate(1.0 - dist / (2.2 * src[i].w));       // washed down the run-off below the source
        sf = max(sf, max(close, below));
    }
}
float amount = 1.6 * soot * k_soot_src * sf + k_soot_self * E(0.0, 0.6) * up;
float so = saturate(amount * GainB.y * (0.75 * So + 0.6) * (0.7 + 0.6 * up + 0.4 * M.r));
C = lerp(C, float3(0.020, 0.019, 0.018), 0.9 * so);
float dl = saturate(1.3 * k_dust * GainB.z * E(0.0, 0.5) * pow(saturate(1.0 - h / max(k_dust_h, 0.01)), 1.6) * (0.35 + 1.1 * Du) * (0.5 + macro));
C = lerp(C, LowDustCol.rgb, 0.8 * dl);
float sp = 0.0;
[branch] if (k_splash > 0.0 && h < 1.2 && spinR <= 0.0)
{
    // The mud stands on the bottom of its image (v = 1 in Unreal).
    float Mu = TexStrip.SampleLevel(TexStripSampler, float2(u / 2.0 + 0.17, clamp(1.0 - h / 2.0, 0.003, 0.997)), LOD(2.0)).b;
    sp = saturate(1.6 * k_splash * GainB.z * E(0.0, 0.4) * Mu * side * (0.2 + 1.5 * macro));
    C = lerp(C, EarthCol.rgb, 0.7 * sp);
}
float bd = saturate(3.0 * k_bird * E(0.3, 1.0) * Bd * up * up * up * (0.3 + 2.0 * M.g));
C = lerp(C, float3(0.82, 0.82, 0.78), bd);
float stripe = 0.0;
if (k_stripe > 0.0 || k_railrust > 0.0 || k_verge > 0.0)       // track: across the track is the piece's own x
{
    float ax = abs(Pl.x);
    stripe = k_stripe * up * (1.0 - smoothstep(0.18, 0.62, ax));
    float rr = saturate(k_railrust * up * (1.0 - smoothstep(0.06, 0.30, abs(ax - 0.75))) * (0.5 + macro));
    C = lerp(C, float3(0.16, 0.085, 0.045), 0.55 * rr);
    float vg = saturate(k_verge * E(0.2, 0.9) * smoothstep(1.25, 2.1, ax) * (0.2 + 1.3 * macro));
    C = lerp(C, C * float3(0.55, 0.62, 0.36), 0.8 * vg);
}
float oi = saturate(k_oil * (1.6 * Oi + 0.2 * M.r) * (0.5 + macro) + stripe * (0.30 + 0.9 * Oi + 0.5 * Gr));
C = lerp(C, float3(0.014, 0.012, 0.010), 0.85 * oi);

// ---------------------------------------------------------------- 7 wet
float wt = damp * k_porous * saturate(0.7 * a0 + 0.4 * M.r + 0.6 * st + 0.3 * al);
C *= lerp(1.0, 0.68, wt * GainB.w);
// >>> rail (site fit): standing in water. Whoever placed the instance gave it its water line (h = 0 there, Water = 1): the
// stone is always wet for a hand or two above the water (dark, glossy), green at the surface and under it, the damp is
// drawn on up the stone, fading, and where the wet ends the river has left a pale line of dried silt. Only instances told
// they stand in water get any of this.
[branch] if (Water > 0.5 && h < 1.5)
{
    float wlN = (Gr - 0.45) * 0.10 + (Gr2 - 0.45) * 0.07;                       // the line is never ruled
    float wlH = h + wlN;
    float wlBand = 1.0 - smoothstep(0.12, 0.26, wlH);                            // always wet: under the water and a hand or two above
    float wlCreep = (1.0 - smoothstep(0.22, 0.90, wlH + (macro - 0.6) * 0.3)) * 0.38;
    float wlGreen = (1.0 - smoothstep(0.02, 0.15, wlH)) * (0.60 + 0.6 * Al);     // algae at the line and under it
    wlGreen = max(wlGreen, (1.0 - smoothstep(0.08, 0.34, wlH)) * 0.40 * smoothstep(0.22, 0.55, Al));   // and in patches a little above
    float wlSilt = (1.0 - smoothstep(0.0, 0.07, abs(wlH - 0.30))) * (0.35 + 0.65 * smoothstep(0.3, 0.7, Gr2));   // the tide mark
    C *= lerp(1.0, 0.50, saturate(0.92 * wlBand + wlCreep));
    C = lerp(C, float3(0.070, 0.115, 0.036), saturate(0.80 * wlGreen));
    C = lerp(C, float3(0.40, 0.385, 0.33), 0.30 * wlSilt * (1.0 - wlBand));
    R = lerp(R, 0.12, 0.9 * wlBand);
    wt = max(wt, saturate(wlBand + wlCreep));
}
// <<< rail

// ---------------------------------------------------------------- 8 roughness and metal
float dep = saturate(d0 + dl + 0.8 * st + so + mo + sp + 0.5 * al + ru);
R = lerp(R, 0.92, dep);
R = lerp(R, k_under_rough, w * (1.0 - ru));
R = lerp(R, 0.3, oi);
R = lerp(R, 0.5 * R, wt * GainB.w);
R = saturate(R + k_rvar * (macro - 0.45));
Mt = lerp(Mt, k_under_metal, w);
Mt = lerp(Mt, 0.0, saturate(dep + ru));

// ---------------------------------------------------------------- the engine's own: what the rail keeps bright
if (movingPart)
{
    // Steel that runs (tyres, rods, crossheads: the class says so) keeps its own bright surface on a moving part; only
    // the oil stays on it. Dust belongs on the wheel centres and the frames.
    float keep = 0.9 * k_polish * (1.0 - oi);
    C = lerp(C, C0, keep); R = lerp(R, R0, keep); Mt = lerp(Mt, M0, keep);
}
if (spinR > 0.0)
{
    // A wheel's tread and flange are polished by the rail every turn, whatever slot they are on: no deposit survives there.
    float rad = length(Pl.yz);
    float tread = smoothstep(spinR - 0.035, spinR - 0.008, rad) * (1.0 - smoothstep(0.35, 0.75, an.x));
    C = lerp(C, float3(0.50, 0.50, 0.51), tread);
    R = lerp(R, 0.27, tread);
    Mt = lerp(Mt, 1.0, tread);
}

if (k_bright > 0.0)
{
    // The polished head of a rail. Close up it is what the asset made it: bright steel that mirrors the sky. From the
    // gameplay camera a mirror 7 cm wide shows a patch of mid sky, darker than the sunlit ballast beside it, and the line
    // of the railway goes dull exactly where the eye wants it to gleam. So as the head shrinks toward a pixel it turns
    // into a pale satin strip, which takes the sun from every side.
    float farHead = smoothstep(0.004, 0.022, pxm) * k_bright;
    C = lerp(C, float3(0.86, 0.87, 0.90), 0.85 * farHead);
    Mt = lerp(Mt, 0.35, farHead);
    R = lerp(R, 0.42, farHead);
}

// ---------------------------------------------------------------- the engine's own: surface detail
// No sheet of metal, plaster or boarding is flat. A slow waviness bends the reflections (read from the
// blotch overlay as a height, three taps), and a fine speckle breaks the gloss up close. Both fade
// before a wave is smaller than a few pixels, so nothing crawls.
float detail = k_detail * Glob2.y * (1.0 - dep) * (1.0 - saturate(mo * 2.0));
float waveFade = saturate(1.6 - pxm / 0.012);
[branch] if (detail * waveFade > 0.01)
{
    float lw = max(lodBase - log2(2.8), 3.0);
    float2 uw = uvP / 2.8 + 0.19;
    float e0 = 0.02;
    float h0 = TexMacro.SampleLevel(TexMacroSampler, uw, lw).r;
    float hx = TexMacro.SampleLevel(TexMacroSampler, uw + float2(e0, 0.0), lw).r;
    float hy = TexMacro.SampleLevel(TexMacroSampler, uw + float2(0.0, e0), lw).r;
    float2 grad = float2(hx - h0, hy - h0) * (0.0035 / e0) * detail * waveFade;
    ONormal = normalize(NW - (axU * grad.x + axV * grad.y));
}
R = saturate(R + 0.22 * detail * saturate(1.5 - pxm / 0.004) * (Du - 0.32));
// A second, finer scale near the camera (Glob3.y, wx.near_break): the fine pack read 3.7 times smaller, so the calm
// stretches of evenly worn paint between the marks carry specks and rubs of their own when a pixel is a few
// millimetres. Gone by about 30 m, where it would only be noise.
float nearFade = saturate(1.6 - pxm / 0.004) * Glob3.y;
[branch] if (nearFade > 0.01)
{
    float4 Tn = TexFine.SampleLevel(TexFineSampler, uvP * 3.7 + 0.41, max(lodBase + log2(3.7), 0.0));
    // Only the soft speck, in tone and in gloss, and more of it where the surface is already uneven. (A first version
    // also cut hard little nicks from the chip channel: at this scale they repeated every 27 cm as a wallpaper of ticks.)
    float speck = (Tn.r - 0.30) * nearFade * (0.35 + macro);
    C *= 1.0 + 0.24 * speck * (1.0 - 0.6 * dep);
    R = saturate(R + 0.28 * speck);
}

ORough = R; OMetal = Mt; OWet = wt;
return saturate(C);
#undef E
#undef LOD
"""


def latest_function():
    """The newest MF_Weathering_<stamp> (functions get a new name per build: see STAMP in build_materials.py)."""
    names = sorted(str(p).split(".")[0] for p in EAL.list_assets(MAT, recursive=False) if "/MF_Weathering_" in str(p))
    return unreal.load_asset(names[-1]) if names else None


def _enum(enum, *names):
    for n in names:
        if hasattr(enum, n):
            return getattr(enum, n)
    raise RuntimeError(f"none of {names} in {enum}: {[d for d in dir(enum) if d.isupper()]}")


def build_function(stamp, mpc=None):
    """MF_Weathering: BaseColor, Roughness, Metallic, Normal (world) in; the same out, weathered, plus Sky and Wet."""
    mpc = mpc or load(f"{MAT}/MPC_Weather") or build_mpc()
    tex = overlay_textures()
    g = Graph(MAT, f"MF_Weathering_{stamp}", function=True)
    g.mat.set_editor_property("description", "The shared weathering layer (docs/art/weathering.md). Call last, before the season.")
    base = g.fn_input("BaseColor", "vec3", (0.5, 0.5, 0.5), 0)
    rough = g.fn_input("Roughness", "scalar", (0.6,), 1)
    metal = g.fn_input("Metallic", "scalar", (0.0,), 2)
    normal = g.fn_input("Normal", "vec3", (0, 0, 1), 3)

    PT = unreal.MaterialPositionTransformSource
    VS = unreal.MaterialVectorCoordTransformSource
    VT = unreal.MaterialVectorCoordTransform
    v_instance_src = _enum(VS, "TRANSFORMSOURCE_INSTANCE", "TRANSFORMSOURCE_PARTICLE_WORLD", "TRANSFORMSOURCE_LOCAL")
    v_instance_dst = _enum(VT, "TRANSFORM_INSTANCE", "TRANSFORM_PARTICLE_WORLD", "TRANSFORM_LOCAL")

    # World position without the material's own offsets: a bent track panel is weathered as the straight one it was baked as.
    wp_plain = g.node(unreal.MaterialExpressionWorldPosition, world_position_shader_offset=_enum(unreal.WorldPositionIncludedOffsets, "WPT_EXCLUDE_ALL_SHADER_OFFSETS"))
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    lp = g.node(unreal.MaterialExpressionTransformPosition, transform_source_type=_enum(PT, "TRANSFORMPOSSOURCE_WORLD"),
                transform_type=_enum(PT, "TRANSFORMPOSSOURCE_INSTANCE", "TRANSFORMPOSSOURCE_LOCAL"))
    g.link(wp_plain, "", lp, "")
    wr = g.node(unreal.MaterialExpressionTransform, transform_source_type=VS.TRANSFORMSOURCE_WORLD, transform_type=v_instance_dst)
    # (through a custom node: it hands the position on as a plain vector, which is what a direction transform takes)
    g.link(g.custom("return WP;", [("WP", wp)], F3, "WxWorldAsVector"), "", wr, "")
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    nl = g.node(unreal.MaterialExpressionTransform, transform_source_type=VS.TRANSFORMSOURCE_WORLD, transform_type=v_instance_dst)
    g.link(vn, "", nl, "")

    def axis(x, y, z):
        t = g.node(unreal.MaterialExpressionTransform, transform_source_type=v_instance_src, transform_type=VT.TRANSFORM_WORLD)
        g.link(g.const3(x, y, z), "", t, "")
        return t

    cam = g.node(unreal.MaterialExpressionCameraVectorWS)
    depth = g.node(unreal.MaterialExpressionPixelDepth)
    VP = unreal.MaterialExposedViewProperty
    tan_fov = g.node(unreal.MaterialExpressionViewProperty, **{"property": _enum(VP, "MEVP_TAN_HALF_FIELD_OF_VIEW")})
    view_size = g.node(unreal.MaterialExpressionViewProperty, **{"property": _enum(VP, "MEVP_VIEW_SIZE")})

    mask_uv = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    mask = g.tex_param("WxMask", default_mask(), S.SAMPLERTYPE_LINEAR_COLOR, uv=mask_uv)

    pid = unreal.MaterialExpressionPerInstanceCustomData
    inst = g.custom("return float4(A, D, S, Seed);", [("A", g.node(pid, data_index=PID_AGE, const_default_value=-1.0)),
                                                      ("D", g.node(pid, data_index=PID_DAMP, const_default_value=-1.0)),
                                                      ("S", g.node(pid, data_index=PID_SOOT, const_default_value=-1.0)),
                                                      ("Seed", g.node(pid, data_index=PID_SEED, const_default_value=0.0))], F4, "WxInstance")
    ground_i = g.node(pid, data_index=PID_GROUND, const_default_value=-1000.0)
    asset = g.custom("float gi = GI > 1000.0 ? GI - 2000.0 : GI; return float4(gi < -500.0 ? G : gi, Sp, W, A);",
                     [("G", g.scalar("WxGround", 0.0)), ("GI", ground_i),
                      ("Sp", g.scalar("WxSpin", 0.0)), ("W", g.scalar("WxWorld", 0.0)), ("A", g.scalar("WxAge", 0.5))], F4, "WxAsset")
    in_water = g.custom("return GI > 1000.0 ? 1.0 : 0.0;", [("GI", ground_i)], F1, "WxInWater")
    glob = g.custom("return float4(D, B, O, S);", [("D", g.mpc(mpc, "WxDampGlobal")), ("B", g.mpc(mpc, "WxAgeBias")), ("O", g.mpc(mpc, "WxAgeOverride")),
                                                   ("S", g.mpc(mpc, "WxSootOverride"))], F4, "WxGlobal")
    glob2 = g.custom("return float4(Off, Det, Lod, Patch);", [("Off", g.mpc(mpc, "WxOff")), ("Det", g.mpc(mpc, "WxDetail")), ("Lod", g.mpc(mpc, "WxLodBias")),
                                                             ("Patch", g.mpc(mpc, "WxMossPatch"))], F4, "WxGlobal2")

    matte = class_numbers("matte")
    inputs = [("C", base), ("R", rough), ("Mt", metal), ("NW", normal), ("M", mask, "RGBA"), ("LP", lp), ("WP", wp), ("WR", wr), ("NL", nl), ("VN", vn),
              ("XW", axis(1, 0, 0)), ("YW", axis(0, 1, 0)), ("ZW", axis(0, 0, 1)), ("Cam", cam), ("Depth", depth), ("TanFov", tan_fov), ("ViewSize", view_size),
              ("Inst", inst), ("Asset", asset), ("Water", in_water)]
    for i in range(4):
        inputs.append((f"Soot{i}", g.vector(f"WxSoot{i}", (0, 0, 0, 0)), "RGBA"))
    for name, fields in PACK:
        default = tuple(float(matte[f]) for f in fields)
        if name == "WxK7":
            default = default[:3] + (0.0,)           # an instance that sets nothing is not weathered
        inputs.append((name[2:], g.vector(name, default), "RGBA"))
    for name, field in COLOURS:
        inputs.append((name[2:], g.vector(name, tuple(matte[field]) + (1.0,)), "RGBA"))
    glob3 = g.custom("return float4(Vary, Near, Inst, 0.0);", [("Vary", g.mpc(mpc, "WxStreakVary")), ("Near", g.mpc(mpc, "WxNearBreak")),
                                                                ("Inst", g.mpc(mpc, "WxInstGain"))], F4, "WxGlobal3")
    inputs += [("Glob", glob), ("Glob2", glob2), ("Glob3", glob3), ("North", g.mpc(mpc, "WxNorth")), ("GainA", g.mpc(mpc, "WxGainA")), ("GainB", g.mpc(mpc, "WxGainB")),
               ("TexMacro", g.tex_object("WxMacro", tex["wx_macro"], S.SAMPLERTYPE_LINEAR_COLOR)),
               ("TexMid", g.tex_object("WxMid", tex["wx_mid"], S.SAMPLERTYPE_LINEAR_COLOR)),
               ("TexFine", g.tex_object("WxFine", tex["wx_fine"], S.SAMPLERTYPE_LINEAR_COLOR)),
               ("TexStrip", g.tex_object("WxStrip", tex["wx_strip"], S.SAMPLERTYPE_LINEAR_COLOR)),
               ("TexMoss", g.tex_object("WxMoss", tex["wx_moss"], S.SAMPLERTYPE_COLOR)),
               ("TexRust", g.tex_object("WxRust", tex["wx_rust"], S.SAMPLERTYPE_COLOR))]
    c = g.custom(_defines() + CODE + _undefs(), inputs, F3, "Weathering",
                 outputs=[("ORough", F1), ("OMetal", F1), ("ONormal", F3), ("OSky", F1), ("OWet", F1)])
    g.fn_output("BaseColor", c, "return", 0)
    g.fn_output("Roughness", c, "ORough", 1)
    g.fn_output("Metallic", c, "OMetal", 2)
    g.fn_output("Normal", c, "ONormal", 3)
    g.fn_output("Sky", c, "OSky", 4)
    g.fn_output("Wet", c, "OWet", 5)
    return g.finish()


def call(g, function, base, rough, metal, normal):
    """Calls the weathering function in graph g. Each of the four is a node or (node, pin)."""
    return g.call(function, {"BaseColor": base, "Roughness": rough, "Metallic": metal, "Normal": normal})
