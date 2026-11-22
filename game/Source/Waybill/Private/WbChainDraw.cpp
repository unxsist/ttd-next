// Step 2a: the first chain in the world (WbChainDraw.h).
#include "WbChainDraw.h"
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
#include "UObject/StrongObjectPtr.h"

namespace
{
	TMap<FName, TStrongObjectPtr<UStaticMesh>> GChainMeshes;

	const FColor Earth(112, 92, 66), Chips(150, 124, 86), LogEnd(176, 140, 92), Bark(92, 70, 50), Plank(196, 164, 118), Stone(132, 128, 120),
		BrickC(140, 84, 62), SlateC(70, 74, 82), TimberC(104, 78, 54), Iron(60, 64, 70), White(240, 240, 236);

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
	else if (N.StartsWith(TEXT("st_goods_")))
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
	UMaterialInterface* G = Game->Assets().GhostMaterial();
	GhostMid = UMaterialInstanceDynamic::Create(G, this);
	GhostMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.build"), FLinearColor(0.80f, 0.96f, 1.0f)));
	GhostMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("ghost.opacity"), 0.62f));
	RedMid = UMaterialInstanceDynamic::Create(G, this);
	RedMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("ghost.refused"), FLinearColor(1.0f, 0.16f, 0.10f)));
	RedMid->SetScalarParameterValue(TEXT("Opacity"), 0.66f);
	ReachMid = UMaterialInstanceDynamic::Create(G, this);
	ReachMid->SetVectorParameterValue(TEXT("Color"), FWbTune::Get().C(TEXT("chain.reach_color"), FLinearColor(0.95f, 0.85f, 0.45f)));
	ReachMid->SetScalarParameterValue(TEXT("Opacity"), FWbTune::Get().F(TEXT("chain.reach_opacity"), 0.22f));
	SmokeSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Tiles/Fx/NS_Steam.NS_Steam"), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

