// Step 2a: the first chain in the world (WbChainDraw.h).
#include "WbChainDraw.h"
#include "WbTools.h"
#include "WbAssets.h"
#include "WbBuildFx.h"
#include "WbCamera.h"
#include "WbChain.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbStandIns.h"
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"
#include "WbAudio.h"
#include "WbCover.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	TMap<FName, TStrongObjectPtr<UStaticMesh>> GChainMeshes;

	const FColor Earth(112, 92, 66), Chips(150, 124, 86), LogEnd(176, 140, 92), Bark(92, 70, 50), Plank(196, 164, 118), Stone(132, 128, 120),
		BrickC(140, 84, 62), SlateC(70, 74, 82), TimberC(104, 78, 54), Iron(60, 64, 70), White(240, 240, 236),
		CoalC(34, 34, 38), OreC(128, 74, 54);

	/** A neat log pile (Blender axes, metres): logs along Y, Layers layers high, over x X0..X1 at y Y0..Y1. */
	void LogPile(FWbKit& K, float X0, float X1, float Y0, float Y1, int32 Layers, float R = 0.3f)
	{
		K.Box(FVector3f((X0 + X1) * 0.5f, Y0 + 0.8f, 0.1f), FVector3f(X1 - X0, 0.3f, 0.2f), Bark);
		K.Box(FVector3f((X0 + X1) * 0.5f, Y1 - 0.8f, 0.1f), FVector3f(X1 - X0, 0.3f, 0.2f), Bark);
		for (int32 L = 0; L < Layers; ++L)
		{
			const float Z = 0.2f + R + L * R * 1.75f;
			for (float X = X0 + R + (L % 2) * R; X <= X1 - R; X += 2.0f * R)
			{
				K.Box(FVector3f(X, (Y0 + Y1) * 0.5f, Z), FVector3f(R * 1.8f, Y1 - Y0, R * 1.8f), (L + int32(X * 3)) % 3 ? Bark : LogEnd);
			}
		}
	}

	/** Stacks of planks with sticks between the layers over x X0..X1, y Y0..Y1, Layers layers. */
	void PlankStack(FWbKit& K, float X0, float X1, float Y0, float Y1, int32 Layers)
	{
		K.Box(FVector3f((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, 0.1f), FVector3f(X1 - X0, Y1 - Y0, 0.2f), Bark);
		for (int32 L = 0; L < Layers; ++L)
		{
			K.Box(FVector3f((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, 0.38f + L * 0.42f), FVector3f(X1 - X0, Y1 - Y0, 0.34f), Plank);
		}
	}
}

AWbChainDraw::AWbChainDraw()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UStaticMesh* AWbChainDraw::PartMesh(UWbGame* Game, FName Name)
{
	FWbAssets& A = Game->Assets();
	const FString N = Name.ToString().ToLower();
	// chain_reach and chain_ring are the game's own shapes (a tint and a ring of light), never art: not asked of the
	// assets, so they are not counted as stand-ins
	const bool bOwn = N.StartsWith(TEXT("chain_"));
	UStaticMesh* Art = bOwn ? nullptr : A.Mesh(Name);
	if (!bOwn && !A.IsStandIn(Name)) { return Art; }
	if (const TStrongObjectPtr<UStaticMesh>* Found = GChainMeshes.Find(Name)) { return Found->Get(); }
	FWbKit K;
	auto Level = [&N]() { return FCString::Atoi(*N.Right(1)); };
	if (N == TEXT("wk_camp"))
	{
		// a trodden patch, a log hut, a saw pit, a loading bank along +X (the notes of step 2a-assets)
		K.Box(FVector3f(0, 0, 0.01f), FVector3f(31.0f, 31.0f, 0.04f), Earth);
		K.Box(FVector3f(-6.0f, 6.0f, 1.6f), FVector3f(7.0f, 5.0f, 3.2f), TimberC);
		K.Box(FVector3f(-6.0f, 6.0f, 3.6f), FVector3f(7.6f, 5.6f, 0.8f), SlateC);
		K.Prism(FVector3f(-4.0f, 7.5f, 3.2f), 0.18f, 2.2f, 6, Iron);
		K.Box(FVector3f(-6.0f, -6.0f, 0.5f), FVector3f(5.0f, 1.2f, 1.0f), Chips);
		K.Box(FVector3f(-6.0f, -6.0f, 1.2f), FVector3f(6.0f, 0.6f, 0.6f), Bark);
		K.Box(FVector3f(14.8f, 0, 0.55f), FVector3f(1.4f, 28.0f, 1.1f), TimberC);
		for (float Y : { -11.0f, -3.0f, 6.0f }) { K.Box(FVector3f(-12.0f, Y, 0.35f), FVector3f(6.0f, 0.7f, 0.7f), Bark); }
	}
	else if (N.StartsWith(TEXT("wk_camp_logs_"))) { const int32 L = Level(); LogPile(K, 3.0f, 3.0f + 1.2f + 2.0f * L, -10.0f, 10.0f, L == 0 ? 0 : L + 1); }
	else if (N == TEXT("wk_sawmill"))
	{
		K.Box(FVector3f(0, 0, 0.01f), FVector3f(47.0f, 31.0f, 0.04f), Earth);
		K.Box(FVector3f(0, 2.0f, 0.4f), FVector3f(18.0f, 10.0f, 0.8f), Stone);
		for (float X : { -8.5f, -3.0f, 3.0f, 8.5f }) { for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(X, 2.0f + S * 4.6f, 3.0f), FVector3f(0.4f, 0.4f, 4.4f), TimberC); } }
		K.Box(FVector3f(0, 2.0f, 5.6f), FVector3f(19.0f, 11.0f, 0.5f), SlateC);
		K.Box(FVector3f(0, 2.0f, 6.6f), FVector3f(18.0f, 5.0f, 1.4f), SlateC);
		K.Box(FVector3f(13.0f, 4.0f, 3.0f), FVector3f(5.0f, 6.0f, 6.0f), BrickC);
		K.Prism(FVector3f(13.0f, 6.0f, 6.0f), 0.8f, 11.0f, 10, BrickC);
		K.Box(FVector3f(-17.5f, 8.0f, 0.05f), FVector3f(9.0f, 10.0f, 0.1f), FColor(70, 92, 96));
		K.Box(FVector3f(0, -15.0f, 0.55f), FVector3f(46.0f, 1.4f, 1.1f), TimberC);
	}
	else if (N.StartsWith(TEXT("wk_sawmill_logs_"))) { const int32 L = Level(); LogPile(K, -22.0f, -22.0f + 1.2f + 2.4f * L, -13.0f, -4.0f, L == 0 ? 0 : L + 1); }
	else if (N.StartsWith(TEXT("wk_sawmill_timber_")))
	{
		const int32 L = Level();
		for (int32 S = 0; S < 3; ++S) { PlankStack(K, 12.0f, 22.5f, -11.0f + S * 8.0f, -5.0f + S * 8.0f, S < L ? 2 + L : (L > 0 && S == L ? 1 : 0)); }
	}
	else if (N.StartsWith(TEXT("st_goods_logs")) || N.StartsWith(TEXT("st_goods_timber")))
	{
		// on the platform's front-left half (x 0.3 .. 4.4, y 2.6 .. 6.9, top at 0.95); _r is the mirror
		const float S = N.EndsWith(TEXT("_r")) ? -1.0f : 1.0f;
		const int32 L = FCString::Atoi(*N.Mid(N.Len() - 3, 1));
		FWbKit P;
		if (N.Contains(TEXT("logs"))) { for (int32 i = 0; i < L + 1; ++i) { K.Box(FVector3f(2.35f, S * 4.75f, 1.2f + i * 0.45f), FVector3f(3.8f, 3.6f - i * 0.8f, 0.42f), i % 2 ? LogEnd : Bark); } }
		else { for (int32 i = 0; i < L + 1; ++i) { K.Box(FVector3f(2.35f, S * (L == 3 && i > 1 ? 5.9f : 4.75f), 1.2f + (i % 3) * 0.42f), FVector3f(3.6f, 2.0f, 0.34f), Plank); } }
	}
	else if (N == TEXT("veh_wagon_log"))
	{
		K.Box(FVector3f(0, 0, 0.7f), FVector3f(7.0f, 2.3f, 0.35f), FColor(24, 24, 26));
		for (float X : { -2.6f, 0.0f, 2.6f }) { K.Box(FVector3f(X, 0, 1.0f), FVector3f(0.3f, 2.5f, 0.25f), TimberC); for (float S : { -1.0f, 1.0f }) { K.Box(FVector3f(X, S * 1.2f, 1.6f), FVector3f(0.1f, 0.1f, 1.1f), Iron); } }
		for (float X : { -3.7f, 3.7f }) { K.Box(FVector3f(X, 0, 0.85f), FVector3f(0.3f, 2.4f, 0.35f), FColor(24, 24, 26)); }
	}
	else if (N == TEXT("veh_load_logs")) { for (int32 i = 0; i < 6; ++i) { K.Box(FVector3f(0, -0.9f + (i % 4) * 0.6f, 1.4f + (i / 4) * 0.5f), FVector3f(7.2f, 0.5f, 0.5f), i % 2 ? Bark : LogEnd); } }
	else if (N == TEXT("veh_load_timber")) { K.Box(FVector3f(0, 0, 1.55f), FVector3f(6.4f, 2.0f, 0.9f), Plank); }
	// ---- 2b: stand-ins for the first age's parts (the notes of step 2b-assets) until art-age's meshes are imported ----
	else if (N == TEXT("veh_load_coal")) { K.Box(FVector3f(0, 0, 1.7f), FVector3f(6.2f, 2.0f, 0.7f), CoalC); K.Box(FVector3f(0, 0, 2.15f), FVector3f(4.6f, 1.4f, 0.4f), CoalC); }
	else if (N == TEXT("veh_load_ore")) { K.Box(FVector3f(0, 0, 1.6f), FVector3f(6.2f, 2.0f, 0.5f), OreC); K.Box(FVector3f(0, 0, 1.95f), FVector3f(4.2f, 1.3f, 0.3f), OreC); }
	else if (N == TEXT("veh_load_iron")) { for (float X : { -1.7f, 1.7f }) { K.Box(FVector3f(X, 0, 1.35f), FVector3f(2.8f, 1.6f, 0.5f), Iron); } }
	else if (N == TEXT("veh_goods_engine"))
	{
		const FColor Body(44, 60, 52);
		K.Box(FVector3f(0, 0, 0.95f), FVector3f(7.6f, 2.4f, 0.5f), FColor(24, 24, 26));
		K.Prism(FVector3f(-0.4f, 0, 2.5f), 1.0f, 4.2f, 10, Body, true);
		K.Box(FVector3f(-0.9f, 0, 2.6f), FVector3f(1.7f, 2.7f, 2.8f), Body);
		K.Box(FVector3f(-2.9f, 0, 2.0f), FVector3f(2.0f, 2.6f, 1.8f), Body);
		K.Prism(FVector3f(3.05f, 0, 3.4f), 0.3f, 0.6f, 8, FColor(24, 24, 26));
	}
	else if (N == TEXT("wk_pit"))
	{
		// a headframe over the shaft, an engine house with a chimney, a screen shed along +X
		K.Box(FVector3f(0, 0, 0.01f), FVector3f(31.0f, 31.0f, 0.04f), Earth);
		for (float Sx : { -1.0f, 1.0f }) { for (float Sy : { -1.0f, 1.0f }) { K.Box(FVector3f(-2.0f + Sx * 1.8f, -3.0f + Sy * 1.8f, 5.6f), FVector3f(0.4f, 0.4f, 11.2f), TimberC); } }
		K.Box(FVector3f(-2.0f, -3.0f, 11.2f), FVector3f(4.2f, 4.2f, 0.4f), TimberC);
		K.Box(FVector3f(-12.0f, 4.5f, 2.6f), FVector3f(6.0f, 8.0f, 5.2f), BrickC);
		K.Prism(FVector3f(-12.0f, 4.5f, 5.2f), 0.7f, 7.8f, 10, BrickC);
		K.Box(FVector3f(12.5f, 0, 4.2f), FVector3f(5.0f, 20.0f, 3.0f), TimberC);
		K.Box(FVector3f(12.5f, 0, 6.0f), FVector3f(5.6f, 20.6f, 0.5f), SlateC);
	}
	else if (N.StartsWith(TEXT("wk_pit_coal_"))) { const int32 L = Level(); K.Box(FVector3f(7.5f, 9.75f, 0.15f), FVector3f(12.0f, 10.5f, 0.3f), Bark); if (L > 0) { K.Box(FVector3f(7.5f, 9.75f, 0.3f + 0.4f * L), FVector3f(3.0f + 2.2f * L, 3.0f + 1.8f * L, 0.8f * L), CoalC); } }
	else if (N == TEXT("wk_pit_shut") || N == TEXT("wk_mine_shut"))
	{
		// boarded up: a paling across the open side
		for (float Y = -14.0f; Y <= 14.0f; Y += 2.0f) { K.Box(FVector3f(15.2f, Y, 1.0f), FVector3f(0.15f, 1.6f, 2.0f), Plank); }
		K.Box(FVector3f(N == TEXT("wk_pit_shut") ? -2.0f : -3.0f, N == TEXT("wk_pit_shut") ? -3.0f : -2.0f, 1.2f), FVector3f(4.4f, 4.4f, 2.4f), Plank);
	}
	else if (N == TEXT("wk_mine"))
	{
		// a crag with an adit, a tramway to an ore bin at the +X edge
		K.Box(FVector3f(0, 0, 0.01f), FVector3f(31.0f, 31.0f, 0.04f), Earth);
		K.Box(FVector3f(-9.0f, 0, 3.6f), FVector3f(13.0f, 28.0f, 7.2f), Stone);
		K.Box(FVector3f(-3.0f, -2.0f, 3.0f), FVector3f(1.2f, 2.6f, 2.6f), FColor(30, 28, 26));
		K.Box(FVector3f(4.0f, -2.0f, 3.9f), FVector3f(14.0f, 1.6f, 0.3f), TimberC);
		K.Box(FVector3f(12.5f, -2.0f, 3.2f), FVector3f(5.0f, 6.0f, 3.4f), TimberC);
	}
	else if (N.StartsWith(TEXT("wk_mine_ore_"))) { const int32 L = Level(); if (L > 0) { K.Box(FVector3f(8.5f, 8.0f, 0.3f * L), FVector3f(2.5f + 2.0f * L, 2.5f + 2.0f * L, 0.6f * L), OreC); } else { K.Box(FVector3f(8.5f, 8.0f, 0.05f), FVector3f(4.0f, 4.0f, 0.1f), Earth); } }
	else if (N == TEXT("wk_ironworks"))
	{
		// the blast furnace with its stoves, the casting shed, the tall chimney, bays at -X, the iron yard at +X
		K.Box(FVector3f(0, 0, 0.01f), FVector3f(63.0f, 47.0f, 0.04f), Earth);
		K.Prism(FVector3f(-2.0f, 2.0f, 0.0f), 4.2f, 19.6f, 12, BrickC);
		for (float Y : { 8.0f, 12.0f, 16.0f }) { K.Prism(FVector3f(-10.0f, Y, 0.0f), 1.8f, 12.0f, 10, Iron); }
		K.Box(FVector3f(8.0f, -4.0f, 4.0f), FVector3f(16.0f, 12.0f, 8.0f), BrickC);
		K.Box(FVector3f(8.0f, -4.0f, 8.6f), FVector3f(16.8f, 12.8f, 1.2f), SlateC);
		K.Prism(FVector3f(9.0f, 16.0f, 0.0f), 1.6f, 30.0f, 12, BrickC);
		K.Box(FVector3f(18.0f, 12.0f, 3.5f), FVector3f(10.0f, 8.0f, 7.0f), BrickC);
		K.Box(FVector3f(0, -23.0f, 0.55f), FVector3f(62.0f, 1.4f, 1.1f), TimberC);
		for (float Y : { 14.75f, -10.75f }) { K.Box(FVector3f(-25.0f, Y, 0.6f), FVector3f(12.0f, 14.0f, 1.2f), Stone); }
	}
	else if (N.StartsWith(TEXT("wk_ironworks_ore_"))) { const int32 L = Level(); if (L > 0) { K.Box(FVector3f(-25.0f, 14.75f, 1.2f + 0.3f * L), FVector3f(10.0f, 12.0f, 0.6f * L), OreC); } else { K.Box(FVector3f(-25.0f, 14.75f, 1.25f), FVector3f(1.0f, 1.0f, 0.1f), Stone); } }
	else if (N.StartsWith(TEXT("wk_ironworks_coal_"))) { const int32 L = Level(); if (L > 0) { K.Box(FVector3f(-25.0f, -10.75f, 1.2f + 0.3f * L), FVector3f(10.0f, 12.0f, 0.6f * L), CoalC); } else { K.Box(FVector3f(-25.0f, -10.75f, 1.25f), FVector3f(1.0f, 1.0f, 0.1f), Stone); } }
	else if (N.StartsWith(TEXT("wk_ironworks_iron_"))) { const int32 L = Level(); K.Box(FVector3f(26.75f, -5.0f, 0.15f), FVector3f(8.0f, 24.0f, 0.3f), Bark); for (int32 i = 0; i < L; ++i) { K.Box(FVector3f(26.75f, -15.0f + i * 6.0f, 0.9f), FVector3f(6.0f, 4.0f, 1.2f), Iron); } }
	else if (N.StartsWith(TEXT("st_goods_coal")) || N.StartsWith(TEXT("st_goods_ore")) || N.StartsWith(TEXT("st_goods_iron")))
	{
		const float S = N.EndsWith(TEXT("_r")) ? -1.0f : 1.0f;
		const int32 L = FCString::Atoi(*N.Mid(N.Len() - 3, 1));
		const FColor Cc = N.Contains(TEXT("coal")) ? CoalC : N.Contains(TEXT("ore")) ? OreC : Iron;
		K.Box(FVector3f(2.35f, S * 4.75f, 1.0f + 0.2f * L), FVector3f(3.6f, 1.2f + 0.8f * L, 0.4f * L), Cc);
	}
	else if (N == TEXT("tw_site_s") || N == TEXT("tw_site_l"))
	{
		// a plot being built on: walls to the window heads, pole scaffolding on the road side (+X)
		const float Wd = N == TEXT("tw_site_l") ? 15.0f : 9.0f, Hh = N == TEXT("tw_site_l") ? 5.0f : 3.0f;
		K.Box(FVector3f(1.0f, 0, 0.02f), FVector3f(11.0f, Wd + 2.0f, 0.04f), Earth);
		for (float Sy : { -1.0f, 1.0f }) { K.Box(FVector3f(1.2f, Sy * Wd * 0.5f, Hh * 0.5f), FVector3f(8.0f, 0.4f, Hh), BrickC); }
		for (float Sx : { -2.8f, 5.2f }) { K.Box(FVector3f(Sx, 0, Hh * 0.5f), FVector3f(0.4f, Wd, Hh), BrickC); }
		for (float Y = -Wd * 0.5f; Y <= Wd * 0.5f + 0.1f; Y += Wd / 3.0f) { K.Box(FVector3f(6.4f, Y, (Hh + 1.5f) * 0.5f), FVector3f(0.14f, 0.14f, Hh + 1.5f), TimberC); }
		K.Box(FVector3f(6.0f, 0, Hh * 0.6f), FVector3f(1.0f, Wd, 0.1f), Plank);
	}
	else if (N == TEXT("chain_reach")) { K.Box(FVector3f(0, 0, 0), FVector3f(15.6f, 15.6f, 0.06f), White); }
	else if (N == TEXT("chain_ring"))
	{
		// a flat ring of radius 1 m, 0.12 m wide (scaled by the event)
		const int32 Seg = 32;
		for (int32 i = 0; i < Seg; ++i)
		{
			const float A0 = 2.0f * PI * i / Seg, A1 = 2.0f * PI * (i + 1) / Seg;
			const FVector3f O0(FMath::Cos(A0), FMath::Sin(A0), 0), O1(FMath::Cos(A1), FMath::Sin(A1), 0);
			K.Quad(O0 * 0.94f, O1 * 0.94f, O1 * 1.06f, O0 * 1.06f, White);
			K.Quad(O0 * 1.06f, O1 * 1.06f, O1 * 0.94f, O0 * 0.94f, White);
		}
	}
	else { return Art; }
	UStaticMesh* M = K.Build(GetTransientPackage(), A.LitMaterial());
	GChainMeshes.Add(Name, TStrongObjectPtr<UStaticMesh>(M));
	return M;
}

