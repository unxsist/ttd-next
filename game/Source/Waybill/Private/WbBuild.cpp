#include "WbBuild.h"
#include "WbProfile.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbMeshBuild.h"
#include "WbRailSim.h"
#include "WbRailWorld.h"
#include "WbTerrain.h"
#include "WbTune.h"
#include "Ui/WbUiSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"

#include <algorithm>

#include "wb/balance.h"
#include "wb/map.h"
#include "wb/road.h"
#include "wb/station.h"
#include "wb/water.h"
#include "wb/air.h"
#include "wb/track.h"
#include "wb/track_curve.h"

// The command and the plan in hand, in the core's own types.
struct AWbBuild::FPlanData
{
	wb::Command Command;
	wb::Plan Plan;
	std::shared_ptr<const wb::Snapshot> Snapshot;   // the map the plan was made on
	bool bRemove = false;
	FIntRect Area = FIntRect(0, 0, -1, -1);   // Engine A: what a removal without items takes away (an airport's footprint), tiles
};

namespace
{
	// Engine A: the ghost is track to be: thin bright rails, green-white where it can be built, amber where the plan is held
	// up elsewhere, red where this piece is refused; the formation's edges and sleeper ticks faint under them.
	const FLinearColor ColBuild(0.74f, 1.0f, 0.80f, 0.95f);
	const FLinearColor ColWarn(1.0f, 0.74f, 0.28f, 0.95f);
	const FLinearColor ColNoise(0.78f, 0.36f, 0.06f, 0.9f);   // an airport's noise and the houses under it
	const FLinearColor ColBed(0.62f, 0.86f, 1.0f, 0.30f);
	const FLinearColor ColKeep(0.85f, 0.90f, 1.0f, 0.16f);
	const FLinearColor ColRemove(1.0f, 0.55f, 0.15f, 0.95f);
	const FLinearColor ColBad(1.0f, 0.12f, 0.08f, 0.95f);
	const FLinearColor ColFill(0.46f, 0.34f, 0.19f, 0.30f);   // Engine A: earth, like the cut (a cream fill glowed as a pale slab at a drag's start)
	const FLinearColor ColCut(0.42f, 0.27f, 0.13f, 0.50f);
	const FLinearColor ColBridge(0.78f, 0.82f, 0.90f, 0.55f);
	const FLinearColor ColTunnel(0.72f, 0.56f, 1.0f, 0.90f);
	const FLinearColor ColPlatform(0.30f, 0.26f, 0.21f, 0.36f);   // Engine A: what rises while it is built (platforms, sheds, stops, quays, lock walls): fresh stone and timber, dark like the ballast (pale glowed as a white block)
	const FLinearColor ColMarker(1.0f, 1.0f, 1.0f, 0.85f);
	// Engine A: the construction animation (ballast and rails going down behind a warm laying front) and a snapped node.
	// (the ghost's material is unlit: these are the colours as seen, so darker than the real stone and steel)
	const FLinearColor ColBallast(0.22f, 0.20f, 0.18f, 0.96f);
	const FLinearColor ColSleeper(0.30f, 0.21f, 0.14f, 1.0f);
	const FLinearColor ColSteel(0.66f, 0.67f, 0.70f, 1.0f);
	const FLinearColor ColHead(1.0f, 0.72f, 0.32f, 0.95f);
	const FLinearColor ColSnap(1.0f, 0.86f, 0.42f, 0.95f);
	const FLinearColor ColRibbon(0.45f, 1.0f, 0.62f, 0.62f);

	FLinearColor Faded(const FLinearColor& C, float Alpha) { return FLinearColor(C.R, C.G, C.B, Alpha); }

	/** A node (half-tile units) as a place on the map, metres. */
	FVector2D NodeXY(int32 Hx, int32 Hy) { return FVector2D(Hx * 4.0, Hy * 4.0); }

	/**
	 * Engine A: the pointer's node drawn to existing track within Radius metres (the track's ends first, a station's
	 * throat being one: a node only one piece touches counts as nearer than it is), so a drag starts and ends where
	 * track already is without hunting for the node. Guide: the elevated guideway's pieces instead of the ground's.
	 */
	wb::tool::Node SnapToTrack(const wb::Map& Map, const FVector2D& Pointer, const wb::tool::Node& Raw, double Radius, bool bGuide, bool& bOutSnapped)
	{
		bOutSnapped = false;
		TMap<FIntPoint, int32> Degree;
		const int32 TX0 = FMath::FloorToInt32((Pointer.X - Radius) / 8.0) - 1, TX1 = FMath::FloorToInt32((Pointer.X + Radius) / 8.0) + 1;
		const int32 TY0 = FMath::FloorToInt32((Pointer.Y - Radius) / 8.0) - 1, TY1 = FMath::FloorToInt32((Pointer.Y + Radius) / 8.0) + 1;
		for (int32 TY = TY0; TY <= TY1; ++TY)
		{
			for (int32 TX = TX0; TX <= TX1; ++TX)
			{
				if (!Map.has_tile(TX, TY)) { continue; }
				const wb::Tile& T = Map.tile(TX, TY);
				const uint32 Bits = bGuide ? T.guide : T.track;
				if (Bits == 0) { continue; }
				for (int32 Pc = 0; Pc < wb::kPieceCount; ++Pc)
				{
					if ((Bits & (1u << Pc)) == 0) { continue; }
					for (const wb::Edge E : { wb::kPieceEndA[Pc], wb::kPieceEndB[Pc] }) { ++Degree.FindOrAdd(FIntPoint(2 * TX + wb::kEdgeHx[E], 2 * TY + wb::kEdgeHy[E])); }
				}
			}
		}
		double Best = Radius;
		wb::tool::Node Out = Raw;
		for (const TPair<FIntPoint, int32>& N : Degree)
		{
			const double D = FVector2D::Distance(Pointer, NodeXY(N.Key.X, N.Key.Y)) * (N.Value == 1 ? 0.55 : 1.0);
			if (D < Best) { Best = D; Out.hx = N.Key.X; Out.hy = N.Key.Y; bOutSnapped = true; }
		}
		return Out;
	}

	bool HasRoad(const wb::Map& Map, int32 X, int32 Y) { return Map.has_tile(X, Y) && wb::road_class(Map.tile(X, Y).road) != wb::kRoadNone; }

	/** Engine A: the pointer's tile drawn to a road tile within Radius metres (the town's streets): the nearest one. */
	FIntPoint SnapToRoad(const wb::Map& Map, const FVector2D& Pointer, const FIntPoint& Raw, double Radius, bool& bOutSnapped)
	{
		bOutSnapped = false;
		if (HasRoad(Map, Raw.X, Raw.Y)) { bOutSnapped = true; return Raw; }
		double Best = Radius;
		FIntPoint Out = Raw;
		const int32 R = FMath::CeilToInt32(Radius / 8.0) + 1;
		for (int32 OY = -R; OY <= R; ++OY)
		{
			for (int32 OX = -R; OX <= R; ++OX)
			{
				const FIntPoint T = Raw + FIntPoint(OX, OY);
				if (!HasRoad(Map, T.X, T.Y)) { continue; }
				const double D = FVector2D::Distance(Pointer, FVector2D(T.X * 8.0 + 4.0, T.Y * 8.0 + 4.0));
				if (D < Best) { Best = D; Out = T; bOutSnapped = true; }
			}
		}
		return Out;
	}

	bool IsWater(const wb::Map& Map, int32 X, int32 Y) { return Map.has_tile(X, Y) && Map.tile(X, Y).ground == uint8(wb::Ground::Water); }

	/**
	 * Engine A (night 3): what the remove tool takes away at tile A (a drag from A to B: the rectangle, for the kinds that
	 * come away by the rectangle: canals, quays and platforms). Candidates, the likeliest first; empty when there is nothing
	 * the tool takes by a click there (track and roads are dragged).
	 */
	void RemovalsAt(const wb::Map& Map, const FIntPoint& A, const FIntPoint& B, bool bDragged, TArray<wb::Command>& Out)
	{
		Out.Reset();
		if (!Map.has_tile(A.X, A.Y)) { return; }
		const wb::Tile& T = Map.tile(A.X, A.Y);
		const int32 X0 = FMath::Min(A.X, B.X), Y0 = FMath::Min(A.Y, B.Y), X1 = FMath::Max(A.X, B.X), Y1 = FMath::Max(A.Y, B.Y);
		if (wb::water_work(T) == wb::kWorkCanal) { Out.Add(wb::cmd::remove_canal(X0, Y0, X1, Y1)); return; }
		if (bDragged)
		{
			if (T.station != 0) { Out.Add(wb::cmd::remove_quay(X0, Y0, X1, Y1)); Out.Add(wb::cmd::remove_station(X0, Y0, X1, Y1)); }
			return;
		}
		if (T.depot != 0)
		{
			const wb::u32 Depot = wb::u32(T.depot - 1);
			Out.Add(wb::cmd::remove_depot(Depot));
			Out.Add(wb::cmd::remove_shipyard(Depot));
		}
		if (wb::water_work(T) == wb::kWorkLock)
		{
			// The lock's id is its low end tile's index: walk down the chamber (its edge points to the high end).
			static const int32 EX[4] = { 0, 1, 0, -1 }, EY[4] = { -1, 0, 1, 0 };
			const int32 Down = (int32(wb::water_work_edge(T)) + 2) & 3;
			int32 LX = A.X, LY = A.Y;
			for (int32 k = 0; k < 8; ++k)
			{
				const int32 NX = LX + EX[Down], NY = LY + EY[Down];
				if (!Map.has_tile(NX, NY) || wb::water_work(Map.tile(NX, NY)) != wb::kWorkLock) { break; }
				LX = NX;
				LY = NY;
			}
			Out.Add(wb::cmd::remove_lock(Map.tile_index(LX, LY)));
		}
		if (T.station != 0)
		{
			Out.Add(wb::cmd::remove_road_stop(A.X, A.Y));
			Out.Add(wb::cmd::remove_quay(A.X, A.Y, A.X, A.Y));
			Out.Add(wb::cmd::remove_airport(wb::u32(T.station - 1)));
			Out.Add(wb::cmd::remove_station(A.X, A.Y, A.X, A.Y));
		}
	}

	/** Engine A (night 3): the edge of tile T with water beyond it (the one nearer the pointer), else the edge nearest the pointer. */
	int32 WaterEdge(const wb::Map& Map, const FIntPoint& T, const FVector2D& Pointer)
	{
		static const int32 EX[4] = { 0, 1, 0, -1 }, EY[4] = { -1, 0, 1, 0 };
		const double U = Pointer.X / 8.0 - T.X, V = Pointer.Y / 8.0 - T.Y;
		const double D[4] = { V, 1.0 - U, 1.0 - V, U };
		int32 Best = -1;
		for (int32 E = 0; E < 4; ++E)
		{
			if (!IsWater(Map, T.X + EX[E], T.Y + EY[E])) { continue; }
			if (Best < 0 || D[E] < D[Best]) { Best = E; }
		}
		if (Best >= 0) { return Best; }
		Best = 0;
		for (int32 E = 1; E < 4; ++E) { if (D[E] < D[Best]) { Best = E; } }
		return Best;
	}

	/** Engine A: the edge (0 S, 1 E, 2 N, 3 W) of tile T that opens onto a road beside it (the one nearer the pointer), else the edge nearest the pointer. */
	int32 DoorEdge(const wb::Map& Map, const FIntPoint& T, const FVector2D& Pointer)
	{
		static const int32 EX[4] = { 0, 1, 0, -1 }, EY[4] = { -1, 0, 1, 0 };
		const double U = Pointer.X / 8.0 - T.X, V = Pointer.Y / 8.0 - T.Y;
		const double D[4] = { V, 1.0 - U, 1.0 - V, U };
		int32 Best = -1;
		for (int32 E = 0; E < 4; ++E)
		{
			if (!HasRoad(Map, T.X + EX[E], T.Y + EY[E])) { continue; }
			if (Best < 0 || D[E] < D[Best]) { Best = E; }
		}
		if (Best >= 0) { return Best; }
		Best = 0;
		for (int32 E = 1; E < 4; ++E) { if (D[E] < D[Best]) { Best = E; } }
		return Best;
	}

	FString Money(int64 V)
	{
		// 12,340 with a minus sign in front when money comes back.
		FString Digits = FString::Printf(TEXT("%lld"), FMath::Abs(V));
		for (int32 i = Digits.Len() - 3; i > 0; i -= 3) { Digits.InsertAt(i, TEXT(",")); }
		return (V < 0 ? TEXT("+") : TEXT("")) + Digits;
	}

	FString Sentence(const FWbRailSim& Sim, const wb::PlanProblem& P)
	{
		// rail (the decades): the core's own sentence with its numbers (wb::why_problem: "... at least 400 m radius ..."),
		// where it has one; else its short reason with the numbers added here.
		const std::string Why = FWbRailSim::WhyProblem(P);
		if (!Why.empty() && Why != "This cannot be done.") { return UTF8_TO_TCHAR(Why.c_str()); }
		if (P.code == wb::Err::BadArgument) { return TEXT("This cannot be built like this here."); }   // never the core's internal "bad argument"
		FString Text = UTF8_TO_TCHAR(Sim.ErrText(P.code));
		if (Text.Len() > 0) { Text[0] = FChar::ToUpper(Text[0]); }
		switch (P.code)
		{
		case wb::Err::GroundTooLow: Text += FString::Printf(TEXT(" (%d m below; a bank may be 3 m)"), P.n1); break;
		case wb::Err::GroundTooHigh: Text += FString::Printf(TEXT(" (%d m above; a cutting may be 6 m)"), P.n1); break;
		case wb::Err::BridgeTooHigh: Text += FString::Printf(TEXT(" (%d m here, %d m at most)"), P.n1, P.n2); break;
		case wb::Err::BridgeNeedsStraight: Text += FString::Printf(TEXT(" (%d tile%s)"), P.n1, P.n1 == 1 ? TEXT("") : TEXT("s")); break;
		case wb::Err::FormationDiffers: Text += FString::Printf(TEXT(" (level %d)"), P.n1); break;
		default: break;
		}
		return Text;
	}
}

AWbBuild::AWbBuild()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AWbBuild* AWbBuild::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) { return nullptr; }
	for (TActorIterator<AWbBuild> It(World); It; ++It) { return *It; }
	return nullptr;
}

void AWbBuild::Init(AWbRailWorld* InRail)
{
	Rail = InRail;
	// One cube, a centimetre a side: every part of the ghost is that cube, stretched.
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/Rail/M_WbGhost.M_WbGhost"));
	if (!Base)
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: build: M_WbGhost not found (Tools/Editor/rail_materials.py makes it): the ghost shows the default material"));
		Base = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	GhostMaterial = UMaterialInstanceDynamic::Create(Base, this);
	TArray<FWbMeshVertex> Vertices;
	TArray<uint32> Indices;
	for (int32 i = 0; i < 8; ++i)
	{
		FWbMeshVertex V;
		V.Position = FVector3f((i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f);
		V.Normal = V.Position.GetSafeNormal();
		V.UV = FVector2f((i & 1) ? 1.0f : 0.0f, (i & 2) ? 1.0f : 0.0f);
		Vertices.Add(V);
	}
	static const uint32 Faces[36] = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
	Indices.Append(Faces, 36);
	UStaticMesh* Cube = WbMesh::Build(this, Vertices, Indices, GhostMaterial, false, false);
	Ghost = NewObject<UInstancedStaticMeshComponent>(this);
	Ghost->SetMobility(EComponentMobility::Movable);
	Ghost->SetStaticMesh(Cube);
	Ghost->SetMaterial(0, GhostMaterial);
	Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ghost->SetGenerateOverlapEvents(false);
	Ghost->SetCanEverAffectNavigation(false);
	Ghost->SetCastShadow(false);
	Ghost->bAffectDistanceFieldLighting = false;
	Ghost->bAffectDynamicIndirectLighting = false;
	Ghost->NumCustomDataFloats = 4;
	Ghost->SetTranslucentSortPriority(100);
	Ghost->SetupAttachment(GetRootComponent());
	Ghost->RegisterComponent();
	Ribbon = NewObject<UInstancedStaticMeshComponent>(this);
	Ribbon->SetMobility(EComponentMobility::Movable);
	Ribbon->SetStaticMesh(Cube);
	Ribbon->SetMaterial(0, GhostMaterial);
	Ribbon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ribbon->SetGenerateOverlapEvents(false);
	Ribbon->SetCanEverAffectNavigation(false);
	Ribbon->SetCastShadow(false);
	Ribbon->bAffectDistanceFieldLighting = false;
	Ribbon->bAffectDynamicIndirectLighting = false;
	Ribbon->NumCustomDataFloats = 4;
	Ribbon->SetTranslucentSortPriority(90);
	Ribbon->SetupAttachment(GetRootComponent());
	Ribbon->RegisterComponent();

	if (Rail.IsValid()) { AddTickPrerequisiteActor(Rail.Get()); }
	// The interface's build bar, when there is one, says which tool is in hand.
	if (UWbUiSubsystem* Ui = GetWorld()->GetSubsystem<UWbUiSubsystem>())
	{
		Ui->OnToolChanged.AddUObject(this, &AWbBuild::OnUiTool);
		bUiBound = true;
		OnUiTool(Ui->GetTool(), Ui->GetToolOption());
	}
	State.PlatformTiles = FMath::Clamp(FMath::RoundToInt32(FWbTune::Get().F(TEXT("build.platform_tiles"), 5.0f)), 1, 24);
	FString ScriptPath;
	if (FParse::Value(FCommandLine::Get(), TEXT("buildscript="), ScriptPath)) { LoadScript(ScriptPath); }
}

void AWbBuild::SetTool(EWbBuildTool Tool)
{
	if (State.Tool == Tool) { return; }
	State.Tool = Tool;
	State.bDragging = false;
	ClearPlan();
}

void AWbBuild::OnUiTool(const FString& Tool, int32 Option)
{
	SetTool(Tool == TEXT("track") ? EWbBuildTool::Track : Tool == TEXT("station") ? EWbBuildTool::Platform : Tool == TEXT("depot") ? EWbBuildTool::Depot
		: Tool == TEXT("remove") ? EWbBuildTool::Remove : Tool == TEXT("signals") ? EWbBuildTool::Signal : Tool == TEXT("land") ? EWbBuildTool::Land
		: Tool == TEXT("upgrade") ? EWbBuildTool::Upgrade
		: Tool == TEXT("road") ? EWbBuildTool::Road : (Tool == TEXT("road.stop") || Tool == TEXT("road.bay")) ? EWbBuildTool::RoadStop
		: Tool == TEXT("road.depot") ? EWbBuildTool::RoadDepot
		: Tool == TEXT("water.canal") ? EWbBuildTool::Canal : Tool == TEXT("water.lock") ? EWbBuildTool::Lock
		: Tool == TEXT("water.quay") ? EWbBuildTool::Quay : Tool == TEXT("water.shipyard") ? EWbBuildTool::Shipyard
		: Tool == TEXT("air.airport") ? EWbBuildTool::Airport : EWbBuildTool::None);
	if (Tool == TEXT("air.airport") && Option != State.AirportLayout) { State.AirportLayout = FMath::Max(Option, 0); bDirty = true; }   // the option is the layout
	// Engine A (night 3): the road tools' options: a street or a main road; a stop on the road or a bay beside it.
	if (Tool == TEXT("road")) { const int32 Cls = Option == 1 ? wb::kRoadMain : wb::kRoadStreet; if (Cls != State.RoadClass) { State.RoadClass = Cls; bDirty = true; } }
	if (Tool == TEXT("road.stop")) { const uint8 K = Option == 1 ? wb::kPartBusBay : wb::kPartBusStop; if (K != State.RoadStopKind) { State.RoadStopKind = K; bDirty = true; } }
	if (Tool == TEXT("road.bay")) { const uint8 K = Option == 1 ? wb::kPartLorryBay : wb::kPartLorryStop; if (K != State.RoadStopKind) { State.RoadStopKind = K; bDirty = true; } }
	if (Tool == TEXT("signals")) { SetSignalBoth(Option == 1); }
	if (Tool == TEXT("land")) { State.LandDelta = (Option % 2) == 0 ? 1 : -1; State.LandSize = Option >= 2 ? 1 : 0; bDirty = true; }
	if (Tool == TEXT("upgrade")) { State.UpgradeKind = Option == 1 ? wb::kRailHighSpeed : Option == 2 ? wb::kRailPlain : wb::kRailElectric; bDirty = true; }   // rail (the decades)
	// The track tool's options (the strip above the bar): bend first, bend last, and the same two keeping level.
	if (Tool == TEXT("track"))
	{
		// rail (the decades): the fifth option lays a maglev guideway (straight first, keeping no level: the core decides).
		State.bGuideway = Option == 4;
		SetBendLate(Option < 4 && (Option & 1) != 0);
		SetStayLevel(Option >= 2 && Option < 4);
	}
}

void AWbBuild::Cancel()
{
	if (State.bDragging)
	{
		State.bDragging = false;
		ClearPlan();
	}
	else
	{
		SetTool(EWbBuildTool::None);
	}
}

void AWbBuild::ClearPlan()
{
	Plan.Reset();
	PlannedTo = FIntPoint(MIN_int32, 0);
	State.bHasPlan = false;
	State.bOk = false;
	State.Items = 0;
	State.Cost = State.CostTrack = State.CostEarth = State.CostBridge = State.CostTunnel = 0;
	State.Problems.Reset();
	State.bRouteCutShort = false;
	State.StandingRoomM = 0.0;
	State.CurveM = State.CurveKmh = State.CurveNeededM = 0;
	State.ReadoutCost = 0;
	for (int64& V : State.Info) { V = 0; }
}

// ---- The pointer -----------------------------------------------------------------------------

bool AWbBuild::RayAt(const FVector2D& ScreenPos, FVector& OutOriginMap, FVector& OutDirMap) const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	FVector Origin, Dir;
	if (!PC || !PC->DeprojectScreenPositionToWorld(float(ScreenPos.X), float(ScreenPos.Y), Origin, Dir)) { return false; }
	OutOriginMap = Wb::ToMap(Origin);
	OutDirMap = FVector(Dir.X, -Dir.Y, Dir.Z).GetSafeNormal();
	return true;
}

