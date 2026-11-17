#include "WbRailWorld.h"
#include "WbProfile.h"
#include "WbAudioEvents.h"   // sound
#include "Ui/WbUiEvents.h"   // ui (night 3)

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "WbAssets.h"
#include "WbBuild.h"
#include "WbCapture.h"
#include "WbGameMode.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WbLife.h"
#include "WbMapData.h"
#include "WbObjects.h"
#include "WbRailSim.h"
#include "WbSimBridge.h"
#include "WbSky.h"
#include "WbTerrain.h"
#include "Engine/Engine.h"
#include "WbTune.h"
#include "Async/Async.h"

#include "wb/present/object.h"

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
	FString ContentDir = Wb::DataDir() / TEXT("content");
	Sim = MakeUnique<FWbRailSim>();
	std::string Err;
	if (!Sim->LoadContent(&WbReadContentFile, &ContentDir, Err))
	{
		UE_LOG(LogWb, Error, TEXT("LogWb: rail: content in %s (Tools/Pc/stage-data.ps1 copies it): %s: no railway"), *ContentDir, UTF8_TO_TCHAR(Err.c_str()));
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

void AWbRailWorld::FollowTerrain(const std::shared_ptr<const wb::MapSnapshot>& Now, double BudgetMs)
{
	if (!Now || !TerrainSeen) { return; }
	const wb::Map& Map = Now->map;
	const int32 CX = Map.chunks_x(), CY = Map.chunks_y();
	if (Now != TerrainSeen)
	{
		WB_SCOPE(RailTerrainSeen);
		const wb::Map& Was = TerrainSeen->map;
		if (Was.width() != Map.width() || Was.height() != Map.height()) { TerrainSeen.reset(); TerrainDirty.Reset(); return; }   // (a whole build next time)
		for (int32 Y = 0; Y < CY; ++Y) { for (int32 X = 0; X < CX; ++X) { if (!FWbRailSim::ChunkUnchanged(Map, Was, X, Y)) { TerrainDirty.Add(Y * CX + X); } } }
		TerrainSeen = Now;
	}
	if (TerrainDirty.Num() == 0) { return; }
	WB_SCOPE(RailTerrainFollow);
	const double T0 = FPlatformTime::Seconds();
	int32 Done = 0;
	for (auto It = TerrainDirty.CreateIterator(); It; ++It)
	{
		if (Done > 0 && (FPlatformTime::Seconds() - T0) * 1000.0 >= BudgetMs) { break; }
		Sim->RefreshTerrainChunk(Map, *It % CX, *It / CX);
		It.RemoveCurrent();
		++Done;
	}
}

void AWbRailWorld::TellLand(const wb::Map& Map)
{
	AWbTerrain* Terrain = AWbTerrain::Get(this);
	ChangedTiles.Reset();
	if (!Terrain || !BuiltMap) { return; }
	const wb::Map& Old = BuiltMap->map;
	if (Old.width() != Map.width() || Old.height() != Map.height()) { return; }
	TArray<FIntPoint>& Changed = ChangedTiles;
	// perf-cpu: only the map chunks that changed are compared (all 16.7 million tiles of the region were 65-80 ms a change)
	const int32 CX = Map.chunks_x(), CY = Map.chunks_y();
	for (int32 Cy = 0; Cy < CY; ++Cy)
	{
		for (int32 Cx = 0; Cx < CX; ++Cx)
		{
			if (FWbRailSim::ChunkUnchanged(Map, Old, Cx, Cy)) { continue; }
			const int32 X1 = FMath::Min(Map.width(), (Cx + 1) * wb::kMapChunk), Y1 = FMath::Min(Map.height(), (Cy + 1) * wb::kMapChunk);
			for (int32 Y = Cy * wb::kMapChunk; Y < Y1; ++Y)
			{
				for (int32 X = Cx * wb::kMapChunk; X < X1; ++X)
				{
					const wb::Tile& A = Old.tile(X, Y);
					const wb::Tile& B = Map.tile(X, Y);
					if (A.track != B.track || A.formation != B.formation || A.formation_level != B.formation_level || A.bridge != B.bridge || A.bridge_level != B.bridge_level
						|| A.tunnel != B.tunnel || A.tunnel_level != B.tunnel_level || A.station != B.station || A.depot != B.depot || ((A.flags ^ B.flags) & wb::kTileBlocked) != 0)
					{
						Changed.Add(FIntPoint(X, Y));
					}
				}
			}
		}
	}
	if (Changed.Num() == 0) { return; }
	Terrain->OnTilesChanged(Changed, [&](FWbMapData& M)
	{
		if (M.W != Map.width() || M.H != Map.height()) { return; }
		for (const FIntPoint& T : Changed)
		{
			// As FWbSimBridge::MakeMapData marks built ground, and what stands on a formation.
			const wb::Tile& Tile = Map.tile(T.X, T.Y);
			const bool bBuilt = Tile.track != 0 || (Tile.flags & wb::kTileBlocked) != 0 || Tile.station != 0 || Tile.depot != 0 || Tile.formation != wb::kFormNone
				|| Tile.ground == uint8(wb::Ground::RoadCobble) || Tile.ground == uint8(wb::Ground::Paving) || Tile.ground == uint8(wb::Ground::Gravel);
			M.Flat[M.TileIndex(T.X, T.Y)] = bBuilt ? 1 : 0;
			if (M.Formation.Num() == M.W * M.H)
			{
				M.Formation[M.TileIndex(T.X, T.Y)] = Tile.formation;
				M.FormationLevel[M.TileIndex(T.X, T.Y)] = Tile.formation_level;
			}
		}
	});
}

void AWbRailWorld::ClearTheWay()
{
	AWbObjects* Objects = AWbObjects::Get(this);
	if (!Objects || ChangedTiles.Num() == 0) { return; }
	// The pieces of centre line on the changed tiles (on the ground: nothing is cleared under a bridge).
	TSet<FIntPoint> Tiles(ChangedTiles);
	struct FSeg { FVector2D A, B; };
	TArray<FSeg> Segs;
	FBox2D Area(ForceInit);
	for (const wb::present::CentreLine& Line : Geometry.lines)
	{
		for (size_t i = 0; i + 1 < Line.samples.size(); ++i)
		{
			const wb::present::RailSample& S0 = Line.samples[i];
			const wb::present::RailSample& S1 = Line.samples[i + 1];
			if (S0.layer != wb::kLayerSurface || S1.layer != wb::kLayerSurface) { continue; }
			const FVector2D A(S0.pos.x, S0.pos.y), B(S1.pos.x, S1.pos.y);
			const FVector2D Mid = (A + B) * 0.5;
			if (!Tiles.Contains(FIntPoint(FMath::FloorToInt32(Mid.X / 8.0), FMath::FloorToInt32(Mid.Y / 8.0)))) { continue; }
			Segs.Add({ A, B });
			Area += A;
			Area += B;
		}
	}
	if (Segs.Num() == 0) { return; }
	Area = Area.ExpandBy(8.0);
	// perf-cpu: the segments by 16 m cell (each in every cell its box, widened by 8 m, touches), so an object is tested
	// against the track near it only. A saved game clears the way along all its track at load: on the 32 km region that
	// was ~700,000 objects against every segment of every line, and the load hung for minutes.
	constexpr double GridM = 16.0;
	TMap<FIntPoint, TArray<int32>> SegGrid;
	for (int32 k = 0; k < Segs.Num(); ++k)
	{
		const FVector2D Lo(FMath::Min(Segs[k].A.X, Segs[k].B.X) - 8.0, FMath::Min(Segs[k].A.Y, Segs[k].B.Y) - 8.0);
		const FVector2D Hi(FMath::Max(Segs[k].A.X, Segs[k].B.X) + 8.0, FMath::Max(Segs[k].A.Y, Segs[k].B.Y) + 8.0);
		for (int32 GY = FMath::FloorToInt32(Lo.Y / GridM); GY <= FMath::FloorToInt32(Hi.Y / GridM); ++GY)
		{
			for (int32 GX = FMath::FloorToInt32(Lo.X / GridM); GX <= FMath::FloorToInt32(Hi.X / GridM); ++GX) { SegGrid.FindOrAdd(FIntPoint(GX, GY)).Add(k); }
		}
	}
	const auto PointToSeg = [](const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.SizeSquared();
		const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, A + AB * T);
	};
	const int32 Hidden = Objects->HideWhere(Area, [&](FName Asset, const FVector2D& Pos, float Bearing)
	{
		const TArray<int32>* Near = SegGrid.Find(FIntPoint(FMath::FloorToInt32(Pos.X / GridM), FMath::FloorToInt32(Pos.Y / GridM)));
		if (!Near) { return false; }
		const FString Id = Asset.ToString();
		const bool bLong = Id.StartsWith(TEXT("hedge_")) || Id.Contains(TEXT("fence")) || Id.Contains(TEXT("wall")) || Id.Contains(TEXT("gate"));
		const bool bPoint = Id.StartsWith(TEXT("tree_")) || Id.StartsWith(TEXT("bush_")) || Id.StartsWith(TEXT("reeds_")) || Id.StartsWith(TEXT("rock_")) || Id.Contains(TEXT("_wood")) || Id.StartsWith(TEXT("shrub"));
		if (!bLong && !bPoint) { return false; }
		// A hedge, fence or wall piece is eight metres long, across the way its front faces: it goes when any of it
		// comes within the track's width. A bush or a stone goes when it stands that near; a tree when its trunk
		// stands within 6 m, so its crown does not close over the line (a railway through a wood is cut a way wide).
		const double Rad = FMath::DegreesToRadians(double(Bearing) + 90.0);
		const FVector2D Along(FMath::Sin(Rad), FMath::Cos(Rad));
		const double Reach = Id.StartsWith(TEXT("tree_")) ? 6.0 : 2.9;
		for (const int32 k : *Near)
		{
			const FSeg& S = Segs[k];
			if (!bLong) { if (PointToSeg(Pos, S.A, S.B) < Reach) { return true; } continue; }
			for (double T = -4.0; T <= 4.01; T += 1.0) { if (PointToSeg(Pos + Along * T, S.A, S.B) < 2.3) { return true; } }
		}
		return false;
	});
	if (Hidden > 0) { UE_LOG(LogWb, Display, TEXT("LogWb: rail: the way cleared: %d trees, bushes and hedge pieces that stood in the new track"), Hidden); }
}

