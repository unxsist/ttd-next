// The core's field boundaries drawn round the camera (perf-cpu, the quality pass).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbHedges.generated.h"

class AWbTerrain;
class UInstancedStaticMeshComponent;
class UStaticMesh;

/**
 * Hedges, hedgerows and dry-stone walls are tile bits in the core (Tile::hedge, docs/core/api.md 23.3), not map
 * objects: the 32 km region has about 800,000 edges of them. They are drawn here in 128 m chunks round the camera,
 * within hedges.range_m of it (2,500 m), a few chunks a frame, and let go 30 % further out; beyond, the ground draws
 * the field boundaries itself. The pieces are the art the hedge objects used (hedge_8m_a, hedge_8m_b,
 * prop_village_wall_stone_8m), one per 8 m edge, a diagonal one stretched; a hedgerow carries a standard tree where
 * the core's hedge_tree_at says. A chunk is grown again when its hedges change (a field built over, cleared again:
 * FWbMapData::HedgeRev).
 */
UCLASS()
class WAYBILL_API AWbHedges : public AActor
{
	GENERATED_BODY()

public:
	AWbHedges();
	/** Sets up the chunks; nothing is drawn until the camera is near. False when the map has no hedge bits. */
	bool Build(AWbTerrain* InTerrain);
	virtual void Tick(float DeltaTime) override;

private:
	struct FPiece { UStaticMesh* Mesh = nullptr; FVector Offset = FVector::ZeroVector; bool bLeaf = false; bool bEvergreen = false; };
	struct FKind { TArray<FPiece> Pieces; };
	struct FChunk
	{
		FIntPoint Cell;
		bool bAny = false;
		bool bGrown = false;
		uint32 Rev = 0;
		double MinZ = 0.0, MaxZ = 0.0;
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Components;
	};
	struct FGrown { TMap<UStaticMesh*, TArray<FTransform>> Xf; TMap<UStaticMesh*, TArray<float>> Data; TMap<UStaticMesh*, uint8> Flags; };

	const FKind* Kind(FName Asset);
	void Grow(const FChunk& Chunk, FGrown& Out) const;
	void Plant(FChunk& Chunk, FGrown& Grown);
	void Release(FChunk& Chunk);

	UPROPERTY() TObjectPtr<AWbTerrain> Terrain;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;
	TArray<FChunk> Chunks;
	TMap<FName, FKind> Kinds;
	FName KindAsset[4];      // by HedgeKind (0 none)
	TArray<FName> TreeAssets;
	int32 ChunksX = 0, ChunksY = 0;
	int32 Live = 0, Instances = 0;
	double LogClock = 0.0, RevClock = 0.0;
	bool bLeavesShown = true;
	bool bPending = true;
	FVector LastCam = FVector(1e30);
	static constexpr double ChunkM = 128.0;   // FWbMapData::HedgeCell tiles
};
