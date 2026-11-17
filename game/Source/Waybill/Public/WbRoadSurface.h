// roads-engine (quality pass): the roads drawn as geometry along their centre lines, so a road runs in any heading and
// round any curve (docs/core/api.md 24.3): the carriageway draped on the land, and in towns a kerb and a raised footway
// either side; on main roads in the country a hard strip; junctions as one pad whose kerbs round the corners; dead ends
// as a turning head. Everything uses the road kit's own materials (setts, tarred and modern tarmac, earth, kerbs,
// footways, paint), so a generated piece and a kit piece look the same where both are seen.
//
// The input is plain: centre lines with samples, junctions with the ends of the roads that meet there, dead ends. It is
// filled from the simulation's road geometry (present::build_road_geometry) when the core has it, else from the road
// net of the four headings (FromNet: straight runs, the L bends as quarter arcs). Geometry is made per chunk of 32 x 32
// tiles near the camera, a few chunks a frame, and again only where the roads changed.
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

#include <atomic>
#include <memory>

class AActor;
class FWbRoadNet;
class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
class UMaterialInterface;
class UStaticMesh;
struct FWbRoadTile;
namespace wb { class Map; struct MapSnapshot; struct Plan; }

class WAYBILL_API FWbRoadSurface
{
public:
	/**
	 * Map metres; P.Z the road's height when on a deck. joins: Grow widens the carriageway here by that much a side (kerbs and
	 * footways move out with it), where a road meets one of another width (a class or surface change) and both ease to meet.
	 */
	struct FSample { FVector P = FVector::ZeroVector; FVector2D D = FVector2D(1, 0); double Dist = 0.0; float Grow = 0.0f; float Land = 0.0f; };   // Land: on a deck's last metres, how far it follows the land across its width
	/** joins: NextCls/NextSurface: the kind of road that goes on from its start ([0]) and its end ([1]), 0 none (or a junction). */
	struct FLine { TArray<FSample> S; uint8 Cls = 2, Surface = 3; bool bDeck = false; bool bTown = false; uint8 NextCls[2] = { 0, 0 }, NextSurface[2] = { 0, 0 }; };
	/** Where a road meets a junction: the end of its centre line (at the junction's edge), pointing out of the junction. */
	struct FArm { FVector2D P = FVector2D::ZeroVector; FVector2D Out = FVector2D(1, 0); uint8 Cls = 2, Surface = 3; bool bToJunction = false; int32 EndIndex = -1; uint8 Edge = 0; };   // EndIndex: the run end it meets (joins); Edge: the junction tile's edge (core: 0 S, 1 E, 2 N, 3 W)
	/** RoadAround: bit k set when the neighbour tile in the k-th of eight directions (0 east, anticlockwise) is road. */
	struct FJunction { FVector2D Centre = FVector2D::ZeroVector; TArray<FArm> Arms; bool bTown = false; double Reach = 4.0; uint8 RoadAround = 0;
		uint8 Kind = 0; FIntPoint Tile = FIntPoint::ZeroValue; };   // night5 roads look: Kind is the core's junction kind (0 none, 1 small, 2 lights, 3 roundabout)
	/** night5 roads look: a roundabout (docs/mechanics/14 section 9): the 24 m square round its junction tile, drawn by the chunk that has the tile. */
	struct FRound { FVector2D Centre = FVector2D::ZeroVector; uint8 Cls = 4, Surface = 3; bool bTown = false; bool bOwn = false; uint8 Arms = 15; };   // Arms: the core's edges (bit e: 0 S, 1 E, 2 N, 3 W); a T has three
	/** joins: bCourt, a town dead end among paved forecourts: paved edge to edge as a small court, not a turning circle. */
	struct FDeadEnd { FVector2D Centre = FVector2D::ZeroVector; FVector2D Out = FVector2D(1, 0); uint8 Cls = 2, Surface = 3; bool bTown = false; bool bCourt = false; };
	/** A slip road's link to or from a motorway: a lane from A to B easing sideways from one lane offset to the other. */
	struct FLink { FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector; double LaneA = 0.0, LaneB = 0.0; uint8 Cls = 3, Surface = 4; };
	/** A town tile in a block of road (a paved square, two streets side by side): paved edge to edge under the rest. */
	struct FBlock { FVector2D Min = FVector2D::ZeroVector; uint8 Cls = 2, Surface = 3; };
	struct FInput
	{
		TArray<FLine> Lines; TArray<FJunction> Junctions; TArray<FDeadEnd> Ends; TArray<FLink> Links; TArray<FBlock> Blocks; TArray<FRound> Rounds;
		// Which tiles about the chunk (one beyond each side) are road: no kerb or footway is laid toward road.
		int32 RX0 = 0, RY0 = 0, RW = 0, RH = 0; TArray<uint8> Road;
		bool RoadTile(int32 X, int32 Y) const { const int32 I = X - RX0, J = Y - RY0; return I >= 0 && J >= 0 && I < RW && J < RH && Road[J * RW + I] != 0; }
		static constexpr uint8 kChord = 4, kBlock = 8;   // flags in Road beside the class mark (1 road, 2 motorway)
		bool ChordTile(int32 X, int32 Y) const { const int32 I = X - RX0, J = Y - RY0; return I >= 0 && J >= 0 && I < RW && J < RH && (Road[J * RW + I] & kChord) != 0; }
		bool BlockTile(int32 X, int32 Y) const { const int32 I = X - RX0, J = Y - RY0; return I >= 0 && J >= 0 && I < RW && J < RH && (Road[J * RW + I] & kBlock) != 0; }
		// Which road tiles about the chunk are a town's street (a building within two tiles): only those stretches get a footway.
		TArray<uint8> Town;
		bool TownTile(int32 X, int32 Y) const { const int32 I = X - RX0, J = Y - RY0; if (Town.Num() != Road.Num()) { return true; } return I >= 0 && J >= 0 && I < RW && J < RH && Town[J * RW + I] != 0; }
		// joins (2026-11-16): the level crossings about the chunk (two tiles beyond each side): tile X, Y and Z the track's way
		// (1 north-south under a road running east-west, 2 east-west).
		TArray<FIntVector> Crossings;
	};

