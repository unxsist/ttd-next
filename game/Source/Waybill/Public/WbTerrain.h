// The land: chunked runtime meshes, the ground-kind map for the material, and the water.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbGround.h"
#include "WbLand.h"
#include "WbSimBridge.h"
#include "Async/Future.h"
#include "RenderCommandFence.h"
#include "MeshDescription.h"
#include <atomic>
#include "WbTerrain.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class AWbGroundCover;

/**
 * Draws the land as square chunks of 64 x 64 cells, each a runtime static mesh, chosen round the camera
 * (big maps and memory, night 3): a quadtree over the map and its scenery, 64 m chunks of 1 m cells near
 * the camera, each level out twice the size and the cells, so detail is spent only where it shows and the
 * number of chunks stays about the same however big the map is (docs/engine/big-maps.md). A chunk splits
 * while its cells would look bigger than terrain.cell_px pixels through the camera's lens (terrain.cell_px_off
 * for land outside a widened view, terrain.view_margin: shadows and light still see it, coarser). Scenery beyond the map never gets finer
 * than 4 m cells within 512 m of it, or 16 m beyond (the old rings). Chunks are built a few a frame
 * (terrain.build_ms); one that is no longer wanted stays until what replaces it is built, so the land
 * never shows a hole.
 * Every chunk carries a hand-built top-down Lumen card and ray tracing geometry, so the land
 * bounces and occludes light like any imported mesh (docs/spikes/01-terrain.md).
 *
 * The material never sees tiles. It reads
 *   the kind map    2 m per texel, 4 km square: ground kind, which field, distance to the shore, built-up weight
 *   the parcel map  the same grid: each field's tone, date, row direction and crop stage
 *   two ground maps 0.5 m per texel over the map: distances to field boundaries, hedges, lanes,
 *                   the railway and buildings, and wear, damp and tree cover (FWbGround)
 * and draws margins, verges, ruts, headlands and worn ground from those (docs/spikes/08-ground.md).
 *
 * Editing: EditHeights() changes corner levels and rebuilds only the chunks they touch.
 */
UCLASS()
class WAYBILL_API AWbTerrain : public AActor
{
	GENERATED_BODY()

public:
	AWbTerrain();
	static AWbTerrain* Get(const UObject* WorldContext);

	/** Builds everything. Called once by the game mode, before anything that stands on the land. */
	void BuildWorld(const TSharedRef<FWbMapData>& Map, TFunction<double(double, double)> CoreHeight = nullptr, FWbSimBridge* Bridge = nullptr);

	const FWbLand& GetLand() const { return Land; }
	const FWbGround& GetGround() const { return Ground; }
	double HeightAt(double X, double Y) const { return Land.Height(X, Y); }

	/**
	 * Runtime terraforming: Edit changes Corner levels inside the corner rectangle
	 * [MinX..MaxX] x [MinY..MaxY]; the chunks that the change can reach are rebuilt.
	 * Returns the milliseconds spent, and how many chunks were rebuilt.
	 */
	double EditHeights(int32 MinX, int32 MinY, int32 MaxX, int32 MaxY, TFunctionRef<void(FWbMapData&)> Edit, int32* OutChunks = nullptr);

	/**
	 * The simulation's land changed (a terraform command was applied): takes the new copy of the
	 * map, finds what differs and rebuilds only that. Returns the milliseconds spent.
	 */
	double OnMapChanged(const FWbMapData& NewMap, int32* OutChunks = nullptr);

