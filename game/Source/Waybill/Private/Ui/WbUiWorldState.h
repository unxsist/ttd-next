// Private to the interface's game side (WbUiSubsystem.cpp, WbUiGame.cpp): the camera of the frame being
// drawn, the places of the map, the shapes the pointer is tested against, and the anchor self-check.
#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"
#include "UObject/StrongObjectPtr.h"

#include <atomic>
#include <memory>

class UTexture2D;
struct FWbCamPose;
namespace wb { class Map; }

/** The land as a printed map, K pixels to a tile, BGRA, north up (the mini-map and the new game screen's previews). */
/** Stride (night 3, big maps): one pixel for every Stride tiles each way (K is then 1): a region's 4,096 tiles make 1,024 px. */
void WbUiMapPixels(const wb::Map& Map, int32 K, TArray<uint8>& OutBgra, bool bQuiet = false, int32 Stride = 1);
/** Once after a saved game was loaded: where the player was looking when it was saved. False: no view was kept. */
bool WbUiTakeLoadedView(FWbCamPose& InOutPose);
/** Process-wide: past the main menu (a game was started or loaded), across the change of world that brings it. */
extern bool GWbUiInGame;
/** Process-wide: a sentence for the next main menu (a saved game that could not be read), and whether the menu already fell back to Marlvale. */
extern FString GWbUiNote;
extern bool GWbUiMenuFellBack;

/** A county being made and drawn for the new game screen, on a thread of its own. */
struct FWbUiPreviewJob
{
	int32 Slot = 0, Seed = 0, UsedSeed = 0;
	bool bCoast = false;          // night 3: a coastal county (Sallowwold)    // slot 0 Marlvale, 1 the county of a seed
	std::atomic<bool> bDone{ false };
	bool bOk = false;
	FString Name, Note, Error, MapFile;
	TArray<uint8> Px;
	int32 W = 0, H = 0;
	TArray<TPair<FString, FVector2f>> Towns;   // name, where (0..1 from the north-west corner)
	struct FTier { FString Id, Name; int64 Start = 0; int32 Build = 1000, Running = 1000, Upkeep = 1000, Income = 1000, Recall = 0; bool bAuto = false, bDefault = false; };
	TArray<FTier> Tiers;                       // the difficulty tiers of the content
	struct FEra { FString Id, Name; int32 From = 0; };
	TArray<FEra> Eras;
	struct FPace { FString Id, Name; int32 Ticks = 0; bool bDefault = false; };
	TArray<FPace> Paces;
	int32 Size = 0, Year = 0;                  // a county being made for a new game: its size in tiles (0: the generator's own) and year
};

/** One camera: enough to put a world point on the screen and a screen point into the world. */
struct FWbUiView
{
	FMatrix ViewProj = FMatrix::Identity, InvViewProj = FMatrix::Identity;
	FIntRect Rect;
	FVector Origin = FVector::ZeroVector;
	double P00 = 1.0;          // the projection's horizontal scale: one pixel at distance d is 2 d / (P00 * width) wide
	uint64 Frame = 0;
	bool bValid = false;

