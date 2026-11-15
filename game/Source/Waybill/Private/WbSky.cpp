#include "WbSky.h"
#include "WbCommon.h"
#include "WbTune.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/CommandLine.h"

AWbSky::AWbSky()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // after the camera has moved this frame
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	RootComponent->SetMobility(EComponentMobility::Movable);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->bLowerHemisphereIsBlack = true;

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(RootComponent);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Haze"));
	Fog->SetupAttachment(RootComponent);

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(RootComponent);
	Post->bUnbound = true;
}

AWbSky* AWbSky::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbSky> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

FVector AWbSky::GetSunDirection() const
{
	return Wb::DirFromBearing(State.SunBearing, State.SunElevation);
}

void AWbSky::BeginPlay()
{
	Super::BeginPlay();
	const FWbTune& T = FWbTune::Get();

	SeasonCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Generated/Materials/MPC_Season.MPC_Season"));
	if (!SeasonCollection)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: MPC_Season not found: run Tools/Editor/build_all.py (materials will not follow the season)"));
	}

	// The sun: the atmosphere's sun, shadowed by the clouds, with a wide disc for soft model-scale shadows.
	Sun->SetAtmosphereSunLight(true);
	Sun->SetCastShadows(true);
	Sun->bCastCloudShadows = true;
	Sun->CloudShadowExtent = T.F(TEXT("cloud.shadow.extent_km"), 10.0f);
	Sun->CloudShadowMapResolutionScale = T.F(TEXT("cloud.shadow.res"), 2.0f);
	Sun->CloudShadowRaySampleCountScale = T.F(TEXT("cloud.shadow.samples"), 2.0f);
	Sun->CloudShadowOnAtmosphereStrength = 1.0f;
	Sun->bPerPixelAtmosphereTransmittance = false;
	Sun->bCastShadowsOnClouds = true;        // the clouds shade each other and themselves: lit flanks, grey bases
	Sun->bCastShadowsOnAtmosphere = true;    // cloud shadows show in the haze
	Sun->MarkRenderStateDirty();

	// Clouds live well above the highest camera (the whole-valley view sits at about 1.3 km).
	// The engine's own instance of its cloud material. (The first look used MI_Cloud, a bare instance of the
	// parent material: it loads and is a volume material, but with the parent's defaults it draws no cloud
	// at all, in the sky or as shadow. Nobody had looked up. cloud.engine_material = 0 brings it back.)
	UMaterialInterface* CloudBase = T.F(TEXT("cloud.engine_material"), 1.0f) > 0.5f
		? LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")) : nullptr;
	if (!CloudBase)
	{
		CloudBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/MI_Cloud.MI_Cloud"));
	}
	if (CloudBase)
	{
		CloudMaterial = UMaterialInstanceDynamic::Create(CloudBase, this);
		Clouds->SetMaterial(CloudMaterial);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: sky: cloud material %s (domain %d, 3 = volume), component registered %d visible %d"),
		CloudBase ? *CloudBase->GetPathName() : TEXT("NONE"), CloudBase && CloudBase->GetMaterial() ? int32(CloudBase->GetMaterial()->MaterialDomain) : -1,
		Clouds->IsRegistered() ? 1 : 0, Clouds->GetVisibleFlag() ? 1 : 0);
	Clouds->SetLayerBottomAltitude(T.F(TEXT("cloud.bottom_km"), 2.4f));
	Clouds->SetLayerHeight(T.F(TEXT("cloud.height_km"), 1.6f));
	Clouds->SetTracingStartMaxDistance(350.0f);
	Clouds->SetTracingMaxDistance(50.0f);
	Clouds->SetShadowTracingDistance(15.0f);
	Clouds->SetViewSampleCountScale(1.5f);
	Clouds->SetShadowViewSampleCountScale(1.5f);
	Clouds->SetVisibility(T.F(TEXT("cloud.on"), 1.0f) > 0.5f);

	// Everything on the forbidden list, off. Exposure is fixed: the sky never pumps the image.
	FPostProcessSettings& S = Post->Settings;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.0f;
	S.bOverride_MotionBlurMax = true; S.MotionBlurMax = 0.0f;
	S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.0f;
	S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.0f;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.0f;
	S.bOverride_LensFlareIntensity = true; S.LensFlareIntensity = 0.0f;
	S.bOverride_BloomDirtMaskIntensity = true; S.BloomDirtMaskIntensity = 0.0f;
	S.bOverride_BloomIntensity = true;
	S.bOverride_BloomThreshold = true;
	S.bOverride_BloomSizeScale = true;
	S.bOverride_ColorContrastShadows = true;
	S.bOverride_ColorGainHighlights = true;
	S.bOverride_ColorSaturationHighlights = true;
	S.bOverride_ColorCorrectionShadowsMax = true;
	S.bOverride_ColorCorrectionHighlightsMin = true;
	S.bOverride_FilmBlackClip = true;
	S.bOverride_FilmWhiteClip = true;
	S.bOverride_LocalExposureHighlightContrastScale = true;
	S.bOverride_LocalExposureShadowContrastScale = true;
	S.bOverride_LocalExposureDetailStrength = true;
	S.bOverride_LocalExposureBlurredLuminanceBlend = true;
	S.bOverride_LocalExposureMiddleGreyBias = true;
	S.bOverride_LumenDiffuseColorBoost = true;
	S.bOverride_ColorSaturation = true;
	S.bOverride_ColorContrast = true;
	S.bOverride_ColorGamma = true;
	S.bOverride_ColorGain = true;
	S.bOverride_ColorSaturationShadows = true;
	S.bOverride_ColorGainShadows = true;
	S.bOverride_FilmSlope = true;
	S.bOverride_FilmToe = true;
	S.bOverride_FilmShoulder = true;
	S.bOverride_WhiteTemp = true;
	S.bOverride_WhiteTint = true;
	S.bOverride_LumenSceneLightingQuality = true;
	S.bOverride_LumenSceneDetail = true;
	S.bOverride_LumenSceneViewDistance = true;
	S.bOverride_LumenFinalGatherQuality = true;
	S.bOverride_LumenMaxTraceDistance = true;
	S.bOverride_LumenSurfaceCacheResolution = true;
	S.bOverride_LumenReflectionQuality = true;
	S.bOverride_LumenSkylightLeaking = true;
	S.bOverride_LumenFullSkylightLeakingDistance = true;

	float Start = 0.0f, Run = 0.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("season="), Start))
	{
		Season = FMath::Frac(Start);
	}
	if (FParse::Value(FCommandLine::Get(), TEXT("seasonrun="), Run))
	{
		SecondsPerYear_ = Run;
	}
	Apply(0.0f);
}

