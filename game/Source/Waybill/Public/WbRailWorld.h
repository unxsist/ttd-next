// The railway: owns the simulation the trains run in and everything drawn from it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbCamera.h"
#include "WbLineside.h"
#include "WbRailSim.h"
#include "WbRailTrack.h"
#include "WbRailTicker.h"
#include "WbSteam.h"
#include "WbTrainRender.h"
#include "WbRailWorld.generated.h"

struct FWbMapData;

/** Where a vehicle is right now. Map metres (x east, y north, z up), at rail top under the middle of the vehicle. */
struct FWbRailVehicleInfo
{
	bool bValid = false;
	FVector Position = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;   // unit, the way its front faces
	FVector Up = FVector::UpVector;
	double Speed = 0.0;                         // metres per second
	int32 NumVehicles = 0;                      // in its train
};

/** Somewhere along the line worth a shot. Map metres; Bearing is the compass direction of the track there. */
struct FWbRailPoiInfo
{
	FName Kind;       // station, junction, viaduct, tunnel_west, tunnel_east, curve_tight, curve_generous, gradient, siding_end
	FVector Position = FVector::ZeroVector;
	double Bearing = 0.0;
};

/**
 * One per world, spawned by the game mode.
 *
 *   CreateWorld()    before the land is built: makes the simulation. With -rail=test (the default
 *                    until content/maps/hollowbrook.wbmap is loaded by the game) it builds the rail
 *                    test layout and returns its land for the terrain to draw; -rail=stress builds
 *                    the scale spike's field of trains; -rail=off does nothing.
 *   BuildRailway()   after the land: track, structures, lineside, trains, steam; starts the clock.
 *
 * Command line: -rail=test|stress|off  -railtrains=<n>  -railwarp=<seconds>  -railshot=<name>
 *               -railspeed=<x>  -railgoods (the goods train runs too)
 *
 * For the camera and the director:
 *   GetVehicle()             where vehicle N of a train is, this frame (follow camera, cab ride)
 *   GetHeroTrain()           the express
 *   GetPointsOfInterest()    places for the shot list
 * For the village: AddChimneySmoke() at a building's chimney_* anchor.
 */
UCLASS()
class WAYBILL_API AWbRailWorld : public AActor
{
	GENERATED_BODY()

public:
	AWbRailWorld();
	virtual ~AWbRailWorld() override;
	static AWbRailWorld* Get(const UObject* WorldContext);

	TSharedPtr<FWbMapData> CreateWorld();
	void BuildRailway();

	bool GetVehicle(uint32 TrainId, int32 VehicleIndex, FWbRailVehicleInfo& Out) const;
	uint32 GetHeroTrain() const;
	TArray<FWbRailPoiInfo> GetPointsOfInterest() const;
	int32 AddChimneySmoke(const FVector& MapPos, float Strength = 1.0f) { return Steam.AddChimney(MapPos, Strength); }
	/** Seconds of game time the railway has run. */
	double GetSimSeconds() const { return SimSeconds; }

	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	TSharedRef<FWbMapData> MakeLand(const wb::Map& Map) const;
	TSharedRef<FWbMapData> MakeFlatLand(int32 Level) const;
	void RebuildFromMap(const wb::Snapshot& Snapshot);
	void BuildPortalCovers();
	bool EvaluateShot(double Time, FWbCamPose& Out);
	void WriteReport() const;

	TUniquePtr<FWbRailSim> Sim;
	FWbRailTicker SimThread;
	wb::present::TrackGeometry Geometry;
	FWbRailTrack Track;
	FWbLineside Lineside;
	FWbTrainRender Trains;
	FWbSteam Steam;

	TArray<TWeakObjectPtr<class UStaticMeshComponent>> PortalCovers;

	FString Mode;
	FString ShotName;
	double SimSeconds = 0.0;
	double ShotSeconds = 0.0;
	double Speed = 1.0;
	int64 WarpTicks = 0;
	uint32 BuiltTrackRevision = 0xFFFFFFFFu;
	bool bBuilt = false;
	bool bHoldForCapture = false;
	bool bWaitForSim = false;
	bool bTickOrderSet = false;
	FVector SmoothLook = FVector::ZeroVector;
	bool bHaveSmoothLook = false;

	// running averages for the report
	double LogClock = 0.0;
	int32 Frames = 0;
	double SumPose = 0.0, SumPush = 0.0, SumSteam = 0.0, SumTick = 0.0, WorstTick = 0.0;
};
