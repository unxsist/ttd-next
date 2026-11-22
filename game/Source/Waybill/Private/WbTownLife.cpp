#include "WbTownLife.h"
#include "WbAssets.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLife.h"
#include "WbTune.h"
#include "WbWorld.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	TWeakObjectPtr<AWbTownLife> GTownLife;

	// The town kit's chimney stacks (art/export/tiles/tw_<id>.json "chimneys": the pots grouped by stack, their middle
	// and the highest pot's top), Blender metres in the model's frame. The church and the square have none.
	struct FStack { float X, Y, Z; };
	struct FStacks { const TCHAR* Mesh; int32 N; FStack S[7]; };
	const FStacks GStacks[] = {
		{ TEXT("tw_cottage_a"), 2, { { 3.0f, 2.7f, 6.99f }, { 2.0f, -3.2f, 6.5f } } },
		{ TEXT("tw_cottage_b"), 2, { { 3.25f, -4.0f, 7.01f }, { 3.25f, 4.0f, 7.1f } } },
		{ TEXT("tw_cottage_c"), 2, { { 2.95f, -4.85f, 6.16f }, { -1.2f, 3.4f, 6.57f } } },
		{ TEXT("tw_farm_a"), 2, { { 3.45f, -6.85f, 8.45f }, { 3.45f, -0.95f, 8.38f } } },
		{ TEXT("tw_farm_b"), 1, { { 3.25f, 1.3f, 9.06f } } },
		{ TEXT("tw_inn"), 2, { { 2.75f, -4.6f, 10.01f }, { 2.75f, 1.0f, 10.02f } } },
		{ TEXT("tw_shop_a"), 3, { { 2.4f, -7.55f, 10.54f }, { 2.4f, 0.0f, 10.58f }, { 2.4f, 7.55f, 10.43f } } },
		{ TEXT("tw_shop_b"), 3, { { 2.4f, -7.55f, 12.67f }, { 2.4f, 0.0f, 12.57f }, { 2.4f, 7.55f, 12.65f } } },
		{ TEXT("tw_terrace_a"), 5, { { 2.7f, -7.55f, 9.73f }, { 2.7f, 0.0f, 9.75f }, { 2.7f, 7.55f, 9.71f }, { -2.7f, -5.92f, 4.86f }, { -2.7f, 5.92f, 4.99f } } },
		{ TEXT("tw_terrace_b"), 7, { { 2.5f, -7.55f, 12.22f }, { 2.5f, -2.67f, 12.4f }, { 2.5f, 2.67f, 12.34f }, { 2.5f, 7.55f, 12.29f }, { -3.1f, -6.48f, 5.05f }, { -3.1f, 1.15f, 5.04f }, { -3.1f, 4.19f, 4.93f } } },
		{ TEXT("tw_terrace_c"), 5, { { 2.7f, -7.55f, 9.93f }, { 2.7f, 0.0f, 9.89f }, { 2.7f, 7.55f, 9.89f }, { -2.7f, -5.92f, 4.86f }, { -2.7f, 5.92f, 4.99f } } },
		{ TEXT("tw_townhall"), 2, { { 0.95f, -4.5f, 12.5f }, { 0.95f, 4.5f, 12.48f } } },
	};

	uint32 Mix(uint32 A, uint32 B)
	{
		uint32 H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA77u;
		H ^= H >> 16; H *= 0x7FEB352Du; H ^= H >> 15; H *= 0x846CA68Bu; H ^= H >> 16;
		return H;
	}
	float U01(uint32 H) { return float(H & 0xFFFFFF) / float(0x1000000); }

	// rd_crossing's frame (art/blender/tiles/town.py GATE_HINGE): hinges at (+-3.2, +-2.9) m, Blender; gate _r (leaf
	// +X) at x = -3.2, _l (leaf -X) at x = 3.2. Closed: yaw 0 (across the road). Open: turned 90 degrees about the hinge
	// to stand along the road's edge, away from the track.
	void GatePose(int32 k, float Closed, FVector& Hinge, float& Yaw, bool& bRight)
	{
		const float Hx = (k & 1) ? 1.0f : -1.0f, Hy = (k & 2) ? 1.0f : -1.0f;
		Hinge = FVector(Hx * 320.0f, -Hy * 290.0f, 0.0f);
		bRight = Hx < 0.0f;
		// Blender turns counter-clockwise by (hy, or -hy for _l) * 90; Unreal's yaw runs the other way
		const float OpenYaw = -(bRight ? Hy : -Hy) * 90.0f;
		Yaw = OpenYaw * (1.0f - Closed);
	}

	UInstancedStaticMeshComponent* NewIsm(AActor* Owner, UStaticMesh* M)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
		C->SetupAttachment(Owner->GetRootComponent());
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
		return C;
	}
}

