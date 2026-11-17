// The core's tile forest drawn as trees round the camera (big maps and memory, night 3).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include <atomic>
#include "WbWoods.generated.h"

class AWbTerrain;
class UInstancedStaticMeshComponent;
class UStaticMesh;

/**
 * Woods on big maps are tiles, not tree objects (the core's Tile::forest_type, the tree's object type, and
 * forest_density): a 32 km region has 2.7 million forest tiles. Trees are grown for them in 128 m chunks round the
 * camera, within woods.range_m of it (2,500 m), a few chunks a frame, and let go 30 % further out; beyond that the
 * ground material draws the forest floor as the canopy seen from above (wb_ground.py, Tune6.w). The trees are the
 * art's own (the type's asset, its wood and its foliage), placed by a hash of the tile, so a chunk grown again is the
 * same wood; their crowns go bare in winter like every other tree's.
 */
UCLASS()
class WAYBILL_API AWbWoods : public AActor
{
	GENERATED_BODY()

public:
	AWbWoods();
	/** Sets up the chunks; nothing is grown until the camera is near. False when the map has no tile forest. */
	bool Build(AWbTerrain* InTerrain);
	virtual void Tick(float DeltaTime) override;
	/** track (night 5): the railway changed these tiles (AWbTerrain::OnTilesChanged). The grown chunks over them and
	 *  the tiles round them are grown again, so no tree grown before the track stays standing on it. */
	void OnTilesChanged(const TArray<FIntPoint>& Tiles);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FPiece { UStaticMesh* Mesh = nullptr; FVector Offset = FVector::ZeroVector; bool bLeaf = false; bool bEvergreen = false; };
	struct FKind { TArray<FPiece> Pieces; };
	struct FChunk
	{
		FIntPoint Cell;
		int32 Trees = 0;            // forest tiles in it (0: never grown)
		double MinZ = 0.0, MaxZ = 0.0;
		bool bGrown = false;
		float Share = 0.0f;         // the share of its trees grown (fewer towards the edge of the range)
		float WantShare = 0.0f;     // perf-cpu: the share asked of the job growing it (again)
		double FarSince = -1.0;     // perf-cpu: since when it has been out of range (kept a few seconds: zooming out and in again)
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Components;
		uint32 Gen = 0;             // track (night 5): bumped when its tiles change; a job grown from an older one is dropped
		bool bStale = false;        // grown before its tiles changed: grown again
	};
	struct FGrown { TMap<UStaticMesh*, TArray<FTransform>> Xf; TMap<UStaticMesh*, TArray<float>> Data; TMap<UStaticMesh*, uint8> Flags; };
	/** perf-cpu: a chunk grown on a worker thread, planted on the game thread within the frame's budget. */
	struct FJob { int32 Chunk = 0; float Share = 1.0f; uint32 Gen = 0; FGrown Grown; std::atomic<bool> bDone { false }; };
	TArray<TSharedPtr<FJob, ESPMode::ThreadSafe>> Jobs;
	double PlantMsAvg = 2.0;

	const FKind* KindFor(uint8 Type);
	void Grow(const FChunk& Chunk, float Share, FGrown& Out) const;
	void Plant(FChunk& Chunk, FGrown& Grown);
	void Release(FChunk& Chunk);

	UPROPERTY() TObjectPtr<AWbTerrain> Terrain;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;
	TArray<FChunk> Chunks;
	TMap<uint8, FKind> Kinds;
	int32 ChunksX = 0, ChunksY = 0;
	int32 Live = 0, Instances = 0;
	double LogClock = 0.0;
	bool bLeavesShown = true;
	bool bPending = true;
	FVector LastCam = FVector(1e30);
	FRotator LastRot = FRotator::ZeroRotator;
	static constexpr double ChunkM = 128.0;
};
