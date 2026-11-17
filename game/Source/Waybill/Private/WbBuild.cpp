#include "WbBuild.h"
#include "WbProfile.h"
#include "WbCamera.h"
#include "WbCommon.h"
#include "WbMeshBuild.h"
#include "WbRailSim.h"
#include "WbRailAssets.h"
#include "WbRailSite.h"
#include "WbRoadSurface.h"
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
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"
#include "Tasks/Task.h"

#include <atomic>

#include <algorithm>

#include "wb/balance.h"
#include "wb/map.h"
#include "wb/road.h"
#include "wb/station.h"
#include "wb/water.h"
#include "wb/air.h"
#include "wb/track.h"
#include "wb/track_curve.h"

// build-lead (quality pass): what the track tool asks the core for: the drag and the player's choices. Planned on a
// worker (AWbBuild::FAsyncPlan), so the game thread never waits for a long drag (docs/ui/building.md 6).
struct FWbTrackAsk
{
	FIntPoint From = FIntPoint(0, 0), To = FIntPoint(0, 0);   // nodes, half tiles
	bool bBendLate = false;
	EWbHeightMode Mode = EWbHeightMode::Follow;
	int32 Grade = 1;
	int32 EndLevel = -1;          // metres; -1 the tool's choice
	bool bGuideway = false;
	bool bFindWay = false;        // route_track: round what is in the way
	bool bBuy = false;            // buy and clear the town's houses on the line
	int32 Tracks = 1;             // double track in one drag (build-core 25.6)
	int32 SignalEvery = 0;
	int32 CurveSize = 0;          // night 5: 0 the widest of three that fits, 1 tight, 2 normal, 3 wide
	bool bParallel = false;       // night 5: Ctrl: a second track beside the line the drag runs along
	bool bLevelCrossing = false;  // night 5: Alt: cross roads on the level (else a bridge, or a tunnel through a hill)
	FVector2D PressMap = FVector2D::ZeroVector, PointerMap = FVector2D::ZeroVector;   // where the drag began and is now (map metres)
	bool bFromOpen = true;        // the drag began beside track, not on it (a passing loop may be meant)
	bool bLoopFlip = false;       // the loop on the other side of the line than the drag
	uint64 Hash(uint32 Revision) const
	{
		uint64 H = uint64(uint32(From.X)) * 0x9E3779B97F4A7C15ull ^ uint64(uint32(From.Y)) * 0xC2B2AE3D27D4EB4Full;
		H ^= (uint64(uint32(To.X)) << 1) * 0x165667B19E3779F9ull ^ uint64(uint32(To.Y)) * 0x27D4EB2F165667C5ull;
		H ^= uint64(bBendLate) << 61 ^ uint64(Mode) << 58 ^ uint64(Grade) << 50 ^ uint64(uint32(EndLevel + 1000)) << 32 ^ uint64(bGuideway) << 57 ^ uint64(bFindWay) << 63 ^ uint64(bBuy) << 62;
		H ^= uint64(bLoopFlip) * 0x8EBC6AF09C88C6E3ull;
		H ^= uint64(CurveSize + 1) * 0x9FB21C651E98DF25ull ^ uint64(bParallel) * 0xC13FA9A902A6328Full ^ uint64(bLevelCrossing) * 0x91E10DA5C79E7B1Dull;
		H ^= uint64(Tracks) * 0xD6E8FEB86659FD93ull ^ uint64(SignalEvery) * 0xA0761D6478BD642Full;
		return H ^ uint64(Revision) * 0x94D049BB133111EBull;
	}
};

// The command and the plan in hand, in the core's own types.
struct AWbBuild::FPlanData
{
	wb::Command Command;
	wb::Plan Plan;
	std::shared_ptr<const wb::Snapshot> Snapshot;   // the map the plan was made on
	bool bRemove = false;
	FIntRect Area = FIntRect(0, 0, -1, -1);   // Engine A: what a removal without items takes away (an airport's footprint), tiles
	// build-lead: a linear plan's line, worked out with the plan (on the worker): its route node by node, its parts and
	// side profile, and when it is refused the fixes that build.
	FWbTrackAsk Ask;
	wb::tool::Node Reached;
	bool bLine = false;
	bool bRoadLine = false;       // a road drag's line: parts and profile for the strip, contours along it (its ghost is the road's own)
	TArray<FVector> RouteNodes;   // map metres at the rail base, one per node in route order
	TArray<FIntPoint> RouteHalf;  // the same nodes in half tiles
	TArray<float> RouteGround;    // the land at each node (the mean of the edge's two corners), metres
	TArray<int32> RouteItems;     // the plan item of each step (RouteNodes[k] to RouteNodes[k + 1])
	int32 LineItems = 0;          // the line's own items; after them the company's track relaid for the ramps (build-core 25.3)
	int32 TwinItems = 0;          // a double drag's second line's items, after the first's (build-core 25.6); the relaid after both
	TArray<FWbBuildPart> Parts;
	TArray<FWbProfilePoint> Profile;
	double LengthM = 0.0, StartM = 0.0, EndM = 0.0, RiseM = 0.0, FallM = 0.0;
	int32 SteepestOneIn = 0;
	TArray<FWbBuildFix> Fixes;
	TArray<FWbTrackAsk> FixAsks;
	bool bLoop = false;           // build-lead: the plan is a passing loop beside a line
	wb::Command Stub;             // build-lead: a depot's stub to the line, handed in after the depot (build-core 25.13)
	wb::Plan StubPlan;
	FString LoopWhy;              // why a loop was not possible here (when the drag looked like one)
	double Ms = 0.0;              // how long the worker took (drag, plan, line, fixes)
};

// build-lead: the worker's plan of the newest drag (one at a time; the game thread looks at it each frame).
struct AWbBuild::FAsyncPlan
{
	std::atomic<bool> bDone{ false };
	uint64 Key = 0;
	TSharedPtr<AWbBuild::FPlanData> Result;
	UE::Tasks::FTask Task;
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
	// build-lead (quality pass): the line's structures, each its own colour (the material brightens them 1.6 times, so they
	// are given darker than seen): a bank amber, a cutting rust, a bridge steel blue, a tunnel violet; the land's contours
	// a cool grey (docs/ui/building.md 3.2, 3.4). The interface's chips use the same colours as seen.
	// The interface's part colours (embankment #C8964A, cutting #9C7653, bridge #7FA7CF, tunnel #9B87D6), in linear light
	// and divided by the material's 1.6.
	// (Brighter than the chips: thin lines over sunlit fields need it. Linear values of #C8964A and kin read as mud.)
	const FLinearColor ColBankLine(0.66f, 0.46f, 0.16f, 0.95f);
	const FLinearColor ColCutLine(0.58f, 0.34f, 0.20f, 0.95f);
	const FLinearColor ColBridgeLine(0.34f, 0.52f, 0.76f, 0.95f);
	const FLinearColor ColTunnelLine(0.50f, 0.38f, 0.80f, 0.95f);
	const FLinearColor ColContour(0.09f, 0.075f, 0.06f, 0.40f);   // dark, like a map's contours (white ones read as stray wires)
	const FLinearColor ColBedBand(0.03f, 0.03f, 0.035f, 0.30f);
	const FLinearColor ColRoadFill(0.26f, 0.26f, 0.27f, 0.72f);   // the road to be: asphalt grey, translucent  // the track bed under the ghost's rails: a band, not four hairlines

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