void AWbChainDraw::Init(UWbGame* InGame)
{
	Game = InGame;
	// The ghost material (/Game/Wb/M_WbGhost, game/Tools/Editor/wb_materials.py). A checkout that has not built it
	// would draw every dynamic instance of it as the engine's grey checker: then nothing translucent is drawn here
	// (SafeGhost), and the log says so once.
	UMaterialInterface* G = Game->Assets().GhostMaterial();
	if (!G) { UE_LOG(LogWb, Warning, TEXT("LogWb: no /Game/Wb/M_WbGhost in this checkout (build game/Tools/Editor/wb_materials.py): the Works ghost, its reach and the node ring are not drawn")); }
	GhostMid = UMaterialInstanceDynamic::Create(G, this);
	GhostMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.build"), FLinearColor(0.80f, 0.96f, 1.0f)));
	GhostMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("ghost.opacity"), 0.62f));
	RedMid = UMaterialInstanceDynamic::Create(G, this);
	RedMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.refused"), FLinearColor(1.0f, 0.16f, 0.10f)));
	RedMid->SetScalarParameterValue(TEXT("Opacity"), 0.66f);
	// the reach: a faint teal wash and a thin teal outline (the interface's accent), in the ghost's style
	ReachMid = UMaterialInstanceDynamic::Create(G, this);
	ReachMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("chain.reach_color"), FLinearColor(0.30f, 0.78f, 0.74f)));
	ReachMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("chain.reach_opacity"), 0.0f));
	ReachLineMid = UMaterialInstanceDynamic::Create(G, this);
	ReachLineMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("chain.reach_line_color"), FLinearColor(0.36f, 0.86f, 0.80f)));
	ReachLineMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("chain.reach_line_opacity"), 0.75f));
	SmokeSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Tiles/Fx/NS_Steam.NS_Steam"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