void AWbRailWorld::RebuildFromMap(const wb::Snapshot& Snapshot)
{
	// Called once when the railway is built and again whenever the track changes while the game runs. Everything
	// is worked out anew from the snapshot (cheap), but only what differs reaches the renderer: the land is told
	// which tiles changed, and the track and the lineside are held in chunks that are written only when their
	// instances differ (FWbInstanceChunks).
	WB_SCOPE(RailRebuild);
	const double T0 = FPlatformTime::Seconds();
	const wb::Map& Map = Snapshot.map->map;
	// perf-cpu: each stage's time on the first build (a big network's took minutes on the region; which one?)
	double StageT = T0;
	const auto Stage = [this, &StageT](const TCHAR* Name)
	{
		const double Now = FPlatformTime::Seconds();
		if (!BuiltMap || Now - StageT > 0.05) { UE_LOG(LogWb, Display, TEXT("LogWb: rail: rebuild stage %s %.0f ms"), Name, (Now - StageT) * 1000.0); }
		StageT = Now;
	};
	{ WB_SCOPE(RailTellLand); TellLand(Map); }
	Stage(TEXT("tell land"));
	const double T1 = FPlatformTime::Seconds();
	{ WB_SCOPE(RailTiles); Lineside.RefreshTiles(Map, BuiltMap ? &BuiltMap->map : nullptr); }   // perf-cpu: the rail tiles, for the geometry, the track and the lineside
	if (PreGeometry) { Geometry = MoveTemp(*PreGeometry); bHaveGeometry = true; }   // perf-cpu: built on a worker (GeoJob)
	else if (!bHaveGeometry || BuiltTrackRevision != 0xFFFFFFFFu)
	{
		// perf-cpu: the ground has followed the map (FollowTerrain): only the chunks still waiting, then none to update;
		// the track's geometry from the rail tiles only (the whole map's 16.7 million tiles were 0.22 s)
		std::vector<wb::u32> RailTiles;
		RailTiles.reserve(size_t(Lineside.GetRailTiles().Num()));
		for (const FIntPoint& T : Lineside.GetRailTiles()) { RailTiles.push_back(Map.tile_index(T.X, T.Y)); }
		if (BuiltMap && TerrainSeen) { FollowTerrain(Snapshot.map, 1e9); Sim->BuildGeometry(Map, Geometry, &Map, &RailTiles); }
		else { Sim->BuildGeometry(Map, Geometry, BuiltMap ? &BuiltMap->map : nullptr); TerrainSeen = Snapshot.map; TerrainDirty.Reset(); }
		bHaveGeometry = true;
	}   // the first time CreateWorld() may already have
	BuiltTrackRevision = Snapshot.map->track_revision;
	if (Bridge) { Bridge->SetTrack(Geometry, Snapshot.map->track_revision); }   // perf-cpu: the terrain's places and fields read this, not a second build
	if (!BuiltMap && Bridge && Bridge->IsFromSave())
	{
		// A saved game: the trees and hedges that were cleared when its track was laid are cleared again
		// (the simulation never knew of them). A map's own track is left alone: its maker saw to it.
		for (wb::u32 i = 0; i < Map.tile_count(); ++i) { if (Map.tile_at(i).track != 0) { ChangedTiles.Add(FIntPoint(Map.tile_x(i), Map.tile_y(i))); } }
	}
	Stage(TEXT("geometry"));
	{ WB_SCOPE(RailClearWay); ClearTheWay(); }
	Stage(TEXT("clear the way"));
	if (bTraffic) { const wb::Map& Rails = Map; Traffic.OnTrackChanged([&Rails](int32 X, int32 Y) { return Rails.tile(X, Y).track != 0; }); }   // rail (the decades)
	const double T2 = FPlatformTime::Seconds();
	Track.SetYear(Snapshot.year);   // rail (the decades): the guideway kit of the years
	TrackKitSwift = FWbRailTrack::IsSwiftYear(Snapshot.year);
	{ WB_SCOPE(RailTrackBuild); Track.Build(this, Map, Geometry, &Lineside.GetRailTiles()); }
	Stage(TEXT("track"));
	{ WB_SCOPE(RailWires); Wires.Build(this, Map, Geometry); }   // rail (the decades)
	Stage(TEXT("wires"));
	const double T3 = FPlatformTime::Seconds();
	const wb::Content& Content = Sim->Content();
	const FWbSite Site = FWbSite::Of(AWbTerrain::Get(this), WbRail::Origin());
	// What the map places itself: gathered when the land's objects change, not at every piece of track.
	if (PlacedLandRevision != Snapshot.map->land_revision)
	{
		PlacedLandRevision = Snapshot.map->land_revision;
		PlacedTypes.Reset();
		PlacedThings.Reset();
		const WbSite::FTiles Tiles = WbSite::TilesOf(Map);
		TArray<int8> Kind;   // per object type: 0 not looked at yet, 1 of no interest, 2 a railway prop, 3 a building or structure
		Kind.SetNumZeroed(int32(Content.objects.size()));
		TArray<FName> TypeId;
		TypeId.SetNum(Kind.Num());
		for (wb::u32 i = 0; i < Map.objects.slot_count(); ++i)
		{
			if (!Map.objects.alive_at(i)) { continue; }
			const wb::MapObject& Object = Map.objects.at(i);
			if (Object.type >= Content.objects.size()) { continue; }
			const wb::ObjectType& Type = Content.objects[Object.type];
			if (Kind[Object.type] == 0)
			{
				// What the map already places as objects (Hollowbrook brings its own poles, levers and signals) is not placed twice.
				PlacedTypes.Add(FName(UTF8_TO_TCHAR(Type.id.c_str())));
				const FString Id = UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str());
				TypeId[Object.type] = FName(*Id);
				Kind[Object.type] = Id.StartsWith(TEXT("prop_rail_")) ? 2 : (Type.category == wb::ObjCategory::Building || Type.category == wb::ObjCategory::Structure) ? 3 : 1;
			}
			if (Kind[Object.type] < 2) { continue; }
			const bool bRailProp = Kind[Object.type] == 2;
			const FName IdName = TypeId[Object.type];
			const FString Id = IdName.ToString();
			// As the object renderer places it: counter-clockwise from the front facing south.
			const double Bearing = 180.0 - wb::present::object_yaw_deg(Object, Type);
			const FVector2D Pos(Object.x_mm / 1000.0, Object.y_mm / 1000.0);
			double Z = 0.0;
			if (!WbSite::SeatHeight(IdName, Pos, Bearing, Type.fp_w, Type.fp_h, Tiles, Z)) { Z = Site.GroundAt(Pos.X, Pos.Y); }
			const FVector Front(FMath::Sin(FMath::DegreesToRadians(Bearing)), FMath::Cos(FMath::DegreesToRadians(Bearing)), 0.0);
			PlacedThings.Add({ IdName, FWbRailFrame::Facing(FVector(Pos.X, Pos.Y, Z), Front, FVector::UpVector), bRailProp && !Id.Contains(TEXT("fence")) && !Id.Contains(TEXT("crossing_deck")) });
		}
	}
	Stage(TEXT("placed things"));
	Lineside.bPathSignals = Bridge != nullptr && Sim->Signalling() != 0;   // new games: the simulation's own signals are drawn
	{ WB_SCOPE(RailLineside); Lineside.Build(this, Map, Geometry, Track, PlacedTypes, Site, &Map); }   // (its tiles were refreshed before the track)
	Stage(TEXT("lineside"));
	const double T4 = FPlatformTime::Seconds();

	// The site-fit check (WbRailSite.h): what the lineside laid is in it already; add what the map places
	// by or over the railway (its buildings, structures and railway props), then test the lot. It runs
	// again whenever the track changes, so a line the player builds is checked like the map's own.
	FWbSiteFit& Fit = Lineside.GetFit();
	for (const FPlacedThing& Thing : PlacedThings) { Fit.Add(Thing.Id, Thing.Frame, 0, Thing.bStands, true); }
	// perf-cpu: the check only logs (nothing reads its count); on the busy region it took 0.45 s at every change of the
	// track: it runs on the railway's first build, and at changes only with rail.site_fit_changes 1
	if (!BuiltMap || FWbTune::Get().F(TEXT("rail.site_fit_changes"), 0.0f) > 0.5f) { WB_SCOPE(RailSiteFit); SiteProblems = Fit.Run(Map, Site); }
	Stage(TEXT("site fit"));
	const double T5 = FPlatformTime::Seconds();
	if (!bSceneryBuilt)
	{
		bSceneryBuilt = true;
		TArray<FWbWeirWater::FPlaced> WeirPieces;
		for (const FPlacedThing& Thing : PlacedThings) { if (Thing.Id.ToString().StartsWith(TEXT("weir_"))) { WeirPieces.Add({ Thing.Id, Thing.Frame }); } }
		Weir.Build(this, WeirPieces);
		PaveRoadBridges();
	}

	Stage(TEXT("scenery"));
	BuildBoreDarkness();
	Stage(TEXT("bores"));

	// Smoke from the chimneys of the map's buildings (anchors named chimney_*): about one hearth in three is lit.
	if (!bChimneysLit && FWbTune::Get().F(TEXT("steam.chimneys"), 1.0f) > 0.5f)
	{
		bChimneysLit = true;
		int32 Lit = 0;
		for (wb::u32 i = 0; i < Map.objects.slot_count() && Lit < 40; ++i)
		{
			if (!Map.objects.alive_at(i)) { continue; }
			const wb::MapObject& Object = Map.objects.at(i);
			if (Object.type >= Content.objects.size() || Content.objects[Object.type].category != wb::ObjCategory::Building) { continue; }
			const wb::ObjectType& Type = Content.objects[Object.type];
			const FWbRailAssetDef& Def = WbRail::Asset(FName(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str())));
			if (!Def.bValid) { continue; }
			// Quarter turns counter-clockwise; at 0 the front faces south.
			const double Turn = (Object.rot & 3) * UE_DOUBLE_HALF_PI;
			const FVector Front(FMath::Sin(Turn), -FMath::Cos(Turn), 0.0);
			const FVector Origin(Object.x_mm / 1000.0, Object.y_mm / 1000.0, GroundAt(Object.x_mm / 1000.0, Object.y_mm / 1000.0));
			const FWbRailFrame Frame = FWbRailFrame::Facing(Origin, Front, FVector::UpVector);
			int32 Index = 0;
			for (const TPair<FName, FVector>& Anchor : Def.Anchors)
			{
				if (!Anchor.Key.ToString().StartsWith(TEXT("chimney"))) { continue; }
				if (((Object.variant >> (Index++ * 3)) % 3) == 0)
				{
					Steam.AddChimney(Frame.Point(Anchor.Value) + FVector(0, 0, 0.1), 0.7f + 0.1f * float(Object.variant % 4));
					++Lit;
				}
			}
		}
		// >>> rail (industries): the works smoke all the time and hard: their stacks (chimney_*) thick coal smoke that
		// climbs high, their steam vents (steam_*) white. The colliery's winding engine (its steam_a) puffs only while it
		// winds, with the sheaves (AWbObjects); a power station's cooling tower (its other vents) plumes without pause.
		int32 Works = 0;
		WindingVents.Reset();
		for (const wb::IndustryView& I : Snapshot.map->industries)
		{
			if (I.type >= Content.industries.size()) { continue; }
			const wb::IndustryType& Type = Content.industries[I.type];
			const FName Asset(UTF8_TO_TCHAR(Type.asset.empty() ? ("industry_" + Type.id).c_str() : Type.asset.c_str()));
			const FWbRailAssetDef& Def = WbRail::Asset(Asset);
			if (!Def.bValid) { continue; }
			// As the object renderer stands it: at the footprint's middle on the yard, its front to the south.
			const FVector Origin((I.x + Type.fp_w * 0.5) * 8.0, (I.y + Type.fp_h * 0.5) * 8.0, double(I.level));
			const FWbRailFrame Frame = FWbRailFrame::Facing(Origin, FVector(0.0, -1.0, 0.0), FVector::UpVector);
			const bool bColliery = Type.id == "colliery", bPower = Type.id == "power_station";
			for (const TPair<FName, FVector>& Anchor : Def.Anchors)
			{
				const FString Name = Anchor.Key.ToString();
				const FVector At = Frame.Point(Anchor.Value) + FVector(0, 0, 0.1);
				if (Name.StartsWith(TEXT("chimney"))) { Steam.AddChimney(At, 1.0f, 1); ++Works; }
				else if (Name.StartsWith(TEXT("steam")))
				{
					if (bColliery && Name == TEXT("steam_a")) { WindingVents.Add({ Steam.AddChimney(At, 0.0f, 2), FVector2D(Origin.X, Origin.Y) + FVector2D(WbRail::Origin()) }); }
					else { Steam.AddChimney(At, bPower && Name != TEXT("steam_a") ? 1.6f : 0.45f, 2); }
					++Works;
				}
			}
		}
		// <<< rail
		UE_LOG(LogWb, Display, TEXT("LogWb: rail: %d chimneys smoking, %d on industries"), Lit, Works);
	}
	Stage(TEXT("chimneys"));
	const FWbRailTrack::FStats& S = Track.GetStats();
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: track built in %.1f ms: %.0f m, %d plain lines, %d turnouts, %d instances in %d components, %d spline mesh components; lineside %d instances in %d components, %d signals"),
		S.BuildMs, S.Metres, S.Lines, S.Junctions, S.Instances, S.Components, S.SplineComponents, Lineside.GetStats().Instances, Lineside.GetStats().Components, Lineside.GetStats().Signals);
	if (BuiltMap)
	{
		if (AWbLife* Life = AWbLife::Get(this)) { Life->OnRailwayChanged(); }   // platforms a player built get their people
		// What a change to the track cost this frame, by part (the terrain and the cover follow over the next frames).
		const double T6 = FPlatformTime::Seconds();
		UE_LOG(LogWb, Display, TEXT("LogWb: rail: track changed: %.1f ms (land %.2f, geometry %.2f, track %.2f with %d components written, lineside %.2f, site check %.2f, rest %.2f)"),
			(T6 - T0) * 1000.0, (T1 - T0) * 1000.0, (T2 - T1) * 1000.0, (T3 - T2) * 1000.0, S.Changed, (T4 - T3) * 1000.0, (T5 - T4) * 1000.0, (T6 - T5) * 1000.0);
	}
	BuiltMap = Snapshot.map;
}

