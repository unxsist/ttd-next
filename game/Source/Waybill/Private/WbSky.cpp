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
	Sun->MarkRenderStateDirty();

	// Clouds live well above the highest camera (the whole-valley view sits at about 1.3 km).
	UMaterialInterface* CloudBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/MI_Cloud.MI_Cloud"));
	if (!CloudBase)
	{
		CloudBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	}
	if (CloudBase)
	{
		CloudMaterial = UMaterialInstanceDynamic::Create(CloudBase, this);
		Clouds->SetMaterial(CloudMaterial);
	}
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

	// Sun. Light travels away from the sun: yaw is the bearing it travels toward, pitch is down.
	const FVector ToSun = GetSunDirection();
	Sun->SetWorldRotation((-ToSun).Rotation());
	Sun->SetIntensity(State.SunLux);
	Sun->SetLightColor(State.SunColor);
	Sun->SetLightSourceAngle(T.F(TEXT("sun.angle"), 1.4f));
	const float ShadowStrength = T.F(TEXT("cloud.shadow.strength"), 0.82f);
	if (Sun->CloudShadowStrength != ShadowStrength || Sun->CloudShadowOnSurfaceStrength != 1.0f)
	{
		Sun->CloudShadowStrength = ShadowStrength;
		Sun->CloudShadowOnSurfaceStrength = 1.0f;
		Sun->MarkRenderStateDirty();
	}

	SkyLight->SetIntensity(State.SkyIntensity);
	SkyLight->SetLightColor(State.SkyTint);

	Atmosphere->SetRayleighScatteringScale(T.F(TEXT("atmo.rayleigh"), 0.0331f));
	Atmosphere->SetMieScatteringScale(T.F(TEXT("atmo.mie"), 0.003996f));
	Atmosphere->SetAerialPespectiveViewDistanceScale(T.F(TEXT("atmo.aerial"), 1.0f));

	// Haze begins behind the subject, so the subject itself stays crisp at every zoom and the
	// far edge of the frame softens: the density scales with the focus distance.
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

	if (CloudMaterial)
	{
		// Parameter names of the cloud material: see Tools/Editor/build_materials.py (MI_Cloud).
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), State.CloudCover);
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), T.F(TEXT("cloud.density"), 0.008f));
		CloudMaterial->SetScalarParameterValue(TEXT("Layout_CloudGlobalScale"), T.F(TEXT("cloud.scale"), 256.0f));
		// Wind: direction (x, y) and speed of the cloud pattern (the engine material's own controls).
		const FLinearColor Wind = T.C(TEXT("cloud.wind"), FLinearColor(1.0f, 1.0f, 0.5f, 0.3333f));
		CloudMaterial->SetVectorParameterValue(TEXT("Layout_WindControls"), Wind);
	}

	FPostProcessSettings& S = Post->Settings;
	S.AutoExposureBias = T.F(TEXT("exposure"), -1.5f) + State.ExposureBias;
	S.BloomIntensity = T.F(TEXT("bloom"), 0.25f);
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
	S.FilmSlope = T.F(TEXT("film.slope"), 0.88f);
	S.FilmToe = T.F(TEXT("film.toe"), 0.55f);
	S.FilmShoulder = T.F(TEXT("film.shoulder"), 0.26f);
	S.WhiteTemp = T.F(TEXT("grade.temp"), 6500.0f);
	S.WhiteTint = T.F(TEXT("grade.tint"), 0.0f);
	S.LumenSceneLightingQuality = T.F(TEXT("lumen.scene_lighting"), 2.0f);
	S.LumenSceneDetail = T.F(TEXT("lumen.scene_detail"), 2.0f);
	S.LumenSceneViewDistance = T.F(TEXT("lumen.view_distance_m"), 6000.0f) * 100.0f;
	S.LumenFinalGatherQuality = T.F(TEXT("lumen.final_gather"), 2.0f);
	S.LumenMaxTraceDistance = T.F(TEXT("lumen.trace_distance_m"), 600.0f) * 100.0f;
	S.LumenSurfaceCacheResolution = T.F(TEXT("lumen.cache_resolution"), 1.0f);
	S.LumenReflectionQuality = T.F(TEXT("lumen.reflection"), 2.0f);
	S.LumenSkylightLeaking = T.F(TEXT("lumen.sky_leak"), 0.0f);
	S.LumenFullSkylightLeakingDistance = 1000.0f;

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
