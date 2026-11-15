#include "WbRoads.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbMapData.h"
#include "WbRailAssets.h"
#include "WbWeather.h"
#include "WbTune.h"

#include "Dom/JsonObject.h"
#include "wb/map.h"

using namespace WbRoad;

void FWbRoadNet::Build(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	Roads.Reset();
	Index.Reset();
	Decks.Reset();
	// The simulation's roads, when the map has any.
	bFromCore = false;
	for (wb::u32 i = 0; i < Rails.tile_count() && !bFromCore; ++i) { bFromCore = wb::road_class(Rails.tile_at(i).road) != wb::kRoadNone; }
	if (bFromCore)
	{
		for (int32 Y = 0; Y < Rails.height(); ++Y)
		{
			for (int32 X = 0; X < Rails.width(); ++X)
			{
				const wb::u16 Road = Rails.tile(X, Y).road;
				if (wb::road_class(Road) == wb::kRoadNone) { continue; }
				FWbRoadTile T;
				T.X = X;
				T.Y = Y;
				T.Edges = wb::road_edges(Road);
				T.Class = wb::road_class(Road);
				T.Surface = wb::road_surface(Road);
				const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
				T.bCrossing = bStraight && HasTrack(X, Y);
				if ((Rails.tile(X, Y).flags & wb::kTileRoadDeck) != 0)
				{
					T.bDeck = true;
					T.DeckZ = float(Rails.tile(X, Y).bridge_level);
					T.bCrossing = false;
					Decks.Add(FIntPoint(X, Y), T.DeckZ);
				}
				Index.Add(FIntPoint(X, Y), Roads.Add(T));
			}
		}
		return;
	}
	const auto IsRoad = [&Map](int32 X, int32 Y, uint8& Kind) -> bool
	{
		if (!Map.HasTile(X, Y)) { return false; }
		Kind = Map.Ground[Map.TileIndex(X, Y)];
		return Kind == uint8(EWbGround::RoadCobble) || Kind == uint8(EWbGround::LaneDirt);
	};
	for (int32 Y = 0; Y < Map.H; ++Y)
	{
		for (int32 X = 0; X < Map.W; ++X)
		{
			uint8 Kind = 0;
			if (!IsRoad(X, Y, Kind)) { continue; }
			FWbRoadTile T;
			T.X = X;
			T.Y = Y;
			T.Class = Kind == uint8(EWbGround::RoadCobble) ? 2 : 1;
			T.Surface = uint8(Kind == uint8(EWbGround::RoadCobble) ? ESurface::Cobbles : ESurface::Earth);
			for (int32 E = 0; E < 4; ++E)
			{
				const int32 NX = X + DX[E], NY = Y + DY[E];
				uint8 Other = 0;
				// A road that reaches the map's edge goes on beyond it (as the ground draws it).
				if (!Map.HasTile(NX, NY) || IsRoad(NX, NY, Other)) { T.Edges |= uint8(1 << E); }
			}
			const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
			T.bCrossing = bStraight && HasTrack(X, Y);
			Index.Add(FIntPoint(X, Y), Roads.Add(T));
		}
	}
}

bool FWbRoadNet::Patch(const wb::Map& Rails, const TSet<FIntPoint>& Changed, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	if (!bFromCore) { return false; }
	for (const FIntPoint& P : Changed)
	{
		if (!Rails.has_tile(P.X, P.Y)) { continue; }
		const wb::u16 Road = Rails.tile(P.X, P.Y).road;
		const int32* Have = Index.Find(P);
		if (wb::road_class(Road) == wb::kRoadNone)
		{
			if (Have) { FWbRoadTile& Dead = Roads[*Have]; Dead.Edges = 0; Dead.Class = 0; Dead.bCrossing = false; Index.Remove(P); }
			Decks.Remove(P);
			continue;
		}
		FWbRoadTile T;
		T.X = P.X;
		T.Y = P.Y;
		T.Edges = wb::road_edges(Road);
		T.Class = wb::road_class(Road);
		T.Surface = wb::road_surface(Road);
		const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
		T.bCrossing = bStraight && HasTrack(P.X, P.Y);
		Decks.Remove(P);
		if ((Rails.tile(P.X, P.Y).flags & wb::kTileRoadDeck) != 0)
		{
			T.bDeck = true;
			T.DeckZ = float(Rails.tile(P.X, P.Y).bridge_level);
			T.bCrossing = false;
			Decks.Add(P, T.DeckZ);
		}
		if (Have) { Roads[*Have] = T; } else { Index.Add(P, Roads.Add(T)); }
	}
	return true;
}

