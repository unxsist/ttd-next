#include "WbGameMode.h"
#include "WbCamera.h"
#include "WbCapture.h"
#include "WbCommon.h"
#include "WbMapData.h"
#include "WbObjects.h"
#include "WbSky.h"
#include "WbTerrain.h"
#include "WbTune.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"

AWbGameMode::AWbGameMode()
{
	DefaultPawnClass = AWbCameraPawn::StaticClass();
	HUDClass = nullptr;
}

void AWbGameMode::ApplyRendererSettings()
{
	// Renderer settings that are part of the look. Each can be overridden for one run from the
	// tune file with a line "cvar.<name> = <value>", which is how variants get compared.
	struct FSetting { const TCHAR* Name; float Value; };
	static const FSetting Settings[] =
	{
		{ TEXT("r.ScreenPercentage"), 100.0f },
		{ TEXT("r.MotionBlurQuality"), 0.0f },
		{ TEXT("r.SceneColorFringeQuality"), 0.0f },
		{ TEXT("r.Tonemapper.GrainQuantization"), 0.0f },
		{ TEXT("r.Tonemapper.Sharpen"), 0.35f },
		{ TEXT("r.LensFlareQuality"), 0.0f },
		// Temporal super resolution at native resolution, history at 200 %: crisp and stable.
		{ TEXT("r.TSR.History.ScreenPercentage"), 200.0f },
		{ TEXT("r.TSR.ShadingRejection.Flickering"), 1.0f },
		// The long lens looks at things 0.3 to 2 km away: nothing may be culled or coarsened for distance.
		{ TEXT("r.RayTracing.Culling"), 0.0f },
		{ TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"), -1.5f },
		{ TEXT("r.Shadow.Virtual.MaxPhysicalPages"), 8192.0f },
		{ TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"), 12.0f },
		{ TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional"), 6.0f },
		// Depth of field at film quality: the tilt-shift must be smooth, never noisy.
		{ TEXT("r.DOF.Gather.RingCount"), 5.0f },
		{ TEXT("r.DOF.Gather.AccumulatorQuality"), 1.0f },
		{ TEXT("r.DOF.Gather.PostfilterMethod"), 2.0f },
		{ TEXT("r.DOF.Recombine.Quality"), 2.0f },
		{ TEXT("r.DOF.Scatter.BackgroundCompositing"), 2.0f },
		{ TEXT("r.DOF.Scatter.ForegroundCompositing"), 1.0f },
		{ TEXT("r.DOF.TemporalAAQuality"), 1.0f },
		{ TEXT("r.DOF.Kernel.MaxForegroundRadius"), 0.012f },
		{ TEXT("r.DOF.Kernel.MaxBackgroundRadius"), 0.012f },
		{ TEXT("r.VolumetricCloud.ShadowMap.MaxResolution"), 2048.0f },
		{ TEXT("r.SkyLight.RealTimeReflectionCapture.TimeSlice"), 1.0f },
	};
	const FWbTune& T = FWbTune::Get();
	for (const FSetting& S : Settings)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(S.Name))
		{
			Var->Set(T.F(*(FString(TEXT("cvar.")) + S.Name), S.Value), ECVF_SetByCode);
		}
		else
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: no console variable %s"), S.Name);
		}
	}
	// Extra cvars named only in the tune file.
	TArray<FString> Lines;
	T.Dump().ParseIntoArrayLines(Lines);
	FString Extra;
	if (FParse::Value(FCommandLine::Get(), TEXT("cvars="), Extra))
	{
		TArray<FString> Pairs;
		Extra.ParseIntoArray(Pairs, TEXT(","));
		for (const FString& Pair : Pairs)
		{
			FString Name, Value;
			if (Pair.Split(TEXT(":"), &Name, &Value))
			{
				if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*Name))
				{
					Var->Set(*Value, ECVF_SetByCode);
					UE_LOG(LogWb, Display, TEXT("LogWb: cvar %s = %s"), *Name, *Value);
				}
			}
		}
	}
}

void AWbGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const TCHAR* Cmd = FCommandLine::Get();
	if (GEngine && !FParse::Param(Cmd, TEXT("screenmessages")))
	{
		GEngine->bEnableOnScreenDebugMessages = false;
		GAreScreenMessagesEnabled = false;
	}

	FString Mode;
	FParse::Value(Cmd, TEXT("wbmode="), Mode);
	if (Mode == TEXT("capture") || Mode == TEXT("shots"))
	{
		// Every frame is exactly one step of game time, however long it takes to render and encode.
		int32 Fps = 60;
		FParse::Value(Cmd, TEXT("wbfps="), Fps);
		FApp::SetFixedDeltaTime(1.0 / FMath::Clamp(Fps, 10, 240));
		FApp::SetUseFixedTimeStep(true);
		FApp::SetBenchmarking(true);
	}
	ApplyRendererSettings();
	if (Mode == TEXT("perf"))
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync"))) { V->Set(0, ECVF_SetByCode); }
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))) { V->Set(0.0f, ECVF_SetByCode); }
	}

	UWorld* World = GetWorld();
	World->SpawnActor<AWbSky>(AWbSky::StaticClass(), FTransform::Identity);
	// -gallery or -gallery=<id prefix>: the imported assets in rows on flat grass, for review.
	FString GalleryFilter;
	const bool bGallery = FParse::Value(Cmd, TEXT("gallery="), GalleryFilter) || FParse::Param(Cmd, TEXT("gallery"));
	const TSharedRef<FWbMapData> Map = bGallery ? FWbMapData::MakeFlat() : FWbMapData::Load();
	AWbTerrain* Terrain = World->SpawnActor<AWbTerrain>(AWbTerrain::StaticClass(), FTransform::Identity);
	Terrain->BuildWorld(Map);
	AWbObjects* Objects = World->SpawnActor<AWbObjects>(AWbObjects::StaticClass(), FTransform::Identity);
	if (bGallery)
	{
		FString Shots;
		Objects->Build(AWbObjects::Gallery(GalleryFilter, Shots), Terrain);
		Wb::ShotListOverride() = Wb::OutDir() / TEXT("gallery-shots.txt");
		FFileHelper::SaveStringToFile(Shots, *Wb::ShotListOverride());
	}
	else
	{
		Objects->Build(AWbObjects::FromMap(*Map), Terrain);
	}
	World->SpawnActor<AWbCapture>(AWbCapture::StaticClass(), FTransform::Identity);
}

void AWbGameMode::StartPlay()
{
	Super::StartPlay();
}
