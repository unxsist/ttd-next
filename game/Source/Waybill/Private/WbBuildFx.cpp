#include "WbBuildFx.h"
#include "WbAudio.h"
#include "WbAssets.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbStandIns.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbRail.h"
#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	AWbBuildFx* GFx = nullptr;

	float EaseOutCubic(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); const float U = 1.0f - T; return 1.0f - U * U * U; }
	float EaseInCubic(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return T * T * T; }
	/** 0 -> 1 with an overshoot past 1 before it settles (C1 sets how far). */
	float EaseOutBack(float T, float C1) { T = FMath::Clamp(T, 0.0f, 1.0f); const float C3 = C1 + 1.0f, U = T - 1.0f; return 1.0f + C3 * U * U * U + C1 * U * U; }

	enum EPuff : uint8 { Dust = 0, Leaf = 1, Crumb = 2, NumPuffs = 3 };
}

float AWbBuildFx::FixedStep = 0.0f;
double AWbBuildFx::Clock = 0.0;

AWbBuildFx::AWbBuildFx()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWbBuildFx::Init(UWbGame* InGame)
{
	Game = InGame;
	GFx = this;
	const FWbTune& T = FWbTune::Get();
	DropCm = T.F(TEXT("anim.drop_cm"), 140.0f);
	Overshoot = T.F(TEXT("anim.overshoot"), 1.6f);
	SettleS = T.F(TEXT("anim.settle_s"), 0.12f);
	HeavyS = T.F(TEXT("anim.heavy_s"), 0.17f);
	RemoveS = T.F(TEXT("anim.remove_s"), 0.15f);
	StepS = T.F(TEXT("anim.step_s"), 0.025f);
	RippleS = T.F(TEXT("anim.ripple_s"), 0.23f);
	EaseS = T.F(TEXT("anim.land_s"), 0.12f);
	DustSize = T.F(TEXT("anim.dust_size"), 1.3f);
	DustAlpha = T.F(TEXT("anim.dust_alpha"), 0.95f);
	// Puffs: the steam puff mesh and its material (M_TileSteam: Tint, alpha in custom data 0), tinted per kind.
	const FLinearColor Tints[NumPuffs] = {
		T.C(TEXT("anim.dust_tint"), FLinearColor(0.62f, 0.55f, 0.44f)),
		T.C(TEXT("anim.leaf_tint"), FLinearColor(0.20f, 0.34f, 0.10f)),
		T.C(TEXT("anim.crumb_tint"), FLinearColor(0.30f, 0.22f, 0.14f)) };
	UStaticMesh* PuffMesh = Game->Assets().Mesh(TEXT("fx_steam_puff"));
	for (int32 k = 0; k < NumPuffs; ++k)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(PuffMesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(k != Dust);
		C->SetMobility(EComponentMobility::Movable);
		C->NumCustomDataFloats = 1;
		if (PuffMesh && PuffMesh->GetMaterial(0))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(PuffMesh->GetMaterial(0), this);
			M->SetVectorParameterValue(TEXT("Tint"), Tints[k]);
			C->SetMaterial(0, M);
			PuffMids.Add(M);
		}
		C->RegisterComponent();
		PuffComps.Add(C);
	}
}

void AWbBuildFx::Sound(EWbFxSound Event, const FVector& At)
{
	UWbAudio::Build(uint8(Event), At);
	UE_LOG(LogWb, VeryVerbose, TEXT("LogWb: fx sound %d at %s"), int32(Event), *At.ToString());
}

float AWbBuildFx::LandEase(int32 X, int32 Y)
{
	if (!GFx || GFx->Eases.Num() == 0 || X < 0 || Y < 0 || X > GFx->W || Y > GFx->H) { return 0.0f; }
	const FEase* E = GFx->Eases.Find(Y * (GFx->W + 1) + X);
	return E ? E->From * (1.0f - EaseOutCubic(E->Age / FMath::Max(GFx->EaseS, 0.01f))) : 0.0f;
}