	/**
	 * joins (2026-11-16): how far a road rises over a level crossing at (X, Y)
	 * (map metres): to just under the rail tops across the track's bed, easing back down to the land over a few metres
	 * either side. AxisAt(TX, TY) says whether a tile is a level crossing (0 no, 1 track north-south, 2 east-west).
	 * The road surfaces and the traffic on them take the same rise.
	 */
	static double CrossingRise(double X, double Y, TFunctionRef<int32(int32 TX, int32 TY)> AxisAt);

	/**
	 * roads-core's geometry (docs/core/api.md 24.3) as input, when the core has it: runs as lines, junctions with the
	 * directions their roads come in at (a chord meets an edge at 45 degrees), dead ends. False when the core has none.
	 */
	static bool FromCore(const wb::Map& Map, int32 X0, int32 Y0, int32 X1, int32 Y1, TFunctionRef<bool(int32 X, int32 Y)> InTown, FInput& Out);
	/**
	 * For the road ghost (build-lead): a drag's planned road (its PlanWhat::Road items in route order) as the surface will
	 * draw it: through the middles of the edges between its tiles (straights, and 45-degree chords for a diagonal), the kinks
	 * rounded as the core rounds them (the fillet's tangent half the shorter run, at most CapM). Map metres; Z on the land,
	 * or the deck's level on bridge items. False when the plan has fewer than two road tiles.
	 */
	static bool PlanCentreLine(const wb::Plan& Plan, TFunctionRef<double(double X, double Y)> GroundAt, TArray<FVector>& OutMapMetres, double CapM = 12.4);
	/** The road net of four headings as input, for the tiles in [X0, X1) x [Y0, Y1). */
	static void FromNet(const FWbRoadNet& Net, int32 X0, int32 Y0, int32 X1, int32 Y1, TFunctionRef<bool(int32 X, int32 Y)> InTown, FInput& Out);

	/**
	 * Every frame: the chunks near the camera (CamMap, map metres) that are not made yet, or whose roads changed (Dirty
	 * tiles), are made from the map snapshot on worker threads (a few at a time) and put on screen a couple a frame; far
	 * ones are dropped. GroundAt is called from those threads (the land's heights, read only).
	 */
	void Update(AActor* Owner, const FVector& CamMap, int32 Year, TFunction<double(double X, double Y)> GroundAt, std::shared_ptr<const wb::MapSnapshot> Map);
	/** The roads changed on these tiles (their chunks are made again), or everywhere (Tiles null: a new era, a new map). */
	void MarkDirty(const TSet<FIntPoint>* Tiles);
	void Reset();
	bool IsOn() const { return bOn; }
	void SetOn(bool bInOn) { bOn = bInOn; }
	int32 NumChunks() const { return Chunks.Num(); }

	static constexpr int32 ChunkTiles = 32;