	void Set(const FMatrix& InViewProj, const FIntRect& InRect, const FVector& InOrigin, double InP00, uint64 InFrame)
	{
		ViewProj = InViewProj; InvViewProj = InViewProj.Inverse(); Rect = InRect; Origin = InOrigin; P00 = InP00; Frame = InFrame;
		bValid = Rect.Width() > 0 && Rect.Height() > 0;
	}
	/** Viewport pixels. False behind the camera; Out then lies in the direction of the point, far off screen. */
	bool Project(const FVector& World, FVector2D& Out) const
	{
		const FVector4 R = ViewProj.TransformFVector4(FVector4(World, 1.0));
		const double Wd = Rect.Width(), Ht = Rect.Height();
		if (R.W > 1.0e-3)
		{
			const double Inv = 1.0 / R.W;
			Out.X = Rect.Min.X + (0.5 + R.X * 0.5 * Inv) * Wd;
			Out.Y = Rect.Min.Y + (0.5 - R.Y * 0.5 * Inv) * Ht;
			return true;
		}
		FVector2D Dir(R.X * Wd, -R.Y * Ht);
		if (!Dir.Normalize()) { Dir = FVector2D(0.0, 1.0); }
		Out = FVector2D(Rect.Min.X + Wd * 0.5, Rect.Min.Y + Ht * 0.5) + Dir * 1.0e5;
		return false;
	}
	/** The ray from the camera through a viewport pixel. */
	bool Ray(const FVector2D& Px, FVector& OutOrigin, FVector& OutDir) const
	{
		if (!bValid) { return false; }
		const double Nx = (Px.X - Rect.Min.X) / Rect.Width() * 2.0 - 1.0, Ny = 1.0 - (Px.Y - Rect.Min.Y) / Rect.Height() * 2.0;
		const FVector4 A = InvViewProj.TransformFVector4(FVector4(Nx, Ny, 1.0, 1.0)), B = InvViewProj.TransformFVector4(FVector4(Nx, Ny, 0.5, 1.0));
		if (FMath::Abs(A.W) < 1.0e-12 || FMath::Abs(B.W) < 1.0e-12) { return false; }
		const FVector Pa = FVector(A) / A.W, Pb = FVector(B) / B.W;
		OutOrigin = Origin;
		OutDir = (Pb - Pa).GetSafeNormal();
		return !OutDir.IsNearlyZero();
	}
};

/**
 * Hears the renderer set up the main view of every frame (game thread, inside the viewport's Draw, before
 * Slate paints): the matrix kept here is the one the world of this frame is drawn with. Labels are
 * projected with it, so they cannot lag the picture by a frame.
 */
class FWbUiViewExt : public FWorldSceneViewExtension
{
public:
	FWbUiViewExt(const FAutoRegister& AutoReg, UWorld* InWorld) : FWorldSceneViewExtension(AutoReg, InWorld) {}
	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override;
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override {}
	FWbUiView Last;
};

/** An oriented box in Unreal space (centimetres) that stands for a thing under the pointer. */
/** A building of the map as the interface's places use it (night 3: kept per tile chunk, with its ground height). */
struct FWbUiBuilding { FVector2D Pos = FVector2D::ZeroVector; double HalfX = 0.0, HalfY = 0.0, Height = 0.0; int32 Kind = INDEX_NONE; FString Id; int32 People = 0; double Z = 0.0; };
struct FWbUiPickBox { uint32 Thing = 0; FVector C = FVector::ZeroVector, Ax = FVector::ForwardVector, Ay = FVector::RightVector, Az = FVector::UpVector, Half = FVector::OneVector; };

/** Something tall enough to hide a train from a live view's camera: an upright box, Unreal space. */
struct FWbUiOccluder { FVector Min = FVector::ZeroVector, Max = FVector::ZeroVector; };

/** A town, a station or a landmark of the map: made once per map, drawn as a world thing every frame. */
struct FWbUiPlace
{
	uint32 Thing = 0;
	uint8 Type = 0;            // 0 town, 1 station, 3 landmark
	FString Key, Name;
	FVector Anchor = FVector::ZeroVector;
	FVector2f MapPos = FVector2f::ZeroVector;
};

struct FWbUiWorldState
{
	FString GuideJoinKey;      // night 5: the stations and track revision the guide's join answer was found for
	TSharedPtr<FWbUiViewExt, ESPMode::ThreadSafe> Ext;
	FWbUiView View;                 // the camera the labels of this frame are drawn with
	FWbUiView Reference;            // the same frame's camera by the other route (the player's projection), for the self-check
	bool bFromRenderer = false;

