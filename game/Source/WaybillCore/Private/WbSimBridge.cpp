#include "WbSimBridge.h"
#include "WbProfile.h"
#include "WbRailSim.h"
#include "WbSimThread.h"
#include "WbUiSimHost.h"

#include "Misc/FileHelper.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

THIRD_PARTY_INCLUDES_START
#include "wb/api.h"
#include "wb/present/object.h"
#include "wb/present/pose.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"
#include "wb/present/road_geom.h"
THIRD_PARTY_INCLUDES_END

#include <algorithm>
#include <memory>
#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogWbSim, Log, All);

namespace
{
	/**
	 * roads-engine: the ground kind the land, its plants and its painting read for a tile: a road the core laid (the region's,
	 * a town's new street, the player's) on a tile whose own ground is still grass reads as a street (a lane for class 1),
	 * as the county maps paint theirs, so nothing grows through it and the ground draws its band. A motorway's corridor
	 * (class 5 without arms) keeps its ground: its verges grow.
	 */
	uint8 RoadGround(const wb::Tile& T)
	{
		const uint8 Cls = wb::road_class(T.road);
		if (Cls == 0 || T.ground == uint8(wb::Ground::Water) || wb::road_edges(T.road) == 0) { return T.ground; }
		if (T.ground == uint8(wb::Ground::RoadCobble) || T.ground == uint8(wb::Ground::LaneDirt) || T.ground == uint8(wb::Ground::Paving)) { return T.ground; }
		return uint8(Cls <= 1 ? wb::Ground::LaneDirt : wb::Ground::RoadCobble);
	}

	/**
	 * water (2026-11-16): the tiles quays and shipyards stand on, in the rectangle [X0, X1) x [Y0, Y1) (FWbMapData::DockWater,
	 * DockFace): the level of the water each faces, so the land holds made ground there (a quay was drawn at the shore's
	 * height, the water up to its deck and between its tiles).
	 */
	void FillDocks(const wb::MapSnapshot& S, FWbMapData& M, int32 X0, int32 Y0, int32 X1, int32 Y1)
	{
		if (M.DockWater.Num() != M.W * M.H) { M.DockWater.Init(FWbMapData::NoWater, M.W * M.H); M.DockFace.Init(0, M.W * M.H); }
		X0 = FMath::Max(X0, 0); Y0 = FMath::Max(Y0, 0); X1 = FMath::Min(X1, M.W); Y1 = FMath::Min(Y1, M.H);
		for (int32 Y = Y0; Y < Y1; ++Y) { for (int32 X = X0; X < X1; ++X) { M.DockWater[Y * M.W + X] = FWbMapData::NoWater; M.DockFace[Y * M.W + X] = 0; } }
		static const int32 DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
		const wb::Map& Map = S.map;
		const auto Mark = [&](int32 X, int32 Y, int32 Edge, bool bYard)
		{
			if (X < X0 || Y < Y0 || X >= X1 || Y >= Y1) { return; }
			const int32 FX = X + DX[Edge & 3], FY = Y + DY[Edge & 3];
			if (!Map.has_tile(FX, FY)) { return; }
			const wb::Tile& F = Map.tile(FX, FY);
			if (F.ground != uint8(wb::Ground::Water) || F.water_level == wb::kNoWater) { return; }
			M.DockWater[Y * M.W + X] = int8(F.water_level);
			M.DockFace[Y * M.W + X] = uint8((Edge & 3) | (bYard ? 4 : 0));
		};
		for (const wb::StationView& St : S.stations)
		{
			for (const wb::StationPart& Part : St.parts)
			{
				if (Part.kind != wb::kPartQuay) { continue; }
				for (int32 dy = 0; dy < Part.h; ++dy) { for (int32 dx = 0; dx < Part.w; ++dx) { Mark(Part.x0 + dx, Part.y0 + dy, Part.rot, false); } }
			}
		}
		for (const wb::DepotView& D : S.depots)
		{
			if (D.mode == wb::kModeWater) { Mark(D.x, D.y, D.entry, true); }
		}
	}
}

namespace
{
	/**
	 * rail (the decades): the core's yard on a tile (docs/core/api.md 17.5), where it is open ground: a yard means
	 * nothing under a road, track, a station or depot, a building or a site (blocked or with a formation), trees or water.
	 */
	uint8 YardOf(const wb::Tile& T)
	{
		if (T.yard == wb::kYardNone || T.track != 0 || T.station != 0 || T.depot != 0 || wb::road_class(T.road) != 0 || (T.flags & wb::kTileBlocked) != 0
			|| T.formation != wb::kFormNone || T.forest_type != 0 || T.ground == uint8(wb::Ground::Water) || T.ground == uint8(wb::Ground::ForestFloor))
		{
			return 0;
		}
		return T.yard <= wb::kYardGarden ? T.yard : uint8(wb::kYardLawn);
	}

