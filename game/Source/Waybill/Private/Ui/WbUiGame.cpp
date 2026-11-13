// The interface's reading of the game: the camera of the frame being drawn, what the pointer is over,
// the map's places (the town, the stations), the trains, the mini-map picture, and the model the windows
// read. Everything shown here is the simulation's; what it cannot answer is left out or shown as a dash
// (the prototype's sample state is only the showcase, UWbUiSubsystem::Mode 1).
#include "Ui/WbUiSubsystem.h"
#include "Ui/WbUi.h"
#include "Ui/WbUiWorldState.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbRailWorld.h"
#include "WbUiSimHost.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "SceneView.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

#include <string>

namespace
{
	const TCHAR* Seasons[4] = { TEXT("spring"), TEXT("summer"), TEXT("autumn"), TEXT("winter") };
	const TCHAR* SeasonNames[4] = { TEXT("Spring"), TEXT("Summer"), TEXT("Autumn"), TEXT("Winter") };

	FString Str(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
	uint32 ThingId(const TCHAR* Kind, uint32 N) { return HashCombine(GetTypeHash(FStringView(Kind)), N) | 1u; }

	/** A ray against an oriented box: the distance along the ray to the first hit, or a negative number. */
	double RayBox(const FVector& O, const FVector& Dir, const FWbUiPickBox& B, double Grow)
	{
		const FVector Rel = O - B.C;
		const double Ro[3] = { Rel | B.Ax, Rel | B.Ay, Rel | B.Az }, Rd[3] = { Dir | B.Ax, Dir | B.Ay, Dir | B.Az };
		const double Half[3] = { B.Half.X + Grow, B.Half.Y + Grow, B.Half.Z + Grow };
		double T0 = 0.0, T1 = 1.0e12;
		for (int32 i = 0; i < 3; ++i)
		{
			if (FMath::Abs(Rd[i]) < 1.0e-9)
			{
				if (FMath::Abs(Ro[i]) > Half[i]) { return -1.0; }
				continue;
			}
			double A = (-Half[i] - Ro[i]) / Rd[i], C = (Half[i] - Ro[i]) / Rd[i];
			if (A > C) { Swap(A, C); }
			T0 = FMath::Max(T0, A); T1 = FMath::Min(T1, C);
			if (T0 > T1) { return -1.0; }
		}
		return T0;
	}

	bool SegmentHitsBox(const FVector& A, const FVector& B, const FWbUiOccluder& Box)
	{
		const FVector D = B - A;
		double T0 = 0.0, T1 = 1.0;
		for (int32 i = 0; i < 3; ++i)
		{
			const double O = A[i], Dd = D[i], Lo = Box.Min[i], Hi = Box.Max[i];
			if (FMath::Abs(Dd) < 1.0e-9)
			{
				if (O < Lo || O > Hi) { return false; }
				continue;
			}
			double X = (Lo - O) / Dd, Y = (Hi - O) / Dd;
			if (X > Y) { Swap(X, Y); }
			T0 = FMath::Max(T0, X); T1 = FMath::Min(T1, Y);
			if (T0 > T1) { return false; }
		}
		return true;
	}

	double Ground(double X, double Y) { return AWbCameraPawn::GroundHeight ? AWbCameraPawn::GroundHeight(X, Y) : 0.0; }

	/**
	 * How high on a building its label is anchored, as a share of the registry's height. That height is a
	 * rough one that reaches the chimney tops (station building: 12 m, its ridge is at 8). An anchor above
	 * the roof floats: seen from the tilted camera its foot lands on whatever stands behind. An anchor
	 * inside the roof always projects onto the building itself, from every side and at every zoom.
	 */
	constexpr double RoofShare = 0.62;

	struct FKindName { const TCHAR* Prefix; const TCHAR* One; const TCHAR* Many; };
	/** The buildings that make the village (content/objects.wbreg, "village"); farms and railway buildings are not the town. */
	const FKindName VillageKinds[] = {
		{ TEXT("house_"), TEXT("House"), TEXT("Houses") }, { TEXT("shop_"), TEXT("Shop"), TEXT("Shops") }, { TEXT("inn_"), TEXT("Inn"), TEXT("Inns") },
		{ TEXT("school_"), TEXT("School"), TEXT("Schools") }, { TEXT("smithy_"), TEXT("Smithy"), TEXT("Smithies") }, { TEXT("church_"), TEXT("Church"), TEXT("Churches") } };

	/** Colours of the mini-map by ground kind (wb::Ground): the land as a map shows it, quiet enough to sit in a corner. */
	const uint8 GroundRgb[16][3] = {
		{ 78, 96, 70 }, { 86, 102, 70 }, { 82, 100, 76 }, { 132, 122, 82 }, { 144, 134, 74 }, { 76, 96, 72 }, { 102, 86, 72 }, { 50, 70, 56 },
		{ 98, 98, 96 }, { 134, 126, 104 }, { 54, 86, 108 }, { 112, 108, 102 }, { 114, 102, 86 }, { 120, 116, 110 }, { 112, 110, 104 }, { 84, 104, 76 } };
}

// ------------------------------------------------------------------------------------------------ the camera of this frame

void FWbUiViewExt::SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView)
{
	// Only the player's view of the game viewport: not the live views' scene captures.
	if (InView.bIsSceneCapture || InView.bIsReflectionCapture || InView.bIsPlanarReflection) { return; }
	if (!GEngine || !GEngine->GameViewport || InViewFamily.RenderTarget != static_cast<const FRenderTarget*>(GEngine->GameViewport->Viewport)) { return; }
	Last.Set(InView.ViewMatrices.GetWorldToClip(), InView.UnscaledViewRect, InView.ViewMatrices.GetViewOrigin(), InView.ViewMatrices.GetViewToClip().M[0][0], GFrameCounter);
}

void UWbUiSubsystem::RefreshView()
{
	if (!WS) { return; }
	// The player's projection, asked now (after every actor has ticked and the camera manager has updated).
	FWbUiView Player;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	if (LP && LP->ViewportClient && LP->ViewportClient->Viewport)
	{
		FSceneViewProjectionData Data;
		if (LP->GetProjectionData(LP->ViewportClient->Viewport, Data))
		{
			Player.Set(Data.ComputeViewProjectionMatrix(), Data.GetConstrainedViewRect(), Data.ViewOrigin, Data.ProjectionMatrix.M[0][0], GFrameCounter);
		}
	}
	// The renderer's own view of this frame when it has been set up already (it has: the viewport draws
	// before Slate paints). The two should be the same camera; the self-check measures that every frame.
	const bool bFresh = WS->Ext.IsValid() && WS->Ext->Last.bValid && WS->Ext->Last.Frame == GFrameCounter;
	WS->bFromRenderer = bFresh;
	WS->View = bFresh ? WS->Ext->Last : Player;
	WS->Reference = bFresh ? Player : FWbUiView();
	if (Ui) { Ui->ViewOrigin = WS->View.Origin; }
}

