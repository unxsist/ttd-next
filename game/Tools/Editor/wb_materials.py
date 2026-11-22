"""The game's own plain materials under /Game/Wb (step 1a): what the land, the water, the previews and the stand-in
meshes draw with until (and beside) the art helper's materials under /Game/Tiles.

    tools/buildpc/ue-editor-python.sh game/Tools/Editor/wb_materials.py

  M_WbLand   the tiled land: vertex colour (the game paints grass, slopes, shore, walls), a slight tone change per tile
             so the grid reads faintly, and the grid lines (scalar Grid 0..1, the G key)
  M_WbLit    stand-in meshes: vertex colour times Tint
  M_WbWater  calm water: one colour, smooth
  M_WbGhost  previews, the pointer's outline and markers: unlit, translucent, Color and Opacity
  M_WbBand   fix-2a: the reserved path's band, a tint on the ballast: modulate (the scene times a colour, so the
             ballast keeps its own light and stones), lerp(1, Color, Strength * vertex colour R); the game's ribbon
             carries the soft edge in R (1 over the middle, 0 at the edges)
"""
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
from content_lib import F3, MP, Graph, log  # noqa: E402

WB = "/Game/Wb"
BM = unreal.BlendMode
SM = unreal.MaterialShadingModel

LAND_HLSL = r"""
float2 t = WP.xy / 1600.0;
float2 cell = floor(t);
float h = frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453);
float3 c = VC.rgb * (0.965 + 0.07 * h * VA);
float2 f = frac(t);
float2 d = min(f, 1.0 - f) * 1600.0;
float px = max(length(ddx(WP.xy)), length(ddy(WP.xy)));
float gl = 1.0 - smoothstep(px * 0.6, px * 1.8, min(d.x, d.y));
return lerp(c, c * 0.62, saturate(gl * Grid * VA));
"""


def land():
    g = Graph(WB, "M_WbLand", used_with_instanced_static_meshes=True)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    grid = g.scalar("Grid", 0.0)
    c = g.custom(LAND_HLSL, [("WP", wp), ("VC", vc), ("VA", vc, "A"), ("Grid", grid)], output_type=F3, description="Land")
    g.out(c, "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.92), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.3), "", MP.MP_SPECULAR)
    return g.finish()


def lit():
    g = Graph(WB, "M_WbLit", used_with_instanced_static_meshes=True)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    tint = g.vector("Tint", (1.0, 1.0, 1.0))
    m = g.node(unreal.MaterialExpressionMultiply)
    g.link(vc, "", m, "A")
    g.link(tint, "", m, "B")
    g.out(m, "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.8), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Metallic", 0.0), "", MP.MP_METALLIC)
    return g.finish()


def water():
    g = Graph(WB, "M_WbWater", used_with_instanced_static_meshes=True)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    col = g.vector("Color", (0.075, 0.16, 0.19))
    m = g.node(unreal.MaterialExpressionMultiply)
    g.link(vc, "", m, "A")
    g.link(col, "", m, "B")
    g.out(m, "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.12), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.5), "", MP.MP_SPECULAR)
    return g.finish()


def ghost():
    g = Graph(WB, "M_WbGhost", used_with_instanced_static_meshes=True, blend_mode=BM.BLEND_TRANSLUCENT,
              shading_model=SM.MSM_UNLIT)
    # One pale colour with a little of the mesh's own shading (its vertex colour), so the ghost reads as a whole thing.
    col = g.vector("Color", (0.9, 0.95, 1.0))
    vc = g.node(unreal.MaterialExpressionVertexColor)
    c = g.custom("return Color * (0.72 + 0.28 * saturate(dot(VC.rgb, float3(0.3, 0.59, 0.11)) * 3.0));", [("Color", col), ("VC", vc)], output_type=F3, description="Ghost")
    g.out(c, "", MP.MP_EMISSIVE_COLOR)
    op = g.scalar("Opacity", 0.5)
    g.out(op, "", MP.MP_OPACITY)
    return g.finish()


def band():
    g = Graph(WB, "M_WbBand", blend_mode=BM.BLEND_MODULATE, shading_model=SM.MSM_UNLIT)
    col = g.vector("Color", (1.3, 1.08, 0.62))
    k = g.scalar("Strength", 0.7)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    c = g.custom("return lerp(float3(1, 1, 1), Color, saturate(Strength * VC));", [("Color", col), ("Strength", k), ("VC", vc, "R")], output_type=F3, description="Band")
    g.out(c, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


land()
lit()
water()
ghost()
band()
log("wb_materials: done")
