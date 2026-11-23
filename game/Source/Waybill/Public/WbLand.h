// The land (docs/steps/1a section 2): square tiles from the core's point heights, drawn in chunks of 16 x 16 tiles
// and rebuilt only where tiles changed. Each tile is two flat triangles (crisp slope facets, split as TTD splits its
// slope shapes); where a tile is drawn above its neighbour (a foundation under track, a tunnel's cutting, a level
// bridge head, the map's edge) a wall closes the gap. Water and shore tiles get the calm water surface. Trees are
// instanced meshes, a few kinds.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbLand.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UWbGame;
class AWbCover;

UCLASS()
class WAYBILL_API AWbLand : public AActor
{
	GENERATED_BODY()

public:
	AWbLand();
	void Init(UWbGame* InGame);
	/** Everything again (a new map). */
	void RebuildAll();
	/** The tiles that changed (and the chunks next to them, for their walls). */
	void Rebuild(const TArray<FIntPoint>& Tiles);
	void SetGrid(bool bOn);
	/** r1b game helper, build animation: the land chunks of these tiles only (no trees), while points ease. */
	void RebuildGround(const TArray<FIntPoint>& Tiles);

	/** The drawn corner heights of a tile in levels: SW, SE, NW, NE (natural, or raised to a foundation). */
	void DrawnCorners(int32 X, int32 Y, int32 Out[4]) const;
	/** The drawn surface's height (levels) at a map position in tiles. */
	double SurfaceLevel(double X, double Y) const;
	/** The natural ground (levels), from the point heights alone. */
	double GroundLevel(double X, double Y) const;
	/** The first ground hit along a ray (Unreal units). False when it misses the map. */
	bool Trace(const FVector& Origin, const FVector& Dir, FVector& OutHit) const;
	/** The water surface height in levels. */
	static double WaterLevel();

	int32 MapW() const { return W; }
	/** world-game: the land's material (river banks are drawn in it). */
	UMaterialInterface* GroundMaterial() const;
	/** game-age 2b: the water's material as the land draws it (the surround beyond the map's edge uses the same). */
	UMaterialInterface* WaterMaterialUsed() const;
	/** look-c: the lakes' water material with the water.mat.* tune overrides (the rivers use it too), or null. */
	UMaterialInterface* TunedWater() const { return ArtWater.Get(); }
	int32 MapH() const { return H; }
	/** day nature-look: the cover (its live tune.txt hookup is used by the fields' materials). */
	AWbCover* GetCover() const { return Cover.Get(); }

private:
	void BuildChunk(int32 Cx, int32 Cy);
	void BuildTrees(int32 Tx0, int32 Ty0);
	int32 Point(int32 X, int32 Y) const;

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Chunks;
	UPROPERTY(Transient) TObjectPtr<AWbCover> Cover;    // trees and everything else that grows (look pass 2, WbCover.cpp)
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LandMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GridMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ArtLand;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ArtWater;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ArtWall;
	bool bGrid = false;
	int32 W = 0, H = 0, ChunksX = 0, ChunksY = 0, TreeBlocksX = 0, TreeBlocksY = 0;
	static constexpr int32 Chunk = 16;
	static constexpr int32 TreeBlock = 32;
};
