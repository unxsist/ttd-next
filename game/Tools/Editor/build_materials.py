"""Builds every material the game uses under /Game/Generated/Materials. Rerunnable, headless.

  MPC_Season            the one parameter collection the season value is published through
  MF_SeasonSurface_*    shared function: snow on upward faces (every opaque master material)
  MF_SeasonFoliage_*    shared function: leaf tint, blossom, leaf fall
                        (the suffix is the build time: see STAMP below)
  M_Terrain             the land: ground kinds from the kind map, crops by season, banks, rock
  M_Water               river and pond: single layer water, moving ripples
  MI_Cloud              the volumetric cloud layer
  M_Asset, M_AssetNoSnow, M_Glass, M_Foliage, M_Emit    masters for imported assets (slot prefixes)
  MPC_Weather, MF_Weathering_*   the weathering layer of the opaque and glass masters (wb_weather.py)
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
import wb_hlsl  # noqa: E402
import wb_weather  # noqa: E402

S = unreal.MaterialSamplerType
WORLD = os.path.join(TEXTURE_DIR, "world")
# The shared functions get a new asset name on every build. Rebuilding a material function in
# place (deleting its nodes and adding new ones) leaves stale nodes behind that the materials
# then call: "Custom material SeasonSurface missing input 1". Deleting the old asset first is
# not reliable either (headless delete fails; the file may be held open by a running game).
# A fresh name always works; old ones are removed by Tools/Pc/build-materials.ps1 when it can.
STAMP = time.strftime("%m%d_%H%M%S")

# The terrain's texture layers, in array-slice order. A missing texture falls back to the one after "or".
TERRAIN_SLICES = [
    ("GRASS_A", "grass_flock_a"), ("GRASS_B", "grass_flock_b"), ("MEADOW", "meadow_flowers"), ("PASTURE", "pasture"),
    ("PLOUGHED", "field_ploughed"), ("WHEAT_GREEN", "field_wheat_green"), ("WHEAT_GOLD", "field_wheat_gold"),
    ("RAPESEED", "field_rapeseed"), ("STUBBLE", "field_stubble"), ("LANE", "soil_lane"), ("COBBLE", "cobblestone"),
    ("BANK", "river_bank"), ("ROCK", "rock_cliff"), ("FOREST", "forest_floor"), ("SNOW", "snow"),
    ("PAVING", "paving_flagstone or cobblestone"), ("GRAVEL", "ballast_fine or river_bank"),
]


def world_index():
    path = os.path.join(WORLD, "index.json")
    if not os.path.exists(path):
        raise RuntimeError(f"no world texture library at {WORLD}: run art/tools/world_build.sh")
    return {e["name"]: e for e in json.load(open(path))["textures"]}


def build_mpc():
    mpc, _ = get_or_create("MPC_Season", MAT, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars = {"Season": 0.0, "Snow": 0.0, "Leaf": 1.0, "Blossom": 0.0, "Flowers": 1.0, "GrassDry": 0.0, "CropGrowth": 1.0,
               "CropRipe": 0.0, "Stubble": 0.0, "RapeBloom": 1.0, "WindTime": 0.0, "WindStrength": 1.0}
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
# Terrain

def build_terrain_arrays(index):
    """Imports the terrain textures and packs them into three texture arrays. Returns (arrays, covers)."""
    sources = {"albedo": [], "normal": [], "orm": []}
    covers = []
    for define, spec in TERRAIN_SLICES:
        names = [n.strip() for n in spec.split(" or ")]
        name = next((n for n in names if n in index and os.path.exists(os.path.join(WORLD, n, "albedo.png"))), None)
        if name is None:
            raise RuntimeError(f"terrain texture missing: {spec}")
        if name != names[0]:
            log(f"terrain slice {define}: '{names[0]}' is not made yet, using '{name}' as a placeholder")
        dest = f"{TEX}/World/{name}"
        d = import_texture(os.path.join(WORLD, name, "albedo.png"), dest, f"T_{name}_D", "color")
        # Normals keep the library's OpenGL green: the terrain shader maps them to map axes itself.
        n = import_texture(os.path.join(WORLD, name, "normal.png"), dest, f"T_{name}_N", "normal", flip_green=False)
        o = import_texture(os.path.join(WORLD, name, "orm.png"), dest, f"T_{name}_ORM", "mask")
        sources["albedo"].append(d)
        sources["normal"].append(n)
        sources["orm"].append(o)
        covers.append(tuple(index[name]["covers_m"]))
    arrays = {}
    C = unreal.TextureCompressionSettings
    for kind, asset_name, comp, srgb in (("albedo", "TA_TerrainD", C.TC_DEFAULT, True), ("normal", "TA_TerrainN", C.TC_NORMALMAP, False), ("orm", "TA_TerrainORM", C.TC_MASKS, False)):
        arr, _ = get_or_create(asset_name, TEX, unreal.Texture2DArray, unreal.Texture2DArrayFactory())
        arr.set_editor_property("source_textures", sources[kind])
        arr.set_editor_property("compression_settings", comp)
        arr.set_editor_property("srgb", srgb)
        EAL.save_loaded_asset(arr)
        arrays[kind] = arr
        log(f"texture array {asset_name}: {len(sources[kind])} slices")
    return arrays, covers


def terrain_code(covers):
    defines = "\n".join(f"#define S_{d} {i}.0" for i, (d, _) in enumerate(TERRAIN_SLICES))
    n = len(TERRAIN_SLICES)
    cover = ", ".join(f"float2({c[0]:.4f}, {c[1]:.4f})" for c in covers)
    return wb_hlsl.FN + defines + f"\nconst float2 COVER[{n}] = {{ {cover} }};\n" + r"""
