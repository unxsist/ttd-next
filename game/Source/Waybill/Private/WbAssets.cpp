#include "WbAssets.h"
#include "WbSimBridge.h"
#include "WbCommon.h"

#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FVector ReadVec(const TArray<TSharedPtr<FJsonValue>>* A, const FVector& Default)
	{
		return (A && A->Num() >= 3) ? FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()) : Default;
	}
}

namespace
{
	// plan (buildings along diagonal streets): the bridge asks how big a building's art is (WbSimBridge.h). Find,
	// not Resolve: Resolve fills a cache and the bridge may ask from the simulation's thread.
	struct FRegisterBuildingHalfSize
	{
		FRegisterBuildingHalfSize()
		{
			FWbSimBridge::BuildingHalfSize() = [](FName TypeId, FName Asset, FVector2D& OutHalf)
			{
				const FWbAssetInfo* Info = FWbAssets::Get().Find(TypeId);
				if (!Info) { Info = FWbAssets::Get().Find(Asset); }
				if (!Info || !Info->BoundsM.IsValid) { return false; }
				const FBox& B = Info->BoundsM;
				OutHalf = FVector2D(FMath::Max(FMath::Abs(B.Min.X), FMath::Abs(B.Max.X)), FMath::Max(FMath::Abs(B.Min.Y), FMath::Abs(B.Max.Y)));
				return true;
			};
		}
	} GRegisterBuildingHalfSize;
}

FWbAssets& FWbAssets::Get()
{
	static FWbAssets* Instance = new FWbAssets();
	return *Instance;
}

FWbAssets::FWbAssets()
{
	const FString Path = Wb::DataDir() / TEXT("assets.json");
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: no asset manifest at %s: run Tools/Editor/import_assets.py (objects draw as markers)"), *Path);
		return;
	}
	const TSharedPtr<FJsonObject>* Assets = nullptr;
	if (!Root->TryGetObjectField(TEXT("assets"), Assets))
	{
		return;
	}
	int32 OtherAxes = 0;
	for (const auto& Pair : (*Assets)->Values)
	{
		const TSharedPtr<FJsonObject> Entry = Pair.Value->AsObject();
		if (!Entry.IsValid())
		{
			continue;
		}
		FWbAssetInfo Info;
		Info.Id = FName(*Pair.Key);
		Info.MeshPath = Entry->GetStringField(TEXT("mesh"));
		Info.Category = Entry->GetStringField(TEXT("category"));
		const TSharedPtr<FJsonObject>* Axes = nullptr;
		if (Entry->TryGetObjectField(TEXT("axes"), Axes) && (*Axes)->GetStringField(TEXT("mapping")) != TEXT("(x, -y, z)") && (*Axes)->GetNumberField(TEXT("error_cm")) < 30.0)
		{
			++OtherAxes;
		}
		const TSharedPtr<FJsonObject>* Side = nullptr;
		if (Entry->TryGetObjectField(TEXT("sidecar"), Side))
		{
			Info.Sidecar = *Side;
			const TSharedPtr<FJsonObject>* Bounds = nullptr;
			if ((*Side)->TryGetObjectField(TEXT("bounds"), Bounds))
			{
				const TArray<TSharedPtr<FJsonValue>>* Min = nullptr; const TArray<TSharedPtr<FJsonValue>>* Max = nullptr;
				(*Bounds)->TryGetArrayField(TEXT("min"), Min);
				(*Bounds)->TryGetArrayField(TEXT("max"), Max);
				Info.BoundsM = FBox(ReadVec(Min, FVector::ZeroVector), ReadVec(Max, FVector::ZeroVector));
			}
			const TArray<TSharedPtr<FJsonValue>>* Foot = nullptr;
			if ((*Side)->TryGetArrayField(TEXT("footprint_tiles"), Foot) && Foot->Num() >= 2)
			{
				Info.FootprintTiles = FIntPoint(int32((*Foot)[0]->AsNumber()), int32((*Foot)[1]->AsNumber()));
			}
			const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
			if ((*Side)->TryGetArrayField(TEXT("parts"), Parts))
			{
				for (const TSharedPtr<FJsonValue>& V : *Parts)
				{
					const TSharedPtr<FJsonObject> P = V->AsObject();
					if (!P.IsValid()) { continue; }
					FWbAssetPart Part;
					Part.Mesh = FName(*P->GetStringField(TEXT("mesh")));
					P->TryGetStringField(TEXT("kind"), Part.Kind);
					const TArray<TSharedPtr<FJsonValue>>* At = nullptr; const TArray<TSharedPtr<FJsonValue>>* Axis = nullptr;
					P->TryGetArrayField(TEXT("at"), At);
					P->TryGetArrayField(TEXT("axis"), Axis);
					Part.At = ReadVec(At, FVector::ZeroVector);
					Part.Axis = ReadVec(Axis, FVector(0, 0, 1));
					Part.Json = P;
					Info.Parts.Add(Part);
				}
			}
			const TSharedPtr<FJsonObject>* Anchors = nullptr;
			if ((*Side)->TryGetObjectField(TEXT("anchors"), Anchors))
			{
				for (const auto& A : (*Anchors)->Values)
				{
					const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
					if (A.Value->TryGetArray(Arr)) { Info.Anchors.Add(FName(*A.Key), ReadVec(Arr, FVector::ZeroVector)); }
				}
			}
			FString PartOf;
			if ((*Side)->TryGetStringField(TEXT("part_of"), PartOf)) { Info.PartOf = FName(*PartOf); }
			(*Side)->TryGetBoolField(TEXT("evergreen"), Info.bEvergreen);
		}
		Infos.Add(Info.Id, MoveTemp(Info));
	}
	// A part is a part even when its own sidecar does not say so.
	TArray<TPair<FName, FName>> Links;
	for (const auto& Pair : Infos)
	{
		for (const FWbAssetPart& Part : Pair.Value.Parts) { Links.Emplace(Part.Mesh, Pair.Key); }
	}
	for (const TPair<FName, FName>& Link : Links)
	{
		if (FWbAssetInfo* Part = Infos.Find(Link.Key); Part && Part->PartOf.IsNone()) { Part->PartOf = Link.Value; }
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: asset manifest: %d assets"), Infos.Num());
	if (OtherAxes > 0)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: %d assets were imported with an axis mapping other than (x, -y, z): see docs/spikes/asset-import.md"), OtherAxes);
	}
}

const FWbAssetInfo* FWbAssets::Resolve(FName Id) const
{
	if (const FWbAssetInfo* Info = Infos.Find(Id))
	{
		return Info;
	}
	return Infos.Find(FName(*(Id.ToString() + TEXT("_wood"))));
}

UStaticMesh* FWbAssets::LoadMesh(FName Id)
{
	if (TObjectPtr<UStaticMesh>* Found = Meshes.Find(Id))
	{
		return *Found;
	}
	UStaticMesh* Mesh = nullptr;
	if (const FWbAssetInfo* Info = Infos.Find(Id))
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, *Info->MeshPath);
		if (!Mesh)
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: asset %s is in the manifest but its mesh does not load: %s"), *Id.ToString(), *Info->MeshPath);
		}
	}
	Meshes.Add(Id, Mesh);
	return Mesh;
}

void FWbAssets::AddReferencedObjects(FReferenceCollector& Collector)
{
	for (auto& Pair : Meshes)
	{
		Collector.AddReferencedObject(Pair.Value);
	}
}
