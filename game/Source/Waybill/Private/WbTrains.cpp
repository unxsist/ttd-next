#include "WbTrains.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbLand.h"
#include "WbLife.h"
#include "WbRail.h"

#include "WbTune.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Misc/App.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

namespace
{
	// the notes of step 1a-assets: the bodies carry no wheels; wheelsets sit on their axles at their radius above the rail
	// top and turn by distance / radius; the engine has two coupling rods on its crank pins.
	enum EMesh { Engine, Wagon, Coach, WheelEngine, WheelSmall, WheelCoach, Rod, NumMeshes };
	const TCHAR* const Names[NumMeshes] = { TEXT("veh_tank_engine"), TEXT("veh_wagon_coal"), TEXT("veh_coach"), TEXT("veh_wheelset_engine"),
		TEXT("veh_wheelset_small"), TEXT("veh_wheelset_coach"), TEXT("veh_tank_rod") };
}

AWbTrains::AWbTrains()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWbTrains::Init(UWbGame* InGame)
{
	Game = InGame;
	for (int32 k = 0; k < NumMeshes; ++k)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Game->Assets().Mesh(Names[k]));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
		Kinds.Add(C);
	}
	Puffs = NewObject<UInstancedStaticMeshComponent>(this);
	Puffs->SetupAttachment(RootComponent);
	Puffs->SetStaticMesh(Game->Assets().Mesh(TEXT("fx_steam_puff")));
	Puffs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Puffs->SetCastShadow(true);
	Puffs->SetMobility(EComponentMobility::Movable);
	Puffs->NumCustomDataFloats = 1;
	Puffs->RegisterComponent();
	if (FWbTune::Get().F(TEXT("steam.niagara"), 1.0f) > 0.5f)
	{
		SteamSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Tiles/Fx/NS_Steam.NS_Steam"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: steam drawn with %s"), SteamSystem ? TEXT("Niagara (NS_Steam)") : TEXT("puffs"));
}

void AWbTrains::Steam(float Dt, const TMap<uint32, FTransform>& Chimneys, const TMap<uint32, float>& Speeds)
{
	// look-b: steam as sunlit puffs left behind in the world, trailing downwind, with soft shadows (WbLife.cpp)
	AWbLife* AirLife = AWbLife::Get(GetWorld());
	if (AirLife && AirLife->Steam(Dt, Chimneys, Speeds, [this](double X, double Y) { return Game->GetLand()->SurfaceLevel(X / Wb::TileUU, -Y / Wb::TileUU) * Wb::LevelUU; })) { return; }
	if (SteamSystem)
	{
		for (const TPair<uint32, FTransform>& C : Chimneys)
		{
			TObjectPtr<UNiagaraComponent>& Fx = SteamFx.FindOrAdd(C.Key);
			if (!Fx)
			{
				Fx = NewObject<UNiagaraComponent>(this);
				Fx->SetupAttachment(RootComponent);
				Fx->SetAsset(SteamSystem);
				Fx->RegisterComponent();
				Fx->Activate(true);
			}
			Fx->SetWorldLocation(C.Value.GetLocation());
		}
		for (auto It = SteamFx.CreateIterator(); It; ++It)
		{
			if (!Chimneys.Contains(It.Key())) { if (It.Value()) { It.Value()->DestroyComponent(); } It.RemoveCurrent(); }
		}
		return;
	}
	const FWbTune& T = FWbTune::Get();
	const float Rate0 = T.F(TEXT("steam.rate_idle"), 2.5f), Rate1 = T.F(TEXT("steam.rate_run"), 9.0f);
	const float Life = T.F(TEXT("steam.life"), 3.2f), Rise = T.F(TEXT("steam.rise_cm"), 320.0f), Size = T.F(TEXT("steam.size_cm"), 38.0f);
	const float Grow = T.F(TEXT("steam.grow"), 3.4f), Alpha = T.F(TEXT("steam.alpha"), 0.85f);
	const FLinearColor Wind = T.C(TEXT("steam.wind_cm"), FLinearColor(60.0f, 25.0f, 0.0f));
	// age, move, drop the spent ones
	for (int32 i = PuffList.Num() - 1; i >= 0; --i)
	{
		FWbPuff& F = PuffList[i];
		F.Age += Dt;
		if (F.Age >= F.Life) { PuffList.RemoveAtSwap(i, 1, EAllowShrinking::No); continue; }
		F.V *= FMath::Exp(-1.1f * Dt);
		F.P += (F.V + FVector(Wind.R, Wind.G, Wind.B) * FMath::Min(1.0f, F.Age)) * Dt;
	}
	// new puffs: a beat while running, a gentle simmer standing still
	for (const TPair<uint32, FTransform>& C : Chimneys)
	{
		const float Speed = Speeds.FindRef(C.Key);
		const float Rate = FMath::Lerp(Rate0, Rate1, FMath::Clamp(Speed / 1500.0f, 0.0f, 1.0f));
		float& Debt = EmitDebt.FindOrAdd(C.Key);
		Debt += Rate * Dt;
		while (Debt >= 1.0f && PuffList.Num() < 1200)
		{
			Debt -= 1.0f;
			FWbPuff F;
			F.P = C.Value.GetLocation() + FVector(Rng.FRandRange(-6.f, 6.f), Rng.FRandRange(-6.f, 6.f), 0.0f);
			F.V = FVector(Rng.FRandRange(-25.f, 25.f), Rng.FRandRange(-25.f, 25.f), Rise * Rng.FRandRange(0.8f, 1.15f));
			F.Life = Life * Rng.FRandRange(0.75f, 1.2f);
			F.Size = Size * Rng.FRandRange(0.8f, 1.2f);
			PuffList.Add(F);
		}
	}
	for (auto It = EmitDebt.CreateIterator(); It; ++It) { if (!Chimneys.Contains(It.Key())) { It.RemoveCurrent(); } }
	TArray<FTransform> X;
	X.Reserve(PuffList.Num());
	for (const FWbPuff& F : PuffList)
	{
		const float t = F.Age / F.Life;
		const float S = F.Size * (0.45f + Grow * FMath::Sqrt(t)) / 100.0f;
		X.Add(FTransform(FRotator(0.0f, F.Size * 7.0f, 0.0f), F.P, FVector(S)));
	}
	if (Puffs->GetInstanceCount() != X.Num()) { Puffs->ClearInstances(); if (X.Num()) { Puffs->AddInstances(X, false, true, false); } }
	else if (X.Num()) { Puffs->BatchUpdateInstancesTransforms(0, X, true, true, true); }
	for (int32 i = 0; i < PuffList.Num(); ++i)
	{
		const float t = PuffList[i].Age / PuffList[i].Life;
		const float A = Alpha * FMath::SmoothStep(0.0f, 0.08f, t) * FMath::Pow(1.0f - t, 1.6f);
		Puffs->SetCustomDataValue(i, 0, A, i == PuffList.Num() - 1);
	}
}

