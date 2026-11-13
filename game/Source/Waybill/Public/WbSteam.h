// Steam and smoke: the exhaust of every engine near the camera, and chimney smoke for buildings.
//
// A small particle system of its own (docs/spikes/02-track.md says why it is not Niagara):
// puffs are simulated on the game thread and drawn as camera-facing quads in ONE mesh, sorted
// back to front every frame, so there is no sorting flicker; the material (M_WbSteam) shades
// each quad as a ball lit by the sun, and each puff is darkened by the puffs between it and the
// sun, which gives a plume its soft self-shadow.
#pragma once

#include "CoreMinimal.h"
#include "WbRailAssets.h"
#include "WbTrainRender.h"

class AActor;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;

class WAYBILL_API FWbSteam
{
public:
	void Init(AActor* InOwner);
	/** Gentle smoke from a building's chimney (anchors named chimney_*). Map metres. Returns a handle. */
	int32 AddChimney(const FVector& MapPos, float Strength = 1.0f);
	/** A train's whistle sounded: a short plume from its whistle anchor. */
	void Whistle(uint32 TrainId) { WhistleTrains.Add(TrainId, 1.3f); }

	/** Emits from the trains near the camera, moves every puff, and rebuilds the mesh. */
	void Update(const FWbTrainRender& TrainRender, double DeltaSeconds, const FVector& CameraUE, const FVector& CameraRightUE, const FVector& CameraUpUE, const FVector& SunDirUE, float SunLux);

	int32 NumPuffs() const { return Puffs.Num(); }
	double GetUpdateMs() const { return UpdateMs; }

private:
	struct FPuff
	{
		FVector Pos = FVector::ZeroVector;   // map metres
		FVector Vel = FVector::ZeroVector;
		float Age = 0, Life = 1;
		float Size0 = 0.3f, Size1 = 2.0f;
		float Rot = 0, Spin = 0;
		float Alpha = 1, Lift = 0, Drag = 1;
		float Grey = 1;                      // 1 white steam .. 0.5 sooty
		float Shadow = 1;                    // 1 lit .. 0 in the plume's own shade
		uint8 Cell = 0;
		uint16 Group = 0;                    // puffs of one source shadow each other
	};
	struct FEmitter     // per train
	{
		double LastBeat = 0.0;
		bool bHaveBeat = false;
		float IdleClock = 0, DrainClock = 0, ValveClock = 0, StartGlow = 0;
		float BlastLeft = 0, BlastClock = 0, BlastEffort = 0;   // the beat being exhausted right now
		double DrainUntilRolled = -1.0;
		bool bWasMoving = false;
		uint16 Group = 0;
	};
	struct FChimney { FVector Pos; float Strength; float Clock; uint16 Group; };

	FPuff& Spawn(uint16 Group, const FVector& Pos, const FVector& Vel, float Life, float Size0, float Size1, float Alpha, float Lift, float Drag, float Grey);
	void EmitTrain(const FWbTrainState& Train, const FWbRailFrame& Loco, FEmitter& E, float Dt);
	float Rand() { return Stream.FRand(); }
	float RandRange(float A, float B) { return Stream.FRandRange(A, B); }

	AActor* Owner = nullptr;
	TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	TArray<FPuff> Puffs;
	TMap<uint32, FEmitter> Emitters;
	TMap<uint32, float> WhistleTrains;
	TArray<FChimney> Chimneys;
	FRandomStream Stream { 1905 };
	uint16 NextGroup = 1;
	int32 Capacity = 0;
	FVector Wind = FVector(1.1, 0.5, 0.0);
	double UpdateMs = 0.0;

	// mesh buffers, reused
	TArray<FVector> Vtx;
	TArray<FVector> Nrm;
	TArray<FVector2D> Uv0, Uv1;
	TArray<FLinearColor> Col;
	TArray<int32> Order;
	TArray<float> Depth;
};
