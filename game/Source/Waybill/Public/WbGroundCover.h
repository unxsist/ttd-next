// What grows on the land: grass, flowers, reeds and crops as instanced plants.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbGroundCover.generated.h"

class AWbTerrain;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;
class UStaticMesh;

/**
 * The ground in three dimensions. The terrain material paints what the land is; this puts real
 * plants on it, from the same rules and the same fields (FWbGround), so the two always agree:
 * long grass and flowers in meadows and along every hedge, wall, lane and railway bank, short
 * tufts in pasture, cow parsley at the foot of the hedges, nettles and docks along walls and round
 * gateways, reeds where the land meets the water, weeds at the edge of the ballast, and the crops
 * themselves in rows.
 *
 * Built per terrain chunk (64 m): one instanced component per plant and chunk, generated from
 * the chunk's own cells of the ground fields in a few milliseconds, so a change to the land
 * regrows only the chunks it touches (RebuildArea).
 *
 * The camera is a long lens far away, so "near" means "large on screen", not "close". Every
 * instance has its own limit in metres per pixel (per-instance data); as the view widens past
 * it the plant sinks into the ground in the vertex shader, each at its own moment, and beyond
 * a plant kind's largest limit the whole component is hidden. There is no line where growth stops.
 *
 * Per-instance data (nine floats): 0 random, 1-3 tint, 4 limit (metres per pixel), 5 kind
 * (0 grass, 1 hay meadow, 2 crop, 3 reed), 6 height scale, 7 the field's date (when it is mown or sown),
 * 8 which ground photograph the plant takes its colour from (the material reads the terrain's own
 * texture at the plant's place, so growth and ground are one colour).
 *
 * Budget (docs/spikes/08-ground.md): Hollowbrook, 512 m square, grows about half a million plants.
 * A 2048 x 2048 map cannot hold its plants (16 km square would be half a billion): chunks are
 * grown when they come into view and dropped when they leave; what is in view is bounded by the
 * screen, not by the map.
 */
UCLASS()
class WAYBILL_API AWbGroundCover : public AActor
{
	GENERATED_BODY()

public:
	AWbGroundCover();

	void Build(AWbTerrain* Terrain);
	/** The land changed inside this rectangle (map metres): regrow the chunks it touches. Returns the milliseconds spent. */
	double RebuildArea(double MinX, double MinY, double MaxX, double MaxY);
	/**
	 * rail (building): the same, but not now: the chunks the rectangle touches are regrown a few a frame
	 * (tune cover.regrow_per_frame, 2), so track laid while the game runs costs no frame.
	 */
	void QueueArea(double MinX, double MinY, double MaxX, double MaxY);
	// >>> ui (interface engineer): Settings, Graphics, Ground cover: the fields regrow at the new density, a few chunks a frame.
	void SetDensity(float InDensity) { if (Chunks.Num() > 0 && !FMath::IsNearlyEqual(InDensity, Density)) { Density = InDensity; QueueArea(-1.0e9, -1.0e9, 1.0e9, 1.0e9); } }
	// <<< ui
	int32 NumQueued() const { return Queued.Num(); }

	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	int32 GetInstanceCount() const { return TotalInstances; }

private:
	enum EPlant { TallGrass, ShortGrass, Herbs, Nettles, Reeds, CropCereal, CropRape, PlantCount };
	struct FPlant
	{
		const TCHAR* Asset = nullptr;
		float MaxPx = 0.1f;         // the widest view (metres per pixel) at which any of them is still drawn
		bool bShadow = false;
		TObjectPtr<UStaticMesh> Mesh;
		TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
	};
	struct FChunk
	{
		FVector2D Origin = FVector2D::ZeroVector;
		double MinZ = 0.0, MaxZ = 0.0;
		TObjectPtr<UInstancedStaticMeshComponent> Components[PlantCount];
		int32 Instances = 0;
		bool bGrown = false;    // rail (the decades): on a large map only the chunks round the camera's view are grown
		double FarSince = -1.0; // perf-cpu: out of range since (kept cover.keep_s: zooming out and in again finds it there)
	};
	struct FGrown
	{
		TArray<FTransform> Transforms[PlantCount];
		TArray<float> Data[PlantCount];
		double MinZ = 1e9, MaxZ = -1e9;
	};

	void Grow(const FChunk& Chunk, FGrown& Out) const;
	void Plant(FChunk& Chunk, FGrown& Grown);
	void LoadPlants();

	UPROPERTY() TObjectPtr<AWbTerrain> Terrain;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> SeasonCollection;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> AllMaterials;
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> AllMeshes;
	FPlant Plants[PlantCount];
	TArray<FChunk> Chunks;
	int32 TotalInstances = 0;
	TArray<int32> Queued;       // rail (building): chunks waiting to be regrown, oldest first
	// rail (the decades): a 4 km county grew 17.9 M plants at load, most of them never in view; on a map of more than
	// cover.stream_from chunks they are grown round where the camera looks and let go further off.
	bool bStream = false;
	bool bStreamStarted = false;
	void Release(FChunk& Chunk);
	float Density = 1.0f;
	uint32 TuneRevision = 0;
	static constexpr double ChunkSize = 64.0;
	int32 ChunksX = 0;          // perf-cpu: chunks a row (the grid), so a frame looks only at those round the camera
	TSet<int32> GrownSet;
	double ChunkMsAvg = 4.0;    // perf-cpu: what planting a chunk has cost lately
	/** perf-cpu: a chunk grown on a worker thread (the ground's fields pinned meanwhile), planted here when done. */
	struct FCoverJob { int32 Chunk = 0; FGrown Grown; std::atomic<bool> bDone { false }; };
	TArray<TSharedPtr<FCoverJob, ESPMode::ThreadSafe>> CoverJobs;       // perf-cpu: the chunks with plants (262,144 chunks on a 32 km map were walked twice a frame)
};
