// Ambient traffic: the cars, vans, lorries and buses of the era, driving the towns' roads on their own.
//
// Presentation only, on the game clock in fixed steps like the life system (it pauses, runs fast and is
// repeatable with the game): nothing here is game state. Each town has as many vehicles about as its size and
// the decade give (in 1905 a motor car is a rare sight; horses and carts are the life system's), some on the move
// and some parked at the kerb. A vehicle keeps left on the road net (FWbRoadNet), follows the one ahead at a safe
// gap, waits to enter a junction another is crossing, and stops at a level crossing while a train is near.
//
// Until the road vehicles' art exists (docs/art/asset-contract.md, "Road vehicles"), each kind is drawn as a plain
// box of its true size and colour: a stand-in, never for a film.
#pragma once

#include "CoreMinimal.h"
#include "WbRoads.h"

#include "wb/api.h"

class AActor;
class AWbTerrain;
class FWbTrainRender;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
struct FWbMapData;

class WAYBILL_API FWbTraffic
{
public:
	struct FStats { int32 Moving = 0, Parked = 0, Waiting = 0, Towns = 0; int32 Year = 0; double StepMs = 0.0, DrawMs = 0.0; };

	void Init(AActor* InOwner);
	/** The road network again (a new map, track laid over a road). The vehicles are placed anew. */
	void Rebuild(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack);
	/** Track was laid or lifted: the crossings again, the vehicles where they are. */
	void OnTrackChanged(TFunctionRef<bool(int32 X, int32 Y)> HasTrack) { Net.MarkCrossings(HasTrack); }
	/** Every frame. GameSeconds is the game's clock; Bodies are the trains' vehicles (rail space, as FWbTrainRender's). */
	void Update(const wb::Snapshot& Snapshot, const FWbTrainRender& Trains, double GameSeconds, const AWbTerrain* Terrain);

	const FWbRoadNet& GetNet() const { return Net; }
	const FStats& GetStats() const { return Stats; }

private:
	struct FKind
	{
		FName Asset;                  // the art's id (docs/art/asset-contract.md, "Road vehicles")
		double Length = 4.0, Width = 1.7, Height = 1.5;
		int32 From = 1900, To = 2100; // the years it is about
		float Weight = 1.0f;          // how common it is among the vehicles of its years
		double MaxSpeed = 13.0;       // metres a second
		bool bBox = false;            // bus, lorry or van: the stand-in's cab is as long as its body
		FLinearColor Colour = FLinearColor::Gray;
	};
	struct FCar
	{
		int32 Kind = 0;
		int32 Town = -1;
		int32 Tile = INDEX_NONE;      // road tile index
		int32 In = 0, Out = 0;        // the edges it entered by and leaves by
		double S = 0.0;               // metres along the way through the tile
		double Speed = 0.0;
		uint32 Rng = 1;
		bool bParked = false;
		bool bWaiting = false;
		FVector2D Pos = FVector2D::ZeroVector, Dir = FVector2D(1, 0), WasPos = FVector2D::ZeroVector, WasDir = FVector2D(1, 0);
	};
	struct FTown { FVector2D Centre = FVector2D::ZeroVector; double Radius = 100.0; int32 Moving = 0, Parked = 0; TArray<int32> Tiles, Kerbs; };

	void BuildKinds();
	void Populate(const wb::Snapshot& Snapshot);
	bool Place(FCar& Car, bool bParked);
	int32 ChooseOut(FCar& Car, int32 Tile, int32 In) const;
	void Step(double Dt);
	void Draw(double Alpha, const AWbTerrain* Terrain);
	bool CrossingClosed(int32 Tile) const;

	AActor* Owner = nullptr;
	FWbRoadNet Net;
	TArray<FKind> Kinds;
	TArray<FCar> Cars;
	TArray<FTown> Towns;
	TArray<TArray<int32>> OnTile;             // per road tile: the cars on it this step
	TArray<FVector> TrainPoints;              // map metres: the trains' vehicles this step (crossings)
	TArray<FVector2D> TrainHeads;             // per point: its heading on the ground
	TArray<float> TrainSpeeds;
	int32 Year = 0;
	uint32 PopulatedFor = 0;                  // the year and the towns' sizes the counts were made for
	double Clock = 0.0;
	int64 StepsDone = 0;
	bool bBuilt = false;
	// Drawing: stand-in boxes, two per vehicle (body and cab), one component for each kind's colour.
	struct FDrawn { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; TArray<FTransform> Xf; int32 Shown = 0; };
	TArray<FDrawn> Drawn;                     // per kind
	FStats Stats;
};
