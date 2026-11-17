#include "WbRoadSurface.h"

#include "WbAssets.h"
#include "WbCommon.h"
#include "WbMeshBuild.h"
#include "WbRailAssets.h"
#include "WbRoads.h"
#include "WbTune.h"
#include "WbViewArea.h"
#include "WbWeather.h"
#include "WbSky.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture.h"
#include "UObject/Package.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Tasks/Task.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "wb/map.h"
#include "wb/api.h"   // the map snapshot the chunks are made from
#include "wb/plan.h"
#include "wb/track.h"
#include "wb/present/vec.h"   // kRailTopM: a level crossing's road comes up to the rail tops
#include "WbRailSim.h"   // the core's road geometry, through its module (WB_HAVE_ROAD_GEOM)
#if __has_include("wb/road.h")
#include "wb/road.h"   // the motorway's cross-section (constants)
#endif
#ifdef WB_HAVE_ROAD_GEOM
#define WB_ROAD_GEOM 1
#else
#define WB_ROAD_GEOM 0
#endif

using namespace WbRoad;

namespace
{
	FVector2D LeftOf(const FVector2D& D) { return FVector2D(-D.Y, D.X); }

	/** The cross-section of a road: carriageway half width; in towns a kerb and a footway, else a hard strip on main roads. */
	struct FProfile
	{
		double Half = 3.0, Kerb = 0.0, KerbH = 0.0, Foot = 0.0, Hard = 0.0;
		bool bLevelFoot = false;   // a shared street: paving level with the carriageway, no kerb
	};

	FWbRoadTile TileOf(uint8 Cls, uint8 Surface)
	{
		FWbRoadTile T;
		T.Class = Cls;
		T.Surface = Surface;
		T.Edges = 1 | 4;
		return T;
	}

	FProfile ProfileOf(uint8 Cls, uint8 Surface, int32 Year, bool bTown)
	{
		static const FName Lane(TEXT("lane")), Cobble(TEXT("cobble")), Shared(TEXT("shared")), Main(TEXT("main"));
		const FWbRoadTile T = TileOf(Cls, Surface);
		const FName Family = FWbRoadKit::SurfaceName(T, Year, true);
		FProfile P;
		// The carriageway is two lanes wide: the lanes the traffic keeps (FWbRoadNet::LaneOffset) are centred in their halves.
#ifdef WB_HAVE_ROAD_GEOM
		// The core's lanes (the traffic drives them): the carriageway is two lane offsets either side (api.md 24.3).
		P.Half = FMath::Max(2.0 * FWbRailSim::RoadLaneOffsetM(Surface, Cls, Year), 1.2);
#else
		P.Half = FMath::Max(2.0 * FWbRoadNet::LaneOffset(T), 1.2);
#endif
		if (Family == Lane) { return P; }
		if (Family == Shared) { P.bLevelFoot = true; P.Foot = FMath::Max(4.0 - P.Half, 0.8); P.KerbH = 0.02; return P; }
		if (bTown)
		{
			P.Kerb = Family == Cobble ? 0.28 : 0.16;
			P.KerbH = Family == Cobble ? 0.14 : 0.12;
			P.Foot = FMath::Clamp(4.0 - P.Half - P.Kerb, 0.9, 2.6);
		}
		else if (Family == Main || Cls >= 3) { P.Hard = 0.35; }
		return P;
	}

	/** The line at a distance along it (between its samples). */
	FWbRoadSurface::FSample SampleAt(const TArray<FWbRoadSurface::FSample>& S, double Dist)
	{
		int32 I = 1;
		while (I < S.Num() - 1 && S[I].Dist < Dist) { ++I; }
		const FWbRoadSurface::FSample& A = S[I - 1];
		const FWbRoadSurface::FSample& B = S[I];
		const double F = FMath::Clamp((Dist - A.Dist) / FMath::Max(B.Dist - A.Dist, 1e-6), 0.0, 1.0);
		FWbRoadSurface::FSample R;
		R.P = FMath::Lerp(A.P, B.P, F);
		R.D = (A.D * (1.0 - F) + B.D * F).GetSafeNormal();
		R.Dist = Dist;
		R.Grow = FMath::Lerp(A.Grow, B.Grow, float(F));
		return R;
	}

	/** The markings of a road by its family and the year: centre dashes (dash, gap; 0 none), edge lines. */
	struct FMarks { double Dash = 0.0, Gap = 0.0, Width = 0.1; bool bEdges = false, bStopLines = false; };
	FMarks MarksOf(uint8 Cls, uint8 Surface, int32 Year, bool bTown)
	{
		static const FName Tarred(TEXT("tarred")), Tarmac(TEXT("tarmac")), Main(TEXT("main")), Cycle(TEXT("cycle"));
		const FName Family = FWbRoadKit::SurfaceName(TileOf(Cls, Surface), Year, true);
		FMarks M;
		if (Family != Tarred && Family != Tarmac && Family != Main && Family != Cycle) { return M; }
		if (Year < 1930) { return M; }
		const bool bMain = Family == Main || Cls >= 3;
		if (Year < 1960) { M.Dash = bMain ? 3.0 : 1.5; M.Gap = bMain ? 6.0 : 3.0; M.bStopLines = bMain; return M; }
		M.Dash = bMain && !bTown ? 4.0 : 2.0;
		M.Gap = bMain && !bTown ? 8.0 : 4.0;
		M.bEdges = bMain && !bTown;
		M.bStopLines = true;
		M.Width = bMain ? 0.12 : 0.1;
		return M;
	}

	/** Puts a triangle so it faces along Normal (Unreal's front face: the cross of b - a and c - a along the normal). */
	void Tri(TArray<uint32>& I, const TArray<FWbMeshVertex>& V, uint32 A, uint32 B, uint32 C)
	{
		const FVector3f N = FVector3f::CrossProduct(V[B].Position - V[A].Position, V[C].Position - V[A].Position);
		const FVector3f Want = V[A].Normal + V[B].Normal + V[C].Normal;
		if (FVector3f::DotProduct(N, Want) >= 0.0f) { I.Append({ A, B, C }); } else { I.Append({ A, C, B }); }
	}
}

UMaterialInterface* FWbRoadSurface::KitMaterial(uint8 Cls, uint8 Surface, int32 Year, EPart Part)
{
	// The kit's straight of the era's surface family holds the materials; a part it lacks comes from a kit piece that has it.
	static TMap<uint32, TWeakObjectPtr<UMaterialInterface>> Cache;
	if (Part == EPart::Sign || Part == EPart::Steel)
	{
		// roads_materials.py: the era's sign sheet (Surface is the sheet's index), the gantries' steel.
		static const int32 Sheets[5] = { 1905, 1935, 1965, 1995, 2035 };
		const uint32 SKey = 0x51600000u | (uint32(Part) << 8) | uint32(Surface);
		if (const TWeakObjectPtr<UMaterialInterface>* Found = Cache.Find(SKey); Found && Found->IsValid()) { return Found->Get(); }
		const FString Path = Part == EPart::Steel ? FString(TEXT("/Game/Generated/Materials/Roads/M_WbRoadSteel.M_WbRoadSteel"))
			: FString::Printf(TEXT("/Game/Generated/Materials/Roads/MI_RoadSigns_%d.MI_RoadSigns_%d"), Sheets[FMath::Clamp(int32(Surface), 0, 4)], Sheets[FMath::Clamp(int32(Surface), 0, 4)]);
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Cache.Add(SKey, M);
		return M;
	}
	const FName Family = FWbRoadKit::SurfaceName(TileOf(Cls, Surface), Year, true);
	const uint32 Key = HashCombineFast(GetTypeHash(Family), uint32(Part));
	if (const TWeakObjectPtr<UMaterialInterface>* Found = Cache.Find(Key); Found && Found->IsValid()) { return Found->Get(); }
	const auto Find = [Part](FName MeshId) -> UMaterialInterface*
	{
		UStaticMesh* Mesh = WbRail::FindMesh(MeshId);
		if (!Mesh) { return nullptr; }
		for (const FStaticMaterial& M : Mesh->GetStaticMaterials())
		{
			const FString S = M.ImportedMaterialSlotName.IsNone() ? M.MaterialSlotName.ToString() : M.ImportedMaterialSlotName.ToString();
			const bool bKerb = S.Contains(TEXT("kerb")), bFoot = S.Contains(TEXT("footway")) || S.Contains(TEXT("paving_pale")), bPaint = S.Contains(TEXT("paint")) && !S.Contains(TEXT("yellow"));
			const bool bHard = S.Contains(TEXT("hardstrip")), bVerge = S.Contains(TEXT("verge"));
			const bool bCarriage = !bKerb && !bFoot && !S.Contains(TEXT("paint")) && !bHard && !bVerge && !S.Contains(TEXT("gully")) && !S.Contains(TEXT("foliage"));
			const bool bMatch = Part == EPart::Kerb ? bKerb : Part == EPart::Foot ? bFoot : Part == EPart::Paint ? bPaint : Part == EPart::Hard ? bHard : Part == EPart::Verge ? bVerge : bCarriage;
			if (bMatch && M.MaterialInterface) { return M.MaterialInterface; }
		}
		return nullptr;
	};
	UMaterialInterface* Mat = Find(FName(*FString::Printf(TEXT("road_%s_straight"), *Family.ToString())));
	if (!Mat)
	{
		static const FName Fallback[] = { FName(TEXT("road_tarmac_straight")), FName(TEXT("road_main_straight")), FName(TEXT("road_cobble_straight")), FName(TEXT("road_lane_straight")) };
		for (const FName& F : Fallback) { if ((Mat = Find(F)) != nullptr) { break; } }
	}
	Cache.Add(Key, Mat);
	return Mat;
}

// ---- The road ghost's line --------------------------------------------------------------------------------------------

bool FWbRoadSurface::PlanCentreLine(const wb::Plan& Plan, TFunctionRef<double(double X, double Y)> GroundAt, TArray<FVector>& Out, double CapM)
{
	Out.Reset();
	// The road tiles in route order (each once), and the decks' levels.
	TArray<FIntPoint> Tiles;
	TMap<FIntPoint, double> Deck;
	for (const wb::PlanItem& It : Plan.items)
	{
		if (It.what != wb::PlanWhat::Road) { continue; }
		const FIntPoint T(It.x, It.y);
		if (It.layer == wb::kLayerBridge) { Deck.Add(T, double(It.level)); }
		if (Tiles.Num() == 0 || Tiles.Last() != T) { Tiles.Add(T); }
	}
	if (Tiles.Num() < 2) { return false; }
	const auto Centre = [](const FIntPoint& T) { return FVector2D(T.X * 8.0 + 4.0, T.Y * 8.0 + 4.0); };
	// The nodes: the first tile's middle, the middle of each edge between two tiles in turn, the last tile's middle.
	TArray<FVector2D> P;
	P.Add(Centre(Tiles[0]));
	for (int32 I = 0; I + 1 < Tiles.Num(); ++I) { P.Add((Centre(Tiles[I]) + Centre(Tiles[I + 1])) * 0.5); }
	P.Add(Centre(Tiles.Last()));
	// Straight runs: drop the nodes where the way does not turn.
	TArray<FVector2D> R;
	R.Add(P[0]);
	for (int32 I = 1; I + 1 < P.Num(); ++I)
	{
		const FVector2D A = (P[I] - R.Last()).GetSafeNormal(), B = (P[I + 1] - P[I]).GetSafeNormal();
		if (FVector2D::DotProduct(A, B) < 0.999) { R.Add(P[I]); }
	}
	R.Add(P.Last());
	// The kinks rounded: an arc tangent to both runs, its tangent half the shorter run, at most CapM.
	TArray<FVector2D> L;
	L.Add(R[0]);
	for (int32 I = 1; I + 1 < R.Num(); ++I)
	{
		const FVector2D In = R[I] - R[I - 1], OutV = R[I + 1] - R[I];
		const double LIn = In.Size(), LOut = OutV.Size();
		const FVector2D A = In / FMath::Max(LIn, 1e-6), B = OutV / FMath::Max(LOut, 1e-6);
		const double Theta = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(A, B), -1.0, 1.0));
		const double T = FMath::Min(CapM, 0.5 * FMath::Min(LIn, LOut));
		if (Theta < 0.01 || T < 0.2) { L.Add(R[I]); continue; }
		const double Rad = T / FMath::Tan(Theta * 0.5);
		const FVector2D T0 = R[I] - A * T, T1 = R[I] + B * T;
		const double Turn = (A.X * B.Y - A.Y * B.X) >= 0.0 ? 1.0 : -1.0;
		const FVector2D C = T0 + FVector2D(-A.Y, A.X) * (Rad * Turn);
		const FVector2D V0 = T0 - C;
		const int32 N = FMath::Clamp(FMath::CeilToInt32(Theta * Rad / 0.5), 2, 64);
		for (int32 K = 0; K <= N; ++K) { L.Add(C + V0.GetRotated(FMath::RadiansToDegrees(Turn * Theta * double(K) / N))); }
		(void)T1;
	}
	L.Add(R.Last());
	// Every metre or so, on the land (or the deck).
	for (int32 I = 0; I < L.Num(); ++I)
	{
		const FVector2D From = L[I];
		const FVector2D To = I + 1 < L.Num() ? L[I + 1] : L[I];
		const int32 N = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / 1.0));
		for (int32 K = 0; K < (I + 1 < L.Num() ? N : 1); ++K)
		{
			const FVector2D Q = FMath::Lerp(From, To, double(K) / N);
			const double* Dz = Deck.Find(FIntPoint(FMath::FloorToInt32(Q.X / 8.0), FMath::FloorToInt32(Q.Y / 8.0)));
			Out.Add(FVector(Q.X, Q.Y, Dz ? *Dz : GroundAt(Q.X, Q.Y)));
		}
	}
	return Out.Num() >= 2;
}

// ---- Input from the simulation's road geometry --------------------------------------------------------------------