// ---- where are we: map metres, x east, y north
float2 m = float2(WP.x, -WP.y) * 0.01;
float2 mdx = ddx(m), mdy = ddy(m);
float px = max(length(mdx), length(mdy));          // metres per pixel

// ---- the kind map: four texels around the position, nudged by noise so borders wander like real field edges
int maxi = int(KindRect.w) - 1;
float2 t0 = (WP.xy - KindRect.xy) * KindRect.z * KindRect.w;
float built = KindMap.Load(int3(clamp(int2(floor(t0)), 0, maxi), 0)).a;
float2 warp = float2(fn.noise(m * 0.09) - 0.5, fn.noise(m * 0.09 + 37.0) - 0.5) * 1.8
            + float2(fn.noise(m * 0.9 + 11.0) - 0.5, fn.noise(m * 0.9 + 71.0) - 0.5) * 0.55;
warp *= saturate(1.0 - built * 1.5);
float2 t = t0 + warp * float2(1.0, -1.0) * 100.0 * KindRect.z * KindRect.w - 0.5;
int2 ti = int2(floor(t));
float2 tf = t - floor(t);
float4 kk[4];
kk[0] = KindMap.Load(int3(clamp(ti, 0, maxi), 0));
kk[1] = KindMap.Load(int3(clamp(ti + int2(1, 0), 0, maxi), 0));
kk[2] = KindMap.Load(int3(clamp(ti + int2(0, 1), 0, maxi), 0));
kk[3] = KindMap.Load(int3(clamp(ti + int2(1, 1), 0, maxi), 0));
float ws[4] = { (1.0 - tf.x) * (1.0 - tf.y), tf.x * (1.0 - tf.y), (1.0 - tf.x) * tf.y, tf.x * tf.y };
float sd = ((kk[0].b * ws[0] + kk[1].b * ws[1] + kk[2].b * ws[2] + kk[3].b * ws[3]) * 255.0 - 128.0) / 7.9;   // metres to the shore, negative in water
float ids[4];
for (int q = 0; q < 4; q++) { ids[q] = round(kk[q].r * 255.0) * 256.0 + round(kk[q].g * 255.0); }
for (int a = 1; a < 4; a++)
{
    for (int b = 0; b < a; b++)
    {
        if (ids[a] == ids[b]) { ws[b] += ws[a]; ws[a] = 0.0; break; }
    }
}
float wsum = 0.0;
for (int q2 = 0; q2 < 4; q2++) { ws[q2] = pow(ws[q2], 5.0); wsum += ws[q2]; }

