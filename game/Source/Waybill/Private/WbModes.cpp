#include "WbModes.h"
#include "WbProfile.h"

#include "WbAssets.h"
#include "WbCommon.h"
#include "WbMapData.h"
#include "WbRailAssets.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbWeather.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "WbTraffic.h"
#include "WbRailSim.h"
#include "WbSteam.h"
#include "WbCamera.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "wb/api.h"
#include "wb/map.h"
#include "wb/present/object.h"
// The modes' presentation in the core switches each part on by itself as it lands (docs/core/api.md 20, 21, 22).
#if __has_include("wb/present/road_pose.h")
#include "wb/present/road_pose.h"
#define WB_MODES_ROAD 1
#else
#define WB_MODES_ROAD 0
#endif
#if __has_include("wb/present/ship.h")
#include "wb/present/ship.h"
#include "wb/water.h"
#define WB_MODES_SHIPS 1
#else
#define WB_MODES_SHIPS 0
#endif
#if __has_include("wb/station.h")
#include "wb/station.h"
#define WB_MODES_PARTS 1
#else
#define WB_MODES_PARTS 0
#endif
#if defined(WB_HAVE_AIR_POSE)   // the core module's wrappers (WbRailSim.h)
#define WB_MODES_AIR 1
#else
#define WB_MODES_AIR 0
#endif

namespace
{
	UStaticMesh* CubeMesh()
	{
		static UStaticMesh* Cube = nullptr;
		if (!Cube) { Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")); if (Cube) { Cube->AddToRoot(); } }
		return Cube;
	}
	UMaterialInterface* LoadMaterial(const TCHAR* Path)
	{
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, Path);
		if (M) { M->AddToRoot(); }   // held: a plain class's pointer is not seen by the garbage collector
		else { UE_LOG(LogWb, Warning, TEXT("LogWb: modes: material %s is missing (run Tools/Editor/modes_materials.py)"), Path); }
		return M;
	}
	UProceduralMeshComponent* MakeProcMesh(AActor* Owner, UMaterialInterface* Material)
	{
		UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(Owner);
		P->SetMobility(EComponentMobility::Movable);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetCanEverAffectNavigation(false);
		P->SetCastShadow(false);
		P->bAffectDistanceFieldLighting = false;
		P->bVisibleInRayTracing = false;
		P->SetupAttachment(Owner->GetRootComponent());
		P->RegisterComponent();
		if (Material) { P->SetMaterial(0, Material); }
		return P;
	}
	UInstancedStaticMeshComponent* MakeStandIns(AActor* Owner, const FLinearColor& Colour)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(CubeMesh());
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		static UMaterialInterface* Marker = LoadMaterial(TEXT("/Game/Generated/Materials/M_Marker.M_Marker"));
		if (Marker)
		{
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Marker, Owner);
			const FLinearColor Base(0.75f, 0.58f, 0.46f);
			Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(Colour.R / Base.R, Colour.G / Base.G, Colour.B / Base.B));
			C->SetMaterial(0, Mid);
		}
		C->SetupAttachment(Owner->GetRootComponent());
		C->RegisterComponent();
		return C;
	}
	template <typename TBatch>
	void Flush(TBatch& B, int32 Floats)
	{
		UInstancedStaticMeshComponent* C = B.Component.Get();
		if (!C) { return; }
		const bool bNewCount = C->GetInstanceCount() != B.Xf.Num();
		if (bNewCount)
		{
			C->ClearInstances();
			if (B.Xf.Num() > 0) { C->AddInstances(B.Xf, false, true); }
		}
		else if (B.Xf.Num() > 0)
		{
			// perf-gpu (v0.5c: "transparent, jittering" vehicles): a component that keeps per-instance previous transforms
			// must be given them every frame. Unreal 5.8's update without them leaves the previous transform where the
			// instance was added, so the motion vectors (and the upscaler's history) saw every ship and aircraft racing
			// from its first place.
			const bool bPrev = C->PerInstancePrevTransform.Num() == C->GetInstanceCount();
			if (bPrev) { C->BatchUpdateInstancesTransforms(0, B.Xf, B.Prev.Num() == B.Xf.Num() ? B.Prev : B.Xf, true, true, false); }
			else { C->BatchUpdateInstancesTransforms(0, B.Xf, true, true, false); }
		}
		B.Prev = B.Xf;
		// (the custom data, the weathering, changes only when the set of vehicles in the batch does: written then only)
		if (Floats > 0 && B.Custom.Num() == B.Xf.Num() * Floats && (bNewCount || B.Custom != B.LastCustom))
		{
			for (int32 i = 0; i < B.Xf.Num(); ++i) { C->SetCustomData(i, MakeArrayView(&B.Custom[i * Floats], Floats), false); }
			B.LastCustom = B.Custom;
			C->MarkRenderStateDirty();
		}
	}
	/** The frame turned about an axis given in its own coordinates (a propeller's tilted shaft, a gear leg's hinge). */
	FWbRailFrame AboutAxis(const FWbRailFrame& In, const FVector& AxisLocal, double Angle)
	{
		const FVector W = In.Dir(AxisLocal).GetSafeNormal();
		if (W.IsNearlyZero()) { return In; }
		const FQuat Q(W, Angle);
		FWbRailFrame F = In;
		F.X = Q.RotateVector(In.X); F.Y = Q.RotateVector(In.Y); F.Z = Q.RotateVector(In.Z);
		return F;
	}
	/** A strip of foam or vapour: two edges per station, and what the material reads at each. */
	struct FStrip
	{
		TArray<FVector> Verts;        // map metres
		TArray<int32> Tris;
		TArray<FVector2D> UV0, UV1;
		TArray<FLinearColor> Colours;
		void Begin() {}
		/** One station of a strip: left and right edge, along-metres, age seconds, strength, opacity, kind. First = start a new strip. */
		void Add(const FVector& L, const FVector& R, double Along, double Age, float Strength, float Alpha, float Kind, bool bFirst)
		{
			const int32 B = Verts.Num();
			Verts.Add(L); Verts.Add(R);
			UV0.Add(FVector2D(-1.0, Along)); UV0.Add(FVector2D(1.0, Along));
			UV1.Add(FVector2D(Age, Kind)); UV1.Add(FVector2D(Age, Kind));
			Colours.Add(FLinearColor(Strength, 0, 0, Alpha)); Colours.Add(FLinearColor(Strength, 0, 0, Alpha));
			if (!bFirst) { Tris.Append({ B - 2, B, B - 1, B - 1, B, B + 1 }); }
		}
		void Reset() { Verts.Reset(); Tris.Reset(); UV0.Reset(); UV1.Reset(); Colours.Reset(); }
		void Upload(UProceduralMeshComponent* P)
		{
			if (!P) { return; }
			if (Tris.Num() == 0) { P->ClearAllMeshSections(); return; }
			TArray<FVector> UE; UE.Reserve(Verts.Num());
			for (const FVector& V : Verts) { UE.Add(WbRail::ToUE(V)); }
			TArray<FVector> Normals; Normals.Init(FVector::UpVector, Verts.Num());
			TArray<FProcMeshTangent> Tangents; Tangents.Init(FProcMeshTangent(1, 0, 0), Verts.Num());
			const TArray<FVector2D> None;
			P->CreateMeshSection_LinearColor(0, UE, Tris, Normals, UV0, UV1, None, None, Colours, Tangents, false);
		}
	};
	/** A paint slot tinted on a new instanced component (the slot carries only dirt and detail; the colour is the company's). */
	void TintSlot(UInstancedStaticMeshComponent* C, FName Slot, const FLinearColor& Colour, AActor* Owner)
	{
		UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
		if (!M || Slot.IsNone()) { return; }
		const TArray<FStaticMaterial>& Slots = M->GetStaticMaterials();
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			if (Slots[i].MaterialSlotName != Slot && Slots[i].ImportedMaterialSlotName != Slot) { continue; }
			if (UMaterialInterface* Base = C->GetMaterial(i))
			{
				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Owner);
				Mid->SetVectorParameterValue(TEXT("Tint"), Colour);
				C->SetMaterial(i, Mid);
			}
		}
	}
	/** The colour an asset is painted in: the view's, or (alpha below 0) the sidecar's paint_default ("#rrggbb"). */
	FLinearColor PaintOf(const FWbAssetInfo* Info, const FLinearColor& Want, FName& OutSlot)
	{
		OutSlot = NAME_None;
		if (!Info || !Info->Sidecar.IsValid()) { return Want; }
		FString Slot, Hex;
		if (Info->Sidecar->TryGetStringField(TEXT("paint_slot"), Slot)) { OutSlot = FName(*Slot); }
		if (Want.A >= 0.0f) { return FLinearColor(Want.R, Want.G, Want.B, 1.0f); }
		if (Info->Sidecar->TryGetStringField(TEXT("paint_default"), Hex)) { return FLinearColor::FromSRGBColor(FColor::FromHex(Hex)); }
		return FLinearColor(0.5f, 0.5f, 0.5f);
	}
	/** The second paint slot (sidecar paint_slot2) and its colour; none when the art has no second slot or Want2 is unset. */
	FLinearColor Paint2Of(const FWbAssetInfo* Info, const FLinearColor& Want2, FName& OutSlot)
	{
		OutSlot = NAME_None;
		FString Slot, Hex;
		if (!Info || !Info->Sidecar.IsValid() || !Info->Sidecar->TryGetStringField(TEXT("paint_slot2"), Slot)) { return FLinearColor::White; }
		if (Want2.A >= 0.0f) { OutSlot = FName(*Slot); return FLinearColor(Want2.R, Want2.G, Want2.B, 1.0f); }
		if (Info->Sidecar->TryGetStringField(TEXT("paint2_default"), Hex)) { OutSlot = FName(*Slot); return FLinearColor::FromSRGBColor(FColor::FromHex(Hex)); }
		return FLinearColor::White;
	}
	/** A batch's key: the mesh and, when a slot is painted, the colours (a hash, not a string: it is looked up per vehicle per frame). */
	uint64 BatchKey(FName Mesh, FName Slot, const FLinearColor& C, FName Slot2 = NAME_None, const FLinearColor& C2 = FLinearColor::White)
	{
		uint64 K = (uint64(Mesh.GetComparisonIndex().ToUnstableInt()) << 32) | uint64(uint32(Mesh.GetNumber()));
		if (!Slot.IsNone()) { K = K * 1099511628211ull ^ uint64(C.ToFColor(true).DWColor()); }
		if (!Slot2.IsNone()) { K = K * 1099511628211ull ^ (uint64(C2.ToFColor(true).DWColor()) << 1); }
		return K;
	}
	float Smooth01(double X) { const double T = FMath::Clamp(X, 0.0, 1.0); return float(T * T * (3.0 - 2.0 * T)); }
	/**
	 * The company's two colours (docs/art/colour.md section 5): the primary on what is seen from above (roof, crown, fin,
	 * cowls, hull, funnel), the secondary on stripes and accents. Company 0 is the player's. A company keeps its colours
	 * through the decades; age shows in the weathering. Tune modes.livery / modes.livery2 = r g b (linear) for company 0.
	 */
	const FColor GLiveries[12][2] = {
		{ FColor(0x9E, 0x2A, 0x2B), FColor(0xE6, 0xDC, 0xC4) }, { FColor(0x1F, 0x2F, 0x55), FColor(0xC9, 0xA0, 0x3A) },
		{ FColor(0x2E, 0x5A, 0x3F), FColor(0xE3, 0xD7, 0xB5) }, { FColor(0x1F, 0x6E, 0x72), FColor(0xE8, 0xE6, 0xE0) },
		{ FColor(0x2A, 0x4F, 0xA0), FColor(0xB8, 0x30, 0x2C) }, { FColor(0xD2, 0x66, 0x2A), FColor(0x4A, 0x30, 0x22) },
		{ FColor(0x6B, 0x1F, 0x28), FColor(0xB8, 0xBC, 0xBE) }, { FColor(0x6F, 0x9F, 0xC7), FColor(0x22, 0x30, 0x4E) },
		{ FColor(0xC9, 0x9A, 0x2E), FColor(0x1E, 0x1E, 0x1E) }, { FColor(0x4E, 0x8A, 0x3A), FColor(0xE8, 0xE6, 0xE0) },
		{ FColor(0x5C, 0x2D, 0x7E), FColor(0xE8, 0xC2, 0x30) }, { FColor(0xE8, 0xE6, 0xE0), FColor(0xC4, 0x28, 0x2C) } };
	[[maybe_unused]] FLinearColor Livery(int32 Company)
	{
		const int32 I = ((Company % 12) + 12) % 12;
		const FLinearColor C = FLinearColor::FromSRGBColor(GLiveries[I][0]);
		return I == 0 ? FWbTune::Get().C(TEXT("modes.livery"), C) : C;
	}
	[[maybe_unused]] FLinearColor Livery2(int32 Company)
	{
		const int32 I = ((Company % 12) + 12) % 12;
		const FLinearColor C = FLinearColor::FromSRGBColor(GLiveries[I][1]);
		return I == 0 ? FWbTune::Get().C(TEXT("modes.livery2"), C) : C;
	}
}

// ---- Ships -------------------------------------------------------------------------------------------------

void FWbShips::Init(AActor* InOwner, FWbSteam* InSteam)
{
	Owner = InOwner;
	Steam = InSteam;
	FoamMaterial = LoadMaterial(TEXT("/Game/Generated/Materials/Modes/M_WbWake.M_WbWake"));
}

FWbShips::FBatch& FWbShips::Hulls(FName Mesh, FName PaintSlot, const FLinearColor& Paint, FName PaintSlot2, const FLinearColor& Paint2)
{
	FBatch& B = Batches.FindOrAdd(BatchKey(Mesh, PaintSlot, Paint, PaintSlot2, Paint2));
	if (!B.Component.IsValid() && Owner)
	{
		if (UInstancedStaticMeshComponent* C = WbRail::MakeInstances(Owner, Mesh, WbWeather::NumFloats, true))
		{
			C->SetHasPerInstancePrevTransforms(true);
			TintSlot(C, PaintSlot, Paint, Owner);
			TintSlot(C, PaintSlot2, Paint2, Owner);
			B.Component = C;
		}
	}
	return B;
}

namespace
{
	// perf (night 5): a ship asset's sidecar numbers, read once (they were read from its JSON for every ship every frame).
	struct FWbShipDims { bool bLength = false, bBeam = false, bDraught = false, bFoil = false; double Length = 0.0, Beam = 0.0, Full = 0.0, Empty = 0.0, FoilLift = 0.0, FoilKmh = 0.0; };
	const FWbShipDims& ShipDims(FName Asset, const FWbAssetInfo* Info)
	{
		static FWbShipDims None;
		static TMap<FName, FWbShipDims> Cache;
		if (!Info || !Info->Sidecar.IsValid()) { return None; }
		if (const FWbShipDims* Found = Cache.Find(Asset)) { return *Found; }
		FWbShipDims D;
		const TSharedPtr<FJsonObject>& J = Info->Sidecar;
		D.bLength = J->TryGetNumberField(TEXT("length"), D.Length);
		D.bBeam = J->TryGetNumberField(TEXT("beam"), D.Beam);
		D.bDraught = J->TryGetNumberField(TEXT("draught"), D.Full) && J->TryGetNumberField(TEXT("draught_empty"), D.Empty) && D.Full > D.Empty;
		D.bFoil = J->TryGetNumberField(TEXT("foil_lift"), D.FoilLift) && J->TryGetNumberField(TEXT("foil_speed_kmh"), D.FoilKmh) && D.FoilLift > 0.0;
		return Cache.Add(Asset, D);
	}
	// perf (night 5): ships and wakes are drawn only within this of the camera (map metres, rail origin), set by Update
	FVector2D GShipsCamera(0.0, 0.0);
	double GShipsDrawSq = TNumericLimits<double>::Max();
}

