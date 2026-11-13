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
	bool Start(const std::string& ObjectsText, const std::string& VehiclesText, const std::string& MapText, std::string& Err, const std::string& CargoText = std::string(), const std::string& BridgesText = std::string());
	/** Reads a simulation that someone else owns and steps (FWbSimBridge::AttachUi). Step() then does nothing. */
	void Attach(wb::Sim* Shared) { Owned_.reset(); Sim_ = Shared; }
	bool IsAttached() const { return Sim_ != nullptr && !Owned_; }
	bool IsRunning() const { return Sim_ != nullptr; }
	void Step(int Ticks);
	std::shared_ptr<const wb::Snapshot> Snapshot() const;

	/** A point on the track under a train, BehindM metres behind its head: position and travel direction in map metres. */
	static bool TrainPoint(const wb::Snapshot& S, wb::u32 TrainId, double BehindM, double OutPos[3], double OutDir[3]);

private:
	std::unique_ptr<wb::Sim> Owned_;   // the stand-in copy; empty when attached
	wb::Sim* Sim_ = nullptr;           // Owned_, or the bridge's
};