	/**
	 * build-lead: the road drag's node (an edge's middle) drawn to the roads that are there within Radius metres, the ends
	 * of a road first, as the track tool's: a road continues, branches or joins where the pointer shows it will.
	 */
	wb::tool::Node SnapToRoadNode(const wb::Map& Map, const FVector2D& Pointer, const wb::tool::Node& Raw, double Radius, bool& bOutSnapped)
	{
		bOutSnapped = false;
		TMap<FIntPoint, int32> Degree;
		const int32 TX0 = FMath::FloorToInt32((Pointer.X - Radius) / 8.0) - 1, TX1 = FMath::FloorToInt32((Pointer.X + Radius) / 8.0) + 1;
		const int32 TY0 = FMath::FloorToInt32((Pointer.Y - Radius) / 8.0) - 1, TY1 = FMath::FloorToInt32((Pointer.Y + Radius) / 8.0) + 1;
		for (int32 TY = TY0; TY <= TY1; ++TY)
		{
			for (int32 TX = TX0; TX <= TX1; ++TX)
			{
				if (!HasRoad(Map, TX, TY)) { continue; }
				const uint8 Arms = wb::road_edges(Map.tile(TX, TY).road);
				for (int32 E = 0; E < 4; ++E) { if (Arms & (1 << E)) { ++Degree.FindOrAdd(FIntPoint(2 * TX + wb::kEdgeHx[E], 2 * TY + wb::kEdgeHy[E])); } }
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
		// build-lead (night 4): a drag ending on a wide curve says where it can join (build-core cannot join there yet).
		if (P.code == wb::Err::CurveInTheWay) { return TEXT("A wide curve passes here. Join the line beyond the curve, where it runs straight."); }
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

	// ---- build-lead (quality pass): the line of a track plan, and the worker that plans it ----------------------------

	/** The land at a node (the middle of a tile edge): the mean of that edge's two corners, as the core measures it. */
	double NodeGround(const wb::Map& Map, int32 Hx, int32 Hy)
	{
		int32 AX, AY, BX, BY;
		if ((Hx & 1) == 0) { AX = BX = Hx / 2; AY = (Hy - 1) / 2; BY = (Hy + 1) / 2; }
		else { AY = BY = Hy / 2; AX = (Hx - 1) / 2; BX = (Hx + 1) / 2; }
		const auto C = [&Map](int32 X, int32 Y) { return double(Map.corner(FMath::Clamp(X, 0, Map.width()), FMath::Clamp(Y, 0, Map.height()))); };
		return 0.5 * (C(AX, AY) + C(BX, BY));
	}

	FString Metres(double M) { return FString::Printf(TEXT("%d m"), FMath::Max(0, FMath::RoundToInt32(M))); }

	/**
	 * The plan's track items walked from the drag's start, node by node: the route, its parts (on the land, bank,
	 * cutting, bridge, tunnel, level crossing) and its side profile (docs/ui/building.md 3.2). The core's own parts
	 * (spec 19, Plan::parts) replace the grouping here once they are on main; the walk stays for the ghost.
	 */
	void ComputeLine(AWbBuild::FPlanData& D, const wb::Content& Content)
	{
		const wb::Plan& P = D.Plan;
		const wb::Map& Map = D.Snapshot->map->map;
		FIntPoint Cur = D.Ask.From;
		struct FStep { int32 Item; EWbPartKind Kind; double Len; double Fill; double Cut; };
		TArray<FStep> Steps;
		D.LineItems = D.Command.type == wb::CmdType::LayTrack && D.Command.a[3] > 0 ? FMath::Min(int32(D.Command.a[3]), int32(P.items.size())) : int32(P.items.size());
		// A double drag's second line, or a station's throat (build-core 25.8), both counted in a[5] after the line's items.
		D.TwinItems = D.Command.type == wb::CmdType::LayTrack ? FMath::Clamp(int32(D.Command.a[5]), 0, int32(P.items.size()) - D.LineItems) : 0;
		for (int32 i = 0; i < D.LineItems; ++i)
		{
			const wb::PlanItem& It = P.items[size_t(i)];
			if (It.what != wb::PlanWhat::Track || It.piece >= wb::kPieceCount || It.action == wb::PlanAction::Remove) { continue; }
			const wb::Edge EA = wb::kPieceEndA[It.piece], EB = wb::kPieceEndB[It.piece];
			const FIntPoint NA(2 * It.x + wb::kEdgeHx[EA], 2 * It.y + wb::kEdgeHy[EA]), NB(2 * It.x + wb::kEdgeHx[EB], 2 * It.y + wb::kEdgeHy[EB]);
			bool bA = NA == Cur;
			if (!bA && NB != Cur) { bA = (NA - Cur).SizeSquared() <= (NB - Cur).SizeSquared(); }
			const FIntPoint In = bA ? NA : NB, Out = bA ? NB : NA;
			const wb::Edge EIn = bA ? EA : EB, EOut = bA ? EB : EA;
			const double ZIn = It.layer == wb::kLayerSurface ? wb::formation_edge_mm(It.formation, It.level, EIn) / 1000.0 : double(It.level);
			const double ZOut = It.layer == wb::kLayerSurface ? wb::formation_edge_mm(It.formation, It.level, EOut) / 1000.0 : double(It.level);
			if (D.RouteHalf.Num() == 0 || D.RouteHalf.Last() != In)
			{
				if (D.RouteHalf.Num() > 0) { D.RouteItems.Add(INDEX_NONE); Steps.Add({ INDEX_NONE, EWbPartKind::Ground, 0.0, 0.0, 0.0 }); }   // a gap (not in a drag)
				D.RouteHalf.Add(In);
				D.RouteNodes.Add(FVector(In.X * 4.0, In.Y * 4.0, ZIn));
			}
			D.RouteHalf.Add(Out);
			D.RouteNodes.Add(FVector(Out.X * 4.0, Out.Y * 4.0, ZOut));
			D.RouteItems.Add(i);
			EWbPartKind Kind = EWbPartKind::Ground;
			double Fill = 0.0, Cut = 0.0;
			if (It.layer == wb::kLayerBridge) { Kind = EWbPartKind::Bridge; }
			else if (It.layer == wb::kLayerTunnel) { Kind = EWbPartKind::Tunnel; }
			else if (It.layer == wb::kLayerSurface)
			{
				for (int32 c = 0; c < 4; ++c) { Fill = FMath::Max(Fill, double(It.d[c])); Cut = FMath::Max(Cut, -double(It.d[c])); }
				Kind = HasRoad(Map, It.x, It.y) ? EWbPartKind::Crossing : Cut > 1.0 ? EWbPartKind::Cutting : Fill > 1.0 ? EWbPartKind::Embankment : EWbPartKind::Ground;
			}
			Steps.Add({ i, Kind, wb::piece_is_straight(wb::Piece(It.piece)) ? 8.0 : 5.657, Fill, Cut });
			Cur = Out;
		}
		const int32 N = D.RouteNodes.Num();
		if (N < 2) { return; }
		D.bLine = true;
		for (int32 k = 0; k < N; ++k) { D.RouteGround.Add(float(NodeGround(Map, D.RouteHalf[k].X, D.RouteHalf[k].Y))); }
		// The profile, and the line's figures.
		TArray<double> Dist;
		Dist.Add(0.0);
		for (const FStep& St : Steps) { Dist.Add(Dist.Last() + St.Len); }
		D.LengthM = Dist.Last();
		D.StartM = D.RouteNodes[0].Z;
		D.EndM = D.RouteNodes.Last().Z;
		double Steepest = 0.0;
		for (int32 k = 0; k < N; ++k)
		{
			const int32 S = FMath::Max(k - 1, 0);   // the step leading here (the first node: the first step)
			const wb::PlanItem* It = Steps[S].Item >= 0 ? &P.items[size_t(Steps[S].Item)] : nullptr;
			FWbProfilePoint Pt;
			Pt.DistM = float(Dist[k]);
			Pt.GroundM = D.RouteGround[k];
			Pt.TrackM = float(D.RouteNodes[k].Z);
			Pt.Layer = It ? uint8(FMath::Min<int32>(It->layer, 2)) : 0;
			Pt.bBad = It && It->bad;
			if (It && Map.has_tile(It->x, It->y) && Map.tile(It->x, It->y).water_level != wb::kNoWater) { Pt.WaterM = float(Map.tile(It->x, It->y).water_level); }
			D.Profile.Add(Pt);
			if (k > 0)
			{
				const double Dz = D.RouteNodes[k].Z - D.RouteNodes[k - 1].Z;
				(Dz > 0.0 ? D.RiseM : D.FallM) += FMath::Abs(Dz);
				if (FMath::Abs(Dz) > 0.01 && Steps[k - 1].Len > 0.0) { Steepest = FMath::Max(Steepest, FMath::Abs(Dz) / Steps[k - 1].Len); }
			}
		}
		D.SteepestOneIn = Steepest > 0.0 ? FMath::RoundToInt32(1.0 / Steepest) : 0;
		// The parts: runs of one kind; a run on the land of a tile between two of the same kind belongs to them.
		struct FRun { EWbPartKind Kind; int32 First, Last; };
		TArray<FRun> Runs;
		for (int32 k = 0; k < Steps.Num(); ++k)
		{
			if (Runs.Num() > 0 && Runs.Last().Kind == Steps[k].Kind) { Runs.Last().Last = k; }
			else { Runs.Add({ Steps[k].Kind, k, k }); }
		}
		for (int32 r = 1; r + 1 < Runs.Num(); )
		{
			if (Runs[r].Kind == EWbPartKind::Ground && Runs[r].Last - Runs[r].First < 1 && Runs[r - 1].Kind == Runs[r + 1].Kind
				&& (Runs[r - 1].Kind == EWbPartKind::Embankment || Runs[r - 1].Kind == EWbPartKind::Cutting))
			{
				Runs[r - 1].Last = Runs[r + 1].Last;
				Runs.RemoveAt(r, 2);
			}
			else { ++r; }
		}
		// A part's tag: what, how big, and for a structure why the tool chose it (the core's reason, PlanPart::why).
		const auto Describe = [&D](FWbBuildPart& Part, int32 First, int32 Last, wb::Err Why)
		{
			// Its place: the part's middle, on top of what will stand there (over a tunnel: on the land above it).
			const int32 Mid = (First + Last + 1) / 2;
			const FVector M = D.RouteNodes[Mid];
			Part.MapPos = FVector(M.X, M.Y, FMath::Max(M.Z, double(D.RouteGround[Mid])) + (Part.Kind == EWbPartKind::Bridge ? 2.0 : 1.5));
			const FString Len = Metres(Part.LengthM), Ext = Metres(Part.ExtentM);
			const bool bOver = Part.Kind == EWbPartKind::Bridge;
			switch (Part.Kind)
			{
			case EWbPartKind::Ground: Part.Label = FString::Printf(TEXT("On the land · %s"), *Len); break;
			case EWbPartKind::Embankment: Part.Label = FString::Printf(TEXT("Embankment · %s · up to %s high"), *Len, *Ext); break;
			case EWbPartKind::Cutting: Part.Label = FString::Printf(TEXT("Cutting · %s · %s deep"), *Len, *Ext); break;
			case EWbPartKind::Crossing: Part.Label = TEXT("Level crossing"); break;
			case EWbPartKind::Site: Part.Label = FString::Printf(TEXT("Levelled site · %s"), *Len); break;
			case EWbPartKind::Bridge:
				Part.Label = FString::Printf(TEXT("%s · %s · %s tall"), Part.Label.IsEmpty() ? TEXT("Bridge") : *Part.Label, *Len, *Ext);
				if (Part.TopSpeedKmh > 0) { Part.Label += FString::Printf(TEXT(" · %d km/h"), Part.TopSpeedKmh); }
				break;
			case EWbPartKind::Tunnel: Part.Label = FString::Printf(TEXT("Tunnel · %s · %s under"), *Len, *Ext); break;
			default: break;
			}
			if (Part.Kind == EWbPartKind::Bridge || Part.Kind == EWbPartKind::Tunnel)
			{
				switch (Why)
				{
				case wb::Err::WaterInTheWay: Part.Why = bOver ? TEXT("over the water") : TEXT("under the water"); break;
				case wb::Err::TrackInTheWay: Part.Why = bOver ? TEXT("over the line") : TEXT("under the line"); break;
				case wb::Err::RoadInTheWay: Part.Why = bOver ? TEXT("over the road") : TEXT("under the road"); break;
				case wb::Err::ObjectInTheWay: Part.Why = TEXT("under the buildings"); break;
				case wb::Err::GroundTooLow: Part.Why = TEXT("the land is too far below for a bank (6 m at most)"); break;
				case wb::Err::GroundTooHigh: Part.Why = TEXT("the land is too high for a cutting (6 m at most)"); break;
				default: break;
				}
			}
			// Tags only for the big things (the plan: too many small tags at once); the rest is in the strip.
			Part.bTag = ((Part.Kind == EWbPartKind::Bridge || Part.Kind == EWbPartKind::Tunnel) && Part.LengthM >= 16.0)
				|| ((Part.Kind == EWbPartKind::Embankment || Part.Kind == EWbPartKind::Cutting) && Part.ExtentM >= 6.0 && Part.LengthM >= 80.0);
		};
		for (const FRun& R : Runs)
		{
			FWbBuildPart Part;
			Part.Kind = R.Kind;
			Part.FromM = Dist[R.First];
			Part.ToM = Dist[R.Last + 1];
			Part.LengthM = Part.ToM - Part.FromM;
			bool bWater = false, bRoadUnder = false, bTrackUnder = false;
			for (int32 k = R.First; k <= R.Last; ++k)
			{
				const FStep& St = Steps[k];
				if (St.Item < 0) { continue; }
				const wb::PlanItem& It = P.items[size_t(St.Item)];
				++Part.Tiles;
				Part.Cost += It.cost;
				Part.bBad |= It.bad;
				const double Z0 = D.RouteNodes[k].Z, Z1 = D.RouteNodes[k + 1].Z;
				const double G0 = D.RouteGround[k], G1 = D.RouteGround[k + 1];
				switch (R.Kind)
				{
				case EWbPartKind::Embankment: Part.ExtentM = FMath::Max(Part.ExtentM, St.Fill); break;
				case EWbPartKind::Cutting: Part.ExtentM = FMath::Max(Part.ExtentM, St.Cut); break;
				case EWbPartKind::Bridge:
				{
					double Foot = FMath::Min(G0, G1);
					if (Map.has_tile(It.x, It.y))
					{
						const wb::Tile& T = Map.tile(It.x, It.y);
						if (T.water_level != wb::kNoWater) { bWater = true; Foot = FMath::Max(Foot, double(T.water_level)); }
						bRoadUnder |= HasRoad(Map, It.x, It.y);
						bTrackUnder |= T.track != 0;
					}
					Part.ExtentM = FMath::Max(Part.ExtentM, FMath::Max(Z0, Z1) - Foot);
					if (It.bridge_kind >= 0 && It.bridge_kind < int32(Content.bridges.size()) && Part.Label.IsEmpty())
					{
						const wb::BridgeKind& B = Content.bridges[size_t(It.bridge_kind)];
						Part.Label = UTF8_TO_TCHAR(B.name.c_str());
						Part.TopSpeedKmh = B.top_speed_mm_s > 0 ? FMath::RoundToInt32(B.top_speed_mm_s * 0.0036) : 0;
					}
					break;
				}
				case EWbPartKind::Tunnel:
					Part.ExtentM = FMath::Max(Part.ExtentM, FMath::Max(G0 - Z0, G1 - Z1));
					if (Map.has_tile(It.x, It.y)) { bRoadUnder |= HasRoad(Map, It.x, It.y); bTrackUnder |= Map.tile(It.x, It.y).track != 0; bWater |= Map.tile(It.x, It.y).water_level != wb::kNoWater; }
					break;
				default: break;
				}
			}
			Describe(Part, R.First, R.Last, bWater ? wb::Err::WaterInTheWay : bTrackUnder ? wb::Err::TrackInTheWay : bRoadUnder ? wb::Err::RoadInTheWay
				: R.Kind == EWbPartKind::Bridge ? wb::Err::GroundTooLow : R.Kind == EWbPartKind::Tunnel ? wb::Err::GroundTooHigh : wb::Err::Ok);
			D.Parts.Add(MoveTemp(Part));
		}
		// The core's own parts (spec 19, 4.3), when it gives them: its grouping, extents, prices and reasons win.
		if (!P.parts.empty())
		{
			TArray<FWbBuildPart> Core;
			for (const wb::PlanPart& CP : P.parts)
			{
				const int32 S0 = D.RouteItems.Find(CP.first_item), S1 = D.RouteItems.Find(CP.last_item);
				if (S0 == INDEX_NONE || S1 == INDEX_NONE || S1 < S0) { continue; }
				FWbBuildPart Part;
				Part.Kind = EWbPartKind(FMath::Min<uint8>(uint8(CP.kind), uint8(EWbPartKind::Cleared)));
				if (Part.Kind == EWbPartKind::Cleared)
				{
					Part.Tiles = CP.tiles;
					Part.Cost = CP.cost;
					Part.Label = FString::Printf(TEXT("%d building%s bought and cleared"), CP.tiles, CP.tiles == 1 ? TEXT("") : TEXT("s"));
					if (P.items.size() > size_t(CP.first_item)) { const wb::PlanItem& It = P.items[size_t(CP.first_item)]; Part.MapPos = FVector(It.x * 8.0 + 4.0, It.y * 8.0 + 4.0, It.level + 6.0); }
					Part.bTag = true;
					Core.Add(MoveTemp(Part));
					continue;
				}
				if (Part.Kind == EWbPartKind::Relaid)
				{
					// The ramps: the company's own track relaid at new levels, after the line's items (not on its route).
					Part.Tiles = CP.tiles;
					Part.LengthM = CP.length_m;
					Part.Cost = CP.cost;
					Part.bBad = CP.bad;
					Part.Label = FString::Printf(TEXT("Line relaid to meet it · %s"), *Metres(Part.LengthM));
					if (P.items.size() > size_t(CP.first_item)) { const wb::PlanItem& It = P.items[size_t(CP.first_item)]; Part.MapPos = FVector(It.x * 8.0 + 4.0, It.y * 8.0 + 4.0, It.level + 2.0); }
					Part.bTag = true;
					Core.Add(MoveTemp(Part));
					continue;
				}
				Part.Tiles = CP.tiles;
				Part.LengthM = CP.length_m;
				Part.ExtentM = CP.extent_m;
				Part.Cost = CP.cost;
				Part.bBad = CP.bad;
				Part.FromM = Dist[S0];
				Part.ToM = Dist[S1 + 1];
				if (Part.Kind == EWbPartKind::Bridge && CP.bridge_kind < Content.bridges.size())
				{
					const wb::BridgeKind& B = Content.bridges[CP.bridge_kind];
					Part.Label = UTF8_TO_TCHAR(B.name.c_str());
					Part.TopSpeedKmh = B.top_speed_mm_s > 0 ? FMath::RoundToInt32(B.top_speed_mm_s * 0.0036) : 0;
				}
				Describe(Part, S0, S1, CP.why);
				Core.Add(MoveTemp(Part));
			}
			if (Core.Num() > 0) { D.Parts = MoveTemp(Core); }
		}
		if (int32(P.profile.size()) == N)
		{
			for (int32 k = 0; k < N; ++k)
			{
				const wb::ProfilePoint& Q = P.profile[size_t(k)];
				FWbProfilePoint& Pt = D.Profile[k];
				Pt.DistM = Q.dist_mm / 1000.0f;
				Pt.GroundM = Q.ground_mm / 1000.0f;
				Pt.WaterM = Q.water_mm == wb::kNoWaterMm ? -1.0e9f : Q.water_mm / 1000.0f;
				Pt.TrackM = Q.track_mm / 1000.0f;
				Pt.Layer = FMath::Min<uint8>(Q.layer, 2);
				Pt.bBad = Q.bad;
			}
		}
	}

	/**
	 * A road drag's line (docs/ui/building.md 4): tile by tile along its route, on the land, over a bridge or across a
	 * line, with its side profile, so the strip says the same of a road as of track. Until roads-core's plan parts.
	 */
	void ComputeRoadLine(AWbBuild::FPlanData& D)
	{
		const wb::Plan& P = D.Plan;
		const wb::Map& Map = D.Snapshot->map->map;
		TArray<EWbPartKind> Kinds;
		TArray<int32> Items;
		for (int32 i = 0; i < int32(P.items.size()); ++i)
		{
			const wb::PlanItem& It = P.items[size_t(i)];
			if (It.what != wb::PlanWhat::Road || It.action == wb::PlanAction::Remove || !Map.has_tile(It.x, It.y)) { continue; }
			const double G = 0.25 * (Map.corner(It.x, It.y) + Map.corner(It.x + 1, It.y) + Map.corner(It.x + 1, It.y + 1) + Map.corner(It.x, It.y + 1));
			const bool bDeck = It.layer == wb::kLayerBridge;
			D.RouteNodes.Add(FVector(It.x * 8.0 + 4.0, It.y * 8.0 + 4.0, bDeck ? double(It.level) : G));
			D.RouteGround.Add(float(G));
			D.RouteHalf.Add(FIntPoint(It.x * 2 + 1, It.y * 2 + 1));
			D.RouteItems.Add(i);
			Kinds.Add(bDeck ? EWbPartKind::Bridge : Map.tile(It.x, It.y).track != 0 ? EWbPartKind::Crossing : EWbPartKind::Road);
			Items.Add(i);
		}
		const int32 N = D.RouteNodes.Num();
		if (N < 2) { return; }
		D.bRoadLine = true;
		TArray<double> Dist;
		Dist.Add(0.0);
		double Steepest = 0.0;
		for (int32 k = 1; k < N; ++k)
		{
			const double Len = FVector::Dist2D(D.RouteNodes[k], D.RouteNodes[k - 1]);
			Dist.Add(Dist.Last() + Len);
			const double Dz = D.RouteNodes[k].Z - D.RouteNodes[k - 1].Z;
			(Dz > 0.0 ? D.RiseM : D.FallM) += FMath::Abs(Dz);
			if (Len > 0.1 && FMath::Abs(Dz) > 0.01) { Steepest = FMath::Max(Steepest, FMath::Abs(Dz) / Len); }
		}
		D.LengthM = Dist.Last();
		D.StartM = D.RouteNodes[0].Z;
		D.EndM = D.RouteNodes.Last().Z;
		D.SteepestOneIn = Steepest > 0.0 ? FMath::RoundToInt32(1.0 / Steepest) : 0;
		for (int32 k = 0; k < N; ++k)
		{
			const wb::PlanItem& It = P.items[size_t(Items[k])];
			FWbProfilePoint Pt;
			Pt.DistM = float(Dist[k]);
			Pt.GroundM = D.RouteGround[k];
			Pt.TrackM = float(D.RouteNodes[k].Z);
			Pt.Layer = Kinds[k] == EWbPartKind::Bridge ? 1 : 0;
			Pt.bBad = It.bad;
			if (Map.tile(It.x, It.y).water_level != wb::kNoWater) { Pt.WaterM = float(Map.tile(It.x, It.y).water_level); }
			D.Profile.Add(Pt);
		}
		for (int32 k = 0; k < N; )
		{
			int32 e = k;
			while (e + 1 < N && Kinds[e + 1] == Kinds[k]) { ++e; }
			FWbBuildPart Part;
			Part.Kind = Kinds[k];
			Part.FromM = Dist[k];
			Part.ToM = Dist[e];
			Part.LengthM = FMath::Max(8.0, Part.ToM - Part.FromM + 8.0);
			Part.Tiles = e - k + 1;
			for (int32 j = k; j <= e; ++j)
			{
				const wb::PlanItem& It = P.items[size_t(Items[j])];
				Part.Cost += It.cost;
				Part.bBad |= It.bad;
				if (Part.Kind == EWbPartKind::Bridge) { Part.ExtentM = FMath::Max(Part.ExtentM, D.RouteNodes[j].Z - D.RouteGround[j]); }
			}
			const FVector M = D.RouteNodes[(k + e) / 2];
			Part.MapPos = FVector(M.X, M.Y, M.Z + 2.0);
			Part.Label = Part.Kind == EWbPartKind::Bridge ? FString::Printf(TEXT("Road bridge · %s · %s tall"), *Metres(Part.LengthM), *Metres(Part.ExtentM))
				: Part.Kind == EWbPartKind::Crossing ? FString(TEXT("Level crossing")) : FString::Printf(TEXT("Road · %s"), *Metres(Part.LengthM));
			Part.bTag = Part.Kind == EWbPartKind::Bridge;
			D.Parts.Add(MoveTemp(Part));
			k = e + 1;
		}
		// roads-core's own parts and profile (docs/core/api.md 24, on main since 234ebe64) win where it gives them.
		if (!P.parts.empty())
		{
			TArray<FWbBuildPart> Core;
			double At = 0.0;
			for (const wb::PlanPart& CP : P.parts)
			{
				FWbBuildPart Part;
				Part.Kind = CP.kind == wb::PartKind::Bridge ? EWbPartKind::Bridge : CP.kind == wb::PartKind::Crossing ? EWbPartKind::Crossing : EWbPartKind::Road;
				Part.Tiles = CP.tiles;
				Part.LengthM = CP.length_m;
				Part.ExtentM = CP.extent_m;
				Part.Cost = CP.cost;
				Part.bBad = CP.bad;
				Part.FromM = At;
				Part.ToM = At + CP.length_m;
				At = Part.ToM;
				const int32 S0 = Items.Find(CP.first_item), S1 = Items.Find(CP.last_item);
				const FVector M = S0 != INDEX_NONE && S1 != INDEX_NONE ? D.RouteNodes[(S0 + S1) / 2] : D.RouteNodes[0];
				Part.MapPos = FVector(M.X, M.Y, M.Z + 2.0);
				const FString Len = Metres(Part.LengthM), Ext = Metres(Part.ExtentM);
				Part.Label = Part.Kind == EWbPartKind::Bridge ? FString::Printf(TEXT("Road bridge · %s · %s tall"), *Len, *Ext)
					: Part.Kind == EWbPartKind::Crossing ? FString(TEXT("Level crossing")) : FString::Printf(TEXT("Road · %s"), *Len);
				Part.Why = CP.why == wb::Err::WaterInTheWay ? TEXT("over the water") : CP.why == wb::Err::TrackInTheWay ? TEXT("over the line") : CP.why == wb::Err::RoadInTheWay ? TEXT("over the road") : TEXT("");
				Part.bTag = Part.Kind == EWbPartKind::Bridge;
				Core.Add(MoveTemp(Part));
			}
			D.Parts = MoveTemp(Core);
		}
		if (P.profile.size() >= 2)
		{
			D.Profile.Reset();
			double CoreSteepest = 0.0;
			D.RiseM = D.FallM = 0.0;
			for (size_t k = 0; k < P.profile.size(); ++k)
			{
				const wb::ProfilePoint& Q = P.profile[k];
				FWbProfilePoint Pt;
				Pt.DistM = Q.dist_mm / 1000.0f;
				Pt.GroundM = Q.ground_mm / 1000.0f;
				Pt.WaterM = Q.water_mm == wb::kNoWaterMm ? -1.0e9f : Q.water_mm / 1000.0f;
				Pt.TrackM = Q.track_mm / 1000.0f;
				Pt.Layer = Q.layer == wb::kLayerBridge ? 1 : 0;
				Pt.bBad = Q.bad;
				if (k > 0)
				{
					const double Dz = (Q.track_mm - P.profile[k - 1].track_mm) / 1000.0, Dd = (Q.dist_mm - P.profile[k - 1].dist_mm) / 1000.0;
					(Dz > 0.0 ? D.RiseM : D.FallM) += FMath::Abs(Dz);
					if (Dd > 0.1 && FMath::Abs(Dz) > 0.01) { CoreSteepest = FMath::Max(CoreSteepest, FMath::Abs(Dz) / Dd); }
				}
				D.Profile.Add(Pt);
			}
			D.LengthM = D.Profile.Last().DistM;
			D.StartM = D.Profile[0].TrackM;
			D.EndM = D.Profile.Last().TrackM;
			D.SteepestOneIn = CoreSteepest > 0.0 ? FMath::RoundToInt32(1.0 / CoreSteepest) : 0;
		}
	}

	/**
	 * A canal drag's line (docs/ui/building.md 4): tile by tile, the water's level, and a lock where it climbs (core 4's
	 * waterway puts them in), so the strip and the side profile say the same of a canal as of track.
	 */
	void ComputeCanalLine(AWbBuild::FPlanData& D)
	{
		const wb::Plan& P = D.Plan;
		const wb::Map& Map = D.Snapshot->map->map;
		TArray<int32> Items;
		for (int32 i = 0; i < int32(P.items.size()); ++i)
		{
			const wb::PlanItem& It = P.items[size_t(i)];
			if ((It.what != wb::PlanWhat::Canal && It.what != wb::PlanWhat::Lock) || It.action == wb::PlanAction::Remove || !Map.has_tile(It.x, It.y)) { continue; }
			const double G = 0.25 * (Map.corner(It.x, It.y) + Map.corner(It.x + 1, It.y) + Map.corner(It.x + 1, It.y + 1) + Map.corner(It.x, It.y + 1));
			D.RouteNodes.Add(FVector(It.x * 8.0 + 4.0, It.y * 8.0 + 4.0, double(It.level) + (It.what == wb::PlanWhat::Lock ? double(It.rail) : 0.0)));
			D.RouteGround.Add(float(G));
			D.RouteHalf.Add(FIntPoint(It.x * 2 + 1, It.y * 2 + 1));
			D.RouteItems.Add(i);
			Items.Add(i);
		}
		const int32 N = Items.Num();
		if (N < 2) { return; }
		D.bRoadLine = true;   // (the same use: parts, profile and contours; the canal's own ghost draws it)
		double Dist = 0.0;
		for (int32 k = 0; k < N; ++k)
		{
			const wb::PlanItem& It = P.items[size_t(Items[k])];
			if (k > 0)
			{
				Dist += FVector::Dist2D(D.RouteNodes[k], D.RouteNodes[k - 1]);
				const double Dz = D.RouteNodes[k].Z - D.RouteNodes[k - 1].Z;
				(Dz > 0.0 ? D.RiseM : D.FallM) += FMath::Abs(Dz);
			}
			FWbProfilePoint Pt;
			Pt.DistM = float(Dist);
			Pt.GroundM = D.RouteGround[k];
			Pt.TrackM = float(D.RouteNodes[k].Z);
			Pt.WaterM = Pt.TrackM;
			Pt.bBad = It.bad;
			D.Profile.Add(Pt);
		}
		D.LengthM = Dist + 8.0;
		D.StartM = D.RouteNodes[0].Z;
		D.EndM = D.RouteNodes.Last().Z;
		for (int32 k = 0; k < N; )
		{
			const bool bLock = P.items[size_t(Items[k])].what == wb::PlanWhat::Lock;
			int32 e = k;
			while (e + 1 < N && (P.items[size_t(Items[e + 1])].what == wb::PlanWhat::Lock) == bLock) { ++e; }
			FWbBuildPart Part;
			Part.Kind = bLock ? EWbPartKind::Lock : EWbPartKind::Canal;
			Part.Tiles = e - k + 1;
			Part.LengthM = Part.Tiles * 8.0;
			Part.FromM = D.Profile[k].DistM;
			Part.ToM = D.Profile[e].DistM + 8.0;
			for (int32 j = k; j <= e; ++j) { const wb::PlanItem& It = P.items[size_t(Items[j])]; Part.Cost += It.cost; Part.bBad |= It.bad; if (bLock) { Part.ExtentM = FMath::Max(Part.ExtentM, double(It.rail)); } }
			const FVector M = D.RouteNodes[(k + e) / 2];
			Part.MapPos = FVector(M.X, M.Y, M.Z + 3.0);
			Part.Label = bLock ? FString::Printf(TEXT("Lock · lifts %s"), *Metres(Part.ExtentM)) : FString::Printf(TEXT("Canal · %s"), *Metres(Part.LengthM));
			Part.bTag = bLock;
			D.Parts.Add(MoveTemp(Part));
			k = e + 1;
		}
	}

	/** build-lead: the plain surface piece of track nearest a point within MaxM (two tiles round it): its ref, distance, foot. */
	bool NearestPiece(const wb::Map& Map, const FVector2D& At, double MaxM, wb::PieceRef& OutRef, double& OutDist, FVector2D& OutFoot)
	{
		const FIntPoint C(FMath::FloorToInt32(At.X / 8.0), FMath::FloorToInt32(At.Y / 8.0));
		double Best = MaxM;
		bool bFound = false;
		for (int32 OY = -2; OY <= 2; ++OY)
		{
			for (int32 OX = -2; OX <= 2; ++OX)
			{
				const FIntPoint T = C + FIntPoint(OX, OY);
				if (!Map.has_tile(T.X, T.Y)) { continue; }
				const wb::Tile& Under = Map.tile(T.X, T.Y);
				for (int32 Pc = 0; Pc < wb::kPieceCount; ++Pc)
				{
					if ((Under.track & (1u << Pc)) == 0 || wb::surface_piece_in_conflict(Under.track, wb::Piece(Pc))) { continue; }
					const FVector2D A(T.X * 8.0 + wb::kEdgeHx[wb::kPieceEndA[Pc]] * 4.0, T.Y * 8.0 + wb::kEdgeHy[wb::kPieceEndA[Pc]] * 4.0);
					const FVector2D B(T.X * 8.0 + wb::kEdgeHx[wb::kPieceEndB[Pc]] * 4.0, T.Y * 8.0 + wb::kEdgeHy[wb::kPieceEndB[Pc]] * 4.0);
					const double U = FMath::Clamp(FVector2D::DotProduct(At - A, B - A) / (B - A).SizeSquared(), 0.0, 1.0);
					const FVector2D Foot = A + (B - A) * U;
					const double D = FVector2D::Distance(At, Foot);
					if (D < Best) { Best = D; OutRef = wb::make_ref(Map.tile_index(T.X, T.Y), wb::kLayerSurface, wb::Piece(Pc), 0); OutDist = D; OutFoot = Foot; bFound = true; }
				}
			}
		}
		return bFound;
	}

	wb::tool::DragOptions TrackOptions(const FWbTrackAsk& Ask)
	{
		wb::tool::DragOptions O;
		O.bend_late = Ask.bBendLate;
		O.profile = Ask.Mode == EWbHeightMode::Level ? wb::tool::Profile::StayLevel : wb::tool::Profile::FollowGround;
		O.rail = Ask.bGuideway ? wb::kRailMaglev : wb::kRailPlain;   // rail (the decades)
		O.elevated = Ask.bGuideway;   // the guideway on pylons, about 9 m up (docs/core/api.md 17.8)
		// rail (the decades): the widest big curve that fits at each bend (docs/core/api.md 8.1): a bend with no room for one
		// (100 m on track) keeps its 45 degree kinks.
		O.curve_radius_m = 0;
		// Night 5 (deterministic building, docs/mechanics/02): three curve sizes, the player's rules on the plan (kinks a
		// tile apart, no 90 degree corners), roads bridged or tunnelled unless Alt asks for a level crossing.
		O.curve_size = FMath::Clamp(Ask.CurveSize, 0, 3);
		O.player = true;
		O.bridge_roads = true;
		O.level_crossing = Ask.bLevelCrossing;
		O.end_level = Ask.EndLevel;
		O.buy_buildings = Ask.bBuy;
		O.tracks = Ask.bGuideway ? 1 : Ask.Tracks;
		O.station_throat = !Ask.bGuideway && Ask.Tracks == 1;   // build-core 25.8: a drag onto a platform end lays the station's throat
		O.signal_every = Ask.bGuideway ? 0 : Ask.SignalEvery;
		O.grade_tiles = FMath::Clamp(Ask.Grade, 1, 8);   // build-core's spec 19 (docs/core/api.md 25)
		if (Ask.Mode == EWbHeightMode::NoStructures)
		{
			wb::tool::ForceStretch All;   // the whole route on the land: banks and cuttings only
			All.x0 = 0; All.y0 = 0; All.x1 = 1 << 20; All.y1 = 1 << 20;
			All.kind = wb::tool::Force::Ground;
			O.force.push_back(All);
		}
		return O;
	}

	/** One plan of a track drag, with its line; when refused and asked, the fixes that build (docs/ui/building.md 3.5). Any thread. */
	TSharedPtr<AWbBuild::FPlanData> PlanTrack(const FWbRailSim& Sim, const std::shared_ptr<const wb::Snapshot>& Snap, const FWbTrackAsk& Ask, bool bFixes)
	{
		const double T0 = FPlatformTime::Seconds();
		TSharedPtr<AWbBuild::FPlanData> D = MakeShared<AWbBuild::FPlanData>();
		D->Snapshot = Snap;
		D->Ask = Ask;
		const wb::Map& Map = Snap->map->map;
		wb::tool::Node From, To;
		From.hx = Ask.From.X; From.hy = Ask.From.Y;
		To.hx = Ask.To.X; To.hy = Ask.To.Y;
		const wb::tool::DragOptions O = TrackOptions(Ask);
		D->Reached = To;
		// build-lead (night 4): a drag that begins and ends beside a line (both within ~6 m of it, not on it), running along
		// it, is a passing loop (build-core 25.11): points at both ends, signals, one command. The side is the pointer's.
		// Night 5: Ctrl-drag along a line lays a second track beside it, one track-spacing over on the side the drag began
		// (docs/mechanics/02 "Night 5"): no points, at the line's levels; not beside a wide curve.
		if (!Ask.bGuideway && Ask.bParallel && FVector2D::Distance(Ask.PressMap, Ask.PointerMap) > 12.0)
		{
			wb::PieceRef RA = 0, RB = 0;
			double DA = 0.0, DB = 0.0;
			FVector2D LA, LB;
			if (NearestPiece(Map, Ask.PressMap, 16.0, RA, DA, LA) && NearestPiece(Map, Ask.PointerMap, 16.0, RB, DB, LB) && RA != RB)
			{
				// The side: where the press was, beside the line; pressed on it, where the pointer is.
				const FVector2D Dir = (LB - LA).GetSafeNormal(), Off = DA > 2.0 || DB <= 2.0 ? Ask.PressMap - LA : Ask.PointerMap - LB;
				const bool bLeft = (Dir.X * Off.Y - Dir.Y * Off.X > 0.0) != Ask.bLoopFlip;
				std::string Why;
				wb::Command Twin = Sim.ParallelTrack(Map, RA, RB, bLeft, O, &Why);
				D->bLoop = true;   // (its own shape: no kinks retried, no other fixes than the other side)
				if (Twin.type != wb::CmdType::Nop && !Twin.ext.empty()) { D->Command = MoveTemp(Twin); }
				else { D->Command = wb::Command(); D->Command.type = wb::CmdType::LayTrack; D->LoopWhy = UTF8_TO_TCHAR(Why.c_str()); }
			}
		}
		if (!D->bLoop && !Ask.bGuideway && Ask.Tracks == 1 && Ask.bFromOpen && FVector2D::Distance(Ask.PressMap, Ask.PointerMap) > 60.0)
		{
			wb::PieceRef RA = 0, RB = 0;
			double DA = 0.0, DB = 0.0;
			FVector2D LA, LB;
			if (NearestPiece(Map, Ask.PressMap, 13.0, RA, DA, LA) && NearestPiece(Map, Ask.PointerMap, 13.0, RB, DB, LB) && DA > 2.0 && DB > 2.0 && RA != RB)
			{
				// Which side: the press point against the line from A's foot to B's.
				const FVector2D Dir = (LB - LA).GetSafeNormal(), Off = Ask.PressMap - LA;
				const bool bLeft = (Dir.X * Off.Y - Dir.Y * Off.X > 0.0) != Ask.bLoopFlip;
				std::string Why;
				wb::Command Loop = Sim.PassingLoop(Map, RA, RB, bLeft, O, &Why);
				if (Loop.type != wb::CmdType::Nop)
				{
					D->Command = MoveTemp(Loop);
					D->bLoop = true;
				}
				else { D->LoopWhy = UTF8_TO_TCHAR(Why.c_str()); }
			}
		}
		if (!D->bLoop)
		{
			D->Command = Ask.bFindWay && !Ask.bGuideway ? Sim.RouteTrack(Map, From, To, O, &D->Reached)
				: Ask.Tracks == 1 && !Ask.bGuideway ? Sim.DragJoin(Map, From, To, O, &D->Reached) : Sim.DragTrack(Map, From, To, O, &D->Reached);
		}
		D->Plan = Sim.Plan(D->Command);
		// Night 5: a plain drag beside a line whose passing loop cannot go in (its points on track a train holds, a line
		// that bends at the ends) lays the second track without points instead.
		const bool bLoopTried = D->bLoop || !D->LoopWhy.IsEmpty();
		if (bLoopTried && !Ask.bParallel && !Ask.bGuideway && Ask.Tracks == 1 && (!D->Plan.ok() || D->Command.ext.empty()))
		{
			wb::PieceRef RA = 0, RB = 0;
			double DA = 0.0, DB = 0.0;
			FVector2D LA, LB;
			if (NearestPiece(Map, Ask.PressMap, 13.0, RA, DA, LA) && NearestPiece(Map, Ask.PointerMap, 13.0, RB, DB, LB) && RA != RB)
			{
				const FVector2D Dir = (LB - LA).GetSafeNormal(), Off = Ask.PressMap - LA;
				const bool bLeft = (Dir.X * Off.Y - Dir.Y * Off.X > 0.0) != Ask.bLoopFlip;
				std::string Why;
				wb::Command Twin = Sim.ParallelTrack(Map, RA, RB, bLeft, O, &Why);
				if (Twin.type != wb::CmdType::Nop && !Twin.ext.empty())
				{
					wb::Plan TwinPlan = Sim.Plan(Twin);
					if (TwinPlan.ok()) { D->Command = MoveTemp(Twin); D->Plan = MoveTemp(TwinPlan); D->bLoop = true; }
				}
			}
		}
		// Track with a curve that cannot be built (its tiles differ from the kinks') is tried again with its kinks, so a
		// drag that builds without curves still builds. The guideway turns only on curves.
		if (!Ask.bGuideway && !Ask.bFindWay && !D->bLoop && !D->Plan.ok())
		{
			wb::tool::DragOptions Kinks = O;
			Kinks.curve_radius_m = -1;
			Kinks.curve_size = -1;   // night 5: the size asks for curves; the retry is without
			wb::tool::Node KinkReached = To;
			wb::Command KinkCommand = Sim.DragTrack(Map, From, To, Kinks, &KinkReached);
			wb::Plan KinkPlan = Sim.Plan(KinkCommand);
			if (KinkPlan.ok()) { D->Command = MoveTemp(KinkCommand); D->Plan = MoveTemp(KinkPlan); D->Reached = KinkReached; }
		}
		ComputeLine(*D, Sim.Content());
		if (bFixes && !D->Plan.ok() && D->bLine)
		{
			// The alternatives in the order of docs/ui/building.md 3.5: the other bend, keeping level, back to the tool's
			// own end height; then stopping before the first piece that cannot be built.
			TArray<TPair<FWbTrackAsk, FString>> Tries;
			FWbTrackAsk A = Ask;
			if (D->bLoop) { A.bLoopFlip = !Ask.bLoopFlip; Tries.Add({ A, Ask.bParallel ? TEXT("The other side of the line") : TEXT("The loop on the other side") }); A = Ask; }
			else if (!Ask.bFindWay && !Ask.bGuideway) { A.bFindWay = true; Tries.Add({ A, TEXT("Going round") }); A = Ask; }   // build-core's route_track first
			A.bBendLate = !Ask.bBendLate;
			Tries.Add({ A, A.bBendLate ? TEXT("Slant first") : TEXT("Straight first") });
			if (Ask.Mode != EWbHeightMode::Level) { A = Ask; A.Mode = EWbHeightMode::Level; Tries.Add({ A, TEXT("Keep level") }); }
			if (Ask.EndLevel >= 0) { A = Ask; A.EndLevel = -1; Tries.Add({ A, TEXT("The tool's end height") }); }
			const bool bHouses = D->Plan.problems.end() != std::find_if(D->Plan.problems.begin(), D->Plan.problems.end(), [](const wb::PlanProblem& Pr) { return Pr.code == wb::Err::ObjectInTheWay; });
			if (bHouses && !Ask.bBuy) { A = Ask; A.bBuy = true; Tries.Add({ A, TEXT("Buying the houses") }); }
			// Night 5: a road with no room to bridge it is crossed on the level only when asked: the fix asks (Alt does too).
			const bool bRoad = D->Plan.problems.end() != std::find_if(D->Plan.problems.begin(), D->Plan.problems.end(), [](const wb::PlanProblem& Pr) { return Pr.code == wb::Err::RoadNeedsBridge; });
			if (bRoad && !Ask.bLevelCrossing) { A = Ask; A.bLevelCrossing = true; Tries.Insert({ A, TEXT("A level crossing") }, 0); }
			int32 Found = 0;
			for (const TPair<FWbTrackAsk, FString>& Try : Tries)
			{
				TSharedPtr<AWbBuild::FPlanData> Alt = PlanTrack(Sim, Snap, Try.Key, false);
				if (!Alt->Plan.ok() || Alt->Plan.items.empty()) { continue; }
				D->Fixes.Add({ Found == 0 ? TEXT("Enter") : TEXT(""), FString::Printf(TEXT("%s builds it · %s"), *Try.Value, *Money(Alt->Plan.cost)), Alt->Plan.cost });
				D->FixAsks.Add(Try.Key);
				if (++Found >= 2) { break; }
			}
			// Stop before the first piece that cannot be built.
			int32 FirstBad = MAX_int32;
			for (const wb::PlanProblem& Pr : D->Plan.problems)
			{
				// ClimbTooSteep: the core names the last node the line can keep (PlanProblem::node); cut there.
				const int32 Step = Pr.code == wb::Err::ClimbTooSteep && Pr.node >= 0 ? Pr.node : D->RouteItems.Find(Pr.item);
				if (Step != INDEX_NONE) { FirstBad = FMath::Min(FirstBad, Step); }
			}
			for (int32 k = 0; k < D->RouteItems.Num() && FirstBad == MAX_int32; ++k) { if (D->RouteItems[k] >= 0 && D->Plan.items[size_t(D->RouteItems[k])].bad) { FirstBad = k; } }
			if (FirstBad != MAX_int32 && FirstBad >= 2)
			{
				A = Ask;
				A.To = D->RouteHalf[FirstBad];
				A.EndLevel = -1;
				TSharedPtr<AWbBuild::FPlanData> Alt = PlanTrack(Sim, Snap, A, false);
				if (Alt->Plan.ok() && !Alt->Plan.items.empty())
				{
					D->Fixes.Add({ TEXT("Enter"), FString::Printf(TEXT("Stop before it · %s · %s"), *Metres(Alt->LengthM), *Money(Alt->Plan.cost)), Alt->Plan.cost });
					D->FixAsks.Add(A);
				}
			}
		}
		D->Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		return D;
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
	// build-lead: a recording's or a test's starting track options (the interface's chips set them in play).
	State.Tracks = FMath::Clamp(FMath::RoundToInt32(FWbTune::Get().F(TEXT("build.tracks"), 1.0f)), 1, 2);
	State.SignalEvery = FMath::Clamp(FMath::RoundToInt32(FWbTune::Get().F(TEXT("build.signal_every"), 0.0f)), 0, 64);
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
		SetBendLate(Option == 1 || Option == 3);   // build-lead: the options are the shape only; height is SetHeightMode (E)
		State.bFindWay = Option == 2;              // 2: find a way round (route_track)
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
	State.Parts.Reset();
	State.Profile.Reset();
	State.Fixes.Reset();
	State.LengthM = State.StartM = State.EndM = State.RiseM = State.FallM = 0.0;
	State.SteepestOneIn = 0;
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

// Night 5 (track): what Ctrl and Alt do held during a track drag, also settable from the console for scripts and films.
static int32 GWbBuildParallel = 0;
static FAutoConsoleVariableRef CVarWbBuildParallel(TEXT("wb.build.parallel"), GWbBuildParallel, TEXT("1: track drags lay a second track beside the line (as Ctrl held)"));
static int32 GWbBuildLevelCrossing = 0;
static FAutoConsoleVariableRef CVarWbBuildLevelCrossing(TEXT("wb.build.levelcrossing"), GWbBuildLevelCrossing, TEXT("1: track drags cross roads on the level (as Alt held)"));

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
	// build-lead (night 4): turning a station, depot or airport is no longer R (the camera's tilt): the player's "tool.rotate"
	// key, by default the full stop, or Ctrl + the wheel.
	const bool bCtrl = PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl);
	{
		const bool bAlt = PC->IsInputKeyDown(EKeys::LeftAlt) || PC->IsInputKeyDown(EKeys::RightAlt);
		const bool bTrackTool = State.Tool == EWbBuildTool::Track;
		const bool bPar = bTrackTool && (bCtrl || GWbBuildParallel != 0), bLx = bTrackTool && (bAlt || GWbBuildLevelCrossing != 0);
		if (bPar != State.bParallel || bLx != State.bLevelCrossing) { State.bParallel = bPar; State.bLevelCrossing = bLx; bDirty = true; }
	}
	const bool bTurnKey = PC->WasInputKeyJustPressed(AWbCameraPawn::KeyFor ? AWbCameraPawn::KeyFor(12, EKeys::Period) : FKey(EKeys::Period))
		|| (bCtrl && (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) || PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)));
	if (UsesRotateKey() && bTurnKey && !bUiOn)   // with the interface on, its T calls Turn() (docs/ui/keys.md)
	{
		State.DepotTurn = (State.DepotTurn + 1) & 3;   // build-lead: a station's own turn too (not the track's shape)
		bDirty = true;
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
			if (PC->WasInputKeyJustPressed(EKeys::L)) { SetHeightMode(State.HeightMode == EWbHeightMode::Level ? EWbHeightMode::Follow : EWbHeightMode::Level); }
			if (PC->WasInputKeyJustPressed(EKeys::Two)) { SetTracks(State.Tracks == 2 ? 1 : 2); }          // build-lead: double track
			if (PC->WasInputKeyJustPressed(EKeys::Eight)) { SetSignalEvery(State.SignalEvery > 0 ? 0 : 8); }  // and signals every 8
			if (PC->WasInputKeyJustPressed(EKeys::LeftBracket)) { SetPlatformTiles(State.PlatformTiles - 1); bPlatformLengthSet = true; }
			if (PC->WasInputKeyJustPressed(EKeys::RightBracket)) { SetPlatformTiles(State.PlatformTiles + 1); bPlatformLengthSet = true; }
		}
	}
	// build-lead (quality pass): during a track drag the end goes up or down a metre (PgUp, PgDn), and F takes the fix the
	// tool offers for a refused plan (docs/ui/building.md 3.3, 3.5); without the interface E cycles the height mode.
	if ((State.Tool == EWbBuildTool::Track || State.Tool == EWbBuildTool::Road) && State.bDragging && !bUiOn)   // with the interface on, its keys call the setters
	{
		// Never a camera key (W A S D, Q E, R F, Z X, G): PgUp/PgDn the end, Enter the fix, H the height, B the shape.
		if (PC->WasInputKeyJustPressed(EKeys::PageUp)) { NudgeEndLevel(+1); }
		if (PC->WasInputKeyJustPressed(EKeys::PageDown)) { NudgeEndLevel(-1); }
		if (PC->WasInputKeyJustPressed(EKeys::Enter) && !State.bOk && State.Fixes.Num() > 0) { ApplyFix(0); }
		if (PC->WasInputKeyJustPressed(EKeys::H)) { CycleHeightMode(); }
	}
	// build-lead: the road's shape (one corner, or the way round) is a named choice the interface toggles (W:
	// ToggleRoadShape), no longer a hidden Shift; without the interface W toggles it here.
	if (!bUiOn && State.Tool == EWbBuildTool::Road && PC->WasInputKeyJustPressed(EKeys::B)) { ToggleRoadShape(); }
	// night5 roads tool: one build-tool model (drag, see it and its price, release or Enter builds, Esc cancels): Enter
	// during a road drag builds what the preview shows when it can be built (a refused one keeps Enter for its fix).
	if (State.Tool == EWbBuildTool::Road && State.bDragging && State.bOk && PC->WasInputKeyJustPressed(EKeys::Enter)) { bRoadEnter = true; }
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

