// Ambient traffic: the cars, vans, lorries and buses of the era, driving the towns' roads on their own.
//
// Presentation only, on the game clock in fixed steps like the life system (it pauses, runs fast and is
// repeatable with the game): nothing here is game state. Each town has as many vehicles about as its size and
// the decade give (in 1905 a motor car is a rare sight; horses and carts are the life system's), some on the move
// and some parked at the kerb.
//
// roads-engine (quality pass): how they drive. Each vehicle plans a few lane steps ahead and drives them with weight:
// it pulls away and brakes smoothly (an intelligent-driver law with a jerk limit), slows for the bends ahead by its own
// lateral grip, follows the tail ahead along the lanes (never closer than 2 m, never into each other), and enters a
// junction or a level crossing only when it is granted the box: no crossing movement inside, room beyond, first come
// first served. Its front axle runs on the lane; the rear axle and a trailer are dragged behind it (the body cuts the
// corner as a real one does) and the front wheels steer by the angle between the body and the lane. Cars park at the
// kerb and pull out with their indicators. They give way to the company's vehicles. Only towns near the camera are
// stepped and drawn; nothing teleports in view.
//
// A kind without its art is drawn as a plain box of its true size and colour: a stand-in, never for a film.
#pragma once

#include "CoreMinimal.h"