bool AWbBuild::HitLand(const FVector& Origin, const FVector& Dir, FVector& OutMap) const
{
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	if (!Terrain || Dir.Z > -0.02) { return false; }
	const FWbLand& Land = Terrain->GetLand();
	// The land or the water, whichever the eye meets: a river is pointed at on its surface.
	const auto Surface = [&Land](double X, double Y)
	{
		double Z = Land.Height(X, Y);
		float SD = 0.0f, WZ = 0.0f;
		if (Land.Shore(X, Y, SD, WZ) && SD < 0.0f) { Z = FMath::Max(Z, double(WZ)); }
		return Z;
	};
	// March down the ray in steps that grow with the distance, then close in on the crossing.
	double T0 = 0.0;
	const double Far = FMath::Min((Origin.Z + 200.0) / -Dir.Z, 20000.0);
	for (double T = 2.0; T < Far; T += FMath::Max(1.0, T * 0.01))
	{
		const FVector P = Origin + Dir * T;
		if (P.Z <= Surface(P.X, P.Y))
		{
			double A = T0, B = T;
			for (int32 i = 0; i < 16; ++i)
			{
				const double M = 0.5 * (A + B);
				const FVector Q = Origin + Dir * M;
				if (Q.Z <= Surface(Q.X, Q.Y)) { B = M; } else { A = M; }
			}
			OutMap = Origin + Dir * B;
			return true;
		}
		T0 = T;
	}
	return false;
}

void AWbBuild::ScriptPointer(const FVector2D& MapPos, bool bInDown)
{
	bScripted = true;
	ScriptMap = MapPos;
	bScriptDown = bInDown;
}

// ---- Picking ---------------------------------------------------------------------------------

bool AWbBuild::Pick(const FVector2D& ScreenPos, FWbPick& Out) const
{
	Out = FWbPick();
	FVector Origin, Dir;
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	if (!Sim || !RayAt(ScreenPos, Origin, Dir)) { return false; }
	FVector Land;
	const bool bLand = HitLand(Origin, Dir, Land);
	const double LandDist = bLand ? FVector::Dist(Origin, Land) : 1e12;
	// A train in front of the land wins.
	uint32 Train = 0;
	int32 Vehicle = 0;
	double TrainDist = 0.0;
	if (Rail->PickTrain(Origin, Dir, Train, Vehicle, TrainDist) && TrainDist < LandDist + 3.0)
	{
		Out.Kind = EWbPickKind::Train;
		Out.Id = Train;
		Out.Vehicle = Vehicle;
		Out.MapPos = Origin + Dir * TrainDist;
		Out.TileX = FMath::FloorToInt32(Out.MapPos.X / 8.0);
		Out.TileY = FMath::FloorToInt32(Out.MapPos.Y / 8.0);
		return true;
	}
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	if (!Snap || !Snap->map) { return false; }
	const wb::Map& Map = Snap->map->map;
	// A bridge deck is met in the air, before the land under it.
	FVector At = Land;
	bool bFound = bLand;
	const double Far = FMath::Min(LandDist, 6000.0);
	for (double T = 2.0; T < Far; T += 1.0)
	{
		const FVector P = Origin + Dir * T;
		const int32 TX = FMath::FloorToInt32(P.X / 8.0), TY = FMath::FloorToInt32(P.Y / 8.0);
		if (!Map.has_tile(TX, TY)) { continue; }
		const wb::Tile& Tile = Map.tile(TX, TY);
		if (Tile.bridge != wb::kAxisNone && P.Z <= double(Tile.bridge_level) + 0.6 && P.Z >= double(Tile.bridge_level) - 1.5)
		{
			At = P;
			bFound = true;
			break;
		}
	}
	if (!bFound) { return false; }
	const int32 TX = FMath::FloorToInt32(At.X / 8.0), TY = FMath::FloorToInt32(At.Y / 8.0);
	if (!Map.has_tile(TX, TY)) { return false; }
	const wb::Tile& Tile = Map.tile(TX, TY);
	Out.TileX = TX;
	Out.TileY = TY;
	Out.MapPos = At;
	if (Tile.depot != 0)
	{
		Out.Kind = EWbPickKind::Depot;
		for (const wb::DepotView& D : Snap->map->depots) { if (D.x == TX && D.y == TY) { Out.Id = D.id; } }
		return true;
	}
	if (Tile.station != 0 && (Tile.flags & (wb::kTilePlatformA | wb::kTilePlatformB)) != 0)
	{
		Out.Kind = EWbPickKind::Platform;
		const wb::u32 Index = Map.tile_index(TX, TY);
		for (const wb::StationView& S : Snap->map->stations)
		{
			if (std::binary_search(S.tiles.begin(), S.tiles.end(), Index)) { Out.Id = S.id; }
		}
		return true;
	}
	if (Tile.track != 0 || Tile.bridge != wb::kAxisNone)
	{
		Out.Kind = EWbPickKind::Track;
		return true;
	}
	Out = FWbPick();
	return false;
}

bool AWbBuild::PickAtPointer(FWbPick& Out) const
{
	if (!bHavePointer) { Out = FWbPick(); return false; }
	return Pick(PointerScreen, Out);
}

// ---- Keys (until the build bar drives the tools) --------------------------------------------------

void AWbBuild::ReadKeys()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) { return; }
	// With the interface on, its bar and its keys choose the tool and put it away; this actor only reads the options.
	const UWbUiSubsystem* Ui = bUiBound ? GetWorld()->GetSubsystem<UWbUiSubsystem>() : nullptr;
	FVector2D UiPx;
	bool bUiLeft = false;
	const bool bUiOn = Ui && Ui->GetWorldPointer(UiPx, bUiLeft);
	// Engine A: R (the player's "tool.rotate", key 12) turns a station or a depot before it is placed.
	if (UsesRotateKey() && PC->WasInputKeyJustPressed(AWbCameraPawn::KeyFor ? AWbCameraPawn::KeyFor(12, EKeys::R) : FKey(EKeys::R)))
	{
		if (State.Tool == EWbBuildTool::Platform) { SetBendLate(!State.bBendLate); }
		else { State.DepotTurn = (State.DepotTurn + 1) & 3; bDirty = true; }
	}
	if (FWbTune::Get().F(TEXT("build.keys"), 1.0f) > 0.5f)
	{
		const auto Toggle = [this](EWbBuildTool Tool) { SetTool(State.Tool == Tool ? EWbBuildTool::None : Tool); };
		if (!bUiOn)
		{
			if (PC->WasInputKeyJustPressed(EKeys::T)) { Toggle(EWbBuildTool::Track); }
			if (PC->WasInputKeyJustPressed(EKeys::Y)) { Toggle(EWbBuildTool::Remove); }
			if (PC->WasInputKeyJustPressed(EKeys::N)) { Toggle(EWbBuildTool::Platform); }
			if (PC->WasInputKeyJustPressed(EKeys::M)) { Toggle(EWbBuildTool::Depot); }
			if (PC->WasInputKeyJustPressed(EKeys::G)) { Toggle(EWbBuildTool::Signal); }
			if (PC->WasInputKeyJustPressed(EKeys::K)) { Toggle(EWbBuildTool::Land); }
			if (PC->WasInputKeyJustPressed(EKeys::U)) { Toggle(EWbBuildTool::Upgrade); }   // rail (the decades)
		}
		if (State.Tool != EWbBuildTool::None && !bUiOn)
		{
			if (PC->WasInputKeyJustPressed(EKeys::B)) { SetBendLate(!State.bBendLate); SetSignalBoth(!State.bSignalBoth); State.LandDelta = -State.LandDelta; bDirty = true; }
			if (PC->WasInputKeyJustPressed(EKeys::L)) { SetStayLevel(!State.bStayLevel); }
			if (PC->WasInputKeyJustPressed(EKeys::LeftBracket)) { SetPlatformTiles(State.PlatformTiles - 1); }
			if (PC->WasInputKeyJustPressed(EKeys::RightBracket)) { SetPlatformTiles(State.PlatformTiles + 1); }
		}
	}
	// Engine A (night 3): Shift held (key index 13, "tool.straight"): the road drag takes the one-corner shape instead of
	// finding its way round.
	{
		const FKey Straight = AWbCameraPawn::KeyFor ? AWbCameraPawn::KeyFor(13, EKeys::LeftShift) : FKey(EKeys::LeftShift);
		const bool bDirect = PC->IsInputKeyDown(Straight) || (Straight == EKeys::LeftShift && PC->IsInputKeyDown(EKeys::RightShift));
		if (bDirect != State.bRoadDirect) { State.bRoadDirect = bDirect; if (State.Tool == EWbBuildTool::Road) { bDirty = true; } }
	}
	if (bUiOn) { return; }
	if (PC->WasInputKeyJustPressed(EKeys::Escape) && State.Tool != EWbBuildTool::None) { Cancel(); }
	// A right click (not a right drag, which turns the camera) puts the drag or the tool away.
	const bool bRight = PC->IsInputKeyDown(EKeys::RightMouseButton);
	float MX = 0.0f, MY = 0.0f;
	const bool bMouse = PC->GetMousePosition(MX, MY);
	if (bRight && !bRightWasDown) { RightDownAt = FVector2D(MX, MY); }
	if (!bRight && bRightWasDown && bMouse && FVector2D::Distance(RightDownAt, FVector2D(MX, MY)) < 6.0 && State.Tool != EWbBuildTool::None) { Cancel(); }
	bRightWasDown = bRight;
}

// ---- A scripted pointer (-buildscript=<file>) -------------------------------------------------
//   <seconds> tool track|guideway|remove|platform|depot|signal|land|upgrade|none
//   <seconds> drag <x0> <y0> <x1> <y1> <seconds it takes>     press at the first place (map metres), move, release
//   <seconds> click <x> <y>
//   <seconds> move <x> <y>                                      the pointer goes there, button up
//   <seconds> key bend|level|longer|shorter|cancel
//   <seconds> undo                                              the last build undone (AWbBuild::Undo)

void AWbBuild::LoadScript(const FString& Path)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		UE_LOG(LogWb, Warning, TEXT("LogWb: build: script %s not found"), *Path);
		return;
	}
	for (FString Line : Lines)
	{
		int32 Hash = INDEX_NONE;
		if (Line.FindChar(TEXT('#'), Hash)) { Line.LeftInline(Hash); }
		TArray<FString> Tok;
		Line.ParseIntoArrayWS(Tok);
		if (Tok.Num() < 2) { continue; }
		FScriptStep Step;
		Step.At = FCString::Atod(*Tok[0]);
		const auto Num = [&Tok](int32 i) { return Tok.IsValidIndex(i) ? FCString::Atod(*Tok[i]) : 0.0; };
		if (Tok[1] == TEXT("tool")) { Step.Kind = 1; Step.Arg = Tok.IsValidIndex(2) ? Tok[2] : FString(); }
		else if (Tok[1] == TEXT("drag")) { Step.Kind = 2; Step.A = FVector2D(Num(2), Num(3)); Step.B = FVector2D(Num(4), Num(5)); Step.Dur = FMath::Max(Num(6), 0.2); }
		else if (Tok[1] == TEXT("click")) { Step.Kind = 3; Step.A = Step.B = FVector2D(Num(2), Num(3)); Step.Dur = 0.0; }
		else if (Tok[1] == TEXT("move")) { Step.Kind = 4; Step.A = Step.B = FVector2D(Num(2), Num(3)); Step.Dur = 0.3; }
		else if (Tok[1] == TEXT("key")) { Step.Kind = 5; Step.Arg = Tok.IsValidIndex(2) ? Tok[2] : FString(); }
		else if (Tok[1] == TEXT("undo")) { Step.Kind = 6; }
		else if (Tok[1] == TEXT("rotate")) { Step.Kind = 7; }   // Engine A: R on a station or depot in hand   // Engine A: the last build undone, as the interface's Ctrl+Z does
		else { continue; }
		Script.Add(Step);
	}
	Script.StableSort([](const FScriptStep& A, const FScriptStep& B) { return A.At < B.At; });
	UE_LOG(LogWb, Display, TEXT("LogWb: build: script %s: %d steps"), *Path, Script.Num());
}

void AWbBuild::RunScript(double Seconds)
{
	if (Script.Num() == 0) { return; }
	while (ScriptNext < Script.Num() && Script[ScriptNext].At <= Seconds)
	{
		const FScriptStep& Step = Script[ScriptNext];
		if (Step.Kind == 1)
		{
			State.bGuideway = Step.Arg == TEXT("guideway");   // rail (the decades): the track tool laying a guideway
			// Engine A (night 3): the road tools by name: road, mainroad, busstop, busbay, lorrystop, lorrybay, roaddepot.
			const TPair<const TCHAR*, uint8> Stops[] = { { TEXT("busstop"), wb::kPartBusStop }, { TEXT("busbay"), wb::kPartBusBay }, { TEXT("lorrystop"), wb::kPartLorryStop }, { TEXT("lorrybay"), wb::kPartLorryBay } };
			bool bRoadTool = false;
			for (const TPair<const TCHAR*, uint8>& St : Stops) { if (Step.Arg == St.Key) { State.RoadStopKind = St.Value; SetTool(EWbBuildTool::RoadStop); bDirty = true; bRoadTool = true; } }
			if (Step.Arg == TEXT("road") || Step.Arg == TEXT("mainroad")) { State.RoadClass = Step.Arg == TEXT("road") ? wb::kRoadStreet : wb::kRoadMain; SetTool(EWbBuildTool::Road); bDirty = true; bRoadTool = true; }
			if (Step.Arg == TEXT("roaddepot")) { SetTool(EWbBuildTool::RoadDepot); bRoadTool = true; }
			if (Step.Arg == TEXT("canal")) { SetTool(EWbBuildTool::Canal); bRoadTool = true; }
			if (Step.Arg == TEXT("lock")) { SetTool(EWbBuildTool::Lock); bRoadTool = true; }
			if (Step.Arg == TEXT("quay")) { SetTool(EWbBuildTool::Quay); bRoadTool = true; }
			if (Step.Arg == TEXT("shipyard")) { SetTool(EWbBuildTool::Shipyard); bRoadTool = true; }
			if (Step.Arg.StartsWith(TEXT("airport"))) { State.AirportLayout = FCString::Atoi(*Step.Arg.RightChop(7)); SetTool(EWbBuildTool::Airport); bDirty = true; bRoadTool = true; }   // airport, airport1 .. airport4
			if (bRoadTool) {}
			else if (State.bGuideway) { SetTool(EWbBuildTool::Track); bDirty = true; }
			else SetTool(Step.Arg == TEXT("track") ? EWbBuildTool::Track : Step.Arg == TEXT("remove") ? EWbBuildTool::Remove
				: Step.Arg == TEXT("platform") ? EWbBuildTool::Platform : Step.Arg == TEXT("depot") ? EWbBuildTool::Depot : Step.Arg == TEXT("signal") ? EWbBuildTool::Signal
				: Step.Arg == TEXT("land") ? EWbBuildTool::Land : Step.Arg == TEXT("upgrade") ? EWbBuildTool::Upgrade : EWbBuildTool::None);
		}
		else if (Step.Kind == 6)
		{
			Undo();
		}
		else if (Step.Kind == 7)
		{
			if (State.Tool == EWbBuildTool::Platform) { SetBendLate(!State.bBendLate); }
			else if (UsesRotateKey()) { State.DepotTurn = (State.DepotTurn + 1) & 3; bDirty = true; }
		}
		else if (Step.Kind == 5)
		{
			if (Step.Arg == TEXT("bend")) { SetBendLate(!State.bBendLate); }
			else if (Step.Arg == TEXT("level")) { SetStayLevel(!State.bStayLevel); }
			else if (Step.Arg == TEXT("longer")) { SetPlatformTiles(State.PlatformTiles + 1); }
			else if (Step.Arg == TEXT("shorter")) { SetPlatformTiles(State.PlatformTiles - 1); }
			else if (Step.Arg == TEXT("cancel")) { Cancel(); }
			else if (Step.Arg == TEXT("lower")) { State.LandDelta = -State.LandDelta; bDirty = true; }   // land: raise or lower
			else if (Step.Arg == TEXT("tile")) { State.LandSize = 1 - State.LandSize; bDirty = true; }   // land: a corner or a tile
			else if (Step.Arg == TEXT("wires") || Step.Arg == TEXT("highspeed") || Step.Arg == TEXT("plain"))   // upgrade: the kind
			{
				State.UpgradeKind = Step.Arg == TEXT("wires") ? wb::kRailElectric : Step.Arg == TEXT("highspeed") ? wb::kRailHighSpeed : wb::kRailPlain;
				bDirty = true;
			}
		}
		else
		{
			ScriptActive = ScriptNext;
		}
		++ScriptNext;
	}
	if (!Script.IsValidIndex(ScriptActive)) { return; }
	// A press lasts: a moment on the spot, the button goes down, the move, a moment more, the button comes up.
	const FScriptStep& Step = Script[ScriptActive];
	const double Lead = 0.35, Tail = 0.45;
	const double T = Seconds - Step.At;
	if (Step.Kind == 4)
	{
		ScriptPointer(Step.A, false);
		return;
	}
	const double U = FMath::Clamp((T - Lead) / FMath::Max(Step.Dur, 1e-3), 0.0, 1.0);
	const double Ease = U * U * (3.0 - 2.0 * U);
	const bool bPressed = T >= Lead && T < Lead + Step.Dur + Tail;
	ScriptPointer(FMath::Lerp(Step.A, Step.B, Ease), bPressed);
}

// ---- Every frame ------------------------------------------------------------------------------

void AWbBuild::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	WB_SCOPE(Build);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	if (!PC || !Sim) { return; }
	if (!PC->GetHUD()) { PC->ClientSetHUD(AWbBuildHud::StaticClass()); }   // the labels' canvas (there is no controller yet when the railway is built)
	ReadKeys();
	RunScript(Rail->GetSimSeconds());

	// Where the pointer is on the screen and whether its button is down.
	bWasDown = bDown;
	if (bScripted)
	{
		const AWbTerrain* Terrain = AWbTerrain::Get(this);
		const double Z = Terrain ? Terrain->HeightAt(ScriptMap.X, ScriptMap.Y) : 0.0;
		FVector2D Screen;
		bHavePointer = PC->ProjectWorldLocationToScreen(Wb::ToUE(ScriptMap.X, ScriptMap.Y, Z), Screen);
		PointerScreen = Screen;
		bDown = bScriptDown && bHavePointer;
	}
	else
	{
		// The interface's input, when it is on: it has the real mouse and its scripts' pointer alike, and knows which
		// presses began on one of its panes. Otherwise the player controller's mouse.
		UWbUiSubsystem* Ui = bUiBound ? GetWorld()->GetSubsystem<UWbUiSubsystem>() : nullptr;
		FVector2D UiPx;
		bool bUiLeft = false;
		if (Ui && Ui->GetWorldPointer(UiPx, bUiLeft))
		{
			const bool bOver = Ui->IsPointerOverUi() && !State.bDragging;
			PointerScreen = UiPx;
			bHavePointer = !bOver;
			bDown = bUiLeft;
			Ui->SetToolReadout(State.bHasPlan ? State.Items : 0, State.bHasPlan ? State.ReadoutCost : 0);
			Ui->SetToolCurve(State.bHasPlan ? State.CurveM : 0, State.bHasPlan ? State.CurveKmh : 0, State.bHasPlan ? State.CurveNeededM : 0);   // the strip's curve readout
		}
		else
		{
			float MX = 0.0f, MY = 0.0f;
			const bool bMouse = PC->GetMousePosition(MX, MY);
			// A drag that left the window or went over a panel keeps its last place; a press only counts on the world.
			if (bMouse && (!bPointerBlocked || State.bDragging)) { PointerScreen = FVector2D(MX, MY); }
			bHavePointer = bMouse && (!bPointerBlocked || State.bDragging);
			const bool bLeft = PC->IsInputKeyDown(EKeys::LeftMouseButton);
			bDown = bLeft && (State.bDragging || (bHavePointer && !bPointerBlocked));
		}
	}
	// A recording draws the pointer only once something has moved it: a capture without a hand shows no ring.
	if (bHavePointer)
	{
		if (FirstPointer.X < -1.0e8) { FirstPointer = LastPointer = PointerScreen; }
		bPointerMoved = bPointerMoved || bScripted || FVector2D::Distance(FirstPointer, PointerScreen) > 2.0;
		if (FVector2D::Distance(LastPointer, PointerScreen) > 2.0 || bDown) { LastPointer = PointerScreen; LastPointerMove = GetWorld()->GetTimeSeconds(); }
	}
	State.bPointerOnLand = false;
	FVector Origin, Dir, Land;
	if (bHavePointer && RayAt(PointerScreen, Origin, Dir) && HitLand(Origin, Dir, Land))
	{
		State.bPointerOnLand = true;
		State.PointerMap = Land;
	}

	const bool bPressed = bDown && !bWasDown, bReleased = !bDown && bWasDown;
	UpdateRibbon();
	// Engine A: a plan being laid: the front runs along its route; a press (the next drag) finishes it at once.
	if (LayT >= 0.0)
	{
		LayT += DeltaTime;
		LayFront = LayDur > 0.0 ? LayT / LayDur * double(LayCount) : double(LayCount);
		// Dust where the pieces go down (or come up), at most about fourteen puffs of it along the route.
		const int32 DustEvery = FMath::Max(1, LayCount / 14);
		while (LayDustNext < LayPlaces.Num() && double(LayDustNext) <= LayFront - 0.3)
		{
			if (LayDustNext % DustEvery == 0 && Rail.IsValid()) { Rail->BuildDust(LayPlaces[LayDustNext], 1.0f); }
			++LayDustNext;
		}
		if (LayT >= LayDur || bPressed) { FinishLaying(); }
		else { BuildGhost(); return; }
	}
	if (LayHold > 0.0)
	{
		// Handed in: the laid pieces stay until the track itself shows (or is gone), then the ghost goes.
		LayHold -= DeltaTime;
		const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
		const bool bShown = Snap && Snap->map && Snap->map->track_revision != LaySubmittedRevision;
		if (LayHold > 0.0 && !bShown && !bPressed) { return; }
		LayHold = 0.0;
		LayFront = -1.0;
		LayRank.Reset();
		State.bLaying = false;
		ClearPlan();
		Boxes.Reset();
		FlushGhost();
	}
	if (State.Tool == EWbBuildTool::None)
	{
		State.Hint.Reset();
		if (ShownBoxes > 0) { Boxes.Reset(); FlushGhost(); }
		return;
	}
	if (HoldGhost > 0.0)
	{
		// A plan was just handed in: its ghost stays until the track itself appears (or a third of a second).
		HoldGhost -= DeltaTime;
		const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
		if (HoldGhost > 0.0 && Snap && Snap->map && Snap->map->track_revision == PlannedRevision && !bPressed) { return; }
		HoldGhost = 0.0;
		ClearPlan();
	}
	UpdatePlan(bPressed, bReleased);
}