void UWbUiSubsystem::CheckAnchors()
{
	if (!WS || !Ui || !WS->View.bValid) { return; }
	FWbUiWorldState::FCheck& C = WS->Check;
	++C.Frames;
	if (!WS->bFromRenderer) { ++C.StaleFrames; }
	for (const FWbUi::FAnchorDrawn& A : Ui->AnchorsDrawn)
	{
		// Against the renderer's camera of this frame: where the anchor is in the picture.
		FVector2D Truth;
		if (!WS->View.Project(A.World, Truth)) { continue; }
		// The label's foot as drawn (a whole device pixel), and the projection the interface used, by the other route.
		const double Drawn = FVector2D::Distance(Truth, FVector2D(A.Drawn.X, A.Drawn.Y));
		double Projected = 0.0;
		FVector2D Other;
		if (WS->Reference.bValid && WS->Reference.Project(A.World, Other)) { Projected = FVector2D::Distance(Truth, Other); }
		++C.Labels;
		C.SumDrawn += Drawn; C.SumProjected += Projected;
		C.WorstProjected = FMath::Max(C.WorstProjected, Projected);
		if (Drawn > C.WorstDrawn)
		{
			C.WorstDrawn = Drawn;
			C.WorstAt = FString::Printf(TEXT("frame %lld, anchor at %.2f %.2f, foot drawn at %.0f %.0f"), C.Frames, Truth.X, Truth.Y, A.Drawn.X, A.Drawn.Y);
		}
	}
}

void UWbUiSubsystem::WriteAnchors(const FString& Name)
{
	if (!WS) { return; }
	const FWbUiWorldState::FCheck& C = WS->Check;
	const FString Json = FString::Printf(TEXT("{\"name\":\"%s\",\"frames\":%lld,\"frames_without_the_renderers_view\":%lld,\"labels_checked\":%lld,")
		TEXT("\"worst_px_foot_drawn_vs_anchor\":%.4f,\"mean_px_foot_drawn_vs_anchor\":%.4f,\"worst_px_between_the_two_projections\":%.5f,\"mean_px_between_the_two_projections\":%.5f,\"worst_at\":\"%s\"}\n"),
		*Name, C.Frames, C.StaleFrames, C.Labels, C.WorstDrawn, C.Labels > 0 ? C.SumDrawn / C.Labels : 0.0, C.WorstProjected, C.Labels > 0 ? C.SumProjected / C.Labels : 0.0, *C.WorstAt);
	FFileHelper::SaveStringToFile(Json, *(Wb::OutDir() / TEXT("ui") / (TEXT("anchors_") + Name + TEXT(".json"))));
	UE_LOG(LogWb, Display, TEXT("LogWb: ui anchors %s"), *Json.TrimEnd());
	WS->Check = FWbUiWorldState::FCheck();
}

// ------------------------------------------------------------------------------------------------ what the pointer is over

uint32 UWbUiSubsystem::PickAt(const FVector2f& RefPx, bool* bOutLabel, FVector* OutTop) const
{
	if (bOutLabel) { *bOutLabel = false; }
	if (OutTop) { *OutTop = FVector::ZeroVector; }
	if (!WS || !Ui || !WS->View.bValid || RefPx.X < 0.0f || RefPx.Y < 0.0f) { return 0; }
	// A label is the thing it names.
	if (const uint32 Label = Ui->bHud ? Ui->PickLabel(RefPx) : 0)
	{
		if (bOutLabel) { *bOutLabel = true; }
		return Label;
	}
	FVector O, Dir;
	if (!WS->View.Ray(FVector2D(RefPx.X * Ui->Scale, RefPx.Y * Ui->Scale), O, Dir)) { return 0; }
	// Trains first, grown by a few pixels' worth so that a far train is still easy to point at.
	const double PxCm = 2.0 / FMath::Max(WS->View.P00 * WS->View.Rect.Width(), 1.0);
	uint32 Best = 0;
	double BestT = 1.0e12;
	for (const FWbUiPickBox& B : WS->TrainBoxes)
	{
		const double Grow = FVector::Dist(O, B.C) * PxCm * 5.0;
		const double T = RayBox(O, Dir, B, Grow);
		if (T >= 0.0 && T < BestT)
		{
			BestT = T; Best = B.Thing;
			if (OutTop) { *OutTop = B.C + B.Az * B.Half.Z; }      // the roof of the vehicle that was hit
		}
	}
	if (Best == 0)
	{
		for (const FWbUiPickBox& B : WS->StaticBoxes)
		{
			const double T = RayBox(O, Dir, B, 0.0);
			if (T >= 0.0 && T < BestT) { BestT = T; Best = B.Thing; }
		}
	}
	if (Best == 0) { return 0; }
	// Not through a hillside: walk the ray to the hit and stop if the ground comes first.
	const double Step = FMath::Max(400.0, BestT / 240.0);
	for (double T = Step; T < BestT - 600.0; T += Step)
	{
		const FVector M = Wb::ToMap(O + Dir * T);
		if (M.Z < Ground(M.X, M.Y) - 0.75) { return 0; }
	}
	return Best;
}

// ------------------------------------------------------------------------------------------------ the map's places

