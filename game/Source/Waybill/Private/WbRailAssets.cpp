#include "WbRailAssets.h"

#include "WbAssets.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FVector GRailOrigin = FVector::ZeroVector;

	FVector ReadVec(const TArray<TSharedPtr<FJsonValue>>* Array, const FVector& Default = FVector::ZeroVector)
	{
		if (!Array || Array->Num() < 3) { return Default; }
		return FVector((*Array)[0]->AsNumber(), (*Array)[1]->AsNumber(), (*Array)[2]->AsNumber());
	}

	FVector ReadVecField(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Name, const FVector& Default = FVector::ZeroVector)
	{
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		return Obj->TryGetArrayField(Name, Array) ? ReadVec(Array, Default) : Default;
	}

	void ReadParts(const TSharedPtr<FJsonObject>& Obj, TArray<FWbRailPartDef>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if (!Obj->TryGetArrayField(TEXT("parts"), Parts)) { return; }
		for (const TSharedPtr<FJsonValue>& Value : *Parts)
		{
			const TSharedPtr<FJsonObject>* PartObj = nullptr;
			if (!Value->TryGetObject(PartObj)) { continue; }
			const TSharedPtr<FJsonObject>& P = *PartObj;
			FWbRailPartDef Def;
			Def.Mesh = FName(*P->GetStringField(TEXT("mesh")));
			const FString Kind = P->GetStringField(TEXT("kind"));
			Def.Kind = Kind == TEXT("wheelset") ? EWbRailPart::Wheelset : Kind == TEXT("coupling_rod") ? EWbRailPart::CouplingRod : Kind == TEXT("crosshead") ? EWbRailPart::Crosshead
				: Kind == TEXT("connecting_rod") ? EWbRailPart::ConnectingRod : Kind == TEXT("bogie") ? EWbRailPart::Bogie : Kind == TEXT("rotor") ? EWbRailPart::Rotor
				: Kind == TEXT("pantograph") ? EWbRailPart::Pantograph : Kind == TEXT("pantograph_upper") ? EWbRailPart::PantographUpper : Kind == TEXT("pantograph_head") ? EWbRailPart::PantographHead
				: Kind == TEXT("cargo") ? EWbRailPart::Cargo : EWbRailPart::Other;
			Def.At = ReadVecField(P, TEXT("at"));
			double Number = 0.0;
			if (P->TryGetNumberField(TEXT("radius"), Number)) { Def.Radius = Number; }
			if (P->TryGetNumberField(TEXT("crank_radius"), Number)) { Def.CrankRadius = Number; }
			if (P->TryGetNumberField(TEXT("phase_deg"), Number)) { Def.PhaseRad = FMath::DegreesToRadians(Number); }
			if (P->TryGetNumberField(TEXT("rod_length"), Number)) { Def.RodLength = Number; }
			if (Def.Kind == EWbRailPart::ConnectingRod && P->TryGetNumberField(TEXT("length"), Number)) { Def.RodLength = Number; }
			Def.Axis = ReadVecField(P, TEXT("axis"), FVector(0, 0, 1));
			if (P->TryGetNumberField(TEXT("rest_deg"), Number)) { Def.RestDeg = Number; }
			if (Def.Kind == EWbRailPart::Pantograph)
			{
				if (P->TryGetNumberField(TEXT("l1"), Number)) { Def.PantoL1 = Number; }
				if (P->TryGetNumberField(TEXT("l2"), Number)) { Def.PantoL2 = Number; }
				if (P->TryGetNumberField(TEXT("head_dy"), Number)) { Def.PantoHeadDy = Number; }
				if (P->TryGetNumberField(TEXT("head_top_dz"), Number)) { Def.PantoHeadTopDz = Number; }
				if (P->TryGetNumberField(TEXT("rest_h"), Number)) { Def.PantoRestH = Number; }
				P->TryGetBoolField(TEXT("flip"), Def.bPantoFlip);
			}
			Def.ActiveDeg = Def.RestDeg;
			if (P->TryGetNumberField(TEXT("clear_deg"), Number) || P->TryGetNumberField(TEXT("thrown_deg"), Number)) { Def.ActiveDeg = Number; }
			ReadParts(P, Def.Children);
			Out.Add(MoveTemp(Def));
		}
	}

	FWbRailAssetDef LoadSidecar(FName Id)
	{
		FWbRailAssetDef Def;
		Def.Id = Id;
		static const TCHAR* Categories[] = { TEXT("rolling"), TEXT("track"), TEXT("prop"), TEXT("building"), TEXT("nature"), TEXT("life") };
		FString Text;
		for (const TCHAR* Category : Categories)
		{
			const FString Path = Wb::DataDir() / TEXT("sidecars") / Category / (Id.ToString() + TEXT(".json"));
			if (FFileHelper::LoadFileToString(Text, *Path)) { break; }
		}
		TSharedPtr<FJsonObject> Root;
		if (Text.IsEmpty() || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: rail: no sidecar for %s under %s"), *Id.ToString(), *(Wb::DataDir() / TEXT("sidecars")));
			return Def;
		}
		Def.bValid = true;
		Root->TryGetNumberField(TEXT("length"), Def.Length);
		const TSharedPtr<FJsonObject>* Bounds = nullptr;
		if (Root->TryGetObjectField(TEXT("bounds"), Bounds))
		{
			Def.Bounds = FBox(ReadVecField(*Bounds, TEXT("min")), ReadVecField(*Bounds, TEXT("max")));
		}
		ReadParts(Root, Def.Parts);
		const TSharedPtr<FJsonObject>* Anchors = nullptr;
		if (Root->TryGetObjectField(TEXT("anchors"), Anchors))
		{
			for (const auto& Pair : (*Anchors)->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
				if (Pair.Value->TryGetArray(Array)) { Def.Anchors.Add(FName(*FString(Pair.Key)), ReadVec(Array)); }
			}
		}
		return Def;
	}
}