void AWbBuild::UpdatePlan(bool bPressed, bool bReleased)
{
	FWbRailSim* Sim = Rail->GetRailSim();
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	if (!Snap || !Snap->map) { return; }
	const wb::Map& Map = Snap->map->map;
	const bool bTrackTool = State.Tool == EWbBuildTool::Track || State.Tool == EWbBuildTool::Remove || State.Tool == EWbBuildTool::Upgrade;
	if (!State.bPointerOnLand && !State.bDragging)
	{
		if (State.bHasPlan || ShownBoxes > 0) { ClearPlan(); Boxes.Reset(); FlushGhost(); }
		State.Hint = TEXT("Point at the land");
		return;
	}
	wb::tool::Node Node = Sim->NearestNode(FMath::RoundToInt32(State.PointerMap.X * 1000.0), FMath::RoundToInt32(State.PointerMap.Y * 1000.0));
	const FIntPoint Tile(FMath::FloorToInt32(State.PointerMap.X / 8.0), FMath::FloorToInt32(State.PointerMap.Y / 8.0));
	// Engine A: the track tools' node snaps to track within about 16 pixels (build.snap_px), the ends first.
	State.bSnapped = false;
	if (bTrackTool && FWbTune::Get().F(TEXT("build.snap_px"), 16.0f) > 0.0f)
	{
		const double Radius = FMath::Clamp(MetresPerPixel() * FWbTune::Get().F(TEXT("build.snap_px"), 16.0f), 4.0, 32.0);   // at least a node's spacing
		Node = SnapToTrack(Map, FVector2D(State.PointerMap.X, State.PointerMap.Y), Node, Radius, State.bGuideway && State.Tool == EWbBuildTool::Track, State.bSnapped);
	}
	EndNode = FIntPoint(Node.hx, Node.hy);

	// Engine A (night 3): the road tools. A road's tile (and a stop on the road) snaps to the town's streets within about
	// 16 pixels; a bay or a road depot opens onto the road beside it (R turns it on from there).
	const FVector2D PointerXY(State.PointerMap.X, State.PointerMap.Y);
	FIntPoint RoadTile = Tile;
	const bool bRoadSnap = State.Tool == EWbBuildTool::Road || (State.Tool == EWbBuildTool::RoadStop && wb::part_is_drive_through(State.RoadStopKind));
	if (bRoadSnap)
	{
		RoadTile = SnapToRoad(Map, PointerXY, Tile, FMath::Clamp(MetresPerPixel() * 16.0, 5.0, 40.0), State.bSnapped);
	}
	const bool bRoadPlace = State.Tool == EWbBuildTool::RoadStop || State.Tool == EWbBuildTool::RoadDepot;
	// Engine A (night 3): water. A shipyard opens onto the water beside it (R turns it); a quay's front faces the water
	// beside the tile the drag started on, and runs along the shore (east for a front to the south or north, else north).
	const int32 WaterDoor = (WaterEdge(Map, State.bDragging ? StartTile : Tile, PointerXY) + (State.Tool == EWbBuildTool::Shipyard ? State.DepotTurn : 0)) & 3;
	const bool bThroughStop = State.Tool == EWbBuildTool::RoadStop && wb::part_is_drive_through(State.RoadStopKind);
	const FIntPoint PlaceTile = bThroughStop ? RoadTile : Tile;
	const int32 PlaceDoor = bThroughStop ? 0 : ((DoorEdge(Map, Tile, PointerXY) + State.DepotTurn) & 3);
	if (bPressed && State.bPointerOnLand)
	{
		State.bDragging = State.Tool != EWbBuildTool::Depot && !bRoadPlace && State.Tool != EWbBuildTool::Lock && State.Tool != EWbBuildTool::Shipyard && State.Tool != EWbBuildTool::Airport;
		StartNode = FIntPoint(Node.hx, Node.hy);
		StartTile = State.Tool == EWbBuildTool::Road ? RoadTile : Tile;
		PlannedTo = FIntPoint(MIN_int32, 0);
		LastPainted = FIntPoint(MIN_int32, 0);
	}
	// What the pointer asks for now, as one key: plan again only when it changes (or the track did, or an option).
	FIntPoint Key = bTrackTool ? FIntPoint(Node.hx, Node.hy) : State.Tool == EWbBuildTool::Road ? RoadTile : Tile;
	// Engine A (night 3): a stop or road depot not turned by R is the core's one click (it picks the stop or bay and its door).
	const bool bSmartPlace = bRoadPlace && (State.DepotTurn & 3) == 0;
	const int32 PointerMmX = FMath::RoundToInt32(State.PointerMap.X * 1000.0), PointerMmY = FMath::RoundToInt32(State.PointerMap.Y * 1000.0);
	if (bRoadPlace) { Key = bSmartPlace ? FIntPoint(Tile.X * 4 + DoorEdge(Map, Tile, PointerXY), Tile.Y) : FIntPoint(PlaceTile.X * 4 + PlaceDoor, PlaceTile.Y); }
	if (State.Tool == EWbBuildTool::Shipyard || State.Tool == EWbBuildTool::Quay) { Key = FIntPoint(Tile.X * 4 + WaterDoor, Tile.Y); }
	// Engine A (night 3): an airport is placed with its footprint's middle at the pointer, turned by R, of the layout in hand.
	int32 AirX = 0, AirY = 0, AirRot = 0, AirLayout = -1;
	if (State.Tool == EWbBuildTool::Airport)
	{
		const std::vector<wb::AirportLayout>& Layouts = Sim->Content().airports;
		if (!Layouts.empty())
		{
			AirLayout = FMath::Clamp(State.AirportLayout, 0, int32(Layouts.size()) - 1);
			AirRot = State.DepotTurn & 3;
			int32 W = 0, H = 0;
			wb::airport_extent(Layouts[size_t(AirLayout)], AirRot, W, H);
			AirX = Tile.X - W / 2;
			AirY = Tile.Y - H / 2;
		}
		Key = FIntPoint(Tile.X * 4 + AirRot, Tile.Y * 16 + FMath::Max(AirLayout, 0));
	}
	if (State.Tool == EWbBuildTool::Depot)
	{
		// The depot's track leaves by the edge of the tile nearest the pointer.
		const double U = State.PointerMap.X / 8.0 - Tile.X, V = State.PointerMap.Y / 8.0 - Tile.Y;
		const double D[4] = { V, 1.0 - U, 1.0 - V, U };   // south, east, north, west
		int32 Edge = 0;
		for (int32 e = 1; e < 4; ++e) { if (D[e] < D[Edge]) { Edge = e; } }
		Edge = (Edge + State.DepotTurn) & 3;   // Engine A: R turns it on from there
		Key = FIntPoint(Tile.X * 4 + Edge, Tile.Y);
	}
	// A signal: the piece of track under the pointer, and which of its ends the pointer is nearer to (the signal stands
	// there, facing trains that run towards it); or, dragged on to another node, a row of them along the track.
	int32 SigPiece = -1, SigLayer = 0, SigDir = 0;
	if (State.Tool == EWbBuildTool::Signal)
	{
		const bool bRow = State.bDragging && StartNode != FIntPoint(Node.hx, Node.hy);
		if (bRow)
		{
			Key = FIntPoint(Node.hx + 1000000, Node.hy);
		}
		else if (Map.has_tile(Tile.X, Tile.Y))
		{
			const wb::Tile& Under = Map.tile(Tile.X, Tile.Y);
			const FVector2D P(State.PointerMap.X - Tile.X * 8.0, State.PointerMap.Y - Tile.Y * 8.0);
			double Best = FMath::Max(3.5, MetresPerPixel() * 14.0);   // metres from the piece's line, at most (Engine A: or 14 pixels)
			const auto Try = [&](int32 Layer, int32 Piece)
			{
				const FVector2D A(wb::kEdgeHx[wb::kPieceEndA[Piece]] * 4.0, wb::kEdgeHy[wb::kPieceEndA[Piece]] * 4.0), B(wb::kEdgeHx[wb::kPieceEndB[Piece]] * 4.0, wb::kEdgeHy[wb::kPieceEndB[Piece]] * 4.0);
				const FVector2D AB = B - A;
				const double T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / AB.SizeSquared(), 0.0, 1.0);
				const double D = FVector2D::Distance(P, A + AB * T);
				if (D < Best) { Best = D; SigPiece = Piece; SigLayer = Layer; SigDir = T >= 0.5 ? 0 : 1; }
			};
			if (Under.bridge != wb::kAxisNone) { Try(wb::kLayerBridge, wb::axis_piece(Under.bridge)); }
			for (int32 Piece = 0; Piece < wb::kPieceCount; ++Piece) { if ((Under.track & (1u << Piece)) != 0) { Try(wb::kLayerSurface, Piece); } }
			Key = FIntPoint(int32(Map.tile_index(Tile.X, Tile.Y)), 100 + (SigPiece + 1) * 8 + SigLayer * 2 + SigDir);
		}
	}
	// The land tool: the corner under the pointer (or, for a tile, the tile's south-west corner).
	int32 CornerX = 0, CornerY = 0;
	if (State.Tool == EWbBuildTool::Land)
	{
		if (State.LandSize > 0) { CornerX = Tile.X; CornerY = Tile.Y; }
		else { wb::tool::nearest_corner(FMath::RoundToInt32(State.PointerMap.X * 1000.0), FMath::RoundToInt32(State.PointerMap.Y * 1000.0), CornerX, CornerY); }
		Key = FIntPoint(CornerX + 3000000, CornerY);
	}
	const uint32 Revision = Snap->map->track_revision * 2654435761u + Snap->map->land_revision;
	const bool bChanged = Key != PlannedTo || bDirty || PlannedRevision != Revision;
	if (bChanged)
	{
		bDirty = false;
		PlannedTo = Key;
		PlannedRevision = Revision;
		ClearPlan();
		PlannedTo = Key;
		TSharedPtr<FPlanData> Data = MakeShared<FPlanData>();
		Data->Snapshot = Snap;
		bool bHave = false;
		// Engine A (night 3): the remove tool over a depot, a stop, a quay, a lock, a shipyard, a canal, a platform or an
		// airport: what a click takes away (the first of the candidates the core would do, else the first, for its reason).
		TArray<wb::Command> Removals;
		if (State.Tool == EWbBuildTool::Remove)
		{
			const bool bDragged = State.bDragging && StartTile != Tile;
			RemovalsAt(Map, State.bDragging ? StartTile : Tile, Tile, bDragged, Removals);
			// A drag keeps only what the core would take (else it is the road's or the track's drag that starts there).
			if (bDragged) { Removals.RemoveAll([&](const wb::Command& C) { return !Sim->Plan(C).ok(); }); }
		}
		if (Removals.Num() > 0)
		{
			Data->Command = Removals[0];
			for (const wb::Command& Try : Removals) { if (Sim->Plan(Try).ok()) { Data->Command = Try; break; } }
			Data->bRemove = true;
			bHave = true;
			// A removal by id (a depot, a shipyard, a lock, a stop) plans no tiles: what goes is shown by its area, and the
			// plan counts as buildable by it. A rectangle's is the drag's.
			{
				const FIntPoint From = State.bDragging ? StartTile : Tile;
				Data->Area = FIntRect(FMath::Min(From.X, Tile.X), FMath::Min(From.Y, Tile.Y), FMath::Max(From.X, Tile.X), FMath::Max(From.Y, Tile.Y));
			}
			if (Data->Command.type == wb::CmdType::RemoveAirport)
			{
				// Its plan lists no tiles: the footprint is the station's tiles round the pointer (a runway is at most 284 long).
				const FIntPoint At = State.bDragging ? StartTile : Tile;
				const uint16 Sid = Map.tile(At.X, At.Y).station;
				FIntRect R(At.X, At.Y, At.X, At.Y);
				for (int32 Y = FMath::Max(At.Y - 290, 0); Y <= FMath::Min(At.Y + 290, Map.height() - 1); ++Y)
				{
					for (int32 X = FMath::Max(At.X - 290, 0); X <= FMath::Min(At.X + 290, Map.width() - 1); ++X)
					{
						if (Map.tile(X, Y).station == Sid) { R.Include(FIntPoint(X, Y)); }
					}
				}
				Data->Area = R;
			}
		}
		else if (State.Tool == EWbBuildTool::Upgrade && State.bDragging && StartNode != FIntPoint(Node.hx, Node.hy))
		{
			// rail (the decades): the track along the drag's route becomes the kind in hand.
			wb::tool::Node From;
			From.hx = StartNode.X;
			From.hy = StartNode.Y;
			Data->Command = Sim->RailAlong(Map, From, Node, State.UpgradeKind);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Remove && State.bDragging && StartTile != Tile && Map.has_tile(StartTile.X, StartTile.Y)
			&& HasRoad(Map, StartTile.X, StartTile.Y) && Map.tile(StartTile.X, StartTile.Y).track == 0)
		{
			// Engine A (night 3): the remove tool started on a road (and not on track): the road along the drag is taken up.
			Data->Command = Sim->DragRoadRemove(Map, StartTile.X, StartTile.Y, Tile.X, Tile.Y);
			Data->bRemove = true;
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Road && State.bDragging && StartTile != RoadTile)
		{
			Data->Command = Sim->DragRoad(Map, StartTile.X, StartTile.Y, RoadTile.X, RoadTile.Y, State.bBendLate, State.RoadClass, !State.bRoadDirect);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::RoadStop)
		{
			// Core 1's one click (api.md 20): on a road a drive-through stop, on free land a bay facing the road nearest the
			// pointer. Turned with R: the kind in hand with its door turned from there.
			const bool bLorry = State.RoadStopKind == wb::kPartLorryStop || State.RoadStopKind == wb::kPartLorryBay;
			Data->Command = bSmartPlace ? Sim->RoadStop(Map, Tile.X, Tile.Y, bLorry, PointerMmX, PointerMmY)
				: wb::cmd::build_road_stop(PlaceTile.X, PlaceTile.Y, State.RoadStopKind, PlaceDoor, -1);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::RoadDepot)
		{
			Data->Command = bSmartPlace ? Sim->RoadDepot(Map, Tile.X, Tile.Y, PointerMmX, PointerMmY) : wb::cmd::build_road_depot(PlaceTile.X, PlaceTile.Y, PlaceDoor);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Canal && State.bDragging && StartTile != Tile)
		{
			Data->Command = Sim->DragCanal(Map, StartTile.X, StartTile.Y, Tile.X, Tile.Y, State.bBendLate);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Airport && AirLayout >= 0)
		{
			Data->Command = wb::cmd::build_airport(AirX, AirY, AirRot, AirLayout, -1);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Lock)
		{
			Data->Command = Sim->SuggestLock(Map, Tile.X, Tile.Y);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Shipyard)
		{
			Data->Command = wb::cmd::build_shipyard(Tile.X, Tile.Y, WaterDoor);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Quay)
		{
			// Along the shore from where the drag started, 1 to 8 tiles; not dragged: one tile where the pointer is.
			const FIntPoint From = State.bDragging ? StartTile : Tile;
			const bool bAlongX = WaterDoor == 0 || WaterDoor == 2;
			const int32 A0 = bAlongX ? From.X : From.Y, A1 = bAlongX ? Tile.X : Tile.Y;
			const int32 Len = FMath::Clamp(FMath::Abs(A1 - A0) + 1, 1, 8);
			const int32 First = A1 >= A0 ? A0 : A0 - (Len - 1);
			Data->Command = wb::cmd::build_quay(bAlongX ? First : From.X, bAlongX ? From.Y : First, WaterDoor, Len, -1);
			bHave = true;
		}
		else if (bTrackTool && State.bDragging && StartNode != FIntPoint(Node.hx, Node.hy))
		{
			wb::tool::DragOptions Options;
			Options.bend_late = State.bBendLate;
			Options.profile = State.bStayLevel ? wb::tool::Profile::StayLevel : wb::tool::Profile::FollowGround;
			Options.rail = State.bGuideway ? wb::kRailMaglev : wb::kRailPlain;   // rail (the decades)
			Options.elevated = State.bGuideway;   // the guideway on pylons, about 9 m up (docs/core/api.md 17.8)
			// rail (the decades): the widest big curve that fits at each bend (docs/core/api.md 8.1), for track as for the
			// guideway: a bend with no room for one (100 m on track) keeps its 45 degree kinks. A high-speed line is
			// relaid on the curves its track was laid with.
			Options.curve_radius_m = 0;
			wb::tool::Node From, Reached = Node;
			From.hx = StartNode.X;
			From.hy = StartNode.Y;
			Data->bRemove = State.Tool == EWbBuildTool::Remove;
			Data->Command = Data->bRemove ? Sim->DragRemove(Map, From, Node, Options) : Sim->DragTrack(Map, From, Node, Options, &Reached);
			// Track with a curve that cannot be built (its tiles differ from the kinks') is tried again with its kinks, so a
			// drag that builds without curves still builds. The guideway turns only on curves.
			if (!Data->bRemove && !State.bGuideway && !Sim->Plan(Data->Command).ok())
			{
				wb::tool::DragOptions Kinks = Options;
				Kinks.curve_radius_m = -1;
				wb::tool::Node KinkReached = Node;
				wb::Command KinkCommand = Sim->DragTrack(Map, From, Node, Kinks, &KinkReached);
				if (Sim->Plan(KinkCommand).ok()) { Data->Command = MoveTemp(KinkCommand); Reached = KinkReached; }
			}
			State.bRouteCutShort = !Data->bRemove && (Reached.hx != Node.hx || Reached.hy != Node.hy);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Platform)
		{
			// Dragged: from the tile the button went down on, along the longer way. Not dragged: the usual length,
			// along the track that is there (east-west on open land), with the pointer's tile in its middle.
			int32 X = Tile.X, Y = Tile.Y, Length = State.PlatformTiles;
			wb::Axis Axis = wb::kAxisEW;
			if (State.bDragging && Tile != StartTile)
			{
				const bool bEW = FMath::Abs(Tile.X - StartTile.X) >= FMath::Abs(Tile.Y - StartTile.Y);
				Axis = bEW ? wb::kAxisEW : wb::kAxisNS;
				Length = (bEW ? FMath::Abs(Tile.X - StartTile.X) : FMath::Abs(Tile.Y - StartTile.Y)) + 1;
				X = bEW ? FMath::Min(Tile.X, StartTile.X) : StartTile.X;
				Y = bEW ? StartTile.Y : FMath::Min(Tile.Y, StartTile.Y);
			}
			else
			{
				// Along the track that is there, or the guideway over it (rail, the decades: a station up on the guideway).
				if (Map.has_tile(Tile.X, Tile.Y) && ((Map.tile(Tile.X, Tile.Y).track | Map.tile(Tile.X, Tile.Y).guide) & wb::piece_bit(wb::kPieceNS)) != 0) { Axis = wb::kAxisNS; }
				if (State.bBendLate) { Axis = Axis == wb::kAxisNS ? wb::kAxisEW : wb::kAxisNS; }   // B turns it a quarter
				(Axis == wb::kAxisEW ? X : Y) -= (Length - 1) / 2;
			}
			Data->Command = Sim->Platform(Map, X, Y, Axis, FMath::Clamp(Length, 1, 24));
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Depot)
		{
			Data->Command = Sim->Depot(Map, Tile.X, Tile.Y, wb::Edge(Key.X - Tile.X * 4));
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Land)
		{
			Data->Command = wb::cmd::shape_land(CornerX, CornerY, State.LandDelta, State.LandSize);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Signal && Key.X >= 1000000)
		{
			wb::tool::Node From;
			From.hx = StartNode.X;
			From.hy = StartNode.Y;
			Data->Command = Sim->SignalsAlong(Map, From, Node, FMath::Max(State.SignalSpacing, 1), State.bSignalBoth);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Signal && SigPiece >= 0)
		{
			// What the piece has now, and what a click makes of it: the signal for this direction set or taken away
			// (with "both ways": the pair set, or taken away).
			const wb::Tile& Under = Map.tile(Tile.X, Tile.Y);
			const int32 Slot = wb::signal_slot(wb::Layer(SigLayer), wb::Piece(SigPiece));
			const int32 Has = (Under.signals >> (Slot * 2)) & 3;
			wb::SignalItem Item;
			Item.x = Tile.X;
			Item.y = Tile.Y;
			Item.layer = uint8(SigLayer);
			Item.piece = uint8(SigPiece);
			Item.directions = uint8(State.bSignalBoth ? (Has == 3 ? 0 : 3) : (Has ^ (1 << SigDir)));
			Data->Command = Sim->SetSignals({ Item });
			Data->bRemove = Item.directions < Has && (Item.directions & ~Has) == 0;
			if (!Data->bRemove)
			{
				State.StandingRoomM = Sim->StandingRoomMm(Map, wb::make_ref(Map.tile_index(Tile.X, Tile.Y), wb::Layer(SigLayer), wb::Piece(SigPiece), uint32(SigDir))) / 1000.0;
			}
			bHave = true;
		}
		if (bHave)
		{
			const double Room = State.StandingRoomM;
			Data->Plan = Sim->Plan(Data->Command);
			Plan = Data;
			State.StandingRoomM = Room;
			const wb::Plan& P = Data->Plan;
			State.bHasPlan = true;
			State.bOk = P.ok() && (!P.items.empty() || Data->Area.Max.X >= Data->Area.Min.X);
			State.Items = 0;
			for (const wb::PlanItem& Item : P.items) { State.Items += Item.action != wb::PlanAction::Keep ? 1 : 0; }
			if (State.Items == 0 && Data->Area.Max.X >= Data->Area.Min.X) { State.Items = 1; }   // a removal by area (an airport)
			State.Cost = P.cost;
			State.CostTrack = P.cost_track;
			State.CostEarth = P.cost_earth;
			State.CostBridge = P.cost_bridge;
			State.CostTunnel = P.cost_tunnel;
			// rail (the decades): what the readout says it costs. A kind change that is refused costs nothing in the plan, and
			// the interface would fall back on the tool's own price (the wires'): it shows what the stretch would cost in the
			// kind in hand instead (high speed 500 a tile, wires included), from the tiles' kinds now.
			State.ReadoutCost = P.cost;
			if (!State.bOk && P.cost == 0 && State.Tool == EWbBuildTool::Upgrade)
			{
				const auto Price = [](uint8 Kind) -> int64 { return Kind == wb::kRailElectric ? wb::balance::kPriceWires : Kind == wb::kRailHighSpeed ? wb::balance::kPriceHighSpeed : 0; };
				for (const wb::PlanItem& Item : P.items)
				{
					if (Item.what != wb::PlanWhat::Rail || Item.layer > wb::kLayerTunnel || !Map.has_tile(Item.x, Item.y)) { continue; }
					State.ReadoutCost += FMath::Max<int64>(Price(Item.rail) - Price(wb::rail_of(Map.tile(Item.x, Item.y), Item.layer)), 0);
				}
				if (State.ReadoutCost == 0) { State.Items = 0; }   // nothing to price: the tool's own line, not the wires' sum
			}
			// rail (the decades): the tightest big curve the drag makes and the speed it allows (docs/core/api.md 8.1); a
			// bend too tight for the curve it must make: the radius it needs (the core's n1) and the one it would get (n2).
			State.CurveM = State.CurveKmh = State.CurveNeededM = 0;
			for (const wb::PlanProblem& Problem : P.problems)
			{
				if (Problem.code != wb::Err::CurveTooTight || State.CurveNeededM > 0) { continue; }
				State.CurveNeededM = Problem.n1;
				State.CurveM = FMath::Max(Problem.n2, 0);
			}
			for (const wb::TrackCurve& C : P.curves)
			{
				const int32 M = FMath::RoundToInt32(C.radius_mm / 1000.0);
				if (M <= 0 || State.CurveNeededM > 0 || (State.CurveM > 0 && M >= State.CurveM)) { continue; }
				State.CurveM = M;
				State.CurveKmh = FMath::RoundToInt32(wb::curve_speed_limit_mm_s(C.radius_mm) * 0.0036);
			}
			State.Available = P.available;
			for (int32 i = 0; i < 4; ++i) { State.Info[i] = P.info[i]; }
			const AWbTerrain* Terrain = AWbTerrain::Get(this);
			for (const wb::PlanProblem& Problem : P.problems)
			{
				FWbBuildProblem Out;
				Out.Text = Sentence(*Sim, Problem);
				Out.TileX = Problem.x;
				Out.TileY = Problem.y;
				Out.MapPos = State.PointerMap;
				if (Problem.x >= 0 && Problem.y >= 0)
				{
					const double CX = Problem.x * 8.0 + 4.0, CY = Problem.y * 8.0 + 4.0;
					Out.MapPos = FVector(CX, CY, Terrain ? Terrain->HeightAt(CX, CY) : 0.0);
				}
				// The same sentence on many tiles is said once per run of them (the first), not on every tile.
				bool bSaid = false;
				for (const FWbBuildProblem& Before : State.Problems) { if (Before.Text == Out.Text && FVector::Dist2D(Before.MapPos, Out.MapPos) < 60.0) { bSaid = true; break; } }
				if (!bSaid) { State.Problems.Add(MoveTemp(Out)); }
			}
		}
		BuildGhost();
	}

	// What the pointer does now, in a line.
	switch (State.Tool)
	{
	case EWbBuildTool::Track: State.Hint = State.bDragging ? (State.bHasPlan ? (State.bOk ? TEXT("Release to build") : TEXT("Cannot be built like this")) : TEXT("Drag to where the track should go")) : TEXT("Press where the track starts and drag"); break;
	case EWbBuildTool::Remove:
	{
		// Engine A (night 3): what a click takes away, by the command in hand; else the track's or the road's drag.
		const wb::CmdType Taking = Plan.IsValid() ? Plan->Command.type : wb::CmdType::Nop;
		const TCHAR* What = Taking == wb::CmdType::RemoveDepot ? TEXT("the depot") : Taking == wb::CmdType::RemoveShipyard ? TEXT("the shipyard")
			: Taking == wb::CmdType::RemoveRoadStop ? TEXT("the stop") : Taking == wb::CmdType::RemoveQuay ? TEXT("the quay") : Taking == wb::CmdType::RemoveLock ? TEXT("the lock")
			: Taking == wb::CmdType::RemoveCanal ? TEXT("the canal") : Taking == wb::CmdType::RemoveAirport ? TEXT("the airport") : Taking == wb::CmdType::RemoveStation ? TEXT("the platform")
			: Taking == wb::CmdType::RemoveRoad ? TEXT("the road") : nullptr;
		if (What)
		{
			FString Named(What);
			Named[0] = FChar::ToUpper(Named[0]);
			State.Hint = State.bOk ? FString::Printf(TEXT("%s to take away %s"), State.bDragging ? TEXT("Release") : TEXT("Click"), What) : Named + TEXT(" cannot be taken away");
		}
		else { State.Hint = State.bDragging ? (State.bOk ? TEXT("Release to take up the track") : TEXT("Drag along the track to take up")) : TEXT("Press on track or a road and drag along it, or click what to take away"); }
		break;
	}
	case EWbBuildTool::Platform: State.Hint = State.bOk ? (State.bDragging ? TEXT("Release to build the platform") : TEXT("Click to build, or drag for the length")) : TEXT("A platform needs straight level track"); break;
	case EWbBuildTool::Depot: State.Hint = State.bOk ? TEXT("Click to build the depot") : TEXT("The depot cannot stand here"); break;
	case EWbBuildTool::Upgrade: State.Hint = State.bDragging ? (State.bOk ? (State.UpgradeKind == wb::kRailPlain ? TEXT("Release to take the track back to plain") : TEXT("Release to convert the track")) : TEXT("Cannot be converted like this"))
		: State.UpgradeKind == wb::kRailElectric ? TEXT("Press on the track and drag along it to wire it") : State.UpgradeKind == wb::kRailHighSpeed ? TEXT("Press on the track and drag along it to relay it for high speed") : TEXT("Press on the track and drag along it to take it back to plain"); break;
	case EWbBuildTool::Land: State.Hint = !State.bOk ? TEXT("The land cannot be moved here") : State.LandDelta > 0 ? TEXT("Click to raise the land, or draw over it") : TEXT("Click to lower the land, or draw over it"); break;
	case EWbBuildTool::Signal:
		if (!State.bHasPlan) { State.Hint = TEXT("Point at track: a signal stands at the nearer end of the piece"); }
		else if (!State.bOk && State.bDragging && Key.X >= 1000000 && Plan.IsValid() && Plan->Plan.ok() && Plan->Plan.items.empty())
		{
			// Engine A (night 3): a row shorter than its spacing places nothing: say so, not "no signal can stand here".
			State.Hint = FString::Printf(TEXT("Drag further: a signal every %d tiles"), FMath::Max(State.SignalSpacing, 1));
		}
		else if (!State.bOk) { State.Hint = TEXT("No signal can stand here"); }
		else if (Plan.IsValid() && Plan->bRemove) { State.Hint = TEXT("Click to take the signal away"); }
		else if (State.bDragging && Key.X >= 1000000) { State.Hint = TEXT("Release to set the signals"); }
		else { State.Hint = TEXT("Click to set the signal, or drag along the track for a row"); }
		break;
	// Engine A (night 3)
	case EWbBuildTool::Road: State.Hint = State.bDragging ? (State.bHasPlan ? (State.bOk ? TEXT("Release to build the road") : TEXT("The road cannot be built like this")) : TEXT("Drag to where the road should go"))
		: TEXT("Press where the road starts and drag: it joins the town's streets"); break;
	case EWbBuildTool::RoadStop: State.Hint = State.bOk ? TEXT("Click to build the stop") : wb::part_is_drive_through(State.RoadStopKind) ? TEXT("A stop stands on a straight road") : TEXT("A bay opens onto a road beside it"); break;
	case EWbBuildTool::RoadDepot: State.Hint = State.bOk ? TEXT("Click to build the road depot") : TEXT("A road depot opens onto a road beside it"); break;
	case EWbBuildTool::Canal: State.Hint = State.bDragging ? (State.bHasPlan ? (State.bOk ? TEXT("Release to dig the canal") : TEXT("The canal cannot be dug like this")) : TEXT("Drag to where the canal should go"))
		: TEXT("Press where the canal starts and drag"); break;
	case EWbBuildTool::Lock: State.Hint = State.bOk ? TEXT("Click to build the lock") : TEXT("A lock goes where a canal or river changes level"); break;
	case EWbBuildTool::Quay: State.Hint = State.bDragging ? (State.bOk ? TEXT("Release to build the quay") : TEXT("The quay cannot stand here")) : TEXT("Press on the shore and drag along it for the quay's length"); break;
	case EWbBuildTool::Shipyard: State.Hint = State.bOk ? TEXT("Click to build the shipyard") : TEXT("A shipyard opens onto the water beside it"); break;
	case EWbBuildTool::Airport: State.Hint = State.bOk ? TEXT("Click to build the airport (R turns it)") : TEXT("The airport cannot stand here"); break;
	default: State.Hint.Reset(); break;
	}

	// Handing it in: release ends a drag, a click builds a depot (and a platform that was not dragged).
	const bool bLandPaint = State.Tool == EWbBuildTool::Land && bDown && State.bPointerOnLand && Key != LastPainted && (bPressed || State.bDragging);
	const bool bClickTool = State.Tool == EWbBuildTool::Depot || State.Tool == EWbBuildTool::RoadStop || State.Tool == EWbBuildTool::RoadDepot
		|| State.Tool == EWbBuildTool::Lock || State.Tool == EWbBuildTool::Shipyard || State.Tool == EWbBuildTool::Airport;
	const bool bSubmit = bLandPaint || (bClickTool && bPressed) || (!bClickTool && State.Tool != EWbBuildTool::Land && bReleased && State.bDragging);
	if (bReleased) { State.bDragging = false; }
	if (bSubmit)
	{
		if (Plan.IsValid() && State.bOk)
		{
			// Engine A: track laid, taken up or converted goes down (or comes up) along its route first, piece by piece
			// with a thump each, then the plan is handed in (build.lay 0: at once).
			const bool bLay = (State.Tool == EWbBuildTool::Track || State.Tool == EWbBuildTool::Remove || State.Tool == EWbBuildTool::Upgrade
				|| State.Tool == EWbBuildTool::Platform || State.Tool == EWbBuildTool::Depot || State.Tool == EWbBuildTool::Road
				|| State.Tool == EWbBuildTool::RoadStop || State.Tool == EWbBuildTool::RoadDepot || State.Tool == EWbBuildTool::Canal || State.Tool == EWbBuildTool::Lock
				|| State.Tool == EWbBuildTool::Quay || State.Tool == EWbBuildTool::Shipyard) && FWbTune::Get().F(TEXT("build.lay"), 1.0f) > 0.5f;
			if (bLay) { StartLaying(Plan); }
			else { Sim->Submit(Plan->Command); }
			if (State.Tool == EWbBuildTool::Airport)
			{
				// Engine A (night 3): an airport goes down at once: a thump and a cloud of dust over its middle.
				FWbLayEvent E;
				E.MapPos = State.PointerMap;
				LayEvents.Add(E);
				if (Rail.IsValid()) { for (int32 k = 0; k < 6; ++k) { Rail->BuildDust(State.PointerMap + FVector((k % 3 - 1) * 12.0, (k / 3 - 0.5) * 16.0, 0.0), 2.0f); } }
			}
			if (State.Tool == EWbBuildTool::Land) { LastPainted = Key; }
			UE_LOG(LogWb, Display, TEXT("LogWb: build: %s: %d pieces for %lld (track %lld, earth %lld, bridge %lld, tunnel %lld)"),
				State.Tool == EWbBuildTool::Track ? TEXT("track laid") : State.Tool == EWbBuildTool::Remove ? TEXT("taken up") : State.Tool == EWbBuildTool::Platform ? TEXT("platform built")
					: State.Tool == EWbBuildTool::Road ? TEXT("road built") : State.Tool == EWbBuildTool::RoadStop ? TEXT("road stop built") : State.Tool == EWbBuildTool::RoadDepot ? TEXT("road depot built")
					: State.Tool == EWbBuildTool::Canal ? TEXT("canal dug") : State.Tool == EWbBuildTool::Lock ? TEXT("lock built") : State.Tool == EWbBuildTool::Quay ? TEXT("quay built")
					: State.Tool == EWbBuildTool::Shipyard ? TEXT("shipyard built") : State.Tool == EWbBuildTool::Airport ? TEXT("airport built")
					: State.Tool == EWbBuildTool::Signal ? TEXT("signals set") : State.Tool == EWbBuildTool::Land ? TEXT("land shaped") : State.Tool == EWbBuildTool::Upgrade ? TEXT("track converted") : TEXT("depot built"),
				State.Items, State.Cost, State.CostTrack, State.CostEarth, State.CostBridge, State.CostTunnel);
			HoldGhost = State.Tool == EWbBuildTool::Land || bLay ? 0.0 : 0.35;   // the land tool goes on painting
			PlannedRevision = Revision;
			if (bLay) { return; }
		}
		else if (State.Tool != EWbBuildTool::Land)
		{
			for (const FWbBuildProblem& Problem : State.Problems) { UE_LOG(LogWb, Display, TEXT("LogWb: build: not built: %s at tile (%d, %d)"), *Problem.Text, Problem.TileX, Problem.TileY); }
			ClearPlan();
			Boxes.Reset();
			FlushGhost();
		}
	}
}

