// The interface's door to the simulation: company, calendar, and the names of lines, stations and
// vehicle types, read from wb::Sim's immutable snapshot.
//
// On the game's map it is a reader of the one simulation, the bridge's (FWbSimBridge::AttachUi): it
// owns nothing and steps nothing. Only where there is no bridge (the asset gallery, the stand-in map)
// does Start() load a copy of its own, which the interface then steps itself.
// Train positions, speeds and states on screen come from the bridge's poses (WbUiSubsystem.cpp).
// What is still missing is listed in docs/spikes/06-ui.md ("What the interface needs").
//
// Plain C++: standard library and core types only.
#pragma once

#include <memory>
#include <string>
#include <vector>

#if defined(WB_CORE_IN_UNREAL)
#include "HAL/Platform.h"   // DLLEXPORT, which WAYBILLCORE_API expands to
#endif

#include "wb/api.h"
#include "wb/demand.h"
#include "wb/present/farfield.h"
#include "wb/tool.h"

#if !defined(WAYBILLCORE_API)
#define WAYBILLCORE_API
#endif

class WAYBILLCORE_API FWbUiSimHost
{
public:
	FWbUiSimHost();
	~FWbUiSimHost();

	/** Loads the object registry, the vehicle roster and a map (the text of the files in content/). */
	/** Read: how one content file is read (WbReadContentFile; the core knows the files and their order). */
	bool Start(wb::ContentReadFn Read, void* User, const std::string& MapText, std::string& Err);
	/** Reads a simulation that someone else owns and steps (FWbSimBridge::AttachUi). Step() then does nothing. */
	void Attach(wb::Sim* Shared) { Owned_.reset(); Sim_ = Shared; }
	bool IsAttached() const { return Sim_ != nullptr && !Owned_; }
	bool IsRunning() const { return Sim_ != nullptr; }
	void Step(int Ticks);
	std::shared_ptr<const wb::Snapshot> Snapshot() const;

	// ---- Playing (slice 1): everything the player does is a command (docs/core/api.md, section 14) ----
	/** What the command would build and cost, and every problem it has. Changes nothing. */
	wb::Plan Plan(const wb::Command& Command) const;
	/** Hands the command to the simulation; it applies at the start of its next tick. */
	void Submit(const wb::Command& Command);
	/** Night 4 (build-core 25.14): trains crash where no signal protects them (on) or never (off), the world's signalling kept. */
	void SetCrashes(bool bOn);
	/** The whole game as bytes, and back (the simulation must not be stepping: the caller holds the game). */
	bool Save(std::vector<wb::u8>& Out) const;
	/** The simulation's sentence for a refusal (wb::err_text; the core's own functions are not exported from this module). */
	static const char* ErrText(wb::Err Code);
	/** The core's plain sentence for a refusal, with its numbers (wb::why_problem). */
	static std::string WhyProblem(const wb::PlanProblem& Problem);
	/** The core's sentence for what a train is doing or why it stands (wb::why_train), and how it names a train there. */
	static std::string WhyTrain(const wb::Snapshot& S, wb::u32 TrainId);
	static std::string TrainName(const wb::Snapshot& S, wb::u32 TrainId);
	// Night 3, destinations (docs/core/api.md 19.3): a place's name, the sentences of a flow and of a waiting group, and
	// where a place's centre is (map metres; false when it has none).
	static std::string PlaceName(const wb::Snapshot& S, wb::PlaceRef P);
	static std::string WhyFlow(const wb::Snapshot& S, const wb::FlowView& F);
	static std::string WhyWaiting(const wb::Snapshot& S, wb::u32 StationId, wb::u8 Cargo, const wb::WaitingGroup& G);
	static bool PlaceCentre(const wb::Snapshot& S, wb::PlaceRef P, double& OutX, double& OutY);
	/** Night 3 (big maps): the map's objects by tile chunk, brought up to date with a newer map (only changed chunks are read). */
	static void UpdateObjectChunks(wb::present::ObjectChunks& Chunks, const wb::Map& Map);
	/** The news line of a first arrival (event FirstArrival, 81). */
	static std::string NewsFirstArrival(const wb::Snapshot& S, const wb::Event& E);
	/**
	 * Night 4 (a lost train): where the track breaks between a train and the station it cannot reach. Searches the track
	 * from the train and from the station's platforms (both ways along every piece) and returns the nearest pair of loose
	 * ends, one of each, as the middle between them in map metres. False when the train is unknown, when either side has
	 * no loose end, or when the two already join (then the trouble is a signal pointing the wrong way, not a gap).
	 */
	static bool LostGap(const wb::Snapshot& S, uint32_t TrainId, double& OutX, double& OutY);
	/** Night 5 (the guide): whether track joins station A's platforms to station B's (both ways along every
	 *  piece, signals not read). False when either is not a station with track. */
	static bool StationsJoin(const wb::Snapshot& S, uint32_t StationA, uint32_t StationB);
	/**
	 * The core's building tools on the current map (wb/tool.h), for scripted games: track dragged from one
	 * point to another (map millimetres), a row of platform tiles, a depot. Each returns the command to plan and submit.
	 */
	wb::Command DragTrack(int X0Mm, int Y0Mm, int X1Mm, int Y1Mm, bool bBendLate, bool bRemove) const;
	wb::Command Platform(int TileX, int TileY, bool bNorthSouth, int Length) const;
	wb::Command Depot(int TileX, int TileY, int EntryEdge) const;

	/**
	 * The county generator (tools/mapgen/county.cpp, compiled into this module by WbUiCounty.cpp): writes the map
	 * a seed makes, for the new game screen. False when the generator finds problems with that seed (it then writes
	 * nothing). One county at a time; any thread.
	 */
	static bool MakeCounty(unsigned long long Seed, const std::string& ContentDir, const std::string& OutFile, std::string& Err, int Size = 0, int Year = 0, bool bCoast = false);

	/** A point on the track under a train, BehindM metres behind its head: position and travel direction in map metres. */
	static bool TrainPoint(const wb::Snapshot& S, wb::u32 TrainId, double BehindM, double OutPos[3], double OutDir[3]);

private:
	std::unique_ptr<wb::Sim> Owned_;   // the stand-in copy; empty when attached
	wb::Sim* Sim_ = nullptr;           // Owned_, or the bridge's
};
