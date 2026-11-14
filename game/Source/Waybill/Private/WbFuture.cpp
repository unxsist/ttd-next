#include "WbFuture.h"
#include "WbCapture.h"
#include "WbCommon.h"
#include "WbGameMode.h"
#include "WbObjects.h"
#include "WbRailAssets.h"
#include "WbRailWorld.h"
#include "WbSimBridge.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "WbUiSimHost.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

#include "wb/api.h"
#include "wb/command.h"

AWbFuture::AWbFuture()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

AWbFuture::~AWbFuture()
{
	delete Host;
	Host = nullptr;
}

AWbFuture* AWbFuture::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbFuture> It(World); It; ++It) { return *It; }
	}
	return nullptr;
}

int32 AWbFuture::EraOfMap(const FString& Name)
{
	return Name.EndsWith(TEXT("_2050")) ? 2050 : 1905;
}

void AWbFuture::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Cmd = FCommandLine::Get();
	MapName = TEXT("hollowbrook");
	FParse::Value(Cmd, TEXT("map="), MapName);
	AWbTerrain* Terrain = AWbTerrain::Get(this);
	FWbSimBridge* Bridge = AWbGameMode::GetSim(this);

	// ---- the maglev, if this map has a route for one (-guideway=<file> tries a route on any map)
	FString Route = Wb::DataDir() / TEXT("content") / TEXT("maps") / (MapName + TEXT("_guideway.txt"));
	FParse::Value(Cmd, TEXT("guideway="), Route);
	if (Terrain && FPaths::FileExists(Route) && !FParse::Param(Cmd, TEXT("nomaglev")))
	{
		const auto Ground = [Terrain](double X, double Y) { return Terrain->HeightAt(X, Y); };
		const double MapSize = FWbTune::Get().F(TEXT("maglev.map_size_m"), 2048.0f);
		if (Maglev.Load(Route, Ground, MapSize)) { Maglev.Build(this, Ground); }
		else { UE_LOG(LogWb, Warning, TEXT("LogWb: maglev: %s could not be read as a route (two control points at least)"), *Route); }
	}

	// ---- the film's 1905 railway
	if (Bridge && FParse::Param(Cmd, TEXT("wbfilmrail")))
	{
		Host = new FWbUiSimHost();
		Bridge->AttachUi(*Host);
		FilmStep = Host->IsRunning() ? 0 : -1;
		// Laid now, before anything can run the world forward (a film shot's clock=): the simulation is stepped
		// here one tick at a time while the commands go in, about two seconds of game time.
		const double TickSeconds = 1.0 / (30.0 * FMath::Max(Bridge->GetSpeed(), 1e-3));
		for (int32 Guard = 0; FilmStep >= 0 && !bFilmDone && Guard < 600; ++Guard)
		{
			StepFilmRail();
			Bridge->Advance(TickSeconds, true);
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: future: map %s is of %d; maglev %s; film railway %s"), *MapName, EraOfMap(MapName), Maglev.IsBuilt() ? TEXT("built") : TEXT("none"), FilmStep >= 0 ? TEXT("to be laid") : TEXT("no"));
	LightWorks();
}

// The works smoke (the house chimneys are lit by the rail world; the industries are drawn by another path and
// were not): every chimney_* anchor of an industry's asset gets a works plume, where the air has coal smoke in
// it at all (steam.chimneys; the 2050 map has none). An industry stands on its levelled yard, its asset unturned
// (the bridge hands it over at bearing 180: the asset's x is east, its y north) on the middle of its footprint.
void AWbFuture::LightWorks()
{
	AWbRailWorld* Rail = AWbRailWorld::Get(this);
	if (!Host || !Rail || FWbTune::Get().F(TEXT("steam.chimneys"), 1.0f) < 0.5f || FWbTune::Get().F(TEXT("steam.works"), 1.0f) < 0.5f) { return; }
	const std::shared_ptr<const wb::Snapshot> Snap = Host->Snapshot();
	if (!Snap || !Snap->map || !Snap->map->content) { return; }
	const wb::MapSnapshot& Ms = *Snap->map;
	int32 Stacks = 0;
	for (const wb::IndustryView& Industry : Ms.industries)
	{
		if (Industry.type >= Ms.content->industries.size()) { continue; }
		const wb::IndustryType& Type = Ms.content->industries[Industry.type];
		const std::string Asset = Type.asset.empty() ? "industry_" + Type.id : Type.asset;
		const FWbRailAssetDef& Def = WbRail::Asset(FName(UTF8_TO_TCHAR(Asset.c_str())));
		if (!Def.bValid) { continue; }
		const FVector Middle((Industry.x + Type.fp_w * 0.5) * 8.0, (Industry.y + Type.fp_h * 0.5) * 8.0, double(Industry.level));
		for (const TPair<FName, FVector>& Anchor : Def.Anchors)
		{
			if (!Anchor.Key.ToString().StartsWith(TEXT("chimney"))) { continue; }
			Rail->AddChimneySmoke(Middle + Anchor.Value + FVector(0, 0, 0.3), FWbTune::Get().F(TEXT("steam.works_strength"), 2.6f));
			++Stacks;
		}
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: future: %d works chimneys smoking"), Stacks);
}

bool AWbFuture::GetMaglevCar(int32 Index, FVector& OutPos, FVector& OutForward, double& OutSpeed) const
{
	FWbMaglevCar Car;
	if (!Maglev.GetCar(FMath::Clamp(Index, 0, FMath::Max(Maglev.NumCars() - 1, 0)), Car)) { return false; }
	OutPos = Car.Position;
	OutForward = Car.Forward;
	OutSpeed = Maglev.GetSpeed();
	return true;
}

void AWbFuture::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bTickOrderSet)
	{
		// The train is placed before the film's director looks for it, and the director may then move the clock.
		for (TActorIterator<AWbCapture> It(GetWorld()); It; ++It) { It->AddTickPrerequisiteActor(this); }
		bTickOrderSet = true;
	}
	Maglev.Tick(DeltaTime);
	if (FilmStep >= 0 && !bFilmDone) { StepFilmRail(); }
	else if (bFilmDone && Host)
	{
		// Where the film's train is, every few seconds of game time: what a shot's clock= is chosen from.
		const std::shared_ptr<const wb::Snapshot> Snap = Host->Snapshot();
		if (Snap && Snap->tick / 150 != uint32(FilmLog))
		{
			FilmLog = Snap->tick / 150;
			for (const wb::present::TrainView& Train : Snap->trains)
			{
				double P[3], D[3];
				if (FWbUiSimHost::TrainPoint(*Snap, Train.id, 0.0, P, D))
				{
					UE_LOG(LogWb, Display, TEXT("LogWb: film railway: clock %.0f s: train %u at %.0f, %.0f, %.1f; state %d; %.0f km/h"), Snap->tick / 30.0, Train.id, P[0], P[1], P[2], int32(Train.state), Train.speed_q / 65536.0 * 30.0 / 1000.0 * 3.6);
				}
			}
		}
	}
	ApplyDusk();
}