AWbTownLife::AWbTownLife()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AWbTownLife* AWbTownLife::Get(UWorld* World)
{
	if (!World) { return nullptr; }
	if (GTownLife.IsValid() && GTownLife->GetWorld() == World) { return GTownLife.Get(); }
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWbTownLife* L = World->SpawnActor<AWbTownLife>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	if (!L) { return nullptr; }
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(L);
	C->SetupAttachment(L->RootComponent);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->bUseAsyncCooking = false;
	C->SetMobility(EComponentMobility::Movable);
	C->RegisterComponent();
	L->SmokeMesh = C;
	L->SmokeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Tiles/Materials/MI_LookSteam.MI_LookSteam"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UE_LOG(LogWb, Display, TEXT("LogWb: town life: chimney smoke %s"), L->SmokeMat ? TEXT("on") : TEXT("missing (MI_LookSteam)"));
	GTownLife = L;
	return L;
}

void AWbTownLife::AddGates(const FTransform& Crossing, TMap<FName, TArray<FTransform>>& Out)
{
	if (FWbTune::Get().F(TEXT("life.gates"), 1.0f) < 0.5f) { return; }
	for (int32 k = 0; k < 4; ++k)
	{
		FVector Hinge; float Yaw; bool bRight;
		GatePose(k, 0.0f, Hinge, Yaw, bRight);
		Out.FindOrAdd(bRight ? TEXT("rd_crossing_gate_r") : TEXT("rd_crossing_gate_l")).Add(FTransform(FRotator(0.0f, Yaw, 0.0f), Hinge) * Crossing);
	}
}

// ------------------------------------------------------------------------------------------------------ the map

