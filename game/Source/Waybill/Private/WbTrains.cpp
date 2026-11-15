#include "WbTrains.h"
#include "WbProfile.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbWeather.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"

AWbTrains::AWbTrains()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AWbTrains* AWbTrains::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbTrains> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

FTransform AWbTrains::ToTransform(const FWbPose& Pose)
{
	// Map (x east, y north) to Unreal (x, -y): directions flip their y too. The asset's front
	// (Blender -Y) is Unreal +Y after import, so +Y lies along the pose's forward.
	const FVector Forward(Pose.Forward.X, -Pose.Forward.Y, Pose.Forward.Z);
	const FVector Up(Pose.Up.X, -Pose.Up.Y, Pose.Up.Z);
	return FTransform(FRotationMatrix::MakeFromYZ(Forward, Up).ToQuat(), Wb::ToUE(Pose.Pos));
}

void AWbTrains::Init(FWbSimBridge* InSim)
{
	Sim = InSim;
	const TCHAR* Cmd = FCommandLine::Get();
	bDraw = !FParse::Param(Cmd, TEXT("notrains"));
	if (Sim && Sim->IsLoaded() && FParse::Param(Cmd, TEXT("debugtrack")))
	{
		BuildDebugTrack();
	}
}

void AWbTrains::BuildDebugTrack()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Marker.M_Marker"));
	if (!Cube)
	{
		return;
	}
	TArray<FWbTrackLine> Lines;
	TArray<FWbTrackStructure> Structures;
	Sim->GetTrack(Lines, Structures);
	UInstancedStaticMeshComponent* Rails = NewObject<UInstancedStaticMeshComponent>(this);
	Rails->SetStaticMesh(Cube);
	if (Material) { Rails->SetMaterial(0, Material); }
	Rails->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rails->SetNumCustomDataFloats(3);
	Rails->SetupAttachment(GetRootComponent());
	Rails->RegisterComponent();
	int32 Count = 0;
	for (const FWbTrackLine& Line : Lines)
	{
		for (int32 i = 0; i + 1 < Line.Samples.Num(); ++i)
		{
			const FWbTrackSample& A = Line.Samples[i];
			const FWbTrackSample& B = Line.Samples[i + 1];
			if (A.Layer == 2)
			{
				continue;   // in the tunnel
			}
			const FVector Mid = (A.Pos + B.Pos) * 0.5;
			const FVector Dir = (B.Pos - A.Pos);
			const double Len = Dir.Size();
			if (Len < 1e-3)
			{
				continue;
			}
			FWbPose Pose;
			Pose.Forward = Dir / Len;
			Pose.Up = FVector(0, 0, 1);
			for (int32 Part = 0; Part < 3; ++Part)
			{
				// 0 ballast strip, 1 and 2 the rails.
				const FVector Right = FVector::CrossProduct(Pose.Forward, Pose.Up);
				const double Side = Part == 0 ? 0.0 : (Part == 1 ? -0.7175 : 0.7175);
				Pose.Pos = Mid + Right * Side + FVector(0, 0, Part == 0 ? 0.10 : 0.37);
				FTransform T = ToTransform(Pose);
				T.SetScale3D(Part == 0 ? FVector(3.0, Len + 0.02, 0.24) : FVector(0.07, Len + 0.02, 0.16));
				const int32 Index = Rails->AddInstance(T, true);
				const float Data[3] = { Part == 0 ? 0.25f : 1.0f, Part == 0 ? 0.75f : 0.35f, 0.0f };
				Rails->SetCustomData(Index, MakeArrayView(Data, 3), false);
				++Count;
			}
		}
	}
	Rails->MarkRenderStateDirty();
	DebugTrack.Add(Rails);
	UE_LOG(LogWb, Display, TEXT("LogWb: debug track: %d lines, %d pieces, %d bridges and tunnels"), Lines.Num(), Count, Structures.Num());
}

bool AWbTrains::GetTrainPosition(int32 Index, FVector& OutPos, FVector* OutForward) const
{
	if (!Poses.IsValidIndex(Index) || Poses[Index].Vehicles.Num() == 0)
	{
		return false;
	}
	OutPos = Poses[Index].Vehicles[0].Body.Pos;
	if (OutForward)
	{
		*OutForward = Poses[Index].Vehicles[0].Body.Forward;
	}
	return true;
}

void AWbTrains::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(TrainsActor);
	if (!Sim || !Sim->IsLoaded())
	{
		return;
	}
	Sim->GetTrains(Poses);
	if (!bDraw)
	{
		return;
	}
	FWbAssets& Assets = FWbAssets::Get();
	TSet<uint64> Seen;
	for (const FWbTrainPose& Train : Poses)
	{
		for (int32 i = 0; i < Train.Vehicles.Num(); ++i)
		{
			const FWbVehiclePose& Vehicle = Train.Vehicles[i];
			const uint64 Key = (uint64(Train.Id) << 16) | uint64(i);
			Seen.Add(Key);
			TObjectPtr<UStaticMeshComponent>& Body = Bodies.FindOrAdd(Key);
			if (!Body)
			{
				UStaticMesh* Mesh = Assets.LoadMesh(Vehicle.Asset);
				if (!Mesh)
				{
					if (!Missing.Contains(Vehicle.Asset))
					{
						Missing.Add(Vehicle.Asset);
						UE_LOG(LogWb, Display, TEXT("LogWb: vehicle without an asset yet: %s"), *Vehicle.Asset.ToString());
					}
					continue;
				}
				// One instance of an instanced mesh, so the body carries its own weathering numbers. The hook for the
				// simulation: pass the distance run since the last cleaning and the years since the last repaint
				// to WbWeather::ForVehicle and write the result again when they change.
				UInstancedStaticMeshComponent* Instanced = NewObject<UInstancedStaticMeshComponent>(this);
				Body = Instanced;
				Body->SetMobility(EComponentMobility::Movable);
				Body->SetStaticMesh(Mesh);
				Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Instanced->SetNumCustomDataFloats(WbWeather::NumFloats);
				Body->SetupAttachment(GetRootComponent());
				Body->RegisterComponent();
				const int32 Index = Instanced->AddInstance(FTransform::Identity);
				if (const FWbAssetInfo* Info = Assets.Find(Vehicle.Asset))
				{
					float Data[WbWeather::NumFloats];
					WbWeather::Fill(Data, 0.5f, 1.0f, WbWeather::ForVehicle(*Info, uint32(Key * 2654435761ull)));
					Instanced->SetCustomData(Index, MakeArrayView(Data, WbWeather::NumFloats), true);
				}
			}
			Body->SetWorldTransform(ToTransform(Vehicle.Body));
		}
	}
	// Trains that left the map.
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			if (It.Value()) { It.Value()->DestroyComponent(); }
			It.RemoveCurrent();
		}
	}
}