void AWbTrains::Draw(float Alpha)
{
	for (TArray<FTransform>& X : Xf) { X.Reset(); }
	TMap<uint32, FVector> Prev = MoveTemp(Engines);
	Engines.Reset();
	const double Rail = AWbRail::RailTopUU();
	TSet<uint32> Seen;
	TMap<uint32, FTransform> Chimneys;
	TMap<uint32, float> Speeds;
	const float Dt = FMath::Clamp(float(FApp::GetDeltaTime()), 0.0f, 0.1f);
	for (const wbg::Train& T : Game->Core().trains(Alpha))
	{
		Seen.Add(T.id);
		for (int32 i = 0; i < int32(T.vehicles.size()); ++i)
		{
			const wbg::Vehicle& V = T.vehicles[i];
			const FVector P = Wb::ToUE(V.x, V.y, V.z) + FVector(0, 0, Rail);
			const FTransform Body(FRotator(V.pitch_deg, Wb::YawFromMapDeg(V.yaw_deg), 0.0), P);
			const int32 K = V.kind == wbg::VehicleKind::TankEngine ? Engine : V.kind == wbg::VehicleKind::OpenWagon ? Wagon : Coach;
			Xf[K].Add(Body);
			if (i == 0)
			{
				// The distance run, from the engine's movement (a jump, the turn round at a dead end, is not run).
				Engines.Add(T.id, P);
				// the chimney top of veh_tank_engine: 2.72 m ahead of the middle, 3.94 m above the rail top
				Chimneys.Add(T.id, FTransform(FVector(272.0, 0.0, 392.0)) * Body);
				if (const FVector* Last = LastEngine.Find(T.id)) { Speeds.Add(T.id, Dt > 0.0f ? float((P - *Last).Size() / Dt) : 0.0f); }
				LastEngine.Add(T.id, P);
				if (const FVector* Was = Prev.Find(T.id))
				{
					const FVector D = P - *Was;
					if (D.Size() < 400.0) { Odometer.FindOrAdd(T.id) += FVector::DotProduct(D, Body.GetRotation().GetForwardVector()); }
				}
			}
			const double Run = Odometer.FindRef(T.id);
			auto Wheels = [&](int32 Mesh, double RadiusCm, std::initializer_list<double> Axles)
			{
				const double Turn = FMath::RadiansToDegrees(Run / RadiusCm);
				for (double Ax : Axles) { Xf[Mesh].Add(FTransform(FRotator(-Turn, 0.0, 0.0), FVector(Ax * 100.0, 0.0, RadiusCm)) * Body); }
			};
			if (K == Engine)
			{
				Wheels(WheelEngine, 65.0, { -1.55, 0.0, 1.55 });
				const double T0 = Run / 65.0, R = 28.0, Rr = 65.0;
				Xf[Rod].Add(FTransform(FRotator::ZeroRotator, FVector(R * FMath::Sin(HALF_PI + T0), -100.0, Rr + R * FMath::Cos(HALF_PI + T0))) * Body);
				Xf[Rod].Add(FTransform(FRotator(0.0, 180.0, 0.0), FVector(R * FMath::Sin(T0), 100.0, Rr + R * FMath::Cos(T0))) * Body);
			}
			else if (K == Wagon) { Wheels(WheelSmall, 46.0, { -1.9, 1.9 }); }
			else { Wheels(WheelCoach, 47.5, { -2.2, 2.2 }); }
		}
	}
	for (auto It = Odometer.CreateIterator(); It; ++It) { if (!Seen.Contains(It.Key())) { It.RemoveCurrent(); } }
	for (auto It = LastEngine.CreateIterator(); It; ++It) { if (!Seen.Contains(It.Key())) { It.RemoveCurrent(); } }
	Steam(Dt, Chimneys, Speeds);
	Drawn = 0;
	for (int32 k = 0; k < NumMeshes; ++k)
	{
		UInstancedStaticMeshComponent* C = Kinds[k];
		if (k <= Coach) { Drawn += Xf[k].Num(); }
		if (C->GetInstanceCount() == Xf[k].Num())
		{
			if (Xf[k].Num() > 0) { C->BatchUpdateInstancesTransforms(0, Xf[k], true, true, true); }
		}
		else
		{
			C->ClearInstances();
			if (Xf[k].Num() > 0) { C->AddInstances(Xf[k], false, true, false); }
		}
	}
}

bool AWbTrains::EnginePos(uint32 Id, FVector& Out) const
{
	if (const FVector* P = Engines.Find(Id)) { Out = *P; return true; }
	return false;
}
