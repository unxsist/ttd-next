// Everything that grows (look pass 2, part A; the notes of step look-2-rich-and-alive): the trees the core counts, drawn
// with the art's foliage, and what only the drawing adds: grass and wildflower patches on the meadows, ferns, bushes
// and young trees in and at the edge of woods, reeds and rushes along the shore, lilies on the water, and (flora-2)
// small things: boulders, stones, fallen logs, stumps, molehills, brambles. Every spot, kind, size and turn comes from a
// hash of the tile, so it is the same from frame to frame and from run to run; the core's rules are untouched (a tile's
// tree count stays the truth). Track, foundations, bridge heads, tunnel mouths, stations and depots stay clear, and the
// trees next to them keep their crowns off them.
//
// Two questions decide where plants may go, each answered in one place in WbCover.cpp so the world's rivers, roads,
// houses and rocks can join them: Built(tile) (nothing grows on it, and crowns keep off it) and Wet(tile) (water: reeds
// along its banks, lilies on it).
//
// The one wind of the world lives in the material parameter collection MPC_Wind (art/unreal/tiles_assets.py), written
// here from tune.txt: wind.dir (degrees, Unreal yaw, where it blows to), wind.speed (0..1), wind.gust (0..1),
// wind.gust_m (the gusts' size), wind.gust_mps (how fast they travel), wind.flutter, tree.sway (each plant's own sway,
// flora-2); cover.fade_near_m, cover.fade_far_m (where the small ground cover sinks away), tree.wind_far_m (where the
// trees' motion has faded out).
//
// The plants' colours (flora-2): flora.<slot> = r g b (sRGB) overrides the tint of a plant material slot at run time
// (fo2_leaf_oak, fo2_leaf_lime, fo2_leaf_birch, fo2_leaf_poplar, fo2_leaf_haw, fo2_leaf_fruit, fo2_needle,
// fo2_needle_pine, fo2_blossom, fo2_bark, fo2_bark_birch, fo2_bark_pine, fo2_grass, fo2_flower, fo2_fern, fo2_reed,
// fo2_lily), flora.<slot>.hue (how far each plant's colour wanders, 1 = as made), flora.<slot>.transmit (light through
// the leaves). The meadow's colours are land.mat.* (AWbCover::Tuned).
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
	/** step 3 round 2: the blocks under an area of tiles again (a source that came with the turn of an age). */
	void RebuildArea(const FIntRect& Tiles);
	/** step 3 round 2 (the second tester's moment 8): nothing grows on these tiles while a guide's works ghost stands
	 *  there, as building will clear them (an empty rect: none). Rebuilds the blocks it touches when it changes. */
	void SetHidden(const FIntRect& Tiles);
	FIntRect Hidden = FIntRect(0, 0, 0, 0);
	/** Pushes the wind and the cover's fade distances from tune.txt into MPC_Wind. */
	void ApplyWind();
	virtual void Tick(float DeltaSeconds) override;

	/** How wooded the ground at grid point (Px, Py) is, 0..1 (the four tiles round it), for the land's wood floor. */
	static float WoodAt(const UWbGame* Game, int32 Px, int32 Py);
	/** look-c: a dynamic instance of Base whose parameters tune.txt sets live, <Prefix><Parameter> = value (land.mat.GrassTint,
	 *  water.mat.Deep, ...): every scalar and vector parameter of the material can be set this way; null stays null. */
	UMaterialInterface* Tuned(UMaterialInterface* Base, const FString& Prefix);
	/** day nature-look: an existing dynamic instance set live from <Prefix><Parameter> (several prefixes apply in order). */
	void TuneLive(UMaterialInstanceDynamic* Mid, const FString& Prefix);
	/** flora-2: the land's vertex colour at grid point (Px, Py) for the art's land material: red = flower drift, green =
	 *  long grass, blue = the wood (0.3 + 0.7 x density, under 0.3 none), alpha = land (0.6 on the shore's sand; elsewhere
	 *  0.55..1 = the flower drift's colour family). The plants
	 *  are placed from the same fields (FlowerAt, LongAt), so what shows from far and close agrees. */
	static FColor GroundCode(const UWbGame* Game, int32 Px, int32 Py, bool bSand);
	/** Where the wildflower drifts and the long grass grow, 0..1, at a map position in tiles (drawing only). */
	static double FlowerAt(double X, double Y);
	static double LongAt(double X, double Y);
	/** The flower drift's colour family there, 0..1 (under 0.45 white, then yellow, over 0.72 lilac). */
	static double FlowerFamilyAt(double X, double Y);

	static constexpr int32 Block = 32;

private:
	/** flora-2: the plant material for a slot with its flora.* tune overrides (a shared dynamic instance), or as is. */
	UMaterialInterface* FloraMaterial(UMaterialInterface* Base);
	void ApplyFlora();

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TObjectPtr<AWbLand> Land;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Comps;   // per block and mesh
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Wind;
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> Flora;   // slot material -> its tuned instance
	/** The materials made by Tuned and their key prefixes. */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> TunedMids;
	TArray<FString> TunedPrefixes;
	static void ApplyTuned(UMaterialInstanceDynamic* Mid, const FString& Prefix);
	int32 W = 0, H = 0, BlocksX = 0, BlocksY = 0;
	uint32 TuneRevision = 0;
	int32 LastPreset = -1;
};
