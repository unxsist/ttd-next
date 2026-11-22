#include "WbStandIns.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbWorld.h"     // world-game: houses, rocks, the crossing

#include "Engine/StaticMesh.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	TMap<FName, TStrongObjectPtr<UStaticMesh>> GMine;

	const FColor Paving(176, 168, 152), EdgeLine(228, 220, 196), Brick(140, 84, 62), Slate(70, 74, 82), Timber(96, 72, 52), Black(24, 24, 26), Iron(60, 64, 70);

	/** A half slab of the platform (Blender axes, metres): x 0..8 m, from 1.75 m off the track to the tile's edge, top
	 *  0.95 m above the formation, on the left (Side +1) or right (-1); an end slab ramps down from x 5.3 m. */
	void HalfSlab(FWbKit& K, float Side, bool bEnd)
	{
		const float L = bEnd ? 5.3f : 8.0f;
		K.Box(FVector3f(L * 0.5f, Side * 4.875f, 0.325f), FVector3f(L, 6.25f, 1.25f), Paving);
		K.Box(FVector3f(L * 0.5f, Side * 1.9f, 0.96f), FVector3f(L, 0.3f, 0.02f), EdgeLine);
		if (bEnd) { K.Box(FVector3f(6.65f, Side * 4.875f, 0.1f), FVector3f(2.7f, 6.25f, 0.4f), Paving); }
	}
}

UStaticMesh* WbStandIns::Mesh(UWbGame* Game, FName Name)
{
	FWbAssets& A = Game->Assets();
	UStaticMesh* Art = A.Mesh(Name);
	if (!A.IsStandIn(Name)) { return Art; }
	if (const TStrongObjectPtr<UStaticMesh>* Found = GMine.Find(Name)) { return Found->Get(); }
	const FString N = Name.ToString().ToLower();
	if (N.StartsWith(TEXT("tw_")) || N.StartsWith(TEXT("sc_")) || N.StartsWith(TEXT("rd_"))) { return AWbWorld::PartMesh(Game, Name); }     // world-game
	FWbKit K;
	if (N.StartsWith(TEXT("st_plat_")))
	{
		HalfSlab(K, N.EndsWith(TEXT("_l")) ? 1.0f : -1.0f, N.StartsWith(TEXT("st_plat_end")));
	}
	else if (N == TEXT("st_building_l") || N == TEXT("st_building_r"))
	{
		// stands on the outer part of the slab (y 3.6 .. 8 m), its long side along the track
		const float S = N.EndsWith(TEXT("_l")) ? 1.0f : -1.0f;
		K.Box(FVector3f(0, S * 5.8f, 3.15f), FVector3f(12.0f, 3.4f, 4.4f), Brick);
		K.Box(FVector3f(0, S * 5.8f, 5.55f), FVector3f(12.6f, 3.9f, 0.4f), Slate);
		K.Box(FVector3f(0, S * 5.8f, 6.15f), FVector3f(11.6f, 2.2f, 0.9f), Slate);
		for (float X : { -3.0f, 0.0f, 3.0f }) { K.Box(FVector3f(X, S * 4.08f, 2.6f), FVector3f(1.2f, 0.05f, 1.8f), FColor(48, 54, 60)); }
	}
	else if (N.StartsWith(TEXT("st_"))) { return nullptr; }   // furniture: drawn when the art is there
	else if (N == TEXT("depot_shed"))
	{
		// a one-track engine shed over the tile, open doors at +X; its track comes from the rail
		const float L = 13.0f, Wd = 9.0f, Hw = 6.0f;
		for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(-1.0f, S * (Wd * 0.5f - 0.3f), Hw * 0.5f), FVector3f(L, 0.6f, Hw), Brick); }
		K.Box(FVector3f(-1.0f - L * 0.5f + 0.3f, 0, Hw * 0.5f), FVector3f(0.6f, Wd, Hw), Brick);
		K.Box(FVector3f(-1.0f, 0, Hw + 0.2f), FVector3f(L + 0.6f, Wd + 0.8f, 0.4f), Slate);
		K.Box(FVector3f(-1.0f, 0, Hw + 1.1f), FVector3f(L + 0.4f, Wd * 0.55f, 1.4f), Slate);
		K.Box(FVector3f(-1.0f, 0, Hw + 2.0f), FVector3f(L, 1.4f, 0.6f), Slate);
		// the doors stand open to both sides
		for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(L * 0.5f - 1.0f + 1.1f, S * (Wd * 0.5f + 0.9f), 2.6f), FVector3f(2.2f, 0.15f, 5.2f), FColor(70, 90, 64)); }
		K.Box(FVector3f(-1.0f, 0, 0.03f), FVector3f(L - 0.4f, Wd - 1.2f, 0.06f), FColor(90, 84, 76));
	}
	else if (N == TEXT("veh_tender_engine"))
	{
		// a larger engine and its tender, 8 m over buffers like the rest (TTD length)
		const FColor Body(40, 52, 78), Brass(170, 130, 60);
		K.Box(FVector3f(0, 0, 0.75f), FVector3f(7.4f, 2.3f, 0.5f), Black);
		for (float X : { -2.4f, -0.6f, 1.2f }) { for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(X, S * 0.85f, 0.65f), FVector3f(1.6f, 0.12f, 1.3f), Black); } }
		K.Prism(FVector3f(-3.5f, 0, 2.05f), 0.8f, 4.0f, 10, Body, true);
		K.Box(FVector3f(1.3f, 0, 2.3f), FVector3f(1.6f, 2.6f, 2.6f), Body);
		K.Box(FVector3f(1.3f, 0, 3.7f), FVector3f(1.9f, 2.8f, 0.2f), Black);
		K.Box(FVector3f(3.0f, 0, 1.75f), FVector3f(1.8f, 2.5f, 1.6f), Body);
		K.Prism(FVector3f(-3.0f, 0, 2.7f), 0.26f, 1.2f, 8, Black);
		K.Prism(FVector3f(-1.4f, 0, 2.75f), 0.32f, 0.5f, 8, Brass);
		for (float X : { -3.85f, 3.85f }) { K.Box(FVector3f(X, 0, 0.85f), FVector3f(0.3f, 2.4f, 0.35f), FColor(130, 30, 26)); }
	}
	else if (N == TEXT("veh_covered_van"))
	{
		const FColor Body(124, 112, 92), Roof(80, 80, 84);
		K.Box(FVector3f(0, 0, 0.7f), FVector3f(7.0f, 2.2f, 0.4f), Black);
		for (float X : { -2.2f, 2.2f }) { for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(X, S * 0.85f, 0.5f), FVector3f(1.0f, 0.12f, 1.0f), Black); } }
		K.Box(FVector3f(0, 0, 1.9f), FVector3f(6.8f, 2.6f, 2.0f), Body);
		K.Box(FVector3f(0, 0, 3.0f), FVector3f(7.0f, 2.7f, 0.25f), Roof);
		for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(0, S * 1.31f, 1.9f), FVector3f(1.8f, 0.04f, 1.8f), FColor(98, 86, 70)); }
		for (float X : { -3.7f, 3.7f }) { K.Box(FVector3f(X, 0, 0.85f), FVector3f(0.3f, 2.4f, 0.35f), Black); }
	}
	else { return Art; }
	UStaticMesh* M = K.Build(GetTransientPackage(), A.LitMaterial());
	GMine.Add(Name, TStrongObjectPtr<UStaticMesh>(M));
	return M;
}