void FWbShips::Update(const TArray<FWbShipView>& Ships, double GameSeconds, const FVector& CameraMap)
{
	if (!Owner) { return; }
	const double Dt = FMath::Clamp(GameSeconds - Clock, 0.0, 0.5);
	Clock = GameSeconds;
	for (TPair<uint64, FBatch>& B : Batches) { B.Value.Xf.Reset(); B.Value.Custom.Reset(); }
	Stand.Xf.Reset();
	const FVector Origin = WbRail::Origin();
	for (TPair<uint64, FFunnel>& F : Funnels) { F.Value.bUsed = false; }
	// perf (night 5): far ships are not drawn (their trails are still kept): every ship and wake on a 32 km map was posed
	// and drawn each frame. modes.ship_draw_m (3000), or three times the camera's height when it is higher up.
	GShipsCamera = FVector2D(CameraMap.X, CameraMap.Y);
	GShipsDrawSq = CameraMap.Z > -1e8 ? FMath::Square(FMath::Max(double(FWbTune::Get().F(TEXT("modes.ship_draw_m"), 3000.0f)), 3.0 * FMath::Abs(CameraMap.Z))) : TNumericLimits<double>::Max();
	for (const FWbShipView& S : Ships)
	{
		if (!S.bVisible) { continue; }
		FHistory& H = Histories.FindOrAdd(S.Id);
		const FWbAssetInfo* Info = S.Asset.IsNone() ? nullptr : FWbAssets::Get().Find(S.Asset);
		const FWbShipDims& Dims = ShipDims(S.Asset, Info);
		const double Length = Dims.bLength ? Dims.Length : S.Length, Beam = Dims.bBeam ? Dims.Beam : S.Beam;
		H.Length = Length; H.Beam = Beam; H.Water = S.Water; H.Seen = GameSeconds;
		// The trail: where the hull's middle has been, every metre and a half (newest first).
		if (!H.bHave || FVector2D::DistSquared(H.Last, S.Pos) > 2.25)
		{
			FTrailPoint P;
			P.Pos = S.Pos; P.Dir = S.Dir; P.Z = S.WaterZ; P.Born = GameSeconds; P.Speed = FMath::Abs(S.Speed);
			P.Dist = H.bHave ? FVector2D::Distance(H.Last, S.Pos) : 0.0;
			H.Points.Add(P);   // perf (night 5): oldest first from H.Start (a ring; it was an insert at the front)
			H.Last = S.Pos;
			H.bHave = true;
		}
		if (FVector2D::DistSquared(S.Pos, GShipsCamera) > GShipsDrawSq) { H.bBody = false; H.bHaveDir = false; continue; }   // perf (night 5): far
		// The hull: it squats by the stern and lifts its bow a little with speed, and rolls and pitches on the water
		// (the sea far more than a canal). Its own clock (the game's) keeps the motion in step with the game speed.
		const double Speed = FMath::Abs(S.Speed);
		const double Sea = S.Water == 1 ? 1.0 : 0.18;
		const double Phase = double(S.Id % 97) * 0.731;
		const double Scale = FMath::Clamp(30.0 / FMath::Max(Length, 5.0), 0.25, 2.0);   // a long hull moves slower and less
		// A hull turning at speed heels outward a little, and settles back as the turn ends (eased: it has weight).
		{
			const double Turn = H.bHaveDir && Dt > 1e-4 ? FMath::Asin(FMath::Clamp(H.PrevDir.X * S.Dir.Y - H.PrevDir.Y * S.Dir.X, -1.0, 1.0)) / Dt : 0.0;   // rad/s, + to the left
			const double WantHeel = FMath::Clamp(Turn * Speed * (S.Water == 1 ? 8.0 : 4.0), -3.5, 3.5);   // degrees, outward: about 8 per m/s^2 of turn
			H.Heel += (WantHeel - H.Heel) * (1.0 - FMath::Exp(-Dt / 2.5));
			H.PrevDir = S.Dir; H.bHaveDir = true;
		}
		const double Roll = FMath::DegreesToRadians(Sea * Scale * (1.6 * FMath::Sin(GameSeconds * 0.9 * FMath::Sqrt(Scale) + Phase) + 0.6 * FMath::Sin(GameSeconds * 1.7 + Phase * 2.1)) + H.Heel);
		const double Pitch = FMath::DegreesToRadians(Sea * Scale * 0.7 * FMath::Sin(GameSeconds * 0.63 * FMath::Sqrt(Scale) + Phase * 1.3)
			+ FMath::Clamp(Speed * Speed * 0.004 * Scale, 0.0, 0.9));
		const double Heave = Sea * Scale * 0.12 * FMath::Sin(GameSeconds * 0.8 + Phase * 0.7) - FMath::Clamp(Speed * 0.012, 0.0, 0.12);
		const FVector Fwd2(S.Dir.X, S.Dir.Y, 0.0);
		const FVector Side = FVector::CrossProduct(Fwd2, FVector::UpVector);
		FVector Forward = (Fwd2 * FMath::Cos(Pitch) + FVector::UpVector * FMath::Sin(Pitch)).GetSafeNormal();
		FVector Up = (FVector::UpVector * FMath::Cos(Roll) + Side * FMath::Sin(Roll));
		Up = (Up - Forward * FVector::DotProduct(Up, Forward)).GetSafeNormal();
		// An empty hull rides high: lifted by the sidecar's draught less its draught_empty, eased over about six seconds
		// as the hold fills or empties (the art's z = 0 is the loaded waterline).
		double Lift = 0.0;
		{
			const double Want = S.bLoaded ? 1.0 : 0.0;
			H.Laden = H.Laden < 0.0 ? Want : FMath::Clamp(H.Laden + FMath::Clamp(Want - H.Laden, -Dt / 6.0, Dt / 6.0), 0.0, 1.0);
			if (Dims.bDraught)
			{
				Lift = (Dims.Full - Dims.Empty) * (1.0 - double(Smooth01(H.Laden)));
			}
		}
		// A hydrofoil rises onto its foils above foil_speed_kmh (eased over about 4 s, the bow a degree up while it climbs)
		// and settles back as it slows.
		double FoilPitch = 0.0;
		{
			const double FoilLift = Dims.FoilLift, FoilKmh = Dims.FoilKmh;
			if (Dims.bFoil)
			{
				const double Want = Speed * 3.6 > FoilKmh ? 1.0 : 0.0;
				const double Was = H.Foil;
				H.Foil = FMath::Clamp(H.Foil + FMath::Clamp(Want - H.Foil, -Dt / 4.0, Dt / 4.0), 0.0, 1.0);
				Lift += FoilLift * double(Smooth01(H.Foil));
				FoilPitch = H.Foil > Was ? FMath::DegreesToRadians(1.0) * FMath::Sin(UE_DOUBLE_PI * H.Foil) : 0.0;
			}
		}
		if (FoilPitch != 0.0)
		{
			Forward = (Forward * FMath::Cos(FoilPitch) + Up * FMath::Sin(FoilPitch)).GetSafeNormal();
			Up = (Up - Forward * FVector::DotProduct(Up, Forward)).GetSafeNormal();
		}
		const FVector At(S.Pos.X, S.Pos.Y, S.WaterZ + Heave + Lift);
		H.bBody = false;
		if (Info && WbRail::FindMesh(S.Asset))
		{
			const FWbRailFrame Body = FWbRailFrame::Facing(At - Origin, Forward, Up);
			H.Body = Body; H.bBody = true;
			float Weather[WbWeather::NumFloats];
			WbWeather::Fill(Weather, 0.5f, 1.0f, WbWeather::ForVehicle(*Info, S.Id));
			FName Slot;
			const FLinearColor Paint = PaintOf(Info, S.Livery, Slot);
			FName Slot2;
			const FLinearColor Paint2 = Paint2Of(Info, S.Livery2, Slot2);
			FBatch& B = Hulls(S.Asset, Slot, Paint, Slot2, Paint2);
			B.Xf.Add(Body.ToUE());
			B.Custom.Append(Weather, WbWeather::NumFloats);
			// Smoke from the funnels (coal smoke, climbing) or a motor ship's exhausts (a thin grey breath), harder under way.
			if (Steam)
			{
				int32 K = 0;
				for (const TPair<FName, FVector>& Anchor : Info->Anchors)
				{
					const FString A = Anchor.Key.ToString();
					const bool bFunnel = A.StartsWith(TEXT("funnel")), bExhaust = A.StartsWith(TEXT("exhaust")) || A.StartsWith(TEXT("vent"));
					if (!bFunnel && !bExhaust) { continue; }
					FFunnel& F = Funnels.FindOrAdd((uint64(S.Id) << 8) | uint64(K++));
					// (a motor's exhaust is the vent kind, a breath gone in seconds: the hearth kind settled into a layer just over
					// the water and trailed behind the boat as a dotted row of grey blobs)
					if (F.Handle == INDEX_NONE) { const uint8 Kind = bFunnel ? 1 : 3; F.Kind = Kind; F.Handle = SpareFunnels[Kind].Num() ? SpareFunnels[Kind].Pop() : Steam->AddChimney(Body.Point(Anchor.Value), 0.0f, Kind); }
					F.bUsed = true;
					Steam->MoveChimney(F.Handle, Body.Point(Anchor.Value));   // rail space, as the steam draws it
					Steam->SetChimneyStrength(F.Handle, bFunnel ? float(0.55 + 0.45 * FMath::Clamp(Speed / 3.0, 0.0, 1.0)) : float(0.35 + 0.45 * FMath::Clamp(Speed / 3.0, 0.0, 1.0)));
				}
			}
			// A hydrofoil on its foils throws a white plume of spray from its stern (the steam's vent kind: white, gone in seconds).
			if (Steam && H.Foil > 0.3)
			{
				if (const FVector* Stern = Info->Anchors.Find(FName(TEXT("stern"))))
				{
					FFunnel& F = Funnels.FindOrAdd((uint64(S.Id) << 8) | 0xFFull);
					const FVector SprayAt = Body.Point(FVector(Stern->X, Stern->Y, 0.0)) - FVector(0, 0, Lift - 0.2);
					if (F.Handle == INDEX_NONE) { F.Kind = 2; F.Handle = SpareFunnels[2].Num() ? SpareFunnels[2].Pop() : Steam->AddChimney(SprayAt, 0.0f, 2); }
					F.bUsed = true;
					Steam->MoveChimney(F.Handle, SprayAt);
					Steam->SetChimneyStrength(F.Handle, float(1.2 * H.Foil * FMath::Clamp(Speed / 12.0, 0.0, 1.5)));
				}
			}
			// The skipper's car on the aft deck (the art's car anchor), turned across the boat.
			if (const FVector* CarAt = Info->Anchors.Find(FName(TEXT("car"))))
			{
				static const FName CarAsset(TEXT("car_1965_a"));
				if (WbRail::FindMesh(CarAsset))
				{
					FName CarSlot;
					const FLinearColor CarPaint = PaintOf(FWbAssets::Get().Find(CarAsset), FLinearColor::FromSRGBColor(FColor(124, 30, 28)), CarSlot);   // a maroon saloon
					FBatch& CB = Hulls(CarAsset, CarSlot, CarPaint);
					CB.Xf.Add(Body.Child(*CarAt).AboutZ(UE_DOUBLE_HALF_PI).ToUE());
					CB.Custom.Append(Weather, WbWeather::NumFloats);
				}
			}
			// Navigation lights: red to port, green to starboard, white at the masthead.
			if (Lamps)
			{
				static const FName Port(TEXT("light_port")), Star(TEXT("light_starboard")), Mast(TEXT("light_mast"));
				if (const FVector* A = Info->Anchors.Find(Port)) { Lamps->Add({ Body.Point(*A) + Origin, FLinearColor(1.0f, 0.12f, 0.08f), 6.0f, 0.6f }); }
				if (const FVector* A = Info->Anchors.Find(Star)) { Lamps->Add({ Body.Point(*A) + Origin, FLinearColor(0.15f, 1.0f, 0.35f), 6.0f, 0.6f }); }
				if (const FVector* A = Info->Anchors.Find(Mast)) { Lamps->Add({ Body.Point(*A) + Origin, FLinearColor(1.0f, 0.95f, 0.85f), 6.0f, 0.6f }); }
			}
			// Paddle wheels, rotor sails and radar turn (sidecar parts of kind rotor).
			H.Rolled += Speed * Dt;
			// The load: only the cargo parts whose "cargo" list holds what it carries; if none does, those for any ("*" or
			// no list). A heap with "fill": "scale_z" rises from 0.4 to full height with the load, about its origin.
			const TArray<FCargoSel>& Sel = CargoSelOf(*Info);
			bool bListed = false;
			if (S.bLoaded && !S.Cargo.IsNone())
			{
				for (int32 p = 0; p < Info->Parts.Num() && p < Sel.Num(); ++p) { bListed = bListed || (Info->Parts[p].Kind == TEXT("cargo") && Sel[p].Cargo.Contains(S.Cargo)); }
			}
			for (int32 p = 0; p < Info->Parts.Num(); ++p)
			{
				const FWbAssetPart& Part = Info->Parts[p];
				if (!WbRail::FindMesh(Part.Mesh)) { continue; }
				if (Part.Kind == TEXT("cargo"))
				{
					if (!S.bLoaded || !Sel.IsValidIndex(p)) { continue; }
					const FCargoSel& C = Sel[p];
					if (bListed ? !C.Cargo.Contains(S.Cargo) : !C.bAny) { continue; }
					FTransform Xf = Body.Child(Part.At).ToUE();
					if (C.bFillZ) { Xf.SetScale3D(FVector(1.0, 1.0, FMath::Lerp(0.4, 1.0, FMath::Clamp(S.LoadFrac, 0.0, 1.0)))); }
					FBatch& CB = Hulls(Part.Mesh);
					CB.Xf.Add(Xf);
					CB.Custom.Append(Weather, WbWeather::NumFloats);
					continue;
				}
				if (Part.Kind == TEXT("sail"))
				{
					// a sail set under way, furled alongside ("show": "moving" or "still")
					FString Show;
					if (Part.Json.IsValid()) { Part.Json->TryGetStringField(TEXT("show"), Show); }
					if ((Show == TEXT("moving")) != (Speed > 0.5)) { continue; }
					FBatch& SB = Hulls(Part.Mesh, Slot, Paint, Slot2, Paint2);
					SB.Xf.Add(Body.Child(Part.At).ToUE());
					SB.Custom.Append(Weather, WbWeather::NumFloats);
					continue;
				}
				if (Part.Kind != TEXT("rotor")) { continue; }
				double R = 1.0;
				if (Part.Json.IsValid()) { Part.Json->TryGetNumberField(TEXT("radius"), R); }
				FWbRailFrame F = Body.Child(Part.At);
				if (FMath::Abs(Part.Axis.X) > 0.5) { F = F.AboutX(-H.Rolled / FMath::Max(R, 0.3) * 0.9); }        // a paddle wheel: rolls with the way made
				else
				{
					// radar about once every three seconds; a rotor sail (its mesh says so) far faster, as fast as the wind is used
					const bool bSail = Part.Mesh.ToString().EndsWith(TEXT("_rotor"));
					F = F.AboutZ(GameSeconds * (bSail ? 6.0 + 4.0 * FMath::Clamp(Speed / 5.0, 0.0, 1.0) : 2.1));
				}
				FBatch& PB = Hulls(Part.Mesh);
				PB.Xf.Add(F.ToUE());
				PB.Custom.Append(Weather, WbWeather::NumFloats);
			}
		}
		else
		{
			// A stand-in: the hull as a box of its size, a third of it under water. Never for a film.
			const FVector ForwardUE(Forward.X, -Forward.Y, Forward.Z), UpUE(Up.X, -Up.Y, Up.Z);
			const FQuat Rot = FRotationMatrix::MakeFromXZ(ForwardUE, UpUE).ToQuat();
			const double Height = S.Draught + 1.6;
			Stand.Xf.Add(FTransform(Rot, WbRail::ToUE(At + Up * (Height * 0.5 - S.Draught)), FVector(Length, Beam, Height)));
		}
	}
	for (auto It = Funnels.CreateIterator(); It; ++It)
	{
		if (It.Value().bUsed) { continue; }
		if (Steam) { Steam->SetChimneyStrength(It.Value().Handle, 0.0f); }
		SpareFunnels[It.Value().Kind & 3].Add(It.Value().Handle);
		It.RemoveCurrent();
	}
	// Forget ships gone for longer than their wake lasts.
	for (auto It = Histories.CreateIterator(); It; ++It) { if (GameSeconds - It.Value().Seen > 120.0 || GameSeconds < It.Value().Seen - 1.0) { It.RemoveCurrent(); } }
	for (TPair<uint64, FBatch>& B : Batches) { Flush(B.Value, WbWeather::NumFloats); }
	if (Stand.Xf.Num() > 0 && !Stand.Component.IsValid()) { Stand.Component = MakeStandIns(Owner, FLinearColor(0.10f, 0.11f, 0.13f)); }
	Flush(Stand, 0);
	BuildFoam(Ships, GameSeconds);
	// The waves in the water itself (M_Water, wb_ground.py "ships"): the four moving hulls nearest the camera.
	if (const AWbTerrain* Terrain = AWbTerrain::Get(Owner))
	{
		if (UMaterialInstanceDynamic* Water = Terrain->GetWaterMaterial())
		{
			TArray<const FWbShipView*> Near;
			for (const FWbShipView& S : Ships) { if (S.bVisible && FMath::Abs(S.Speed) > 0.2) { Near.Add(&S); } }
			Near.Sort([&CameraMap](const FWbShipView& A, const FWbShipView& B) { return FVector2D::DistSquared(A.Pos, FVector2D(CameraMap)) < FVector2D::DistSquared(B.Pos, FVector2D(CameraMap)); });
			FLinearColor Speeds(0, 0, 0, 0), Lengths(0, 0, 0, 0);
			static const FName Names[4] = { TEXT("ShipP0"), TEXT("ShipP1"), TEXT("ShipP2"), TEXT("ShipP3") };
			for (int32 i = 0; i < 4; ++i)
			{
				FLinearColor P(0, 0, 1, 0);
				if (Near.IsValidIndex(i))
				{
					const FWbShipView& S = *Near[i];
					const FHistory* H = Histories.Find(S.Id);
					const double L = H ? H->Length : S.Length;
					const FVector2D Dir = S.Speed >= 0.0 ? S.Dir : -S.Dir;
					const FVector2D Bow = S.Pos + Dir * (L * 0.5) + FVector2D(Origin.X, Origin.Y);
					P = FLinearColor(float(Bow.X), float(Bow.Y), float(Dir.X), float(Dir.Y));
					Speeds.Component(i) = float(FMath::Abs(S.Speed));
					Lengths.Component(i) = float(L);
				}
				Water->SetVectorParameterValue(Names[i], P);
			}
			Water->SetVectorParameterValue(TEXT("ShipS"), Speeds);
			Water->SetVectorParameterValue(TEXT("ShipL"), Lengths);
		}
	}
}

const TArray<FWbShips::FCargoSel>& FWbShips::CargoSelOf(const FWbAssetInfo& Info)
{
	if (const TArray<FCargoSel>* Found = CargoSels.Find(Info.Id)) { return *Found; }
	TArray<FCargoSel>& Out = CargoSels.Add(Info.Id);
	for (const FWbAssetPart& Part : Info.Parts)
	{
		FCargoSel& C = Out.AddDefaulted_GetRef();
		if (Part.Kind != TEXT("cargo") || !Part.Json.IsValid()) { continue; }
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Part.Json->TryGetArrayField(TEXT("cargo"), List) && List)
		{
			C.bAny = false;
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const FString Id = V.IsValid() ? V->AsString() : FString();
				if (Id == TEXT("*")) { C.bAny = true; } else if (!Id.IsEmpty()) { C.Cargo.Add(FName(*Id)); }
			}
		}
		FString Fill;
		C.bFillZ = Part.Json->TryGetStringField(TEXT("fill"), Fill) && Fill == TEXT("scale_z");
	}
	return Out;
}

void FWbShips::BuildFoam(const TArray<FWbShipView>& Ships, double Now)
{
	if (!Foam.IsValid()) { Foam = MakeProcMesh(Owner, FoamMaterial); }
	FStrip Strip;
	FWbTune& Tune = FWbTune::Get();
	const double Kelvin = FMath::Tan(FMath::DegreesToRadians(19.47));
	const double LifeScale = Tune.F(TEXT("modes.wake_life"), 1.0f);
	TMap<uint32, const FWbShipView*> Now_;
	for (const FWbShipView& S : Ships) { if (S.bVisible) { Now_.Add(S.Id, &S); } }
	for (TPair<uint32, FHistory>& Pair : Histories)
	{
		FHistory& H = Pair.Value;
		const double L = H.Length, B = H.Beam;
		// How long the churned water stays white: a narrowboat's wash is gone in half a minute, a ship's at sea lingers.
		const double Life = LifeScale * (H.Water == 1 ? 70.0 : 32.0) * FMath::Clamp(FMath::Sqrt(L / 30.0), 0.6, 2.2);
		// perf (night 5): the trail is a ring, oldest first from H.Start: the old end is dropped by moving the start
		while (H.Points.Num() - H.Start > 2 && Now - H.Points[H.Start].Born > Life) { ++H.Start; }
		H.Start = FMath::Max(H.Start, H.Points.Num() - 400);
		if (H.Start > 256) { H.Points.RemoveAt(0, H.Start, EAllowShrinking::No); H.Start = 0; }
		if (H.bHave && FVector2D::DistSquared(H.Last, GShipsCamera) > GShipsDrawSq) { continue; }   // perf (night 5): far, no foam
		const FWbShipView* Live = nullptr;
		if (const FWbShipView* const* Found = Now_.Find(Pair.Key)) { Live = *Found; }
		// The stations: the hull's middle now, then where it has been.
		struct FSt { FVector2D Pos, Dir; double Z, Age, Speed, Along; };
		TArray<FSt> Sts;
		if (Live) { Sts.Add({ Live->Pos, Live->Dir, Live->WaterZ, 0.0, FMath::Abs(Live->Speed), 0.0 }); }
		double Along = 0.0;
		for (int32 i = H.Points.Num() - 1; i >= H.Start; --i)   // newest first
		{
			const FTrailPoint& P = H.Points[i];
			if (Sts.Num() > 0) { Along += FVector2D::Distance(Sts.Last().Pos, P.Pos); }
			if (Sts.Num() > 0 && FVector2D::DistSquared(Sts.Last().Pos, P.Pos) < 0.01) { continue; }
			Sts.Add({ P.Pos, P.Dir, P.Z, Now - P.Born, P.Speed, Along });
		}
		if (Sts.Num() < 2) { continue; }
		const double SpeedNow = Live ? FMath::Abs(Live->Speed) : 0.0;
		const double Lift = 0.035;   // over the water: the foam lies on it
		// 1. The wash: the propeller's churned water from the stern, widening and breaking up as it ages.
		bool bFirst = true;
		for (const FSt& S : Sts)
		{
			const FVector2D N(-S.Dir.Y, S.Dir.X);
			const FVector2D Stern = S.Pos - S.Dir * (L * 0.5);
			const double W = B * (0.28 + 0.12 * FMath::Sqrt(S.Age)) + 0.2;
			const double Fade = 1.0 - Smooth01(S.Age / Life);
			// How hard the screw works for the hull: a narrowboat at walking pace only stirs flecks, a steamer at speed churns.
			const float Strength = float(FMath::Clamp((S.Speed - 0.6) / 4.5 * FMath::Sqrt(FMath::Max(B, 1.0) / 4.0), 0.0, 1.0));
			// (water, 2026-11-16: a barge at walking pace left a full white trail, flecks of noise round every canal boat)
			const float A = float(Fade * FMath::Clamp(S.Speed / 1.5, 0.0, 1.0) * Smooth01(S.Age / 0.6 + 0.2)) * (0.3f + 0.7f * Strength);
			const FVector Lp(Stern.X + N.X * W, Stern.Y + N.Y * W, S.Z + Lift), Rp(Stern.X - N.X * W, Stern.Y - N.Y * W, S.Z + Lift);
			Strip.Add(Lp, Rp, S.Along, S.Age, Strength, A, 0.0f, bFirst);
			bFirst = false;
		}
		// 2. The two arms of the wedge: lines of breaking crests behind the bow, spreading at 19.5 degrees. They only
		// break white when the hull is fast for its size (a narrowboat at walking pace leaves smooth water).
		const double Froude = SpeedNow / FMath::Sqrt(9.81 * FMath::Max(L, 3.0));
		for (const double Sign : { 1.0, -1.0 })
		{
			bFirst = true;
			for (const FSt& S : Sts)
			{
				const FVector2D N(-S.Dir.Y, S.Dir.X);
				const FVector2D Bow = S.Pos + S.Dir * (L * 0.5);
				const double X = S.Along;   // metres behind the bow now
				const double Out = B * 0.5 + X * Kelvin;
				const double W = 0.35 + 0.035 * X + 0.2 * FMath::Sqrt(S.Age);
				const double Speedy = FMath::Clamp((S.Speed / FMath::Sqrt(9.81 * FMath::Max(L, 3.0)) - 0.08) * 4.0, 0.0, 1.0);
				const double Fade = (1.0 - Smooth01(S.Age / (Life * 0.6))) * (1.0 - Smooth01(X / (6.0 * L + 40.0)));
				const float A = float(Fade * Speedy * Smooth01(X / (0.3 * L + 1.0)));
				const FVector2D C = Bow + N * (Sign * Out);
				const FVector Lp(C.X + N.X * W, C.Y + N.Y * W, S.Z + Lift), Rp(C.X - N.X * W, C.Y - N.Y * W, S.Z + Lift);
				Strip.Add(Lp, Rp, S.Along, S.Age, float(Speedy), A, 1.0f, bFirst);
				bFirst = false;
				if (X > 6.0 * L + 40.0) { break; }
			}
		}
		// 3. The bow wave, with the hull: white water pushed up at the stem and running down both sides of it.
		if (Live && SpeedNow > 0.3)
		{
			const FVector2D D = Live->Dir, N(-D.Y, D.X);
			const float Strength = float(FMath::Clamp(Froude * 2.5, 0.0, 1.0));
			const float A = float(FMath::Clamp(Froude * 3.0, 0.0, 0.9));
			for (const double Sign : { 1.0, -1.0 })
			{
				for (int32 i = 0; i <= 8; ++i)
				{
					const double T = i / 8.0;                       // 0 the stem .. 1 a third of the way aft
					const double X = L * 0.5 - T * L * 0.38;        // along the hull from its middle
					const double Flare = B * 0.5 * FMath::Min(1.0, 0.25 + T * 2.2) + 0.03 + T * 0.3;
					const double W = 0.10 + T * (0.25 + 0.008 * L);
					const FVector2D C = Live->Pos + D * X + N * (Sign * (Flare + W * 0.6));
					const FVector Lp(C.X + N.X * W, C.Y + N.Y * W, Live->WaterZ + Lift + 0.01), Rp(C.X - N.X * W, C.Y - N.Y * W, Live->WaterZ + Lift + 0.01);
					Strip.Add(Lp, Rp, -X, 0.0, Strength, float(A * (1.0 - T * 0.55)), 2.0f, i == 0);
				}
			}
		}
	}
	FoamVerts = Strip.Verts.Num();
	Strip.Upload(Foam.Get());
}

// ---- Aircraft ----------------------------------------------------------------------------------------------

void FWbAir::Init(AActor* InOwner)
{
	Owner = InOwner;
	TrailMaterial = LoadMaterial(TEXT("/Game/Generated/Materials/Modes/M_WbContrail.M_WbContrail"));
	DiscMaterial = LoadMaterial(TEXT("/Game/Generated/Materials/Modes/M_WbPropDisc.M_WbPropDisc"));   // missing: blades only, never an opaque disc
}

FWbAir::FBatch& FWbAir::Bodies(FName Mesh, FName PaintSlot, const FLinearColor& Paint, FName PaintSlot2, const FLinearColor& Paint2)
{
	FBatch& B = Batches.FindOrAdd(BatchKey(Mesh, PaintSlot, Paint, PaintSlot2, Paint2));
	if (!B.Component.IsValid() && Owner)
	{
		if (UInstancedStaticMeshComponent* C = WbRail::MakeInstances(Owner, Mesh, WbWeather::NumFloats, true))
		{
			C->SetHasPerInstancePrevTransforms(true);
			TintSlot(C, PaintSlot, Paint, Owner);
			TintSlot(C, PaintSlot2, Paint2, Owner);
			B.Component = C;
		}
	}
	return B;
}

FWbAir::FBatch& FWbAir::Discs(FName Mesh)
{
	// a propeller's blur: its own translucent material on every slot (M_WbPropDisc, modes_materials.py), no shadow
	FBatch& B = Batches.FindOrAdd(BatchKey(Mesh, NAME_None, FLinearColor::White) ^ 0x9E3779B97F4A7C15ull);
	if (!B.Component.IsValid() && Owner)
	{
		if (UInstancedStaticMeshComponent* C = WbRail::MakeInstances(Owner, Mesh, WbWeather::NumFloats, true, false))
		{
			C->bDisallowNanite = true;   // translucent: drawn by the ordinary mesh path, not Nanite
			for (int32 i = 0; i < C->GetNumMaterials(); ++i) { C->SetMaterial(i, DiscMaterial); }
			B.Component = C;
		}
	}
	return B;
}

