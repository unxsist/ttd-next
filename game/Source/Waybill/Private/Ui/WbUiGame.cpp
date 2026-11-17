// The interface's reading of the game: the camera of the frame being drawn, what the pointer is over,
// the map's places (the town, the stations), the trains, the mini-map picture, and the model the windows
// read. Everything shown here is the simulation's; what it cannot answer is left out or shown as a dash
// (the prototype's sample state is only the showcase, UWbUiSubsystem::Mode 1).
#include "WbProfile.h"
#include "Ui/WbUiSubsystem.h"
#include "Ui/WbUi.h"
#include "Ui/WbUiWorldState.h"
#include "WbCamera.h"
#include "WbBuild.h"
#include "Ui/WbUiEvents.h"
#include "Ui/WbUiLang.h"
#include "WbCommon.h"
#include "WbRailWorld.h"
#include "WbUiSimHost.h"
#include "WbRailSim.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "wb/balance.h"
#include "wb/road.h"
#include "wb/track.h"
#include "wb/world.h"

#include "Async/Async.h"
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

// Night 3: the places' per-chunk cache (FWbUiWorldState::PlaceChunks): core 5's object chunks, and per chunk what was
// read from it at which revision.
struct FWbUiPlaceChunks
{
	wb::present::ObjectChunks Chunks;
	// A house's town, its pick box and the house nearest each town's centre are kept per chunk too (perf-cpu, night 4: the
	// whole map's 45k houses redone every land rebuild was 70 ms a frame on the region): redone when the chunk changes or
	// the towns do (a new town, a centre moved).
	struct FNear { wb::u32 Town = 0; FVector2D Pos = FVector2D::ZeroVector; double Height = 0.0; double Dd = 0.0; };
	struct FCell
	{
		bool bValid = false; wb::u32 Rev = 0; TArray<FWbUiBuilding> Village, Others; TArray<FWbUiOccluder> Occluders;
		TArray<int32> StationBuildings;      // indices into Others
		int32 Windmill = INDEX_NONE;         // index into Others
		uint32 TownsKey = 0; bool bTownsDone = false;
		TArray<FWbUiPickBox> TownBoxes; TArray<FNear> Nears;
	};
	TArray<FCell> Cells;
	const void* Content = nullptr;
};

namespace
{
	// build-core 25.14: the snapshot's crash rule and a wreck's countdown, where the core has them yet (-1 not).
	template <typename TS> int32 WbUiSnapCrashes(const TS& Snap) { if constexpr (requires { Snap.crashes; }) { return int32(Snap.crashes); } else { return -1; } }
	template <typename TT> int64 WbUiWreckLeft(const TT& Tv) { if constexpr (requires { Tv.wreck_left; }) { return int64(Tv.wreck_left); } else { return -1; } }
	// ui (night 3): what the world's build tools offer, asked where it exists, so either branch can land first.
	// ui (night 3): the mode of a vehicle type, a depot or a line (docs/core/api.md 20.1), where the core has it yet.
	template <typename TV> uint8 WbUiModeOf(const TV& V)
	{
		if constexpr (requires { V.mode; }) { return uint8(V.mode); }
		else { return 0; }
	}
	// ui (night 3): a station's parts by kind (StationView::parts), where the core has them yet.
	template <typename TSv> void WbUiPartsOf(const TSv& Sv, TArray<TPair<uint8, int32>>& Out)
	{
		Out.Reset();
		if constexpr (requires { Sv.parts; })
		{
			for (const auto& Pt : Sv.parts)
			{
				const uint8 K = uint8(Pt.kind);
				if (K == 0) { continue; }
				bool bSeen = false;
				for (TPair<uint8, int32>& Have : Out) { if (Have.Key == K) { ++Have.Value; bSeen = true; } }
				if (!bSeen) { Out.Add(TPair<uint8, int32>(K, 1)); }
			}
		}
	}
	// ui (night 3): the buy command of a depot's mode (an airport's "depot" is its station).
	wb::Command WbUiBuyCommand(uint8 Mode, wb::u32 Line, wb::u32 Depot)
	{
		switch (Mode)
		{
		case 1: return wb::cmd::buy_road_vehicle(Line, Depot);
		case 2: return wb::cmd::buy_ship(Line, Depot);
		case 3: return wb::cmd::buy_aircraft(Line, Depot);
		default: return wb::cmd::buy_train(Line, Depot);
		}
	}
	template <typename TB> bool WbUiWorldUndo(TB* Build)
	{
		if constexpr (requires { Build->Undo(); }) { if (Build) { Build->Undo(); return true; } }
		return false;
	}
}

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