// ------------------------------------------------------------------------------------------------ what is drawn

void AWbBuildFx::Caches(bool bAll, const TArray<FIntPoint>* Tiles)
{
	const wbg::Core& C = Game->Core();
	if (bAll)
	{
		W = C.width(); H = C.height();
		Bits.SetNumZeroed(W * H);
		TreeCount.SetNumZeroed(W * H);
		Points.SetNumZeroed((W + 1) * (H + 1));
		Parts.Reset();
		for (int32 Y = 0; Y <= H; ++Y) { for (int32 X = 0; X <= W; ++X) { Points[Y * (W + 1) + X] = int8(C.point(X, Y)); } }
		TArray<FWbPart> P;
		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				const int32 I = Y * W + X;
				TreeCount[I] = C.tile(X, Y).trees;
				P.Reset();
				Bits[I] = AWbRail::AddTileDraw(C, X, Y, 0xFF, P);
				if (P.Num()) { Parts.Add(I, P); }
			}
		}
		BridgeParts.Reset();
		TunnelParts.Reset();
		for (const wbg::Bridge& B : C.bridges())
		{
			TMap<FName, TArray<FTransform>> M;
			AWbRail::AddBridge(C, C.bridge_view(B.id), M);
			TArray<FWbPart>& Out = BridgeParts.Add(B.id);
			for (const auto& KV : M) { for (const FTransform& X : KV.Value) { Out.Add({ KV.Key, X, 0 }); } }
		}
		for (const wbg::Tunnel& Tn : C.tunnels())
		{
			TMap<FName, TArray<FTransform>> M;
			AWbRail::AddTunnel(C.tunnel_view(Tn.id), M);
			TArray<FWbPart>& Out = TunnelParts.Add(Tn.id);
			for (const auto& KV : M) { for (const FTransform& X : KV.Value) { Out.Add({ KV.Key, X, 0 }); } }
		}
	}
}

void AWbBuildFx::Reset()
{
	Items.Reset();
	Particles.Reset();
	const bool bEased = Eases.Num() > 0;
	Eases.Reset();
	EaseTiles.Reset();
	bHaveOrigin = false;
	if (AWbRail* Rail = Game->GetRail()) { Rail->ClearHidden(); }
	Caches(true, nullptr);
	DrawMeshes();
	DrawParticles(0.0f);
	if (bEased && Game->GetLand()) { /* the land was redrawn whole by the caller */ }
}

// ------------------------------------------------------------------------------------------------ changes

void AWbBuildFx::AddItems(const TArray<FWbPart>& InParts, uint8 Mask, const FIntPoint& Tile, uint8 Kind, double Dist, int32 Bridge, int32 Tunnel, double PivotZ)
{
	bool bFirst = true;
	for (const FWbPart& P : InParts)
	{
		if (Tile.X >= 0 && !(Mask & (1 << P.Bit))) { continue; }
		FItem It;
		It.Mesh = P.Mesh;
		It.Xf = P.Xf;
		It.Kind = Kind;
		It.bWorld = bWorldChange;
		It.Tile = Tile;
		It.Bits = Tile.X >= 0 ? uint8(1 << P.Bit) : 0;
		It.Bridge = Bridge;
		It.Tunnel = Tunnel;
		It.Delay = float(Dist);   // the ripple distance for now; turned into seconds once every change is known
		It.Pivot = Tile.X >= 0 ? Wb::ToUE(Tile.X + 0.5, Tile.Y + 0.5, 0.0) : P.Xf.GetLocation();
		It.Pivot.Z = Tile.X >= 0 ? P.Xf.GetLocation().Z : P.Xf.GetLocation().Z + PivotZ;
		It.bPuffed = !bFirst;     // one puff per tile (or structure part group), not per part
		bFirst = Tile.X >= 0 ? false : bFirst;
		Items.Add(It);
	}
}