// A road bridge's carriageway (its slot m_road) is "a plain strip: give it the lane's material". The lane is drawn
// by the land's own material from the ground's kind and the lane's centre line, and WbSite::AddPads runs both on
// across the bridge: the same material on the slot draws the same cobbles, ruts and dirt, joined to the lane's.
void AWbRailWorld::PaveRoadBridges()
{
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	AWbObjects* Objects = AWbObjects::Get(this);
	UMaterialInterface* Land = Terrain ? Terrain->GetTerrainMaterial() : nullptr;
	if (!Objects || !Land || WbSite::Before()) { return; }
	TArray<UInstancedStaticMeshComponent*> Components;
	Objects->GetComponents<UInstancedStaticMeshComponent>(Components);
	int32 Paved = 0;
	for (UInstancedStaticMeshComponent* C : Components)
	{
		UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
		if (!Mesh || !Mesh->GetName().Contains(TEXT("bridge_road_"))) { continue; }
		const int32 Slot = Mesh->GetMaterialIndex(TEXT("m_road"));
		if (Slot == INDEX_NONE) { continue; }
		C->SetMaterial(Slot, Land);
		++Paved;
	}
	if (Paved > 0) { UE_LOG(LogWb, Display, TEXT("LogWb: sitefit: %d road bridge(s) paved with the lane's own ground"), Paved); }
}

// The dark of each tunnel. The land is a height field: it is cut open up to the portal, but behind the
// face it still stands where the bore is, and showed through the arch as a pale rock wall. Until the
// land can be holed, a black panel just inside each mouth is what the eye meets (and what a train
// runs into and out of).
void AWbRailWorld::BuildBoreDarkness()
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& C : BorePanels) { if (C.IsValid()) { C->DestroyComponent(); } }
	BorePanels.Reset();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/Rail/M_WbRailGlass.M_WbRailGlass"));
	if (!Cube || !Base) { return; }
	UMaterialInstanceDynamic* Dark = UMaterialInstanceDynamic::Create(Base, this);
	Dark->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.004f, 0.004f, 0.005f));
	Dark->SetScalarParameterValue(TEXT("Darkness"), 1.0f);
	Dark->SetScalarParameterValue(TEXT("GlassRoughness"), 1.0f);
	Dark->SetScalarParameterValue(TEXT("GlassSpecular"), 0.0f);
	for (const wb::present::StructureRun& Run : Geometry.structures)
	{
		if (Run.layer != wb::kLayerTunnel) { continue; }
		const bool bEW = Run.axis == wb::kAxisEW;
		const FVector Along = bEW ? FVector(1, 0, 0) : FVector(0, 1, 0);
		const FVector Start = bEW ? FVector(Run.x * 8.0, (Run.y + 0.5) * 8.0, Run.level) : FVector((Run.x + 0.5) * 8.0, Run.y * 8.0, Run.level);
		const double Length = Run.tiles * 8.0;
		for (int32 End = 0; End < 2; ++End)
		{
			const FVector In = End == 0 ? Along : -Along;
			const FVector Face = End == 0 ? Start + Along * FWbLineside::PortalInset(Run.portal_a_m) : Start + Along * (Length - FWbLineside::PortalInset(Run.portal_b_m));
			// 0.9 m inside the arch, 6 m wide and 6.8 m high: wider than the opening, hidden by the face wall around it.
			const FWbRailFrame Frame = FWbRailFrame::Along(Face + In * 0.9 + FVector(0, 0, 3.3), In, FVector::UpVector);
			FTransform Xf = Frame.ToUE();
			Xf.SetScale3D(FVector(6.0, 0.25, 6.8));   // the engine's cube is 1 m
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetMobility(EComponentMobility::Static);
			C->SetStaticMesh(Cube);
			C->SetMaterial(0, Dark);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetWorldTransform(Xf);
			C->SetupAttachment(GetRootComponent());
			C->RegisterComponent();
			BorePanels.Add(C);
		}
	}
}

