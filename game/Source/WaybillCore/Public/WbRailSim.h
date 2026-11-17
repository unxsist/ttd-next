// The railway's door into the simulation core.
//
// The core (core/include/wb) exports nothing by itself, and editor builds put every module in
// its own DLL, so the renderer in the Waybill module cannot call the core's functions directly.
// This class is the exported shell that forwards the handful of calls the rail renderer needs.
// Inline members of the core's own headers (wb::Map::tile(), the structs) can be used anywhere.
//
// Two ways to use it:
//   - On the game's map it is a thin reader of the one simulation, the bridge's
//     (FWbSimBridge::AttachRail): it owns nothing, loads nothing and steps nothing; the bridge's
//     thread and clock run the world, and this hands out snapshots, geometry, poses and events.
//   - For the rail test layout and the scale spike's field (-rail=test, -rail=stress) it owns a
//     simulation of its own, built through the core's commands. There is no bridge then.
//
// Plain C++: standard library and core types only, no engine types, so the same file compiles
// on the small machine against the core's CMake build (see docs/spikes/02-track.md, "Checking the
// layout without Unreal").
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/plan.h"
#include "wb/tool.h"
#include "wb/present/pose.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"
// >>> modes (engine C, night 3): the new modes' presentation, when the core has it
#if __has_include("wb/present/ship.h")
#include "wb/present/ship.h"
#define WB_HAVE_SHIP_POSE 1
#endif
#if __has_include("wb/present/road_pose.h")
#include "wb/present/road_pose.h"
#define WB_HAVE_ROAD_POSE 1
#endif
#if __has_include("wb/present/road_geom.h")
#include "wb/present/road_geom.h"
#define WB_HAVE_ROAD_GEOM 1   // roads-engine: roads in eight directions (docs/core/api.md 24)
#endif
#if __has_include("wb/present/air.h")
#include "wb/present/air.h"
#define WB_HAVE_AIR_POSE 1
#endif
// <<< modes

// Unreal's build tool defines WAYBILLCORE_API as DLLEXPORT or DLLIMPORT, but those two are engine
// macros and WbRailSim.cpp includes no engine header (the same shim as WbStandInMap.h).
#if !defined(WAYBILLCORE_API)
#define WAYBILLCORE_API
#elif defined(_MSC_VER) && !defined(DLLEXPORT)
#define DLLEXPORT __declspec(dllexport)
#define DLLIMPORT __declspec(dllimport)
#endif

/** Geometry of one vehicle type as the art sidecar states it (millimetres from the vehicle front). */
struct FWbRailVehiclePatch
{
	std::string Id;               // vehicle id in content/vehicles.wbveh
	std::string Asset;            // asset id of the body mesh
	int LengthMm = 0;
	int GuideFrontMm = 0;
	int GuideRearMm = 0;
	std::vector<wb::BogieDef> Bogies;
	std::vector<wb::AxleDef> Axles;
};

/** Somewhere worth pointing a camera at. Map metres. */
struct FWbRailPoi
{
	std::string Kind;   // station, junction, viaduct, tunnel_west, tunnel_east, curve_tight, gradient, siding_end
	double X = 0, Y = 0, Z = 0;
	double Bearing = 0;  // compass direction of the track there (degrees)
};

class WAYBILLCORE_API FWbRailSim
{
public:
	FWbRailSim();
	~FWbRailSim();

	// ---- Content (before a world exists) ----
	/** Read: how one content file is read (WbReadContentFile; the core knows the files and their order). */
	bool LoadContent(wb::ContentReadFn Read, void* User, std::string& Err);
	/** Overrides a vehicle's geometry with what the art was built to. Unknown ids are ignored. */
	void PatchVehicle(const FWbRailVehiclePatch& Patch);
	void FinishContent();
	const wb::Content& Content() const { return *Content_; }
	/** The roster while it can still be patched (between LoadContent and FinishContent). */
	const wb::Content* PendingContent() const { return Building_.get(); }
	/** Milliseconds the last Step() took, per tick (for the scale spike). */
	double LastStepMs() const { return LastStepMs_; }