UMaterialInterface* AWbChainDraw::SafeGhost() const
{
	return Game && Game->Assets().GhostMaterial() ? Game->Assets().GhostMaterial() : nullptr;
}

bool AWbChainDraw::IsReachShown() const
{
	// while a station's flash plays (after it is built) only a reach being dragged out counts as one being placed
	if (FlashArea.Area() > 0 && FPlatformTime::Seconds() < FlashUntil && Game && !Game->Tools().IsDragging()
		&& (ReachArea == FlashArea || Game->Tools().GetTool() == EWbTool::Station)) { return false; }
	return ReachShown.Area() > 0;
}

void AWbChainDraw::FlashReach(FIntRect Area, bool bRed)
{
	FlashArea = Area;
	bFlashRed = bRed;
	FlashUntil = FPlatformTime::Seconds() + FWbTune::Get().F(bRed ? TEXT("chain.reach_flash_red_s") : TEXT("chain.reach_flash_s"), bRed ? 4.0f : 2.5f);
	ReachShown = FIntRect(0, 0, 0, 0);     // drawn afresh
	ShowReach(false);
}

void AWbChainDraw::ShowReach(bool bShow, FIntRect Area)
{
	// step 3 round 2: a station just built shows its reach for a moment, whenever nothing else is being placed
	bool bRed = false;
	if (!bShow && FPlatformTime::Seconds() < FlashUntil && FlashArea.Area() > 0) { bShow = true; Area = FlashArea; bRed = bFlashRed; }
	if (bShow && ReachMid && ReachLineMid && bRed != bReachRed)
	{
		bReachRed = bRed;
		const FWbTune& Tu = FWbTune::Get();
		ReachMid->SetVectorParameterValue(TEXT("Color"), bRed ? Tu.C(TEXT("chain.reach_red_color"), FLinearColor(0.80f, 0.22f, 0.16f)) : Tu.C(TEXT("chain.reach_color"), FLinearColor(0.30f, 0.78f, 0.74f)));
		ReachLineMid->SetVectorParameterValue(TEXT("Color"), bRed ? Tu.C(TEXT("chain.reach_red_color"), FLinearColor(0.80f, 0.22f, 0.16f)) : Tu.C(TEXT("chain.reach_line_color"), FLinearColor(0.36f, 0.86f, 0.80f)));
		ReachMid->SetScalarParameterValue(TEXT("Opacity"), bRed ? Tu.F(TEXT("chain.reach_red_opacity"), 0.12f) : Tu.F(TEXT("chain.reach_opacity"), 0.0f));
	}
	if (!bShow || !SafeGhost())
	{
		if (ReachComp && ReachComp->GetNumSections() > 0) { ReachComp->ClearAllMeshSections(); }
		ReachShown = FIntRect(0, 0, 0, 0);
		ReachArea = FIntRect(0, 0, 0, 0);
		return;
	}
	const wbg::Core& C = Game->Core();
	ReachArea = Area;
	const int32 R = FMath::RoundToInt(FWbTune::Get().F(TEXT("chain.reach"), float(wbg::Core::reach())));
	const FIntRect Rr(FIntPoint(FMath::Max(0, Area.Min.X - R), FMath::Max(0, Area.Min.Y - R)), FIntPoint(FMath::Min(C.width(), Area.Max.X + R), FMath::Min(C.height(), Area.Max.Y + R)));
	if (Rr == ReachShown && ReachRev == C.revision() && ReachComp && ReachComp->GetNumSections() > 0) { return; }
	ReachShown = Rr;
	ReachRev = C.revision();
	if (!ReachComp)
	{
		ReachComp = NewObject<UProceduralMeshComponent>(this);
		ReachComp->SetupAttachment(RootComponent);
		ReachComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReachComp->SetCastShadow(false);
		ReachComp->TranslucencySortPriority = 9;
		ReachComp->RegisterComponent();
	}
	// laid on the land's corners (the land is drawn from the same grid points), a little above it
	const double Lift = FWbTune::Get().F(TEXT("chain.reach_lift_cm"), 30.0f);
	auto P = [&C, Lift](double X, double Y)
	{
		const int32 Ix = FMath::Clamp(FMath::FloorToInt32(X), 0, C.width()), Iy = FMath::Clamp(FMath::FloorToInt32(Y), 0, C.height());
		const int32 Jx = FMath::Clamp(Ix + 1, 0, C.width()), Jy = FMath::Clamp(Iy + 1, 0, C.height());
		const double Fx = X - Ix, Fy = Y - Iy;
		const double Z = FMath::Lerp(FMath::Lerp(double(C.point(Ix, Iy)), double(C.point(Jx, Iy)), Fx), FMath::Lerp(double(C.point(Ix, Jy)), double(C.point(Jx, Jy)), Fx), Fy);
		return Wb::ToUE(X, Y, Z) + FVector(0, 0, Lift);
	};
	TArray<FVector> V; TArray<int32> I; TArray<FVector> N; TArray<FVector2D> Uv; TArray<FColor> Col; TArray<FProcMeshTangent> Tan;
	auto Quad = [&](const FVector& A, const FVector& B, const FVector& Cc, const FVector& D)
	{
		const int32 Base = V.Num();
		V.Append({ A, B, Cc, D });
		for (int32 k = 0; k < 4; ++k) { N.Add(FVector::UpVector); Uv.Add(FVector2D(0, 0)); Col.Add(FColor::White); }
		// both windings: seen from above whatever the order
		I.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3, Base, Base + 2, Base + 1, Base, Base + 3, Base + 2 });
	};
	// the wash: every tile in reach outside the area itself (3b: none by default, a thin outline alone; tune
	// chain.reach_opacity brings it back)
	const bool bWash = FWbTune::Get().F(TEXT("chain.reach_opacity"), 0.0f) > 0.001f || bRed;
	for (int32 Y = Rr.Min.Y; bWash && Y < Rr.Max.Y; ++Y)
	{
		for (int32 X = Rr.Min.X; X < Rr.Max.X; ++X)
		{
			if (Area.Contains(FIntPoint(X, Y))) { continue; }
			Quad(P(X, Y), P(X + 1, Y), P(X + 1, Y + 1), P(X, Y + 1));
		}
	}
	ReachComp->CreateMeshSection(0, V, I, N, Uv, Col, Tan, false);
	ReachComp->SetMaterial(0, ReachMid);
	// the outline: a thin band just inside the reach's edge, one piece per tile edge so it follows the slopes
	V.Reset(); I.Reset(); N.Reset(); Uv.Reset(); Col.Reset();
	const double W = FWbTune::Get().F(TEXT("chain.reach_line_m"), 0.3f) / 16.0;     // tiles
	for (int32 X = Rr.Min.X; X < Rr.Max.X; ++X)
	{
		Quad(P(X, Rr.Min.Y), P(X + 1, Rr.Min.Y), P(X + 1, Rr.Min.Y + W), P(X, Rr.Min.Y + W));
		Quad(P(X, Rr.Max.Y - W), P(X + 1, Rr.Max.Y - W), P(X + 1, Rr.Max.Y), P(X, Rr.Max.Y));
	}
	for (int32 Y = Rr.Min.Y; Y < Rr.Max.Y; ++Y)
	{
		Quad(P(Rr.Min.X, Y), P(Rr.Min.X + W, Y), P(Rr.Min.X + W, Y + 1), P(Rr.Min.X, Y + 1));
		Quad(P(Rr.Max.X - W, Y), P(Rr.Max.X, Y), P(Rr.Max.X, Y + 1), P(Rr.Max.X - W, Y + 1));
	}
	ReachComp->CreateMeshSection(1, V, I, N, Uv, Col, Tan, false);
	ReachComp->SetMaterial(1, ReachLineMid);
}

void AWbChainDraw::Reset()
{
	LandedAt.Reset();
	SeenWorks.Reset();
	NodeOpenSeen.Reset();
	bFirstFill = true;
	bSurroundDirty = true;
	LastKey = 0;
	EventAt = -1e9;
	Rings.Reset();
	WorldSeqSeen = Game ? Game->Chain().WorldEventSeq() : 0;     // 2b: nothing of the game before is replayed
}

UInstancedStaticMeshComponent* AWbChainDraw::Comp(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, FName Mesh, bool bGhost)
{
	TObjectPtr<UInstancedStaticMeshComponent>& C = Set.FindOrAdd(Mesh);
	if (C) { return C; }
	C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetStaticMesh(PartMesh(Game, Mesh));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCastShadow(!bGhost);
	if (bGhost)
	{
		C->bDisallowNanite = true;
		C->SetTranslucentSortPriority(10);
	}
	C->RegisterComponent();
	AllComponents.Add(C);
	return C;
}

void AWbChainDraw::Fill(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, const TMap<FName, TArray<FTransform>>& Batches, bool bGhost)
{
	for (auto& KV : Set) { if (KV.Value && !Batches.Contains(KV.Key) && KV.Value->GetInstanceCount()) { KV.Value->ClearInstances(); } }
	for (const auto& KV : Batches)
	{
		UInstancedStaticMeshComponent* C = Comp(Set, KV.Key, bGhost);
		if (C->GetInstanceCount() == KV.Value.Num()) { C->BatchUpdateInstancesTransforms(0, KV.Value, true, true, true); }
		else { C->ClearInstances(); C->AddInstances(KV.Value, false, true, false); }
	}
}

FTransform AWbChainDraw::SiteXf(const FIntRect& Tiles, int32 Turn) const
{
	const double Cx = (Tiles.Min.X + Tiles.Max.X) * 0.5, Cy = (Tiles.Min.Y + Tiles.Max.Y) * 0.5;
	// the works level the land under them: the middle's height is the footprint's
	const double Z = Game && Game->GetLand() ? Game->GetLand()->SurfaceLevel(Cx, Cy) : 0.0;
	return FTransform(FRotator(0.0, Wb::YawFromMapDeg(90.0 * (Turn & 3)), 0.0), Wb::ToUE(Cx, Cy, Z));
}

namespace
{
	/** The platform furniture's hash (WbRail.cpp TileHash, the same numbers): which halves carry a middle part. */
	uint32 PlatHash(int32 X, int32 Y, uint32 A, uint32 B)
	{
		uint32 H = uint32(X) * 0x8DA6B343u ^ uint32(Y) * 0xD8163841u ^ A * 0xCB1AB31Fu ^ B * 0x165667B1u;
		H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
		return H;
	}
}