	// night5 roads tool: with the road tool in hand, a right drag that starts on a road takes the road up along the drag
	// (the same drag, preview and price as building; the right button is the tool's for it, not the view's turn).
	{
		const bool bRightNow = PC->IsInputKeyDown(EKeys::RightMouseButton);
		if (bRoadRemoveDrag && ((!bRightNow && !bWasDown) || State.Tool != EWbBuildTool::Road)) { bRoadRemoveDrag = false; }   // over (its release was handled)
		if (State.Tool == EWbBuildTool::Road && bRightNow && !bRoadRightWas && !State.bDragging && !bDown && State.bPointerOnLand)
		{
			const std::shared_ptr<const wb::Snapshot> RSnap = Sim->Snapshot();
			bool bOnRoad = false;
			if (RSnap && RSnap->map)
			{
				const FIntPoint RT(FMath::FloorToInt32(State.PointerMap.X / 8.0), FMath::FloorToInt32(State.PointerMap.Y / 8.0));
				SnapToRoad(RSnap->map->map, FVector2D(State.PointerMap.X, State.PointerMap.Y), RT, FMath::Clamp(MetresPerPixel() * 16.0, 5.0, 40.0), bOnRoad);
			}
			bRoadRemoveDrag = bOnRoad;
		}
		if (bRoadRemoveDrag) { bDown = bRightNow; }
		bRoadRightWas = bRightNow;
	}
	const bool bPressed = bDown && !bWasDown, bReleased = !bDown && bWasDown;
	UpdateRibbon();
	// build-lead: contours still to fill in round the plan or the pointer: the ghost again this frame (cheap with them cached).
	if (bContoursPending && LayT < 0.0 && State.Tool != EWbBuildTool::None) { bContoursPending = false; BuildGhost(); }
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
	const bool bRoadSnap = State.Tool == EWbBuildTool::RoadStop && wb::part_is_drive_through(State.RoadStopKind);
	if (bRoadSnap)
	{
		RoadTile = SnapToRoad(Map, PointerXY, Tile, FMath::Clamp(MetresPerPixel() * 16.0, 5.0, 40.0), State.bSnapped);
	}
	if (State.Tool == EWbBuildTool::Road)
	{
		// build-lead: the road drag runs node to node in eight headings, like track (roads-core, docs/core/api.md 24.4).
		Node = SnapToRoadNode(Map, PointerXY, Node, FMath::Clamp(MetresPerPixel() * 16.0, 4.0, 32.0), State.bSnapped);
		EndNode = FIntPoint(Node.hx, Node.hy);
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
		if (bRoadRemoveDrag) { bool bOnRoad = false; StartTile = SnapToRoad(Map, PointerXY, Tile, FMath::Clamp(MetresPerPixel() * 16.0, 5.0, 40.0), bOnRoad); }   // night5 roads tool
		PlannedTo = FIntPoint(MIN_int32, 0);
		State.EndNudge = 0;   // build-lead: a new drag starts at the tool's own heights
		bBuyHouses = false;   // and buys nothing until the player takes that fix
		bLoopFlip = false;
		FixEnd = FixEndFor = FIntPoint(MIN_int32, 0);
		PressMap = FVector2D(State.PointerMap.X, State.PointerMap.Y);
		bStartOnTrack = State.bSnapped;
		LastPainted = FIntPoint(MIN_int32, 0);
	}
	// build-lead: a drag that starts on open land starts from the edge of the pressed tile that suits the way it goes (a
	// node is an edge's middle, and the nearest one to the press may face the wrong way: a north-south drag from an east
	// edge cannot run straight and was cut short). On track it starts where it snapped.
	if ((State.Tool == EWbBuildTool::Track || State.Tool == EWbBuildTool::Road) && State.bDragging && !bStartOnTrack)
	{
		const FVector2D Dir = FVector2D(State.PointerMap.X, State.PointerMap.Y) - PressMap;
		if (Dir.Size() > 6.0)
		{
			const FVector2D U = Dir.GetSafeNormal();
			const FIntPoint T(FMath::FloorToInt32(PressMap.X / 8.0), FMath::FloorToInt32(PressMap.Y / 8.0));
			FIntPoint Best = StartNode;
			double BestScore = 1e18;
			for (int32 E = 0; E < 4; ++E)
			{
				const FIntPoint N(2 * T.X + wb::kEdgeHx[E], 2 * T.Y + wb::kEdgeHy[E]);
				const FVector2D Off = NodeXY(N.X, N.Y) - PressMap;
				const double Along = FVector2D::DotProduct(Off, U), Across = FMath::Abs(Off.X * U.Y - Off.Y * U.X);
				const double Score = Across + (Along > 0.0 ? Along * 0.6 : 0.0);
				if (Score < BestScore) { BestScore = Score; Best = N; }
			}
			if (Best != StartNode) { StartNode = Best; bDirty = true; }
		}
	}
	// night5 roads tool: a road drag that starts on a road leaves the road's tile by the edge that suits the way it goes,
	// so a side road leaves square (a T with straight arms). From the road's own node it had to start with a 45 degree
	// piece through the junction, which the layout rules refuse (the drag drew a paved square at the junction).
	if (State.Tool == EWbBuildTool::Road && State.bDragging && bStartOnTrack && !bRoadRemoveDrag)
	{
		if (bPressed) { RoadPressNode = StartNode; }
		const FVector2D Dir = FVector2D(State.PointerMap.X, State.PointerMap.Y) - PressMap;
		if (Dir.Size() > 6.0)
		{
			// The road tile at the node it snapped to (of the two tiles that share the node, the one with road nearest the press).
			const FIntPoint SN = RoadPressNode;
			const bool bNS = (SN.X & 1) != 0;   // a south or north edge's node
			const FIntPoint TA = bNS ? FIntPoint((SN.X - 1) / 2, SN.Y / 2 - 1) : FIntPoint(SN.X / 2 - 1, (SN.Y - 1) / 2);
			const FIntPoint TB = bNS ? FIntPoint((SN.X - 1) / 2, SN.Y / 2) : FIntPoint(SN.X / 2, (SN.Y - 1) / 2);
			const auto Dist = [this](const FIntPoint& Q) { return FVector2D::Distance(FVector2D(Q.X * 8.0 + 4.0, Q.Y * 8.0 + 4.0), PressMap); };
			const bool bA = HasRoad(Map, TA.X, TA.Y), bB = HasRoad(Map, TB.X, TB.Y);
			if (bA || bB)
			{
				const FIntPoint T = bA && bB ? (Dist(TA) <= Dist(TB) ? TA : TB) : bA ? TA : TB;
				const FVector2D U = Dir.GetSafeNormal(), From(T.X * 8.0 + 4.0, T.Y * 8.0 + 4.0);
				FIntPoint Best = StartNode;
				double BestScore = 1e18;
				for (int32 E = 0; E < 4; ++E)
				{
					const FIntPoint N(2 * T.X + wb::kEdgeHx[E], 2 * T.Y + wb::kEdgeHy[E]);
					const FVector2D Off = NodeXY(N.X, N.Y) - From;
					const double Along = FVector2D::DotProduct(Off, U), Across = FMath::Abs(Off.X * U.Y - Off.Y * U.X);
					const double Score = Across - Along;   // the edge the way it goes (the road's tile is the junction)
					if (Score < BestScore) { BestScore = Score; Best = N; }
				}
				if (Best != StartNode) { StartNode = Best; bDirty = true; }
			}
		}
	}
	// What the pointer asks for now, as one key: plan again only when it changes (or the track did, or an option).
	FIntPoint Key = bTrackTool || State.Tool == EWbBuildTool::Road ? FIntPoint(Node.hx, Node.hy) : Tile;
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
		// build-lead (night 4): "depot placement orientation is tricky": the door faces the track by itself. A neighbour whose
		// track ends at (or passes through) the shared edge's middle first, an end of track before a through line; else the
		// nearest node of track within four tiles; else the edge nearest the pointer. T turns it on from there.
		{
			int32 BestScore = MAX_int32;
			for (int32 e = 0; e < 4; ++e)
			{
				const FIntPoint N(2 * Tile.X + wb::kEdgeHx[e], 2 * Tile.Y + wb::kEdgeHy[e]);
				int32 Pieces = 0;
				for (int32 TY = (N.Y - 1) / 2; TY <= N.Y / 2; ++TY)
				{
					for (int32 TX = (N.X - 1) / 2; TX <= N.X / 2; ++TX)
					{
						if ((TX == Tile.X && TY == Tile.Y) || !Map.has_tile(TX, TY)) { continue; }
						const uint32 Bits = Map.tile(TX, TY).track;
						for (int32 Pc = 0; Pc < wb::kPieceCount && Bits; ++Pc)
						{
							if ((Bits & (1u << Pc)) == 0) { continue; }
							for (const wb::Edge E2 : { wb::kPieceEndA[Pc], wb::kPieceEndB[Pc] }) { Pieces += FIntPoint(2 * TX + wb::kEdgeHx[E2], 2 * TY + wb::kEdgeHy[E2]) == N ? 1 : 0; }
						}
					}
				}
				if (Pieces == 0) { continue; }
				const int32 Score = (Pieces == 1 ? 0 : 10) + (e == Edge ? 0 : 1);
				if (Score < BestScore) { BestScore = Score; Edge = e; }
			}
			if (BestScore == MAX_int32)
			{
				double BestD = 4.5 * 8.0;
				for (int32 TY = Tile.Y - 4; TY <= Tile.Y + 4; ++TY)
				{
					for (int32 TX = Tile.X - 4; TX <= Tile.X + 4; ++TX)
					{
						if (!Map.has_tile(TX, TY) || Map.tile(TX, TY).track == 0 || (TX == Tile.X && TY == Tile.Y)) { continue; }
						const double Dist = FVector2D::Distance(FVector2D(TX, TY), FVector2D(Tile.X, Tile.Y)) * 8.0;
						if (Dist >= BestD) { continue; }
						BestD = Dist;
						const int32 DX = TX - Tile.X, DY = TY - Tile.Y;
						Edge = FMath::Abs(DX) > FMath::Abs(DY) ? (DX > 0 ? 1 : 3) : (DY > 0 ? 2 : 0);   // east, west, north, south
					}
				}
			}
		}
		Edge = (Edge + State.DepotTurn) & 3;   // T turns it on from there
		Key = FIntPoint(Tile.X * 4 + Edge, Tile.Y);
	}
	// A signal: the piece of track under the pointer, and which of its ends the pointer is nearer to (the signal stands
	// there, facing trains that run towards it); or, dragged on to another node, a row of them along the track.
	int32 SigPiece = -1, SigLayer = 0, SigDir = 0;
	FIntPoint SigTile = Tile;
	if (State.Tool == EWbBuildTool::Signal)
	{
		const bool bRow = State.bDragging && StartNode != FIntPoint(Node.hx, Node.hy);
		if (bRow)
		{
			Key = FIntPoint(Node.hx + 1000000, Node.hy);
		}
		else if (Map.has_tile(Tile.X, Tile.Y))
		{
			// build-lead (night 4): the nearest plain piece of track to the pointer on the
			// tiles round it (not only the tile under it: on a big curve the drawn rails lie off their tiles' pieces), within
			// 6 m or 22 pixels; never a piece of a turnout (a signal cannot stand there: the nearest plain piece instead).
			double Best = FMath::Max(6.0, MetresPerPixel() * 22.0);
			for (int32 OY = -1; OY <= 1; ++OY)
			{
				for (int32 OX = -1; OX <= 1; ++OX)
				{
					const FIntPoint T(Tile.X + OX, Tile.Y + OY);
					if (!Map.has_tile(T.X, T.Y)) { continue; }
					const wb::Tile& Under = Map.tile(T.X, T.Y);
					const FVector2D P(State.PointerMap.X - T.X * 8.0, State.PointerMap.Y - T.Y * 8.0);
					const auto Try = [&](int32 Layer, int32 Piece)
					{
						const FVector2D A(wb::kEdgeHx[wb::kPieceEndA[Piece]] * 4.0, wb::kEdgeHy[wb::kPieceEndA[Piece]] * 4.0), B(wb::kEdgeHx[wb::kPieceEndB[Piece]] * 4.0, wb::kEdgeHy[wb::kPieceEndB[Piece]] * 4.0);
						const FVector2D AB = B - A;
						const double U = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / AB.SizeSquared(), 0.0, 1.0);
						const double D = FVector2D::Distance(P, A + AB * U);
						if (D < Best) { Best = D; SigPiece = Piece; SigLayer = Layer; SigDir = U >= 0.5 ? 0 : 1; SigTile = T; }
					};
					if (Under.bridge != wb::kAxisNone) { Try(wb::kLayerBridge, wb::axis_piece(Under.bridge)); }
					for (int32 Piece = 0; Piece < wb::kPieceCount; ++Piece)
					{
						if ((Under.track & (1u << Piece)) != 0 && !wb::surface_piece_in_conflict(Under.track, wb::Piece(Piece))) { Try(wb::kLayerSurface, Piece); }
					}
				}
			}
			// build-core's pick (docs/core/api.md 25.10) wins: measured to the drawn line, curves' arcs included, never points.
			const wb::tool::SignalPick Pick = Sim->SignalAt(Map, PointerMmX, PointerMmY, State.bSignalBoth);
			if (Pick.ok)
			{
				SigTile = FIntPoint(Pick.item.x, Pick.item.y);
				SigPiece = Pick.item.piece;
				SigLayer = Pick.item.layer;
				SigDir = int32(wb::ref_dir(Pick.ref));
			}
			Key = FIntPoint(int32(Map.tile_index(SigTile.X, SigTile.Y)), 100 + (SigPiece + 1) * 8 + SigLayer * 2 + SigDir);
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
	bool bChanged = Key != PlannedTo || bDirty || PlannedRevision != Revision;
	// build-lead (quality pass): the track drag is planned on a worker (docs/ui/building.md 6). Until its plan for the newest
	// pointer is in, the ghost keeps the last one; a release waits for it (a few milliseconds at most).
	TSharedPtr<FPlanData> TrackReady;
	State.bPlanning = false;
	if (bChanged && State.Tool == EWbBuildTool::Track && State.bDragging && StartNode != FIntPoint(Node.hx, Node.hy))
	{
		const FWbTrackAsk Ask = MakeTrackAsk(FIntPoint(Node.hx, Node.hy));
		const uint64 Want = Ask.Hash(Revision);
		if (Async.IsValid() && Async->bDone.load(std::memory_order_acquire) && Async->Key == Want) { TrackReady = Async->Result; }
		else if (bReleased || FWbTune::Get().F(TEXT("build.async"), 1.0f) < 0.5f)
		{
			if (Async.IsValid() && !Async->bDone.load(std::memory_order_acquire)) { Async->Task.Wait(); }
			if (Async.IsValid() && Async->Key == Want) { TrackReady = Async->Result; }
			else { TrackReady = PlanTrack(*Sim, Snap, Ask, true); }
		}
		else
		{
			if (!Async.IsValid() || Async->bDone.load(std::memory_order_acquire)) { LaunchTrackPlan(Ask, Want); }
			State.bPlanning = true;
			bChanged = false;   // keep the ghost in hand; PlannedTo and bDirty stay, so the next frame asks again
		}
	}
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
		else if (State.Tool == EWbBuildTool::Road && bRoadRemoveDrag && State.bDragging && StartTile != Tile && Map.has_tile(StartTile.X, StartTile.Y) && HasRoad(Map, StartTile.X, StartTile.Y))
		{
			// night5 roads tool: the right drag takes the road along it up (as the remove tool's drag that starts on a road).
			Data->Command = Sim->DragRoadRemove(Map, StartTile.X, StartTile.Y, Tile.X, Tile.Y);
			Data->bRemove = true;
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Road && bRoadRemoveDrag) {}   // (a right press that has not moved off its tile: nothing yet)
		else if (State.Tool == EWbBuildTool::Road && State.bDragging && StartNode != FIntPoint(Node.hx, Node.hy))
		{
			// build-lead: the player's dogleg in eight headings with a curve at the bend; it ends short of a house.
			wb::tool::Node From, To = Node;
			From.hx = StartNode.X;
			From.hy = StartNode.Y;
			if (FixEndFor == FIntPoint(Node.hx, Node.hy) && FixEnd.X != MIN_int32) { To.hx = FixEnd.X; To.hy = FixEnd.Y; }   // a fix's end
			wb::tool::Node Reached = To;
			Data->Command = Sim->DragRoadNodes(Map, From, To, State.bBendLate, State.RoadClass, &Reached);
			Data->Ask.From = StartNode;
			Data->Ask.To = FIntPoint(To.hx, To.hy);
			Data->Ask.bBendLate = State.bBendLate;
			State.bRouteCutShort = Reached.hx != Node.hx || Reached.hy != Node.hy;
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
		else if (TrackReady.IsValid())
		{
			// build-lead: the worker's plan of this drag, its line and its fixes.
			Data = TrackReady;
			State.bRouteCutShort = Data->Reached.hx != Data->Ask.To.X || Data->Reached.hy != Data->Ask.To.Y;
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
				Kinks.curve_size = -1;   // night 5: the size asks for curves; the retry is without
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
				// build-lead: pointed near a line, the platform goes on it: the nearest tile within one that carries straight
				// track (a click just beside the line put a platform across open land at right angles to it).
				const auto Straight = [&Map](const FIntPoint& T) { return Map.has_tile(T.X, T.Y) ? ((Map.tile(T.X, T.Y).track | Map.tile(T.X, T.Y).guide) & (wb::piece_bit(wb::kPieceNS) | wb::piece_bit(wb::kPieceEW))) : 0u; };
				if (Straight(Tile) == 0)
				{
					double Best = 1e18;
					for (int32 OY = -1; OY <= 1; ++OY)
					{
						for (int32 OX = -1; OX <= 1; ++OX)
						{
							const FIntPoint T = Tile + FIntPoint(OX, OY);
							if (Straight(T) == 0) { continue; }
							const double D = FVector2D::DistSquared(FVector2D(State.PointerMap.X, State.PointerMap.Y), FVector2D(T.X * 8.0 + 4.0, T.Y * 8.0 + 4.0));
							if (D < Best) { Best = D; X = T.X; Y = T.Y; }
						}
					}
				}
				// Along the track that is there, or the guideway over it (rail, the decades: a station up on the guideway).
				const uint32 There = Map.has_tile(X, Y) ? (Map.tile(X, Y).track | Map.tile(X, Y).guide) : 0u;
				if ((There & wb::piece_bit(wb::kPieceNS)) != 0) { Axis = wb::kAxisNS; }
				// On open land R turns it a quarter (its own turn: it shared the track's shape, so "slant first" turned stations
				// across lines); on a line it always runs along it.
				if ((There & (wb::piece_bit(wb::kPieceNS) | wb::piece_bit(wb::kPieceEW))) == 0 && (State.DepotTurn & 1) != 0) { Axis = wb::kAxisNS; }
				(Axis == wb::kAxisEW ? X : Y) -= (Length - 1) / 2;
			}
			// build-lead: a click on a line sizes the platform to the company's longest train (build-core 25.9); a drag (or a
			// length the player set with [ and ]) keeps its own.
			const bool bOnLine = Map.has_tile(X + (Axis == wb::kAxisEW ? (Length - 1) / 2 : 0), Y + (Axis == wb::kAxisNS ? (Length - 1) / 2 : 0))
				&& (Map.tile(X + (Axis == wb::kAxisEW ? (Length - 1) / 2 : 0), Y + (Axis == wb::kAxisNS ? (Length - 1) / 2 : 0)).track & (wb::piece_bit(wb::kPieceNS) | wb::piece_bit(wb::kPieceEW))) != 0;
			if (!(State.bDragging && Tile != StartTile) && bOnLine && !bPlatformLengthSet)
			{
				// Night 5: the longest train calling on this line (at a station along the track it is joined to), not the
				// company's longest anywhere; none: the tool's own length (21 tiles on a line of short trains).
				int32 Longest = 0;
				{
					const int32 CX0 = X + (Axis == wb::kAxisEW ? (Length - 1) / 2 : 0), CY0 = Y + (Axis == wb::kAxisNS ? (Length - 1) / 2 : 0);
					const std::vector<wb::u32> Slots = Sim->StationsAlong(Map, CX0, CY0);
					TSet<uint32> Ids;
					for (const wb::StationView& Sv : Snap->map->stations)
					{
						if (Sv.tiles.empty() || Sv.tiles[0] >= Map.tile_count()) { continue; }
						const uint32 Slot = uint32(Map.tile_at(Sv.tiles[0]).station) - 1u;
						if (Map.tile_at(Sv.tiles[0]).station != 0 && std::binary_search(Slots.begin(), Slots.end(), Slot)) { Ids.Add(Sv.id); }
					}
					TSet<uint32> Lines;
					for (const wb::LineView& Lv : Snap->map->lines) { for (const wb::LineStop& Ls : Lv.stops) { if (Ids.Contains(Ls.station)) { Lines.Add(Lv.id); break; } } }
					for (const wb::present::TrainView& Tv : Snap->trains)
					{
						if (Tv.owner == 0 && (Lines.Contains(Tv.line) || Ids.Contains(Tv.station) || Ids.Contains(Tv.next_station))) { Longest = FMath::Max(Longest, Tv.length_mm); }
					}
				}
				const int32 CX = X + (Axis == wb::kAxisEW ? (Length - 1) / 2 : 0), CY = Y + (Axis == wb::kAxisNS ? (Length - 1) / 2 : 0);
				Data->Command = Sim->PlatformFor(Map, CX, CY, Axis, Longest);
			}
			else { Data->Command = Sim->Platform(Map, X, Y, Axis, FMath::Clamp(Length, 1, 24)); }
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Depot)
		{
			// build-lead (night 4): build-core's depot facing the nearest track with its stub; turned by T: as asked.
			// Night 5 (a depot turned away from the line was not joined): it always faces track in reach and lays
			// its stub; the turn (T) only says which edge comes first among doors as good, or where it faces with no track near.
			const wb::Edge Asked = wb::Edge((Key.X - Tile.X * 4) & 3);   // (the turn is in the key)
			const wb::tool::DepotPick Pick = Sim->DepotFacing(Map, Tile.X, Tile.Y, Asked);
			if (Pick.depot.type != wb::CmdType::Nop)
			{
				Data->Command = Pick.depot;
				if (Pick.stub.type != wb::CmdType::Nop) { Data->Stub = Pick.stub; Data->StubPlan = Sim->Plan(Pick.stub); }
			}
			else { Data->Command = Sim->Depot(Map, Tile.X, Tile.Y, Asked); }
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Land)
		{
			Data->Command = wb::cmd::shape_land(CornerX, CornerY, State.LandDelta, State.LandSize);
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Signal && Key.X >= 1000000)
		{
			// A row along the track itself between where the drag began and the pointer (build-core 25.10), else the old way.
			const wb::tool::SignalPick From = Sim->SignalAt(Map, FMath::RoundToInt32(PressMap.X * 1000.0), FMath::RoundToInt32(PressMap.Y * 1000.0), State.bSignalBoth);
			const wb::tool::SignalPick To = Sim->SignalAt(Map, PointerMmX, PointerMmY, State.bSignalBoth);
			if (From.ok && To.ok) { Data->Command = Sim->SignalsBetween(Map, From, To, FMath::Max(State.SignalSpacing, 1), State.bSignalBoth); }
			if (!From.ok || !To.ok || Data->Command.type == wb::CmdType::Nop)
			{
				wb::tool::Node FromNode;
				FromNode.hx = StartNode.X;
				FromNode.hy = StartNode.Y;
				Data->Command = Sim->SignalsAlong(Map, FromNode, Node, FMath::Max(State.SignalSpacing, 1), State.bSignalBoth);
			}
			bHave = true;
		}
		else if (State.Tool == EWbBuildTool::Signal && SigPiece >= 0)
		{
			// What the piece has now, and what a click makes of it: the signal for this direction set or taken away
			// (with "both ways": the pair set, or taken away).
			const wb::Tile& Under = Map.tile(SigTile.X, SigTile.Y);
			const int32 Slot = wb::signal_slot(wb::Layer(SigLayer), wb::Piece(SigPiece));
			const int32 Has = (Under.signals >> (Slot * 2)) & 3;
			wb::SignalItem Item;
			Item.x = SigTile.X;
			Item.y = SigTile.Y;
			Item.layer = uint8(SigLayer);
			Item.piece = uint8(SigPiece);
			Item.directions = uint8(State.bSignalBoth ? (Has == 3 ? 0 : 3) : (Has ^ (1 << SigDir)));
			Data->Command = Sim->SetSignals({ Item });
			Data->bRemove = Item.directions < Has && (Item.directions & ~Has) == 0;
			if (!Data->bRemove)
			{
				State.StandingRoomM = Sim->StandingRoomMm(Map, wb::make_ref(Map.tile_index(SigTile.X, SigTile.Y), wb::Layer(SigLayer), wb::Piece(SigPiece), uint32(SigDir))) / 1000.0;
			}
			bHave = true;
		}
		if (bHave)
		{
			const double Room = State.StandingRoomM;
			if (!TrackReady.IsValid()) { Data->Plan = Sim->Plan(Data->Command); }
			if (State.Tool == EWbBuildTool::Canal && !Data->bRemove) { ComputeCanalLine(*Data); }   // build-lead
			if (State.Tool == EWbBuildTool::Road && !Data->bRemove)
			{
				// build-lead: the road's line, and when refused the same fixes as track's: the other bend, or stop before it.
				ComputeRoadLine(*Data);
				if (!Data->Plan.ok() && Data->bRoadLine && Data->Command.type == wb::CmdType::BuildRoad)
				{
					wb::tool::Node From, To;
					From.hx = Data->Ask.From.X; From.hy = Data->Ask.From.Y;
					To.hx = Data->Ask.To.X; To.hy = Data->Ask.To.Y;
					const wb::Plan Other = Sim->Plan(Sim->DragRoadNodes(Map, From, To, !Data->Ask.bBendLate, State.RoadClass));
					if (Other.ok() && !Other.items.empty())
					{
						FWbTrackAsk A = Data->Ask;
						A.bBendLate = !A.bBendLate;
						Data->Fixes.Add({ TEXT("Enter"), FString::Printf(TEXT("%s builds it · %s"), A.bBendLate ? TEXT("Slant first") : TEXT("Straight first"), *Money(Other.cost)), Other.cost });
						Data->FixAsks.Add(A);
					}
					int32 FirstBad = INDEX_NONE;
					for (int32 k = 0; k < Data->RouteItems.Num() && FirstBad == INDEX_NONE; ++k) { if (Data->Plan.items[size_t(Data->RouteItems[k])].bad) { FirstBad = k; } }
					if (FirstBad >= 2)
					{
						// The node on the edge between the last good tile and the first bad one.
						const FIntPoint T0((Data->RouteHalf[FirstBad - 1].X - 1) / 2, (Data->RouteHalf[FirstBad - 1].Y - 1) / 2), T1((Data->RouteHalf[FirstBad].X - 1) / 2, (Data->RouteHalf[FirstBad].Y - 1) / 2);
						if (FMath::Abs(T0.X - T1.X) + FMath::Abs(T0.Y - T1.Y) == 1)
						{
							To.hx = T0.X + T1.X + 1;
							To.hy = T0.Y + T1.Y + 1;
							const wb::Plan Short = Sim->Plan(Sim->DragRoadNodes(Map, From, To, Data->Ask.bBendLate, State.RoadClass));
							if (Short.ok() && !Short.items.empty())
							{
								FWbTrackAsk A = Data->Ask;
								A.To = FIntPoint(To.hx, To.hy);
								Data->Fixes.Add({ TEXT("Enter"), FString::Printf(TEXT("Stop before it · %s"), *Money(Short.cost)), Short.cost });
								Data->FixAsks.Add(A);
							}
						}
					}
				}
			}
			Plan = Data;
			State.StandingRoomM = Room;
			const wb::Plan& P = Data->Plan;
			State.bHasPlan = true;
			State.bOk = P.ok() && (!P.items.empty() || Data->Area.Max.X >= Data->Area.Min.X);
			if (Data->Stub.type != wb::CmdType::Nop)
			{
				// The stub: its pieces drawn with the depot (added to the plan's items for the ghost), its price in the total.
				if (Data->StubPlan.ok()) { for (const wb::PlanItem& It : Data->StubPlan.items) { Data->Plan.items.push_back(It); } }
				Data->Plan.cost += Data->StubPlan.ok() ? Data->StubPlan.cost : 0;
				Data->Plan.cost_track += Data->StubPlan.ok() ? Data->StubPlan.cost_track : 0;
			}
			State.Items = 0;
			for (const wb::PlanItem& Item : P.items) { State.Items += Item.action != wb::PlanAction::Keep ? 1 : 0; }
			if (State.Items == 0 && Data->Area.Max.X >= Data->Area.Min.X) { State.Items = 1; }   // a removal by area (an airport)
			if (State.Items == 0 && Data->bLine) { State.bOk = false; }   // build-lead: a drag over track that is all there builds nothing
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
			// build-lead: the line in words and numbers for the strip, the side profile and the tags.
			if (!Data->bLine && !Data->bRoadLine && !P.parts.empty())
			{
				// build-lead: a station's or a depot's plan on a slope: the levelled site and the line relaid to meet it
				// (build-core 25.3), for the strip and a tag.
				State.Parts.Reset();
				for (const wb::PlanPart& CP : P.parts)
				{
					FWbBuildPart Part;
					Part.Kind = EWbPartKind(FMath::Min<uint8>(uint8(CP.kind), uint8(EWbPartKind::Relaid)));
					Part.Tiles = CP.tiles;
					Part.LengthM = CP.length_m;
					Part.ExtentM = CP.extent_m;
					Part.Cost = CP.cost;
					Part.bBad = CP.bad;
					if (P.items.size() > size_t(CP.first_item))
					{
						const wb::PlanItem& It = P.items[size_t(CP.first_item)];
						Part.MapPos = FVector(It.x * 8.0 + 4.0, It.y * 8.0 + 4.0, double(It.level) + 3.0);
					}
					Part.Label = Part.Kind == EWbPartKind::Relaid ? FString::Printf(TEXT("Line relaid level to meet it · %d m"), CP.length_m)
						: Part.Kind == EWbPartKind::Site ? (CP.extent_m > 0 ? FString::Printf(TEXT("Site levelled · up to %d m of earth"), CP.extent_m) : FString(TEXT("Level site")))
						: FString();
					Part.bTag = Part.Kind == EWbPartKind::Relaid || (Part.Kind == EWbPartKind::Site && CP.extent_m >= 2);
					if (!Part.Label.IsEmpty()) { State.Parts.Add(MoveTemp(Part)); }
				}
			}
			if (Data->bLine || Data->bRoadLine)
			{
				State.Parts = Data->Parts;
				State.Profile = Data->Profile;
				State.LengthM = Data->LengthM;
				State.StartM = Data->StartM;
				State.EndM = Data->EndM;
				State.RiseM = Data->RiseM;
				State.FallM = Data->FallM;
				State.SteepestOneIn = Data->SteepestOneIn;
				State.Fixes = Data->Fixes;
				bPlanIsLoop = Data->bLoop;
				UE_LOG(LogWb, Verbose, TEXT("LogWb: build: planned %d pieces in %.2f ms on the worker"), State.Items, Data->Ms);
			}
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
			// Night 5: a second track (Ctrl-drag) or a passing loop that could not be made says why, at the pointer.
			if (Data->bLoop && P.items.empty() && !Data->LoopWhy.IsEmpty())
			{
				FWbBuildProblem Out;
				Out.Text = Data->LoopWhy;
				Out.MapPos = State.PointerMap;
				State.Problems.Add(MoveTemp(Out));
			}
		}
		BuildGhost();
	}
	// build-lead: how a press here (or the drag) meets the track that is there (docs/ui/building.md 3.1, 3.6).
	State.Joins.Reset();
	if (State.Tool == EWbBuildTool::Track && Snap && Snap->map)
	{
		const auto Degree = [&Map](const FIntPoint& N)
		{
			int32 Count = 0;
			for (int32 TY = (N.Y - 1) / 2; TY <= N.Y / 2; ++TY)
			{
				for (int32 TX = (N.X - 1) / 2; TX <= N.X / 2; ++TX)
				{
					if (!Map.has_tile(TX, TY)) { continue; }
					const uint32 Bits = Map.tile(TX, TY).track;
					for (int32 Pc = 0; Pc < wb::kPieceCount && Bits; ++Pc)
					{
						if ((Bits & (1u << Pc)) == 0) { continue; }
						for (const wb::Edge E : { wb::kPieceEndA[Pc], wb::kPieceEndB[Pc] }) { Count += FIntPoint(2 * TX + wb::kEdgeHx[E], 2 * TY + wb::kEdgeHy[E]) == N ? 1 : 0; }
					}
				}
			}
			return Count;
		};
		const int32 AtStart = Degree(State.bDragging ? StartNode : FIntPoint(Node.hx, Node.hy));
		const int32 AtEnd = State.bDragging && StartNode != FIntPoint(Node.hx, Node.hy) ? Degree(FIntPoint(Node.hx, Node.hy)) : 0;
		const FString From = AtStart == 1 ? TEXT("continues the line") : AtStart > 1 ? TEXT("branches off the line") : FString();
		const FString To = AtEnd > 0 ? TEXT("joins the line") : FString();
		State.Joins = From.IsEmpty() ? To : To.IsEmpty() ? From : From + TEXT(", ") + To;
	}

	// What the pointer does now, in a line.
	switch (State.Tool)
	{
	case EWbBuildTool::Track:
		// build-lead: what a press or a release does here, in the words of docs/ui/building.md 3.1.
		if (!State.bDragging) { State.Hint = State.Joins.StartsWith(TEXT("continues")) ? TEXT("Press to continue the line and drag") : State.Joins.StartsWith(TEXT("branches")) ? TEXT("Press to branch off and drag") : TEXT("Press where the line starts and drag to where it goes"); }
		else if (!State.bHasPlan) { State.Hint = TEXT("Drag to where the line goes"); }
		else if (State.bOk && bPlanIsLoop) { State.Hint = TEXT("Release to build a passing loop: points at both ends, signals for each way"); }
		else if (State.bOk) { State.Hint = TEXT("Release to build"); }
		else { State.Hint = State.Fixes.Num() > 0 ? FString::Printf(TEXT("Enter: %s"), *State.Fixes[0].Text) : FString(TEXT("Cannot be built like this")); }
		break;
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
	case EWbBuildTool::Platform:
	{
		// build-lead: on a slope the core levels the site and relays the line to meet it; the hint says so.
		const bool bRelaid = State.Parts.ContainsByPredicate([](const FWbBuildPart& Pt) { return Pt.Kind == EWbPartKind::Relaid; });
		State.Hint = !State.bOk ? (State.Problems.Num() > 0 ? State.Problems[0].Text + TEXT(" Each town has straight station ground beside it (the gravel strip): a station fits there.") : FString(TEXT("The station cannot stand here")))
			: bRelaid ? (State.bDragging ? TEXT("Release to build: the line is relaid level under the platform") : TEXT("Click to build: the line is relaid level under the platform"))
			: (State.bDragging ? TEXT("Release to build the platform") : TEXT("Click to build, or drag for the length"));
		break;
	}
	case EWbBuildTool::Depot: State.Hint = State.bOk ? TEXT("Click to build the depot") : TEXT("The depot cannot stand here"); break;
	case EWbBuildTool::Upgrade: State.Hint = State.bDragging ? (State.bOk ? (State.UpgradeKind == wb::kRailPlain ? TEXT("Release to take the track back to plain") : TEXT("Release to convert the track")) : TEXT("Cannot be converted like this"))
		: State.UpgradeKind == wb::kRailElectric ? TEXT("Press on the track and drag along it to wire it") : State.UpgradeKind == wb::kRailHighSpeed ? TEXT("Press on the track and drag along it to relay it for high speed") : TEXT("Press on the track and drag along it to take it back to plain"); break;
	case EWbBuildTool::Land: State.Hint = !State.bOk ? TEXT("The land cannot be moved here") : State.LandDelta > 0 ? TEXT("Click to raise the land, or draw over it") : TEXT("Click to lower the land, or draw over it"); break;
	case EWbBuildTool::Signal:
		if (!State.bHasPlan) { State.Hint = TEXT("Point at the track where trains should stop: the arrow shows which way they run"); }
		else if (!State.bOk && State.bDragging && Key.X >= 1000000 && Plan.IsValid() && Plan->Plan.ok() && Plan->Plan.items.empty())
		{
			// Engine A (night 3): a row shorter than its spacing places nothing: say so, not "no signal can stand here".
			State.Hint = FString::Printf(TEXT("Drag further: a signal every %d tiles"), FMath::Max(State.SignalSpacing, 1));
		}
		else if (!State.bOk) { State.Hint = TEXT("No signal can stand here"); }
		else if (Plan.IsValid() && Plan->bRemove) { State.Hint = TEXT("Click to take the signal away"); }
		else if (State.bDragging && Key.X >= 1000000) { State.Hint = TEXT("Release to set the signals"); }
		else if (State.StandingRoomM > 0.5)
		{
			// build-lead (night 4): what it protects, in words: trains running the arrow's way stop here, with this much room.
			State.Hint = State.StandingRoomM >= 1999.0 ? FString(TEXT("Click: trains running the arrow's way stop here (room for any train); drag along the track for a row"))
				: FString::Printf(TEXT("Click: trains running the arrow's way stop here (room for a train of %d m); drag along the track for a row"), FMath::Max(FMath::FloorToInt32(State.StandingRoomM - 3.5), 0));
		}
		else { State.Hint = TEXT("Click to set the signal, or drag along the track for a row"); }
		break;
	// Engine A (night 3)
	case EWbBuildTool::Road:
		// night5 roads tool: release or Enter builds; a refusal says the core's words for the tile it is at; a right drag takes up.
		if (bRoadRemoveDrag) { State.Hint = State.bHasPlan ? (State.bOk ? TEXT("Release to take up the road") : TEXT("The road cannot be taken up here")) : TEXT("Drag along the road to take it up"); }
		else { State.Hint = State.bDragging ? (State.bHasPlan ? (State.bOk ? TEXT("Release or Enter to build the road, Esc to cancel") : State.Fixes.Num() > 0 ? FString::Printf(TEXT("Enter: %s"), *State.Fixes[0].Text) : State.Problems.Num() > 0 ? State.Problems[0].Text : FString(TEXT("The road cannot be built like this"))) : TEXT("Drag to where the road should go"))
			: TEXT("Press where the road starts and drag: it joins the town's streets. A right drag along a road takes it up"); }
		break;
	case EWbBuildTool::RoadStop: State.Hint = State.bOk ? TEXT("Click to build the stop") : wb::part_is_drive_through(State.RoadStopKind) ? TEXT("A stop stands on a straight road") : TEXT("A bay opens onto a road beside it"); break;
	case EWbBuildTool::RoadDepot: State.Hint = State.bOk ? TEXT("Click to build the road depot") : TEXT("A road depot opens onto a road beside it"); break;
	case EWbBuildTool::Canal: State.Hint = State.bDragging ? (State.bHasPlan ? (State.bOk ? TEXT("Release to dig the canal") : TEXT("The canal cannot be dug like this")) : TEXT("Drag to where the canal should go"))
		: TEXT("Press where the canal starts and drag"); break;
	case EWbBuildTool::Lock: State.Hint = State.bOk ? TEXT("Click to build the lock") : TEXT("A lock goes where a canal or river changes level"); break;
	case EWbBuildTool::Quay: State.Hint = State.bDragging ? (State.bOk ? TEXT("Release to build the quay") : TEXT("The quay cannot stand here")) : TEXT("Press on the shore and drag along it for the quay's length"); break;
	case EWbBuildTool::Shipyard: State.Hint = State.bOk ? TEXT("Click to build the shipyard") : TEXT("A shipyard opens onto the water beside it"); break;
	case EWbBuildTool::Airport: State.Hint = State.bOk ? TEXT("Click to build the airport (T turns it)") : TEXT("The airport cannot stand here"); break;
	default: State.Hint.Reset(); break;
	}

	// Handing it in: release ends a drag, a click builds a depot (and a platform that was not dragged).
	const bool bLandPaint = State.Tool == EWbBuildTool::Land && bDown && State.bPointerOnLand && Key != LastPainted && (bPressed || State.bDragging);
	const bool bClickTool = State.Tool == EWbBuildTool::Depot || State.Tool == EWbBuildTool::RoadStop || State.Tool == EWbBuildTool::RoadDepot
		|| State.Tool == EWbBuildTool::Lock || State.Tool == EWbBuildTool::Shipyard || State.Tool == EWbBuildTool::Airport;
	// night5 roads tool: Enter mid-drag builds the road as a release would; the drag ends there (the button's release does nothing).
	const bool bEnterRoad = bRoadEnter && State.Tool == EWbBuildTool::Road && State.bDragging;
	bRoadEnter = false;
	const bool bSubmit = bLandPaint || (bClickTool && bPressed) || (!bClickTool && State.Tool != EWbBuildTool::Land && bReleased && State.bDragging) || bEnterRoad;
	if (bReleased || bEnterRoad) { State.bDragging = false; }
	if (bSubmit)
	{
		if (Plan.IsValid() && State.bOk)
		{
			// build-lead (night 4): counted for the guide.
			++State.Built[FMath::Clamp<int32>(uint8(State.Tool), 0, 31)];
			for (const wb::PlanItem& It : Plan->Plan.items) { if (It.action == wb::PlanAction::Build) { State.SignalsBuilt += (It.signal & 1) + ((It.signal >> 1) & 1); } }
			if (State.Tool == EWbBuildTool::Track && !State.Joins.IsEmpty()) { ++State.JoinsBuilt; }
			// Engine A: track laid, taken up or converted goes down (or comes up) along its route first, piece by piece
			// with a thump each, then the plan is handed in (build.lay 0: at once).
			const bool bLay = (State.Tool == EWbBuildTool::Track || State.Tool == EWbBuildTool::Remove || State.Tool == EWbBuildTool::Upgrade
				|| State.Tool == EWbBuildTool::Platform || State.Tool == EWbBuildTool::Depot   // build-lead (night 4): a road goes down at once (its laying drew tile-by-tile L shapes on diagonals)
				|| State.Tool == EWbBuildTool::RoadStop || State.Tool == EWbBuildTool::RoadDepot || State.Tool == EWbBuildTool::Canal || State.Tool == EWbBuildTool::Lock
				|| State.Tool == EWbBuildTool::Quay || State.Tool == EWbBuildTool::Shipyard) && FWbTune::Get().F(TEXT("build.lay"), 1.0f) > 0.5f;
			if (bLay) { StartLaying(Plan); }
			else { Sim->Submit(Plan->Command); if (Plan->Stub.type != wb::CmdType::Nop && Plan->StubPlan.ok()) { Sim->Submit(Plan->Stub); } }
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

// ---- build-lead (quality pass): the track drag's worker, its fixes ----------------------------------------------------

FWbTrackAsk AWbBuild::MakeTrackAsk(const FIntPoint& To) const
{
	FWbTrackAsk Ask;
	Ask.From = StartNode;
	Ask.To = FixEndFor == To && FixEnd.X != MIN_int32 ? FixEnd : To;   // a fix's end, while the pointer stays where it was taken
	Ask.bBendLate = State.bBendLate;
	Ask.Mode = State.HeightMode;
	Ask.Grade = State.GradeTiles;
	Ask.bGuideway = State.bGuideway;
	Ask.bFindWay = State.bFindWay;
	Ask.Tracks = State.Tracks;
	Ask.PressMap = PressMap;
	Ask.PointerMap = FVector2D(State.PointerMap.X, State.PointerMap.Y);
	Ask.bFromOpen = !bStartOnTrack;
	Ask.bLoopFlip = bLoopFlip;
	Ask.SignalEvery = State.SignalEvery;
	Ask.CurveSize = State.CurveSize;
	Ask.bParallel = State.bParallel;
	Ask.bLevelCrossing = State.bLevelCrossing;
	Ask.bBuy = bBuyHouses;
	if (State.EndNudge != 0 && Plan.IsValid() && Plan->Snapshot && Plan->Snapshot->map)
	{
		// The end the player raised or lowered: metres over (or under) the land at the end node.
		Ask.EndLevel = FMath::Max(0, FMath::RoundToInt32(NodeGround(Plan->Snapshot->map->map, Ask.To.X, Ask.To.Y)) + State.EndNudge);
	}
	return Ask;
}

void AWbBuild::LaunchTrackPlan(const FWbTrackAsk& Ask, uint64 Key)
{
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	const std::shared_ptr<const wb::Snapshot> Snap = Sim ? Sim->Snapshot() : nullptr;
	if (!Sim || !Snap || !Snap->map) { return; }
	TSharedPtr<FAsyncPlan> Job = MakeShared<FAsyncPlan>();
	Job->Key = Key;
	Async = Job;
	Job->Task = UE::Tasks::Launch(TEXT("WbPlanTrack"), [Job, Sim, Snap, Ask]()
	{
		Job->Result = PlanTrack(*Sim, Snap, Ask, true);
		Job->bDone.store(true, std::memory_order_release);
	});
}

void AWbBuild::ApplyFix(int32 Index)
{
	if (State.Tool == EWbBuildTool::Road && State.bDragging && State.bOk && Plan.IsValid()) { bRoadEnter = true; return; }   // night5 roads tool: Enter builds
	if (!Plan.IsValid() || !Plan->FixAsks.IsValidIndex(Index)) { return; }
	const FWbTrackAsk A = Plan->FixAsks[Index];
	State.bBendLate = A.bBendLate;
	State.bFindWay = A.bFindWay;
	bBuyHouses = A.bBuy;
	bLoopFlip = A.bLoopFlip;
	SetHeightMode(A.Mode);
	if (A.EndLevel < 0) { State.EndNudge = 0; }
	if (A.To != Plan->Ask.To) { FixEnd = A.To; FixEndFor = EndNode; }   // held while the pointer stays on its node
	bDirty = true;
}

void AWbBuild::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Async.IsValid()) { Async->Task.Wait(); }   // the worker reads the simulation
	Super::EndPlay(Reason);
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
	if (LayPlan->Stub.type != wb::CmdType::Nop && LayPlan->StubPlan.ok()) { Sim->Submit(LayPlan->Stub); }   // build-lead: the depot's stub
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

int32 AWbBuild::GetPlanTiles(TArray<FIntPoint>& Out) const
{
	// see (the cutaway)
	Out.Reset();
	if (!Plan.IsValid()) { return 0; }
	for (const wb::PlanItem& It : Plan->Plan.items) { Out.Add(FIntPoint(It.x, It.y)); }
	return Out.Num();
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
	PreviewShown = PreviewPieces.Num();
	const double TF0 = FPlatformTime::Seconds();
	FlushPreview();   // build-lead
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
	const double Ms = GhostT0 > 0.0 ? (FPlatformTime::Seconds() - GhostT0) * 1000.0 : 0.0;
	const double FlushMs = (FPlatformTime::Seconds() - TF0) * 1000.0;
	static const bool bLogCost = FWbTune::Get().F(TEXT("build.log_cost"), 0.0f) > 0.5f;
	if (Ms > 2.0 || (bLogCost && Ms > 0.0))
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: build: the ghost (%d boxes, %d preview pieces) took %.2f ms on the game thread (line %.2f, contours %.2f, flush %.2f); its plan %.2f ms on the worker (%d items)"),
			Boxes.Num(), PreviewShown, Ms, GhostLineMs, GhostContourMs, FlushMs, Plan.IsValid() ? Plan->Ms : 0.0, Plan.IsValid() ? int32(Plan->Plan.items.size()) : 0);
	}
	GhostT0 = 0.0;
}