void AWbBuildFx::OnChanged(const TArray<FIntPoint>& Tiles)
{
	const wbg::Core& C = Game->Core();
	if (W != C.width() || H != C.height() || Bits.Num() != W * H) { Reset(); return; }
	AWbRail* Rail = Game->GetRail();
	const int32 First = Items.Num();
	// Where the ripple starts: the command's first tile, else the middle of what changed.
	FVector2D Origin = NextOrigin;
	if (!bHaveOrigin)
	{
		FVector2D Sum(0, 0);
		for (const FIntPoint& T : Tiles) { Sum += FVector2D(T.X, T.Y); }
		Origin = Tiles.Num() ? Sum / Tiles.Num() : FVector2D::ZeroVector;
	}
	const float Speed = FMath::Max(0.25f, NextSpeed);
	const bool bReverse = bNextReverse;
	bWorldChange = !bHaveOrigin;     // sound-3 (2b): no command set an origin: the world built this itself (a town)
	bHaveOrigin = false; NextSpeed = 1.0f; bNextReverse = false;

	TSet<FIntPoint> Seen;
	TArray<FWbPart> Now;
	bool bLand = false, bTrees = false;
	for (const FIntPoint& T : Tiles)
	{
		if (T.X < 0 || T.Y < 0 || T.X >= W || T.Y >= H || Seen.Contains(T)) { continue; }
		Seen.Add(T);
		const int32 I = T.Y * W + T.X;
		Now.Reset();
		const uint8 NowBits = AWbRail::AddTileDraw(C, T.X, T.Y, 0xFF, Now);
		const uint8 Old = Bits[I];
		const uint8 Came = NowBits & ~Old, Went = Old & ~NowBits;
		const double Dist = FVector2D::Distance(FVector2D(T.X, T.Y), Origin);
		if (Came | Went)
		{
			// Whatever of these bits still moves from an earlier change stops: this change takes over.
			Items.RemoveAll([&](const FItem& It) { return It.Tile == T && (It.Bits & (Came | Went)); });
		}
		if (Came) { AddItems(Now, Came, T, (Came & 0x80) ? 1 : 0, Dist, 0, 0, 0.0); }
		if (Went) { if (const TArray<FWbPart>* Was = Parts.Find(I)) { AddItems(*Was, Went, T, 2, Dist, 0, 0, 0.0); } }
		Bits[I] = NowBits;
		if (Now.Num()) { Parts.Add(I, Now); } else { Parts.Remove(I); }
		// trees cleared drop a few leaves
		const wbg::Tile Ti = C.tile(T.X, T.Y);
		if (Ti.trees < TreeCount[I])
		{
			const double Z = Game->GetLand() ? Game->GetLand()->GroundLevel(T.X + 0.5, T.Y + 0.5) : 0.0;
			Puff(Wb::ToUE(T.X + 0.5, T.Y + 0.5, Z) + FVector(0, 0, 700.0), 5 * (TreeCount[I] - Ti.trees), Leaf);
			bTrees = true;
		}
		TreeCount[I] = Ti.trees;
		// moved corners ease to their new height
		for (int32 c = 0; c < 4; ++c)
		{
			const int32 Px = T.X + (c & 1), Py = T.Y + (c >> 1);
			const int32 Pi = Py * (W + 1) + Px;
			const int8 Was = Points[Pi], Is = int8(C.point(Px, Py));
			if (Was == Is) { continue; }
			const float Left = LandEase(Px, Py);
			FEase& E = Eases.FindOrAdd(Pi);
			E.From = Left + float(Was - Is);
			E.Age = 0.0f;
			Points[Pi] = Is;
			for (int32 dy = -1; dy <= 0; ++dy) { for (int32 dx = -1; dx <= 0; ++dx) { EaseTiles.AddUnique(FIntPoint(Px + dx, Py + dy)); } }
			Puff(Wb::ToUE(Px, Py, FMath::Max<double>(Is, AWbLand::WaterLevel())), 4, Crumb);
			bLand = true;
		}
	}
	if (bLand && !bWorldChange) { Sound(EWbFxSound::LandMove, Wb::ToUE(Origin.X, Origin.Y, 0.0)); }
	if (bTrees && !bWorldChange) { Sound(EWbFxSound::TreesCleared, Wb::ToUE(Origin.X, Origin.Y, 0.0)); }

	// The ripple: every tile's delay from its distance, all within RippleS (StepS a tile for short drags).
	double MaxD = 0.0;
	for (int32 i = First; i < Items.Num(); ++i) { MaxD = FMath::Max(MaxD, double(Items[i].Delay)); }
	for (int32 i = First; i < Items.Num(); ++i)
	{
		FItem& It = Items[i];
		double D = It.Delay;
		if (bReverse) { D = MaxD - D; }
		const double Step = It.Kind == 2 ? StepS * 0.5 : StepS, Span = It.Kind == 2 ? RippleS * 0.5 : RippleS;
		It.Delay = float(FMath::Min(D * Step, MaxD > 0.0 ? Span * D / MaxD : 0.0) / Speed);
		It.Dur = (It.Kind == 2 ? RemoveS : It.Kind == 1 ? HeavyS : SettleS) / Speed;
	}

	// Bridges and tunnels: what came grows from the heads (a bridge) or settles (tunnel mouths); what went shrinks.
	TSet<uint32> Have;
	for (const wbg::Bridge& B : C.bridges())
	{
		Have.Add(B.id);
		if (BridgeParts.Contains(B.id)) { continue; }
		TMap<FName, TArray<FTransform>> M;
		AWbRail::AddBridge(C, C.bridge_view(B.id), M);
		TArray<FWbPart>& Out = BridgeParts.Add(B.id);
		for (const auto& KV : M) { for (const FTransform& X : KV.Value) { Out.Add({ KV.Key, X, 0 }); } }
		const FVector2D A(B.ax + 0.5, B.ay + 0.5), Bb(B.bx + 0.5, B.by + 0.5);
		const double Len = FMath::Max(1.0, FVector2D::Distance(A, Bb) * 0.5);
		for (const FWbPart& P : Out)
		{
			const FVector M2 = Wb::ToMap(P.Xf.GetLocation());
			const double D = FMath::Min(FVector2D::Distance(FVector2D(M2.X, M2.Y), A), FVector2D::Distance(FVector2D(M2.X, M2.Y), Bb));
			TArray<FWbPart> One = { P };
			AddItems(One, 0, FIntPoint(-1, -1), 0, 0.0, int32(B.id), 0, 0.0);
			FItem& It = Items.Last();
			It.Delay = float(FMath::Min(D * StepS * 1.6, RippleS * D / Len) / Speed);
			It.Dur = SettleS * 1.2f / Speed;
			It.bPuffed = true;   // no dust over water: the heads' track tiles puff
		}
		if (Rail) { Rail->SetHiddenStructure(true, B.id, true); }
	}
	for (auto It = BridgeParts.CreateIterator(); It; ++It)
	{
		if (Have.Contains(It.Key())) { continue; }
		Items.RemoveAll([&](const FItem& X) { return X.Bridge == int32(It.Key()); });
		AddItems(It.Value(), 0, FIntPoint(-1, -1), 2, 0.0, 0, 0, 0.0);
		for (int32 i = Items.Num() - It.Value().Num(); i < Items.Num(); ++i) { Items[i].Dur = RemoveS / Speed; Items[i].bPuffed = Items[i].Mesh != FName(TEXT("bridge_deck")); }
		if (Rail) { Rail->SetHiddenStructure(true, It.Key(), false); }
		It.RemoveCurrent();
	}
	Have.Reset();
	for (const wbg::Tunnel& Tn : C.tunnels())
	{
		Have.Add(Tn.id);
		if (TunnelParts.Contains(Tn.id)) { continue; }
		TMap<FName, TArray<FTransform>> M;
		AWbRail::AddTunnel(C.tunnel_view(Tn.id), M);
		TArray<FWbPart>& Out = TunnelParts.Add(Tn.id);
		for (const auto& KV : M) { for (const FTransform& X : KV.Value) { Out.Add({ KV.Key, X, 0 }); } }
		for (const FWbPart& P : Out)
		{
			TArray<FWbPart> One = { P };
			AddItems(One, 0, FIntPoint(-1, -1), 1, 0.0, 0, int32(Tn.id), 0.0);
			Items.Last().Delay = 0.0f;
			Items.Last().Dur = HeavyS / Speed;
		}
		if (Rail) { Rail->SetHiddenStructure(false, Tn.id, true); }
	}
	for (auto It = TunnelParts.CreateIterator(); It; ++It)
	{
		if (Have.Contains(It.Key())) { continue; }
		Items.RemoveAll([&](const FItem& X) { return X.Tunnel == int32(It.Key()); });
		AddItems(It.Value(), 0, FIntPoint(-1, -1), 2, 0.0, 0, 0, 0.0);
		for (int32 i = Items.Num() - It.Value().Num(); i < Items.Num(); ++i) { Items[i].Dur = RemoveS / Speed; }
		if (Rail) { Rail->SetHiddenStructure(false, It.Key(), false); }
		It.RemoveCurrent();
	}

	// What came is hidden in the rail's chunks while it moves here (the rail redraws these tiles next).
	if (Rail)
	{
		TMap<FIntPoint, uint8> Hide;
		for (const FItem& It : Items) { if (It.Tile.X >= 0 && It.Kind != 2) { Hide.FindOrAdd(It.Tile) |= It.Bits; } }
		for (const FIntPoint& T : Seen) { Rail->SetHidden(T, Hide.FindRef(T)); }
	}
	Started += Items.Num() - First;
}

