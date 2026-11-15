// The railway's assets: sidecars (docs/art/asset-contract.md), meshes by asset id, and the one
// place where simulation space becomes Unreal transforms.
#pragma once

#include "CoreMinimal.h"
#include "WbCommon.h"

class UStaticMesh;
class UInstancedStaticMeshComponent;
class AActor;

/** Part kinds of the asset contract. */
enum class EWbRailPart : uint8 { Wheelset, CouplingRod, Crosshead, ConnectingRod, Bogie, Rotor, Other, Pantograph, PantographUpper, PantographHead, Cargo };

/** One moving part of a sidecar. Positions are asset space: Blender metres, Z up, front at -Y. */
struct FWbRailPartDef
{
	FName Mesh;
	EWbRailPart Kind = EWbRailPart::Other;
	FVector At = FVector::ZeroVector;
	double Radius = 0.5;          // wheelset
	double CrankRadius = 0.0;     // rods, crosshead
	double PhaseRad = 0.0;        // crank phase of this side
	double RodLength = 1.0;       // connecting rod length (also the crosshead's)
	FVector Axis = FVector(0, 0, 1);   // rotor
	double RestDeg = 0.0, ActiveDeg = 0.0;   // rotor that turns between two angles (signal arm, lever)
	// rail (the decades): a pantograph (the lower arm; its children the upper arm and the head): the arms' lengths, the head
	// pivot's lead over the hinge, the contact strips over the head pivot, the folded height, mirrored in Y.
	double PantoL1 = 1.6, PantoL2 = 1.8, PantoHeadDy = 0.06, PantoHeadTopDz = 0.09, PantoRestH = 0.16;
	bool bPantoFlip = false;
	TArray<FWbRailPartDef> Children;   // a bogie's wheelsets, relative to the bogie
};

struct FWbRailAssetDef
{
	FName Id;
	bool bValid = false;
	double Length = 0.0;          // over couplers (rolling stock)
	FBox Bounds = FBox(ForceInit);   // asset space, metres
	TArray<FWbRailPartDef> Parts;
	TMap<FName, FVector> Anchors;
	FVector Anchor(const TCHAR* Name, const FVector& Default = FVector::ZeroVector) const
	{
		const FVector* V = Anchors.Find(FName(Name));
		return V ? *V : Default;
	}
};

/**
 * A frame in simulation space (map metres, x east, y north, z up) for an asset: where the
 * asset's origin is and where its Blender axes point. Right-handed, like Blender and the core.
 */
struct FWbRailFrame
{
	FVector O = FVector::ZeroVector;
	FVector X = FVector(1, 0, 0), Y = FVector(0, 1, 0), Z = FVector(0, 0, 1);

	/** Track parts and lineside: the asset's +Y runs along Forward. */
	static FWbRailFrame Along(const FVector& Origin, const FVector& Forward, const FVector& Up)
	{
		FWbRailFrame F;
		F.O = Origin;
		F.Y = Forward.GetSafeNormal();
		F.X = FVector::CrossProduct(F.Y, Up).GetSafeNormal();
		F.Z = FVector::CrossProduct(F.X, F.Y);
		return F;
	}
	/** Vehicles and buildings: the asset's front (-Y) faces Forward. */
	static FWbRailFrame Facing(const FVector& Origin, const FVector& Forward, const FVector& Up)
	{
		return Along(Origin, -Forward, Up);
	}
	FVector Point(const FVector& P) const { return O + X * P.X + Y * P.Y + Z * P.Z; }
	FVector Dir(const FVector& V) const { return X * V.X + Y * V.Y + Z * V.Z; }
	/** A child frame given in this frame's coordinates. */
	FWbRailFrame Child(const FVector& At) const { FWbRailFrame F = *this; F.O = Point(At); return F; }
	/** Turned about its own X axis (wheels, rods): right-handed, so +Angle moves +Y toward +Z. */
	FWbRailFrame AboutX(double Angle) const
	{
		FWbRailFrame F = *this;
		const double S = FMath::Sin(Angle), C = FMath::Cos(Angle);
		F.Y = Y * C + Z * S;
		F.Z = Z * C - Y * S;
		return F;
	}
	FWbRailFrame AboutZ(double Angle) const
	{
		FWbRailFrame F = *this;
		const double S = FMath::Sin(Angle), C = FMath::Cos(Angle);
		F.X = X * C + Y * S;
		F.Y = Y * C - X * S;
		return F;
	}
	FWbRailFrame AboutY(double Angle) const
	{
		FWbRailFrame F = *this;
		const double S = FMath::Sin(Angle), C = FMath::Cos(Angle);
		F.Z = Z * C + X * S;
		F.X = X * C - Z * S;
		return F;
	}
	/**
	 * The Unreal transform of a mesh imported from the asset: Unreal = (x, -y, z) * 100 for
	 * positions in both spaces, so the mesh's local +X is the asset's +X, its local +Y the
	 * asset's -Y. MirrorX flips the asset left to right.
	 */
	WAYBILL_API FTransform ToUE(const FVector& OriginOffsetM = FVector::ZeroVector, bool bMirrorX = false) const;
};

namespace WbRail
{
	/** The sidecar of an asset (cached). bValid is false when there is none. */
	WAYBILL_API const FWbRailAssetDef& Asset(FName Id);
	/** The imported mesh of an asset id, or null (logged once). */
	WAYBILL_API UStaticMesh* FindMesh(FName Id);
	/** A component drawing one mesh many times. Custom floats: see rail_materials.py. */
	WAYBILL_API UInstancedStaticMeshComponent* MakeInstances(AActor* Owner, FName MeshId, int32 CustomFloats, bool bMovable, bool bShadow = true);
	/** Map metres to Unreal, with the rail world's offset applied (the stress field is drawn centred on the land). */
	WAYBILL_API FVector ToUE(const FVector& MapM);
	WAYBILL_API void SetOrigin(const FVector& MapOffsetM);
	WAYBILL_API FVector Origin();
}