	/**
	 * rail (building): track was laid or lifted on these tiles (formation, flat flag); corner levels, water
	 * and ground kinds are as they were. Edit writes the tiles' new flags into the map copy. What is cheap is
	 * done at once, round those tiles only: the flat weights, the ground's track field, the kind map. The
	 * terrain chunks and the ground cover in reach are queued and redone over the next frames (Tick), one
	 * chunk a frame, so laying track costs no frame. Returns the milliseconds spent now.
	 */
	double OnTilesChanged(const TArray<FIntPoint>& Tiles, TFunctionRef<void(FWbMapData&)> Edit);
	/**
	 * rail (chunks): the simulation's map changed in these tile rectangles (its changed chunks, FWbSimBridge::GetChangedChunks);
	 * Fill writes the simulation's land of one rectangle into the map it is given (FWbSimBridge::CopyLand). Only what differs
	 * from what is drawn is redone: built-up tiles (a town's new house) round those tiles over the next frames, as for
	 * track; heights, ground kinds and water over the rectangle they span, as OnMapChanged. Returns the milliseconds spent now.
	 */
	double OnLandChunks(const TArray<FIntRect>& Areas, TFunctionRef<void(FWbMapData&, const FIntRect&)> Fill);
	/** Terrain chunks still waiting to be rebuilt. */
	int32 NumQueuedChunks() const { return DirtyChunks.Num(); }
	/** Chunks drawn now, and wanted but not built yet. */
	int32 NumLiveChunks() const { return Live.Num(); }
	/** Goes up each time the ground's fine fields move or are rebuilt (the life's walking grid follows them). */
	uint32 GetGroundRevision() const { return GroundRevision; }
	/** A worker thread is reading the ground and the land (the life's walking grid): neither is changed or swapped meanwhile. */
	void PinGround() const { ++GroundReaders; }
	void UnpinGround() const { --GroundReaders; }
	int32 NumMissingChunks() const;

	UMaterialInstanceDynamic* GetTerrainMaterial() const { return TerrainMaterial; }
	UMaterialInstanceDynamic* GetWaterMaterial() const { return WaterMaterial; }   // rail (the weir's water, WbRailWeir.h)
	UTexture2D* GetKindMap() const { return KindMap; }

	/**
	 * The kind map's placement, for other materials (water) that want the shore distance. Map metres.
	 * It covers the map and 1792 m of scenery round it: 4096 m for Hollowbrook, 5632 m for a county of
	 * 256 tiles (BuildWorld sets the size).
	 */
	static constexpr double KindMin = -1792.0;
	static inline double KindCell = 2.0;   // 4 m on maps past 8 km (big maps and memory)
	static inline double KindSize = 4096.0;
	static inline int32 KindN = 2048;

	/** wb.TerraformTest: raise a hill step by step and log what each edit costs. */
	void StartTerraformTest(int32 Steps) { TestSteps = Steps; TestFrame = 0; TestMs.Reset(); TestPending = 0; }

	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FChunk
	{
		FVector2D Origin = FVector2D::ZeroVector;   // south-west corner, map metres
		double Size = 64.0;
		int32 Cells = 64;
		int32 Level = 0;   // 0: the finest (64 m); each level up twice the size
		TObjectPtr<UStaticMeshComponent> Component;
	};

	// The quadtree (big maps and memory). A node is (level, i, j): origin RootMin + (i, j) * 64 m * 2^level.
	static uint64 NodeKey(int32 Level, int32 I, int32 J) { return (uint64(Level) << 48) | (uint64(uint32(I) & 0xFFFFFF) << 24) | uint64(uint32(J) & 0xFFFFFF); }
	static int32 KeyLevel(uint64 K) { return int32(K >> 48); }
	static int32 KeyI(uint64 K) { return int32((K >> 24) & 0xFFFFFF); }
	static int32 KeyJ(uint64 K) { return int32(K & 0xFFFFFF); }
	double NodeSize(int32 Level) const { return 64.0 * double(1 << Level); }
	FChunk MakeChunk(uint64 Key) const;
	/** Which nodes the camera wants now (Wanted leaves, Split inner nodes). */
	void SelectLod(const FVector& EyeM);
	void SelectNode(int32 Level, int32 I, int32 J, const FVector& EyeM);
	/** Every wanted leaf under Key (or Key itself) is built. */
	bool Covered(uint64 Key) const;
	/** Builds wanted chunks inside the time budget and drops the ones they replace. Returns chunks built. */
	int32 StreamChunks(double BudgetMs, int32 MinBuilds);
	bool EyeNow(FVector& OutEyeM) const;
	void ForEachLiveIn(double X0, double Y0, double X1, double Y1, TFunctionRef<void(uint64)> Do) const;
	void DropChunk(uint64 Key);
	double RootMin = 0.0;
	int32 RootLevel = 0;
	double MapSizeM = 0.0;
	TMap<uint64, FChunk> Live;
	TSet<uint64> Wanted, Split, PrevSplit;
	FVector LastEye = FVector(1e30);
	int32 Dropped = 0;
	FVector EyeFwd = FVector(0, 0, -1);
	double PixelAngle = 1e-4, CellPx = 12.0, CellPxOff = 48.0, ViewCos = 0.5;
	uint32 LodRevision = 0;
	double FirstViewClock = 0.0, StreamMs = 0.0, StreamLogClock = 0.0, StreamGeoMs = 0.0, StreamMeshMs = 0.0;
	int32 StreamBuilt = 0;