// ------------------------------------------------------------------------------------------------ the frame

void AWbBuildFx::Puff(const FVector& At, int32 Count, uint8 Type, float Scale)
{
	for (int32 i = 0; i < Count && Particles.Num() < 3000; ++i)
	{
		FParticle P;
		P.Type = Type;
		P.Spin = Rng.FRandRange(0.0f, 360.0f);
		if (Type == Dust)
		{
			// low and wide, along the ground: a soft ring that spreads and fades. It grows with the view (r1b wire: at
			// the default zoom the 1b puff was too faint to see), so it reads as a puff at every zoom: small at the
			// closest, about twice that at 40 tiles across.
			const float A = Rng.FRandRange(0.0f, 2.0f * PI);
			const float Zs = DustZoom * Scale;
			P.P = At + FVector(FMath::Cos(A), FMath::Sin(A), 0.0f) * Rng.FRandRange(60.0f, 220.0f) * Zs + FVector(0, 0, 40.0f);
			P.V = FVector(FMath::Cos(A), FMath::Sin(A), 0.0f) * Rng.FRandRange(160.0f, 320.0f) * Zs + FVector(0, 0, Rng.FRandRange(60.0f, 160.0f) * DustZoom);
			P.Life = Rng.FRandRange(0.5f, 0.8f);
			P.Size = Rng.FRandRange(220.0f, 330.0f) * DustSize * Scale;   // times the zoom factor of the frame it is drawn in
		}
		else if (Type == Leaf)
		{
			P.P = At + FVector(Rng.FRandRange(-350.0f, 350.0f), Rng.FRandRange(-350.0f, 350.0f), Rng.FRandRange(-200.0f, 250.0f));
			P.V = FVector(Rng.FRandRange(-120.0f, 120.0f), Rng.FRandRange(-120.0f, 120.0f), Rng.FRandRange(-60.0f, 40.0f));
			P.Life = Rng.FRandRange(0.9f, 1.4f);
			P.Size = Rng.FRandRange(45.0f, 70.0f);
		}
		else
		{
			P.P = At + FVector(Rng.FRandRange(-60.0f, 60.0f), Rng.FRandRange(-60.0f, 60.0f), 30.0f);
			P.V = FVector(Rng.FRandRange(-260.0f, 260.0f), Rng.FRandRange(-260.0f, 260.0f), Rng.FRandRange(420.0f, 700.0f));
			P.Life = Rng.FRandRange(0.35f, 0.5f);
			P.Size = Rng.FRandRange(45.0f, 75.0f);
		}
		Particles.Add(P);
	}
}