// ---- slow noises shared by everything
float patch = 0.6 * fn.fbm(m / 17.0) + 0.4 * fn.fbm(m / 4.7 + 9.0);   // tone patches in the flock
float mac1 = fn.fbm(m / 47.0 + 3.7);
float mac2 = fn.fbm(m / 8.3 + 15.1);
float harvest = fn.noise(m / 31.0 + 5.0) * 0.5 + fn.noise(m / 7.0) * 0.2;   // fields are cut and sown strip by strip

float3 col = 0.0;
float2 nrm = 0.0;        // normal detail in map axes (east, north)
float3 orm = 0.0;
float veg = 0.0;         // how much of this pixel is growing green (takes the seasonal grass tint)
float crop = 0.0;        // how much is a worked field
float2 rowDir = 0.0;     // which way its rows run (map axes), weighted
float wmax = 0.0;        // the largest layer weight: below 1 at a border between two kinds of ground

for (int L = 0; L < 4; L++)
{
    float w = ws[L] / wsum;
    if (w < 0.004) { continue; }
    int kind = int(floor(ids[L] / 256.0 + 0.01));
    int var = int(ids[L] - float(kind) * 256.0 + 0.01);
    int rows = var & 3;
    int stage = (var >> 2) & 3;
    float tone = float(var >> 4) / 15.0;

    // Up to four texture entries per layer: slice, weight, tint.
    float es[4] = { S_GRASS_A, S_GRASS_A, S_GRASS_A, S_GRASS_A };
    float ew[4] = { 1.0, 0.0, 0.0, 0.0 };
    float3 et[4] = { float3(1, 1, 1), float3(1, 1, 1), float3(1, 1, 1), float3(1, 1, 1) };
    float isVeg = 0.0, hasRows = 0.0;

    // Crops: standing or cut, by the season (or pinned by the tile's stage bits).
    float grow = CropGrowth, ripe = CropRipe, stub = Stubble, bloom = RapeBloom;
    if (stage == 1) { grow = 1.0; ripe = 0.0; bloom = 0.0; }
    if (stage == 2) { grow = 1.0; ripe = 1.0; bloom = 1.0; }
    if (stage == 3) { grow = 0.0; stub = 1.0; }
    float th = 0.18 + 0.64 * frac(harvest + tone * 0.37);
    float standing = smoothstep(th - 0.10, th + 0.10, grow);
    float cutStub = smoothstep(th - 0.12, th + 0.12, stub);
    float fieldTone = lerp(0.86, 1.12, tone);

    if (kind == 0)        // grass: two tones of flock in soft patches
    {
        es[0] = S_GRASS_A; es[1] = S_GRASS_B; ew[1] = smoothstep(0.43, 0.57, patch); ew[0] = 1.0 - ew[1]; isVeg = 1.0;
    }
    else if (kind == 1)   // meadow: flowers in season, long grass otherwise
    {
        es[0] = S_MEADOW; es[1] = S_GRASS_B; ew[0] = saturate(Flowers * 1.2 - patch * 0.4 + 0.2); ew[1] = 1.0 - ew[0]; isVeg = 1.0;
        et[1] = float3(1.08, 1.06, 0.92);
    }
    else if (kind == 2)   // pasture: short grazed turf
    {
        es[0] = S_PASTURE; es[1] = S_GRASS_A; ew[1] = smoothstep(0.55, 0.75, patch) * 0.6; ew[0] = 1.0 - ew[1]; isVeg = 1.0;
    }
    else if (kind == 3)   // cereal
    {
        hasRows = 1.0;
        es[0] = S_WHEAT_GREEN; ew[0] = standing * (1.0 - ripe); et[0] = float3(1, 1, 1) * fieldTone;
        es[1] = S_WHEAT_GOLD;  ew[1] = standing * ripe;         et[1] = float3(1, 1, 1) * fieldTone;
        es[2] = S_STUBBLE;     ew[2] = (1.0 - standing) * cutStub;         et[2] = float3(1, 1, 1) * fieldTone;
        es[3] = S_PLOUGHED;    ew[3] = (1.0 - standing) * (1.0 - cutStub); et[3] = float3(1, 1, 1) * fieldTone;
    }
    else if (kind == 4)   // rapeseed: yellow in flower, then a dull green, then cut
    {
        hasRows = 1.0;
        es[0] = S_RAPESEED;    ew[0] = standing * bloom;         et[0] = float3(1, 1, 1) * lerp(0.94, 1.06, tone);
        es[1] = S_WHEAT_GREEN; ew[1] = standing * (1.0 - bloom); et[1] = float3(0.78, 0.88, 0.62) * fieldTone;
        es[2] = S_STUBBLE;     ew[2] = (1.0 - standing) * cutStub;         et[2] = float3(0.92, 0.90, 0.82) * fieldTone;
        es[3] = S_PLOUGHED;    ew[3] = (1.0 - standing) * (1.0 - cutStub); et[3] = float3(1, 1, 1) * fieldTone;
    }
    else if (kind == 5)   // roots: dark green rows, then bare earth
    {
        hasRows = 1.0;
        es[0] = S_WHEAT_GREEN; ew[0] = standing;       et[0] = float3(0.62, 0.86, 0.66) * fieldTone;
        es[1] = S_PLOUGHED;    ew[1] = 1.0 - standing; et[1] = float3(0.94, 0.96, 1.0) * fieldTone;
    }
    else if (kind == 6) { hasRows = 1.0; es[0] = S_PLOUGHED; et[0] = float3(1, 1, 1) * fieldTone; }
    else if (kind == 7)   // woodland floor: litter in deep shade, moss and thin grass where light gets in
    {
        es[0] = S_FOREST; et[0] = float3(0.50, 0.52, 0.38);
        es[1] = S_GRASS_B; et[1] = float3(0.62, 0.70, 0.52); ew[1] = smoothstep(0.40, 0.62, patch) * 0.6; ew[0] = 1.0 - ew[1];
    }
    else if (kind == 8) { es[0] = S_ROCK; }
    else if (kind == 9) { es[0] = S_BANK; et[0] = float3(1.22, 1.16, 1.02); }
    else if (kind == 10) { es[0] = S_BANK; et[0] = float3(0.62, 0.66, 0.58); }
    else if (kind == 11) { es[0] = S_COBBLE; }
    else if (kind == 12) { es[0] = S_LANE; }
    else if (kind == 13) { es[0] = S_PAVING; et[0] = float3(1.10, 1.08, 1.04); }
    else if (kind == 14) { es[0] = S_GRAVEL; et[0] = float3(0.88, 0.88, 0.90); }
    else                  // garden: lawn with flowers
    {
        es[0] = S_GRASS_A; es[1] = S_MEADOW; ew[1] = smoothstep(0.45, 0.6, mac2) * Flowers; ew[0] = 1.0 - ew[1]; isVeg = 1.0;
    }

    // Rows run along the texture's V. Tile bits: 0 rows east-west, 1 north-south, 2 and 3 diagonal.
    float ang = hasRows > 0.5 ? (rows == 0 ? 1.5708 : (rows == 1 ? 0.0 : (rows == 2 ? 0.7854 : -0.7854))) : 0.0;
    float2 ax = float2(cos(ang), sin(ang));          // texture U in map axes
    float2 ay = float2(-sin(ang), cos(ang));         // texture V in map axes

    for (int e = 0; e < 4; e++)
    {
        float wgt = ew[e] * w;
        if (wgt < 0.003) { continue; }
        float2 cv = COVER[int(es[e])];
        float2 uv = float2(dot(m, ax), dot(m, ay)) / cv;
        float2 ux = float2(dot(mdx, ax), dot(mdx, ay)) / cv, uy = float2(dot(mdy, ax), dot(mdy, ay)) / cv;
        float3 c = TexD.SampleGrad(TexDSampler, float3(uv, es[e]), ux, uy).rgb;
        if (hasRows < 0.5)
        {
            // Even textures are sampled a second time, larger and turned, so no grid of repeats shows from far.
            float2 bx = float2(0.8387, 0.5446), by = float2(-0.5446, 0.8387);
            float2 uv2 = float2(dot(m, bx), dot(m, by)) / (cv * 3.37);
            float3 c2 = TexD.SampleGrad(TexDSampler, float3(uv2, es[e]), float2(dot(mdx, bx), dot(mdx, by)) / (cv * 3.37), float2(dot(mdy, bx), dot(mdy, by)) / (cv * 3.37)).rgb;
            c = lerp(c, c2, 0.45);
        }
        float2 nn = TexN.SampleGrad(TexNSampler, float3(uv, es[e]), ux, uy).rg * 2.0 - 1.0;
        float3 o = TexO.SampleGrad(TexOSampler, float3(uv, es[e]), ux, uy).rgb;
        col += c * et[e] * wgt;
        nrm += (nn.x * ax + nn.y * ay) * wgt;
        orm += o * wgt;
    }
    veg += isVeg * w;
    crop += hasRows * w;
    rowDir += ay * (hasRows * w);
    wmax = max(wmax, w);
}

