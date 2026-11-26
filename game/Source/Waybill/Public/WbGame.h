// The game: one world subsystem that owns the core, the clock, the drawn world, the tools, the interface, the
// scripted player and the F8 note tool. Everything happens in its Tick, in a fixed order:
//   input (already delivered) -> camera -> tools (test while pointing) -> core ticks -> drawing what changed -> interface.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WbCore.h"
#include "WbSettings.h"
#include "WbGame.generated.h"

class AWbLand;
class AWbRail;
class AWbTrains;
class AWbCameraRig;
class FWbTools;
class FWbHud;
class FWbScript;
class FWbFeedback;
class FWbAssets;
class FWbDraw;
class FWbChain;     // 2a: the first chain (WbChain.h)
class AWbChainDraw;     // 2a
class AWbSky;
class AWbBuildFx;
class AWbWorld;
class AWbWarmup;     // first-view
class AWbSignals;     // 1c
class IInputProcessor;
class SWidget;
class FSlateWindowElementList;
struct FGeometry;

/** What the dock on the right shows (docs/steps/1b section 7). */
enum class EWbPanel : uint8 { None, Train, Depot, Station, TrainList, Works /* 2a ui-panels: a camp or a works, by its works id */, Town /* 2b ui-age: a town, by its id */ };

/** The game's screens over the world. */
enum class EWbScreen : uint8 { None, Menu, Settings };

