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
TEX_SRC2 = os.path.join(ART, "2d", "look2")         # look pass 2 (part A): the meadow, the wood floor, the shore bank
STATE = os.path.join(PROJECT_DIR, "Saved", "tiles_import_state.json")
REV = "7"           # bump when meshes or instances are built differently
GROUPS = [("fx_", "Fx"), ("track_", "Track"), ("bridge_", "Bridge"), ("tunnel_", "Bridge"), ("veh_", "Vehicles"), ("tree_", "Trees"), ("tree2_", "Trees"),
          ("cover_", "Cover"), ("shore_", "Cover"), ("wk_", "Works"), ("gd_", "Goods")]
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
# Step 1c (art-rail, the notes of step 1c-assets): the signals under /Game/Tiles/Signals; their lamp glasses (slots
# sg_lamp_red, sg_lamp_green) take M_TileGlow, an emissive master (Glow scales the light). Kept in this one block.
GROUPS[:0] = [("sg_", "Signals"), ("sig_", "Signals")]
GLOW_SLOTS = {"sg_lamp_red": 14.0, "sg_lamp_green": 14.0, "sg_lamp_yellow": 14.0, "vh_lamp": 3.0, "wk_glow": 9.0}     # vh_lamp: the engines' lamps, a soft glow
# art-rail: slots whose look is set here whatever glb they come from first (older exports carry older factors)
SLOT_FACTORS = {"tk_railhead": {"tint": [0.62, 0.61, 0.58, 1], "rough": 0.17, "metal": 0.55},   # a light polished line; all-metal read dark; hero-3: smoother (0.3 before), so the sun ahead draws a glint along it
                "eng_paint": {"tint": [0.020, 0.078, 0.030, 1], "rough": 0.38, "metal": 0.0},
                "vh_coal": {"tint": [0.006, 0.006, 0.007, 1], "rough": 0.32, "metal": 0.0}}