UInstancedStaticMeshComponent* AWbBuildFx::Comp(FName Mesh)
{
	TObjectPtr<UInstancedStaticMeshComponent>& C = Comps.FindOrAdd(Mesh);
	if (!C)
	{
		C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(WbStandIns::Mesh(Game, Mesh));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
	}
	return C;
}

void AWbBuildFx::DrawMeshes()
{
	TMap<FName, TArray<FTransform>> Out;
	for (const FItem& It : Items)
	{
		const float T = (It.Age - It.Delay) / FMath::Max(It.Dur, 0.001f);
		double S = 1.0, Z = 0.0;
		if (It.Kind == 2)
		{
			// shrink away (shown whole until its turn: it was there)
			const float U = FMath::Clamp(T, 0.0f, 1.0f);
			S = 1.0 - EaseInCubic(U) * 0.98;
			Z = 40.0 * U;
		}
		else
		{
			if (T < 0.0f) { continue; }   // not its turn yet
			const float C1 = It.Kind == 1 ? Overshoot * 1.5f : Overshoot;
			const float Drop = It.Kind == 1 ? DropCm * 1.7f : DropCm;
			Z = Drop * (1.0 - EaseOutBack(T, C1));
			S = 0.7 + 0.3 * EaseOutCubic(T / 0.45f);
		}
		FTransform X = It.Xf;
		X.SetLocation(It.Pivot + (It.Xf.GetLocation() - It.Pivot) * S + FVector(0, 0, Z));
		X.SetScale3D(It.Xf.GetScale3D() * S);
		Out.FindOrAdd(It.Mesh).Add(X);
	}
	for (auto& KV : Comps)
	{
		UInstancedStaticMeshComponent* C = KV.Value;
		const TArray<FTransform>* X = Out.Find(KV.Key);
		const int32 N = X ? X->Num() : 0;
		if (C->GetInstanceCount() == N) { if (N) { C->BatchUpdateInstancesTransforms(0, *X, true, true, true); } }
		else { C->ClearInstances(); if (N) { C->AddInstances(*X, false, true, false); } }
	}
	for (const auto& KV : Out) { if (!Comps.Contains(KV.Key)) { Comp(KV.Key)->AddInstances(KV.Value, false, true, false); } }
}

