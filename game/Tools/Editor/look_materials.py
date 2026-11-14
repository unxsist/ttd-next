"""The look pass's own content, under /Game/Generated/Look. Rerunnable, headless.

    tools/buildpc/ue-editor-python.sh game/Tools/Editor/look_materials.py

  T_WbLookSteamA / B    the baked puffs (art/blender/look/steam_puffs.py): six lightings and coverage
  M_WbLookSteam         steam and smoke: each quad of FWbSteam shows one baked puff, lit from where
                        the sun stands as that quad sees it (six-way lighting), unlit otherwise
  M_WbLookSteamShadow   the same quads facing the sun, drawn only into the shadow maps

What the game hands the material per quad (WbSteam.cpp, BuildMeshes):
  UV0      the quad
  UV1      x = which sequence (0..3), y = age 0..1 (which of the sixteen frames, blended)
  UV2, UV3 the sun's direction as the quad sees it (right, up, toward the lens) and, in UV3.y,
           how much of the sun the rest of the plume lets through (1 lit .. 0 in its shade)
  Colour   rgb = white steam .. grey-brown smoke, a = opacity
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import EAL, F1, F2, F3, GEN, Graph, MP, TEXTURE_DIR, import_file, load, log  # noqa: E402

LOOK = f"{GEN}/Look"
S = unreal.MaterialSamplerType
ENCODE = 0.5   # steam_puffs.py stores sqrt(value * ENCODE)

ATLAS = r"""
float seq = floor(UV1.x + 0.5);
float fpos = saturate(UV1.y) * 15.0;
float f0 = floor(fpos);
float f1 = min(f0 + 1.0, 15.0);
Blend = fpos - f0;
float i0 = seq * 16.0 + f0;
float i1 = seq * 16.0 + f1;
float2 uv = clamp(UV, 0.006, 0.994);
UVb = (float2(fmod(i1, 8.0), floor(i1 / 8.0)) + uv) / 8.0;
return (float2(fmod(i0, 8.0), floor(i0 / 8.0)) + uv) / 8.0;
"""

# Six-way lighting. The bakes hold the puff's brightness under a sun from each side (1 = a white
# wall facing that sun). The sun's direction, as this quad sees it, picks and weights three of them.
LIGHT = r"""
float4 a = lerp(A0, A1, Blend);
float4 b = lerp(B0, B1, Blend);
float3 ra = a.rgb * a.rgb / Encode;
float3 rb = b.rgb * b.rgb / Encode;
float3 L = normalize(float3(UV2.x, UV2.y, UV3.x) + 1e-5);
float3 w = L * L;
float side = w.x * (L.x > 0.0 ? ra.r : rb.r) + w.y * (L.y > 0.0 ? ra.g : rb.g);
float front = L.z > 0.0 ? w.z * ra.b : 0.0;
float back = L.z > 0.0 ? 0.0 : w.z * rb.b;
float shade = lerp(ShadeFloor, 1.0, saturate(UV3.y));
// Light that comes through the plume from behind is what makes backlit steam glow: it gets its own strength.
float direct = (side + front) * Direct + back * Through;
float amb = (ra.r + ra.g + ra.b + rb.r + rb.g + rb.b) * (4.0 / 6.0);
return Tint * (SunE * (direct * shade / 3.14159) + Sky * (amb * Ambient));
"""

# The bake's coverage has a firm rim (a puff alone is a little cloud). In a plume the puffs must melt
# into each other, so the rim is feathered: thin parts count for less than their share.
OPACITY = r"""
float alpha = lerp(A0, A1, Blend);
alpha = pow(saturate(alpha), Feather);
return saturate(alpha * Gain) * VA * saturate((SceneZ - PixelZ) / Soft);
"""


def import_puffs(filename, name):
    path = f"{LOOK}/{name}"
    if not os.path.exists(filename):
        log(f"look: {filename} is missing (run tools/buildpc/bl.sh look art/blender/look/steam_puffs.py)")
        return load(path)
    stamp = str(int(os.path.getmtime(filename)))
    tex = load(path)
    if tex is not None and EAL.get_metadata_tag(tex, "wb_src_mtime") == stamp:
        return tex
    assets = import_file(filename, LOOK, name)
    tex = next((a for a in assets if isinstance(a, unreal.Texture2D)), None)
    if tex is None:
        raise RuntimeError(f"texture import failed: {filename}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    EAL.set_metadata_tag(tex, "wb_src_mtime", stamp)
    EAL.save_loaded_asset(tex)
    log(f"look: texture {path}")
    return tex


def build_steam(tex_a, tex_b):
    g = Graph(LOOK, "M_WbLookSteam", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    uv2 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
    uv3 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=3)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    atlas = g.custom(ATLAS, [("UV", uv0), ("UV1", uv1)], F2, "Atlas", outputs=[("UVb", F2), ("Blend", F1)])
    a0 = g.tex_param("PuffA", tex_a, S.SAMPLERTYPE_LINEAR_COLOR, uv=atlas)
    b0 = g.tex_param("PuffB", tex_b, S.SAMPLERTYPE_LINEAR_COLOR, uv=atlas)
    a1 = g.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="PuffA", texture=tex_a, sampler_type=S.SAMPLERTYPE_LINEAR_COLOR)
    b1 = g.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="PuffB", texture=tex_b, sampler_type=S.SAMPLERTYPE_LINEAR_COLOR)
    g.link(atlas, "UVb", a1, "UVs")
    g.link(atlas, "UVb", b1, "UVs")
    # The sun as it arrives here (its colour through the atmosphere included), and the sky's light, which the game sets.
    try:
        sun = g.node(unreal.MaterialExpressionSkyAtmosphereLightIlluminance)
    except Exception as e:  # noqa: BLE001
        log(f"look: no SkyAtmosphereLightIlluminance node ({e}); the game sets SunE")
        sun = g.vector("SunE", (9.0, 7.5, 5.5, 1))
    sky = g.vector("Sky", (0.20, 0.30, 0.48, 1))
    col = g.custom(LIGHT, [("A0", a0, "RGBA"), ("A1", a1, "RGBA"), ("B0", b0, "RGBA"), ("B1", b1, "RGBA"), ("Blend", atlas, "Blend"), ("UV2", uv2), ("UV3", uv3),
                           ("Tint", vc), ("SunE", sun), ("Sky", sky), ("Encode", g.const(ENCODE)), ("Direct", g.scalar("Direct", 1.0)), ("Through", g.scalar("Through", 1.0)),
                           ("Ambient", g.scalar("Ambient", 1.0)), ("ShadeFloor", g.scalar("ShadeFloor", 0.12))], F3, "SixWay")
    scene = g.node(unreal.MaterialExpressionSceneDepth)
    pixel = g.node(unreal.MaterialExpressionPixelDepth)
    op = g.custom(OPACITY, [("A0", a0, "A"), ("A1", a1, "A"), ("Blend", atlas, "Blend"), ("VA", vc, "A"), ("Gain", g.scalar("OpacityGain", 1.0)), ("Feather", g.scalar("Feather", 1.7)),
                            ("SceneZ", scene), ("PixelZ", pixel), ("Soft", g.scalar("SoftDistance", 45.0))], F1, "Opacity")
    g.out(col, "", MP.MP_EMISSIVE_COLOR)
    g.out(op, "", MP.MP_OPACITY)
    return g.finish()


def build_shadow(tex_a):
    g = Graph(LOOK, "M_WbLookSteamShadow", blend_mode=unreal.BlendMode.BLEND_MASKED, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True)
    g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    atlas = g.custom(ATLAS, [("UV", uv0), ("UV1", uv1)], F2, "Atlas", outputs=[("UVb", F2), ("Blend", F1)])
    a0 = g.tex_param("PuffA", tex_a, S.SAMPLERTYPE_LINEAR_COLOR, uv=atlas)
    # A plume lets some of the sun through: each shadow-map texel is covered with that probability,
    # and the shadow filter turns the stipple into a soft, partly transparent shadow.
    # (Interleaved gradient noise over the shadow map's own texels, moved every frame.)
    stipple = r"""
