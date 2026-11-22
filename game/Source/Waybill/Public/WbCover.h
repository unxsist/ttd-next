// Everything that grows (look pass 2, part A; the notes of step look-2-rich-and-alive): the trees the core counts, drawn
// with the art's foliage, and what only the drawing adds: grass and wildflower patches on the meadows, ferns, bushes
// and young trees in and at the edge of woods, reeds and rushes along the shore, lilies on the water. Every spot,
// kind, size and turn comes from a hash of the tile, so it is the same from frame to frame and from run to run; the
// core's rules are untouched (a tile's tree count stays the truth). Track, foundations, bridge heads and tunnel mouths
// stay clear.
//
// The one wind of the world lives in the material parameter collection MPC_Wind (art/unreal/tiles_assets.py), written
// here from tune.txt: wind.dir (degrees, Unreal yaw, where it blows to), wind.speed (0..1), wind.gust (0..1),
// wind.gust_m (the gusts' size), wind.gust_mps (how fast they travel), wind.flutter; cover.fade_near_m, cover.fade_far_m
// (where the small ground cover sinks away), tree.wind_far_m (where the trees' motion has faded out).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbCover.generated.h"

class AWbLand;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UWbGame;

UCLASS()
class WAYBILL_API AWbCover : public AActor
{
	GENERATED_BODY()

public:
	AWbCover();
	void Init(UWbGame* InGame, AWbLand* InLand);
	/** Everything again (a new map). */
	void RebuildAll();
	/** One block of Block x Block tiles. */
	void RebuildBlock(int32 Bx, int32 By);
	/** Pushes the wind and the cover's fade distances from tune.txt into MPC_Wind. */
	void ApplyWind();
	virtual void Tick(float DeltaSeconds) override;

	/** How wooded the ground at grid point (Px, Py) is, 0..1 (the four tiles round it), for the land's wood floor. */
	static float WoodAt(const UWbGame* Game, int32 Px, int32 Py);
	/** look-c: a dynamic instance of Base whose parameters tune.txt sets live, <Prefix><Parameter> = value (land.mat.GrassTint,
	 *  water.mat.Deep, ...): every scalar and vector parameter of the material can be set this way; null stays null. */
	UMaterialInterface* Tuned(UMaterialInterface* Base, const FString& Prefix);

	static constexpr int32 Block = 32;

private:
	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TObjectPtr<AWbLand> Land;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Comps;   // per block and mesh
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Wind;
	/** look-c: the plants' materials as dynamic instances, one per material (MI_fo2_*), so tune.txt colours them live:
	 *  plant.<slot>.<Param> sets a parameter of that slot (for example plant.fo2_leaf_oak.Tint), plant.grade multiplies
	 *  the Tint of every leaf and needle, plant.grade_grass of the grass, ferns, reeds and lilies. */
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> PlantMids;
	TMap<TObjectPtr<UMaterialInterface>, FLinearColor> BaseTints;
	TMap<TObjectPtr<UMaterialInterface>, float> BaseTransmit;
	void OverridePlantMaterials(UInstancedStaticMeshComponent* Comp);
	void ApplyPlantTint(UMaterialInterface* Src, UMaterialInstanceDynamic* Mid);
	void ApplyPlantTints();
	/** The materials made by Tuned and their key prefixes. */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> TunedMids;
	TArray<FString> TunedPrefixes;
	static void ApplyTuned(UMaterialInstanceDynamic* Mid, const FString& Prefix);
	int32 W = 0, H = 0, BlocksX = 0, BlocksY = 0;
	uint32 TuneRevision = 0;
	int32 LastPreset = -1;
};