// ---- Engine A: laying, undo, focus ---------------------------------------------------------------

double AWbBuild::MetresPerPixel() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) { return 0.5; }
	int32 VX = 1920, VY = 1080;
	PC->GetViewportSize(VX, VY);
	const double Dist = FVector::Dist(Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation()), State.PointerMap);
	return 2.0 * Dist * FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5)) / double(FMath::Max(VX, 1));
}

void AWbBuild::StartLaying(const TSharedPtr<FPlanData>& Laying)
{
	// The plan's pieces in route order (the core lists a drag's pieces as the route runs), a rank each; the front runs over
	// them in about 30 ms a piece (build.lay_s_per_piece), between 0.3 s and 1.1 s in all (build.lay_max_s); the sound
	// gets a thump per piece (at most 18, spread along), in time with the picture.
	LayPlan = Laying;
	Plan = Laying;
	LayRank.Reset();
	LayEvents.Reset();
	const wb::Plan& P = Laying->Plan;
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	TArray<FVector> Places;
	TArray<bool> Removes;
	FVector Sum = FVector::ZeroVector;
	for (int32 I = 0; I < int32(P.items.size()); ++I)
	{
		const wb::PlanItem& It = P.items[size_t(I)];
		if (It.action == wb::PlanAction::Keep) { continue; }
		if (It.what != wb::PlanWhat::Track && It.what != wb::PlanWhat::Rail && It.what != wb::PlanWhat::Platform && It.what != wb::PlanWhat::Depot
			&& It.what != wb::PlanWhat::Road && It.what != wb::PlanWhat::RoadStop && It.what != wb::PlanWhat::Canal && It.what != wb::PlanWhat::Lock
			&& It.what != wb::PlanWhat::Quay && It.what != wb::PlanWhat::Shipyard) { continue; }
		LayRank.Add(I, Places.Num());
		const double CX = It.x * 8.0 + 4.0, CY = It.y * 8.0 + 4.0;
		const double Z = It.layer == wb::kLayerSurface && Terrain ? Terrain->HeightAt(CX, CY) : double(It.level);
		Places.Add(FVector(CX, CY, Z));
		Removes.Add(It.action == wb::PlanAction::Remove);
		Sum += Places.Last();
	}
	LayCount = Places.Num();
	LayPlaces = Places;
	LayDustNext = 0;
	State.bDragging = false;
	State.bLaying = true;
	if (LayCount == 0) { LayT = 0.0; LayDur = 0.0; FinishLaying(); return; }
	const FWbTune& T = FWbTune::Get();
	LayDur = FMath::Clamp(double(T.F(TEXT("build.lay_s_per_piece"), 0.025f)) * LayCount, 0.25, double(T.F(TEXT("build.lay_max_s"), 0.9f)));   // under a second
	LayT = 0.0;
	LayFront = 0.0;
	const int32 Step = FMath::Max(1, FMath::CeilToInt32(LayCount / 18.0));
	for (int32 R = 0; R < LayCount; R += Step)
	{
		FWbLayEvent E;
		E.MapPos = Places[R];
		E.Delay = float(LayDur * (double(R) + 0.6) / double(LayCount));
		E.bRemove = Removes[R];
		LayEvents.Add(E);
	}
	LastBuiltAt = Sum / double(LayCount);
	bHaveLastBuilt = true;
	BuildGhost();
}

void AWbBuild::FinishLaying()
{
	LayT = -1.0;
	LayFront = double(LayCount) + 1.0;   // all of it down
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	if (!Sim || !LayPlan.IsValid()) { State.bLaying = false; LayFront = -1.0; return; }
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	LaySubmittedRevision = Snap && Snap->map ? Snap->map->track_revision : 0xFFFFFFFFu;
	Sim->Submit(LayPlan->Command);
	LayPlan.Reset();
	LayHold = 0.8;
	BuildGhost();
}

void AWbBuild::Undo()
{
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	if (!Sim) { return; }
	if (LayT >= 0.0) { FinishLaying(); }
	// The core's undo, planned like any build: its pieces are lifted (or laid again) along their route, then it is handed in.
	TSharedPtr<FPlanData> Data = MakeShared<FPlanData>();
	Data->Snapshot = Sim->Snapshot();
	Data->Command = wb::cmd::undo();
	Data->Plan = Sim->Plan(Data->Command);
	Data->bRemove = true;
	if (!Data->Plan.ok() || Data->Plan.items.empty() || FWbTune::Get().F(TEXT("build.lay"), 1.0f) < 0.5f)
	{
		Sim->Submit(Data->Command);   // refused (nothing to undo, or changed since): the core says why, the interface shows it
		return;
	}
	ClearPlan();
	StartLaying(Data);
}

bool AWbBuild::SupportsTool(const FString& Id) const
{
	// The railway's tools, and the shared ones. Road, water and air join this list as their world side lands
	// (each needs its core's commands on main first).
	static const TCHAR* Known[] = { TEXT("track"), TEXT("station"), TEXT("depot"), TEXT("signals"), TEXT("upgrade"), TEXT("guideway"), TEXT("land"), TEXT("remove"),
		TEXT("road"), TEXT("road.stop"), TEXT("road.bay"), TEXT("road.depot") };
	// Water's tools (canal, lock, quay, shipyard) and the airport: seen working in game on 15 November (the showcase take,
	// Marlvale 1965). Tune build.water_tools / build.air_tools 0 turn them off again.
	if (FWbTune::Get().F(TEXT("build.water_tools"), 1.0f) > 0.5f && Id.StartsWith(TEXT("water."))) { return true; }
	if (FWbTune::Get().F(TEXT("build.air_tools"), 1.0f) > 0.5f && Id == TEXT("air.airport")) { return true; }
	for (const TCHAR* K : Known) { if (Id == K) { return true; } }
	return false;
}