void WbUiMapPixels(const wb::Map& Map, int32 K, TArray<uint8>& Px, bool bQuiet, int32 Stride)
{
	// The land as a printed map: ground kinds, woods, light from the north-west; K pixels to a tile, BGRA, north up.
	// On a big map one tile in Stride each way (a pixel each): the picture is never larger than it is shown.
	Stride = FMath::Max(1, Stride);
	if (Stride > 1) { K = 1; }
	const int32 Tw = Map.width() / Stride, Th = Map.height() / Stride, Pw = Tw * K, Ph = Th * K;
	Px.SetNumZeroed(Pw * Ph * 4);
	for (int32 Sy = 0; Sy < Th; ++Sy)
	{
		for (int32 Sx = 0; Sx < Tw; ++Sx)
		{
			const int32 Tx = Sx * Stride, Ty = Sy * Stride;
			const wb::Tile& T = Map.tile(Tx, Ty);
			const uint8* C = GroundRgb[FMath::Min<int32>(T.ground, 15)];
			const float Slope = float(Map.corner(Tx, Ty + 1) - Map.corner(Tx + 1, Ty));
			const float Shade = FMath::Clamp(1.0f + Slope * 0.07f, 0.78f, 1.2f);
			float R = C[0], G = C[1], B = C[2];
			float Lit = Shade;
			if (bQuiet)
			{
				// The new game screen's pictures: two calm tones (grass and pasture one green, the fields one soft straw),
				// each keeping a little of its own colour, and the lie of the land a touch stronger. The patchwork goes.
				const uint8 Gk = T.ground;
				const bool bWater = Gk == uint8(wb::Ground::Water), bWood = Gk == uint8(wb::Ground::ForestFloor), bBuilt = Gk >= uint8(wb::Ground::RoadCobble) && Gk <= uint8(wb::Ground::Gravel);
				const bool bField = Gk >= uint8(wb::Ground::FieldCereal) && Gk <= uint8(wb::Ground::FieldPloughed);
				if (!bWater && !bWood && !bBuilt)
				{
					const float Kq = 0.62f, Tr = bField ? 128.0f : 90.0f, Tg = bField ? 122.0f : 106.0f, Tb = bField ? 86.0f : 76.0f;
					R += (Tr - R) * Kq; G += (Tg - G) * Kq; B += (Tb - B) * Kq;
				}
				Lit = FMath::Clamp(1.0f + Slope * 0.10f, 0.72f, 1.25f);
			}
			R *= Lit; G *= Lit; B *= Lit;
			if (T.forest_type != 0 && T.ground != uint8(wb::Ground::Water))
			{
				const float F = FMath::Clamp(T.forest_density / 255.0f, 0.25f, 1.0f) * (bQuiet ? 0.85f : 0.7f);
				R = FMath::Lerp(R, 44.0f * Lit, F); G = FMath::Lerp(G, 64.0f * Lit, F); B = FMath::Lerp(B, 52.0f * Lit, F);
			}
			const uint8 Out[3] = { uint8(FMath::Min(B, 255.0f)), uint8(FMath::Min(G, 255.0f)), uint8(FMath::Min(R, 255.0f)) };
			for (int32 y = 0; y < K; ++y)
			{
				for (int32 x = 0; x < K; ++x)
				{
					uint8* P = &Px[((Ph - 1 - (Sy * K + y)) * Pw + Sx * K + x) * 4];
					P[0] = Out[0]; P[1] = Out[1]; P[2] = Out[2]; P[3] = 255;
				}
			}
		}
	}
	// Tiles are squares; the land is not. One soft pass takes the staircase out of every boundary.
	const int32 Soft = K / 2;      // half a tile: nothing at all on a large map, where a tile is one pixel
	if (Soft == 0) { return; }
	const TArray<uint8> Src = Px;
	for (int32 y = 0; y < Ph; ++y)
	{
		for (int32 x = 0; x < Pw; ++x)
		{
			int32 Sum[3] = { 0, 0, 0 }, N = 0;
			for (int32 dy = -Soft; dy <= Soft; ++dy)
			{
				for (int32 dx = -Soft; dx <= Soft; ++dx)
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

// Quality pass: the mini-map's picture, drawn on a worker from a snapshot the worker keeps alive (BuildPlaces starts it).
static void WbUiDrawMini(const wb::MapSnapshot& Ms, const TArray<FVector2D>& VillageAt, const TArray<FVector2D>& OthersAt, FWbUiWorldState::FMiniJob& Job)
{
	const wb::Map& Map = Ms.map;
	const wb::Content& Content = *Ms.content;
	// Night 3: a region (4,096 tiles) is drawn a pixel for every few tiles: never more than 1,024 px across.
	const int32 St = FMath::Max(1, FMath::Max(Map.width(), Map.height()) / 1024);
	const int32 Tw = Map.width(), Th = Map.height(), K = St > 1 ? 1 : FMath::Clamp(256 / FMath::Max(1, FMath::Max(Tw, Th)), 1, 8);
	const int32 Pw = (Tw / St) * K, Ph = (Th / St) * K;
	TArray<uint8> Px;
	WbUiMapPixels(Map, K, Px, false, St);
	auto Put = [&](int32 X, int32 Y, uint8 R, uint8 G, uint8 B, float A)
	{
		X /= St; Y /= St;      // overlays are placed in a full-size picture's pixels, then fall onto the strided one
		if (X < 0 || Y < 0 || X >= Pw || Y >= Ph) { return; }
		uint8* P = &Px[((Ph - 1 - Y) * Pw + X) * 4];     // row 0 is the north edge
		P[0] = uint8(FMath::Lerp(float(P[0]), float(B), A)); P[1] = uint8(FMath::Lerp(float(P[1]), float(G), A)); P[2] = uint8(FMath::Lerp(float(P[2]), float(R), A)); P[3] = 255;
	};
	for (const FVector2D& Bp : VillageAt) { const FVector2D& BPos = Bp; const int32 X = int32(BPos.X / 8.0 * K), Y = int32(BPos.Y / 8.0 * K); for (int32 y = -1; y < 1; ++y) { for (int32 x = -1; x < 1; ++x) { Put(X + x, Y + y, 206, 194, 178, 0.9f); } } }
	for (const FVector2D& Bp : OthersAt) { const FVector2D& BPos = Bp; const int32 X = int32(BPos.X / 8.0 * K), Y = int32(BPos.Y / 8.0 * K); for (int32 y = -1; y < 1; ++y) { for (int32 x = -1; x < 1; ++x) { Put(X + x, Y + y, 196, 186, 172, 0.8f); } } }
	// Industries: their yards, a dark slate block as a printed map draws works.
	for (const wb::IndustryView& Iv : Ms.industries)
	{
		if (Iv.type >= Content.industries.size()) { continue; }
		const wb::IndustryType& It = Content.industries[Iv.type];
		for (int32 y = Iv.y * K; y < (Iv.y + It.fp_h) * K; ++y) { for (int32 x = Iv.x * K; x < (Iv.x + It.fp_w) * K; ++x) { Put(x, y, 92, 84, 80, 0.85f); } }
	}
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
	Job.Px = MoveTemp(Px); Job.W = Pw; Job.H = Ph;
	Job.bDone = true;
}

void UWbUiSubsystem::BuildPlaces(const wb::Snapshot& S)
{
	const double BuildStart = FPlatformTime::Seconds();
	const wb::MapSnapshot& Ms = *S.map;
	const wb::Map& Map = Ms.map;
	WS->BuiltFor = S.map.get();
	WS->BuiltTrackRev = Ms.track_revision; WS->BuiltMetaRev = Ms.meta_revision; WS->BuiltAt = FPlatformTime::Seconds();
	WS->Places.Reset(); WS->StaticBoxes.Reset(); WS->Occluders.Reset();
	WS->MapSizeM = FVector2f(Map.width() * 8.0f, Map.height() * 8.0f);
	FWbUiModel& M = Ui->Model;
	M.Towns.Reset(); M.Stations.Reset(); M.Depots.Reset();
	if (!Ms.content) { return; }
	const wb::Content& Content = *Ms.content;

	// The map's buildings and what can hide a train, by tile chunk (night 3, big maps: a region has over half a million
	// objects). Core 5's ObjectChunks says which chunks changed since the last rebuild; only those are read again, with
	// their ground heights; the rest come from the cache.
	TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_BuildPlaces);
	using FBuilding = FWbUiBuilding;
	if (!WS->PlaceChunks) { WS->PlaceChunks = std::make_shared<FWbUiPlaceChunks>(); }
	FWbUiPlaceChunks& Pc = *static_cast<FWbUiPlaceChunks*>(WS->PlaceChunks.get());
	int32 VillageCount = 0;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_BuildPlaces_Objects);
		FWbUiSimHost::UpdateObjectChunks(Pc.Chunks, Map);
		const int32 Cx = Pc.Chunks.chunks_x(), Cy = Pc.Chunks.chunks_y();
		if (Pc.Cells.Num() != Cx * Cy || Pc.Content != &Content) { Pc.Cells.Reset(); Pc.Cells.SetNum(Cx * Cy); Pc.Content = &Content; }
		int32 Redone = 0;
		for (int32 y = 0; y < Cy; ++y)
		{
			for (int32 x = 0; x < Cx; ++x)
			{
				FWbUiPlaceChunks::FCell& Cell = Pc.Cells[y * Cx + x];
				const wb::u32 Rev = Pc.Chunks.revision(x, y);
				if (Cell.bValid && Cell.Rev == Rev) { continue; }
				Cell = FWbUiPlaceChunks::FCell();
				Cell.bValid = true; Cell.Rev = Rev;
				++Redone;
				for (const wb::u32 Id : Pc.Chunks.in_chunk(x, y))
				{
					const wb::MapObject* Op = Map.objects.get(Id);
					if (!Op) { continue; }
					const wb::MapObject& O = *Op;
					if (O.type >= Content.objects.size()) { continue; }
					const wb::ObjectType& Type = Content.objects[O.type];
					// Only buildings are places, and only buildings and what stands 10 m or more can hide a train from a
					// live view; trees and hedges are passed over before their ground is asked for.
					const bool bBuilding = Type.category == wb::ObjCategory::Building;
					const bool bOccludes = (bBuilding ? Type.height_m >= 3 : Type.height_m >= 10) && (Type.flags & wb::kObjEdge) == 0;
					if (!bBuilding && !bOccludes) { continue; }
					const FVector2D Pos(O.x_mm / 1000.0, O.y_mm / 1000.0);
					const bool bTurned = (O.rot & 1) != 0;
					const bool bFoot = Type.fp_w > 0 && Type.fp_h > 0;
					const double HalfX = bFoot ? (bTurned ? Type.fp_h : Type.fp_w) * 4.0 : FMath::Max(Type.radius_dm / 10.0, 1.0);
					const double HalfY = bFoot ? (bTurned ? Type.fp_w : Type.fp_h) * 4.0 : FMath::Max(Type.radius_dm / 10.0, 1.0);
					const double Z = Ground(Pos.X, Pos.Y);
					if (bOccludes)
					{
						// Anything this tall can stand between a live view's camera and its train.
						FWbUiOccluder Occ;
						Occ.Min = FVector((Pos.X - HalfX) * 100.0, -(Pos.Y + HalfY) * 100.0, (Z - 1.0) * 100.0);
						Occ.Max = FVector((Pos.X + HalfX) * 100.0, -(Pos.Y - HalfY) * 100.0, (Z + Type.height_m) * 100.0);
						Cell.Occluders.Add(Occ);
					}
					if (!bBuilding) { continue; }
					const FString TypeId = Str(Type.id);
					int32 Kind = INDEX_NONE;
					for (int32 k = 0; k < UE_ARRAY_COUNT(VillageKinds); ++k) { if (TypeId.StartsWith(VillageKinds[k].Prefix)) { Kind = k; break; } }
					if (Kind == INDEX_NONE)
					{
						if (TypeId.StartsWith(TEXT("station_building"))) { Cell.StationBuildings.Add(Cell.Others.Num()); }
						if (Cell.Windmill == INDEX_NONE && TypeId.StartsWith(TEXT("windmill"))) { Cell.Windmill = Cell.Others.Num(); }
					}
					(Kind != INDEX_NONE ? Cell.Village : Cell.Others).Add(FWbUiBuilding{ Pos, HalfX, HalfY, double(Type.height_m), Kind, TypeId, int32(Type.population), Z });
				}
			}
		}
		int32 OccN = 0;
		for (const FWbUiPlaceChunks::FCell& Cell : Pc.Cells) { VillageCount += Cell.Village.Num(); OccN += Cell.Occluders.Num(); }
		WS->Occluders.Reserve(OccN);
		for (const FWbUiPlaceChunks::FCell& Cell : Pc.Cells) { WS->Occluders.Append(Cell.Occluders); }
		UE_LOG(LogWb, Verbose, TEXT("LogWb: interface: places read %d of %d chunks again"), Redone, Cx * Cy);
	}
	TArray<const FBuilding*> StationBuildings;      // the station houses, found once rather than per station
	for (const FWbUiPlaceChunks::FCell& Cell : Pc.Cells) { for (const int32 i : Cell.StationBuildings) { StationBuildings.Add(&Cell.Others[i]); } }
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
		for (const FBuilding* Sb : StationBuildings)
		{
			const FBuilding& B = *Sb;
			const double Dd = FVector2D::DistSquared(B.Pos, Mid);
			if (Dd < BestD)
			{
				BestD = Dd; At = B.Pos;
				const double Z = B.Z;
				Anchor = Wb::ToUE(B.Pos.X, B.Pos.Y, Z + B.Height * RoofShare);
			}
		}
		for (const FBuilding* Sb : StationBuildings)
		{
			const FBuilding& B = *Sb;
			if (FVector2D::DistSquared(B.Pos, Mid) < 70.0 * 70.0)
			{
				const double Z = B.Z;
				AddBox(Thing, B.Pos, B.HalfX, B.HalfY, Z, Z + B.Height);
			}
		}
		Vm.Why.Subject = Vm.Name;
		M.Stations.Add(Vm);
		FWbUiPlace Place;
		Place.Thing = Thing; Place.Type = 1; Place.Key = Vm.Id; Place.Name = Vm.Name; Place.Anchor = Anchor; Place.MapPos = FVector2f(float(At.X), float(At.Y));
		WS->Places.Add(Place);
	}

	// ---- depots: one tile each, with the stub of track trains come out by ----
	for (const wb::DepotView& Dv : Ms.depots)
	{
		const uint32 Thing = ThingId(TEXT("depot"), Dv.id);
		const FVector2D Pos((Dv.x + 0.5) * 8.0, (Dv.y + 0.5) * 8.0);
		const double Z = Ground(Pos.X, Pos.Y);
		AddBox(Thing, Pos, 4.0, 4.0, Z - 0.3, Z + 6.0);
		FWbVmDepot Vm;
		Vm.Id = FString::Printf(TEXT("d%u"), Dv.id);
		Vm.SimId = Dv.id;
		Vm.Name = Dv.name.empty() ? FString::Printf(TEXT("Depot %d"), M.Depots.Num() + 1) : Str(Dv.name);
		Vm.Anchor = Wb::ToUE(Pos.X, Pos.Y, Z + 4.0);
		Vm.MapPos = FVector2f(float(Pos.X), float(Pos.Y));
		Vm.Mode = WbUiModeOf(Dv);
		M.Depots.Add(Vm);
		FWbUiPlace Place;
		Place.Thing = Thing; Place.Type = 4; Place.Key = Vm.Id; Place.Name = Vm.Name; Place.Anchor = Vm.Anchor; Place.MapPos = Vm.MapPos;
		WS->Places.Add(Place);
	}
	// Night 3: an airport sells aircraft into its hangar (cmd::buy_aircraft(line, station)): the air mode's "depot" is the
	// airport's station.
	for (const wb::present::AirportView& Av : S.airports)
	{
		FWbVmDepot Vm;
		Vm.Id = FString::Printf(TEXT("a%u"), Av.station);
		Vm.SimId = Av.station;
		Vm.Mode = 3;
		Vm.Name = TEXT("Airport");
		for (const wb::StationView& Sv : Ms.stations) { if (Sv.id == Av.station) { Vm.Name = Str(Sv.name) + TEXT(" airport"); } }
		const FVector2D Pos((Av.x0 + Av.w * 0.5) * 8.0, (Av.y0 + Av.h * 0.5) * 8.0);
		Vm.Anchor = Wb::ToUE(Pos.X, Pos.Y, Ground(Pos.X, Pos.Y) + 4.0);
		Vm.MapPos = FVector2f(float(Pos.X), float(Pos.Y));
		M.Depots.Add(Vm);
	}

	// ---- industries (slice 2): where they stand, their names; what they make comes with every snapshot ----
	M.Industries.Reset();
	for (const wb::IndustryView& Iv : Ms.industries)
	{
		if (Iv.type >= Content.industries.size()) { continue; }
		const wb::IndustryType& It = Content.industries[Iv.type];
		const uint32 Thing = ThingId(TEXT("industry"), Iv.id);
		const FVector2D Pos((Iv.x + It.fp_w * 0.5) * 8.0, (Iv.y + It.fp_h * 0.5) * 8.0);
		const double Z = Ground(Pos.X, Pos.Y);      // the levelled yard, as the land under it is drawn
		AddBox(Thing, Pos, It.fp_w * 4.0, It.fp_h * 4.0, Z - 0.3, Z + 14.0);
		FWbVmIndustry Vm;
		Vm.Id = FString::Printf(TEXT("i%u"), Iv.id);
		Vm.SimId = Iv.id;
		Vm.Name = Str(Iv.name);
		Vm.TypeName = Str(It.name);
		Vm.Kind = int32(It.kind);
		Vm.MapPos = FVector2f(float(Pos.X), float(Pos.Y));
		if (Iv.town != wb::kNoId) { Vm.Town = FString::Printf(TEXT("w%u"), Iv.town); }
		auto Unit = [&](int32 Cargo) { return Cargo >= 0 && Cargo < int32(Content.cargo.size()) && Str(Content.cargo[Cargo].unit) == TEXT("tonne") ? FString(TEXT("t")) : FString(); };
		auto CargoName = [&](int32 Cargo) { return Cargo >= 0 && Cargo < int32(Content.cargo.size()) ? Str(Content.cargo[Cargo].name).ToLower() : FString(); };
		if (It.kind == wb::IndustryKind::Processing && It.inputs.size() > 0 && It.outputs.size() > 0)
		{
			Vm.Recipe = FString::Printf(TEXT("%d %s of %s from %d %s of %s, up to %d times a month"), It.outputs[0].amount, *Unit(It.outputs[0].cargo), *CargoName(It.outputs[0].cargo),
				It.inputs[0].amount, *Unit(It.inputs[0].cargo), *CargoName(It.inputs[0].cargo), It.capacity);
		}
		M.Industries.Add(Vm);
		FWbUiPlace Place;
		Place.Thing = Thing; Place.Type = 5; Place.Key = Vm.Id; Place.Name = Vm.Name;
		Place.Anchor = Wb::ToUE(Pos.X, Pos.Y, Z + 10.0); Place.MapPos = Vm.MapPos;
		WS->Places.Add(Place);
	}

	// ---- towns: the simulation's own (their people, houses and what they offer come with every snapshot) ----
	TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_BuildPlaces_Towns);
	// Each house to its nearest town within 320 m (towns by 256 m cell, so only the near ones are asked), per chunk, kept
	// until the chunk or the towns change; with it the house's pick box and, per town, its house nearest the centre.
	TMap<wb::u32, FWbUiPlaceChunks::FNear> TownNear;
	{
		uint32 TownsKey = uint32(S.towns.size()) * 2654435761u;
		for (const wb::TownStatus& Ts : S.towns) { TownsKey = HashCombine(TownsKey, HashCombine(Ts.id, HashCombine(uint32(Ts.cx), uint32(Ts.cy)))); }
		TMap<int64, TArray<int32>> TownCells;
		auto CellKey = [](double X, double Y) { return (int64(FMath::FloorToInt32(X / 256.0)) << 32) ^ int64(uint32(FMath::FloorToInt32(Y / 256.0))); };
		for (int32 t = 0; t < int32(S.towns.size()); ++t) { TownCells.FindOrAdd(CellKey((S.towns[t].cx + 0.5) * 8.0, (S.towns[t].cy + 0.5) * 8.0)).Add(t); }
		int32 BoxN = 0;
		for (FWbUiPlaceChunks::FCell& Cell : Pc.Cells)
		{
			if (!Cell.bTownsDone || Cell.TownsKey != TownsKey)
			{
				Cell.bTownsDone = true; Cell.TownsKey = TownsKey;
				Cell.TownBoxes.Reset(); Cell.Nears.Reset();
				for (const TArray<FBuilding>* List : { &Cell.Village, &Cell.Others })
				{
					for (const FBuilding& B : *List)
					{
						if (B.People <= 0 && B.Kind == INDEX_NONE) { continue; }
						int32 BestTown = INDEX_NONE;
						double BestDd = 320.0 * 320.0;
						for (int32 dy = -2; dy <= 2; ++dy)
						{
							for (int32 dx = -2; dx <= 2; ++dx)
							{
								const TArray<int32>* NearTowns = TownCells.Find(CellKey(B.Pos.X + dx * 256.0, B.Pos.Y + dy * 256.0));
								if (!NearTowns) { continue; }
								for (const int32 t : *NearTowns)
								{
									const double Dd = FVector2D::DistSquared(B.Pos, FVector2D((S.towns[t].cx + 0.5) * 8.0, (S.towns[t].cy + 0.5) * 8.0));
									if (Dd < BestDd) { BestDd = Dd; BestTown = t; }
								}
							}
						}
						if (BestTown == INDEX_NONE) { continue; }
						const wb::u32 Tid = S.towns[BestTown].id;
						FWbUiPickBox Box;
						Box.Thing = ThingId(TEXT("town"), Tid);
						Box.C = Wb::ToUE(B.Pos.X, B.Pos.Y, B.Z + B.Height * 0.5);
						Box.Ax = FVector(1, 0, 0); Box.Ay = FVector(0, 1, 0); Box.Az = FVector(0, 0, 1);
						Box.Half = FVector(B.HalfX * 100.0, B.HalfY * 100.0, B.Height * 50.0);
						Cell.TownBoxes.Add(Box);
						if (B.Kind != 5)
						{
							FWbUiPlaceChunks::FNear* Have = Cell.Nears.FindByPredicate([&](const FWbUiPlaceChunks::FNear& Nr) { return Nr.Town == Tid; });
							if (!Have) { Have = &Cell.Nears.AddDefaulted_GetRef(); Have->Town = Tid; Have->Dd = 1e30; }
							if (BestDd < Have->Dd) { Have->Dd = BestDd; Have->Pos = B.Pos; Have->Height = B.Height; }
						}
					}
				}
			}
			BoxN += Cell.TownBoxes.Num();
			for (const FWbUiPlaceChunks::FNear& Nr : Cell.Nears)
			{
				FWbUiPlaceChunks::FNear* Have = TownNear.Find(Nr.Town);
				if (!Have || Nr.Dd < Have->Dd) { TownNear.Add(Nr.Town, Nr); }
			}
		}
		WS->StaticBoxes.Reserve(WS->StaticBoxes.Num() + BoxN);
		for (const FWbUiPlaceChunks::FCell& Cell : Pc.Cells) { WS->StaticBoxes.Append(Cell.TownBoxes); }
	}
	for (const wb::TownStatus& Ts : S.towns)
	{
		const uint32 Thing = ThingId(TEXT("town"), Ts.id);
		const FVector2D Centre((Ts.cx + 0.5) * 8.0, (Ts.cy + 0.5) * 8.0);
		FWbVmTown Town;
		Town.bReal = true;
		Town.Id = FString::Printf(TEXT("w%u"), Ts.id);
		Town.Name = Str(Ts.name);
		// A house belongs to the nearest town (within 40 tiles, as the simulation counts them): pointing at it is pointing
		// at its town (the boxes above). The name stands on the roof nearest the centre.
		const FWbUiPlaceChunks::FNear* Near = TownNear.Find(Ts.id);
		for (const wb::StationView& St : Ms.stations) { if (St.town == Ts.id) { Town.Stations.Add(FString::Printf(TEXT("s%u"), St.id)); } }
		M.Towns.Add(Town);
		FWbUiPlace Place;
		Place.Thing = Thing; Place.Type = 0; Place.Key = Town.Id; Place.Name = Town.Name;
		// The name stands on the roof nearest the town's centre; on the centre itself where nothing is built yet.
		const FVector2D At = Near && Near->Dd < 160.0 * 160.0 ? Near->Pos : Centre;
		Place.Anchor = Wb::ToUE(At.X, At.Y, Ground(At.X, At.Y) + (At == Centre ? 2.0 : Near->Height * RoofShare));
		Place.MapPos = FVector2f(float(At.X), float(At.Y));
		WS->Places.Add(Place);
	}

	// The village's houses as one list, only for a map without towns (a small one: the diorama), which names and opens on them.
	TArray<FBuilding> Village;
	if (S.towns.empty()) { for (const FWbUiPlaceChunks::FCell& Cell : Pc.Cells) { Village.Append(Cell.Village); } }

	// ---- where a new game opens: the largest town; without published towns, the thickest cluster of houses ----
	{
		WS->bHaveMainPlace = false;
		uint32 MostPeople = 0;
		for (const wb::TownStatus& Ts : S.towns)
		{
			if (!WS->bHaveMainPlace || Ts.population > MostPeople) { MostPeople = Ts.population; WS->MainPlace = FVector2D((Ts.cx + 0.5) * 8.0, (Ts.cy + 0.5) * 8.0); WS->bHaveMainPlace = true; }
		}
		if (!WS->bHaveMainPlace && Village.Num() > 0)
		{
			TMap<int32, int32> Cells;      // 256 m cells
			int32 BestCell = 0, BestCount = 0;
			for (const FBuilding& B : Village)
			{
				const int32 Cell = int32(B.Pos.X / 256.0) + 1000 * int32(B.Pos.Y / 256.0);
				const int32 N = ++Cells.FindOrAdd(Cell);
				if (N > BestCount) { BestCount = N; BestCell = Cell; }
			}
			const FVector2D Mid((BestCell % 1000 + 0.5) * 256.0, (BestCell / 1000 + 0.5) * 256.0);
			FVector2D Sum(0.0, 0.0);
			int32 N = 0;
			for (const FBuilding& B : Village) { if (FVector2D::DistSquared(B.Pos, Mid) < 260.0 * 260.0) { Sum += B.Pos; ++N; } }
			if (N > 0) { WS->MainPlace = Sum / double(N); WS->bHaveMainPlace = true; }
		}
	}

	// ---- a map without towns (the M1 diorama): the map's name over the village's buildings ----
	if (S.towns.empty() && Village.Num() > 0)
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
			const double Z = B.Z;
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
	for (const FWbUiPlaceChunks::FCell& Cell : Pc.Cells)
	{
		if (Cell.Windmill != INDEX_NONE)
		{
			const FBuilding& B = Cell.Others[Cell.Windmill];
			FWbUiPlace Place;
			Place.Thing = ThingId(TEXT("landmark"), 0); Place.Type = 3; Place.Key = TEXT("mill"); Place.Name = TEXT("Windmill");
			Place.Anchor = Wb::ToUE(B.Pos.X, B.Pos.Y, B.Z + B.Height * RoofShare);
			Place.MapPos = FVector2f(float(B.Pos.X), float(B.Pos.Y));
			WS->Places.Add(Place);
			break;
		}
	}

	// ---- the mini-map picture: the simulation's map, north up, four pixels to a tile ----
	// Night 3: drawn again when the track changes, else at most every 60 s on a big map (every 5 s on a county).
	const bool bBigMap = Map.width() > 1024;
	if ((!WS->MiniTexture.IsValid() || Ms.track_revision != WS->MiniTrackRev || FPlatformTime::Seconds() - WS->MiniAt > (bBigMap ? 60.0 : 5.0)) && !WS->MiniJob.IsValid())
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(WbUi_BuildPlaces_MiniMap);
		WS->MiniTrackRev = Ms.track_revision; WS->MiniAt = FPlatformTime::Seconds();
		TSharedPtr<FWbUiWorldState::FMiniJob, ESPMode::ThreadSafe> Job = MakeShared<FWbUiWorldState::FMiniJob, ESPMode::ThreadSafe>();
		WS->MiniJob = Job;
		const std::shared_ptr<const wb::MapSnapshot> MapKeep = S.map;      // the snapshot lives as long as the worker reads it
		TArray<FVector2D> VillageAt, OthersAt;
		VillageAt.Reserve(VillageCount);
		for (const FWbUiPlaceChunks::FCell& Cell : Pc.Cells) { for (const FBuilding& B : Cell.Village) { VillageAt.Add(B.Pos); } for (const FBuilding& B : Cell.Others) { OthersAt.Add(B.Pos); } }
		Async(EAsyncExecution::ThreadPool, [Job, MapKeep, VillageAt = MoveTemp(VillageAt), OthersAt = MoveTemp(OthersAt)]() { WbUiDrawMini(*MapKeep, VillageAt, OthersAt, *Job); });
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: interface: %d places on the map (%d stations, %d village buildings), %d pick boxes, %d occluders, built in %.1f ms"), WS->Places.Num(), M.Stations.Num(), VillageCount, WS->StaticBoxes.Num(), WS->Occluders.Num(), (FPlatformTime::Seconds() - BuildStart) * 1000.0);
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
	M.Clock.EraName.Reset();
	if (Ui->AvailableFrom.Num() == 0 && S.map && S.map->content) { for (const auto& Av : S.map->content->available) { Ui->AvailableFrom.Add(Str(Av.first), Av.second); } }
	if (S.map && S.map->content && S.era >= 0 && S.era < int32(S.map->content->eras.size())) { M.Clock.EraName = Str(S.map->content->eras[S.era].name); }
	for (int32 i = 0; i < wb::kMaxCompanies; ++i)
	{
		const wb::CompanyView& C = S.companies[i];
		if (!C.active) { continue; }
		if (!C.name.empty()) { M.Company.Name = Str(C.name); }
		if (!C.unlimited) { M.Company.Balance = C.money; }
		// A sandbox company keeps no accounts: in the running game the top bar then shows no money at all.
		// Night 5: the month's result is read with the books (8 a second);
		// zeroing it here, every frame, made the green note under the balance blink on and off.
		if (Mode == 2) { M.Company.bMoneyKnown = !C.unlimited; }
		break;
	}
}