void AWbChainDraw::TickDraw(float Dt)
{
	if (!Game) { return; }
	if (bSurroundDirty) { bSurroundDirty = false; BuildSurround(); }
	// step 3 round 2: a station's reach flash: on while it lasts, gone after (unless a tool shows a reach of its own)
	if (FlashArea.Area() > 0)
	{
		if (Game->Tools().GetTool() != EWbTool::Station) { FlashUntil = 0.0; }     // 3b: never during track, depot, orders
		if (FPlatformTime::Seconds() >= FlashUntil) { const bool bMine = ReachArea == FlashArea; FlashArea = FIntRect(0, 0, 0, 0); if (bMine) { ShowReach(false); } }
		else if (ReachShown.Area() == 0) { ShowReach(false); }
	}
	const FWbChain& Ch = Game->Chain();
	const wbg::Core& C = Game->Core();
	const double Now = FPlatformTime::Seconds();
	// works that came: the settle
	TSet<uint32> Works;
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind != EWbSiteKind::Works) { continue; }
		Works.Add(S.Id);
		if (!SeenWorks.Contains(S.Id) && !bFirstFill && S.PlacedAge == 0)     // step 4a: a works of the map comes with its turn (below), never by itself
		{
			LandedAt.Add(S.Id, Now);
			++Landings;
			const FTransform X = SiteXf(S.Tiles, S.Turn);
			AWbBuildFx::Sound(EWbFxSound::DepotLand, X.GetLocation());
			EventPos = X.GetLocation(); EventAt = Now; // the ring doubles as the landing's dust ring
		}
	}
	SeenWorks = Works;
	bFirstFill = false;
	bool bSettling = false;
	// step 3: the turn of an age brings its sources (the clay pits) in one after another (FWbTurn::Sources): each is
	// left out until its moment, then lands with the settle, a puff and a soft thump
	const FWbTurn& Tn = Ch.Turn();
	TSet<uint32> TurnHidden;
	if (Tn.Serial != TurnSerialSeen) { TurnSerialSeen = Tn.Serial; TurnLanded.Reset(); }
	if (Tn.bOn && !Tn.bSkipped)
	{
		// (step 4a: and the works the turn placed, the third age's refineries and cement works, the same way; the
		// sources and works of the map share the core's id space, so one set holds both)
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const auto& KV : Pass == 0 ? Tn.Sources : Tn.Works)
			{
				if (Tn.T < KV.Value) { TurnHidden.Add(KV.Key); continue; }     // (step 4a: no rebuild every frame while they wait: the key counts them)
				if (TurnLanded.Contains(KV.Key)) { continue; }
				TurnLanded.Add(KV.Key);
				const FWbSite* S = Ch.Site(Pass == 0 ? EWbSiteKind::Source : EWbSiteKind::Works, KV.Key);
				if (!S) { continue; }
				LandedAt.Add(S->Id, Now);
				++Landings;
				const FTransform X = SiteXf(S->Tiles, S->Turn);
				Puff(X.GetLocation() + FVector(0, 0, 120.0), Pass == 0 ? 12 : 18, 0, Pass == 0 ? 1.8f : 2.6f);
				const TCHAR* Cue = Pass == 1 ? TEXT("age3/works_land") : S->KindId == TEXT("oil_well") ? TEXT("age3/well_rise") : TEXT("age2/pit_thump");
				UWbAudio::Cue(Cue, X.GetLocation(), 0.9f, S->Id);
			}
		}
	}
	for (auto It = LandedAt.CreateIterator(); It; ++It) { if (Now - It.Value() > 0.6) { It.RemoveCurrent(); } else { bSettling = true; } }

	// a key of what is drawn: rebuild the instances only when it changes (or while something settles)
	uint32 Key = uint32(Ch.Sites().Num()) * 2654435761u;
	for (const FWbSite& S : Ch.Sites())
	{
		Key = HashCombineFast(Key, GetTypeHash(S.Tiles.Min) ^ (uint32(S.Kind) << 28) ^ (uint32(S.Turn) << 24) ^ uint32(S.Stack) << 20 ^ (S.bDormant ? 0x8000u : 0u) ^ uint32(S.Source + 1) << 12);
		for (const FWbGoodCount& G : S.Waiting) { Key = HashCombineFast(Key, uint32(G.Good) * 977u + uint32(G.Count)); }
	}
	Key = HashCombineFast(Key, uint32(C.revision()));
	Key = HashCombineFast(Key, uint32(TurnHidden.Num()) * 0x9E3779B1u);     // step 3: a pit that comes in redraws
	TArray<FVector> Chimneys;
	for (const FWbSite& S : Ch.Sites())
	{
		if (!S.bWorking || S.Kind == EWbSiteKind::Station) { continue; }
		// the smoke points (the notes of step 2a-assets, 2b-assets.md; Blender metres, y turned over for Unreal)
		if (S.KindId == TEXT("sawmill")) { Chimneys.Add(SiteXf(S.Tiles, S.Turn).TransformPosition(FVector(1300.0, -600.0, 1700.0))); }
		else if (S.KindId == TEXT("pit")) { Chimneys.Add(SiteXf(S.Tiles, S.Turn).TransformPosition(FVector(-1200.0, -450.0, 1300.0))); }
		else if (S.KindId == TEXT("ironworks")) { Chimneys.Add(SiteXf(S.Tiles, S.Turn).TransformPosition(FVector(900.0, -1600.0, 3000.0))); }
		// step 3: the brickworks' one tall chimney from the kiln's middle (28 m), the steelworks' two slender ones; the
		// art's smoke points come with s3-art (the sidecars), these follow the plan's sizes until then
		else if (S.KindId == TEXT("brickworks")) { Chimneys.Add(SiteXf(S.Tiles, S.Turn).TransformPosition(FVector(0.0, 470.0, 2800.0))); }
		else if (S.KindId == TEXT("steelworks")) { const FTransform Sx = SiteXf(S.Tiles, S.Turn); Chimneys.Add(Sx.TransformPosition(FVector(100.0, -1860.0, 2800.0))); Chimneys.Add(Sx.TransformPosition(FVector(700.0, -1860.0, 2800.0))); Chimneys.Add(Sx.TransformPosition(FVector(300.0, 0.0, 2220.0))); }     // s3-art-e: the clerestory's steam too
		else if (S.KindId == TEXT("clay_pit")) { Chimneys.Add(SiteXf(S.Tiles, S.Turn).TransformPosition(FVector(1260.0, 1340.0, 520.0))); }     // the drum shed's stove pipe
		// step 4a: the cement works' kiln gives a thin white plume (s4a-art's sidecar point, wk_cementworks.plume, Blender
		// (-4, 27.5, 26)); the refinery's flare is its glow slot, not smoke
		else if (S.KindId == TEXT("cement_works")) { const FLinearColor Pc = FWbTune::Get().C(TEXT("chain.cement_plume_cm"), FLinearColor(-400.0f, -2750.0f, 2600.0f)); Chimneys.Add(SiteXf(S.Tiles, S.Turn).TransformPosition(FVector(Pc.R, Pc.G, Pc.B))); }
	}
	Smoke(Chimneys);
	// step 3: the second age's works are heard while they work (the cues age2/loop_brickworks, _steelworks, _claypit:
	// another helper's sounds; nothing plays until they are made), each place every few seconds, as the view hears it
	for (const FWbSite& S : Ch.Sites())
	{
		if (!S.bWorking || S.Kind == EWbSiteKind::Station) { continue; }
		const TCHAR* Cue = S.KindId == TEXT("brickworks") ? TEXT("age2/loop_brickworks") : S.KindId == TEXT("steelworks") ? TEXT("age2/loop_steelworks") : S.KindId == TEXT("clay_pit") ? TEXT("age2/loop_claypit")
			: S.KindId == TEXT("refinery") ? TEXT("age3/loop_refinery") : S.KindId == TEXT("cement_works") ? TEXT("age3/loop_cementworks") : S.KindId == TEXT("oil_well") ? TEXT("age3/loop_oilwell") : nullptr;     // step 4a
		if (!Cue) { continue; }
		double& Next = LoopAt.FindOrAdd(S.Id, 0.0);
		if (Now < Next) { continue; }
		Next = Now + 5.0 + double(S.Id % 3);
		UWbAudio::Cue(Cue, SiteXf(S.Tiles, S.Turn).GetLocation(), 0.7f, S.Id);
	}
	// 2b: the ironworks' casting floor glows while one works and dims to nothing when all stand (the art's emissive
	// slot wk_glow, its parameter Glow; one material a kind). Step 3: the brickworks' wickets and the steelworks'
	// converter pit the same, each kind by its own works
	{
		static const TCHAR* const GlowKinds[5] = { TEXT("ironworks"), TEXT("brickworks"), TEXT("steelworks"), TEXT("refinery"), TEXT("cement_works") };     // step 4a: the refinery's flare, the kiln's firing end
		// life-works (one line in game-age's file, 2b-status.md): the glow breathes as iron runs, a slow swell with a
		// quicker flicker on it (life.works_glow_pulse: how deep, 0 steady)
		const double GlowT = FPlatformTime::Seconds();
		const float GlowPulse = 1.0f - FWbTune::Get().F(TEXT("life.works_glow_pulse"), 0.3f) * (0.5f + 0.33f * float(FMath::Sin(GlowT * 1.7)) + 0.17f * float(FMath::Sin(GlowT * 7.3)));
		for (int32 k = 0; k < 5; ++k)
		{
			bool bOn = false;
			for (const FWbSite& S : Ch.Sites()) { bOn |= S.KindId == GlowKinds[k] && S.bWorking; }
			float& Now2 = GlowNowK[k];
			Now2 = FMath::FInterpTo(Now2, bOn ? 1.0f : 0.0f, Dt, 1.2f);
			TObjectPtr<UMaterialInstanceDynamic>& Mid = k == 0 ? GlowMid : GlowMidK[k];
			if (!Mid)
			{
				if (const TObjectPtr<UInstancedStaticMeshComponent>* Iw = Sites.Find(FName(*(FString(TEXT("wk_")) + FString(GlowKinds[k]).Replace(TEXT("_"), TEXT(""))))))
				{
					const int32 Slot = *Iw ? (*Iw)->GetMaterialIndex(TEXT("wk_glow")) : INDEX_NONE;
					if (Slot != INDEX_NONE) { Mid = (*Iw)->CreateDynamicMaterialInstance(Slot); }
				}
			}
			if (Mid) { Mid->SetScalarParameterValue(TEXT("Glow"), Now2 * GlowPulse); }
		}
		GlowNow = GlowNowK[0];
	}
	NodeEvent(Dt);
	if (Key == LastKey && !bSettling) { return; }
	LastKey = Key;

	TMap<FName, TArray<FTransform>> B;
	auto Level = [](int32 Count, int32 Cap) { return Count <= 0 ? 0 : FMath::Clamp(FMath::RoundToInt(4.0f * Count / FMath::Max(1, Cap)), 1, 4); };
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind == EWbSiteKind::Station || TurnHidden.Contains(S.Id)) { continue; }
		FTransform X = SiteXf(S.Tiles, S.Turn);
		if (const double* T0 = LandedAt.Find(S.Id))     // a works placed, or (step 3) a source the turn brought
		{
			// drops in and settles with a small overshoot, as everything built does
			const double t = FMath::Clamp((Now - *T0) / 0.35, 0.0, 1.0);
			const double Drop = (1.0 - t) * (1.0 - t) * 600.0;
			const double Squash = 1.0 + 0.08 * FMath::Sin(t * PI) * (t > 0.6 ? 1.0 : 0.0);
			X.AddToTranslation(FVector(0, 0, Drop));
			X.SetScale3D(FVector(1.0, 1.0, 1.0 / Squash));
		}
		const int32 In = S.Waiting.Num() ? Level(S.Waiting[0].Count, S.Waiting[0].Cap) : 0;
		auto Part = [&B, &X](const TCHAR* Name, int32 N = -1) { B.FindOrAdd(N < 0 ? FName(Name) : FName(*FString::Printf(TEXT("%s_%d"), Name, N))).Add(X); };
		FVector CraneAt(1400.0, -600.0, 110.0);     // the crane's pillar in the works' frame (2b-assets.md section 6), Unreal cm
		if (S.KindId == TEXT("camp")) { Part(TEXT("wk_camp")); Part(TEXT("wk_camp_logs"), In); }
		else if (S.KindId == TEXT("pit"))
		{
			// asleep: boarded up, the heap's bare stance; awake: the heap by what waits
			Part(TEXT("wk_pit")); Part(TEXT("wk_pit_coal"), S.bDormant ? 0 : In);
			if (S.bDormant) { Part(TEXT("wk_pit_shut")); }
			CraneAt = FVector(1340.0, 1260.0, 0.0);
		}
		else if (S.KindId == TEXT("mine"))
		{
			Part(TEXT("wk_mine")); Part(TEXT("wk_mine_ore"), S.bDormant ? 0 : In);
			if (S.bDormant) { Part(TEXT("wk_mine_shut")); }
			CraneAt = FVector(1340.0, -1260.0, 0.0);
		}
		else if (S.KindId == TEXT("ironworks"))
		{
			// the ore bay, the coal bay (each by its own input: the empty one shows what is missing), the iron yard
			Part(TEXT("wk_ironworks"));
			int32 OreL = 0, CoalL = 0;
			for (const FWbGoodCount& G : S.Inputs)
			{
				const FWbGood* Gd = Ch.Good(G.Good);
				if (Gd && Gd->Id == TEXT("iron_ore")) { OreL = Level(G.Count, G.Cap); }
				else if (Gd && Gd->Id == TEXT("coal")) { CoalL = Level(G.Count, G.Cap); }
			}
			Part(TEXT("wk_ironworks_ore"), OreL); Part(TEXT("wk_ironworks_coal"), CoalL); Part(TEXT("wk_ironworks_iron"), FMath::Clamp(S.Stack, 0, 4));
			CraneAt = FVector(2500.0, 2190.0, 110.0);
		}
		else if (S.KindId == TEXT("clay_pit"))
		{
			// step 3: the clay pit, its heap by the stage by what waits (art-age2's wk_claypit)
			Part(TEXT("wk_claypit")); Part(TEXT("wk_claypit_clay"), In);
			CraneAt = FVector(1340.0, -1260.0, 0.0);
		}
		else if (S.KindId == TEXT("brickworks"))
		{
			// step 3: the brickworks: its clay heap (in) and its stacks of bricks on pallets (out)
			Part(TEXT("wk_brickworks")); Part(TEXT("wk_brickworks_clay"), In); Part(TEXT("wk_brickworks_bricks"), FMath::Clamp(S.Stack, 0, 4));
			CraneAt = FVector(1900.0, 2190.0, 110.0);
		}
		else if (S.KindId == TEXT("oil_well"))
		{
			// step 4a: the oil well: two pump jacks (their beams nod in WbWorksLife), the drums by the rack by what waits
			Part(TEXT("wk_oilwell")); Part(TEXT("wk_oilwell_oil"), S.bDormant ? 0 : In);
			CraneAt = FVector(1340.0, -1260.0, 0.0);
		}
		else if (S.KindId == TEXT("refinery"))
		{
			// step 4a: the refinery: the oil drums in the in bay, the diesel drums on the out bank
			Part(TEXT("wk_refinery")); Part(TEXT("wk_refinery_oil"), In); Part(TEXT("wk_refinery_diesel"), FMath::Clamp(S.Stack, 0, 4));
			CraneAt = FVector(2500.0, 2190.0, 110.0);
		}
		else if (S.KindId == TEXT("cement_works"))
		{
			// step 4a: the cement works: the clay and the coal bay, each by its own input (the empty one shows what is
			// missing, as the steelworks' bays), the cement sacks on pallets made
			Part(TEXT("wk_cementworks"));
			int32 ClayL = 0, CoalL = 0;
			for (const FWbGoodCount& G : S.Inputs)
			{
				const FWbGood* Gd = Ch.Good(G.Good);
				if (Gd && Gd->Id == TEXT("clay")) { ClayL = Level(G.Count, G.Cap); }
				else if (Gd && Gd->Id == TEXT("coal")) { CoalL = Level(G.Count, G.Cap); }
			}
			Part(TEXT("wk_cementworks_clay"), ClayL); Part(TEXT("wk_cementworks_coal"), CoalL); Part(TEXT("wk_cementworks_cement"), FMath::Clamp(S.Stack, 0, 4));
			CraneAt = FVector(2500.0, 2190.0, 110.0);
		}
		else if (S.KindId == TEXT("steelworks"))
		{
			// step 3: the steelworks: the iron bay and the coal bay, each by its own input (the empty one shows what is
			// missing, as the ironworks' bays do), the girders and rails made
			Part(TEXT("wk_steelworks"));
			int32 IronL = 0, CoalL = 0;
			for (const FWbGoodCount& G : S.Inputs)
			{
				const FWbGood* Gd = Ch.Good(G.Good);
				if (Gd && Gd->Id == TEXT("iron")) { IronL = Level(G.Count, G.Cap); }
				else if (Gd && Gd->Id == TEXT("coal")) { CoalL = Level(G.Count, G.Cap); }
			}
			Part(TEXT("wk_steelworks_iron"), IronL); Part(TEXT("wk_steelworks_coal"), CoalL); Part(TEXT("wk_steelworks_steel"), FMath::Clamp(S.Stack, 0, 4));
			CraneAt = FVector(2500.0, 2190.0, 110.0);
		}
		else
		{
			Part(TEXT("wk_sawmill")); Part(TEXT("wk_sawmill_logs"), In); Part(TEXT("wk_sawmill_timber"), FMath::Clamp(S.Stack, 0, 4));
			CraneAt = FVector(1400.0, 1390.0, 110.0);
		}
		// the crane's fixed plinth and pillar stand with the works (what turns and hangs is life-works'); only once
		// the art is imported: a works without it simply has no crane
		if (Game->Assets().HasArt(TEXT("wk_crane_base"))) { B.FindOrAdd(TEXT("wk_crane_base")).Add(FTransform(CraneAt) * X); }
	}
	// goods waiting on a station's platforms: on the halves the furniture leaves free (WbRail.cpp AddPlatformParts),
	// 10 to a level, three levels to a half
	const float PerLevel = FWbTune::Get().F(TEXT("chain.platform_per_level"), 10.0f);
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind != EWbSiteKind::Station) { continue; }
		int32 Good = 0;
		TArray<TPair<int32, int32>> Left;     // good, levels to place
		for (const FWbGoodCount& G : S.Waiting)
		{
			const FWbGood* Gd = Ch.Good(G.Good);
			if (G.Count > 0 && Gd && !Gd->bPeople) { Left.Add({ G.Good, FMath::CeilToInt(G.Count / PerLevel) }); }     // passengers are people on the platform (WbPeople)
		}
		if (Left.Num() == 0) { continue; }
		// the free halves, those under no canopy first (a canopy hides what lies under it at the game camera)
		struct FHalf { FTransform Xf; bool bLeft = true; int32 Score = 0; };
		TArray<FHalf> Halves;
		const wbg::StationView V = C.station_view(S.Id);
		for (const wbg::PlatformView& Pv : V.tiles)
		{
			const double Axis = Pv.axis == 0 ? 0.0 : 90.0;
			const bool bLeftIsHi = Pv.axis == 0;
			const bool bBuilding = Pv.row == 0 && Pv.pos == (Pv.length - 1) / 2;
			int32 CanopyLen = Pv.length >= 3 ? FMath::Max(1, Pv.length / 3) : 0;
			if (CanopyLen > 0 && ((Pv.length - CanopyLen) % 2) != 0) { ++CanopyLen; }
			const int32 CanopyFrom = (Pv.length - CanopyLen) / 2;
			const bool bCanopy = !Pv.end_back && !Pv.end_front && CanopyLen > 0 && Pv.pos >= CanopyFrom && Pv.pos < CanopyFrom + CanopyLen;
			for (int32 Front = 0; Front < 2; ++Front)
			{
				if (Front ? Pv.end_front : Pv.end_back) { continue; }
				for (int32 L = 0; L < 2; ++L)
				{
					const bool bHi = L ? bLeftIsHi : !bLeftIsHi;
					if (bBuilding && !bHi) { continue; }
					const uint32 M = (PlatHash(Pv.x, Pv.y, uint32(Front), uint32(bHi)) >> 3) % 10;
					if (M < 8) { continue; }     // a bench, flowers, a shelter ... stands there
					FHalf H;
					H.Xf = FTransform(FRotator(0.0, Wb::YawFromMapDeg(Front ? Axis : Axis + 180.0), 0.0), Wb::ToUE(Pv.x + 0.5, Pv.y + 0.5, Pv.z));
					H.bLeft = Front == L; H.Score = (bCanopy ? 10 : 0) + Pv.pos;
					Halves.Add(H);
				}
			}
		}
		Halves.StableSort([](const FHalf& A, const FHalf& B) { return A.Score < B.Score; });
		for (const FHalf& H : Halves)
		{
			if (Good >= Left.Num()) { break; }
			{
				{
					const int32 Lv = FMath::Min(3, Left[Good].Value);
					Left[Good].Value -= Lv;
					// st_goods_logs, _timber, _coal, _ore, _iron (the notes of step 2b-assets section 4)
					const FWbGood* Gd = Ch.Good(Left[Good].Key);
					const FString GoodId = Gd ? (Gd->Id == TEXT("iron_ore") ? FString(TEXT("ore")) : Gd->Id.ToString()) : FString(TEXT("timber"));
					const TCHAR* GoodName = *GoodId;
					const TCHAR* Side = H.bLeft ? TEXT("l") : TEXT("r");
					const FTransform& X = H.Xf;
					B.FindOrAdd(FName(*FString::Printf(TEXT("st_goods_%s_%d_%s"), GoodName, Lv, Side))).Add(X);
					if (Left[Good].Value <= 0) { ++Good; }
				}
			}
		}
	}
	Fill(Sites, B, false);
}

