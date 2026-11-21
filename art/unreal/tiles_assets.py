"""Step 1a art for the tile game: materials, textures and meshes under /Game/Tiles (the notes of step 1a-assets).

  tools/buildpc/tiles-ue.sh art/unreal/tiles_assets.py [--masters] [--force] [id prefix ...]   (TILES_PROJECT: which project)

1. Masters in /Game/Tiles/Materials (built when missing, or again with --masters):
     M_TileAsset  every mesh slot: Tint x vertex colour, optionally x a texture normalised to its mean colour, in
                  metre UVs or projected in world space along the face's main axis; Roughness, Metallic.
     M_TileLand   the land (the game draws the mesh): grass in world space with a faint tone per 16 m tile, the
                  bank texture on steep faces, shore sand near sea level.
     M_TileWater  calm water: opaque, a slow ripple normal from the ripple height map, sky reflections.
2. Textures from art/2d/tiles (GPT image) as /Game/Tiles/Textures/T_<name>.
3. Shared instances /Game/Tiles/Materials/MI_<slot>: one per material slot name, its factors read from the glb (the
   palette of art/blender/tiles/common.py), the textured slots set up here (TEXTURED). Plus MI_Land, MI_Water and
   MI_StoneWall for the game's own meshes.
4. Every C:\\ttd\\export\\tiles\\<id>.glb as a Nanite static mesh /Game/Tiles/<Group>/SM_<id>, slots set to MI_<slot>.
   Incremental (Saved/tiles_import_state.json); --force imports all again. Writes the measured Unreal bounds to
   C:\\ttd\\export\\tiles\\_unreal.json.
"""
import json
import os
import struct as pystruct
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from ue_lib import EAL, MEL, PROJECT_DIR, Graph, get_or_create, import_file, import_texture, load, log  # noqa: E402

ROOT = "/Game/Tiles"
# Leaf colours (sRGB) set here over the glb palette: mid greens, clearly greener than the grass.
LEAF_TINT = {"fo_leaf": (0.30, 0.45, 0.19), "fo_leaf_oak": (0.31, 0.43, 0.18), "fo_leaf_lime": (0.37, 0.50, 0.19), "fo_leaf_birch": (0.45, 0.56, 0.24)}
MATS = f"{ROOT}/Materials"
TEXS = f"{ROOT}/Textures"
EXPORT = os.path.join(os.environ.get("TTD_EXPORT", r"C:\ttd\export"), "tiles")
ART = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))      # art/ next to this script's folder
TEX_SRC = os.path.join(ART, "2d", "tiles")
STATE = os.path.join(PROJECT_DIR, "Saved", "tiles_import_state.json")
REV = "6"           # bump when meshes or instances are built differently
GROUPS = [("fx_", "Fx"), ("track_", "Track"), ("bridge_", "Bridge"), ("tunnel_", "Bridge"), ("veh_", "Vehicles"), ("tree_", "Trees")]
# slot -> (texture, metres a repeat, world projected, amount)
TEXTURED = {"tk_ballast": ("tex_ballast", 2.0, True, 1.0),
            "st_stone": ("tex_stone", 4.0, False, 1.0), "st_stone_dark": ("tex_stone", 4.0, False, 0.7),
            "fo_leaf": ("tex_leaves", 4.0, True, 0.45), "fo_needle": ("tex_needles", 3.0, True, 0.6),
            "fo_leaf_oak": ("tex_leaves", 4.0, True, 0.45), "fo_leaf_lime": ("tex_leaves", 4.0, True, 0.45), "fo_leaf_birch": ("tex_leaves", 3.0, True, 0.45)}
# painted slots: other liveries as MI_<slot>__<livery> (sRGB colours; the default comes from the glb)
LIVERIES = {"eng_paint": {"black": (0.07, 0.07, 0.075), "maroon": (0.33, 0.10, 0.09), "blue": (0.15, 0.21, 0.33)},
            "coach_lower": {"teak": (0.50, 0.30, 0.16), "green": (0.17, 0.30, 0.21)},
            "coach_upper": {"teak": (0.53, 0.33, 0.18), "green": (0.84, 0.79, 0.66)},
            "wagon_paint": {"red": (0.45, 0.20, 0.14), "brown": (0.33, 0.25, 0.19)}}