bool AWbBuild::GetFocus(FVector& OutMap) const
{
	// The train whose window is in front, then the plan in hand, then the last thing built.
	const UWbUiSubsystem* Ui = bUiBound && GetWorld() ? GetWorld()->GetSubsystem<UWbUiSubsystem>() : nullptr;
	uint32 TrainId = 0xFFFFFFFFu;
	if (Ui && Ui->GetSelectedTrain(TrainId) && Rail.IsValid())
	{
		const FWbTrainRender& Trains = Rail->GetTrainRender();
		if (const FWbTrainState* T = Trains.FindTrain(TrainId))
		{
			if (Trains.GetBodies().IsValidIndex(T->FirstVehicle))
			{
				OutMap = Trains.GetBodies()[T->FirstVehicle].O + WbRail::Origin();
				return true;
			}
		}
	}
	if (Plan.IsValid() && !Plan->Plan.items.empty())
	{
		FVector Sum = FVector::ZeroVector;
		for (const wb::PlanItem& It : Plan->Plan.items) { Sum += FVector(It.x * 8.0 + 4.0, It.y * 8.0 + 4.0, 0.0); }
		OutMap = Sum / double(Plan->Plan.items.size());
		return true;
	}
	if (bHaveLastBuilt) { OutMap = LastBuiltAt; return true; }
	return false;
}

// ---- The ghost -------------------------------------------------------------------------------

void AWbBuild::Box(const FVector& A, const FVector& B, double Width, double Thick, const FLinearColor& Color)
{
	// A box from A to B (map metres): Width across (level), Thick the third way. An upright one (A below B) is a pillar
	// Width by Thick in plan.
	const FVector UA = Wb::ToUE(A), UB = Wb::ToUE(B);
	const FVector Along = UB - UA;
	const double Length = Along.Size();
	if (Length < 0.5) { return; }
	const FVector X = Along / Length;
	FVector Y = FVector::CrossProduct(FVector::UpVector, X);
	if (Y.SizeSquared() < 1e-6) { Y = FVector(0, 1, 0); }
	Y.Normalize();
	const FMatrix Rot = FRotationMatrix::MakeFromXY(X, Y);
	FGhostBox G;
	G.Xf = FTransform(Rot.ToQuat(), (UA + UB) * 0.5, FVector(Length, Width * 100.0, Thick * 100.0));
	G.Color = Color;
	Boxes.Add(G);
}

void AWbBuild::FlushGhost()
{
	if (!Ghost) { return; }
	Ghost->ClearInstances();
	ShownBoxes = Boxes.Num();
	if (Boxes.Num() == 0) { return; }
	TArray<FTransform> Xf;
	Xf.Reserve(Boxes.Num());
	for (const FGhostBox& G : Boxes) { Xf.Add(G.Xf); }
	Ghost->AddInstances(Xf, false, true);
	for (int32 i = 0; i < Boxes.Num(); ++i)
	{
		const float Data[4] = { Boxes[i].Color.R, Boxes[i].Color.G, Boxes[i].Color.B, Boxes[i].Color.A };
		Ghost->SetCustomData(i, MakeArrayView(Data, 4), i + 1 == Boxes.Num());
	}
}

