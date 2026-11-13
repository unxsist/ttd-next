#include "WbRailWorld.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "WbCapture.h"
#include "WbMapData.h"
#include "WbRailSim.h"
#include "WbSky.h"
#include "WbTune.h"

namespace
{
	FVector V3(const wb::present::Vec3& V) { return FVector(V.x, V.y, V.z); }

	/** The drawn land's height at a rail-space position (the stress field is drawn shifted). */
	double GroundAt(double X, double Y)
	{
		const FVector O = WbRail::Origin();
		return AWbCameraPawn::GroundHeight(X + O.X, Y + O.Y) - O.Z;
	}

	/** Geometry of a vehicle as its sidecar states it, in the terms the simulation uses. */
	bool PatchFromSidecar(const wb::VehicleType& Type, FWbRailVehiclePatch& Out)
	{
		const FName Asset = FWbTrainRender::AssetOfVehicle(Type);
		const FWbRailAssetDef& Def = WbRail::Asset(Asset);
		if (!Def.bValid || Def.Length <= 0.1) { return false; }
		const auto FromFront = [&](double Y) { return FMath::RoundToInt32((Y + Def.Length * 0.5) * 1000.0); };
		Out.Id = Type.id;
		Out.Asset = TCHAR_TO_UTF8(*Asset.ToString());
		Out.LengthMm = FMath::RoundToInt32(Def.Length * 1000.0);
		TArray<double> Pivots, Axles, Drivers;
		for (const FWbRailPartDef& P : Def.Parts)
		{
			if (P.Kind == EWbRailPart::Bogie)
			{
				wb::BogieDef B;
				B.pivot_mm = FromFront(P.At.Y);
				for (const FWbRailPartDef& C : P.Children)
				{
					if (C.Kind != EWbRailPart::Wheelset) { continue; }
					B.wheel_radius_mm = FMath::RoundToInt32(C.Radius * 1000.0);
					B.axle_offsets_mm.push_back(FMath::RoundToInt32(C.At.Y * 1000.0));
				}
				Out.Bogies.push_back(B);
				Pivots.Add(P.At.Y);
			}
			else if (P.Kind == EWbRailPart::Wheelset)
			{
				wb::AxleDef A;
				A.pos_mm = FromFront(P.At.Y);
				A.wheel_radius_mm = FMath::RoundToInt32(P.Radius * 1000.0);
				A.driver = P.CrankRadius > 0.0;
				Out.Axles.push_back(A);
				Axles.Add(P.At.Y);
				if (A.driver) { Drivers.Add(P.At.Y); }
			}
		}
		Pivots.Sort();
		Axles.Sort();
		if (Pivots.Num() == 0 && Axles.Num() < 2) { return false; }
		// The two points that ride on the centre line: bogie pivots where there are any, the outer axles otherwise;
		// an engine with one bogie rides on it and on the middle of its coupled wheels.
		double Front = 0.0, Rear = 0.0;
		if (Pivots.Num() >= 2) { Front = Pivots[0]; Rear = Pivots.Last(); }
		else if (Pivots.Num() == 1)
		{
			const TArray<double>& Fixed = Drivers.Num() ? Drivers : Axles;
			double Mid = 0.0;
			for (const double Y : Fixed) { Mid += Y; }
			Mid = Fixed.Num() ? Mid / Fixed.Num() : Pivots[0] + 3.0;
			Front = FMath::Min(Pivots[0], Mid);
			Rear = FMath::Max(Pivots[0], Mid);
		}
		else { Front = Axles[0]; Rear = Axles.Last(); }
		Out.GuideFrontMm = FromFront(Front);
		Out.GuideRearMm = FromFront(Rear);
		return Out.GuideRearMm > Out.GuideFrontMm;
	}
}

AWbRailWorld::AWbRailWorld()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);   // the track's components are static; the trains' attach as movable children
	SetRootComponent(Root);
}

AWbRailWorld::~AWbRailWorld() = default;

AWbRailWorld* AWbRailWorld::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		for (TActorIterator<AWbRailWorld> It(World); It; ++It) { return *It; }
	}
	return nullptr;
}

// ---- Creating the world -----------------------------------------------------------------------