def build_glow_master():
    """M_TileGlow: a lamp glass that lights itself. Base colour a dark tint, emissive Tint x Glow."""
    g = Graph(MATS, "M_TileGlow")
    m = g.mat
    tint = g.vector("Tint", (1.0, 0.1, 0.05))
    glow = g.scalar("Glow", 14.0)
    em = g.custom("return Tint.rgb * G;", [("Tint", tint), ("G", glow)], description="Glow")
    base = g.custom("return Tint.rgb * 0.15;", [("Tint", tint)], description="GlowBase")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(em, "", MP.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(g.scalar("Roughness", 0.25), "", MP.MP_ROUGHNESS)
    m.set_editor_property("used_with_nanite", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m
# World scenery (world-art helper, the notes of step night-world section 7): the town kit and street furniture under
# /Game/Tiles/Town, rocks under /Game/Tiles/Scenery, the review-only road strip under /Game/Tiles/Review; the house
# liveries (roof textures above 1.0: a little more contrast than the photo-flat textures give from above); the road master M_TileRoad with MI_Road (country) and MI_RoadTown (setts, kerb, pavement). Kept in this one
# block (build_world_art is called once from main).
GROUPS[:0] = [("tw_", "Town"), ("rd_", "Town"), ("sc_", "Scenery"), ("rv_", "Review")]
TEXTURED.update({"tw_brick": ("tex_brick", 2.0, False, 1.0), "tw_brick_dark": ("tex_brick", 2.0, False, 0.8), "tw_slate": ("tex_slate", 2.0, False, 1.35),
                 "tw_rooftile": ("tex_rooftile", 2.0, False, 1.25), "tw_thatch": ("tex_thatch", 2.0, False, 1.2), "tw_thatch_ridge": ("tex_thatch", 1.5, False, 0.8),
                 "tw_render": ("tex_render", 2.0, False, 0.7), "tw_stone": ("tex_stone", 3.0, False, 1.0), "tw_ashlar": ("tex_stone", 4.0, False, 0.45),
                 "tw_board": ("tex_weatherboard", 2.0, False, 1.0), "tw_setts": ("tex_setts", 2.0, True, 1.0), "tw_path": ("tex_road_gravel", 3.0, True, 1.0),
                 "tw_flags": ("tex_paving", 4.0, True, 0.7), "tw_hedge": ("tex_leaves", 2.0, True, 0.6), "tw_leaf": ("tex_leaves", 3.0, True, 0.45),
                 "rd_gravel": ("tex_road_gravel", 4.0, True, 1.0), "sc_rock": ("tex_stone", 3.0, True, 0.5),
                 "rv_road": ("tex_road_gravel", 4.0, True, 1.0), "rv_road_town": ("tex_setts", 2.0, True, 1.0)})
# day 2026-11-22 (town-look): the liveries a notch darker, warmer and less saturated;
# tw_rooftile__slate is a clay-roofed model under slate (it takes tw_slate's texture: LIVERY_TEX), so more roofs read grey
# as in the target, and tw_render__stone a warm limewash.
LIVERIES.update({"tw_render": {"white": (0.79, 0.76, 0.69), "ochre": (0.76, 0.65, 0.48), "pink": (0.76, 0.66, 0.60), "sage": (0.68, 0.69, 0.60),
                               "grey": (0.70, 0.67, 0.61)},
                 "tw_brick": {"buff": (0.66, 0.57, 0.44), "dark": (0.40, 0.25, 0.20), "orange": (0.54, 0.35, 0.27)},
                 "tw_door": {"red": (0.46, 0.17, 0.14), "blue": (0.17, 0.24, 0.36), "black": (0.10, 0.10, 0.11), "brown": (0.36, 0.25, 0.17),
                             "cream": (0.74, 0.70, 0.60)},
                 "tw_shutter": {"blue": (0.34, 0.43, 0.49), "red": (0.46, 0.24, 0.19), "grey": (0.52, 0.54, 0.52), "brown": (0.38, 0.28, 0.20)},
                 "tw_awning": {"red": (0.55, 0.23, 0.19), "blue": (0.24, 0.32, 0.46), "brown": (0.48, 0.35, 0.23), "ochre": (0.67, 0.53, 0.30)},
                 "tw_rooftile": {"brown": (0.43, 0.31, 0.25), "orange": (0.55, 0.37, 0.29), "dark": (0.38, 0.26, 0.21), "slate": (0.41, 0.41, 0.42)},
                 "tw_slate": {"purple": (0.40, 0.38, 0.41), "green": (0.41, 0.43, 0.41), "dark": (0.33, 0.34, 0.36)}})
LIVERY_TEX = {("tw_rooftile", "slate"): "tw_slate"}


def build_road_master(st):
    """M_TileRoad: the road strip the game draws on the land. World-projected (any strip works); vertex colour alpha is
    the verge: 1 on the road, falling to 0 at the strip's outer edge, where the road turns to worn verge colour and
    dithers out over the grass. UV0.x (optional) is the signed distance across the strip from its centre line in metres:
    the country road darkens two wheel tracks there, the town road draws setts to the kerb (KerbIn), a kerb stone to
    KerbOut and pavement flags beyond. Without UVs (all 0) the town road is setts throughout."""
    g = Graph(MATS, "M_TileRoad")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    ins = [("P", wp), ("UV", uv), ("VA", vc, "A")]          # the alpha pin: the default pin is RGB only
    for key, tex in (("GTex", "tex_road_gravel"), ("STex", "tex_setts"), ("FTex", "tex_paving")):
        t = load(f"{TEXS}/T_{tex}")
        log(f"M_TileRoad {key}: {t.get_path_name() if t else 'MISSING T_' + tex}")
        ins.append((key, g.tex_object(key, t)))
        ins.append((key[0] + "Inv", g.vector(key[0] + "InvMean", tuple(1.0 / max(c, 1e-3) for c in st[tex]))))
    for name, val in (("Town", 0.0), ("GravelMetres", 4.0), ("SettsMetres", 2.0), ("FlagsMetres", 3.0), ("KerbIn", 2.15), ("KerbOut", 2.4),
                      ("RutAt", 0.85), ("RutWidth", 0.32), ("RutDark", 0.22), ("VergeFrom", 0.35), ("VergeTo", 0.85),
                      ("Contrast", 1.6), ("MidGrass", 0.55), ("MidWidth", 0.32)):
        ins.append((name, g.scalar(name, val)))
    # linear colours (about sRGB 0.55 0.51 0.44 gravel, 0.45 0.43 0.41 setts, 0.60 0.57 0.52 flags, 0.70 0.68 0.63 kerb, 0.40 0.42 0.22 verge)
    # day 2026-11-22 (town-look, "roads that belong"): the lane's gravel a little darker and greyer, deeper wheel ruts, and a
    # strip of grass down its crown between them (MidGrass: how green, MidWidth: its half width in metres), broken up by
    # the gravel texture so it is never a ruler line; the town road unchanged
    for name, col in (("Tint", (0.225, 0.195, 0.15)), ("SettsTint", (0.17, 0.155, 0.14)), ("FlagsTint", (0.32, 0.29, 0.23)), ("KerbTint", (0.45, 0.42, 0.36)),
                      ("VergeTint", (0.13, 0.15, 0.04))):
        ins.append((name, g.vector(name, col)))
    code = ("float2 w = P.xy / 100.0; float u = abs(UV.x);"
            " float2 r = float2(w.x * 0.809 - w.y * 0.588, w.x * 0.588 + w.y * 0.809);"
            " float3 gr = 0.5 * (Texture2DSample(GTex, GTexSampler, w / GravelMetres).rgb + Texture2DSample(GTex, GTexSampler, r / (GravelMetres * 2.7)).rgb) * GInv;"
            " gr = max(0.0, 1.0 + (gr - 1.0) * Contrast);"
            " float rut = 1.0 - RutDark * exp(-pow((u - RutAt) / RutWidth, 2.0));"
            " float3 c = gr * Tint.rgb * rut;"
            " float mid = MidGrass * saturate(1.0 - u / MidWidth) * saturate(gr.g * 1.4 - 0.25);"
            " c = lerp(c, VergeTint.rgb * lerp(float3(1, 1, 1), gr, 0.4), mid);"
            " if (Town > 0.5) {"
            "  float3 se = max(0.0, 1.0 + (Texture2DSample(STex, STexSampler, w / SettsMetres).rgb * SInv - 1.0) * Contrast) * SettsTint.rgb;"
            "  float3 fl = Texture2DSample(FTex, FTexSampler, w / FlagsMetres).rgb * FInv * FlagsTint.rgb;"
            "  float gut = 1.0 - 0.35 * saturate(1.0 - abs(u - (KerbIn - 0.05)) / 0.05);"
            "  c = u < KerbIn ? se * gut : (u < KerbOut ? KerbTint.rgb * (0.94 + 0.06 * gr.r) : fl);"
            " }"
            " float3 verge = VergeTint.rgb * lerp(float3(1, 1, 1), gr, 0.5);"
            " return lerp(verge, c, smoothstep(VergeFrom, VergeTo, VA));")
    base = g.custom(code, ins, description="Road")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    a = g.custom("return saturate(VA * 1.6);", [("VA", vc, "A")], output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="Edge")
    fn = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
    if fn is not None:
        dither = g.node(unreal.MaterialExpressionMaterialFunctionCall)
        dither.set_material_function(fn)
        any(MEL.connect_material_expressions(a, "", dither, name) for name in ("Alpha Threshold", "AlphaThreshold", "Alpha"))
        MEL.connect_material_property(dither, "", MP.MP_OPACITY_MASK)
    else:
        MEL.connect_material_property(a, "", MP.MP_OPACITY_MASK)
    MEL.connect_material_property(g.scalar("Roughness", 0.9), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Specular", 0.35), "", MP.MP_SPECULAR)
    m.set_editor_property("used_with_nanite", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


def build_world_art(st, masters):
    # always rebuilt (one small material): built in the same run that first imported its textures, its texture
    # parameters came up empty (the engine's chequer on every road)
    build_road_master(st)
    log("built M_TileRoad")
    parent = load(f"{MATS}/M_TileRoad")
    set_params(instance("MI_Road", parent), {"Town": 0.0})
    set_params(instance("MI_RoadTown", parent), {"Town": 1.0})


def livery_tex(slot, st):
    """The texture parameters a livery instance shares with its slot's default instance."""
    if slot not in TEXTURED:
        return {}, {}, {}, {}
    tex_name, metres, world, amount = TEXTURED[slot]
    return ({"TexMetres": metres, "TexAmount": amount}, {"TexInvMean": tuple(1.0 / max(c, 1e-3) for c in st[tex_name])},
            {"Tex": load(f"{TEXS}/T_{tex_name}")}, {"WorldProjected": world})

# flora-2: the small things' rocks (art/blender/tiles/foliage.py, cover_rock_*)
TEXTURED.update({"dc_rock": ("tex_stone", 1.6, True, 0.8)})
# step 2a (art-works): the works' trodden yards (world projected, so neighbouring parts meet) and the huts' boarded roofs
TEXTURED.update({"wk_ground": ("tex_road_gravel", 3.0, True, 0.6), "wk_felt": ("tex_weatherboard", 1.5, False, 0.8)})
# step 2b (art-age): the pit's and the ironworks' ash yard, the mine's crag; the ironworks' casting floor glows
TEXTURED.update({"wk_cinder": ("tex_road_gravel", 3.0, True, 0.6), "wk_rock": ("tex_stone", 3.0, True, 0.6)})
# n5-camp: the woodcutters' camp stands on the wood's own floor (moss, needles, leaf litter; world projected)
TEXTURED.update({"wk_moss": ("tex_woodfloor", 4.0, True, 0.8)})
# n5-camp: the sawmill hall's own terracotta roof (tw_rooftile takes the houses' paints)
TEXTURED.update({"wk_roof": ("tex_rooftile", 2.0, False, 1.25)})
MP = unreal.MaterialProperty
SS = unreal.MaterialSamplerType


# Farm fields (night-fields, docs/rules/12-fields.md, game/Source/Waybill/Private/WbFields.cpp). Kept in this one block
# (build_field_art is called once from main). The field kit (fd_hedge, fd_fence, fd_wall, fd_gate, fd_stook,
# fd_haystack, fd_hedge_tree from art/blender/tiles/fields.py) under /Game/Tiles/Fields; the crop master M_TileField
# with MI_Field_<Crop>: the game draws each field tile as two triangles on the land, UV0 the position in texture
# repeats turned so the texture's V runs along the block's rows, UV1.x the block's brightness (1: as painted), UV1.y
# the block's number. The crop texture at two scales hides its repeat; a slow large-scale tone; the wind's
# gusts pass over the standing crops as a soft sheen (MPC_Wind, read only).
GROUPS[:0] = [("fd_", "Fields")]
TEXTURED.update({"fd_hedge": ("tex_leaves", 2.0, True, 0.65), "fd_hedge_dark": ("tex_leaves", 2.0, True, 0.5)})
FIELD_CROPS = {"Wheat": ("tex_field_wheat", 0.85), "Barley": ("tex_field_barley", 0.8), "Green": ("tex_field_green", 0.15),
               "Ploughed": ("tex_field_ploughed", 0.0), "Hay": ("tex_field_hay", 0.3), "Pasture": ("tex_field_pasture", 0.35)}
# day nature-look: each crop's headland, rows and colours (scalars, vectors), over the master's defaults
FIELD_LOOK = {
    "Wheat": ({"Poppy": 0.22, "Bump": 0.18, "LandAmp": 0.0, "LandTone": 0.0, "StripTone": 0.08, "ThinAmount": 0.4},
              {"TintB": (0.86, 1.0, 0.62), "EdgeTint": (0.72, 0.95, 0.45), "Tint2": (0.86, 0.74, 0.5)}),
    "Barley": ({"Poppy": 0.12, "Bump": 0.16, "LandAmp": 0.0, "LandTone": 0.0, "StripTone": 0.07},
               {"TintB": (1.06, 1.02, 0.80), "EdgeTint": (0.78, 0.95, 0.55)}),
    "Green": ({"Bump": 0.22, "LandAmp": 0.04, "LandM": 4.0, "LandTone": 0.0, "StripTone": 0.04, "Thin": 2.0},
              {"TintB": (0.78, 0.92, 1.10), "EdgeTint": (0.95, 0.9, 0.7)}),
    "Ploughed": ({"Bump": 0.32, "LandAmp": 0.28, "LandM": 6.0, "LandTone": 0.05, "StripTone": 0.05, "Split": 0.45, "ThinAmount": 0.25, "Thin": 1.5},
                 {"TintB": (0.80, 0.74, 0.70), "Tint2": (0.72, 0.62, 0.44), "EdgeTint": (0.85, 0.95, 0.6)}),
    "Hay": ({"Bump": 0.2, "LandAmp": 0.0, "LandTone": 0.0, "StripTone": 0.06},
            {"TintB": (1.0, 1.08, 0.82), "EdgeTint": (0.8, 1.0, 0.6)}),
    "Pasture": ({"Bump": 0.08, "LandAmp": 0.0, "LandTone": 0.0, "StripTone": 0.03, "Head": 0.9, "ThinAmount": 0.1, "Tone": 0.16, "ToneMetres": 30.0},
                {"TintB": (1.10, 1.04, 0.82)}),
}


# day nature-look (2026-11-22): the fields as the prettiest part of the countryside instead of flat slabs of one colour
# with ruler edges. The game (WbFields.cpp) also gives UV2 = (edge mask + 16 if the rows run along map Y, the block's
# hash 0..1) and UV3 = the position on the tile (0..1, map axes): bit 1 W, 2 E, 4 S, 8 N marks the tile's edges that are
# the block's border. From them, in the material:
#   - a headland: the crop stops a ragged metre or two short of the block's border, where the meadow (the land under
#     the field) shows; the crop thins and greens towards it; poppies in clumps along the cereal's margin;
#   - rows that catch the light: a world-space normal from the crop texture's own rows (fine, fading with its mips)
#     and broad "lands" across the rows (seen at the normal zoom), lit by the sun like the land;
#   - strips: the block in parcels along its rows, each a little lighter or darker; on some ploughed blocks the strips
#     not yet ploughed are stubble (Tex2), so a plough line crosses the field;
#   - each block its own shade between Tint and Tint x TintB (wheat from gold to a greener unripe gold, earth from
#     brown to a darker red-brown).
def field_fn():
    return (WIND_HEAD.replace("WbWindFn", "WbFieldFn") +
            " uint k = (uint)(E.x + 0.5); bool ry = (k & 16u) != 0u;"
            " float2 lm = Lc * 16.0;"
            " float de = 99.0;"
            " if ((k & 1u) != 0u) de = min(de, lm.x); if ((k & 2u) != 0u) de = min(de, 16.0 - lm.x);"
            " if ((k & 4u) != 0u) de = min(de, lm.y); if ((k & 8u) != 0u) de = min(de, 16.0 - lm.y);"
            # a filled hole (bit 32): a round clearing of rough grass round the rocks or the tree in its middle
            " if ((k & 32u) != 0u) de = min(de, length(lm - VC.rg * 16.0) - VC.b * 16.0);"
            " float2 m = P.xy / 100.0;"
            " float rag = F.n(m / 2.3 + 5.7) * 0.6 + F.n(m / 0.7 + 1.9) * 0.4;"
            " float hw = Head * (0.6 + 0.8 * F.n(m / 9.0 + 2.2));"
            " float dd = de - hw + (rag - 0.5) * 2.0 * HeadRag;")


def build_field_master(mpc):
    g = Graph(MATS, "M_TileField")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("tangent_space_normal", False)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    uv2 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
    uv3 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=3)
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    tex = g.tex_object("Tex", white)
    tex2 = g.tex_object("Tex2", white)
    vcol = g.node(unreal.MaterialExpressionVertexColor)
    common = [("P", wp), ("UV", uv), ("B", uv1), ("E", uv2), ("Lc", uv3), ("VC", vcol), ("Tm", g.node(unreal.MaterialExpressionTime)),
              ("W", g.mpc(mpc, "Wind")), ("WW", g.mpc(mpc, "WindWave"))]
    sc = {}
    for name, val in (("Sheen", 0.5), ("Tone", 0.16), ("ToneMetres", 45.0), ("Detail", 1.0), ("Sat", 0.8), ("TexMetres", 8.0),
                      ("Head", 2.4), ("HeadRag", 0.9), ("Thin", 3.0), ("ThinAmount", 0.35), ("Poppy", 0.0), ("PoppyBand", 3.5),
                      ("StripM", 16.0), ("StripTone", 0.06), ("Split", 0.0), ("Harvest", 0.0), ("Var", 1.0),
                      ("Bump", 0.25), ("LandM", 7.0), ("LandAmp", 0.10), ("LandTone", 0.04)):
        sc[name] = g.scalar(name, val)
    vc = {}
    for name, col in (("Tint", (1.0, 1.0, 1.0)), ("TintB", (1.0, 1.0, 1.0)), ("Tint2", (1.0, 1.0, 1.0)), ("EdgeTint", (0.75, 0.95, 0.55)),
                      ("PoppyCol", (0.55, 0.03, 0.02)), ("HeadCol", (0.10, 0.15, 0.035))):
        vc[name] = g.vector(name, col)
    def pick(*names):
        return [(n, sc[n]) if n in sc else (n, vc[n]) for n in names]
    # the strips across the rows (shared by colour and the plough line): sA metres across the rows, sid the strip
    strip = (" float sA = UV.x * TexMetres; float sL = UV.y * TexMetres;"
             " float sid = floor(sA / StripM + (F.n(float2(sL / 45.0, B.y * 0.37)) - 0.5) * 0.35);"
             " float sh = F.h(float2(sid, B.y + 3.1));")
    code = (field_fn() + strip +
            " float2 a = UV; float2 b = UV * 0.37 + float2(0.21, 0.63);"
            " float3 t1 = Texture2DSample(Tex, TexSampler, a).rgb; float3 t2 = Texture2DSample(Tex, TexSampler, b).rgb;"
            " float3 t = lerp(t1, 0.6 * t1 + 0.4 * t2, 0.5);"
            " float3 mean = 0.5 * (t1 + t2);"
            " t = lerp(mean, t, Detail);"
            " float3 tint = Tint.rgb * lerp(float3(1, 1, 1), TintB.rgb, saturate(E.y * Var));"
            # a plough line: on some blocks the strips not yet ploughed are stubble
            " float bs = F.h(float2(B.y * 1.7, 9.3));"
            # a harvested block (the game puts stooks on the same blocks: E.y under Harvest) is stubble in rows
            " if (E.y < Harvest) { float3 u1 = Texture2DSample(Tex2, Tex2Sampler, a).rgb; t = lerp(dot(u1, float3(0.3, 0.6, 0.1)).xxx, u1, 0.35); tint = Tint2.rgb; }"
            " else if (Split > 0.0 && bs < Split && frac(sA / (StripM * 5.0) + bs * 7.0) > 0.55) { float3 u1 = Texture2DSample(Tex2, Tex2Sampler, a * 1.3).rgb; t = lerp(dot(u1, float3(0.3, 0.6, 0.1)).xxx, u1, 0.45); tint = Tint2.rgb; }"
            " float tone = F.n(m / ToneMetres + 3.7) * 0.6 + F.n(m / (ToneMetres * 0.31) + 9.1) * 0.4;"
            " float bright = (B.x > 0.0 ? B.x : 1.0) * (1.0 + Tone * (tone - 0.5) * 2.0) * (1.0 + StripTone * (sh - 0.5) * 2.0);"
            " float px = max(length(ddx(P.xy)), length(ddy(P.xy))) / 100.0;"
            " float aL = saturate((LandM / max(px, 1e-3) - 3.0) / 6.0);"
            " bright *= 1.0 + LandTone * aL * sin(6.2832 * sA / LandM);"
            " t = lerp(dot(t, float3(0.2126, 0.7152, 0.0722)).xxx, t, Sat);"
            " float3 c = t * tint * bright * (1.0 + Sheen * 0.35 * (g - 0.35));"
            # the crop thins and greens towards the headland
            " float th = 1.0 - smoothstep(0.0, Thin, dd);"
            " c = lerp(c, c * EdgeTint.rgb, th * ThinAmount);"
            # poppies in clumps along the margin
            " float pb = (1.0 - smoothstep(0.3, PoppyBand, dd)) * smoothstep(0.45, 0.75, F.n(m / 7.0 + 13.1));"
            # round flowers, one at most in a cell of 30 cm, jittered in it
            " float2 pq = m * 3.3; float2 pc = floor(pq); float sp = F.h(pc + 0.5);"
            " float2 po = float2(F.h(pc + 3.7), F.h(pc + 8.1)) * 0.5 + 0.25; float pr = length(frac(pq) - po);"
            " float pf = step(1.0 - Poppy * pb, sp) * saturate(Poppy * 4.0) * (1.0 - smoothstep(0.12, 0.2, pr));"
            " float pfar = saturate((0.35 / max(px, 1e-3) - 0.5));"
            " c = lerp(c, PoppyCol.rgb, lerp(Poppy * pb * 0.18, pf, pfar));"
            # the headland where the mask does not cut (and the clip's own edge): a grass margin
            " float lum = dot(t1, float3(0.2126, 0.7152, 0.0722));"
            " c = lerp(c, HeadCol.rgb * (0.75 + 0.5 * F.n(m / 1.3 + 4.2)) * (0.8 + 0.4 * lum), 1.0 - smoothstep(-0.05, 0.05, dd));"
            " return c;")
    base = g.custom(code, common + [("Tex", tex), ("Tex2", tex2)] + pick("Sheen", "Tone", "ToneMetres", "Detail", "Sat", "TexMetres", "Head", "HeadRag",
                    "Thin", "ThinAmount", "Poppy", "PoppyBand", "StripM", "StripTone", "Split", "Harvest", "Var", "LandM", "LandTone", "Tint", "TintB", "Tint2",
                    "EdgeTint", "PoppyCol", "HeadCol"), description="Field")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    # the normal, in world space: the texture's rows as a height (its luminance), the broad lands across the rows
    ncode = (field_fn() + strip +
             " float3 ua = ry ? float3(1, 0, 0) : float3(0, -1, 0); float3 va = ry ? float3(0, -1, 0) : float3(1, 0, 0);"
             " float e = 1.5 / 1024.0; float3 lw = float3(0.2126, 0.7152, 0.0722);"
             " float lu = dot(Texture2DSample(Tex, TexSampler, UV + float2(e, 0)).rgb - Texture2DSample(Tex, TexSampler, UV - float2(e, 0)).rgb, lw);"
             " float lv = dot(Texture2DSample(Tex, TexSampler, UV + float2(0, e)).rgb - Texture2DSample(Tex, TexSampler, UV - float2(0, e)).rgb, lw);"
             " float gu = lu / (2.0 * e * TexMetres); float gv = lv / (2.0 * e * TexMetres);"
             " float px = max(length(ddx(P.xy)), length(ddy(P.xy))) / 100.0;"
             " float aL = saturate((LandM / max(px, 1e-3) - 3.0) / 6.0);"
             " float gl = LandAmp * aL * 6.2832 / LandM * cos(6.2832 * sA / LandM);"
             " float3 n = normalize(N - ua * (Bump * gu + gl) - va * (Bump * 0.5 * gv));"
             " return n;")
    nrm = g.custom(ncode, common + [("N", vn), ("Tex", tex)] + pick("Head", "HeadRag", "StripM", "TexMetres", "Bump", "LandM", "LandAmp"), description="FieldNormal")
    MEL.connect_material_property(nrm, "", MP.MP_NORMAL)
    ocode = field_fn() + " return dd > 0.0 ? 1.0 : 0.0;"
    op = g.custom(ocode, common + pick("Head", "HeadRag"), output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="FieldHeadland")
    ok_mask = MEL.connect_material_property(op, "", MP.MP_OPACITY_MASK)
    MEL.connect_material_property(g.scalar("Roughness", 0.92), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Specular", 0.3), "", MP.MP_SPECULAR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    log(f"M_TileField: blend {m.get_editor_property('blend_mode')}, tangent-space normal {m.get_editor_property('tangent_space_normal')}, "
        f"mask linked {ok_mask}, mask node {MEL.get_material_property_input_node(m, MP.MP_OPACITY_MASK)}")


def build_field_art(mpc):
    build_field_master(mpc)
    log("built M_TileField")
    parent = load(f"{MATS}/M_TileField")
    stubble = load(f"{TEXS}/T_tex_field_hay")
    for crop, (tex, sheen) in FIELD_CROPS.items():
        t = load(f"{TEXS}/T_{tex}")
        log(f"MI_Field_{crop}: {t.get_path_name() if t else 'MISSING T_' + tex}")
        scal, vec = dict(FIELD_LOOK.get(crop, ({}, {}))[0]), dict(FIELD_LOOK.get(crop, ({}, {}))[1])
        scal["Sheen"] = sheen
        texs = {"Tex": t} if t else {}
        if crop in ("Ploughed", "Wheat") and stubble:
            texs["Tex2"] = stubble
        set_params(instance(f"MI_Field_{crop}", parent), scal, vec, texs)

def group_of(asset_id):
    for prefix, g in GROUPS:
        if asset_id.startswith(prefix):
            return g
    return "Misc"


def tex_stats():
    with open(os.path.join(TEX_SRC, "tex_stats.json"), encoding="utf-8") as f:
        st = json.load(f)
    p2 = os.path.join(TEX_SRC2, "tex_stats.json")
    if os.path.exists(p2):
        with open(p2, encoding="utf-8") as f:
            st.update(json.load(f))
    return st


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


# ------------------------------------------------------------------ look pass 2, part A: wind, meadow, foliage

MPC_WIND = f"{MATS}/MPC_Wind"
# One wind for the whole world (the notes of step look-2-rich-and-alive, section 2.5). The game writes these from tune.txt
# (wind.*, cover.*, tree.*; game/Source/Waybill/Private/WbCover.cpp). CREATED ONCE AND NEVER REBUILT: rebuilding a
# collection gives its parameters new ids and every material built before stops compiling.
#   Wind      x, y: where it blows to (unit, Unreal axes), z: speed 0..1, w: gust 0..1
#   WindWave  x: gust size (m), y: how fast gusts travel (m/s), z: leaf flutter scale, w: spare
#   Cover     x, y: ground cover sinks into the ground between these camera distances (cm), z, w: the trees' wind fades out
#             between these camera distances (cm)
#   Spare     free for later (look-b may use it)
MPC_VECTORS = {"Wind": (0.8, 0.6, 0.5, 0.5), "WindWave": (55.0, 9.0, 1.0, 0.0), "Cover": (300000.0, 450000.0, 450000.0, 600000.0), "Spare": (0.0, 0.0, 0.0, 0.0)}


def build_wind_collection():
    """MPC_Wind, only when it does not exist yet."""
    if EAL.does_asset_exist(MPC_WIND):
        return load(MPC_WIND)
    mpc, _ = get_or_create("MPC_Wind", MATS, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    params = []
    for name, v in MPC_VECTORS.items():
        p = unreal.CollectionVectorParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", unreal.LinearColor(*v))
        params.append(p)
    mpc.set_editor_property("vector_parameters", params)
    EAL.save_loaded_asset(mpc)
    log("built MPC_Wind (once)")
    return mpc


# The wind at a world position (cm): its direction, its strength there (the speed with the travelling gusts in it) and
# the gust alone (0..1). Gusts are soft bands across the wind that travel downwind, so they move through the grass and
# the crowns as visible waves.
WIND_HEAD = ("struct WbWindFn {"
             "  float h(float2 c) { return frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453); }"
             "  float n(float2 p) { float2 c = floor(p); float2 u = frac(p); u = u * u * (3.0 - 2.0 * u);"
             "    return lerp(lerp(h(c), h(c + float2(1, 0)), u.x), lerp(h(c + float2(0, 1)), h(c + float2(1, 1)), u.x), u.y); }"
             "}; WbWindFn F;"
             " float2 d = W.xy / max(length(W.xy), 1e-4); float2 s = float2(-d.y, d.x);"
             " float L = max(WW.x, 1.0) * 100.0; float v = WW.y * 100.0;"
             " float2 q = float2((dot(P.xy, d) - Tm * v) / L, dot(P.xy, s) / (L * 1.8));"
             " float g = F.n(q) * 0.65 + F.n(q * 2.3 + 11.7) * 0.35;"
             " g = smoothstep(0.38, 0.82, g);")
# Each output is its own single-output node (extra outputs on one custom node lost their connections to the function's
# outputs on a rebuild: "Missing function output connection", 2026-11-21). A separate Gust output failed the same way,
# so there is none: the gust band (0..1) is WIND_GUST below, for a material to use inline with the collection's Wind,
# WindWave and Time (the land does), or (Strength / speed - 1 + 0.45 gust) / (1.6 gust).
WIND_STRENGTH = WIND_HEAD + " return W.z * (1.0 - 0.45 * W.w + 1.6 * W.w * g);"
WIND_GUST = WIND_HEAD + " return g;"
WIND_DIR = "float2 d = W.xy / max(length(W.xy), 1e-4); return float3(d, 0.0);"


def build_wind_function(mpc):
    """MF_Wind for other materials (look-b): Strength, Dir, Time at a Position. Built ONLY WHEN MISSING: rebuilding it in
    place (all expressions deleted and made again) lost a different connection in three of five rebuilds on 2026-11-21;
    a first build always held. To change it, delete the asset first. Each output has its own source nodes."""
    g = Graph(MATS, "MF_Wind", function=True)
    pos = g.fn_input("Position", "vec3", order=0)
    F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    strength = g.custom(WIND_STRENGTH, [("P", pos), ("Tm", g.node(unreal.MaterialExpressionTime)), ("W", g.mpc(mpc, "Wind")), ("WW", g.mpc(mpc, "WindWave"))],
                        output_type=F1, description="WindStrength")
    d = g.custom(WIND_DIR, [("W", g.mpc(mpc, "Wind"))], description="WindDir")
    g.fn_output("Strength", strength, "", order=0)
    g.fn_output("Dir", d, "", order=1)
    g.fn_output("Time", g.node(unreal.MaterialExpressionTime), "", order=3)
    g.finish()
    return g.mat


def wind_call(g, fn, pos):
    return g.call(fn, {"Position": pos})


LAND_CODE = (
    "struct WbLandFn {"
    "  float h(float2 c) { return frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453); }"
    "  float n(float2 p) { float2 c = floor(p); float2 u = frac(p); u = u * u * (3.0 - 2.0 * u);"
    "    return lerp(lerp(h(c), h(c + float2(1, 0)), u.x), lerp(h(c + float2(0, 1)), h(c + float2(1, 1)), u.x), u.y); }"
    "}; WbLandFn F;"
    " float2 m = P.xy / 100.0;"
    " float2 t = P.xy / TileCm; float2 c = floor(t);"
    " float alt = fmod(abs(c.x + c.y), 2.0);"
    # soft patches of greens from far away; ragged edges
    " float big = F.n(m / 85.0) * 0.55 + F.n(m / 29.0 + 17.3) * 0.3 + F.n(m / 9.0 + 4.1) * 0.15;"
    " float rag = F.n(m / 3.1 + 9.9) * 0.7 + F.n(m / 0.9 + 3.3) * 0.3;"
    " float rag2 = F.n(m / 8.0 + 21.7) * 0.45 + F.n(m / 2.3 + 5.1) * 0.35 + F.n(m / 0.7 + 8.1) * 0.2;"
    " float ragL = F.n(m / 11.0 + 31.3) * 0.5 + F.n(m / 4.3 + 7.7) * 0.3 + F.n(m / 1.3 + 2.2) * 0.2;"
    # the wood floor: the game writes the wood's density into the blue of the land's vertex colour (0.3 + 0.7 x density)
    " float wood = saturate((VC.b - 0.3) / 0.7);"
    " wood = smoothstep(0.3, 0.75, wood + (rag - 0.5) * 0.55);"
    # flora-2: where the long grass and the flower drifts are comes from the game (WbCover.cpp, AWbCover::GroundCode):
    # red = flower drift, green = long grass, per tile corner, so the drifts seen from far and the plants seen close are
    # in the same places; the material rags their edges at three scales (the fields are per tile corner: without a
    # strong rag their contours showed as tile-shaped diamonds from far away)
    " float longg = smoothstep(LongLo, LongHi, VC.g + (ragL - 0.5) * LongRag) * (1.0 - wood);"
    # day nature-look: the grass grows longer on slopes (nobody mows them), in ragged swathes
    " longg = saturate(longg + SlopeLong * (1.0 - smoothstep(SlopeLo, SlopeHi, N.z)) * smoothstep(0.3, 0.7, ragL) * (1.0 - wood));"
    " float fl = smoothstep(FlowerLo, FlowerHi, VC.r + (rag2 - 0.5) * FlowerRag) * (1.0 - wood);"
    # the meadow in two scales and turns, the long grass
    " float2 a = m / GrassMetres; float2 b = float2(a.x * 0.809 - a.y * 0.588, a.x * 0.588 + a.y * 0.809) * 0.43;"
    " float3 gm = 0.5 * (Texture2DSample(GTex, GTexSampler, a).rgb + Texture2DSample(GTex, GTexSampler, b).rgb) * GInv.rgb;"
    " float3 gl = 0.5 * (Texture2DSample(LTex, LTexSampler, a * 0.93 + 0.31).rgb + Texture2DSample(LTex, LTexSampler, b * 1.07).rgb) * LInv.rgb;"
    " float3 g = lerp(lerp(1.0, gm, Detail) * GrassTint.rgb, lerp(1.0, gl, Detail) * LongTint.rgb, longg);"
    # flora-2: the meadow's structure that reads at the normal zoom: tussocks, clumps and swathes (a 24 m texture)
    " g *= lerp(PatchA.rgb, PatchB.rgb, smoothstep(0.2, 0.8, big));"
    # flora-2: drifts of wildflowers (white, yellow, a little purple): a soft pale patch from far, flowers close up
    " float2 fa = m / FlowerMetres + 0.13; float2 fb = float2(fa.x * 0.643 - fa.y * 0.766, fa.x * 0.766 + fa.y * 0.643) * 0.71;"
    # the drift's grass a little greener than the texture, its flowers lifted towards white (paler and less saturated
    # from far: a soft flowery haze; a tint towards yellow read as dry straw)
    # each drift leans to one colour family, as real ones do (ox-eye daisies, buttercups, knapweed): white, yellow or a
    # little lilac in the lift, so drifts differ from far; the family comes from the game in the vertex alpha (0.55..1,
    # land is alpha over 0.5) so the flower plants close up are of the same family
    " float fh = saturate((VA - 0.55) / 0.45);"
    " float3 lift = FlowerLift.rgb * lerp(lerp(float3(1.0, 0.98, 0.92), float3(1.35, 1.05, 0.25), smoothstep(0.40, 0.50, fh)), float3(1.05, 0.72, 1.25), smoothstep(0.68, 0.76, fh));"
    " float3 fc = max(Texture2DSample(FTex, FTexSampler, fa).rgb, Texture2DSample(FTex, FTexSampler, fb).rgb) * FInv.rgb * FlowerTint.rgb + lift;"
    " g = lerp(g, fc, fl * FlowerAmount);"
    # the meadow's 24 m structure over everything, the flower drifts too (without it they read as smooth mown lawn)
    " float2 ma = m / MacroMetres; float2 mb = float2(ma.x * 0.906 + ma.y * 0.423, -ma.x * 0.423 + ma.y * 0.906) * 0.61 + 0.37;"
    " float3 mc = 0.5 * (Texture2DSample(MTex, MTexSampler, ma).rgb + Texture2DSample(MTex, MTexSampler, mb).rgb) * MInv.rgb;"
    " g *= max(lerp(1.0, mc, MacroAmount * (1.0 + 0.4 * longg)), 0.25);"
    # the wind's gusts move over the meadow as soft waves of light (bent grass shows its paler side), most in long grass
    " g *= 1.0 + Sheen * (Gust - 0.3) * (0.25 + 0.75 * longg);"
    " float3 wf = lerp(1.0, Texture2DSample(WTex, WTexSampler, a * 1.13 + 0.17).rgb * WInv.rgb, Detail) * WoodTint.rgb;"
    " g = lerp(g, wf, wood * WoodAmount);"
    # slopes and steep faces as in 1a
    " float steep = 1.0 - smoothstep(SteepLo, SteepHi, N.z);"
    " float slope = 1.0 - smoothstep(SlopeLo, SlopeHi, N.z);"
    " float3 bk = lerp(1.0, B, BankDetail) * BankTint.rgb;"
    " float3 sl = lerp(g, lerp(g, bk, BankAmount) * SlopeTint.rgb, slope);"
    " float3 d = lerp(sl, bk, steep);"
    # the shore: a soft sand and pebble strip, ragged into the grass
    " float sh = 1.0 - smoothstep(ShoreLo, ShoreHi, P.z - SeaZ + (rag - 0.5) * ShoreRag);"
    " float3 sb = lerp(1.0, Texture2DSample(STex, STexSampler, m / ShoreMetres).rgb * SInv.rgb, Detail) * ShoreTint.rgb;"
    " d = lerp(d, sb, sh);"
    # day nature-look: the land's form (UV1.x from the game: the mean of the eight grid points round minus its own, in
    # levels): hollows and a slope's foot lusher and a little darker, crests and a slope's brow drier and paler, so the
    # stepped land reads as hills under any light
    " float fm = Fm.x; float hol = smoothstep(0.0, FormHi, fm) * (1.0 - sh); float cre = smoothstep(0.0, FormHi, -fm) * (1.0 - sh);"
    " d *= lerp(float3(1, 1, 1), HollowTint.rgb, hol) * lerp(float3(1, 1, 1), CrestTint.rgb, cre);"
    " d *= 1.0 + (alt - 0.5) * 2.0 * TileTone;"
    " float3 w = VC.rgb * lerp(float3(1, 1, 1), Wt, 1.5);"
    " float land = step(0.5, VA);"
    " float3 col = lerp(w, d, land);"
    " float2 f = frac(t); float2 e = min(f, 1.0 - f) * TileCm;"
    " float px = max(length(ddx(P.xy)), length(ddy(P.xy)));"
    " float gl2 = 1.0 - smoothstep(px * 0.6, px * 1.8, min(e.x, e.y));"
    " return lerp(col, col * 0.62, saturate(gl2 * Grid * land)) * Tint.rgb;")


def build_land_master(st, wind_fn=None):
    """The land (look pass 2): a meadow. Drop-in for the game's M_WbLand: vertex alpha 0 on walls and edges (their
    colour is the vertex colour with the stone texture); on land faces the blue of the vertex colour carries the wood's
    density (0.3 + 0.7 x density; under 0.3: no wood). Everything else is the material's own, in world space: the meadow
    texture in two scales and turns, patches of long grass and soft patches of different greens from noise, the wind's
    gusts passing as soft waves of light, the wood floor under thick woods, the bank on steep faces, a ragged sand and
    pebble strip at the shore. Grid (0..1) draws the tile lines."""
    g = Graph(MATS, "M_TileLand")
    m = g.mat
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    bank_to = g.tex_object("BankTex", load(f"{TEXS}/T_tex_bank"))
    bank = g.custom(tex_sample_code(), [("P", wp), ("Tex", bank_to), ("Inv", g.vector("BankInvMean", tuple(1.0 / max(c, 1e-3) for c in st["tex_bank"]))),
                                        ("M", g.scalar("BankMetres", 4.0))], description="BankSample")
    wall_to = g.tex_object("WallTex", load(f"{TEXS}/T_tex_stone"))
    wall_inv = g.vector("WallInvMean", tuple(1.0 / max(c, 1e-3) for c in st["tex_stone"]))
    wall = g.custom("float3 a = abs(N); float2 uv = a.z >= max(a.x, a.y) ? P.xy : (a.x >= a.y ? float2(P.y, -P.z) : float2(P.x, -P.z));"
                    " return Texture2DSample(Tex, TexSampler, uv / (M * 100.0)).rgb * Inv;",
                    [("P", wp), ("N", vn), ("Tex", wall_to), ("Inv", wall_inv), ("M", g.scalar("WallMetres", 4.0))], description="WallSample")
    mpc = load(MPC_WIND)
    if mpc is not None:
        gust = (g.custom(WIND_GUST, [("P", wp), ("Tm", g.node(unreal.MaterialExpressionTime)), ("W", g.mpc(mpc, "Wind")), ("WW", g.mpc(mpc, "WindWave"))],
                         output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="WindGust"), "")
    else:
        gust = (g.const(0.3), "")
    texs = []
    for key, tex_name in (("GTex", "tex_meadow"), ("LTex", "tex_meadow_long"), ("WTex", "tex_woodfloor"), ("STex", "tex_shore_bank"),
                          ("MTex", "tex_meadow_macro"), ("FTex", "tex_meadow_flowers")):
        texs.append((key, g.tex_object(key, load(f"{TEXS}/T_{tex_name}"))))
        texs.append((key[0] + "Inv", g.vector(key[0] + "InvMean", tuple(1.0 / max(c, 1e-3) for c in st[tex_name]))))
    fm = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)    # day nature-look: the land's form
    inputs = [("P", wp), ("N", vn), ("VC", vc), ("VA", vc, "A"), ("B", bank), ("Wt", wall), ("Gust", gust[0], gust[1]), ("Fm", fm)] + texs + [
        ("SlopeLong", g.scalar("SlopeLong", 0.5)), ("FormHi", g.scalar("FormHi", 0.5)),
        ("HollowTint", g.vector("HollowTint", (0.86, 0.93, 0.80))), ("CrestTint", g.vector("CrestTint", (1.08, 1.04, 0.90))),
        ("Detail", g.scalar("Detail", 1.25)), ("BankDetail", g.scalar("BankDetail", 1.5)), ("BankAmount", g.scalar("BankAmount", 0.3)),
        ("GrassMetres", g.scalar("GrassMetres", 6.0)), ("ShoreMetres", g.scalar("ShoreMetres", 3.0)),
        ("GrassTint", g.vector("GrassTint", (0.112, 0.152, 0.024))), ("LongTint", g.vector("LongTint", (0.138, 0.160, 0.028))),
        ("PatchA", g.vector("PatchA", (0.80, 0.94, 0.90))), ("PatchB", g.vector("PatchB", (1.10, 1.05, 0.86))),
        ("LongLo", g.scalar("LongLo", 0.22)), ("LongHi", g.scalar("LongHi", 0.62)), ("Sheen", g.scalar("Sheen", 0.34)),
        ("MacroMetres", g.scalar("MacroMetres", 24.0)), ("MacroAmount", g.scalar("MacroAmount", 1.9)), ("LongRag", g.scalar("LongRag", 0.9)),
        ("FlowerMetres", g.scalar("FlowerMetres", 7.0)), ("FlowerAmount", g.scalar("FlowerAmount", 0.85)),
        ("FlowerLo", g.scalar("FlowerLo", 0.28)), ("FlowerHi", g.scalar("FlowerHi", 0.62)), ("FlowerRag", g.scalar("FlowerRag", 0.9)),
        ("FlowerTint", g.vector("FlowerTint", (0.13, 0.17, 0.035))), ("FlowerLift", g.vector("FlowerLift", (0.035, 0.036, 0.032))),
        ("WoodTint", g.vector("WoodTint", (0.062, 0.090, 0.022))), ("WoodAmount", g.scalar("WoodAmount", 0.8)),
        ("BankTint", g.vector("BankTint", (0.13, 0.165, 0.052))), ("SlopeTint", g.vector("SlopeTint", (1.0, 0.96, 0.88))),
        ("ShoreTint", g.vector("ShoreTint", (0.34, 0.30, 0.22))), ("ShoreRag", g.scalar("ShoreRag", 190.0)),
        ("TileCm", g.scalar("TileCm", 1600.0)), ("TileTone", g.scalar("TileTone", 0.012)),
        ("SteepLo", g.scalar("SteepLo", 0.72)), ("SteepHi", g.scalar("SteepHi", 0.86)),
        ("SlopeLo", g.scalar("SlopeLo", 0.97)), ("SlopeHi", g.scalar("SlopeHi", 0.995)),
        ("SeaZ", g.scalar("SeaZ", 0.0)), ("ShoreLo", g.scalar("ShoreLo", 40.0)), ("ShoreHi", g.scalar("ShoreHi", 230.0)),
        ("Grid", g.scalar("Grid", 0.0)), ("Tint", g.vector("Tint", (1.0, 1.0, 1.0)))]
    base = g.custom(LAND_CODE, inputs, description="Land")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(g.scalar("Roughness", 0.93), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Specular", 0.3), "", MP.MP_SPECULAR)
    m.set_editor_property("used_with_nanite", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


# The wind on a plant (vertex shader): the whole plant bends downwind with the square of the height above its pivot,
# swaying a little; each leaf cluster flutters on its own phase (UV1 = phase, flutter); far away the motion fades out
# (cheap shadows, no shimmer) and the small ground cover sinks into the ground before it is culled (no pop: it is far
# smaller than a pixel by then).
FOLIAGE_WPO = (
    " float h = max(L.z, 0.0) / 100.0;"
    " float cd = length(Cam - P);"
    # flora-2: each plant sways on its own phase (its instance's random, custom data 0) by WindWave.w (tree.sway), down
    # and across the wind, so crowns are seen to move at the normal zoom; the travelling gusts are in S
    " float ph = Hph * 5.3;"
    " float sw = WW.w;"
    " float s = S * (1.0 + sw * (0.34 * sin(Tm * 1.7 + ph) + 0.18 * sin(Tm * 2.9 + ph * 1.7)));"
    " float b0 = BendScale * pow(h, BendPow);"
    " float bend = b0 * s;"
    " float3 o = float3(D.xy * bend, -bend * bend / max(2.0 * h * 100.0, 60.0));"
    " o.xy += float2(-D.y, D.x) * b0 * S * sw * 0.22 * sin(Tm * 1.3 + ph * 2.3);"
    " float lp = UV1.x * 6.2832;"
    " float3 fd = float3(sin(lp * 3.1), cos(lp * 2.3), 0.6 * sin(lp * 5.7));"
    " o += fd * Flutter * WW.z * UV1.y * (0.3 + s) * sin(Tm * FlutterHz * (0.8 + 0.45 * UV1.x) + lp);"
    # flora-2: the motion grows with the camera's distance (gentle close up, seen at the normal zoom where a metre is
    # five pixels), then fades out far away as before
    " o.xy *= 1.0 + FarSway * smoothstep(FarNear, FarFar, cd);"
    " o *= 1.0 - smoothstep(Cov.z, Cov.w, cd);"
    " float k = Shrink > 0.5 ? smoothstep(Cov.x, Cov.y, cd) : 0.0;"
    " o.z -= (h * 100.0 * Scale + 25.0) * k;"
    " return o;")


def build_foliage_master(st, wind_fn, mpc):
    """Everything that grows (look pass 2): two-sided foliage shading (light through the leaves), Tint x vertex colour x
    an optional world-projected leaf texture, a hue per instance (custom data 0), and the wind in the vertex shader."""
    g = Graph(MATS, "M_TileFoliage")
    m = g.mat
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    m.set_editor_property("two_sided", True)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    tint = g.vector("Tint", (0.3, 0.45, 0.18))
    amount = g.scalar("TexAmount", 0.0)
    inv = g.vector("TexInvMean", (1.0, 1.0, 1.0))
    uvw = world_uv(g, g.scalar("TexMetres", 3.0))
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    tex = g.tex_param("Tex", white, SS.SAMPLERTYPE_COLOR, uv=uvw)
    hue = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=0.0)
    base = g.custom("float3 t = T.rgb * Inv.rgb; float h = H * IH;"
                    " float3 shift = float3(1.0 + 0.22 * h, 1.0 + 0.10 * h, 1.0 - 0.30 * h) * (1.0 + 0.10 * IH * frac(H * 7.31));"
                    " return Tint.rgb * V.rgb * lerp(float3(1, 1, 1), t, A) * shift;",
                    [("T", tex), ("Inv", inv), ("Tint", tint), ("V", vc), ("A", amount), ("H", hue), ("IH", g.scalar("InstanceHue", 1.0))], description="Base")
    MEL.connect_material_property(base, "", MP.MP_BASE_COLOR)
    sss = g.custom("return B.rgb * Tr.rgb * Amount;", [("B", base), ("Tr", g.vector("Transmit", (1.15, 1.1, 0.6))), ("Amount", g.scalar("TransmitAmount", 0.4))],
                   description="Subsurface")
    MEL.connect_material_property(sss, "", MP.MP_SUBSURFACE_COLOR)
    MEL.connect_material_property(g.scalar("Roughness", 0.8), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(g.scalar("Specular", 0.35), "", MP.MP_SPECULAR)
    # the wind
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    loc = g.node(unreal.MaterialExpressionTransformPosition, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                 transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)   # the instance's own space (Local is the component's)
    g.link(wp, "", loc, "")
    cam = g.node(unreal.MaterialExpressionCameraPositionWS)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    # the wind computed here from MPC_Wind (not through MF_Wind: rebuilding that function in place lost connections)
    F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    tm = g.node(unreal.MaterialExpressionTime)
    strength = g.custom(WIND_STRENGTH, [("P", wp), ("Tm", tm), ("W", g.mpc(mpc, "Wind")), ("WW", g.mpc(mpc, "WindWave"))], output_type=F1, description="WindStrength")
    wdir = g.custom(WIND_DIR, [("W", g.mpc(mpc, "Wind"))], description="WindDir")
    wpo = g.custom(FOLIAGE_WPO, [("L", loc), ("P", wp), ("Cam", cam), ("UV1", uv1), ("S", strength), ("D", wdir), ("Tm", tm), ("Hph", hue),
                                 ("WW", g.mpc(mpc, "WindWave")), ("Cov", g.mpc(mpc, "Cover")),
                                 ("BendScale", g.scalar("BendScale", 0.45)), ("BendPow", g.scalar("BendPow", 2.0)),
                                 ("Flutter", g.scalar("Flutter", 4.0)), ("FlutterHz", g.scalar("FlutterHz", 7.0)),
                                 ("Shrink", g.scalar("Shrink", 0.0)), ("Scale", g.scalar("ShrinkScale", 1.2)),
                                 ("FarSway", g.scalar("FarSway", 1.5)), ("FarNear", g.scalar("FarNear", 70000.0)), ("FarFar", g.scalar("FarFar", 220000.0))],
                   description="Wind")
    MEL.connect_material_property(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    # the wind's reach: it widens every cluster's bounds for culling and shadow pages, so it is kept tight (320 cm cost
    # frame time in the thick woods; the offset is clamped to it)
    m.set_editor_property("max_world_position_offset_displacement", 160.0)
    m.set_editor_property("used_with_nanite", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


# Per slot of the look-2 plants: tint (sRGB), texture (name, metres, amount), wind (bend cm per m^BendPow at full
# strength, flutter cm, flutter Hz, sinks far away), light through (transmission amount).
# flora-2: the palette spreads from deep cool green (spruce, oak, hawthorn) to warm yellow-green (lime, birch); the game
# can override every tint at run time with tune keys flora.<slot> (WbCover.cpp), which is where the balance is done.
# Every woody plant bends alike (bark is shared between kinds: a different bend for leaves and bark tore crowns off
# their branches); kinds differ by their height (the bend grows with its square) and their flutter.
WOOD_BEND = 1.0
FO2 = {
    "fo2_leaf_oak": dict(tint=(0.22, 0.31, 0.13), tex=("tex_leaves", 3.0, 0.5), bend=WOOD_BEND, flutter=5.0, hue=0.6),
    "fo2_leaf_lime": dict(tint=(0.38, 0.45, 0.20), tex=("tex_leaves", 3.0, 0.5), bend=WOOD_BEND, flutter=5.0, hue=0.6),
    "fo2_leaf_birch": dict(tint=(0.46, 0.52, 0.26), tex=("tex_leaves", 2.5, 0.45), bend=WOOD_BEND, flutter=7.0, hue=0.6),
    "fo2_leaf_poplar": dict(tint=(0.29, 0.38, 0.19), tex=("tex_leaves", 2.5, 0.45), bend=WOOD_BEND, flutter=7.0, hue=0.6),
    "fo2_leaf_haw": dict(tint=(0.26, 0.35, 0.15), tex=("tex_leaves", 2.5, 0.45), bend=WOOD_BEND, flutter=4.0, hue=0.6),
    "fo2_leaf_fruit": dict(tint=(0.34, 0.42, 0.19), tex=("tex_leaves", 2.5, 0.45), bend=WOOD_BEND, flutter=4.0, hue=0.6),
    "fo2_needle": dict(tint=(0.13, 0.21, 0.16), tex=("tex_needles", 2.0, 0.6), bend=WOOD_BEND, flutter=2.0, transmit=0.4),
    "fo2_needle_pine": dict(tint=(0.23, 0.31, 0.17), tex=("tex_needles", 2.0, 0.6), bend=WOOD_BEND, flutter=2.0, transmit=0.4),
    "fo2_blossom": dict(tint=(0.97, 0.94, 0.93), bend=WOOD_BEND, flutter=4.0, transmit=0.6, hue=0.2),
    "fo2_bark": dict(tint=(0.36, 0.30, 0.24), bend=WOOD_BEND, flutter=0.0, transmit=0.0, hue=0.2),
    "fo2_bark_birch": dict(tint=(0.86, 0.84, 0.79), bend=WOOD_BEND, flutter=0.0, transmit=0.0, hue=0.0),
    "fo2_bark_pine": dict(tint=(0.50, 0.36, 0.27), bend=WOOD_BEND, flutter=0.0, transmit=0.0, hue=0.2),
    "fo2_grass": dict(tint=(0.43, 0.48, 0.19), bend=70.0, flutter=3.0, hz=4.5, shrink=True, transmit=0.9, far=0.5),
    "fo2_flower": dict(tint=(1.0, 1.0, 1.0), bend=70.0, flutter=3.0, hz=4.5, shrink=True, transmit=0.5, hue=0.3, far=0.5),
    "fo2_fern": dict(tint=(0.33, 0.42, 0.15), bend=10.0, flutter=3.0, hz=3.0, transmit=0.9),
    "fo2_reed": dict(tint=(0.44, 0.52, 0.24), bend=14.0, flutter=4.0, hz=3.0, transmit=0.8),
    "fo2_lily": dict(tint=(0.24, 0.38, 0.16), bend=0.0, flutter=1.5, hz=1.0, transmit=0.3),
}


def foliage_instance(slot, st):
    p = FO2[slot]
    mi = instance(f"MI_{slot}", load(f"{MATS}/M_TileFoliage"))
    scalars = {"BendScale": p.get("bend", 0.45), "Flutter": p.get("flutter", 4.0), "FlutterHz": p.get("hz", 7.0), "Shrink": 1.0 if p.get("shrink") else 0.0,
               "FarSway": p.get("far", 1.5),
               "TransmitAmount": p.get("transmit", 0.8), "InstanceHue": p.get("hue", 1.0), "TexAmount": 0.0}
    vectors = {"Tint": lin(p["tint"])}
    textures = {}
    if "tex" in p:
        tname, metres, amount = p["tex"]
        textures["Tex"] = load(f"{TEXS}/T_{tname}")
        vectors["TexInvMean"] = tuple(1.0 / max(c, 1e-3) for c in st[tname])
        scalars.update({"TexMetres": metres, "TexAmount": amount})
    set_params(mi, scalars, vectors, textures)
    return mi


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
    if slot in FO2:
        return foliage_instance(slot, st)
    if slot in GLOW_SLOTS:
        mi = instance(f"MI_{slot}", load(f"{MATS}/M_TileGlow"))
        set_params(mi, {"Glow": GLOW_SLOTS[slot]}, {"Tint": factors.get("tint", [1, 0.1, 0.05, 1])[:3]})
        return mi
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
        sc, vec, tx, sw = livery_tex(LIVERY_TEX.get((slot, name), slot), st)   # world scenery: a livery keeps its slot's texture
        set_params(mi, {"Roughness": factors.get("rough", 0.5), "Metallic": factors.get("metal", 0.0), **sc}, {"Tint": lin(col), **vec}, tx, sw)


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
    if asset_id.startswith(("tree2_", "cover_", "shore_")):
        # look pass 2: no area preservation. The crowns keep their coverage with their closed cores; preserving the
        # area of the separate leaf clusters blew a coarse level up into a few huge triangles, seen as giant spiky
        # shadows at the whole-map zoom (the far virtual shadow pages use the coarsest levels).
        settings = mesh.get_editor_property("nanite_settings")
        settings.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.NONE)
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
    global EXPORT
    force = "--force" in args
    prefixes = [a for a in args if not a.startswith("--")]
    for a in args:
        if a.startswith("--export="):       # flora-2: import from a helper's own export folder (C:/ttd/export-<label>)
            EXPORT = os.path.join(a.split("=", 1)[1], "tiles")
    # --masters rebuilds every master; --masters=land,foliage only those (asset, land, foliage, water, steam, sprite, cloud)
    only_masters = next((set(a.split("=", 1)[1].split(",")) for a in args if a.startswith("--masters=")), None)
    st = tex_stats()
    for d in (ROOT, MATS, TEXS):
        if not EAL.does_directory_exist(d):
            EAL.make_directory(d)
    for name in os.listdir(TEX_SRC):
        p = os.path.join(TEX_SRC, name, name + ".png")
        if name.startswith("tex_") and os.path.exists(p):
            import_texture(p, TEXS, f"T_{name}", "gray" if name == "tex_water" else "color")
    if os.path.isdir(TEX_SRC2):
        for name in os.listdir(TEX_SRC2):
            p = os.path.join(TEX_SRC2, name, name + ".png")
            if name.startswith("tex_") and os.path.exists(p):
                import_texture(p, TEXS, f"T_{name}", "color")
    masters_all = "--masters" in args

    def want(name):
        return masters_all or (only_masters is not None and name in only_masters)
    mpc = build_wind_collection()          # once, never rebuilt
    if not EAL.does_asset_exist(f"{MATS}/MF_Wind"):      # once (see build_wind_function), not with --masters
        build_wind_function(mpc)
        log("built MF_Wind")
    wind_fn = load(f"{MATS}/MF_Wind")
    if want("asset") or not EAL.does_asset_exist(f"{MATS}/M_TileAsset"):
        build_asset_master()
        log("built M_TileAsset")
    if want("land") or not EAL.does_asset_exist(f"{MATS}/M_TileLand"):
        build_land_master(st, wind_fn)
        log("built M_TileLand")
    if want("foliage") or not EAL.does_asset_exist(f"{MATS}/M_TileFoliage"):
        build_foliage_master(st, wind_fn, mpc)
        log("built M_TileFoliage")
    if want("water") or not EAL.does_asset_exist(f"{MATS}/M_TileWater"):
        build_water_master()
        log("built M_TileWater")
    land = instance("MI_Land", load(f"{MATS}/M_TileLand"))
    set_params(land, {}, {"Tint": (1.0, 1.0, 1.0)})
    if want("sprite") or not EAL.does_asset_exist(f"{MATS}/M_TileSteamSprite"):
        build_steam_sprite()
        log("built M_TileSteamSprite")
    if want("cloud") or not EAL.does_asset_exist(f"{MATS}/M_TileCloudShadow"):
        build_cloud_shadow()
        log("built M_TileCloudShadow")
    if want("glow") or not EAL.does_asset_exist(f"{MATS}/M_TileGlow"):
        build_glow_master()
        log("built M_TileGlow")
    if want("steam") or not EAL.does_asset_exist(f"{MATS}/M_TileSteam"):
        build_steam_master()
        log("built M_TileSteam")
    build_world_art(st, want("road"))     # world scenery: the road master and its two instances
    build_field_art(mpc)                  # night-fields: the crop master and its six instances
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
                slot_instance(name, SLOT_FACTORS.get(name, factors.get(name, {})), st)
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
    # the look-2 foliage instances are refreshed every run (tints and wind live here, not in the glb)
    if EAL.does_asset_exist(f"{MATS}/M_TileFoliage"):
        for slot in FO2:
            foliage_instance(slot, st)
    # instances for slots whose meshes were not imported this time are refreshed too (palette changes)
    os.makedirs(os.path.dirname(STATE), exist_ok=True)
    with open(STATE, "w", encoding="utf-8") as f:
        json.dump(state, f, indent=1)
    with open(um, "w", encoding="utf-8") as f:
        json.dump(measured, f, indent=1)
    log(f"TILES_IMPORT_OK {count} meshes")


main(sys.argv[1:])