void AWbSky::SetSeason(float InSeason, float OverSeconds)
{
	if (OverSeconds <= 0.0f)
	{
		Season = FMath::Frac(InSeason);
		GlideDuration = 0.0f;
		return;
	}
	GlideFrom = Season;
	GlideTo = InSeason;
	while (GlideTo < GlideFrom) { GlideTo += 1.0f; }   // the year only runs forward
	GlideTime = 0.0f;
	GlideDuration = OverSeconds;
}

void AWbSky::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GlideDuration > 0.0f)
	{
		GlideTime += DeltaTime;
		const float U = FMath::Clamp(GlideTime / GlideDuration, 0.0f, 1.0f);
		Season = FMath::Frac(FMath::Lerp(GlideFrom, GlideTo, U));
		if (U >= 1.0f) { GlideDuration = 0.0f; }
	}
	else if (SecondsPerYear_ > 0.0f)
	{
		Season = FMath::Frac(Season + DeltaTime / SecondsPerYear_);
	}
	Apply(DeltaTime);
}

void AWbSky::Apply(float DeltaTime)
{
	const FWbTune& T = FWbTune::Get();
	State = FWbSeasonState::Evaluate(Season);
	WindTime += DeltaTime;
	const bool bLegacy = T.F(TEXT("look.legacy"), 0.0f) > 0.5f;

	// Sun. Light travels away from the sun: yaw is the bearing it travels toward, pitch is down.
	const FVector ToSun = GetSunDirection();
	Sun->SetWorldRotation((-ToSun).Rotation());
	Sun->SetIntensity(State.SunLux);
	Sun->SetLightColor(State.SunColor);
	Sun->SetLightSourceAngle(T.F(TEXT("sun.angle"), 1.4f));
	Sun->SetIndirectLightingIntensity(T.F(TEXT("sun.bounce"), 1.0f));
	Sun->SetSpecularScale(T.F(TEXT("sun.specular"), 1.0f));
	Sun->SetVolumetricScatteringIntensity(T.F(TEXT("sun.scatter"), 1.0f));
	const float ShadowStrength = T.F(TEXT("cloud.shadow.strength"), 0.82f);
	if (Sun->CloudShadowStrength != ShadowStrength || Sun->CloudShadowOnSurfaceStrength != 1.0f)
	{
		Sun->CloudShadowStrength = ShadowStrength;
		Sun->CloudShadowOnSurfaceStrength = 1.0f;
		Sun->MarkRenderStateDirty();
	}

	SkyLight->SetIntensity(State.SkyIntensity);
	SkyLight->SetLightColor(State.SkyTint);
	SkyLight->SetVolumetricScatteringIntensity(T.F(TEXT("sky.scatter"), 1.0f));

	if (bLegacy) { ApplyAirLegacy(T); } else { ApplyAir(T); }

	if (CloudMaterial)
	{
		// Parameter names of the cloud material: see Tools/Editor/build_materials.py (MI_Cloud).
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), State.CloudCover);
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), T.F(TEXT("cloud.density"), 0.008f));
		CloudMaterial->SetScalarParameterValue(TEXT("Layout_CloudGlobalScale"), T.F(TEXT("cloud.scale"), 256.0f));
		// Wind: direction (x, y) and speed of the cloud pattern (the engine material's own controls).
		const FLinearColor Wind = T.C(TEXT("cloud.wind"), FLinearColor(1.0f, 1.0f, 0.5f, 0.3333f));
		CloudMaterial->SetVectorParameterValue(TEXT("Layout_WindControls"), Wind);
		// The rest of the engine material's controls keep their defaults unless a tune file names them.
		static const TCHAR* Optional[] = { TEXT("Cloud_AlbedoColor"), TEXT("Phase_Controls"), TEXT("Multiscatter_Controls"), TEXT("Noise_Strength"), TEXT("Noise_Bias"),
			TEXT("Layout_CloudType"), TEXT("Layout_CloudPerTypeScale"), TEXT("Noise1_Coordinates"), TEXT("Noise2_Coordinates"), TEXT("Noise3_Coordinates") };
		for (const TCHAR* Name : Optional)
		{
			const FString Key = FString(TEXT("cloud.param.")) + Name;
			if (T.Has(*Key)) { CloudMaterial->SetVectorParameterValue(Name, T.C(*Key, FLinearColor::White)); }
		}
	}
	// How bright the sun makes the clouds, and how dark their bases are: a low sun's light is weak and
	// warm by the time the engine has taken it through the atmosphere, and real cumulus stays luminous.
	const FLinearColor CloudLit = T.C(TEXT("cloud.lit"), FLinearColor(1.0f, 1.0f, 1.0f));
	if (!Sun->CloudScatteredLuminanceScale.Equals(CloudLit))
	{
		Sun->CloudScatteredLuminanceScale = CloudLit;
		Sun->MarkRenderStateDirty();
	}
	const float BaseShade = T.F(TEXT("cloud.base_shade"), 0.5f);
	if (Clouds->SkyLightCloudBottomOcclusion != BaseShade) { Clouds->SetSkyLightCloudBottomOcclusion(BaseShade); }
	const float CloudBottom = T.F(TEXT("cloud.bottom_km"), 2.4f), CloudHeight = T.F(TEXT("cloud.height_km"), 1.6f);
	if (Clouds->LayerBottomAltitude != CloudBottom) { Clouds->SetLayerBottomAltitude(CloudBottom); }
	if (Clouds->LayerHeight != CloudHeight) { Clouds->SetLayerHeight(CloudHeight); }

	ApplyCamera(T);

	if (SeasonCollection)
	{
		if (UMaterialParameterCollectionInstance* P = GetWorld()->GetParameterCollectionInstance(SeasonCollection))
		{
			P->SetScalarParameterValue(TEXT("Season"), State.Season);
			P->SetScalarParameterValue(TEXT("Snow"), State.Snow);
			P->SetScalarParameterValue(TEXT("Leaf"), State.Leaf);
			P->SetScalarParameterValue(TEXT("Blossom"), State.Blossom);
			P->SetScalarParameterValue(TEXT("Flowers"), State.Flowers);
			P->SetScalarParameterValue(TEXT("GrassDry"), State.GrassDry);
			P->SetScalarParameterValue(TEXT("CropGrowth"), State.CropGrowth);
			P->SetScalarParameterValue(TEXT("CropRipe"), State.CropRipe);
			P->SetScalarParameterValue(TEXT("Stubble"), State.Stubble);
			P->SetScalarParameterValue(TEXT("RapeBloom"), State.RapeBloom);
			P->SetScalarParameterValue(TEXT("WindTime"), float(WindTime));
			P->SetScalarParameterValue(TEXT("WindStrength"), T.F(TEXT("wind.strength"), 1.0f));
			P->SetVectorParameterValue(TEXT("FoliageTint"), State.FoliageTint);
			P->SetVectorParameterValue(TEXT("FoliageTint2"), State.FoliageTint2);
			P->SetVectorParameterValue(TEXT("GrassTint"), State.GrassTint);
			const FVector Wind = Wb::DirFromBearing(T.F(TEXT("wind.bearing"), 75.0f));
			P->SetVectorParameterValue(TEXT("WindDir"), FLinearColor(float(Wind.X), float(Wind.Y), 0.0f, 0.0f));
			P->SetVectorParameterValue(TEXT("SunDir"), FLinearColor(float(ToSun.X), float(ToSun.Y), float(ToSun.Z), 0.0f));
		}
	}
}

