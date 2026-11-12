// Runtime static meshes with the data Lumen needs (cards), built from plain arrays.
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInterface;

struct FWbMeshVertex
{
	FVector3f Position;   // local space, cm
	FVector3f Normal;
	FVector2f UV;
	FColor Color = FColor::White;
};

namespace WbMesh
{
	/**
	 * Builds a static mesh at run time (no editor, works in the packaged game): render data,
	 * ray tracing geometry, and one top-down Lumen card so the surface takes part in global
	 * illumination. Winding: for a surface facing up, (x, y), (x+1, y), (x, y+1) in Unreal axes,
	 * which is map (east, south). Game thread only.
	 * bTopCard: add the +Z card (heightfield-like surfaces). bCollision: none is built here.
	 */
	WAYBILL_API UStaticMesh* Build(UObject* Outer, const TArray<FWbMeshVertex>& Vertices, const TArray<uint32>& Indices,
		UMaterialInterface* Material, bool bTopCard, bool bRayTracing = true);
}