	bool ReadUtf8(const FString& Path, std::string& Out)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			return false;
		}
		Out.assign(reinterpret_cast<const char*>(Bytes.GetData()), size_t(Bytes.Num()));
		return true;
	}

	FORCEINLINE FVector V(const wb::present::Vec3& A) { return FVector(A.x, A.y, A.z); }

	FWbPose ToPose(const wb::present::Xform& X)
	{
		FWbPose P;
		P.Pos = V(X.pos);
		P.Forward = V(X.forward);
		P.Up = V(X.up);
		return P;
	}

	/** roads-engine: how far a road's drawn corridor reaches beyond its tile, in tiles (a motorway's two carriageways, hard
	 * shoulders and verges about 20 m either side of its line); and what it marks (FWbMapData::RoadNear). */
	int32 RoadReachTiles(wb::u16 Road) { const int32 C = wb::road_class(Road); return C >= 5 ? 3 : C >= 3 ? 1 : 0; }
	uint8 RoadNearAt(const wb::Map& Map, int32 X, int32 Y)
	{
		uint8 Near = 0;
		for (int32 DY = -3; DY <= 3; ++DY)
		{
			for (int32 DX = -3; DX <= 3; ++DX)
			{
				if (!Map.has_tile(X + DX, Y + DY)) { continue; }
				const wb::u16 R = Map.tile(X + DX, Y + DY).road;
				if (wb::road_class(R) == 0) { continue; }
				const int32 Reach = RoadReachTiles(R), D = FMath::Max(FMath::Abs(DX), FMath::Abs(DY));
				if (D > Reach) { continue; }
				Near = FMath::Max(Near, uint8(wb::road_class(R) >= 5 ? 2 : 1));
			}
		}
		return Near;
	}
	void FillRoadNear(const wb::Map& Map, FWbMapData& M, int32 X0, int32 Y0, int32 X1, int32 Y1)
	{
		if (M.RoadNear.Num() != M.W * M.H) { return; }
		X0 = FMath::Max(X0, 0); Y0 = FMath::Max(Y0, 0); X1 = FMath::Min(X1, M.W); Y1 = FMath::Min(Y1, M.H);
		// Each road marks round it (roads are few; a whole 32 km map is 16 million tiles).
		for (int32 Y = Y0; Y < Y1; ++Y) { FMemory::Memzero(&M.RoadNear[Y * M.W + X0], FMath::Max(0, X1 - X0)); }
		for (int32 Y = FMath::Max(Y0 - 3, 0); Y < FMath::Min(Y1 + 3, M.H); ++Y)
		{
			for (int32 X = FMath::Max(X0 - 3, 0); X < FMath::Min(X1 + 3, M.W); ++X)
			{
				const wb::u16 R = Map.tile(X, Y).road;
				if (wb::road_class(R) == 0) { continue; }
				const int32 Reach = RoadReachTiles(R);
				const uint8 Mark = uint8(wb::road_class(R) >= 5 ? 2 : 1);
				for (int32 QY = FMath::Max(Y - Reach, Y0); QY <= FMath::Min(Y + Reach, Y1 - 1); ++QY)
				{
					for (int32 QX = FMath::Max(X - Reach, X0); QX <= FMath::Min(X + Reach, X1 - 1); ++QX)
					{
						uint8& Cell = M.RoadNear[QY * M.W + QX];
						Cell = FMath::Max(Cell, Mark);
					}
				}
			}
		}
	}

	/**
	 * plan (buildings along diagonal streets): the nearest town street in front of a point as drawn (the core's road geometry):
	 * its distance, direction, nearest point and class; OutDist 1e9 when none is within 20 m. Motorways and junction
	 * movements do not count. A bulk fill shares one cache of the lines per 16-tile cell (GStreetCache, set by FillObjects);
	 * a single object builds its own small window.
	 */
	struct FStreetSeg { FVector2D A, B; uint8 Cls; };
	thread_local TMap<FIntPoint, TArray<FStreetSeg>>* GStreetCache = nullptr;
	thread_local int32 GTurnedToStreet = 0;   // (counted over a bulk fill, for its log line)
	void StreetSegs(const wb::Map& Map, int32 X0, int32 Y0, int32 X1, int32 Y1, TArray<FStreetSeg>& Out)
	{
		X0 = FMath::Max(X0, 0); Y0 = FMath::Max(Y0, 0); X1 = FMath::Min(X1, int32(Map.width())); Y1 = FMath::Min(Y1, int32(Map.height()));
		if (X1 <= X0 || Y1 <= Y0) { return; }
		wb::present::RoadGeometry G;
		FWbRailSim::BuildRoadGeometry(Map, X0, Y0, X1, Y1, G, 4.0);
		for (const wb::present::RoadLine& L : G.lines)
		{
			if (L.cls < 1 || L.cls > 4 || L.deck) { continue; }   // (junction movements count: a street goes on through its junctions)
			for (size_t K = 1; K < L.samples.size(); ++K)
			{
				Out.Add({ FVector2D(L.samples[K - 1].pos.x, L.samples[K - 1].pos.y), FVector2D(L.samples[K].pos.x, L.samples[K].pos.y), L.cls });
			}
		}
	}
	void NearestStreet(const wb::Map& Map, const FVector2D& P, const FVector2D& Front, double& OutDist, FVector2D& OutDir, FVector2D& OutPoint, uint8& OutCls)
	{
		OutDist = 1e9;
		const int32 TX = FMath::FloorToInt32(P.X / 8.0), TY = FMath::FloorToInt32(P.Y / 8.0);
		TArray<FStreetSeg> Local;
		const TArray<FStreetSeg>* Segs = nullptr;
		if (GStreetCache)
		{
			const FIntPoint Cell(TX >> 4, TY >> 4);
			TArray<FStreetSeg>* Found = GStreetCache->Find(Cell);
			if (!Found)
			{
				Found = &GStreetCache->Add(Cell);
				StreetSegs(Map, Cell.X * 16 - 3, Cell.Y * 16 - 3, Cell.X * 16 + 19, Cell.Y * 16 + 19, *Found);
			}
			Segs = Found;
		}
		else
		{
			StreetSegs(Map, TX - 4, TY - 4, TX + 5, TY + 5, Local);
			Segs = &Local;
		}
		for (const FStreetSeg& S : *Segs)
		{
			const FVector2D AB = S.B - S.A;
			const double L2 = AB.SizeSquared();
			if (L2 < 1e-6) { continue; }
			const double T = FMath::Clamp(FVector2D::DotProduct(P - S.A, AB) / L2, 0.0, 1.0);
			const FVector2D K = S.A + AB * T;
			const double D = FVector2D::Distance(P, K);
			if (FVector2D::DotProduct(K - P, Front) < 0.3 * D) { continue; }   // only the street it fronts (within 72 degrees of its front)
			if (D < OutDist && D < 20.0) { OutDist = D; OutDir = AB / FMath::Sqrt(L2); OutPoint = K; OutCls = S.Cls; }
		}
	}

	/** One of the map's objects (slot I, alive) as the renderer takes it; false for a type the content does not know. */
	bool ToMapObject(const wb::Map& Map, wb::u32 I, const wb::Content& Content, FWbMapObject& Obj, const FWbMapData* Near = nullptr)
	{
		const wb::MapObject& O = Map.objects.at(I);
		if (O.type >= Content.objects.size())
		{
			return false;
		}
		const wb::ObjectType& Type = Content.objects[O.type];
		// roads-engine: no tree, bush or hedge in a road's drawn corridor (a motorway's verges are wider than its tiles; a
		// main road's verge is the tile beside it): where its trunk or the middle of its crown would stand on it.
		if (Type.category == wb::ObjCategory::Nature)
		{
			const double R = FMath::Min(Type.radius_dm * 0.1, 4.0) * 0.5;
			const double Xm = O.x_mm * 0.001, Ym = O.y_mm * 0.001;
			for (int32 K = 0; K < 5; ++K)
			{
				const double PX = Xm + (K == 1 ? R : K == 2 ? -R : 0.0), PY = Ym + (K == 3 ? R : K == 4 ? -R : 0.0);
				const int32 TX = FMath::FloorToInt32(PX / 8.0), TY = FMath::FloorToInt32(PY / 8.0);
				const bool bMask = Near && Near->RoadNear.Num() == Near->W * Near->H && TX >= 0 && TY >= 0 && TX < Near->W && TY < Near->H;
				const uint8 Near1 = bMask ? Near->RoadNear[TY * Near->W + TX] : RoadNearAt(Map, TX, TY);
				if (Near1 == 2) { return false; }
				// On a road tile: only a street tree at the kerb (colour's, main 34ccf484): a straight tile, at least 3.3 m off
				// its centre line (the drawn footway); none nearer the middle, none on a junction or a bend. Only the trunk's
				// point counts here (the crown may hang over the street).
				if (K == 0 && Near1 == 1 && Map.has_tile(TX, TY) && wb::road_class(Map.tile(TX, TY).road) != 0)
				{
					const wb::u16 Road = Map.tile(TX, TY).road;
					const int32 Edges = int32(wb::road_edges(Road));
					const double CX = TX * 8.0 + 4.0, CY = TY * 8.0 + 4.0;
					const bool bStraight = Edges == 5 || Edges == 10;
					// edges 5: south and north (the street runs north-south, the kerb is off it east or west); 10: east and west.
					const double Off = Edges == 5 ? FMath::Abs(PX - CX) : FMath::Abs(PY - CY);
					// A marked main road's carriageway is 3.7 m either side (wb::present::road_lane_offset_m: 1.85 x 2), the kerb
					// or hard strip beyond: no room for a tree on its own tile.
					const bool bWide = wb::road_class(Road) >= wb::kRoadMain && wb::road_surface(Road) >= wb::kSurfaceMarked;
					if (!bStraight || Off < (bWide ? 3.95 : 3.3)) { return false; }
				}
			}
		}
		Obj.Asset = FName(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str()));
		Obj.Pos = FVector2D(O.x_mm * 0.001, O.y_mm * 0.001);
		// Quarter turns, the free-standing object's fine turn and the edge-object rule, all in one
		// (docs/core/api.md, section 3): counter-clockwise, the front facing south at 0.
		Obj.Bearing = float(180.0 - wb::present::object_yaw_deg(O, Type));
		// plan (2026-11-16): a
		// building whose nearest street is a diagonal (a staircase of chord tiles, docs/core/api.md 24.1) turns to face it
		// square on, instead of standing at 45 degrees to it with a corner in the footway, when its art turned still fits its
		// plot (a metre over at most: the next plot along a diagonal is 11.3 m on). A one-tile plot's centre is 8.5 m from the
		// diagonal's middle line, as a building beside a straight street is 8 m from it, so it turns where it stands. Every
		// reader of the bearing follows (its foundation, the ground under it, people at its door).
		if (Type.category == wb::ObjCategory::Building && Type.fp_w > 0 && Type.fp_w <= 3 && Type.fp_h <= 3 && FWbSimBridge::BuildingHalfSize())
		{
			const FVector2D C(O.x_mm * 0.001, O.y_mm * 0.001);
			const int32 FW = (O.rot & 1) != 0 ? Type.fp_h : Type.fp_w, FH = (O.rot & 1) != 0 ? Type.fp_w : Type.fp_h;
			const int32 BX0 = int32((O.x_mm - FW * 4000) / 8000), BY0 = int32((O.y_mm - FH * 4000) / 8000);
			// The street as it is drawn and driven (the core's road geometry, wb/present/road_geom.h): a staircase of any slope
			// is a straight line at its own angle there (45 degrees, or 63 for E, N, N), a curve a curve.
			double Best = 1e9;
			FVector2D BestN(0, 0), BestD(1, 0), BestK(0, 0);
			uint8 BestCls = 0;
			const double Yaw0 = FMath::DegreesToRadians(wb::present::object_yaw_deg(O, Type));
			NearestStreet(Map, C, FVector2D(FMath::Sin(Yaw0), -FMath::Cos(Yaw0)), Best, BestD, BestK, BestCls);   // (front: (sin yaw, -cos yaw))
			// Off square to the map by more than 8 degrees: a building square to the map stands askew to it.
			const double Off = FMath::Fmod(FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(BestD.Y, BestD.X))), 90.0);
			const bool bDiagonal = Best < 1e8 && Off > 8.0 && Off < 82.0;
			if (Best < 1e8)
			{
				BestN = FVector2D(-BestD.Y, BestD.X);
				if (FVector2D::DotProduct(BestN, BestK - C) < 0.0) { BestN = -BestN; }   // toward the street
			}
			// Turned square on, it must stay clear of every other building's tiles, track, stations and water.
			bool bTurn = false;
			if (bDiagonal && Best < FMath::Max(FW, FH) * 4.0 + 8.5 && !BestN.IsNearlyZero())   // (a plot one step back from a slanting street: 11.3 m)
			{
				FVector2D Half(0, 0);
				if (!FWbSimBridge::BuildingHalfSize()(FName(UTF8_TO_TCHAR(Type.id.c_str())), FName(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str())), Half) || Half.X < 1.0 || Half.Y < 1.0)
				{
					Half = FVector2D((O.rot & 1) != 0 ? FH : FW, (O.rot & 1) != 0 ? FW : FH) * 4.0 - FVector2D(0.75, 0.75);   // unknown art: its plot, a little in
				}
				// (Half is in the art's frame: X across its front, Y front to back, whatever its quarter turn on the map.)
				const FVector2D Fwd = BestN, Side(-BestN.Y, BestN.X);
				const FVector2D HalfIn = Half - FVector2D(1.0, 1.0);   // (a metre's overlap allowed: art never fills its plot to the edge)
				bTurn = true;   // (turned, its front is further from the street than its corner was: no street test)
				const auto Overlaps = [&](int32 TX, int32 TY)
				{
					// The turned rectangle against the tile square (separating axes: the map's two and the rectangle's two).
					const FVector2D TC(TX * 8.0 + 4.0, TY * 8.0 + 4.0);
					const FVector2D D = TC - C;
					const double RX = FMath::Abs(Side.X) * HalfIn.X + FMath::Abs(Fwd.X) * HalfIn.Y, RY = FMath::Abs(Side.Y) * HalfIn.X + FMath::Abs(Fwd.Y) * HalfIn.Y;
					if (FMath::Abs(D.X) >= 4.0 + RX || FMath::Abs(D.Y) >= 4.0 + RY) { return false; }
					const double SqS = 4.0 * (FMath::Abs(Side.X) + FMath::Abs(Side.Y)), SqF = 4.0 * (FMath::Abs(Fwd.X) + FMath::Abs(Fwd.Y));
					if (FMath::Abs(FVector2D::DotProduct(D, Side)) >= HalfIn.X + SqS || FMath::Abs(FVector2D::DotProduct(D, Fwd)) >= HalfIn.Y + SqF) { return false; }
					return true;
				};
				for (int32 TY = BY0 - 2; TY <= BY0 + FH + 1 && bTurn; ++TY)
				{
					for (int32 TX = BX0 - 2; TX <= BX0 + FW + 1 && bTurn; ++TX)
					{
						if ((TX >= BX0 && TX < BX0 + FW && TY >= BY0 && TY < BY0 + FH) || !Map.has_tile(TX, TY)) { continue; }
						const wb::Tile& T = Map.tile(TX, TY);
						const bool bTaken = (T.flags & wb::kTileBlocked) != 0 || T.track != 0 || T.station != 0 || T.ground == uint8(wb::Ground::Water);
						if (bTaken && Overlaps(TX, TY)) { bTurn = false; }
					}
				}
			}
			if (bTurn) { ++GTurnedToStreet; }
			if (bTurn)
			{
				// yaw 0: the front faces south (-y); counter-clockwise from above: the front is (sin yaw, -cos yaw).
				const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(BestN.X, -BestN.Y));
				Obj.Bearing = float(180.0 - Yaw);
			}
		}
		Obj.Seed = O.variant;
		Obj.FootW = Type.fp_w;
		Obj.FootH = Type.fp_h;
		Obj.bOnWater = (Type.flags & wb::kObjOnWater) != 0 && Type.fp_w == 0;
		Obj.SimId = Map.objects.id_at(I) + 1;   // rail (chunks)
		Obj.TypeId = FName(UTF8_TO_TCHAR(Type.id.c_str()));   // rail (the decades): the era buildings' art, when it is there
		return true;
	}

	/** perf-cpu: the hedges as drawn (FWbMapData::Hedge) over tiles [X0, X1) x [Y0, Y1); a cell's HedgeRev moves when one changes. */
	void FillHedges(const wb::Map& Map, FWbMapData& M, int32 X0, int32 Y0, int32 X1, int32 Y1)
	{
		X0 = FMath::Max(X0, 0); Y0 = FMath::Max(Y0, 0); X1 = FMath::Min(X1, M.W); Y1 = FMath::Min(Y1, M.H);
		const int32 CellsX = (M.W + FWbMapData::HedgeCell - 1) / FWbMapData::HedgeCell;
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				const int32 I = Y * M.W + X;
				uint8 H = 0;
				if (Map.tile(X, Y).hedge != 0 && !(M.RoadNear.Num() == M.W * M.H && M.RoadNear[I] == 2))
				{
					bool bNwSe = false;
					const uint8 D = wb::hedge_diagonal_drawn(Map, X, Y, &bNwSe);
					H = uint8(wb::hedge_drawn(Map, X, Y, wb::kEdgeS) | (wb::hedge_drawn(Map, X, Y, wb::kEdgeW) << 2) | (D << 4) | (D != 0 && bNwSe ? 0x40 : 0));
				}
				if (H != M.Hedge[I])
				{
					M.Hedge[I] = H;
					++M.HedgeRev[(Y / FWbMapData::HedgeCell) * CellsX + X / FWbMapData::HedgeCell];
				}
			}
		}
	}

	/** The simulation's season starts on 1 March; the presentation's 0 is the late-spring look of mid May. */
	float PresentationSeason(double CoreSeason)
	{
		return float(FMath::Frac(CoreSeason - 0.19 + 1.0));
	}
}

