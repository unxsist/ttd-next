// The trains as drawn: every frame each vehicle is posed where wb::present puts it on the rounded line, between two
// ticks (alpha), as instanced meshes (one per vehicle kind), with turning wheelsets and the engine's coupling rods.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbTrains.generated.h"

class UInstancedStaticMeshComponent;
class UWbGame;

UCLASS()
class WAYBILL_API AWbTrains : public AActor
{
	GENERATED_BODY()

public:
	AWbTrains();
	void Init(UWbGame* InGame);
	void Draw(float Alpha);
	/** Where a train's engine is now (Unreal units), for the camera and scripts. False when there is no such train. */
	bool EnginePos(uint32 Id, FVector& Out) const;
	int32 NumVehicles() const { return Drawn; }

private:
	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Kinds;
	TArray<FTransform> Xf[7];
	TMap<uint32, double> Odometer;     // cm run by each train (turns its wheels)
	TMap<uint32, FVector> Engines;
	int32 Drawn = 0;
};