float cover = saturate(A * VA * Density);
float2 p = Parameters.SvPosition.xy + 5.588238 * float(ResolvedView.StateFrameIndexMod8);
float n = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
return cover > n ? 1.0 : 0.0;
"""
    cover = g.custom(stipple, [("A", a0, "A"), ("VA", vc, "A"), ("Density", g.scalar("ShadowDensity", 1.0))], F1, "Stipple")
    g.out(cover, "", MP.MP_OPACITY_MASK)
    g.out(g.const3(0.0, 0.0, 0.0), "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_glass_clear():
    """glass_clear (docs/art/asset-contract.md, guideway_station_a): glass people see through. The imported meshes
    are Nanite, and Nanite draws no translucent material (the mesh would fall back to its reduced form), so the pane
    is masked: a stipple of Coverage, moved every frame, that the anti-aliasing resolves into faint glass. The pixels
    that are drawn are a dark, glossy pane: what the eye takes from glass is its reflection."""
    g = Graph(LOOK, "M_WbLookGlassClear", blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True,
              used_with_instanced_static_meshes=True, used_with_nanite=True)
    g.mat.set_editor_property("opacity_mask_clip_value", 0.5)
    stipple = r"""
float2 p = Parameters.SvPosition.xy + 5.588238 * float(ResolvedView.StateFrameIndexMod8);
float n = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));
return Cover > n ? 1.0 : 0.0;
"""
    g.out(g.custom(stipple, [("Cover", g.scalar("Coverage", 0.22))], F1, "Stipple"), "", MP.MP_OPACITY_MASK)
    g.out(g.vector("Tint", (0.05, 0.065, 0.07, 1)), "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.04), "", MP.MP_ROUGHNESS)
    g.out(g.const(1.0), "", MP.MP_SPECULAR)
    g.out(g.const(0.0), "", MP.MP_METALLIC)
    return g.finish()


def build_all():
    if not EAL.does_directory_exist(LOOK):
        EAL.make_directory(LOOK)
    build_glass_clear()
    folder = os.path.join(TEXTURE_DIR, "look")
    tex_a = import_puffs(os.path.join(folder, "steam_rtf.png"), "T_WbLookSteamA")
    tex_b = import_puffs(os.path.join(folder, "steam_lbb.png"), "T_WbLookSteamB")
    if tex_a is None or tex_b is None:
        log("look: no baked puffs: the steam materials are not built (the game falls back to the first look's sprites)")
        return False
    build_steam(tex_a, tex_b)
    build_shadow(tex_a)
    return True


if __name__ == "__main__":
    ok = build_all()
    log("LOOK_MATERIALS_OK" if ok else "LOOK_MATERIALS_INCOMPLETE")
