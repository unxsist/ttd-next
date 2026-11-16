"""The land's material: M_Terrain (docs/spikes/08-ground.md).

The shader text is plain Python here (no Unreal import at module level), so it can be written to a
file and syntax-checked without the editor:  python3 game/Tools/Editor/wb_ground.py > check.hlsl
(dxc -T ps_6_0 -E main check.hlsl; "--others" writes the water and the ground cover, entry main2)
build_materials.py calls build_terrain_arrays() and build_terrain().

What the material is given (all made at run time by AWbTerrain and FWbGround, never by hand):
  KindMap    2 m per texel: R ground kind, G which field, B distance to the shore, A built-up weight
  ParcelMap  the same grid:  R the field's tone, G its date, B the direction of its rows, A crop stage
  GroundA    0.5 m per texel: R distance to a field boundary / 16 m, G to a hedge, fence or wall / 8 m, B wear, A damp
  GroundB    0.5 m per texel: R distance to a lane's centre / 8 m, G to a track centre / 16 m, B to a building / 8 m, A tree cover
and the photographs of the world library as three texture arrays (albedo, normal, occlusion-roughness).
"""
import os

import wb_hlsl

# The texture layers, in array-slice order. A missing texture falls back to the one after "or".
# Every surface but snow is a photograph (the library's retake), used in the colour it came in; the
# ground surfaces come in two scales (a large tile and a close-up, art/2d/world/README.md "Two scales").
TERRAIN_SLICES = [
    ("GRASS", "grass_flock_a"), ("GRASS_DETAIL", "grass_flock_a_detail"), ("LUSH", "grass_flock_b"), ("PASTURE", "pasture"),
    ("MEADOW", "meadow_flowers"), ("ROUGH", "grass_rough"), ("WORN", "grass_worn"), ("EARTH", "earth_path"), ("MUD", "mud_farmyard"),
    ("PLOUGHED", "field_ploughed"), ("WHEAT_GREEN", "field_wheat_green"), ("WHEAT_GOLD", "field_wheat_gold"),
    ("RAPESEED", "field_rapeseed"), ("STUBBLE", "field_stubble"), ("LANE", "soil_lane"), ("COBBLE", "cobblestone"),
    ("BANK", "river_bank"), ("ROCK", "rock_cliff"), ("FOREST", "forest_floor"), ("SNOW", "snow"),
    ("PAVING", "paving_flagstone or cobblestone"), ("GRAVEL", "ballast_fine or river_bank"),
    ("CINDER", "cinder_ash or earth_path"), ("BALLAST_STAINED", "ballast_stained or ballast_fine"),
    ("BALLAST_WEEDY", "ballast_weedy or ballast_fine"),
    # the close-ups (about 1.35 m): blades, crumbs, straws, pebbles. Each only modulates its large tile.
    ("LUSH_DETAIL", "grass_flock_b_detail or grass_flock_a_detail"), ("PASTURE_DETAIL", "pasture_detail or grass_flock_a_detail"),
    ("MEADOW_DETAIL", "meadow_flowers_detail or grass_flock_a_detail"), ("ROUGH_DETAIL", "grass_rough_detail or grass_flock_a_detail"),
    ("WORN_DETAIL", "grass_worn_detail or grass_flock_a_detail"), ("EARTH_DETAIL", "earth_path_detail or cinder_ash"),
    ("LANE_DETAIL", "soil_lane_detail or cinder_ash"), ("MUD_DETAIL", "mud_farmyard_detail or cinder_ash"),
    ("PLOUGHED_DETAIL", "field_ploughed_detail or cinder_ash"), ("WHEAT_GREEN_DETAIL", "field_wheat_green_detail or grass_flock_a_detail"),
    ("WHEAT_GOLD_DETAIL", "field_wheat_gold_detail or grass_flock_a_detail"), ("RAPESEED_DETAIL", "field_rapeseed_detail or grass_flock_a_detail"),
    ("STUBBLE_DETAIL", "field_stubble_detail or grass_flock_a_detail"), ("BANK_DETAIL", "river_bank_detail or cinder_ash"),
    ("FOREST_DETAIL", "forest_floor_detail or grass_flock_a_detail"),
]


