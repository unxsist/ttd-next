"""The railway's materials, under /Game/Generated/Materials/Rail. Rerunnable, headless.

  M_WbRail       plain PBR for everything on rails: texture set, tint, vertex colour.
  M_WbRailBend   the same, plus the bend: a straight track panel is curved along the centre line
                 in the vertex shader from per-instance custom data (docs/spikes/02-track.md).
  M_WbRailGlass  window and lamp glass (opaque, dark, reflective).
  M_WbSteam      steam and smoke puffs (lit translucent, soft, shaded as volumes).
  MF_WbRailBend  the bend on its own, for whoever owns the track's master material later.

Per-instance custom data, shared with the asset masters in build_materials.py:
  0 random 0..1, 1 shade, 2 curvature in plan (1/m, + = left), 3 vertical curvature (1/m, + = up),
  4 cant at the start (rad, + = left rail lower), 5 cant change per metre, 6 length scale.
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import EAL, F1, F3, F4, GEN, Graph, MP, load, log, struct  # noqa: E402

MAT = f"{GEN}/Materials/Rail"
S = unreal.MaterialSamplerType

# Local space of an imported track part (Unreal, cm): X right, -Y forward along the panel, Z up.
# The centre line of the panel becomes an arc of curvature Kh in plan and Kv in elevation; the
# cross-section is canted about the rail-top centre (where the vehicles ride), except the
# ballast shoulder, which stays on the ground. Returns the offset in local cm.
BEND = r"""
float len = max(LS, 0.01);
float s = -LP.y * 0.01 * len;
float x = LP.x * 0.01;
float z = LP.z * 0.01;
float rho = (R0 + Rr * s) * (1.0 - smoothstep(1.35, 1.95, abs(x)));
float sr, cr;
sincos(rho, sr, cr);
float zr = z - 0.45;
float x2 = x * cr - zr * sr;
float z2 = x * sr + zr * cr + 0.45;
float th = Kh * s;
float st, ct;
sincos(th, st, ct);
float cx = abs(Kh) > 1e-5 ? -(1.0 - ct) / Kh : 0.0;
float cy = abs(Kh) > 1e-5 ? st / Kh : s;
float ph = Kv * s;
float3 P = float3(cx + ct * x2, cy + st * x2 - ph * z2, 0.5 * Kv * s * s + z2);
Theta = th;
return float3(P.x * 100.0 - LP.x, -P.y * 100.0 - LP.y, P.z * 100.0 - LP.z);
"""

# Rotates the shading normal with the bend. Xw, Yw: the instance's local X and Y axes in world space.
BEND_NORMAL = r"""
float st, ct;
sincos(Theta, st, ct);
float3 X2 = ct * Xw - st * Yw;
float3 Y2 = st * Xw + ct * Yw;
return normalize(N + dot(N, Xw) * (X2 - Xw) + dot(N, Yw) * (Y2 - Yw));
"""


def enum_value(enum, *names):
    for n in names:
        if hasattr(enum, n):
            return getattr(enum, n)
    raise RuntimeError(f"none of {names} in {enum}: {[d for d in dir(enum) if d.isupper()]}")


def instance_vector(g, x, y, z):
    """A constant vector in instance space, taken to world space."""
    src = enum_value(unreal.MaterialVectorCoordTransformSource, "TRANSFORMSOURCE_INSTANCE", "TRANSFORMSOURCE_PARTICLE_WORLD", "TRANSFORMSOURCE_LOCAL")
    t = g.node(unreal.MaterialExpressionTransform, transform_source_type=src, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(g.const3(x, y, z), "", t, "")
    return t


def bend_nodes(g):
    """Returns (world position offset, theta interpolated, Xw interpolated, Yw interpolated)."""
    pid = unreal.MaterialExpressionPerInstanceCustomData
    kh = g.node(pid, data_index=2, const_default_value=0.0)
    kv = g.node(pid, data_index=3, const_default_value=0.0)
    r0 = g.node(pid, data_index=4, const_default_value=0.0)
    rr = g.node(pid, data_index=5, const_default_value=0.0)
    ls = g.node(pid, data_index=6, const_default_value=1.0)
    lp = g.node(unreal.MaterialExpressionPreSkinnedPosition)
    off = g.custom(BEND, [("LP", lp), ("Kh", kh), ("Kv", kv), ("R0", r0), ("Rr", rr), ("LS", ls)], F3, "RailBend", outputs=[("Theta", F1)])
    src = enum_value(unreal.MaterialVectorCoordTransformSource, "TRANSFORMSOURCE_INSTANCE", "TRANSFORMSOURCE_PARTICLE_WORLD", "TRANSFORMSOURCE_LOCAL")
    to_world = g.node(unreal.MaterialExpressionTransform, transform_source_type=src, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(off, "", to_world, "")
    vi = unreal.MaterialExpressionVertexInterpolator
    theta = g.node(vi)
    g.link(off, "Theta", theta, "")
    xw = g.node(vi)
    g.link(instance_vector(g, 1, 0, 0), "", xw, "")
    yw = g.node(vi)
    g.link(instance_vector(g, 0, 1, 0), "", yw, "")
    return to_world, theta, xw, yw


def tiny_png(rgb):
    """A 4 x 4 PNG of one colour, as bytes (a default texture, not art)."""
    import struct
    import zlib

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + bytes(rgb) * 4 for _ in range(4))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


def default_texture(name, rgb, kind):
    path = f"{GEN}/Rail/Tex/{name}"
    tex = load(path)
    if tex is not None:
        return tex
    import tempfile
    from content_lib import import_texture
    f = os.path.join(tempfile.gettempdir(), f"{name}.png")
    with open(f, "wb") as out:
        out.write(tiny_png(rgb))
    return import_texture(f, f"{GEN}/Rail/Tex", name, kind)


def flat_normal():
    """A flat normal map: the default of the Normal parameter. (/Engine/EngineMaterials/DefaultNormal is NOT
    flat: it is a brick-like relief, which showed on every painted panel of the engine.)"""
    return default_texture("T_WbFlatNormal", (128, 128, 255), "normal")


def white_mask():
    """A white texture of the Masks kind: the default of the ORM parameter. (The engine's white square is a
    colour texture, and a material whose sampler kind and default texture disagree does not compile.)"""
    return default_texture("T_WbWhiteMask", (255, 255, 255), "mask")


def surface_inputs(g):
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    flat = flat_normal()
    base = g.tex_param("BaseColor", white, S.SAMPLERTYPE_COLOR)
    normal = g.tex_param("Normal", flat, S.SAMPLERTYPE_NORMAL)
    orm = g.tex_param("ORM", white_mask(), S.SAMPLERTYPE_MASKS)
    tint = g.vector("Tint", (1, 1, 1, 1))
    vc = g.node(unreal.MaterialExpressionVertexColor)
    shade = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=1, const_default_value=1.0)
    col = g.custom("return Tex * Tint * lerp(float3(1, 1, 1), VC, UseVC) * Shade;",
                   [("Tex", base, "RGB"), ("Tint", tint), ("VC", vc), ("UseVC", g.scalar("UseVertexColor", 1.0)), ("Shade", shade)], F3, "BaseColor")
    nts = g.custom("return normalize(float3(N.xy * S, N.z));", [("N", normal, "RGB"), ("S", g.scalar("NormalStrength", 1.0))], F3, "NormalScale")
    nws = g.node(unreal.MaterialExpressionTransform, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                 transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(nts, "", nws, "")
    rough = g.custom("return saturate(ORM.g * RS + RB);", [("ORM", orm, "RGB"), ("RS", g.scalar("RoughnessScale", 1.0)), ("RB", g.scalar("RoughnessBias", 0.0))], F1, "Roughness")
    metal = g.custom("return saturate(ORM.b * MS);", [("ORM", orm, "RGB"), ("MS", g.scalar("MetallicScale", 1.0))], F1, "Metallic")
    ao = g.custom("return lerp(1.0, ORM.r, A);", [("ORM", orm, "RGB"), ("A", g.scalar("OcclusionStrength", 1.0))], F1, "AO")
    return dict(col=col, nws=nws, rough=rough, metal=metal, ao=ao)


def build_surface(name, bend):
    # Spline meshes: only for the comparison in docs/spikes/02-track.md (tune rail.technique = 1).
    props = dict(tangent_space_normal=False, used_with_instanced_static_meshes=True, used_with_nanite=True, used_with_spline_meshes=True)
    g = Graph(MAT, name, **props)
    if bend:
        # How far the bend can move a vertex (a 2 m panel on a 7 m radius): Nanite needs it for culling.
        try:
            g.mat.set_editor_property("max_world_position_offset_displacement", 120.0)
        except Exception as e:  # the property name differs between engine versions
            log(f"max_world_position_offset_displacement not set: {e}")
    i = surface_inputs(g)
    normal = i["nws"]
    if bend:
        wpo, theta, xw, yw = bend_nodes(g)
        g.out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
        normal = g.custom(BEND_NORMAL, [("N", i["nws"]), ("Theta", theta), ("Xw", xw), ("Yw", yw)], F3, "BendNormal")
    g.out(i["col"], "", MP.MP_BASE_COLOR)
    g.out(normal, "", MP.MP_NORMAL)
    g.out(i["rough"], "", MP.MP_ROUGHNESS)
    g.out(i["metal"], "", MP.MP_METALLIC)
    g.out(i["ao"], "", MP.MP_AMBIENT_OCCLUSION)
    em = g.custom("return C * E;", [("C", i["col"]), ("E", g.scalar("Emissive", 0.0))], F3, "Emission")
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_glass():
    g = Graph(MAT, "M_WbRailGlass", used_with_instanced_static_meshes=True, used_with_nanite=True)
    tint = g.vector("Tint", (0.02, 0.03, 0.04, 1))
    dark = g.custom("return lerp(C * 0.25, float3(0.012, 0.016, 0.022), Dark);", [("C", tint), ("Dark", g.scalar("Darkness", 0.75))], F3, "DarkRoom")
    g.out(dark, "", MP.MP_BASE_COLOR)
    g.out(g.scalar("GlassRoughness", 0.06), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("GlassSpecular", 0.9), "", MP.MP_SPECULAR)
    g.out(g.const(0.0), "", MP.MP_METALLIC)
    glow = g.custom("return C * G;", [("C", tint), ("G", g.scalar("Glow", 0.0))], F3, "Glow")
    g.out(glow, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_bend_function():
    g = Graph(MAT, "MF_WbRailBend", function=True)
    g.mat.set_editor_property("description", "Bends a straight track part along its centre line from per-instance custom data 2..6. Outputs the world position offset and the bend angle (interpolate it and rotate the normal).")
    wpo, theta, xw, yw = bend_nodes(g)
    g.fn_output("WorldPositionOffset", wpo, "", 0)
    g.fn_output("Theta", theta, "", 1)
    return g.finish()


# Steam. Each puff is a camera-facing quad built on the CPU (WbSteam.cpp), sorted back to front.
#   UV0      the puff's quad, 0..1
#   UV1      x = atlas cell (0..3), y = age 0..1
#   Colour   rgb = tint (white steam, grey smoke) already darkened by the plume's own shadow, a = opacity
#   Normal   bulges toward the camera from the middle of the quad to its rim (built on the CPU), so the
#            quad is shaded as a ball; here it also leans toward the sun, which softens the terminator.
# A plume then reads as lit volumes, bright on the sun side and cool in its own shade.
STEAM_UV = r"""
float c = floor(UV1.x + 0.5);
float2 cell = float2(fmod(c, 2.0), floor(c * 0.5));
return (cell + UV) * 0.5;
"""
STEAM_NORMAL = r"""
float3 n = normalize(VN);
n = dot(n, ToCam) < 0.0 ? -n : n;
return normalize(lerp(n, Sun, Wrap));
"""
STEAM_OPACITY = r"""
float edge = saturate(Density * 1.25);
float a = smoothstep(Erode, Erode + 0.45, edge);
return a * Alpha;
"""


def build_steam(puff_texture):
    T = unreal.TranslucencyLightingMode
    g = Graph(MAT, "M_WbSteam", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=T.TLM_SURFACE_PER_PIXEL_LIGHTING, tangent_space_normal=False)
    for prop, value in (("translucency_directional_lighting_intensity", 1.0),):
        try:
            g.mat.set_editor_property(prop, value)
        except Exception as e:
            log(f"steam material: {prop} not set: {e}")
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    auv = g.custom(STEAM_UV, [("UV", uv0), ("UV1", uv1)], unreal.CustomMaterialOutputType.CMOT_FLOAT2, "AtlasUV")
    tex = g.tex_param("Puff", puff_texture, S.SAMPLERTYPE_LINEAR_GRAYSCALE, uv=auv)
    cam = g.node(unreal.MaterialExpressionCameraVectorWS)
    sun = g.node(unreal.MaterialExpressionSkyAtmosphereLightDirection)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    normal = g.custom(STEAM_NORMAL, [("VN", vn), ("ToCam", cam), ("Sun", sun), ("Wrap", g.scalar("SunWrap", 0.42))], F3, "PuffNormal")
    # Thick cores are white; thin rims pick up a little of the sky.
    # The lit part is kept below white: the rest of a puff's brightness is light passing through it
    # (Transmission, set by the game from the sun), which also keeps the bounce off the grass from tinting it.
    col = g.custom("return VC * Albedo * lerp(Thin, float3(1, 1, 1), saturate(D * 1.4));",
                   [("VC", vc), ("D", tex, "R"), ("Thin", g.vector("ThinTint", (0.90, 0.93, 0.98, 1))), ("Albedo", g.scalar("Albedo", 0.62))], F3, "SteamColour")
    # Puffs erode from the rim inward as they age, which is how steam dissolves (it does not just fade).
    erode = g.custom("return lerp(E0, E1, saturate(UV1.y * UV1.y));", [("UV1", uv1), ("E0", g.scalar("ErodeYoung", 0.02)), ("E1", g.scalar("ErodeOld", 0.55))], F1, "Erode")
    op = g.custom(STEAM_OPACITY, [("Density", tex, "R"), ("Erode", erode), ("Alpha", vc, "A")], F1, "Opacity")
    # Soft where a puff meets the engine or the ground: no hard intersection lines.
    scene = g.node(unreal.MaterialExpressionSceneDepth)
    pixel = g.node(unreal.MaterialExpressionPixelDepth)
    fade = g.custom("return Op * saturate((SceneZ - PixelZ) / Dist);", [("Op", op), ("SceneZ", scene), ("PixelZ", pixel), ("Dist", g.scalar("SoftDistance", 45.0))], F1, "SoftFade")
    g.out(col, "", MP.MP_BASE_COLOR)
    g.out(normal, "", MP.MP_NORMAL)
    g.out(fade, "", MP.MP_OPACITY)
    g.out(g.const(1.0), "", MP.MP_ROUGHNESS)
    g.out(g.const(0.0), "", MP.MP_SPECULAR)
    # Light passing through: the shaded side of a puff is never dead grey.
    glow = g.custom("return VC * G * (0.55 + 0.45 * saturate(D * 1.5));", [("VC", vc), ("G", g.scalar("Transmission", 0.0)), ("D", tex, "R")], F3, "Transmission")
    g.out(glow, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_ghost():
    """The build tools' ghost (WbBuild.h): one unlit translucent colour per instance, drawn over the world
    and after the depth of field, so a plan reads crisply whatever stands in front of it.
    Per-instance custom data: 0..2 colour, 3 opacity."""
    g = Graph(MAT, "M_WbGhost", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True)
    for prop, value in (("disable_depth_test", True), ("used_with_instanced_static_meshes", True),
                        ("translucency_pass", enum_value(unreal.MaterialTranslucencyPass, "MTP_AFTER_DOF", "AFTER_DOF")),
                        ("apply_fogging", False)):
        try:
            g.mat.set_editor_property(prop, value)
        except Exception as e:
            log(f"ghost material: {prop} not set: {e}")
    col = g.node(unreal.MaterialExpressionPerInstanceCustomData3Vector, data_index=0, const_default_value=unreal.LinearColor(0.62, 0.86, 1.0, 1.0))
    alpha = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=3, const_default_value=0.8)
    # A little brighter than the colour says: it must stand out against grass in sun and in shade.
    glow = g.custom("return C * G;", [("C", col), ("G", g.scalar("Glow", 1.6))], F3, "GhostColour")
    g.out(glow, "", MP.MP_EMISSIVE_COLOR)
    g.out(alpha, "", MP.MP_OPACITY)
    return g.finish()


def build_all(puff_texture=None):
    try:
        build_ghost()
    except Exception as e:  # the rest must still build when the ghost graph has a problem
        log(f"GHOST MATERIAL FAILED: {e}")
    build_surface("M_WbRail", False)
    build_surface("M_WbRailBend", True)
    build_glass()
    build_bend_function()
    if puff_texture is None:
        puff_texture = load(f"{GEN}/Rail/Tex/T_WbSteamPuffs") or unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    try:
        build_steam(puff_texture)
    except Exception as e:  # the meshes must still import when the steam graph has a problem
        log(f"STEAM MATERIAL FAILED: {e}")


if __name__ == "__main__":
    build_all()
    log("RAIL_MATERIALS_OK")
