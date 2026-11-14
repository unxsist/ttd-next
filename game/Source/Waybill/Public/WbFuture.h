// The year 2050, and what the film of two years needs: one actor, switched on by the map.
//
//   - A map that brings a maglev route (content/maps/<map>_guideway.txt) gets its guideway, station
//     and train (WbMaglev.h). A map without one gets nothing: the 1905 game is untouched.
//   - A map of 2050 (its name ends in _2050) is lit by the same sun through cleaner air: the look's
//     tuning for that year is Content/Data/tune_2050.txt, read by FWbTune after the project's own.
//     At dusk (the tuning value future.dusk, 0 to 1) windows and lamps come on: every emissive slot
//     of the buildings is turned up, and street lamps stand along the town's streets.
//   - -wbfilmrail lays the first railway a new player would (Madderbridge to Elmby, two stations, a
//     depot, an express on a line between them) through the game's own commands, so the film has a
//     1905 train on the county that ships without a railway. The world rebuilds as it does in play.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbMaglev.h"
#include "WbFuture.generated.h"

class FWbUiSimHost;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UCLASS()
class WAYBILL_API AWbFuture : public AActor
{
	GENERATED_BODY()

public:
	AWbFuture();
	virtual ~AWbFuture() override;
	static AWbFuture* Get(const UObject* WorldContext);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	bool HasMaglev() const { return Maglev.IsBuilt(); }
	/** Seconds after the maglev leaves its station on the outward trip (WbDirector.h, mt=). */
	void SetMaglevTime(double Seconds) { if (Maglev.IsBuilt()) { Maglev.SetTime(Seconds); } }
	double GetMaglevTime() const { return Maglev.GetTime(); }
	bool GetMaglevCar(int32 Index, FVector& OutPos, FVector& OutForward, double& OutSpeed) const;
	/** The year the loaded map is of (1905 unless its name says otherwise). */
	static int32 EraOfMap(const FString& MapName);

private:
	void StepFilmRail();
	void LightWorks();
	void ApplyDusk();

	FWbMaglev Maglev;
	FString MapName;

	// -wbfilmrail
	FWbUiSimHost* Host = nullptr;      // owned; deleted in the destructor (the type is not known to the generated code)
	int32 FilmStep = -1;
	uint32 FilmWaitTick = 0;
	uint32 FilmLine = 0xFFFFFFFFu;
	double FilmLog = 0.0;
	bool bFilmDone = false;

	// dusk
	struct FLit { TWeakObjectPtr<UMaterialInstanceDynamic> Material; float Base = 1.0f; bool bWindow = false; };
	TArray<FLit> Lit;
	TArray<TWeakObjectPtr<UPointLightComponent>> Lamps;
	float AppliedDusk = -1.0f;
	bool bDuskCollected = false;
	bool bTickOrderSet = false;
};
