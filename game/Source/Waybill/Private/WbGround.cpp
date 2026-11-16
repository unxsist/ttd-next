#include "WbGround.h"
#include "WbTune.h"   // roads-engine: ground.road_chords
#include "WbAssets.h"
#include "WbCommon.h"
#include "WbLand.h"
#include "WbSimBridge.h"

#include "Async/ParallelFor.h"

namespace
{
	FORCEINLINE uint32 GroundMix(uint32 H)
	{
		H ^= H >> 16; H *= 0x7FEB352Du; H ^= H >> 15; H *= 0x846CA68Bu; H ^= H >> 16;
		return H;
	}

	void GroundBoxBlur(TArray<float>& A, int32 N, int32 Radius)
	{
		TArray<float> Tmp;
		Tmp.SetNumUninitialized(N * N);
		const float Inv = 1.0f / float(2 * Radius + 1);
		for (int32 Y = 0; Y < N; ++Y)
		{
			float Sum = 0.0f;
			for (int32 K = -Radius; K <= Radius; ++K) { Sum += A[Y * N + FMath::Clamp(K, 0, N - 1)]; }
			for (int32 X = 0; X < N; ++X)
			{
				Tmp[Y * N + X] = Sum * Inv;
				Sum += A[Y * N + FMath::Min(X + Radius + 1, N - 1)] - A[Y * N + FMath::Max(X - Radius, 0)];
			}
		}
		for (int32 X = 0; X < N; ++X)
		{
			float Sum = 0.0f;
			for (int32 K = -Radius; K <= Radius; ++K) { Sum += Tmp[FMath::Clamp(K, 0, N - 1) * N + X]; }
			for (int32 Y = 0; Y < N; ++Y)
			{
				A[Y * N + X] = Sum * Inv;
				Sum += Tmp[FMath::Min(Y + Radius + 1, N - 1) * N + X] - Tmp[FMath::Max(Y - Radius, 0) * N + X];
			}
		}
	}

	bool GroundIsRoad(uint8 K)
	{
		return K == uint8(EWbGround::RoadCobble) || K == uint8(EWbGround::LaneDirt) || K == uint8(EWbGround::Paving) || K == uint8(EWbGround::Gravel);
	}
	bool GroundIsWorked(uint8 K) { return K >= uint8(EWbGround::Pasture) && K <= uint8(EWbGround::FieldPloughed); }
	/** 0 natural cover (soft changes, no line between them), 1 worked field, 2 road or yard, 3 water. */
	int32 GroundClass(uint8 K)
	{
		if (K == uint8(EWbGround::Water)) { return 3; }
		if (GroundIsRoad(K)) { return 2; }
		return GroundIsWorked(K) ? 1 : 0;
	}

	/** A map offset from a point in an object's own space (Blender metres: x east, y north when unrotated). */
	FVector2D GroundObjectToMap(const FWbMapObject& O, double LX, double LY)
	{
		const double A = FMath::DegreesToRadians(double(O.Bearing) - 180.0);
		const double C = FMath::Cos(A), S = FMath::Sin(A);
		return FVector2D(O.Pos.X + (LX * C + LY * S) * O.Scale, O.Pos.Y + (-LX * S + LY * C) * O.Scale);
	}
}

void FWbGround::SplatSegment(FWbField& Field, const FVector2D& A, const FVector2D& B, float MaxD) const
{
	const int32 I0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(A.X, B.X) - MaxD - Min) / Cell), 0, N - 1);
	const int32 I1 = FMath::Clamp(FMath::CeilToInt32((FMath::Max(A.X, B.X) + MaxD - Min) / Cell), 0, N - 1);
	const int32 J0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(A.Y, B.Y) - MaxD - MinYM) / Cell), 0, N - 1);
	const int32 J1 = FMath::Clamp(FMath::CeilToInt32((FMath::Max(A.Y, B.Y) + MaxD - MinYM) / Cell), 0, N - 1);
	const FVector2D AB = B - A;
	const double L2 = AB.SizeSquared();
	for (int32 J = J0; J <= J1; ++J)
	{
		for (int32 I = I0; I <= I1; ++I)
		{
			const FVector2D P(Min + (I + 0.5) * Cell, MinYM + (J + 0.5) * Cell);
			const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
			const float D = float((A + AB * T - P).Size());
			FFloat16& F = Field[J * N + I];
			F = FMath::Min(float(F), D);
		}
	}
}

void FWbGround::SplatBox(FWbField& Field, const FVector2D& Centre, const FVector2D& LocalMin, const FVector2D& LocalMax, double YawCw, float MaxD) const
{
	const double Reach = FMath::Max(LocalMin.Size(), LocalMax.Size()) + MaxD;
	const int32 I0 = FMath::Clamp(FMath::FloorToInt32((Centre.X - Reach - Min) / Cell), 0, N - 1);
	const int32 I1 = FMath::Clamp(FMath::CeilToInt32((Centre.X + Reach - Min) / Cell), 0, N - 1);
	const int32 J0 = FMath::Clamp(FMath::FloorToInt32((Centre.Y - Reach - MinYM) / Cell), 0, N - 1);
	const int32 J1 = FMath::Clamp(FMath::CeilToInt32((Centre.Y + Reach - MinYM) / Cell), 0, N - 1);
	const double C = FMath::Cos(YawCw), S = FMath::Sin(YawCw);
	for (int32 J = J0; J <= J1; ++J)
	{
		for (int32 I = I0; I <= I1; ++I)
		{
			const double DX = Min + (I + 0.5) * Cell - Centre.X, DY = MinYM + (J + 0.5) * Cell - Centre.Y;
			const double LX = DX * C - DY * S, LY = DX * S + DY * C;
			const double OX = FMath::Max3(LocalMin.X - LX, LX - LocalMax.X, 0.0), OY = FMath::Max3(LocalMin.Y - LY, LY - LocalMax.Y, 0.0);
			FFloat16& F = Field[J * N + I];
			F = FMath::Min(float(F), float(FMath::Sqrt(OX * OX + OY * OY)));
		}
	}
}