bool AWbBuild::PreviewPiece(FName Id, const FWbRailFrame& Frame, const FLinearColor& Color)
{
	if (!WbRail::FindMesh(Id)) { return false; }
	PreviewPieces.Add({ Id, Frame.ToUE(), Color });
	return true;
}

void AWbBuild::FlushPreview()
{
	// The pieces of this ghost onto one instanced component per mesh, every slot in the ghost's material.
	for (TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& K : PreviewKits) { if (K.Value) { K.Value->ClearInstances(); } }
	for (const FPreviewPiece& P : PreviewPieces)
	{
		TObjectPtr<UInstancedStaticMeshComponent>* Found = PreviewKits.Find(P.Id);
		UInstancedStaticMeshComponent* C = Found ? Found->Get() : nullptr;
		if (!C)
		{
			C = WbRail::MakeInstances(this, P.Id, 4, true, false);
			if (!C) { continue; }
			for (int32 Slot = 0; Slot < FMath::Max(C->GetNumMaterials(), 1); ++Slot) { C->SetMaterial(Slot, GhostMaterial); }
			C->bAffectDynamicIndirectLighting = false;
			C->SetTranslucentSortPriority(95);
			PreviewKits.Add(P.Id, C);
		}
		const int32 I = C->AddInstance(P.Xf, true);
		const float Data[4] = { P.Color.R, P.Color.G, P.Color.B, P.Color.A };
		C->SetCustomData(I, MakeArrayView(Data, 4), true);
	}
	PreviewPieces.Reset();
}