void FWbRoadNet::MarkCrossings(TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	for (FWbRoadTile& T : Roads)
	{
		const bool bStraight = T.Edges == (1 | 4) || T.Edges == (2 | 8);
		T.bCrossing = bStraight && HasTrack(T.X, T.Y);
	}
}

double FWbRoadNet::LaneOffset(const FWbRoadTile& T)
{
	// The kit's lanes: an earth lane is one track wide (oncoming carts pass close), setts 4.5 m, tarred 5.5 m, tarmac 6.0 m
	// (with a cycle lane along each kerb the cars keep to 3.6 m), a shared street no lanes, a main road 7.3 m; a narrowed
	// street's lanes come in with its kerbs (FWbRoadKit::Across).
	// rail (chunks): names made once (this runs for every vehicle every frame).
	static const FName Lane(TEXT("lane")), Cobble(TEXT("cobble")), Tarred(TEXT("tarred")), Cycle(TEXT("cycle")), Shared(TEXT("shared")), Main(TEXT("main"));
	const FName Family = FWbRoadKit::SurfaceName(T, FWbRoadKit::LaidYear, FWbRoadKit::bLaidFromCore);
	const double Base = Family == Lane ? 0.75 : Family == Cobble ? 1.15 : Family == Tarred ? 1.4
		: Family == Cycle ? 0.9 : Family == Shared ? 1.0 : Family == Main ? 1.85 : 1.5;
	return Base * FWbRoadKit::Across(T, Family);
}

int32 FWbRoadKit::LaidYear = 1905;
bool FWbRoadKit::bLaidFromCore = true;
bool FWbRoadKit::bLaidNarrow = true;
bool FWbRoadKit::bModulesOff = false;

double FWbRoadKit::Across(const FWbRoadTile& T, FName Family)
{
	static const FName Lane(TEXT("lane")), Shared(TEXT("shared")), Main(TEXT("main")), Cobble(TEXT("cobble")), Tarred(TEXT("tarred"));
	if (!bLaidNarrow || T.Class >= 3 || Family == Lane || Family == Shared || Family == Main) { return 1.0; }
	const bool bLane = T.Class <= 1;
	if (Family == Cobble) { return bLane ? 0.60 : 0.72; }   // a back lane of setts; a Victorian street, 5.8 m kerb to kerb with its flags
	if (Family == Tarred) { return bLane ? 0.62 : 0.76; }
	return bLane ? 0.66 : 0.80;                              // tarmac and cycle streets: 6.4 m and a grass strip each side
}

void FWbRoadNet::Cubic(const FWay& W, double T, FVector2D& P, FVector2D& D1, FVector2D& D2)
{
	const double U = 1.0 - T;
	P = W.C[0] * (U * U * U) + W.C[1] * (3.0 * U * U * T) + W.C[2] * (3.0 * U * T * T) + W.C[3] * (T * T * T);
	D1 = (W.C[1] - W.C[0]) * (3.0 * U * U) + (W.C[2] - W.C[1]) * (6.0 * U * T) + (W.C[3] - W.C[2]) * (3.0 * T * T);
	D2 = (W.C[2] - W.C[1] * 2.0 + W.C[0]) * (6.0 * U) + (W.C[3] - W.C[2] * 2.0 + W.C[1]) * (6.0 * T);
}

