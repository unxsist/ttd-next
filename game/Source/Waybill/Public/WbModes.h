// The new modes on screen (night 3): ships on the water, aircraft in the air, the player's buses and lorries on the roads.
//
// Presentation only, like the traffic and the life: nothing here is game state. Each mode reads plain views, one per
// vehicle, placed for the frame being drawn (map metres, x east, y north, z up). The views come from the simulation's
// snapshot once the core has the mode (docs/core/api.md); until then, or to judge the look on its own, -modesdemo
// feeds made-up ones (FWbModesDemo): ships on the map's own water, an aircraft flying circuits, buses on the roads.
//
//   Ships     the hull at the waterline, pitching and rolling a little with its speed and the water (more at sea); a
//             bow wave that grows with the square of the speed; the wake as foam that stays where the water was
//             churned (it is drawn in the water's own place, not dragged with the hull): the propeller's wash down
//             the middle, the two arms of the wedge spreading at 19.5 degrees, breaking into patches and gone.
//   Aircraft  the airframe on its path with its pitch and bank; gear down below 150 m; contrails from the engines of a
//             jet at cruise, spreading and drifting with the wind and thinning out over a minute.
//   Fleet     the player's road vehicles are drawn by the traffic (FWbTraffic::SetFleet), in the company's colour.
#pragma once

#include "CoreMinimal.h"
#include <memory>
#include "WbLifeRender.h"
#include "WbRailAssets.h"

class AActor;
class AWbTerrain;
class FWbTraffic;
class FWbSteam;
class UMaterialInterface;
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
struct FWbMapData;
struct FWbAssetInfo;
namespace wb { struct Snapshot; }

/** A small lamp that moves with something (a ship's or an aircraft's navigation lights), for this frame. */
struct FWbLamp { FVector Pos = FVector::ZeroVector; FLinearColor Colour = FLinearColor::White; float Strength = 5.0f; float Size = 1.0f; };

/** A ship as the screen needs it. */
struct FWbShipView
{
	uint32 Id = 0;
	FName Asset;                         // art/export/ships id; none or missing: a stand-in hull of Length x Beam
	FVector2D Pos = FVector2D::ZeroVector;   // mid-length on the centre line, map metres
	FVector2D Dir = FVector2D(0, 1);     // unit, the way the bow points
	double WaterZ = 0.0;                 // the surface it floats on, metres (a lock chamber's while it rises)
	double Speed = 0.0;                  // m/s through the water (negative: going astern)
	double Length = 20.0, Beam = 4.0, Draught = 1.2;   // used when there is no art
	uint8 Water = 0;                     // 0 river or canal, 1 sea (rolls more, wake lasts longer)
	bool bLoaded = true;                 // its cargo part (sheeted hold, containers) is drawn; an empty hull rides high
	FName Cargo;                         // what it carries (content/cargo.wbdata id): picks the cargo part whose "cargo" list holds it
	double LoadFrac = 1.0;               // load / capacity: a heap with "fill": "scale_z" rises with it
	bool bBerthed = false;               // alongside a quay: the cranes there work
	double TowSide = 1.0;                // the towpath's side of a horse-drawn boat: +1 left of its way, -1 right
	bool bVisible = true;
	FLinearColor Livery = FLinearColor(0.08f, 0.10f, 0.14f, -1.0f);   // alpha below 0: the art's own paint_default
	FLinearColor Livery2 = FLinearColor(0.9f, 0.9f, 0.9f, -1.0f);      // the company's second colour (sidecar paint_slot2); alpha below 0: untinted
};