TFunction<bool(FName TypeId, FName Asset, FVector2D& OutHalf)>& FWbSimBridge::BuildingHalfSize()
{
	static TFunction<bool(FName TypeId, FName Asset, FVector2D& OutHalf)> Fn;
	return Fn;
}

struct FWbSimBridge::FImpl
{
	wb::ContentPtr Content;
	TUniquePtr<wb::Sim> Sim;
	wb::present::Terrain Terrain;
	std::shared_ptr<const wb::MapSnapshot> BuiltFrom;     // what Terrain was built from
	// perf-cpu: the track's centre lines, worked out once per track revision. GetTrack was asked for them every frame a
	// town built somewhere (the ground of that place) and made the whole map's geometry each time: 200-300 ms on the region.
	TArray<FWbTrackLine> TrackLines;
	TArray<FWbTrackStructure> TrackStructures;
	uint32 TrackRev = 0;
	bool bHaveTrack = false;
	// rail (chunks): the map at the last ConsumeMapChange, and the one before it (what DiffObjects compares). Holding
	// them keeps their chunks alive, so comparing against them is exact (docs/core/api.md 12.1).
	std::shared_ptr<const wb::MapSnapshot> SeenMap, PrevSeenMap;
	uint32 SeenLand = 0, SeenTrack = 0;
	bool bSeenAny = false;
	FWbSimThread Thread;
	uint32 TickAtStart = 0;
	// vehicles-engine (night 4): every tick's snapshot of the last 16 ticks (half a second at 1x; the trains' views make each one a few MB on a big network), written by the simulation thread
	mutable FCriticalSection RingLock;
	TArray<std::shared_ptr<const wb::Snapshot>> Ring;
	void Remember(std::shared_ptr<const wb::Snapshot> S)
	{
		if (!S) { return; }
		FScopeLock Lock(&RingLock);
		if (Ring.Num() > 0 && Ring.Last() && Ring.Last()->tick >= S->tick) { if (Ring.Last()->tick == S->tick) { return; } Ring.Reset(); }
		Ring.Add(MoveTemp(S));
		if (Ring.Num() > 16) { Ring.RemoveAt(0, Ring.Num() - 16, EAllowShrinking::No); }
	}
	TFuture<void> SaveTask;   // big maps and memory: an autosave being encoded and written off the game thread

