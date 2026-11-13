#include "WbSeason.h"
#include "WbTune.h"

namespace
{
	/** Periodic smooth interpolation through four values at spring, summer, autumn, winter. */
	float Key4(float S, float Spring, float Summer, float Autumn, float Winter)
	{
		const float V[4] = { Spring, Summer, Autumn, Winter };
		const float T = FMath::Frac(S) * 4.0f;
		const int32 I = FMath::FloorToInt(T) & 3;
		const float U = FMath::SmoothStep(0.0f, 1.0f, T - FMath::FloorToFloat(T));
		return FMath::Lerp(V[I], V[(I + 1) & 3], U);
	}

	FLinearColor Key4(float S, const FLinearColor& A, const FLinearColor& B, const FLinearColor& C, const FLinearColor& D)
	{
		return FLinearColor(Key4(S, A.R, B.R, C.R, D.R), Key4(S, A.G, B.G, C.G, D.G), Key4(S, A.B, B.B, C.B, D.B), 1.0f);
	}

	/** 0 outside [A, D], 1 inside [B, C], smooth in between; all on the season circle. */
	float Window(float S, float A, float B, float C, float D)
	{
		auto Rel = [A](float X) { return FMath::Frac(X - A + 1.0f); };
		const float X = Rel(S), XB = Rel(B), XC = Rel(C), XD = Rel(D);
		if (X > XD) { return 0.0f; }
		if (X < XB) { return FMath::SmoothStep(0.0f, 1.0f, XB > 0.0f ? X / XB : 1.0f); }
		if (X <= XC) { return 1.0f; }
		return 1.0f - FMath::SmoothStep(0.0f, 1.0f, (X - XC) / FMath::Max(XD - XC, 1e-4f));
	}
}