/** An aircraft as the screen needs it. */
struct FWbAircraftView
{
	uint32 Id = 0;
	FName Asset;
	FVector Pos = FVector::ZeroVector;   // map metres: the airframe's origin (mid-length, on the centre line, at the wheels' contact)
	FVector Forward = FVector(0, 1, 0);  // unit
	FVector Up = FVector(0, 0, 1);       // unit (pitch and bank)
	double Speed = 0.0;                  // m/s
	double Length = 30.0, Span = 28.0;   // used when there is no art
	bool bJet = false;                   // contrails at cruise
	bool bGearDown = true;
	double Gear = 1.0;                   // 0 up .. 1 down (the legs fold through their retract angle)
	double AboveGround = 0.0;            // metres: a taildragger flies level only once it is off the ground
	bool bAtStand = false;               // parked at its stand: the ground crew's steps, bowser and baggage come to it
	bool bVisible = true;
	FLinearColor Livery = FLinearColor(0.85f, 0.85f, 0.85f, -1.0f);   // alpha below 0: the art's own paint_default
	FLinearColor Livery2 = FLinearColor(0.9f, 0.9f, 0.9f, -1.0f);      // the company's second colour (sidecar paint_slot2); alpha below 0: untinted
	uint8 Phase = 0;                     // wb::AirPhase (0 hangar, 1 stand, 2 taxi out, 3 hold, 4 take-off roll, 5 climb, 6 cruise, 7 descent, 8 holding, 9 approach, 10 landing, 11 taxi in)
	double RotateSpeed = 0.0;            // m/s: where the nose comes up on the take-off roll (the core's 1.25 x approach speed); 0 unknown
	double Heading = 0.0;                // FWbAir: radians, the way the nose points (0 north, clockwise), from Forward
	double CorePitch = 0.0, CoreBank = 0.0;   // FWbAir: degrees, the attitude given (instant); the screen eases its own from it
	double Rolled = 0.0;                 // metres rolled on the ground (wheels)
	bool bOnGround = true;
	double Flap = 0.0;                   // set by FWbAir: 0 up, 1 take-off setting, 2 landing setting (eased)
	double TurnRate = 0.0;               // set by FWbAir: rad/s, clockwise +, eased (nose-wheel steering)
	double Power = 0.0, PropTurns = 0.0; // set by FWbAir: engine power 0..1 (eased), propeller turns so far
	double TailUp = 0.0;                 // set by FWbAir: a taildragger's tail lifted (0 sitting on its tail wheel .. 1 level)
};

class WAYBILL_API FWbShips
{
public:
	void Init(AActor* InOwner, FWbSteam* InSteam = nullptr);
	TArray<FWbLamp>* Lamps = nullptr;   // where its navigation lights go this frame (FWbModes draws them)
	/** Every frame with the ships placed for it. GameSeconds: the game's clock (the foam ages with it and stops when paused). */
	void Update(const TArray<FWbShipView>& Ships, double GameSeconds, const FVector& CameraMap);
	int32 NumFoamVerts() const { return FoamVerts; }
	/** The hull's frame as drawn this frame (rail space: map metres minus WbRail::Origin), with its lift when empty. */
	bool BodyOf(uint32 Id, FWbRailFrame& Out) const { const FHistory* H = Histories.Find(Id); if (!H || !H->bBody) { return false; } Out = H->Body; return true; }

private:
	struct FTrailPoint { FVector2D Pos, Dir; double Z = 0.0, Born = 0.0, Speed = 0.0, Dist = 0.0; };
	struct FHistory { TArray<FTrailPoint> Points; int32 Start = 0;   // perf (night 5): Points oldest first from Start (a ring)
		 double Beam = 4.0, Length = 20.0; double Seen = 0.0; uint8 Water = 0; double Rolled = 0.0; FVector2D Last = FVector2D::ZeroVector; bool bHave = false;
		double Laden = -1.0;               // 0 empty .. 1 loaded, eased (below 0: not seen yet)
		FVector2D PrevDir = FVector2D(0, 1); bool bHaveDir = false; double Heel = 0.0; double Foil = 0.0;   // a hydrofoil: 0 in the water .. 1 on its foils   // the heel in a turn, degrees, eased
		FWbRailFrame Body; bool bBody = false; };
	/** Per asset, per sidecar part: which cargoes a "cargo" part shows for (none listed or "*": any), and its fill rule. */
	struct FCargoSel { TArray<FName> Cargo; bool bAny = true; bool bFillZ = false; };
	TMap<FName, TArray<FCargoSel>> CargoSels;
	const TArray<FCargoSel>& CargoSelOf(const FWbAssetInfo& Info);
	struct FBatch { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; TArray<FTransform> Xf, Prev; TArray<float> Custom, LastCustom; };   // Prev: last frame's, for the motion vectors
	FBatch& Hulls(FName Mesh, FName PaintSlot = NAME_None, const FLinearColor& Paint = FLinearColor::White, FName PaintSlot2 = NAME_None, const FLinearColor& Paint2 = FLinearColor::White);
	void BuildFoam(const TArray<FWbShipView>& Ships, double Now);