namespace
{
	/** The simulation's reason as a sentence a player reads. */
	/** The core's sentence for a plan's first problem, with its numbers ("The ground here is 5 m below the track ..."). */
	FString ProblemText(const wb::Plan& Plan)
	{
		if (Plan.problems.empty()) { return FString(); }
		if (Plan.problems[0].code == wb::Err::NotImplemented) { return TEXT("The game cannot do this yet."); }
		FString Text = UTF8_TO_TCHAR(FWbUiSimHost::WhyProblem(Plan.problems[0]).c_str());
		Text.ReplaceInline(TEXT("\u00A4"), TEXT("\u00A3"));      // the interface's money is pounds
		return Text;
	}
	FString Sentence(wb::Err Code)
	{
		if (Code == wb::Err::NotImplemented) { return TEXT("The game cannot do this yet."); }
		if (Code == wb::Err::NotEnoughMoney) { return TEXT("There is not enough money for this."); }
		// Undo's refusals, as the player reads them on the undo key.
		if (Code == wb::Err::NothingToUndo) { return TEXT("Nothing to undo."); }
		if (Code == wb::Err::UndoChanged) { return TEXT("Something was built or changed there since: undo that first."); }
		if (Code == wb::Err::TrainInTheWay) { return TEXT("A train stands on that track: move it first."); }
		if (Code == wb::Err::LineCallsHere) { return TEXT("A line still calls at that station: take it off the line first."); }
		if (Code == wb::Err::NotConnected) { return TEXT("No track leads to a depot from there."); }
		FString Text = UTF8_TO_TCHAR(FWbUiSimHost::ErrText(Code));
		return Text.Left(1).ToUpper() + Text.Mid(1) + TEXT(".");
	}
}

