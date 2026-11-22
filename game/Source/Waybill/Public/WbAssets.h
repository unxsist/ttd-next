// Meshes and materials by name. The art helper's assets live under /Game/Tiles (named as in docs/steps/1a section 9,
// with or without an SM_ prefix); until one exists the game draws a plain stand-in of the right size, built here at
// run time, and switches to the real asset by name as soon as it is imported (the next start).
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "WbMeshBuild.h"

class UStaticMesh;
class UMaterialInterface;

/** A small mesh builder for stand-ins: flat-shaded boxes, prisms and swept profiles with vertex colours. Metres in,
 *  Unreal centimetres out; axes as in Blender (x along, y left, z up) and turned into Unreal's (y negated). */
struct FWbKit
{
	TArray<FWbMeshVertex> V;
	TArray<uint32> I;

	static FVector3f U(const FVector3f& M) { return FVector3f(M.X * 100.0f, -M.Y * 100.0f, M.Z * 100.0f); }
	/** A flat quad a b c d (counter-clockwise seen from its front, Blender axes). */
	void Quad(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D, const FColor& Col);
	void Tri(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FColor& Col);
	/** An axis-aligned box (Blender axes, metres), turned by Yaw degrees about its centre. */
	void Box(const FVector3f& Centre, const FVector3f& Size, const FColor& Col, float YawDeg = 0.0f);
	/** A box placed along a frame: origin, forward and left unit vectors (in the ground plane), centre offset. */
	void BoxOn(const FVector3f& Origin, const FVector3f& Fwd, const FVector3f& Left, const FVector3f& Off, const FVector3f& Size, const FColor& Col);
	/** An n-sided prism standing up (a trunk, a chimney) or lying along x (a boiler) when bAlongX. */
	void Prism(const FVector3f& Base, float Radius, float Height, int32 Sides, const FColor& Col, bool bAlongX = false);
	/** A cone (a conifer's crown) or a double cone (a broadleaf crown when Top > 0). */
	void Cone(const FVector3f& Base, float Radius, float Height, int32 Sides, const FColor& Col);
	void Blob(const FVector3f& Centre, const FVector3f& Radii, const FColor& Col);
	UStaticMesh* Build(UObject* Outer, UMaterialInterface* Material) const;
};

class WAYBILL_API FWbAssets
{
public:
	void Init();
	/** The mesh for a part name: the art's when imported, else the stand-in. */
	UStaticMesh* Mesh(FName Name);
	/** True when the art helper imported a mesh of that name (no stand-in would be drawn). */
	bool HasArt(FName Name) const { return ArtMeshes.Contains(FName(*Name.ToString().ToLower())); }
	bool IsStandIn(FName Name) const { return StandIns.Contains(Name); }
	/** Names drawn as stand-ins so far (logged at the end of a run and written beside F8 notes). */
	TArray<FName> StandInNames() const { return StandIns.Array(); }

	UMaterialInterface* LandMaterial() const { return Land.Get(); }
	UMaterialInterface* WaterMaterial() const { return Water.Get(); }
	UMaterialInterface* LitMaterial() const { return Lit.Get(); }
	UMaterialInterface* GhostMaterial() const { return Ghost.Get(); }
	/** The art's material for a name under /Game/Tiles (M_ or MI_ prefix allowed), else null. */
	UMaterialInterface* ArtMaterial(FName Name) const;
	/** first-view: every art mesh and material by name (the warm-up draws them all once, WbWarmup.cpp). */
	const TMap<FName, FSoftObjectPath>& ArtMeshPaths() const { return ArtMeshes; }
	const TMap<FName, FSoftObjectPath>& ArtMaterialPaths() const { return ArtMaterials; }

private:
	UStaticMesh* FindArt(FName Name) const;
	UStaticMesh* BuildStandIn(FName Name);
	TMap<FName, TStrongObjectPtr<UStaticMesh>> Meshes;
	TSet<FName> StandIns;
	TMap<FName, FSoftObjectPath> ArtMeshes;      // name (without SM_) -> object path, from the asset registry
	TMap<FName, FSoftObjectPath> ArtMaterials;
	TStrongObjectPtr<UMaterialInterface> Land, Water, Lit, Ghost;
	TStrongObjectPtr<UObject> Outer;
};
