#include "WbMeshBuild.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshCardBuild.h"
#include "MeshCardRepresentation.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

UStaticMesh* WbMesh::Build(UObject* Outer, const TArray<FWbMeshVertex>& Vertices, const TArray<uint32>& Indices,
	UMaterialInterface* Material, bool bTopCard, bool bRayTracing)
{
	FMeshDescription Desc;
	FBox3f Bounds(ForceInit);
	Describe(Vertices, Indices, Desc, Bounds);
	return Finish(Outer, Desc, Bounds, Material, bTopCard, bRayTracing);
}

void WbMesh::Describe(const TArray<FWbMeshVertex>& Vertices, const TArray<uint32>& Indices, FMeshDescription& Desc, FBox3f& Bounds)
{
	FStaticMeshAttributes Attributes(Desc);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
	TVertexInstanceAttributesRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();

	Desc.ReserveNewVertices(Vertices.Num());
	Desc.ReserveNewVertexInstances(Vertices.Num());
	Desc.ReserveNewTriangles(Indices.Num() / 3);
	Desc.ReserveNewPolygons(Indices.Num() / 3);
	Desc.ReserveNewEdges(Indices.Num());
	const FPolygonGroupID Group = Desc.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Surface");

	TArray<FVertexInstanceID> Instances;
	Instances.SetNumUninitialized(Vertices.Num());
	Bounds = FBox3f(ForceInit);
	for (int32 i = 0; i < Vertices.Num(); ++i)
	{
		const FWbMeshVertex& V = Vertices[i];
		const FVertexID Id = Desc.CreateVertex();
		Positions[Id] = V.Position;
		Bounds += V.Position;
		const FVertexInstanceID Inst = Desc.CreateVertexInstance(Id);
		Instances[i] = Inst;
		Normals[Inst] = V.Normal;
		// Tangent along +X, laid into the surface.
		const FVector3f Tangent = (FVector3f(1, 0, 0) - V.Normal * V.Normal.X).GetSafeNormal(1e-6f, FVector3f(0, 1, 0));
		Tangents[Inst] = Tangent;
		Signs[Inst] = 1.0f;
		UVs.Set(Inst, 0, V.UV);
		Colors[Inst] = FVector4f(FLinearColor(V.Color));
	}
	for (int32 i = 0; i + 2 < Indices.Num(); i += 3)
	{
		Desc.CreateTriangle(Group, { Instances[Indices[i]], Instances[Indices[i + 1]], Instances[Indices[i + 2]] });
	}
}

UStaticMesh* WbMesh::Finish(UObject* Outer, FMeshDescription& Desc, const FBox3f& Bounds, UMaterialInterface* Material, bool bTopCard, bool bRayTracing)
{

	UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
	FStaticMaterial Slot(Material, TEXT("Surface"));
	// Texture streaming asks every mesh how dense its UVs are; a runtime mesh has to say so itself.
	Slot.UVChannelData = FMeshUVChannelInfo(1.0f);
	Mesh->GetStaticMaterials().Add(Slot);
	Mesh->bSupportRayTracing = bRayTracing;
	Mesh->bGenerateMeshDistanceField = false;
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bFastBuild = true;
	Params.bMarkPackageDirty = false;
	Params.bBuildSimpleCollision = false;
	Params.bCommitMeshDescription = false;
	Mesh->BuildFromMeshDescriptions({ &Desc }, Params);

	if (bTopCard && Mesh->GetRenderData() && Mesh->GetRenderData()->LODResources.Num() > 0)
	{
		// Lumen's surface cache: a heightfield needs exactly one card, looking down. Without a
		// card the surface would be traced but return no light (black bounce).
		FCardRepresentationData* Cards = new FCardRepresentationData();
		FMeshCardsBuildData& Data = Cards->MeshCardsBuildData;
		Data.Bounds = FBox(FVector(Bounds.Min) - FVector(0, 0, 10.0), FVector(Bounds.Max) + FVector(0, 0, 10.0));
		Data.bMostlyTwoSided = false;
		MeshCardRepresentation::SetCardsFromBounds(Data);
		const int32 Up = MeshCardRepresentation::GetAxisAlignedDirectionIndex(FVector3f(0, 0, 1));
		TArray<FLumenCardBuildData> Keep;
		for (const FLumenCardBuildData& Card : Data.CardBuildData)
		{
			if (Card.AxisAlignedDirectionIndex == Up) { Keep.Add(Card); }
		}
		Data.CardBuildData = MoveTemp(Keep);
		FStaticMeshLODResources& LOD = Mesh->GetRenderData()->LODResources[0];
		delete LOD.CardRepresentationData;
		LOD.CardRepresentationData = Cards;
	}
	return Mesh;
}
