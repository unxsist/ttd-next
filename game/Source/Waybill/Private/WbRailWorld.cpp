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
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WbMapData.h"
#include "WbMeshBuild.h"
#include "WbTerrain.h"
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

TSharedPtr<FWbMapData> AWbRailWorld::CreateWorld()
{
	const TCHAR* Cmd = FCommandLine::Get();
	Mode = TEXT("test");
	FParse::Value(Cmd, TEXT("rail="), Mode);
	FParse::Value(Cmd, TEXT("railshot="), ShotName);
	if (Mode == TEXT("off")) { return nullptr; }

	FString Objects, Vehicles;
	const FString ContentDir = Wb::DataDir() / TEXT("content");
	FFileHelper::LoadFileToString(Objects, *(ContentDir / TEXT("objects.wbreg")));
	if (!FFileHelper::LoadFileToString(Vehicles, *(ContentDir / TEXT("vehicles.wbveh"))))
	{
		UE_LOG(LogWb, Error, TEXT("LogWb: rail: no vehicle roster at %s (Tools/Pc/stage-data.ps1 copies it): no railway"), *ContentDir);
		return nullptr;
	}
	Sim = MakeUnique<FWbRailSim>();
	std::string Err;
	if (!Sim->LoadContent(TCHAR_TO_UTF8(*Objects), TCHAR_TO_UTF8(*Vehicles), Err))
	{
		UE_LOG(LogWb, Error, TEXT("LogWb: rail: content: %s"), UTF8_TO_TCHAR(Err.c_str()));
		Sim.Reset();
		return nullptr;
	}
	// The roster's vehicle geometry is replaced by what the art was built to, so that wheels sit under
	// their axle boxes and couplings meet. (Reported: the roster and the sidecars should agree at the source.)
	int32 Patched = 0;
	if (const wb::Content* Pending = Sim->PendingContent())
	{
		for (const wb::VehicleType& Type : Pending->vehicles)
		{
			FWbRailVehiclePatch Patch;
			if (PatchFromSidecar(Type, Patch))
			{
				if (Patch.LengthMm != Type.length_mm)
				{
					UE_LOG(LogWb, Display, TEXT("LogWb: rail: vehicle %s: roster length %d mm, art %d mm; using the art's"), UTF8_TO_TCHAR(Type.id.c_str()), Type.length_mm, Patch.LengthMm);
				}
				Sim->PatchVehicle(Patch);
				++Patched;
			}
		}
	}
	Sim->FinishContent();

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
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: layout '%s': %dx%d tiles, %d trains, %d centre lines, %d junctions, %d structures; %d vehicle types fitted to their sidecars"),
		*Mode, Map.width(), Map.height(), int32(Snap->trains.size()), int32(Geometry.lines.size()), int32(Geometry.junctions.size()), int32(Geometry.structures.size()), Patched);
	if (Mode == TEXT("stress"))
	{
		// The field is drawn centred on the land's own 512 m square, on flat ground.
		WbRail::SetOrigin(FVector(256.0 - Map.width() * 4.0, 256.0 - Map.height() * 4.0, 0.0));
		return MakeFlatLand(2);
	}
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
	// Tunnel mouths. The land the game draws has no cuts yet (interface asked for in docs/spikes/02-track.md),
	// so until it has, the approach to each portal is levelled in whole tiles in this copy of the heights.
	for (const wb::present::StructureRun& Run : Geometry.structures)
	{
		if (Run.layer != wb::kLayerTunnel) { continue; }
		const int32 Dx = Run.axis == wb::kAxisEW ? 1 : 0, Dy = 1 - Dx;
		const auto Level = [&](int32 TileX, int32 TileY)
		{
			if (TileX < 0 || TileY < 0 || TileX >= W || TileY >= H) { return; }
			for (int32 Cy = 0; Cy <= 1; ++Cy) { for (int32 Cx = 0; Cx <= 1; ++Cx) { M.Corner[(TileY + Cy) * (W + 1) + TileX + Cx] = int8(Run.level); } }
			M.Flat[TileY * W + TileX] = 1;
		};
		const int32 InA = FMath::RoundToInt32(FWbLineside::PortalInset(Run.portal_a_m) / 8.0), InB = FMath::RoundToInt32(FWbLineside::PortalInset(Run.portal_b_m) / 8.0);
		// One tile more than the approach: the land must not stand inside the bore behind the portal either.
		// BuildPortalCovers() puts the hill back over it.
		for (int32 k = 0; k <= InA; ++k) { Level(Run.x + Dx * k, Run.y + Dy * k); }
		for (int32 k = 0; k <= InB; ++k) { Level(Run.x + Dx * (Run.tiles - 1 - k), Run.y + Dy * (Run.tiles - 1 - k)); }
	}
	M.Source = FString::Printf(TEXT("rail test layout (wb::Sim, %dx%d)"), W, H);
	return Out;
}

