"""Look pass 2, part B (look-b): the water, the sprites (steam, cloud wisps) and their textures, under /Game/Tiles.
Run after tiles_assets.py (it builds MI_Water, the shore texture and the wind collection MPC_Wind, which this reads):

  tools/buildpc/tiles-ue.sh art/unreal/look_assets.py          (TILES_PROJECT: the game checkout)

1. Textures from art/2d/look2/b_* (GPT image) as /Game/Tiles/Textures/T_look_<name>: the steam puff sheet and the
   cloud wisp sheet, 2 x 2 frames each, brightness = opacity.
2. M_LookWater, the water (MI_Water is pointed at it): opaque, its look made in the shader from the game's per-corner
   data (vertex colour R: how far the nearest land is, 0 at the bank .. 1 three tiles out; G: the land's level under
   the corner / 2) and the wind (MPC_Wind):
     ripples that run downwind in travelling gusts, sharp sun glints, the lake bed (the shore texture) seen through
     the shallows with a little refraction and caustics, darker depth further out, a soft moving foam line where the
     water meets the bank, now and then the ring of a fish. Small ripples fade into roughness before they flicker.
3. M_LookSprite (lit translucent, soft against the ground) with MI_LookSteam and MI_LookWisp, and M_LookSpriteShadow
   (modulate: a soft darkening on the ground) with MI_LookSteamShadow. The game builds the quads (WbLife.cpp):
   UV0 picks the frame of the sheet, the vertex colour is tint and opacity.
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from ue_lib import EAL, MEL, Graph, get_or_create, import_texture, load, log, make_instance  # noqa: E402

ROOT = "/Game/Tiles"
MATS = f"{ROOT}/Materials"
TEXS = f"{ROOT}/Textures"
ART = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MP = unreal.MaterialProperty
SS = unreal.MaterialSamplerType
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

MPC_WIND = f"{MATS}/MPC_Wind"
# look-a owns MPC_Wind (tiles_assets.py builds it once and never again). Only when this checkout has none yet (look-b's
# branch before the merge) is it made here, with look-a's exact parameters, so the water has a wind to read.
MPC_VECTORS = {"Wind": (0.8, 0.6, 0.5, 0.5), "WindWave": (55.0, 9.0, 1.0, 0.0), "Cover": (300000.0, 450000.0, 450000.0, 600000.0), "Spare": (0.0, 0.0, 0.0, 0.0)}


def wind_collection():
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
    log("look-b: MPC_Wind was missing; made with look-a's parameters")
    return mpc


# ------------------------------------------------------------------ water

WATER_FNS = r"""
struct WbWater
{
    float hash(float2 c) { return frac(sin(dot(c, float2(127.1, 311.7))) * 43758.5453); }
    float vnoise(float2 q)
    {
        float2 c = floor(q); float2 u = frac(q); u = u * u * (3.0 - 2.0 * u);
        return lerp(lerp(hash(c), hash(c + float2(1, 0)), u.x), lerp(hash(c + float2(0, 1)), hash(c + float2(1, 1)), u.x), u.y);
    }
    // The surface's height (cm) at q (world cm): wind ripples, a little chop and the rings of fish. lost: the slope of
    // the waves too small for this pixel, handed to the roughness instead of drawn (no flicker far away).
    float height(float2 q, float t, float2 wd, float amp, float px, float fish, float rippleScale, inout float lost)
    {
        float h = 0.0;
        float2 wp = float2(-wd.y, wd.x);
        // ripples: crests across the wind, longer along the crest than across it, drifting downwind (noise, not
        // sines: no regular grid); three sizes, the small ones handed to the roughness where a pixel cannot hold them
        const float lam[3] = { 130.0, 58.0, 27.0 };
        [unroll] for (int i = 0; i < 3; ++i)
        {
            float l = lam[i] * rippleScale;
            float c = sqrt(981.0 * 6.2831853 / l) * 0.5;
            float2 r = float2(dot(q, wd) - c * t, dot(q, wp) * 0.38) / l + i * 17.3;
            float n = vnoise(r) + 0.5 * vnoise(r * 2.03 + 5.1) - 0.75;
            float vis = saturate(l / (px * 6.0) - 0.4);
            float a = l * 0.055 * amp;
            h += a * vis * n;
            lost += (1.0 - vis) * a * 6.2831853 / l * 0.5;
        }
        // a long low swell under it, its phase broken by noise
        float k = 6.2831853 / (300.0 * rippleScale);
        h += 300.0 * rippleScale * 0.0035 * amp * sin(dot(q, wd) * k - sqrt(981.0 * k) * 0.5 * t + 2.5 * vnoise(q / 900.0));
        // a fish now and then: a ring that spreads and fades in a few seconds, in one cell of 12 m out of many
        float2 cell = floor(q / 1200.0);
        if (hash(cell + 19.7) < fish)
        {
            float period = 18.0 + 30.0 * hash(cell + 3.1);
            float age = fmod(t + hash(cell + 7.7) * 100.0, period);
            float2 ctr = (cell + 0.25 + 0.5 * float2(hash(cell + 1.3), hash(cell + 5.9))) * 1200.0;
            float dd = length(q - ctr), r = age * 48.0;
            float env = exp(-pow((dd - r) / 26.0, 2.0)) * saturate(1.0 - age / 3.2) * step(age, 3.2);
            h += sin((dd - r) * 0.3) * env * 1.6 * saturate(14.0 / px);
        }
        return h;
    }
};
"""

WATER_CODE = WATER_FNS + r"""
WbWater W;
float2 wd = Wind.xy; float wl = length(wd); wd = wl > 1e-3 ? wd / wl : float2(1.0, 0.0);
float spd = saturate(Wind.z), gst = saturate(Wind.w);
float2 q = P.xy;
float px = max(length(ddx(P.xy)), length(ddy(P.xy))) + 0.01;
// gusts: soft patches of stronger ripples (cat's paws) travelling downwind
float2 gq = q / (GustM * 100.0) - wd * Tm * (2.0 + 6.0 * spd) / GustM;
float g = W.vnoise(gq) * 0.65 + W.vnoise(gq * 2.1 + 9.0) * 0.35;
float amp = (0.25 + 1.25 * spd) * lerp(1.0, smoothstep(0.25, 0.8, g) * 1.7, gst) * RippleStrength;
float open = saturate(VC.r);
float calm = lerp(Sheltered, 1.0, smoothstep(0.0, 0.45, open));   // the water by the bank lies in the lee: calmer
amp *= calm;
float fish = FishRate * saturate(open * 3.0 - 0.4);
float lost = 0.0;
float e = max(px * 0.6, 2.0);
float h0 = W.height(q, Tm, wd, amp, px, fish, RippleScale, lost);
float lx = 0.0, ly = 0.0;
float hx = W.height(q + float2(e, 0.0), Tm, wd, amp, px, fish, RippleScale, lx);
float hy = W.height(q + float2(0.0, e), Tm, wd, amp, px, fish, RippleScale, ly);
float3 n = normalize(float3(-(hx - h0) / e, -(hy - h0) / e, 1.0));
// depth: how far the land is (the game's per-corner value) and, near a bank, the real depth over the land under it
float landZ = VC.g * 2.0 * LevelCm;
float depth = P.z - landZ;
float sh = 1.0 - smoothstep(0.0, DeepAt, open);              // 1 in the shallows .. 0 out in the lake
float2 buv = (q + n.xy * Refract) / (BedMetres * 100.0);
float3 bed = lerp(1.0, Texture2DSample(BedTex, BedTexSampler, buv).rgb * BedInv, 1.5) * BedTint.rgb;
float2 cq = q / 140.0;
float cz = abs(W.vnoise(cq + float2(Tm * 0.11, Tm * 0.07)) - W.vnoise(cq * 1.37 + float2(5.0 - Tm * 0.09, 2.0 + Tm * 0.12)));
float caustic = pow(saturate(1.0 - cz * 3.0), 4.0) * saturate(30.0 / px);
// day water: a shore that wanders. Wet sand and pebbles reach out into the water in bays and spits a few metres
// across (noise), so the waterline no longer runs along the tile grid; the shallows and the foam line follow it.
// Lakes (vertex A 1) by how far the land is (R: their floor is level, so the depth says little); rivers (A 0) by the
// real depth over their bed (G). LakeSand / RiverSand 0: the grid's line as before.
float isRiver = 1.0 - step(0.5, VA);
float shN = W.vnoise(q / (ShoreScale * 100.0) + 2.7) * 0.6 + W.vnoise(q / (ShoreScale * 41.0) + 8.1) * 0.3 + W.vnoise(q / (ShoreScale * 13.0) + 1.9) * 0.1;
float shK = smoothstep(0.32, 0.72, shN);
float xL = open - (LakeSand * shK - 0.015);
float eL = max(0.004, px * 0.00004);
float sandL = (1.0 - smoothstep(-eL, eL, xL)) * step(0.001, LakeSand) * (1.0 - isRiver);
float dS = depth - RiverSand * shK * isRiver;
float eR = max(2.0, px * 0.04);
float sandR = (1.0 - smoothstep(-eR, eR, dS)) * step(0.001, RiverSand) * isRiver;
float sand = max(sandL, sandR);
float wetD = lerp(saturate(-xL / 0.05) * 18.0, -dS, isRiver);
float bedVis = max(max(sh * sh * BedAmount, 1.0 - smoothstep(4.0, 36.0, dS)), (1.0 - smoothstep(0.0, 0.06, xL)) * 0.8 * step(0.001, LakeSand) * (1.0 - isRiver));
float3 body = lerp(Shallow.rgb, Deep.rgb, smoothstep(0.05, 1.0, open));
float3 col = lerp(body, bed * BedWater.rgb * (1.0 + caustic * Caustics * sh), saturate(bedVis));
// soft reflections of the drifting clouds whose shadows cross the land (the same field as M_TileCloudShadow)
float2 cp = (q + CloudOffset.xy) / (CloudScale * 100.0) + Wind.xy * (0.6 + 2.0 * spd) * Tm * 0.01;
float cn = 0.0, ca = 0.55, cf = 1.0;
[unroll] for (int ci = 0; ci < 4; ++ci) { cn += ca * W.vnoise(cp * cf + ci * 3.7); ca *= 0.5; cf *= 2.03; }
float cloud = smoothstep(1.0 - CloudCover - 0.18, 1.0 - CloudCover + 0.18, cn);
col = lerp(col, CloudColor.rgb, cloud * CloudRefl * (1.0 - 0.6 * saturate(bedVis)));
// the foam line: where the water meets the bank, broken and lapping
float band = max(smoothstep(-6.0, 4.0, dS) * (1.0 - smoothstep(4.0, FoamWidth, dS)), (1.0 - smoothstep(0.0, 0.03, xL)) * smoothstep(-0.006, 0.0, xL) * step(0.001, LakeSand) * (1.0 - isRiver));
float fn = W.vnoise(q / 55.0 + float2(Tm * 0.13, -Tm * 0.09)) * 0.65 + W.vnoise(q / 21.0 - float2(Tm * 0.21, Tm * 0.05)) * 0.35;
float lap = 0.5 + 0.5 * sin(Tm * 0.9 + (q.x * 0.0021 + q.y * 0.0017));
float foam = band * smoothstep(0.35, 0.85, fn * 0.8 + lap * 0.3) * Foam * saturate(20.0 / px + 0.35);
Base = lerp(col, lerp(bed * 1.6, FoamColor.rgb, 0.6), saturate(foam));
// day water: white water down a rapid and spreading at its foot (the game's vertex B: 1 - how white; Way (UV1): the
// way down in world axes). Streaks combed out along the flow that run downstream, lumps that boil in place; far away
// they settle into a pale haze instead of flickering.
float rw = saturate(1.0 - VC.b) * RapidWhite;
float white = 0.0;
if (rw > 0.002)
{
    float2 fd = Way; float fl = length(fd); fd = fl > 1e-3 ? fd / fl : wd;
    float2 fp = float2(-fd.y, fd.x);
    float al = dot(q, fd), ac = dot(q, fp);
    float sp = RapidSpeed * max(fl, 0.3);
    float s1 = W.vnoise(float2(ac / RapidAcross, (al - Tm * sp) / RapidAlong));
    float s2 = W.vnoise(float2(ac / (RapidAcross * 0.5) + 7.1, (al - Tm * sp * 1.35) / (RapidAlong * 0.45) + 3.3));
    float s3 = W.vnoise(q / 38.0 + float2(Tm * 0.9, -Tm * 0.6));
    float wz = s1 * 0.5 + s2 * 0.3 + s3 * 0.2;
    white = smoothstep(0.66 - 0.45 * rw, 0.80 - 0.4 * rw, wz) * saturate(rw * 1.6);
    white = saturate(white + rw * RapidBase);
    white = lerp(white, saturate(rw * 0.75), saturate(px / 70.0));
    n = normalize(lerp(n, normalize(float3((s2 - 0.5) * 0.8, (s3 - 0.5) * 0.8, 1.0)), white));
}
float3 sandC = bed * ShoreTint.rgb * lerp(ShoreWet, 1.0, smoothstep(0.0, 18.0, wetD));
Base = lerp(Base, sandC, sand);
Base = lerp(Base, RapidColor.rgb, white);
// sun glints: ripples that tip towards a half vector pulled up towards the zenith sparkle (the true mirror image of the
// sun is rarely in view from the game camera); only on open, sunlit-side water, never on foam
float3 ls = normalize(L); ls = ls.z < 0.0 ? -ls : ls;            // towards the sun, whichever way the node gives it
float3 hv = normalize(normalize(ls + normalize(V)) + float3(0, 0, GlintLift));
float gl = pow(saturate(dot(n, hv)), GlintSharp) * GlintAmount * saturate(ls.z * 4.0) * (1.0 - saturate(foam * 2.0)) * saturate(open * 3.0) * smoothstep(0.2, 0.6, g);
Glint = gl * GlintColor.rgb;
Rough = min(Roughness * lerp(0.5, 1.0, calm) + lost * LostRough, MaxRough) + foam * 0.5;
Spec = lerp(SpecBank, Specular, smoothstep(0.0, 0.45, open)) * (1.0 - saturate(foam));
Glint *= (1.0 - white) * (1.0 - sand);
Glint += RapidColor.rgb * white * RapidGlow;
Rough = lerp(lerp(Rough, 0.85, sand), 0.7, white);
Spec = lerp(lerp(Spec, 0.3, sand), 0.35, white);
Metal = Metallic * (1.0 - white) * (1.0 - sand);
n = normalize(lerp(n, float3(0, 0, 1), sand * 0.7));
return n;
"""


def build_water(mpc):
    g = Graph(MATS, "M_LookWater")
    m = g.mat
    m.set_editor_property("tangent_space_normal", False)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    t = g.node(unreal.MaterialExpressionTime)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    wind = g.mpc(mpc, "Wind")
    shore = load(f"{TEXS}/T_tex_shore")
    bed = g.tex_object("BedTex", shore)
    inputs = [("P", wp), ("Tm", t), ("VC", vc), ("Wind", wind), ("BedTex", bed),
              ("BedInv", g.vector("BedInv", (1.0, 1.0, 1.0))), ("BedTint", g.vector("BedTint", (0.42, 0.37, 0.27))),
              ("BedWater", g.vector("BedWater", (0.55, 0.62, 0.48))), ("BedMetres", g.scalar("BedMetres", 3.0)),
              ("BedAmount", g.scalar("BedAmount", 0.14)), ("DeepAt", g.scalar("DeepAt", 0.12)),
              ("Shallow", g.vector("Shallow", (0.05, 0.135, 0.125))), ("Deep", g.vector("Deep", (0.015, 0.065, 0.15))),
              ("Refract", g.scalar("Refract", 30.0)), ("Caustics", g.scalar("Caustics", 0.22)),
              ("GustM", g.scalar("GustM", 45.0)), ("RippleStrength", g.scalar("RippleStrength", 1.0)), ("RippleScale", g.scalar("RippleScale", 1.0)),
              ("FishRate", g.scalar("FishRate", 0.22)), ("LevelCm", g.scalar("LevelCm", 500.0)),
              ("Foam", g.scalar("Foam", 0.45)), ("FoamWidth", g.scalar("FoamWidth", 40.0)), ("FoamColor", g.vector("FoamColor", (0.72, 0.74, 0.72))),
              ("CloudScale", g.scalar("CloudScale", 220.0)), ("CloudCover", g.scalar("CloudCover", 0.38)), ("CloudOffset", g.vector("CloudOffset", (-9000.0, 4000.0, 0.0))),
              ("CloudColor", g.vector("CloudColor", (0.22, 0.27, 0.30))), ("CloudRefl", g.scalar("CloudRefl", 0.22)),
              ("Roughness", g.scalar("Roughness", 0.06)), ("LostRough", g.scalar("LostRough", 0.25)), ("MaxRough", g.scalar("MaxRough", 0.14))]
    sun = g.node(unreal.MaterialExpressionSkyAtmosphereLightDirection)
    cam = g.node(unreal.MaterialExpressionCameraVectorWS)
    inputs += [("L", sun), ("V", cam), ("GlintLift", g.scalar("GlintLift", 2.9)), ("GlintSharp", g.scalar("GlintSharp", 1000.0)),
               ("GlintAmount", g.scalar("GlintAmount", 14.0)), ("GlintColor", g.vector("GlintColor", (1.0, 0.85, 0.6)))]
    inputs += [("Sheltered", g.scalar("Sheltered", 0.35)), ("SpecBank", g.scalar("SpecBank", 0.45)), ("Specular", g.scalar("Specular", 0.18))]
    # day water: the rapid's white water (Way: UV1, the way down) and the wandering shore; Metallic through the code
    way = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    inputs += [("VA", vc, "A"), ("Way", way), ("RapidWhite", g.scalar("RapidWhite", 1.0)), ("RapidSpeed", g.scalar("RapidSpeed", 320.0)),
               ("RapidAlong", g.scalar("RapidAlong", 240.0)), ("RapidAcross", g.scalar("RapidAcross", 40.0)),
               ("RapidBase", g.scalar("RapidBase", 0.25)), ("RapidGlow", g.scalar("RapidGlow", 0.0)),
               ("RapidColor", g.vector("RapidColor", (0.78, 0.81, 0.80))),
               ("LakeSand", g.scalar("LakeSand", 0.11)), ("RiverSand", g.scalar("RiverSand", 35.0)), ("ShoreScale", g.scalar("ShoreScale", 9.0)),
               ("ShoreTint", g.vector("ShoreTint", (1.25, 1.2, 1.1))), ("ShoreWet", g.scalar("ShoreWet", 0.62)),
               ("Metallic", g.scalar("Metallic", 0.0))]
    n = g.custom(WATER_CODE, inputs, output_type=F3, description="Water", outputs=[("Base", F3), ("Rough", F1), ("Glint", F3), ("Spec", F1), ("Metal", F1)])
    g.out(n, "Glint", MP.MP_EMISSIVE_COLOR)
    g.out(n, "Spec", MP.MP_SPECULAR)
    g.out(n, "", MP.MP_NORMAL)
    g.out(n, "Base", MP.MP_BASE_COLOR)
    g.out(n, "Rough", MP.MP_ROUGHNESS)
    # look-c: part metal, so the water is mostly a mirror of the sky, the far bank's trees, the bridge and the trains
    # (a plain dielectric reflects 3 % from the game camera's angle: the lit water body drowned every reflection)
    g.out(n, "Metal", MP.MP_METALLIC)
    return g.finish()


# ------------------------------------------------------------------ sprites

def build_sprite(default_tex):
    g = Graph(MATS, "M_LookSprite")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    # lit per pixel like a surface facing up (the game gives the quads an upward normal): the translucency lighting
    # volume only reaches a few tens of metres from the camera, and the camera is hundreds of metres away
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    m.set_editor_property("two_sided", True)
    tex = g.tex_param("Tex", default_tex, SS.SAMPLERTYPE_LINEAR_GRAYSCALE)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    fade = g.node(unreal.MaterialExpressionDepthFade)
    fade.set_editor_property("fade_distance_default", 150.0)
    fd = g.scalar("SoftCm", 150.0)
    g.link(fd, "", fade, "FadeDistance")
    one = g.const(1.0)
    g.link(one, "", fade, "Opacity")
    op = g.custom("return saturate(pow(saturate(T * Gain), Curve) * A * Strength * F);",
                  [("T", tex, "R"), ("A", vc, "A"), ("F", fade), ("Gain", g.scalar("Gain", 1.15)), ("Curve", g.scalar("Curve", 1.0)), ("Strength", g.scalar("Strength", 1.0))],
                  output_type=F1, description="Opacity")
    g.out(op, "", MP.MP_OPACITY)
    base = g.custom("return V.rgb * Tint.rgb;", [("V", vc), ("Tint", g.vector("Tint", (0.9, 0.9, 0.92)))], description="Base")
    g.out(base, "", MP.MP_BASE_COLOR)
    # hero (the steam as a volume): the game bends the quads' normals out towards the rim like a ball's (steam.round), so
    # the real sun lights one side and leaves the other in shade; the sheet's own lumps bump that normal (Bump, in cm of
    # height for the sheet's full brightness; screen-derivative bump, no tangents needed); the glow, the light the shaded
    # side keeps, is a sky above and a dimmer ground below (AmbHigh, AmbLow). Bump 0 and both ambients 1: the old sprite.
    m.set_editor_property("tangent_space_normal", False)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    try:
        wp.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    except Exception as e:  # noqa: BLE001
        log(f"hero: camera-relative world position not set ({e})")
    nrm = g.custom("""float3 n = normalize(N);
