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
class AWbSky;
class AWbBuildFx;
class IInputProcessor;
class SWidget;
class FSlateWindowElementList;
struct FGeometry;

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
	uint64 GetSeed() const { return Seed; }
	/** Sends a command: runs it in the core, redraws what changed. Returns the outcome. */
	wbg::Result Exec(const wbg::Cmd& Cmd);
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

	// ---- what the systems share ----
	AWbLand* GetLand() const { return Land; }
	AWbRail* GetRail() const { return Rail; }
	AWbTrains* GetTrains() const { return Trains; }
	AWbCameraRig* GetRig() const { return Rig; }
	AWbBuildFx* GetFx() const { return Fx; }
	FWbTools& Tools() { return *ToolsPtr; }
	FWbHud& Hud() { return *HudPtr; }
	FWbAssets& Assets() { return *AssetsPtr; }
	FWbSettings& Settings() { return Set; }
	void ApplySettings();
	void SaveSettings() const;
	FWbScript* GetScript() const { return ScriptPtr; }
	FWbFeedback& Feedback() { return *FeedbackPtr; }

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
	FWbSettings Set;

	UPROPERTY(Transient) TObjectPtr<AWbLand> Land;
	UPROPERTY(Transient) TObjectPtr<AWbRail> Rail;
	UPROPERTY(Transient) TObjectPtr<AWbTrains> Trains;
	UPROPERTY(Transient) TObjectPtr<AWbCameraRig> Rig;
	UPROPERTY(Transient) TObjectPtr<AWbSky> Sky;
	UPROPERTY(Transient) TObjectPtr<AWbBuildFx> Fx;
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
	bool bStarted = false;
	TSet<FKey> Held;
	// buttons held on the world (camera drags)
	bool bRightDrag = false, bMiddleDrag = false;
	FVector2f DragFrom = FVector2f::ZeroVector;
	float DragMoved = 0.0f;
	double MenuDrift = 0.0;
};
