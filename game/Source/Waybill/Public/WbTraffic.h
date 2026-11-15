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
	/**
	 * rail (chunks): the simulation's roads changed (a town's new street, a street paved): the network again, and the
	 * vehicles where they are; one on a road that is gone, or that no longer leads the way it was going, is taken off.
	 */
	void OnRoadsChanged(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack);
	/** Track was laid or lifted: the crossings again, the vehicles where they are. */
	void OnTrackChanged(TFunctionRef<bool(int32 X, int32 Y)> HasTrack) { Net.MarkCrossings(HasTrack); }
	/** Every frame. GameSeconds is the game's clock; Bodies are the trains' vehicles (rail space, as FWbTrainRender's). */
	void Update(const wb::Snapshot& Snapshot, const FWbTrainRender& Trains, double GameSeconds, const AWbTerrain* Terrain);

	const FWbRoadNet& GetNet() const { return Net; }

	// >>> modes (engine C, night 3): the player's road vehicles (docs/core/api.md 20.3), drawn as the traffic is, in the
	// company's colour. The core's pose places them; the raw placement (road_place) puts the middle on exactly the lane the
	// ambient cars use here (the kit's lane, narrowed streets and all), and the whole vehicle is moved by that difference.
	struct FFleetPlace { int32 X = 0, Y = 0, Entry = 0, Exit = 0; double Along = 0.0; bool bValid = false; double DeckM = -1.0; };   // Along 0..1; DeckM: on a bridge, the road's height
	struct FFleetCar
	{
		uint32 Id = 0;
		FName Asset;                                  // the body's art id (VehicleType::asset)
		FVector Pos = FVector::ZeroVector;            // the core's pose: mid-length on the ground at the lane centre, map metres
		FVector Forward = FVector(0, 1, 0), Up = FVector(0, 0, 1);
		bool bTrailer = false;
		FVector TrailerPos = FVector::ZeroVector, TrailerForward = FVector(0, 1, 0);   // the trailer's own origin and heading
		FFleetPlace Middle;                           // where its middle is, on the tile grid
		double Rolled = 0.0;
		float Steer = 0.0f;
		FLinearColor Livery = FLinearColor(0.5f, 0.05f, 0.04f);
		int32 Company = 0;
		bool bVisible = true;
		FName Load, LoadLong;                         // what it carries (art 13's short and full loads), none when empty
		uint8 State = 4;                              // wb::RoadState: its brake lights and indicators follow it
	};
	/** A lamp of the player's vehicles this frame (brake lights, indicators), map metres: drawn by the modes (FWbModes). */
	struct FFleetLamp { FVector Pos; FLinearColor Colour; float Strength = 8.0f; float Size = 0.5f; };
	const TArray<FFleetLamp>& GetFleetLamps() const { return FleetLamps; }
	/** Every frame, before Update: the player's vehicles placed for the frame. */
	void SetFleet(TArray<FFleetCar>&& InFleet) { Fleet = MoveTemp(InFleet); }
	int32 NumFleet() const { return Fleet.Num(); }
	// <<< modes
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
		// The art, once imported (its sidecar's numbers replace the ones above).
		bool bArt = false;
		double Ahead = 2.0, Behind = 2.0; // how far it reaches before and behind its middle (a trailer behind)
		FName PaintSlot;                  // the slot tinted per vehicle (sidecar paint_slot)
		TArray<FLinearColor> Palette;     // the colours its kind is painted in, in its years
		struct FWheel { FName Mesh; FVector At = FVector::ZeroVector; double Radius = 0.4; bool bSteer = false, bLeft = false; };
		TArray<FWheel> Wheels;
		TArray<FWheel> Cargo;             // modes (engine C): the load as parts of kind cargo (sidecar), shown when it carries something
		double Wheelbase = 2.5;
		// An articulated lorry's trailer: its asset, the tractor's hitch and the trailer's kingpin (asset metres).
		FName Trailer;
		FVector Hitch = FVector::ZeroVector, Kingpin = FVector::ZeroVector;
		TArray<FWheel> TrailerWheels;
		FName TrailerPaintSlot;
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
		float Waited = 0.0f;          // seconds held at a junction: after a while it goes on, carefully (no two junctions wait on each other)
		FVector2D Pos = FVector2D::ZeroVector, Dir = FVector2D(1, 0), WasPos = FVector2D::ZeroVector, WasDir = FVector2D(1, 0);
		uint8 Paint = 0;              // index into its kind's palette
		double Rolled = 0.0, WasRolled = 0.0;   // metres run (its wheels turn by it)
		float Steer = 0.0f;           // radians, the front wheels' turn
		TArray<FVector2D> Trail;      // where it has been, every half metre, newest first (a trailer follows it)
	};
	struct FTown { FVector2D Centre = FVector2D::ZeroVector; double Radius = 100.0; int32 Moving = 0, Parked = 0; TArray<int32> Tiles, Kerbs; };

	void BuildKinds();
	void FindTownTiles(FTown& Town) const;   // rail (chunks): the road tiles in a town's reach, and its kerbs
	TArray<FVector2D> TownCentres;            // every town's middle: a road tile is the nearest town's (within its reach)
	// The core's busy-ness of every map tile (vehicles an hour both ways), the map and year it is for, and the motor share.
	TArray<uint16> BusyMap;
	int32 BusyW = 0;
	const void* BusySeen = nullptr;
	bool bBusyDirty = true;      // the roads changed: how busy they are is worked out again (not on every new map snapshot: it walks every tile)
	int32 BusyMonth = -1;
	int32 BusyYear = 0;
	int32 MotorShare = 1000;
	int32 BusyOf(int32 NetTile) const
	{
		if (!Net.Tiles().IsValidIndex(NetTile) || BusyW <= 0) { return 0; }
		const int32 I = Net.Tiles()[NetTile].Y * BusyW + Net.Tiles()[NetTile].X;
		return BusyMap.IsValidIndex(I) ? int32(BusyMap[I]) : 0;
	}
	void Populate(const wb::Snapshot& Snapshot);
	// rail (the decades): cars parked nose-in on the towns' parking courts (the core's yards), apart from the street traffic.
	void BuildCourts(const wb::Map& Map);
	TArray<FCar> CourtCars;
	const void* CourtsSeen = nullptr;
	int32 CourtsYear = 0, CourtsLogged = 0;
	double CourtsAt = 0.0;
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
	struct FDrawn { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; TArray<FTransform> Xf; TArray<float> Custom; int32 Shown = 0; bool bStatic = false; };
	// rail (the decades): parked cars (at the kerb and in the courts) stand still: their instances are written again only
	// for a few frames after the set changes (new cars, a new court), not every frame with the moving ones.
	int32 StaticDirtyFrames = 3;
	TArray<FDrawn> Drawn;                     // per kind
	// The art: a component per mesh and paint (a body's paint slot tinted), wheels per mesh.
	TMap<FString, FDrawn> ArtDrawn;
	FDrawn& ArtBatch(FName Mesh, FName PaintSlot, int32 Paint, const FLinearColor& Colour, bool bStatic = false);
	TArray<FFleetCar> Fleet;                  // modes (engine C)
	TArray<FFleetLamp> FleetLamps;
	double LampClock = 0.0;
	void DrawFleet(const AWbTerrain* Terrain);   // modes (engine C)
	FStats Stats;
};