bool FWbRoadSurface::FromCore(const wb::Map& Map, int32 X0, int32 Y0, int32 X1, int32 Y1, TFunctionRef<bool(int32 X, int32 Y)> InTown, FInput& Out)
{
#if WB_ROAD_GEOM
	wb::present::RoadGeometry G;
	FWbRailSim::BuildRoadGeometry(Map, X0, Y0, X1, Y1, G, 2.0);   // 2 m on straights (arcs are sampled finer by the core)
	// The ends of the runs, to give each junction arm the heading its road comes in at.
	struct FEnd { FVector2D P, Out; uint8 Cls, Surface; };
	TArray<FEnd> Ends;
	for (const wb::present::RoadLine& L : G.lines)
	{
		if (L.samples.size() < 2) { continue; }
		const bool bMove = L.kind == wb::present::RoadLineKind::Movement;
		if (bMove) { continue; }   // the junction's pad covers the movements through it
		FLine Line;
		Line.Cls = L.cls;
		Line.Surface = L.surface;
		Line.bDeck = L.deck;
		Line.S.Reserve(int32(L.samples.size()));
		// plan (2026-11-16): a line is a town street when a building
		// stands near any part of it, not only near its first tile (a street that starts in the fields had no footway at all,
		// however many houses lined it further on). Which stretches get a footway: FInput::Town, per tile.
		Line.bTown = false;
		int32 LastTX = MIN_int32, LastTY = MIN_int32;
		for (const wb::present::RoadSample& Sm : L.samples)
		{
			FSample S;
			S.P = FVector(Sm.pos.x, Sm.pos.y, L.deck ? Sm.pos.z : 0.0);
			S.D = FVector2D(Sm.dir.x, Sm.dir.y).GetSafeNormal();
			S.Dist = Sm.dist;
			Line.S.Add(S);
			const int32 TX = FMath::FloorToInt32(Sm.pos.x / 8.0), TY = FMath::FloorToInt32(Sm.pos.y / 8.0);
			if (!L.deck && !Line.bTown && (TX != LastTX || TY != LastTY)) { Line.bTown = InTown(TX, TY); LastTX = TX; LastTY = TY; }
		}
		if (L.cls >= 5)
		{
			static std::atomic<int32> Said{ 0 };
			if (Said.fetch_add(1) < 6) { UE_LOG(LogWb, Display, TEXT("LogWb: roads: surfaces: a motorway (generation %d) runs from (%.0f, %.0f) to (%.0f, %.0f) m, %d samples"), int32(L.surface), Line.S[0].P.X, Line.S[0].P.Y, Line.S.Last().P.X, Line.S.Last().P.Y, Line.S.Num()); }
		}
		// joins (2026-11-16): a bridge keeps the road it was built with (its record's class and surface); the road leading onto
		// it may have been made up since, and the deck was an earth lane between gravel. It takes the road it carries on.
		if (L.deck && (L.id >> 60) == 0xBu && Line.S.Num() >= 2)
		{
			for (int32 End = 0; End < 2; ++End)
			{
				const FSample& E = End == 0 ? Line.S[0] : Line.S.Last();
				const FVector2D Q = FVector2D(E.P) + E.D * (End == 0 ? -2.0 : 2.0);
				const int32 QX = FMath::FloorToInt32(Q.X / 8.0), QY = FMath::FloorToInt32(Q.Y / 8.0);
				if (!Map.has_tile(QX, QY)) { continue; }
				const wb::u16 R = Map.tile(QX, QY).road;
				if (wb::road_class(R) == 0 || wb::road_class(R) >= 5 || (Map.tile(QX, QY).flags & wb::kTileRoadDeck) != 0) { continue; }
				Line.Cls = wb::road_class(R);
				Line.Surface = wb::road_surface(R);
				break;
			}
		}
		Ends.Add({ FVector2D(Line.S[0].P), -Line.S[0].D, L.cls, L.surface });
		Ends.Add({ FVector2D(Line.S.Last().P), Line.S.Last().D, L.cls, L.surface });
		Out.Lines.Add(MoveTemp(Line));
	}
	// joins (2026-11-16): two runs of different kinds (a lane made up to a street, setts to tarmac) meet end to end at a tile edge;
	// each is told the kind going on beyond it, so both can ease to one width there (Geometry).
	for (int32 I = 0; I < Ends.Num(); ++I)
	{
		for (int32 J = I + 1; J < Ends.Num(); ++J)
		{
			if ((I >> 1) == (J >> 1) || FVector2D::DistSquared(Ends[I].P, Ends[J].P) > 0.04 || FVector2D::DotProduct(Ends[I].Out, Ends[J].Out) > -0.6) { continue; }
			FLine& A = Out.Lines[I >> 1];
			FLine& B = Out.Lines[J >> 1];
			// Where they meet at an angle (a road onto a bridge's straight deck from a slanting street), both ends take the mean
			// heading: one mitred joint, not a wedge of grass on one side and an overlap on the other.
			if (FVector2D::DotProduct(Ends[I].Out, Ends[J].Out) > -0.999)
			{
				const FVector2D Mean = (Ends[I].Out - Ends[J].Out).GetSafeNormal();   // the way from line A's end on into line B
				FSample& EA = (I & 1) ? A.S.Last() : A.S[0];
				FSample& EB = (J & 1) ? B.S.Last() : B.S[0];
				EA.D = (I & 1) ? Mean : -Mean;
				EB.D = (J & 1) ? -Mean : Mean;
			}
			A.NextCls[I & 1] = B.Cls; A.NextSurface[I & 1] = B.Surface;
			B.NextCls[J & 1] = A.Cls; B.NextSurface[J & 1] = A.Surface;
		}
	}
	for (const wb::present::RoadJunctionView& J : G.junctions)
	{
		FJunction Junc;
		Junc.Centre = FVector2D(J.centre.x, J.centre.y);
		Junc.bTown = InTown(J.x, J.y);
		Junc.Tile = FIntPoint(J.x, J.y);
		Junc.Kind = uint8(FWbRailSim::RoadJunctionKind(Map, J.x, J.y));   // night5 roads look: small, lights or a roundabout
		if (Junc.Kind == 3)
		{
			FRound Rd;
			Rd.Centre = FVector2D(J.x * 8.0 + 4.0, J.y * 8.0 + 4.0);
			Rd.Cls = wb::road_class(Map.tile(J.x, J.y).road); Rd.Surface = wb::road_surface(Map.tile(J.x, J.y).road);
			Rd.bTown = Junc.bTown;
			Rd.bOwn = J.x >= X0 && J.x < X1 && J.y >= Y0 && J.y < Y1;
			Rd.Arms = uint8(wb::road_edges(Map.tile(J.x, J.y).road));
			Out.Rounds.Add(Rd);
		}
		static const int32 ODX[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, ODY[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		for (int32 K = 0; K < 8; ++K)
		{
			const int32 NX = J.x + ODX[K], NY = J.y + ODY[K];
			if (Map.has_tile(NX, NY) && wb::road_class(Map.tile(NX, NY).road) != 0) { Junc.RoadAround |= uint8(1u << K); }
		}
		for (int32 E = 0; E < 4; ++E)
		{
			if ((J.arms & (1 << E)) == 0) { continue; }
			FArm A;
			A.Edge = uint8(E);
			A.P = Junc.Centre + FVector2D(DX[E], DY[E]) * 4.0;
			A.Out = FVector2D(DX[E], DY[E]);
			const wb::u16 Road = Map.has_tile(J.x + DX[E], J.y + DY[E]) ? Map.tile(J.x + DX[E], J.y + DY[E]).road : Map.tile(J.x, J.y).road;
			A.Cls = wb::road_class(Road) != 0 ? wb::road_class(Road) : wb::road_class(Map.tile(J.x, J.y).road);
			A.Surface = wb::road_surface(Road);
			A.bToJunction = Map.has_tile(J.x + DX[E], J.y + DY[E]) && wb::road_is_junction(Map.tile(J.x + DX[E], J.y + DY[E]).road);
			// The run that ends at this edge: its heading there (pointing away from the junction).
			A.EndIndex = -1;
			for (int32 K = 0; K < Ends.Num(); ++K)
			{
				const FEnd& End = Ends[K];
				// joins (2026-11-16): an end's Out points on beyond the line (into the junction), the arm's out of it. This "same
				// way" test never holds, so the arms keep their square mouths and the tile's class (taking the street's slanting
				// heading here made spikes at the pad's corners: tried and dropped). The run that ends here is found separately.
				if (FVector2D::DistSquared(End.P, A.P) < 0.25 && FVector2D::DotProduct(End.Out, A.Out) > -0.2) { A.Out = End.Out.GetSafeNormal(); A.Cls = End.Cls; A.Surface = End.Surface; A.EndIndex = K; break; }
				if (FVector2D::DistSquared(End.P, A.P) < 0.25 && FVector2D::DotProduct(End.Out, A.Out) < -0.5) { A.EndIndex = K; }
			}
			Junc.Arms.Add(A);
		}
		// joins (2026-11-16): a motorway that ends at a junction narrows to the widest other road there (Geometry's taper).
		for (const FArm& A : Junc.Arms)
		{
			if (A.EndIndex < 0 || Ends[A.EndIndex].Cls < 5) { continue; }
			uint8 Cls = 0, Surface = 0;
			for (const FArm& B : Junc.Arms) { if (&B != &A && B.Cls < 5 && B.Cls > Cls) { Cls = B.Cls; Surface = B.Surface; } }
			if (Cls == 0) { continue; }
			FLine& Ln = Out.Lines[A.EndIndex >> 1];
			Ln.NextCls[A.EndIndex & 1] = Cls;
			Ln.NextSurface[A.EndIndex & 1] = Surface;
		}
		Out.Junctions.Add(MoveTemp(Junc));
	}
	// night5 roads look: roundabouts just beyond the chunk reach into it (their 24 m square): its runs are cut there too.
	for (int32 Y = Y0 - 2; Y < Y1 + 2; ++Y)
	{
		for (int32 X = X0 - 2; X < X1 + 2; ++X)
		{
			if (X >= X0 && X < X1 && Y >= Y0 && Y < Y1) { continue; }
			if (!Map.has_tile(X, Y) || FMath::CountBits(uint64(wb::road_edges(Map.tile(X, Y).road))) < 3) { continue; }
			if (FWbRailSim::RoadJunctionKind(Map, X, Y) != 3) { continue; }
			bool bHave = false;
			for (const FRound& R : Out.Rounds) { bHave |= FMath::IsNearlyEqual(R.Centre.X, X * 8.0 + 4.0) && FMath::IsNearlyEqual(R.Centre.Y, Y * 8.0 + 4.0); }
			if (bHave) { continue; }
			FRound Rd;
			Rd.Centre = FVector2D(X * 8.0 + 4.0, Y * 8.0 + 4.0);
			Rd.Cls = wb::road_class(Map.tile(X, Y).road); Rd.Surface = wb::road_surface(Map.tile(X, Y).road);
			Rd.bTown = InTown(X, Y);
			Rd.bOwn = false;
			Rd.Arms = uint8(wb::road_edges(Map.tile(X, Y).road));
			Out.Rounds.Add(Rd);
		}
	}
	// roads-engine: the road tiles about the chunk, and the town's blocks of road (every tile of a 2 x 2 of road).
	Out.RX0 = X0 - 1; Out.RY0 = Y0 - 1; Out.RW = X1 - X0 + 2; Out.RH = Y1 - Y0 + 2;
	Out.Road.SetNumZeroed(Out.RW * Out.RH);
	const auto Plain = [&Map](int32 X, int32 Y) { if (!Map.has_tile(X, Y)) { return 0; } const wb::u16 R = Map.tile(X, Y).road; const int32 C = wb::road_class(R); return C == 0 ? 0 : C >= 5 ? 2 : 1; };
	// plan (footways on slanting streets): a two-armed corner tile is one step of a staircase (its far corner is open
	// ground, the street runs on the chord): FInput::kChord on it, kBlock on a town tile in a 2 x 2 of road.
	const auto Chord = [&Map](int32 X, int32 Y) { if (!Map.has_tile(X, Y)) { return false; } const int32 E = wb::road_edges(Map.tile(X, Y).road); return E == 3 || E == 6 || E == 12 || E == 9; };
	for (int32 J = 0; J < Out.RH; ++J) { for (int32 I = 0; I < Out.RW; ++I) { const int32 P = Plain(Out.RX0 + I, Out.RY0 + J); Out.Road[J * Out.RW + I] = uint8(P | (P == 1 && Chord(Out.RX0 + I, Out.RY0 + J) ? FInput::kChord : 0)); } }
	Out.Town.SetNumZeroed(Out.RW * Out.RH);
	for (int32 J = 0; J < Out.RH; ++J) { for (int32 I = 0; I < Out.RW; ++I) { Out.Town[J * Out.RW + I] = Out.Road[J * Out.RW + I] != 0 && InTown(Out.RX0 + I, Out.RY0 + J) ? 1 : 0; } }
	const auto Street = [&Out](int32 X, int32 Y) { const int32 I = X - Out.RX0, J = Y - Out.RY0; return I >= 0 && J >= 0 && I < Out.RW && J < Out.RH && (Out.Road[J * Out.RW + I] & 3) == 1; };
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			if (!Street(X, Y) || !InTown(X, Y)) { continue; }
			bool bBlock = false;
			for (int32 Q = 0; Q < 4 && !bBlock; ++Q)
			{
				const int32 SX = (Q & 1) ? 1 : -1, SY = (Q & 2) ? 1 : -1;
				bBlock = Street(X + SX, Y) && Street(X, Y + SY) && Street(X + SX, Y + SY);
			}
			if (!bBlock) { continue; }
			FBlock B;
			B.Min = FVector2D(X * 8.0, Y * 8.0);
			Out.Road[(Y - Out.RY0) * Out.RW + (X - Out.RX0)] |= FInput::kBlock;
			const wb::u16 R = Map.tile(X, Y).road;
			B.Cls = wb::road_class(R); B.Surface = wb::road_surface(R);
			Out.Blocks.Add(B);
		}
	}
	// joins (2026-11-16): the level crossings about the chunk (a road's ramp onto one reaches into the next tile).
	for (int32 Y = Y0 - 2; Y < Y1 + 2; ++Y)
	{
		for (int32 X = X0 - 2; X < X1 + 2; ++X)
		{
			if (!Map.has_tile(X, Y)) { continue; }
			const wb::Tile& T = Map.tile(X, Y);
			if (T.track == 0 || wb::road_class(T.road) == 0) { continue; }
			const uint8 E = wb::road_edges(T.road);
			if (E == (2 | 8)) { Out.Crossings.Add(FIntVector(X, Y, 1)); }
			else if (E == (1 | 4)) { Out.Crossings.Add(FIntVector(X, Y, 2)); }
		}
	}
	// The interchanges' slip-road links (the core's records; build_road_geometry leaves them out): those starting here.
	for (const wb::RoadLink& K : Map.road_links)
	{
		const FVector2D A(K.ax * 4.0, K.ay * 4.0), B(K.bx * 4.0, K.by * 4.0);
		const int32 TX = FMath::FloorToInt32(A.X / 8.0), TY = FMath::FloorToInt32(A.Y / 8.0);
		if (TX < X0 || TX >= X1 || TY < Y0 || TY >= Y1) { continue; }
		FLink L;
		L.A = A; L.B = B;
		L.LaneA = K.lane_a_mm / 1000.0; L.LaneB = K.lane_b_mm / 1000.0;
		L.Cls = wb::road_class(K.road); L.Surface = wb::road_surface(K.road);
		Out.Links.Add(L);
	}
	for (const wb::present::RoadDeadEnd& D : G.dead_ends)
	{
		FDeadEnd End;
		End.Centre = FVector2D(D.centre.x, D.centre.y);
		End.Out = FVector2D(DX[D.arm & 3], DY[D.arm & 3]);
		const wb::u16 Road = Map.tile(D.x, D.y).road;
		End.Cls = wb::road_class(Road);
		End.Surface = wb::road_surface(Road);
		End.bTown = InTown(D.x, D.y);
		// joins (2026-11-16): beside a paved forecourt (its ground paving or gravel, or the town's paved or parking yard) the
		// ground paints the street's setts up to that paving, so round a turning circle a square frame of setts showed. Such a
		// dead end is a paved court, its tile paved edge to edge.
		if (End.bTown)
		{
			for (int32 E = 0; E < 4 && !End.bCourt; ++E)
			{
				const int32 NX = D.x + DX[E], NY = D.y + DY[E];
				if (!Map.has_tile(NX, NY) || E == int32(D.arm & 3)) { continue; }
				const wb::Tile& N = Map.tile(NX, NY);
				End.bCourt = N.ground == uint8(wb::Ground::Paving) || N.ground == uint8(wb::Ground::Gravel) || N.yard == wb::kYardPaving || N.yard == wb::kYardParking;
			}
		}
		Out.Ends.Add(End);
	}
	return true;
#else
	(void)Map; (void)X0; (void)Y0; (void)X1; (void)Y1; (void)InTown; (void)Out;
	return false;
#endif
}

// ---- Input from the road net of four headings -------------------------------------------------------------------

void FWbRoadSurface::FromNet(const FWbRoadNet& Net, int32 X0, int32 Y0, int32 X1, int32 Y1, TFunctionRef<bool(int32 X, int32 Y)> InTown, FInput& Out)
{
	for (int32 Y = Y0; Y < Y1; ++Y)
	{
		for (int32 X = X0; X < X1; ++X)
		{
			const int32 I = Net.IndexAt(X, Y);
			if (I == INDEX_NONE) { continue; }
			const FWbRoadTile& T = Net.Tiles()[I];
			if (T.bCrossing) { continue; }   // the railway's crossing deck is drawn there
			const FVector2D C = T.Centre();
			const bool bTown = InTown(X, Y);
			TArray<int32, TInlineAllocator<4>> Arms;
			for (int32 E = 0; E < 4; ++E) { if (T.Edges & (1 << E)) { Arms.Add(E); } }
			const auto Sample = [&](FLine& L, const FVector2D& P, const FVector2D& D, double Dist)
			{
				FSample S;
				S.P = FVector(P.X, P.Y, T.bDeck ? double(T.DeckZ) : 0.0);
				S.D = D;
				S.Dist = Dist;
				L.S.Add(S);
			};
			if (Arms.Num() >= 3)
			{
				FJunction J;
				J.Centre = C;
				J.bTown = bTown;
				for (const int32 E : Arms)
				{
					FArm A;
					A.Out = FVector2D(DX[E], DY[E]);
					A.P = C + A.Out * 4.0;
					const int32 N = Net.Beyond(I, E);
					A.Cls = N != INDEX_NONE ? Net.Tiles()[N].Class : T.Class;
					A.Surface = N != INDEX_NONE ? Net.Tiles()[N].Surface : T.Surface;
					J.Arms.Add(A);
				}
				Out.Junctions.Add(MoveTemp(J));
				continue;
			}
			FLine L;
			L.Cls = T.Class;
			L.Surface = T.Surface;
			L.bDeck = T.bDeck;
			L.bTown = bTown;
			if (Arms.Num() == 1)
			{
				// A dead end: the road to the middle, and a turning head there.
				const FVector2D Out2(DX[Arms[0]], DY[Arms[0]]);
				for (int32 K = 0; K <= 4; ++K) { Sample(L, C + Out2 * (4.0 - K), -Out2, FVector2D::DotProduct(C + Out2 * (4.0 - K), -Out2)); }
				Out.Lines.Add(MoveTemp(L));
				FDeadEnd End;
				End.Centre = C; End.Out = Out2; End.Cls = T.Class; End.Surface = T.Surface; End.bTown = bTown;
				Out.Ends.Add(End);
				continue;
			}
			const FVector2D A(DX[Arms[0]], DY[Arms[0]]), B(DX[Arms[1]], DY[Arms[1]]);
			if (FVector2D::DotProduct(A, B) < -0.5)
			{
				// A straight: from edge to edge, its distance the world's coordinate along it (continuous tile to tile).
				const FVector2D D = (B - A).GetSafeNormal();
				for (int32 K = 0; K <= 8; ++K)
				{
					const FVector2D P = C + A * 4.0 + D * double(K);
					Sample(L, P, D, FVector2D::DotProduct(P, D));
				}
			}
			else
			{
				// A bend: a quarter circle of 4 m about the tile's corner between its two arms.
				const FVector2D Corner = C + (A + B) * 4.0;
				const FVector2D From = C + A * 4.0;
				const double Base = FVector2D::DotProduct(From, -A);
				// From edge A to edge B: the angle about the corner sweeps from (A's edge) to (B's edge).
				const FVector2D U0 = (From - Corner) / 4.0, U1 = (C + B * 4.0 - Corner) / 4.0;
				const double Cross = U0.X * U1.Y - U0.Y * U1.X;
				const double Sweep = (Cross >= 0.0 ? 1.0 : -1.0) * UE_DOUBLE_HALF_PI;
				constexpr int32 N = 10;
				for (int32 K = 0; K <= N; ++K)
				{
					const double Ang = Sweep * double(K) / N;
					const FVector2D U = U0.GetRotated(FMath::RadiansToDegrees(Ang));
					const FVector2D P = Corner + U * 4.0;
					const FVector2D D = LeftOf(U) * (Sweep > 0.0 ? 1.0 : -1.0);
					Sample(L, P, D, Base + 4.0 * FMath::Abs(Ang));
				}
			}
			Out.Lines.Add(MoveTemp(L));
		}
	}
}

// ---- Level crossings ----------------------------------------------------------------------------------------------
//
// joins (2026-11-16): the road used to lie at the land's level (8 cm over it) right across the track, so the ballast bed
// and the sleepers, which stand to the rail tops 45 cm up, covered it: the road stopped at the track on either side and
// the cars drove through the ballast. Now the road comes up to just under the rail tops (the rail heads show in it, as on
// a real crossing) across the bed, and eases back down over a few metres either side.

double FWbRoadSurface::CrossingRise(double X, double Y, TFunctionRef<int32(int32 TX, int32 TY)> AxisAt)
{
	constexpr double Top = wb::present::kRailTopM - FWbRoadKit::SurfaceLift - 0.012;   // the rail heads stand 12 mm proud
	constexpr double Bed = 2.3, Ramp = 5.0;   // the level part's half length along the road (the bed's shoulders), the ease
	const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
	double Best = 0.0;
	for (int32 OY = -1; OY <= 1; ++OY)
	{
		for (int32 OX = -1; OX <= 1; ++OX)
		{
			const int32 A = AxisAt(TX + OX, TY + OY);
			if (A == 0) { continue; }
			const double CX = (TX + OX) * 8.0 + 4.0, CY = (TY + OY) * 8.0 + 4.0;
			const double Along = A == 1 ? FMath::Abs(X - CX) : FMath::Abs(Y - CY);    // from the track's centre line, along the road
			const double Across = A == 1 ? FMath::Abs(Y - CY) : FMath::Abs(X - CX);   // across the road: within its tile
			if (Across > 4.6 || Along > Bed + Ramp) { continue; }
			Best = FMath::Max(Best, 1.0 - FMath::SmoothStep(Bed, Bed + Ramp, Along));
		}
	}
	return Best * Top;
}

// ---- Geometry ---------------------------------------------------------------------------------------------------------

namespace { std::atomic<int32> GDebugHide{ 0 }; }   // joins: roads.debug_hide (set on the game thread in Update)
namespace { std::atomic<uint32> LightsTick{ 0 }; }   // night5 roads look: the simulation's tick (SetLightsTick)
void FWbRoadSurface::SetLightsTick(uint32 Tick) { LightsTick.store(Tick, std::memory_order_relaxed); }

void FWbRoadSurface::MarkDirty(const TSet<FIntPoint>* Tiles)
{
	if (!Tiles) { for (TPair<FIntPoint, FChunk>& C : Chunks) { C.Value.bDirty = true; ++C.Value.Gen; } return; }
	for (const FIntPoint& T : *Tiles)
	{
		// The tile's chunk, and the one beside it when the tile is at its edge (a junction's pad reaches over).
		for (int32 OY = -1; OY <= 1; ++OY)
		{
			for (int32 OX = -1; OX <= 1; ++OX)
			{
				const FIntPoint K(FMath::FloorToInt32(double(T.X + OX) / ChunkTiles), FMath::FloorToInt32(double(T.Y + OY) / ChunkTiles));
				if (FChunk* C = Chunks.Find(K)) { C->bDirty = true; ++C->Gen; }
			}
		}
	}
}

void FWbRoadSurface::DropChunk(FChunk& Chunk)
{
	for (TWeakObjectPtr<UPrimitiveComponent>& P : Chunk.Parts) { if (UPrimitiveComponent* C = P.Get()) { C->DestroyComponent(); } }
	Chunk.Parts.Reset();
	Chunk.SnowSecs.Reset();
	for (TWeakObjectPtr<UInstancedStaticMeshComponent>& S : Chunk.Sig) { S.Reset(); }
	Chunk.SigKeys.Reset(); Chunk.SigXf.Reset(); Chunk.SigState.Reset();
}

