// The first sixty seconds (night of 2026-11-22, helper "first"): the loading screen's work, the first view and the
// frame log.
//
// Why: the packaged game drew a mesh the moment it existed, even while its pipeline state (PSO) was still compiling
// (r.PSOPrecache.ProxyCreationStrategy=0 in DefaultEngine.ini), so the first sight of a town, a bridge, a train or the
// steam compiled its PSOs on the render thread: 20-60 ms frames, a black flicker on a FreeSync screen. The warm-up
// draws every mesh and material the game can show once, in front of the camera and behind the loading screen, in the
// ways the game draws them (instanced, as a ghost, on a procedural mesh, the steam system), waits until the engine's
// PSO precache queue is empty, then flies the camera over the map's places once; only then the player gets control.
//
// The first view: the camera starts over the best place (the largest town, framed with the water or woods next to
// it), easing in from a wider view to the normal zoom over two seconds. Any input or a script's `cam` ends the ease.
//
// The frame log (-wbframes, or the script's `frames`): every frame's time after control is handed over, with the
// script's phase, so a hitch can be named.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbWarmup.generated.h"

class UWbGame;
class FWbDraw;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UNiagaraComponent;
class UPrimitiveComponent;
class UMaterialInterface;
class UTexture2D;

UCLASS()
class WAYBILL_API AWbWarmup : public AActor
{
	GENERATED_BODY()

public:
	AWbWarmup();
	void Init(UWbGame* InGame);

	/** Starts the loading screen: at start-up (Seed 0: the map is already made) or for a new map (made behind it). */
	void Begin(uint64 NewSeed = 0, bool bThenPlay = false);
	/** True while the loading screen is up: the game takes no input and the script waits. */
	bool IsBusy() const { return Stage != EStage::Idle; }
	/** Every frame (the game's tick). Returns IsBusy(). */
	bool TickWarm(float Dt);

	/** The first view: eases from a wide view over the best place to the normal zoom; then the player has the camera. */
	void StartEase();
	void CancelEase() { EaseT = -1.0f; }
	/** The camera over the best place, wide, then the ease (a new map; the script's `firstview`). */
	void BeginFirstView();
	/** No warm-up (-nowarmup): control at once, the frame log from now. */
	void SkipToControl();
	bool IsEasing() const { return EaseT >= 0.0f; }
	/** The title screen's view: the best place, wider, the camera drifting slowly. */
	void PlaceTitle();
	/** The best place of the current map, in tiles (the largest town with water or woods, else varied land). */
	FVector2D BestPlace() const { return Best; }
	double BestYaw() const { return BestYawDeg; }
	void FindBestPlace();

	/** The loading screen's state (painted by FWbHud::Loading, Ui/WbTitle.cpp): its opacity (it fades out after),
	 *  the progress line 0..1, the line of what is being done (English; the draw layer translates). */
	float LoadingAlpha() const { return IsBusy() || bStill ? 1.0f : Fade; }
	/** Scripts: the loading screen held still at a progress with a line, for a picture (`loading 0.6 Planting_the_woods`, `loading off`). */
	void HoldStill(bool bOn, float P = 0.0f, const FString& Line = FString()) { bStill = bOn; if (bOn) { Shown = P; StatusText = Line; } else { Fade = 0.0f; } }
	float ShownProgress() const { return Shown; }
	/** The picture behind the loading screen (Content/Ui/loading.jpg, our own target picture), loaded once. */
	UTexture2D* Picture();
	const FString& StatusLine() const { return StatusText; }

	// ---- the frame log ----
	void SetPhase(const FString& P) { Phase = P; }
	/** Writes the frames since control into <out>/frames_<Name>.csv and a summary line into the log; resets. */
	void WriteFrames(const FString& Name);

	/** Off with -nowarmup (to measure without it). */
	static bool Enabled();