// ---- Building what is drawn -------------------------------------------------------------------

void AWbRailWorld::RebuildFromMap(const wb::Snapshot& Snapshot)
{
	const wb::Map& Map = Snapshot.map->map;
	if (BuiltTrackRevision != 0xFFFFFFFFu) { Sim->BuildGeometry(Map, Geometry); }   // the first time CreateWorld() already did
	BuiltTrackRevision = Snapshot.map->track_revision;
	Track.Build(this, Map, Geometry);
	Lineside.Build(this, Map, Geometry, Track, [](double X, double Y) { return GroundAt(X, Y); });
	BuildPortalCovers();
	const FWbRailTrack::FStats& S = Track.GetStats();
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: track built in %.1f ms: %.0f m, %d plain lines, %d turnouts, %d instances in %d components, %d spline mesh components; lineside %d instances in %d components, %d signals"),
		S.BuildMs, S.Metres, S.Lines, S.Junctions, S.Instances, S.Components, S.SplineComponents, Lineside.GetStats().Instances, Lineside.GetStats().Components, Lineside.GetStats().Signals);
}

// The hill over each tunnel mouth. The game's land is a height field without cuts, so around a portal
// it is levelled (MakeLand) and this patch, drawn with the land's own material, is the ground that
// stands behind the head wall and the wing walls and over the bore. It goes when the land can do it.
void AWbRailWorld::BuildPortalCovers()
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& C : PortalCovers) { if (C.IsValid()) { C->DestroyComponent(); } }
	PortalCovers.Reset();
	AWbTerrain* Terrain = AWbTerrain::Get(this);
	UMaterialInterface* Material = Terrain ? Cast<UMaterialInterface>(Terrain->GetTerrainMaterial()) : nullptr;
	if (!Material) { return; }
	const FVector O = WbRail::Origin();
	for (const wb::present::StructureRun& Run : Geometry.structures)
	{
		if (Run.layer != wb::kLayerTunnel) { continue; }
		const bool bEW = Run.axis == wb::kAxisEW;
		const FVector2D Along = bEW ? FVector2D(1, 0) : FVector2D(0, 1);
		const FVector2D Start = bEW ? FVector2D(Run.x * 8.0, (Run.y + 0.5) * 8.0) : FVector2D((Run.x + 0.5) * 8.0, Run.y * 8.0);
		const double Length = Run.tiles * 8.0;
		for (int32 End = 0; End < 2; ++End)
		{
			const FVector2D Face = End == 0 ? Start + Along * FWbLineside::PortalInset(Run.portal_a_m) : Start + Along * (Length - FWbLineside::PortalInset(Run.portal_b_m));
			const FVector2D In = End == 0 ? Along : -Along;          // into the hill
			const FVector2D Side(-In.Y, In.X);
			// Height of the made ground above the track base, in the portal's own terms: X behind the face, Y to the side.
			const auto Mound = [](double X, double Y) -> double
			{
				const double A = FMath::Abs(Y);
				const double Crown = 8.35, WingEnd = 4.15;
				double M = -100.0;
				if (X < 0.25) { return M; }
				if (A <= 5.6) { M = Crown; }
				else if (A <= 11.3)
				{
					// Behind a wing wall, as high as its coping, which falls away from the head wall.
					const double WallX = (A - 5.6) / 0.95;
					if (X >= WallX + 0.3) { M = Crown - (A - 5.6) * ((Crown - WingEnd) / 5.7); }
				}
				else
				{
					// Past the end of a wing the bank runs out at 1 in 1.5.
					const double Dy = A - 11.3, Dx = FMath::Max(0.0, 6.3 - X);
					M = WingEnd - FMath::Sqrt(Dy * Dy + Dx * Dx) / 1.5;
				}
				return M - 0.5 * FMath::Max(0.0, X - 14.0);
			};
			const double Cell = 0.5;
			const int32 Nx = 60, Ny = 96;   // 30 m into the hill, 24 m to each side
			// The grid is laid out in Unreal's X and Y so that WbMesh's winding rule holds whatever way the tunnel runs.
			const FVector2D CentreMap = Face + In * 15.0;
			const double Half = 30.0;
			const int32 N = FMath::RoundToInt32(2.0 * Half / Cell);
			TArray<FWbMeshVertex> Vertices;
			TArray<uint32> Indices;
			TArray<float> Heights;
			Heights.SetNum((N + 1) * (N + 1));
			const auto MapAt = [&](int32 I, int32 J) { return FVector2D(CentreMap.X - Half + I * Cell, CentreMap.Y + Half - J * Cell); };   // Unreal +Y is map south
			for (int32 J = 0; J <= N; ++J)
			{
				for (int32 I = 0; I <= N; ++I)
				{
					const FVector2D P = MapAt(I, J);
					const FVector2D Rel = P - Face;
					const double X = FVector2D::DotProduct(Rel, In), Y = FVector2D::DotProduct(Rel, Side);
					const double Land = AWbCameraPawn::GroundHeight(P.X + O.X, P.Y + O.Y);
					const double Made = (X < 30.0 && FMath::Abs(Y) < 24.0) ? double(Run.level) + O.Z + Mound(X, Y) : -1000.0;
					Heights[J * (N + 1) + I] = float(FMath::Max(Made, Land - 0.3));
				}
			}
			(void)Nx; (void)Ny;
			Vertices.Reserve((N + 1) * (N + 1));
			for (int32 J = 0; J <= N; ++J)
			{
				for (int32 I = 0; I <= N; ++I)
				{
					const FVector2D P = MapAt(I, J);
					const auto H = [&](int32 A, int32 B) { return Heights[FMath::Clamp(B, 0, N) * (N + 1) + FMath::Clamp(A, 0, N)]; };
					FWbMeshVertex V;
					V.Position = FVector3f(Wb::ToUE(P.X + O.X, P.Y + O.Y, H(I, J)));
					// Slope along Unreal X (map east) and Unreal Y (map south).
					const float Sx = (H(I + 1, J) - H(I - 1, J)) / float(2.0 * Cell), Sy = (H(I, J + 1) - H(I, J - 1)) / float(2.0 * Cell);
					V.Normal = FVector3f(-Sx, -Sy, 1.0f).GetSafeNormal();
					V.UV = FVector2f(float(P.X), float(P.Y));
					Vertices.Add(V);
				}
			}
			for (int32 J = 0; J < N; ++J)
			{
				for (int32 I = 0; I < N; ++I)
				{
					const uint32 A = uint32(J * (N + 1) + I), B = A + 1, C = A + uint32(N + 1), D = C + 1;
					Indices.Append({ A, B, C, B, D, C });
				}
			}
			UStaticMesh* Mesh = WbMesh::Build(this, Vertices, Indices, Material, true);
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
			Comp->SetMobility(EComponentMobility::Static);
			Comp->SetStaticMesh(Mesh);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetupAttachment(GetRootComponent());
			Comp->RegisterComponent();
			PortalCovers.Add(Comp);
		}
	}
}

void AWbRailWorld::BuildRailway()
{
	if (!Sim) { return; }
	const TCHAR* Cmd = FCommandLine::Get();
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
	SimThread.Begin(30.0, [this]() { Sim->Step(1); });
	bBuilt = true;
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: running; warp %.1f s, speed %.2f, shot '%s'"), Warp, Speed, *ShotName);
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