FTransform FWbRailFrame::ToUE(const FVector& OriginOffsetM, bool bMirrorX) const
{
	const auto Flip = [](const FVector& V) { return FVector(V.X, -V.Y, V.Z); };
	// Unreal's matrices hold the local axes as rows.
	const FMatrix M(Flip(X), -Flip(Y), Flip(Z), FVector::ZeroVector);
	return FTransform(M.ToQuat(), WbRail::ToUE(Point(OriginOffsetM)), FVector(bMirrorX ? -1.0 : 1.0, 1.0, 1.0));
}

const FWbRailAssetDef& WbRail::Asset(FName Id)
{
	static TMap<FName, FWbRailAssetDef> Cache;
	if (const FWbRailAssetDef* Found = Cache.Find(Id)) { return *Found; }
	return Cache.Add(Id, LoadSidecar(Id));
}

UStaticMesh* WbRail::FindMesh(FName Id)
{
	static TMap<FName, TWeakObjectPtr<UStaticMesh>> Cache;
	static TSet<FName> Missing;
	if (const TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(Id); Found && Found->IsValid()) { return Found->Get(); }
	if (Missing.Contains(Id)) { return nullptr; }
	const FString Name = Id.ToString();
	// rail (the decades): a plain box (1 m each way) for stand-ins drawn through the chunks until their art exists.
	if (Name == TEXT("stand_in_box"))
	{
		if (UStaticMesh* Box = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"))) { Cache.Add(Id, Box); return Box; }
	}
	// The game's own import (Tools/Editor/import_assets.py), through its manifest: the asset masters, which
	// weather (docs/art/weathering.md) and, for track parts, bend (M_AssetBend).
	if (FWbAssets::Get().Find(Id))
	{
		if (UStaticMesh* Mesh = FWbAssets::Get().LoadMesh(Id))
		{
			Cache.Add(Id, Mesh);
			return Mesh;
		}
	}
	// Otherwise where the temporary rail import put them (Tools/Editor/rail_import_tmp.py: the rail masters, unweathered).
	const FString Candidates[] = {
		FString::Printf(TEXT("/Game/Generated/Rail/%s.%s"), *Name, *Name),
	};
	for (const FString& Path : Candidates)
	{
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Cache.Add(Id, Mesh);
			return Mesh;
		}
	}
	Missing.Add(Id);
	UE_LOG(LogWb, Warning, TEXT("LogWb: rail: mesh %s is not imported (Tools/Editor/rail_import_tmp.py, or import_assets.py)"), *Name);
	return nullptr;
}

UInstancedStaticMeshComponent* WbRail::MakeInstances(AActor* Owner, FName MeshId, int32 CustomFloats, bool bMovable, bool bShadow)
{
	UStaticMesh* Mesh = FindMesh(MeshId);
	if (!Mesh || !Owner) { return nullptr; }
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
	C->SetMobility(bMovable ? EComponentMobility::Movable : EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetGenerateOverlapEvents(false);
	C->SetCastShadow(bShadow);
	C->bAffectDistanceFieldLighting = false;
	C->NumCustomDataFloats = CustomFloats;
	if (!bMovable)
	{
		// The track bends in the vertex shader, but it never moves: its shadows can stay cached.
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
	}
	C->SetupAttachment(Owner->GetRootComponent());
	C->RegisterComponent();
	return C;
}

FVector WbRail::ToUE(const FVector& MapM)
{
	return Wb::ToUE(MapM.X + GRailOrigin.X, MapM.Y + GRailOrigin.Y, MapM.Z + GRailOrigin.Z);
}

void WbRail::SetOrigin(const FVector& MapOffsetM) { GRailOrigin = MapOffsetM; }
FVector WbRail::Origin() { return GRailOrigin; }
