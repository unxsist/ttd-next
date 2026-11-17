// Hosts the interface in the game: the Slate widget that paints it, the input pre-processor that
// decides between the interface and the world, the live-view cameras, the stand-in simulation feed,
// and the script runner used for review captures and measurements (docs/spikes/06-ui.md).
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "Ui/WbUi.h"
#include "WbUiSubsystem.generated.h"

class FWbUi;
class FWbUiSimHost;
class FSlateWindowElementList;
class IInputProcessor;
class SWidget;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UTexture;
struct FGeometry;
struct FWbRailVehicleInfo;
struct FWbUiWorldState;
namespace wb { struct Snapshot; }

/** feedback (F8, Shift+F8): a note , its boxes and the state of its capture (Ui/WbUiFeedback.cpp). */
struct FWbFeedbackBox { FVector2f A = FVector2f::ZeroVector, B = FVector2f::ZeroVector; FString Note; };   // device pixels
struct FWbFeedbackState
{
	int32 Stage = 0;          // 0 idle, 1 the shot with the interface asked, 2 the clean shot asked, 3 the overlay is open, 4 the marked shot asked
	int32 Wait = 0;           // frames before the next shot may be asked; -1 while one is on the way
	int32 Waited = 0;
	bool bQuick = false;
	FString Dir, Name;
	TArray<FWbFeedbackBox> Boxes;
	FString General;
	int32 Focus = -1;         // the note typed into: -1 the general note, else a box
	bool bDrag = false;
	FVector2f DragA = FVector2f::ZeroVector, DragB = FVector2f::ZeroVector, Pointer = FVector2f::ZeroVector;
	int32 PrevSpeed = 1;
	int32 ShotW = 0, ShotH = 0;
	FString Context;          // debug.json's fields taken the moment F8 was pressed
	FString ShotLine, Date;
	TArray<FWbRect> FieldRects;   // reference pixels, for clicks: [0] the general note, [1..] the boxes' notes
	FWbRect SaveRect, CancelRect, PanelRect;
	TArray<float> FrameMs;    // the last frames' times, a ring (FrameAt is the next slot)
	int32 FrameAt = 0;
	TCHAR KeyChar = 0;        // the last key's character as the key itself gives it, typed only when no character event comes
	bool bCharsCome = false;  // character events arrive (the root has the keyboard)
};

