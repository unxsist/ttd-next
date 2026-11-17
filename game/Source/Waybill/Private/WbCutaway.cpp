// see (the cutaway): the streets of a city of flats and towers, seen from the game camera.
//
// A building whose bulk stands between the camera and the street round the pointer (while a tool is in hand), the
// plan in hand, or any building in view (the J key) sinks to its ground floor: a horizontal cut glides down from its
// roof to 3.2 m in under half a second, and rises again once the pointer has moved on. What stays is the ground floor
// with a light wall top along the cut (the footprint reads as the plan of the block) and its dim inside where one can
// see in.
//
// How: the building's instances leave their mesh's component (their slots are moved out of sight, as HideWhere does) for
// a small layer of instanced components, one per mesh, drawn with the *Cut masters (build_materials.py): the same surface,
// two-sided, clipped above per-instance custom float 12 (the cut's world height in cm). Only the few buildings being cut
// pay for a masked material; every other building keeps its opaque one.
//
// Tune keys (and the settings: see.mode is the Interface tab's row, see.all the J key):
//   see.mode 0 round the pointer while a tool is in hand (the default), 1 always round the pointer, 2 never
//   see.all 1 every building in view;  see.focus 1 also round the middle of the screen while zoomed in under see.focus_dist
//   see.keep_m (3.2) the ground floor kept;  see.min_m (15, was 11) a building lower than this is never cut (a town of houses
//   stays whole: they hide little, and cut open they read as ruins)
//   see.radius (0.05 of the camera's distance, see.radius_min 14 to see.radius_max 80 m) round the pointer
//   see.down_s (0.45) and see.up_s (0.7) the cut's glide;  see.hold_s (0.4) how long it stays once not wanted
#include "WbObjects.h"
#include "WbBuild.h"
#include "WbCommon.h"
#include "WbProfile.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbWeather.h"
#include "WbAssets.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInstance.h"
#include "Materials/Material.h"
#include "Misc/ScopeExit.h"

namespace
{
	constexpr int32 CutFloat = WbWeather::NumFloats;          // custom float 12: the cut's world height (cm)
	constexpr int32 CutFloats = WbWeather::NumFloats + 1;
	constexpr float NoCut = 1.0e9f;

	double Smooth(double X) { X = FMath::Clamp(X, 0.0, 1.0); return X * X * (3.0 - 2.0 * X); }

	/** Distance from P to the segment A-B (map XY). */
	double SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.SizeSquared();
		const double T = L2 > 1e-6 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, A + AB * T);
	}
}

/** A place the player needs to see: the ground round it must not be hidden by a building's upper floors. */
struct FWbSeeDisc { FVector P; double R; };

struct FWbCutaway
{
	struct FMember
	{
		FIntPoint Cell; int32 Slot = 0;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Source;
		int32 Index = 0;
		FTransform Xf;
		UStaticMesh* Mesh = nullptr;
		float Data[CutFloats];
	};
	struct FBuilding
	{
		double Amount = 0.0, Target = 1.0;   // 0 whole .. 1 cut to its ground floor
		double LastWanted = 0.0;
		bool bWanted = true;                 // at the last look round
		double BaseZ = 0.0, TopZ = 0.0;      // map metres
		TArray<FMember> Members;
		FTransform Cap;                      // the section's lid: the main mesh's plan (unit cube scaled), at the cut
		double CapArea = -1.0;
	};
	struct FGroup
	{
		double BaseZ = 1e9, TopZ = -1e9;
		FVector2D Min = FVector2D(1e12, 1e12), Max = FVector2D(-1e12, -1e12);
		bool bBuilding = false;
	};

	TMap<uint32, FBuilding> Cut;
	TMap<FName, int8> Kinds;                     // owner asset -> 1 a building that may be cut, 0 not
	TMap<UStaticMesh*, TWeakObjectPtr<UInstancedStaticMeshComponent>> Layers;
	TSet<UStaticMesh*> DirtyLayers;
	UMaterialInterface* Masters[4] = {};         // M_AssetCut, M_GlassCut, M_EmitCut, M_FoliageCut
	TWeakObjectPtr<UInstancedStaticMeshComponent> Caps;
	bool bCapsDirty = false;
	bool bLooked = false, bReady = false;
	double Clock = 0.0, LastScan = -1.0;
	FVector LastCam = FVector::ZeroVector, LastPointer = FVector::ZeroVector;
	uint32 LastSig = 0;
	TArray<FIntPoint> PlanTiles;