// ---- night5 roads look: roads in snow, the traffic lights' colours ------------------------------------------------
// (the surfaces took the season's snow like any
// upward face and vanished under it.) A road in snow is ploughed and salted: wet dark tarmac with a little slush on it, the
// markings half covered, the kerbs and footways more, and the plough's banks along the edges (EPart::Snow geometry, shown
// only while snow lies). Each kit material is drawn through a dynamic instance of itself: SnowScale by part, and the wet
// (darker, glossier) as much as snow lies; with no snow it is the kit's material exactly.
namespace
{
	float SnowScaleOf(uint8 Part)
	{
		switch (Part)
		{
		case 0: return 0.22f;   // Carriage: salted slush and a dusting
		case 1: return 0.55f;   // Kerb
		case 2: return 0.70f;   // Foot
		case 3: return 0.35f;   // Paint
		case 4: return 0.60f;   // Hard
		default: return 1.0f;   // Verge, Snow
		}
	}
	float WetOf(uint8 Part) { return Part == 0 || Part == 3 || Part == 4 ? 1.0f : Part == 1 || Part == 2 ? 0.6f : 0.0f; }
	void ApplySnow(UMaterialInstanceDynamic* Mid, uint8 Part, float Snow)
	{
		if (!Mid || !Mid->Parent) { return; }
		// The kit's weathering mask (baked for a kit piece's second UVs) is read through a strip's own UVs here: its sky channel
		// is noise, and on some families nearly closed, so their roads never took snow while the lanes beside them vanished.
		// In snow every road part is open to the sky (the masters' default mask); otherwise the kit's mask as it was.
		{
			static TWeakObjectPtr<UTexture> Open;
			if (!Open.IsValid()) { Open = LoadObject<UTexture>(nullptr, TEXT("/Game/Generated/Textures/Weather/T_WxMaskDefault.T_WxMaskDefault"), nullptr, LOAD_NoWarn | LOAD_Quiet); }
			UTexture* Kit = nullptr;
			Mid->Parent->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(TEXT("WxMask"))), Kit);
			UTexture* Want = Snow > 0.0f && Open.IsValid() ? Open.Get() : Kit;
			if (Want) { Mid->SetTextureParameterValue(TEXT("WxMask"), Want); }
		}
		if (Part == 8) { return; }   // EPart::Snow: always snow (set when made)
		const float Wet = WetOf(Part) * FMath::Clamp(Snow * 1.6f, 0.0f, 1.0f);
		float Rough = 1.0f;
		Mid->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("RoughnessScale"))), Rough);
		FLinearColor Tint(1, 1, 1, 1);
		Mid->Parent->GetVectorParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Tint"))), Tint);
		Mid->SetScalarParameterValue(TEXT("RoughnessScale"), Rough * (1.0f - 0.5f * Wet));
		const float Dark = 1.0f - 0.2f * Wet;
		Mid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Tint.R * Dark, Tint.G * Dark, Tint.B * Dark, Tint.A));
	}
}

UMaterialInterface* FWbRoadSurface::SnowMaterial(UMaterialInterface* Base, EPart Part)
{
	if (!Base) { return nullptr; }
	const TPair<UMaterialInterface*, uint8> Key(Base, uint8(Part));
	if (const TStrongObjectPtr<UMaterialInstanceDynamic>* Found = SnowMids.Find(Key); Found && Found->IsValid()) { return Found->Get(); }
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
	if (!Mid) { return Base; }
	Mid->SetScalarParameterValue(TEXT("SnowScale"), SnowScaleOf(uint8(Part)));
	if (Part == EPart::Snow)
	{
		// The banks: snow whatever the surface under them would show (an earth lane's material, its texture set aside).
		if (UTexture* White = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Mid->SetTextureParameterValue(TEXT("BaseColor"), White);
		}
		Mid->SetScalarParameterValue(TEXT("SurfaceMean"), 0.0f);
		Mid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.70f, 0.72f, 0.76f, 1.0f));
		Mid->SetScalarParameterValue(TEXT("RoughnessScale"), 0.8f);
	}
	ApplySnow(Mid, uint8(Part), SnowShown);
	SnowMids.Add(Key, TStrongObjectPtr<UMaterialInstanceDynamic>(Mid));
	return Mid;
}

UMaterialInterface* FWbRoadSurface::LensOff(UMaterialInterface* Base)
{
	const TPair<UMaterialInterface*, uint8> Key(Base, uint8(255));
	if (const TStrongObjectPtr<UMaterialInstanceDynamic>* Found = SnowMids.Find(Key); Found && Found->IsValid()) { return Found->Get(); }
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
	if (!Mid) { return nullptr; }
	Mid->SetScalarParameterValue(TEXT("Intensity"), 0.0f);   // M_Emit: an unlit lens is dark glass
	SnowMids.Add(Key, TStrongObjectPtr<UMaterialInstanceDynamic>(Mid));
	return Mid;
}

void FWbRoadSurface::UpdateSnow(AActor* Owner)
{
	const AWbSky* Sky = AWbSky::Get(Owner);
	const float Snow = Sky ? Sky->GetState().Snow : 0.0f;
	if (FMath::Abs(Snow - SnowShown) < 0.01f && (Snow > 0.0f || SnowShown == 0.0f)) { return; }
	SnowShown = Snow < 0.005f ? 0.0f : Snow;
	for (TPair<TPair<UMaterialInterface*, uint8>, TStrongObjectPtr<UMaterialInstanceDynamic>>& M : SnowMids)
	{
		if (M.Key.Value != 255) { ApplySnow(M.Value.Get(), M.Key.Value, SnowShown); }
	}
	const bool bShow = SnowShown > kSnowBanks;
	for (TPair<FIntPoint, FChunk>& C : Chunks)
	{
		FChunk& Ch = C.Value;
		if (Ch.bSnowShown == bShow || Ch.SnowSecs.Num() == 0) { Ch.bSnowShown = bShow; continue; }
		for (TWeakObjectPtr<UPrimitiveComponent>& P : Ch.Parts)
		{
			if (UProceduralMeshComponent* PM = Cast<UProceduralMeshComponent>(P.Get())) { for (const int32 Sec : Ch.SnowSecs) { PM->SetMeshSectionVisible(Sec, bShow); } }
		}
		Ch.bSnowShown = bShow;
	}
}

void FWbRoadSurface::UpdateSignals()
{
	const uint32 Tick = LightsTick.load(std::memory_order_relaxed);
	if (Tick == SigTick) { return; }
	SigTick = Tick;
#if __has_include("wb/road.h")
	for (TPair<FIntPoint, FChunk>& C : Chunks)
	{
		FChunk& Ch = C.Value;
		for (int32 K = 0; K < Ch.SigKeys.Num() && K < Ch.SigState.Num(); ++K)
		{
			const FIntVector& Key = Ch.SigKeys[K];
			const uint8 Now = wb::road_lights_state(Key.X, Key.Y, uint8(Key.Z), Tick);
			const uint8 Was = Ch.SigState[K];
			if (Now == Was || Now > 2 || Was > 2) { continue; }
			UInstancedStaticMeshComponent* From = Ch.Sig[Was].Get();
			UInstancedStaticMeshComponent* To = Ch.Sig[Now].Get();
			if (!From || !To) { continue; }
			FTransform Hidden = Ch.SigXf[K];
			Hidden.SetScale3D(FVector(1e-4));
			From->UpdateInstanceTransform(K, Hidden, true, true);
			To->UpdateInstanceTransform(K, Ch.SigXf[K], true, true);
			Ch.SigState[K] = Now;
		}
	}
#endif
}

void FWbRoadSurface::Reset()
{
	for (TPair<FIntPoint, FChunk>& C : Chunks) { DropChunk(C.Value); }
	Chunks.Reset();
	for (TSharedPtr<FJob, ESPMode::ThreadSafe>& J : Jobs)
	{
		if (J->bDone.load()) { for (TWeakObjectPtr<UPrimitiveComponent>& P : J->Geom.NewParts) { if (UPrimitiveComponent* C = P.Get()) { C->DestroyComponent(); } } }
	}
	Jobs.Reset();   // (unfinished ones' results are dropped when they finish: nothing holds them)
}

namespace
{
	/** A town street: a building (a blocked tile) within two tiles. */
	bool InTownOf(const wb::Map& M, int32 TX, int32 TY)
	{
		for (int32 DY2 = -2; DY2 <= 2; ++DY2) { for (int32 DX2 = -2; DX2 <= 2; ++DX2) { if (M.has_tile(TX + DX2, TY + DY2) && (M.tile(TX + DX2, TY + DY2).flags & wb::kTileBlocked) != 0) { return true; } } }
		return false;
	}
}

void FWbRoadSurface::Update(AActor* Owner, const FVector& CamMap, int32 Year, TFunction<double(double X, double Y)> GroundAt, std::shared_ptr<const wb::MapSnapshot> Map)
{
	if (!bOn || !Owner || !Map) { return; }
	if (!bPreloaded)
	{
		// Every material the surfaces can use, loaded now (the game is starting) rather than the first time a chunk needs it.
		bPreloaded = true;
		for (uint8 C = 1; C <= 5; ++C) { for (uint8 Sf = 0; Sf <= 4; ++Sf) { for (int32 P = 0; P < int32(EPart::Sign); ++P) { for (const int32 Y : { Year, 1900, 1970 }) { KitMaterial(C, Sf, Y, EPart(P)); } } } }
		for (uint8 Sh = 0; Sh < 5; ++Sh) { KitMaterial(0, Sh, Year, EPart::Sign); }
		KitMaterial(0, 0, Year, EPart::Steel);
	}
	// A new era's surfaces or widths (the kit's families change at 1925, 1950, 1990, 2030): everything again.
	const int32 Band = Year < 1925 ? 0 : Year < 1950 ? 1 : Year < 1990 ? 2 : Year < 2030 ? 3 : 4;
	const int32 WasBand = LastYear < 1925 ? 0 : LastYear < 1950 ? 1 : LastYear < 1990 ? 2 : LastYear < 2030 ? 3 : 4;
	if (LastYear != 0 && Band != WasBand) { MarkDirty(nullptr); }
	LastYear = Year;
	// joins: a debugging switch (roads.debug_hide, a bit mask: 1 junction pads, 2 block paving, 4 runs' carriageways and
	// paint, 8 runs' kerbs and footways, 16 junction corners' kerbs and footways, 32 dead ends): changed live (wb.Set), all again.
	{
		const int32 Hide = FMath::RoundToInt32(FWbTune::Get().F(TEXT("roads.debug_hide"), 0.0f));
		if (Hide != GDebugHide) { GDebugHide = Hide; MarkDirty(nullptr); }
	}
	UpdateSnow(Owner);      // night5 roads look
	UpdateSignals();
	const double T0 = FPlatformTime::Seconds();
	// Finished chunks onto the screen, two a frame at most; one made before its roads changed again is made anew.
	// Finished chunks onto the screen: one step a frame (the lamps, or one material's section), the oldest job first;
	// one made before its roads changed again is dropped and made anew.
	double WorstMs = 0.0;
	for (int32 J = 0; J < Jobs.Num(); ++J)
	{
		FJob& Job = *Jobs[J];
		if (!Job.bDone.load()) { continue; }
		FChunk* Chunk = Chunks.Find(Job.Key);
		if (!Chunk || Chunk->Gen != Job.Gen)
		{
			for (TWeakObjectPtr<UPrimitiveComponent>& P : Job.Geom.NewParts) { if (UPrimitiveComponent* C = P.Get()) { C->DestroyComponent(); } }
			if (Chunk) { Chunk->bInFlight = false; }
			Jobs.RemoveAt(J--);
			continue;
		}
		const double U0 = FPlatformTime::Seconds();
		const bool bUp = Upload(Owner, *Chunk, Job.Geom);
		WorstMs = FMath::Max(WorstMs, (FPlatformTime::Seconds() - U0) * 1000.0);
		if (bUp)
		{
			Chunk->bInFlight = false;
			Chunk->bDirty = false;
			StatMeshMs += Job.Ms;
			++StatMade;
			Jobs.RemoveAt(J);
		}
		break;   // one step a frame
	}
	// The chunks near the camera's ground point, nearest first, a few in the making at once.
	const double Ground = GroundAt(CamMap.X, CamMap.Y);
	const double Height = FMath::Max(CamMap.Z - Ground, 10.0);
	const double Radius = FMath::Clamp(Height * FWbTune::Get().F(TEXT("roads.surface_reach"), 3.0f), 700.0, double(FWbTune::Get().F(TEXT("roads.surface_max_m"), 2600.0f)));
	const double ChunkM = ChunkTiles * 8.0;
	// The chunks were wanted round the point under the camera, which through the long lens is far behind the picture (3
	// km behind it at a view), so the roads in view came and went with the zoom. Now: the ground in view and
	// a margin round it (FWbViewArea), whatever the zoom, so the roads ahead of a pan or a zoom step are made before
	// they are seen. roads.view 0: the old way.
	FWbViewArea Area;
	if (FWbTune::Get().F(TEXT("roads.view"), 1.0f) > 0.5f)
	{
		Area = FWbViewArea::Now(Owner->GetWorld(), [&GroundAt](double X, double Y) { return GroundAt(X, Y); });
		if (Area.bValid && Area.MPerPx > FWbTune::Get().F(TEXT("roads.max_mpp"), 2.5f)) { Area.bValid = false; Area.Look = FVector2D(1e9, 1e9); }   // the overview: the ground's painting
	}
	const bool bView = FWbTune::Get().F(TEXT("roads.view"), 1.0f) > 0.5f;
	const FVector2D Centre0 = bView ? Area.Look : FVector2D(CamMap.X, CamMap.Y);
	const FBox2D Near = Area.bValid ? Area.Bounds(Area.Margin + ChunkM) : FBox2D(ForceInit);
	const double LetGo = Area.Margin * FWbTune::Get().F(TEXT("woods.let_go"), 1.6f) + ChunkM;
	const FIntPoint Mid = bView ? FIntPoint(FMath::FloorToInt32(Near.GetCenter().X / ChunkM), FMath::FloorToInt32(Near.GetCenter().Y / ChunkM))
		: FIntPoint(FMath::FloorToInt32(CamMap.X / ChunkM), FMath::FloorToInt32(CamMap.Y / ChunkM));
	const int32 Span = bView ? (Area.bValid ? FMath::CeilToInt32(Near.GetExtent().GetMax() / ChunkM) + 1 : -1) : FMath::CeilToInt32(Radius / ChunkM) + 1;
	const wb::Map& M = Map->map;
	TArray<TPair<double, FIntPoint>> Want;
	for (int32 OY = -Span; OY <= Span; ++OY)
	{
		for (int32 OX = -Span; OX <= Span; ++OX)
		{
			const FIntPoint K = Mid + FIntPoint(OX, OY);
			if (K.X < 0 || K.Y < 0 || K.X * ChunkTiles >= M.width() || K.Y * ChunkTiles >= M.height()) { continue; }   // off the map
			const FVector2D Centre((K.X + 0.5) * ChunkM, (K.Y + 0.5) * ChunkM);
			double D = FVector2D::Distance(Centre, FVector2D(CamMap.X, CamMap.Y));
			if (bView)
			{
				const FVector2D Min(K.X * ChunkM, K.Y * ChunkM);
				const double DV = Area.DistToRect(Min, Min + FVector2D(ChunkM, ChunkM));
				if (DV > Area.Margin || Area.PastFar(K, 3u, false)) { continue; }
				D = DV > 0.0 ? 1e6 + DV : FVector2D::Distance(Centre, Centre0);   // in view first, the middle first
			}
			else if (D > Radius + ChunkM * 0.71) { continue; }
			const FChunk* Have = Chunks.Find(K);
			if ((!Have || Have->bDirty) && !(Have && Have->bInFlight)) { Want.Add(TPair<double, FIntPoint>(D, K)); }
		}
	}
	Want.Sort([](const TPair<double, FIntPoint>& A, const TPair<double, FIntPoint>& B) { return A.Key < B.Key; });
	const int32 MaxInFlight = FMath::Max(1, int32(FWbTune::Get().F(TEXT("roads.surface_jobs"), 3.0f)));
	if (Want.Num() > 0 && Jobs.Num() < MaxInFlight)
	{
		// The kit's surface families of every class and surface in the years asked about, looked up once here (their cache
		// is not for several threads to fill).
		for (uint8 C = 1; C <= 5; ++C) { for (uint8 Sf = 0; Sf <= 4; ++Sf) { for (const int32 Y : { Year, 1900, 1970 }) { FWbRoadKit::SurfaceName(TileOf(C, Sf), Y, true); FWbRoadKit::SurfaceName(TileOf(C, Sf), FWbRoadKit::LaidYear, FWbRoadKit::bLaidFromCore); } } }
	}
	for (const TPair<double, FIntPoint>& W : Want)
	{
		if (Jobs.Num() >= MaxInFlight) { break; }
		FChunk& Chunk = Chunks.FindOrAdd(W.Value);
		Chunk.bInFlight = true;
		TSharedPtr<FJob, ESPMode::ThreadSafe> Job = MakeShared<FJob, ESPMode::ThreadSafe>();
		Job->Key = W.Value;
		Job->Gen = Chunk.Gen;
		Jobs.Add(Job);
		UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job, Map, Year, GroundAt]()
		{
			const double J0 = FPlatformTime::Seconds();
			FInput In;
			const int32 X0 = Job->Key.X * ChunkTiles, Y0 = Job->Key.Y * ChunkTiles;
			const wb::Map& JM = Map->map;
			FromCore(JM, X0, Y0, X0 + ChunkTiles, Y0 + ChunkTiles, [&JM](int32 TX, int32 TY) { return InTownOf(JM, TX, TY); }, In);
			Geometry(Job->Key, Year, [&GroundAt](double X, double Y) { return GroundAt(X, Y); }, In, Job->Geom);
			Job->Ms = (FPlatformTime::Seconds() - J0) * 1000.0;
			Job->bDone.store(true);
		});
	}
	StatWorstMs = FMath::Max(StatWorstMs, WorstMs);
	StatInputMs += (FPlatformTime::Seconds() - T0) * 1000.0;
	if (StatMade > 0 && FPlatformTime::Seconds() - StatAt > 5.0)
	{
		UE_LOG(LogWb, Display, TEXT("LogWb: roads: surfaces: %d chunks put up in 5 s (game thread %.1f ms in all, worst upload %.1f ms; %.0f ms of worker time), %d held, %d in the making, %d wanted"),
			StatMade, StatInputMs, StatWorstMs, StatMeshMs, Chunks.Num(), Jobs.Num(), Want.Num());
		StatMade = 0; StatInputMs = StatMeshMs = StatWorstMs = 0.0;
		StatAt = FPlatformTime::Seconds();
	}
	// Far chunks go (the ground's own painting of the road shows there).
	for (auto It = Chunks.CreateIterator(); It; ++It)
	{
		const FVector2D Centre((It.Key().X + 0.5) * ChunkM, (It.Key().Y + 0.5) * ChunkM);
		const bool bFar = bView ? (!Area.bValid || Area.PastFar(It.Key(), 3u, true) || Area.DistToRect(Centre - FVector2D(ChunkM, ChunkM) * 0.5, Centre + FVector2D(ChunkM, ChunkM) * 0.5) > LetGo)
			: FVector2D::Distance(Centre, FVector2D(CamMap.X, CamMap.Y)) > Radius * 1.3 + ChunkM;
		if (!It.Value().bInFlight && bFar) { DropChunk(It.Value()); It.RemoveCurrent(); }
	}
}

