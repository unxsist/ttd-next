// The maglev line of 2050: presentation only. The simulation knows nothing of it yet.
//
// A map of the year 2050 brings a route file (content/maps/<map>_guideway.txt): a polyline of
// control points and the station's place. From it this builds
//   - the line: the polyline with every corner rounded to an arc, eased into its curves, and a
//     level that keeps the running surface a set height over the land (9 m by default);
//   - the guideway: a beam for every 16 m of it, bent to the line where the beam's material can
//     be bent (the railway's bend, per instance) and laid as a chord where it cannot, a pylon
//     under every joint standing on the ground, and the station on its straight;
//   - the train: three to five cars that run the line on a timetable of their own. A trip enters
//     at one end of the line at speed, slows for the curves, stops at the station, and leaves at
//     the other end; the next trip comes back the other way. Where the train is depends only on
//     the clock, so a film shot can name its moment (mt=, WbDirector.h).
//
// Everything is made from stand-in boxes until the art of the 2050 proof kit is imported
// (docs/art/asset-contract.md, "The 2050 proof kit"); each piece switches to its mesh by id.
#pragma once

#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** Where a car is this frame. Map metres (x east, y north, z up), on the running surface under the car's middle. */
struct FWbMaglevCar
{
	FVector Position = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;   // unit, the way its nose points
	FVector Up = FVector::UpVector;
	FName Mesh;
	bool bTurned = false;                       // the lead car's mesh serving as the rear
};

class WAYBILL_API FWbMaglev
{
public:
	/** Reads the route. False (and nothing is built) when the file is missing or has fewer than two points. */
	bool Load(const FString& RouteFile, TFunctionRef<double(double, double)> Ground, double MapSizeM);
	/** Guideway, pylons, station and the train's components. */
	void Build(AActor* Owner, TFunctionRef<double(double, double)> Ground);
	/** Moves the timetable on and places the train. */
	void Tick(double DeltaSeconds);

	bool IsBuilt() const { return bBuilt; }
	/** Seconds since the train left the station on its outward trip (negative: before that; the timetable repeats). */
	double GetTime() const { return CycleTime - DepartOut; }
	void SetTime(double MaglevSeconds);
	int32 NumCars() const { return Cars.Num(); }
	bool GetCar(int32 Index, FWbMaglevCar& Out) const;
	double GetSpeed() const { return Speed; }       // metres per second, this frame
	double GetLength() const { return Length; }     // of the line, metres
	/** The running surface at a distance along the line (clamped to the line; beyond its ends the line runs on straight). */
	void At(double S, FVector& OutPos, FVector& OutTan) const;
	double StationS() const { return StationAt; }
	/** A line for the log: the timetable and where the train is at a few moments. */
	FString Describe() const;

private:
	struct FTrip
	{
		TArray<float> Time;        // seconds into the trip at which the train's middle is at sample i (by distance along the trip)
		TArray<float> Vel;
		double Arrive = 0.0, Depart = 0.0, Duration = 0.0;
		int32 StopAt = 0;
	};
	void Profile(bool bReverse, FTrip& Out) const;
	double TripDistance(const FTrip& Trip, double Seconds) const;
	void Place();
	UInstancedStaticMeshComponent* Instances(AActor* Owner, FName Id, UStaticMesh* StandIn, bool bMovable, int32& OutStandIn);

	// the line, one sample a metre
	TArray<FVector> Pos;
	TArray<FVector> Tan;
	TArray<float> Curv;            // in plan, 1/m, + = left
	double Length = 0.0;
	double StationAt = -1.0;       // metres along the line; < 0 = no station
	double StationBearing = 0.0;
	FVector StationPos = FVector::ZeroVector;
	bool bHaveStation = false;
	double RunHeight = 9.0;

	// the timetable
	FTrip Out, Back;
	double Period = 1.0, DepartOut = 0.0;
	double CycleTime = 0.0;
	double Speed = 0.0;
	double TrainS = 0.0;           // the middle of the train, metres along the line
	bool bOutward = true;

	// the train
	struct FCarDef { FName Mesh; double Offset = 0.0; double Length = 25.0; bool bTurned = false; int32 Batch = 0; };
	struct FBatch { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; TArray<FTransform> Now, Before; bool bStandIn = false; FVector StandInScale = FVector::OneVector; double StandInLift = 0.0; };
	TArray<FCarDef> CarDefs;
	TArray<FWbMaglevCar> Cars;
	TArray<FBatch> Batches;
	double TrainLength = 100.0;
	bool bBuilt = false;
	bool bFirstPlace = true;
};