void AWbChainDraw::Reset()
{
	LandedAt.Reset();
	SeenWorks.Reset();
	NodeOpenSeen.Reset();
	bFirstFill = true;
	LastKey = 0;
	EventAt = -1e9;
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
	const FWbChain& Ch = Game->Chain();
	const wbg::Core& C = Game->Core();
	const double Now = FPlatformTime::Seconds();
	// works that came: the settle
	TSet<uint32> Works;
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind != EWbSiteKind::Works) { continue; }
		Works.Add(S.Id);
		if (!SeenWorks.Contains(S.Id) && !bFirstFill)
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
	for (auto It = LandedAt.CreateIterator(); It; ++It) { if (Now - It.Value() > 0.6) { It.RemoveCurrent(); } else { bSettling = true; } }

	// a key of what is drawn: rebuild the instances only when it changes (or while something settles)
	uint32 Key = uint32(Ch.Sites().Num()) * 2654435761u;
	for (const FWbSite& S : Ch.Sites())
	{
		Key = HashCombineFast(Key, GetTypeHash(S.Tiles.Min) ^ (uint32(S.Kind) << 28) ^ (uint32(S.Turn) << 24) ^ uint32(S.Stack) << 20);
		for (const FWbGoodCount& G : S.Waiting) { Key = HashCombineFast(Key, uint32(G.Good) * 977u + uint32(G.Count)); }
	}
	Key = HashCombineFast(Key, uint32(C.revision()));
	TArray<FVector> Chimneys;
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind == EWbSiteKind::Works && S.bWorking) { Chimneys.Add(SiteXf(S.Tiles, S.Turn).TransformPosition(FVector(1300.0, -600.0, 1700.0))); }
	}
	Smoke(Chimneys);
	NodeEvent(Dt);
	if (Key == LastKey && !bSettling) { return; }
	LastKey = Key;

	TMap<FName, TArray<FTransform>> B;
	auto Level = [](int32 Count, int32 Cap) { return Count <= 0 ? 0 : FMath::Clamp(FMath::RoundToInt(4.0f * Count / FMath::Max(1, Cap)), 1, 4); };
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind == EWbSiteKind::Station) { continue; }
		FTransform X = SiteXf(S.Tiles, S.Turn);
		if (const double* T0 = S.Kind == EWbSiteKind::Works ? LandedAt.Find(S.Id) : nullptr)
		{
			// drops in and settles with a small overshoot, as everything built does
			const double t = FMath::Clamp((Now - *T0) / 0.35, 0.0, 1.0);
			const double Drop = (1.0 - t) * (1.0 - t) * 600.0;
			const double Squash = 1.0 + 0.08 * FMath::Sin(t * PI) * (t > 0.6 ? 1.0 : 0.0);
			X.AddToTranslation(FVector(0, 0, Drop));
			X.SetScale3D(FVector(1.0, 1.0, 1.0 / Squash));
		}
		const int32 In = S.Waiting.Num() ? Level(S.Waiting[0].Count, S.Waiting[0].Cap) : 0;
		if (S.Kind == EWbSiteKind::Camp)
		{
			B.FindOrAdd(TEXT("wk_camp")).Add(X);
			B.FindOrAdd(FName(*FString::Printf(TEXT("wk_camp_logs_%d"), In))).Add(X);
		}
		else
		{
			B.FindOrAdd(TEXT("wk_sawmill")).Add(X);
			B.FindOrAdd(FName(*FString::Printf(TEXT("wk_sawmill_logs_%d"), In))).Add(X);
			B.FindOrAdd(FName(*FString::Printf(TEXT("wk_sawmill_timber_%d"), FMath::Clamp(S.Stack, 0, 4)))).Add(X);
		}
	}
	// goods waiting on a station's platforms: on the halves the furniture leaves free (WbRail.cpp AddPlatformParts),
	// 10 to a level, three levels to a half
	const float PerLevel = FWbTune::Get().F(TEXT("chain.platform_per_level"), 10.0f);
	for (const FWbSite& S : Ch.Sites())
	{
		if (S.Kind != EWbSiteKind::Station) { continue; }
		int32 Good = 0;
		TArray<TPair<int32, int32>> Left;     // good, levels to place
		for (const FWbGoodCount& G : S.Waiting) { if (G.Count > 0) { Left.Add({ G.Good, FMath::CeilToInt(G.Count / PerLevel) }); } }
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
					const TCHAR* GoodName = Left[Good].Key == 0 ? TEXT("logs") : TEXT("timber");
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
		if (N.OpenedAt > Now - 5.0)
		{
			++NodeEvents;
			EventAt = Now;
			const FVector F = Game->GetRig() ? Game->GetRig()->Target().Focus : FVector::ZeroVector;
			const FVector M = Wb::ToMap(F);
			EventPos = Wb::ToUE(M.X, M.Y, Game->GetLand() ? Game->GetLand()->SurfaceLevel(M.X, M.Y) : 0.0);
			AWbBuildFx::Sound(EWbFxSound::StructureLand, EventPos);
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
	const double t = (Now - EventAt) / 2.2;
	if (t < 0.0 || t > 1.0) { if (EventComp->GetInstanceCount()) { EventComp->ClearInstances(); } return; }
	TArray<FTransform> X;
	for (int32 i = 0; i < 3; ++i)
	{
		const double u = FMath::Clamp(t * 1.3 - i * 0.15, 0.0, 1.0);
		if (u <= 0.0 || u >= 1.0) { continue; }
		const double R = 400.0 + 3600.0 * FMath::Sqrt(u);
		X.Add(FTransform(FRotator::ZeroRotator, EventPos + FVector(0, 0, 80.0 + 900.0 * u * u), FVector(R / 100.0, R / 100.0, 1.0)));
	}
	if (EventComp->GetInstanceCount() == X.Num() && X.Num()) { EventComp->BatchUpdateInstancesTransforms(0, X, true, true, true); }
	else { EventComp->ClearInstances(); if (X.Num()) { EventComp->AddInstances(X, false, true, false); } }
}

void AWbChainDraw::ShowGhost(bool bShow, int32 Kind, FIntRect Tiles, int32 Turn, bool bOk)
{
	if (!bShow)
	{
		if (bGhostShown) { for (auto& KV : Ghost) { if (KV.Value) { KV.Value->ClearInstances(); } } }
		bGhostShown = false;
		return;
	}
	bGhostShown = true;
	TMap<FName, TArray<FTransform>> B;
	const FTransform X = SiteXf(Tiles, Turn);
	B.FindOrAdd(bOk ? FName(TEXT("wk_sawmill")) : FName(TEXT("wk_sawmill#red"))).Add(X);
	// the reach: every tile within three of the footprint, a light warm tint on the land
	const int32 R = FMath::RoundToInt(FWbTune::Get().F(TEXT("chain.reach"), 3.0f));
	AWbLand* Land = Game->GetLand();
	for (int32 Y = Tiles.Min.Y - R; Y < Tiles.Max.Y + R; ++Y)
	{
		for (int32 Xt = Tiles.Min.X - R; Xt < Tiles.Max.X + R; ++Xt)
		{
			if (Xt < 0 || Y < 0 || Xt >= Game->Core().width() || Y >= Game->Core().height()) { continue; }
			if (Xt >= Tiles.Min.X && Xt < Tiles.Max.X && Y >= Tiles.Min.Y && Y < Tiles.Max.Y) { continue; }
			const double Z = Land ? Land->SurfaceLevel(Xt + 0.5, Y + 0.5) : 0.0;
			B.FindOrAdd(TEXT("chain_reach")).Add(FTransform(Wb::ToUE(Xt + 0.5, Y + 0.5, Z) + FVector(0, 0, 25.0)));
		}
	}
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
			UMaterialInterface* M = Mesh == TEXT("chain_reach") ? ReachMid.Get() : S.EndsWith(TEXT("#red")) ? RedMid.Get() : GhostMid.Get();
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
