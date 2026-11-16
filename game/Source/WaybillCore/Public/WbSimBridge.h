// The renderer's only door to the simulation (spike 5: docs/spikes/05-sim-bridge.md).
#pragma once

#include "CoreMinimal.h"
#include "WbMapData.h"

class FWbRailSim;
namespace wb { namespace present { struct TrackGeometry; } }
class FWbUiSimHost;

#include <string>
#include <memory>
namespace wb { struct Snapshot; }
/**
 * Reads one of the game's content files for wb::load_content (the core knows which files there are and
 * in which order; the game only says how one is read). User: a const FString* holding the content
 * directory. Every loader in the game reads its content through this.
 */
WAYBILLCORE_API bool WbReadContentFile(void* User, const char* Name, std::string& Out);

/** A transform from the simulation's presentation layer: map metres, x east, y north, z up. */
struct FWbPose
{
	FVector Pos = FVector::ZeroVector;
	FVector Forward = FVector(0, 1, 0);   // unit: the way the vehicle faces
	FVector Up = FVector(0, 0, 1);        // unit, perpendicular to Forward (carries gradient and bank)
};

struct FWbVehiclePose
{
	FName Asset;                // the mesh id (art/export/rolling)
	int32 Type = 0;             // index into the vehicle roster
	FWbPose Body;               // mid length, on the centre line, at rail top: the origin of a rolling-stock asset
	TArray<FWbPose> Bogies;     // one per bogie of the type: pivot, at rail top
	TArray<FWbPose> Axles;      // one per frame-fixed axle: under the axle, at rail top
	TArray<float> BogieRadius;  // wheel radius of each bogie's wheelsets, metres
	TArray<float> AxleRadius;   // wheel radius of each fixed axle, metres
	bool bVisible = true;       // rail (building): false while it is still inside the depot its train is leaving
};

struct FWbTrainPose
{
	uint32 Id = 0;
	uint8 State = 0;            // wb::TrainState: 0 limbo, 1 idle, 2 running, 3 braking, 4 dwelling, 5 starting, 6 blocked, 7 no route
	double RolledM = 0.0;       // how far every wheel has rolled: wheel angle = RolledM / radius
	double SpeedMS = 0.0;
	TArray<FWbVehiclePose> Vehicles;
};

struct FWbTrackSample
{
	FVector Pos = FVector::ZeroVector;      // centre line at the track base (rail top is 0.45 m above), map metres
	FVector Tangent = FVector(0, 1, 0);
	float Dist = 0.0f;                      // metres along the line
	float Bank = 0.0f;                      // radians, positive leans left of the tangent
	uint8 Layer = 0;                        // 0 surface, 1 bridge, 2 tunnel
};

struct FWbTrackLine
{
	uint64 Id = 0;              // stable while the track around it does not change
	uint64 ShapeHash = 0;       // changes when its geometry does
	bool bConnection = false;   // one way through a junction (a turnout draws two of these)
	bool bClosed = false;
	TArray<FWbTrackSample> Samples;
};

struct FWbTrackStructure
{
	uint8 Layer = 0;            // 1 bridge, 2 tunnel
	bool bNorthSouth = false;
	int32 X = 0, Y = 0, Tiles = 0, Level = 0;   // first tile (south or west end), length, deck or track level
	double PortalA = 0.0, PortalB = 0.0;        // tunnels: metres in from each end to the portal face
};

struct FWbSimEvent
{
	uint32 Tick = 0;
	uint8 Type = 0;             // wb::EventType: 1 departed, 2 arrived, 3 whistle, 4 track changed, 5 land changed
	uint32 A = 0, B = 0;
};

/**
 * Owns the simulation (wb::Sim), runs it on its own thread at 30 ticks a second, and hands the
 * renderer plain data: the map, the smooth terrain, the track's centre lines, and every vehicle's
 * transform interpolated for the frame being drawn.
 *
 * The game thread owns the clock: call Advance() once a frame. Vehicles are shown one tick
 * behind the simulation, between two real states, so motion is smooth at any frame rate and
 * any game speed, and a fixed-step capture (bLockstep) is identical every time.
 *
 * Nothing here exposes a simulation type: Unreal never owns or touches game state. Commands
 * (building, terraforming) will go through Submit-style calls added here when a tool needs one.
 */
