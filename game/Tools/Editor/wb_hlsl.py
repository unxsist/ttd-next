"""HLSL shared by the material builders. Custom nodes cannot define functions, so helpers live in a struct."""

FN = r"""
struct WbFn
{
    float hash(float2 p)
    {
        p = frac(p * float2(0.1031, 0.1030));
        p += dot(p, p.yx + 33.33);
        return frac((p.x + p.y) * p.x);
    }
    float noise(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + float2(1, 1)), f.x), f.y);
    }
    float fbm(float2 p)
    {
        return 0.5 * noise(p) + 0.3 * noise(p * 2.13 + 7.1) + 0.2 * noise(p * 4.71 + 3.3);
    }
    float hash3(float3 p)
    {
        p = frac(p * 0.1031);
        p += dot(p, p.zyx + 31.32);
        return frac((p.x + p.y) * p.z);
    }
    float noise3(float3 p)
    {
        float3 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        float a = lerp(lerp(hash3(i), hash3(i + float3(1, 0, 0)), f.x), lerp(hash3(i + float3(0, 1, 0)), hash3(i + float3(1, 1, 0)), f.x), f.y);
        float b = lerp(lerp(hash3(i + float3(0, 0, 1)), hash3(i + float3(1, 0, 1)), f.x), lerp(hash3(i + float3(0, 1, 1)), hash3(i + float3(1, 1, 1)), f.x), f.y);
        return lerp(a, b, f.z);
    }
    // FWbSeasonState's Window (WbSeason.cpp): 0 outside [A, D], 1 inside [B, C], smooth between; on the season circle
    float window(float s, float a, float b, float c, float d)
    {
        float x = frac(s - a + 1.0), xb = frac(b - a + 1.0), xc = frac(c - a + 1.0), xd = frac(d - a + 1.0);
        if (x > xd) { return 0.0; }
        if (x < xb) { return smoothstep(0.0, 1.0, xb > 0.0 ? x / xb : 1.0); }
        if (x <= xc) { return 1.0; }
        return 1.0 - smoothstep(0.0, 1.0, (x - xc) / max(xd - xc, 1e-4));
    }
};
WbFn fn;
"""

# ------------------------------------------------------------------------------------------
# The shared season function for opaque surfaces: snow on everything that faces up.
# Inputs: Base (rgb), Rough, N (world normal with detail), SN (smooth world normal), WP (world cm),
#         Scale (0 = this surface never takes snow), Snow (MPC, 0..1)
# Returns rgb; extra outputs ORough, ONormal, OSnow.
SEASON_SURFACE = FN + r"""
float up = saturate(SN.z);
float2 m = WP.xy * 0.01;
float n = fn.fbm(m * 0.45) * 0.7 + fn.noise(m * 3.1) * 0.3;
// Snow lies first on flat tops and in patches, then on steeper and steeper faces.
float edge = lerp(1.04, 0.34, Snow);
float cover = saturate((up - edge) / 0.14 + (n - 0.5) * 2.2 * (1.0 - Snow));
cover *= saturate(Snow * 5.0) * saturate(Scale);
// A little of the surface shows through thin snow; deep snow is clean and slightly blue in its own shade.
float3 snowCol = lerp(float3(0.66, 0.72, 0.82), float3(0.80, 0.82, 0.85), saturate(up * 1.2 - 0.2 + (n - 0.5) * 0.3));
ORough = lerp(Rough, 0.62 + 0.12 * n, cover);
ONormal = normalize(lerp(N, SN, cover * 0.85));
OSnow = cover;
return lerp(Base, snowCol, cover);
"""

# ------------------------------------------------------------------------------------------
# The shared season function for foliage: tint, blossom, leaf fall.
# Inputs: Base (rgb), WP (world cm), Rnd (0..1 per tree), Evergreen (0/1), CanBlossom (0/1),
#         Tint1, Tint2 (MPC rgb), Leaf, Blossom (MPC)
# Returns rgb; extra output OMask (opacity mask, 1 = leaf present).
SEASON_FOLIAGE = FN + r"""
float3 tint = lerp(Tint1, Tint2, smoothstep(0.25, 0.75, Rnd));
float cell = fn.noise3(WP * (1.0 / 22.0));
float speck = fn.noise3(WP * (1.0 / 6.0));
float3 col = Base;
if (CanBlossom > 0.5)
{
    // A blossom layer: its own mesh, there only while the trees flower, coming and going in specks.
    float bl = saturate(Blossom * 1.25 - Rnd * 0.25);
    OMask = speck * 0.65 + cell * 0.35 < bl * 1.04 - 0.02 ? 1.0 : 0.0;
}
else
{
    col = Base * lerp(tint, float3(1, 1, 1), Evergreen);
    // Leaves drop in clumps, each tree at its own pace: a cell of the crown is there or it is not.
    float leaf = lerp(saturate(Leaf * 1.35 - Rnd * 0.35), 1.0, Evergreen);
    OMask = cell * 0.8 + speck * 0.2 < leaf * 1.02 - 0.01 ? 1.0 : 0.0;
}
return col;
"""