	AActor* Owner = nullptr;
	FWbSteam* Steam = nullptr;
	struct FFunnel { int32 Handle = INDEX_NONE; bool bUsed = false; uint8 Kind = 1; };
	TMap<uint64, FFunnel> Funnels;            // per ship and funnel anchor: a chimney of the steam (WbSteam.h) that moves with it
	TArray<int32> SpareFunnels[4];            // by the steam's kind (a funnel's coal smoke, a motor's breath)               // chimneys of ships gone, kept at no strength for the next one
	TMap<uint32, FHistory> Histories;
	TMap<uint64, FBatch> Batches;
	FBatch Stand;                        // stand-in hulls (boxes)
	TWeakObjectPtr<UProceduralMeshComponent> Foam;
	UMaterialInterface* FoamMaterial = nullptr;
	int32 FoamVerts = 0;
	double Clock = 0.0;
};

class WAYBILL_API FWbAir
{
public:
	void Init(AActor* InOwner);
	void Update(const TArray<FWbAircraftView>& Aircraft, double GameSeconds, const FVector& CameraMap);
	TArray<FWbLamp>* Lamps = nullptr;
	FWbSteam* Steam = nullptr;          // a puff of tyre smoke at touchdown

	/** A runway to light (from the 1950s): threshold to threshold, map metres, and its width. */
	struct FRunway { FVector A, B; double Width = 45.0; int32 Year = 1950; };
	void SetRunways(const TArray<FRunway>& InRunways) { Runways = InRunways; bRunwaysDirty = true; }
	/** The core's lamps (airport_draw: edge and approach lights), map metres; written again only when they change. */
	void SetLamps(const TArray<FVector>& Edge, const TArray<FVector>& Approach);
	double GroundZ = 0.0;   // the ground the heights are counted from (under the camera)

private:
	struct FPuff { FVector Pos; double Born = 0.0; };
	struct FTrail { TArray<FPuff> Left, Right; FVector LastL = FVector::ZeroVector; bool bHave = false; double Seen = 0.0; };
	struct FBatch { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; TArray<FTransform> Xf, Prev; TArray<float> Custom, LastCustom; };   // Prev: last frame's, for the motion vectors
	FBatch& Discs(FName Mesh);
	UMaterialInterface* DiscMaterial = nullptr;
	FBatch& Bodies(FName Mesh, FName PaintSlot = NAME_None, const FLinearColor& Paint = FLinearColor::White, FName PaintSlot2 = NAME_None, const FLinearColor& Paint2 = FLinearColor::White);
	void BuildTrails(double Now, const FVector& CameraMap);
	void BuildLights(const FVector& CameraMap);

	AActor* Owner = nullptr;
	TMap<uint32, FTrail> Trails;
	TMap<uint64, FBatch> Batches;
	FBatch Stand;
	TWeakObjectPtr<UProceduralMeshComponent> Contrails;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Lights;
	UMaterialInterface* TrailMaterial = nullptr;
	TArray<FRunway> Runways;
	bool bRunwaysDirty = false;
	TArray<FVector> EdgeLamps, ApproachLamps;
	uint32 LampSig = 0;
	struct FAttitude { double Pitch = 0.0, Bank = 0.0, Tail = 0.0, Squat = 0.0, PrevAbove = 0.0, Power = 0.0, PropTurns = 0.0, PrevHeading = 0.0, TurnRate = 0.0, Flap = 0.0; bool bHeading = false; bool bHave = false, bSeen = false; };
	TMap<uint32, FAttitude> Attitudes;        // the eased attitude per aircraft (motion with weight)
	TMap<uint32, double> GearNow;             // the gear eased over eight seconds (the core says up or down)
	TMap<uint32, double> WasAbove;            // last frame's height over the ground (a touchdown is the step to zero)
	struct FTouch { int32 Handle = INDEX_NONE; double Until = 0.0; };
	TArray<FTouch> Touches;                   // the tyre-smoke vents, reused
	double Clock = 0.0;
	FVector Wind = FVector(3.0, 1.0, 0.0);   // m/s at height
};