UCLASS()
class WAYBILL_API UWbGame : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UWbGame();
	virtual ~UWbGame() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UWbGame, STATGROUP_Tickables); }

	static UWbGame* Get(const UObject* WorldContext);

	// ---- the core ----
	wbg::Core& Core() { return *CoreSim; }
	const wbg::Core& Core() const { return *CoreSim; }
	/** A new map from a seed (128 x 128 in 1a). The view is rebuilt, the camera goes to the middle. */
	void NewMap(uint64 Seed);
	/** 1c (scripts): a saved game from a file (a bare name is looked for in Content/Data); false when refused. */
	bool LoadGame(const FString& File);
	/** title-demo: the demo railway (Content/Data/demo.wbsave, tools/game/make_demo.sh) is the loaded game and the
	 *  title runs over it; "Explore this railway" plays on it, "New map" leaves it. */
	bool IsDemo() const { return bDemo; }
	/** title-demo: the handbook's "Show me a working example" for a demo place: on the demo the camera goes there; on
	 *  another map a first click arms it (the map would be left) and a second within 5 s loads the demo there. */
	void ShowExample(int32 Place);
	bool ExampleArmed(int32 Place) const { return ExampleArm == Place && FPlatformTime::Seconds() - ExampleArmAt < 5.0; }
	uint64 GetSeed() const { return Seed; }
	/** Sends a command: runs it in the core, redraws what changed. Returns the outcome. */
	wbg::Result Exec(const wbg::Cmd& Cmd);
	/** Step 3 round 2: every command sent to the core counts here (the guide shows its next step at once after one). */
	int32 ExecSerial = 0;
	FIntPoint MissStation = FIntPoint(-1, -1);     // s3b-game-c: a station built off the guide's place (its reach flashed red)
	double LastCamAt = -1e9;     // 3b (the blind tester): when the player last moved the camera (pan, grab, zoom, turn)
	double PickEndedAt = -1e9;     // step 3 round 2: when order picking last ended by itself
	bool Undo();
	bool Redo();

	// ---- the clock: 0 paused, 1 normal, 4 fast ----
	int32 GetSpeed() const { return Speed; }
	void SetSpeed(int32 InSpeed);

	// ---- screens ----
	EWbScreen GetScreen() const { return Screen; }
	void SetScreen(EWbScreen S);
	bool InGame() const { return bInGame; }
	void EnterGame() { bInGame = true; SetScreen(EWbScreen::None); }
	void LeaveGame() { bInGame = false; SetScreen(EWbScreen::Menu); }     // first-view: scripts show the title screen as at start

	// ---- what the systems share ----
	AWbLand* GetLand() const { return Land; }
	AWbRail* GetRail() const { return Rail; }
	AWbTrains* GetTrains() const { return Trains; }
	AWbCameraRig* GetRig() const { return Rig; }
	AWbBuildFx* GetFx() const { return Fx; }
	/** world-game: rivers, rocks, roads, houses and town names (WbWorld.h). */
	AWbWorld* GetScenery() const { return Scenery; }
	AWbWarmup* GetWarmup() const { return Warmup; }     // first-view: loading screen, warm-up, first view (WbWarmup.h)
	AWbSignals* GetSignals() const { return Signals; }     // 1c: signals, reserved paths, wrecks, cards (WbSignals.h)
	FWbTools& Tools() { return *ToolsPtr; }
	FWbHud& Hud() { return *HudPtr; }
	FWbAssets& Assets() { return *AssetsPtr; }
	FWbSettings& Settings() { return Set; }
	void ApplySettings();
	void SaveSettings() const;
	/** s3b-sharp: F7, the motion check: anti-aliasing off, the steam off, sharper motion (TSR), then the normal picture. */
	void CycleMotionCheck();
	FWbScript* GetScript() const { return ScriptPtr; }
	FWbFeedback& Feedback() { return *FeedbackPtr; }
	/** 2a: the chain's views and actions for the interface (WbChain.h). */
	FWbChain& Chain() { return *ChainPtr; }
	const FWbChain& Chain() const { return *ChainPtr; }
	AWbChainDraw* GetChainDraw() const { return ChainDraw; }     // 2a: camps, works, piles, the Works ghost

	/** The pointer on the viewport in device pixels (real mouse or the script's), and whether it is on the viewport. */
	FVector2f Pointer = FVector2f(-1000.0f, -1000.0f);
	bool bPointerIn = false;
	/** The viewport's size in device pixels (last frame). */
	FVector2f ViewSize = FVector2f(1920.0f, 1080.0f);
	bool bGrid = false;
	void SetGrid(bool bOn);

	// ---- input, from the input processor (and the script) ----
	/** Kind 0 move, 1 down, 2 up. Button 0 left, 1 right, 2 middle. True when the game took it. */
	bool OnMouse(int32 Kind, int32 Button, const FVector2f& DevicePx, bool bCtrl, bool bShift);
	bool OnWheel(float Delta, const FVector2f& DevicePx);
	bool OnKey(const FKey& Key, bool bDown, bool bCtrl, bool bShift, bool bAlt, bool bRepeat);
	bool OnChar(TCHAR Char);
	bool bCtrlHeld = false;
	bool bShiftHeld = false;

	// ---- 1b: the dock, the selection, orders ----
	EWbPanel Panel = EWbPanel::None;
	uint32 PanelId = 0;             // the train, depot or station shown
	int32 SelOrder = -1;            // the train panel's selected order line (-1 none: Add stop adds at the end)
	uint32 DepotSel = 0;            // the depot panel's selected train
	bool bBuyList = false;          // the depot panel shows "New vehicle"
	bool bFollow = false;           // the camera follows the open train
	bool bRenaming = false;         // the station panel's name is being typed
	FString RenameText;
	void OpenPanel(EWbPanel P, uint32 Id);
	void ClosePanel();
	/** Add stop: a click on a station or depot while picking (FWbTools, tool Pick). */
	void AddOrderPicked(uint32 Station, uint32 Depot);
	/** A click on the world with no tool: opens the train, depot or station under the pointer. */
	bool ClickWorld();
	/** The sentence of a train's status (English; the draw layer translates it). */
	FString TrainStatusText(const wbg::TrainInfo& T) const;
	FString StationName(uint32 Id) const;
	/** The train under a pixel (device), 0 none. */
	uint32 TrainAt(const FVector2f& Px) const;
	/** A command from a panel: runs it, and says why not in the hint line when refused. */
	wbg::Result PanelExec(const wbg::Cmd& Cmd);

	/** A control of the interface was used (its id: tool_track, undo, speed_4, menu_quit, set_lang_nl, ...). */
	void Action(FName Id);
	/** Drawn last over the interface (the F8 note). */
	void PaintOverlay(FWbDraw& D);

	/** Called by the root widget: one interface frame. */
	void Paint(FSlateWindowElementList& Out, int32& Layer, const FGeometry& Geometry);
	TSharedPtr<SWidget> GetRoot() const { return Root; }
	TSharedPtr<IInputProcessor> GetInput() const { return Input; }

	/** Frame times of the last frames (ms), for F8 and the perf readout. */
	TArray<float> FrameMs;
	int32 FrameAt = 0;
	FString LastRedraw;     // fix-2a: the last redraw's cost, step by step (the build cost log line)
	bool bNoteLastFrame = false;     // fix-2a: the F8 note's frames are kept out of FrameMs
	int32 MotionCheck = 0;     // s3b-sharp: F7 (CycleMotionCheck)
	/** Measured game, render and GPU time of the last frame (ms). */
	float LastGameMs = 0, LastRenderMs = 0, LastGpuMs = 0;