void FWbAir::Update(const TArray<FWbAircraftView>& InAircraft, double GameSeconds, const FVector& CameraMap)
{
	if (!Owner) { return; }
	const double Dt = FMath::Clamp(GameSeconds - Clock, 0.0, 1.0);
	Clock = GameSeconds;
	// The gear travels for eight seconds between up and down.
	TArray<FWbAircraftView> Aircraft = InAircraft;
	for (FWbAircraftView& A : Aircraft)
	{
		double* G = GearNow.Find(A.Id);
		if (!G) { G = &GearNow.Add(A.Id, A.Gear); }
		*G = A.Gear > *G ? FMath::Min(A.Gear, *G + Dt / 8.0) : FMath::Max(A.Gear, *G - Dt / 8.0);
		A.Gear = *G;
		A.bGearDown = *G > 0.5;
	}
	// Motion with weight (presentation only; the core's path is kept, its attitude is not taken as it is): the nose comes
	// up about the main wheels at rotation speed and the aircraft lifts off a beat later; it flares before touchdown, mains
	// first, and lowers its nose on the roll-out; it rolls into and out of turns over about two seconds; a taildragger lifts
	// its tail on the take-off roll and drops it after landing; a little pitch and roll in the air; the oleos squat at touchdown.
	for (TPair<uint32, FAttitude>& P : Attitudes) { P.Value.bSeen = false; }
	for (FWbAircraftView& A : Aircraft)
	{
		FAttitude& S = Attitudes.FindOrAdd(A.Id);
		{
			// what the core (or the demo) gives: heading, pitch and bank out of its forward and up
			const FVector F0 = A.Forward.GetSafeNormal();
			A.Heading = FMath::Atan2(F0.X, F0.Y);
			A.CorePitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(F0.Z, -1.0, 1.0)));
			const FVector Rt(FMath::Cos(A.Heading), -FMath::Sin(A.Heading), 0.0);
			const FVector U0 = FVector::CrossProduct(Rt, F0).GetSafeNormal(), Rr = FVector::CrossProduct(F0, U0);
			A.CoreBank = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(A.Up, Rr), FVector::DotProduct(A.Up, U0)));
			A.bOnGround = A.bOnGround && A.AboveGround < 0.5;
		}
		const FWbAssetInfo* Info = A.Asset.IsNone() ? nullptr : FWbAssets::Get().Find(A.Asset);
		double GroundPitch = 0.0;
		if (Info && Info->Sidecar.IsValid()) { Info->Sidecar->TryGetNumberField(TEXT("ground_pitch_deg"), GroundPitch); }
		const bool bTail = GroundPitch > 0.5;
		const double Speed = FMath::Abs(A.Speed);
		const double Vr = A.RotateSpeed > 1.0 ? A.RotateSpeed : 60.0, Va = Vr / 1.25;
		const double Rotate = bTail ? 3.0 : (A.bJet ? 9.0 : 7.0), Flare = bTail ? 2.0 : (A.bJet ? 3.5 : 4.5), FlareH = A.bJet ? 14.0 : 8.0;
		double WantPitch = 0.0, WantBank = 0.0, WantTail = 1.0;
		if (!A.bOnGround)
		{
			WantPitch = A.CorePitch;
			WantBank = FMath::Clamp(A.CoreBank, -30.0, 30.0);   // an airliner's turn: never steeper than 30 degrees (the demo asked 55)
			if ((A.Phase == 9 || A.Phase == 10) && A.AboveGround < FlareH)
			{
				WantPitch = FMath::Lerp(WantPitch, Flare, double(Smooth01(1.0 - A.AboveGround / FlareH)));
			}
		}
		else if (A.Phase == 4)
		{
			WantPitch = Rotate * double(Smooth01((Speed - 0.9 * Vr) / (0.1 * Vr)));
			WantTail = double(Smooth01((Speed - 0.3 * Vr) / (0.3 * Vr)));
		}
		else if (A.Phase == 10)
		{
			WantPitch = Flare * double(Smooth01((Speed - 0.72 * Va) / (0.2 * Va)));   // the nose comes down as the roll slows
			WantTail = double(Smooth01((Speed - 0.3 * Vr) / (0.3 * Vr)));
		}
		else { WantTail = 0.0; }
		if (!S.bHave) { S.Pitch = WantPitch; S.Bank = WantBank; S.Tail = WantTail; S.PrevAbove = A.AboveGround; S.bHave = true; }
		const auto Ease = [Dt](double& V, double Want, double Tau, double RateUp, double RateDown)
		{
			const double Step = (Want - V) * (1.0 - FMath::Exp(-Dt / Tau));
			V += FMath::Clamp(Step, -RateDown * Dt, RateUp * Dt);
		};
		Ease(S.Pitch, WantPitch, 0.35, 4.0, 3.0);
		Ease(S.Bank, WantBank, 0.8, 15.0, 15.0);
		Ease(S.Tail, WantTail, 0.6, 1.5, 1.0);
		// touchdown: the oleos give a little, then come back
		if (S.PrevAbove > 0.3 && A.AboveGround <= 0.05 && Speed > 15.0) { S.Squat = A.bJet ? 0.28 : 0.16; }
		S.Squat *= FMath::Exp(-Dt / 0.3);
		S.PrevAbove = A.AboveGround;
		S.bSeen = true;
		// a little air in the air: slow pitch and roll that fade in with height
		const double Air = double(Smooth01((A.AboveGround - 20.0) / 130.0));
		const double Ph = double(A.Id % 61) * 0.83;
		const double Pitch = S.Pitch + Air * (0.35 * FMath::Sin(GameSeconds * 0.37 + Ph) + 0.15 * FMath::Sin(GameSeconds * 1.13 + Ph * 1.7));
		const double Bank = S.Bank + Air * (0.8 * FMath::Sin(GameSeconds * 0.29 + Ph * 0.6) + 0.3 * FMath::Sin(GameSeconds * 0.83 + Ph * 2.3));
		// the frame as the core builds it, from heading, pitch and bank
		const double P = FMath::DegreesToRadians(Pitch), B = FMath::DegreesToRadians(Bank);
		const double Sh = FMath::Sin(A.Heading), Ch = FMath::Cos(A.Heading);
		const FVector Fwd(FMath::Cos(P) * Sh, FMath::Cos(P) * Ch, FMath::Sin(P));
		const FVector Right(Ch, -Sh, 0.0);
		const FVector Up0 = FVector::CrossProduct(Right, Fwd);
		const FVector R2 = FVector::CrossProduct(Fwd, Up0);
		A.Forward = Fwd;
		A.Up = (Up0 * FMath::Cos(B) + R2 * FMath::Sin(B)).GetSafeNormal();
		A.Pos.Z -= S.Squat;
		A.TailUp = bTail ? S.Tail : 1.0;
		{
			double DH = A.Heading - S.PrevHeading;
			while (DH > UE_DOUBLE_PI) { DH -= UE_DOUBLE_TWO_PI; } while (DH < -UE_DOUBLE_PI) { DH += UE_DOUBLE_TWO_PI; }
			const double Rate = Dt > 1e-4 && S.bHeading ? DH / Dt : 0.0;   // rad/s, clockwise +
			S.TurnRate += (Rate - S.TurnRate) * (1.0 - FMath::Exp(-Dt / 0.4));
			S.PrevHeading = A.Heading; S.bHeading = true;
			A.TurnRate = S.TurnRate;
		}
		// The engines: idle on the ground (a slow, visible turn), full power on the take-off roll and the climb, less in
		// cruise, low on the way down; stopped at the stand and in the hangar. Eased over three seconds.
		static const float PowerByPhase[12] = { 0.0f, 0.0f, 0.22f, 0.22f, 1.0f, 0.95f, 0.8f, 0.55f, 0.65f, 0.6f, 0.45f, 0.22f };
		const double WantPower = A.Phase < 12 ? double(PowerByPhase[A.Phase]) : (A.AboveGround > 1.0 ? 0.8 : (Speed > 0.5 ? 0.22 : 0.0));
		S.Power += FMath::Clamp(WantPower - S.Power, -Dt / 3.0, Dt / 3.0);
		S.PropTurns += Dt * S.Power * (0.6 + 2.4 * S.Power);   // turns a second as drawn (a real one strobes): about 0.2 at idle, 3 at full power
		A.Power = S.Power;
		A.PropTurns = S.PropTurns;
		// Flaps: the take-off setting from the taxi out until 150 m up the climb, the landing setting from the end of the
		// descent through the roll-out, in on the taxi in. In settings: 0 up, 1 take-off, 2 landing; about 6 s a step.
		{
			double Want = 0.0;
			if (A.Phase == 2 || A.Phase == 3 || A.Phase == 4 || (A.Phase == 5 && A.AboveGround < 150.0)) { Want = 1.0; }
			else if (A.Phase == 9 || A.Phase == 10 || (A.Phase == 7 && A.AboveGround < 500.0)) { Want = 2.0; }
			S.Flap += FMath::Clamp(Want - S.Flap, -Dt / 6.0, Dt / 6.0);
			A.Flap = S.Flap;
		}
	}
	for (auto It = Attitudes.CreateIterator(); It; ++It) { if (!It.Value().bSeen) { It.RemoveCurrent(); } }
	for (TPair<uint64, FBatch>& B : Batches) { B.Value.Xf.Reset(); B.Value.Custom.Reset(); }
	Stand.Xf.Reset();
	const FVector Origin = WbRail::Origin();
	FWbTune& Tune = FWbTune::Get();
	const double TrailAbove = Tune.F(TEXT("modes.contrail_above_m"), 300.0f);
	for (const FWbAircraftView& A : Aircraft)
	{
		if (!A.bVisible) { continue; }
		const FWbAssetInfo* Info = A.Asset.IsNone() ? nullptr : FWbAssets::Get().Find(A.Asset);
		double Span = A.Span;
		if (Info && Info->Sidecar.IsValid()) { Info->Sidecar->TryGetNumberField(TEXT("span"), Span); }
		FWbRailFrame Body = FWbRailFrame::Facing(A.Pos - Origin, A.Forward, A.Up);
		// A taildragger is modelled sitting on its tail wheel, nose up: in the air it flies level, turned about its main axle.
		double GroundPitch = 0.0;
		if (Info && Info->Sidecar.IsValid() && Info->Sidecar->TryGetNumberField(TEXT("ground_pitch_deg"), GroundPitch) && GroundPitch > 0.5)
		{
			FVector Pivot = FVector::ZeroVector;
			const TArray<TSharedPtr<FJsonValue>>* PV = nullptr;
			if (Info->Sidecar->TryGetArrayField(TEXT("pitch_pivot"), PV) && PV->Num() >= 3) { Pivot = FVector((*PV)[0]->AsNumber(), (*PV)[1]->AsNumber(), (*PV)[2]->AsNumber()); }
			const double Level = FMath::DegreesToRadians(GroundPitch) * FMath::Clamp(A.TailUp, 0.0, 1.0);   // the tail lifts with speed on the roll
			const FWbRailFrame P = Body.Child(Pivot).AboutX(Level);
			Body = P;
			Body.O = P.O - P.X * Pivot.X - P.Y * Pivot.Y - P.Z * Pivot.Z;
		}
		if (Info && WbRail::FindMesh(A.Asset))
		{
			float Weather[WbWeather::NumFloats];
			WbWeather::Fill(Weather, 0.5f, 1.0f, WbWeather::ForVehicle(*Info, A.Id, 50.0, 2.0));
			FName Slot;
			const FLinearColor Paint = PaintOf(Info, A.Livery, Slot);
			FName Slot2;
			const FLinearColor Paint2 = Paint2Of(Info, A.Livery2, Slot2);
			FBatch& B = Bodies(A.Asset, Slot, Paint, Slot2, Paint2);
			B.Xf.Add(Body.ToUE());
			B.Custom.Append(Weather, WbWeather::NumFloats);
			// Navigation lights (red left, green right, white tail), the red beacons flashing, landing lights low with the gear down.
			if (Lamps)
			{
				const auto Lamp = [&](const TCHAR* Name, const FLinearColor& C, float K, float Size)
				{
					if (const FVector* At = Info->Anchors.Find(FName(Name))) { Lamps->Add({ Body.Point(*At) + Origin, C, K, Size }); }
				};
				// nav and tail lights whenever the engines run or it flies; the red beacons flash while the engines run (also
				// at the stand before it leaves); white strobes double-flash in flight; landing lights below 300 m with the gear
				// down and on the runway. Small and sharp: they must read at the default zoom without blooming into blobs.
				const bool bRunning = A.Power > 0.02 || A.AboveGround > 1.0;
				if (bRunning)
				{
					Lamp(TEXT("light_nav_l"), FLinearColor(1.0f, 0.10f, 0.06f), 6.0f, 0.55f);
					Lamp(TEXT("light_nav_r"), FLinearColor(0.12f, 1.0f, 0.30f), 6.0f, 0.55f);
					Lamp(TEXT("tail"), FLinearColor(1.0f, 1.0f, 1.0f), 5.0f, 0.5f);
					Lamp(TEXT("light_tail"), FLinearColor(1.0f, 1.0f, 1.0f), 5.0f, 0.5f);
					const double Beat = FMath::Fmod(GameSeconds + double(A.Id % 7) * 0.13, 1.1);
					if (Beat < 0.12) { Lamp(TEXT("beacon_top"), FLinearColor(1.0f, 0.08f, 0.04f), 12.0f, 0.7f); Lamp(TEXT("beacon_bottom"), FLinearColor(1.0f, 0.08f, 0.04f), 12.0f, 0.7f); }
				}
				if (!A.bOnGround)
				{
					const double S = FMath::Fmod(GameSeconds + double(A.Id % 5) * 0.21, 1.3);
					if (S < 0.05 || (S > 0.16 && S < 0.21)) { Lamp(TEXT("light_strobe_l"), FLinearColor(1.0f, 1.0f, 1.0f), 22.0f, 0.6f); Lamp(TEXT("light_strobe_r"), FLinearColor(1.0f, 1.0f, 1.0f), 22.0f, 0.6f); }
				}
				if ((!A.bOnGround && A.Gear > 0.5 && A.AboveGround < 300.0) || (A.bOnGround && (A.Phase == 4 || A.Phase == 10)))
				{
					Lamp(TEXT("landing_l"), FLinearColor(1.0f, 0.97f, 0.9f), 16.0f, 0.9f);
					Lamp(TEXT("landing_r"), FLinearColor(1.0f, 0.97f, 0.9f), 16.0f, 0.9f);
				}
			}
			for (const FWbAssetPart& Part : Info->Parts)
			{
				if (!WbRail::FindMesh(Part.Mesh)) { continue; }
				FWbRailFrame F = Body.Child(Part.At);
				if (Part.Kind == TEXT("gear"))
				{
					// The leg folds about its hinge through retract_deg as the gear comes up; tucked away, it is not drawn.
					double Retract = 90.0;
					FVector Axis(1, 0, 0);
					if (Part.Json.IsValid())
					{
						Part.Json->TryGetNumberField(TEXT("retract_deg"), Retract);
						const TArray<TSharedPtr<FJsonValue>>* AV = nullptr;
						if (Part.Json->TryGetArrayField(TEXT("retract_axis"), AV) && AV->Num() >= 3) { Axis = FVector((*AV)[0]->AsNumber(), (*AV)[1]->AsNumber(), (*AV)[2]->AsNumber()); }
					}
					const double Up = 1.0 - FMath::Clamp(A.Gear, 0.0, 1.0);
					if (Up > 0.999 && FMath::Abs(Retract) > 60.0) { continue; }
					F = AboutAxis(F, Axis, FMath::DegreesToRadians(Retract * Up));
					// Its own parts ("parts" in the gear's entry, "at" from the gear's pivot): wheelsets roll on the ground by the
					// distance rolled over their radius; a steer part (the nose leg's lower half) turns about its Z with the
					// taxi turn, its wheels with it.
					const TArray<TSharedPtr<FJsonValue>>* Kids = nullptr;
					if (Part.Json.IsValid() && Part.Json->TryGetArrayField(TEXT("parts"), Kids))
					{
						const auto Vec = [](const TSharedPtr<FJsonObject>& O, const TCHAR* Key, const FVector& Default)
						{
							const TArray<TSharedPtr<FJsonValue>>* V = nullptr;
							return (O->TryGetArrayField(Key, V) && V->Num() >= 3) ? FVector((*V)[0]->AsNumber(), (*V)[1]->AsNumber(), (*V)[2]->AsNumber()) : Default;
						};
						FWbRailFrame SteerFrame = F;
						bool bSteered = false;
						for (int32 Pass = 0; Pass < 2; ++Pass)   // the steer part first: the wheels under it ride on it
						for (const TSharedPtr<FJsonValue>& KV : *Kids)
						{
							const TSharedPtr<FJsonObject> K = KV.IsValid() ? KV->AsObject() : nullptr;
							FString KMesh, KKind;
							if (!K.IsValid() || !K->TryGetStringField(TEXT("mesh"), KMesh)) { continue; }
							K->TryGetStringField(TEXT("kind"), KKind);
							const bool bSteer = KKind == TEXT("steer");
							if (bSteer != (Pass == 0) || !WbRail::FindMesh(FName(*KMesh))) { continue; }
							const FVector At = Vec(K, TEXT("at"), FVector::ZeroVector);
							FWbRailFrame KF;
							if (bSteer)
							{
								const double Wheelbase = FMath::Max(FMath::Abs(Part.At.Y), 2.0);
								const double Steer = A.bOnGround ? FMath::Clamp(FMath::Atan2(A.TurnRate * Wheelbase, FMath::Max(FMath::Abs(A.Speed), 1.0)), -1.05, 1.05) : 0.0;
								KF = F.Child(At).AboutZ(-Steer);
								SteerFrame = KF; bSteered = true;
							}
							else
							{
								double R = 0.5;
								K->TryGetNumberField(TEXT("radius"), R);
								const FWbRailFrame& Parent = bSteered ? SteerFrame : F;
								KF = AboutAxis(Parent.Child(bSteered ? At - Vec(K, TEXT("steer_at"), FVector::ZeroVector) : At), Vec(K, TEXT("axis"), FVector(1, 0, 0)), -A.Rolled / FMath::Max(R, 0.1));
							}
							FBatch& KB = Bodies(FName(*KMesh), Slot, Paint, Slot2, Paint2);
							KB.Xf.Add(KF.ToUE());
							KB.Custom.Append(Weather, WbWeather::NumFloats);
						}
					}
				}
				else if (Part.Kind == TEXT("rotor"))
				{
					// a propeller: blades turning at idle and on the way up; above 40 % power the blur disc instead
					if (A.Power > 0.4 && Info->Parts.ContainsByPredicate([&Part, this](const FWbAssetPart& D) { return DiscMaterial && D.Kind == TEXT("rotor_disc") && D.At.Equals(Part.At, 0.05); })) { continue; }   // its disc (same pivot) shows instead
					double Spin = 1.0;
					if (Part.Json.IsValid()) { Part.Json->TryGetNumberField(TEXT("spin"), Spin); }
					F = AboutAxis(F, Part.Axis, Spin * (A.PropTurns + double(A.Id % 5) * 0.11) * UE_DOUBLE_TWO_PI);
				}
				else if (Part.Kind == TEXT("flap"))
				{
					double TakeOff = 15.0, Landing = 35.0;
					FVector Axis(1, 0, 0);
					if (Part.Json.IsValid())
					{
						const TSharedPtr<FJsonObject>* Deploy = nullptr;
						if (Part.Json->TryGetObjectField(TEXT("deploy_deg"), Deploy) && Deploy) { (*Deploy)->TryGetNumberField(TEXT("takeoff"), TakeOff); (*Deploy)->TryGetNumberField(TEXT("landing"), Landing); }
						const TArray<TSharedPtr<FJsonValue>>* AV = nullptr;
						if (Part.Json->TryGetArrayField(TEXT("axis"), AV) && AV->Num() >= 3) { Axis = FVector((*AV)[0]->AsNumber(), (*AV)[1]->AsNumber(), (*AV)[2]->AsNumber()); }
					}
					const double Deg = A.Flap <= 1.0 ? TakeOff * A.Flap : FMath::Lerp(TakeOff, Landing, A.Flap - 1.0);
					F = AboutAxis(F, Axis, FMath::DegreesToRadians(Deg));
				}
				else if (Part.Kind == TEXT("rotor_disc"))
				{
					if (A.Power <= 0.4 || !DiscMaterial) { continue; }   // the blur of the blades, only while they turn fast
					FBatch& DB = Discs(Part.Mesh);
					DB.Xf.Add(F.ToUE());
					DB.Custom.Append(Weather, WbWeather::NumFloats);
					continue;
				}
				FBatch& PB = Bodies(Part.Mesh, Slot, Paint, Slot2, Paint2);   // cowls and spinners on parts wear the livery too
				PB.Xf.Add(F.ToUE());
				PB.Custom.Append(Weather, WbWeather::NumFloats);
			}
		}
		else
		{
			// A stand-in: a fuselage and a wing as boxes. Never for a film.
			const FVector ForwardUE(A.Forward.X, -A.Forward.Y, A.Forward.Z), UpUE(A.Up.X, -A.Up.Y, A.Up.Z);
			const FQuat Rot = FRotationMatrix::MakeFromXZ(ForwardUE, UpUE).ToQuat();
			const FVector Mid = A.Pos + A.Up * 2.5;
			Stand.Xf.Add(FTransform(Rot, WbRail::ToUE(Mid), FVector(A.Length, A.Length * 0.11, A.Length * 0.11)));
			Stand.Xf.Add(FTransform(Rot, WbRail::ToUE(Mid + A.Forward * A.Length * 0.05), FVector(A.Length * 0.14, Span, 0.5)));
			Stand.Xf.Add(FTransform(Rot, WbRail::ToUE(Mid - A.Forward * A.Length * 0.44), FVector(A.Length * 0.08, Span * 0.36, 0.4)));
		}
		// Contrails: a jet high up leaves two lines from its engines that spread and drift with the wind.
		FTrail& T = Trails.FindOrAdd(A.Id);
		T.Seen = GameSeconds;
		const double Above = A.Pos.Z - GroundZ;   // the trail forms in thin cold air: drawn above the tuned height over the map's ground
		if (A.bJet && Above > TrailAbove)
		{
			const FVector Right = FVector::CrossProduct(A.Forward, A.Up).GetSafeNormal();
			const FVector Tail = A.Pos - A.Forward * (A.Length * 0.35) + A.Up * 2.0;
			const FVector L = Tail - Right * Span * 0.22, R = Tail + Right * Span * 0.22;
			if (!T.bHave || FVector::DistSquared(T.LastL, L) > 64.0)
			{
				T.Left.Insert({ L, GameSeconds }, 0);
				T.Right.Insert({ R, GameSeconds }, 0);
				T.LastL = L;
				T.bHave = true;
			}
		}
		else { T.bHave = false; }
	}
	// Touchdown: the main wheels meet the runway at speed and smoke for a moment.
	if (Steam)
	{
		for (FTouch& T : Touches) { if (T.Handle != INDEX_NONE && GameSeconds > T.Until) { Steam->SetChimneyStrength(T.Handle, 0.0f); } }
		for (const FWbAircraftView& A : Aircraft)
		{
			double* Was = WasAbove.Find(A.Id);
			if (Was && *Was > 0.4 && A.AboveGround <= 0.05 && A.Speed > 20.0)
			{
				FTouch* Free = Touches.FindByPredicate([GameSeconds](const FTouch& T) { return GameSeconds > T.Until + 2.0; });
				if (!Free) { Free = &Touches.AddDefaulted_GetRef(); }
				const FVector Right = FVector::CrossProduct(A.Forward, A.Up).GetSafeNormal();
				const FVector At = A.Pos - Origin + FVector(0, 0, 0.3) + Right * 0.0;
				if (Free->Handle == INDEX_NONE) { Free->Handle = Steam->AddChimney(At, 0.0f, 2); }
				Steam->MoveChimney(Free->Handle, At);
				Steam->SetChimneyStrength(Free->Handle, 6.0f);
				Free->Until = GameSeconds + 0.7;
			}
			WasAbove.Add(A.Id, A.AboveGround);
		}
	}
	for (auto It = Trails.CreateIterator(); It; ++It) { if (GameSeconds - It.Value().Seen > 90.0 || GameSeconds < It.Value().Seen - 1.0) { It.RemoveCurrent(); } }
	for (TPair<uint64, FBatch>& B : Batches) { Flush(B.Value, WbWeather::NumFloats); }
	if (Stand.Xf.Num() > 0 && !Stand.Component.IsValid()) { Stand.Component = MakeStandIns(Owner, FLinearColor(0.80f, 0.80f, 0.78f)); }
	Flush(Stand, 0);
	BuildTrails(GameSeconds, CameraMap);
	if (bRunwaysDirty) { BuildLights(CameraMap); bRunwaysDirty = false; }
}