/**
 * Things that stand still and come from the simulation's lists, not the map's objects: the parts of stations (bus stops,
 * lorry bays, quays, airport pieces), road depots. One instanced component per asset, written again only when the set
 * changes (a part built or removed, a new era's art).
 */
class WAYBILL_API FWbPlaced
{
public:
	struct FItem { FName Asset; FVector Pos = FVector::ZeroVector; double Bearing = 0.0; bool bNoRotors = false; };   // bNoRotors: its rotor parts are drawn by someone else (they move)   // map metres; compass bearing the art's front (-Y) faces
	void Init(AActor* InOwner, const TCHAR* InLabel = TEXT("station parts")) { Owner = InOwner; Label = InLabel; }
	void Set(const TArray<FItem>& Items);
	int32 Num() const { return Shown; }

private:
	AActor* Owner = nullptr;
	const TCHAR* Label = TEXT("");
	uint32 Signature = 0;
	int32 Shown = 0;
	TMap<FName, TWeakObjectPtr<UInstancedStaticMeshComponent>> Components;
	TSet<FName> Missing;
};

/**
 * Made-up traffic for the new modes, to judge the look before the simulation has them (-modesdemo). Deterministic
 * from the map and the game clock.
 */
class WAYBILL_API FWbModesDemo
{
public:
	void Build(const FWbMapData& Map, const AWbTerrain* Terrain);
	void Ships(double T, TArray<FWbShipView>& Out) const;
	void Aircraft(double T, TArray<FWbAircraftView>& Out, TArray<FWbAir::FRunway>& OutRunways) const;
	bool IsBuilt() const { return bBuilt; }

private:
	struct FRoute { TArray<FVector2D> Points; TArray<double> Along; double Length = 0.0; double WaterZ = 0.0; uint8 Water = 0; };
	static void Sample(const FRoute& R, double S, FVector2D& OutPos, FVector2D& OutDir);
	TArray<FRoute> Rivers;
	FVector RunwayA = FVector::ZeroVector, RunwayB = FVector::ZeroVector;
	double GroundZ = 0.0;
	bool bBuilt = false;
};

/** Owns the modes' drawing; AWbRailWorld calls Update once a frame. */
class WAYBILL_API FWbModes
{
public:
	void Init(AActor* InOwner, bool bDemo, FWbSteam* Steam = nullptr);
	void Update(const FWbMapData* Map, const AWbTerrain* Terrain, double GameSeconds, const FVector& CameraMap, const FWbTraffic* Traffic = nullptr);
	/**
	 * The simulation's ships, aircraft and road vehicles (docs/core/api.md 20.3, 21.2, 22.5), posed for the frame. Each mode
	 * switches on by itself when the core's header for it is there. Road vehicles go to the traffic (FWbTraffic::SetFleet).
	 */
	void ReadSnapshot(const wb::Snapshot& Snap, double Alpha, FWbTraffic* Traffic);
	void ReadWaterworks(const wb::Snapshot& Snap, double Alpha);   // canals and locks (when the core has wb/water.h)