bool AWbRailWorld::BuildRailway(FWbSimBridge* GameSim)
{
	const TCHAR* Cmd = FCommandLine::Get();
	if (!Sim && Mode == TEXT("map") && GameSim && GameSim->IsLoaded())
	{
		// The game's own map: read from the one simulation, the bridge's. Its thread steps the world.
		Sim = MakeUnique<FWbRailSim>();
		GameSim->AttachRail(*Sim);
		if (!Sim->IsAttached())
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: rail: the game's simulation could not be read: no railway"));
			Sim.Reset();
		}
		else
		{
			Bridge = GameSim;
		}
	}
	if (!Sim) { return false; }
	if (Bridge)
	{
		// What a player may lay or buy at any moment is loaded now: the first piece of track, the first
		// platform and the first train must not wait for their meshes to come off the disk.
		const double T0 = FPlatformTime::Seconds();
		int32 Loaded = 0;
		for (const TPair<FName, FWbAssetInfo>& Pair : FWbAssets::Get().All())
		{
			const FString Id = Pair.Key.ToString();
			if (Pair.Value.Category == TEXT("rolling") || Id.StartsWith(TEXT("track_")) || Id.StartsWith(TEXT("bridge_")) || Id.StartsWith(TEXT("platform_")) || Id.StartsWith(TEXT("tunnel_"))
				|| Id.StartsWith(TEXT("prop_rail_")) || Id.StartsWith(TEXT("signal")) || Id == TEXT("goods_shed_a"))
			{
				Loaded += WbRail::FindMesh(Pair.Key) ? 1 : 0;
			}
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: rail: %d meshes of the railway loaded ahead in %.0f ms"), Loaded, (FPlatformTime::Seconds() - T0) * 1000.0);
	}
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	if (Bridge && Snap && Snap->map)
	{
		// The camera pans over this map and starts at its largest town (Hollowbrook has none: its own start stays).
		AWbCameraPawn::MapSizeM = FMath::Max(Snap->map->map.width(), Snap->map->map.height()) * 8.0;
		AWbCameraPawn::bHaveStartLook = false;
		wb::u32 Most = 0;
		for (const wb::TownStatus& Town : Snap->towns)
		{
			if (Town.population >= Most) { Most = Town.population; AWbCameraPawn::StartLook = FVector2D(Town.cx * 8.0 + 4.0, Town.cy * 8.0 + 4.0); AWbCameraPawn::bHaveStartLook = true; }
		}
	}
	RebuildFromMap(*Snap);
	Trains.Init(this, Sim.Get());
	Steam.Init(this);
	// >>> rail (the decades): renewal sites (driven by -renewalscript until the core has building stages)
	Renewal.Init(this);
	{
		FString RenewalScript;
		if (FParse::Value(Cmd, TEXT("renewalscript="), RenewalScript)) { Renewal.LoadScript(RenewalScript); }
	}
	// the towns' traffic on the map's roads (a game's map only; -notraffic or traffic.on 0: none)
	bTraffic = Bridge && !FParse::Param(Cmd, TEXT("notraffic")) && FWbTune::Get().F(TEXT("traffic.on"), 1.0f) > 0.5f;
	if (bTraffic)
	{
		if (const AWbTerrain* Land = AWbTerrain::Get(this); Land && Snap && Snap->map)
		{
			const wb::Map& Rails = Snap->map->map;
			Traffic.Init(this);
			const double Tt = FPlatformTime::Seconds();
			{ WB_SCOPE(TrafficRebuild); Traffic.Rebuild(Rails, Land->GetLand().GetMap(), [&Rails](int32 X, int32 Y) { return Rails.tile(X, Y).track != 0; }); }
			UE_LOG(LogWb, Display, TEXT("LogWb: rail: traffic rebuilt in %.0f ms"), (FPlatformTime::Seconds() - Tt) * 1000.0);
		}
		else { bTraffic = false; }
	}
	// <<< rail
	// >>> modes (engine C, night 3): ships, aircraft (WbModes.h); -modesdemo adds made-up ones to judge the look
	bModes = Bridge != nullptr && FWbTune::Get().F(TEXT("modes.on"), 1.0f) > 0.5f;
	if (bModes) { Modes.Init(this, FParse::Param(Cmd, TEXT("modesdemo")), &Steam); }
	// <<< modes

	// Where the clock starts: a shot knows which moment it wants (on the test layout, on Hollowbrook); -railwarp overrides.
	const bool bOwnLayout = Mode == TEXT("test");
	double Warp = 0.0;
	if (ShotName == TEXT("pullaway")) { Warp = bOwnLayout ? 9.0 : 20.5; }
	else if (ShotName == TEXT("junction")) { Warp = bOwnLayout ? 24.0 : 30.0; }
	else if (ShotName == TEXT("curve")) { Warp = bOwnLayout ? 36.0 : 107.0; }
	else if (ShotName == TEXT("pass")) { Warp = bOwnLayout ? 50.0 : 95.0; }
	else if (ShotName == TEXT("viaduct")) { Warp = bOwnLayout ? 99.0 : 43.5; }
	else if (ShotName == TEXT("tunnel")) { Warp = bOwnLayout ? 66.0 : 62.0; }
	FParse::Value(Cmd, TEXT("railwarp="), Warp);
	FParse::Value(Cmd, TEXT("railspeed="), Speed);
	// The close shots stand a tripod on the ballast: the camera may come nearer the ground than a player's.
	if (!ShotName.IsEmpty() && ShotName != TEXT("curve") && !FWbTune::Get().Has(TEXT("cam.clearance"))) { FWbTune::Get().Set(TEXT("cam.clearance"), TEXT("0.35")); }
	WarpTicks = FMath::Max<int64>(0, FMath::RoundToInt64(Warp * 30.0));
	if (WarpTicks > 0) { Sim->Step(int(WarpTicks)); }   // nobody's clock runs yet (the bridge starts after this)
	std::vector<wb::Event> Events;
	Sim->DrainEvents(Events);
	if (const std::shared_ptr<const wb::Snapshot> Now = Sim->Snapshot()) { TickAtStart = Now->tick; }

	FString RunMode;
	FParse::Value(Cmd, TEXT("wbmode="), RunMode);
	bWaitForSim = FApp::UseFixedTimeStep();
	// A capture's clock starts with its first recorded frame, not while shaders and textures are still arriving.
	// (So does a recording of a build script: what the script does must happen in the film, not before it.)
	bHoldForCapture = RunMode == TEXT("capture") && (!ShotName.IsEmpty() || FCString::Strifind(Cmd, TEXT("-buildscript=")) != nullptr || FCString::Strifind(Cmd, TEXT("-railscript=")) != nullptr
		|| FCString::Strifind(Cmd, TEXT("-wbuiscript=")) != nullptr);
	if (Bridge)
	{
		// The game mode starts the bridge and moves its clock; -speed= is read there, -railspeed= here.
		if (FParse::Value(Cmd, TEXT("railspeed="), Speed)) { Bridge->SetSpeed(Speed); }
		Bridge->SetHold(bHoldForCapture);
		if (AGameModeBase* GameMode = GetWorld()->GetAuthGameMode()) { AddTickPrerequisiteActor(GameMode); }
	}
	else
	{
		SimThread.Start(30.0, [this](uint64) { Sim->Step(1); });
	}
	bBuilt = true;
	// The build tools (WbBuild.h): on the game's map only.
	if (Bridge)
	{
		if (AWbBuild* Build = GetWorld()->SpawnActor<AWbBuild>(AWbBuild::StaticClass(), FTransform::Identity)) { Build->Init(this); }
	}
	FString ScriptPath;
	if (FParse::Value(Cmd, TEXT("railscript="), ScriptPath)) { LoadScript(ScriptPath); }
	if (Bridge)   // look: the film's lap clock
	{
		FString MapName = TEXT("hollowbrook");
		FParse::Value(Cmd, TEXT("map="), MapName);
		ScanLaps(MapName);
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: running (%s); %d trains; warp %.1f s, speed %.2f, shot '%s'"), *Mode, int32(Snap->trains.size()), Warp, Speed, *ShotName);
	return !Snap->trains.empty();
}

// wb.Save <name>: writes the running game to Saved/Games/<name>.wbsave (FWbSimBridge::Save); start the game with
// -load=<name> to go on from there.
static FAutoConsoleCommandWithWorldAndArgs GWbSaveCommand(TEXT("wb.Save"), TEXT("wb.Save <name>: saves the running game (load it with -load=<name>)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		FWbSimBridge* Bridge = AWbGameMode::GetSim(World);
		FString Error;
		if (!Bridge) { UE_LOG(LogWb, Warning, TEXT("LogWb: wb.Save: no simulation is running")); }
		else if (!Bridge->Save(Args.Num() > 0 ? Args[0] : TEXT("quick"), Error)) { UE_LOG(LogWb, Warning, TEXT("LogWb: wb.Save: %s"), *Error); }
	}));

// ---- A script of commands (-railscript) ----------------------------------------------------------

// trains (night 5): wb.Script <command> <args...>: one line of a -railscript, run now (a shot list's events can send a
// train to its depot while it is filmed: "at 1 cmd wb.Script SendToDepot $train29 -1").
void AWbRailWorld::ScriptNow(const FString& Line)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("wb_script_now.txt");
	if (!FFileHelper::SaveStringToFile(FString::Printf(TEXT("%.3f %s\n"), SimSeconds, *Line), *Path)) { return; }
	LoadScript(Path);
}

static FAutoConsoleCommandWithWorldAndArgs GWbScriptCommand(TEXT("wb.Script"), TEXT("wb.Script <command> <args...>: one -railscript line, run now"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (AWbRailWorld* Rail = AWbRailWorld::Get(World); Rail && Args.Num() > 0) { Rail->ScriptNow(FString::Join(Args, TEXT(" "))); }
	}));

void AWbRailWorld::LoadScript(const FString& Path)
{
	TArray<FString> Lines;
	if (!Sim || !FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: rail: script %s not found"), *Path);
		return;
	}
	for (FString Line : Lines)
	{
		int32 Hash = INDEX_NONE;
		if (Line.FindChar(TEXT('#'), Hash)) { Line.LeftInline(Hash); }
		TArray<FString> Tok;
		Line.ParseIntoArrayWS(Tok);
		if (Tok.Num() < 2) { continue; }
		FScriptLine Entry;
		Entry.Seconds = FCString::Atod(*Tok[0]);
		Entry.Text = Line.TrimStartAndEnd();
		if ((Tok[1] == TEXT("LayRun") || Tok[1] == TEXT("LiftRun")) && Tok.Num() >= 7)
		{
			// A straight run of surface track on a level formation, tile (x0, y0) to (x1, y1), for tests:
			//   <seconds> LayRun <x0> <y0> <x1> <y1> <level>
			const int32 X0 = FCString::Atoi(*Tok[2]), Y0 = FCString::Atoi(*Tok[3]), X1 = FCString::Atoi(*Tok[4]), Y1 = FCString::Atoi(*Tok[5]);
			std::vector<wb::TrackItem> Items;
			const int32 Steps = FMath::Max(FMath::Abs(X1 - X0), FMath::Abs(Y1 - Y0));
			for (int32 i = 0; i <= Steps; ++i)
			{
				wb::TrackItem Item;
				Item.x = X0 + (Steps ? (X1 - X0) * i / Steps : 0);
				Item.y = Y0 + (Steps ? (Y1 - Y0) * i / Steps : 0);
				Item.layer = wb::kLayerSurface;
				Item.piece = uint8(X0 == X1 ? wb::kPieceNS : wb::kPieceEW);
				Item.formation = wb::kFormFlat;
				Item.level = int8(FCString::Atoi(*Tok[6]));
				Items.push_back(Item);
			}
			Entry.Command = Tok[1] == TEXT("LayRun") ? Sim->LayTrack(Items) : Sim->LiftTrack(Items);
			Entry.bReady = true;
			Script.Add(MoveTemp(Entry));
			continue;
		}
		if (!Sim->CommandByName(TCHAR_TO_UTF8(*Tok[1]), Entry.Command.type))
		{
			UE_LOG(LogWb, Warning, TEXT("LogWb: rail: script: no command named %s"), *Tok[1]);
			continue;
		}
		for (int32 i = 2; i < Tok.Num(); ++i) { Entry.Tokens.Add(Tok[i]); }   // numbers and names, read when the command runs
		Script.Add(MoveTemp(Entry));
	}
	Script.StableSort([](const FScriptLine& A, const FScriptLine& B) { return A.Seconds < B.Seconds; });
	UE_LOG(LogWb, Display, TEXT("LogWb: rail: script %s: %d commands"), *Path, Script.Num());
}

void AWbRailWorld::RunScript()
{
	while (ScriptNext < Script.Num() && Script[ScriptNext].Seconds <= SimSeconds)
	{
		FScriptLine& Entry = Script[ScriptNext++];
		if (!Entry.bReady)
		{
			// The numbers: plain, or the id of something that exists by now, or a vehicle of the roster by name.
			const std::shared_ptr<const wb::Snapshot> Now = Sim->Snapshot();
			const wb::Content& Content = Sim->Content();
			int32 Arg = 0;
			bool bExt = false;
			for (const FString& Tok : Entry.Tokens)
			{
				if (Tok == TEXT("ext")) { bExt = true; continue; }
				int32 Value = FCString::Atoi(*Tok);
				if (Tok.StartsWith(TEXT("veh:")))
				{
					Value = -1;
					for (int32 v = 0; v < int32(Content.vehicles.size()); ++v) { if (Tok.Mid(4) == UTF8_TO_TCHAR(Content.vehicles[size_t(v)].id.c_str())) { Value = v; } }
				}
				else if (Tok.StartsWith(TEXT("$")) && Now && Now->map)
				{
					const int32 Index = FCString::Atoi(*Tok.Mid(Tok.StartsWith(TEXT("$station")) ? 8 : Tok.StartsWith(TEXT("$depot")) ? 6 : Tok.StartsWith(TEXT("$line")) ? 5 : Tok.StartsWith(TEXT("$train")) ? 6 : 1));
					Value = -1;
					if (Tok.StartsWith(TEXT("$station")) && Index < int32(Now->map->stations.size())) { Value = int32(Now->map->stations[size_t(Index)].id); }
					else if (Tok.StartsWith(TEXT("$depot")) && Index < int32(Now->map->depots.size())) { Value = int32(Now->map->depots[size_t(Index)].id); }
					else if (Tok == TEXT("$line") && !Now->map->lines.empty()) { Value = int32(Now->map->lines.back().id); }
					else if (Tok.StartsWith(TEXT("$line")) && Index < int32(Now->map->lines.size())) { Value = int32(Now->map->lines[size_t(Index)].id); }
					else if (Tok.StartsWith(TEXT("$train")) && Index < int32(Now->trains.size())) { Value = int32(Now->trains[size_t(Index)].id); }
				}
				if (bExt) { Entry.Command.ext.push_back(Value); }
				else if (Arg < 6) { Entry.Command.a[Arg++] = Value; }
			}
			Entry.bReady = true;
		}
		const wb::Plan Plan = Sim->Plan(Entry.Command);
		if (Plan.ok())
		{
			Sim->Submit(Entry.Command);
			UE_LOG(LogWb, Display, TEXT("LogWb: rail: script: %s: %d items, costs %lld"), *Entry.Text, int32(Plan.items.size()), int64(Plan.cost));
		}
		else
		{
			for (const wb::PlanProblem& P : Plan.problems)
			{
				UE_LOG(LogWb, Warning, TEXT("LogWb: rail: script: %s: refused at tile (%d, %d): %s"), *Entry.Text, P.x, P.y, UTF8_TO_TCHAR(Sim->ErrText(P.code)));
			}
		}
	}
}