void FWbAir::BuildTrails(double Now, const FVector& CameraMap)
{
	if (!Contrails.IsValid()) { Contrails = MakeProcMesh(Owner, TrailMaterial); }
	FStrip Strip;
	const double Life = FWbTune::Get().F(TEXT("modes.contrail_life"), 55.0f);
	for (TPair<uint32, FTrail>& Pair : Trails)
	{
		for (TArray<FPuff>* Line : { &Pair.Value.Left, &Pair.Value.Right })
		{
			while (Line->Num() > 0 && Now - Line->Last().Born > Life) { Line->Pop(); }
			bool bFirst = true;
			double Along = 0.0;
			for (int32 i = 0; i < Line->Num(); ++i)
			{
				const FPuff& P = (*Line)[i];
				const double Age = FMath::Max(Now - P.Born, 0.0);
				// It forms a little behind the engines, spreads as the square root of its age and drifts with the wind.
				const FVector At = P.Pos + Wind * Age + FVector(0, 0, -0.15 * Age);
				const FVector Next = (*Line)[FMath::Min(i + 1, Line->Num() - 1)].Pos;
				FVector D = (i + 1 < Line->Num() ? (P.Pos - Next) : (i > 0 ? (*Line)[i - 1].Pos - P.Pos : FVector(0, 1, 0)));
				D.Z = 0.0;
				D = D.GetSafeNormal();
				const FVector N(-D.Y, D.X, 0.0);
				const double W = 0.8 + 2.2 * FMath::Sqrt(Age);
				const float A = float(Smooth01(Age / 1.2) * (1.0 - Smooth01(Age / Life)) * FMath::Clamp(3.0 / FMath::Max(W, 1.0), 0.15, 1.0));
				if (i > 0) { Along += FVector::Distance(P.Pos, (*Line)[i - 1].Pos); }
				Strip.Add(At + N * W, At - N * W, Along, Age, 1.0f, A, 3.0f, bFirst);
				bFirst = false;
			}
		}
	}
	Strip.Upload(Contrails.Get());
}

void FWbAir::SetLamps(const TArray<FVector>& Edge, const TArray<FVector>& Approach)
{
	uint32 Sig = uint32(Edge.Num() * 7919 + Approach.Num());
	for (const FVector& P : Edge) { Sig = HashCombine(Sig, GetTypeHash(FIntVector(FMath::RoundToInt32(P.X), FMath::RoundToInt32(P.Y), 0))); }
	if (Sig == LampSig) { return; }
	LampSig = Sig;
	EdgeLamps = Edge;
	ApproachLamps = Approach;
	Runways.Reset();
	bRunwaysDirty = true;
}

void FWbAir::BuildLights(const FVector& CameraMap)
{
	// The runway's edge lights (from the 1950s): small warm lamps every 60 m down both sides, green at the thresholds.
	static UMaterialInterface* Lamp = LoadMaterial(TEXT("/Game/Generated/Materials/Modes/M_WbLamp.M_WbLamp"));
	UInstancedStaticMeshComponent* C = Lights.Get();
	if (!C)
	{
		C = NewObject<UInstancedStaticMeshComponent>(Owner);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->NumCustomDataFloats = 4;
		if (Lamp) { C->SetMaterial(0, Lamp); }
		C->SetupAttachment(Owner->GetRootComponent());
		C->RegisterComponent();
		Lights = C;
	}
	C->ClearInstances();
	TArray<FTransform> Xf;
	TArray<FLinearColor> Col;
	for (const FRunway& R : Runways)
	{
		if (R.Year < 1950) { continue; }
		const FVector D = (R.B - R.A).GetSafeNormal();
		const FVector N = FVector::CrossProduct(D, FVector::UpVector).GetSafeNormal();
		const double Len = FVector::Distance(R.A, R.B);
		for (double S = 0.0; S <= Len + 0.1; S += 60.0)
		{
			for (const double Side : { -1.0, 1.0 })
			{
				const FVector P = R.A + D * S + N * Side * (R.Width * 0.5 + 1.5) + FVector(0, 0, 0.35);
				Xf.Add(FTransform(FQuat::Identity, WbRail::ToUE(P), FVector(0.006)));
				Col.Add(S < 1.0 || S > Len - 60.0 ? FLinearColor(0.35f, 1.0f, 0.45f, 6.0f) : FLinearColor(1.0f, 0.78f, 0.45f, 5.0f));
			}
		}
	}
	// the core's own lamps (airport_draw): warm edge lights, white approach lights
	for (const FVector& P : EdgeLamps) { Xf.Add(FTransform(FQuat::Identity, WbRail::ToUE(P + FVector(0, 0, 0.35)), FVector(0.006))); Col.Add(FLinearColor(1.0f, 0.78f, 0.45f, 5.0f)); }
	for (const FVector& P : ApproachLamps) { Xf.Add(FTransform(FQuat::Identity, WbRail::ToUE(P + FVector(0, 0, 0.6)), FVector(0.008))); Col.Add(FLinearColor(0.95f, 0.95f, 1.0f, 7.0f)); }
	if (Xf.Num() > 0) { C->AddInstances(Xf, false, true); }
	for (int32 i = 0; i < Col.Num(); ++i) { C->SetCustomData(i, { Col[i].R, Col[i].G, Col[i].B, Col[i].A }, false); }
	C->MarkRenderStateDirty();
}

// ---- Placed parts -------------------------------------------------------------------------------------------

void FWbPlaced::Set(const TArray<FItem>& Items)
{
	uint32 Sig = 2166136261u ^ uint32(Items.Num());
	for (const FItem& I : Items)
	{
		Sig = HashCombine(Sig, GetTypeHash(I.Asset));
		Sig = HashCombine(Sig, GetTypeHash(FIntVector(FMath::RoundToInt32(I.Pos.X * 10.0), FMath::RoundToInt32(I.Pos.Y * 10.0), FMath::RoundToInt32(I.Pos.Z * 10.0))));
		Sig = HashCombine(Sig, uint32(FMath::RoundToInt32(I.Bearing)));
	}
	if (Sig == Signature || !Owner) { return; }
	Signature = Sig;
	TMap<FName, TArray<FTransform>> Xf;
	TMap<FName, TArray<float>> Custom;
	for (const FItem& I : Items)
	{
		const FWbAssetInfo* Info = FWbAssets::Get().Find(I.Asset);
		if (!Info || !WbRail::FindMesh(I.Asset))
		{
			if (!Missing.Contains(I.Asset)) { Missing.Add(I.Asset); UE_LOG(LogWb, Warning, TEXT("LogWb: modes: %s is not imported; that part is not drawn"), *I.Asset.ToString()); }
			continue;
		}
		const FTransform Root(FRotator(0.0, FWbAssets::YawForBearing(I.Bearing), 0.0), WbRail::ToUE(I.Pos));
		Xf.FindOrAdd(I.Asset).Add(Root);
		float W[WbWeather::NumFloats];
		WbWeather::Fill(W, FMath::Frac(float(I.Pos.X * 0.137 + I.Pos.Y * 0.071)), 1.0f, WbWeather::ForPlaced(*Info, I.Pos));
		Custom.FindOrAdd(I.Asset).Append(W, WbWeather::NumFloats);
		// Its parts where the art puts them (a terminal's piers and jet bridges, a windsock, a crane's jib), standing still.
		for (const FWbAssetPart& Part : Info->Parts)
		{
			if (Part.Kind == TEXT("foliage") || Part.Kind == TEXT("blossom") || Part.Kind == TEXT("gate") || Part.Kind == TEXT("cargo") || !WbRail::FindMesh(Part.Mesh)) { continue; }
			if (I.bNoRotors && Part.Kind == TEXT("rotor")) { continue; }
			if (Part.Kind == TEXT("jet_bridge")) { continue; }   // they move (FWbModes::DrawBridges)
			Xf.FindOrAdd(Part.Mesh).Add(FTransform(FWbAssets::AssetToUE(Part.At)) * Root);
			Custom.FindOrAdd(Part.Mesh).Append(W, WbWeather::NumFloats);
		}
	}
	for (TPair<FName, TWeakObjectPtr<UInstancedStaticMeshComponent>>& C : Components) { if (UInstancedStaticMeshComponent* Comp = C.Value.Get()) { Comp->ClearInstances(); } }
	Shown = 0;
	for (TPair<FName, TArray<FTransform>>& P : Xf)
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent>& Weak = Components.FindOrAdd(P.Key);
		if (!Weak.IsValid()) { Weak = WbRail::MakeInstances(Owner, P.Key, WbWeather::NumFloats, false); }
		UInstancedStaticMeshComponent* C = Weak.Get();
		if (!C) { continue; }
		C->AddInstances(P.Value, false, true);
		const TArray<float>& F = Custom[P.Key];
		for (int32 i = 0; i < P.Value.Num(); ++i) { C->SetCustomData(i, MakeArrayView(&F[i * WbWeather::NumFloats], WbWeather::NumFloats), false); }
		C->MarkRenderStateDirty();
		Shown += P.Value.Num();
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: modes: %s: %d drawn (of %d asked)"), Label, Shown, Items.Num());
}

// ---- The demo: made-up ships and aircraft, to judge the look before the simulation has them ---------------

void FWbModesDemo::Build(const FWbMapData& Map, const AWbTerrain* Terrain)
{
	bBuilt = true;
	// The map's water: its largest body, and the longest way across it through tile middles (two searches), smoothed.
	const int32 W = Map.W, H = Map.H;
	TArray<int32> Comp; Comp.Init(-1, W * H);
	TArray<TArray<int32>> Bodies;
	for (int32 I = 0; I < W * H; ++I)
	{
		if (Comp[I] >= 0 || Map.WaterLevel[I] == FWbMapData::NoWater) { continue; }
		TArray<int32> Body, Stack = { I };
		Comp[I] = Bodies.Num();
		while (Stack.Num())
		{
			const int32 C = Stack.Pop();
			Body.Add(C);
			const int32 X = C % W, Y = C / W;
			const int32 Nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
			for (const auto& O : Nb)
			{
				const int32 NX = X + O[0], NY = Y + O[1];
				if (!Map.HasTile(NX, NY)) { continue; }
				const int32 NI = Map.TileIndex(NX, NY);
				if (Comp[NI] < 0 && Map.WaterLevel[NI] != FWbMapData::NoWater && Map.WaterLevel[NI] == Map.WaterLevel[C]) { Comp[NI] = Bodies.Num(); Stack.Add(NI); }
			}
		}
		Bodies.Add(MoveTemp(Body));
	}
	Bodies.Sort([](const TArray<int32>& A, const TArray<int32>& B) { return A.Num() > B.Num(); });
	// Distance from the bank, so the way keeps to the middle of the water.
	const auto Bfs = [&](int32 From, const TArray<int32>& Body, TArray<int32>& Prev) -> int32
	{
		TMap<int32, int32> Seen;
		TArray<int32> Queue = { From };
		Seen.Add(From, -1);
		int32 Last = From;
		for (int32 Q = 0; Q < Queue.Num(); ++Q)
		{
			const int32 C = Queue[Q];
			Last = C;
			const int32 X = C % W, Y = C / W;
			const int32 Nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
			for (const auto& O : Nb)
			{
				const int32 NX = X + O[0], NY = Y + O[1];
				if (!Map.HasTile(NX, NY)) { continue; }
				const int32 NI = Map.TileIndex(NX, NY);
				if (Comp[NI] == Comp[From] && !Seen.Contains(NI)) { Seen.Add(NI, C); Queue.Add(NI); }
			}
		}
		Prev.Reset();
		for (int32 C = Last; C >= 0; C = Seen[C]) { Prev.Add(C); }
		return Last;
	};
	for (int32 B = 0; B < FMath::Min(2, Bodies.Num()); ++B)
	{
		if (Bodies[B].Num() < 12) { continue; }
		TArray<int32> Path;
		const int32 A = Bfs(Bodies[B][0], Bodies[B], Path);
		Bfs(A, Bodies[B], Path);
		FRoute R;
		for (const int32 C : Path) { R.Points.Add(FVector2D((C % W) * 8.0 + 4.0, (C / W) * 8.0 + 4.0)); }
		// Chaikin, three times: the tile staircase becomes a river's sweep.
		for (int32 It = 0; It < 3; ++It)
		{
			TArray<FVector2D> S;
			S.Add(R.Points[0]);
			for (int32 i = 0; i + 1 < R.Points.Num(); ++i)
			{
				S.Add(FMath::Lerp(R.Points[i], R.Points[i + 1], 0.25));
				S.Add(FMath::Lerp(R.Points[i], R.Points[i + 1], 0.75));
			}
			S.Add(R.Points.Last());
			R.Points = MoveTemp(S);
		}
		R.Along.Add(0.0);
		for (int32 i = 1; i < R.Points.Num(); ++i) { R.Along.Add(R.Along.Last() + FVector2D::Distance(R.Points[i - 1], R.Points[i])); }
		R.Length = R.Along.Last();
		R.WaterZ = double(Map.WaterLevel[Bodies[B][0]]) - Map.WaterDrop;
		R.Water = Bodies[B].Num() > 600 ? 1 : 0;
		Rivers.Add(R);
		UE_LOG(LogWb, Display, TEXT("LogWb: modes demo: water body %d (%d tiles), a way %.0f m long at %.1f m"), B, Bodies[B].Num(), R.Length, R.WaterZ);
	}
	// A runway: 1,400 m along the map's long axis, through its middle, on the ground there.
	const FVector2D Mid(Map.W * 4.0, Map.H * 4.0);
	const FVector2D D = Map.W >= Map.H ? FVector2D(1, 0) : FVector2D(0, 1);
	const FVector2D A2 = Mid - D * 700.0, B2 = Mid + D * 700.0;
	GroundZ = Terrain ? Terrain->HeightAt(Mid.X, Mid.Y) : 0.0;
	RunwayA = FVector(A2.X, A2.Y, GroundZ); RunwayB = FVector(B2.X, B2.Y, GroundZ);
}

void FWbModesDemo::Sample(const FRoute& R, double S, FVector2D& OutPos, FVector2D& OutDir)
{
	S = FMath::Clamp(S, 0.0, R.Length);
	int32 Lo = 0, Hi = R.Along.Num() - 1;
	while (Hi - Lo > 1) { const int32 M = (Lo + Hi) / 2; (R.Along[M] <= S ? Lo : Hi) = M; }
	const double Seg = FMath::Max(R.Along[Hi] - R.Along[Lo], 1e-6);
	OutPos = FMath::Lerp(R.Points[Lo], R.Points[Hi], (S - R.Along[Lo]) / Seg);
	// The heading over a few metres either side: smooth through the polyline's corners.
	FVector2D P0, P1;
	const auto At = [&R](double Q) { Q = FMath::Clamp(Q, 0.0, R.Length); int32 L = 0, H = R.Along.Num() - 1; while (H - L > 1) { const int32 M = (L + H) / 2; (R.Along[M] <= Q ? L : H) = M; } return FMath::Lerp(R.Points[L], R.Points[H], (Q - R.Along[L]) / FMath::Max(R.Along[H] - R.Along[L], 1e-6)); };
	P0 = At(S - 6.0); P1 = At(S + 6.0);
	OutDir = (P1 - P0).GetSafeNormal();
	if (OutDir.IsNearlyZero()) { OutDir = FVector2D(0, 1); }
}

void FWbModesDemo::Ships(double T, TArray<FWbShipView>& Out) const
{
	// Up and down each way: a working boat at a steady speed, turning at the ends.
	struct FKind { FName Asset; double Length, Beam, Speed; FName Cargo; };
	static TArray<FKind> Kinds;
	if (Kinds.Num() == 0)
	{
		// -modesships=id,id,...: the vessels to parade (vehicles-engine: every artist's piece in the game, with no save);
		// each gets its sidecar's length, beam, a working speed and its first cargo; loaded one way, empty back.
		FString List;
		TArray<FString> Ids;
		if (FParse::Value(FCommandLine::Get(), TEXT("modesships="), List, false)) { List.ParseIntoArray(Ids, TEXT(","), true); }
		for (const FString& Id : Ids)
		{
			FKind K{ FName(*Id), 25.0, 5.0, 2.4, NAME_None };
			if (const FWbAssetInfo* Info = FWbAssets::Get().Find(K.Asset); Info && Info->Sidecar.IsValid())
			{
				double Kmh = 12.0;
				Info->Sidecar->TryGetNumberField(TEXT("length"), K.Length);
				Info->Sidecar->TryGetNumberField(TEXT("beam"), K.Beam);
				Info->Sidecar->TryGetNumberField(TEXT("max_speed_kmh"), Kmh);
				K.Speed = FMath::Clamp(Kmh * 0.7 / 3.6, 1.5, 9.0);
				const TArray<TSharedPtr<FJsonValue>>* Cargo = nullptr;
				if (Info->Sidecar->TryGetArrayField(TEXT("cargo"), Cargo) && Cargo->Num() > 0) { K.Cargo = FName(*(*Cargo)[0]->AsString()); }
			}
			Kinds.Add(K);
		}
		if (Kinds.Num() == 0)
		{
			Kinds = { { TEXT("ship_narrowboat_1850_a"), 21.0, 2.1, 2.0, NAME_None }, { TEXT("ship_packet_1850_a"), 45.0, 7.5, 4.5, NAME_None },
				{ TEXT("ship_barge_1850_a"), 25.0, 5.0, 2.4, NAME_None }, { TEXT("ship_narrowboat_1850_a"), 21.0, 2.1, 1.8, NAME_None } };
		}
	}
	const int32 PerRiver = FMath::Max(2, FMath::DivideAndRoundUp(Kinds.Num(), FMath::Max(Rivers.Num(), 1)));
	uint32 Id = 1;
	int32 Next = 0;
	for (int32 RI = 0; RI < Rivers.Num(); ++RI)
	{
		const FRoute& R = Rivers[RI];
		for (int32 K = 0; K < PerRiver; ++K)
		{
			const FKind& Kind = Kinds[Next++ % Kinds.Num()];
			const double Margin = Kind.Length * 0.6 + 10.0;
			const double Run = FMath::Max(R.Length - 2.0 * Margin, 10.0);
			const double Lap = 2.0 * Run / Kind.Speed + 40.0;   // there and back, twenty seconds turning at each end
			double Ph = FMath::Fmod(T + Lap * K / double(PerRiver) + RI * 17.0, Lap);
			FWbShipView V;
			V.Id = Id++;
			V.Asset = Kind.Asset;
			V.Cargo = Kind.Cargo;
			V.Livery = Livery(int32(V.Id % 12u));
			V.Livery2 = Livery2(int32(V.Id % 12u));
			V.Length = Kind.Length; V.Beam = Kind.Beam; V.Draught = Kind.Beam * 0.25;
			V.WaterZ = R.WaterZ; V.Water = R.Water;
			double S; bool bBack = false; double Speed = Kind.Speed;
			const double Leg = Run / Kind.Speed;
			const auto Ease = [](double X) { return X * X * (3.0 - 2.0 * X); };
			if (Ph < Leg) { const double U = Ph / Leg; S = Margin + Run * U; Speed = Kind.Speed * FMath::Min(1.0, FMath::Min(U, 1.0 - U) * 12.0); }
			else if (Ph < Leg + 20.0) { S = Margin + Run; Speed = 0.35; }
			else if (Ph < 2.0 * Leg + 20.0) { const double U = (Ph - Leg - 20.0) / Leg; S = Margin + Run * (1.0 - U); bBack = true; Speed = Kind.Speed * FMath::Min(1.0, FMath::Min(U, 1.0 - U) * 12.0); }
			else { S = Margin; Speed = 0.35; bBack = true; }
			(void)Ease;
			Sample(R, S, V.Pos, V.Dir);
			if (bBack) { V.Dir = -V.Dir; }
			// Turning round at the ends: the bow swings through half a turn over the twenty seconds.
			const double TurnU = Ph >= Leg && Ph < Leg + 20.0 ? (Ph - Leg) / 20.0 : Ph >= 2.0 * Leg + 20.0 ? (Ph - 2.0 * Leg - 20.0) / 20.0 : -1.0;
			if (TurnU >= 0.0)
			{
				const double Ang = UE_DOUBLE_PI * (TurnU * TurnU * (3.0 - 2.0 * TurnU));
				const FVector2D D0 = V.Dir;
				V.Dir = FVector2D(D0.X * FMath::Cos(Ang) - D0.Y * FMath::Sin(Ang), D0.X * FMath::Sin(Ang) + D0.Y * FMath::Cos(Ang));
			}
			// Keep to the right-hand side of the way (the river's rule), out of the oncoming boat's water.
			V.Pos += FVector2D(V.Dir.Y, -V.Dir.X) * (Kind.Beam * 0.8);
			V.Speed = Speed;
			V.bLoaded = !bBack;   // loaded on the way out, empty back (it lifts as it turns at the far end)
			V.LoadFrac = 1.0;
			Out.Add(V);
		}
	}
}