// The first railway, as the engine engineer's played game lays it by pointer (tools/rail/scripts/first_haul.txt):
// a platform row on Madderbridge's station ground, track out of its east end, south between the houses, east
// along the fields, north over the river on a bridge, and on to Long Lingholt's station ground; a depot at the
// town end of the first platform; then a line between the two stations with an express on it. One command at
// a time, each planned first, through the same tools the player's pointer drives.
void AWbFuture::StepFilmRail()
{
	const std::shared_ptr<const wb::Snapshot> Snap = Host->Snapshot();
	if (!Snap || !Snap->map || Snap->tick < FilmWaitTick) { return; }
	const wb::MapSnapshot& Ms = *Snap->map;
	const auto Do = [&](wb::Command Command, const TCHAR* What, bool bBuilds = true)
	{
		Command.company = 0;
		const wb::Plan Plan = Host->Plan(Command);
		// A build that builds nothing is a miss; a line, a stop or a purchase builds nothing on the land.
		if (!Plan.ok() || (bBuilds && Plan.items.empty() && Plan.cost == 0))
		{
			const bool bProblem = !Plan.problems.empty();
			UE_LOG(LogWb, Warning, TEXT("LogWb: film railway: %s refused: %s (tile %d, %d; %d problems)"), What,
				bProblem ? UTF8_TO_TCHAR(FWbUiSimHost::ErrText(Plan.problems[0].code)) : TEXT("nothing to build"), bProblem ? Plan.problems[0].x : -1, bProblem ? Plan.problems[0].y : -1, int32(Plan.problems.size()));
			return false;
		}
		Host->Submit(Command);
		UE_LOG(LogWb, Display, TEXT("LogWb: film railway: %s (cost %lld) at tick %u"), What, int64(Plan.cost), Snap->tick);
		return true;
	};
	const auto Drag = [&](double X0, double Y0, double X1, double Y1) { return Host->DragTrack(FMath::RoundToInt32(X0 * 1000.0), FMath::RoundToInt32(Y0 * 1000.0), FMath::RoundToInt32(X1 * 1000.0), FMath::RoundToInt32(Y1 * 1000.0), false, false); };
	FilmWaitTick = Snap->tick + 5;
	bool bOk = true;
	switch (FilmStep)
	{
	case 0: bOk = Do(Host->Platform(112, 88, false, 7), TEXT("platforms at Madderbridge")); break;
	case 1: bOk = Do(Drag(952, 708, 972, 704), TEXT("track out of the station")); break;
	case 2: bOk = Do(Drag(972, 704, 972, 664), TEXT("track south between the houses")); break;
	case 3: bOk = Do(Drag(972, 664, 1416, 652), TEXT("track east along the fields")); break;
	case 4: bOk = Do(Drag(1416, 652, 1420, 968), TEXT("track north over the river")); break;
	// North of the river the played game's drag runs on the diagonal into the flour mill that main's industries
	// put at tile 193, 136; the film's railway first runs on north, so that its diagonal passes above the mill.
	case 5: bOk = Do(Drag(1420, 968, 1420, 1010), TEXT("track north past the river")); break;
	case 6: bOk = Do(Drag(1420, 1010, 1688, 1140), TEXT("track to Long Lingholt, north of the mill")); break;
	case 7: bOk = Do(Host->Platform(211, 142, false, 7), TEXT("platforms at Long Lingholt")); break;
	case 8: bOk = Do(Host->Depot(111, 88, 1), TEXT("depot")); break;
	case 9:
		if (Ms.stations.size() < 2 || Ms.depots.empty()) { UE_LOG(LogWb, Warning, TEXT("LogWb: film railway: %d stations and %d depots after building: no train"), int32(Ms.stations.size()), int32(Ms.depots.size())); bFilmDone = true; return; }
		bOk = Do(wb::cmd::create_line(), TEXT("a line"), false);
		break;
	case 10:
	{
		if (Ms.lines.empty()) { return; }      // not there yet: ask again in a few ticks
		FilmLine = Ms.lines.back().id;
		std::vector<wb::i32> Types;
		const auto Add = [&](const char* Id, int32 Count)
		{
			for (size_t i = 0; Ms.content && i < Ms.content->vehicles.size(); ++i)
			{
				if (Ms.content->vehicles[i].id == Id) { for (int32 k = 0; k < Count; ++k) { Types.push_back(wb::i32(i)); } return; }
			}
		};
		const int32 Coaches = FMath::RoundToInt32(FWbTune::Get().F(TEXT("film.coaches"), 2.0f));
		Add("loco_express_a", 1); Add("tender_a", 1); Add("coach_a", Coaches); Add("coach_brake_a", 1);
		bOk = Do(wb::cmd::line_set_consist(FilmLine, Types), TEXT("the express's consist"), false);
		break;
	}
	case 11: bOk = Do(wb::cmd::line_add_stop(FilmLine, Ms.stations[0].id, 0, 0), TEXT("first stop"), false); break;
	case 12: bOk = Do(wb::cmd::line_add_stop(FilmLine, Ms.stations[1].id, 0, 0), TEXT("second stop"), false); break;
	case 13: bOk = Do(wb::cmd::buy_train(FilmLine, Ms.depots[0].id), TEXT("the express"), false); break;
	default:
		bFilmDone = true;
		UE_LOG(LogWb, Display, TEXT("LogWb: film railway: laid; %d trains at tick %u"), int32(Snap->trains.size()), Snap->tick);
		return;
	}
	if (!bOk && FilmStep < 9) { bFilmDone = true; UE_LOG(LogWb, Warning, TEXT("LogWb: film railway: stopped at step %d: no train"), FilmStep); return; }
	++FilmStep;
}