	// ---- the title over the demo railway (day of 2026-11-22, helper "title-demo") ----
	// The camera moves between the demo's best places (the junction, the terminus, the lake bridge, the passing loop,
	// the through station, the far terminus) and follows trains between them: slow orbits and follows, a glide when
	// the next place is near, a soft fade through the paper colour when it is far. A shot is chosen by the trains in
	// or coming into its view, so trains are in sight nearly all the time.
	void BeginTitle();
	void EndTitle();
	/** Every frame while the title is up over the demo; bCanFade: the title screen itself is up (no fade under Settings). */
	void TickTitle(float Dt, bool bCanFade);
	/** The paper over the world during a fade (0..1), and the caption of the current place (English). */
	float TitleFade() const { return bTitle ? TitleFadeA : 0.0f; }
	const TCHAR* TitleCaption() const;
	/** Scripts (`titleshot P`): a cut to the demo's place P (0 junction, 1 terminus, 2 bridge, 3 loop, 4 through
	 *  station, 5 other terminus) or, with -1, to a follow of the train nearest the bridge; the director goes on from there. */
	void ForceShot(int32 Place);
	/** The handbook's "Show me a working example": the demo's place for a handbook page (-1: none), the camera there on
	 *  the demo (bLoad: the demo is loaded first behind the loading screen; the map in play is left). */
	static int32 ExamplePlaceFor(const FString& Page);
	void ShowExample(int32 Place, bool bLoad);

private:
	enum class EStage : uint8 { Idle, Show, MakeMap, Spawn, Settle, Tour, Final };
	void SpawnBatch();
	void Clear();
	int32 Pending() const;
	void Status(const TCHAR* English) { StatusText = English; }

	UWbGame* Game = nullptr;
	EStage Stage = EStage::Idle;
	uint64 SeedToMake = 0;
	bool bPlayAfter = false;
	int32 StageFrames = 0;
	double StartedAt = 0.0, StageAt = 0.0;
	float Progress = 0.0f, Shown = 0.0f;
	float Fade = 1.0f;         // the loading screen fades out over the first frames of the game
	FString StatusText;
	TArray<FName> ToSpawn;
	int32 SpawnAt = 0;
	int32 TourAt = 0;
	int32 ViewFrames = 0;
	int32 QuickRun = 0;
	float TourMinMs = 1000.0f;
	TArray<FVector4> TourViews;    // x, y tiles, yaw, tiles across; the most important first (the budget may end the tour early)
	TArray<float> TourMs;          // fix-2a: the tour's frame times, for its typical frame (a capped screen's pace)
	int32 TourTimeouts = 0;        // views left at their frame limit (not quick again)
	bool bOldRule = false;         // fix-2a: -wbwarmold
	float CapFps = 0.0f;           // fix-2a: -wbcap=N
	double CapLast = 0.0;
	double Budget = 8.0;           // fix-2a: the loading screen's time box in seconds (warmup.budget_s)
	/** fix-2a: seconds the loading screen has left in its time box. */
	double TimeLeft(double Now) const { return Budget - (Now - StartedAt); }

	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> Warm;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GhostMid;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> PictureTex;
	bool bPictureTried = false;

	FVector2D Best = FVector2D(64, 64);
	double BestYawDeg = -45.0;
	float EaseT = -1.0f;
	double EaseFrom = 90.0, EaseTo = 40.0;

	// frame log
	bool bLog = false;
	bool bControl = false;
	double ControlAt = 0.0;
	FString Phase;
	struct FFrame { float Ms; float At; FString Phase; float Game = 0, Render = 0, Gpu = 0; };
	TArray<FFrame> Frames;
	int32 TotalOver = 0;
	bool bWarmedOnce = false;
	bool bStill = false;
	bool bLoadDemo = false;     // title-demo: the loading screen loads the demo instead of making a map
	int32 ExamplePlace = -1;    // title-demo: then the camera goes to this place of it

	// the title director
	struct FTitleShot
	{
		int32 Place = -1;       // index into the demo's places, or -1: following a train
		uint32 Train = 0;
		FVector2D Focus = FVector2D::ZeroVector, Drift = FVector2D::ZeroVector;
		double Yaw = 0.0, YawRate = 0.0, Tiles = 30.0, Len = 13.0;
	};
	enum class ETitle : uint8 { Run, Glide, FadeOut, Hold, FadeIn };
	FVector4 TitlePose(const FTitleShot& S, double T) const;
	FTitleShot NextShot();
	void SampleTrains(float Dt);
	bool bTitle = false;
	ETitle TitleStage = ETitle::Run;
	FTitleShot Shot, NextUp;
	double StillT = 0.0;     // how long the followed train has stood
	double ShotT = 0.0, StageT = 0.0, GlideLen = 4.0;
	int32 StageFramesT = 0, ShotsMade = 0, PlaceCycle = 0;
	FVector4 PoseFrom = FVector4(0, 0, 0, 30), PoseLast = FVector4(0, 0, 0, 30);
	FVector2D FollowFocus = FVector2D::ZeroVector;
	float TitleFadeA = 0.0f;
	double SampleT = 0.0, SampledAt = 0.0;
	TArray<uint32> TrainIds;
	TArray<FVector2D> TrainPos, TrainVel;
	TArray<int32> RecentPlaces;
	TArray<uint32> RecentTrains;
};