void FWbModesDemo::Aircraft(double T, TArray<FWbAircraftView>& Out, TArray<FWbAir::FRunway>& OutRunways) const
{
	FWbAir::FRunway Rw; Rw.A = RunwayA; Rw.B = RunwayB; Rw.Width = 45.0; Rw.Year = 1966;
	OutRunways.Add(Rw);
	// A circuit: take off along the runway, climb out, a wide turn, a leg at cruise height, a turn, descend onto the
	// final and land with a flare. One closed path of length P walked at a speed for each part of it.
	const FVector2D A(RunwayA.X, RunwayA.Y), B(RunwayB.X, RunwayB.Y);
	const FVector2D D = (B - A).GetSafeNormal(), N(-D.Y, D.X);
	const double Rw_ = FVector2D::Distance(A, B);
	// the turn's radius, how far the straights reach past the runway's ends; -modesaircircuit=small: a tight, low pattern
	// that stays over the map and comes round to a touch and go about every two minutes (review captures)
	FString Circuit;
	FParse::Value(FCommandLine::Get(), TEXT("modesaircircuit="), Circuit);
	const bool bSmall = Circuit == TEXT("small");
	const double Rad = bSmall ? 450.0 : 1100.0, Out_ = bSmall ? 900.0 : 2600.0;
	const double CruiseCap = bSmall ? 160.0 : 1e9;
	// The racetrack: the runway's line from A - D*Out_ to B + D*Out_ (south side of it), the turn, the far leg back, the turn.
	const double Straight = Rw_ + 2.0 * Out_;
	const double Turn = UE_DOUBLE_PI * Rad;
	const double Lap = 2.0 * Straight + 2.0 * Turn;
	const FVector2D S0 = A - D * Out_;
	const auto Place = [&](double S, FVector2D& P, FVector2D& Dir)
	{
		S = FMath::Fmod(S, Lap); if (S < 0) { S += Lap; }
		if (S < Straight) { P = S0 + D * S; Dir = D; return; }
		S -= Straight;
		if (S < Turn) { const double Ang = S / Rad; const FVector2D C = S0 + D * Straight + N * Rad; P = C - N * Rad * FMath::Cos(Ang) + D * Rad * FMath::Sin(Ang); Dir = (D * FMath::Cos(Ang) + N * FMath::Sin(Ang)); return; }
		S -= Turn;
		if (S < Straight) { P = S0 + D * (Straight - S) + N * 2.0 * Rad; Dir = -D; return; }
		S -= Straight;
		const double Ang = S / Rad; const FVector2D C = S0 + N * Rad; P = C + N * Rad * FMath::Cos(Ang) - D * Rad * FMath::Sin(Ang); Dir = (-D * FMath::Cos(Ang) - N * FMath::Sin(Ang));
	};
	// Height over the path: on the runway from A (roll) .. lift off 600 m on, climb at 6 % to cruise, down the far leg
	// level, descend on the last turn to 120 m, a 3 degree final onto A, flare over the last 15 m.
	const double Touch = Out_ + 250.0;         // where the wheels touch on the runway (from S0)
	const double Lift = Out_ + 650.0;          // where they leave it
	const auto Height = [&](double S, double Cruise) -> double
	{
		S = FMath::Fmod(S, Lap); if (S < 0) { S += Lap; }
		const double Final = Straight + 2.0 * Turn + Straight;   // the lap ends at S0 again: the final runs from the last turn's end
		(void)Final;
		if (S >= Lift && S < Straight + Turn) { return FMath::Min(Cruise, (S - Lift) * 0.08); }
		if (S >= Straight + Turn && S < 2.0 * Straight + Turn) { return Cruise; }
		if (S >= 2.0 * Straight + Turn) { const double U = (S - 2.0 * Straight - Turn) / Turn; return FMath::Lerp(Cruise, 140.0, U); }
		// The final straight (S0 to the touch point) at 3 degrees (eased into from 140 m), the roll, then the climb.
		if (S < Touch)
		{
			const double ToGo = Touch - S;
			const double Glide = FMath::Min(140.0, ToGo * 0.0524);
			const double Flare = ToGo < 280.0 ? Glide * FMath::Square(ToGo / 280.0) + Glide * 0.0 : Glide;
			return FMath::Min(Glide, Flare + (ToGo < 280.0 ? 0.0 : 0.0));
		}
		return 0.0;
	};
	struct FKind { FName Asset; double Length, Span, Cruise, Speed; bool bJet; };
	static TArray<FKind> Kinds;
	if (Kinds.Num() == 0)
	{
		// -modesair=id,id,...: the aircraft to fly the circuit (vehicles-engine), from their sidecars
		FString List;
		TArray<FString> Ids;
		if (FParse::Value(FCommandLine::Get(), TEXT("modesair="), List, false)) { List.ParseIntoArray(Ids, TEXT(","), true); }
		for (const FString& Id : Ids)
		{
			FKind K{ FName(*Id), 30.0, 28.0, 300.0, 65.0, false };
			if (const FWbAssetInfo* Info = FWbAssets::Get().Find(K.Asset); Info && Info->Sidecar.IsValid())
			{
				Info->Sidecar->TryGetNumberField(TEXT("length"), K.Length);
				Info->Sidecar->TryGetNumberField(TEXT("span"), K.Span);
				Info->Sidecar->TryGetBoolField(TEXT("jet"), K.bJet);
				K.Speed = K.bJet ? 80.0 : 55.0; K.Cruise = K.bJet ? 420.0 : 260.0;
			}
			Kinds.Add(K);
		}
		if (Kinds.Num() == 0) { Kinds = { { TEXT("aircraft_1966_jet_a"), 36.0, 34.0, 420.0, 85.0, true }, { TEXT("aircraft_1953_turboprop_a"), 26.0, 32.0, 260.0, 60.0, false } }; }
	}
	uint32 Id = 101;
	for (int32 K = 0; K < Kinds.Num(); ++K)
	{
		const FKind& Kind = Kinds[K];
		const double Lap_T = Lap / Kind.Speed;
		// -modesairat=<metres>: the first aircraft starts that far round the circuit (0: 2.85 km out on the final, 140 m up;
		// it touches down about 30 s later and goes round again), counted from the demo's first frame: a review capture
		// then sees the flare, the touchdown, the roll and the rotation. The others follow at even gaps.
		static double T0 = -1.0;
		if (T0 < 0.0) { T0 = T; }
		double At = 0.0;
		const bool bAt = FParse::Value(FCommandLine::Get(), TEXT("modesairat="), At);
		const double S = bAt ? FMath::Fmod((T - T0) * Kind.Speed + At + Lap * double(K) / double(Kinds.Num()) + Lap, Lap)
			: FMath::Fmod(T * Kind.Speed + Lap * (0.15 + double(K) / double(Kinds.Num())), Lap);
		FVector2D P, Dir, P2, Dir2;
		Place(S, P, Dir);
		Place(S + 30.0, P2, Dir2);
		(void)Lap_T;
		const double Hz = Height(S, FMath::Min(Kind.Cruise, CruiseCap)), Hz2 = Height(S + 30.0, FMath::Min(Kind.Cruise, CruiseCap));
		const double Ground = GroundZ;
		FWbAircraftView V;
		V.Id = Id++;
		V.Asset = FName(Kind.Asset);
		V.Length = Kind.Length; V.Span = Kind.Span; V.bJet = Kind.bJet;
		V.Pos = FVector(P.X, P.Y, Ground + Hz);
		V.Speed = Kind.Speed;
		const double Climb = FMath::Atan2(Hz2 - Hz, 30.0) + (Hz > 0.5 ? FMath::DegreesToRadians(2.5) : 0.0);   // nose a little up in flight
		const FVector F2(Dir.X, Dir.Y, 0.0);
		V.Forward = (F2 * FMath::Cos(Climb) + FVector::UpVector * FMath::Sin(Climb)).GetSafeNormal();
		// Bank into the turns: tan(bank) = v^2 k / g.
		const double Cross = Dir.X * Dir2.Y - Dir.Y * Dir2.X;
		const double K_ = FMath::Asin(FMath::Clamp(Cross, -1.0, 1.0)) / 30.0;
		const double Bank = Hz > 20.0 ? FMath::Atan(Kind.Speed * Kind.Speed * K_ / 9.81) : 0.0;
		const FVector Right = FVector::CrossProduct(V.Forward, FVector::UpVector).GetSafeNormal();
		const FVector Up0 = FVector::CrossProduct(Right, V.Forward).GetSafeNormal();
		V.Up = (Up0 * FMath::Cos(Bank) - Right * FMath::Sin(Bank)).GetSafeNormal();
		V.bGearDown = Hz < 150.0;
		V.Gear = FMath::Clamp((150.0 - Hz) / 40.0, 0.0, 1.0);
		V.AboveGround = Hz;
		V.bOnGround = Hz < 0.05;
		// the circuit's phases (touch and go): the final, the roll, the climb, the far leg, the way down. On the roll the
		// speed shown rises to rotation speed at the lift-off point (the path is walked at one speed).
		const double SS = FMath::Fmod(S, Lap);
		V.RotateSpeed = Kind.Speed * 0.97;
		if (SS >= Touch && SS < Lift) { V.Speed = Kind.Speed * (0.75 + 0.25 * (SS - Touch) / (Lift - Touch)); }
		V.Phase = SS < Touch ? (Hz < 60.0 ? 10 : 9) : SS < Lift ? 4 : SS < Straight + Turn ? 5 : SS < 2.0 * Straight + Turn ? 6 : 7;
		V.Livery = Livery(int32(V.Id % 12u));
		V.Livery2 = Livery2(int32(V.Id % 12u));
		Out.Add(V);
	}
}

// ---- The modes ---------------------------------------------------------------------------------------------