	// ---- Worlds ----
	/** The test layout: a loop with a station, points, sidings, gradients, a viaduct and a tunnel. */
	bool BuildTestLayout(bool bSecondTrainRuns, std::string& Err);
	/** Spike 3: Trains small loops, one train of ten vehicles on each. */
	bool BuildStressLayout(int Trains, std::string& Err);
	bool LoadMapText(const std::string& Text, std::string& Err);
	/**
	 * Reads a simulation that someone else owns and steps (the game's: FWbSimBridge::AttachRail).
	 * Nothing here loads or builds a world then; Step is only for a warp before the
	 * clock starts.
	 */
	void Attach(wb::Sim* Shared, wb::ContentPtr SharedContent);
	bool IsAttached() const { return Sim_ != nullptr && !Owned_; }
	const std::vector<FWbRailPoi>& Pois() const { return Pois_; }
	/** The train the cameras care about (the express), or wb::kNoId. */
	wb::u32 HeroTrain() const { return HeroTrain_; }

	// ---- Running ----
	void Step(int Ticks);   // simulation thread
	std::shared_ptr<const wb::Snapshot> Snapshot() const;
	void DrainEvents(std::vector<wb::Event>& Out);

	// ---- Building (any thread): the core's tools, plans and commands, forwarded (docs/core/api.md, section 14) ----
	wb::tool::Node NearestNode(int XMm, int YMm) const;
	wb::Command DragTrack(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options, wb::tool::Node* Reached = nullptr) const;
	/** build-lead: the track drag that finds a way round what is in the dogleg's way (build-core, docs/core/api.md 25). */
	wb::Command RouteTrack(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options, wb::tool::Node* Reached = nullptr) const;
	wb::Command DragRemove(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options) const;
	/** Engine A (night 3): the core's road drag from tile to tile, one corner at most (wb::tool::drag_road, docs/core/api.md 20.2). */
	wb::Command DragRoad(const wb::Map& Map, int AX, int AY, int BX, int BY, bool bBendLate, int Cls, bool bRoute = true) const;
	/** Engine A (night 3): a stop where the pointer is, the way a player means it (wb::tool::road_stop, api.md 20): on a road a
	 *  drive-through stop, on free land a bay facing the road (nearest the pointer, map mm). */
	wb::Command RoadStop(const wb::Map& Map, int X, int Y, bool bLorry, int XMm, int YMm) const;
	/** Engine A (night 3): a road depot at (X, Y), its door to the road beside it (wb::tool::road_depot). */
	wb::Command RoadDepot(const wb::Map& Map, int X, int Y, int XMm, int YMm) const;
	/** Engine A (night 3): the same route taken up (the company's own arms; wb::tool::drag_road_remove). */
	wb::Command DragRoadRemove(const wb::Map& Map, int AX, int AY, int BX, int BY) const;
	/** build-lead: the road drag node to node in eight headings with curves (roads-core, docs/core/api.md 24.4). */
	wb::Command DragRoadNodes(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, bool bBendLate, int Cls, wb::tool::Node* Reached = nullptr) const;
	/** Engine A (night 3): the core's waterway drag, a straight run or an L that climbs through its own locks (wb::tool::drag_waterway, docs/core/api.md 22.2). */
	wb::Command DragCanal(const wb::Map& Map, int X0, int Y0, int X1, int Y1, bool bBendLate) const;
	/** Engine A (night 3): the best lock through or next to a tile, or an empty command (wb::tool::suggest_lock, 22.3). */
	wb::Command SuggestLock(const wb::Map& Map, int X, int Y) const;
	/** rail (the decades): the track along a drag's route converted to a kind (wb::tool::rail_along, api.md 17.3). */
	wb::Command RailAlong(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, wb::u8 Kind) const;
	// rail (chunks, the decades): the core's functions the game module calls (the core is compiled into this module and
	// exports nothing itself): which chunks changed (docs/core/api.md 12.1), and how busy the roads are (17.7).
	static bool ChunkUnchanged(const wb::Map& Now, const wb::Map& Older, wb::i32 CX, wb::i32 CY);
	/** perf-cpu: the smooth ground (GroundHeight, BuildGeometry's) worked out again round one map chunk from Map (the chunks
	 *  that changed, a few a frame); false when the map is not the one it was built for in size. */
	bool RefreshTerrainChunk(const wb::Map& Map, wb::i32 CX, wb::i32 CY);
	/** perf-cpu: the track's geometry only (the smooth ground as it is: nothing may change it meanwhile), safe on a worker. */
	void BuildTrackGeometry(const wb::Map& Map, wb::present::TrackGeometry& Out, const std::vector<wb::u32>* RailTiles) const;
	static void RoadTraffic(const wb::Snapshot& Snapshot, std::vector<wb::u16>& PerTile);
	static wb::i32 MotorSharePermille(wb::i32 Year);
	/** rail (the decades): a big curve's arc for the ghost (docs/core/api.md 8.1, present::curve_line). */
	static bool CurveLine(const wb::Map& Map, const wb::TrackCurve& Curve, double StepM, std::vector<wb::present::Vec2>& Out);
	// >>> modes (engine C, night 3): the new modes' poses, through this module (docs/core/api.md 20.3, 22.5)
#ifdef WB_HAVE_SHIP_POSE
	static void PoseShip(const wb::Map& Map, const wb::Content& Content, const wb::present::ShipView& View, double Alpha, wb::present::ShipPose& Out);
	static void PoseLock(const wb::present::LockView& View, double Alpha, wb::present::LockPose& Out);
#endif
#ifdef WB_HAVE_AIR_POSE
	static void PoseAircraft(const wb::present::AircraftView& View, double Alpha, wb::present::AircraftPose& Out);
	static void AirportDraw(const wb::Content& Content, const wb::present::AirportView& View, wb::present::AirportDraw& Out);
#endif
#ifdef WB_HAVE_ROAD_GEOM
	// roads-engine: the road's geometry and its lanes, for drawing roads and driving the town's traffic (api.md 24.3)
	static void BuildRoadGeometry(const wb::Map& Map, wb::i32 X0, wb::i32 Y0, wb::i32 X1, wb::i32 Y1, wb::present::RoadGeometry& Out, double StepM);
	static void RoadLaneAt(const wb::Map& Map, const wb::RoadStep& Step, double AlongMm, double LaneM, wb::present::RoadLanePoint& Out);
	static void RoadNextSteps(const wb::Map& Map, const wb::RoadStep& From, wb::present::RoadStepList& Out);
	static void RoadFillStep(const wb::Map& Map, const wb::RoadStep* Prev, wb::RoadStep& Step, const wb::RoadStep* Next, wb::i32 LaneMm);
	static bool RoadMovementsConflict(wb::u16 Road, wb::u8 EntryA, wb::u8 ExitA, wb::u8 EntryB, wb::u8 ExitB);
	static double RoadLaneOffsetM(wb::u8 Surface, wb::u8 Cls, wb::i32 Year);
	// night5 roads tool: a junction's kind (0 none, 1 small, 2 lights, 3 roundabout) and a roundabout step's lane length (-1: not one)
	static wb::i32 RoadJunctionKind(const wb::Map& Map, wb::i32 X, wb::i32 Y);
	static double RoadRoundaboutLenM(const wb::Map& Map, const wb::RoadStep& Step, double LaneM);
#endif
#ifdef WB_HAVE_ROAD_POSE
	static void PoseRoadVehicle(const wb::Map& Map, const wb::Content& Content, const wb::present::RoadVehicleView& View, double Alpha, wb::present::RoadVehiclePose& Out);
	static void RoadPlace(const wb::Map& Map, const wb::present::RoadVehicleView& View, double Alpha, double BehindM, wb::present::RoadPlace& Out);
#endif
	// <<< modes
	wb::Command Platform(const wb::Map& Map, int X, int Y, wb::Axis Axis, int Length, wb::u32 Station = wb::kNoId) const;
	/** build-lead: a platform as long as the longest train (build-core, docs/core/api.md 25.9), centred where pointed. */
	/** build-lead: the signal a click puts on the track (build-core, docs/core/api.md 25.10), and a row along the track between two. */
	/** build-lead: a drag that joins track within a tile of its end (build-core 25.11), and a passing loop beside a line. */
	wb::Command DragJoin(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, const wb::tool::DragOptions& Options, wb::tool::Node* End = nullptr) const;
	wb::Command PassingLoop(const wb::Map& Map, wb::PieceRef A, wb::PieceRef B, bool bLeft, const wb::tool::DragOptions& Options, std::string* Why = nullptr) const;
	// Night 5 (track): a second track beside a line, no points (wb::tool::parallel_track); the stations along a line (slots).
	wb::Command ParallelTrack(const wb::Map& Map, wb::PieceRef A, wb::PieceRef B, bool bLeft, const wb::tool::DragOptions& Options, std::string* Why = nullptr) const;
	std::vector<wb::u32> StationsAlong(const wb::Map& Map, int X, int Y) const;
	/** build-lead: a depot whose door faces the nearest track, with the stub that joins it (build-core 25.13). */
	wb::tool::DepotPick DepotFacing(const wb::Map& Map, int X, int Y, wb::Edge PointerEdge) const;
	wb::tool::SignalPick SignalAt(const wb::Map& Map, int XMm, int YMm, bool bBoth) const;
	wb::Command SignalsBetween(const wb::Map& Map, const wb::tool::SignalPick& From, const wb::tool::SignalPick& To, int Spacing, bool bBoth) const;
	wb::Command PlatformFor(const wb::Map& Map, int X, int Y, wb::Axis Axis, int LongestTrainMm) const;
	wb::Command Depot(const wb::Map& Map, int X, int Y, wb::Edge Entry) const;
	wb::Command LayTrack(const std::vector<wb::TrackItem>& Items) const;
	wb::Command LiftTrack(const std::vector<wb::TrackItem>& Items) const;
	void TrackItemsOf(const wb::Command& C, std::vector<wb::TrackItem>& Out) const;
	// Path signals (docs/core/api.md, 15.1)
	wb::Command SignalsAlong(const wb::Map& Map, wb::tool::Node From, wb::tool::Node To, int Spacing, bool bBoth) const;
	wb::Command SetSignals(const std::vector<wb::SignalItem>& Items) const;
	void SignalItemsOf(const wb::Command& C, std::vector<wb::SignalItem>& Out) const;
	/** How long a train can be to stand at a signal on the directed piece, millimetres (wb::tool::standing_room_mm). */
	int StandingRoomMm(const wb::Map& Map, wb::PieceRef At) const;
	/** The map's signalling rule: 0 the M1 diorama (trains keep apart by braking distance), 1 station blocks and path signals. */
	int Signalling() const;
	/**
	 * The smooth centre line along consecutive pieces (a train's reserved path), sampled every StepM metres from
	 * FromM metres into the first piece to the end of the last. Rail top is 0.45 m above the samples.
	 */
	void RouteLine(const wb::Map& Map, const wb::PathStep* Steps, size_t Count, double FromM, double StepM, std::vector<wb::present::RailSample>& Out) const;
	/** What the command would build, what it costs and every problem it has. Changes nothing. */
	wb::Plan Plan(const wb::Command& C) const;
	/** Applied by the simulation at the start of its next tick. */
	void Submit(const wb::Command& C);
	/** track (night 5): the player's "turn around" for a train (wb::cmd::turn_train, docs/mechanics/03 "Turning round"): it brakes to a
	 *  stand, changes ends and runs the other way. Plan() it first for the refusal (wb::Err::CannotTurn, wb::Err::OneWayBehind). */
	static wb::Command TurnTrain(wb::u32 Train);
	const char* ErrText(wb::Err E) const;
	/** rail (the decades): the core's whole sentence for a refusal, with its numbers (wb::why_problem). */
	static std::string WhyProblem(const wb::PlanProblem& Problem);
	/** A command by its name (wb::cmd_name: "BuildTrack", "BuyTrain", ...). False when there is no such command. */
	bool CommandByName(const std::string& Name, wb::CmdType& Out) const;

