"""Builds every material the game uses under /Game/Generated/Materials. Rerunnable, headless.

  MPC_Season            the one parameter collection the season value is published through
  MF_SeasonSurface_*    shared function: snow on upward faces (every opaque master material)
  MF_SeasonFoliage_*    shared function: leaf tint, blossom, leaf fall
                        (the suffix is the build time: see STAMP below)
  M_Terrain             the land (wb_ground.py): photographs in two scales, fields, margins, lanes, wear, banks
  M_Water               river and pond (wb_ground.py): a slow green-brown river, single layer water
  M_GroundCover         every instanced plant on the land (wb_ground.py)
  MI_Cloud              the volumetric cloud layer
  M_Asset, M_AssetNoSnow, M_Glass, M_Foliage, M_Emit    masters for imported assets (slot prefixes)
  M_Marker              plain boxes for map objects whose asset does not exist yet

Textures come from the world library on the build PC (C:\\ttd\\textures\\world, see art/2d/world/README.md).
Run: tools/buildpc/ue-editor-python.sh game/Tools/Editor/build_materials.py
"""
import json
import math
import os
import sys
import time

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import (ASSET_TOOLS, EAL, F1, F2, F3, GEN, MAT, MEL, MP, TEX, TEXTURE_DIR, Graph, get_or_create,  # noqa: E402
                         import_texture, load, log, make_instance, struct)
import wb_ground  # noqa: E402
import wb_hlsl  # noqa: E402

S = unreal.MaterialSamplerType
WORLD = os.path.join(TEXTURE_DIR, "world")
# The shared functions get a new asset name on every build. Rebuilding a material function in
# place (deleting its nodes and adding new ones) leaves stale nodes behind that the materials
# then call: "Custom material SeasonSurface missing input 1". Deleting the old asset first is
# not reliable either (headless delete fails; the file may be held open by a running game).
# A fresh name always works; old ones are removed by Tools/Pc/build-materials.ps1 when it can.
STAMP = time.strftime("%m%d_%H%M%S")

def world_index():
    path = os.path.join(WORLD, "index.json")
    if not os.path.exists(path):
        raise RuntimeError(f"no world texture library at {WORLD}: run art/tools/world_build.sh")
    return {e["name"]: e for e in json.load(open(path))["textures"]}