// ---- the marks of work: drill lines and tramlines in the crops, seen from far as faint bands
if (crop > 0.01)
{
    float2 rd = normalize(rowDir + float2(1e-4, 0.0));
    float across = dot(m, float2(-rd.y, rd.x));
    float band = sin(across * (6.2832 / 3.2)) * 0.5 + sin(across * (6.2832 / 12.8) + 1.3) * 0.5;
    float wander = fn.noise(m / 6.0) - 0.5;
    col *= 1.0 + (band * 0.045 + wander * 0.05) * crop * saturate(px * 12.0);
}

// ---- growing things: tone patches, a slow warm and cool drift, the season's tint, drying out
float3 vegCol = col * (0.90 + 0.22 * mac1) * (0.95 + 0.10 * mac2);
if (veg > 0.01)
{
    // From far away the flock's grain is smaller than a pixel and grass would go flat. The same
    // texture, read seven times larger and compared with its own average, gives the mottle back.
    float2 bx = float2(0.9063, -0.4226), by = float2(0.4226, 0.9063);
    float2 uvb = float2(dot(m, bx), dot(m, by)) / (COVER[int(S_GRASS_B)] * 7.3);
    float3 big = TexD.SampleGrad(TexDSampler, float3(uvb, S_GRASS_B), float2(dot(mdx, bx), dot(mdx, by)) / (COVER[int(S_GRASS_B)] * 7.3), float2(dot(mdy, bx), dot(mdy, by)) / (COVER[int(S_GRASS_B)] * 7.3)).rgb;
    float3 avg = TexD.SampleLevel(TexDSampler, float3(uvb, S_GRASS_B), 7.0).rgb;
    float mottle = dot(big, float3(0.3, 0.55, 0.15)) / max(dot(avg, float3(0.3, 0.55, 0.15)), 0.02);
    vegCol *= lerp(1.0, clamp(mottle, 0.6, 1.5), 0.55 * saturate(px * 14.0));
}
vegCol = lerp(vegCol, vegCol * float3(1.10, 1.03, 0.78), saturate((mac2 - 0.42) * 2.2) * 0.55);
vegCol *= GrassTint;
float lum = dot(vegCol, float3(0.3, 0.55, 0.15));
vegCol = lerp(vegCol, lum * float3(1.32, 1.12, 0.62), GrassDry * 0.55);
float3 soilCol = col * (0.90 + 0.20 * mac1);
col = lerp(soilCol, vegCol, veg);

