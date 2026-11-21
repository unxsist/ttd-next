#include "WbTrains.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbGame.h"
#include "WbRail.h"

#include "Components/InstancedStaticMeshComponent.h"

AWbTrains::AWbTrains()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AWbTrains::Init(UWbGame* InGame)
{
	Game = InGame;
	static const TCHAR* Names[3] = { TEXT("veh_tank_engine"), TEXT("veh_open_wagon"), TEXT("veh_coach") };
	for (int32 k = 0; k < 3; ++k)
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
	Engines.Reset();
	const double Rail = AWbRail::RailTopUU();
	for (const wbg::Train& T : Game->Core().trains(Alpha))
	{
		for (int32 i = 0; i < int32(T.vehicles.size()); ++i)
		{
			const wbg::Vehicle& V = T.vehicles[i];
			const FVector P = Wb::ToUE(V.x, V.y, V.z) + FVector(0, 0, Rail);
			Xf[FMath::Clamp(int32(V.kind), 0, 2)].Add(FTransform(FRotator(V.pitch_deg, Wb::YawFromMapDeg(V.yaw_deg), 0.0), P));
			if (i == 0) { Engines.Add(T.id, P); }
		}
	}
	Drawn = 0;
	for (int32 k = 0; k < 3; ++k)
	{
		UInstancedStaticMeshComponent* C = Kinds[k];
		Drawn += Xf[k].Num();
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