// Dusk in 2050: windows and lamps. future.dusk (0 day .. 1 dusk) turns up every emissive slot of the
// buildings (their instances of M_Emit carry one Intensity) and lights the street lamps. Nothing is
// collected or changed while the value is 0 and never was anything else.
void AWbFuture::ApplyDusk()
{
	const FWbTune& T = FWbTune::Get();
	const float Dusk = FMath::Clamp(T.F(TEXT("future.dusk"), 0.0f), 0.0f, 1.0f);
	if (Dusk == AppliedDusk || (Dusk <= 0.0f && !bDuskCollected)) { AppliedDusk = Dusk; return; }
	if (!bDuskCollected)
	{
		bDuskCollected = true;
		// Every emissive material on the map's objects and on the maglev's parts.
		TArray<UInstancedStaticMeshComponent*> Components;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->IsA<AWbObjects>() && *It != this) { continue; }
			TArray<UInstancedStaticMeshComponent*> Own;
			It->GetComponents<UInstancedStaticMeshComponent>(Own);
			Components.Append(Own);
		}
		TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Made;
		for (UInstancedStaticMeshComponent* C : Components)
		{
			for (int32 Slot = 0; C && Slot < C->GetNumMaterials(); ++Slot)
			{
				UMaterialInterface* M = C->GetMaterial(Slot);
				const UMaterial* Base = M ? M->GetMaterial() : nullptr;
				const FString SlotName = C->GetStaticMesh() && C->GetStaticMesh()->GetStaticMaterials().IsValidIndex(Slot) ? C->GetStaticMesh()->GetStaticMaterials()[Slot].MaterialSlotName.ToString() : FString();
				// Lamps and screens (M_Emit), and the glass of rooms lit from inside: the train's saloon (glass_saloon) and
				// the windows of the 2050 buildings (their glass is the light inside, by the art's notes).
				const bool bEmit = Base && Base->GetName() == TEXT("M_Emit");
				const bool bWindow = Base && Base->GetName() == TEXT("M_Glass") && (SlotName.Contains(TEXT("saloon")) || (SlotName.Contains(TEXT("window")) && C->GetStaticMesh()->GetName().Contains(TEXT("2050"))));
				if (!bEmit && !bWindow) { continue; }
				UMaterialInstanceDynamic*& Mid = Made.FindOrAdd(M);
				if (!Mid)
				{
					Mid = UMaterialInstanceDynamic::Create(M, this);
					float Base0 = bEmit ? 14.0f : 0.0f;
					M->GetScalarParameterValue(FHashedMaterialParameterInfo(bEmit ? TEXT("Intensity") : TEXT("Glow")), Base0);
					Lit.Add({ Mid, Base0, bWindow });
				}
				C->SetMaterial(Slot, Mid);
			}
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: future: dusk: %d lit materials on %d components"), Lit.Num(), Components.Num());
	}
	// By day a lit window is lost in the daylight (the art's own strength); at dusk it carries the picture.
	const float Gain = FMath::Lerp(T.F(TEXT("future.emit_day"), 1.0f), T.F(TEXT("future.emit_dusk"), 6.0f), Dusk);
	const float WindowGlow = FMath::Lerp(T.F(TEXT("future.window_day"), 0.0f), T.F(TEXT("future.window_dusk"), 3.0f), Dusk);
	for (const FLit& L : Lit)
	{
		if (UMaterialInstanceDynamic* Mid = L.Material.Get())
		{
			if (L.bWindow) { Mid->SetScalarParameterValue(TEXT("Glow"), FMath::Max(L.Base, WindowGlow)); }
			else { Mid->SetScalarParameterValue(TEXT("Intensity"), L.Base * Gain); }
		}
	}
	AppliedDusk = Dusk;
}