void FWbModes::Init(AActor* InOwner, bool bInDemo, FWbSteam* Steam)
{
	Owner = InOwner;
	bDemo = bInDemo;
	Ships.Init(Owner, Steam);
	SteamRef = Steam;
	Air.Init(Owner);
	Ships.Lamps = &Lamps;
	Air.Lamps = &Lamps;
	Air.Steam = Steam;
	Parts.Init(Owner, TEXT("station parts, depots, airports and piles"));
	Life.Init(Owner);
	Apron.Init(Owner, TEXT("the stands' ground equipment"));
	Canals.Init(Owner, TEXT("canals and locks"));
	bInit = true;
	FString Follow;
	if (FParse::Value(FCommandLine::Get(), TEXT("modesfollow="), Follow))
	{
		FString Dist;
		if (Follow.Split(TEXT(":"), &FollowWhat, &Dist)) { FollowDist = FCString::Atod(*Dist); } else { FollowWhat = Follow; }
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: modes: ships, aircraft%s"), bDemo ? TEXT(" (the demo's made-up traffic)") : TEXT(""));
}

namespace
{
	TArray<FVector> GFollowShips, GFollowAir;
}

bool FWbModes::FollowPoint(const FString& What, FVector& Out)
{
	const int32 Which = What.Len() > 0 && FChar::IsDigit(What[What.Len() - 1]) ? FMath::Max(0, FCString::Atoi(*What.Right(1)) - 1) : 0;
	const TArray<FVector>& From = What.StartsWith(TEXT("air")) ? GFollowAir : GFollowShips;
	if (!From.IsValidIndex(Which)) { return false; }
	Out = From[Which] + WbRail::Origin();
	return true;
}

void FWbModes::Update(const FWbMapData* Map, const AWbTerrain* Terrain, double GameSeconds, const FVector& CameraMap, const FWbTraffic* Traffic)
{
	if (!bInit) { return; }
	TArray<FWbShipView> AllShips = ShipViews;
	TArray<FWbAircraftView> AllAir = AircraftViews;
	if (bDemo && Map)
	{
		if (!Demo.IsBuilt()) { Demo.Build(*Map, Terrain); }
		Demo.Ships(GameSeconds, AllShips);
		TArray<FWbAir::FRunway> Runways;
		Demo.Aircraft(GameSeconds, AllAir, Runways);
		static bool bLit = false;
		if (!bLit) { Air.SetRunways(Runways); bLit = true; }
	}
	{ WB_SCOPE(ModesShipsMove); Ships.Update(AllShips, GameSeconds, CameraMap); }   // perf (night 5): scopes
	// The director's follow=ship|air (perf gate camera paths): where each one is this frame.
	GFollowShips.Reset(); GFollowAir.Reset();
	for (const FWbShipView& S : AllShips) { GFollowShips.Add(FVector(S.Pos.X, S.Pos.Y, S.WaterZ + 2.0)); }
	for (const FWbAircraftView& A : AllAir) { GFollowAir.Add(A.Pos); }
	{ WB_SCOPE(ModesCranes); DrawCranes(AllShips, GameSeconds, FMath::Clamp(GameSeconds - CraneClock, 0.0, 0.5)); }
	{ WB_SCOPE(ModesCrew); DrawCrew(AllShips, Terrain, Map, GameSeconds, FMath::Clamp(GameSeconds - CraneClock, 0.0, 0.5)); }
	{ WB_SCOPE(ModesCrowd); DrawCrowd(FMath::Clamp(GameSeconds - CraneClock, 0.0, 0.5)); }
	CraneClock = GameSeconds;
	if (!FollowWhat.IsEmpty())
	{
		// The camera follows the first ship or aircraft (its middle, a little above the water or at its height).
		bFollowHave = false;
		// ship, ship1, ship2 ...; air, air1 ...: which one (in the order of the views)
		int32 Which = FollowWhat.Len() > 3 && FChar::IsDigit(FollowWhat[FollowWhat.Len() - 1]) ? FCString::Atoi(*FollowWhat.Right(1)) : 0;
		// vehicles-engine (night 4): shipcycle / aircycle: each one in turn for modes.follow_cycle_s (6) seconds (a review of
		// every vessel or aircraft from the game camera in one run)
		if (FollowWhat.Contains(TEXT("cycle")))
		{
			const int32 Count = FollowWhat.StartsWith(TEXT("ship")) ? AllShips.Num() : FollowWhat.StartsWith(TEXT("air")) ? AllAir.Num() : 0;
			const double Period = FMath::Max(1.0, double(FWbTune::Get().F(TEXT("modes.follow_cycle_s"), 6.0f)));
			Which = Count > 0 ? int32(FMath::FloorToDouble(GameSeconds / Period)) % Count : 0;
		}
		if (FollowWhat.StartsWith(TEXT("ship")) && AllShips.IsValidIndex(Which)) { FollowAt = FVector(AllShips[Which].Pos.X, AllShips[Which].Pos.Y, AllShips[Which].WaterZ + 2.0); bFollowHave = true; }
		if (FollowWhat.StartsWith(TEXT("air")) && AllAir.IsValidIndex(Which)) { FollowAt = AllAir[Which].Pos; bFollowHave = true; }
		// roads-engine: road, road1 ...: the company's road vehicles (in the snapshot's order), at their roof
		if (FollowWhat.StartsWith(TEXT("road")) && Traffic && Which < Traffic->NumFleet()) { FollowAt = Traffic->FleetPos(Which) + FVector(0, 0, 2.0) - WbRail::Origin(); bFollowHave = true; }
		if (bFollowHave && !bFollowing && Owner)
		{
			if (AWbCameraPawn* Cam = AWbCameraPawn::Get(Owner))
			{
				FWbCamPose Pose = Cam->GetTarget();
				if (FollowDist > 0.0) { Pose.Dist = FollowDist; }
				Cam->SetTarget(Pose);
				Cam->SetFollow([this](FVector& Out) { Out = FollowAt + WbRail::Origin(); return bFollowHave; }, 0.0);
				bFollowing = true;
			}
		}
	}
	if (Terrain && CameraMap.Z > -1e8) { Air.GroundZ = Terrain->HeightAt(CameraMap.X, CameraMap.Y); }
	{ WB_SCOPE(ModesAir); Air.Update(AllAir, GameSeconds, CameraMap); }
	DrawBridges(AllAir, FMath::Clamp(GameSeconds - CraneClock, 0.0, 0.5));
	if (Traffic) { for (const FWbTraffic::FFleetLamp& L : Traffic->GetFleetLamps()) { Lamps.Add({ L.Pos, L.Colour, L.Strength, L.Size }); } }
	{ WB_SCOPE(ModesLamps); DrawLamps(); }
	// At a stand: steps at the front door, a fuel bowser by the right wing root, a tug with three baggage carts behind the left
	// wing (the aircraft artist's stand review). Placed in the aircraft's own frame, standing on the apron.
	{
		TArray<FWbPlaced::FItem> Kit;
		for (const FWbAircraftView& A : AllAir)
		{
			if (!A.bAtStand) { continue; }
			const FWbAssetInfo* Info = FWbAssets::Get().Find(A.Asset);
			if (!Info) { continue; }
			const FVector F = FVector(A.Forward.X, A.Forward.Y, 0.0).GetSafeNormal(), R = FVector(F.Y, -F.X, 0.0);   // forward, right
			const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(F.X, F.Y));                               // compass, the way the nose points
			const auto At = [&](const FVector& Local) { return A.Pos + R * Local.X - F * Local.Y; };              // asset space: +X right, -Y forward
			const auto Add = [&](const TCHAR* Asset, const FVector& Local, double Turn) { FWbPlaced::FItem I; I.Asset = Asset; I.Pos = At(Local); I.Bearing = Bearing + Turn; Kit.Add(I); };
			const double Size = FMath::Max(Info->BoundsM.IsValid ? Info->BoundsM.GetSize().Y : 20.0, 10.0);
			if (const FVector* Door = Info->Anchors.Find(FName(TEXT("door_l1"))))
			{
				Add(Door->Z > 2.6 ? TEXT("prop_air_stairs_a") : TEXT("prop_air_stairs_b"), FVector(Door->X - 2.0, Door->Y, 0.0), 90.0);   // facing the door
			}
			Add(TEXT("prop_air_fuel_a"), FVector(Size * 0.16 + 3.0, -Size * 0.02, 0.0), 0.0);
			Add(TEXT("prop_air_tug_a"), FVector(-Size * 0.22 - 3.0, Size * 0.18, 0.0), 180.0);
			for (int32 k = 0; k < 3; ++k) { Add(TEXT("prop_air_cart_a"), FVector(-Size * 0.22 - 3.0, Size * 0.18 + 3.4 + k * 3.0, 0.0), 180.0); }
			Add(TEXT("prop_air_chocks_a"), FVector(0.0, Size * 0.05, 0.0), 0.0);
		}
		Apron.Set(Kit);
	}
}

void FWbModes::DrawLamps()
{
	UInstancedStaticMeshComponent* C = LampComponent.Get();
	if (!C && Lamps.Num() == 0) { return; }
	if (!C)
	{
		static UMaterialInterface* Lamp = LoadMaterial(TEXT("/Game/Generated/Materials/Modes/M_WbLamp.M_WbLamp"));
		C = NewObject<UInstancedStaticMeshComponent>(Owner);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->NumCustomDataFloats = 4;
		if (Lamp) { C->SetMaterial(0, Lamp); }
		C->SetupAttachment(Owner->GetRootComponent());
		C->RegisterComponent();
		LampComponent = C;
	}
	TArray<FTransform> Xf;
	Xf.Reserve(Lamps.Num());
	for (const FWbLamp& L : Lamps) { Xf.Add(FTransform(FQuat::Identity, WbRail::ToUE(L.Pos), FVector(0.01 * L.Size))); }
	if (C->GetInstanceCount() != Xf.Num()) { C->ClearInstances(); if (Xf.Num()) { C->AddInstances(Xf, false, true); } }
	else if (Xf.Num()) { C->BatchUpdateInstancesTransforms(0, Xf, true, false, false); }
	for (int32 i = 0; i < Lamps.Num(); ++i) { C->SetCustomData(i, { Lamps[i].Colour.R, Lamps[i].Colour.G, Lamps[i].Colour.B, Lamps[i].Strength }, false); }
	C->MarkRenderStateDirty();
}

namespace
{
	[[maybe_unused]] FVector V3(const wb::present::Vec3& V) { return FVector(V.x, V.y, V.z); }
	/** The short load (a lorry's bed, a bay's dock) for a cargo, by its id (art 13's load_*_short_a). */
	[[maybe_unused]] FName ShortLoadFor(const std::string& Cargo)
	{
		if (Cargo == "wood") { return TEXT("load_logs_short_a"); }
		if (Cargo == "pulp") { return TEXT("load_chips_short_a"); }
		if (Cargo == "planks") { return TEXT("load_timber_short_a"); }
		if (Cargo == "paper") { return TEXT("load_paper_short_a"); }
		if (Cargo == "steel") { return TEXT("load_coils_short_a"); }
		if (Cargo == "iron_ore") { return TEXT("load_ore_short_a"); }
		if (Cargo == "goods") { return TEXT("load_goods_short_a"); }
		if (Cargo == "oil" || Cargo == "fuel") { return TEXT("load_drums_short_a"); }
		if (Cargo == "coal") { return TEXT("load_coal_short_a"); }
		if (Cargo == "grain" || Cargo == "flour") { return TEXT("load_sacks_short_a"); }
		return NAME_None;
	}
	[[maybe_unused]] FName AssetOf(const wb::Content& C, uint32 Type)
	{
		if (Type >= C.vehicles.size()) { return NAME_None; }
		return FName(UTF8_TO_TCHAR(C.vehicles[Type].asset.c_str()));
	}
}


#if WB_MODES_SHIPS
namespace
{
	/** The core's ships, once its snapshot has them (the header can land before the views do). */
	template <typename TSnap>
	void ReadShipViews(const TSnap& Snap, const wb::Map& M, const wb::Content& C, double Alpha, TArray<FWbShipView>& Out)
	{
		if constexpr (requires { Snap.ships; })
		{
	for (const auto& V : Snap.ships)
	{
		wb::present::ShipPose P;
		FWbRailSim::PoseShip(M, C, V, Alpha, P);
		FWbShipView S;
		S.Id = V.id;
		S.Asset = AssetOf(C, V.type);
		S.Pos = FVector2D(P.pos.x, P.pos.y);
		S.Dir = FVector2D(P.forward.x, P.forward.y).GetSafeNormal();
		S.WaterZ = P.pos.z;
		S.Speed = P.speed_m_s;
		S.bVisible = P.visible;
		const int32 TX = FMath::FloorToInt32(P.pos.x / 8.0), TY = FMath::FloorToInt32(P.pos.y / 8.0);
		S.Water = (TX >= 0 && TY >= 0 && TX < int32(M.width()) && TY < int32(M.height()) && wb::water_is_sea(M, TX, TY)) ? 1 : 0;
		S.Livery = Livery(int32(V.owner));
		S.Livery2 = Livery2(int32(V.owner));
		if constexpr (requires { V.load > 0u; }) { S.bLoaded = V.load > 0u; }   // the cargo part only when it carries some
		if constexpr (requires { V.capacity; }) { S.LoadFrac = V.capacity > 0u ? double(V.load) / double(V.capacity) : (S.bLoaded ? 1.0 : 0.0); }
		if (V.type < C.vehicles.size() && C.vehicles[V.type].cargo >= 0 && size_t(C.vehicles[V.type].cargo) < C.cargo.size())
		{
			S.Cargo = FName(UTF8_TO_TCHAR(C.cargo[size_t(C.vehicles[V.type].cargo)].id.c_str()));
		}
		if constexpr (requires { V.state; }) { S.bBerthed = uint8(V.state) == 8; }   // ShipState::Berthed
		// the towpath: on a canal the side its tile says (water_work_edge); on a river the left bank
		if (TX >= 0 && TY >= 0 && TX < int32(M.width()) && TY < int32(M.height()) && wb::water_work(M.tile(TX, TY)) == wb::kWorkCanal)
		{
			static const FVector2D EdgeDir[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };
			const FVector2D Left(-S.Dir.Y, S.Dir.X);
			S.TowSide = FVector2D::DotProduct(EdgeDir[int32(wb::water_work_edge(M.tile(TX, TY))) & 3], Left) >= 0.0 ? 1.0 : -1.0;
		}
			Out.Add(S);
	}

		}
	}
	template <typename TSnap>
	bool HasLocks(const TSnap& Snap) { if constexpr (requires { Snap.locks; }) { return true; } else { return false; } }
}
#endif

void FWbModes::ReadSnapshot(const wb::Snapshot& Snap, double Alpha, FWbTraffic* Traffic)
{
	Lamps.Reset();   // this frame's moving and flickering lamps: the works' here, the ships' and aircraft's in Update
	Cranes.Reset();
	CrowdSpots.Reset();
	Terminals.Reset();
	ShipViews.Reset();
	AircraftViews.Reset();
	if (!Snap.map || !Snap.map->content) { return; }
	const wb::Map& M = Snap.map->map;
	const wb::Content& C = *Snap.map->content;
	(void)M; (void)C; (void)Alpha; (void)Traffic;
#if WB_MODES_ROAD
	// (a generic lambda: read only once the snapshot has the road vehicles)
	const auto ReadRoad = [&](const auto& S)
	{
	if constexpr (requires { S.road_vehicles; })
	{
	if (Traffic)
	{
		TArray<FWbTraffic::FFleetCar> Fleet;
		Fleet.Reserve(int32(S.road_vehicles.size()));
		for (const auto& V : S.road_vehicles)
		{
			wb::present::RoadVehiclePose P;
			FWbRailSim::PoseRoadVehicle(M, C, V, Alpha, P);
			if (!P.visible) { continue; }
			FWbTraffic::FFleetCar F;
			F.Id = V.id;
			F.Asset = AssetOf(C, V.type);
			F.Pos = V3(P.body.pos); F.Forward = V3(P.body.forward); F.Up = V3(P.body.up);
			F.bTrailer = P.has_trailer;
			if (P.has_trailer) { F.TrailerPos = V3(P.trailer.pos); F.TrailerForward = V3(P.trailer.forward); }
			F.Rolled = P.rolled_m;
			F.Steer = float(P.steer_rad);
			F.Company = int32(V.owner);
			F.State = uint8(V.state);
			F.Livery = Livery(F.Company);
			if constexpr (requires { F.Livery2; }) { F.Livery2 = Livery2(F.Company); }
			wb::present::RoadPlace At;
			FWbRailSim::RoadPlace(M, V, Alpha, double(V.length_mm) * 0.0005, At);
			F.Middle.X = At.x; F.Middle.Y = At.y; F.Middle.Entry = int32(At.entry); F.Middle.Exit = int32(At.exit); F.Middle.Along = At.along; F.Middle.bValid = At.valid;
			if constexpr (requires { At.deck_m; }) { F.Middle.DeckM = At.deck_m; }   // on a bridge: the core's road height
			// what it carries, on its bed
			if (V.load > 0 && V.type < C.vehicles.size() && C.vehicles[V.type].cargo >= 0 && size_t(C.vehicles[V.type].cargo) < C.cargo.size())
			{
				F.Load = ShortLoadFor(C.cargo[size_t(C.vehicles[V.type].cargo)].id);
				F.Cargo = FName(UTF8_TO_TCHAR(C.cargo[size_t(C.vehicles[V.type].cargo)].id.c_str()));   // roads-engine: the art's load part of that cargo
				const FString Short = F.Load.ToString();
				F.LoadLong = Short.EndsWith(TEXT("_short_a")) ? FName(*Short.Replace(TEXT("_short_a"), TEXT("_a"))) : NAME_None;
			}
			Fleet.Add(F);
		}
		Traffic->SetFleet(MoveTemp(Fleet));
	}
	}
	};
	{ WB_SCOPE(ModesRoad); ReadRoad(Snap); }   // perf (night 5): scopes
#endif
	TArray<FWbPlaced::FItem> Placed;
	const AWbTerrain* Land = Owner ? AWbTerrain::Get(Owner) : nullptr;
	const auto GroundAt = [Land](double X, double Y) { return Land ? Land->HeightAt(X, Y) : 0.0; };
	// The era's art of a part: the newest of its family not newer than the year (stop_bus_1910_a, ..._1930_a, ...).
	const auto EraAsset = [&Snap](const TCHAR* Family, std::initializer_list<int32> Eras) -> FName
	{
		int32 Pick = *Eras.begin();
		for (const int32 E : Eras) { if (E <= Snap.year + 2) { Pick = E; } }
		return FName(*FString::Printf(TEXT("%s_%d_a"), Family, Pick));
	};
	(void)GroundAt; (void)EraAsset;
#if WB_MODES_PARTS
	for (int32 StIndex = 0; StIndex < int32(Snap.map->stations.size()); ++StIndex)
	{
		const wb::StationView& St = Snap.map->stations[size_t(StIndex)];
		for (const wb::StationPart& Part : St.parts)
		{
			if (Part.kind == wb::kPartQuay)
			{
				// A quay, tile by tile along its row, its front (the art's -Y) to the water; the era's dock crane on the first.
				const bool bLate = Snap.year >= 1950;
				for (int32 dy = 0; dy < Part.h; ++dy)
				for (int32 dx = 0; dx < Part.w; ++dx)
				{
					FWbPlaced::FItem I;
					const double X = (Part.x0 + dx) * 8.0 + 4.0, Y = (Part.y0 + dy) * 8.0 + 4.0;
					I.Pos = FVector(X, Y, GroundAt(X, Y));
					I.Bearing = 180.0 - 90.0 * double(Part.rot & 3);
					I.Asset = bLate ? FName(TEXT("quay_concrete_1950_a")) : FName(TEXT("quay_stone_1850_a"));
					Placed.Add(I);
					// The quay's clutter: a few barrels or crates on some tiles, each turned and set its own way (never the same spot twice).
					{
						const uint32 H = HashCombine(GetTypeHash(Part.x0 + dx), GetTypeHash(Part.y0 + dy * 7919));
						if (H % 3 != 0)
						{
							const double Yaw = FMath::DegreesToRadians(180.0 - I.Bearing);
							const double LX = (double((H >> 4) % 100) / 100.0 - 0.5) * 5.0, LY = 0.8 + double((H >> 12) % 100) / 100.0 * 2.2;   // behind the edge, on the quay
							FWbPlaced::FItem Clutter = I;
							Clutter.Asset = (H >> 20) & 1 ? FName(TEXT("prop_quay_barrels_a")) : FName(TEXT("prop_quay_crates_a"));
							Clutter.Pos = I.Pos + FVector(LX * FMath::Cos(Yaw) - LY * FMath::Sin(Yaw), LX * FMath::Sin(Yaw) + LY * FMath::Cos(Yaw), 0.0);
							Clutter.Bearing = I.Bearing + double((H >> 8) % 360);
							Placed.Add(Clutter);
						}
					}
					if (dx + dy == 0 || ((dx + dy) % 3) == 2)
					{
						if (const FWbAssetInfo* Q = FWbAssets::Get().Find(I.Asset))
						{
							if (const FVector* At = Q->Anchors.Find(FName(TEXT("crane_0"))))
							{
								// the anchor turned with the quay: bearing B faces the art's -Y; yaw counter-clockwise = 180 - B
								const double Yaw = FMath::DegreesToRadians(180.0 - I.Bearing);
								FWbPlaced::FItem Crane = I;
								Crane.Asset = bLate ? FName(TEXT("crane_dock_1955_a")) : FName(TEXT("crane_dock_1880_a"));
								Crane.Pos = I.Pos + FVector(At->X * FMath::Cos(Yaw) - At->Y * FMath::Sin(Yaw), At->X * FMath::Sin(Yaw) + At->Y * FMath::Cos(Yaw), At->Z);
								Crane.bNoRotors = true;   // its jib slews (DrawCranes)
								Placed.Add(Crane);
								Cranes.Add({ Crane.Asset, Crane.Pos, Crane.Bearing });
							}
						}
					}
				}
				continue;
			}
			const bool bBus = Part.kind == wb::kPartBusStop || Part.kind == wb::kPartBusBay;
			const bool bLorry = Part.kind == wb::kPartLorryStop || Part.kind == wb::kPartLorryBay;
			if (!bBus && !bLorry) { continue; }   // quays and airports are drawn from their own views
			const bool bThrough = Part.kind == wb::kPartBusStop || Part.kind == wb::kPartLorryStop;
			for (int32 dy = 0; dy < Part.h; ++dy)
			for (int32 dx = 0; dx < Part.w; ++dx)
			{
				FWbPlaced::FItem I;
				const double X = (Part.x0 + dx) * 8.0 + 4.0, Y = (Part.y0 + dy) * 8.0 + 4.0;
				I.Pos = FVector(X, Y, GroundAt(X, Y));
				// Drive-through: rot 0 the road runs north-south (the art's road runs along Y); a bay: its opening faces rot.
				I.Bearing = bThrough ? (Part.rot & 1 ? 90.0 : 180.0) : 180.0 - 90.0 * double(Part.rot & 3);
				// art 13's road parts: a bus stop and a lorry kerb drawn over the straight road, a bus bay and a lorry bay off it
				const TCHAR* Family = Part.kind == wb::kPartBusStop ? TEXT("stop_bus") : Part.kind == wb::kPartLorryStop ? TEXT("stop_lorry_kerb")
					: Part.kind == wb::kPartBusBay ? TEXT("stop_bus_bay") : TEXT("stop_lorry");
				I.Asset = EraAsset(Family, { 1910, 1930, 1965, 1995, 2045 });
				Placed.Add(I);
				// A bus stop's people: a few on the pavement by where the bus's front door stops, as many as wait (to four a side).
				if ((Part.kind == wb::kPartBusStop || Part.kind == wb::kPartBusBay) && StIndex < int32(Snap.stations.size()) && C.passengers >= 0)
				{
					const wb::StationStatus& Status = Snap.stations[size_t(StIndex)];
					const wb::u32 Waiting = size_t(C.passengers) < Status.cargo.size() ? Status.cargo[size_t(C.passengers)].waiting : 0;
					const int32 N = FMath::Min(8, int32((Waiting + 9) / 10));
					const double Yaw = FMath::DegreesToRadians(180.0 - I.Bearing);
					const auto Local = [&](double LX, double LY) { return I.Pos + FVector(LX * FMath::Cos(Yaw) - LY * FMath::Sin(Yaw), LX * FMath::Sin(Yaw) + LY * FMath::Cos(Yaw), 0.0); };
					for (int32 n = 0; n < N; ++n)
					{
						const uint32 H = HashCombine(GetTypeHash(StIndex), GetTypeHash(n));
						const bool bRight = Part.kind == wb::kPartBusStop && (n & 1);   // a drive-through stop has a kerb each side
						const double Side = bRight ? 1.0 : -1.0;
						const double LX = Part.kind == wb::kPartBusBay ? 1.9 + double(H % 7) * 0.08 : Side * (3.45 + double(H % 5) * 0.12);
						const double LY = (bRight ? -1.0 : 1.0) * (2.6 - double(n / 2) * 1.25 - double((H >> 4) % 10) * 0.05);
						FSpot Sp;
						Sp.Pos = Local(LX, LY);
						Sp.Pos.Z = GroundAt(Sp.Pos.X, Sp.Pos.Y) + 0.12;   // on the kerb
						Sp.Bearing = I.Bearing + (LX < 0.0 ? 90.0 : -90.0) + double(int32((H >> 8) % 50) - 25);   // facing the road, more or less
						CrowdSpots.Add(Sp);
					}
				}
				// A lorry bay's dock: the freight waiting there, as short loads laid across it (pile_0, pile_1).
				if (Part.kind == wb::kPartLorryBay && StIndex < int32(Snap.stations.size()))
				{
					const wb::StationStatus& Status = Snap.stations[size_t(StIndex)];
					int32 Best = -1; wb::u32 Most = 0;
					for (int32 c = 0; c < int32(Status.cargo.size()) && c < int32(C.cargo.size()); ++c)
					{
						if (c == C.passengers || c == C.mail) { continue; }
						if (Status.cargo[size_t(c)].waiting > Most) { Most = Status.cargo[size_t(c)].waiting; Best = c; }
					}
					const FName Load = Best >= 0 ? ShortLoadFor(C.cargo[size_t(Best)].id) : NAME_None;
					const FWbAssetInfo* Bay = FWbAssets::Get().Find(I.Asset);
					if (!Load.IsNone() && Bay)
					{
						const int32 Spots = Most >= 60 ? 2 : Most > 0 ? 1 : 0;
						const double Yaw = FMath::DegreesToRadians(180.0 - I.Bearing);
						for (int32 k = 0; k < Spots; ++k)
						{
							const FVector* At = Bay->Anchors.Find(FName(*FString::Printf(TEXT("pile_%d"), k)));
							if (!At) { continue; }
							FWbPlaced::FItem L;
							L.Asset = Load;
							L.Pos = I.Pos + FVector(At->X * FMath::Cos(Yaw) - At->Y * FMath::Sin(Yaw), At->X * FMath::Sin(Yaw) + At->Y * FMath::Cos(Yaw), At->Z);
							L.Bearing = I.Bearing + 90.0;   // across the bay (the sidecar's pile_axis x)
							Placed.Add(L);
						}
					}
				}
			}
		}
	}
	for (const wb::DepotView& D : Snap.map->depots)
	{
		if (D.mode == 2)   // water (wb::kModeWater)
		{
			FWbPlaced::FItem I;
			const double X = D.x * 8.0 + 4.0, Y = D.y * 8.0 + 4.0;
			I.Pos = FVector(X, Y, GroundAt(X, Y));
			I.Bearing = 180.0 - 90.0 * double(D.entry & 3);
			I.Asset = Snap.year >= 1950 ? FName(TEXT("boatyard_1960_a")) : FName(TEXT("boatyard_a"));
			Placed.Add(I);
			continue;
		}
		if (D.mode != 1) { continue; }   // road (wb::kModeRoad)
		FWbPlaced::FItem I;
		const double X = D.x * 8.0 + 4.0, Y = D.y * 8.0 + 4.0;
		I.Pos = FVector(X, Y, GroundAt(X, Y));
		I.Bearing = 180.0 - 90.0 * double(D.entry & 3);
		I.Asset = EraAsset(TEXT("depot_road"), { 1905, 1930, 1965, 1995, 2045 });
		Placed.Add(I);
	}
#endif
#if WB_MODES_AIR
	TArray<FVector> EdgeLamps, ApproachLamps;
	struct FWbAirportDrawn { bool bMade = false; TArray<FWbPlaced::FItem> Placed; TArray<FVector> Edge, Approach; TArray<FCrane> Terminals; };
	static TMap<uint32, FWbAirportDrawn> GWbAirportDrawn;   // perf (night 5): by everything in the airport's view that changes its drawing
	for (const wb::present::AirportView& Ap : Snap.airports)
	{
		// perf (night 5): an airport's pieces, lights and terminals are worked out again only when its view changes (they
		// were made every frame: on the 2000 game about 5,400 pieces a frame, each its names converted, then hashed by Parts).
		uint32 AKey = HashCombine(HashCombine(GetTypeHash(Ap.station), GetTypeHash(int32(Ap.layout))), GetTypeHash(&C));   // (C: the game's content)
		for (const int32 V : { Ap.x0, Ap.y0, Ap.w, Ap.h, int32(Ap.rot), Ap.level, Ap.built_year, int32(Ap.lights), int32(Ap.wind_end), FMath::RoundToInt32(Ap.wind_heading_deg),
			int32(Ap.runway_busy), int32(Ap.stands), int32(Ap.stands_taken), int32(Snap.year) }) { AKey = HashCombine(AKey, GetTypeHash(V)); }
		if (GWbAirportDrawn.Num() > 256 && !GWbAirportDrawn.Contains(AKey)) { GWbAirportDrawn.Reset(); }   // (wind and stands come and go)
		FWbAirportDrawn& Got = GWbAirportDrawn.FindOrAdd(AKey);
		if (!Got.bMade)
		{
			Got.bMade = true;
			wb::present::AirportDraw D;
			FWbRailSim::AirportDraw(C, Ap, D);
			for (const auto& L : D.edge_lights) { Got.Edge.Add(V3(L.pos)); }
			for (const auto& L : D.approach_lights) { Got.Approach.Add(V3(L.pos)); }
			int32 StandNo = 0;
			for (const auto& Piece : D.pieces)
			{
				FWbPlaced::FItem I;
				FString Id = UTF8_TO_TCHAR(Piece.asset.c_str());
				// the apron in four takes (turned, shifted, stained), chosen per tile so no grid shows; stands numbered in order
				const uint32 H = HashCombine(GetTypeHash(FMath::RoundToInt32(Piece.pos.x)), GetTypeHash(FMath::RoundToInt32(Piece.pos.y) * 31));
				if (Id == TEXT("airport_apron")) { static const TCHAR* Takes[4] = { TEXT(""), TEXT("_b"), TEXT("_c"), TEXT("_d") }; const FString Take = Id + Takes[H % 4]; if (FWbAssets::Get().Find(FName(*Take))) { Id = Take; } }
				else if (Id == TEXT("airport_apron_stand") && StandNo < 12) { const FString No = FString::Printf(TEXT("airport_apron_stand_%02d"), ++StandNo); if (FWbAssets::Get().Find(FName(*No))) { Id = No; } }
				I.Asset = FName(*Id); I.Pos = V3(Piece.pos); I.Bearing = 180.0 - Piece.yaw_deg;
				Got.Placed.Add(I);
			}
			for (const auto& O : D.objects)
			{
				FWbPlaced::FItem I; I.Asset = FName(UTF8_TO_TCHAR(O.asset.c_str())); I.Pos = V3(O.pos); I.Bearing = 180.0 - O.yaw_deg; Got.Placed.Add(I);
				if (const FWbAssetInfo* Info = FWbAssets::Get().Find(I.Asset)) { for (const FWbAssetPart& P : Info->Parts) { if (P.Kind == TEXT("jet_bridge")) { Got.Terminals.Add({ I.Asset, I.Pos, I.Bearing }); break; } } }
			}
		}
		Placed.Append(Got.Placed); EdgeLamps.Append(Got.Edge); ApproachLamps.Append(Got.Approach); Terminals.Append(Got.Terminals);
	}
	if (!bDemo) { Air.SetLamps(EdgeLamps, ApproachLamps); }
#endif
	{ WB_SCOPE(ModesPiles); ReadPiles(Snap, Placed); }
	{
		// what the snapshot held when the set changes (a part that comes and goes is a finding for the core)
		static int32 LastParts = -1;
		if (Placed.Num() != LastParts)
		{
			int32 NParts = 0;
#if WB_MODES_PARTS
			for (const wb::StationView& St : Snap.map->stations) { NParts += int32(St.parts.size()); }
#endif
			UE_LOG(LogWb, Display, TEXT("LogWb: modes: tick %u: %d stations (%d parts), %d depots -> %d placed"), Snap.tick, int32(Snap.map->stations.size()), NParts, int32(Snap.map->depots.size()), Placed.Num());
			LastParts = Placed.Num();
		}
	}
	{ WB_SCOPE(ModesPartsSet); Parts.Set(Placed); }
#if WB_MODES_SHIPS
	{ WB_SCOPE(ModesWaterworks); ReadWaterworks(Snap, Alpha); }
#endif
#if WB_MODES_SHIPS
	{ WB_SCOPE(ModesShipViews); ReadShipViews(Snap, M, C, Alpha, ShipViews); }
#endif
#if WB_MODES_AIR
	for (const wb::present::AircraftView& V : Snap.aircraft)
	{
		wb::present::AircraftPose P;
		FWbRailSim::PoseAircraft(V, Alpha, P);
		FWbAircraftView A;
		A.Id = V.id;
		A.Asset = AssetOf(C, V.type);
		A.Pos = V3(P.body.pos); A.Forward = V3(P.body.forward); A.Up = V3(P.body.up);
		A.Speed = P.speed_m_s;
		A.bGearDown = P.gear > 0.5;
		A.Gear = P.gear;
		A.AboveGround = P.on_ground ? 0.0 : FMath::Max(0.0, A.Pos.Z - GroundAt(A.Pos.X, A.Pos.Y));
		A.bAtStand = V.phase == 1;   // wb::AirPhase::AtStand
		bool bJet = false;
		if (const FWbAssetInfo* Info = FWbAssets::Get().Find(A.Asset); Info && Info->Sidecar.IsValid()) { Info->Sidecar->TryGetBoolField(TEXT("jet"), bJet); }
		A.bJet = bJet;
		A.Livery = Livery(int32(V.owner));
		A.Livery2 = Livery2(int32(V.owner));
		A.Phase = V.phase;
		A.Rolled = P.rolled_m;
		A.bOnGround = P.on_ground;
		if (V.type < C.vehicles.size()) { A.RotateSpeed = double(C.vehicles[V.type].air.approach_mm_s) * 1.25 / 1000.0; }
		AircraftViews.Add(A);
	}
#endif
}

#if WB_MODES_SHIPS
namespace
{
	// Compass bearing of a tile edge (0 S, 1 E, 2 N, 3 W): the way the art's -Y side faces when turned to it.
	double EdgeBearing(int32 Edge) { static const double B[4] = { 180.0, 90.0, 0.0, 270.0 }; return B[Edge & 3]; }
	constexpr int32 EDX[4] = { 0, 1, 0, -1 };
	constexpr int32 EDY[4] = { -1, 0, 1, 0 };
}

void FWbModes::ReadWaterworks(const wb::Snapshot& Snap, double Alpha)
{
	const wb::Map& M = Snap.map->map;
	// 1. Canals: each canal tile's piece from the ways it joins (straight, corner, tee, cross, end; the art's way runs along
	// Y, the towpath on +X), turned to fit. Only the chunks that changed since the last map are looked at again.
	if (Snap.map.get() != CanalMapSeen)
	{
		const wb::MapSnapshot* Old = CanalMapHeld ? static_cast<const wb::MapSnapshot*>(CanalMapHeld.get()) : nullptr;
		const bool bAll = !Old || Old->map.width() != M.width() || Old->map.height() != M.height();
		for (int32 CY = 0; CY < M.chunks_y(); ++CY)
		for (int32 CX = 0; CX < M.chunks_x(); ++CX)
		{
			if (!bAll && FWbRailSim::ChunkUnchanged(M, Old->map, CX, CY)) { continue; }   // through the core module (its functions are not exported)
			TArray<FWbPlaced::FItem>& Items = CanalChunks.FindOrAdd(CY * 4096 + CX);
			Items.Reset();
			const int32 X0 = CX * 32, Y0 = CY * 32, X1 = FMath::Min(X0 + 32, int32(M.width())), Y1 = FMath::Min(Y0 + 32, int32(M.height()));
			for (int32 Y = Y0; Y < Y1; ++Y)
			for (int32 X = X0; X < X1; ++X)
			{
				const wb::Tile& T = M.tile(X, Y);
				if (T.ground == uint8(wb::Ground::Water) && wb::water_work(T) == wb::kWorkSea) { SeaLevel = double(T.water_level); }
				if (T.ground != uint8(wb::Ground::Water) || wb::water_work(T) != wb::kWorkCanal) { continue; }
				int32 Ways = 0;
				for (int32 E = 0; E < 4; ++E)
				{
					const int32 NX = X + EDX[E], NY = Y + EDY[E];
					if (NX < 0 || NY < 0 || NX >= int32(M.width()) || NY >= int32(M.height())) { continue; }
					const wb::Tile& N = M.tile(NX, NY);
					if (N.ground != uint8(wb::Ground::Water)) { continue; }
					// the same water, or a lock whose row runs this way (its low end joins the lower pound, its high end the upper)
					if (N.water_level == T.water_level || wb::water_work(N) == wb::kWorkLock) { Ways |= 1 << E; }
				}
				FWbPlaced::FItem I;
				I.Pos = FVector(X * 8.0 + 4.0, Y * 8.0 + 4.0, double(T.water_level));
				const int32 Towpath = int32(wb::water_work_edge(T)) & 3;
				const int32 Count = FMath::CountBits(uint32(Ways));
				if (Count >= 4) { I.Asset = TEXT("canal_cross_a"); I.Bearing = 180.0; }
				else if (Count == 3)
				{
					int32 Missing = 0; for (int32 E = 0; E < 4; ++E) { if (!(Ways & (1 << E))) { Missing = E; } }
					static const double ByMissing[4] = { 90.0, 0.0, 270.0, 180.0 };   // the art's tee lacks its W way at 180
					I.Asset = TEXT("canal_tee_a"); I.Bearing = ByMissing[Missing];
				}
				else if (Count == 2 && (Ways == 5 || Ways == 10))
				{
					// straight: along Y at 180 (towpath east) or 0 (towpath west); across at 90 (towpath north) or 270 (south)
					I.Asset = TEXT("canal_straight_a");
					I.Bearing = Ways == 5 ? (Towpath == 3 ? 0.0 : 180.0) : (Towpath == 0 ? 270.0 : 90.0);
				}
				else if (Count == 2)
				{
					// corner: the art's ways are S and E at 180; E, N at 90; N, W at 0; W, S at 270
					I.Asset = TEXT("canal_corner_a");
					I.Bearing = Ways == (1 | 2) ? 180.0 : Ways == (2 | 4) ? 90.0 : Ways == (4 | 8) ? 0.0 : 270.0;
				}
				else
				{
					int32 Way = 0; for (int32 E = 0; E < 4; ++E) { if (Ways & (1 << E)) { Way = E; } }
					I.Asset = TEXT("canal_end_a"); I.Bearing = EdgeBearing(Way);
				}
				Items.Add(I);
			}
		}
		CanalMapSeen = Snap.map.get();
		CanalMapHeld = std::static_pointer_cast<const void>(Snap.map);
	}
	if (FWbTune::Get().Has(TEXT("modes.sea_level"))) { SeaLevel = FWbTune::Get().F(TEXT("modes.sea_level"), -1000.0f); }   // to judge the sea on any water
	if (SeaLevel != SeaLevelSet)
	{
		if (const AWbTerrain* Terrain = AWbTerrain::Get(Owner)) { if (UMaterialInstanceDynamic* W = Terrain->GetWaterMaterial()) { W->SetScalarParameterValue(TEXT("SeaLevel"), float(SeaLevel)); SeaLevelSet = SeaLevel; } }
		UE_LOG(LogWb, Display, TEXT("LogWb: modes: the sea at %.1f m (swell and surf)"), SeaLevel);
	}
	TArray<FWbPlaced::FItem> All;
	for (const TPair<int32, TArray<FWbPlaced::FItem>>& C : CanalChunks) { All.Append(C.Value); }
	// 2. Locks: the lower head at the low end, chambers, the upper head at the high end turned about; z = the low water.
	for (TPair<FName, FGateSet>& G : Gates) { G.Value.Xf.Reset(); G.Value.Custom.Reset(); }
	TArray<FTransform> WaterXf;
	const FVector Origin = WbRail::Origin();
	// (a generic lambda: the core's lock views are read only once its snapshot has them)
	const auto ReadLocks = [&](const auto& S)
	{
		if constexpr (requires { S.locks; })
		{
		for (const auto& L : S.locks)
		{
			wb::present::LockPose LP;
			FWbRailSim::PoseLock(L, Alpha, LP);
			const int32 Rise = FMath::Clamp(int32(L.rise + 0.5), 1, 4);
			const int32 Up = int32(L.up) & 3, Down = (Up + 2) & 3;
			const int32 Len = FMath::Max(int32(L.length), 2);
			for (int32 i = 0; i < Len; ++i)
			{
				FWbPlaced::FItem I;
				const int32 TX = L.x + EDX[Up] * i, TY = L.y + EDY[Up] * i;
				I.Pos = FVector(TX * 8.0 + 4.0, TY * 8.0 + 4.0, double(L.low));
				const bool bLow = i == 0, bHigh = i == Len - 1;
				I.Asset = FName(*FString::Printf(TEXT("%s_r%d"), bLow ? TEXT("lock_head_lower_a") : bHigh ? TEXT("lock_head_upper_a") : TEXT("lock_chamber_a"), Rise));
				I.Bearing = bHigh ? EdgeBearing(Up) : EdgeBearing(Down);
				All.Add(I);
				// The head's gate leaves, swung by how far that pair is open.
				if (bLow || bHigh)
				{
					const FWbAssetInfo* Info = FWbAssets::Get().Find(I.Asset);
					if (!Info) { continue; }
					const double Open = FMath::Clamp(double(bLow ? LP.gate_low_open : LP.gate_high_open), 0.0, 1.0);
					const FRotator Turn(0.0, FWbAssets::YawForBearing(I.Bearing), 0.0);
					for (const FWbAssetPart& Part : Info->Parts)
					{
						if (Part.Kind != TEXT("gate")) { continue; }
						double Closed = 0.0, OpenDeg = 90.0;
						if (Part.Json.IsValid()) { Part.Json->TryGetNumberField(TEXT("closed_deg"), Closed); Part.Json->TryGetNumberField(TEXT("open_deg"), OpenDeg); }
						const double Ease = Open * Open * (3.0 - 2.0 * Open);
						const double Deg = FMath::Lerp(Closed, OpenDeg, Ease);
						// asset space: (x, y, z) Blender metres -> Unreal local (x, -y, z) cm; the leaf turns about Z at its hinge
						const FVector Hinge(Part.At.X * 100.0, -Part.At.Y * 100.0, Part.At.Z * 100.0);
						const FTransform Local(FRotator(0.0, -Deg, 0.0), Hinge);
						const FTransform World = Local * FTransform(Turn, WbRail::ToUE(I.Pos));
						FGateSet& Set = Gates.FindOrAdd(Part.Mesh);
						Set.Xf.Add(World);
						float W[WbWeather::NumFloats];   // water: the masters' per-instance numbers, as for every placed piece
						WbWeather::Fill(W, FMath::Frac(float(I.Pos.X * 0.137 + I.Pos.Y * 0.071)), 1.0f, WbWeather::ForPlaced(*Info, I.Pos, 1.0f));
						Set.Custom.Append(W, WbWeather::NumFloats);
					}
				}
			}
			// The chamber's water: between the heads, at the level the lock is at now.
			const double ChamberLen = Len * 8.0 - 2.0;   // from the lower gates to the upper: the row less a metre at each end
			const FVector2D Mid = FVector2D(L.x * 8.0 + 4.0, L.y * 8.0 + 4.0) + FVector2D(EDX[Up], EDY[Up]) * ((Len - 1) * 4.0);
			const bool bAlongY = Up == 0 || Up == 2;
			const FVector Scale = bAlongY ? FVector(6.0 / 1.0, ChamberLen / 1.0, 1.0) : FVector(ChamberLen, 6.0, 1.0);
			WaterXf.Add(FTransform(FQuat::Identity, WbRail::ToUE(FVector(Mid.X, Mid.Y, LP.chamber_z + 0.01)), Scale));
		}
		}
	};
	ReadLocks(Snap);
	Canals.Set(All);
	for (TPair<FName, FGateSet>& G : Gates)
	{
		if (!G.Value.Component.IsValid() && G.Value.Xf.Num()) { G.Value.Component = WbRail::MakeInstances(Owner, G.Key, WbWeather::NumFloats, true); }
		UInstancedStaticMeshComponent* C = G.Value.Component.Get();
		if (!C) { continue; }
		if (C->GetInstanceCount() != G.Value.Xf.Num())
		{
			C->ClearInstances();
			if (G.Value.Xf.Num()) { C->AddInstances(G.Value.Xf, false, true); }
			for (int32 k = 0; k < G.Value.Xf.Num(); ++k) { C->SetCustomData(k, MakeArrayView(&G.Value.Custom[k * WbWeather::NumFloats], WbWeather::NumFloats), k + 1 == G.Value.Xf.Num()); }
		}
		else if (G.Value.Xf.Num()) { C->BatchUpdateInstancesTransforms(0, G.Value.Xf, true, true, false); }
	}
	// One plane per chamber (the engine's 1 m plane, scaled) in the land's own water material: plain components, as the
	// water master is not made for instancing.
	while (ChamberWater.Num() < WaterXf.Num())
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		if (const AWbTerrain* Terrain = AWbTerrain::Get(Owner)) { if (UMaterialInterface* W = Terrain->GetWaterMaterial()) { C->SetMaterial(0, W); } }
		C->SetupAttachment(Owner->GetRootComponent());
		C->RegisterComponent();
		ChamberWater.Add(C);
	}
	for (int32 i = 0; i < ChamberWater.Num(); ++i)
	{
		if (UStaticMeshComponent* C = ChamberWater[i].Get())
		{
			C->SetVisibility(i < WaterXf.Num());
			if (i < WaterXf.Num()) { C->SetRelativeTransform(WaterXf[i]); }
		}
	}
	(void)Origin;
}
#endif