void FWbGround::SplatCapsule(FWbField& Field, const FVector2D& A, const FVector2D& B, double R0, double R1, float Value) const
{
	const int32 I0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(A.X, B.X) - R1 - Min) / Cell), 0, N - 1);
	const int32 I1 = FMath::Clamp(FMath::CeilToInt32((FMath::Max(A.X, B.X) + R1 - Min) / Cell), 0, N - 1);
	const int32 J0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(A.Y, B.Y) - R1 - MinYM) / Cell), 0, N - 1);
	const int32 J1 = FMath::Clamp(FMath::CeilToInt32((FMath::Max(A.Y, B.Y) + R1 - MinYM) / Cell), 0, N - 1);
	const FVector2D AB = B - A;
	const double L2 = AB.SizeSquared();
	for (int32 J = J0; J <= J1; ++J)
	{
		for (int32 I = I0; I <= I1; ++I)
		{
			const FVector2D P(Min + (I + 0.5) * Cell, MinYM + (J + 0.5) * Cell);
			const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
			const double D = (A + AB * T - P).Size();
			const float V = Value * float(1.0 - FMath::SmoothStep(R0, R1, D));
			FFloat16& F = Field[J * N + I];
			F = FMath::Max(float(F), V);
		}
	}
}

float FWbGround::Sample(const FWbField& Field, double X, double Y, float Outside) const
{
	if (N <= 1 || Field.Num() != N * N)
	{
		return Outside;
	}
	const double U = (X - Min) / Cell - 0.5, V = (Y - MinYM) / Cell - 0.5;
	if (U < 0.0 || V < 0.0 || U > N - 1.0 || V > N - 1.0)
	{
		return Outside;
	}
	const int32 I = FMath::Min(FMath::FloorToInt32(U), N - 2), J = FMath::Min(FMath::FloorToInt32(V), N - 2);
	const float FX = float(U - I), FY = float(V - J);
	const FFloat16* R0 = &Field[J * N + I];
	const FFloat16* R1 = R0 + N;
	return FMath::Lerp(FMath::Lerp(float(R0[0]), float(R0[1]), FX), FMath::Lerp(float(R1[0]), float(R1[1]), FX), FY);
}

FWbGround::FParcel FWbGround::ParcelAt(double X, double Y) const
{
	if (Map)
	{
		const int32 TX = FMath::FloorToInt32(X / 8.0), TY = FMath::FloorToInt32(Y / 8.0);
		if (Map->HasTile(TX, TY) && TileParcel.Num() == Map->W * Map->H)
		{
			return Parcels[TileParcel[Map->TileIndex(TX, TY)]];
		}
	}
	// Beyond the map: fields about 100 m across, each with its own look.
	const uint32 H = GroundMix(uint32(FMath::FloorToInt32(X / 96.0)) * 73856093u ^ uint32(FMath::FloorToInt32(Y / 80.0)) * 19349663u);
	FParcel P;
	P.Tone = uint8(H >> 8);
	P.Date = uint8(H >> 16);
	P.Angle = uint8(((H & 1u) ? 128 : 0) + int32((H >> 4) & 7u));
	P.Hash = uint8(H >> 24);
	return P;
}

