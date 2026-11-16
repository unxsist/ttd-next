// Everything that stands along the track: the structures that follow it (viaduct, tunnel
// portals, platforms, canopies) and the lineside furniture (signals, buffer stops, the water
// crane, telegraph poles, mileposts, point levers).
#pragma once

#include "CoreMinimal.h"
#include <vector>
#include "WbObjects.h"
#include "WbRailAssets.h"
#include "WbRailSite.h"
#include "WbRailTrack.h"
#include "WbTrainRender.h"

class AActor;
class UInstancedStaticMeshComponent;

class WAYBILL_API FWbLineside
{
public:
	struct FStats { int32 Instances = 0, Components = 0, Signals = 0; };

	/**
	 * Site: the drawn land and water (WbRailSite.h). Every bridge is chosen by its clearance over them.
	 * Placed: object types the map already places itself (they are drawn by the game's object renderer, not again here).
	 * Everything laid is also handed to the site-fit check (GetFit()); the caller adds what the map places and runs it.
	 */
	void Build(AActor* Owner, const wb::Map& Map, const wb::present::TrackGeometry& Geometry, const FWbRailTrack& Track, const TSet<FName>& Placed, const FWbSite& Site, const wb::Map* Older = nullptr);
	FWbSiteFit& GetFit() { return Fit; }
	/** Moves the signal arms: a signal clears for a train that is about to pass it and goes back when it has. */
	void Update(const FWbTrainRender& Trains, double DeltaSeconds);
	/**
	 * Path signals (docs/core/api.md, 15.1). bPathSignals: the map runs on station blocks and path signals, so the
	 * signals drawn are the simulation's own (Tile::signals), each at the exit node of its directed piece, and no
	 * starter is put at a platform's end for show. SetClearSignals: the ones that show clear this tick
	 * (Snapshot::clear_signals); every other one shows stop.
	 */
	bool bPathSignals = false;
	void SetClearSignals(const std::vector<wb::PieceRef>& Clear);
	/**
	 * The signals a map places itself are drawn by the game's object renderer (AWbObjects), which poses
	 * their arms; this says where each arm should be: off for a train that is coming and moving (or about
	 * to), back on once it has passed. The map does not say which direction a signal governs, so a train
	 * from either side clears it. (When the core has signals, their aspects come from the snapshot.)
	 */
	void DriveMapSignals(TArray<AWbObjects::FMovingPart>& Parts, const FWbTrainRender& Trains) const;
	void OnWhistle(uint32 TrainId) { Whistled.Add(TrainId, 6.0f); }
	const FStats& GetStats() const { return Stats; }

	/**
	 * How far in from a tunnel's end the portal face stands. The core says where the cutting ends; the land's
	 * mesh closes the cutting with a short slope just before that, so the face stands 2.5 m forward of it.
	 */
	static double PortalInset(double CorePortalM) { return FMath::Max(CorePortalM - 2.5, 0.5); }

private:
	/** perf-cpu: the tiles any of Build's passes looks at (track, a station, signals, a depot, a road deck), per map chunk,
	 *  scanned again only in the chunks that changed since Older (the five passes over all 16.7 million tiles of the
	 *  32 km region were a quarter of a second at every piece of track placed). Interesting: all of them, in tile order. */
	TArray<TArray<FIntPoint>> ChunkTiles;
	TArray<FIntPoint> Interesting;
	bool bPlansLogged = false;   // perf-cpu: the bridges' plans are logged on the first build only
	int32 TilesW = 0, TilesH = 0;
public:
	void RefreshTiles(const wb::Map& Map, const wb::Map* Older);
	const TArray<FIntPoint>& GetRailTiles() const { return Interesting; }
private:

	struct FSignal
	{
		FWbRailFrame Frame;                   // the post
		FVector Dir = FVector::ForwardVector; // the direction of travel it governs
		FVector ArmAt = FVector(0, -0.17, 5.75);
		double ClearDeg = -50.0;
		double Angle = 0.0, Rate = 0.0;       // degrees, degrees per second
		uint32 Ref = 0xFFFFFFFFu;             // a path signal: its directed piece (wb::PieceRef); else a starter for show
	};
	bool AddPathSignal(const FVector& TrackPoint, const FVector& TravelDir, uint32 Ref, const FWbSite& Site);
	TSet<uint32> ClearNow;                    // path signals showing clear
	TMap<uint32, FVector2D> ArmWas;           // a path signal's arm (angle, rate) carried over a rebuild
	/**
	 * Station: the station that draws it (it must then stay on that station's tiles). bStands: it stands on the ground.
	 * GroundAbove: where the ground or water it stands in is, metres above its origin, for its weathering (a bridge
	 * piece's origin is at the deck); below -500 when its origin is on the ground, as most things' is.
	 */
	void Add(FName Mesh, const FWbRailFrame& Frame, bool bMirror = false, uint16 Station = 0, bool bStands = false, float GroundAbove = -1000.0f);
	/** Furniture that is only placed where it fits: clear of every track, not in water, not inside a platform. */
	bool AddIfItFits(FName Mesh, const FWbRailFrame& Frame, const FWbSite& Site);
	bool AddSignal(const FVector& TrackPoint, const FVector& TravelDir, const FWbSite& Site);
	void Flush(AActor* Owner);

	TMap<FName, TArray<FTransform>> Batches;
	TMap<FName, TArray<float>> BatchGround;   // per instance: FWbWeatherInstance::Ground
	TSet<FName> Skip;
	FWbSiteFit Fit;
	FWbInstanceChunks Chunks;   // everything that stands still, by chunk of the map: a change redraws only where it is
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Components;   // what moves (the signal arms)
	TArray<FSignal> Signals;
	TWeakObjectPtr<UInstancedStaticMeshComponent> Arms;
	TMap<uint32, float> Whistled;
	FStats Stats;
};
