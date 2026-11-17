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
  MPC_Weather, MF_Weathering_*   the weathering layer of the opaque and glass masters (wb_weather.py)
  M_Marker              plain boxes for map objects whose asset does not exist yet
  M_Life                people, animals and birds that move: vertex animation textures per instance (wb_life.py)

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
import wb_life  # noqa: E402
import wb_weather  # noqa: E402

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
    flat = wb_weather.flat_normal()       # not the engine's DefaultNormal: that one is a relief
    # The default for slots that bring no ORM is white: occlusion 1, and roughness and metallic are then exactly the
    # glTF factors the importer sets as scales (flat-coloured rolling stock: brass is metal, paint is not).
    masks = wb_weather.white_mask()
    # The slot's texture set is read through a UV scale: 1 for an asset's own textures; for a flat-coloured slot whose
    # sidecar names a shared tiling surface (rolling stock: "surfaces", UVs in metres) it is 1 / the size the texture covers.
    # (Plain graph nodes, not a custom node: the renderer then knows the UV derivatives exactly.)
    scale = g.node(unreal.MaterialExpressionAppendVector)
    g.link(g.scalar("UVScaleU", 1.0), "", scale, "A")
    g.link(g.scalar("UVScaleV", 1.0), "", scale, "B")
    uv = g.node(unreal.MaterialExpressionMultiply)
    g.link(g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0), "", uv, "A")
    g.link(scale, "", uv, "B")
    base = g.tex_param("BaseColor", white, S.SAMPLERTYPE_COLOR, uv=uv)
    normal = g.tex_param("Normal", flat, S.SAMPLERTYPE_NORMAL, uv=uv)
    orm = g.tex_param("ORM", masks, S.SAMPLERTYPE_MASKS, uv=uv)
    tint = g.vector("Tint", (1, 1, 1, 1))
    vc = g.node(unreal.MaterialExpressionVertexColor)
    use_vc = g.scalar("UseVertexColor", 1.0)
    rnd = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=0.5)
    shade = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=1, const_default_value=1.0)
    # Paint schemes per instance (colour; docs/art/town-colour.md section 3): a vertex alpha that carries a paint code
    # repaints that surface in the instance's scheme of the recipe's "paint" table. PaintEra -1 (the default; the importer
    # sets the sidecar's paint.era) skips it, so assets without codes are untouched.
    wx_mpc = load(f"{MAT}/MPC_Weather") or wb_weather.build_mpc()
    paint_vc = g.custom(wb_weather.paint_hlsl(), [("VC", vc), ("VA", vc, "A"), ("Rnd", rnd), ("PaintEra", g.scalar("PaintEra", -1.0)),
                                                  ("Year", g.mpc(wx_mpc, "WxYear")), ("Dbg", g.mpc(wx_mpc, "WxPaintDebug"))], F3, "PaintVC")
    # SurfaceMean > 0: the base colour texture is a shared surface (worn enamel, timber, coal) and only modulates the
    # slot's own colour: its brightness relative to its mean, at strength SurfaceGain.
    col = g.custom("float3 T = Tex;\n"
                   "if (Mean > 0.0) { float L = dot(Tex, float3(0.2126, 0.7152, 0.0722)) / max(Mean, 0.004); T = lerp(1.0, clamp(L, 0.35, 2.2), Gain); }\n"
                   "return T * Tint * lerp(float3(1, 1, 1), VC, UseVC) * Shade;",
                   [("Tex", base, "RGB"), ("Tint", tint), ("VC", paint_vc), ("UseVC", use_vc), ("Shade", shade),
                    ("Mean", g.scalar("SurfaceMean", 0.0)), ("Gain", g.scalar("SurfaceGain", 1.0))], F3, "BaseColor")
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



# ------------------------------------------------------------------------------------------
# see (the cutaway): a building that hides the streets near the pointer is cut down to its ground floor
# (game/Source/Waybill/Private/WbCutaway.cpp). Its instances move to a layer drawn with these *Cut masters: the same
# surface, two-sided, with everything above a horizontal plane clipped away. Per-instance custom float 12 is that plane's
# world height in centimetres (unset: 1e9, nothing is cut). The wall faces just under the plane read as the wall's top
# (a light coping band); the inside faces seen through the opening are a dim interior.

CUT_INDEX = 12


def cut_nodes(g):
    cut = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=CUT_INDEX, const_default_value=1.0e9)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    mask = g.custom("return WP.z <= Cut ? 1.0 : 0.0;", [("WP", wp), ("Cut", cut)], F1, "CutMask")
    return cut, wp, mask


