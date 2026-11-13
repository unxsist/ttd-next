// STAND-IN: the interface's own door into the simulation core, until the game owns one simulation.
//
// The core exports nothing by itself and editor builds put every module in its own DLL, so the
// interface (in the Waybill module) cannot call wb::Sim directly. This exported shell owns a wb::Sim,
// loads the content and a map, steps it, and hands out immutable snapshots. The interface's view-models
// are filled from those snapshots only (FWbUiSimFeed), so the day the game hosts the simulation itself
// the feed is pointed at that snapshot and this class is deleted (docs/spikes/06-ui.md, "What the
// interface needs from the simulation thread").
//
// Plain C++: standard library and core types only.
#pragma once

#include <memory>
#include <string>

#if defined(WB_CORE_IN_UNREAL)
#include "HAL/Platform.h"   // DLLEXPORT, which WAYBILLCORE_API expands to
#endif

#include "wb/api.h"

#if !defined(WAYBILLCORE_API)
#define WAYBILLCORE_API
#endif

class WAYBILLCORE_API FWbUiSimHost
{
public:
	FWbUiSimHost();
	~FWbUiSimHost();

	/** Loads the object registry, the vehicle roster and a map (the text of the files in content/). */
	bool Start(const std::string& ObjectsText, const std::string& VehiclesText, const std::string& MapText, std::string& Err);
	bool IsRunning() const { return Sim_ != nullptr; }
	void Step(int Ticks);
	std::shared_ptr<const wb::Snapshot> Snapshot() const;

	/** A point on the track under a train, BehindM metres behind its head: position and travel direction in map metres. */
	static bool TrainPoint(const wb::Snapshot& S, wb::u32 TrainId, double BehindM, double OutPos[3], double OutDir[3]);

private:
	std::unique_ptr<wb::Sim> Sim_;
};