void AWbBuild::BuildGhost()
{
	Boxes.Reset();
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	const auto GroundAt = [Terrain](double X, double Y) { return Terrain ? Terrain->HeightAt(X, Y) : 0.0; };
	const bool bTrackTool = State.Tool == EWbBuildTool::Track || State.Tool == EWbBuildTool::Remove || State.Tool == EWbBuildTool::Upgrade;
	// From far off a rail of true width is a hair: the ghost's rails and bed are drawn as wide as the view needs.
	double RailW = 0.11, BedW = 2.8;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager && State.bPointerOnLand)
	{
		const double Dist = FVector::Dist(Wb::ToMap(PC->PlayerCameraManager->GetCameraLocation()), State.PointerMap);
		const double PerPx = 2.0 * Dist * FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle() * 0.5)) / 2560.0;   // metres a pixel of a 2560 wide view
		RailW = FMath::Clamp(PerPx * 2.2, 0.11, 1.6);   // Engine A: two pixels or more from any height (was at most 0.55 m)
		BedW = FMath::Max(2.8, RailW * 7.0);
	}
	// Engine A: the drag's handles. A ring on the node a press would start from (or the drag started from), and while
	// dragging one on the node it would end at; drawn to existing track (snapped), the ring is larger and warm.
	if (bTrackTool && (State.bPointerOnLand || State.bDragging) && !State.bLaying)
	{
		const double Px = MetresPerPixel();
		const double W = FMath::Max(0.22, Px * 2.5), S = FMath::Max(1.6, Px * 14.0);   // about 14 pixels across, 2.5 thick
		const auto Ring = [&](const FIntPoint& N, double Size, const FLinearColor& C)
		{
			const FVector2D P = NodeXY(N.X, N.Y);
			const double Z = GroundAt(P.X, P.Y) + 0.3;
			const FVector2D K[4] = { FVector2D(Size, 0.0), FVector2D(0.0, Size), FVector2D(-Size, 0.0), FVector2D(0.0, -Size) };
			for (int32 i = 0; i < 4; ++i) { Box(FVector(P.X + K[i].X, P.Y + K[i].Y, Z), FVector(P.X + K[(i + 1) & 3].X, P.Y + K[(i + 1) & 3].Y, Z), W, 0.14, C); }
		};
		if (State.bDragging)
		{
			Ring(StartNode, S, ColMarker);
			if (EndNode != StartNode) { Ring(EndNode, S * (State.bSnapped ? 1.25 : 0.85), State.bSnapped ? ColSnap : Faded(ColMarker, 0.6f)); }
		}
		else if (PlannedTo.X != MIN_int32)
		{
			Ring(PlannedTo, S * (State.bSnapped ? 1.25 : 1.0), State.bSnapped ? ColSnap : ColMarker);
		}
	}
	// Engine A (night 3): the road drag's handles, on tile middles: where it starts, where it would end (warm when drawn to a street).
	if ((State.Tool == EWbBuildTool::Road || State.Tool == EWbBuildTool::RoadStop) && (State.bPointerOnLand || State.bDragging) && !State.bLaying && PlannedTo.X != MIN_int32)
	{
		const double Px = MetresPerPixel();
		const double W = FMath::Max(0.22, Px * 2.5), S = FMath::Max(1.8, Px * 14.0);
		const auto TileRing = [&](const FIntPoint& T, double Size, const FLinearColor& C)
		{
			const FVector2D P0(T.X * 8.0 + 4.0, T.Y * 8.0 + 4.0);
			const double Z = GroundAt(P0.X, P0.Y) + 0.35;
			const FVector2D K[4] = { FVector2D(Size, 0.0), FVector2D(0.0, Size), FVector2D(-Size, 0.0), FVector2D(0.0, -Size) };
			for (int32 i = 0; i < 4; ++i) { Box(FVector(P0.X + K[i].X, P0.Y + K[i].Y, Z), FVector(P0.X + K[(i + 1) & 3].X, P0.Y + K[(i + 1) & 3].Y, Z), W, 0.14, C); }
		};
		if (State.Tool == EWbBuildTool::Road)
		{
			if (State.bDragging) { TileRing(StartTile, S, ColMarker); }
			if (!State.bDragging || PlannedTo != StartTile) { TileRing(PlannedTo, S * (State.bSnapped ? 1.25 : 1.0), State.bSnapped ? ColSnap : ColMarker); }
		}
	}
	// Engine A: while a plan is laid, each piece's rank on the route (TileRank for the arcs), and how far the front is.
	const bool bLayingNow = LayFront >= 0.0 && LayRank.Num() > 0;
	TMap<FIntPoint, int32> TileRank;
	if (bLayingNow && Plan.IsValid())
	{
		for (const TPair<int32, int32>& R : LayRank)
		{
			if (Plan->Plan.items.size() > size_t(R.Key)) { TileRank.Add(FIntPoint(Plan->Plan.items[R.Key].x, Plan->Plan.items[R.Key].y), R.Value); }
		}
	}
	const auto LaidOf = [&](int32 Rank) { return FMath::Clamp(LayFront - double(Rank), 0.0, 1.0); };
	if (!Plan.IsValid())
	{
		FlushGhost();
		return;
	}
	const wb::Plan& P = Plan->Plan;
	// Tiles of the plan that get a formation: earthworks are drawn round the lot, not between its tiles.
	TSet<FIntPoint> Formed;
	for (const wb::PlanItem& Item : P.items) { if (Item.what != wb::PlanWhat::Land && Item.what != wb::PlanWhat::Signal && Item.layer == wb::kLayerSurface && Item.action != wb::PlanAction::Remove) { Formed.Add(FIntPoint(Item.x, Item.y)); } }
	const wb::Map& Map = Plan->Snapshot->map->map;
	TSet<FIntPoint> PadDone;
	// rail (the decades): big curves (docs/core/api.md 8.1) are drawn as their arc, not the staircase of pieces under it:
	// the pieces on the arc's tiles keep their bed, the arc gets the rails (and a guideway's beam).
	TSet<FIntPoint> ArcTiles;
	{
		TMap<FIntPoint, double> TileZ;
		for (const wb::PlanItem& Item : P.items) { if (Item.what == wb::PlanWhat::Track && Item.action != wb::PlanAction::Remove) { TileZ.Add(FIntPoint(Item.x, Item.y), double(Item.level)); } }
		for (const wb::TrackCurve& C : P.curves)
		{
			std::vector<wb::present::Vec2> Pts;
			if (!FWbRailSim::CurveLine(Map, C, 1.0, Pts) || Pts.size() < 2) { continue; }
			// The arc's height from the plan's pieces under it: the tile's own, else the nearest piece's within a tile; where
			// neither is, between the heights before and after along the arc (never the ground: a guideway's arc fell to it
			// and back between its pieces).
			TArray<FVector> Arc;
			TArray<bool> Known;
			for (const wb::present::Vec2& Q : Pts)
			{
				const FIntPoint T(FMath::FloorToInt32(Q.x / 8.0), FMath::FloorToInt32(Q.y / 8.0));
				ArcTiles.Add(T);
				const double* Own = TileZ.Find(T);
				double Z = Own ? *Own : 0.0;
				bool bFound = Own != nullptr;
				double Best = 1e18;
				for (int32 OY = -1; !Own && OY <= 1; ++OY)
				{
					for (int32 OX = -1; OX <= 1; ++OX)
					{
						const double* Near = TileZ.Find(T + FIntPoint(OX, OY));
						const double D = FMath::Square(Q.x - (T.X + OX) * 8.0 - 4.0) + FMath::Square(Q.y - (T.Y + OY) * 8.0 - 4.0);
						if (Near && D < Best) { Best = D; Z = *Near; bFound = true; }
					}
				}
				Arc.Add(FVector(Q.x, Q.y, Z));
				Known.Add(bFound);
			}
			for (int32 i = 0; i < Arc.Num(); ++i)
			{
				if (Known[i]) { continue; }
				int32 Lo = i - 1, Hi = i + 1;
				while (Lo >= 0 && !Known[Lo]) { --Lo; }
				while (Hi < Arc.Num() && !Known[Hi]) { ++Hi; }
				Arc[i].Z = Lo >= 0 && Hi < Arc.Num() ? FMath::Lerp(Arc[Lo].Z, Arc[Hi].Z, double(i - Lo) / double(Hi - Lo))
					: Lo >= 0 ? Arc[Lo].Z : Hi < Arc.Num() ? Arc[Hi].Z : GroundAt(Arc[i].X, Arc[i].Y);
			}
			const FVector Up(0, 0, 1);
			const double Half = FMath::Max(0.7175, RailW * 1.6);
			for (int32 i = 0; i + 1 < Arc.Num(); ++i)
			{
				const FVector A = Arc[i], B = Arc[i + 1];
				const FVector Dir = (B - A).GetSafeNormal();
				const FVector Side(Dir.Y, -Dir.X, 0.0);
				// Engine A: being laid: the arc's rails come down (steel) as the front passes the piece under them.
				double ArcLaid = -1.0;
				if (bLayingNow)
				{
					const FIntPoint T(FMath::FloorToInt32((A.X + B.X) * 0.5 / 8.0), FMath::FloorToInt32((A.Y + B.Y) * 0.5 / 8.0));
					const int32* R = TileRank.Find(T);
					for (int32 OY = -1; !R && OY <= 1; ++OY) { for (int32 OX = -1; !R && OX <= 1; ++OX) { R = TileRank.Find(T + FIntPoint(OX, OY)); } }
					ArcLaid = R ? LaidOf(*R) : 0.0;
				}
				if (ArcLaid > 0.0)
				{
					if (C.layer == wb::kLayerGuide) { Box(A - Up * 0.97, B - Up * 0.97, 2.9, 1.94, Faded(ColBallast, 0.5f + 0.45f * float(ArcLaid))); }
					else { Box(A + Up * 0.12, B + Up * 0.12, BedW * (0.55 + 0.45 * ArcLaid), 0.22 * ArcLaid + 0.02, Faded(ColBallast, 0.35f + 0.6f * float(ArcLaid))); }
					const double Drop = (1.0 - FMath::Clamp(ArcLaid * 1.6 - 0.6, 0.0, 1.0)) * 1.2;
					Box(A + Side * Half + Up * (0.45 + Drop), B + Side * Half + Up * (0.45 + Drop), RailW, 0.11, ColSteel);
					Box(A - Side * Half + Up * (0.45 + Drop), B - Side * Half + Up * (0.45 + Drop), RailW, 0.11, ColSteel);
					if (ArcLaid < 1.0) { Box(A + Up * 0.6, B + Up * 0.6, BedW * 1.15, 0.06, Faded(ColHead, 0.9f * float(1.0 - ArcLaid))); }
					continue;
				}
				const FLinearColor ArcLine = State.bOk ? ColBuild : ColWarn;
				if (C.layer == wb::kLayerGuide) { Box(A - Up * 0.97, B - Up * 0.97, 2.9, 1.94, ColBridge); }
				else
				{
					// Engine A: the formation's faint edges along the arc, and a sleeper tick every two metres.
					const double EdgeOff = FMath::Max(1.4, BedW * 0.5), EW = FMath::Max(0.07, RailW * 0.55);
					Box(A + Side * EdgeOff + Up * 0.12, B + Side * EdgeOff + Up * 0.12, EW, 0.04, Faded(ArcLine, 0.38f));
					Box(A - Side * EdgeOff + Up * 0.12, B - Side * EdgeOff + Up * 0.12, EW, 0.04, Faded(ArcLine, 0.38f));
					if (RailW <= 0.45 && (i & 1) == 0) { Box(A - Side * 1.25 + Up * 0.2, A + Side * 1.25 + Up * 0.2, EW * 1.6, 0.05, Faded(ArcLine, 0.5f)); }
				}
				Box(A + Side * Half + Up * 0.45, B + Side * Half + Up * 0.45, RailW, 0.11, ArcLine);
				Box(A - Side * Half + Up * 0.45, B - Side * Half + Up * 0.45, RailW, 0.11, ArcLine);
			}
		}
	}
	// Engine A: the station's catchment while a platform is in hand: the core's reach (balance::kReachTiles, counted from
	// every platform tile, the larger of the two distances) as a soft line on the ground round the platform.
	if ((State.Tool == EWbBuildTool::Platform || State.Tool == EWbBuildTool::RoadStop || State.Tool == EWbBuildTool::Quay) && FWbTune::Get().F(TEXT("build.catchment"), 1.0f) > 0.5f && !State.bLaying)
	{
		int32 MinX = MAX_int32, MinY = MAX_int32, MaxX = MIN_int32, MaxY = MIN_int32;
		bool bBad = false;
		int32 ReachTiles = wb::balance::kReachTiles;   // a platform's; a road stop's is its part's (night 3)
		for (const wb::PlanItem& It : P.items)
		{
			if (It.what == wb::PlanWhat::RoadStop && It.piece != 0) { ReachTiles = wb::part_reach_tiles(It.piece); }
			else if (It.what == wb::PlanWhat::Quay) { ReachTiles = wb::part_reach_tiles(wb::kPartQuay); }
			else if (It.what != wb::PlanWhat::Platform) { continue; }
			MinX = FMath::Min(MinX, It.x); MaxX = FMath::Max(MaxX, It.x); MinY = FMath::Min(MinY, It.y); MaxY = FMath::Max(MaxY, It.y);
			bBad |= It.bad;
		}
		if (MinX <= MaxX && !bBad && State.bOk)   // a refused place draws no reach (a red frame over the view said nothing)
		{
			const int32 Reach = ReachTiles;
			const double X0 = (MinX - Reach) * 8.0, X1 = (MaxX + Reach + 1) * 8.0, Y0 = (MinY - Reach) * 8.0, Y1 = (MaxY + Reach + 1) * 8.0;
			const double Wd = FMath::Max(0.35, MetresPerPixel() * 2.5);
			const FLinearColor Col = bBad ? Faded(ColBad, 0.45f) : FLinearColor(0.55f, 0.86f, 1.0f, 0.55f);
			const auto Side = [&](const FVector2D& A, const FVector2D& B)
			{
				const int32 N = FMath::Max(1, FMath::RoundToInt32(FVector2D::Distance(A, B) / 8.0));
				for (int32 k = 0; k < N; ++k)
				{
					const FVector2D P0 = FMath::Lerp(A, B, double(k) / N), P1 = FMath::Lerp(A, B, double(k + 1) / N);
					Box(FVector(P0.X, P0.Y, GroundAt(P0.X, P0.Y) + 0.6), FVector(P1.X, P1.Y, GroundAt(P1.X, P1.Y) + 0.6), Wd, 0.12, Col);
				}
			};
			Side(FVector2D(X0, Y0), FVector2D(X1, Y0));
			Side(FVector2D(X1, Y0), FVector2D(X1, Y1));
			Side(FVector2D(X1, Y1), FVector2D(X0, Y1));
			Side(FVector2D(X0, Y1), FVector2D(X0, Y0));
		}
	}
	// Engine A (night 3): an airport in hand: its footprint on the ground, the runway (a bright outline and its dashed middle
	// line), the noise footprint the town will judge, and a mark over each house inside it.
	if (State.Tool == EWbBuildTool::Airport && Rail.IsValid() && Rail->GetRailSim() && Plan->Command.type == wb::CmdType::BuildAirport)
	{
		const std::vector<wb::AirportLayout>& Layouts = Rail->GetRailSim()->Content().airports;
		const wb::Command& Cm = Plan->Command;
		const int32 AX = Cm.a[0], AY = Cm.a[1], ARot = Cm.a[2], ALi = Cm.a[3];
		if (ALi >= 0 && ALi < int32(Layouts.size()))
		{
			const wb::AirportLayout& Lay = Layouts[size_t(ALi)];
			int32 W = 0, H = 0;
			wb::airport_extent(Lay, ARot, W, H);
			const double EWd = FMath::Max(0.14, MetresPerPixel() * 2.2);
			const FLinearColor Col = State.bOk ? ColBuild : ColBad;
			const auto Rect = [&](double X0r, double Y0r, double X1r, double Y1r, const FLinearColor& C, double Lift, double LineW)
			{
				const FVector2D Cn[4] = { FVector2D(X0r, Y0r), FVector2D(X1r, Y0r), FVector2D(X1r, Y1r), FVector2D(X0r, Y1r) };
				for (int32 i = 0; i < 4; ++i)
				{
					const FVector2D A2 = Cn[i], B2 = Cn[(i + 1) & 3];
					const int32 N = FMath::Max(1, FMath::RoundToInt32(FVector2D::Distance(A2, B2) / 8.0));
					for (int32 k = 0; k < N; ++k)
					{
						const FVector2D P0 = FMath::Lerp(A2, B2, double(k) / N), P1 = FMath::Lerp(A2, B2, double(k + 1) / N);
						Box(FVector(P0.X, P0.Y, GroundAt(P0.X, P0.Y) + Lift), FVector(P1.X, P1.Y, GroundAt(P1.X, P1.Y) + Lift), LineW, 0.08, C);
					}
				}
			};
			Rect(AX * 8.0, AY * 8.0, (AX + W) * 8.0, (AY + H) * 8.0, Faded(Col, 0.6f), 0.4, EWd);
			// The runway: its two corner tiles placed by the core's own rule, the rectangle round them.
			int32 RX0 = 0, RY0 = 0, RX1 = 0, RY1 = 0;
			wb::airport_to_map(Lay, ARot, Lay.rw_x0, Lay.rw_y0, RX0, RY0);
			wb::airport_to_map(Lay, ARot, Lay.rw_x0 + Lay.rw_w - 1, Lay.rw_y0 + Lay.rw_len - 1, RX1, RY1);
			const double Rx0 = (AX + FMath::Min(RX0, RX1)) * 8.0, Rx1 = (AX + FMath::Max(RX0, RX1) + 1) * 8.0;
			const double Ry0 = (AY + FMath::Min(RY0, RY1)) * 8.0, Ry1 = (AY + FMath::Max(RY0, RY1) + 1) * 8.0;
			const bool bAlongY = (Ry1 - Ry0) >= (Rx1 - Rx0);
			// A paved runway (from the 1930 airport on) as tarmac to be: a dark see-through strip under its outline, in
			// pieces along it so it lies on the ground; the airfield's is grass and keeps only its outline.
			if (Lay.year_from >= 1930 && State.bOk)
			{
				const double Wd = bAlongY ? Rx1 - Rx0 : Ry1 - Ry0, Ln = bAlongY ? Ry1 - Ry0 : Rx1 - Rx0;
				for (double T = 0.0; T < Ln - 0.01; T += 16.0)
				{
					const double T1 = FMath::Min(T + 16.0, Ln);
					const FVector2D P0 = bAlongY ? FVector2D(0.5 * (Rx0 + Rx1), Ry0 + T) : FVector2D(Rx0 + T, 0.5 * (Ry0 + Ry1));
					const FVector2D P1 = bAlongY ? FVector2D(0.5 * (Rx0 + Rx1), Ry0 + T1) : FVector2D(Rx0 + T1, 0.5 * (Ry0 + Ry1));
					Box(FVector(P0.X, P0.Y, GroundAt(P0.X, P0.Y) + 0.3), FVector(P1.X, P1.Y, GroundAt(P1.X, P1.Y) + 0.3), Wd, 0.01, FLinearColor(0.07f, 0.07f, 0.08f, 0.4f));
				}
			}
			Rect(Rx0, Ry0, Rx1, Ry1, Col, 0.6, EWd * 1.6);   // the runway's outline a little bolder than the footprint's
			const double Len = bAlongY ? Ry1 - Ry0 : Rx1 - Rx0;
			for (double T = 6.0; T + 6.0 < Len; T += 18.0)
			{
				const FVector2D P0 = bAlongY ? FVector2D(0.5 * (Rx0 + Rx1), Ry0 + T) : FVector2D(Rx0 + T, 0.5 * (Ry0 + Ry1));
				const FVector2D P1 = bAlongY ? FVector2D(0.5 * (Rx0 + Rx1), Ry0 + T + 9.0) : FVector2D(Rx0 + T + 9.0, 0.5 * (Ry0 + Ry1));
				Box(FVector(P0.X, P0.Y, GroundAt(P0.X, P0.Y) + 0.6), FVector(P1.X, P1.Y, GroundAt(P1.X, P1.Y) + 0.6), EWd * 1.4, 0.08, Faded(Col, 0.8f));
			}
			// The noise footprint, and the houses under it.
			const wb::Plan& AP = Plan->Plan;
			if (AP.noise[2] >= AP.noise[0] && AP.noise[3] >= AP.noise[1])
			{
				Rect(AP.noise[0] * 8.0, AP.noise[1] * 8.0, (AP.noise[2] + 1) * 8.0, (AP.noise[3] + 1) * 8.0, ColNoise, 0.8, EWd);
			}
			// Each house under the noise: a pin over its roof, as big on screen at any zoom (the ghost's glow makes amber
			// read white: the noise is a deeper orange).
			const double Pin = FMath::Max(1.6, MetresPerPixel() * 9.0);
			for (const wb::u32 Id : AP.noise_houses)
			{
				if (const wb::MapObject* O = Map.objects.get(Id))
				{
					const double HX = O->x_mm / 1000.0, HY = O->y_mm / 1000.0, HZ = GroundAt(HX, HY) + 9.0;
					Box(FVector(HX, HY, HZ), FVector(HX, HY, HZ + Pin * 3.0), Pin * 0.3, Pin * 0.3, ColNoise);
					Box(FVector(HX, HY, HZ + Pin * 3.0), FVector(HX, HY, HZ + Pin * 4.0), Pin, Pin, ColNoise);
				}
			}
		}
	}
	// Engine A (night 3): a removal by area (an airport): its footprint outlined in the remove colour, crossed corner to corner.
	if (Plan->Area.Max.X >= Plan->Area.Min.X)
	{
		const double EWd = FMath::Max(0.14, MetresPerPixel() * 2.2);
		const FLinearColor Col = State.bOk ? ColRemove : ColBad;
		const double AX0 = Plan->Area.Min.X * 8.0, AY0 = Plan->Area.Min.Y * 8.0, AX1 = (Plan->Area.Max.X + 1) * 8.0, AY1 = (Plan->Area.Max.Y + 1) * 8.0;
		const FVector2D Cn[4] = { FVector2D(AX0, AY0), FVector2D(AX1, AY0), FVector2D(AX1, AY1), FVector2D(AX0, AY1) };
		const auto Run = [&](const FVector2D& A2, const FVector2D& B2, const FLinearColor& C)
		{
			const int32 N = FMath::Max(1, FMath::RoundToInt32(FVector2D::Distance(A2, B2) / 8.0));
			for (int32 k = 0; k < N; ++k)
			{
				const FVector2D P0 = FMath::Lerp(A2, B2, double(k) / N), P1 = FMath::Lerp(A2, B2, double(k + 1) / N);
				Box(FVector(P0.X, P0.Y, GroundAt(P0.X, P0.Y) + 0.5), FVector(P1.X, P1.Y, GroundAt(P1.X, P1.Y) + 0.5), EWd, 0.08, C);
			}
		};
		for (int32 i = 0; i < 4; ++i) { Run(Cn[i], Cn[(i + 1) & 3], Col); }
		Run(Cn[0], Cn[2], Faded(Col, 0.45f));
		Run(Cn[1], Cn[3], Faded(Col, 0.45f));
	}
	for (int32 ItemIndex = 0; ItemIndex < int32(P.items.size()); ++ItemIndex)
	{
		const wb::PlanItem& Item = P.items[size_t(ItemIndex)];
		const double X0 = Item.x * 8.0, Y0 = Item.y * 8.0;
		const bool bRemove = Item.action == wb::PlanAction::Remove;
		const bool bKeep = Item.action == wb::PlanAction::Keep;
		// Engine A: how far this piece is laid (or lifted) while the plan goes down: -1 not being laid, 0 not yet, 1 done.
		const int32* LayRankOf = bLayingNow ? LayRank.Find(ItemIndex) : nullptr;
		const double Laid = LayRankOf ? LaidOf(*LayRankOf) : -1.0;
		FLinearColor Line = Item.bad ? ColBad : bRemove ? ColRemove : bKeep ? ColKeep : Item.layer == wb::kLayerTunnel ? ColTunnel : State.bOk ? ColBuild : ColWarn;
		if (Item.what == wb::PlanWhat::Canal || Item.what == wb::PlanWhat::Lock || Item.what == wb::PlanWhat::Quay || Item.what == wb::PlanWhat::Shipyard)
		{
			// Engine A (night 3): water. A canal tile: its water's edge outlined at the water's level, the water faint inside;
			// dug: the water comes up. A lock: its chamber walls along the way it climbs, gates where the run ends. A quay: the
			// tile outlined, its front (to the water) bright with bollards. A shipyard: outlined, its slip as an arrow to the water.
			static const FVector2D Out4[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };
			const FVector2D Cc(X0 + 4.0, Y0 + 4.0);
			const double EW = FMath::Max(0.09, RailW * 0.8);
			const FLinearColor WaterLine = Item.bad ? ColBad : bRemove ? ColRemove : State.bOk ? FLinearColor(0.55f, 0.85f, 1.0f, 0.9f) : ColWarn;
			const auto Outline = [&](double Inset, double Z, const FLinearColor& Col)
			{
				const FVector2D Q[4] = { FVector2D(X0 + Inset, Y0 + Inset), FVector2D(X0 + 8.0 - Inset, Y0 + Inset), FVector2D(X0 + 8.0 - Inset, Y0 + 8.0 - Inset), FVector2D(X0 + Inset, Y0 + 8.0 - Inset) };
				for (int32 i = 0; i < 4; ++i) { Box(FVector(Q[i].X, Q[i].Y, Z), FVector(Q[(i + 1) & 3].X, Q[(i + 1) & 3].Y, Z), EW, 0.06, Col); }
			};
			if (Item.what == wb::PlanWhat::Canal)
			{
				// The cut, not tiles: its copings as bright lines (1 m over the water) only where the canal ends at the
				// bank, the water faint and dark below them, so a run reads as one channel. Dug: dark water fills it
				// from the bed up behind the head.
				const double Z = double(Item.level);
				const double Cope = Z + 1.0;   // copings stand a metre over the water
				bool bOpen[4] = { false, false, false, false };
				for (int32 E = 0; E < 4; ++E)
				{
					const int32 NX = Item.x + int32(Out4[E].X), NY = Item.y + int32(Out4[E].Y);
					for (const wb::PlanItem& O : P.items)
					{
						if ((O.what == wb::PlanWhat::Canal || O.what == wb::PlanWhat::Lock) && O.x == NX && O.y == NY) { bOpen[E] = true; break; }
					}
					if (!bOpen[E] && IsWater(Map, NX, NY)) { bOpen[E] = true; }   // it joins water that is there
				}
				if (Laid > 0.0 && !bRemove)
				{
					const double Rise = FMath::Clamp(Laid * 1.3, 0.0, 1.0);
					const double WZ = Z - 1.6 * (1.0 - Rise);
					Box(FVector(X0, Cc.Y, WZ), FVector(X0 + 8.0, Cc.Y, WZ), 8.0, 0.02, FLinearColor(0.035f, 0.065f, 0.075f, 0.55f + 0.3f * float(Rise)));
					if (Laid < 1.0) { Box(FVector(X0, Cc.Y, Cope + 0.3), FVector(X0 + 8.0, Cc.Y, Cope + 0.3), 8.0, 0.3, Faded(ColHead, 0.45f * float(1.0 - Laid))); }
					continue;
				}
				Box(FVector(X0, Cc.Y, Z), FVector(X0 + 8.0, Cc.Y, Z), 8.0, 0.01, FLinearColor(0.04f, 0.075f, 0.09f, 0.32f));
				for (int32 E = 0; E < 4; ++E)
				{
					if (bOpen[E]) { continue; }
					const FVector2D Mid = Cc + Out4[E] * 3.6, Along(-Out4[E].Y, Out4[E].X);
					const FVector2D A2 = Mid - Along * 4.0, B2 = Mid + Along * 4.0;
					Box(FVector(A2.X, A2.Y, Cope), FVector(B2.X, B2.Y, Cope), EW, 0.05, WaterLine);
				}
				// Ripple ticks across the channel, one a tile, faint: the flow line of the cut.
				const bool bNS = bOpen[0] || bOpen[2];
				const FVector2D T0 = bNS ? FVector2D(X0 + 2.5, Cc.Y) : FVector2D(Cc.X, Y0 + 2.5), T1 = bNS ? FVector2D(X0 + 5.5, Cc.Y) : FVector2D(Cc.X, Y0 + 5.5);
				Box(FVector(T0.X, T0.Y, Z + 0.05), FVector(T1.X, T1.Y, Z + 0.05), EW * 0.7, 0.03, Faded(WaterLine, 0.35f));
				continue;
			}
			if (Item.what == wb::PlanWhat::Lock)
			{
				const int32 Up = int32(Item.piece) & 3;
				const bool bNS = Up == 0 || Up == 2;
				const double Top = double(Item.level) + double(Item.rail) + 0.6;
				if (Laid > 0.0 && !bRemove)
				{
					const double H = (double(Item.rail) + 1.5) * FMath::Clamp(Laid * 1.2, 0.05, 1.0);
					for (int32 S2 = -1; S2 <= 1; S2 += 2)
					{
						const FVector A2 = bNS ? FVector(Cc.X + 3.0 * S2, Y0, Item.level + H * 0.5) : FVector(X0, Cc.Y + 3.0 * S2, Item.level + H * 0.5);
						const FVector B2 = bNS ? FVector(Cc.X + 3.0 * S2, Y0 + 8.0, Item.level + H * 0.5) : FVector(X0 + 8.0, Cc.Y + 3.0 * S2, Item.level + H * 0.5);
						Box(A2, B2, 1.2, H, Faded(ColPlatform, 0.85f));
					}
					continue;
				}
				for (int32 S2 = -1; S2 <= 1; S2 += 2)
				{
					const FVector A2 = bNS ? FVector(Cc.X + 3.0 * S2, Y0, Top) : FVector(X0, Cc.Y + 3.0 * S2, Top);
					const FVector B2 = bNS ? FVector(Cc.X + 3.0 * S2, Y0 + 8.0, Top) : FVector(X0 + 8.0, Cc.Y + 3.0 * S2, Top);
					Box(A2, B2, EW * 1.4, 0.08, WaterLine);
				}
				// The gates: across the chamber where the next tile along is not part of this lock.
				for (int32 End = 0; End < 2; ++End)
				{
					const int32 NX = bNS ? Item.x : Item.x + (End == 0 ? -1 : 1), NY = bNS ? Item.y + (End == 0 ? -1 : 1) : Item.y;
					bool bNext = false;
					for (const wb::PlanItem& O : P.items) { if (O.what == wb::PlanWhat::Lock && O.x == NX && O.y == NY) { bNext = true; break; } }
					if (bNext) { continue; }
					const double At = End == 0 ? 0.0 : 8.0;
					const FVector A2 = bNS ? FVector(Cc.X - 3.0, Y0 + At, Top) : FVector(X0 + At, Cc.Y - 3.0, Top);
					const FVector B2 = bNS ? FVector(Cc.X + 3.0, Y0 + At, Top) : FVector(X0 + At, Cc.Y + 3.0, Top);
					Box(A2, B2, EW * 2.0, 0.1, ColSnap);
				}
				continue;
			}
			// A quay or a shipyard: piece = the edge facing the water.
			const int32 Face = int32(Item.piece) & 3;
			const double Z = GroundAt(Cc.X, Cc.Y) + 0.3;
			if (Laid > 0.0 && !bRemove)
			{
				const double H = (Item.what == wb::PlanWhat::Shipyard ? 5.0 : 1.2) * FMath::Clamp(Laid * 1.2, 0.05, 1.0);
				Box(FVector(X0 + 0.5, Cc.Y, Z + H * 0.5 - 0.3), FVector(X0 + 7.5, Cc.Y, Z + H * 0.5 - 0.3), 7.0, H, Faded(ColPlatform, 0.55f + 0.4f * float(Laid)));
				continue;
			}
			Outline(0.4, Z, Faded(WaterLine, 0.7f));
			const FVector2D D = Out4[Face], L(-D.Y, D.X);
			if (Item.what == wb::PlanWhat::Quay)
			{
				const FVector2D F0 = Cc + D * 3.8 - L * 4.0, F1 = Cc + D * 3.8 + L * 4.0;
				Box(FVector(F0.X, F0.Y, Z + 0.1), FVector(F1.X, F1.Y, Z + 0.1), EW * 2.0, 0.1, WaterLine);
				for (int32 k = -1; k <= 1; ++k)
				{
					const FVector2D Bp = Cc + D * 3.3 + L * (2.6 * k);
					Box(FVector(Bp.X, Bp.Y, Z), FVector(Bp.X, Bp.Y, Z + 0.7), 0.35, 0.35, ColMarker);
				}
			}
			else
			{
				const FVector2D Tip = Cc + D * 8.5;
				const double Wd = FMath::Max(0.45, MetresPerPixel() * 3.0);
				const FLinearColor Ac = Item.bad ? ColBad : ColSnap;
				Box(FVector(Cc.X + D.X * 3.0, Cc.Y + D.Y * 3.0, Z + 0.2), FVector(Tip.X, Tip.Y, Z + 0.2), Wd, 0.12, Ac);
				for (int32 S2 = -1; S2 <= 1; S2 += 2) { const FVector2D Arm = Tip - D * 2.4 + L * (2.4 * S2); Box(FVector(Arm.X, Arm.Y, Z + 0.2), FVector(Tip.X, Tip.Y, Z + 0.2), Wd, 0.12, Ac); }
			}
			continue;
		}
		if (Item.what == wb::PlanWhat::Road)
		{
			// Engine A (night 3): a road tile: each arm it gains as its two kerbs and a dashed middle line from the tile's middle
			// to its edge; the arms already there faint, so a junction shows its whole shape, with a ring where three or more
			// meet. Laid: the asphalt goes down behind a short head. Taken up: the arms fade.
			const FVector2D C(X0 + 4.0, Y0 + 4.0);
			// A deck (docs/core/api.md 20.4b): the road at the deck's level, its parapets as lines and a pier as two thin
			// posts down to the water every other tile.
			const bool bDeck = Item.layer == wb::kLayerBridge;
			const double Z = bDeck ? double(Item.level) + 0.2 : GroundAt(C.X, C.Y) + 0.2;
			const uint8 Had = Map.has_tile(Item.x, Item.y) ? wb::road_edges(Map.tile(Item.x, Item.y).road) : 0;
			const uint8 Arms = bKeep ? 0 : uint8(Item.piece & 15);
			const double HalfW = bDeck ? 2.2 : State.RoadClass >= wb::kRoadMain ? 3.4 : 2.7;
			const double EW = FMath::Max(0.09, RailW * 0.8);
			if (bDeck && !(Laid > 0.0 && !bRemove))
			{
				const bool bAlongX = ((Arms | Had) & (2 | 8)) != 0;
				const FVector2D Al = bAlongX ? FVector2D(1, 0) : FVector2D(0, 1), Sd(-Al.Y, Al.X);
				const FLinearColor DeckCol = bRemove ? ColRemove : Item.bad ? ColBad : State.bOk ? ColBuild : ColWarn;
				for (int32 S2 = -1; S2 <= 1; S2 += 2)
				{
					const FVector2D A2 = C - Al * 4.0 + Sd * (2.9 * S2), B2 = C + Al * 4.0 + Sd * (2.9 * S2);
					Box(FVector(A2.X, A2.Y, Z + 0.9), FVector(B2.X, B2.Y, Z + 0.9), EW, 0.05, Faded(DeckCol, 0.8f));   // parapet top
					Box(FVector(A2.X, A2.Y, Z - 0.5), FVector(B2.X, B2.Y, Z - 0.5), EW, 0.05, Faded(DeckCol, 0.4f));   // the deck's edge
				}
				if (((Item.x + Item.y) & 1) == 0)
				{
					double Foot = GroundAt(C.X, C.Y);
					if (Map.has_tile(Item.x, Item.y) && Map.tile(Item.x, Item.y).water_level != wb::kNoWater) { Foot = FMath::Max(Foot, double(Map.tile(Item.x, Item.y).water_level)); }
					if (Z - 0.7 - Foot > 0.5)
					{
						for (int32 S3 = -1; S3 <= 1; S3 += 2)
						{
							const FVector2D Pp = C + Sd * (1.8 * S3);
							Box(FVector(Pp.X, Pp.Y, Foot), FVector(Pp.X, Pp.Y, Z - 0.7), EW * 2.0, EW * 2.0, Faded(DeckCol, 0.55f));
						}
					}
				}
			}
			static const FVector2D Dir4[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };
			const FLinearColor Asphalt(0.17f, 0.17f, 0.18f, 0.95f);
			for (int32 E = 0; E < 4; ++E)
			{
				const bool bNew = (Arms & (1 << E)) != 0, bOld = (Had & (1 << E)) != 0;
				if (!bNew && !bOld) { continue; }
				const FVector2D D = Dir4[E], L(-D.Y, D.X);
				const FVector2D P0 = C, P1 = C + D * 4.0;
				if (bNew && Laid > 0.0 && !bRemove)
				{
					const double W = HalfW * 2.0 * (0.4 + 0.6 * FMath::Clamp(Laid * 1.5, 0.0, 1.0));
					Box(FVector(P0.X, P0.Y, Z), FVector(P1.X, P1.Y, Z), W, 0.08, Asphalt);
					if (Laid < 1.0) { const FVector2D H = FMath::Lerp(P0, P1, Laid); Box(FVector(H.X - D.X * 0.6, H.Y - D.Y * 0.6, Z + 0.5), FVector(H.X + D.X * 0.6, H.Y + D.Y * 0.6, Z + 0.5), HalfW * 2.3, 0.7, Faded(ColHead, 0.9f)); }
					continue;
				}
				if (bNew && Laid > 0.0 && bRemove) { if (Laid >= 1.0) { continue; } }
				const FLinearColor Col = bNew ? (Laid > 0.0 ? Faded(Line, float(1.0 - Laid)) : Line) : Faded(ColKeep, 0.5f);
				for (int32 S2 = -1; S2 <= 1; S2 += 2)
				{
					Box(FVector(P0.X + L.X * HalfW * S2, P0.Y + L.Y * HalfW * S2, Z), FVector(P1.X + L.X * HalfW * S2, P1.Y + L.Y * HalfW * S2, Z), EW, 0.05, bNew ? Col : Faded(Col, 0.4f));
				}
				if (bNew) { const FVector2D M0 = FMath::Lerp(P0, P1, 0.15), M1 = FMath::Lerp(P0, P1, 0.55); Box(FVector(M0.X, M0.Y, Z), FVector(M1.X, M1.Y, Z), EW * 0.9, 0.05, Faded(Col, 0.7f)); }
			}
			if (FMath::CountBits(uint32(Had | Arms)) >= 3 && Arms != 0 && Laid <= 0.0)
			{
				const double S3 = FMath::Max(1.6, MetresPerPixel() * 12.0);
				const FVector2D K[4] = { FVector2D(S3, 0.0), FVector2D(0.0, S3), FVector2D(-S3, 0.0), FVector2D(0.0, -S3) };
				for (int32 i = 0; i < 4; ++i) { Box(FVector(C.X + K[i].X, C.Y + K[i].Y, Z + 0.1), FVector(C.X + K[(i + 1) & 3].X, C.Y + K[(i + 1) & 3].Y, Z + 0.1), EW * 1.4, 0.06, ColSnap); }
			}
			continue;
		}
		if (Item.what == wb::PlanWhat::RoadStop)
		{
			// Engine A (night 3): a stop, a bay or a road depot (piece 0): its footprint outlined, a stop's two standing places
			// along the kerbs, a bay's or a depot's door as an arrow out to the road. Built: it rises.
			const uint8 Kind = Item.piece;
			const int32 Rot = int32(Item.level) & 3;
			const double Z = GroundAt(X0 + 4.0, Y0 + 4.0) + 0.25;
			const FLinearColor Col = Item.bad ? ColBad : bRemove ? ColRemove : State.bOk ? FLinearColor(0.96f, 0.96f, 0.90f, 0.9f) : ColWarn;
			const double EW = FMath::Max(0.09, RailW * 0.8);
			if (Laid > 0.0 && !bRemove)
			{
				const double H = (Kind == 0 ? 5.0 : 3.0) * FMath::Clamp(Laid * 1.2, 0.05, 1.0);
				Box(FVector(X0 + 0.8, Y0 + 4.0, Z + H * 0.5), FVector(X0 + 7.2, Y0 + 4.0, Z + H * 0.5), 6.4, H, Faded(ColPlatform, 0.55f + 0.4f * float(Laid)));
				if (Laid < 1.0) { Box(FVector(X0 + 0.4, Y0 + 4.0, Z + 0.3), FVector(X0 + 7.6, Y0 + 4.0, Z + 0.3), 7.2, 0.5, Faded(ColHead, 0.8f * float(1.0 - Laid))); }
				continue;
			}
			const FVector2D Q[4] = { FVector2D(X0 + 0.6, Y0 + 0.6), FVector2D(X0 + 7.4, Y0 + 0.6), FVector2D(X0 + 7.4, Y0 + 7.4), FVector2D(X0 + 0.6, Y0 + 7.4) };
			for (int32 i = 0; i < 4; ++i) { Box(FVector(Q[i].X, Q[i].Y, Z), FVector(Q[(i + 1) & 3].X, Q[(i + 1) & 3].Y, Z), EW, 0.06, Faded(Col, 0.75f)); }
			if (wb::part_is_drive_through(Kind))
			{
				// The road runs north-south or east-west through it; a place at each kerb.
				const uint8 Ed = Map.has_tile(Item.x, Item.y) ? wb::road_edges(Map.tile(Item.x, Item.y).road) : 0;
				const bool bNS = (Ed & 5) != 0;
				// Each place outlined where a vehicle stands (a filled slab read as an editor's block), and the stop's post
				// with its sign at the kerb beside it.
				for (int32 S2 = -1; S2 <= 1; S2 += 2)
				{
					const double In = 2.0 * S2 - 1.1, Outer = 2.0 * S2 + 1.1;
					const FVector2D Place[4] = {
						bNS ? FVector2D(X0 + 4.0 + In, Y0 + 1.2) : FVector2D(X0 + 1.2, Y0 + 4.0 + In),
						bNS ? FVector2D(X0 + 4.0 + In, Y0 + 6.8) : FVector2D(X0 + 6.8, Y0 + 4.0 + In),
						bNS ? FVector2D(X0 + 4.0 + Outer, Y0 + 6.8) : FVector2D(X0 + 6.8, Y0 + 4.0 + Outer),
						bNS ? FVector2D(X0 + 4.0 + Outer, Y0 + 1.2) : FVector2D(X0 + 1.2, Y0 + 4.0 + Outer) };
					for (int32 i = 0; i < 4; ++i) { Box(FVector(Place[i].X, Place[i].Y, Z + 0.05), FVector(Place[(i + 1) & 3].X, Place[(i + 1) & 3].Y, Z + 0.05), EW * 0.8, 0.04, Faded(Col, 0.55f)); }
					const FVector2D Post = bNS ? FVector2D(X0 + 4.0 + 3.6 * S2, Y0 + 1.6) : FVector2D(X0 + 1.6, Y0 + 4.0 + 3.6 * S2);
					Box(FVector(Post.X, Post.Y, Z), FVector(Post.X, Post.Y, Z + 2.6), EW * 1.2, EW * 1.2, Faded(Col, 0.8f));
					Box(FVector(Post.X, Post.Y, Z + 2.3), FVector(Post.X, Post.Y, Z + 2.9), 0.6, 0.6, Faded(Col, 0.8f));
				}
			}
			else
			{
				static const FVector2D Out4[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };
				const FVector2D Cc(X0 + 4.0, Y0 + 4.0), D = Out4[Rot], L(-D.Y, D.X);
				const FVector2D Tip = Cc + D * 8.5;
				const double Wd = FMath::Max(0.45, MetresPerPixel() * 3.0);
				const FLinearColor Ac = Item.bad ? ColBad : ColSnap;
				Box(FVector(Cc.X + D.X * 3.0, Cc.Y + D.Y * 3.0, Z + 0.2), FVector(Tip.X, Tip.Y, Z + 0.2), Wd, 0.12, Ac);
				for (int32 S2 = -1; S2 <= 1; S2 += 2) { const FVector2D Arm = Tip - D * 2.4 + L * (2.4 * S2); Box(FVector(Arm.X, Arm.Y, Z + 0.2), FVector(Tip.X, Tip.Y, Z + 0.2), Wd, 0.12, Ac); }
			}
			continue;
		}
		if (Item.what == wb::PlanWhat::Rail && Map.has_tile(Item.x, Item.y))
		{
			// rail (the decades): a converted tile: its pieces in the kind's colour (wires blue-white with the contact
			// wire's line above, high speed amber, back to plain orange); red where the plan says no.
			const wb::Tile& Under = Map.tile(Item.x, Item.y);
			FLinearColor Kind = Item.bad ? ColBad : Item.rail == wb::kRailPlain ? ColRemove : Item.rail == wb::kRailHighSpeed ? FLinearColor(0.98f, 0.78f, 0.30f, 0.95f) : ColBuild;
			if (Laid >= 0.0) { Kind.A = float(0.25 + 0.75 * Laid); }   // Engine A: converted as the front passes
			for (int32 Pc = 0; Pc < wb::kPieceCount; ++Pc)
			{
				if (Item.layer == wb::kLayerSurface && (Under.track & wb::piece_bit(wb::Piece(Pc))) == 0) { continue; }
				const wb::Edge EA = wb::kPieceEndA[Pc], EB = wb::kPieceEndB[Pc];
				const double ZA = Under.formation != 0 ? wb::formation_edge_mm(Under.formation, Under.formation_level, EA) / 1000.0 : GroundAt(X0 + wb::kEdgeHx[EA] * 4.0, Y0 + wb::kEdgeHy[EA] * 4.0);
				const double ZB = Under.formation != 0 ? wb::formation_edge_mm(Under.formation, Under.formation_level, EB) / 1000.0 : GroundAt(X0 + wb::kEdgeHx[EB] * 4.0, Y0 + wb::kEdgeHy[EB] * 4.0);
				const FVector A(X0 + wb::kEdgeHx[EA] * 4.0, Y0 + wb::kEdgeHy[EA] * 4.0, ZA), B(X0 + wb::kEdgeHx[EB] * 4.0, Y0 + wb::kEdgeHy[EB] * 4.0, ZB);
				Box(A + FVector(0, 0, 0.5), B + FVector(0, 0, 0.5), BedW * 0.8, 0.08, Faded(Kind, 0.55f));
				if (Item.rail != wb::kRailPlain) { Box(A + FVector(0, 0, 5.6), B + FVector(0, 0, 5.6), RailW * 1.5, RailW * 1.5, Kind); }
				if (Item.layer != wb::kLayerSurface) { break; }   // a bridge or tunnel layer: one line is enough
			}
			continue;
		}
		if ((Item.what == wb::PlanWhat::Track || Item.what == wb::PlanWhat::Platform) && Item.piece < wb::kPieceCount)
		{
			const wb::Edge EA = wb::kPieceEndA[Item.piece], EB = wb::kPieceEndB[Item.piece];
			const double ZA = Item.layer == wb::kLayerSurface ? wb::formation_edge_mm(Item.formation, Item.level, EA) / 1000.0 : Item.level;
			const double ZB = Item.layer == wb::kLayerSurface ? wb::formation_edge_mm(Item.formation, Item.level, EB) / 1000.0 : Item.level;
			const FVector A(X0 + wb::kEdgeHx[EA] * 4.0, Y0 + wb::kEdgeHy[EA] * 4.0, ZA), B(X0 + wb::kEdgeHx[EB] * 4.0, Y0 + wb::kEdgeHy[EB] * 4.0, ZB);
			const FVector Dir = (B - A).GetSafeNormal();
			const FVector Side(Dir.Y, -Dir.X, 0.0);
			const FVector Up(0, 0, 1);
			const bool bOnArc = ArcTiles.Contains(FIntPoint(Item.x, Item.y));   // rail (the decades): the arc draws it
			if (Laid > 0.0)
			{
				// Engine A: the construction. Laid: the ballast bed spreads and settles, then the rails come down on it,
				// a warm front glowing where the work is. Taken up: the rails rise and fade, and the piece is gone.
				const double Half2 = FMath::Max(0.7175, RailW * 1.6);
				if (Item.what == wb::PlanWhat::Platform && !bRemove)
				{
					// A platform: its slabs rise out of the ground either side of the track, which goes down first.
					const bool bNS = Item.piece == wb::kPieceNS;
					const double Rise = FMath::Clamp(Laid * 1.4, 0.0, 1.0);
					const double Zt = Item.level + 0.5 - (1.0 - Rise) * 1.2;
					for (int32 S2 = -1; S2 <= 1; S2 += 2)
					{
						const FVector PA = bNS ? FVector(X0 + 4.0 + S2 * 2.9, Y0, Zt) : FVector(X0, Y0 + 4.0 + S2 * 2.9, Zt);
						const FVector PB = bNS ? FVector(X0 + 4.0 + S2 * 2.9, Y0 + 8.0, Zt) : FVector(X0 + 8.0, Y0 + 4.0 + S2 * 2.9, Zt);
						Box(PA, PB, 2.2, 1.0, Faded(ColPlatform, 0.5f + 0.45f * float(Rise)));
					}
					Box(A + Up * 0.12, B + Up * 0.12, BedW, 0.22, ColBallast);
					Box(A + Side * Half2 + Up * 0.45, B + Side * Half2 + Up * 0.45, RailW, 0.11, ColSteel);
					Box(A - Side * Half2 + Up * 0.45, B - Side * Half2 + Up * 0.45, RailW, 0.11, ColSteel);
					if (Laid < 1.0) { Box(A + Up * 1.4, B + Up * 1.4, 8.0, 0.9, Faded(ColHead, 0.7f * float(1.0 - Laid))); }
					continue;
				}
				if (bRemove)
				{
					if (Laid < 1.0)
					{
						const double Lift = Laid * 1.6;
						const FLinearColor Col = Faded(ColRemove, 0.9f * float(1.0 - Laid));
						Box(A + Side * Half2 + Up * (0.45 + Lift), B + Side * Half2 + Up * (0.45 + Lift), RailW, 0.11, Col);
						Box(A - Side * Half2 + Up * (0.45 + Lift), B - Side * Half2 + Up * (0.45 + Lift), RailW, 0.11, Col);
					}
					continue;
				}
				const double Bed = FMath::Clamp(Laid * 1.6, 0.0, 1.0), Rails = FMath::Clamp(Laid * 1.6 - 0.6, 0.0, 1.0);
				const double Sleepers = FMath::Clamp(Laid * 1.6 - 0.25, 0.0, 1.0);
				if (Item.layer == wb::kLayerGuide) { Box(A - Up * 0.97, B - Up * 0.97, 2.9, 1.94, Faded(ColBallast, 0.5f + 0.45f * float(Bed))); }
				else
				{
					Box(A + Up * 0.12, B + Up * 0.12, BedW * (0.55 + 0.45 * Bed), 0.22 * Bed + 0.02, Faded(ColBallast, 0.35f + 0.6f * float(Bed)));
					// The sleepers, one after another along the piece (only where they are big enough to see).
					if (Sleepers > 0.0 && RailW <= 0.35)
					{
						const int32 N = FMath::Max(1, FMath::RoundToInt32(FVector::Dist2D(A, B) / 0.65));
						const int32 Shown = FMath::RoundToInt32(N * Sleepers);
						for (int32 k = 0; k < Shown; ++k)
						{
							const FVector Pk = A + (B - A) * ((k + 0.5) / N) + Up * 0.3;
							Box(Pk - Side * 1.3, Pk + Side * 1.3, 0.26, 0.14, ColSleeper);
						}
					}
				}
				if (Rails > 0.0 && !bOnArc)
				{
					const double Drop = (1.0 - Rails) * 1.2;
					Box(A + Side * Half2 + Up * (0.45 + Drop), B + Side * Half2 + Up * (0.45 + Drop), RailW, 0.11, ColSteel);
					Box(A - Side * Half2 + Up * (0.45 + Drop), B - Side * Half2 + Up * (0.45 + Drop), RailW, 0.11, ColSteel);
				}
				if (Laid < 1.0)
				{
					// The front: a short bright head where the work is, running along the piece.
					const FVector H = A + (B - A) * Laid;
					const FVector Hd = (B - A).GetSafeNormal() * 0.7;
					Box(H - Hd + Up * 0.7, H + Hd + Up * 0.7, BedW * 1.3, 0.8, Faded(ColHead, 0.9f));
				}
				continue;
			}
			if (Item.layer == wb::kLayerGuide && !bRemove && !bKeep)
			{
				// rail (the decades): the elevated guideway: its beam under the running surface, and a pylon down to the
				// ground where the plan stands one (bridge_kind 1).
				// Engine A: as outlines like the track: the beam's two top edges and its belly line, a pylon as a thin post.
				const FLinearColor BeamCol = Item.bad ? ColBad : Faded(Line, 0.75f);
				const double EWb = FMath::Max(0.08, RailW * 0.7);
				if (!bOnArc || Item.bad)
				{
					Box(A + Side * 1.45 - Up * 0.05, B + Side * 1.45 - Up * 0.05, EWb, 0.05, BeamCol);
					Box(A - Side * 1.45 - Up * 0.05, B - Side * 1.45 - Up * 0.05, EWb, 0.05, BeamCol);
					Box(A - Up * 1.94, B - Up * 1.94, EWb, 0.05, Faded(BeamCol, 0.45f));
				}
				if (Item.bridge_kind == 1)
				{
					const FVector Mid = (A + B) * 0.5;
					const double Foot = GroundAt(Mid.X, Mid.Y);
					if (Mid.Z - 1.94 - Foot > 0.5) { Box(FVector(Mid.X, Mid.Y, Foot), FVector(Mid.X, Mid.Y, Mid.Z - 1.94), EWb * 2.2, EWb * 2.2, Faded(BeamCol, 0.7f)); }
				}
			}
			else if (Item.layer == wb::kLayerBridge && !bRemove && !bKeep)
			{
				// A deck (Engine A: its two edges, as outlines), and under every other tile a pier down to the land or the water.
				const FLinearColor DeckCol = Item.bad ? ColBad : Faded(Line, 0.75f);
				const double EWd = FMath::Max(0.08, RailW * 0.7);
				Box(A + Side * 2.3 - Up * 0.1, B + Side * 2.3 - Up * 0.1, EWd, 0.06, DeckCol);
				Box(A - Side * 2.3 - Up * 0.1, B - Side * 2.3 - Up * 0.1, EWd, 0.06, DeckCol);
				if (((Item.x + Item.y) & 1) == 0)
				{
					const FVector Mid = (A + B) * 0.5;
					double Foot = GroundAt(Mid.X, Mid.Y);
					if (Map.has_tile(Item.x, Item.y) && Map.tile(Item.x, Item.y).water_level != wb::kNoWater) { Foot = FMath::Max(Foot, double(Map.tile(Item.x, Item.y).water_level)); }
					if (Mid.Z - 0.4 - Foot > 1.0)
					{
						// The pier as two thin posts under the deck's edges.
						for (int32 S3 = -1; S3 <= 1; S3 += 2)
						{
							const FVector Pp = Mid + Side * (1.6 * S3);
							Box(FVector(Pp.X, Pp.Y, Foot), FVector(Pp.X, Pp.Y, Mid.Z - 0.4), EWd * 2.0, EWd * 2.0, Faded(DeckCol, 0.6f));
						}
					}
				}
			}
			else if (!bKeep && !bOnArc)
			{
				// Engine A: the formation as two faint edges with sleeper ticks across, not a slab.
				const double EdgeOff = FMath::Max(1.4, BedW * 0.5), EW = FMath::Max(0.07, RailW * 0.55);
				const FLinearColor Faint = Faded(Line, 0.38f);
				Box(A + Side * EdgeOff + Up * 0.12, B + Side * EdgeOff + Up * 0.12, EW, 0.04, Faint);
				Box(A - Side * EdgeOff + Up * 0.12, B - Side * EdgeOff + Up * 0.12, EW, 0.04, Faint);
				if (RailW <= 0.45)
				{
					const int32 N = FMath::Max(1, FMath::RoundToInt32(FVector::Dist2D(A, B) / 1.6));
					for (int32 k = 0; k < N; ++k)
					{
						const FVector Pk = A + (B - A) * ((k + 0.5) / N) + Up * 0.2;
						Box(Pk - Side * 1.25, Pk + Side * 1.25, EW * 1.6, 0.05, Faded(Line, 0.5f));
					}
				}
			}
			const double Half = FMath::Max(0.7175, RailW * 1.6);
			if (!bOnArc || Item.bad || bRemove)
			{
				Box(A + Side * Half + Up * 0.45, B + Side * Half + Up * 0.45, RailW, 0.11, Line);
				Box(A - Side * Half + Up * 0.45, B - Side * Half + Up * 0.45, RailW, 0.11, Line);
			}
		}
		if (Item.what == wb::PlanWhat::Platform)
		{
			// A platform tile is its track (drawn above) and a platform either side of it (the core builds both sides). Engine A:
			// drawn as outlines: the platform's edge along the track bright (where people will stand), its back edge faint,
			// and the ends of the run closed.
			const bool bNS = Item.piece == wb::kPieceNS;
			const double Z = Item.level + 1.0;
			const FLinearColor Edge = Item.bad ? ColBad : bRemove ? ColRemove : State.bOk ? FLinearColor(0.96f, 0.96f, 0.90f, 0.9f) : ColWarn;
			const double EW = FMath::Max(0.09, RailW * 0.8);
			const auto Along = [&](double Off, const FLinearColor& C)
			{
				const FVector PA = bNS ? FVector(X0 + 4.0 + Off, Y0, Z) : FVector(X0, Y0 + 4.0 + Off, Z);
				const FVector PB = bNS ? FVector(X0 + 4.0 + Off, Y0 + 8.0, Z) : FVector(X0 + 8.0, Y0 + 4.0 + Off, Z);
				Box(PA, PB, EW, 0.06, C);
			};
			for (int32 S = -1; S <= 1; S += 2)
			{
				Along(S * 1.8, Edge);                    // the coping, by the track
				Along(S * 4.0, Faded(Edge, 0.4f));       // the back of the platform
				// The run's ends: where the next tile along is not a platform tile of this plan, close the outline.
				for (int32 End = 0; End < 2; ++End)
				{
					const int32 NX = bNS ? Item.x : Item.x + (End == 0 ? -1 : 1), NY = bNS ? Item.y + (End == 0 ? -1 : 1) : Item.y;
					bool bNext = false;
					for (const wb::PlanItem& O : P.items) { if (O.what == wb::PlanWhat::Platform && O.x == NX && O.y == NY) { bNext = true; break; } }
					if (bNext) { continue; }
					const double At = End == 0 ? 0.0 : 8.0;
					const FVector PA = bNS ? FVector(X0 + 4.0 + S * 1.8, Y0 + At, Z) : FVector(X0 + At, Y0 + 4.0 + S * 1.8, Z);
					const FVector PB = bNS ? FVector(X0 + 4.0 + S * 4.0, Y0 + At, Z) : FVector(X0 + At, Y0 + 4.0 + S * 4.0, Z);
					Box(PA, PB, EW, 0.06, Faded(Edge, 0.7f));
				}
			}
			// The shelter's footprint on the run's middle tile, at the back of each platform, and its eaves faint above.
			if (!bRemove && Laid <= 0.0)
			{
				int32 Lo = MAX_int32, Hi = MIN_int32;
				for (const wb::PlanItem& O : P.items)
				{
					if (O.what != wb::PlanWhat::Platform || (bNS ? O.x != Item.x : O.y != Item.y)) { continue; }
					Lo = FMath::Min(Lo, bNS ? int32(O.y) : int32(O.x));
					Hi = FMath::Max(Hi, bNS ? int32(O.y) : int32(O.x));
				}
				if ((bNS ? Item.y : Item.x) == (Lo + Hi) / 2)
				{
					for (int32 S = -1; S <= 1; S += 2)
					{
						for (const double Zs : { Z + 0.05, Z + 2.8 })
						{
							const double In = 2.5, Out = 3.7;
							const FVector2D Q[4] = {
								bNS ? FVector2D(X0 + 4.0 + S * In, Y0 + 1.0) : FVector2D(X0 + 1.0, Y0 + 4.0 + S * In),
								bNS ? FVector2D(X0 + 4.0 + S * In, Y0 + 7.0) : FVector2D(X0 + 7.0, Y0 + 4.0 + S * In),
								bNS ? FVector2D(X0 + 4.0 + S * Out, Y0 + 7.0) : FVector2D(X0 + 7.0, Y0 + 4.0 + S * Out),
								bNS ? FVector2D(X0 + 4.0 + S * Out, Y0 + 1.0) : FVector2D(X0 + 1.0, Y0 + 4.0 + S * Out) };
							for (int32 i = 0; i < 4; ++i) { Box(FVector(Q[i].X, Q[i].Y, Zs), FVector(Q[(i + 1) & 3].X, Q[(i + 1) & 3].Y, Zs), EW, 0.05, Faded(Edge, Zs > Z + 1.0 ? 0.35f : 0.6f)); }
						}
					}
				}
			}
		}
		if (Item.what == wb::PlanWhat::Land)
		{
			// An airport's levelling is hundreds of corners: its footprint and price say it; a plate on each was a dot field.
			if (State.Tool == EWbBuildTool::Airport) { continue; }
			// A corner of the land, moved: a post from where the ground is to where it will be, and a plate there.
			const double CX = Item.x * 8.0, CY = Item.y * 8.0;
			const double To = Item.level, From = double(Item.level) - Item.d[0];
			const FLinearColor Col = Item.bad ? ColBad : Item.d[0] > 0 ? FLinearColor(ColFill.R, ColFill.G, ColFill.B, 0.75f) : FLinearColor(0.80f, 0.55f, 0.32f, 0.75f);
			const double Plate = FMath::Max(1.6, RailW * 10.0);
			Box(FVector(CX, CY, FMath::Min(From, To)), FVector(CX, CY, FMath::Max(From, To) + 0.02), FMath::Max(0.25, RailW * 2.0), FMath::Max(0.25, RailW * 2.0), Col);
			Box(FVector(CX - Plate * 0.5, CY, To), FVector(CX + Plate * 0.5, CY, To), Plate, 0.06, Faded(Col, 0.45f));
			continue;
		}
		if (Item.what == wb::PlanWhat::Signal && Item.piece < wb::kPieceCount && Map.has_tile(Item.x, Item.y))
		{
			// A post at the exit end of the piece for each direction, on the left of the train it faces, with its arm,
			// and a dart on the track that says which way that train runs.
			const wb::Tile& Under = Map.tile(Item.x, Item.y);
			int32 Bits = Item.signal;
			if (Bits == 0) { Bits = (Under.signals >> (wb::signal_slot(wb::Layer(Item.layer), wb::Piece(Item.piece)) * 2)) & 3; }   // taken away: show which
			for (int32 Dir = 0; Dir < 2; ++Dir)
			{
				if ((Bits & (1 << Dir)) == 0) { continue; }
				const wb::Edge EA = wb::kPieceEndA[Item.piece], EB = wb::kPieceEndB[Item.piece];
				const wb::Edge From = Dir ? EB : EA, To = Dir ? EA : EB;
				const double Z = Item.layer == wb::kLayerBridge ? double(Under.bridge_level)
					: Under.formation != wb::kFormNone ? wb::formation_edge_mm(Under.formation, Under.formation_level, To) / 1000.0 : GroundAt(X0 + wb::kEdgeHx[To] * 4.0, Y0 + wb::kEdgeHy[To] * 4.0);
				const FVector A(X0 + wb::kEdgeHx[From] * 4.0, Y0 + wb::kEdgeHy[From] * 4.0, Z), B(X0 + wb::kEdgeHx[To] * 4.0, Y0 + wb::kEdgeHy[To] * 4.0, Z);
				const FVector Travel = (B - A).GetSafeNormal();
				const FVector LeftOf(-Travel.Y, Travel.X, 0.0);
				const FVector Foot = B - Travel * 1.5 + LeftOf * 3.2;
				const double Wide = FMath::Max(0.28, RailW * 2.2);
				Box(Foot, Foot + FVector(0, 0, 6.2), Wide, Wide, Line);
				Box(Foot + FVector(0, 0, 5.75), Foot + FVector(0, 0, 5.75) - LeftOf * 1.5, 0.12, FMath::Max(0.3, Wide), Line);
				Box(B - Travel * 4.6 + FVector(0, 0, 0.5), B - Travel * 1.8 + FVector(0, 0, 0.5), FMath::Max(0.5, RailW * 3.0), 0.06, Line);
				Box(B - Travel * 1.8 + FVector(0, 0, 0.5), B - Travel * 1.5 + FVector(0, 0, 0.5), FMath::Max(1.5, RailW * 7.0), 0.06, Line);
			}
		}
		else if (Item.what == wb::PlanWhat::Depot)
		{
			// The shed, as a block over its tile.
			const double Z = Item.level;
			if (Laid > 0.0 && !bRemove)
			{
				// Engine A: built: the shed rises from its floor, a warm line round its foot while it does.
				const double H = 5.2 * FMath::Clamp(Laid * 1.2, 0.05, 1.0);
				Box(FVector(X0 + 0.6, Y0 + 4.0, Z + H * 0.5), FVector(X0 + 7.4, Y0 + 4.0, Z + H * 0.5), 6.8, H, Faded(ColPlatform, 0.55f + 0.4f * float(Laid)));
				if (Laid < 1.0) { Box(FVector(X0 + 0.2, Y0 + 4.0, Z + 0.3), FVector(X0 + 7.8, Y0 + 4.0, Z + 0.3), 7.6, 0.5, Faded(ColHead, 0.8f * float(1.0 - Laid))); }
				continue;
			}
			if (Laid > 0.0 && bRemove)
			{
				// Engine A: taken down: the shed sinks into its floor and fades.
				const double H = 5.2 * FMath::Clamp(1.0 - Laid * 1.2, 0.0, 1.0);
				if (H > 0.05) { Box(FVector(X0 + 0.6, Y0 + 4.0, Z + H * 0.5), FVector(X0 + 7.4, Y0 + 4.0, Z + H * 0.5), 6.8, H, Faded(ColRemove, 0.5f * float(H / 5.2))); }
				continue;
			}
			// Engine A: as an outline like the rest of the ghost: its footprint on the ground, its eaves, and the ridge.
			{
				const FLinearColor Shed = Item.bad ? ColBad : bRemove ? ColRemove : State.bOk ? FLinearColor(0.96f, 0.96f, 0.90f, 0.85f) : ColWarn;
				const double EWd = FMath::Max(0.09, RailW * 0.8);
				for (const double Zl : { Z + 0.15, Z + 4.2 })
				{
					const FVector2D Q[4] = { FVector2D(X0 + 0.6, Y0 + 1.0), FVector2D(X0 + 7.4, Y0 + 1.0), FVector2D(X0 + 7.4, Y0 + 7.0), FVector2D(X0 + 0.6, Y0 + 7.0) };
					for (int32 i = 0; i < 4; ++i) { Box(FVector(Q[i].X, Q[i].Y, Zl), FVector(Q[(i + 1) & 3].X, Q[(i + 1) & 3].Y, Zl), EWd, 0.05, Zl < Z + 1.0 ? Shed : Faded(Shed, 0.5f)); }
				}
				Box(FVector(X0 + 0.6, Y0 + 4.0, Z + 5.6), FVector(X0 + 7.4, Y0 + 4.0, Z + 5.6), EWd, 0.05, Faded(Shed, 0.6f));
			}
			// Engine A: which way its track leaves: an arrow on the ground out of the door (R turns it).
			if (State.Tool == EWbBuildTool::Depot && PlannedTo.X != MIN_int32)
			{
				const int32 Edge = ((PlannedTo.X % 4) + 4) % 4;   // south, east, north, west (UpdatePlan's key)
				static const FVector2D Out[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };
				const FVector2D C(X0 + 4.0, Y0 + 4.0), D = Out[Edge], L(-D.Y, D.X);
				const FVector2D Tip = C + D * 8.5;
				const double Az = Z + 0.45, Wd = FMath::Max(0.45, MetresPerPixel() * 3.0);
				const FLinearColor Col = Item.bad ? ColBad : ColSnap;
				Box(FVector(C.X + D.X * 3.0, C.Y + D.Y * 3.0, Az), FVector(Tip.X, Tip.Y, Az), Wd, 0.12, Col);
				for (int32 Sd = -1; Sd <= 1; Sd += 2)
				{
					const FVector2D Arm = Tip - D * 2.4 + L * (2.4 * Sd);
					Box(FVector(Arm.X, Arm.Y, Az), FVector(Tip.X, Tip.Y, Az), Wd, 0.12, Col);
				}
			}
		}
		// Earthworks of a surface item: the formation's top where it is not the ground, and a skirt down or up to
		// the ground along every edge of the tile that is not shared with another tile of the plan.
		if (Item.layer != wb::kLayerSurface || bRemove || bKeep || PadDone.Contains(FIntPoint(Item.x, Item.y))) { continue; }
		if (Item.d[0] == 0 && Item.d[1] == 0 && Item.d[2] == 0 && Item.d[3] == 0) { continue; }
		PadDone.Add(FIntPoint(Item.x, Item.y));
		const int32 Sum = Item.d[0] + Item.d[1] + Item.d[2] + Item.d[3];
		const FLinearColor Earth = Item.bad ? Faded(ColBad, 0.35f) : Sum >= 0 ? ColFill : ColCut;
		double F[4];   // the formation at the south-west, south-east, north-east and north-west corner
		for (int32 c = 0; c < 4; ++c) { F[c] = wb::formation_corner_mm(Item.formation, Item.level, c) / 1000.0; }   // exact: tilts and half levels under diagonals
		static const double CX[4] = { 0.0, 8.0, 8.0, 0.0 }, CY[4] = { 0.0, 0.0, 8.0, 8.0 };
		// The top, eight metres wide: along the way it rises, when it does.
		if (wb::form_kind(Item.formation) == wb::kFormRiseN || wb::form_kind(Item.formation) == wb::kFormRiseS)
		{
			Box(FVector(X0 + 4.0, Y0, 0.5 * (F[0] + F[1])), FVector(X0 + 4.0, Y0 + 8.0, 0.5 * (F[2] + F[3])), 8.0, 0.05, Faded(Earth, Earth.A * 0.45f));
		}
		else
		{
			Box(FVector(X0, Y0 + 4.0, 0.5 * (F[0] + F[3])), FVector(X0 + 8.0, Y0 + 4.0, 0.5 * (F[1] + F[2])), 8.0, 0.05, Faded(Earth, Earth.A * 0.45f));
		}
		static const int32 EdgeDX[4] = { 0, 1, 0, -1 }, EdgeDY[4] = { -1, 0, 1, 0 };   // south, east, north, west
		for (int32 e = 0; e < 4; ++e)
		{
			if (Formed.Contains(FIntPoint(Item.x + EdgeDX[e], Item.y + EdgeDY[e]))) { continue; }
			const int32 C0 = e, C1 = (e + 1) & 3;   // the edge's two corners, going round
			if (Item.d[C0] == 0 && Item.d[C1] == 0) { continue; }
			const double G0 = F[C0] - Item.d[C0], G1 = F[C1] - Item.d[C1];
			const FVector A(X0 + CX[C0], Y0 + CY[C0], 0.5 * (F[C0] + G0)), B(X0 + CX[C1], Y0 + CY[C1], 0.5 * (F[C1] + G1));
			const double Height = 0.5 * (FMath::Abs(double(Item.d[C0])) + FMath::Abs(double(Item.d[C1])));
			Box(A, B, 0.08, FMath::Max(Height, 0.15), Earth);
		}
	}
	FlushGhost();
}

