#include "WbRoads.h"
#include "WbMapData.h"

using namespace WbRoad;

void FWbRoadNet::Build(const FWbMapData& Map, TFunctionRef<bool(int32 X, int32 Y)> HasTrack)
{
	Roads.Reset();
	Index.Reset();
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