def cut_colour(g, base, base_pin, cut, wp):
    sign = g.node(unreal.MaterialExpressionTwoSidedSign)
    return g.custom("if (Cut > 1.0e8) return Base;\n"
                    "if (Sign < 0.0) return Inside;\n"
                    "return Cut - WP.z < Band ? Coping : Base;",
                    [("Base", base, base_pin), ("Cut", cut), ("WP", wp), ("Sign", sign),
                     ("Inside", g.vector("CutInside", (0.075, 0.07, 0.066))), ("Coping", g.vector("CutCoping", (0.46, 0.44, 0.41))),
                     ("Band", g.scalar("CutBand", 22.0))], F3, "CutColour")


def cut_props():
    return {"blend_mode": unreal.BlendMode.BLEND_MASKED, "two_sided": True}


def build_asset(season_surface, weathering, name, snow, bend=False, fade=False, cut=False, car=False):
    """Opaque surfaces: asset -> vertex-colour tint -> weathering -> snow (only where the sky can reach).
    bend: track parts, curved along the centre line in the vertex shader from per-instance custom data 2..6 (the
    railway's bend, rail_materials.py). The weathering reads the position before the bend, so a curved panel is
    weathered as the straight one its mask was baked on.
    car: rolling stock bent along the track under it (car_materials.py); with fade, also cut off at a depot's door."""
    extra = {"blend_mode": unreal.BlendMode.BLEND_MASKED} if fade else cut_props() if cut else {}
    g = Graph(MAT, name, tangent_space_normal=False, used_with_instanced_static_meshes=True, used_with_nanite=True, **extra)
    i = asset_inputs(g)
    if cut:
        g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
        cut_at, cut_wp, cut_mask = cut_nodes(g)
        g.out(cut_mask, "", MP.MP_OPACITY_MASK)
    if fade:
        # rail (depot doors): a vehicle passing a depot's door dissolves into it (or out of it). Per-instance custom float
        # 12 (after the weathering's twelve) is how much of it is there, 1 whole; a screen-space dither makes the cut-out.
        g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
        if car:   # trains (night 5): the vehicle drives in behind the doors, cut off inside the shed (car_materials.door_mask)
            import car_materials
            g.out(car_materials.door_mask(g), "", MP.MP_OPACITY_MASK)
        else:
            there = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=12, const_default_value=1.0)
            # Interleaved gradient noise moved every frame, so the temporal upscaler resolves the cut-out into a smooth fade
            # (a fixed pattern stays a speckle).
            mask = g.custom("float2 p = floor(Parameters.SvPosition.xy) + float(View.StateFrameIndexMod8) * float2(5.588238, 5.588238);\n"
                            "float n = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));\n"
                            "return F >= 0.999 ? 1.0 : (F > n ? 1.0 : 0.0);",
                            [("F", there)], F1, "DoorDither")
            g.out(mask, "", MP.MP_OPACITY_MASK)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    normal = i["nws"]
    if car:
        import car_materials
        wpo, theta, xw, yw = car_materials.car_bend_nodes(g)
        g.out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
        normal = car_materials.bend_normal(g, i["nws"], theta, xw, yw)
        vn = car_materials.bend_normal(g, vn, theta, xw, yw)
    if bend:
        import rail_materials
        try:
            g.mat.set_editor_property("max_world_position_offset_displacement", 120.0)
        except Exception as e:  # the property name differs between engine versions
            log(f"max_world_position_offset_displacement not set: {e}")
        wpo, theta, xw, yw = rail_materials.bend_nodes(g)
        g.out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
        normal = g.custom(rail_materials.BEND_NORMAL, [("N", i["nws"]), ("Theta", theta), ("Xw", xw), ("Yw", yw)], F3, "BendNormal")
    w = wb_weather.call(g, weathering, i["col"], i["rough"], i["metal"], normal)
    # Snow does not lie under canopies, eaves and arches: the mask's sky channel says where it can fall.
    snow_scale = g.custom("return S * smoothstep(0.12, 0.5, Sky);", [("S", g.scalar("SnowScale", 1.0 if snow else 0.0)), ("Sky", w, "Sky")], F1, "SnowUnderSky")
    season = g.call(season_surface, {"BaseColor": (w, "BaseColor"), "Roughness": (w, "Roughness"), "Normal": (w, "Normal"), "SmoothNormal": vn,
                                     "SnowScale": snow_scale})
    if cut:
        g.out(cut_colour(g, season, "BaseColor", cut_at, cut_wp), "", MP.MP_BASE_COLOR)
    else:
        g.out(season, "BaseColor", MP.MP_BASE_COLOR)
    g.out(season, "Roughness", MP.MP_ROUGHNESS)
    g.out(season, "Normal", MP.MP_NORMAL)
    # Snow is not metal.
    metal = g.custom("return M * (1.0 - Snow);", [("M", w, "Metallic"), ("Snow", season, "Snow")], F1, "MetalUnderSnow")
    g.out(metal, "", MP.MP_METALLIC)
    g.out(i["ao"], "", MP.MP_AMBIENT_OCCLUSION)
    return g.finish()