private:
	void StartWorld();
	void StepClock(float DeltaTime);
	void RefreshView(bool bAll);
	void TickKeys(float DeltaTime);

	// Plain objects, owned (deleted in Deinitialize): raw pointers, as the class is a UObject.
	wbg::Core* CoreSim = nullptr;
	FWbTools* ToolsPtr = nullptr;
	FWbHud* HudPtr = nullptr;
	FWbAssets* AssetsPtr = nullptr;
	FWbScript* ScriptPtr = nullptr;
	FWbFeedback* FeedbackPtr = nullptr;
	FWbChain* ChainPtr = nullptr;     // 2a
	FWbSettings Set;

	UPROPERTY(Transient) TObjectPtr<AWbLand> Land;
	UPROPERTY(Transient) TObjectPtr<AWbRail> Rail;
	UPROPERTY(Transient) TObjectPtr<AWbTrains> Trains;
	UPROPERTY(Transient) TObjectPtr<AWbCameraRig> Rig;
	UPROPERTY(Transient) TObjectPtr<AWbSky> Sky;
	UPROPERTY(Transient) TObjectPtr<AWbBuildFx> Fx;
	UPROPERTY(Transient) TObjectPtr<AWbWorld> Scenery;     // world-game
	UPROPERTY(Transient) TObjectPtr<AWbWarmup> Warmup;     // first-view
	UPROPERTY(Transient) TObjectPtr<AWbSignals> Signals;     // 1c
	UPROPERTY(Transient) TObjectPtr<AWbChainDraw> ChainDraw;     // 2a
	/** Where each undo step's build began (the build animation's ripple runs back from there on undo). */
	TArray<FVector2D> UndoOrigins, RedoOrigins;

	TSharedPtr<SWidget> Root;
	TSharedPtr<IInputProcessor> Input;
	FDelegateHandle ShotHandle;
	void OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Pixels);

	uint64 Seed = 1;
	uint64 SeenRevision = 0;
	int32 Speed = 1;
	double TickDebt = 0.0;
	EWbScreen Screen = EWbScreen::Menu;
	EWbScreen ScreenBack = EWbScreen::None;
	bool bInGame = false;
	bool bDemo = false;     // title-demo
	int32 ExampleArm = -1;
	double ExampleArmAt = 0.0;
	bool bStarted = false;
	TSet<FKey> Held;
	// buttons held on the world (camera drags)
	bool bRightDrag = false, bMiddleDrag = false;
	FVector2f DragFrom = FVector2f::ZeroVector;
	float DragMoved = 0.0f;
	double MenuDrift = 0.0;
};