def build_mpc():
    mpc, _ = get_or_create("MPC_Season", MAT, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars = {"Season": 0.0, "Snow": 0.0, "Leaf": 1.0, "Blossom": 0.0, "Flowers": 1.0, "GrassDry": 0.0, "CropGrowth": 1.0,
               "CropRipe": 0.0, "Stubble": 0.0, "RapeBloom": 1.0, "WindTime": 0.0, "WindStrength": 1.0,
               "GroundPx": 0.0001}      # ground: metres per pixel per metre of distance (AWbGroundCover writes it)
    vectors = {"FoliageTint": (1, 1, 1, 1), "FoliageTint2": (1, 1, 1, 1), "GrassTint": (1, 1, 1, 1), "WindDir": (1, 0, 0, 0), "SunDir": (0, 0, 1, 0)}
    mpc.set_editor_property("scalar_parameters", [struct(unreal.CollectionScalarParameter, parameter_name=k, default_value=v) for k, v in scalars.items()])
    mpc.set_editor_property("vector_parameters", [struct(unreal.CollectionVectorParameter, parameter_name=k, default_value=unreal.LinearColor(*v)) for k, v in vectors.items()])
    EAL.save_loaded_asset(mpc)
    log("MPC_Season")
    return mpc


def build_season_functions(mpc):
    g = Graph(MAT, f"MF_SeasonSurface_{STAMP}", function=True)
    base = g.fn_input("BaseColor", "vec3", (0.5, 0.5, 0.5), 0)
    rough = g.fn_input("Roughness", "scalar", (0.8,), 1)
    normal = g.fn_input("Normal", "vec3", (0, 0, 1), 2)
    smooth = g.fn_input("SmoothNormal", "vec3", (0, 0, 1), 3)
    scale = g.fn_input("SnowScale", "scalar", (1.0,), 4)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    snow = g.mpc(mpc, "Snow")
    c = g.custom(wb_hlsl.SEASON_SURFACE, [("Base", base), ("Rough", rough), ("N", normal), ("SN", smooth), ("WP", wp), ("Scale", scale), ("Snow", snow)],
                 F3, "SeasonSurface", outputs=[("ORough", F1), ("ONormal", F3), ("OSnow", F1)])
    g.fn_output("BaseColor", c, "return", 0)
    g.fn_output("Roughness", c, "ORough", 1)
    g.fn_output("Normal", c, "ONormal", 2)
    g.fn_output("Snow", c, "OSnow", 3)
    surface = g.finish()

    g = Graph(MAT, f"MF_SeasonFoliage_{STAMP}", function=True)
    base = g.fn_input("BaseColor", "vec3", (0.2, 0.4, 0.1), 0)
    rnd = g.fn_input("Random", "scalar", (0.5,), 1)
    ever = g.fn_input("Evergreen", "scalar", (0.0,), 2)
    blossom_ok = g.fn_input("CanBlossom", "scalar", (0.0,), 3)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    c = g.custom(wb_hlsl.SEASON_FOLIAGE, [("Base", base), ("WP", wp), ("Rnd", rnd), ("Evergreen", ever), ("CanBlossom", blossom_ok),
                                          ("Tint1", g.mpc(mpc, "FoliageTint")), ("Tint2", g.mpc(mpc, "FoliageTint2")),
                                          ("Leaf", g.mpc(mpc, "Leaf")), ("Blossom", g.mpc(mpc, "Blossom"))],
                 F3, "SeasonFoliage", outputs=[("OMask", F1)])
    g.fn_output("BaseColor", c, "return", 0)
    g.fn_output("OpacityMask", c, "OMask", 1)
    foliage = g.finish()
    return surface, foliage


# ------------------------------------------------------------------------------------------
# The land, the water and what grows on the land: wb_ground.py (M_Terrain, M_Water, M_GroundCover)

# ------------------------------------------------------------------------------------------
# Imported assets

def asset_inputs(g):
    """The textures an imported glTF material brings: base colour, normal, ORM; vertex colour multiplies the base."""
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flat = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    # A default of the right kind (linear masks) for slots that bring no ORM; the importer then sets the scales.
    masks = unreal.load_asset(f"{TEX}/World/grass_flock_a/T_grass_flock_a_ORM")
    base = g.tex_param("BaseColor", white, S.SAMPLERTYPE_COLOR)
    normal = g.tex_param("Normal", flat, S.SAMPLERTYPE_NORMAL)
    orm = g.tex_param("ORM", masks, S.SAMPLERTYPE_MASKS)
    tint = g.vector("Tint", (1, 1, 1, 1))
    vc = g.node(unreal.MaterialExpressionVertexColor)
    use_vc = g.scalar("UseVertexColor", 1.0)
    rnd = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=0.5)
    shade = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=1, const_default_value=1.0)
    col = g.custom("return Tex * Tint * lerp(float3(1, 1, 1), VC, UseVC) * Shade;", [("Tex", base, "RGB"), ("Tint", tint), ("VC", vc), ("UseVC", use_vc), ("Shade", shade)], F3, "BaseColor")
    # Tangent normal to world: the season function works in world space.
    nscale = g.scalar("NormalStrength", 1.0)
    nts = g.custom("return normalize(float3(N.xy * S, N.z));", [("N", normal, "RGB"), ("S", nscale)], F3, "NormalScale")
    nws = g.node(unreal.MaterialExpressionTransform, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                 transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(nts, "", nws, "")
    rough = g.custom("return saturate(ORM.g * RS + RB);", [("ORM", orm, "RGB"), ("RS", g.scalar("RoughnessScale", 1.0)), ("RB", g.scalar("RoughnessBias", 0.0))], F1, "Roughness")
    metal = g.custom("return saturate(ORM.b * MS);", [("ORM", orm, "RGB"), ("MS", g.scalar("MetallicScale", 1.0))], F1, "Metallic")
    ao = g.custom("return lerp(1.0, ORM.r, A);", [("ORM", orm, "RGB"), ("A", g.scalar("OcclusionStrength", 1.0))], F1, "AO")
    return dict(col=col, nws=nws, rough=rough, metal=metal, ao=ao, vc=vc, rnd=rnd)


def build_asset(season_surface, name, snow):
    g = Graph(MAT, name, tangent_space_normal=False, used_with_instanced_static_meshes=True, used_with_nanite=True)
    i = asset_inputs(g)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    season = g.call(season_surface, {"BaseColor": i["col"], "Roughness": i["rough"], "Normal": i["nws"], "SmoothNormal": vn,
                                     "SnowScale": g.scalar("SnowScale", 1.0 if snow else 0.0)})
    g.out(season, "BaseColor", MP.MP_BASE_COLOR)
    g.out(season, "Roughness", MP.MP_ROUGHNESS)
    g.out(season, "Normal", MP.MP_NORMAL)
    # Snow is not metal.
    metal = g.custom("return M * (1.0 - Snow);", [("M", i["metal"]), ("Snow", season, "Snow")], F1, "MetalUnderSnow")
    g.out(metal, "", MP.MP_METALLIC)
    g.out(i["ao"], "", MP.MP_AMBIENT_OCCLUSION)
    return g.finish()


def build_glass():
    """Window glass seen from outside: a dark room behind a reflective pane. Opaque on purpose: no sorting, Nanite."""
    g = Graph(MAT, "M_Glass", used_with_instanced_static_meshes=True, used_with_nanite=True)
    i = asset_inputs(g)
    dark = g.custom("return lerp(C * 0.12, float3(0.015, 0.02, 0.028), 0.75);", [("C", i["col"])], F3, "DarkRoom")
    g.out(dark, "", MP.MP_BASE_COLOR)
    g.out(g.scalar("GlassRoughness", 0.06), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("GlassSpecular", 0.9), "", MP.MP_SPECULAR)
    g.out(g.const(0.0), "", MP.MP_METALLIC)
    return g.finish()


def build_emit():
    g = Graph(MAT, "M_Emit", used_with_instanced_static_meshes=True, used_with_nanite=True)
    i = asset_inputs(g)
    em = g.custom("return C * I;", [("C", i["col"]), ("I", g.scalar("Intensity", 6.0))], F3, "Emission")
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    g.out(g.custom("return C * 0.3;", [("C", i["col"])], F3, "Base"), "", MP.MP_BASE_COLOR)
    g.out(g.const(0.6), "", MP.MP_ROUGHNESS)
    return g.finish()


def build_foliage(mpc, season_surface, season_foliage):
    """Sculpted leafy masses: soft two-sided shading, season tint, leaves that fall in clumps, snow on evergreens."""
    g = Graph(MAT, "M_Foliage", tangent_space_normal=False, two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED,
              shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, used_with_instanced_static_meshes=True, used_with_nanite=True)
    g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
    i = asset_inputs(g)
    ever = g.scalar("Evergreen", 0.0)
    fol = g.call(season_foliage, {"BaseColor": i["col"], "Random": i["rnd"], "Evergreen": ever, "CanBlossom": g.scalar("CanBlossom", 0.0)})
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    # Snow sits on evergreens (broadleaf crowns are bare by then).
    season = g.call(season_surface, {"BaseColor": (fol, "BaseColor"), "Roughness": i["rough"], "Normal": i["nws"], "SmoothNormal": vn, "SnowScale": ever})
    g.out(season, "BaseColor", MP.MP_BASE_COLOR)
    g.out(season, "Roughness", MP.MP_ROUGHNESS)
    g.out(season, "Normal", MP.MP_NORMAL)
    g.out(fol, "OpacityMask", MP.MP_OPACITY_MASK)
    g.out(i["ao"], "", MP.MP_AMBIENT_OCCLUSION)
    # Light through the crown: the fuzzy, glowing edge of a model tree against the sun.
    sub = g.custom("return C * float3(1.15, 1.25, 0.55) * S * (1.0 - Snow);", [("C", fol, "BaseColor"), ("S", g.scalar("Translucency", 0.55)), ("Snow", season, "Snow")], F3, "Subsurface")
    g.out(sub, "", MP.MP_SUBSURFACE_COLOR)
    g.out(g.scalar("Specular", 0.18), "", MP.MP_SPECULAR)
    return g.finish()


def build_marker():
    g = Graph(MAT, "M_Marker", used_with_instanced_static_meshes=True, used_with_nanite=True)
    hue = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=0.5)
    col = g.custom("float3 a = float3(0.80, 0.74, 0.62), b = float3(0.70, 0.42, 0.30); return lerp(a, b, H) * C;", [("H", hue), ("C", g.vector("Color", (1, 1, 1, 1)))], F3, "MarkerColor")
    g.out(col, "", MP.MP_BASE_COLOR)
    g.out(g.const(0.85), "", MP.MP_ROUGHNESS)
    return g.finish()