	/** Keeps the terrain in step with the map. Game thread. */
	std::shared_ptr<const wb::Snapshot> Refresh()
	{
		std::shared_ptr<const wb::Snapshot> Snap = Sim->snapshot();
		if (Snap && Snap->map != BuiltFrom)
		{
			// rail (chunks): only round the chunks that changed (docs/core/api.md 12.1): bit for bit what build gives, a
			// fraction of a millisecond against 8 to 10 on a 4 km map, and the towns change the map every few seconds.
			if (BuiltFrom && BuiltFrom->map.width() == Snap->map->map.width() && BuiltFrom->map.height() == Snap->map->map.height())
			{
				Terrain.update(Snap->map->map, BuiltFrom->map);
			}
			else
			{
				Terrain.build(Snap->map->map);
			}
			BuiltFrom = Snap->map;
		}
		return Snap;
	}
};

bool WbReadContentFile(void* User, const char* Name, std::string& Out)
{
	const FString* Dir = static_cast<const FString*>(User);
	return Dir != nullptr && ReadUtf8(*Dir / UTF8_TO_TCHAR(Name), Out);
}

FWbSimBridge::FWbSimBridge() : Impl(MakeUnique<FImpl>()) {}

FWbSimBridge::~FWbSimBridge()
{
	if (Impl->SaveTask.IsValid()) { Impl->SaveTask.Wait(); }   // big maps and memory: a save still being written finishes
	Stop();
}

bool FWbSimBridge::IsLoaded() const
{
	return Impl->Sim.IsValid();
}

bool FWbSimBridge::Load(const FString& ContentDir, const FString& MapName, FString& OutError)
{
	std::string MapText, Err;
	const FString MapPath = ContentDir / TEXT("maps") / (MapName + TEXT(".wbmap"));
	if (!ReadUtf8(MapPath, MapText))
	{
		OutError = FString::Printf(TEXT("map not found: %s"), *MapPath);
		return false;
	}
	// The core says which content files there are and reads them in its order (wb::load_content).
	FString Dir = ContentDir;
	const wb::ContentPtr Content = wb::load_content(&WbReadContentFile, &Dir, &Err);
	if (!Content)
	{
		OutError = FString::Printf(TEXT("content in %s: %s"), *ContentDir, UTF8_TO_TCHAR(Err.c_str()));
		return false;
	}
	Impl->Content = Content;
	Impl->Sim = MakeUnique<wb::Sim>(Impl->Content);
	if (!Impl->Sim->load_map(MapText, &Err))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *MapPath, UTF8_TO_TCHAR(Err.c_str()));
		Impl->Sim.Reset();
		return false;
	}
	Impl->Refresh();
	UE_LOG(LogWbSim, Display, TEXT("LogWb: simulation loaded %s: %d object types, %d vehicle types, state hash %016llx"),
		*MapPath, int32(Content->objects.size()), int32(Content->vehicles.size()), Impl->Sim->state_hash());
	return true;
}

FString FWbSimBridge::SaveDir() { return FPaths::ProjectSavedDir() / TEXT("Games"); }

bool FWbSimBridge::LoadSaved(const FString& ContentDir, const FString& SaveFile, FString& OutError)
{
	FString Path = SaveFile;
	if (FPaths::GetPath(Path).IsEmpty()) { Path = SaveDir() / Path; }
	if (FPaths::GetExtension(Path).IsEmpty()) { Path += TEXT(".wbsave"); }
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		OutError = FString::Printf(TEXT("saved game not found: %s"), *Path);
		return false;
	}
	std::string Err;
	FString Dir = ContentDir;
	const wb::ContentPtr Content = wb::load_content(&WbReadContentFile, &Dir, &Err);
	if (!Content)
	{
		OutError = FString::Printf(TEXT("content in %s: %s"), *ContentDir, UTF8_TO_TCHAR(Err.c_str()));
		return false;
	}
	Impl->Content = Content;
	Impl->Sim = MakeUnique<wb::Sim>(Impl->Content);
	if (!Impl->Sim->load_state(Bytes.GetData(), size_t(Bytes.Num()), &Err))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		Impl->Sim.Reset();
		return false;
	}
	bFromSave = true;
	Impl->Refresh();
	UE_LOG(LogWbSim, Display, TEXT("LogWb: simulation loaded the saved game %s: tick %u, state hash %016llx"), *Path, Impl->Sim->tick(), Impl->Sim->state_hash());
	return true;
}

bool FWbSimBridge::Save(const FString& SaveFile, FString& OutError) const
{
	if (!Impl->Sim) { OutError = TEXT("no simulation"); return false; }
	FString Path = SaveFile;
	if (FPaths::GetPath(Path).IsEmpty()) { Path = SaveDir() / Path; }
	if (FPaths::GetExtension(Path).IsEmpty()) { Path += TEXT(".wbsave"); }
	std::vector<wb::u8> Bytes;
	Impl->Sim->save_state(Bytes);
	if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(Bytes.data(), int32(Bytes.size())), *Path))
	{
		OutError = FString::Printf(TEXT("could not write %s"), *Path);
		return false;
	}
	UE_LOG(LogWbSim, Display, TEXT("LogWb: simulation saved to %s: %d bytes, tick %u, state hash %016llx"), *Path, int32(Bytes.size()), Impl->Sim->tick(), Impl->Sim->state_hash());
	return true;
}

bool FWbSimBridge::SaveInBackground(const FString& SaveFile, FString& OutError)
{
	// big maps and memory: the game is captured here (core: a fraction of a millisecond, the map's chunks shared), then encoded
	// and written on a worker thread: a 32 km game's save is seconds of encoding the game thread no longer waits for
	// (docs/core/api.md 21.5, "Saving without a stall"). Written to a temporary file and moved into place when whole.
	if (!Impl->Sim) { OutError = TEXT("no simulation"); return false; }
	if (Impl->SaveTask.IsValid() && !Impl->SaveTask.IsReady()) { OutError = TEXT("the last save is still being written"); return false; }
	FString Path = SaveFile;
	if (FPaths::GetPath(Path).IsEmpty()) { Path = SaveDir() / Path; }
	if (FPaths::GetExtension(Path).IsEmpty()) { Path += TEXT(".wbsave"); }
	std::shared_ptr<const wb::World> Captured = Impl->Sim->capture();
	if (!Captured) { OutError = TEXT("the game could not be captured"); return false; }
	const uint32 Tick = Impl->Sim->tick();
	Impl->SaveTask = Async(EAsyncExecution::ThreadPool, [Captured, Path, Tick]()
	{
		const double T0 = FPlatformTime::Seconds();
		std::vector<wb::u8> Bytes;
		wb::encode_state(*Captured, Bytes);
		const FString Temp = Path + TEXT(".writing");
		if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(Bytes.data(), int32(Bytes.size())), *Temp) || !IFileManager::Get().Move(*Path, *Temp, true))
		{
			UE_LOG(LogWbSim, Warning, TEXT("LogWb: simulation: could not write %s"), *Path);
			return;
		}
		UE_LOG(LogWbSim, Display, TEXT("LogWb: simulation saved to %s off the game thread: %d bytes, tick %u, %.0f ms"), *Path, int32(Bytes.size()), Tick, (FPlatformTime::Seconds() - T0) * 1000.0);
	});
	return true;
}