void AWbBuildFx::DrawParticles(float Dt)
{
	TArray<FTransform> X[NumPuffs];
	TArray<float> A[NumPuffs];
	for (int32 i = Particles.Num() - 1; i >= 0; --i)
	{
		FParticle& P = Particles[i];
		P.Age += Dt;
		if (P.Age >= P.Life) { Particles.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		if (P.Type == Dust) { P.V *= FMath::Exp(-5.0f * Dt); }
		else if (P.Type == Leaf) { P.V.Z -= 260.0f * Dt; P.V.Z = FMath::Max(P.V.Z, -420.0f); P.V.X += FMath::Sin(P.Age * 9.0f + P.Spin) * 600.0f * Dt; P.Spin += 400.0f * Dt; }
		else { P.V.Z -= 2400.0f * Dt; }
		P.P += P.V * Dt;
	}
	for (const FParticle& P : Particles)
	{
		const float T = P.Age / P.Life;
		float S = P.Size / 100.0f, Al = 1.0f;
		FVector Sc(S);
		if (P.Type == Dust) { S *= (0.7f + 0.8f * FMath::Sqrt(T)) * DustZoom; Sc = FVector(S, S, S * 0.6f); Al = DustAlpha * FMath::SmoothStep(0.0f, 0.08f, T) * FMath::Pow(1.0f - T, 1.2f); }
		else if (P.Type == Leaf) { Sc = FVector(S, S * 0.6f, S * 0.12f); Al = FMath::Min(1.0f, (1.0f - T) * 3.0f); }
		else { Sc = FVector(S); Al = FMath::Min(1.0f, (1.0f - T) * 4.0f); }
		X[P.Type].Add(FTransform(FRotator(P.Type == Leaf ? P.Spin * 0.5f : 0.0f, P.Spin, P.Type == Leaf ? P.Spin : 0.0f), P.P, Sc));
		A[P.Type].Add(Al);
	}
	for (int32 k = 0; k < NumPuffs && k < PuffComps.Num(); ++k)
	{
		UInstancedStaticMeshComponent* C = PuffComps[k];
		if (C->GetInstanceCount() != X[k].Num()) { C->ClearInstances(); if (X[k].Num()) { C->AddInstances(X[k], false, true, false); } }
		else if (X[k].Num()) { C->BatchUpdateInstancesTransforms(0, X[k], true, true, true); }
		for (int32 i = 0; i < A[k].Num(); ++i) { C->SetCustomDataValue(i, 0, A[k][i], i == A[k].Num() - 1); }
	}
}

void AWbBuildFx::TickFx(float Dt)
{
	Dt = FixedStep > 0.0f ? FixedStep : FMath::Clamp(Dt, 0.0f, 0.05f);
	Clock += Dt;
	if (const AWbCameraRig* Rig = Game->GetRig()) { DustZoom = FMath::Clamp(float(Rig->TilesAcross() / 20.0), 0.8f, 2.0f); }
	if (Items.Num() == 0 && Particles.Num() == 0 && Eases.Num() == 0 && EaseTiles.Num() == 0) { return; }
	// the land
	if (Eases.Num() > 0 || EaseTiles.Num() > 0)
	{
		for (auto It = Eases.CreateIterator(); It; ++It) { It.Value().Age += Dt; if (It.Value().Age >= EaseS) { It.RemoveCurrent(); } }
		if (AWbLand* Land = Game->GetLand()) { Land->RebuildGround(EaseTiles); }
		if (Eases.Num() == 0) { EaseTiles.Reset(); }
	}
	// the pieces
	TSet<FIntPoint> Done;
	TSet<int32> DoneBridges, DoneTunnels;
	for (int32 i = Items.Num() - 1; i >= 0; --i)
	{
		FItem& It = Items[i];
		It.Age += Dt;
		const float T = (It.Age - It.Delay) / FMath::Max(It.Dur, 0.001f);
		if (!It.bPuffed && T >= (It.Kind == 2 ? 0.0f : 0.55f))
		{
			It.bPuffed = true;
			const FVector At = It.Tile.X >= 0 ? It.Pivot : It.Xf.GetLocation();
			Puff(At, It.Kind == 1 ? 7 : It.Kind == 2 ? 2 : 3, Dust, It.Kind == 1 ? 1.4f : It.Kind == 2 ? 0.8f : 1.0f);
			// sound-3 (2b): what a town builds by itself sounds as a building site, quiet and placed (WbAudio's own pauses)
			if (It.bWorld) { UWbAudio::Works(EWbWorldSound::Site, At, uint32(FMath::Max(0, It.Tile.Y) * 4096 + FMath::Max(0, It.Tile.X))); }
			else Sound(It.Kind == 2 ? EWbFxSound::PieceGone : It.Kind == 1 ? EWbFxSound::DepotLand : It.Tile.X >= 0 ? EWbFxSound::PieceLand : EWbFxSound::StructureLand, At);
		}
		if (T >= 1.0f)
		{
			// A bridge's or tunnel's parts stay (settled) until all of it has landed: the rail draws it whole then.
			if (It.Bridge || It.Tunnel) { if (It.Bridge) { DoneBridges.Add(It.Bridge); } if (It.Tunnel) { DoneTunnels.Add(It.Tunnel); } continue; }
			// A settled piece stays drawn here (at rest) until every piece of the change has landed; then the rail
			// takes them back a chunk or two a frame (rebuilding chunks as each tile lands cost frames on long drags).
			if (It.Tile.X >= 0 && It.Kind != 2) { continue; }
			Items.RemoveAtSwap(i, 1, EAllowShrinking::No);
		}
	}
	// structures whose every part has landed
	TSet<int32> StillB, StillT;
	for (const FItem& It : Items)
	{
		if ((It.Age - It.Delay) < It.Dur) { if (It.Bridge) { StillB.Add(It.Bridge); } if (It.Tunnel) { StillT.Add(It.Tunnel); } }
	}
	for (auto It = DoneBridges.CreateIterator(); It; ++It) { if (StillB.Contains(*It)) { It.RemoveCurrent(); } }
	for (auto It = DoneTunnels.CreateIterator(); It; ++It) { if (StillT.Contains(*It)) { It.RemoveCurrent(); } }
	if (DoneBridges.Num() || DoneTunnels.Num())
	{
		Items.RemoveAll([&](const FItem& X) { return (X.Bridge && DoneBridges.Contains(X.Bridge)) || (X.Tunnel && DoneTunnels.Contains(X.Tunnel)); });
	}
	// every piece landed: hand the settled ones back to the rail, at most two chunks a frame
	bool bLanding = false;
	for (const FItem& It : Items) { if (It.Tile.X >= 0 && It.Kind != 2 && (It.Age - It.Delay) < It.Dur) { bLanding = true; break; } }
	if (!bLanding)
	{
		TSet<int32> Chunks;
		for (const FItem& It : Items)
		{
			if (It.Tile.X < 0 || It.Kind == 2) { continue; }
			const int32 Ck = (It.Tile.Y / 16) * 1024 + It.Tile.X / 16;
			if (Chunks.Num() < 2) { Chunks.Add(Ck); }
			if (Chunks.Contains(Ck)) { Done.Add(It.Tile); }
		}
		Items.RemoveAll([&](const FItem& X) { return X.Tile.X >= 0 && X.Kind != 2 && Done.Contains(X.Tile); });
	}
	AWbRail* Rail = Game->GetRail();
	if (Rail && (Done.Num() || DoneBridges.Num() || DoneTunnels.Num()))
	{
		TMap<FIntPoint, uint8> Hide;
		for (const FItem& It : Items) { if (It.Tile.X >= 0 && It.Kind != 2) { Hide.FindOrAdd(It.Tile) |= It.Bits; } }
		TArray<FIntPoint> Redraw;
		for (const FIntPoint& T : Done)
		{
			const uint8 Now = Hide.FindRef(T);
			if (Now != Rail->GetHidden(T)) { Rail->SetHidden(T, Now); Redraw.Add(T); }
		}
		if (Redraw.Num()) { Rail->Rebuild(Redraw); }
		for (int32 Id : DoneBridges) { Rail->SetHiddenStructure(true, uint32(Id), false); }
		for (int32 Id : DoneTunnels) { Rail->SetHiddenStructure(false, uint32(Id), false); }
		if (DoneBridges.Num() || DoneTunnels.Num()) { Rail->RebuildStructures(); }
	}
	DrawMeshes();
	DrawParticles(Dt);
}