def build_cloud():
    parent = unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud")
    if parent is None:
        log("cloud material: engine cloud material not found")
        return None
    log("cloud scalar parameters: " + ", ".join(str(n) for n in MEL.get_scalar_parameter_names(parent)))
    log("cloud vector parameters: " + ", ".join(str(n) for n in MEL.get_vector_parameter_names(parent)))
    log("cloud texture parameters: " + ", ".join(str(n) for n in MEL.get_texture_parameter_names(parent)))
    return make_instance(parent, MAT, "MI_Cloud")


def main():
    index = world_index()
    mpc = build_mpc()
    surface, foliage = build_season_functions(mpc)
    arrays, covers, means = wb_ground.build_terrain_arrays(index, WORLD)
    wb_ground.build_terrain(mpc, surface, arrays, covers, means, os.path.join(TEXTURE_DIR, "..", "weather", "overlays"))
    wb_ground.build_water(mpc, index, WORLD)
    build_asset(surface, "M_Asset", True)
    build_asset(surface, "M_AssetNoSnow", False)
    build_glass()
    build_emit()
    build_foliage(mpc, surface, foliage)
    build_marker()
    wb_ground.build_ground_cover(mpc, arrays, covers)
    build_cloud()
    log("BUILD_MATERIALS_OK")


if __name__ == "__main__":
    main()
