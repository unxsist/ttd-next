// The land: chunked runtime meshes, the ground-kind map for the material, and the water.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbGround.h"
#include "WbLand.h"
#include "WbSimBridge.h"
#include "WbTerrain.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class AWbGroundCover;

/**
 * Draws the land as three rings of square chunks, each a runtime static mesh:
 *   ring 0  the map itself,           64 m chunks of 1 m cells   (the editable part)
 *   ring 1  512 m of scenery around,  256 m chunks of 4 m cells
 *   ring 2  out to 1.8 km,            256 m chunks of 16 m cells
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

	UMaterialInstanceDynamic* GetTerrainMaterial() const { return TerrainMaterial; }
	UMaterialInstanceDynamic* GetWaterMaterial() const { return WaterMaterial; }   // rail (the weir's water, WbRailWeir.h)
	UTexture2D* GetKindMap() const { return KindMap; }

	/**
	 * The kind map's placement, for other materials (water) that want the shore distance. Map metres.
	 * It covers the map and 1792 m of scenery round it: 4096 m for Hollowbrook, 5632 m for a county of
	 * 256 tiles (BuildWorld sets the size).
	 */
	static constexpr double KindMin = -1792.0;
	static constexpr double KindCell = 2.0;
	static inline double KindSize = 4096.0;
	static inline int32 KindN = 2048;

	/** wb.TerraformTest: raise a hill step by step and log what each edit costs. */
	void StartTerraformTest(int32 Steps) { TestSteps = Steps; TestFrame = 0; TestMs.Reset(); TestPending = 0; }

	virtual void Tick(float DeltaTime) override;

private:
	struct FChunk
	{
		FVector2D Origin = FVector2D::ZeroVector;   // south-west corner, map metres
		double Size = 64.0;
		int32 Cells = 64;
		int32 Ring = 0;
		TObjectPtr<UStaticMeshComponent> Component;
	};

	void AddRing(int32 Ring, double Min, double Max, double HoleMin, double HoleMax, double ChunkSize, int32 Cells);
	void BuildChunk(FChunk& Chunk);
	void BuildKindMap();
	void UpdateKindMapRegion(double MinX, double MinY, double MaxX, double MaxY);
	FColor KindTexel(double X, double Y, FColor& OutParcel) const;
	void BuildWater();
	void BuildGround();
	void ApplyTune();

	FWbLand Land;
	FWbGround Ground;
	FWbSimBridge* SimBridge = nullptr;
	TSharedPtr<FWbMapData> Map;
	TArray<FChunk> Chunks;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TerrainMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WaterMaterial;
	UPROPERTY() TObjectPtr<UTexture2D> KindMap;
	UPROPERTY() TObjectPtr<UTexture2D> ParcelMap;
	UPROPERTY() TObjectPtr<UTexture2D> GroundMapA;
	UPROPERTY() TObjectPtr<UTexture2D> GroundMapB;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ChunkComponents;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> WaterComponent;
	UPROPERTY() TObjectPtr<AWbGroundCover> Cover;
	TArray<FColor> KindPixels, ParcelPixels, GroundPixelsA, GroundPixelsB;
	TArray<int32> DirtyChunks;   // rail (building): chunks to rebuild, oldest first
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