class WAYBILLCORE_API FWbSimBridge
{
public:
	FWbSimBridge();
	~FWbSimBridge();

	/**
	 * plan (buildings along diagonal streets): the half size in metres (x across the front, y front to back) of the
	 * mesh drawn for a building type, from the art's bounds about its footprint centre; false when its art is not known.
	 * Set by the game module (its asset list lives there); a building turns to face a diagonal street only when it still
	 * fits its plot turned.
	 */
	static TFunction<bool(FName TypeId, FName Asset, FVector2D& OutHalf)>& BuildingHalfSize();   // (an accessor: no order of statics to rely on)

	/** Reads objects.wbreg, vehicles.wbveh and maps/<Map>.wbmap from ContentDir. */
	bool Load(const FString& ContentDir, const FString& MapName, FString& OutError);
	/**
	 * rail (building): a saved game. LoadSaved starts the world from a file Save wrote (the core's own state:
	 * a game saved, loaded and continued is the game that never stopped). Save may be called at any time.
	 * The game mode loads one with -load=<file> or the travel option load=<file> (a name without a path is
	 * looked for in SaveDir()).
	 */
	bool LoadSaved(const FString& ContentDir, const FString& SaveFile, FString& OutError);
	bool Save(const FString& SaveFile, FString& OutError) const;
	/** big maps and memory: the same, captured now and encoded and written on a worker thread (autosaves). False when the last one still writes. */
	bool SaveInBackground(const FString& SaveFile, FString& OutError);
	static FString SaveDir();
	/** feedback (F8): what is on the map at a point (map metres) as a JSON object: tile, ground, water, road, track, station,
	 *  depot and the objects whose footprint covers it or that stand within a few metres. "{}" without a map. */
	FString DescribeAt(double X, double Y) const;
	/** True when the world came from a saved game (LoadSaved), not from a map. */
	bool IsFromSave() const { return bFromSave; }
	bool IsLoaded() const;

	// ---- The land (game thread) ----
	TSharedRef<FWbMapData> MakeMapData();
	/** The simulation's smooth ground surface (wb::present::Terrain), metres. */
	double TerrainHeight(double X, double Y) const;
	void GetTrack(TArray<FWbTrackLine>& OutLines, TArray<FWbTrackStructure>& OutStructures);
	/** perf-cpu: the railway's own geometry of the map at TrackRevision (the snapshot's track_revision), kept as GetTrack's
	 *  answer for it (GetTrack built the whole network's again after every change: 0.2 s on the region). */
	void SetTrack(const wb::present::TrackGeometry& Geo, uint32 TrackRevision);
	/** perf-cpu: GetTrack answers from what SetTrack gave for the snapshot's revision (no build of its own). */
	bool HasTrackNow() const;
	static void FillTrack(const wb::present::TrackGeometry& Geo, TArray<FWbTrackLine>& OutLines, TArray<FWbTrackStructure>& OutStructures);
	/** perf-cpu: the revision GetTrack's lines are of (changes when the track does); 0 before the first GetTrack. */
	uint32 GetTrackRevision() const;
	/** True once after the land or the track changed since the last call (rebuild what depends on it). */
	bool ConsumeMapChange(bool& bOutLand, bool& bOutTrack);
	/**
	 * rail (building): true when corner levels, ground kinds and water of the simulation's map are what Drawn
	 * holds. Laying track moves the land's revision too, but changes none of these: the railway then tells the
	 * land which tiles to redo (AWbTerrain::OnTilesChanged), and the whole map need not be copied and compared.
	 */
	bool LandMatches(const FWbMapData& Drawn);
	/**
	 * rail (chunks): after ConsumeMapChange, the map's chunks (32 x 32 tiles, docs/core/api.md 12.1) that differ from
	 * the map of the previous call, as tile rectangles [Min, Max) clipped to the map. A chunk the simulation copied but
	 * left as it was is listed too: compare before redoing.
	 */
	const TArray<FIntRect>& GetChangedChunks() const { return ChangedChunks; }
	/** rail (chunks): the simulation's land in a tile rectangle [Min, Max) into Into: the corners round it and its tiles, as MakeMapData. */
	void CopyLand(FWbMapData& Into, const FIntRect& Tiles) const;
	/**
	 * rail (chunks): the objects built and removed between the map of the previous call to ConsumeMapChange and this
	 * one (a diff by id; the objects are not chunked yet). Removed ones are given as they were (their SimId and place).
	 */
	void DiffObjects(TArray<FWbMapObject>& OutAdded, TArray<FWbMapObject>& OutRemoved) const;

