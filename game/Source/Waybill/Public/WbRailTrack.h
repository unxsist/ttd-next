// Track: every centre line of the simulation drawn with the art team's straight panels, bent
// along it in the vertex shader. See docs/spikes/02-track.md for why it is done this way.
#pragma once

#include "CoreMinimal.h"
#include "WbInstanceChunks.h"
#include "WbRailAssets.h"

#include "wb/map.h"
#include "wb/present/track_geom.h"

class AActor;
class UInstancedStaticMeshComponent;
class USplineMeshComponent;

/** A centre line (or several joined end to end) with lookup by distance along it. Map metres. */
struct WAYBILL_API FWbRailCurve
{
	TArray<double> S;        // distance along the line (plan length) per point
	TArray<FVector> P;       // at the track base (the terrain surface or the deck)
	TArray<FVector> T;       // unit tangent
	TArray<float> Bank;      // radians, + leans left
	TArray<uint8> Layer;

	void Append(const wb::present::CentreLine& Line, bool bReversed = false);
	double Length() const { return S.Num() ? S.Last() : 0.0; }
	void At(double Dist, FVector& OutPos, FVector& OutTan, double& OutBank) const;
	/** Frame of a track part at Dist: +Y along the line, Z square to it (cant not applied). */
	FWbRailFrame FrameAt(double Dist) const;
	/** Signed sideways distance of a point from the line (+ = right of travel) and where along the line it is. */
	double Offset(const FVector& Point, double* OutDist = nullptr) const;
	double Heading(int32 i) const { return FMath::Atan2(T[i].Y, T[i].X); }
};

class WAYBILL_API FWbRailTrack
{
public:
	static constexpr int32 CustomFloats = 7;   // see rail_materials.py

	struct FDeadEnd
	{
		FVector Pos = FVector::ZeroVector;    // end of the rails, track base, map metres
		FVector Dir = FVector::ForwardVector; // pointing off the end
	};
	struct FTurnout
	{
		FVector Toe = FVector::ZeroVector;    // on the centre line of the straighter road, track base
		FVector Dir = FVector::ForwardVector; // from the toe toward the crossing
		bool bDivergesRight = false;
		bool bMainLine = false;               // its stem is a long plain line (worth a signal)
	};
	struct FStats
	{
		int32 Lines = 0, Junctions = 0, Instances = 0, Components = 0, SplineComponents = 0;
		int32 Changed = 0;            // components handed to the renderer again by the last build
		double Metres = 0.0, BuildMs = 0.0;
	};

	/**
	 * Builds all track of the map into instanced components owned by Owner. Called again when the track
	 * changes: everything is worked out anew, and only the chunks of the map whose instances differ are
	 * handed to the renderer again (FWbInstanceChunks). A part's random look comes from where it lies,
	 * never from its line, so a line that grows leaves the parts it already had exactly as they were.
	 */
	void Build(AActor* Owner, const wb::Map& Map, const wb::present::TrackGeometry& Geometry, const TArray<FIntPoint>* RailTiles = nullptr);   // perf-cpu: RailTiles, the tiles with track, stations and the like (FWbLineside::GetRailTiles), else all are looked at
	/** rail (the decades): the game's year: from 2040 the guideway is laid with the 2045 Swift kit. */
	void SetYear(int32 InYear) { Year = InYear; }
	static bool IsSwiftYear(int32 InYear) { return InYear >= 2040; }
	const TArray<FDeadEnd>& GetDeadEnds() const { return DeadEnds; }
	const TArray<FTurnout>& GetTurnouts() const { return Turnouts; }
	const FStats& GetStats() const { return Stats; }

	/** Adds one bent track part. Curvatures per metre, cant in radians; Length is what the part must cover (its own is PartLength). */
	void AddPart(FName Mesh, const FWbRailFrame& Frame, bool bMirror, double Kh, double Kv, double Cant0, double Cant1, double Length, double PartLength, uint32 Seed);
	/** Adds a rigid part (sleeper, chair, frog). */
	void AddRigid(FName Mesh, const FWbRailFrame& Frame, bool bMirror, uint32 Seed, const FVector& Scale = FVector::OneVector);
	/** Lays Mesh end to end along Curve between two distances, bent to it. Lateral shifts the part sideways (+ = right). */
	void LayAlong(const FWbRailCurve& Curve, double From, double To, FName Mesh, bool bMirror, double PartLength, uint32 Seed, bool bVary = false);

private:
	struct FRun { int32 A = 0, B = 0; double K = 0.0; uint8 Variant = 0; };
	void BuildPlain(const FWbRailCurve& Curve, double From, double To, const wb::Map& Map, uint32 Seed);
	bool bSidingLine = false;        // the line being laid ends at a buffer stop
	bool bHaveSidingPanel = false;   // track_panel_siding_2m is imported
	bool bHaveFrog26 = false;        // track_frog_26 is imported
	void BuildJunction(const wb::Map& Map, const wb::present::TrackGeometry& Geometry, const wb::present::Junction& Junction, TMap<int32, FVector2D>& Trim);
	uint8 VariantAt(const wb::Map& Map, const FVector& Mid, const FVector& Tan, uint8 LayerA, uint8 LayerB) const;
	void Flush(AActor* Owner);
	void AddSplinePart(FName Mesh, const FVector& P0, const FVector& T0, const FVector& P1, const FVector& T1, double Length);

	TMap<FName, FWbRailBatch> Batches;
	FWbInstanceChunks Chunks;   // the components, owned by the actor
	// Spike 2's comparison: tune rail.technique = 1 draws every bent part as a spline mesh component instead.
	TArray<TWeakObjectPtr<USplineMeshComponent>> SplineParts;
	AActor* BuildOwner = nullptr;
	int32 Technique = 0;
	TArray<FDeadEnd> DeadEnds;
	TArray<FTurnout> Turnouts;
	TArray<wb::present::StructureRun> Tunnels;
	FStats Stats;
	int32 Year = 0;   // rail (the decades)
};
