// Sun, sky, clouds, haze, exposure and the season clock.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbSeason.h"
#include "WbSky.generated.h"

class UDirectionalLightComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UVolumetricCloudComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class UMaterialParameterCollection;
class UMaterialInstanceDynamic;
class FWbTune;

/**
 * Owns the whole lighting rig and the global season value. One instance per world.
 * Everything is re-derived every frame from (season, look tuning, camera focus distance), so a
 * season sweep, a tuning change and a zoom all go through the same path.
 */
UCLASS()
class WAYBILL_API AWbSky : public AActor
{
	GENERATED_BODY()

public:
	AWbSky();
	static AWbSky* Get(const UObject* WorldContext);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Sets the season at once, or glides to it over Seconds (the short way round is not taken: the year only runs forward). */
	void SetSeason(float Season, float OverSeconds = 0.0f);
	/** Lets the year run on its own: seconds per year, 0 stops. */
	void SetSeasonRun(float SecondsPerYear) { SecondsPerYear_ = SecondsPerYear; }
	float GetSeason() const { return Season; }
	const FWbSeasonState& GetState() const { return State; }

	/**
	 * The camera tells the sky what it is looking at: how far away its subject is, and how far
	 * away the land at the top of the frame is (very large when the horizon is in frame). The air
	 * is built from these two: see Apply() and docs/look.md.
	 */
	void SetView(double FocusMetres, double TopOfFrameMetres) { FocusDistanceM = FocusMetres; TopDistanceM = TopOfFrameMetres; }
	void SetFocusDistance(double Metres) { FocusDistanceM = Metres; TopDistanceM = Metres * 1.15; }
	/** 1 when the lens looks down on the land from afar (the game's view), 0 when it looks along it (a low shot with the horizon). */
	float GetHighView() const { return HighView; }

	/** Unit vector pointing at the sun, Unreal space. */
	FVector GetSunDirection() const;

private:
	void Apply(float DeltaTime);
	void ApplyAir(const FWbTune& T);
	void ApplyAirLegacy(const FWbTune& T);
	void ApplyCamera(const FWbTune& T);

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> SeasonCollection;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;

	FWbSeasonState State;
	float Season = 0.0f;
	float GlideFrom = 0.0f, GlideTo = 0.0f, GlideTime = 0.0f, GlideDuration = 0.0f;
	float SecondsPerYear_ = 0.0f;
	double FocusDistanceM = 600.0;
	double TopDistanceM = 700.0;
	float HighView = 1.0f;
	double WindTime = 0.0;
};