// ---- Every frame ------------------------------------------------------------------------------

void AWbRailWorld::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(RailWorld);
	if (!bBuilt || !Sim) { return; }
	// >>> rail (the decades): where the memory goes. With the tune debug.memreport_at = <seconds>, the engine's full
	// memory report (Saved/Profiling/MemReports) and the GPU's resources are written once, that long into the run.
	if (!bMemReported)
	{
		const float At = FWbTune::Get().F(TEXT("debug.memreport_at"), 0.0f);
		MemReportClock += DeltaTime;
		if (At > 0.0f && MemReportClock >= At && GEngine)
		{
			bMemReported = true;
			const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
			UE_LOG(LogWb, Display, TEXT("LogWb: memory: %.0f s in: used physical %.0f MB (peak %.0f), used virtual %.0f MB (peak %.0f)"), MemReportClock,
				Mem.UsedPhysical / 1048576.0, Mem.PeakUsedPhysical / 1048576.0, Mem.UsedVirtual / 1048576.0, Mem.PeakUsedVirtual / 1048576.0);
			GEngine->Exec(GetWorld(), TEXT("memreport -full"));
			GEngine->Exec(GetWorld(), TEXT("rhi.DumpResourceMemory 40"));
			GEngine->Exec(GetWorld(), TEXT("r.DumpRenderTargetPoolMemory"));
		}
	}
	// <<< rail
	AWbCameraPawn* Cam = AWbCameraPawn::Get(this);
	if (!bTickOrderSet)
	{
		// The capture's director places the camera first, a rail shot may then replace that pose, and the camera applies it.
		for (TActorIterator<AWbCapture> It(GetWorld()); It; ++It) { AddTickPrerequisiteActor(*It); }
		if (Cam) { Cam->AddTickPrerequisiteActor(this); }
		bTickOrderSet = true;
	}
	if (bHoldForCapture && AWbCapture::IsRecording(this)) { bHoldForCapture = false; }   // this world's recording, not a file an earlier world left
	double Dt = 0.0;
	if (Bridge)
	{
		// The game mode has moved the bridge's clock for this frame already (it ticks before this actor).
		const double Now = Bridge->GetSimSeconds();
		Dt = FMath::Max(Now - SimSeconds, 0.0);
		SimSeconds = Now;
		Bridge->SetHold(bHoldForCapture);
	}
	else
	{
		Dt = bHoldForCapture ? 0.0 : double(DeltaTime) * Speed;
		SimSeconds += Dt;
		SimThread.AdvanceTo(SimSeconds, bWaitForSim);
	}
	ShotSeconds += bHoldForCapture ? 0.0 : double(DeltaTime);

	RunScript();
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	if (!Snap || !Snap->map) { return; }
	const bool bKitChanged = FWbRailTrack::IsSwiftYear(Snap->year) != TrackKitSwift;
	if (GeoJob.IsValid())
	{
		// perf-cpu: a change's geometry from the worker: the rest of the rebuild now (for the snapshot it was built from;
		// a newer change since is the next job's)
		if (GeoJob->bDone.load())
		{
			const TSharedPtr<FGeoJob, ESPMode::ThreadSafe> Job = GeoJob;
			GeoJob.Reset();
			PreGeometry = &Job->Geo;
			{ WB_SCOPE(RebuildTrack); RebuildFromMap(*Job->Snap); }
			PreGeometry = nullptr;
		}
	}
	else if (Snap->map->track_revision != BuiltTrackRevision || bKitChanged)
	{
		if (!BuiltMap || !TerrainSeen || bKitChanged || FWbTune::Get().F(TEXT("rail.geometry_async"), 1.0f) < 0.5f) { WB_SCOPE(RebuildTrack); RebuildFromMap(*Snap); }
		else
		{
			WB_SCOPE(RailGeoJob);
			FollowTerrain(Snap->map, 1e9);   // the ground as it is now: it stays so while the worker reads it
			const wb::Map& Map = Snap->map->map;
			Lineside.RefreshTiles(Map, &BuiltMap->map);
			const TSharedPtr<FGeoJob, ESPMode::ThreadSafe> Job = MakeShared<FGeoJob, ESPMode::ThreadSafe>();
			Job->Snap = Snap;
			Job->Tiles.reserve(size_t(Lineside.GetRailTiles().Num()));
			for (const FIntPoint& T : Lineside.GetRailTiles()) { Job->Tiles.push_back(Map.tile_index(T.X, T.Y)); }
			GeoJob = Job;
			const FWbRailSim* SimPtr = Sim.Get();
			Async(EAsyncExecution::ThreadPool, [Job, SimPtr]() { SimPtr->BuildTrackGeometry(Job->Snap->map->map, Job->Geo, &Job->Tiles); Job->bDone.store(true); });
		}
	}
	else if (BuiltMap) { FollowTerrain(Snap->map, FWbTune::Get().F(TEXT("rail.terrain_follow_ms"), 0.7f)); }   // perf-cpu   // rail (the decades): and when the guideway's kit changes with the year
	// One tick behind the simulation, so there are always two real states to blend between: the snapshot
	// is the world after its tick, and alpha places a train between the tick before (0) and it (1).
	double Alpha = Bridge ? Bridge->AlphaForTick(Snap->tick)
		: FMath::Clamp(SimSeconds * 30.0 - (double(Snap->tick) - double(TickAtStart)), 0.0, 1.0);
	// vehicles-engine (night 4): moving things are drawn from the tick snapshot that holds the frame's moment (two ticks
	// behind the clock; FWbSimBridge::SnapshotForDrawing), never from whatever tick happens to be newest: the newest one
	// was often still being computed, alpha clamped, and trains stalled a frame and jumped (the jitter of v0.5c).
	std::shared_ptr<const wb::Snapshot> Drawn = Snap;
	if (Bridge && FWbTune::Get().F(TEXT("sim.timed_snapshots"), 1.0f) > 0.5f)
	{
		Bridge->SetDisplayDelayTicks(FWbTune::Get().F(TEXT("sim.display_delay_ticks"), 2.0f));
		double TimedAlpha = 1.0;
		if (std::shared_ptr<const wb::Snapshot> Timed = Bridge->SnapshotForDrawing(TimedAlpha); Timed && Timed->map) { Drawn = Timed; Alpha = TimedAlpha; }
	}
	{ WB_SCOPE(RailTrains); Trains.Update(*Drawn, Alpha, Dt); }
	// vehicles-engine (night 4): a wreck smokes (thick, from its front car) until it is cleared
	{
		for (TPair<uint32, int32>& W : WreckSmoke) { Steam.SetChimneyStrength(W.Value, 0.0f); }
		const TArray<FWbRailFrame>& WreckBodies = Trains.GetBodies();
		for (const FWbTrainState& T : Trains.GetTrains())
		{
			if (T.State != 10 || !WreckBodies.IsValidIndex(T.FirstVehicle)) { continue; }
			const FVector At = WreckBodies[T.FirstVehicle].Point(FVector(0.0, 0.0, 2.5));
			int32* Handle = WreckSmoke.Find(T.Id);
			if (!Handle) { Handle = &WreckSmoke.Add(T.Id, Steam.AddChimney(At, 0.0f, 1)); }
			Steam.MoveChimney(*Handle, At);
			Steam.SetChimneyStrength(*Handle, T.WreckLeft > 900 || T.WreckLeft == 0 ? 1.4f : 0.35f + 0.6f * float(T.WreckLeft) / 900.0f);   // burning, then smouldering
		}
	}
	{ WB_SCOPE(Modes); if (bModes) { Modes.ReadSnapshot(*Drawn, Alpha, bTraffic ? &Traffic : nullptr); } }   // modes (engine C): before the traffic draws the fleet
	// rail (chunks): the simulation's building sites (docs/core/api.md 17.5), drawn by the renewal. perf-cpu: read a few
	// times a second (or when one starts or ends): a 32 km region has hundreds, each looked up by name every frame before.
	const double SitesNow = Bridge ? Bridge->GetSimSeconds() : SimSeconds;
	if (Snap->map->content && (int32(Snap->map->sites.size()) != SitesReadCount || SitesNow - SitesReadAt > 0.25 || SitesNow < SitesReadAt))
	{
		WB_SCOPE(RenewalSites);
		SitesReadAt = SitesNow;
		SitesReadCount = int32(Snap->map->sites.size());
		const wb::Content& Content = *Snap->map->content;
		TArray<FWbRenewal::FCoreSite> Sites;
		Sites.Reserve(int32(Snap->map->sites.size()));
		for (const wb::SiteView& S : Snap->map->sites)
		{
			FWbRenewal::FCoreSite C;
			C.Key = (uint64(S.town) << 32) | uint64(S.id);
			C.Centre = FVector2D(S.x_mm * 0.001, S.y_mm * 0.001);
			const int32 WideX = S.x1 - S.x0 + 1, WideY = S.y1 - S.y0 + 1;
			C.TilesX = (S.rot & 1) ? WideY : WideX;   // across its front: the front faces south at 0, east at 1 (quarter turns anticlockwise)
			C.TilesY = (S.rot & 1) ? WideX : WideY;
			if (S.type != wb::kSiteNoType && S.type < Content.objects.size())
			{
				const wb::ObjectType& Type = Content.objects[S.type];
				C.New = FName(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str()));
				const FName Own(UTF8_TO_TCHAR(Type.id.c_str()));
				if (FWbAssets::Get().Resolve(Own)) { C.New = Own; }   // the type's own art over the registry's stand-in
				else if (!FWbAssets::Get().Resolve(C.New))
				{
					const FName Sub = AWbObjects::StandInBuilding(C.New, Type.fp_w, Type.fp_h);   // never a hole
					if (!Sub.IsNone()) { C.New = Sub; }
				}
				wb::MapObject O;
				O.type = S.type;
				O.rot = S.rot;
				C.Bearing = 180.0 - wb::present::object_yaw_deg(O, Type);
			}
			else
			{
				C.Bearing = 180.0 - 90.0 * S.rot;
			}
			const double Span = double(S.stage_to) - double(S.stage_from);
			const double P = Span > 0.0 ? FMath::Clamp((double(Snap->tick) - double(S.stage_from)) / Span, 0.0, 1.0) : 1.0;
			const bool bLeft = S.type == wb::kSiteNoType;   // cleared and left: no footings, no frame
			switch (S.stage)
			{
			case wb::kSiteScaffold: C.T = P * 0.999; break;
			case wb::kSiteDemolish: C.T = 1.0 + P * 0.999; break;
			case wb::kSiteCleared:  C.T = bLeft ? 2.0 + P * 0.999 : 2.0 + P * 1.999; break;
			default:                C.T = 4.0 + P * 2.999; break;   // the frame rising (4, 5), then the building in scaffolding (6)
			}
			int32 Year = 0;
			if (S.era >= 0 && size_t(S.era) < Content.eras.size()) { Year = Content.eras[size_t(S.era)].from_year; }
			C.bLate = Year >= 1945;
			Sites.Add(C);
		}
		Renewal.SetCoreSites(MoveTemp(Sites));
	}
	{ WB_SCOPE(Renewal); Renewal.Update(Bridge ? Bridge->GetSimSeconds() : SimSeconds, AWbTerrain::Get(this)); }   // rail (the decades)
	if (bTraffic)   // rail (the decades): the traffic, and the road kit of the decade (laid again when its surfaces or lamps change)
	{
		const AWbTerrain* Land = AWbTerrain::Get(this);
		{ WB_SCOPE(Traffic); Traffic.Update(*Snap, Trains, Bridge ? Bridge->GetSimSeconds() : SimSeconds, Land); }
		const int32 Year = Traffic.GetStats().Year;
		ApplyEraLook(Year);
		const int32 Band = Year < 1925 ? 0 : Year < 1950 ? 1 : Year < 1955 ? 2 : Year < 1990 ? 3 : Year < 2000 ? 4 : Year < 2030 ? 5 : 6;   // rail (the decades): cycle streets from 1990, shared streets and the 2040 lamp from 2030
		// rail (chunks): the towns build and pave streets as the game runs: the network, the vehicles on it and the kit
		// follow (the kit's components are written again only in the chunks whose modules changed).
		bool bRoads = false;
		TSet<FIntPoint> RoadsChanged;
		if (Snap->map != RoadsSeen)
		{
			bRoads = RoadsSeen && Land && RoadsDiffer(Snap->map->map, RoadsSeen->map, RoadsChanged);
			RoadsSeen = Snap->map;
			if (bRoads)
			{
				const wb::Map& Rails = Snap->map->map;
				// roads-engine: a town's new street costs its own tiles (the net patched in place), a new map everything.
				WB_SCOPE(RoadsChanged);
				if (RoadsChanged.Num() > 0) { Traffic.OnRoadsPatched(Rails, Land->GetLand().GetMap(), RoadsChanged, [&Rails](int32 X, int32 Y) { return Rails.tile(X, Y).track != 0; }); }
				else { Traffic.OnRoadsChanged(Rails, Land->GetLand().GetMap(), [&Rails](int32 X, int32 Y) { return Rails.tile(X, Y).track != 0; }); }
			}
		}
		// roads-engine: whether the road surfaces are drawn as geometry is known before the kit lays (it then lays no modules).
		FWbRoadKit::bModulesOff = FWbTune::Get().F(TEXT("roads.surface"), 1.0f) > 0.5f;
		if ((Band != RoadKitBand || bRoads) && Land)
		{
			// rail (chunks): a street built or paved is laid where it changed; a new era's surfaces and lamps everywhere.
			const bool bLocal = Band == RoadKitBand && bRoads && RoadsChanged.Num() > 0;
			RoadKitBand = Band;
			{ WB_SCOPE(RoadKit); RoadKit.Build(this, Traffic.GetNet(), Year, [Land](double X, double Y) { return Land->HeightAt(X, Y); }, FWbTune::Get().Has(TEXT("decade.year")),
				bLocal ? &RoadsChanged : nullptr); }
			RoadSurface.MarkDirty(bLocal ? &RoadsChanged : nullptr);   // roads-engine
		}
		// roads-engine: the road surfaces as geometry near the camera (the kit then lays only its lamps and trees).
		const bool bSurface = FWbTune::Get().F(TEXT("roads.surface"), 1.0f) > 0.5f;
		if (bSurface != RoadSurface.IsOn())
		{
			const bool bWasLaid = bSurfaceSeen && RoadKitBand != -1;
			RoadSurface.SetOn(bSurface);
			if (!bSurface) { RoadSurface.Reset(); }
			if (bWasLaid) { RoadKitBand = -1; }   // switched while running: the kit laid again with or without its modules
			bSurfaceSeen = true;
		}
		if (bSurface && Land)
		{
			FVector SurfCam = FVector::ZeroVector;
			if (const APlayerController* SurfPC = GetWorld()->GetFirstPlayerController(); SurfPC && SurfPC->PlayerCameraManager) { SurfCam = Wb::ToMap(SurfPC->PlayerCameraManager->GetCameraLocation()); }
			WB_SCOPE(RoadSurface);
			RoadSurface.Update(this, SurfCam, Year, [Land](double X, double Y) { return Land->HeightAt(X, Y); }, Snap->map);
		}
	}

	std::vector<wb::Event> Events;
	Sim->DrainEvents(Events);
	for (const wb::Event& E : Events)
	{
		if (E.type == wb::EventType::TrainWhistle) { Steam.Whistle(E.a); Lineside.OnWhistle(E.a); }
		WbAudio::SimEvent(uint8(E.type), E.a, E.b, E.value);   // sound: the guard and the whistle, money arriving
		WbUiEvents::Push(uint8(E.type), E.a, E.b, E.c, E.d, E.value);   // ui (night 3): money rising at the station
	}
	Lineside.SetClearSignals(Snap->clear_signals);
	{ WB_SCOPE(Lineside); Lineside.Update(Trains, Dt); }
	Weir.Update(this, SimSeconds + WarpTicks / 30.0);   // the game's clock: the water stops when the game is paused
	if (!MapObjects.IsValid()) { MapObjects = AWbObjects::Get(this); }
	if (AWbObjects* Objects = MapObjects.Get())
	{
		Lineside.DriveMapSignals(Objects->GetMovingParts(), Trains);
		// >>> rail (industries): a works that made nothing last month stands (in the first month every one works); the
		// winding engine's exhaust puffs as hard as it winds.
		if (Snap->economy_month != IdleMonth && Snap->industries.size() == Snap->map->industries.size())
		{
			IdleMonth = Snap->economy_month;
			TArray<FVector2D> Idle;
			const wb::Content& Content = Sim->Content();
			for (size_t k = 0; k < Snap->industries.size(); ++k)
			{
				const wb::IndustryView& I = Snap->map->industries[k];
				if (I.type >= Content.industries.size() || Content.industries[I.type].produce.empty()) { continue; }
				wb::u32 Made = 0;
				for (const wb::IndustryStatus::PerCargo& C : Snap->industries[k].cargo) { Made += C.produced_last_month; }
				const wb::IndustryType& Type = Content.industries[I.type];
				if (Made == 0 && Snap->economy_month > 0) { Idle.Add(FVector2D((I.x + Type.fp_w * 0.5) * 8.0, (I.y + Type.fp_h * 0.5) * 8.0) + FVector2D(WbRail::Origin())); }
			}
			Objects->SetIdleAt(Idle);
		}
		for (const FWindingVent& V : WindingVents) { Steam.SetChimneyStrength(V.Handle, 1.8f * Objects->WindingNear(V.At)); }
		// <<< rail
	}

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
	{ WB_SCOPE(Steam); Steam.Update(Trains, bHoldForCapture ? double(DeltaTime) : Dt, CamPos, Rm.GetScaledAxis(EAxis::Y), Rm.GetScaledAxis(EAxis::Z), Sky ? Sky->GetSunDirection() : FVector(0.5, 0.5, 0.7).GetSafeNormal(), Sky ? Sky->GetState().SunLux : 10.0f); }
	if (bModes)   // >>> modes (engine C, night 3)
	{
		const AWbTerrain* Land = AWbTerrain::Get(this);
		{ WB_SCOPE(ModesUpdate); Modes.Update(Land ? &Land->GetLand().GetMap() : nullptr, Land, Bridge ? Bridge->GetSimSeconds() : SimSeconds, Wb::ToMap(CamPos) - WbRail::Origin(), bTraffic ? &Traffic : nullptr); }
	}   // <<< modes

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
	const double TickMs = Bridge ? Bridge->GetAverageTickMs() : SimThread.GetAverageTickMs();
	const double TickWorstMs = Bridge ? Bridge->GetWorstTickMs() : SimThread.GetWorstTickMs();
	SumTick += TickMs;
	WorstTick = FMath::Max(WorstTick, TickWorstMs);
	LogClock += DeltaTime;
	if (LogClock >= 5.0)
	{
		LogClock = 0.0;
		UE_LOG(LogWb, Display, TEXT("LogWb: rail: t=%.1f s  %d trains, %d vehicles, %d instances; pose %.2f ms, push %.2f ms, steam %.2f ms (%d puffs), sim tick %.3f ms (worst %.2f)"),
			SimSeconds + WarpTicks / 30.0, Ts.Trains, Ts.Vehicles, Ts.Instances, Ts.PoseMs, Ts.PushMs, Steam.GetUpdateMs(), Steam.NumPuffs(), TickMs, TickWorstMs);
		if (bTraffic)   // rail (the decades)
		{
			const FWbTraffic::FStats& Tf = Traffic.GetStats();
			UE_LOG(LogWb, Display, TEXT("LogWb: traffic: %d: %d moving (%d waiting), %d parked in %d towns; step %.2f ms, draw %.2f ms"), Tf.Year, Tf.Moving, Tf.Waiting, Tf.Parked, Tf.Towns, Tf.StepMs, Tf.DrawMs);
		}
	}
}

