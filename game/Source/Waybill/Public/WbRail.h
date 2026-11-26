// The railway as drawn: the fixed track parts of wb::present as instanced meshes (in chunks, rebuilt only where tiles
// changed), girder bridges and tunnel portals; and the preview: the ghost of exactly what a command would build (drawn
// from the core's preview state), red where it cannot, and what it would remove tinted red.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbCore.h"
#include "WbRail.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UWbGame;

/** One mesh with a set of transforms (a batch of instances). */
struct FWbBatch
{
	FName Mesh;
	TArray<FTransform> Xf;
};

/** One drawn thing on a tile: a mesh, where, and which of the tile's drawn bits it belongs to (bits 0..5 the track
 *  pieces, 6 a platform, 7 a depot). The build animation hides and animates them bit by bit. */
struct FWbPart
{
	FName Mesh;
	FTransform Xf;
	uint8 Bit = 0;
};

UCLASS()
class WAYBILL_API AWbRail : public AActor
{
	GENERATED_BODY()

public:
	AWbRail();
	void Init(UWbGame* InGame);
	void RebuildAll();
	void Rebuild(const TArray<FIntPoint>& Tiles);
	/** Bridges and tunnels (all of them; there are few). */
	void RebuildStructures();

	/** The preview of a command: Ghost is the core's preview state, R what it would do. */
	void ShowPreview(const wbg::Core& Real, const wbg::Core& Ghost, const wbg::Result& R, const TArray<wbg::PieceRef>& ExtraRed);
	void ClearPreview();
	/** 3b: the land-adjust tint under a preview (fill, cut, edge): on only while the player drags (never under the guide's
	 *  waiting ghost); a refused corner's red shows always. Set by FWbTools::Show before each preview. */
	bool bLandTint = true;

	/** Height of the rail tops above the formation (Unreal units): where wheels stand. */
	static double RailTopUU();

	/** Everything drawn on a tile (track parts, platform, depot), bits in Mask only. Returns the tile's drawn bits. */
	static uint8 AddTileDraw(const wbg::Core& C, int32 X, int32 Y, uint8 Mask, TArray<FWbPart>& Out);
	/** The station kit of one platform tile (the notes of step 1b-assets), all on bit 6. */
	static void AddPlatformParts(const wbg::Core& C, int32 X, int32 Y, TArray<FWbPart>& Out);
	/** The build animation draws these itself while they move: bits of a tile, bridges and tunnels by id. */
	void SetHidden(const FIntPoint& Tile, uint8 Bits) { if (Bits) { HiddenBits.Add(Tile, Bits); } else { HiddenBits.Remove(Tile); } }
	uint8 GetHidden(const FIntPoint& Tile) const { return HiddenBits.FindRef(Tile); }
	void SetHiddenStructure(bool bBridge, uint32 Id, bool bHide) { TSet<uint32>& S = bBridge ? HiddenBridges : HiddenTunnels; if (bHide) { S.Add(Id); } else { S.Remove(Id); } }
	void ClearHidden() { HiddenBits.Reset(); HiddenBridges.Reset(); HiddenTunnels.Reset(); }

	/** Adds the parts of a tile's track (from either state), optionally only some pieces. */
	static void AddTileParts(const wbg::Core& C, int32 X, int32 Y, uint8 PieceMask, TMap<FName, TArray<FTransform>>& Out);
	/** Adds a bridge's deck, piers and heads, and a tunnel's portals. */
	static void AddBridge(const wbg::Core& C, const wbg::BridgeView& B, TMap<FName, TArray<FTransform>>& Out);
	static void AddTunnel(const wbg::TunnelView& T, TMap<FName, TArray<FTransform>>& Out);
	/** A refused piece drawn plainly (core and two straight halves on its unrounded line, at the natural edge heights). */
	static void AddPlainPiece(const wbg::Core& C, int32 X, int32 Y, uint8 Piece, TMap<FName, TArray<FTransform>>& Out);

private:
	void BuildChunk(int32 Cx, int32 Cy);
	/** The preview hides the trees on the tiles a build would clear (so they never show through the ghost), and puts
	 *  them back when the preview changes or ends. Works on any tree instances in the world (by mesh name). */
	void HideTrees(const TSet<FIntPoint>& Tiles);
	struct FHiddenTree { TWeakObjectPtr<UInstancedStaticMeshComponent> Comp; int32 Index = 0; FTransform Was; };
	TArray<FHiddenTree> HiddenTrees;
	TSet<FIntPoint> TreeTiles;
	/** Fills a set of instanced components (one per mesh) from batches, reusing what is there. */
	void Fill(TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>& Set, const TMap<FName, TArray<FTransform>>& Batches, UMaterialInterface* Override, bool bShadow);

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	// per chunk: mesh name -> instanced component
	TArray<TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>> ChunkSets;
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> StructureSet;
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> GhostSet, RedSet;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;   // keeps them alive
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> GhostLand;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RedMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LandGhostMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LandCutMid;   // land adjusts: the preview's cut (the fill is LandGhostMid)
	int32 W = 0, H = 0, ChunksX = 0, ChunksY = 0;
	static constexpr int32 Chunk = 16;
	TMap<FIntPoint, uint8> HiddenBits;
	TSet<uint32> HiddenBridges, HiddenTunnels;
};
