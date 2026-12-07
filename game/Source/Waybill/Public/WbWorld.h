// The world's scenery (the notes of step night-world section 6): rivers, rocks, roads, houses and the towns' names, drawn
// from what the core lays out (wbg::Core::river/road/house/towns, rocks on wbg::Tile). Nothing here is game state.
//
// Roads and river channels are one kind of shape: a "strip" whose centre line runs through the tile's linked edges
// (straight across, a quarter circle round a bend, arms joined with rounded inner corners at a T or a cross, a round
// end at a dead end). Each tile is a 16 x 16 grid of 1 m cells laid on the land exactly (same fold as the land's
// two triangles); every grid point knows its distance to the centre line, and the triangles are cut where that
// distance crosses the road's or the bank's edge, so curves are smooth and edges crisp without a special material.
//
// Roads: one strip a road tile, lifted a few centimetres over the land, in the art's MI_Road (country) or MI_RoadTown
// (town); the verge beyond the road's edge fades out by vertex alpha. Without the art's material the road is drawn in
// the plain lit material and has no verge.
// Rivers: the land is not drawn on a river tile (WbLand skips it); this draws the channel instead: banks that leave the
// tile's edges at the land's own heights and slope down to a bed, in the land's material, and a water surface below
// the bank's top in the water material (kRiverWater, the lakes' material), with flow in UV1 and depth and foam in the
// vertex colour.
// Houses, rocks, crossings and street furniture: instanced meshes by the art's names (section 7 of the plan); plain
// stand-ins (a box with a pitched roof, grey boulders, a planked crossing) until the art is imported.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbCore.h"
#include "WbWorld.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UWbGame;
class AWbFields;

/** A town's name label as the interface draws it. */
struct FWbTownLabel
{
	uint32 Id = 0;
	FString Name;
	FVector World = FVector::ZeroVector;    // Unreal units, where the label hangs
	int32 Size = 0;                         // 0 hamlet, 1 village, 2 small town
	FIntPoint Lo = FIntPoint(0, 0), Hi = FIntPoint(0, 0);   // the town's tiles' bounds
};

UCLASS()
class WAYBILL_API AWbWorld : public AActor
{
	GENERATED_BODY()

public:
	/** Step 4a: a terrace of the third age drawn as a block of flats (the core's word, else rule 26 from the town). */
	bool IsFlats(const wbg::House& Hs) const;
	AWbWorld();
	void Init(UWbGame* InGame);
	void RebuildAll();
	void Rebuild(const TArray<FIntPoint>& Tiles);
	/** fix-2a: a build's scenery redraw is spread over the frames after it (each 16-tile chunk of towns, plots and
	 *  fields cost 2 to 6 ms; a drag touches several: 10 to 13 ms in the frame that released it). Called every frame;
	 *  at least one chunk a frame, more while under world.rebuild_budget_ms. */
	void DrainRebuilds();
	bool HasPendingRebuilds() const { return PendingWorld.Num() + PendingFields.Num() > 0; }

	/** The map maker's options for the next new map: tune.txt world.towns / world.rivers (0 or 1, default 1), unless the
	 *  scripted player set them (`world towns 0`: ForceTowns 0). */
	static void ApplyOptions(wbg::Core& Core);
	static int32 ForceTowns;
	static int32 ForceRivers;
	static int32 ForceFields;
	static int32 ForceCamps;     // 2a: woodcutters' camps (the map starts as a game); -1 tune world.camps, off in scripts
	static int32 ForceWorks;     // 3b: works on the map (rule 25); -1 tune world.works, off in scripts
	static int32 ForceDemand;     // 3d: towns ask (rule 28); -1 tune world.demand, off in scripts
	/** 3b (the blind tester): the next map is the player's (New map through the real input: the title, the Esc menu,
	 *  Ctrl+N): it gets the player's camps, mines and works even in a script run. Used once by ApplyOptions. */
	static bool bPlayerMap;
	static int32 ForceMines;     // 2b: coal pits and ore mines, the first age's rules; -1 tune world.mines, off in scripts
	static int32 ForceFake;
	/** The scripted player's `expect world ...` checks; returns false when the word is not one of them. */
	static bool ScriptExpect(UWbGame* Game, const TArray<FString>& A, bool& bOk, FString& Found);
	/** The scripted player's places `site:<what>` (a tile's middle in map tiles): house, road_cross (a straight road on
	 *  flat ground with room for track across it), river_bridge (a river tile with flat land either side across it),
	 *  town (the largest town's middle). Second and later finds: site:<what>/<n>. */
	static bool ScriptSite(UWbGame* Game, const FString& What, FVector2D& Out);

	/** night-fields: the farm fields (WbFields.h), spawned, built and rebuilt with the rest of the world. */
	AWbFields* GetFields() const { return Fields; }

	/** The towns' labels (read again on every full rebuild; towns never change). */
	const TArray<FWbTownLabel>& TownLabels() const { return Labels; }

	/** The track preview: level crossings (rd_crossing) on the road tiles a drag would cross, added to the ghost. */
	static void AddPreview(const wbg::Core& Ghost, const wbg::Result& R, TMap<FName, TArray<FTransform>>& Out);

