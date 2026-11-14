#include "WbRoads.h"
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbMapData.h"
#include "WbRailAssets.h"
#include "WbWeather.h"

#include "Dom/JsonObject.h"
#include "wb/map.h"

using namespace WbRoad;

void FWbRoadNet::Build(const wb::Map& Rails, const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	Roads.Reset();
	Index.Reset();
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
	// The kit's lanes: an earth lane is one track wide (oncoming carts pass close), setts 4.5 m, tarmac 6.0 m,
	// a main road 7.3 m.
	switch (ESurface(T.Surface))
	{
	case ESurface::Earth:
	case ESurface::Gravel: return 0.75;
	case ESurface::Cobbles: return 1.15;
	case ESurface::Tarmac: return 1.5;
	default: return T.Class >= 3 ? 1.85 : 1.5;
	}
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
	// A cubic from lane to lane: a straight is a line, a turn a near-circular sweep, a dead end a loop round its head.
	double K = 0.0;
	if (In == Out) { K = 4.5; }
	else if (FVector2D::DotProduct(DirIn, DirOut) > 0.5) { K = FVector2D::Distance(P0, P3) / 3.0; }
	else { K = FVector2D::Distance(P0, P3) * 0.39; }
	const FVector2D P1 = P0 + DirIn * K, P2 = P3 - DirOut * K;
	FWay Way;
	constexpr int32 Steps = 12;
	for (int32 I = 0; I <= Steps; ++I)
	{
		const double T = double(I) / Steps, U = 1.0 - T;
		const FVector2D P = P0 * (U * U * U) + P1 * (3.0 * U * U * T) + P2 * (3.0 * U * T * T) + P3 * (T * T * T);
		Way.Along.Add(Way.Points.Num() == 0 ? 0.0 : Way.Along.Last() + FVector2D::Distance(Way.Points.Last(), P));
		Way.Points.Add(P);
	}
	Way.Length = Way.Along.Last();
	return Ways.Add(Key, MoveTemp(Way));
}

double FWbRoadNet::WayLength(const FWbRoadTile& T, int32 In, int32 Out) const
{
	return WayOf(In, Out, LaneOffset(T)).Length;
}

void FWbRoadNet::WayPoint(const FWbRoadTile& T, int32 In, int32 Out, double S, FVector2D& OutPos, FVector2D& OutDir) const
{
	const FWay& Way = WayOf(In, Out, LaneOffset(T));
	const double C = FMath::Clamp(S, 0.0, Way.Length);
	int32 I = 1;
	while (I < Way.Along.Num() - 1 && Way.Along[I] < C) { ++I; }
	const double Seg = FMath::Max(Way.Along[I] - Way.Along[I - 1], 1e-6);
	const double F = FMath::Clamp((C - Way.Along[I - 1]) / Seg, 0.0, 1.0);
	OutPos = T.Centre() + FMath::Lerp(Way.Points[I - 1], Way.Points[I], F);
	OutDir = (Way.Points[I] - Way.Points[I - 1]).GetSafeNormal();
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
	switch (ESurface(Surface))
	{
	case ESurface::Earth:
	case ESurface::Gravel: return FName(TEXT("lane"));
	case ESurface::Cobbles: return FName(TEXT("cobble"));
	case ESurface::Tarmac: return FName(TEXT("tarmac"));
	default: return FName(T.Class >= 3 ? TEXT("main") : TEXT("tarmac"));
	}
}

FName FWbRoadKit::KindFor(uint8 Edges, int32& OutTurns)
{
	// The modules as modelled (S 0, E 1, N 2, W 3): a quarter turn anticlockwise takes edge e to e + 1.
	static const TPair<const TCHAR*, uint8> Kinds[] = { { TEXT("straight"), 1 | 4 }, { TEXT("curve"), 1 | 2 }, { TEXT("t"), 8 | 2 | 1 }, { TEXT("x"), 15 }, { TEXT("end"), 1 } };
	for (const TPair<const TCHAR*, uint8>& K : Kinds)
	{
		uint8 Mask = K.Value;
		for (int32 Turn = 0; Turn < 4; ++Turn)
		{
			if (Mask == Edges) { OutTurns = Turn; return FName(K.Key); }
			Mask = uint8(((Mask << 1) | (Mask >> 3)) & 15);
		}
	}
	OutTurns = 0;
	return NAME_None;
}