TSharedRef<FWbMapData> FWbSimBridge::MakeMapData()
{
	TSharedRef<FWbMapData> Out = MakeShared<FWbMapData>();
	FWbMapData& M = *Out;
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Refresh();
	const wb::Map& Map = Snap->map->map;
	const wb::Content& Content = *Impl->Content;
	M.Year = int32(Snap->year);   // parks item: the year the town greens are dressed for
	M.W = Map.width();
	M.H = Map.height();
	M.Corner.SetNumUninitialized((M.W + 1) * (M.H + 1));
	for (int32 Y = 0; Y <= M.H; ++Y)
	{
		for (int32 X = 0; X <= M.W; ++X) { M.Corner[Y * (M.W + 1) + X] = int8(Map.corner(X, Y)); }
	}
	M.Ground.SetNumUninitialized(M.W * M.H);
	M.GroundVar.SetNumUninitialized(M.W * M.H);
	M.WaterLevel.SetNumUninitialized(M.W * M.H);
	M.Flat.SetNumUninitialized(M.W * M.H);
	M.Formation.SetNumUninitialized(M.W * M.H);
	M.FormationLevel.SetNumUninitialized(M.W * M.H);
	M.Building.SetNumZeroed(M.W * M.H);   // rail (the decades)
	M.Yard.SetNumZeroed(M.W * M.H);
	M.Station.SetNumZeroed(M.W * M.H);
	M.ForestType.SetNumZeroed(M.W * M.H);
	M.ForestDensity.SetNumZeroed(M.W * M.H);
	// perf-cpu: the hedges as drawn (WbMapData.h)
	M.RoadNear.SetNumZeroed(M.W * M.H);
	FillRoadNear(Map, M, 0, 0, M.W, M.H);
	M.Hedge.SetNumZeroed(M.W * M.H);
	M.HedgeRev.SetNumZeroed(((M.W + FWbMapData::HedgeCell - 1) / FWbMapData::HedgeCell) * ((M.H + FWbMapData::HedgeCell - 1) / FWbMapData::HedgeCell));
	FillHedges(Map, M, 0, 0, M.W, M.H);
	M.ForestAsset.Reset();
	for (size_t K = 0; K < Content.objects.size() && K < 255; ++K)
	{
		const wb::ObjectType& Type = Content.objects[K];
		M.ForestAsset.Add(FName(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str())));
	}
	for (int32 Y = 0; Y < M.H; ++Y)
	{
		for (int32 X = 0; X < M.W; ++X)
		{
			const wb::Tile& T = Map.tile(X, Y);
			const int32 I = Y * M.W + X;
			M.Ground[I] = RoadGround(T);   // roads-engine: a road tile reads as the road it is
			M.GroundVar[I] = T.ground_var;
			const bool bWater = T.ground == uint8(wb::Ground::Water) && T.water_level != wb::kNoWater;
			M.WaterLevel[I] = bWater ? int8(T.water_level) : FWbMapData::NoWater;
			const bool bBuilt = T.track != 0 || (T.flags & wb::kTileBlocked) != 0 || T.station != 0 || T.depot != 0 || T.formation != wb::kFormNone
				|| M.Ground[I] == uint8(wb::Ground::RoadCobble) || T.ground == uint8(wb::Ground::Paving) || T.ground == uint8(wb::Ground::Gravel);
			M.Flat[I] = bBuilt ? 1 : 0;
			M.Formation[I] = T.formation;
			M.FormationLevel[I] = T.formation_level;
			M.Building[I] = ((T.flags & wb::kTileBlocked) != 0 && T.track == 0 && T.station == 0 && T.depot == 0 && wb::road_class(T.road) == 0) ? 1 : 0;   // rail (the decades)
			M.Yard[I] = YardOf(T);
			M.Station[I] = T.station != 0 ? 1 : 0;
			M.ForestType[I] = T.forest_type;
			M.ForestDensity[I] = T.forest_density;
		}
	}
	{
		TMap<FIntPoint, TArray<FStreetSeg>> StreetCache;   // (the buildings' streets, per 16-tile cell: NearestStreet)
		GStreetCache = &StreetCache;
		GTurnedToStreet = 0;
		const double TS = FPlatformTime::Seconds();
		for (wb::u32 I = 0; I < Map.objects.slot_count(); ++I)
		{
			FWbMapObject Obj;
			if (Map.objects.alive_at(I) && ToMapObject(Map, I, Content, Obj, &M))
			{
				M.Objects.Add(Obj);
			}
		}
		GStreetCache = nullptr;
		UE_LOG(LogWbSim, Display, TEXT("LogWb: objects read: %d, %d buildings turned to face their diagonal street (%d cells of streets), %.0f ms"), M.Objects.Num(), GTurnedToStreet, StreetCache.Num(), (FPlatformTime::Seconds() - TS) * 1000.0);
	}
	// >>> integration (slice 2): the industries, one asset each on its levelled footprint (industry_<type id>, or the
	// type's own asset; content/industries.wbdata). The object renderer draws them like a building; a type whose
	// art is not imported yet is listed with the other missing assets.
	for (const wb::IndustryView& Industry : Snap->map->industries)
	{
		if (Industry.type >= Content.industries.size())
		{
			continue;
		}
		const wb::IndustryType& Type = Content.industries[Industry.type];
		const std::string Asset = Type.asset.empty() ? "industry_" + Type.id : Type.asset;
		FWbMapObject Obj;
		Obj.Asset = FName(UTF8_TO_TCHAR(Asset.c_str()));
		Obj.Pos = FVector2D((Industry.x + Type.fp_w * 0.5) * 8.0, (Industry.y + Type.fp_h * 0.5) * 8.0);
		Obj.Bearing = 180.0f;
		Obj.Seed = Industry.id;
		Obj.FootW = Type.fp_w;
		Obj.FootH = Type.fp_h;
		M.Objects.Add(Obj);
	}
	// <<< integration
	FillDocks(*Snap->map, M, 0, 0, M.W, M.H);   // water
	const wb::Backdrop& B = Map.backdrop;
	if (B.cell_mm > 0 && B.w > 1 && B.h > 1)
	{
		M.BackCell = B.cell_mm / 1000;
		M.BackX = B.origin_x_mm / 1000;
		M.BackY = B.origin_y_mm / 1000;
		M.BackW = B.w;
		M.BackH = B.h;
		M.BackHeight.Reserve(int32(B.height_dm.size()));
		for (wb::i16 Dm : B.height_dm) { M.BackHeight.Add(Dm * 0.1f); }
		M.BackCover.Append(B.cover.data(), int32(B.cover.size()));
	}
	M.Source = FString::Printf(TEXT("simulation core, map \"%s\""), UTF8_TO_TCHAR(Map.name.c_str()));
	M.WaterDrop = 0.0;
	M.StartSeason = PresentationSeason(Snap->season());
	return Out;
}

double FWbSimBridge::TerrainHeight(double X, double Y) const
{
	return Impl->Terrain.height(X, Y);
}

void FWbSimBridge::GetTrack(TArray<FWbTrackLine>& OutLines, TArray<FWbTrackStructure>& OutStructures)
{
	WB_SCOPE(GetTrack);
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Refresh();
	if (Impl->bHaveTrack && Snap && Snap->map && Snap->map->track_revision == Impl->TrackRev)
	{
		OutLines = Impl->TrackLines;
		OutStructures = Impl->TrackStructures;
		return;
	}
	OutLines.Reset();
	OutStructures.Reset();
	wb::present::TrackGeometry Geo;
	wb::present::build_track_geometry(Snap->map->map, &Impl->Terrain, wb::present::GeometryOptions(), Geo);
	FillTrack(Geo, OutLines, OutStructures);
	Impl->TrackLines = OutLines;
	Impl->TrackStructures = OutStructures;
	Impl->TrackRev = Snap->map->track_revision;
	Impl->bHaveTrack = true;
}

bool FWbSimBridge::HasTrackNow() const
{
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Sim ? Impl->Sim->snapshot() : nullptr;
	return Impl->bHaveTrack && Snap && Snap->map && Snap->map->track_revision == Impl->TrackRev;
}

void FWbSimBridge::SetTrack(const wb::present::TrackGeometry& Geo, uint32 TrackRevision)
{
	WB_SCOPE(SetTrack);
	FillTrack(Geo, Impl->TrackLines, Impl->TrackStructures);
	Impl->TrackRev = TrackRevision;
	Impl->bHaveTrack = true;
}

