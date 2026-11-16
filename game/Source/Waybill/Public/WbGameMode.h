#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WbSimBridge.h"
#include "WbGameMode.generated.h"

/**
 * Builds the world in code on the empty Entry map: there are no level assets.
 * Owns the simulation bridge and moves the game clock: one Advance() per frame.
 */
UCLASS()
class WAYBILL_API AWbGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWbGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The simulation, or null when the map could not be loaded and the stand-in is shown. */
	FWbSimBridge* GetSim() const { return Sim.IsValid() && Sim->IsLoaded() ? Sim.Get() : nullptr; }
	static FWbSimBridge* GetSim(const UObject* WorldContext);

private:
	void ApplyRendererSettings();
	TUniquePtr<FWbSimBridge> Sim;
	double LoadedAt = -1.0;   // perf-cpu: when the world was made (the loading curtain waits for the first view to be whole)
	TArray<FIntRect> GreensDirty;   // parks item: where the town changed, for the town greens (Tick)
	double GreensNext = 0.0;
	/** parks item: the town greens worked out again where the town changed, a few blocks a frame (WbTownGreens.h). */
	void TickGreens();
};