const FWbRoadNet::FWay& FWbRoadNet::WayOf(int32 In, int32 Out, double Offset) const
{
	const uint32 Key = uint32(In) | (uint32(Out) << 2) | (uint32(FMath::RoundToInt32(Offset * 100.0)) << 4);
	if (const FWay* Found = Ways.Find(Key)) { return *Found; }
	// Keeping left: the left of a heading D is (-D.y, D.x).
	const auto Left = [](const FVector2D& D) { return FVector2D(-D.Y, D.X); };
	const FVector2D DirIn = Inward(In);
	const FVector2D DirOut = In == Out ? -DirIn : -Inward(Out);
	const FVector2D P0 = EdgeMid(In) + Left(DirIn) * Offset;
	const FVector2D P3 = EdgeMid(Out) + Left(DirOut) * Offset;
	// A cubic from lane to lane: a straight is a line, a turn a near-circular sweep (0.552 of the chord's legs is a
	// quarter circle's), a dead end a loop round its head.
	double K = 0.0;
	if (In == Out) { K = 4.5; }
	else if (FVector2D::DotProduct(DirIn, DirOut) > 0.5) { K = FVector2D::Distance(P0, P3) / 3.0; }
	else { K = FVector2D::Distance(P0, P3) * 0.39; }
	FWay Way;
	Way.C[0] = P0; Way.C[1] = P0 + DirIn * K; Way.C[2] = P3 - DirOut * K; Way.C[3] = P3;
	// roads-engine: 48 samples by the curve's parameter; the arc length between them, and the tightest radius.
	constexpr int32 Steps = 48;
	for (int32 I = 0; I <= Steps; ++I)
	{
		const double T = double(I) / Steps;
		FVector2D P, D1, D2;
		Cubic(Way, T, P, D1, D2);
		Way.Along.Add(Way.Points.Num() == 0 ? 0.0 : Way.Along.Last() + FVector2D::Distance(Way.Points.Last(), P));
		Way.Points.Add(P);
		Way.Params.Add(T);
		const double Speed = D1.Size();
		if (Speed > 1e-6)
		{
			const double Curv = FMath::Abs(D1.X * D2.Y - D1.Y * D2.X) / (Speed * Speed * Speed);
			if (Curv > 1e-6) { Way.MinRadius = FMath::Min(Way.MinRadius, 1.0 / Curv); }
		}
	}
	Way.Length = Way.Along.Last();
	return Ways.Add(Key, MoveTemp(Way));
}

double FWbRoadNet::ParamAt(const FWay& Way, double S) const
{
	const double C = FMath::Clamp(S, 0.0, Way.Length);
	// The samples are near-even in length: start from the even guess and walk.
	const int32 N = Way.Along.Num();
	int32 I = FMath::Clamp(int32(C / FMath::Max(Way.Length, 1e-6) * (N - 1)), 1, N - 1);
	while (I > 1 && Way.Along[I - 1] > C) { --I; }
	while (I < N - 1 && Way.Along[I] < C) { ++I; }
	const double Seg = FMath::Max(Way.Along[I] - Way.Along[I - 1], 1e-9);
	const double F = FMath::Clamp((C - Way.Along[I - 1]) / Seg, 0.0, 1.0);
	return FMath::Lerp(Way.Params[I - 1], Way.Params[I], F);
}

double FWbRoadNet::WayLength(const FWbRoadTile& T, int32 In, int32 Out) const
{
	return WayOf(In, Out, LaneOffset(T)).Length;
}

double FWbRoadNet::WayMinRadius(const FWbRoadTile& T, int32 In, int32 Out) const
{
	return WayOf(In, Out, LaneOffset(T)).MinRadius;
}

void FWbRoadNet::WayPoint(const FWbRoadTile& T, int32 In, int32 Out, double S, FVector2D& OutPos, FVector2D& OutDir) const
{
	double K = 0.0;
	WayPointK(T, In, Out, S, OutPos, OutDir, K);
}

void FWbRoadNet::WayPointK(const FWbRoadTile& T, int32 In, int32 Out, double S, FVector2D& OutPos, FVector2D& OutDir, double& OutCurvature) const
{
	const FWay& Way = WayOf(In, Out, LaneOffset(T));
	FVector2D P, D1, D2;
	Cubic(Way, ParamAt(Way, S), P, D1, D2);
	OutPos = T.Centre() + P;
	const double Speed = D1.Size();
	OutDir = Speed > 1e-9 ? D1 / Speed : (Way.C[3] - Way.C[0]).GetSafeNormal();
	OutCurvature = Speed > 1e-6 ? (D1.X * D2.Y - D1.Y * D2.X) / (Speed * Speed * Speed) : 0.0;
}

