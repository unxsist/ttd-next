// Instanced meshes kept in square chunks of the map, so that a railway that changes while the game
// runs is redrawn only where it changed.
//
// The track and the lineside are worked out as a whole whenever the track changes: that is cheap
// (transforms and a few numbers per instance). Handing them to the renderer is what costs, so that
// is done per chunk and per mesh, and only for the chunks whose instances are not what they were.
// A piece of track laid at one end of the county touches the one or two chunks it lies in.
#pragma once

#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;

/** Instances of one mesh waiting to be handed to a component. */
struct FWbRailBatch
{
	TArray<FTransform> Transforms;   // Unreal world space
	TArray<float> Custom;            // Floats per instance
	int32 Floats = 0;                // custom data floats per instance (0: taken from Commit's default)
};

class WAYBILL_API FWbInstanceChunks
{
public:
	/** Where an instance of a batch ended up. */
	struct FWhere
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		int32 Index = INDEX_NONE;
	};
	struct FStats
	{
		int32 Components = 0, Instances = 0;
		int32 Changed = 0;      // components written by the last Commit
		double Ms = 0.0;        // what the last Commit took
	};

	/** The side of a chunk, metres. */
	double ChunkM = 128.0;

	/**
	 * Makes what is drawn equal to Batches (mesh id -> instances). A component is written only when the
	 * instances of its chunk differ from what it holds; components nothing asks for any more are removed.
	 * DefaultFloats: custom data floats of a batch that does not say. OutWhere, when given: for every mesh,
	 * where each instance of its batch now is (for parts that are moved afterwards).
	 */
	void Commit(AActor* Owner, const TMap<FName, FWbRailBatch>& Batches, int32 DefaultFloats, bool bShadow = true, TMap<FName, TArray<FWhere>>* OutWhere = nullptr, const TSet<FIntPoint>* Only = nullptr);
	/** rail (chunks): the chunk an instance at this place (Unreal centimetres) belongs to. */
	FIntPoint ChunkOf(const FVector& LocationCm) const { const double C = FMath::Max(ChunkM, 8.0) * 100.0; return FIntPoint(FMath::FloorToInt32(LocationCm.X / C), FMath::FloorToInt32(LocationCm.Y / C)); }
	/** Removes everything. */
	void Clear();
	const FStats& GetStats() const { return Stats; }

private:
	struct FKey
	{
		FName Mesh;
		int32 X = 0, Y = 0;
		bool operator==(const FKey& O) const { return Mesh == O.Mesh && X == O.X && Y == O.Y; }
		friend uint32 GetTypeHash(const FKey& K) { return HashCombineFast(GetTypeHash(K.Mesh), HashCombineFast(GetTypeHash(K.X), GetTypeHash(K.Y))); }
	};
	struct FEntry
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		uint64 Hash = 0;
		int32 Count = 0;
		uint32 Seen = 0;
	};
	TMap<FKey, FEntry> Entries;
	uint32 Generation = 0;
	FStats Stats;
};