def build_glass(weathering, cut=False, car=False, fade=False):
    """Window glass seen from outside: a dark room behind a pane that mirrors the sky. Opaque on purpose: no sorting,
    Nanite. The pane is old glass: never quite flat (the weathering's detail layer bends the reflection a little), with a
    dust film in the corners and along the bottom that softens the reflection without hiding the dark behind it."""
    g = Graph(MAT, "M_GlassCut" if cut else ("M_GlassFade" if fade else "M_GlassCar") if car else "M_Glass", tangent_space_normal=False,
              used_with_instanced_static_meshes=True, used_with_nanite=True,
              **(cut_props() if cut else {"blend_mode": unreal.BlendMode.BLEND_MASKED} if fade else {}))
    i = asset_inputs(g)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    if car:   # trains (night 5): rolling stock bent along the track (car_materials.py)
        import car_materials
        if fade:   # the depot doors' layer
            g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
            g.out(car_materials.door_mask(g), "", MP.MP_OPACITY_MASK)
        wpo, theta, xw, yw = car_materials.car_bend_nodes(g)
        g.out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
        vn = car_materials.bend_normal(g, vn, theta, xw, yw)
    # Darkness: how much of the pane is the dark room behind it (a window), against the glass's own colour (a lens).
    dark = g.custom("return lerp(C * lerp(0.25, 0.12, D), float3(0.015, 0.02, 0.028), D);", [("C", i["col"]), ("D", g.scalar("Darkness", 0.75))], F3, "DarkRoom")
    w = wb_weather.call(g, weathering, dark, g.scalar("GlassRoughness", 0.06), g.const(0.0), vn)
    if cut:
        g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
        cut_at, cut_wp, cut_mask = cut_nodes(g)
        g.out(cut_mask, "", MP.MP_OPACITY_MASK)
        g.out(cut_colour(g, w, "BaseColor", cut_at, cut_wp), "", MP.MP_BASE_COLOR)
    else:
        g.out(w, "BaseColor", MP.MP_BASE_COLOR)
    g.out(w, "Roughness", MP.MP_ROUGHNESS)
    g.out(w, "Normal", MP.MP_NORMAL)
    g.out(g.scalar("GlassSpecular", 0.9), "", MP.MP_SPECULAR)
    g.out(g.const(0.0), "", MP.MP_METALLIC)
    # Signal and lamp lenses are glass with a light behind: the slot's own colour, lit.
    glow = g.custom("return C * G;", [("C", i["col"]), ("G", g.scalar("Glow", 0.0))], F3, "Glow")
    g.out(glow, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_emit(cut=False, car=False, fade=False):
    """Lit lamps, windows and fireboxes. The exposure is fixed for daylight, so a flame has to be far brighter than the
    sunlit wall beside it to read as lit: the intensity is in multiples of a sunlit white surface."""
    g = Graph(MAT, "M_EmitCut" if cut else ("M_EmitFade" if fade else "M_EmitCar") if car else "M_Emit", used_with_instanced_static_meshes=True,
              used_with_nanite=True, **(cut_props() if cut else {"blend_mode": unreal.BlendMode.BLEND_MASKED} if fade else {}))
    i = asset_inputs(g)
    if car:   # trains (night 5): rolling stock bent along the track (car_materials.py)
        import car_materials
        if fade:   # the depot doors' layer
            g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
            g.out(car_materials.door_mask(g), "", MP.MP_OPACITY_MASK)
        g.out(car_materials.car_bend_nodes(g)[0], "", MP.MP_WORLD_POSITION_OFFSET)
    if cut:
        g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
        g.out(cut_nodes(g)[2], "", MP.MP_OPACITY_MASK)
    # vehicles-engine (quality pass): a vehicle's head and tail lamps. LampRole (set by the game on the slot: 1 emit_head,
    # 2 emit_tail; 0 the default, always lit) picks the instance's custom float 12 (head) or 13 (tail): the art's Y of the
    # end whose lamps are lit (-1 its front, +1 its back), 0 none, unset (9) all. The local position says which end a
    # lamp is at (the asset's Y is the mesh's -Y: LampFlip).
    h = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=12, const_default_value=9.0)
    t = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=13, const_default_value=9.0)
    lit = g.custom("if (Role < 0.5) return 1.0;\n"
                   "float e = Role < 1.5 ? H : T;\n"
                   "if (e > 5.0) return 1.0;\n"
                   "if (abs(e) < 0.5) return 0.0;\n"
                   "return step(0.0, LP.y * Flip * e);",
                   [("Role", g.scalar("LampRole", 0.0)), ("H", h), ("T", t), ("LP", g.node(unreal.MaterialExpressionLocalPosition)),
                    ("Flip", g.scalar("LampFlip", -1.0))], F1, "LampLit")
    em = g.custom("return C * I * L;", [("C", i["col"]), ("I", g.scalar("Intensity", 14.0)), ("L", lit)], F3, "Emission")
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    g.out(g.custom("return C * lerp(0.08, 0.3, L);", [("C", i["col"]), ("L", lit)], F3, "Base"), "", MP.MP_BASE_COLOR)   # an unlit lamp is dark glass
    g.out(g.const(0.6), "", MP.MP_ROUGHNESS)
    return g.finish()


