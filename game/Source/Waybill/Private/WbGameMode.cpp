#include "WbGameMode.h"
#include "WbLoadSteps.h"
#include "PipelineStateCache.h"
#include "WbGraphics.h"
#include "WbProfile.h"
#include "UObject/UObjectGlobals.h"
#include "WbAudio.h"   // sound
#include "WbFuture.h"   // future (look)
#include "WbCamera.h"
#include "WbCapture.h"
#include "WbCommon.h"
#include "WbLife.h"
#include "WbMapData.h"
#include "WbRailWorld.h"   // rail (second engineer)
#include "WbObjects.h"
#include "WbSky.h"
#include "WbTerrain.h"
#include "WbTrains.h"
#include "WbTune.h"
#include "WbTownGreens.h"
#include "wb/api.h"
#include "WbWeather.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"   // ui: ParseOption, for the travel option above
#include "Ui/WbUiSubsystem.h"          // ui: the main menu's world
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"

AWbGameMode::AWbGameMode()
{
	DefaultPawnClass = AWbCameraPawn::StaticClass();
	HUDClass = nullptr;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
}

FWbSimBridge* AWbGameMode::GetSim(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const AWbGameMode* Mode = World ? Cast<AWbGameMode>(World->GetAuthGameMode()) : nullptr;
	return Mode ? Mode->GetSim() : nullptr;
}

void AWbGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// perf-cpu: the loading curtain comes down when the first view is whole: the land's chunks round the camera built and
	// the pipeline states precached (else the first frames hitch on shader compiles), at most 10 s after the world is made.
	if (LoadedAt > 0.0)
	{
		const AWbTerrain* Land = AWbTerrain::Get(this);
		const bool bLand = !Land || Land->NumMissingChunks() == 0;
		const bool bShaders = PipelineStateCache::NumActivePrecacheRequests() == 0;
		if ((bLand && bShaders) || FPlatformTime::Seconds() - LoadedAt > 10.0)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: load: the world is ready %.1f s after it was made (land %s, shaders %s)"), FPlatformTime::Seconds() - LoadedAt, bLand ? TEXT("whole") : TEXT("not yet"), bShaders ? TEXT("ready") : TEXT("still compiling"));
			LoadedAt = -1.0;
			WbLoad::End();
		}
		else { WbLoad::Step(TEXT("Waking the world"), 0.95f); }
	}
	WB_SCOPE(GameMode);
	if (FWbSimBridge* Bridge = GetSim())
	{
		// In a fixed-step run (capture, stills) every frame waits for its ticks: repeatable.
		{ WB_SCOPE(SimAdvance); Bridge->Advance(DeltaTime, FApp::UseFixedTimeStep()); }
		// The land changed in the simulation (a terraform command): redraw what differs.
		bool bLand = false, bTrack = false;
		if (Bridge->ConsumeMapChange(bLand, bTrack) && bLand)
		{
			// rail (chunks): only the chunks the simulation changed are compared with what is drawn and redone
			// (docs/core/api.md 12.1): a town's house redoes the ground round it, the land tool the land it moved. Track
			// changes no levels, ground or water; the railway tells the land which tiles to redo (AWbRailWorld::TellLand).
			AWbTerrain* Terrain = AWbTerrain::Get(this);
			if (Terrain && Bridge->GetChangedChunks().Num() > 0)
			{
				{ WB_SCOPE(LandChunks); Terrain->OnLandChunks(Bridge->GetChangedChunks(), [Bridge](FWbMapData& M, const FIntRect& R) { Bridge->CopyLand(M, R); }); }
			}
			// The towns' new buildings appear, and what they took down goes.
			if (AWbObjects* Objects = AWbObjects::Get(this))
			{
				TArray<FWbMapObject> Added, Removed;
				{ WB_SCOPE(DiffObjects); Bridge->DiffObjects(Added, Removed); }
				{ WB_SCOPE(ApplyObjects); if (Added.Num() > 0 || Removed.Num() > 0) { Objects->ApplyChanges(Added, Removed, Terrain); } }
				// parks item: the town greens follow the town (its new houses, the yards round them)
				if (Terrain && Terrain->GetLand().Greens.IsValid())
				{
					Terrain->GetLand().Greens->OnBuildings(Added, Removed);
					GreensDirty.Append(Bridge->GetChangedChunks());
				}
			}
		}
	}
	TickGreens();   // parks item
}