void FWbGround::Build(const FWbLand& Land, const TArray<FWbTrackLine>& TrackLines, const FBox2D& Window)
{
	const double T0 = FPlatformTime::Seconds();
	const FWbMapData& M = Land.GetMap();
	Map = &M;
	const double MapSize = FMath::Max(M.SizeX(), M.SizeY());
	bWindowed = Window.bIsValid;
	if (Window.bIsValid)
	{
		// big maps and memory: only a square round the camera, aligned to whole cells.
		N = FMath::Max(8, FMath::RoundToInt32(FMath::Max(Window.GetSize().X, Window.GetSize().Y) / Cell));
		Min = FMath::FloorToDouble(Window.Min.X / Cell) * Cell;
		MinYM = FMath::FloorToDouble(Window.Min.Y / Cell) * Cell;
	}
	else
	{
		N = FMath::RoundToInt32((MapSize + 2.0 * Margin) / Cell);
		Min = -Margin;
		MinYM = -Margin;
	}
	Edge.Init(FFloat16(MaxEdge), N * N);
	Barrier.Init(FFloat16(MaxBarrier), N * N);
	Road.Init(FFloat16(24.0f), N * N);
	Track.Init(FFloat16(MaxTrack), N * N);
	Building.Init(FFloat16(MaxBuilding), N * N);
	Tree.Init(FFloat16(0.0f), N * N);
	Wear.Init(FFloat16(0.0f), N * N);
	Wet.Init(FFloat16(0.0f), N * N);
	Gates.Reset();
	FWbAssets& Assets = FWbAssets::Get();

	// ---- Hedges, fences and walls: lines of 8 m pieces. Where one stands on a tile edge it divides two fields;
	// where it runs free across the tiles it is still the boundary the ground follows (see the material's "push").
	TArray<uint8> BlockE, BlockN;     // the east edge / the north edge of a tile is closed
	BlockE.SetNumZeroed(M.W * M.H);
	BlockN.SetNumZeroed(M.W * M.H);
	FWbField FreeBarrier;        // distance to barriers that do not stand on a tile edge
	FreeBarrier.Init(FFloat16(MaxBarrier), N * N);
	struct FLine { FVector2D A, B; };
	TArray<FLine> FreeLines;
	int32 OnEdge = 0;
	for (const FWbMapObject& O : M.Objects)
	{
		const FString Id = O.Asset.ToString();
		if (!(Id.StartsWith(TEXT("hedge_")) || Id.StartsWith(TEXT("prop_rail_fence")) || Id.StartsWith(TEXT("prop_village_fence")) || Id.StartsWith(TEXT("prop_village_wall"))))
		{
			continue;
		}
		// The piece runs along its mesh's longer side (hedges along y), turned with the object.
		bool bAlongX = false;
		const FWbAssetInfo* Info = Assets.Resolve(O.Asset);
		if (Info && Info->BoundsM.IsValid)
		{
			const FVector Size = Info->BoundsM.GetSize();
			bAlongX = Size.X > Size.Y;
		}
		else
		{
			// Not imported: a piece on a tile edge runs along that edge.
			const double GX = O.Pos.X / 8.0, GY = O.Pos.Y / 8.0;
			const bool bOnLineX = FMath::Abs(GX - FMath::RoundToDouble(GX)) < FMath::Abs(GY - FMath::RoundToDouble(GY));     // on a line x = 8k: runs north-south
			const double A = FMath::DegreesToRadians(double(O.Bearing) - 180.0);
			const bool bYIsNorthSouth = FMath::Abs(FMath::Cos(A)) > 0.707;
			bAlongX = bOnLineX != bYIsNorthSouth;
		}
		const FVector2D A = GroundObjectToMap(O, bAlongX ? -4.0 : 0.0, bAlongX ? 0.0 : -4.0), B = GroundObjectToMap(O, bAlongX ? 4.0 : 0.0, bAlongX ? 0.0 : 4.0);
		SplatSegment(Barrier, A, B, MaxBarrier);
		const FVector2D Mid = (A + B) * 0.5, Dir = (B - A).GetSafeNormal();
		const double GX = Mid.X / 8.0, GY = Mid.Y / 8.0;
		const double DX = FMath::Abs(GX - FMath::RoundToDouble(GX)) * 8.0, DY = FMath::Abs(GY - FMath::RoundToDouble(GY)) * 8.0;
		if (DX < 0.4 && FMath::Abs(Dir.X) < 0.08)
		{
			const int32 TX = FMath::RoundToInt32(GX) - 1, TY = FMath::FloorToInt32(GY);
			if (M.HasTile(TX, TY)) { BlockE[M.TileIndex(TX, TY)] = 1; }
			++OnEdge;
		}
		else if (DY < 0.4 && FMath::Abs(Dir.Y) < 0.08)
		{
			const int32 TX = FMath::FloorToInt32(GX), TY = FMath::RoundToInt32(GY) - 1;
			if (M.HasTile(TX, TY)) { BlockN[M.TileIndex(TX, TY)] = 1; }
			++OnEdge;
		}
		else
		{
			SplatSegment(FreeBarrier, A, B, MaxBarrier);
			FreeLines.Add({ A, B });
		}
		if (Id.StartsWith(TEXT("hedge_gap")))
		{
			FGate G;
			G.Pos = Mid;
			G.Through = FVector2D(-Dir.Y, Dir.X);
			Gates.Add(G);
		}
	}
	// perf-cpu: the hedges and walls the core keeps as tile bits (FWbMapData::Hedge, docs/core/api.md 23.3), over the
	// fields' square only: a south edge closes the tile below's north edge, a west edge the tile to the left's east edge,
	// and a diagonal is a boundary across the tiles.
	if (M.Hedge.Num() == M.W * M.H)
	{
		const int32 TX0 = FMath::Max(0, FMath::FloorToInt32(Min / 8.0) - 1), TY0 = FMath::Max(0, FMath::FloorToInt32(MinYM / 8.0) - 1);
		const int32 TX1 = FMath::Min(M.W - 1, FMath::CeilToInt32((Min + N * Cell) / 8.0) + 1), TY1 = FMath::Min(M.H - 1, FMath::CeilToInt32((MinYM + N * Cell) / 8.0) + 1);
		for (int32 TY = TY0; TY <= TY1; ++TY)
		{
			for (int32 TX = TX0; TX <= TX1; ++TX)
			{
				const uint8 H = M.Hedge[M.TileIndex(TX, TY)];
				if (H == 0) { continue; }
				if (H & 3)
				{
					SplatSegment(Barrier, FVector2D(TX * 8.0, TY * 8.0), FVector2D(TX * 8.0 + 8.0, TY * 8.0), MaxBarrier);
					if (M.HasTile(TX, TY - 1)) { BlockN[M.TileIndex(TX, TY - 1)] = 1; }
					++OnEdge;
				}
				if ((H >> 2) & 3)
				{
					SplatSegment(Barrier, FVector2D(TX * 8.0, TY * 8.0), FVector2D(TX * 8.0, TY * 8.0 + 8.0), MaxBarrier);
					if (M.HasTile(TX - 1, TY)) { BlockE[M.TileIndex(TX - 1, TY)] = 1; }
					++OnEdge;
				}
				if ((H >> 4) & 3)
				{
					const bool bNwSe = (H & 0x40) != 0;
					const FVector2D A(TX * 8.0, TY * 8.0 + (bNwSe ? 8.0 : 0.0)), B(TX * 8.0 + 8.0, TY * 8.0 + (bNwSe ? 0.0 : 8.0));
					SplatSegment(Barrier, A, B, MaxBarrier);
					SplatSegment(FreeBarrier, A, B, MaxBarrier);
					FreeLines.Add({ A, B });
				}
			}
		}
	}

	// ---- Parcels: worked ground of one kind and one variant that touches without a barrier between.
	// Natural cover ignores the tile's variant (the map gives every tile of grass its own tone,
	// which would show as tiles): its variety comes from the material.
	TileParcel.Init(-1, M.W * M.H);
	Parcels.Reset();
	// parks item: the kinds as drawn (a town's yards and greens over the fields it was built on), so no old field's
	// parcel, margin or headland shows through a lawn, a park or a block of back gardens.
	TArray<uint8> Drawn;
	Drawn.SetNumUninitialized(M.W * M.H);
	ParallelFor(M.H, [&](int32 Y) { for (int32 X = 0; X < M.W; ++X) { const int32 I = Y * M.W + X; Drawn[I] = Land.YardGround(X, Y, M.Ground[I]); } });
	auto Key = [&M, &Drawn](int32 I) { const uint8 K = Drawn[I]; return GroundIsWorked(K) ? ((int32(K) << 8) | M.GroundVar[I]) : (int32(K) << 8); };
	TArray<int32> Stack;
	for (int32 Start = 0; Start < M.W * M.H; ++Start)
	{
		if (TileParcel[Start] >= 0)
		{
			continue;
		}
		const int32 Id = Parcels.Num();
		const int32 K = Key(Start);
		const uint8 Kind = Drawn[Start], Var = M.GroundVar[Start];
		FParcel P;
		P.Kind = Kind;
		const uint32 H = GroundMix(uint32(Start) * 2654435761u + uint32(Kind) * 97u);
		P.Hash = uint8(H >> 24);
		P.Date = uint8(H >> 8);
		if (GroundIsWorked(Kind))
		{
			P.Tone = uint8((Var >> 4) * 17);
			P.Stage = uint8((Var >> 2) & 3);
			static const int32 RowAngle[4] = { 0, 128, 64, 192 };     // east-west, north-south, NE-SW, NW-SE
			P.Angle = uint8((RowAngle[Var & 3] + int32((H >> 16) & 3u) - 1) & 255);
		}
		else
		{
			P.Tone = Kind == uint8(EWbGround::Garden) ? uint8(H >> 16) : uint8(128);
			P.Angle = uint8(H);
		}
		Stack.Reset();
		Stack.Add(Start);
		TileParcel[Start] = Id;
		while (Stack.Num() > 0)
		{
			const int32 I = Stack.Pop(EAllowShrinking::No);
			++P.Tiles;
			const int32 X = I % M.W, Y = I / M.W;
			auto Visit = [&](int32 NX, int32 NY, bool bBlocked)
			{
				if (bBlocked || !M.HasTile(NX, NY)) { return; }
				const int32 NI = M.TileIndex(NX, NY);
				if (TileParcel[NI] < 0 && Key(NI) == K) { TileParcel[NI] = Id; Stack.Add(NI); }
			};
			Visit(X + 1, Y, BlockE[I] != 0);
			Visit(X, Y + 1, BlockN[I] != 0);
			Visit(X - 1, Y, X > 0 && BlockE[I - 1] != 0);
			Visit(X, Y - 1, Y > 0 && BlockN[I - M.W] != 0);
		}
		Parcels.Add(P);
	}

	// ---- Field boundaries: where the margin, the verge and the headland are measured from.
	auto IsBoundary = [&](int32 A, int32 B, bool bBlocked)
	{
		const int32 CA = GroundClass(Drawn[A]), CB = GroundClass(Drawn[B]);
		if (CA == 3 || CB == 3) { return false; }           // the shore has its own bank
		if (bBlocked) { return true; }
		if (TileParcel[A] == TileParcel[B]) { return false; }
		if (CA == 2 && CB == 2) { return false; }           // street against yard
		if (CA == 0 && CB == 0) { return false; }           // grass into meadow into wood: a soft change, no line
		return true;
	};
	int32 Boundaries = 0;
	for (int32 Y = 0; Y < M.H; ++Y)
	{
		for (int32 X = 0; X < M.W; ++X)
		{
			const int32 I = M.TileIndex(X, Y);
			// (not where a free hedge runs within reach: there the hedge is the boundary, not the tile steps under it)
			if (X + 1 < M.W && IsBoundary(I, I + 1, BlockE[I] != 0) && (BlockE[I] != 0 || Sample(FreeBarrier, (X + 1) * 8.0, Y * 8.0 + 4.0, MaxBarrier) > 6.0f))
			{
				SplatSegment(Edge, FVector2D((X + 1) * 8.0, Y * 8.0), FVector2D((X + 1) * 8.0, (Y + 1) * 8.0), MaxEdge);
				++Boundaries;
			}
			if (Y + 1 < M.H && IsBoundary(I, I + M.W, BlockN[I] != 0) && (BlockN[I] != 0 || Sample(FreeBarrier, X * 8.0 + 4.0, (Y + 1) * 8.0, MaxBarrier) > 6.0f))
			{
				SplatSegment(Edge, FVector2D(X * 8.0, (Y + 1) * 8.0), FVector2D((X + 1) * 8.0, (Y + 1) * 8.0), MaxEdge);
				++Boundaries;
			}
		}
	}

	for (const FLine& L : FreeLines)
	{
		SplatSegment(Edge, L.A, L.B, MaxEdge);
	}
	Boundaries += FreeLines.Num();

	const bool bCoreChords = FWbTune::Get().F(TEXT("ground.road_chords"), 1.0f) > 0.5f;   // roads-engine
	// ---- Lanes and streets: a line through the middle of each road tile towards its road neighbours.
	// A lane turning a corner sweeps round it. Yards and squares are road all over.
	for (int32 Y = 0; Y < M.H; ++Y)
	{
		for (int32 X = 0; X < M.W; ++X)
		{
			const uint8 K = M.Ground[M.TileIndex(X, Y)];
			const FVector2D C(X * 8.0 + 4.0, Y * 8.0 + 4.0);
			if (K == uint8(EWbGround::Paving) || K == uint8(EWbGround::Gravel))
			{
				SplatBox(Road, C, FVector2D(-4.0, -4.0), FVector2D(4.0, 4.0), 0.0, 24.0f);
				continue;
			}
			if (K != uint8(EWbGround::RoadCobble) && K != uint8(EWbGround::LaneDirt))
			{
				continue;
			}
			static const int32 DX[4] = { 1, 0, -1, 0 }, DY[4] = { 0, 1, 0, -1 };
			bool bTo[4];
			int32 Count = 0;
			for (int32 D = 0; D < 4; ++D)
			{
				const int32 NX = X + DX[D], NY = Y + DY[D];
				// A road that reaches the map edge goes on beyond it.
				bTo[D] = M.HasTile(NX, NY) ? GroundIsRoad(M.Ground[M.TileIndex(NX, NY)]) : true;
				Count += bTo[D] ? 1 : 0;
			}
			if (!M.HasTile(X + 1, Y) || !M.HasTile(X - 1, Y) || !M.HasTile(X, Y + 1) || !M.HasTile(X, Y - 1))
			{
				// At the edge only the way out counts when the tile has another neighbour already.
				int32 Inside = 0;
				for (int32 D = 0; D < 4; ++D) { Inside += (bTo[D] && M.HasTile(X + DX[D], Y + DY[D])) ? 1 : 0; }
				if (Inside >= 2) { for (int32 D = 0; D < 4; ++D) { bTo[D] = bTo[D] && M.HasTile(X + DX[D], Y + DY[D]); } }
				Count = 0;
				for (int32 D = 0; D < 4; ++D) { Count += bTo[D] ? 1 : 0; }
			}
			int32 Turn = -1;
			if (Count == 2)   // roads-engine: streets as well as lanes (the core's roads: two arms side by side are a chord)
			{
				for (int32 D = 0; D < 4; ++D) { if (bTo[D] && bTo[(D + 1) & 3]) { Turn = D; } }
			}
			// rail (county): a lane on the slant is a staircase of corner tiles. Where the next tile along either leg
			// turns too, the corner is one step of a slant, and the lane crosses it on the straight chord between
			// the middles of its two edges: E, N, E, N is then a straight lane, E, E, N, E, E a lane with a short
			// slant in it (docs/core/county.md, "For the engine"). A corner on its own keeps its sweep.
			bool bStep = false;
			if (Turn >= 0)
			{
				const auto TurnsToo = [&](int32 TX, int32 TY)
				{
					if (!M.HasTile(TX, TY) || M.Ground[M.TileIndex(TX, TY)] != uint8(EWbGround::LaneDirt)) { return false; }
					bool bN[4];
					int32 N = 0;
					for (int32 D = 0; D < 4; ++D)
					{
						const int32 NX = TX + DX[D], NY = TY + DY[D];
						bN[D] = M.HasTile(NX, NY) ? GroundIsRoad(M.Ground[M.TileIndex(NX, NY)]) : true;
						N += bN[D] ? 1 : 0;
					}
					if (N != 2) { return false; }
					for (int32 D = 0; D < 4; ++D) { if (bN[D] && bN[(D + 1) & 3]) { return true; } }
					return false;
				};
				bStep = TurnsToo(X + DX[Turn], Y + DY[Turn]) || TurnsToo(X + DX[(Turn + 1) & 3], Y + DY[(Turn + 1) & 3]);
			}
			// roads-engine: on the core's roads in eight directions (api.md 24) every two-armed bend is the chord between its
			// two edges' middles, as the road is drawn and driven: a staircase is a straight diagonal, a single corner a cut one.
			if (Turn >= 0 && (bStep || bCoreChords))
			{
				const FVector2D A(DX[Turn], DY[Turn]), B(DX[(Turn + 1) & 3], DY[(Turn + 1) & 3]);
				SplatSegment(Road, C + A * 4.0, C + B * 4.0, 24.0f);
			}
			else if (Turn >= 0)
			{
				// A quarter circle of 3 m radius between the two legs.
				const FVector2D A(DX[Turn], DY[Turn]), B(DX[(Turn + 1) & 3], DY[(Turn + 1) & 3]);
				const double R = 3.0;
				const FVector2D Pivot = C + (A + B) * R;
				SplatSegment(Road, C + A * 4.0, C + A * R, 24.0f);
				SplatSegment(Road, C + B * 4.0, C + B * R, 24.0f);
				FVector2D Prev = C + A * R;
				for (int32 S = 1; S <= 6; ++S)
				{
					const double T = (S / 6.0) * UE_HALF_PI;
					const FVector2D Next = Pivot - B * (R * FMath::Cos(T)) - A * (R * FMath::Sin(T));
					SplatSegment(Road, Prev, Next, 24.0f);
					Prev = Next;
				}
			}
			else
			{
				if (Count == 0) { SplatSegment(Road, C, C, 24.0f); }
				for (int32 D = 0; D < 4; ++D)
				{
					if (bTo[D]) { SplatSegment(Road, C, C + FVector2D(DX[D], DY[D]) * 4.0, 24.0f); }
				}
			}
		}
	}
	// rail (site fit): the lane runs on over made ground to the structure it leads to (a road bridge):
	// from the middle of the lane's last tile, where its own line stops short of the water.
	for (const FWbPad& Pad : M.Pads)
	{
		if (Pad.bCut) { continue; }
		const FVector2D Dir = (Pad.To - Pad.From).GetSafeNormal();
		if (!Pad.bDeck)
		{
			SplatSegment(Road, Pad.From - Dir * 4.0, Pad.To + Dir * 1.0, 24.0f);
			continue;
		}
		// Across a bridge's deck the same line, counted a little further off than it is: the carriageway
		// between the parapets is narrower than the street, and its surface must end inside them.
		const FVector2D AB = Pad.To - Pad.From;
		const double L2 = AB.SizeSquared();
		const int32 I0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(Pad.From.X, Pad.To.X) - 24.0 - Min) / Cell), 0, N - 1), I1 = FMath::Clamp(FMath::CeilToInt32((FMath::Max(Pad.From.X, Pad.To.X) + 24.0 - Min) / Cell), 0, N - 1);
		const int32 J0 = FMath::Clamp(FMath::FloorToInt32((FMath::Min(Pad.From.Y, Pad.To.Y) - 24.0 - MinYM) / Cell), 0, N - 1), J1 = FMath::Clamp(FMath::CeilToInt32((FMath::Max(Pad.From.Y, Pad.To.Y) + 24.0 - MinYM) / Cell), 0, N - 1);
		for (int32 J = J0; J <= J1; ++J)
		{
			for (int32 I = I0; I <= I1; ++I)
			{
				const FVector2D P(Min + (I + 0.5) * Cell, MinYM + (J + 0.5) * Cell);
				const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - Pad.From, AB) / L2, 0.0, 1.0) : 0.0;
				FFloat16& F = Road[J * N + I];
				F = FMath::Min(float(F), float((Pad.From + AB * T - P).Size()) + Pad.RoadNarrow);
			}
		}
	}

	// ---- The railway on the ground (not on bridges, not in tunnels).
	int32 TrackSegments = 0;
	for (const FWbTrackLine& Line : TrackLines)
	{
		for (int32 S = 0; S + 1 < Line.Samples.Num(); ++S)
		{
			const FWbTrackSample& A = Line.Samples[S];
			const FWbTrackSample& B = Line.Samples[S + 1];
			if (A.Layer == 0 && B.Layer == 0)
			{
				SplatSegment(Track, FVector2D(A.Pos.X, A.Pos.Y), FVector2D(B.Pos.X, B.Pos.Y), MaxTrack);
				++TrackSegments;
			}
		}
	}

	// ---- What stands on the land: walls to splash, crowns to shade, and everything that wears the grass.
	struct FDoor { FVector2D Pos; };
	TArray<FDoor> Doors;
	TArray<FVector2D> Troughs;
	for (const FWbMapObject& O : M.Objects)
	{
		const FString Id = O.Asset.ToString();
		const FWbAssetInfo* Info = Assets.Resolve(O.Asset);
		if (Id.StartsWith(TEXT("tree_")) || Id.StartsWith(TEXT("bush_")))
		{
			double R = Id.StartsWith(TEXT("tree_")) ? 4.0 : 1.2;
			if (Info)
			{
				for (const FWbAssetPart& Part : Info->Parts)
				{
					const FWbAssetInfo* Crown = Part.Kind == TEXT("foliage") ? Assets.Find(Part.Mesh) : nullptr;
					if (Crown && Crown->BoundsM.IsValid)
					{
						const FVector S = Crown->BoundsM.GetSize();
						R = 0.25 * (S.X + S.Y);
					}
				}
			}
			R *= O.Scale;
			SplatCapsule(Tree, O.Pos, O.Pos, R * 0.55, R * 1.05, 1.0f);
			continue;
		}
		if (Id.StartsWith(TEXT("hedge_")) || Id.StartsWith(TEXT("prop_rail_")) || Id.StartsWith(TEXT("prop_village_fence")) || Id.StartsWith(TEXT("prop_village_wall"))
			|| Id.StartsWith(TEXT("reeds_")) || Id.StartsWith(TEXT("lily_")) || Id.StartsWith(TEXT("rock_")) || Id.StartsWith(TEXT("bridge_")) || Id.StartsWith(TEXT("footbridge")) || O.bOnWater)
		{
			continue;
		}
		const bool bHasBounds = Info && Info->BoundsM.IsValid;
		if (O.FootW > 0)
		{
			// A building: its walls, from the mesh's own bounds (the footprint is the whole plot).
			FVector2D LMin(-O.FootW * 4.0 + 1.0, -O.FootH * 4.0 + 1.0), LMax(O.FootW * 4.0 - 1.0, O.FootH * 4.0 - 1.0);
			if (bHasBounds)
			{
				LMin = FVector2D(Info->BoundsM.Min.X, Info->BoundsM.Min.Y);
				LMax = FVector2D(Info->BoundsM.Max.X, Info->BoundsM.Max.Y);
			}
			SplatBox(Building, O.Pos, LMin, LMax, FMath::DegreesToRadians(double(O.Bearing) - 180.0), MaxBuilding);
			if (Info)
			{
				for (const auto& Anchor : Info->Anchors)
				{
					if (Anchor.Key.ToString().StartsWith(TEXT("door")))
					{
						Doors.Add({ GroundObjectToMap(O, Anchor.Value.X, Anchor.Value.Y) });
					}
				}
			}
			continue;
		}
		double R = 0.8;
		if (bHasBounds)
		{
			const FVector S = Info->BoundsM.GetSize();
			R = FMath::Clamp(0.25 * (S.X + S.Y), 0.3, 3.0);
		}
		if (Id.Contains(TEXT("water_trough")))
		{
			Troughs.Add(O.Pos);
			SplatCapsule(Wear, O.Pos, O.Pos, 1.2, 4.2, 1.0f);
			SplatCapsule(Wet, O.Pos, O.Pos, 0.8, 3.4, 0.9f);
		}
		else if (Id.StartsWith(TEXT("animal_")))
		{
			if (!Id.Contains(TEXT("duck"))) { SplatCapsule(Wear, O.Pos, O.Pos, 0.3, 1.7, Id.Contains(TEXT("sheep")) ? 0.28f : 0.40f); }
		}
		else if (Id.StartsWith(TEXT("person_")))
		{
			SplatCapsule(Wear, O.Pos, O.Pos, 0.2, 0.9, 0.30f);
		}
		else if (Id.StartsWith(TEXT("prop_life_")) || Id.StartsWith(TEXT("prop_village_")) || Id.StartsWith(TEXT("haystack")) || Id.StartsWith(TEXT("log_pile")))
		{
			if (Id.Contains(TEXT("lamp")) || Id.Contains(TEXT("postbox")) || Id.Contains(TEXT("signpost")) || Id.Contains(TEXT("scarecrow")))
			{
				SplatCapsule(Wear, O.Pos, O.Pos, 0.1, 0.8, 0.45f);
			}
			else
			{
				SplatCapsule(Wear, O.Pos, O.Pos, R * 0.8, R + 1.7, 0.62f);
				// Small things with a real size leave the ground bare under and beside them, like a wall does.
				if (R > 1.2 && bHasBounds)
				{
					SplatBox(Building, O.Pos, FVector2D(Info->BoundsM.Min.X, Info->BoundsM.Min.Y) * O.Scale, FVector2D(Info->BoundsM.Max.X, Info->BoundsM.Max.Y) * O.Scale,
						FMath::DegreesToRadians(double(O.Bearing) - 180.0), MaxBuilding);
				}
			}
		}
	}

	// Gateways: churned for a few metres either side, the mud of the field.
	for (const FGate& G : Gates)
	{
		SplatCapsule(Wear, G.Pos - G.Through * 5.5, G.Pos + G.Through * 5.5, 0.9, 3.4, 1.0f);
		SplatCapsule(Wear, G.Pos - G.Through * 9.0, G.Pos + G.Through * 9.0, 0.5, 5.5, 0.45f);
		SplatCapsule(Wet, G.Pos - G.Through * 3.0, G.Pos + G.Through * 3.0, 0.6, 3.0, 0.75f);
	}

	// A wandering trodden line between two points.
	auto Path = [this](const FVector2D& From, const FVector2D& To, double Width, float Value, uint32 Seed)
	{
		const FVector2D D = To - From;
		const double Len = D.Size();
		if (Len < 0.5) { return; }
		const FVector2D Dir = D / Len, Side(-Dir.Y, Dir.X);
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(Len / 1.5));
		const double Ph1 = (Seed & 255u) * 0.0246, Ph2 = ((Seed >> 8) & 255u) * 0.0246;
		const double Amp = FMath::Min(Len * 0.07, 2.4);
		FVector2D Prev = From;
		for (int32 S = 1; S <= Steps; ++S)
		{
			const double T = double(S) / Steps;
			const double Off = FMath::Sin(T * UE_PI) * (FMath::Sin(T * 5.1 + Ph1) * 0.65 + FMath::Sin(T * 11.3 + Ph2) * 0.35) * Amp;
			const FVector2D P = From + D * T + Side * Off;
			SplatCapsule(Wear, Prev, P, Width * 0.5, Width * 0.5 + 0.55, Value);
			Prev = P;
		}
	};

	// From every door, the way to the street.
	for (int32 DI = 0; DI < Doors.Num(); ++DI)
	{
		FVector2D P = Doors[DI].Pos;
		SplatCapsule(Wear, P, P, 0.5, 1.7, 0.9f);
		FVector2D Prev = P;
		for (int32 Step = 0; Step < 60; ++Step)
		{
			const float D0 = Sample(Road, P.X, P.Y, 24.0f);
			if (D0 < 1.4f || D0 > 22.0f) { break; }
			const FVector2D G(Sample(Road, P.X + 0.5, P.Y, 24.0f) - Sample(Road, P.X - 0.5, P.Y, 24.0f), Sample(Road, P.X, P.Y + 0.5, 24.0f) - Sample(Road, P.X, P.Y - 0.5, 24.0f));
			if (G.SizeSquared() < 1e-8) { break; }
			P -= G.GetSafeNormal() * 0.6;
			// Not through the house.
			if (Sample(Building, P.X, P.Y, MaxBuilding) < 0.15f && Step > 2) { break; }
			SplatCapsule(Wear, Prev, P, 0.3, 0.85, 0.85f);
			Prev = P;
		}
	}
	// From every trough to the nearest gate, and between gates of one field: stock walk the same line every day.
	for (int32 TI = 0; TI < Troughs.Num(); ++TI)
	{
		int32 Best = INDEX_NONE;
		double BestD = 90.0;
		for (int32 GI = 0; GI < Gates.Num(); ++GI)
		{
			const double D = (Gates[GI].Pos - Troughs[TI]).Size();
			if (D < BestD) { BestD = D; Best = GI; }
		}
		if (Best != INDEX_NONE) { Path(Troughs[TI], Gates[Best].Pos, 0.5, 0.8f, GroundMix(uint32(TI) + 17u)); }
	}
	for (int32 A = 0; A < Gates.Num(); ++A)
	{
		int32 Best = INDEX_NONE;
		double BestD = 70.0;
		for (int32 B = 0; B < Gates.Num(); ++B)
		{
			const double D = (Gates[B].Pos - Gates[A].Pos).Size();
			if (B != A && D > 6.0 && D < BestD) { BestD = D; Best = B; }
		}
		if (Best > A) { Path(Gates[A].Pos, Gates[Best].Pos, 0.45, 0.7f, GroundMix(uint32(A) * 31u + 5u)); }
	}

	// parks item: the parks' paths (FWbTownGreens) as wear, full in the middle and 0.5 at the path's edge: the material draws
	// a path where park ground is worn past a half (wb_ground.py), and nothing grows on it (AWbGroundCover skips wear).
	int32 ParkPaths = 0;
	if (Land.Greens.IsValid())
	{
		TArray<FWbGreenPath> Paths;
		Land.Greens->PathsIn(FBox2D(FVector2D(Min, MinYM), FVector2D(Min + N * Cell, MinYM + N * Cell)), Paths);
		const FBox2D Box(FVector2D(Min, MinYM), FVector2D(Min + N * Cell, MinYM + N * Cell));
		for (const FWbGreenPath& GP : Paths)
		{
			if (!Box.ExpandBy(4.0).IsInside(GP.A) && !Box.ExpandBy(4.0).IsInside(GP.B)) { continue; }   // (outside the square: nothing to draw)
			SplatCapsule(Wear, GP.A, GP.B, 0.0, 2.0 * GP.Half, 1.0f);
			++ParkPaths;
		}
		UE_LOG(LogWb, Display, TEXT("LogWb: ground: square from %.0f,%.0f (%.0f m): %d of %d park path pieces in it"), Min, MinYM, N * Cell, ParkPaths, Paths.Num());
	}

	// ---- Low and damp: hollows (lower than the ground around them) and flat ground beside water.
	{
		const int32 HN = N / 4;
		const double HCell = Cell * 4.0;
		TArray<float> H, Shore;
		H.SetNumUninitialized(HN * HN);
		Shore.SetNumZeroed(HN * HN);
		ParallelFor(HN, [&](int32 J)
		{
			for (int32 I = 0; I < HN; ++I)
			{
				const double X = Min + (I + 0.5) * HCell, Y = MinYM + (J + 0.5) * HCell;
				const float Z = float(Land.Height(X, Y));
				H[J * HN + I] = Z;
				float SD = 0.0f, WZ = 0.0f;
				if (Land.Shore(X, Y, SD, WZ) && SD < 16.0f)
				{
					Shore[J * HN + I] = float((1.0 - FMath::SmoothStep(0.15, 1.5, double(Z - WZ))) * (1.0 - FMath::SmoothStep(3.0, 16.0, double(SD))));
				}
			}
		});
		TArray<float> Around = H;
		GroundBoxBlur(Around, HN, 4);
		GroundBoxBlur(Around, HN, 4);
		TArray<float> Low;
		Low.SetNumUninitialized(HN * HN);
		for (int32 K = 0; K < HN * HN; ++K)
		{
			Low[K] = FMath::Max(FMath::Clamp((Around[K] - H[K] - 0.04f) * 2.4f, 0.0f, 1.0f), Shore[K] * 0.85f);
		}
		GroundBoxBlur(Low, HN, 1);
		ParallelFor(N, [&](int32 J)
		{
			const double V = FMath::Clamp((J + 0.5) / 4.0 - 0.5, 0.0, HN - 1.001);
			const int32 J0 = FMath::FloorToInt32(V);
			const float FY = float(V - J0);
			for (int32 I = 0; I < N; ++I)
			{
				const double U = FMath::Clamp((I + 0.5) / 4.0 - 0.5, 0.0, HN - 1.001);
				const int32 I0 = FMath::FloorToInt32(U);
				const float FX = float(U - I0);
				const float* R0 = &Low[J0 * HN + I0];
				const float* R1 = R0 + HN;
				const float L = FMath::Lerp(FMath::Lerp(R0[0], R0[1], FX), FMath::Lerp(R1[0], R1[1], FX), FY);
				FFloat16& W = Wet[J * N + I];
				W = FMath::Max(float(W), L);
			}
		});
	}

	UE_LOG(LogWb, Display, TEXT("LogWb: ground: %d parcels, %d boundary edges, %d barrier pieces on tile edges and %d free, %d gates, %d doors, %d troughs, %d track segments, %d park path pieces, fields %dx%d at %.2f m, %.0f ms"),
		Parcels.Num(), Boundaries, OnEdge, FreeLines.Num(), Gates.Num(), Doors.Num(), Troughs.Num(), TrackSegments, ParkPaths, N, N, Cell, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void FWbGround::UpdateTrack(const TArray<FWbTrackLine>& TrackLines, double MinX, double MinY, double MaxX, double MaxY, TArray<FColor>& PixelsB, FIntRect& OutTexels)
{
	OutTexels = FIntRect(0, 0, 0, 0);
	if (N <= 2 || Track.Num() != N * N) { return; }
	const int32 I0 = FMath::Clamp(FMath::FloorToInt32((MinX - MaxTrack - Min) / Cell), 1, N - 2);
	const int32 I1 = FMath::Clamp(FMath::CeilToInt32((MaxX + MaxTrack - Min) / Cell), 1, N - 2);
	const int32 J0 = FMath::Clamp(FMath::FloorToInt32((MinY - MaxTrack - MinYM) / Cell), 1, N - 2);
	const int32 J1 = FMath::Clamp(FMath::CeilToInt32((MaxY + MaxTrack - MinYM) / Cell), 1, N - 2);
	if (I1 < I0 || J1 < J0) { return; }
	for (int32 J = J0; J <= J1; ++J)
	{
		for (int32 I = I0; I <= I1; ++I) { Track[J * N + I] = FFloat16(MaxTrack); }
	}
	// Every piece of line near the rectangle, splatted into the rectangle only.
	const double RX0 = Min + I0 * Cell - MaxTrack, RX1 = Min + (I1 + 1) * Cell + MaxTrack, RY0 = MinYM + J0 * Cell - MaxTrack, RY1 = MinYM + (J1 + 1) * Cell + MaxTrack;
	for (const FWbTrackLine& Line : TrackLines)
	{
		for (int32 S = 0; S + 1 < Line.Samples.Num(); ++S)
		{
			const FWbTrackSample& SA = Line.Samples[S];
			const FWbTrackSample& SB = Line.Samples[S + 1];
			if (SA.Layer != 0 || SB.Layer != 0) { continue; }
			const FVector2D A(SA.Pos.X, SA.Pos.Y), B(SB.Pos.X, SB.Pos.Y);
			if (FMath::Max(A.X, B.X) < RX0 || FMath::Min(A.X, B.X) > RX1 || FMath::Max(A.Y, B.Y) < RY0 || FMath::Min(A.Y, B.Y) > RY1) { continue; }
			const int32 SI0 = FMath::Max(I0, FMath::FloorToInt32((FMath::Min(A.X, B.X) - MaxTrack - Min) / Cell)), SI1 = FMath::Min(I1, FMath::CeilToInt32((FMath::Max(A.X, B.X) + MaxTrack - Min) / Cell));
			const int32 SJ0 = FMath::Max(J0, FMath::FloorToInt32((FMath::Min(A.Y, B.Y) - MaxTrack - MinYM) / Cell)), SJ1 = FMath::Min(J1, FMath::CeilToInt32((FMath::Max(A.Y, B.Y) + MaxTrack - MinYM) / Cell));
			const FVector2D AB = B - A;
			const double L2 = AB.SizeSquared();
			for (int32 J = SJ0; J <= SJ1; ++J)
			{
				for (int32 I = SI0; I <= SI1; ++I)
				{
					const FVector2D P(Min + (I + 0.5) * Cell, MinYM + (J + 0.5) * Cell);
					const double T = L2 > 1e-9 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
					FFloat16& F = Track[J * N + I];
					F = FMath::Min(float(F), float((A + AB * T - P).Size()));
				}
			}
		}
	}
	if (PixelsB.Num() != N * N) { return; }
	auto Byte = [](float V) { return uint8(FMath::Clamp(FMath::RoundToInt32(V * 255.0f), 0, 255)); };
	for (int32 J = J0; J <= J1; ++J)
	{
		const int32 Row = N - 1 - J;      // texture row 0 is the north edge
		for (int32 I = I0; I <= I1; ++I) { PixelsB[Row * N + I].G = Byte(float(Track[J * N + I]) / MaxTrack); }
	}
	OutTexels = FIntRect(I0, N - 1 - J1, I1 + 1, N - J0);
}

void FWbGround::Encode(TArray<FColor>& OutA, TArray<FColor>& OutB) const
{
	OutA.SetNumUninitialized(N * N);
	OutB.SetNumUninitialized(N * N);
	auto Byte = [](float V) { return uint8(FMath::Clamp(FMath::RoundToInt32(V * 255.0f), 0, 255)); };
	ParallelFor(N, [&](int32 Row)
	{
		const int32 J = N - 1 - Row;      // texture row 0 is the north edge
		for (int32 I = 0; I < N; ++I)
		{
			const int32 K = J * N + I;
			if (I == 0 || J == 0 || I == N - 1 || J == N - 1)
			{
				OutA[Row * N + I] = FColor(255, 255, 0, 0);
				OutB[Row * N + I] = FColor(255, 255, 255, 0);
				continue;
			}
			// big maps and memory: a window round the camera fades to "far from everything" over its outer FadeM, the same
			// values the material reads beyond it, so its edge never shows as a line.
			const float W = bWindowed ? FMath::Clamp(float(FMath::Min(FMath::Min(I, J), FMath::Min(N - 1 - I, N - 1 - J)) * Cell / FadeM), 0.0f, 1.0f) : 1.0f;
			auto Far = [W](float V, float FarV) { return FMath::Lerp(FarV, V, W); };
			OutA[Row * N + I] = FColor(Byte(Far(float(Edge[K]) / MaxEdge, 1.0f)), Byte(Far(float(Barrier[K]) / MaxBarrier, 1.0f)), Byte(Far(float(Wear[K]), 0.0f)), Byte(Far(float(Wet[K]), 0.0f)));
			OutB[Row * N + I] = FColor(Byte(Far(float(Road[K]) / MaxRoad, 1.0f)), Byte(Far(float(Track[K]) / MaxTrack, 1.0f)), Byte(Far(float(Building[K]) / MaxBuilding, 1.0f)), Byte(Far(float(Tree[K]), 0.0f)));
		}
	});
}
