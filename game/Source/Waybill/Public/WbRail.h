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

	/** Height of the rail tops above the formation (Unreal units): where wheels stand. */
	static double RailTopUU();

	/** Adds the parts of a tile's track (from either state), optionally only some pieces. */
	static void AddTileParts(const wbg::Core& C, int32 X, int32 Y, uint8 PieceMask, TMap<FName, TArray<FTransform>>& Out);
	/** Adds a bridge's deck, piers and heads, and a tunnel's portals. */
	static void AddBridge(const wbg::Core& C, const wbg::BridgeView& B, TMap<FName, TArray<FTransform>>& Out);
	static void AddTunnel(const wbg::TunnelView& T, TMap<FName, TArray<FTransform>>& Out);
	/** A refused piece drawn plainly (core and two straight halves on its unrounded line, at the natural edge heights). */
	static void AddPlainPiece(const wbg::Core& C, int32 X, int32 Y, uint8 Piece, TMap<FName, TArray<FTransform>>& Out);

private:
	void BuildChunk(int32 Cx, int32 Cy);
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
	int32 W = 0, H = 0, ChunksX = 0, ChunksY = 0;
	static constexpr int32 Chunk = 16;
};