#include <atomic>
#include "WbRoads.h"
#include "WbRailSim.h"   // the core's roads (WB_HAVE_ROAD_GEOM: roads in eight directions, api.md 24)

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
	struct FStats { int32 Moving = 0, Parked = 0, Waiting = 0, Towns = 0, Active = 0, Drawn = 0, Respawned = 0, Rerouted = 0; int32 Year = 0; double StepMs = 0.0, DrawMs = 0.0; };

	void Init(AActor* InOwner);
	/** The road network again (a new map, track laid over a road). The vehicles are placed anew. */
	void Rebuild(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack);
	/**
	 * rail (chunks): the simulation's roads changed (a town's new street, a street paved): the network again, and the
	 * vehicles where they are; one on a road that is gone, or that no longer leads the way it was going, is taken off.
	 */
	void OnRoadsChanged(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack);
	/**
	 * roads-engine: only these tiles' roads changed (the towns lay a street about once a second on the region): the net is
	 * patched in place, and only the vehicles on those tiles are looked at. Costs the tiles, not the map. Falls back to
	 * OnRoadsChanged when the net cannot be patched.
	 */
	void OnRoadsPatched(const wb::Map& Rails, const FWbMapData& Map, const TSet<FIntPoint>& Changed, TFunctionRef<bool(int32 X, int32 Y)> HasTrack);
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
		FLinearColor Livery2 = FLinearColor(0.78f, 0.74f, 0.62f);   // roads-engine: the second tone (the art's second paint slot)
		int32 Company = 0;
		bool bVisible = true;
		FName Load, LoadLong;                         // what it carries (art 13's short and full loads), none when empty
		FName Cargo;                                  // roads-engine: the cargo's id (content), for the art's load part of that cargo
		uint8 State = 4;                              // wb::RoadState: its brake lights and indicators follow it
	};
	/** A lamp of the player's vehicles this frame (brake lights, indicators), map metres: drawn by the modes (FWbModes). */
	struct FFleetLamp { FVector Pos; FLinearColor Colour; float Strength = 8.0f; float Size = 0.5f; };
	const TArray<FFleetLamp>& GetFleetLamps() const { return FleetLamps; }
	/** Every frame, before Update: the player's vehicles placed for the frame. */
	void SetFleet(TArray<FFleetCar>&& InFleet) { Fleet = MoveTemp(InFleet); }
	int32 NumFleet() const { return Fleet.Num(); }
	const TArray<FFleetCar>& GetFleet() const { return Fleet; }   // sound (audio, night 4): the company's road vehicles, for their engines
	/** roads-engine: where a company vehicle is (map metres), for a camera that follows it. */
	FVector FleetPos(int32 Index) const { return Fleet.IsValidIndex(Index) ? Fleet[Index].Pos : FVector::ZeroVector; }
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
		// roads-engine: how it drives. Pull-away and comfortable braking (m/s^2), the lateral grip it takes bends with
		// (car 2.5, bus and rigid lorry 1.8, articulated 1.3: mechanics 14, 8.3), its steering lock.
		double Accel = 1.5, Brake = 2.2, Grip = 2.5, MaxSteer = 0.6;
		// Along the body from the front axle: how far the nose is ahead of it and the tail (or the trailer's tail) behind it.
		double Nose = 1.0, Tail = 3.0;
		// The art, once imported (its sidecar's numbers replace the ones above).
		bool bArt = false;
		double FrontY = -1.25, RearY = 1.25; // the axles along the asset's Y (+Y is the rear); the wheelbase between them
		double RollZ = 0.6;                  // the body leans about this height
		FName PaintSlot, PaintSlot2;         // the slots tinted per vehicle (sidecar paint_slots)
		struct FPaint { int32 From = 0, To = 9999; float Weight = 1.0f; FLinearColor A, B; bool bTwo = false; };
		TArray<FPaint> Palette;              // the colours its kind is painted in, by years (sidecar palette)
		struct FWheel { FName Mesh; FVector At = FVector::ZeroVector; double Radius = 0.4; bool bSteer = false, bLeft = false; TArray<FName> Cargoes; };
		/** roads-engine: signwriting (art-road: kind "livery"): at most one per group per vehicle, picked by its seed. */
		struct FSign { FName Mesh; FVector At = FVector::ZeroVector; FName Group; float Weight = 1.0f; bool bOptional = false; };
		TArray<FSign> Signs;
		TArray<FWheel> Wheels;
		TArray<FWheel> Cargo;             // modes (engine C): the load as parts of kind cargo (sidecar), shown when it carries something
		double Wheelbase = 2.5;
		// An articulated lorry's trailer: its asset, the tractor's hitch and the trailer's kingpin (asset metres), its
		// rear axle group's middle along its own Y.
		FName Trailer;
		FVector Hitch = FVector::ZeroVector, Kingpin = FVector::ZeroVector;
		double TrailerRearY = 4.0;
		TArray<FWheel> TrailerWheels;
		FName TrailerPaintSlot, TrailerPaintSlot2;
		/** Its colour pair in a year, picked by a number of the vehicle's own. */
		const FPaint* PaintFor(int32 InYear, uint8 Pick) const;
	};
	/** roads-engine: the load parts to show for a cargo (a part without a list shows for any load); none: one by the seed. */
	template <typename FPut>
	static void PutCargoParts(const TArray<FKind::FWheel>& Parts, FName Cargo, uint32 Seed, FPut&& Put)
	{
		if (Parts.Num() == 0) { return; }
		if (Cargo.IsNone())
		{
			TArray<FName, TInlineAllocator<8>> All;
			for (const FKind::FWheel& P : Parts) { for (const FName& C : P.Cargoes) { All.AddUnique(C); } }
			if (All.Num() > 0) { Cargo = All[int32((Seed >> 7) % uint32(All.Num()))]; }
		}
		for (const FKind::FWheel& P : Parts) { if (P.Cargoes.Num() == 0 || P.Cargoes.Contains(Cargo)) { Put(P); } }
	}
	/** roads-engine: signwriting, at most one part per group by the seed (an optional group sometimes none); the company's
	 *  vehicles skip the side and door groups (their own fleet name comes later). */
	template <typename FPut>
	static void PutSigns(const FKind& Kind, uint32 Seed, bool bCompany, FPut&& Put)
	{
		static const FName Side(TEXT("side")), Door(TEXT("door"));
		TArray<FName, TInlineAllocator<4>> Groups;
		for (const FKind::FSign& S : Kind.Signs) { Groups.AddUnique(S.Group); }
		for (int32 G = 0; G < Groups.Num(); ++G)
		{
			if (bCompany && (Groups[G] == Side || Groups[G] == Door)) { continue; }
			float Total = 0.0f;
			bool bOptional = false;
			for (const FKind::FSign& S : Kind.Signs) { if (S.Group == Groups[G]) { Total += S.Weight; bOptional |= S.bOptional; } }
			const uint32 H = (Seed ^ (uint32(G + 1) * 0x9E3779B9u)) * 2654435761u;
			if (bOptional && (H >> 24) < 90u) { continue; }   // about a third go without
			float X = float((H >> 8) & 0xFFFF) / 65536.0f * Total;
			for (const FKind::FSign& S : Kind.Signs)
			{
				if (S.Group != Groups[G]) { continue; }
				X -= S.Weight;
				if (X <= 0.0f) { Put(S); break; }
			}
		}
	}
	/** roads-engine: one lane step: a way through a tile, from the edge it enters by to the edge it leaves by. */
	struct FStep
	{
		int32 Tile = INDEX_NONE; uint8 In = 0, Out = 0; float Len = 8.0f, Radius = 1e6f;
		// roads-engine: on the core's roads (eight directions, arcs), the core's own step and the lane it drives, its length
		// and radius exactly as the core measures them once the step after it is known (bFilled).
		float Lane = 1.5f;
		bool bFilled = false;
		uint8 Cls = 1;          // its road's class (a bridge's own)
		uint16 Bridge = 0;      // on a road bridge's deck: its index + 1 (Tile is then the road under it, or none)
		uint32 CoreTile = 0;    // the map's tile index (the one under a deck)
		bool bRb = false;       // night5 roads tool: onto, round or off a roundabout: Len is the ring's lane, Core.len the simulation's
#ifdef WB_HAVE_ROAD_GEOM
		wb::RoadStep Core;
#endif
	};
	enum class ECar : uint8 { Driving, Parked, ParkingIn, PullingOut };
	struct FCar
	{
		int32 Kind = 0;
		int32 Town = -1;
		ECar State = ECar::Driving;
		// The step its front axle is on and the plan ahead ([0] now); the two steps it came by (its tail may be in them).
		TArray<FStep, TInlineAllocator<8>> Path;
		FStep Behind[2];
		double S = 0.0;               // metres along Path[0]
		double Speed = 0.0, Accel = 0.0;
		uint32 Rng = 1;
		bool bWaiting = false;
		// The box (junction or crossing) ahead: the tile it waits at, since when, and whether it may go in.
		int32 BoxTile = INDEX_NONE;
		double ArrivedAt = 0.0;
		bool bGranted = false;
		float Waited = 0.0f;          // seconds standing at a box's line
		// Where it is: the front and rear axles on the ground, the trailer's rear axle; the body's origin and heading for
		// this step and the last (drawn between them).
		FVector2D Front = FVector2D::ZeroVector, Rear = FVector2D::ZeroVector, TRear = FVector2D::ZeroVector;
		FVector2D Pos = FVector2D::ZeroVector, Dir = FVector2D(1, 0), WasPos = FVector2D::ZeroVector, WasDir = FVector2D(1, 0);
		FVector2D TPos = FVector2D::ZeroVector, TDir = FVector2D(1, 0), WasTPos = FVector2D::ZeroVector, WasTDir = FVector2D(1, 0);
		double Lat = 0.0, LatFrom = 0.0, LatTo = 0.0, LatLeft = 0.0, LatOver = 1.0;   // to the left of the lane (at the kerb), easing in or out over a distance
		uint8 Paint = 0;              // picks its colours
		double Rolled = 0.0, WasRolled = 0.0;   // metres run (its wheels turn by it)
		float Steer = 0.0f, WasSteer = 0.0f;    // radians, the front wheels' turn (+ left)
		float Pitch = 0.0f, Roll = 0.0f, WasPitch = 0.0f, WasRoll = 0.0f;   // the body's lean under braking and in bends
		int8 Blink = 0;               // indicators: +1 left, -1 right
		bool bBrakeLit = false;
		float Park = 0.0f;            // seconds until it pulls out (parked) or looks for a kerb (driving)
		int32 Kerb = INDEX_NONE;      // the kerb place it parks at or stands at (tile * 4 + side)
		bool bActive = false;         // its town is near the camera: stepped and drawn
		bool bCourt = false;          // a court's car (never moves)
		bool bLimbo = false;          // waiting for a place out of sight to start from
		uint8 Every = 1;              // stepped every n steps (far from the camera)
		int64 SteppedAt = 0;          // the step it was last stepped at
		float Desire = 1.0f;          // how fast it likes to go, against the road's speed
		float Stood = 0.0f;           // seconds at rest outside a kerb
		uint32 Uid = 0;               // its own number (instances keep their weathering by it)
		TArray<TPair<int32, int32>, TInlineAllocator<8>> Slots;   // parked: its instances in the parked batches (batch, slot)
		float Weather[16] = {};       // its weathering (custom data), worked out once
		bool bWeather = false;
		uint8 MLane = 0;              // on a motorway the lane it keeps (0 the outer one; quicker drivers further in)
		double DeckZ = -1e9, WasDeckZ = -1e9;   // on a bridge's deck: the road's height there
		bool IsParked() const { return State == ECar::Parked; }
	};
	// A town, or (bCountry) a kilometre square of country road outside every town: its through traffic.
	struct FTown { FVector2D Centre = FVector2D::ZeroVector; double Radius = 100.0; int32 Moving = 0, Parked = 0; TArray<int32> Tiles, Kerbs; bool bActive = false, bCountry = false; };
	/** A box's waiting and granted vehicles. */
	struct FJunctionBox { TArray<int32, TInlineAllocator<8>> Waiting, Inside; };
	/** A company vehicle as an obstacle for the town's traffic: its middle, heading, half length and width. */
	struct FObstacle { FVector2D Pos, Dir; double Half = 3.0, Width = 2.4; int32 Tile = INDEX_NONE; };

	void BuildKinds();
	/** roads-engine: every road tile to the nearest town within its reach (one pass); the rest to country squares (new towns appended). */
	void AssignTownTiles(int32 RealTowns);
	void AssignTile(int32 TileIndex);   // one new road tile to its town or country square
	TMap<FIntPoint, int32> CountrySquares;
	int32 RealTowns = 0;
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
	// roads-engine: a town that grew past another thousand (or shrank) is topped up or thinned out of sight on its own; the
	// roads' busy-ness is worked out on a worker (it walks every tile of the map) and swapped in when done.
	void TownCounts(int32 TownIndex, const wb::Snapshot& Snapshot, int32& OutMoving, int32& OutParked) const;
	void RetownOne(int32 TownIndex, const wb::Snapshot& Snapshot);
	void RemoveCars(const TArray<int32>& Sorted);   // indices, ascending
	TArray<uint32> TownBucket;
	struct FBusyJob { std::atomic<bool> bDone{ false }; TArray<uint16> Map; int32 W = 0; int32 Month = 0, Year = 0; };
	TSharedPtr<FBusyJob, ESPMode::ThreadSafe> BusyJob;
	// rail (the decades): cars parked nose-in on the towns' parking courts (the core's yards), apart from the street traffic.
	void BuildCourts(const wb::Map& Map, const wb::Map* Older = nullptr);   // roads-engine: Older given: only its changed chunks
	std::shared_ptr<const wb::MapSnapshot> CourtsKeep;
	int32 CourtsYearDone = 0;
	TArray<FCar> CourtCars;
	const void* CourtsSeen = nullptr;
	int32 CourtsYear = 0, CourtsLogged = 0;
	double CourtsAt = 0.0;
	bool Place(FCar& Car, bool bAnywhere = false);
	int32 ChooseOut(FCar& Car, int32 Tile, int32 In) const;
	void Step(double Dt);
	void Diagnose();   // night5-roads-tool: traffic.diag 1 logs vehicles off the road near the camera
	/** night5 roads tool: a step at a roundabout takes the ring's own lane length (and its radius for the speed). */
	void RoundaboutStep(FStep& St) const;
	/** night5 roads tool: a junction's kind (0 none, 1 small, 2 lights, 3 roundabout), cached per road tile until the roads change. */
	uint8 JunctionKindOf(int32 Tile) const;
	mutable TMap<int32, uint8> JunctionKinds;
	uint32 LightsTick = 0;    // the simulation's tick of the snapshot: the lights show what the core says
	const void* CurvesSeen = nullptr;   // night5 roads tool: the snapshot whose road curves were looked at
	uint64 CurvesSig = 0;               // and their signature (a change measures every planned step again)
	/** night5 roads tool: may the car waiting at a roundabout's line go onto the ring (nobody close on the ring before it)? */
	bool RoundaboutClear(int32 Tile, const FCar& Car, int32 In, const TArray<int32, TInlineAllocator<8>>& Inside) const;
	void Draw(double Alpha, const AWbTerrain* Terrain);
	bool CrossingClosed(int32 Tile) const;
	// roads-engine
	FStep MakeStep(int32 Tile, int32 In, int32 Out, int32 MLane = 0) const;
	/** The lane a step is driven in: its road's lane offset, a motorway's lane by the car's choice. */
	float LaneOf(uint8 Cls, uint8 Surface, int32 MLane) const;
	/** The vehicles whose front axle is on a step's way (a tile's, or a bridge piece's). */
	const TArray<int32, TInlineAllocator<4>>* Occupants(const FStep& St) const
	{
		if (St.Bridge == 0) { return OnTile.IsValidIndex(St.Tile) ? &OnTile[St.Tile] : nullptr; }
		return BridgeOn.Find((int64(St.Bridge) << 32) | int64(St.CoreTile));
	}
	TMap<int64, TArray<int32, TInlineAllocator<4>>> BridgeOn;
	void PlanAhead(FCar& Car, double Need);
	void SampleAhead(const FCar& Car, double S, FVector2D& OutPos, FVector2D& OutDir, double& OutCurv, bool* bOutReverse = nullptr, double* OutDeckZ = nullptr) const;
	/** A point of a step's lane (the core's when it has the roads, else the tile's way); OutZ: the lane's height. */
	void LanePoint(const FStep& St, double S, FVector2D& OutPos, FVector2D& OutDir, double& OutCurv, bool* bOutReverse = nullptr, double* OutZ = nullptr) const;
	/** Its length and radius as the core measures them, now that the steps either side are known. */
	void FillStep(FCar& Car, int32 K) const;
	bool Conflict(const FWbRoadTile& T, int32 InA, int32 OutA, int32 InB, int32 OutB) const;
	/** The next step after the last one planned: the core's walker on its roads, else the tile net. False: none. */
	bool NextStep(FCar& Car, FStep& Out);
	bool bCoreLanes = false;   // the town's traffic drives the core's lanes (diagonals, arcs, fillets)
	std::shared_ptr<const wb::MapSnapshot> MapNow;
	void Settle(FCar& Car, double FromS, double ToS);   // the axles and trailer dragged along from FromS to ToS
	void PoseBody(FCar& Car) const;
	void StartAt(FCar& Car, int32 Tile, int32 In, int32 Out, double S);
	bool IsBox(int32 Tile) const { const FWbRoadTile& T = Net.Tiles()[Tile]; return T.Degree() >= 3 || T.bCrossing; }
	bool InView(const FVector2D& P, double Margin = 30.0) const;
	void UpdateView();
	void GrantBoxes();
	double RoomBeyond(const FCar& Car, int32 BoxIndex) const;
	TMap<int32, FJunctionBox> Boxes;
	TArray<FObstacle> Obstacles;
	TMap<int32, TArray<int32, TInlineAllocator<2>>> ObstaclesOn;   // road tile -> obstacles on it
	TSet<int32> KerbsTaken;
	TSet<int32> FreshTiles;
	TArray<FVector4d> People;                                     // on foot near the camera: x, y, velocity
	TMap<int32, TArray<int32, TInlineAllocator<2>>> PeopleOn;     // road tile -> people on it   // tiles a car was just started on (no two on one)
	FVector CamMap = FVector::ZeroVector, CamFwd = FVector(0, 1, -1);
	double CamTanHalf = 0.3, CamTanHalfV = 0.15, CamHeight = 300.0;
	const AWbTerrain* TerrainNow = nullptr;
	int64 StepIndex = 0;
	bool bHaveCam = false;
	double SinceView = 1e9;
	double Now = 0.0;

	AActor* Owner = nullptr;
	FWbRoadNet Net;
	TArray<FKind> Kinds;
	TMap<FName, int32> KindIndex;   // roads-engine: a kind by its art's id
	TArray<FCar> Cars;
	TArray<FTown> Towns;
	TArray<TArray<int32, TInlineAllocator<4>>> OnTile;   // per road tile: the moving cars whose front axle is on it this step
	TArray<FVector> TrainPoints;              // map metres: the trains' vehicles this step (crossings)
	TArray<FVector2D> TrainHeads;             // per point: its heading on the ground
	TArray<float> TrainSpeeds;
	int32 Year = 0;
	uint32 PopulatedFor = 0;                  // the year and the towns' sizes the counts were made for
	double Clock = 0.0;
	int64 StepsDone = 0;
	bool bBuilt = false;
	// Drawing: stand-in boxes, two per vehicle (body and cab), one component for each kind's colour.
	struct FDrawn
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<FTransform> Xf; TArray<float> Custom; TArray<uint32> Ids, WasIds; int32 Shown = 0; bool bStatic = false;
		TArray<FTransform> LastXf;   // perf-gpu: last frame's place of each slot, the previous transform of the motion vectors
		// roads-engine: the parked batches are written per instance: free places, and what changes this frame.
		TArray<int32> Free;
		struct FPending { int32 Slot; FTransform Xf; float Custom[16]; bool bHide; };
		TArray<FPending> Pending;
		int32 Count = 0;   // instances the component holds (the moving batches keep spare hidden ones: never resized per frame)
	};
	// rail (the decades): parked cars (at the kerb and in the courts) stand still: their instances are written again only
	// for a few frames after the set changes (new cars, a new court), not every frame with the moving ones.
	int32 StaticDirtyFrames = 3;
	TArray<FDrawn> Drawn;                     // per kind
	// The art: a component per mesh and paint (a body's paint slot tinted), wheels per mesh.
	TArray<FDrawn> Batches;                   // roads-engine: the art's batches (a component per mesh and paint), by index
	TMap<FString, int32> BatchIndex;
	TMap<uint64, int32> BatchFast;
	void ShowParked(FCar& Car, const AWbTerrain* Terrain);
	void HideParked(FCar& Car);
	void FlushBatches();
	uint32 NextUid = 1;
	int32 ParkedChanged = 0;
	// The company's vehicles: their axles dragged as the town's are (by vehicle id), so they turn the same way.
	struct FFleetState { FVector2D Front, Rear, TRear, Lane; float Steer = 0.0f; double Seen = 0.0; };
	TMap<uint32, FFleetState> FleetStates;
	int32 ArtBatch(FName Mesh, FName PaintSlot, FName PaintSlot2, uint32 PaintKey, const FLinearColor& Colour, const FLinearColor& Colour2, bool bStatic = false);
	TArray<FFleetCar> Fleet;                  // modes (engine C)
	TArray<FFleetLamp> FleetLamps;
	double LampClock = 0.0;
	void DrawFleet(const AWbTerrain* Terrain);   // modes (engine C)
	FStats Stats;
};
