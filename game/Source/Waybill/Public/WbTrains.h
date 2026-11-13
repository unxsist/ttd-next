// The simulation's trains on screen (spike 5): bodies placed every frame from interpolated poses.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbSimBridge.h"
#include "WbTrains.generated.h"

class UStaticMeshComponent;

/**
 * Reads FWbSimBridge::GetTrains() once a frame and moves one mesh component per vehicle body.
 * This is the minimum that shows the bridge working; it is where the rolling stock renderer
 * grows from:
 *  - GetPoses() is the frame's interpolated data for everything else (wheels, rods, smoke,
 *    sound, the follow camera). Bogie and axle transforms and wheel radii are already in it;
 *    wheel angle = RolledM / radius.
 *  - Asset parts (wheelset, bogie, coupling_rod, ...) and their pivots are in FWbAssets.
 *  - Many vehicles should become instanced components keyed by mesh; with two trains a
 *    component each is simpler and costs nothing.
 * With -debugtrack the centre lines are drawn as plain rails and a ballast strip, so that the
 * trains have something to stand on until the track kit is in.
 */
UCLASS()
class WAYBILL_API AWbTrains : public AActor
{
	GENERATED_BODY()

public:
	AWbTrains();
	static AWbTrains* Get(const UObject* WorldContext);

	void Init(FWbSimBridge* InSim);
	virtual void Tick(float DeltaTime) override;

	const TArray<FWbTrainPose>& GetPoses() const { return Poses; }
	/** Where a train's leading vehicle is, map metres. Index is the order in the simulation (0 first). */
	bool GetTrainPosition(int32 Index, FVector& OutPos, FVector* OutForward = nullptr) const;

	/** Map-space pose to an Unreal transform for an asset whose front is Blender -Y. */
	static FTransform ToTransform(const FWbPose& Pose);

private:
	void BuildDebugTrack();

	FWbSimBridge* Sim = nullptr;
	TArray<FWbTrainPose> Poses;
	UPROPERTY() TMap<uint64, TObjectPtr<UStaticMeshComponent>> Bodies;
	UPROPERTY() TArray<TObjectPtr<UActorComponent>> DebugTrack;
	TSet<FName> Missing;
	bool bDraw = true;
};