// The air.
//
// Two views have to work, and they want opposite things from the same air.
//
// The game's view looks DOWN on the land from far away through a long lens. The whole frame is
// then about the same distance from the camera (the top of the frame is 10 to 30 % further than
// the subject), so real air would lay one even veil over all of it and show no depth at all.
// There the haze is a photographer's cheat: it begins just in front of the subject and reaches a
// chosen strength at the top of the frame, whatever the zoom. The subject stays crisp, the land
// behind it softens into warm air.
//
// A low shot looks ALONG the land, with the horizon in frame. There the cheat is exactly what made
// the first captures stand in fog (a wall of haze just behind the subject). Low shots get real
// air instead: a thin golden haze that thickens with distance and lies deeper in the low ground,
// lit by the sun and shadowed by everything that stands in it (volumetric fog: shafts through
// trees and under the viaduct, the glow round backlit steam), fading upward into a clear sky.
//
// HighView (1 = the game's view, 0 = a low shot) is read off the camera: the distance to the land
// at the top of the frame against the distance to the subject.
void AWbSky::ApplyAir(const FWbTune& T)
{
	const double Focus = FMath::Max(FocusDistanceM, 2.0);
	const double Reach = FMath::Max(TopDistanceM, Focus) / Focus;
	HighView = float(1.0 - FMath::SmoothStep(double(T.F(TEXT("air.high_reach"), 1.5f)), double(T.F(TEXT("air.low_reach"), 2.6f)), Reach));
	const double W = HighView;

	// ---- the sky itself: more haze in it than the engine's clear-day default, which is what
	// makes a low sun golden and the horizon pale and warm.
	Atmosphere->SetRayleighScatteringScale(T.F(TEXT("atmo.rayleigh"), 0.0331f));
	Atmosphere->SetMieScatteringScale(T.F(TEXT("atmo.mie"), 0.012f) * State.HazeDensity);
	Atmosphere->SetMieAbsorptionScale(T.F(TEXT("atmo.mie_absorb"), 0.000444f));
	Atmosphere->SetMieAnisotropy(T.F(TEXT("atmo.mie_g"), 0.8f));
	Atmosphere->SetOtherAbsorptionScale(T.F(TEXT("atmo.ozone"), 0.001881f));
	Atmosphere->SetMultiScatteringFactor(T.F(TEXT("atmo.multi"), 1.0f));
	// big maps and memory: from far up (a region of a 32 km map) the view crosses 10 to 20 km of air, and the sky's own aerial
	// perspective turned the whole picture to grey haze. Past atmo.aerial_ref_m from the subject the air seen through is
	// counted as if it were that far (an aerial photograph's clear look down), never less than atmo.aerial_min of it.
	const double AerialRef = T.F(TEXT("atmo.aerial_ref_m"), 3000.0f);
	const double AerialFar = FMath::Clamp(AerialRef / FMath::Max(Focus, 1.0), double(T.F(TEXT("atmo.aerial_min"), 0.12f)), 1.0);
	Atmosphere->SetAerialPespectiveViewDistanceScale(float(T.F(TEXT("atmo.aerial"), 1.0f) * AerialFar));
	Atmosphere->SetHeightFogContribution(T.F(TEXT("air.sky_in_haze"), 1.0f));
	Atmosphere->SetSkyLuminanceFactor(T.C(TEXT("atmo.sky_tint"), FLinearColor::White));

	// ---- the game's view: haze from just in front of the subject to a set strength at the top of the frame.
	// Close in, the air between the lens and the subject is clear, so the strength comes in with the distance.
	const double TopFrom = T.F(TEXT("air.high.from_m"), 70.0f), TopFull = T.F(TEXT("air.high.full_m"), 900.0f);
	const double Top = T.F(TEXT("air.high.top"), 0.24f) * FMath::Clamp(FMath::Loge(Focus / TopFrom) / FMath::Loge(TopFull / TopFrom), 0.0, 1.0)
		* FMath::Clamp(FMath::Sqrt(AerialFar), 0.5, 1.0);   // big maps: and thinner still from far up
	const double StartHigh = Focus * T.F(TEXT("air.high.start"), 0.90f);
	const double RangeHigh = FMath::Max(FMath::Min(TopDistanceM, Focus * 3.0) - StartHigh, Focus * 0.05);
	const double SigmaHigh = -FMath::Loge(1.0 - FMath::Clamp(Top, 0.0, 0.9)) / RangeHigh * State.HazeDensity;

	// ---- a low shot: real air. Extinction per metre at the river's level, and the height over
	// which it thins to a third (the haze lies in the valley; the sky above the trees is clear).
	const double SigmaLow = T.F(TEXT("air.low.per_km"), 2.2f) / 1000.0 * State.HazeDensity;
	const double ScaleHeight = T.F(TEXT("air.low.height_m"), 45.0f);

	const double Sigma = FMath::Lerp(SigmaLow, SigmaHigh, W);
	const double Falloff = FMath::Lerp(14.43 / FMath::Max(ScaleHeight, 1.0), 0.001, W);   // the engine's unit: density halves every 10 / Falloff metres
	Fog->SetWorldLocation(FVector(0.0, 0.0, T.F(TEXT("air.base_z"), 3.0f) * Wb::CmPerM));
	Fog->SetFogDensity(float(Sigma * 10.0));
	Fog->SetFogHeightFalloff(float(Falloff));
	Fog->SetStartDistance(float(StartHigh * W * 100.0));
	Fog->SetFogMaxOpacity(FMath::Lerp(T.F(TEXT("air.low.max"), 0.92f), T.F(TEXT("air.high.max"), 0.6f), float(W)));
	Fog->SetFogCutoffDistance(0.0f);

	// The mist that lies on the water meadows in autumn and winter (a breath of it on a spring evening):
	// a second, shallow layer. Seen from within in a low shot; from above it only greys the river a little.
	FExponentialHeightFogData MistLayer;
	MistLayer.FogDensity = float(T.F(TEXT("mist.per_km"), 14.0f) / 1000.0 * State.Mist * FMath::Lerp(1.0, double(T.F(TEXT("mist.high"), 0.35f)), W) * 10.0);
	MistLayer.FogHeightFalloff = 14.43f / FMath::Max(T.F(TEXT("mist.height_m"), 5.0f), 0.5f);
	MistLayer.FogHeightOffset = 0.0f;
	if (MistLayer.FogDensity != Fog->SecondFogData.FogDensity || MistLayer.FogHeightFalloff != Fog->SecondFogData.FogHeightFalloff)
	{
		Fog->SetSecondFogData(MistLayer);
	}

	// What lights the haze. The sky and the sun light it through the atmosphere (so it is golden toward
	// the sun and cool away from it, and it meets the sky at the horizon without a seam); a little of
	// the season's haze colour is added on top, and a glow toward the sun.
	const float AtmoLit = T.F(TEXT("air.atmo_lit"), 1.0f);
	Fog->SetSkyAtmosphereAmbientContributionColorScale(FLinearColor(AtmoLit, AtmoLit, AtmoLit));
	Fog->SetFogInscatteringColor(State.HazeColor * (FMath::Lerp(T.F(TEXT("air.low.add"), 0.0f), T.F(TEXT("air.high.add"), 0.06f), float(W)) * State.SunLux));
	Fog->SetDirectionalInscatteringColor(State.SunColor * (T.F(TEXT("air.sun_glow"), 0.10f) * State.SunLux));
	Fog->SetDirectionalInscatteringExponent(T.F(TEXT("air.sun_glow_exp"), 6.0f));
	Fog->SetDirectionalInscatteringStartDistance(float(StartHigh * W * 100.0));

	// Light scattered in the air, with shadows in it. Only where it can be seen: in a low shot.
	const bool bVolumetric = T.F(TEXT("air.volumetric"), 1.0f) > 0.5f && W < 0.5;
	Fog->SetVolumetricFog(bVolumetric);
	if (bVolumetric)
	{
		Fog->SetVolumetricFogDistance(FMath::Clamp(float(Focus) * T.F(TEXT("air.vol.reach"), 30.0f), T.F(TEXT("air.vol.min_m"), 600.0f), T.F(TEXT("air.vol.max_m"), 2500.0f)) * 100.0f);
		Fog->SetVolumetricFogScatteringDistribution(T.F(TEXT("air.vol.g"), 0.62f));
		Fog->SetVolumetricFogExtinctionScale(T.F(TEXT("air.vol.extinction"), 1.0f));
		const FLinearColor Albedo = T.C(TEXT("air.vol.albedo"), FLinearColor(1.0f, 0.97f, 0.92f));
		Fog->SetVolumetricFogAlbedo(Albedo.ToFColor(false));
	}

	// The atmosphere's own aerial perspective keeps its natural strength: it is what turns the land
	// beyond the map's edge blue and lets it meet the sky.
	Atmosphere->SetAerialPerspectiveStartDepth(float(FMath::Max(StartHigh * W, 10.0) / 1000.0));
}

