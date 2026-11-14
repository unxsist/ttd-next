#include "WbInstanceChunks.h"
#include "WbRailAssets.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Hash/CityHash.h"

void FWbInstanceChunks::Clear()
{
	for (TPair<FKey, FEntry>& Pair : Entries)
	{
		if (Pair.Value.Component.IsValid()) { Pair.Value.Component->DestroyComponent(); }
	}
	Entries.Reset();
	Stats = FStats();
}

void FWbInstanceChunks::Commit(AActor* Owner, const TMap<FName, FWbRailBatch>& Batches, int32 DefaultFloats, bool bShadow, TMap<FName, TArray<FWhere>>* OutWhere, const TSet<FIntPoint>* Only)
{
	// rail (chunks): with Only, Batches hold the instances of those chunks alone: only they are compared and written, and
	// only their components can be removed; the rest of the map is left as it is (a town's new street touches a chunk).
	const double T0 = FPlatformTime::Seconds();
	++Generation;
	Stats.Changed = 0;
	Stats.Instances = 0;
	const double ChunkCm = FMath::Max(ChunkM, 8.0) * 100.0;
	TMap<FIntPoint, TArray<int32>> Buckets;
	TArray<FTransform> Xf;
	for (const TPair<FName, FWbRailBatch>& Pair : Batches)
	{
		const FWbRailBatch& Batch = Pair.Value;
		const int32 Num = Batch.Transforms.Num();
		if (Num == 0) { continue; }
		const int32 Floats = Batch.Floats > 0 ? Batch.Floats : DefaultFloats;
		const bool bCustom = Floats > 0 && Batch.Custom.Num() >= Num * Floats;
		TArray<FWhere>* Where = OutWhere ? &OutWhere->FindOrAdd(Pair.Key) : nullptr;
		if (Where) { Where->SetNum(Num); }
		Buckets.Reset();
		for (int32 i = 0; i < Num; ++i)
		{
			const FVector L = Batch.Transforms[i].GetLocation();
			Buckets.FindOrAdd(FIntPoint(FMath::FloorToInt32(L.X / ChunkCm), FMath::FloorToInt32(L.Y / ChunkCm))).Add(i);
		}
		for (const TPair<FIntPoint, TArray<int32>>& Bucket : Buckets)
		{
			const TArray<int32>& Ids = Bucket.Value;
			// What this chunk holds of this mesh, as a number: the same instances in the same order give the same number.
			uint64 H = 0x9E3779B97F4A7C15ull ^ uint64(Ids.Num());
			for (const int32 i : Ids)
			{
				const FTransform& T = Batch.Transforms[i];
				const FVector L = T.GetLocation(), S = T.GetScale3D();
				const FQuat Q = T.GetRotation();
				const double V[10] = { L.X, L.Y, L.Z, Q.X, Q.Y, Q.Z, Q.W, S.X, S.Y, S.Z };
				H = CityHash64WithSeed(reinterpret_cast<const char*>(V), sizeof(V), H);
				if (bCustom) { H = CityHash64WithSeed(reinterpret_cast<const char*>(&Batch.Custom[i * Floats]), uint32(Floats) * sizeof(float), H); }
			}
			const FKey Key{ Pair.Key, Bucket.Key.X, Bucket.Key.Y };
			FEntry& Entry = Entries.FindOrAdd(Key);
			Entry.Seen = Generation;
			UInstancedStaticMeshComponent* C = Entry.Component.Get();
			if (!C || Entry.Hash != H || Entry.Count != Ids.Num())
			{
				if (!C)
				{
					C = WbRail::MakeInstances(Owner, Pair.Key, Floats, false, bShadow);
					Entry.Component = C;
				}
				else
				{
					C->ClearInstances();
				}
				if (!C) { continue; }
				Xf.Reset(Ids.Num());
				for (const int32 i : Ids) { Xf.Add(Batch.Transforms[i]); }
				C->AddInstances(Xf, false, true);
				if (bCustom)
				{
					for (int32 k = 0; k < Ids.Num(); ++k)
					{
						C->SetCustomData(k, MakeArrayView(&Batch.Custom[Ids[k] * Floats], Floats), k + 1 == Ids.Num());
					}
				}
				Entry.Hash = H;
				Entry.Count = Ids.Num();
				++Stats.Changed;
			}
			if (Where)
			{
				for (int32 k = 0; k < Ids.Num(); ++k) { (*Where)[Ids[k]] = { C, k }; }
			}
			Stats.Instances += Ids.Num();
		}
	}
	for (TMap<FKey, FEntry>::TIterator It(Entries); It; ++It)
	{
		if (Only && !Only->Contains(FIntPoint(It->Key.X, It->Key.Y))) { continue; }
		if (It->Value.Seen != Generation)
		{
			if (It->Value.Component.IsValid()) { It->Value.Component->DestroyComponent(); }
			It.RemoveCurrent();
			++Stats.Changed;
		}
	}
	Stats.Components = Entries.Num();
	Stats.Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
}