FWbSeasonState FWbSeasonState::Evaluate(float Season)
{
	const FWbTune& T = FWbTune::Get();
	const float S = FMath::Frac(Season);
	FWbSeasonState R;
	R.Season = S;

	// One curated sun per season: late-spring gold, high bright summer, low amber autumn,
	// very low warm winter sun over blue snow shadows.
	R.SunElevation = Key4(S, T.F(TEXT("sun.elev.spring"), 35.0f), T.F(TEXT("sun.elev.summer"), 47.0f), T.F(TEXT("sun.elev.autumn"), 27.0f), T.F(TEXT("sun.elev.winter"), 17.0f));
	R.SunBearing = Key4(S, T.F(TEXT("sun.bearing.spring"), 292.5f), T.F(TEXT("sun.bearing.summer"), 286.0f), T.F(TEXT("sun.bearing.autumn"), 290.0f), T.F(TEXT("sun.bearing.winter"), 280.0f));
	R.SunColor = Key4(S, T.C(TEXT("sun.color.spring"), FLinearColor(1.0f, 0.90f, 0.74f)), T.C(TEXT("sun.color.summer"), FLinearColor(1.0f, 0.94f, 0.82f)),
	                     T.C(TEXT("sun.color.autumn"), FLinearColor(1.0f, 0.84f, 0.62f)), T.C(TEXT("sun.color.winter"), FLinearColor(1.0f, 0.83f, 0.66f)));
	R.SunLux = T.F(TEXT("sun.lux"), 9.0f) * Key4(S, 1.0f, T.F(TEXT("sun.lux.summer"), 1.12f), T.F(TEXT("sun.lux.autumn"), 0.92f), T.F(TEXT("sun.lux.winter"), 0.80f));
	R.SkyIntensity = T.F(TEXT("sky.intensity"), 1.0f) * Key4(S, 1.0f, 1.0f, 1.0f, 1.15f);
	R.SkyTint = Key4(S, T.C(TEXT("sky.tint.spring"), FLinearColor(0.92f, 0.96f, 1.0f)), T.C(TEXT("sky.tint.summer"), FLinearColor(0.94f, 0.97f, 1.0f)),
	                    T.C(TEXT("sky.tint.autumn"), FLinearColor(0.98f, 0.95f, 0.96f)), T.C(TEXT("sky.tint.winter"), FLinearColor(0.86f, 0.92f, 1.0f)));
	R.HazeColor = Key4(S, T.C(TEXT("haze.color.spring"), FLinearColor(1.0f, 0.90f, 0.72f)), T.C(TEXT("haze.color.summer"), FLinearColor(0.95f, 0.93f, 0.85f)),
	                      T.C(TEXT("haze.color.autumn"), FLinearColor(1.0f, 0.84f, 0.62f)), T.C(TEXT("haze.color.winter"), FLinearColor(0.84f, 0.90f, 1.0f)));
	R.HazeDensity = Key4(S, T.F(TEXT("haze.density.spring"), 1.0f), T.F(TEXT("haze.density.summer"), 0.7f), T.F(TEXT("haze.density.autumn"), 1.5f), T.F(TEXT("haze.density.winter"), 1.1f));
	R.Mist = Key4(S, T.F(TEXT("mist.spring"), 0.12f), T.F(TEXT("mist.summer"), 0.0f), T.F(TEXT("mist.autumn"), 1.0f), T.F(TEXT("mist.winter"), 0.55f));
	R.CloudCover = Key4(S, T.F(TEXT("cloud.cover.spring"), -0.15f), T.F(TEXT("cloud.cover.summer"), -0.28f), T.F(TEXT("cloud.cover.autumn"), -0.02f), T.F(TEXT("cloud.cover.winter"), -0.12f));
	R.ExposureBias = Key4(S, 0.0f, T.F(TEXT("exposure.summer"), -0.05f), T.F(TEXT("exposure.autumn"), 0.10f), T.F(TEXT("exposure.winter"), -0.35f));
	R.Saturation = Key4(S, 1.0f, 1.0f, 1.03f, 0.96f);

	// Snow falls through late autumn, lies all winter, melts into early spring.
	R.Snow = Window(S, 0.62f, 0.70f, 0.86f, 0.94f);
	// Leaves: bare from late autumn, bud in late winter, full by spring.
	R.Leaf = 1.0f - Window(S, 0.54f, 0.66f, 0.88f, 0.985f);
	R.Blossom = Window(S, 0.90f, 0.97f, 0.03f, 0.10f);
	R.Flowers = Window(S, 0.93f, 0.99f, 0.22f, 0.36f);
	R.GrassDry = Key4(S, 0.0f, 0.22f, 0.45f, 0.65f);
	// Cereals: green in spring, ripe gold by high summer, cut to stubble in autumn, bare in winter.
	R.CropGrowth = 1.0f - Window(S, 0.40f, 0.47f, 0.82f, 0.93f);
	R.CropRipe = Window(S, 0.12f, 0.24f, 0.48f, 0.56f);
	R.Stubble = Window(S, 0.38f, 0.45f, 0.58f, 0.68f);
	R.RapeBloom = Window(S, 0.90f, 0.96f, 0.06f, 0.14f);

	R.FoliageTint = Key4(S, T.C(TEXT("foliage.spring"), FLinearColor(1.06f, 1.08f, 0.80f)), T.C(TEXT("foliage.summer"), FLinearColor(0.80f, 0.92f, 0.72f)),
	                        T.C(TEXT("foliage.autumn"), FLinearColor(1.75f, 0.92f, 0.30f)), T.C(TEXT("foliage.winter"), FLinearColor(1.20f, 0.80f, 0.45f)));
	R.FoliageTint2 = Key4(S, T.C(TEXT("foliage2.spring"), FLinearColor(0.96f, 1.10f, 0.74f)), T.C(TEXT("foliage2.summer"), FLinearColor(0.74f, 0.90f, 0.66f)),
	                         T.C(TEXT("foliage2.autumn"), FLinearColor(2.10f, 1.35f, 0.28f)), T.C(TEXT("foliage2.winter"), FLinearColor(1.40f, 0.95f, 0.40f)));
	R.GrassTint = Key4(S, T.C(TEXT("grass.spring"), FLinearColor(1.0f, 1.04f, 0.92f)), T.C(TEXT("grass.summer"), FLinearColor(0.92f, 0.98f, 0.84f)),
	                      T.C(TEXT("grass.autumn"), FLinearColor(1.08f, 0.98f, 0.74f)), T.C(TEXT("grass.winter"), FLinearColor(0.98f, 0.92f, 0.76f)));
	return R;
}