def srgb_to_linear(hex_colour):
    out = []
    for i in (1, 3, 5):
        c = int(hex_colour[i:i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return tuple(out)


TERRAIN = r"""
#define WB_D(uv, sl, gx, gy) TexD.SampleGrad(TexDSampler, float3(uv, float(sl)), gx, gy).rgb
#define WB_N(uv, sl, gx, gy) (TexN.SampleGrad(TexNSampler, float3(uv, float(sl)), gx, gy).rg * 2.0 - 1.0)
#define WB_O(uv, sl, gx, gy) TexO.SampleGrad(TexOSampler, float3(uv, float(sl)), gx, gy).rgb
// a close-up, read at a map position in metres: its colour over its own average, and its normal
#define WB_DET(p, sl, gx, gy) (WB_D((p) / COVER[sl], sl, (gx) / COVER[sl], (gy) / COVER[sl]) / MEAN[sl])
#define WB_DETN(p, sl, gx, gy) WB_N((p) / COVER[sl], sl, (gx) / COVER[sl], (gy) / COVER[sl])
const float3 LUM = float3(0.30, 0.55, 0.15);

// ================================================================ where are we
float2 m = float2(WP.x, -WP.y) * 0.01;             // map metres: x east, y north
float2 mdx = ddx(m), mdy = ddy(m);
float px = max(length(mdx), length(mdy));           // metres per pixel
float jdet = mdx.x * mdy.y - mdx.y * mdy.x;
float invDet = abs(jdet) > 1e-12 ? 1.0 / jdet : 0.0;

float tMottle = Tune0.a, tVergeW = Tune1.x, tVergeDark = Tune1.y, tHeadland = Tune1.z, tLines = Tune1.w;
float tWetDark = Tune2.a, tDetail = Tune3.x, tRelief = Tune3.y, tPuddles = Tune3.z, tWear = Tune3.w;
float tSat = Tune4.a, tDebug = Tune5.x, tLaneW = Tune5.y, tWarp = Tune5.z, tFlowers = Tune5.w;
// big maps and memory: from far up (past Tune6.y metres a pixel, fully Tune6.z further) the land reads as an aerial photograph
// does: field borders blend wider and wander off the 8 m tile steps, and neighbouring fields differ less in tone and colour.
float farF = saturate((px - Tune6.y) / max(Tune6.z, 0.01)) * Tune6.x;

// Level of detail (with perf-gpu, 15 Nov): what is finer than a pixel is not worked out. px is smooth over the screen, so
// these branches are coherent and cost nothing; past each band the term's average stands in for it.
// The bands are Tune7.xyz (metres a pixel; tune ground.lod_px1..3), Tune7.w > 0.5 turns them on (tune ground.lod).
bool lodOn = Tune7.w > 0.5;
bool lod1 = lodOn && px > Tune7.x;      // the 0.6 m detail (noise at 0.57 m, the ragged border, garden flecks) is sub-pixel
bool lod2 = lodOn && px > Tune7.y;      // one grass photograph instead of two blended
bool lod3 = lodOn && px > Tune7.z;      // no detail normals or ORM from the photographs; one layer where one covers the pixel

// slow noises everything shares
float n150 = fn.noise(m / 151.0 + 3.1);
float n47 = fn.fbm(m / 47.0 + 3.7);
float n17 = fn.fbm(m / 17.0 + 1.3);
float n5 = (lodOn && px > 6.0) ? 0.5 : fn.noise(m / 5.3 + 9.0);
float n2 = (lodOn && px > 2.5) ? 0.5 : fn.noise(m / 1.9 + 21.0);
float n06 = lod1 ? 0.5 : fn.noise(m / 0.57 + 5.0);

// ================================================================ what is near (true position: built things stay where they are)
int maxi = int(KindRect.w) - 1;
float2 t0 = (WP.xy - KindRect.xy) * KindRect.z * KindRect.w;
float4 k0 = KindMap.Load(int3(clamp(int2(floor(t0)), 0, maxi), 0));
int kind0 = int(k0.r * 255.0 + 0.5);
float built = k0.a;
float2 guv = (WP.xy - GroundRect.xy) * GroundRect.z;
float4 gA0 = GroundA.SampleLevel(GroundASampler, guv, 0);
float4 gB = GroundB.SampleLevel(GroundBSampler, guv, 0);
float barrier = gA0.g * 8.0, wear = gA0.b, wetF = gA0.a;
float roadD0 = gB.r * 8.0, trackD = gB.g * 16.0, bldD = gB.b * 8.0, treeC = gB.a;

// The shore, exactly where the land meets the water (never wandered).
float sd = k0.b > 0.5 ? 16.0 : -16.0;
if (k0.b > 0.004 && k0.b < 0.996)
{
    float2 ts = t0 - 0.5;
    int2 si = int2(floor(ts));
    float2 sf = ts - floor(ts);
    int2 s0 = clamp(si, 0, maxi), s1 = clamp(si + 1, 0, maxi);
    float b00 = KindMap.Load(int3(s0.x, s0.y, 0)).b, b10 = KindMap.Load(int3(s1.x, s0.y, 0)).b;
    float b01 = KindMap.Load(int3(s0.x, s1.y, 0)).b, b11 = KindMap.Load(int3(s1.x, s1.y, 0)).b;
    sd = (lerp(lerp(b00, b10, sf.x), lerp(b01, b11, sf.x), sf.y) * 255.0 - 128.0) / 7.9;
}

// ================================================================ field borders wander (but not along a hedge, a wall, the railway or in the village)
// (long sweeps of a metre over thirty, a little at twelve metres, a ragged few centimetres: AWbGroundCover grows its plants by the same numbers)
float2 warpLow = float2(fn.noise(m * 0.031), fn.noise(m * 0.031 + 37.0)) - 0.5;
float2 warpMid = float2(fn.noise(m * 0.085 + 11.0), fn.noise(m * 0.085 + 71.0)) - 0.5;
float2 warpFine = float2(0.0, 0.0);
if (!lodOn || px < 2.5)
{
    warpFine = (float2(fn.noise(m * 0.41 + 5.0), fn.noise(m * 0.41 + 31.0)) - 0.5) * 0.45;
    if (!lod1) { warpFine += (float2(fn.noise(m * 1.7 + 5.0), fn.noise(m * 1.7 + 31.0)) - 0.5) * 0.2; }
}
float2 warp = warpLow * 2.4 + warpMid * 0.9 + warpFine;
float2 laneWarp = (warpLow * 2.2 + warpMid * 0.5 + warpFine * 0.5) * saturate(1.0 - built * 1.5) * smoothstep(2.0, 6.0, trackD) * tWarp;
warp *= tWarp * saturate(1.0 - built * 1.5) * smoothstep(0.5, 3.5, barrier) * smoothstep(1.5, 5.0, trackD);
// A hedge, fence or wall is the real boundary, wherever the tiles under it change: within reach of one, the ground is read
// from further into the field on this side of it (AWbGroundCover does the same for its plants).
float mstep = 100.0 * GroundRect.z;
float2 away = float2(GroundA.SampleLevel(GroundASampler, guv + float2(mstep, 0.0), 0).g, GroundA.SampleLevel(GroundASampler, guv + float2(0.0, -mstep), 0).g) * 8.0 - barrier;
float awayLen = length(away);
float2 push = awayLen > 0.05 ? away / awayLen * ((1.0 - smoothstep(0.0, 5.5, barrier)) * 5.0) : float2(0.0, 0.0);
warp += push;
warp += (warpLow * 7.0 + warpMid * 2.5) * farF;          // far up: no stair-steps of tiles along a field's border
// Beyond the map's edge the land is known only as coarse squares: their borders wander widely, and a square's own tone counts for little.
float outside = saturate(max(max(-m.x, m.x - MapSize), max(-m.y, m.y - MapSize)) / 40.0);
warp += ((float2(fn.noise(m / 61.0 + 3.0), fn.noise(m / 61.0 + 19.0)) - 0.5) * 38.0 + (float2(fn.noise(m / 19.0 + 7.0), fn.noise(m / 19.0 + 23.0)) - 0.5) * 11.0) * outside;
float2 t = t0 + warp * float2(1.0, -1.0) * 100.0 * KindRect.z * KindRect.w - 0.5;
if (!lod1) { t += (float2(n06, fn.noise(m / 0.57 + 45.0)) - 0.5) * 0.24; }            // a little raggedness at every border, built or not
int2 ti = int2(floor(t));
float2 tf = t - floor(t);
int2 c0 = clamp(ti, 0, maxi), c1 = clamp(ti + 1, 0, maxi);
float4 kk[4], pp[4];
kk[0] = KindMap.Load(int3(c0.x, c0.y, 0)); kk[1] = KindMap.Load(int3(c1.x, c0.y, 0));
kk[2] = KindMap.Load(int3(c0.x, c1.y, 0)); kk[3] = KindMap.Load(int3(c1.x, c1.y, 0));
pp[0] = ParcelMap.Load(int3(c0.x, c0.y, 0)); pp[1] = ParcelMap.Load(int3(c1.x, c0.y, 0));
pp[2] = ParcelMap.Load(int3(c0.x, c1.y, 0)); pp[3] = ParcelMap.Load(int3(c1.x, c1.y, 0));
float ws[4] = { (1.0 - tf.x) * (1.0 - tf.y), tf.x * (1.0 - tf.y), (1.0 - tf.x) * tf.y, tf.x * tf.y };
float edge = GroundA.SampleLevel(GroundASampler, guv + warp * float2(1.0, -1.0) * 100.0 * GroundRect.z, 0).r * 16.0;
float roadD = GroundB.SampleLevel(GroundBSampler, guv + laneWarp * float2(1.0, -1.0) * 100.0 * GroundRect.z, 0).r * 8.0;

// ---- the grass family is one cover whose character changes; everything else is a layer of its own
// character: x long (0 grazed short .. 1 hay), y lush, z flowers, w worn patches
int kinds[4], rawk[4];
float ids[4], lw[4];
float wG = 0.0, gTone = 0.0, gDate = 0.0, gPasture = 0.0, gMeadow = 0.0, gStreet = 0.0, gGarden = 0.0, gPark = 0.0;
float4 gp = 0.0;
for (int q = 0; q < 4; q++)
{
    int k = int(kk[q].r * 255.0 + 0.5);
    rawk[q] = k;
    // colour (quality pass): the kinds core added after Garden (16 heath .. 27 potato, docs/core/api.md 23.2) draw as
    // their nearest old kind until each has a look of its own: heath, marsh and scrub as meadow, salt marsh as sand,
    // shingle as gravel, orchard as pasture, allotment as garden, park as grass, maize and potato as roots, flax as
    // cereal, bulbs as rape
    if (k >= 16)
    {
        // parks item: park (23) is a town's mown lawn now (the engine makes every lawn, park and estate green kind 23)
        const int fb[12] = { 1, 1, 9, 14, 1, 2, 15, 15, 5, 3, 4, 5 };
        k = fb[clamp(k - 16, 0, 11)];
    }
    kinds[q] = k;
    ids[q] = float(k) * 256.0 + floor(kk[q].g * 255.0 + 0.5);
    lw[q] = 0.0;
    if (k <= 2 || k == 15 || k == 12 || k == 11)
    {
        // grass, meadow, pasture, garden lawn; the verge a lane runs through; the trodden strip beside a street, and
        // (rail, the decades) a town street's verge mown like a lawn (the engine sets G on a street with a building near)
        float4 p = k == 0 ? float4(0.45, 0.50, 0.0, 0.14) : (k == 1 ? float4(0.50, 0.60, 0.0, 0.0) : (k == 2 ? float4(0.06, 0.48, 0.0, 0.26)
                 : (k == 15 ? float4(0.15, 0.62, 0.0, 0.20) : (k == 12 ? float4(0.85, 0.52, 0.0, 0.28)
                 : (kk[q].g > 0.5 ? float4(0.12, 0.64, 0.0, 0.12) : float4(0.35, 0.45, 0.0, 0.66))))));
        wG += ws[q];
        gp += p * ws[q];
        gTone += pp[q].r * ws[q];
        gDate += pp[q].g * ws[q];
        gPasture += (k == 2 ? ws[q] : 0.0);
        gMeadow += (k == 1 ? ws[q] : 0.0);
        gStreet += (k == 11 ? ws[q] : 0.0);
        gGarden += (k == 15 ? ws[q] : 0.0);
        gPark += (rawk[q] == 23 ? ws[q] : 0.0);
    }
    else
    {
        lw[q] = ws[q];
    }
}
for (int a = 1; a < 4; a++)
{
    for (int b = 0; b < a; b++)
    {
        if (lw[a] > 0.0 && lw[b] > 0.0 && ids[a] == ids[b]) { lw[b] += lw[a]; lw[a] = 0.0; }
    }
}
if (wG > 1e-4) { gp /= wG; gTone /= wG; gDate /= wG; gPasture /= wG; gMeadow /= wG; gStreet /= wG; gGarden /= wG; gPark /= wG; }
// parks item: a lawn is mown short and kept: little rough, little wear (the garden's look is for back gardens)
gp = lerp(gp, float4(0.04, 0.56, 0.0, 0.05), gPark);
// the engine's tag of the town's green under this pixel, unwandered (a back garden's plot, a park's paths and mowing)
float greenTag = (kind0 == 15 || kind0 == 23) ? floor(k0.g * 255.0 + 0.5) : 0.0;
gTone = lerp(gTone, 0.5, outside * 0.75);
gDate = lerp(gDate, 0.5, outside * 0.75);
float shp = lerp(4.0, 1.0, farF);          // far up, borders blend over more of the kind map (colour: softer, so a field edge at an angle does not show the 8 m tiles from 1 to 3 km)
float wGs = pow(max(wG, 0.0), shp);
float wsum = wGs;
for (int q2 = 0; q2 < 4; q2++) { lw[q2] = pow(max(lw[q2], 0.0), shp); wsum += lw[q2]; }
wGs /= wsum;
for (int q3 = 0; q3 < 4; q3++) { lw[q3] /= wsum; }
if (lod3)
{
    // far up, where one kind covers nine tenths of a pixel, only that one is worked out
    int best = -1;
    float mx = wGs;
    for (int q4 = 0; q4 < 4; q4++) { if (lw[q4] > mx) { mx = lw[q4]; best = q4; } }
    if (mx > 0.9)
    {
        wGs = best < 0 ? 1.0 : 0.0;
        for (int q5 = 0; q5 < 4; q5++) { lw[q5] = q5 == best ? 1.0 : 0.0; }
    }
}

// ================================================================ the photographs everything is made of
// Grass: the photographed meadow, and the same tile again turned and 2.6 times larger where a soft mask says so (no grid of repeats).
float2 cvG = COVER[S_GRASS];
float2 uvG = m / cvG;
float3 gD = WB_D(uvG, S_GRASS, mdx / cvG, mdy / cvG);
float2 gNt = float2(0.0, 0.0);
float3 gO = float3(1.0, 0.85, 0.0);
if (!lod3) { gNt = WB_N(uvG, S_GRASS, mdx / cvG, mdy / cvG); gO = WB_O(uvG, S_GRASS, mdx / cvG, mdy / cvG); }
float2 bx = float2(0.848, 0.530), by = float2(-0.530, 0.848);
float2 cvG2 = cvG * 2.6;
float2 uvG2 = float2(dot(m, bx), dot(m, by)) / cvG2 + 0.37;
float2 g2x = float2(dot(mdx, bx), dot(mdx, by)) / cvG2, g2y = float2(dot(mdy, bx), dot(mdy, by)) / cvG2;
float3 gD2 = gD;
float2 gN2t = gNt;
float mix2 = 0.0;
if (!lod2)
{
    gD2 = WB_D(uvG2, S_GRASS, g2x, g2y);
    gN2t = lod3 ? float2(0.0, 0.0) : WB_N(uvG2, S_GRASS, g2x, g2y);
    mix2 = smoothstep(0.40, 0.60, fn.noise(m / 11.0 + 4.0));
}
float3 grassD = lerp(gD, gD2, mix2);
float2 grassN = lerp(float2(gNt.x, -gNt.y), gN2t.x * bx - gN2t.y * by, mix2);       // map axes (east, north)
// ... and nine times larger: only its light and dark, the mottle of a real field seen from the air.
float2 ex = float2(0.9063, -0.4226), ey = float2(0.4226, 0.9063);
float2 cvG3 = cvG * 9.3;
float2 uvG3 = float2(dot(m, ex), dot(m, ey)) / cvG3 + 0.61;
float3 gD3 = WB_D(uvG3, S_GRASS, float2(dot(mdx, ex), dot(mdx, ey)) / cvG3, float2(dot(mdy, ex), dot(mdy, ey)) / cvG3);
float lumG = dot(MEAN[S_GRASS], LUM);
float mottle9 = dot(gD3, LUM) / lumG;
float mottle26 = dot(gD2, LUM) / lumG;

// The close-ups: blades. Each only modulates its large tile (it is divided by its own mean). The meadow's twice, at two sizes, so it
// does not repeat; the lush grass, the rough grass and the tired turf have blades of their own.
float wDet = (1.0 - smoothstep(0.008, 0.035, px)) * tDetail;
float3 gainA = 1.0, gainB = 1.0, gainR = 1.0, gainW = 1.0;
float2 nA = 0.0, nB = 0.0, nR = 0.0, nW = 0.0;
float2 hx = float2(0.966, 0.259), hy = float2(-0.259, 0.966);
float2 ix = float2(0.602, -0.799), iy = float2(0.799, 0.602);
float2 mh = float2(dot(m, hx), dot(m, hy)), mhx = float2(dot(mdx, hx), dot(mdx, hy)), mhy = float2(dot(mdy, hx), dot(mdy, hy));
float2 mi = float2(dot(m, ix), dot(m, iy)), mix_ = float2(dot(mdx, ix), dot(mdx, iy)), miy = float2(dot(mdy, ix), dot(mdy, iy));
if (wDet > 0.01)
{
    float2 cvd = COVER[S_GRASS_DETAIL];
    float3 dD = WB_D(mh / cvd, S_GRASS_DETAIL, mhx / cvd, mhy / cvd);
    float2 dN = WB_N(mh / cvd, S_GRASS_DETAIL, mhx / cvd, mhy / cvd);
    float2 cvd2 = cvd * 1.83;
    float3 dD2 = WB_D(mi / cvd2 + 0.23, S_GRASS_DETAIL, mix_ / cvd2, miy / cvd2);
    float2 dN2 = WB_N(mi / cvd2 + 0.23, S_GRASS_DETAIL, mix_ / cvd2, miy / cvd2);
    float dm = smoothstep(0.38, 0.62, fn.noise(m / 2.9 + 55.0));
    gainA = lerp(dD, dD2, dm) / MEAN[S_GRASS_DETAIL];
    nA = lerp(dN.x * hx - dN.y * hy, dN2.x * ix - dN2.y * iy, dm);
    gainB = WB_DET(mi + 0.7, S_LUSH_DETAIL, mix_, miy);
    float2 tB = WB_DETN(mi + 0.7, S_LUSH_DETAIL, mix_, miy);
    nB = tB.x * ix - tB.y * iy;
    gainR = WB_DET(mh + 1.9, S_ROUGH_DETAIL, mhx, mhy);
    float2 tR = WB_DETN(mh + 1.9, S_ROUGH_DETAIL, mhx, mhy);
    nR = tR.x * hx - tR.y * hy;
    gainW = WB_DET(mi + 3.1, S_WORN_DETAIL, mix_, miy);
    float2 tW = WB_DETN(mi + 3.1, S_WORN_DETAIL, mix_, miy);
    nW = tW.x * ix - tW.y * iy;
}
// Rough, unmown grass; thin, tired turf; trodden earth. Each turned differently.
float2 rx = float2(0.7986, 0.6018), ry = float2(-0.6018, 0.7986);
float2 cvR = COVER[S_ROUGH];
float2 uvR = float2(dot(m, rx), dot(m, ry)) / cvR;
float2 rgx = float2(dot(mdx, rx), dot(mdx, ry)) / cvR, rgy = float2(dot(mdy, rx), dot(mdy, ry)) / cvR;
float3 rD = WB_D(uvR, S_ROUGH, rgx, rgy);
float2 rNt = WB_N(uvR, S_ROUGH, rgx, rgy);
float2 rN = rNt.x * rx - rNt.y * ry;
float2 ux = float2(0.9397, -0.3420), uy = float2(0.3420, 0.9397);
float2 cvW = COVER[S_WORN];
float2 uvW = float2(dot(m, ux), dot(m, uy)) / cvW;
float2 wgx = float2(dot(mdx, ux), dot(mdx, uy)) / cvW, wgy = float2(dot(mdy, ux), dot(mdy, uy)) / cvW;
float3 wD = WB_D(uvW, S_WORN, wgx, wgy);
float2 wNt = WB_N(uvW, S_WORN, wgx, wgy);
float2 wN = wNt.x * ux - wNt.y * uy;
float2 vx = float2(0.9744, 0.2250), vy = float2(-0.2250, 0.9744);
float2 cvE = COVER[S_EARTH];
float2 uvE = float2(dot(m, vx), dot(m, vy)) / cvE;
float2 egx = float2(dot(mdx, vx), dot(mdx, vy)) / cvE, egy = float2(dot(mdy, vx), dot(mdy, vy)) / cvE;
// Bare earth: the photographed lane surface and the trodden path, in drifts, each with its own close-up of crumbs and stones.
float2 cvL = COVER[S_LANE];
float2 uvL = float2(dot(m, vx), dot(m, vy)) / cvL + 0.19;
float2 lgx = egx * cvE / cvL, lgy = egy * cvE / cvL;
float earthMix = smoothstep(0.35, 0.65, fn.noise(m / 8.3 + 71.0) * 0.7 + n2 * 0.3);
float3 eD = lerp(WB_D(uvL, S_LANE, lgx, lgy), WB_D(uvE, S_EARTH, egx, egy), earthMix) * Tune2.rgb;
float2 eNt = lerp(WB_N(uvL, S_LANE, lgx, lgy), WB_N(uvE, S_EARTH, egx, egy), earthMix);
float3 eO = WB_O(uvL, S_LANE, lgx, lgy);
float3 earthGain = 1.0;
float2 eN = eNt.x * vx - eNt.y * vy;
if (wDet > 0.01)
{
    float3 g1 = WB_DET(mh + 5.3, S_LANE_DETAIL, mhx, mhy), g2 = WB_DET(mh + 7.7, S_EARTH_DETAIL, mhx, mhy);
    float2 t1 = WB_DETN(mh + 5.3, S_LANE_DETAIL, mhx, mhy), t2 = WB_DETN(mh + 7.7, S_EARTH_DETAIL, mhx, mhy);
    earthGain = lerp(1.0, lerp(g1, g2, earthMix), wDet);
    float2 tE = lerp(t1, t2, earthMix);
    eN += (tE.x * hx - tE.y * hy) * wDet;
    eD *= earthGain;
}
// Lush grass: damp ground, shade, near water; and half of every verge.
float2 ox = float2(0.6157, 0.7880), oy = float2(-0.7880, 0.6157);
float2 cvU = COVER[S_LUSH];
float2 uvU = float2(dot(m, ox), dot(m, oy)) / cvU;
float2 ugx = float2(dot(mdx, ox), dot(mdx, oy)) / cvU, ugy = float2(dot(mdy, ox), dot(mdy, oy)) / cvU;
float3 luD = WB_D(uvU, S_LUSH, ugx, ugy);
float2 luNt = lod3 ? float2(0.0, 0.0) : WB_N(uvU, S_LUSH, ugx, ugy);
float2 luN = luNt.x * ox - luNt.y * oy;
// The large-scale unevenness of everything, from the weathering library (4 m and 11 m, never one size alone); its green channel is puddle shapes.
float2 xw1 = m / 4.0, xw2 = float2(dot(m, bx), dot(m, by)) / 11.0 + 0.3;
float4 wxa = Wx.SampleGrad(WxSampler, xw1, mdx / 4.0, mdy / 4.0);
float4 wxb = Wx.SampleGrad(WxSampler, xw2, float2(dot(mdx, bx), dot(mdx, by)) / 11.0, float2(dot(mdy, bx), dot(mdy, by)) / 11.0);
float grunge = wxa.r * 0.55 + wxb.r * 0.45;

float hProc = 0.0;        // small relief made here, in metres: ruts, molehills, the track bed. Its slope becomes the normal.

// ================================================================ grass, meadow, pasture, lawn, verge
float nearWater = smoothstep(9.0, 1.5, sd);
float lushS = gp.y + (n47 - 0.5) * 0.9 + (n150 - 0.5) * 0.5 + wetF * 0.6 + nearWater * 0.4 - (gDate - 0.5) * 0.3 + treeC * 0.25;
float lushM = smoothstep(0.52, 0.82, lushS);
grassD = lerp(grassD, luD, lushM);
grassN = lerp(grassN, luN, lushM);
if (gPasture > 0.01)
{
    // grazed turf, and the same picture again larger and turned so its patches never line up
    float2 cvQ = COVER[S_PASTURE];
    float3 qD = WB_D(m / cvQ + 0.11, S_PASTURE, mdx / cvQ, mdy / cvQ);
    float2 qN = WB_N(m / cvQ + 0.11, S_PASTURE, mdx / cvQ, mdy / cvQ);
    float2 cvQ2 = cvQ * 2.3;
    if (!lod2)
    {
        float3 qD2 = WB_D(float2(dot(m, ex), dot(m, ey)) / cvQ2, S_PASTURE, float2(dot(mdx, ex), dot(mdx, ey)) / cvQ2, float2(dot(mdy, ex), dot(mdy, ey)) / cvQ2);
        qD = lerp(qD, qD2, smoothstep(0.40, 0.60, fn.noise(m / 13.0 + 8.0)));
    }
    grassD = lerp(grassD, lerp(qD, luD, lushM * 0.35) * float3(0.95, 1.07, 0.90), gPasture);
    grassN = lerp(grassN, float2(qN.x, -qN.y), gPasture);
}
float flowering = lerp(0.35, 1.0, saturate(Flowers * tFlowers));       // out of season the flowers are gone: the long grass of the same field
if (gMeadow > 0.01)
{
    float2 cvQ = COVER[S_MEADOW];
    float3 qD = WB_D(m / cvQ + 0.43, S_MEADOW, mdx / cvQ, mdy / cvQ);
    float2 qN = WB_N(m / cvQ + 0.43, S_MEADOW, mdx / cvQ, mdy / cvQ);
    float2 cvQ2 = cvQ * 2.3;
    if (!lod2)
    {
        float3 qD2 = WB_D(float2(dot(m, ox), dot(m, oy)) / cvQ2, S_MEADOW, float2(dot(mdx, ox), dot(mdx, oy)) / cvQ2, float2(dot(mdy, ox), dot(mdy, oy)) / cvQ2);
        qD = lerp(qD, qD2, smoothstep(0.40, 0.60, fn.noise(m / 14.0 + 28.0)));
    }
    grassD = lerp(grassD, lerp(qD, luD, lushM * 0.3), gMeadow * flowering);
    grassN = lerp(grassN, float2(qN.x, -qN.y), gMeadow * flowering);
}
float roughMix = smoothstep(0.35, 0.65, gp.x * 0.9 + (n17 - 0.5) * 0.8 + (n5 - 0.5) * 0.4 + nearWater * 0.5);
// Hay: three meadows in four are mown in high summer, each on its own day; the cut grass lies in pale swaths, then the field greens again.
float hayDay = 0.17 + 0.09 * gDate;
float hayS = Season > 0.9 ? Season - 1.0 : Season;
float hayCut = smoothstep(hayDay, hayDay + 0.012, hayS) * (1.0 - smoothstep(hayDay + 0.07, hayDay + 0.16, hayS)) * gMeadow * step(gDate, 0.75);
float hayAng = pp[0].b * 3.14159265;
float swath = abs(frac(dot(m, float2(sin(hayAng), -cos(hayAng))) / 1.6 + (n5 - 0.5) * 0.25) - 0.5) * 2.0;
float hayLying = hayCut * (1.0 - smoothstep(hayDay + 0.03, hayDay + 0.06, hayS)) * smoothstep(0.35, 0.75, swath + (n2 - 0.5) * 0.3);
grassD = lerp(grassD, wD * float3(1.04, 1.03, 0.90), hayCut * 0.85);
grassD = lerp(grassD, wD * float3(1.45, 1.38, 1.02), hayLying * 0.8);
roughMix *= 1.0 - hayCut;
float wornMix = smoothstep(0.55, 0.85, gp.w + (fn.noise(m / 7.3 + 50.0) - 0.5) * 0.9 + (n2 - 0.5) * 0.35 - nearWater);
float3 gCol = lerp(grassD, rD, roughMix);
gCol = lerp(gCol, wD, wornMix);
float2 gNrm = lerp(grassN, rN * 1.25, roughMix);
gNrm = lerp(gNrm, wN, wornMix);
float gRough = gO.g;
float gAO = gO.r;
// no two patches alike: the photograph's own mottle at 20 and 70 m, slow drifts of lush and dry, the field's own tone
float mot = lerp(1.0, clamp(mottle9, 0.55, 1.5), 0.50 * tMottle) * lerp(1.0, clamp(mottle26, 0.6, 1.45), 0.30 * tMottle * saturate(px * 20.0));
gCol *= lerp(float3(1.07, 1.01, 0.88), float3(0.93, 0.99, 0.97), saturate(lushS)) * (0.94 + 0.12 * n17) * mot * (1.0 + (gTone - 0.5) * 0.32);
gCol *= lerp(float3(1.0, 1.0, 1.0), lerp(float3(1.06, 1.0, 0.90), float3(0.94, 1.02, 1.04), gDate), saturate(gPasture + gMeadow));       // and its own cast: one field yellower, the next bluer
// pasture: dung-dark tufts the stock will not eat, and molehills in drifts
float tuft = smoothstep(0.74, 0.86, fn.noise(m / 0.9 + 77.0) * 0.7 + n06 * 0.3) * gPasture;
gCol = lerp(gCol, luD * 0.80, tuft * 0.8);
float2 mc = m / 1.7;
float2 mci = floor(mc), mcf = frac(mc);
float2 mo = float2(fn.hash(mci + 3.1), fn.hash(mci + 9.7)) * 0.56 + 0.22;
float mhR = 0.10 + 0.10 * fn.hash(mci + 5.5);
float mhD = length(mcf - mo);
float mole = (1.0 - smoothstep(mhR * 0.35, mhR, mhD)) * step(0.72, fn.hash(mci + 1.3)) * smoothstep(0.56, 0.66, fn.noise(m / 23.0 + 91.0)) * gPasture * (1.0 - wornMix);
gCol = lerp(gCol, eD * float3(0.50, 0.44, 0.38), mole * 0.92);
// the close-ups, in the shares the large photographs have in this pixel
float kB = lushM, kA = 1.0 - lushM, kP = gPasture * (1.0 - lushM * 0.35), kM = 0.0;
kA *= 1.0 - gPasture;
kB = kB * (1.0 - gPasture) + gPasture * lushM * 0.35;
float fM = gMeadow * flowering;
kM = fM * (1.0 - lushM * 0.3);
kA *= 1.0 - fM; kP *= 1.0 - fM;
kB = kB * (1.0 - fM) + fM * lushM * 0.3;
float kRest = (1.0 - roughMix) * (1.0 - wornMix);
kA *= kRest; kB *= kRest; kP *= kRest; kM *= kRest;
float kR = roughMix * (1.0 - wornMix), kW = wornMix;
float3 detGain = 1.0;
float2 detN = 0.0;
if (wDet > 0.01)
{
    float3 dg = gainA * kA + gainB * kB + gainR * kR + gainW * kW;
    float2 dn = nA * kA + nB * kB + nR * kR + nW * kW;
    if (kP > 0.05)
    {
        float2 tP = WB_DETN(mh + 9.1, S_PASTURE_DETAIL, mhx, mhy);
        dg += WB_DET(mh + 9.1, S_PASTURE_DETAIL, mhx, mhy) * kP;
        dn += (tP.x * hx - tP.y * hy) * kP;
    }
    else { dg += gainA * kP; dn += nA * kP; }
    if (kM > 0.05)
    {
        float2 tM = WB_DETN(mi + 11.3, S_MEADOW_DETAIL, mix_, miy);
        dg += WB_DET(mi + 11.3, S_MEADOW_DETAIL, mix_, miy) * kM;
        dn += (tM.x * ix - tM.y * iy) * kM;
    }
    else { dg += gainA * kM; dn += nA * kM; }
    detGain = lerp(1.0, dg, wDet);
    detN = dn * wDet;
}
gCol *= detGain;
gNrm += detN;
float gVeg = 1.0 - mole;
// parks item (2026-11-16, replacing the quality pass's mosaic of 5 x 3.5 m cells over the whole town, whose pale "flags"
// cells read as slabs lying in the grass and whose rows as little fields): each back garden is one plot (the engine's tag,
// FWbTownGreens), a lawn in its own green; one plot in six has a vegetable bed in a quarter of its tiles, one in four
// flower borders along its fences. Cells are 4 m, on the tiles, so beds and borders keep to the plots' fences.
float gGardenOnly = saturate(gGarden - gPark);
if (gGardenOnly > 0.01)
{
    float ph = greenTag > 0.5 ? frac(greenTag * 0.6180339 + 0.137) : fn.hash(floor(m / 8.0) + 2.0);
    float2 gc = floor(m / 4.0);
    float gh = fn.hash(gc + 11.0 + ph * 37.0);
    float3 bed = eD * float3(0.66, 0.56, 0.45);
    float3 gm = gCol * (0.88 + 0.20 * ph);                                                  // the plot's own green
    gm = lerp(gm, dot(gm, LUM) * float3(1.08, 1.0, 0.80), 0.10 + 0.15 * frac(ph * 7.0));         // used, not a showground: some plots drier
    if (ph < 0.17 && gh < 0.30)
    {
        float2 vr = ph < 0.085 ? m : m.yx;                                                   // the rows run along or across the plot
        float row = smoothstep(0.30, 0.62, abs(frac(vr.x / 0.55 + gh * 9.0) - 0.5) * 2.0);
        float2 cf = frac(m / 4.0) * 4.0;
        float inBed = 1.0 - smoothstep(0.25, 0.45, 0.45 - min(min(cf.x, 4.0 - cf.x), min(cf.y, 4.0 - cf.y)));
        gm = lerp(gm, lerp(bed, gCol * float3(0.74, 0.95, 0.66), row * 0.75), inBed);
    }
    else if (ph >= 0.17 && ph < 0.42)
    {
        // borders along the plot's fences (the tile's edges): a metre of leaf, flowers in it as soft dots
        float2 tf8 = frac(m / 8.0) * 8.0;
        float toEdge = min(min(tf8.x, 8.0 - tf8.x), min(tf8.y, 8.0 - tf8.y));
        float border = 1.0 - smoothstep(0.75, 1.2, toEdge + (n06 - 0.5) * 0.35);
        float3 leaf = lerp(bed, gCol * float3(0.70, 0.85, 0.62), 0.72);
        float fleck = lod1 ? 0.08 : smoothstep(0.76, 0.84, fn.noise(m * 5.5 + ph * 31.0)) * smoothstep(0.35, 0.6, fn.noise(m * 0.9 + 3.0));
        float pc = fn.hash(floor(m * 3.0) + ph * 13.0) * 5.0;
        float3 fc = pc < 1.0 ? float3(0.42, 0.06, 0.05) : pc < 2.0 ? float3(0.55, 0.42, 0.06) : pc < 3.0 ? float3(0.52, 0.24, 0.32)
                  : pc < 4.0 ? float3(0.55, 0.53, 0.48) : float3(0.24, 0.12, 0.34);
        gm = lerp(gm, lerp(leaf, fc * 0.85 + leaf * 0.15, fleck * Flowers * 0.6), border);
    }
    gCol = lerp(gCol, gm, gGardenOnly);
    gVeg *= 1.0 - gGardenOnly * step(ph, 0.17) * step(gh, 0.30) * 0.6;
}
// parks item: a mown lawn shows the mower's stripes, faintly, along or across the park
if (gPark > 0.01 && !lod2)
{
    float dirBit = fmod(floor(greenTag / 4.0), 2.0);
    float2 sdir = dirBit > 0.5 ? float2(1.0, 0.0) : float2(0.0, 1.0);
    float stripe = smoothstep(-0.35, 0.35, sin(dot(m, sdir) * 3.14159265 / 1.4));
    gCol *= 1.0 + (stripe - 0.5) * 0.08 * gPark * (1.0 - farF);
}

// ================================================================ fields and hard ground, layer by layer
float3 col = gCol * wGs;
float2 nrm = gNrm * wGs;
float rough = gRough * wGs;
float ao = gAO * wGs;
float veg = gVeg * wGs;         // growing green (takes the season's tint)
float cropW = 0.0;              // worked field
float softW = wGs;              // ground that wears to earth and grows a margin
float yardW = 0.0;
float3 soilHere = eD * float3(0.70, 0.66, 0.60);
float harvest = fn.noise(m / 31.0 + 5.0) * 0.5 + fn.noise(m / 7.0) * 0.2;       // fields are cut and sown strip by strip

for (int L = 0; L < 4; L++)
{
    float w = lw[L];
    if (w < 0.004) { continue; }
    int kind = kinds[L];
    float tone = pp[L].r, date = pp[L].g;
    int stage = int(pp[L].a * 3.984 + 0.5);
    float3 lc = 0.0;
    float2 ln = 0.0;
    float3 lo = float3(1.0, 0.9, 0.0);
    float lveg = 0.0;

    if (kind >= 3 && kind <= 6)
    {
        float ang = pp[L].b * 3.14159265;
        float2 ay = float2(cos(ang), sin(ang));          // along the rows (the textures' V)
        float2 ax = float2(ay.y, -ay.x);                 // across them (U)
        float across = dot(m, ax), along = dot(m, ay);
        float2 uvr = float2(across, along);
        float2 qx = float2(dot(mdx, ax), dot(mdx, ay)), qy = float2(dot(mdy, ax), dot(mdy, ay));

        // where this field is in its year: the season, or the tile's stage; a "ripe" field in spring is the forward one, not gold
        // colour (quality pass): the stage bits are the farm's timing, a shift of the whole year: 0 on time, 1 a week
        // early, 2 a week late, 3 two weeks late (the same for every field of a farm, so harvest runs farm by farm).
        // The windows are AWbSky's (WbSeason.cpp) at the shifted date.
        float grow = CropGrowth, ripe = CropRipe, stub = Stubble, bloom = RapeBloom;
        if (stage != 0)
        {
            float sh = frac(Season + (stage == 1 ? 0.0192 : (stage == 2 ? -0.0192 : -0.0385)) + 1.0);
            grow = 1.0 - fn.window(sh, 0.40, 0.47, 0.82, 0.93);
            ripe = fn.window(sh, 0.12, 0.24, 0.48, 0.56);
            stub = fn.window(sh, 0.38, 0.45, 0.58, 0.68);
            bloom = fn.window(sh, 0.90, 0.96, 0.06, 0.14);
        }
        float th = 0.18 + 0.64 * frac(harvest + date * 0.37);
        float standing = smoothstep(th - 0.10, th + 0.10, grow);
        float cutStub = smoothstep(th - 0.12, th + 0.12, stub);
        if (kind == 6) { standing = 0.0; cutStub = 0.0; }

        // bare soil: the photographed furrows; darker and browner where it is damp or freshly turned, paler where it has dried
        float2 cvP = COVER[S_PLOUGHED];
        float3 pD = WB_D(uvr / cvP, S_PLOUGHED, qx / cvP, qy / cvP);
        float2 pN = WB_N(uvr / cvP, S_PLOUGHED, qx / cvP, qy / cvP);
        float3 pO = WB_O(uvr / cvP, S_PLOUGHED, qx / cvP, qy / cvP);
        float dry = saturate(tone * 0.65 + (n17 - 0.5) * 0.9 + (n47 - 0.5) * 0.6 + 0.12 - wetF * 0.7);
        // colour: the photograph averages a grey #6E6154; turned earth from the air is brown (docs/art/colour.md, the land)
        float3 soil = pD * float3(0.97, 0.86, 0.72) * lerp(float3(0.80, 0.66, 0.56), float3(1.22, 1.10, 0.98), dry) * Tune2.rgb * clamp(mottle9, 0.75, 1.25);
        ln = pN.x * ax - pN.y * ay;
        if (wDet > 0.01)
        {
            soil *= lerp(1.0, WB_DET(uvr, S_PLOUGHED_DETAIL, qx, qy), wDet);
            float2 tS = WB_DETN(uvr, S_PLOUGHED_DETAIL, qx, qy);
            ln += (tS.x * ax - tS.y * ay) * wDet;
        }
        lc = soil;
        lo = pO;

        if (cutStub > 0.01)
        {
            float2 cvS = COVER[S_STUBBLE];
            float3 sD = WB_D(uvr / cvS, S_STUBBLE, qx / cvS, qy / cvS) * float3(1.25, 1.20, 1.04);   // colour: stubble is pale straw from the air, not grey
            float2 sN = WB_N(uvr / cvS, S_STUBBLE, qx / cvS, qy / cvS);
            float2 sNm = sN.x * ax - sN.y * ay;
            if (wDet > 0.01)
            {
                sD *= lerp(1.0, WB_DET(uvr, S_STUBBLE_DETAIL, qx, qy), wDet);
                float2 tS2 = WB_DETN(uvr, S_STUBBLE_DETAIL, qx, qy);
                sNm += (tS2.x * ax - tS2.y * ay) * wDet;
            }
            lc = lerp(lc, sD * clamp(mottle9, 0.8, 1.2), cutStub);
            ln = lerp(ln, sNm, cutStub);
        }
        if (standing > 0.01)
        {
            float3 crop = 0.0;
            float2 cn = 0.0;
            if (kind == 4)
            {
                // rapeseed: yellow over green in flower; out of flower the same crop in a dull green
                float2 cvA = COVER[S_RAPESEED];
                float3 aD = WB_D(uvr / cvA, S_RAPESEED, qx / cvA, qy / cvA);
                float2 aN = WB_N(uvr / cvA, S_RAPESEED, qx / cvA, qy / cvA);
                // colour: in flower, the acid yellow a field of rape is from the air (the photograph averages olive)
                crop = lerp(dot(aD, LUM) * float3(0.84, 0.94, 0.48), aD * float3(1.35, 1.22, 0.55), bloom);
                cn = aN.x * ax - aN.y * ay;
                if (wDet > 0.01)
                {
                    crop *= lerp(1.0, WB_DET(uvr, S_RAPESEED_DETAIL, qx, qy), wDet);
                    float2 tC = WB_DETN(uvr, S_RAPESEED_DETAIL, qx, qy);
                    cn += (tC.x * ax - tC.y * ay) * wDet;
                }
            }
            else
            {
                float2 cvA = COVER[S_WHEAT_GREEN];
                float3 aD = WB_D(uvr / cvA, S_WHEAT_GREEN, qx / cvA, qy / cvA);
                float2 aN = WB_N(uvr / cvA, S_WHEAT_GREEN, qx / cvA, qy / cvA);
                cn = aN.x * ax - aN.y * ay;
                float3 cropDet = 1.0;
                if (wDet > 0.01)
                {
                    // the blades in their rows; as the corn ripens, the ears
                    cropDet = WB_DET(uvr, S_WHEAT_GREEN_DETAIL, qx, qy);
                    float2 tC = WB_DETN(uvr, S_WHEAT_GREEN_DETAIL, qx, qy);
                    if (ripe > 0.5 && kind == 3)
                    {
                        cropDet = WB_DET(uvr, S_WHEAT_GOLD_DETAIL, qx, qy);
                        tC = WB_DETN(uvr, S_WHEAT_GOLD_DETAIL, qx, qy);
                    }
                    cropDet = lerp(1.0, cropDet, wDet);
                    cn += (tC.x * ax - tC.y * ay) * wDet;
                }
                aD *= cropDet;
                if (kind == 5)
                {
                    // roots: the drill rows of the same picture as darker, broader leaf, with more soil between
                    float leaf = smoothstep(0.80, 1.15, dot(aD, LUM) / dot(MEAN[S_WHEAT_GREEN], LUM) + (n06 - 0.5) * 0.2);
                    crop = lerp(soil, aD * float3(0.62, 0.84, 0.66), 0.35 + 0.55 * leaf);
                }
                else
                {
                    // cereal: blue-green when young (each field sown on its own day), yellow-green as it turns, then the ripe photograph
                    crop = lerp(dot(aD, LUM), aD, 1.45) * lerp(float3(0.82, 1.00, 1.04), float3(1.06, 1.04, 0.84), saturate(date * 0.8 + (n47 - 0.5) * 0.5));   // colour: 1.22 -> 1.45, young corn is a clear blue-green
                    if (ripe > 0.02)
                    {
                        float2 cvY = COVER[S_WHEAT_GOLD];
                        float3 yD = WB_D(uvr / cvY, S_WHEAT_GOLD, qx / cvY, qy / cvY) * float3(1.12, 1.08, 0.94);   // colour: ripe corn gold, not khaki
                        float3 turning = crop * float3(1.50, 1.28, 0.80);
                        crop = lerp(lerp(crop, turning, smoothstep(0.0, 0.5, ripe)), yD * cropDet, smoothstep(0.45, 0.9, ripe));
                    }
                }
            }
            // colour (quality pass): the crops that carry colour of their own, in their weeks of the year
            int rk = rawk[L];
            if (rk == 25)
            {
                // flax: a short sky-blue flowering in June, pale and a little lilac from above, opening by patches
                float fl = fn.window(Season, 0.10, 0.14, 0.20, 0.24) * smoothstep(0.25, 0.55, n17 + 0.25 * date);
                crop = lerp(crop, float3(0.24, 0.31, 0.60) * (0.85 + 0.3 * n06), 0.75 * fl);
            }
            else if (rk == 26)
            {
                // bulbs: in April strips of one colour each down the rows, red, yellow, pink, white, orange, purple; then green
                float strip = floor(across / 4.8 + tone * 7.0);
                float pick = fn.hash(float2(strip, 17.0 + date * 13.0)) * 6.0;
                float3 bc = pick < 1.0 ? float3(0.50, 0.035, 0.03) : pick < 2.0 ? float3(0.72, 0.50, 0.02) : pick < 3.0 ? float3(0.70, 0.22, 0.32)
                          : pick < 4.0 ? float3(0.72, 0.70, 0.62) : pick < 5.0 ? float3(0.70, 0.22, 0.03) : float3(0.22, 0.07, 0.32);
                float bl = fn.window(Season, 0.88, 0.93, 0.02, 0.07) * (0.8 + 0.2 * n06);
                float gap = smoothstep(0.04, 0.12, abs(frac(across / 4.8 + tone * 7.0) - 0.5) * 2.0);
                crop = lerp(crop, bc, bl * gap * 0.9);
            }
            else if (rk == 27)
            {
                // potatoes in flower in early summer: white and lilac flecks over the leaf
                float pf = fn.window(Season, 0.14, 0.18, 0.26, 0.30) * smoothstep(0.62, 0.8, fn.noise(uvr * 3.1 + tone * 9.0));
                crop = lerp(crop, float3(0.55, 0.50, 0.60), 0.5 * pf);
            }
            else if (rk == 24)
            {
                // maize: a dark blue-green crop, tall and late
                crop *= float3(0.72, 0.90, 0.80);
            }
            else if (kind == 3 && Year < 1960.0)
            {
                // before the sprays: poppies and cornflowers in the edges of the corn in early summer, thinning into the field
                float marg = 1.0 - smoothstep(1.5, 9.0, edge + (n5 - 0.5) * 3.0);
                float pop = fn.window(Season, 0.12, 0.17, 0.27, 0.33) * smoothstep(0.55, 0.85, fn.noise(uvr * 2.3 + tone * 5.0)) * marg
                          * (1.0 - smoothstep(1950.0, 1960.0, Year));
                float blue = step(0.82, fn.hash(floor(uvr * 2.3) + 3.0));
                crop = lerp(crop, lerp(float3(0.52, 0.035, 0.025), float3(0.12, 0.20, 0.62), blue), 0.85 * pop);
            }
            crop *= Tune4.rgb * clamp(lerp(1.0, mottle9, 0.7 * tMottle), 0.6, 1.4);
            lc = lerp(lc, crop, standing);
            ln = lerp(ln, cn, standing);
            lveg = standing * (kind == 5 ? 0.5 : 1.0) * (1.0 - smoothstep(0.4, 0.9, ripe) * (kind == 3 ? 1.0 : 0.0));
        }

        // the marks of work, along the field's own direction
        float covered = max(standing, cutStub);
        float wob = (fn.noise(float2(along / 19.0, floor(across / 2.1) * 7.7 + tone * 31.0)) - 0.5) * 0.45;
        float passU = (across + wob) / 2.1;                                          // one bout of the drill
        float passJoin = smoothstep(0.78, 0.97, abs(frac(passU) - 0.5) * 2.0);       // a hairline where two bouts meet
        float passTone = fn.hash(float2(floor(passU), 3.0 + tone * 91.0)) - 0.5;
        float landPh = across * (6.2832 / 7.4) + tone * 40.0;                        // the "lands" of horse ploughing: ridge and furrow
        float cartC = abs(frac(across / 27.0 + date) - 0.5) * 27.0;
        float wheel = smoothstep(0.26, 0.10, abs(cartC - 0.7)) * smoothstep(0.25, 0.6, fn.noise(float2(along / 40.0, floor(across / 27.0 + date) + 7.0)));
        float headl = (1.0 - smoothstep(3.0, 6.5, edge + (n5 - 0.5) * 2.5)) * tHeadland;
        float fromAir = lerp(0.25, 1.0, saturate(px * 18.0 - 0.15));
        lc *= 1.0 + (passTone * 0.075 * fromAir + sin(landPh) * 0.04) * tLines + (tone - 0.5) * 0.34;
        lc *= 1.0 - passJoin * 0.13 * tLines * fromAir;
        lc = lerp(lc, lerp(lc, soil, 0.45) * 0.8, standing * (1.0 - fromAir) * 0.55);           // close up, between the plants: soil and their shade
        lc = lerp(lc, soil * 0.92, wheel * 0.5 * covered * tLines);
        lc = lerp(lc, lc * float3(1.10, 1.07, 0.96) + 0.010, headl * 0.5);          // the headland: paler, trampled, thinner
        lc = lerp(lc, soil, covered * (1.0 - smoothstep(0.3, 1.4, edge + (n2 - 0.5) * 0.9)) * 0.7);       // the plough and the drill stop short of the boundary
        ln -= ax * (cos(landPh) * 0.055 * tRelief);
        cropW += w;
        softW += w;
        soilHere = lerp(soilHere, soil, w);
    }
    else
    {
        int sl = S_GRAVEL;
        float3 tint = float3(0.94, 0.93, 0.92);
        if (kind == 7) { sl = S_FOREST; tint = float3(0.80, 0.82, 0.74); lveg = 0.35; softW += w; }
        else if (kind == 8) { sl = S_ROCK; tint = float3(1.0, 1.0, 1.0); }
        else if (kind == 9) { sl = S_BANK; tint = float3(1.12, 1.10, 1.04); }
        else if (kind == 10) { sl = S_BANK; tint = float3(0.62, 0.66, 0.58); }
        else if (kind == 13 && fmod(ids[L], 256.0) > 127.5) { sl = S_GRAVEL; tint = float3(0.60, 0.60, 0.62) * lerp(1.04, 0.86, grunge); }   // (rail) a parking court: tarmac and chippings, no flags
        else if (kind == 13) { sl = S_PAVING; tint = float3(1.18, 1.16, 1.12) * lerp(1.05, 0.84, grunge); }
        else { yardW += w; }
        float2 cv = COVER[sl];
        lc = WB_D(m / cv, sl, mdx / cv, mdy / cv) * tint;
        float2 hn = WB_N(m / cv, sl, mdx / cv, mdy / cv);
        ln = float2(hn.x, -hn.y);
        lo = WB_O(m / cv, sl, mdx / cv, mdy / cv);
        if (wDet > 0.01 && (kind == 7 || kind == 9 || kind == 10))
        {
            int dsl = kind == 7 ? S_FOREST_DETAIL : S_BANK_DETAIL;
            lc *= lerp(1.0, WB_DET(mh + 13.7, dsl, mhx, mhy), wDet);
            float2 tH = WB_DETN(mh + 13.7, dsl, mhx, mhy);
            ln += (tH.x * hx - tH.y * hy) * wDet;
        }
        if (kind == 7)
        {
            // woodland floor: litter and ivy in deep shade, bare dark earth in places, moss and thin grass where light gets in
            lc = lerp(lc, eD * float3(0.52, 0.48, 0.42), smoothstep(0.55, 0.80, n5 * 0.6 + n2 * 0.4) * 0.8);
            lc = lerp(lc, luD * float3(0.78, 0.84, 0.70), smoothstep(0.44, 0.66, n17 * 0.7 + n5 * 0.3) * 0.55);
            // big maps and memory: from about where the woods' trees stop being drawn (AWbWoods, past Tune6.w metres a pixel)
            // the floor is seen as the canopy over it: dark, mottled crowns, their shade in the hollows between them.
            float canopyF = saturate((px - Tune6.w) / max(Tune6.w * 0.8, 0.01));
            float3 canopy = float3(0.046, 0.074, 0.026) * (0.72 + 0.56 * n17) * lerp(1.10, 0.80, smoothstep(0.35, 0.75, n5));          // the crowns' sunlit green, not their shade
            // colour (lush, night 4): a living wood from the air is many greens, crown by crown: fresh yellow-green, deep
            // blue-green, now and then a copper beech; not one dark olive
            float crownH = fn.noise(m / 9.0 + 3.3);
            canopy *= lerp(float3(0.88, 1.12, 0.72), float3(1.02, 1.08, 1.12), smoothstep(0.3, 0.7, crownH)) * float3(0.92, 1.10, 0.86);
            canopy = lerp(canopy, float3(0.060, 0.030, 0.022), step(0.93, fn.hash(floor(m / 11.0) + 7.0)) * 0.7);
            lc = lerp(lc, canopy, canopyF);
            ln *= 1.0 - canopyF * 0.6;
        }
        if (kind == 13 && fmod(ids[L], 256.0) > 127.5)
        {
            // (rail, the decades) a parking court (the engine sets G where the town's yard is one): tarmac with chippings,
            // greyer and flatter than flags, darkened in patches where cars stand and drip, a little moss at its edges
            lc = lerp(lc, dot(lc, float3(0.3, 0.59, 0.11)) * float3(0.98, 0.98, 1.0), 0.6) * lerp(0.98, 0.80, grunge);
            lc *= lerp(1.0, 0.62, smoothstep(0.58, 0.80, n17 * 0.6 + n5 * 0.4) * 0.7);
            lc = lerp(lc, luD * float3(0.62, 0.68, 0.52), smoothstep(0.62, 0.86, (1.0 - lo.r) * 0.7 + n2 * 0.4) * 0.3);
        }
        else if (kind == 13)
        {
            // earth trodden into the joints and lying in drifts where nobody sweeps
            lc = lerp(lc, eD * float3(0.92, 0.89, 0.84), saturate(smoothstep(0.50, 0.85, grunge * 0.7 + n5 * 0.4) * 0.5 + (1.0 - lo.r) * 0.35));
        }
        if (kind == 9)
        {
            // a gravel bar: grass and weeds take hold in tufts
            float take = smoothstep(0.52, 0.72, n5 * 0.55 + n2 * 0.45) * smoothstep(0.3, 1.5, sd);
            lc = lerp(lc, gCol, take);
            lveg = take;
        }
        if (kind == 14)
        {
            // a yard: ash and stone trodden into earth, never one surface
            float2 cvC = COVER[S_CINDER];
            float3 ciD = WB_D(uvE * cvE / cvC, S_CINDER, egx * cvE / cvC, egy * cvE / cvC);
            lc = lerp(lc, ciD, smoothstep(0.40, 0.62, n17 + (grunge - 0.5) * 0.5));
            lc = lerp(lc, eD * float3(0.86, 0.84, 0.80), smoothstep(0.50, 0.75, n5 * 0.5 + grunge * 0.6));
        }
    }
    col += lc * w;
    nrm += ln * w;
    rough += lo.g * w;
    ao += lo.r * w;
    veg += lveg * w;
}

// ================================================================ the margin: nobody mows or ploughs along a boundary, a hedge, a wall
float vergeW = (0.7 + 1.9 * fn.noise(m / 6.1 + 13.0) + 0.9 * (n2 - 0.5)) * tVergeW;
float vEdge = 1.0 - smoothstep(vergeW * 0.55, vergeW, edge + (n06 - 0.5) * 0.5);
float vBar = 1.0 - smoothstep(0.7, 1.7 + n5 * 0.9, barrier + (n06 - 0.5) * 0.4);
float vBld = (1.0 - smoothstep(0.7, 1.4 + n5 * 0.9, bldD + (n06 - 0.5) * 0.4)) * smoothstep(0.35, 0.65, fn.noise(m / 3.7 + 19.0));
float verge = saturate(max(max(vEdge, vBar), vBld)) * saturate(softW) * (1.0 - 0.75 * gPark);       // parks item: mown to the edge
float vergeLush = smoothstep(0.35, 0.70, fn.noise(m / 4.3 + 60.0) * 0.6 + lushS * 0.5);
float3 vergeCol = lerp(rD, luD * 0.92, vergeLush)
                * lerp(0.96, 0.74, smoothstep(0.5, 0.75, fn.noise(m / 2.3 + 60.0))) * tVergeDark * lerp(1.0, lerp(gainR, gainB, vergeLush), wDet) * clamp(mottle9, 0.7, 1.3);
col = lerp(col, vergeCol, verge * 0.94);
nrm = lerp(nrm, rN * 1.4 + lerp(nR, nB, vergeLush) * wDet, verge);
veg = lerp(veg, 1.0, verge);
float footDark = (1.0 - smoothstep(0.0, 0.55, barrier)) * saturate(softW);       // right under the hedge: shade and bare earth
col = lerp(col, eD * float3(0.44, 0.40, 0.35), footDark * 0.7);
veg *= 1.0 - footDark * 0.7;

// ---- under trees: shade, damp, thin grass, old leaves
float under = treeC * saturate(softW);
float litter = under * smoothstep(0.35, 0.75, n2 * 0.6 + n5 * 0.4);
col *= lerp(float3(1.0, 1.0, 1.0), float3(0.80, 0.85, 0.76), under * 0.6);
col = lerp(col, eD * float3(0.56, 0.50, 0.42), litter * 0.5);
veg *= 1.0 - litter * 0.5;

// ================================================================ the railway's bed, its cess and its bank
float bedW = 0.0;
if (trackD < 7.0)
{
    float tn = (n06 - 0.5) * 0.35 + (n2 - 0.5) * 0.5;
    float bed = 1.0 - smoothstep(1.55, 1.95, trackD + tn * 0.4);
    float cess = 1.0 - smoothstep(2.3, 3.5, trackD + tn);
    float rbank = (1.0 - smoothstep(3.6, 6.2, trackD + tn * 1.6)) * saturate(softW);
    float2 cvB = COVER[S_BALLAST_STAINED];
    float3 bsD = WB_D(m / cvB, S_BALLAST_STAINED, mdx / cvB, mdy / cvB);
    float2 bsN = WB_N(m / cvB, S_BALLAST_STAINED, mdx / cvB, mdy / cvB);
    float2 cvB2 = COVER[S_BALLAST_WEEDY];
    float3 bwD = WB_D(uvE * cvE / cvB2, S_BALLAST_WEEDY, egx * cvE / cvB2, egy * cvE / cvB2);
    float2 cvC = COVER[S_CINDER];
    float3 ciD = WB_D(uvW * cvW / cvC, S_CINDER, wgx * cvW / cvC, wgy * cvW / cvC);
    float3 bal = lerp(bsD, bwD, smoothstep(1.0, 1.6, trackD + tn * 0.4));
    bal = lerp(bal, ciD * 0.78, (1.0 - smoothstep(0.25, 0.65, trackD)) * 0.7);       // oil and ash down the four-foot
    float3 cessCol = lerp(ciD * 0.92, wD * float3(0.74, 0.74, 0.66), smoothstep(0.42, 0.66, n2 * 0.6 + grunge * 0.5));
    col = lerp(col, vergeCol * 0.92, rbank * 0.85);
    veg = lerp(veg, 1.0, rbank * 0.85);
    col = lerp(col, cessCol, cess);
    veg *= 1.0 - cess * 0.75;
    col = lerp(col, bal, bed);
    nrm = lerp(nrm, float2(bsN.x, -bsN.y), bed);
    rough = lerp(rough, 0.9, max(bed, cess));
    veg *= 1.0 - bed;
    bedW = max(bed, cess * 0.6);
    hProc += bed * 0.10;
}

// ================================================================ a lane: two ruts, grass between, soft shoulders
float rutW = 0.0;
float laneBare = 0.0;
if (kind0 == 12 && roadD < 3.4)
{
    float jit = (fn.noise(m / 3.1 + 80.0) - 0.5) * 0.24 + (n06 - 0.5) * 0.10;
    // (not across the railway: the crossing has its own deck)
    float rut = (1.0 - smoothstep(0.15, 0.36, abs(roadD - 0.72 * tLaneW + jit))) * (1.0 - bedW);
    float trod = (1.0 - smoothstep(1.05 * tLaneW, 1.55 * tLaneW, roadD + jit * 2.0 + (n2 - 0.5) * 0.5)) * (1.0 - bedW);
    float centre = 1.0 - smoothstep(0.18, 0.48, roadD + jit);
    float patchy = fn.noise(m / 2.7 + 14.0);
    laneBare = saturate(rut + trod * smoothstep(0.42, 0.72, patchy + 0.2 * (1.0 - centre)) * 0.9 - centre * 0.3 * (1.0 - patchy));
    float3 laneEarth = eD * float3(0.90, 0.88, 0.84) * (1.0 - rut * 0.25);
    col = lerp(col, wD * lerp(1.0, gainW, wDet), trod * 0.85);
    nrm = lerp(nrm, wN + nW * wDet, trod * 0.85);
    col = lerp(col, laneEarth, laneBare);
    nrm = lerp(nrm, eN, laneBare);
    rough = lerp(rough, eO.g, laneBare);
    veg *= 1.0 - laneBare;
    rutW = rut;
    hProc -= rut * 0.07 + trod * 0.02;
}

// ================================================================ a street: setts between dirt edges
float settW = 0.0;
if (kind0 == 11 && roadD0 < 4.6)
{
    float sn = (n06 - 0.5) * 0.25 + (n2 - 0.5) * 0.3;
    float setts = 1.0 - smoothstep(2.55, 2.85, roadD0 + sn);
    float2 cvK = COVER[S_COBBLE];
    float3 kD = WB_D(m / cvK, S_COBBLE, mdx / cvK, mdy / cvK);
    float2 kN = WB_N(m / cvK, S_COBBLE, mdx / cvK, mdy / cvK);
    float3 kO = WB_O(m / cvK, S_COBBLE, mdx / cvK, mdy / cvK);
    float dirt = saturate(smoothstep(1.6, 2.7, roadD0 + sn) * 0.6 + (grunge - 0.35) * 0.9);
    float3 st = kD * float3(1.14, 1.12, 1.10);
    st = lerp(st, eD * float3(0.84, 0.81, 0.76), dirt * 0.75 * (0.4 + 0.6 * (1.0 - kO.r)));       // dirt lies in the joints first
    st *= 1.0 + (1.0 - smoothstep(0.10, 0.40, abs(roadD0 - 0.75))) * 0.10;          // iron tyres keep two lines clean
    col = lerp(col, st, setts);
    nrm = lerp(nrm, float2(kN.x, -kN.y), setts);
    rough = lerp(rough, kO.g, setts);
    ao = lerp(ao, kO.r, setts);
    veg *= 1.0 - setts;
    settW = setts;
    softW *= 1.0 - setts;
}

// ================================================================ wear: tired grass, then bare earth, then mud
float wr = wear * tWear * (0.55 + 0.95 * grunge) + (n2 - 0.5) * 0.25 * step(0.02, wear);
wr *= 1.0 - 0.8 * gPark;          // parks item: a park's lawn is kept up to its paths (drawn below)
float soft01 = saturate(softW) * (1.0 - bedW);
float w1 = smoothstep(0.20, 0.40, wr) * soft01;
float w2 = smoothstep(0.48, 0.72, wr) * soft01;
float splash = (1.0 - smoothstep(0.20, 0.70 + n2 * 0.5, bldD + (n06 - 0.5) * 0.3)) * soft01;     // bare damp earth along a wall
col = lerp(col, wD * lerp(1.0, gainW, wDet), w1 * 0.9);
nrm = lerp(nrm, wN + nW * wDet, w1 * 0.9);
float3 bareCol = lerp(eD * float3(0.86, 0.83, 0.78), soilHere, saturate(cropW) * 0.7);
col = lerp(col, bareCol, w2);
col = lerp(col, eD * float3(0.58, 0.55, 0.50), splash * 0.9);
float bareAll = saturate(max(w2, splash * 0.9));
nrm = lerp(nrm, eN, bareAll);
rough = lerp(rough, eO.g, bareAll);
veg *= 1.0 - bareAll;
veg *= 1.0 - w1 * 0.35;

// mud where it is both trodden and damp, and in yards
float mudW = saturate(max(w2 * smoothstep(0.25, 0.60, wetF + (n5 - 0.5) * 0.3), saturate(yardW) * smoothstep(0.45, 0.72, wetF * 0.8 + grunge * 0.55 + wear * 0.4)));
if (mudW > 0.01)
{
    float2 cvM = COVER[S_MUD];
    float3 mD = WB_D(m / cvM, S_MUD, mdx / cvM, mdy / cvM);
    float2 mN = WB_N(m / cvM, S_MUD, mdx / cvM, mdy / cvM);
    float3 mO = WB_O(m / cvM, S_MUD, mdx / cvM, mdy / cvM);
    float2 mNm = float2(mN.x, -mN.y);
    if (wDet > 0.01)
    {
        mD *= lerp(1.0, WB_DET(mh + 15.1, S_MUD_DETAIL, mhx, mhy), wDet);
        float2 tU = WB_DETN(mh + 15.1, S_MUD_DETAIL, mhx, mhy);
        mNm += (tU.x * hx - tU.y * hy) * wDet;
    }
    col = lerp(col, mD * float3(0.82, 0.78, 0.72), mudW);          // wet: a little darker and browner than the photograph's drying mud
    nrm = lerp(nrm, mNm, mudW);
    rough = lerp(rough, mO.g, mudW);
    veg *= 1.0 - mudW;
}

// ================================================================ parks item: a park's paths (FWbTownGreens; their wear is full on the line, a half at the edge)
float pathW = 0.0;
if (kind0 == 23 && wear > 0.3)
{
    float surf = fmod(greenTag, 4.0);         // 0 gravel (hoggin), 1 tarmac, 2 resin-bound
    pathW = smoothstep(0.46, 0.54, wear + (n06 - 0.5) * 0.05 + (n2 - 0.5) * 0.03);
    float2 cvP = COVER[S_GRAVEL];
    float3 pD = WB_D(m / cvP * 1.6, S_GRAVEL, mdx / cvP * 1.6, mdy / cvP * 1.6);
    float2 pN = WB_N(m / cvP * 1.6, S_GRAVEL, mdx / cvP * 1.6, mdy / cvP * 1.6);
    float3 pO = WB_O(m / cvP * 1.6, S_GRAVEL, mdx / cvP * 1.6, mdy / cvP * 1.6);
    float pl = dot(pD, LUM);
    float3 hoggin = lerp(pD * float3(1.30, 1.16, 0.92), eD * float3(1.12, 1.02, 0.86), 0.45);
    float3 tarmac = (pl * 0.55 + 0.035) * float3(0.95, 0.96, 1.0) * lerp(1.06, 0.86, grunge);
    float3 resin = pD * float3(1.38, 1.30, 1.10);
    float3 pc = surf < 0.5 ? hoggin : (surf < 1.5 ? tarmac : resin);
    pc *= lerp(1.0, 0.84, smoothstep(0.46, 0.60, wear) * (1.0 - smoothstep(0.62, 0.80, wear)) * 0.6);     // the edge a little darker (grass cuttings, wet)
    col = lerp(col, pc, pathW);
    nrm = lerp(nrm, float2(pN.x, -pN.y) * (surf > 0.5 && surf < 1.5 ? 0.35 : 1.0), pathW);
    rough = lerp(rough, surf > 0.5 && surf < 1.5 ? 0.82 : pO.g, pathW);
    ao = lerp(ao, 1.0, pathW * 0.5);
    veg *= 1.0 - pathW;
}

// ================================================================ the water's edge: lush growth, then mud, then gravel, then the bed
float bankN = (n2 - 0.5) + (n06 - 0.5) * 0.4;
float mudBand = smoothstep(1.7, 0.25, sd + bankN * 0.9);
float gravelBand = smoothstep(0.55, -0.15, sd + bankN * 0.5);
if (mudBand > 0.01)
{
    float2 cvK2 = COVER[S_BANK];
    float3 kD2 = WB_D(m / cvK2, S_BANK, mdx / cvK2, mdy / cvK2);
    float2 kN2 = WB_N(m / cvK2, S_BANK, mdx / cvK2, mdy / cvK2);
    float3 kO2 = WB_O(m / cvK2, S_BANK, mdx / cvK2, mdy / cvK2);
    float2 kN2m = float2(kN2.x, -kN2.y);
    if (wDet > 0.01)
    {
        kD2 *= lerp(1.0, WB_DET(mh + 17.9, S_BANK_DETAIL, mhx, mhy), wDet);
        float2 tK = WB_DETN(mh + 17.9, S_BANK_DETAIL, mhx, mhy);
        kN2m += (tK.x * hx - tK.y * hy) * wDet;
    }
    float stones = smoothstep(0.40, 0.62, fn.noise(m / 6.7 + 41.0) * 0.6 + n2 * 0.4);        // gravel on some reaches, plain mud on others
    float3 mudCol = lerp(eD * float3(0.62, 0.59, 0.53), kD2 * 0.85, 0.5);
    col = lerp(col, mudCol, mudBand * 0.9);
    nrm = lerp(nrm, eN, mudBand * 0.9);
    col = lerp(col, kD2, gravelBand * lerp(0.25, 1.0, stones));
    nrm = lerp(nrm, kN2m, gravelBand * lerp(0.25, 1.0, stones));
    rough = lerp(rough, kO2.g, gravelBand);
    veg *= 1.0 - mudBand * 0.9;
}
float wetEdge = smoothstep(0.55, -0.35, sd + bankN * 0.3);
col *= lerp(float3(1.0, 1.0, 1.0), float3(0.60, 0.64, 0.57), wetEdge);
rough = lerp(rough, 0.32, wetEdge * 0.8);
float deep = saturate(-sd * 0.35);
col = lerp(col, col * float3(0.50, 0.66, 0.42), deep * (0.5 + 0.5 * smoothstep(0.35, 0.65, n5)));        // weed and silt on the bed

// damp ground is darker everywhere
col *= lerp(float3(1.0, 1.0, 1.0), float3(0.80, 0.84, 0.78), wetF * 0.5 * tWetDark * (1.0 - veg * 0.5));

// ================================================================ puddles: in ruts, yards and trodden places, more where it is low
float pudMask = max(wxa.g, wxb.g * 0.9);
float pudNeed = saturate(rutW * 0.8 + w2 * 0.5 + saturate(yardW) * 0.45 + settW * 0.10 + mudW * 0.4);
float pudThr = 1.0 - pudNeed * (0.18 + 0.82 * saturate(wetF * 1.3 + 0.04)) * 0.44 * tPuddles;
float puddle = smoothstep(pudThr, pudThr + 0.16, pudMask) * step(0.02, pudNeed) * step(0.01, sd);
float halo = smoothstep(pudThr - 0.38, pudThr + 0.06, pudMask) * step(0.02, pudNeed);
col *= lerp(1.0, 0.58, halo * (1.0 - settW * 0.5));          // wet mud round the water
rough = lerp(rough, 0.40, halo * 0.7);
col = lerp(col, lerp(float3(0.085, 0.068, 0.050), col, 0.25), puddle);          // the water itself is the colour of the lane
rough = lerp(rough, 0.06, puddle);
nrm *= 1.0 - puddle;
ao = lerp(ao, 1.0, puddle);
veg *= 1.0 - puddle;
hProc *= 1.0 - puddle;

// ================================================================ steep ground: the turf breaks to bare earth, and only a real face is rock
float slope = 1.0 - VN.z;
float slopeN = (fn.noise(m * 0.9) - 0.5) * 0.06 + (n2 - 0.5) * 0.05;
float scar = smoothstep(0.13, 0.22, slope + slopeN) * smoothstep(0.35, 0.60, n5 * 0.5 + n2 * 0.5 + slope) * saturate(softW);
col = lerp(col, eD * float3(0.66, 0.61, 0.54), scar * 0.85);
nrm = lerp(nrm, eN, scar * 0.85);
veg *= 1.0 - scar * 0.85;
float rockW = smoothstep(0.27, 0.36, slope + slopeN);
if (rockW > 0.01)
{
    float2 cvX = COVER[S_ROCK];
    float3 xD = WB_D(m / cvX, S_ROCK, mdx / cvX, mdy / cvX);
    float2 xN = WB_N(m / cvX, S_ROCK, mdx / cvX, mdy / cvX);
    float3 xO = WB_O(m / cvX, S_ROCK, mdx / cvX, mdy / cvX);
    col = lerp(col, xD * lerp(1.04, 0.84, grunge), rockW);
    nrm = lerp(nrm, float2(xN.x, -xN.y), rockW);
    rough = lerp(rough, xO.g, rockW);
    ao = lerp(ao, xO.r, rockW);
    veg *= 1.0 - rockW;
}

// ================================================================ the year on the ground
// Autumn: leaves lie under the trees and along the hedges, blown a little way out, until the snow and the spring take them.
float fallen = saturate(1.0 - Leaf) * saturate(1.0 - Snow * 1.5) * saturate(softW + settW);
if (fallen > 0.01)
{
    float where = saturate(max(treeC * 1.6, (1.0 - smoothstep(0.3, 2.6, barrier)) * 0.8) + (1.0 - smoothstep(4.0, 14.0, edge)) * 0.12);
    float lie = smoothstep(0.75, 0.35, n2 * 0.55 + n06 * 0.45 + (1.0 - where) * 0.9) * fallen;
    float2 cvF = COVER[S_FOREST];
    float3 fD = WB_D(uvW * cvW / cvF, S_FOREST, wgx * cvW / cvF, wgy * cvW / cvF);
    col = lerp(col, dot(fD, LUM) * float3(1.05, 0.62, 0.26) * 1.5, lie * 0.85);
    veg *= 1.0 - lie * 0.9;
}

// ================================================================ growing things take the season
float3 vegCol = col * GrassTint.rgb * Tune0.rgb;
float vlum = dot(vegCol, LUM);
vegCol = lerp(vegCol, vlum * float3(1.32, 1.12, 0.62), GrassDry * 0.55);
col = lerp(col, vegCol, saturate(veg));
col = lerp(dot(col, LUM), col, tSat);

// molehills and ruts have a shape: the slope of the small relief, in map axes
hProc += mole * wGs * 0.11;
float2 hGrad = (float2(mdy.y, -mdy.x) * ddx(hProc) + float2(-mdx.y, mdx.x) * ddy(hProc)) * invDet;
nrm -= clamp(hGrad, -1.5, 1.5) * tRelief * saturate(1.5 - px * 12.0);

if (tDebug > 0.5)
{
    if (tDebug < 1.5) { col = float3(edge / 16.0, barrier / 8.0, wear); }
    else if (tDebug < 2.5) { col = float3(roadD / 8.0, trackD / 16.0, bldD / 8.0); }
    else if (tDebug < 3.5) { col = float3(wetF, treeC, saturate(sd / 16.0)); }
    else if (tDebug < 4.5) { col = float3(pp[0].r, pp[0].g, pp[0].b); }
    else if (tDebug < 5.5) { col = float3(wGs, cropW, veg); }
    else { col = float3(kind0 == 23 ? 0.8 : 0.0, kind0 == 15 ? 0.8 : 0.0, wear); }       // parks item: park, garden, wear (paths)
}

// ================================================================ out. Normal detail laid onto the land's own normal (north is Unreal -Y).
float strength = NormalStrength * saturate(1.6 - px * 4.0);
ONormal = normalize(float3(VN.x + nrm.x * strength, VN.y - nrm.y * strength, VN.z));
ORough = saturate(rough);
OAO = lerp(1.0, saturate(ao), 0.8);
OVeg = saturate(veg);
// Snow lies thick in the open and thin under trees, hedges and eaves; ruts, paths, the street and the railway are worn dark through it.
float shelter = max(max(treeC * (0.45 + 0.35 * n5), 1.0 - smoothstep(0.2, 1.3, barrier)), 1.0 - smoothstep(0.1, 0.8, bldD));
float snowLie = 1.0 - smoothstep(0.30, 0.75, shelter * 0.95 + (n2 - 0.5) * 0.7 + (n06 - 0.5) * 0.35 + (fn.noise(m / 3.3 + 17.0) - 0.5) * 0.5);
snowLie *= 1.0 - saturate(rutW * 0.95 + w2 * 0.85 + bedW * 0.9 + settW * (0.35 + 0.5 * smoothstep(0.3, 0.6, grunge)) + puddle);
OSnowScale = saturate(sd * 2.5 + 0.1) * saturate(snowLie);          // and none under the water
// colour (night 4): nor on the bed of a pond, canal or quay basin, whose shore distance the kind map may not carry: snow
// under the water turned them into flat bright green slabs in the winter showcases (vehicles-engine's v0.5f frames)
OSnowScale *= kind0 == 10 ? 0.0 : 1.0;
// big maps and memory: far up, a quieter patchwork: less colour, and tones drawn a third of the way to the land's middle.
float farLum = dot(col, LUM);
col = lerp(col, lerp(float3(farLum, farLum, farLum), col, 0.72), farF);
col *= lerp(1.0, lerp(farLum, 0.10, 0.33) / max(farLum, 1e-4), farF);
return saturate(col);
"""


def terrain_code(covers, means):
    """covers: metres per tile (u, v) per slice; means: linear mean colour per slice."""
    defines = "\n".join(f"#define S_{d} {i}" for i, (d, _) in enumerate(TERRAIN_SLICES))
    n = len(TERRAIN_SLICES)
    cover = ", ".join(f"float2({c[0]:.4f}, {c[1]:.4f})" for c in covers)
    mean = ", ".join(f"float3({c[0]:.4f}, {c[1]:.4f}, {c[2]:.4f})" for c in means)
    return (wb_hlsl.FN + defines + f"\nconst float2 COVER[{n}] = {{ {cover} }};\nconst float3 MEAN[{n}] = {{ {mean} }};\n" + TERRAIN)


# The custom node's inputs, in order: (name, hlsl type for the syntax check).
TERRAIN_INPUTS = [
    ("WP", "float3"), ("VN", "float3"), ("KindMap", "Texture2D"), ("ParcelMap", "Texture2D"), ("GroundA", "Texture2D"), ("GroundB", "Texture2D"),
    ("Wx", "Texture2D"), ("KindRect", "float4"), ("GroundRect", "float4"), ("TexD", "Texture2DArray"), ("TexN", "Texture2DArray"), ("TexO", "Texture2DArray"),
    ("GrassTint", "float3"), ("GrassDry", "float"), ("CropGrowth", "float"), ("CropRipe", "float"), ("Stubble", "float"), ("RapeBloom", "float"),
    ("Flowers", "float"), ("Snow", "float"), ("Leaf", "float"), ("Season", "float"), ("Year", "float"), ("NormalStrength", "float"), ("MapSize", "float"),
    ("Tune0", "float4"), ("Tune1", "float4"), ("Tune2", "float4"), ("Tune3", "float4"), ("Tune4", "float4"), ("Tune5", "float4"), ("Tune6", "float4"), ("Tune7", "float4"),
]
TERRAIN_OUTPUTS = [("ONormal", "float3"), ("ORough", "float"), ("OAO", "float"), ("OVeg", "float"), ("OSnowScale", "float")]


def check_source(index_path=None):
    """A stand-alone pixel shader around the terrain code, for dxc -T ps_6_0 -E main (syntax and types only)."""
    import json
    covers = [(3.6, 3.6)] * len(TERRAIN_SLICES)
    means = [(0.2, 0.2, 0.1)] * len(TERRAIN_SLICES)
    if index_path and os.path.exists(index_path):
        index = {e["name"]: e for e in json.load(open(index_path))["textures"]}
        covers, means = [], []
        for _, spec in TERRAIN_SLICES:
            name = next(n.strip() for n in spec.split(" or ") if n.strip() in index)
            covers.append(tuple(index[name]["covers_m"]))
            means.append(srgb_to_linear(index[name]["mean_colour"]))
    out = []
    for name, kind in TERRAIN_INPUTS:
        if kind.startswith("Texture"):
            out.append(f"{kind} {name}; SamplerState {name}Sampler;")
    args = ", ".join(f"{kind} {name}" for name, kind in TERRAIN_INPUTS if not kind.startswith("Texture"))
    outs = ", ".join(f"out {kind} {name}" for name, kind in TERRAIN_OUTPUTS)
    out.append(f"float3 Terrain({args}, {outs})\n{{\n{terrain_code(covers, means)}\n}}")
    call = ", ".join(("i.wp" if n == "WP" else "i.vn" if n == "VN" else f"({k})1") for n, k in TERRAIN_INPUTS if not k.startswith("Texture"))
    out.append("struct PSIn { float4 pos : SV_Position; float3 wp : TEXCOORD0; float3 vn : TEXCOORD1; };")
    out.append("float4 main(PSIn i) : SV_Target\n{\n    float3 n; float r, a, v, s;\n"
               f"    float3 c = Terrain({call}, n, r, a, v, s);\n    return float4(c + n * 0.001 + r + a + v + s, 1.0);\n}}")
    return "\n".join(out)


# ------------------------------------------------------------------------------------------
# Everything below needs the editor.

def build_terrain_arrays(index, world_dir):
    """Imports the terrain textures and packs them into three texture arrays. Returns (arrays, covers, means)."""
    import unreal
    from content_lib import EAL, TEX, get_or_create, import_texture, log
    sources = {"albedo": [], "normal": [], "orm": []}
    covers, means = [], []
    for define, spec in TERRAIN_SLICES:
        names = [n.strip() for n in spec.split(" or ")]
        name = next((n for n in names if n in index and os.path.exists(os.path.join(world_dir, n, "albedo.png"))), None)
        if name is None:
            raise RuntimeError(f"terrain texture missing: {spec}")
        if name != names[0]:
            log(f"terrain slice {define}: '{names[0]}' is not made yet, using '{name}' as a placeholder")
        dest = f"{TEX}/World/{name}"
        d = import_texture(os.path.join(world_dir, name, "albedo.png"), dest, f"T_{name}_D", "color")
        # Normals keep the library's OpenGL green: the terrain shader maps them to map axes itself.
        n = import_texture(os.path.join(world_dir, name, "normal.png"), dest, f"T_{name}_N", "normal", flip_green=False)
        o = import_texture(os.path.join(world_dir, name, "orm.png"), dest, f"T_{name}_ORM", "mask")
        sources["albedo"].append(d)
        sources["normal"].append(n)
        sources["orm"].append(o)
        covers.append(tuple(index[name]["covers_m"]))
        means.append(srgb_to_linear(index[name]["mean_colour"]))
        log(f"terrain slice {len(covers) - 1} {define}: {name}, {covers[-1][0]:.2f} m, look {index[name].get('look')}")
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
    return arrays, covers, means


def build_terrain(mpc, season_surface, arrays, covers, means, weather_dir):
    import unreal
    from content_lib import F1, F3, MAT, MP, TEX, Graph, import_texture
    S = unreal.MaterialSamplerType
    # rail (site fit): the land's material is also put on a road bridge's carriageway (an instanced, Nanite mesh), so the lane runs over it
    g = Graph(MAT, "M_Terrain", tangent_space_normal=False, used_with_static_lighting=False, used_with_instanced_static_meshes=True, used_with_nanite=True)
    # perf (colour with perf-gpu): the ground's shading rate. Most of the frame is ground and its detail is soft at the game
    # camera, so a coarser rate (variable rate shading, 2x2: one shade for four pixels) may cost little to the eye.
    # WB_TERRAIN_SHADING_RATE = 1x1 (default) | 1x2 | 2x1 | 2x2, for an A/B in one material build.
    rate = os.environ.get("WB_TERRAIN_SHADING_RATE", "1x1").upper().replace("X", "X")
    if rate != "1X1":
        try:
            g.mat.set_editor_property("shading_rate", getattr(unreal.MaterialShadingRate, "MSR_" + rate))
        except Exception as e:
            print(f"wb_ground: shading rate {rate} not set: {e}")
    black = unreal.load_asset("/Engine/EngineResources/Black")
    wx = import_texture(os.path.normpath(os.path.join(weather_dir, "packed", "wx_macro.png")), f"{TEX}/Weather", "T_wx_macro", "mask")
    nodes = {
        "WP": g.node(unreal.MaterialExpressionWorldPosition),
        "VN": g.node(unreal.MaterialExpressionVertexNormalWS),
        "KindMap": g.tex_object("KindMap", black, S.SAMPLERTYPE_LINEAR_COLOR),
        "ParcelMap": g.tex_object("ParcelMap", black, S.SAMPLERTYPE_LINEAR_COLOR),
        "GroundA": g.tex_object("GroundA", black, S.SAMPLERTYPE_LINEAR_COLOR),
        "GroundB": g.tex_object("GroundB", black, S.SAMPLERTYPE_LINEAR_COLOR),
        "Wx": g.tex_object("WxMacro", wx, S.SAMPLERTYPE_MASKS),
        "KindRect": (g.vector("KindRect", (0, 0, 1e-6, 2048)), "RGBA"),
        "GroundRect": (g.vector("GroundRect", (0, 0, 1e-6, 1280)), "RGBA"),
        "TexD": g.tex_object("TerrainD", arrays["albedo"], S.SAMPLERTYPE_COLOR),
        "TexN": g.tex_object("TerrainN", arrays["normal"], S.SAMPLERTYPE_NORMAL),
        "TexO": g.tex_object("TerrainORM", arrays["orm"], S.SAMPLERTYPE_MASKS),
        "NormalStrength": g.scalar("NormalStrength", 1.0),
        "MapSize": g.scalar("MapSize", 512.0),
    }
    for name in ("GrassTint", "GrassDry", "CropGrowth", "CropRipe", "Stubble", "RapeBloom", "Flowers", "Snow", "Leaf", "Season"):
        nodes[name] = g.mpc(mpc, name)
    # colour: the game's year (MPC_Weather.WxYear) for what grows in the fields of each era. Loaded, never rebuilt here:
    # rebuilding a collection gives its parameters new ids and breaks every material built against the old ones.
    from content_lib import load
    wx_mpc = load(f"{MAT}/MPC_Weather")
    if wx_mpc is None:
        import wb_weather
        wx_mpc = wb_weather.build_mpc()
    nodes["Year"] = g.mpc(wx_mpc, "WxYear")
    defaults = {"Tune0": (1, 1, 1, 1), "Tune1": (1, 1, 1, 1), "Tune2": (1, 1, 1, 1), "Tune3": (1, 1, 1, 1), "Tune4": (1, 1, 1, 1), "Tune5": (0, 1, 1, 1), "Tune6": (1, 0.5, 2.0, 0.25), "Tune7": (0.6, 1.5, 4.0, 1.0)}
    for name, value in defaults.items():
        nodes[name] = (g.vector(name, value), "RGBA")
    inputs = []
    for name, _ in TERRAIN_INPUTS:
        node = nodes[name]
        inputs.append((name,) + node if isinstance(node, tuple) else (name, node))
    c = g.custom(terrain_code(covers, means), inputs, F3, "Terrain", outputs=[(n, F3 if k == "float3" else F1) for n, k in TERRAIN_OUTPUTS])
    season = g.call(season_surface, {"BaseColor": (c, "return"), "Roughness": (c, "ORough"), "Normal": (c, "ONormal"), "SmoothNormal": nodes["VN"],
                                     "SnowScale": (c, "OSnowScale")})
    g.out(season, "BaseColor", MP.MP_BASE_COLOR)
    g.out(season, "Roughness", MP.MP_ROUGHNESS)
    g.out(season, "Normal", MP.MP_NORMAL)
    g.out(c, "OAO", MP.MP_AMBIENT_OCCLUSION)
    g.out(g.scalar("Specular", 0.25), "", MP.MP_SPECULAR)
    return g.finish()


# ------------------------------------------------------------------------------------------
# What grows on the land: M_GroundCover, the one material of every instanced plant (AWbGroundCover).
# Per-instance data: 0 random, 1-3 tint, 4 limit (metres per pixel), 5 kind (0 grass, 1 hay meadow, 2 crop, 3 reed), 6 height scale, 7 the field's date,
# 8 which ground photograph it stands on (0 grass, 1 lush, 2 pasture, 3 meadow, 4 rough, 5 worn, 6 young corn, 7 rapeseed).

COVER_COLOUR = r"""
// A plant takes the colour of the ground it stands on: the same photograph the terrain draws there, read at this
// pixel's place on the map. Its own picture gives the light and dark of the blades (divided by its own average,
// the texture's smallest mip), and keeps its own colour only where it is a flower: white, yellow, pink.
const float3 LUM = float3(0.30, 0.55, 0.15);
const int LOOK[8] = { S_GRASS, S_LUSH, S_PASTURE, S_MEADOW, S_ROUGH, S_WORN, S_WHEAT_GREEN, S_RAPESEED };
float3 tex = BaseTex.SampleGrad(BaseTexSampler, UV, ddx(UV), ddy(UV)).rgb;
float3 texMean = BaseTex.SampleLevel(BaseTexSampler, UV, 12.0).rgb;
float2 m = float2(WP.x, -WP.y) * 0.01;
int sl = LOOK[int(clamp(Look, 0.0, 7.0) + 0.5)];
float2 cv = COVER[sl];
float3 ground = TexD.SampleGrad(TexDSampler, float3(m / cv, float(sl)), ddx(m) / cv, ddy(m) / cv).rgb;
if (sl == S_WHEAT_GREEN) { ground = lerp(dot(ground, LUM), ground, 1.22); }
float ownL = clamp(dot(tex, LUM) / max(dot(texMean, LUM), 0.02), 0.55, 1.8);          // its own light and dark
float3 ownHue = clamp(tex / max(texMean, 0.02), 0.4, 2.2) / ownL;                      // and how its hue differs from its average
float3 leaf = ground * lerp(1.0, ownL, OwnColour) * lerp(float3(1.0, 1.0, 1.0), ownHue, OwnColour * 0.5)
            * float3(TR, TG, TB) * GroundTint.rgb * GrassTint.rgb * Brightness;
float l = dot(leaf, LUM);
leaf = lerp(leaf, l * float3(1.32, 1.12, 0.62), GrassDry * lerp(0.55, 0.85, Herb));          // herbs die back to brown stems; grass goes to straw
float white = smoothstep(0.40, 0.68, min(tex.r, min(tex.g, tex.b)));
float warm = saturate((tex.r - tex.g * 0.92) * 6.0) * step(0.25, tex.r);
float flower = saturate(max(white, warm)) * Herb;
float3 c = lerp(leaf, tex * lerp(float3(1.0, 1.0, 1.0), float3(TR, TG, TB), FlowerTint), flower) * lerp(float3(1.0, 1.0, 1.0), VC, Occlusion);
return lerp(c, float3(0.78, 0.81, 0.86), saturate(Snow * 1.6 - 0.4) * A);
"""

COVER_WPO = r"""
// How large is this plant on screen? Past its own limit it sinks into the ground, each plant at its own moment.
float px = length(WP - Cam) * 0.01 * GroundPx;
float lim = max(Limit, 1e-4) * (0.6 + 0.4 * Rnd);
float keep = saturate((lim - px) / (lim * 0.25));
// Herbs (cow parsley, nettles, docks, lilies) stand tall while things flower, at half height as dead stems after, and are gone under snow.
if (Herb > 0.5) { keep *= max(saturate(Flowers * 3.0), 0.5) * (1.0 - saturate(Snow * 2.5)); }
keep *= 1.0 - saturate(Snow * 1.4 - 0.2) * (Kind > 2.5 ? 0.35 : 0.8);           // snow presses the grass flat; reeds stand
// Hay: a meadow's grass is cut on the field's own day in high summer and grows back by autumn (per-instance kind 1 + date).
float isHay = saturate(1.0 - abs(Kind - 1.0) * 4.0);
float hayDay = 0.17 + 0.09 * Date;
float hayS = Season > 0.9 ? Season - 1.0 : Season;
float cut = smoothstep(hayDay, hayDay + 0.012, hayS) * (1.0 - smoothstep(hayDay + 0.07, hayDay + 0.20, hayS)) * step(Date, 0.75) * isHay;
keep *= 1.0 - cut * 0.85;
// A crop grows with the season and is gone after harvest (per-instance kind 2).
float isCrop = saturate(1.0 - abs(Kind - 2.0) * 4.0);
keep *= lerp(1.0, saturate(CropGrowth * 1.3 - 0.1 - Date * 0.2), isCrop);
float h = Local.z * ScaleZ;                                                     // height above the root, cm
float3 off = float3(0.0, 0.0, -h * (1.0 - keep));
// Wind: gusts rolling across the field, and each plant's own beat on top.
float2 wd = normalize(WindDir.xy + float2(1e-4, 0.0));
float roll = sin(dot(WP.xy, wd) * 0.0045 - WindTime * 1.25) * 0.5 + sin(dot(WP.xy, float2(-wd.y, wd.x)) * 0.0021 + WindTime * 0.31) * 0.5;
float beat = sin(WindTime * (2.3 + Rnd * 1.4) + Rnd * 6.28);
float bend = (0.55 + 0.45 * roll + 0.22 * beat) * WindStrength * A * A * h * 0.10 * keep;
off.xy += wd * bend;
off.z -= abs(bend) * 0.25;
return off;
"""


def build_ground_cover(mpc, arrays, covers):
    import unreal
    from content_lib import F3, MAT, MP, Graph
    S = unreal.MaterialSamplerType
    # Opaque, on purpose: the plants are real geometry cut to photographed outlines (art/blender/flora), no masks.
    g = Graph(MAT, "M_GroundCover", two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE,
              used_with_instanced_static_meshes=True, used_with_nanite=True)
    base = g.tex_object("BaseColor", unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"), S.SAMPLERTYPE_COLOR)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    wp = g.node(unreal.MaterialExpressionWorldPosition)

    def data(i, default):
        return g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=i, const_default_value=default)
    rnd, tr, tg, tb, limit, kind, scale_z, date, look = (data(0, 0.5), data(1, 1.0), data(2, 1.0), data(3, 1.0), data(4, 1.0), data(5, 0.0), data(6, 1.0),
                                                         data(7, 0.5), data(8, 0.0))
    herb = g.scalar("Herb", 0.0)
    snow = g.mpc(mpc, "Snow")
    defines = "\n".join(f"#define S_{d} {i}" for i, (d, _) in enumerate(TERRAIN_SLICES))
    cover = ", ".join(f"float2({c[0]:.4f}, {c[1]:.4f})" for c in covers)
    code = defines + f"\nconst float2 COVER[{len(covers)}] = {{ {cover} }};\n" + COVER_COLOUR
    col = g.custom(code, [("BaseTex", base), ("UV", g.node(unreal.MaterialExpressionTextureCoordinate)), ("WP", wp),
                          ("TexD", g.tex_object("TerrainD", arrays["albedo"], S.SAMPLERTYPE_COLOR)), ("VC", vc), ("A", vc, "A"),
                          ("TR", tr), ("TG", tg), ("TB", tb), ("Look", look), ("Herb", herb), ("OwnColour", g.scalar("OwnColour", 0.45)),
                          ("Brightness", g.scalar("Brightness", 1.0)), ("Occlusion", g.scalar("Occlusion", 0.6)),
                          ("FlowerTint", g.scalar("FlowerTint", 0.0)), ("GroundTint", g.vector("GroundTint", (1, 1, 1, 1))),
                          ("GrassTint", g.mpc(mpc, "GrassTint")), ("GrassDry", g.mpc(mpc, "GrassDry")), ("Snow", snow)], F3, "CoverColour")
    g.out(col, "", MP.MP_BASE_COLOR)
    g.out(g.custom("return C * float3(1.2, 1.2, 0.5) * S;", [("C", col), ("S", g.scalar("Translucency", 0.4))], F3, "Subsurface"), "", MP.MP_SUBSURFACE_COLOR)
    g.out(g.scalar("Roughness", 0.62), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.15), "", MP.MP_SPECULAR)
    wpo = g.custom(COVER_WPO, [("WP", wp), ("Cam", g.node(unreal.MaterialExpressionCameraPositionWS)),
                               ("Local", g.node(unreal.MaterialExpressionPreSkinnedPosition)), ("A", vc, "A"), ("Rnd", rnd), ("Limit", limit), ("ScaleZ", scale_z),
                               ("Kind", kind), ("Date", date), ("Herb", herb), ("GroundPx", g.mpc(mpc, "GroundPx")), ("WindTime", g.mpc(mpc, "WindTime")),
                               ("WindDir", g.mpc(mpc, "WindDir")), ("WindStrength", g.mpc(mpc, "WindStrength")), ("Flowers", g.mpc(mpc, "Flowers")), ("Snow", snow),
                               ("Season", g.mpc(mpc, "Season")), ("CropGrowth", g.mpc(mpc, "CropGrowth"))],
                   F3, "CoverWPO")
    g.out(wpo, "", MP.MP_WORLD_POSITION_OFFSET)
    return g.finish()


# ------------------------------------------------------------------------------------------
# The river and the pond: a slow green-brown English river, not poured resin.
# Single layer water: the bed (drawn by the terrain: gravel, mud, weed) shows through the first
# hand's depth and is gone by a metre; the deep channel is dark; the surface carries the sky and
# the trees. Its ripples are the library's photographed ripple height in two drifting layers,
# strong only where the wind touches the water in moving patches and glass between them; where
# the surface drops (the weir) it breaks into fast ripples and a line of foam.

WATER = wb_hlsl.FN + r"""
float2 m = float2(WP.x, -WP.y) * 0.01;
float2 mdx = ddx(m), mdy = ddy(m);
float px = max(length(mdx), length(mdy));
float jdet = mdx.x * mdy.y - mdx.y * mdy.x;
float invDet = abs(jdet) > 1e-12 ? 1.0 / jdet : 0.0;
float2 flow = normalize(Flow.xy + float2(1e-4, 0.0)) * Flow.z;        // metres per second, map axes
float2 bend = (float2(fn.noise(m * 0.043), fn.noise(m * 0.043 + 13.0)) - 0.5) * 6.0;
float2 uv1 = (m + bend - flow * Time) / Cover;
float2 ux = float2(0.819, 0.574), uy = float2(-0.574, 0.819);
float2 q = m + bend * 0.6 - flow * Time * 0.55;
float2 uv2 = float2(dot(q, ux), dot(q, uy)) / (Cover * 2.7) + 0.31;
// (explicit gradients: the same code is compiled for passes that have no implicit ones)
float2 n1 = Ripples.SampleGrad(RipplesSampler, uv1, mdx / Cover, mdy / Cover).rg * 2.0 - 1.0;
float2 n2 = Ripples.SampleGrad(RipplesSampler, uv2, float2(dot(mdx, ux), dot(mdx, uy)) / (Cover * 2.7), float2(dot(mdy, ux), dot(mdy, uy)) / (Cover * 2.7)).rg * 2.0 - 1.0;
float2 a1 = float2(n1.x, -n1.y);
float2 a2 = n2.x * ux - n2.y * uy;
// the wind's touch: patches of riffle drifting down the wind, glass between them
float2 wd = normalize(WindDir.xy * float2(1.0, -1.0) + float2(1e-4, 0.0));
float2 drift = wd * WindTime * 1.6;
float paw = smoothstep(0.40, 0.68, fn.noise((m - drift) / 23.0) * 0.6 + fn.noise((m - drift * 1.7) / 7.0 + 9.0) * 0.4);
float fade = saturate(1.4 - px * 3.0);
float2 g = (a1 * 0.55 + a2 * 0.75) * lerp(0.07, 0.50, paw) * Ripple * fade;
// where the surface drops it breaks
float hz = WP.z * 0.01;
float2 hg = (float2(mdy.y, -mdy.x) * ddx(hz) + float2(-mdx.y, mdx.x) * ddy(hz)) * invDet;
float fall = saturate(length(hg) * 7.0 - 0.12);
g += (float2(fn.noise(m * 3.1 + Time * 2.1), fn.noise(m * 3.1 - Time * 2.4 + 7.0)) - 0.5) * fall * 1.3;
OFoam = saturate(fall * (0.35 + 0.9 * fn.noise(m * 2.3 + float2(Time * 1.7, Time * 0.4))) * 1.2);
// >>> the weir (rail: Source/Waybill/Public/WbRailWeir.h). WeirA, WeirB: the ends of the crest line the water runs over (map
// metres); WeirC: xy the way the water falls, z metres from the crest line to the lip, w to where the fall meets the lower water
// (0: no weir). WeirTime is the game's clock: the water stands still when the game is paused.
OBright = 1.0;
OLift = 0.0;
if (WeirC.w > 0.01 && Sheet < 0.5)
{
    float2 weAB = WeirB.xy - WeirA.xy;
    float weLen = max(length(weAB), 0.01);
    float weAl = dot(m - WeirA.xy, weAB / weLen);
    float weDw = dot(m - WeirA.xy, WeirC.xy);
    float weRun = smoothstep(-2.5, 0.5, weAl) * (1.0 - smoothstep(weLen - 0.5, weLen + 2.5, weAl));
    // above the crest the wind's riffles die away: the pool lies dark and smooth and slides toward the lip
    float weCalm = weRun * smoothstep(-18.0, -2.0, weDw) * (1.0 - step(WeirC.z + 0.3, weDw));
    g *= 1.0 - 0.93 * weCalm;
    g += WeirC.xy * (fn.noise(float2(weAl * 0.45, weDw * 0.16 + WeirTime * 0.35)) - 0.5) * 0.045 * weCalm;
    // below: the boil where the fall meets the lower water (the fall's own skirt lies over the first of it) ...
    float wePast = weDw - WeirC.w;
    float weBoilZ = weRun * smoothstep(-0.7, -0.1, wePast) * (1.0 - smoothstep(1.2, 3.6, wePast));
    float weB1 = fn.noise(float2(weAl * 1.6 + WeirTime * 0.5, wePast * 1.7 - WeirTime * 1.3));
    float weB2 = fn.noise(float2(weAl * 4.3 - WeirTime * 1.1, wePast * 4.1 + WeirTime * 2.4) + 5.0);
    float weB3 = fn.noise(float2(weAl * 0.37, 9.0 + WeirTime * 0.11));                       // strong and weak stretches of the toe
    float weBoil = weBoilZ * saturate(0.55 + (weB1 * 0.6 + weB2 * 0.4 - 0.5) * 1.6 + (weB3 - 0.5) * 0.7);
    // ... then foam drawn out along the current: soft-edged streaks, densest at the toe, thinning and breaking up, gone
    // in twenty metres. The layers are each turned a little and the whole is bent by a slow warp, so nothing lines up
    // with the noise's own grid and nothing repeats.
    float2 weQ = float2(weAl, wePast - WeirTime * 0.75);
    float2 weWarp = (float2(fn.noise(weQ * float2(0.21, 0.09) + 3.0), fn.noise(weQ * float2(0.21, 0.09) + 19.0)) - 0.5) * float2(2.4, 5.0);
    float2 weR = weQ + weWarp;
    float weF1 = fn.noise(float2(weR.x * 0.50 + weR.y * 0.050, weR.y * 0.13 - weR.x * 0.030));
    float weF2 = fn.noise(float2(weR.x * 1.25 - weR.y * 0.090, weR.y * 0.32 + weR.x * 0.070) + 17.0);
    float weF3 = fn.noise(float2(weR.x * 3.10 + weR.y * 0.170, weR.y * 0.85 - weR.x * 0.180) + 31.0);
    float weF4 = fn.noise(float2(weR.x * 7.70 - weR.y * 0.450, weR.y * 2.30 + weR.x * 0.600) + 43.0);
    float weBody = weF1 * 0.36 + weF2 * 0.30 + weF3 * 0.20 + weF4 * 0.14;
    float weLeft = exp(-max(wePast, 0.0) / 6.0);                                             // how much foam is left this far down
    float weEnv = weRun * smoothstep(-0.3, 0.6, wePast) * (1.0 - smoothstep(13.0, 20.0, wePast));
    float weThr = lerp(0.70, 0.30, weLeft);
    float weStreak = weEnv * smoothstep(weThr, weThr + 0.24, weBody) * (0.62 + 0.38 * weLeft);
    g += (float2(fn.noise(m * 2.9 + WeirTime * 1.9), fn.noise(m * 2.9 - WeirTime * 2.3 + 7.0)) - 0.5) * (weBoilZ * 1.3 + weEnv * weLeft * 0.5);
    OFoam = saturate(max(OFoam, max(weBoil, weStreak)));
    OBright = 0.84 + 0.50 * weBoil + 0.16 * weStreak;
    OLift = max(weBoil * 0.70, weStreak * 0.40);
}
// >>> the sea (engine C, night 3). Where the water lies at the county's sea level (SeaLevel, metres; set by the game when the
// map has a sea, far below everything otherwise): a long swell rolling in on the wind, and the surf. The kind map's blue is
// the distance to the shore (metres, negative in the water, out to 16 m): crests run in toward the beach, steepen and break
// white over the last ten metres, and the swash laps at the waterline.
OSea = 0.0;
if (SeaLevel > -100.0 && abs(hz - SeaLevel) < 0.12)
{
    OSea = 1.0;
    // the swell: two long-crested trains, a little apart in heading, and a short chop on top
    float2 sw1 = normalize(float2(wd.x, wd.y) + float2(0.25, 0.1));
    float2 sw2 = normalize(float2(wd.x, wd.y) - float2(0.2, 0.3));
    float k1 = 6.2832 / 34.0, k2 = 6.2832 / 21.0;
    float w1 = sqrt(9.81 * k1), w2 = sqrt(9.81 * k2);
    g -= sw1 * (0.11 * cos(dot(m, sw1) * k1 - w1 * WindTime + 2.0 * fn.noise(m * 0.013)));
    g -= sw2 * (0.07 * cos(dot(m, sw2) * k2 - w2 * WindTime + 1.7 + 2.0 * fn.noise(m * 0.017 + 5.0)));
    // a chop on the wind, broken up so no crest runs on for ever
    float2 sw3 = normalize(float2(wd.x, wd.y) + float2(-0.4, 0.5));
    float k3 = 6.2832 / 7.5, w3 = sqrt(9.81 * k3);
    g -= sw3 * (0.06 * cos(dot(m, sw3) * k3 - w3 * WindTime) * fn.noise(m * 0.05 - wd * WindTime * 0.3));
    // whitecaps: here and there a crest breaks white for a moment in the wind. Few and small, streaked down the wind, a
    // lace of bubbles rather than a sheet (vehicles-engine, quality pass: the old ones read as scraps of paper on the sea),
    // and gone where a pixel is too big to hold one.
    float2 wcr = float2(-wd.y, wd.x);
    float2 ms = float2(dot(m, wd) * 0.4, dot(m, wcr));
    float capN = fn.noise(ms * 0.32 - float2(WindTime * 0.3, 0.0)) * 0.6 + fn.noise(ms * 1.25 + 4.0) * 0.4;
    float capT = 0.5 + 0.5 * sin(WindTime * 0.9 + fn.noise(m * 0.03) * 40.0);
    float capLace = smoothstep(0.30, 0.78, fn.noise(m * 2.3 + 1.7) * 0.6 + fn.noise(m * 6.1) * 0.4);
    OFoam = saturate(max(OFoam, smoothstep(0.84, 0.96, capN) * smoothstep(0.6, 0.95, capT) * capLace * saturate(1.6 - px * 2.5) * 0.5));
    // the shore: the distance, blurred over a few metres and warped by noise (the kind map steps in coarse blocks along a
    // shore: its grid must not show in the surf), and the way to the beach
    int smax = int(KindRect.w) - 1;
    float2 warpS = (float2(fn.noise(m * 0.11), fn.noise(m * 0.11 + 7.3)) - 0.5) * 5.0;
    float sbs[5];
    float2 offs[5] = { float2(0, 0), float2(3.5, 0), float2(-3.5, 0), float2(0, 3.5), float2(0, -3.5) };
    [unroll] for (int si2 = 0; si2 < 5; ++si2)
    {
        float2 wpo = WP.xy + (offs[si2] + warpS) * float2(100.0, -100.0);
        float2 st = (wpo - KindRect.xy) * KindRect.z * KindRect.w - 0.5;
        int2 s0 = clamp(int2(floor(st)), 0, smax), s1 = clamp(s0 + 1, 0, smax);
        float2 sf = frac(st);
        float b00 = KindMap.Load(int3(s0.x, s0.y, 0)).b, b10 = KindMap.Load(int3(s1.x, s0.y, 0)).b;
        float b01 = KindMap.Load(int3(s0.x, s1.y, 0)).b, b11 = KindMap.Load(int3(s1.x, s1.y, 0)).b;
        sbs[si2] = lerp(lerp(b00, b10, sf.x), lerp(b01, b11, sf.x), sf.y);
    }
    float sb = (sbs[0] * 2.0 + sbs[1] + sbs[2] + sbs[3] + sbs[4]) / 6.0;
    float sd = max(-(sb * 255.0 - 128.0) / 7.9, 0.0);             // metres out from the waterline
    float2 sgr = float2(sbs[1] - sbs[2], sbs[3] - sbs[4]);        // toward the land (blue rises landward), map axes
    float2 toShore = normalize(sgr + float2(1e-5, 0.0));
    if (sd < 15.5)
    {
        // breakers: crests parallel to the beach, coming in every eight seconds, broken by noise along their length
        float along = dot(m, float2(-toShore.y, toShore.x));
        float wob = (fn.noise(float2(along * 0.07, Time * 0.05)) - 0.5) * 6.0 + (fn.noise(float2(along * 0.31, 3.0)) - 0.5) * 1.5;
        float ph = (sd + wob) * 0.42 + Time * 0.78;
        // every breaker its own (vehicles-engine, quality pass: the old rows of identical crescents): which set this crest
        // is (it keeps its number as it runs in; the count steps in the trough), how hard it breaks along its length and
        // from one set to the next; the white is a soft lace, not dashes.
        float set = floor((ph + 1.5708) / 6.2832);
        float amp = smoothstep(0.2, 0.75, fn.noise(float2(along * 0.045 + set * 3.7, set * 1.31)));
        float crest = smoothstep(0.50, 0.98, sin(ph)) * amp;
        float breaking = smoothstep(11.0, 4.0, sd) * smoothstep(0.0, 1.2, sd);
        float lace = smoothstep(0.28, 0.80, fn.noise(m * 2.1 + float2(Time * 0.25, -Time * 0.15)) * 0.55 + fn.noise(m * 5.7 - Time * 0.1) * 0.45);
        float surf = crest * breaking * lace * saturate(1.6 - px * 1.5);
        // behind each breaker a sheet of spent foam, thinning; the swash: a lace edge sliding up and back at the waterline
        float spent = smoothstep(0.0, 0.9, sin(ph - 1.1)) * breaking * 0.35 * amp * smoothstep(0.42, 0.78, fn.noise(m * 2.4 + Time * 0.1));
        float swash = (1.0 - smoothstep(0.1, 1.0 + 0.7 * sin(Time * 0.78 + along * 0.05), sd)) * smoothstep(0.40, 0.75, fn.noise(m * 3.1 + float2(0.0, Time * 0.4))) * 0.7;
        OFoam = saturate(max(OFoam, max(surf, max(spent, swash))));
        g += toShore * crest * breaking * 0.25;                  // the steep face of the wave as it stands up
        OBright = max(OBright, 1.0 + 0.25 * surf);
        OLift = max(OLift, surf * 0.5);
    }
}
// <<< the sea
// >>> ships (engine C, night 3: Source/Waybill/Public/WbModes.h). The waves a moving hull makes, in the surface itself, so the
// sky's reflection breaks behind and beside it: transverse waves across its track (their length is set by its speed:
// 2 pi v^2 / g) curving back to the two arms of the 19.5 degree wedge, and short divergent crests along the arms. ShipP0..3:
// xy the bow's middle at the waterline (map metres), zw the unit heading; ShipS the four speeds (m/s), ShipL the lengths
// (0 or a speed under 0.2: no ship). The nearest four to the camera are given.
{
    float4 shP[4] = { ShipP0, ShipP1, ShipP2, ShipP3 };
    float shS[4] = { ShipS.x, ShipS.y, ShipS.z, ShipS.w };
    float shL[4] = { ShipL.x, ShipL.y, ShipL.z, ShipL.w };
    [unroll] for (int si = 0; si < 4; ++si)
    {
        float v = shS[si];
        if (v < 0.2 || shL[si] < 0.5) continue;
        float2 d = shP[si].zw;
        float2 nrm = float2(-d.y, d.x);
        float2 rel = m - shP[si].xy;
        float x = -dot(rel, d);                     // metres behind the bow
        float y = dot(rel, nrm);
        float ay = abs(y);
        float L = shL[si];
        float reach = L * 5.0 + 40.0;
        if (x < -L * 0.3 || x > reach || ay > x * 0.5 + 12.0) continue;
        float k = 9.81 / max(v * v, 0.4);           // the transverse waves' wave number
        float edge = x * 0.354 + 1.0;               // the wedge's arm
        float inside = 1.0 - smoothstep(edge - 1.5, edge + 2.0, ay);
        float far = exp(-max(x, 0.0) / (L * 1.6 + 12.0)) * smoothstep(-L * 0.3, L * 0.2, x);
        float amp = saturate(v * v / (9.81 * L) * 6.0);    // a hull fast for its length makes real waves; a crawl, a ripple
        float xs = max(x, 1.0);
        float pt = k * (x + 0.5 * ay * ay / xs);
        float pd = k * 2.4 * (x * 0.55 + ay * 1.25);
        float armBand = smoothstep(edge - 2.5 - x * 0.10, edge - 0.3, ay) * inside;
        float sy = sign(y);
        // slopes in (behind, across); the masks' own slopes are left out (they are soft)
        float2 gt = cos(pt) * float2(k * (1.0 - 0.5 * ay * ay / (xs * xs)), k * ay / xs * sy) * inside * 0.10;
        float2 gd = cos(pd) * float2(k * 2.4 * 0.55, k * 2.4 * 1.25 * sy) * armBand * 0.07;
        // the hull pushes a mound at the bow and draws a trough alongside it
        float hull = exp(-ay * ay / max(L * 0.04 + 1.0, 1.0)) * smoothstep(-L * 0.25, 0.0, x) * (1.0 - smoothstep(0.0, L * 0.6, x));
        float2 gh = float2(0.0, -sy * 0.12) * hull;
        float2 gl = (gt + gd) / max(k, 0.3) * amp * far * 1.6 + gh * amp;
        // back into the map's axes: behind is -d, across is nrm; g carries minus the surface's slope
        g -= -d * gl.x + nrm * gl.y;
    }
}
// <<< ships
ONormal = normalize(float3(g.x, -g.y, 1.0));
float rough = lerp(Rough, 0.55, OFoam);
if (Sheet > 0.5)
{
    // The falling sheet's own mesh. UV: x metres along the crest, y metres down the fall. Vertex colour: r how far the fall has
    // broken white (on the skirt at its foot: 1 at the fall, 0 at the skirt's outer edge), g 1 on that skirt, b how far down
    // the fall (0 at the lip, 1 where it meets the lower water).
    float shDown = saturate(VC.b);
    // The water gathers speed down the fall (0.9 m/s at the lip, 3.4 at the foot). The pattern rides on the time each
    // point's water left the lip, so it draws out as it speeds up and never shears as the clock runs on.
    float shLen = max(WeirC.w - WeirC.z, 0.3);
    float shFlow = (shLen / 2.5 * log(1.0 + 2.5 / 0.9 * shDown) - WeirTime) * 0.9;
    // Streaks straight down the slope: what a thread of the sheet is like is set by where along the crest it is, and
    // changes only slowly down the flow. Broad thick and thin parts, ribbons, threads.
    float shS1 = fn.noise(float2(UV.x * 0.55 + 3.0, shFlow * 0.07));
    float shS2 = fn.noise(float2(UV.x * 1.70 + 11.0, shFlow * 0.16));
    float shS3 = fn.noise(float2(UV.x * 5.30 + 5.0, shFlow * 0.45));
    float shS4 = fn.noise(float2(UV.x * 14.0 + 7.0, shFlow * 1.60));
    float shStreak = shS1 * 0.34 + shS2 * 0.30 + shS3 * 0.22 + shS4 * 0.14;
    // The dark glassy tongue: over the sill and on down the slope until the sheet breaks. Where the sill sags the sheet
    // is thick and stays glass half way down; where it is thin it breaks almost at the lip.
    float shThick = fn.noise(float2(UV.x * 0.13, 3.0)) * 0.55 + fn.noise(float2(UV.x * 0.41, 7.0)) * 0.30 + shS2 * 0.15;
    float shBreak = lerp(0.05, 0.50, smoothstep(0.28, 0.72, shThick));
    float shWhite = smoothstep(shBreak - 0.04, shBreak + 0.24, shDown + (shStreak - 0.5) * 0.34) * step(0.002, VC.r + VC.g);
    // and it moves: clots of thicker and thinner water travel down each thread
    float shMove = fn.noise(float2(UV.x * 2.3 + 20.0, shFlow * 0.95)) * 0.6 + fn.noise(float2(UV.x * 6.1 + 31.0, shFlow * 2.7)) * 0.4;
    float shBody = saturate(0.45 + (shStreak - 0.5) * 2.4 + (shMove - 0.5) * 1.0);            // thin threads .. thick ribbons
    float shFall = shWhite * lerp(0.48, 1.0, shBody);
    // the skirt at the foot: it boils, ragged at its outer edge, and is the brightest of all
    float shB1 = fn.noise(float2(UV.x * 1.6 + WeirTime * 0.5, UV.y * 1.7 - WeirTime * 1.3));
    float shB2 = fn.noise(float2(UV.x * 4.3 - WeirTime * 1.1, UV.y * 4.1 + WeirTime * 2.4) + 5.0);
    float shB3 = fn.noise(float2(UV.x * 0.37, 9.0 + WeirTime * 0.11));
    float shBoil = saturate(0.55 + (shB1 * 0.6 + shB2 * 0.4 - 0.5) * 1.6 + (shB3 - 0.5) * 0.7);
    float shSkirt = smoothstep(0.0, 0.42, VC.r * 1.15 + (shBoil - 0.5) * 0.75);
    OFoam = saturate(lerp(shFall, shSkirt, saturate(VC.g)));
    float2 shG = (float2(shS3, shS4) - 0.5) * lerp(0.04, 0.45, shWhite) + (float2(shB1, shB2) - 0.5) * 0.9 * VC.g;
    ONormal = normalize(normalize(VN) + float3(shG.x, shG.y, 0.0));
    rough = lerp(Rough * 0.7, 0.62, OFoam);
    OBright = lerp(lerp(0.62, 1.25, shBody), 1.18 + 0.30 * shBoil, saturate(VC.g));
    OLift = OFoam * lerp(0.20 + 0.25 * shBody, 0.70, saturate(VC.g));
}
// <<< the weir
return rough;
"""


def build_water(mpc, index, world_dir):
    import unreal
    from content_lib import F1, F3, MAT, MP, TEX, Graph, import_texture
    S = unreal.MaterialSamplerType
    g = Graph(MAT, "M_Water", shading_model=unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER, tangent_space_normal=False)
    ripples = import_texture(os.path.join(world_dir, "water_ripples", "normal.png"), f"{TEX}/World/water_ripples", "T_water_ripples_N", "normal", flip_green=False)
    cover = float(index["water_ripples"]["covers_m"][0]) if "water_ripples" in index else 3.12
    black = unreal.load_asset("/Engine/EngineResources/Black")
    kindmap = g.tex_object("KindMap", black, S.SAMPLERTYPE_LINEAR_COLOR)       # set by the game: the shore distance (the sea's surf)
    g.node_kindrect = g.vector("KindRect", (0, 0, 1e-6, 2048))
    c = g.custom(WATER, [("WP", g.node(unreal.MaterialExpressionWorldPosition)), ("Time", g.node(unreal.MaterialExpressionTime)),
                         ("Ripples", g.tex_object("Ripples", ripples, S.SAMPLERTYPE_NORMAL)), ("Cover", g.scalar("RippleCover", cover)),
                         ("Flow", g.vector("Flow", (1.0, 0.05, 0.22, 0)), "RGBA"), ("Ripple", g.scalar("Ripple", 1.0)), ("Rough", g.scalar("Roughness", 0.045)),
                         ("WindDir", g.mpc(mpc, "WindDir")), ("WindTime", g.mpc(mpc, "WindTime")),
                         # the weir (rail, WbRailWeir.h): set by the game every frame; the sheet's own instance sets Sheet = 1
                         ("WeirA", g.vector("WeirA", (0, 0, 0, 0)), "RGBA"), ("WeirB", g.vector("WeirB", (0, 0, 0, 0)), "RGBA"),
                         ("WeirC", g.vector("WeirC", (1, 0, 0, 0)), "RGBA"), ("WeirTime", g.scalar("WeirTime", 0.0)), ("Sheet", g.scalar("Sheet", 0.0)),
                         # ships (engine C): the four nearest moving hulls, set by the game every frame
                         ("ShipP0", g.vector("ShipP0", (0, 0, 1, 0)), "RGBA"), ("ShipP1", g.vector("ShipP1", (0, 0, 1, 0)), "RGBA"),
                         ("ShipP2", g.vector("ShipP2", (0, 0, 1, 0)), "RGBA"), ("ShipP3", g.vector("ShipP3", (0, 0, 1, 0)), "RGBA"),
                         ("ShipS", g.vector("ShipS", (0, 0, 0, 0)), "RGBA"), ("ShipL", g.vector("ShipL", (0, 0, 0, 0)), "RGBA"),
                         # the sea (engine C): the county's sea level, and the shore distance in the kind map
                         ("SeaLevel", g.scalar("SeaLevel", -1000.0)), ("KindMap", kindmap), ("KindRect", g.node_kindrect, "RGBA"),
                         ("UV", g.node(unreal.MaterialExpressionTextureCoordinate)), ("VC", g.node(unreal.MaterialExpressionVertexColor)),
                         ("VN", g.node(unreal.MaterialExpressionVertexNormalWS))],
                 F1, "Water", outputs=[("ONormal", F3), ("OFoam", F1), ("OBright", F1), ("OLift", F1), ("OSea", F1)])
    g.out(c, "ONormal", MP.MP_NORMAL)
    g.out(c, "return", MP.MP_ROUGHNESS)
    # the foam's colour; whiter where the weir churns air into it (OBright)
    foam = g.custom("return min(C.rgb * B, 0.92);", [("C", g.vector("FoamColour", (0.62, 0.60, 0.54))), ("B", c, "OBright")], F3, "FoamColour")
    g.out(foam, "", MP.MP_BASE_COLOR)
    # the weir (rail): aerated water scatters the light inside itself and stays bright in shade, where a painted surface
    # would go blue-grey under the sky alone. A share of the sky's own brightness, without its colour, is added where the
    # weir's white water is (OLift): it follows the daylight, so it never glows.
    sky = g.node(unreal.MaterialExpressionSkyLightEnvMapSample)
    g.link(g.const3(0.0, 0.0, 1.0), "", sky, "Direction")
    g.link(g.const(1.0), "", sky, "Roughness")
    lift = g.custom("return dot(S.rgb, float3(0.30, 0.59, 0.11)) * L * K * float3(1.0, 0.99, 0.96);",
                    [("S", sky), ("L", c, "OLift"), ("K", g.scalar("ShadeLift", 0.5))], F3, "ShadeLift")
    g.out(lift, "", MP.MP_EMISSIVE_COLOR)
    # the weir (rail): the skirt at the foot of the fall heaves (vertex colour g marks it; only the sheet's own mesh has any)
    heave = g.custom(wb_hlsl.FN + """
float k = saturate(VC.g) * step(0.5, Sheet);
float h = (fn.noise(float2(UV.x * 1.7 + T * 0.45, UV.y * 1.9 - T * 0.9)) - 0.40) * 7.0
        + (fn.noise(float2(UV.x * 4.4 - T * 0.8, UV.y * 4.1 + T * 1.7) + 9.0) - 0.5) * 3.5
        + (fn.noise(float2(UV.x * 0.33, 4.0 + T * 0.13)) - 0.5) * 6.0;
return float3(0.0, 0.0, h * k);
""", [("UV", g.node(unreal.MaterialExpressionTextureCoordinate)), ("VC", g.node(unreal.MaterialExpressionVertexColor)),
      ("T", g.scalar("WeirTime", 0.0)), ("Sheet", g.scalar("Sheet", 0.0))], F3, "WeirHeave")
    g.out(heave, "", MP.MP_WORLD_POSITION_OFFSET)
    g.out(g.scalar("Specular", 0.75), "", MP.MP_SPECULAR)
    g.out(g.const(0.0), "", MP.MP_METALLIC)
    g.out(c, "OFoam", MP.MP_OPACITY)          # the coverage of a lit layer on top of the water: foam at the weir
    slw = g.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, x=200)
    # Per centimetre. Peat and silt: blue is swallowed first, then red; what comes back out is a green-brown.
    # The sea (engine C): clearer water, grey-green over depth, turquoise over sand in the shallows.
    absn = g.custom("return lerp(R.rgb, S.rgb, saturate(K));", [("R", g.vector("Absorption", (0.0240, 0.0170, 0.0420))),
                    ("S", g.vector("SeaAbsorption", (0.0085, 0.0034, 0.0030))), ("K", c, "OSea")], F3, "AbsorptionMix")
    scat = g.custom("return lerp(R.rgb, S.rgb, saturate(K));", [("R", g.vector("Scattering", (0.0034, 0.0036, 0.0016))),
                    ("S", g.vector("SeaScattering", (0.0008, 0.0014, 0.0016))), ("K", c, "OSea")], F3, "ScatteringMix")
    g.link(absn, "", slw, "AbsorptionCoefficients")
    g.link(scat, "", slw, "ScatteringCoefficients")
    g.link(g.scalar("PhaseG", 0.5), "", slw, "PhaseG")
    g.link(g.scalar("ColorScaleBehindWater", 1.0), "", slw, "ColorScaleBehindWater")
    return g.finish()


