// The railway: owns the simulation the trains run in and everything drawn from it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbCamera.h"
#include "WbLineside.h"
#include "WbRailSim.h"
#include "WbRailTrack.h"
#include "WbRailWeir.h"
#include "WbSimThread.h"
#include "WbSteam.h"
#include "WbTraffic.h"
#include <atomic>
#include "WbRoadSurface.h"
#include "WbModes.h"   // modes (engine C, night 3)
#include "WbWires.h"
#include "WbRenewal.h"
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
	FName Kind;       // junction, viaduct, tunnel_west/east/south/north; the test layout adds station, curve_tight, curve_generous, gradient, siding_end
	FVector Position = FVector::ZeroVector;
	double Bearing = 0.0;
};

/**
 * One per world, spawned by the game mode.
 *
 *   CreateWorld()    before the land is built. With -rail=test it builds the rail test layout in
 *                    a simulation of its own and returns its land for the terrain to draw;
 *                    -rail=stress builds the scale spike's field of trains; otherwise nothing yet.
 *   BuildRailway()   after the land: track, structures, lineside, trains, steam; starts the clock.
 *                    Without a world of its own it reads the game's map (Hollowbrook) into the rail
 *                    simulation first. -rail=off: no railway.
 *
 * One simulation: on the game's map the railway is a reader of the bridge's (FWbSimBridge::AttachRail).
 * The bridge's thread steps the world and the game mode moves its clock; this actor takes the
 * snapshot, the track geometry and the events from it and never steps anything. Only the rail
 * layouts (-rail=test, -rail=stress), which have no bridge, run a simulation and a clock here.
 *
 * Command line: -rail=map|test|stress|off  -railtrains=<n>  -railwarp=<seconds>  -railshot=<name>
 *               -railspeed=<x> (or the game's -speed=)  -railgoods (test layout: the goods runs too)
 *               -railscript=<file>  commands at given moments of game time, one a line:
 *                   <seconds> <CommandName> <a0> <a1> ... [ext <v> <v> ...]      (names: wb::cmd_name)
 *               each is planned first and its problems are logged; for tests and for start scripts. A number may
 *               be $line, $station0, $station1, $depot0 (ids as they are when the command runs; $line is the
 *               newest line) or veh:<vehicle id> (its index in the roster).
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

	/** OutCoreHeight: the simulation's own smooth ground for the land to follow (set when a land is returned for the test layout). */
	TSharedPtr<FWbMapData> CreateWorld(TFunction<double(double, double)>& OutCoreHeight);
	/**
	 * GameSim: the game's simulation (the map the game loaded), read when CreateWorld() made no
	 * world of its own; null when there is none. Call before the bridge is started.
	 * True when a railway with trains is now drawn.
	 */
	bool BuildRailway(class FWbSimBridge* GameSim);

	bool GetVehicle(uint32 TrainId, int32 VehicleIndex, FWbRailVehicleInfo& Out) const;
	uint32 GetHeroTrain() const;
	TArray<FWbRailPoiInfo> GetPointsOfInterest() const;
	int32 AddChimneySmoke(const FVector& MapPos, float Strength = 1.0f) { return Steam.AddChimney(MapPos, Strength); }
	/** Engine A: construction dust where the build tool lays or lifts a piece. */
	void BuildDust(const FVector& MapPos, float Strength = 1.0f) { Steam.Dust(MapPos - WbRail::Origin(), Strength); }   // puffs live in rail space
	/** Seconds of game time the railway has run. */
	double GetSimSeconds() const { return SimSeconds; }
	/** The railway's door into the simulation (the core's tools, plans and commands): for the build tools. Null without a railway. */
	FWbRailSim* GetRailSim() const { return Sim.Get(); }
	/**
	 * The vehicle a ray meets first (map metres, unit direction): which train, which of its vehicles (0 = the
	 * front) and how far along the ray. For picking under the cursor.
	 */
	bool PickTrain(const FVector& Origin, const FVector& Dir, uint32& OutTrain, int32& OutVehicle, double& OutDist) const;
	/** What the site-fit check found when the railway was last built (WbRailSite.h): 0 on a map that is fit to ship. */
	int32 GetSiteProblems() const { return SiteProblems; }

	// ---- look (the film's director): the express's lap clock and trains by number ----
	/** Vehicle VehicleIndex of the TrainIndex-th train (0 = the express), this frame. */
	bool GetTrainVehicle(int32 TrainIndex, int32 VehicleIndex, FWbRailVehicleInfo& Out) const;
	/** Seconds since the express last started from its platform (the "T" of docs/core/hollowbrook.md); -1 before its first start or when unknown. */
	double GetLapSeconds() const;
	/**
	 * Runs the railway forward (never back) to the next moment the lap clock reads LapSeconds
	 * (negative: that long before a start, while the express stands at the platform), and rebuilds
	 * the steam and smoke as if the time had passed. For hard cuts in the film.
	 */
	void WarpToLap(double LapSeconds);
	/** The same for a moment of game time: seconds since the map was loaded (never back). For a railway laid after the game began. */
	void WarpToClock(double GameSeconds);

	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// >>> sound: what the ear needs of the railway (Audio/WbAudio.cpp)
	const FWbTrainRender& GetTrainRender() const { return Trains; }
	const wb::present::TrackGeometry* GetTrackGeometry() const { return bHaveGeometry ? &Geometry : nullptr; }
	uint32 GetTrackRevision() const { return BuiltTrackRevision; }
	/** A whistle the sound decided on (before a viaduct): the plume and the lineside's answer, as for the simulation's. */
	void WhistleFx(uint32 TrainId) { Steam.Whistle(TrainId); Lineside.OnWhistle(TrainId); }
	/** audio (night 4): the other modes as the screen poses them this frame (map metres). */
	const TArray<FWbShipView>& GetSoundShips() const { return Modes.ShipViews; }
	const TArray<FWbAircraftView>& GetSoundAircraft() const { return Modes.AircraftViews; }
	const FWbTraffic& GetSoundTraffic() const { return Traffic; }
	// <<< sound