bool AWbRailWorld::LoadContent(bool bFitToSidecars)
{
	FString Objects, Vehicles;
	const FString ContentDir = Wb::DataDir() / TEXT("content");
	FFileHelper::LoadFileToString(Objects, *(ContentDir / TEXT("objects.wbreg")));
	if (!FFileHelper::LoadFileToString(Vehicles, *(ContentDir / TEXT("vehicles.wbveh"))))
	{
		UE_LOG(LogWb, Error, TEXT("LogWb: rail: no vehicle roster at %s (Tools/Pc/stage-data.ps1 copies it): no railway"), *ContentDir);
		return false;
	}
	Sim = MakeUnique<FWbRailSim>();
	std::string Err;
	if (!Sim->LoadContent(TCHAR_TO_UTF8(*Objects), TCHAR_TO_UTF8(*Vehicles), Err))
	{
		UE_LOG(LogWb, Error, TEXT("LogWb: rail: content: %s"), UTF8_TO_TCHAR(Err.c_str()));
		Sim.Reset();
		return false;
	}
	// In the rail layouts a vehicle's geometry is taken from its sidecar, so wheels sit under their axle boxes
	// and couplings meet whatever the roster says. Not for the game's map: there this simulation must stay
	// identical to the bridge's, and the roster was brought in line with the art on main.
	int32 Fitted = 0;
	if (const wb::Content* Pending = bFitToSidecars ? Sim->PendingContent() : nullptr)
	{
		for (const wb::VehicleType& Type : Pending->vehicles)
		{
			FWbRailVehiclePatch Patch;
			if (PatchFromSidecar(Type, Patch))
			{
				if (Patch.LengthMm != Type.length_mm)
				{
					UE_LOG(LogWb, Warning, TEXT("LogWb: rail: vehicle %s: roster length %d mm, art %d mm"), UTF8_TO_TCHAR(Type.id.c_str()), Type.length_mm, Patch.LengthMm);
				}
				Sim->PatchVehicle(Patch);
				++Fitted;
			}
		}
	}
	Sim->FinishContent();
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: roster loaded; %d vehicle types fitted to their sidecars"), Fitted);
	return true;
}

TSharedPtr<FWbMapData> AWbRailWorld::CreateWorld(TFunction<double(double, double)>& OutCoreHeight)
{
	const TCHAR* Cmd = FCommandLine::Get();
	Mode = TEXT("map");
	FParse::Value(Cmd, TEXT("rail="), Mode);
	FParse::Value(Cmd, TEXT("railshot="), ShotName);
	if (Mode != TEXT("test") && Mode != TEXT("stress")) { return nullptr; }
	if (!LoadContent(true)) { return nullptr; }

	std::string Err;
	bool bOk = false;
	if (Mode == TEXT("stress"))
	{
		int32 Count = 3000;
		FParse::Value(Cmd, TEXT("railtrains="), Count);
		bOk = Sim->BuildStressLayout(FMath::Clamp(Count, 1, 20000), Err);
	}
	else
	{
		bOk = Sim->BuildTestLayout(FParse::Param(Cmd, TEXT("railgoods")), Err);
	}
	if (!bOk)
	{
		UE_LOG(LogWb, Error, TEXT("LogWb: rail: layout '%s' failed: %s"), *Mode, UTF8_TO_TCHAR(Err.c_str()));
		Sim.Reset();
		return nullptr;
	}
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	const wb::Map& Map = Snap->map->map;
	Sim->BuildGeometry(Map, Geometry);
	bHaveGeometry = true;
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: layout '%s': %dx%d tiles, %d trains, %d centre lines, %d junctions, %d structures"),
		*Mode, Map.width(), Map.height(), int32(Snap->trains.size()), int32(Geometry.lines.size()), int32(Geometry.junctions.size()), int32(Geometry.structures.size()));
	if (Mode == TEXT("stress"))
	{
		// The field is drawn centred on the land's own 512 m square, on flat ground.
		WbRail::SetOrigin(FVector(256.0 - Map.width() * 4.0, 256.0 - Map.height() * 4.0, 0.0));
		return MakeFlatLand(2);
	}
	// The land follows the simulation's own smooth surface, which is cut open where a tunnel comes out.
	FWbRailSim* Rail = Sim.Get();
	OutCoreHeight = [Rail](double X, double Y) { return Rail->GroundHeight(X, Y); };
	return MakeLand(Map);
}

TSharedRef<FWbMapData> AWbRailWorld::MakeFlatLand(int32 Level) const
{
	TSharedRef<FWbMapData> Out = MakeShared<FWbMapData>();
	FWbMapData& M = *Out;
	M.W = M.H = 64;
	M.Corner.Init(int8(Level), 65 * 65);
	M.Ground.Init(uint8(EWbGround::Grass), 64 * 64);
	M.GroundVar.Init(0, 64 * 64);
	M.WaterLevel.Init(FWbMapData::NoWater, 64 * 64);
	M.Flat.Init(1, 64 * 64);
	M.Source = TEXT("rail stress field (flat)");
	return Out;
}