UCLASS()
class WAYBILL_API UWbUiSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UWbUiSubsystem();
	virtual ~UWbUiSubsystem() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UWbUiSubsystem, STATGROUP_Tickables); }

	FWbUi* GetUi() const { return Ui; }
	/** Vehicle VehicleIndex of a train of the simulation, as the railway draws it this frame. False when the railway draws none. */
	bool TrainVehicle(uint32 TrainId, int32 VehicleIndex, FWbRailVehicleInfo& Out) const;
	/**
	 * The thing in the world under a point of the screen (reference pixels), 0 for none: a world label
	 * first (bOutLabel), then the trains, then the station and the village's buildings.
	 */
	uint32 PickAt(const FVector2f& RefPx, bool* bOutLabel = nullptr, FVector* OutTop = nullptr) const;
	/** Takes the main camera to a place in map metres and lets go of whatever it was following. */
	void GoTo(const FVector2f& MapM);
	TSharedPtr<IInputProcessor> GetInput() const { return Input; }

	// ---- for the world's build tools (the engine side draws the ghost and the price and submits the command) ----
	/** The tool in hand: "track", "station", "depot", "remove", or empty for none; and its option (the strip above the bar). */
	FString GetTool() const;
	int32 GetToolOption() const;
	/** Called whenever the bar, a hotkey, Escape or a right-click changes the tool in hand. */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnToolChanged, const FString& /*Tool*/, int32 /*Option*/);
	FOnToolChanged OnToolChanged;
	/** The world's tools put the tool away themselves (after a depot is placed, say) or take one in hand. */
	void SetTool(const FString& Tool, int32 Option = 0);
	/** While a tool is being dragged: how much it is building and what it costs, for the strip above the bar (0 pieces: at rest). */
	void SetToolReadout(int32 Pieces, int64 Cost);
	/** The decades: the big curve the drag in hand makes (Plan::curves, docs/core/api.md 8.1): radius in metres and the speed it
	 *  allows in km/h (0, 0: none); NeededM, the least radius allowed there when the drag's curve is tighter (0: it fits). */
	void SetToolCurve(int32 RadiusM, int32 SpeedKmh, int32 NeededM = 0);
	/** Night 3: the demand map mode is on (N): the camera may rise higher to show the whole county. */
	bool IsDemandMap() const { return Ui && Ui->bDemand; }
	/** True while the pointer is over a pane of the interface or the interface holds the mouse: the tools must not act on that press. */
	bool IsPointerOverUi() const;
	/**
	 * rail (building): the pointer as the interface's input sees it, a real mouse or a script's: where it is on
	 * the viewport (pixels), and whether the left button is held on a press that began on the world (not on a
	 * pane). The build tools take their pointer from here. False before any pointer event.
	 */
	bool GetWorldPointer(FVector2D& OutViewportPx, bool& bOutLeftOnWorld) const;
	/** rail (signals): the train the player has selected (its window in front), for the ribbon of its reserved path. */
	bool GetSelectedTrain(uint32& OutTrainId) const;
	/** Called by the root widget: runs one interface frame and hands the draw list to Slate. */
	void Paint(FSlateWindowElementList& Out, int32& Layer, const FGeometry& Geometry);
	TSharedPtr<SWidget> GetRoot() const { return Root; }
	/** feedback (F8): the input processor hands every event here first; true when the note took it (the overlay is open). */
	bool FeedbackKey(const FKey& Key, bool bShift, bool bCtrl, bool bAlt, uint32 CharCode = 0);
	bool FeedbackChar(TCHAR Char);
	bool FeedbackMouse(int32 Kind, int32 Button, const FVector2f& DevicePx);     // Kind 0 move, 1 down, 2 up
	bool IsFeedbackOpen() const { return Fb.Stage != 0; }

	// ---- the menus (WbUiMenus.cpp) ----
	/**
	 * For the game mode, before a plain start builds its world: the main menu stands over the world of the newest
	 * saved game (OutSave), else over Marlvale (OutMap). Leaves both alone for a start that names a map, runs a
	 * script or the showcase. Also hands the player's settings that are read while a world is built (ground cover).
	 */
	static void MenuWorld(FString& InOutMap, FString& OutSave);

