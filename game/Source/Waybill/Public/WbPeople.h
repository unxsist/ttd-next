// People, carts and farm animals (day run 2026-11-22, helper life-2): for show only. Nothing here is game state and
// nothing is written back; it reads the map's roads, houses, squares, pastures, platforms and trains, and the crossing
// gates' state from AWbTownLife. Tune keys life.people*, life.carts*, life.farm*.
//
// How they move: every model is one static mesh (art/blender/tiles/life.py, lf_*), instanced per model; the material
// M_TileLife (art/unreal/life_assets.py) swings legs, arms, heads and wheels about their joints from per-instance
// custom data (0 the gait's phase, 1 how much it walks, 2 wheel angle or grazing, 3 fade). The game moves each instance
// along its way and advances the phase by the distance walked, so feet do not slide. No bones, no animation on the CPU.
//
// Where: people on the town streets' pavements, from house doors and back, milling on market squares and walking the
// platforms (more while a train stands there); carts and a rider keep to the right of the roads and wait at closed
// crossing gates; cows and sheep wander and graze on pastures. Nothing pops: everything is there from the start, fades
// with the zoom (life.*_full_tiles .. _off_tiles) and fades at doors and at a train's side.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbMotion.h"
#include "WbPeople.generated.h"

class UInstancedStaticMeshComponent;
class AWbCameraRig;
class UWbGame;

UCLASS()
class WAYBILL_API AWbPeople : public AActor
{
	GENERATED_BODY()

public:
	AWbPeople();
	/** The world's one AWbPeople (spawned on first use). */
	static AWbPeople* Get(UWorld* World);
	virtual void Tick(float Dt) override;

	/** For the scripted player and tests: how many of each are out (walkers, platform people, carts, animals). */
	FIntVector4 Counts() const;

private:
	enum class EKind : uint8 { Walker, Cart, Platform, Square, Animal, Field };
	enum class EMode : uint8 { Road, Wait, ToDoor, Inside, FromDoor, Walk, Idle, Hidden };
	struct FMover
	{
		EKind Kind = EKind::Walker;
		EMode Mode = EMode::Road;
		int32 Mesh = 0;
		float Scale = 1.0f, Speed = 130.0f, Stride = 145.0f, Lane = 3.0f;
		// on a road: the tile, the edges it came in by and leaves by, metres along the tile's way
		FIntPoint Tile = FIntPoint::ZeroValue;
		uint8 In = 0, Out = 1;
		float S = 0.0f;
		// a straight walk (to a door, across a square or a pasture, along a platform): from A to B, map tiles
		FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector;
		float T = 0.0f;          // seconds left in Idle or Inside
		int32 Home = -1;         // a square tile, a pasture, a platform lane
		FIntPoint Door = FIntPoint(-1, -1);   // the road tile a door walk returns to
		float Phase = 0.0f, Amt = 0.0f, Extra = 0.0f, Fade = 1.0f, FadeTo = 1.0f;
		FVector2D P = FVector2D::ZeroVector;  // map tiles
		float Z = 0.0f;          // Unreal units
		float Yaw = 0.0f;        // map degrees (counter-clockwise from east)
		bool bYawSet = false;
		bool bBoarder = false;   // a platform person who comes or goes with a standing train
		int32 Slot = 0;          // life-works: his number among those who wait on the lane (there while Slot < the lane's Want)
		uint32 Rng = 1;
	};
	struct FDoor { FVector2D Pos, Out; };
	struct FLane
	{
		FVector2D A, B; float Z = 0.0f; uint32 Station = 0; int32 Row = 0; FVector2D Side; bool bTrain = false;
		// life-works: the real passenger counts behind the people (FWbChain::PlatformPeople). Base wait there when the
		// game has no counts (as before); with counts Want of the lane's Pool wait: none at a station nobody uses, all of
		// them at a full one; they get on only while a train takes passengers on, and off while one sets them down
		int32 Base = 0, Pool = 0, Want = 0;
		bool bCounts = false, bBoard = false, bAlight = false;
	};
	struct FPasture { TArray<FIntPoint> Tiles; bool bCrop = false; };

	void Scan();
	void Populate(bool bPlatformsOnly);
	void StepRoad(FMover& M, float Dt);
	void StepStraight(FMover& M, float Dt, float Speed);
	void NextTile(FMover& M);
	void StepPlatform(FMover& M, float Dt);
	void StepWander(FMover& M, float Dt);
	void Trains();
	void LaneCounts(FLane& L) const;
	bool RoadAt(int32 X, int32 Y) const;
	uint8 LinksAt(int32 X, int32 Y) const;
	FVector2D RoadPoint(const FMover& M, float S, FVector2D& Dir, float& Len) const;
	float RoadZ(const FVector2D& P) const;
	void Draw();
	static float Rand(uint32& S);

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TObjectPtr<AWbCameraRig> Rig;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Ism;
	TArray<FWbMotion> Motion;     // fix-2a: each component's last frame, for the motion vectors
	TArray<FName> MeshNames;
	TArray<FMover> Movers;
	TArray<uint8> Road;               // per tile: links (bits 0..3), 16 town street, 32 crossing, 64 road
	TMap<FIntPoint, TArray<FDoor>> Doors;    // by the road tile in front of them
	TArray<FIntPoint> Squares;
	TArray<FPasture> Pastures;
	TArray<FLane> Lanes;
	uint64 Revision = 0;
	int32 MapW = -1, MapH = -1;
	bool bScanned = false, bMeshes = false;
	bool bPassengerGame = false;      // life-works: this game counts passengers (a station with a passenger cap was seen)
	bool bCarsAge = false;     // step 4a: the third age: cars and a bus on the towns' streets
	FString Settings;
	float TrainClock = 0.0f;
	double Clock = 0.0;
	TArray<int32> InstCount;
};
