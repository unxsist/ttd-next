#include "WbTrains.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbRail.h"

#include "Components/InstancedStaticMeshComponent.h"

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
}

void AWbTrains::Draw(float Alpha)
{
	for (TArray<FTransform>& X : Xf) { X.Reset(); }
	TMap<uint32, FVector> Prev = MoveTemp(Engines);
	Engines.Reset();
	const double Rail = AWbRail::RailTopUU();
	TSet<uint32> Seen;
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
