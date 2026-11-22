// The towns' small life (night of 2026-11-22, helper night-life): thin wisps of smoke from some of the chimneys, bent
// away by the one wind; level-crossing gates that swing across the road while a train passes. Things only looked at:
// nothing here reads more of the game than the map's houses and crossings and where the trains are, and nothing is
// written back. Tune keys life.smoke*, life.gates*.
//
// Smoke: camera-facing puffs from the steam's sprite sheet (MI_LookSteam, look_assets.py), tinted a soft grey-white,
// built every frame into one procedural mesh sorted back to front, as AWbLife draws the engines' steam. The chimney
// tops come from the town kit's sidecars (art/export/tiles/tw_*.json "chimneys", grouped into stacks, in the table in
// WbTownLife.cpp). Only chimneys round the view smoke; one coming into view starts with a whole plume (no pop).
// Gates: rd_crossing_gate_l / _r (art/blender/tiles/town.py), four a crossing at their hinges, instanced; the crossing
// itself is drawn by AWbWorld.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbTownLife.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class AWbCameraRig;
class UWbGame;

UCLASS()
class WAYBILL_API AWbTownLife : public AActor
{
	GENERATED_BODY()

public:
	AWbTownLife();
	/** The world's one AWbTownLife (spawned on first use). */
	static AWbTownLife* Get(UWorld* World);
	virtual void Tick(float Dt) override;

	/** For the track preview: the four gates of a crossing (its transform as AWbWorld draws rd_crossing), open. */
	static void AddGates(const FTransform& Crossing, TMap<FName, TArray<FTransform>>& Out);

private:
	struct FSource { FVector P = FVector::ZeroVector; float Rate = 1.0f; float Strength = 1.0f; int32 Seed = 0; bool bActive = false; float Debt = 0.0f; };
	struct FPuff { FVector P, V; float Age, Life, Size, Spin, SpinRate, Wob; int32 Frame; int32 Src; };
	struct FCrossing { FIntPoint Tile; FTransform X; FVector2D C, Axis; float Pos = 0.0f; bool bClosed = false; float Hold = 0.0f; bool bMoved = true; };

	void Scan();
	void Smoke(float Dt);
	void Gates(float Dt);
	void StepPuffs(TArray<FPuff>& List, float Dt, const FVector& Wind);
	void Spawn(int32 Src, float Age);

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TObjectPtr<AWbCameraRig> Rig;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SmokeMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SmokeMat;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> GateL;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> GateR;

	TArray<FSource> Sources;
	TArray<FPuff> Puffs;
	TArray<FCrossing> Crossings;
	uint64 Revision = 0;
	int32 MapW = -1, MapH = -1;
	bool bScanned = false;
	double Clock = 0.0;
	float TrainClock = 0.0f;
	FRandomStream Rng{ 1899 };
};