void AWbTownLife::Scan()
{
	const wbg::Core& Core = Game->Core();
	const wbg::Changes Ch = Core.changed_since(Revision);
	const bool bFull = !bScanned || Ch.all || Ch.revision < Revision || Core.width() != MapW || Core.height() != MapH;
	if (!bFull && Ch.tiles.empty()) { Revision = Ch.revision; return; }
	auto CrossingAt = [&](int32 X, int32 Y)
	{
		const wbg::RoadTile Rd = Core.road(X, Y);
		FCrossing Cr;
		Cr.Tile = FIntPoint(X, Y);
		// as AWbWorld draws rd_crossing
		Cr.X = FTransform(FRotator(0, Wb::YawFromMapDeg(Rd.crossing_yaw_deg), 0), Wb::ToUE(X + 0.5, Y + 0.5, Rd.z_mid));
		Cr.C = FVector2D(X + 0.5, Y + 0.5);
		const double A = FMath::DegreesToRadians(double(Rd.crossing_yaw_deg));
		Cr.Axis = FVector2D(FMath::Cos(A), FMath::Sin(A));
		return Cr;
	};
	if (bFull)
	{
		MapW = Core.width(); MapH = Core.height();
		bScanned = true;
		Crossings.Reset();
		Sources.Reset();
		Puffs.Reset();
		const FWbTune& T = FWbTune::Get();
		const float Share = T.F(TEXT("life.smoke_share"), 0.33f);
		FWbAssets& Assets = Game->Assets();
		for (int32 Y = 0; Y < MapH; ++Y)
		{
			for (int32 X = 0; X < MapW; ++X)
			{
				const wbg::Tile Tl = Core.tile(X, Y);
				if (Tl.road && Core.road(X, Y).crossing) { Crossings.Add(CrossingAt(X, Y)); }
				if (!Tl.house) { continue; }
				const wbg::House Hs = Core.house(X, Y);
				const FName Mn = AWbWorld::HouseMesh(Hs.kind, Hs.variant);
				if (!Assets.HasArt(Mn)) { continue; }
				const FStacks* St = nullptr;
				for (const FStacks& S : GStacks) { if (Mn == FName(S.Mesh)) { St = &S; break; } }
				if (!St) { continue; }
				// about one house in three smokes; the inn nearly always, the farms often, shops and the town hall seldom
				const float Chance = Share * (Hs.kind == wbg::HouseKind::Inn ? 2.6f : Hs.kind == wbg::HouseKind::Farm ? 1.5f : Hs.kind == wbg::HouseKind::Shop ? 0.5f
					: Hs.kind == wbg::HouseKind::TownHall ? 0.6f : 1.0f);
				const uint32 H = Mix(uint32(X) * 7919u + uint32(Y), 0x5307u);
				if (U01(H) >= Chance) { continue; }
				// as AWbWorld places the model (mirrored by variant bit 5)
				const double Mirror = ((Hs.variant >> 5) & 1) ? -1.0 : 1.0;
				const FTransform Hx(FRotator(0, Wb::YawFromMapDeg(Hs.yaw_deg), 0), Wb::ToUE(X + 0.5, Y + 0.5, Hs.z), FVector(1.0, Mirror, 1.0));
				// one stack, now and then two (the inn: two)
				const int32 First = int32((H >> 8) % uint32(St->N));
				const int32 Count = (Hs.kind == wbg::HouseKind::Inn || U01(H >> 4) < 0.2f) ? FMath::Min(2, St->N) : 1;
				for (int32 i = 0; i < Count; ++i)
				{
					const FStack& S = St->S[(First + i) % St->N];
					FSource Src;
					Src.P = Hx.TransformPosition(FVector(S.X * 100.0, -S.Y * 100.0, S.Z * 100.0 + 8.0));
					const uint32 Hs2 = Mix(H, uint32(i) + 17u);
					Src.Rate = FMath::Lerp(0.75f, 1.3f, U01(Hs2));
					Src.Strength = FMath::Lerp(0.6f, 1.0f, U01(Hs2 >> 5));
					Src.Seed = int32(Hs2 & 0x7FFFFFFF);
					Sources.Add(Src);
				}
			}
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: town life: %d chimneys smoke, %d level crossings"), Sources.Num(), Crossings.Num());
	}
	else
	{
		for (const wbg::TileRef& Tr : Ch.tiles)
		{
			const int32 Found = Crossings.IndexOfByPredicate([&](const FCrossing& C) { return C.Tile == FIntPoint(Tr.x, Tr.y); });
			const wbg::Tile Tl = Core.tile(Tr.x, Tr.y);
			const bool bNow = Tl.road && Core.road(Tr.x, Tr.y).crossing;
			if (bNow && Found == INDEX_NONE) { Crossings.Add(CrossingAt(Tr.x, Tr.y)); }
			else if (!bNow && Found != INDEX_NONE) { Crossings.RemoveAtSwap(Found); }
			else if (bNow) { const FCrossing Old = Crossings[Found]; Crossings[Found] = CrossingAt(Tr.x, Tr.y); Crossings[Found].Pos = Old.Pos; Crossings[Found].bClosed = Old.bClosed; }
		}
		for (FCrossing& C : Crossings) { C.bMoved = true; }
	}
	Revision = Ch.revision;
}

// ------------------------------------------------------------------------------------------------------ smoke

void AWbTownLife::Spawn(int32 Src, float Age)
{
	const FWbTune& T = FWbTune::Get();
	const FSource& S = Sources[Src];
	FPuff F;
	F.P = S.P + FVector(Rng.FRandRange(-6.f, 6.f), Rng.FRandRange(-6.f, 6.f), 0.0f);
	F.V = FVector(Rng.FRandRange(-10.f, 10.f), Rng.FRandRange(-10.f, 10.f), T.F(TEXT("life.smoke_rise_cms"), 110.0f) * Rng.FRandRange(0.8f, 1.2f));
	F.Age = 0.0f;
	F.Life = T.F(TEXT("life.smoke_life"), 7.0f) * Rng.FRandRange(0.8f, 1.2f);
	F.Size = T.F(TEXT("life.smoke_size_cm"), 45.0f) * Rng.FRandRange(0.8f, 1.2f);
	F.Spin = Rng.FRandRange(0.0f, 2.0f * PI);
	F.SpinRate = Rng.FRandRange(-0.25f, 0.25f);
	F.Wob = Rng.FRandRange(0.0f, 2.0f * PI);
	F.Frame = Rng.RandRange(0, 3);
	F.Src = Src;
	Puffs.Add(F);
	// a puff born earlier (a plume already there when the chimney comes into view)
	if (Age > 0.0f)
	{
		TArray<FPuff> One;
		One.Add(Puffs.Pop());
		const FVector Wind = AWbLife::WindVelocity(T.F(TEXT("life.smoke_wind"), 0.55f));
		for (float a = 0.0f; a < Age; a += 0.25f) { StepPuffs(One, FMath::Min(0.25f, Age - a), Wind); }
		if (One.Num() > 0) { Puffs.Add(One[0]); }
	}
}

void AWbTownLife::StepPuffs(TArray<FPuff>& List, float Dt, const FVector& Wind)
{
	const FWbTune& T = FWbTune::Get();
	const float Buoy = T.F(TEXT("life.smoke_buoy_cms"), 30.0f), Drag = T.F(TEXT("life.smoke_drag"), 0.6f);
	const float Kh = 1.0f - FMath::Exp(-Drag * Dt), Kz = 1.0f - FMath::Exp(-0.8f * Dt);
	for (int32 i = List.Num() - 1; i >= 0; --i)
	{
		FPuff& F = List[i];
		F.Age += Dt;
		if (F.Age >= F.Life) { List.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		// the wind takes it more as it rises; a slow sideways wander so it never stands as a column
		const float Up = FMath::Clamp(F.Age / 2.5f, 0.3f, 1.0f);
		const FVector Wander(40.0f * FMath::Sin(F.Wob + F.Age * 0.9f), 40.0f * FMath::Cos(F.Wob * 1.3f + F.Age * 0.7f), 0.0f);
		F.V.X += (Wind.X * Up + Wander.X - F.V.X) * Kh;
		F.V.Y += (Wind.Y * Up + Wander.Y - F.V.Y) * Kh;
		F.V.Z += (Buoy - F.V.Z) * Kz;
		F.P += F.V * Dt;
		F.Spin += F.SpinRate * Dt;
	}
}

void AWbTownLife::Smoke(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	if (!SmokeMat || !Rig || !Rig->Camera || T.F(TEXT("life.smoke"), 1.0f) < 0.5f || Sources.Num() == 0)
	{
		if (Puffs.Num() > 0 || SmokeMesh->GetNumSections() > 0) { Puffs.Reset(); SmokeMesh->ClearAllMeshSections(); }
		return;
	}
	const FWbView& V = Rig->GetView();
	const float Tiles = float(Rig->TilesAcross());
	// fades out when the towns are tiny (whole-map zoom), never pops
	const float Zoom = 1.0f - FMath::SmoothStep(T.F(TEXT("life.smoke_full_tiles"), 110.0f), T.F(TEXT("life.smoke_off_tiles"), 170.0f), Tiles);
	const double Reach = Tiles * Wb::TileUU * 1.0 + 6000.0;
	const float Gust = FMath::Clamp(T.F(TEXT("wind.gust"), 0.5f), 0.0f, 1.0f);
	// the steam's gust (WbLife Steam) so smoke and steam lean together
	const FVector Wind = AWbLife::WindVelocity(T.F(TEXT("life.smoke_wind"), 0.55f)) * (1.0f + Gust * 0.45f * FMath::Sin(Clock * 0.71) * FMath::Sin(Clock * 0.23 + 1.0));
	const float Life = T.F(TEXT("life.smoke_life"), 7.0f), Hz = T.F(TEXT("life.smoke_hz"), 2.2f);
	const int32 Cap = 2400;
	for (int32 s = 0; s < Sources.Num(); ++s)
	{
		FSource& S = Sources[s];
		const bool bNear = Zoom > 0.002f && FVector::Dist2D(S.P, V.Focus) < Reach;
		if (bNear && !S.bActive)
		{
			// comes into reach: a whole plume at once, as if it had always been smoking
			S.bActive = true;
			const int32 N = FMath::Min(int32(Life * Hz * S.Rate), 40);
			for (int32 k = 0; k < N && Puffs.Num() < Cap; ++k) { Spawn(s, (k + Rng.FRand()) / (Hz * S.Rate)); }
		}
		else if (!bNear && S.bActive) { S.bActive = false; }
		if (!S.bActive) { continue; }
		S.Debt += Dt * Hz * S.Rate;
		while (S.Debt >= 1.0f) { S.Debt -= 1.0f; if (Puffs.Num() < Cap) { Spawn(s, 0.0f); } }
	}
	// puffs of chimneys out of reach are dropped (out of sight)
	for (int32 i = Puffs.Num() - 1; i >= 0; --i) { if (!Sources[Puffs[i].Src].bActive) { Puffs.RemoveAtSwap(i, 1, EAllowShrinking::No); } }
	StepPuffs(Puffs, Dt, Wind);
	if (Puffs.Num() == 0) { if (SmokeMesh->GetNumSections() > 0) { SmokeMesh->ClearAllMeshSections(); } return; }

	const FTransform Cx = Rig->Camera->GetComponentTransform();
	const FVector Eye = Cx.GetLocation(), Right = Cx.GetRotation().GetRightVector(), Up = Cx.GetRotation().GetUpVector();
	const float Alpha = T.F(TEXT("life.smoke_alpha"), 0.55f) * Zoom, Grow = T.F(TEXT("life.smoke_grow"), 5.0f);
	const FLinearColor Tint(T.F(TEXT("life.smoke_grey"), 0.86f), T.F(TEXT("life.smoke_grey"), 0.86f), T.F(TEXT("life.smoke_grey"), 0.86f) * 1.02f);
	struct FQ { FVector P; float Size, Spin, A; int32 Frame; double D; };
	TArray<FQ> Q;
	Q.Reserve(Puffs.Num());
	for (const FPuff& F : Puffs)
	{
		const float t = F.Age / F.Life;
		const float A = Alpha * Sources[F.Src].Strength * FMath::SmoothStep(0.0f, 0.08f, t) * FMath::Pow(1.0f - t, 1.6f);
		if (A < 0.004f) { continue; }
		// the sheet's puffs fill about 0.62 of their frame
		const float R = F.Size * (0.5f + Grow * FMath::Sqrt(t));
		Q.Add(FQ{ F.P, 2.0f * R / 0.62f, F.Spin, A, F.Frame, FVector::DistSquared(F.P, Eye) });
	}
	Q.Sort([](const FQ& A, const FQ& B) { return A.D > B.D; });
	TArray<FVector> Pos; TArray<FVector> Nrm; TArray<FVector2D> Uv; TArray<FColor> Col; TArray<int32> Idx; TArray<FProcMeshTangent> Tan;
	Pos.Reserve(Q.Num() * 4); Nrm.Reserve(Q.Num() * 4); Uv.Reserve(Q.Num() * 4); Col.Reserve(Q.Num() * 4); Idx.Reserve(Q.Num() * 6);
	for (const FQ& Sp : Q)
	{
		const float Cs = FMath::Cos(Sp.Spin), Sn = FMath::Sin(Sp.Spin);
		const FVector R = (Right * Cs + Up * Sn) * (Sp.Size * 0.5f), U = (Up * Cs - Right * Sn) * (Sp.Size * 0.5f);
		const float U0 = (Sp.Frame % 2) * 0.5f, V0 = (Sp.Frame / 2 % 2) * 0.5f;
		const int32 B = Pos.Num();
		Pos.Append({ Sp.P - R + U, Sp.P + R + U, Sp.P - R - U, Sp.P + R - U });
		// lit from above like a cloud (as the steam)
		Nrm.Append({ FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector });
		Uv.Append({ FVector2D(U0, V0), FVector2D(U0 + 0.5f, V0), FVector2D(U0, V0 + 0.5f), FVector2D(U0 + 0.5f, V0 + 0.5f) });
		FLinearColor Cl = Tint; Cl.A = FMath::Clamp(Sp.A, 0.0f, 1.0f);
		const FColor C8 = Cl.ToFColor(false);
		Col.Append({ C8, C8, C8, C8 });
		Idx.Append({ B, B + 1, B + 3, B, B + 3, B + 2 });
	}
	SmokeMesh->CreateMeshSection(0, Pos, Idx, Nrm, Uv, Col, Tan, false);
	SmokeMesh->SetMaterial(0, SmokeMat);
}

// ------------------------------------------------------------------------------------------------------ gates

void AWbTownLife::Gates(float Dt)
{
	const FWbTune& T = FWbTune::Get();
	const bool bOn = T.F(TEXT("life.gates"), 1.0f) > 0.5f;
	if (!GateL && bOn && Game->Assets().HasArt(TEXT("rd_crossing_gate_l")) && Game->Assets().HasArt(TEXT("rd_crossing_gate_r")))
	{
		GateL = NewIsm(this, Game->Assets().Mesh(TEXT("rd_crossing_gate_l")));
		GateR = NewIsm(this, Game->Assets().Mesh(TEXT("rd_crossing_gate_r")));
		UE_LOG(LogWb, Display, TEXT("LogWb: town life: crossing gates on"));
	}
	if (!GateL || !GateR) { return; }
	if (!bOn || Crossings.Num() == 0)
	{
		if (GateL->GetInstanceCount() > 0) { GateL->ClearInstances(); GateR->ClearInstances(); }
		return;
	}
	// which crossings a train is near: read the trains ten times a second (wb::present, as AWbTrains draws them)
	TrainClock -= Dt;
	if (TrainClock <= 0.0f)
	{
		TrainClock = 0.1f;
		const float Near = T.F(TEXT("life.gate_near_tiles"), 3.5f), On = T.F(TEXT("life.gate_on_tiles"), 1.0f);
		TArray<bool> Want; Want.Init(false, Crossings.Num());
		for (const wbg::Train& Tr : Game->Core().trains(0.0f))
		{
			const int32 N = int32(Tr.vehicles.size());
			if (N == 0) { continue; }
			const wbg::Vehicle& Front = Tr.vehicles[0];
			const wbg::Vehicle& Back = Tr.vehicles[N - 1];
			FVector2D Dir = N > 1 ? FVector2D(Front.x - Back.x, Front.y - Back.y) : FVector2D(FMath::Cos(FMath::DegreesToRadians(Front.yaw_deg)), FMath::Sin(FMath::DegreesToRadians(Front.yaw_deg)));
			Dir.Normalize();
			for (int32 c = 0; c < Crossings.Num(); ++c)
			{
				if (Want[c]) { continue; }
				const FCrossing& Cr = Crossings[c];
				for (int32 i = 0; i < N && !Want[c]; ++i)
				{
					const wbg::Vehicle& Vh = Tr.vehicles[i];
					if (Vh.in_depot) { continue; }
					const FVector2D D = FVector2D(Vh.x, Vh.y) - Cr.C;
					const double Along = FVector2D::DotProduct(D, Cr.Axis), Across = FMath::Abs(FVector2D::CrossProduct(Cr.Axis, D));
					if (Across > 0.7 + 0.25 * FMath::Abs(Along)) { continue; }
					// on the crossing, or the front coming towards it
					if (FMath::Abs(Along) < On) { Want[c] = true; }
					else if (i == 0 && FMath::Abs(Along) < Near && Along * FVector2D::DotProduct(Dir, Cr.Axis) < 0.0) { Want[c] = true; }
				}
			}
		}
		const float Hold = T.F(TEXT("life.gate_hold_s"), 1.2f);
		for (int32 c = 0; c < Crossings.Num(); ++c)
		{
			FCrossing& Cr = Crossings[c];
			if (Want[c]) { Cr.bClosed = true; Cr.Hold = Hold; }
			else if (Cr.bClosed) { Cr.Hold -= 0.1f; if (Cr.Hold <= 0.0f) { Cr.bClosed = false; } }
		}
	}
	// each gate swings in a short eased motion; the four go a moment apart, as a keeper would push them (Pos runs on
	// past 1 by the stagger)
	const float Rate = 1.0f / FMath::Max(0.2f, T.F(TEXT("life.gate_swing_s"), 2.2f));
	constexpr float Lag = 0.12f, End = 1.0f + 3.0f * Lag;
	bool bAny = false;
	TArray<FTransform> L, R;
	L.Reserve(Crossings.Num() * 2); R.Reserve(Crossings.Num() * 2);
	for (FCrossing& Cr : Crossings)
	{
		const float Before = Cr.Pos;
		Cr.Pos = Cr.bClosed ? FMath::Min(End, Cr.Pos + Rate * Dt) : FMath::Max(0.0f, Cr.Pos - Rate * Dt);
		if (Cr.Pos != Before) { bAny = true; }
		for (int32 k = 0; k < 4; ++k)
		{
			FVector Hinge; float Yaw; bool bRight;
			GatePose(k, FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(Cr.Pos - Lag * k, 0.0f, 1.0f)), Hinge, Yaw, bRight);
			(bRight ? R : L).Add(FTransform(FRotator(0.0f, Yaw, 0.0f), Hinge) * Cr.X);
		}
	}
	bool bMoved = bAny;
	for (FCrossing& Cr : Crossings) { bMoved |= Cr.bMoved; Cr.bMoved = false; }
	if (GateL->GetInstanceCount() != L.Num() || GateR->GetInstanceCount() != R.Num())
	{
		GateL->ClearInstances(); GateR->ClearInstances();
		GateL->AddInstances(L, false, true, false); GateR->AddInstances(R, false, true, false);
	}
	else if (bMoved)
	{
		GateL->BatchUpdateInstancesTransforms(0, L, true, true, true);
		GateR->BatchUpdateInstancesTransforms(0, R, true, true, true);
	}
}

void AWbTownLife::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	if (!Game) { Game = UWbGame::Get(this); }
	if (!Rig) { for (TActorIterator<AWbCameraRig> It(GetWorld()); It; ++It) { Rig = *It; break; } }
	if (!Game || !Game->GetLand()) { return; }
	Dt = FMath::Clamp(Dt, 0.0f, 0.1f);
	Scan();
	Smoke(Dt);
	Gates(Dt);
}