void FWbRoadSurface::Geometry(const FIntPoint& Key, int32 Year, TFunctionRef<double(double X, double Y)> LandAt, const FInput& In, FGeom& Out)
{
	// joins: the road's ground is the land, raised over the level crossings near this chunk.
	const auto CrossAxis = [&In](int32 TX, int32 TY) { for (const FIntVector& C : In.Crossings) { if (C.X == TX && C.Y == TY) { return C.Z; } } return 0; };
	const auto RiseAt = [&In, &CrossAxis](double X, double Y) { return In.Crossings.Num() == 0 ? 0.0 : CrossingRise(X, Y, CrossAxis); };
	const auto GroundAt = [&LandAt, &RiseAt](double X, double Y) { return LandAt(X, Y) + RiseAt(X, Y); };
	// (any thread: plain data from the input and the land; the kit's materials are found when it is uploaded)
	Out.Key = Key;
	Out.Year = Year;
	const int32 Hide = GDebugHide.load();
	const double ChunkM = ChunkTiles * 8.0;
	const FVector OriginMap((Key.X + 0.5) * ChunkM, (Key.Y + 0.5) * ChunkM, 0.0);
	const FVector OriginUE = Wb::ToUE(OriginMap.X, OriginMap.Y, 0.0);
	constexpr double Lift = FWbRoadKit::SurfaceLift;   // above the land: clear of its coarser levels of detail
	Out.OriginMap = OriginMap;
	Out.OriginUE = OriginUE;
	// plan (2026-11-16, "dark diamonds"): texture coordinates stay small. A procedural mesh keeps its UVs at half
	// precision, so map metres in the thousands snapped to steps of several metres per vertex and every triangle stretched
	// the tarmac differently: a patchwork of flat polygons in town centres. World-mapped UVs are measured from a point near
	// the chunk's middle, and distances along a line from a point near its start, both on a 24 m grid (every road texture's
	// period divides 24 m: 0.5, 1, 2, 2.4, 8/3, 4), so the pattern still runs on across chunk and strip joins.
	constexpr double UVGrid = 24.0;
	const FVector2D UVBase(UVGrid * FMath::RoundToDouble(OriginMap.X / UVGrid), UVGrid * FMath::RoundToDouble(OriginMap.Y / UVGrid));
	TMap<uint32, FBucket>& Buckets = Out.Buckets;
	// Room for every bucket a chunk can have, made now: the code below keeps pointers to buckets while it asks for others,
	// and a map that grows moves its elements (a motorway's crashed a worker that way).
	Buckets.Reserve(256);
	// A bucket per material: the kit's surface family of the road's class and surface in that year, and the part.
	const auto Bucket = [&Buckets](uint8 BCls, uint8 BSurface, int32 BYear, EPart Part) -> FBucket*
	{
		const bool bOwn = Part == EPart::Sign || Part == EPart::Steel;   // the roads' own materials, not the kit's
		const FName Family = bOwn ? NAME_None : FWbRoadKit::SurfaceName(TileOf(BCls, BSurface), BYear, true);
		const uint32 BKey = bOwn ? (0x51600000u | (uint32(Part) << 8) | uint32(BSurface)) : HashCombineFast(GetTypeHash(Family), uint32(Part) + 1u);
		FBucket& B = Buckets.FindOrAdd(BKey);
		B.Cls = BCls; B.Surface = BSurface; B.Year = BYear; B.Part = Part;
		return &B;
	};
	const auto Vert = [&](FBucket& B, const FVector2D& XY, double Z, const FVector3f& N, const FVector2f& UV) -> uint32
	{
		FWbMeshVertex V;
		V.Position = FVector3f(Wb::ToUE(XY.X, XY.Y, Z) - OriginUE);
		V.Normal = N;
		V.UV = UV;
		return uint32(B.V.Add(V));
	};
	const FVector3f Up(0, 0, 1);
	const auto ZAt = [&GroundAt](const FVector2D& XY, bool bDeck, double DeckZ) { return bDeck ? DeckZ : GroundAt(XY.X, XY.Y); };
	// joins (2026-11-16): the land's own normal at a point, for the pads and heads drawn as fans: lit straight up they showed as
	// light or dark patches across the carriageway on a slope, where the streets beside them are lit as they lie.
	const auto SlopeN = [&GroundAt](const FVector2D& XY)
	{
		constexpr double H = 0.5;
		const double FX = (GroundAt(XY.X + H, XY.Y) - GroundAt(XY.X - H, XY.Y)) / (2.0 * H), FY = (GroundAt(XY.X, XY.Y + H) - GroundAt(XY.X, XY.Y - H)) / (2.0 * H);
		return FVector3f(float(-FX), float(FY), 1.0f).GetSafeNormal();   // (map y is Unreal -y)
	};
	// A strip along a line between two lateral offsets (+ left of travel), Cols columns across, at heights above the road
	// (ZA at A, ZB at B). Vertical strips (A == B) are kerb faces; their normal faces Face (a lateral sign).
	// plan (2026-11-16, "dark diamonds"): a town line that runs through a block of road takes the block's material and
	// the block's mapping (world XY), set here while its sides are drawn: one paved square, not tarmac strips on paving.
	uint8 LineMatCls = 0, LineMatSurface = 0;
	double GrowHalf = 0.0;   // joins: the carriageway's half width of the line being drawn, while its samples carry a Grow
	const auto Strip = [&](FBucket* B, const TArray<FSample>& S, bool bDeck, double A, double LB, double ZA, double ZB, int32 Cols, double FaceSign, bool bWorldUV = false)
	{
		if (!B || S.Num() < 2) { return; }
		const uint32 First = uint32(B->V.Num());
		const bool bFace = FMath::IsNearlyEqual(A, LB);
		const double DistBase = UVGrid * FMath::FloorToDouble(S[0].Dist / UVGrid);
		for (const FSample& Sm : S)
		{
			const FVector2D L = LeftOf(Sm.D);
			for (int32 C = 0; C <= Cols; ++C)
			{
				const double F = double(C) / Cols;
				double Off = FMath::Lerp(A, LB, F);
				// joins: a carriageway easing to the width of the road it meets: widened in proportion out to its edge (the
				// markings in the middle stay where they are), everything beyond moved out by the whole amount.
				if (Sm.Grow != 0.0f && GrowHalf > 0.0) { Off = FMath::Abs(Off) <= GrowHalf ? Off * (1.0 + Sm.Grow / GrowHalf) : Off + FMath::Sign(Off) * Sm.Grow; }
				const FVector2D XY = FVector2D(Sm.P.X, Sm.P.Y) + L * Off;
				const double Z = (bDeck && Sm.Land > 0.0f ? FMath::Lerp(Sm.P.Z, GroundAt(XY.X, XY.Y), double(Sm.Land)) : ZAt(XY, bDeck, Sm.P.Z)) + Lift + FMath::Lerp(ZA, ZB, F);
				const FVector3f N = bFace ? FVector3f(FVector(Wb::ToUE(L.X * FaceSign, L.Y * FaceSign, 0.0)).GetSafeNormal()) : (FaceSign < -1.5 ? -Up : Up);
				const FVector2f UV = bFace ? FVector2f(float(Sm.Dist - DistBase), float(FMath::Lerp(ZA, ZB, F))) : bWorldUV ? FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y)) : FVector2f(float(Off), float(Sm.Dist - DistBase));
				Vert(*B, XY, Z, N, UV);
			}
		}
		const uint32 Row = uint32(Cols + 1);
		for (int32 R = 0; R + 1 < S.Num(); ++R)
		{
			for (int32 C = 0; C < Cols; ++C)
			{
				const uint32 A0 = First + uint32(R) * Row + uint32(C), A1 = A0 + 1, B0 = A0 + Row, B1 = B0 + 1;
				Tri(B->I, B->V, A0, B0, A1);
				Tri(B->I, B->V, A1, B0, B1);
			}
		}
		// Up-facing strips: normals from the draped surface itself (a strip in a block keeps the block's: straight up, as
		// the paving and pads under and beside it are lit).
		static const bool bBlockUp = FWbTune::Get().F(TEXT("roads.block_up_normals"), 1.0f) > 0.5f;
		if (!bFace && !(bWorldUV && bBlockUp))
		{
			for (int32 R = 0; R < S.Num(); ++R)
			{
				for (int32 C = 0; C <= Cols; ++C)
				{
					const uint32 Me = First + uint32(R) * Row + uint32(C);
					const uint32 Ra = First + uint32(FMath::Max(R - 1, 0)) * Row + uint32(C), Rb = First + uint32(FMath::Min(R + 1, S.Num() - 1)) * Row + uint32(C);
					const uint32 Ca = First + uint32(R) * Row + uint32(FMath::Max(C - 1, 0)), Cb = First + uint32(R) * Row + uint32(FMath::Min(C + 1, Cols));
					FVector3f N = FVector3f::CrossProduct(B->V[Rb].Position - B->V[Ra].Position, B->V[Cb].Position - B->V[Ca].Position).GetSafeNormal();
					if ((N.Z < 0.0f) != (FaceSign < -1.5)) { N = -N; }   // up, or (FaceSign -2) down: a deck's underside
					B->V[Me].Normal = N.IsNearlyZero() ? (FaceSign < -1.5 ? -Up : Up) : N;
				}
			}
		}
	};
	// The era's street lamp (the kit's), for the town's streets and the motorways' reserve.
	const TCHAR* LampName = Year < 1925 ? TEXT("prop_road_lamp_gas") : Year < 1955 ? TEXT("prop_road_lamp_1930") : Year < 2000 ? TEXT("prop_road_lamp_1960")
		: (Year >= 2030 && FWbAssets::Get().Find(FName(TEXT("prop_road_lamp_2040")))) ? TEXT("prop_road_lamp_2040") : TEXT("prop_road_lamp_led");
	const FName LampId(LampName);
	TArray<FTransform>& Lamps = Out.Lamps;
	Out.LampId = LampId;
	// A motorway (class 5, its surface the generation): two carriageways about a central reserve (docs/core/api.md 24.6).
	const auto Motorway = [&](const TArray<FSample>& S, uint8 Gen, bool bDeck)
	{
#if __has_include("wb/road.h")
		const int32 G = FMath::Clamp(int32(Gen), 0, 3);
		const double R = wb::kMotorwayReserveHalfMm[G] / 1000.0, Strip0 = wb::kMotorwayStripMm / 1000.0, Lane = wb::kMotorwayLaneMm[G] / 1000.0, Shoulder = wb::kMotorwayShoulderMm[G] / 1000.0;
		const int32 Lanes = wb::kMotorwayLanes[G];
#else
		const int32 G = 0; const double R = 2.0, Strip0 = 0.6, Lane = 3.65, Shoulder = 3.3; const int32 Lanes = 2; (void)Gen;
#endif
		const double Out = R + Strip0 + Lanes * Lane + Shoulder;
		FBucket* Road = Bucket(4, 4, Year, EPart::Carriage);
		FBucket* Paint = Bucket(4, 4, Year, EPart::Paint);
		// The reserve: grass with a steel barrier down the middle (1960), then paved with a concrete one.
		if (G == 0) { Strip(Bucket(1, 0, Year, EPart::Verge), S, bDeck, -R, R, 0.0, 0.0, 2, 1.0); }
		else { Strip(Road, S, bDeck, -R, R, 0.0, 0.0, 2, 1.0); }
		if (G == 0)
		{
			for (const double Bs : { -0.3, 0.3 })   // a steel rail each side of the posts: its face toward its carriageway
			{
				Strip(Paint, S, bDeck, Bs, Bs, 0.45, 0.78, 1, Bs > 0.0 ? 1.0 : -1.0);
				Strip(Paint, S, bDeck, Bs, Bs, 0.45, 0.78, 1, Bs > 0.0 ? -1.0 : 1.0);
			}
		}
		else
		{
			FBucket* Concrete = Bucket(3, 3, 1970, EPart::Kerb);
			Strip(Concrete, S, bDeck, -0.30, -0.10, 0.0, 0.85, 1, 1.0);
			Strip(Concrete, S, bDeck, -0.10, 0.10, 0.85, 0.85, 1, 1.0);
			Strip(Concrete, S, bDeck, 0.10, 0.30, 0.85, 0.0, 1, 1.0);
		}
		for (const double Side : { -1.0, 1.0 })
		{
			Strip(Road, S, bDeck, Side * R, Side * Out, 0.0, 0.0, FMath::Max(4, FMath::CeilToInt32((Out - R) / 1.8)), 1.0);
			// Edge lines either side of the lanes, the lanes' dashes between them.
			const auto Solid = [&](double At, double W) { Strip(Paint, S, bDeck, Side * (At - W * 0.5), Side * (At + W * 0.5), 0.008, 0.008, 1, 1.0); };
			Solid(R + Strip0 - 0.1, 0.15);
			Solid(R + Strip0 + Lanes * Lane + 0.1, 0.2);
			if (S.Num() >= 2)
			{
				const double D0 = S[0].Dist, D1 = S.Last().Dist, Dash = 2.0, Period = 9.0;
				for (int32 K = 1; K < Lanes; ++K)
				{
					const double At = Side * (R + Strip0 + K * Lane);
					for (double Start = FMath::FloorToDouble(D0 / Period) * Period; Start < D1; Start += Period)
					{
						const double A0 = FMath::Max(Start, D0), A1 = FMath::Min(Start + Dash, D1);
						if (A1 - A0 < 0.05) { continue; }
						TArray<FSample> DashS = { SampleAt(S, A0), SampleAt(S, A1) };
						Strip(Paint, DashS, bDeck, At - 0.075, At + 0.075, 0.008, 0.008, 1, 1.0);
					}
				}
			}
		}
		// Its furniture by era (2d's sign sheets: roads_materials.py): from 1985 a gantry over each carriageway every 1.6 km
		// with the era's lane sign; before that a sign board on two posts at the verge. Signs face the traffic that reads
		// them (keep left: the left carriageway runs the way the line does). Lighting columns down the reserve from 1985.
		if (S.Num() >= 2)
		{
			const int32 Sheet = Year < 1925 ? 0 : Year < 1950 ? 1 : Year < 1985 ? 2 : Year < 2025 ? 3 : 4;
			// The gantry face (the sheet's widest sign) and a board (its tallest), as rectangles on the 1536 x 1024 sheet.
			static const float Faces[5][4] = { { 24, 208, 468, 162 }, { 543, 174, 451, 181 }, { 34, 98, 810, 355 }, { 36, 131, 719, 292 }, { 40, 273, 693, 188 } };
			static const float Boards[5][4] = { { 579, 566, 375, 383 }, { 1067, 65, 427, 382 }, { 909, 97, 584, 355 }, { 817, 134, 681, 290 }, { 802, 655, 698, 131 } };
			FBucket* Steel = Bucket(0, 0, Year, EPart::Steel);
			FBucket* Face = Bucket(0, uint8(Sheet), Year, EPart::Sign);
			const auto Box = [&](const FVector2D& C, const FVector2D& Al, double HL, double HW, double Z0, double Z1)
			{
				const FVector2D Ac = LeftOf(Al);
				const FVector2D Corner[4] = { C - Al * HL - Ac * HW, C + Al * HL - Ac * HW, C + Al * HL + Ac * HW, C - Al * HL + Ac * HW };
				for (int32 F = 0; F < 4; ++F)
				{
					const FVector2D A = Corner[F], B2 = Corner[(F + 1) % 4];
					TArray<FSample> Fc;
					for (const FVector2D& Q : { A, B2 }) { FSample Fs; Fs.P = FVector(Q, Z1); Fs.D = (B2 - A).GetSafeNormal(); Fs.Dist = FVector2D::DotProduct(Q, Fs.D); Fc.Add(Fs); }
					Strip(Steel, Fc, true, 0.0, 0.0, 0.0, Z0 - Z1, 1, -1.0);
				}
				TArray<FSample> Top;
				for (const double T : { -HL, HL }) { FSample Ts; Ts.P = FVector(C + Al * T, Z1); Ts.D = Al; Ts.Dist = T; Top.Add(Ts); }
				Strip(Steel, Top, true, -HW, HW, 0.0, 0.0, 1, 1.0);
			};
			const auto Panel = [&](const FVector2D& C, const FVector2D& FaceDir, double W, double Z0, const float* Rect)
			{
				// A flat board facing FaceDir, the sheet's rectangle on it (u to the reader's right, v down), steel behind.
				const double H = W * Rect[3] / Rect[2];
				const FVector2D Right(-FaceDir.Y, FaceDir.X);   // the reader looks along -FaceDir: their right
				const FVector3f N = FVector3f(FVector(Wb::ToUE(FaceDir.X, FaceDir.Y, 0.0)).GetSafeNormal());
				const double Z = ZAt(C, false, 0.0) + Z0;
				if (Face)
				{
					const uint32 First = uint32(Face->V.Num());
					const float U0 = Rect[0] / 1536.0f, U1 = (Rect[0] + Rect[2]) / 1536.0f, V0 = Rect[1] / 1024.0f, V1 = (Rect[1] + Rect[3]) / 1024.0f;
					Vert(*Face, C - Right * (W * 0.5), Z + H, N, FVector2f(U0, V0));
					Vert(*Face, C + Right * (W * 0.5), Z + H, N, FVector2f(U1, V0));
					Vert(*Face, C + Right * (W * 0.5), Z, N, FVector2f(U1, V1));
					Vert(*Face, C - Right * (W * 0.5), Z, N, FVector2f(U0, V1));
					Tri(Face->I, Face->V, First, First + 1, First + 2);
					Tri(Face->I, Face->V, First, First + 2, First + 3);
				}
				Box(C - FaceDir * 0.06, Right, W * 0.5, 0.04, Z, Z + H);   // (absolute heights)
				return H;
			};
			const double D0 = S[0].Dist, D1 = S.Last().Dist;
			for (const double Side : { 1.0, -1.0 })
			{
				for (double D = FMath::CeilToDouble((D0 - (Side > 0.0 ? 0.0 : 800.0)) / 1600.0) * 1600.0 + (Side > 0.0 ? 0.0 : 800.0); D < D1; D += 1600.0)
				{
					if (D < D0) { continue; }
					const FSample Sm = SampleAt(S, D);
					const FVector2D C(Sm.P.X, Sm.P.Y), L = LeftOf(Sm.D);
					const FVector2D Toward = Side > 0.0 ? -Sm.D : Sm.D;   // the face looks back at the traffic coming to it
					if (G >= 1)
					{
						const double In = R + 0.4, OutE = Out + 0.8;
						const FVector2D PostA = C + L * (Side * In), PostB = C + L * (Side * OutE);
						const double GA = ZAt(PostA, false, 0.0), GB = ZAt(PostB, false, 0.0), Top = FMath::Max(GA, GB) + 7.0;
						Box(PostA, Sm.D, 0.2, 0.2, GA - 0.3, Top);
						Box(PostB, Sm.D, 0.2, 0.2, GB - 0.3, Top);
						const FVector2D Mid = (PostA + PostB) * 0.5;
						Box(Mid, L, (OutE - In) * 0.5, 0.25, Top - 0.6, Top);
						const double W = FMath::Min((OutE - In) * 0.82, 12.0);
						const float* Rect = Faces[Sheet];
						const double H = W * Rect[3] / Rect[2];
						Panel(Mid + Toward * 0.3, Toward, W, Top - 0.6 - H - ZAt(Mid, false, 0.0) + 0.05, Rect);
					}
					else
					{
						const FVector2D At = C + L * (Side * (Out + 3.0));
						const double W = 4.2;
						const float* Rect = Boards[Sheet];
						const double H = W * Rect[3] / Rect[2];
						for (const double Px : { -1.4, 1.4 })
						{
							const FVector2D Post = At + LeftOf(Toward) * Px;
							const double Gp = ZAt(Post, false, 0.0);
							Box(Post - Toward * 0.1, Toward, 0.06, 0.06, Gp - 0.2, Gp + 1.2 + H);
						}
						Panel(At, Toward, W, 1.2, Rect);
					}
				}
			}
			// Lighting columns down the reserve, the era's lamp back to back.
			if (G >= 1 && FWbAssets::Get().Find(LampId))
			{
				const FVector Origin = WbRail::Origin();
				for (double D = FMath::CeilToDouble(D0 / 45.0) * 45.0; D < D1; D += 45.0)
				{
					const FSample Sm = SampleAt(S, D);
					const double Z = ZAt(FVector2D(Sm.P.X, Sm.P.Y), bDeck, Sm.P.Z) + Lift + (G >= 1 ? 0.85 : 0.0);
					for (const double Side : { 1.0, -1.0 })
					{
						const FVector2D Lft = LeftOf(Sm.D) * Side;
						const FWbRailFrame F = FWbRailFrame::Facing(FVector(Sm.P.X, Sm.P.Y, Z) - Origin, FVector(Lft.X, Lft.Y, 0.0), FVector::UpVector);
						Lamps.Add(F.ToUE());
					}
				}
			}
		}
	};
	// A bridge's deck under its road: a slab with a fascia and an underside, parapets (stone before 1930, concrete after),
	// and piers where the deck stands more than 2 m over the land.
	const auto Deck = [&](const TArray<FSample>& S, double Half)
	{
		const bool bStone = Year < 1930;
		FBucket* Wall = Bucket(2, bStone ? 2 : 3, bStone ? 1900 : 1970, EPart::Kerb);
		const double Edge = Half + 0.45, Thick = 0.9;
		for (const double Side : { -1.0, 1.0 })
		{
			// the parapet: road face, top, outer face down past the slab (its fascia)
			Strip(Wall, S, true, Side * (Half + 0.1), Side * (Half + 0.1), 0.0, 1.05, 1, -Side);
			Strip(Wall, S, true, Side * (Half + 0.1), Side * Edge, 1.05, 1.05, 1, Side);
			Strip(Wall, S, true, Side * Edge, Side * Edge, 1.05, -Thick, 2, Side);
		}
		Strip(Wall, S, true, -Edge, Edge, -Thick, -Thick, 2, -2.0);
		// Piers: about every 18 m of deck where the land is well below it.
		if (S.Num() < 2) { return; }
		const double D0 = S[0].Dist, D1 = S.Last().Dist;
		for (double D = FMath::CeilToDouble((D0 + 6.0) / 18.0) * 18.0; D < D1 - 6.0; D += 18.0)
		{
			const FSample Sm = SampleAt(S, D);
			const double Land = GroundAt(Sm.P.X, Sm.P.Y);
			if (Sm.P.Z - Land < 2.0) { continue; }
			const FVector2D C(Sm.P.X, Sm.P.Y), Al = Sm.D, Ac = LeftOf(Sm.D);
			const double HL = 0.7, HW = Edge * 0.7, Top = Sm.P.Z - Thick, Bottom = Land - 0.5;
			// four faces as short vertical strips (two samples each)
			const FVector2D Corner[4] = { C - Al * HL - Ac * HW, C + Al * HL - Ac * HW, C + Al * HL + Ac * HW, C - Al * HL + Ac * HW };
			for (int32 F = 0; F < 4; ++F)
			{
				const FVector2D A = Corner[F], B2 = Corner[(F + 1) % 4];
				TArray<FSample> Face;
				for (const FVector2D& Q : { A, B2 }) { FSample Fs; Fs.P = FVector(Q, Top); Fs.D = (B2 - A).GetSafeNormal(); Fs.Dist = FVector2D::DotProduct(Q, Fs.D); Face.Add(Fs); }
				// outward is to the right of the walk (the corners go anticlockwise)
				Strip(Wall, Face, true, 0.0, 0.0, 0.0, Bottom - Top, 3, -1.0);
			}
		}
	};
	// joins: where a road rises over a level crossing it stands off the land; a face down from its edge (Off, from Top above
	// the road) along the stretches that rise, and across the end of a raised footway (from Cap to Off) where it stops there.
	const auto RiseSkirt = [&](FBucket* B, const TArray<FSample>& Src, double Off, double Top, double FaceSign, double Cap, bool bCaps)
	{
		if (!B || In.Crossings.Num() == 0) { return; }
		TArray<FSample> Run;
		const auto Flush = [&](bool bEndA, bool bEndB)
		{
			if (Run.Num() >= 2)
			{
				Strip(B, Run, false, Off, Off, Top, -0.9, 1, FaceSign);
				for (int32 End = 0; End < 2 && bCaps; ++End)
				{
					if (!(End == 0 ? bEndA : bEndB)) { continue; }
					const FSample& E = End == 0 ? Run[0] : Run.Last();
					const FVector2D L = LeftOf(E.D);
					TArray<FSample> Across;
					for (const double O : { Cap, Off }) { FSample Q; Q.P = FVector(FVector2D(E.P) + L * O, E.P.Z); Q.D = L * (Off > Cap ? 1.0 : -1.0); Q.Dist = O; Across.Add(Q); }
					// (the face looks back along the line at the run's start, on along it at its end)
					Strip(B, Across, false, 0.0, 0.0, Top, -0.9, 1, (End == 0) == (Off > Cap) ? 1.0 : -1.0);
				}
			}
			Run.Reset();
		};
		bool bOpenA = false;
		for (int32 K = 0; K < Src.Num(); ++K)
		{
			const FSample& Sm = Src[K];
			const bool bUp = RiseAt(Sm.P.X, Sm.P.Y) > 0.0;
			if (!bUp) { if (Run.Num() > 0) { Flush(bOpenA, false); } continue; }
			if (Run.Num() == 0) { bOpenA = K == 0; }
			Run.Add(Sm);
		}
		Flush(bOpenA, true);
	};
	// night5 roads look: a line's samples moved sideways by a slow wobble (by the distance along it), for the snow's edges.
	const auto SnowWobble = [](const TArray<FSample>& S, double Amp, double Seed)
	{
		TArray<FSample> W = S;
		for (FSample& Sm : W)
		{
			const double D = Sm.Dist + Sm.P.X * 0.013 + Sm.P.Y * 0.017;
			const double J = Amp * (0.65 * FMath::Sin(D * 0.71 + Seed * 1.3) + 0.35 * FMath::Sin(D * 1.37 + Seed * 2.9 + 1.0));
			const FVector2D L = LeftOf(Sm.D) * J;
			Sm.P.X += L.X; Sm.P.Y += L.Y;
		}
		return W;
	};
	// Both sides of a cross-section along a line (or a corner's polyline, Side +1 only).
	const auto Sides = [&](const TArray<FSample>& S, uint8 Cls, uint8 Surface, bool bTown, bool bDeck, bool bCarriage)
	{
		if (Cls >= 5) { Motorway(S, Surface, bDeck); return; }
		if (bDeck && bCarriage) { Deck(S, ProfileOf(Cls, Surface, Year, false).Half); }
		const FProfile P = ProfileOf(Cls, Surface, Year, bTown && !bDeck);
		if (bCarriage && !(Hide & 4))
		{
			const int32 Cols = FMath::Max(2, FMath::CeilToInt32(P.Half * 2.0 / 1.6));
			if (LineMatCls != 0) { Strip(Bucket(LineMatCls, LineMatSurface, Year, EPart::Carriage), S, bDeck, -P.Half, P.Half, 0.0, 0.0, Cols, 1.0, true); }
			else { Strip(Bucket(Cls, Surface, Year, EPart::Carriage), S, bDeck, -P.Half, P.Half, 0.0, 0.0, Cols, 1.0); }
			// night5 roads look: an unpaved country lane in snow is two
			// wheel tracks with packed snow along its crown (shown only while snow lies: EPart::Snow).
			if (!bDeck && !bTown && Cls <= 2 && MarksOf(Cls, Surface, Year, false).Dash <= 0.0 && P.Half >= 1.4)
			{
				const TArray<FSample> W = SnowWobble(S, 0.12, 1.0);
				Strip(Bucket(Cls, Surface, Year, EPart::Snow), W, false, -0.38, 0.0, 0.012, 0.035, 1, 1.0);
				Strip(Bucket(Cls, Surface, Year, EPart::Snow), W, false, 0.0, 0.38, 0.035, 0.012, 1, 1.0);
			}
			// The paint: dashes down the middle, cut where the dash pattern (by distance along the road) says, and edge lines.
			const FMarks M = MarksOf(Cls, Surface, Year, bTown);
			FBucket* PB = (M.Dash > 0.0 || M.bEdges) ? Bucket(Cls, Surface, Year, EPart::Paint) : nullptr;
			if (PB && S.Num() >= 2)
			{
				const double D0 = S[0].Dist, D1 = S.Last().Dist;
				constexpr double PaintZ = 0.008;
				if (M.Dash > 0.0)
				{
					const double Period = M.Dash + M.Gap;
					for (double Start = FMath::FloorToDouble(D0 / Period) * Period; Start < D1; Start += Period)
					{
						const double A0 = FMath::Max(Start, D0), A1 = FMath::Min(Start + M.Dash, D1);
						if (A1 - A0 < 0.05) { continue; }
						TArray<FSample> Dash;
						for (double Dd = A0; Dd < A1; Dd += 1.0) { Dash.Add(SampleAt(S, Dd)); }
						Dash.Add(SampleAt(S, A1));
						Strip(PB, Dash, bDeck, -M.Width * 0.5, M.Width * 0.5, PaintZ, PaintZ, 1, 1.0);
					}
				}
				if (M.bEdges)
				{
					for (const double Side : { -1.0, 1.0 })
					{
						const double Mid = Side * (P.Half - 0.25);
						Strip(PB, S, bDeck, Mid - M.Width * 0.5, Mid + M.Width * 0.5, PaintZ, PaintZ, 1, 1.0);
					}
				}
			}
		}
		for (const double Side : { -1.0, 1.0 })
		{
			// roads-engine: in a town, no kerb and footway where the tile beside is road too (a paved square, a block of
			// streets): only the stretches with land beside them have one.
			TArray<TArray<FSample>> Runs;
			if (bTown && !bDeck && In.RW > 0)
			{
				TArray<FSample>* Cur = nullptr;
				for (const FSample& Sm : S)
				{
					const FVector2D C(Sm.P.X, Sm.P.Y);
					const FVector2D B = C + LeftOf(Sm.D) * Side * (P.Half + 2.0);
					const int32 CX = FMath::FloorToInt32(C.X / 8.0), CY = FMath::FloorToInt32(C.Y / 8.0);
					const int32 BX = FMath::FloorToInt32(B.X / 8.0), BY = FMath::FloorToInt32(B.Y / 8.0);
					// Road beside (another street, or a block of road; not the next step of this street's own staircase), or no
					// building near this stretch.
					// joins: and none over a level crossing (it stops where the road starts to rise; the carriageway alone climbs).
					const bool bOpen = ((BX != CX || BY != CY) && In.RoadTile(BX, BY) && (!In.ChordTile(BX, BY) || In.BlockTile(BX, BY))) || !In.TownTile(CX, CY)
						|| RiseAt(Sm.P.X, Sm.P.Y) > 0.0;
					if (bOpen) { if (Cur && Cur->Num() < 2) { Runs.Pop(); } Cur = nullptr; continue; }
					if (!Cur) { Cur = &Runs.AddDefaulted_GetRef(); }
					Cur->Add(Sm);
				}
				if (Runs.Num() > 0 && Runs.Last().Num() < 2) { Runs.Pop(); }
				// No stub of footway: a stretch shorter than 6 m (a lone building's corner) keeps the plain verge.
				Runs.RemoveAll([](const TArray<FSample>& R) { return R.Num() < 2 || R.Last().Dist - R[0].Dist < 6.0; });
			}
			else { Runs.Add(S); }
			for (const TArray<FSample>& R : Runs)
			{
			if (Hide & 8) { break; }
			double At = P.Half;
			if (P.Hard > 0.0)
			{
				Strip(Bucket(Cls, Surface, Year, EPart::Hard), R, bDeck, Side * At, Side * (At + P.Hard), 0.0, 0.0, 1, Side);
				At += P.Hard;
			}
			if (P.Kerb > 0.0)
			{
				FBucket* KB = Bucket(Cls, Surface, Year, EPart::Kerb);
				Strip(KB, R, bDeck, Side * At, Side * At, 0.0, P.KerbH, 1, -Side);            // its face, toward the road
				Strip(KB, R, bDeck, Side * At, Side * (At + P.Kerb), P.KerbH, P.KerbH, 1, Side);
				At += P.Kerb;
			}
			if (P.Foot > 0.0)
			{
				FBucket* FB = Bucket(Cls, Surface, Year, EPart::Foot);
				Strip(FB, R, bDeck, Side * At, Side * (At + P.Foot), P.KerbH, P.KerbH, FMath::Max(1, FMath::CeilToInt32(P.Foot / 1.5)), Side);
				// A short skirt down to the land at its back, so no gap shows under a raised footway.
				Strip(FB, R, bDeck, Side * (At + P.Foot), Side * (At + P.Foot + 0.05), P.KerbH, -0.25, 1, Side);
				if (!bDeck) { RiseSkirt(FB, R, Side * (At + P.Foot + 0.05), P.KerbH, Side, Side * P.Half, true); }
			}
			// night5 roads look (snow): the plough's bank along the edge, shown only while snow lies (EPart::Snow): over the verge
			// in the country, in the gutter against the kerb in town. Its inner edge wanders a little, as a plough leaves it.
			if (bCarriage && !bDeck && In.Crossings.Num() == 0 && R.Num() >= 2)
			{
				FBucket* SB = Bucket(Cls, Surface, Year, EPart::Snow);
				const TArray<FSample> W = SnowWobble(R, 0.16, Side);
				const double H0 = P.Half;
				if (P.Kerb > 0.0 || P.bLevelFoot)
				{
					const double Top = P.KerbH + 0.03;
					Strip(SB, W, false, Side * (H0 - 0.55), Side * (H0 - 0.2), 0.012, Top * 0.7, 1, Side);
					Strip(SB, W, false, Side * (H0 - 0.2), Side * (H0 + P.Kerb * 0.5), Top * 0.7, Top, 1, Side);
				}
				else
				{
					const double E = H0 + P.Hard;
					Strip(SB, W, false, Side * (E - 0.5), Side * (E + 0.1), 0.012, 0.16, 1, Side);
					Strip(SB, W, false, Side * (E + 0.1), Side * (E + 0.7), 0.16, 0.12, 1, Side);
					Strip(SB, W, false, Side * (E + 0.7), Side * (E + 1.5), 0.12, -0.03, 1, Side);
				}
			}
			}
			// joins: the carriageway's own edge, where it rises over a level crossing (under a footway it is hidden).
			if (bCarriage && !bDeck) { RiseSkirt(P.Hard > 0.0 ? Bucket(Cls, Surface, Year, EPart::Hard) : Bucket(Cls, Surface, Year, EPart::Carriage), S, Side * (P.Half + P.Hard), 0.0, Side, 0.0, false); }
		}
	};
	// roads-engine: the town's blocks of road paved edge to edge, 7 cm under the runs and pads (3 cm fought for depth at 300 m).
	// In the material the chunk's town runs mostly have (the tile's own surface could be setts among tarmac runs: a tan
	// patchwork, and where a pad met it the two fought for depth in other materials; in one material and one mapping a fight
	// does not show).
	uint8 BlockCls = 0, BlockSurface = 0;
	{
		TMap<uint16, double> Length;
		for (const FLine& L : In.Lines) { if (L.bTown && !L.bDeck && L.Cls < 5 && L.S.Num() >= 2) { Length.FindOrAdd(uint16(L.Cls) << 8 | L.Surface) += L.S.Last().Dist - L.S[0].Dist; } }
		double Best = -1.0;
		for (const TPair<uint16, double>& P : Length) { if (P.Value > Best) { Best = P.Value; BlockCls = uint8(P.Key >> 8); BlockSurface = uint8(P.Key & 0xFF); } }
	}
	// joins (2026-11-16): 2.5 cm under them (it was 7 cm: one centimetre over the land, and on a slope the terrain's own
	// triangles stood above it in patches: grass through the paving of a town's squares). In a block the runs and pads take
	// the block's material, mapping and normals, so the 2.5 cm between them does not show as a fight.
	constexpr double BlockDrop = 0.025;
	for (const FBlock& Bl : In.Blocks)
	{
		FBucket* B = BlockCls != 0 ? Bucket(BlockCls, BlockSurface, Year, EPart::Carriage) : Bucket(Bl.Cls, Bl.Surface, Year, EPart::Carriage);
		if (!B || (Hide & 2)) { continue; }
		constexpr int32 N = 4;
		const uint32 First = uint32(B->V.Num());
		for (int32 J = 0; J <= N; ++J)
		{
			for (int32 I = 0; I <= N; ++I)
			{
				const FVector2D XY = Bl.Min + FVector2D(I, J) * (8.0 / N);
				Vert(*B, XY, GroundAt(XY.X, XY.Y) + Lift - BlockDrop, Up, FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y)));
			}
		}
		for (int32 J = 0; J < N; ++J)
		{
			for (int32 I = 0; I < N; ++I)
			{
				const uint32 V00 = First + uint32(J * (N + 1) + I), V10 = V00 + 1, V01 = V00 + uint32(N + 1), V11 = V01 + 1;
				Tri(B->I, B->V, V00, V10, V11);
				Tri(B->I, B->V, V00, V11, V01);
			}
		}
	}
	// The block tiles, to find the town lines that run through one (their carriageway then takes the block's look).
	TSet<int64> BlockTiles;
	for (const FBlock& Bl : In.Blocks) { BlockTiles.Add((int64(FMath::FloorToInt32(Bl.Min.Y / 8.0 + 0.5)) << 32) ^ int64(uint32(FMath::FloorToInt32(Bl.Min.X / 8.0 + 0.5)))); }
	const auto InBlock = [&BlockTiles](const FVector2D& XY) { return BlockTiles.Contains((int64(FMath::FloorToInt32(XY.Y / 8.0)) << 32) ^ int64(uint32(FMath::FloorToInt32(XY.X / 8.0)))); };
	static const bool bOneLook = FWbTune::Get().F(TEXT("roads.block_one_look"), 1.0f) > 0.5f;   // (read once: Geometry runs on workers)
	// night5 roads look: a roundabout takes the 24 m square round its junction tile; the runs on its arm tiles stop at the
	// square's edge (the roundabout draws the arms' flare into the ring).
	TArray<FLine> CutLines;
	const TArray<FLine>* LinesP = &In.Lines;
	if (In.Rounds.Num() > 0)
	{
		static constexpr double Sq = 12.0;
		const auto Inside = [&In](const FVector& P) { for (const FRound& R : In.Rounds) { if (FMath::Abs(P.X - R.Centre.X) < Sq - 1e-3 && FMath::Abs(P.Y - R.Centre.Y) < Sq - 1e-3) { return true; } } return false; };
		const auto Cross = [&Inside](const FSample& A, const FSample& B)
		{
			// The point between A (outside) and B (inside), or the other way, where the square's edge is.
			const bool bAIn = Inside(A.P);
			double Lo = 0.0, Hi = 1.0;
			for (int32 K = 0; K < 24; ++K) { const double M = 0.5 * (Lo + Hi); if (Inside(FMath::Lerp(A.P, B.P, M)) == bAIn) { Lo = M; } else { Hi = M; } }
			const double F = 0.5 * (Lo + Hi);
			FSample R = A;
			R.P = FMath::Lerp(A.P, B.P, F); R.D = (A.D * (1.0 - F) + B.D * F).GetSafeNormal(); R.Dist = FMath::Lerp(A.Dist, B.Dist, F); R.Grow = FMath::Lerp(A.Grow, B.Grow, float(F));
			return R;
		};
		for (const FLine& L : In.Lines)
		{
			bool bAny = false;
			for (const FSample& Sm : L.S) { if (Inside(Sm.P)) { bAny = true; break; } }
			if (!bAny || L.Cls >= 5 || L.bDeck) { CutLines.Add(L); continue; }
			FLine Cur = L; Cur.S.Reset();
			bool bFirst = true;
			for (int32 K = 0; K < L.S.Num(); ++K)
			{
				const bool bIn = Inside(L.S[K].P);
				if (!bIn)
				{
					if (Cur.S.Num() == 0 && K > 0) { Cur.S.Add(Cross(L.S[K - 1], L.S[K])); }
					Cur.S.Add(L.S[K]);
					continue;
				}
				if (Cur.S.Num() > 0)
				{
					Cur.S.Add(Cross(L.S[K - 1], L.S[K]));
					if (!bFirst || Cur.S[0].Dist > L.S[0].Dist) { Cur.NextCls[0] = 0; }
					Cur.NextCls[1] = 0;
					if (Cur.S.Num() >= 2 && Cur.S.Last().Dist - Cur.S[0].Dist > 0.05) { CutLines.Add(Cur); }
					Cur.S.Reset(); Cur.NextCls[0] = L.NextCls[0]; Cur.NextCls[1] = L.NextCls[1];
					bFirst = false;
				}
			}
			if (Cur.S.Num() >= 2 && Cur.S.Last().Dist - Cur.S[0].Dist > 0.05)
			{
				if (Cur.S[0].Dist > L.S[0].Dist) { Cur.NextCls[0] = 0; }
				CutLines.Add(Cur);
			}
		}
		LinesP = &CutLines;
	}
	for (const FLine& L : *LinesP)
	{
		bool bThrough = false;
		if (bOneLook && BlockCls != 0 && L.bTown && !L.bDeck && L.Cls < 5)
		{
			for (const FSample& Sm : L.S) { if (InBlock(FVector2D(Sm.P.X, Sm.P.Y))) { bThrough = true; break; } }
		}
		LineMatCls = bThrough ? BlockCls : 0;
		LineMatSurface = bThrough ? BlockSurface : 0;
		GrowHalf = 0.0;
		TArray<FSample> Own;   // joins: the line's samples with their widths eased, when it meets another kind of road
		const TArray<FSample>* LS = &L.S;
		if ((L.NextCls[0] != 0 || L.NextCls[1] != 0) && L.Cls >= 5 && L.S.Num() >= 2)
		{
			// joins (2026-11-16): a motorway that ends on a lesser road narrows to that road's width over its last 80 m (its
			// carriageways, reserve and barriers drawn in toward the middle) instead of ending square, 33 m wide, in a town.
			Own = L.S;
			LS = &Own;
#if __has_include("wb/road.h")
			const int32 G = FMath::Clamp(int32(L.Surface), 0, 3);
			const double MOut = (wb::kMotorwayReserveHalfMm[G] + wb::kMotorwayStripMm + wb::kMotorwayLanes[G] * wb::kMotorwayLaneMm[G] + wb::kMotorwayShoulderMm[G]) / 1000.0;
#else
			const double MOut = 16.0;
#endif
			const double D0 = Own[0].Dist, D1 = Own.Last().Dist, Ease = FMath::Min(80.0, (D1 - D0) * 0.45);
			for (int32 End = 0; End < 2; ++End)
			{
				if (L.NextCls[End] == 0 || L.NextCls[End] >= 5 || Ease < 1.0) { continue; }
				const double Gap = ProfileOf(L.NextCls[End], L.NextSurface[End], Year, false).Half - MOut;
				for (FSample& Sm : Own)
				{
					const double From = End == 0 ? Sm.Dist - D0 : D1 - Sm.Dist;
					if (From < Ease) { Sm.Grow += float(Gap * (1.0 - FMath::SmoothStep(0.0, Ease, From))); }
				}
				GrowHalf = MOut;
			}
		}
		if ((L.NextCls[0] != 0 || L.NextCls[1] != 0) && L.Cls < 5 && L.S.Num() >= 2)
		{
			// joins (2026-11-16): where it meets a road of another width end to end, both ease to the mean of the two over the last
			// metres (up to 10 m, under half the line), instead of a step in the carriageway, kerbs and footways.
			Own = L.S;
			LS = &Own;
			const double H = ProfileOf(L.Cls, L.Surface, Year, false).Half;
			const double D0 = Own[0].Dist, D1 = Own.Last().Dist, Ease = FMath::Min(10.0, (D1 - D0) * 0.45);
			for (int32 End = 0; End < 2; ++End)
			{
				if (L.NextCls[End] == 0 || L.NextCls[End] >= 5 || Ease < 1.0) { continue; }
				const double Gap = 0.5 * (ProfileOf(L.NextCls[End], L.NextSurface[End], Year, false).Half - H);
				if (FMath::Abs(Gap) < 0.02) { continue; }
				for (FSample& Sm : Own)
				{
					const double From = End == 0 ? Sm.Dist - D0 : D1 - Sm.Dist;
					if (From < Ease) { Sm.Grow += float(Gap * (1.0 - FMath::SmoothStep(0.0, Ease, From))); }
				}
				GrowHalf = H;
			}
		}
		if (L.bDeck && (*LS).Num() >= 2)
		{
			// joins (2026-11-16): a deck's ends come down onto the road on the bank. The core's deck heights are eased over its
			// grade changes by an average that stops at the ends, so a deck began some 20 cm over the bank (more where the bank
			// is made ground), and the ground showed under its lip between the road and the bridge.
			TArray<FSample> E = (*LS);
			const double D0 = E[0].Dist, D1 = E.Last().Dist;
			const double Ease = FMath::Min(8.0, (D1 - D0) * 0.4);
			const double Z0 = GroundAt(E[0].P.X, E[0].P.Y), Z1 = GroundAt(E.Last().P.X, E.Last().P.Y);
			const bool bEase0 = FMath::Abs(Z0 - E[0].P.Z) < 1.5, bEase1 = FMath::Abs(Z1 - E.Last().P.Z) < 1.5;
			for (FSample& Sm : E)
			{
				// (and across its width it follows the land as the road on the bank does, where it meets it: no crack on a cross slope)
				if (bEase0 && Sm.Dist - D0 < Ease) { const double W = FMath::SmoothStep(0.0, Ease, Sm.Dist - D0); Sm.P.Z = FMath::Lerp(Z0, Sm.P.Z, W); Sm.Land = FMath::Max(Sm.Land, float(1.0 - W)); }
				if (bEase1 && D1 - Sm.Dist < Ease) { const double W = FMath::SmoothStep(0.0, Ease, D1 - Sm.Dist); Sm.P.Z = FMath::Lerp(Z1, Sm.P.Z, W); Sm.Land = FMath::Max(Sm.Land, float(1.0 - W)); }
			}
			Sides(E, L.Cls, L.Surface, L.bTown, true, true);
			continue;
		}
		if (In.Crossings.Num() == 0 || L.Cls >= 5) { Sides((*LS), L.Cls, L.Surface, L.bTown, L.bDeck, true); continue; }
		// joins: over a level crossing the road climbs to the rail tops and back within a few metres; samples every half
		// metre there (the line has one every 2 m), and a face down to the land along its outer edges where it stands up.
		TArray<FSample> Dense;
		Dense.Reserve((*LS).Num() * 2);
		bool bRises = false;
		for (int32 K = 0; K < (*LS).Num(); ++K)
		{
			Dense.Add((*LS)[K]);
			if (K + 1 >= (*LS).Num()) { break; }
			const FSample& A = (*LS)[K];
			const FSample& B = (*LS)[K + 1];
			const FVector Mid = (A.P + B.P) * 0.5;
			if (RiseAt(A.P.X, A.P.Y) <= 0.0 && RiseAt(B.P.X, B.P.Y) <= 0.0 && RiseAt(Mid.X, Mid.Y) <= 0.0) { continue; }
			bRises = true;
			const int32 N = FMath::CeilToInt32(FVector2D::Distance(FVector2D(A.P), FVector2D(B.P)) / 0.5);
			for (int32 J = 1; J < N; ++J)
			{
				const double F = double(J) / N;
				FSample Sm;
				Sm.P = FMath::Lerp(A.P, B.P, F);
				Sm.D = (A.D * (1.0 - F) + B.D * F).GetSafeNormal();
				Sm.Dist = FMath::Lerp(A.Dist, B.Dist, F);
				Sm.Grow = FMath::Lerp(A.Grow, B.Grow, float(F));
				Dense.Add(Sm);
			}
		}
		Sides(Dense, L.Cls, L.Surface, L.bTown, L.bDeck, true);
		(void)bRises;
	}
	LineMatCls = 0;
	LineMatSurface = 0;
	// Slip-road links: a lane's width of the motorway's surface along the eased lane, an edge line either side.
	for (const FLink& K : In.Links)
	{
		const FVector2D D = (K.B - K.A).GetSafeNormal();
		const double Len = FVector2D::Distance(K.A, K.B);
		if (Len < 1.0) { continue; }
		const int32 N = FMath::Max(2, FMath::CeilToInt32(Len / 2.0));
		TArray<FSample> S;
		for (int32 I = 0; I <= N; ++I)
		{
			const double F = double(I) / N, Smooth = F * F * (3.0 - 2.0 * F);
			FSample Sm;
			Sm.P = FVector(K.A + D * (Len * F) + LeftOf(D) * FMath::Lerp(K.LaneA, K.LaneB, Smooth), 0.0);
			Sm.D = D;
			Sm.Dist = Len * F;
			S.Add(Sm);
		}
		const uint8 C = K.Cls >= 5 ? 4 : K.Cls, Sf = K.Cls >= 5 ? 4 : K.Surface;   // a motorway's links in its own tarmac
		Strip(Bucket(C, Sf, Year, EPart::Carriage), S, false, -1.9, 1.9, 0.0, 0.0, 2, 1.0);
		FBucket* PB = Bucket(C, Sf, Year, EPart::Paint);
		for (const double Side : { -1.0, 1.0 }) { Strip(PB, S, false, Side * 1.75 - 0.06, Side * 1.75 + 0.06, 0.008, 0.008, 1, 1.0); }
	}
	// Street lamps along the town's runs (the kit's lamp of the era), every 26 m by the distance along the road, the
	// sides taking turns, on the footway half a metre in from the kerb; none within a few metres of a run's ends.
	if (FWbAssets::Get().Find(LampId))
	{
		const FVector Origin = WbRail::Origin();
		for (const FLine& L : *LinesP)
		{
			if (!L.bTown || L.bDeck || L.S.Num() < 2) { continue; }
			const FProfile P = ProfileOf(L.Cls, L.Surface, Year, true);
			if (P.Kerb <= 0.0 && !P.bLevelFoot) { continue; }
			const double D0 = L.S[0].Dist + 4.0, D1 = L.S.Last().Dist - 4.0;
			constexpr double Every = 26.0;
			for (double D = FMath::CeilToDouble(D0 / Every) * Every; D <= D1; D += Every)
			{
				const FSample Sm = SampleAt(L.S, D);
				const double Side = (int64(FMath::RoundToDouble(D / Every)) & 1) ? 1.0 : -1.0;
				const FVector2D Left = LeftOf(Sm.D);
				const FVector2D XY = FVector2D(Sm.P.X, Sm.P.Y) + Left * Side * (P.Half + P.Kerb + 0.45);
				{
					const FVector2D B = FVector2D(Sm.P.X, Sm.P.Y) + Left * Side * (P.Half + 2.0);
					const int32 BX = FMath::FloorToInt32(B.X / 8.0), BY = FMath::FloorToInt32(B.Y / 8.0);
					const int32 CX = FMath::FloorToInt32(Sm.P.X / 8.0), CY = FMath::FloorToInt32(Sm.P.Y / 8.0);
					if (((BX != CX || BY != CY) && In.RoadTile(BX, BY) && (!In.ChordTile(BX, BY) || In.BlockTile(BX, BY))) || !In.TownTile(CX, CY)) { continue; }   // (as the footway: FootRuns)
				}
				const double Z = GroundAt(XY.X, XY.Y) + Lift + P.KerbH;
				// Facing the road (the kit's lamp spots face the road with their -Y).
				const FWbRailFrame F = FWbRailFrame::Facing(FVector(XY.X, XY.Y, Z) - Origin, FVector(-Left.X * Side, -Left.Y * Side, 0.0), FVector::UpVector);
				Lamps.Add(F.ToUE());
			}
		}
	}
	// Junctions: one pad, its outline round the arms' kerbs with a rounded corner between each two.
	for (const FJunction& J : In.Junctions)
	{
		if (J.Arms.Num() < 2 || J.Kind == 3) { continue; }   // (night5: a roundabout is drawn as one, below)
		TArray<FArm> Arms = J.Arms;
		Arms.Sort([](const FArm& A, const FArm& B) { return FMath::Atan2(A.Out.Y, A.Out.X) < FMath::Atan2(B.Out.Y, B.Out.X); });
		const FArm& Lead = Arms[0];
		const FProfile Pad = ProfileOf(Lead.Cls, Lead.Surface, Year, J.bTown);
		TArray<FVector2D> Outline;
		struct FCorner { TArray<FVector2D> Pts; uint8 Cls, Surface; };
		TArray<FCorner> Corners;
		for (int32 A = 0; A < Arms.Num(); ++A)
		{
			const FArm& Ai = Arms[A];
			const FArm& Aj = Arms[(A + 1) % Arms.Num()];
			const double Hi = ProfileOf(Ai.Cls, Ai.Surface, Year, J.bTown).Half, Hj = ProfileOf(Aj.Cls, Aj.Surface, Year, J.bTown).Half;
			// Arm i's mouth (right side, then left side as seen leaving), then its left edge in to the corner and round.
			Outline.Add(Ai.P - LeftOf(Ai.Out) * Hi);
			const FVector2D Pa = Ai.P + LeftOf(Ai.Out) * Hi;
			const FVector2D Pb = Aj.P - LeftOf(Aj.Out) * Hj;
			FCorner Corner;
			Corner.Cls = Ai.Cls; Corner.Surface = Ai.Surface;
			Corner.Pts.Add(Pa);
			// The two kerb lines, from the mouths inward: where they meet, a fillet of the corner's radius. Where the tile beyond
			// the corner is road too (a paved square, a grid of junctions) the pad runs out to the tile's corner instead.
			const FVector2D Da = -Ai.Out, Db = -Aj.Out;
			const double Den = Da.X * Db.Y - Da.Y * Db.X;
			const FVector2D Bis = (Ai.Out + Aj.Out);
			int32 CornerOct = -1;
			if (Bis.SizeSquared() > 0.01) { CornerOct = (FMath::RoundToInt32(FMath::Atan2(Bis.Y, Bis.X) / (UE_DOUBLE_PI / 4.0)) % 8 + 8) % 8; }
			const bool bOpenCorner = CornerOct >= 0 && (CornerOct & 1) == 1 && (J.RoadAround & (1u << CornerOct)) != 0;
			if (bOpenCorner)
			{
				static const double OX[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, OY[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
				Corner.Pts.Add(J.Centre + FVector2D(OX[CornerOct], OY[CornerOct]) * 4.0);
			}
			else if (FMath::Abs(Den) > 1e-3)
			{
				const FVector2D W = Pb - Pa;
				const double T = (W.X * Db.Y - W.Y * Db.X) / Den;
				const double U = (W.X * Da.Y - W.Y * Da.X) / Den;
				if (T > 0.0 && U > 0.0)
				{
					const FVector2D C = Pa + Da * T;
					const FVector2D Ua = (Pa - C).GetSafeNormal(), Ub = (Pb - C).GetSafeNormal();
					const double Phi = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(Ua, Ub), -1.0, 1.0));
					double R = Phi < UE_DOUBLE_PI * 0.95 ? (J.bTown ? 4.5 : 8.0) : 0.0;
					double Tan = R > 0.0 ? R / FMath::Tan(Phi * 0.5) : 0.0;
					const double Room = FMath::Min(FVector2D::Distance(C, Pa), FVector2D::Distance(C, Pb));
					if (Tan > Room) { Tan = Room; R = Tan * FMath::Tan(Phi * 0.5); }
					if (R > 0.05)
					{
						const FVector2D Ta = C + Ua * Tan, Tb = C + Ub * Tan;
						const FVector2D Centre = C + (Ua + Ub).GetSafeNormal() * (R / FMath::Sin(Phi * 0.5));
						const FVector2D V0 = (Ta - Centre).GetSafeNormal(), V1 = (Tb - Centre).GetSafeNormal();
						double Sweep = FMath::Atan2(V0.X * V1.Y - V0.Y * V1.X, FVector2D::DotProduct(V0, V1));
						const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Abs(Sweep) * R / 0.5), 2, 24);
						for (int32 K = 0; K <= N; ++K) { Corner.Pts.Add(Centre + V0.GetRotated(FMath::RadiansToDegrees(Sweep * K / N)) * R); }
					}
					else { Corner.Pts.Add(C); }
				}
			}
			Corner.Pts.Add(Pb);
			for (const FVector2D& Q : Corner.Pts) { Outline.Add(Q); }
			Corners.Add(MoveTemp(Corner));
		}
		// The pad: rings from the middle out to the outline (draped on the land), as a fan.
		// In a block of road the pad takes the block's material too (one paved square, not a patchwork).
		bool bPadInBlock = false;
		for (int32 K = 1; K < 8; K += 2) { const uint32 Q = (1u << K) | (1u << (K - 1)) | (1u << ((K + 1) % 8)); if ((J.RoadAround & Q) == Q) { bPadInBlock = true; } }
		const bool bBlockMat = (bPadInBlock || (bOneLook && InBlock(J.Centre))) && J.bTown && BlockCls != 0 && Lead.Cls < 5;
		if (FBucket* B = (Hide & 1) ? nullptr : Bucket(bBlockMat ? BlockCls : Lead.Cls, bBlockMat ? BlockSurface : Lead.Surface, Year, EPart::Carriage))
		{
			// roads-engine (the jitter): fine enough to follow the land (a sparse fan cut under it between its corners, and the
			// two fought for depth as the camera moved): the outline's long edges split to 2 m, rings about 2 m apart (at most five: perf-cpu saw the render thread work harder at 1.5 m and eight).
			{
				TArray<FVector2D> Fine;
				for (int32 K = 0; K < Outline.Num(); ++K)
				{
					const FVector2D A = Outline[K], B2 = Outline[(K + 1) % Outline.Num()];
					const int32 Parts = FMath::Clamp(FMath::CeilToInt32(FVector2D::Distance(A, B2) / 2.0), 1, 12);
					for (int32 P = 0; P < Parts; ++P) { Fine.Add(FMath::Lerp(A, B2, double(P) / Parts)); }
				}
				Outline = MoveTemp(Fine);
			}
			double Far = 0.0;
			for (const FVector2D& Q : Outline) { Far = FMath::Max(Far, FVector2D::Distance(Q, J.Centre)); }
			const uint32 First = uint32(B->V.Num());
			const int32 Rings = FMath::Clamp(FMath::CeilToInt32(Far / 2.0), 2, 5);
			const auto PadN = [&](const FVector2D& XY) { return bBlockMat ? Up : SlopeN(XY); };   // (in a block: as the block)
			const uint32 Mid = Vert(*B, J.Centre, GroundAt(J.Centre.X, J.Centre.Y) + Lift, PadN(J.Centre), FVector2f(float(J.Centre.X - UVBase.X), float(J.Centre.Y - UVBase.Y)));
			for (int32 R = 1; R <= Rings; ++R)
			{
				for (const FVector2D& Q : Outline)
				{
					const FVector2D XY = FMath::Lerp(J.Centre, Q, double(R) / Rings);
					Vert(*B, XY, GroundAt(XY.X, XY.Y) + Lift, PadN(XY), FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y)));
				}
			}
			const uint32 M = uint32(Outline.Num());
			for (uint32 K = 0; K < M; ++K) { Tri(B->I, B->V, Mid, First + 1 + K, First + 1 + (K + 1) % M); }
			for (int32 R = 1; R < Rings; ++R)
			{
				const uint32 In0 = First + 1 + uint32(R - 1) * M, Out0 = In0 + M;
				for (uint32 K = 0; K < M; ++K)
				{
					const uint32 K1 = (K + 1) % M;
					Tri(B->I, B->V, In0 + K, Out0 + K, In0 + K1);
					Tri(B->I, B->V, In0 + K1, Out0 + K, Out0 + K1);
				}
			}
		}
		// Stop lines across the inbound half of each mouth, a little back from the pad; none in a block of road (a paved
		// square: the lines crossed each other there).
		bool bInBlock = false;
		for (int32 K = 1; K < 8; K += 2) { const uint32 Q = (1u << K) | (1u << (K - 1)) | (1u << ((K + 1) % 8)); if ((J.RoadAround & Q) == Q) { bInBlock = true; } }
		// night5 roads look ("only small/medium/roundabout crossings"): the core's kind decides the markings. Lights: a stop line
		// on every arm and a signal at the kerb of each arm's way in. Small: where a lesser road meets a main road or an
		// arterial, a give-way line (broken, double) across its way in and nothing on the main road; among equals the stem of
		// a T gives way (a crossroads: the east-west arms).
		uint8 Top = 0;
		for (const FArm& Arm : Arms) { Top = FMath::Max(Top, Arm.Cls); }
		bool bOpposite[4] = { false, false, false, false };
		for (const FArm& Arm : Arms) { bOpposite[(Arm.Edge + 2) & 3] = true; }
		for (const FArm& Arm : Arms)
		{
			if (bInBlock) { break; }
			const FMarks M = MarksOf(Arm.Cls, Arm.Surface, Year, J.bTown);
			const bool bPaint = M.bStopLines || M.Dash > 0.0;
			const double H = ProfileOf(Arm.Cls, Arm.Surface, Year, J.bTown).Half;
			if (J.Kind == 2 && !Arm.bToJunction && Year >= 1925)
			{
				// The signal: on the verge or the footway at the left of the way in, a metre back from the mouth, facing the traffic.
				const FProfile AP = ProfileOf(Arm.Cls, Arm.Surface, Year, J.bTown);
				const double Off = H + (AP.Kerb > 0.0 ? AP.Kerb + 0.45 : AP.Hard + 0.7);
				const FVector2D XY = Arm.P + Arm.Out * 1.6 - LeftOf(Arm.Out) * Off;
				const double Z = GroundAt(XY.X, XY.Y) + Lift + (AP.Kerb > 0.0 ? AP.KerbH : 0.0);
				const FWbRailFrame F = FWbRailFrame::Facing(FVector(XY.X, XY.Y, Z) - WbRail::Origin(), FVector(Arm.Out.X, Arm.Out.Y, 0.0), FVector::UpVector);
				Out.Signals.Add(F.ToUE());
				Out.SignalKeys.Add(FIntVector(J.Tile.X, J.Tile.Y, Arm.Edge));
			}
			if (!bPaint || Arm.bToJunction) { continue; }   // (none between two junctions side by side)
			bool bGiveWay = false;
			if (J.Kind == 1 || (J.Kind == 0 && Arms.Num() >= 3))
			{
				if (Top >= 3 && Arm.Cls < Top) { bGiveWay = true; }
				else if (Arm.Cls < Top) { bGiveWay = true; }
				else if (Arms.Num() == 3) { bGiveWay = !bOpposite[Arm.Edge]; }
				else { bGiveWay = (Arm.Edge & 1) == 1; }
				if (!bGiveWay) { continue; }   // the road with priority runs on unmarked
			}
			else if (J.Kind != 2 && !M.bStopLines) { continue; }
			FBucket* PB = Bucket(Arm.Cls, Arm.Surface, Year, EPart::Paint);
			if (bGiveWay)
			{
				// Two broken lines across the way in (0.6 m dashes, 0.3 m gaps), 0.3 m apart.
				for (const double Back : { 0.3, 0.75 })
				{
					for (double V = 0.15; V < H - 0.2; V += 0.9)
					{
						TArray<FSample> Line;
						for (const double B : { Back, Back + 0.15 }) { FSample Sm; Sm.P = FVector(Arm.P + Arm.Out * B, 0.0); Sm.D = -Arm.Out; Sm.Dist = B; Line.Add(Sm); }
						Strip(PB, Line, false, V, FMath::Min(V + 0.6, H - 0.2), 0.008, 0.008, 1, 1.0);
					}
				}
				continue;
			}
			TArray<FSample> Line;
			for (const double Back : { 0.35, 0.65 })
			{
				FSample Sm;
				Sm.P = FVector(Arm.P + Arm.Out * Back, 0.0);
				Sm.D = -Arm.Out;
				Sm.Dist = Back;
				Line.Add(Sm);
			}
			// lateral, left of the way in: from the centre line to the kerb
			Strip(PB, Line, false, 0.05, H - 0.2, 0.008, 0.008, 2, 1.0);
		}
		// The corners' kerbs and footways (the outline runs round the middle anticlockwise: outward is to its right).
		for (const FCorner& C : Corners)
		{
			if (C.Pts.Num() < 2 || (Hide & 16)) { continue; }
			TArray<FSample> S;
			double Dist = 0.0;
			for (int32 K = 0; K < C.Pts.Num(); ++K)
			{
				const FVector2D A = C.Pts[FMath::Max(K - 1, 0)], B2 = C.Pts[FMath::Min(K + 1, C.Pts.Num() - 1)];
				FSample Sm;
				Sm.P = FVector(C.Pts[K], 0.0);
				Sm.D = (B2 - A).GetSafeNormal();
				if (K > 0) { Dist += FVector2D::Distance(C.Pts[K - 1], C.Pts[K]); }
				Sm.Dist = Dist;
				S.Add(Sm);
			}
			// No kerb where the corner opens onto road (a city's grid of junctions, a paved square): only a corner with land
			// beyond it has a kerb and a footway. Which neighbour is beyond: the corner's middle, seen from the junction's.
			{
				const FVector2D Away = C.Pts[C.Pts.Num() / 2] - J.Centre;
				const int32 Oct = (FMath::RoundToInt32(FMath::Atan2(Away.Y, Away.X) / (UE_DOUBLE_PI / 4.0)) % 8 + 8) % 8;
				if (J.RoadAround & (1u << Oct)) { continue; }
			}
			const FProfile P = ProfileOf(C.Cls, C.Surface, Year, J.bTown);
			// Only the outward side (to the right of the outline, -left).
			double At = 0.0;
			if (P.Hard > 0.0) { Strip(Bucket(C.Cls, C.Surface, Year, EPart::Hard), S, false, -At, -(At + P.Hard), 0.0, 0.0, 1, -1.0); At += P.Hard; }
			if (P.Kerb > 0.0)
			{
				FBucket* KB = Bucket(C.Cls, C.Surface, Year, EPart::Kerb);
				Strip(KB, S, false, -At, -At, 0.0, P.KerbH, 1, 1.0);
				Strip(KB, S, false, -At, -(At + P.Kerb), P.KerbH, P.KerbH, 1, -1.0);
				At += P.Kerb;
			}
			if (P.Foot > 0.0)
			{
				FBucket* FB = Bucket(C.Cls, C.Surface, Year, EPart::Foot);
				Strip(FB, S, false, -At, -(At + P.Foot), P.KerbH, P.KerbH, 1, -1.0);
				Strip(FB, S, false, -(At + P.Foot), -(At + P.Foot + 0.05), P.KerbH, -0.25, 1, -1.0);
			}
		}
		(void)Pad;
	}
	// night5 roads look: a roundabout (docs/mechanics/14 section 9; the core's lane runs clockwise at 7.5 m round a 4 m island):
	// the ring 7 m wide round a raised, planted island, the four arms flaring into it with small fillets, kerbs (a hard strip
	// in the country) round the outside, a give-way line across each way in. It fills the 24 m square round the junction.
	for (const FRound& Rd : In.Rounds)
	{
		if (!Rd.bOwn || (Hide & 1)) { continue; }
		const FVector2D M = Rd.Centre;
		const FProfile P = ProfileOf(Rd.Cls, Rd.Surface, Year, Rd.bTown);
		constexpr double Island = 4.0, Ro = 11.0, ArmEnd = 12.0, Rf = 2.0;
		const double Ha = FMath::Min(P.Half, 4.5);
		// The outline anticlockwise, in the frame of each arm (u out along it, v to its left), from its left mouth corner: its
		// left side in to the fillet, the fillet, the ring's arc to the next arm's fillet, that fillet, its right side out.
		const double Xc = FMath::Sqrt(FMath::Square(Ro + Rf) - FMath::Square(Ha + Rf));
		struct FPt { FVector2D P; bool bMouth; };
		TArray<FPt> Outline;
		// (my arm A runs east, north, west, south: the core's edge (A + 1) & 3; a T's open side is ring all the way round)
		const auto Has = [&Rd](int32 A) { return (Rd.Arms & (1u << ((A + 1) & 3))) != 0; };
		for (int32 A = 0; A < 4; ++A)
		{
			if (!Has(A)) { continue; }
			const FVector2D U = FVector2D(1, 0).GetRotated(90.0 * A), V = LeftOf(U);
			int32 Next = (A + 1) & 3;
			while (!Has(Next)) { Next = (Next + 1) & 3; }
			const FVector2D U2 = FVector2D(1, 0).GetRotated(90.0 * Next);   // the next arm's way out (anticlockwise)
			const auto Add = [&](const FVector2D& Q, bool bMouth) { Outline.Add({ M + Q, bMouth }); };
			// The mouth across arm A (right corner to left corner): open, the arm's run goes on from it.
			for (int32 K = 0; K <= 4; ++K) { Add(U * ArmEnd + V * FMath::Lerp(-Ha, Ha, K / 4.0), K < 4); }
			// In along its left side to the fillet.
			for (int32 K = 1; K <= 2; ++K) { Add(U * FMath::Lerp(ArmEnd, Xc, K / 2.0) + V * Ha, false); }
			// The fillet: centre at (Xc, Ha + Rf), from the side (angle -90 degrees) round to the ring.
			const FVector2D Cf = U * Xc + V * (Ha + Rf);
			const FVector2D T2 = Cf * (Ro / (Ro + Rf));
			const double A0 = -UE_DOUBLE_HALF_PI, A1 = FMath::Atan2(FVector2D::DotProduct(T2 - Cf, V), FVector2D::DotProduct(T2 - Cf, U));
			for (int32 K = 1; K <= 4; ++K) { const double Ang = FMath::Lerp(A0, A1, K / 4.0); Add(Cf + U * (Rf * FMath::Cos(Ang)) + V * (Rf * FMath::Sin(Ang)), false); }
			// The ring's arc to the mirrored fillet of the next arm.
			const FVector2D Cf2 = U2 * Xc - LeftOf(U2) * (Ha + Rf);
			const FVector2D T3 = Cf2 * (Ro / (Ro + Rf));
			double B0 = FMath::Atan2(T2.Y, T2.X), B1 = FMath::Atan2(T3.Y, T3.X);
			while (B1 < B0) { B1 += UE_DOUBLE_TWO_PI; }
			const int32 NArc = FMath::Max(2, FMath::CeilToInt32((B1 - B0) * Ro / 1.5));
			for (int32 K = 1; K < NArc; ++K) { const double Ang = FMath::Lerp(B0, B1, double(K) / NArc); Add(FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Ro, false); }
			const FVector2D V2 = LeftOf(U2);
			const double C0 = FMath::Atan2(FVector2D::DotProduct(T3 - Cf2, V2), FVector2D::DotProduct(T3 - Cf2, U2)), C1 = UE_DOUBLE_HALF_PI;
			for (int32 K = 0; K < 4; ++K) { const double Ang = FMath::Lerp(C0, C1, K / 4.0); Add(Cf2 + U2 * (Rf * FMath::Cos(Ang)) + V2 * (Rf * FMath::Sin(Ang)), false); }
			for (int32 K = 0; K < 2; ++K) { Add(U2 * FMath::Lerp(Xc, ArmEnd, K / 2.0) - V2 * Ha, false); }
		}
		// The paving: rings from the island's edge out to the outline, along the rays through the outline's points.
		if (FBucket* B = Bucket(Rd.Cls, Rd.Surface, Year, EPart::Carriage))
		{
			constexpr int32 Rings = 4;
			const uint32 First = uint32(B->V.Num());
			const int32 N = Outline.Num();
			for (int32 K = 0; K < N; ++K)
			{
				const FVector2D Q = Outline[K].P, Dir = (Q - M).GetSafeNormal();
				for (int32 R = 0; R <= Rings; ++R)
				{
					const FVector2D XY = FMath::Lerp(M + Dir * Island, Q, double(R) / Rings);
					Vert(*B, XY, GroundAt(XY.X, XY.Y) + Lift, SlopeN(XY), FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y)));
				}
			}
			for (int32 K = 0; K < N; ++K)
			{
				const uint32 A0 = First + uint32(K * (Rings + 1)), A1 = First + uint32(((K + 1) % N) * (Rings + 1));
				for (int32 R = 0; R < Rings; ++R)
				{
					Tri(B->I, B->V, A0 + R, A0 + R + 1, A1 + R);
					Tri(B->I, B->V, A1 + R, A0 + R + 1, A1 + R + 1);
				}
			}
		}
		// The island: a kerb round it, and a low planted mound inside (grass; the motorway reserve's verge).
		{
			constexpr int32 NI = 40;
			constexpr double KerbH = 0.15;
			TArray<FSample> Ring;
			for (int32 K = 0; K <= NI; ++K)
			{
				const double Ang = UE_DOUBLE_TWO_PI * K / NI;
				const FVector2D Uo(FMath::Cos(Ang), FMath::Sin(Ang));
				FSample Sm; Sm.P = FVector(M + Uo * Island, 0.0); Sm.D = LeftOf(Uo); Sm.Dist = Island * Ang; Ring.Add(Sm);
			}
			// anticlockwise: outward (the ring) is to the right; the kerb's face looks out, its top runs 0.3 m in
			FBucket* KB = Bucket(Rd.Cls >= 3 ? 3 : Rd.Cls, Rd.Cls >= 3 ? 3 : Rd.Surface, Year, EPart::Kerb);
			Strip(KB, Ring, false, 0.0, 0.0, 0.0, KerbH, 1, -1.0);
			Strip(KB, Ring, false, 0.0, 0.3, KerbH, KerbH, 1, 1.0);
			if (FBucket* GB = Bucket(1, 0, Year, EPart::Verge))
			{
				const uint32 First = uint32(GB->V.Num());
				constexpr int32 GR = 3;
				const uint32 Mid = Vert(*GB, M, GroundAt(M.X, M.Y) + Lift + KerbH + 0.35, Up, FVector2f(float(M.X - UVBase.X), float(M.Y - UVBase.Y)));
				for (int32 R = 1; R <= GR; ++R)
				{
					for (int32 K = 0; K < NI; ++K)
					{
						const double F = double(R) / GR;
						const FVector2D XY = M + FVector2D(FMath::Cos(UE_DOUBLE_TWO_PI * K / NI), FMath::Sin(UE_DOUBLE_TWO_PI * K / NI)) * ((Island - 0.3) * F);
						const double Rise = 0.35 * (1.0 - F * F);
						const FVector3f N = FVector3f(FVector(Wb::ToUE(XY.X - M.X, XY.Y - M.Y, 0.0)).GetSafeNormal() * (0.18 * F) + FVector(0, 0, 1)).GetSafeNormal();
						Vert(*GB, XY, GroundAt(XY.X, XY.Y) + Lift + KerbH + Rise, N, FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y)));
					}
				}
				for (uint32 K = 0; K < uint32(NI); ++K) { Tri(GB->I, GB->V, Mid, First + 1 + K, First + 1 + (K + 1) % NI); }
				for (int32 R = 1; R < GR; ++R)
				{
					const uint32 In0 = First + 1 + uint32(R - 1) * NI, Out0 = In0 + NI;
					for (uint32 K = 0; K < uint32(NI); ++K)
					{
						const uint32 K1 = (K + 1) % NI;
						Tri(GB->I, GB->V, In0 + K, Out0 + K, In0 + K1);
						Tri(GB->I, GB->V, In0 + K1, Out0 + K, Out0 + K1);
					}
				}
			}
		}
		// The outside edge: kerb and footway in town, a hard strip in the country (none across the mouths).
		{
			TArray<TArray<FSample>> Runs;
			TArray<FSample>* Cur = nullptr;
			const int32 N = Outline.Num();
			double Dist = 0.0;
			for (int32 K = 0; K <= N; ++K)
			{
				const FPt& Pt = Outline[K % N];
				const FPt& Prev = Outline[(K + N - 1) % N];
				if (Prev.bMouth) { Cur = nullptr; }
				if (!Cur) { Cur = &Runs.AddDefaulted_GetRef(); }
				FSample Sm;
				Sm.P = FVector(Pt.P, 0.0);
				Sm.D = (Outline[(K + 1) % N].P - Prev.P).GetSafeNormal();
				if (K > 0) { Dist += FVector2D::Distance(Prev.P, Pt.P); }
				Sm.Dist = Dist;
				Cur->Add(Sm);
			}
			for (TArray<FSample>& S : Runs)
			{
				if (S.Num() < 2) { continue; }
				double At = 0.0;
				if (P.Hard > 0.0) { Strip(Bucket(Rd.Cls, Rd.Surface, Year, EPart::Hard), S, false, -At, -(At + P.Hard), 0.0, 0.0, 1, -1.0); At += P.Hard; }
				if (P.Kerb > 0.0)
				{
					FBucket* KB = Bucket(Rd.Cls, Rd.Surface, Year, EPart::Kerb);
					Strip(KB, S, false, -At, -At, 0.0, P.KerbH, 1, 1.0);
					Strip(KB, S, false, -At, -(At + P.Kerb), P.KerbH, P.KerbH, 1, -1.0);
					At += P.Kerb;
				}
				if (P.Foot > 0.0)
				{
					FBucket* FB = Bucket(Rd.Cls, Rd.Surface, Year, EPart::Foot);
					Strip(FB, S, false, -At, -(At + P.Foot), P.KerbH, P.KerbH, 1, -1.0);
					Strip(FB, S, false, -(At + P.Foot), -(At + P.Foot + 0.05), P.KerbH, -0.25, 1, -1.0);
				}
				// snow: the plough's bank round the outside (shown only while snow lies)
				Strip(Bucket(Rd.Cls, Rd.Surface, Year, EPart::Snow), S, false, 0.45, -0.1, 0.012, 0.14, 1, 1.0);
				if (P.Kerb <= 0.0) { Strip(Bucket(Rd.Cls, Rd.Surface, Year, EPart::Snow), S, false, -0.1, -1.2, 0.14, -0.03, 1, -1.0); }
			}
		}
		// Give way at each way in: two broken lines across the inbound half of the arm where it meets the ring.
		const FMarks Mk = MarksOf(Rd.Cls, Rd.Surface, Year, Rd.bTown);
		if (Mk.bStopLines || Mk.Dash > 0.0)
		{
			FBucket* PB = Bucket(Rd.Cls, Rd.Surface, Year, EPart::Paint);
			for (int32 A = 0; A < 4; ++A)
			{
				if (!Has(A)) { continue; }
				const FVector2D U = FVector2D(1, 0).GetRotated(90.0 * A);
				for (const double Back : { 0.0, 0.45 })
				{
					for (double V = 0.2; V < Ha - 0.25; V += 0.9)
					{
						TArray<FSample> Line;
						for (const double B2 : { Back, Back + 0.15 }) { FSample Sm; Sm.P = FVector(M + U * (Xc - 0.3 + B2), 0.0); Sm.D = -U; Sm.Dist = B2; Line.Add(Sm); }
						Strip(PB, Line, false, V, FMath::Min(V + 0.6, Ha - 0.25), 0.008, 0.008, 1, 1.0);
					}
				}
				// the ring's edge line across the way out is left open; a short centre line splits in from out on each arm
				TArray<FSample> Split;
				for (const double B2 : { Xc - 0.3, ArmEnd }) { FSample Sm; Sm.P = FVector(M + U * B2, 0.0); Sm.D = U; Sm.Dist = B2; Split.Add(Sm); }
				Strip(PB, Split, false, -0.08, 0.08, 0.008, 0.008, 1, 1.0);
			}
		}
	}
	// Dead ends: a turning head (a disc) with a kerb round it, open toward the road.
	for (const FDeadEnd& E : In.Ends)
	{
		if (Hide & 32) { continue; }
		const FProfile P = ProfileOf(E.Cls, E.Surface, Year, E.bTown);
		if (E.bCourt)
		{
			// A paved court: the tile paved edge to edge (a grid as the block paving, just under the runs), the street's
			// carriageway running in over it to the middle; no kerb (it is level with the forecourts round it).
			if (FBucket* B = Bucket(E.Cls, E.Surface, Year, EPart::Carriage))
			{
				constexpr int32 N = 4;
				const FVector2D Min = E.Centre - FVector2D(4.0, 4.0);
				const uint32 First = uint32(B->V.Num());
				for (int32 J = 0; J <= N; ++J)
				{
					for (int32 I = 0; I <= N; ++I)
					{
						const FVector2D XY = Min + FVector2D(I, J) * (8.0 / N);
						Vert(*B, XY, GroundAt(XY.X, XY.Y) + Lift - BlockDrop, SlopeN(XY), FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y)));
					}
				}
				for (int32 J = 0; J < N; ++J)
				{
					for (int32 I = 0; I < N; ++I)
					{
						const uint32 V00 = First + uint32(J * (N + 1) + I), V10 = V00 + 1, V01 = V00 + uint32(N + 1), V11 = V01 + 1;
						Tri(B->I, B->V, V00, V10, V11);
						Tri(B->I, B->V, V00, V11, V01);
					}
				}
			}
			continue;
		}
		// joins (2026-11-16): the head stays inside its tile (at 4.2 m and more it ran into platforms and fences beside it); the
		// street runs on into it to the middle (its carriageway, kerbs and footway), so nothing is left open between the two.
		const double R = FMath::Clamp(P.Half + 1.2, 3.4, 3.95);
		TArray<FVector2D> Ring;
		constexpr int32 N = 28;
		for (int32 K = 0; K < N; ++K) { Ring.Add(E.Centre + FVector2D(1, 0).GetRotated(360.0 * K / N) * R); }
		if (FBucket* B = Bucket(E.Cls, E.Surface, Year, EPart::Carriage))
		{
			const uint32 First = uint32(B->V.Num());
			const uint32 Mid = Vert(*B, E.Centre, GroundAt(E.Centre.X, E.Centre.Y) + Lift, SlopeN(E.Centre), FVector2f(float(E.Centre.X - UVBase.X), float(E.Centre.Y - UVBase.Y)));
			for (int32 Rg = 1; Rg <= 2; ++Rg) { for (const FVector2D& Q : Ring) { const FVector2D XY = FMath::Lerp(E.Centre, Q, Rg / 2.0); Vert(*B, XY, GroundAt(XY.X, XY.Y) + Lift, SlopeN(XY), FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y))); } }
			for (uint32 K = 0; K < uint32(N); ++K) { Tri(B->I, B->V, Mid, First + 1 + K, First + 1 + (K + 1) % N); }
			for (uint32 K = 0; K < uint32(N); ++K)
			{
				const uint32 K1 = (K + 1) % N, In0 = First + 1, Out0 = First + 1 + N;
				Tri(B->I, B->V, In0 + K, Out0 + K, In0 + K1);
				Tri(B->I, B->V, In0 + K1, Out0 + K, Out0 + K1);
			}
		}
		{
			// The street's last metres to the middle: its carriageway (as the head is mapped, so the two are one surface) and,
			// on a kerbed street, its kerbs and footways on to where the head's ring takes them.
			const FVector2D Edge = E.Centre + E.Out * 4.0;
			const double In = P.Half < R ? FMath::Sqrt(R * R - P.Half * P.Half) : 0.0;
			const FVector2D L = LeftOf(-E.Out);
			if (FBucket* B = Bucket(E.Cls, E.Surface, Year, EPart::Carriage))
			{
				const uint32 First = uint32(B->V.Num());
				for (const double Along : { 4.0, 0.0 })
				{
					for (const double Lat : { -P.Half, P.Half })
					{
						const FVector2D XY = E.Centre + E.Out * Along + L * Lat;
						Vert(*B, XY, GroundAt(XY.X, XY.Y) + Lift, SlopeN(XY), FVector2f(float(XY.X - UVBase.X), float(XY.Y - UVBase.Y)));
					}
				}
				Tri(B->I, B->V, First, First + 2, First + 1);
				Tri(B->I, B->V, First + 1, First + 2, First + 3);
			}
			if (P.Kerb > 0.0 && In < 4.0)
			{
				TArray<FSample> Stub;
				for (const double Along : { 4.0, In }) { FSample Sm; Sm.P = FVector(E.Centre + E.Out * Along, 0.0); Sm.D = -E.Out; Sm.Dist = 4.0 - Along; Stub.Add(Sm); }
				FBucket* KB = Bucket(E.Cls, E.Surface, Year, EPart::Kerb);
				FBucket* FB = P.Foot > 0.0 ? Bucket(E.Cls, E.Surface, Year, EPart::Foot) : nullptr;
				for (const double Side : { -1.0, 1.0 })
				{
					Strip(KB, Stub, false, Side * P.Half, Side * P.Half, 0.0, P.KerbH, 1, -Side);
					Strip(KB, Stub, false, Side * P.Half, Side * (P.Half + P.Kerb), P.KerbH, P.KerbH, 1, Side);
					if (FB) { Strip(FB, Stub, false, Side * (P.Half + P.Kerb), Side * (P.Half + P.Kerb + P.Foot), P.KerbH, P.KerbH, 1, Side); }
				}
			}
			(void)Edge;
		}
		if (P.Kerb > 0.0)
		{
			// The ring's kerb, except where the road comes in (it meets the street's kerb where the ring crosses its line).
			TArray<FSample> S;
			const double Mouth = FMath::Asin(FMath::Clamp(P.Half / R, 0.0, 1.0));
			const double Base = FMath::Atan2(E.Out.Y, E.Out.X);
			const int32 M = 24;
			for (int32 K = 0; K <= M; ++K)
			{
				const double Ang = Base + Mouth + (UE_DOUBLE_TWO_PI - 2.0 * Mouth) * K / M;
				const FVector2D U(FMath::Cos(Ang), FMath::Sin(Ang));
				FSample Sm;
				Sm.P = FVector(E.Centre + U * R, 0.0);
				Sm.D = LeftOf(U);   // anticlockwise: outward is to the right
				Sm.Dist = R * (Ang - Base);
				S.Add(Sm);
			}
			FBucket* KB = Bucket(E.Cls, E.Surface, Year, EPart::Kerb);
			Strip(KB, S, false, 0.0, 0.0, 0.0, P.KerbH, 1, 1.0);
			Strip(KB, S, false, 0.0, -P.Kerb, P.KerbH, P.KerbH, 1, -1.0);
			if (P.Foot > 0.0) { Strip(Bucket(E.Cls, E.Surface, Year, EPart::Foot), S, false, -P.Kerb, -(P.Kerb + P.Foot), P.KerbH, P.KerbH, 1, -1.0); }
		}
	}
	// The buffers as the procedural mesh takes them, in pieces of at most 6,000 triangles (a piece goes up in a frame).
	// The triangles were wound for the static mesh builder (its mesh description); a procedural mesh takes its index buffer
	// as it is and faces the other way: each one reversed.
	constexpr int32 PieceTris = 6000;
	for (TPair<uint32, FBucket>& Pair : Buckets)
	{
		FBucket& B = Pair.Value;
		const int32 NTris = B.I.Num() / 3;
		Out.Tris += NTris;
		TArray<int32> Remap;
		for (int32 T0 = 0; T0 < NTris; T0 += PieceTris)
		{
			FGeom::FSec& Sec = Out.Secs.AddDefaulted_GetRef();
			Sec.Key = Pair.Key;
			Remap.Init(INDEX_NONE, B.V.Num());
			const int32 T1 = FMath::Min(NTris, T0 + PieceTris);
			Sec.Tris.Reserve((T1 - T0) * 3);
			for (int32 T = T0; T < T1; ++T)
			{
				for (const int32 Corner : { 0, 2, 1 })
				{
					const int32 Old = int32(B.I[T * 3 + Corner]);
					int32& New = Remap[Old];
					if (New == INDEX_NONE)
					{
						const FWbMeshVertex& X = B.V[Old];
						New = Sec.Pos.Add(FVector(X.Position));
						Sec.Normals.Add(FVector(X.Normal));
						Sec.UV.Add(FVector2D(X.UV));
						const FVector Tg = (FVector(1, 0, 0) - FVector(X.Normal) * double(X.Normal.X)).GetSafeNormal(1e-6, FVector(0, 1, 0));
						Sec.Tangents.Add(FProcMeshTangent(Tg, false));
					}
					Sec.Tris.Add(New);
				}
			}
		}
		B.V.Empty(); B.I.Empty();
	}
	Out.Lines = In.Lines.Num(); Out.Junctions = In.Junctions.Num(); Out.Ends = In.Ends.Num();
	for (const FLine& L : In.Lines) { Out.Motorway += L.Cls >= 5 ? 1 : 0; }
}

