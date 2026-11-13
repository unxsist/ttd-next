// Hosts the interface in the game: the Slate widget that paints it, the input pre-processor that
// decides between the interface and the world, the live-view cameras, the stand-in simulation feed,
// and the script runner used for review captures and measurements (docs/spikes/06-ui.md).
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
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
	/** Called by the root widget: runs one interface frame and hands the draw list to Slate. */
	void Paint(FSlateWindowElementList& Out, int32& Layer, const FGeometry& Geometry);
	TSharedPtr<SWidget> GetRoot() const { return Root; }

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
	UTexture* LiveTextureFor(const FString& VehicleId, int32 W, int32 H);
	void UpdateLiveViews();
	void ApplyLiveSettings(USceneCaptureComponent2D* Capture) const;
	void RunScript();
	bool RunCommand(const FString& Line);
	void WriteProbe();
	void FinishScript();
	void OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Pixels);

	FWbUi* Ui = nullptr;
	FWbUiWorldState* WS = nullptr;
	/**
	 * What the interface shows. 2: the running game, the simulation's truth and a calm screen (the default).
	 * 1: the showcase for stills (-wbdemo): the prototype's sample state over the world. 0: the prototype's
	 * state alone, for captures compared with the HTML prototype (scripts start here).
	 */
	int32 Mode = 2;
	bool bUiOff = false;          // scripts: draw nothing at all (the "no interface" side of a measurement)
	TSharedPtr<SWidget> Root;
	TSharedPtr<IInputProcessor> Input;
	FDelegateHandle ShotHandle;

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
	int32 XClickRelease = 0;
	FKey XClickButton;
	FString PerfName;
	double PerfUntil = 0.0;
	TArray<float> PerfFrame, PerfGame, PerfRender, PerfGpu;
	TArray<FString> PerfRows;
};