	/** night5 roads look: the simulation's tick, for the traffic lights' colours (wb::road_lights_state); set by the traffic. */
	static void SetLightsTick(uint32 Tick);

private:
	enum class EPart : uint8 { Carriage, Kerb, Foot, Paint, Hard, Verge, Sign, Steel, Snow, Num };   // Snow (night5): banks shown only in snow
	struct FChunk
	{
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts; int32 Year = 0; bool bDirty = false; bool bInFlight = false; int32 Gen = 0;
		// night5 roads look: the snow banks' sections (shown while snow lies), the traffic lights (one component a colour: an
		// instance is moved to the one its light shows by giving it its transform there and a zero scale in the others).
		TArray<int32> SnowSecs; bool bSnowShown = true;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Sig[3]; TArray<FIntVector> SigKeys; TArray<FTransform> SigXf; TArray<uint8> SigState;
	};
	/** One material's triangles in a chunk, its vertices in Unreal centimetres about the chunk's origin. */
	struct FBucket
	{
		UMaterialInterface* Material = nullptr; uint8 Cls = 0, Surface = 0; int32 Year = 0; EPart Part = EPart::Carriage;
		TArray<struct FWbMeshVertex> V; TArray<uint32> I;
		// What the procedural mesh takes, made on the worker too.
		TArray<FVector> Pos, Normals; TArray<FVector2D> UV; TArray<struct FProcMeshTangent> Tangents; TArray<int32> Tris;
	};
	/** A chunk's geometry, made off the game thread. */
	struct FGeom
	{
		FIntPoint Key = FIntPoint::ZeroValue; int32 Year = 0;
		FVector OriginMap = FVector::ZeroVector, OriginUE = FVector::ZeroVector;
		TMap<uint32, FBucket> Buckets; TArray<FTransform> Lamps; FName LampId;
		TArray<FTransform> Signals; TArray<FIntVector> SignalKeys;   // night5: traffic lights, and their junction tile and entry edge
		TWeakObjectPtr<UInstancedStaticMeshComponent> Sig[3]; TArray<uint8> SigState;
		int32 Tris = 0, Lines = 0, Junctions = 0, Ends = 0, Motorway = 0;
		// The sections as the procedural mesh takes them, a material's triangles cut into pieces of a few thousand (one goes
		// up a frame); the components made so far (hidden until the last is up), what comes next.
		struct FSec { uint32 Key = 0; TArray<FVector> Pos, Normals; TArray<FVector2D> UV; TArray<struct FProcMeshTangent> Tangents; TArray<int32> Tris; };
		TArray<FSec> Secs;
		TArray<int32> SnowSecs;   // night5: the sections of snow banks
		TArray<uint32> Order; int32 Next = -1; TArray<TWeakObjectPtr<UPrimitiveComponent>> NewParts; TWeakObjectPtr<class UProceduralMeshComponent> PM;
	};
	struct FJob { FIntPoint Key = FIntPoint::ZeroValue; int32 Gen = 0; std::atomic<bool> bDone{ false }; FGeom Geom; double Ms = 0.0; };
	TArray<TSharedPtr<FJob, ESPMode::ThreadSafe>> Jobs;
	static void Geometry(const FIntPoint& Key, int32 Year, TFunctionRef<double(double X, double Y)> GroundAt, const FInput& In, FGeom& Out);
	/** One step of putting a chunk on screen (the lamps, then a material's section); true when the chunk is up. */
	bool Upload(AActor* Owner, FChunk& Chunk, FGeom& G);
	bool FinishChunk(FChunk& Chunk, FGeom& G);
	void DropChunk(FChunk& Chunk);
	static UMaterialInterface* KitMaterial(uint8 Cls, uint8 Surface, int32 Year, EPart Part);

	TMap<FIntPoint, FChunk> Chunks;
	/** night5 roads look: the surfaces' materials as seen in snow (wet, ploughed), one a kit material and part. */
	UMaterialInterface* SnowMaterial(UMaterialInterface* Base, EPart Part);
	void UpdateSnow(AActor* Owner);
	void UpdateSignals();
	TMap<TPair<UMaterialInterface*, uint8>, TStrongObjectPtr<class UMaterialInstanceDynamic>> SnowMids;   // (part 255: a dark signal lens)
	UMaterialInterface* LensOff(UMaterialInterface* Base);
	float SnowShown = 0.0f;
	static constexpr float kSnowBanks = 0.3f;   // the banks show above this much snow
	uint32 SigTick = ~0u;
	bool bOn = false;
	bool bPreloaded = false;
	int32 LastYear = 0;
	int32 StatMade = 0;
	double StatInputMs = 0.0, StatMeshMs = 0.0, StatWorstMs = 0.0, StatAt = 0.0;
};