	void BuildChunk(FChunk& Chunk);
	/** The land's mesh for a chunk: pure, safe on worker threads (StreamChunks works out a batch at once). */
	void ChunkGeometry(const FChunk& Chunk, TArray<struct FWbMeshVertex>& Vertices, TArray<uint32>& Indices) const;
	void FinishChunk(FChunk& Chunk, const TArray<struct FWbMeshVertex>& Vertices, const TArray<uint32>& Indices);
	void AttachChunkMesh(FChunk& Chunk, class UStaticMesh* Mesh);
	double FinishMsAvg = 4.0;
	double LastEyeHeight = 0.0, ZoomRate = 0.0;
	FVector LastPanEye = FVector::ZeroVector;   // perf-cpu: panning fast (heights of ground crossed a second): the same smaller budget
	double PanRate = 0.0;
	double JobFinishMsAvg = 1.5;   // perf-cpu: what making a finished job's chunk into a mesh and component costs lately
public:
	/** perf-cpu: the camera zooms or pans fast (the land builds at its smaller budget): the woods, hedges and cover do not
	 *  raise their planting budgets to catch up then (only once it settles). */
	bool IsCameraMovingFast() const;
	/** parks item: the town greens changed in this box (map metres): the kinds, the fields, the chunks and the cover there are redone. */
	void OnGreensChanged(const FBox2D& Box);
private:
	TArray<struct FWbTrackLine> PlacesLines;   // perf-cpu: the track's lines for redoing places, of revision PlacesTrackRev
	uint32 PlacesTrackRev = 0;
	// perf-cpu: after a change of the track the railway hands the bridge its geometry later in the frame (the terrain ticks
	// first): the places and the next fields wait for it (up to a second) rather than have the bridge build its own (0.2 s)
	double TrackWaitSince = -1.0;
	bool TrackReady();   // perf-cpu: how fast the camera's height above the land changes (share a second)
	/** A chunk being made off the game thread (StreamChunks). */
	struct FChunkJob
	{
		uint64 Key = 0;
		FChunk Chunk;
		FMeshDescription Desc;
		FBox3f Bounds = FBox3f(ForceInit);
		double Ms = 0.0;
		uint32 Rev = 0;
		std::atomic<bool> bDone { false };
		bool bRebuild = false;   // perf-cpu: a live chunk made again (the land under it changed), not a new one
		bool bStale = false;     // perf-cpu: the land it read changed while it ran: its mesh is not used
	};
	/** perf-cpu: jobs whose chunk meets this box (map metres) read land that is changing: their meshes are dropped. */
	void StaleJobsIn(double X0, double Y0, double X1, double Y1);
	/** perf-cpu: a live chunk made again on a worker thread (its old mesh shows until the new one is ready). */
	void QueueRebuildJob(uint64 Key);
	TArray<TSharedPtr<FChunkJob, ESPMode::ThreadSafe>> Jobs;
	uint32 LandRev = 0;
	void WaitChunkJobs();
	void BuildKindMap();
	void UpdateKindMapRegion(double MinX, double MinY, double MaxX, double MaxY);
	FColor KindTexel(double X, double Y, FColor& OutParcel) const;
	void BuildWater();
	void BuildGround();
	// big maps and memory: the ground's fine fields as a square round the camera, the next one built on a worker thread.
	struct FNextGround
	{
		FWbGround Ground; TArray<FWbTrackLine> Lines; TArray<FColor> PixelsA, PixelsB; double Ms = 0.0;
		// perf-cpu: when the square has not moved (a rebuild for the towns' changes), only the texels that differ from the fields
		// drawn now are sent to the card: the rows and columns between these (inclusive; empty when Diff.Min.X > Diff.Max.X)
		bool bSameSquare = false;
		FIntRect Diff = FIntRect(1, 1, 0, 0);
	};
	TSharedPtr<FNextGround> NextGround;
	// perf-cpu: the fields and pixels a move replaced, freed on a worker once the render thread is past them (freeing a
	// square's hundreds of MB here was 30-45 ms of the game thread at every move)
	TSharedPtr<FNextGround> RetiredGround;
	FRenderCommandFence RetiredFence;
	TFuture<void> GroundTask;
	bool bGroundDirty = false;   // the ground's kinds changed: build the fields again (off the game thread)
	double GroundStartedAt = -1.0e9;   // perf-cpu: when the last build of the fields began (kind changes wait a few seconds)
	TArray<FIntRect> PlacesDuringGround;   // perf-cpu: places redone on the old fields while new ones were built: again on the new
	uint32 GroundRevision = 1;
	mutable std::atomic<int32> GroundReaders { 0 };
	FBox2D GroundWindowAt(const FVector2D& Focus) const;
	FVector2D FocusNow() const;
	void SetGroundParams();
	void UploadGround();
	void WaitGround();
	void FinishGround();
	void FollowGround();
	void ApplyTune();