TSharedRef<FWbMapData> AWbRailWorld::MakeLand(const wb::Map& Map) const
{
	TSharedRef<FWbMapData> Out = MakeShared<FWbMapData>();
	FWbMapData& M = *Out;
	const int32 W = Map.width(), H = Map.height();
	M.W = W;
	M.H = H;
	M.Corner.SetNum((W + 1) * (H + 1));
	for (int32 Y = 0; Y <= H; ++Y) { for (int32 X = 0; X <= W; ++X) { M.Corner[Y * (W + 1) + X] = int8(Map.corner(X, Y)); } }
	M.Ground.SetNum(W * H);
	M.GroundVar.SetNum(W * H);
	M.WaterLevel.SetNum(W * H);
	M.Flat.SetNum(W * H);
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			const wb::Tile& T = Map.tile(X, Y);
			const int32 I = Y * W + X;
			M.Ground[I] = T.ground;
			M.GroundVar[I] = T.ground_var;
			M.WaterLevel[I] = T.ground == uint8(wb::Ground::Water) ? T.water_level : FWbMapData::NoWater;
			M.Flat[I] = (T.track != 0 || T.station != 0) ? 1 : 0;
		}
	}
	M.Source = FString::Printf(TEXT("rail test layout (wb::Sim, %dx%d)"), W, H);
	return Out;
}

// ---- Building what is drawn -------------------------------------------------------------------

void AWbRailWorld::RebuildFromMap(const wb::Snapshot& Snapshot)
{
	const wb::Map& Map = Snapshot.map->map;
	if (!bHaveGeometry || BuiltTrackRevision != 0xFFFFFFFFu) { Sim->BuildGeometry(Map, Geometry); bHaveGeometry = true; }   // the first time CreateWorld() may already have
	BuiltTrackRevision = Snapshot.map->track_revision;
	Track.Build(this, Map, Geometry);
	// What the map already places as objects (Hollowbrook brings its own poles, levers and signals) is not placed twice.
	TSet<FName> Placed;
	const wb::Content& Content = Sim->Content();
	for (wb::u32 i = 0; i < Map.objects.slot_count(); ++i)
	{
		if (!Map.objects.alive_at(i)) { continue; }
		const wb::u16 Type = Map.objects.at(i).type;
		if (Type < Content.objects.size()) { Placed.Add(FName(UTF8_TO_TCHAR(Content.objects[Type].id.c_str()))); }
	}
	Lineside.Build(this, Map, Geometry, Track, Placed, [](double X, double Y) { return GroundAt(X, Y); });
	const FWbRailTrack::FStats& S = Track.GetStats();
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: track built in %.1f ms: %.0f m, %d plain lines, %d turnouts, %d instances in %d components, %d spline mesh components; lineside %d instances in %d components, %d signals"),
		S.BuildMs, S.Metres, S.Lines, S.Junctions, S.Instances, S.Components, S.SplineComponents, Lineside.GetStats().Instances, Lineside.GetStats().Components, Lineside.GetStats().Signals);
}

