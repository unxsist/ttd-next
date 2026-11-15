// The simulation's events the interface answers in the world (night 3): money arriving at a station when cargo is
// delivered there, or changes there to another line (docs/core/api.md 19.3, event CargoTransferred). The game's event
// drain (AWbRailWorld) hands each event over with one call; the interface takes them on its next frame.
#pragma once

#include "CoreMinimal.h"

namespace WbUiEvents
{
	/** One event of the simulation (wb::Event): its type number and fields. Game thread. */
	WAYBILL_API void Push(uint8 Type, uint32 A, uint32 B, uint32 C, uint32 D, int64 Value);
	struct FEvent { uint8 Type = 0; uint32 A = 0, B = 0, C = 0, D = 0; int64 Value = 0; };
	/** Everything pushed since the last call. */
	WAYBILL_API void Drain(TArray<FEvent>& Out);
	/** The first arrivals since the last call (FirstArrival, 81): the subsystem words them with the snapshot. */
	WAYBILL_API void DrainNews(TArray<FEvent>& Out);
}