void UWbUiSubsystem::ApplyReal(const wb::Snapshot& S)
{
	ApplyLapAt = FPlatformTime::Cycles64(); ApplyLapName = TEXT("Start");
	FWbUiModel& M = Ui->Model;
	M.SpeedUnit = Ui->Set.Units == 1 ? TEXT("mph") : TEXT("km/h");
	const wb::MapSnapshot& Ms = *S.map;
	const wb::Content* Content = Ms.content.get();
	if (!M.bFromSimulation)
	{
		M.bFromSimulation = true;
		M.StandIns.Reset();
		M.StandIns.Add(TEXT("from the simulation: date, season, speed; the company's money and its books by month; lines (stops, train design, trains, income and running cost by month, passengers carried); trains (state, why it waits, next stop, speed, load, income, cost); stations (waiting, rating, accepted, last month's traffic); towns (people, houses, offered and carried); depots; the roster with its prices; the mini-map"));
		M.StandIns.Add(TEXT("named by the interface: \"Train N\" and \"Line N\" until the player names them; a line's colour (the simulation keeps none)"));
		M.StandIns.Add(TEXT("not shown because the simulation keeps none: reliability, age, a train's history by year, goals, loans"));
		M.Lines.Reset(); M.Vehicles.Reset(); M.Labels.Reset();
		M.Callout = FWbVmCallout();
		M.Goal = FWbVmGoal();
		// The build bar holds what the game can do, in bar order (digits), and the three windows that are real.
		M.Tools.Reset(); M.Panels.Reset();
		auto Tool = [](const TCHAR* Id, const TCHAR* Key, const TCHAR* Name, const TCHAR* Desc, const TCHAR* Unit, int64 Price)
		{
			FWbVmTool T;
			T.Id = Id; T.Icon = Id; T.Key = Key; T.Name = Name; T.Desc = Desc; T.Unit = Unit; T.Price = Price;
			return T;
		};
		// >>> ui (night 3): the build bar by mode. Each mode's tools take the digits 1, 2, 3 ... in this order; land (9) and
		// remove (0) are in every mode. The ids are the world's (AWbBuild::OnUiTool); a tool the world cannot build yet is
		// not on the bar (bReady, refreshed by UWbUiSubsystem from AWbBuild::SupportsTool).
		auto Add = [&M, &Tool](const TCHAR* Mode, const TCHAR* Id, const TCHAR* Name, const TCHAR* Desc, const TCHAR* Unit, int64 Price, const TCHAR* Icon = nullptr)
		{
			M.Tools.Add(Tool(Id, TEXT(""), Name, Desc, Unit, Price));
			M.Tools.Last().Mode = Mode;
			if (Icon) { M.Tools.Last().Icon = Icon; }
			return &M.Tools.Last();
		};
		auto Opt = [&M](const TCHAR* Icon, const TCHAR* Name, const TCHAR* Desc) { M.Tools.Last().Options.Add({ Icon, Name, Desc }); };
		// ---- rail ----
		Add(TEXT("rail"), TEXT("track"), TEXT("Track"), TEXT("Drag to lay track. Banks, cuttings, bridges and tunnels are added where the land needs them."), TEXT("tile"), wb::balance::kPriceStraight);
		// the two shapes a dragged route can take, and the level line (AWbBuild::OnUiTool reads the index; the core's bend_late
		// is "the slant first"); the guideway is its fifth option in the world, a tool of its own on the bar
		Opt(TEXT("track"), TEXT("Straight first"), TEXT("The route runs straight on, then slants across to the pointer."));
		Opt(TEXT("track"), TEXT("Slant first"), TEXT("The route slants across at once, then runs straight to the pointer."));
		Opt(TEXT("track"), TEXT("Find a way"), TEXT("The route goes round houses, works and stations, and crosses roads square."));
		// quality pass: keeping level is the height setting now (E, docs/ui/building.md 3.3), not two more shapes
		Add(TEXT("rail"), TEXT("station"), TEXT("Station"), TEXT("Drag beside a town to build platforms. A station serves the houses within 12 tiles."), TEXT("platform tile"), wb::balance::kPricePlatformTile);
		Add(TEXT("rail"), TEXT("depot"), TEXT("Depot"), TEXT("Click beside the track to build a depot. Trains are bought there."), TEXT("depot"), wb::balance::kPriceDepot);
		Add(TEXT("rail"), TEXT("signals"), TEXT("Signals"), TEXT("Click track to set a signal where a train may wait; click again to take it away. Drag along track for one every few tiles."), TEXT("signal"), 60);
		Opt(TEXT("signals"), TEXT("One way"), TEXT("Each signal faces trains running the way you point: the track becomes one-way."));
		Opt(TEXT("signals"), TEXT("Both ways"), TEXT("A pair of signals, one for each direction: the track stays open both ways."));
		Add(TEXT("rail"), TEXT("upgrade"), TEXT("Upgrade"), TEXT("Drag along track to wire it for electric trains or relay it for high speed. Old track keeps working meanwhile."), TEXT("tile"), 120, TEXT("electric"));
		Opt(TEXT("electric"), TEXT("Wires"), TEXT("Overhead wires: electric trains can run here (from 1895)."));
		Opt(TEXT("fastest"), TEXT("High speed"), TEXT("Relaid for high speed, wired too: up to 300 km/h (from 1964)."));
		Opt(TEXT("undo"), TEXT("Take back"), TEXT("Back to plain track: a fifth of the difference is paid back."));
		Add(TEXT("rail"), TEXT("guideway"), TEXT("Guideway"), TEXT("Drag to lay a maglev guideway on pylons, about 9 m up, over roads, track and buildings. It turns only on wide curves, from 400 m, and never joins ordinary track. From 2008."), TEXT("tile"), 320, TEXT("maglev"));
		// ---- road (docs/core/api.md 20.2) ----
		Add(TEXT("road"), TEXT("road"), TEXT("Road"), TEXT("Drag from where it starts to where it goes: it finds its way round houses and water, with bridges where it must, and joins the towns' streets. Your buses and lorries use both."), TEXT("tile"), 0, TEXT("road_piece"));
		Opt(TEXT("road_piece"), TEXT("Street"), TEXT("A street: what towns build, fine for buses and lorries."));
		Opt(TEXT("road"), TEXT("Main road"), TEXT("A wider main road between towns."));
		Add(TEXT("road"), TEXT("road.stop"), TEXT("Bus stop"), TEXT("Click near a road: a stop goes onto the nearest straight road, a bay opens onto the road beside it. It joins a station within reach, or starts one."), TEXT("stop"), 0, TEXT("bus_stop_b"));
		Opt(TEXT("road_piece"), TEXT("On the road"), TEXT("Buses stop on the road itself: it must be straight there."));
		Opt(TEXT("station_parts"), TEXT("Bay"), TEXT("A bay beside the road, opening onto it: buses pull in out of the way."));
		Add(TEXT("road"), TEXT("road.bay"), TEXT("Lorry stop"), TEXT("Click near a road: a lorry stop goes onto the nearest straight road, a loading bay opens onto the road beside it. Lorries load and unload cargo there."), TEXT("stop"), 0, TEXT("lorry_bay_b"));
		Opt(TEXT("road_piece"), TEXT("On the road"), TEXT("Lorries stop on the road itself: it must be straight there."));
		Opt(TEXT("station_parts"), TEXT("Bay"), TEXT("A loading bay beside the road, opening onto it."));
		Add(TEXT("road"), TEXT("road.depot"), TEXT("Road depot"), TEXT("Click beside a road to build a depot opening onto it. Buses and lorries are bought there."), TEXT("depot"), 0, TEXT("road_depot"));
		// ---- water (docs/core/api.md 22) ----
		Add(TEXT("water"), TEXT("water.canal"), TEXT("Canal"), TEXT("Drag to dig a canal, straight or with one corner. Ships sail on rivers, canals and the sea."), TEXT("tile"), 450, TEXT("canal"));
		Add(TEXT("water"), TEXT("water.lock"), TEXT("Lock"), TEXT("Click a canal or river where the land rises: the lock goes through or next to that tile and lifts ships from one level to the next."), TEXT("lock"), 2500, TEXT("canal_lock_b"));
		Add(TEXT("water"), TEXT("water.quay"), TEXT("Quay"), TEXT("Drag along a shore, 1 to 8 tiles, its front to the water: ships stop here to load and unload. It joins a station within reach, or starts one. Ships are bought at a shipyard, not here."), TEXT("quay tile"), 0, TEXT("dock"));
		Add(TEXT("water"), TEXT("water.shipyard"), TEXT("Shipyard"), TEXT("Click on the shore: ships are bought and kept here and come back for repairs. They load and unload at quays."), TEXT("shipyard"), 0, TEXT("ship_depot"));
		// ---- air ----
		Add(TEXT("air"), TEXT("air.airport"), TEXT("Airport"), TEXT("Click on open, level land to build an airport. Aircraft are bought at its hangar (click the airport, or press V) and fly between airports."), TEXT("airport"), 0, TEXT("airport"));
		// ---- in every mode ----
		Add(TEXT("shared"), TEXT("land"), TEXT("Land"), TEXT("Click a corner of the land to raise or lower it, or draw over the land. Track keeps its level: its banks and cuttings grow."), TEXT("corner-metre"), 150, TEXT("raise_land"));
		Opt(TEXT("raise_land"), TEXT("Raise"), TEXT("Raise a corner of the land a metre."));
		Opt(TEXT("lower_land"), TEXT("Lower"), TEXT("Lower a corner of the land a metre."));
		Opt(TEXT("raise_land"), TEXT("Raise a tile"), TEXT("Raise the four corners of a tile a metre."));
		Opt(TEXT("lower_land"), TEXT("Lower a tile"), TEXT("Lower the four corners of a tile a metre."));
		Add(TEXT("shared"), TEXT("remove"), TEXT("Remove"), TEXT("Drag along what you built to take it up: a drag that starts on track takes track, one on a road takes the road. A fifth of its price comes back."), TEXT(""), 0, TEXT("remove"));
		static const TCHAR* const Coming[] = { TEXT("road"), TEXT("water"), TEXT("air") };
		for (FWbVmTool& T : M.Tools)
		{
			for (const TCHAR* C : Coming) { if (T.Mode == C) { T.bReady = false; } }
		}
		M.Panels.Add(Tool(TEXT("vehicles"), TEXT("V"), TEXT("Buy a train"), TEXT("Put a train together in a depot and buy it."), TEXT(""), 0));
		M.Panels.Add(Tool(TEXT("lines"), TEXT("L"), TEXT("Lines"), TEXT("Every line with its trains, how full they run and what they earn."), TEXT(""), 0));
		M.Panels.Add(Tool(TEXT("finances"), TEXT("B"), TEXT("Finances"), TEXT("What came in and what went out, this month and last."), TEXT(""), 0));
		M.Panels.Add(Tool(TEXT("demand"), TEXT("N"), TEXT("Demand"), TEXT("Who would travel where: an arc from each town to each town people want to reach, bright where your lines carry them, faint where nobody does yet."), TEXT(""), 0));
		M.StandIns.Add(TEXT("the demand overlay: an estimate by the interface (bigger and nearer towns more) until the simulation's flows land (docs/core/api.md 19.3)"));
		M.Stock.Reset();
		// <<< ui
	}
	if (M.Stock.Num() == 0 && Content)
	{
		// What can be bought: engines and tenders, and whatever carries a cargo the game moves (passengers, mail).
		for (int32 i = 0; i < int32(Content->vehicles.size()); ++i)
		{
			const wb::VehicleType& Vt = Content->vehicles[i];
			const bool bEngine = Vt.role == wb::VehicleRole::Loco, bTender = Vt.role == wb::VehicleRole::Tender;
			const bool bCarries = Vt.capacity > 0 && Vt.cargo >= 0 && Vt.cargo < int32(Content->cargo.size());
			if (!bEngine && !bTender && !bCarries) { continue; }
			FWbVmStock St;
			St.Type = i; St.Id = Str(Vt.id); St.Name = Str(Vt.name);
			St.Role = bEngine ? TEXT("engine") : bTender ? TEXT("tender") : Vt.cargo == Content->passengers ? TEXT("coach") : Vt.cargo == Content->mail ? TEXT("van") : TEXT("wagon");
			St.Price = Vt.price; St.Running = Vt.running_cost;
			St.LengthMm = Vt.length_mm;
			St.TopSpeed = FMath::RoundToInt(double(Vt.max_speed_mm_s) / 1000.0 * SpeedPerMs());
			St.PowerKw = FMath::RoundToInt(double(Vt.power_w) / 1000.0);
			St.bCanLead = Vt.cab != 0; St.bTender = bTender;
			St.bNeedsTender = bEngine && Vt.cab == 1;
			St.TenderId = Str(Vt.tender); St.Duty = Str(Vt.duty); St.Maker = Str(Vt.maker); St.Successor = Str(Vt.successor);
			St.YearFrom = Vt.year_from; St.YearTo = Vt.year_to; St.LifeYears = Vt.life_years; St.Reliability = Vt.reliability; St.Needs = Vt.needs;
			static const TCHAR* Tractions[] = { TEXT(""), TEXT("steam"), TEXT("diesel"), TEXT("electric"), TEXT("maglev") };
			St.Traction = Vt.traction < 5 ? Tractions[Vt.traction] : TEXT("");
			St.Mode = WbUiModeOf(Vt);
			// Night 3: what it needs where it goes (docs/core/api.md 21.3, 22.7).
			if (Vt.waters > 0)
			{
				static const TCHAR* const Waters[4] = { TEXT(""), TEXT("canals, rivers and the sea"), TEXT("rivers and the sea, too wide for canals"), TEXT("the sea only") };
				St.NeedsText = FString::Printf(TEXT("%s · beam %.1f m"), Waters[FMath::Min<int32>(Vt.waters, 3)], Vt.beam_mm / 1000.0);
			}
			else if (Vt.is_aircraft())
			{
				St.NeedsText = FString::Printf(TEXT("needs a %srunway of %d tiles"), Vt.air.runway_surface == 1 ? TEXT("paved ") : TEXT(""), int32(Vt.air.runway_tiles));
			}
			if (bCarries)
			{
				const wb::CargoType& Ct = Content->cargo[Vt.cargo];
				St.Cargo = Str(Ct.id); St.CargoName = Str(Ct.name); St.Unit = Str(Ct.unit); St.Capacity = Vt.capacity;
			}
			M.Stock.Add(St);
		}
		// Night 3: the airport tool's options are the airports the content offers (docs/core/api.md 21.1), in content
		// order: the world reads the option as the layout's index.
		for (FWbVmTool& T : M.Tools)
		{
			if (T.Id != TEXT("air.airport")) { continue; }
			T.Options.Reset();
			for (int32 a = 0; a < int32(Content->airports.size()) && a < 5; ++a)
			{
				const wb::AirportLayout& Al = Content->airports[a];
				static const TCHAR* const Surfaces[3] = { TEXT("grass"), TEXT("paved"), TEXT("jet") };
				T.Options.Add({ a == 0 ? TEXT("airfield") : TEXT("airport"), Str(Al.name),
					FString::Printf(TEXT("%d by %d tiles, a %s runway of %d tiles, from %d. %s."), int32(Al.w), int32(Al.h), Surfaces[FMath::Min<int32>(Al.surface, 2)], int32(Al.rw_len), Al.year_from, *WbFmt::Money(Al.price)), int32(Al.year_from) });
			}
		}
	}
	// Quality pass: the stations by id once per reading (was a search per call, twice per train).
	TMap<wb::u32, int32> StationAt;
	StationAt.Reserve(int32(Ms.stations.size()));
	for (int32 Si = 0; Si < int32(Ms.stations.size()); ++Si) { StationAt.Add(Ms.stations[Si].id, Si); }
	auto StationName = [&](wb::u32 Id) { const int32* Si = StationAt.Find(Id); return Si ? Str(Ms.stations[*Si].name) : FString(); };
	// The least kind of track at a line's stations, and an engine's replacement on it: worked out once per line and per
	// (engine, track) in a reading, not per train.
	TMap<FString, uint8> LineTrack;
	TMap<uint64, TPair<int32, FString>> Replacement;

	ApplyLap(TEXT("Books"));
	// ---- the company and its books ----
	for (int32 i = 0; i < wb::kMaxCompanies; ++i)
	{
		const wb::CompanyView& C = S.companies[i];
		if (!C.active) { continue; }
		WS->Company = uint8(i);
		auto Books = [](const wb::Books& B) { FWbVmBooks Out; Out.Income = B.income; Out.Construction = B.construction; Out.Vehicles = B.vehicles; Out.Running = B.running; Out.Upkeep = B.upkeep; return Out; };
		M.Company.Month = Books(C.month); M.Company.LastMonth = Books(C.last_month); M.Company.Total = Books(C.total);
		M.Company.EconomyMonth = int32(S.economy_month);
		M.Company.YearChange = M.Company.Month.Result();      // beside the balance: this month's result so far
		M.Company.MonthFrac = float(S.month_tick) / float(wb::balance::kMonthTicks);
		break;
	}

	ApplyLap(TEXT("Lines"));
	// ---- lines ----
	TArray<FWbVmLine> Lines;
	for (int32 i = 0; i < int32(Ms.lines.size()); ++i)
	{
		const wb::LineView& Lv = Ms.lines[i];
		if (!WS->LineNumber.Contains(Lv.id))
		{
			static const int32 Colours[8] = { 1, 5, 9, 13, 3, 7, 11, 15 };     // the design system's sixteen, spread so that neighbours differ
			WS->LineNumber.Add(Lv.id, ++WS->LinesSeen);
			if (!WS->LineColour.Contains(Lv.id)) { WS->LineColour.Add(Lv.id, Colours[(WS->LinesSeen - 1) % 8]); }
		}
		FWbVmLine L;
		L.bReal = true;
		L.SimId = Lv.id;
		L.Id = FString::Printf(TEXT("l%u"), Lv.id);
		// Until the player names it, a line is "Line N" (the simulation's own default is a bare "Line").
		L.Name = Lv.name.empty() || Lv.name == "Line" ? FString::Printf(TEXT("Line %d"), WS->LineNumber[Lv.id]) : Str(Lv.name);
		L.Code = FString::FromInt(WS->LineNumber[Lv.id]);
		static const TCHAR* const LineModes[4] = { TEXT("rail"), TEXT("road"), TEXT("water"), TEXT("air") };
		L.Mode = LineModes[FMath::Min<int32>(WbUiModeOf(Lv), 3)];      // night 3: a line is of one mode
		L.Colour = WS->LineColour[Lv.id];
		for (const wb::LineStop& Stop : Lv.stops)
		{
			const FString Name = StationName(Stop.station);
			L.Stops.Add(Name.IsEmpty() ? FString(TEXT("Station")) : Name);
			L.StopIds.Add(FString::Printf(TEXT("s%u"), Stop.station));
			const int32 Seconds = FMath::RoundToInt(double(Stop.dwell_ticks) / 30.0);
			L.StopNotes.Add(Seconds > 0 ? FString::Printf(TEXT("Waits %d seconds"), Seconds) : FString(TEXT("Loads and goes")));
		}
		for (wb::u16 Type : Lv.consist) { L.Consist.Add(int32(Type)); }
		L.bFiguresKnown = i < int32(S.lines.size());
		if (L.bFiguresKnown)
		{
			const wb::LineStatus& Ls = S.lines[i];
			L.Income = Ls.income_month; L.IncomeLast = Ls.income_last_month; L.Cost = Ls.cost_month; L.CostLast = Ls.cost_last_month;
			L.Profit = L.Income - L.Cost;
			if (Content && Content->passengers >= 0 && Content->passengers < int32(Ls.carried_last_month.size())) { L.CarriedLast = int32(Ls.carried_last_month[Content->passengers]); }
		}
		Lines.Add(L);
	}
	auto LineOf = [&Lines](wb::u32 Id) -> FWbVmLine* { for (FWbVmLine& L : Lines) { if (L.SimId == Id) { return &L; } } return nullptr; };

	ApplyLap(TEXT("Stations"));
	// ---- stations: what waits, how they are rated ----
	for (int32 i = 0; i < M.Stations.Num(); ++i)
	{
		FWbVmStation& St = M.Stations[i];
		St.AtPlatform.Reset(); St.Lines.Reset(); St.Cargo.Reset();
		const wb::u32 SimId = wb::u32(FCString::Atoi(*St.Id.Mid(1)));
		for (const FWbVmLine& L : Lines) { if (L.StopIds.Contains(St.Id)) { St.Lines.AddUnique(L.Id); } }
		for (int32 k = 0; k < int32(Ms.stations.size()); ++k)
		{
			if (Ms.stations[k].id != SimId) { continue; }
			St.Name = Str(Ms.stations[k].name);
			if (Ms.stations[k].town != wb::kNoId) { St.Town = FString::Printf(TEXT("w%u"), Ms.stations[k].town); }
			WbUiPartsOf(Ms.stations[k], St.Parts);
			if (k >= int32(S.stations.size()) || !Content) { break; }
			const wb::StationStatus& Ss = S.stations[k];
			for (int32 c = 0; c < int32(Ss.cargo.size()) && c < int32(Content->cargo.size()); ++c)
			{
				const wb::CargoStatus& Cs = Ss.cargo[c];
				const wb::CargoType& Ct = Content->cargo[c];
				// Passengers and mail always; goods once a train collects them here, they are taken here, or they moved.
				const bool bGoods = c != Content->passengers && c != Content->mail;
				if (bGoods && !Cs.active && !Cs.accepted && Cs.accept_points == 0 && Cs.waiting == 0 && Cs.loaded_last_month + Cs.delivered_last_month == 0) { continue; }
				FWbVmStationCargo Row;
				Row.Cargo = Str(Ct.id); Row.Name = Str(Ct.name); Row.Unit = Str(Ct.unit);
				Row.Waiting = int32(Cs.waiting);
				Row.bActive = Cs.active; Row.bAccepted = Cs.accepted; Row.AcceptPoints = Cs.accept_points;
				Row.Rating = Cs.active ? FMath::RoundToInt(Cs.rating / 10.0f) : -1;
				Row.LoadedLast = int32(Cs.loaded_last_month); Row.DeliveredLast = int32(Cs.delivered_last_month); Row.LostLast = int32(Cs.lost_last_month);
				// Night 3: what waits, by where it goes and where it next gets off, with the core's sentence for each.
				Row.TransferredLast = int32(Cs.transferred_last_month);
				for (int32 g = 0; g < int32(Cs.groups.size()) && g < 4; ++g)
				{
					const wb::WaitingGroup& Wg = Cs.groups[g];
					FWbVmWaitGroup Gv;
					Gv.Amount = int32(Wg.amount);
					Gv.To = Str(FWbUiSimHost::PlaceName(S, Wg.to));
					for (const wb::StationView& Nv : Ms.stations) { if (Nv.id == Wg.next) { Gv.Next = Str(Nv.name); } }
					Gv.bStuck = !Wg.to.none() && Wg.next == wb::kNoId;
					Gv.Why = Str(FWbUiSimHost::WhyWaiting(S, Ms.stations[k].id, wb::u8(c), Wg));
					Row.Groups.Add(Gv);
				}
				St.Cargo.Add(Row);
			}
			break;
		}
	}

	// ---- night 3: the first passengers or goods from one place to another arrive: a line of news ----
	{
		TArray<WbUiEvents::FEvent> News;
		WbUiEvents::DrainNews(News);
		for (const WbUiEvents::FEvent& Ne : News)
		{
			if (Ne.Type == 23 || Ne.Type == 24)
			{
				// Night 4: TrainCrashed 23 (a ran on, b it hit, value = clearing), WreckCleared 24 (a, gone now)
				auto TrainName = [&](uint32 Id) -> FString
				{
					if (const FWbVmVehicle* Tv = Ui->Model.Vehicle(FString::Printf(TEXT("t%u"), Id))) { return Tv->Name; }
					if (const int32* No = WS->TrainNumber.Find(Id)) { return FString::Printf(TEXT("Train %d"), *No); }
					return FString(TEXT("A train"));
				};
				if (Ne.Type == 23)
				{
					// build-core's line: "<a> crashed into <b> near <place>: the line is blocked until the wreck is cleared (<money>)."
					FString Near;
					if (const FWbVmVehicle* Tv = Ui->Model.Vehicle(FString::Printf(TEXT("t%u"), Ne.A)))
					{
						double Best = 1e18;
						for (const FWbUiPlace& Pl : WS->Places)
						{
							if (Pl.Type != 0 && Pl.Type != 1) { continue; }
							const double Dd = FVector2f::DistSquared(Pl.MapPos, Tv->MapPos);
							if (Dd < Best) { Best = Dd; Near = Pl.Name; }
						}
					}
					const FString Who = Ne.B != wb::kNoId ? FString::Printf(TEXT("%s crashed into %s"), *TrainName(Ne.A), *TrainName(Ne.B)) : FString::Printf(TEXT("%s crashed"), *TrainName(Ne.A));
					const FString Line = Near.IsEmpty() ? Who : Who + TEXT(" near ") + Near;
					Ui->ShowSnack(TEXT("warning"), 0, Line, FString::Printf(TEXT("The line is blocked until the wreck is cleared (%s)."), *WbFmt::Money(Ne.Value)), FString(), FString(), 12.0f);
				}
				else { Ui->ShowSnack(TEXT("check"), 2, TEXT("The line is clear again."), FString(), FString(), FString(), 6.0f); }
				continue;
			}
			wb::Event Ev;
			Ev.type = wb::EventType::FirstArrival; Ev.a = Ne.A; Ev.b = Ne.B; Ev.c = Ne.C; Ev.d = Ne.D; Ev.value = Ne.Value;
			const FString Line = Str(FWbUiSimHost::NewsFirstArrival(S, Ev));
			if (!Line.IsEmpty()) { Ui->ShowSnack(TEXT("transfer"), 2, Line, FString(), FString(), FString(), 6.0f); }
		}
	}
	ApplyLap(TEXT("Flows"));
	// ---- night 3: demand between places (docs/core/api.md 19.3), for the overlay and the town window, every 2 s ----
	// Only while something shows them (the overlay, a town's window): on a region there are thousands, each with its sentence.
	bool bFlowsWanted = Ui->bDemand;
	for (const FWbWindow& Win : Ui->Windows) { bFlowsWanted |= Win.Kind == TEXT("town") && !Win.bClosing; }
	if (bFlowsWanted && !S.flows.empty() && Content && FPlatformTime::Seconds() - FlowsReadAt > 2.0)
	{
		FlowsReadAt = FPlatformTime::Seconds();
		auto Key = [](wb::PlaceRef P) { return P.kind == wb::PlaceKind::Industry ? FString::Printf(TEXT("i%u"), P.id) : FString::Printf(TEXT("w%u"), P.id); };
		auto At = [&S](wb::PlaceRef P, FVector& Out)
		{
			double X = 0.0, Y = 0.0;
			if (!FWbUiSimHost::PlaceCentre(S, P, X, Y)) { return false; }
			Out = Wb::ToUE(X, Y, Ground(X, Y) + 12.0);
			return true;
		};
		Ui->Flows.Reset();
		// Quality pass: on a region there are a thousand flows; the biggest first, the place names asked once per place, and
		// the sentence (the card's) only for the flows the map can show (DrawDemand draws the 240 biggest).
		TArray<int32> ByPotential;
		ByPotential.Reserve(int32(S.flows.size()));
		for (int32 i = 0; i < int32(S.flows.size()); ++i) { if (S.flows[i].from != S.flows[i].to && S.flows[i].potential > 0) { ByPotential.Add(i); } }
		ByPotential.Sort([&S](int32 X, int32 Y) { return S.flows[X].potential > S.flows[Y].potential; });
		TMap<FString, FString> Names;
		TMap<FString, FVector> Places;
		auto NameOf = [&](wb::PlaceRef P, const FString& K) -> const FString& { if (const FString* N = Names.Find(K)) { return *N; } return Names.Add(K, Str(FWbUiSimHost::PlaceName(S, P))); };
		auto PlaceAt = [&](wb::PlaceRef P, const FString& K, FVector& Out) { if (const FVector* V = Places.Find(K)) { Out = *V; return true; } if (!At(P, Out)) { return false; } Places.Add(K, Out); return true; };
		int32 Said[2] = { 0, 0 };      // people, freight
		for (int32 Fi : ByPotential)
		{
			const wb::FlowView& F = S.flows[Fi];
			FWbVmFlow V;
			V.From = Key(F.from); V.To = Key(F.to);
			if (!PlaceAt(F.from, V.From, V.A) || !PlaceAt(F.to, V.To, V.B)) { continue; }
			V.FromName = NameOf(F.from, V.From); V.ToName = NameOf(F.to, V.To);
			if (F.cargo < Content->cargo.size()) { V.Cargo = Str(Content->cargo[F.cargo].id); }
			V.Potential = int32(F.potential); V.Carried = int32(F.carried_month); V.CarriedLast = int32(F.carried_last_month); V.Waiting = int32(F.waiting);
			V.State = uint8(F.state);
			if (Said[V.Cargo == TEXT("passengers") ? 0 : 1]++ < 300) { V.Why = Str(FWbUiSimHost::WhyFlow(S, F)); }
			Ui->Flows.Add(V);
		}
		Ui->bFlowsReal = true;
	}
	else if (S.flows.empty()) { Ui->bFlowsReal = false; }

	ApplyLap(TEXT("Industries"));
	// ---- industries: last month's output, what stations took, what came in ----
	for (int32 i = 0; i < M.Industries.Num() && Content; ++i)
	{
		FWbVmIndustry& In = M.Industries[i];
		In.Flows.Reset();
		int32 k = 0;
		while (k < int32(Ms.industries.size()) && Ms.industries[k].id != In.SimId) { ++k; }
		if (k >= int32(Ms.industries.size()) || Ms.industries[k].type >= Content->industries.size()) { continue; }
		const wb::IndustryType& It = Content->industries[Ms.industries[k].type];
		const wb::IndustryStatus* Is = k < int32(S.industries.size()) ? &S.industries[k] : nullptr;
		auto Flow = [&](int32 Cargo) -> FWbVmIndustry::FFlow&
		{
			for (FWbVmIndustry::FFlow& F : In.Flows) { if (F.Cargo == Str(Content->cargo[Cargo].id)) { return F; } }
			FWbVmIndustry::FFlow& F = In.Flows.AddDefaulted_GetRef();
			F.Cargo = Str(Content->cargo[Cargo].id); F.Name = Str(Content->cargo[Cargo].name); F.Unit = Str(Content->cargo[Cargo].unit);
			if (Is && Cargo < int32(Is->cargo.size()))
			{
				const wb::IndustryStatus::PerCargo& Pc = Is->cargo[Cargo];
				F.Produced = int32(Pc.produced_last_month); F.Transported = int32(Pc.transported_last_month); F.Received = int32(Pc.received_last_month); F.Stock = int32(Pc.stock);
			}
			return F;
		};
		auto Valid = [&](int32 Cargo) { return Cargo >= 0 && Cargo < int32(Content->cargo.size()); };
		for (const wb::CargoAmount& A : It.produce) { if (Valid(A.cargo)) { FWbVmIndustry::FFlow& F = Flow(A.cargo); F.bMakes = true; F.Base = A.amount; } }
		for (const wb::CargoAmount& A : It.outputs) { if (Valid(A.cargo)) { FWbVmIndustry::FFlow& F = Flow(A.cargo); F.bMakes = true; F.Base = A.amount * It.capacity; } }
		for (const wb::CargoAmount& A : It.inputs) { if (Valid(A.cargo)) { Flow(A.cargo).bTakes = true; } }
		for (wb::i16 C : It.accepts) { if (Valid(C)) { Flow(C).bTakes = true; } }
	}

	ApplyLap(TEXT("Trains"));
	// ---- trains ----
	TArray<FWbVmVehicle> Vehicles;
	WS->TrainBoxes.Reset();
	for (FWbVmDepot& D : M.Depots) { D.Trains.Reset(); }
	for (int32 i = 0; i < int32(S.trains.size()); ++i)
	{
		const wb::present::TrainView& T = S.trains[i];
		if (!WS->TrainNumber.Contains(T.id)) { WS->TrainNumber.Add(T.id, ++WS->TrainsSeen); }
		FWbVmVehicle V;
		V.bReal = true;
		V.SimTrain = T.id;
		V.Id = FString::Printf(TEXT("t%u"), T.id);
		V.Name = FString::Printf(TEXT("Train %d"), WS->TrainNumber[T.id]);
		V.Kind = TEXT("steam");
		FWbVmLine* Line = LineOf(T.line);
		V.LineId = Line ? Line->Id : FString();
		if (Line) { ++Line->Vehicles; }
		const FString Station = StationName(T.station);
		V.NextStop = StationName(T.next_station);
		int32 StopIndex = 0;
		if (Line) { StopIndex = FMath::Max(0, Line->StopIds.IndexOfByKey(FString::Printf(TEXT("s%u"), T.station))); }
		// The consist with what each vehicle carries; the engine's figures are the roster's.
		const int32 NumVehicles = int32(T.vehicles.size());
		for (int32 k = 0; k < NumVehicles && Content; ++k)
		{
			if (T.vehicles[k] >= Content->vehicles.size()) { continue; }
			const wb::VehicleType& Vt = Content->vehicles[T.vehicles[k]];
			FWbVmConsist Car;
			Car.Name = Str(Vt.name);
			Car.Type = Vt.role == wb::VehicleRole::Loco ? TEXT("loco") : Vt.role == wb::VehicleRole::Tender ? TEXT("tender") : TEXT("car");
			Car.Width = Vt.role == wb::VehicleRole::Loco ? 34.0f : 20.0f;
			Car.Cap = Vt.capacity;
			Car.Load = k < int32(T.load.size()) ? int32(T.load[k]) : 0;
			if (Vt.cargo >= 0 && Vt.cargo == Content->passengers) { V.Cap += Vt.capacity; V.Load += Car.Load; }
			else if (Vt.cargo >= 0 && Vt.cargo == Content->mail) { V.MailCap += Vt.capacity; V.Mail += Car.Load; }
			else if (Vt.cargo >= 0 && Vt.cargo < int32(Content->cargo.size()) && Vt.capacity > 0)
			{
				// Goods (slice 2): coal, grain, flour, by the tonne.
				const FString Cid = Str(Content->cargo[Vt.cargo].id);
				FWbVmCargoOnBoard* Cg = V.Cargo.FindByPredicate([&](const FWbVmCargoOnBoard& X) { return X.Cargo == Cid; });
				if (!Cg) { Cg = &V.Cargo.AddDefaulted_GetRef(); Cg->Cargo = Cid; Cg->Name = Str(Content->cargo[Vt.cargo].name); Cg->Unit = Str(Content->cargo[Vt.cargo].unit); }
				Cg->Amount += Car.Load; Cg->Cap += Vt.capacity;
			}
			if (V.Model.IsEmpty() && Vt.role == wb::VehicleRole::Loco) { V.Model = Car.Name; V.MaxSpeed = FMath::RoundToInt(double(Vt.max_speed_mm_s) / 1000.0 * SpeedPerMs()); }
			V.LengthM += Vt.length_mm;
			V.Consist.Add(Car);
		}
		V.LengthM = FMath::RoundToInt(V.LengthM / 1000.0);
		V.Unit = TEXT("passengers");
		if (V.Cap == 0 && V.Cargo.Num() > 0)
		{
			// A goods train: its load is its cargo's (the first it carries; the others are listed on its rows).
			V.Cap = V.Cargo[0].Cap; V.Load = V.Cargo[0].Amount;
			V.Unit = (V.Cargo[0].Unit == TEXT("tonne") ? FString(TEXT("t ")) : V.Cargo[0].Unit + TEXT(" ")) + V.Cargo[0].Name.ToLower();
		}
		if (Line)
		{
			if (V.Unit == TEXT("passengers")) { Line->Seats += V.Cap; Line->OnBoard += V.Load; }
			for (const FWbVmCargoOnBoard& Cg : V.Cargo)
			{
				FWbVmCargoOnBoard* Lc = Line->Freight.FindByPredicate([&](const FWbVmCargoOnBoard& X) { return X.Cargo == Cg.Cargo; });
				if (!Lc) { Lc = &Line->Freight.AddDefaulted_GetRef(); Lc->Cargo = Cg.Cargo; Lc->Name = Cg.Name; Lc->Unit = Cg.Unit; }
				Lc->Amount += Cg.Amount; Lc->Cap += Cg.Cap;
			}
		}
		V.Income = T.income_month; V.IncomeLast = T.income_last_month; V.IncomeTotal = T.income_total; V.Costs = T.cost_month; V.CostLast = T.cost_last_month;
		const wb::TrainState State = wb::TrainState(T.state);
		V.bInDepot = State == wb::TrainState::InDepot;
		if (T.depot != wb::kNoId) { V.DepotId = FString::Printf(TEXT("d%u"), T.depot); }
		// Slice 2: sent to a depot, standing there, and what it would fetch.
		V.Value = T.value;
		V.Fix = T.fix;
		// Ageing (the decades): its years of its life, how reliable it is now, and what could replace its engine.
		V.AgeYears = T.age_years; V.LifeYears = T.life_years; V.ReliabilityPm = T.reliability;
		V.ReplaceWith.Reset(); V.ReplaceType = -1;
		if (Content && T.vehicles.size() > 0 && T.vehicles[0] < Content->vehicles.size() && Content->vehicles[T.vehicles[0]].role == wb::VehicleRole::Loco)
		{
			const wb::VehicleType& LeadType = Content->vehicles[T.vehicles[0]];
			// The track its line has: the least kind at its stations (a newer engine that cannot run there is no successor).
			wb::u8 Kind = 0;
			bool bAnyTile = false;
			if (Line)
			{
				if (const uint8* Known = LineTrack.Find(Line->Id)) { Kind = *Known; }
				else
				{
					for (const FString& Sid : Line->StopIds)
					{
						const int32* Si = StationAt.Find(wb::u32(FCString::Atoi(*Sid.Mid(1))));
						if (!Si) { continue; }
						for (const wb::u32 Ti : Ms.stations[*Si].tiles)
						{
							const wb::Tile& Tl = Ms.map.tile_at(Ti);
							const wb::u8 K = wb::platform_layer(Tl) == 3 ? wb::u8(wb::kRailMaglev) : wb::rail_of(Tl, 0);
							Kind = bAnyTile ? FMath::Min(Kind, K) : K;
							bAnyTile = true;
						}
					}
					LineTrack.Add(Line->Id, Kind);
				}
			}
			const uint64 ReplaceKey = (uint64(T.vehicles[0]) << 8) | Kind;
			if (const TPair<int32, FString>* Known = Replacement.Find(ReplaceKey)) { V.ReplaceType = Known->Key; V.ReplaceWith = Known->Value; }
			else {
			// fleet (quality pass): the engine's named successor when it is on sale and runs on this track; else the newest on
			// sale for the same duty (an express is not offered a shunter), else the newest of all as before.
			const auto Fits = [&](const wb::VehicleType& Vt) { return Vt.role == wb::VehicleRole::Loco && Vt.cab != 0 && Vt.mode == LeadType.mode && Vt.on_sale(S.year) && wb::rail_allows(Kind, Vt.needs); };
			bool bChosen = false;
			if (!LeadType.successor.empty())
			{
				for (int32 Vi = 0; Vi < int32(Content->vehicles.size()) && !bChosen; ++Vi)
				{
					const wb::VehicleType& Vt = Content->vehicles[Vi];
					if (Vt.id == LeadType.successor && Fits(Vt)) { V.ReplaceType = Vi; V.ReplaceWith = Str(Vt.name); bChosen = true; }
				}
			}
			for (int32 Pass = 0; Pass < 2 && !bChosen; ++Pass)
			{
				int32 BestFrom = LeadType.year_from;
				for (int32 Vi = 0; Vi < int32(Content->vehicles.size()); ++Vi)
				{
					const wb::VehicleType& Vt = Content->vehicles[Vi];
					if (!Fits(Vt) || Vt.year_from <= BestFrom || (Pass == 0 && !LeadType.duty.empty() && Vt.duty != LeadType.duty)) { continue; }
					BestFrom = Vt.year_from; V.ReplaceType = Vi; V.ReplaceWith = Str(Vt.name); bChosen = true;
				}
			}
			Replacement.Add(ReplaceKey, TPair<int32, FString>(V.ReplaceType, V.ReplaceWith));
			}
		}
		V.bStopped = V.bInDepot && wb::WaitReason(T.reason) == wb::WaitReason::Stopped;
		// A train sent to a depot has arrived: said once, with what can be done with it there.
		if (V.bStopped && !WS->StoppedTrains.Contains(T.id))
		{
			WS->StoppedTrains.Add(T.id);
			if (Ui->bCanSave) { Ui->ShowSnack(TEXT("depot"), 0, V.Name + TEXT(" is in the depot"), FString::Printf(TEXT("Sell it for %s, or send it out again"), *WbFmt::Money(V.Value)), FString(), FString(), 6.0f); }
		}
		else if (!V.bStopped) { WS->StoppedTrains.Remove(T.id); }
		V.DepotTarget.Reset();
		if (T.depot_target != wb::kNoId)
		{
			const FString Dk = FString::Printf(TEXT("d%u"), T.depot_target);
			const FWbVmDepot* Dp = M.Depot(Dk);
			V.DepotTarget = Dp && !Dp->Name.IsEmpty() ? Dp->Name : FString(TEXT("the depot"));
		}
		// Where it is and how fast: the train the player sees (the railway's), vehicle by vehicle. A train
		// still in its depot is nowhere on the map.
		bool bMoving = false;
		for (int32 k = 0; k < NumVehicles && !V.bInDepot; ++k)
		{
			FWbRailVehicleInfo Info;
			if (!TrainVehicle(T.id, k, Info)) { break; }
			const FVector Pos = Wb::ToUE(Info.Position);
			const FVector Fwd = FVector(Info.Forward.X, -Info.Forward.Y, Info.Forward.Z).GetSafeNormal();
			const FVector Up = FVector(Info.Up.X, -Info.Up.Y, Info.Up.Z).GetSafeNormal();
			const double LengthM = Content && T.vehicles[k] < Content->vehicles.size() ? Content->vehicles[T.vehicles[k]].length_mm / 1000.0 : 12.0;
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
				V.Speed = FMath::RoundToInt(FMath::Abs(Info.Speed) * SpeedPerMs());
				bMoving = FMath::Abs(Info.Speed) > 0.15;
				V.bInWorld = true;
				V.WorldPos = Pos; V.WorldDir = Fwd;
			}
			if (k == FMath::Min(1, NumVehicles - 1)) { V.WorldPos = Pos; V.WorldDir = Fwd; }
		}
		if (!V.bInWorld && !V.bInDepot)
		{
			V.Speed = FMath::RoundToInt(double(T.speed_q) / 65536.0 * 30.0 / 1000.0 * SpeedPerMs());
			bMoving = T.speed_q != 0;
			double Pos[3], Dir[3];
			if (!T.path.empty() && FWbUiSimHost::TrainPoint(S, T.id, 6.0, Pos, Dir))
			{
				V.WorldPos = Wb::ToUE(Pos[0], Pos[1], Pos[2]);
				V.WorldDir = FVector(Dir[0], -Dir[1], Dir[2]).GetSafeNormal();
				V.LabelAnchor = V.WorldPos + FVector(0.0, 0.0, 400.0);
				V.MapPos = FVector2f(float(Pos[0]), float(Pos[1]));
				V.bInWorld = true;
			}
		}
		// What it is doing, and when it stands, why: the simulation's own reason, in a sentence.
		const TCHAR* At = Station.IsEmpty() ? TEXT("a platform") : *Station;
		const wb::WaitReason Reason = wb::WaitReason(T.reason);
		FString Blocker;
		if (T.blocked_by != wb::kNoId && WS->TrainNumber.Contains(T.blocked_by)) { Blocker = FString::Printf(TEXT("Train %d"), WS->TrainNumber[T.blocked_by]); }
		switch (Reason)
		{
		case wb::WaitReason::Loading: V.Reason = FString(TEXT("Loading at ")) + At; break;
		case wb::WaitReason::TrackOccupied: V.Reason = Blocker.IsEmpty() ? FString(TEXT("Waiting for the track ahead to clear")) : TEXT("Waiting for ") + Blocker + TEXT(" to clear the track ahead"); break;
		case wb::WaitReason::NoRoute: V.Reason = V.NextStop.IsEmpty() ? FString(TEXT("Can't reach its next stop: the track does not connect")) : TEXT("Can't reach ") + V.NextStop + TEXT(": the track does not connect"); break;
		case wb::WaitReason::NoLine: V.Reason = Line ? FString(TEXT("Its line needs two stops")) : FString(TEXT("It has no line")); break;
		case wb::WaitReason::Turning: V.Reason = FString(TEXT("Turning round at ")) + At; break;
		case wb::WaitReason::NoPower: V.Reason = TEXT("It has no engine"); break;
		case wb::WaitReason::NeedsWires: V.Reason = TEXT("It is electric: the track to its line has no wires"); break;   // night 5 (track)
		case wb::WaitReason::NoPlatform: V.Reason = TEXT("No platform on its line is free: a second train needs a second platform at each station"); break;
		case wb::WaitReason::Stopped: V.Reason = TEXT("Stopped: it waits to be sold or given a line"); break;
		default: break;
		}
		if (uint8(T.state) == 10 || uint8(T.reason) == 12)
		{
			// Night 4 (build-core 25.14, TrainState::Crashed 10, WaitReason::Crashed 12): a wreck on the line until it is cleared.
			V.State = TEXT("broken");
			const int64 Left = WbUiWreckLeft(T);
			const int32 Days = Left > 0 && S.ticks_per_year > 0 ? FMath::Max(1, int32((Left * 365 + S.ticks_per_year - 1) / S.ticks_per_year)) : 0;
			V.StateText = Days > 0 ? FString::Printf(TEXT("Crashed: the wreck blocks the line for %d more %s"), Days, Days == 1 ? TEXT("day") : TEXT("days")) : FString(TEXT("Crashed: the wreck blocks the line until it is cleared"));
			V.Alert = V.StateText;
		}
		else if (V.bInDepot)
		{
			V.State = TEXT("waiting");
			V.StateText = V.Reason.IsEmpty() ? FString(TEXT("Waiting in the depot")) : TEXT("In the depot: ") + V.Reason.Left(1).ToLower() + V.Reason.Mid(1);
			if (FWbVmDepot* D = M.Depots.FindByPredicate([&](const FWbVmDepot& X) { return X.Id == V.DepotId; })) { D->Trains.Add(V.Id); }
		}
		else if (State == wb::TrainState::NoRoute || Reason == wb::WaitReason::NoRoute)
		{
			// Night 4 (plan): a lost train must not look as if it loads: the callout on the train says it in a sentence.
			V.State = TEXT("lost");
			V.StateText = V.Reason.IsEmpty() || !V.Reason.StartsWith(TEXT("Can't reach")) ? (V.NextStop.IsEmpty() ? FString(TEXT("Can't reach its next stop: the track does not connect")) : TEXT("Can't reach ") + V.NextStop + TEXT(": the track does not connect")) : V.Reason;
			V.Alert = V.StateText;
		}
		else if (bMoving) { V.State = TEXT("running"); V.StateText = !V.DepotTarget.IsEmpty() ? TEXT("Running to ") + V.DepotTarget : V.NextStop.IsEmpty() ? FString(TEXT("Running")) : TEXT("Running to ") + V.NextStop; V.Reason.Reset(); }
		else if (State == wb::TrainState::Blocked || Reason == wb::WaitReason::TrackOccupied || Reason == wb::WaitReason::NoLine || Reason == wb::WaitReason::NoPower)
		{
			V.State = TEXT("waiting"); V.StateText = V.Reason.IsEmpty() ? FString(TEXT("Waiting")) : V.Reason;
		}
		else if (State == wb::TrainState::Idle || State == wb::TrainState::Limbo) { V.State = TEXT("waiting"); V.StateText = TEXT("Standing without a line"); }
		else { V.State = TEXT("loading"); V.StateText = V.Reason.IsEmpty() ? FString(TEXT("Standing at ")) + At : V.Reason; }
		V.Eta = V.NextStop.IsEmpty() ? FString() : TEXT("Next stop ") + V.NextStop;
		// The Why? panel: the core's own sentence (it names the other train as the interface does), and the one
		// move that frees a stuck train.
		{
			FString Core = UTF8_TO_TCHAR(FWbUiSimHost::WhyTrain(S, T.id).c_str());
			if (T.blocked_by != wb::kNoId && !Blocker.IsEmpty())
			{
				const FString CoreName = UTF8_TO_TCHAR(FWbUiSimHost::TrainName(S, T.blocked_by).c_str());
				if (!CoreName.IsEmpty()) { Core.ReplaceInline(*CoreName, *Blocker, ESearchCase::CaseSensitive); }
			}
			Core.ReplaceInline(TEXT("\u00A4"), TEXT("\u00A3"));
			V.Why = FWbVmWhy();
			V.Why.Subject = V.Name;
			V.Why.Cause = Core;
			if (V.Reason.IsEmpty() && (Reason == wb::WaitReason::HeadOn || Reason == wb::WaitReason::Deadlocked)) { V.Reason = Core; V.StateText = Core; V.State = TEXT("waiting"); }
			if (Reason == wb::WaitReason::Deadlocked && V.Alert.IsEmpty()) { V.Alert = V.Name + TEXT(" is stuck with ") + (Blocker.IsEmpty() ? FString(TEXT("another train")) : Blocker); }
			if (T.fix == 1 || T.fix == 2)
			{
				FWbVmFix F;
				F.Label = T.fix == 1 ? TEXT("Send it back") : TEXT("Recall it to the depot");
				F.Icon = T.fix == 1 ? TEXT("replace") : TEXT("depot");
				F.bPrimary = true;
				F.Act = uint8(T.fix == 1 ? EWbAct::SendBack : EWbAct::Recall);
				F.ActOn = V.Id;
				V.Why.Fixes.Add(F);
			}
			FWbVmFix OpenIt;
			OpenIt.Label = TEXT("Open its window"); OpenIt.Icon = TEXT("vehicles"); OpenIt.OpenKind = TEXT("vehicle"); OpenIt.OpenKey = V.Id;
			V.Why.Fixes.Add(OpenIt);
		}
		if (WS->TestAlert == TEXT("first") && !V.LineId.IsEmpty() && !V.bInDepot) { WS->TestAlert = V.Id; }      // script: the first train with a line
		if (WS->TestAlert == V.Id)
		{
			// script testalert <vehicle id>: shown as a lost train (the callout, the window, the lines list)
			V.State = TEXT("lost");
			V.StateText = V.NextStop.IsEmpty() ? FString(TEXT("Can't reach its next stop: the track does not connect")) : TEXT("Can't reach ") + V.NextStop + TEXT(": the track does not connect");
			V.Alert = V.StateText;
		}
		// How far along: learnt from one departure to the next arrival.
		FWbUiWorldState::FLap& Lap = WS->Lap(T.id);
		const bool bStanding = State == wb::TrainState::Dwelling || State == wb::TrainState::Turning;
		V.Leg = StopIndex;
		if (bStanding || V.bInDepot)
		{
			if (Lap.bMoving && Lap.OdoAtStart >= 0) { Lap.LegMm = T.odometer_mm - Lap.OdoAtStart; }
			Lap.bMoving = false;
			V.LegPos = 0.0f; V.bLegKnown = !V.bInDepot;
		}
		else
		{
			if (!Lap.bMoving && State != wb::TrainState::Blocked && State != wb::TrainState::NoRoute) { Lap.bMoving = true; Lap.OdoAtStart = T.odometer_mm; }
			V.bLegKnown = Lap.LegMm > 0 && Lap.OdoAtStart >= 0;
			V.LegPos = V.bLegKnown ? float(FMath::Clamp(double(T.odometer_mm - Lap.OdoAtStart) / double(Lap.LegMm), 0.0, 1.0)) : 0.0f;
		}
		// Why?: what the simulation says the train is doing.
		V.Why.Subject = V.Name;
		V.Why.Cause = V.StateText + TEXT(".");
		V.Why.Detail = (Line ? TEXT("It runs on ") + Line->Name : FString(TEXT("It has no line"))) + (V.NextStop.IsEmpty() ? FString(TEXT(".")) : TEXT(". Next stop: ") + V.NextStop + TEXT("."));
		if (bStanding && !Station.IsEmpty())
		{
			const FString AtId = FString::Printf(TEXT("s%u"), T.station);
			if (FWbVmStation* St = M.Stations.FindByPredicate([&](const FWbVmStation& X) { return X.Id == AtId; })) { St->AtPlatform.Add(V.Id); }
		}
		Vehicles.Add(V);
	}
	for (FWbVmLine& L : Lines)
	{
		// How full: the seats; a goods line's wagons.
		int32 Room = L.Seats, Aboard = L.OnBoard;
		if (Room == 0) { for (const FWbVmCargoOnBoard& F : L.Freight) { Room += F.Cap; Aboard += F.Amount; } }
		L.Load = Room > 0 ? 100.0f * float(Aboard) / float(Room) : 0.0f;
		if (L.Seats == 0 && Room > 0) { L.Seats = Room; L.OnBoard = Aboard; }
	}
	M.Lines = MoveTemp(Lines);
	M.Vehicles = MoveTemp(Vehicles);
	for (FWbVmStation& St : M.Stations)
	{
		St.Why.Subject = St.Name;
		St.Why.Cause = St.AtPlatform.Num() == 0 ? FString(TEXT("No train is standing here.")) : FString::Printf(TEXT("%d %s here now."), St.AtPlatform.Num(), St.AtPlatform.Num() == 1 ? TEXT("train stands") : TEXT("trains stand"));
		St.Why.Detail = FString::Printf(TEXT("%d %s on %d %s."), St.Lines.Num(), St.Lines.Num() == 1 ? TEXT("line calls") : TEXT("lines call"), St.Platforms, St.Platforms == 1 ? TEXT("track") : TEXT("tracks"));
	}

	ApplyLap(TEXT("Towns"));
	// ---- towns: their people and what they offered and what was carried; and the one piece of news ----
	for (const wb::TownStatus& Ts : S.towns)
	{
		FWbVmTown* Town = M.Towns.FindByPredicate([&](const FWbVmTown& X) { return X.Id == FString::Printf(TEXT("w%u"), Ts.id); });
		if (!Town) { continue; }
		Town->Name = Str(Ts.name);
		Town->Population = int32(Ts.population); Town->Houses = int32(Ts.houses); Town->Buildings = int32(Ts.houses);
		Town->PaxOffered = int32(Ts.month.passengers_offered); Town->PaxCarried = int32(Ts.month.passengers_carried);
		Town->MailOffered = int32(Ts.month.mail_offered); Town->MailCarried = int32(Ts.month.mail_carried);
		Town->PaxOfferedLast = int32(Ts.last_month.passengers_offered); Town->PaxCarriedLast = int32(Ts.last_month.passengers_carried);
		Town->MailOfferedLast = int32(Ts.last_month.mail_offered); Town->MailCarriedLast = int32(Ts.last_month.mail_carried);
		Town->bVisited = Ts.visited;
		// The first train to call at a town is news; a town that had its train before this game was opened is not.
		bool* Seen = WS->TownVisited.Find(Ts.id);
		if (!Seen) { WS->TownVisited.Add(Ts.id, Ts.visited); }
		else if (Ts.visited && !*Seen)
		{
			*Seen = true;
			M.RealNews.Kicker = TEXT("The Gazette · ") + WbFmt::Date(M.Clock.Day, M.Clock.Month, M.Clock.Year);
			M.RealNews.Headline = TEXT("The first train reaches ") + Town->Name;
			M.RealNews.Picture = FString();
			Ui->ShowNews();
		}
	}

	ApplyLap(TEXT("Rest"));
	// ---- the decades: a new engine on sale is said once, calmly (a toast, never a window) ----
	if (Content && S.year != WS->OnSaleYear)
	{
		TSet<int32> Now;
		TArray<FString> New;
		for (int32 i = 0; i < int32(Content->vehicles.size()); ++i)
		{
			const wb::VehicleType& Vt = Content->vehicles[i];
			if (Vt.role != wb::VehicleRole::Loco || Vt.cab == 0 || Vt.mode != wb::kModeRail || !Vt.on_sale(S.year)) { continue; }      // the trains' notice; the other modes' depots say theirs
			Now.Add(i);
			if (WS->OnSaleYear >= 0 && !WS->OnSaleEngines.Contains(i))
			{
				static const TCHAR* Needs[] = { TEXT(""), TEXT(", on wired track"), TEXT(", on high-speed track"), TEXT(", on a guideway") };
				New.Add(FString::Printf(TEXT("%s, %d %s%s"), *Str(Vt.name), FMath::RoundToInt(double(Vt.max_speed_mm_s) / 1000.0 * SpeedPerMs()), *M.SpeedUnit, Vt.needs < 4 ? Needs[Vt.needs] : TEXT("")));
			}
		}
		if (New.Num() > 0)
		{
			M.RealNews.Kicker = FString::Printf(TEXT("New on sale \u00B7 %d"), S.year);
			// Short enough for the toast: the first one, and how many more came with it.
			M.RealNews.Headline = New[0] + (New.Num() > 1 ? FString::Printf(TEXT(" and %d more"), New.Num() - 1) : FString());
			M.RealNews.Picture = FString();
			Ui->ShowNews();
		}
		WS->OnSaleEngines = MoveTemp(Now);
		WS->OnSaleYear = S.year;
	}

	// ---- a line asked for a moment ago has arrived: give it its train design, buy its train, ask for its stops ----
	if (WS->Pending.bOn)
	{
		for (const wb::LineView& Lv : Ms.lines)
		{
			if (WS->Pending.Known.Contains(Lv.id)) { continue; }
			WS->Pending.bOn = false;
			const FString LineId = FString::Printf(TEXT("l%u"), Lv.id);
			if (WS->Pending.Types.Num() > 0)
			{
				std::vector<wb::i32> Types;
				for (int32 Type : WS->Pending.Types) { Types.push_back(Type); }
				wb::Command SetConsist = wb::cmd::line_set_consist(Lv.id, Types);
				SetConsist.company = WS->Company;
				Sim->Submit(SetConsist);
				if (WS->Pending.Depot != wb::kNoId)
				{
					WS->BuyWhenReady.bOn = true; WS->BuyWhenReady.Line = Lv.id; WS->BuyWhenReady.Depot = WS->Pending.Depot;
				}
			}
			if (!WS->Pending.Name.IsEmpty())
			{
				wb::Command Name = wb::cmd::set_name(2, Lv.id, std::string_view(TCHAR_TO_UTF8(*WS->Pending.Name)));
				Name.company = WS->Company;
				Sim->Submit(Name);
			}
			Ui->Open(TEXT("line"), LineId);
			Ui->BeginLineEdit(LineId);
			break;
		}
		if (WS->Pending.bOn && FPlatformTime::Seconds() - WS->Pending.Since > 3.0) { WS->Pending.bOn = false; }
}

