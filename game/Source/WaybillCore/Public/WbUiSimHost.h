// STAND-IN: a second copy of the simulation that the interface reads the company, the calendar, and the
// names of lines, stations and vehicle types from, until FWbSimBridge hands those out itself.
//
// The game's simulation lives behind FWbSimBridge (WbSimBridge.h), which deliberately exposes no
// simulation types: today it gives the renderer train poses, the land and the track, and nothing a
// window needs to print. This shell loads the same content and map, is stepped at the same game speed,
// and hands out wb::Sim's immutable snapshot. Train positions, speeds and states on screen do NOT come
// from here: they come from the game's own bridge (WbUiSubsystem.cpp). Delete this class when the
// bridge has the small read-only call listed in docs/spikes/06-ui.md ("What the interface needs").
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
