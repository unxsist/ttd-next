#include "WbSky.h"
#include "WbCamera.h"
#include "WbLife.h"
#include "WbTune.h"

#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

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
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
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
	// look-b: contact shadows under small things (rails, wheels, the feet of trees)
	Sun->ContactShadowLength = T.F(TEXT("sun.contact"), 0.03f);
	Sun->ContactShadowCastingIntensity = 1.0f;
	Sun->ContactShadowNonCastingIntensity = 0.0f;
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
		// look-b: the cloud shadows drift with the one wind (wind.dir, wind.speed), a little faster than at the ground
		const float WYaw = FMath::DegreesToRadians(T.F(TEXT("wind.dir"), 25.0f)), WSpeed = T.F(TEXT("wind.speed"), 0.45f);
		const float Drift = T.F(TEXT("cloud.shadow_speed"), 1.0f) * (0.6f + 2.0f * WSpeed);
		ShadowMid->SetVectorParameterValue(TEXT("Wind"), FLinearColor(FMath::Cos(WYaw) * Drift, FMath::Sin(WYaw) * Drift, 0.0f));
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
		const float WYaw = FMath::DegreesToRadians(T.F(TEXT("wind.dir"), 25.0f));
		CloudMid->SetVectorParameterValue(TEXT("Layout_WindControls"), FLinearColor(FMath::Cos(WYaw), FMath::Sin(WYaw), 0.5f, T.F(TEXT("cloud.wind_speed"), 0.33f) * (0.5f + T.F(TEXT("wind.speed"), 0.45f))));
	}
	// look-b: lighter cloud undersides (the water reflects them: dark ones read as blotches), lit by the land below
	// the volumetric clouds stay out of the sky light's capture (and so out of the water's reflections, where their dark
	// undersides read as blotches); the water draws soft reflections of the same drifting cloud field itself
	Cloud->SetVisibleInRealTimeSkyCaptures(T.F(TEXT("cloud.in_capture"), 1.0f) > 0.5f);
	Cloud->SetSkyLightCloudBottomOcclusion(T.F(TEXT("cloud.bottom_occlusion"), 0.5f));
	const FLinearColor Albedo = T.C(TEXT("cloud.ground_albedo"), FLinearColor(0.4f, 0.4f, 0.4f));
	Cloud->SetGroundAlbedo(Albedo.ToFColor(true));
	Cloud->MarkRenderStateDirty();
	SkyLight->SetIntensity(T.F(TEXT("sky.intensity"), 1.0f));
	SkyLight->SetLightColor(T.C(TEXT("sky.color"), FLinearColor(1.0f, 1.0f, 1.0f)));
	// The far map keeps its colours: little aerial perspective (the camera is kilometres away at the widest zoom).
	Atmosphere->SetAerialPespectiveViewDistanceScale(T.F(TEXT("sky.aerial_scale"), 0.15f));
	Atmosphere->SetHeightFogContribution(T.F(TEXT("sky.fog_contribution"), 0.3f));
	// look-c: the planet's ground seen past the map's edge at the whole-map zoom (dark navy by default)
	if (T.Has(TEXT("sky.ground_albedo"))) { Atmosphere->SetGroundAlbedo(T.C(TEXT("sky.ground_albedo"), FLinearColor(0.4f, 0.4f, 0.4f)).ToFColor(true)); }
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
	// look-b: shadows open a little (local exposure), never black and never flat; a soft warm grade
	P.bOverride_LocalExposureShadowContrastScale = true; P.LocalExposureShadowContrastScale = T.F(TEXT("post.local_shadows"), 1.0f);
	P.bOverride_LocalExposureHighlightContrastScale = true; P.LocalExposureHighlightContrastScale = T.F(TEXT("post.local_highlights"), 1.0f);
	P.bOverride_LocalExposureDetailStrength = true; P.LocalExposureDetailStrength = T.F(TEXT("post.local_detail"), 1.0f);
	P.bOverride_BloomThreshold = true; P.BloomThreshold = T.F(TEXT("post.bloom_threshold"), -1.0f);
	const FLinearColor Gain = T.C(TEXT("post.gain"), FLinearColor(1.0f, 1.0f, 1.0f));
	P.bOverride_ColorGain = true; P.ColorGain = FVector4(Gain.R, Gain.G, Gain.B, 1.0f);
	const FLinearColor Lift = T.C(TEXT("post.shadow_tint"), FLinearColor(1.0f, 1.0f, 1.0f));
	P.bOverride_ColorGainShadows = true; P.ColorGainShadows = FVector4(Lift.R, Lift.G, Lift.B, 1.0f);
	P.bOverride_LumenSkylightLeaking = true; P.LumenSkylightLeaking = T.F(TEXT("sky.leak"), 0.0f);
	// look-c: the finish of a graded picture (each only when its key is set): white balance, the film curve, saturation and
	// gain per range, the bounce light's strength, the bloom's size
	auto Opt = [&](const TCHAR* Key, auto&& Set) { if (T.Has(Key)) { Set(T.F(Key, 0.0f)); } };
	auto OptC = [&](const TCHAR* Key, auto&& Set) { if (T.Has(Key)) { const FLinearColor C = T.C(Key, FLinearColor::White); Set(FVector4(C.R, C.G, C.B, 1.0f)); } };
	Opt(TEXT("post.white_temp"), [&](float V) { P.bOverride_WhiteTemp = true; P.WhiteTemp = V; });
	Opt(TEXT("post.white_tint"), [&](float V) { P.bOverride_WhiteTint = true; P.WhiteTint = V; });
	Opt(TEXT("post.film_slope"), [&](float V) { P.bOverride_FilmSlope = true; P.FilmSlope = V; });
	Opt(TEXT("post.film_toe"), [&](float V) { P.bOverride_FilmToe = true; P.FilmToe = V; });
	Opt(TEXT("post.film_shoulder"), [&](float V) { P.bOverride_FilmShoulder = true; P.FilmShoulder = V; });
	Opt(TEXT("post.film_black_clip"), [&](float V) { P.bOverride_FilmBlackClip = true; P.FilmBlackClip = V; });
	Opt(TEXT("post.film_white_clip"), [&](float V) { P.bOverride_FilmWhiteClip = true; P.FilmWhiteClip = V; });
	OptC(TEXT("post.sat_shadows"), [&](const FVector4& V) { P.bOverride_ColorSaturationShadows = true; P.ColorSaturationShadows = V; });
	OptC(TEXT("post.sat_highlights"), [&](const FVector4& V) { P.bOverride_ColorSaturationHighlights = true; P.ColorSaturationHighlights = V; });
	OptC(TEXT("post.gain_highlights"), [&](const FVector4& V) { P.bOverride_ColorGainHighlights = true; P.ColorGainHighlights = V; });
	OptC(TEXT("post.gamma"), [&](const FVector4& V) { P.bOverride_ColorGamma = true; P.ColorGamma = V; });
	OptC(TEXT("post.offset_shadows"), [&](const FVector4& V) { P.bOverride_ColorOffsetShadows = true; P.ColorOffsetShadows = FVector4(V.X, V.Y, V.Z, 0.0); });
	OptC(TEXT("post.contrast_shadows"), [&](const FVector4& V) { P.bOverride_ColorContrastShadows = true; P.ColorContrastShadows = V; });
	OptC(TEXT("post.contrast_highlights"), [&](const FVector4& V) { P.bOverride_ColorContrastHighlights = true; P.ColorContrastHighlights = V; });
	Opt(TEXT("post.gi"), [&](float V) { P.bOverride_IndirectLightingIntensity = true; P.IndirectLightingIntensity = V; });
	Opt(TEXT("post.bloom_size"), [&](float V) { P.bOverride_BloomSizeScale = true; P.BloomSizeScale = V; });
	Opt(TEXT("post.sharpen"), [&](float V) { if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Tonemapper.Sharpen"))) { C->Set(V, ECVF_SetByCode); } });
	P.bOverride_DynamicGlobalIlluminationMethod = false;
	// the haze: warm, with the sun's glow towards the sun (its density follows the zoom: Tick)
	Fog->SetDirectionalInscatteringColor(T.C(TEXT("fog.sun_color"), FLinearColor(0.0f, 0.0f, 0.0f)));
	Fog->SetDirectionalInscatteringExponent(T.F(TEXT("fog.sun_exponent"), 6.0f));
	Fog->SetFogMaxOpacity(T.F(TEXT("fog.max"), 1.0f));
	LastDist = -1.0;
}

void AWbSky::Tick(float Dt)
{
	Super::Tick(Dt);
	AWbLife::Get(GetWorld());
	if (!Rig) { for (TActorIterator<AWbCameraRig> It(GetWorld()); It; ++It) { Rig = *It; break; } }
	if (!Rig) { return; }
	FWbTune& T = FWbTune::Get();
	if (AppliedRevision == 0) { AppliedRevision = T.Revision; }
	else if (T.Revision != AppliedRevision) { AppliedRevision = T.Revision; Apply(); }
	// look-c: Unreal takes the fog's observer as at most 65536 cm above the fog's own height (FogRendering.cpp), which
	// shortened every ray from a higher camera so far that the haze's start distance swallowed it whole: no haze at all
	// beyond about 20 tiles across. The fog's height follows the camera instead (its density hardly changes with height).
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		const double Want = PC->PlayerCameraManager->GetCameraLocation().Z - T.F(TEXT("fog.below_cam_cm"), 20000.0f);
		if (FMath::Abs(Fog->GetComponentLocation().Z - Want) > 1000.0) { Fog->SetWorldLocation(FVector(0.0, 0.0, Want)); }
	}
	const double Dist = Rig->GetView().Dist;
	ApplyTiltShift(Dt);
	if (FMath::Abs(Dist - LastDist) < LastDist * 0.005 && T.Revision == LastRevision) { return; }
	LastDist = Dist;
	LastRevision = T.Revision;
	// look-b: a warm haze that starts a little before the middle of the view and thickens towards its far edge, the
	// same at every zoom (so the far side of the map reads as distance without washing the near side out). fog.haze is
	// the haze's thickness at the top of the view; 0 keeps the fixed fog.density and fog.start.
	float Haze = T.F(TEXT("fog.haze"), 0.0f);
	// look-c: a little more air at the whole-map zoom than close to the ground (fog.haze_wide, eased in between
	// fog.haze_near_tiles and fog.haze_far_tiles across)
	if (T.Has(TEXT("fog.haze_wide")))
	{
		const float K = FMath::SmoothStep(T.F(TEXT("fog.haze_near_tiles"), 20.0f), T.F(TEXT("fog.haze_far_tiles"), 110.0f), float(Rig->TilesAcross()));
		Haze = FMath::Lerp(Haze, T.F(TEXT("fog.haze_wide"), Haze), K);
	}
	if (Haze > 0.0f)
	{
		Fog->SetStartDistance(float(Dist * T.F(TEXT("fog.haze_start"), 0.93f)));
		// Unreal's fog density is per 1000 cm. At the game camera (38 degrees down, 18 degrees across, 21:9) the top edge of
		// the view is 1.094 x the focus distance away and the bottom edge 0.922 x, at every zoom: fog.haze is the optical
		// depth at the top edge, beyond a start of fog.haze_start x the focus distance.
		const double Span = FMath::Max(0.02, 1.094 - T.F(TEXT("fog.haze_start"), 0.93f));
		Fog->SetFogDensity(float(Haze * 1000.0 / (Span * Dist)));
		// the sky itself stays clear (the water mirrors it)
		Fog->SetFogCutoffDistance(float(Dist * T.F(TEXT("fog.cutoff"), 3.0f)));
	}

}