double AWbBuild::SecondsSincePointerMoved() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() - LastPointerMove : 0.0;
}

// ---- The labels (until the interface draws them) --------------------------------------------------

void AWbBuildHud::DrawHUD()
{
	Super::DrawHUD();
	const AWbBuild* Build = AWbBuild::Get(this);
	if (!Build || !Canvas || !GEngine) { return; }
	const FWbBuildState& S = Build->GetState();
	FVector2D Pointer;
	const bool bPointer = Build->GetPointerScreen(Pointer);
	const float Scale = FMath::Max(Canvas->SizeY / 1080.0f, 1.0f);
	UFont* Font = GEngine->GetMediumFont();
	// A scripted pointer is shown, so a recording says where the hand is: a ring, filled while the button is down.
	// A hand at rest with no tool in it (a film watching its train) is not drawn: it shows again when it moves.
	const bool bHandAtWork = S.Tool != EWbBuildTool::None || Build->IsButtonDown() || Build->SecondsSincePointerMoved() < 2.5;
	if ((Build->IsScripted() || (FApp::IsBenchmarking() && Build->HasPointerMoved())) && bPointer && bHandAtWork)   // a recording has no cursor of its own
	{
		const float R = 9.0f * Scale;
		const FLinearColor Ring(1.0f, 1.0f, 1.0f, 0.95f);
		for (int32 i = 0; i < 24; ++i)
		{
			const float A0 = i * (2.0f * PI / 24.0f), A1 = (i + 1) * (2.0f * PI / 24.0f);
			DrawLine(Pointer.X + R * FMath::Cos(A0), Pointer.Y + R * FMath::Sin(A0), Pointer.X + R * FMath::Cos(A1), Pointer.Y + R * FMath::Sin(A1), Ring, 2.0f * Scale);
		}
		if (Build->IsButtonDown()) { DrawRect(Ring, Pointer.X - 3.0f * Scale, Pointer.Y - 3.0f * Scale, 6.0f * Scale, 6.0f * Scale); }
	}
	if (!Build->bDrawLabels || S.Tool == EWbBuildTool::None) { return; }
	const auto Label = [&](const FString& Text, float X, float Y, const FLinearColor& Color)
	{
		float W = 0.0f, H = 0.0f;
		GetTextSize(Text, W, H, Font, Scale);
		// Never cut by the screen's edge (or under the top bar): a label whose place runs off is held inside.
		X = FMath::Clamp(X, 10.0f * Scale, FMath::Max(10.0f * Scale, float(Canvas->SizeX) - W - 10.0f * Scale));
		Y = FMath::Clamp(Y, 36.0f * Scale, FMath::Max(36.0f * Scale, float(Canvas->SizeY) - H - 10.0f * Scale));
		DrawRect(FLinearColor(0.03f, 0.04f, 0.05f, 0.78f), X - 6.0f * Scale, Y - 3.0f * Scale, W + 12.0f * Scale, H + 6.0f * Scale);
		DrawText(Text, Color, X, Y, Font, Scale);
		return H + 8.0f * Scale;
	};
	const FLinearColor White(0.95f, 0.96f, 0.98f), Dim(0.68f, 0.72f, 0.78f), Red(1.0f, 0.42f, 0.36f), Green(0.55f, 0.92f, 0.62f);
	// The problems, each at its place.
	for (const FWbBuildProblem& Problem : S.Problems)
	{
		const FVector Screen = Project(Wb::ToUE(Problem.MapPos.X, Problem.MapPos.Y, Problem.MapPos.Z + 3.0), false);
		if (Screen.Z <= 0.0) { continue; }
		Label(Problem.Text, float(Screen.X) + 10.0f * Scale, float(Screen.Y) - 10.0f * Scale, Red);
	}
	if (!bPointer) { return; }
	// Next to the pointer: the price, its split, what a platform would serve, and the hint.
	float X = float(Pointer.X) + 22.0f * Scale, Y = float(Pointer.Y) + 18.0f * Scale;
	if (S.bHasPlan && S.Items > 0)
	{
		const bool bShort = S.Cost > S.Available;
		Y += Label(S.Cost < 0 ? FString::Printf(TEXT("%s back"), *Money(S.Cost)) : Money(S.Cost), X, Y, !S.bOk || bShort ? Red : S.Cost < 0 ? Green : White);
		FString Split;
		const auto Part = [&Split](const TCHAR* Name, int64 V) { if (V != 0) { Split += (Split.IsEmpty() ? TEXT("") : TEXT("   ")) + FString::Printf(TEXT("%s %s"), Name, *Money(V)); } };
		Part(TEXT("track"), S.CostTrack);
		Part(TEXT("earthworks"), S.CostEarth);
		Part(TEXT("bridge"), S.CostBridge);
		Part(TEXT("tunnel"), S.CostTunnel);
		if (!Split.IsEmpty() && (S.CostEarth != 0 || S.CostBridge != 0 || S.CostTunnel != 0)) { Y += Label(Split, X, Y, Dim); }
		if ((S.Tool == EWbBuildTool::Platform || S.Tool == EWbBuildTool::RoadStop) && S.bOk) { Y += Label(FString::Printf(TEXT("%lld houses, %lld people in reach"), S.Info[0], S.Info[1]), X, Y, Dim); }
		if (S.Tool == EWbBuildTool::Track && S.bRouteCutShort) { Y += Label(TEXT("The route ends where it can"), X, Y, Dim); }
		if (S.Tool == EWbBuildTool::Signal && S.bOk && S.StandingRoomM > 0.5)
		{
			// A train waits at a signal only when all of it fits behind it clear of the last junction (3.5 m to spare).
			Y += Label(S.StandingRoomM >= 1999.0 ? FString(TEXT("Room for any train to wait")) : FString::Printf(TEXT("Room for a train of %d m to wait"), FMath::Max(FMath::FloorToInt32(S.StandingRoomM - 3.5), 0)), X, Y, Dim);
		}
	}
	if (!S.Hint.IsEmpty()) { Label(S.Hint, X, Y, Dim); }
}

