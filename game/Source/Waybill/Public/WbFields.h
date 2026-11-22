// Farm fields (night of 2026-11-22, docs/rules/12-fields.md): what the core lays out as scenery round towns and farms,
// drawn. Nothing here is game state.
//
// The crop: the land's own surface on each field tile (two flat triangles on the land's drawn corners, lifted a few
// centimetres, as the roads are), one mesh section a crop in the art's MI_Field_<crop> (a texture in world space,
// rows along the block's axis: UV0 is the position in metres turned so the texture's V runs along the rows); without
// the art, the plain lit material in the crop's colour. tune.txt field.<crop> = r g b tints the art's texture
// (a multiplier, 1 1 1 by default) and is the stand-in's colour without it.
// The edges: the art's fd_hedge, fd_fence, fd_wall, fd_gate (16 m runs along +X, pivot at the edge's middle) on every
// edge the core gives a boundary, pitched with a sloped edge; fd_hedge_tree in some hedges; fd_stook and fd_haystack
// on hay. Plain stand-ins until the art is imported.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbCore.h"
#include "WbFields.generated.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UWbGame;

UCLASS()
class WAYBILL_API AWbFields : public AActor
{
	GENERATED_BODY()

public:
	AWbFields();
	void Init(UWbGame* InGame);
	void RebuildAll();
	void Rebuild(const TArray<FIntPoint>& Tiles);
	/** fix-2a: the chunks a change of these tiles redraws, and one chunk's redraw (the world spreads them over frames). */
	void ChunksOf(const TArray<FIntPoint>& Tiles, TSet<int32>& Out) const;
	void RebuildChunk(int32 C);
	/** Field tiles drawn (for the log and the scripted player's checks). */
	int32 NumFieldTiles() const { return Count; }

private:
	void BuildChunk(int32 Cx, int32 Cy);
	UStaticMesh* PartMesh(FName Name);
	/** day nature-look: whether (X, Y) is a non-field tile the block went round, drawn with its crop; Out: its field. */
	bool HoleBlock(int32 X, int32 Y, wbg::Field& Out) const;

	UPROPERTY(Transient) TObjectPtr<UWbGame> Game;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Chunks;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllComponents;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> CropMats;   // by crop; null: stand-in
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PlainMat;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMesh>> StandIns;
	TArray<TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>>> ChunkSets;
	TArray<int32> ChunkCount;
	int32 W = 0, H = 0, ChunksX = 0, ChunksY = 0, Count = 0;
	static constexpr int32 Chunk = 16;
};