	FWbLand Land;
	FWbGround Ground;
	FWbSimBridge* SimBridge = nullptr;
	TSharedPtr<FWbMapData> Map;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TerrainMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WaterMaterial;
	UPROPERTY() TObjectPtr<UTexture2D> KindMap;
	UPROPERTY() TObjectPtr<UTexture2D> ParcelMap;
	UPROPERTY() TObjectPtr<UTexture2D> GroundMapA;
	UPROPERTY() TObjectPtr<UTexture2D> GroundMapB;
	// perf-cpu: a second pair the moved square is sent into a slice a frame (the whole pair at once was 2 x 64 MB on the render
	// thread: 150-280 ms render frames while panning); the material switches to it when it is complete.
	UPROPERTY() TObjectPtr<UTexture2D> GroundBackA;
	UPROPERTY() TObjectPtr<UTexture2D> GroundBackB;
	int32 GroundSlice = -1;
	static constexpr int32 GroundSlices = 8;
	void StepGroundSlices();
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ChunkComponents;
	// perf-cpu: the meshes of dropped chunks give their render data back in stages instead of at the next garbage collection
	// (zooming and panning dropped a few hundred a minute: 2-3 GB of memory that waited up to a minute, the "memory rise"
	// of v0.5c). Pending: dropped this frame; Settling: the frame after (the scene has let the primitive go once this
	// fence is passed), then their resources are released; Releasing: their CPU copy freed once that fence is passed.
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> RetiredPending;
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> RetiredSettling;
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> RetiredReleasing;
	FRenderCommandFence SettlingFence, ReleasingFence;
	void RetireChunkComponent(UStaticMeshComponent* Component);
	void StepRetired();
	UPROPERTY() TObjectPtr<UStaticMeshComponent> WaterComponent;
	UPROPERTY() TObjectPtr<AWbGroundCover> Cover;
	UPROPERTY() TObjectPtr<class AWbWoods> Woods;
	UPROPERTY() TObjectPtr<class AWbHedges> Hedges;   // perf-cpu: the core's hedge bits drawn round the camera
	TArray<FColor> KindPixels, ParcelPixels, GroundPixelsA, GroundPixelsB;
	TArray<uint64> DirtyChunks;   // rail (building): chunks to rebuild, oldest first (quadtree keys; gone ones are skipped)
	TArray<FIntRect> DirtyPlaces;   // rail (building): tile rectangles whose ground maps wait to be redone
	/** rail (chunks): the flat weights of these tiles now, their ground maps, chunks and cover queued (DirtyPlaces). */
	void QueuePlaces(const TArray<FIntPoint>& Tiles);
	/** rail (chunks): the corners X0..X1, Y0..Y1 changed (and ground kinds or water with them): what reaches them is redone. */
	int32 RedoLandRect(int32 X0, int32 Y0, int32 X1, int32 Y1, bool bMasks, bool bKinds);
	void RedoPlace(const FIntRect& Tiles, const TArray<struct FWbTrackLine>& Lines);
	uint32 TuneRevision = 0;

	// wb.TerraformTest: a hill raised step by step, timed (spike 1)
	int32 TestSteps = 0;
	int32 TestFrame = 0;
	TArray<double> TestMs;
	int32 TestPending = 0;
	int32 TestStep = 0;
};
