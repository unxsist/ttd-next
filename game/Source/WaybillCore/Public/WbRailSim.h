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
#include "wb/present/pose.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"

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
	/** CargoText and BridgesText: content/cargo.wbdata and bridges.wbdata (the roster's capacities name cargoes). */
	bool LoadContent(const std::string& ObjectsText, const std::string& VehiclesText, std::string& Err, const std::string& CargoText = std::string(), const std::string& BridgesText = std::string());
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

	// ---- Presentation (any thread; const data in, plain data out) ----
	/** Builds the smooth terrain and all centre lines, junctions and structure runs of a map. */
	void BuildGeometry(const wb::Map& Map, wb::present::TrackGeometry& Out);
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