void FWbSimBridge::FillTrack(const wb::present::TrackGeometry& Geo, TArray<FWbTrackLine>& OutLines, TArray<FWbTrackStructure>& OutStructures)
{
	OutLines.Reset();
	OutStructures.Reset();
	OutLines.Reserve(int32(Geo.lines.size()));
	for (const wb::present::CentreLine& L : Geo.lines)
	{
		FWbTrackLine& Line = OutLines.AddDefaulted_GetRef();
		Line.Id = L.id;
		Line.ShapeHash = L.shape_hash;
		Line.bConnection = L.kind == wb::present::LineKind::Connection;
		Line.bClosed = L.closed;
		Line.Samples.Reserve(int32(L.samples.size()));
		for (const wb::present::RailSample& S : L.samples)
		{
			FWbTrackSample& Sample = Line.Samples.AddDefaulted_GetRef();
			Sample.Pos = V(S.pos);
			Sample.Tangent = V(S.tangent);
			Sample.Dist = float(S.dist);
			Sample.Bank = S.bank;
			Sample.Layer = S.layer;
		}
	}
	for (const wb::present::StructureRun& R : Geo.structures)
	{
		FWbTrackStructure& S = OutStructures.AddDefaulted_GetRef();
		S.Layer = R.layer;
		S.bNorthSouth = R.axis == wb::kAxisNS;
		S.X = R.x; S.Y = R.y; S.Tiles = R.tiles; S.Level = R.level;
		S.PortalA = R.portal_a_m; S.PortalB = R.portal_b_m;
	}
}

uint32 FWbSimBridge::GetTrackRevision() const
{
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Sim ? Impl->Sim->snapshot() : nullptr;
	return Snap && Snap->map ? Snap->map->track_revision + 1u : 0u;
}

bool FWbSimBridge::ConsumeMapChange(bool& bOutLand, bool& bOutTrack)
{
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Refresh();
	const uint32 Land = Snap->map->land_revision, Track = Snap->map->track_revision;
	bOutLand = Impl->bSeenAny && Land != Impl->SeenLand;
	bOutTrack = Impl->bSeenAny && Track != Impl->SeenTrack;
	Impl->SeenLand = Land;
	Impl->SeenTrack = Track;
	Impl->bSeenAny = true;
	// rail (chunks): which chunks differ from the map of the previous call (a pointer test a chunk).
	ChangedChunks.Reset();
	if (Snap->map != Impl->SeenMap)
	{
		const wb::Map& Now = Snap->map->map;
		if (Impl->SeenMap && Impl->SeenMap->map.width() == Now.width() && Impl->SeenMap->map.height() == Now.height())
		{
			const wb::Map& Old = Impl->SeenMap->map;
			for (int32 CY = 0; CY < Now.chunks_y(); ++CY)
			{
				for (int32 CX = 0; CX < Now.chunks_x(); ++CX)
				{
					if (!Now.chunk_unchanged(Old, CX, CY))
					{
						ChangedChunks.Add(FIntRect(CX * wb::kMapChunk, CY * wb::kMapChunk,
							FMath::Min((CX + 1) * wb::kMapChunk, Now.width()), FMath::Min((CY + 1) * wb::kMapChunk, Now.height())));
					}
				}
			}
		}
		Impl->PrevSeenMap = Impl->SeenMap ? Impl->SeenMap : Snap->map;
		Impl->SeenMap = Snap->map;
	}
	else
	{
		Impl->PrevSeenMap = Impl->SeenMap;
	}
	return bOutLand || bOutTrack;
}

void FWbSimBridge::CopyLand(FWbMapData& M, const FIntRect& Tiles) const
{
	// rail (chunks): as MakeMapData, for one rectangle.
	if (!Impl->SeenMap) { return; }
	const wb::Map& Map = Impl->SeenMap->map;
	if (M.W != Map.width() || M.H != Map.height()) { return; }
	const int32 X0 = FMath::Max(Tiles.Min.X, 0), Y0 = FMath::Max(Tiles.Min.Y, 0), X1 = FMath::Min(Tiles.Max.X, M.W), Y1 = FMath::Min(Tiles.Max.Y, M.H);
	for (int32 Y = Y0; Y <= Y1; ++Y)
	{
		for (int32 X = X0; X <= X1; ++X) { M.Corner[Y * (M.W + 1) + X] = int8(Map.corner(X, Y)); }
	}
	const bool bForm = M.Formation.Num() == M.W * M.H && M.FormationLevel.Num() == M.W * M.H;
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			const wb::Tile& T = Map.tile(X, Y);
			const int32 I = Y * M.W + X;
			M.Ground[I] = RoadGround(T);   // roads-engine: a road tile reads as the road it is
			M.GroundVar[I] = T.ground_var;
			const bool bWater = T.ground == uint8(wb::Ground::Water) && T.water_level != wb::kNoWater;
			M.WaterLevel[I] = bWater ? int8(T.water_level) : FWbMapData::NoWater;
			const bool bBuilt = T.track != 0 || (T.flags & wb::kTileBlocked) != 0 || T.station != 0 || T.depot != 0 || T.formation != wb::kFormNone
				|| M.Ground[I] == uint8(wb::Ground::RoadCobble) || T.ground == uint8(wb::Ground::Paving) || T.ground == uint8(wb::Ground::Gravel);
			M.Flat[I] = bBuilt ? 1 : 0;
			if (M.Building.Num() == M.W * M.H)
			{
				M.Building[I] = ((T.flags & wb::kTileBlocked) != 0 && T.track == 0 && T.station == 0 && T.depot == 0 && wb::road_class(T.road) == 0) ? 1 : 0;
			}
			if (M.Yard.Num() == M.W * M.H) { M.Yard[I] = YardOf(T); }
			if (M.Station.Num() == M.W * M.H) { M.Station[I] = T.station != 0 ? 1 : 0; }
			if (M.ForestType.Num() == M.W * M.H) { M.ForestType[I] = T.forest_type; M.ForestDensity[I] = T.forest_density; }
			if (bForm)
			{
				M.Formation[I] = T.formation;
				M.FormationLevel[I] = T.formation_level;
			}
		}
	}
	// perf-cpu: a hedge shows by what stands on both sides of it: the tiles round the rectangle too.
	FillRoadNear(Map, M, X0 - 3, Y0 - 3, X1 + 3, Y1 + 3);   // roads-engine
	FillDocks(*Impl->SeenMap, M, X0, Y0, X1, Y1);   // water
	if (M.Hedge.Num() == M.W * M.H) { FillHedges(Map, M, X0 - 1, Y0 - 1, X1 + 1, Y1 + 1); }
}

void FWbSimBridge::DiffObjects(TArray<FWbMapObject>& OutAdded, TArray<FWbMapObject>& OutRemoved) const
{
	// rail (chunks): ids are stable and slots are taken lowest first, so a slot whose id changed was emptied and
	// filled again; an object changed in place (the same id) is drawn anew too.
	OutAdded.Reset();
	OutRemoved.Reset();
	if (!Impl->SeenMap || !Impl->PrevSeenMap || Impl->SeenMap == Impl->PrevSeenMap || !Impl->Content) { return; }
	const wb::Map& A = Impl->PrevSeenMap->map;
	const wb::Map& B = Impl->SeenMap->map;
	const wb::Content& Content = *Impl->Content;
	const wb::u32 N = FMath::Max(A.objects.slot_count(), B.objects.slot_count());
	// big maps and memory: the pool is copy-on-write in chunks of slots; a chunk both maps share is skipped whole (a 32 km
	// map has 560,000 objects, and this ran over all of them at every change of the map).
	constexpr wb::u32 Shift = wb::CowPool<wb::MapObject>::kChunkShift;
	for (wb::u32 I = 0; I < N; ++I)
	{
		if ((I & ((1u << Shift) - 1u)) == 0 && B.objects.chunk_unchanged(A.objects, I >> Shift)) { I += (1u << Shift) - 1u; continue; }
		const bool bA = A.objects.alive_at(I), bB = B.objects.alive_at(I);
		if (!bA && !bB) { continue; }
		bool bSame = bA && bB && A.objects.id_at(I) == B.objects.id_at(I);
		if (bSame)
		{
			const wb::MapObject& X = A.objects.at(I);
			const wb::MapObject& Y = B.objects.at(I);
			bSame = X.type == Y.type && X.x_mm == Y.x_mm && X.y_mm == Y.y_mm && X.rot == Y.rot && X.fine == Y.fine && X.variant == Y.variant;
		}
		if (bSame) { continue; }
		FWbMapObject Obj;
		if (bA && ToMapObject(A, I, Content, Obj)) { OutRemoved.Add(Obj); }
		if (bB && ToMapObject(B, I, Content, Obj)) { OutAdded.Add(Obj); }
	}
}