private:
	TSharedRef<FWbMapData> MakeLand(const wb::Map& Map) const;
	TSharedRef<FWbMapData> MakeFlatLand(int32 Level) const;
	void RebuildFromMap(const wb::Snapshot& Snapshot);
	// perf-cpu: after a change of the track its geometry (0.09 s on the region) is built on a worker; the rest of the rebuild
	// follows when it is done (the old track shows meanwhile). The smooth ground does not follow the map while it runs.
	struct FGeoJob { std::shared_ptr<const wb::Snapshot> Snap; std::vector<wb::u32> Tiles; wb::present::TrackGeometry Geo; std::atomic<bool> bDone { false }; };
	TSharedPtr<FGeoJob, ESPMode::ThreadSafe> GeoJob;
	wb::present::TrackGeometry* PreGeometry = nullptr;   // set while RebuildFromMap takes a job's geometry
	/** Which tiles the track changed on since the railway was last built, told to the land (AWbTerrain::OnTilesChanged). */
	void TellLand(const wb::Map& Map);
	/** Trees, bushes, hedges and fences that stand in track laid since the last build are taken out of sight (AWbObjects::HideWhere). */
	void ClearTheWay();
	TArray<FIntPoint> ChangedTiles;   // what TellLand found, for ClearTheWay
	bool LoadContent(bool bFitToSidecars);
	void BuildBoreDarkness();
	void PaveRoadBridges();
	bool EvaluateShot(double Time, FWbCamPose& Out);
	void WriteReport() const;

	TUniquePtr<FWbRailSim> Sim;
	class FWbSimBridge* Bridge = nullptr;
	TMap<uint32, int32> WreckSmoke;   // vehicles-engine (night 4): a crashed train's smoke (steam chimney handle by train id)   // the game's simulation when this railway reads it (then SimThread stays idle)
	FWbSimThread SimThread;
	wb::present::TrackGeometry Geometry;
	FWbRailTrack Track;
	FWbLineside Lineside;
	FWbWeirWater Weir;   // the water falling over the weirs the map places
	FWbTrainRender Trains;
	FWbSteam Steam;
	FWbTraffic Traffic;       // the decades: ambient road traffic (WbTraffic.h)
	FWbModes Modes;           // modes (engine C, night 3): ships, aircraft, the player's road vehicles (WbModes.h)
	bool bModes = false;
	bool bTraffic = false;
	FWbRoadKit RoadKit;       // the decades: the era's road modules on the road net (WbRoads.h)
	FWbRoadSurface RoadSurface;   // roads-engine: the road surfaces as geometry along the centre lines (tune roads.surface)
	bool bSurfaceSeen = false;
	FWbWires Wires;           // the decades: overhead wires along wired and high-speed track (WbWires.h)
	FWbRenewal Renewal;       // the decades: buildings replaced in stages you can watch (WbRenewal.h)
	/** The decades: the air and the grade follow the year (docs/art/eras.md 7.8), through the look's own tunes. */
	void ApplyEraLook(int32 Year);
	int32 EraLookBand = -1;
	int32 EraLookYear = -1;   // colour: the year last published to the materials (wx.year: repainted surfaces follow it)
	double MemReportClock = 0.0;     // rail (the decades): seconds of play, for debug.memreport_at
	bool bMemReported = false;
	TArray<float> EraLookBase;   // colour: the tuned look (Brick and Steam) the eras are told relative to
	int32 RoadKitBand = -1;   // the stretch of years the kit was laid for (the surfaces and lamps change at its ends)
	std::shared_ptr<const wb::MapSnapshot> RoadsSeen;   // rail (chunks): the map whose roads the traffic and the kit show
	bool TrackKitSwift = false;   // rail (the decades): the track was last laid with the 2045 guideway kit
	/** rail (chunks): true when a road differs between the two maps, in the chunks that changed (docs/core/api.md 12.1). */
	/** rail (chunks): the road tiles that differ between two maps (their road, or the track or formation under one). */
	static bool RoadsDiffer(const wb::Map& Now, const wb::Map& Old, TSet<FIntPoint>& OutChanged);

	// What the railway was last built from, to see what a change touched; and what the map places by the line
	// (for the site check), gathered once per state of the land instead of from every object at every change.
	std::shared_ptr<const wb::MapSnapshot> BuiltMap;
	// perf-cpu: the simulation's smooth ground follows the map a few chunks a frame (the towns change dozens a second);
	// at a change of the track only what is left is worked out (it was all of it since the last change: 0.22 s).
	// TerrainSeen: the newest map whose changed chunks are in TerrainDirty (or already worked out).
	std::shared_ptr<const wb::MapSnapshot> TerrainSeen;
	TSet<int32> TerrainDirty;
	void FollowTerrain(const std::shared_ptr<const wb::MapSnapshot>& Now, double BudgetMs);
	struct FPlacedThing { FName Id; FWbRailFrame Frame; bool bStands = false; };
	TArray<FPlacedThing> PlacedThings;
	TSet<FName> PlacedTypes;
	uint32 PlacedLandRevision = 0xFFFFFFFFu;
	bool bSceneryBuilt = false;   // the weir's water and the road bridges' paving: once

	// -railscript: commands waiting for their moment
	struct FScriptLine { double Seconds = 0.0; wb::Command Command; FString Text; TArray<FString> Tokens; bool bReady = false; };
	TArray<FScriptLine> Script;
	int32 ScriptNext = 0;
	void LoadScript(const FString& Path);
	void RunScript();