/** The first look (before the look pass): one uniform haze that begins just behind the subject. Kept for before-and-after stills (look.legacy = 1). */
void AWbSky::ApplyAirLegacy(const FWbTune& T)
{
	HighView = 1.0f;
	Atmosphere->SetRayleighScatteringScale(T.F(TEXT("atmo.rayleigh"), 0.0331f));
	Atmosphere->SetMieScatteringScale(T.F(TEXT("atmo.mie"), 0.003996f));
	// big maps and memory: from far up (a region of a 32 km map) the view crosses 10 to 20 km of air, and the sky's own aerial
	// perspective turned the whole picture to grey haze. Past atmo.aerial_ref_m from the subject the air seen through is
	// counted as if it were that far (an aerial photograph's clear look down), never less than atmo.aerial_min of it.
	const double AerialRef = T.F(TEXT("atmo.aerial_ref_m"), 3000.0f);
	const double AerialFar = FMath::Clamp(AerialRef / FMath::Max(Focus, 1.0), double(T.F(TEXT("atmo.aerial_min"), 0.12f)), 1.0);
	Atmosphere->SetAerialPespectiveViewDistanceScale(float(T.F(TEXT("atmo.aerial"), 1.0f) * AerialFar));
	const double Focus = FMath::Max(FocusDistanceM, 20.0);
	const double StartM = Focus * T.F(TEXT("haze.start"), 1.02f);
	const double SigmaPerM = T.F(TEXT("haze.amount"), 1.6f) * State.HazeDensity / Focus;
	Fog->SetFogDensity(float(SigmaPerM * 10.0));
	Fog->SetFogHeightFalloff(0.001f);
	Fog->SetStartDistance(float(StartM * 100.0));
	Fog->SetFogMaxOpacity(T.F(TEXT("haze.max"), 0.72f));
	Fog->SetFogInscatteringColor(State.HazeColor * (T.F(TEXT("haze.lum"), 0.10f) * State.SunLux));
	Fog->SetDirectionalInscatteringColor(FLinearColor::Black);
	Fog->SetVolumetricFog(false);
	Atmosphere->SetAerialPerspectiveStartDepth(float(StartM / 1000.0));
}

