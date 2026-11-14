// Overhead wires along electrified track (docs/core/api.md 17.3: wired and high-speed track kinds).
//
// Worked out from the core's track centre lines whenever the track changes: along every stretch whose tiles are wired
// (or relaid for high speed), a mast stands beside the track every 45 m on the straight and closer in curves, and the
// contact wire runs from mast to mast as a straight chord 5.5 m over the rails, staggered left and right of the centre
// as real overhead lines are, with the messenger wire 1.2 m above it. In a tunnel the wires run on without masts.
//
// Until the track artist's overhead line kit is imported, masts and wires are drawn as plain steel-grey stand-ins
// (thin boxes); each piece switches to its kit mesh by id once that exists.
#pragma once

#include "CoreMinimal.h"
#include "WbInstanceChunks.h"

class AActor;
namespace wb { class Map; namespace present { struct TrackGeometry; } }

class WAYBILL_API FWbWires
{
public:
	/** Everything again from the track (cheap; only chunks that changed are written). */
	void Build(AActor* Owner, const wb::Map& Map, const wb::present::TrackGeometry& Geometry);
	int32 NumMasts() const { return Masts; }
	double WiredMetres() const { return Wired; }

private:
	FWbInstanceChunks Chunks;
	int32 Masts = 0;
	double Wired = 0.0;
};