	// ---- Presentation (any thread; const data in, plain data out) ----
	/** Builds the smooth terrain and all centre lines, junctions and structure runs of a map. */
	void BuildGeometry(const wb::Map& Map, wb::present::TrackGeometry& Out, const wb::Map* Older = nullptr, const std::vector<wb::u32>* RailTiles = nullptr);   // perf-cpu: RailTiles, the tiles that may hold track (all others are not looked at)   // perf-cpu: Older = the map the ground was last built from: only its changed chunks are worked out again
	/** The core's own smooth ground (with tunnel approach cuts) of the map last given to BuildGeometry. */
	double GroundHeight(double X, double Y) const;
	double NaturalGroundHeight(double X, double Y) const;
	void PoseTrain(const wb::Map& Map, const wb::present::TrainView& View, double Alpha, wb::present::TrainPose& Out) const;
	void PosePoint(const wb::Map& Map, const wb::present::TrainView& View, double Alpha, double BehindM, wb::present::RailSample& Out) const;

private:
	bool Must(const wb::Command& C, std::string& Err, wb::CmdResult* Out = nullptr);
	bool Lay(struct FWbRailTurtle& T, int Count, std::string& Err);
	void NewWorld(int W, int H, int Level);

	std::shared_ptr<wb::Content> Building_;
	wb::ContentPtr Content_;
	std::unique_ptr<wb::Sim> Owned_;   // the rail layouts' own simulation; empty when attached
	wb::Sim* Sim_ = nullptr;           // Owned_, or the bridge's
	wb::present::Terrain Terrain_;
	std::vector<FWbRailPoi> Pois_;
	wb::u32 HeroTrain_ = wb::kNoId;
	double LastStepMs_ = 0.0;
};