def build_foliage(mpc, season_surface, season_foliage, cut=False):
    """Sculpted leafy masses: soft two-sided shading, season tint, leaves that fall in clumps, snow on evergreens."""
    g = Graph(MAT, "M_FoliageCut" if cut else "M_Foliage", tangent_space_normal=False, two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED,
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
    if cut:
        g.out(g.custom("return M * C;", [("M", fol, "OpacityMask"), ("C", cut_nodes(g)[2])], F1, "CutFoliage"), "", MP.MP_OPACITY_MASK)
    else:
        g.out(fol, "OpacityMask", MP.MP_OPACITY_MASK)
    g.out(i["ao"], "", MP.MP_AMBIENT_OCCLUSION)
    # Light through the crown: the fuzzy, glowing edge of a model tree against the sun.
    sub = g.custom("return C * float3(1.15, 1.25, 0.55) * S * (1.0 - Snow);", [("C", fol, "BaseColor"), ("S", g.scalar("Translucency", 0.55)), ("Snow", season, "Snow")], F3, "Subsurface")
    g.out(sub, "", MP.MP_SUBSURFACE_COLOR)
    g.out(g.scalar("Specular", 0.18), "", MP.MP_SPECULAR)
    return g.finish()


def build_cut_masters(mpc, surface, foliage, weathering):
    """see: the cutaway's masters. Also built alone by see_materials.py against the functions already built."""
    build_asset(surface, weathering, "M_AssetCut", True, cut=True)
    build_glass(weathering, cut=True)
    build_emit(cut=True)
    build_foliage(mpc, surface, foliage, cut=True)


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
    wx_mpc = wb_weather.build_mpc()   # first and once: the terrain and the asset masters read WxYear from it (colour)
    mpc = build_mpc()
    surface, foliage = build_season_functions(mpc)
    arrays, covers, means = wb_ground.build_terrain_arrays(index, WORLD)
    wb_ground.build_terrain(mpc, surface, arrays, covers, means, os.path.join(TEXTURE_DIR, "..", "weather", "overlays"))
    wb_ground.build_water(mpc, index, WORLD)
    weathering = wb_weather.build_function(STAMP, wx_mpc)
    build_asset(surface, weathering, "M_Asset", True)
    build_asset(surface, weathering, "M_AssetNoSnow", False)
    build_asset(surface, weathering, "M_AssetBend", True, bend=True)
    build_asset(surface, weathering, "M_AssetFade", False, fade=True, car=True)   # rail (depot doors): rolling stock at a depot's door
    build_glass(weathering)
    build_emit()
    build_foliage(mpc, surface, foliage)
    build_cut_masters(mpc, surface, foliage, weathering)   # see: the cutaway's layer (WbCutaway.cpp)
    import car_materials
    car_materials.build_car_masters(surface, weathering)   # trains (night 5): rolling stock bent along the track
    build_marker()
    wb_life.build_life(asset_inputs)
    wb_ground.build_ground_cover(mpc, arrays, covers)
    build_cloud()
    # rail (building): the build tools' ghost lives with the rail masters, which only the rail import rebuilds;
    # it is made here too, so every checkout that builds its materials has it.
    try:
        import rail_materials
        rail_materials.build_ghost()
    except Exception as e:
        log(f"GHOST MATERIAL FAILED: {e}")
    log("BUILD_MATERIALS_OK")


if __name__ == "__main__":
    main()