bool FWbSimBridge::LandMatches(const FWbMapData& Drawn)
{
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Refresh();
	const wb::Map& Map = Snap->map->map;
	if (Drawn.W != Map.width() || Drawn.H != Map.height()) { return false; }
	for (int32 Y = 0; Y <= Drawn.H; ++Y)
	{
		for (int32 X = 0; X <= Drawn.W; ++X) { if (Drawn.Corner[Y * (Drawn.W + 1) + X] != int8(Map.corner(X, Y))) { return false; } }
	}
	for (int32 Y = 0; Y < Drawn.H; ++Y)
	{
		for (int32 X = 0; X < Drawn.W; ++X)
		{
			const wb::Tile& T = Map.tile(X, Y);
			const int32 I = Y * Drawn.W + X;
			const bool bWater = T.ground == uint8(wb::Ground::Water) && T.water_level != wb::kNoWater;
			if (Drawn.Ground[I] != T.ground || Drawn.GroundVar[I] != T.ground_var || Drawn.WaterLevel[I] != (bWater ? int8(T.water_level) : FWbMapData::NoWater)) { return false; }
		}
	}
	return true;
}

void FWbSimBridge::Start()
{
	if (!Impl->Sim || Impl->Thread.IsRunning())
	{
		return;
	}
	Impl->TickAtStart = Impl->Sim->tick();
	SimSeconds = 0.0;
	wb::Sim* Sim = Impl->Sim.Get();
	FImpl* I = Impl.Get();
	{ FScopeLock Lock(&I->RingLock); I->Ring.Reset(); }
	I->Remember(Sim->snapshot());
	// (the simulation thread: its own column in the profile; each tick's snapshot is kept for the frames that draw it)
	Impl->Thread.Start(double(wb::kTicksPerSecond), [Sim, I](uint64) { WB_SCOPE(SimTick); Sim->step(1); I->Remember(Sim->snapshot()); });
}

void FWbSimBridge::Stop()
{
	Impl->Thread.Shutdown();
}

void FWbSimBridge::AttachRail(FWbRailSim& Rail)
{
	if (Impl->Sim)
	{
		Rail.Attach(Impl->Sim.Get(), Impl->Content);
	}
}

void FWbSimBridge::AttachUi(FWbUiSimHost& Host)
{
	if (Impl->Sim)
	{
		Host.Attach(Impl->Sim.Get());
	}
}

double FWbSimBridge::AlphaForTick(uint32 SnapshotTick) const
{
	// The snapshot is the world after tick T, and a train can be placed anywhere between T - 1
	// (alpha 0) and T (alpha 1). The frame shows the moment one tick behind the game clock.
	const double ClockTicks = SimSeconds * double(wb::kTicksPerSecond);
	return FMath::Clamp(ClockTicks - (double(SnapshotTick) - double(Impl->TickAtStart)), 0.0, 1.0);
}

std::shared_ptr<const wb::Snapshot> FWbSimBridge::SnapshotForDrawing(double& OutAlpha) const
{
	OutAlpha = 1.0;
	if (!Impl->Thread.IsRunning()) { return nullptr; }
	const double Delay = DisplayDelayTicks;
	const double Moment = double(Impl->TickAtStart) + SimSeconds * double(wb::kTicksPerSecond) - Delay;   // absolute ticks
	const int64 Want = int64(FMath::FloorToDouble(Moment)) + 1;   // the snapshot whose window [tick - 1, tick] holds the moment
	FScopeLock Lock(&Impl->RingLock);
	const TArray<std::shared_ptr<const wb::Snapshot>>& R = Impl->Ring;
	if (R.Num() == 0) { return nullptr; }
	for (int32 i = R.Num() - 1; i >= 0; --i)
	{
		if (int64(R[i]->tick) == Want) { OutAlpha = FMath::Clamp(Moment - double(Want - 1), 0.0, 1.0); return R[i]; }
	}
	// Not kept: the simulation is behind the moment (the newest, at its end), or the moment is older than the ring.
	if (int64(R.Last()->tick) < Want) { OutAlpha = 1.0; return R.Last(); }
	OutAlpha = 0.0;
	return R[0];
}

void FWbSimBridge::Advance(double DeltaSeconds, bool bLockstep)
{
	if (bHold)
	{
		return;
	}
	SimSeconds += DeltaSeconds * Speed;
	Impl->Thread.AdvanceTo(SimSeconds, bLockstep);
}

bool FWbSimBridge::Terraform(int32 CornerX, int32 CornerY, int32 Delta)
{
	if (!Impl->Sim)
	{
		return false;
	}
	const wb::Command Command = wb::cmd::terraform(CornerX, CornerY, Delta);
	if (!Impl->Sim->validate(Command).ok())
	{
		return false;
	}
	Impl->Sim->submit(Command);
	return true;
}

void FWbSimBridge::GetTrains(TArray<FWbTrainPose>& Out)
{
	Out.Reset();
	if (!Impl->Sim)
	{
		return;
	}
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Refresh();
	const double Alpha = AlphaForTick(Snap->tick);
	LastAlpha = Alpha;
	const wb::Map& Map = Snap->map->map;
	const wb::Content& Content = *Impl->Content;
	wb::present::TrainPose Pose;
	Out.Reserve(int32(Snap->trains.size()));
	for (const wb::present::TrainView& View : Snap->trains)
	{
		// rail (building): a train that waits in its depot has no place on the map (docs/core/api.md, 14.5: do not pose it)
		if (wb::TrainState(View.state) == wb::TrainState::InDepot || View.path.empty()) { continue; }
		wb::present::pose_train(Map, Content, View, Alpha, Pose);
		FWbTrainPose& T = Out.AddDefaulted_GetRef();
		T.Id = View.id;
		T.State = View.state;
		T.RolledM = Pose.rolled_m;
		T.SpeedMS = Pose.speed_m_s;
		T.Vehicles.Reserve(int32(Pose.vehicles.size()));
		for (const wb::present::VehiclePose& VP : Pose.vehicles)
		{
			FWbVehiclePose& Vehicle = T.Vehicles.AddDefaulted_GetRef();
			Vehicle.Type = VP.type;
			Vehicle.bVisible = VP.visible;
			Vehicle.Body = ToPose(VP.body);
			if (VP.type < Content.vehicles.size())
			{
				const wb::VehicleType& Type = Content.vehicles[VP.type];
				Vehicle.Asset = FName(UTF8_TO_TCHAR(Type.asset.empty() ? Type.id.c_str() : Type.asset.c_str()));
				for (const wb::BogieDef& B : Type.bogies) { Vehicle.BogieRadius.Add(B.wheel_radius_mm * 0.001f); }
				for (const wb::AxleDef& A : Type.axles) { Vehicle.AxleRadius.Add(A.wheel_radius_mm * 0.001f); }
			}
			for (const wb::present::Xform& X : VP.bogies) { Vehicle.Bogies.Add(ToPose(X)); }
			for (const wb::present::Xform& X : VP.axles) { Vehicle.Axles.Add(ToPose(X)); }
		}
	}
}

void FWbSimBridge::DrainEvents(TArray<FWbSimEvent>& Out)
{
	if (!Impl->Sim)
	{
		return;
	}
	std::vector<wb::Event> Events;
	Impl->Sim->drain_events(Events);
	for (const wb::Event& E : Events)
	{
		FWbSimEvent& O = Out.AddDefaulted_GetRef();
		O.Tick = E.tick;
		O.Type = uint8(E.type);
		O.A = E.a;
		O.B = E.b;
	}
}

float FWbSimBridge::GetCalendarSeason() const
{
	if (!Impl->Sim)
	{
		return 0.0f;
	}
	return PresentationSeason(Impl->Sim->snapshot()->season());
}

uint32 FWbSimBridge::GetTick() const
{
	return Impl->Sim ? Impl->Sim->tick() : 0;
}

double FWbSimBridge::GetAverageTickMs() const
{
	return Impl->Thread.GetAverageTickMs();
}

double FWbSimBridge::GetWorstTickMs() const
{
	return Impl->Thread.GetWorstTickMs();
}

uint64 FWbSimBridge::GetStateHash() const
{
	return Impl->Sim ? Impl->Sim->state_hash() : 0;
}

// ------------------------------------------------------------------------------------------------ feedback (F8)