void FWbRoadKit::Build(AActor* Owner, const FWbRoadNet& Net, int32 Year, TFunctionRef<double(double X, double Y)> GroundAt, bool bDecadePaves)
{
	FWbAssets& Assets = FWbAssets::Get();
	TMap<FName, FWbRailBatch> Batches, Lamps;
	LaidCount = MissingCount = 0;
	const FVector Origin = WbRail::Origin();
	const TCHAR* Lamp = Year < 1925 ? TEXT("prop_road_lamp_gas") : Year < 1955 ? TEXT("prop_road_lamp_1930") : Year < 2000 ? TEXT("prop_road_lamp_1960") : TEXT("prop_road_lamp_led");
	const FWbAssetInfo* LampInfo = Assets.Find(FName(Lamp));
	for (const FWbRoadTile& T : Net.Tiles())
	{
		if (T.bCrossing) { continue; }   // a level crossing keeps the ground's lane under the track until the kit has a crossing deck
		int32 Turns = 0;
		const FName Kind = KindFor(T.Edges, Turns);
		if (Kind.IsNone()) { continue; }
		const FName Surface = SurfaceName(T, Year, Net.IsFromCore() && !bDecadePaves);
		const FName Id(*FString::Printf(TEXT("road_%s_%s"), *Surface.ToString(), *Kind.ToString()));
		const FWbAssetInfo* Info = Assets.Find(Id);
		if (!Info) { ++MissingCount; continue; }
		// On the ground's plane at the tile: its height in the middle and its slope across three metres either way.
		const FVector2D C = T.Centre();
		const double Z = GroundAt(C.X, C.Y);
		const double DzDx = (GroundAt(C.X + 3.0, C.Y) - GroundAt(C.X - 3.0, C.Y)) / 6.0;
		const double DzDy = (GroundAt(C.X, C.Y + 3.0) - GroundAt(C.X, C.Y - 3.0)) / 6.0;
		const FVector Up = FVector(-DzDx, -DzDy, 1.0).GetSafeNormal();
		static const FVector2D North[4] = { FVector2D(0, 1), FVector2D(-1, 0), FVector2D(0, -1), FVector2D(1, 0) };   // the module's +Y after its turns
		const FWbRailFrame Frame = FWbRailFrame::Along(FVector(C.X, C.Y, Z) - Origin, FVector(North[Turns].X, North[Turns].Y, North[Turns].X * DzDx + North[Turns].Y * DzDy), Up);
		FWbRailBatch& B = Batches.FindOrAdd(Id);
		B.Transforms.Add(Frame.ToUE());
		const int32 At = B.Custom.AddUninitialized(WbWeather::NumFloats);
		WbWeather::Fill(&B.Custom[At], 0.5f, 1.0f, WbWeather::ForPlaced(*Info, FVector(C.X, C.Y, Z)));
		++LaidCount;
		// The era's lamps on every other street tile's furniture spots (not on a country lane).
		const TArray<TSharedPtr<FJsonValue>>* Spots = nullptr;
		if (!LampInfo || Surface == FName(TEXT("lane")) || ((T.X + T.Y) & 1) != 0 || !Info->Sidecar.IsValid() || !Info->Sidecar->TryGetArrayField(TEXT("furniture"), Spots)) { continue; }
		for (const TSharedPtr<FJsonValue>& V : *Spots)
		{
			const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
			if (P.Num() < 3) { continue; }
			const FVector Local(P[0]->AsNumber(), P[1]->AsNumber(), 0.0);
			const FVector World = Frame.Point(Local) + Origin;
			const double Ground = GroundAt(World.X, World.Y);
			// The spot's turn (0: facing -Y, the road) on top of the module's.
			const FWbRailFrame Spot = FWbRailFrame::Along(FVector(World.X, World.Y, Ground) - Origin, Frame.Y, FVector::UpVector).AboutZ(FMath::DegreesToRadians(P[2]->AsNumber()));
			FWbRailBatch& L = Lamps.FindOrAdd(LampInfo->Id);
			L.Transforms.Add(Spot.ToUE());
			const int32 LAt = L.Custom.AddUninitialized(WbWeather::NumFloats);
			WbWeather::Fill(&L.Custom[LAt], 0.5f, 1.0f, WbWeather::ForPlaced(*LampInfo, FVector(World.X, World.Y, Ground)));
		}
	}
	Modules.Commit(Owner, Batches, WbWeather::NumFloats);
	Furniture.Commit(Owner, Lamps, WbWeather::NumFloats);
	UE_LOG(LogWb, Display, TEXT("LogWb: roads: %d modules laid for %d (%d tiles without their module yet), %d lamps"), LaidCount, Year, MissingCount, Lamps.Contains(FName(Lamp)) ? Lamps[FName(Lamp)].Transforms.Num() : 0);
}
