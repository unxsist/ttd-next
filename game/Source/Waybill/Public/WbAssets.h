// The imported art: where each asset's mesh is, and what its sidecar says about it.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "UObject/GCObject.h"

class UStaticMesh;

/** A separate mesh that belongs to an asset: foliage on a tree, a wheelset, a rotor. Positions are Blender metres. */
struct FWbAssetPart
{
	FName Mesh;
	FString Kind;                       // foliage, blossom, wheelset, coupling_rod, crosshead, connecting_rod, bogie, rotor
	FVector At = FVector::ZeroVector;   // pivot, relative to the parent's origin
	FVector Axis = FVector(0, 0, 1);    // rotor axis
	TSharedPtr<FJsonObject> Json;       // everything the sidecar says (radius, crank_radius, phase_deg, side, ...)
};

struct FWbAssetInfo
{
	FName Id;
	FString Category;
	FString MeshPath;
	FBox BoundsM = FBox(ForceInit);     // Blender metres
	FIntPoint FootprintTiles = FIntPoint::ZeroValue;
	TArray<FWbAssetPart> Parts;
	TMap<FName, FVector> Anchors;       // Blender metres
	FName PartOf;                       // set on a part: the asset it belongs to
	bool bEvergreen = false;
	TSharedPtr<FJsonObject> Sidecar;
};

/**
 * Reads Content/Data/assets.json (written by Tools/Editor/import_assets.py) and loads meshes on
 * demand. Asset space is Blender's (metres, Z up, front -Y); AssetToUE() is the one place that
 * converts a sidecar position to Unreal (docs/spikes/asset-import.md).
 */
class WAYBILL_API FWbAssets : public FGCObject
{
public:
	static FWbAssets& Get();

	const FWbAssetInfo* Find(FName Id) const { return Infos.Find(Id); }
	/** A map object names a tree by its tree id; the mesh is its wood. Tries Id, then Id + "_wood". */
	const FWbAssetInfo* Resolve(FName Id) const;
	UStaticMesh* LoadMesh(FName Id);
	const TMap<FName, FWbAssetInfo>& All() const { return Infos; }

	/** A position or direction from a sidecar (Blender metres) in Unreal units, relative to the asset's origin. */
	static FVector AssetToUE(const FVector& BlenderM) { return FVector(BlenderM.X * 100.0, -BlenderM.Y * 100.0, BlenderM.Z * 100.0); }
	/** Unreal yaw for an asset whose front should face a compass bearing (unrotated, the front faces south). */
	static double YawForBearing(double BearingDeg) { return BearingDeg - 180.0; }

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FWbAssets"); }

private:
	FWbAssets();
	TMap<FName, FWbAssetInfo> Infos;
	TMap<FName, TObjectPtr<UStaticMesh>> Meshes;
};