	FWbShips& GetShips() { return Ships; }
	FWbPlaced& GetParts() { return Parts; }
	FWbAir& GetAir() { return Air; }
	/** Where a ship or aircraft is this frame, for a following camera ("air", "air2", "ship", ...: which one, in the order of
	 *  the views; world map position with the rail origin, as AWbCameraPawn::SetFollow wants). False when there is none. */
	static bool FollowPoint(const FString& What, FVector& Out);
	/** The views the simulation's snapshot gives (filled by whoever reads the snapshot before Update; the demo adds its own). */
	TArray<FWbShipView> ShipViews;
	TArray<FWbAircraftView> AircraftViews;

private:
	AActor* Owner = nullptr;
	FWbShips Ships;
	FWbAir Air;
	FWbPlaced Parts;
	FWbPlaced Apron;                          // what stands round an aircraft at its stand
	// Dock cranes: their jibs slew to and fro while a ship lies berthed near them
	struct FCrane { FName Asset; FVector Pos = FVector::ZeroVector; double Bearing = 0.0; };
	TArray<FCrane> Cranes;
	TMap<FName, TWeakObjectPtr<UInstancedStaticMeshComponent>> JibComponents;
	TArray<double> JibAngle;
	double CraneClock = 0.0;
	void DrawCranes(const TArray<FWbShipView>& InShips, double GameSeconds, double Dt);
	// Crew: a helmsman at each ship's helm; a horse-drawn boat's horse on the towpath with a boy beside it, roped to its
	// towline anchor (the ambient life's figures, drawn by a renderer of our own)
	FWbLifeRender Life;
	struct FCrew { int32 Helm = -1, Horse = -1, Boy = -1; FWbLifeAnim HelmAnim, HorseAnim, BoyAnim; double Seen = 0.0; };
	TMap<uint32, FCrew> Crews;
	int32 HelmKind = -1, HorseKind = -1, BoyKind = -1;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Ropes;
	void DrawCrew(const TArray<FWbShipView>& InShips, const AWbTerrain* Terrain, const FWbMapData* Map, double GameSeconds, double Dt);
	// People waiting at the bus stops: as many as the station has passengers waiting (a few), on the pavement by the stop
	struct FSpot { FVector Pos = FVector::ZeroVector; double Bearing = 0.0; };
	TArray<FSpot> CrowdSpots;
	struct FCrowdFig { int32 Kind = -1, Slot = -1; FWbLifeAnim Anim; };
	TArray<FCrowdFig> Crowd;
	void DrawCrowd(double Dt);
	// Jet bridges: a terminal's telescoping bridges swing, tilt and reach out to the front door of an aircraft at its stand
	TArray<FCrane> Terminals;                 // (asset, place, bearing) of every terminal that has bridges
	TMap<FName, TWeakObjectPtr<UInstancedStaticMeshComponent>> BridgeComponents;
	TMap<uint64, FVector> BridgeNow;          // per bridge: yaw (rad), pitch (rad), slide (m), eased
	void DrawBridges(const TArray<FWbAircraftView>& InAir, double Dt);
	TArray<FWbLamp> Lamps;                    // every moving lamp this frame
	TWeakObjectPtr<UInstancedStaticMeshComponent> LampComponent;
	void DrawLamps();
	// Canals and locks (docs/core/api.md 22): the canal's pieces by chunk (32 x 32 tiles), found again only where the map
	// changed; the locks' heads and chambers; the gate leaves and the chamber's water, which move.
	FWbPlaced Canals;
	// Cargo piles (night 3): each industry's art and where it stands, found again when the industries change
	struct FWorks { uint32 Id = 0; FName Asset; FVector Pos = FVector::ZeroVector; double Yaw = 0.0; uint8 Fail = 0; double HalfX = 12.0, HalfY = 12.0; };   // Fail: 0 working, 1 struggling, 2 closed (smoke damped to match)   // yaw: counter-clockwise degrees (object_yaw_deg)
	TArray<FWorks> Works;
	TSet<uint64> WorksSmoking;                // industries whose smoke_* stacks are lit (by id and asset)
	FWbSteam* SteamRef = nullptr;
	uint32 WorksSig = 0;
	double WorksAt = -1e9;
	void ReadPiles(const wb::Snapshot& Snap, TArray<FWbPlaced::FItem>& Out);
	TMap<int32, TArray<FWbPlaced::FItem>> CanalChunks;
	const void* CanalMapSeen = nullptr;
	double SeaLevel = -1000.0, SeaLevelSet = -2000.0;   // the county's sea (M_Water's SeaLevel: swell and surf)
	std::shared_ptr<const void> CanalMapHeld;   // the snapshot's map the chunks were read from (kept alive to compare against)
	struct FGateSet { TWeakObjectPtr<UInstancedStaticMeshComponent> Component; TArray<FTransform> Xf; TArray<float> Custom; };
	TMap<FName, FGateSet> Gates;
	TArray<TWeakObjectPtr<class UStaticMeshComponent>> ChamberWater;
	FWbModesDemo Demo;
	bool bDemo = false;
	// -modesfollow=ship|air[:dist]: the player camera follows the first such vehicle (to judge it from the game camera)
	FString FollowWhat;
	double FollowDist = 0.0;
	FVector FollowAt = FVector::ZeroVector;
	bool bFollowing = false, bFollowHave = false;
	bool bInit = false;
};