void FWbModes::ReadPiles(const wb::Snapshot& Snap, TArray<FWbPlaced::FItem>& Out)
{
	if (!Snap.map || !Snap.map->content) { return; }
	const wb::Map& M = Snap.map->map;
	const wb::Content& C = *Snap.map->content;
	// Where each industry's art stands: the map object of its kind inside its footprint (looked for again when the
	// industries change, or every half minute: an era's new art).
	// (only when the industries change or a new year may bring a new era's art: walking every map object is a hitch on a big map)
	uint32 Sig = HashCombine(uint32(Snap.map->industries.size()), uint32(Snap.year));
	for (const wb::IndustryView& I : Snap.map->industries) { Sig = HashCombine(Sig, I.id); }
	if (Sig != WorksSig)
	{
		WorksSig = Sig;
		Works.Reset();
		TMap<FIntPoint, int32> ByTile;   // every tile of an industry's footprint -> its index
		for (int32 k = 0; k < int32(Snap.map->industries.size()); ++k)
		{
			const wb::IndustryView& I = Snap.map->industries[size_t(k)];
			if (I.type >= C.industries.size()) { continue; }
			const wb::IndustryType& T = C.industries[I.type];
			for (int32 dy = 0; dy < T.fp_h; ++dy) for (int32 dx = 0; dx < T.fp_w; ++dx) { ByTile.Add(FIntPoint(I.x + dx, I.y + dy), k); }
			FWorks W;
			W.Id = I.id;
			W.HalfX = T.fp_w * 4.0 + 6.0; W.HalfY = T.fp_h * 4.0 + 6.0;
			Works.Add(W);
		}
		if (ByTile.Num() > 0)
		{
			for (wb::u32 Oi = 0; Oi < M.objects.slot_count(); ++Oi)
			{
				if (!M.objects.alive_at(Oi)) { continue; }
				const wb::MapObject& O = M.objects.at(Oi);
				if (O.type >= C.objects.size()) { continue; }
				const wb::ObjectType& Type = C.objects[O.type];
				if (Type.id.rfind("industry_", 0) != 0 && Type.asset.rfind("industry_", 0) != 0) { continue; }
				const int32* K = ByTile.Find(FIntPoint(O.x_mm / 8000, O.y_mm / 8000));
				if (!K) { continue; }
				FWorks& W = Works[*K];
				const FName Own(UTF8_TO_TCHAR(Type.id.c_str()));
				W.Asset = FWbAssets::Get().Find(Own) ? Own : FName(UTF8_TO_TCHAR(Type.asset.c_str()));
				W.Pos = FVector(O.x_mm * 0.001, O.y_mm * 0.001, double(Snap.map->industries[size_t(*K)].level));
				W.Yaw = wb::present::object_yaw_deg(O, Type);
			}
		}
	}
	const auto LoadFor = [](const std::string& Cargo) -> FName
	{
		if (Cargo == "wood") { return TEXT("load_logs_short_a"); }   // the yards' anchors are spaced for the short loads
		if (Cargo == "pulp") { return TEXT("load_chips_short_a"); }
		if (Cargo == "planks") { return TEXT("load_timber_short_a"); }
		if (Cargo == "paper") { return TEXT("load_paper_short_a"); }
		if (Cargo == "steel") { return TEXT("load_coils_short_a"); }
		if (Cargo == "goods") { return TEXT("load_goods_short_a"); }
		if (Cargo == "iron_ore") { return TEXT("load_ore_short_a"); }
		if (Cargo == "coal") { return TEXT("load_coal_short_a"); }
		if (Cargo == "grain" || Cargo == "flour") { return TEXT("load_sacks_short_a"); }
		return NAME_None;
	};
	const int32 NI = FMath::Min(int32(Works.Num()), int32(Snap.industries.size()));
	for (int32 k = 0; k < NI; ++k)
	{
		const FWorks& W = Works[k];
		const FWbAssetInfo* Info = W.Asset.IsNone() ? nullptr : FWbAssets::Get().Find(W.Asset);
		if (!Info || Info->Anchors.Num() == 0) { continue; }
		// The works in motion: a refinery's flare burning and guttering, the glow of firing doors and molten metal, and the
		// smoke_* stacks (the chimney_* and steam_* ones are the railway's, WbRailWorld).
		{
			const double Yw = FMath::DegreesToRadians(W.Yaw);
			const auto Place = [&](const FVector& A) { return W.Pos + FVector(A.X * FMath::Cos(Yw) - A.Y * FMath::Sin(Yw), A.X * FMath::Sin(Yw) + A.Y * FMath::Cos(Yw), A.Z); };
			bool bWorking = false;
			for (const wb::IndustryStatus::PerCargo& PC : Snap.industries[size_t(k)].cargo) { bWorking = bWorking || PC.produced_last_month > 0 || PC.stock > 0; }
			bWorking = (bWorking || Snap.economy_month == 0) && Snap.industries[size_t(k)].state != 2 && Works[k].Fail != 2;   // closed: cold
			const uint64 Key = (uint64(W.Id) << 32) ^ uint64(GetTypeHash(W.Asset));
			const bool bLight = !WorksSmoking.Contains(Key);
			if (bLight) { WorksSmoking.Add(Key); }
			const double T = FPlatformTime::Seconds();
			for (const TPair<FName, FVector>& A : Info->Anchors)
			{
				const FString N = A.Key.ToString();
				if (N == TEXT("flare") && bWorking)
				{
					const float Flick = 0.65f + 0.35f * float(FMath::Sin(T * 13.0 + W.Id) * 0.5 + FMath::Sin(T * 5.3 + W.Id * 2.0) * 0.5);
					Lamps.Add({ Place(A.Value) + FVector(0, 0, 1.2), FLinearColor(1.0f, 0.55f, 0.15f), 45.0f * Flick, 2.6f });
					Lamps.Add({ Place(A.Value) + FVector(0, 0, 2.6), FLinearColor(1.0f, 0.75f, 0.35f), 25.0f * Flick, 1.6f });
					if (bLight && SteamRef) { SteamRef->AddChimney(Place(A.Value) + FVector(0, 0, 3.5) - WbRail::Origin(), 0.5f, 1); }
				}
				else if (N.StartsWith(TEXT("light_")) && bWorking)
				{
					const bool bMetal = N.Contains(TEXT("cast")) || N.Contains(TEXT("tap")) || N.Contains(TEXT("slag"));
					const float Flick = 0.85f + 0.15f * float(FMath::Sin(T * 7.0 + A.Value.X));
					Lamps.Add({ Place(A.Value), bMetal ? FLinearColor(1.0f, 0.45f, 0.08f) : FLinearColor(1.0f, 0.6f, 0.25f), (bMetal ? 30.0f : 12.0f) * Flick, bMetal ? 1.6f : 0.8f });
				}
				else if (N.StartsWith(TEXT("smoke_")) && bLight && SteamRef)
				{
					SteamRef->AddChimney(Place(A.Value) - WbRail::Origin(), 1.2f, 1);
				}
			}
		}
		const wb::IndustryStatus& St = Snap.industries[size_t(k)];
		const double Yaw = FMath::DegreesToRadians(W.Yaw);
		// Failing: notice given (closing) is the closed look; a level falling (dropped or unserved) the struggling one. The art's
		// overlay on top, the smoke damped, and nothing in the yard once it has closed.
		// core 3's look (IndustryStatus::look: 0 running, 1 struggling, 2 closed) once it is there; until then from its state and why
		const auto LookOf = [](const auto& Status) -> uint8
		{
			if constexpr (requires { Status.look; }) { return uint8(Status.look); }
			else { return Status.state >= 1 ? 2 : (Status.why == 3 || Status.why == 4) ? 1 : 0; }
		};
		const uint8 Fail = FMath::Min<uint8>(LookOf(St), 2);
		if (Fail != W.Fail && SteamRef)
		{
			const FVector2D Mid(W.Pos.X - WbRail::Origin().X, W.Pos.Y - WbRail::Origin().Y);
			SteamRef->DampChimneysIn(FBox2D(Mid - FVector2D(W.HalfX, W.HalfY), Mid + FVector2D(W.HalfX, W.HalfY)), Fail == 2 ? 0.0f : Fail == 1 ? 0.45f : 1.0f);
		}
		Works[k].Fail = Fail;
		if (Fail > 0)
		{
			FWbPlaced::FItem O;
			O.Asset = FName(*(W.Asset.ToString() + (Fail == 2 ? TEXT("_closed") : TEXT("_struggling"))));
			O.Pos = W.Pos;
			O.Bearing = 180.0 - W.Yaw;
			Out.Add(O);
		}
		if (Fail == 2) { continue; }
		for (int32 c = 0; c < int32(St.cargo.size()) && c < int32(C.cargo.size()); ++c)
		{
			const wb::IndustryStatus::PerCargo& PC = St.cargo[size_t(c)];
			const FName Load = LoadFor(C.cargo[size_t(c)].id);
			if (Load.IsNone()) { continue; }
			// How full the yard is: what it made and nobody fetched (a well served works keeps a small stock), or what was
			// delivered and waits to be used.
			double Fill = 0.0;
			if (PC.produced_last_month > 0)
			{
				const double Left = 1.0 - 0.75 * FMath::Clamp(double(PC.transported_last_month) / double(PC.produced_last_month), 0.0, 1.0);
				Fill = FMath::Clamp(double(PC.produced_last_month) / 140.0, 0.25, 1.0) * Left;
			}
			Fill = FMath::Max(Fill, FMath::Clamp(double(PC.stock) / 80.0, 0.0, 1.0));
			if (Fill <= 0.0) { continue; }
			const FString Prefix = FString::Printf(TEXT("pile_%s_"), UTF8_TO_TCHAR(C.cargo[size_t(c)].id.c_str()));
			TArray<FVector> Spots;
			for (const TPair<FName, FVector>& A : Info->Anchors) { if (A.Key.ToString().StartsWith(Prefix)) { Spots.Add(A.Value); } }
			Spots.Sort([](const FVector& A, const FVector& B) { return A.Y < B.Y || (A.Y == B.Y && A.X < B.X); });
			const int32 Show = FMath::Clamp(FMath::RoundToInt32(Fill * Spots.Num()), 1, Spots.Num());
			for (int32 i = 0; i < Show; ++i)
			{
				const FVector& A = Spots[i];
				FWbPlaced::FItem It;
				It.Asset = Load;
				It.Pos = W.Pos + FVector(A.X * FMath::Cos(Yaw) - A.Y * FMath::Sin(Yaw), A.X * FMath::Sin(Yaw) + A.Y * FMath::Cos(Yaw), A.Z);
				It.Bearing = 180.0 - W.Yaw;
				Out.Add(It);
			}
		}
	}
	(void)M;
}