	/** For the plants (WbCover): spots on a river tile's banks at the water's edge where reeds may stand (map x, y in
	 *  tiles, z in Unreal units). Empty for any other tile. */
	static void RiverReedSpots(const UWbGame* Game, int32 X, int32 Y, TArray<FVector>& Out);
	/** The water material of rivers, by the art's name (the lakes' material). */
	static constexpr const TCHAR* kRiverWater = TEXT("Water");

	/** The mesh for a world part: the art's, or a stand-in built here (houses, rocks, the crossing); null for street
	 *  furniture without art. */
	static UStaticMesh* PartMesh(UWbGame* Game, FName Name);
	/** The mesh name of a house (kind, variant). */
	static FName HouseMesh(wbg::HouseKind Kind, uint32 Variant);
	/** Step 3: the mesh name of a house of an age: the second age's brick houses where the art has them (cottages become
	 *  villas, terraces and shops their brick kin), the first age's model otherwise (farms, churches, inns, the hall). */
	FName HouseMeshAged(wbg::HouseKind Kind, uint32 Variant, int32 Age, bool bFlats = false) const;     // step 4a: the third age's houses, flats
	/** town-look (day 2026-11-22): the town's fabric. A free flat tile inside a town (behind or between houses, a gap on
	 *  a street) carries a drawn plot: 0 none, 1 back gardens, 2 a large garden, 3 allotments, 4 an orchard, 5 a yard,
	 *  6 the green (one a town, the free tile on a street nearest its centre, within its reach), 7 a paddock; only within
	 *  two tiles of a house. Drawing only, from the core's tiles and the
	 *  tile's hash; OutYaw: the map yaw its front (+X) faces (a road, or the house it backs onto). */
	static uint8 PlotKind(const wbg::Core& Core, int32 X, int32 Y, double* OutYawDeg = nullptr);
	/** For the plants (WbCover): a plot is drawn here (tune town.plots), so nothing grows on the tile. */
	static bool IsPlot(const UWbGame* Game, int32 X, int32 Y);

	/** game-age 2b: towns grow where the player can see it. A building site rises on its plot (tw_site_s / tw_site_l,
	 *  from FWbChain::BuildSites), stands while the house is built, and gives way to the house, which drops in and
	 *  settles with a puff as everything built does; the labels follow the towns. Every frame (from DrainRebuilds). */
	void TickGrow();
	/** Building sites drawn now and houses settling in (scripts check them). */
	int32 NumSitesDrawn() const { return SitesDrawn.Num(); }
	int32 HousesSettled = 0;

private:
	/** The instance of the house on a tile as BuildChunk draws it: its component key ("<mesh>#<livery set>") and its
	 *  transform; false when no finished house stands there. */
	bool HouseInstance(int32 X, int32 Y, FName& OutKey, FTransform& OutXf, int32 AgeOverride = 0) const;
	/** Step 3: the turn of an age re-dresses the towns' centres in a wave (FWbTurn::Houses): each house is drawn here,
	 *  the old one until its moment, then the new one settling with a puff and a flicker of scaffolding; the chunks
	 *  leave these tiles out until the turn ends, then draw them again. */
	struct FTurnHouse { FName OldKey, NewKey; FTransform Xf; float At = 0.0f; bool bPuffed = false; };
	TMap<FIntPoint, FTurnHouse> TurnHouses;
	uint64 TurnSerial = 0;
	bool bTurnHeld = false;       // the chunks leave TurnHouses' tiles out
	double TurnReleasedAt = -1.0; // the turn ended: the chunks draw them again; the grow layer lets go a moment later
	void TickTurnHouses(TMap<FName, TArray<FTransform>>& B);
	/** Step 3: a town with houses of the second age (its town hall is the stone one then). */
	TMap<FName, TArray<FTransform>> GrowLast;     // step 4a: the grow layer's last transforms per component (touched only on change)
	bool TownIsAge2(uint32 Town) const;
	mutable TMap<uint32, bool> Age2Towns;
	mutable uint64 Age2TownsRev = ~0ull;
	struct FGrowHouse { FName Key; FTransform Xf; double T0 = 0.0; bool bDone = false; double DoneAt = 0.0; };
	struct FGrowSite { FName Mesh; FTransform Xf; double T0 = 0.0; double GoneAt = -1.0; int32 Kind = 0; };
	TMap<FIntPoint, FGrowHouse> Rising;
	TMap<FIntPoint, FGrowSite> SitesDrawn;
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> GrowSet;
	bool bGrowPrimed = false;
	uint64 LabelsRev = ~0ull;
	TArray<int32> PendingWorld, PendingFields;     // fix-2a: chunks waiting for their redraw
	uint64 QueuedFrame = 0;
	void BuildChunk(int32 Cx, int32 Cy);
	void Fill(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, const TMap<FName, TArray<FTransform>>& Batches);
	void ReadLabels();
	void ApplyLivery(UInstancedStaticMeshComponent* Comp, UStaticMesh* M, int32 Set);

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TObjectPtr<AWbFields> Fields;   // night-fields
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Chunks;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;   // keeps them alive
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> RoadMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> RoadTownMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GroundMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WaterMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PlainMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FoamMat;     // white water on rapids (the ghost material, white)
	TArray<TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>> ChunkSets;
	TArray<FWbTownLabel> Labels;
	int32 W = 0, H = 0, ChunksX = 0, ChunksY = 0;
	static constexpr int32 Chunk = 16;
};
