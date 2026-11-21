// Simple light for step 1a: one sun, the sky's own light, a sky, a little haze and a fixed exposure. Every number is
// read from tune.txt (sun.*, sky.*, fog.*, exposure.*), so the look can be tuned without a build. No Lumen or ray
// tracing is needed (the Top preset adds Lumen through WbGraphics).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbSky.generated.h"

class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;

UCLASS()
class WAYBILL_API AWbSky : public AActor
{
	GENERATED_BODY()

public:
	AWbSky();
	/** Reads the tune values again (cheap; called when tune.txt changes and at start). */
	void Apply();

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
};
