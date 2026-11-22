// The light of the miniature (art helper): a soft sun, the sky's own light (real-time capture), the sky atmosphere, high
// volumetric clouds whose soft shadows drift over the map, a little haze and a fixed exposure. Lumen bounce light and
// reflections come with the Top preset (WbGraphics). Every number is read from tune.txt (sun.*, sky.*, cloud.*, fog.*,
// exposure.*, post.*), so the look is tuned without a build.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WbSky.generated.h"

class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class UVolumetricCloudComponent;
class UMaterialInstanceDynamic;

UCLASS()
class WAYBILL_API AWbSky : public AActor
{
	GENERATED_BODY()

public:
	AWbSky();
	/** Reads the tune values again (cheap; called when tune.txt changes and at start). */
	void Apply();
	/** Per frame (look-b): the haze and the tilt-shift follow the zoom; the life in the air (AWbLife) is started here. */
	virtual void Tick(float Dt) override;

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY() TObjectPtr<UVolumetricCloudComponent> Cloud;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShadowMid;
	UPROPERTY(Transient) TObjectPtr<class AWbCameraRig> Rig;
	double LastDist = -1.0;
	float TiltAmount = 0.0f;
	void ApplyTiltShift(float Dt);
	uint32 LastRevision = 0;
	// look-c: the tune revision Apply() last saw (a live wb.Set re-applies the light, sky and grade)
	uint32 AppliedRevision = 0;
};