	// ---- The railway (game thread, before Start) ----
	/**
	 * Points the railway's reader at this simulation, so there is one world: the map's tiles, the
	 * track geometry with its junctions, the train views and the events all come from here
	 * (the railway works in the core's own types, which this header does not show).
	 * With a railway attached, the railway is the one consumer of the events (DrainEvents).
	 */
	void AttachRail(FWbRailSim& Rail);
	/** The same for the interface: company, calendar and names are read from this simulation's snapshot. */
	void AttachUi(FWbUiSimHost& Host);
	/**
	 * Where the frame lies between the last two ticks, for a snapshot taken at SnapshotTick:
	 * 0 = the state one tick before the snapshot, 1 = the snapshot itself (see GetTrains).
	 */
	double AlphaForTick(uint32 SnapshotTick) const;
	/**
	 * vehicles-engine (night 4): what the frame draws moving things from. The simulation thread keeps every tick's
	 * snapshot of the last couple of seconds; the frame shows the moment sim.display_delay_ticks (2) behind the game clock,
	 * from the snapshot whose tick window holds it (SetDisplayDelayTicks; the game sets it from tune sim.display_delay_ticks), and OutAlpha places it in that window. So a frame never waits for the
	 * tick being computed, and never stalls or jumps when the newest tick is late or several ticks pass in one frame (the
	 * trains' jitter of v0.5c). Null before Start: draw from the newest snapshot then.
	 */
	std::shared_ptr<const wb::Snapshot> SnapshotForDrawing(double& OutAlpha) const;
	void SetDisplayDelayTicks(double Ticks) { DisplayDelayTicks = FMath::Clamp(Ticks, 1.0, 8.0); }
	/** While held, Advance() does not move the game clock (a capture waiting for its first frame). */
	void SetHold(bool bInHold) { bHold = bInHold; }
	/** Seconds of game time since Start(). */
	double GetSimSeconds() const { return SimSeconds; }

	// ---- Running ----
	void Start();
	void Stop();
	/** Game thread, once a frame: game time moves on by DeltaSeconds times the game speed. */
	void Advance(double DeltaSeconds, bool bLockstep);
	void SetSpeed(double Multiplier) { Speed = FMath::Max(Multiplier, 0.0); }
	double GetSpeed() const { return Speed; }

	// ---- Commands (any thread): applied by the simulation at the start of its next tick ----
	/** Raise (+1) or lower (-1) a tile corner by a level. False if the rules forbid it there. */
	bool Terraform(int32 CornerX, int32 CornerY, int32 Delta);

	/** Every train on the map, placed for the current frame. (A train that waits inside a depot is not on the map and is left out.) */
	void GetTrains(TArray<FWbTrainPose>& Out);
	void DrainEvents(TArray<FWbSimEvent>& Out);

	/** The calendar as a presentation season (0 = late spring, 0.25 high summer, 0.5 autumn, 0.75 winter). */
	float GetCalendarSeason() const;
	uint32 GetTick() const;
	double GetAlpha() const { return LastAlpha; }
	double GetAverageTickMs() const;
	double GetWorstTickMs() const;
	uint64 GetStateHash() const;

private:
	struct FImpl;
	TUniquePtr<FImpl> Impl;
	double SimSeconds = 0.0;
	double Speed = 1.0;
	double LastAlpha = 0.0;
	double DisplayDelayTicks = 2.0;
	bool bHold = false;
	bool bFromSave = false;
	TArray<FIntRect> ChangedChunks;   // rail (chunks)
};