// ---- verges: along a border between two kinds of ground nobody mows or ploughs; ranker, darker growth
float verge = saturate((1.0 - wmax) * 2.4) * saturate(1.0 - built) * (0.55 + 0.9 * fn.noise(m * 0.8 + 3.0));
col = lerp(col, col * float3(0.70, 0.80, 0.62), verge * 0.55 * saturate(veg + crop));

// ---- the water's edge: a strip of bank, darker where wet, the bed below
float bankN = fn.noise(m * 0.63) - 0.5;
float bank = smoothstep(1.0, 0.0, sd + bankN * 0.9);
if (bank > 0.01)
{
    float2 uv = m / COVER[int(S_BANK)];
    float3 c = TexD.SampleGrad(TexDSampler, float3(uv, S_BANK), mdx / COVER[int(S_BANK)], mdy / COVER[int(S_BANK)]).rgb;
    float2 nn = TexN.SampleGrad(TexNSampler, float3(uv, S_BANK), mdx / COVER[int(S_BANK)], mdy / COVER[int(S_BANK)]).rg * 2.0 - 1.0;
    float3 o = TexO.SampleGrad(TexOSampler, float3(uv, S_BANK), mdx / COVER[int(S_BANK)], mdy / COVER[int(S_BANK)]).rgb;
    col = lerp(col, c * float3(1.06, 1.02, 0.94), bank);
    nrm = lerp(nrm, nn, bank);
    orm = lerp(orm, o, bank);
    veg *= 1.0 - bank;
}
float wet = smoothstep(0.20, -0.30, sd + bankN * 0.3);
col *= lerp(float3(1, 1, 1), float3(0.62, 0.66, 0.60), wet);
orm.g = lerp(orm.g, 0.35, wet * 0.8);