void AWbSky::ApplyTiltShift(float Dt)
{
	// The model-photograph camera: a tilt-shift, the top and bottom of the view softly out of focus when zoomed in, gone
	// when zoomed out (a big sensor at the same field of view: the blur falls off with the distance by itself). It eases
	// away while the pointer is near the top or bottom edge, so what the player points at is always sharp.
	FWbTune& T = FWbTune::Get();
	FPostProcessSettings& P = Post->Settings;
	const bool bTilt = T.F(TEXT("dof.tiltshift"), 0.0f) > 0.5f;
	float Want = bTilt ? 1.0f : 0.0f;
	if (bTilt)
	{
		float Mx = 0.0f, My = 0.0f;
		const float H = FMath::Max(1.0f, Rig->GetViewSize().Y);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetMousePosition(Mx, My))
		{
			const float Edge = FMath::Min(My, H - My) / H;
			Want = FMath::SmoothStep(T.F(TEXT("dof.pointer_lo"), 0.16f), T.F(TEXT("dof.pointer_hi"), 0.3f), Edge);
		}
	}
	TiltAmount += (Want - TiltAmount) * FMath::Min(1.0f, Dt * 3.0f);
	const bool bOn = TiltAmount > 0.02f;
	P.bOverride_DepthOfFieldFocalDistance = bOn;
	P.bOverride_DepthOfFieldFstop = bOn;
	P.bOverride_DepthOfFieldSensorWidth = bOn;
	P.bOverride_DepthOfFieldMinFstop = bOn;
	if (bOn)
	{
		P.DepthOfFieldFocalDistance = float(Rig->GetView().Dist);
		P.DepthOfFieldSensorWidth = T.F(TEXT("dof.sensor_mm"), 2000.0f);
		P.DepthOfFieldFstop = T.F(TEXT("dof.fstop"), 5.0f) / TiltAmount;
		P.DepthOfFieldMinFstop = 0.0f;
	}
}
