// Hosts the interface in the game: the Slate widget that paints it, the input pre-processor that
// decides between the interface and the world, the live-view cameras, the stand-in simulation feed,
// and the script runner used for review captures and measurements (docs/spikes/06-ui.md).
#pragma once

#include "CoreMinimal.h"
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
	/** A vehicle of the train the railway draws for slot 0 (the express) or 1 (the goods). False when the railway draws none. */
	bool RailVehicle(int32 Slot, int32 VehicleIndex, FWbRailVehicleInfo& Out) const;
	/** Called by the root widget: runs one interface frame and hands the draw list to Slate. */
	void Paint(FSlateWindowElementList& Out, int32& Layer, const FGeometry& Geometry);
	TSharedPtr<SWidget> GetRoot() const { return Root; }

private:
	struct FLive { FString Id; int32 W = 0, H = 0; uint64 LastAsked = 0; uint64 LastRendered = 0; int32 Phase = 0; };

	void InstallCursors();
	void StartSimulation();
	void StepSimulation(float DeltaTime);
	void ApplySnapshot();
	UTexture* LiveTextureFor(const FString& VehicleId, int32 W, int32 H);
	void UpdateLiveViews();
	void ApplyLiveSettings(USceneCaptureComponent2D* Capture) const;
	void RunScript();
	bool RunCommand(const FString& Line);
	void WriteProbe();
	void FinishScript();
	void OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Pixels);

	FWbUi* Ui = nullptr;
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

	// stand-in simulation host
	FWbUiSimHost* Sim = nullptr;
	bool bSimOverlay = true;
	double SimDebt = 0.0;
	int32 SimSpeed = 1;

	// script
	TArray<FString> Script;
	int32 ScriptAt = 0;
	int32 ScriptWait = 0;
	bool bScript = false;
	FString PendingShot;
	bool bShotPending = false;
	FString PerfName;
	double PerfUntil = 0.0;
	TArray<float> PerfFrame, PerfGame, PerfRender, PerfGpu;
	TArray<FString> PerfRows;
};