void AWbBuild::BuildGhost()
{
	PreviewPieces.Reset();
	GhostT0 = FPlatformTime::Seconds();   // build-lead: the ghost's cost on the game thread (logged when over 2 ms)
	GhostLineMs = GhostContourMs = 0.0;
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
	if ((bTrackTool || State.Tool == EWbBuildTool::Road) && (State.bPointerOnLand || State.bDragging) && !State.bLaying)
	{
		const double Px = MetresPerPixel();
		const double W = FMath::Max(0.22, Px * 2.5), S = FMath::Max(1.6, Px * 14.0);   // about 14 pixels across, 2.5 thick
		const auto Ring = [&](const FIntPoint& N, double Size, const FLinearColor& C)
		{
			// Night 5: a four-sided handle read as a stray tile outline;
			// a round ring reads as the pointer's.
			const FVector2D P = NodeXY(N.X, N.Y);
			const double Z = GroundAt(P.X, P.Y) + 0.3;
			constexpr int32 Segs = 14;
			for (int32 i = 0; i < Segs; ++i)
			{
				const double A0 = 2.0 * PI * i / Segs, A1 = 2.0 * PI * (i + 1) / Segs;
				Box(FVector(P.X + Size * FMath::Cos(A0), P.Y + Size * FMath::Sin(A0), Z), FVector(P.X + Size * FMath::Cos(A1), P.Y + Size * FMath::Sin(A1), Z), W, 0.14, C);
			}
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
		if (false)   // build-lead: the road drag's handles are nodes now, drawn with the track's above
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
	// build-lead: before the press, the land's height round the pointer and the ends of track it could continue.
	if ((State.Tool == EWbBuildTool::Track || State.Tool == EWbBuildTool::Road || State.Tool == EWbBuildTool::Canal || State.Tool == EWbBuildTool::Platform)
		&& !State.bDragging && !State.bLaying && State.bPointerOnLand)
	{
		if (State.Tool == EWbBuildTool::Track) { DrawSnapMarks(); }
		if (FWbTune::Get().F(TEXT("build.contours"), 0.0f) > 0.5f)
		{
			TSet<FIntPoint> Around;
			const FIntPoint T(FMath::FloorToInt32(State.PointerMap.X / 8.0), FMath::FloorToInt32(State.PointerMap.Y / 8.0));
			for (int32 Y = -5; Y <= 5; ++Y) { for (int32 X = -5; X <= 5; ++X) { if (X * X + Y * Y <= 26) { Around.Add(T + FIntPoint(X, Y)); } } }
			const double TC0 = FPlatformTime::Seconds();
			DrawContours(Around);
			GhostContourMs += (FPlatformTime::Seconds() - TC0) * 1000.0;
		}
	}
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
			if (C.layer == 7)
			{
				// build-lead: a road's curve (roads-core, layer 7) from its record: the arc between the tangent points, as the
				// core lays it out (track.cpp curve_walk), since the track's curve line does not draw roads.
				const auto U = [](int32 H) { return FVector2D(wb::kHeadingHx[H & 7], wb::kHeadingHy[H & 7]).GetSafeNormal(); };
				const int32 Hin = C.heading, Hout = (C.heading + C.turn) & 7, SideH = (C.heading + (C.turn > 0 ? 2 : 6)) & 7;
				const double R = C.radius_mm / 1000.0, T = R * FMath::Tan(FMath::DegreesToRadians(22.5));
				const FVector2D Corner(C.hx * 4.0, C.hy * 4.0);
				const FVector2D T1 = Corner - U(Hin) * T, Centre = T1 + U(SideH) * R;
				const double A0 = FMath::Atan2(T1.Y - Centre.Y, T1.X - Centre.X), Sweep = -double(C.turn) * PI / 4.0;
				const int32 N = FMath::Clamp(FMath::RoundToInt32(R * PI / 4.0 / 2.0), 4, 400);
				for (int32 k = 0; k <= N; ++k)
				{
					const double A = A0 + Sweep * k / N;
					wb::present::Vec2 V;
					V.x = Centre.X + R * FMath::Cos(A);
					V.y = Centre.Y + R * FMath::Sin(A);
					Pts.push_back(V);
				}
			}
			else if (!FWbRailSim::CurveLine(Map, C, 1.0, Pts) || Pts.size() < 2) { continue; }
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
			if (C.layer == 7)
			{
				// build-lead: a road's curve (roads-core, layer 7): its kerbs and a dashed middle along the arc, on the land.
				const double HalfW = State.RoadClass >= wb::kRoadMain ? 3.4 : 2.7, EWr = FMath::Max(0.09, RailW * 0.8);
				const FLinearColor Kerb = State.bOk ? ColBuild : ColWarn;
				for (int32 i = 0; i + 1 < Arc.Num(); ++i)
				{
					FVector A = Arc[i], B = Arc[i + 1];
					A.Z = GroundAt(A.X, A.Y) + 0.2;
					B.Z = GroundAt(B.X, B.Y) + 0.2;
					const FVector Side = FVector((B - A).GetSafeNormal2D().Y, -(B - A).GetSafeNormal2D().X, 0.0);
					Box(A - FVector(0, 0, 0.05), B - FVector(0, 0, 0.05), HalfW * 2.0, 0.12, ColRoadFill);
					Box(A + Side * HalfW, B + Side * HalfW, EWr, 0.05, Kerb);
					Box(A - Side * HalfW, B - Side * HalfW, EWr, 0.05, Kerb);
					if ((i % 3) == 0) { Box(A, FMath::Lerp(A, B, 0.6), EWr * 0.9, 0.05, Faded(Kerb, 0.7f)); }
				}
				continue;
			}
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
	// build-lead (quality pass): a track drag's line as what it will be, and the land's height round it.
	const double TLine0 = FPlatformTime::Seconds();
	if (Plan->bLine && !bLayingNow) { DrawLine(*Plan, RailW, BedW, ArcTiles); DrawTwin(*Plan, RailW); DrawRelaid(*Plan, RailW); DrawSignals(*Plan); }
	if (Plan->bRoadLine && State.Tool == EWbBuildTool::Road && !bLayingNow && FWbTune::Get().F(TEXT("build.road_band"), 0.0f) > 0.5f) { DrawRoadBand(*Plan); }
	GhostLineMs = (FPlatformTime::Seconds() - TLine0) * 1000.0;
	if ((Plan->bLine || Plan->bRoadLine) && !bLayingNow && FWbTune::Get().F(TEXT("build.contours"), 0.0f) > 0.5f && State.bPointerOnLand)
	{
		// Round the drag's end (the pointer) only: along the whole drag, on a slope, they ran as long straight lines across
		// land and woods that read as nothing.
		TSet<FIntPoint> Corridor;
		const FIntPoint T(FMath::FloorToInt32(State.PointerMap.X / 8.0), FMath::FloorToInt32(State.PointerMap.Y / 8.0));
		for (int32 Y = -6; Y <= 6; ++Y) { for (int32 X = -6; X <= 6; ++X) { if (X * X + Y * Y <= 37) { Corridor.Add(T + FIntPoint(X, Y)); } } }
		const double TC0 = FPlatformTime::Seconds();
		DrawContours(Corridor);
		GhostContourMs += (FPlatformTime::Seconds() - TC0) * 1000.0;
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
			// Night 5: the outline goes round the station itself; how many
			// houses and people it reaches is said in the strip. build.catchment_reach 1 brings the reach's square back.
			const int32 Reach = FWbTune::Get().F(TEXT("build.catchment_reach"), 0.0f) > 0.5f ? ReachTiles : 0;
			const double Pad = Reach > 0 ? 0.0 : 1.5;
			const double X0 = (MinX - Reach) * 8.0 - Pad, X1 = (MaxX + Reach + 1) * 8.0 + Pad, Y0 = (MinY - Reach) * 8.0 - Pad, Y1 = (MaxY + Reach + 1) * 8.0 + Pad;
			const double Wd = FMath::Max(0.35, MetresPerPixel() * (Reach > 0 ? 2.5 : 2.0));
			const FLinearColor Col = bBad ? Faded(ColBad, 0.45f) : FLinearColor(0.55f, 0.86f, 1.0f, Reach > 0 ? 0.55f : 0.9f);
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
			// build-lead: a road drag's new road is drawn as one smooth band along its route (DrawRoadBand), not tile by tile.
			if (Plan->bRoadLine && State.Tool == EWbBuildTool::Road && !bRemove && Laid <= 0.0 && Item.action != wb::PlanAction::Keep && FWbTune::Get().F(TEXT("build.road_band"), 0.0f) > 0.5f) { continue; }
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
			const double EW = FMath::Max(0.12, MetresPerPixel() * 2.2);   // build-lead: kerbs that read from the default camera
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
			// build-lead: a road on a curve is drawn by its arc; two neighbouring arms are a chord at 45 degrees (roads-core,
			// docs/core/api.md 24), drawn straight from edge to edge, not as an L through the tile's middle.
			if (!bRemove && Laid <= 0.0 && Arms != 0 && ArcTiles.Contains(FIntPoint(Item.x, Item.y))) { continue; }
			const uint8 AllArms = uint8(Had | Arms);
			if (!bRemove && Laid <= 0.0 && Arms != 0 && !bDeck && (AllArms == 3 || AllArms == 6 || AllArms == 12 || AllArms == 9))
			{
				int32 E1 = -1, E2 = -1;
				for (int32 E = 0; E < 4; ++E) { if (AllArms & (1 << E)) { (E1 < 0 ? E1 : E2) = E; } }
				const FVector2D P0 = C + Dir4[E1] * 4.0, P1 = C + Dir4[E2] * 4.0;
				const FVector2D Dd = (P1 - P0).GetSafeNormal(), L(-Dd.Y, Dd.X);
				Box(FVector(P0.X, P0.Y, GroundAt(P0.X, P0.Y) + 0.15), FVector(P1.X, P1.Y, GroundAt(P1.X, P1.Y) + 0.15), HalfW * 2.0, 0.12, Item.bad ? Faded(ColBad, 0.5f) : ColRoadFill);
				for (int32 S2 = -1; S2 <= 1; S2 += 2)
				{
					const FVector2D K0 = P0 + L * (HalfW * S2), K1 = P1 + L * (HalfW * S2);
					Box(FVector(K0.X, K0.Y, GroundAt(K0.X, K0.Y) + 0.2), FVector(K1.X, K1.Y, GroundAt(K1.X, K1.Y) + 0.2), EW, 0.05, Line);
				}
				const FVector2D M0 = FMath::Lerp(P0, P1, 0.2), M1 = FMath::Lerp(P0, P1, 0.6);
				Box(FVector(M0.X, M0.Y, GroundAt(M0.X, M0.Y) + 0.2), FVector(M1.X, M1.Y, GroundAt(M1.X, M1.Y) + 0.2), EW * 0.9, 0.05, Faded(Line, 0.7f));
				continue;
			}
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
				// build-lead: the road to be, solid: an asphalt band under its kerbs (a wireframe vanished at the default camera).
				if (bNew && !bRemove && Laid <= 0.0) { Box(FVector(P0.X, P0.Y, Z - 0.05), FVector(P1.X, P1.Y, Z - 0.05), HalfW * 2.0, 0.12, Item.bad ? Faded(ColBad, 0.5f) : ColRoadFill); }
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
			// build-lead: a track drag's line draws its own pieces as structures (DrawLine); only the guideway's are drawn here.
			if (Plan->bLine && Item.what == wb::PlanWhat::Track && Item.layer != wb::kLayerGuide && !bRemove) { continue; }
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
				// build-lead (night 4): the platform itself, solid (paving grey, a little lit), so the station reads as platforms.
				if (!bRemove && Laid <= 0.0)
				{
					const FVector PA = bNS ? FVector(X0 + 4.0 + S * 2.9, Y0 + 0.1, Z - 0.45) : FVector(X0 + 0.1, Y0 + 4.0 + S * 2.9, Z - 0.45);
					const FVector PB = bNS ? FVector(X0 + 4.0 + S * 2.9, Y0 + 7.9, Z - 0.45) : FVector(X0 + 7.9, Y0 + 4.0 + S * 2.9, Z - 0.45);
					Box(PA, PB, 2.2, 0.9, Item.bad ? Faded(ColBad, 0.5f) : FLinearColor(0.36f, 0.34f, 0.31f, 0.85f));
				}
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
				// build-lead (night 4): readable from the default camera: a thick post with its red arm on the left of the
				// train it stops, and a big chevron on the track pointing the way that train runs, over the stretch it waits on.
				const double Px = MetresPerPixel();
				const FVector Foot = B - Travel * 1.5 + LeftOf * 3.2;
				const double Wide = FMath::Max(0.45, Px * 4.0);
				const FLinearColor Post = bRemove ? ColRemove : Item.bad ? ColBad : FLinearColor(0.95f, 0.95f, 0.92f, 0.95f);
				Box(Foot, Foot + FVector(0, 0, 6.2), Wide, Wide, Post);
				Box(Foot + FVector(0, 0, 5.75), Foot + FVector(0, 0, 5.75) - LeftOf * 2.0, Wide * 0.7, FMath::Max(0.5, Wide * 1.2), bRemove ? ColRemove : FLinearColor(0.85f, 0.12f, 0.08f, 0.95f));
				const double Arm = FMath::Max(2.2, Px * 14.0), CW = FMath::Max(0.35, Px * 3.0);
				const FVector Tip = B - Travel * 1.2 + FVector(0, 0, 0.7);
				const FLinearColor Chev = bRemove ? ColRemove : Item.bad ? ColBad : FLinearColor(1.0f, 0.78f, 0.25f, 0.95f);
				for (int32 S2 = -1; S2 <= 1; S2 += 2) { Box(Tip - Travel * Arm + LeftOf * (Arm * 0.7 * S2), Tip, CW, 0.08, Chev); }
				Box(A + FVector(0, 0, 0.6), B - Travel * 1.2 + FVector(0, 0, 0.6), FMath::Max(1.6, Px * 8.0), 0.04, Faded(Chev, 0.28f));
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

// ---- build-lead (quality pass): the line as what it will be ------------------------------------------------------------
//
// docs/ui/building.md 3.2. The railway the player is about to get, as solid translucent preview geometry shaded by a fixed
// sun, with a bright outline that reads from the default camera and from far out: the ballast bed with its rails, a bank's
// and a cutting's slopes as earth surfaces out to where they meet the land, a bridge's deck and piers, over a tunnel the
// hill darkened along the bore and a portal at each mouth. No depth test: a cutting's new faces lie inside today's land.

void AWbBuild::Slab(const FVector& Center, const FVector& AxisX, const FVector& AxisY, double LX, double LY, double LZ, const FLinearColor& Color)
{
	// A box of any orientation (map metres): X along AxisX, Y along AxisY (made square to X), Z the third way.
	FVector X = Wb::ToUE(Center + AxisX) - Wb::ToUE(Center), Y = Wb::ToUE(Center + AxisY) - Wb::ToUE(Center);
	if (!X.Normalize() || LX < 0.01) { return; }
	Y = Y - X * FVector::DotProduct(X, Y);
	if (!Y.Normalize()) { Y = FVector::CrossProduct(FVector::UpVector, X).GetSafeNormal(); }
	FGhostBox G;
	G.Xf = FTransform(FRotationMatrix::MakeFromXY(X, Y).ToQuat(), Wb::ToUE(Center), FVector(LX * 100.0, LY * 100.0, LZ * 100.0));
	G.Color = Color;
	Boxes.Add(G);
}

namespace
{
	/** The preview's light: a fixed low sun from the south-west, so slopes read as slopes (the material is unlit). */
	FLinearColor Shaded(const FLinearColor& C, const FVector& NormalMap)
	{
		static const FVector Sun = FVector(-0.45, -0.55, 0.70).GetSafeNormal();
		const FVector N = NormalMap.Z < 0.0 ? -NormalMap : NormalMap;
		const float K = float(0.55 + 0.6 * FMath::Max(0.0, FVector::DotProduct(N.GetSafeNormal(), Sun)));
		return FLinearColor(C.R * K, C.G * K, C.B * K, C.A);
	}

	// Ballast grey-brown and dark steel rails with a thin highlight (a pale bed was the brightest thing on screen).
	const FLinearColor ColBallastFill(0.16f, 0.14f, 0.12f, 0.88f);
	const FLinearColor ColRailSteel(0.10f, 0.10f, 0.11f, 1.0f);
	const FLinearColor ColRailShine(0.42f, 0.43f, 0.45f, 1.0f);
	const FLinearColor ColSleeperGhost(0.20f, 0.14f, 0.09f, 0.95f);
	const FLinearColor ColFillEarth(0.50f, 0.37f, 0.20f, 0.62f);
	const FLinearColor ColCutEarth(0.42f, 0.30f, 0.21f, 0.66f);
	const FLinearColor ColDeck(0.40f, 0.50f, 0.62f, 0.72f);
	const FLinearColor ColBore(0.0f, 0.0f, 0.02f, 0.42f);
	const FLinearColor ColPortal(0.46f, 0.42f, 0.40f, 0.85f);
}

void AWbBuild::DrawLine(const FPlanData& D, double RailW, double BedW, const TSet<FIntPoint>& ArcTiles)
{
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	const auto GroundAt = [Terrain](double X, double Y) { return Terrain ? Terrain->HeightAt(X, Y) : 0.0; };
	const wb::Plan& P = D.Plan;
	const wb::Map& Map = D.Snapshot->map->map;
	const double Px = MetresPerPixel();
	const double EW = FMath::Clamp(Px * 2.2, 0.10, 4.0);              // the outline: about two pixels
	const double Shoulder = FMath::Max(1.7, Px * 9.0);                 // half the bed: 3.4 m, or 18 pixels from far out
	const double Gauge = FMath::Max(0.7175, Px * 2.6);
	const double RailT = FMath::Max(0.12, Px * 1.3);
	const double SlopeStep = FMath::Max(2.0, Px * 12.0);
	const FVector Up(0, 0, 1);
	const int32 Steps = D.RouteItems.Num();
	// The real art first: each run of bridge steps laid out with its kit as the built railway lays it (WbBridge::Plan),
	// drawn in the ghost's steel blue; its tiles then need no stand-in girder and piers.
	TSet<int32> KitSteps;
	if (FWbTune::Get().F(TEXT("build.preview_kits"), 1.0f) > 0.5f)
	{
		const FWbSite Site = FWbSite::Of(Terrain);
		for (int32 k = 0; k < Steps; )
		{
			const int32 Ik = D.RouteItems[k];
			if (Ik < 0 || P.items[size_t(Ik)].layer != wb::kLayerBridge || P.items[size_t(Ik)].action == wb::PlanAction::Keep) { ++k; continue; }
			int32 e = k;
			while (e + 1 < Steps && D.RouteItems[e + 1] >= 0 && P.items[size_t(D.RouteItems[e + 1])].layer == wb::kLayerBridge && P.items[size_t(D.RouteItems[e + 1])].level == P.items[size_t(Ik)].level) { ++e; }
			const wb::PlanItem& First = P.items[size_t(Ik)];
			wb::present::StructureRun Run;
			Run.layer = wb::kLayerBridge;
			Run.axis = First.piece == wb::kPieceNS ? wb::kAxisNS : wb::kAxisEW;
			Run.x = First.x; Run.y = First.y;
			for (int32 j = k; j <= e; ++j) { const wb::PlanItem& It = P.items[size_t(D.RouteItems[j])]; Run.x = FMath::Min<int32>(Run.x, It.x); Run.y = FMath::Min<int32>(Run.y, It.y); }
			Run.tiles = e - k + 1;
			Run.level = First.level;
			const FWbBridgePlan BP = WbBridge::Plan(Run, Site);
			bool bAny = false;
			const bool bBad = std::any_of(D.RouteItems.GetData() + k, D.RouteItems.GetData() + e + 1, [&P](int32 Ix) { return Ix >= 0 && P.items[size_t(Ix)].bad; });
			for (const FWbBridgePlan::FPiece& Piece : BP.Pieces) { bAny |= PreviewPiece(Piece.Id, Piece.Frame, bBad ? Faded(ColBad, 0.45f) : Faded(ColDeck, 0.5f)); }
			if (bAny) { for (int32 j = k; j <= e; ++j) { KitSteps.Add(j); } }
			k = e + 1;
		}
	}
	FVector PrevIn[2], PrevOut[2];
	int32 PrevSign[2] = { 0, 0 };
	const auto Portal = [&](const FVector& At, const FVector& Facing, bool bBad)
	{
		// The real portal (its open air is its -Y, the hill its +Y), else a stand-in wall.
		if (PreviewPiece(TEXT("tunnel_portal_a"), FWbRailFrame::Along(At, Facing, Up), bBad ? Faded(ColBad, 0.5f) : Faded(ColPortal, 0.7f))) { return; }
		// A portal face square to the line: a stone wall 9 m wide and 7 m high with the dark arch in it.
		const FVector Side(Facing.Y, -Facing.X, 0.0);
		const FLinearColor Stone = bBad ? Faded(ColBad, 0.6f) : Shaded(ColPortal, -Facing);
		Slab(At + Up * 3.6 + Facing * 0.6, Side, Up, 9.0, 7.2, 1.0, Stone);
		Slab(At + Up * 2.6 + Facing * 0.0, Side, Up, 5.0, 5.2, 1.3, FLinearColor(0.01f, 0.01f, 0.012f, 0.9f));
		Box(At + Side * 4.5 + Up * 7.2, At - Side * 4.5 + Up * 7.2, EW, EW, bBad ? ColBad : ColTunnelLine);
	};
	for (int32 k = 0; k < Steps; ++k)
	{
		const int32 ItemIndex = D.RouteItems[k];
		if (ItemIndex < 0) { PrevSign[0] = PrevSign[1] = 0; continue; }
		const wb::PlanItem& It = P.items[size_t(ItemIndex)];
		const bool bKeep = It.action == wb::PlanAction::Keep;
		const FVector A = D.RouteNodes[k], B = D.RouteNodes[k + 1];
		const double GA = D.RouteGround[k], GB = D.RouteGround[k + 1];
		const FVector Along = B - A;
		const FVector Dir = Along.GetSafeNormal2D();
		const FVector Side(Dir.Y, -Dir.X, 0.0);
		const double Len = Along.Size();
		const bool bArc = ArcTiles.Contains(FIntPoint(It.x, It.y));
		const FLinearColor Edge = It.bad ? ColBad : bKeep ? ColKeep : State.bOk ? ColBuild : ColWarn;
		const auto Track = [&](double Lift)
		{
			// The bed (solid, shaded by its own slope), its bright edges, and the two rails.
			const FVector M = (A + B) * 0.5 + Up * (Lift + 0.2);
			if (!bArc) { Slab(M, Along, Side, Len, Shoulder * 2.0, 0.4, It.bad ? Faded(ColBad, 0.55f) : Shaded(ColBallastFill, FVector::CrossProduct(Along, Side))); }
			for (int32 S = -1; S <= 1; S += 2) { Box(A + Side * (Shoulder * S) + Up * (Lift + 0.45), B + Side * (Shoulder * S) + Up * (Lift + 0.45), EW * 0.55, 0.1, Faded(Edge, 0.75f)); }
			if (!bArc)
			{
				// Sleepers where they are big enough to see (closer than about 0.3 m a pixel), then the rails with a highlight.
				if (Px < 0.3 && !It.bad)
				{
					const int32 NS = FMath::Max(1, FMath::RoundToInt32(Len / 1.3));
					for (int32 q = 0; q < NS; ++q) { const FVector Q = FMath::Lerp(A, B, (q + 0.5) / NS) + Up * (Lift + 0.42); Box(Q - Side * 1.35, Q + Side * 1.35, 0.26, 0.12, ColSleeperGhost); }
				}
				for (int32 S = -1; S <= 1; S += 2)
				{
					Box(A + Side * (Gauge * S) + Up * (Lift + 0.55), B + Side * (Gauge * S) + Up * (Lift + 0.55), RailT, 0.15, It.bad ? ColBad : ColRailSteel);
					Box(A + Side * (Gauge * S) + Up * (Lift + 0.64), B + Side * (Gauge * S) + Up * (Lift + 0.64), RailT * 0.4, 0.03, It.bad ? ColBad : ColRailShine);
				}
			}
		};
		if (bKeep) { for (int32 S = -1; S <= 1; S += 2) { Box(A + Side * (Gauge * S) + Up * 0.5, B + Side * (Gauge * S) + Up * 0.5, RailT, 0.12, ColKeep); } PrevSign[0] = PrevSign[1] = 0; continue; }
		if (It.layer == wb::kLayerBridge && KitSteps.Contains(k))
		{
			// Its kit is drawn; here only its edges and the track on it.
			for (int32 S = -1; S <= 1; S += 2) { Box(A + Side * (2.7 * S) + Up * 0.2, B + Side * (2.7 * S) + Up * 0.2, EW, 0.1, It.bad ? ColBad : ColBridgeLine); }
			Track(0.0);
			PrevSign[0] = PrevSign[1] = 0;
			continue;
		}
		if (It.layer == wb::kLayerBridge)
		{
			// The deck as a girder under the track, a pier under each tile down to the ground or the water, and its shadow.
			const FVector M = (A + B) * 0.5;
			Slab(M - Up * 0.6, Along, Side, Len, 5.4, 1.2, It.bad ? Faded(ColBad, 0.6f) : Shaded(ColDeck, Side));
			double Foot = GroundAt(M.X, M.Y);
			if (Map.has_tile(It.x, It.y) && Map.tile(It.x, It.y).water_level != wb::kNoWater) { Foot = FMath::Max(Foot, double(Map.tile(It.x, It.y).water_level)); }
			const double PierTop = M.Z - 1.2;
			if (PierTop - Foot > 0.8)
			{
				Slab(FVector(M.X, M.Y, (Foot + PierTop) * 0.5), Side, Dir, 4.4, 1.6, PierTop - Foot, It.bad ? Faded(ColBad, 0.55f) : Shaded(ColDeck, Dir));
				Slab(FVector(M.X, M.Y, (Foot + PierTop) * 0.5), Side, Dir, 4.4, 1.6, PierTop - Foot, Faded(ColBridgeLine, 0.18f));
			}
			Slab(FVector(M.X, M.Y, GroundAt(M.X, M.Y) + 0.1), Along, Side, Len, 5.4, 0.02, FLinearColor(0.0f, 0.0f, 0.0f, 0.22f));
			for (int32 S = -1; S <= 1; S += 2) { Box(A + Side * (2.7 * S) + Up * 0.2, B + Side * (2.7 * S) + Up * 0.2, EW, 0.1, It.bad ? ColBad : ColBridgeLine); }
			Track(0.0);
			PrevSign[0] = PrevSign[1] = 0;
			continue;
		}
		if (It.layer == wb::kLayerTunnel)
		{
			// Over the bore the hill is darkened on the land, its edges and middle dashed; a portal where it goes in and out.
			const int32 N = FMath::Max(1, FMath::RoundToInt32(Len / 2.0));
			for (int32 h = 0; h < N; ++h)
			{
				const FVector Q0 = FMath::Lerp(A, B, double(h) / N), Q1 = FMath::Lerp(A, B, double(h + 1) / N);
				const FVector G0(Q0.X, Q0.Y, GroundAt(Q0.X, Q0.Y) + 0.2), G1(Q1.X, Q1.Y, GroundAt(Q1.X, Q1.Y) + 0.2);
				Slab((G0 + G1) * 0.5, G1 - G0, Side, FVector::Dist(G0, G1), 6.4, 0.05, It.bad ? Faded(ColBad, 0.4f) : ColBore);
				if ((h & 1) == 0)
				{
					for (int32 S = -1; S <= 1; S += 2) { Box(G0 + Side * (3.2 * S), G1 + Side * (3.2 * S), EW, 0.1, It.bad ? ColBad : ColTunnelLine); }
					Box(G0, G1, EW * 0.8, 0.1, Faded(It.bad ? ColBad : ColTunnelLine, 0.7f));
				}
			}
			const bool bInBefore = k > 0 && D.RouteItems[k - 1] >= 0 && P.items[size_t(D.RouteItems[k - 1])].layer == wb::kLayerTunnel;
			const bool bInAfter = k + 1 < Steps && D.RouteItems[k + 1] >= 0 && P.items[size_t(D.RouteItems[k + 1])].layer == wb::kLayerTunnel;
			if (!bInBefore) { Portal(A, Dir, It.bad); }
			if (!bInAfter) { Portal(B, -Dir, It.bad); }
			PrevSign[0] = PrevSign[1] = 0;
			continue;
		}
		// On the land, a bank or a cutting: the bed, and each side's slope as an earth surface from the bed's edge to the land.
		Track(0.0);
		const int32 NH = FMath::Max(1, FMath::RoundToInt32(Len / SlopeStep));
		for (int32 S = 0; S < 2; ++S)
		{
			const double Sgn = S == 0 ? 1.0 : -1.0;
			for (int32 h = (k == 0 ? 0 : 1); h <= NH; ++h)
			{
				const double T = double(h) / NH;
				const FVector Pt = FMath::Lerp(A, B, T);
				const double Height = Pt.Z - FMath::Lerp(GA, GB, T);
				// A refused piece draws its red bed only: its slopes (often of an impossible height) painted red slabs over towns.
				const int32 Sign = FMath::Abs(Height) < 0.5 || It.bad ? 0 : Height > 0.0 ? 1 : -1;
				const FVector In = Pt + Side * (Shoulder * Sgn) + Up * 0.2;
				const FVector OutXY = Pt + Side * ((Shoulder + 1.5 * FMath::Abs(Height)) * Sgn);
				const FVector Out(OutXY.X, OutXY.Y, GroundAt(OutXY.X, OutXY.Y) + 0.15);
				if (Sign != 0 && PrevSign[S] == Sign)
				{
					// The slope between the last sample and this one: a surface in earth, shaded; its toe (or crest) bright.
					const FVector C = (PrevIn[S] + In + PrevOut[S] + Out) * 0.25;
					const FVector AxisX = (In + Out) * 0.5 - (PrevIn[S] + PrevOut[S]) * 0.5;
					const FVector AxisY = (Out + PrevOut[S]) * 0.5 - (In + PrevIn[S]) * 0.5;
					const FVector Normal = FVector::CrossProduct(AxisX, AxisY);
					const FLinearColor Earth = It.bad ? Faded(ColBad, 0.45f) : Shaded(Sign > 0 ? ColFillEarth : ColCutEarth, Normal);
					Slab(C, AxisX, AxisY, AxisX.Size() + 0.15, AxisY.Size(), 0.05, Earth);
					Box(PrevOut[S], Out, EW * 1.1, 0.1, It.bad ? ColBad : Sign > 0 ? ColBankLine : ColCutLine);
				}
				PrevIn[S] = In;
				PrevOut[S] = Out;
				PrevSign[S] = Sign;
			}
		}
	}
}

void AWbBuild::DrawRelaid(const FPlanData& D, double RailW)
{
	// build-core 25.3: the company's track relaid at new levels to meet a branch, a join or a station: its rails where they
	// will lie, teal, so the player sees that the old line moves too.
	const wb::Plan& P = D.Plan;
	const FLinearColor ColRelay(0.16f, 0.55f, 0.52f, 0.95f);
	const double Half = FMath::Max(0.7175, RailW * 1.6);
	const FVector Up(0, 0, 1);
	for (int32 i = D.LineItems + D.TwinItems; i < int32(P.items.size()); ++i)
	{
		const wb::PlanItem& It = P.items[size_t(i)];
		if (It.what != wb::PlanWhat::Track || It.piece >= wb::kPieceCount || It.layer != wb::kLayerSurface) { continue; }
		const wb::Edge EA = wb::kPieceEndA[It.piece], EB = wb::kPieceEndB[It.piece];
		const FVector A(It.x * 8.0 + wb::kEdgeHx[EA] * 4.0, It.y * 8.0 + wb::kEdgeHy[EA] * 4.0, wb::formation_edge_mm(It.formation, It.level, EA) / 1000.0);
		const FVector B(It.x * 8.0 + wb::kEdgeHx[EB] * 4.0, It.y * 8.0 + wb::kEdgeHy[EB] * 4.0, wb::formation_edge_mm(It.formation, It.level, EB) / 1000.0);
		const FVector Dir = (B - A).GetSafeNormal2D();
		const FVector Side(Dir.Y, -Dir.X, 0.0);
		const FLinearColor C = It.bad ? ColBad : ColRelay;
		Box(A + Side * Half + Up * 0.45, B + Side * Half + Up * 0.45, RailW, 0.11, C);
		Box(A - Side * Half + Up * 0.45, B - Side * Half + Up * 0.45, RailW, 0.11, C);
	}
}

void AWbBuild::DrawTwin(const FPlanData& D, double RailW)
{
	// build-core 25.6: a double drag's second line, a track over, level with the first and on its structures: its bed and
	// rails as the first line's are drawn (its earthworks and decks stand beside the first's, drawn with them).
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	const wb::Plan& P = D.Plan;
	const double Px = MetresPerPixel();
	const double Shoulder = FMath::Max(1.7, Px * 9.0), Gauge = FMath::Max(0.7175, Px * 2.6), RailT = FMath::Max(0.12, Px * 1.3), EW = FMath::Clamp(Px * 2.2, 0.10, 4.0);
	const FVector Up(0, 0, 1);
	// Its bridges in their kit, as the first line's are (runs of bridge items at one level, in the drag's order).
	TSet<int32> KitItems;
	const int32 End = FMath::Min(D.LineItems + D.TwinItems, int32(P.items.size()));
	if (FWbTune::Get().F(TEXT("build.preview_kits"), 1.0f) > 0.5f)
	{
		const FWbSite Site = FWbSite::Of(Terrain);
		for (int32 i = D.LineItems; i < End; )
		{
			const wb::PlanItem& First = P.items[size_t(i)];
			if (First.what != wb::PlanWhat::Track || First.layer != wb::kLayerBridge) { ++i; continue; }
			int32 e = i;
			while (e + 1 < End && P.items[size_t(e + 1)].layer == wb::kLayerBridge && P.items[size_t(e + 1)].level == First.level && P.items[size_t(e + 1)].what == wb::PlanWhat::Track) { ++e; }
			wb::present::StructureRun Run;
			Run.layer = wb::kLayerBridge;
			Run.axis = First.piece == wb::kPieceNS ? wb::kAxisNS : wb::kAxisEW;
			Run.x = First.x; Run.y = First.y;
			bool bBad = false;
			for (int32 j = i; j <= e; ++j) { Run.x = FMath::Min<int32>(Run.x, P.items[size_t(j)].x); Run.y = FMath::Min<int32>(Run.y, P.items[size_t(j)].y); bBad |= P.items[size_t(j)].bad; }
			Run.tiles = e - i + 1;
			Run.level = First.level;
			bool bAny = false;
			for (const FWbBridgePlan::FPiece& Piece : WbBridge::Plan(Run, Site).Pieces) { bAny |= PreviewPiece(Piece.Id, Piece.Frame, bBad ? Faded(ColBad, 0.45f) : Faded(ColDeck, 0.5f)); }
			if (bAny) { for (int32 j = i; j <= e; ++j) { KitItems.Add(j); } }
			i = e + 1;
		}
	}
	for (int32 i = D.LineItems; i < End; ++i)
	{
		const wb::PlanItem& It = P.items[size_t(i)];
		if (It.what != wb::PlanWhat::Track || It.piece >= wb::kPieceCount || It.action == wb::PlanAction::Remove) { continue; }
		const wb::Edge EA = wb::kPieceEndA[It.piece], EB = wb::kPieceEndB[It.piece];
		const bool bSurface = It.layer == wb::kLayerSurface;
		const FVector A(It.x * 8.0 + wb::kEdgeHx[EA] * 4.0, It.y * 8.0 + wb::kEdgeHy[EA] * 4.0, bSurface ? wb::formation_edge_mm(It.formation, It.level, EA) / 1000.0 : double(It.level));
		const FVector B(It.x * 8.0 + wb::kEdgeHx[EB] * 4.0, It.y * 8.0 + wb::kEdgeHy[EB] * 4.0, bSurface ? wb::formation_edge_mm(It.formation, It.level, EB) / 1000.0 : double(It.level));
		const FVector Along = B - A, Side(Along.GetSafeNormal2D().Y, -Along.GetSafeNormal2D().X, 0.0);
		const FLinearColor Edge = It.bad ? ColBad : State.bOk ? ColBuild : ColWarn;
		if (It.layer == wb::kLayerTunnel)
		{
			const FVector M = (A + B) * 0.5;
			Slab(FVector(M.X, M.Y, (Terrain ? Terrain->HeightAt(M.X, M.Y) : M.Z) + 0.2), Along, Side, Along.Size(), 6.4, 0.05, It.bad ? Faded(ColBad, 0.4f) : ColBore);
			continue;
		}
		if (It.layer == wb::kLayerBridge && !KitItems.Contains(i)) { Slab((A + B) * 0.5 - Up * 0.6, Along, Side, Along.Size(), 5.4, 1.2, It.bad ? Faded(ColBad, 0.6f) : Shaded(ColDeck, Side)); }
		Slab((A + B) * 0.5 + Up * 0.2, Along, Side, Along.Size(), Shoulder * 2.0, 0.4, It.bad ? Faded(ColBad, 0.55f) : Shaded(ColBallastFill, FVector::CrossProduct(Along, Side)));
		for (int32 S = -1; S <= 1; S += 2)
		{
			Box(A + Side * (Shoulder * S) + Up * 0.45, B + Side * (Shoulder * S) + Up * 0.45, EW * 0.55, 0.1, Faded(Edge, 0.75f));
			Box(A + Side * (Gauge * S) + Up * 0.55, B + Side * (Gauge * S) + Up * 0.55, RailT, 0.15, It.bad ? ColBad : ColRailSteel);
			Box(A + Side * (Gauge * S) + Up * 0.64, B + Side * (Gauge * S) + Up * 0.64, RailT * 0.4, 0.03, It.bad ? ColBad : ColRailShine);
		}
	}
}

void AWbBuild::DrawSignals(const FPlanData& D)
{
	// build-core 25.6: the signals laid with the line: a post at the far end of the piece for each way they face, on the
	// left of the train they stop, with its arm, so the player sees where trains will wait.
	const wb::Plan& P = D.Plan;
	const double Px = MetresPerPixel();
	const double Wide = FMath::Max(0.3, Px * 2.4);
	for (int32 i = 0; i < D.LineItems + D.TwinItems && i < int32(P.items.size()); ++i)
	{
		const wb::PlanItem& It = P.items[size_t(i)];
		if (It.what != wb::PlanWhat::Track || It.piece >= wb::kPieceCount || It.signal == 0) { continue; }
		for (int32 Dir = 0; Dir < 2; ++Dir)
		{
			if ((It.signal & (1 << Dir)) == 0) { continue; }
			const wb::Edge From = Dir ? wb::kPieceEndB[It.piece] : wb::kPieceEndA[It.piece], To = Dir ? wb::kPieceEndA[It.piece] : wb::kPieceEndB[It.piece];
			const double Z = It.layer == wb::kLayerSurface ? wb::formation_edge_mm(It.formation, It.level, To) / 1000.0 : double(It.level);
			const FVector A(It.x * 8.0 + wb::kEdgeHx[From] * 4.0, It.y * 8.0 + wb::kEdgeHy[From] * 4.0, Z), B(It.x * 8.0 + wb::kEdgeHx[To] * 4.0, It.y * 8.0 + wb::kEdgeHy[To] * 4.0, Z);
			const FVector Travel = (B - A).GetSafeNormal2D(), LeftOf(-Travel.Y, Travel.X, 0.0);
			const FVector Foot = B - Travel * 1.5 + LeftOf * 3.4;
			const FLinearColor C = It.bad ? ColBad : ColBuild;
			Box(Foot, Foot + FVector(0, 0, 6.4), Wide, Wide, C);
			Box(Foot + FVector(0, 0, 5.9), Foot + FVector(0, 0, 5.9) - LeftOf * 1.8, Wide * 0.8, Wide, FLinearColor(0.9f, 0.25f, 0.18f, 0.95f));
		}
	}
}

namespace
{
	/** roads-engine's centre line of a planned road, as its surface will draw it, once that is in the build (else false). */
	template <typename TSurface> bool RoadPlanCentreLine(const wb::Plan& Plan, TFunctionRef<double(double, double)> GroundAt, TArray<FVector>& Out)
	{
		if constexpr (requires { TSurface::PlanCentreLine(Plan, GroundAt, Out); }) { return TSurface::PlanCentreLine(Plan, GroundAt, Out); }
		else { return false; }
	}
}

void AWbBuild::DrawRoadBand(const FPlanData& D)
{
	// The road to be as the smooth band it will be: its tiles' middles in route order, rounded off (Chaikin, three times)
	// so a gentle slant or a curve's staircase reads as one road, not tile jogs; asphalt, kerbs, a dashed middle.
	// Through the middles of the edges between its tiles (where the road really runs: a 45 degree run's tile middles zigzag,
	// its edge middles lie on one line), from the first tile's middle to the last's.
	if (D.RouteNodes.Num() < 2) { return; }
	TArray<FVector> Pts;
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	const bool bSurfaceLine = Terrain && RoadPlanCentreLine<FWbRoadSurface>(D.Plan, [Terrain](double X, double Y) { return Terrain->HeightAt(X, Y); }, Pts) && Pts.Num() >= 2;
	if (!bSurfaceLine)
	{
		Pts.Reset();
		Pts.Add(D.RouteNodes[0]);
		for (int32 i = 0; i + 1 < D.RouteNodes.Num(); ++i) { Pts.Add((D.RouteNodes[i] + D.RouteNodes[i + 1]) * 0.5); }
		Pts.Add(D.RouteNodes.Last());
	}
	for (int32 Pass = 0; Pass < (bSurfaceLine ? 0 : 3); ++Pass)
	{
		TArray<FVector> Next;
		Next.Reserve(Pts.Num() * 2);
		Next.Add(Pts[0]);
		for (int32 i = 0; i + 1 < Pts.Num(); ++i)
		{
			Next.Add(FMath::Lerp(Pts[i], Pts[i + 1], 0.25));
			Next.Add(FMath::Lerp(Pts[i], Pts[i + 1], 0.75));
		}
		Next.Add(Pts.Last());
		Pts = MoveTemp(Next);
	}
	const double Px = MetresPerPixel();
	const double HalfW = FMath::Max(State.RoadClass >= wb::kRoadMain ? 3.4 : 2.7, Px * 9.0), EW = FMath::Max(0.12, Px * 1.6);
	const FLinearColor Kerb = State.bOk ? ColBuild : ColWarn;
	const FVector Up(0, 0, 1);
	for (int32 i = 0; i + 1 < Pts.Num(); ++i)
	{
		const FVector A = Pts[i] + Up * 0.25, B = Pts[i + 1] + Up * 0.25;
		const FVector Dir = (B - A).GetSafeNormal2D(), Side(Dir.Y, -Dir.X, 0.0);
		Box(A, B, HalfW * 2.0, 0.12, State.bOk ? ColRoadFill : Faded(ColRoadFill, 0.6f));
		Box(A + Side * HalfW, B + Side * HalfW, EW, 0.05, Faded(Kerb, 0.8f));
		Box(A - Side * HalfW, B - Side * HalfW, EW, 0.05, Faded(Kerb, 0.8f));
		if ((i % 4) < 2) { Box(A + Up * 0.05, B + Up * 0.05, EW * 0.9, 0.04, Faded(ColBuild, 0.7f)); }
	}
	// A refused tile stays red where it is.
	for (int32 k = 0; k < D.RouteItems.Num(); ++k)
	{
		const int32 I = D.RouteItems[k];
		if (I < 0 || !D.Plan.items[size_t(I)].bad) { continue; }
		const FVector C = D.RouteNodes[k] + Up * 0.4;
		Box(C - FVector(4.0, 0, 0), C + FVector(4.0, 0, 0), 8.0, 0.1, Faded(ColBad, 0.55f));
	}
}

void AWbBuild::DrawContours(const TSet<FIntPoint>& Tiles)
{
	// docs/ui/building.md 3.4: the land's height where it matters, every 2 m and every 10 m stronger, from the map's corner
	// heights (marching squares), draped at their height. They are what makes a hill a hill from the game's camera.
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	const std::shared_ptr<const wb::Snapshot> Snap = Sim ? Sim->Snapshot() : nullptr;
	if (!Snap || !Snap->map) { return; }
	const wb::Map& Map = Snap->map->map;
	const double EW = FMath::Clamp(MetresPerPixel() * 1.6, 0.07, 2.5);
	const double Every = MetresPerPixel() < 0.45 ? 1.0 : 2.0;   // a metre apart close in, two further out; every 5th (10th) stronger
	const double Major = Every * 5.0;
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	if (!Terrain) { return; }
	// The land as it is drawn (smooth, not the tiles' whole-metre corners, whose contours run as staircases), sampled
	// every 4 m: a tile's 3 x 3 points, four cells. Each tile's lines are kept until the land changes, so a drag that
	// moves samples only the tiles it has not seen.
	const uint32 LandRev = Snap->map->land_revision;
	if (LandRev != ContourRevision || Every != ContourEvery || ContourCache.Num() > 20000) { ContourCache.Reset(); ContourRevision = LandRev; ContourEvery = Every; }
	// At most so many new tiles sampled a frame (the region's land costs about 3 us a sample): the rest fill in over the
	// next frames, so a drag never makes a frame late for its contours.
	int32 NewBudget = FMath::Max(8, FMath::RoundToInt32(FWbTune::Get().F(TEXT("build.contour_tiles_per_frame"), 48.0f)));
	for (const FIntPoint& T : Tiles)
	{
		const TArray<FVector4>* Lines = ContourCache.Find(T);
		if (!Lines && NewBudget <= 0) { bContoursPending = true; continue; }
		if (!Lines)
		{
			--NewBudget;
			TArray<FVector4>& Made = ContourCache.Add(T);
			Lines = &Made;
			if (!Map.has_tile(T.X, T.Y) || Map.tile(T.X, T.Y).water_level != wb::kNoWater) { continue; }   // no lines on a river's bed
			double H[3][3];
			for (int32 J = 0; J < 3; ++J) { for (int32 I = 0; I < 3; ++I) { H[J][I] = Terrain->HeightAt(T.X * 8.0 + I * 4.0, T.Y * 8.0 + J * 4.0); } }
			for (int32 CJ = 0; CJ < 2; ++CJ)
			{
				for (int32 CI = 0; CI < 2; ++CI)
				{
					const double C[4] = { H[CJ][CI], H[CJ][CI + 1], H[CJ + 1][CI + 1], H[CJ + 1][CI] };
					const double X0 = T.X * 8.0 + CI * 4.0, Y0 = T.Y * 8.0 + CJ * 4.0;
					const FVector2D Q[4] = { FVector2D(X0, Y0), FVector2D(X0 + 4.0, Y0), FVector2D(X0 + 4.0, Y0 + 4.0), FVector2D(X0, Y0 + 4.0) };
					const double Lo = FMath::Min(FMath::Min(C[0], C[1]), FMath::Min(C[2], C[3])), Hi = FMath::Max(FMath::Max(C[0], C[1]), FMath::Max(C[2], C[3]));
					for (double Z = FMath::CeilToDouble(Lo / Every) * Every; Z < Hi; Z += Every)
					{
						FVector2D Cross[4];
						int32 N = 0;
						for (int32 e = 0; e < 4 && N < 4; ++e)
						{
							const double A = C[e], B = C[(e + 1) & 3];
							if ((A < Z) == (B < Z)) { continue; }
							Cross[N++] = FMath::Lerp(Q[e], Q[(e + 1) & 3], (Z - A) / (B - A));
						}
						for (int32 k = 0; k + 1 < N; k += 2) { Made.Add(FVector4(Cross[k].X, Cross[k].Y, Cross[k + 1].X, Cross[k + 1].Y)); Made.Last().W = Cross[k + 1].Y; Made.Add(FVector4(Z, 0.0, 0.0, 0.0)); }
					}
				}
			}
		}
		for (int32 k = 0; k + 1 < Lines->Num(); k += 2)
		{
			const FVector4& Seg = (*Lines)[k];
			const double Z = (*Lines)[k + 1].X;
			const bool bMajor = FMath::IsNearlyZero(FMath::Fmod(Z, Major), 0.01);
			Box(FVector(Seg.X, Seg.Y, Z + 0.15), FVector(Seg.Z, Seg.W, Z + 0.15), bMajor ? EW * 1.7 : EW, 0.04, bMajor ? Faded(ColContour, 0.72f) : ColContour);
		}
	}
}

void AWbBuild::DrawSnapMarks()
{
	// docs/ui/building.md 3.1: the ends of track near the pointer, as small warm rings: where a drag would continue a line.
	FWbRailSim* Sim = Rail.IsValid() ? Rail->GetRailSim() : nullptr;
	const std::shared_ptr<const wb::Snapshot> Snap = Sim ? Sim->Snapshot() : nullptr;
	if (!Snap || !Snap->map) { return; }
	const wb::Map& Map = Snap->map->map;
	const AWbTerrain* Terrain = AWbTerrain::Get(this);
	const FIntPoint C(FMath::FloorToInt32(State.PointerMap.X / 8.0), FMath::FloorToInt32(State.PointerMap.Y / 8.0));
	TMap<FIntPoint, TPair<int32, double>> Nodes;   // node -> pieces touching it, their height there
	// Night 5: the pieces are counted two tiles beyond the marked
	// square, or track crossing the square's edge looked like a loose end there.
	for (int32 TY = C.Y - 10; TY <= C.Y + 10; ++TY)
	{
		for (int32 TX = C.X - 10; TX <= C.X + 10; ++TX)
		{
			if (!Map.has_tile(TX, TY)) { continue; }
			const wb::Tile& T = Map.tile(TX, TY);
			if (T.track == 0) { continue; }
			for (int32 Pc = 0; Pc < wb::kPieceCount; ++Pc)
			{
				if ((T.track & (1u << Pc)) == 0) { continue; }
				for (const wb::Edge E : { wb::kPieceEndA[Pc], wb::kPieceEndB[Pc] })
				{
					TPair<int32, double>& N = Nodes.FindOrAdd(FIntPoint(2 * TX + wb::kEdgeHx[E], 2 * TY + wb::kEdgeHy[E]));
					++N.Key;
					N.Value = T.formation != wb::kFormNone ? wb::formation_edge_mm(T.formation, T.formation_level, E) / 1000.0 : (Terrain ? Terrain->HeightAt(TX * 8.0 + 4.0, TY * 8.0 + 4.0) : 0.0);
				}
			}
		}
	}
	const double Px = MetresPerPixel();
	const double W = FMath::Max(0.18, Px * 2.0), S = FMath::Max(1.2, Px * 8.0);
	for (const TPair<FIntPoint, TPair<int32, double>>& N : Nodes)
	{
		if (N.Value.Key != 1) { continue; }
		if (FMath::Abs(N.Key.X * 0.5 - C.X - 0.5) > 8.0 || FMath::Abs(N.Key.Y * 0.5 - C.Y - 0.5) > 8.0) { continue; }
		const FVector2D P = NodeXY(N.Key.X, N.Key.Y);
		const double Z = N.Value.Value + 0.5;
		constexpr int32 Segs = 10;      // round, as the pointer's ring: a square read as a stray tile outline
		for (int32 i = 0; i < Segs; ++i)
		{
			const double A0 = 2.0 * PI * i / Segs, A1 = 2.0 * PI * (i + 1) / Segs;
			Box(FVector(P.X + S * FMath::Cos(A0), P.Y + S * FMath::Sin(A0), Z), FVector(P.X + S * FMath::Cos(A1), P.Y + S * FMath::Sin(A1), Z), W, 0.12, Faded(ColSnap, 0.7f));
		}
	}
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
	const float BaseScale = Scale;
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
	// build-lead: the line's tags (structures at their place, the line in figures by the pointer) are drawn here too while the
	// interface does not draw them yet (build.part_tags 1), in the same plain style as the rest.
	const bool bLineTags = Build->bDrawLabels || FWbTune::Get().F(TEXT("build.part_tags"), 0.0f) > 0.5f;
	if (!bLineTags || S.Tool == EWbBuildTool::None) { return; }
	const auto Label = [&](const FString& Text, float X, float Y, const FLinearColor& Color)
	{
		float W = 0.0f, H = 0.0f;
		const float TagScale = BaseScale * 1.3f;   // build-lead: tags that read on a 3440 wide screen
		GetTextSize(Text, W, H, Font, TagScale);
		// Never cut by the screen's edge (or under the top bar): a label whose place runs off is held inside.
		X = FMath::Clamp(X, 10.0f * TagScale, FMath::Max(10.0f * TagScale, float(Canvas->SizeX) - W - 10.0f * TagScale));
		Y = FMath::Clamp(Y, 36.0f * TagScale, FMath::Max(36.0f * TagScale, float(Canvas->SizeY) - H - 10.0f * TagScale));
		DrawRect(FLinearColor(0.03f, 0.04f, 0.05f, 0.78f), X - 6.0f * TagScale, Y - 3.0f * TagScale, W + 12.0f * TagScale, H + 6.0f * TagScale);
		DrawText(Text, Color, X, Y, Font, TagScale);
		return H + 8.0f * TagScale;
	};
	const FLinearColor White(0.95f, 0.96f, 0.98f), Dim(0.68f, 0.72f, 0.78f), Red(1.0f, 0.42f, 0.36f), Green(0.55f, 0.92f, 0.62f);
	if (bLineTags && S.bHasPlan)
	{
		// Each structure's tag at its place: what it is, how big, its price, and why the tool chose it.
		for (const FWbBuildPart& Part : S.Parts)
		{
			if (!Part.bTag) { continue; }
			const FVector Screen = Project(Wb::ToUE(Part.MapPos.X, Part.MapPos.Y, Part.MapPos.Z + 2.0), false);
			if (Screen.Z <= 0.0) { continue; }
			const FLinearColor Col = Part.bBad ? Red : Part.Kind == EWbPartKind::Bridge ? FLinearColor(0.62f, 0.80f, 1.0f) : Part.Kind == EWbPartKind::Tunnel ? FLinearColor(0.80f, 0.66f, 1.0f)
				: Part.Kind == EWbPartKind::Embankment ? FLinearColor(1.0f, 0.78f, 0.36f) : FLinearColor(0.95f, 0.58f, 0.36f);
			const float H = Label(FString::Printf(TEXT("%s · %s"), *Part.Label, *Money(Part.Cost)), float(Screen.X) - 60.0f * Scale, float(Screen.Y) - 34.0f * Scale, Col);
			if (!Part.Why.IsEmpty()) { Label(Part.Why, float(Screen.X) - 60.0f * Scale, float(Screen.Y) - 34.0f * Scale + H, Dim); }
		}
	}
	if (!Build->bDrawLabels)
	{
		// Only the line's figures by the pointer: its length, climb, steepest gradient and the fix, under the interface's chip.
		if (bPointer && S.bHasPlan && S.Profile.Num() > 1)
		{
			float LX = float(Pointer.X) + 22.0f * Scale, LY = float(Pointer.Y) + 64.0f * Scale;
			const double Climb = S.EndM - S.StartM;
			FString Fig = FString::Printf(TEXT("%d m · %s %d m"), FMath::RoundToInt32(S.LengthM), Climb >= 0.0 ? TEXT("climbs") : TEXT("falls"), FMath::RoundToInt32(FMath::Abs(Climb)));
			if (S.SteepestOneIn > 0) { Fig += FString::Printf(TEXT(" · steepest 1 in %d"), S.SteepestOneIn); }
			if (S.EndNudge != 0) { Fig += FString::Printf(TEXT(" · end %+d m"), S.EndNudge); }
			if (S.HeightMode == EWbHeightMode::Level) { Fig += TEXT(" · keeping level"); }
			LY += Label(Fig, LX, LY, Dim);
			if (!S.bOk && S.Fixes.Num() > 0) { Label(FString::Printf(TEXT("Enter  %s"), *S.Fixes[0].Text), LX, LY, Green); }
		}
		return;
	}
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