bool AWbRailWorld::BuildRailway(const FString& MapName)
{
	const TCHAR* Cmd = FCommandLine::Get();
	if (!Sim && Mode == TEXT("map") && !MapName.IsEmpty())
	{
		// The game's own map: the same file the bridge loaded, read into the rail simulation.
		FString Text;
		const FString Path = Wb::DataDir() / TEXT("content") / TEXT("maps") / (MapName + TEXT(".wbmap"));
		std::string Err;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !LoadContent(false) || !Sim->LoadMapText(TCHAR_TO_UTF8(*Text), Err))
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: rail: map %s not loaded (%s): no railway"), *Path, UTF8_TO_TCHAR(Err.c_str()));
			Sim.Reset();
		}
		else
		{
			double GameSpeed = 1.0;
			if (FParse::Value(Cmd, TEXT("speed="), GameSpeed)) { Speed = GameSpeed; }
		}
	}
	if (!Sim) { return false; }
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	RebuildFromMap(*Snap);
	Trains.Init(this, Sim.Get());
	Steam.Init(this);

	// Where the clock starts: a shot knows which moment it wants; -railwarp overrides.
	double Warp = 0.0;
	if (ShotName == TEXT("pullaway")) { Warp = 9.0; }
	else if (ShotName == TEXT("junction")) { Warp = 24.0; }
	else if (ShotName == TEXT("curve")) { Warp = 36.0; }
	else if (ShotName == TEXT("pass")) { Warp = 51.0; }
	else if (ShotName == TEXT("viaduct")) { Warp = 99.0; }
	else if (ShotName == TEXT("tunnel")) { Warp = 66.0; }
	FParse::Value(Cmd, TEXT("railwarp="), Warp);
	FParse::Value(Cmd, TEXT("railspeed="), Speed);
	// The close shots stand a tripod on the ballast: the camera may come nearer the ground than a player's.
	if (!ShotName.IsEmpty() && ShotName != TEXT("curve") && !FWbTune::Get().Has(TEXT("cam.clearance"))) { FWbTune::Get().Set(TEXT("cam.clearance"), TEXT("0.35")); }
	WarpTicks = FMath::Max<int64>(0, FMath::RoundToInt64(Warp * 30.0));
	if (WarpTicks > 0) { Sim->Step(int(WarpTicks)); }
	std::vector<wb::Event> Events;
	Sim->DrainEvents(Events);

	FString RunMode;
	FParse::Value(Cmd, TEXT("wbmode="), RunMode);
	bWaitForSim = FApp::UseFixedTimeStep();
	// A capture's clock starts with its first recorded frame, not while shaders and textures are still arriving.
	bHoldForCapture = RunMode == TEXT("capture") && !ShotName.IsEmpty();
	SimThread.Start(30.0, [this](uint64) { Sim->Step(1); });
	bBuilt = true;
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: running (%s); %d trains; warp %.1f s, speed %.2f, shot '%s'"), *Mode, int32(Snap->trains.size()), Warp, Speed, *ShotName);
	return !Snap->trains.empty();
}

// ---- Every frame ------------------------------------------------------------------------------

void AWbRailWorld::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bBuilt || !Sim) { return; }
	AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	if (!bTickOrderSet)
	{
		// The capture's director places the camera first, a rail shot may then replace that pose, and the camera applies it.
		for (TActorIterator<AWbCapture> It(GetWorld()); It; ++It) { AddTickPrerequisiteActor(*It); }
		if (Cam) { Cam->AddTickPrerequisiteActor(this); }
		bTickOrderSet = true;
	}
	if (bHoldForCapture && IFileManager::Get().FileExists(*(Wb::OutDir() / TEXT("capture.mp4")))) { bHoldForCapture = false; }
	const double Dt = bHoldForCapture ? 0.0 : double(DeltaTime) * Speed;
	SimSeconds += Dt;
	ShotSeconds += bHoldForCapture ? 0.0 : double(DeltaTime);
	SimThread.AdvanceTo(SimSeconds, bWaitForSim);

	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	if (!Snap || !Snap->map) { return; }
	if (Snap->map->track_revision != BuiltTrackRevision) { RebuildFromMap(*Snap); }
	// One tick behind the simulation, so there are always two real states to blend between.
	const double Alpha = FMath::Clamp(double(WarpTicks) + SimSeconds * 30.0 - (double(Snap->tick) - 1.0), 0.0, 1.0);
	Trains.Update(*Snap, Alpha, Dt);

	std::vector<wb::Event> Events;
	Sim->DrainEvents(Events);
	for (const wb::Event& E : Events)
	{
		if (E.type == wb::EventType::TrainWhistle) { Steam.Whistle(E.a); Lineside.OnWhistle(E.a); }
	}
	Lineside.Update(Trains, Dt);

	FVector CamPos = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		CamPos = PC->PlayerCameraManager->GetCameraLocation();
		CamRot = PC->PlayerCameraManager->GetCameraRotation();
	}
	const FRotationMatrix Rm(CamRot);
	const AWbSky* Sky = AWbSky::Get(this);
	// While a capture waits for its first frame the train stands still, but its steam keeps drifting:
	// the recording must not open on an engine with no breath.
	Steam.Update(Trains, bHoldForCapture ? double(DeltaTime) : Dt, CamPos, Rm.GetScaledAxis(EAxis::Y), Rm.GetScaledAxis(EAxis::Z), Sky ? Sky->GetSunDirection() : FVector(0.5, 0.5, 0.7).GetSafeNormal());

	if (Cam && !ShotName.IsEmpty())
	{
		FWbCamPose Pose;
		if (EvaluateShot(ShotSeconds, Pose)) { Cam->SetDirected(Pose, ShotSeconds <= 0.0); }
	}

	// Numbers for the spikes.
	const FWbTrainRender::FStats& Ts = Trains.GetStats();
	++Frames;
	SumPose += Ts.PoseMs;
	SumPush += Ts.PushMs;
	SumSteam += Steam.GetUpdateMs();
	SumTick += SimThread.GetAverageTickMs();
	WorstTick = FMath::Max(WorstTick, SimThread.GetWorstTickMs());
	LogClock += DeltaTime;
	if (LogClock >= 5.0)
	{
		LogClock = 0.0;
		UE_LOG(LogWb, Display, TEXT("LogWb: rail: t=%.1f s  %d trains, %d vehicles, %d instances; pose %.2f ms, push %.2f ms, steam %.2f ms (%d puffs), sim tick %.3f ms (worst %.2f)"),
			SimSeconds + WarpTicks / 30.0, Ts.Trains, Ts.Vehicles, Ts.Instances, Ts.PoseMs, Ts.PushMs, Steam.GetUpdateMs(), Steam.NumPuffs(), SimThread.GetAverageTickMs(), SimThread.GetWorstTickMs());
	}
}

