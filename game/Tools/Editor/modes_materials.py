"""The new modes' own materials (night 3, engine C), under /Game/Generated/Materials/Modes. Rerunnable, headless.

  M_WbWake      foam on the water behind and beside a ship (WbModes.cpp, FWbShips::BuildFoam). Lit translucent.
                The foam's pattern is fixed in the world (it is the water that was churned), the strip only shows
                where it is and how fresh: vertex colour R strength, A opacity; UV0 x across the strip (-1..1),
                y metres along; UV1 x age in seconds, y the kind (0 the propeller's wash, 1 the wedge's arms,
                2 the bow wave).
  M_WbContrail  a jet's condensation trail (FWbAir::BuildTrails). Lit translucent, soft across, puffed along.
  M_WbLamp      a small lamp (runway edge lights): unlit, per-instance colour (custom data 0..2) and strength (3).

No texture: the foam and the vapour are noise in the shader, as the weir's foam is (wb_ground.py). Nothing here
touches a shared master.
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import F1, F3, GEN, Graph, MP, log  # noqa: E402
import wb_hlsl  # noqa: E402

MAT = f"{GEN}/Materials/Modes"

WAKE = wb_hlsl.FN + r"""
float2 p = WP.xy * 0.01;                 // metres, in the world: the foam stays where the water was churned
float kind = UV1.y;
float age = UV1.x;
float x = abs(UV0.x);
float drift = Time * 0.04;
float n1 = fn.noise(p * 0.55 + float2(drift, -drift * 0.6));
float n2 = fn.noise(p * 1.9 + float2(7.1, 3.3) - drift);
float n3 = fn.noise(p * 6.3 + float2(1.7, 9.2) + drift * 2.0);
float n4 = fn.noise(p * 17.0 + float2(4.4, 2.2));
float body = n1 * 0.45 + n2 * 0.33 + n3 * 0.15 + n4 * 0.07;
// lace: the old foam breaks into a net of thin ribbons round calm holes
float lace = pow(saturate(1.0 - abs(n2 - 0.5) * 3.2), 3.0) * 0.7 + pow(saturate(1.0 - abs(n3 - 0.5) * 3.0), 3.0) * 0.4;
float fresh = saturate(S * A);
float pattern = lerp(lace * 0.9 + body * 0.35, body * 1.15, saturate(fresh * 1.3));
// across: a soft edge; the arms are a crest line (dense in the middle, frayed out to both sides)
float across = (kind > 0.5 && kind < 1.5) ? saturate(1.0 - x * x) : (1.0 - smoothstep(0.45, 1.0, x + (n3 - 0.5) * 0.5));
// the arms: short feathered crests, not a painted line
float feathers = (kind > 0.5 && kind < 1.5) ? saturate(0.55 + 0.6 * sin(UV0.y * 0.9 + n2 * 6.0)) : 1.0;
// the bow wave is solid white close to the stem and torn at its tail
float threshold = lerp(0.70, 0.28, fresh) + (kind > 1.5 ? -0.12 : 0.0);
float cover = smoothstep(threshold, threshold + 0.10, pattern * across * feathers + (kind > 1.5 ? 0.15 * (1.0 - x) : 0.0));
OAlpha = saturate(cover * saturate(A * 1.6) * Max);
// thin foam lets the water's colour through; thick foam is near white, never pure white
OColour = lerp(Thin, Thick, saturate(cover * (0.4 + 0.6 * fresh)));
return OAlpha;
"""

TRAIL = wb_hlsl.FN + r"""
float2 p = WP.xy * 0.01;
float x = abs(UV0.x);
float puff = 0.65 + 0.35 * fn.noise(float2(UV0.y * 0.025, p.x * 0.004 + p.y * 0.004)) + 0.15 * (fn.noise(p * 0.05) - 0.5);
float soft = pow(saturate(1.0 - x * x), 1.6);
float a = saturate(A * soft * puff * Max);
return a;
"""


def build_wake():
    T = unreal.TranslucencyLightingMode
    g = Graph(MAT, "M_WbWake", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=T.TLM_SURFACE_PER_PIXEL_LIGHTING, tangent_space_normal=False)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    c = g.custom(WAKE, [("WP", g.node(unreal.MaterialExpressionWorldPosition)), ("Time", g.node(unreal.MaterialExpressionTime)),
                        ("UV0", g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)),
                        ("UV1", g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)),
                        ("S", vc, "R"), ("A", vc, "A"), ("Max", g.scalar("MaxOpacity", 0.88)),
                        ("Thin", g.vector("ThinColour", (0.42, 0.46, 0.44))), ("Thick", g.vector("FoamColour", (0.80, 0.81, 0.78)))],
                 F1, "Wake", outputs=[("OAlpha", F1), ("OColour", F3)])
    # Soft where the foam meets the hull and the bank: no hard line.
    fade = g.custom("return Op * saturate((SceneZ - PixelZ) / Dist);",
                    [("Op", c, "OAlpha"), ("SceneZ", g.node(unreal.MaterialExpressionSceneDepth)), ("PixelZ", g.node(unreal.MaterialExpressionPixelDepth)),
                     ("Dist", g.scalar("SoftDistance", 25.0))], F1, "SoftFade")
    g.out(c, "OColour", MP.MP_BASE_COLOR)
    g.out(fade, "", MP.MP_OPACITY)
    g.out(g.scalar("Roughness", 0.55), "", MP.MP_ROUGHNESS)
    g.out(g.const(0.3), "", MP.MP_SPECULAR)
    return g.finish()


def build_contrail():
    T = unreal.TranslucencyLightingMode
    g = Graph(MAT, "M_WbContrail", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=T.TLM_VOLUMETRIC_NON_DIRECTIONAL, tangent_space_normal=False)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    a = g.custom(TRAIL, [("WP", g.node(unreal.MaterialExpressionWorldPosition)),
                         ("UV0", g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)),
                         ("A", vc, "A"), ("Max", g.scalar("MaxOpacity", 0.75))], F1, "Contrail")
    g.out(g.vector("Colour", (0.92, 0.93, 0.95)), "", MP.MP_BASE_COLOR)
    g.out(a, "", MP.MP_OPACITY)
    return g.finish()


def build_lamp():
    g = Graph(MAT, "M_WbLamp", shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
    try:
        g.mat.set_editor_property("used_with_instanced_static_meshes", True)
    except Exception as e:
        log(f"lamp: {e}")
    col = g.node(unreal.MaterialExpressionPerInstanceCustomData3Vector, data_index=0, const_default_value=unreal.LinearColor(1.0, 0.8, 0.5, 1.0))
    k = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=3, const_default_value=4.0)
    glow = g.custom("return C * K * G;", [("C", col), ("K", k), ("G", g.scalar("Glow", 1.0))], F3, "LampGlow")
    g.out(glow, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


if __name__ == "__main__":
    for build in (build_wake, build_contrail, build_lamp):
        try:
            build()
        except Exception as e:
            log(f"MODES MATERIAL FAILED: {build.__name__}: {e}")
    log("MODES_MATERIALS_OK")