void AWbRailWorld::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GeoJob.IsValid()) { while (!GeoJob->bDone.load()) { FPlatformProcess::Sleep(0.001f); } GeoJob.Reset(); }   // perf-cpu: it reads the simulation's ground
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

bool AWbRailWorld::PickTrain(const FVector& Origin, const FVector& Dir, uint32& OutTrain, int32& OutVehicle, double& OutDist) const
{
	// A vehicle as a ball round the middle of its body: near enough for a cursor, and cheap.
	bool bHit = false;
	OutDist = 1e12;
	for (const FWbTrainState& Train : Trains.GetTrains())
	{
		for (int32 v = 0; v < Train.NumVehicles; ++v)
		{
			if (!Trains.GetBodies().IsValidIndex(Train.FirstVehicle + v)) { continue; }
			const FWbRailFrame& Body = Trains.GetBodies()[Train.FirstVehicle + v];
			const FVector Centre = Body.O + WbRail::Origin() + Body.Z * 1.6;
			const double Along = FVector::DotProduct(Centre - Origin, Dir);
			if (Along <= 0.0 || Along >= OutDist) { continue; }
			if (FVector::DistSquared(Origin + Dir * Along, Centre) > 3.2 * 3.2) { continue; }
			OutDist = Along;
			OutTrain = Train.Id;
			OutVehicle = v;
			bHit = true;
		}
	}
	return bHit;
}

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
	if (Out.Num() > 0) { return Out; }
	// A loaded map names no places: they are read off the track. Bridges, tunnel mouths, turnouts.
	const FVector O = WbRail::Origin();
	for (const wb::present::StructureRun& Run : Geometry.structures)
	{
		const bool bEW = Run.axis == wb::kAxisEW;
		const FVector Along = bEW ? FVector(1, 0, 0) : FVector(0, 1, 0);
		const FVector Start = bEW ? FVector(Run.x * 8.0, (Run.y + 0.5) * 8.0, Run.level + 0.45) : FVector((Run.x + 0.5) * 8.0, Run.y * 8.0, Run.level + 0.45);
		const double Length = Run.tiles * 8.0, Bearing = bEW ? 90.0 : 0.0;
		if (Run.layer == wb::kLayerBridge) { Out.Add({ TEXT("viaduct"), Start + Along * (Length * 0.5) + O, Bearing }); }
		else if (Run.layer == wb::kLayerTunnel)
		{
			Out.Add({ bEW ? FName(TEXT("tunnel_west")) : FName(TEXT("tunnel_south")), Start + Along * FWbLineside::PortalInset(Run.portal_a_m) + O, Bearing });
			Out.Add({ bEW ? FName(TEXT("tunnel_east")) : FName(TEXT("tunnel_north")), Start + Along * (Length - FWbLineside::PortalInset(Run.portal_b_m)) + O, Bearing });
		}
	}
	for (const FWbRailTrack::FTurnout& Turnout : Track.GetTurnouts())
	{
		Out.Add({ TEXT("junction"), Turnout.Toe + FVector(0, 0, 0.45) + O, FMath::RadiansToDegrees(FMath::Atan2(Turnout.Dir.X, Turnout.Dir.Y)) });
	}
	return Out;
}