	const void* BuiltFor = nullptr; // the map snapshot the places were made from
	uint32 BuiltTrackRev = 0, BuiltMetaRev = 0;
	double BuiltAt = -100.0;
	TArray<FWbUiPlace> Places;
	TArray<FWbUiPickBox> StaticBoxes, TrainBoxes;
	TArray<FWbUiOccluder> Occluders;
	std::shared_ptr<void> PlaceChunks;
	uint32 MiniTrackRev = 0xFFFFFFFFu; double MiniAt = -1000.0;   // night 3: when the mini-map picture was last drawn   // night 3: the places' per-chunk cache (WbUiGame.cpp, FWbUiPlaceChunks), made and freed there
	TStrongObjectPtr<UTexture2D> MiniTexture;
	// Quality pass: the mini-map's picture is drawn on a worker (a region is 16 million tiles: 70 to 90 ms on the game
	// thread every minute); the game thread only makes the texture when it is done.
	struct FMiniJob { TArray<uint8> Px; int32 W = 0, H = 0; std::atomic<bool> bDone{ false }; };
	TSharedPtr<FMiniJob, ESPMode::ThreadSafe> MiniJob;
	FVector2f MapSizeM = FVector2f(512.0f, 512.0f);

	// How far a lap is, learnt per train from one departure to the next arrival (the simulation does not say).
	struct FLap { uint32 Train = 0; int64 OdoAtStart = -1; int64 LegMm = 0; bool bMoving = false; };
	TArray<FLap> Laps;
	FLap& Lap(uint32 Train)
	{
		for (FLap& L : Laps) { if (L.Train == Train) { return L; } }
		FLap New; New.Train = Train;
		return Laps.Add_GetRef(New);
	}

	// The anchor self-check: where each label's foot was drawn against where its anchor projects.
	struct FCheck { int64 Frames = 0, StaleFrames = 0, Labels = 0; double WorstProjected = 0.0, WorstDrawn = 0.0, SumProjected = 0.0, SumDrawn = 0.0; FString WorstAt; };
	FCheck Check;

	// Live views: where each camera stands, eased, and which side it chose.
	struct FLiveCam { FString Id; FVector Eye = FVector::ZeroVector; int32 Choice = -1; bool bHave = false; uint64 Evaluated = 0; };
	TArray<FLiveCam> LiveCams;
	FVector SunDir = FVector(0.4, 0.5, 0.75);       // toward the sun, Unreal space
	uint64 SunRead = 0;

	FString TestAlert;              // a vehicle id: scripts force an alert on it to exercise the callout and the edge arrow

	// ---- playing (slice 1) ----
	uint8 Company = 0;              // the player's company
	// What the simulation does not keep: a number for a line and a train until they are named, a line's colour.
	TMap<uint32, int32> LineNumber, LineColour, TrainNumber;
	int32 LinesSeen = 0, TrainsSeen = 0;
	TMap<uint32, bool> TownVisited; // to tell the first train's arrival from a town that had one already
	TSet<uint32> StoppedTrains;     // trains standing in a depot they were sent to (to say so once when one arrives)
	TSet<int32> OnSaleEngines;      // the decades: engines on sale when last looked (a new one is said once, calmly)
	int32 OnSaleYear = -1;
	// A line that was asked for and has not appeared in a snapshot yet, and what to do with it when it does.
	struct FPendingLine { bool bOn = false; TArray<int32> Types; uint32 Depot = 0xFFFFFFFFu; FString Name; double Since = 0.0; TSet<uint32> Known; };
	FPendingLine Pending;
	// A train asked for with a new line: the simulation sells a train only for a line with two stops, so it
	// is bought when the player has given the line its stations and finishes.
	struct FBuyWhenReady { bool bOn = false; uint32 Line = 0xFFFFFFFFu, Depot = 0xFFFFFFFFu; };
	FBuyWhenReady BuyWhenReady;
	// Where a new game opens: the largest town (until the simulation publishes its towns: the thickest cluster of houses).
	FVector2D MainPlace = FVector2D::ZeroVector;
	bool bHaveMainPlace = false, bCameraPlaced = false;

	// ---- the menus ----
	TMap<FString, TStrongObjectPtr<UTexture2D>> Thumbs;            // saved games' pictures, by file
	TStrongObjectPtr<UTexture2D> Preview[6];                       // the new game screen's maps: Marlvale, a county from a seed, the 4 km Marlvale, Hollowbrook
	TSharedPtr<FWbUiPreviewJob, ESPMode::ThreadSafe> Job[6];
	TSharedPtr<FWbUiPreviewJob, ESPMode::ThreadSafe> MakeJob;     // the county of a new game, made as it stands in its starting year
};