	bool IsBuildingKind(FName Owner)
	{
		if (const int8* K = Kinds.Find(Owner)) { return *K != 0; }
		const FWbAssetInfo* Info = FWbAssets::Get().Find(Owner);
		bool bOk = Info && Info->FootprintTiles.X > 0 && Info->Category == TEXT("building");
		if (bOk)
		{
			// The player's own works and the things a town does not live in stay whole: stations, stops, depots, bridges,
			// locks, quays, industries (a works the player serves must be seen whole).
			static const TCHAR* Not[] = { TEXT("station_"), TEXT("platform_"), TEXT("stop_"), TEXT("depot_"), TEXT("lock_"), TEXT("bridge_"),
				TEXT("canal_"), TEXT("crane_"), TEXT("wind_"), TEXT("windmill_"), TEXT("weir_"), TEXT("viaduct_"), TEXT("quay_"), TEXT("container_"),
				TEXT("signal_"), TEXT("tunnel_"), TEXT("retaining_"), TEXT("guideway_"), TEXT("footbridge_"), TEXT("goods_"), TEXT("water_"),
				TEXT("prop_"), TEXT("park_"), TEXT("cemetery_"), TEXT("ground_"), TEXT("carpark_"), TEXT("space_"), TEXT("boatyard_"), TEXT("industry_") };
			const FString Id = Owner.ToString();
			for (const TCHAR* N : Not) { if (Id.StartsWith(N)) { bOk = false; break; } }
		}
		Kinds.Add(Owner, bOk ? 1 : 0);
		return bOk;
	}
};

void AWbObjects::Measure(FPlaced& Ref, const UStaticMesh* Mesh, const FTransform& Xf)
{
	Ref.Z = float(Xf.GetLocation().Z / Wb::CmPerM);
	Ref.Top = Ref.Z;
	Ref.Radius = 0.0f;
	if (!Mesh) { return; }
	const FBox Box = Mesh->GetBoundingBox().TransformBy(Xf);
	if (!Box.IsValid) { return; }
	Ref.Top = float(Box.Max.Z / Wb::CmPerM);
	const FVector Ext = Box.GetExtent() / Wb::CmPerM;
	Ref.Radius = float(FMath::Sqrt(Ext.X * Ext.X + Ext.Y * Ext.Y));
}

int32 AWbObjects::CutawayCount() const
{
	return Cutaway.IsValid() ? Cutaway->Cut.Num() : 0;
}