FString FWbSimBridge::DescribeAt(double X, double Y) const
{
	if (!Impl->Sim || !Impl->Content) { return TEXT("{}"); }
	const std::shared_ptr<const wb::Snapshot> Snap = Impl->Sim->snapshot();
	if (!Snap || !Snap->map) { return TEXT("{}"); }
	const wb::MapSnapshot& MS = *Snap->map;
	const wb::Map& M = MS.map;
	const wb::Content& C = *Impl->Content;
	const int32 Tx = FMath::FloorToInt32(X / 8.0), Ty = FMath::FloorToInt32(Y / 8.0);
	auto Q = [](const FString& S) { return TEXT("\"") + S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")) + TEXT("\""); };
	FString J = FString::Printf(TEXT("{\"tile\":[%d,%d]"), Tx, Ty);
	if (!M.has_tile(Tx, Ty)) { return J + TEXT(",\"outside\":true}"); }
	const wb::Tile& T = M.tile(Tx, Ty);
	static const TCHAR* Grounds[] = { TEXT("grass"), TEXT("meadow"), TEXT("pasture"), TEXT("field_cereal"), TEXT("field_rapeseed"), TEXT("field_roots"),
		TEXT("field_ploughed"), TEXT("forest_floor"), TEXT("rock"), TEXT("sand"), TEXT("water"), TEXT("road_cobble"), TEXT("lane_dirt"), TEXT("paving"),
		TEXT("gravel"), TEXT("garden"), TEXT("heath"), TEXT("marsh"), TEXT("salt_marsh"), TEXT("shingle"), TEXT("scrub"), TEXT("orchard"), TEXT("allotment"),
		TEXT("park"), TEXT("field_maize"), TEXT("field_flax"), TEXT("field_bulbs"), TEXT("field_potato") };
	J += FString::Printf(TEXT(",\"ground\":%s,\"ground_var\":%d,\"height_m\":%.1f"), *Q(T.ground < UE_ARRAY_COUNT(Grounds) ? FString(Grounds[T.ground]) : FString::FromInt(T.ground)), int32(T.ground_var), TerrainHeight(X, Y));
	if (T.ground == 10) { J += FString::Printf(TEXT(",\"water_level\":%d"), int32(T.water_level)); }
	if (T.yard) { J += FString::Printf(TEXT(",\"yard\":%d"), int32(T.yard)); }
	if (T.formation) { J += FString::Printf(TEXT(",\"formation\":%d,\"formation_level\":%d"), int32(T.formation), int32(T.formation_level)); }
	if (T.flags) { J += FString::Printf(TEXT(",\"flags\":%d"), int32(T.flags)); }
	if (T.road)
	{
		static const TCHAR* Classes[] = { TEXT("none"), TEXT("lane"), TEXT("street"), TEXT("main"), TEXT("arterial"), TEXT("5"), TEXT("6"), TEXT("7") };
		static const TCHAR* Surfaces[] = { TEXT("earth"), TEXT("gravel"), TEXT("setts"), TEXT("tarmac"), TEXT("tarmac_marked"), TEXT("5"), TEXT("6"), TEXT("7") };
		const int32 E = wb::road_edges(T.road);
		FString Arms;
		if (E & 1) { Arms += TEXT("S"); } if (E & 2) { Arms += TEXT("E"); } if (E & 4) { Arms += TEXT("N"); } if (E & 8) { Arms += TEXT("W"); }
		J += FString::Printf(TEXT(",\"road\":{\"class\":\"%s\",\"surface\":\"%s\",\"arms\":\"%s\",\"raw\":%d}"), Classes[wb::road_class(T.road)], Surfaces[wb::road_surface(T.road)], *Arms, int32(T.road));
	}
	if (T.track || T.bridge || T.tunnel || T.guide)
	{
		static const TCHAR* Pieces[] = { TEXT("NS"), TEXT("EW"), TEXT("NE"), TEXT("SE"), TEXT("SW"), TEXT("NW") };
		FString P;
		for (int32 i = 0; i < 6; ++i) { if (T.track & (1u << i)) { P += (P.IsEmpty() ? TEXT("") : TEXT(",")) + FString(Pieces[i]); } }
		J += FString::Printf(TEXT(",\"track\":{\"pieces\":\"%s\",\"rail\":%d,\"signals\":%d,\"bridge_axis\":%d,\"bridge_level\":%d,\"tunnel_axis\":%d,\"guide\":%d,\"owner\":%d}"),
			*P, int32(T.rail), int32(T.signals), int32(T.bridge), int32(T.bridge_level), int32(T.tunnel), int32(T.guide), int32(T.owner));
	}
	if (T.station)
	{
		const wb::u32 Index = M.tile_index(Tx, Ty);
		FString Name;
		for (const wb::StationView& S : MS.stations) { if (std::binary_search(S.tiles.begin(), S.tiles.end(), Index)) { Name = UTF8_TO_TCHAR(S.name.c_str()); break; } }
		J += FString::Printf(TEXT(",\"station\":{\"slot\":%d,\"name\":%s,\"platform_flags\":%d}"), int32(T.station) - 1, *Q(Name), int32(T.flags & 6));
	}
	if (T.depot) { J += FString::Printf(TEXT(",\"depot\":%d"), int32(T.depot) - 1); }
	if (T.forest_type) { const int32 Ft = int32(T.forest_type) - 1; J += FString::Printf(TEXT(",\"forest\":{\"type\":%s,\"density\":%d}"), *Q(Ft < int32(C.objects.size()) ? FString(UTF8_TO_TCHAR(C.objects[Ft].id.c_str())) : FString::FromInt(Ft)), int32(T.forest_density)); }
	// Objects: the ones whose footprint covers the point, then the nearest free-standing ones within 6 m.
	struct FHit { double D; int32 Index; };
	TArray<FHit> Hits;
	const double Xmm = X * 1000.0, Ymm = Y * 1000.0;
	for (wb::u32 i = 0; i < M.objects.slot_count(); ++i)
	{
		if (!M.objects.alive_at(i)) { continue; }
		const wb::MapObject& O = M.objects.at(i);
		if (O.type >= C.objects.size()) { continue; }
		const double Dx = Xmm - double(O.x_mm), Dy = Ymm - double(O.y_mm);
		if (FMath::Abs(Dx) > 64000.0 || FMath::Abs(Dy) > 64000.0) { continue; }
		const wb::ObjectType& Ty0 = C.objects[O.type];
		if (Ty0.fp_w > 0 && Ty0.fp_h > 0)
		{
			const bool bTurn = (O.rot & 1) != 0;
			const double Hw = (bTurn ? Ty0.fp_h : Ty0.fp_w) * 4000.0, Hh = (bTurn ? Ty0.fp_w : Ty0.fp_h) * 4000.0;
			if (FMath::Abs(Dx) <= Hw && FMath::Abs(Dy) <= Hh) { Hits.Add({ 0.0, int32(i) }); }
		}
		else
		{
			const double D = FMath::Sqrt(Dx * Dx + Dy * Dy);
			if (D <= 6000.0) { Hits.Add({ D, int32(i) }); }
		}
	}
	Hits.Sort([](const FHit& A, const FHit& B) { return A.D < B.D; });
	J += TEXT(",\"objects\":[");
	for (int32 h = 0; h < FMath::Min(Hits.Num(), 6); ++h)
	{
		const wb::MapObject& O = M.objects.at(wb::u32(Hits[h].Index));
		const wb::ObjectType& Ty0 = C.objects[O.type];
		static const TCHAR* Cats[] = { TEXT("building"), TEXT("nature"), TEXT("prop"), TEXT("life"), TEXT("structure") };
		J += FString::Printf(TEXT("%s{\"id\":%u,\"type\":%s,\"asset\":%s,\"category\":\"%s\",\"rot\":%d,\"at_m\":[%.1f,%.1f],\"dist_m\":%.1f,\"variant\":%u}"),
			h ? TEXT(",") : TEXT(""), M.objects.id_at(wb::u32(Hits[h].Index)), *Q(UTF8_TO_TCHAR(Ty0.id.c_str())), *Q(UTF8_TO_TCHAR(Ty0.asset.c_str())),
			int32(Ty0.category) < 5 ? Cats[int32(Ty0.category)] : TEXT("?"), int32(O.rot), O.x_mm / 1000.0, O.y_mm / 1000.0, Hits[h].D / 1000.0, O.variant);
	}
	return J + TEXT("]}");
}