void UWbUiSubsystem::BuildPlaces(const wb::Snapshot& S)
{
	const wb::MapSnapshot& Ms = *S.map;
	const wb::Map& Map = Ms.map;
	WS->BuiltFor = S.map.get();
	WS->Places.Reset(); WS->StaticBoxes.Reset(); WS->Occluders.Reset();
	WS->MapSizeM = FVector2f(Map.width() * 8.0f, Map.height() * 8.0f);
	FWbUiModel& M = Ui->Model;
	M.Towns.Reset(); M.Stations.Reset();
	if (!Ms.content) { return; }
	const wb::Content& Content = *Ms.content;

	struct FBuilding { FVector2D Pos; double HalfX, HalfY, Height; int32 Kind; FString Id; };
	TArray<FBuilding> Village, Others;
	for (wb::u32 I = 0; I < Map.objects.slot_count(); ++I)
	{
		if (!Map.objects.alive_at(I)) { continue; }
		const wb::MapObject& O = Map.objects.at(I);
		if (O.type >= Content.objects.size()) { continue; }
		const wb::ObjectType& Type = Content.objects[O.type];
		const FVector2D Pos(O.x_mm / 1000.0, O.y_mm / 1000.0);
		const bool bTurned = (O.rot & 1) != 0;
		const bool bFoot = Type.fp_w > 0 && Type.fp_h > 0;
		const double HalfX = bFoot ? (bTurned ? Type.fp_h : Type.fp_w) * 4.0 : FMath::Max(Type.radius_dm / 10.0, 1.0);
		const double HalfY = bFoot ? (bTurned ? Type.fp_w : Type.fp_h) * 4.0 : FMath::Max(Type.radius_dm / 10.0, 1.0);
		const double Z = Ground(Pos.X, Pos.Y);
		if (Type.height_m >= 3 && (Type.flags & wb::kObjEdge) == 0)
		{
			// Anything this tall can stand between a live view's camera and its train.
			FWbUiOccluder Occ;
			Occ.Min = FVector((Pos.X - HalfX) * 100.0, -(Pos.Y + HalfY) * 100.0, (Z - 1.0) * 100.0);
			Occ.Max = FVector((Pos.X + HalfX) * 100.0, -(Pos.Y - HalfY) * 100.0, (Z + Type.height_m) * 100.0);
			WS->Occluders.Add(Occ);
		}
		if (Type.category != wb::ObjCategory::Building) { continue; }
		const FString Id = Str(Type.id);
		int32 Kind = INDEX_NONE;
		for (int32 k = 0; k < UE_ARRAY_COUNT(VillageKinds); ++k) { if (Id.StartsWith(VillageKinds[k].Prefix)) { Kind = k; break; } }
		(Kind != INDEX_NONE ? Village : Others).Add(FBuilding{ Pos, HalfX, HalfY, double(Type.height_m), Kind, Id });
	}
	auto AddBox = [this](uint32 Thing, const FVector2D& Pos, double HalfX, double HalfY, double Z0, double Z1)
	{
		FWbUiPickBox B;
		B.Thing = Thing;
		B.C = Wb::ToUE(Pos.X, Pos.Y, (Z0 + Z1) * 0.5);
		B.Ax = FVector(1, 0, 0); B.Ay = FVector(0, 1, 0); B.Az = FVector(0, 0, 1);
		B.Half = FVector(HalfX * 100.0, HalfY * 100.0, (Z1 - Z0) * 50.0);
		WS->StaticBoxes.Add(B);
	};

	// ---- the stations: the simulation's own ----
	FString FirstStationId;
	for (const wb::StationView& St : Ms.stations)
	{
		if (St.tiles.empty()) { continue; }
		const uint32 Thing = ThingId(TEXT("station"), St.id);
		FWbVmStation Vm;
		Vm.bReal = true;
		Vm.Id = FString::Printf(TEXT("s%u"), St.id);
		Vm.Name = Str(St.name);
		if (FirstStationId.IsEmpty()) { FirstStationId = Vm.Id; }
		// Tracks: rows of station tiles along the direction most of them run.
		TSet<uint32> Tiles;
		FVector2D Sum(0.0, 0.0);
		for (wb::u32 T : St.tiles) { Tiles.Add(T); Sum += FVector2D((Map.tile_x(T) + 0.5) * 8.0, (Map.tile_y(T) + 0.5) * 8.0); }
		int32 AlongY = 0, AlongX = 0;
		for (wb::u32 T : St.tiles)
		{
			AlongY += Tiles.Contains(T + wb::u32(Map.width())) ? 1 : 0;
			AlongX += (Map.tile_x(T) + 1 < Map.width() && Tiles.Contains(T + 1)) ? 1 : 0;
		}
		const bool bNorthSouth = AlongY >= AlongX;
		for (wb::u32 T : St.tiles)
		{
			const bool bHasBefore = bNorthSouth ? (T >= wb::u32(Map.width()) && Tiles.Contains(T - wb::u32(Map.width()))) : (Map.tile_x(T) > 0 && Tiles.Contains(T - 1));
			Vm.Platforms += bHasBefore ? 0 : 1;
			const FVector2D Pos((Map.tile_x(T) + 0.5) * 8.0, (Map.tile_y(T) + 0.5) * 8.0);
			const double Z = Ground(Pos.X, Pos.Y);
			AddBox(Thing, Pos, 4.0, 4.0, Z - 0.3, Z + 1.3);
		}
		const FVector2D Mid = Sum / double(St.tiles.size());
		// The label stands on the station building when there is one beside the platforms, else over their middle.
		FVector Anchor = Wb::ToUE(Mid.X, Mid.Y, Ground(Mid.X, Mid.Y) + 3.0);
		FVector2D At = Mid;
		double BestD = 70.0 * 70.0;
		for (const FBuilding& B : Others)
		{
			if (!B.Id.StartsWith(TEXT("station_building"))) { continue; }
			const double Dd = FVector2D::DistSquared(B.Pos, Mid);
			if (Dd < BestD)
			{
				BestD = Dd; At = B.Pos;
				const double Z = Ground(B.Pos.X, B.Pos.Y);
				Anchor = Wb::ToUE(B.Pos.X, B.Pos.Y, Z + B.Height * RoofShare);
			}
		}
		for (const FBuilding& B : Others)
		{
			if (B.Id.StartsWith(TEXT("station_building")) && FVector2D::DistSquared(B.Pos, Mid) < 70.0 * 70.0)
			{
				const double Z = Ground(B.Pos.X, B.Pos.Y);
				AddBox(Thing, B.Pos, B.HalfX, B.HalfY, Z, Z + B.Height);
			}
		}
		Vm.Why.Subject = Vm.Name;
		M.Stations.Add(Vm);
		FWbUiPlace Place;
		Place.Thing = Thing; Place.Type = 1; Place.Key = Vm.Id; Place.Name = Vm.Name; Place.Anchor = Anchor; Place.MapPos = FVector2f(float(At.X), float(At.Y));
		WS->Places.Add(Place);
	}

	// ---- the town: the simulation has no towns yet; it has the map's name and the village's buildings ----
	if (Village.Num() > 0)
	{
		const uint32 Thing = ThingId(TEXT("town"), 0);
		FWbVmTown Town;
		Town.Id = TEXT("town");
		Town.Name = Map.name.empty() ? FString(TEXT("Village")) : Str(Map.name);
		Town.StationId = FirstStationId;
		Town.Buildings = Village.Num();
		FVector2D Sum(0.0, 0.0);
		int32 Count[UE_ARRAY_COUNT(VillageKinds)] = {};
		for (const FBuilding& B : Village)
		{
			Sum += B.Pos;
			++Count[B.Kind];
			const double Z = Ground(B.Pos.X, B.Pos.Y);
			AddBox(Thing, B.Pos, B.HalfX, B.HalfY, Z, Z + B.Height);
		}
		for (int32 k = 0; k < UE_ARRAY_COUNT(VillageKinds); ++k)
		{
			if (Count[k] > 0) { Town.Kinds.Add(TPair<FString, int32>(Count[k] == 1 ? VillageKinds[k].One : VillageKinds[k].Many, Count[k])); }
		}
		// The label stands on the roof nearest the middle of the village: a real thing, not a point in the air.
		const FVector2D Mid = Sum / double(Village.Num());
		const FBuilding* Near = &Village[0];
		for (const FBuilding& B : Village)
		{
			if (B.Kind != 5 && FVector2D::DistSquared(B.Pos, Mid) < FVector2D::DistSquared(Near->Pos, Mid)) { Near = &B; }
		}
		M.Towns.Add(Town);
		FWbUiPlace Place;
		Place.Thing = Thing; Place.Type = 0; Place.Key = Town.Id; Place.Name = Town.Name;
		Place.Anchor = Wb::ToUE(Near->Pos.X, Near->Pos.Y, Ground(Near->Pos.X, Near->Pos.Y) + Near->Height * RoofShare);
		Place.MapPos = FVector2f(float(Near->Pos.X), float(Near->Pos.Y));
		WS->Places.Add(Place);
	}
	// ---- a landmark the showcase's sample label names ("... Mill"): the windmill ----
	for (const FBuilding& B : Others)
	{
		if (B.Id.StartsWith(TEXT("windmill")))
		{
			FWbUiPlace Place;
			Place.Thing = ThingId(TEXT("landmark"), 0); Place.Type = 3; Place.Key = TEXT("mill"); Place.Name = TEXT("Windmill");
			Place.Anchor = Wb::ToUE(B.Pos.X, B.Pos.Y, Ground(B.Pos.X, B.Pos.Y) + B.Height * RoofShare);
			Place.MapPos = FVector2f(float(B.Pos.X), float(B.Pos.Y));
			WS->Places.Add(Place);
			break;
		}
	}

	// ---- the mini-map picture: the simulation's map, north up, four pixels to a tile ----
	{
		const int32 Tw = Map.width(), Th = Map.height(), K = FMath::Clamp(256 / FMath::Max(1, FMath::Max(Tw, Th)), 1, 8);
		const int32 Pw = Tw * K, Ph = Th * K;
		TArray<uint8> Px;
		Px.SetNumZeroed(Pw * Ph * 4);
		auto Put = [&](int32 X, int32 Y, uint8 R, uint8 G, uint8 B, float A)
		{
			if (X < 0 || Y < 0 || X >= Pw || Y >= Ph) { return; }
			uint8* P = &Px[((Ph - 1 - Y) * Pw + X) * 4];     // row 0 is the north edge
			P[0] = uint8(FMath::Lerp(float(P[0]), float(B), A)); P[1] = uint8(FMath::Lerp(float(P[1]), float(G), A)); P[2] = uint8(FMath::Lerp(float(P[2]), float(R), A)); P[3] = 255;
		};
		for (int32 Ty = 0; Ty < Th; ++Ty)
		{
			for (int32 Tx = 0; Tx < Tw; ++Tx)
			{
				const wb::Tile& T = Map.tile(Tx, Ty);
				const uint8* C = GroundRgb[FMath::Min<int32>(T.ground, 15)];
				// Light from the north-west, as on a printed map.
				const float Slope = float(Map.corner(Tx, Ty + 1) - Map.corner(Tx + 1, Ty));
				const float Shade = FMath::Clamp(1.0f + Slope * 0.07f, 0.78f, 1.2f);
				float R = C[0] * Shade, G = C[1] * Shade, B = C[2] * Shade;
				if (T.forest_type != 0 && T.ground != uint8(wb::Ground::Water))
				{
					const float F = FMath::Clamp(T.forest_density / 255.0f, 0.25f, 1.0f) * 0.7f;
					R = FMath::Lerp(R, 44.0f * Shade, F); G = FMath::Lerp(G, 64.0f * Shade, F); B = FMath::Lerp(B, 52.0f * Shade, F);
				}
				for (int32 y = 0; y < K; ++y) { for (int32 x = 0; x < K; ++x) { Put(Tx * K + x, Ty * K + y, uint8(FMath::Min(R, 255.0f)), uint8(FMath::Min(G, 255.0f)), uint8(FMath::Min(B, 255.0f)), 1.0f); } }
			}
		}
		{
			// Tiles are squares; the land is not. One soft pass takes the staircase out of every boundary.
			const TArray<uint8> Src = Px;
			for (int32 y = 0; y < Ph; ++y)
			{
				for (int32 x = 0; x < Pw; ++x)
				{
					int32 Sum[3] = { 0, 0, 0 }, N = 0;
					for (int32 dy = -2; dy <= 2; ++dy)
					{
						for (int32 dx = -2; dx <= 2; ++dx)
						{
							const int32 Sx = FMath::Clamp(x + dx, 0, Pw - 1), Sy = FMath::Clamp(y + dy, 0, Ph - 1);
							const uint8* S0 = &Src[(Sy * Pw + Sx) * 4];
							Sum[0] += S0[0]; Sum[1] += S0[1]; Sum[2] += S0[2]; ++N;
						}
					}
					uint8* Dst = &Px[(y * Pw + x) * 4];
					Dst[0] = uint8(Sum[0] / N); Dst[1] = uint8(Sum[1] / N); Dst[2] = uint8(Sum[2] / N);
				}
			}
		}
		for (const FBuilding& B : Village) { const int32 X = int32(B.Pos.X / 8.0 * K), Y = int32(B.Pos.Y / 8.0 * K); for (int32 y = -1; y < 1; ++y) { for (int32 x = -1; x < 1; ++x) { Put(X + x, Y + y, 206, 194, 178, 0.9f); } } }
		for (const FBuilding& B : Others) { const int32 X = int32(B.Pos.X / 8.0 * K), Y = int32(B.Pos.Y / 8.0 * K); for (int32 y = -1; y < 1; ++y) { for (int32 x = -1; x < 1; ++x) { Put(X + x, Y + y, 196, 186, 172, 0.8f); } } }
		// The railway: every tile with track, joined to its neighbours that have track too.
		auto HasTrack = [&](int32 X, int32 Y) { if (!Map.has_tile(X, Y)) { return false; } const wb::Tile& T = Map.tile(X, Y); return T.track != 0 || T.bridge != 0 || T.tunnel != 0; };
		for (int32 Ty = 0; Ty < Th; ++Ty)
		{
			for (int32 Tx = 0; Tx < Tw; ++Tx)
			{
				if (!HasTrack(Tx, Ty)) { continue; }
				const wb::Tile& T = Map.tile(Tx, Ty);
				const bool bTunnel = T.track == 0 && T.bridge == 0;
				const int32 Cx = Tx * K + K / 2, Cy = Ty * K + K / 2;
				for (int32 Dy = -1; Dy <= 1; ++Dy)
				{
					for (int32 Dx = -1; Dx <= 1; ++Dx)
					{
						if ((Dx != 0 || Dy != 0) && !HasTrack(Tx + Dx, Ty + Dy)) { continue; }
						for (int32 s = 0; s <= K / 2; ++s) { Put(Cx + Dx * s, Cy + Dy * s, 236, 238, 242, bTunnel ? 0.3f : 0.95f); Put(Cx + Dx * s - 1, Cy + Dy * s, 20, 22, 26, bTunnel ? 0.15f : 0.5f); }
					}
				}
				if (T.station != 0) { for (int32 y = 0; y < K; ++y) { for (int32 x = 0; x < K; ++x) { Put(Tx * K + x, Ty * K + y, 255, 190, 70, 0.5f); } } }
			}
		}
		UTexture2D* Tex = UTexture2D::CreateTransient(Pw, Ph, PF_B8G8R8A8, NAME_None, TConstArrayView64<uint8>(Px.GetData(), Px.Num()));
		if (Tex)
		{
			Tex->SRGB = true;
			Tex->Filter = TF_Bilinear;
			Tex->AddressX = TA_Clamp; Tex->AddressY = TA_Clamp;
			Tex->UpdateResource();
		}
		WS->MiniTexture.Reset(Tex);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: %d places on the map (%d stations, %d village buildings), %d pick boxes, %d occluders"), WS->Places.Num(), M.Stations.Num(), Village.Num(), WS->StaticBoxes.Num(), WS->Occluders.Num());
}

// ------------------------------------------------------------------------------------------------ the model from the simulation

bool UWbUiSubsystem::TrainVehicle(uint32 TrainId, int32 VehicleIndex, FWbRailVehicleInfo& Out) const
{
	const AWbRailWorld* Rail = AWbRailWorld::Get(this);
	return Rail && Rail->GetVehicle(TrainId, VehicleIndex, Out) && Out.bValid;
}

void UWbUiSubsystem::ApplyClock(const wb::Snapshot& S)
{
	FWbUiModel& M = Ui->Model;
	M.Clock.Day = S.day; M.Clock.Month = S.month; M.Clock.Year = S.year;
	M.Clock.YearFrac = float(S.year_q16 / 65536.0);
	const int32 SeasonIndex = int32((S.season_q16 >> 14) & 3);
	M.Clock.Season = Seasons[SeasonIndex];
	const int32 DaysLeft = FMath::Max(1, FMath::RoundToInt((1.0 - double(S.season_q16 & 0x3FFF) / 16384.0) * 365.0 / 4.0));
	M.Clock.NextSeason = FString::Printf(TEXT("%s begins in %d %s."), SeasonNames[(SeasonIndex + 1) & 3], DaysLeft, DaysLeft == 1 ? TEXT("day") : TEXT("days"));
	if (S.ticks_per_year > 0)
	{
		const int32 Minutes = FMath::Max(1, FMath::RoundToInt(double(S.ticks_per_year) / 30.0 / 60.0));
		M.Clock.YearLength = FString::Printf(TEXT("%d %s"), Minutes, Minutes == 1 ? TEXT("minute") : TEXT("minutes"));
	}
	M.Clock.Speed = SimSpeed;
	for (int32 i = 0; i < wb::kMaxCompanies; ++i)
	{
		const wb::CompanyView& C = S.companies[i];
		if (!C.active) { continue; }
		if (!C.name.empty()) { M.Company.Name = Str(C.name); }
		if (!C.unlimited) { M.Company.Balance = C.money; }
		// A sandbox company keeps no accounts: in the running game the top bar then shows no money at all.
		if (Mode == 2) { M.Company.bMoneyKnown = !C.unlimited; M.Company.YearChange = 0; }
		break;
	}
}

void UWbUiSubsystem::ApplyReal(const wb::Snapshot& S)
{
	FWbUiModel& M = Ui->Model;
	const wb::MapSnapshot& Ms = *S.map;
	if (!M.bFromSimulation || M.Vehicles.Num() != int32(S.trains.size()) || M.Lines.Num() != int32(Ms.lines.size()) || (M.Vehicles.Num() > 0 && !M.Vehicles[0].bReal))
	{
		M.bFromSimulation = true;
		M.StandIns.Reset();
		M.StandIns.Add(TEXT("from the simulation: date, season, year length, speed, company name, lines (names, stops, waits, trains on them), trains (state, speed, top speed, model, consist, next stop), stations (tracks, lines, trains standing), the village's buildings, the mini-map"));
		M.StandIns.Add(TEXT("shown as a dash or left out because the simulation keeps none: money, loads, income, costs, profit, reliability, age, cargo, history, ratings, population, goals, news"));
		M.StandIns.Add(TEXT("named by the interface: \"Train N\" (the simulation gives trains no names) and the town (the map's name over the village's buildings)"));
		M.StandIns.Add(TEXT("sample figures, only inside windows the player opens and marked as such in the title: the vehicle catalogue (V), finances (B)"));
		M.StandIns.Add(TEXT("stand-in controls: the build tools select but do not build yet"));
		M.Lines.Reset(); M.Vehicles.Reset(); M.Labels.Reset();
		M.Callout = FWbVmCallout();
		M.Goal = FWbVmGoal();
		// Line colours from the design system's sixteen, spread so that neighbours differ.
		static const int32 Colours[8] = { 1, 5, 9, 13, 3, 7, 11, 15 };
		for (int32 i = 0; i < int32(Ms.lines.size()); ++i)
		{
			const wb::LineView& Lv = Ms.lines[i];
			FWbVmLine L;
			L.Id = FString::Printf(TEXT("l%u"), Lv.id);
			L.Name = Str(Lv.name);
			L.Code = FString::FromInt(i + 1);
			L.Mode = TEXT("rail");
			L.Colour = Colours[i % 8];
			L.bFiguresKnown = false;
			for (const wb::LineStop& Stop : Lv.stops)
			{
				FString Name = TEXT("Station");
				for (const wb::StationView& St : Ms.stations) { if (St.id == Stop.station) { Name = Str(St.name); } }
				L.Stops.Add(Name);
				const int32 Seconds = FMath::RoundToInt(double(Stop.dwell_ticks) / 30.0);
				L.StopNotes.Add(Seconds > 0 ? FString::Printf(TEXT("Waits %d seconds"), Seconds) : FString(TEXT("Stops and goes")));
			}
			M.Lines.Add(L);
		}
		for (int32 i = 0; i < int32(S.trains.size()); ++i)
		{
			FWbVmVehicle V;
			V.bReal = true;
			V.Id = FString::Printf(TEXT("t%u"), S.trains[i].id);
			V.Name = FString::Printf(TEXT("Train %d"), i + 1);
			V.Kind = TEXT("steam");
			V.SimTrain = S.trains[i].id;
			M.Vehicles.Add(V);
		}
	}
	for (FWbVmLine& L : M.Lines) { L.Vehicles = 0; }
	for (FWbVmStation& St : M.Stations) { St.AtPlatform.Reset(); St.Lines.Reset(); }
	for (const wb::LineView& Lv : Ms.lines)
	{
		for (const wb::LineStop& Stop : Lv.stops)
		{
			if (FWbVmStation* St = M.Stations.FindByPredicate([&](const FWbVmStation& X) { return X.Id == FString::Printf(TEXT("s%u"), Stop.station); })) { St->Lines.AddUnique(FString::Printf(TEXT("l%u"), Lv.id)); }
		}
	}
	WS->TrainBoxes.Reset();
	for (int32 i = 0; i < int32(S.trains.size()) && i < M.Vehicles.Num(); ++i)
	{
		const wb::present::TrainView& T = S.trains[i];
		FWbVmVehicle& V = M.Vehicles[i];
		const wb::LineView* Lv = nullptr;
		for (const wb::LineView& X : Ms.lines) { if (X.id == T.line) { Lv = &X; } }
		V.LineId = Lv ? FString::Printf(TEXT("l%u"), Lv->id) : FString();
		if (FWbVmLine* L = M.Lines.FindByPredicate([&](const FWbVmLine& X) { return X.Id == V.LineId; })) { ++L->Vehicles; }
		FString Station, Next;
		int32 StopIndex = 0;
		for (const wb::StationView& St : Ms.stations) { if (St.id == T.station) { Station = Str(St.name); } }
		if (Lv && !Lv->stops.empty())
		{
			for (int32 k = 0; k < int32(Lv->stops.size()); ++k) { if (Lv->stops[k].station == T.station) { StopIndex = k; } }
			const wb::u32 NextStation = Lv->stops[(StopIndex + 1) % Lv->stops.size()].station;
			for (const wb::StationView& St : Ms.stations) { if (St.id == NextStation) { Next = Str(St.name); } }
		}
		// The consist and the engine's figures: the roster's.
		if (Ms.content)
		{
			V.Consist.Reset();
			for (int32 k = 0; k < int32(T.vehicles.size()); ++k)
			{
				if (T.vehicles[k] >= Ms.content->vehicles.size()) { continue; }
				const wb::VehicleType& Vt = Ms.content->vehicles[T.vehicles[k]];
				FWbVmConsist Car;
				Car.Name = Str(Vt.name);
				Car.Type = Vt.role == wb::VehicleRole::Loco ? TEXT("loco") : Vt.role == wb::VehicleRole::Tender ? TEXT("tender") : TEXT("car");
				Car.Width = Vt.role == wb::VehicleRole::Loco ? 34.0f : 20.0f;
				if (k == 0) { V.Model = Car.Name; V.MaxSpeed = FMath::RoundToInt(double(Vt.max_speed_mm_s) / 1000.0 * 3.6); }
				V.Consist.Add(Car);
			}
		}
		// Where it is and how fast: the train the player sees (the railway's), vehicle by vehicle.
		const int32 NumVehicles = int32(T.vehicles.size());
		bool bMoving = false;
		V.bInWorld = false;
		for (int32 k = 0; k < NumVehicles; ++k)
		{
			FWbRailVehicleInfo Info;
			if (!TrainVehicle(T.id, k, Info)) { break; }
			const FVector Pos = Wb::ToUE(Info.Position);
			const FVector Fwd = FVector(Info.Forward.X, -Info.Forward.Y, Info.Forward.Z).GetSafeNormal();
			const FVector Up = FVector(Info.Up.X, -Info.Up.Y, Info.Up.Z).GetSafeNormal();
			const double LengthM = Ms.content && T.vehicles[k] < Ms.content->vehicles.size() ? Ms.content->vehicles[T.vehicles[k]].length_mm / 1000.0 : 12.0;
			FWbUiPickBox B;
			B.Thing = ThingId(TEXT("vehicle"), T.id);
			B.C = Pos + Up * 190.0;
			B.Ax = Fwd; B.Az = Up; B.Ay = FVector::CrossProduct(Up, Fwd).GetSafeNormal();
			B.Half = FVector(LengthM * 50.0, 150.0, 190.0);
			WS->TrainBoxes.Add(B);
			if (k == 0)
			{
				V.LabelAnchor = Pos + Up * 400.0;      // the top of the engine
				V.MapPos = FVector2f(float(Info.Position.X), float(Info.Position.Y));
				V.Speed = FMath::RoundToInt(FMath::Abs(Info.Speed) * 3.6);
				bMoving = FMath::Abs(Info.Speed) > 0.15;
				V.bInWorld = true;
				V.WorldPos = Pos; V.WorldDir = Fwd;
			}
			if (k == FMath::Min(1, NumVehicles - 1)) { V.WorldPos = Pos; V.WorldDir = Fwd; }
		}
		if (!V.bInWorld)
		{
			V.Speed = FMath::RoundToInt(double(T.speed_q) / 65536.0 * 30.0 / 1000.0 * 3.6);
			bMoving = T.speed_q != 0;
			double Pos[3], Dir[3];
			if (FWbUiSimHost::TrainPoint(S, T.id, 6.0, Pos, Dir))
			{
				V.WorldPos = Wb::ToUE(Pos[0], Pos[1], Pos[2]);
				V.WorldDir = FVector(Dir[0], -Dir[1], Dir[2]).GetSafeNormal();
				V.LabelAnchor = V.WorldPos + FVector(0.0, 0.0, 400.0);
				V.MapPos = FVector2f(float(Pos[0]), float(Pos[1]));
				V.bInWorld = true;
			}
		}
		const wb::TrainState State = wb::TrainState(T.state);
		const TCHAR* At = Station.IsEmpty() ? TEXT("a platform") : *Station;
		V.Alert.Reset();
		if (State == wb::TrainState::NoRoute)
		{
			V.State = TEXT("lost"); V.StateText = TEXT("Cannot find a way to its next stop");
			V.Alert = V.Name + TEXT(" cannot find a way to its next stop");
		}
		else if (State == wb::TrainState::Blocked) { V.State = TEXT("waiting"); V.StateText = TEXT("Waiting for the track ahead"); }
		else if (State == wb::TrainState::Idle || State == wb::TrainState::Limbo) { V.State = TEXT("waiting"); V.StateText = TEXT("Standing without a line"); }
		else if (bMoving) { V.State = TEXT("running"); V.StateText = Next.IsEmpty() ? FString(TEXT("Running")) : TEXT("Running to ") + Next; }
		else { V.State = TEXT("loading"); V.StateText = FString(TEXT("Standing at ")) + At; }
		V.Eta = Next.IsEmpty() ? FString() : TEXT("Next stop ") + Next;
		if (WS->TestAlert == V.Id) { V.Alert = V.Name + TEXT(" cannot find a way to its next stop"); }
		// How far along: learnt from one departure to the next arrival.
		FWbUiWorldState::FLap& Lap = WS->Lap(T.id);
		const bool bStanding = State == wb::TrainState::Dwelling;
		if (bStanding)
		{
			if (Lap.bMoving && Lap.OdoAtStart >= 0) { Lap.LegMm = T.odometer_mm - Lap.OdoAtStart; }
			Lap.bMoving = false;
			V.Leg = StopIndex; V.LegPos = 0.0f; V.bLegKnown = true;
		}
		else
		{
			if (!Lap.bMoving && State != wb::TrainState::Blocked && State != wb::TrainState::NoRoute) { Lap.bMoving = true; Lap.OdoAtStart = T.odometer_mm; }
			V.Leg = StopIndex;
			V.bLegKnown = Lap.LegMm > 0 && Lap.OdoAtStart >= 0;
			V.LegPos = V.bLegKnown ? float(FMath::Clamp(double(T.odometer_mm - Lap.OdoAtStart) / double(Lap.LegMm), 0.0, 1.0)) : 0.0f;
		}
		// Why?: what the simulation says the train is doing, in a sentence. No fixes are offered that it cannot carry out.
		V.Why.Subject = V.Name;
		V.Why.Cause = V.StateText + TEXT(".");
		V.Why.Detail = (Lv ? FString::Printf(TEXT("It runs on %s"), *Str(Lv->name)) : FString(TEXT("It has no line"))) + (Next.IsEmpty() ? FString(TEXT(".")) : TEXT(". Next stop: ") + Next + TEXT("."));
		V.Why.Fixes.Reset();
		if (bStanding)
		{
			if (FWbVmStation* St = M.Stations.FindByPredicate([&](const FWbVmStation& X) { return X.Id == FString::Printf(TEXT("s%u"), T.station); })) { St->AtPlatform.Add(V.Id); }
		}
	}
	for (FWbVmStation& St : M.Stations)
	{
		St.Why.Subject = St.Name;
		St.Why.Cause = St.AtPlatform.Num() == 0 ? FString(TEXT("No train is standing here.")) : FString::Printf(TEXT("%d %s here now."), St.AtPlatform.Num(), St.AtPlatform.Num() == 1 ? TEXT("train stands") : TEXT("trains stand"));
		St.Why.Detail = FString::Printf(TEXT("%d %s on %d %s."), St.Lines.Num(), St.Lines.Num() == 1 ? TEXT("line calls") : TEXT("lines call"), St.Platforms, St.Platforms == 1 ? TEXT("track") : TEXT("tracks"));
	}
}

void UWbUiSubsystem::ApplyDemo(const wb::Snapshot& S)
{
	// The showcase: the prototype's sample company, lines and figures, with its two trains riding on the
	// simulation's first two (where they are, how fast, what they are made of).
	FWbUiModel& M = Ui->Model;
	if (!M.bFromSimulation)
	{
		M.bFromSimulation = true;
		M.StandIns.Reset();
		M.StandIns.Add(TEXT("SHOWCASE (-wbdemo): the prototype's sample state, for stills only"));
		M.StandIns.Add(TEXT("company: this year's change; goal, notifications, news, the callout"));
		M.StandIns.Add(TEXT("lines: all rows of the lines table (load, profit, 12 months, issues)"));
		M.StandIns.Add(TEXT("vehicle: name, eta, load, income, costs, profit, reliability, age, cargo on board, history, log, route position"));
		M.StandIns.Add(TEXT("station ratings and causes, every Why? sentence, catalogue, finances, the numbers on the world labels"));
	}
	WS->TrainBoxes.Reset();
	static const TCHAR* Slots[2] = { TEXT("e3"), TEXT("g7") };
	for (int32 i = 0; i < 2 && i < int32(S.trains.size()); ++i)
	{
		const wb::present::TrainView& T = S.trains[i];
		FWbVmVehicle* V = M.Vehicle(Slots[i]);
		if (!V) { continue; }
		V->SimTrain = T.id;
		V->Speed = FMath::RoundToInt(double(T.speed_q) / 65536.0 * 30.0 / 1000.0 * 3.6);
		FString Station;
		for (const wb::StationView& St : S.map->stations) { if (St.id == T.station) { Station = Str(St.name); } }
		bool bMoving = T.speed_q != 0;
		if (S.map->content)
		{
			const wb::Content& Content = *S.map->content;
			TArray<FWbVmConsist> Consist;
			for (int32 k = 0; k < int32(T.vehicles.size()); ++k)
			{
				const wb::u16 Type = T.vehicles[k];
				if (Type >= Content.vehicles.size()) { continue; }
				const wb::VehicleType& Vt = Content.vehicles[Type];
				FWbVmConsist Car;
				Car.Name = Str(Vt.name);
				Car.Type = Vt.role == wb::VehicleRole::Loco ? TEXT("loco") : Vt.role == wb::VehicleRole::Tender ? TEXT("tender") : TEXT("car");
				Car.Width = Vt.role == wb::VehicleRole::Loco ? 34.0f : 20.0f;
				if (V->Consist.IsValidIndex(k) && V->Consist[k].Type == Car.Type) { Car.Load = V->Consist[k].Load; Car.Cap = V->Consist[k].Cap; }
				else if (Car.Type == TEXT("car")) { Car.Cap = 45; }
				if (k == 0) { V->Model = Car.Name; V->MaxSpeed = FMath::RoundToInt(double(Vt.max_speed_mm_s) / 1000.0 * 3.6); }
				Consist.Add(Car);
			}
			if (Consist.Num() > 0) { V->Consist = MoveTemp(Consist); }
		}
		V->bInWorld = false;
		for (int32 k = 0; k < int32(T.vehicles.size()); ++k)
		{
			FWbRailVehicleInfo Info;
			if (!TrainVehicle(T.id, k, Info)) { break; }
			const FVector Pos = Wb::ToUE(Info.Position);
			const FVector Fwd = FVector(Info.Forward.X, -Info.Forward.Y, Info.Forward.Z).GetSafeNormal();
			const FVector Up = FVector(Info.Up.X, -Info.Up.Y, Info.Up.Z).GetSafeNormal();
			const double LengthM = S.map->content && T.vehicles[k] < S.map->content->vehicles.size() ? S.map->content->vehicles[T.vehicles[k]].length_mm / 1000.0 : 12.0;
			FWbUiPickBox B;
			B.Thing = ThingId(TEXT("vehicle"), T.id);
			B.C = Pos + Up * 190.0;
			B.Ax = Fwd; B.Az = Up; B.Ay = FVector::CrossProduct(Up, Fwd).GetSafeNormal();
			B.Half = FVector(LengthM * 50.0, 150.0, 190.0);
			WS->TrainBoxes.Add(B);
			if (k == 0)
			{
				V->LabelAnchor = Pos + Up * 400.0;
				V->MapPos = FVector2f(float(Info.Position.X), float(Info.Position.Y));
				V->Speed = FMath::RoundToInt(FMath::Abs(Info.Speed) * 3.6);
				bMoving = FMath::Abs(Info.Speed) > 0.15;
				V->bInWorld = true;
				V->WorldPos = Pos; V->WorldDir = Fwd;
			}
			if (k == FMath::Min(1, int32(T.vehicles.size()) - 1)) { V->WorldPos = Pos; V->WorldDir = Fwd; }
		}
		V->State = bMoving ? TEXT("running") : TEXT("loading");
		V->StateText = bMoving ? (Station.IsEmpty() ? FString(TEXT("Running")) : TEXT("Running from ") + Station) : (Station.IsEmpty() ? FString(TEXT("Standing at a platform")) : TEXT("Standing at ") + Station);
	}
}

void UWbUiSubsystem::UpdateThings()
{
	FWbUiModel& M = Ui->Model;
	Ui->Things.Reset();
	if (Mode == 0 || !WS) { return; }
	for (const FWbUiPlace& Pl : WS->Places)
	{
		FWbWorldThing T;
		T.Id = Pl.Thing; T.Type = Pl.Type; T.Anchor = Pl.Anchor; T.MapPos = Pl.MapPos;
		if (Mode == 2)
		{
			if (Pl.Type == 3) { continue; }      // the simulation has no industries yet: a windmill is scenery
			T.Text = Pl.Name;
			T.Icon = Pl.Type == 0 ? TEXT("town") : TEXT("station");
			T.OpenKind = Pl.Type == 0 ? TEXT("town") : TEXT("station");
			T.OpenKey = Pl.Key;
			// A town reads from as far as the camera goes; a station only from nearer.
			T.ShowWithin = Pl.Type == 0 ? 0.0f : 1300.0f;
		}
		else
		{
			// The showcase: the prototype's sample labels, standing on the real things they name.
			const TCHAR* Kind = Pl.Type == 0 ? TEXT("town") : Pl.Type == 1 ? TEXT("station") : TEXT("industry");
			const FWbVmLabel* L = M.Labels.FindByPredicate([&](const FWbVmLabel& X) { return X.Kind == Kind; });
			if (!L) { continue; }
			T.Text = L->Text; T.Note = L->N; T.bNoteWarn = L->bWarn; T.Icon = L->Icon; T.OpenKind = L->OpenKind; T.OpenKey = L->OpenKey;
			T.ShowWithin = Pl.Type == 0 ? 0.0f : 1300.0f;
			if (Pl.Type == 1 && M.Callout.bValid && Ui->bDemo) { T.Alert = M.Callout.Text; T.AlertWhy = M.Callout.Why; }
		}
		Ui->Things.Add(T);
	}
	for (const FWbVmVehicle& V : M.Vehicles)
	{
		if (!V.bInWorld || V.SimTrain == 0xFFFFFFFFu) { continue; }
		FWbWorldThing T;
		T.Id = ThingId(TEXT("vehicle"), V.SimTrain);
		T.Type = 2;
		T.Text = V.Name;
		T.Note = V.Speed > 0 ? FString::Printf(TEXT("%d %s"), V.Speed, *M.SpeedUnit) : FString(TEXT("standing"));
		T.LineId = V.LineId;
		T.Icon = V.Kind;
		T.OpenKind = TEXT("vehicle"); T.OpenKey = V.Id;
		T.Anchor = V.LabelAnchor; T.MapPos = V.MapPos;
		T.bOnDemand = true;
		T.Alert = V.Alert; T.AlertWhy = TEXT("vehicle:") + V.Id;
		Ui->Things.Add(T);
	}
}

void UWbUiSubsystem::UpdateMini()
{
	FWbUi::FMiniMap& Mini = Ui->Mini;
	Mini.bValid = Mode != 0 && WS && WS->MiniTexture.IsValid();
	if (!Mini.bValid) { return; }
	Mini.Texture = WS->MiniTexture.Get();
	Mini.SizeM = WS->MapSizeM;
	Mini.View.Reset(); Mini.Dots.Reset();
	// What the camera sees: the four corners of the picture, where their rays meet the ground it looks at.
	const AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	if (Cam && WS->View.bValid)
	{
		const FWbCamPose& Pose = Cam->GetPose();
		const double PlaneZ = (Pose.LookZ > -1.0e8 ? Pose.LookZ : Ground(Pose.Look.X, Pose.Look.Y)) * Wb::CmPerM;
		const FIntRect& R = WS->View.Rect;
		const FVector2D Corners[4] = { FVector2D(R.Min.X, R.Min.Y), FVector2D(R.Max.X, R.Min.Y), FVector2D(R.Max.X, R.Max.Y), FVector2D(R.Min.X, R.Max.Y) };
		for (const FVector2D& Corner : Corners)
		{
			FVector O, Dir;
			if (!WS->View.Ray(Corner, O, Dir)) { Mini.View.Reset(); break; }
			double T = Dir.Z < -1.0e-4 ? (PlaneZ - O.Z) / Dir.Z : 6.0e5;
			T = FMath::Clamp(T, 0.0, 6.0e5);
			const FVector Map = Wb::ToMap(O + Dir * T);
			Mini.View.Add(FVector2f(float(Map.X), float(Map.Y)));
		}
	}
	for (const FWbWorldThing& T : Ui->Things)
	{
		if (T.Type != 2) { continue; }
		FWbUi::FMiniMap::FDot Dot;
		Dot.P = T.MapPos;
		if (const FWbVmLine* L = Ui->Model.Line(T.LineId)) { Dot.Colour = L->Colour; }
		Dot.bSelected = Ui->IsSelected(T);
		Mini.Dots.Add(Dot);
	}
}

void UWbUiSubsystem::UpdateWorld()
{
	if (!Sim || !Ui || !WS) { return; }
	const std::shared_ptr<const wb::Snapshot> S = Sim->Snapshot();
	if (!S || !S->map) { return; }
	if (Mode == 0) { Ui->Things.Reset(); Ui->Mini.bValid = false; return; }
	if (S->map.get() != WS->BuiltFor) { BuildPlaces(*S); }
	ApplyClock(*S);
	if (Mode == 2) { ApplyReal(*S); } else { ApplyDemo(*S); }
	UpdateThings();
}

void UWbUiSubsystem::SetMode(int32 NewMode)
{
	if (!Ui || NewMode == Mode) { return; }
	// Back to the prototype's state first: each mode builds its model from there.
	FString Error;
	Ui->Model.LoadStandIn(Ui->Model.Era, Error);
	Mode = NewMode;
	Ui->bDemo = Mode != 2;
	if (WS) { WS->BuiltFor = nullptr; WS->Laps.Reset(); }
	UpdateWorld();
}

// ------------------------------------------------------------------------------------------------ the live views' camera

FVector UWbUiSubsystem::LiveEye(const FString& LiveId, const FVector& Target, const FVector& Dir, float DeltaTime)
{
	if (!WS) { return Target + FVector(0.0, 8000.0, 3000.0); }
	FWbUiWorldState::FLiveCam* Cam = WS->LiveCams.FindByPredicate([&](const FWbUiWorldState::FLiveCam& X) { return X.Id == LiveId; });
	if (!Cam)
	{
		FWbUiWorldState::FLiveCam New;
		New.Id = LiveId;
		Cam = &WS->LiveCams.Add_GetRef(New);
	}
	// Where the sun is: the brightest directional light of the world, asked now and then.
	if (WS->SunRead == 0 || Frame - WS->SunRead > 180)
	{
		WS->SunRead = Frame;
		float Brightest = 0.0f;
		for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld() || !It->IsVisible() || It->Intensity <= Brightest) { continue; }
			Brightest = It->Intensity;
			WS->SunDir = -It->GetForwardVector();
		}
	}
	const FVector Flat = FVector(Dir.X, Dir.Y, 0.0).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Flat).GetSafeNormal();
	const double Lit = (Right | WS->SunDir) >= 0.0 ? 1.0 : -1.0;
	// Ahead of the engine, out from the line, up: metres. From a photographer at the lineside fence to a
	// view from a hill, first on the sunny side, then on the other.
	static const double Stand[4][3] = { { 58.0, 52.0, 13.0 }, { 46.0, 60.0, 26.0 }, { 26.0, 70.0, 44.0 }, { 0.0, 74.0, 64.0 } };
	auto EyeOf = [&](int32 Choice)
	{
		const double* K = Stand[Choice % 4];
		return Target + Flat * (K[0] * 100.0) + Right * ((Choice < 4 ? Lit : -Lit) * K[1] * 100.0) + FVector(0.0, 0.0, K[2] * 100.0);
	};
	auto Blocked = [&](const FVector& Eye)
	{
		const FVector EyeM = Wb::ToMap(Eye);
		if (EyeM.Z < Ground(EyeM.X, EyeM.Y) + 2.0) { return true; }
		const FVector End = Eye + (Target - Eye) * 0.92;
		for (int32 s = 1; s <= 14; ++s)
		{
			const FVector M = Wb::ToMap(FMath::Lerp(Eye, End, double(s) / 14.0));
			if (M.Z < Ground(M.X, M.Y) + 0.6) { return true; }      // a cutting side, a hill
		}
		for (const FWbUiOccluder& Occ : WS->Occluders)
		{
			// What the train stands in or under (a footbridge, a goods shed) does not count: every view of it passes there.
			if (Target.X > Occ.Min.X - 400.0 && Target.X < Occ.Max.X + 400.0 && Target.Y > Occ.Min.Y - 400.0 && Target.Y < Occ.Max.Y + 400.0) { continue; }
			if (SegmentHitsBox(Eye, End, Occ)) { return true; }
		}
		return false;
	};
	if (Cam->Choice < 0 || Frame - Cam->Evaluated >= 15)
	{
		Cam->Evaluated = Frame;
		if (Cam->Choice < 0 || Blocked(EyeOf(Cam->Choice)))
		{
			int32 Pick = 3;      // nothing clear: the high view on the sunny side
			for (int32 c = 0; c < 8; ++c) { if (!Blocked(EyeOf(c))) { Pick = c; break; } }
			Cam->Choice = Pick;
		}
	}
	const FVector Want = EyeOf(Cam->Choice);
	// The stand moves with the train; a change of stand is a glide, not a jump.
	if (!Cam->bHave || FVector::DistSquared(Cam->Eye, Want) > FMath::Square(40000.0)) { Cam->Eye = Want; Cam->bHave = true; }
	else { Cam->Eye = FMath::Lerp(Cam->Eye, Want, 1.0 - FMath::Exp(-double(DeltaTime) * 2.2)); }
	return Cam->Eye;
}
