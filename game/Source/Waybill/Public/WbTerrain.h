// The land: chunked runtime meshes, the ground-kind map for the material, and the water.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbLand.h"
#include "WbTerrain.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;

/**
 * Draws the land as three rings of square chunks, each a runtime static mesh:
 *   ring 0  the map itself,           64 m chunks of 1 m cells   (the editable part)
 *   ring 1  512 m of scenery around,  256 m chunks of 4 m cells
 *   ring 2  out to 1.8 km,            256 m chunks of 16 m cells
 * Every chunk carries a hand-built top-down Lumen card and ray tracing geometry, so the land
 * bounces and occludes light like any imported mesh (docs/spikes/01-terrain.md).
 *
 * The material never sees tiles: it reads one "kind map" texture (2 m per texel, 4 km square)
 * with the ground kind, its variation, the distance to the shore and the built-up weight.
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
	void BuildWorld(const TSharedRef<FWbMapData>& Map, TFunction<double(double, double)> CoreHeight = nullptr);

	const FWbLand& GetLand() const { return Land; }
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

	UMaterialInstanceDynamic* GetTerrainMaterial() const { return TerrainMaterial; }
	UTexture2D* GetKindMap() const { return KindMap; }

	/** The kind map's placement, for other materials (water) that want the shore distance. Map metres. */
	static constexpr double KindMin = -1792.0;
	static constexpr double KindSize = 4096.0;
	static constexpr double KindCell = 2.0;
	static constexpr int32 KindN = 2048;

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
	FColor KindTexel(double X, double Y) const;
	void BuildWater();

	FWbLand Land;
	TSharedPtr<FWbMapData> Map;
	TArray<FChunk> Chunks;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TerrainMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WaterMaterial;
	UPROPERTY() TObjectPtr<UTexture2D> KindMap;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ChunkComponents;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> WaterComponent;
	TArray<FColor> KindPixels;

	// wb.TerraformTest: a hill raised step by step, timed (spike 1)
	int32 TestSteps = 0;
	int32 TestFrame = 0;
	TArray<double> TestMs;
	int32 TestPending = 0;
	int32 TestStep = 0;
};