// ---- The review shots (docs/review/ue-rail) ---------------------------------------------------

bool AWbRailWorld::EvaluateShot(double Time, FWbCamPose& Out)
{
	FWbRailVehicleInfo Loco;
	GetVehicle(GetHeroTrain(), 0, Loco);
	if (!Loco.bValid) { return false; }
	const FVector LocoPos = Loco.Position;
	const FVector LocoFwd = Loco.Forward;
	const bool bOwnLayout = Mode == TEXT("test");
	const FWbTune& T = FWbTune::Get();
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
	// Where the engine stood and faced when the shot began, and its sunny side: shots are set up from these,
	// so the same shot works on any map.
	if (!bShotStarted)
	{
		bShotStarted = true;
		ShotOrigin = LocoPos;
		ShotForward = FVector(LocoFwd.X, LocoFwd.Y, 0.0).GetSafeNormal();
		const AWbSky* Sky = AWbSky::Get(this);
		const FVector SunUE = Sky ? Sky->GetSunDirection() : FVector(-0.9, 0.4, 0.5);
		const FVector SunMap(SunUE.X, -SunUE.Y, 0.0);
		const FVector Right(ShotForward.Y, -ShotForward.X, 0.0);
		ShotSide = FVector::DotProduct(Right, SunMap) >= 0.0 ? Right : -Right;
	}
	const FVector Up(0, 0, 1);
	const double U = FMath::Clamp(Time / 20.0, 0.0, 1.0);
	if (ShotName == TEXT("pullaway"))
	{
		// Low, ahead of the engine and on its sunny side: it starts, comes on and passes close with its rods working.
		// Far off the frame is wide and holds the sky above the chimney, where the exhaust goes; as the engine
		// comes close the lens settles on the driving wheels and the rods.
		const FVector Camera = ShotOrigin + ShotForward * T.F(TEXT("railshot.pullaway.ahead"), 23.0f) + ShotSide * T.F(TEXT("railshot.pullaway.side"), 6.3f) + Up * T.F(TEXT("railshot.pullaway.up"), 0.8f);
		const double Near = 1.0 - FMath::SmoothStep(8.0, 19.0, FVector::Dist(Camera, LocoPos));
		const FVector Subject = LocoPos + LocoFwd * FMath::Lerp(1.6, -1.7, Near) + Up * FMath::Lerp(3.3, 1.0, Near);
		Tripod(Camera, Follow(Subject, 5.0), FMath::Lerp(46.0, 37.0, Near), 0.14);
		return true;
	}
	if (ShotName == TEXT("pass"))
	{
		// Side-on from the sunny side, some way ahead of where the engine is: the whole train runs through the frame.
		const FVector Abreast = ShotOrigin + ShotForward * 78.0;
		const FVector Camera = Abreast + ShotSide * 36.0;
		const double Z = FMath::Max(AWbCameraPawn::GroundHeight(Abreast.X, Abreast.Y), LocoPos.Z - 0.45);
		Tripod(FVector(Camera.X, Camera.Y, Z + 2.6), FVector(Abreast.X, Abreast.Y, Z + 2.3), 40.0, 0.25);
		return true;
	}
	if (ShotName == TEXT("viaduct"))
	{
		// Side-on to the longest bridge from its sunny side, tracking the engine a little as it crosses.
		const wb::present::StructureRun* Best = nullptr;
		for (const wb::present::StructureRun& Run : Geometry.structures)
		{
			if (Run.layer == wb::kLayerBridge && (!Best || Run.tiles > Best->tiles)) { Best = &Run; }
		}
		if (!Best) { return false; }
		const bool bEW = Best->axis == wb::kAxisEW;
		const FVector Along = bEW ? FVector(1, 0, 0) : FVector(0, 1, 0);
		const double Length = Best->tiles * 8.0;
		const FVector Centre = (bEW ? FVector(Best->x * 8.0, (Best->y + 0.5) * 8.0, Best->level) : FVector((Best->x + 0.5) * 8.0, Best->y * 8.0, Best->level)) + Along * (Length * 0.5) + WbRail::Origin();
		const AWbSky* Sky = AWbSky::Get(this);
		const FVector SunUE = Sky ? Sky->GetSunDirection() : FVector(-0.9, 0.4, 0.5);
		FVector Side(Along.Y, -Along.X, 0.0);
		if (FVector::DotProduct(Side, FVector(SunUE.X, -SunUE.Y, 0.0)) < 0.0) { Side = -Side; }
		const double Back = FMath::Max(120.0, Length * 1.75);
		const FVector Camera = Centre + Side * Back + Along * (Length * 0.12) + Up * (Back * 0.11);
		const double AlongLoco = FVector::DotProduct(Follow(LocoPos, 3.0) - Centre, Along);
		Tripod(Camera, Centre + Along * FMath::Clamp(AlongLoco * 0.35, -Length * 0.2, Length * 0.2) - Up * 3.5, 30.0, 0.6);
		return true;
	}
	if (ShotName == TEXT("junction"))
	{
		if (bOwnLayout) { Tripod(FVector(315.5, 61.5, 11.9), FVector(303.6, 69.4, 10.5), 30.0, 0.3); }
		else { Tripod(FVector(172.6, 233.0, 10.9), FVector(180.6, 220.5, 9.5), 32.0, 0.3); }
		return true;
	}
	if (ShotName == TEXT("curve"))
	{
		// The classic view at gameplay distance, over a curve.
		// On the test layout the camera stands over the south-east curve; on any other map it keeps the
		// engine a little ahead of the middle of the frame, as a player following a train would.
		const FVector Lead = Follow(LocoPos + LocoFwd * 14.0, 2.5);
		Out.Look = bOwnLayout ? FVector2D(372.0, 92.0) : FVector2D(Lead.X, Lead.Y);
		Out.Bearing = bOwnLayout ? 20.0 : 15.0;
		Out.Pitch = 40.0;
		Out.Dist = bOwnLayout ? 250.0 : 230.0;
		Out.Fov = 15.0;
		Out.Blur = 1.0;
		return true;
	}
	if (ShotName == TEXT("tunnel"))
	{
		if (bOwnLayout) { Tripod(FVector(292.0, 268.5, 15.6), FVector(266.0, 276.0, 15.5), 32.0, 0.4); }
		else { Tripod(FVector(272.0, 411.0, 17.5), FVector(302.0, 420.0, 16.2), 32.0, 0.4); }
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
	(void)U;
	return false;
}

// ---- look: the express's lap clock, for the film's director -------------------------------------
//
// A film shot names the moment it wants in the express's lap ("t=21": the engine comes onto the
// viaduct). The simulation cannot be asked where a train will be, but it is deterministic and
// cheap: a second copy of it is run ahead once, and the ticks at which the express starts from
// its platform are written down. A hard cut then runs the real simulation forward to the tick it
// needs (a lap is 4,200 ticks, a few tens of milliseconds) and replays the last seconds one tick
// at a time, so the plume, the chimney smoke and the signals are as they would be.

bool AWbRailWorld::GetTrainVehicle(int32 TrainIndex, int32 VehicleIndex, FWbRailVehicleInfo& Out) const
{
	const TArray<FWbTrainState>& All = Trains.GetTrains();
	if (!All.IsValidIndex(TrainIndex)) { Out = FWbRailVehicleInfo(); return false; }
	return GetVehicle(All[TrainIndex].Id, VehicleIndex, Out);
}

void AWbRailWorld::ScanLaps(const FString& MapName)
{
	LapStarts.Reset();
	FString ContentDir = Wb::DataDir() / TEXT("content");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(ContentDir / TEXT("maps") / (MapName + TEXT(".wbmap"))))) { return; }
	const double T0 = FPlatformTime::Seconds();
	FWbRailSim Scan;
	std::string Err;
	if (!Scan.LoadContent(&WbReadContentFile, &ContentDir, Err)) { return; }
	Scan.FinishContent();
	if (!Scan.LoadMapText(TCHAR_TO_UTF8(*Text), Err)) { return; }
	const wb::u32 Hero = Scan.HeroTrain();
	const int32 Ticks = FMath::RoundToInt32(FWbTune::Get().F(TEXT("film.scan_seconds"), 4200.0f) * 30.0f);
	bool bStoodAtPlatform = false;
	for (int32 Tick = 1; Tick <= Ticks; ++Tick)
	{
		Scan.Step(1);
		const std::shared_ptr<const wb::Snapshot> Snap = Scan.Snapshot();
		if (!Snap) { break; }
		for (const wb::present::TrainView& View : Snap->trains)
		{
			if (View.id != Hero) { continue; }
			if (View.speed_q == 0) { bStoodAtPlatform = bStoodAtPlatform || wb::TrainState(View.state) == wb::TrainState::Dwelling; }
			else if (bStoodAtPlatform) { LapStarts.Add(Snap->tick); bStoodAtPlatform = false; }
			break;
		}
	}
	const double Lap = LapStarts.Num() >= 3 ? double(LapStarts[2] - LapStarts[1]) / 30.0 : 0.0;
	UE_LOG(LogWb, Display, TEXT("LogWb: look: lap clock: the express starts %d times in %.0f s (first at %.2f s, a lap is %.2f s); scanned in %.0f ms"),
		LapStarts.Num(), Ticks / 30.0, LapStarts.Num() ? LapStarts[0] / 30.0 : -1.0, Lap, (FPlatformTime::Seconds() - T0) * 1000.0);
}