// ---- the train that waits for its line: bought when the player has finished giving the line its stations ----
if (WS->BuyWhenReady.bOn && !WS->Pending.bOn)
{
		const FWbVmLine* Line = M.Lines.FindByPredicate([&](const FWbVmLine& X) { return X.SimId == WS->BuyWhenReady.Line; });
		if (!Line) { WS->BuyWhenReady.bOn = false; }
		else if (Ui->LineEdit != Line->Id)
		{
			WS->BuyWhenReady.bOn = false;
			const FWbVmDepot* WhereDp = M.Depots.FindByPredicate([&](const FWbVmDepot& Dx) { return Dx.SimId == WS->BuyWhenReady.Depot; });
			wb::Command Buy = WbUiBuyCommand(WhereDp ? WhereDp->Mode : 0, Line->SimId, WS->BuyWhenReady.Depot);
			Buy.company = WS->Company;
			const wb::Plan Plan = Sim->Plan(Buy);
			if (Plan.ok())
			{
				Sim->Submit(Buy);
				Ui->ShowSnack(TEXT("check"), 2, FString(!WhereDp || WhereDp->Mode == 0 ? TEXT("Train bought for ") : WhereDp->Mode == 1 ? TEXT("Bought for ") : WhereDp->Mode == 2 ? TEXT("Ship bought for ") : TEXT("Aircraft bought for ")) + Line->Name, TEXT("\u2212") + WbFmt::Money(Plan.cost), FString(), FString(), 5.0f);
			}
			else
			{
				const FString Why = Line->Stops.Num() < 2 ? FString(TEXT("The train was not bought: its line needs two stations. Add stops, then Add a train.")) : TEXT("The train was not bought. ") + Sentence(Plan.first_error());
				Ui->ShowSnack(TEXT("warning"), 0, Why, FString(), FString(), FString(), 7.0f);
			}
		}
}
	// The undo key: whether it can, and if not the simulation's reason (asked twice a second).
	// Night 5 (perf measured it: a plan of the undo costs about 30 ms on the 32 km region, every 15 reads): asked again
	// only when the world changed, the player did something (UndoCheckIn = 0), or after about 20 s.
	const FString UndoKey = FString::Printf(TEXT("%u-%u-%u"), Ms.land_revision, Ms.track_revision, Ms.meta_revision);
	if (UndoKey != UndoAskedFor) { UndoCheckIn = 0; }
	if (--UndoCheckIn <= 0)
	{
		UndoCheckIn = 160;
		UndoAskedFor = UndoKey;
		wb::Command Undo = wb::cmd::undo();
		Undo.company = WS->Company;
		const wb::Plan Plan = Sim->Plan(Undo);
		Ui->bCanUndo = Plan.ok();
		Ui->UndoNote = !Plan.ok() ? ProblemText(Plan) : Plan.cost < 0 ? FString::Printf(TEXT("Takes back the newest thing you built: %s back."), *WbFmt::Money(-Plan.cost)) : FString(TEXT("Takes back the newest thing you built."));
	}
}