void AWbRailWorld::EndPlay(const EEndPlayReason::Type Reason)
{
	SimThread.Shutdown();
	if (bBuilt) { WriteReport(); }
	Super::EndPlay(Reason);
}

void AWbRailWorld::WriteReport() const
{
	const FWbTrainRender::FStats& Ts = Trains.GetStats();
	const FWbRailTrack::FStats& Ks = Track.GetStats();
	const double N = FMath::Max(Frames, 1);
	const FString Json = FString::Printf(TEXT("{\n  \"mode\": \"%s\",\n  \"trains\": %d,\n  \"vehicles\": %d,\n  \"vehicle_instances\": %d,\n  \"vehicle_components\": %d,\n  \"pose_ms_avg\": %.3f,\n  \"instance_push_ms_avg\": %.3f,\n  \"steam_ms_avg\": %.3f,\n  \"sim_tick_ms_avg\": %.4f,\n  \"sim_tick_ms_worst\": %.3f,\n  \"track_metres\": %.0f,\n  \"track_instances\": %d,\n  \"track_components\": %d,\n  \"track_spline_components\": %d,\n  \"track_build_ms\": %.1f,\n  \"frames\": %d\n}\n"),
		*Mode, Ts.Trains, Ts.Vehicles, Ts.Instances, Ts.Components, SumPose / N, SumPush / N, SumSteam / N, SumTick / N, WorstTick, Ks.Metres, Ks.Instances, Ks.Components, Ks.SplineComponents, Ks.BuildMs, Frames);
	FFileHelper::SaveStringToFile(Json, *(Wb::OutDir() / TEXT("rail.json")));
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: report %s"), *Json.Replace(TEXT("\n"), TEXT(" ")));
}

// ---- For the camera and the director ----------------------------------------------------------

uint32 AWbRailWorld::GetHeroTrain() const { return Sim ? Sim->HeroTrain() : 0xFFFFFFFFu; }

bool AWbRailWorld::GetVehicle(uint32 TrainId, int32 VehicleIndex, FWbRailVehicleInfo& Out) const
{
	Out = FWbRailVehicleInfo();
	const FWbTrainState* Train = Trains.FindTrain(TrainId);
	if (!Train || Train->NumVehicles == 0) { return false; }
	const int32 Index = Train->FirstVehicle + FMath::Clamp(VehicleIndex, 0, Train->NumVehicles - 1);
	if (!Trains.GetBodies().IsValidIndex(Index)) { return false; }
	const FWbRailFrame& Body = Trains.GetBodies()[Index];
	Out.bValid = true;
	Out.Position = Body.O + WbRail::Origin();
	Out.Forward = -Body.Y;
	Out.Up = Body.Z;
	Out.Speed = Train->Speed;
	Out.NumVehicles = Train->NumVehicles;
	return true;
}

TArray<FWbRailPoiInfo> AWbRailWorld::GetPointsOfInterest() const
{
	TArray<FWbRailPoiInfo> Out;
	if (!Sim) { return Out; }
	for (const FWbRailPoi& P : Sim->Pois())
	{
		Out.Add({ FName(UTF8_TO_TCHAR(P.Kind.c_str())), FVector(P.X, P.Y, P.Z) + WbRail::Origin(), P.Bearing });
	}
	return Out;
}