void AWbChainDraw::Smoke(const TArray<FVector>& Chimneys)
{
	if (!SmokeSystem) { return; }
	while (SmokeFx.Num() < Chimneys.Num())
	{
		UNiagaraComponent* Fx = NewObject<UNiagaraComponent>(this);
		Fx->SetupAttachment(RootComponent);
		Fx->SetAsset(SmokeSystem);
		Fx->RegisterComponent();
		SmokeFx.Add(Fx);
	}
	for (int32 i = 0; i < SmokeFx.Num(); ++i)
	{
		UNiagaraComponent* Fx = SmokeFx[i];
		if (!Fx) { continue; }
		if (i < Chimneys.Num()) { Fx->SetWorldLocation(Chimneys[i]); if (!Fx->IsActive()) { Fx->Activate(true); } }
		else if (Fx->IsActive()) { Fx->Deactivate(); }
	}
}

void AWbChainDraw::NodeEvent(float Dt)
{
	const double Now = FPlatformTime::Seconds();
	// a node that opened: a ring of warm light rises and widens over the middle of the view, with a sound
	for (const FWbNode& N : Game->Chain().Nodes())
	{
		if (N.State != EWbNodeState::Open) { continue; }
		if (NodeOpenSeen.Contains(N.Id)) { continue; }
		NodeOpenSeen.Add(N.Id, Now);
		// step 3: the nodes that open with the turn of an age (Brick and stone, the gate) make no ring of their own: the
		// turn's wave is the world's event then
		if (N.OpenedAt > Now - 5.0 && !(Game->Chain().Turn().bOn && Game->Chain().Turn().T < 1.0f))
		{
			// s3c-c (the newcomer's still 08: three rings and dust on the line read as a pin): nothing on the map lights up
			// by itself; the log and the research button's count say it (chain.node_rings 1 brings the rings back)
			if (FWbTune::Get().F(TEXT("chain.node_rings"), 0.0f) < 0.5f) { UWbAudio::OnHint(); continue; }
			++NodeEvents;
			EventAt = Now;
			// where it means something: what it opens is a tool or an engine, never a thing on the map, so the middle of
			// the view, where the player is looking
			const FVector F = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
			const FVector M = Wb::ToMap(F);
			EventPos = Wb::ToUE(M.X, M.Y, Game->GetLand() ? Game->GetLand()->SurfaceLevel(M.X, M.Y) : 0.0);
			UWbAudio::OnHint();     // the hint chime: a warm small sound (no new sound tonight)
			EventSparks = 0;
		}
	}
	if (!EventComp)
	{
		EventComp = NewObject<UInstancedStaticMeshComponent>(this);
		EventComp->SetupAttachment(RootComponent);
		EventComp->SetStaticMesh(PartMesh(Game, TEXT("chain_ring")));
		EventComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		EventComp->SetCastShadow(false);
		EventComp->bDisallowNanite = true;
		// a warm ring of light, brighter than the reach's tint
		UMaterialInstanceDynamic* Ring = UMaterialInstanceDynamic::Create(Game->Assets().GhostMaterial(), this);
		Ring->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("chain.event_color"), FLinearColor(1.0f, 0.86f, 0.45f)));
		Ring->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("chain.event_opacity"), 0.55f));
		EventComp->SetMaterial(0, Ring);
		EventComp->SetMobility(EComponentMobility::Movable);
		EventComp->RegisterComponent();
	}
	// ---- 2b: the world's other events: the age's gate (a bigger one), sources that woke, a town's new tier ----
	{
		const FWbChain& Ch = Game->Chain();
		auto Ground = [this](double Tx, double Ty) { return Wb::ToUE(Tx, Ty, Game->GetLand() ? Game->GetLand()->SurfaceLevel(Tx, Ty) : 0.0); };
		for (const FWbWorldEvent& E : Ch.WorldEvents())
		{
			if (E.Seq <= WorldSeqSeen) { continue; }
			WorldSeqSeen = E.Seq;
			if (E.Kind == EWbWorldEventKind::SourceWoke && E.Tile.X >= 0)
			{
				++WokeEvents;
				FRing R; R.Pos = Ground(E.Tile.X + 1.0, E.Tile.Y + 1.0); R.At = Now + 0.12 * (WokeEvents % 6); R.Scale = 1.3f; R.Dur = 1.8f;
				Rings.Add(R);
			}
			else if (E.Kind == EWbWorldEventKind::TownTier && E.Tile.X >= 0)
			{
				++TierEvents;
				for (int32 k = 0; k < 2; ++k) { FRing R; R.Pos = Ground(E.Tile.X + 0.5, E.Tile.Y + 0.5); R.At = Now + 0.35 * k; R.Scale = 2.0f + 0.6f * k; R.Dur = 2.2f; Rings.Add(R); }
				UWbAudio::OnHint();
			}
			else if (E.Kind == EWbWorldEventKind::GateOpened)
			{
				// the age is done: wave after wave of light over the middle of the view, and a ring at every town and works
				++GateEvents;
				const FVector F = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
				const FVector M = Wb::ToMap(F);
				// (ui-alive, the playtest's finding 6: the six wide waves read as flat cream bands laid on the land; the
				// medallion and the age's card hold the middle of the view now, the towns and works only send up sparks)
				(void)M;
				int32 i = 0;
				for (const FWbTown& T : Ch.Towns()) { FRing R; R.Pos = Ground(T.Centre.X + 0.5, T.Centre.Y + 0.5); R.At = Now + 0.6 + 0.15 * (i++ % 12); R.Scale = 1.8f; R.Dur = 2.4f; R.bLight = true; Rings.Add(R); }
				for (const FWbSite& S : Ch.Sites())
				{
					if (S.Kind != EWbSiteKind::Works) { continue; }
					FRing R; R.Pos = Ground((S.Tiles.Min.X + S.Tiles.Max.X) * 0.5, (S.Tiles.Min.Y + S.Tiles.Max.Y) * 0.5); R.At = Now + 0.9 + 0.15 * (i++ % 12); R.Scale = 1.5f; R.Dur = 2.2f; R.bLight = true;
					Rings.Add(R);
				}
				UWbAudio::OnHint();
			}
		}
	}
	if (!SafeGhost()) { return; }
	const double t = (Now - EventAt) / FWbTune::Get().F(TEXT("chain.event_s"), 1.8f);
	// a short warm flourish in the style of the build puff: a few bursts of the build's dust and crumbs as the light rises
	if (t >= 0.0 && t <= 1.0 && Game->GetFx())
	{
		static const double Burst[4] = { 0.0, 0.12, 0.28, 0.45 };
		while (EventSparks < 4 && t >= Burst[EventSparks])
		{
			const double A = EventSparks * 1.7;
			const FVector Off = EventSparks == 0 ? FVector::ZeroVector : FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * 700.0;
			Game->GetFx()->Puff(EventPos + Off + FVector(0, 0, 120.0), EventSparks == 0 ? 10 : 5, 0 /* dust */, 1.6f);
			Game->GetFx()->Puff(EventPos + Off + FVector(0, 0, 300.0 + 250.0 * EventSparks), 6, 2 /* crumbs: sparks */, 1.0f);
			++EventSparks;
		}
	}
	TArray<FTransform> X;
	// three rings that rise like warm air and narrow a little as they go, the lower ones wider
	auto AddRings = [&X](const FVector& At, double T01, double Scale)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			const double u = FMath::Clamp(T01 * 1.25 - i * 0.12, 0.0, 1.0);
			if (u <= 0.0 || u >= 1.0) { continue; }
			const double R = ((900.0 - 180.0 * i) * (1.0 - 0.35 * u) + 300.0 * FMath::Sin(u * PI)) * Scale;
			X.Add(FTransform(FRotator::ZeroRotator, At + FVector(0, 0, (150.0 + 2400.0 * FMath::Pow(u, 0.8) + 120.0 * i) * FMath::Sqrt(Scale)), FVector(R / 100.0, R / 100.0, 1.0 + i)));
		}
	};
	if (t >= 0.0 && t <= 1.0) { AddRings(EventPos, t, 1.0); }
	for (int32 i = Rings.Num() - 1; i >= 0; --i)
	{
		FRing& R = Rings[i];
		const double u = (Now - R.At) / R.Dur;
		if (u > 1.0) { Rings.RemoveAt(i); continue; }
		if (u < 0.0) { continue; }
		if (!R.bSparked && Game->GetFx())
		{
			R.bSparked = true;
			// a little dust at its foot and sparks rising: light, not a cloud (the gate's wide rings raised a mound of dust)
			if (!R.bLight) { Game->GetFx()->Puff(R.Pos + FVector(0, 0, 120.0), 4, 0 /* dust */, FMath::Min(1.4f, 1.1f * R.Scale)); }
			Game->GetFx()->Puff(R.Pos + FVector(0, 0, 400.0), 8 + FMath::RoundToInt(3.0f * R.Scale), 2 /* crumbs: sparks */, 1.0f);
		}
		if (!R.bLight) { AddRings(R.Pos, u, R.Scale); }
	}
	if (EventComp->GetInstanceCount() == X.Num() && X.Num()) { EventComp->BatchUpdateInstancesTransforms(0, X, true, true, true); }
	else { EventComp->ClearInstances(); if (X.Num()) { EventComp->AddInstances(X, false, true, false); } }
}