# Step 1b (art helper, the notes of step 1b-assets): the station kit and the depot under /Game/Tiles/Station, the new
# vehicles' slots and liveries. Kept in this one block.
GROUPS[:0] = [("st_", "Station"), ("depot_", "Station")]
TEXTURED.update({"st_plat_body": ("tex_plat_pavior", 4.0, True, 1.0), "st_paving": ("tex_paving", 4.0, True, 0.7), "st_brick": ("tex_brick", 2.0, False, 1.0),
                 "st_brick_dark": ("tex_brick", 2.0, False, 0.8), "st_slate": ("tex_slate", 2.0, False, 1.0),
                 "dp_yard": ("tex_ballast", 2.0, True, 0.6), "st_hedge": ("tex_leaves", 2.0, True, 0.6)})
LIVERIES.update({"van_paint": {"grey": (0.50, 0.50, 0.48), "brown": (0.33, 0.25, 0.19)}})
MP = unreal.MaterialProperty
SS = unreal.MaterialSamplerType


def group_of(asset_id):
    for prefix, g in GROUPS:
        if asset_id.startswith(prefix):
            return g
    return "Misc"


def tex_stats():
    with open(os.path.join(TEX_SRC, "tex_stats.json"), encoding="utf-8") as f:
        return json.load(f)


# ------------------------------------------------------------------ masters

def world_uv(g, metres):
    """World position (cm) projected on the plane across the vertex normal's main axis, in repeats of `metres`."""
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    sc = g.scalar("TexMetres", metres) if isinstance(metres, float) else metres
    code = ("float3 a = abs(N); float2 uv = a.z >= max(a.x, a.y) ? P.xy : (a.x >= a.y ? float2(P.y, -P.z) : float2(P.x, -P.z));"
            " return uv / (M * 100.0);")
    return g.custom(code, [("P", wp), ("N", vn), ("M", sc)], output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2, description="WorldUV")