bool FWbRoadSurface::Upload(AActor* Owner, FChunk& Chunk, FGeom& G)
{
	const FVector OriginMap = G.OriginMap, OriginUE = G.OriginUE;
	if (G.Next < 0)
	{
		// First step: the lamps, and the chunk's procedural mesh (both hidden until the chunk is complete).
		static int32 Told = 0;
		if (Told++ < 8)
		{
			UE_LOG(LogWb, Display, TEXT("LogWb: roads: surfaces: chunk (%d, %d): %d lines (%d of motorway), %d junctions, %d dead ends; %d materials, %d triangles"),
				G.Key.X, G.Key.Y, G.Lines, G.Motorway, G.Junctions, G.Ends, G.Buckets.Num(), G.Tris);
		}
		G.Order.Reset();
		G.Next = 0;
		if (G.Lamps.Num() > 0)
		{
			if (UInstancedStaticMeshComponent* LC = WbRail::MakeInstances(Owner, G.LampId, WbWeather::NumFloats, false))
			{
				float LampCustom[WbWeather::NumFloats];
				FWbWeatherInstance LW;
				if (const FWbAssetInfo* LI = FWbAssets::Get().Find(G.LampId)) { LW = WbWeather::ForPlaced(*LI, OriginMap); }
				WbWeather::Fill(LampCustom, 0.5f, 1.0f, LW);
				LC->SetVisibility(false);
				LC->AddInstances(G.Lamps, false, true);
				for (int32 K = 0; K < G.Lamps.Num(); ++K) { LC->SetCustomData(K, MakeArrayView(LampCustom, WbWeather::NumFloats), false); }
				LC->MarkRenderStateDirty();
				G.NewParts.Add(LC);
			}
		}
		// night5 roads look: the traffic lights, one component a colour (WbRoadSurface.h, FChunk::Sig).
		static const FName SigId(TEXT("prop_road_traffic_light"));
		if (G.Signals.Num() > 0 && FWbAssets::Get().Find(SigId))
		{
			float Custom[WbWeather::NumFloats];
			FWbWeatherInstance SW;
			if (const FWbAssetInfo* SI = FWbAssets::Get().Find(SigId)) { SW = WbWeather::ForPlaced(*SI, OriginMap); }
			WbWeather::Fill(Custom, 0.5f, 1.0f, SW);
			const uint32 Tick = LightsTick.load(std::memory_order_relaxed);
			G.SigState.Reset();
#if __has_include("wb/road.h")
			for (const FIntVector& K : G.SignalKeys) { G.SigState.Add(wb::road_lights_state(K.X, K.Y, uint8(K.Z), Tick)); }
#else
			for (const FIntVector& K : G.SignalKeys) { (void)K; G.SigState.Add(0); }
#endif
			for (int32 C = 0; C < 3; ++C)
			{
				UInstancedStaticMeshComponent* SC = WbRail::MakeInstances(Owner, SigId, WbWeather::NumFloats, false);
				if (!SC) { break; }
				if (UStaticMesh* SM = SC->GetStaticMesh())
				{
					const TArray<FStaticMaterial>& Mats = SM->GetStaticMaterials();
					for (int32 Slot = 0; Slot < Mats.Num(); ++Slot)
					{
						const FString Nm = Mats[Slot].ImportedMaterialSlotName.IsNone() ? Mats[Slot].MaterialSlotName.ToString() : Mats[Slot].ImportedMaterialSlotName.ToString();
						const int32 Lens = Nm.Contains(TEXT("emit_red")) ? 0 : Nm.Contains(TEXT("emit_amber")) ? 1 : Nm.Contains(TEXT("emit_green")) ? 2 : -1;
						if (Lens >= 0 && Lens != C)
						{
							UMaterialInterface* Base = SC->GetMaterial(Slot);
							if (UMaterialInterface* Off = Base ? LensOff(Base) : nullptr) { SC->SetMaterial(Slot, Off); }
						}
					}
				}
				TArray<FTransform> X = G.Signals;
				for (int32 K = 0; K < X.Num(); ++K) { if (G.SigState[K] != C) { X[K].SetScale3D(FVector(1e-4)); } }
				SC->SetVisibility(false);
				SC->AddInstances(X, false, true);
				for (int32 K = 0; K < X.Num(); ++K) { SC->SetCustomData(K, MakeArrayView(Custom, WbWeather::NumFloats), false); }
				SC->MarkRenderStateDirty();
				G.NewParts.Add(SC);
				G.Sig[C] = SC;
			}
		}
		return false;
	}
	// A piece of a material's triangles a step.
	while (G.Next < G.Secs.Num())
	{
		FGeom::FSec& Sec = G.Secs[G.Next++];
		if (Sec.Tris.Num() == 0) { continue; }
		FBucket& B = G.Buckets.FindChecked(Sec.Key);
		if (!B.Material) { B.Material = B.Part == EPart::Snow ? KitMaterial(1, 0, 1900, EPart::Carriage) : KitMaterial(B.Cls, B.Surface, B.Year, B.Part); }
		if (!B.Material) { continue; }
		UProceduralMeshComponent* PM = G.PM.Get();
		if (!PM)
		{
			PM = NewObject<UProceduralMeshComponent>(Owner);
			PM->SetMobility(EComponentMobility::Movable);
			PM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			PM->SetCanEverAffectNavigation(false);
			PM->SetGenerateOverlapEvents(false);
			PM->SetCastShadow(false);   // a road lying on the land casts nothing worth its cost, and its own shadow shimmers on the land
			PM->bAffectDistanceFieldLighting = false;
			PM->SetVisibility(false);
			PM->SetupAttachment(Owner->GetRootComponent());
			PM->RegisterComponent();
			PM->SetWorldLocation(OriginUE);
			G.PM = PM;
			G.NewParts.Add(PM);
		}
		const TArray<FLinearColor> NoColours;
		const int32 Section = PM->GetNumSections();
		PM->CreateMeshSection_LinearColor(Section, Sec.Pos, Sec.Tris, Sec.Normals, Sec.UV, NoColours, Sec.Tangents, false);
		// night5 roads look: every part through its snow material (wet, ploughed in winter; the same as the kit's otherwise).
		PM->SetMaterial(Section, (B.Part == EPart::Sign || B.Part == EPart::Steel) ? B.Material : SnowMaterial(B.Material, B.Part));
		if (B.Part == EPart::Snow) { G.SnowSecs.Add(Section); }
		Sec = FGeom::FSec();
		return G.Next >= G.Secs.Num() ? FinishChunk(Chunk, G) : false;
	}
	return FinishChunk(Chunk, G);
}

bool FWbRoadSurface::FinishChunk(FChunk& Chunk, FGeom& G)
{
	// All up: the old pieces go and the new show, in the same frame (no gap, no doubled road).
	DropChunk(Chunk);
	Chunk.Year = G.Year;
	for (TWeakObjectPtr<UPrimitiveComponent>& P : G.NewParts) { if (UPrimitiveComponent* C = P.Get()) { C->SetVisibility(true); Chunk.Parts.Add(C); } }
	G.NewParts.Reset();
	// night5 roads look: the snow banks show while snow lies; the lights keep their colours from here (UpdateSignals).
	Chunk.SnowSecs = G.SnowSecs;
	Chunk.bSnowShown = true;
	if (UProceduralMeshComponent* PM = G.PM.Get(); PM && SnowShown <= kSnowBanks)
	{
		for (const int32 Sec : Chunk.SnowSecs) { PM->SetMeshSectionVisible(Sec, false); }
		Chunk.bSnowShown = false;
	}
	for (int32 C = 0; C < 3; ++C) { Chunk.Sig[C] = G.Sig[C]; }
	Chunk.SigKeys = G.SignalKeys;
	Chunk.SigXf = G.Signals;
	Chunk.SigState = G.SigState;
	return true;
}