if (Bump <= 0.0) return n;
float3 dpx = ddx(P), dpy = ddy(P);
float hx = ddx(H) * Bump, hy = ddy(H) * Bump;
float3 r1 = cross(dpy, n), r2 = cross(n, dpx);
float det = dot(dpx, r1);
float3 gr = sign(det) * (hx * r1 + hy * r2);
return normalize(abs(det) * n - gr);""",
                   [("N", vn), ("P", wp), ("H", tex, "R"), ("Bump", g.scalar("Bump", 0.0))], description="Normal")
    g.out(nrm, "", MP.MP_NORMAL)
    em = g.custom("return V.rgb * Tint.rgb * Glow * lerp(AmbLow.rgb, AmbHigh.rgb, saturate(0.5 + 0.5 * normalize(N).z));",
                  [("V", vc), ("Tint", g.vector("Tint", (0.9, 0.9, 0.92))), ("Glow", g.scalar("Glow", 0.0)), ("N", vn),
                   ("AmbHigh", g.vector("AmbHigh", (1.0, 1.0, 1.0))), ("AmbLow", g.vector("AmbLow", (1.0, 1.0, 1.0)))], description="Glow")
    g.out(em, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_sprite_shadow(default_tex):
    g = Graph(MATS, "M_LookSpriteShadow")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MODULATE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    tex = g.tex_param("Tex", default_tex, SS.SAMPLERTYPE_LINEAR_GRAYSCALE)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    fade = g.node(unreal.MaterialExpressionDepthFade)
    g.link(g.scalar("SoftCm", 120.0), "", fade, "FadeDistance")
    g.link(g.const(1.0), "", fade, "Opacity")
    c = g.custom("float a = saturate(saturate(T * 1.2) * A * Strength * F); return lerp(float3(1, 1, 1), Tint.rgb, a);",
                 [("T", tex, "R"), ("A", vc, "A"), ("F", fade), ("Strength", g.scalar("Strength", 1.0)), ("Tint", g.vector("Tint", (0.55, 0.58, 0.66)))],
                 output_type=F3, description="Shade")
    g.out(c, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


# ------------------------------------------------------------------ small life

def build_small_life(sheet):
    """Butterflies and leaves: a colour sheet on magenta (GPT image), keyed out here; masked with temporal dither so
    they fade in and out without a pop and need no sorting; lit as a surface facing up. Vertex colour: tint, alpha."""
    g = Graph(MATS, "M_LookSmallLife")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    tex = g.tex_param("Tex", sheet, SS.SAMPLERTYPE_COLOR)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    key = g.custom("float k = smoothstep(0.35, 0.6, length(T.rgb - float3(1.0, 0.0, 1.0))); return k * A;",
                   [("T", tex, "RGB"), ("A", vc, "A")], output_type=F1, description="Key")
    fn = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
    if fn is not None:
        dither = g.node(unreal.MaterialExpressionMaterialFunctionCall)
        dither.set_material_function(fn)
        any(MEL.connect_material_expressions(key, "", dither, name) for name in ("Alpha Threshold", "AlphaThreshold", "Alpha"))
        g.out(dither, "", MP.MP_OPACITY_MASK)
    else:
        g.out(key, "", MP.MP_OPACITY_MASK)
    g.out(g.custom("return T.rgb * V.rgb;", [("T", tex, "RGB"), ("V", vc)], description="Base"), "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.85), "", MP.MP_ROUGHNESS)
    return g.finish()


LOOK_EXPORT = os.path.join(os.environ.get("TTD_EXPORT", r"C:\ttd\export"), "look")


def build_bird():
    """The gull: vertex colour x Tint, its wings flapped by world position offset: the further a vertex is from the
    body (local |Y|), the more it moves up and down. Per-instance custom data 0: the flap's phase, 1: how hard it flaps
    (0 = gliding)."""
    g = Graph(MATS, "M_LookBird")
    m = g.mat
    m.set_editor_property("used_with_instanced_static_meshes", True)
    lp = g.node(unreal.MaterialExpressionLocalPosition)
    t = g.node(unreal.MaterialExpressionTime)
    ph = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=0.0)
    amt = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=1, const_default_value=1.0)
    off = g.custom("float w = saturate((abs(L.y) - 5.0) / 53.0); float f = sin(Tm * Rate + Ph) * A;"
                   " return float3(-abs(f) * w * 4.0, 0.0, pow(w, 1.3) * Lift * f);",
                   [("L", lp), ("Tm", t), ("Ph", ph), ("A", amt), ("Rate", g.scalar("Rate", 8.0)), ("Lift", g.scalar("Lift", 30.0))], description="Flap")
    tr = g.node(unreal.MaterialExpressionTransform)
    tr.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    tr.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(off, "", tr, "")
    g.out(tr, "", MP.MP_WORLD_POSITION_OFFSET)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    g.out(g.custom("return V.rgb * Tint.rgb;", [("V", vc), ("Tint", g.vector("Tint", (0.85, 0.85, 0.84)))], description="Base"), "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.8), "", MP.MP_ROUGHNESS)
    return g.finish()


def import_life(bird):
    from ue_lib import import_file
    glb = os.path.join(LOOK_EXPORT, "life_gull.glb")
    if not os.path.exists(glb):
        log(f"look-b: MISSING {glb}")
        return
    tmp = f"{ROOT}/_import/life_gull"
    if EAL.does_directory_exist(tmp):
        EAL.delete_directory(tmp)
    meshes = [a for a in import_file(glb, tmp) if isinstance(a, unreal.StaticMesh)]
    if not meshes:
        log("look-b: life_gull import failed")
        return
    dest = f"{ROOT}/Life/SM_life_gull"
    if EAL.does_asset_exist(dest):
        EAL.delete_asset(dest)
    EAL.rename_asset(meshes[0].get_path_name().split(".")[0], dest)
    EAL.delete_directory(tmp)
    mesh = unreal.load_asset(dest)
    for i in range(len(mesh.get_editor_property("static_materials"))):
        mesh.set_material(i, bird)
    EAL.save_loaded_asset(mesh)
    log(f"look-b: imported {dest}, {mesh.get_num_triangles(0)} tris")


def main(args):
    mpc = wind_collection()
    textures = {}
    for job in ("b_steam_puffs", "b_cloud_wisps", "b_small_life"):
        p = os.path.join(ART, "2d", "look2", job, job + ".png")
        if os.path.exists(p):
            textures[job] = import_texture(p, TEXS, "T_look_" + job[2:], "color" if job == "b_small_life" else "gray")
        else:
            log(f"look-b: MISSING texture {p}")
    water = build_water(mpc)
    import json
    with open(os.path.join(ART, "2d", "tiles", "tex_stats.json"), encoding="utf-8") as f:
        st = json.load(f)
    make_instance(water, MATS, "MI_Water", vectors={"BedInv": tuple(1.0 / max(c, 1e-3) for c in st["tex_shore"])})
    sheet = textures.get("b_steam_puffs")
    sprite = build_sprite(sheet)
    shadow = build_sprite_shadow(sheet)
    if "b_steam_puffs" in textures:
        # hero: grey-white, never paper white; a soft rim (Curve) so overlapping puffs merge into billows
        make_instance(sprite, MATS, "MI_LookSteam", scalars={"SoftCm": 120.0, "Gain": 1.2, "Curve": 1.25, "Strength": 1.0, "Glow": 0.32, "Bump": 22.0},
                      vectors={"Tint": (0.86, 0.86, 0.88), "AmbHigh": (0.92, 0.97, 1.08), "AmbLow": (0.5, 0.52, 0.56)},
                      textures={"Tex": textures["b_steam_puffs"]})
        make_instance(shadow, MATS, "MI_LookSteamShadow", scalars={"SoftCm": 150.0, "Strength": 1.0}, textures={"Tex": textures["b_steam_puffs"]})
    if "b_cloud_wisps" in textures:
        make_instance(sprite, MATS, "MI_LookWisp", scalars={"SoftCm": 4000.0, "Gain": 2.2, "Curve": 1.0, "Strength": 1.0, "Glow": 0.8},
                      vectors={"Tint": (0.95, 0.95, 0.96)}, textures={"Tex": textures["b_cloud_wisps"]})
    import_life(build_bird())
    if "b_small_life" in textures:
        build_small_life(textures["b_small_life"])
    log("=== LOOK_ASSETS_OK")


main(sys.argv[1:])