double AWbRailWorld::GetLapSeconds() const
{
	if (!bBuilt || !Sim || LapStarts.Num() == 0) { return -1.0; }
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	const double Now = Snap ? double(Snap->tick) : 0.0;
	double Best = -1.0;
	for (const int64 Start : LapStarts) { if (double(Start) <= Now) { Best = (Now - double(Start)) / 30.0; } else { break; } }
	return Best;
}

void AWbRailWorld::WarpToLap(double LapSeconds)
{
	// On the game's map the one simulation is the bridge's, and its clock is the game's: the railway is
	// run forward by moving that clock (in lockstep, so every tick has run when the call returns).
	if (!bBuilt || !Sim || !Bridge || LapStarts.Num() == 0) { return; }
	Bridge->SetHold(false);
	Bridge->Advance(0.0, true);
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	if (!Snap) { return; }
	const int64 Now = int64(Snap->tick);
	const int64 Offset = FMath::RoundToInt64(LapSeconds * 30.0);
	int64 Target = -1;
	for (const int64 Start : LapStarts) { if (Start + Offset > Now) { Target = Start + Offset; break; } }
	if (Target < 0)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: look: lap clock: no start of the express after tick %lld (raise film.scan_seconds); the train stays where it is"), Now);
		return;
	}
	RunForwardTo(Target);
	UE_LOG(LogWb, Display, TEXT("LogWb: look: railway run forward %.1f s to lap second %.2f (tick %lld)"), double(Target - Now) / 30.0, LapSeconds, Target);
}

// The film's other clock: seconds of game time since the map was loaded. For a railway that was laid after
// the game began (the film's own, AWbFuture), whose laps no scan of the map file can know.
void AWbRailWorld::WarpToClock(double GameSeconds)
{
	if (!bBuilt || !Sim || !Bridge) { return; }
	Bridge->SetHold(false);
	Bridge->Advance(0.0, true);
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	if (!Snap) { return; }
	const int64 Now = int64(Snap->tick), Target = FMath::RoundToInt64(GameSeconds * 30.0);
	if (Target <= Now) { UE_LOG(LogWb, Warning, TEXT("LogWb: look: game clock is at %.1f s already, past the %.1f s asked for"), Now / 30.0, GameSeconds); return; }
	RunForwardTo(Target);
	UE_LOG(LogWb, Display, TEXT("LogWb: look: railway run forward %.1f s to game second %.1f (tick %lld)"), double(Target - Now) / 30.0, GameSeconds, Target);
}

void AWbRailWorld::RunForwardTo(int64 Target)
{
	const double TickSeconds = 1.0 / (30.0 * FMath::Max(Bridge->GetSpeed(), 1e-3));
	std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	const int64 Now = int64(Snap->tick);
	const int64 Replay = FMath::Min<int64>(Target - Now, FMath::RoundToInt64(FWbTune::Get().F(TEXT("film.replay_seconds"), 14.0f) * 30.0));
	const int64 Skip = Target - Now - Replay;
	if (Skip > 0) { Bridge->Advance((double(Skip) - 0.5) * TickSeconds, true); }
	std::vector<wb::Event> Events;
	Sim->DrainEvents(Events);
	Steam.Reset();
	FVector CamPos = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		CamPos = PC->PlayerCameraManager->GetCameraLocation();
		CamRot = PC->PlayerCameraManager->GetCameraRotation();
	}
	const FRotationMatrix Rm(CamRot);
	const AWbSky* Sky = AWbSky::Get(this);
	const FVector SunDir = Sky ? Sky->GetSunDirection() : FVector(0.5, 0.5, 0.7).GetSafeNormal();
	const double Dt = 1.0 / 30.0;
	uint32 LastTick = Snap->tick;
	for (int32 Guard = 0; Guard < 4000; ++Guard)
	{
		Snap = Sim->Snapshot();
		if (!Snap || int64(Snap->tick) >= Target) { break; }
		Bridge->Advance(TickSeconds, true);
		Snap = Sim->Snapshot();
		if (!Snap || !Snap->map || Snap->tick == LastTick) { continue; }
		LastTick = Snap->tick;
		Trains.Update(*Snap, 1.0, Dt);
		Events.clear();
		Sim->DrainEvents(Events);
		for (const wb::Event& E : Events)
		{
			if (E.type == wb::EventType::TrainWhistle) { Steam.Whistle(E.a); Lineside.OnWhistle(E.a); }
		}
		Lineside.Update(Trains, Dt);
		Steam.Update(Trains, Dt, CamPos, Rm.GetScaledAxis(EAxis::Y), Rm.GetScaledAxis(EAxis::Z), SunDir, Sky ? Sky->GetState().SunLux : 10.0f, int64(Snap->tick) >= Target);
	}
	SimSeconds = Bridge->GetSimSeconds();
	Bridge->SetHold(bHoldForCapture);
	bHaveSmoothLook = false;
}

// ---- rail (the decades): the look of the era --------------------------------------------------------------

bool AWbRailWorld::RoadsDiffer(const wb::Map& Now, const wb::Map& Old, TSet<FIntPoint>& OutChanged)
{
	OutChanged.Reset();
	if (Now.width() != Old.width() || Now.height() != Old.height()) { return true; }   // a new map: everything (no tiles to go by)
	for (int32 CY = 0; CY < Now.chunks_y(); ++CY)
	{
		for (int32 CX = 0; CX < Now.chunks_x(); ++CX)
		{
			if (FWbRailSim::ChunkUnchanged(Now, Old, CX, CY)) { continue; }
			for (int32 Y = CY * wb::kMapChunk; Y < FMath::Min((CY + 1) * wb::kMapChunk, Now.height()); ++Y)
			{
				for (int32 X = CX * wb::kMapChunk; X < FMath::Min((CX + 1) * wb::kMapChunk, Now.width()); ++X)
				{
					const wb::Tile& A = Now.tile(X, Y);
					const wb::Tile& B = Old.tile(X, Y);
					// Its road, or under a road the track (a level crossing) or the formation (the ground it lies on).
					if (A.road != B.road || ((A.road | B.road) != 0 && ((A.track != 0) != (B.track != 0) || A.formation != B.formation || A.formation_level != B.formation_level)))
					{
						OutChanged.Add(FIntPoint(X, Y));
					}
				}
			}
		}
	}
	return OutChanged.Num() > 0;
}

void AWbRailWorld::ApplyEraLook(int32 Year)
{
	// The sun keeps its place in every era; the air and the grade change (docs/art/eras.md 7.8). 1905 is the look as
	// it is tuned; the later eras are told relative to it.
	FWbTune& T = FWbTune::Get();
	// colour: the year reaches the materials (MPC_Weather.WxYear, by AWbWeather): paint-coded surfaces are repainted in
	// the palette of their decade, each instance a few years behind or ahead of its neighbours (recipe.json "paint").
	if (Year != EraLookYear && Year > 0)
	{
		EraLookYear = Year;
		if (!T.Has(TEXT("wx.year.fixed"))) { T.Set(TEXT("wx.year"), FString::FromInt(Year)); }
	}
	const int32 Band = Year < 1918 ? 0 : Year < 1950 ? 1 : Year < 1990 ? 2 : Year < 2030 ? 3 : 4;
	if (Band == EraLookBand) { return; }
	// colour (quality pass): the eras are told RELATIVE to the tuned look, which is Brick and Steam. (Until 15 November a
	// key the tune file set was skipped, and tune.txt sets all of them, so every era wore the 1905 look.) The base is
	// what the tune holds the first time this runs (the tune file, or the code's default), so a tune file still moves
	// every era with it; a factor of 1 and an offset of 0 leave a key alone.
	static const TCHAR* Keys[] = { TEXT("air.low.per_km"), TEXT("air.high.top"), TEXT("air.high.add"), TEXT("grade.temp"), TEXT("grade.saturation"),
	                               TEXT("sun.angle"), TEXT("cloud.density") };
	static const float Defaults[] = { 2.2f, 0.24f, 0.06f, 6500.0f, 1.10f, 1.4f, 0.008f };
	if (EraLookBase.Num() == 0)
	{
		for (int32 i = 0; i < UE_ARRAY_COUNT(Keys); ++i) { EraLookBase.Add(T.F(Keys[i], Defaults[i])); }
	}
	EraLookBand = Band;
	// Per era (docs/art/eras.md 7.8, docs/art/colour.md): factors on low haze, high haze top and its glow, an offset to
	// the white balance in kelvin (higher is warmer here), factors on saturation, the sun's angle (larger: softer
	// shadows) and cloud density (the 1960s' thin high veil). Never greyer: saturation stays near the tuned one.
	struct FLook { float Haze, Top, Add, Temp, Sat, SunAngle, Cloud; };
	static const FLook Looks[5] = {
		{ 1.00f, 1.00f, 1.00f,    0.0f, 1.00f, 1.0f, 1.0f },   // Brick and Steam: warm coal haze (as tuned)
		{ 0.85f, 0.90f, 0.90f,  -50.0f, 1.00f, 1.0f, 1.0f },   // Deco and Wire: lighter haze, warm and clearer
		{ 0.90f, 0.95f, 0.85f, -150.0f, 1.00f, 1.5f, 1.2f },   // Concrete and Sodium: a little cooler and whiter, a thin high veil, softer shadows 
		{ 0.70f, 0.75f, 0.70f, -100.0f, 1.00f, 1.1f, 1.0f },   // Contemporary: clear and neutral
		{ 0.50f, 0.55f, 0.50f, -100.0f, 1.03f, 1.0f, 0.9f },   // The Quiet: the clearest air
	};
	const FLook& L = Looks[Band];
	const float Factors[] = { L.Haze, L.Top, L.Add, 0.0f, L.Sat, L.SunAngle, L.Cloud };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Keys); ++i)
	{
		const float V = i == 3 ? EraLookBase[i] + L.Temp : EraLookBase[i] * Factors[i];
		T.Set(Keys[i], FString::SanitizeFloat(V));
	}
	UE_LOG(LogWb, Display, TEXT("LogWb: look: the air and the grade of %d (era %d)"), Year, Band);
}