bool FWbRoadNet::WaysConflict(const FWbRoadTile& T, int32 InA, int32 OutA, int32 InB, int32 OutB) const
{
	if (InA == InB) { return false; }    // the same lane in: the one behind follows
	if (OutA == OutB) { return true; }   // into the same lane
	const double Offset = LaneOffset(T);
	const uint32 Key = uint32(InA) | (uint32(OutA) << 2) | (uint32(InB) << 4) | (uint32(OutB) << 6) | (uint32(FMath::RoundToInt32(Offset * 100.0)) << 8);
	if (const bool* Known = Conflicts.Find(Key)) { return *Known; }
	// The lane lines cross, or come closer than a metre (two bodies would touch): the polylines tested segment by segment.
	const FWay& A = WayOf(InA, OutA, Offset);
	const FWay& B = WayOf(InB, OutB, Offset);
	const auto PointSeg = [](const FVector2D& P, const FVector2D& S0, const FVector2D& S1)
	{
		const FVector2D D = S1 - S0;
		const double L2 = D.SizeSquared();
		const double T = L2 > 1e-12 ? FMath::Clamp(FVector2D::DotProduct(P - S0, D) / L2, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, S0 + D * T);
	};
	const auto Cross = [](const FVector2D& U, const FVector2D& V) { return U.X * V.Y - U.Y * V.X; };
	bool bCross = false;
	for (int32 I = 1; I < A.Points.Num() && !bCross; ++I)
	{
		const FVector2D& A0 = A.Points[I - 1];
		const FVector2D& A1 = A.Points[I];
		for (int32 J = 1; J < B.Points.Num() && !bCross; ++J)
		{
			const FVector2D& B0 = B.Points[J - 1];
			const FVector2D& B1 = B.Points[J];
			const double D1 = Cross(A1 - A0, B0 - A0), D2 = Cross(A1 - A0, B1 - A0), D3 = Cross(B1 - B0, A0 - B0), D4 = Cross(B1 - B0, A1 - B0);
			if (((D1 > 0) != (D2 > 0)) && ((D3 > 0) != (D4 > 0))) { bCross = true; break; }
			const double Near = FMath::Min(FMath::Min(PointSeg(A0, B0, B1), PointSeg(A1, B0, B1)), FMath::Min(PointSeg(B0, A0, A1), PointSeg(B1, A0, A1)));
			if (Near < 1.0) { bCross = true; }
		}
	}
	return Conflicts.Add(Key, bCross);
}

// ---- The road kit -------------------------------------------------------------------------------------------

FName FWbRoadKit::SurfaceName(const FWbRoadTile& T, int32 Year, bool bFromCore)
{
	// The core's surfaces: 0 earth and 1 gravel a lane, 2 setts, 3 tarmac, 4 tarmac with markings and kerbs (a main
	// road for class 3 and 4). The map's lanes stand in until the core has roads, and then the decade paves them:
	// town streets go from setts to tarmac in the twenties, lanes take tarmac after the war.
	uint8 Surface = T.Surface;
	if (bFromCore) {}   // the simulation's surface is the road's (it renews them as the towns grow)
	else if (Surface == uint8(ESurface::Cobbles) && Year >= 1925) { Surface = uint8(Year >= 1950 ? ESurface::Marked : ESurface::Tarmac); }
	else if (Surface == uint8(ESurface::Earth) && Year >= 1950 && T.Class >= 2) { Surface = uint8(ESurface::Tarmac); }
	// rail (the decades): the era's family of a tarmac road, where the kit has it (docs/art/asset-contract.md, "Roads"):
	// tarred before 1950, a shared street of pale paving from 2030, a cycle street on main roads in town from 1990.
	// rail (chunks): names made once and the kit's families looked up once (every tile and every vehicle asks).
	static const FName Lane(TEXT("lane")), Cobble(TEXT("cobble")), Tarred(TEXT("tarred")), Shared(TEXT("shared")), Cycle(TEXT("cycle")), Tarmac(TEXT("tarmac")), Main(TEXT("main"));
	static const FName TarredKit(TEXT("road_tarred_straight")), SharedKit(TEXT("road_shared_straight")), CycleKit(TEXT("road_cycle_straight"));
	static TMap<FName, bool> Have;
	const auto Kit = [](FName Id)
	{
		bool* Known = Have.Find(Id);
		return Known ? *Known : Have.Add(Id, FWbAssets::Get().Find(Id) != nullptr);
	};
	switch (ESurface(Surface))
	{
	case ESurface::Earth:
	case ESurface::Gravel: return Lane;
	case ESurface::Cobbles: return Cobble;
	case ESurface::Tarmac:
		if (Year < 1950 && Kit(TarredKit)) { return Tarred; }
		if (Year >= 2030 && T.Class == 2 && Kit(SharedKit)) { return Shared; }
		if (Year >= 1990 && T.Class == 3 && Kit(CycleKit)) { return Cycle; }
		return Tarmac;
	default:
		if (T.Class >= 3) { return Year >= 1990 && T.Class == 3 && Kit(CycleKit) ? Cycle : Main; }
		if (Year < 1950 && Kit(TarredKit)) { return Tarred; }
		if (Year >= 2030 && Kit(SharedKit)) { return Shared; }
		return Tarmac;
	}
}