void AWbObjects::UpdateCutaway(float DeltaTime)
{
	WB_SCOPE(Cutaway);
	if (!Cutaway.IsValid()) { Cutaway = MakeShared<FWbCutaway>(); }
	FWbCutaway& S = *Cutaway;
	const FWbTune& T = FWbTune::Get();
	const double Dt = FMath::Clamp(double(DeltaTime), 0.0, 0.25);
	S.Clock += Dt;
	if (!S.bLooked)
	{
		S.bLooked = true;
		static const TCHAR* Names[4] = { TEXT("M_AssetCut"), TEXT("M_GlassCut"), TEXT("M_EmitCut"), TEXT("M_FoliageCut") };
		S.bReady = true;
		for (int32 i = 0; i < 4; ++i)
		{
			S.Masters[i] = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Generated/Materials/%s.%s"), Names[i], Names[i]));
			if (S.Masters[i]) { CutMaterials.Add(S.Masters[i]); }
			S.bReady &= S.Masters[i] != nullptr;
		}
		if (!S.bReady) { UE_LOG(LogWb, Display, TEXT("LogWb: see: the cutaway's masters are not built (Tools/Editor/see_materials.py): buildings are never cut away")); }
	}
	if (!S.bReady) { return; }

	// The towns' components are big: an instance moved in or out of them is sent to the renderer as that instance alone,
	// once a frame per component (they are plain instanced components since this: AWbObjects::Build, objects.hism).
	TSet<UInstancedStaticMeshComponent*> Touched;
	ON_SCOPE_EXIT { for (UInstancedStaticMeshComponent* C : Touched) { if (C) { C->MarkRenderInstancesDirty(); } } };

	// ---- what the player needs to see -----------------------------------------------------------------------------
	const int32 Mode = FMath::RoundToInt32(T.F(TEXT("see.mode"), 0.0f));
	const bool bAll = T.F(TEXT("see.all"), 0.0f) > 0.5f;
	const bool bFocus = T.F(TEXT("see.focus"), 0.0f) > 0.5f;
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
	const AWbBuild* Build = AWbBuild::Get(this);
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	TArray<FWbSeeDisc> Discs;
	bool bView = false;
	FBox2D ViewBox(ForceInit);
	FVector CamM = FVector::ZeroVector;
	if (Cam && (Mode != 2 || bAll))
	{
		CamM = Wb::ToMap(Cam->GetCameraLocation());
		const FVector Fwd = Wb::ToMap(Cam->GetCameraLocation() + Cam->GetCameraRotation().Vector() * 100.0) - CamM;
		const auto Ground = [&](const FVector& O, const FVector& D, FVector& Out) -> bool
		{
			// The ray to the land: two steps onto the height where it lands.
			double Z = Terrain ? Terrain->HeightAt(O.X, O.Y) : 0.0;
			for (int32 k = 0; k < 3; ++k)
			{
				if (D.Z > -1e-3) { return false; }
				const double Tt = (Z - O.Z) / D.Z;
				Out = O + D * Tt;
				Z = Terrain ? Terrain->HeightAt(Out.X, Out.Y) : 0.0;
			}
			Out.Z = Z;
			return true;
		};
		FVector Mid;
		const bool bMid = Ground(CamM, Fwd.GetSafeNormal(), Mid);
		const double Dist = bMid ? FVector::Dist(CamM, Mid) : 900.0;
		const auto Radius = [&](double D) { return FMath::Clamp(D * T.F(TEXT("see.radius"), 0.05f), double(T.F(TEXT("see.radius_min"), 14.0f)), double(T.F(TEXT("see.radius_max"), 80.0f))); };
		const bool bTool = Build && Build->GetTool() != EWbBuildTool::None;
		if (Build && (Mode == 1 || (Mode == 0 && bTool)) && Build->GetState().bPointerOnLand)
		{
			const FVector P = Build->GetState().PointerMap;
			Discs.Add({ P, Radius(FVector::Dist(CamM, P)) });
		}
		if (Build && bTool && Mode != 2)
		{
			// The plan in hand: its whole route (thinned to one tile in four on a long one).
			Build->GetPlanTiles(S.PlanTiles);
			const int32 Step = FMath::Max(1, S.PlanTiles.Num() / 120);
			for (int32 i = 0; i < S.PlanTiles.Num(); i += Step)
			{
				const double X = S.PlanTiles[i].X * 8.0 + 4.0, Y = S.PlanTiles[i].Y * 8.0 + 4.0;
				Discs.Add({ FVector(X, Y, Terrain ? Terrain->HeightAt(X, Y) : 0.0), 6.0 + 4.0 * Step });
			}
		}
		if (bFocus && bMid && Dist < T.F(TEXT("see.focus_dist"), 400.0f)) { Discs.Add({ Mid, Radius(Dist) }); }
		if (bAll && PC && GEngine && GEngine->GameViewport)
		{
			// Every building in view: the land the screen's corners look at (the far ones capped).
			FVector2D Size;
			GEngine->GameViewport->GetViewportSize(Size);
			const double Reach = T.F(TEXT("see.all_reach_m"), 1200.0f);
			for (int32 k = 0; k < 4; ++k)
			{
				FVector O, D, Hit;
				if (!PC->DeprojectScreenPositionToWorld((k & 1) ? Size.X : 0.0, (k & 2) ? Size.Y : 0.0, O, D)) { continue; }
				const FVector OM = Wb::ToMap(O), DM = (Wb::ToMap(O + D * 100.0) - OM).GetSafeNormal();
				if (!Ground(OM, DM, Hit) || FVector::Dist2D(Hit, CamM) > Reach) { Hit = OM + FVector(DM.X, DM.Y, 0.0).GetSafeNormal() * Reach; }
				ViewBox += FVector2D(Hit.X, Hit.Y);
			}
			if (bMid) { ViewBox += FVector2D(Mid.X, Mid.Y); }
			// Zoomed in, the near towers' bases are below the screen's edge: the land a tall tower's bulk reaches over from
			// there counts too (towards the camera only: the rest of the box is the screen's).
			if (bMid)
			{
				const FVector2D Back = FVector2D(CamM.X - Mid.X, CamM.Y - Mid.Y).GetSafeNormal();
				for (int32 k = 0; k < 4; ++k)
				{
					const FVector2D Corner((k & 1) ? ViewBox.Max.X : ViewBox.Min.X, (k & 2) ? ViewBox.Max.Y : ViewBox.Min.Y);
					ViewBox += Corner + Back * T.F(TEXT("see.all_back_m"), 110.0f);
				}
			}
			bView = ViewBox.bIsValid;
		}
	}

	// ---- which buildings stand in the way (not every frame: when the view or the pointer moved, at most ten a second)
	const double KeepM = T.F(TEXT("see.keep_m"), 3.2f);
	// popin (night 5): 15 m (it was 11): houses, terraces and three-storey flats with their chimneys stay whole; the cut is
	// for blocks and towers that hide a street.
	const double MinM = T.F(TEXT("see.min_m"), 15.0f);
	const double Hold = T.F(TEXT("see.hold_s"), 0.4f);
	const FVector PointerNow = Discs.Num() > 0 ? Discs[0].P : FVector::ZeroVector;
	const uint32 Sig = HashCombineFast(GetTypeHash(Discs.Num()), HashCombineFast(GetTypeHash(bView), GetTypeHash(S.PlanTiles.Num())));
	const bool bMoved = FVector::Dist(CamM, S.LastCam) > 0.5 || FVector::Dist(PointerNow, S.LastPointer) > 1.0 || Sig != S.LastSig;
	// (every building in view looks round a far bigger area: a fifth of a second is soon enough there)
	const bool bScan = (Discs.Num() > 0 || bView) && (S.Clock - S.LastScan > (bMoved ? (bView ? 0.2 : 0.1) : 0.5));
	if (bScan)
	{
		S.LastScan = S.Clock;
		S.LastCam = CamM; S.LastPointer = PointerNow; S.LastSig = Sig;
		FBox2D Area(ForceInit);
		const double Shadow = 140.0;   // the furthest a tall tower's upper floors reach over the land from the game camera
		for (const FWbSeeDisc& D : Discs) { Area += FVector2D(D.P.X - D.R - Shadow, D.P.Y - D.R - Shadow); Area += FVector2D(D.P.X + D.R + Shadow, D.P.Y + D.R + Shadow); }
		if (bView) { Area += ViewBox.Min - FVector2D(16.0); Area += ViewBox.Max + FVector2D(16.0); }
		TMap<uint32, FWbCutaway::FGroup> Groups;
		const int32 CX0 = FMath::FloorToInt32(Area.Min.X / 32.0), CX1 = FMath::FloorToInt32(Area.Max.X / 32.0);
		const int32 CY0 = FMath::FloorToInt32(Area.Min.Y / 32.0), CY1 = FMath::FloorToInt32(Area.Max.Y / 32.0);
		for (int32 CY = CY0; CY <= CY1; ++CY)
		{
			for (int32 CX = CX0; CX <= CX1; ++CX)
			{
				const TArray<FPlaced>* Cell = PlacedByCell.Find(FIntPoint(CX, CY));
				if (!Cell) { continue; }
				for (const FPlaced& Ref : *Cell)
				{
					if (Ref.SimId == 0 || Ref.bHidden) { continue; }
					const bool bKind = S.IsBuildingKind(Ref.Owner);
					FWbCutaway::FGroup* G = Groups.Find(Ref.SimId);
					if (!G)
					{
						if (!bKind) { continue; }   // a tree or a hedge (its building, if any, comes first in its cell or adds it below)
						G = &Groups.Add(Ref.SimId);
					}
					// popin (night 5): the height is the building's own, not its
					// garden trees' (a cottage under a 15 m lime counted as a tall building and was cut while the pointer passed)
					if (bKind || T.F(TEXT("see.tree_height"), 0.0f) > 0.5f) { G->TopZ = FMath::Max(G->TopZ, double(Ref.Top)); }
					if (bKind)
					{
						G->bBuilding = true;
						G->BaseZ = FMath::Min(G->BaseZ, double(Ref.Z));
						G->Min = FVector2D(FMath::Min(G->Min.X, Ref.Pos.X - Ref.Radius), FMath::Min(G->Min.Y, Ref.Pos.Y - Ref.Radius));
						G->Max = FVector2D(FMath::Max(G->Max.X, Ref.Pos.X + Ref.Radius), FMath::Max(G->Max.Y, Ref.Pos.Y + Ref.Radius));
					}
				}
			}
		}
		const int32 MaxCut = FMath::RoundToInt32(T.F(TEXT("see.max"), 500.0f));
		TArray<TPair<double, uint32>> Wanted;
		for (const TPair<uint32, FWbCutaway::FGroup>& GP : Groups)
		{
			const FWbCutaway::FGroup& G = GP.Value;
			if (!G.bBuilding || G.TopZ - G.BaseZ < MinM) { continue; }
			const FVector2D C = (G.Min + G.Max) * 0.5;
			const double R = (G.Max - G.Min).Size() * 0.5;
			const bool bWas = S.Cut.Contains(GP.Key);
			double Best = 1e12;
			bool bWant = bView && ViewBox.IsInside(C);
			if (bWant) { Best = FVector2D::Distance(C, FVector2D(CamM.X, CamM.Y)); }
			for (const FWbSeeDisc& D : Discs)
			{
				// The land a building's upper floors hide from the camera: its footprint thrown away from the camera, from
				// the height of the cut (keep) to its top, onto the land round the place.
				const double KeepZ = G.BaseZ + KeepM;
				const auto Throw = [&](double H) -> FVector2D
				{
					const double Over = FMath::Max(CamM.Z - H, 1.0);
					const double K = (CamM.Z - D.P.Z) / Over;
					return FVector2D(CamM.X + (C.X - CamM.X) * K, CamM.Y + (C.Y - CamM.Y) * K);
				};
				const double Reach = D.R * (bWas ? 1.35 : 1.0) + (bWas ? 3.0 : 0.0) + R;
				const double Gap = SegDist(FVector2D(D.P.X, D.P.Y), Throw(KeepZ), Throw(G.TopZ));
				if (Gap < Reach) { bWant = true; Best = FMath::Min(Best, Gap); }
			}
			if (bWant) { Wanted.Add({ Best, GP.Key }); }
		}
		Wanted.Sort([](const TPair<double, uint32>& A, const TPair<double, uint32>& B) { return A.Key < B.Key; });
		if (Wanted.Num() > MaxCut) { Wanted.SetNum(MaxCut); }
		TSet<uint32> New;
		for (TPair<uint32, FWbCutaway::FBuilding>& P : S.Cut) { P.Value.bWanted = false; }
		for (const TPair<double, uint32>& W : Wanted)
		{
			if (FWbCutaway::FBuilding* B = S.Cut.Find(W.Value)) { B->LastWanted = S.Clock; B->Target = 1.0; B->bWanted = true; continue; }
			New.Add(W.Value);
		}
		// The new ones: every instance of the building (its foundation, its parts, the plants on its terraces) that reaches
		// above the ground floor moves to the layer.
		if (New.Num() > 0)
		{
			for (int32 CY = CY0; CY <= CY1; ++CY)
			{
				for (int32 CX = CX0; CX <= CX1; ++CX)
				{
					TArray<FPlaced>* Cell = PlacedByCell.Find(FIntPoint(CX, CY));
					if (!Cell) { continue; }
					for (int32 Slot = 0; Slot < Cell->Num(); ++Slot)
					{
						FPlaced& Ref = (*Cell)[Slot];
						if (Ref.SimId == 0 || Ref.bHidden || Ref.bCut || !New.Contains(Ref.SimId) || !Ref.Component.IsValid()) { continue; }
						const FWbCutaway::FGroup& G = Groups[Ref.SimId];
						if (Ref.Top < G.BaseZ + KeepM + 0.2) { continue; }
						UInstancedStaticMeshComponent* Src = Ref.Component.Get();
						FWbCutaway::FBuilding& B = S.Cut.FindOrAdd(Ref.SimId);
						if (B.Members.Num() == 0) { B.Amount = 0.0; B.Target = 1.0; B.LastWanted = S.Clock; B.BaseZ = G.BaseZ; B.TopZ = G.TopZ; }
						FWbCutaway::FMember M;
						M.Cell = FIntPoint(CX, CY); M.Slot = Slot; M.Source = Src; M.Index = Ref.Index; M.Mesh = Src->GetStaticMesh();
						if (!M.Mesh || !Src->GetInstanceTransform(Ref.Index, M.Xf, true)) { continue; }
						float Def[WbWeather::NumFloats];
						WbWeather::Fill(Def, 0.5f, 1.0f, FWbWeatherInstance());
						const int32 N = Src->NumCustomDataFloats;
						for (int32 k = 0; k < WbWeather::NumFloats; ++k)
						{
							const int32 At = Ref.Index * N + k;
							M.Data[k] = k < N && Src->PerInstanceSMCustomData.IsValidIndex(At) ? Src->PerInstanceSMCustomData[At] : Def[k];
						}
						M.Data[CutFloat] = NoCut;
						static const FTransform Away(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));
						Src->UpdateInstanceTransform(Ref.Index, Away, true, false, true);
						Touched.Add(Src);
						Ref.bCut = true;
						S.DirtyLayers.Add(M.Mesh);
						// The lid: the plan of the biggest piece (the building itself), drawn in from its eaves.
						const FBox Local = M.Mesh->GetBoundingBox();
						const FVector Sz = Local.GetSize();
						const double PlanArea = Sz.X * Sz.Y;
						if (PlanArea > B.CapArea && Sz.X > 150.0 && Sz.Y > 150.0)
						{
							B.CapArea = PlanArea;
							const double In = T.F(TEXT("see.cap_inset_m"), 0.35f) * 200.0;
							const FTransform Lid(FQuat::Identity, FVector(Local.GetCenter().X, Local.GetCenter().Y, 0.0), FVector(FMath::Max(Sz.X - In, 50.0) / 100.0, FMath::Max(Sz.Y - In, 50.0) / 100.0, 0.12));
							B.Cap = Lid * M.Xf;
						}
						B.Members.Add(M);
					}
				}
			}
		}
	}

	// ---- the glide, and the buildings that come back ----------------------------------------------------------------
	const double Down = FMath::Max(double(T.F(TEXT("see.down_s"), 0.45f)), 0.01), Up = FMath::Max(double(T.F(TEXT("see.up_s"), 0.7f)), 0.01);
	const bool bAnyWanted = Discs.Num() > 0 || bView;
	for (auto It = S.Cut.CreateIterator(); It; ++It)
	{
		FWbCutaway::FBuilding& B = It.Value();
		if (bAnyWanted && B.bWanted) { B.LastWanted = S.Clock; B.Target = 1.0; }   // between two looks round
		if (!bAnyWanted || S.Clock - B.LastWanted > Hold) { B.Target = 0.0; }
		// Taken down by the town meanwhile: it goes with the layer, nothing to give back.
		bool bGone = B.Members.Num() == 0;
		for (const FWbCutaway::FMember& M : B.Members)
		{
			const TArray<FPlaced>* Cell = PlacedByCell.Find(M.Cell);
			if (!Cell || !Cell->IsValidIndex(M.Slot) || (*Cell)[M.Slot].bHidden) { bGone = true; break; }
		}
		const double Was = B.Amount;
		B.Amount = B.Target > B.Amount ? FMath::Min(B.Target, B.Amount + Dt / Down) : FMath::Max(B.Target, B.Amount - Dt / Up);
		if (bGone || (B.Amount <= 0.0 && B.Target <= 0.0))
		{
			for (const FWbCutaway::FMember& M : B.Members)
			{
				S.DirtyLayers.Add(M.Mesh);
				TArray<FPlaced>* Cell = PlacedByCell.Find(M.Cell);
				FPlaced* Ref = Cell && Cell->IsValidIndex(M.Slot) ? &(*Cell)[M.Slot] : nullptr;
				if (Ref) { Ref->bCut = false; }
				if (Ref && !Ref->bHidden && M.Source.IsValid()) { M.Source->UpdateInstanceTransform(M.Index, M.Xf, true, false, true); Touched.Add(M.Source.Get()); }
			}
			S.bCapsDirty = true;
			It.RemoveCurrent();
			continue;
		}
		if (B.Amount != Was || (B.Members.Num() > 0 && B.Members[0].Data[CutFloat] >= NoCut))
		{
			const double KeepZ = B.BaseZ + KeepM;
			const double CutZ = FMath::Lerp(B.TopZ + 0.5, KeepZ, Smooth(B.Amount));
			for (FWbCutaway::FMember& M : B.Members) { M.Data[CutFloat] = float(CutZ * Wb::CmPerM); S.DirtyLayers.Add(M.Mesh); }
			S.bCapsDirty = true;
		}
	}

	// ---- the lids: a cut building is closed at the cut, so it reads as a solid ground floor, not an opened shell. A lid
	// grows out from the middle over the last part of the glide (above the eaves it would hang in the air).
	if (S.bCapsDirty)
	{
		S.bCapsDirty = false;
		UInstancedStaticMeshComponent* C = S.Caps.Get();
		if (!C)
		{
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Marker.M_Marker"));
			if (Cube && Plain)
			{
				C = NewObject<UInstancedStaticMeshComponent>(this);
				C->SetMobility(EComponentMobility::Movable);
				C->SetStaticMesh(Cube);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetGenerateOverlapEvents(false);
				C->SetCanEverAffectNavigation(false);
				C->SetCastShadow(true);
				C->bAffectDistanceFieldLighting = false;
				C->SetNumCustomDataFloats(1);
				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Plain, this);
				// M_Marker is (0.80, 0.74, 0.62) x Color at custom float 0 = 0: a weathered concrete grey.
				const float G = T.F(TEXT("see.cap_grey"), 0.15f);
				Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(G / 0.80f, G * 1.01f / 0.74f, G * 1.0f / 0.62f));
				C->SetMaterial(0, Mid);
				CutMaterials.Add(Mid);
				C->SetupAttachment(GetRootComponent());
				C->RegisterComponent();
				CutComponents.Add(C);
				S.Caps = C;
			}
		}
		if (C)
		{
			TArray<FTransform> Lids;
			for (const TPair<uint32, FWbCutaway::FBuilding>& P : S.Cut)
			{
				const FWbCutaway::FBuilding& B = P.Value;
				const double Grow = Smooth((B.Amount - 0.55) / 0.45);
				if (B.CapArea <= 0.0 || Grow < 0.02 || B.Members.Num() == 0) { continue; }
				FTransform Lid = B.Cap;
				const double CutCm = B.Members[0].Data[CutFloat];
				const FVector Sc = Lid.GetScale3D();
				Lid.SetScale3D(FVector(Sc.X * Grow, Sc.Y * Grow, Sc.Z));
				const FVector At = Lid.GetLocation();
				Lid.SetLocation(FVector(At.X, At.Y, CutCm - 3.0 - Sc.Z * 50.0));
				Lids.Add(Lid);
			}
			const int32 Have = C->GetInstanceCount(), N = Lids.Num();
			if (Have > N)
			{
				TArray<int32> Drop;
				for (int32 i = Have - 1; i >= N; --i) { Drop.Add(i); }
				C->RemoveInstances(Drop, true);
			}
			if (FMath::Min(Have, N) > 0) { C->BatchUpdateInstancesTransforms(0, TArray<FTransform>(Lids.GetData(), FMath::Min(Have, N)), true, true, true); }
			if (Have < N)
			{
				C->AddInstances(TArray<FTransform>(Lids.GetData() + Have, N - Have), false, true);
				for (int32 i = Have; i < N; ++i) { const float Zero = 0.0f; C->SetCustomData(i, MakeArrayView(&Zero, 1), i + 1 == N); }
			}
		}
	}

	// ---- the layer: one instanced component per mesh, the cut masters in its slots ------------------------------------
	if (S.DirtyLayers.Num() == 0) { return; }
	TMap<UStaticMesh*, TArray<const FWbCutaway::FMember*>> ByMesh;
	for (UStaticMesh* Mesh : S.DirtyLayers) { ByMesh.Add(Mesh); }
	for (const TPair<uint32, FWbCutaway::FBuilding>& P : S.Cut)
	{
		for (const FWbCutaway::FMember& M : P.Value.Members) { if (TArray<const FWbCutaway::FMember*>* L = ByMesh.Find(M.Mesh)) { L->Add(&M); } }
	}
	S.DirtyLayers.Reset();
	for (TPair<UStaticMesh*, TArray<const FWbCutaway::FMember*>>& P : ByMesh)
	{
		UStaticMesh* Mesh = P.Key;
		const TArray<const FWbCutaway::FMember*>& List = P.Value;
		TWeakObjectPtr<UInstancedStaticMeshComponent>& Weak = S.Layers.FindOrAdd(Mesh);
		UInstancedStaticMeshComponent* C = Weak.Get();
		if (!C && List.Num() == 0) { continue; }
		if (!C)
		{
			C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetGenerateOverlapEvents(false);
			C->SetCanEverAffectNavigation(false);
			C->SetCastShadow(true);
			C->bAffectDistanceFieldLighting = false;   // the light finds the street as the eye does
			C->SetNumCustomDataFloats(CutFloats);
			C->SetupAttachment(GetRootComponent());
			C->RegisterComponent();
			for (int32 m = 0; m < Mesh->GetStaticMaterials().Num(); ++m)
			{
				UMaterialInterface* Given = Mesh->GetMaterial(m);
				const UMaterial* Base = Given ? Given->GetBaseMaterial() : nullptr;
				const FString Name = Base ? Base->GetName() : FString();
				const int32 Which = Name == TEXT("M_Asset") || Name == TEXT("M_AssetNoSnow") ? 0 : Name == TEXT("M_Glass") ? 1 : Name == TEXT("M_Emit") ? 2 : Name == TEXT("M_Foliage") ? 3 : -1;
				if (Which < 0)
				{
					UE_LOG(LogWb, Display, TEXT("LogWb: see: %s slot %d is drawn with %s, which has no cut master: it stays whole"), *Mesh->GetName(), m, *Name);
					continue;
				}
				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(S.Masters[Which], this);
				if (UMaterialInstance* Mi = Cast<UMaterialInstance>(Given)) { Mid->CopyParameterOverrides(Mi); }
				float Snow = 1.0f;
				if (Which == 0 && Given->GetScalarParameterValue(FMaterialParameterInfo(FName(TEXT("SnowScale"))), Snow)) { Mid->SetScalarParameterValue(TEXT("SnowScale"), Snow); }
				const FLinearColor Inside(T.F(TEXT("see.inside"), 0.16f), T.F(TEXT("see.inside"), 0.16f) * 0.96f, T.F(TEXT("see.inside"), 0.16f) * 0.9f);
				Mid->SetVectorParameterValue(TEXT("CutInside"), Inside);
				C->SetMaterial(m, Mid);
				CutMaterials.Add(Mid);
			}
			CutComponents.Add(C);
			Weak = C;
		}
		const int32 N = List.Num();
		const int32 Have = C->GetInstanceCount();
		TArray<FTransform> Xf;
		Xf.Reserve(N);
		for (const FWbCutaway::FMember* M : List) { Xf.Add(M->Xf); }
		// Incremental: the renderer is sent the instances that changed, never the component anew (that cost the render thread
		// 9 ms a frame while a view full of cut buildings panned).
		if (Have > N)
		{
			TArray<int32> Drop;
			for (int32 i = Have - 1; i >= N; --i) { Drop.Add(i); }
			C->RemoveInstances(Drop, true);
		}
		if (FMath::Min(Have, N) > 0) { C->BatchUpdateInstancesTransforms(0, TArray<FTransform>(Xf.GetData(), FMath::Min(Have, N)), true, false, true); }
		if (Have < N) { C->AddInstances(TArray<FTransform>(Xf.GetData() + Have, N - Have), false, true); }
		for (int32 i = 0; i < N; ++i) { C->SetCustomData(i, MakeArrayView(List[i]->Data, CutFloats), i + 1 == N); }
	}
}