void AWbGameMode::TickGreens()
{
	// parks item (WbTownGreens.h): where the town changed, its greens again: a few blocks a frame, at most every 0.25 s
	AWbTerrain* Terrain = AWbTerrain::Get(this);
	FWbTownGreens* Greens = Terrain ? Terrain->GetLand().Greens.Get() : nullptr;
	if (!Greens || FWbTune::Get().F(TEXT("greens.dress"), 1.0f) < 0.5f) { GreensDirty.Reset(); return; }
	const double Now = FPlatformTime::Seconds();
	if (Now < GreensNext) { return; }
	GreensNext = Now + 0.25;
	// the year moves on: the decade's railings, lamps and playgrounds (FWbTownGreens::Update redresses every cell then)
	if (FWbSimBridge* Bridge = GetSim(); Bridge && !FWbTune::Get().Has(TEXT("greens.year")))
	{
		double Alpha = 0.0;
		if (const std::shared_ptr<const wb::Snapshot> Snap = Bridge->SnapshotForDrawing(Alpha)) { FWbTownGreens::Year() = int32(Snap->year); }
	}
	const FWbMapData& M = Terrain->GetLand().GetMap();
	const TArray<uint8>& Yards = M.Yard.Num() == M.W * M.H ? M.Yard : Terrain->GetLand().GetTownLawn();
	TArray<FWbMapObject> Added, Removed;
	TArray<FBox2D> Ground;   // perf (night 5): a box per block redressed
	const double T0 = FPlatformTime::Seconds();
	const int32 Rects = GreensDirty.Num();
	FVector2D Focus(M.W * 4.0, M.H * 4.0);
	if (const AWbCameraPawn* Cam = AWbCameraPawn::Get(this)) { Focus = Cam->GetPose().Look; }
	const bool bAny = Greens->Update(M, Yards, GreensDirty, Focus, FWbTune::Get().F(TEXT("greens.reach_m"), 1500.0f), Added, Removed, Ground);
	GreensDirty.Reset();
	if (!bAny) { return; }
	if (AWbObjects* Objects = AWbObjects::Get(this); Objects && (Added.Num() > 0 || Removed.Num() > 0)) { Objects->ApplyChanges(Added, Removed, Terrain); }
	for (const FBox2D& G : Ground) { Terrain->OnGreensChanged(G); }
	if (Added.Num() > 0 || Removed.Num() > 0)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: greens: %d changed places of the town: %d cells redressed, %d things placed, %.2f ms"), Rects, Removed.Num(), Added.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
	}
}

void AWbGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Sim)
	{
		Sim->Stop();
	}
	Super::EndPlay(Reason);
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
		{ TEXT("r.Tonemapper.Sharpen"), 0.35f },
		{ TEXT("r.LensFlareQuality"), 0.0f },
		// Temporal super resolution, history at the screen's own size (perf-gpu, 15 November: 200 % cost 0.8 to 2.7 ms at
		// 3440 x 1440 for nothing seen from the game camera; docs/perf/README.md, A/B 1).
		{ TEXT("r.TSR.History.ScreenPercentage"), 100.0f },
		{ TEXT("r.TSR.ShadingRejection.Flickering"), 1.0f },
		// The long lens looks at things 0.3 to 2 km away: nothing may be culled or coarsened for distance.
		{ TEXT("r.RayTracing.Culling"), 0.0f },
		// Lumen traces its own distance fields, not the card's ray tracing (perf-gpu, 15 November): from the game camera the
		// light is the same (the working notes), and building the 32 km map's ray tracing scene every frame
		// cost 3.5 ms, Lumen's hardware traces another 2.5 to 5 ms at 3440 x 1440 (docs/perf/README.md). Ray tracing off
		// also frees its structures (about 2 GB of video memory). "cvar.r.Lumen.HardwareRayTracing = 1" and
		// "cvar.r.RayTracing.Enable = 1" in a tune file bring it back.
		{ TEXT("r.Lumen.HardwareRayTracing"), 0.0f },
		{ TEXT("r.RayTracing.Enable"), 0.0f },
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
			// A tune file's value goes as written (an integer stays an integer); the default as a number.
			FString Text;
			if (T.Text(*(FString(TEXT("cvar.")) + S.Name), Text)) { Var->Set(*Text, ECVF_SetByCode); }
			else { Var->Set(S.Value, ECVF_SetByCode); }
		}
		else
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: no console variable %s"), S.Name);
		}
	}
	// Any other console variable named in the tune file ("cvar.<name> = value").
	T.ForEachPrefixedText(TEXT("cvar."), [](const FString& Name, const FString& Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*Name))
		{
			// As written: "4194304" stays an integer (a float's "4.1943e+06" made an integer cvar read 4).
			Var->Set(*Value, ECVF_SetByCode);
			UE_LOG(LogWb, Display, TEXT("LogWb: cvar %s = %s (tune file); it reads %s"), *Name, *Value, *Var->GetString());
		}
		else
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: tune file names an unknown console variable: %s"), *Name);
		}
	});
	// The frame-time governor (perf-gpu): on by default, holding the display's refresh, unless the player's settings
	// already said otherwise. Tune perf.governor 0 turns it off (the gate's uncapped measurements).
	if (!WbGraphics::GovernorWasSet())
	{
		WbGraphics::SetGovernor(T.F(TEXT("perf.governor"), 1.0f) > 0.5f, T.F(TEXT("perf.governor_hz"), 0.0f), int32(T.F(TEXT("perf.governor_min_pct"), 60.0f)));
	}
}

void AWbGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	{
		// perf-cpu: each garbage collection's time in the log and the CSV (Wb/GcMs): the frames of 75-190 ms no system's
		// scope explained came about once a minute, as the collections do
		static bool bGcHooked = false;
		static double GcStart = 0.0;
		if (!bGcHooked)
		{
			bGcHooked = true;
			FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddLambda([]() { GcStart = FPlatformTime::Seconds(); });
			FCoreUObjectDelegates::GetPostGarbageCollect().AddLambda([]()
			{
				const double Ms = (FPlatformTime::Seconds() - GcStart) * 1000.0;
				UE_LOG(LogWb, Display, TEXT("LogWb: gc: a garbage collection took %.1f ms on the game thread"), Ms);
				CSV_CUSTOM_STAT(Wb, GcMs, float(Ms), ECsvCustomStatOp::Set);
			});
		}
	}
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
	// -wxscene: the weathering proof (WbWeather.h), on the same flat grass.
	const bool bProof = FParse::Param(Cmd, TEXT("wxscene"));
	const bool bGallery = bProof || FParse::Value(Cmd, TEXT("gallery="), GalleryFilter) || FParse::Param(Cmd, TEXT("gallery"));
	// The simulation's map, or the stand-in when it cannot be loaded (or with -standin).
	TSharedPtr<FWbMapData> MapPtr;
	TFunction<double(double, double)> CoreHeight;
	// >>> rail (second engineer): the railway. With -rail=test or -rail=stress it brings its own
	// simulation and land (the rail test layout, the scale spike's field); otherwise it draws the
	// railway of the map loaded below (BuildRailway, further down). -rail=off: no railway.
	AWbRailWorld* Rail = World->SpawnActor<AWbRailWorld>(AWbRailWorld::StaticClass(), FTransform::Identity);
	MapPtr = bGallery ? TSharedPtr<FWbMapData>() : Rail->CreateWorld(CoreHeight);
	// <<< rail
	if (bGallery)
	{
		MapPtr = FWbMapData::MakeFlat();
	}
	else if (!MapPtr)   // rail: was a plain else
	{
		if (!FParse::Param(Cmd, TEXT("standin")))
		{
			FString MapName = TEXT("hollowbrook"), Error;
			FParse::Value(Cmd, TEXT("map="), MapName);
			// >>> ui (interface engineer): a new game, or the way back to the main menu, arrives as a travel option of
			// this same level (UGameplayStatics::OpenLevel(..., "map=<name>")), and wins over the command line.
			// A plain start of the game (no map named, no script, no showcase) opens on the main menu over the
			// world of the newest saved game, or over Marlvale (UWbUiSubsystem::MenuWorld).
			FString MenuSave;
			{
				const FString Travel = UGameplayStatics::ParseOption(Options, TEXT("map"));
				if (!Travel.IsEmpty()) { MapName = Travel; }
				else if (UGameplayStatics::ParseOption(Options, TEXT("load")).IsEmpty()) { UWbUiSubsystem::MenuWorld(MapName, MenuSave); }
			}
			// <<< ui
			Sim = MakeUnique<FWbSimBridge>();
			// >>> rail (building): a saved game instead of a map: -load=<file>, or the travel option load=<file>.
			FString SaveFile = UGameplayStatics::ParseOption(Options, TEXT("load"));
			if (SaveFile.IsEmpty()) { FParse::Value(Cmd, TEXT("load="), SaveFile); }
			// <<< rail
			if (SaveFile.IsEmpty()) { SaveFile = MenuSave; }   // ui (interface engineer)
			bool bLoaded = false;
			// perf-cpu: the map or save is read and decoded on a worker while this thread keeps the window answering (a
			// 32 km region is seconds of it), and so is the drawing's copy of the map.
			WbLoad::Step(TEXT("Reading the map"), 0.02f);
			{
				WB_SCOPE(LoadSim);
				FWbSimBridge* Loading = Sim.Get();
				const FString ContentDir = Wb::DataDir() / TEXT("content");
				WbLoad::OffThread([&bLoaded, &Error, Loading, ContentDir, SaveFile, MapName]() { bLoaded = SaveFile.IsEmpty() ? Loading->Load(ContentDir, MapName, Error) : Loading->LoadSaved(ContentDir, SaveFile, Error); });
			}
			if (bLoaded)
			{
				WbLoad::Step(TEXT("Reading the map"), 0.15f);
				{ WB_SCOPE(LoadMapData); FWbSimBridge* Loading = Sim.Get(); TSharedPtr<FWbMapData> Made; WbLoad::OffThread([&Made, Loading]() { Made = Loading->MakeMapData(); }); MapPtr = Made; }
				FWbSimBridge* Bridge = Sim.Get();
				CoreHeight = [Bridge](double X, double Y) { return Bridge->TerrainHeight(X, Y); };
			}
			else
			{
				UE_LOG(LogWb, Warning, TEXT("LogWb: the simulation's map did not load (%s); showing the stand-in"), *Error);
				Sim.Reset();
			}
		}
		if (!MapPtr)
		{
			MapPtr = FWbMapData::LoadStandIn();
		}
	}
	const TSharedRef<FWbMapData> Map = MapPtr.ToSharedRef();
	UE_LOG(LogWb, Display, TEXT("LogWb: map %dx%d tiles, %d objects, backdrop %dx%d at %d m, source: %s"),
		Map->W, Map->H, Map->Objects.Num(), Map->BackW, Map->BackH, Map->BackCell, *Map->Source);
	WbSite::AddPads(*Map);   // rail (site fit): made ground for the lane between a bank and a road bridge's end, before the land is built
	// parks item: the town greens are dressed for the game's year (the land works them out with its yards)
	FWbTownGreens::Year() = FMath::RoundToInt32(FWbTune::Get().F(TEXT("greens.year"), Map->Year > 0 ? float(Map->Year) : FWbTune::Get().F(TEXT("decade.year"), 1905.0f)));
	AWbTerrain* Terrain = World->SpawnActor<AWbTerrain>(AWbTerrain::StaticClass(), FTransform::Identity);
	WbLoad::Step(TEXT("Shaping the land"), 0.25f);
	{ WB_SCOPE(LoadTerrain); Terrain->BuildWorld(Map, MoveTemp(CoreHeight), Sim.Get()); }   // ground: the land reads the track lines (cess, cinder strip)
	WbLoad::Step(TEXT("Building the towns"), 0.5f);
	if (AWbSky* Sky = AWbSky::Get(this); Sky && !FParse::Param(Cmd, TEXT("season")) && FCString::Strifind(Cmd, TEXT("-season=")) == nullptr)
	{
		Sky->SetSeason(Map->StartSeason);
	}
	// >>> life: before the objects are placed, so it can take the ones that move (AWbObjects::Build offers each).
	AWbLife* Life = World->SpawnActor<AWbLife>(AWbLife::StaticClass(), FTransform::Identity);
	// <<< life
	AWbObjects* Objects = World->SpawnActor<AWbObjects>(AWbObjects::StaticClass(), FTransform::Identity);
	if (bGallery)
	{
		FString Shots;
		Objects->Build(bProof ? WbWeather::ProofScene(Shots, Terrain->HeightAt(250.0, 330.0)) : AWbObjects::Gallery(GalleryFilter, Shots), Terrain);
		Wb::ShotListOverride() = Wb::OutDir() / TEXT("gallery-shots.txt");
		FFileHelper::SaveStringToFile(Shots, *Wb::ShotListOverride());
	}
	else
	{
		TArray<FWbPlacement> Placements;
		{ WB_SCOPE(LoadPlacements); Placements = AWbObjects::FromMap(*Map); }
		WbSite::SeatMapStructures(Placements, *Map);   // rail (site fit): a road bridge stands at its approaches' level, a weir with its crest at the upper water
		AWbObjects::AddBackdropTrees(*Map, Placements);
		// parks item: the town greens' dressing (WbTownGreens.h): fences, sheds, park railings, paths' benches, trees
		if (FWbTownGreens* Greens = Terrain->GetLand().Greens.Get(); Greens && FWbTune::Get().F(TEXT("greens.dress"), 1.0f) > 0.5f)
		{
			TArray<FWbMapObject> Dressing;
			Greens->AllItems(Dressing);
			Placements.Reserve(Placements.Num() + Dressing.Num());
			for (const FWbMapObject& O : Dressing) { Placements.Add(AWbObjects::FromMapObject(O)); }
		}
		{ WB_SCOPE(LoadObjects); Objects->Build(Placements, Terrain); }
	}
	// >>> rail: track, structures, lineside, trains and steam. For a map loaded above the railway reads the
	// bridge's simulation (one world, stepped by the bridge); it then draws the trains, and AWbTrains only
	// answers the follow camera. Before Bridge->Start(): a rail shot may run the world on to its moment.
	WbLoad::Step(TEXT("Laying track and roads"), 0.75f);
	bool bRailBuilt = false;
	{ WB_SCOPE(LoadRail); bRailBuilt = !bGallery && Rail->BuildRailway(GetSim()); }
	if (bRailBuilt) { FCommandLine::Append(TEXT(" -notrains")); }
	// <<< rail
	if (FWbSimBridge* Bridge = GetSim())
	{
		AWbTrains* Trains = World->SpawnActor<AWbTrains>(AWbTrains::StaticClass(), FTransform::Identity);
		Trains->Init(Bridge);
		Trains->AddTickPrerequisiteActor(this);
		float GameSpeed = 1.0f;
		if (FParse::Value(Cmd, TEXT("speed="), GameSpeed)) { Bridge->SetSpeed(GameSpeed); }
		Bridge->Start();
	}
	// >>> life: the land, the objects, the railway and the clock are there: everybody finds something to do.
	WbLoad::Step(TEXT("Waking the world"), 0.9f);
	{ WB_SCOPE(LoadLife); Life->Begin(Terrain, GetSim(), bGallery); }
	LoadedAt = FPlatformTime::Seconds();   // perf-cpu: the curtain goes once the view is whole (Tick)
	// <<< life
	World->SpawnActor<AWbWeather>(AWbWeather::StaticClass(), FTransform::Identity);
	World->SpawnActor<AWbCapture>(AWbCapture::StaticClass(), FTransform::Identity);
	World->SpawnActor<AWbAudio>(AWbAudio::StaticClass(), FTransform::Identity);   // sound: the world as the camera hears it
	// >>> future (look): the maglev of a 2050 map, and the film's helpers. Does nothing on a map without a route.
	if (!bGallery) { World->SpawnActor<AWbFuture>(AWbFuture::StaticClass(), FTransform::Identity); }
	// <<< future
}