FName FWbRoadKit::KindFor(uint8 Edges, int32& OutTurns)
{
	// The modules as modelled (S 0, E 1, N 2, W 3): a quarter turn anticlockwise takes edge e to e + 1.
	static const TPair<FName, uint8> Kinds[] = { { FName(TEXT("straight")), 1 | 4 }, { FName(TEXT("curve")), 1 | 2 }, { FName(TEXT("t")), 8 | 2 | 1 }, { FName(TEXT("x")), 15 }, { FName(TEXT("end")), 1 } };
	for (const TPair<FName, uint8>& K : Kinds)
	{
		uint8 Mask = K.Value;
		for (int32 Turn = 0; Turn < 4; ++Turn)
		{
			if (Mask == Edges) { OutTurns = Turn; return K.Key; }
			Mask = uint8(((Mask << 1) | (Mask >> 3)) & 15);
		}
	}
	OutTurns = 0;
	return NAME_None;
}

static_assert(WbWeather::NumFloats <= 16, "FWbRoadKit::FInst keeps 16 custom floats");

void FWbRoadKit::Build(AActor* Owner, const FWbRoadNet& Net, int32 Year, TFunctionRef<double(double X, double Y)> GroundAt, bool bDecadePaves,
	const TSet<FIntPoint>* Near)
{
	// rail (chunks): every road tile's pieces (its module, lamps and street trees) are kept by tile with what they were
	// laid from; a tile is laid again only when that changes (its road, the era's surface or lamp, its ground), so a town's
	// new street costs its own tiles. When the caller knows which tiles' roads changed (Near), only they and their
	// neighbours are looked at; the components are written again only in the chunks whose instances differ, each put
	// together from the tiles that have pieces in it.
	const double T0 = FPlatformTime::Seconds();
	FWbAssets& Assets = FWbAssets::Get();
	TMap<FName, FWbRailBatch> Batches, Lamps;
	LaidYear = Year;   // rail (the decades): the traffic's lanes follow the kit's widths
	bLaidFromCore = Net.IsFromCore() && !bDecadePaves;
	bLaidNarrow = FWbTune::Get().F(TEXT("roads.narrow"), 1.0f) >= 0.5f;
	const FVector Origin = WbRail::Origin();
	const TCHAR* Lamp = Year < 1925 ? TEXT("prop_road_lamp_gas") : Year < 1955 ? TEXT("prop_road_lamp_1930") : Year < 2000 ? TEXT("prop_road_lamp_1960")
		: (Year >= 2030 && Assets.Find(FName(TEXT("prop_road_lamp_2040")))) ? TEXT("prop_road_lamp_2040") : TEXT("prop_road_lamp_led");   // rail (the decades): the 2040 lamp
	const FName LampId(Lamp);
	const FWbAssetInfo* LampInfo = Assets.Find(LampId);
	static const FName Straight(TEXT("straight")), LaneFamily(TEXT("lane")), Curve(TEXT("curve"));
	// What the era asks of every tile (the years its surfaces change at, its lamp, who decides the surfaces, the
	// narrowing): when that changed since the last build, every tile is looked at again whatever the caller knows.
	const uint32 Era = HashCombineFast(GetTypeHash(LampId), (Year < 1925 ? 1u : 0u) | (Year < 1950 ? 2u : 0u) | (Year >= 1990 ? 4u : 0u) | (Year >= 2030 ? 8u : 0u)
		| (bLaidFromCore ? 16u : 0u) | (bLaidNarrow ? 32u : 0u) | (Net.IsFromCore() ? 64u : 0u) | (bModulesOff ? 128u : 0u));
	const bool bFirst = LaidTiles.Num() == 0;
	const bool bLocal = Near && !bFirst && Era == EraKey;
	EraKey = Era;
	const auto Add = [](TArray<FInst>& Out, FName Mesh, const FTransform& Xf, const FWbWeatherInstance& Weather)
	{
		FInst& I = Out.AddDefaulted_GetRef();
		I.Mesh = Mesh;
		I.Xf = Xf;
		WbWeather::Fill(I.Custom, 0.5f, 1.0f, Weather);
	};
	int32 Relaid = 0, Looked = 0;
	// The chunks a relaid tile's pieces were in and are in now: only they are written again.
	TSet<FIntPoint> DirtyModules, DirtyFurniture;
	// A tile's pieces leave the kit (their chunks to be written again) and come back once it is laid anew.
	const auto Lift = [&](const FIntPoint& Key, const FLaidTile& Tile)
	{
		for (const FInst& I : Tile.Modules)
		{
			const FIntPoint C = Modules.ChunkOf(I.Xf.GetLocation());
			DirtyModules.Add(C);
			if (TSet<FIntPoint>* In = ModuleTiles.Find(C)) { In->Remove(Key); }
		}
		for (const FInst& I : Tile.Furniture)
		{
			const FIntPoint C = Furniture.ChunkOf(I.Xf.GetLocation());
			DirtyFurniture.Add(C);
			if (TSet<FIntPoint>* In = FurnitureTiles.Find(C)) { In->Remove(Key); }
		}
		LaidCount -= Tile.Modules.Num();
		MissingCount -= Tile.bMissing ? 1 : 0;
		NarrowedCount -= Tile.bNarrowed ? 1 : 0;
		TreeCount -= Tile.Trees;
		LampCount -= Tile.Lamps;
	};
	const auto Place = [&](const FIntPoint& Key, const FLaidTile& Tile)
	{
		for (const FInst& I : Tile.Modules)
		{
			const FIntPoint C = Modules.ChunkOf(I.Xf.GetLocation());
			DirtyModules.Add(C);
			ModuleTiles.FindOrAdd(C).Add(Key);
		}
		for (const FInst& I : Tile.Furniture)
		{
			const FIntPoint C = Furniture.ChunkOf(I.Xf.GetLocation());
			DirtyFurniture.Add(C);
			FurnitureTiles.FindOrAdd(C).Add(Key);
		}
		LaidCount += Tile.Modules.Num();
		MissingCount += Tile.bMissing ? 1 : 0;
		NarrowedCount += Tile.bNarrowed ? 1 : 0;
		TreeCount += Tile.Trees;
		LampCount += Tile.Lamps;
	};
	const auto Lay = [&](const FWbRoadTile& T)
	{
		++Looked;
		const FIntPoint Key(T.X, T.Y);
		int32 Turns = 0;
		const FName Kind = T.bCrossing ? NAME_None : KindFor(T.Edges, Turns);   // a level crossing keeps the ground's lane under the track
		const FName Surface = SurfaceName(T, Year, bLaidFromCore);
		const FVector2D C = T.Centre();
		// Engine A (night 3): on a road bridge the module lies flat on the deck, narrowed to the carriageway between
		// the bridge's parapets (girders stand 2.45 m out from the middle), with no lamps or trees.
		const auto GroundOrDeck = [&](double X, double Y) { return T.bDeck ? double(T.DeckZ) : GroundAt(X, Y); };
		const double Z = GroundOrDeck(C.X, C.Y);
		const bool bStraight = Kind == Straight;
		const double Width = T.bDeck ? FMath::Min(bStraight ? Across(T, Surface) : 1.0, FWbTune::Get().F(TEXT("roads.deck_across"), 0.55f)) : bStraight ? Across(T, Surface) : 1.0;
		uint32 Stamp = HashCombineFast(GetTypeHash(Kind), GetTypeHash(Surface));
		Stamp = HashCombineFast(Stamp, (uint32(T.Edges) << 8) | (uint32(Turns) << 4) | uint32(T.Class));
		Stamp = HashCombineFast(Stamp, HashCombineFast(GetTypeHash(LampId), uint32(FMath::RoundToInt32(Z * 100.0)) ^ (uint32(FMath::RoundToInt32(Width * 1000.0)) << 20)));
		Stamp = HashCombineFast(Stamp, bModulesOff ? 0x5EEDu : 0u);
		Stamp = Stamp == 0 ? 1u : Stamp;   // 0 is a tile not laid yet
		FLaidTile& Tile = LaidTiles.FindOrAdd(Key);
		if (Tile.Stamp == Stamp) { return; }
		++Relaid;
		Lift(Key, Tile);
		Tile = FLaidTile();
		Tile.Stamp = Stamp;
		const FName Id = Kind.IsNone() ? NAME_None : FName(*FString::Printf(TEXT("road_%s_%s"), *Surface.ToString(), *Kind.ToString()));
		const FWbAssetInfo* Info = Kind.IsNone() ? nullptr : Assets.Find(Id);
		Tile.bMissing = !Kind.IsNone() && !Info;
		if (Info)
		{
			// On the ground's plane at the tile: its height in the middle and its slope across three metres either way.
			const double DzDx = (GroundOrDeck(C.X + 3.0, C.Y) - GroundOrDeck(C.X - 3.0, C.Y)) / 6.0;
			const double DzDy = (GroundOrDeck(C.X, C.Y + 3.0) - GroundOrDeck(C.X, C.Y - 3.0)) / 6.0;
			const FVector Up = FVector(-DzDx, -DzDy, 1.0).GetSafeNormal();
			static const FVector2D North[4] = { FVector2D(0, 1), FVector2D(-1, 0), FVector2D(0, -1), FVector2D(1, 0) };   // the module's +Y after its turns
			const FWbRailFrame Frame = FWbRailFrame::Along(FVector(C.X, C.Y, Z) - Origin, FVector(North[Turns].X, North[Turns].Y, North[Turns].X * DzDx + North[Turns].Y * DzDy), Up);
			// rail (the decades): a minor street's straight is narrower than its tile (Across): its cross-section scaled
			// across, the tile's own ground (a verge, a front strip) showing either side. Junctions, curves and ends keep the kit's width.
			FTransform Xf = Frame.ToUE();
			if (Width < 0.999) { Xf.SetScale3D(Xf.GetScale3D() * FVector(Width, 1.0, 1.0)); Tile.bNarrowed = true; }
			if (!bModulesOff) { Add(Tile.Modules, Id, Xf, WbWeather::ForPlaced(*Info, FVector(C.X, C.Y, Z))); }
			// rail (the decades): street trees on the kit's tree spots (shared streets, boulevards): a young lime or birch.
			const TArray<TSharedPtr<FJsonValue>>* TreeSpots = nullptr;
			// roads-engine: with the surfaces drawn as geometry a two-armed bend is a diagonal chord or a rounded corner, not the
			// kit's L: its lamp and tree spots would stand in the road (the surfaces place their own along the runs).
			const bool bSpots = !(bModulesOff && Kind == Curve);
			if (bSpots && !T.bDeck && Info->Sidecar.IsValid() && Info->Sidecar->TryGetArrayField(TEXT("trees"), TreeSpots))
			{
				for (const TSharedPtr<FJsonValue>& V : *TreeSpots)
				{
					const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
					if (P.Num() < 2) { continue; }
					const FVector Spot = Frame.Point(FVector(P[0]->AsNumber() * Width, P[1]->AsNumber(), 0.0)) + Origin;
					const uint32 Seed = HashCombineFast(GetTypeHash(FIntPoint(FMath::RoundToInt32(Spot.X * 10.0), FMath::RoundToInt32(Spot.Y * 10.0))), 7u);
					const FName TreeId((Seed & 1u) ? TEXT("tree_lime_a") : TEXT("tree_birch_a"));
					const FWbAssetInfo* TreeInfo = Assets.Resolve(TreeId);
					if (!TreeInfo) { continue; }
					const double Scale = ((Seed & 1u) ? 0.42 : 0.55) + 0.1 * double((Seed >> 8) & 255u) / 255.0;
					const FWbRailFrame TreeFrame = FWbRailFrame::Along(FVector(Spot.X, Spot.Y, GroundAt(Spot.X, Spot.Y)) - Origin, FVector(1, 0, 0), FVector::UpVector).AboutZ(double((Seed >> 16) & 1023u) / 1023.0 * UE_DOUBLE_TWO_PI);
					const auto AddTreeMesh = [&](FName MeshId, const FVector& LocalAt)
					{
						FTransform TXf = TreeFrame.Child(LocalAt * Scale).ToUE();
						TXf.SetScale3D(TXf.GetScale3D() * Scale);
						Add(Tile.Furniture, MeshId, TXf, WbWeather::ForPlaced(*TreeInfo, Spot));
					};
					AddTreeMesh(TreeInfo->Id, FVector::ZeroVector);
					for (const FWbAssetPart& Part : TreeInfo->Parts) { if (Part.Kind == TEXT("foliage") || Part.Kind == TEXT("blossom")) { AddTreeMesh(Part.Mesh, Part.At); } }
					++Tile.Trees;
				}
			}
			// The era's lamps on every other street tile's furniture spots (not on a country lane).
			const TArray<TSharedPtr<FJsonValue>>* Spots = nullptr;
			if (!bModulesOff && LampInfo && !T.bDeck && Surface != LaneFamily && ((T.X + T.Y) & 1) == 0 && Info->Sidecar.IsValid() && Info->Sidecar->TryGetArrayField(TEXT("furniture"), Spots))
			{
				for (const TSharedPtr<FJsonValue>& V : *Spots)
				{
					const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
					if (P.Num() < 3) { continue; }
					const FVector Local(P[0]->AsNumber() * Width, P[1]->AsNumber(), 0.0);   // rail (the decades): on the narrowed footway
					const FVector World = Frame.Point(Local) + Origin;
					const double Ground = GroundAt(World.X, World.Y);
					// The spot's turn (0: facing -Y, the road) on top of the module's.
					const FWbRailFrame Spot = FWbRailFrame::Along(FVector(World.X, World.Y, Ground) - Origin, Frame.Y, FVector::UpVector).AboutZ(FMath::DegreesToRadians(P[2]->AsNumber()));
					Add(Tile.Furniture, LampInfo->Id, Spot.ToUE(), WbWeather::ForPlaced(*LampInfo, FVector(World.X, World.Y, Ground)));
					++Tile.Lamps;
				}
			}
		}
		Place(Key, Tile);
	};
	if (bLocal)
	{
		// The tiles whose road changed and those beside them (a neighbour's edges and crossing can follow it).
		TSet<FIntPoint> Look;
		Look.Reserve(Near->Num() * 9);
		for (const FIntPoint& P : *Near) { for (int32 OY = -1; OY <= 1; ++OY) { for (int32 OX = -1; OX <= 1; ++OX) { Look.Add(P + FIntPoint(OX, OY)); } } }
		for (const FIntPoint& P : Look)
		{
			const int32 I = Net.IndexAt(P.X, P.Y);
			if (I != INDEX_NONE) { Lay(Net.Tiles()[I]); continue; }
			if (const FLaidTile* Gone = LaidTiles.Find(P)) { Lift(P, *Gone); LaidTiles.Remove(P); ++Relaid; }   // its road is gone
		}
	}
	else
	{
		TSet<FIntPoint> Seen;
		Seen.Reserve(Net.Tiles().Num());
		for (const FWbRoadTile& T : Net.Tiles()) { Seen.Add(FIntPoint(T.X, T.Y)); Lay(T); }
		// Tiles whose road is gone.
		for (auto It = LaidTiles.CreateIterator(); It; ++It) { if (!Seen.Contains(It.Key())) { Lift(It.Key(), It.Value()); It.RemoveCurrent(); ++Relaid; } }
	}
	// Everything again the first time and when much has changed (a new era's surfaces or lamps); else the dirty chunks,
	// each from the tiles with pieces in it.
	const bool bAll = bFirst || Relaid * 4 > LaidTiles.Num();
	const auto Put = [](TMap<FName, FWbRailBatch>& Into, const FInst& I)
	{
		FWbRailBatch& B = Into.FindOrAdd(I.Mesh);
		B.Transforms.Add(I.Xf);
		B.Custom.Append(I.Custom, WbWeather::NumFloats);
	};
	if (bAll)
	{
		for (const TPair<FIntPoint, FLaidTile>& Pair : LaidTiles)
		{
			for (const FInst& I : Pair.Value.Modules) { Put(Batches, I); }
			for (const FInst& I : Pair.Value.Furniture) { Put(Lamps, I); }
		}
	}
	else
	{
		for (const FIntPoint& C : DirtyModules)
		{
			const TSet<FIntPoint>* In = ModuleTiles.Find(C);
			if (!In) { continue; }
			for (const FIntPoint& Key : *In)
			{
				for (const FInst& I : LaidTiles.FindChecked(Key).Modules) { if (Modules.ChunkOf(I.Xf.GetLocation()) == C) { Put(Batches, I); } }
			}
		}
		for (const FIntPoint& C : DirtyFurniture)
		{
			const TSet<FIntPoint>* In = FurnitureTiles.Find(C);
			if (!In) { continue; }
			for (const FIntPoint& Key : *In)
			{
				for (const FInst& I : LaidTiles.FindChecked(Key).Furniture) { if (Furniture.ChunkOf(I.Xf.GetLocation()) == C) { Put(Lamps, I); } }
			}
		}
	}
	if (bAll || DirtyModules.Num() > 0) { Modules.Commit(Owner, Batches, WbWeather::NumFloats, true, nullptr, bAll ? nullptr : &DirtyModules); }
	if (bAll || DirtyFurniture.Num() > 0) { Furniture.Commit(Owner, Lamps, WbWeather::NumFloats, true, nullptr, bAll ? nullptr : &DirtyFurniture); }
	UE_LOG(LogWb, Display, TEXT("LogWb: roads: %d modules for %d, %d of %d tiles looked at laid anew (%d tiles without their module yet, %d straights narrowed to their street's width), %d lamps, %d street trees, %d chunks written, %.1f ms"),
		LaidCount, Year, Relaid, Looked, MissingCount, NarrowedCount, LampCount, TreeCount, bAll ? -1 : DirtyModules.Num() + DirtyFurniture.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}