void AWbChainDraw::Puff(const FVector& At, int32 Count, uint8 Type, float Scale)
{
	if (Game && Game->GetFx()) { Game->GetFx()->Puff(At, Count, Type, Scale); }
}

void AWbChainDraw::ShowGhost(bool bShow, int32 Kind, FIntRect Tiles, int32 Turn, bool bOk)
{
	if (!bShow)
	{
		if (bGhostShown) { for (auto& KV : Ghost) { if (KV.Value) { KV.Value->ClearInstances(); } } ShowReach(false); }
		bGhostShown = false;
		return;
	}
	bGhostShown = true;
	TMap<FName, TArray<FTransform>> B;
	const FTransform X = SiteXf(Tiles, Turn);
	const TCHAR* Model = Kind == 4 ? TEXT("wk_ironworks") : Kind == 6 ? TEXT("wk_brickworks") : Kind == 7 ? TEXT("wk_steelworks") : Kind == 9 ? TEXT("wk_refinery") : Kind == 10 ? TEXT("wk_cementworks") : TEXT("wk_sawmill");     // the core's works kind (1 sawmill, 4 ironworks; step 3: 6 brickworks, 7 steelworks)
	B.FindOrAdd(bOk ? FName(Model) : FName(*(FString(Model) + TEXT("#red")))).Add(X);
	// the reach it would have: an outline on the land (ShowReach); 3b: only while the Works tool is in hand, never under
	// the guide's waiting ghost
	if (Game->Tools().GetTool() == EWbTool::Works) { ShowReach(true, Tiles); }
	if (!SafeGhost()) { return; }     // no ghost material in this checkout: no translucent ghost (never the grey checker)
	// the ghost components carry the ghost materials
	for (auto& KV : B)
	{
		const FString S = KV.Key.ToString();
		const FName Mesh = S.EndsWith(TEXT("#red")) ? FName(*S.LeftChop(4)) : KV.Key;
		TObjectPtr<UInstancedStaticMeshComponent>& C = Ghost.FindOrAdd(KV.Key);
		if (!C)
		{
			C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(PartMesh(Game, Mesh));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->bDisallowNanite = true;
			C->SetMobility(EComponentMobility::Movable);
			UMaterialInterface* M = S.EndsWith(TEXT("#red")) ? RedMid.Get() : GhostMid.Get();
			for (int32 i = 0; i < FMath::Max(1, C->GetNumMaterials()); ++i) { C->SetMaterial(i, M); }
			C->SetTranslucentSortPriority(10);
			C->RegisterComponent();
			AllComponents.Add(C);
		}
	}
	for (auto& KV : Ghost)
	{
		if (!KV.Value) { continue; }
		const TArray<FTransform>* V = B.Find(KV.Key);
		if (!V) { if (KV.Value->GetInstanceCount()) { KV.Value->ClearInstances(); } continue; }
		if (KV.Value->GetInstanceCount() == V->Num()) { KV.Value->BatchUpdateInstancesTransforms(0, *V, true, true, true); }
		else { KV.Value->ClearInstances(); KV.Value->AddInstances(*V, false, true, false); }
	}
}