def check_others():
    """The water and the ground cover as stand-alone functions, for the same syntax check."""
    return "\n".join([
        "Texture2D Ripples; SamplerState RipplesSampler; Texture2D KindMapT;",
        "float WaterFn(float3 WP, float Time, float Cover, float4 Flow, float Ripple, float Rough, float4 WindDir, float WindTime,"
        " float4 WeirA, float4 WeirB, float4 WeirC, float WeirTime, float Sheet, float4 ShipP0, float4 ShipP1, float4 ShipP2, float4 ShipP3, float4 ShipS, float4 ShipL, float SeaLevel, Texture2D KindMap, float4 KindRect, float2 UV, float3 VC, float3 VN, out float3 ONormal, out float OFoam, out float OBright, out float OLift, out float OSea)\n{\n" + WATER + "\n}",
        "Texture2D BaseTex; SamplerState BaseTexSampler; Texture2DArray TexD; SamplerState TexDSampler;",
        "\n".join(f"#define S_{d} {i}" for i, (d, _) in enumerate(TERRAIN_SLICES)),
        "float3 CoverColourFn(float2 UV, float3 WP, float3 VC, float A, float TR, float TG, float TB, float Look, float Herb, float OwnColour, float Brightness, float Occlusion, float FlowerTint,"
        " float4 GroundTint, float4 GrassTint, float GrassDry, float Snow)\n{\nconst float2 COVER[%d] = { %s };\n" % (len(TERRAIN_SLICES), ", ".join(["float2(4.0, 4.0)"] * len(TERRAIN_SLICES)))
        + COVER_COLOUR + "\n}",
        "float3 CoverWpoFn(float3 WP, float3 Cam, float3 Local, float A, float Rnd, float Limit, float ScaleZ, float Kind, float Date, float Herb, float GroundPx, float WindTime,"
        " float4 WindDir, float WindStrength, float Flowers, float Snow, float Season, float CropGrowth)\n{\n" + COVER_WPO + "\n}",
        "float4 main2(float4 p : SV_Position, float3 wp : TEXCOORD0) : SV_Target\n{\n    float3 n; float f;\n"
        "    float r = WaterFn(wp, 1, 3, 1, 1, 0.05, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, KindMapT, 1, wp.xy, 1, 1, n, f, f, f, f);\n"
        "    float3 c = CoverColourFn(wp.xy, wp, 1, 1, 1, 1, 1, 0, 0, 0.7, 1, 0.6, 0, 1, 1, 0, 0) + CoverWpoFn(wp, 0, wp, 1, 0.5, 0.1, 1, 0, 0.5, 0, 0.0001, 1, 1, 1, 1, 0, 0, 1);\n"
        "    return float4(c + n + r + f, 1);\n}",
    ])


if __name__ == "__main__":
    import sys
    here = os.path.dirname(os.path.abspath(__file__))
    if len(sys.argv) > 1 and sys.argv[1] == "--others":
        print(check_others())
    else:
        print(check_source(sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "..", "art", "2d", "world", "index.json")))