// ---- The reserved path of the selected train ------------------------------------------------------

void AWbBuild::UpdateRibbon()
{
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	if (!Sim || !Ribbon) { return; }
	// Whose: the train whose window is in front; else, with no tool in hand, the train under the pointer.
	uint32 TrainId = 0xFFFFFFFFu;
	const UWbUiSubsystem* Ui = bUiBound ? GetWorld()->GetSubsystem<UWbUiSubsystem>() : nullptr;
	if (!(Ui && Ui->GetSelectedTrain(TrainId)) && State.Tool == EWbBuildTool::None && bHavePointer)
	{
		FWbPick Under;
		if (PickAtPointer(Under) && Under.Kind == EWbPickKind::Train) { TrainId = Under.Id; }
	}
	const std::shared_ptr<const wb::Snapshot> Snap = Sim->Snapshot();
	const wb::present::TrainView* View = nullptr;
	if (Snap && Snap->map && TrainId != 0xFFFFFFFFu)
	{
		for (const wb::present::TrainView& V : Snap->trains) { if (V.id == TrainId) { View = &V; } }
	}
	const bool bShow = View && !View->path.empty() && View->held_idx >= View->head_idx && View->held_idx < View->path.size() && wb::TrainState(View->state) != wb::TrainState::InDepot;
	if (!bShow)
	{
		if (RibbonShown > 0) { Ribbon->ClearInstances(); RibbonShown = 0; RibbonKey = 0; }
		return;
	}
	// Drawn again when the train has run two metres on, or holds more or less track than it did.
	const double HeadM = (double(View->head_off) + View->frac_q / 65536.0) / 1000.0;
	const uint64 Key = (uint64(TrainId) << 40) ^ (uint64(View->path[View->held_idx].ref) << 12) ^ (uint64(View->head_idx) << 4) ^ uint64(FMath::FloorToInt32(HeadM / 2.0)) ^ (uint64(Snap->map->track_revision) << 52);
	if (Key == RibbonKey) { return; }
	RibbonKey = Key;
	std::vector<wb::present::RailSample> Line;
	const size_t Count = size_t(View->held_idx - View->head_idx) + 1;
	double Total = -HeadM;
	for (size_t i = 0; i < Count; ++i) { Total += View->path[View->head_idx + i].len / 1000.0; }
	const double Step = FMath::Max(2.0, Total / 500.0);
	Sim->RouteLine(Snap->map->map, &View->path[View->head_idx], Count, HeadM, Step, Line);
	TArray<FTransform> Xf;
	const auto Piece = [&Xf](const FVector& A, const FVector& B, double Width)
	{
		const FVector UA = Wb::ToUE(A), UB = Wb::ToUE(B);
		const FVector Along = UB - UA;
		const double Length = Along.Size();
		if (Length < 1.0) { return; }
		const FVector X = Along / Length;
		FVector Y = FVector::CrossProduct(FVector::UpVector, X);
		if (Y.SizeSquared() < 1e-6) { Y = FVector(0, 1, 0); }
		Xf.Add(FTransform(FRotationMatrix::MakeFromXY(X, Y.GetSafeNormal()).ToQuat(), (UA + UB) * 0.5, FVector(Length, Width * 100.0, 4.0)));
	};
	const FVector Lift(0.0, 0.0, 0.45 + 0.22);   // over the rails
	for (size_t i = 0; i + 1 < Line.size(); ++i)
	{
		Piece(FVector(Line[i].pos.x, Line[i].pos.y, Line[i].pos.z) + Lift, FVector(Line[i + 1].pos.x, Line[i + 1].pos.y, Line[i + 1].pos.z) + Lift, 0.42);
	}
	if (Line.size() >= 2)
	{
		// Where its authority ends: a bar across the track.
		const wb::present::RailSample& End = Line.back();
		const FVector E = FVector(End.pos.x, End.pos.y, End.pos.z) + Lift;
		const FVector T = FVector(End.tangent.x, End.tangent.y, 0.0).GetSafeNormal();
		const FVector Side(T.Y, -T.X, 0.0);
		Piece(E - Side * 1.3, E + Side * 1.3, 0.42);
	}
	Ribbon->ClearInstances();
	RibbonShown = Xf.Num();
	if (Xf.Num() == 0) { return; }
	Ribbon->AddInstances(Xf, false, true);
	const float Data[4] = { ColRibbon.R, ColRibbon.G, ColRibbon.B, ColRibbon.A };
	for (int32 i = 0; i < Xf.Num(); ++i) { Ribbon->SetCustomData(i, MakeArrayView(Data, 4), i + 1 == Xf.Num()); }
}