// Exposure, tone and colour: what a good camera makes of a contrasty golden-hour scene.
void AWbSky::ApplyCamera(const FWbTune& T)
{
	FPostProcessSettings& S = Post->Settings;
	// A low shot looks into bright haze and sky; the game's view sees only sunlit land. Each gets its own exposure.
	S.AutoExposureBias = T.F(TEXT("exposure"), -1.5f) + State.ExposureBias + T.F(TEXT("exposure.low"), 0.0f) * (1.0f - HighView);
	S.BloomIntensity = T.F(TEXT("bloom"), 0.25f);
	S.BloomThreshold = T.F(TEXT("bloom.threshold"), -1.0f);
	S.BloomSizeScale = T.F(TEXT("bloom.size"), 4.0f);
	const float Sat = T.F(TEXT("grade.saturation"), 1.10f) * State.Saturation;
	const float Con = T.F(TEXT("grade.contrast"), 1.04f);
	const float Gam = T.F(TEXT("grade.gamma"), 1.0f);
	S.ColorSaturation = FVector4(Sat, Sat, Sat, 1.0);
	S.ColorContrast = FVector4(Con, Con, Con, 1.0);
	S.ColorGamma = FVector4(Gam, Gam, Gam, 1.0);
	const FLinearColor Gain = T.C(TEXT("grade.gain"), FLinearColor(1, 1, 1));
	S.ColorGain = FVector4(Gain.R, Gain.G, Gain.B, 1.0);
	const float ShadowSat = T.F(TEXT("grade.shadow_saturation"), 1.0f);
	S.ColorSaturationShadows = FVector4(ShadowSat, ShadowSat, ShadowSat, 1.0);
	const FLinearColor ShadowGain = T.C(TEXT("grade.shadow_gain"), FLinearColor(1, 1, 1));
	S.ColorGainShadows = FVector4(ShadowGain.R, ShadowGain.G, ShadowGain.B, 1.0);
	const float ShadowCon = T.F(TEXT("grade.shadow_contrast"), 1.0f);
	S.ColorContrastShadows = FVector4(ShadowCon, ShadowCon, ShadowCon, 1.0);
	const FLinearColor HighGain = T.C(TEXT("grade.highlight_gain"), FLinearColor(1, 1, 1));
	S.ColorGainHighlights = FVector4(HighGain.R, HighGain.G, HighGain.B, 1.0);
	const float HighSat = T.F(TEXT("grade.highlight_saturation"), 1.0f);
	S.ColorSaturationHighlights = FVector4(HighSat, HighSat, HighSat, 1.0);
	S.ColorCorrectionShadowsMax = T.F(TEXT("grade.shadows_max"), 0.09f);
	S.ColorCorrectionHighlightsMin = T.F(TEXT("grade.highlights_min"), 0.5f);
	S.FilmSlope = T.F(TEXT("film.slope"), 0.88f);
	S.FilmToe = T.F(TEXT("film.toe"), 0.55f);
	S.FilmShoulder = T.F(TEXT("film.shoulder"), 0.26f);
	S.FilmBlackClip = T.F(TEXT("film.black_clip"), 0.0f);
	S.FilmWhiteClip = T.F(TEXT("film.white_clip"), 0.04f);
	S.WhiteTemp = T.F(TEXT("grade.temp"), 6500.0f);
	S.WhiteTint = T.F(TEXT("grade.tint"), 0.0f);
	// Local exposure: the camera's dynamic range. Shadows keep their detail and highlights roll off
	// without flattening the picture's small contrasts.
	S.LocalExposureHighlightContrastScale = T.F(TEXT("local.highlights"), 1.0f);
	S.LocalExposureShadowContrastScale = T.F(TEXT("local.shadows"), 1.0f);
	S.LocalExposureDetailStrength = T.F(TEXT("local.detail"), 1.0f);
	S.LocalExposureBlurredLuminanceBlend = T.F(TEXT("local.blend"), 0.6f);
	S.LocalExposureMiddleGreyBias = T.F(TEXT("local.grey_bias"), 0.0f);
	S.LumenSceneLightingQuality = T.F(TEXT("lumen.scene_lighting"), 2.0f);
	S.LumenSceneDetail = T.F(TEXT("lumen.scene_detail"), 2.0f);
	S.LumenSceneViewDistance = T.F(TEXT("lumen.view_distance_m"), 6000.0f) * 100.0f;
	S.LumenFinalGatherQuality = T.F(TEXT("lumen.final_gather"), 2.0f);
	S.LumenMaxTraceDistance = T.F(TEXT("lumen.trace_distance_m"), 600.0f) * 100.0f;
	S.LumenSurfaceCacheResolution = T.F(TEXT("lumen.cache_resolution"), 1.0f);
	S.LumenReflectionQuality = T.F(TEXT("lumen.reflection"), 2.0f);
	S.LumenSkylightLeaking = T.F(TEXT("lumen.sky_leak"), 0.0f);
	S.LumenFullSkylightLeakingDistance = 1000.0f;
	S.LumenDiffuseColorBoost = T.F(TEXT("lumen.colour_boost"), 1.0f);
}

static FAutoConsoleCommandWithWorldAndArgs GWbSeasonCommand(
	TEXT("wb.Season"), TEXT("wb.Season <0..1> [seconds]: set the season (0 spring, 0.25 summer, 0.5 autumn, 0.75 winter), optionally gliding."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AWbSky* Sky = AWbSky::Get(World); Sky && Args.Num() >= 1)
		{
			Sky->SetSeasonRun(0.0f);
			Sky->SetSeason(FCString::Atof(*Args[0]), Args.Num() >= 2 ? FCString::Atof(*Args[1]) : 0.0f);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GWbSeasonRunCommand(
	TEXT("wb.SeasonRun"), TEXT("wb.SeasonRun <seconds per year>: let the year run on its own; 0 stops it."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AWbSky* Sky = AWbSky::Get(World))
		{
			Sky->SetSeasonRun(Args.Num() >= 1 ? FCString::Atof(*Args[0]) : 60.0f);
		}
	}));