// ---- steep ground is rock
float slope = 1.0 - VN.z;
float rock = smoothstep(0.085, 0.15, slope + (fn.noise(m * 0.9) - 0.5) * 0.05);
if (rock > 0.01)
{
    float2 uv = m / COVER[int(S_ROCK)];
    float3 c = TexD.SampleGrad(TexDSampler, float3(uv, S_ROCK), mdx / COVER[int(S_ROCK)], mdy / COVER[int(S_ROCK)]).rgb;
    float2 nn = TexN.SampleGrad(TexNSampler, float3(uv, S_ROCK), mdx / COVER[int(S_ROCK)], mdy / COVER[int(S_ROCK)]).rg * 2.0 - 1.0;
    float3 o = TexO.SampleGrad(TexOSampler, float3(uv, S_ROCK), mdx / COVER[int(S_ROCK)], mdy / COVER[int(S_ROCK)]).rgb;
    col = lerp(col, c * float3(0.80, 0.78, 0.74), rock);
    nrm = lerp(nrm, nn, rock);
    orm = lerp(orm, o, rock);
    veg *= 1.0 - rock;
}

// ---- normal: the texture detail laid onto the land's own normal (north is Unreal -Y)
float strength = NormalStrength * saturate(1.6 - px * 6.0);     // fades before it can shimmer
ONormal = normalize(float3(VN.x - nrm.x * strength, VN.y + nrm.y * strength, VN.z));
ORough = saturate(orm.g);
OAO = lerp(1.0, orm.r, 0.8);
OVeg = veg;
OSnowScale = saturate(sd * 2.5 + 0.1);          // no snow under the water
return saturate(col);
"""


def build_terrain(mpc, season_surface, arrays, covers):
    g = Graph(MAT, "M_Terrain", tangent_space_normal=False, used_with_static_lighting=False)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    kind_map = g.tex_object("KindMap", unreal.load_asset("/Engine/EngineResources/Black"), S.SAMPLERTYPE_LINEAR_COLOR)
    kind_rect = g.vector("KindRect", (0, 0, 1e-6, 2048))
    td = g.tex_object("TerrainD", arrays["albedo"], S.SAMPLERTYPE_COLOR)
    tn = g.tex_object("TerrainN", arrays["normal"], S.SAMPLERTYPE_NORMAL)
    to = g.tex_object("TerrainORM", arrays["orm"], S.SAMPLERTYPE_MASKS)
    inputs = [("WP", wp), ("VN", vn), ("KindMap", kind_map), ("KindRect", kind_rect, "RGBA"), ("TexD", td), ("TexN", tn), ("TexO", to),
              ("GrassTint", g.mpc(mpc, "GrassTint")), ("GrassDry", g.mpc(mpc, "GrassDry")), ("CropGrowth", g.mpc(mpc, "CropGrowth")),
              ("CropRipe", g.mpc(mpc, "CropRipe")), ("Stubble", g.mpc(mpc, "Stubble")), ("RapeBloom", g.mpc(mpc, "RapeBloom")),
              ("Flowers", g.mpc(mpc, "Flowers")), ("NormalStrength", g.scalar("NormalStrength", 1.0))]
    c = g.custom(terrain_code(covers), inputs, F3, "Terrain", outputs=[("ONormal", F3), ("ORough", F1), ("OAO", F1), ("OVeg", F1), ("OSnowScale", F1)])
    season = g.call(season_surface, {"BaseColor": (c, "return"), "Roughness": (c, "ORough"), "Normal": (c, "ONormal"), "SmoothNormal": vn,
                                     "SnowScale": (c, "OSnowScale")})
    g.out(season, "BaseColor", MP.MP_BASE_COLOR)
    g.out(season, "Roughness", MP.MP_ROUGHNESS)
    g.out(season, "Normal", MP.MP_NORMAL)
    g.out(c, "OAO", MP.MP_AMBIENT_OCCLUSION)
    g.out(g.scalar("Specular", 0.25), "", MP.MP_SPECULAR)
    return g.finish()


# ------------------------------------------------------------------------------------------
# Water

WATER = wb_hlsl.FN + r"""
// Poured resin that moves: a few trains of low ripples drifting with the current, each bent by slow
// noise so nothing repeats. Ripples smaller than a few pixels fade out instead of shimmering.
float2 m = float2(WP.x, -WP.y) * 0.01;
float px = max(length(ddx(m)), length(ddy(m)));
float2 flow = normalize(Flow.xy + float2(1e-4, 0.0)) * Flow.z;        // metres per second, map axes
float2 q = m - flow * Time;
q += (float2(fn.noise(m * 0.043), fn.noise(m * 0.043 + 13.0)) - 0.5) * 9.0;
float2 g = 0.0;
const float lambda[6] = { 7.3, 3.1, 1.7, 0.93, 0.51, 0.27 };
const float amp[6] = { 0.030, 0.034, 0.030, 0.024, 0.018, 0.012 };       // slope each train adds
const float2 dir[6] = { float2(0.94, 0.34), float2(0.71, -0.70), float2(0.26, 0.97), float2(0.98, -0.17), float2(-0.42, 0.91), float2(0.60, 0.80) };
for (int i = 0; i < 6; i++)
{
    float k = 6.2832 / lambda[i];
    float omega = sqrt(9.81 * k) * 0.22;
    float ph = dot(dir[i], q) * k - omega * Time + fn.noise(m * (0.9 / lambda[i]) + float(i) * 7.3) * 6.2832;
    float fade = saturate(lambda[i] / (px * 5.0) - 0.6);
    g += dir[i] * (amp[i] * cos(ph) * fade);
}
g *= Ripple;
ONormal = normalize(float3(-g.x, g.y, 1.0));
return 1.0;
"""


def build_water():
    g = Graph(MAT, "M_Water", shading_model=unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER, tangent_space_normal=False)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    time = g.node(unreal.MaterialExpressionTime)
    g.tex_object("KindMap", unreal.load_asset("/Engine/EngineResources/Black"), S.SAMPLERTYPE_LINEAR_COLOR)
    g.vector("KindRect", (0, 0, 1e-6, 2048))
    flow = g.vector("Flow", (1.0, 0.05, 0.35, 0))
    ripple = g.scalar("Ripple", 1.0)
    c = g.custom(WATER, [("WP", wp), ("Time", time), ("Flow", flow, "RGBA"), ("Ripple", ripple)], F1, "Water", outputs=[("ONormal", F3)])
    g.out(c, "ONormal", MP.MP_NORMAL)
    g.out(g.vector("WaterTint", (0.0, 0.0, 0.0)), "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.035), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.75), "", MP.MP_SPECULAR)
    g.out(g.const(0.0), "", MP.MP_METALLIC)
    # Opacity is the coverage of a lit layer on top of the water (foam, scum). None: pure water.
    g.out(g.scalar("TopCoverage", 0.0), "", MP.MP_OPACITY)
    slw = g.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, x=200)
    # Per centimetre. Deep teal: red is swallowed first, green last; a little scatter keeps the depths luminous.
    g.link(g.vector("Absorption", (0.0080, 0.0026, 0.0031)), "", slw, "AbsorptionCoefficients")
    g.link(g.vector("Scattering", (0.00040, 0.00190, 0.00160)), "", slw, "ScatteringCoefficients")
    g.link(g.scalar("PhaseG", 0.4), "", slw, "PhaseG")
    g.link(g.scalar("ColorScaleBehindWater", 1.0), "", slw, "ColorScaleBehindWater")
    return g.finish()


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
    # SurfaceMean > 0: the base colour texture is a shared surface (worn enamel, timber, coal) and only modulates the
    # slot's own colour: its brightness relative to its mean, at strength SurfaceGain.
    col = g.custom("float3 T = Tex;\n"
                   "if (Mean > 0.0) { float L = dot(Tex, float3(0.2126, 0.7152, 0.0722)) / max(Mean, 0.004); T = lerp(1.0, clamp(L, 0.35, 2.2), Gain); }\n"
                   "return T * Tint * lerp(float3(1, 1, 1), VC, UseVC) * Shade;",
                   [("Tex", base, "RGB"), ("Tint", tint), ("VC", vc), ("UseVC", use_vc), ("Shade", shade),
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


def build_asset(season_surface, weathering, name, snow, bend=False):
    """Opaque surfaces: asset -> vertex-colour tint -> weathering -> snow (only where the sky can reach).
    bend: track parts, curved along the centre line in the vertex shader from per-instance custom data 2..6 (the
    railway's bend, rail_materials.py). The weathering reads the position before the bend, so a curved panel is
    weathered as the straight one its mask was baked on."""
    g = Graph(MAT, name, tangent_space_normal=False, used_with_instanced_static_meshes=True, used_with_nanite=True)
    i = asset_inputs(g)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    normal = i["nws"]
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
    g.out(season, "BaseColor", MP.MP_BASE_COLOR)
    g.out(season, "Roughness", MP.MP_ROUGHNESS)
    g.out(season, "Normal", MP.MP_NORMAL)
    # Snow is not metal.
    metal = g.custom("return M * (1.0 - Snow);", [("M", w, "Metallic"), ("Snow", season, "Snow")], F1, "MetalUnderSnow")
    g.out(metal, "", MP.MP_METALLIC)
    g.out(i["ao"], "", MP.MP_AMBIENT_OCCLUSION)
    return g.finish()


def build_glass(weathering):
    """Window glass seen from outside: a dark room behind a pane that mirrors the sky. Opaque on purpose: no sorting,
    Nanite. The pane is old glass: never quite flat (the weathering's detail layer bends the reflection a little), with a
    dust film in the corners and along the bottom that softens the reflection without hiding the dark behind it."""
    g = Graph(MAT, "M_Glass", tangent_space_normal=False, used_with_instanced_static_meshes=True, used_with_nanite=True)
    i = asset_inputs(g)
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    # Darkness: how much of the pane is the dark room behind it (a window), against the glass's own colour (a lens).
    dark = g.custom("return lerp(C * lerp(0.25, 0.12, D), float3(0.015, 0.02, 0.028), D);", [("C", i["col"]), ("D", g.scalar("Darkness", 0.75))], F3, "DarkRoom")
    w = wb_weather.call(g, weathering, dark, g.scalar("GlassRoughness", 0.06), g.const(0.0), vn)
    g.out(w, "BaseColor", MP.MP_BASE_COLOR)
    g.out(w, "Roughness", MP.MP_ROUGHNESS)
    g.out(w, "Normal", MP.MP_NORMAL)
    g.out(g.scalar("GlassSpecular", 0.9), "", MP.MP_SPECULAR)
    g.out(g.const(0.0), "", MP.MP_METALLIC)
    # Signal and lamp lenses are glass with a light behind: the slot's own colour, lit.
    glow = g.custom("return C * G;", [("C", i["col"]), ("G", g.scalar("Glow", 0.0))], F3, "Glow")
    g.out(glow, "", MP.MP_EMISSIVE_COLOR)
    return g.finish()


def build_emit():
    """Lit lamps, windows and fireboxes. The exposure is fixed for daylight, so a flame has to be far brighter than the
    sunlit wall beside it to read as lit: the intensity is in multiples of a sunlit white surface."""
    g = Graph(MAT, "M_Emit", used_with_instanced_static_meshes=True, used_with_nanite=True)
    i = asset_inputs(g)
    em = g.custom("return C * I;", [("C", i["col"]), ("I", g.scalar("Intensity", 14.0))], F3, "Emission")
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
    arrays, covers = build_terrain_arrays(index)
    build_terrain(mpc, surface, arrays, covers)
    build_water()
    weathering = wb_weather.build_function(STAMP, wb_weather.build_mpc())
    build_asset(surface, weathering, "M_Asset", True)
    build_asset(surface, weathering, "M_AssetNoSnow", False)
    build_asset(surface, weathering, "M_AssetBend", True, bend=True)
    build_glass(weathering)
    build_emit()
    build_foliage(mpc, surface, foliage)
    build_marker()
    build_cloud()
    log("BUILD_MATERIALS_OK")


if __name__ == "__main__":
    main()