void AWbChainDraw::ShowSuggest(bool bShow, int32 Kind, FIntRect Tiles, int32 Turn)
{
	// n5-first: the guide's ghost, its own instances (the Works tool's ghost may stand elsewhere at the same time)
	for (auto& KV : SuggestSet) { if (KV.Value) { KV.Value->ClearInstances(); } }
	if (!bShow || !SafeGhost() || !Game) { return; }
	if (!SuggestMid)
	{
		SuggestMid = UMaterialInstanceDynamic::Create(SafeGhost(), this);
		SuggestMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.suggest"), FLinearColor(0.55f, 0.95f, 0.88f)));
		SuggestMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("ghost.suggest_opacity"), 0.55f));
	}
	const FName Mesh(Kind == 4 ? TEXT("wk_ironworks") : Kind == 6 ? TEXT("wk_brickworks") : Kind == 7 ? TEXT("wk_steelworks") : Kind == 9 ? TEXT("wk_refinery") : Kind == 10 ? TEXT("wk_cementworks") : TEXT("wk_sawmill"));     // step 3: the brickworks and the steelworks
	TObjectPtr<UInstancedStaticMeshComponent>& C = SuggestSet.FindOrAdd(Mesh);
	if (!C)
	{
		C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(PartMesh(Game, Mesh));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bDisallowNanite = true;
		C->SetMobility(EComponentMobility::Movable);
		for (int32 i = 0; i < FMath::Max(1, C->GetNumMaterials()); ++i) { C->SetMaterial(i, SuggestMid.Get()); }
		C->SetTranslucentSortPriority(9);
		C->RegisterComponent();
		AllComponents.Add(C);
	}
	C->AddInstance(SiteXf(Tiles, Turn), true);
}