public:
	/** trains (night 5): one -railscript line (without its time) run now, e.g. from a shot list's "at <t> cmd wb.Script SendToDepot $train3 -1". */
	void ScriptNow(const FString& Line);
private:

	TArray<TWeakObjectPtr<class UStaticMeshComponent>> BorePanels;
	TWeakObjectPtr<class AWbObjects> MapObjects;   // the game's object renderer: it draws the signals a map places

	FString Mode;
	FString ShotName;
	double SimSeconds = 0.0;
	double SitesReadAt = -1.0e9;   // perf-cpu: the simulation's building sites are read a few times a second, not every frame
	int32 SitesReadCount = -1;
	double ShotSeconds = 0.0;
	double Speed = 1.0;
	int64 WarpTicks = 0;
	uint32 TickAtStart = 0;
	uint32 BuiltTrackRevision = 0xFFFFFFFFu;
	bool bBuilt = false;
	bool bHaveGeometry = false;
	bool bHoldForCapture = false;
	bool bWaitForSim = false;
	bool bTickOrderSet = false;
	FVector SmoothLook = FVector::ZeroVector;
	bool bHaveSmoothLook = false;
	bool bShotStarted = false;
	bool bChimneysLit = false;
	struct FWindingVent { int32 Handle = -1; FVector2D At = FVector2D::ZeroVector; };   // rail (industries)
	TArray<FWindingVent> WindingVents;
	uint32 IdleMonth = 0xFFFFFFFFu;
	int32 SiteProblems = 0;
	FVector ShotOrigin = FVector::ZeroVector, ShotForward = FVector::ForwardVector, ShotSide = FVector::RightVector;

	// look: when the express starts from its platform, in simulation ticks (read off a second copy of the simulation run ahead)
	void ScanLaps(const FString& MapName);
	void RunForwardTo(int64 TargetTick);
	TArray<int64> LapStarts;

	// running averages for the report
	double LogClock = 0.0;
	int32 Frames = 0;
	double SumPose = 0.0, SumPush = 0.0, SumSteam = 0.0, SumTick = 0.0, WorstTick = 0.0;
};
