#include "WbSky.h"
#include "WbTune.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AWbSky::AWbSky()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->bAtmosphereSunLight = true;
	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);
	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(RootComponent);
	Post->bUnbound = true;
	Cloud = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Cloud"));
	Cloud->SetupAttachment(RootComponent);
}

void AWbSky::Apply()
{
	FWbTune& T = FWbTune::Get();
	// A soft afternoon sun from the south-west (map axes), high enough that hills do not drown in shadow.
	Sun->SetWorldRotation(FRotator(-T.F(TEXT("sun.elevation"), 42.0f), T.F(TEXT("sun.yaw"), 35.0f), 0.0f));
	Sun->SetIntensity(T.F(TEXT("sun.lux"), 9.0f));
	Sun->SetLightColor(T.C(TEXT("sun.color"), FLinearColor(1.0f, 0.95f, 0.88f)));
	Sun->SetDynamicShadowDistanceMovableLight(T.F(TEXT("sun.shadow_distance"), 140000.0f));
	Sun->SetDynamicShadowCascades(int32(T.F(TEXT("sun.cascades"), 4.0f)));
	Sun->SetShadowAmount(T.F(TEXT("sun.shadow_amount"), 0.85f));
	Sun->SetCastShadows(true);
	Sun->MarkRenderStateDirty();
	// Soft shadows (virtual shadow maps soften with the sun's angle) and the clouds' shadows on the land.
	Sun->SetLightSourceAngle(T.F(TEXT("sun.angle"), 1.2f));
	// Cloud shadows (art helper): soft patches a few tiles across drifting with the wind, as the sun's light function
	// (M_TileCloudShadow); the volumetric clouds stay high for the sky's light and the water's reflections.
	Sun->bCastCloudShadows = false;
	if (!ShadowMid)
	{
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Tiles/Materials/M_TileCloudShadow.M_TileCloudShadow"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			ShadowMid = UMaterialInstanceDynamic::Create(M, this);
		}
	}
	if (ShadowMid)
	{
		const bool bShadows = T.F(TEXT("cloud.shadows"), 1.0f) > 0.5f;
		ShadowMid->SetScalarParameterValue(TEXT("Scale"), T.F(TEXT("cloud.shadow_scale_m"), 220.0f));
		ShadowMid->SetScalarParameterValue(TEXT("Coverage"), T.F(TEXT("cloud.shadow_coverage"), 0.38f));
		ShadowMid->SetScalarParameterValue(TEXT("Softness"), T.F(TEXT("cloud.shadow_softness"), 0.12f));
		ShadowMid->SetScalarParameterValue(TEXT("Strength"), T.F(TEXT("cloud.shadow"), 0.45f));
		ShadowMid->SetVectorParameterValue(TEXT("Wind"), T.C(TEXT("cloud.shadow_wind"), FLinearColor(1.0f, 0.4f, 0.0f)));
		Sun->SetLightFunctionMaterial(bShadows ? ShadowMid.Get() : nullptr);
		Sun->SetLightFunctionFadeDistance(1e9f);
	}
	Sun->CloudShadowStrength = T.F(TEXT("cloud.shadow"), 0.55f);
	Sun->CloudShadowOnSurfaceStrength = T.F(TEXT("cloud.shadow_surface"), 1.0f);
	Sun->CloudShadowOnAtmosphereStrength = 0.0f;
	Sun->CloudShadowExtent = T.F(TEXT("cloud.shadow_extent_km"), 40.0f);
	// High clouds (above the camera even at the widest zoom): only their drifting shadows and their light are seen.
	const bool bClouds = T.F(TEXT("cloud.enabled"), 1.0f) > 0.5f;
	Cloud->SetVisibility(bClouds);
	Cloud->SetLayerBottomAltitude(T.F(TEXT("cloud.bottom_km"), 7.0f));
	Cloud->SetLayerHeight(T.F(TEXT("cloud.height_km"), 3.0f));
	if (!CloudMid)
	{
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			CloudMid = UMaterialInstanceDynamic::Create(M, this);
			Cloud->SetMaterial(CloudMid);
		}
	}
	if (CloudMid)
	{
		CloudMid->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), T.F(TEXT("cloud.coverage"), -0.15f));
		CloudMid->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), T.F(TEXT("cloud.density"), 0.008f));
		CloudMid->SetScalarParameterValue(TEXT("Layout_CloudGlobalScale"), T.F(TEXT("cloud.scale"), 256.0f));
		const FLinearColor Wind = T.C(TEXT("cloud.wind"), FLinearColor(1.0f, 0.4f, 0.5f));
		CloudMid->SetVectorParameterValue(TEXT("Layout_WindControls"), FLinearColor(Wind.R, Wind.G, Wind.B, T.F(TEXT("cloud.wind_speed"), 0.33f)));
	}
	Cloud->MarkRenderStateDirty();
	SkyLight->SetIntensity(T.F(TEXT("sky.intensity"), 1.0f));
	SkyLight->SetLightColor(T.C(TEXT("sky.color"), FLinearColor(1.0f, 1.0f, 1.0f)));
	// The far map keeps its colours: little aerial perspective (the camera is kilometres away at the widest zoom).
	Atmosphere->SetAerialPespectiveViewDistanceScale(T.F(TEXT("sky.aerial_scale"), 0.15f));
	Atmosphere->SetHeightFogContribution(T.F(TEXT("sky.fog_contribution"), 0.3f));
	SkyLight->SetLowerHemisphereColor(T.C(TEXT("sky.lower_color"), FLinearColor(0.12f, 0.13f, 0.10f)));
	Fog->SetFogDensity(T.F(TEXT("fog.density"), 0.0035f));
	Fog->SetFogHeightFalloff(T.F(TEXT("fog.falloff"), 0.002f));
	Fog->SetStartDistance(T.F(TEXT("fog.start"), 60000.0f));
	Fog->SetFogInscatteringColor(T.C(TEXT("fog.color"), FLinearColor(0.55f, 0.62f, 0.70f)));
	FPostProcessSettings& P = Post->Settings;
	P.bOverride_AutoExposureMethod = true; P.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	P.bOverride_AutoExposureBias = true; P.AutoExposureBias = T.F(TEXT("exposure.bias"), 0.0f);
	P.bOverride_AutoExposureApplyPhysicalCameraExposure = true; P.AutoExposureApplyPhysicalCameraExposure = false;
	P.bOverride_BloomIntensity = true; P.BloomIntensity = T.F(TEXT("post.bloom"), 0.15f);
	P.bOverride_VignetteIntensity = true; P.VignetteIntensity = T.F(TEXT("post.vignette"), 0.15f);
	P.bOverride_MotionBlurAmount = true; P.MotionBlurAmount = 0.0f;
	P.bOverride_SceneFringeIntensity = true; P.SceneFringeIntensity = 0.0f;
	P.bOverride_AmbientOcclusionIntensity = true; P.AmbientOcclusionIntensity = T.F(TEXT("post.ao"), 0.55f);
	P.bOverride_AmbientOcclusionRadius = true; P.AmbientOcclusionRadius = T.F(TEXT("post.ao_radius"), 400.0f);
	P.bOverride_ColorSaturation = true; P.ColorSaturation = FVector4(1, 1, 1, T.F(TEXT("post.saturation"), 1.0f));
	P.bOverride_ColorContrast = true; P.ColorContrast = FVector4(1, 1, 1, T.F(TEXT("post.contrast"), 1.0f));
}