// ------------------------------------------------------------------------------------------------ what the player asks for


bool UWbUiSubsystem::HandleAction(const FWbUiAction& Action, FString& OutProblem)
{
	if (Action.Type == EWbAct::NewGame || Action.Type == EWbAct::Continue || Action.Type == EWbAct::Save || Action.Type == EWbAct::Load || Action.Type == EWbAct::Quit || Action.Type == EWbAct::MainMenu
		|| Action.Type == EWbAct::DeleteSave || Action.Type == EWbAct::QuickLoad || Action.Type == EWbAct::Preview)
	{
		return HandleGameAction(Action, OutProblem);
	}
	if (!Sim || !WS || Mode != 2) { OutProblem = TEXT("There is no game running."); return false; }
	const FWbUiModel& M = Ui->Model;
	auto IdOf = [](const FString& Key) { return Key.Len() > 1 ? wb::u32(FCString::Strtoui64(*Key.Mid(1), nullptr, 10)) : wb::kNoId; };
	// Asks the simulation first (the plan: every problem, and nothing changed), then hands the command over.
	auto Do = [&](wb::Command Command)
	{
		Command.company = WS->Company;
		const wb::Plan Plan = Sim->Plan(Command);
		if (!Plan.ok()) { OutProblem = ProblemText(Plan); return false; }
		Sim->Submit(Command);
		return true;
	};
	auto NewLine = [&](const TArray<int32>& Types, wb::u32 Depot, const FString& Name)
	{
		if (WS->Pending.bOn) { OutProblem = TEXT("A line is being made already."); return false; }
		wb::Command Create = wb::cmd::create_line();
		Create.company = WS->Company;
		const wb::Plan Plan = Sim->Plan(Create);
		if (!Plan.ok()) { OutProblem = ProblemText(Plan); return false; }
		WS->Pending = FWbUiWorldState::FPendingLine();
		WS->Pending.bOn = true; WS->Pending.Types = Types; WS->Pending.Depot = Depot; WS->Pending.Name = Name; WS->Pending.Since = FPlatformTime::Seconds();
		for (const FWbVmLine& L : M.Lines) { WS->Pending.Known.Add(L.SimId); }
		Sim->Submit(Create);
		return true;
	};
	switch (Action.Type)
	{
	case EWbAct::BuyTrain:
	{
		const FWbVmDepot* Depot = M.Depot(Action.A);
		if (!Depot) { OutProblem = TEXT("A train is bought in a depot. Build one beside the track first (3)."); return false; }
		bool bEngine = Depot->Mode != 0;      // night 3: a bus, a lorry, a ship or an aircraft moves itself
		int64 Price = 0;
		for (int32 Type : Action.List) { if (const FWbVmStock* St = M.StockOf(Type)) { bEngine |= St->bCanLead; Price += St->Price; } }
		if (Action.List.Num() == 0) { OutProblem = Depot->Mode != 0 ? FString(TEXT("Choose one above first.")) : FString(TEXT("Put a train together first: an engine and something for it to pull.")); return false; }
		if (!bEngine) { OutProblem = TEXT("The train has no engine."); return false; }
		if (M.Company.bMoneyKnown && Price > M.Company.Balance) { OutProblem = FString::Printf(TEXT("This train costs %s and the company has %s."), *WbFmt::Money(Price), *WbFmt::Money(M.Company.Balance)); return false; }
		// The game must be able to buy at all before a line is made for the train.
		{
			wb::Command Probe = WbUiBuyCommand(Depot->Mode, wb::kNoId, Depot->SimId);
			Probe.company = WS->Company;
			if (Sim->Plan(Probe).first_error() == wb::Err::NotImplemented) { OutProblem = TEXT("The game cannot buy trains yet."); return false; }
		}
		if (Action.B.IsEmpty()) { return NewLine(Action.List, Depot->SimId, FString()); }
		const FWbVmLine* Line = M.Line(Action.B);
		if (!Line) { OutProblem = TEXT("That line is gone."); return false; }
		if (Line->Consist != Action.List)
		{
			std::vector<wb::i32> Types;
			for (int32 Type : Action.List) { Types.push_back(Type); }
			if (!Do(wb::cmd::line_set_consist(Line->SimId, Types))) { return false; }
			// The design changes on the simulation's next tick; the train is bought right behind it.
			wb::Command Buy = WbUiBuyCommand(Depot->Mode, Line->SimId, Depot->SimId);
			Buy.company = WS->Company;
			Sim->Submit(Buy);
			return true;
		}
		return Do(WbUiBuyCommand(Depot->Mode, Line->SimId, Depot->SimId));
	}
	case EWbAct::CreateLine: return NewLine(TArray<int32>(), wb::kNoId, Action.Text);
	case EWbAct::LineAddStop:
	{
		const FWbVmLine* Line = M.Line(Action.A);
		if (!Line) { OutProblem = TEXT("That line is gone."); return false; }
		if (Line->StopIds.Num() > 0 && Line->StopIds.Last() == Action.B) { OutProblem = TEXT("The line already calls there; click the next station."); return false; }
		return Do(wb::cmd::line_add_stop(Line->SimId, IdOf(Action.B), 0, 0));
	}
	case EWbAct::LineClearStops: { const FWbVmLine* Line = M.Line(Action.A); return Line && Do(wb::cmd::line_clear_stops(Line->SimId)); }
	case EWbAct::DeleteLine: { const FWbVmLine* Line = M.Line(Action.A); return Line && Do(wb::cmd::delete_line(Line->SimId)); }
	case EWbAct::Undo:
	{
		// The building engineer's undo plays the lifting in the world, then submits the core's undo (night 3).
		if (WbUiWorldUndo(AWbBuild::Get(GetWorld()))) { UndoCheckIn = 0; return true; }
		wb::Command C = wb::cmd::undo();
		C.company = WS->Company;
		const wb::Plan Plan = Sim->Plan(C);
		if (!Plan.ok()) { OutProblem = ProblemText(Plan); return false; }
		Sim->Submit(C);
		Ui->ShowSnack(TEXT("undo"), 0, TEXT("Undone"), Plan.cost < 0 ? WbFmt::Money(-Plan.cost) + TEXT(" back") : FString(), FString(), FString(), 3.0f);
		UndoCheckIn = 0;
		return true;
	}
	case EWbAct::SendToDepot:
	{
		if (!Do(wb::cmd::send_to_depot(IdOf(Action.A)))) { return false; }
		if (const FWbVmVehicle* V = Ui->Model.Vehicle(Action.A)) { Ui->ShowSnack(TEXT("depot"), 0, V->Name + TEXT(" is on its way to the depot"), TEXT("Sell it there, or give it a line"), FString(), FString(), 4.0f); }
		return true;
	}
	case EWbAct::ShowGap:
	{
		// Night 4: a lost train: the camera goes to the nearest pair of loose track ends between it and its next stop.
		const FWbVmVehicle* V = Ui->Model.Vehicle(Action.A);
		if (!V || V->SimTrain == 0xFFFFFFFFu) { OutProblem = TEXT("That train is gone."); return false; }
		const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
		double Gx = 0.0, Gy = 0.0;
		if (Snap && FWbUiSimHost::LostGap(*Snap, V->SimTrain, Gx, Gy))
		{
			GoTo(FVector2f(float(Gx), float(Gy)));
			Ui->ShowSnack(TEXT("why"), 0, WbT(TEXT("The track breaks here")), WbT(TEXT("Lay track across the gap: the train sets off by itself.")), FString(), FString(), 8.0f);
			return true;
		}
		OutProblem = TEXT("The track does join up: look for a signal facing the wrong way on the way there.");
		return false;
	}
	case EWbAct::SendBack:
	case EWbAct::Recall:
	{
		const FWbVmVehicle* V = Ui->Model.Vehicle(Action.A);
		const FString Name = V ? V->Name : FString(TEXT("The train"));
		if (!Do(Action.Type == EWbAct::SendBack ? wb::cmd::send_back(IdOf(Action.A)) : wb::cmd::recall(IdOf(Action.A)))) { return false; }
		Ui->ShowSnack(Action.Type == EWbAct::SendBack ? TEXT("replace") : TEXT("depot"), 0, Action.Type == EWbAct::SendBack ? Name + TEXT(" turns back to let the others through") : Name + TEXT(" is back in the depot"), FString(), FString(), FString(), 4.0f);
		return true;
	}
	case EWbAct::TurnTrain:   // night 5 (track): the train's "Turn around"
	{
		const FWbVmVehicle* V = Ui->Model.Vehicle(Action.A);
		const FString Name = V ? V->Name : FString(TEXT("The train"));
		if (!Do(FWbRailSim::TurnTrain(IdOf(Action.A)))) { return false; }
		Ui->ShowSnack(TEXT("replace"), 1, Name + TEXT(" turns round"), FString(), FString(), FString(), 3.0f);
		return true;
	}
	case EWbAct::SellTrain:
	{
		const FWbVmVehicle* V = Ui->Model.Vehicle(Action.A);
		const FString Name = V ? V->Name : FString(TEXT("The train"));
		const int64 Fetch = V ? V->Value : 0;
		if (!Do(wb::cmd::sell_train(IdOf(Action.A)))) { return false; }
		Ui->ShowSnack(TEXT("check"), 2, Name + TEXT(" sold"), WbFmt::Money(Fetch, true), FString(), FString(), 4.0f);
		return true;
	}
	case EWbAct::TrainSetLine:
	{
		const FWbVmLine* Line = M.Line(Action.B);
		return Line && Do(wb::cmd::train_set_line(IdOf(Action.A), Line->SimId));
	}
	case EWbAct::Rename:
	{
		const int32 Kind = Action.A == TEXT("station") ? 1 : Action.A == TEXT("line") ? 2 : Action.A == TEXT("company") ? 3 : Action.A == TEXT("town") ? 4 : Action.A == TEXT("depot") ? 5 : -1;
		const FString Name = Action.Text.TrimStartAndEnd().Left(30);
		if (Kind < 0 || Name.IsEmpty()) { OutProblem = TEXT("A name needs at least one letter."); return false; }
		return Do(wb::cmd::set_name(Kind, Kind == 3 ? wb::u32(WS->Company) : IdOf(Action.B), std::string_view(TCHAR_TO_UTF8(*Name))));
	}
	case EWbAct::LineColour:
	{
		const FWbVmLine* Line = M.Line(Action.A);
		if (!Line || Action.List.Num() == 0) { return false; }
		WS->LineColour.Add(Line->SimId, FMath::Clamp(Action.List[0], 1, 16));
		return true;
	}
	default: break;
	}
	OutProblem = TEXT("The game cannot do this yet.");
	return false;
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
	VehicleThingAt.Reset();
	if (Mode == 0 || !WS) { return; }
	// Night 3 (a region has 150 towns): the towns by id once a frame, not a search per place.
	TMap<FString, const FWbVmTown*> TownById;
	TownById.Reserve(M.Towns.Num());
	for (const FWbVmTown& Tw : M.Towns) { TownById.Add(Tw.Id, &Tw); }
	Ui->Things.Reserve(WS->Places.Num() + M.Vehicles.Num());
	for (const FWbUiPlace& Pl : WS->Places)
	{
		FWbWorldThing T;
		T.Id = Pl.Thing; T.Type = Pl.Type; T.Anchor = Pl.Anchor; T.MapPos = Pl.MapPos;
		if (Mode == 2)
		{
			if (Pl.Type == 3) { continue; }      // the simulation has no industries yet: a windmill is scenery
			T.Text = Pl.Name;
			T.Icon = Pl.Type == 0 ? TEXT("town") : Pl.Type == 4 ? TEXT("depot") : Pl.Type == 5 ? TEXT("industry") : TEXT("station");
			T.OpenKind = Pl.Type == 0 ? TEXT("town") : Pl.Type == 4 ? TEXT("depot") : Pl.Type == 5 ? TEXT("industry") : TEXT("station");
			T.OpenKey = Pl.Key;
			// A town reads from as far as the camera goes; a station only from nearer; a depot when pointed at or open.
			T.ShowWithin = Pl.Type == 0 ? 0.0f : 1300.0f;
			T.bOnDemand = Pl.Type == 4;
			if (Pl.Type == 0)
			{
				if (const FWbVmTown* const* Found = TownById.Find(Pl.Key)) { const FWbVmTown* Town = *Found; if (Town->bReal && Town->Population > 0) { T.Note = WbFmt::Int(Town->Population); } }
			}
			if (Pl.Type == 1) { for (const FWbVmStation& St : M.Stations) { if (St.Id == Pl.Key) { T.Text = St.Name; } } }
		}
		else
		{
			// The showcase: the prototype's sample labels, standing on the real things they name.
			if (Pl.Type == 4 || Pl.Type == 5) { continue; }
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
		VehicleThingAt.Add(V.SimTrain, Ui->Things.Add(T));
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

extern bool GWbUiInGame;
extern double GWbNewGameAt;


void UWbUiSubsystem::UpdateWorld()
{
	if (!Sim || !Ui || !WS) { return; }
	const std::shared_ptr<const wb::Snapshot> S = Sim->Snapshot();
	if (!S || !S->map) { return; }
	// Night 4 : the player's game is given the crash rule of Settings > Game when it starts,
	// and again when the switch changes (build-core's SetRules a1).
	// A new game (county, region, showcase) starts with Settings' rule; a loaded save keeps its own (build-core 25.14).
	if (GWbUiInGame && Mode == 2)
	{
		Ui->GameCrashes = WbUiSnapCrashes(*S);
		if (!bNewGameRulesDone && GWbNewGameAt > 0.0 && BornAt > GWbNewGameAt)
		{
			bNewGameRulesDone = true;
			GWbNewGameAt = -1.0;
			Sim->SetCrashes(Ui->Set.bCrashes);
			UE_LOG(LogWb, Display, TEXT("LogWb: interface: a new game: train crashes %s"), Ui->Set.bCrashes ? TEXT("on") : TEXT("off"));
		}
		if (Ui->CrashesAsk >= 0)
		{
			Sim->SetCrashes(Ui->CrashesAsk == 1);
			UE_LOG(LogWb, Display, TEXT("LogWb: interface: train crashes switched %s"), Ui->CrashesAsk == 1 ? TEXT("on") : TEXT("off"));
			Ui->CrashesAsk = -1;
		}
	}
	else { Ui->GameCrashes = -1; }
	if (Mode == 0) { Ui->Things.Reset(); Ui->Mini.bValid = false; return; }
	// The places (labels, pick boxes, the mini-map picture) follow the map. Track, stations and names at once; the land
	// alone (a town's new house: in a decades game every few moments) at most every five seconds.
	if (S->map.get() != WS->BuiltFor)
	{
		// Night 3: on a big map a rebuild is a frame's worth of work, so the towns' growth (the land's revision) waits
		// longer there: 5 s on a county, 20 s on a region; track and names (a station, a depot) still at once.
		const double LandEvery = S->map->map.width() > 1024 ? 20.0 : S->map->map.width() > 300 ? 10.0 : 5.0;
		const bool bNow = WS->BuiltFor == nullptr || S->map->track_revision != WS->BuiltTrackRev || S->map->meta_revision != WS->BuiltMetaRev || FPlatformTime::Seconds() - WS->BuiltAt > LandEvery;
		if (bNow) { WB_SCOPE(UiBuildPlaces); BuildPlaces(*S); }
	}
	// The mini-map's picture, drawn on a worker (BuildPlaces): made into a texture here once it is done.
	if (WS->MiniJob.IsValid() && WS->MiniJob->bDone)
	{
		const TSharedPtr<FWbUiWorldState::FMiniJob, ESPMode::ThreadSafe> Job = WS->MiniJob;
		WS->MiniJob.Reset();
		UTexture2D* Tex = Job->W > 0 && Job->H > 0 ? UTexture2D::CreateTransient(Job->W, Job->H, PF_B8G8R8A8, NAME_None, TConstArrayView64<uint8>(Job->Px.GetData(), Job->Px.Num())) : nullptr;
		if (Tex)
		{
			Tex->SRGB = true;
			Tex->Filter = TF_Bilinear;
			Tex->AddressX = TA_Clamp; Tex->AddressY = TA_Clamp;
			Tex->UpdateResource();
			WS->MiniTexture.Reset(Tex);
		}
	}
	if (bPlaceCamera && !WS->bCameraPlaced && WS->bHaveMainPlace && Frame > 8)      // after the camera's own start-up, which sets its default view
	{
		// A new game opens looking at its largest town. The camera's own start view and pan limits are still
		// the diorama's (cam.default.*, map.size_m = 512): until the camera takes them from the map, the
		// interface sets the limit through the tuning console and places the view once.
		WS->bCameraPlaced = true;
		if (GEngine) { GEngine->Exec(GetWorld(), *FString::Printf(TEXT("wb.Set map.size_m %d"), FMath::RoundToInt(FMath::Max(WS->MapSizeM.X, WS->MapSizeM.Y)))); }
		if (AWbCameraPawn* Cam = AWbCameraPawn::Get(this))
		{
			FWbCamPose Pose = AWbCameraPawn::DefaultPose();
			Pose.Look = WS->MainPlace;
			Pose.Dist = 760.0;
			WbUiTakeLoadedView(Pose);      // a saved game opens where the player was looking when it was saved
			Cam->SetDirected(Pose, true);
			Cam->ReleaseDirected();
			Cam->SetTarget(Pose);
		}
	}
	{ WB_SCOPE(UiClock); ApplyClock(*S); }
	// Quality pass (perf-cpu measured 3.6 to 4.1 ms a frame on the busy region): the model is read from the snapshot
	// at most eight times a second, or at once after the player did something; between, only what moves (the trains'
	// places, for their tags and pick boxes) is brought up to date. Money, loads and states do not need 60 Hz.
	const double NowS = FPlatformTime::Seconds();
	const bool bModelDue = Mode != 2 || bModelDirty || NowS - ModelReadAt >= 0.125 || WS->BuiltFor != LastModelPlaces;
	if (bModelDue)
	{
		{ WB_SCOPE(UiApplyReal); if (Mode == 2) { ApplyReal(*S); ApplyLap(TEXT("End")); ++ApplyCalls; SayWhatWasBuilt(); } else { ApplyDemo(*S); } }
		if (Mode == 2 && S->map)
		{
			// Night 5: does track join the first two rail stations? The guide says the train runs only then. Found
			// again when the track or the stations change.
			uint32 Ids[2] = { 0u, 0u };
			int32 Found = 0;
			for (const FWbVmStation& St : Ui->Model.Stations) { if (St.Platforms > 0 && Found < 2) { Ids[Found++] = uint32(FCString::Atoi64(*St.Id.Mid(1))); } }
			const FString JoinKey = Found < 2 ? FString() : FString::Printf(TEXT("%u-%u-%llu"), Ids[0], Ids[1], (unsigned long long)S->map->track_revision);
			if (JoinKey != WS->GuideJoinKey)
			{
				WS->GuideJoinKey = JoinKey;
				Ui->GuideRailJoin = Found < 2 ? -1 : FWbUiSimHost::StationsJoin(*S, Ids[0], Ids[1]) ? 1 : 0;
			}
		}
		ModelReadAt = NowS; bModelDirty = false; LastModelPlaces = WS->BuiltFor;
		{ WB_SCOPE(UiThings); UpdateThings(); }
	}
	else
	{
		WB_SCOPE(UiMoving);
		RefreshMoving(*S);
	}
}

void UWbUiSubsystem::SayWhatWasBuilt()
{
	// A depot, a road depot, a shipyard, an airport or a quay just built says what it is for, and its button takes the
	// next step (buy a vehicle there). The first reading of a game only notes what stands already.
	const FWbUiModel& M = Ui->Model;
	TSet<FString> Depots;
	TMap<FString, int32> Quays, Airports;
	for (const FWbVmDepot& Dp : M.Depots) { Depots.Add(Dp.Id); }
	for (const FWbVmStation& St : M.Stations)
	{
		for (const TPair<uint8, int32>& Pt : St.Parts) { if (Pt.Key == 5) { Quays.Add(St.Id, Pt.Value); } else if (Pt.Key == 6) { Airports.Add(St.Id, Pt.Value); } }
	}
	if (bKnownBuilt && Ui->bCanSave)
	{
		for (const FWbVmStation& St : M.Stations)
		{
			const int32* A = Airports.Find(St.Id); const int32* WasA = KnownAirports.Find(St.Id);
			if (A && (!WasA || *A > *WasA))
			{
				const FWbVmDepot* Hangar = M.Depots.FindByPredicate([](const FWbVmDepot& Dp) { return Dp.Mode == 3; });
				Ui->ShowSnack(TEXT("airport"), 1, WbT(TEXT("Airport built")), WbT(TEXT("Aircraft are bought at its hangar and fly between airports.")), WbT(TEXT("Buy an aircraft")), Ui->KeyText(TEXT("win.trains")), 12.0f,
					Hangar ? TEXT("depot:") + Hangar->Id : FString());
				break;
			}
			const int32* Q = Quays.Find(St.Id); const int32* WasQ = KnownQuays.Find(St.Id);
			if (Q && (!WasQ || *Q > *WasQ))
			{
				const FWbVmDepot* Yard = M.Depots.FindByPredicate([](const FWbVmDepot& Dp) { return Dp.Mode == 2; });
				Ui->ShowSnack(TEXT("dock"), 1, WbT(TEXT("Quay built")), Yard ? WbT(TEXT("Ships load and unload here. They are bought at your shipyard.")) : WbT(TEXT("Ships load and unload here. Build a shipyard to buy ships.")),
					Yard ? WbT(TEXT("Buy a ship")) : WbT(TEXT("Build a shipyard")), FString(), 12.0f, Yard ? TEXT("depot:") + Yard->Id : FString(TEXT("tool:water.shipyard")));
				break;
			}
		}
		for (const FWbVmDepot& Dp : M.Depots)
		{
			if (KnownDepots.Contains(Dp.Id) || Dp.Mode == 3) { continue; }      // a hangar comes with its airport, said above
			static const TCHAR* const What[3][3] = {
				{ TEXT("Depot built"), TEXT("Trains are bought and kept here."), TEXT("Buy a train") },
				{ TEXT("Road depot built"), TEXT("Buses and lorries are bought and kept here."), TEXT("Buy a bus or lorry") },
				{ TEXT("Shipyard built"), TEXT("Ships are bought and kept here. They load at quays, not here."), TEXT("Buy a ship") } };
			const int32 Mo = FMath::Clamp<int32>(Dp.Mode, 0, 2);
			Ui->ShowSnack(Mo == 2 ? TEXT("ship_depot") : Mo == 1 ? TEXT("road_depot") : TEXT("depot"), 1, WbT(What[Mo][0]), WbT(What[Mo][1]), WbT(What[Mo][2]), Ui->KeyText(TEXT("win.trains")), 12.0f, TEXT("depot:") + Dp.Id);
			break;
		}
	}
	KnownDepots = MoveTemp(Depots); KnownQuays = MoveTemp(Quays); KnownAirports = MoveTemp(Airports);
	bKnownBuilt = true;
}

void UWbUiSubsystem::RefreshMoving(const wb::Snapshot& S)
{
	// The trains where the railway draws them this frame (the same reading ApplyReal makes), their pick boxes, and the
	// anchors of their things; nothing else.
	FWbUiModel& M = Ui->Model;
	TMap<uint32, int32, TInlineSetAllocator<256>> TrainAt;
	for (int32 i = 0; i < int32(S.trains.size()); ++i) { TrainAt.Add(S.trains[i].id, i); }
	const wb::Content* Content = S.map ? S.map->content.get() : nullptr;
	WS->TrainBoxes.Reset();
	TMap<uint32, int32, TInlineSetAllocator<256>> VehicleOf;
	for (int32 v = 0; v < M.Vehicles.Num(); ++v)
	{
		FWbVmVehicle& V = M.Vehicles[v];
		if (V.SimTrain == 0xFFFFFFFFu || V.bInDepot) { continue; }
		const int32* Ti = TrainAt.Find(V.SimTrain);
		if (!Ti) { continue; }
		VehicleOf.Add(V.SimTrain, v);
		const wb::present::TrainView& T = S.trains[*Ti];
		const int32 NumVehicles = int32(T.vehicles.size());
		bool bAny = false;
		// Off the screen only the front is asked (its tag and the mini-map's dot): nothing points at a coach nobody sees.
		bool bNear = true;
		if (WS->View.bValid)
		{
			FVector2D Px;
			const FIntRect& Vr = WS->View.Rect;
			bNear = WS->View.Project(V.WorldPos, Px) && Px.X > Vr.Min.X - 600 && Px.X < Vr.Max.X + 600 && Px.Y > Vr.Min.Y - 600 && Px.Y < Vr.Max.Y + 600;
		}
		for (int32 k = 0; k < (bNear ? NumVehicles : FMath::Min(NumVehicles, 1)); ++k)
		{
			FWbRailVehicleInfo Info;
			if (!TrainVehicle(T.id, k, Info)) { break; }
			const FVector Pos = Wb::ToUE(Info.Position);
			const FVector Fwd = FVector(Info.Forward.X, -Info.Forward.Y, Info.Forward.Z).GetSafeNormal();
			const FVector Up = FVector(Info.Up.X, -Info.Up.Y, Info.Up.Z).GetSafeNormal();
			const double LengthM = Content && T.vehicles[k] < Content->vehicles.size() ? Content->vehicles[T.vehicles[k]].length_mm / 1000.0 : 12.0;
			FWbUiPickBox B;
			B.Thing = ThingId(TEXT("vehicle"), T.id);
			B.C = Pos + Up * 190.0;
			B.Ax = Fwd; B.Az = Up; B.Ay = FVector::CrossProduct(Up, Fwd).GetSafeNormal();
			B.Half = FVector(LengthM * 50.0, 150.0, 190.0);
			WS->TrainBoxes.Add(B);
			if (k == 0) { V.LabelAnchor = Pos + Up * 400.0; V.MapPos = FVector2f(float(Info.Position.X), float(Info.Position.Y)); V.WorldPos = Pos; V.WorldDir = Fwd; bAny = true; }
			if (k == FMath::Min(1, NumVehicles - 1)) { V.WorldPos = Pos; V.WorldDir = Fwd; }
		}
		if (!bAny && !T.path.empty())
		{
			double Pos[3], Dir[3];
			if (FWbUiSimHost::TrainPoint(S, T.id, 6.0, Pos, Dir))
			{
				V.WorldPos = Wb::ToUE(Pos[0], Pos[1], Pos[2]);
				V.WorldDir = FVector(Dir[0], -Dir[1], Dir[2]).GetSafeNormal();
				V.LabelAnchor = V.WorldPos + FVector(0.0, 0.0, 400.0);
				V.MapPos = FVector2f(float(Pos[0]), float(Pos[1]));
			}
		}
	}
	// The vehicles' things follow (UpdateThings kept where each one is).
	for (const auto& KV : VehicleOf)
	{
		const int32* At = VehicleThingAt.Find(KV.Key);
		if (!At || !Ui->Things.IsValidIndex(*At)) { continue; }
		const FWbVmVehicle& V = M.Vehicles[KV.Value];
		FWbWorldThing& Th = Ui->Things[*At];
		Th.Anchor = V.LabelAnchor; Th.MapPos = V.MapPos;
	}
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

// ------------------------------------------------------------------------------------------------ scripted building

void UWbUiSubsystem::CoreCommand(const TArray<FString>& A)
{
	// core track X0 Y0 X1 Y1 [late]     track dragged from the west edge of one tile to the west edge of another
	// core remove X0 Y0 X1 Y1
	// core platform X Y ew|ns LENGTH
	// core depot X Y n|e|s|w            the edge its track leaves by
	// Each is planned first, as the world's tools do; the plan's price or its problems go to the log and to expect.txt.
	if (!Sim || !WS || A.Num() < 4) { return; }
	const FString& What = A[1];
	// A track node is the middle of a tile edge: the west edge of tile (x, y) is at (8 x, 8 y + 4) metres.
	auto MmX = [&](int32 i) { return FCString::Atoi(*A[i]) * 8000; };
	auto MmY = [&](int32 i) { return FCString::Atoi(*A[i]) * 8000 + 4000; };
	wb::Command Command;
	if ((What == TEXT("track") || What == TEXT("remove")) && A.Num() >= 6) { Command = Sim->DragTrack(MmX(2), MmY(3), MmX(4), MmY(5), A.Contains(TEXT("late")), What == TEXT("remove")); }
	else if (What == TEXT("platform") && A.Num() >= 6) { Command = Sim->Platform(FCString::Atoi(*A[2]), FCString::Atoi(*A[3]), A[4] == TEXT("ns"), FCString::Atoi(*A[5])); }
	else if (What == TEXT("depot") && A.Num() >= 5) { Command = Sim->Depot(FCString::Atoi(*A[2]), FCString::Atoi(*A[3]), A[4] == TEXT("e") ? 1 : A[4] == TEXT("n") ? 2 : A[4] == TEXT("w") ? 3 : 0); }
	else if (What == TEXT("industry") && A.Num() >= 5)
	{
		// core industry <type id> X Y: an industry with its south-west tile there (a test map's freight)
		const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
		const wb::Content* Content = Snap && Snap->map ? Snap->map->content.get() : nullptr;
		int32 Type = -1;
		for (int32 i = 0; Content && i < int32(Content->industries.size()); ++i) { if (Str(Content->industries[i].id) == A[2]) { Type = i; } }
		if (Type < 0) { ExpectLog.Add(FString::Printf(TEXT("FAIL  line %d: core industry: no type %s"), ScriptLine, *A[2])); ++ExpectFailed; return; }
		Command = wb::cmd::place_industry(Type, FCString::Atoi(*A[3]), FCString::Atoi(*A[4]));
	}
	else if (What == TEXT("undo")) { Command = wb::cmd::undo(); }
	else { return; }
	Command.company = WS->Company;
	const wb::Plan Plan = Sim->Plan(Command);
	FString Rest;
	for (int32 i = 1; i < A.Num(); ++i) { Rest += (i > 1 ? TEXT(" ") : TEXT("")) + A[i]; }
	FString Result;
	const bool bEmpty = Plan.items.empty() && Plan.cost == 0;
	if (!Plan.ok())
	{
		Result = FString::Printf(TEXT("refused, %d problems, the first:"), int32(Plan.problems.size()));
		for (int32 i = 0; i < int32(Plan.problems.size()) && i < 2; ++i) { const wb::PlanProblem& Pr = Plan.problems[i]; Result += FString::Printf(TEXT(" %s at %d %d;"), UTF8_TO_TCHAR(FWbUiSimHost::ErrText(Pr.code)), Pr.x, Pr.y); }
	}
	else if (bEmpty) { Result = TEXT("nothing to build (the tool returned an empty command)"); }
	else
	{
		Sim->Submit(Command);
		Result = FString::Printf(TEXT("built, %d items, cost %lld"), int32(Plan.items.size()), int64(Plan.cost));
	}
	const bool bOk = Plan.ok() && !bEmpty;
	ExpectLog.Add(FString::Printf(TEXT("%s  line %d: core %s  (%s)"), bOk ? TEXT("PASS") : TEXT("FAIL"), ScriptLine, *Rest, *Result));
	ExpectFailed += bOk ? 0 : 1;
	UE_LOG(LogWb, Display, TEXT("LogWb: ui script: %s"), *ExpectLog.Last());
}