// ---- The review shots (docs/review/ue-rail) ---------------------------------------------------

bool AWbRailWorld::EvaluateShot(double Time, FWbCamPose& Out)
{
	FWbRailVehicleInfo Loco;
	GetVehicle(GetHeroTrain(), 0, Loco);
	const FVector LocoPos = Loco.bValid ? Loco.Position : FVector(264, 76, 10.45);
	const FVector LocoFwd = Loco.bValid ? Loco.Forward : FVector(1, 0, 0);
	// A camera on a tripod: it stands still and looks at a point.
	const auto Tripod = [&Out](const FVector& Camera, const FVector& Look, double Fov, double Blur)
	{
		const FVector D = Look - Camera;
		Out.Look = FVector2D(Look.X, Look.Y);
		Out.LookZ = Look.Z;
		Out.Dist = FMath::Max(D.Size(), 0.5);
		Out.Bearing = FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y));
		Out.Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-D.Z / Out.Dist, -1.0, 1.0)));
		Out.Fov = Fov;
		Out.Blur = Blur;
	};
	// The operator follows the subject a little late, as a hand on a fluid head does.
	const auto Follow = [this](const FVector& Target, double Rate)
	{
		if (!bHaveSmoothLook) { SmoothLook = Target; bHaveSmoothLook = true; }
		SmoothLook = FMath::Lerp(SmoothLook, Target, 1.0 - FMath::Exp(-Rate / 60.0));
		return SmoothLook;
	};
	const FWbTune& T = FWbTune::Get();
	const double U = FMath::Clamp(Time / 20.0, 0.0, 1.0);
	if (ShotName == TEXT("pullaway"))
	{
		// Low, ahead of the engine and to its sunny side: it starts, comes on and passes close with its rods working.
		const FVector Camera(T.F(TEXT("railshot.pullaway.x"), 287.0f), T.F(TEXT("railshot.pullaway.y"), 69.8f), T.F(TEXT("railshot.pullaway.z"), 11.25f));
		Tripod(Camera, Follow(LocoPos + LocoFwd * 0.8 + FVector(0, 0, 1.35), 5.0), FMath::Lerp(27.0, 34.0, U), 0.35);
		return true;
	}
	if (ShotName == TEXT("junction"))
	{
		Tripod(FVector(315.5, 61.5, 11.9), FVector(303.6, 69.4, 10.5), 30.0, 0.3);
		return true;
	}
	if (ShotName == TEXT("pass"))
	{
		// Side-on from the sunny side of the east straight: the whole train runs through the frame.
		Tripod(FVector(356.0, 200.0, 15.0), FVector(388.0, 200.0, 14.9), 40.0, 0.3);
		return true;
	}
	if (ShotName == TEXT("curve"))
	{
		// The classic view at gameplay distance, over the south-east curve.
		Out.Look = FVector2D(372.0, 92.0);
		Out.Bearing = 20.0;
		Out.Pitch = 40.0;
		Out.Dist = 250.0;
		Out.Fov = 15.0;
		Out.Blur = 1.0;
		return true;
	}
	if (ShotName == TEXT("viaduct"))
	{
		// Side-on from over the river, tracking the engine a little as it crosses.
		const FVector Look(76.0, FMath::Lerp(192.0, Follow(LocoPos, 3.0).Y, 0.45), 9.0);
		Tripod(FVector(-62.0, 180.0, 22.0), Look, 30.0, 0.6);
		return true;
	}
	if (ShotName == TEXT("tunnel"))
	{
		Tripod(FVector(292.0, 268.5, 15.6), FVector(266.0, 276.0, 15.5), 32.0, 0.4);
		return true;
	}
	if (ShotName == TEXT("stress"))
	{
		Out.Look = FVector2D(256.0, 256.0);
		Out.Bearing = FMath::Lerp(0.0, 25.0, FMath::Clamp(Time / 40.0, 0.0, 1.0));
		Out.Pitch = 42.0;
		Out.Dist = T.F(TEXT("railshot.stress.dist"), 2600.0f);
		Out.Fov = 40.0;
		Out.Blur = 0.0;
		return true;
	}
	if (ShotName == TEXT("stressnear"))
	{
		Out.Look = FVector2D(256.0, 256.0);
		Out.Bearing = 15.0;
		Out.Pitch = 38.0;
		Out.Dist = 420.0;
		Out.Fov = 30.0;
		Out.Blur = 0.2;
		return true;
	}
	return false;
}