def build_asset_master():
    g = Graph(MATS, "M_TileAsset")
    m = g.mat
    vc = g.node(unreal.MaterialExpressionVertexColor)
    tint = g.vector("Tint", (0.5, 0.5, 0.5))
    amount = g.scalar("TexAmount", 0.0)
    inv = g.vector("TexInvMean", (1.0, 1.0, 1.0))
    metres = g.scalar("TexMetres", 2.0)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate)
    uvm = g.custom("return UV / M;", [("UV", uv0), ("M", metres)], output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2, description="MetreUV")
    uvw = world_uv(g, metres)
    sw = g.node(unreal.MaterialExpressionStaticSwitchParameter, parameter_name="WorldProjected", default_value=False)
    MEL.connect_material_expressions(uvw, "", sw, "True")
    MEL.connect_material_expressions(uvm, "", sw, "False")
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    tex = g.tex_param("Tex", white, SS.SAMPLERTYPE_COLOR, uv=sw)
    hue = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=0.0)
    code = ("float3 t = T.rgb * Inv.rgb; float h = H * IH;"
            " float3 shift = float3(1.0 + 0.22 * h, 1.0 + 0.10 * h, 1.0 - 0.30 * h) * (1.0 + 0.10 * IH * frac(H * 7.31));"
            " return Tint.rgb * V.rgb * lerp(float3(1, 1, 1), t, A) * shift;")
    base = g.custom(code, [("T", tex), ("Inv", inv), ("Tint", tint), ("V", vc), ("A", amount), ("H", hue), ("IH", g.scalar("InstanceHue", 0.0))], description="Base")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(g.scalar("Roughness", 0.8), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Metallic", 0.0), "", MP.MP_METALLIC)
    MEL.connect_material_property(g.scalar("Specular", 0.4), "", MP.MP_SPECULAR)
    m.set_editor_property("used_with_nanite", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m


def tex_sample_code():
    # one grass layer in two scales and two rotations so the 4 m repeat does not show
    return ("float2 a = P.xy / (M * 100.0); float2 b = float2(a.x * 0.809 - a.y * 0.588, a.x * 0.588 + a.y * 0.809) * 0.37;"
            " float3 t = 0.5 * (Texture2DSample(Tex, TexSampler, a).rgb + Texture2DSample(Tex, TexSampler, b).rgb);"
            " return t * Inv;")


def build_land_master(st):
    """The land. Drop-in for the game's M_WbLand: the vertex colour is the tint the game paints (grass, slope, shore,
    walls; alpha 0 on walls and edges) and Grid (0..1) draws the tile lines. The textures add the material's detail,
    normalised to their mean so the painted colour stays the average: grass in world space (two scales), the bank on
    steep faces, shore sand near sea level, the stone wall (projected along the face's main axis) where alpha is 0."""
    g = Graph(MATS, "M_TileLand")
    m = g.mat
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    layers = {}
    for key, tex_name, metres in (("Grass", "tex_grass", 4.0), ("Bank", "tex_bank", 4.0), ("Shore", "tex_shore", 3.0)):
        to = g.tex_object(f"{key}Tex", load(f"{TEXS}/T_{tex_name}"))
        inv = g.vector(f"{key}InvMean", tuple(1.0 / max(c, 1e-3) for c in st[tex_name]))
        s = g.custom(tex_sample_code(), [("P", wp), ("Tex", to), ("Inv", inv), ("M", g.scalar(f"{key}Metres", metres))], description=f"{key}Sample")
        layers[key] = s
    wall_to = g.tex_object("WallTex", load(f"{TEXS}/T_tex_stone"))
    wall_inv = g.vector("WallInvMean", tuple(1.0 / max(c, 1e-3) for c in st["tex_stone"]))
    wall = g.custom("float3 a = abs(N); float2 uv = a.z >= max(a.x, a.y) ? P.xy : (a.x >= a.y ? float2(P.y, -P.z) : float2(P.x, -P.z));"
                    " return Texture2DSample(Tex, TexSampler, uv / (M * 100.0)).rgb * Inv;",
                    [("P", wp), ("N", vn), ("Tex", wall_to), ("Inv", wall_inv), ("M", g.scalar("WallMetres", 4.0))], description="WallSample")
    code = ("float2 t = P.xy / TileCm; float2 c = floor(t);"
            " float alt = fmod(abs(c.x + c.y), 2.0);"
            " float steep = 1.0 - smoothstep(SteepLo, SteepHi, N.z);"
            " float slope = 1.0 - smoothstep(SlopeLo, SlopeHi, N.z);"
            " float3 g = lerp(1.0, G, Detail) * GrassTint.rgb;"
            " float3 b = lerp(1.0, B, Detail) * BankTint.rgb;"
            " float3 sl = lerp(g, lerp(g, b, BankAmount) * SlopeTint.rgb, slope);"
            " float3 d = lerp(sl, b, steep);"
            " float shore = 1.0 - smoothstep(ShoreLo, ShoreHi, P.z - SeaZ);"
            " d = lerp(d, lerp(1.0, S, Detail) * ShoreTint.rgb, shore);"
            " d *= 1.0 + (alt - 0.5) * 2.0 * TileTone;"
            " float3 w = VC.rgb * lerp(float3(1, 1, 1), Wt, Detail);"
            " float land = step(0.5, VA);"
            " float3 col = lerp(w, d, land);"
            " float2 f = frac(t); float2 e = min(f, 1.0 - f) * TileCm;"
            " float px = max(length(ddx(P.xy)), length(ddy(P.xy)));"
            " float gl = 1.0 - smoothstep(px * 0.6, px * 1.8, min(e.x, e.y));"
            " return lerp(col, col * 0.62, saturate(gl * Grid * land)) * Tint.rgb;")
    inputs = [("P", wp), ("N", vn), ("VC", vc), ("VA", vc, "A"), ("G", layers["Grass"]), ("B", layers["Bank"]), ("S", layers["Shore"]), ("Wt", wall),
              ("Detail", g.scalar("Detail", 1.5)), ("BankAmount", g.scalar("BankAmount", 0.3)),
              ("GrassTint", g.vector("GrassTint", (0.122, 0.198, 0.04))), ("BankTint", g.vector("BankTint", (0.13, 0.165, 0.052))),
              ("SlopeTint", g.vector("SlopeTint", (1.0, 0.96, 0.88))), ("ShoreTint", g.vector("ShoreTint", (0.42, 0.37, 0.27))),
              ("TileCm", g.scalar("TileCm", 1600.0)), ("TileTone", g.scalar("TileTone", 0.018)),
              ("SteepLo", g.scalar("SteepLo", 0.72)), ("SteepHi", g.scalar("SteepHi", 0.86)),
              ("SlopeLo", g.scalar("SlopeLo", 0.97)), ("SlopeHi", g.scalar("SlopeHi", 0.995)),
              ("SeaZ", g.scalar("SeaZ", 0.0)), ("ShoreLo", g.scalar("ShoreLo", 55.0)), ("ShoreHi", g.scalar("ShoreHi", 105.0)),
              ("Grid", g.scalar("Grid", 0.0)), ("Tint", g.vector("Tint", (1.0, 1.0, 1.0)))]
    base = g.custom(code, inputs, description="Land")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(g.scalar("Roughness", 0.93), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Specular", 0.3), "", MP.MP_SPECULAR)
    m.set_editor_property("used_with_nanite", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


def build_water_master():
    g = Graph(MATS, "M_TileWater")
    m = g.mat
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    t = g.node(unreal.MaterialExpressionTime)
    to = g.tex_object("RippleTex", load(f"{TEXS}/T_tex_water"))
    code = ("float2 a = P.xy / (M * 100.0) + float2(0.011, 0.004) * Tm; float2 b = P.xy / (M * 230.0) * float2(-1, 1) + float2(-0.003, 0.008) * Tm;"
            " float e = 1.0 / 512.0;"
            " float h0 = Texture2DSample(Tex, TexSampler, a).r + Texture2DSample(Tex, TexSampler, b).r;"
            " float hx = Texture2DSample(Tex, TexSampler, a + float2(e, 0)).r + Texture2DSample(Tex, TexSampler, b + float2(e, 0)).r;"
            " float hy = Texture2DSample(Tex, TexSampler, a + float2(0, e)).r + Texture2DSample(Tex, TexSampler, b + float2(0, e)).r;"
            " return normalize(float3((h0 - hx) * S, (h0 - hy) * S, 1.0));")
    n = g.custom(code, [("P", wp), ("Tm", t), ("Tex", to), ("M", g.scalar("RippleMetres", 8.0)), ("S", g.scalar("RippleStrength", 3.0))], description="Ripple")
    MEL.connect_material_property(n, "", MP.MP_NORMAL)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    wc = g.custom("return lerp(Shallow.rgb, Deep.rgb, smoothstep(0.0, 1.0, VC.r));",
                  [("Shallow", g.vector("Shallow", (0.13, 0.19, 0.195))), ("Deep", g.vector("Deep", (0.07, 0.12, 0.14))), ("VC", vc)], description="WaterTint")
    MEL.connect_material_property(wc, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(g.scalar("Roughness", 0.045), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Specular", 0.5), "", MP.MP_SPECULAR)
    m.set_editor_property("used_with_nanite", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


def build_steam_master():
    """Steam puffs: masked with temporal dither (soft under TSR, lit by the scene, no sorting), opacity from
    per-instance custom data 0 (the game fades each puff), thinner towards the silhouette."""
    g = Graph(MATS, "M_TileSteam")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", False)
    a = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=1.0)
    cam = g.node(unreal.MaterialExpressionCameraVectorWS)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    soft = g.custom("return saturate(A) * saturate(pow(saturate(dot(normalize(N), normalize(V))), Edge) * 1.25);",
                    [("A", a), ("N", vn), ("V", cam), ("Edge", g.scalar("EdgeSoftness", 0.8))],
                    output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="Alpha")
    fn = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
    if fn is not None:
        dither = g.node(unreal.MaterialExpressionMaterialFunctionCall)
        dither.set_material_function(fn)
        ok = any(MEL.connect_material_expressions(soft, "", dither, name) for name in ("Alpha Threshold", "AlphaThreshold", "Alpha"))
        log(f"steam dither linked: {ok}")
        MEL.connect_material_property(dither, "", MP.MP_OPACITY_MASK)
    else:
        MEL.connect_material_property(soft, "", MP.MP_OPACITY_MASK)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    base = g.custom("return Tint.rgb * V.rgb;", [("Tint", g.vector("Tint", (0.7, 0.7, 0.72))), ("V", vc)], description="Base")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(g.scalar("Roughness", 1.0), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Specular", 0.1), "", MP.MP_SPECULAR)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


def build_steam_sprite():
    """The Niagara steam's sprite: soft round puff, lit translucent (volumetric, cheap), colour and fade from the particle."""
    g = Graph(MATS, "M_TileSteamSprite")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    m.set_editor_property("used_with_niagara_sprites", True)
    pc = g.node(unreal.MaterialExpressionParticleColor)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    op = g.custom("float r = length(UV - 0.5) * 2.0; float soft = pow(saturate(1.0 - r), 1.6);"
                  " float lump = 0.85 + 0.15 * sin(UV.x * 17.0) * sin(UV.y * 13.0); return saturate(A * soft * lump * Strength);",
                  [("UV", uv), ("A", pc, "A"), ("Strength", g.scalar("Strength", 1.0))], output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="Opacity")
    MEL.connect_material_property(op, "", MP.MP_OPACITY)
    base = g.custom("return C.rgb * Tint.rgb;", [("C", pc), ("Tint", g.vector("Tint", (0.78, 0.78, 0.8)))], description="Base")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


def build_cloud_shadow():
    """Drifting cloud shadows as the sun's light function: soft patches a few tiles across, moving with the wind.
    Cheap and the same on every preset; the game sets Scale, Coverage, Strength and Wind on a dynamic instance."""
    g = Graph(MATS, "M_TileCloudShadow")
    m = g.mat
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    t = g.node(unreal.MaterialExpressionTime)
    code = ("float2 p = P.xy / (Scale * 100.0) + Wind.xy * Tm * 0.01;"
            " float n = 0.0, a = 0.55, f = 1.0;"
            " [unroll] for (int i = 0; i < 4; ++i) {"
            "   float2 q = p * f; float2 c = floor(q); float2 u = frac(q); u = u * u * (3.0 - 2.0 * u);"
            "   float h00 = frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453);"
            "   float h10 = frac(sin(dot(c + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);"
            "   float h01 = frac(sin(dot(c + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);"
            "   float h11 = frac(sin(dot(c + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);"
            "   n += a * lerp(lerp(h00, h10, u.x), lerp(h01, h11, u.x), u.y); a *= 0.5; f *= 2.03; }"
            " float cloud = smoothstep(1.0 - Coverage - Softness, 1.0 - Coverage + Softness, n);"
            " return 1.0 - Strength * cloud;")
    c = g.custom(code, [("P", wp), ("Tm", t), ("Scale", g.scalar("Scale", 220.0)), ("Wind", g.vector("Wind", (1.0, 0.4, 0.0))),
                        ("Coverage", g.scalar("Coverage", 0.38)), ("Softness", g.scalar("Softness", 0.12)), ("Strength", g.scalar("Strength", 0.45))],
                 output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="CloudShadow")
    MEL.connect_material_property(c, "", MP.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


def set_params(mi, scalars=None, vectors=None, textures=None, switches=None):
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (vectors or {}).items():
        c = tuple(v) + (1.0,) * (4 - len(v))
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*c))
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in (switches or {}).items():
        MEL.set_material_instance_static_switch_parameter_value(mi, k, bool(v))
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)


def instance(name, parent):
    mi, _ = get_or_create(name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    EAL.save_loaded_asset(mi)       # always saved: an unsaved MI_Land left the tunnel mouth's grass on the default chequer
    return mi


def slot_instance(slot, factors, st):
    """MI_<slot> from the glb's factors (and the slot's texture when it has one)."""
    if slot.startswith("fx_steam"):
        mi = instance(f"MI_{slot}", load(f"{MATS}/M_TileSteam"))
        tint = factors.get("tint", [0.7, 0.7, 0.72, 1])
        set_params(mi, {}, {"Tint": tint[:3]})
        return mi
    parent = load(f"{MATS}/M_TileAsset")
    mi = instance(f"MI_{slot}", parent)
    tint = factors.get("tint", [0.5, 0.5, 0.5, 1])
    if slot in LEAF_TINT:                            # greener than the glb palette, so trees stand out from the grass
        tint = list(lin(LEAF_TINT[slot])) + [1]
    scalars = {"Roughness": factors.get("rough", 0.8), "Metallic": factors.get("metal", 0.0)}
    vectors = {"Tint": tint[:3]}
    textures, switches = {}, {"WorldProjected": False}
    if slot in TEXTURED:
        tex_name, metres, world, amount = TEXTURED[slot]
        textures["Tex"] = load(f"{TEXS}/T_{tex_name}")
        vectors["TexInvMean"] = tuple(1.0 / max(c, 1e-3) for c in st[tex_name])
        scalars.update({"TexMetres": metres, "TexAmount": amount})
        switches["WorldProjected"] = world
    if slot.startswith("fo_leaf") or slot.startswith("fo_needle"):
        scalars["InstanceHue"] = 1.0
    set_params(mi, scalars, vectors, textures, switches)
    return mi


def lin(c):
    return tuple(x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c)


def livery_instances(slot, factors, st):
    for name, col in LIVERIES.get(slot, {}).items():
        mi = instance(f"MI_{slot}__{name}", load(f"{MATS}/M_TileAsset"))
        set_params(mi, {"Roughness": factors.get("rough", 0.5), "Metallic": factors.get("metal", 0.0)}, {"Tint": lin(col)})


def read_glb_factors(path):
    with open(path, "rb") as f:
        f.read(12)
        n, _ = pystruct.unpack("<II", f.read(8))
        doc = json.loads(f.read(n).decode("utf-8"))
    out = {}
    for m in doc.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        out[m.get("name", "")] = {"tint": pbr.get("baseColorFactor", [1, 1, 1, 1]), "rough": pbr.get("roughnessFactor", 1.0), "metal": pbr.get("metallicFactor", 1.0)}
    return out


# ------------------------------------------------------------------ meshes

def import_mesh(asset_id, glb):
    group = group_of(asset_id)
    tmp = f"{ROOT}/_import/{asset_id}"
    if EAL.does_directory_exist(tmp):
        EAL.delete_directory(tmp)
    assets = import_file(glb, tmp)
    meshes = [a for a in assets if isinstance(a, unreal.StaticMesh)]
    if not meshes:
        log(f"TILES_IMPORT_FAIL {asset_id}: no static mesh in {glb}")
        return None
    mesh = max(meshes, key=lambda x: x.get_num_triangles(0))
    dest = f"{ROOT}/{group}/SM_{asset_id}"
    if EAL.does_asset_exist(dest):
        EAL.delete_asset(dest)
    EAL.rename_asset(mesh.get_path_name().split(".")[0], dest)
    mesh = unreal.load_asset(dest)
    settings = mesh.get_editor_property("nanite_settings")
    want_nanite = not asset_id.startswith("fx_")      # the steam puff is masked and fades: plain instancing
    if settings.get_editor_property("enabled") != want_nanite:
        settings.set_editor_property("enabled", want_nanite)
        mesh.set_editor_property("nanite_settings", settings)
    if asset_id.startswith("tree_"):
        # leaf masses keep their coverage as Nanite simplifies them far away
        settings = mesh.get_editor_property("nanite_settings")
        settings.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
        mesh.set_editor_property("nanite_settings", settings)
        # the hand-made lower levels as LOD1 and LOD2 (used where Nanite is off: the fallback and ray tracing)
        for lod in (1, 2):
            lod_glb = glb[:-4] + f"_lod{lod}.glb"
            if not os.path.exists(lod_glb):
                continue
            ltmp = f"{tmp}_lod{lod}"
            got = [a for a in import_file(lod_glb, ltmp) if isinstance(a, unreal.StaticMesh)]
            if got:
                unreal.EditorStaticMeshLibrary.set_lod_from_static_mesh(mesh, lod, got[0], 0, True)
            EAL.delete_directory(ltmp)
    EAL.delete_directory(tmp)
    return mesh


def main(args):
    force = "--force" in args
    prefixes = [a for a in args if not a.startswith("--")]
    st = tex_stats()
    for d in (ROOT, MATS, TEXS):
        if not EAL.does_directory_exist(d):
            EAL.make_directory(d)
    for name in os.listdir(TEX_SRC):
        p = os.path.join(TEX_SRC, name, name + ".png")
        if name.startswith("tex_") and os.path.exists(p):
            import_texture(p, TEXS, f"T_{name}", "gray" if name == "tex_water" else "color")
    masters = "--masters" in args
    if masters or not EAL.does_asset_exist(f"{MATS}/M_TileAsset"):
        build_asset_master()
        log("built M_TileAsset")
    if masters or not EAL.does_asset_exist(f"{MATS}/M_TileLand"):
        build_land_master(st)
        log("built M_TileLand")
    if masters or not EAL.does_asset_exist(f"{MATS}/M_TileWater"):
        build_water_master()
        log("built M_TileWater")
    land = instance("MI_Land", load(f"{MATS}/M_TileLand"))
    set_params(land, {}, {"Tint": (1.0, 1.0, 1.0)})
    if masters or not EAL.does_asset_exist(f"{MATS}/M_TileSteamSprite"):
        build_steam_sprite()
        log("built M_TileSteamSprite")
    if masters or not EAL.does_asset_exist(f"{MATS}/M_TileCloudShadow"):
        build_cloud_shadow()
        log("built M_TileCloudShadow")
    if masters or not EAL.does_asset_exist(f"{MATS}/M_TileSteam"):
        build_steam_master()
        log("built M_TileSteam")
    instance("MI_Water", load(f"{MATS}/M_TileWater"))
    wall = instance("MI_StoneWall", load(f"{MATS}/M_TileAsset"))
    set_params(wall, {"Roughness": 0.9, "TexMetres": 4.0, "TexAmount": 1.0}, {"Tint": (0.47, 0.42, 0.34), "TexInvMean": tuple(1.0 / c for c in st["tex_stone"])},
               {"Tex": load(f"{TEXS}/T_tex_stone")}, {"WorldProjected": True})

    state = {}
    if os.path.exists(STATE) and not force:
        with open(STATE, encoding="utf-8") as f:
            state = json.load(f)
    measured = {}
    um = os.path.join(EXPORT, "_unreal.json")
    if os.path.exists(um):
        with open(um, encoding="utf-8") as f:
            measured = json.load(f)
    done_slots = set()
    count = 0
    for fn in sorted(os.listdir(EXPORT)):
        if not fn.endswith(".glb"):
            continue
        asset_id = fn[:-4]
        if "_lod" in asset_id:          # imported as LODs of their base mesh
            continue
        if prefixes and not any(asset_id.startswith(p) for p in prefixes):
            continue
        glb = os.path.join(EXPORT, fn)
        stt = os.stat(glb)
        sig = [REV, int(stt.st_mtime), stt.st_size]
        for lod in (1, 2):
            lp = glb[:-4] + f"_lod{lod}.glb"
            if os.path.exists(lp):
                sig.append(int(os.stat(lp).st_mtime))
        dest = f"{ROOT}/{group_of(asset_id)}/SM_{asset_id}"
        if state.get(asset_id) == sig and EAL.does_asset_exist(dest):
            continue
        mesh = import_mesh(asset_id, glb)
        if mesh is None:
            continue
        factors = read_glb_factors(glb)
        slots = mesh.get_editor_property("static_materials")
        names = []
        for i, s in enumerate(slots):
            name = str(s.get_editor_property("material_slot_name"))
            names.append(name)
            if name == "land":                       # the tile's own grass: the land material, so it matches the land mesh
                mesh.set_material(i, load(f"{MATS}/MI_Land"))
                continue
            if name not in done_slots:
                slot_instance(name, factors.get(name, {}), st)
                livery_instances(name, factors.get(name, {}), st)
                done_slots.add(name)
            mesh.set_material(i, load(f"{MATS}/MI_{name}"))
        EAL.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        measured[asset_id] = {"path": dest, "slots": names, "tris": mesh.get_num_triangles(0),
                              "min_cm": [round(b.min.x, 1), round(b.min.y, 1), round(b.min.z, 1)], "max_cm": [round(b.max.x, 1), round(b.max.y, 1), round(b.max.z, 1)],
                              "nanite": bool(mesh.get_editor_property("nanite_settings").get_editor_property("enabled"))}
        state[asset_id] = sig
        count += 1
        log(f"TILES_IMPORTED {asset_id} -> {dest} bounds {measured[asset_id]['min_cm']} {measured[asset_id]['max_cm']}")
    # instances for slots whose meshes were not imported this time are refreshed too (palette changes)
    os.makedirs(os.path.dirname(STATE), exist_ok=True)
    with open(STATE, "w", encoding="utf-8") as f:
        json.dump(state, f, indent=1)
    with open(um, "w", encoding="utf-8") as f:
        json.dump(measured, f, indent=1)
    log(f"TILES_IMPORT_OK {count} meshes")


main(sys.argv[1:])