void AWbChainDraw::BuildSurround()
{
	// The world beyond the map's last tiles (playtest finding 8: a black void at the edge; the frames of
	// 2026-11-23: a slab, a wall, a second sea). The land beyond an edge is the map's own land mirrored in that edge
	// for a stretch (its heights, its ground colours, its woods as trees, its water as water), then easing to the
	// edge's mean and running on into the haze. So the land meets itself at the edge at the same height and colour (the
	// land's edge wall is covered), a shore that reaches the edge runs on, and the sea beyond is the map's own water:
	// the same material, the same depth codes, over the same sand at the same level. Drawn once a map, no collision:
	// nothing can be built there.
	if (!Game || !Game->GetLand()) { return; }
	const wbg::Core& C = Game->Core();
	const AWbLand* Land = Game->GetLand();
	const int32 W = C.width(), H = C.height();
	if (W <= 1 || H <= 1) { return; }
	if (!SurroundComp)
	{
		SurroundComp = NewObject<UProceduralMeshComponent>(this);
		SurroundComp->SetupAttachment(RootComponent);
		SurroundComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SurroundComp->SetCastShadow(true);
		SurroundComp->RegisterComponent();
	}
	SurroundComp->ClearAllMeshSections();
	// The surround casts no shadow (05:15: a moving camera lost a quarter of its frame rate; one huge mesh that casts
	// is drawn into every shadow page the camera uncovers). It still receives the clouds' and the map's shadows.
	SurroundComp->SetCastShadow(FWbTune::Get().F(TEXT("world.surround_shadows"), 0.0f) > 0.5f);
	// measured knobs (tools/game/scripts/n3_surround_perf2.txt): whether it feeds Lumen's scene and the distance
	// fields, its far rings, its water, a plain material in place of the land's
	const bool bSurLumen = FWbTune::Get().F(TEXT("world.surround_lumen"), 1.0f) > 0.5f;
	SurroundComp->bAffectDynamicIndirectLighting = bSurLumen;
	SurroundComp->bAffectDistanceFieldLighting = bSurLumen;
	SurroundComp->SetVisibleInRayTracing(bSurLumen);
	const bool bSurFar = FWbTune::Get().F(TEXT("world.surround_far"), 1.0f) > 0.5f;
	const bool bSurWater = FWbTune::Get().F(TEXT("world.surround_water"), 1.0f) > 0.5f;
	const bool bSurPlain = FWbTune::Get().F(TEXT("world.surround_material"), 0.0f) > 0.5f;
	const bool bSurWind = FWbTune::Get().F(TEXT("world.surround_tree_wind"), 0.0f) > 0.5f;
	for (auto& KV : SurroundSet) { if (KV.Value) { KV.Value->ClearInstances(); } }
	if (FWbTune::Get().F(TEXT("world.surround"), 1.0f) < 0.5f) { return; }
	const double T0 = FPlatformTime::Seconds();
	struct FEdgePt { FVector2D P; FVector2D Dir; bool bStraight = false; };
	TArray<FEdgePt> Pts;
	auto Add = [&](int32 X, int32 Y, FVector2D Dir, bool bStraight)
	{
		FEdgePt E;
		E.P = FVector2D(X, Y); E.Dir = Dir.GetSafeNormal(); E.bStraight = bStraight;
		Pts.Add(E);
	};
	// round the map counter-clockwise from the south-west corner, a fan of directions at each corner
	auto Fan = [&](int32 X, int32 Y, FVector2D A, FVector2D B) { for (int32 k = 0; k <= 4; ++k) { Add(X, Y, FMath::Lerp(A, B, k / 4.0), false); } };
	Fan(0, 0, FVector2D(-1, 0), FVector2D(0, -1));
	for (int32 X = 1; X < W; ++X) { Add(X, 0, FVector2D(0, -1), true); }
	Fan(W, 0, FVector2D(0, -1), FVector2D(1, 0));
	for (int32 Y = 1; Y < H; ++Y) { Add(W, Y, FVector2D(1, 0), true); }
	Fan(W, H, FVector2D(1, 0), FVector2D(0, 1));
	for (int32 X = W - 1; X > 0; --X) { Add(X, H, FVector2D(0, 1), true); }
	Fan(0, H, FVector2D(0, 1), FVector2D(-1, 0));
	for (int32 Y = H - 1; Y > 0; --Y) { Add(0, Y, FVector2D(-1, 0), true); }
	{ const FEdgePt First = Pts[0]; Pts.Add(First); }     // closed (a copy: TArray::Add asserts on an element of itself)
	const int32 N = Pts.Num();
	// the rings: every tile for a long stretch, then wider and wider to the horizon
	const int32 Mirror = FMath::Clamp(int32(FWbTune::Get().F(TEXT("world.surround_mirror"), 72.0f)), 8, 160);
	TArray<double> Ring;
	for (int32 D = 0; D <= Mirror; ++D) { Ring.Add(D); }
	if (bSurFar) { for (double D : { 4.0, 8.0, 16.0, 24.0, 40.0, 56.0, 88.0, 128.0, 190.0, 700.0 }) { Ring.Add(Mirror + D); } }
	const int32 Nr = Ring.Num();
	// The world beyond is the map mirrored in its edges, again and again (as in a hall of mirrors): a point outside has
	// the height, the ground and the water of its reflection inside. So nothing is stretched: hills, shores and lakes
	// beyond the edge are whole.
	auto Reflect = [](double Vv, int32 Len) { const double P2 = 2.0 * Len; double M = FMath::Fmod(Vv, P2); if (M < 0.0) { M += P2; } return M > Len ? P2 - M : M; };
	auto Inside = [&](const FVector2D& P) { return FIntPoint(FMath::Clamp(FMath::RoundToInt32(Reflect(P.X, W)), 0, W), FMath::Clamp(FMath::RoundToInt32(Reflect(P.Y, H)), 0, H)); };
	auto IsWaterAt = [&](const FIntPoint& Q)
	{
		// a grid point is in the water when its height is 0 and a tile round it is water or shore
		if (C.point(Q.X, Q.Y) > 0) { return false; }
		for (int32 Dy = -1; Dy <= 0; ++Dy) { for (int32 Dx = -1; Dx <= 0; ++Dx) { const wbg::Tile T = C.tile(FMath::Clamp(Q.X + Dx, 0, W - 1), FMath::Clamp(Q.Y + Dy, 0, H - 1)); if (T.water || T.shore) { return true; } } }
		return false;
	};
	const double Lv = Wb::LevelUU, WaterZ = AWbLand::WaterLevel() * Lv;
	// the grid of the surround: its height (levels), its ground code, whether water lies there, the water's openness
	TArray<double> Hh; Hh.SetNum(N * Nr);
	TArray<FVector> V; V.SetNum(N * Nr);
	TArray<FColor> Col; Col.SetNum(N * Nr);
	TArray<uint8> Wet; Wet.SetNum(N * Nr);
	TArray<FColor> WCol; WCol.SetNum(N * Nr);
	TArray<FVector2D> Uv; Uv.SetNum(N * Nr);
	TArray<FVector2D> WUv; WUv.SetNum(N * Nr);
	auto Open = [&](const FIntPoint& Q)
	{
		// as the land's water: how far the nearest land is (0 at the shore, 1 offshore)
		double Best = 4.0;
		for (int32 dy = -4; dy < 4; ++dy)
		{
			for (int32 dx = -4; dx < 4; ++dx)
			{
				const int32 Tx = Q.X + dx, Ty = Q.Y + dy;
				if (Tx < 0 || Ty < 0 || Tx >= W || Ty >= H || C.tile(Tx, Ty).water) { continue; }
				Best = FMath::Min(Best, FVector2D(Tx + 0.5 - Q.X, Ty + 0.5 - Q.Y).Size() - 0.5);
			}
		}
		return FMath::Clamp((Best - 0.3) / 3.0, 0.0, 1.0);
	};
	for (int32 i = 0; i < N; ++i)
	{
		const FEdgePt& E = Pts[i];
		for (int32 r = 0; r < Nr; ++r)
		{
			const double D = Ring[r];
			const FIntPoint Q = Inside(E.P + E.Dir * D);
			double Z = C.point(Q.X, Q.Y);
			const bool bWet = IsWaterAt(Q);
			double Op = bWet ? Open(Q) : 0.0;
			FColor Code = AWbCover::GroundCode(Game, Q.X, Q.Y, bWet || Z <= 0);
			if (D > Mirror + 60.0)
			{
				// far out, where the rings are wide: the flowers' and the woods' colours fade to plain ground
				const double Ease = FMath::Clamp((D - Mirror - 60.0) / 60.0, 0.0, 1.0);
				Code.R = uint8(FMath::Lerp(float(Code.R), 0.0f, float(Ease)));
				Code.B = uint8(FMath::Lerp(float(Code.B), 26.0f /* 0.1: no wood */, float(Ease)));
				Op = FMath::Lerp(Op, 1.0, Ease);
			}
			const FVector2D P = E.P + E.Dir * D;
			const int32 K = i * Nr + r;
			Hh[K] = Z;
			V[K] = Wb::ToUE(P.X, P.Y, Z);
			Col[K] = Code;
			Wet[K] = bWet ? 1 : 0;
			WCol[K] = FColor(uint8(Op * 255.0), uint8(FMath::Clamp(int32(Z), 0, 2) * 127), 255, 255);
			Uv[K] = FVector2D(V[K].X / Wb::TileUU, V[K].Y / Wb::TileUU);
			WUv[K] = FVector2D(P.X, P.Y);
		}
	}
	// shading normals from the surround's own shape (as the land's: the slopes read, nothing is a slab)
	TArray<FVector> Nm; Nm.SetNum(N * Nr);
	for (int32 i = 0; i < N; ++i)
	{
		for (int32 r = 0; r < Nr; ++r)
		{
			const FVector A = V[FMath::Min(i + 1, N - 1) * Nr + r] - V[FMath::Max(i - 1, 0) * Nr + r];
			const FVector B = V[i * Nr + FMath::Min(r + 1, Nr - 1)] - V[i * Nr + FMath::Max(r - 1, 0)];
			FVector Nn = FVector::CrossProduct(A, B).GetSafeNormal();
			if (Nn.Z < 0.0) { Nn = -Nn; }
			Nm[i * Nr + r] = Nn.IsNearlyZero() ? FVector::UpVector : Nn;
		}
	}
	TArray<int32> I, WI, IFar;
	TArray<FProcMeshTangent> Tan;
	// measuring: the land beyond world.surround_lit_tiles of the edge in its own section, drawn unlit (-1: all of
	// it lit, as shipped). What costs the moving camera is the lit pixels themselves, where there was void before.
	const int32 LitTiles = int32(FWbTune::Get().F(TEXT("world.surround_lit_tiles"), -1.0f));
	for (int32 i = 0; i + 1 < N; ++i)
	{
		for (int32 r = 0; r + 1 < Nr; ++r)
		{
			const int32 A = i * Nr + r, B = (i + 1) * Nr + r, Cq = (i + 1) * Nr + r + 1, Dq = i * Nr + r + 1;
			// split along the diagonal whose ends lie nearer in height (a shore runs smooth, not in saw teeth); both
			// windings: the strip faces up whichever way round the map it runs
			TArray<int32>& Into = LitTiles >= 0 && Ring[r] >= LitTiles ? IFar : I;
			if (FMath::Abs(Hh[A] - Hh[Cq]) <= FMath::Abs(Hh[B] - Hh[Dq])) { Into.Append({ A, B, Cq, A, Cq, Dq, A, Cq, B, A, Dq, Cq }); }
			else { Into.Append({ A, B, Dq, B, Cq, Dq, A, Dq, B, B, Dq, Cq }); }
			// water over the cells that reach down to it
			if (Wet[A] || Wet[B] || Wet[Cq] || Wet[Dq]) { WI.Append({ A, B, Cq, A, Cq, Dq, A, Cq, B, A, Dq, Cq }); }
		}
	}
	SurroundComp->CreateMeshSection(0, V, I, Nm, Uv, Col, Tan, false);
	SurroundComp->SetMaterial(0, bSurPlain ? Game->Assets().LitMaterial() : Land->GroundMaterial());
	if (IFar.Num())
	{
		// the far part unlit: the engine's vertex-colour material (a measurement of what unlit pixels cost, not a look)
		UMaterialInterface* Unlit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		SurroundComp->CreateMeshSection(2, V, IFar, Nm, Uv, Col, Tan, false);
		SurroundComp->SetMaterial(2, Unlit ? Unlit : Land->GroundMaterial());
	}
	// the water: the map's own (its material, its codes), on the same grid at the water's level
	{
		TArray<FVector> Wv; Wv.Reserve(N * Nr);
		TArray<FVector> Wn; Wn.Init(FVector::UpVector, N * Nr);
		for (const FVector& P : V) { Wv.Add(FVector(P.X, P.Y, WaterZ)); }
		UMaterialInterface* Wm = Land->WaterMaterialUsed();
		if (Wm && WI.Num() && bSurWater)
		{
			SurroundComp->CreateMeshSection(1, Wv, WI, Wn, WUv, WCol, Tan, false);
			SurroundComp->SetMaterial(1, Wm);
		}
	}
	// the woods carried on: the map's trees mirrored over the first tiles beyond a straight edge, thinning outward
	int32 Trees = 0;
	{
		// (world.surround_trees: how many tiles deep; 0: none. Kept modest: every tree there is drawn and shadowed)
		const int32 Deep = FMath::Min(Mirror, int32(FWbTune::Get().F(TEXT("world.surround_trees"), 30.0f)));
		// which of them cast a shadow: 0 none, 1 those within world.surround_tree_shadow_tiles of the edge, 2 all
		const int32 ShadowMode = int32(FWbTune::Get().F(TEXT("world.surround_tree_shadows"), 1.0f));
		const int32 ShadowDeep = ShadowMode >= 2 ? Deep : ShadowMode == 1 ? int32(FWbTune::Get().F(TEXT("world.surround_tree_shadow_tiles"), 8.0f)) : 0;
		static const TCHAR* const Broad[4] = { TEXT("tree2_oak_a"), TEXT("tree2_lime_a"), TEXT("tree2_birch_a"), TEXT("tree2_oak_b") };
		static const TCHAR* const Conifer[2] = { TEXT("tree2_spruce_a"), TEXT("tree2_pine_a") };
		TMap<FName, TArray<FTransform>> B;
		auto Hash = [](uint32 A, uint32 Bb) { uint32 Hx = A * 0x9E3779B1u ^ (Bb + 0x7F4A7C15u) * 0x85EBCA77u; Hx ^= Hx >> 16; Hx *= 0x7FEB352Du; Hx ^= Hx >> 15; return Hx; };
		for (int32 i = 0; i + 1 < N; ++i)
		{
			const FEdgePt& E = Pts[i];
			const FEdgePt& E1 = Pts[i + 1];
			if (!E.bStraight || !E1.bStraight || E.Dir != E1.Dir) { continue; }
			const FVector2D Along = E1.P - E.P;
			for (int32 D = 1; D <= Deep; ++D)
			{
				// the cell between the rings D - 1 and D mirrors the tile D - 1 tiles inside
				const FVector2D In = FVector2D(FMath::Min(E.P.X, E1.P.X), FMath::Min(E.P.Y, E1.P.Y)) - E.Dir * (D - 0.5) - FVector2D(FMath::Abs(E.Dir.X), FMath::Abs(E.Dir.Y)) * 0.5;
				const int32 Tx = FMath::Clamp(FMath::RoundToInt32(In.X), 0, W - 1), Ty = FMath::Clamp(FMath::RoundToInt32(In.Y), 0, H - 1);
				const wbg::Tile T = C.tile(Tx, Ty);
				if (T.trees == 0 || T.water || T.shore || T.taken() || T.pieces || T.station || T.depot || T.works) { continue; }
				const uint32 Seed = Hash(uint32(Tx) * 4099u + uint32(Ty), 77u);
				for (int32 k = 0; k < FMath::Min<int32>(T.trees, 4); ++k)
				{
					const uint32 R = Hash(Seed, uint32(k) * 977u + 5u);
					if (((R >> 8) & 255) / 255.0 < double(D - 12) / FMath::Max(1, Deep - 11)) { continue; }     // thinning outward past 12 tiles
					const double U = 0.12 + 0.76 * ((R & 1023) / 1023.0), Vv = 0.12 + 0.76 * (((R >> 10) & 1023) / 1023.0);
					// in the cell: along the edge by U, outward from ring D - 1 by Vv
					const FVector2D P = E.P + Along * U + E.Dir * (D - 1 + Vv);
					const double Z = FMath::Lerp(FMath::Lerp(Hh[i * Nr + D - 1], Hh[(i + 1) * Nr + D - 1], U), FMath::Lerp(Hh[i * Nr + D], Hh[(i + 1) * Nr + D], U), Vv);
					if (Z < 0.5) { continue; }
					const FName Mesh = T.tree_kind >= 3 ? FName(Conifer[(R >> 20) & 1]) : FName(Broad[(R >> 20) & 3]);
					if (!Game->Assets().HasArt(Mesh)) { continue; }
					const double Sc = (T.trees >= 3 ? 0.95 : 0.7) + 0.3 * (((R >> 22) & 255) / 255.0);
					// two groups a mesh: the near ones cast shadows, the far ones do not ("<mesh>|far")
					const FName Key = D <= ShadowDeep ? Mesh : FName(*(Mesh.ToString() + TEXT("|far")));
					B.FindOrAdd(Key).Add(FTransform(FRotator(0, ((R >> 4) & 1023) * (360.0 / 1024.0), 0), Wb::ToUE(P.X, P.Y, Z), FVector(Sc)));
					++Trees;
				}
			}
		}
		for (const auto& KV : B)
		{
			TObjectPtr<UInstancedStaticMeshComponent>& Comp = SurroundSet.FindOrAdd(KV.Key);
			if (!Comp)
			{
				FString Base = KV.Key.ToString(), Far;
				const bool bFar = Base.Split(TEXT("|"), &Base, &Far);
				Comp = NewObject<UInstancedStaticMeshComponent>(this);
				Comp->SetupAttachment(RootComponent);
				Comp->SetStaticMesh(Game->Assets().Mesh(FName(*Base)));
				Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Comp->SetMobility(EComponentMobility::Movable);
				Comp->SetCastShadow(!bFar);
				// as the map's trees: their wind does not throw their shadow pages away every frame
				Comp->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
				Comp->bAffectDistanceFieldLighting = false;
				Comp->RegisterComponent();
				AllComponents.Add(Comp);
			}
			// beyond the edge the trees stand still: no wind to work out for them (world.surround_tree_wind 1: as the map's)
			if (Comp->bEvaluateWorldPositionOffset != bSurWind) { Comp->bEvaluateWorldPositionOffset = bSurWind; Comp->MarkRenderStateDirty(); }
			Comp->AddInstances(KV.Value, false, true, false);
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: surround: %d edge points, the map mirrored %d tiles and carried out %.0f, %d trees, in %.1f ms"), N, Mirror, Ring[Nr - 1], Trees, (FPlatformTime::Seconds() - T0) * 1000.0);
}