void FWbModes::DrawCranes(const TArray<FWbShipView>& InShips, double GameSeconds, double Dt)
{
	// Each dock crane's jib (its rotor part about Z; 0 = over the water) slews between the hold and the quay while a ship
	// lies berthed within reach, and swings back to rest over the quay when none does.
	TMap<FName, TArray<FTransform>> Xf;
	TMap<FName, TArray<float>> Custom;   // water (2026-11-16): the asset masters' per-instance numbers (without them shade 0: a black jib)
	JibAngle.SetNum(Cranes.Num());
	for (int32 i = 0; i < Cranes.Num(); ++i)
	{
		const FCrane& Cr = Cranes[i];
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Cr.Asset);
		if (!Info) { continue; }
		bool bWork = false;
		for (const FWbShipView& S : InShips) { bWork = bWork || (S.bBerthed && FVector2D::DistSquared(S.Pos, FVector2D(Cr.Pos.X, Cr.Pos.Y)) < 40.0 * 40.0); }
		const double Phase = double(uint32(Cr.Pos.X * 7.0 + Cr.Pos.Y * 13.0) % 360);
		const double Cycle = FMath::Sin((GameSeconds / 36.0 + Phase / 360.0) * UE_DOUBLE_TWO_PI);
		const double Want = bWork ? FMath::Clamp(Cycle * 1.6, -1.0, 1.0) * 80.0 : 150.0;   // to and fro over the hold; at rest swung in over the quay
		const double Rate = 14.0 * Dt;                                                     // degrees a second: a slewing crane is slow
		JibAngle[i] = JibAngle[i] + FMath::Clamp(Want - JibAngle[i], -Rate, Rate);
		const FTransform Root(FRotator(0.0, FWbAssets::YawForBearing(Cr.Bearing), 0.0), WbRail::ToUE(Cr.Pos));
		for (const FWbAssetPart& Part : Info->Parts)
		{
			if (Part.Kind != TEXT("rotor") || !WbRail::FindMesh(Part.Mesh)) { continue; }
			// Unreal is the asset's space mirrored in y: a turn of +a about the asset's Z is -a in Unreal
			Xf.FindOrAdd(Part.Mesh).Add(FTransform(FRotator(0.0, -JibAngle[i], 0.0), FWbAssets::AssetToUE(Part.At)) * Root);
			float W[WbWeather::NumFloats];
			WbWeather::Fill(W, FMath::Frac(float(Cr.Pos.X * 0.137 + Cr.Pos.Y * 0.071)), 1.0f, WbWeather::ForPlaced(*Info, Cr.Pos));
			Custom.FindOrAdd(Part.Mesh).Append(W, WbWeather::NumFloats);
		}
	}
	for (TPair<FName, TWeakObjectPtr<UInstancedStaticMeshComponent>>& C : JibComponents) { if (!Xf.Contains(C.Key) && C.Value.IsValid()) { C.Value->ClearInstances(); } }
	for (TPair<FName, TArray<FTransform>>& P : Xf)
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent>& Weak = JibComponents.FindOrAdd(P.Key);
		if (!Weak.IsValid()) { Weak = WbRail::MakeInstances(Owner, P.Key, WbWeather::NumFloats, true); }
		UInstancedStaticMeshComponent* C = Weak.Get();
		if (!C) { continue; }
		if (C->GetInstanceCount() != P.Value.Num())
		{
			C->ClearInstances();
			C->AddInstances(P.Value, false, true);
			const TArray<float>& D = Custom.FindChecked(P.Key);
			for (int32 k = 0; k < P.Value.Num(); ++k) { C->SetCustomData(k, MakeArrayView(&D[k * WbWeather::NumFloats], WbWeather::NumFloats), k + 1 == P.Value.Num()); }
		}
		else { C->BatchUpdateInstancesTransforms(0, P.Value, true, true, false); }
	}
}

void FWbModes::DrawCrew(const TArray<FWbShipView>& InShips, const AWbTerrain* Terrain, const FWbMapData* Map, double GameSeconds, double Dt)
{
	if (HelmKind < 0) { HelmKind = Life.KindOf(TEXT("person_man_a")); HorseKind = Life.KindOf(TEXT("animal_horse_a")); BoyKind = Life.KindOf(TEXT("person_child_a")); }
	if (HelmKind < 0 && HorseKind < 0) { return; }
	const FVector Origin = WbRail::Origin();
	TArray<FTransform> RopeXf;
	const auto Figure = [&](int32 Kind, int32& Slot, FWbLifeAnim& Anim, uint32 Seed, const FVector& At, double BearingDeg, bool bWalk, double Move)
	{
		if (Kind < 0) { return; }
		if (Slot < 0) { Slot = Life.Add(Kind, Seed); }
		const FWbLifeKind& K = Life.Kind(Kind);
		const int32 Clip = K.Resolve(bWalk ? EWbClip::Walk : EWbClip::Idle);
		if (Clip >= 0 && Anim.Clip != Clip) { Anim.Play(Clip, -1.0); }
		const FWbLifeClip* C = K.Clips.IsValidIndex(Anim.Clip) ? &K.Clips[Anim.Clip] : nullptr;
		const double Frames = (bWalk && C && C->StrideM > 0.0f) ? Move / C->StrideM * C->Frames : Dt * K.Fps;
		Anim.Advance(Frames, Dt * K.Fps, Dt);
		const FTransform Xf(FRotator(0.0, FWbAssets::YawForBearing(BearingDeg), 0.0), WbRail::ToUE(At - Origin));
		if (K.bVat) { Life.Set(Kind, Slot, Xf, Anim); } else { Life.SetTransform(Kind, Slot, Xf); }
	};
	for (TPair<uint32, FCrew>& C : Crews) { C.Value.Seen = -1.0; }
	for (const FWbShipView& S : InShips)
	{
		if (!S.bVisible) { continue; }
		const FWbAssetInfo* Info = S.Asset.IsNone() ? nullptr : FWbAssets::Get().Find(S.Asset);
		if (!Info) { continue; }
		FCrew& Cr = Crews.FindOrAdd(S.Id);
		Cr.Seen = GameSeconds;
		const FVector2D D = S.Speed >= 0.0 ? S.Dir : -S.Dir;
		const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(S.Dir.X, S.Dir.Y));
		FWbRailFrame Hull = FWbRailFrame::Facing(FVector(S.Pos.X, S.Pos.Y, S.WaterZ) - Origin, FVector(S.Dir.X, S.Dir.Y, 0.0), FVector::UpVector);
		Ships.BodyOf(S.Id, Hull);   // the hull as drawn (rolling, and riding high when empty)
		// the helmsman at the helm, facing ahead
		if (const FVector* Helm = Info->Anchors.Find(FName(TEXT("helm"))))
		{
			Figure(HelmKind, Cr.Helm, Cr.HelmAnim, S.Id * 31u + 7u, Hull.Point(*Helm) + Origin, Bearing, false, 0.0);
		}
		// the horse on the towpath ahead, the boy beside it, the line from the boat's towing post to its collar
		if (const FVector* Tow = Info->Anchors.Find(FName(TEXT("towline"))); Tow && HorseKind >= 0)
		{
			const FVector Post = Hull.Point(*Tow) + Origin;
			// the towpath's bank: the side the core says, else whichever bank is dry ground (a horse never walks on water)
			// wet: a water tile, or ground the drawn water stands over (by a weir, a lock, a river's rounded bank)
			const double WaterZ = S.WaterZ;
			const auto Wet = [Map, Terrain, WaterZ](const FVector2D& P)
			{
				if (Map && Map->IsWater(FMath::FloorToInt32(P.X / 8.0), FMath::FloorToInt32(P.Y / 8.0))) { return true; }
				if (!Terrain) { return false; }
				float SD = 0.0f, WZ = 0.0f;
				return Terrain->HeightAt(P.X, P.Y) < WaterZ + 0.25 || (Terrain->GetLand().Shore(P.X, P.Y, SD, WZ) && SD < 1.0f && Terrain->HeightAt(P.X, P.Y) < double(WZ) + 0.25);
			};
			FVector2D Side(-D.Y * S.TowSide, D.X * S.TowSide);
			FVector2D H2 = FVector2D(Post.X, Post.Y) + D * 22.0 + Side * 5.0;
			if (Wet(H2)) { Side = -Side; H2 = FVector2D(Post.X, Post.Y) + D * 22.0 + Side * 5.0; }
			if (Wet(H2))
			{
				if (Cr.Horse >= 0) { Life.Hide(HorseKind, Cr.Horse); }
				if (Cr.Boy >= 0) { Life.Hide(BoyKind, Cr.Boy); }
				continue;
			}
			const double HZ = Terrain ? Terrain->HeightAt(H2.X, H2.Y) : S.WaterZ + 1.0;
			const double Move = FMath::Abs(S.Speed) * Dt;
			const bool bWalk = FMath::Abs(S.Speed) > 0.15;
			const double HB = FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y));
			Figure(HorseKind, Cr.Horse, Cr.HorseAnim, S.Id * 17u + 3u, FVector(H2.X, H2.Y, HZ), HB, bWalk, Move);
			const FVector2D B2 = H2 - D * 1.2 + Side * 1.1;
			Figure(BoyKind, Cr.Boy, Cr.BoyAnim, S.Id * 13u + 5u, FVector(B2.X, B2.Y, Terrain ? Terrain->HeightAt(B2.X, B2.Y) : HZ), HB, bWalk, Move);
			// the line: a taut rope, a little sag ignored
			const FVector Collar(H2.X - D.X * 0.6, H2.Y - D.Y * 0.6, HZ + 1.25);
			const FVector A = WbRail::ToUE(Post - Origin), B = WbRail::ToUE(Collar - Origin);
			const FVector Mid = (A + B) * 0.5, Dir = (B - A);
			const double Len = Dir.Size();
			if (Len > 1.0) { RopeXf.Add(FTransform(FRotationMatrix::MakeFromZ(Dir / Len).ToQuat(), Mid, FVector(0.0004, 0.0004, Len / 100.0))); }
		}
	}
	// Mooring lines: a berthed ship made fast from its bow and stern to bollards on the quay (whichever side has land)
	for (const FWbShipView& S : InShips)
	{
		if (!S.bVisible || !S.bBerthed) { continue; }
		const FWbAssetInfo* Info = S.Asset.IsNone() ? nullptr : FWbAssets::Get().Find(S.Asset);
		if (!Info) { continue; }
		FWbRailFrame Hull = FWbRailFrame::Facing(FVector(S.Pos.X, S.Pos.Y, S.WaterZ) - Origin, FVector(S.Dir.X, S.Dir.Y, 0.0), FVector::UpVector);
		Ships.BodyOf(S.Id, Hull);
		double Beam = S.Beam, Free = 1.2;
		if (Info->Sidecar.IsValid()) { Info->Sidecar->TryGetNumberField(TEXT("beam"), Beam); Info->Sidecar->TryGetNumberField(TEXT("freeboard"), Free); }
		const FVector2D Left(-S.Dir.Y, S.Dir.X);
		const auto Dry = [Map](const FVector2D& P) { return !Map || !Map->IsWater(FMath::FloorToInt32(P.X / 8.0), FMath::FloorToInt32(P.Y / 8.0)); };
		const double Side = Dry(S.Pos + Left * (Beam * 0.5 + 3.0)) ? 1.0 : Dry(S.Pos - Left * (Beam * 0.5 + 3.0)) ? -1.0 : 0.0;
		if (Side == 0.0) { continue; }
		for (const TCHAR* End : { TEXT("bow"), TEXT("stern") })
		{
			const FVector* At = Info->Anchors.Find(FName(End));
			if (!At) { continue; }
			const FVector Deck = Hull.Point(FVector(At->X, At->Y * 0.85, FMath::Max(At->Z, Free))) + Origin;
			const double Out = FCString::Strcmp(End, TEXT("bow")) == 0 ? 4.0 : -4.0;   // the lines lead fore and aft along the quay
			const FVector2D B2 = FVector2D(Deck.X, Deck.Y) + Left * Side * (Beam * 0.5 + 2.2) + S.Dir * Out;
			const FVector Bollard(B2.X, B2.Y, (Terrain ? Terrain->HeightAt(B2.X, B2.Y) : S.WaterZ + 2.0) + 0.5);
			const FVector A = WbRail::ToUE(Deck - Origin), B = WbRail::ToUE(Bollard - Origin);
			const FVector Dir = B - A;
			const double Len = Dir.Size();
			if (Len > 50.0 && Len < 2500.0) { RopeXf.Add(FTransform(FRotationMatrix::MakeFromZ(Dir / Len).ToQuat(), (A + B) * 0.5, FVector(0.0005, 0.0005, Len / 100.0))); }
		}
	}
	for (auto It = Crews.CreateIterator(); It; ++It)
	{
		if (It.Value().Seen >= 0.0) { continue; }
		if (It.Value().Helm >= 0) { Life.Hide(HelmKind, It.Value().Helm); }
		if (It.Value().Horse >= 0) { Life.Hide(HorseKind, It.Value().Horse); }
		if (It.Value().Boy >= 0) { Life.Hide(BoyKind, It.Value().Boy); }
		It.RemoveCurrent();
	}
	// the ropes: thin dark cylinders (the engine's 1 m cylinder, scaled)
	if (RopeXf.Num() && !Ropes.IsValid())
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		static UMaterialInterface* Marker = LoadMaterial(TEXT("/Game/Generated/Materials/M_Marker.M_Marker"));
		if (Marker)
		{
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Marker, Owner);
			Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.14f, 0.11f));   // tarred hemp
			C->SetMaterial(0, Mid);
		}
		C->SetupAttachment(Owner->GetRootComponent());
		C->RegisterComponent();
		Ropes = C;
	}
	if (UInstancedStaticMeshComponent* C = Ropes.Get())
	{
		if (C->GetInstanceCount() != RopeXf.Num()) { C->ClearInstances(); if (RopeXf.Num()) { C->AddInstances(RopeXf, false, true); } }
		else if (RopeXf.Num()) { C->BatchUpdateInstancesTransforms(0, RopeXf, true, true, false); }
	}
}

void FWbModes::DrawCrowd(double Dt)
{
	static const TCHAR* People[6] = { TEXT("person_man_a"), TEXT("person_woman_a"), TEXT("person_man_b"), TEXT("person_woman_b"), TEXT("person_man_c"), TEXT("person_woman_c") };
	const FVector Origin = WbRail::Origin();
	for (int32 i = 0; i < CrowdSpots.Num(); ++i)
	{
		if (!Crowd.IsValidIndex(i)) { Crowd.AddDefaulted(); }
		FCrowdFig& F = Crowd[i];
		if (F.Kind < 0) { F.Kind = Life.KindOf(People[(i * 7 + 3) % 6]); }
		if (F.Kind < 0) { continue; }
		if (F.Slot < 0) { F.Slot = Life.Add(F.Kind, uint32(i) * 2654435761u); }
		const FWbLifeKind& K = Life.Kind(F.Kind);
		const int32 Clip = K.Resolve((i % 5) == 2 ? EWbClip::Talk : EWbClip::Idle);
		if (Clip >= 0 && F.Anim.Clip != Clip) { F.Anim.Play(Clip, double(i * 17 % 60)); }
		F.Anim.Advance(Dt * K.Fps, Dt * K.Fps, Dt);
		const FTransform Xf(FRotator(0.0, FWbAssets::YawForBearing(CrowdSpots[i].Bearing), 0.0), WbRail::ToUE(CrowdSpots[i].Pos - Origin));
		if (K.bVat) { Life.Set(F.Kind, F.Slot, Xf, F.Anim); } else { Life.SetTransform(F.Kind, F.Slot, Xf); }
	}
	for (int32 i = CrowdSpots.Num(); i < Crowd.Num(); ++i) { if (Crowd[i].Slot >= 0) { Life.Hide(Crowd[i].Kind, Crowd[i].Slot); } }
	Life.Push(false);
}

void FWbModes::DrawBridges(const TArray<FWbAircraftView>& InAir, double Dt)
{
	const FVector Origin = WbRail::Origin();
	TMap<FName, TArray<FTransform>> Xf;
	TMap<FName, TArray<float>> Custom;   // water (2026-11-16): the masters' per-instance numbers, as the cranes' jibs
	float Plain[WbWeather::NumFloats];
	WbWeather::Fill(Plain, 0.5f, 1.0f, FWbWeatherInstance());
	const auto Num2 = [](const TSharedPtr<FJsonObject>& J, const TCHAR* F, double A, double B, double& OutA, double& OutB)
	{
		OutA = A; OutB = B;
		const TArray<TSharedPtr<FJsonValue>>* V = nullptr;
		if (J.IsValid() && J->TryGetArrayField(F, V) && V->Num() >= 2) { OutA = (*V)[0]->AsNumber(); OutB = (*V)[1]->AsNumber(); }
	};
	// the front doors of the aircraft standing at stands, in Unreal space
	TArray<FVector> Doors;
	for (const FWbAircraftView& A : InAir)
	{
		if (!A.bAtStand) { continue; }
		const FWbAssetInfo* Info = FWbAssets::Get().Find(A.Asset);
		const FVector* Door = Info ? Info->Anchors.Find(FName(TEXT("door_l1"))) : nullptr;
		if (!Door) { continue; }
		const FWbRailFrame Body = FWbRailFrame::Facing(A.Pos - Origin, A.Forward, A.Up);
		Doors.Add(WbRail::ToUE(Body.Point(*Door)));
	}
	for (int32 t = 0; t < Terminals.Num(); ++t)
	{
		const FCrane& T = Terminals[t];
		const FWbAssetInfo* Info = FWbAssets::Get().Find(T.Asset);
		if (!Info) { continue; }
		const FTransform Root(FRotator(0.0, FWbAssets::YawForBearing(T.Bearing), 0.0), WbRail::ToUE(T.Pos));
		int32 b = 0;
		for (const FWbAssetPart& Part : Info->Parts)
		{
			if (Part.Kind != TEXT("jet_bridge")) { continue; }
			const uint64 Key = (uint64(t) << 8) | uint64(b++);
			double Y0, Y1, P0, P1, R0, R1;
			Num2(Part.Json, TEXT("yaw_deg"), -70.0, 70.0, Y0, Y1);
			Num2(Part.Json, TEXT("pitch_deg"), -12.0, 4.0, P0, P1);
			Num2(Part.Json, TEXT("reach_m"), 14.0, 22.0, R0, R1);
			const FVector Pivot = Root.TransformPosition(FWbAssets::AssetToUE(Part.At));
			const FVector Rest = Root.TransformVectorNoScale(FWbAssets::AssetToUE(FVector(0.0, -1.0, 0.0))).GetSafeNormal2D();
			// the nearest door in reach and in the bridge's swing
			FVector Want(0.0, 0.0, 0.0);   // yaw, pitch, slide
			double Best = 1e18;
			for (const FVector& D : Doors)
			{
				const FVector To = D - Pivot;
				const double Dist = To.Size2D() / 100.0;
				if (Dist < R0 * 0.7 || Dist > R1 + 1.0) { continue; }
				const FVector Dir = FVector(To.X, To.Y, 0.0).GetSafeNormal();
				const double Yaw = FMath::Atan2(Rest.X * Dir.Y - Rest.Y * Dir.X, FVector::DotProduct(Rest, Dir));
				if (FMath::RadiansToDegrees(FMath::Abs(Yaw)) > FMath::Max(FMath::Abs(Y0), FMath::Abs(Y1))) { continue; }
				if (Dist < Best)
				{
					Best = Dist;
					const double Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(To.Z / 100.0, Dist)), P0, P1);
					Want = FVector(Yaw, FMath::DegreesToRadians(Pitch), FMath::Clamp(Dist - R0, 0.0, R1 - R0));
				}
			}
			// it drives there slowly (and back to rest when the aircraft has gone)
			FVector& Now = BridgeNow.FindOrAdd(Key, FVector::ZeroVector);
			Now.X += FMath::Clamp(Want.X - Now.X, -0.12 * Dt, 0.12 * Dt);
			Now.Y += FMath::Clamp(Want.Y - Now.Y, -0.05 * Dt, 0.05 * Dt);
			Now.Z += FMath::Clamp(Want.Z - Now.Z, -0.8 * Dt, 0.8 * Dt);
			// yaw about the world's up at the pivot, then tilt about the bridge's own X (a positive tilt raises the far end)
			const FQuat Q = FQuat(FVector::UpVector, Now.X) * Root.GetRotation() * FQuat(FVector(1, 0, 0), -Now.Y);
			const FTransform Bridge(Q, Pivot);
			if (WbRail::FindMesh(Part.Mesh)) { Xf.FindOrAdd(Part.Mesh).Add(Bridge); Custom.FindOrAdd(Part.Mesh).Append(Plain, WbWeather::NumFloats); }
			const TArray<TSharedPtr<FJsonValue>>* Nested = nullptr;
			if (Part.Json.IsValid() && Part.Json->TryGetArrayField(TEXT("parts"), Nested))
			{
				for (const TSharedPtr<FJsonValue>& V : *Nested)
				{
					const TSharedPtr<FJsonObject> J = V->AsObject();
					FString Mesh;
					if (!J.IsValid() || !J->TryGetStringField(TEXT("mesh"), Mesh) || !WbRail::FindMesh(FName(*Mesh))) { continue; }
					FVector At = FVector::ZeroVector;
					const TArray<TSharedPtr<FJsonValue>>* AV = nullptr;
					if (J->TryGetArrayField(TEXT("at"), AV) && AV->Num() >= 3) { At = FVector((*AV)[0]->AsNumber(), (*AV)[1]->AsNumber(), (*AV)[2]->AsNumber()); }
					// the cab telescopes out along the bridge's -Y by the slide
					Xf.FindOrAdd(FName(*Mesh)).Add(FTransform(FWbAssets::AssetToUE(At + FVector(0.0, -Now.Z, 0.0))) * Bridge);
					Custom.FindOrAdd(FName(*Mesh)).Append(Plain, WbWeather::NumFloats);
				}
			}
		}
	}
	for (TPair<FName, TWeakObjectPtr<UInstancedStaticMeshComponent>>& C : BridgeComponents) { if (!Xf.Contains(C.Key) && C.Value.IsValid()) { C.Value->ClearInstances(); } }
	for (TPair<FName, TArray<FTransform>>& P : Xf)
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent>& Weak = BridgeComponents.FindOrAdd(P.Key);
		if (!Weak.IsValid()) { Weak = WbRail::MakeInstances(Owner, P.Key, WbWeather::NumFloats, true); }
		UInstancedStaticMeshComponent* C = Weak.Get();
		if (!C) { continue; }
		if (C->GetInstanceCount() != P.Value.Num())
		{
			C->ClearInstances();
			C->AddInstances(P.Value, false, true);
			const TArray<float>& D = Custom.FindChecked(P.Key);
			for (int32 k = 0; k < P.Value.Num(); ++k) { C->SetCustomData(k, MakeArrayView(&D[k * WbWeather::NumFloats], WbWeather::NumFloats), k + 1 == P.Value.Num()); }
		}
		else { C->BatchUpdateInstancesTransforms(0, P.Value, true, true, false); }
	}
}