private:
	struct FLive { FString Id; int32 W = 0, H = 0; uint64 LastAsked = 0; uint64 LastRendered = 0; int32 Phase = 0; };

	void InstallCursors();
	void StartSimulation();
	void StepSimulation(float DeltaTime);
	// ---- the game as the interface reads it (WbUiGame.cpp) ----
	void RefreshView();
	void CheckAnchors();
	void WriteAnchors(const FString& Name);
	void UpdateWorld();
	void BuildPlaces(const wb::Snapshot& S);
	void ApplyClock(const wb::Snapshot& S);
	void ApplyReal(const wb::Snapshot& S);
	void ApplyDemo(const wb::Snapshot& S);
	void UpdateThings();
	void UpdateMini();
	void SetMode(int32 NewMode);
	/** Where a live view's camera stands this frame: the sunny side of the train, moved clear of whatever would hide it. */
	FVector LiveEye(const FString& LiveId, const FVector& Target, const FVector& Dir, float DeltaTime);
	void OpenDemoLayout();
	bool Expect(const TArray<FString>& A);
	/** What the player asked for, as commands to the simulation. False with a sentence when it cannot be done. */
	bool HandleAction(const struct FWbUiAction& Action, FString& OutProblem);
	bool HandleGameAction(const struct FWbUiAction& Action, FString& OutProblem);
	// ---- the menus (WbUiMenus.cpp) ----
	void LoadSettings();
	void SaveSettings() const;
	/** Applies a tab of the settings (-1: all of them, as a world starts). */
	void ApplySettings(int32 Tab, bool bStart);
	void ListSaves();
	bool SaveGame(const FString& Name, const FString& Kind, const FString& Over, FString& OutProblem);
	bool DeleteSave(const FString& File, FString& OutProblem);
	/** Leaves this world for another: the curtain is drawn first, the level opens two frames later. */
	void Travel(const FString& Options, const FString& What, const FString& Picture = FString(), const FString& Caption = FString());
	bool StartNewGame(const struct FWbUiAction& Action, FString& OutProblem);
	void AskPreview(int32 Seed);
	void PollPreview();
	void TickMenus(float DeltaTime);
	void DriftCamera(float DeltaTime);
	void EdgeScroll(float DeltaTime);
	void WriteThumb(int32 Width, int32 Height, const TArray<FColor>& Pixels);
	/** Scripts: one setting by its name in the settings file, applied (measurements of the graphics switches). */
	bool SetSettingByName(const FString& Name, int32 Value);
	/** Speeds as the player reads them: km/h, or mph (Settings, Game). */
	double SpeedPerMs() const;
	/** Scripts play the part of the world's build tools: "core track|platform|depot ..." plans and submits a building command. */
	void CoreCommand(const TArray<FString>& A);
	UTexture* LiveTextureFor(const FString& VehicleId, int32 W, int32 H);
	void UpdateLiveViews();
	void ApplyLiveSettings(USceneCaptureComponent2D* Capture) const;
	void RunScript();
	bool RunCommand(const FString& Line);
	void WriteProbe();
	void FinishScript();
	void OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Pixels);
	// feedback (F8)
	FWbFeedbackState Fb;
	void StartFeedback(bool bQuick);
	void TickFeedback();
	void PaintFeedback();
	bool FeedbackShot(int32 Width, int32 Height, const TArray<FColor>& Pixels);
	void FinishFeedback(bool bSave);
	FString FeedbackContext() const;
	FString FeedbackPoint(const FVector2f& DevicePx) const;

	FWbUi* Ui = nullptr;
	FWbUiWorldState* WS = nullptr;
	/**
	 * What the interface shows. 2: the running game, the simulation's truth and a calm screen (the default).
	 * 1: the showcase for stills (-wbdemo): the prototype's sample state over the world. 0: the prototype's
	 * state alone, for captures compared with the HTML prototype (scripts start here).
	 */
	int32 Mode = 2;
	bool bUiOff = false;          // scripts: draw nothing at all (the "no interface" side of a measurement)
	bool bPlaceCamera = false;    // a new game: the view is placed on the largest town once the map is read
	TSharedPtr<SWidget> Root;
	TSharedPtr<IInputProcessor> Input;
	FDelegateHandle ShotHandle;

	// Night 3: the demand map mode: the world dims and loses half its colour while the overlay is up.
	UPROPERTY(Transient)
	TObjectPtr<class APostProcessVolume> DemandLook;
	float DemandLookW = 0.0f;
	void UpdateDemandLook(float DeltaTime);

	// live views
	UPROPERTY(Transient)
	TObjectPtr<AActor> LiveHost;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneCaptureComponent2D>> LiveCaptures;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> LiveTargets;
	TArray<FLive> Lives;
	int32 LiveEvery = 4;          // a view renders at most every Nth frame (0 = frozen); spike 4's recommendation
	bool bLiveOnePerFrame = true; // at most one view renders in any frame, the one that has waited longest
	int32 LiveMode = 0;           // 0 full renderer (recommended), 1 light (no Lumen, fog, AO, bloom, TSR), 2 also no dynamic shadows
	float LiveResolution = 1.0f;  // share of the widget's device size
	float LiveMaxDistance = 0.0f; // metres; 0 = no distance culling
	int32 LiveExtra = 0;          // extra views rendered for measurements only
	uint64 Frame = 0;

	// the simulation's reader (the game's one simulation; a copy of its own only where there is no game map)
	FWbUiSimHost* Sim = nullptr;
	// the menus
	FString TravelOptions;
	FWbUiAction PendingNewGame;   // a new game waiting for its county to be made in its year
	double BornAt = 0.0;          // night 4: when this world began (a new game asked for before it gets the crash rule)
	bool bNewGameRulesDone = false;
	int32 TravelIn = -1;          // frames until the level opens (the curtain is drawn first)
	uint32 LoadingSerial = 0;     // the load (FWbLoading) whose curtain this world keeps up
	int32 LoadingFrames = 0;
	void TickLoading();
	void CopyToolLine(const struct FWbBuildState& St);
	/** Quality pass: the model is read at most 8 times a second (or at once when dirty); between, only what moves. */
	void RefreshMoving(const wb::Snapshot& S);
	/** Night 4: a depot, shipyard, airport or quay just built says what it is for and offers the next step. */
	void SayWhatWasBuilt();
	TSet<FString> KnownDepots;
	TMap<FString, int32> KnownQuays, KnownAirports;
	bool bKnownBuilt = false;
	bool bDemandCamSet = false;
	double ModelReadAt = -100.0;
	bool bModelDirty = true;
	const void* LastModelPlaces = nullptr;
	TMap<uint32, int32> VehicleThingAt;
	// What ApplyReal spends, by part (books, lines, stations, flows, industries, trains, towns, the rest), logged every 10 s.
	uint64 ApplyLapAt = 0;
	const TCHAR* ApplyLapName = TEXT("Start");
	TMap<FString, double> ApplyLaps, ApplyLapWorst;      // summed, and the worst single read of each part (perf-cpu: 18-25 ms spikes)
	int32 ApplyCalls = 0;
	void ApplyLap(const TCHAR* Next)
	{
		const uint64 Nw = FPlatformTime::Cycles64();
		const double Ms = FPlatformTime::ToMilliseconds64(Nw - ApplyLapAt);
		ApplyLaps.FindOrAdd(ApplyLapName) += Ms;
		double& Worst = ApplyLapWorst.FindOrAdd(ApplyLapName);
		Worst = FMath::Max(Worst, Ms);
		ApplyLapAt = Nw; ApplyLapName = Next;
	}   // a train's thing in Ui->Things (UpdateThings), for RefreshMoving
	void FillSampleToolLine(bool bRefused);
	/** Quality pass: what the interface costs the game thread, summed over 10 s and logged (ReportCost). */
	struct FCostAcc { double View = 0, Mini = 0, Pick = 0, Frame = 0, Flush = 0, Sim = 0, World = 0, Live = 0, Rest = 0, WorstPaint = 0, Since = 0; int64 Commands = 0; int32 Paints = 0, Ticks = 0; };
	FCostAcc UiCost, LastCost;
	void ReportCost();
	bool bToolLineSample = false;
	bool bWasLaying = false;
	// Quality pass: a new game's region being made for its year (perf-cpu's FWbRegionMaker; WbUiMenus.cpp)
	TSharedPtr<struct FWbRegionJob, ESPMode::ThreadSafe> RegionJob;
	FString RegionBase, RegionCompany;
	int32 RegionYear = 1935;     // scripts: "toolline sample", a stand-in line for review shots
	int32 AutosaveMonth = -1;     // the economy month the last autosave (or the start) was at
	double DriftT = 0.0;
	uint32 MenuTrain = 0xFFFFFFFFu;     // night 5: the train the main menu's camera rides along with
	double MenuTrainAt = -1000.0;
	int32 MenuTrainPick = 0;
	FString ThumbFor;             // the saved game whose picture the next screenshot is (no interface on it)
	bool bThumbPending = false;
	bool bDirectedByMenu = false;
	double SimDebt = 0.0;
	int32 SimSpeed = 1;

	// script
	TArray<FString> Script;
	int32 ScriptAt = 0;
	int32 ScriptWait = 0;
	bool bScript = false;
	FString PendingShot;
	bool bShotPending = false;
	bool bShotJpg = false;
	FString FilmName;             // a run of frames: one capture every FilmEvery frames, FilmLeft to go
	int32 FilmLeft = 0, FilmIndex = 0, FilmEvery = 1, FilmWait = 0;
	TArray<FString> ExpectLog;
	int32 ExpectFailed = 0, ScriptLine = 0;
	// scripted input through the input processor
	FVector2f XMouse = FVector2f(-1000.0f, -1000.0f), Marked = FVector2f::ZeroVector;
	bool XConsumed = false;
	// rail (building): xdrag, a press that glides from one place on the map to another and lets go
	double ScriptAtSeconds = -1.0;   // "at <seconds>": the script waits for the game's clock
	int32 XDragFrame = -1, XDragFrames = 0;
	bool XDragHold = false;       // ui: xdrag ... hold keeps the button down at the end
	FVector2D XDragFrom = FVector2D::ZeroVector, XDragTo = FVector2D::ZeroVector;
	bool MapToRef(const FVector2D& MapM, FVector2f& OutRefPx) const;
	void StepDrag();
	int32 XClickRelease = 0;
	int32 WaitForFrames = 0;
	int32 UndoCheckIn = 0;        // frames until the undo key's plan is asked again
	FString UndoAskedFor;         // night 5: the land, track and line revisions it was last asked for
	double FlowsReadAt = -100.0;  // night 3: when the demand flows were last read from a snapshot
	FKey XClickButton;
	FString PerfName;
	double PerfUntil = 0.0;
	TArray<float> PerfFrame, PerfGame, PerfRender, PerfGpu;
	TArray<FString> PerfRows;
};
